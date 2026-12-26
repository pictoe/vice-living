// Vice Living - a copy of what's yours (v1.21, 2026-12-24): homes, cars, businesses, furniture, outfits, pets, savings and
// prices live in small files in the ViceLiving folder, inside the game folder. People delete a game folder to put a newer
// runner in its place, and lost everything with it. So once a day, as the game starts, those files are copied to
// Documents\Vice Living\backup\<game folder>\<day>; the last 14 days are kept. The installer copies the same way before
// it changes anything, and brings the newest copy into a game folder that has none (install.ps1: the same folder names).
// An empty file no-backup.txt in the ViceLiving folder turns this off.
#include "kerosene.h"

#include <shlobj.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#include <algorithm>
#include <cwctype>

namespace backup {
namespace {
// What the release itself brings, and what isn't worth keeping: every other .ini and .txt is the player's.
bool theirs(std::wstring name) {
    for (wchar_t& c : name) c = wchar_t(towlower(c));
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos || (name.substr(dot) != L".ini" && name.substr(dot) != L".txt")) return false;
    for (const wchar_t* n : {L"clothes.txt", L"clothes-street.txt", L"stores.txt", L"built-in.txt", L"salon.txt", L"looks.txt", L"furniture.txt", L"garages.txt", L"homes.txt", L"living.txt", L"locations.txt", L"mess-sets.txt", L"motels.txt",
                             L"objects.txt", L"peds.txt", L"pets.txt", L"vehicle-parts.txt", L"vehicles.txt", L"install-report.txt", L"setscan.txt", L"command.txt", L"no-backup.txt"})
        if (name == n) return false;
    return true;
}
std::vector<std::wstring> list(const std::wstring& pattern, bool dirs) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(pattern.c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == dirs && d.cFileName[0] != L'.') out.push_back(d.cFileName);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}
// "vodka-win64-3fa2": the game folder's name and four digits made from its whole path (install.ps1, Get-BackupName)
std::wstring folderName() {
    std::wstring p = util::moduleDir();  // ...\vodka-win64\mods\ .
    if (!p.empty()) p.pop_back();
    p = p.substr(0, p.find_last_of(L"\\/"));
    std::wstring leaf = p.substr(p.find_last_of(L"\\/") + 1);
    while (!leaf.empty() && leaf.back() == L':') leaf.pop_back();
    uint32_t h = 2166136261u;
    for (wchar_t c : p) h = (h ^ uint32_t(towlower(c))) * 16777619u;
    wchar_t four[8];
    swprintf_s(four, L"-%04x", h & 0xFFFF);
    return leaf + four;
}
bool isDay(const std::wstring& n) { return n.size() == 10 && n[4] == L'-' && n[7] == L'-' && iswdigit(n[0]) && iswdigit(n[9]); }
}  // namespace

void daily() {
    const std::wstring from = util::dataDir();
    if (util::fileExists(from + L"no-backup.txt")) return;
    std::vector<std::wstring> mine;
    for (const std::wstring& n : list(from + L"*", false))
        if (theirs(n)) mine.push_back(n);
    if (std::none_of(mine.begin(), mine.end(), [](const std::wstring& n) { return _wcsicmp(n.c_str(), L"models-own.txt") != 0; })) return;
    PWSTR docs = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) || !docs) return;
    std::wstring dir = docs;
    CoTaskMemFree(docs);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t day[16];
    swprintf_s(day, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    for (const std::wstring& part : {std::wstring(L"Vice Living"), std::wstring(L"backup"), folderName()}) CreateDirectoryW((dir += L"\\" + part).c_str(), nullptr);
    const std::wstring to = dir + L"\\" + day;
    if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES) return;  // today's is there already
    if (!CreateDirectoryW(to.c_str(), nullptr)) return util::log("backup: Windows doesn't let me write to Documents\\Vice Living (error %lu)", GetLastError());
    int done = 0;
    for (const std::wstring& n : mine) done += CopyFileW((from + n).c_str(), (to + L"\\" + n).c_str(), TRUE) != 0;
    util::log("backup: %d of %d files of yours copied to Documents\\Vice Living\\backup\\%s", done, int(mine.size()), util::toUtf8(folderName() + L"\\" + day).c_str());
    std::vector<std::wstring> days = list(dir + L"\\*", true);
    days.erase(std::remove_if(days.begin(), days.end(), [](const std::wstring& n) { return !isDay(n); }), days.end());
    for (size_t i = 0; i + 14 < days.size(); ++i) {  // only the daily ones, only the oldest, and only the files we put there
        const std::wstring old = dir + L"\\" + days[i];
        for (const std::wstring& n : list(old + L"\\*", false))
            if (theirs(n)) DeleteFileW((old + L"\\" + n).c_str());
        RemoveDirectoryW(old.c_str());
    }
}
}  // namespace backup
