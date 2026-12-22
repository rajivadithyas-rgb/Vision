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
    static const char* heyLike[] = {"hey", "hay", "hi", "hello", "okay", "ok", "a", "i", "have", "here", "he"};
    auto isHey = [](const std::string& x) {
        for (const char* h : heyLike) if (x == h) return true;
        return similarity(x, "hey") >= 0.66f;
    };
    size_t skip = 0;
    if (w.size() >= 2 && isHey(w[0]) && similarity(w[1], "vision") >= 0.5f) skip = 2;      // "hi vision"
    else if (!w.empty() && similarity(w[0], "vision") >= 0.7f) skip = 1;                  // "division", "revision"
    else return false;
    rest.clear();
    for (size_t i = skip; i < w.size(); ++i) rest += (rest.empty() ? "" : " ") + w[i];
    return true;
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

    // leading wake phrase, tolerant of mishearings ("hey vision" ~ "hey vishnu")
    if (w.size() >= 2 && similarity(w[0], "hey") >= 0.66f && similarity(w[1], "vision") >= 0.5f)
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

    float best = -1.f, second = -1.f;
    const Command* bestCmd = nullptr;
    std::string bestPhrase;
    for (const auto& c : cmds_) {
        float cs = -1.f;
        std::string cp;
        for (const auto& p : c.phrases) {
            const float s = similarity(r.normalized, p);
            if (s > cs) { cs = s; cp = p; }
        }
        if (cs > best) { second = best; best = cs; bestCmd = &c; bestPhrase = cp; }
        else if (cs > second) second = cs;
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
    else r.accepted = true;
    return r;
}

std::vector<std::string> CommandRouter::firstPhrases() const {
    std::vector<std::string> out;
    for (const auto& c : cmds_)
        if (!c.phrases.empty()) out.push_back(c.phrases.front());
    return out;
}

void CommandRouter::execute(const MatchResult& r) const {
    if (r.cmd && r.cmd->run) r.cmd->run();
}

MatchResult CommandRouter::route(const std::string& heard, float asrConfidence,
                                 float noSpeechProb, bool confirmed) const {
    MatchResult r = match(heard, asrConfidence, noSpeechProb);
    if (!r.accepted) return r;
    if (r.cmd->confirm && !confirmed) { r.needsConfirm = true; return r; }
    execute(r);
    r.ran = true;
    return r;
}
