#pragma once
// Cursor mode in the app: steer the mouse cursor with one finger and click with the OK sign.
//  - Steer: hold point still for a moment (anchor), move the fingertip away from that spot to move
//    the cursor that way, faster the further out; let go of point to stop (finger_steer.h).
//  - Click: let go of point and make the OK sign: one left click where the cursor is
//    (click_gesture.h). Never while steering.
//  - The cursor itself moves on its own thread, smoothly between camera frames (cursor_mover.h).
// In dry run nothing moves and nothing is clicked; the ring still shows what would happen.
// Measured with tools/cursor_check (results/cursor_runs.md). Header-only.
#include <opencv2/imgproc.hpp>

#include <vector>

#include "cursor/click_gesture.h"
#include "cursor/cursor_mover.h"
#include "cursor/finger_steer.h"
#include "gesture/gestures.h"

class CursorMode {
public:
    struct Frame {
        FingerSteer::Out steer;
        bool clicked = false;  // a click happened this frame (or would have, in dry run)
    };

    CursorMode(double screenW, int ringPx) : steer_(SteerParams{}, screenW), mover_(ringPx) {}
    ~CursorMode() { setOn(false); }

    bool on() const { return on_; }
    void setOn(bool on) {
        if (on == on_) return;
        on_ = on;
        steer_.reset();
        click_.reset();
        if (on) mover_.start();
        else mover_.stop();
    }
    int clicks() const { return clicks_; }

    // One camera frame: t in seconds, the hand (landmarks in the same image as found), live = really
    // move and click.
    Frame update(double t, bool found, Sym sym, const std::vector<cv::Point2f>& lm, bool live) {
        Frame f;
        if (!on_) return f;
        const bool point = found && sym == Sym::I && lm.size() == 21;
        const cv::Point2f tip = point ? lm[8] : cv::Point2f(0, 0);
        const float palm = point ? (float)cv::norm(lm[0] - lm[9]) : 0.f;
        f.steer = steer_.update(t, point, tip, palm);
        const bool steering = f.steer.state == FingerSteer::State::Steering;
        mover_.set(live ? f.steer.vel.x : 0.f, live ? f.steer.vel.y : 0.f,
                   steering ? CursorMover::Look::Steering : CursorMover::Look::Waiting);
        if (click_.update(t, found && sym == kClickShape, f.steer.moving)) {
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
        if (o.state == FingerSteer::State::Steering) {
            const SteerParams& p = steer_.params();
            cv::circle(img, o.anchor, (int)(p.deadZone * o.palm), {160, 160, 160}, 2, cv::LINE_AA);
            cv::circle(img, o.anchor, (int)(p.full * o.palm), {90, 90, 90}, 1, cv::LINE_AA);
            cv::line(img, o.anchor, o.tip, o.moving ? cv::Scalar(255, 155, 61) : cv::Scalar(160, 160, 160), 2, cv::LINE_AA);
        }
        if (o.state != FingerSteer::State::Idle)
            cv::circle(img, o.tip, 7, o.state == FingerSteer::State::Holding ? cv::Scalar(61, 200, 255) : cv::Scalar(255, 155, 61), -1,
                       cv::LINE_AA);
    }

private:
    FingerSteer steer_;
    ClickGesture click_;
    CursorMover mover_;
    bool on_ = false;
    int clicks_ = 0;
};
