// Vice Living - a copy of what's yours (v1.21, 2026-12-24): homes, cars, businesses, furniture, outfits, pets, savings and
// prices live in small files in the ViceLiving folder, inside the game folder. People delete a game folder to put a newer
// runner in its place, and lost everything with it. So once a day, as the game starts, those files are copied to
// Documents\Vice Living\backup\<game folder>\<day>; the last 14 days are kept. The installer copies the same way before
// it changes anything, and brings the newest copy into a game folder that has none (install.ps1: the same folder names).
// An empty file no-backup.txt in the ViceLiving folder turns this off.
#include "backup.h"

#include "kerosene.h"
#include "worlds.h"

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
    for (const wchar_t* n : {L"clothes.txt", L"clothes-street.txt", L"stores.txt", L"built-in.txt", L"acts.txt", L"lamps.txt", L"salon.txt", L"looks.txt", L"interiors.txt", L"furniture.txt", L"garages.txt", L"homes.txt", L"living.txt", L"hideouts.txt", L"counters.txt", L"locations.txt", L"mess-sets.txt", L"motels.txt",
                             L"objects.txt", L"peds.txt", L"pets.txt", L"vehicle-parts.txt", L"vehicles.txt", L"install-report.txt", L"setscan.txt", L"command.txt", L"no-backup.txt", L"own-pictures.txt", L"vi-homes.txt", L"backup.ini"})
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
constexpr std::pair<const wchar_t*, const wchar_t*> kAddon[] = {{L"", L"*.txt"}, {L"designs\\", L"*.txt"}, {L"pictures\\", L"*.jpg"}};  // what the game writes into an add-on
std::wstring root() {  // Documents\Vice Living\backup\ ("": Windows doesn't say where)
    util::Ini t;
    t.load(util::dataDir() + L"backup.ini");
    if (!t.get("root").empty()) return util::toWide(t.get("root")) + L"\\";  // (tests)
    PWSTR docs = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) || !docs) return L"";
    const std::wstring dir = docs;
    CoTaskMemFree(docs);
    return dir + L"\\Vice Living\\backup\\";
}
struct Has { int homes = 0, cars = 0, places = 0; int all() const { return homes + cars + places; } };
Has has(const std::wstring& dir) {
    Has h;
    const auto owned = [&](const wchar_t* f) { int n = 0; for (const std::string& l : util::readLines(dir + f)) { const std::string t = util::trim(l); n += t.compare(0, 4, "own.") == 0 && t.size() > 6 && t.compare(t.size() - 2, 2, "=1") == 0; } return n; };
    h.homes = owned(L"homes.ini"), h.places = owned(L"businesses.ini");
    for (const std::string& l : util::readLines(dir + L"garage.txt")) h.cars += !util::trim(l).empty() && l[0] != '#';
    return h;
}
bool g_brought = false;
struct Found { std::wstring dir; std::string from, day; Has has; } g_found;
bool dated(const std::wstring& n) { return n.size() >= 10 && n[4] == L'-' && n[7] == L'-' && iswdigit(n[0]) && iswdigit(n[9]); }  // (the installer's have the time behind the day)
void look() {
    g_found = Found{};
    if (has(util::dataDir()).all()) return;
    const std::wstring all = root();
    if (all.empty()) return;
    std::wstring best;
    for (const std::wstring& f : list(all + L"*", true)) {
        const std::vector<std::wstring> days = list(all + f + L"\\*", true);
        for (auto d = days.rbegin(); d != days.rend(); ++d) {
            if (!dated(*d)) continue;
            if (*d <= best) break;  // (a newer one is known)
            const std::wstring dir = all + f + L"\\" + *d + L"\\";
            const Has h = has(dir);
            if (!h.all()) continue;
            const size_t cut = f.find_last_of(L'-');
            best = *d, g_found = {dir, util::toUtf8(f.substr(0, cut)), util::toUtf8(d->substr(0, 10)), h};
            break;
        }
    }
    if (!g_found.dir.empty()) util::log("backup: nothing owned here; a copy of %s from the folder %s has %d homes, %d cars, %d places", g_found.day.c_str(), g_found.from.c_str(), g_found.has.homes, g_found.has.cars, g_found.has.places);
}
int copyAll(const std::wstring& from, const std::wstring& to, const std::wstring& sub, int deep) {  // our own small files only: .ini and .txt, and an add-on's pictures
    int n = 0;
    for (const std::wstring& f : list(from + sub + L"*", false)) {
        const bool picture = f.size() > 4 && _wcsicmp(f.c_str() + f.size() - 4, L".jpg") == 0;
        if (sub == L"my-pictures\\") continue;  // (pictures(), below)
        if (sub.empty() ? !theirs(f) : !picture && !theirs(f) && f.find(L".txt") == std::wstring::npos) continue;
        n += CopyFileW((from + sub + f).c_str(), (to + sub + f).c_str(), FALSE) != 0;
    }
    if (deep > 0)
        for (const std::wstring& d : list(from + sub + L"*", true)) {
            if (sub.empty() && d != L"designs" && d != L"addons" && d != L"worlds") continue;
            CreateDirectoryW((to + sub + d).c_str(), nullptr);
            n += copyAll(from, to, sub + d + L"\\", deep - 1);
        }
    return n;
}
// Their own pictures on the wall (v1.28), with the list of which hangs in which frame: one copy beside the days, not one for each.
int pictures(const std::wstring& from, const std::wstring& to) {
    int n = 0;
    for (const std::wstring& f : list(from + L"*", false)) {
        WIN32_FILE_ATTRIBUTE_DATA a{}, b{};
        if (!GetFileAttributesExW((from + f).c_str(), GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow > 20u << 20) continue;
        if (GetFileAttributesExW((to + f).c_str(), GetFileExInfoStandard, &b) && a.nFileSizeLow == b.nFileSizeLow && CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime) == 0) continue;
        CreateDirectoryW(to.c_str(), nullptr);
        n += CopyFileW((from + f).c_str(), (to + f).c_str(), FALSE) != 0;
    }
    return n;
}
bool isDay(const std::wstring& n) { return n.size() == 10 && n[4] == L'-' && n[7] == L'-' && iswdigit(n[0]) && iswdigit(n[9]); }
}  // namespace

bool brought() { return g_brought; }
bool found() { return !g_found.dir.empty(); }
std::string json() {
    if (!found()) return "";
    std::string from;
    for (char c : g_found.from) if (c != '"' && c != '\\' && (unsigned char)c >= 32) from += c;
    return util::fmt(",\"bring\":{\"from\":\"%s\",\"day\":\"%s\",\"homes\":%d,\"cars\":%d,\"places\":%d}", from.c_str(), g_found.day.c_str(), g_found.has.homes, g_found.has.cars, g_found.has.places);
}
std::string bring() {
    if (!found()) return "There's no copy to bring over";
    util::Ini t;
    t.load(util::dataDir() + L"backup.ini");
    t.set("bring", util::toUtf8(g_found.dir));
    t.save(util::dataDir() + L"backup.ini", "# Vice Living: the copy to bring into this folder at the next start\n");
    return worlds::afresh() ? "Bringing it over: a few seconds" : "Start the game again, and it's all here";
}
void bringNow() {
    const std::wstring here = util::dataDir();
    util::Ini t;
    t.load(here + L"backup.ini");
    const std::string from = t.get("bring");
    if (!from.empty()) {
        t.set("bring", "");
        t.save(here + L"backup.ini", "# Vice Living: the copy to bring into this folder at the next start\n");  // (first: whatever goes wrong, only once)
        const std::wstring keep = here + L"before-bringing\\";  // what this folder had: settings, mostly
        CreateDirectoryW(keep.c_str(), nullptr);
        for (const std::wstring& n : list(here + L"*", false)) if (theirs(n)) CopyFileW((here + n).c_str(), (keep + n).c_str(), FALSE);
        CopyFileW((here + L"my-pictures\\places.txt").c_str(), (keep + L"places.txt").c_str(), FALSE);
        const int n = copyAll(util::toWide(from), here, L"", 3) + pictures(util::toWide(from) + L"..\\my-pictures\\", here + L"my-pictures\\") + pictures(util::toWide(from) + L"my-pictures\\", here + L"my-pictures\\");
        const Has h = has(here);
        util::log("backup: %d files brought over from %s: %d homes, %d cars, %d places here now", n, from.c_str(), h.homes, h.cars, h.places);
        g_brought = h.all() > 0;
    }
    look();
}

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
    const std::vector<std::wstring> designs = list(from + L"designs\\*.txt", false);  // (v1.23) home designs, in a folder of their own
    if (!designs.empty()) CreateDirectoryW((to + L"\\designs").c_str(), nullptr);
    for (const std::wstring& n : designs) mine.push_back(L"designs\\" + n);
    util::Ini made;  // (v1.26) the add-ons made here; those you got from somebody are theirs to give again
    made.load(from + L"addons.ini");
    for (const std::wstring& a : list(from + L"addons\\*", true)) {
        if (made.geti("mine." + util::toUtf8(a), 0) != 1) continue;
        CreateDirectoryW((to + L"\\addons").c_str(), nullptr), CreateDirectoryW((to + L"\\addons\\" + a).c_str(), nullptr);
        for (const auto& [dir, files] : kAddon)
            for (const std::wstring& n : list(from + L"addons\\" + a + L"\\" + dir + files, false)) {
                if (*dir) CreateDirectoryW((to + L"\\addons\\" + a + L"\\" + dir).c_str(), nullptr);
                mine.push_back(L"addons\\" + a + L"\\" + dir + n);
            }
    }
    for (const std::wstring& w : list(from + L"worlds\\*", true)) {  // (v1.27) the saves with homes of their own
        CreateDirectoryW((to + L"\\worlds").c_str(), nullptr), CreateDirectoryW((to + L"\\worlds\\" + w).c_str(), nullptr);
        for (const std::wstring& n : list(from + L"worlds\\" + w + L"\\*", false)) if (theirs(n)) mine.push_back(L"worlds\\" + w + L"\\" + n);
    }
    pictures(from + L"my-pictures\\", dir + L"\\my-pictures\\");
    int done = 0;
    for (const std::wstring& n : mine) done += CopyFileW((from + n).c_str(), (to + L"\\" + n).c_str(), TRUE) != 0;
    util::log("backup: %d of %d files of yours copied to Documents\\Vice Living\\backup\\%s", done, int(mine.size()), util::toUtf8(folderName() + L"\\" + day).c_str());
    std::vector<std::wstring> days = list(dir + L"\\*", true);
    days.erase(std::remove_if(days.begin(), days.end(), [](const std::wstring& n) { return !isDay(n); }), days.end());
    for (size_t i = 0; i + 14 < days.size(); ++i) {  // only the daily ones, only the oldest, and only the files we put there
        const std::wstring old = dir + L"\\" + days[i];
        for (const std::wstring& n : list(old + L"\\*", false))
            if (theirs(n)) DeleteFileW((old + L"\\" + n).c_str());
        for (const std::wstring& n : list(old + L"\\designs\\*.txt", false)) DeleteFileW((old + L"\\designs\\" + n).c_str());
        RemoveDirectoryW((old + L"\\designs").c_str());
        for (const std::wstring& a : list(old + L"\\addons\\*", true)) {
            const std::wstring in = old + L"\\addons\\" + a + L"\\";
            for (const auto& [dir, files] : kAddon) {
                for (const std::wstring& n : list(in + dir + files, false)) DeleteFileW((in + dir + n).c_str());
                if (*dir) RemoveDirectoryW((in + dir).c_str());
            }
            RemoveDirectoryW((old + L"\\addons\\" + a).c_str());
        }
        RemoveDirectoryW((old + L"\\addons").c_str());
        for (const std::wstring& w : list(old + L"\\worlds\\*", true)) {
            for (const std::wstring& n : list(old + L"\\worlds\\" + w + L"\\*", false)) if (theirs(n)) DeleteFileW((old + L"\\worlds\\" + w + L"\\" + n).c_str());
            RemoveDirectoryW((old + L"\\worlds\\" + w).c_str());
        }
        RemoveDirectoryW((old + L"\\worlds").c_str());
        RemoveDirectoryW(old.c_str());
    }
}
}  // namespace backup
