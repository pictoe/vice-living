// Needs (v1.20): Jason and Lucia each have four of them, Food, Sleep, Hygiene and Fun, that run down with the game's
// clock and that the things in your homes fill up again. Letting them run down never hurts and never stops you: it only
// costs you the bonus for being well looked after (shifts at your businesses pay 10% more while you feel great).
//
// The numbers stand on the prompts at home ("Shower (Hygiene 40%)"), and a mirror tells you all four. One file in the
// data folder, needs.ini, which is ours. The Real Estate app turns the whole thing off and on.
#include "kerosene.h"

#include <cmath>

namespace homes { bool anyHome(); bool seated(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first); }

namespace needs {
namespace {
enum Need { Food, Sleep, Hygiene, Fun, kNeeds };
struct Info { const char* key; const char* label; double hours; const char* low; };
const Info kInfo[kNeeds] = {  // hours: how many of the game's hours from full to empty (an hour is two real minutes)
    {"food", "Food", 30, "Getting hungry. A fridge or a cooker at home sorts that out."},
    {"sleep", "Sleep", 40, "Getting tired. A night in a bed at home sorts that out."},
    {"hygiene", "Hygiene", 48, "Time to freshen up. A shower or a bath at home sorts that out."},
    {"fun", "Fun", 48, "Getting bored. Work out, pet your pet or put your feet up at home."},
};
constexpr double kLow = 20, kAgain = 50, kGreat = 70, kStart = 80;
constexpr double kReminderGap = 600;  // real seconds between two reminders
constexpr int kSkip = 180;            // the clock jumped further than this many minutes: a mission or a save, not time lived

struct Lead { double v[kNeeds] = {kStart, kStart, kStart, kStart}; bool told[kNeeds] = {}; };
util::Ini g_ini;
std::map<std::string, Lead> g_leads;
bool g_loaded = false, g_on = true, g_dirty = false;
int g_clock = -1;       // the game's minute of the day when time was last counted
std::string g_who;      // whose needs that was
double g_nextLook = 0, g_nextSave = 0, g_nextTold = 0;

std::wstring file() { return util::dataDir() + L"\\needs.ini"; }
double clamp(double x) { return x < 0 ? 0 : x > 100 ? 100 : x; }

void load() {
    if (g_loaded) return;
    g_loaded = true;
    g_ini.load(file());
    g_on = g_ini.geti("on", 1) != 0;
    for (const char* who : {"jason", "lucia"}) {
        Lead l;
        for (int i = 0; i < kNeeds; ++i) {
            l.v[i] = clamp(g_ini.geti(std::string(who) + "." + kInfo[i].key, int(kStart * 10)) / 10.0);  // in tenths
            l.told[i] = l.v[i] <= kLow;
        }
        g_leads[who] = l;
    }
}
void save() {
    g_dirty = false;
    g_ini.seti("on", g_on ? 1 : 0);
    for (const auto& kv : g_leads)
        for (int i = 0; i < kNeeds; ++i) g_ini.seti(kv.first + "." + kInfo[i].key, int(std::lround(kv.second.v[i] * 10)));
    g_ini.save(file(), "# Vice Living: how Jason and Lucia are doing, in tenths of a percent\n");
}
std::string whoNow() {  // "" while you're neither of them (the screen is loading, or a mod made you someone else)
    const Ped me = game::me();
    if (!game::exists(me) || !wardrobe::isStoryCharacter(me)) return "";
    return PED::IS_PED_MALE(me) ? "jason" : "lucia";
}
Lead* lead() {
    load();
    if (!g_on) return nullptr;
    const std::string w = whoNow();
    return w.empty() ? nullptr : &g_leads[w];
}
int minuteNow() { return CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(); }
int percent(double v) { return int(std::lround(v)); }

void change(Lead& l, int need, double by) {
    l.v[need] = clamp(l.v[need] + by);
    if (l.v[need] >= kAgain) l.told[need] = false;
    g_dirty = true;
}
// the time since the last look, only off whoever you are: the other one looks after themselves meanwhile
void countTime(const std::string& who, Lead& l) {
    const int m = minuteNow();
    if (g_clock < 0 || g_who != who) { g_clock = m, g_who = who; return; }
    const int gone = (m - g_clock + 1440) % 1440;
    if (!gone) return;
    g_clock = m;
    if (gone >= kSkip) return;
    const double h = gone / 60.0;
    const bool rest = homes::seated();
    for (int i = 0; i < kNeeds; ++i) change(l, i, i == Fun && rest ? 20 * h : -100.0 / kInfo[i].hours * h);  // feet up
}
double mean(const Lead& l) {
    double s = 0;
    for (double v : l.v) s += v;
    return s / kNeeds;
}
const char* feeling(const Lead& l) {
    const double m = mean(l);
    return m >= kGreat ? "You feel great" : m >= 45 ? "You feel fine" : m >= 25 ? "You could use some looking after" : "You're worn out";
}
std::string all(const Lead& l) {
    std::string s;
    for (int i = 0; i < kNeeds; ++i) s += util::fmt("%s%s %d%%", i ? ", " : "", kInfo[i].label, percent(l.v[i]));
    return s;
}
int needOf(const std::string& kind) {  // the need a thing at home is mostly for
    if (kind == "fridge" || kind == "stove") return Food;
    if (kind == "bed") return Sleep;
    if (kind == "sink" || kind == "shower" || kind == "bath") return Hygiene;
    if (kind == "treadmill" || kind == "benchpress" || kind == "bike" || kind == "dumbbell") return Fun;
    return -1;
}
}

bool on() { load(); return g_on; }
void set(bool to) {
    load();
    g_on = to, g_clock = -1;
    save();
    util::log("needs: turned %s", to ? "on" : "off");
}
// " (Food 40%)" for the prompt of a thing that fills a need, or ""
std::string tag(const std::string& kind) {
    const int n = needOf(kind);
    const Lead* l = n < 0 ? nullptr : lead();
    return l ? util::fmt(" (%s %d%%)", kInfo[n].label, percent(l->v[n])) : "";
}
// what the mirror says
std::string line() {
    const Lead* l = lead();
    return l ? std::string(feeling(*l)) + ". " + all(*l) : "";
}
// one of the things at home was used; what to say about it, ". Food 85%", or ""
std::string used(const std::string& kind, bool held) {
    Lead* l = lead();
    const int n = needOf(kind);
    if (!l || n < 0) return "";
    countTime(whoNow(), *l);  // what it took is behind you before it does you good
    if (kind == "fridge") change(*l, Food, held ? 35 : 15);
    else if (kind == "stove") change(*l, Food, 100), change(*l, Fun, 5);
    else if (kind == "sink") change(*l, Hygiene, 30);
    else if (kind == "shower") change(*l, Hygiene, 100);
    else if (kind == "bath") change(*l, Hygiene, 100), change(*l, Fun, 15);
    else change(*l, Fun, 25), change(*l, Hygiene, -15), change(*l, Sleep, -5);
    save();
    util::log("needs: %s: %s", kind.c_str(), all(*l).c_str());
    return util::fmt(". %s %d%%", kInfo[n].label, percent(l->v[n]));
}
// slept through that many of the game's hours: the rest runs at half speed meanwhile
std::string slept(int hours, bool night) {
    Lead* l = lead();
    if (!l) return "";
    for (int i = 0; i < kNeeds; ++i)
        if (i != Sleep) change(*l, i, -50.0 / kInfo[i].hours * hours);
    change(*l, Sleep, night ? 100 : 40);
    g_clock = -1;  // counting starts again at the next look, when the clock shows the morning
    save();
    util::log("needs: slept %d hours: %s", hours, all(*l).c_str());
    return util::fmt(". Sleep %d%%", percent(l->v[Sleep]));
}
void fun(int by) {
    if (Lead* l = lead()) change(*l, Fun, by);
}
// a shift pays a tenth more while you feel great
bool great() {
    const Lead* l = lead();
    return l && mean(*l) >= kGreat;
}
std::string phoneJson() {
    const Lead* l = lead();
    return util::fmt("\"needs\":%s,\"feel\":\"%s\"", on() ? "true" : "false", l ? line().c_str() : "");  // plain words of ours: nothing to escape
}
void tick(double now) {
    if (now < g_nextLook) return;
    g_nextLook = now + 1.0;
    load();
    if (!g_on) return;
    const std::string who = whoNow();
    if (who.empty() || vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)) { g_clock = -1; return; }  // GET_IS_LOADING_SCREEN_ACTIVE
    Lead& l = g_leads[who];
    countTime(who, l);
    // not in the middle of trouble: a phone note about food can wait
    if (now >= g_nextTold && PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) == 0 && homes::anyHome())  // and only with a place of your own to do something about it
        for (int i = 0; i < kNeeds; ++i)
            if (l.v[i] <= kLow && !l.told[i]) {
                l.told[i] = true;
                g_nextTold = now + kReminderGap;
                bank::tell("Vice Living", kInfo[i].low, "", false);
                util::log("needs: %s is told about %s (%d%%)", who.c_str(), kInfo[i].key, percent(l.v[i]));
                break;
            }
    if (g_dirty && now >= g_nextSave) g_nextSave = now + 60.0, save();
}
std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "on" || sub == "off") set(sub == "on");
    Lead* l = lead();
    if (!l) return std::string("needs: ") + (g_on ? "you're neither of them" : "off");
    for (int i = 0; i < kNeeds; ++i)  // food|sleep|hygiene|fun <percent>, all <percent>
        if (!arg.empty() && (sub == kInfo[i].key || sub == "all")) change(*l, i, atof(arg.c_str()) - l->v[i]), g_nextTold = 0;
    return util::fmt("needs: %s: %s; %s", whoNow().c_str(), all(*l).c_str(), feeling(*l));
}
}
