#pragma once
// One camera frame in, gesture state out: hand detection, landmarks, symbol, sequence engine,
// and the on-screen display. Shared by the gesture app and the combined vision app.
#include <opencv2/opencv.hpp>

#include <string>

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
    void process(cv::Mat& frame, bool live, int speedSlider);

    double frameMs() const { return frameMs_; }  // model + logic time of the last frame
    const SequenceEngine& engine() const { return engine_; }

private:
    PalmDetector palmDet_;
    HandPose handPose_;
    SequenceEngine engine_;
    cv::TickMeter tm_;
    double frameMs_ = 0.0;
};
