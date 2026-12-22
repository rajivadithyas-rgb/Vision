#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "actions.h"

namespace actions {
static bool g_live = false;
void setLive(bool live) { g_live = live; }
bool isLive() { return g_live; }

static bool isExtendedKey(WORD vk) {
    switch (vk) {
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
        case VK_INSERT: case VK_DELETE: case VK_LWIN: case VK_RWIN:
            return true;
        default:
            return false;
    }
}

void keyCombo(const std::vector<unsigned short>& keys) {
    if (!g_live) return;
    std::vector<INPUT> in;
    for (WORD k : keys) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = k;
        if (isExtendedKey(k)) i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        in.push_back(i);
    }
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = *it;
        i.ki.dwFlags = KEYEVENTF_KEYUP;
        if (isExtendedKey(*it)) i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        in.push_back(i);
    }
    SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
}

void scroll(int ticks) {
    if (!g_live) return;
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(ticks * WHEEL_DELTA);
    SendInput(1, &in, sizeof(INPUT));
}

void open(const char* target) {
    if (!g_live) return;
    ShellExecuteA(nullptr, "open", target, nullptr, nullptr, SW_SHOWNORMAL);
}

void lockScreen() {
    if (!g_live) return;
    LockWorkStation();
}
void beep(int freqHz, int ms) { ::Beep((DWORD)freqHz, (DWORD)ms); }
}  // namespace actions
