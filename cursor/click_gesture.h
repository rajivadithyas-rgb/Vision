#pragma once
// Cursor mode clicking: the OK sign (thumb and index finger touching, the other three fingers up)
// is a left click where the cursor is. It was a pinch at first; the OK sign was chosen because it
// felt easier to make.
//  - The sign must be seen on every frame for holdSec (0.15 s), so a single misread frame (for
//    example while the hand changes from point to the sign) never clicks.
//  - One click per sign: after a click the hand has to leave the sign for releaseSec (0.25 s)
//    before the next one can happen.
//  - No click while the cursor is being steered: the sign only counts once steering has stopped.
// No Windows code in ClickGesture; sendLeftClick() presses the real button. Header-only.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gesture/gestures.h"

inline constexpr Sym kClickShape = Sym::K;  // the OK sign

struct ClickParams {
    double holdSec = 0.15;
    double releaseSec = 0.25;
};

class ClickGesture {
public:
    explicit ClickGesture(const ClickParams& p = {}) : p_(p) {}

    // shown: the hand is seen in the click shape. steering: the cursor is being steered (point).
    // Returns true on the frame the click should happen.
    bool update(double t, bool shown, bool steering) {
        if (shown && !steering) {
            if (since_ < 0) since_ = t;
            away_ = -1;
            if (ready_ && t - since_ >= p_.holdSec) {
                ready_ = false;
                ++clicks_;
                return true;
            }
        } else {
            since_ = -1;
            if (!ready_) {
                if (away_ < 0) away_ = t;
                if (t - away_ >= p_.releaseSec) ready_ = true;
            }
        }
        return false;
    }
    bool holding() const { return since_ >= 0; }  // the sign is being held (not yet a click, or already clicked)
    int clicks() const { return clicks_; }
    void reset() { since_ = away_ = -1; ready_ = true; }

private:
    ClickParams p_;
    double since_ = -1, away_ = -1;
    bool ready_ = true;
    int clicks_ = 0;
};

// Redesign step 3 (user's choice, 28 Dec 2026): the OK sign both clicks and drags, so the click
// happens when the sign is let go. A quick OK sign (seen minSec to maxSec) = click; one held still
// long enough to grab is a drag instead (no click); one held longer than maxSec without grabbing
// does nothing. Up to releaseSec of other frames inside the sign (a misread) do not end it.
struct ReleaseClickParams {
    double minSec = 0.12;
    double maxSec = 0.8;
    double releaseSec = 0.1;
};

class ClickOnRelease {
public:
    explicit ClickOnRelease(const ReleaseClickParams& p = {}) : p_(p) {}

    // shown: the hand is in the OK sign. steering: the cursor is being steered (point).
    // grabbed: the sign has started a drag. Returns true on the frame the click should happen.
    bool update(double t, bool shown, bool steering, bool grabbed) {
        if (since_ >= 0 && grabbed) spoiled_ = true;
        if (shown && !steering) {
            if (since_ < 0) { since_ = t; spoiled_ = grabbed; }
            last_ = t;
            return false;
        }
        if (since_ < 0 || t - last_ < p_.releaseSec) return false;
        const double held = last_ - since_;
        since_ = -1;
        if (spoiled_ || held < p_.minSec || held > p_.maxSec) return false;
        ++clicks_;
        return true;
    }
    bool holding() const { return since_ >= 0; }
    int clicks() const { return clicks_; }
    void reset() { since_ = last_ = -1; spoiled_ = false; }

private:
    ReleaseClickParams p_;
    double since_ = -1, last_ = -1;
    bool spoiled_ = false;
    int clicks_ = 0;
};

// Presses and releases the left mouse button where the cursor is.
inline void sendLeftClick() {
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof(INPUT));
}
