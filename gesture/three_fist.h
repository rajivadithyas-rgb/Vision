#pragma once
// Three fingers <-> fist (redesign step 2): closing three fingers into a fist = minimise, opening a
// fist into three fingers = bring the window back. Header-only and pure logic (no camera, no
// windows), so it can be tested on made-up frames and replayed on recorded ones.
//
// A shape counts once it is seen on 2 of the last 3 frames. The change must be quick: the first
// shape held at least holdBefore, then the second shape within gapSec (blurred or unclear frames in
// between are fine).
//   - Minimise fires as soon as the fist is clear.
//   - Bring back fires only once three fingers have been held holdAfter: a hand opening from a fist
//     into an open palm passes through three fingers on the way, and that must not count.
//   - After a minimise, bring back is ignored for afterMinimise (the hand relaxing open again).
#include <deque>

#include "gesture/gestures.h"

class ThreeFist {
public:
    enum Action { None = 0, Minimise = 1, BringBack = 2 };

    struct Params {
        float holdBefore = 0.20f;    // the first shape, held at least this long
        float gapSec = 0.60f;        // the second shape must be clear within this after the first ended
        float holdAfter = 0.30f;     // three fingers held this long before bring back fires
        float afterMinimise = 1.0f;  // no bring back this soon after a minimise
        float afterBringBack = 0.5f; // no minimise this soon after a bring back
        // fresh: the first shape must not have come straight from the second, so three fingers -> fist ->
        // three fingers -> fist does one minimise, not minimise, bring back, minimise ... (user, 28 Dec 2026:
        // after a minimise, going straight back to three fingers does nothing). Open the palm or drop the
        // hand between tries.
        bool fresh = true;
        float restSec = 0.6f;        // no clear shape (hand down or relaxed) this long: start fresh
        float minShape = 0.10f;      // a shape seen for less than this is passed through, not a change
    };

    ThreeFist() = default;
    explicit ThreeFist(const Params& p) : p_(p) {}

    Action update(double t, bool hasHand, Sym raw) {
        recent_.push_back(hasHand ? raw : Sym::None);
        if (recent_.size() > 3) recent_.pop_front();
        Sym s = Sym::None;
        for (Sym c : {Sym::T, Sym::F, Sym::O, Sym::P, Sym::I, Sym::K}) {
            int n = 0;
            for (Sym r : recent_) n += r == c;
            if (n >= 2) s = c;
        }
        if (s == Sym::None) {  // unclear frames do not end or start anything; a longer rest forgets the shapes
            if (cur_ != Sym::None && t - lastClear_ > p_.restSec) cur_ = prev_ = before_ = Sym::None;
            return None;
        }

        if (s != cur_) {  // a new clear shape: it must last minShape (a hand closing can pass through peace
                          // for a frame or two), then the one before it is remembered
            if (s != cand_) { cand_ = s; candStart_ = t; }
            if (t - candStart_ < p_.minShape) return None;
            before_ = prev_;
            prev_ = cur_;
            prevStart_ = curStart_;
            prevEnd_ = lastClear_;
            cur_ = s;
            curStart_ = candStart_;
            used_ = false;
        }
        cand_ = Sym::None;
        lastClear_ = t;
        if (used_) return None;

        const bool quick = prevEnd_ - prevStart_ >= p_.holdBefore;  // the first shape was held
        const bool changedInTime = curStart_ - prevEnd_ <= p_.gapSec && !(p_.fresh && before_ == cur_);
        if (cur_ == Sym::F && prev_ == Sym::T && quick && changedInTime && t - lastBringBack_ >= p_.afterBringBack) {
            used_ = true;
            lastMinimise_ = t;
            return Minimise;
        }
        if (cur_ == Sym::T && prev_ == Sym::F && quick && changedInTime && t - curStart_ >= p_.holdAfter &&
            t - lastMinimise_ >= p_.afterMinimise) {
            used_ = true;
            lastBringBack_ = t;
            return BringBack;
        }
        return None;
    }

    void reset() { *this = ThreeFist(p_); }
    Sym shape() const { return cur_; }

private:
    Params p_;
    std::deque<Sym> recent_;
    Sym cur_ = Sym::None, prev_ = Sym::None, before_ = Sym::None;  // before_: the shape before prev_
    Sym cand_ = Sym::None;  // a new shape not yet held minShape
    double candStart_ = 0;
    double curStart_ = 0, prevStart_ = 0, prevEnd_ = 0, lastClear_ = 0;
    double lastMinimise_ = -1e9, lastBringBack_ = -1e9;
    bool used_ = false;  // this change already fired (or was checked and refused for good)
};
