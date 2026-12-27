#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gesture/sequence_engine.h"
#include "system_audio.h"

#include <algorithm>
#include <vector>

// ---------------------------------------------------------------- sending input
static void sendWheel(int ticks) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(ticks * WHEEL_DELTA);  // positive = scroll up
    SendInput(1, &in, sizeof(INPUT));
}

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

// press all keys in order, then release them in reverse
static void sendCombo(const std::vector<WORD>& keys) {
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

// ---------------------------------------------------------------- sequence engine
SequenceEngine::SequenceEngine() {
    // key(sequence, name, keys): a combo that is only sent when live
    auto key = [this](const char* seq, const char* name, std::vector<WORD> keys) {
        table_[seq] = Act{name, [this, keys] { if (live_) sendCombo(keys); }};
    };
    // 27 Dec 2026: pinch is no longer used (a loose fist was read as a pinch), and next / previous
    // track, volume up / down, show desktop and screenshot were dropped: voice does them. Pinch's
    // jobs moved to the shapes that are told apart by which fingers are up.
    // media
    key("PO", "Play / pause",     {VK_MEDIA_PLAY_PAUSE});
    // browser and windows
    key("PI", "Next tab",         {VK_CONTROL, VK_NEXT});    // Ctrl+PageDown: always the tab to the right
    key("PF", "Previous tab",     {VK_CONTROL, VK_PRIOR});   // Ctrl+PageUp: always the tab to the left
    key("PK", "Refresh",          {VK_F5});
    key("IO", "Alt+Tab",          {VK_MENU, VK_TAB});
    key("IF", "Back",             {VK_MENU, VK_LEFT});
    // system
    key("OK", "Esc",              {VK_ESCAPE});
    // open palm then fist: microphone mute on/off for every app (the fist here never disarms,
    // because a sequence is already half-entered when it starts)
    table_["OF"] = Act{"Mic mute on/off", [this] {
        if (!live_) return;
        bool muted = false;
        if (sysaudio::toggleMicMuted(muted)) say(muted ? "MIC MUTED" : "Mic on", Clock::now());
        else say("Could not change the mic", Clock::now());
    }};
    table_["OP"] = Act{"Scroll mode", [this] {
        scrollMode_ = true;
        scrollHeldPeace_ = true;  // the peace that opened scroll mode does not scroll until it is let go
        acc_ = 0.f;
    }};
    // point then peace: cursor mode (the app turns it on; the finger then steers the mouse cursor)
    table_["IP"] = Act{"Cursor mode", [this] { cursorRequest_ = true; }};
    last_ = Clock::now();
}

void SequenceEngine::update(bool hasHand, Sym raw, float scrollRate, bool live) {
    live_ = live;
    const TP now = Clock::now();
    float dt = secs(last_, now);
    last_ = now;
    dt = std::min(dt, 0.1f);

    // a symbol is "stable" when it wins 4 of the last 5 frames
    hist_.push_back(hasHand ? raw : Sym::None);
    if (hist_.size() > 5) hist_.pop_front();
    int cnt[(int)Sym::Count] = {};
    for (Sym s : hist_) ++cnt[(int)s];
    stable_ = Sym::None;
    for (int i = 1; i < (int)Sym::Count; ++i) if (cnt[i] >= 4) stable_ = (Sym)i;

    // stale half-entered sequence (1.5 s with no new symbol)
    if (!buf_.empty() && secs(lastTok_, now) > kSeqTimeoutSec) {
        buf_.clear();
        if (armed_) say("Sequence timed out", now);
    }

    holdProg_ = 0.f;
    if (stable_ != Sym::None) {
        if (stable_ != cand_) {
            cand_ = stable_;
            candSince_ = now;
            latched_ = false;
            holdDone_ = false;
            // a fist only disarms if it starts with no sequence half-entered
            holdValid_ = armed_ && !scrollMode_ && buf_.empty();
            // an OK sign that completes a sequence (P-K, O-K) must not start typing
            typeValid_ = holdValid_;
        }

        // a stable symbol held for kTokenSec becomes one token (once per hold)
        candProg_ = latched_ ? 0.f : secs(candSince_, now) / kTokenSec;
        if (!latched_ && candProg_ >= 1.f) {
            latched_ = true;
            candProg_ = 0.f;
            onToken(stable_, now);
        }

        // hold the OK sign on its own (0.3 s) to type by voice
        typing_ = armed_ && !scrollMode_ && stable_ == Sym::K && typeValid_ && secs(candSince_, now) >= kTokenSec;

        // hold-to-arm (open palm) and hold-to-disarm (fist)
        if (!holdDone_) {
            const float hp = secs(candSince_, now) / kHoldSec;
            if (!armed_ && stable_ == Sym::O) {
                holdProg_ = hp;
                holdKind_ = 1;
                if (hp >= 1.f) {
                    armed_ = true;
                    holdDone_ = true;
                    holdProg_ = 0.f;
                    buf_.clear();
                    say("ARMED", now);
                }
            } else if (armed_ && !scrollMode_ && stable_ == Sym::F && holdValid_) {
                holdProg_ = hp;
                holdKind_ = 2;
                if (hp >= 1.f) {
                    armed_ = false;
                    holdDone_ = true;
                    holdProg_ = 0.f;
                    buf_.clear();
                    say("DISARMED", now);
                }
            }
        }
    } else {
        cand_ = Sym::None;
        latched_ = false;
        holdDone_ = false;
        holdValid_ = false;
        typeValid_ = false;
        typing_ = false;
        candProg_ = 0.f;
    }

    // scroll mode: point = up, peace = down (held, continuous; the user's choice, 27 Dec 2026: they
    // scroll down a lot). Leave with an open palm. The peace that opened scroll mode (open palm then
    // peace) only scrolls after the hand has changed shape or left, or it would scroll at once.
    scrollDir_ = 0;
    if (armed_ && scrollMode_) {
        if (stable_ != Sym::P) scrollHeldPeace_ = false;
        if (stable_ == Sym::I) scrollDir_ = 1;
        else if (stable_ == Sym::P && !scrollHeldPeace_) scrollDir_ = -1;
        if (scrollDir_ != 0) {
            acc_ += scrollDir_ * scrollRate * dt;
            const int ticks = (int)acc_;
            if (ticks != 0) {
                if (live_) sendWheel(ticks);
                acc_ -= ticks;
            }
        } else {
            acc_ = 0.f;
        }
    }
}

void SequenceEngine::onToken(Sym s, TP now) {
    if (!armed_) return;  // while disarmed only the open-palm hold does anything

    // inside scroll mode the only token that matters is open palm = exit
    if (scrollMode_) {
        if (s == Sym::O) {
            scrollMode_ = false;
            buf_.clear();
            say("Scroll mode off", now);
        }
        return;
    }

    if (secs(lastTok_, now) > kSeqTimeoutSec) buf_.clear();
    // no command starts with a fist, so a lone fist is the disarm hold, not a symbol
    if (buf_.empty() && s == Sym::F) return;
    // no command starts with the OK sign either: on its own it is the typing hold
    if (buf_.empty() && s == Sym::K) return;
    lastTok_ = now;
    buf_.push_back(kLetter[(int)s]);

    auto it = table_.find(buf_);
    if (it != table_.end()) {
        say(std::string(live_ ? "" : "[dry run] ") + it->second.name, now);
        it->second.fn();
        buf_.clear();
        return;
    }
    // not a command: is it at least the start of one?
    bool prefix = false;
    for (const auto& kv : table_)
        if (kv.first.rfind(buf_, 0) == 0) prefix = true;
    if (!prefix) {
        say("Invalid sequence, cancelled", now);
        buf_.clear();
    }
}
