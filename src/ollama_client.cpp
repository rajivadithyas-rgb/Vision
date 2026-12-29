#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <chrono>

#include "json_lite.h"
#include "ollama_client.h"

static std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

OllamaClient::OllamaClient(std::string host, int port) : host_(std::move(host)), port_(port) {}

bool OllamaClient::request(const std::string& path, const std::string& body, int timeoutMs, std::string& out,
                           int& status, std::string& err) const {
    out.clear();
    status = 0;
    HINTERNET s = WinHttpOpen(L"Vision/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) { err = "WinHttpOpen failed"; return false; }
    WinHttpSetTimeouts(s, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
    bool ok = false;
    HINTERNET c = WinHttpConnect(s, widen(host_).c_str(), (INTERNET_PORT)port_, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, body.empty() ? L"GET" : L"POST", widen(path).c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                    : nullptr;
    if (r) {  // register it, so cancel() on another thread can close it and end the wait
        std::lock_guard<std::mutex> lk(live_->mu);
        if (live_->cancelled) {
            WinHttpCloseHandle(r);
            r = nullptr;
        } else {
            live_->request = r;
        }
    }
    if (!r && live_->cancelled) {
        err = "cancelled";
    } else if (r) {
        const wchar_t* hdr = L"Content-Type: application/json\r\n";
        if (WinHttpSendRequest(r, body.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr, body.empty() ? 0 : (DWORD)-1L,
                               (LPVOID)(body.empty() ? nullptr : body.data()), (DWORD)body.size(), (DWORD)body.size(), 0) &&
            WinHttpReceiveResponse(r, nullptr)) {
            DWORD code = 0, len = sizeof code;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &code, &len, WINHTTP_NO_HEADER_INDEX);
            status = (int)code;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(r, &avail) || avail == 0) break;
                std::string buf(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(r, buf.data(), avail, &got) || got == 0) break;
                out.append(buf.data(), got);
            }
            ok = true;
        } else {
            const DWORD e = GetLastError();
            err = live_->cancelled ? "cancelled"
                  : e == ERROR_WINHTTP_TIMEOUT ? "Ollama did not answer in time"
                  : e == ERROR_WINHTTP_CANNOT_CONNECT ? "Ollama is not running (start the Ollama app)"
                                                      : "HTTP error " + std::to_string(e);
        }
    } else {
        err = "could not open the connection";
    }
    if (r) {  // close it unless cancel() already did
        std::lock_guard<std::mutex> lk(live_->mu);
        if (live_->request == r) {
            WinHttpCloseHandle(r);
            live_->request = nullptr;
        }
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

void OllamaClient::cancel() const {
    std::lock_guard<std::mutex> lk(live_->mu);
    live_->cancelled = true;
    if (live_->request) {
        WinHttpCloseHandle(live_->request);  // the waiting WinHTTP call returns with an error
        live_->request = nullptr;
    }
}

std::string OllamaClient::version(int timeoutMs) const {
    std::string out, err;
    int status = 0;
    if (!request("/api/version", "", timeoutMs, out, status, err) || status != 200) return {};
    json::Value v;
    if (!json::parse(out, v)) return {};
    return v["version"].str;
}

OllamaClient::Reply OllamaClient::chat(const std::string& model, const std::string& system, const std::string& user,
                                       const std::string& formatJson, int maxTokens, int timeoutMs,
                                       const std::string& keepAlive) const {
    Reply rep;
    std::string body = "{\"model\":" + json::quote(model) + ",\"stream\":false,\"think\":false,\"keep_alive\":" +
                       json::quote(keepAlive) + ",\"options\":{\"temperature\":0,\"seed\":1,\"num_predict\":" +
                       std::to_string(maxTokens) + "},\"messages\":[{\"role\":\"system\",\"content\":" + json::quote(system) +
                       "},{\"role\":\"user\",\"content\":" + json::quote(user) + "}]";
    if (!formatJson.empty()) body += ",\"format\":" + formatJson;
    body += "}";

    const auto t0 = std::chrono::steady_clock::now();
    std::string out;
    int status = 0;
    const bool sent = request("/api/chat", body, timeoutMs, out, status, rep.error);
    rep.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!sent) return rep;
    json::Value v;
    if (!json::parse(out, v)) { rep.error = "unreadable reply from Ollama"; return rep; }
    if (status != 200) {
        rep.error = v["error"].isString() ? v["error"].str : "HTTP status " + std::to_string(status);
        return rep;
    }
    rep.content = v["message"]["content"].str;
    rep.loadMs = v["load_duration"].num / 1e6;  // Ollama reports nanoseconds
    rep.promptMs = v["prompt_eval_duration"].num / 1e6;
    rep.genMs = v["eval_duration"].num / 1e6;
    rep.promptTokens = (int)v["prompt_eval_count"].num;
    rep.genTokens = (int)v["eval_count"].num;
    rep.ok = true;
    return rep;
}

bool OllamaClient::unload(const std::string& model, int timeoutMs) const {
    std::string out, err;
    int status = 0;
    return request("/api/generate", "{\"model\":" + json::quote(model) + ",\"keep_alive\":0}", timeoutMs, out, status, err) &&
           status == 200;
}

double OllamaClient::loadedMB(const std::string& model) const {
    std::string out, err;
    int status = 0;
    if (!request("/api/ps", "", 3000, out, status, err) || status != 200) return -1;
    json::Value v;
    if (!json::parse(out, v)) return -1;
    for (const auto& m : v["models"].arr)
        if (m["name"].str == model || m["model"].str == model) return m["size"].num / (1024.0 * 1024.0);
    return -1;
}
