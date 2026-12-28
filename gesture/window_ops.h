#pragma once
// Minimise and bring back windows (redesign step 3). Vision remembers the windows it minimised,
// newest first (the user's choice, 28 Dec 2026): bring back restores the newest one that is still
// minimised, maximised and in front; with none left, it maximises the window in front.
// The desktop and the taskbar are never minimised or maximised. Header-only.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

class WindowStack {
public:
    // Minimises the window in front. Returns its title (ASCII, shortened), or "" if there was none.
    std::string minimise() {
        const HWND h = front();
        if (!h) return {};
        ShowWindowAsync(h, SW_MINIMIZE);  // async: a hung app cannot stall the camera loop
        stack_.erase(std::remove(stack_.begin(), stack_.end(), h), stack_.end());
        stack_.push_back(h);
        if (stack_.size() > 20) stack_.erase(stack_.begin());
        return title(h);
    }

    // Brings back the newest window Vision minimised that is still minimised; restored is then true.
    // Otherwise maximises the window in front (restored false). Returns the title, "" if nothing.
    std::string bringBack(bool& restored) {
        restored = false;
        while (!stack_.empty()) {
            const HWND h = stack_.back();
            stack_.pop_back();
            if (!IsWindow(h) || !IsIconic(h)) continue;  // closed, or brought back by hand meanwhile
            ShowWindowAsync(h, SW_MAXIMIZE);
            activate(h);
            restored = true;
            return title(h);
        }
        const HWND h = front();
        if (!h) return {};
        ShowWindowAsync(h, SW_MAXIMIZE);
        return title(h);
    }

private:
    static bool isShell(HWND h) {
        char cls[64] = {};
        GetClassNameA(h, cls, sizeof cls);
        for (const char* s : {"Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"})
            if (std::strcmp(cls, s) == 0) return true;
        return false;
    }
    static HWND front() {
        HWND h = GetForegroundWindow();
        if (h) h = GetAncestor(h, GA_ROOT);
        if (!h || !IsWindowVisible(h) || isShell(h)) return nullptr;
        return h;
    }
    // Windows lets only the app in front give the focus away; joining its input queue for a moment
    // makes ours count as that app, so the window brought back really comes to the front.
    static void activate(HWND h) {
        const HWND fg = GetForegroundWindow();
        const DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0, me = GetCurrentThreadId();
        const bool joined = fgThread && fgThread != me && AttachThreadInput(me, fgThread, TRUE);
        SetForegroundWindow(h);
        BringWindowToTop(h);
        if (joined) AttachThreadInput(me, fgThread, FALSE);
    }
    static std::string title(HWND h) {
        wchar_t w[128] = {};
        GetWindowTextW(h, w, 128);
        std::string s;
        for (const wchar_t* p = w; *p && s.size() < 28; ++p) s += (*p >= 32 && *p < 127) ? (char)*p : '?';
        return s.empty() ? std::string("window") : s;
    }

    std::vector<HWND> stack_;  // oldest first
};
