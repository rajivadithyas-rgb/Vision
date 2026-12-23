// Hand gesture control: camera loop. The work lives in gesture/ (see gesture_pipeline.*).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <opencv2/opencv.hpp>
#include <iostream>
#include <string>

#include "gesture/gesture_pipeline.h"
#include "system_audio.h"

#ifndef MODEL_DIR
#define MODEL_DIR "models"
#endif

int main() {
    disablePowerThrottling();
    const std::string dir = MODEL_DIR;
    try {
        GesturePipeline pipeline(dir);

        cv::VideoCapture cap(0);
        if (!cap.isOpened()) { std::cerr << "no camera\n"; return 1; }

        int speedSlider = 50;  // 1..100 maps to 0.2..20 wheel ticks per second
        int liveKeys = 1;      // 0 = dry run (nothing is sent), 1 = live
        // cv::namedWindow("controls", cv::WINDOW_NORMAL);
        // cv::resizeWindow("controls", 460, 110);
        // cv::createTrackbar("Scroll speed", "controls", &speedSlider, 100);
        // cv::createTrackbar("Keys 0=dry 1=live", "controls", &liveKeys, 1);

        int frameCount = 0;
        bool hotkeyWasDown = false;
        cv::Mat frame;
        while (cap.read(frame)) {
            // Ctrl+Alt+M from any window: microphone mute on/off for every app
            const bool hotkeyDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                                    (GetAsyncKeyState('M') & 0x8000);
            if (hotkeyDown && !hotkeyWasDown) { bool muted = false; sysaudio::toggleMicMuted(muted); }
            hotkeyWasDown = hotkeyDown;

            pipeline.process(frame, liveKeys == 1, speedSlider);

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
