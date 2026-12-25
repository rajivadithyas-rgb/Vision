#pragma once
// One camera frame in, gesture state out: hand detection, landmarks, symbol, sequence engine,
// and the on-screen display. Shared by the gesture app and the combined vision app.
#include <opencv2/opencv.hpp>

#include <string>
#include <vector>

#include "gesture/hand_tracker.h"
#include "gesture/sequence_engine.h"

// keep running at full speed when the window is minimized or in the background
void disablePowerThrottling();

class GesturePipeline {
public:
    // Throws cv::Exception if the two .onnx models are not in modelDir.
    explicit GesturePipeline(const std::string& modelDir);

    // frame: the raw camera image. It is flipped and drawn on in place.
    // live: gesture commands really press keys. speedSlider: 1..100, scroll speed.
    // paused: the hand is still tracked (for cursor mode) but no gesture command runs; the
    // sequence engine sees no hand, so nothing half-entered carries over.
    void process(cv::Mat& frame, bool live, int speedSlider, bool paused = false);

    // the last frame's hand, in the flipped image: for cursor mode
    bool handFound() const { return found_; }
    Sym rawSym() const { return raw_; }
    const std::vector<cv::Point2f>& landmarks() const { return lm_; }
    // the point-then-peace gesture was made: turn cursor mode on (true once per gesture)
    bool takeCursorRequest() { return engine_.takeCursorRequest(); }

    double frameMs() const { return frameMs_; }  // model + logic time of the last frame
    const SequenceEngine& engine() const { return engine_; }

private:
    HandTracker tracker_;
    SequenceEngine engine_;
    cv::TickMeter tm_;
    double frameMs_ = 0.0;
    bool found_ = false;
    Sym raw_ = Sym::None;
    std::vector<cv::Point2f> lm_;
};
