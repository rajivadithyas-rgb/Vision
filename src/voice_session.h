#pragma once
// The hands-free conversation logic, with no audio or Windows code in it (so it is easy to test).
//   Idle -- "vision, <command>"     --> runs the command
//   Idle -- "vision" alone          --> Awaiting: the next utterance is the command
//   risky command                   --> AwaitingConfirm: say "yes" to run it
#include <functional>
#include <string>

#include "command_router.h"
#include "llm_planner.h"

class VoiceSession {
public:
    enum class State { Idle, Awaiting, AwaitingConfirm };

    explicit VoiceSession(CommandRouter& router) : router_(router) {}

    bool dryRun = true;                       // only changes the wording of log lines
    int awaitMs = 8000;                       // how long Vision waits for the command / confirmation
    std::function<void(const std::string&)> log;
    std::function<void()> onWake;             // heard the wake phrase
    std::function<void(bool)> onResult;       // true = ran something, false = rejected / cancelled

    // Guards against sound that isn't you:
    //  strict: set it for an utterance heard while the PC was playing audio (the mic may be hearing
    //   the speakers). Then the wake word must be exactly "vision" and the command must match with
    //   at least strictScore. Mishearings that are normally tolerated ("division") are rejected.
    //  repeatGuardMs: the same command is not run twice within this time (echoes, double hearing).
    //  A transcript where whisper repeated itself ("vision, next tab, vision, next tab, ...") is cut
    //  to one copy and always judged strictly.
    bool strict = false;
    float strictScore = 0.97f;
    int repeatGuardMs = 1500;

    // Local LLM fallback (empty = off). Called only when the words were heard clearly but no phrase
    // matches (or two match equally), and never in strict mode: a video's voice must not get a second
    // chance. It returns a prepared Plan (LlmPlanner::plan + prepare); a step that needs a "yes"
    // still asks for one. onThinking is called just before, because the answer takes a second or two.
    std::function<Plan(const std::string& heard)> askLlm;
    std::function<void()> onThinking;
    bool llmLoading = false;  // the model is still loading: say so instead of "Didn't catch that."

    // Call once per transcribed utterance. nowMs is any steady clock in milliseconds.
    void handle(const std::string& text, float confidence, float noSpeechProb, long long nowMs);
    State state() const { return state_; }
    bool paused() const { return paused_; }    // "pause listening": ignores everything but "resume listening"

    // What happened to the most recent utterance (for logging):
    std::string lastOutcome;     // e.g. "ran: Volume up", "ignored_no_wake", "rejected: ..."
    bool lastHadWake = false;    // did the utterance contain the wake phrase?
    // A short sentence to speak for this utterance, or empty. Set only for confirmations
    // ("Lock computer?") and errors ("Didn't catch that"); when set, it replaces the beep.
    std::string lastReply;

    static std::string confirmQuestion(const std::string& label);  // "Run program: setup.exe" -> "Run setup.exe?"
    static std::string errorReply(const std::string& reason);      // router reason -> "File not found."

private:
    void reply(const std::string& s) { lastReply = s; }
    void runCommand(const std::string& text, float conf, float noSpeech, long long nowMs);
    void say(const std::string& s) { if (log) log(s); }
    bool tryLlm(const std::string& text, const MatchResult& r, long long nowMs);  // true if it handled the utterance
    bool isRepeat(const std::string& label, long long nowMs) const;
    void ran(const std::string& label, long long nowMs) { lastRanLabel_ = label; lastRanMs_ = nowMs; }

    CommandRouter& router_;
    State state_ = State::Idle;
    bool paused_ = false;
    bool looped_ = false;          // this utterance was a whisper repetition loop (collapsed to one copy)
    bool strictNow_ = false;       // strict for this utterance: strict || looped_
    std::string prefix_;           // "expired_then_" when the listening window had just run out
    long long deadlineMs_ = 0;
    MatchResult pending_;
    Plan pendingPlan_;             // when the command waiting for "yes" came from the LLM
    bool pendingIsPlan_ = false;
    std::string lastRanLabel_;     // the last command that ran, for the repeat guard
    long long lastRanMs_ = 0;
};
