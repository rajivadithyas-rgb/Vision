#pragma once
// 468 face points in 3D: Google's MediaPipe face landmark model (face_landmark.tflite, Apache 2.0),
// read with OpenCV's TFLite importer and run on the CPU. It needs the face found first (YuNet,
// face_detector.h): the face is cut out around YuNet's box, turned so the eyes are level, and
// scaled to 192x192. From the 3D points the head's turn (yaw) and nod (pitch) are worked out
// directly. Header-only, like hand_tracker.h.
#include <opencv2/opencv.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "gaze/face_detector.h"

struct HeadPose {
    float yaw = 0.f, pitch = 0.f;  // degrees; signs are whatever the camera gives, calibration fixes them
    float presence = 0.f;          // the model's own "this is a face" score, 0..1
    std::vector<cv::Point3f> pts;  // 468 points in the camera image (x, y in pixels, z in the same scale)
};

class FaceMesh {
public:
    explicit FaceMesh(const std::string& path) {
        net_ = cv::dnn::readNetFromTFLite(path);
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }

    bool run(const cv::Mat& bgr, const Face& face, HeadPose& out) {
        constexpr int S = 192;
        // the area to cut out: square, 1.5x YuNet's box (as MediaPipe does), eyes level
        const cv::Point2f c(face.box.x + face.box.width * 0.5f, face.box.y + face.box.height * 0.5f);
        const float side = 1.5f * std::max(face.box.width, face.box.height);
        const cv::Point2f e = face.pt[1] - face.pt[0];
        const double angle = std::atan2(e.y, e.x) * 180.0 / CV_PI;
        cv::Mat M = cv::getRotationMatrix2D(c, angle, S / side);  // image -> crop, before moving
        M.at<double>(0, 2) += S * 0.5 - c.x;
        M.at<double>(1, 2) += S * 0.5 - c.y;
        cv::Mat crop;
        cv::warpAffine(bgr, crop, M, {S, S}, cv::INTER_LINEAR, cv::BORDER_CONSTANT);
        cv::cvtColor(crop, crop, cv::COLOR_BGR2RGB);
        // RGB 0..1, the range MediaPipe feeds this model
        net_.setInput(cv::dnn::blobFromImage(crop, 1.0 / 255.0));
        std::vector<cv::Mat> outs;
        net_.forward(outs, net_.getUnconnectedOutLayersNames());
        const cv::Mat* lm = nullptr;
        const cv::Mat* flag = nullptr;
        for (const auto& o : outs) {
            if (o.total() == 468 * 3) lm = &o;
            else if (o.total() == 1) flag = &o;
        }
        if (!lm) return false;
        out.presence = flag ? 1.f / (1.f + std::exp(-flag->ptr<float>()[0])) : 1.f;

        const float* L = lm->ptr<float>();
        cv::Mat Mi;
        cv::invertAffineTransform(M, Mi);
        const float zs = side / S;  // z comes in crop pixels too
        out.pts.resize(468);
        for (int i = 0; i < 468; ++i) {
            const float x = L[i * 3], y = L[i * 3 + 1], z = L[i * 3 + 2];
            out.pts[i] = {(float)(Mi.at<double>(0, 0) * x + Mi.at<double>(0, 1) * y + Mi.at<double>(0, 2)),
                          (float)(Mi.at<double>(1, 0) * x + Mi.at<double>(1, 1) * y + Mi.at<double>(1, 2)), z * zs};
        }
        // head angles from points in the crop, where the eyes are level, so tilting the head
        // sideways does not leak into turn or nod. Across: right cheek 234 to left cheek 454.
        // Up: chin 152 to forehead 10.
        auto P = [&](int i) { return cv::Point3f(L[i * 3], L[i * 3 + 1], L[i * 3 + 2]); };
        const cv::Point3f across = P(454) - P(234), up = P(10) - P(152);
        out.yaw = (float)(std::atan2(across.z, across.x) * 180.0 / CV_PI);
        out.pitch = (float)(std::atan2(up.z, -up.y) * 180.0 / CV_PI);
        return true;
    }

private:
    cv::dnn::Net net_;
};
