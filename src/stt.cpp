#include "stt.h"
#include "whisper.h"

#include <algorithm>
#include <cctype>
#include <chrono>

SpeechToText::~SpeechToText() {
    if (ctx_) whisper_free(ctx_);
}

bool SpeechToText::load(const std::string& modelPath, int threads) {
    threads_ = std::max(1, threads);
    whisper_context_params cp = whisper_context_default_params();
    cp.use_gpu = false;  // Intel iGPU: CPU is the reliable path
    ctx_ = whisper_init_from_file_with_params(modelPath.c_str(), cp);
    return ctx_ != nullptr;
}

// whisper calls this regularly; returning true makes it stop
static bool shouldAbort(void* data) {
    return std::chrono::steady_clock::now() > *static_cast<std::chrono::steady_clock::time_point*>(data);
}

static std::string trim(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

SttResult SpeechToText::transcribe(std::vector<float> samples) {
    SttResult res;
    if (!ctx_) return res;

    // Speech is at most ~4-5 tokens per second. A cap that fits the clip stops whisper's
    // repetition loops ("vision, vision, vision, ...") early instead of letting them fill 64 tokens.
    const double seconds = samples.size() / 16000.0;
    const int tokenCap = std::clamp((int)(seconds * 6.0) + 8, 12, 64);

    // whisper rejects clips shorter than 1 s, so pad short ones with silence
    const size_t minSamples = 16000 + 1600;
    if (samples.size() < minSamples) samples.resize(minSamples, 0.f);

    whisper_full_params p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads = threads_;
    p.language = "en";
    p.translate = false;
    p.no_context = true;
    p.print_progress = false;
    p.print_realtime = false;
    p.print_special = false;
    p.print_timestamps = false;
    p.temperature_inc = 0.0f;  // no re-decoding at higher randomness: that made unclear audio very slow
    if (!prompt_.empty()) p.initial_prompt = prompt_.c_str();
    p.max_tokens = tokenCap;   // fits the clip length (see above); at most 64
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs_);
    p.abort_callback = shouldAbort;
    p.abort_callback_user_data = &deadline;
    if (fast_) {
        // 50 encoder frames per second of audio, plus headroom, rounded up to a multiple of 64
        int n = (int)(samples.size() / 16000.0 * 50.0) + 100;
        n = ((n + 63) / 64) * 64;
        p.audio_ctx = std::min(n, 1500);
    }

    const auto t0 = std::chrono::steady_clock::now();
    const int rc = whisper_full(ctx_, p, samples.data(), (int)samples.size());
    const auto t1 = std::chrono::steady_clock::now();
    res.ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    if (rc != 0) {
        res.timedOut = std::chrono::steady_clock::now() > deadline;
        return res;
    }

    std::string text;
    double probSum = 0.0;
    int probCount = 0;
    float noSpeech = 0.f;
    const int n = whisper_full_n_segments(ctx_);
    for (int i = 0; i < n; ++i) {
        text += whisper_full_get_segment_text(ctx_, i);
        noSpeech = std::max(noSpeech, whisper_full_get_segment_no_speech_prob(ctx_, i));
        const int nt = whisper_full_n_tokens(ctx_, i);
        for (int j = 0; j < nt; ++j) {
            const whisper_token_data td = whisper_full_get_token_data(ctx_, i, j);
            if (td.id >= whisper_token_eot(ctx_)) continue;  // skip special tokens
            probSum += td.p;
            ++probCount;
        }
    }

    res.text = trim(text);
    if (res.text == "[BLANK_AUDIO]") res.text.clear();  // whisper's marker for "heard nothing"
    res.confidence = probCount ? (float)(probSum / probCount) : 0.f;
    res.noSpeechProb = noSpeech;
    return res;
}
