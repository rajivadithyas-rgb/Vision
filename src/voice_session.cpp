#include "voice_session.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

static std::string two(float v) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(2) << v;
    return o.str();
}

// Pausing only stops Vision acting on what it hears; the microphone stays on for other apps.
static const char* kPause[] = {"pause listening", "stop listening", "go to sleep", "pause vision", "stop vision"};
static const char* kResume[] = {"resume listening", "start listening", "continue listening", "wake up",
                                "resume vision"};

template <size_t N>
static bool saidOneOf(const std::string& text, const char* (&phrases)[N]) {
    const std::string n = CommandRouter::normalize(text);
    for (const char* p : phrases)
        if (CommandRouter::similarity(n, p) >= 0.90f) return true;
    return false;
}

// What Vision says aloud. Short, and never a confirm word (yes, ok, sure...): the mic must not be
// able to hear Vision's own reply as the answer to its question.
std::string VoiceSession::confirmQuestion(const std::string& label) {
    std::string s = label;
    for (const char* longer : {"Run program: ", "Open file: "}) {
        const std::string p = longer;
        if (s.compare(0, p.size(), p) == 0) s = p.substr(0, p.find(' ')) + " " + s.substr(p.size());  // "Run setup.exe"
    }
    return s + "?";
}

std::string VoiceSession::errorReply(const std::string& reason) {
    auto starts = [&](const char* p) { return reason.rfind(p, 0) == 0; };
    if (starts("no file named")) return "File not found.";
    if (starts("two files match")) return "Two files match. Say more of the name.";
    if (starts("nothing to search for")) return "Search for what?";
    if (starts("no number heard")) return "Which number?";
    if (starts("number out of range")) return "Number out of range.";
    return "Didn't catch that.";
}

bool VoiceSession::isRepeat(const std::string& label, long long nowMs) const {
    return !lastRanLabel_.empty() && label == lastRanLabel_ && nowMs - lastRanMs_ < repeatGuardMs;
}

static std::string seconds(double ms) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(1) << ms / 1000.0 << " s";
    return o.str();
}

bool VoiceSession::tryLlm(const std::string& text, const MatchResult& r, long long nowMs) {
    if (strictNow_) return false;
    if (r.reason != "no command matches well enough" && r.reason.rfind("ambiguous", 0) != 0) return false;
    if (!askLlm && llmLoading) {
        say("Didn't catch a command: " + r.reason + "; the local LLM is still loading");
        lastOutcome = prefix_ + "rejected_llm_loading: " + r.reason;
        reply("Still loading. Try again in a moment.");
        state_ = State::Idle;
        if (onResult) onResult(false);
        return true;
    }
    if (!askLlm) return false;
    if (onThinking) onThinking();
    Plan p = askLlm(text);
    const std::string took = seconds(p.reply.ms);
    if (!p.ok) {
        say("Didn't catch a command: " + r.reason + "; the local LLM: " + p.reason + " (" + took + ")");
        lastOutcome = prefix_ + "llm_rejected: " + p.reason;
        reply("Didn't catch that.");
        state_ = State::Idle;
        if (onResult) onResult(false);
        return true;
    }
    prefix_ += "llm_";
    if (isRepeat(p.label, nowMs)) {
        say("Ignored: \"" + p.label + "\" just ran (repeat guard)");
        lastOutcome = prefix_ + "ignored_repeat: " + p.label;
        state_ = State::Idle;
        return true;
    }
    if (p.confirm) {
        pendingPlan_ = p;
        pendingIsPlan_ = true;
        state_ = State::AwaitingConfirm;
        deadlineMs_ = nowMs + awaitMs;
        say("Run \"" + p.label + "\"?  Say yes to confirm.  (local LLM, " + took + ")");
        reply(confirmQuestion(p.label));
        lastOutcome = prefix_ + "confirm_asked: " + p.label;
        return true;
    }
    p.run();
    ran(p.label, nowMs);
    say("RAN: " + p.label + "  (local LLM, " + took + ")" + (dryRun ? "   [dry run: nothing was sent]" : ""));
    lastOutcome = prefix_ + "ran: " + p.label;
    state_ = State::Idle;
    if (onResult) onResult(true);
    return true;
}

// strict wake check: the first word must be exactly "vision" (no "division", no "a vision")
static bool exactWake(const std::string& text) {
    std::string t;
    for (unsigned char c : text) t += std::isalnum(c) ? (char)std::tolower(c) : ' ';
    std::istringstream is(t);
    std::string first;
    is >> first;
    return first == "vision";
}

void VoiceSession::runCommand(const std::string& text, float conf, float noSpeech, long long nowMs) {
    if (saidOneOf(text, kPause)) {
        paused_ = true;
        state_ = State::Idle;
        say("Paused. Say \"resume listening\" to continue.");
        lastOutcome = prefix_ + "paused";
        if (onResult) onResult(true);
        return;
    }
    if (saidOneOf(text, kResume)) {
        state_ = State::Idle;
        say("Already listening.");
        lastOutcome = prefix_ + "already_listening";
        if (onResult) onResult(true);
        return;
    }

    // while the speakers were playing, or whisper repeated itself, only near-perfect matches count
    const float normalScore = router_.minScore;
    if (strictNow_) router_.minScore = std::max(normalScore, strictScore);
    MatchResult r = router_.match(text, conf, noSpeech);
    router_.minScore = normalScore;
    if (r.accepted && strictNow_) prefix_ += "strict_";
    if (!r.accepted && strictNow_ && r.score >= normalScore)
        r.reason += looped_ ? " (stricter: whisper repeated itself)" : " (stricter while the PC is playing sound)";
    if (r.accepted) r.needsConfirm = r.cmd->confirm || r.action.confirm;

    if (r.accepted && isRepeat(r.label(), nowMs)) {
        say("Ignored: \"" + r.label() + "\" just ran (repeat guard)");
        lastOutcome = prefix_ + "ignored_repeat: " + r.label();
        state_ = State::Idle;
        return;
    }

    if (r.accepted && !r.needsConfirm) {
        router_.execute(r);
        ran(r.label(), nowMs);
        say("RAN: " + r.label() + (dryRun ? "   [dry run: nothing was sent]" : ""));
        lastOutcome = prefix_ + "ran: " + r.label();
        state_ = State::Idle;
        if (onResult) onResult(true);
    } else if (r.accepted && r.needsConfirm) {
        pending_ = r;
        pendingIsPlan_ = false;
        state_ = State::AwaitingConfirm;
        deadlineMs_ = nowMs + awaitMs;
        say("Run \"" + r.label() + "\"?  Say yes to confirm.");
        reply(confirmQuestion(r.label()));
        lastOutcome = prefix_ + "confirm_asked: " + r.label();
    } else if (tryLlm(text, r, nowMs)) {
        return;
    } else {
        std::string msg = "Didn't catch a command: " + r.reason;
        if (r.cmd) msg += "  (closest: " + r.cmd->name + ", score " + two(r.score) + ")";
        say(msg);
        lastOutcome = prefix_ + "rejected: " + r.reason;
        reply(errorReply(r.reason));
        state_ = State::Idle;
        if (onResult) onResult(false);
    }
}

void VoiceSession::handle(const std::string& heard, float conf, float noSpeech, long long nowMs) {
    lastOutcome.clear();
    lastReply.clear();
    prefix_.clear();

    // Whisper's repetition loop ("vision, next tab, vision, next tab, vision, ne"): keep one copy and
    // judge it strictly, because the transcript is already known to be unreliable.
    std::string once;
    looped_ = CommandRouter::collapseRepeats(heard, once);
    const std::string& text = looped_ ? once : heard;
    strictNow_ = strict || looped_;
    if (looped_) prefix_ = "loop_";

    if (state_ != State::Idle && nowMs > deadlineMs_) {
        say("(listening window expired)");
        state_ = State::Idle;
        prefix_ += "expired_then_";
    }

    std::string rest;
    const bool hasWake = CommandRouter::splitWake(text, rest);
    lastHadWake = hasWake;

    // Paused: only "resume listening" does anything. The wake phrase is optional here, because
    // resuming is harmless and whisper sometimes mishears "Vision".
    if (paused_) {
        if (saidOneOf(hasWake ? rest : text, kResume)) {
            paused_ = false;
            state_ = State::Idle;
            say("Listening again.");
            lastOutcome = "resumed";
            if (onResult) onResult(true);
        } else {
            say("(paused) ignored: \"" + text + "\"");
            lastOutcome = "ignored_paused";
        }
        return;
    }

    if (state_ == State::AwaitingConfirm) {
        const std::string n = CommandRouter::normalize(text);
        const bool yes = n == "yes" || n == "yeah" || n == "yep" || n == "confirm" || n == "do it" ||
                         n == "sure" || n == "ok" || n == "okay";
        if (yes) {
            const std::string label = pendingIsPlan_ ? pendingPlan_.label : pending_.label();
            if (pendingIsPlan_) pendingPlan_.run();
            else router_.execute(pending_);
            ran(label, nowMs);
            say("RAN: " + label + (dryRun ? "   [dry run: nothing was sent]" : ""));
            lastOutcome = std::string(pendingIsPlan_ ? "llm_" : "") + "confirmed_ran: " + label;
        } else {
            say("Cancelled.");
            reply("Cancelled.");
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
        if (strictNow_ && !exactWake(text)) {  // strict: "division" or "a vision" is not enough
            say(std::string("ignored (wake word not clear") + (looped_ ? " in a repeated transcript" : " while the PC is playing sound") + "): \"" + text + "\"");
            lastOutcome = prefix_ + "ignored_unclear_wake_strict";
            return;
        }
        if (onWake) onWake();
        if (CommandRouter::normalize(rest).empty()) {  // "vision" on its own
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
