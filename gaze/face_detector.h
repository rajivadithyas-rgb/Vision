#pragma once
// Face detection with five points (eyes, nose tip, mouth corners): the YuNet model from the
// OpenCV Zoo (face_detection_yunet_2023mar.onnx, Apache 2.0), run through OpenCV DNN on the CPU.
// This OpenCV build has no objdetect module (cv::FaceDetectorYN), so the model's outputs are
// decoded here, the same way FaceDetectorYN does it. Header-only, like hand_tracker.h.
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

struct Face {
    cv::Rect2f box;
    // in the image as seen (already mirrored): 0 and 1 the eyes, 2 nose tip, 3 and 4 mouth corners
    cv::Point2f pt[5];
    float score = 0.f;
};

class FaceDetector {
public:
    // scale: the camera image is shrunk by this much before the model (0.5: 640x480 -> 320x240).
    explicit FaceDetector(const std::string& path, float scale = 0.5f, float thr = 0.6f)
        : scale_(scale), thr_(thr) {
        net_ = cv::dnn::readNet(path);
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }

    // The face with the highest score, if any scores at least thr.
    bool detect(const cv::Mat& bgr, Face& out) {
        cv::Mat small;
        cv::resize(bgr, small, cv::Size(), scale_, scale_, cv::INTER_AREA);
        // the model needs sides that are multiples of 32: pad right and bottom with black
        const int W = (small.cols + 31) / 32 * 32, H = (small.rows + 31) / 32 * 32;
        cv::copyMakeBorder(small, small, 0, H - small.rows, 0, W - small.cols, cv::BORDER_CONSTANT, cv::Scalar());
        // BGR, 0..255, no mean or scaling: what YuNet was trained on
        net_.setInput(cv::dnn::blobFromImage(small));
        static const std::vector<std::string> names = {"cls_8", "cls_16", "cls_32", "obj_8", "obj_16", "obj_32",
                                                       "bbox_8", "bbox_16", "bbox_32", "kps_8", "kps_16", "kps_32"};
        std::vector<cv::Mat> o;
        net_.forward(o, names);
        if (o.size() != 12) return false;

        float best = thr_;
        bool found = false;
        const int strides[3] = {8, 16, 32};
        for (int k = 0; k < 3; ++k) {
            const int st = strides[k], cols = W / st, rows = H / st;
            const float* cls = o[k].ptr<float>();
            const float* obj = o[3 + k].ptr<float>();
            const float* box = o[6 + k].ptr<float>();
            const float* kps = o[9 + k].ptr<float>();
            if ((int)o[k].total() < rows * cols) continue;
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c) {
                    const int i = r * cols + c;
                    const float s = std::sqrt(std::clamp(cls[i], 0.f, 1.f) * std::clamp(obj[i], 0.f, 1.f));
                    if (s <= best) continue;
                    best = s;
                    found = true;
                    const float inv = 1.f / scale_;
                    const float cx = (c + box[i * 4 + 0]) * st, cy = (r + box[i * 4 + 1]) * st;
                    const float w = std::exp(box[i * 4 + 2]) * st, h = std::exp(box[i * 4 + 3]) * st;
                    out.box = cv::Rect2f((cx - w / 2) * inv, (cy - h / 2) * inv, w * inv, h * inv);
                    for (int n = 0; n < 5; ++n)
                        out.pt[n] = cv::Point2f((kps[i * 10 + 2 * n] + c) * st * inv, (kps[i * 10 + 2 * n + 1] + r) * st * inv);
                    out.score = s;
                }
        }
        return found;
    }

private:
    float scale_, thr_;
    cv::dnn::Net net_;
};

// Where the nose points, as two numbers that do not change when the head only moves sideways or
// closer: the nose tip's offset from the middle of the eyes and mouth corners, divided by the
// distance between the eyes. Turning the head right/left changes x, nodding changes y.
inline cv::Point2f noseOffset(const Face& f) {
    const cv::Point2f mid = (f.pt[0] + f.pt[1] + f.pt[3] + f.pt[4]) * 0.25f;
    const float eyes = (float)cv::norm(f.pt[0] - f.pt[1]);
    if (eyes < 1.f) return {0.f, 0.f};
    return (f.pt[2] - mid) * (1.f / eyes);
}
