#pragma once
// The pointer in the app (whenever gestures are On, outside scroll mode): steer the mouse cursor
// with one finger, click and drag with the OK sign.
//  - Steer: hold point still for a moment (anchor), move the fingertip away from that spot to move
//    the cursor that way, faster the further out; let go of point to stop (finger_steer.h).
//  - Click: let go of point and make a quick OK sign: one left click where the cursor is, when the
//    sign is let go (ClickOnRelease in click_gesture.h). Never while steering or dragging.
//  - Drag: make the OK sign and hold it still about half a second: the left button goes down; move
//    the hand in the sign to drag; open the hand to drop (drag_gesture.h). It was a fist until
//    28 Dec 2026 (a held fist now turns gestures Off), a pinch before 27 Dec. The sign is tracked by
//    the middle finger's base, which is steady.
//  - The cursor itself moves on its own thread, smoothly between camera frames (cursor_mover.h).
// In dry run nothing moves, nothing is clicked and the button is never pressed; the ring still
// shows what would happen. Measured with tools/cursor_check (results/cursor_runs.md). Header-only.
#include <opencv2/imgproc.hpp>

#include <vector>

#include "cursor/click_gesture.h"
#include "cursor/cursor_mover.h"
#include "cursor/drag_gesture.h"
#include "cursor/finger_steer.h"
#include "gesture/gestures.h"

// Presses (down) or releases (up) the left mouse button where the cursor is.
inline void sendLeftButton(bool down) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    SendInput(1, &in, sizeof(INPUT));
}

class CursorMode {
public:
    struct Frame {
        FingerSteer::Out steer;  // the movement shown: pointing, or the fist while dragging
        bool clicked = false;    // a click happened this frame (or would have, in dry run)
        bool dragging = false;   // the button is held (or would be, in dry run)
    };

    CursorMode(double screenW, int ringPx) : steer_(SteerParams{}, screenW), drag_(screenW, dragParams()), mover_(ringPx) {}

    // a drag grabs only after the OK sign has been held still 0.5 s, so a quick OK sign is a click
    static SteerParams dragParams() {
        SteerParams p = DragGesture::params();
        p.holdSec = 0.5;
        return p;
    }
    ~CursorMode() { setOn(false); }

    bool on() const { return on_; }
    void setOn(bool on) {
        if (on == on_) return;
        on_ = on;
        steer_.reset();
        click_.reset();
        drag_.reset();
        release();  // never leave the button held
        if (on) mover_.start();
        else mover_.stop();
    }
    int clicks() const { return clicks_; }
    int drags() const { return drag_.drags(); }

    // One camera frame: t in seconds, the hand (landmarks in the same image as found), live = really
    // move, click and drag.
    Frame update(double t, bool found, Sym sym, const std::vector<cv::Point2f>& lm, bool live) {
        Frame f;
        if (!on_) return f;
        const bool hand = found && lm.size() == 21;
        const cv::Point2f tip = hand ? lm[8] : cv::Point2f(0, 0);
        const float palm = hand ? (float)cv::norm(lm[0] - lm[9]) : 0.f;
        const FingerSteer::Out point = steer_.update(t, hand && sym == Sym::I, tip, palm);
        const cv::Point2f grip = hand ? lm[9] : cv::Point2f(0, 0);  // middle finger base: steady
        const bool ok = hand && sym == kClickShape;
        const DragGesture::Out drag = drag_.update(t, ok, grip, palm);
        if (drag.down && live) { sendLeftButton(true); held_ = true; }
        if (drag.up) release();
        if (!live) release();  // switched to dry run in the middle of a drag
        f.dragging = drag.dragging;
        f.steer = drag.dragging || drag.steer.state != FingerSteer::State::Idle ? drag.steer : point;

        const bool moving = f.steer.state == FingerSteer::State::Steering;
        mover_.set(live ? f.steer.vel.x : 0.f, live ? f.steer.vel.y : 0.f,
                   moving ? CursorMover::Look::Steering : CursorMover::Look::Waiting);
        if (click_.update(t, ok, point.moving, drag.dragging)) {
            f.clicked = true;
            ++clicks_;
            if (live) sendLeftClick();
        }
        return f;
    }

    // the anchor, the dead zone and the fingertip, drawn on the camera image
    void draw(cv::Mat& img, const Frame& f) const {
        if (!on_) return;
        const FingerSteer::Out& o = f.steer;
        const cv::Scalar active = f.dragging ? cv::Scalar(94, 197, 34) : cv::Scalar(255, 155, 61);  // green dragging, blue steering
        if (o.state == FingerSteer::State::Steering) {
            const SteerParams& p = steer_.params();
            cv::circle(img, o.anchor, (int)(p.deadZone * o.palm), {160, 160, 160}, 2, cv::LINE_AA);
            cv::circle(img, o.anchor, (int)(p.full * o.palm), {90, 90, 90}, 1, cv::LINE_AA);
            cv::line(img, o.anchor, o.tip, o.moving ? active : cv::Scalar(160, 160, 160), 2, cv::LINE_AA);
        }
        if (o.state != FingerSteer::State::Idle)
            cv::circle(img, o.tip, 7, o.state == FingerSteer::State::Holding ? cv::Scalar(61, 200, 255) : active, -1, cv::LINE_AA);
    }

private:
    void release() {
        if (held_) sendLeftButton(false);
        held_ = false;
    }

    FingerSteer steer_;
    ClickOnRelease click_;
    DragGesture drag_;
    CursorMover mover_;
    bool on_ = false, held_ = false;  // held_: the real button is down (sent by us)
    int clicks_ = 0;
};
