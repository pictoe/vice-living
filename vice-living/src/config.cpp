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
    {"street_greetings", "People know you", "Where you're liked, somebody on the street waves now and then. Where you're feared, people take a step back.", true, false},
};
struct PartItem { const char *name, *title, *about; };
constexpr PartItem kPartList[kParts] = {
    {"homes", "Homes", "Homes and motel rooms, furniture, Rearrange House, camping, empty lots."},
    {"garages", "Garages", "The garages for sale all over the map, and the ones that come with homes."},
    {"cars", "Cars", "The Cars app: buying cars, keeping them, the workshop and the Mod Shop."},
    {"businesses", "Businesses", "Buying businesses, staff, shifts at the counter, trouble at your place."},
    {"underworld", "Underworld", "Hideouts, burglary, the dealer career and Clean-Up. Burglary alone: break_ins, further down."},
    {"boutique", "Boutique", "Buying clothes, outfits and looks on the phone."},
    {"pets", "Pets", "Dogs and cats that live with you."},
};
bool g_parts[kParts], g_partsNow[kParts], g_partsIn = false;  // as set, and as the game started with them
struct KeyItem { const char* name; unsigned bit; };  // the phone's buttons, as a pad has them
constexpr KeyItem kKeys[] = {{"key_up", 0x1}, {"key_down", 0x2}, {"key_left", 0x4}, {"key_right", 0x8}, {"key_open", 0x1000}, {"key_back", 0x2000}};
constexpr int kKeyCount = int(std::size(kKeys));
std::string g_keyText[kKeyCount];   // as written in config.ini
std::vector<int> g_keyOf[kKeyCount];
// "w", "num 8", "page up", "f5" -> the key's number, 0: no such key
int keyNumber(std::string n) {
    n = util::lower(util::trim(n));
    n.erase(std::remove_if(n.begin(), n.end(), [](char c) { return c == ' ' || c == '_' || c == '-'; }), n.end());
    if (n.size() == 1 && ((n[0] >= 'a' && n[0] <= 'z') || (n[0] >= '0' && n[0] <= '9'))) return toupper(n[0]);
    if (n.size() > 1 && n[0] == 'f' && isdigit((unsigned char)n[1])) { const int k = atoi(n.c_str() + 1); return k >= 1 && k <= 24 ? VK_F1 + k - 1 : 0; }
    for (const char* p : {"numpad", "num"}) if (const size_t l = strlen(p); n.size() == l + 1 && n.compare(0, l, p) == 0 && isdigit((unsigned char)n[l])) return VK_NUMPAD0 + n[l] - '0';
    static const std::pair<const char*, int> kNames[] = {{"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT}, {"enter", VK_RETURN}, {"return", VK_RETURN}, {"space", VK_SPACE}, {"backspace", VK_BACK}, {"tab", VK_TAB},
        {"pageup", VK_PRIOR}, {"pagedown", VK_NEXT}, {"home", VK_HOME}, {"end", VK_END}, {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"shift", VK_SHIFT}, {"ctrl", VK_CONTROL}, {"control", VK_CONTROL}, {"alt", VK_MENU}, {"capslock", VK_CAPITAL},
        {"comma", VK_OEM_COMMA}, {"period", VK_OEM_PERIOD}, {"plus", VK_ADD}, {"minus", VK_SUBTRACT}, {"multiply", VK_MULTIPLY}, {"divide", VK_DIVIDE}, {"mouse3", VK_MBUTTON}, {"mouse4", VK_XBUTTON1}, {"mouse5", VK_XBUTTON2}};
    for (const auto& k : kNames) if (n == k.first) return k.second;
    return 0;
}
void keysFrom(int i, const std::string& text) {
    g_keyText[i] = util::trim(text), g_keyOf[i].clear();
    for (const std::string& n : util::split(g_keyText[i], ',')) {
        if (util::trim(n).empty()) continue;
        if (const int k = keyNumber(n)) g_keyOf[i].push_back(k);
        else util::log("config: %s: no key is called '%s'", kKeys[i].name, util::trim(n).c_str());
    }
}
bool g_server = false, g_locked = false, g_in = false;
bool g_alone[kWhats], g_on[kWhats];
bool g_mouse = false;    // (issue #67) a mouse pointer in the phone's apps, where the game draws them. ViceLivingLink.asi reads it (link\\mouse.cpp)
bool g_asFiles = false;  // (v1.31) the phone's pages as files, a new picture for every one, as up to 1.30. ViceLivingLink.asi reads it (link\glass.cpp)
std::string g_simple = "auto";  // who draws the phone's pages: auto, yes (the game), no (the phone program), small (as on a console). ViceLivingLink.asi reads it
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
    s += "\r\n[parts of the mod]\r\n; For when another mod does one of these. Set to no, that part isn't there from the next start of the game. What you own\r\n; of it is kept, and comes back with it.\r\n";
    for (int p = 0; p < kParts; ++p) s += "; " + std::string(kPartList[p].about) + "\r\n" + kPartList[p].name + " = " + (g_parts[p] ? "yes" : "no") + "\r\n";
    s += "\r\n[phone]\r\n; Who draws the phone's pages. yes: the game itself, without the phone program beside it (ViceLivingPhone.exe, WebView2).\r\n; no: always the phone program. auto: the phone program, and the game where that can't run or is slow. Counts from the next app you open.\r\nsimple = " + g_simple + "\r\n; How a page gets to the graphics card. auto: always into the same picture, where VISE (1.2.6 and newer) can do that. files: a new picture for\r\n; every page, as before 1.31. Try files if the apps show old or mixed-up pages.\r\npictures = " + (g_asFiles ? "files" : "auto") + "\r\n; The mouse in the apps: a pointer, left button to choose, right button to go back, the wheel to scroll. Only where the game draws the pages\r\n; (simple = yes, or auto where the phone program can't run or is slow). Counts from the next app you open.\r\nmouse = " + (g_mouse ? "yes" : "no") + "\r\n";
    s += "\r\n; Keys of your own for Vice Living's phone apps, beside the arrows, Enter and R. Names as on the keyboard, several with commas between:\r\n; key_up = W, Num 8    Others: Page Up, Home, Tab, F5, Shift, Ctrl, Alt, Comma, Mouse 4.\r\n";
    for (int i = 0; i < kKeyCount; ++i) s += std::string(kKeys[i].name) + " = " + g_keyText[i] + "\r\n";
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
    for (bool& p : g_parts) p = true;
    g_simple = "auto", g_asFiles = g_mouse = false;
    std::string part;
    int known = 0;
    for (const std::string& raw : lines) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { part = util::lower(l); continue; }
        const size_t q = l.find('=');
        if (q == std::string::npos) continue;
        const std::string k = util::lower(util::trim(l.substr(0, q))), v = l.substr(q + 1);
        if (part == "[parts of the mod]") { for (int p = 0; p < kParts; ++p) if (k == kPartList[p].name) g_parts[p] = yes(v, true), ++known; }
        else if (part == "[phone]") { if (k == "simple") { const std::string is = util::lower(util::trim(v)); g_simple = is == "small" || is == "yes" || is == "no" ? is : "auto", ++known; } else if (k == "pictures") g_asFiles = util::lower(util::trim(v)) == "files", ++known; else if (k == "mouse") g_mouse = yes(v, false), ++known; for (int i = 0; i < kKeyCount; ++i) if (k == kKeys[i].name) keysFrom(i, v), ++known; }
        else if (k == "server_mode") g_server = yes(v, false), ++known;
        else if (k == "locked") g_locked = yes(v, false), ++known;
        else for (int w = 0; w < kWhats; ++w) if (k == kAll[w].name) { bool& b = (part == "[on a server]" ? g_on : g_alone)[w]; b = yes(v, b), ++known; }
    }
    g_stamp = stamp();
    if (!g_partsIn) g_partsIn = true, std::copy(g_parts, g_parts + kParts, g_partsNow);
    if (known < 5 + 2 * kWhats + kParts + kKeyCount) write();  // new, or from an older version: the lines it lacks are added
    util::log("config: %s", json().c_str());
}
void load() { if (!g_in) read(); }
int slowNow() {  // phone-slow.txt, from link\\link.cpp: 1 the phone program is slow here, 2 it gave no picture at all
    const std::wstring f = util::dataDir() + L"phone-slow.txt";
    if (!util::fileExists(f)) return 0;
    const std::vector<std::string> l = util::readLines(f);
    return !l.empty() && l[0].find("no picture") != std::string::npos ? 2 : 1;
}
}  // namespace

bool console() {
    static const bool is = [] {
        std::wstring d = util::dataDir();
        for (wchar_t& c : d) c = wchar_t(towlower(c));
        return d.rfind(L"c:\\viceport", 0) == 0 || util::fileExists(util::dataDir() + L"console.txt");  // (console.txt: to try it on a PC)
    }();
    return is;
}
bool simpleMay() { load(); return console() || g_simple != "no"; }
bool serverMode() { load(); return g_server; }
bool part(Part p) { load(); return !g_partsIn || g_partsNow[p]; }
const char* partOff(const std::string& what) {
    const Part p = what == "homes" ? Homes : what == "garages" ? Garages : what == "garage" || what == "shop" ? CarsPart : what == "biz" || what == "eve" ? Businesses : what == "clothes" ? Boutique : what == "pets" ? Pets
                 : what == "crime" || what == "deal" || what == "burg" || what == "clean" || what == "back" ? Underworld : kParts;
    return p == kParts || part(p) ? nullptr : kPartList[p].title;
}
unsigned phoneKeys() {  // which of the phone's buttons the player's own keys hold down now
    load();
    unsigned b = 0;
    for (int i = 0; i < kKeyCount; ++i) for (const int k : g_keyOf[i]) if (GetAsyncKeyState(k) & 0x8000) b |= kKeys[i].bit;
    return b;
}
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
    // link\\link.cpp found the phone program slow here and wrote it down: the game draws the pages from now on
    static int slow = -1;
    const int is = slowNow();
    if (slow == 0 && is) util::notify(is == 2 ? "The phone program can't show its pages on this PC: the game draws them now" : "The phone program is slow on this PC: from the next app you open, the game draws the pages"), phone::touch();
    slow = is;
}
std::string act(const std::string& id) {
    load();
    if (g_locked) return "These are set by config.ini: the server you play on decides";
    std::string said;
    if (id == "server_mode") g_server = !g_server, said = g_server ? "Server Mode is on: the world around you is left alone" : "Server Mode is off";
    else if (id == "simple") g_simple = g_simple == "auto" ? "yes" : g_simple == "no" ? "auto" : "no", said = g_simple == "auto" ? "Pages: the phone program, or the game where that can't run or is slow" : g_simple == "no" ? "Pages: always the phone program" : "Pages: always the game";
    else if (id == "mouse") g_mouse = !g_mouse, said = g_mouse ? "Mouse in the apps: on" : "Mouse in the apps: off";
    else
        for (int w = 0; w < kWhats; ++w)
            if (id == kAll[w].name) { bool& b = (g_server ? g_on : g_alone)[w]; b = !b, said = std::string(kAll[w].title) + (b ? ": on" : ": off"); }
    if (id.rfind("part.", 0) == 0)
        for (int p = 0; p < kParts; ++p)
            if (id.substr(5) == kPartList[p].name) g_parts[p] = !g_parts[p], said = std::string(kPartList[p].title) + (g_parts[p] ? ": on from the next start of the game" : ": off from the next start of the game");
    if (said.empty()) return "Unknown request";
    write(), phone::touch();
    util::log("config: %s", json().c_str());
    return said;
}
std::string json() {
    std::string s = std::string("{\"server\":") + (g_server ? "true" : "false") + ",\"locked\":" + (g_locked ? "true" : "false") + ",\"simple\":\"" + g_simple + "\"" + (console() ? "" : g_mouse ? ",\"mouse\":true" : ",\"mouse\":false") + (slowNow() ? util::fmt(",\"slow\":%d", slowNow()) : "") + ",\"list\":[";
    for (int w = 0; w < kWhats; ++w) s += util::fmt("%s[\"%s\",\"%s\",\"%s\",%d]", w ? "," : "", kAll[w].name, kAll[w].title, kAll[w].about, may(What(w)) ? 1 : 0);
    s += "],\"parts\":[";
    for (int p = 0; p < kParts; ++p) s += util::fmt("%s[\"part.%s\",\"%s\",\"%s\",%d,%d]", p ? "," : "", kPartList[p].name, kPartList[p].title, kPartList[p].about, g_parts[p] ? 1 : 0, part(Part(p)) ? 1 : 0);
    return s + "]}";
}
std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "without") {  // without [NAME...]: these parts off right now, all others on (tests: no new start of the game)
        std::string off;
        for (int p = 0; p < kParts; ++p) { g_partsNow[p] = (" " + arg + " ").find(" " + std::string(kPartList[p].name) + " ") == std::string::npos; if (!g_partsNow[p]) off += std::string(" ") + kPartList[p].name; }
        return "off now:" + off;
    }
    return sub.empty() || sub == "json" ? json() : act(sub);
}
}  // namespace config
