#pragma once
// Hand detection and 21 landmarks: the MediaPipe palm detector and hand landmark ONNX models,
// run through OpenCV DNN on the CPU. Header-only: the code is moved from main.cpp unchanged.
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

inline constexpr double kPi = 3.14159265358979323846;

// NHWC float blob (these TFLite-derived models expect NHWC)
inline cv::Mat toNHWC(const cv::Mat& img32) {
    cv::Mat c = img32.isContinuous() ? img32 : img32.clone();
    int sz[4] = {1, c.rows, c.cols, 3};
    cv::Mat blob(4, sz, CV_32F);
    std::memcpy(blob.ptr<float>(), c.ptr<float>(), c.total() * 3 * sizeof(float));
    return blob;
}

// ---------------------------------------------------------------- palm detector
struct Palm {
    float x1, y1, x2, y2;
    cv::Point2f lm[7];
    float score;
};

inline std::vector<cv::Point2f> makeAnchors() {
    std::vector<cv::Point2f> a;
    a.reserve(2016);
    for (int y = 0; y < 24; ++y)           // stride 8: 24x24 cells, 2 anchors each
        for (int x = 0; x < 24; ++x)
            for (int k = 0; k < 2; ++k)
                a.emplace_back((x + 0.5f) / 24.f, (y + 0.5f) / 24.f);
    for (int y = 0; y < 12; ++y)           // stride 16: 12x12 cells, 6 anchors each
        for (int x = 0; x < 12; ++x)
            for (int k = 0; k < 6; ++k)
                a.emplace_back((x + 0.5f) / 12.f, (y + 0.5f) / 12.f);
    return a;
}

class PalmDetector {
public:
    explicit PalmDetector(const std::string& path, float thr = 0.6f)
        : thr_(thr), anchors_(makeAnchors()) {
        net_ = cv::dnn::readNet(path);
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }

    std::vector<Palm> detect(const cv::Mat& bgr, int maxHands = 2) {
        std::vector<Palm> result;
        const int S = 192;
        const int h = bgr.rows, w = bgr.cols;
        const float ratio = std::min(S / (float)h, S / (float)w);
        const int nh = (int)(h * ratio), nw = (int)(w * ratio);

        cv::Mat resized, padded;
        cv::resize(bgr, resized, cv::Size(nw, nh));
        const int padH = S - nh, padW = S - nw;
        const int left = padW / 2, top = padH / 2;
        cv::copyMakeBorder(resized, padded, top, padH - top, left, padW - left,
                           cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
        cv::cvtColor(padded, padded, cv::COLOR_BGR2RGB);
        padded.convertTo(padded, CV_32FC3, 1.0 / 255.0);

        net_.setInput(toNHWC(padded));
        std::vector<cv::Mat> outs;
        net_.forward(outs, net_.getUnconnectedOutLayersNames());

        const cv::Mat *boxes = nullptr, *scores = nullptr;
        for (const auto& o : outs) {
            if (o.dims == 3 && o.size[2] == 18) boxes = &o;
            else if (o.dims == 3 && o.size[2] == 1) scores = &o;
        }
        if (!boxes || !scores) return result;
        const int N = boxes->size[1];
        if (N != (int)anchors_.size()) return result;

        const float* B = boxes->ptr<float>();
        const float* Sc = scores->ptr<float>();
        const float scale = (float)std::max(w, h);
        const float padX = (float)(int)(left / ratio), padY = (float)(int)(top / ratio);

        std::vector<Palm> cand;
        std::vector<cv::Rect2d> rects;
        std::vector<float> confs;
        for (int i = 0; i < N; ++i) {
            const float s = 1.f / (1.f + std::exp(-Sc[i]));
            if (s < thr_) continue;
            const float* b = B + i * 18;
            const cv::Point2f a = anchors_[i];
            const float cx = b[0] / S, cy = b[1] / S, bw = b[2] / S, bh = b[3] / S;
            Palm p;
            p.x1 = (cx - bw / 2 + a.x) * scale - padX;
            p.y1 = (cy - bh / 2 + a.y) * scale - padY;
            p.x2 = (cx + bw / 2 + a.x) * scale - padX;
            p.y2 = (cy + bh / 2 + a.y) * scale - padY;
            for (int j = 0; j < 7; ++j) {
                p.lm[j].x = (b[4 + 2 * j] / S + a.x) * scale - padX;
                p.lm[j].y = (b[5 + 2 * j] / S + a.y) * scale - padY;
            }
            p.score = s;
            cand.push_back(p);
            rects.emplace_back(p.x1, p.y1, p.x2 - p.x1, p.y2 - p.y1);
            confs.push_back(s);
        }
        if (cand.empty()) return result;

        std::vector<int> keep;
        cv::dnn::NMSBoxes(rects, confs, thr_, 0.3f, keep, 1.f, maxHands);
        for (int k : keep) result.push_back(cand[k]);
        return result;
    }

private:
    float thr_;
    std::vector<cv::Point2f> anchors_;
    cv::dnn::Net net_;
};

// ---------------------------------------------------------------- hand landmarks
class HandPose {
public:
    explicit HandPose(const std::string& path, float conf = 0.8f) : conf_(conf) {
        net_ = cv::dnn::readNet(path);
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }

    // Fills 21 landmarks in original-image pixel coordinates.
    bool infer(const cv::Mat& bgr, const Palm& palm, std::vector<cv::Point2f>& out) {
        // stage 1: big crop around the palm, so we can rotate the hand upright
        cv::Point tl1, br1, bias1;
        cv::Mat img = cropAndPad(bgr, {palm.x1, palm.y1}, {palm.x2, palm.y2}, true, tl1, br1, bias1);
        if (img.empty()) return false;
        cv::cvtColor(img, img, cv::COLOR_BGR2RGB);
        const cv::Point2f padBias((float)bias1.x, (float)bias1.y);

        const cv::Point2f b0 = cv::Point2f(tl1) - padBias, b1 = cv::Point2f(br1) - padBias;
        const cv::Point2f center = (b0 + b1) * 0.5f;

        const cv::Point2f p0 = palm.lm[0] - padBias, p2 = palm.lm[2] - padBias;
        double rad = kPi / 2 - std::atan2(-(double)(p2.y - p0.y), (double)(p2.x - p0.x));
        rad -= 2 * kPi * std::floor((rad + kPi) / (2 * kPi));
        const double angle = rad * 180.0 / kPi;

        cv::Mat M = cv::getRotationMatrix2D(center, angle, 1.0);
        cv::Mat rotated;
        cv::warpAffine(img, rotated, M, img.size());

        // bounding box of the rotated palm landmarks
        cv::Point2f mn(1e9f, 1e9f), mx(-1e9f, -1e9f);
        for (int j = 0; j < 7; ++j) {
            const cv::Point2f q = palm.lm[j] - padBias;
            const float x = (float)(M.at<double>(0, 0) * q.x + M.at<double>(0, 1) * q.y + M.at<double>(0, 2));
            const float y = (float)(M.at<double>(1, 0) * q.x + M.at<double>(1, 1) * q.y + M.at<double>(1, 2));
            mn.x = std::min(mn.x, x); mn.y = std::min(mn.y, y);
            mx.x = std::max(mx.x, x); mx.y = std::max(mx.y, y);
        }

        // stage 2: tight crop on the upright hand
        cv::Point tl2, br2, bias2;
        cv::Mat crop = cropAndPad(rotated, mn, mx, false, tl2, br2, bias2);
        if (crop.empty()) return false;
        cv::Mat small;
        cv::resize(crop, small, cv::Size(224, 224), 0, 0, cv::INTER_AREA);
        small.convertTo(small, CV_32FC3, 1.0 / 255.0);

        net_.setInput(toNHWC(small));
        std::vector<cv::Mat> outs;
        net_.forward(outs, net_.getUnconnectedOutLayersNames());
        if (outs.size() < 2 || outs[0].total() < 63) return false;
        const float conf = outs[1].ptr<float>()[0];
        if (conf < conf_) return false;

        const float* L = outs[0].ptr<float>();
        const cv::Point2f whBox((float)(br2.x - tl2.x), (float)(br2.y - tl2.y));
        const float sf = std::max(whBox.x / 224.f, whBox.y / 224.f);
        const double ca = std::cos(angle * kPi / 180.0), sa = std::sin(angle * kPi / 180.0);

        // inverse of the stage-1 rotation, applied to the crop center
        const double cx = 0.5 * (tl2.x + br2.x), cy = 0.5 * (tl2.y + br2.y);
        const double m00 = M.at<double>(0, 0), m01 = M.at<double>(0, 1), m02 = M.at<double>(0, 2);
        const double m10 = M.at<double>(1, 0), m11 = M.at<double>(1, 1), m12 = M.at<double>(1, 2);
        const double it0 = -(m00 * m02 + m10 * m12), it1 = -(m01 * m02 + m11 * m12);
        const double ocx = m00 * cx + m10 * cy + it0;
        const double ocy = m01 * cx + m11 * cy + it1;

        out.resize(21);
        for (int i = 0; i < 21; ++i) {
            const double lx = (L[i * 3 + 0] - 112.0) * sf;
            const double ly = (L[i * 3 + 1] - 112.0) * sf;
            const double rx = lx * ca - ly * sa;
            const double ry = lx * sa + ly * ca;
            out[i] = cv::Point2f((float)(rx + ocx + padBias.x), (float)(ry + ocy + padBias.y));
        }
        return true;
    }

private:
    static cv::Mat cropAndPad(const cv::Mat& img, cv::Point2f p0, cv::Point2f p1, bool forRotation,
                              cv::Point& tl, cv::Point& br, cv::Point& bias) {
        const cv::Point2f shift = forRotation ? cv::Point2f(0.f, 0.f) : cv::Point2f(0.f, -0.4f);
        const float enlarge = forRotation ? 4.f : 3.f;
        cv::Point2f wh = p1 - p0;
        const cv::Point2f sv(shift.x * wh.x, shift.y * wh.y);
        p0 += sv; p1 += sv;
        const cv::Point2f c = (p0 + p1) * 0.5f;
        wh = p1 - p0;
        const cv::Point2f half = wh * (enlarge * 0.5f);
        int x1 = (int)(c.x - half.x), y1 = (int)(c.y - half.y);
        int x2 = (int)(c.x + half.x), y2 = (int)(c.y + half.y);
        x1 = std::clamp(x1, 0, img.cols); x2 = std::clamp(x2, 0, img.cols);
        y1 = std::clamp(y1, 0, img.rows); y2 = std::clamp(y2, 0, img.rows);
        if (x2 <= x1 || y2 <= y1) return cv::Mat();

        cv::Mat crop = img(cv::Rect(x1, y1, x2 - x1, y2 - y1));
        const int side = forRotation
            ? (int)std::sqrt((double)crop.rows * crop.rows + (double)crop.cols * crop.cols)
            : std::max(crop.rows, crop.cols);
        const int padH = side - crop.rows, padW = side - crop.cols;
        const int left = padW / 2, top = padH / 2;
        cv::Mat out;
        cv::copyMakeBorder(crop, out, top, padH - top, left, padW - left,
                           cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
        tl = cv::Point(x1, y1);
        br = cv::Point(x2, y2);
        bias = cv::Point(x1 - left, y1 - top);
        return out;
    }

    float conf_;
    cv::dnn::Net net_;
};

// ---------------------------------------------------------------- detect once, then track
// The palm detector is the slow model. Once a hand is found, the next frame's hand is looked for
// where the last frame's landmarks put it: a palm box is made from those landmarks and only the
// landmark model runs. The detector runs again only when the landmark model loses the hand
// (its confidence drops), and then in the same frame, so a lost hand costs no extra frame.
class HandTracker {
public:
    // everyFrame: run the detector on every frame, as before (for measuring the difference).
    HandTracker(const std::string& modelDir, bool everyFrame = false)
        : det_(modelDir + "/palm_detection_mediapipe_2023feb.onnx"),
          pose_(modelDir + "/handpose_estimation_mediapipe_2023feb.onnx"),
          everyFrame_(everyFrame) {}

    // Fills 21 landmarks and returns true when a hand is seen.
    bool track(const cv::Mat& bgr, std::vector<cv::Point2f>& lm) {
        detMs_ = lmMs_ = 0.0;
        detected_ = false;
        cv::TickMeter t;
        if (tracking_ && !everyFrame_) {
            t.start();
            const bool ok = pose_.infer(bgr, roi_, lm);
            t.stop();
            lmMs_ += t.getTimeMilli();
            if (ok && sane(bgr, lm)) { roi_ = fromLandmarks(lm); return true; }
            tracking_ = false;  // lost it: look for it with the detector, now
        }
        t.reset(); t.start();
        const std::vector<Palm> palms = det_.detect(bgr, 1);
        t.stop();
        detMs_ = t.getTimeMilli();
        detected_ = true;
        for (const Palm& p : palms) {
            t.reset(); t.start();
            const bool ok = pose_.infer(bgr, p, lm);
            t.stop();
            lmMs_ += t.getTimeMilli();
            if (!ok) continue;
            // how big the detector's box is next to the landmark palm, so tracked boxes match it
            const float side = palmSide(lm);
            if (side > 1.f) boxScale_ = std::clamp(std::max(p.x2 - p.x1, p.y2 - p.y1) / side, 0.8f, 3.f);
            roi_ = fromLandmarks(lm);
            tracking_ = true;
            return true;
        }
        return false;
    }

    bool detectorRan() const { return detected_; }  // this frame used the palm detector
    double detectorMs() const { return detMs_; }
    double landmarkMs() const { return lmMs_; }

private:
    // the 7 points the palm detector gives, taken from the 21 landmarks: wrist, index/middle/ring/
    // pinky bases, thumb base and thumb joint (the order MediaPipe's palm model uses)
    static constexpr int kPalmIdx[7] = {0, 5, 9, 13, 17, 1, 2};

    static float palmSide(const std::vector<cv::Point2f>& lm) {
        cv::Point2f mn(1e9f, 1e9f), mx(-1e9f, -1e9f);
        for (int i : kPalmIdx) {
            mn.x = std::min(mn.x, lm[i].x); mn.y = std::min(mn.y, lm[i].y);
            mx.x = std::max(mx.x, lm[i].x); mx.y = std::max(mx.y, lm[i].y);
        }
        return std::max(mx.x - mn.x, mx.y - mn.y);
    }

    Palm fromLandmarks(const std::vector<cv::Point2f>& lm) const {
        Palm p{};
        cv::Point2f c(0.f, 0.f);
        for (int j = 0; j < 7; ++j) { p.lm[j] = lm[kPalmIdx[j]]; c += p.lm[j]; }
        c *= 1.f / 7.f;
        const float half = 0.5f * boxScale_ * palmSide(lm);
        p.x1 = c.x - half; p.y1 = c.y - half;
        p.x2 = c.x + half; p.y2 = c.y + half;
        p.score = 1.f;
        return p;
    }

    // a tracked hand that shrank to a few pixels or left the image is treated as lost
    static bool sane(const cv::Mat& img, const std::vector<cv::Point2f>& lm) {
        if (lm.size() != 21 || cv::norm(lm[0] - lm[9]) < 8.0) return false;
        const cv::Point2f w = lm[0];
        return w.x > -img.cols * 0.1f && w.x < img.cols * 1.1f && w.y > -img.rows * 0.1f && w.y < img.rows * 1.1f;
    }

    PalmDetector det_;
    HandPose pose_;
    bool everyFrame_;
    bool tracking_ = false, detected_ = false;
    Palm roi_{};
    float boxScale_ = 1.5f;
    double detMs_ = 0.0, lmMs_ = 0.0;
};
