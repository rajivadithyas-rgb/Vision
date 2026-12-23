#pragma once
// The whole voice side on its own thread: microphone -> speech detector -> whisper ->
// wake phrase / command logic -> actions. The camera loop never waits for any of it.
#include <atomic>
#include <chrono>
#include <deque>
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
    int utterances = 0, wakes = 0, ran = 0, strict = 0;  // strict: heard while the PC played sound
    int typed = 0;                   // pieces typed in type mode (text, new line, delete)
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
        bool quiet = false;          // true: beeps only, no spoken replies
        float speakerPeak = 0.02f;   // PC output louder than this while you speak = "audio playing" -> strict mode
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
    bool busyTyping() const { return busyTyping_; }  // ... a type-mode piece (the camera can slow down)
    // Type mode: call every camera frame with "is the OK sign held". Anything said while it was
    // held (even partly) is typed instead of being treated as a command.
    void setTypeHold(bool held);
    VoiceStatus status() const;

private:
    void run();
    void meterLoop();                               // samples the speaker level every 20 ms
    long long nowMs() const;                        // ms since start
    bool speakerActive(long long fromMs, long long toMs) const;  // was the PC playing sound then?
    bool typeHeld(long long fromMs, long long toMs) const;       // was the OK sign held then?

    Config cfg_;
    SpeechToText stt_;
    CommandRouter router_;
    AudioCapture mic_;
    std::thread th_, meterTh_;
    std::chrono::steady_clock::time_point t0_ = std::chrono::steady_clock::now();
    mutable std::mutex meterMu_;
    std::deque<std::pair<long long, float>> peaks_;  // (ms, output peak), last ~15 s
    std::deque<std::pair<long long, long long>> beeps_;  // our own beeps (from, to ms): not "audio playing"
    std::deque<std::pair<long long, long long>> typeHolds_;  // OK sign held (from, to ms; to = -1 while held)
    std::string commandPrompt_;  // the whisper prompt for commands (type mode uses none)
    std::atomic<bool> quit_{false}, busy_{false}, busyTyping_{false}, live_;
    mutable std::mutex mu_;
    VoiceStatus st_;
};
