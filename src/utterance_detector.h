#pragma once
// Cuts a continuous 16 kHz mono stream into utterances (one per burst of speech).
// Energy based: calibrate on room noise, then "speech" = frames louder than the threshold.
#include <deque>
#include <vector>

class UtteranceDetector {
public:
    static constexpr int kFrame = 320;       // 20 ms at 16 kHz
    static constexpr int kHangoverMs = 500;  // silence that ends an utterance

    explicit UtteranceDetector(float threshold) : threshold_(threshold) {}

    // threshold from ~2 s of room noise (3x the loud end of the noise, clamped to a sane range)
    static float calibrate(const std::vector<float>& roomNoise);

    float threshold() const { return threshold_; }
    // Feed any amount of audio; returns the utterances that finished (usually zero or one).
    std::vector<std::vector<float>> feed(const std::vector<float>& samples);
    void reset();

private:
    void frame(const float* f, std::vector<std::vector<float>>& out);

    float threshold_;
    std::vector<float> partial_;             // leftover samples that don't fill a frame yet
    std::deque<std::vector<float>> pre_;     // last few quiet frames, kept as lead-in
    std::vector<float> cur_;                 // utterance being collected
    bool inSpeech_ = false;
    int aboveRun_ = 0, silenceRun_ = 0;
};
