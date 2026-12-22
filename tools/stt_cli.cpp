// Vision voice test tool.
//   stt_cli [model] [threads] [--live] [--fast]
//   [Enter] record -> transcribe -> filter -> (dry-run) command
//   [t]     type a sentence instead of speaking (to test the filter without a mic)
//   [q]     quit
// Without --live nothing is actually pressed or opened: it only says what it WOULD do.
#include "actions.h"
#include "audio_capture.h"
#include "command_router.h"
#include "default_commands.h"
#include "stt.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <string>

static void printDecision(const CommandRouter& router, MatchResult r) {
    std::cout << "  Cleaned text : \"" << r.normalized << "\"\n";
    if (r.cmd)
        std::cout << "  Closest      : " << r.cmd->name << "  via \"" << r.matchedPhrase << "\"  (score "
                  << std::fixed << std::setprecision(2) << r.score << ", margin " << r.margin << ")\n";
    if (r.ran)
        std::cout << "  => RAN: " << r.cmd->name << (actions::isLive() ? "" : "   [dry run: nothing was sent]") << "\n";
    else if (r.needsConfirm)
        std::cout << "  => needs confirmation: " << r.cmd->name << "\n";
    else
        std::cout << "  => IGNORED: " << r.reason << "\n";
    (void)router;
}

static void handle(const CommandRouter& router, const std::string& text, float conf, float noSpeech) {
    MatchResult r = router.route(text, conf, noSpeech);
    if (r.needsConfirm) {
        printDecision(router, r);
        std::cout << "  Run \"" << r.cmd->name << "\"? (y/n): ";
        std::string yn;
        std::getline(std::cin, yn);
        if (yn == "y" || yn == "Y") {
            router.execute(r);
            std::cout << "  => RAN: " << r.cmd->name << (actions::isLive() ? "" : "   [dry run: nothing was sent]") << "\n";
        } else {
            std::cout << "  => cancelled\n";
        }
        return;
    }
    printDecision(router, r);
}

int main(int argc, char** argv) {
    std::string model = "models/ggml-base.en.bin";
    int threads = 4;
    bool live = false, fast = false, usePrompt = false;
    int positional = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--live") live = true;
        else if (a == "--fast") fast = true;
        else if (a == "--prompt") usePrompt = true;
        else if (positional == 0) { model = a; ++positional; }
        else if (positional == 1) { threads = std::stoi(a); ++positional; }
    }
    actions::setLive(live);

    SpeechToText stt;
    std::cout << "Loading " << model << " ...\n";
    if (!stt.load(model, threads)) {
        std::cerr << "Could not load the model. Is the file there?\n";
        return 1;
    }
    stt.setFast(fast);

    CommandRouter router;
    registerDefaultCommands(router);
    if (usePrompt) {
        std::string pr = "Voice commands: ";
        bool first = true;
        for (const auto& ph : router.firstPhrases()) { pr += (first ? "" : ", ") + ph; first = false; }
        stt.setPrompt(pr);
    }

    AudioCapture mic;
    if (!mic.start()) {
        std::cerr << "Could not open the microphone (check Settings > Privacy > Microphone).\n";
        return 1;
    }

    std::cout << "\nMode: " << (live ? "LIVE (commands really run)" : "DRY RUN (nothing is sent)")
              << ", " << (fast ? "fast" : "normal") << " whisper window\n"
              << "Thresholds: match >= " << router.minScore << ", margin >= " << router.minMargin
              << ", speech confidence >= " << router.minAsrConfidence << "\n";

    std::string line;
    while (true) {
        std::cout << "\n[Enter] speak, [t] type a sentence, [q] quit: ";
        std::getline(std::cin, line);
        if (line == "q" || line == "Q" || !std::cin) break;

        if (line == "t" || line == "T") {
            std::cout << "Type what Vision should have heard: ";
            std::string typed;
            std::getline(std::cin, typed);
            handle(router, typed, 1.f, 0.f);
            continue;
        }

        if (!line.empty()) {
            std::cout << "Unknown key. Press Enter alone to speak, t to type, q to quit.\n";
            continue;
        }

        mic.beginRecording();
        std::cout << "Recording... press Enter to stop.\n";
        std::getline(std::cin, line);
        std::vector<float> audio = mic.endRecording();

        const double seconds = (double)audio.size() / AudioCapture::kSampleRate;
        double sum = 0.0;
        for (float s : audio) sum += (double)s * s;
        const double rms = audio.empty() ? 0.0 : std::sqrt(sum / audio.size());
        std::cout << "Captured " << seconds << " s, RMS level " << rms
                  << (rms < 0.003 ? "  (very quiet: wrong mic or muted?)" : "") << "\n";
        if (audio.empty()) continue;

        const SttResult res = stt.transcribe(std::move(audio));
        if (res.timedOut) {
            std::cout << "Whisper was stopped after " << res.ms << " ms (too slow on this clip).\n";
            continue;
        }
        std::cout << "Heard: \"" << res.text << "\"  (speech confidence " << std::fixed << std::setprecision(2)
                  << res.confidence << ", no-speech " << res.noSpeechProb << ")\n";
        std::cout << "Whisper took " << std::setprecision(0) << res.ms << " ms ("
                  << std::setprecision(2) << res.ms / 1000.0 / std::max(seconds, 1.0) << "x real time)\n";
        handle(router, res.text, res.confidence, res.noSpeechProb);
    }
    return 0;
}
