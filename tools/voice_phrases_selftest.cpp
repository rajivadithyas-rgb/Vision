// voice_phrases_selftest: the redesign step 4 phrases reach the right command, the old ones still do,
// nothing new steals an old phrase, and "stop typing" is told apart from dictated text. Dry run: nothing
// is pressed or typed. No microphone, no whisper.
#include <iostream>
#include <string>
#include <vector>

#include "actions.h"
#include "command_router.h"
#include "default_commands.h"
#include "voice_worker.h"

static int g_bad = 0;
static void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  pass  " : "  FAIL  ") << what << "\n";
    if (!ok) ++g_bad;
}

int main() {
    actions::setLive(false);
    CommandRouter r;
    registerDefaultCommands(r);
    auto runs = [&](const std::string& said) {
        const MatchResult m = r.match(said);
        return m.accepted && m.cmd ? m.cmd->name : "(nothing: " + m.reason + ")";
    };
    const std::vector<std::pair<std::string, std::string>> cases = {
        // new
        {"refresh", "Refresh"}, {"reload the page", "Refresh"},
        {"go back", "Go back"}, {"back", "Go back"},
        {"go forward", "Go forward"}, {"forward", "Go forward"},
        {"switch window", "Switch window"}, {"alt tab", "Switch window"},
        {"escape", "Escape"}, {"press escape", "Escape"},
        {"gestures on", "Gestures on"}, {"turn on gestures", "Gestures on"}, {"cursor on", "Gestures on"},
        {"gestures off", "Gestures off"}, {"cursor off", "Gestures off"},
        {"start typing", "Start typing"}, {"stop typing", "Stop typing"},
        {"stop", "Stop"},
        // old ones that sound close
        {"next tab", "Next tab"}, {"previous tab", "Previous tab"}, {"close tab", "Close tab"},
        {"play", "Play / pause"}, {"pause", "Play / pause"}, {"next song", "Next track"},
        {"scroll down", "Scroll down"}, {"mute mic", "Mute mic"}, {"open settings", "Open Settings"},
        {"show desktop", "Show desktop"},
    };
    std::cout << "phrases\n";
    for (const auto& [said, want] : cases) {
        const std::string got = runs(said);
        check(got == want, "\"" + said + "\" -> " + got + (got == want ? "" : "   (wanted " + want + ")"));
    }

    std::cout << "stop typing, while typing\n";
    check(isStopTyping("Stop typing."), "\"Stop typing.\" ends typing");
    check(isStopTyping("Vision, stop typing"), "\"Vision, stop typing\" ends typing");
    check(isStopTyping("stop dictation"), "\"stop dictation\" ends typing");
    check(isStopTyping("Vision, stop."), "\"Vision, stop.\" ends typing");
    check(!isStopTyping("Stop."), "a dictated \"Stop.\" is typed (no wake word)");
    check(!isStopTyping("I will stop typing this letter tomorrow"), "a sentence with \"stop typing\" in it is typed");
    check(!isStopTyping("Hello, how are you?"), "ordinary text is typed");

    std::cout << "the type-mode switch\n";
    actions::setTypingMode(false);
    r.route("start typing");  // dry run: keys are not sent, but the switch is flipped
    check(actions::typingMode(), "\"start typing\" turns type mode on (also in dry run)");
    r.route("stop");
    check(!actions::typingMode() && actions::takeGesturesRequest() == 2, "\"stop\" ends typing and turns gestures Off");

    std::cout << "locking closes Vision, but only for real\n";
    check(runs("lock computer") == "Lock computer", "\"lock computer\" is the lock command");
    for (const Command& c : r.commands())
        if (c.name == "Lock computer" && c.run) c.run();  // dry run: the PC is not locked
    check(!actions::quitRequested(), "in dry run the lock does nothing, so Vision stays open");

    std::cout << (g_bad ? "\nFAILED: " + std::to_string(g_bad) + "\n" : std::string("\nall passed\n"));
    return g_bad ? 1 : 0;
}
