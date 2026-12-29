#pragma once
// Windows speaker volume and microphone mute (Core Audio). Shared by the voice and gesture sides.
// These act immediately: callers decide whether they are live or in dry run.

namespace sysaudio {
bool setSpeakerVolume(int percent);  // 0-100, the number the Windows volume slider shows; unmutes if > 0
bool speakerVolume(int& percent, bool& muted);  // what the Windows volume slider shows now; false if unreadable
bool setMicMuted(bool muted);        // default recording device, for every app
bool micMuted(bool& muted);          // false if the state could not be read
bool toggleMicMuted(bool& nowMuted); // flips it; nowMuted receives the new state

// How loud the PC's own output is right now (0..1 peak, all apps mixed): used to tell whether the
// microphone may be hearing the speakers. Create, use and destroy it on one thread.
class OutputMeter {
public:
    OutputMeter();
    ~OutputMeter();
    OutputMeter(const OutputMeter&) = delete;
    OutputMeter& operator=(const OutputMeter&) = delete;
    float peak();  // -1 if it can't be read (e.g. no output device); reconnects after a device change

private:
    bool open();
    void close();
    void* meter_ = nullptr;  // IAudioMeterInformation*
    bool comInit_ = false;
    int failures_ = 0, calls_ = 0;
};
}
