// swipe_check: redesign step 1. Can open-palm swipes be caught reliably, without firing by accident?
//
//   swipe_check [--camera I] [--travel X] [--window S] [--open X] [--dominance X] [--straight X]
//   swipe_check --replay results/swipe_check_<date>_frames.csv [same tuning flags]
//
// Guided rounds (SPACE starts each one):
//   1. swipe LEFT 10 times      2. swipe RIGHT 10 times    (SPACE again when done)
//   3. everyday movement, 30 s  4. pointing around, 20 s   5. open palm still, then slow, 20 s
// Rounds 3-5 should give no swipes: anything caught there is a false swipe.
// Keys: SPACE start / finish a round, R redo the last round, S skip, Esc stop and save.
//
// It never presses keys. It saves results/swipe_check_<date>.md (the summary) and
// results/swipe_check_<date>_frames.csv (one row per frame: time, palm position and size, shape; no images)
// after every round. --replay runs the detector again on a saved file, so the thresholds can be tuned
// without recording again.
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
#include "gesture/swipe_detector.h"

namespace {

bool g_list = false;  // --list: print each swipe found (with --replay)

struct Round {
    const char* name;
    const char* hint;
    int expectDir;    // -1 left, +1 right, 0 none expected
    int expected;     // swipes asked for
    double seconds;   // 0: until SPACE
};
const Round kRounds[] = {
    {"swipe LEFT x10", "open palm, swipe to your left 10 times, bring the hand back between. SPACE when done", -1, 10, 0},
    {"swipe RIGHT x10", "open palm, swipe to your right 10 times, bring the hand back between. SPACE when done", 1, 10, 0},
    {"everyday movement", "move as you normally would: reach for the mouse, scratch your head, show shapes, talk with your hands, wave hello once. No swipes", 0, 0, 30},
    {"pointing around", "point and move the finger around the screen, like steering the cursor. No swipes", 0, 0, 20},
    {"open palm still, then slow", "hold an open palm still (like arming), then move it slowly left and right. No swipes", 0, 0, 20},
};
constexpr int kNumRounds = sizeof(kRounds) / sizeof(kRounds[0]);

struct Frame {
    int round;
    double t;  // seconds since the round started
    bool hand;
    char sym;  // ? O F P I C K
    float x, y, palm;
    int det;   // -1 left, +1 right, 0 none (as detected while recording)
};

char letter(Sym s) { return kLetter[(int)s]; }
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

// Runs the detector over the frames of each round again (with p) and writes the summary.
std::string summarise(const std::vector<Frame>& frames, const SwipeDetector::Params& p, const std::string& source) {
    std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&now));
    char params[256];
    std::snprintf(params, sizeof params,
                  "travel %.2f palm sizes, window %.2f s, open palm share %.2f, sideways/up-down %.1f, straight %.2f, "
                  "a move back is a return unless %.1f palm sizes past the start (within %.1f s)",
                  p.travel, p.windowSec, p.openShare, p.dominance, p.straight, p.pastStart, p.returnSec);
    std::string md = std::string("# Swipe check (redesign step 1)\n\n") + date + ", " + source + ".\nDetector: " + params +
                     ".\n\n| round | asked | left | right | result | frames without a hand | fps |\n|---|---|---|---|---|---|---|\n";
    int caught = 0, asked = 0, wrong = 0, falseN = 0;
    double stillSec = 0;
    for (int r = 0; r < kNumRounds; ++r) {
        SwipeDetector det(p);
        int left = 0, right = 0, n = 0, noHand = 0;
        double t0 = -1, t1 = 0;
        for (const Frame& f : frames) {
            if (f.round != r) continue;
            if (t0 < 0) t0 = f.t;
            t1 = f.t;
            ++n;
            noHand += f.hand ? 0 : 1;
            const int d = det.update(f.t, f.hand, fromLetter(f.sym), f.x, f.y, f.palm);
            if (d && g_list) std::printf("round %d  t=%6.2f  %s\n", r + 1, f.t, d < 0 ? "left" : "right");
            left += d < 0;
            right += d > 0;
        }
        if (n == 0) continue;
        const Round& rd = kRounds[r];
        const double dur = std::max(0.001, t1 - t0);
        std::string result;
        if (rd.expectDir != 0) {
            const int good = rd.expectDir < 0 ? left : right, bad = rd.expectDir < 0 ? right : left;
            caught += std::min(good, rd.expected);
            asked += rd.expected;
            wrong += bad;
            result = std::to_string(good) + " of " + std::to_string(rd.expected) + " caught" +
                     (bad ? ", " + std::to_string(bad) + " the wrong way" : "") +
                     (good > rd.expected ? " (more than asked: extra or a miscount)" : "");
        } else {
            falseN += left + right;
            stillSec += dur;
            result = std::to_string(left + right) + " false";
        }
        char fps[16];
        std::snprintf(fps, sizeof fps, "%.0f", n / dur);
        md += std::string("| ") + rd.name + " | " + (rd.expected ? std::to_string(rd.expected) : "0") + " | " +
              std::to_string(left) + " | " + std::to_string(right) + " | " + result + " | " + pct(noHand, n) + " | " + fps + " |\n";
    }
    char tail[256];
    std::snprintf(tail, sizeof tail, "\n**Caught: %s** (%d of %d), the wrong way: %d. **False swipes: %d** in %.0f s of "
                  "no-swipe movement (%.1f a minute).\n", pct(caught, asked).c_str(), caught, asked, wrong, falseN,
                  stillSec, stillSec > 0 ? falseN * 60.0 / stillSec : 0.0);
    md += tail;
    return md;
}

void save(const std::vector<Frame>& frames, const SwipeDetector::Params& p, const std::string& out) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ec);
    std::ofstream(out + ".md") << summarise(frames, p, "recorded live");
    std::ofstream csv(out + "_frames.csv");
    csv << "round,t,hand,shape,x,y,palm,detected\n";
    for (const Frame& f : frames)
        csv << f.round + 1 << ',' << f.t << ',' << (f.hand ? 1 : 0) << ',' << f.sym << ',' << f.x << ',' << f.y << ','
            << f.palm << ',' << f.det << '\n';
}

std::vector<Frame> load(const std::string& path) {
    std::vector<Frame> v;
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);  // header
    while (std::getline(in, line)) {
        std::stringstream ss(line);
        std::string c[8];
        for (auto& s : c) std::getline(ss, s, ',');
        if (c[7].empty()) continue;
        v.push_back({std::stoi(c[0]) - 1, std::stod(c[1]), c[2] == "1", c[3].empty() ? '?' : c[3][0], std::stof(c[4]),
                     std::stof(c[5]), std::stof(c[6]), std::stoi(c[7])});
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
    SwipeDetector::Params p;
    int camIndex = 0;
    std::string replay;
    // every run gets its own files (results/swipe_check_YYYY-MM-DD_HHMM), so a new run never replaces an old one
    std::string out;
    {
        std::time_t now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M", std::localtime(&now));
        out = std::string(RESULTS_DIR) + "/swipe_check_" + stamp;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto num = [&] { return std::stof(argv[++i]); };
        if (i + 1 >= argc && a != "--list" && a != "--any-start" && a != "--vanish") { std::cerr << "missing value after " << a << "\n"; return 1; }
        if (a == "--camera") camIndex = std::stoi(argv[++i]);
        else if (a == "--travel") p.travel = num();
        else if (a == "--window") p.windowSec = num();
        else if (a == "--open") p.openShare = num();
        else if (a == "--dominance") p.dominance = num();
        else if (a == "--straight") p.straight = num();
        else if (a == "--list") { g_list = true; continue; }
        else if (a == "--any-start") { p.startOpen = false; continue; }
        else if (a == "--vanish") { p.vanish = true; continue; }
        else if (a == "--past") p.pastStart = num();
        else if (a == "--return") p.returnSec = num();
        else if (a == "--replay") replay = argv[++i];
        else { std::cerr << "usage: swipe_check [--camera I] [--travel X] [--window S] [--open X] [--dominance X] "
                            "[--straight X] [--replay frames.csv]\n"; return 1; }
    }

    if (!replay.empty()) {
        const std::vector<Frame> frames = load(replay);
        if (frames.empty()) { std::cerr << "No frames in " << replay << "\n"; return 1; }
        std::cout << summarise(frames, p, "replayed from " + replay) << "\n";
        return 0;
    }

    HandTracker tracker(MODEL_DIR);  // the same tracker as the app
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }
    const std::string win = "Vision - swipe check (Esc to stop and save)";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);

    std::vector<Frame> frames;
    std::vector<size_t> roundStart(kNumRounds, 0);
    int r = 0, left = 0, right = 0;
    bool recording = false, quit = false;
    SwipeDetector det(p);
    cv::TickMeter clock;
    clock.start();
    double roundT0 = 0, flashUntil = 0;
    int flashDir = 0;
    std::deque<cv::Point2f> trail;
    cv::Mat frame;

    while (r < kNumRounds && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);  // like the app
        clock.stop();
        const double t = clock.getTimeSec();
        clock.start();

        std::vector<cv::Point2f> lm;
        const bool hasHand = tracker.track(frame, lm);
        Sym sym = Sym::None;
        cv::Point2f c(0, 0);
        float palm = 0.f;
        if (hasHand) {
            float pinchR = 0.f, reach = 0.f;
            sym = classify(fingersUp(lm), lm, pinchR, reach);
            c = palmCentre(lm);
            palm = (float)cv::norm(lm[0] - lm[9]);
            for (auto& q : lm) cv::circle(frame, q, 3, {0, 0, 255}, -1);
            trail.push_back(c);
        }
        while (trail.size() > 15) trail.pop_front();
        for (size_t i = 1; i < trail.size(); ++i) cv::line(frame, trail[i - 1], trail[i], {255, 200, 0}, 2, cv::LINE_AA);

        const Round& rd = kRounds[r];
        const std::string title = "Round " + std::to_string(r + 1) + "/" + std::to_string(kNumRounds) + ": " + rd.name;
        if (recording) {
            const int d = det.update(t, hasHand, sym, c.x, c.y, palm);
            if (d) { flashDir = d; flashUntil = t + 0.6; left += d < 0; right += d > 0; }
            frames.push_back({r, t - roundT0, hasHand, letter(sym), c.x, c.y, palm, d});
            std::string line = "left " + std::to_string(left) + "   right " + std::to_string(right);
            if (rd.seconds > 0) {
                const double leftSec = rd.seconds - (t - roundT0);
                line += "   " + std::to_string((int)std::ceil(std::max(0.0, leftSec))) + " s left";
                if (leftSec <= 0) {
                    recording = false;
                    save(frames, p, out);
                    ++r;
                }
            } else {
                line += "   (SPACE when done)";
            }
            banner(frame, title + "  - recording", line, {0, 255, 0});
        } else {
            banner(frame, title, std::string(rd.hint) + ". SPACE start, R redo, S skip", {0, 255, 255});
        }
        if (t < flashUntil)
            cv::putText(frame, flashDir < 0 ? "<< SWIPE LEFT" : "SWIPE RIGHT >>", {frame.cols / 2 - 150, frame.rows / 2},
                        cv::FONT_HERSHEY_SIMPLEX, 1.4, {0, 255, 0}, 3, cv::LINE_AA);
        cv::putText(frame, std::string("shape: ") + (hasHand ? kSymName[(int)sym] : "no hand"), {12, frame.rows - 14},
                    cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 1, cv::LINE_AA);
        cv::imshow(win, frame);

        const int key = cv::waitKey(1);
        if (cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1 || key == 27) quit = true;
        else if (key == ' ') {
            if (!recording) {
                recording = true;
                roundStart[r] = frames.size();
                roundT0 = t;
                left = right = 0;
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
        if (recording && quit) frames.resize(roundStart[r]);  // a half-recorded round is not kept
    }
    cv::destroyAllWindows();
    if (frames.empty()) { std::cout << "No rounds recorded, nothing saved.\n"; return 0; }
    save(frames, p, out);
    std::cout << summarise(frames, p, "recorded live") << "\nSaved " << out << ".md and " << out << "_frames.csv\n"
              << "(Press Enter to close.)\n";
    std::cin.get();
    return 0;
}
