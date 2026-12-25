#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gesture/gesture_pipeline.h"

#include <algorithm>
#include <vector>

#include "gesture/gestures.h"

void disablePowerThrottling() {
    PROCESS_POWER_THROTTLING_STATE s{};
    s.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    s.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
#ifdef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
    s.ControlMask |= PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
#endif
    s.StateMask = 0;  // 0 = throttling off
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof(s));
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
}

static const int CONN[][2] = {
    {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},{5,9},{9,10},{10,11},{11,12},
    {9,13},{13,14},{14,15},{15,16},{13,17},{17,18},{18,19},{19,20},{0,17}};

GesturePipeline::GesturePipeline(const std::string& modelDir)
    : tracker_(modelDir) {}

void GesturePipeline::process(cv::Mat& frame, bool live, int speedSlider, bool paused) {
    cv::flip(frame, frame, 1);
    tm_.reset(); tm_.start();
    std::vector<cv::Point2f> lm;
    const bool found = tracker_.track(frame, lm);
    bool hasHand = false;
    Sym raw = Sym::None;
    float pinchR = 0.f, reach = 0.f;

    if (found) {
        hasHand = true;
        for (auto& c : CONN)
            cv::line(frame, lm[c[0]], lm[c[1]], {0, 255, 0}, 2);
        for (auto& p : lm) cv::circle(frame, p, 4, {0, 0, 255}, -1);
        const auto f = fingersUp(lm);
        const std::string s = "T" + std::to_string(f[0]) + " I" + std::to_string(f[1]) +
            " M" + std::to_string(f[2]) + " R" + std::to_string(f[3]) + " P" + std::to_string(f[4]);
        const cv::Point org((int)lm[0].x - 40, std::max(20, (int)lm[0].y + 30));
        cv::putText(frame, s, org, cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 255, 255}, 2);
        raw = classify(f, lm, pinchR, reach);
    }

    const float rate = std::max(1, speedSlider) / 5.0f;
    found_ = hasHand;
    raw_ = raw;
    lm_ = hasHand ? lm : std::vector<cv::Point2f>();
    if (paused) engine_.update(false, Sym::None, rate, live);  // gestures off: the engine sees no hand
    else engine_.update(hasHand, raw, rate, live);
    tm_.stop();
    frameMs_ = tm_.getTimeMilli();

    // ---- HUD
    const SequenceEngine& engine = engine_;
    const int H = frame.rows, W = frame.cols;
    cv::putText(frame, cv::format("%.1f ms", tm_.getTimeMilli()), {10, 25},
                cv::FONT_HERSHEY_SIMPLEX, 0.6, {255, 255, 0}, 2);
    cv::putText(frame, live ? "LIVE KEYS" : "DRY RUN", {W - 150, 25},
                cv::FONT_HERSHEY_SIMPLEX, 0.6, live ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255), 2);
    if (hasHand) {
        cv::putText(frame, cv::format("pinch %.2f  reach %.2f", pinchR, reach), {10, 48},
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, {200, 200, 200}, 1);
        if (engine.stable() != Sym::None)
            cv::putText(frame, kSymName[(int)engine.stable()], {10, 78},
                        cv::FONT_HERSHEY_SIMPLEX, 0.9, {255, 0, 255}, 2);
    }
    if (engine.tokenProgress() > 0.f) {
        cv::rectangle(frame, {10, 88}, {130, 98}, {255, 255, 255}, 1);
        cv::rectangle(frame, {10, 88},
                      {10 + (int)(120 * std::min(1.f, engine.tokenProgress())), 98},
                      {255, 255, 255}, -1);
    }
    if (engine.holdProgress() > 0.f) {
        const bool arming = engine.holdKind() == 1;
        const cv::Scalar col = arming ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255);
        cv::putText(frame, arming ? "ARMING..." : "DISARMING...", {10, 120},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, col, 2);
        cv::rectangle(frame, {10, 126}, {130, 138}, col, 1);
        cv::rectangle(frame, {10, 126},
                      {10 + (int)(120 * std::min(1.f, engine.holdProgress())), 138}, col, -1);
    }

    if (paused) {
        cv::putText(frame, "CURSOR MODE: point to steer, OK sign to click", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, {255, 155, 61}, 2);
    } else if (engine.scrollMode()) {
        cv::putText(frame, "SCROLL MODE: point=up  pinch=down  open palm=exit", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.55, {0, 200, 255}, 2);
        if (engine.scrollDir() != 0)
            cv::putText(frame, engine.scrollDir() > 0 ? "SCROLL UP" : "SCROLL DOWN", {10, H - 80},
                        cv::FONT_HERSHEY_SIMPLEX, 0.8, {0, 200, 255}, 2);
    } else if (engine.armed()) {
        cv::putText(frame, "ARMED  (hold fist 1s to disarm)", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 255, 0}, 2);
    } else {
        cv::putText(frame, "DISARMED  (hold open palm 1s to arm)", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 0, 255}, 2);
    }
    if (!engine.sequence().empty()) {
        std::string spaced;
        for (char ch : engine.sequence()) { spaced += ch; spaced += ' '; }
        cv::putText(frame, "SEQ: " + spaced, {10, H - 50}, cv::FONT_HERSHEY_SIMPLEX, 0.8,
                    {255, 255, 255}, 2);
    }
    const std::string msg = engine.message();
    if (!msg.empty())
        cv::putText(frame, msg, {10, H - 110}, cv::FONT_HERSHEY_SIMPLEX, 0.8, {0, 255, 255}, 2);
}
