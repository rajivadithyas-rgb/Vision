#pragma once
// Cursor mode steering: point at the camera and hold the shape still for a moment (at least
// 0.3 s, and until the fingertip has stopped moving); where the fingertip is then becomes the anchor. Moving the fingertip away from the anchor moves the cursor
// that way, faster the further out (like a joystick). A small dead zone around the anchor keeps
// hand wobble from moving it, and the speed grows gently near the anchor so small buttons can be
// reached. Letting go of the point shape (or losing the hand) stops the cursor at once.
//
// Distances are in palm sizes (wrist to the middle finger's base), so it behaves the same near the
// camera and far from it. No Windows code here: cursor_mover.h moves the real cursor. Header-only.
#include <opencv2/core.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "gesture/one_euro.h"

struct SteerParams {
    double holdSec = 0.3;    // point held this long before the anchor is set
    double graceSec = 0.15;  // point lost for less than this (a missed frame or two) keeps the anchor
    double steadySec = 0.2;  // and the fingertip has stayed within steadyTol for this long (not still rising into place)
    double steadyTol = 0.05; // palm sizes
    double deadZone = 0.12;  // palm sizes: closer to the anchor than this, the cursor stays still
    double full = 0.8;       // palm sizes: this far from the anchor (or more), full speed
    double speed = 1.0;      // full speed, in screen widths per second
    double curve = 2.0;      // 1: speed grows evenly with distance; 2: gentle near the anchor
};

class FingerSteer {
public:
    enum class State { Idle, Holding, Steering };
    struct Out {
        State state = State::Idle;
        bool moving = false;          // the cursor is being moved this frame
        cv::Point2f vel{0, 0};        // screen pixels per second
        cv::Point2f offset{0, 0};     // fingertip from the anchor, palm sizes
        float dist = 0;               // length of offset
        cv::Point2f tip{0, 0}, anchor{0, 0};  // camera pixels (smoothed tip)
        float palm = 0;               // camera pixels
    };

    FingerSteer(const SteerParams& p, double screenW) : p_(p), screenW_(screenW) {}
    const SteerParams& params() const { return p_; }

    // t: seconds. point: a hand is seen and it is the point shape. tip and palm: camera pixels.
    Out update(double t, bool point, cv::Point2f tip, float palm) {
        const double dt = lastT_ < 0 ? 0 : t - lastT_;
        lastT_ = t;
        Out o;
        if (point && palm > 1.f) {
            lastPoint_ = t;
            tip_ = {(float)fx_.filter(tip.x, dt), (float)fy_.filter(tip.y, dt)};
            palm_ = palm_ <= 0 ? palm : palm_ + (float)std::min(1.0, dt / 0.2) * (palm - palm_);
            if (state_ == State::Idle) { state_ = State::Holding; holdStart_ = t; recent_.clear(); }
            if (state_ == State::Holding) {
                recent_.push_back({t, tip_});
                while (recent_.size() > 2 && t - recent_[1].first >= p_.steadySec) recent_.erase(recent_.begin());
            }
            if (state_ == State::Holding && t - holdStart_ >= p_.holdSec && steady()) {
                state_ = State::Steering;
                anchor_ = tip_;
                ++anchors_;
            } else if (state_ == State::Steering && gap_) {
                ++gaps_;  // came back within the grace time: same anchor
            }
            gap_ = false;
        } else if (state_ != State::Idle) {
            if (t - lastPoint_ > p_.graceSec) {
                if (state_ == State::Steering) ++releases_;
                idle();
            } else {
                gap_ = true;
            }
        }
        o.state = state_;
        o.tip = tip_;
        o.palm = palm_;
        if (state_ == State::Steering) {
            o.anchor = anchor_;
            o.offset = (tip_ - anchor_) * (1.f / palm_);
            o.dist = (float)std::hypot(o.offset.x, o.offset.y);
            if (!gap_) o.vel = velocity(o.offset, o.dist);
            o.moving = o.vel.x != 0 || o.vel.y != 0;
        }
        return o;
    }

    // speed for a fingertip offset (palm sizes), in screen pixels per second
    cv::Point2f velocity(cv::Point2f off, float d) const {
        if (d <= p_.deadZone) return {0, 0};
        const double k = std::pow(std::min(1.0, (d - p_.deadZone) / (p_.full - p_.deadZone)), p_.curve);
        const double v = p_.speed * screenW_ * k;
        return {(float)(v * off.x / d), (float)(v * off.y / d)};
    }

    void reset() { idle(); lastT_ = -1; }
    int anchors() const { return anchors_; }    // times an anchor was set
    int gaps() const { return gaps_; }          // short losses of the point shape that kept the anchor
    int releases() const { return releases_; }  // steering ended (point let go or lost for longer)

private:
    // the smoothed fingertip has stayed in a small circle for the last steadySec: the finger has
    // arrived where it is going, so the anchor is not set while it is still rising into place
    bool steady() const {
        if (recent_.empty() || recent_.back().first - recent_.front().first < p_.steadySec - 1e-6) return false;
        float lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f;
        for (const auto& r : recent_) {
            lx = std::min(lx, r.second.x); hx = std::max(hx, r.second.x);
            ly = std::min(ly, r.second.y); hy = std::max(hy, r.second.y);
        }
        return std::max(hx - lx, hy - ly) <= p_.steadyTol * palm_;
    }

    void idle() {
        state_ = State::Idle;
        gap_ = false;
        fx_.reset();
        fy_.reset();
        palm_ = 0;
    }

    SteerParams p_;
    double screenW_;
    State state_ = State::Idle;
    double lastT_ = -1, lastPoint_ = -1, holdStart_ = 0;
    bool gap_ = false;
    OneEuro fx_{1.0, 0.02}, fy_{1.0, 0.02};  // fingertip, camera pixels
    cv::Point2f tip_{0, 0}, anchor_{0, 0};
    float palm_ = 0;
    std::vector<std::pair<double, cv::Point2f>> recent_;  // smoothed fingertip while holding
    int anchors_ = 0, gaps_ = 0, releases_ = 0;
};
