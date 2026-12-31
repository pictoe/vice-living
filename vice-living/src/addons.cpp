// addons.cpp: add-ons (v1.26), see addons.h.
// ViceLiving\addons\<Name>\
//   addon.txt        name = , author = , version = , about = , needs = 1.26     (all optional)
//   furniture.txt    department|model|name|price|kind|design                    (kind and design optional)
//   outfits.txt      key|M or F|name|where it's worn|ITEM,ITEM,...
//   businesses.txt   name|kind|x|y|z|area|price|income                          (income optional)
//   cars.txt         kind|model|name|price
//   clothes\         as a clothes pack (MAKE-YOUR-OWN-CLOTHES.md)
//   designs\         home designs, as Rearrange House saves them
//   lang\xx-XX.txt   its own texts in other languages
//   pictures\        MODEL.jpg, KEY.jpg or the business's name.jpg
// Switched on and off in ViceLiving\addons.ini; that counts from the next start of the game on.
#include "addons.h"
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace phone { std::string js(const std::string& s); void touch(); }
namespace homes { std::string designInto(const std::wstring& path, const std::string& name); void furnGone(); }  // the home you're in, as a design; "": done
namespace clothes { std::string outfitLine(const std::string& key, const std::string& name, std::string* why); }  // what you wear, as outfits.txt has it
namespace biz { std::string placeLine(const std::string& name, const std::string& kind, std::string* why); }  // where you stand, as businesses.txt has it
namespace addon {
namespace {
constexpr int kVersion = 129;
constexpr size_t kMost = 60, kMostLines = 500;
struct Have {
    std::string name, title, author, version, about, needs;
    std::wstring dir;
    bool on = false, runs = false, mine = false;  // on: the switch; runs: it's in this game; mine: made here
    std::vector<std::pair<std::string, int>> has;
    std::vector<std::string> bad;
};
std::vector<Have> g_all;
std::vector<Folder> g_on;
std::map<std::string, int64_t> g_carPrice;
std::map<uint64_t, std::string> g_carName;
std::vector<std::string> g_carLines;
util::Ini g_ini;
double g_from = 0;
bool g_through = false;
int g_missing = 0;  // the guard switched that many off
std::string g_picking;
bool append(const std::wstring& path, const std::string& head, const std::string& line) {  // one line more at its end
    std::string all;
    for (const std::string& l : util::readLines(path)) all += l + "\n";
    if (all.empty()) all = head;
    return util::writeFile(path, all + line + "\n");
}
std::wstring root() { return util::dataDir() + L"addons\\"; }
std::wstring iniPath() { return util::dataDir() + L"addons.ini"; }
void save() { g_ini.save(iniPath(), "Vice Living: your add-ons (the Add-ons page in Real Estate). off.<folder>=1: switched off"); }
std::vector<std::wstring> inside(const std::wstring& what, bool folders) {
    std::vector<std::wstring> v;
    WIN32_FIND_DATAW d{};
    const HANDLE h = FindFirstFileW(what.c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return v;
    do if (((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == folders && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && d.cFileName[0] != L'.') v.push_back(d.cFileName);
    while (v.size() < 1000 && FindNextFileW(h, &d));
    FindClose(h);
    std::sort(v.begin(), v.end());
    return v;
}
bool any(const std::wstring& dir) {
    for (const wchar_t* f : {L"addon.txt", L"furniture.txt", L"outfits.txt", L"businesses.txt", L"cars.txt"}) if (util::fileExists(dir + f)) return true;
    for (const wchar_t* d : {L"clothes", L"designs", L"lang"}) if (GetFileAttributesW((dir + d).c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    return false;
}
Have* find(const std::string& name) {
    for (Have& a : g_all) if (a.name == name) return &a;
    return nullptr;
}
int number(const std::string& v) {  // "1.26" -> 126, "1.26.1" -> 126
    int a = 0, b = 0;
    return sscanf(v.c_str(), "%d.%d", &a, &b) >= 1 && a >= 0 && a < 100 && b >= 0 && b < 100 ? a * 100 + b : 0;
}
void cars() {
    static const std::set<std::string> kinds = {"Super", "Sports", "Sports Classics", "Muscle", "Coupes & Sedans", "SUVs & Pickups", "Off-Road", "Motorcycles & Bicycles", "Vans & Buses",
                                                "Industrial & Utility", "Boats", "Planes", "Helicopters"};
    std::set<std::string> known;
    for (const std::string& raw : util::readLines(util::dataDir() + L"vehicles.txt")) if (const auto f = util::split(util::trim(raw), '|'); f.size() > 1 && raw[0] != '#' && kinds.count(util::trim(f[0]))) known.insert(util::lower(util::trim(f[1])));
    for (const Folder& a : g_on)
        for (const Line& l : lines(a, "cars.txt", 4)) {
            const std::string model = util::lower(l.f[1]), name = clean(l.f[2], 40);
            const int64_t p = price(l.f[3]);
            if (!kinds.count(l.f[0])) bad(a.name, "cars.txt", l.nr, "the dealer has no kind called \"" + clean(l.f[0], 30) + "\"");
            else if (!modelName(model)) bad(a.name, "cars.txt", l.nr, "that isn't a model's name");
            else if (name.empty() || !p) bad(a.name, "cars.txt", l.nr, "it needs a name and a price");
            else if (!known.insert(model).second) bad(a.name, "cars.txt", l.nr, "the dealer has " + model + " already");
            else {
                g_carLines.push_back(l.f[0] + "|" + model + "||title=" + name), g_carPrice[model] = p, g_carName[util::modelKey(model)] = name;
                photo(a, model, util::dataDir() + L"phone\\cars\\" + util::toWide(util::fmt("%016llx.jpg", (unsigned long long)util::modelKey(model))));
                added(a.name, "cars"), addon::model(a.name, "cars.txt", l.nr, model, true);
            }
        }
}
}  // namespace

const std::vector<Folder>& on() { return g_on; }
void bad(const std::string& name, const char* file, int line, const std::string& what) {
    const std::string s = (*file ? file + (line ? ", line " + std::to_string(line) : std::string()) + ": " : std::string()) + what;
    util::log("add-on %s: %s", name.c_str(), s.c_str());
    if (Have* a = find(name); a && a->bad.size() < 12) a->bad.push_back(s);
}
void added(const std::string& name, const char* what, int n) {
    Have* a = find(name);
    if (!a || !n) return;
    for (size_t k = 0; k < a->has.size(); ++k)
        if (a->has[k].first == what) {
            if ((a->has[k].second += n) <= 0) a->has.erase(a->has.begin() + long(k));
            return;
        }
    if (n < 0) return;
    a->has.emplace_back(what, n);
}
std::string clean(const std::string& in, size_t most) {
    std::string o;
    const bool good = in.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in.data(), int(in.size()), nullptr, 0) > 0;
    for (const char c : in) if ((unsigned char)c >= 32 && c != 127 && !strchr("|<>\"\\~", c) && (good || (unsigned char)c < 128)) o += c;
    if (o.size() > most) { while (most && (o[most] & 0xC0) == 0x80) --most; o.resize(most); }
    return util::trim(o);
}
bool modelName(const std::string& s) {
    return s.size() >= 3 && s.size() <= 80 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '+'; });
}
int64_t price(const std::string& in) {
    std::string d, s = util::trim(in);
    if (const size_t p = s.find_last_of(".,"); p != std::string::npos && s.size() - p - 1 < 3) s.resize(p);  // "45.00"; but "1.500" and "1,500" are fifteen hundred
    for (const char c : s) { if (c >= '0' && c <= '9') d += c; else if (!strchr("$,. ", c)) return 0; }
    if (d.empty() || d.size() > 8) return 0;
    const int64_t p = atoll(d.c_str());
    return p >= 1 && p <= 10000000 ? p : 0;
}
std::vector<Line> lines(const Folder& a, const char* file, size_t least) {
    std::vector<Line> v;
    int nr = 0;
    size_t told = 0;
    for (const std::string& raw : util::readLines(a.dir + util::toWide(file))) {
        ++nr;
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        if (v.size() >= kMostLines) { bad(a.name, file, nr, "only the first 500 lines count"); break; }
        Line x;
        x.nr = nr;
        if (l.size() < 2000) for (const std::string& p : util::split(l, '|')) x.f.push_back(util::trim(p));
        if (x.f.size() < least && ++told > 20) { if (told == 21) bad(a.name, file, nr, "and more like it"); continue; }
        if (x.f.size() < least) { bad(a.name, file, nr, util::fmt("needs %d parts with | between them", int(least))); continue; }
        v.push_back(x);
    }
    return v;
}
void photo(const Folder& a, const std::string& name, const std::wstring& to) {  // (only where the game or the mod has none, or it's newer)
    const std::wstring from = a.dir + L"pictures\\" + util::toWide(name) + L".jpg";
    if (name.empty() || name.find_first_of("\\/:*?\"<>|") != std::string::npos) return;
    WIN32_FILE_ATTRIBUTE_DATA f{}, t{};
    if (!GetFileAttributesExW(from.c_str(), GetFileExInfoStandard, &f) || f.nFileSizeHigh || f.nFileSizeLow > 3000000 || (f.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return;
    if (GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &t) && f.nFileSizeLow == t.nFileSizeLow && !CompareFileTime(&f.ftLastWriteTime, &t.ftLastWriteTime)) return;
    CreateDirectoryW((util::dataDir() + L"phone").c_str(), nullptr), CreateDirectoryW(to.substr(0, to.rfind(L'\\')).c_str(), nullptr);
    CopyFileW(from.c_str(), to.c_str(), FALSE);
}
std::vector<std::string> carLines() { return g_carLines; }
std::string carName(uint64_t key) { const auto i = g_carName.find(key); return i == g_carName.end() ? std::string() : i->second; }
int64_t carPrice(const std::string& model) { const auto i = g_carPrice.find(util::lower(model)); return i == g_carPrice.end() ? 0 : i->second; }
std::vector<std::string> designs() {
    static std::map<std::string, size_t> told;
    std::vector<std::string> v;
    for (const Folder& a : g_on) {
        size_t n = 0;
        for (const std::wstring& f : inside(a.dir + L"designs\\*.txt", false)) if (n < 50 && f.size() > 4) v.push_back(a.name + "/" + util::toUtf8(f.substr(0, f.size() - 4))), ++n;
        if (n > told[a.name]) added(a.name, "designs", int(n - told[a.name])), told[a.name] = n;
    }
    return v;
}
std::wstring designAt(const std::string& s) {
    const size_t p = s.find('/');
    for (const Folder& a : g_on) if (p != std::string::npos && a.name == s.substr(0, p) && s.find_first_of("\\/:*?\"<>|", p + 1) == std::string::npos) return a.dir + L"designs\\" + util::toWide(s.substr(p + 1));
    return root() + L"none";
}

void load() {
    g_all.clear(), g_on.clear(), g_carPrice.clear(), g_carName.clear(), g_carLines.clear();
    CreateDirectoryW(root().c_str(), nullptr);
    g_ini.load(iniPath());
    for (const std::wstring& w : inside(root() + L"*", true)) {
        if (g_all.size() >= kMost) break;
        Have a;
        a.name = util::toUtf8(w), a.title = clean(a.name, 40), a.dir = root() + w + L"\\";
        if (a.name.find('=') != std::string::npos || a.title.empty() || a.name.size() > 80) { util::log("add-on %s: its folder needs a simpler name", a.name.c_str()); continue; }
        if (!any(a.dir))  // "Extract All" makes a folder in a folder
            if (const auto in = inside(a.dir + L"*", true); in.size() == 1 && any(a.dir + in[0] + L"\\")) a.dir += in[0] + L"\\";
        for (const std::string& raw : util::readLines(a.dir + L"addon.txt")) {
            const size_t e = raw.find('=');
            if (e == std::string::npos || raw[0] == '#') continue;
            const std::string k = util::lower(util::trim(raw.substr(0, e))), v = raw.substr(e + 1);
            if (k == "name") { if (const std::string t = clean(v, 40); !t.empty()) a.title = t; }
            else if (k == "author") a.author = clean(v, 40);
            else if (k == "version") a.version = clean(v, 16);
            else if (k == "about") a.about = clean(v, 300);
            else if (k == "needs") a.needs = clean(v, 16);
        }
        a.on = g_ini.geti("off." + a.name, 0) != 1, a.mine = g_ini.geti("mine." + a.name, 0) == 1;
        const bool empty = !any(a.dir), old = number(a.needs) > kVersion;
        a.runs = a.on && !empty && !old;
        g_all.push_back(a);
        if (empty) bad(a.name, "", 0, "There's nothing of an add-on in this folder");
        if (old) bad(a.name, "", 0, "It needs Vice Living " + a.needs + " or newer");
    }
    for (const std::wstring& z : inside(root() + L"*.zip", false)) {
        Have a;
        a.name = util::toUtf8(z), a.title = clean(a.name, 40);
        if (g_all.size() < kMost && !a.title.empty()) g_all.push_back(a), bad(a.name, "", 0, "It's still zipped. Right-click it in the addons folder and choose Extract All");
    }
    // Two starts in a row that didn't get far: the add-ons that are new since the last good one stay off (the switch puts them on again)
    const int tries = g_ini.geti("starting", 0);
    if (tries >= 2)
        for (Have& a : g_all)
            if (a.runs && g_ini.geti("good." + a.name, 0) != 1) {
                a.on = a.runs = false, ++g_missing, g_ini.seti("off." + a.name, 1);
                bad(a.name, "", 0, "The game didn't get going twice with this one, so it's switched off");
            }
    for (const Have& a : g_all) if (a.runs) g_on.push_back({a.name, a.dir});
    if (!g_on.empty() || tries) g_ini.seti("starting", g_missing || g_on.empty() ? 0 : tries + 1), save();
    cars();
    if (!g_all.empty()) util::log("add-ons: %zu there, %zu switched on", g_all.size(), g_on.size());
}
// What a list names has to be in the game: a wrong letter, or something from another version of it. Known only once the game runs.
struct Named { std::string name, file, model; int line = 0; bool car = false; };
std::vector<Named> g_named;
std::set<std::string> g_gone;
void model(const std::string& name, const char* file, int line, const std::string& m, bool car) { g_named.push_back({name, file, m, line, car}); }
bool gone(const std::string& m) { return !g_gone.empty() && g_gone.count(util::lower(m)) != 0; }
void lookAtNamed() {
    const std::vector<Named> all = std::move(g_named);
    g_named.clear();
    for (const Named& n : all) {
        const uint64_t key = util::modelKey(n.model);
        if (n.car ? game::modelIsVehicle(key) : game::modelValid(key)) continue;
        g_gone.insert(n.model), added(n.name, n.car ? "cars" : "pieces", -1);
        bad(n.name, n.file.c_str(), n.line, n.car ? "the game has no vehicle called " + n.model : "the game has nothing called " + n.model);
    }
    if (g_gone.empty()) return;
    homes::furnGone(), phone::touch();
}
void tick(double now) {
    if (!g_named.empty()) lookAtNamed();
    if (g_through) return;
    if (!g_from) g_from = now;
    if (now - g_from < 20.0) return;
    g_through = true;
    if (g_missing) util::notify("The game didn't get going twice, so %d new add-on%s switched off. Real Estate > Add-ons has the switch", g_missing, g_missing == 1 ? " is" : "s are");
    if (g_on.empty()) return;
    g_ini.seti("starting", 0);
    for (const Folder& a : g_on) g_ini.seti("good." + a.name, 1);
    save();
}

// f folder, n name, by, v version, t about, on the switch, now: it's in this game, has [[what, how many]], bad [what's wrong]
std::string phoneJson() {
    std::string s = "\"addons\":[";
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Have& a = g_all[i];
        s += util::fmt("%s{\"f\":%s,\"n\":%s,\"by\":%s,\"v\":%s,\"t\":%s,\"on\":%s,\"now\":%s,\"mine\":%s,\"has\":[", i ? "," : "", phone::js(a.name).c_str(), phone::js(a.title).c_str(), phone::js(a.author).c_str(),
                       phone::js(a.version).c_str(), phone::js(a.about).c_str(), a.on ? "true" : "false", a.runs ? "true" : "false", a.mine ? "true" : "false");
        for (size_t k = 0; k < a.has.size(); ++k) s += util::fmt("%s[%s,%d]", k ? "," : "", phone::js(a.has[k].first).c_str(), a.has[k].second);
        s += "],\"bad\":[";
        for (size_t k = 0; k < a.bad.size(); ++k) s += (k ? "," : "") + phone::js(a.bad[k]);
        s += "]}";
    }
    return s + "]";
}
std::string picking() { return g_picking; }
void stopPicking() { g_picking.clear(), phone::touch(); }
void keep(const std::string& name, const std::string& model, const std::wstring& photo) {
    const Have* a = find(name);
    if (!a || !modelName(model)) return;
    CreateDirectoryW((a->dir + L"pictures").c_str(), nullptr);
    CopyFileW(photo.c_str(), (a->dir + L"pictures\\" + util::toWide(model) + L".jpg").c_str(), FALSE);
}
int pick(const std::string& model, const std::string& label, int price) {
    Have* a = find(g_picking);
    if (!a || !modelName(model)) return 0;
    if (!append(a->dir + L"furniture.txt", "# department|model|name|price|kind|design\n", a->title + "|" + model + "|" + clean(label, 48) + "|" + std::to_string(price))) return 0;
    added(a->name, "pieces"), phone::touch();
    for (const auto& h : a->has) if (h.first == "pieces") return h.second;
    return 0;
}
namespace {
std::string fileName(const std::string& name) {  // a name Windows takes for a file
    std::string o;
    for (const char c : clean(name, 40)) if (!strchr("/:*?.=;#[]", c)) o += c;
    return util::trim(o);
}
std::string make(const std::string& asked) {
    const std::string title = clean(asked, 40), name = fileName(asked);
    if (name.empty()) return "Type a name first";
    if (g_all.size() >= kMost) return "There are too many add-ons in the folder";
    const std::wstring dir = root() + util::toWide(name) + L"\\";
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) return "There's an add-on called " + name + " already";
    CreateDirectoryW(root().c_str(), nullptr);
    if (!CreateDirectoryW(dir.c_str(), nullptr) || !util::writeFile(dir + L"addon.txt", "# A Vice Living add-on. To share it: right-click this folder, Compress to ZIP file. Whoever gets it puts the folder into ViceLiving\\addons.\n"
                                                                                  "name = " + title + "\nauthor = \nversion = 1.0\nabout = \nneeds = " + util::fmt("%d.%d", kVersion / 100, kVersion % 100) + "\n"))
        return "Its folder can't be made";
    Have a;
    a.name = name, a.title = title, a.version = "1.0", a.dir = dir, a.on = a.runs = a.mine = true;
    g_all.push_back(a), g_on.push_back({a.name, a.dir});
    g_ini.set("mine." + name, "1"), g_ini.set("good." + name, "1"), save(), phone::touch();
    util::log("add-on %s: made", name.c_str());
    return title + " is made. Now put something in it";
}
}  // namespace
std::string phoneAct(const std::string& act, const std::string& id) {
    if (act == "make") return make(id);
    const size_t bar = id.find('|');  // FOLDER|NAME[|KIND]
    Have* a = find(id.substr(0, bar));
    if (!a || a->dir.empty()) return "That add-on isn't there any more";
    if (act != "switch") {
        if (!a->mine) return "You can only add to one you made here";
        const std::vector<std::string> f = util::split(id, '|');
        const std::string name = f.size() > 1 ? clean(f[1], 40) : "";
        std::string why;
        if (act == "pick") { g_picking = a->name; return "Put the phone away and look at something you'd like to sell"; }
        if (name.empty()) return "Type a name first";
        if (act == "design") {
            CreateDirectoryW((a->dir + L"designs").c_str(), nullptr);
            why = homes::designInto(a->dir + L"designs\\" + util::toWide(fileName(name)) + L".txt", name);
            if (!why.empty()) return why;
            phone::touch();
            return name + " is part of " + a->title + " now";
        }
        if (act == "outfit" || act == "place") {
            const bool look = act == "outfit";
            const std::string line = look ? clothes::outfitLine(fileName(name), name, &why) : biz::placeLine(name, f.size() > 2 ? f[2] : "", &why);
            if (line.empty()) return why;
            if (!append(a->dir + (look ? L"outfits.txt" : L"businesses.txt"), look ? "# key|M or F|name|where it's worn|ITEM,ITEM,...\n" : "# name|kind|x|y|z|area|price|income\n", line)) return "Its folder can't be written to";
            added(a->name, look ? "outfits" : "places"), phone::touch();
            return name + (look ? " is in the Boutique the next time you start the game" : " is for sale the next time you start the game");
        }
        return "Unknown request";
    }
    a->on = !a->on;
    g_ini.set("off." + a->name, a->on ? "" : "1");
    save(), phone::touch();
    return a->on == a->runs ? "It stays as it is" : a->on ? a->title + " comes in the next time you start the game" : a->title + " is off the next time you start the game";
}
std::string command(const std::string& line) {
    if (const size_t p = line.find(' '); p != std::string::npos) return phoneAct(line.substr(0, p), line.substr(p + 1));
    if (line == "stop") return stopPicking(), "stopped";
    if (line == "starts") return "starting=" + g_ini.get("starting");
    return phoneJson();
}
}  // namespace addon
