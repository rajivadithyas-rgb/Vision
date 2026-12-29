// Vision: hand gestures and/or voice commands, with a small control panel on the side of the screen.
//   vision [model] [--mode gestures|voice|both] [--dry-run] [--no-fast] [--no-prompt] [--quiet] [--vad X]
//          [--threads N] [--log file] [--no-llm] [--scroll-speed N]
// It starts with camera and microphone both on (redesign step 5: no start-up picker). --mode voice starts
// with the camera off; --mode gestures does not load the speech model at all. Starts LIVE (commands
// really run); --dry-run turns that off.
// Voice: a sentence that matches none of the phrases goes to a local LLM (Ollama) if it is running; the
// LLM may only pick Vision's own commands, and risky ones still need a "yes". --no-llm turns it off.
//
// The panel stays on top and never takes the keyboard focus, so key presses from gestures and voice
// always go to the window you were using (your browser, editor, ...). A band across its top always
// says the state: OFF, GESTURES ON, SCROLL MODE, TYPING or CAMERA OFF. Its buttons:
//   LIVE / DRY RUN   switch between really pressing keys and only showing what would happen
//   MIC              mute / unmute the microphone for every app (same as Ctrl+Alt+M)
//   CAM ON / OFF     open / close the camera (its light goes off); gestures need it
//   HAND ON / OFF    gestures On / Off (opens the camera if it is closed)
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

enum class Mode { Gestures = 1, Voice = 2, Both = 3 };

static const char* kPanel = "Vision";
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

// ---------------------------------------------------------------- side panel window
// Always on top, never takes the keyboard focus, not in the taskbar, docked bottom-right.
// a red band across the top: your words are being typed
static void drawTypingBanner(cv::Mat& panel, bool live) {
    cv::rectangle(panel, {0, 0, panel.cols, 34}, cv::Scalar(0, 0, 200), cv::FILLED);
    cv::putText(panel, std::string("TYPING: say \"stop typing\" to end") + (live ? "" : "  [dry run]"), {10, 24},
                cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 2, cv::LINE_AA);
}

// the state band across the top, always shown (typing has its own red band)
static void drawStateBand(cv::Mat& panel, const std::string& text, const cv::Scalar& fill, bool live) {
    cv::rectangle(panel, {0, 0, panel.cols, 34}, fill, cv::FILLED);
    cv::putText(panel, text + (live ? "" : "  [dry run]"), {10, 24}, cv::FONT_HERSHEY_SIMPLEX, 0.6,
                {255, 255, 255}, 2, cv::LINE_AA);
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
    Mode mode = Mode::Both;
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
            mode = m == "gestures" ? Mode::Gestures : m == "voice" ? Mode::Voice : Mode::Both;
        }
        else if (positional == 0) { cfg.model = a; ++positional; }
    }

    const bool useVoice = mode != Mode::Gestures;
    bool camOn = mode != Mode::Voice;  // the CAM button opens / closes it while Vision runs

    disablePowerThrottling();
    const std::string dir = MODEL_DIR;

    std::unique_ptr<VoiceWorker> voice;
    if (useVoice) {
        std::cout << "Loading the speech model...\n";
        voice = std::make_unique<VoiceWorker>(cfg);
        std::string error;
        if (!voice->start(error)) { std::cerr << error << "\n"; return 1; }
    }
    std::cout << (useVoice ? "Voice on" : "No voice (--mode gestures)") << ", camera " << (camOn ? "on" : "off")
              << ", " << (cfg.live ? "LIVE" : "DRY RUN") << ".  Stop with the STOP button or Ctrl+Alt+Q.\n";

    std::vector<double> idleMs, busyMs;  // camera-loop time with and without whisper running
    bool usedCamera = false;  // for the timing lines at the end
    try {
        // The hand models are always loaded, so the camera can be switched on at any time.
        auto pipeline = std::make_unique<GesturePipeline>(dir);
        auto cursor = std::make_unique<CursorMode>(GetSystemMetrics(SM_CXSCREEN), (int)(30 * GetDpiForSystem() / 96));
        cv::VideoCapture cap;
        auto openCamera = [&] {
            if (cap.isOpened()) return true;
            if (cap.open(0)) return usedCamera = true;
            std::cout << "No camera found: gestures need one.\n";
            return false;
        };
        auto closeCamera = [&](cv::Mat& small) {  // gestures Off, pointer released, camera light off
            pipeline->setOn(false);
            cursor->setOn(false);
            cap.release();
            small.release();
        };
        if (camOn) camOn = openCamera();
        const auto t0 = std::chrono::steady_clock::now();
        auto seconds = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

        cv::namedWindow(kPanel, cv::WINDOW_AUTOSIZE);
        Clicks clicks;
        cv::setMouseCallback(kPanel, onMouse, &clicks);

        enum { kLive = 1, kMic = 2, kStop = 3, kHand = 4, kCam = 5 };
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
            if (actions::quitRequested()) {  // "Vision, lock computer" + "yes": Vision closes with the lock
                std::cout << "Computer locked: Vision closes.\n";
                break;
            }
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

            // ---- camera on / off
            if (clicked == kCam) {
                if (camOn) { closeCamera(small); camOn = false; }
                else camOn = openCamera();
            }

            // ---- gestures on / off: the HAND button or "Vision, gestures on / off" (opens the camera)
            int wantOn = clicked == kHand ? (pipeline->control().on() ? 2 : 1) : 0;
            if (const int req = actions::takeGesturesRequest()) wantOn = req;
            if (wantOn == 1 && !camOn) camOn = openCamera();
            if (wantOn && camOn) pipeline->setOn(wantOn == 1);

            // ---- type mode, started and stopped by voice: gestures go Off while it runs
            const bool wasTyping = typing;
            typing = voice && actions::typingMode();
            if (typing && !wasTyping) pipeline->setOn(false);

            // ---- camera
            cv::Mat panel;
            if (camOn) {
                if (!cap.read(frame)) {  // unplugged or taken by another app: carry on with voice
                    std::cout << "The camera stopped sending pictures: camera off.\n";
                    closeCamera(small);
                    camOn = false;
                }
            }
            if (camOn) {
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
            } else {
                panel = cv::Mat(44, kPanelW, CV_8UC3, cv::Scalar(30, 30, 30));
            }
            // the state band: always one of TYPING, SCROLL MODE, GESTURES ON, OFF, CAMERA OFF
            if (typing) drawTypingBanner(panel, live);  // impossible to miss that your words are being typed
            else if (!camOn) drawStateBand(panel, "CAMERA OFF  (CAM button for gestures)", {70, 70, 70}, live);
            else if (pipeline->control().scrollMode()) drawStateBand(panel, "SCROLL MODE", {200, 120, 30}, live);
            else if (pipeline->control().on()) drawStateBand(panel, "GESTURES ON", {200, 120, 30}, live);
            else drawStateBand(panel, "OFF  (hold an open palm 1 s)", {70, 70, 70}, live);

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
            // LIVE, MIC, CAM, HAND, STOP
            const int nb = 5;
            const int by = top + voiceH + 6, bw = (kPanelW - 6 * (nb + 1)) / nb, bh = buttonsH - 12;
            const double ts = 0.4;
            auto at = [&](int i) { return cv::Rect(6 + i * (bw + 6), by, bw, bh); };
            clicks.buttons = {{at(0), kLive}, {at(1), kMic}, {at(2), kCam}, {at(3), kHand}, {at(4), kStop}};
            const bool handOn = pipeline->control().on();
            drawButton(canvas, at(0), live ? "LIVE" : "DRY RUN", live ? cv::Scalar(40, 140, 40) : cv::Scalar(30, 130, 160), ts);
            drawButton(canvas, at(1), micMuted ? "MIC OFF" : "MIC ON", micMuted ? cv::Scalar(30, 30, 180) : cv::Scalar(90, 90, 90), ts);
            drawButton(canvas, at(2), camOn ? "CAM ON" : "CAM OFF", camOn ? cv::Scalar(140, 100, 40) : cv::Scalar(90, 90, 90), ts);
            drawButton(canvas, at(3), handOn ? "HAND ON" : "HAND OFF", handOn ? cv::Scalar(200, 120, 30) : cv::Scalar(90, 90, 90), ts);
            drawButton(canvas, at(4), "STOP", {40, 40, 200}, ts);

            cv::imshow(kPanel, canvas);
            static int shownRows = 0;  // the panel changes height when the camera opens or closes: dock again
            if (docked && canvas.rows != shownRows) dockPanel();
            shownRows = canvas.rows;
            const int key = cv::waitKey(camOn ? 1 : 30) & 0xFF;  // the panel rarely has focus; keys are a bonus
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
        if (cursor->clicks()) std::cout << "\nCursor mode: " << cursor->clicks() << " clicks";
        cursor->setOn(false);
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
    if (usedCamera)
        std::cout << "Camera model time per frame: median " << median(idleMs) << " ms with whisper idle ("
                  << idleMs.size() << " frames)"
                  << (useVoice ? ", " + std::to_string((int)median(busyMs)) + " ms while whisper ran (" +
                                     std::to_string(busyMs.size()) + " frames)"
                               : std::string())
                  << "\n";
    return 0;
}
