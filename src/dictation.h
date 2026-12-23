#pragma once
// Type mode: what to do with one transcribed utterance while the OK sign is held.
// No audio or Windows code here (so it is easy to test); the voice worker carries out the result.
//
//   "Hello, how are you?"  -> type it (with a space before it if the last thing typed was text)
//   "new line"             -> press Enter (Vision never presses Enter otherwise)
//   "delete that"          -> erase the last typed piece (one level)
//   silence that whisper turns into "Thank you." / "[BLANK_AUDIO]", repetition loops -> skipped
#include <string>

class Dictation {
public:
    enum class Kind { Type, Enter, Delete, Skip };
    struct Result {
        Kind kind = Kind::Skip;
        std::string text;     // Type: exactly what to type (may start with a space)
        int backspaces = 0;   // Delete: how many characters to erase
        std::string reason;   // Skip: why nothing was typed
        std::string describe() const;  // for the panel and the log, e.g. "TYPED: \"hello\""
    };

    float maxNoSpeech = 0.60f;  // same gate as commands

    Result handle(const std::string& text, float confidence, float noSpeechProb);

    // The text typed so far (last ~200 characters), given to whisper as context for the next piece,
    // so it knows the sentence goes on and does not end every piece with a full stop.
    const std::string& context() const { return context_; }

    // Drops filler words ("uh", "um", "Uh...") and returns what is left
    static std::string dropFillers(const std::string& text);

    // UTF-16 length of UTF-8 text: what Backspace has to erase (an emoji counts as 2)
    static int utf16Length(const std::string& utf8);

private:
    int lastLen_ = 0;          // characters typed by the last Type / Enter, for "delete that"
    bool lastWasText_ = false; // the last thing typed was text (so the next piece needs a space)
    std::string context_;      // recent typed text, for whisper
    std::string lastTyped_;    // the last piece, to take it out of the context on "delete that"
    void addContext(const std::string& s);
};
