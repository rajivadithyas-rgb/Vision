#pragma once
// Cursor mode dragging: a fist held still grabs, move the hand to drag, open the hand to drop.
// (The shape is chosen by cursor_mode.h: a fist since 27 Dec 2026, a pinch before. "pinch" below
// means "the grab shape".)
//  - Pinch and keep it still for a moment (the same rule as point: at least 0.3 s, and until the
//    fingertip has settled). Then the left button goes down: the thing under the cursor is grabbed.
//  - Keep pinching and move the hand: the cursor moves like steering with point (joystick: further
//    from where the pinch was set = faster), with the button held, so the thing is dragged.
//  - Open the fingers: the button comes up (drop).
//  - A quick pinch that is not held still does nothing, so a pinch read by mistake does not grab.
//  - The pinch may be misread for a few frames while dragging (as the OK sign, or nothing): up to
//    0.3 s of that keeps the drag going (the cursor waits), so a drag is not dropped halfway.
// Pure logic: it says when the button should go down and up; cursor_mode.h presses it. Header-only.
#include "cursor/finger_steer.h"

class DragGesture {
public:
    struct Out {
        FingerSteer::Out steer;  // movement while dragging (the pinch's own anchor)
        bool down = false;       // press the left button now (grab)
        bool up = false;         // release it now (drop)
        bool dragging = false;   // the button is held
    };

    static SteerParams params(SteerParams p = {}) {
        p.graceSec = 0.3;  // a drag survives a few misread frames
        return p;
    }

    DragGesture(double screenW, const SteerParams& p = params()) : steer_(p, screenW) {}

    // pinch: the hand is seen in the pinch shape. tip and palm: camera pixels.
    Out update(double t, bool pinch, cv::Point2f tip, float palm) {
        Out o;
        o.steer = steer_.update(t, pinch, tip, palm);
        const bool anchored = o.steer.state == FingerSteer::State::Steering;
        if (anchored && !held_) { held_ = true; o.down = true; ++drags_; }
        else if (!anchored && held_) { held_ = false; o.up = true; }
        o.dragging = held_;
        return o;
    }
    // stop now (cursor mode off): if the button is held, the caller must release it
    bool reset() {
        steer_.reset();
        const bool wasHeld = held_;
        held_ = false;
        return wasHeld;
    }
    bool dragging() const { return held_; }
    int drags() const { return drags_; }

private:
    FingerSteer steer_;
    bool held_ = false;
    int drags_ = 0;
};
