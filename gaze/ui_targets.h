#pragma once
// What can be clicked near a point on the screen: Windows UI Automation (the accessibility layer
// screen readers use) lists the buttons, links, tabs, menu items, list items and boxes of the
// window under the point, with their positions. Listing a big window (a web page) can take a
// while, so it runs on its own thread and refreshes about twice a second, or at once when the
// point moves to another window; pointing never waits for it. Header-only.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>  // COM, which WIN32_LEAN_AND_MEAN leaves out
#include <UIAutomation.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct UiTarget {
    RECT r;              // screen pixels
    std::wstring name;   // what it says (shown live, never saved)
    CONTROLTYPEID type;
};

inline const char* controlTypeName(CONTROLTYPEID t) {
    switch (t) {
        case UIA_ButtonControlTypeId: return "button";
        case UIA_HyperlinkControlTypeId: return "link";
        case UIA_TabItemControlTypeId: return "tab";
        case UIA_MenuItemControlTypeId: return "menu item";
        case UIA_ListItemControlTypeId: return "list item";
        case UIA_CheckBoxControlTypeId: return "checkbox";
        case UIA_RadioButtonControlTypeId: return "radio button";
        case UIA_TreeItemControlTypeId: return "tree item";
        case UIA_SplitButtonControlTypeId: return "split button";
        case UIA_ComboBoxControlTypeId: return "drop-down";
        case UIA_DataItemControlTypeId: return "item";
        case UIA_EditControlTypeId: return "text box";
        default: return "other";
    }
}

// the program a window belongs to, e.g. "firefox.exe"
inline std::string processName(HWND w) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return "?";
    wchar_t path[MAX_PATH];
    DWORD n = MAX_PATH;
    std::string out = "?";
    if (QueryFullProcessImageNameW(h, 0, path, &n)) {
        std::wstring p(path, n);
        const size_t slash = p.find_last_of(L"\\/");
        if (slash != std::wstring::npos) p = p.substr(slash + 1);
        out.assign(p.begin(), p.end());  // exe names are plain ASCII in practice
    }
    CloseHandle(h);
    return out;
}

class UiScanner {
public:
    struct Snapshot {
        std::vector<UiTarget> targets;
        HWND window = nullptr;
        double scanMs = 0;  // how long the last listing took
        int scans = 0;      // listings so far
    };

    ~UiScanner() { stop(); }
    void start(double intervalSec = 0.5) {
        if (run_) return;
        run_ = true;
        th_ = std::thread([this, intervalSec] { loop(intervalSec); });
    }
    void stop() {
        run_ = false;
        if (th_.joinable()) th_.join();
    }
    void setPoint(int x, int y) { px_ = x; py_ = y; }
    Snapshot latest() {
        std::lock_guard<std::mutex> g(m_);
        return snap_;
    }

    // the top window under a point, or none if it is one of ours (the camera view, the markers)
    static HWND windowUnder(POINT p) {
        HWND h = WindowFromPoint(p);
        if (!h) return nullptr;
        h = GetAncestor(h, GA_ROOT);
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        return pid == GetCurrentProcessId() ? nullptr : h;
    }

    // Lists the clickable things in one window. Call from a thread that has COM started.
    struct Lister {
        IUIAutomation* a = nullptr;
        IUIAutomationCondition* cond = nullptr;
        IUIAutomationCacheRequest* cache = nullptr;
        bool init() {
            if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&a)))) return false;
            const CONTROLTYPEID types[] = {UIA_ButtonControlTypeId,   UIA_HyperlinkControlTypeId, UIA_TabItemControlTypeId,
                                           UIA_MenuItemControlTypeId, UIA_ListItemControlTypeId,  UIA_CheckBoxControlTypeId,
                                           UIA_RadioButtonControlTypeId, UIA_TreeItemControlTypeId, UIA_SplitButtonControlTypeId,
                                           UIA_ComboBoxControlTypeId, UIA_DataItemControlTypeId};
            std::vector<IUIAutomationCondition*> cs;
            for (CONTROLTYPEID t : types) {
                VARIANT v;
                v.vt = VT_I4;
                v.lVal = t;
                IUIAutomationCondition* c = nullptr;
                if (SUCCEEDED(a->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &c))) cs.push_back(c);
            }
            IUIAutomationCondition *anyType = nullptr, *onScreen = nullptr, *enabled = nullptr, *both = nullptr;
            a->CreateOrConditionFromNativeArray(cs.data(), (int)cs.size(), &anyType);
            for (auto* c : cs) c->Release();
            VARIANT b;
            b.vt = VT_BOOL;
            b.boolVal = VARIANT_FALSE;
            a->CreatePropertyCondition(UIA_IsOffscreenPropertyId, b, &onScreen);
            b.boolVal = VARIANT_TRUE;
            a->CreatePropertyCondition(UIA_IsEnabledPropertyId, b, &enabled);
            if (!anyType || !onScreen || !enabled) return false;
            a->CreateAndCondition(anyType, onScreen, &both);
            a->CreateAndCondition(both, enabled, &cond);
            anyType->Release(); onScreen->Release(); enabled->Release(); both->Release();
            a->CreateCacheRequest(&cache);
            if (!cond || !cache) return false;
            cache->AddProperty(UIA_BoundingRectanglePropertyId);
            cache->AddProperty(UIA_NamePropertyId);
            cache->AddProperty(UIA_ControlTypePropertyId);
            return true;
        }
        ~Lister() {
            if (cache) cache->Release();
            if (cond) cond->Release();
            if (a) a->Release();
        }
        bool list(HWND w, std::vector<UiTarget>& out) const {
            out.clear();
            RECT wr;
            if (!a || !GetWindowRect(w, &wr)) return false;
            const double winArea = std::max(1.0, (double)(wr.right - wr.left) * (wr.bottom - wr.top));
            IUIAutomationElement* root = nullptr;
            if (FAILED(a->ElementFromHandle(w, &root)) || !root) return false;
            IUIAutomationElementArray* arr = nullptr;
            const HRESULT hr = root->FindAllBuildCache(TreeScope_Descendants, cond, cache, &arr);
            root->Release();
            if (FAILED(hr) || !arr) return false;
            int n = 0;
            arr->get_Length(&n);
            for (int i = 0; i < n; ++i) {
                IUIAutomationElement* e = nullptr;
                if (FAILED(arr->GetElement(i, &e)) || !e) continue;
                UiTarget t{};
                e->get_CachedBoundingRectangle(&t.r);
                e->get_CachedControlType(&t.type);
                BSTR name = nullptr;
                if (SUCCEEDED(e->get_CachedName(&name)) && name) { t.name = name; SysFreeString(name); }
                e->Release();
                // clip to the window; drop empty ones and huge ones (whole panels, not something to click)
                RECT c;
                if (!IntersectRect(&c, &t.r, &wr)) continue;
                const int cw = c.right - c.left, ch = c.bottom - c.top;
                if (cw < 4 || ch < 4 || (double)cw * ch > 0.4 * winArea) continue;
                t.r = c;
                out.push_back(std::move(t));
            }
            arr->Release();
            return true;
        }
    };

private:
    void loop(double interval) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Lister lister;
            const bool ok = lister.init();
            HWND last = nullptr;
            auto lastScan = std::chrono::steady_clock::now() - std::chrono::hours(1);
            std::vector<UiTarget> found;
            while (run_ && ok) {
                const HWND w = windowUnder(POINT{px_.load(), py_.load()});
                const auto now = std::chrono::steady_clock::now();
                const double since = std::chrono::duration<double>(now - lastScan).count();
                if (w && (w != last || since >= interval)) {
                    const auto t0 = std::chrono::steady_clock::now();
                    lister.list(w, found);
                    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                    {
                        std::lock_guard<std::mutex> g(m_);
                        snap_.targets = found;
                        snap_.window = w;
                        snap_.scanMs = ms;
                        ++snap_.scans;
                    }
                    last = w;
                    lastScan = std::chrono::steady_clock::now();
                } else if (!w && last) {
                    std::lock_guard<std::mutex> g(m_);
                    snap_.targets.clear();
                    snap_.window = nullptr;
                    last = nullptr;
                }
                Sleep(30);
            }
        }
        CoUninitialize();
    }

    std::atomic<bool> run_{false};
    std::atomic<int> px_{0}, py_{0};
    std::thread th_;
    std::mutex m_;
    Snapshot snap_;
};
