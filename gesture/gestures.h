#pragma once
// Turns 21 hand landmarks into one of six symbols.
#include <opencv2/opencv.hpp>

#include <array>
#include <vector>

// The alphabet: O open palm, F fist, P peace, I point, K ok sign. (C pinch is kept in the list for
// the measuring tools, but classify() no longer returns it: 27 Dec 2026.)
enum class Sym { None, O, F, P, I, C, K, Count };
inline constexpr char kLetter[] = {'?', 'O', 'F', 'P', 'I', 'C', 'K'};
inline const char* const kSymName[] = {"", "OPEN PALM", "FIST", "PEACE", "POINT", "PINCH", "OK SIGN"};

// Orientation-independent: a finger is "up" if its tip is farther from the wrist
// than its middle joint. Order: thumb, index, middle, ring, pinky.
std::array<int, 5> fingersUp(const std::vector<cv::Point2f>& p);

// pinchR and reach are returned for the on-screen readout.
Sym classify(const std::array<int, 5>& f, const std::vector<cv::Point2f>& p, float& pinchR, float& reach);
