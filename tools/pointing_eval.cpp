// pointing_eval: how well can you point at the screen with your head? Step 2 of gaze mode.
//
//   pointing_eval [--label normal] [--camera I] [--gain 1.0] [--mincut 1.0] [--beta 0.005] [--precision 1.0]
//   pointing_eval --replay results/pointing_eval_normal_frames.csv [--mincut X] [--beta Y] [--precision Z]
//
// 1. Calibration: a yellow dot appears in the middle and near each corner of the screen. Point your
//    nose at it (turn your head) and keep it there: once your head is still the dot turns green, records, and moves on.
// 2. A blue ring then follows your nose. Try it for a few seconds.
// 3. Test: nine dots, one at a time, in a fixed mixed-up order. Move the ring onto each one and
//    hold it there: each dot waits until the ring is on it, then records 1 s.
// Keys (work whichever window is in front): SPACE start, Esc stop.
//
// For every dot it measures: how far the ring stays from the dot (error), how much it shakes, and
// how long it takes to get there, raw and smoothed. Writes results/pointing_eval_<label>.md and
// _frames.csv (head angles per frame, so a run can be replayed with other smoothing settings), and
// saves the calibration to gaze_calibration.txt in the project folder. Nothing personal is saved:
// no images, only numbers. The real mouse is never moved.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gaze/face_detector.h"
#include "gaze/face_mesh.h"
#include "gaze/head_pointer.h"
#include "gaze/overlay.h"

namespace {

constexpr double kTestMax = 6.0, kHold = 1.0;  // test, per dot: at most kTestMax to get the ring there, then hold
// calibration, per dot: wait at least kCalMin, then until the head is still (at most kCalMax), then
// record kCalHold seconds
constexpr double kCalMin = 0.8, kCalMax = 6.0, kCalHold = 0.8;
constexpr double kTry = 4.0;                  // seconds to try the ring before the test
// calibration dots, as fractions of the screen: middle, then the corners
const cv::Point2f kCal[] = {{0.5f, 0.5f}, {0.1f, 0.1f}, {0.9f, 0.1f}, {0.9f, 0.9f}, {0.1f, 0.9f}};
// test dots: a 3x3 grid, in a fixed mixed-up order so every run is the same
const cv::Point2f kTest[] = {{0.5f, 0.5f},   {0.15f, 0.15f}, {0.85f, 0.85f}, {0.85f, 0.15f}, {0.15f, 0.85f},
                             {0.5f, 0.15f},  {0.5f, 0.85f},  {0.15f, 0.5f},  {0.85f, 0.5f}};
constexpr int kNumCal = 5, kNumTest = 9;

struct Sample {
    char stage;   // 'c' calibration, 't' test
    int dot;      // which dot
    char phase;   // 's' settling (getting there), 'h' holding
    double t;     // seconds since the start
    bool found;   // face and head angles measured
    float turn, nod;
    float tx, ty; // where the dot is, screen pixels
};

struct Screen {
    int W = 1920, H = 1080, mmW = 0;
    double pxPerCm() const { return mmW > 0 ? W * 10.0 / mmW : 0.0; }
};

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0, double d = 0, double e = 0) {
    char buf[512];
    std::snprintf(buf, sizeof buf, f, a, b, c, d, e);
    return buf;
}
double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

// The results for the test dots, recomputed from the head angles with the given smoothing.
std::string analyze(const std::vector<Sample>& s, const HeadPointer::Calibration& cal, const Screen& sc, double gain,
                    double minCut, double beta, double precision) {
    HeadPointer hp;
    hp.setCalibration(cal);
    hp.setGain(gain, {sc.W * 0.5f, sc.H * 0.5f});
    hp.setSmoothing(minCut, beta);
    hp.setPrecision(precision);
    const double cm = sc.pxPerCm();
    const double reachR = cm > 0 ? 1.5 * cm : 80.0;  // "got there": within 1.5 cm

    struct Dot { std::vector<cv::Point2f> raw, smooth; double start = -1, reached = -1; cv::Point2f target; int frames = 0, lost = 0; };
    Dot dots[kNumTest];
    for (const Sample& x : s) {
        if (x.stage != 't') continue;
        Dot& d = dots[x.dot];
        d.target = {x.tx, x.ty};
        if (d.start < 0) d.start = x.t;
        ++d.frames;
        if (!x.found) { ++d.lost; continue; }
        const cv::Point2f r = hp.raw(x.turn, x.nod), p = hp.update(x.turn, x.nod, x.t);
        if (d.reached < 0 && cv::norm(p - d.target) <= reachR) d.reached = x.t - d.start;
        if (x.phase == 'h') { d.raw.push_back(r); d.smooth.push_back(p); }
    }
    auto stats = [](const std::vector<cv::Point2f>& v, cv::Point2f target, double& err, double& shake) {
        err = shake = 0;
        if (v.empty()) return;
        cv::Point2f m(0, 0);
        for (auto& p : v) { m += p; err += cv::norm(p - target); }
        m *= 1.f / v.size();
        err /= v.size();
        for (auto& p : v) shake += (p - m).dot(p - m);
        shake = std::sqrt(shake / v.size());
    };
    auto both = [&](double px) { return cm > 0 ? fmt("%.0f px (%.1f cm)", px, px / cm) : fmt("%.0f px", px); };

    std::string md = fmt("Smoothing: One Euro filter, min cutoff %.2f Hz, beta %.4f. Gain %.2f. Precision (share of slow movements kept, 1 = off) %.2f. "
                         "\"Reached\": the smoothed ring first within 1.5 cm of the dot.\n\n",
                         minCut, beta, gain, precision);
    md += "| dot | where | error raw | error smoothed | shake raw | shake smoothed | reached after | face lost |\n"
          "|---|---|---|---|---|---|---|---|\n";
    std::vector<double> eR, eS, kR, kS, reach;
    int notReached = 0;
    for (int i = 0; i < kNumTest; ++i) {
        const Dot& d = dots[i];
        if (!d.frames) continue;
        double er, ks, es, kss;
        stats(d.raw, d.target, er, ks);
        stats(d.smooth, d.target, es, kss);
        eR.push_back(er); eS.push_back(es); kR.push_back(ks); kS.push_back(kss);
        if (d.reached >= 0) reach.push_back(d.reached); else ++notReached;
        md += fmt("| %.0f | %.0f%%, %.0f%% | ", i + 1, kTest[i].x * 100, kTest[i].y * 100) + both(er) + " | " + both(es) +
              " | " + both(ks) + " | " + both(kss) + " | " + (d.reached >= 0 ? fmt("%.2f s", d.reached) : std::string("not reached")) +
              " | " + fmt("%.0f of %.0f |\n", d.lost, d.frames);
    }
    md += "\n**Median over the dots: error " + both(median(eS)) + " smoothed (" + both(median(eR)) + " raw), shake " +
          both(median(kS)) + " smoothed (" + both(median(kR)) + " raw), reached after " + fmt("%.2f s", median(reach)) +
          (notReached ? fmt(" (%.0f dots not reached)", notReached) : std::string()) + ".**\n";
    md += "\nError is the average distance from the dot while holding: it includes both aim and shake. Shake is the "
          "spread around the ring's own average position.\n";
    return md;
}

std::string calLine(const HeadPointer::Calibration& c, const Screen& sc, double gain) {
    return fmt("# calibration %.8g %.8g %.8g ", c.ax[0], c.ax[1], c.ax[2]) + fmt("%.8g %.8g %.8g ", c.ay[0], c.ay[1], c.ay[2]) +
           fmt("screen %.0f %.0f %.0f gain %.4f", sc.W, sc.H, sc.mmW, gain);
}

void saveCsv(const std::vector<Sample>& s, const std::string& path, const HeadPointer::Calibration& c, const Screen& sc, double gain) {
    std::ofstream f(path);
    f << calLine(c, sc, gain) << "\nstage,dot,phase,t,found,turn,nod,target_x,target_y\n";
    for (const Sample& x : s)
        f << x.stage << ',' << x.dot << ',' << x.phase << ',' << x.t << ',' << (x.found ? 1 : 0) << ',' << x.turn << ','
          << x.nod << ',' << x.tx << ',' << x.ty << '\n';
}

bool loadCsv(const std::string& path, std::vector<Sample>& s, HeadPointer::Calibration& c, Screen& sc, double& gain) {
    std::ifstream f(path);
    std::string line, word;
    if (!f || !std::getline(f, line)) return false;
    std::istringstream h(line);
    h >> word >> word >> c.ax[0] >> c.ax[1] >> c.ax[2] >> c.ay[0] >> c.ay[1] >> c.ay[2] >> word >> sc.W >> sc.H >> sc.mmW >> word >> gain;
    if (!h) return false;
    c.ok = true;
    std::getline(f, line);  // column names
    while (std::getline(f, line)) {
        Sample x{};
        int found = 0;
        char comma;
        std::istringstream r(line);
        r >> x.stage >> comma >> x.dot >> comma >> x.phase >> comma >> x.t >> comma >> found >> comma >> x.turn >> comma >>
            x.nod >> comma >> x.tx >> comma >> x.ty;
        if (!r) continue;
        x.found = found != 0;
        s.push_back(x);
    }
    return true;
}

// The head has come to rest: over the last half second of this calibration dot, turn and nod each
// stayed within 3 degrees (the measurement itself shakes by about half a degree).
bool stillOnDot(const std::vector<Sample>& s, int dot) {
    int n = 0;
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (auto it = s.rbegin(); it != s.rend() && it->stage == 'c' && it->dot == dot && n < 15; ++it) {
        if (!it->found) return false;
        lo[0] = std::min(lo[0], it->turn); hi[0] = std::max(hi[0], it->turn);
        lo[1] = std::min(lo[1], it->nod); hi[1] = std::max(hi[1], it->nod);
        ++n;
    }
    return n >= 15 && hi[0] - lo[0] < 3.f && hi[1] - lo[1] < 3.f;
}

// The calibration from the dots recorded so far. ok[i]: dot i has enough frames. worst: the dot
// that fits the others worst (left out of the fit, how far off it lands), and by how much.
struct CalResult {
    HeadPointer::Calibration cal;
    bool ok[kNumCal] = {};
    int worst = -1;
    double worstPx = 0;
};
CalResult fitCalibration(const std::vector<Sample>& samples, const Screen& sc) {
    CalResult r;
    cv::Point2f ang[kNumCal], scr[kNumCal];
    for (int i = 0; i < kNumCal; ++i) {
        std::vector<double> tu, no;
        for (const Sample& x : samples)
            if (x.stage == 'c' && x.dot == i && x.phase == 'h' && x.found) { tu.push_back(x.turn); no.push_back(x.nod); }
        r.ok[i] = tu.size() >= 5;
        if (r.ok[i]) ang[i] = cv::Point2f((float)median(tu), (float)median(no));
        scr[i] = cv::Point2f(kCal[i].x * sc.W, kCal[i].y * sc.H);
        if (!r.ok[i] && r.worst < 0) { r.worst = i; r.worstPx = 1e9; }  // a dot with no face: redo it first
    }
    if (r.worst >= 0) return r;
    std::vector<cv::Point2f> a(ang, ang + kNumCal), s(scr, scr + kNumCal);
    HeadPointer::fit(a, s, r.cal);
    for (int i = 0; i < kNumCal; ++i) {  // leave each dot out in turn
        std::vector<cv::Point2f> a4, s4;
        for (int j = 0; j < kNumCal; ++j) if (j != i) { a4.push_back(ang[j]); s4.push_back(scr[j]); }
        HeadPointer::Calibration c4;
        if (!HeadPointer::fit(a4, s4, c4)) continue;
        HeadPointer p;
        p.setCalibration(c4);
        p.setGain(1.0, {0, 0});
        const double off = cv::norm(p.raw(ang[i].x, ang[i].y) - scr[i]);
        if (off > r.worstPx) { r.worstPx = off; r.worst = i; }
    }
    // how far the full fit puts each dot from where it is
    double full = 0;
    HeadPointer p;
    p.setCalibration(r.cal);
    p.setGain(1.0, {0, 0});
    for (int i = 0; i < kNumCal; ++i) full = std::max(full, (double)cv::norm(p.raw(ang[i].x, ang[i].y) - scr[i]));
    r.cal.ok = full <= 0.12 * sc.W;
    r.worstPx = full;  // reported number: the full fit's worst dot
    return r;
}

bool pressed(int vk, bool& was) {  // a key press, whichever window has the keyboard
    const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    const bool edge = down && !was;
    was = down;
    return edge;
}

}  // namespace

int main(int argc, char** argv) {
    std::string label = "normal", replay;
    int camIndex = 0;
    double gain = 1.0, minCut = 1.0, beta = 0.005, precision = 1.0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--label" && i + 1 < argc) label = argv[++i];
        else if (a == "--camera" && i + 1 < argc) camIndex = std::stoi(argv[++i]);
        else if (a == "--gain" && i + 1 < argc) gain = std::stod(argv[++i]);
        else if (a == "--mincut" && i + 1 < argc) minCut = std::stod(argv[++i]);
        else if (a == "--beta" && i + 1 < argc) beta = std::stod(argv[++i]);
        else if (a == "--precision" && i + 1 < argc) precision = std::stod(argv[++i]);
        else if (a == "--replay" && i + 1 < argc) replay = argv[++i];
        else {
            std::cerr << "usage: pointing_eval [--label normal] [--camera I] [--gain 1.0] [--mincut 1.0] [--beta 0.005] [--precision 1.0]\n"
                         "       pointing_eval --replay results/pointing_eval_normal_frames.csv [--mincut X] [--beta Y] [--precision Z]\n";
            return 1;
        }
    }

    if (!replay.empty()) {
        std::vector<Sample> s;
        HeadPointer::Calibration cal;
        Screen sc;
        double g = 1.0;
        if (!loadCsv(replay, s, cal, sc, g)) { std::cerr << "Could not read " << replay << "\n"; return 1; }
        std::cout << analyze(s, cal, sc, g, minCut, beta, precision);
        return 0;
    }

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
    const double reachPx = sc.pxPerCm() > 0 ? 1.5 * sc.pxPerCm() : 80.0;  // the ring is "on" a dot within 1.5 cm

    const std::string yunet = std::string(MODEL_DIR) + "/face_detection_yunet_2023mar.onnx";
    const std::string meshPath = std::string(MODEL_DIR) + "/face_landmark.tflite";
    if (!std::filesystem::exists(yunet) || !std::filesystem::exists(meshPath)) {
        std::cerr << "Missing face models. Run: powershell -ExecutionPolicy Bypass -File scripts\\setup.ps1\n";
        return 1;
    }
    FaceDetector det(yunet);
    FaceMesh mesh(meshPath);
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }

    OverlayDot target, ring;
    OverlayDot targetRec;  // the same dot in green: recording this dot
    target.create((int)(34 * dpi), 0xFFC83D, OverlayDot::Style::Target);
    targetRec.create((int)(34 * dpi), 0x3DDC84, OverlayDot::Style::Target);
    ring.create((int)(46 * dpi), 0x3D9BFF, OverlayDot::Style::Ring);

    // a small camera view at the left edge, between the dots
    const std::string win = "Vision - head pointing test";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);
    const int camW = 240, camH = 180;
    cv::moveWindow(win, 0, sc.H / 2 - camH / 2 - 40);

    HeadPointer hp;
    hp.setGain(gain, {sc.W * 0.5f, sc.H * 0.5f});
    hp.setSmoothing(minCut, beta);
    hp.setPrecision(precision);
    HeadPointer::Calibration cal;

    enum Stage { Waiting, Calibrating, Trying, Testing, Done } stage = Waiting;
    std::vector<Sample> samples;
    int dot = 0;
    double dotStart = 0, tryStart = 0, holdStart = -1, calWorst = 0;
    int redos = 0;         // calibration dots shown again because they did not fit
    bool redoing = false;  // the dot on screen is one of those
    bool spaceWas = false, escWas = false, quit = false;
    const auto t0 = std::chrono::steady_clock::now();
    auto now = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    cv::Mat frame, small;

    while (stage != Done && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);
        const double t = now();
        Face face;
        HeadPose pose;
        const bool found = det.detect(frame, face) && mesh.run(frame, face, pose) && pose.presence > 0.5f;
        cv::Point2f ringPos(-1e5f, -1e5f);  // where the ring is this frame (far away: not shown)
        if (found && (stage == Trying || stage == Testing)) ringPos = hp.update(pose.yaw, pose.pitch, t);

        const cv::Point2f* dots = stage == Calibrating ? kCal : kTest;
        const cv::Point2f tgt(dots[dot].x * sc.W, dots[dot].y * sc.H);
        std::string status;
        if (stage == Waiting) {
            status = "SPACE to start, Esc to stop";
        } else if (stage == Calibrating || stage == Testing) {
            const double in = t - dotStart;
            const bool cal1 = stage == Calibrating;
            // each dot records only once the head is still on it (calibration) or the ring is on it (test)
            const char phase = holdStart < 0 ? 's' : 'h';
            samples.push_back({cal1 ? 'c' : 't', dot, phase, t, found, pose.yaw, pose.pitch, tgt.x, tgt.y});
            status = cal1 ? fmt("Calibrating: dot %.0f of %.0f", dot + 1, kNumCal) + (holdStart < 0 ? "  point at it..." : "  hold")
                          : fmt("Test: dot %.0f of %.0f", dot + 1, kNumTest) + (holdStart < 0 ? "  move the ring onto it" : "  hold");
            // recording starts once the head is still (calibration) or the ring is on the dot (test)
            if (holdStart < 0 && (cal1 ? in >= kCalMin && (stillOnDot(samples, dot) || in >= kCalMax)
                                       : cv::norm(ringPos - tgt) <= reachPx || in >= kTestMax))
                holdStart = t;
            const bool next = holdStart >= 0 && t - holdStart >= (cal1 ? kCalHold : kHold);
            if (next) {
                holdStart = -1;
                ++dot;
                if (stage == Calibrating && redoing) dot = kNumCal;  // a redone dot goes straight back to the fit
                dotStart = t;
                const int count = stage == Calibrating ? kNumCal : kNumTest;
                if (dot >= count && stage == Calibrating) {
                    // do the five dots agree with one straight-line fit? A dot recorded while looking
                    // somewhere else lands far off: show just that one again (up to 3 times)
                    const CalResult r = fitCalibration(samples, sc);
                    calWorst = r.worstPx;
                    if (!r.cal.ok) {
                        if (++redos > 3) {
                            std::cerr << "Calibration did not settle after 3 redone dots. Run it again and keep your nose "
                                         "on each dot until it turns green and moves on.\n";
                            quit = true;
                            break;
                        }
                        std::cerr << "Calibration: dot " << r.worst + 1 << " does not fit the others, showing it again.\n";
                        for (Sample& x : samples)
                            if (x.stage == 'c' && x.dot == r.worst) x.stage = 'x';  // kept in the CSV, not used
                        dot = r.worst;
                        redoing = true;
                        continue;
                    }
                    cal = r.cal;
                    hp.setCalibration(cal);
                    HeadPointer::save(cal, CALIB_FILE);
                    stage = Trying;
                    tryStart = t;
                    dot = 0;
                } else if (dot >= count) {
                    stage = Done;
                }
            }
        } else if (stage == Trying) {
            status = fmt("Try the ring: the test starts in %.0f s", std::ceil(kTry - (t - tryStart)));
            if (t - tryStart >= kTry) { stage = Testing; dotStart = t; dot = 0; }
        }

        // the markers on screen
        const bool showTarget = stage == Calibrating || stage == Testing;
        const bool green = holdStart >= 0;  // recording this dot
        target.show(showTarget && !green);
        targetRec.show(showTarget && green);
        if (showTarget) {
            const cv::Point2f* d2 = stage == Calibrating ? kCal : kTest;
            OverlayDot& td = green ? targetRec : target;
            td.moveTo((int)(d2[dot].x * sc.W), (int)(d2[dot].y * sc.H));
        }
        const bool showRing = (stage == Trying || stage == Testing) && found;
        if (showRing) {
            ring.moveTo((int)ringPos.x, (int)ringPos.y);
        }
        ring.show(showRing);

        cv::resize(frame, small, {camW, camH});
        if (!found) status += "  (no face)";
        cv::rectangle(small, {0, 0, camW, 22}, {20, 20, 20}, cv::FILLED);
        cv::putText(small, status, {6, 15}, cv::FONT_HERSHEY_SIMPLEX, 0.38, found ? cv::Scalar(0, 255, 255) : cv::Scalar(0, 140, 255),
                    1, cv::LINE_AA);
        cv::imshow(win, small);
        cv::waitKey(1);
        if (pressed(VK_ESCAPE, escWas) || cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1) quit = true;
        if (stage == Waiting && pressed(VK_SPACE, spaceWas)) { stage = Calibrating; dotStart = now(); dot = 0; }
    }
    target.show(false);
    targetRec.show(false);
    ring.show(false);
    cv::destroyAllWindows();
    cap.release();  // let go of the camera now, not when Enter is pressed: another tool may need it

    const bool tested = std::any_of(samples.begin(), samples.end(), [](const Sample& x) { return x.stage == 't'; });
    const std::string out = std::string(RESULTS_DIR) + "/pointing_eval_" + label;
    if (!cal.ok || !tested) {
        // keep the head angles so a failed calibration can be looked at (numbers only)
        if (!samples.empty()) {
            saveCsv(samples, out + "_failed_frames.csv", cal, sc, gain);
            std::cout << "Stopped before the test. Head angles saved in " << out << "_failed_frames.csv\n";
        } else {
            std::cout << "Stopped before the test, nothing saved.\n";
        }
        std::cout << "(Press Enter to close.)\n";
        std::cin.get();
        return 0;
    }

    std::time_t tt = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&tt));
    const std::string md = std::string("# Head pointing test: ") + label + "\n\nMeasured " + date + " with `pointing_eval` on a " +
                           fmt("%.0f x %.0f px screen (%.0f cm wide)", sc.W, sc.H, sc.mmW / 10.0) +
                           ". Calibration: 5 dots (middle and corners at 10%/90%), each recorded for 0.8 s once the head is still. Test: 9 dots in a 3x3 grid at 15%/50%/85%, "
                           "each dot waits until the ring is within 1.5 cm (at most 6 s), then records 1 s of holding. Calibration fit: the worst of the 5 dots is " +
                           fmt("%.0f px", calWorst) + " from where the fit puts it.\n\n" + analyze(samples, cal, sc, gain, minCut, beta, precision);
    std::error_code ec;
    std::filesystem::create_directories(RESULTS_DIR, ec);
    std::ofstream(out + ".md") << md;
    saveCsv(samples, out + "_frames.csv", cal, sc, gain);
    std::cout << md << "\nSaved " << out << ".md and " << out << "_frames.csv; calibration in " << CALIB_FILE
              << "\n(Press Enter to close.)\n";
    std::cin.get();
    return 0;
}
