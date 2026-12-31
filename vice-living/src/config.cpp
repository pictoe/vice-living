// config.cpp: see config.h. The file is always written whole, with what each line does above it.
#include "kerosene.h"
#include "config.h"

namespace phone { void touch(); }

namespace config {
namespace {
struct Item { const char *name, *title, *about; bool alone, server; };  // what each is without a server, and on one
constexpr Item kAll[kWhats] = {
    {"change_clock", "Sleeping moves the clock", "Sleeping and napping move the clock on. Off: you rest, and the time stays as it is.", true, false},
    {"change_police", "Police after a crime", "Crimes of this mod can put the police on you. Off: they only raise your Heat.", true, false},
    {"make_people", "People and pets", "Visitors, staff, guests, pets, a partner at home, buyers and customers on the street.", true, false},
    {"clear_strangers", "Strangers leave your home", "People who stand around in a home of yours are sent out or put out of sight, and whoever sits down on its land walks off.", true, false},
    {"write_save", "Homes per save", "A small note inside the game's save, so each save can have homes and businesses of its own.", true, false},
    {"street_deals", "Selling on the street", "The dealer career in the Underworld app. It needs make_people too.", true, true},
    {"dirty_money", "Dirty money", "Money from crime has to be cleaned before you can spend it. Off: it's yours right away.", true, true},
    {"arrest_costs", "Getting arrested costs you", "Bail, the bags in your pockets, a part of your dirty money. Off: only what the game itself takes.", true, true},
    {"break_ins", "Breaking into houses", "Burglary in the Underworld app: somebody else's house at night, and what lies about in it.", true, false},
    {"change_weather", "Livelier weather", "Storms, showers, fog and windy days that come and go. Off: the weather stays the game's own.", true, false},
    {"clear_cars", "The last owner's vehicles go", "Cars, trailers and boats the last owner left on the land of a home of yours are taken away while you look elsewhere. One you've driven stays.", true, false},
};
bool g_server = false, g_locked = false, g_in = false;
bool g_alone[kWhats], g_on[kWhats];
uint64_t g_stamp = 0;
std::wstring path() { return util::dataDir() + L"config.ini"; }
uint64_t stamp() {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    return GetFileAttributesExW(path().c_str(), GetFileExInfoStandard, &a) ? (uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime) : 0;
}
bool yes(std::string v, bool was) {
    v = util::lower(util::trim(v));
    return v == "yes" || v == "on" || v == "1" || v == "true" ? true : v == "no" || v == "off" || v == "0" || v == "false" ? false : was;
}
void write() {
    std::string s =
        "; Vice Living: what the mod may change in the world around you.\r\n"
        "; Open this in Notepad, change a yes or a no, save it: the game picks it up while it runs.\r\n"
        "; Deleted, it comes back with everything as it was made.\r\n\r\n"
        "[general]\r\n"
        "; Playing on a server? With yes, the list under [on a server] counts, else the one under [on your own].\r\n"
        "server_mode = " + std::string(g_server ? "yes" : "no") + "\r\n\r\n"
        "; For server owners: hand this file out with your mod list. With yes, players can't change it from the phone.\r\n"
        "locked = " + std::string(g_locked ? "yes" : "no") + "\r\n";
    for (int k = 0; k < 2; ++k) {
        s += k ? "\r\n[on a server]\r\n" : "\r\n[on your own]\r\n";
        for (int w = 0; w < kWhats; ++w) s += (k ? std::string() : "; " + std::string(kAll[w].about) + "\r\n") + kAll[w].name + " = " + ((k ? g_on : g_alone)[w] ? "yes" : "no") + "\r\n";
    }
    util::writeFile(path(), s);
    g_stamp = stamp();
}
void read() {
    static int tries = 0;
    const std::vector<std::string> lines = util::readLines(path());
    if (util::fileExists(path()) && std::none_of(lines.begin(), lines.end(), [](const std::string& l) { return l.find('=') != std::string::npos; }) && ++tries < 5) {
        g_in = true, g_stamp = 0;  // somebody is writing it right now: what's set stays, and it's looked at again in 3 seconds
        return util::log("config: nothing to read in config.ini yet");
    }
    tries = 0;
    g_in = true;
    g_server = g_locked = false;
    for (int w = 0; w < kWhats; ++w) g_alone[w] = kAll[w].alone, g_on[w] = kAll[w].server;
    std::string part;
    int known = 0;
    for (const std::string& raw : lines) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { part = util::lower(l); continue; }
        const size_t q = l.find('=');
        if (q == std::string::npos) continue;
        const std::string k = util::lower(util::trim(l.substr(0, q))), v = l.substr(q + 1);
        if (k == "server_mode") g_server = yes(v, false), ++known;
        else if (k == "locked") g_locked = yes(v, false), ++known;
        else for (int w = 0; w < kWhats; ++w) if (k == kAll[w].name) { bool& b = (part == "[on a server]" ? g_on : g_alone)[w]; b = yes(v, b), ++known; }
    }
    g_stamp = stamp();
    if (known < 2 + 2 * kWhats) write();  // new, or from an older version: the lines it lacks are added
    util::log("config: %s", json().c_str());
}
void load() { if (!g_in) read(); }
}  // namespace

bool serverMode() { load(); return g_server; }
bool may(What w) { load(); return (g_server ? g_on : g_alone)[w]; }
void clockOn(int hours, int minutes) { if (may(Clock)) CLOCK::ADD_TO_CLOCK_TIME(hours, minutes, 0); }
bool person(uint64_t key, Vector3 at, float heading, Ped* out, std::string* why) {
    if (may(People)) return vspawn::ped(key, at, heading, out, why);
    if (why) *why = "switched off in config.ini (make_people)";
    return false;
}
void tick(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 3;
    load();
    if (const uint64_t s = stamp(); s != g_stamp) read(), phone::touch();
}
std::string act(const std::string& id) {
    load();
    if (g_locked) return "These are set by config.ini: the server you play on decides";
    std::string said;
    if (id == "server_mode") g_server = !g_server, said = g_server ? "Server Mode is on: the world around you is left alone" : "Server Mode is off";
    else
        for (int w = 0; w < kWhats; ++w)
            if (id == kAll[w].name) { bool& b = (g_server ? g_on : g_alone)[w]; b = !b, said = std::string(kAll[w].title) + (b ? ": on" : ": off"); }
    if (said.empty()) return "Unknown request";
    write(), phone::touch();
    util::log("config: %s", json().c_str());
    return said;
}
std::string json() {
    std::string s = std::string("{\"server\":") + (g_server ? "true" : "false") + ",\"locked\":" + (g_locked ? "true" : "false") + ",\"list\":[";
    for (int w = 0; w < kWhats; ++w) s += util::fmt("%s[\"%s\",\"%s\",\"%s\",%d]", w ? "," : "", kAll[w].name, kAll[w].title, kAll[w].about, may(What(w)) ? 1 : 0);
    return s + "]}";
}
std::string lab(const std::string& sub, const std::string&) { load(); return sub.empty() || sub == "json" ? json() : act(sub); }
}  // namespace config
