#include "tts.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sapi.h>

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

class WindowsSpeaker : public Speaker {
public:
    WindowsSpeaker(ISpVoice* v, bool comInit) : voice_(v), comInit_(comInit) {}
    ~WindowsSpeaker() override {
        if (voice_) voice_->Release();
        if (comInit_) CoUninitialize();
    }
    void say(const std::string& text) override {
        if (!voice_ || text.empty()) return;
        // SPF_IS_NOT_XML: file names like "<draft>.txt" are read as text, not as SAPI markup
        voice_->Speak(widen(text).c_str(), SPF_DEFAULT | SPF_IS_NOT_XML, nullptr);  // blocks until done
    }

private:
    ISpVoice* voice_;
    bool comInit_;
};

}  // namespace

std::unique_ptr<Speaker> makeWindowsSpeaker(std::string& error) {
    // Single-threaded COM: what ShellExecute (opening apps, files, sites) prefers on this same thread.
    // The volume, mic and file-search code then sees "already set up" and works the same.
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool comInit = SUCCEEDED(hr);  // RPC_E_CHANGED_MODE: COM already set up on this thread, fine
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, (void**)&voice)) || !voice) {
        error = "Windows speech (SAPI) is not available; using beeps only.";
        if (comInit) CoUninitialize();
        return nullptr;
    }
    // Faster than normal (range -10..10): replies should be quick. Measured on this laptop: about
    // 0.4 s before the first word (the sound device opening), then the words, then ~0.1 s.
    voice->SetRate(2);
    return std::make_unique<WindowsSpeaker>(voice, comInit);
}
