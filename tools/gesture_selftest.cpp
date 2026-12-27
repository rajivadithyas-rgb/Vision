// gesture_selftest: checks the gesture sequences on made-up frames (no camera; dry run, so no key
// is pressed). Feeds one hand shape per frame at about 30 frames a second, in real time, because
// the engine times holds with the clock. Takes about 15 s.
//   - the sequences of 27 Dec 2026 (pinch gone, its jobs moved to the other shapes)
//   - a fist that ends a sequence does not disarm; an OK sign that ends one does not start typing
//   - scroll mode: point = up, peace = down (not the peace that opened it), open palm leaves;
//     a fist never disarms there
//   - a fist held on its own still disarms
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#include "gesture/sequence_engine.h"

static int g_bad = 0;
static void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  pass  " : "  FAIL  ") << what << "\n";
    if (!ok) ++g_bad;
}

int main() {
    SequenceEngine e;
    // show one shape (or no hand) for this long, one frame every 33 ms
    auto show = [&](Sym s, double seconds) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < end) {
            e.update(s != Sym::None, s, 10.f, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
    };
    // a two-shape command: each shape held 0.5 s, then the hand leaves; returns the message shown
    auto seq = [&](Sym a, Sym b) {
        show(a, 0.5);
        show(b, 0.5);
        const std::string m = e.message();
        show(Sym::None, 0.3);
        return m;
    };
    auto has = [](const std::string& m, const char* what) { return m.find(what) != std::string::npos; };

    show(Sym::O, 1.3);
    check(e.armed(), "hold open palm 1 s: armed");
    show(Sym::None, 0.3);

    check(has(seq(Sym::P, Sym::O), "Play / pause"), "peace then open palm: play / pause");
    check(has(seq(Sym::P, Sym::I), "Next tab"), "peace then point: next tab");
    std::string m = seq(Sym::P, Sym::F);
    check(has(m, "Previous tab") && e.armed(), "peace then fist: previous tab, still armed");
    check(has(seq(Sym::P, Sym::K), "Refresh") && !e.typing(), "peace then OK sign: refresh, no typing");
    check(has(seq(Sym::I, Sym::O), "Alt+Tab"), "point then open palm: Alt+Tab");
    m = seq(Sym::I, Sym::F);
    check(has(m, "Back") && e.armed(), "point then fist: back, still armed");
    check(has(seq(Sym::O, Sym::K), "Esc") && !e.typing(), "open palm then OK sign: Esc, no typing");

    // a fist held on after "point then fist" must not disarm
    show(Sym::I, 0.5);
    show(Sym::F, 1.5);
    check(e.armed(), "point then a fist held 1.5 s: still armed");
    show(Sym::None, 0.3);

    // the dropped gestures do nothing now
    check(!has(seq(Sym::O, Sym::I), "Screenshot"), "open palm then point: no screenshot any more");
    check(!has(seq(Sym::P, Sym::C), "Volume"), "peace then pinch: nothing");

    // scroll mode (peace = down: the user's choice)
    show(Sym::O, 0.5);
    show(Sym::P, 1.0);  // the peace that opens scroll mode, held on
    check(e.scrollMode() && e.scrollDir() == 0, "open palm then peace held on: scroll mode, not scrolling yet");
    show(Sym::None, 0.3);
    show(Sym::P, 0.4);
    check(e.scrollDir() == -1, "scroll mode, a new peace: down");
    show(Sym::I, 0.4);
    check(e.scrollDir() == 1, "scroll mode, point: up");
    show(Sym::P, 0.4);
    check(e.scrollDir() == -1, "scroll mode, point straight to peace: down");
    show(Sym::F, 1.5);
    check(e.scrollDir() == 0 && e.armed() && e.scrollMode(), "scroll mode, fist held 1.5 s: no scroll, still armed");
    show(Sym::O, 0.5);
    check(!e.scrollMode(), "scroll mode, open palm: leaves");
    show(Sym::None, 0.3);

    // point then peace still asks for cursor mode
    seq(Sym::I, Sym::P);
    check(e.takeCursorRequest(), "point then peace: cursor mode");

    show(Sym::F, 1.3);
    check(!e.armed(), "fist held 1 s on its own: disarmed");

    std::cout << (g_bad ? "SOME CHECKS FAILED\n" : "all passed\n");
    return g_bad ? 1 : 0;
}
