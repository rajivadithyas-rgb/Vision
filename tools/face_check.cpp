// face_check: can the webcam follow where your nose points, in your room? Step 1 of gaze mode.
//
//   face_check [--label normal] [--camera I] [--probe] [--mesh-probe]
//
// Six short steps, each started with SPACE:
//   1. look at the middle of the screen and keep still   (how much the reading shakes)
//   2-5. look at each corner of the screen, by turning your head (how far the reading moves)
//   6. slowly look around the whole screen               (is the face still found while moving)
// Keys: SPACE start the step, R redo the last step, Esc stop and save.
//
// It writes results/face_check_<label>.md (summary) and results/face_check_<label>_frames.csv
// (one row per frame). Nothing personal is saved: no images, only numbers (where the nose points,
// face size and brightness, time per frame). Run it once in normal light and once with the bright
// window behind you (--label backlit) to compare.
//
// --probe: no window and nothing saved; reads 60 frames and prints how often a face was found and
// how long the model took. Checks that the model loads and works.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "gaze/face_detector.h"
#include "gaze/face_mesh.h"

namespace {

struct Step {
    const char* name;
    const char* hint;
    int frames;
};
const Step kSteps[] = {
    {"still", "Look at the MIDDLE of the screen and keep your head still", 100},
    {"top-left", "Turn your head so your NOSE points at the TOP-LEFT corner of the screen", 40},
    {"top-right", "Turn your head so your NOSE points at the TOP-RIGHT corner", 40},
    {"bottom-right", "Turn your head so your NOSE points at the BOTTOM-RIGHT corner", 40},
    {"bottom-left", "Turn your head so your NOSE points at the BOTTOM-LEFT corner", 40},
    {"move", "SLOWLY look around the whole screen with your head", 150},
};
constexpr int kNumSteps = 6;
constexpr int kSettle = 10;  // corner steps: the first frames are still the head turning, not used

struct Frame {
    int step;
    bool found;
    double ms;
    float score, nx, ny, faceW, faceBright, frameBright;
    bool meshOk = false;
    float yaw = 0, pitch = 0;  // degrees, from the 468-point model
    double meshMs = 0;
};

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
double mean(const std::vector<double>& v) {
    double s = 0;
    for (double x : v) s += x;
    return v.empty() ? 0.0 : s / v.size();
}
double stdev(const std::vector<double>& v) {
    if (v.size() < 2) return 0.0;
    const double m = mean(v);
    double s = 0;
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / (v.size() - 1));
}

float brightness(const cv::Mat& bgr, cv::Rect r) {
    r &= cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (r.area() <= 0) return -1.f;
    cv::Mat g;
    cv::cvtColor(bgr(r), g, cv::COLOR_BGR2GRAY);
    return (float)cv::mean(g)[0];
}

void banner(cv::Mat& img, const std::string& a, const std::string& b, const cv::Scalar& col) {
    cv::rectangle(img, {0, 0, img.cols, 70}, {20, 20, 20}, cv::FILLED);
    cv::putText(img, a, {12, 30}, cv::FONT_HERSHEY_SIMPLEX, 0.6, col, 2, cv::LINE_AA);
    cv::putText(img, b, {12, 58}, cv::FONT_HERSHEY_SIMPLEX, 0.5, {220, 220, 220}, 1, cv::LINE_AA);
}

std::string fmt(const char* f, double a, double b = 0, double c = 0, double d = 0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}

// How far a reading moves between the screen corners compared with how much it shakes when still.
// x and y are per step (0 still, 1-4 corners, 5 move); returns a section of the summary.
std::string reading(const char* title, const char* what, const std::vector<double> (&x)[kNumSteps],
                    const std::vector<double> (&y)[kNumSteps], const char* numFmt) {
    std::string md = std::string("\n## ") + title + "\n\n" + what + "\n\n";
    if (x[0].size() < 10) return md + "Not enough frames in the still step.\n";
    const double jx = stdev(x[0]), jy = stdev(y[0]);
    md += fmt((std::string("- keeping still: shakes by ") + numFmt + " (x) and " + numFmt + " (y), standard deviation\n").c_str(), jx, jy);
    for (int s = 1; s <= 4; ++s) {
        if (x[s].size() < 5) return md + "Not enough frames in the corner steps.\n";
        md += std::string("- ") + kSteps[s].name + fmt((": x " + std::string(numFmt) + ", y " + numFmt + "\n").c_str(), mean(x[s]), mean(y[s]));
    }
    const double rx = 0.5 * ((mean(x[2]) + mean(x[3])) - (mean(x[1]) + mean(x[4])));
    const double ry = 0.5 * ((mean(y[3]) + mean(y[4])) - (mean(y[1]) + mean(y[2])));
    md += fmt((std::string("- left to right of the screen it moves ") + numFmt + "; top to bottom " + numFmt + "\n").c_str(), rx, ry);
    SetProcessDPIAware();
    const int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
    HDC dc = GetDC(nullptr);
    const int mmW = GetDeviceCaps(dc, HORZSIZE), mmH = GetDeviceCaps(dc, VERTSIZE);
    ReleaseDC(nullptr, dc);
    if (std::abs(rx) < 1e-6 || std::abs(ry) < 1e-6) return md;
    const double px = jx / std::abs(rx) * W, py = jy / std::abs(ry) * H;
    md += fmt("\n**Raw pointer shake if the corners are mapped to the screen corners: %.0f px across, %.0f px up-down**", px, py);
    if (mmW > 0 && mmH > 0)
        md += fmt(" (about %.1f cm and %.1f cm on this %.0f cm wide screen)", px * mmW / W / 10.0, py * mmH / H / 10.0, mmW / 10.0);
    md += ", one standard deviation, before smoothing. Smoothing (step 2) should cut this several times.\n";
    return md;
}

std::string summary(const std::vector<Frame>& frames, const std::string& label) {
    std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&now));
    std::string md = std::string("# Head pointing check: ") + label + "\n\nMeasured " + date +
                     " with `face_check`, raw readings before any smoothing. Face found by YuNet; head angles from "
                     "MediaPipe's 468-point face model on the face YuNet found.\n\n"
                     "| step | frames | face found | YuNet time | 468-point model time | face brightness | image brightness |\n"
                     "|---|---|---|---|---|---|---|\n";
    std::vector<double> sx[kNumSteps], sy[kNumSteps], ax[kNumSteps], ay[kNumSteps];
    int found[kNumSteps] = {}, total[kNumSteps] = {};
    std::vector<double> ms[kNumSteps], mms[kNumSteps], fb[kNumSteps], ib[kNumSteps];
    int idxInStep[kNumSteps] = {};
    for (const Frame& f : frames) {
        const int s = f.step;
        ++total[s];
        ms[s].push_back(f.ms);
        ib[s].push_back(f.frameBright);
        const int i = idxInStep[s]++;
        if (!f.found) continue;
        ++found[s];
        fb[s].push_back(f.faceBright);
        if (f.meshOk) mms[s].push_back(f.meshMs);
        if (s >= 1 && s <= 4 && i < kSettle) continue;
        sx[s].push_back(f.nx);
        sy[s].push_back(f.ny);
        if (f.meshOk) { ax[s].push_back(f.yaw); ay[s].push_back(f.pitch); }
    }
    for (int s = 0; s < kNumSteps; ++s) {
        if (!total[s]) continue;
        md += std::string("| ") + kSteps[s].name + " | " + std::to_string(total[s]) + " | " +
              fmt("%.0f%%", 100.0 * found[s] / total[s]) + " | " + fmt("%.1f ms", median(ms[s])) + " | " +
              (mms[s].empty() ? std::string("-") : fmt("%.1f ms", median(mms[s]))) + " | " +
              (fb[s].empty() ? std::string("-") : fmt("%.0f", median(fb[s]))) + " | " + fmt("%.0f", median(ib[s])) + " |\n";
    }
    int allFound = 0, all = 0;
    for (int s = 0; s < kNumSteps; ++s) { allFound += found[s]; all += total[s]; }
    if (all) md += "\nFace found in " + fmt("%.1f%%", 100.0 * allFound / all) + " of " + std::to_string(all) + " frames.\n";
    md += "\nBrightness is 0 (black) to 255 (white). A face much darker than the image means light from behind.\n";

    md += reading("Head angles (468-point model)", "x: turn left/right, y: nod up/down, in degrees.", ax, ay, "%.2f");
    md += reading("Nose offset (YuNet, first try)",
                  "The nose tip's offset from the middle of the face, divided by the distance between the eyes.", sx, sy, "%.4f");
    return md;
}

void save(const std::vector<Frame>& frames, const std::string& out, const std::string& label) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ec);
    std::ofstream md(out + ".md");
    if (!md) std::cerr << "Could not write " << out << ".md\n";
    md << summary(frames, label);
    std::ofstream csv(out + "_frames.csv");
    csv << "step,found,ms,score,nose_x,nose_y,face_width,face_brightness,image_brightness,mesh_ok,mesh_ms,yaw,pitch\n";
    for (const Frame& f : frames)
        csv << kSteps[f.step].name << ',' << (f.found ? 1 : 0) << ',' << f.ms << ',' << f.score << ',' << f.nx << ','
            << f.ny << ',' << f.faceW << ',' << f.faceBright << ',' << f.frameBright << ',' << (f.meshOk ? 1 : 0) << ','
            << f.meshMs << ',' << f.yaw << ',' << f.pitch << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    std::string label = "normal";
    int camIndex = 0;
    bool probe = false, meshProbe = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--label" && i + 1 < argc) label = argv[++i];
        else if (a == "--camera" && i + 1 < argc) camIndex = std::stoi(argv[++i]);
        else if (a == "--probe") probe = true;
        else if (a == "--mesh-probe") meshProbe = true;
        else { std::cerr << "usage: face_check [--label normal] [--camera I] [--probe] [--mesh-probe]\n"; return 1; }
    }
    const std::string model = std::string(MODEL_DIR) + "/face_detection_yunet_2023mar.onnx";
    if (!std::filesystem::exists(model)) {
        std::cerr << "Missing " << model << "\nRun: powershell -ExecutionPolicy Bypass -File scripts\\setup.ps1\n";
        return 1;
    }
    const std::string meshModel = std::string(MODEL_DIR) + "/face_landmark.tflite";
    if (!std::filesystem::exists(meshModel)) {
        std::cerr << "Missing " << meshModel << "\nRun: powershell -ExecutionPolicy Bypass -File scripts\\setup.ps1\n";
        return 1;
    }
    FaceDetector det(model);
    FaceMesh mesh(meshModel);
    cv::VideoCapture cap(camIndex);
    if (!cap.isOpened()) { std::cerr << "Could not open camera " << camIndex << "\n"; return 1; }
    cv::Mat frame;

    auto measure = [&](const cv::Mat& img, int step, Face& face, HeadPose& hp) {
        cv::TickMeter t;
        t.start();
        const bool ok = det.detect(img, face);
        t.stop();
        Frame f{step, ok, t.getTimeMilli(), 0, 0, 0, 0, -1, brightness(img, {0, 0, img.cols, img.rows})};
        if (ok) {
            const cv::Point2f n = noseOffset(face);
            f.score = face.score; f.nx = n.x; f.ny = n.y; f.faceW = face.box.width;
            f.faceBright = brightness(img, cv::Rect(face.box));
            cv::TickMeter t2;
            t2.start();
            f.meshOk = mesh.run(img, face, hp) && hp.presence > 0.5f;
            t2.stop();
            f.meshMs = t2.getTimeMilli();
            if (f.meshOk) { f.yaw = hp.yaw; f.pitch = hp.pitch; }
        }
        return f;
    };

    if (meshProbe) {
        int n = 0, ok = 0;
        std::vector<double> ms, eyeErr, pres, yaw, pitch;
        for (int i = 0; i < 60 && cap.read(frame); ++i) {
            cv::flip(frame, frame, 1);
            Face face;
            if (!det.detect(frame, face)) continue;
            ++n;
            HeadPose hp;
            cv::TickMeter t;
            t.start();
            const bool good = mesh.run(frame, face, hp);
            t.stop();
            if (!good) continue;
            ++ok;
            ms.push_back(t.getTimeMilli());
            pres.push_back(hp.presence);
            yaw.push_back(hp.yaw);
            pitch.push_back(hp.pitch);
            // do the mesh's eye centres land on YuNet's eyes? (fraction of the eye distance)
            auto mid = [&](int a, int b) { return cv::Point2f((hp.pts[a].x + hp.pts[b].x) / 2, (hp.pts[a].y + hp.pts[b].y) / 2); };
            const float d = (float)cv::norm(face.pt[0] - face.pt[1]);
            const cv::Point2f m1 = mid(33, 133), m2 = mid(263, 362);
            const double e = std::min(cv::norm(m1 - face.pt[0]) + cv::norm(m2 - face.pt[1]),
                                      cv::norm(m1 - face.pt[1]) + cv::norm(m2 - face.pt[0])) / 2 / d;
            eyeErr.push_back(e);
        }
        std::printf("mesh probe: faces %d, mesh ran on %d, %.1f ms (median), face score %.2f, "
                    "eye mismatch %.2f of eye distance\n",
                    n, ok, median(ms), median(pres), median(eyeErr));
        if (!yaw.empty()) {
            std::sort(yaw.begin(), yaw.end());
            std::sort(pitch.begin(), pitch.end());
            std::printf("turn %.1f..%.1f deg, nod %.1f..%.1f deg\n", yaw.front(), yaw.back(), pitch.front(), pitch.back());
        }
        return 0;
    }
    if (probe) {
        int n = 0, ok = 0;
        std::vector<double> ms;
        for (int i = 0; i < 60 && cap.read(frame); ++i) {
            cv::flip(frame, frame, 1);
            Face face;
            HeadPose hp;
            const Frame f = measure(frame, 0, face, hp);
            ++n; ok += f.found; ms.push_back(f.ms);
        }
        std::printf("probe: face found in %d of %d frames, model %.1f ms (median), image %dx%d\n", ok, n, median(ms),
                    frame.cols, frame.rows);
        return 0;
    }

    const std::string out = std::string(RESULTS_DIR) + "/face_check_" + label;
    const std::string win = "Vision - head pointing check (Esc to stop and save)";
    cv::namedWindow(win, cv::WINDOW_AUTOSIZE);
    std::vector<Frame> frames;
    std::vector<size_t> stepStart(kNumSteps, 0);
    int s = 0, recorded = 0;
    bool recording = false, quit = false;

    while (s < kNumSteps && !quit) {
        if (!cap.read(frame)) { std::cerr << "camera stopped\n"; break; }
        cv::flip(frame, frame, 1);
        Face face;
        HeadPose hp;
        const Frame f = measure(frame, s, face, hp);

        if (f.found) {
            cv::rectangle(frame, cv::Rect(face.box), {0, 200, 0}, 1, cv::LINE_AA);
            for (int k = 0; k < 5; ++k) cv::circle(frame, face.pt[k], 3, k == 2 ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 255, 255), -1);
            // a tiny "screen" showing where the raw reading points (rough fixed gain, not calibrated)
            const cv::Rect scr(frame.cols - 170, frame.rows - 120, 160, 100);
            cv::rectangle(frame, scr, {200, 200, 200}, 1);
            if (f.meshOk) for (int k = 0; k < 468; k += 4) cv::circle(frame, {(int)hp.pts[k].x, (int)hp.pts[k].y}, 1, {255, 200, 0}, -1);
            const cv::Point dot(scr.x + scr.width / 2 + (int)(f.yaw * 4), scr.y + scr.height / 2 + (int)(f.pitch * 5));
            cv::circle(frame, cv::Point(std::clamp(dot.x, scr.x, scr.br().x), std::clamp(dot.y, scr.y, scr.br().y)), 5,
                       {0, 0, 255}, -1);
        }
        cv::putText(frame,
                    f.found ? fmt("turn %.1f  nod %.1f deg   %.1f ms   face light %.0f", f.yaw, f.pitch, f.ms + f.meshMs, f.faceBright) +
                                  fmt(" / image %.0f", f.frameBright)
                            : fmt("no face   %.1f ms", f.ms),
                    {10, frame.rows - 14}, cv::FONT_HERSHEY_SIMPLEX, 0.45, {255, 255, 0}, 1, cv::LINE_AA);

        const std::string what = "Step " + std::to_string(s + 1) + "/" + std::to_string(kNumSteps) + ": " + kSteps[s].hint;
        if (recording) {
            frames.push_back(f);
            ++recorded;
            banner(frame, what, "recording " + std::to_string(recorded) + "/" + std::to_string(kSteps[s].frames) +
                                    (f.found ? "   face: yes" : "   face: NOT FOUND"),
                   f.found ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 140, 255));
            if (recorded >= kSteps[s].frames) {
                recording = false;
                save(frames, out, label);
                ++s;
            }
        } else {
            banner(frame, what, "SPACE start   R redo last step   Esc stop and save", {0, 255, 255});
        }
        cv::imshow(win, frame);
        const int key = cv::waitKey(1);
        if (cv::getWindowProperty(win, cv::WND_PROP_VISIBLE) < 1 || key == 27) quit = true;
        else if (!recording && key == ' ') { recording = true; recorded = 0; stepStart[s] = frames.size(); }
        else if (!recording && (key == 'r' || key == 'R') && s > 0) { --s; frames.resize(stepStart[s]); }
        if (recording && quit) frames.resize(stepStart[s]);
    }
    cv::destroyAllWindows();
    cap.release();  // let go of the camera now, not when Enter is pressed: another tool may need it
    if (frames.empty()) { std::cout << "Nothing recorded, nothing saved.\n"; return 0; }
    save(frames, out, label);
    std::cout << summary(frames, label) << "\nSaved " << out << ".md and " << out << "_frames.csv\n(Press Enter to close.)\n";
    std::cin.get();
    return 0;
}
