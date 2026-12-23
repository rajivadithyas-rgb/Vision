#include "command_router.h"

#include <algorithm>
#include <cctype>
#include <sstream>

float CommandRouter::similarity(const std::string& a, const std::string& b) {
    if (a.empty() && b.empty()) return 1.f;
    const size_t n = a.size(), m = b.size();
    std::vector<int> prev(m + 1), cur(m + 1);
    for (size_t j = 0; j <= m; ++j) prev[j] = (int)j;
    for (size_t i = 1; i <= n; ++i) {
        cur[0] = (int)i;
        for (size_t j = 1; j <= m; ++j) {
            const int sub = prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, sub});
        }
        std::swap(prev, cur);
    }
    return 1.f - (float)prev[m] / (float)std::max(n, m);
}

static std::vector<std::string> tokens(const std::string& text) {
    std::string t;
    for (unsigned char c : text) t += std::isalnum(c) ? (char)std::tolower(c) : ' ';
    std::vector<std::string> w;
    std::istringstream is(t);
    std::string x;
    while (is >> x) w.push_back(x);
    return w;
}

bool CommandRouter::splitWake(const std::string& text, std::string& rest) {
    const std::vector<std::string> w = tokens(text);
    // The wake word is "Vision". Whisper sometimes puts a short word in front of it ("a vision",
    // "hey vision", "okay vision"), so one such word before it is tolerated.
    static const char* leadLike[] = {"hey", "hay", "hi", "hello", "okay", "ok", "a", "i", "have", "here", "he", "the", "oh"};
    auto isLead = [](const std::string& x) {
        for (const char* h : leadLike) if (x == h) return true;
        return similarity(x, "hey") >= 0.66f;
    };
    size_t skip = 0;
    if (!w.empty() && similarity(w[0], "vision") >= 0.7f) skip = 1;                       // "vision", "division"
    else if (w.size() >= 2 && isLead(w[0]) && similarity(w[1], "vision") >= 0.5f) skip = 2; // "a vision"
    else return false;
    rest.clear();
    for (size_t i = skip; i < w.size(); ++i) rest += (rest.empty() ? "" : " ") + w[i];
    return true;
}

bool CommandRouter::collapseRepeats(const std::string& text, std::string& once) {
    const std::vector<std::string> w = tokens(text);
    const size_t n = w.size();
    // the last copy may be cut off mid-word ("vision, ta" after "vision, take a screenshot")
    auto same = [&](size_t i, size_t j) {
        if (w[i] == w[j]) return true;
        return j == n - 1 && w[j].size() < w[i].size() && w[i].compare(0, w[j].size(), w[j]) == 0;
    };
    // earliest start s and shortest unit L such that w[s..] is the unit w[s..s+L) over and over,
    // with at least two more words after the first copy ("bora bora" is one word too few to count)
    for (size_t s = 0; s < n; ++s) {
        for (size_t L = 1; s + L + 2 <= n; ++L) {
            bool periodic = true;
            for (size_t j = s + L; j < n && periodic; ++j) periodic = same(s + (j - s) % L, j);
            if (!periodic) continue;
            once.clear();
            for (size_t i = 0; i < s + L; ++i) once += (once.empty() ? "" : " ") + w[i];
            return true;
        }
    }
    return false;
}

// 0..19 -> value, twenty..ninety -> value, anything else -> -1
static int onesValue(const std::string& w) {
    static const char* ones[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                                 "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                                 "seventeen", "eighteen", "nineteen"};
    for (int i = 0; i < 20; ++i) if (w == ones[i]) return i;
    return -1;
}
static int tensValue(const std::string& w) {
    static const char* tens[] = {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    for (int i = 0; i < 8; ++i) if (w == tens[i]) return 20 + 10 * i;
    return -1;
}

bool CommandRouter::extractNumber(const std::string& normalized, std::string& withPlaceholder, int& value) {
    const std::vector<std::string> w = tokens(normalized);
    for (size_t i = 0; i < w.size(); ++i) {
        size_t j = i;  // one past the number
        int v = -1;
        const std::string next = i + 1 < w.size() ? w[i + 1] : "";
        if (!w[i].empty() && w[i].size() <= 3 &&
            std::all_of(w[i].begin(), w[i].end(), [](unsigned char c) { return std::isdigit(c); })) {
            v = std::stoi(w[i]);
            j = i + 1;
        } else if ((w[i] == "a" || w[i] == "one") && next == "hundred") {
            v = 100;
            j = i + 2;
        } else if (w[i] == "hundred") {
            v = 100;
            j = i + 1;
        } else if (tensValue(w[i]) >= 0) {
            v = tensValue(w[i]);
            j = i + 1;
            const int unit = onesValue(next);
            if (unit >= 1 && unit <= 9) { v += unit; ++j; }  // "twenty five"
        } else if (onesValue(w[i]) >= 0) {
            v = onesValue(w[i]);
            j = i + 1;
        }
        if (v < 0) continue;

        if (j < w.size() && w[j] == "percent") ++j;
        else if (j + 1 < w.size() && w[j] == "per" && w[j + 1] == "cent") j += 2;

        withPlaceholder.clear();
        for (size_t k = 0; k < w.size(); ++k) {
            if (k == i) { withPlaceholder += (withPlaceholder.empty() ? "" : " ") + std::string("num"); k = j - 1; continue; }
            withPlaceholder += (withPlaceholder.empty() ? "" : " ") + w[k];
        }
        value = v;
        return true;
    }
    return false;
}

std::string MatchResult::label() const {
    if (!cmd) return "";
    if (cmd->resolveText && !action.label.empty()) return action.label;
    return number >= 0 && cmd->runNumber ? cmd->name + " " + std::to_string(number) : cmd->name;
}

std::string CommandRouter::normalize(const std::string& text) {
    std::string t;
    for (unsigned char c : text) t += std::isalnum(c) ? (char)std::tolower(c) : ' ';

    std::vector<std::string> w;
    {
        std::istringstream is(t);
        std::string x;
        while (is >> x) w.push_back(x);
    }

    // leading wake word, tolerant of mishearings ("vision", "division", "hey vision")
    if (!w.empty() && similarity(w[0], "vision") >= 0.7f)
        w.erase(w.begin());
    else if (w.size() >= 2 && similarity(w[0], "hey") >= 0.66f && similarity(w[1], "vision") >= 0.5f)
        w.erase(w.begin(), w.begin() + 2);

    // leading politeness: "can you", "could you", ...
    static const char* lead[][2] = {{"can", "you"}, {"could", "you"}, {"would", "you"}, {"will", "you"}};
    for (bool again = true; again;) {
        again = false;
        for (auto& p : lead)
            if (w.size() >= 2 && w[0] == p[0] && w[1] == p[1]) {
                w.erase(w.begin(), w.begin() + 2);
                again = true;
            }
    }

    // filler words anywhere
    static const char* fillers[] = {"please", "um", "uh", "hmm", "kindly", "the"};
    std::string out;
    for (const auto& x : w) {
        bool skip = false;
        for (const char* f : fillers) if (x == f) skip = true;
        if (skip) continue;
        if (!out.empty()) out += ' ';
        out += x;
    }
    return out;
}

void CommandRouter::add(Command c) {
    for (auto& p : c.phrases) p = normalize(p);
    cmds_.push_back(std::move(c));
}

MatchResult CommandRouter::match(const std::string& heard, float asrConfidence,
                                 float noSpeechProb) const {
    MatchResult r;
    r.heard = heard;
    r.normalized = normalize(heard);
    if (r.normalized.empty()) { r.reason = "nothing usable heard"; return r; }

    // number commands are compared with the number replaced by "num": "volume 30" -> "volume num"
    std::string withNum;
    int num = -1;
    const bool hasNum = extractNumber(r.normalized, withNum, num);

    const std::vector<std::string> words = tokens(r.normalized);
    auto join = [&words](size_t from, size_t to) {
        std::string s;
        for (size_t i = from; i < to; ++i) s += (s.empty() ? "" : " ") + words[i];
        return s;
    };

    float best = -1.f, second = -1.f;
    const Command* bestCmd = nullptr;
    std::string bestPhrase, bestText;
    // Pass 0: fixed and number commands. Pass 1: text commands, only if no fixed command matched
    // well, so "open file explorer" stays Explorer instead of looking for a file named "explorer".
    bool fixedMatched = false;
    for (int pass = 0; pass < 2; ++pass) {
    if (pass == 1) fixedMatched = best >= minScore;
    for (const auto& c : cmds_) {
        if ((pass == 1) != (bool)c.resolveText) continue;
        if (pass == 1 && fixedMatched) break;
        float cs = -1.f;
        std::string cp, ct;
        if (c.resolveText) {
            // compare the first words with the prefix; the rest is the command's text
            for (const auto& p : c.phrases) {
                const size_t k = tokens(p).size();
                if (k == 0 || words.size() <= k) continue;  // needs at least one word after the prefix
                const float s = similarity(join(0, k), p);
                if (s > cs) { cs = s; cp = p; ct = join(k, words.size()); }
            }
        } else {
            const std::string& text = (c.runNumber && hasNum) ? withNum : r.normalized;
            for (const auto& p : c.phrases) {
                const float s = similarity(text, p);
                if (s > cs) { cs = s; cp = p; }
            }
        }
        if (cs > best) { second = best; best = cs; bestCmd = &c; bestPhrase = cp; bestText = ct; }
        else if (cs > second) second = cs;
    }
    }
    if (!bestCmd) { r.reason = "no commands registered"; return r; }

    r.cmd = bestCmd;
    r.matchedPhrase = bestPhrase;
    r.score = best;
    r.margin = second < 0.f ? best : best - second;

    if (asrConfidence < minAsrConfidence) r.reason = "low speech confidence";
    else if (noSpeechProb > maxNoSpeech)  r.reason = "probably not speech";
    else if (r.score < minScore)          r.reason = "no command matches well enough";
    else if (r.margin < minMargin)        r.reason = "ambiguous: two commands match about equally";
    else if (bestCmd->runNumber && !hasNum) r.reason = "no number heard";
    else if (bestCmd->runNumber && (num < bestCmd->minNumber || num > bestCmd->maxNumber))
        r.reason = "number out of range (" + std::to_string(bestCmd->minNumber) + "-" +
                   std::to_string(bestCmd->maxNumber) + ")";
    else r.accepted = true;
    if (bestCmd->runNumber && hasNum) r.number = num;

    // a text command decides only now, after every gate passed (e.g. looking for the file)
    if (bestCmd->resolveText) {
        r.text = bestText;
        if (r.accepted) {
            r.action = bestCmd->resolveText(bestText);
            if (!r.action.ok) {
                r.accepted = false;
                r.reason = r.action.reason;
            }
        }
    }
    return r;
}

std::vector<std::string> CommandRouter::firstPhrases() const {
    std::vector<std::string> out;
    for (const auto& c : cmds_) {
        if (c.phrases.empty()) continue;
        std::string p = c.phrases.front();
        const size_t at = p.find("num");
        if (c.runNumber && at != std::string::npos) p.replace(at, 3, "50");
        out.push_back(p);
    }
    return out;
}

void CommandRouter::execute(const MatchResult& r) const {
    if (!r.cmd) return;
    if (r.cmd->resolveText) { if (r.action.ok && r.action.run) r.action.run(); }
    else if (r.cmd->runNumber) { if (r.number >= 0) r.cmd->runNumber(r.number); }
    else if (r.cmd->run) r.cmd->run();
}

MatchResult CommandRouter::route(const std::string& heard, float asrConfidence,
                                 float noSpeechProb, bool confirmed) const {
    MatchResult r = match(heard, asrConfidence, noSpeechProb);
    if (!r.accepted) return r;
    if ((r.cmd->confirm || r.action.confirm) && !confirmed) { r.needsConfirm = true; return r; }
    execute(r);
    r.ran = true;
    return r;
}
