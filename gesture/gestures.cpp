#include "gesture/gestures.h"

std::array<int, 5> fingersUp(const std::vector<cv::Point2f>& p) {
    auto d = [&](int a, int b) { return (float)cv::norm(p[a] - p[b]); };
    std::array<int, 5> f{};
    f[0] = d(4, 17) > d(3, 17) ? 1 : 0;  // thumb measured from the pinky base
    const int tips[4] = {8, 12, 16, 20}, pips[4] = {6, 10, 14, 18};
    for (int i = 0; i < 4; ++i) f[i + 1] = d(tips[i], 0) > d(pips[i], 0) ? 1 : 0;
    return f;
}

// Pinch tuning. Both numbers are relative to palm size (wrist to middle-finger base).
static const float kPinchDist = 0.30f;   // thumb tip to index tip must be closer than this
static const float kPinchReach = 1.05f;  // OK sign: index tip must be farther from the wrist than this
// Pinch vs fist: index tip to index base (knuckle). Measured with gesture_eval on 23 Dec 2026
// (300 frames): a fist folds the index finger (at most 0.45), a pinch keeps it half-extended
// (at least 0.52). The old test (reach > 1.05) read 11 of 149 fist frames as a pinch; this reads 1.
static const float kPinchIndexExt = 0.48f;

Sym classify(const std::array<int, 5>& f, const std::vector<cv::Point2f>& p,
             float& pinchR, float& reach) {
    const float palm = (float)cv::norm(p[0] - p[9]);
    pinchR = reach = 0.f;
    if (palm < 1.f) return Sym::None;
    pinchR = (float)cv::norm(p[4] - p[8]) / palm;
    reach = (float)cv::norm(p[8] - p[0]) / palm;

    const bool touching = pinchR < kPinchDist;                     // thumb tip on index tip
    const float indexExt = (float)cv::norm(p[8] - p[5]) / palm;    // index tip to its knuckle
    const int upMRP = f[2] + f[3] + f[4];  // middle, ring, pinky
    if (touching && reach > kPinchReach) {
        if (upMRP >= 2) return Sym::K;     // ok sign (unchanged rule)
        if (upMRP == 1) return Sym::None;  // ambiguous: ignore
    }
    // A pinch (not a fist: the index stays half-extended) is no longer a gesture (27 Dec 2026: it
    // was too easily confused with a fist). It is still told apart, so it never counts as a fist.
    if (touching && upMRP == 0 && indexExt > kPinchIndexExt) return Sym::None;
    if (f[1] && f[2] && f[3] && f[4]) return Sym::O;
    if (f[1] && f[2] && !f[3] && !f[4]) return Sym::P;
    if (f[1] && !f[2] && !f[3] && !f[4]) return Sym::I;
    if (!f[1] && !f[2] && !f[3] && !f[4]) return Sym::F;
    return Sym::None;
}
