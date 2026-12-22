#include "voice_session.h"

#include <iomanip>
#include <sstream>

static std::string two(float v) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(2) << v;
    return o.str();
}

void VoiceSession::runCommand(const std::string& text, float conf, float noSpeech, long long nowMs) {
    const MatchResult r = router_.route(text, conf, noSpeech);
    if (r.ran) {
        say("RAN: " + r.cmd->name + (dryRun ? "   [dry run: nothing was sent]" : ""));
        lastOutcome = prefix_ + "ran: " + r.cmd->name;
        state_ = State::Idle;
        if (onResult) onResult(true);
    } else if (r.needsConfirm) {
        pending_ = r;
        state_ = State::AwaitingConfirm;
        deadlineMs_ = nowMs + awaitMs;
        say("Run \"" + r.cmd->name + "\"?  Say yes to confirm.");
        lastOutcome = prefix_ + "confirm_asked: " + r.cmd->name;
    } else {
        std::string msg = "Didn't catch a command: " + r.reason;
        if (r.cmd) msg += "  (closest: " + r.cmd->name + ", score " + two(r.score) + ")";
        say(msg);
        lastOutcome = prefix_ + "rejected: " + r.reason;
        state_ = State::Idle;
        if (onResult) onResult(false);
    }
}

void VoiceSession::handle(const std::string& text, float conf, float noSpeech, long long nowMs) {
    lastOutcome.clear();
    prefix_.clear();
    if (state_ != State::Idle && nowMs > deadlineMs_) {
        say("(listening window expired)");
        state_ = State::Idle;
        prefix_ = "expired_then_";
    }

    std::string rest;
    const bool hasWake = CommandRouter::splitWake(text, rest);
    lastHadWake = hasWake;

    if (state_ == State::AwaitingConfirm) {
        const std::string n = CommandRouter::normalize(text);
        const bool yes = n == "yes" || n == "yeah" || n == "yep" || n == "confirm" || n == "do it" ||
                         n == "sure" || n == "ok" || n == "okay";
        if (yes) {
            router_.execute(pending_);
            say("RAN: " + pending_.cmd->name + (dryRun ? "   [dry run: nothing was sent]" : ""));
            lastOutcome = "confirmed_ran: " + pending_.cmd->name;
        } else {
            say("Cancelled.");
            lastOutcome = "cancelled";
        }
        state_ = State::Idle;
        if (onResult) onResult(yes);
        return;
    }

    if (state_ == State::Idle) {
        if (!hasWake) {
            say("ignored (no wake phrase): \"" + text + "\"");
            lastOutcome = prefix_ + "ignored_no_wake";
            return;
        }
        if (onWake) onWake();
        if (CommandRouter::normalize(rest).empty()) {  // "hey vision" on its own
            state_ = State::Awaiting;
            deadlineMs_ = nowMs + awaitMs;
            say("Listening...");
            lastOutcome = prefix_ + "wake_listening";
            return;
        }
        runCommand(rest, conf, noSpeech, nowMs);
        return;
    }

    // Awaiting: this utterance should be the command (it may repeat the wake phrase first)
    const std::string cmdText = hasWake ? rest : text;
    if (CommandRouter::normalize(cmdText).empty()) {
        deadlineMs_ = nowMs + awaitMs;
        lastOutcome = "wake_again_waiting";
        return;
    }
    runCommand(cmdText, conf, noSpeech, nowMs);
}
