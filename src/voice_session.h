#pragma once
// The hands-free conversation logic, with no audio or Windows code in it (so it is easy to test).
//   Idle -- "hey vision, <command>" --> runs the command
//   Idle -- "hey vision" alone      --> Awaiting: the next utterance is the command
//   risky command                   --> AwaitingConfirm: say "yes" to run it
#include <functional>
#include <string>

#include "command_router.h"

class VoiceSession {
public:
    enum class State { Idle, Awaiting, AwaitingConfirm };

    explicit VoiceSession(CommandRouter& router) : router_(router) {}

    bool dryRun = true;                       // only changes the wording of log lines
    int awaitMs = 8000;                       // how long Vision waits for the command / confirmation
    std::function<void(const std::string&)> log;
    std::function<void()> onWake;             // heard the wake phrase
    std::function<void(bool)> onResult;       // true = ran something, false = rejected / cancelled

    // Call once per transcribed utterance. nowMs is any steady clock in milliseconds.
    void handle(const std::string& text, float confidence, float noSpeechProb, long long nowMs);
    State state() const { return state_; }

    // What happened to the most recent utterance (for logging):
    std::string lastOutcome;     // e.g. "ran: Volume up", "ignored_no_wake", "rejected: ..."
    bool lastHadWake = false;    // did the utterance contain the wake phrase?

private:
    void runCommand(const std::string& text, float conf, float noSpeech, long long nowMs);
    void say(const std::string& s) { if (log) log(s); }

    CommandRouter& router_;
    State state_ = State::Idle;
    std::string prefix_;           // "expired_then_" when the listening window had just run out
    long long deadlineMs_ = 0;
    MatchResult pending_;
};
