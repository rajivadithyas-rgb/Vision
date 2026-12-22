#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>  // only for the VK_* key codes

#include "actions.h"
#include "default_commands.h"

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

    // volume and media
    key("Volume up",       {"volume up", "increase volume", "turn volume up", "louder"}, {VK_VOLUME_UP});
    key("Volume down",     {"volume down", "decrease volume", "lower volume", "turn volume down", "quieter"}, {VK_VOLUME_DOWN});
    key("Mute / unmute",   {"mute", "unmute", "toggle mute", "mute sound", "mute audio", "mute volume"}, {VK_VOLUME_MUTE});
    key("Play / pause",    {"play", "pause", "play music", "pause music", "play some music", "resume music"}, {VK_MEDIA_PLAY_PAUSE});
    key("Next track",      {"next song", "next track", "skip song"}, {VK_MEDIA_NEXT_TRACK});
    key("Previous track",  {"previous song", "previous track", "last song"}, {VK_MEDIA_PREV_TRACK});

    // windows, tabs, screenshots
    key("Show desktop",    {"show desktop", "shown desktop", "minimize everything"}, {VK_LWIN, 'D'});
    key("Screenshot",      {"screenshot", "take screenshot", "take a screenshot"}, {VK_LWIN, VK_SHIFT, 'S'});
    key("Next tab",        {"next tab"}, {VK_CONTROL, VK_TAB});
    key("Previous tab",    {"previous tab"}, {VK_CONTROL, VK_SHIFT, VK_TAB});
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

    // risky: asks y/n first
    r.add({"Lock computer", {"lock computer", "log computer", "lock screen", "lock my computer"},
           [] { actions::lockScreen(); }, true});
}
