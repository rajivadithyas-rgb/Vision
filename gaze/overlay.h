#pragma once
// A small round marker that floats over every window: see-through, never takes the mouse or the
// keyboard, and stays out of the taskbar and Alt+Tab. Used for the head pointer's ring and for
// calibration targets. It is drawn once with smooth (anti-aliased) edges; after that, moving it
// is only a window move, so it costs almost nothing per frame. Header-only.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

class OverlayDot {
public:
    enum class Style { Ring, Target };

    OverlayDot() = default;
    OverlayDot(const OverlayDot&) = delete;
    OverlayDot& operator=(const OverlayDot&) = delete;
    ~OverlayDot() { if (hwnd_) DestroyWindow(hwnd_); }

    // size: diameter in screen pixels. color: 0xRRGGBB.
    bool create(int size, uint32_t color, Style style) {
        size_ = size;
        static bool registered = false;
        if (!registered) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"VisionOverlayDot";
            RegisterClassW(&wc);
            registered = true;
        }
        hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                L"VisionOverlayDot", L"", WS_POPUP, 0, 0, size, size, nullptr, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
        if (!hwnd_) return false;
        paint(color, style);
        return true;
    }

    // centre of the marker, in screen pixels
    void moveTo(int x, int y) {
        if (!hwnd_) return;
        SetWindowPos(hwnd_, HWND_TOPMOST, x - size_ / 2, y - size_ / 2, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | (shown_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
    void show(bool on) {
        if (!hwnd_ || on == shown_) return;
        shown_ = on;
        ShowWindow(hwnd_, on ? SW_SHOWNOACTIVATE : SW_HIDE);
    }

private:
    // per-pixel see-through image: premultiplied BGRA, coverage worked out per pixel for smooth edges
    void paint(uint32_t color, Style style) {
        const int S = size_;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = S;
        bi.bmiHeader.biHeight = -S;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(mem, bmp);
        auto* px = static_cast<uint32_t*>(bits);
        const float r = S * 0.5f, cR = (float)((color >> 16) & 255), cG = (float)((color >> 8) & 255), cB = (float)(color & 255);
        const float ring = std::max(2.f, S * 0.09f);  // line width
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const float d = std::hypot(x + 0.5f - r, y + 0.5f - r);
                auto cover = [](float v) { return std::clamp(v, 0.f, 1.f); };
                float a = 0.f, cr = cR, cg = cG, cb = cB;
                if (style == Style::Ring) {
                    // a coloured ring with a thin dark edge on both sides, so it shows on light and dark
                    const float outer = cover(r - 0.5f - d), inner = cover(d - (r - 1.f - ring));
                    const float line = outer * inner;
                    const float edge = cover(r - d) * cover(d - (r - 2.f - ring - 1.f)) - line;
                    a = line * 0.95f + std::max(0.f, edge) * 0.5f;
                    if (a > 0) { const float k = line * 0.95f / a; cr *= k; cg *= k; cb *= k; }
                } else {
                    // a filled dot with a white centre point to look at
                    a = cover(r - 0.5f - d) * 0.9f;
                    if (d < S * 0.12f) { cr = cg = cb = 255.f; a = 1.f; }
                }
                const uint32_t A = (uint32_t)(a * 255.f + 0.5f);
                const uint32_t R = (uint32_t)(cr * a), G = (uint32_t)(cg * a), B = (uint32_t)(cb * a);
                px[y * S + x] = (A << 24) | (R << 16) | (G << 8) | B;
            }
        POINT src{0, 0};
        SIZE sz{S, S};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screen, nullptr, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
    }

    HWND hwnd_ = nullptr;
    int size_ = 0;
    bool shown_ = false;
};
