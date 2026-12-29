#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "system_audio.h"

#include "actions.h"

namespace actions {
static bool g_live = false;
void setLive(bool live) { g_live = live; }
bool isLive() { return g_live; }
// set once the computer was really locked (not in dry run): the app sees it and closes itself
static std::atomic<bool> g_quit{false};
bool quitRequested() { return g_quit; }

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
    if (LockWorkStation()) g_quit = true;  // Vision closes after a lock (the user's choice, 29 Dec 2026)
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
// Fallback when the clipboard cannot be used: characters the keyboard layout can make go as real key
// presses (with Shift where needed), others as Unicode "packet" keys one at a time. In a busy app this
// can still lose Shift ("i'm", "dots/"), which is why pasting comes first.
static void typeByKeys(const std::wstring& w) {
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
    std::vector<INPUT> in;
    auto key = [&](WORD vk, bool up) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = vk;
        i.ki.wScan = (WORD)MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout);
        i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        in.push_back(i);
    };
    auto flush = [&] {
        if (!in.empty()) SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
        in.clear();
    };
    for (wchar_t c : w) {
        const SHORT r = (c == L'\n' || c == L'\r' || c == L'\t') ? (SHORT)-1 : VkKeyScanExW(c, layout);
        const WORD vk = LOBYTE(r);
        const BYTE mods = HIBYTE(r);  // 1 = Shift, 2 = Ctrl, 4 = Alt, ...
        if (r != -1 && vk != 0 && (mods & 0xFE) == 0) {
            bool shift = (mods & 1) != 0;
            if (caps && vk >= 'A' && vk <= 'Z') shift = !shift;  // Caps Lock flips letters
            if (shift) key(VK_SHIFT, false);
            key(vk, false);
            key(vk, true);
            if (shift) key(VK_SHIFT, true);
        } else {
            flush();
            INPUT d{};
            d.type = INPUT_KEYBOARD;
            d.ki.wScan = (WORD)c;
            d.ki.dwFlags = KEYEVENTF_UNICODE;
            INPUT u = d;
            u.ki.dwFlags |= KEYEVENTF_KEYUP;
            INPUT two[2] = {d, u};
            SendInput(2, two, sizeof(INPUT));
            Sleep(5);
        }
    }
    flush();
}

// ---- typing by pasting
// Each piece is put on the clipboard and pasted with Ctrl+V. Sending key presses went wrong in a busy
// app: Windows 11 Notepad with the CPU full turned "so many dots?" into "?????????????" (Unicode keys)
// or lost Shift (real keys), see type_check --notepad --burn 14. A paste arrives in one go.
//   - The text is offered "on request" (delayed rendering): Windows asks Vision for it at the moment
//     the app pastes. So Vision knows the paste happened, holds Ctrl until then (a busy app may check
//     Ctrl late), and only then puts the user's own clipboard back.
//   - The piece is marked to stay out of clipboard history (Win+V) and cloud clipboard.
//   - If someone else changes the clipboard in the meantime, it is not overwritten.
namespace {
struct PasteState {
    std::wstring text;
    bool rendered = false;
};
thread_local PasteState* g_paste = nullptr;

LRESULT CALLBACK pasteWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_RENDERFORMAT && g_paste && w == CF_UNICODETEXT) {
        const SIZE_T bytes = (g_paste->text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            memcpy(GlobalLock(mem), g_paste->text.c_str(), bytes);
            GlobalUnlock(mem);
            if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
        }
        // a clipboard tool reading it is not the paste: only count the app in front
        DWORD opener = 0, front = 0;
        GetWindowThreadProcessId(GetOpenClipboardWindow(), &opener);
        GetWindowThreadProcessId(GetForegroundWindow(), &front);
        if (opener == front || opener == 0) g_paste->rendered = true;
        return 0;
    }
    if (m == WM_RENDERALLFORMATS) return 0;  // leaving: nothing to keep
    return DefWindowProcW(h, m, w, l);
}

bool openClipboard(HWND h) {
    for (int i = 0; i < 50; ++i) {  // another program may have it open for a moment
        if (OpenClipboard(h)) return true;
        Sleep(10);
    }
    return false;
}

// formats whose data is a plain memory block (GDI handles such as CF_BITMAP are made again by Windows)
bool isMemoryFormat(UINT f) {
    switch (f) {
        case CF_BITMAP: case CF_METAFILEPICT: case CF_PALETTE: case CF_ENHMETAFILE:
        case CF_OWNERDISPLAY: case CF_DSPBITMAP: case CF_DSPMETAFILEPICT: case CF_DSPENHMETAFILE:
            return false;
        default:
            return !(f >= CF_GDIOBJFIRST && f <= CF_GDIOBJLAST);
    }
}

void setDword(UINT format, DWORD v) {
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD))) {
        *(DWORD*)GlobalLock(mem) = v;
        GlobalUnlock(mem);
        if (!SetClipboardData(format, mem)) GlobalFree(mem);
    }
}

void sendKey(WORD vk, bool up) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    i.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &i, sizeof(INPUT));
}
}  // namespace

static bool typeByPaste(const std::wstring& w) {
    static const wchar_t* kClass = L"VisionPaste";
    static bool registered = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = pasteWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        return RegisterClassW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }();
    if (!registered) return false;
    HWND h = CreateWindowW(kClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!h) return false;
    PasteState st;
    st.text = w;
    g_paste = &st;

    // 1. keep a copy of what is on the clipboard now
    std::vector<std::pair<UINT, std::vector<char>>> saved;
    if (!openClipboard(h)) { g_paste = nullptr; DestroyWindow(h); return false; }
    for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f)) {
        if (!isMemoryFormat(f)) continue;
        HANDLE d = GetClipboardData(f);
        if (!d) continue;
        const SIZE_T n = GlobalSize(d);
        const void* p = n ? GlobalLock(d) : nullptr;
        if (!p) continue;
        saved.emplace_back(f, std::vector<char>((const char*)p, (const char*)p + n));
        GlobalUnlock(d);
    }
    // 2. offer the piece on request, marked to stay out of clipboard history
    EmptyClipboard();
    SetClipboardData(CF_UNICODETEXT, nullptr);
    setDword(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), 0);
    setDword(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"), 0);
    setDword(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"), 0);
    CloseClipboard();
    const DWORD ours = GetClipboardSequenceNumber();

    // 3. Ctrl+V, holding Ctrl until the app has asked for the text (at most 3 s)
    sendKey(VK_CONTROL, false);
    sendKey('V', false);
    sendKey('V', true);
    const ULONGLONG t0 = GetTickCount64();
    MSG msg;
    while (!st.rendered && GetTickCount64() - t0 < 3000) {
        while (PeekMessageW(&msg, h, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!st.rendered) MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    }
    sendKey(VK_CONTROL, true);
    const bool pasted = st.rendered;

    // 4. put the user's clipboard back, unless something else has replaced ours meanwhile
    Sleep(pasted ? 150 : 0);  // the app is still reading the text
    if (GetClipboardSequenceNumber() == ours && openClipboard(h)) {
        EmptyClipboard();
        for (auto& [f, bytes] : saved) {
            if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes.size())) {
                memcpy(GlobalLock(mem), bytes.data(), bytes.size());
                GlobalUnlock(mem);
                if (!SetClipboardData(f, mem)) GlobalFree(mem);
            }
        }
        CloseClipboard();
    }
    g_paste = nullptr;
    DestroyWindow(h);
    return pasted;
}

void typeText(const std::string& utf8) {
    if (!g_live || utf8.empty()) return;
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), w.data(), n);
    if (!typeByPaste(w)) typeByKeys(w);
}


void pressEnter() { keyCombo({VK_RETURN}); }

void backspace(int count) {
    for (int i = 0; i < count; ++i) keyCombo({VK_BACK});
}
}  // namespace actions

#include <atomic>
namespace actions {
static std::atomic<int> g_gesturesRequest{0};
void requestGestures(bool on) { g_gesturesRequest = on ? 1 : 2; }
int takeGesturesRequest() { return g_gesturesRequest.exchange(0); }
static std::atomic<bool> g_typing{false};
void setTypingMode(bool on) { g_typing = on; }
bool typingMode() { return g_typing; }
}  // namespace actions
