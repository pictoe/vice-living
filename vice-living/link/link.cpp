// ViceLivingLink.asi: Vice Living's VISE plugin (plugins\). It does two things over VISE's event bus (ABI 1.3,
// subscribe_event / emit_event):
//
// 1. The phone (v1.16). It starts Vice Living's own phone host, <ViceLiving>\phone\ViceLivingPhone.exe, and carries its
//    messages: events "vice_living.phone.to_host" from scripts\vice_living_phone.luau go to the host's stdin, and each
//    line the host writes goes back as "vice_living.phone.host". This is a fork of phone-kit 0.3.0's plugin
//    (dazacode/phone-kit, MIT OR Apache-2.0, see vl-phone\): Vice Living no longer needs phone-kit or changes its
//    files, so phone-kit and its apps keep working exactly as their author made them, beside ours.
//    Where that program can't run (no WebView2, Linux, a PS5) or by choice (config.ini, [phone] simple), the same pages run
//    in here instead and answer the same messages: the simple phone (v1.30), pages.cpp.
//    On its first start it also puts back what older Vice Living installs did to phone-kit (see tidyOldInstall).
// 2. The bank link (v1.13): events named "leonida_account.*" (Leonida Account, a Luau bank mod) are queued here for
//    Vice Living, a ViceHook .asi that gets no VISE host table: it finds this module by its exports (VLL_*).
//
// Without VISE, or with a VISE older than 0.5.0 (ABI 1.3), this plugin isn't loaded or declines; then Vice Living works
// in the world, and only the phone apps are missing (its log says so).
//
// vise.h is VISE's SDK header (MIT, letilav0/VISE; LICENSE-VISE beside it). The plugin declares ABI 1.3, the oldest
// with the event bus: the host table only ever grows at its end, so the fields used here sit where 1.3 put them.
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include "glass.h"
#include "mouse.h"
#include "pages.h"
#include "vise.h"

namespace {
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_sub{};
std::mutex g_lock;
struct Event { std::string name, json; };
std::deque<Event> g_in;  // events for Vice Living, oldest first
const char kPrefix[] = "leonida_account.";
const char kNotes[] = "vice_living.phone.notes";  // the script's answer: the game's phone can show our notes
const char kPadAsk[] = "vice_living.phone.pad_ask";  // the script, while an app is open: tell me the pad's buttons
const char kPrompt[] = "vice_living.prompt_is";  // the script: whether the game's own button prompts show (v1.27)
const char kWorld[] = "vice_living.world";  // the script: what the save you're in says about its homes (v1.27)
const char kToHost[] = "vice_living.phone.to_host";
const char kFromHost[] = "vice_living.phone.host";

vise_str_view_t sv(const char* s, size_t n) { return vise_str_view_t{s, n}; }
void say(vise_log_level_t level, const char* fmt, ...) {
    if (!g_host || !g_host->log) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) g_host->log(g_host->ctx, level, sv(buf, strlen(buf)));
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::string jsonText(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += char(c);
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    return o + "\"";
}
void toLuau(const std::string& json) {
    if (g_host && g_host->emit_event)
        g_host->emit_event(g_host->ctx, sv(kFromHost, sizeof(kFromHost) - 1), sv(json.c_str(), json.size()),
                           VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF);
}

// ---- folders -------------------------------------------------------------------------------------------------------
std::wstring g_runner;   // the game folder: the one above plugins\ (VISE's folder)
bool isFile(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
bool isDir(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
std::wstring folderOf(HMODULE m) {
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(m, buf, DWORD(std::size(buf)));
    if (!n || n >= std::size(buf)) return std::wstring();
    std::wstring s(buf, n);
    const size_t k = s.find_last_of(L"\\/");
    return k == std::wstring::npos ? std::wstring() : s.substr(0, k);
}
bool findRunner() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&findRunner), &self)) return false;
    const std::wstring plugins = folderOf(self);
    const size_t k = plugins.find_last_of(L"\\/");
    if (plugins.empty() || k == std::wstring::npos) return false;
    g_runner = plugins.substr(0, k);
    return true;
}
// Vice Living's own folder (<the folder ViceLiving.asi is in>\ViceLiving). The loaded .asi decides; before it is loaded,
// the copy that isn't turned off: plugins\ (VISE's ViceHook bridge) or mods\ (ViceHook in mods\).
std::wstring dataDir(bool* asiLoaded) {
    if (HMODULE m = GetModuleHandleW(L"ViceLiving.asi")) {
        *asiLoaded = true;
        const std::wstring d = folderOf(m) + L"\\ViceLiving";
        if (isDir(d)) return d;
    }
    *asiLoaded = false;
    for (const wchar_t* sub : {L"\\plugins", L"\\mods"}) {
        const std::wstring d = g_runner + sub;
        if (isFile(d + L"\\ViceLiving.asi") && isDir(d + L"\\ViceLiving")) return d + L"\\ViceLiving";
    }
    for (const wchar_t* sub : {L"\\mods", L"\\plugins"})
        if (isFile(g_runner + sub + L"\\ViceLiving\\phone\\app\\index.html")) return g_runner + sub + L"\\ViceLiving";
    return std::wstring();
}

// ---- what older installs left (v1.8 to v1.15.1 used phone-kit) ------------------------------------------------------
// Those copied seven apps into scripts\phone_kit\apps\living-* and changed two of phone-kit's files (keeping the old ones
// as *.before-vice-living). The apps would show twice beside ours, so they are moved to scripts\phone_kit\old-vice-living\
// (phone-kit only looks in apps\); phone-kit's files are put back as their author made them, but only when they still hold
// our changes. Nothing else of phone-kit's is touched. Install.cmd does the same; this is for a copy dragged in by hand.
bool fileHas(const std::wstring& path, const char* const* marks, int n) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string text;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (8 << 20)) {
        text.resize(size_t(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(h, text.data(), DWORD(text.size()), &got, nullptr)) got = 0;
        text.resize(got);
    }
    CloseHandle(h);
    for (int i = 0; i < n; ++i)
        if (text.find(marks[i]) != std::string::npos) return true;
    return false;
}
void putBack(const std::wstring& file, const char* const* marks, int n) {
    const std::wstring old = file + L".before-vice-living";
    if (!isFile(old) || !fileHas(file, marks, n)) return;
    if (CopyFileW(old.c_str(), file.c_str(), FALSE)) {
        DeleteFileW(old.c_str());
        say(VISE_LOG_INFO, "[ViceLiving] put phone-kit's %s back as it was (older Vice Living versions changed it)", narrow(file.substr(g_runner.size() + 1)).c_str());
    }
}
void tidyOldInstall() {
    const std::wstring kit = g_runner + L"\\scripts\\phone_kit";
    if (!isDir(kit)) return;
    static const char* const rtMarks[] = {"opened_at < 8.0", "close(\"another app\"); drop_frames()", "okR, downR", "local vlK ="};
    static const char* const jsMarks[] = {"Vice Living: one key"};
    putBack(g_runner + L"\\scripts\\phone_kit_runtime.luau", rtMarks, 4);
    putBack(kit + L"\\sdk\\phone-kit.js", jsMarks, 1);
    int moved = 0;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((kit + L"\\apps\\living-*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        const std::wstring away = kit + L"\\old-vice-living";
        CreateDirectoryW(away.c_str(), nullptr);
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            const std::wstring from = kit + L"\\apps\\" + fd.cFileName, to = away + L"\\" + fd.cFileName;
            if (isDir(to)) continue;  // moved before: this one is new, leave it
            if (MoveFileExW(from.c_str(), to.c_str(), 0)) ++moved;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (moved) say(VISE_LOG_INFO, "[ViceLiving] moved %d app(s) of an older Vice Living out of phone-kit's apps folder (to scripts\\phone_kit\\old-vice-living): the phone apps are Vice Living's own now", moved);
}

// ---- Vice Living in a folder nothing loads (v1.21) --------------------------------------------------------------------
// The release has one layout for everyone: ViceLiving.asi in mods\. ViceHook in mods\ loads it there, but VISE's own
// ViceHook (ViceHook.dll beside vise_core.dll) loads plugins\ only. Copied in by hand on such a runner, the mod never
// ran, and an update copied in by hand left the old one running from plugins\. VISE loads this plugin either way, so it
// moves the mod to plugins\ and asks for one restart. The player's own files (homes, cars, outfits) are never replaced.
bool g_settled = false;   // moved just now: the new copy runs from the next start

bool hookInMods() {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((g_runner + L"\\mods\\ViceHook*.dll").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return false;
    FindClose(f);
    return true;
}
bool viseHook() { return isFile(g_runner + L"\\ViceHook.dll") && isFile(g_runner + L"\\vise_core.dll"); }
// Is a file of this name loaded from <game folder>\<sub>? `name` may end in * (ViceHook*).
bool loadedFrom(const wchar_t* sub, const wchar_t* name) {
    std::vector<HMODULE> mods(2048);
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods.data(), DWORD(mods.size() * sizeof(HMODULE)), &need)) return false;
    const std::wstring dir = g_runner + L"\\" + sub;
    const size_t n = wcslen(name);
    const bool any = n && name[n - 1] == L'*';
    for (size_t i = 0; i < mods.size() && i < need / sizeof(HMODULE); ++i) {
        wchar_t buf[MAX_PATH * 2];
        const DWORD k = GetModuleFileNameW(mods[i], buf, DWORD(std::size(buf)));
        if (!k || k >= std::size(buf)) continue;
        const std::wstring path(buf, k);
        const size_t cut = path.find_last_of(L"\\/");
        if (cut == std::wstring::npos || _wcsicmp(path.substr(0, cut).c_str(), dir.c_str()) != 0) continue;
        const std::wstring leaf = path.substr(cut + 1);
        if (any ? _wcsnicmp(leaf.c_str(), name, n - 1) == 0 : _wcsicmp(leaf.c_str(), name) == 0) return true;
    }
    return false;
}
// The player's own, not one of the release's: the release has no .ini, and none of these lists.
bool playersOwn(const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && _wcsicmp(name.c_str() + dot, L".ini") == 0) return true;
    for (const wchar_t* own : {L"garage.txt", L"homes-furniture.txt", L"homes-rearranged.txt", L"my-prices.txt"})
        if (_wcsicmp(name.c_str(), own) == 0) return true;
    return false;
}
// Everything in `from` goes to `to`. A file of the player's that is already in `to` stays, and so does the one in `from`.
void moveTree(const std::wstring& from, const std::wstring& to, bool top, int* moved, int* failed) {
    if (!isDir(to)) {
        if (MoveFileExW(from.c_str(), to.c_str(), 0)) { ++*moved; return; }
        if (!CreateDirectoryW(to.c_str(), nullptr)) { ++*failed; return; }
    }
    std::vector<std::pair<std::wstring, bool>> in;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n != L"." && n != L"..") in.push_back({n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    for (const auto& e : in) {
        const std::wstring a = from + L"\\" + e.first, b = to + L"\\" + e.first;
        if (e.second) { moveTree(a, b, false, moved, failed); continue; }
        if (top && playersOwn(e.first) && isFile(b)) continue;
        if (MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING)) ++*moved;
        else ++*failed;
    }
    RemoveDirectoryW(from.c_str());  // only when it's empty now
}
void settleInstall() {
    const std::wstring from = g_runner + L"\\mods", to = g_runner + L"\\plugins";
    DeleteFileW((to + L"\\ViceLiving.asi.old").c_str());
    if (!viseHook() || hookInMods() || !isFile(from + L"\\ViceLiving.asi")) return;
    if (GetModuleHandleW(L"ViceLiving.asi") && loadedFrom(L"mods", L"ViceLiving.asi")) return;  // something does load mods\ here
    int moved = 0, failed = 0;
    if (isDir(from + L"\\ViceLiving")) moveTree(from + L"\\ViceLiving", to + L"\\ViceLiving", true, &moved, &failed);
    const std::wstring was = to + L"\\ViceLiving.asi";
    if (!failed && isFile(was) && !MoveFileExW(was.c_str(), (was + L".old").c_str(), MOVEFILE_REPLACE_EXISTING)) ++failed;  // a loaded one can be renamed, not replaced
    if (!failed && !MoveFileExW((from + L"\\ViceLiving.asi").c_str(), was.c_str(), 0)) {
        ++failed;
        MoveFileExW((was + L".old").c_str(), was.c_str(), 0);
    }
    if (failed) {
        say(VISE_LOG_WARN, "[ViceLiving] ViceLiving.asi is in mods\\, which VISE's own ViceHook doesn't load, and %d file(s) could not be moved to plugins\\ (error %lu)", failed, GetLastError());
        return;
    }
    g_settled = true;
    say(VISE_LOG_INFO, "[ViceLiving] ViceLiving.asi and its folder moved from mods\\ to plugins\\, where VISE's own ViceHook loads it: it runs from the next start of the game");
}
// Two copies running at once (ViceHook in mods\ loads mods\, and VISE's own loads plugins\ beside it): every prompt and
// every payment comes twice. The one in plugins\ is turned off; the player's files only it has go to mods\.
void oneCopy() {
    static bool done = false;
    if (done || !loadedFrom(L"mods", L"ViceLiving.asi") || !loadedFrom(L"plugins", L"ViceLiving.asi")) return;
    done = true;
    const std::wstring off = g_runner + L"\\plugins\\ViceLiving.asi", from = g_runner + L"\\plugins\\ViceLiving", to = g_runner + L"\\mods\\ViceLiving";
    if (!MoveFileExW(off.c_str(), (off + L".off").c_str(), MOVEFILE_REPLACE_EXISTING)) return;
    int kept = 0;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && playersOwn(fd.cFileName) &&
                CopyFileW((from + L"\\" + fd.cFileName).c_str(), (to + L"\\" + fd.cFileName).c_str(), TRUE)) ++kept;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    g_settled = true;
    say(VISE_LOG_WARN, "[ViceLiving] two copies of Vice Living were running (mods\\ and plugins\\): the one in plugins\\ is turned off from the next start (ViceLiving.asi.off), %d file(s) of yours brought over", kept);
}

// Every "name = value" of one part of config.ini (src\config.cpp writes it), small letters without spaces
std::vector<std::pair<std::string, std::string>> settings(const std::wstring& data, const char* want) {
    std::vector<std::pair<std::string, std::string>> out;
    std::string line, part;
    HANDLE f = CreateFileW((data + L"\\config.ini").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return out;
    std::string all(16384, '\0');
    DWORD got = 0;
    if (!ReadFile(f, &all[0], DWORD(all.size()), &got, nullptr)) got = 0;
    CloseHandle(f);
    all.resize(got);
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find('\n', at);
        if (end == std::string::npos) end = all.size();
        line.clear();
        for (char c : all.substr(at, end - at)) if (!isspace(static_cast<unsigned char>(c))) line += char(tolower(static_cast<unsigned char>(c)));
        at = end + 1;
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') { part = line; continue; }
        const size_t eq = line.find('=');
        if (part == want && eq != std::string::npos) out.push_back({line.substr(0, eq), line.substr(eq + 1)});
    }
    return out;
}
// The apps whose part of the mod is switched off: they get no tile
std::string partsOff(const std::wstring& data) {
    std::string out;
    for (const auto& s : settings(data, "[partsofthemod]"))
        for (const auto& p : {std::make_pair("homes", "furniture rearrange "), std::make_pair("cars", "cars "), std::make_pair("businesses", "biz "), std::make_pair("underworld", "crime "),
                              std::make_pair("boutique", "boutique "), std::make_pair("pets", "pets ")})
            if (s.first == p.first && (s.second == "no" || s.second == "off" || s.second == "0" || s.second == "false")) out += p.second;
    return out;
}

// ---- the simple phone (v1.30) ----------------------------------------------------------------------------------------
std::atomic<bool> g_simple{false};
std::string g_open;  // the app on screen (guarded by g_ph.lock)
bool onConsole() { return _wcsnicmp(g_runner.c_str(), L"C:\\VicePort", 11) == 0; }  // VIModLoader, PS5: programs and large pictures aren't to be had there
char simpleWish(const std::wstring& data) {  // y: always, n: never, a: where the phone program can't run
    for (const auto& s : settings(data, "[phone]")) if (s.first == "simple") return s.second == "yes" || s.second == "small" ? s.second[0] : s.second == "no" ? 'n' : 'a';
    return 'a';
}
// "pictures = files": every page as a file of its own, as up to 1.30 (v1.31; see glass.cpp)
bool asFiles() {
    if (onConsole()) return true;
    bool asi = false;
    for (const auto& s : settings(dataDir(&asi), "[phone]")) if (s.first == "pictures") return s.second == "files";
    return false;
}
// "mouse = yes" (issue #67): a pointer in the apps, where the game draws whole pages
bool mouseWish(const std::wstring& data) {
    if (onConsole() || simpleWish(data) == 's') return false;
    for (const auto& s : settings(data, "[phone]")) if (s.first == "mouse") return s.second == "yes" || s.second == "on" || s.second == "1" || s.second == "true";
    return false;
}
// The pages run in here from now on. Anything they say waits in pages.cpp until drain().
bool toSimple(const std::wstring& data, const char* why) {
    if (data.empty()) return false;
    const bool strips = onConsole() || simpleWish(data) == 's';  // ("small": the console's way, to try it on a PC)
    pages::start(data + L"\\phone", g_runner + L"\\scripts", strips);
    if (!g_simple.exchange(true)) {
        pages::note(std::string("the simple phone: ") + why);
        toLuau("{\"t\":\"simple\"}");  // (it asks for the pages every tick from here on; else the first one waited for the next press)
    }
    return true;
}
void drain() {  // script tick thread: what the pages have to say
    if (glass::tookBack()) pages::send("{\"t\":\"again\"}");
    std::string m;
    for (int i = 0; i < 16 && pages::next(&m); ++i) {
        if (m[0] == '{') toLuau(m);
        else say(VISE_LOG_INFO, "[ViceLiving] phone: %s", m.c_str());
    }
}
// ---- the phone host --------------------------------------------------------------------------------------------------
struct Host {
    std::mutex lock;   // guards the fields below
    HANDLE job = nullptr, process = nullptr, stdinWrite = nullptr, reader = nullptr;
    bool failed = false;
} g_ph;

void fromHost(const std::string& line);
DWORD WINAPI readerMain(void* pipe) {
    static char line[VISE_EVENT_MAX_PAYLOAD_BYTES + 1];
    size_t len = 0;
    bool tooLong = false;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(static_cast<HANDLE>(pipe), buf, sizeof buf, &got, nullptr) && got > 0) {
        for (DWORD i = 0; i < got; ++i) {
            const char c = buf[i];
            if (c == '\n') {
                if (len > 0 && line[len - 1] == '\r') --len;
                if (tooLong) say(VISE_LOG_WARN, "[ViceLiving] phone: dropped a host message over %u bytes", unsigned(VISE_EVENT_MAX_PAYLOAD_BYTES));
                else if (len > 0) fromHost(std::string(line, len));
                len = 0, tooLong = false;
            } else if (len < VISE_EVENT_MAX_PAYLOAD_BYTES) {
                line[len++] = c;
            } else {
                tooLong = true;
            }
        }
    }
    CloseHandle(static_cast<HANDLE>(pipe));
    say(VISE_LOG_INFO, "[ViceLiving] phone: the host closed its output");
    if (!g_simple) toLuau("{\"t\":\"gone\"}");
    return 0;
}
bool hostRunning() { return g_ph.process && WaitForSingleObject(g_ph.process, 0) == WAIT_TIMEOUT; }
void closeHandles() {
    if (g_ph.stdinWrite) CloseHandle(g_ph.stdinWrite), g_ph.stdinWrite = nullptr;
    if (g_ph.process) CloseHandle(g_ph.process), g_ph.process = nullptr;
    if (g_ph.reader) CloseHandle(g_ph.reader), g_ph.reader = nullptr;
}
void fail(const std::string& why) {
    g_ph.failed = true;
    say(VISE_LOG_ERROR, "[ViceLiving] phone: %s", why.c_str());
    toLuau("{\"t\":\"fatal\",\"why\":" + jsonText(why) + "}");
}
// The program can't go on, and the player hasn't said never: the pages take over, with the app that was open.
bool takeOver(const std::wstring& data, const std::string& why) {
    if (simpleWish(data) == 'n' || !toSimple(data, why.c_str())) return false;
    pages::send("{\"t\":\"hello\"}");
    if (!g_open.empty()) pages::send("{\"t\":\"open\",\"app\":\"" + g_open + "\"}");
    return true;
}
// How long a press takes till its picture is here, with the phone program (issue #45: half a second on some PCs, two at most).
// Eight presses in one app or more, and slower than this on average: from the next app on the game draws the pages, unless
// the player has said otherwise. phone-slow.txt keeps that for the next start; without it the phone program gets a new chance.
constexpr double kSlow = 350;
std::atomic<uint64_t> g_pressAt{0};
std::atomic<int> g_presses{0}, g_pressMs{0};
bool g_forSlow = false;  // that's why the game draws now: deleting the file gives the program its new chance at once
bool slowHere(const std::wstring& data) { return isFile(data + L"\\phone-slow.txt"); }  // (asked when an app opens or closes)
void pressed(bool opens) {  // the press that opens an app waits for the app itself: not counted
    if (opens) g_presses = 0, g_pressMs = 0, g_pressAt = 0;
    else if (!g_pressAt) g_pressAt = GetTickCount64();
}
void pictureCame() {
    const uint64_t at = g_pressAt.exchange(0);
    if (at && GetTickCount64() - at < 5000) ++g_presses, g_pressMs += int(GetTickCount64() - at);  // (longer: the press changed nothing on the page, and this is another picture)
}
void keepSimple(const std::wstring& data, const std::string& why) {  // for the next start too
    const std::string t = why + ", so the game draws the phone's pages itself (Settings > The Phone's Pages).\r\nDelete this file to give the phone program another try.\r\n";
    const HANDLE f = CreateFileW((data + L"\\phone-slow.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) { DWORD put = 0; WriteFile(f, t.data(), DWORD(t.size()), &put, nullptr); CloseHandle(f); }
}
void appClosed(const std::wstring& data) {  // with g_ph.lock held
    const int n = g_presses.exchange(0), ms = n ? g_pressMs / n : 0;
    if (n < 8 || data.empty()) return;
    say(VISE_LOG_INFO, "[ViceLiving] phone: %d presses, %d ms each until the picture was there", n, ms);
    if (ms < kSlow || slowHere(data) || simpleWish(data) != 'a') return;
    keepSimple(data, "The phone program took " + std::to_string(ms) + " ms for each press");
}
// An app has been open for a while and no picture has ever come (issue #41: a WebView2 under Wine that starts, but can't
// take pictures; every app stayed black). The program is ended, and the open app goes on in the game's own pages.
void blind() {
    std::lock_guard<std::mutex> g(g_ph.lock);
    bool asi = false;
    const std::wstring data = dataDir(&asi);
    if (g_simple) return;
    say(VISE_LOG_WARN, "[ViceLiving] phone: no picture has come from the phone program");
    if (!takeOver(data, "no picture came from the phone program")) return;
    closeHandles();
    if (g_ph.job) TerminateJobObject(g_ph.job, 0);
    g_forSlow = true;
    keepSimple(data, "The phone program gave no picture");
}
// A line from the phone program. Without WebView2 (Linux, an old Windows) it says so and can't show anything.
void fromHost(const std::string& line) {
    if (line.find("\"t\":\"frame\"") != std::string::npos) pictureCame();
    if (line.find("\"why\":\"webview2\"") != std::string::npos || line.find("\"t\":\"fatal\"") != std::string::npos) {
        std::lock_guard<std::mutex> g(g_ph.lock);
        bool asi = false;
        if (g_simple || takeOver(dataDir(&asi), "the phone program can't show its pages here (" + line + ")")) return;
    }
    if (g_simple) return;
    if (line.find("\"t\":\"frame\"") != std::string::npos && glass::frame(g_runner + L"\\scripts", line)) return;
    toLuau(line);
}
// Starts the host; call with g_ph.lock held.
bool startHost() {
    if (hostRunning()) return true;
    closeHandles();
    if (g_ph.failed) return false;
    bool asi = false;
    const std::wstring data = dataDir(&asi);
    if (data.empty()) { fail("Vice Living's folder (ViceLiving, with phone\\app in it) isn't in mods\\ or plugins\\: copy the whole release in"); return false; }
    const std::wstring exe = data + L"\\phone\\ViceLivingPhone.exe";
    if (!isFile(exe)) { const std::string why = "the phone host is missing: " + narrow(exe); if (!takeOver(data, why)) fail(why); return false; }
    std::wstring cmd = L"\"" + exe + L"\" --runner \"" + g_runner + L"\" --data \"" + data + L"\" --pid " + std::to_wstring(GetCurrentProcessId());
    const std::wstring logPath = data + L"\\ViceLivingPhone.log";

    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite, &inherit, 0) || !CreatePipe(&outRead, &outWrite, &inherit, 0)) {
        for (HANDLE h : {inRead, inWrite, outRead, outWrite}) if (h) CloseHandle(h);
        fail("could not make the pipes to the phone host (error " + std::to_string(GetLastError()) + ")");
        return false;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    HANDLE err = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (!g_ph.job) {   // the host dies with the game
        g_ph.job = CreateJobObjectW(nullptr, nullptr);
        if (g_ph.job) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(g_ph.job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
        }
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = inRead;
    si.hStdOutput = outWrite;
    si.hStdError = err != INVALID_HANDLE_VALUE ? err : outWrite;
    PROCESS_INFORMATION pi{};
    const std::wstring dir = data + L"\\phone";
    const BOOL made = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, dir.c_str(), &si, &pi);
    const DWORD madeErr = GetLastError();
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (err != INVALID_HANDLE_VALUE) CloseHandle(err);
    if (!made) {
        CloseHandle(inWrite), CloseHandle(outRead);
        const std::string why = "could not start the phone host (error " + std::to_string(madeErr) + "; an antivirus may have stopped " + narrow(exe) + ")";
        if (!takeOver(data, why)) fail(why);
        return false;
    }
    if (!g_ph.job || !AssignProcessToJobObject(g_ph.job, pi.hProcess))
        say(VISE_LOG_WARN, "[ViceLiving] phone: could not tie the host to the game (error %lu); it watches the game itself", GetLastError());
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    g_ph.process = pi.hProcess;
    g_ph.stdinWrite = inWrite;
    g_ph.reader = CreateThread(nullptr, 0, readerMain, outRead, 0, nullptr);
    if (!g_ph.reader) {
        CloseHandle(outRead);
        TerminateProcess(g_ph.process, 1);
        closeHandles();
        fail("could not start reading the phone host");
        return false;
    }
    say(VISE_LOG_INFO, "[ViceLiving] phone: host started (pid %lu) for %s%s", pi.dwProcessId, narrow(data).c_str(),
        asi ? "" : " (ViceLiving.asi isn't loaded yet)");
    return true;
}
// The mouse: the script asks every tick while an app is open and draws the pointer, the pages hear what's under it. Script tick thread.
bool g_mouse = false;
void mouseTick() {
    static mouse::News s_was{};
    const mouse::News n = mouse::tick();
    const auto tell = [&](const char* what) {
        char b[160];
        snprintf(b, sizeof b, "{\"t\":\"mouse\",\"a\":\"%s\",\"x\":%d,\"y\":%d,\"by\":%.2f}", what, int(n.x), int(n.y), n.wheel);
        pages::send(b);
    };
    if (n.wheel != 0) tell("wheel");
    if ((n.moved || n.wheel != 0) && !pages::hovering()) tell("move");
    for (int i = 0; i < n.left && i < 3; ++i) tell("click");
    for (int i = 0; i < n.right && i < 3; ++i) pages::send("{\"t\":\"pad\",\"b\":\"b\"}");
    if (n.x == s_was.x && n.y == s_was.y && n.shown == s_was.shown) return;
    s_was = n;
    char b[96];
    snprintf(b, sizeof b, "{\"t\":\"pointer\",\"x\":%d,\"y\":%d,\"on\":%s}", int(n.x), int(n.y), n.shown ? "true" : "false");
    toLuau(b);
}
void mouseFor(bool opens) {
    bool asi = false;
    const std::wstring data = opens ? dataDir(&asi) : std::wstring();
    const bool on = opens && mouseWish(data);
    if (on) {
        CopyFileW((data + L"\\phone\\app\\pointer.png").c_str(), (g_runner + L"\\scripts\\vice_living\\pointer.png").c_str(), FALSE);
        mouse::open();
    } else if (g_mouse) {
        mouse::close();
    }
    if (on || g_mouse) toLuau(on ? "{\"t\":\"mouse\",\"on\":true}" : "{\"t\":\"mouse\",\"on\":false}");
    g_mouse = on;
}
void sendLine(const char* data, size_t len) {
    std::lock_guard<std::mutex> g(g_ph.lock);
    const std::string m(data, len);
    const bool opens = m.find("\"t\":\"open\"") != std::string::npos, hello = m.find("\"t\":\"hello\"") != std::string::npos;
    if (opens) { const size_t k = m.find("\"app\":\""); g_open = k == std::string::npos ? "" : m.substr(k + 7, m.find('"', k + 7) - k - 7); }
    const bool closes = m.find("\"t\":\"close\"") != std::string::npos;
    if (closes) g_open.clear();
    if (opens || closes) glass::opened(opens);
    if (!g_simple) {
        bool asi = false;
        if (closes || opens) appClosed(dataDir(&asi));
        if (opens || m.find("\"t\":\"pad\"") != std::string::npos) pressed(opens);
    }
    if (opens || hello) {  // the player may have changed their mind in config.ini
        bool asi = false;
        const std::wstring dir = dataDir(&asi);
        const char wish = simpleWish(dir);
        const bool slow = wish == 'a' && !dir.empty() && slowHere(dir);
        if (!g_simple && (wish == 'y' || wish == 's' || slow || onConsole())) {
            if (toSimple(dir, onConsole() ? "there is no phone program on this system" : slow ? "the phone program is slow on this PC (phone-slow.txt)" : "chosen in config.ini")) {
                if (g_ph.stdinWrite) { DWORD put = 0; WriteFile(g_ph.stdinWrite, "{\"t\":\"quit\"}\n", 13, &put, nullptr); }
                closeHandles();
                g_forSlow = slow && wish == 'a' && !onConsole();
                if (!hello) pages::send("{\"t\":\"hello\"}");
            }
        } else if (g_simple && (wish == 'y' || wish == 's')) {
            toSimple(dir, "");  // (whole pictures or strips)
        } else if (g_simple && (wish == 'n' || (wish == 'a' && g_forSlow && !slow)) && !onConsole()) {
            g_forSlow = false;
            g_simple = false, g_ph.failed = false;
            pages::send("{\"t\":\"close\"}");
            if (!hello && startHost() && g_ph.stdinWrite) { DWORD put = 0; WriteFile(g_ph.stdinWrite, "{\"t\":\"hello\"}\n", 14, &put, nullptr); }
        }
    }
    if (opens || closes) mouseFor(opens && g_simple);
    if (g_mouse && m.find("\"t\":\"pad\"") != std::string::npos) {
        const size_t k = m.find("\"b\":\"");
        if (k != std::string::npos && mouse::echo(m.substr(k + 5, m.find('"', k + 5) - k - 5))) return;
        mouse::hide();
    }
    if (g_simple) { pages::send(m); return; }
    if (!startHost() || !g_ph.stdinWrite) return;
    DWORD put = 0;
    if (!WriteFile(g_ph.stdinWrite, data, DWORD(len), &put, nullptr) || !WriteFile(g_ph.stdinWrite, "\n", 1, &put, nullptr))
        say(VISE_LOG_WARN, "[ViceLiving] phone: could not write to the host (error %lu)", GetLastError());
}
// What the runtime asks about the install, answered without the host: is ViceLiving.asi running, and where is its folder.
// When ViceLiving.asi isn't loaded, what to do about it: it has to be where the ViceHook in use loads .asi files from.
std::string advice() {
    const bool hook = hookInMods(), bridge = viseHook();
    const bool inMods = isFile(g_runner + L"\\mods\\ViceLiving.asi"), inPlugins = isFile(g_runner + L"\\plugins\\ViceLiving.asi");
    if (g_settled) return "It was in a folder VISE doesn't load, and has just been moved. Restart the game once.";
    if (!inMods && !inPlugins) return "ViceLiving.asi isn't in mods\\ or plugins\\. Copy the release's mods folder into the game folder (or run Install.cmd). If it was there, an antivirus may have taken it.";
    if (!hook && !bridge) return "No ViceHook found: Vice Living needs ViceHook (in mods\\) or VISE's own ViceHook. Install VISE, then run Install.cmd.";
    if (inMods && !inPlugins && !hook)
        return "ViceLiving.asi is in mods\\, but your ViceHook is VISE's own, which loads plugins\\. Close the game and run Install.cmd.";
    if (inPlugins && !inMods && hook && !bridge)
        return "ViceLiving.asi is in plugins\\, but your ViceHook is in mods\\ and loads mods\\. Close the game and run Install.cmd.";
    if (inMods && !loadedFrom(L"mods", L"ViceHook*"))
        return "Your runner didn't load the mods folder. In its launcher, open Mods and turn on Native mods, then start the game again.";
    return "ViceLiving.asi didn't load: the end of mods\\ViceHook.log or vise.log says why.";
}
void status() {
    oneCopy();
    bool asi = false;
    const std::wstring data = dataDir(&asi);
    toLuau(std::string("{\"t\":\"status\",\"asi\":") + (asi ? "true" : "false") + ",\"data\":" + jsonText(narrow(data)) +
           ",\"advice\":" + jsonText(asi ? std::string() : advice()) +
           ",\"restart\":" + (g_settled ? "true" : "false") + ",\"off\":" + jsonText(partsOff(data)) + ",\"simple\":" + (g_simple ? "true" : "false") + ",\"link\":\"1.4\"}");
}

bool has(vise_str_view_t text, const char* needle) {
    const size_t n = strlen(needle);
    for (size_t i = 0; i + n <= text.len; ++i)
        if (memcmp(text.data + i, needle, n) == 0) return true;
    return false;
}

// Script tick thread. The phone's messages go to the host; the bank's are kept for Vice Living (at most 64: it reads
// them every frame).
void VISE_CALL onEvent(void*, vise_str_view_t name, vise_str_view_t payload) {
    if (!name.data) return;
    if (name.len == sizeof(kToHost) - 1 && memcmp(name.data, kToHost, name.len) == 0) {
        if (!payload.data || payload.len == 0 || payload.data[0] != '{') return;
        if (g_simple) drain();
        if (has(payload, "\"t\":\"tick\"")) return;
        if (has(payload, "\"t\":\"mouse\"")) { mouseTick(); return; }
        if (has(payload, "\"t\":\"status\"")) { status(); return; }
        if (has(payload, "\"t\":\"blind\"")) { blind(); return; }
        if (has(payload, "\"t\":\"retry\"")) { std::lock_guard<std::mutex> g(g_ph.lock); g_ph.failed = false; return; }
        sendLine(payload.data, payload.len);
        return;
    }
    const bool bank = name.len >= sizeof(kPrefix) - 1 && memcmp(name.data, kPrefix, sizeof(kPrefix) - 1) == 0;
    const bool ours = (name.len == sizeof(kNotes) - 1 && memcmp(name.data, kNotes, name.len) == 0) ||
                      (name.len == sizeof(kPadAsk) - 1 && memcmp(name.data, kPadAsk, name.len) == 0) ||
                      (name.len == sizeof(kWorld) - 1 && memcmp(name.data, kWorld, name.len) == 0) ||
                      (name.len == sizeof(kPrompt) - 1 && memcmp(name.data, kPrompt, name.len) == 0);
    if (!bank && !ours) return;
    std::lock_guard<std::mutex> g(g_lock);
    if (g_in.size() >= 64) g_in.pop_front();
    g_in.push_back({std::string(name.data, name.len), payload.data ? std::string(payload.data, payload.len) : std::string()});
}
bool hasEvents(const vise_host_api_v1* h) {
    // the 1.3 fields must be inside the table the host gave us
    const size_t need = offsetof(vise_host_api_v1, emit_event) + sizeof(h->emit_event);
    return h && h->abi_major == 1 && h->abi_minor >= 3 && h->size >= need && h->subscribe_event && h->emit_event;
}
}  // namespace

extern "C" {
// For Vice Living. 1 while the event bus is up.
__declspec(dllexport) int VLL_Ready() { return g_host && vise_handle_valid(g_sub) ? 1 : 0; }
// 1 while the phone host runs (Vice Living's log says whether the apps can open).
__declspec(dllexport) int VLL_PhoneUp() { std::lock_guard<std::mutex> g(g_ph.lock); return g_simple || hostRunning() ? 1 : 0; }
// Sends an event (name, JSON payload) to every listener but this plugin. Safe from any thread (queued for the next tick).
__declspec(dllexport) int VLL_Emit(const char* name, const char* json) {
    if (!VLL_Ready() || !name || !*name) return VISE_ERR_UNAVAILABLE;
    return int(g_host->emit_event(g_host->ctx, sv(name, strlen(name)), sv(json ? json : "", json ? strlen(json) : 0),
                                  VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF));
}
// The oldest event not read yet, copied with a NUL at the end. 1: one was there; 0: none; -1: too long for the buffers
// (that event is dropped).
__declspec(dllexport) int VLL_Next(char* name, int nameLen, char* json, int jsonLen) {
    std::lock_guard<std::mutex> g(g_lock);
    if (g_in.empty()) return 0;
    const Event e = g_in.front();
    g_in.pop_front();
    if (!name || !json || int(e.name.size()) >= nameLen || int(e.json.size()) >= jsonLen) return -1;
    memcpy(name, e.name.c_str(), e.name.size() + 1);
    memcpy(json, e.json.c_str(), e.json.size() + 1);
    return 1;
}

__declspec(dllexport) vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info) return VISE_ERR_INVALID_ARG;
    if (host->abi_major != 1) return VISE_ERR_ABI_MISMATCH;
    static const char name[] = "ViceLivingLink", version[] = "1.4", author[] = "Vice Living";
    info->size = sizeof(*info);
    info->abi_major = 1, info->abi_minor = 3;
    info->name = sv(name, sizeof(name) - 1), info->version = sv(version, sizeof(version) - 1), info->author = sv(author, sizeof(author) - 1);
    if (!hasEvents(host)) return VISE_ERR_NOT_SUPPORTED;
    g_host = host;
    static const char all[] = "*";  // exact names can't cover a prefix: everything, filtered in onEvent
    if (host->subscribe_event(host->ctx, sv(all, 1), &onEvent, nullptr, &g_sub) != VISE_OK) { g_host = nullptr; return VISE_ERR_UNAVAILABLE; }
    if (findRunner()) tidyOldInstall(), settleInstall(), glass::start(host, &toLuau, &asFiles);
    else say(VISE_LOG_ERROR, "[ViceLiving] cannot find the game folder from plugins\\ViceLivingLink.asi");
    say(VISE_LOG_INFO, "ViceLivingLink 1.4: event bus up (Vice Living's phone; Vice Living <-> Leonida Account)");
    return VISE_OK;
}
__declspec(dllexport) void VISE_CALL vise_plugin_shutdown(const vise_host_api_v1* host) {
    if (!g_host || host != g_host) return;
    if (vise_handle_valid(g_sub) && g_host->unsubscribe_event) g_host->unsubscribe_event(g_host->ctx, g_sub);
    g_sub = vise_handle_t{};
    mouse::stop();
    glass::stop();
    pages::stop();
    {
        std::lock_guard<std::mutex> g(g_ph.lock);
        if (g_ph.stdinWrite) { DWORD put = 0; WriteFile(g_ph.stdinWrite, "{\"t\":\"quit\"}\n", 13, &put, nullptr); }
        if (g_ph.process && WaitForSingleObject(g_ph.process, 1500) == WAIT_TIMEOUT) TerminateProcess(g_ph.process, 0);
        closeHandles();
        if (g_ph.job) CloseHandle(g_ph.job), g_ph.job = nullptr;
    }
    g_host = nullptr;
    std::lock_guard<std::mutex> g(g_lock);
    g_in.clear();
}
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
