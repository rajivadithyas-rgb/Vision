#pragma once
// Turns a heard sentence into at most one command, and only when we are sure.
//
// A command runs only if ALL of these hold:
//   1. speech confidence from whisper is high enough (filters hallucinations)
//   2. the "no speech" probability is low
//   3. the best command phrase matches with score >= minScore (default 0.90)
//   4. the best command beats the runner-up by >= minMargin (no ambiguity)
#include <functional>
#include <string>
#include <vector>

struct Command {
    std::string name;                  // shown to the user, e.g. "Volume up"
    std::vector<std::string> phrases;  // things you might say for it
    std::function<void()> run;
    bool confirm = false;              // ask y/n before running (risky commands)
};

struct MatchResult {
    bool accepted = false;
    bool needsConfirm = false;
    bool ran = false;
    const Command* cmd = nullptr;      // best candidate, even when rejected
    std::string heard, normalized, matchedPhrase, reason;
    float score = 0.f;                 // 0..1 similarity to the best phrase
    float margin = 0.f;                // best score minus the runner-up's score
};

class CommandRouter {
public:
    float minScore = 0.90f;
    float minMargin = 0.05f;
    float minAsrConfidence = 0.30f;    // mean token probability from whisper (short clips often score 0.4-0.5 even when right)
    float maxNoSpeech = 0.60f;

    void add(Command c);               // phrases are normalized on the way in

    // lowercase, drop punctuation, drop "hey vision", "can you", "please", "the", ...
    static std::string normalize(const std::string& text);
    // 1 - (edit distance / longer length): 1.0 identical, 0.0 nothing in common
    static float similarity(const std::string& a, const std::string& b);
    // True if the sentence starts with the wake phrase (tolerates whisper's mishearings such as
    // "hi vision", "division", "hey vishnu"); `rest` receives what follows it.
    static bool splitWake(const std::string& text, std::string& rest);

    MatchResult match(const std::string& heard, float asrConfidence = 1.f,
                      float noSpeechProb = 0.f) const;           // decide only
    MatchResult route(const std::string& heard, float asrConfidence = 1.f,
                      float noSpeechProb = 0.f, bool confirmed = false) const;  // decide + run
    void execute(const MatchResult& r) const;                    // run an accepted match
    std::vector<std::string> firstPhrases() const;               // one phrase per command (for biasing whisper)

private:
    std::vector<Command> cmds_;
};
