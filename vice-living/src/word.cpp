// Vice Living - word gets around (v1.31): see word.h. Your name around town (standing.cpp) moved prices and takings; this is the part of it you hear from.
// Every few days somebody from an area that knows you writes:
//   liked   a home or a business there that's about to go up for sale: cheaper for you, till the next midnight. After that it costs what it costs everybody.
//   feared  somebody who'd rather not have you around for a while pays for it. Take the money and your name there grows; say no, and people think better of you.
// One thing at a time, and never two days in a row. What was bought this way sells for no more than what was paid (businesses.cpp and homes.cpp: "crane.",
// "word."): it's a favor, not a money machine.
//
// word.ini: kind (home, biz, pay), id, name, area, who, pct, pay, till (the day it ends), next (the earliest day for another one), heard (how many so far).
#include "word.h"
#include "config.h"
#include "dealer.h"
#include "parts.h"
#include "standing.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <vector>

namespace economy { int chance(int n); int dateNumber(); int incomePercent(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace homes { std::string moneyText(int64_t v); bool rumorHome(const std::string& area, int roll, std::string* id, std::string* name); }
namespace biz { bool rumorPlace(const std::string& area, int roll, std::string* id, std::string* name); }

namespace word {
namespace {
util::Ini g_ini;
bool g_read = false, g_paying = false;
std::string g_id;            // what's cheaper now, in memory: asked about for every home and business each time the phone reads its lists
int g_pct = 0, g_till = -1, g_hour = -1;
double g_tick = 0;
void save() { g_ini.save(worlds::dir() + L"word.ini", "Vice Living: what somebody has told you, and when the next one may"); }
void load() {
    if (g_read) return;
    g_read = true, g_ini.load(worlds::dir() + L"word.ini");
    const std::string k = g_ini.get("kind");
    g_id = k == "home" || k == "biz" ? g_ini.get("id") : "", g_pct = std::clamp(g_ini.geti("pct", 0), 0, 30), g_till = g_ini.geti("till", -1);
}
bool open() { load(); return !g_ini.get("kind").empty() && economy::dateNumber() < g_till; }
void over(const char* why) {
    util::log("word: over (%s): %s", why, g_ini.get("name").c_str());
    for (const char* k : {"kind", "id", "name", "area", "who", "pct", "pay", "till"}) g_ini.set(k, "");
    g_id.clear(), g_pct = 0, g_till = -1, save(), phone::touch();
}
const char* const kWho[] = {"Marisol", "Dwayne", "Ines", "Terrence", "Yolanda", "Hank", "Priya", "Otis", "Carmen", "Leroy"};
// A word from that area, if there's something to tell. KIND: "" whatever fits (tests name one).
bool hear(const std::string& area, std::string kind) {
    const int liked = standing::liked(area), feared = standing::feared(area);
    if (kind.empty()) kind = feared > liked || (feared >= 30 && economy::chance(3) == 0) ? "pay" : economy::chance(2) ? "home" : "biz";
    std::string id, name, text, plain;
    const std::string who = kWho[economy::chance(int(std::size(kWho)))];
    const int day = economy::dateNumber(), pct = std::min(25, 10 + liked / 10 + economy::chance(5));
    if (kind == "pay") {
        if (!config::part(config::Underworld)) return false;
        const int64_t pay = std::max<int64_t>(200, (500 + 40 * feared + economy::chance(600)) * int64_t(economy::incomePercent()) / 100 / 50 * 50);
        g_ini.set("pay", std::to_string(pay)), name = area;
        text = util::fmt("You don't know me. Stay away from %s tonight, and there's %s in it for you. Yes or no?", area.c_str(), homes::moneyText(pay).c_str());
        plain = util::fmt("Somebody in %s offers you %s to stay away tonight", area.c_str(), homes::moneyText(pay).c_str());
    } else {
        // (the other kind, when there's none of the first for sale there)
        const int roll = economy::chance(10000);
        bool got = kind == "home" ? homes::rumorHome(area, roll, &id, &name) : biz::rumorPlace(area, roll, &id, &name);
        if (!got) kind = kind == "home" ? "biz" : "home", got = kind == "home" ? homes::rumorHome(area, roll, &id, &name) : biz::rumorPlace(area, roll, &id, &name);
        if (!got) return false;
        text = util::fmt(kind == "home" ? "You didn't hear it from me: %s goes up for sale tomorrow. Take it today and it's %d%% less. They like you here." : "The owner of %s has had enough. Talk to them before midnight and it's %d%% less, because it's you.", name.c_str(), pct);
        plain = util::fmt("%s in %s is %d%% cheaper for you till midnight", name.c_str(), area.c_str(), pct);
        g_ini.seti("pct", pct);
    }
    g_ini.set("kind", kind), g_ini.set("id", id), g_ini.set("name", name), g_ini.set("area", area), g_ini.set("who", kind == "pay" ? "" : who);
    g_ini.seti("till", day + 1), g_ini.seti("next", day + 2 + economy::chance(3)), g_ini.seti("heard", g_ini.geti("heard", 0) + 1);
    save(), g_read = false, load();
    util::log("word: %s in %s: %s %s, %d%% (liked %d, feared %d)", kind.c_str(), area.c_str(), id.c_str(), name.c_str(), kind == "pay" ? 0 : pct, liked, feared);
    const std::string from = kind == "pay" ? "Unknown Number" : who + ", " + area;
    bank::tell(from, plain, from + ": " + text);
    phone::touch();
    return true;
}
}  // namespace

int off(const std::string& id) {
    load();
    return g_pct > 0 && id == g_id && economy::dateNumber() < g_till ? g_pct : 0;
}
void bought(const std::string& id) { if (off(id) > 0) over("you took it"); }

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 1;
    if (!parts::settled() || !game::exists(game::me()) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    load();
    const int day = economy::dateNumber(), h = CLOCK::GET_CLOCK_HOURS();
    if (day < 0) return;
    if (!g_ini.get("kind").empty() && (day >= g_till || g_till > day + 1)) over("its day is done");  // (or an older game was loaded)
    if (g_ini.geti("next", 0) > day + 6) g_ini.seti("next", day + 1), save();
    if (h == g_hour) return;
    const bool first = g_hour < 0;
    g_hour = h;
    if (first || h < 9 || h > 20 || open() || day < g_ini.geti("next", 0) || story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return;
    if (economy::chance(100) >= 14) return;
    std::vector<std::string> areas = standing::known(30);
    for (int k = 0; k < 4 && !areas.empty(); ++k) {  // (an area with nothing for sale has nothing to tell)
        const size_t i = size_t(economy::chance(int(areas.size())));
        if (hear(areas[i], "")) return;
        areas.erase(areas.begin() + long(i));
    }
}
std::string json() {  // "word":{"kind":"home|biz|pay","id":..,"name":..,"area":..,"who":..,"pct":..,"pay":..}
    if (!open()) return "\"word\":null";
    return util::fmt("\"word\":{\"kind\":%s,\"id\":%s,\"name\":%s,\"area\":%s,\"who\":%s,\"pct\":%d,\"pay\":%lld}", phone::js(g_ini.get("kind")).c_str(), phone::js(g_ini.get("id")).c_str(), phone::js(g_ini.get("name")).c_str(),
                     phone::js(g_ini.get("area")).c_str(), phone::js(g_ini.get("who")).c_str(), g_ini.geti("pct", 0), (long long)_atoi64(g_ini.get("pay", "0").c_str()));
}
std::string phoneAct(const std::string& act, const std::string&) {
    if (!open() || g_ini.get("kind") != "pay") return "Too late: nobody answers that number any more";
    const std::string area = g_ini.get("area");
    if (act == "no") {
        standing::did(area, "stayed"), over("you said no");
        return "You go where you like";
    }
    if (act != "pay") return "Unknown request";
    if (g_paying) return "One moment";
    const int64_t pay = _atoi64(g_ini.get("pay", "0").c_str());
    if (!jobs::post("paid to stay away", [area, pay, mark = parts::held(g_paying)] {
            if (!open() || g_ini.get("kind") != "pay") return;
            over("you took the money"), standing::did(area, "paidoff");
            dealer::earn("staying away", pay, [pay](const std::string& where) { util::notify("%s, %s. They won't see you tonight.", homes::moneyText(pay).c_str(), where.c_str()); });
        })) return "Too much is going on: try again in a moment";
    return "The money is on its way";
}
std::string lab(const std::string& sub, const std::string& arg) {  // word hear AREA|KIND | word pay | word no | word over | word off ID
    load();
    const auto a = util::split(arg, '|');
    if (sub == "hear" && !a.empty()) { if (open()) over("lab"); return hear(a[0], a.size() > 1 ? a[1] : "") ? json() : "nothing to tell there"; }
    if (sub == "pay" || sub == "no") return phoneAct(sub, "");
    if (sub == "over") { over("lab"); return "over"; }
    if (sub == "off") return std::to_string(off(arg));
    return json() + util::fmt(", next from day %d (today %d)", g_ini.geti("next", 0), economy::dateNumber());
}
}  // namespace word
