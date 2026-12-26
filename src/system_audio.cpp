#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include <functional>

#include "system_audio.h"

namespace sysaudio {

// Runs fn on the volume control of the default speakers (eRender) or microphone (eCapture).
static bool withEndpoint(EDataFlow flow, const std::function<bool(IAudioEndpointVolume*)>& fn) {
    // COM is needed for the audio API; S_FALSE / RPC_E_CHANGED_MODE mean it is already set up
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = false;
    IMMDeviceEnumerator* devices = nullptr;
    IMMDevice* device = nullptr;
    IAudioEndpointVolume* volume = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), (void**)&devices)) &&
        SUCCEEDED(devices->GetDefaultAudioEndpoint(flow, eConsole, &device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)&volume)))
        ok = fn(volume);
    if (volume) volume->Release();
    if (device) device->Release();
    if (devices) devices->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    return ok;
}

bool setSpeakerVolume(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return withEndpoint(eRender, [percent](IAudioEndpointVolume* v) {
        if (FAILED(v->SetMasterVolumeLevelScalar(percent / 100.f, nullptr))) return false;
        if (percent > 0) v->SetMute(FALSE, nullptr);
        return true;
    });
}

bool speakerVolume(int& percent, bool& muted) {
    return withEndpoint(eRender, [&](IAudioEndpointVolume* v) {
        float level = 0.f;
        BOOL m = FALSE;
        if (FAILED(v->GetMasterVolumeLevelScalar(&level)) || FAILED(v->GetMute(&m))) return false;
        percent = (int)(level * 100.f + 0.5f);
        muted = m != FALSE;
        return true;
    });
}

bool setMicMuted(bool muted) {
    return withEndpoint(eCapture, [muted](IAudioEndpointVolume* v) {
        return SUCCEEDED(v->SetMute(muted ? TRUE : FALSE, nullptr));
    });
}

bool micMuted(bool& muted) {
    return withEndpoint(eCapture, [&muted](IAudioEndpointVolume* v) {
        BOOL m = FALSE;
        if (FAILED(v->GetMute(&m))) return false;
        muted = m != FALSE;
        return true;
    });
}

bool toggleMicMuted(bool& nowMuted) {
    return withEndpoint(eCapture, [&nowMuted](IAudioEndpointVolume* v) {
        BOOL m = FALSE;
        if (FAILED(v->GetMute(&m))) return false;
        if (FAILED(v->SetMute(m ? FALSE : TRUE, nullptr))) return false;
        nowMuted = !m;
        return true;
    });
}

// ---------------------------------------------------------------- OutputMeter
OutputMeter::OutputMeter() {
    comInit_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    open();
}

OutputMeter::~OutputMeter() {
    close();
    if (comInit_) CoUninitialize();
}

bool OutputMeter::open() {
    close();
    IMMDeviceEnumerator* devices = nullptr;
    IMMDevice* device = nullptr;
    IAudioMeterInformation* meter = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), (void**)&devices)) &&
        SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
        device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)&meter);
    if (device) device->Release();
    if (devices) devices->Release();
    meter_ = meter;
    return meter_ != nullptr;
}

void OutputMeter::close() {
    if (meter_) static_cast<IAudioMeterInformation*>(meter_)->Release();
    meter_ = nullptr;
}

float OutputMeter::peak() {
    // the default output can change silently (headset plugged in): reconnect every ~5 s at 20 ms calls
    if (++calls_ % 250 == 0) open();
    float p = 0.f;
    if (meter_ && SUCCEEDED(static_cast<IAudioMeterInformation*>(meter_)->GetPeakValue(&p))) {
        failures_ = 0;
        return p;
    }
    // device unplugged or switched (headset in/out): try again now and then
    if (++failures_ % 50 == 1) open();
    return -1.f;
}

}  // namespace sysaudio
