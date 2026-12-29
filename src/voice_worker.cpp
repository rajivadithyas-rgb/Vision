#include "voice_worker.h"

#include <chrono>
#include <fstream>
#include <functional>
#include <memory>
#include <vector>

#include "actions.h"
#include "system_audio.h"
#include "tts.h"
#include "default_commands.h"
#include "dictation.h"
#include "utterance_detector.h"
#include "voice_session.h"

bool VoiceWorker::start(std::string& error) {
    if (th_.joinable()) return true;
    if (!stt_.load(cfg_.model, cfg_.threads)) {
        error = "Could not load the speech model: " + cfg_.model;
        return false;
    }
    stt_.setFast(cfg_.fast);

    registerDefaultCommands(router_);
    if (cfg_.prompt) {
        std::string pr = "Vision. Voice commands: ";
        bool first = true;
        for (const auto& ph : router_.firstPhrases()) { pr += (first ? "" : ", ") + ph; first = false; }
        pr += ", pause listening, resume listening, yes, no";
        commandPrompt_ = pr;
        stt_.setPrompt(pr);
    }

    if (!mic_.start()) {
        error = "Could not open the microphone (check Settings > Privacy > Microphone).";
        return false;
    }
    mic_.setStreaming(true);
    actions::setLive(live_);
    quit_ = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        st_.phase = "calibrating: stay quiet for 2 s";
    }
    meterTh_ = std::thread([this] { meterLoop(); });
    if (cfg_.llm) {
        llmLoading_ = true;
        llmTh_ = std::thread([this] { llmStart(); llmLoading_ = false; });
    }
    th_ = std::thread([this] { run(); });
    return true;
}

// Voice works the whole time: until the model is ready, unmatched sentences are rejected as before.
void VoiceWorker::llmStart() {
    auto set = [&](const std::string& s) { std::lock_guard<std::mutex> lk(mu_); st_.llm = s; };
    set("starting");
    if (llmClient_.version().empty()) { set("off (Ollama is not running)"); return; }
    auto planner = std::make_unique<LlmPlanner>(router_, cfg_.llmModel, llmClient_);
    planner->keepAlive = "-1m";  // stays loaded while Vision runs; stop() frees it
    // Loading competes with whisper and the camera for the CPU: on 26 Dec 2026 it took about 60 s
    // and the old 60 s limit switched the fallback off for the whole session. So: up to 3 minutes
    // per try, and 3 tries 20 s apart. Quitting Vision cancels a try (stop() -> llmClient_.cancel()).
    planner->timeoutMs = 180000;
    llmTried_ = true;
    std::string why;
    for (int attempt = 1; attempt <= 3 && !quit_; ++attempt) {
        set("loading " + cfg_.llmModel + (attempt > 1 ? " (try " + std::to_string(attempt) + " of 3)" : "") + "...");
        const Plan warm = planner->plan("hello");  // loads the model
        if (warm.reply.ok) {
            planner->timeoutMs = 60000;  // normal requests
            llm_ = std::move(planner);
            llmReady_ = true;
            set("ready: " + cfg_.llmModel);
            return;
        }
        why = warm.reply.error;
        if (quit_ || why == "cancelled") return;
        if (attempt < 3) {
            set("loading failed (" + why + "), trying again in 20 s");
            for (int i = 0; i < 200 && !quit_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    set("off (" + why + ")");
}

void VoiceWorker::stop() {
    quit_ = true;
    if (th_.joinable()) th_.join();
    if (meterTh_.joinable()) meterTh_.join();
    llmClient_.cancel();                   // ends a model load still in progress at once
    if (llmTh_.joinable()) llmTh_.join();
    llmReady_ = false;
    if (llmTried_) {
        OllamaClient().unload(cfg_.llmModel);  // give the memory back (a fresh client: this one is cancelled)
        llmTried_ = false;
    }
    mic_.stop();
}

long long VoiceWorker::nowMs() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0_).count();
}

void VoiceWorker::meterLoop() {
    sysaudio::OutputMeter meter;  // COM objects live on this thread
    while (!quit_) {
        const float p = meter.peak();
        const long long t = nowMs();
        {
            std::lock_guard<std::mutex> lk(meterMu_);
            peaks_.emplace_back(t, p);
            while (!peaks_.empty() && peaks_.front().first < t - 15000) peaks_.pop_front();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

bool VoiceWorker::speakerActive(long long fromMs, long long toMs) const {
    int loud = 0;
    std::lock_guard<std::mutex> lk(meterMu_);
    for (const auto& [t, p] : peaks_) {
        if (t < fromMs || t > toMs) continue;
        bool ownBeep = false;  // Vision's own beeps are not "the PC playing sound"
        for (const auto& [b0, b1] : beeps_) if (t >= b0 && t <= b1) ownBeep = true;
        if (!ownBeep && p >= cfg_.speakerPeak) ++loud;
    }
    return loud >= 3;  // at least ~60 ms of sound, so a single click doesn't count
}


void VoiceWorker::setTypeHold(bool held) {
    const long long t = nowMs();
    std::lock_guard<std::mutex> lk(meterMu_);
    const bool open = !typeHolds_.empty() && typeHolds_.back().second < 0;
    if (held && !open) {
        typeHolds_.emplace_back(t, -1);
        while (typeHolds_.size() > 16) typeHolds_.pop_front();
    } else if (!held && open) {
        typeHolds_.back().second = t;
    }
}

bool VoiceWorker::typeHeld(long long fromMs, long long toMs) const {
    std::lock_guard<std::mutex> lk(meterMu_);
    for (const auto& [a, b] : typeHolds_)
        if (a <= toMs && (b < 0 || b >= fromMs)) return true;  // overlaps the utterance at all
    return false;
}
void VoiceWorker::setLive(bool live) {
    live_ = live;
    actions::setLive(live);
}

VoiceStatus VoiceWorker::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return st_;
}

// In type mode: is this utterance "stop typing" (with or without the wake word), or "Vision, stop"?
bool isStopTyping(const std::string& text) {
    std::string rest;
    const bool wake = CommandRouter::splitWake(text, rest);
    const std::string n = CommandRouter::normalize(wake ? rest : text);
    for (const char* p : {"stop typing", "end typing", "stop type mode", "stop dictation"})
        if (CommandRouter::similarity(n, p) >= 0.85f) return true;
    return wake && n == "stop";  // a bare "stop" could be dictated; with "Vision" first it is the command
}

static std::string csvEscape(const std::string& s) {
    std::string o = "\"";
    for (char c : s) o += (c == '"') ? std::string("\"\"") : std::string(1, c);
    return o + "\"";
}

void VoiceWorker::run() {
    // 2 s of room noise to set the speech threshold
    for (int i = 0; i < 20 && !quit_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const float threshold = cfg_.vad > 0.f ? cfg_.vad : UtteranceDetector::calibrate(mic_.drain());
    UtteranceDetector detector(threshold);
    {
        std::lock_guard<std::mutex> lk(mu_);
        st_.threshold = threshold;
        st_.phase = "listening";
    }

    std::vector<float> carry;  // audio drained before a beep or reply, processed on the next pass
    // Vision's own sound (a beep or a spoken reply): keep the audio heard before it, then throw away
    // what the mic picks up while it plays, so Vision never hears itself (not even its own "yes").
    // The interval is also excluded from the speaker guard: Vision's voice is not "the PC playing sound".
    auto ownSound = [&](const std::function<void()>& play) {
        auto before = mic_.drain();
        carry.insert(carry.end(), before.begin(), before.end());
        const long long from = nowMs();
        play();
        {
            std::lock_guard<std::mutex> lk(meterMu_);
            beeps_.emplace_back(from, nowMs() + 200);  // the sound device lags a little behind
            while (beeps_.size() > 8) beeps_.pop_front();
        }
        mic_.drain();
    };
    auto cue = [&](int hz, int ms) { ownSound([&] { actions::beep(hz, ms); }); };

    std::unique_ptr<Speaker> speaker;  // created on this thread, used only here
    if (!cfg_.quiet) {
        std::string err;
        speaker = makeWindowsSpeaker(err);
        if (!speaker) { std::lock_guard<std::mutex> lk(mu_); st_.outcome = err; }
    }

    Dictation dictation;  // type mode state ("delete that" erases its last piece)
    VoiceSession session(router_);
    session.log = [&](const std::string& s) {
        std::lock_guard<std::mutex> lk(mu_);
        st_.outcome = s;
    };
    session.onWake = [&] {
        { std::lock_guard<std::mutex> lk(mu_); ++st_.wakes; }
        cue(880, 70);
    };
    auto askLlm = [&](const std::string& heard) {
        std::string context;
        int vol = 0;
        bool muted = false;
        if (sysaudio::speakerVolume(vol, muted))
            context = "Current volume: " + std::to_string(vol) + "%" + (muted ? " (muted)" : "") + ".";
        Plan p = llm_->plan(heard, context);
        if (p.ok) llm_->prepare(p);  // looks up files and searches; may turn p.ok off
        return p;
    };
    session.onThinking = [&] { std::lock_guard<std::mutex> lk(mu_); st_.phase = "thinking (local LLM)..."; };
    int result = 0;  // this utterance: 0 nothing, 1 ran, -1 rejected or cancelled
    session.onResult = [&](bool ok) {
        if (ok) { std::lock_guard<std::mutex> lk(mu_); ++st_.ran; }
        result = ok ? 1 : -1;
    };
    // after each utterance: a spoken reply replaces the beep; otherwise beep as before
    auto feedback = [&] {
        if (!session.lastReply.empty() && speaker)
            ownSound([&] { speaker->say(session.lastReply); });
        else if (result != 0)
            cue(result > 0 ? 1320 : 330, result > 0 ? 60 : 140);
        result = 0;
    };

    std::ofstream csv;
    if (!cfg_.logPath.empty()) {
        csv.open(cfg_.logPath);
        csv << "t_ms,heard,confidence,no_speech,whisper_ms,response_ms,wake_phrase,outcome,model,fast,prompt,"
               "speaker_audio\n";
    }
    auto logRow = [&](long long tMs, const SttResult& res, bool wake, const std::string& outcome, bool speaker) {
        if (!csv.is_open()) return;
        csv << tMs << ',' << csvEscape(res.text) << ',' << res.confidence << ',' << res.noSpeechProb << ','
            << res.ms << ',' << UtteranceDetector::kHangoverMs + res.ms << ',' << (wake ? 1 : 0) << ','
            << csvEscape(outcome) << ',' << csvEscape(cfg_.model) << ',' << (cfg_.fast ? 1 : 0) << ','
            << (cfg_.prompt ? 1 : 0) << ',' << (speaker ? 1 : 0) << std::endl;
    };
    auto setPhase = [&](const std::string& p) {
        std::lock_guard<std::mutex> lk(mu_);
        st_.phase = p;
    };

    while (!quit_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::vector<float> samples = std::move(carry);
        carry.clear();
        const std::vector<float> fresh = mic_.drain();
        const long long drainMs = nowMs();
        samples.insert(samples.end(), fresh.begin(), fresh.end());
        // these samples cover roughly [drainMs - chunkMs, drainMs] (longer when whisper was busy)
        const long long chunkMs = (long long)samples.size() * 1000 / AudioCapture::kSampleRate;

        for (auto& utt : detector.feed(samples)) {
            if (quit_) break;
            // Was the PC playing sound while this was spoken? The window is generous on purpose:
            // when unsure, Vision is stricter, never looser.
            const long long uttMs = (long long)utt.size() * 1000 / AudioCapture::kSampleRate;
            const bool speaker = speakerActive(drainMs - chunkMs - uttMs - 300, drainMs);
            const long long speechEndMs = drainMs - UtteranceDetector::kHangoverMs;  // for timing rules

            // ---- type mode (started by voice; or, the old way, the OK sign held while this was said): type it,
            // don't run it.
            // No beeps or spoken replies here: they would cut into what you are dictating.
            if (actions::typingMode() || typeHeld(drainMs - chunkMs - uttMs - 300, drainMs)) {
                auto show = [&](const std::string& outcome, const std::string& heard) {
                    std::lock_guard<std::mutex> lk(mu_);
                    ++st_.utterances;
                    if (!heard.empty()) st_.heard = heard;
                    st_.outcome = outcome;
                };
                // A video's voice must not end up in your document. In type mode started by voice it is
                // still transcribed, but only to hear "stop typing".
                const bool noTyping = session.paused() || speaker;
                if (noTyping && !actions::typingMode()) {
                    const std::string why = session.paused() ? "Vision is paused" : "the PC was playing sound";
                    show("not typed: " + why, "");
                    logRow(nowMs(), SttResult{}, false, "type_skipped: " + why, speaker);
                    setPhase(session.paused() ? "paused (say \"resume listening\")" : "listening");
                    continue;
                }
                setPhase("transcribing (type mode)...");
                // Not the command list (it would push whisper toward command words) but the text typed
                // so far, so whisper knows the sentence goes on. And the fast window: for dictation,
                // speed matters more, and a repetition loop is skipped anyway.
                stt_.setPrompt(dictation.context());
                stt_.setFast(true);
                busyTyping_ = true;
                busy_ = true;
                const SttResult res = stt_.transcribe(std::move(utt));
                busy_ = false;
                busyTyping_ = false;
                stt_.setFast(cfg_.fast);
                stt_.setPrompt(cfg_.prompt ? commandPrompt_ : "");
                // "stop typing" (or "Vision, stop") ends type mode instead of being typed
                if (!res.timedOut && actions::typingMode() && isStopTyping(res.text)) {
                    actions::setTypingMode(false);
                    show("TYPING STOPPED", res.text);
                    logRow(nowMs(), res, false, "type_stopped", speaker);
                    cue(1320, 60);
                    setPhase("listening");
                    continue;
                }
                if (noTyping) {
                    const std::string why = session.paused() ? "Vision is paused" : "the PC was playing sound";
                    show("not typed: " + why, res.text);
                    logRow(nowMs(), res, false, "type_skipped: " + why, speaker);
                    setPhase("listening");
                    continue;
                }
                const Dictation::Result d = res.timedOut ? Dictation::Result{Dictation::Kind::Skip, "", 0, "whisper timed out"}
                                                         : dictation.handle(res.text, res.confidence, res.noSpeechProb);
                switch (d.kind) {
                    case Dictation::Kind::Type: actions::typeText(d.text); break;
                    case Dictation::Kind::Enter: actions::pressEnter(); break;
                    case Dictation::Kind::Delete: actions::backspace(d.backspaces); break;
                    case Dictation::Kind::Skip: break;
                }
                const std::string outcome = d.describe() + (d.kind != Dictation::Kind::Skip && !live_ ? "   [dry run]" : "");
                show(outcome, res.text);
                if (d.kind != Dictation::Kind::Skip) { std::lock_guard<std::mutex> lk(mu_); ++st_.typed; }
                logRow(nowMs(), res, false, "type_" + outcome, speaker);
                setPhase("listening");
                continue;
            }

            setPhase("transcribing...");
            busy_ = true;
            const SttResult res = stt_.transcribe(std::move(utt));
            busy_ = false;
            const long long decidedMs = nowMs();
            {
                std::lock_guard<std::mutex> lk(mu_);
                ++st_.utterances;
                if (speaker) ++st_.strict;
                st_.lastResponseMs = UtteranceDetector::kHangoverMs + res.ms;
            }
            if (res.timedOut) { logRow(decidedMs, res, false, "whisper_timeout", speaker); setPhase("listening"); continue; }
            if (res.text.empty()) { logRow(decidedMs, res, false, "empty_text", speaker); setPhase("listening"); continue; }

            { std::lock_guard<std::mutex> lk(mu_); st_.heard = res.text; }
            session.dryRun = !live_;
            session.strict = speaker;
            if (llmReady_) session.askLlm = askLlm;  // from the first utterance after the model is loaded
            session.llmLoading = llmLoading_;
            session.handle(res.text, res.confidence, res.noSpeechProb, speechEndMs);
            feedback();
            logRow(decidedMs, res, session.lastHadWake, session.lastOutcome, speaker);

            if (session.paused()) { setPhase("paused (say \"resume listening\")"); continue; }
            switch (session.state()) {
                case VoiceSession::State::Idle: setPhase("listening"); break;
                case VoiceSession::State::Awaiting: setPhase("waiting for your command..."); break;
                case VoiceSession::State::AwaitingConfirm: setPhase("say yes to confirm"); break;
            }
        }
    }
}
