// cursor_check: steer the real mouse cursor with your finger and measure how well it works. Step 1
// of cursor mode. It moves the cursor but never clicks (no mouse button is ever pressed).
//
//   cursor_check [--label normal] [--camera I] [--hold 0.3] [--deadzone 0.12] [--full 0.8] [--speed 1.0] [--curve 2]
//   cursor_check --click [--label click]   (clicking with the OK sign, see below)
//   cursor_check --replay results/cursor_check_normal_frames.csv [--deadzone X] [--hold Y]
//   cursor_check --selftest
//
// --click: steer the same way, then let go of point and make the OK sign to click. The clicks are real mouse
// clicks, but an invisible window from this test covers the whole screen and catches them, so
// they cannot reach anything else; a click is only sent when that window is under the cursor.
//   1. Try it: 15 s of steering and clicking. 2. Steer around for 20 s without the OK sign (counts
//   clicks that happen by accident). 3. Nine dots: steer onto each and make the OK sign to click it.
//
// How to steer: make the point shape and hold it still for a moment; where your fingertip is then
// is the anchor. Move your finger away from it and the cursor moves that way, faster the further
// you go. Let go of the point shape to stop.
//
// 1. Hold still: point at the camera and keep your finger still for 3 s (the cursor does not move).
//    This measures how much the fingertip wobbles, which decides the dead zone.
// 2. Try it: 15 s of free steering (SPACE skips).
// 3. Test: nine dots, one at a time. Steer the cursor onto each and stop there (let go of point or
//    keep the finger at the anchor) for half a second. Each dot gives up after 20 s.
// Keys (work whichever window is in front): SPACE start / skip, Esc stop and save what is done.
//
// Writes results/cursor_check_<label>.md and _frames.csv: fingertip positions per frame (camera
// pixels), the shape seen, the steering state and the cursor position. No images are saved.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <opencv2/opencv.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "cursor/cursor_mover.h"
#include "cursor/finger_steer.h"
#include "cursor/click_gesture.h"
#include "gaze/overlay.h"
#include "gesture/gestures.h"
#include "gesture/hand_tracker.h"

namespace {

constexpr double kStill = 3.0, kTry = 15.0, kDotMax = 20.0, kStop = 0.5, kNoClick = 20.0;
// test dots, fractions of the screen: a 3x3 grid in a fixed mixed-up order, the middle last
// (the cursor starts in the middle)
const cv::Point2f kDots[] = {{0.2f, 0.2f}, {0.8f, 0.8f}, {0.8f, 0.2f}, {0.2f, 0.8f}, {0.5f, 0.2f},
                             {0.5f, 0.8f}, {0.2f, 0.5f}, {0.8f, 0.5f}, {0.5f, 0.5f}};
constexpr int kNumDots = 9;

struct Screen {
    int W = 1920, H = 1080, mmW = 0;
    double pxPerCm() const { return mmW > 0 ? W * 10.0 / mmW : W / 30.0; }
};

struct Frame {
    char stage;  // 's' hold still, 'y' try, 't' test
    int dot;
    double t;
    bool found;
    char sym;    // shape letter, '?' none
    float tipX, tipY, palm;  // raw fingertip and palm size, camera pixels
    char state;  // steering: 'i' idle, 'h' holding, 's' steering
    float vx, vy;            // cursor speed asked for, px/s
    int cx, cy;              // cursor, screen pixels
    float tx, ty;            // the dot, screen pixels (test)
    float ms;                // hand models, ms
    bool click = false;      // a click was sent this frame
};

struct DotResult {
    double reached = -1, done = -1, path = 0, startCm = 0;
    int overshoots = 0, anchors = 0, gaps = 0, releases = 0;
    bool shown = false;
    // --click
    double clickT = -1, missCm = 0, slideCm = 0;
    bool hit = false;
};

// An invisible window over the whole screen that catches the test's clicks, so a click can never
// reach another program. Almost fully see-through (alpha 1 of 255), but it still takes the mouse.
class ClickCatcher {
public:
    ~ClickCatcher() { stop(); }
    bool start() {
        th_ = std::thread([this] { loop(); });
        for (int i = 0; i < 200 && !ready_; ++i) Sleep(10);
        return hwnd_ != nullptr;
    }
    void stop() {
        if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        if (th_.joinable()) th_.join();
    }
    HWND hwnd() const { return hwnd_; }
    std::vector<POINT> take() {
        std::lock_guard<std::mutex> l(m_);
        std::vector<POINT> v;
        v.swap(clicks_);
        return v;
    }

private:
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM lp) {
        auto* self = reinterpret_cast<ClickCatcher*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        switch (msg) {
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))  /* the arrow */); return TRUE;
            case WM_LBUTTONDOWN:
                if (self) {
                    POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
                    ClientToScreen(h, &p);
                    std::lock_guard<std::mutex> l(self->m_);
                    self->clicks_.push_back(p);
                }
                return 0;
            case WM_CLOSE: DestroyWindow(h); return 0;
            case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(h, msg, w, lp);
    }
    void loop() {
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VisionClickCatcher";
        RegisterClassW(&wc);
        const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP, x, y,
                                 GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), nullptr, nullptr,
                                 wc.hInstance, nullptr);
        if (h) {
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            SetLayeredWindowAttributes(h, 0, 1, LWA_ALPHA);
            ShowWindow(h, SW_SHOWNOACTIVATE);
            hwnd_ = h;
        }
        ready_ = true;
        if (!h) return;
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
        hwnd_ = nullptr;
    }
    std::thread th_;
    std::atomic<bool> ready_{false};
    std::atomic<HWND> hwnd_{nullptr};
    std::mutex m_;
    std::vector<POINT> clicks_;
};

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0, double d = 0, double e = 0, double g = 0) {
    char buf[1024];
    std::snprintf(buf, sizeof buf, f, a, b, c, d, e, g);
    return buf;
}
double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
double pct(std::vector<double> v, double q) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, (size_t)(q * v.size()))];
}

std::string paramLine(const SteerParams& p, const Screen& sc) {
    return fmt("# cursor_check hold %g grace %g deadzone %g full %g speed %g curve %g ", p.holdSec, p.graceSec, p.deadZone, p.full,
               p.speed, p.curve) +
           fmt("screen %.0f %.0f %.0f", sc.W, sc.H, sc.mmW);
}

void saveCsv(const std::vector<Frame>& fr, const std::string& path, const SteerParams& p, const Screen& sc) {
    std::ofstream f(path);
    f << paramLine(p, sc) << "\nstage,dot,t,found,shape,tip_x,tip_y,palm,state,vel_x,vel_y,cursor_x,cursor_y,target_x,target_y,model_ms,click\n";
    for (const Frame& x : fr)
        f << x.stage << ',' << x.dot << ',' << x.t << ',' << (x.found ? 1 : 0) << ',' << x.sym << ',' << x.tipX << ',' << x.tipY << ','
          << x.palm << ',' << x.state << ',' << x.vx << ',' << x.vy << ',' << x.cx << ',' << x.cy << ',' << x.tx << ',' << x.ty << ','
          << x.ms << ',' << (x.click ? 1 : 0) << '\n';
}

bool loadCsv(const std::string& path, std::vector<Frame>& fr, SteerParams& p, Screen& sc) {
    std::ifstream f(path);
    std::string line, w;
    if (!f || !std::getline(f, line)) return false;
    std::istringstream h(line);
    h >> w >> w >> w >> p.holdSec >> w >> p.graceSec >> w >> p.deadZone >> w >> p.full >> w >> p.speed >> w >> p.curve >> w >> sc.W >>
        sc.H >> sc.mmW;
    if (!h) return false;
    std::getline(f, line);
    while (std::getline(f, line)) {
        Frame x{};
        int found = 0;
        char c;
        std::istringstream r(line);
        r >> x.stage >> c >> x.dot >> c >> x.t >> c >> found >> c >> x.sym >> c >> x.tipX >> c >> x.tipY >> c >> x.palm >> c >> x.state >>
            c >> x.vx >> c >> x.vy >> c >> x.cx >> c >> x.cy >> c >> x.tx >> c >> x.ty >> c >> x.ms;
        if (!r) continue;
        x.found = found != 0;
        fr.push_back(x);
    }
    return true;
}

// The hold-still part, worked out again from the fingertip positions with the given settings: how
// far the fingertip wanders from the anchor, and how far the cursor would have crept.
std::string stillStats(const std::vector<Frame>& fr, const SteerParams& p, const Screen& sc) {
    FingerSteer st(p, sc.W);
    std::vector<double> d;
    double driftPx = 0, steerT = 0, prevT = -1;
    int frames = 0, outside = 0;
    for (const Frame& x : fr) {
        if (x.stage != 's') continue;
        const auto o = st.update(x.t, x.found && x.sym == 'I', {x.tipX, x.tipY}, x.palm);
        if (o.state == FingerSteer::State::Steering && prevT >= 0) {
            ++frames;
            d.push_back(o.dist);
            if (o.moving) {
                ++outside;
                driftPx += std::hypot(o.vel.x, o.vel.y) * (x.t - prevT);
            }
            steerT += x.t - prevT;
        }
        prevT = x.t;
    }
    if (frames == 0) return "No steady point was recorded in the hold-still part.\n";
    std::string md = fmt("Hold still: %.1f s with the anchor set (%.0f frames). Fingertip distance from the anchor, in palm sizes: "
                         "median %.3f, 95%% of frames under %.3f, largest %.3f. ",
                         steerT, frames, median(d), pct(d, 0.95), d.empty() ? 0 : *std::max_element(d.begin(), d.end()));
    md += fmt("With a dead zone of %.2f, the cursor would have moved in %.0f%% of these frames and crept %.1f cm in all.\n", p.deadZone,
              100.0 * outside / frames, driftPx / sc.pxPerCm());
    return md;
}

std::string report(const std::vector<Frame>& fr, const DotResult* dots, const SteerParams& p, const Screen& sc, const std::string& label) {
    std::time_t tt = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&tt));
    const double cm = sc.pxPerCm();
    std::string md = std::string("# Cursor steering test: ") + label + "\n\nMeasured " + date + " with `cursor_check` on a " +
                     fmt("%.0f x %.0f px screen (%.0f cm wide). ", sc.W, sc.H, sc.mmW / 10.0) +
                     fmt("Settings: anchor after %.2f s of point, dead zone %.2f palm sizes, full speed %.2f screen widths/s at %.2f palm "
                         "sizes, curve %.1f. Dots are 1.5 cm across; a dot is done when the cursor stops on it for 0.5 s.\n\n",
                         p.holdSec, p.deadZone, p.speed, p.full, p.curve);
    md += stillStats(fr, p, sc) + "\n";
    md += "| dot | where | start distance | first on it | done | overshoots | anchors | short gaps | path / straight line |\n"
          "|---|---|---|---|---|---|---|---|---|\n";
    std::vector<double> reach, done, over, anch, ratio;
    int notDone = 0, shown = 0;
    for (int i = 0; i < kNumDots; ++i) {
        const DotResult& d = dots[i];
        if (!d.shown) continue;
        ++shown;
        const double straight = d.startCm * cm;
        md += fmt("| %.0f | %.0f%%, %.0f%% | %.1f cm | ", i + 1, kDots[i].x * 100, kDots[i].y * 100, d.startCm) +
              (d.reached >= 0 ? fmt("%.2f s", d.reached) : std::string("-")) + " | " +
              (d.done >= 0 ? fmt("%.2f s", d.done) : std::string("not done")) + " | " +
              fmt("%.0f | %.0f | %.0f | ", d.overshoots, d.anchors, d.gaps) +
              (straight > 1 ? fmt("%.2f |\n", d.path / straight) : std::string("- |\n"));
        if (d.reached >= 0) reach.push_back(d.reached);
        if (d.done >= 0) done.push_back(d.done); else ++notDone;
        over.push_back(d.overshoots);
        anch.push_back(d.anchors);
        if (straight > 1) ratio.push_back(d.path / straight);
    }
    md += fmt("\n**Median over %.0f dots: first on the dot after %.2f s, done after %.2f s, %.0f overshoots, %.0f anchors, path %.2f x the "
              "straight line",
              shown, median(reach), median(done), median(over), median(anch), median(ratio)) +
          (notDone ? fmt(" (%.0f dots not done)", notDone) : std::string()) + ".**\n\n";

    // how steady the point shape was while steering, and speed
    int testFrames = 0, pointFrames = 0, handFrames = 0;
    std::vector<double> ms;
    double t0 = -1, t1 = 0;
    for (const Frame& x : fr) {
        if (x.stage != 't') continue;
        ++testFrames;
        if (x.found) ++handFrames;
        if (x.sym == 'I') ++pointFrames;
        if (x.ms > 0) ms.push_back(x.ms);
        if (t0 < 0) t0 = x.t;
        t1 = x.t;
    }
    if (testFrames)
        md += fmt("During the test: hand seen in %.0f%% of frames, point shape in %.0f%%. Camera %.1f frames/s, hand models %.1f ms per "
                  "frame (median).\n\n",
                  100.0 * handFrames / testFrames, 100.0 * pointFrames / testFrames, t1 > t0 ? testFrames / (t1 - t0) : 0, median(ms));
    md += "Overshoots: times the cursor left the dot after first reaching it. Anchors: how many times the point shape was set again "
          "for that dot. Short gaps: the point shape was missed for under 0.15 s and steering went on with the same anchor.\n";
    return md;
}

struct ClickStats {
    int falseClicks = 0;     // clicks during the 20 s of steering without the click sign
    double noClickSec = 0;
    int noClickSignFrames = 0;
    int blocked = 0;         // clicks not sent because the catcher was not under the cursor
};

std::string reportClick(const std::vector<Frame>& fr, const DotResult* dots, const SteerParams& p, const ClickParams& cp,
                        const ClickStats& cs, const Screen& sc, const std::string& label) {
    std::time_t tt = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&tt));
    std::string md = std::string("# Click test: ") + label + "\n\nMeasured " + date + " with `cursor_check --click` on a " +
                     fmt("%.0f x %.0f px screen (%.0f cm wide). ", sc.W, sc.H, sc.mmW / 10.0) +
                     fmt("Steering: anchor after %.2f s, dead zone %.2f, full speed %.2f screen widths/s at %.2f palm sizes, curve %.1f. ",
                         p.holdSec, p.deadZone, p.speed, p.full, p.curve) +
                     fmt("Click: OK sign held %.2f s, then let go for %.2f s before the next. Dots are 1.5 cm across; each dot ends at the "
                         "first click (hit or miss) or after 20 s. Clicks were caught by the test's own invisible window.\n\n",
                         cp.holdSec, cp.releaseSec);
    md += fmt("**Steering without the OK sign for %.0f s: %.0f clicks by accident** (OK sign seen in %.0f frames).\n\n", cs.noClickSec,
              cs.falseClicks, cs.noClickSignFrames);
    md += "| dot | start distance | clicked after | hit | click from the centre | cursor slid while making the sign |\n|---|---|---|---|---|---|\n";
    std::vector<double> times, miss, slide;
    int hits = 0, shown = 0, none = 0;
    for (int i = 0; i < kNumDots; ++i) {
        const DotResult& d = dots[i];
        if (!d.shown) continue;
        ++shown;
        if (d.clickT < 0) {
            ++none;
            md += fmt("| %.0f | %.1f cm | no click | - | - | - |\n", i + 1, d.startCm);
            continue;
        }
        if (d.hit) ++hits;
        times.push_back(d.clickT);
        miss.push_back(d.missCm);
        slide.push_back(d.slideCm);
        md += fmt("| %.0f | %.1f cm | %.2f s | ", i + 1, d.startCm, d.clickT) + (d.hit ? "yes" : "**no**") +
              fmt(" | %.2f cm | %.2f cm |\n", d.missCm, d.slideCm);
    }
    md += fmt("\n**%.0f of %.0f dots hit. Median: clicked after %.2f s, %.2f cm from the centre, cursor slid %.2f cm while making the sign",
              hits, shown, median(times), median(miss), median(slide)) +
          (none ? fmt(" (%.0f dots never clicked)", none) : std::string()) + ".**\n\n";
    if (cs.blocked) md += fmt("%.0f clicks were not sent because the cursor was over another window (for example the taskbar).\n\n", cs.blocked);
    int testFrames = 0, signFrames = 0;
    for (const Frame& x : fr)
        if (x.stage == 't') { ++testFrames; if (x.sym == kLetter[(int)kClickShape]) ++signFrames; }
    if (testFrames) md += fmt("During the dots: OK sign in %.0f%% of frames.\n", 100.0 * signFrames / testFrames);
    return md;
}

bool pressed(int vk, bool& was) {
    const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    const bool edge = down && !was;
    was = down;
    return edge;
}

// Steering logic checked on made-up frames (no camera).
int selftest() {
    SteerParams p;
    FingerSteer st(p, 1920);
    int bad = 0;
    auto check = [&](bool ok, const char* what) {
        std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (!ok) ++bad;
    };
    double t = 0;
    const double dt = 1.0 / 30;
    FingerSteer::Out o;
    for (int i = 0; i < 6; ++i, t += dt) o = st.update(t, true, {300, 300}, 100);
    check(o.state == FingerSteer::State::Holding, "point held 0.17 s: still holding, no anchor");
    for (int i = 0; i < 6; ++i, t += dt) o = st.update(t, true, {300, 300}, 100);
    check(o.state == FingerSteer::State::Steering && !o.moving, "point held 0.37 s: anchor set, cursor still");
    for (int i = 0; i < 30; ++i, t += dt) o = st.update(t, true, {305, 302}, 100);
    check(!o.moving, "fingertip 0.05 palm from the anchor: inside the dead zone, no movement");
    for (int i = 0; i < 30; ++i, t += dt) o = st.update(t, true, {350, 300}, 100);
    check(o.moving && o.vel.x > 0 && std::abs(o.vel.y) < 1, "fingertip 0.5 palm to the right: moves right");
    const float v05 = o.vel.x;
    o = st.update(t, false, {}, 0); t += dt;
    check(o.state == FingerSteer::State::Steering && !o.moving, "one frame without point: stops, keeps the anchor");
    o = st.update(t, true, {350, 300}, 100); t += dt;
    check(o.moving && st.gaps() == 1, "point back next frame: moves again with the same anchor");
    for (int i = 0; i < 30; ++i, t += dt) o = st.update(t, true, {300, 400}, 100);
    check(o.vel.y > v05 * 0.99f && std::abs(o.vel.y - 1920.f) < 5.f, "fingertip 1.0 palm down: full speed (1 screen width/s), downwards");
    for (int i = 0; i < 6; ++i, t += dt) o = st.update(t, false, {}, 0);
    check(o.state == FingerSteer::State::Idle && st.releases() == 1, "point let go for 0.2 s: steering ends");
    for (int i = 0; i < 12; ++i, t += dt) o = st.update(t, true, {100, 100}, 50);
    check(o.state == FingerSteer::State::Steering && !o.moving && st.anchors() == 2, "point again elsewhere: new anchor there, still");
    for (int i = 0; i < 6; ++i, t += dt) o = st.update(t, false, {}, 0);
    for (int i = 0; i < 18; ++i, t += dt) o = st.update(t, true, {200.f, 300.f - 4.f * i}, 100);
    check(o.state == FingerSteer::State::Holding, "finger still rising into place for 0.6 s: no anchor yet");
    for (int i = 0; i < 12; ++i, t += dt) o = st.update(t, true, {200, 232}, 100);
    check(o.state == FingerSteer::State::Steering && st.anchors() == 3, "finger settled: anchor set");
    for (int i = 0; i < 30; ++i, t += dt) o = st.update(t, true, {200, 232}, 100);
    check(!o.moving && o.dist < 0.03f, "anchor is where the finger settled, so holding still does not move the cursor");

    ClickGesture pc;
    t = 100;
    int n = 0;
    for (int i = 0; i < 3; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 0, "OK sign for 0.1 s: no click yet");
    for (int i = 0; i < 3; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 1, "OK sign held 0.15 s: one click");
    for (int i = 0; i < 30; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 1, "OK sign kept for 1 s more: still one click");
    n = 0;
    for (int i = 0; i < 4; ++i, t += dt) pc.update(t, false, false);
    for (int i = 0; i < 6; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 0, "let go for only 0.13 s, sign again: no second click");
    for (int i = 0; i < 9; ++i, t += dt) pc.update(t, false, false);
    for (int i = 0; i < 6; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 1, "let go for 0.3 s, sign again: second click");
    n = 0;
    for (int i = 0; i < 9; ++i, t += dt) pc.update(t, false, false);
    for (int i = 0; i < 2; ++i, t += dt) n += pc.update(t, true, false);
    n += pc.update(t, false, false); t += dt;
    for (int i = 0; i < 2; ++i, t += dt) n += pc.update(t, true, false);
    check(n == 0, "sign flickering (2 frames, 1 missed, 2 frames): no click");
    for (int i = 0; i < 9; ++i, t += dt) pc.update(t, false, false);
    for (int i = 0; i < 10; ++i, t += dt) n += pc.update(t, true, true);
    check(n == 0, "sign read while the cursor is being steered: no click");
    std::cout << (bad ? "selftest FAILED\n" : "selftest passed\n");
    return bad ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string label = "normal", replay;
    int camIndex = 0;
    SteerParams p;
    bool deadSet = false, holdSet = false, clickMode = false, labelSet = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto num = [&] { return std::stod(argv[++i]); };
        if (a == "--label" && i + 1 < argc) { label = argv[++i]; labelSet = true; }
        else if (a == "--click") clickMode = true;
        else if (a == "--camera" && i + 1 < argc) camIndex = std::stoi(argv[++i]);
        else if (a == "--hold" && i + 1 < argc) { p.holdSec = num(); holdSet = true; }
        else if (a == "--deadzone" && i + 1 < argc) { p.deadZone = num(); deadSet = true; }
        else if (a == "--full" && i + 1 < argc) p.full = num();
        else if (a == "--speed" && i + 1 < argc) p.speed = num();
        else if (a == "--curve" && i + 1 < argc) p.curve = num();
        else if (a == "--replay" && i + 1 < argc) replay = argv[++i];
        else if (a == "--selftest") return selftest();
        else {
            std::cerr << "usage: cursor_check [--label normal] [--camera I] [--hold 0.3] [--deadzone 0.12] [--full 0.8] [--speed 1.0] [--curve 2]\n"
                         "       cursor_check --click [--label click]\n"
                         "       cursor_check --replay results/cursor_check_normal_frames.csv [--deadzone X] [--hold Y]\n"
                         "       cursor_check --selftest\n";
            return 1;
        }
    }

    if (!replay.empty()) {
        std::vector<Frame> fr;
        SteerParams q;
        Screen sc;
        if (!loadCsv(replay, fr, q, sc)) { std::cerr << "Could not read " << replay << "\n"; return 1; }
        if (deadSet) q.deadZone = p.deadZone;
        if (holdSet) q.holdSec = p.holdSec;
        std::cout << stillStats(fr, q, sc);
        return 0;
    }

    if (clickMode && !labelSet) label = "click";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);  // real screen pixels
    Screen sc;
    sc.W = GetSystemMetrics(SM_CXSCREEN);
    sc.H = GetSystemMetrics(SM_CYSCREEN);
    {
        HDC dc = GetDC(nullptr);
        sc.mmW = GetDeviceCaps(dc, HORZSIZE);
        ReleaseDC(nullptr, dc);
    }
    const double dpi = GetDpiForSystem() / 96.0;
    const double dotR = 0.75 * sc.pxPerCm();  // dots 1.5 cm across

    if (!std::filesystem::exists(std::string(MODEL_DIR) + "/palm_detection_mediapipe_2023feb.onnx")) {
        std::cerr << "Missing hand models. Run: powershell -ExecutionPolicy Bypass -File scripts\\setup.ps1\n";
        return 1;
    }
    HandTracker tracker(MODEL_DIR);
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }

    OverlayDot dotOff, dotOn;  // the dot: yellow, and green while the cursor is on it
    dotOff.create((int)(2 * dotR), 0xFFC83D, OverlayDot::Style::Target);
    dotOn.create((int)(2 * dotR), 0x3DDC84, OverlayDot::Style::Target);
    CursorMover mover((int)(30 * dpi));
    mover.start();
    ClickCatcher catcher;  // --click: catches the test's clicks so they reach nothing else
    if (clickMode && !catcher.start()) { std::cerr << "Could not make the click-catching window; no clicks will be sent.\n"; return 1; }
    ClickGesture clicker;
    ClickStats cs;
    POINT signPos{};
    double lastSlideCm = 0;

    const std::string win = "Vision - cursor steering test";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);
    const int camW = (int)(240 * dpi), camH = (int)(180 * dpi);
    cv::moveWindow(win, 0, (int)(sc.H * 0.3));

    FingerSteer steer(p, sc.W);
    enum Stage { Waiting, Still, Trying, NoClick, Testing, Done } stage = Waiting;
    std::vector<Frame> frames;
    DotResult dots[kNumDots];
    int dot = 0;
    double stageStart = 0, stillStart = -1, dotStart = 0, stopSince = -1;
    bool inside = false;
    int a0 = 0, g0 = 0;
    POINT lastCur{};
    bool spaceWas = false, escWas = false, quit = false;
    const auto t0 = std::chrono::steady_clock::now();
    auto now = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    cv::Mat frame, small;

    auto startDot = [&](double t) {
        dotStart = t;
        stopSince = -1;
        inside = false;
        a0 = steer.anchors();
        g0 = steer.gaps();
        POINT c{};
        GetCursorPos(&c);
        lastCur = c;
        dots[dot].shown = true;
        dots[dot].startCm = std::hypot(c.x - kDots[dot].x * sc.W, c.y - kDots[dot].y * sc.H) / sc.pxPerCm();
    };

    while (stage != Done && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);
        const double t = now();
        std::vector<cv::Point2f> lm;
        const bool found = tracker.track(frame, lm);
        Sym sym = Sym::None;
        cv::Point2f tip(0, 0);
        float palm = 0;
        if (found) {
            float pinchR = 0, reach = 0;
            sym = classify(fingersUp(lm), lm, pinchR, reach);
            tip = lm[8];
            palm = (float)cv::norm(lm[0] - lm[9]);
        }
        const FingerSteer::Out o = steer.update(t, found && sym == Sym::I, tip, palm);
        const bool live = stage == Trying || stage == NoClick || stage == Testing;  // the cursor really moves
        const CursorMover::Look look = stage == Waiting ? CursorMover::Look::Hidden
                                       : o.state == FingerSteer::State::Steering && live ? CursorMover::Look::Steering
                                                                                         : CursorMover::Look::Waiting;
        mover.set(live ? o.vel.x : 0.f, live ? o.vel.y : 0.f, look);

        POINT cur{};
        GetCursorPos(&cur);
        bool clicked = false;
        if (clickMode && live) {
            const bool was = clicker.holding();
            if (clicker.update(t, found && sym == kClickShape, o.moving)) {
                // only when the test's own window is under the cursor (not, say, the taskbar)
                if (WindowFromPoint(cur) == catcher.hwnd()) {
                    sendLeftClick();
                    clicked = true;
                    lastSlideCm = std::hypot(cur.x - signPos.x, cur.y - signPos.y) / sc.pxPerCm();
                } else {
                    ++cs.blocked;
                }
            }
            if (!was && clicker.holding()) signPos = cur;
        }
        const std::vector<POINT> got = clickMode ? catcher.take() : std::vector<POINT>();
        const char stCh = o.state == FingerSteer::State::Steering ? 's' : o.state == FingerSteer::State::Holding ? 'h' : 'i';
        const cv::Point2f tgt(kDots[dot].x * sc.W, kDots[dot].y * sc.H);
        auto record = [&](char stg) {
            frames.push_back({stg, dot, t, found, kLetter[(int)sym], tip.x, tip.y, palm, stCh, live ? o.vel.x : 0.f, live ? o.vel.y : 0.f,
                              (int)cur.x, (int)cur.y, stg == 't' ? tgt.x : 0.f, stg == 't' ? tgt.y : 0.f,
                              (float)(tracker.detectorMs() + tracker.landmarkMs()), clicked});
        };

        std::string status;
        if (stage == Waiting) {
            status = "SPACE to start, Esc to stop";
        } else if (stage == Still) {
            record('s');
            if (o.state != FingerSteer::State::Steering) stillStart = -1;
            else if (stillStart < 0) stillStart = t;
            status = stillStart < 0 ? "Point at the camera, keep the finger still" : fmt("Keep still... %.0f", std::ceil(kStill - (t - stillStart)));
            if (stillStart >= 0 && t - stillStart >= kStill) { stage = Trying; stageStart = t; }
        } else if (stage == Trying) {
            record('y');
            status = fmt(clickMode ? "Try steering and clicking (OK sign): %.0f s (SPACE: skip)" : "Try steering: test in %.0f s (SPACE: now)",
                         std::ceil(kTry - (t - stageStart)));
            if (clickMode && (t - stageStart >= kTry || pressed(VK_SPACE, spaceWas))) {
                stage = NoClick;
                stageStart = t;
            } else if (!clickMode && (t - stageStart >= kTry || pressed(VK_SPACE, spaceWas))) {
                stage = Testing;
                SetCursorPos(sc.W / 2, sc.H / 2);
                dot = 0;
                startDot(now());
            }
        } else if (stage == NoClick) {
            record('n');
            cs.falseClicks += (int)got.size();
            if (sym == kClickShape) ++cs.noClickSignFrames;
            status = fmt("Steer around, NO OK sign: %.0f s", std::ceil(kNoClick - (t - stageStart)));
            if (t - stageStart >= kNoClick) {
                cs.noClickSec = t - stageStart;
                stage = Testing;
                SetCursorPos(sc.W / 2, sc.H / 2);
                dot = 0;
                startDot(now());
            }
        } else if (stage == Testing) {
            record('t');
            DotResult& d = dots[dot];
            const double in = t - dotStart;
            d.path += std::hypot((double)cur.x - lastCur.x, (double)cur.y - lastCur.y);
            lastCur = cur;
            const bool nowInside = std::hypot(cur.x - tgt.x, cur.y - tgt.y) <= dotR;
            if (nowInside && d.reached < 0) d.reached = in;
            if (inside && !nowInside) ++d.overshoots;
            inside = nowInside;
            if (inside && !o.moving) { if (stopSince < 0) stopSince = t; }
            else stopSince = -1;
            status = fmt(clickMode ? "Dot %.0f of %.0f: steer onto it, OK sign to click" : "Dot %.0f of %.0f: steer onto it and stop", dot + 1, kNumDots);
            bool finished = !clickMode && stopSince >= 0 && t - stopSince >= kStop;
            if (clickMode && !got.empty()) {
                const double off = std::hypot(got[0].x - tgt.x, got[0].y - tgt.y);
                d.clickT = in;
                d.missCm = off / sc.pxPerCm();
                d.hit = off <= dotR;
                d.slideCm = lastSlideCm;
                finished = true;
            }
            if (finished || in >= kDotMax) {
                if (finished && !clickMode) d.done = in;
                d.anchors = steer.anchors() - a0;
                d.gaps = steer.gaps() - g0;
                if (++dot >= kNumDots) stage = Done;
                else startDot(t);
            }
        }

        const bool showDot = stage == Testing;
        dotOff.show(showDot && !inside);
        dotOn.show(showDot && inside);
        if (showDot) (inside ? dotOn : dotOff).moveTo((int)(kDots[dot].x * sc.W), (int)(kDots[dot].y * sc.H));

        // camera view: the anchor, the dead zone, the full-speed circle and the fingertip
        if (found) for (const auto& q : lm) cv::circle(frame, q, 2, {0, 0, 200}, -1);
        if (o.state == FingerSteer::State::Steering) {
            cv::circle(frame, o.anchor, (int)(p.deadZone * o.palm), {160, 160, 160}, 2, cv::LINE_AA);
            cv::circle(frame, o.anchor, (int)(p.full * o.palm), {90, 90, 90}, 1, cv::LINE_AA);
            cv::line(frame, o.anchor, o.tip, o.moving ? cv::Scalar(255, 155, 61) : cv::Scalar(160, 160, 160), 2, cv::LINE_AA);
        }
        if (o.state != FingerSteer::State::Idle)
            cv::circle(frame, o.tip, 6, o.state == FingerSteer::State::Holding ? cv::Scalar(61, 200, 255) : cv::Scalar(255, 155, 61), -1, cv::LINE_AA);
        cv::resize(frame, small, {camW, camH});
        const int bar = (int)(22 * dpi);
        cv::rectangle(small, {0, 0, camW, bar}, {20, 20, 20}, cv::FILLED);
        cv::putText(small, status, {(int)(6 * dpi), (int)(15 * dpi)}, cv::FONT_HERSHEY_SIMPLEX, 0.38 * dpi,
                    found ? cv::Scalar(0, 255, 255) : cv::Scalar(0, 140, 255), 1, cv::LINE_AA);
        cv::imshow(win, small);
        cv::waitKey(1);
        if (pressed(VK_ESCAPE, escWas) || cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1) quit = true;
        if (stage == Waiting && pressed(VK_SPACE, spaceWas)) { stage = clickMode ? Trying : Still; stageStart = now(); }
    }
    mover.stop();
    catcher.stop();
    dotOff.show(false);
    dotOn.show(false);
    cv::destroyAllWindows();
    cap.release();

    if (frames.empty()) {
        std::cout << "Stopped before anything was recorded, nothing saved.\n(Press Enter to close.)\n";
        std::cin.get();
        return 0;
    }
    if (stage == Testing && dot < kNumDots) {  // stopped in the middle of a dot: count what it had
        dots[dot].anchors = steer.anchors() - a0;
        dots[dot].gaps = steer.gaps() - g0;
    }
    const std::string out = std::string(RESULTS_DIR) + "/cursor_check_" + label;
    std::error_code ec;
    std::filesystem::create_directories(RESULTS_DIR, ec);
    const std::string md = clickMode ? reportClick(frames, dots, p, ClickParams{}, cs, sc, label) : report(frames, dots, p, sc, label);
    std::ofstream(out + ".md") << md;
    saveCsv(frames, out + "_frames.csv", p, sc);
    std::cout << md << "\nSaved " << out << ".md and " << out << "_frames.csv\n(Press Enter to close.)\n";
    std::cin.get();
    return 0;
}
