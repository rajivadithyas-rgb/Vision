#pragma once
// The hand's two states (redesign step 3, docs/INTERACTION_REDESIGN.md), replacing the two-shape codes.
//   Off (start-up): only an open palm held 1 s does anything (it turns gestures On).
//   On:  open palm swipe left / right  = previous / next tab
//        three fingers closed to a fist = minimise; a fist opened to three fingers = bring back
//        open palm, then peace          = scroll mode (point = up, peace = down, open palm = leave)
//        fist held 1 s                  = Off (not a fist that came from three fingers: that minimised)
//        point and the OK sign steer and click: cursor_mode.h does that, whenever cursorAllowed().
//   No hand for 10 s while On (or in scroll mode) = Off.
// Pure logic: it says what happened; gesture_pipeline.cpp presses the keys and moves the windows.
// Header-only, timed by the t passed in, so tools/hand_control_selftest can feed made-up frames fast.
#include <opencv2/core.hpp>

#include <algorithm>
#include <deque>
#include <string>

#include "gesture/gestures.h"
#include "gesture/swipe_detector.h"
#include "gesture/three_fist.h"

class HandControl {
public:
    enum class Event { None, On, Off, AutoOff, PrevTab, NextTab, Minimise, BringBack, ScrollOn, ScrollOff };

    struct Out {
        Event ev = Event::None;
        int scrollTicks = 0;  // wheel notches to send now (positive = up)
    };

    struct Params {
        float holdSec = 1.0f;       // open palm (Off -> On) and fist (On -> Off) held this long
        float tokenSec = 0.3f;      // open palm, then peace: each held this long to count
        float seqSec = 1.5f;        // ... and the peace within this after the open palm
        float autoOffSec = 10.0f;   // no hand this long while On: Off (the user's choice, 28 Dec 2026)
        float threeBeforeFist = 0.8f;  // a fist that starts this soon after three fingers was a minimise
    };

    HandControl() = default;
    explicit HandControl(const Params& p) : p_(p) {}

    bool on() const { return on_; }
    bool scrollMode() const { return scrollMode_; }
    int scrollDir() const { return scrollDir_; }
    bool cursorAllowed() const { return on_ && !scrollMode_; }  // point steers, OK clicks / drags
    Sym stable() const { return stable_; }
    float holdProgress() const { return holdProg_; }
    int holdKind() const { return holdKind_; }  // 1 = turning On, 2 = turning Off

    // voice or the panel button
    void setOn(bool on, double t) {
        if (on == on_) return;
        if (on) turnOn(t); else turnOff();
    }

    // One camera frame. palmC / palm: palm centre and size (wrist to middle-finger base) in pixels.
    // scrollRate: wheel notches a second in scroll mode.
    Out update(double t, bool hasHand, Sym raw, cv::Point2f palmC, float palm, float scrollRate) {
        Out o;
        const double dt = std::min(0.1, last_ < 0 ? 0.0 : t - last_);
        last_ = t;
        if (hasHand) lastHand_ = t;
        if (hasHand && raw == Sym::T) lastThree_ = t;

        // a shape is "stable" when it wins 4 of the last 5 frames
        hist_.push_back(hasHand ? raw : Sym::None);
        if (hist_.size() > 5) hist_.pop_front();
        int cnt[(int)Sym::Count] = {};
        for (Sym s : hist_) ++cnt[(int)s];
        stable_ = Sym::None;
        for (int i = 1; i < (int)Sym::Count; ++i) if (cnt[i] >= 4) stable_ = (Sym)i;
        if (stable_ != cand_) {
            cand_ = stable_;
            candSince_ = t;
            holdDone_ = false;
            latched_ = false;
            // a fist only turns Off if it did not come from three fingers (that was a minimise)
            fistValid_ = stable_ == Sym::F && on_ && !scrollMode_ && t - lastThree_ > p_.threeBeforeFist;
        }
        const double held = t - candSince_;

        // ---- Off: only the open-palm hold
        holdProg_ = 0.f;
        holdKind_ = 0;
        if (!on_) {
            if (stable_ == Sym::O && !holdDone_) {
                holdProg_ = (float)(held / p_.holdSec);
                holdKind_ = 1;
                if (held >= p_.holdSec) { holdDone_ = latched_ = true; turnOn(t); o.ev = Event::On; }
            }
            return o;
        }

        // ---- On: no hand for a while
        if (t - lastHand_ >= p_.autoOffSec) { turnOff(); o.ev = Event::AutoOff; return o; }

        // ---- scroll mode: point = up, peace = down (not the peace that opened it, until it changes),
        // open palm held tokenSec = leave. The fist does not turn Off here (as before the redesign).
        if (scrollMode_) {
            scrollDir_ = 0;
            if (stable_ != Sym::P) scrollHeldPeace_ = false;
            if (stable_ == Sym::O && held >= p_.tokenSec) {
                scrollMode_ = false;
                resetGestures();
                latched_ = true;  // the palm that left is not the start of "open palm, then peace"
                o.ev = Event::ScrollOff;
                return o;
            }
            if (stable_ == Sym::I) scrollDir_ = 1;
            else if (stable_ == Sym::P && !scrollHeldPeace_) scrollDir_ = -1;
            if (scrollDir_ != 0) {
                acc_ += (float)(scrollDir_ * scrollRate * dt);
                o.scrollTicks = (int)acc_;
                acc_ -= (float)o.scrollTicks;
            } else {
                acc_ = 0.f;
            }
            return o;
        }

        // ---- fist held: Off
        if (stable_ == Sym::F && fistValid_ && !holdDone_) {
            holdProg_ = (float)(held / p_.holdSec);
            holdKind_ = 2;
            if (held >= p_.holdSec) { holdDone_ = true; turnOff(); o.ev = Event::Off; return o; }
        }

        // ---- open palm, then peace: scroll mode
        if (!latched_ && held >= p_.tokenSec) {
            latched_ = true;
            if (stable_ == Sym::O) palmToken_ = t;
            else if (stable_ == Sym::P && t - palmToken_ <= p_.seqSec) {
                scrollMode_ = true;
                scrollHeldPeace_ = true;
                acc_ = 0.f;
                palmToken_ = -1e9;
                o.ev = Event::ScrollOn;
                return o;
            } else if (stable_ != Sym::None) {
                palmToken_ = -1e9;  // another shape in between: no longer "open palm, then peace"
            }
        }

        // ---- swipes and three fingers <-> fist
        const SwipeDetector::Dir d = swipe_.update(t, hasHand, raw, palmC.x, palmC.y, palm);
        if (d != SwipeDetector::None) {
            palmToken_ = -1e9;  // a swipe is not the start of "open palm, then peace"
            o.ev = d == SwipeDetector::Right ? Event::NextTab : Event::PrevTab;
            return o;
        }
        const ThreeFist::Action a = three_.update(t, hasHand, raw);
        if (a == ThreeFist::Minimise) o.ev = Event::Minimise;
        else if (a == ThreeFist::BringBack) o.ev = Event::BringBack;
        return o;
    }

private:
    void turnOn(double t) {
        on_ = true;
        scrollMode_ = false;
        lastHand_ = t;
        palmToken_ = -1e9;
        resetGestures();
    }
    void turnOff() {
        on_ = false;
        scrollMode_ = false;
        scrollDir_ = 0;
        resetGestures();
    }
    void resetGestures() {
        swipe_.reset();
        three_.reset();
        scrollDir_ = 0;
        acc_ = 0.f;
        fistValid_ = false;
    }

    Params p_;
    SwipeDetector swipe_;
    ThreeFist three_;
    std::deque<Sym> hist_;
    Sym stable_ = Sym::None, cand_ = Sym::None;
    double candSince_ = 0, last_ = -1, lastHand_ = 0, lastThree_ = -1e9, palmToken_ = -1e9;
    bool on_ = false, scrollMode_ = false, scrollHeldPeace_ = false;
    bool holdDone_ = false, latched_ = false, fistValid_ = false;
    int scrollDir_ = 0, holdKind_ = 0;
    float holdProg_ = 0.f, acc_ = 0.f;
};
