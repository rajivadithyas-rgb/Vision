#pragma once
// Moves the real mouse cursor at a given speed, on its own thread, about 200 times a second. The
// camera gives only ~30 frames a second; moving the cursor once per frame would look jumpy, so the
// camera loop only sets the speed and this thread moves the cursor smoothly in between.
//  - Speed 0 (or "not steering") stops the cursor at once; a speed not updated for 0.25 s also
//    stops it, so a stalled camera can never leave the cursor running.
//  - If the real mouse moves the cursor, it carries on from there.
//  - A small ring follows the cursor while cursor mode is on: grey waiting, blue steering.
// It never presses a mouse button. Header-only.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

#include "gaze/overlay.h"

class CursorMover {
public:
    enum class Look { Hidden, Waiting, Steering };

    explicit CursorMover(int ringPx) : ringPx_(ringPx) {}
    ~CursorMover() { stop(); }
    CursorMover(const CursorMover&) = delete;
    CursorMover& operator=(const CursorMover&) = delete;

    void start() {
        if (run_.exchange(true)) return;
        th_ = std::thread([this] { loop(); });
    }
    void stop() {
        if (!run_.exchange(false)) return;
        if (th_.joinable()) th_.join();
    }
    // vx, vy: screen pixels per second
    void set(float vx, float vy, Look look) {
        std::lock_guard<std::mutex> l(m_);
        vx_ = vx; vy_ = vy; look_ = look;
        stamp_ = clock::now();
    }

private:
    using clock = std::chrono::steady_clock;

    void loop() {
        timeBeginPeriod(1);
        OverlayDot grey, blue;  // made on this thread: their windows belong to it
        grey.create(ringPx_, 0x9AA0A6, OverlayDot::Style::Ring);
        blue.create(ringPx_, 0x3D9BFF, OverlayDot::Style::Ring);
        const int vx0 = GetSystemMetrics(SM_XVIRTUALSCREEN), vy0 = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int vx1 = vx0 + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1, vy1 = vy0 + GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1;
        POINT p{};
        GetCursorPos(&p);
        double x = p.x, y = p.y, cvx = 0, cvy = 0;
        POINT last = p;
        POINT ringAt{-99999, -99999};
        Look shownLook = Look::Hidden;
        auto prev = clock::now();
        while (run_) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            const auto now = clock::now();
            const double dt = std::min(0.05, std::chrono::duration<double>(now - prev).count());
            prev = now;
            float tvx, tvy;
            Look look;
            clock::time_point stamp;
            {
                std::lock_guard<std::mutex> l(m_);
                tvx = vx_; tvy = vy_; look = look_; stamp = stamp_;
            }
            if (std::chrono::duration<double>(now - stamp).count() > 0.25) { tvx = tvy = 0; }
            if (look != Look::Steering || (tvx == 0 && tvy == 0)) {
                cvx = cvy = 0;  // stop at once
            } else {
                const double k = std::min(1.0, dt / 0.05);  // ease into speed changes over ~50 ms
                cvx += (tvx - cvx) * k;
                cvy += (tvy - cvy) * k;
            }
            POINT q{};
            GetCursorPos(&q);
            if (std::abs(q.x - last.x) > 1 || std::abs(q.y - last.y) > 1) { x = q.x; y = q.y; }  // the real mouse moved it
            if (cvx != 0 || cvy != 0) {
                x = std::clamp(x + cvx * dt, (double)vx0, (double)vx1);
                y = std::clamp(y + cvy * dt, (double)vy0, (double)vy1);
                const POINT n{(LONG)std::lround(x), (LONG)std::lround(y)};
                if (n.x != q.x || n.y != q.y) SetCursorPos(n.x, n.y);
                q = n;
            }
            last = q;
            if (look != shownLook || q.x != ringAt.x || q.y != ringAt.y) {  // move the ring only when needed
                if (look == Look::Waiting) grey.moveTo(q.x, q.y);
                if (look == Look::Steering) blue.moveTo(q.x, q.y);
                grey.show(look == Look::Waiting);
                blue.show(look == Look::Steering);
                shownLook = look;
                ringAt = q;
            }
            Sleep(4);
        }
        grey.show(false);
        blue.show(false);
        timeEndPeriod(1);
    }

    int ringPx_;
    std::atomic<bool> run_{false};
    std::thread th_;
    std::mutex m_;
    float vx_ = 0, vy_ = 0;
    Look look_ = Look::Hidden;
    clock::time_point stamp_ = clock::now();
};
