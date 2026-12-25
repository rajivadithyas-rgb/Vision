// cursor_selftest: checks cursor mode's drag logic on made-up frames (no camera, nothing pressed).
// The steering and click checks are in cursor_check --selftest.
#include <cmath>
#include <iostream>

#include "cursor/cursor_mode.h"  // compiled here too, so a mistake in it shows without building the app
#include "cursor/drag_gesture.h"

int main() {
    int bad = 0;
    auto check = [&](bool ok, const char* what) {
        std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
        if (!ok) ++bad;
    };
    DragGesture d(1920);
    const double dt = 1.0 / 30;
    double t = 0;
    DragGesture::Out o;
    int downs = 0, ups = 0;
    auto run = [&](int frames, bool pinch, cv::Point2f tip, float palm = 100) {
        for (int i = 0; i < frames; ++i, t += dt) {
            o = d.update(t, pinch, tip, palm);
            downs += o.down;
            ups += o.up;
        }
    };

    run(6, true, {300, 300});
    check(downs == 0 && !o.dragging, "pinch for 0.2 s: nothing grabbed yet");
    run(6, true, {300, 300});
    check(downs == 1 && o.dragging && !o.steer.moving, "pinch held still 0.4 s: button down, cursor still");
    run(30, true, {350, 300});
    check(o.dragging && o.steer.moving && o.steer.vel.x > 0, "pinch moved 0.5 palm right: drags to the right");
    run(5, false, {});
    check(o.dragging && ups == 0 && !o.steer.moving, "pinch misread for 0.17 s: still held, cursor waits");
    run(1, true, {350, 300});
    check(o.dragging && o.steer.moving, "pinch back: drag goes on");
    run(12, false, {});
    check(!o.dragging && ups == 1, "fingers open for 0.4 s: button up (drop)");

    downs = ups = 0;
    for (int i = 0; i < 15; ++i) run(1, true, {200.f + 6.f * i, 200});
    run(6, false, {});
    check(downs == 0 && ups == 0, "pinch that keeps moving, then let go: never grabs");

    run(12, true, {200, 200});
    check(downs == 1 && d.dragging(), "new pinch held still: grabs again");
    check(d.reset() && !d.dragging(), "cursor mode off in the middle of a drag: says the button must be released");

    std::cout << (bad ? "selftest FAILED\n" : "selftest passed\n");
    return bad ? 1 : 0;
}
