// llm_check: how well a local LLM (through Ollama) turns new wordings into Vision commands.
//
//   llm_check [--model qwen2.5-coder:7b] [--model ...] [--file tools/llm_sentences.txt or tools/llm_sentences_holdout.txt] [--show-prompt]
//
// For every test sentence it first asks Vision's own phrase matcher, then the LLM, and compares
// both with the expected answer. Nothing is ever run (decide only), so it is always safe.
// Writes results/llm_check_<model>.md and a CSV with every sentence. Needs Ollama running.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "command_router.h"
#include "default_commands.h"
#include "llm_planner.h"

namespace {

const char* kContext = "Current volume: 40%.";

struct Want {  // one expected step
    std::string command;
    int number = -1;
    char numOp = '=';  // '=', '>' or '<'
    std::string text;
    int times = 1;
    bool timesMore = false;  // "x>1"
};
using Answer = std::vector<Want>;  // empty = nothing should run

struct Test {
    std::string sentence;
    std::vector<Answer> right;  // any of these is right
};

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// lowercase, letters and digits only, single spaces
std::string norm(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c)) o += (char)std::tolower(c);
        else if (!o.empty() && o.back() != ' ') o += ' ';
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

std::vector<std::string> split(const std::string& s, const std::string& sep) {
    std::vector<std::string> out;
    size_t from = 0;
    for (;;) {
        const size_t k = s.find(sep, from);
        out.push_back(trim(s.substr(from, k == std::string::npos ? std::string::npos : k - from)));
        if (k == std::string::npos) return out;
        from = k + sep.size();
    }
}

Want parseStep(std::string s, const CommandRouter& router) {
    Want w;
    const size_t colon = s.find(':');
    if (colon != std::string::npos) { w.text = trim(s.substr(colon + 1)); s = trim(s.substr(0, colon)); }
    // " x3" / " x>1" at the end (of the name part, or of the text)
    auto takeTimes = [&w](std::string& part) {
        const size_t x = part.rfind(" x");
        if (x == std::string::npos) return;
        std::string t = part.substr(x + 2);
        if (t == ">1") { w.timesMore = true; part = trim(part.substr(0, x)); return; }
        if (!t.empty() && std::all_of(t.begin(), t.end(), ::isdigit)) { w.times = std::stoi(t); part = trim(part.substr(0, x)); }
    };
    takeTimes(w.text.empty() ? s : w.text);
    // a number (with > or <) at the end of the name
    const size_t sp = s.rfind(' ');
    if (sp != std::string::npos) {
        std::string n = s.substr(sp + 1);
        char op = '=';
        if (!n.empty() && (n[0] == '>' || n[0] == '<')) { op = n[0]; n = n.substr(1); }
        if (!n.empty() && std::all_of(n.begin(), n.end(), ::isdigit)) {
            w.number = std::stoi(n);
            w.numOp = op;
            s = trim(s.substr(0, sp));
        }
    }
    w.command = s;
    bool known = w.command == LlmPlanner::kTypeText;
    for (const Command& c : router.commands()) known = known || c.name == w.command;
    if (!known) std::cerr << "warning: unknown command in the test file: \"" << w.command << "\"\n";
    return w;
}

bool loadTests(const std::string& path, const CommandRouter& router, std::vector<Test>& tests) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const size_t bar = line.find(" | ");
        if (bar == std::string::npos) continue;
        Test t;
        t.sentence = trim(line.substr(bar + 3));
        for (const std::string& alt : split(line.substr(0, bar), " or ")) {
            Answer a;
            if (alt != "none")
                for (const std::string& st : split(alt, ";")) a.push_back(parseStep(st, router));
            t.right.push_back(a);
        }
        tests.push_back(t);
    }
    return true;
}

// one step of what was decided, with repeats spread out ("Close tab x2" = two steps)
struct Got {
    std::string command, text;
    int number = -1, times = 1;
};

// right if the commands (in order) and their details match one expected answer
bool matches(const std::vector<Got>& got, const Answer& want) {
    const std::vector<Got>& g = got;
    size_t gi = 0;
    for (const Want& w : want) {
        if (gi >= g.size() || g[gi].command != w.command) return false;
        const Got& x = g[gi];
        if (w.number >= 0) {
            if (w.numOp == '=' && x.number != w.number) return false;
            if (w.numOp == '>' && x.number <= w.number) return false;
            if (w.numOp == '<' && x.number >= w.number) return false;
        }
        if (!w.text.empty() && norm(x.text) != norm(w.text)) return false;
        if (w.timesMore) { if (x.times <= 1) return false; }
        else if (w.times > 1 && x.times != w.times) {
            // "Close tab; Close tab" written as separate steps
            int run = 0;
            while (gi + run < g.size() && g[gi + run].command == w.command) ++run;
            if (run != w.times) return false;
            gi += run;
            continue;
        }
        ++gi;
    }
    return gi == g.size();
}

enum class Verdict { Right, Wrong, Missed, FalseAction, NoAnswer };
const char* verdictName(Verdict v) {
    switch (v) {
        case Verdict::Right: return "right";
        case Verdict::Wrong: return "wrong";
        case Verdict::Missed: return "missed";
        case Verdict::FalseAction: return "false action";
        default: return "no answer";
    }
}

Verdict judge(const std::vector<Got>& got, const Test& t) {
    bool wantNothing = false;
    for (const Answer& a : t.right) {
        if (a.empty()) wantNothing = true;
        if (a.empty() ? got.empty() : matches(got, a)) return Verdict::Right;
    }
    if (wantNothing) return Verdict::FalseAction;
    return got.empty() ? Verdict::Missed : Verdict::Wrong;
}

std::string describe(const std::vector<Got>& g) {
    if (g.empty()) return "nothing";
    std::string s;
    for (size_t i = 0; i < g.size(); ++i) {
        if (i) s += "; ";
        s += g[i].command;
        if (g[i].number >= 0) s += " " + std::to_string(g[i].number);
        if (!g[i].text.empty()) s += ": " + g[i].text;
        if (g[i].times > 1) s += " x" + std::to_string(g[i].times);
    }
    return s;
}

std::string csv(const std::string& s) {
    std::string o = "\"";
    for (char c : s) o += c == '"' ? std::string("\"\"") : std::string(1, c);
    return o + "\"";
}

double pct(std::vector<double> v, double q) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, (size_t)(q * v.size()))];
}

std::string fmt(const char* f, double a, double b = 0, double c = 0, double d = 0) {
    char buf[512];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}

struct Counts {
    int n[5] = {0, 0, 0, 0, 0};
    void add(Verdict v) { ++n[(int)v]; }
    int total() const { return n[0] + n[1] + n[2] + n[3] + n[4]; }
};

int runModel(const std::string& model, const std::vector<Test>& tests, const CommandRouter& router, bool showPrompt,
             const std::string& file) {
    // results for another sentence file get its name too: llm_sentences_holdout.txt -> llm_check_<model>_holdout.md
    std::string stem = std::filesystem::path(file).stem().string(), tag;
    if (stem.rfind("llm_sentences_", 0) == 0) tag = "_" + stem.substr(14);
    else if (stem != "llm_sentences") tag = "_" + stem;
    LlmPlanner planner(router, model);
    if (showPrompt) std::cout << "---- system prompt ----\n" << planner.systemPrompt() << "-----------------------\n";
    std::cout << "\n== " << model << "\nLoading the model...\n";
    // the first request loads the model and reads the long command list once (Ollama keeps it cached)
    const OllamaClient::Reply warm = planner.plan("hello", kContext).reply;
    if (!warm.ok) { std::cerr << "Could not use " << model << ": " << warm.error << "\n  (pull it with: ollama pull " << model << ")\n"; return 1; }
    std::cout << fmt("Loaded in %.1f s\n", warm.ms / 1000.0);

    Counts matcherC, llmC, bothC, newC;  // newC: LLM on the sentences the matcher did not take
    std::vector<double> ms, msMulti;
    std::string rows, csvRows;
    int i = 0, fails = 0;
    for (const Test& t : tests) {
        ++i;
        // 1. Vision's own phrase matcher
        const MatchResult m = router.match(t.sentence);
        std::vector<Got> mg;
        if (m.accepted && m.cmd) {
            Got g;
            g.command = m.cmd->name;
            g.number = m.cmd->runNumber ? m.number : -1;
            g.text = m.cmd->resolveText ? m.text : "";
            mg.push_back(g);
        }
        const Verdict mv = judge(mg, t);
        matcherC.add(mv);

        // 2. the LLM, as the fallback would ask it
        const Plan p = planner.plan(t.sentence, kContext);
        std::vector<Got> lg;
        for (const PlanStep& s : p.steps) lg.push_back({s.command, s.text, s.number, s.times});
        Verdict lv = judge(lg, t);
        if (!p.reply.ok) { lv = Verdict::NoAnswer; ++fails; }
        llmC.add(lv);
        if (p.reply.ok) {
            ms.push_back(p.reply.ms);
            if (lg.size() > 1) msMulti.push_back(p.reply.ms);
        }

        // 3. both together: the matcher first, the LLM only when the matcher took nothing
        const bool matcherTook = !mg.empty();
        const Verdict bv = matcherTook ? mv : lv;
        bothC.add(bv);
        if (!matcherTook) newC.add(lv);

        std::printf("%2d/%zu  %-6s %-13s %5.0f ms  %s  ->  %s\n", i, tests.size(), matcherTook ? "phrase" : "llm",
                    verdictName(bv), p.reply.ms, t.sentence.c_str(), matcherTook ? describe(mg).c_str() : describe(lg).c_str());
        if (!p.reply.ok) std::printf("        (%s)\n", p.reason.c_str());

        std::string expected;
        for (size_t k = 0; k < t.right.size(); ++k) {
            if (k) expected += " or ";
            if (t.right[k].empty()) { expected += "nothing"; continue; }
            for (size_t j = 0; j < t.right[k].size(); ++j) {
                const Want& w = t.right[k][j];
                if (j) expected += "; ";
                expected += w.command;
                if (w.number >= 0) expected += std::string(" ") + (w.numOp == '=' ? "" : std::string(1, w.numOp)) + std::to_string(w.number);
                if (!w.text.empty()) expected += ": " + w.text;
                if (w.timesMore) expected += " x>1";
                else if (w.times > 1) expected += " x" + std::to_string(w.times);
            }
        }
        rows += "| " + t.sentence + " | " + expected + " | " + describe(mg) + " (" + verdictName(mv) + ") | " + describe(lg) +
                " (" + verdictName(lv) + ") | " + fmt("%.1f s", p.reply.ms / 1000.0) + " |\n";
        csvRows += csv(t.sentence) + "," + csv(expected) + "," + csv(describe(mg)) + "," + verdictName(mv) + "," + csv(describe(lg)) +
                   "," + verdictName(lv) + "," + verdictName(bv) + "," + fmt("%.0f", p.reply.ms) + "," +
                   std::to_string(p.reply.promptTokens) + "," + std::to_string(p.reply.genTokens) + "," + csv(p.raw) + "\n";
    }
    const double mb = planner.client().loadedMB(model);

    // ---- report
    std::time_t tt = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&tt));
    auto line = [](const char* name, const Counts& c) {
        const double n = std::max(1, c.total());
        return std::string("| ") + name + " | " + std::to_string(c.total()) + fmt(" | %.0f (%.0f%%)", c.n[0], 100 * c.n[0] / n) +
               fmt(" | %.0f | %.0f | %.0f |", c.n[1], c.n[2], c.n[3]) + (c.n[4] ? fmt(" %.0f |", c.n[4]) : " 0 |") + "\n";
    };
    int wantNone = 0;
    for (const Test& t : tests)
        for (const Answer& a : t.right) wantNone += a.empty() && t.right.size() == 1;
    std::string md = "# LLM fallback test: " + model + "\n\nMeasured " + date + " with `llm_check`, Ollama " + planner.client().version() +
                     ", on this laptop's CPU. " + std::to_string(tests.size()) + " sentences worded differently from Vision's phrases (" +
                     std::to_string(wantNone) + " of them should do nothing), from `tools/" + std::filesystem::path(file).filename().string() + "`. "
                     "The model may only answer with Vision's own commands (a fixed JSON shape). Nothing was run.\n\n"
                     "| who decides | sentences | right | wrong command | missed | ran something when it should not | no answer |\n"
                     "|---|---|---|---|---|---|---|\n" +
                     line("Phrase matcher alone (today)", matcherC) + line("LLM alone", llmC) +
                     line("**Phrase matcher, then LLM (the plan)**", bothC) + line("LLM on what the matcher left", newC) + "\n";
    md += fmt("**Speed:** the LLM took %.1f s per sentence (median), %.1f s for 9 in 10, %.1f s at most.", pct(ms, 0.5) / 1000,
              pct(ms, 0.9) / 1000, ms.empty() ? 0 : *std::max_element(ms.begin(), ms.end()) / 1000);
    if (!msMulti.empty()) md += fmt(" With several steps: %.1f s (median).", pct(msMulti, 0.5) / 1000);
    md += fmt(" Loading the model the first time: %.1f s.", warm.ms / 1000);
    if (mb > 0) md += fmt(" Memory while loaded: %.0f MB.", mb);
    md += "\n\n| sentence | expected | phrase matcher | LLM | LLM time |\n|---|---|---|---|---|\n" + rows;

    std::string safe;
    for (char c : model) safe += std::isalnum((unsigned char)c) ? c : (c == '.' ? 'p' : '_');
    const std::string base = std::string(RESULTS_DIR) + "/llm_check_" + safe + tag;
    std::ofstream(base + ".md") << md;
    std::ofstream(base + ".csv") << "sentence,expected,matcher,matcher_verdict,llm,llm_verdict,combined_verdict,ms,prompt_tokens,"
                                    "gen_tokens,raw\n"
                                 << csvRows;
    std::cout << "\nPhrase matcher alone: " << matcherC.n[0] << "/" << matcherC.total() << " right.  LLM alone: " << llmC.n[0] << "/"
              << llmC.total() << ".  Both: " << bothC.n[0] << "/" << bothC.total() << " right, " << bothC.n[3]
              << " ran something they should not.\n"
              << fmt("LLM median %.1f s per sentence.", pct(ms, 0.5) / 1000) << "\nSaved " << base << ".md\n";
    return fails == (int)tests.size() ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> models;
    std::string file = std::string(TOOLS_DIR) + "/llm_sentences.txt";
    bool showPrompt = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--model" && i + 1 < argc) models.push_back(argv[++i]);
        else if (a == "--file" && i + 1 < argc) file = argv[++i];
        else if (a == "--show-prompt") showPrompt = true;
        else {
            std::cerr << "usage: llm_check [--model qwen2.5-coder:7b] [--model ...] [--file tools/llm_sentences.txt or tools/llm_sentences_holdout.txt] [--show-prompt]\n";
            return 1;
        }
    }
    if (models.empty()) models.push_back(LlmPlanner::kDefaultModel);

    OllamaClient probe;
    const std::string ver = probe.version();
    if (ver.empty()) { std::cerr << "Ollama is not running. Start the Ollama app, then try again.\n"; return 1; }
    std::cout << "Ollama " << ver << "\n";

    CommandRouter router;
    registerDefaultCommands(router);
    std::vector<Test> tests;
    if (!loadTests(file, router, tests) || tests.empty()) { std::cerr << "Could not read tests from " << file << "\n"; return 1; }
    std::cout << tests.size() << " test sentences\n";

    int bad = 0;
    for (const std::string& m : models) bad += runModel(m, tests, router, showPrompt, file);
    return bad ? 1 : 0;
}
