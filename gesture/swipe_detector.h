#pragma once
// Open-palm swipes left / right, from where the palm is over time. Header-only and pure logic (no
// camera, no keys), so it can be tested on made-up paths and replayed on recorded ones.
//
// A swipe is: within kWindowSec, the palm moves sideways at least kTravel palm sizes (so it does not
// matter how far the hand is from the camera), mostly sideways (|dx| >= kDominance * |dy|), in one
// direction (it does not come back on the way), with the hand seen as an open palm in at least
// kOpenShare of the frames (a fast hand blurs, so a few unclear frames are allowed).
// After a swipe, movement the other way is the hand coming back, not a swipe, while it ends before
// passing where the swipe started (plus pastStart palm sizes), for up to returnSec. (A time limit
// alone was not enough: in the first camera run a hand that left the view on a swipe came back 1.1 s
// later and was read as a swipe the other way.)
#include <algorithm>
#include <cmath>
#include <deque>

#include "gesture/gestures.h"

class SwipeDetector {
public:
    enum Dir { None = 0, Left = -1, Right = 1 };  // in the mirrored image: Right = towards the user's right

    struct Params {
        float windowSec = 0.45f;   // the whole swipe must fit in this
        float travel = 1.8f;       // sideways distance, in palm sizes (wrist to middle-finger base)
        float dominance = 2.0f;    // sideways at least this many times the up / down movement
        float openShare = 0.5f;    // share of the window's frames seen as an open palm
        float straight = 0.8f;     // net sideways movement / total sideways path (no back and forth)
        float returnSec = 3.0f;    // after a swipe, a movement back is checked for being a return this long
        float pastStart = 1.0f;    // ... and it is a return unless it ends this many palm sizes past the start
        float againSec = 0.4f;     // and the same direction this long
        float gapSec = 0.25f;      // a hand lost for longer than this starts over
        int minFrames = 4;         // frames with a hand in the swipe
        bool startOpen = true;     // the swipe must start on an open-palm frame (not a hand still changing shape)
    };

    SwipeDetector() = default;
    explicit SwipeDetector(const Params& p) : p_(p) {}

    // One camera frame. t in seconds (any start), x / y the palm centre in pixels, palm the palm size
    // in pixels. Returns the swipe that ended on this frame, if any.
    Dir update(double t, bool hasHand, Sym sym, float x, float y, float palm) {
        if (!hasHand || palm < 1.f) {
            if (!hist_.empty() && t - hist_.back().t > p_.gapSec) hist_.clear();
            return None;
        }
        hist_.push_back({t, x, y, palm, sym == Sym::O});
        while (!hist_.empty() && t - hist_.front().t > p_.windowSec) hist_.pop_front();
        if ((int)hist_.size() < p_.minFrames) return None;

        // the earliest sample from which the movement so far is a swipe
        const Sample& now = hist_.back();
        for (size_t j = 0; j + p_.minFrames <= hist_.size(); ++j) {
            const Sample& a = hist_[j];
            if (p_.startOpen && !a.open) continue;  // a swipe starts from an open palm
            const float dx = now.x - a.x, dy = now.y - a.y;
            float palmAvg = 0.f, path = 0.f;
            int open = 0, n = 0;
            for (size_t k = j; k < hist_.size(); ++k, ++n) {
                palmAvg += hist_[k].palm;
                open += hist_[k].open ? 1 : 0;
                if (k > j) path += std::fabs(hist_[k].x - hist_[k - 1].x);
            }
            palmAvg /= (float)n;
            if (std::fabs(dx) < p_.travel * palmAvg) continue;
            if (std::fabs(dx) < p_.dominance * std::fabs(dy)) continue;
            if (path > 0.f && std::fabs(dx) / path < p_.straight) continue;
            if ((float)open / (float)n < p_.openShare) continue;
            const Dir d = dx > 0 ? Right : Left;
            const double since = t - lastT_;
            if (last_ != None && d != last_ && since < p_.returnSec &&
                (float)d * (now.x - lastStartX_) < p_.pastStart * palmAvg) return None;  // the hand coming back
            if (last_ != None && d == last_ && since < p_.againSec) return None;
            last_ = d;
            lastT_ = t;
            lastStartX_ = a.x;
            hist_.clear();
            return d;
        }
        return None;
    }

    void reset() { hist_.clear(); last_ = None; lastT_ = -1e9; }
    const Params& params() const { return p_; }

private:
    struct Sample {
        double t;
        float x, y, palm;
        bool open;
    };
    Params p_;
    std::deque<Sample> hist_;
    Dir last_ = None;
    double lastT_ = -1e9;
    float lastStartX_ = 0.f;
};

// the palm centre: wrist and the four finger bases (steadier than any one point)
inline cv::Point2f palmCentre(const std::vector<cv::Point2f>& lm) {
    return (lm[0] + lm[5] + lm[9] + lm[13] + lm[17]) * 0.2f;
}
