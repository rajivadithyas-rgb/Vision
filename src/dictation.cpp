#include "dictation.h"

#include <cctype>
#include <sstream>
#include <vector>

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


std::string Dictation::dropFillers(const std::string& text) {
    static const char* fillers[] = {"uh", "uhh", "um", "umm", "uhm", "er", "erm", "hmm", "mm"};
    std::istringstream is(text);
    std::string w, out;
    bool droppedFirst = false, firstWasUpper = false, first = true;
    while (is >> w) {
        std::string core;  // "Uh..." -> "uh"
        for (unsigned char c : w) if (std::isalpha(c)) core += (char)std::tolower(c);
        bool filler = false;
        for (const char* f : fillers) if (core == f) filler = true;
        if (filler && first) { droppedFirst = true; firstWasUpper = std::isupper((unsigned char)w[0]) != 0; }
        first = false;
        if (!filler) out += (out.empty() ? "" : " ") + w;
    }
    // "Uh, so I think" -> "So I think": keep the capital the sentence started with
    if (droppedFirst && firstWasUpper && !out.empty() && std::islower((unsigned char)out[0]))
        out[0] = (char)std::toupper((unsigned char)out[0]);
    return out;
}

void Dictation::addContext(const std::string& s) {
    context_ += s;
    if (context_.size() > 200) {  // keep the end, cut at a space so no character is split
        const size_t cut = context_.find(' ', context_.size() - 200);
        context_ = cut == std::string::npos ? std::string() : context_.substr(cut + 1);
    }
}

// Whisper's repetition loop, keeping the original spelling: "Yes... Yes... Yes... Ye" -> "Yes...".
// Two copies count only when the first ends in "..." (whisper's loop style), so a real "no, no" or
// "bora bora" is typed as said. Returns false if the text does not loop.
static bool collapseLoop(const std::string& text, std::string& once) {
    std::vector<std::string> tok, key;
    {
        std::istringstream is(text);
        std::string w;
        while (is >> w) { tok.push_back(w); key.push_back(plainWords(w)); }
    }
    const size_t n = tok.size();
    auto same = [&](size_t i, size_t j) {  // the last copy may be cut off mid-word
        if (key[i] == key[j]) return true;
        return j == n - 1 && !key[j].empty() && key[j].size() < key[i].size() && key[i].compare(0, key[j].size(), key[j]) == 0;
    };
    auto ellipsis = [](const std::string& w) {
        return (w.size() >= 3 && w.compare(w.size() - 3, 3, "...") == 0) ||
               (w.size() >= 3 && w.compare(w.size() - 3, 3, "\xE2\x80\xA6") == 0);  // the "…" character
    };
    for (size_t s = 0; s < n; ++s) {
        for (size_t L = 1; s + 2 * L <= n; ++L) {
            const bool enough = s + L + 2 <= n || ellipsis(tok[s + L - 1]);
            if (!enough) continue;
            bool periodic = true;
            for (size_t j = s + L; j < n && periodic; ++j) periodic = same(s + (j - s) % L, j);
            if (!periodic) continue;
            once.clear();
            for (size_t i = 0; i < s + L; ++i) once += (once.empty() ? "" : " ") + tok[i];
            return true;
        }
    }
    return false;
}

// A pause that whisper wrote as "..." (or "…") becomes a comma: "working with the... faster one"
// -> "working with the, faster one", "then..." -> "then,". After other punctuation it just goes.
static std::string pausesToCommas(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        size_t len = 0;
        if (s.compare(i, 3, "...") == 0) { len = 3; while (i + len < s.size() && s[i + len] == '.') ++len; }
        else if (s.compare(i, 3, "\xE2\x80\xA6") == 0) len = 3;
        if (len == 0) { out += s[i++]; continue; }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (!out.empty() && (std::isalnum((unsigned char)out.back()) || (unsigned char)out.back() >= 0x80)) out += ',';
        i += len;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ',') out.erase(0, 1);  // a piece that starts with "..."
    return trim(out);
}

// "I", "I'm", "I'll", "I'd", "I've" keep their capital after a comma
static bool isIWord(const std::string& text) {
    std::string w;
    for (char c : text) { if (c == ' ') break; w += c; }
    while (!w.empty() && std::ispunct((unsigned char)w.back()) && w.back() != '\'') w.pop_back();
    return w == "I" || w.rfind("I'", 0) == 0 || w.rfind("I\xE2\x80\x99", 0) == 0;
}
std::string Dictation::Result::describe() const {
    switch (kind) {
        case Kind::Type: return "TYPED: \"" + trim(text) + "\"" + (reason.empty() ? "" : "  (" + reason + ")");
        case Kind::Enter: return "NEW LINE";
        case Kind::Delete: return "DELETED " + std::to_string(backspaces) + " characters";
        default: return "not typed: " + reason;
    }
}

Dictation::Result Dictation::handle(const std::string& heard, float confidence, float noSpeech) {
    Result r;
    const std::string raw = trim(heard);
    // fillers out, one copy of a loop, pauses ("...") as commas
    std::string text = dropFillers(raw), once;
    const bool looped = collapseLoop(text, once);
    if (looped) text = once;
    text = pausesToCommas(text);
    const std::string n = plainWords(text);
    if (raw.empty()) { r.reason = "nothing heard"; return r; }
    if (text.empty() || n.empty()) { r.reason = "only filler words (\"" + raw + "\")"; return r; }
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

    if (n == "new line" || n == "next line") {
        r.kind = Kind::Enter;
        lastLen_ = 1;
        lastTyped_ = "\n";
        addContext("\n");
        lastWasText_ = false;
        return r;
    }
    if (n == "delete that" || n == "delete this") {
        if (lastLen_ == 0) { r.reason = "nothing to delete"; return r; }
        r.kind = Kind::Delete;
        r.backspaces = lastLen_;
        if (context_.size() >= lastTyped_.size() && context_.compare(context_.size() - lastTyped_.size(), lastTyped_.size(), lastTyped_) == 0)
            context_.erase(context_.size() - lastTyped_.size());
        lastTyped_.clear();
        lastLen_ = 0;          // one level only: a second "delete that" does nothing
        // what is before the cursor now is the end of the context: a space is needed after text
        lastWasText_ = !context_.empty() && context_.back() != '\n';
        return r;
    }

    r.kind = Kind::Type;
    if (looped) r.reason = "whisper repeated itself, typed once";
    // after a comma the sentence goes on: "then, Faster one" -> "then, faster one" (but "I" stays)
    if (!lastTyped_.empty() && lastTyped_.back() == ',' && std::isupper((unsigned char)text[0]) && !isIWord(text))
        text[0] = (char)std::tolower((unsigned char)text[0]);
    r.text = (lastWasText_ ? " " : "") + text;
    lastLen_ = utf16Length(r.text);
    lastTyped_ = r.text;
    addContext(r.text);
    lastWasText_ = true;
    return r;
}
