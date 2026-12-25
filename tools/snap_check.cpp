// snap_check: point at things on the screen and see what gaze mode would pick. Step 3 of gaze mode.
//
//   snap_check [--label NAME] [--mouse]     live: highlight the picked button, number crowded ones
//   snap_check --dump [--wait S]            list what can be clicked in the window under the mouse
//
// Live: a blue outline goes around the button, link, tab or item your nose points at (or the
// mouse, with --mouse); when several are close together they get numbers. It never clicks and
// never moves the mouse. The console shows what is picked. Esc stops. Head pointing uses the
// calibration pointing_eval saved (gaze_calibration.txt).
//
// Saved in results/snap_check_<label>.md: per program, how long listing its window took and how
// many things it had, and how steady the pick was (how often it changed, and how often it
// flickered back to the one before within a second). Names of buttons are shown live but never
// saved: only counts, times and program names (like firefox.exe).
//
// --dump: after a few seconds (move the mouse over a window meanwhile), lists that window once:
// how long it took, how many things of each kind, and the first 40 names (console only).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gaze/face_detector.h"
#include "gaze/face_mesh.h"
#include "gaze/head_pointer.h"
#include "gaze/overlay.h"
#include "gaze/snapper.h"
#include "gaze/ui_targets.h"

namespace {

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

void pump() {  // keep our windows alive: there is no OpenCV window to do it here
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
}

bool pressed(int vk, bool& was) {
    const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    const bool edge = down && !was;
    was = down;
    return edge;
}

int dump(double wait) {
    for (int s = (int)wait; s > 0; --s) {
        std::printf("Move the mouse over a window... %d\r", s);
        std::fflush(stdout);
        Sleep(1000);
    }
    POINT p;
    GetCursorPos(&p);
    const HWND w = UiScanner::windowUnder(p);
    if (!w) { std::printf("\nNo window under the mouse.\n"); return 1; }
    {
        wchar_t cls[128] = L"";
        GetClassNameW(w, cls, 128);
        RECT wr{};
        GetWindowRect(w, &wr);
        std::printf("\nmouse at %ld,%ld; window class %s, %ldx%ld at %ld,%ld", p.x, p.y, narrow(cls).c_str(), wr.right - wr.left,
                    wr.bottom - wr.top, wr.left, wr.top);
    }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    int rc = 0;
    {
        UiScanner::Lister lister;
        if (!lister.init()) { std::printf("\nUI Automation did not start.\n"); rc = 1; }
        else {
            std::vector<UiTarget> t;
            for (int run = 0; run < 2; ++run) {  // the second time is what refreshes cost
                const auto t0 = std::chrono::steady_clock::now();
                lister.list(w, t);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                std::printf("\n%s: %d clickable things, listed in %.0f ms%s", processName(w).c_str(), (int)t.size(), ms,
                            run == 0 ? " (first time)" : " (again)");
            }
            std::map<std::string, int> kinds;
            for (auto& x : t) ++kinds[controlTypeName(x.type)];
            std::printf("\n");
            for (auto& k : kinds) std::printf("  %-12s %d\n", k.first.c_str(), k.second);
            for (int i = 0; i < (int)t.size() && i < 40; ++i)
                std::printf("  %-10s %4ld,%4ld %3ldx%-3ld %s\n", controlTypeName(t[i].type), t[i].r.left, t[i].r.top,
                            t[i].r.right - t[i].r.left, t[i].r.bottom - t[i].r.top, narrow(t[i].name).c_str());
        }
    }
    CoUninitialize();
    return rc;
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);  // real screen pixels
    std::string label = "live";
    bool mouse = false, doDump = false;
    double wait = 4;
    int camIndex = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--label" && i + 1 < argc) label = argv[++i];
        else if (a == "--mouse") mouse = true;
        else if (a == "--dump") doDump = true;
        else if (a == "--wait" && i + 1 < argc) wait = std::stod(argv[++i]);
        else if (a == "--camera" && i + 1 < argc) camIndex = std::stoi(argv[++i]);
        else {
            std::cerr << "usage: snap_check [--label NAME] [--mouse] [--camera I]\n       snap_check --dump [--wait S]\n";
            return 1;
        }
    }
    if (doDump) return dump(wait);

    const int W = GetSystemMetrics(SM_CXSCREEN);
    HDC dc = GetDC(nullptr);
    const int mmW = GetDeviceCaps(dc, HORZSIZE);
    ReleaseDC(nullptr, dc);
    const double cm = mmW > 0 ? W * 10.0 / mmW : 64.0;
    const double dpi = GetDpiForSystem() / 96.0;

    // head pointing: the same models and calibration as pointing_eval
    std::unique_ptr<FaceDetector> det;
    std::unique_ptr<FaceMesh> mesh;
    cv::VideoCapture cap;
    HeadPointer hp;
    if (!mouse) {
        HeadPointer::Calibration cal;
        if (!HeadPointer::load(cal, CALIB_FILE)) {
            std::cerr << "No head calibration yet. Run pointing_eval first (or use --mouse).\n";
            return 1;
        }
        hp.setCalibration(cal);
        const std::string yunet = std::string(MODEL_DIR) + "/face_detection_yunet_2023mar.onnx";
        const std::string meshPath = std::string(MODEL_DIR) + "/face_landmark.tflite";
        if (!std::filesystem::exists(yunet) || !std::filesystem::exists(meshPath)) {
            std::cerr << "Missing face models. Run: powershell -ExecutionPolicy Bypass -File scripts\\setup.ps1\n";
            return 1;
        }
        det = std::make_unique<FaceDetector>(yunet);
        mesh = std::make_unique<FaceMesh>(meshPath);
        cap.open(camIndex);
        if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }
    }

    OverlayDot ring;
    ring.create((int)(40 * dpi), 0x3D9BFF, OverlayDot::Style::Ring);
    OverlayShape box;
    box.create();
    OverlayShape badges[Snapper::kMaxLabels];
    for (auto& b : badges) b.create();

    UiScanner scanner;
    scanner.start(0.5);
    Snapper snap(cm);

    std::printf("Pointing with %s. Esc to stop. Nothing is clicked.\n", mouse ? "the mouse" : "your head");
    struct AppStats { std::vector<double> scanMs, count; };
    std::map<std::string, AppStats> apps;
    int lastScans = 0, changes = 0, flickers = 0;
    int why[5] = {};  // changes by reason: none, picked from nothing, switched, left, gone from the list
    double picked = 0, total = 0;
    std::vector<std::pair<double, std::wstring>> history;  // recent picks, for flicker counting
    bool escWas = false;
    const auto t0 = std::chrono::steady_clock::now();
    double lastT = 0;
    cv::Mat frame;

    while (true) {
        pump();
        if (pressed(VK_ESCAPE, escWas)) break;
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        bool have = false;
        cv::Point2f p;
        if (mouse) {
            POINT c;
            GetCursorPos(&c);
            p = cv::Point2f((float)c.x, (float)c.y);
            have = true;
            Sleep(15);
        } else {
            if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
            cv::flip(frame, frame, 1);
            Face face;
            HeadPose pose;
            if (det->detect(frame, face) && mesh->run(frame, face, pose) && pose.presence > 0.5f) {
                p = hp.update(pose.yaw, pose.pitch, t);
                have = true;
            }
        }
        const double dt = t - lastT;
        lastT = t;
        total += dt;

        ring.show(have && !mouse);
        if (!have) { box.show(false); for (auto& b : badges) b.show(false); continue; }
        if (!mouse) ring.moveTo((int)p.x, (int)p.y);
        scanner.setPoint((int)p.x, (int)p.y);
        const UiScanner::Snapshot s = scanner.latest();
        if (s.scans != lastScans && s.window) {
            AppStats& a = apps[processName(s.window)];
            a.scanMs.push_back(s.scanMs);
            a.count.push_back((double)s.targets.size());
            lastScans = s.scans;
        }

        const Snapper::Result r = snap.update(s.targets, p.x, p.y, t);
        if (r.has) {
            picked += dt;
            box.outline(r.rect, 0x3D9BFF, std::max(2, (int)(3 * dpi)));
            box.show(true);
        } else {
            box.show(false);
        }
        for (int i = 0; i < Snapper::kMaxLabels; ++i) {
            if (i < (int)r.labels.size()) {
                const RECT& q = s.targets[r.labels[i]].r;
                const int sz = (int)(20 * dpi);
                badges[i].badge(i + 1, q.left + sz / 3, q.top + sz / 3, sz, r.labels[i] == r.pick ? 0x2B6FD6 : 0x444444);
                badges[i].show(true);
            } else {
                badges[i].show(false);
            }
        }
        if (r.changed) {
            ++changes;
            ++why[(int)r.why];
            const std::wstring now = r.pick >= 0 ? s.targets[r.pick].name : L"";
            // back to what was picked just before, within a second: a flicker
            if (history.size() >= 2 && history[history.size() - 2].second == now && t - history.back().first < 1.0) ++flickers;
            history.push_back({t, now});
            if (history.size() > 8) history.erase(history.begin());
            if (r.pick >= 0)
                std::printf("%6.1f s  [%s] %s%s\n", t, controlTypeName(s.targets[r.pick].type), narrow(now).c_str(),
                            r.labels.empty() ? "" : ("   (" + std::to_string(r.labels.size()) + " numbered)").c_str());
            else
                std::printf("%6.1f s  (nothing)\n", t);
        }
    }
    scanner.stop();
    ring.show(false);
    box.show(false);
    for (auto& b : badges) b.show(false);
    cap.release();

    // save numbers only
    std::time_t tt = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&tt));
    std::string md = std::string("# Snapping check: ") + label + "\n\nMeasured " + date + " with `snap_check`, pointing with " +
                     (mouse ? "the mouse" : "the head") + ". Nothing was clicked. Names of buttons are not saved.\n\n";
    char buf[1024];
    std::snprintf(buf, sizeof buf,
                  "- time: %.0f s, something picked %.0f%% of it\n- the pick changed %d times (%.1f per minute); "
                  "flickered back within 1 s %d times\n- why: picked from nothing %d, switched to a closer one %d, left it %d, it left the list %d\n\n| program | listings | listing time (median) | clickable things (median) |\n|---|---|---|---|\n",
                  total, total > 0 ? 100.0 * picked / total : 0.0, changes, total > 0 ? changes * 60.0 / total : 0.0, flickers,
                  why[1], why[2], why[3], why[4]);
    md += buf;
    for (auto& a : apps) {
        std::snprintf(buf, sizeof buf, "| %s | %d | %.0f ms | %.0f |\n", a.first.c_str(), (int)a.second.scanMs.size(),
                      median(a.second.scanMs), median(a.second.count));
        md += buf;
    }
    const std::string out = std::string(RESULTS_DIR) + "/snap_check_" + label + ".md";
    std::ofstream(out) << md;
    std::cout << "\n" << md << "\nSaved " << out << "\n";
    return 0;
}
