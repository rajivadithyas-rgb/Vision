#pragma once
// Finds a file by a spoken name in the user's Desktop, Documents and Downloads folders
// (and their subfolders, a few levels deep). Read-only: it never opens anything itself.
#include <string>
#include <vector>

struct FoundFile {
    std::wstring path;   // full path, for opening
    std::string name;    // file name as shown to the user (UTF-8)
    float score = 0.f;   // 0..1 similarity between the spoken words and the name
};

// Best matches first (at most `count`). The spoken text is compared with the file name both
// with and without its extension, so "report", "report pdf" and "report.pdf" all work.
std::vector<FoundFile> findFilesBySpokenName(const std::string& spoken, size_t count = 2);

// True for files that run code when opened: programs, scripts, installers, shortcuts.
bool isProgramFile(const std::wstring& path);
