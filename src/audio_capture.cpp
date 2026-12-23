#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "audio_capture.h"

#include <atomic>
#include <cmath>
#include <mutex>

struct AudioCapture::Impl {
    ma_device device{};
    bool started = false;
    std::mutex mu;
    std::vector<float> buf;
    std::atomic<bool> recording{false};
    std::atomic<float> level{0.f};
    std::atomic<bool> streaming{false};
    std::mutex smu;
    std::vector<float> stream;
};

// Runs on miniaudio's audio thread: keep it short, no allocation outside the insert.
static void onData(ma_device* dev, void* /*out*/, const void* input, ma_uint32 frames) {
    auto* impl = static_cast<AudioCapture::Impl*>(dev->pUserData);
    if (!input || frames == 0) return;
    const float* in = static_cast<const float*>(input);

    double sum = 0.0;
    for (ma_uint32 i = 0; i < frames; ++i) sum += (double)in[i] * in[i];
    impl->level = (float)std::sqrt(sum / frames);

    if (impl->streaming) {
        std::lock_guard<std::mutex> lk(impl->smu);
        const size_t cap = (size_t)AudioCapture::kSampleRate * 30;  // keep at most 30 s if nobody drains
        impl->stream.insert(impl->stream.end(), in, in + frames);
        if (impl->stream.size() > cap) impl->stream.erase(impl->stream.begin(), impl->stream.end() - cap);
    }

    if (impl->recording) {
        std::lock_guard<std::mutex> lk(impl->mu);
        const size_t cap = (size_t)AudioCapture::kSampleRate * AudioCapture::kMaxSeconds;
        if (impl->buf.size() + frames <= cap)
            impl->buf.insert(impl->buf.end(), in, in + frames);
    }
}

AudioCapture::AudioCapture() : impl_(new Impl) {}
AudioCapture::~AudioCapture() { stop(); }

bool AudioCapture::start() {
    if (impl_->started) return true;
    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = 1;
    cfg.sampleRate = kSampleRate;
    cfg.dataCallback = onData;
    cfg.pUserData = impl_.get();
    if (ma_device_init(nullptr, &cfg, &impl_->device) != MA_SUCCESS) return false;
    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        ma_device_uninit(&impl_->device);
        return false;
    }
    impl_->started = true;
    return true;
}

void AudioCapture::stop() {
    if (!impl_->started) return;
    ma_device_uninit(&impl_->device);
    impl_->started = false;
}

void AudioCapture::beginRecording() {
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        impl_->buf.clear();
    }
    impl_->recording = true;
}

std::vector<float> AudioCapture::endRecording() {
    impl_->recording = false;
    std::lock_guard<std::mutex> lk(impl_->mu);
    return std::move(impl_->buf);
}

float AudioCapture::level() const { return impl_->level; }

void AudioCapture::setStreaming(bool on) {
    if (on) {
        std::lock_guard<std::mutex> lk(impl_->smu);
        impl_->stream.clear();
    }
    impl_->streaming = on;
}

std::vector<float> AudioCapture::drain() {
    std::lock_guard<std::mutex> lk(impl_->smu);
    std::vector<float> out;
    out.swap(impl_->stream);
    return out;
}
