#pragma once
// Spoken replies. Vision speaks only short confirmations and errors ("Lock computer?",
// "Didn't catch that"). The interface lets another engine (for example Piper) replace the
// Windows voice later without touching the rest of the code.
#include <memory>
#include <string>

class Speaker {
public:
    virtual ~Speaker() = default;
    // Speaks the text and returns when it has finished (a short reply takes about a second).
    // Use from one thread only: the thread that created the speaker.
    virtual void say(const std::string& utf8Text) = 0;
};

// The built-in Windows voice (SAPI), offline. Returns nullptr and sets `error` if it is not available.
std::unique_ptr<Speaker> makeWindowsSpeaker(std::string& error);
