#pragma once
// Thin wrapper around whisper.cpp: give it 16 kHz mono float samples, get text + confidence.
#include <string>
#include <vector>

struct whisper_context;

struct SttResult {
    std::string text;
    float confidence = 0.f;    // mean probability of the words whisper chose (0..1)
    float noSpeechProb = 0.f;  // whisper's own "this was not speech" estimate (0..1)
    double ms = 0.0;           // time whisper took
    bool timedOut = false;     // true if whisper was stopped for taking too long
};

class SpeechToText {
public:
    SpeechToText() = default;
    ~SpeechToText();
    SpeechToText(const SpeechToText&) = delete;
    SpeechToText& operator=(const SpeechToText&) = delete;

    bool load(const std::string& modelPath, int threads = 4);
    // Shrinks whisper's 30 s window to fit the clip: much faster, may cost a little accuracy.
    void setFast(bool fast) { fast_ = fast; }
    // By value because short clips get padded with silence.
    SttResult transcribe(std::vector<float> samples);
    // Text shown to whisper before the audio (e.g. a list of commands) to bias what it expects to hear.
    void setPrompt(const std::string& p) { prompt_ = p; }
    void setTimeoutMs(int ms) { timeoutMs_ = ms; }  // whisper is stopped after this long

private:
    whisper_context* ctx_ = nullptr;
    int threads_ = 4;
    bool fast_ = false;
    int timeoutMs_ = 8000;
    std::string prompt_;
};
