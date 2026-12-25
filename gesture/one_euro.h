#pragma once
// One Euro filter (Casiez et al., CHI 2012), the usual smoothing for pointers: it smooths hard when
// the value is nearly still and hardly at all when it moves fast, so it is steady without lagging.
// Used by the head pointer (gaze experiment) and by cursor mode. Header-only.
#include <cmath>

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
