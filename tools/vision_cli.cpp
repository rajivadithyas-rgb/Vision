// Vision, hands-free (console version).
//   vision_cli [model] [threads] [--live] [--fast] [--no-prompt] [--quiet] [--vad X]
// Say "Vision, set volume to 30" (or "Vision", wait for the beep, then the command).
// Without --live nothing is pressed or opened: it only says what it WOULD do. Ctrl+C quits.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "actions.h"
#include "audio_capture.h"
#include "command_router.h"
#include "default_commands.h"
#include "stt.h"
#include "tts.h"
#include "utterance_detector.h"
#include "voice_session.h"

static std::atomic<bool> g_quit{false};
static BOOL WINAPI onCtrl(DWORD) {
    g_quit = true;
    return TRUE;
}

int main(int argc, char** argv) {
    std::string model = "models/ggml-base.en.bin";
    int threads = 4, positional = 0;
    bool live = false, fast = false, usePrompt = true, quiet = false;
    float vadOverride = -1.f;
    std::string logPath = "vision_log.csv";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--live") live = true;
        else if (a == "--fast") fast = true;
        else if (a == "--no-prompt") usePrompt = false;
        else if (a == "--quiet") quiet = true;
        else if (a == "--vad" && i + 1 < argc) vadOverride = std::stof(argv[++i]);
        else if (a == "--log" && i + 1 < argc) logPath = argv[++i];
        else if (positional == 0) { model = a; ++positional; }
        else if (positional == 1) { threads = std::stoi(a); ++positional; }
    }
    actions::setLive(live);
    SetConsoleCtrlHandler(onCtrl, TRUE);

    SpeechToText stt;
    std::cout << "Loading " << model << " ...\n";
    if (!stt.load(model, threads)) { std::cerr << "Could not load the model.\n"; return 1; }
    stt.setFast(fast);

    CommandRouter router;
    registerDefaultCommands(router);
    if (usePrompt) {
        std::string pr = "Vision. Voice commands: ";
        bool first = true;
        for (const auto& ph : router.firstPhrases()) { pr += (first ? "" : ", ") + ph; first = false; }
        pr += ", yes, no";  // so the spoken confirmation is recognized reliably
        stt.setPrompt(pr);
    }

    AudioCapture mic;
    if (!mic.start()) { std::cerr << "Could not open the microphone.\n"; return 1; }
    mic.setStreaming(true);

    std::cout << "Calibrating room noise: stay quiet for 2 seconds...\n";
    std::this_thread::sleep_for(std::chrono::seconds(2));
    const float threshold = vadOverride > 0.f ? vadOverride : UtteranceDetector::calibrate(mic.drain());
    UtteranceDetector detector(threshold);

    std::vector<float> carry;  // audio drained before a beep or reply, to be processed next loop
    // play a beep or a spoken reply without losing the audio around it, and without hearing it
    auto ownSound = [&](auto play) {
        auto before = mic.drain();
        carry.insert(carry.end(), before.begin(), before.end());
        play();
        mic.drain();  // discard what the mic picked up meanwhile
    };
    auto cue = [&](int hz, int ms) { ownSound([&] { actions::beep(hz, ms); }); };
    std::unique_ptr<Speaker> speaker;
    if (!quiet) {
        std::string err;
        speaker = makeWindowsSpeaker(err);
        if (!speaker) std::cout << err << "\n";
    }

    int utterances = 0, wakes = 0, ran = 0, result = 0;
    VoiceSession session(router);
    session.dryRun = !live;
    session.log = [](const std::string& s) { std::cout << "  " << s << std::endl; };
    session.onWake = [&] { ++wakes; cue(880, 70); };
    session.onResult = [&](bool ok) { if (ok) ++ran; result = ok ? 1 : -1; };
    auto feedback = [&] {  // a spoken reply replaces the beep
        if (!session.lastReply.empty() && speaker) ownSound([&] { speaker->say(session.lastReply); });
        else if (result != 0) cue(result > 0 ? 1320 : 330, result > 0 ? 60 : 140);
        result = 0;
    };

    std::cout << "\nMode: " << (live ? "LIVE (commands really run)" : "DRY RUN (nothing is sent)")
              << ", " << (fast ? "fast" : "normal") << " whisper window, command prompt "
              << (usePrompt ? "ON" : "off") << "\nSpeech threshold: " << std::fixed << std::setprecision(4)
              << threshold << " (override with --vad)\n"
              << "Say \"Vision, <command>\". Ctrl+C to quit. Log: " << logPath << "\n\nListening...\n";

    // one CSV row per utterance: this is where latency and wake-phrase numbers come from
    std::ofstream csv(logPath);
    csv << "t_ms,heard,confidence,no_speech,whisper_ms,response_ms,wake_phrase,outcome,model,fast,prompt\n";
    auto csvEscape = [](const std::string& s) {
        std::string o = "\"";
        for (char c : s) o += (c == '"') ? std::string("\"\"") : std::string(1, c);
        return o + "\"";
    };
    auto logRow = [&](long long tMs, const SttResult& res, bool wake, const std::string& outcome) {
        csv << tMs << ',' << csvEscape(res.text) << ',' << res.confidence << ',' << res.noSpeechProb << ','
            << res.ms << ',' << UtteranceDetector::kHangoverMs + res.ms << ',' << (wake ? 1 : 0) << ','
            << csvEscape(outcome) << ',' << csvEscape(model) << ',' << (fast ? 1 : 0) << ','
            << (usePrompt ? 1 : 0) << std::endl;
    };

    const auto t0 = std::chrono::steady_clock::now();
    while (!g_quit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::vector<float> samples = std::move(carry);
        carry.clear();
        const std::vector<float> fresh = mic.drain();
        samples.insert(samples.end(), fresh.begin(), fresh.end());

        for (auto& utt : detector.feed(samples)) {
            if (g_quit) break;
            ++utterances;
            const SttResult res = stt.transcribe(std::move(utt));
            const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - t0).count();
            if (res.timedOut) {
                std::cout << "  (whisper timed out on one utterance)\n";
                logRow(nowMs, res, false, "whisper_timeout");
                continue;
            }
            if (res.text.empty()) { logRow(nowMs, res, false, "empty_text"); continue; }
            std::cout << "heard: \"" << res.text << "\"  (confidence " << std::setprecision(2) << res.confidence
                      << ", about " << std::setprecision(0) << UtteranceDetector::kHangoverMs + res.ms
                      << " ms after you stopped talking)\n";
            session.handle(res.text, res.confidence, res.noSpeechProb, nowMs);
            feedback();
            logRow(nowMs, res, session.lastHadWake, session.lastOutcome);
        }
    }
    std::cout << "\nStopped. Utterances heard: " << utterances << ", wake phrases: " << wakes
              << ", commands run: " << ran << "\n";
    return 0;
}
