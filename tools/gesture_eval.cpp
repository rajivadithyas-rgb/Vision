// gesture_eval: measures how well each hand shape is recognised, and which shapes get confused.
//
//   gesture_eval [--frames N] [--shapes FC] [--every-frame] [--camera I] [--out results/gesture_eval]
//
// --every-frame runs the palm detector on every frame, as the app did before hand tracking, to
// compare the two.
//
// It asks for each of the six shapes in three ways (straight on, tilted, farther away). For each
// round: make the shape, press SPACE, keep holding it while it records N frames (default 50).
// Keys: SPACE start the round, R redo the last round, S skip this round, Esc stop and save.
//
// It looks at every single frame, before the "4 of the last 5 frames" smoothing the real app uses,
// so the numbers are the raw recogniser. It never presses any keys.
//
// Writes results/gesture_eval_frames.csv (one row per frame) and results/gesture_eval.md (the confusion
// matrix and timings) in the project folder, after every finished round,
// and prints the matrix. Nothing personal is saved: no images, only which shape was seen.
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "gesture/gestures.h"
#include "gesture/hand_tracker.h"

namespace {

// columns of the matrix: the six shapes, then "unclear" (a hand, but no shape matched) and "no hand"
constexpr int kShapes = 6, kUnclear = 6, kNoHand = 7, kCols = 8;
const char* const kColName[kCols] = {"OPEN PALM", "FIST", "PEACE", "POINT", "PINCH", "OK SIGN", "unclear", "no hand"};
const char* const kShort[kCols] = {"O", "F", "P", "I", "C", "K", "unclear", "no hand"};

struct Condition {
    const char* name;
    const char* hint;
};
const Condition kConditions[] = {
    {"straight", "palm facing the camera, about 50 cm away"},
    {"tilted", "turn or tilt your hand about 30-45 degrees"},
    {"far", "about an arm's length away or more"},
};

struct Round {
    int shape;  // 0..5
    int cond;   // index into kConditions
};

struct Frame {
    int round, shape, cond, seen;
    double palmMs, landmarkMs;
    // hand measurements, all divided by palm size (wrist to middle-finger base); -1 without a hand:
    // thumb tip-index tip, index tip-wrist ("reach"), index tip-index base, thumb tip-index middle
    // joint, thumb tip-middle finger middle joint. These are what tell a fist from a pinch.
    float pinch = -1, reach = -1, indexExt = -1, thumbIdxPip = -1, thumbMidPip = -1;
    bool detector = true;  // the palm detector ran on this frame (false: the hand was tracked)
};

bool gEveryFrame = false;  // --every-frame

int column(bool hasHand, Sym s) {
    if (!hasHand) return kNoHand;
    if (s == Sym::None) return kUnclear;
    return (int)s - 1;  // Sym::O == 1
}

void banner(cv::Mat& img, const std::string& line1, const std::string& line2, const cv::Scalar& col) {
    cv::rectangle(img, {0, 0, img.cols, 70}, {20, 20, 20}, cv::FILLED);
    cv::putText(img, line1, {12, 30}, cv::FONT_HERSHEY_SIMPLEX, 0.8, col, 2, cv::LINE_AA);
    cv::putText(img, line2, {12, 58}, cv::FONT_HERSHEY_SIMPLEX, 0.55, {220, 220, 220}, 1, cv::LINE_AA);
}

std::string pct(int n, int total) {
    if (total == 0) return "-";
    char b[16];
    std::snprintf(b, sizeof b, "%.0f%%", 100.0 * n / total);
    return b;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

}  // namespace

// Writes <out>.md (confusion matrix, timings) and <out>_frames.csv. Called after every finished
// round, so nothing is lost if the program is closed in another way. Returns the summary text.
static std::string save(const std::vector<Frame>& frames, int framesPerRound, const std::string& out) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ec);
    // ---- confusion matrix: rows = shape made, columns = what the recogniser saw
    int m[kShapes][kCols] = {}, mc[3][kShapes][kCols] = {};
    std::vector<double> palmMs, lmMs, totalMs;
    int detFrames = 0;
    for (const Frame& f : frames) {
        ++m[f.shape][f.seen];
        ++mc[f.cond][f.shape][f.seen];
        if (f.detector) { palmMs.push_back(f.palmMs); ++detFrames; }
        if (f.landmarkMs > 0) lmMs.push_back(f.landmarkMs);
        totalMs.push_back(f.palmMs + f.landmarkMs);
    }

    std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&now));

    std::string md = std::string("# Gesture recognition: confusion matrix\n\nMeasured ") + date + " with `gesture_eval`, " +
                     std::to_string(framesPerRound) + " frames per round, raw per-frame result (before the app's "
                     "4-of-5 smoothing). Rows: the shape made. Columns: what was recognised.\n\n";
    auto table = [&](int mm[kShapes][kCols]) {
        std::string t = "| made \\ seen |";
        for (int c = 0; c < kCols; ++c) t += std::string(" ") + kShort[c] + " |";
        t += " correct |\n|---|";
        for (int c = 0; c <= kCols; ++c) t += "---|";
        t += "\n";
        for (int s = 0; s < kShapes; ++s) {
            int total = 0;
            for (int c = 0; c < kCols; ++c) total += mm[s][c];
            if (total == 0) continue;
            t += std::string("| ") + kColName[s] + " |";
            for (int c = 0; c < kCols; ++c) t += " " + (mm[s][c] ? pct(mm[s][c], total) : std::string("")) + " |";
            t += " **" + pct(mm[s][s], total) + "** (" + std::to_string(total) + " frames) |\n";
        }
        return t;
    };
    md += "## All conditions\n\n" + table(m);
    int correct = 0, total = 0;
    for (int s = 0; s < kShapes; ++s) {
        correct += m[s][s];
        for (int c = 0; c < kCols; ++c) total += m[s][c];
    }
    md += "\nOverall: **" + pct(correct, total) + "** of " + std::to_string(total) + " frames correct.\n";
    for (int c = 0; c < 3; ++c) {
        int any = 0;
        for (int s = 0; s < kShapes; ++s) for (int k = 0; k < kCols; ++k) any += mc[c][s][k];
        if (any) md += std::string("\n## ") + kConditions[c].name + " (" + kConditions[c].hint + ")\n\n" + table(mc[c]);
    }
    char timing[512];
    std::snprintf(timing, sizeof timing,
                  "\n## Time per frame (median)\n\n- mode: %s\n- palm detector: %.1f ms when it runs; it ran on %s "
                  "of frames\n- hand landmarks: %.1f ms (frames where it ran)\n- both models together: %.1f ms per frame\n",
                  gEveryFrame ? "palm detector on every frame (`--every-frame`)"
                              : "hand tracking (palm detector only when the hand is lost)",
                  median(palmMs), pct(detFrames, (int)frames.size()).c_str(), median(lmMs), median(totalMs));
    md += timing;

    std::ofstream mdFile(out + ".md");
    if (!mdFile) std::cerr << "Could not write " << out << ".md (run from the project folder, or pass --out)\n";
    mdFile << md;
    std::ofstream csv(out + "_frames.csv");
    csv << "round,shape,condition,seen,palm_ms,landmark_ms,pinch,reach,index_ext,thumb_index_pip,thumb_middle_pip,detector_ran\n";
    for (const Frame& f : frames)
        csv << f.round + 1 << ',' << kShort[f.shape] << ',' << kConditions[f.cond].name << ',' << kShort[f.seen] << ','
            << f.palmMs << ',' << f.landmarkMs << ',' << f.pinch << ',' << f.reach << ',' << f.indexExt << ','
            << f.thumbIdxPip << ',' << f.thumbMidPip << ',' << (f.detector ? 1 : 0) << '\n';

    return md;
}

int main(int argc, char** argv) {
    int framesPerRound = 50, camIndex = 0;
    std::string only;       // letters of the shapes to measure (O F P I C K); empty = all
    bool selftest = false;  // made-up frames, no camera: checks that saving and the tables work
    // always the project's results folder, wherever the program is started from
    std::string out = std::string(RESULTS_DIR) + "/gesture_eval";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--frames" && i + 1 < argc) framesPerRound = std::max(10, std::stoi(argv[++i]));
        else if (a == "--camera" && i + 1 < argc) camIndex = std::stoi(argv[++i]);
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--selftest") selftest = true;
        else if (a == "--shapes" && i + 1 < argc) only = argv[++i];  // e.g. FC: only fist and pinch rounds
        else if (a == "--every-frame") gEveryFrame = true;
        else { std::cerr << "usage: gesture_eval [--frames N] [--shapes FC] [--every-frame] [--camera I] [--out results/gesture_eval]\n"; return 1; }
    }

    if (selftest) {
        std::vector<Frame> fake;
        for (int c = 0; c < 3; ++c)
            for (int s = 0; s < kShapes; ++s)
                for (int i = 0; i < framesPerRound; ++i) {
                    int seen = s;
                    if (s == 4 && i % 5 == 0) seen = 5;         // pinch sometimes seen as OK sign
                    if (c == 2 && i % 10 == 0) seen = kNoHand;  // far away: hand sometimes lost
                    if (s == 3 && c == 1 && i % 4 == 0) seen = kUnclear;
                    fake.push_back({c * kShapes + s, s, c, seen, 20.0 + i % 3, 10.0});
                }
        std::cout << save(fake, framesPerRound, out) << "\nSaved " << out << ".md and " << out << "_frames.csv\n";
        return 0;
    }

    HandTracker tracker(MODEL_DIR, gEveryFrame);  // the same tracker as the app
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }

    std::vector<Round> rounds;
    for (int c = 0; c < 3; ++c)
        for (int s = 0; s < kShapes; ++s)
            if (only.empty() || only.find(kShort[s][0]) != std::string::npos) rounds.push_back({s, c});
    if (rounds.empty()) { std::cerr << "--shapes: use letters from O F P I C K\n"; return 1; }

    const std::string win = "Vision - gesture measurement (Esc to stop and save)";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);

    std::vector<Frame> frames;
    std::vector<size_t> roundStart(rounds.size(), 0);  // index into frames where each round began
    std::vector<bool> done(rounds.size(), false);
    size_t r = 0;
    bool recording = false, quit = false;
    int recorded = 0;
    cv::Mat frame;

    while (r < rounds.size() && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);  // like the real app

        // the same tracker and classifier as the app; it times its two models separately
        std::vector<cv::Point2f> lm;
        const bool hasHand = tracker.track(frame, lm);
        std::array<float, 5> meas = {-1, -1, -1, -1, -1};
        Sym raw = Sym::None;
        if (hasHand) {
            float pinchR = 0.f, reach = 0.f;
            raw = classify(fingersUp(lm), lm, pinchR, reach);
            const float palmSize = (float)cv::norm(lm[0] - lm[9]);
            if (palmSize >= 1.f) {
                auto d = [&](int a, int b) { return (float)cv::norm(lm[a] - lm[b]) / palmSize; };
                meas = {d(4, 8), d(8, 0), d(8, 5), d(4, 6), d(4, 10)};
            }
            for (auto& p : lm) cv::circle(frame, p, 3, {0, 0, 255}, -1);
        }
        const int seen = column(hasHand, raw);

        const Round& rd = rounds[r];
        const std::string what = std::string("Round ") + std::to_string(r + 1) + "/" + std::to_string(rounds.size()) +
                                 ":  " + kColName[rd.shape] + "  (" + kConditions[rd.cond].name + ")";
        if (recording) {
            frames.push_back({(int)r, rd.shape, rd.cond, seen, tracker.detectorMs(), tracker.landmarkMs(),
                              meas[0], meas[1], meas[2], meas[3], meas[4], tracker.detectorRan()});
            ++recorded;
            banner(frame, what + "  recording " + std::to_string(recorded) + "/" + std::to_string(framesPerRound),
                   std::string("keep holding it.  seeing: ") + kColName[seen],
                   seen == rd.shape ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 140, 255));
            if (recorded >= framesPerRound) {
                recording = false;
                done[r] = true;
                save(frames, framesPerRound, out);  // after every round: closing the window never loses work
                ++r;
            }
        } else {
            banner(frame, what, std::string(kConditions[rd.cond].hint) + ".  SPACE start, R redo last, S skip.  seeing: " +
                                    kColName[seen], {0, 255, 255});
        }
        cv::imshow(win, frame);

        const int key = cv::waitKey(1);
        // the window's X button: stop and save, like Esc
        if (cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1) quit = true;
        if (key == 27) quit = true;
        else if (!recording && key == ' ') { recording = true; recorded = 0; roundStart[r] = frames.size(); }
        else if (!recording && (key == 's' || key == 'S')) ++r;
        else if (!recording && (key == 'r' || key == 'R') && r > 0) {
            --r;  // throw away the last round's frames and record it again
            if (done[r]) frames.resize(roundStart[r]);
            done[r] = false;
        }
        if (recording && quit) frames.resize(roundStart[r]);  // a half-recorded round is not kept
    }
    cv::destroyAllWindows();

    if (frames.empty()) { std::cout << "No rounds recorded, nothing saved.\n"; return 0; }

    const std::string md = save(frames, framesPerRound, out);
    std::cout << md << "\nSaved " << out << ".md and " << out << "_frames.csv\n";
    std::cout << "(Press Enter to close.)\n";
    std::cin.get();  // keep the console open when started by double-click
    return 0;
}
