#pragma once
// Turns 21 hand landmarks into one of six symbols.
#include <opencv2/opencv.hpp>

#include <array>
#include <vector>

// The alphabet: O open palm, F fist, P peace, I point, K ok sign. (C pinch is kept in the list for
// the measuring tools, but classify() no longer returns it: 27 Dec 2026.)
// T three fingers (index, middle, ring up) is only returned by classifyWithThree(), used by the
// redesign tools (28 Dec 2026); classify() and so the app do not see it yet.
enum class Sym { None, O, F, P, I, C, K, T, Count };
inline constexpr char kLetter[] = {'?', 'O', 'F', 'P', 'I', 'C', 'K', 'T'};
inline const char* const kSymName[] = {"", "OPEN PALM", "FIST", "PEACE", "POINT", "PINCH", "OK SIGN", "THREE"};

// Orientation-independent: a finger is "up" if its tip is farther from the wrist
// than its middle joint. Order: thumb, index, middle, ring, pinky.
std::array<int, 5> fingersUp(const std::vector<cv::Point2f>& p);

// pinchR and reach are returned for the on-screen readout.
Sym classify(const std::array<int, 5>& f, const std::vector<cv::Point2f>& p, float& pinchR, float& reach);

// classify(), plus three fingers: index, middle and ring up, little finger down (thumb either way).
// classify() returns None for that hand, so this never changes what classify() already decides.
inline Sym classifyWithThree(const std::array<int, 5>& f, const std::vector<cv::Point2f>& p, float& pinchR, float& reach) {
    const Sym s = classify(f, p, pinchR, reach);
    if (s == Sym::None && f[1] && f[2] && f[3] && !f[4]) return Sym::T;
    return s;
}
