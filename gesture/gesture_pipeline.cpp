#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gesture/gesture_pipeline.h"

#include <algorithm>
#include <vector>

#include "gesture/gestures.h"

void disablePowerThrottling() {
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

// ---------------------------------------------------------------- sending input
static void sendWheel(int ticks) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(ticks * WHEEL_DELTA);  // positive = scroll up
    SendInput(1, &in, sizeof(INPUT));
}

// Ctrl + an extended key (Page Up / Page Down), pressed and released
static void sendCtrlKey(WORD vk) {
    INPUT in[4]{};
    const WORD keys[2] = {VK_CONTROL, vk};
    for (int i = 0; i < 2; ++i) {
        in[i].type = in[3 - i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = in[3 - i].ki.wVk = keys[i];
        in[i].ki.wScan = in[3 - i].ki.wScan = (WORD)MapVirtualKeyW(keys[i], MAPVK_VK_TO_VSC);
        const DWORD ext = i == 1 ? KEYEVENTF_EXTENDEDKEY : 0;
        in[i].ki.dwFlags = ext;
        in[3 - i].ki.dwFlags = ext | KEYEVENTF_KEYUP;
    }
    SendInput(4, in, sizeof(INPUT));
}

static const int CONN[][2] = {
    {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},{5,9},{9,10},{10,11},{11,12},
    {9,13},{13,14},{14,15},{15,16},{13,17},{17,18},{18,19},{19,20},{0,17}};

GesturePipeline::GesturePipeline(const std::string& modelDir)
    : tracker_(modelDir), t0_(std::chrono::steady_clock::now()) {}

double GesturePipeline::now() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0_).count();
}

void GesturePipeline::say(const std::string& m) {
    msg_ = m;
    msgUntil_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(2200);
}

void GesturePipeline::setOn(bool on) {
    if (on == control_.on()) return;
    control_.setOn(on, now());
    say(on ? "GESTURES ON" : "GESTURES OFF");
}

void GesturePipeline::process(cv::Mat& frame, bool live, int speedSlider) {
    cv::flip(frame, frame, 1);
    tm_.reset(); tm_.start();
    std::vector<cv::Point2f> lm;
    const bool found = tracker_.track(frame, lm);
    Sym raw = Sym::None;
    cv::Point2f centre(0, 0);
    float palm = 0.f;

    if (found) {
        for (auto& c : CONN)
            cv::line(frame, lm[c[0]], lm[c[1]], {0, 255, 0}, 2);
        for (auto& p : lm) cv::circle(frame, p, 4, {0, 0, 255}, -1);
        float pinchR = 0.f, reach = 0.f;
        raw = classifyWithThree(fingersUp(lm), lm, pinchR, reach);
        centre = palmCentre(lm);
        palm = (float)cv::norm(lm[0] - lm[9]);
    }

    found_ = found;
    raw_ = raw;
    lm_ = found ? lm : std::vector<cv::Point2f>();
    const float rate = std::max(1, speedSlider) / 5.0f;
    const HandControl::Out o = control_.update(now(), found, raw, centre, palm, rate);
    if (o.scrollTicks != 0 && live) sendWheel(o.scrollTicks);

    const std::string dry = live ? "" : "[dry run] ";
    using E = HandControl::Event;
    switch (o.ev) {
        case E::On: say("GESTURES ON"); break;
        case E::Off: say("GESTURES OFF"); break;
        case E::AutoOff: say("GESTURES OFF (no hand for 10 s)"); break;
        case E::NextTab: if (live) sendCtrlKey(VK_NEXT); say(dry + "Next tab"); break;   // Ctrl+PageDown
        case E::PrevTab: if (live) sendCtrlKey(VK_PRIOR); say(dry + "Previous tab"); break;  // Ctrl+PageUp
        case E::Minimise: {
            const std::string w = live ? windows_.minimise() : std::string("window in front");
            say(dry + (w.empty() ? "Nothing to minimise" : "Minimised: " + w));
            break;
        }
        case E::BringBack: {
            bool restored = false;
            const std::string w = live ? windows_.bringBack(restored) : std::string("window");
            say(dry + (w.empty() ? "Nothing to bring back" : (restored ? "Brought back: " : "Maximised: ") + w));
            break;
        }
        case E::ScrollOn: say("Scroll mode"); break;
        case E::ScrollOff: say("Scroll mode off"); break;
        case E::None: break;
    }
    tm_.stop();
    frameMs_ = tm_.getTimeMilli();

    // ---- HUD
    const HandControl& c = control_;
    const int H = frame.rows, W = frame.cols;
    cv::putText(frame, cv::format("%.1f ms", frameMs_), {10, 25}, cv::FONT_HERSHEY_SIMPLEX, 0.6, {255, 255, 0}, 2);
    cv::putText(frame, live ? "LIVE KEYS" : "DRY RUN", {W - 150, 25},
                cv::FONT_HERSHEY_SIMPLEX, 0.6, live ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 255, 255), 2);
    if (found && c.stable() != Sym::None)
        cv::putText(frame, kSymName[(int)c.stable()], {10, 60}, cv::FONT_HERSHEY_SIMPLEX, 0.9, {255, 0, 255}, 2);
    if (c.holdProgress() > 0.f) {
        const bool turningOn = c.holdKind() == 1;
        const cv::Scalar col = turningOn ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255);
        cv::putText(frame, turningOn ? "TURNING ON..." : "TURNING OFF...", {10, 100},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, col, 2);
        cv::rectangle(frame, {10, 106}, {130, 118}, col, 1);
        cv::rectangle(frame, {10, 106}, {10 + (int)(120 * std::min(1.f, c.holdProgress())), 118}, col, -1);
    }

    if (c.scrollMode()) {
        cv::putText(frame, "SCROLL MODE: point=up  peace=down  open palm=leave", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.55, {0, 200, 255}, 2);
        if (c.scrollDir() != 0)
            cv::putText(frame, c.scrollDir() > 0 ? "SCROLL UP" : "SCROLL DOWN", {10, H - 50},
                        cv::FONT_HERSHEY_SIMPLEX, 0.8, {0, 200, 255}, 2);
    } else if (c.on()) {
        cv::putText(frame, "ON: point=cursor  OK=click  swipe=tabs  palm->peace=scroll", {10, H - 45},
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, {0, 255, 0}, 2);
        cv::putText(frame, "three->fist=minimise  fist->three=back  fist 1s=off", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, {0, 255, 0}, 2);
    } else {
        cv::putText(frame, "OFF  (hold open palm 1s for gestures)", {10, H - 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, {0, 0, 255}, 2);
    }
    const std::string msg = message();
    if (!msg.empty())
        cv::putText(frame, msg, {10, H - 80}, cv::FONT_HERSHEY_SIMPLEX, 0.75, {0, 255, 255}, 2);
}
