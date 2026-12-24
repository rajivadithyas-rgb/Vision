#pragma once
// Picks the clickable thing the head pointer means, from UiScanner's list. The pointer wobbles by
// about 1 cm (results/head_pointing_runs.md), so:
//  - snapping looks at a calmer pointer (its average over about kCalmSec), not every jump;
//  - it snaps to the nearest thing within kReachCm, measured to the thing's edge (0 when inside);
//  - the pick is sticky: it stays while the pointer is within kKeepCm of it, and another thing
//    only wins when it is clearly closer (by kSwitchCm);
//  - every change (to another thing, to nothing, or from nothing) must hold for kDwellSec
//    before it happens, so a wobble across an edge does not flick it back and forth;
//  - a pick that drops out of a listing is kept for kGraceSec, since it usually comes back;
//  - when other things are close to the pick, they get numbers 1, 2, 3... (to say "click 2"),
//    in reading order and around the pick, not the wobbling pointer, so the numbers stay put.
// Header-only.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "gaze/ui_targets.h"

class Snapper {
public:
    static constexpr double kReachCm = 2.5, kKeepCm = 2.0, kSwitchCm = 0.6, kDwellSec = 0.3, kCalmSec = 0.15,
                            kCrowdCm = 2.0, kGraceSec = 0.6;
    static constexpr int kMaxLabels = 6;

    enum class Why { None, FromNothing, Switched, Left, Gone };  // why the pick changed

    struct Result {
        int pick = -1;            // index into the targets, -1: nothing
        std::vector<int> labels;  // numbered things: labels[0] is number 1; empty unless crowded
        bool changed = false;     // the pick is different from the last call
        Why why = Why::None;
        float calmX = 0, calmY = 0;  // the pointer snapping used
        bool has = false;  // something is highlighted: rect is where (also while a vanished pick is kept)
        RECT rect{};
    };

    explicit Snapper(double pxPerCm) : cm_(pxPerCm > 0 ? pxPerCm : 64.0) {}

    static double distance(const RECT& r, double x, double y) {
        const double dx = std::max({(double)r.left - x, 0.0, x - (double)r.right});
        const double dy = std::max({(double)r.top - y, 0.0, y - (double)r.bottom});
        return std::hypot(dx, dy);
    }

    Result update(const std::vector<UiTarget>& t, double x, double y, double now) {
        Result res;
        // the calm pointer
        if (lastNow_ < 0) { cx_ = x; cy_ = y; }
        else {
            const double k = 1.0 - std::exp(-(now - lastNow_) / kCalmSec);
            cx_ += (x - cx_) * k;
            cy_ += (y - cy_) * k;
        }
        lastNow_ = now;
        res.calmX = (float)cx_;
        res.calmY = (float)cy_;

        const int cur = find(t, cur_);
        if (cur >= 0) {
            cur_.name = t[cur].name;  // follow it if it was renamed or moved a little
            cur_.r = t[cur].r;
            missingSince_ = -1;
        } else if (!cur_.none) {
            // the pick is not in this listing: keep it where it was for a moment, it often comes back
            if (missingSince_ < 0) missingSince_ = now;
            if (now - missingSince_ < kGraceSec) {
                res.has = true;
                res.rect = cur_.r;
                return res;
            }
        }
        // the nearest thing (small ones win ties, so a button beats the list item around it)
        int best = -1;
        double bestScore = 1e18;
        for (int i = 0; i < (int)t.size(); ++i) {
            const double area = (double)(t[i].r.right - t[i].r.left) * (t[i].r.bottom - t[i].r.top);
            const double score = distance(t[i].r, cx_, cy_) + 1e-7 * area;
            if (score < bestScore) { bestScore = score; best = i; }
        }
        if (best >= 0 && distance(t[best].r, cx_, cy_) > kReachCm * cm_) best = -1;

        // what the pick would be right now
        int want = best;
        Why why = cur_.none ? Why::FromNothing : Why::Left;
        if (!cur_.none && cur < 0) {
            why = Why::Gone;  // it is not in the list any more (another window, scrolled away)
        } else if (cur >= 0) {
            const double dCur = distance(t[cur].r, cx_, cy_);
            if (dCur <= kKeepCm * cm_) {
                want = cur;
                if (best >= 0 && best != cur && distance(t[best].r, cx_, cy_) + kSwitchCm * cm_ < dCur) {
                    want = best;
                    why = Why::Switched;
                }
            }
        }

        // a change has to hold for kDwellSec, except when the old pick is gone
        const Key w = key(t, want);
        if (same(w, cur_)) {
            pendingSince_ = -1;
        } else {
            if (pendingSince_ < 0 || !same(w, pending_)) { pending_ = w; pendingSince_ = now; }
            if (why == Why::Gone || now - pendingSince_ >= kDwellSec) {
                cur_ = w;
                pendingSince_ = -1;
                res.changed = true;
                res.why = why;
            }
        }
        res.pick = find(t, cur_);
        if (res.pick >= 0) { res.has = true; res.rect = t[res.pick].r; missingSince_ = -1; }
        if (res.pick < 0 && !cur_.none) {  // should not happen; keep the state honest
            cur_ = Key{};
            res.changed = true;
            res.why = Why::Gone;
        }

        // crowded: other things within kCrowdCm of the pick get numbers
        if (res.pick >= 0) {
            const RECT& pr = t[res.pick].r;
            const double px = 0.5 * (pr.left + pr.right), py = 0.5 * (pr.top + pr.bottom);
            std::vector<std::pair<double, int>> close;
            for (int i = 0; i < (int)t.size(); ++i) {
                const double d = distance(t[i].r, px, py);
                if (d <= kCrowdCm * cm_) close.push_back({d, i});
            }
            if (close.size() >= 2) {
                std::sort(close.begin(), close.end());
                if ((int)close.size() > kMaxLabels) close.resize(kMaxLabels);
                for (auto& c : close) res.labels.push_back(c.second);
                // reading order: rows (tops in the same half-centimetre band), then left to right
                const double row = 0.5 * cm_;
                std::sort(res.labels.begin(), res.labels.end(), [&](int a, int b) {
                    const long ra = std::lround(t[a].r.top / row), rb = std::lround(t[b].r.top / row);
                    if (ra != rb) return ra < rb;
                    return t[a].r.left < t[b].r.left;
                });
            }
        }
        return res;
    }

private:
    // a thing, recognised again in a fresh list by its name, kind and about the same place
    struct Key {
        bool none = true;
        std::wstring name;
        CONTROLTYPEID type = 0;
        RECT r{};
    };
    static Key key(const std::vector<UiTarget>& t, int i) {
        Key k;
        if (i < 0) return k;
        k.none = false;
        k.name = t[i].name;
        k.type = t[i].type;
        k.r = t[i].r;
        return k;
    }
    bool same(const Key& a, const Key& b) const {
        if (a.none || b.none) return a.none == b.none;
        return a.name == b.name && a.type == b.type && std::abs(a.r.left - b.r.left) < cm_ && std::abs(a.r.top - b.r.top) < cm_;
    }
    int find(const std::vector<UiTarget>& t, const Key& k) const {
        if (k.none) return -1;
        int found = -1;
        double closest = 1e18;
        for (int i = 0; i < (int)t.size(); ++i) {
            if (t[i].name != k.name || t[i].type != k.type) continue;
            const double d = std::abs(t[i].r.left - k.r.left) + std::abs(t[i].r.top - k.r.top) +
                             std::abs(t[i].r.right - k.r.right) + std::abs(t[i].r.bottom - k.r.bottom);
            if (d < closest && d < 3 * cm_) { closest = d; found = i; }
        }
        if (found >= 0) return found;
        // its name changed (some apps rename a button on hover): the same kind of thing, mostly in
        // the same place, is taken to be it
        double bestOverlap = 0.6;
        for (int i = 0; i < (int)t.size(); ++i) {
            if (t[i].type != k.type) continue;
            const double o = overlap(t[i].r, k.r);
            if (o >= bestOverlap) { bestOverlap = o; found = i; }
        }
        return found;
    }
    // shared area / combined area: 1 for the same rectangle, 0 for apart
    static double overlap(const RECT& a, const RECT& b) {
        RECT c;
        if (!IntersectRect(&c, &a, &b)) return 0.0;
        auto area = [](const RECT& r) { return (double)(r.right - r.left) * (r.bottom - r.top); };
        const double i = area(c);
        return i / std::max(1.0, area(a) + area(b) - i);
    }

    double cm_;
    Key cur_, pending_;
    double pendingSince_ = -1, missingSince_ = -1;
    double cx_ = 0, cy_ = 0, lastNow_ = -1;
};
