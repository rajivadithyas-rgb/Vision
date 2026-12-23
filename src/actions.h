#pragma once
// Things Vision can do on Windows. Everything is a no-op until setLive(true),
// so you can test the whole voice pipeline without anything actually happening.
#include <vector>

namespace actions {
void setLive(bool live);
bool isLive();
void keyCombo(const std::vector<unsigned short>& virtualKeys);  // press all, release in reverse
void scroll(int ticks);                                         // positive = up
void open(const char* target);                                  // program name, URL or ms-settings:
void lockScreen();
bool setVolume(int percent);    // master volume 0-100 (also unmutes when percent > 0); false on failure
void beep(int freqHz, int ms);  // audible cue; plays even in dry-run (it is feedback, not an action)
}
