#pragma once
// Microphone capture at 16 kHz mono float (what whisper.cpp wants).
// miniaudio does the device handling and resampling for us.
#include <memory>
#include <vector>

class AudioCapture {
public:
    struct Impl;  // defined in audio_capture.cpp

    AudioCapture();
    ~AudioCapture();
    AudioCapture(const AudioCapture&) = delete;
    AudioCapture& operator=(const AudioCapture&) = delete;

    bool start();                          // open the default mic and keep it running
    void stop();
    void beginRecording();                 // clear the buffer and start collecting samples
    std::vector<float> endRecording();     // stop collecting and return the samples
    float level() const;                   // RMS of the most recent audio block (0..1)
    void setStreaming(bool on);            // keep all incoming audio for drain() (hands-free mode)
    std::vector<float> drain();            // everything captured since the last drain

    static constexpr int kSampleRate = 16000;
    static constexpr int kMaxSeconds = 30; // hard cap so a stuck recording can't eat RAM

private:
    std::unique_ptr<Impl> impl_;
};
