// three_check: redesign step 2. Is "three fingers" told apart from open palm and peace, and are the
// three fingers -> fist (minimise) and fist -> three fingers (bring back) changes caught, without
// firing by accident?
//
//   three_check [--camera I] [--hold-before S] [--gap S] [--hold-after S]
//   three_check --replay results/three_check_<date>_frames.csv [same tuning flags] [--list]
//
// Guided rounds (SPACE starts each one):
//   1-4. hold a shape for 5 s: three fingers, three fingers tilted, open palm, peace
//   5. three fingers -> fist, 10 times     6. fist -> three fingers, 10 times   (SPACE again when done)
//   7. everyday movement, 30 s: no minimise / bring back expected
// Keys: SPACE start / finish a round, R redo the last round, S skip, Esc stop and save.
//
// It never presses keys or touches windows. Every run saves its own files:
// results/three_check_<date>.md (summary) and results/three_check_<date>_frames.csv (one row per frame:
// time and shape seen; no images). --replay runs the detector again on a saved file.
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gesture/gestures.h"
#include "gesture/hand_tracker.h"
#include "gesture/three_fist.h"

namespace {

bool g_list = false;

struct Round {
    const char* name;
    const char* hint;
    Sym hold;       // hold rounds: the shape asked for (None: not a hold round)
    int expect;     // transition rounds: ThreeFist::Minimise / BringBack; 0: none expected
    int asked;      // transitions asked for
    double seconds; // 0: until SPACE
};
const Round kRounds[] = {
    {"hold THREE FINGERS", "index, middle and ring finger up, little finger down, palm to the camera", Sym::T, 0, 0, 5},
    {"hold THREE FINGERS, tilted", "the same, hand turned or tilted 30-45 degrees", Sym::T, 0, 0, 5},
    {"hold OPEN PALM", "all fingers up (should NOT be read as three fingers)", Sym::O, 0, 0, 5},
    {"hold PEACE", "index and middle up (should NOT be read as three fingers)", Sym::P, 0, 0, 5},
    {"MINIMISE x10", "three fingers, close them into a fist. Between tries open your palm or drop the hand. SPACE when done", Sym::None, ThreeFist::Minimise, 10, 0},
    {"BRING BACK x10", "fist, open it into three fingers and hold a moment. Between tries open your palm or drop the hand. SPACE when done", Sym::None, ThreeFist::BringBack, 10, 0},
    {"everyday movement", "open and close your hand, make fists, open palm, peace, point, reach for the mouse. No minimise", Sym::None, 0, 0, 30},
};
constexpr int kNumRounds = sizeof(kRounds) / sizeof(kRounds[0]);

struct Frame {
    int round;
    double t;
    bool hand;
    char sym;
    int det;  // 0 none, 1 minimise, 2 bring back (as detected while recording)
};

Sym fromLetter(char c) {
    for (int i = 0; i < (int)Sym::Count; ++i)
        if (kLetter[i] == c) return (Sym)i;
    return Sym::None;
}

std::string pct(int n, int d) {
    if (d <= 0) return "-";
    char b[16];
    std::snprintf(b, sizeof b, "%.0f%%", 100.0 * n / d);
    return b;
}

std::string summarise(const std::vector<Frame>& frames, const ThreeFist::Params& p, const std::string& source) {
    std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&now));
    char params[200];
    std::snprintf(params, sizeof params, "first shape held %.2f s, change within %.2f s, three fingers held %.2f s "
                  "before bring back, no bring back %.1f s after a minimise", p.holdBefore, p.gapSec, p.holdAfter, p.afterMinimise);
    std::string md = std::string("# Three fingers / fist check (redesign step 2)\n\n") + date + ", " + source +
                     ".\nDetector: " + params + ".\n\n## Holding a shape (raw, every frame)\n\n"
                     "| round | frames with a hand | seen as asked | seen as three fingers | other |\n|---|---|---|---|---|\n";
    for (int r = 0; r < kNumRounds; ++r) {
        if (kRounds[r].hold == Sym::None) continue;
        int n = 0, asked = 0, three = 0, noHand = 0;
        int other[(int)Sym::Count] = {};
        for (const Frame& f : frames) {
            if (f.round != r) continue;
            if (!f.hand) { ++noHand; continue; }
            ++n;
            const Sym s = fromLetter(f.sym);
            asked += s == kRounds[r].hold;
            three += s == Sym::T;
            if (s != kRounds[r].hold && s != Sym::T) ++other[(int)s];
        }
        if (n + noHand == 0) continue;
        std::string o;
        for (int i = 0; i < (int)Sym::Count; ++i)
            if (other[i]) o += (o.empty() ? "" : ", ") + std::string(i ? kSymName[i] : "unclear") + " " + pct(other[i], n);
        md += std::string("| ") + kRounds[r].name + " | " + std::to_string(n) + " (" + pct(noHand, n + noHand) + " without) | **" +
              pct(asked, n) + "** | " + (kRounds[r].hold == Sym::T ? "-" : pct(three, n)) + " | " + (o.empty() ? "-" : o) + " |\n";
    }
    md += "\n## Changes\n\n| round | asked | minimise | bring back | result |\n|---|---|---|---|---|\n";
    int caught = 0, asked = 0, wrong = 0, falseN = 0;
    double stillSec = 0;
    for (int r = 0; r < kNumRounds; ++r) {
        if (kRounds[r].hold != Sym::None) continue;
        ThreeFist det(p);
        int mn = 0, bb = 0, n = 0;
        double t0 = -1, t1 = 0;
        for (const Frame& f : frames) {
            if (f.round != r) continue;
            if (t0 < 0) t0 = f.t;
            t1 = f.t;
            ++n;
            const int a = det.update(f.t, f.hand, fromLetter(f.sym));
            if (a && g_list) std::printf("round %d  t=%6.2f  %s\n", r + 1, f.t, a == 1 ? "minimise" : "bring back");
            mn += a == ThreeFist::Minimise;
            bb += a == ThreeFist::BringBack;
        }
        if (n == 0) continue;
        const Round& rd = kRounds[r];
        std::string result;
        if (rd.expect) {
            const int good = rd.expect == ThreeFist::Minimise ? mn : bb, bad = rd.expect == ThreeFist::Minimise ? bb : mn;
            caught += std::min(good, rd.asked);
            asked += rd.asked;
            wrong += bad;
            result = std::to_string(good) + " of " + std::to_string(rd.asked) + " caught" +
                     (bad ? ", " + std::to_string(bad) + " of the other kind" : "") + (good > rd.asked ? " (more than asked)" : "");
        } else {
            falseN += mn + bb;
            stillSec += std::max(0.0, t1 - t0);
            result = std::to_string(mn + bb) + " false";
        }
        md += std::string("| ") + rd.name + " | " + std::to_string(rd.asked) + " | " + std::to_string(mn) + " | " +
              std::to_string(bb) + " | " + result + " |\n";
    }
    char tail[200];
    std::snprintf(tail, sizeof tail, "\n**Caught: %s** (%d of %d), the other kind: %d. **False: %d** in %.0f s of everyday movement.\n",
                  pct(caught, asked).c_str(), caught, asked, wrong, falseN, stillSec);
    return md + tail;
}

void save(const std::vector<Frame>& frames, const ThreeFist::Params& p, const std::string& out) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ec);
    std::ofstream(out + ".md") << summarise(frames, p, "recorded live");
    std::ofstream csv(out + "_frames.csv");
    csv << "round,t,hand,shape,detected\n";
    for (const Frame& f : frames) csv << f.round + 1 << ',' << f.t << ',' << (f.hand ? 1 : 0) << ',' << f.sym << ',' << f.det << '\n';
}

std::vector<Frame> load(const std::string& path) {
    std::vector<Frame> v;
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::stringstream ss(line);
        std::string c[5];
        for (auto& s : c) std::getline(ss, s, ',');
        if (c[4].empty()) continue;
        v.push_back({std::stoi(c[0]) - 1, std::stod(c[1]), c[2] == "1", c[3].empty() ? '?' : c[3][0], std::stoi(c[4])});
    }
    return v;
}

void banner(cv::Mat& img, const std::string& a, const std::string& b, const cv::Scalar& col) {
    cv::rectangle(img, {0, 0, img.cols, 70}, {20, 20, 20}, cv::FILLED);
    cv::putText(img, a, {12, 30}, cv::FONT_HERSHEY_SIMPLEX, 0.75, col, 2, cv::LINE_AA);
    cv::putText(img, b, {12, 58}, cv::FONT_HERSHEY_SIMPLEX, 0.45, {220, 220, 220}, 1, cv::LINE_AA);
}

}  // namespace

int main(int argc, char** argv) {
    ThreeFist::Params p;
    int camIndex = 0;
    std::string replay;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--list") { g_list = true; continue; }
        if (a == "--not-fresh") { p.fresh = false; continue; }
        if (i + 1 >= argc) { std::cerr << "missing value after " << a << "\n"; return 1; }
        if (a == "--camera") camIndex = std::stoi(argv[++i]);
        else if (a == "--hold-before") p.holdBefore = std::stof(argv[++i]);
        else if (a == "--gap") p.gapSec = std::stof(argv[++i]);
        else if (a == "--hold-after") p.holdAfter = std::stof(argv[++i]);
        else if (a == "--replay") replay = argv[++i];
        else { std::cerr << "usage: three_check [--camera I] [--hold-before S] [--gap S] [--hold-after S] [--replay frames.csv] [--list]\n"; return 1; }
    }
    if (!replay.empty()) {
        const std::vector<Frame> frames = load(replay);
        if (frames.empty()) { std::cerr << "No frames in " << replay << "\n"; return 1; }
        std::cout << summarise(frames, p, "replayed from " + replay) << "\n";
        return 0;
    }

    std::string out;
    {
        std::time_t now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M", std::localtime(&now));
        out = std::string(RESULTS_DIR) + "/three_check_" + stamp;
    }
    HandTracker tracker(MODEL_DIR);
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << " (close Vision first)\n"; return 1; }
    const std::string win = "Vision - three fingers check (Esc to stop and save)";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);

    std::vector<Frame> frames;
    std::vector<size_t> roundStart(kNumRounds, 0);
    int r = 0, mn = 0, bb = 0;
    bool recording = false, quit = false;
    ThreeFist det(p);
    cv::TickMeter clock;
    clock.start();
    double roundT0 = 0, flashUntil = 0;
    int flash = 0;
    cv::Mat frame;

    while (r < kNumRounds && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);
        clock.stop();
        const double t = clock.getTimeSec();
        clock.start();

        std::vector<cv::Point2f> lm;
        const bool hasHand = tracker.track(frame, lm);
        Sym sym = Sym::None;
        if (hasHand) {
            float pinchR = 0.f, reach = 0.f;
            sym = classifyWithThree(fingersUp(lm), lm, pinchR, reach);
            for (auto& q : lm) cv::circle(frame, q, 3, {0, 0, 255}, -1);
        }
        const Round& rd = kRounds[r];
        const std::string title = "Round " + std::to_string(r + 1) + "/" + std::to_string(kNumRounds) + ": " + rd.name;
        if (recording) {
            const int a = det.update(t, hasHand, sym);
            if (a) { flash = a; flashUntil = t + 0.8; mn += a == ThreeFist::Minimise; bb += a == ThreeFist::BringBack; }
            frames.push_back({r, t - roundT0, hasHand, kLetter[(int)sym], a});
            std::string line = rd.hold != Sym::None ? std::string("seeing: ") + (hasHand ? (sym == Sym::None ? "unclear" : kSymName[(int)sym]) : "no hand")
                                                    : "minimise " + std::to_string(mn) + "   bring back " + std::to_string(bb);
            if (rd.seconds > 0) {
                const double left = rd.seconds - (t - roundT0);
                line += "   " + std::to_string((int)std::ceil(std::max(0.0, left))) + " s left";
                if (left <= 0) { recording = false; save(frames, p, out); ++r; }
            } else {
                line += "   (SPACE when done)";
            }
            banner(frame, title + "  - recording", line, {0, 255, 0});
        } else {
            banner(frame, title, std::string(rd.hint) + ". SPACE start, R redo, S skip", {0, 255, 255});
        }
        if (t < flashUntil)
            cv::putText(frame, flash == ThreeFist::Minimise ? "MINIMISE" : "BRING BACK", {frame.cols / 2 - 120, frame.rows / 2},
                        cv::FONT_HERSHEY_SIMPLEX, 1.4, {0, 255, 0}, 3, cv::LINE_AA);
        cv::putText(frame, std::string("shape: ") + (hasHand ? (sym == Sym::None ? "unclear" : kSymName[(int)sym]) : "no hand"),
                    {12, frame.rows - 14}, cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 1, cv::LINE_AA);
        cv::imshow(win, frame);

        const int key = cv::waitKey(1);
        if (cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1 || key == 27) quit = true;
        else if (key == ' ') {
            if (!recording) {
                recording = true;
                roundStart[r] = frames.size();
                roundT0 = t;
                mn = bb = 0;
                det.reset();
            } else if (rd.seconds == 0) {
                recording = false;
                save(frames, p, out);
                ++r;
            }
        } else if (!recording && (key == 's' || key == 'S')) ++r;
        else if (!recording && (key == 'r' || key == 'R') && r > 0) {
            --r;
            frames.resize(roundStart[r]);
        }
        if (recording && quit) frames.resize(roundStart[r]);
    }
    cv::destroyAllWindows();
    if (frames.empty()) { std::cout << "No rounds recorded, nothing saved.\n"; return 0; }
    save(frames, p, out);
    std::cout << summarise(frames, p, "recorded live") << "\nSaved " << out << ".md and " << out << "_frames.csv\n(Press Enter to close.)\n";
    std::cin.get();
    return 0;
}
