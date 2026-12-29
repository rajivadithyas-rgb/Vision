// hand_control_selftest: checks the On / Off hand control (gesture/hand_control.h) and the click on
// release (cursor/click_gesture.h) on made-up frames, 30 a second. No camera, no keys, no windows.
#include <iostream>
#include <string>
#include <vector>

#include "cursor/click_gesture.h"
#include "gesture/hand_control.h"

static int g_bad = 0;
static void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  pass  " : "  FAIL  ") << what << "\n";
    if (!ok) ++g_bad;
}

using E = HandControl::Event;

struct Run {
    HandControl c;
    double t = 0;
    std::vector<E> events;
    int ticks = 0;
    float x = 300;
    // one shape (Sym::None = no hand) for this long, the palm still, or moving sideways by dx pixels in total
    void show(Sym s, double sec, float dx = 0) {
        const int n = (int)(sec * 30);
        for (int i = 0; i < n; ++i) {
            t += 1.0 / 30;
            x += dx / n;
            const HandControl::Out o = c.update(t, s != Sym::None, s, {x, 240}, 80.f, 4.f);
            if (o.ev != E::None) events.push_back(o.ev);
            ticks += o.scrollTicks;
        }
    }
    int count(E e) const { int n = 0; for (E v : events) n += v == e; return n; }
    void clear() { events.clear(); ticks = 0; }
};

int main() {
    std::cout << "Off\n";
    {
        Run r;
        r.show(Sym::T, 0.5); r.show(Sym::F, 0.5); r.show(Sym::None, 1);
        r.show(Sym::O, 0.2); r.show(Sym::O, 0.3, 300); r.show(Sym::None, 1);
        r.show(Sym::O, 0.5); r.show(Sym::P, 1);
        check(r.events.empty() && !r.c.on(), "nothing happens while Off (three->fist, swipe, open palm then peace)");
        check(!r.c.cursorAllowed(), "no pointer while Off");
        r.show(Sym::O, 0.9);
        check(!r.c.on(), "open palm held 0.9 s: still Off");
        r.show(Sym::O, 0.4);
        check(r.count(E::On) == 1 && r.c.on(), "open palm held 1 s (plus the moment a shape takes to settle): On");
        check(r.c.cursorAllowed(), "pointer allowed while On");
    }

    std::cout << "On: swipes\n";
    {
        Run r;
        r.c.setOn(true, 0);
        r.show(Sym::O, 0.2); r.show(Sym::O, 0.3, 300); r.show(Sym::None, 1);
        check(r.count(E::NextTab) == 1 && r.events.size() == 1, "open palm swipe right: next tab");
        r.show(Sym::O, 0.2); r.show(Sym::O, 0.3, -300); r.show(Sym::None, 1);
        check(r.count(E::NextTab) == 1 && r.events.size() == 1, "swiping back at once is the hand returning: nothing more");
        r.show(Sym::None, 2.5);
        r.clear();
        r.show(Sym::O, 0.2); r.show(Sym::O, 0.3, -300); r.show(Sym::None, 1);
        check(r.count(E::PrevTab) == 1 && r.events.size() == 1, "open palm swipe left: previous tab");
        r.clear();
        r.show(Sym::O, 2);
        check(r.events.empty(), "open palm held still: nothing");
        r.clear();
        r.show(Sym::O, 0.2); r.show(Sym::O, 0.3, 300); r.show(Sym::P, 1);
        check(r.count(E::NextTab) == 1 && !r.c.scrollMode(), "swipe then peace: a tab, not scroll mode");
    }

    std::cout << "On: three fingers <-> fist\n";
    {
        Run r;
        r.c.setOn(true, 0);
        r.show(Sym::O, 0.5); r.show(Sym::T, 0.5); r.show(Sym::F, 2.0);
        check(r.count(E::Minimise) == 1 && r.events.size() == 1, "three -> fist: minimise once");
        check(r.c.on(), "holding that fist 2 s does not turn Off");
        r.clear();
        r.show(Sym::O, 0.5); r.show(Sym::F, 0.5); r.show(Sym::T, 0.6);
        check(r.count(E::BringBack) == 1 && r.events.size() == 1, "fist -> three held: bring back");
        r.clear();
        r.show(Sym::O, 0.5); r.show(Sym::T, 0.5); r.show(Sym::P, 0.05); r.show(Sym::F, 1.5);
        check(r.count(E::Minimise) == 1 && r.c.on(), "closing through peace for a frame or two: still a minimise, still On");
    }

    std::cout << "On: fist held = Off\n";
    {
        Run r;
        r.c.setOn(true, 0);
        r.show(Sym::O, 0.5); r.show(Sym::None, 1); r.show(Sym::F, 1.2);
        check(r.count(E::Off) == 1 && !r.c.on(), "a fist held 1 s: Off");
        r.clear();
        r.show(Sym::T, 0.5); r.show(Sym::F, 0.5);
        check(r.events.empty(), "three -> fist while Off: nothing");
    }

    std::cout << "Scroll mode\n";
    {
        Run r;
        r.c.setOn(true, 0);
        r.show(Sym::P, 1);
        check(!r.c.scrollMode(), "peace on its own: not scroll mode");
        r.show(Sym::None, 0.5);
        r.show(Sym::O, 0.5); r.show(Sym::P, 0.5);
        check(r.count(E::ScrollOn) == 1 && r.c.scrollMode(), "open palm then peace: scroll mode");
        check(!r.c.cursorAllowed(), "no pointer in scroll mode");
        r.show(Sym::P, 1);
        check(r.ticks == 0, "the peace that opened it does not scroll");
        r.show(Sym::I, 1);
        check(r.ticks >= 3, "point scrolls up (" + std::to_string(r.ticks) + " notches in 1 s at 4 a second)");
        r.ticks = 0;
        r.show(Sym::P, 1);
        check(r.ticks <= -3, "peace scrolls down (" + std::to_string(r.ticks) + ")");
        r.show(Sym::F, 2);
        check(r.c.on() && r.c.scrollMode(), "a fist held in scroll mode does not turn Off");
        r.show(Sym::O, 0.5);
        check(r.count(E::ScrollOff) == 1 && !r.c.scrollMode() && r.c.on(), "open palm leaves scroll mode, still On");
        r.show(Sym::P, 1);
        check(!r.c.scrollMode(), "the palm that left is not the start of open palm then peace");
    }

    std::cout << "Auto-off and voice\n";
    {
        Run r;
        r.c.setOn(true, 0);
        r.show(Sym::None, 9.5);
        check(r.c.on(), "no hand for 9.5 s: still On");
        r.show(Sym::I, 0.1); r.show(Sym::None, 9.5);
        check(r.c.on(), "a hand seen in between starts the 10 s again");
        r.show(Sym::None, 1);
        check(r.count(E::AutoOff) == 1 && !r.c.on(), "no hand for 10 s: Off");
        r.c.setOn(true, r.t);
        r.show(Sym::O, 0.5); r.show(Sym::P, 0.5);
        r.show(Sym::None, 10.5);
        check(!r.c.on() && !r.c.scrollMode(), "auto-off also ends scroll mode");
    }

    std::cout << "Click on release\n";
    {
        auto run = [](const std::vector<std::pair<bool, double>>& parts, bool grab = false) {
            ClickOnRelease c;
            double t = 0;
            int clicks = 0;
            for (auto [ok, sec] : parts)
                for (int i = 0; i < (int)(sec * 30); ++i) { t += 1.0 / 30; clicks += c.update(t, ok, false, grab && ok && sec > 0.5); }
            return clicks;
        };
        check(run({{true, 0.3}, {false, 0.5}}) == 1, "quick OK sign: one click when let go");
        check(run({{true, 0.3}, {false, 0.05}}) == 0, "no click until the sign has been gone 0.1 s");
        check(run({{true, 0.2}, {false, 0.034}, {true, 0.2}, {false, 0.5}}) == 1, "a misread frame inside the sign: still one click");
        check(run({{true, 1.2}, {false, 0.5}}) == 0, "OK held 1.2 s without grabbing: no click");
        check(run({{true, 0.7}, {false, 0.5}}, true) == 0, "OK that grabbed (a drag): no click");
        check(run({{true, 0.05}, {false, 0.5}}) == 0, "an OK seen for one frame or two: no click");
        check(run({{true, 0.3}, {false, 0.5}, {true, 0.3}, {false, 0.5}}) == 2, "two quick OK signs: two clicks");
    }

    std::cout << (g_bad ? "\nFAILED: " + std::to_string(g_bad) + "\n" : std::string("\nall passed\n"));
    return g_bad ? 1 : 0;
}
