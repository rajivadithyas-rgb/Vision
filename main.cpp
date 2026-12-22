// Hand gesture control: camera loop and on-screen display.
// The work itself lives in gesture/ (hand_tracker.h, gestures.*, sequence_engine.*).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <opencv2/opencv.hpp>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

#include "gesture/gestures.h"
#include "gesture/hand_tracker.h"
#include "gesture/sequence_engine.h"

#ifndef MODEL_DIR
#define MODEL_DIR "models"
#endif

// keep running at full speed when the window is minimized or in the background
static void disablePowerThrottling() {
    PROCESS_POWER_THROTTLING_STATE s{};
    s.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    s.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
#ifdef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
    s.ControlMask |= PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
#endif
    s.StateMask = 0;  // 0 = throttling off
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof(s));
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
}

// ---------------------------------------------------------------- main
int main() {
    disablePowerThrottling();
    const std::string dir = MODEL_DIR;
    try {
        PalmDetector palmDet(dir + "/palm_detection_mediapipe_2023feb.onnx");
        HandPose handPose(dir + "/handpose_estimation_mediapipe_2023feb.onnx");

        cv::VideoCapture cap(0);
        if (!cap.isOpened()) { std::cerr << "no camera\n"; return 1; }

        static const int CONN[][2] = {
            {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},{5,9},{9,10},{10,11},{11,12},
            {9,13},{13,14},{14,15},{15,16},{13,17},{17,18},{18,19},{19,20},{0,17}};

        SequenceEngine engine;

        int speedSlider = 50;  // 1..100 maps to 0.2..20 wheel ticks per second
        int liveKeys = 1;      // 0 = dry run (nothing is sent), 1 = live
        // cv::namedWindow("controls", cv::WINDOW_NORMAL);
        // cv::resizeWindow("controls", 460, 110);
        // cv::createTrackbar("Scroll speed", "controls", &speedSlider, 100);
        // cv::createTrackbar("Keys 0=dry 1=live", "controls", &liveKeys, 1);

        int frameCount = 0;
        cv::Mat frame;
        cv::TickMeter tm;
        while (cap.read(frame)) {
            cv::flip(frame, frame, 1);
            tm.reset(); tm.start();
            const std::vector<Palm> palms = palmDet.detect(frame, 1);
            bool hasHand = false;
            Sym raw = Sym::None;
            float pinchR = 0.f, reach = 0.f;

            for (const auto& palm : palms) {
                std::vector<cv::Point2f> lm;
                if (!handPose.infer(frame, palm, lm)) continue;
                hasHand = true;
                for (auto& c : CONN)
                    cv::line(frame, lm[c[0]], lm[c[1]], {0, 255, 0}, 2);
                for (auto& p : lm) cv::circle(frame, p, 4, {0, 0, 255}, -1);
                const auto f = fingersUp(lm);
                const std::string s = "T" + std::to_string(f[0]) + " I" + std::to_string(f[1]) +
                    " M" + std::to_string(f[2]) + " R" + std::to_string(f[3]) + " P" + std::to_string(f[4]);
                const cv::Point org((int)lm[0].x - 40, std::max(20, (int)lm[0].y + 30));
                cv::putText(frame, s, org, cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 255, 255}, 2);
                raw = classify(f, lm, pinchR, reach);
                break;
            }

            const float rate = std::max(1, speedSlider) / 5.0f;
            engine.update(hasHand, raw, rate, liveKeys == 1);
            tm.stop();

            // ---- HUD
            const int H = frame.rows, W = frame.cols;
            cv::putText(frame, cv::format("%.1f ms", tm.getTimeMilli()), {10, 25},
                        cv::FONT_HERSHEY_SIMPLEX, 0.6, {255, 255, 0}, 2);
            cv::putText(frame, liveKeys ? "LIVE KEYS" : "DRY RUN", {W - 150, 25},
                        cv::FONT_HERSHEY_SIMPLEX, 0.6, liveKeys ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255), 2);
            if (hasHand) {
                cv::putText(frame, cv::format("pinch %.2f  reach %.2f", pinchR, reach), {10, 48},
                            cv::FONT_HERSHEY_SIMPLEX, 0.5, {200, 200, 200}, 1);
                if (engine.stable() != Sym::None)
                    cv::putText(frame, kSymName[(int)engine.stable()], {10, 78},
                                cv::FONT_HERSHEY_SIMPLEX, 0.9, {255, 0, 255}, 2);
            }
            if (engine.tokenProgress() > 0.f) {
                cv::rectangle(frame, {10, 88}, {130, 98}, {255, 255, 255}, 1);
                cv::rectangle(frame, {10, 88},
                              {10 + (int)(120 * std::min(1.f, engine.tokenProgress())), 98},
                              {255, 255, 255}, -1);
            }
            if (engine.holdProgress() > 0.f) {
                const bool arming = engine.holdKind() == 1;
                const cv::Scalar col = arming ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255);
                cv::putText(frame, arming ? "ARMING..." : "DISARMING...", {10, 120},
                            cv::FONT_HERSHEY_SIMPLEX, 0.6, col, 2);
                cv::rectangle(frame, {10, 126}, {130, 138}, col, 1);
                cv::rectangle(frame, {10, 126},
                              {10 + (int)(120 * std::min(1.f, engine.holdProgress())), 138}, col, -1);
            }

            if (engine.scrollMode()) {
                cv::putText(frame, "SCROLL MODE: point=up  pinch=down  open palm=exit", {10, H - 20},
                            cv::FONT_HERSHEY_SIMPLEX, 0.55, {0, 200, 255}, 2);
                if (engine.scrollDir() != 0)
                    cv::putText(frame, engine.scrollDir() > 0 ? "SCROLL UP" : "SCROLL DOWN", {10, H - 80},
                                cv::FONT_HERSHEY_SIMPLEX, 0.8, {0, 200, 255}, 2);
            } else if (engine.armed()) {
                cv::putText(frame, "ARMED  (hold fist 1s to disarm)", {10, H - 20},
                            cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 255, 0}, 2);
            } else {
                cv::putText(frame, "DISARMED  (hold open palm 1s to arm)", {10, H - 20},
                            cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 0, 255}, 2);
            }
            if (!engine.sequence().empty()) {
                std::string spaced;
                for (char ch : engine.sequence()) { spaced += ch; spaced += ' '; }
                cv::putText(frame, "SEQ: " + spaced, {10, H - 50}, cv::FONT_HERSHEY_SIMPLEX, 0.8,
                            {255, 255, 255}, 2);
            }
            const std::string msg = engine.message();
            if (!msg.empty())
                cv::putText(frame, msg, {10, H - 110}, cv::FONT_HERSHEY_SIMPLEX, 0.8, {0, 255, 255}, 2);

            cv::imshow("hands", frame);
            const int key = cv::waitKey(1) & 0xFF;
            if (key == 27 || key == 'q') break;
            ++frameCount;
            // window was closed with the X button (a minimized window still exists)
            if (frameCount > 10 && FindWindowA(nullptr, "hands") == nullptr) break;
            // global quit hotkey, works from any window: Ctrl + Alt + Q
            if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                (GetAsyncKeyState('Q') & 0x8000)) break;
        }
    } catch (const cv::Exception& e) {
        std::cerr << "OpenCV error: " << e.what() << "\n"
                  << "Check that both .onnx files are in: " << dir << "\n";
        return 1;
    }
}
