#include "dictation.h"

#include <cctype>
#include <sstream>

#include "command_router.h"

int Dictation::utf16Length(const std::string& s) {
    int n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) == 0x80) continue;  // continuation byte
        n += (c >= 0xF0) ? 2 : 1;          // 4-byte sequences become a surrogate pair
    }
    return n;
}

// lowercase words without punctuation, nothing dropped ("New line." -> "new line")
static std::string plainWords(const std::string& s) {
    std::string t;
    for (unsigned char c : s) t += std::isalnum(c) || c >= 0x80 ? (char)std::tolower(c) : ' ';
    std::istringstream is(t);
    std::string w, out;
    while (is >> w) out += (out.empty() ? "" : " ") + w;
    return out;
}

static std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string Dictation::Result::describe() const {
    switch (kind) {
        case Kind::Type: return "TYPED: \"" + trim(text) + "\"";
        case Kind::Enter: return "NEW LINE";
        case Kind::Delete: return "DELETED " + std::to_string(backspaces) + " characters";
        default: return "not typed: " + reason;
    }
}

Dictation::Result Dictation::handle(const std::string& heard, float confidence, float noSpeech) {
    Result r;
    const std::string text = trim(heard);
    const std::string n = plainWords(text);
    if (text.empty() || n.empty()) { r.reason = "nothing heard"; return r; }
    if (noSpeech > maxNoSpeech) { r.reason = "probably not speech"; return r; }

    // whisper's notes about the audio rather than words: "[BLANK_AUDIO]", "(music)", "*coughs*"
    const char first = text.front(), last = text.back();
    if ((first == '[' && last == ']') || (first == '(' && last == ')') || (first == '*' && last == '*')) {
        r.reason = "not speech (" + text + ")";
        return r;
    }
    // what whisper typically writes for near-silence. "Thank you." is also real dictation, so it is
    // only dropped when whisper itself was unsure.
    if (n == "you" || n == "thanks for watching" || n == "thank you for watching" ||
        (n == "thank you" && confidence < 0.6f)) {
        r.reason = "probably whisper hearing silence (\"" + text + "\")";
        return r;
    }
    // a repetition loop ("hello, hello, hello, ...") is never typed: say it again
    std::string once;
    if (CommandRouter::collapseRepeats(text, once)) { r.reason = "whisper repeated itself; say it again"; return r; }

    if (n == "new line" || n == "next line") {
        r.kind = Kind::Enter;
        lastLen_ = 1;
        lastWasText_ = false;
        return r;
    }
    if (n == "delete that" || n == "delete this") {
        if (lastLen_ == 0) { r.reason = "nothing to delete"; return r; }
        r.kind = Kind::Delete;
        r.backspaces = lastLen_;
        lastLen_ = 0;          // one level only: a second "delete that" does nothing
        lastWasText_ = false;  // unknown what is before the cursor now: no automatic space
        return r;
    }

    r.kind = Kind::Type;
    r.text = (lastWasText_ ? " " : "") + text;
    lastLen_ = utf16Length(r.text);
    lastWasText_ = true;
    return r;
}
