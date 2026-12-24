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
#include <string>
#include <vector>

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
        registerClass();
        hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                L"VisionOverlayDot", L"", WS_POPUP, 0, 0, size, size, nullptr, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
        if (!hwnd_) return false;
        paint(color, style);
        return true;
    }

    static void registerClass() {
        static bool registered = false;
        if (registered) return;
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VisionOverlayDot";
        RegisterClassW(&wc);
        registered = true;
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

// A see-through, click-through picture of any size over every window: the highlight around the
// picked button (a rounded outline) and the number badges. Same window style as OverlayDot.
class OverlayShape {
public:
    OverlayShape() = default;
    OverlayShape(const OverlayShape&) = delete;
    OverlayShape& operator=(const OverlayShape&) = delete;
    ~OverlayShape() { if (hwnd_) DestroyWindow(hwnd_); }

    bool create() {
        OverlayDot::registerClass();
        hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                L"VisionOverlayDot", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        return hwnd_ != nullptr;
    }

    // a rounded outline drawn just outside r (screen pixels); redrawn only when the size changes
    void outline(const RECT& r, uint32_t color, int width) {
        const int pad = width + 2;
        const int W = r.right - r.left + 2 * pad, H = r.bottom - r.top + 2 * pad;
        if (W != w_ || H != h_ || kind_ != 1) {
            std::vector<uint32_t> px((size_t)W * H);
            const float rad = std::min(10.f, std::min(W, H) * 0.3f);
            const float cR = (float)((color >> 16) & 255), cG = (float)((color >> 8) & 255), cB = (float)(color & 255);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    // distance to the edge of a rounded rectangle, inside negative
                    const float qx = std::max(std::abs(x + 0.5f - W * 0.5f) - (W * 0.5f - rad), 0.f);
                    const float qy = std::max(std::abs(y + 0.5f - H * 0.5f) - (H * 0.5f - rad), 0.f);
                    const float d = std::hypot(qx, qy) - rad;  // 0 at the outer edge
                    const float a = std::clamp(-d, 0.f, 1.f) * std::clamp(d + width, 0.f, 1.f) * 0.95f;
                    px[(size_t)y * W + x] = pack(cR, cG, cB, a);
                }
            set(px, W, H);
            kind_ = 1;
        }
        place(r.left - pad, r.top - pad);
    }

    // a round badge with a number, centred on (cx, cy)
    void badge(int number, int cx, int cy, int size, uint32_t color) {
        if (number != num_ || size != w_ || kind_ != 2) {
            const int S = size;
            // the digit, drawn white on black by GDI; its brightness becomes the text's coverage
            std::vector<uint32_t> mask = textMask(std::to_wstring(number), S);
            std::vector<uint32_t> px((size_t)S * S);
            const float r = S * 0.5f, cR = (float)((color >> 16) & 255), cG = (float)((color >> 8) & 255), cB = (float)(color & 255);
            for (int y = 0; y < S; ++y)
                for (int x = 0; x < S; ++x) {
                    const float d = std::hypot(x + 0.5f - r, y + 0.5f - r);
                    const float a = std::clamp(r - 0.5f - d, 0.f, 1.f);
                    const float t = (mask[(size_t)y * S + x] & 255) / 255.f;
                    px[(size_t)y * S + x] = pack(cR + (255 - cR) * t, cG + (255 - cG) * t, cB + (255 - cB) * t, a);
                }
            set(px, S, S);
            kind_ = 2;
            num_ = number;
        }
        place(cx - size / 2, cy - size / 2);
    }

    void show(bool on) {
        if (!hwnd_ || on == shown_) return;
        shown_ = on;
        ShowWindow(hwnd_, on ? SW_SHOWNOACTIVATE : SW_HIDE);
    }

private:
    static uint32_t pack(float r, float g, float b, float a) {  // premultiplied BGRA
        const uint32_t A = (uint32_t)(a * 255.f + 0.5f);
        return (A << 24) | ((uint32_t)(r * a) << 16) | ((uint32_t)(g * a) << 8) | (uint32_t)(b * a);
    }
    static std::vector<uint32_t> textMask(const std::wstring& s, int S) {
        std::vector<uint32_t> out((size_t)S * S, 0);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = S;
        bi.bmiHeader.biHeight = -S;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC mem = CreateCompatibleDC(nullptr);
        HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(mem, bmp);
        HFONT f = CreateFontW(-(int)(S * 0.62f), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        HGDIOBJ oldF = SelectObject(mem, f);
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(255, 255, 255));
        RECT rc{0, 0, S, S};
        DrawTextW(mem, s.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        GdiFlush();
        std::memcpy(out.data(), bits, out.size() * 4);
        SelectObject(mem, oldF);
        DeleteObject(f);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        return out;
    }
    void set(const std::vector<uint32_t>& px, int W, int H) {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(mem, bmp);
        std::memcpy(bits, px.data(), px.size() * 4);
        POINT src{0, 0};
        SIZE sz{W, H};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screen, nullptr, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        w_ = W;
        h_ = H;
    }
    void place(int x, int y) {
        SetWindowPos(hwnd_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | (shown_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }

    HWND hwnd_ = nullptr;
    int w_ = 0, h_ = 0, kind_ = 0, num_ = -1;
    bool shown_ = false;
};
