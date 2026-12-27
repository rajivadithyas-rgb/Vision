// type_check: does type mode put the right characters on screen when the app it types into is slow?
//
//   type_check [--slow MS] [--rounds N]
//
// Opens its own small window with a text box and types a few sentences into it with
// actions::typeText (the same function type mode uses), then reads the text box back and compares.
// --slow makes the window handle each message MS milliseconds late (default 15), like an app that
// is busy because the CPU is full. The window must be the one in front: the tool waits for that,
// and stops typing the moment another window comes to the front, so nothing is typed anywhere else.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "../src/actions.h"

static HWND g_win = nullptr, g_edit = nullptr;

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SIZE && g_edit) MoveWindow(g_edit, 0, 0, LOWORD(l), HIWORD(l), TRUE);
    if (m == WM_SETFOCUS && g_edit) SetFocus(g_edit);
    if (m == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(h, m, w, l);
}

static std::wstring editText() {
    const int n = GetWindowTextLengthW(g_edit);
    std::wstring s(n, L'\0');
    if (n) GetWindowTextW(g_edit, s.data(), n + 1);
    return s;
}

// the clipboard's text (read only), to check that typing puts the user's clipboard back
static std::wstring clipboardText() {
    std::wstring s;
    if (!OpenClipboard(nullptr)) return L"(could not open the clipboard)";
    if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = (const wchar_t*)GlobalLock(d)) { s = p; GlobalUnlock(d); }
    } else {
        s = L"(no text on the clipboard)";
    }
    CloseClipboard();
    return s;
}

static std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static bool notepadInFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    wchar_t path[MAX_PATH];
    DWORD n = MAX_PATH;
    const bool ok = QueryFullProcessImageNameW(p, 0, path, &n) != 0;
    CloseHandle(p);
    if (!ok) return false;
    std::wstring s(path, n);
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s.size() >= 11 && s.compare(s.size() - 11, 11, L"notepad.exe") == 0;
}

int main(int argc, char** argv) {
    int slowMs = 15, rounds = 2, burn = 0;
    bool notepad = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--slow" && i + 1 < argc) slowMs = std::atoi(argv[++i]);
        else if (a == "--rounds" && i + 1 < argc) rounds = std::atoi(argv[++i]);
        else if (a == "--burn" && i + 1 < argc) burn = std::atoi(argv[++i]);
        else if (a == "--notepad") notepad = true;
    }
    // --burn N: N threads spin while typing, to fill the CPU like the camera + LLM did
    std::atomic<bool> stopBurn{false};
    std::vector<std::thread> burners;
    auto startBurn = [&] {
        for (int i = 0; i < burn; ++i)
            burners.emplace_back([&] { volatile unsigned x = 0; while (!stopBurn) x = x * 1664525u + 1013904223u; });
    };
    auto endBurn = [&] { stopBurn = true; for (auto& t : burners) t.join(); burners.clear(); };
    // sentences from the user's type-mode test that came out as dots or question marks
    const std::vector<std::string> pieces = {
        "Yeah, I'm going to type something right now because you asked.",
        " And then you can check the logs.",
        " Why there's so many dots?",
        " A plus (B) = 50% of \"C\"; ok: done!",
    };
    std::string expected;
    for (int r = 0; r < rounds; ++r) for (auto& p : pieces) expected += p;

    // --notepad: type into Windows Notepad instead (the app where the dots appeared), into its own empty
    // file %TEMP%\vision_type_check.txt so no other tab is touched. Typing happens only while that file's
    // tab is in front. The text is left there to be read back with UI Automation.
    if (notepad) {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        const std::wstring stem = L"vision_type_check_" + std::to_wstring(GetTickCount64() % 1000000);  // new file each run
        const std::wstring file = std::wstring(tmp) + stem + L".txt";
        HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + file + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
        auto ourTab = [stem] {
            wchar_t title[512] = {};
            GetWindowTextW(GetForegroundWindow(), title, 512);
            return notepadInFront() && std::wstring(title).find(stem) != std::wstring::npos;
        };
        auto notepadInFront = ourTab;
        std::printf("Waiting for Notepad with %ls.txt to be in front (60 s max)...\n", stem.c_str());
        const auto t0 = std::chrono::steady_clock::now();
        while (!notepadInFront()) {
            if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(60)) { std::printf("Not run: Notepad was not in front.\n"); return 2; }
            Sleep(100);
        }
        Sleep(1500);  // let the new tab settle
        if (!notepadInFront()) { std::printf("Not run: Notepad left the front.\n"); return 2; }
        const std::wstring clipBefore = clipboardText();
        startBurn();
        actions::setLive(true);
        bool stopped = false;
        for (int r = 0; r < rounds && !stopped; ++r)
            for (auto& p : pieces) {
                if (!notepadInFront()) { stopped = true; break; }
                actions::typeText(p);
                Sleep(400);
            }
        actions::setLive(false);
        Sleep(2000);
        endBurn();
        std::printf("%s burn %d threads, %d rounds. Expected text:\n%s\n", stopped ? "STOPPED EARLY (Notepad left the front)." : "Typed into Notepad.",
                    burn, rounds, expected.c_str());
        const bool kept = clipboardText() == clipBefore;
        std::printf("clipboard put back: %s\n", kept ? "yes" : "NO");
        return stopped ? 2 : kept ? 0 : 1;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"VisionTypeCheck";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    g_win = CreateWindowW(wc.lpszClassName, L"Vision type_check - click here to start", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                          200, 200, 900, 300, nullptr, nullptr, wc.hInstance, nullptr);
    g_edit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL, 0, 0, 900, 300,
                           g_win, nullptr, wc.hInstance, nullptr);
    SetForegroundWindow(g_win);
    SetFocus(g_edit);

    const std::wstring clipBefore = clipboardText();
    std::atomic<bool> done{false}, aborted{false};
    std::thread sender([&] {
        std::printf("Waiting for the type_check window to be in front (click it if needed, 60 s max)...\n");
        const auto t0 = std::chrono::steady_clock::now();
        while (GetForegroundWindow() != g_win) {
            if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(60)) { aborted = true; done = true; return; }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        actions::setLive(true);
        for (int r = 0; r < rounds && !aborted; ++r)
            for (auto& p : pieces) {
                if (GetForegroundWindow() != g_win) { aborted = true; break; }  // never type into another window
                actions::typeText(p);
                std::this_thread::sleep_for(std::chrono::milliseconds(400));  // a short pause, like between spoken pieces
            }
        actions::setLive(false);
        done = true;
    });

    // message loop: --slow handles each message late, like a busy app
    MSG msg;
    auto lastChange = std::chrono::steady_clock::now();
    size_t lastLen = 0;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto out;
            if (slowMs > 0 && msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) Sleep(slowMs);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const size_t len = (size_t)GetWindowTextLengthW(g_edit);
        if (len != lastLen) { lastLen = len; lastChange = std::chrono::steady_clock::now(); }
        if (done && std::chrono::steady_clock::now() - lastChange > std::chrono::milliseconds(1500)) break;
        Sleep(5);
    }
out:
    sender.join();
    const bool clipKept = clipboardText() == clipBefore;
    const std::string got = toUtf8(editText());
    DestroyWindow(g_win);

    if (aborted && got.empty()) {
        std::printf("Not run: the window was not in front, so nothing was typed.\n");
        return 2;
    }
    size_t same = 0;
    for (size_t i = 0; i < std::min(got.size(), expected.size()); ++i) same += got[i] == expected[i];
    std::printf("slow: %d ms per key message, %d rounds%s\n", slowMs, rounds, aborted ? "  (stopped early: focus left the window)" : "");
    std::printf("expected %zu characters, got %zu, %zu in the right place\n", expected.size(), got.size(), same);
    std::printf("typed:    %s\n", got.c_str());
    std::printf("clipboard put back: %s\n", clipKept ? "yes" : "NO");
    const bool ok = !aborted && got == expected && clipKept;
    std::printf("%s\n", ok ? "PASS: every character arrived as sent" : "FAIL: the text box does not match what was sent");
    return ok ? 0 : 1;
}
