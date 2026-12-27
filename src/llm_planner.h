#pragma once
// The local LLM fallback for voice: when a sentence matches none of Vision's phrases, a local model
// (through Ollama) may pick what to do, but only from Vision's own commands. The reply is forced
// into a fixed JSON shape whose command names are an exact list, so the model cannot invent an
// action or run anything else. Commands that ask for a spoken "yes" still do.
#include <functional>
#include <string>
#include <vector>

#include "command_router.h"
#include "ollama_client.h"

struct PlanStep {
    std::string command;  // a Command::name from the router, or "Type text"
    int number = -1;      // Set volume
    std::string text;     // search words, a file name, or the text to type
    int times = 1;        // for repeatable commands (scroll, next tab, ...)
};

struct Plan {
    bool ok = false;                 // the model asked for at least one valid step
    std::vector<PlanStep> steps;
    std::string label;               // e.g. "Open Notepad, then Type text: hello"
    std::string reason;              // why not, when ok is false
    std::string raw;                 // the model's reply, for logs
    OllamaClient::Reply reply;       // timing
    bool confirm = false;            // a step needs a spoken "yes" (set by prepare)
    std::function<void()> run;       // set by prepare
};

class LlmPlanner {
public:
    static constexpr const char* kTypeText = "Type text";
    static constexpr int kMaxSteps = 3, kMaxTimes = 10;
    // Chosen on 26 Dec 2026 from llm_check: as accurate as qwen3:4b (about 82%) and twice as fast on this laptop.
    static constexpr const char* kDefaultModel = "qwen2.5-coder:7b";

    LlmPlanner(const CommandRouter& router, std::string model, OllamaClient client = OllamaClient());

    // How long Ollama keeps the model loaded after a request ("30m"; "-1m" = until unloaded).
    std::string keepAlive = "30m";
    int timeoutMs = 60000;          // per request; the start-up warm-up uses longer (the model may still be loading)

    // Asks the model. context: facts the model may need, e.g. "Current volume: 40%".
    // Does not run anything and does not touch the disk.
    Plan plan(const std::string& heard, const std::string& context = "") const;

    // Turns an ok plan into something runnable: looks up files and searches, and sets confirm
    // when any step needs a spoken "yes". False (with plan.reason) if a step can't be done.
    bool prepare(Plan& p) const;

    const std::string& model() const { return model_; }
    const OllamaClient& client() const { return client_; }
    const std::string& systemPrompt() const { return system_; }

    static bool repeatable(const std::string& command);

private:
    const Command* find(const std::string& name) const;
    const CommandRouter& router_;
    std::string model_;
    OllamaClient client_;
    std::string system_, schema_;
};
