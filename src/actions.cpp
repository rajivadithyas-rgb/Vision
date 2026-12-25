#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "system_audio.h"

#include "actions.h"

namespace actions {
static bool g_live = false;
void setLive(bool live) { g_live = live; }
bool isLive() { return g_live; }

static bool isExtendedKey(WORD vk) {
    switch (vk) {
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
        case VK_INSERT: case VK_DELETE: case VK_LWIN: case VK_RWIN: case VK_SNAPSHOT:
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
        i.ki.wScan = (WORD)MapVirtualKeyW(k, MAPVK_VK_TO_VSC);  // some apps read the scan code, not the key code
        if (isExtendedKey(k)) i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        in.push_back(i);
    }
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = *it;
        i.ki.wScan = (WORD)MapVirtualKeyW(*it, MAPVK_VK_TO_VSC);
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

bool setVolume(int percent) {
    if (!g_live) return true;
    return sysaudio::setSpeakerVolume(percent);
}

bool muteMic() {
    if (!g_live) return true;
    return sysaudio::setMicMuted(true);
}

void openWith(const char* program, const std::string& args) {
    if (!g_live) return;
    ShellExecuteA(nullptr, "open", program, args.c_str(), nullptr, SW_SHOWNORMAL);
}

void openPath(const std::wstring& path) {
    if (!g_live) return;
    // the file's own folder as working directory, so programs and scripts find their files
    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring dir = slash == std::wstring::npos ? L"" : path.substr(0, slash);
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, dir.empty() ? nullptr : dir.c_str(), SW_SHOWNORMAL);
}

void beep(int freqHz, int ms) { ::Beep((DWORD)freqHz, (DWORD)ms); }
}  // namespace actions

namespace actions {
void typeText(const std::string& utf8) {
    if (!g_live || utf8.empty()) return;
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), w.data(), n);
    std::vector<INPUT> in;
    for (wchar_t c : w) {  // each UTF-16 unit as a Unicode "key", down then up
        INPUT d{};
        d.type = INPUT_KEYBOARD;
        d.ki.wScan = (WORD)c;
        d.ki.dwFlags = KEYEVENTF_UNICODE;
        INPUT u = d;
        u.ki.dwFlags |= KEYEVENTF_KEYUP;
        in.push_back(d);
        in.push_back(u);
    }
    SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
}

void pressEnter() { keyCombo({VK_RETURN}); }

void backspace(int count) {
    for (int i = 0; i < count; ++i) keyCombo({VK_BACK});
}
}  // namespace actions

#include <atomic>
namespace actions {
static std::atomic<int> g_cursorRequest{0};
void requestCursorMode(bool on) { g_cursorRequest = on ? 1 : 2; }
int takeCursorRequest() { return g_cursorRequest.exchange(0); }
}  // namespace actions
