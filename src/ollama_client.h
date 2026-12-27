#pragma once
// Talks to a local Ollama server (http://127.0.0.1:11434) over plain HTTP on this machine only.
// Nothing leaves the laptop: Ollama runs the model locally. Uses WinHTTP, which is part of Windows.
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

class OllamaClient {
public:
    explicit OllamaClient(std::string host = "127.0.0.1", int port = 11434);

    // The server's version, e.g. "0.40.25"; empty if Ollama is not running.
    std::string version(int timeoutMs = 2000) const;

    struct Reply {
        bool ok = false;
        std::string content;   // the model's answer
        std::string error;     // why not, when ok is false
        double ms = 0;         // wall time of the whole request
        double loadMs = 0;     // part of it spent loading the model into memory (first use)
        double promptMs = 0, genMs = 0;
        int promptTokens = 0, genTokens = 0;
    };
    // One chat turn with no history. formatJson: a JSON schema the reply must follow (Ollama
    // "structured outputs"), or empty for free text. Temperature 0, so the same question gets
    // the same answer. keepAlive: how long Ollama keeps the model loaded afterwards.
    Reply chat(const std::string& model, const std::string& system, const std::string& user,
               const std::string& formatJson, int maxTokens = 200, int timeoutMs = 60000,
               const std::string& keepAlive = "30m") const;

    // Asks Ollama to free the model's memory now (keep_alive 0). False if Ollama could not be reached.
    bool unload(const std::string& model, int timeoutMs = 5000) const;

    // Memory the model uses while loaded (from /api/ps), in MB; -1 if it is not loaded.
    double loadedMB(const std::string& model) const;

    // Stops a request that is waiting on another thread (Vision closing while the model loads).
    // Every later request of this client and its copies fails at once with "cancelled".
    void cancel() const;

private:
    // POST (body non-empty) or GET; returns the HTTP body, or false on a connection error.
    bool request(const std::string& path, const std::string& body, int timeoutMs, std::string& out,
                 int& status, std::string& err) const;
    std::string host_;
    int port_;
    struct Live {  // shared by copies, so cancel() reaches the request in flight
        std::mutex mu;
        void* request = nullptr;  // the WinHTTP request in progress
        std::atomic<bool> cancelled{false};
    };
    std::shared_ptr<Live> live_ = std::make_shared<Live>();
};
