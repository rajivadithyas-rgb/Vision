#pragma once
// Turns a stream of per-frame symbols into commands.
// Arm:     hold OPEN PALM for 1 second.
// Disarm:  hold FIST for 1 second (starting from an empty sequence).
// Commands: 2-symbol sequences while armed (see the table in the constructor).
// Typing:  while armed, hold the OK SIGN (with no sequence half-entered): voice is typed, not run.
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <string>

#include "gesture/gestures.h"

class SequenceEngine {
    using Clock = std::chrono::steady_clock;
    using TP = Clock::time_point;

public:
    SequenceEngine();
    SequenceEngine(const SequenceEngine&) = delete;
    SequenceEngine& operator=(const SequenceEngine&) = delete;

    bool armed() const { return armed_; }
    bool scrollMode() const { return scrollMode_; }
    int scrollDir() const { return scrollDir_; }
    Sym stable() const { return stable_; }
    float tokenProgress() const { return candProg_; }
    float holdProgress() const { return holdProg_; }
    int holdKind() const { return holdKind_; }  // 1 = arming, 2 = disarming
    bool typing() const { return typing_; }     // OK sign held as a first symbol: dictation on
    // point then peace was made (cursor mode on): true once, then false until it is made again
    bool takeCursorRequest() { const bool r = cursorRequest_; cursorRequest_ = false; return r; }
    const std::string& sequence() const { return buf_; }
    std::string message() const { return Clock::now() < msgUntil_ ? msg_ : std::string(); }

    void update(bool hasHand, Sym raw, float scrollRate, bool live);

private:
    struct Act {
        std::string name;
        std::function<void()> fn;
    };

    static float secs(TP a, TP b) { return std::chrono::duration<float>(b - a).count(); }

    void say(const std::string& m, TP now) {
        msg_ = m;
        msgUntil_ = now + std::chrono::milliseconds(2200);
    }

    void onToken(Sym s, TP now);

    static constexpr float kTokenSec = 0.3f;       // hold a symbol this long to enter it
    static constexpr float kSeqTimeoutSec = 1.5f;  // gap that cancels a half-entered sequence
    static constexpr float kHoldSec = 1.0f;        // hold open palm / fist this long to arm / disarm

    std::map<std::string, Act> table_;
    std::deque<Sym> hist_;
    Sym stable_ = Sym::None, cand_ = Sym::None;
    bool latched_ = false, holdDone_ = false, holdValid_ = false;
    bool armed_ = false, scrollMode_ = false, live_ = false;
    bool scrollHeldPeace_ = false;  // still holding the peace that opened scroll mode
    bool cursorRequest_ = false;
    bool typeValid_ = false, typing_ = false;  // OK sign began with no sequence half-entered
    int scrollDir_ = 0, holdKind_ = 0;
    float candProg_ = 0.f, holdProg_ = 0.f, acc_ = 0.f;
    std::string buf_, msg_;
    TP candSince_{}, lastTok_{}, msgUntil_{}, last_{};
};
