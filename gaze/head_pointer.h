#pragma once
// Head angles (turn, nod) in, a screen position out.
//  - Calibration: you point your nose at a few dots; a straight-line fit (least squares) then maps
//    the angles to screen pixels: x = a0 + a1*turn + a2*nod, and the same for y. It learns which
//    way is up, how far you turn your head, and a little cross-talk between the two.
//  - Smoothing: a One Euro filter (Casiez et al., CHI 2012), the usual choice for pointers: it
//    smooths hard when the pointer is nearly still and hardly at all when it moves fast, so it is
//    steady without lagging.
// Header-only.
#include <opencv2/core.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

class OneEuro {
public:
    OneEuro(double minCutoff = 1.0, double beta = 0.005, double dCutoff = 1.0)
        : minCut_(minCutoff), beta_(beta), dCut_(dCutoff) {}
    void reset() { init_ = false; }
    void setParams(double minCutoff, double beta) { minCut_ = minCutoff; beta_ = beta; }
    double filter(double x, double dt) {
        if (!init_ || dt <= 0) { init_ = true; x_ = x; dx_ = 0; return x; }
        const double dx = (x - x_) / dt;
        dx_ += alpha(dCut_, dt) * (dx - dx_);
        const double cut = minCut_ + beta_ * std::abs(dx_);
        x_ += alpha(cut, dt) * (x - x_);
        return x_;
    }

private:
    static double alpha(double cutoff, double dt) {
        const double tau = 1.0 / (2.0 * 3.14159265358979 * cutoff);
        return 1.0 / (1.0 + tau / dt);
    }
    double minCut_, beta_, dCut_;
    bool init_ = false;
    double x_ = 0, dx_ = 0;
};

class HeadPointer {
public:
    struct Calibration {
        double ax[3] = {0, 0, 0}, ay[3] = {0, 0, 0};  // x = ax0 + ax1*turn + ax2*nod; same for y
        bool ok = false;
    };

    // angles: (turn, nod) measured while looking at each point of screen. Needs at least 3 points.
    static bool fit(const std::vector<cv::Point2f>& angles, const std::vector<cv::Point2f>& screen, Calibration& c) {
        const int n = (int)angles.size();
        if (n < 3 || (int)screen.size() != n) return false;
        cv::Mat A(n, 3, CV_64F), bx(n, 1, CV_64F), by(n, 1, CV_64F);
        for (int i = 0; i < n; ++i) {
            A.at<double>(i, 0) = 1.0;
            A.at<double>(i, 1) = angles[i].x;
            A.at<double>(i, 2) = angles[i].y;
            bx.at<double>(i) = screen[i].x;
            by.at<double>(i) = screen[i].y;
        }
        cv::Mat sx, sy;
        if (!cv::solve(A, bx, sx, cv::DECOMP_SVD) || !cv::solve(A, by, sy, cv::DECOMP_SVD)) return false;
        for (int k = 0; k < 3; ++k) { c.ax[k] = sx.at<double>(k); c.ay[k] = sy.at<double>(k); }
        c.ok = true;
        return true;
    }

    static bool save(const Calibration& c, const std::string& path) {
        std::ofstream f(path);
        if (!f) return false;
        f << "# Vision head pointer calibration: x = a0 + a1*turn + a2*nod (degrees -> screen pixels)\n";
        f.precision(10);
        f << c.ax[0] << ' ' << c.ax[1] << ' ' << c.ax[2] << '\n' << c.ay[0] << ' ' << c.ay[1] << ' ' << c.ay[2] << '\n';
        return (bool)f;
    }
    static bool load(Calibration& c, const std::string& path) {
        std::ifstream f(path);
        std::string comment;
        if (!f || !std::getline(f, comment)) return false;
        f >> c.ax[0] >> c.ax[1] >> c.ax[2] >> c.ay[0] >> c.ay[1] >> c.ay[2];
        c.ok = (bool)f;
        return c.ok;
    }

    void setCalibration(const Calibration& c) { cal_ = c; reset(); }
    const Calibration& calibration() const { return cal_; }

    // gain > 1: less head movement covers the screen (stretched around the screen centre)
    void setGain(double g, cv::Point2f centre) { gain_ = g; centre_ = centre; }
    void setSmoothing(double minCutoff, double beta) { fx_.setParams(minCutoff, beta); fy_.setParams(minCutoff, beta); }
    void reset() { fx_.reset(); fy_.reset(); lastT_ = -1; havePrev_ = false; }

    // straight from the calibration, no smoothing
    cv::Point2f raw(float turn, float nod) const {
        cv::Point2f p((float)(cal_.ax[0] + cal_.ax[1] * turn + cal_.ax[2] * nod),
                      (float)(cal_.ay[0] + cal_.ay[1] * turn + cal_.ay[2] * nod));
        return centre_ + (p - centre_) * (float)gain_;
    }
    // Precision: slow head movements move the pointer only part of the way (fine aiming), fast
    // ones fully (jumping across the screen), and the pointer is pulled back towards where the
    // nose really points, quickly while moving and slowly while aiming, so it never drifts off.
    //   slowGain: share of a slow movement that reaches the pointer (1 = off)
    //   slowSpeed / fastSpeed: px per second where "slow" ends and "fast" begins
    void setPrecision(double slowGain, double slowSpeed = 150, double fastSpeed = 900) {
        slowGain_ = slowGain; slowSpeed_ = slowSpeed; fastSpeed_ = fastSpeed;
    }

    // t: seconds. Returns the smoothed position.
    cv::Point2f update(float turn, float nod, double t) {
        // the camera sends fewer images than the loop runs: an identical reading is the same image
        // again, and feeding it in would look like a stop followed by a jump
        if (havePrev_ && lastT_ >= 0 && turn == lastTurn_ && nod == lastNod_) return out_;
        lastTurn_ = turn;
        lastNod_ = nod;
        out_ = step(turn, nod, t);
        return out_;
    }

private:
    cv::Point2f step(float turn, float nod, double t) {
        const cv::Point2f p = raw(turn, nod);
        const double dt = lastT_ < 0 ? 0.0 : t - lastT_;
        lastT_ = t;
        const cv::Point2f s((float)fx_.filter(p.x, dt), (float)fy_.filter(p.y, dt));
        if (slowGain_ >= 1.0 || dt <= 0 || !havePrev_) { prevS_ = s; ptr_ = s; havePrev_ = true; return s; }
        const cv::Point2f d = s - prevS_;
        prevS_ = s;
        const double v = cv::norm(d) / dt;
        double k = std::clamp((v - slowSpeed_) / (fastSpeed_ - slowSpeed_), 0.0, 1.0);
        k = k * k * (3 - 2 * k);                      // smooth step from slow to fast
        const double g = slowGain_ + (1.0 - slowGain_) * k;
        ptr_ += d * (float)g;
        const double pull = (0.3 + 5.0 * k) * dt;     // per second: 0.3 while aiming, 5.3 when moving fast
        ptr_ += (s - ptr_) * (float)std::min(1.0, pull);
        return ptr_;
    }

    Calibration cal_;
    double gain_ = 1.0;
    cv::Point2f centre_{0, 0};
    OneEuro fx_{1.0, 0.005}, fy_{1.0, 0.005};
    double lastT_ = -1;
    double slowGain_ = 1.0, slowSpeed_ = 150, fastSpeed_ = 900;
    bool havePrev_ = false;
    cv::Point2f prevS_{0, 0}, ptr_{0, 0};
    float lastTurn_ = 0, lastNod_ = 0;
    cv::Point2f out_{0, 0};
};
