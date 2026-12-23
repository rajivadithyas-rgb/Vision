#include "voice_worker.h"

#include <chrono>
#include <fstream>
#include <vector>

#include "actions.h"
#include "default_commands.h"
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
        std::string pr = "Hey Vision. Voice commands: ";
        bool first = true;
        for (const auto& ph : router_.firstPhrases()) { pr += (first ? "" : ", ") + ph; first = false; }
        pr += ", yes, no";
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
    th_ = std::thread([this] { run(); });
    return true;
}

void VoiceWorker::stop() {
    quit_ = true;
    if (th_.joinable()) th_.join();
    mic_.stop();
}

void VoiceWorker::setLive(bool live) {
    live_ = live;
    actions::setLive(live);
}

VoiceStatus VoiceWorker::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return st_;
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

    std::vector<float> carry;  // audio drained before a beep, processed on the next pass
    auto cue = [&](int hz, int ms) {  // play a beep without losing audio or hearing the beep
        auto before = mic_.drain();
        carry.insert(carry.end(), before.begin(), before.end());
        actions::beep(hz, ms);
        mic_.drain();
    };

    VoiceSession session(router_);
    session.log = [&](const std::string& s) {
        std::lock_guard<std::mutex> lk(mu_);
        st_.outcome = s;
    };
    session.onWake = [&] {
        { std::lock_guard<std::mutex> lk(mu_); ++st_.wakes; }
        cue(880, 70);
    };
    session.onResult = [&](bool ok) {
        if (ok) { std::lock_guard<std::mutex> lk(mu_); ++st_.ran; }
        cue(ok ? 1320 : 330, ok ? 60 : 140);
    };

    std::ofstream csv;
    if (!cfg_.logPath.empty()) {
        csv.open(cfg_.logPath);
        csv << "t_ms,heard,confidence,no_speech,whisper_ms,response_ms,wake_phrase,outcome,model,fast,prompt\n";
    }
    auto logRow = [&](long long tMs, const SttResult& res, bool wake, const std::string& outcome) {
        if (!csv.is_open()) return;
        csv << tMs << ',' << csvEscape(res.text) << ',' << res.confidence << ',' << res.noSpeechProb << ','
            << res.ms << ',' << UtteranceDetector::kHangoverMs + res.ms << ',' << (wake ? 1 : 0) << ','
            << csvEscape(outcome) << ',' << csvEscape(cfg_.model) << ',' << (cfg_.fast ? 1 : 0) << ','
            << (cfg_.prompt ? 1 : 0) << std::endl;
    };
    auto setPhase = [&](const std::string& p) {
        std::lock_guard<std::mutex> lk(mu_);
        st_.phase = p;
    };

    const auto t0 = std::chrono::steady_clock::now();
    while (!quit_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::vector<float> samples = std::move(carry);
        carry.clear();
        const std::vector<float> fresh = mic_.drain();
        samples.insert(samples.end(), fresh.begin(), fresh.end());

        for (auto& utt : detector.feed(samples)) {
            if (quit_) break;
            setPhase("transcribing...");
            busy_ = true;
            const SttResult res = stt_.transcribe(std::move(utt));
            busy_ = false;
            const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - t0).count();
            {
                std::lock_guard<std::mutex> lk(mu_);
                ++st_.utterances;
                st_.lastResponseMs = UtteranceDetector::kHangoverMs + res.ms;
            }
            if (res.timedOut) { logRow(nowMs, res, false, "whisper_timeout"); setPhase("listening"); continue; }
            if (res.text.empty()) { logRow(nowMs, res, false, "empty_text"); setPhase("listening"); continue; }

            { std::lock_guard<std::mutex> lk(mu_); st_.heard = res.text; }
            session.dryRun = !live_;
            session.handle(res.text, res.confidence, res.noSpeechProb, nowMs);
            logRow(nowMs, res, session.lastHadWake, session.lastOutcome);

            switch (session.state()) {
                case VoiceSession::State::Idle: setPhase("listening"); break;
                case VoiceSession::State::Awaiting: setPhase("waiting for your command..."); break;
                case VoiceSession::State::AwaitingConfirm: setPhase("say yes to confirm"); break;
            }
        }
    }
}
