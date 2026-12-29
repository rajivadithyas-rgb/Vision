// swipe_selftest: the swipe detector on made-up hand paths (no camera, no keys).
#include <cstdio>
#include <functional>
#include <string>

#include "gesture/swipe_detector.h"

static int g_fail = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

// 30 fps path: x(t), y(t) over `sec` seconds starting at t0; returns {left, right} counts
struct Count { int left = 0, right = 0; };
static Count run(SwipeDetector& d, double t0, double sec, const std::function<float(double)>& x,
                 const std::function<float(double)>& y, Sym sym = Sym::O, float palm = 70.f,
                 const std::function<bool(double)>& seen = [](double) { return true; }) {
    Count c;
    for (double t = 0; t <= sec + 1e-9; t += 1.0 / 30) {
        const int r = d.update(t0 + t, seen(t), sym, x(t), y(t), palm);
        c.left += r < 0;
        c.right += r > 0;
    }
    return c;
}

int main() {
    const float palm = 70.f;  // about 50 cm from a 640 px camera
    auto still = [](float v) { return [v](double) { return v; }; };

    {   // a quick swipe right: 3 palm sizes in 0.3 s
        SwipeDetector d;
        Count c = run(d, 0, 0.3, [&](double t) { return 200.f + (float)(t / 0.3) * 3 * palm; }, still(240));
        check(c.right == 1 && c.left == 0, "quick swipe right: one right");
    }
    {   // and left
        SwipeDetector d;
        Count c = run(d, 0, 0.3, [&](double t) { return 450.f - (float)(t / 0.3) * 3 * palm; }, still(240));
        check(c.left == 1 && c.right == 0, "quick swipe left: one left");
    }
    {   // swipe right, then the hand comes back at once: still one right, no left
        SwipeDetector d;
        Count a = run(d, 0, 0.3, [&](double t) { return 200.f + (float)(t / 0.3) * 3 * palm; }, still(240));
        Count b = run(d, 0.4, 0.3, [&](double t) { return 410.f - (float)(t / 0.3) * 3 * palm; }, still(240));
        check(a.right == 1 && b.left == 0 && b.right == 0, "the hand coming back after a swipe is not a swipe");
    }
    {   // two swipes right, with the return in between
        SwipeDetector d;
        Count c1 = run(d, 0, 0.3, [&](double t) { return 200.f + (float)(t / 0.3) * 3 * palm; }, still(240));
        run(d, 0.4, 0.4, [&](double t) { return 410.f - (float)(t / 0.4) * 3 * palm; }, still(240));
        Count c2 = run(d, 1.0, 0.3, [&](double t) { return 200.f + (float)(t / 0.3) * 3 * palm; }, still(240));
        check(c1.right + c2.right == 2 && c1.left + c2.left == 0, "swipe, come back, swipe again: two rights");
    }
    {   // slow drift: 3 palm sizes in 2 s is not a swipe
        SwipeDetector d;
        Count c = run(d, 0, 2.0, [&](double t) { return 200.f + (float)(t / 2.0) * 3 * palm; }, still(240));
        check(c.left + c.right == 0, "slow sideways drift: nothing");
    }
    {   // a short flick: 1 palm size is too little
        SwipeDetector d;
        Count c = run(d, 0, 0.2, [&](double t) { return 300.f + (float)(t / 0.2) * palm; }, still(240));
        check(c.left + c.right == 0, "short flick (1 palm size): nothing");
    }
    {   // diagonal, mostly down: not a swipe
        SwipeDetector d;
        Count c = run(d, 0, 0.3, [&](double t) { return 300.f + (float)(t / 0.3) * 2 * palm; },
                      [&](double t) { return 100.f + (float)(t / 0.3) * 3 * palm; });
        check(c.left + c.right == 0, "mostly up / down: nothing");
    }
    {   // pointing finger moved fast sideways: not a swipe (only an open palm swipes)
        SwipeDetector d;
        Count c = run(d, 0, 0.3, [&](double t) { return 200.f + (float)(t / 0.3) * 3 * palm; }, still(240), Sym::I);
        check(c.left + c.right == 0, "pointing finger moved fast: nothing");
    }
    {   // the hand lost for 0.1 s in the middle (blur): still a swipe
        SwipeDetector d;
        Count c = run(d, 0, 0.35, [&](double t) { return 200.f + (float)(t / 0.35) * 3 * palm; }, still(240), Sym::O, palm,
                      [](double t) { return t < 0.12 || t > 0.22; });
        check(c.right == 1, "hand lost for 0.1 s mid-swipe: still one right");
    }
    {   // a few unclear frames from blur: still a swipe
        SwipeDetector d;
        int i = 0;
        Count c;
        for (double t = 0; t <= 0.3; t += 1.0 / 30, ++i) {
            const int r = d.update(t, true, i % 3 == 1 ? Sym::None : Sym::O, 200.f + (float)(t / 0.3) * 3 * palm, 240, palm);
            c.right += r > 0;
        }
        check(c.right == 1, "a third of the frames unclear: still one right");
    }
    {   // a small quick wave (0.8 palm sizes each side): nothing. A wide fast wave does look like swipes;
        // whether that matters is measured with the camera (swipe_check, round 3)
        SwipeDetector d;
        Count c = run(d, 0, 1.2, [&](double t) { return 320.f + 0.8f * palm * (float)std::sin(t * 2 * 3.14159 * 2.5); }, still(240));
        check(c.left + c.right == 0, "a small fast wave: nothing");
    }
    {   // farther away (palm 35 px): a swipe of 3 palm sizes still counts
        SwipeDetector d;
        Count c = run(d, 0, 0.3, [&](double t) { return 250.f + (float)(t / 0.3) * 3 * 35.f; }, still(240), Sym::O, 35.f);
        check(c.right == 1, "hand farther away: the swipe still counts");
    }
    std::printf(g_fail ? "\n%d failed\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
