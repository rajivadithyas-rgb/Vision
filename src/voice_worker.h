#pragma once
// The whole voice side on its own thread: microphone -> speech detector -> whisper ->
// wake phrase / command logic -> actions. The camera loop never waits for any of it.
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "audio_capture.h"
#include "command_router.h"
#include "stt.h"

struct VoiceStatus {
    std::string phase = "starting";  // what Vision is doing right now (for the display)
    std::string heard;               // last transcript
    std::string outcome;             // last decision, e.g. "RAN: Volume up"
    int utterances = 0, wakes = 0, ran = 0;
    double lastResponseMs = 0.0;     // end of speech -> decision, about
    float threshold = 0.f;           // speech detector threshold in use
};

class VoiceWorker {
public:
    struct Config {
        std::string model = "models/ggml-base.en.bin";
        int threads = 4;
        bool live = false;           // false: dry run, nothing is pressed or opened
        bool fast = false;           // shrink whisper's window for speed
        bool prompt = true;          // bias whisper toward the known commands
        float vad = -1.f;            // speech threshold override (< 0: calibrate)
        std::string logPath = "vision_log.csv";  // empty: no log
    };

    explicit VoiceWorker(const Config& cfg) : cfg_(cfg), live_(cfg.live) {}
    ~VoiceWorker() { stop(); }
    VoiceWorker(const VoiceWorker&) = delete;
    VoiceWorker& operator=(const VoiceWorker&) = delete;

    bool start(std::string& error);  // loads the model, opens the mic, starts the thread
    void stop();

    void setLive(bool live);
    bool live() const { return live_; }
    bool busy() const { return busy_; }  // whisper is transcribing right now
    VoiceStatus status() const;

private:
    void run();

    Config cfg_;
    SpeechToText stt_;
    CommandRouter router_;
    AudioCapture mic_;
    std::thread th_;
    std::atomic<bool> quit_{false}, busy_{false}, live_;
    mutable std::mutex mu_;
    VoiceStatus st_;
};
