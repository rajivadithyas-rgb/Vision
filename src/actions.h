#pragma once
// Things Vision can do on Windows. Everything is a no-op until setLive(true),
// so you can test the whole voice pipeline without anything actually happening.
#include <string>
#include <vector>

namespace actions {
void setLive(bool live);
bool isLive();
void keyCombo(const std::vector<unsigned short>& virtualKeys);  // press all, release in reverse
void scroll(int ticks);                                         // positive = up
void open(const char* target);                                  // program name, URL or ms-settings:
void lockScreen();     // locks the PC; then quitRequested() is true, and Vision closes itself
bool quitRequested();  // the computer was locked by Vision (never in dry run)
bool setVolume(int percent);    // master volume 0-100 (also unmutes when percent > 0); false on failure
bool muteMic();                 // mutes the default microphone for every app (Vision can't hear either)
void openWith(const char* program, const std::string& args);  // e.g. firefox.exe + a URL
void openPath(const std::wstring& path);                      // a file: opens it, or runs it if it is a program
void typeText(const std::string& utf8);  // types the text into the focused window (Unicode, any layout)
void pressEnter();
void backspace(int count);
void beep(int freqHz, int ms);  // audible cue; plays even in dry-run (it is feedback, not an action)

// Gestures On / Off is run by the camera loop; "gestures on / off" and "stop" ask for it here (works in
// dry run too: then gestures show what they would do but press, move and click nothing).
void requestGestures(bool on);
int takeGesturesRequest();  // 0 nothing asked, 1 on, 2 off (then cleared)

// Type mode (redesign step 4): "start typing" turns it on, "stop typing" or "stop" off. While on, everything
// said is typed into the window in front, not run. Works in dry run too (then nothing is typed).
void setTypingMode(bool on);
bool typingMode();
}
