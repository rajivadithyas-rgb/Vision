// Checks the rules for the local LLM fallback in VoiceSession, with a fake LLM (no Ollama, no mic):
//   - a sentence that matches a phrase never goes to the LLM
//   - an unmatched sentence does, and its plan runs
//   - a plan with a risky step asks for "yes" first, and "no" cancels it
//   - never in strict mode (the PC was playing sound) and never for unclear speech
//   - when the LLM has no answer, Vision says "Didn't catch that." as before
//   - the repeat guard also covers LLM plans
// With --real it also sends a few sentences to the real model through the whole session (dry run).
//   voice_llm_selftest [--real] [--cancel]
// With --cancel it checks that closing Vision while the model loads stops the load at once (needs Ollama).
#include <chrono>
#include <iostream>
#include <thread>
#include <string>

#include "actions.h"
#include "command_router.h"
#include "default_commands.h"
#include "llm_planner.h"
#include "voice_session.h"

static int g_fails = 0;
static void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  pass  " : "  FAIL  ") << what << "\n";
    if (!ok) ++g_fails;
}

int main(int argc, char** argv) {
    const bool real = argc > 1 && std::string(argv[1]) == "--real";
    if (argc > 1 && std::string(argv[1]) == "--cancel") {
        // Start loading the model with a long limit, cancel after 2 s from another thread: the
        // request must end within a second, with "cancelled", and later requests fail at once.
        OllamaClient client;
        if (client.version().empty()) { std::cout << "Ollama is not running\n"; return 1; }
        OllamaClient().unload(LlmPlanner::kDefaultModel);  // start from "not loaded"
        std::thread canceller([client] { std::this_thread::sleep_for(std::chrono::seconds(2)); client.cancel(); });
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = client.chat(LlmPlanner::kDefaultModel, "", "hello", "", 10, 180000, "-1m");
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        canceller.join();
        std::cout << "  request ended after " << s << " s: " << (r.ok ? "ok" : r.error) << "\n";
        check(!r.ok && r.error == "cancelled" && s < 3.0, "a load in progress stops within 1 s of cancel()");
        const auto r2 = client.chat(LlmPlanner::kDefaultModel, "", "hello", "", 10, 180000, "-1m");
        check(!r2.ok && r2.error == "cancelled", "later requests of a cancelled client fail at once");
        check(OllamaClient().unload(LlmPlanner::kDefaultModel), "a fresh client can still unload the model");
        std::cout << (g_fails ? "SOME CHECKS FAILED\n" : "all passed\n");
        return g_fails ? 1 : 0;
    }
    actions::setLive(false);  // nothing is pressed, whatever happens
    CommandRouter router;
    registerDefaultCommands(router);

    VoiceSession s(router);
    int asked = 0, ran = 0, thinking = 0;
    Plan next;  // what the fake LLM answers
    s.askLlm = [&](const std::string&) { ++asked; return next; };
    s.onThinking = [&] { ++thinking; };
    auto plan = [&](const std::string& label, bool confirm) {
        Plan p;
        p.ok = true;
        p.label = label;
        p.confirm = confirm;
        p.run = [&] { ++ran; };
        return p;
    };
    long long t = 0;
    auto say = [&](const std::string& text, float conf = 0.9f) {
        t += 5000;
        s.handle(text, conf, 0.05f, t);
    };

    std::cout << "fake LLM:\n";
    next = plan("Show desktop", false);
    say("vision next tab");
    check(asked == 0 && s.lastOutcome.rfind("ran: Next tab", 0) == 0, "a listed phrase runs without asking the LLM");

    say("vision take me to the desktop");
    check(asked == 1 && thinking == 1 && ran == 1 && s.lastOutcome == "llm_ran: Show desktop",
          "an unmatched sentence goes to the LLM and its plan runs");

    next = plan("Lock computer", true);
    say("vision secure my laptop");
    check(ran == 1 && s.state() == VoiceSession::State::AwaitingConfirm && s.lastReply == "Lock computer?",
          "a risky LLM plan asks for yes first");
    say("yes");
    check(ran == 2 && s.lastOutcome == "llm_confirmed_ran: Lock computer", "\"yes\" runs it");

    say("vision secure my laptop");
    say("no");
    check(ran == 2 && s.lastOutcome == "cancelled", "\"no\" cancels it");

    const int before = asked;
    s.strict = true;
    say("vision take me to the desktop");
    s.strict = false;
    check(asked == before && s.lastOutcome.rfind("strict_", 0) != 0 && s.lastOutcome.find("rejected") != std::string::npos,
          "strict mode (PC playing sound): the LLM is not asked");

    say("vision take me to the desktop", 0.1f);
    check(asked == before && s.lastOutcome.find("low speech confidence") != std::string::npos,
          "unclear speech: the LLM is not asked");

    say("take me to the desktop");
    check(asked == before && s.lastOutcome == "ignored_no_wake", "no wake word: nothing, as before");

    next = Plan{};
    next.reason = "the model found no matching command";
    say("vision what time is it");
    check(asked == before + 1 && s.lastReply == "Didn't catch that." && s.lastOutcome.rfind("llm_rejected", 0) == 0,
          "no answer from the LLM: \"Didn't catch that.\"");

    next = plan("Show desktop", false);
    s.handle("vision take me to the desktop", 0.9f, 0.05f, t += 5000);
    const int ranBefore = ran;
    s.handle("vision show me the desktop now", 0.9f, 0.05f, t += 500);
    check(ran == ranBefore && s.lastOutcome.find("ignored_repeat") != std::string::npos,
          "the repeat guard covers LLM plans too");

    s.askLlm = nullptr;
    say("vision take me to the desktop");
    check(s.lastOutcome.rfind("rejected", 0) == 0 && s.lastReply == "Didn't catch that.",
          "without the LLM (Ollama off) it rejects as before");

    s.llmLoading = true;
    say("vision take me to the desktop");
    check(s.lastReply == "Still loading. Try again in a moment." && s.lastOutcome.rfind("rejected_llm_loading", 0) == 0,
          "while the model loads it says so");
    say("vision next tab");
    check(s.lastOutcome.rfind("ran: Next tab", 0) == 0, "... and listed phrases still run meanwhile");
    s.llmLoading = false;

    if (real) {
        std::cout << "\nreal model (" << LlmPlanner::kDefaultModel << ", dry run):\n";
        LlmPlanner planner(router, LlmPlanner::kDefaultModel);
        VoiceSession r(router);
        r.askLlm = [&](const std::string& heard) {
            Plan p = planner.plan(heard, "Current volume: 40%.");
            if (p.ok) planner.prepare(p);
            return p;
        };
        r.log = [](const std::string& line) { std::cout << "    " << line << "\n"; };
        long long rt = 0;
        for (const char* text : {"vision hide all my windows", "vision lock it up I'm leaving", "yes",
                                 "vision I like this song", "vision search youtube for cat videos and turn it up"}) {
            std::cout << "  \"" << text << "\"\n";
            r.handle(text, 0.9f, 0.05f, rt += 3000);  // inside the 8 s window for "yes"
        }
    }

    std::cout << (g_fails ? "\nFAILED: " + std::to_string(g_fails) + "\n" : "\nall passed\n");
    return g_fails ? 1 : 0;
}
