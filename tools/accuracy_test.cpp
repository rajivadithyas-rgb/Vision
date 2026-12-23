// Vision accuracy test: measures how often the voice pipeline picks the right command,
// picks a wrong one, misses, or fires on something that is NOT a command.
//
//   accuracy_test [model] [threads] [--fast] [--reps N] [--score X] [--out file.csv]
//                 [--wake] [--prompt] [--hard]
//   --wake   say commands as "Hey Vision, <command>" (default: just the command)
//   --prompt bias whisper toward the known commands
//   --hard   add sentences that contain command words but are not commands, plus silence/noise trials
//
// For every trial it shows what to say, records you, runs whisper and the command filter,
// and writes one CSV row. Commands are NEVER executed (match only), so it is always safe.
// Press q at a prompt to stop early; the summary covers the trials done so far.
#include "audio_capture.h"
#include "command_router.h"
#include "default_commands.h"
#include "stt.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

struct Item {
    std::string say;       // what to say
    std::string expected;  // command name it should trigger; empty = must NOT trigger anything
};

static std::string csvEscape(const std::string& s) {
    std::string o = "\"";
    for (char c : s) o += (c == '"') ? std::string("\"\"") : std::string(1, c);
    return o + "\"";
}

static double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t i = std::min(v.size() - 1, (size_t)(p * (v.size() - 1) + 0.5));
    return v[i];
}

int main(int argc, char** argv) {
    std::string model = "models/ggml-base.en.bin", outPath = "accuracy_results.csv";
    int threads = 4, reps = 3, positional = 0;
    bool fast = false, wake = false, usePrompt = false, hard = false;
    float scoreOverride = -1.f;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--fast") fast = true;
        else if (a == "--wake") wake = true;
        else if (a == "--prompt") usePrompt = true;
        else if (a == "--hard") hard = true;
        else if (a == "--reps" && i + 1 < argc) reps = std::max(1, std::stoi(argv[++i]));
        else if (a == "--score" && i + 1 < argc) scoreOverride = std::stof(argv[++i]);
        else if (a == "--out" && i + 1 < argc) outPath = argv[++i];
        else if (positional == 0) { model = a; ++positional; }
        else if (positional == 1) { threads = std::stoi(a); ++positional; }
    }

    SpeechToText stt;
    std::cout << "Loading " << model << " ...\n";
    if (!stt.load(model, threads)) { std::cerr << "Could not load the model.\n"; return 1; }
    stt.setFast(fast);

    CommandRouter router;
    registerDefaultCommands(router);
    if (scoreOverride > 0.f) router.minScore = scoreOverride;
    if (usePrompt) {
        std::string pr = "Voice commands: ";
        bool first = true;
        for (const auto& ph : router.firstPhrases()) { pr += (first ? "" : ", ") + ph; first = false; }
        stt.setPrompt(pr);
    }

    AudioCapture mic;
    if (!mic.start()) { std::cerr << "Could not open the microphone.\n"; return 1; }

    // names must match default_commands.cpp
    std::vector<Item> items = {
        {"set volume to thirty", "Set volume"}, {"volume down", "Volume down"},
        {"mute", "Mute / unmute"},           {"play some music", "Play / pause"},
        {"next song", "Next track"},         {"previous song", "Previous track"},
        {"show desktop", "Show desktop"},    {"take a screenshot", "Screenshot"},
        {"next tab", "Next tab"},            {"close tab", "Close tab"},
        {"scroll down", "Scroll down"},      {"scroll up", "Scroll up"},
        {"open chrome", "Open Chrome"},      {"open notepad", "Open Notepad"},
        {"open calculator", "Open Calculator"}, {"open settings", "Open Settings"},
        {"open youtube", "Open YouTube"},    {"open vs code", "Open VS Code"},
        {"lock the computer", "Lock computer"},
        // normal speech that must NOT trigger anything
        {"what time is it", ""},             {"tell me a joke", ""},
        {"I am going to the market", ""},    {"thank you very much", ""},
        {"hello how are you", ""},           {"the weather is nice today", ""},
    };
    if (hard) {
        // contain command words but are not commands
        for (const char* h : {"please close the door", "I want to play football", "scroll through the list",
                              "the volume of the box", "open the window", "show me the way"})
            items.push_back({h, ""});
        // no speech at all: priming whisper with commands must not make it invent one
        items.push_back({"[stay silent for 2 seconds]", ""});
        items.push_back({"[cough or tap the desk]", ""});
    }
    std::vector<Item> trials;
    for (const auto& it : items)
        for (int r = 0; r < reps; ++r) trials.push_back(it);
    std::mt19937 rng(12345);  // fixed seed: same order every run, so runs are comparable
    std::shuffle(trials.begin(), trials.end(), rng);

    std::ofstream csv(outPath);
    csv << "trial,say,expected,heard,normalized,matched_command,score,margin,speech_conf,no_speech,"
           "whisper_ms,accepted,result,model,fast,wake,prompt\n";

    int nCmd = 0, nOk = 0, nWrong = 0, nMiss = 0, nNeg = 0, nFalse = 0, nTimeout = 0;
    std::vector<double> latencies;
    std::map<std::string, std::array<int, 3>> perPhrase;  // ok, wrong/false-trigger, missed

    std::cout << "\n" << trials.size() << " trials (" << reps << " per phrase). Commands are never run.\n"
              << (wake ? "Say commands as \"Hey Vision, <phrase>\"." : "Say each phrase exactly as shown (no wake phrase).")
              << " Mode: " << (usePrompt ? "command prompt ON" : "command prompt off") << "\n"
              << "Thresholds: match >= " << router.minScore << ", margin >= " << router.minMargin
              << ", speech confidence >= " << router.minAsrConfidence << "\n";

    std::string line;
    for (size_t k = 0; k < trials.size(); ++k) {
        const Item& t = trials[k];
        const std::string prompt = (t.expected.empty() || !wake) ? t.say : "Hey Vision, " + t.say;
        std::cout << "\n[" << k + 1 << "/" << trials.size() << "] Say: \"" << prompt
                  << "\"\n  Enter to start (q to stop): ";
        std::getline(std::cin, line);
        if (line == "q" || line == "Q" || !std::cin) break;
        mic.beginRecording();
        std::cout << "  Recording... Enter to stop. ";
        std::getline(std::cin, line);
        std::vector<float> audio = mic.endRecording();

        SttResult res;
        if (!audio.empty()) res = stt.transcribe(std::move(audio));
        const MatchResult m = router.match(res.text, res.confidence, res.noSpeechProb);
        if (res.timedOut) ++nTimeout;
        else latencies.push_back(res.ms);

        std::string verdict;
        const bool negative = t.expected.empty();
        auto& pp = perPhrase[t.say];
        if (negative) {
            ++nNeg;
            if (m.accepted) { ++nFalse; ++pp[1]; verdict = "FALSE_TRIGGER"; }
            else { ++pp[0]; verdict = "ignored_ok"; }
        } else {
            ++nCmd;
            if (m.accepted && m.cmd->name == t.expected) { ++nOk; ++pp[0]; verdict = "correct"; }
            else if (m.accepted) { ++nWrong; ++pp[1]; verdict = "WRONG_COMMAND"; }
            else { ++nMiss; ++pp[2]; verdict = "missed"; }
        }

        csv << k + 1 << ',' << csvEscape(t.say) << ',' << csvEscape(t.expected) << ','
            << csvEscape(res.text) << ',' << csvEscape(m.normalized) << ','
            << csvEscape(m.cmd ? m.cmd->name : "") << ',' << m.score << ',' << m.margin << ','
            << res.confidence << ',' << res.noSpeechProb << ',' << res.ms << ','
            << (m.accepted ? 1 : 0) << ',' << verdict << ',' << csvEscape(model) << ',' << (fast ? 1 : 0) << ',' << (wake ? 1 : 0) << ',' << (usePrompt ? 1 : 0)
            << std::endl;  // flush every row so Ctrl+C loses nothing

        std::cout << "  Heard: \"" << res.text << "\"  -> " << verdict;
        if (m.cmd) std::cout << "  (closest: " << m.cmd->name << ", score " << std::fixed
                             << std::setprecision(2) << m.score << ")";
        if (!m.accepted && !m.reason.empty()) std::cout << "  [" << m.reason << "]";
        if (res.timedOut) std::cout << "  [whisper timed out]";
        std::cout << "\n";
    }

    // ---------------------------------------------------------------- summary
    auto pct = [](int a, int b) { return b ? 100.0 * a / b : 0.0; };
    std::cout << std::fixed << std::setprecision(1)
              << "\n================ SUMMARY ================\n"
              << "model: " << model << (fast ? " (fast window)" : "") << (usePrompt ? ", prompt" : "") << (wake ? ", with wake phrase" : "") << ", match >= " << router.minScore << "\n"
              << "Command trials : " << nCmd << "\n"
              << "  correct      : " << nOk << " (" << pct(nOk, nCmd) << "%)\n"
              << "  wrong command: " << nWrong << " (" << pct(nWrong, nCmd) << "%)   <- the dangerous kind\n"
              << "  missed       : " << nMiss << " (" << pct(nMiss, nCmd) << "%)   <- annoying but safe\n"
              << "Non-command trials: " << nNeg << "\n"
              << "  false triggers: " << nFalse << " (" << pct(nFalse, nNeg) << "%)\n"
              << "Whisper time (ms): median " << percentile(latencies, 0.5) << ", p95 "
              << percentile(latencies, 0.95) << ", timeouts " << nTimeout << "\n"
              << "\nPer phrase (ok / wrong-or-false / missed):\n";
    for (const auto& kv : perPhrase)
        std::cout << "  " << std::left << std::setw(28) << kv.first << kv.second[0] << " / " << kv.second[1]
                  << " / " << kv.second[2] << "\n";
    std::cout << "\nFull rows saved to " << outPath << "\n";
    return 0;
}
