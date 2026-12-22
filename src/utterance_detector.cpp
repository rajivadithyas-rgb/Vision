#include "utterance_detector.h"

#include <algorithm>
#include <cmath>

static constexpr int kStartFrames = 3;                              // 60 ms of loud frames starts speech
static constexpr int kPreFrames = 15;                               // 300 ms lead-in so first syllables survive
static constexpr int kEndFrames = UtteranceDetector::kHangoverMs / 20;
static constexpr int kMaxSamples = 16000 * 10;                      // cut very long utterances at 10 s
static constexpr int kMinSpeechSamples = 5600;                      // ignore blips under 0.35 s (clicks, coughs)

static float rmsOf(const float* f, int n) {
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += (double)f[i] * f[i];
    return (float)std::sqrt(s / n);
}

float UtteranceDetector::calibrate(const std::vector<float>& noise) {
    if (noise.size() < (size_t)3 * kFrame) return 0.015f;
    std::vector<float> r;
    for (size_t i = 0; i + kFrame <= noise.size(); i += kFrame) r.push_back(rmsOf(&noise[i], kFrame));
    std::sort(r.begin(), r.end());
    const float p95 = r[(size_t)(0.95 * (r.size() - 1))];
    return std::min(0.08f, std::max(0.010f, p95 * 3.0f));
}

void UtteranceDetector::reset() {
    partial_.clear();
    pre_.clear();
    cur_.clear();
    inSpeech_ = false;
    aboveRun_ = silenceRun_ = 0;
}

std::vector<std::vector<float>> UtteranceDetector::feed(const std::vector<float>& samples) {
    std::vector<std::vector<float>> out;
    partial_.insert(partial_.end(), samples.begin(), samples.end());
    size_t i = 0;
    while (i + kFrame <= partial_.size()) {
        frame(&partial_[i], out);
        i += kFrame;
    }
    partial_.erase(partial_.begin(), partial_.begin() + i);
    return out;
}

void UtteranceDetector::frame(const float* f, std::vector<std::vector<float>>& out) {
    const bool loud = rmsOf(f, kFrame) > threshold_;

    if (!inSpeech_) {
        pre_.emplace_back(f, f + kFrame);
        if ((int)pre_.size() > kPreFrames) pre_.pop_front();
        aboveRun_ = loud ? aboveRun_ + 1 : 0;
        if (aboveRun_ >= kStartFrames) {
            inSpeech_ = true;
            silenceRun_ = 0;
            cur_.clear();
            for (const auto& p : pre_) cur_.insert(cur_.end(), p.begin(), p.end());
            pre_.clear();
        }
        return;
    }

    cur_.insert(cur_.end(), f, f + kFrame);
    silenceRun_ = loud ? 0 : silenceRun_ + 1;
    if (silenceRun_ >= kEndFrames || (int)cur_.size() >= kMaxSamples) {
        const int speechSamples = (int)cur_.size() - silenceRun_ * kFrame;
        if (speechSamples >= kMinSpeechSamples) out.push_back(std::move(cur_));
        cur_.clear();
        inSpeech_ = false;
        aboveRun_ = silenceRun_ = 0;
        pre_.clear();
    }
}
