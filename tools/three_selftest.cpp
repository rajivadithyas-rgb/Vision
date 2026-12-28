// three_selftest: the three fingers <-> fist detector on made-up frames (no camera, no windows).
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "gesture/three_fist.h"

static int g_fail = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

// a script of (shape, seconds) at 30 fps; Sym::C here stands for "no hand"
struct Count { int minimise = 0, bringBack = 0; };
static Count run(ThreeFist& d, double& t, const std::vector<std::pair<Sym, double>>& script) {
    Count c;
    for (auto& [s, sec] : script)
        for (double e = 0; e < sec - 1e-9; e += 1.0 / 30, t += 1.0 / 30) {
            const bool hand = s != Sym::C;
            const int a = d.update(t, hand, hand ? s : Sym::None);
            c.minimise += a == ThreeFist::Minimise;
            c.bringBack += a == ThreeFist::BringBack;
        }
    return c;
}

int main() {
    using S = Sym;
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 0.5}});
        check(c.minimise == 1 && c.bringBack == 0, "three fingers then fist: minimise");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::None, 0.2}, {S::F, 0.5}});
        check(c.minimise == 1, "a few unclear frames while closing: still minimise");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::F, 0.5}, {S::T, 0.6}});
        check(c.bringBack == 1 && c.minimise == 0, "fist then three fingers held: bring back");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::F, 0.5}, {S::T, 0.15}, {S::O, 0.6}});
        check(c.bringBack == 0, "fist opening to an open palm, through three fingers: nothing");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.1}, {S::F, 0.5}});
        check(c.minimise == 0, "three fingers only a moment, then fist: nothing");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::None, 1.0}, {S::F, 0.5}});
        check(c.minimise == 0, "a long pause between three fingers and fist: nothing");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::O, 0.5}, {S::F, 0.5}, {S::O, 0.5}, {S::F, 1.2}});
        check(c.minimise + c.bringBack == 0, "open palm to fist and back (other gestures): nothing");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 0.4}, {S::T, 0.5}, {S::O, 0.5}});
        check(c.minimise == 1 && c.bringBack == 0, "minimise, then the hand relaxes open through three fingers: no bring back");
    }
    {
        ThreeFist d; double t = 0;
        Count a = run(d, t, {{S::T, 0.5}, {S::F, 0.5}, {S::C, 1.0}});
        Count b = run(d, t, {{S::F, 0.5}, {S::T, 0.6}});
        check(a.minimise == 1 && b.bringBack == 1, "minimise, rest, then bring back: both");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 3.0}});
        check(c.minimise == 1, "holding the fist afterwards: still only one minimise");
    }
    {
        ThreeFist d; double t = 0;
        int i = 0;
        Count c;
        for (; i < 15; ++i, t += 1.0 / 30) d.update(t, true, S::T);
        for (int k = 0; k < 15; ++k, ++i, t += 1.0 / 30) c.minimise += d.update(t, true, k % 3 == 0 ? S::P : S::F) == ThreeFist::Minimise;
        check(c.minimise == 1, "a fist with an odd misread frame: still minimise");
    }
    // fresh start (the user's choice): going straight back and forth does only the first change
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 0.5}, {S::T, 0.6}, {S::F, 0.5}, {S::T, 0.6}});
        check(c.minimise == 1 && c.bringBack == 0, "three, fist, three, fist, three straight: one minimise only");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::F, 0.5}, {S::T, 0.6}, {S::F, 0.5}, {S::T, 0.6}});
        check(c.bringBack == 1 && c.minimise == 0, "fist, three, fist, three straight: one bring back only");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 0.5}, {S::O, 0.5}, {S::T, 0.5}, {S::F, 0.5}});
        check(c.minimise == 2 && c.bringBack == 0, "minimise, open palm, minimise again: two");
    }
    {
        ThreeFist d; double t = 0;
        Count c = run(d, t, {{S::T, 0.5}, {S::F, 0.5}, {S::None, 0.8}, {S::T, 0.5}, {S::F, 0.5}});
        check(c.minimise == 2, "minimise, relaxed hand (unclear) a moment, minimise again: two");
    }
    std::printf(g_fail ? "\n%d failed\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
