// Vision: hand gestures + voice commands in one program.
//   vision [model] [--dry-run] [--fast] [--no-prompt] [--vad X] [--threads N] [--log file]
// Starts LIVE (commands really run). Use --dry-run to start with nothing pressed or opened.
// Press L in the window to switch between live and dry run.
// Quit with Esc or q in the window, or Ctrl+Alt+Q from anywhere.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "gesture/gesture_pipeline.h"
#include "voice_worker.h"

#ifndef MODEL_DIR
#define MODEL_DIR "models"
#endif

static double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

static std::string clip(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n - 3) + "..."; }

int main(int argc, char** argv) {
    VoiceWorker::Config cfg;
    cfg.model = std::string(MODEL_DIR) + "/ggml-base.en.bin";
    cfg.live = true;  // the combined app starts live; risky commands still ask for a spoken "yes"
    int positional = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--live") cfg.live = true;
        else if (a == "--dry-run") cfg.live = false;
        else if (a == "--fast") cfg.fast = true;
        else if (a == "--no-prompt") cfg.prompt = false;
        else if (a == "--vad" && i + 1 < argc) cfg.vad = std::stof(argv[++i]);
        else if (a == "--threads" && i + 1 < argc) cfg.threads = std::stoi(argv[++i]);
        else if (a == "--log" && i + 1 < argc) cfg.logPath = argv[++i];
        else if (positional == 0) { cfg.model = a; ++positional; }
    }

    disablePowerThrottling();
    const std::string dir = MODEL_DIR;

    VoiceWorker voice(cfg);
    std::string error;
    if (!voice.start(error)) { std::cerr << error << "\n"; return 1; }
    std::cout << (cfg.live ? "Mode: LIVE (commands really run). Press L in the window for dry run.\n"
                           : "Mode: DRY RUN (nothing is sent). Press L in the window to go live.\n");

    std::vector<double> idleMs, busyMs;  // camera-loop time with and without whisper running
    try {
        GesturePipeline pipeline(dir);

        cv::VideoCapture cap(0);
        if (!cap.isOpened()) { std::cerr << "no camera\n"; return 1; }

        bool live = cfg.live;
        int frameCount = 0;
        cv::Mat frame;
        while (cap.read(frame)) {
            const bool busy = voice.busy();
            pipeline.process(frame, live, 50);
            (busy ? busyMs : idleMs).push_back(pipeline.frameMs());

            // voice panel under the camera image
            const VoiceStatus st = voice.status();
            const int W = frame.cols, H = frame.rows;
            const size_t maxChars = (size_t)std::max(20, W / 9);
            cv::Mat canvas;
            cv::copyMakeBorder(frame, canvas, 0, 78, 0, 0, cv::BORDER_CONSTANT, cv::Scalar(30, 30, 30));
            const cv::Scalar phaseCol = st.phase == "listening" ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255);
            cv::putText(canvas, clip("VOICE: " + st.phase, maxChars), {10, H + 20}, cv::FONT_HERSHEY_SIMPLEX, 0.55, phaseCol, 1);
            cv::putText(canvas, clip("heard: \"" + st.heard + "\"", maxChars), {10, H + 42}, cv::FONT_HERSHEY_SIMPLEX, 0.5, {255, 255, 255}, 1);
            cv::putText(canvas, clip(st.outcome, maxChars), {10, H + 64}, cv::FONT_HERSHEY_SIMPLEX, 0.5, {200, 200, 200}, 1);

            cv::imshow("vision", canvas);
            const int key = cv::waitKey(1) & 0xFF;
            if (key == 27 || key == 'q') break;
            if (key == 'l' || key == 'L') {
                live = !live;
                voice.setLive(live);
            }
            ++frameCount;
            if (frameCount > 10 && FindWindowA(nullptr, "vision") == nullptr) break;
            if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                (GetAsyncKeyState('Q') & 0x8000)) break;
        }
    } catch (const cv::Exception& e) {
        std::cerr << "OpenCV error: " << e.what() << "\n"
                  << "Check that both .onnx files are in: " << dir << "\n";
    }

    voice.stop();
    const VoiceStatus st = voice.status();
    std::cout << std::fixed << std::setprecision(1)
              << "\nVoice: " << st.utterances << " utterances, " << st.wakes << " wake phrases, "
              << st.ran << " commands run\n"
              << "Camera model time per frame: median " << median(idleMs) << " ms with whisper idle ("
              << idleMs.size() << " frames), " << median(busyMs) << " ms while whisper ran ("
              << busyMs.size() << " frames)\n";
    return 0;
}
