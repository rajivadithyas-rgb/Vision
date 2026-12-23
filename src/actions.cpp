#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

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
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    // COM is needed for the audio API; S_FALSE / RPC_E_CHANGED_MODE mean it is already set up
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = false;
    IMMDeviceEnumerator* devices = nullptr;
    IMMDevice* speakers = nullptr;
    IAudioEndpointVolume* volume = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), (void**)&devices)) &&
        SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &speakers)) &&
        SUCCEEDED(speakers->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)&volume))) {
        // the "scalar" level is the same number the Windows volume slider shows
        ok = SUCCEEDED(volume->SetMasterVolumeLevelScalar(percent / 100.f, nullptr));
        if (ok && percent > 0) volume->SetMute(FALSE, nullptr);
    }
    if (volume) volume->Release();
    if (speakers) speakers->Release();
    if (devices) devices->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    return ok;
}

void beep(int freqHz, int ms) { ::Beep((DWORD)freqHz, (DWORD)ms); }
}  // namespace actions
