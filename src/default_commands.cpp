#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>  // only for the VK_* key codes

#include <cctype>

#include "actions.h"
#include "default_commands.h"
#include "file_finder.h"

// "black holes" -> "black+holes" for a search URL
static std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
        else if (c == ' ') out += '+';
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

// Web searches always open in Firefox (the user's choice); the search site depends on the command.
static void addSearch(CommandRouter& r, const char* name, const char* site, std::vector<std::string> prefixes,
                      const std::string& urlStart) {
    Command c;
    c.name = name;
    c.phrases = std::move(prefixes);  // longest first: equal scores keep the first prefix
    c.resolveText = [site, urlStart](const std::string& text) {
        std::string q = text;
        if (q.rfind("for ", 0) == 0) q = q.substr(4);  // "google for cats"
        TextAction a;
        if (q.empty()) { a.reason = "nothing to search for"; return a; }
        a.ok = true;
        a.label = std::string("Search ") + site + ": " + q;
        const std::string url = urlStart + urlEncode(q);
        a.run = [url] { actions::openWith("firefox.exe", url); };
        return a;
    };
    r.add(std::move(c));
}

void registerDefaultCommands(CommandRouter& r) {
    using Keys = std::vector<unsigned short>;
    using Phrases = std::vector<std::string>;

    auto key = [&r](const char* name, Phrases phrases, Keys keys, bool confirm = false) {
        r.add({name, std::move(phrases), [keys] { actions::keyCombo(keys); }, confirm});
    };
    // an app gets "open X", "launch X" and "start X" for every spoken name
    auto app = [&r](const char* name, const Phrases& spoken, const char* target) {
        Phrases phrases;
        for (const auto& s : spoken)
            for (const char* verb : {"open ", "launch ", "start "}) phrases.push_back(verb + s);
        r.add({name, std::move(phrases), [target] { actions::open(target); }, false});
    };

    // an exact level: "set volume to 30", "volume 30 percent", "volume to thirty"
    {
        Command c;
        c.name = "Set volume";
        c.phrases = {"set volume to num", "set volume num", "volume to num", "volume num",
                     "set volume at num", "volume at num", "change volume to num", "turn volume to num",
                     "make volume num"};
        c.runNumber = [](int percent) { actions::setVolume(percent); };
        c.minNumber = 0;
        c.maxNumber = 100;
        r.add(std::move(c));
    }

    // volume and media
    key("Volume down",     {"volume down", "decrease volume", "lower volume", "turn volume down", "quieter"}, {VK_VOLUME_DOWN});
    key("Mute / unmute",   {"mute", "unmute", "toggle mute", "mute sound", "mute audio", "mute volume"}, {VK_VOLUME_MUTE});
    key("Play / pause",    {"play", "pause", "play music", "pause music", "play some music", "resume music"}, {VK_MEDIA_PLAY_PAUSE});
    key("Next track",      {"next song", "next track", "skip song"}, {VK_MEDIA_NEXT_TRACK});
    key("Previous track",  {"previous song", "previous track", "last song"}, {VK_MEDIA_PREV_TRACK});

    // windows, tabs, screenshots
    key("Show desktop",    {"show desktop", "shown desktop", "minimize everything"}, {VK_LWIN, 'D'});
    key("Screenshot",      {"screenshot", "take screenshot", "take a screenshot"}, {VK_LWIN, VK_SNAPSHOT});  // Win+PrtSc: whole screen, saved to Pictures\Screenshots
    key("Next tab",        {"next tab"}, {VK_CONTROL, VK_NEXT});            // Ctrl+PageDown: always the tab to the right
    key("Previous tab",    {"previous tab"}, {VK_CONTROL, VK_PRIOR});   // Ctrl+PageUp: always the tab to the left
    key("Close tab",       {"close tab", "closed tab"}, {VK_CONTROL, 'W'});

    // scrolling
    r.add({"Scroll down", {"scroll down"}, [] { actions::scroll(-5); }, false});
    r.add({"Scroll up",   {"scroll up"},   [] { actions::scroll(5); }, false});

    // apps
    app("Open Chrome",        {"chrome", "google chrome"}, "chrome");
    app("Open Edge",          {"edge", "microsoft edge"}, "msedge");
    app("Open Notepad",       {"notepad"}, "notepad");
    app("Open Calculator",    {"calculator"}, "calc");
    app("Open File Explorer", {"file explorer", "explorer"}, "explorer");
    app("Open Settings",      {"settings"}, "ms-settings:");
    app("Open Task Manager",  {"task manager"}, "taskmgr");
    app("Open VS Code",       {"vs code", "vscode", "visual studio code", "code editor"}, "code.exe");
    app("Open Firefox",       {"firefox", "mozilla firefox", "fire fox"}, "firefox.exe");

    // websites (open in the default browser)
    app("Open YouTube",       {"youtube", "you tube"}, "https://www.youtube.com");
    app("Open GitHub",        {"github", "git hub"}, "https://github.com");
    app("Open Gmail",         {"gmail", "g mail", "my email", "my mail"}, "https://mail.google.com");

    // microphone, for every app. There is no "unmute mic" by voice: Vision can't hear you while it
    // is muted. Unmute with Ctrl+Alt+M or the MIC button.
    r.add({"Mute mic", {"mute mic", "mute microphone", "mute my mic", "mute my microphone",
                        "turn off mic", "turn off microphone", "mic off", "microphone off"},
           [] { actions::muteMic(); }, false});

    // browser and windows (redesign step 4, 28 Dec 2026: these were two-shape gesture codes)
    key("Refresh",         {"refresh", "reload", "refresh page", "reload page", "refresh the page"}, {VK_F5});
    key("Go back",         {"go back", "back", "go to previous page"}, {VK_MENU, VK_LEFT});
    key("Go forward",      {"go forward", "forward", "go to next page"}, {VK_MENU, VK_RIGHT});
    key("Switch window",   {"switch window", "switch windows", "alt tab", "other window", "last window"}, {VK_MENU, VK_TAB});
    key("Escape",          {"escape", "press escape", "close menu", "close the menu"}, {VK_ESCAPE});

    // gestures On / Off (needs the camera). "cursor on / off" is the old name, kept.
    r.add({"Gestures on", {"gestures on", "gesture on", "turn on gestures", "start gestures", "hand on",
                           "cursor on", "cursor mode on"},
           [] { actions::requestCursorMode(true); }, false});
    r.add({"Gestures off", {"gestures off", "gesture off", "turn off gestures", "stop gestures", "hand off",
                            "cursor off", "cursor mode off"},
           [] { actions::requestCursorMode(false); }, false});

    // type mode: everything said is typed until "stop typing" (or "stop"); gestures go Off meanwhile
    r.add({"Start typing", {"start typing", "type mode", "start type mode", "begin typing", "dictate", "start dictation"},
           [] { actions::setTypingMode(true); }, false});
    r.add({"Stop typing", {"stop typing", "end typing", "stop type mode", "stop dictation"},
           [] { actions::setTypingMode(false); }, false});
    // "Vision, stop": back to normal from anything (gestures Off, typing ended, scroll mode left)
    r.add({"Stop", {"stop", "stop everything", "cancel everything"},
           [] { actions::setTypingMode(false); actions::requestCursorMode(false); }, false});

    // risky: asks y/n first
    r.add({"Lock computer", {"lock computer", "log computer", "lock screen", "lock my computer"},
           [] { actions::lockScreen(); }, true});

    // ---- text commands: the words after the prefix are the search or the file name
    addSearch(r, "Search Google", "Google",
              {"search in firefox for", "search on google for", "search google for", "search firefox for",
               "search for", "look up", "google"},
              "https://www.google.com/search?q=");
    addSearch(r, "Search YouTube", "YouTube",
              {"search on youtube for", "search youtube for", "search you tube for", "search youtube",
               "youtube search"},
              "https://www.youtube.com/results?search_query=");
    addSearch(r, "Search GitHub", "GitHub",
              {"search on github for", "search github for", "search git hub for", "search github",
               "github search"},
              "https://github.com/search?q=");

    // "open file notes", "run this file setup": Desktop, Documents and Downloads.
    // Documents open straight away; programs and scripts ask for a spoken "yes" first.
    {
        Command c;
        c.name = "Open file";
        c.phrases = {"open this file", "run this file", "open my file", "open file", "run file",
                     "open document", "run program"};
        c.resolveText = [](const std::string& text) {
            TextAction a;
            const std::vector<FoundFile> found = findFilesBySpokenName(text, 2);
            if (found.empty() || found[0].score < 0.80f) {
                a.reason = "no file named \"" + text + "\" in Desktop, Documents or Downloads";
                if (!found.empty()) a.reason += " (closest: " + found[0].name + ")";
                return a;
            }
            if (found.size() > 1 && found[0].score - found[1].score < 0.05f) {
                a.reason = "two files match: " + found[0].name + " and " + found[1].name + "; say more of the name";
                return a;
            }
            const std::wstring path = found[0].path;
            a.ok = true;
            a.confirm = isProgramFile(path);
            a.label = std::string(a.confirm ? "Run program: " : "Open file: ") + found[0].name;
            a.run = [path] { actions::openPath(path); };
            return a;
        };
        r.add(std::move(c));
    }
}
