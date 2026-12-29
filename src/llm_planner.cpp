#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>  // Sleep

#include <algorithm>

#include "actions.h"
#include "json_lite.h"
#include "llm_planner.h"

bool LlmPlanner::repeatable(const std::string& c) {
    for (const char* n : {"Scroll down", "Scroll up", "Next tab", "Previous tab", "Volume down", "Next track", "Previous track"})
        if (c == n) return true;
    return false;
}

// What a command does, for commands whose name alone the model mixed up in llm_check.
static const char* describe(const std::string& c) {
    static const std::pair<const char*, const char*> kWhat[] = {
        {"Mute / unmute", "Turns all the laptop's sound (speakers, music, videos) off, or back on."},
        {"Mute mic", "Stops Vision listening to the microphone. Not for sound the person hears."},
        {"Play / pause", "Pauses or resumes music or video. Only when the person asks to pause, stop or carry on."},
        {"Scroll up", "Moves the page up, towards the top."},
        {"Scroll down", "Moves the page down, towards the bottom."},
        {"Open Gmail", "Opens the person's email inbox."},
        {"Open Task Manager", "Shows the running programs and what is slowing the laptop."},
        {"Lock computer", "Locks the laptop so a password is needed to use it."},
        {"Gestures on", "Turns on hand control in front of the camera: the finger moves the mouse pointer, hand signs click, scroll and switch tabs."},
        {"Gestures off", "Turns hand control off: the finger stops moving the mouse pointer."},
    };
    for (const auto& [name, what] : kWhat)
        if (c == name) return what;
    return nullptr;
}

LlmPlanner::LlmPlanner(const CommandRouter& router, std::string model, OllamaClient client)
    : router_(router), model_(std::move(model)), client_(std::move(client)) {
    // the command list, with a few of each command's phrases as examples
    std::string list, names;
    for (const Command& c : router_.commands()) {
        list += "- " + c.name + ": ";
        if (const char* what = describe(c.name)) list += std::string(what) + " ";
        if (c.runNumber) list += "needs number (" + std::to_string(c.minNumber) + "-" + std::to_string(c.maxNumber) + "). ";
        if (c.resolveText) list += "needs text. ";
        if (repeatable(c.name)) list += "repeatable (times). ";
        if (c.confirm) list += "asks for a yes first. ";
        list += "Said like: ";
        for (size_t i = 0; i < c.phrases.size() && i < 3; ++i) {
            std::string p = c.phrases[i];
            if (c.runNumber) { const size_t k = p.find("num"); if (k != std::string::npos) p.replace(k, 3, "50"); }
            list += (i ? ", \"" : "\"") + p + (c.resolveText ? " ...\"" : "\"");
        }
        list += "\n";
        names += (names.empty() ? "" : ",") + json::quote(c.name);
    }
    list += std::string("- ") + kTypeText + ": needs text. Types the text into the window in front, e.g. after opening Notepad.\n";
    names += "," + json::quote(kTypeText);

    system_ =
        "You turn one spoken request into commands for Vision, a program that controls a Windows laptop. "
        "The request was heard by speech recognition, so it may have small mistakes.\n"
        "Rules:\n"
        "1. Use only commands from the list below, with their exact names.\n"
        "2. People rarely use the example wording. Pick the command whose effect is what the person wants, "
        "however they say it. For example \"bin this window's tab\" is Close tab, \"next song please\" is Next track, "
        "\"I have to add up some numbers\" is Open Calculator, \"bring the page lower\" is Scroll down, "
        "\"freeze the screen so nobody can use it\" is Lock computer.\n"
        "3. Reply with no steps, {\"steps\":[]}, when no command on the list does what they want: questions, chat, "
        "comments, and things the list cannot do (for example shutting down, deleting files, sending messages, "
        "installing programs). A comment about what is playing or on screen is chat, not a request: do nothing. "
        "Do not pick a command just because it shares a word with the request.\n"
        "4. Use several steps (at most 3) only when the person asks for several things, in the order they said them. "
        "Search Google, Search YouTube and Search GitHub open the browser and the website themselves: never put "
        "Open Firefox, Open Chrome, Open YouTube or any other Open step before them. A command that is not repeatable "
        "but is asked for two or three times is that many steps.\n"
        "5. Set volume: number is the new level 0-100. Use the current volume if given: \"a bit louder\" is about 10 more, "
        "\"much louder\" about 30 more, and the same for quieter. A complaint that it is too loud means lower it; "
        "too quiet means raise it.\n"
        "6. Search and Open file commands: text is only the search words or the file name. Type text: text is exactly what to type.\n"
        "7. Repeatable commands: times is how many times (1-10); \"a lot\" is 5, otherwise 1 unless a number is said.\n"
        "Reply with JSON only, in this shape: {\"steps\":[{\"command\":\"<exact name>\"}]}, adding \"number\", \"text\" or "
        "\"times\" to a step only when that command needs it. Examples:\n"
        "\"next song please\" -> {\"steps\":[{\"command\":\"Next track\"}]}\n"
        "\"turn it right down and open the calculator\" (current volume 60%) -> "
        "{\"steps\":[{\"command\":\"Set volume\",\"number\":20},{\"command\":\"Open Calculator\"}]}\n"
        "\"what is the capital of France\" -> {\"steps\":[]}\n"
        "Commands:\n" + list;

    schema_ = "{\"type\":\"object\",\"properties\":{\"steps\":{\"type\":\"array\",\"maxItems\":" + std::to_string(kMaxSteps) +
              ",\"items\":{\"type\":\"object\",\"properties\":{\"command\":{\"type\":\"string\",\"enum\":[" + names +
              "]},\"number\":{\"type\":\"integer\"},\"text\":{\"type\":\"string\"},\"times\":{\"type\":\"integer\"}},"
              "\"required\":[\"command\"]}}},\"required\":[\"steps\"]}";
}

const Command* LlmPlanner::find(const std::string& name) const {
    for (const Command& c : router_.commands())
        if (c.name == name) return &c;
    return nullptr;
}

Plan LlmPlanner::plan(const std::string& heard, const std::string& context) const {
    Plan p;
    const std::string user = (context.empty() ? "" : context + "\n") + "Request: " + heard;
    p.reply = client_.chat(model_, system_, user, schema_, 200, timeoutMs, keepAlive);
    p.raw = p.reply.content;
    if (!p.reply.ok) { p.reason = p.reply.error; return p; }
    json::Value v;
    if (!json::parse(p.reply.content, v) || !v["steps"].isArray()) { p.reason = "the model's reply was not valid"; return p; }
    if (v["steps"].arr.empty()) { p.reason = "the model found no matching command"; return p; }
    if ((int)v["steps"].arr.size() > kMaxSteps) { p.reason = "too many steps"; return p; }

    for (const json::Value& s : v["steps"].arr) {
        PlanStep st;
        st.command = s["command"].str;
        const Command* c = find(st.command);
        if (!c && st.command != kTypeText) { p.reason = "unknown command \"" + st.command + "\""; return p; }
        if (c && c->runNumber) {
            if (!s["number"].isNumber()) { p.reason = st.command + " without a number"; return p; }
            st.number = (int)s["number"].num;
            if (st.number < c->minNumber || st.number > c->maxNumber) {
                st.number = std::clamp(st.number, c->minNumber, c->maxNumber);  // "much louder" past 100
            }
        }
        if (!c || c->resolveText) {
            st.text = s["text"].str;
            if (st.text.find_first_not_of(" \t") == std::string::npos) { p.reason = st.command + " without text"; return p; }
        }
        if (repeatable(st.command) && s["times"].isNumber()) st.times = std::clamp((int)s["times"].num, 1, kMaxTimes);
        p.steps.push_back(st);
    }
    // The model often adds an Open step (Open YouTube, Open Chrome, Open File Explorer) before a search or
    // Open file, though those open what they need themselves and the prompt says so. Drop it here.
    auto opensItself = [](const std::string& c) { return c.rfind("Search ", 0) == 0 || c == "Open file"; };
    for (size_t i = 0; i + 1 < p.steps.size();) {
        const std::string& c = p.steps[i].command;
        if (c.rfind("Open ", 0) == 0 && !opensItself(c) && opensItself(p.steps[i + 1].command))
            p.steps.erase(p.steps.begin() + i);
        else
            ++i;
    }
    for (size_t i = 0; i < p.steps.size(); ++i) {
        const PlanStep& s = p.steps[i];
        if (i) p.label += ", then ";
        p.label += s.command;
        if (s.number >= 0) p.label += " " + std::to_string(s.number);
        if (!s.text.empty()) p.label += ": " + s.text;
        if (s.times > 1) p.label += " x" + std::to_string(s.times);
    }
    p.ok = true;
    return p;
}

bool LlmPlanner::prepare(Plan& p) const {
    if (!p.ok) return false;
    std::vector<std::function<void()>> runs;
    p.confirm = false;
    for (const PlanStep& s : p.steps) {
        const Command* c = find(s.command);
        if (!c) {  // Type text
            const std::string t = s.text;
            runs.push_back([t] { actions::typeText(t); });
            continue;
        }
        p.confirm = p.confirm || c->confirm;
        if (c->runNumber) {
            const int n = s.number;
            auto f = c->runNumber;
            runs.push_back([f, n] { f(n); });
        } else if (c->resolveText) {
            TextAction a = c->resolveText(s.text);
            if (!a.ok) { p.reason = a.reason; p.ok = false; return false; }
            p.confirm = p.confirm || a.confirm;
            runs.push_back(a.run);
        } else {
            auto f = c->run;
            const int times = s.times;
            runs.push_back([f, times] {
                for (int i = 0; i < times; ++i) {
                    if (i) Sleep(120);
                    f();
                }
            });
        }
    }
    const std::vector<PlanStep> steps = p.steps;
    p.run = [runs, steps] {
        for (size_t i = 0; i < runs.size(); ++i) {
            // give an app time to open before typing into it; a short gap otherwise
            if (i) Sleep(steps[i].command == kTypeText ? 1500 : 300);
            runs[i]();
        }
    };
    return true;
}
