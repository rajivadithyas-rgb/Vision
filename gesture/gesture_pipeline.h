#pragma once
// One camera frame in, gesture state out: hand detection, landmarks, shape, the On / Off hand control
// (hand_control.h) and the on-screen display. It presses the keys and moves the windows the gestures
// ask for. The pointer (point to steer, OK sign to click / drag) is cursor_mode.h, run by the app
// whenever control().cursorAllowed(). Shared by the gesture app and the combined vision app.
#include <opencv2/opencv.hpp>

#include <chrono>
#include <string>
#include <vector>

#include "gesture/hand_control.h"
#include "gesture/hand_tracker.h"
#include "gesture/window_ops.h"

// keep running at full speed when the window is minimized or in the background
void disablePowerThrottling();

class GesturePipeline {
public:
    // Throws cv::Exception if the two .onnx models are not in modelDir.
    explicit GesturePipeline(const std::string& modelDir);

    // frame: the raw camera image. It is flipped and drawn on in place.
    // live: gestures really press keys and move windows. speedSlider: scroll speed, 5 = 1 notch a second.
    void process(cv::Mat& frame, bool live, int speedSlider);

    // gestures On / Off from voice or the panel
    void setOn(bool on);

    // the last frame's hand, in the flipped image: for the pointer
    bool handFound() const { return found_; }
    Sym rawSym() const { return raw_; }
    const std::vector<cv::Point2f>& landmarks() const { return lm_; }

    double frameMs() const { return frameMs_; }  // model + logic time of the last frame
    const HandControl& control() const { return control_; }
    std::string message() const { return std::chrono::steady_clock::now() < msgUntil_ ? msg_ : std::string(); }

private:
    double now() const;
    void say(const std::string& m);

    HandTracker tracker_;
    HandControl control_;
    WindowStack windows_;
    cv::TickMeter tm_;
    std::chrono::steady_clock::time_point t0_, msgUntil_{};
    std::string msg_;
    double frameMs_ = 0.0;
    bool found_ = false;
    Sym raw_ = Sym::None;
    std::vector<cv::Point2f> lm_;
};
