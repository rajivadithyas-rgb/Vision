#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cwctype>

#include "command_router.h"
#include "file_finder.h"

static constexpr int kMaxDepth = 3;          // Desktop\a\b\c
static constexpr size_t kMaxEntries = 20000; // stop scanning after this many files and folders

static std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

// "My_Report-2024.pdf" -> "my report 2024 pdf" (same cleanup as spoken text: words only)
static std::string speakable(const std::string& s) {
    std::string t;
    for (unsigned char c : s) t += std::isalnum(c) ? (char)std::tolower(c) : ' ';
    std::string out;
    bool space = true;
    for (char c : t) {
        if (c == ' ') { if (!space) out += ' '; space = true; }
        else { out += c; space = false; }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    CoTaskMemFree(p);
    return out;
}

static bool skipFolder(const std::wstring& name) {
    static const wchar_t* skip[] = {L"node_modules", L".git", L"build", L"__pycache__", L".vs", L".vscode"};
    if (!name.empty() && name[0] == L'.') return true;
    for (const wchar_t* s : skip) if (_wcsicmp(name.c_str(), s) == 0) return true;
    return false;
}

static void scan(const std::wstring& dir, int depth, size_t& seen, const std::string& spoken,
                 std::vector<FoundFile>& out) {
    if (depth > kMaxDepth || seen >= kMaxEntries) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (++seen >= kMaxEntries) break;
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
        const std::wstring full = dir + L"\\" + name;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!skipFolder(name)) scan(full, depth + 1, seen, spoken, out);
            continue;
        }
        const std::string utf8 = toUtf8(name);
        const size_t dot = utf8.find_last_of('.');
        const std::string stem = dot == std::string::npos ? utf8 : utf8.substr(0, dot);
        const float s = std::max(CommandRouter::similarity(spoken, speakable(stem)),
                                 CommandRouter::similarity(spoken, speakable(utf8)));
        if (s > 0.5f) out.push_back({full, utf8, s});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

std::vector<FoundFile> findFilesBySpokenName(const std::string& spokenRaw, size_t count) {
    std::string spoken = speakable(spokenRaw);
    // "open file called notes" / "named notes"
    for (const char* lead : {"called ", "named "})
        if (spoken.rfind(lead, 0) == 0) spoken = spoken.substr(std::char_traits<char>::length(lead));
    std::vector<FoundFile> found;
    if (spoken.empty()) return found;

    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    size_t seen = 0;
    for (const KNOWNFOLDERID* id : {&FOLDERID_Desktop, &FOLDERID_Documents, &FOLDERID_Downloads}) {
        const std::wstring root = knownFolder(*id);
        if (!root.empty()) scan(root, 0, seen, spoken, found);
    }
    if (SUCCEEDED(init)) CoUninitialize();

    std::sort(found.begin(), found.end(), [](const FoundFile& a, const FoundFile& b) { return a.score > b.score; });
    if (found.size() > count) found.resize(count);
    return found;
}

bool isProgramFile(const std::wstring& path) {
    static const wchar_t* risky[] = {L"exe", L"bat", L"cmd", L"com", L"ps1", L"psm1", L"vbs", L"vbe", L"js",
                                     L"jse", L"wsf", L"wsh", L"msi", L"msix", L"msp", L"appx", L"scr",
                                     L"lnk", L"pif", L"cpl", L"hta", L"reg", L"jar", L"py", L"pyw", L"ahk"};
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return true;  // no extension: be careful
    std::wstring ext = path.substr(dot + 1);
    for (auto& c : ext) c = (wchar_t)std::towlower(c);
    for (const wchar_t* r : risky) if (ext == r) return true;
    return false;
}
