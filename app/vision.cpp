// Vision: hand gestures and/or voice commands, with a small control panel on the side of the screen.
//   vision [model] [--mode gestures|voice|both] [--dry-run] [--no-fast] [--no-prompt] [--quiet] [--vad X]
//          [--threads N] [--log file] [--no-llm] [--scroll-speed N]
// Without --mode it asks which mode to start. Starts LIVE (commands really run); --dry-run turns that off.
// Voice: a sentence that matches none of the phrases goes to a local LLM (Ollama) if it is running; the
// LLM may only pick Vision's own commands, and risky ones still need a "yes". --no-llm turns it off.
//
// The panel stays on top and never takes the keyboard focus, so key presses from gestures and voice
// always go to the window you were using (your browser, editor, ...). Its buttons:
//   LIVE / DRY RUN   switch between really pressing keys and only showing what would happen
//   MIC              mute / unmute the microphone for every app (same as Ctrl+Alt+M)
//   HAND ON / OFF    gestures On / Off (gestures and both modes)
//   STOP             quit Vision (same as Ctrl+Alt+Q from anywhere)
//
// Gestures (redesign step 3, docs/INTERACTION_REDESIGN.md): Off at start-up. Hold an open palm 1 s, say
// "Vision, gestures on" or press HAND to turn them On: point steers the cursor, a quick OK sign clicks, an
// OK sign held still drags, open-palm swipes switch tabs, three fingers closed to a fist minimises and
// the reverse brings the window back, open palm then peace is scroll mode. Hold a fist 1 s (or show no
// hand for 10 s) for Off.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "actions.h"
#include "cursor/cursor_mode.h"
#include "gesture/gesture_pipeline.h"
#include "system_audio.h"
#include "voice_worker.h"

#ifndef MODEL_DIR
#define MODEL_DIR "models"
#endif

enum class Mode { Quit = 0, Gestures = 1, Voice = 2, Both = 3 };

static const char* kPanel = "Vision";
static const char* kPicker = "Vision - choose a mode";
static constexpr int kPanelW = 400;  // panel width in pixels; the camera image is scaled to this

static double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

static std::string clip(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n - 3) + "..."; }

static bool keyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// ---------------------------------------------------------------- buttons
struct Button {
    cv::Rect r;
    int id = 0;
};

struct Clicks {
    std::vector<Button> buttons;
    int clicked = 0;  // id of the last clicked button, 0 = none
};

static void onMouse(int event, int x, int y, int, void* data) {
    auto* c = static_cast<Clicks*>(data);
    if (event != cv::EVENT_LBUTTONUP) return;
    for (const auto& b : c->buttons)
        if (b.r.contains(cv::Point(x, y))) c->clicked = b.id;
}

static void drawButton(cv::Mat& img, const cv::Rect& r, const std::string& text, const cv::Scalar& fill,
                       double scale = 0.5) {
    cv::rectangle(img, r, fill, cv::FILLED);
    cv::rectangle(img, r, {230, 230, 230}, 1);
    int base = 0;
    const cv::Size ts = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, 1, &base);
    cv::putText(img, text, {r.x + (r.width - ts.width) / 2, r.y + (r.height + ts.height) / 2},
                cv::FONT_HERSHEY_SIMPLEX, scale, {255, 255, 255}, 1, cv::LINE_AA);
}

// ---------------------------------------------------------------- mode picker
static Mode pickMode() {
    const int W = 460, H = 300;
    Clicks clicks;
    clicks.buttons = {{{30, 70, 400, 52}, 1}, {{30, 132, 400, 52}, 2}, {{30, 194, 400, 52}, 3}};
    cv::namedWindow(kPicker, cv::WINDOW_AUTOSIZE);
    cv::setMouseCallback(kPicker, onMouse, &clicks);

    bool focused = false;
    while (true) {
        cv::Mat img(H, W, CV_8UC3, cv::Scalar(40, 34, 30));
        cv::putText(img, "Vision: choose a mode", {30, 45}, cv::FONT_HERSHEY_SIMPLEX, 0.8, {255, 255, 255}, 2, cv::LINE_AA);
        drawButton(img, clicks.buttons[0].r, "1   Gestures only   (camera)", {120, 90, 40}, 0.6);
        drawButton(img, clicks.buttons[1].r, "2   Voice only   (microphone)", {40, 110, 60}, 0.6);
        drawButton(img, clicks.buttons[2].r, "3   Both   (camera + microphone)", {90, 60, 110}, 0.6);
        cv::putText(img, "Click a mode or press 1, 2 or 3.  Esc to quit.", {30, 278}, cv::FONT_HERSHEY_SIMPLEX,
                    0.45, {200, 200, 200}, 1, cv::LINE_AA);
        cv::imshow(kPicker, img);
        if (!focused) {  // bring it in front of the console so the keys 1/2/3 work
            if (HWND h = FindWindowA(nullptr, kPicker)) SetForegroundWindow(h);
            focused = true;
        }
        const int key = cv::waitKey(30) & 0xFF;
        Mode m = Mode::Quit;
        bool done = false;
        if (key == '1' || clicks.clicked == 1) { m = Mode::Gestures; done = true; }
        else if (key == '2' || clicks.clicked == 2) { m = Mode::Voice; done = true; }
        else if (key == '3' || clicks.clicked == 3) { m = Mode::Both; done = true; }
        else if (key == 27 || key == 'q') done = true;
        else if (cv::getWindowProperty(kPicker, cv::WND_PROP_VISIBLE) < 1) done = true;  // closed with X
        if (done) {
            cv::destroyWindow(kPicker);
            cv::waitKey(1);
            return m;
        }
    }
}

// ---------------------------------------------------------------- side panel window
// Always on top, never takes the keyboard focus, not in the taskbar, docked bottom-right.
// a red band across the top: your words are being typed
static void drawTypingBanner(cv::Mat& panel, bool live) {
    cv::rectangle(panel, {0, 0, panel.cols, 34}, cv::Scalar(0, 0, 200), cv::FILLED);
    cv::putText(panel, std::string("TYPING: say \"stop typing\" to end") + (live ? "" : "  [dry run]"), {10, 24},
                cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 2, cv::LINE_AA);
}

static void dockPanel() {
    HWND h = FindWindowA(nullptr, kPanel);
    if (!h) return;
    LONG_PTR ex = GetWindowLongPtrA(h, GWL_EXSTYLE);
    SetWindowLongPtrA(h, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW);
    RECT win{}, work{};
    GetWindowRect(h, &win);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    const int w = win.right - win.left, hgt = win.bottom - win.top;
    SetWindowPos(h, HWND_TOPMOST, work.right - w - 8, work.bottom - hgt - 8, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

int main(int argc, char** argv) {
    HWND startedFrom = GetForegroundWindow();  // the terminal; focus goes back to it after setup

    VoiceWorker::Config cfg;
    cfg.model = std::string(MODEL_DIR) + "/ggml-base.en.bin";
    cfg.live = true;  // starts live; risky commands still ask for a spoken "yes"
    Mode mode = Mode::Quit;
    int scrollSpeed = 4;  // scroll mode, wheel notches per second (1-20); was 10 until 27 Dec 2026: too fast
    int positional = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--live") cfg.live = true;
        else if (a == "--dry-run") cfg.live = false;
        else if (a == "--fast") cfg.fast = true;  // the default now; kept so old shortcuts still work
        else if (a == "--no-fast") cfg.fast = false;  // whisper's full window: slower, fewer repetition loops
        else if (a == "--scroll-speed" && i + 1 < argc) scrollSpeed = std::clamp(std::atoi(argv[++i]), 1, 20);
        else if (a == "--no-prompt") cfg.prompt = false;
        else if (a == "--quiet") cfg.quiet = true;
        else if (a == "--no-llm") cfg.llm = false;
        else if (a == "--vad" && i + 1 < argc) cfg.vad = std::stof(argv[++i]);
        else if (a == "--threads" && i + 1 < argc) cfg.threads = std::stoi(argv[++i]);
        else if (a == "--log" && i + 1 < argc) cfg.logPath = argv[++i];
        else if (a == "--mode" && i + 1 < argc) {
            const std::string m = argv[++i];
            mode = m == "gestures" ? Mode::Gestures : m == "voice" ? Mode::Voice : m == "both" ? Mode::Both : Mode::Quit;
        }
        else if (positional == 0) { cfg.model = a; ++positional; }
    }

    if (mode == Mode::Quit) mode = pickMode();
    if (mode == Mode::Quit) return 0;
    const bool useGestures = mode != Mode::Voice, useVoice = mode != Mode::Gestures;

    disablePowerThrottling();
    const std::string dir = MODEL_DIR;

    std::unique_ptr<VoiceWorker> voice;
    if (useVoice) {
        std::cout << "Loading the speech model...\n";
        voice = std::make_unique<VoiceWorker>(cfg);
        std::string error;
        if (!voice->start(error)) { std::cerr << error << "\n"; return 1; }
    }
    std::cout << "Mode: " << (useGestures && useVoice ? "gestures + voice" : useGestures ? "gestures only" : "voice only")
              << ", " << (cfg.live ? "LIVE" : "DRY RUN") << ".  Stop with the STOP button or Ctrl+Alt+Q.\n";

    std::vector<double> idleMs, busyMs;  // camera-loop time with and without whisper running
    try {
        std::unique_ptr<GesturePipeline> pipeline;
        std::unique_ptr<CursorMode> cursor;  // needs the camera
        cv::VideoCapture cap;
        if (useGestures) {
            pipeline = std::make_unique<GesturePipeline>(dir);
            if (!cap.open(0)) { std::cerr << "no camera\n"; if (voice) voice->stop(); return 1; }
            cursor = std::make_unique<CursorMode>(GetSystemMetrics(SM_CXSCREEN), (int)(30 * GetDpiForSystem() / 96));
        }
        const auto t0 = std::chrono::steady_clock::now();
        auto seconds = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

        cv::namedWindow(kPanel, cv::WINDOW_AUTOSIZE);
        Clicks clicks;
        cv::setMouseCallback(kPanel, onMouse, &clicks);

        enum { kLive = 1, kMic = 2, kStop = 3, kCursor = 4 };
        bool live = cfg.live, micMuted = false, hotkeyWasDown = false, docked = false, typing = false;
        unsigned frameNo = 0;  // for slowing the hand models while dictation is transcribed
        int frameCount = 0;
        cv::Mat frame, small;
        while (true) {
            // ---- input from anywhere: Ctrl+Alt+M mic, Ctrl+Alt+Q quit
            const bool ctrlAlt = keyDown(VK_CONTROL) && keyDown(VK_MENU);
            const bool hotkeyDown = ctrlAlt && keyDown('M');
            if (hotkeyDown && !hotkeyWasDown) sysaudio::toggleMicMuted(micMuted);  // works in dry run too
            hotkeyWasDown = hotkeyDown;
            if (ctrlAlt && keyDown('Q')) break;
            if (frameCount % 15 == 0) sysaudio::micMuted(micMuted);  // also catches the gesture and other apps

            // ---- buttons
            const int clicked = clicks.clicked;
            clicks.clicked = 0;
            if (clicked == kStop) break;
            if (clicked == kLive) {
                live = !live;
                if (voice) voice->setLive(live);
            }
            if (clicked == kMic) sysaudio::toggleMicMuted(micMuted);

            // ---- cursor mode on / off: the button or a voice command
            if (clicked == kCursor && pipeline) pipeline->setOn(!pipeline->control().on());
            if (const int req = actions::takeCursorRequest()) {  // "cursor on / off": gestures On / Off
                if (pipeline) pipeline->setOn(req == 1);
                else std::cout << "Cursor mode needs the camera: start Vision in Gestures or Both mode.\n";
            }

            // ---- type mode, started and stopped by voice: gestures go Off while it runs
            const bool wasTyping = typing;
            typing = voice && actions::typingMode();
            if (typing && !wasTyping && pipeline) pipeline->setOn(false);

            // ---- camera
            cv::Mat panel;
            if (useGestures) {
                if (!cap.read(frame)) break;
                const bool busy = voice && voice->busy();
                // While whisper works (a type-mode piece or a command), run the hand models on every 3rd
                // frame only: whisper gets more of the CPU. Commands took 5-6.6 s with the camera at full
                // speed (27 Dec 2026). Not in cursor mode, where the pointer must stay smooth.
                const bool slowDown = voice && (voice->busyTyping() || (voice->busy() && !cursor->on()));
                const bool skip = slowDown && (++frameNo % 3 != 0);
                if (!skip || small.empty()) {
                    pipeline->process(frame, live, scrollSpeed * 5);  // speed value 5 = 1 notch/s
                    cursor->setOn(pipeline->control().cursorAllowed());  // the pointer works whenever gestures are On
                    (busy ? busyMs : idleMs).push_back(pipeline->frameMs());
                    const CursorMode::Frame cf =
                        cursor->update(seconds(), pipeline->handFound(), pipeline->rawSym(), pipeline->landmarks(), live);
                    cursor->draw(frame, cf);
                    cv::resize(frame, small, {kPanelW, frame.rows * kPanelW / frame.cols}, 0, 0, cv::INTER_AREA);
                }
                panel = small.clone();
                if (typing) {  // make it impossible to miss that your words are being typed
                    drawTypingBanner(panel, live);
                } else if (pipeline->control().on()) {
                    cv::rectangle(panel, {0, 0, panel.cols, 34}, cv::Scalar(200, 120, 30), cv::FILLED);
                    cv::putText(panel, std::string(pipeline->control().scrollMode() ? "SCROLL MODE" : "GESTURES ON") + (live ? "" : "  [dry run]"), {10, 24},
                                cv::FONT_HERSHEY_SIMPLEX, 0.65, {255, 255, 255}, 2, cv::LINE_AA);
                }
            } else {
                panel = cv::Mat(44, kPanelW, CV_8UC3, cv::Scalar(30, 30, 30));
                cv::putText(panel, "VISION  (voice only)", {10, 28}, cv::FONT_HERSHEY_SIMPLEX, 0.6,
                            live ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255), 1, cv::LINE_AA);
                if (typing) drawTypingBanner(panel, live);
            }

            // ---- voice lines under it
            const int voiceH = voice ? 66 : 0, buttonsH = 46;
            const int top = panel.rows;
            cv::Mat canvas;
            cv::copyMakeBorder(panel, canvas, 0, voiceH + buttonsH, 0, 0, cv::BORDER_CONSTANT, cv::Scalar(30, 30, 30));
            const size_t maxChars = 46;
            if (voice) {
                const VoiceStatus st = voice->status();
                static std::string shownLlm;  // say in the console when the local LLM is ready, or why not
                if (st.llm != shownLlm) { shownLlm = st.llm; std::cout << "Local LLM fallback: " << st.llm << "\n"; }
                const bool llmLoading = st.llm == "starting" || st.llm.rfind("loading", 0) == 0;
                const std::string phase = micMuted ? "MIC MUTED" : st.phase + (llmLoading ? "  (LLM loading)" : "");
                const cv::Scalar col = micMuted ? cv::Scalar(0, 0, 255)
                                     : st.phase == "listening" ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255);
                cv::putText(canvas, clip("VOICE: " + phase, maxChars), {8, top + 18}, cv::FONT_HERSHEY_SIMPLEX, 0.45, col, 1, cv::LINE_AA);
                cv::putText(canvas, clip("heard: \"" + st.heard + "\"", maxChars), {8, top + 38}, cv::FONT_HERSHEY_SIMPLEX, 0.42, {255, 255, 255}, 1, cv::LINE_AA);
                cv::putText(canvas, clip(st.outcome, maxChars), {8, top + 58}, cv::FONT_HERSHEY_SIMPLEX, 0.42, {200, 200, 200}, 1, cv::LINE_AA);
            }

            // ---- buttons row
            // LIVE, MIC, (CURSOR,) STOP
            const int nb = cursor ? 4 : 3;
            const int by = top + voiceH + 6, bw = (kPanelW - 8 * (nb + 1)) / nb, bh = buttonsH - 12;
            const double ts = cursor ? 0.45 : 0.5;
            auto at = [&](int i) { return cv::Rect(8 + i * (bw + 8), by, bw, bh); };
            clicks.buttons = {{at(0), kLive}, {at(1), kMic}};
            if (cursor) clicks.buttons.push_back({at(2), kCursor});
            clicks.buttons.push_back({at(nb - 1), kStop});
            drawButton(canvas, at(0), live ? "LIVE" : "DRY RUN", live ? cv::Scalar(40, 140, 40) : cv::Scalar(30, 130, 160), ts);
            drawButton(canvas, at(1), micMuted ? "MIC MUTED" : "MIC ON", micMuted ? cv::Scalar(30, 30, 180) : cv::Scalar(90, 90, 90), ts);
            if (cursor)
                drawButton(canvas, at(2), pipeline->control().on() ? "HAND ON" : "HAND OFF", pipeline->control().on() ? cv::Scalar(200, 120, 30) : cv::Scalar(90, 90, 90), ts);
            drawButton(canvas, at(nb - 1), "STOP", {40, 40, 200}, ts);

            cv::imshow(kPanel, canvas);
            const int key = cv::waitKey(useGestures ? 1 : 30) & 0xFF;  // the panel rarely has focus; keys are a bonus
            if (key == 27 || key == 'q') break;
            if (key == 'l' || key == 'L') {
                live = !live;
                if (voice) voice->setLive(live);
            }

            if (!docked) {  // after the first frame the window exists: dock it and give focus back
                dockPanel();
                if (startedFrom && IsWindow(startedFrom)) SetForegroundWindow(startedFrom);
                docked = true;
            }
            ++frameCount;
            if (frameCount > 10 && cv::getWindowProperty(kPanel, cv::WND_PROP_VISIBLE) < 1) break;  // closed with X
        }
        if (cursor && cursor->clicks()) std::cout << "\nCursor mode: " << cursor->clicks() << " clicks";
        if (cursor) cursor->setOn(false);
    } catch (const cv::Exception& e) {
        std::cerr << "OpenCV error: " << e.what() << "\n"
                  << "Check that both .onnx files are in: " << dir << "\n";
    }
    cv::destroyAllWindows();

    std::cout << std::fixed << std::setprecision(1) << "\n";
    if (voice) {
        voice->stop();
        const VoiceStatus st = voice->status();
        std::cout << "Voice: " << st.utterances << " utterances, " << st.wakes << " wake phrases, " << st.ran
                  << " commands run, " << st.strict << " heard while the PC played sound (strict mode), "
                  << st.typed << " typed in type mode\n";
    }
    if (useGestures)
        std::cout << "Camera model time per frame: median " << median(idleMs) << " ms with whisper idle ("
                  << idleMs.size() << " frames)"
                  << (useVoice ? ", " + std::to_string((int)median(busyMs)) + " ms while whisper ran (" +
                                     std::to_string(busyMs.size()) + " frames)"
                               : std::string())
                  << "\n";
    return 0;
}
