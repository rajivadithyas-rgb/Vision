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

// What a text command decided to do with the words it was given (see Command::resolveText).
struct TextAction {
    bool ok = false;
    std::string label;                 // shown to the user, e.g. "Search Google: black holes"
    std::string reason;                // why not, when ok is false, e.g. "no file named ..."
    bool confirm = false;              // ask y/n first (e.g. the file is a program)
    std::function<void()> run;
};

struct Command {
    std::string name;                  // shown to the user, e.g. "Volume up"
    std::vector<std::string> phrases;  // things you might say for it
    std::function<void()> run;
    bool confirm = false;              // ask y/n before running (risky commands)

    // Number commands ("set volume to 30"): write the number as the word "num" in the phrases,
    // e.g. "set volume to num", and set runNumber instead of run. The spoken number may be
    // digits ("30", "30%") or words ("thirty", "twenty five", "a hundred").
    std::function<void(int)> runNumber;
    int minNumber = 0, maxNumber = 100;

    // Text commands ("search for black holes"): the phrases are prefixes ("search for"), and
    // everything said after the prefix is passed to resolveText, which decides what to do.
    std::function<TextAction(const std::string& text)> resolveText;
};

struct MatchResult {
    bool accepted = false;
    bool needsConfirm = false;
    bool ran = false;
    const Command* cmd = nullptr;      // best candidate, even when rejected
    std::string heard, normalized, matchedPhrase, reason;
    float score = 0.f;                 // 0..1 similarity to the best phrase
    float margin = 0.f;                // best score minus the runner-up's score
    int number = -1;                   // the spoken number, for number commands
    std::string text;                  // the words after the prefix, for text commands
    TextAction action;                 // what a text command resolved to

    std::string label() const;         // what ran, e.g. "Open Chrome", "Set volume 30", "Search Google: cats"
};

class CommandRouter {
public:
    float minScore = 0.90f;
    float minMargin = 0.05f;
    float minAsrConfidence = 0.30f;    // mean token probability from whisper (short clips often score 0.4-0.5 even when right)
    float maxNoSpeech = 0.60f;

    void add(Command c);               // phrases are normalized on the way in

    // lowercase, drop punctuation, drop the wake word "vision", "can you", "please", "the", ...
    static std::string normalize(const std::string& text);
    // 1 - (edit distance / longer length): 1.0 identical, 0.0 nothing in common
    static float similarity(const std::string& a, const std::string& b);
    // True if the sentence starts with the wake word "vision" (tolerates whisper's mishearings such as
    // "division", "a vision", "hey vision"); `rest` receives what follows it.
    static bool splitWake(const std::string& text, std::string& rest);
    // Whisper sometimes loops: "vision, next tab, vision, next tab, vision, ne". If the words end in
    // a repeated phrase (at least two more words after its first copy; the last copy may be cut
    // off), `once` receives the text
    // with a single copy ("vision next tab") and this returns true.
    static bool collapseRepeats(const std::string& text, std::string& once);
    // Finds the first spoken number in normalized text, replaces it with the word "num" (dropping
    // a following "percent"), and returns its value. False if the text has no number.
    static bool extractNumber(const std::string& normalized, std::string& withPlaceholder, int& value);

    MatchResult match(const std::string& heard, float asrConfidence = 1.f,
                      float noSpeechProb = 0.f) const;           // decide only
    MatchResult route(const std::string& heard, float asrConfidence = 1.f,
                      float noSpeechProb = 0.f, bool confirmed = false) const;  // decide + run
    void execute(const MatchResult& r) const;                    // run an accepted match
    std::vector<std::string> firstPhrases() const;               // one phrase per command (for biasing whisper; "num" shown as 50)
    const std::vector<Command>& commands() const { return cmds_; }  // for the LLM fallback's command list

private:
    std::vector<Command> cmds_;
};
