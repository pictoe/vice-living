// feelings.cpp (v1.29): see feelings.h. One number from 0 to 100 for the two of you, whichever of them you play. What you do together
// moves it: the first talk of a day counts fully, the second half, the third a quarter, more than that nothing (nobody falls in love
// with a button). It goes down slowly, never under 10, and they never leave by themselves.
//
// Evenings: they text you now and then, or you ask. Dinner at home (something from the stove or the fridge, sit down together, a talk),
// or a night out at a restaurant, bar or club of yours (take them along, stay a while). One you agreed to and never came to hurts; one
// you turned down, or that a mission got in the way of, doesn't. Kept in feelings.ini, per save like everything that's yours.
#include "feelings.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "kerosene.h"
#include "livein.h"
#include "story.h"
#include "worlds.h"

namespace phone { void touch(); std::string js(const std::string& s); }
namespace needs { void fun(int by); }
namespace economy { int dateNumber(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace homes {
std::string moneyText(int64_t v); std::string cantAfford(int64_t price); bool payFor(int64_t price, std::string* how); std::string parcel(const std::string& id);
}
namespace biz { std::string nightOut(unsigned roll); bool yourPlace(const std::string& id, Vector3* at, std::string* name); }

namespace feelings {
namespace {
constexpr int kLowest = 100, kMost = 1000, kStart = 550;  // in tenths
constexpr int kStep[] = {200, 400, 650, 850};             // where the next level begins
const char* const kWord[] = {"Distant", "Cool", "Fine", "Very Close", "Inseparable"};
struct Kind { const char* key; const char* told; int by; };  // told: what it says on the phone, by: in tenths, the first time of a day
const Kind kKinds[] = {{"talk", "You talked", 15}, {"hug", "A hug", 25}, {"sofa", "Time on the sofa together", 30}, {"cook", "You cooked", 25}, {"party", "Your party", 40},
                       {"out", "You two went out", 35}, {"night", "A night side by side", 30}, {"police", "The police at your door", -50}, {"hurt", "You hurt them", -120}, {"snack", "", 0}, {"hug", "A kiss", 25}};
struct Present { const char* name; int64_t price; int by; };
const Present kGifts[] = {{"Flowers", 60, 40}, {"Something Sweet", 35, 30}, {"A Watch", 1200, 80}, {"Jewelry", 6000, 110}};
constexpr int kFrom = 18, kTill = 23;                     // an evening: the game's hours

util::Ini g_ini;
bool g_read = false, g_wanted = false;
double g_next = 0, g_near = 0, g_missing = 0;             // near: real seconds you two have been at the place; missing: that they've waited for you
std::mt19937 g_rng{std::random_device{}()};
std::wstring file() { return worlds::dir() + L"feelings.ini"; }
void load() { if (!g_read) g_read = true, g_ini.load(file()); }
void save() { g_ini.save(file(), "# Vice Living: how the two of you are doing, in tenths of a percent\n"); }
int today() { return economy::dateNumber(); }
int hour() { return CLOCK::GET_CLOCK_HOURS(); }
bool wanted() { load(); return g_ini.geti("on", 1) != 0; }
int value() { load(); return std::clamp(g_ini.geti("now", kStart), kLowest, kMost); }
int levelOf(int v) { int l = 0; while (l < 4 && v >= kStep[l]) ++l; return l; }
std::string them() { return livein::name(); }

void move(int by, const std::string& told) {
    const int was = value(), now = std::clamp(was + by, kLowest, kMost), a = levelOf(was), b = levelOf(now);
    if (by > 0) g_ini.seti("last_good", today());
    // the last five, newest first: "text|+3"
    std::string list = told + "|" + std::to_string(by);
    int n = 1;
    for (const std::string& s : util::split(g_ini.get("moments", ""), ';')) if (!s.empty() && n++ < 5) list += ";" + s;
    g_ini.set("moments", list), g_ini.seti("now", now), save(), phone::touch();
    util::log("feelings: %s: %+d, %d -> %d (%s)", told.c_str(), by, was, now, kWord[b]);
    if (a == b) return;
    if (b > a) util::notify("You and %s: %s", them().c_str(), kWord[b]);
    else util::notify("%s keeps a little more distance: %s", them().c_str(), kWord[b]);
}
// How often it happened today already, this time included
int count(const std::string& key) {
    const std::string k = "today." + key, was = g_ini.get(k, "");
    const size_t colon = was.find(':');
    const int n = 1 + (colon != std::string::npos && atoi(was.c_str()) == today() ? atoi(was.c_str() + colon + 1) : 0);
    g_ini.set(k, std::to_string(today()) + ":" + std::to_string(n));
    return n;
}
int worth(int by, int n) { return n == 1 ? by : n == 2 ? by / 2 : n == 3 ? by / 4 : 0; }

// ---- an evening together ----
struct Date { std::string state, kind, place; int day = 0; };  // state: "" none, "asked" they asked, "yes" it's on
Date date() { load(); return {g_ini.get("date.state", ""), g_ini.get("date.kind", ""), g_ini.get("date.place", ""), g_ini.geti("date.day", 0)}; }
bool step(const char* s) { return g_ini.geti(std::string("date.") + s, 0) != 0; }
void setDate(const Date& d) {
    g_ini.set("date.state", d.state), g_ini.set("date.kind", d.kind), g_ini.set("date.place", d.place), g_ini.seti("date.day", d.day);
    for (const char* s : {"food", "sat", "talk", "came"}) g_ini.set(std::string("date.") + s, "");
    g_near = g_missing = 0;
    g_ini.set("date.told", "");
    save(), phone::touch();
}
void noDate() { setDate(Date{}); g_ini.seti("ask_day", today() + 3 + int(g_rng() % 3)), save(); }
std::string placeName(const Date& d) {
    std::string n;
    Vector3 at{};
    return d.kind == "out" ? biz::yourPlace(d.place, &at, &n) ? n : "" : "home";
}
std::string planText(const Date& d) { return d.kind == "out" ? "A night out at " + placeName(d) : "Dinner at home"; }
std::string dayText(int day) { return day == today() ? "today" : "tomorrow"; }
bool inWindow(const Date& d) { return d.state == "yes" && d.day == today() && hour() >= kFrom && hour() < kTill; }
void mark(const char* s) {
    const Date d = date();
    if (!inWindow(d) || step(s)) return;
    g_ini.set(std::string("date.") + s, "1"), save(), phone::touch();
    util::log("feelings: the evening: %s", s);
    if (d.kind == "in" ? step("food") && step("sat") && step("talk") : step("came") && g_near >= 60) {
        noDate();
        needs::fun(40);
        move(120, d.kind == "in" ? "Dinner at home" : "A night out");
        bank::tell(them(), them() + ": \"That was a good evening.\"", "That was a good evening. Let's do it again soon.");
    }
}
// The day after, or late that evening: what became of it
void settle(const Date& d) {
    if (d.state == "asked") { util::log("feelings: their question stayed open"); return noDate(); }
    // A mission, a jump of the clock, or a day you weren't playing: nobody was waiting. Tomorrow, then.
    if (step("food") || step("sat") || step("talk") || g_near > 15) { noDate(); return move(40, "A quiet evening"); }  // you were there, if not for all of it
    if (g_missing < 90) {
        if (g_ini.geti("date.moved", 0)) { g_ini.set("date.moved", ""); util::log("feelings: the evening fell through twice, no harm"); return noDate(); }
        Date next = d;
        next.day = hour() >= kTill ? today() + 1 : today();
        setDate(next), g_ini.set("date.moved", "1"), save();
        util::log("feelings: something came up: %s", dayText(next.day).c_str());
        return bank::tell(them(), them() + ": \"Something came up? Let's do it " + dayText(next.day) + ".\"", "Something came up? Let's do it " + dayText(next.day) + ".");
    }
    g_ini.set("date.moved", "");
    noDate();
    move(-100, "You never came");
    bank::tell(them(), them() + " waited for you", "I waited for you. Forget it.");
}
std::string plan(const std::string& kind, int day) {
    Date d{"yes", kind, "", day};
    if (kind == "out" && (d.place = biz::nightOut(unsigned(g_rng()))).empty()) return "You have no restaurant, bar or club to go to yet";
    setDate(d), g_ini.set("date.moved", ""), save();
    util::log("feelings: %s, day %d (today is %d)", planText(d).c_str(), day, today());
    return "";
}
int freeDay() { return hour() < kTill - 1 ? today() : today() + 1; }
void dateTick(double passed) {
    Date d = date();
    const int t = today(), h = hour();
    if (t < 0) return;
    if (d.state.empty()) {  // time for them to ask?
        // (far ahead: an older save, or a new game)
        if (g_ini.geti("ask_day", 0) == 0 || g_ini.geti("ask_day", 0) > t + 6) { g_ini.seti("ask_day", t + 1), save(); return; }
        if (t < g_ini.geti("ask_day", 0) || h < 11 || h >= 16 || level() < Fine || story::on() || homes::homeHereId() == livein::home()) return;
        d.kind = "in", d.place = "", d.day = t, d.state = "asked";
        if (g_rng() % 2) if (const std::string p = biz::nightOut(unsigned(g_rng())); !p.empty()) d.kind = "out", d.place = p;
        setDate(d), g_ini.set("date.moved", ""), save();
        util::log("feelings: they ask: %s", planText(d).c_str());
        const std::string ask = d.kind == "out" ? "Take me out tonight? " + placeName(d) + ", any time from 18:00 to 23:00." : "Dinner at home tonight? Any time from 18:00 to 23:00.";
        return bank::tell(them(), them() + ": \"" + ask + "\" Answer on your home's page in Real Estate.", ask + " Tell me on our home's page in Real Estate.");
    }
    if (d.day - t > 1 || t - d.day > 3) return noDate();  // another save, or the calendar was turned
    if (d.kind == "out" && placeName(d).empty()) return noDate();  // sold in the meantime
    if (t > d.day || (t == d.day && h >= kTill)) return settle(d);
    if (!inWindow(d)) return;
    if (story::on()) return;
    const Ped me = game::me(), p = livein::person();
    const bool together = game::exists(p) && game::dist(game::coords(p), game::coords(me)) < 25.f;
    if (!step("told")) {
        g_ini.set("date.told", "1"), save();
        if (d.kind == "in" && together) util::notify("%s is waiting for dinner at home", them().c_str());  // (no message from somebody who stands beside you)
        else bank::tell(them(), d.kind == "out" ? them() + " is ready to go out. Hold E at them, then drive to " + placeName(d) : them() + " is waiting for dinner at home",
                        d.kind == "out" ? "I'm ready when you are. Pick me up at home?" : "I'm home. See you soon?");
    }
    if (!together) { if (d.kind == "out" || homes::homeHereId() != livein::home()) g_missing += passed; return; }  // (at home, but they aren't: not your fault)
    if (d.kind == "out" && livein::follows()) {
        Vector3 at{};
        std::string n;
        if (!biz::yourPlace(d.place, &at, &n)) return;
        const Vector3 m = game::coords(me);
        if (std::hypot(m.x - at.x, m.y - at.y) > 40.f) return;
        if (g_near == 0) util::notify("You're here. Stay a while: walk around, talk, hug");
        g_near += passed;
        if (g_near >= 60) mark("came");
    }
}
// What they have in for you when things are good: one of the shop's small pieces, in your storage
void presentTick() {
    if (g_ini.geti("present_day", 0) > today() + 7) g_ini.set("present_day", "");  // (far ahead: an older save, or a new game)
    if (level() < Close || g_ini.geti("present_day", 0) > today() || livein::follows() || homes::homeHereId() != livein::home() || !livein::awake()) return;
    if (g_ini.geti("present_day", 0) == 0) { g_ini.seti("present_day", today() + 1), save(); return; }  // not the minute they begin to like you
    g_ini.seti("present_day", today() + 4 + int(g_rng() % 3)), save();
    jobs::post("a present", [home = livein::home()] {
        const std::string what = homes::parcel(home);
        if (what.empty()) return;
        util::log("feelings: a present: %s", what.c_str());
        util::notify("%s got you something: %s. It's in storage", them().c_str(), what.c_str());
    });
}
}  // namespace

bool on() { return wanted() && !livein::home().empty(); }
int level() { return on() ? levelOf(value()) : int(Fine); }
int funOf(int by) { constexpr int k[] = {50, 75, 100, 125, 150}; return by * k[level()] / 100; }
void did(Moment m) {
    if (!on()) return;
    const Kind& k = kKinds[int(m)];
    const int n = count(k.key), by = worth(k.by, n);
    if (by) move(by, k.told); else save();
    if (m == Moment::Cook || m == Moment::Snack) mark("food");
    if (m == Moment::Sofa) mark("sat");
    if (m == Moment::Talk || m == Moment::Hug || m == Moment::Kiss) mark("talk");
}
void sitting() { if (on()) mark("sat"); }  // still side by side: they may have sat down before the evening began
std::string evening() {
    const Date d = date();
    return on() && d.state == "yes" ? planText(d) + ", " + dayText(d.day) + util::fmt(" from %d:00 to %d:00", kFrom, kTill) : "";
}
void tick(double now) {
    if (now < g_next) return;
    const double passed = std::min(2.0, now - g_next + 1.0);
    g_next = now + 1;
    if (!on() || game::lead() < 0 || game::me() != game::basePed() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const int t = today();
    if (t < 0) return;
    const Ped p = livein::person();
    if (game::exists(p)) {
        const bool chased = PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0;
        if (chased && !g_wanted && !livein::follows() && homes::homeHereId() == livein::home()) g_wanted = true, did(Moment::Police);
        if (!chased) g_wanted = false;
        if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, game::me(), TRUE, FALSE)) ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(p), did(Moment::Hurt);
    }
    // days without a good moment: from the third on it cools down, a little every day, never under Cool
    if (const int seen = g_ini.geti("day", 0); seen != t) {
        const int last = g_ini.geti("last_good", 0);
        g_ini.seti("day", t);
        if (!last || last > t) g_ini.seti("last_good", t);
        else if (seen && t > seen && t - last >= 3 && value() > 300) move(-std::min({15 * std::min(3, t - seen), value() - 300}), "Days without you");
        save();
    }
    dateTick(passed);
    presentTick();
}
std::string flip() {
    load();
    g_ini.seti("on", wanted() ? 0 : 1);
    if (!wanted()) setDate(Date{});
    save(), phone::touch();
    return wanted() ? "Feelings are on" : "Feelings are off: everything stays as it is between you two";
}
std::string request(const std::string& act, const std::string& arg) {
    if (act == "feelings") return flip();
    if (livein::home().empty()) return "Nobody lives with you";
    if (!on()) return "Feelings are off";
    const Date d = date();
    if (act == "gift") {
        const int k = atoi(arg.c_str());
        if (k < 0 || k >= int(std::size(kGifts))) return "Unknown request";
        if (g_ini.geti("gift_day", 0) == today()) return "One present a day is plenty";
        const Present& g = kGifts[k];
        if (const std::string no = homes::cantAfford(g.price); !no.empty()) return no;
        const bool sent = jobs::post("a present for them", [g, k] {
            std::string how;
            if (g_ini.geti("gift_day", 0) == today()) return;  // pressed twice
            if (!homes::payFor(g.price, &how)) return util::notify("%s", how.c_str());
            const bool again = g_ini.geti("gift", -1) == k;
            g_ini.seti("gift_day", today()), g_ini.seti("gift", k);
            move(again ? g.by / 2 : g.by, "Your present");
            util::notify("%s for %s (%s, %s)", g.name, them().c_str(), homes::moneyText(g.price).c_str(), how.c_str());
            bank::tell(them(), them() + " likes your present", again ? "Again? You're sweet, though." : "You didn't have to do that. Thank you!");
        });
        return sent ? "Sending it" : "One moment";
    }
    if (act == "yes" || act == "no") {
        if (d.state != "asked") return "Nothing is planned";
        if (act == "no") { noDate(); return them() + ": \"Another time, then.\""; }
        Date y = d;
        y.state = "yes", y.day = freeDay();
        setDate(y);
        return "It's a date: " + dayText(y.day) + ", any time from 18:00 to 23:00";
    }
    if (act == "calloff") {
        if (d.state != "yes") return "Nothing is planned";
        const bool late = inWindow(d);  // they're waiting already
        noDate();
        if (late) move(-40, "You called it off");
        return them() + (late ? ": \"Now you tell me?\"" : ": \"Okay. Another time.\"");
    }
    if (act == "date") {
        if (d.state == "yes") return "You two have plans already";
        if (level() < Cool) return them() + ": \"Not in the mood for that.\"";
        if (g_ini.geti("asked_day", 0) == today()) return "You asked today already";
        const int day = freeDay();
        if (const std::string no = plan(arg == "out" ? "out" : "in", day); !no.empty()) return no;
        g_ini.seti("asked_day", today()), save();
        return planText(date()) + ": " + dayText(day) + ", any time from 18:00 to 23:00";
    }
    return "Unknown request";
}
std::string json() {  // null while nobody lives with you; false: turned off
    if (livein::home().empty()) return "null";
    if (!on()) return "false";
    const Date d = date();
    std::string s = util::fmt("{\"now\":%d,\"word\":\"%s\",\"level\":%d,\"moments\":[", value() / 10, kWord[level()], level());
    int n = 0;
    for (const std::string& m : util::split(g_ini.get("moments", ""), ';'))
        if (const size_t bar = m.rfind('|'); bar != std::string::npos) s += (n++ ? "," : "") + ("[" + phone::js(m.substr(0, bar))) + "," + std::to_string(atoi(m.c_str() + bar + 1)) + "]";
    s += "],\"gifts\":[";
    for (int k = 0; k < int(std::size(kGifts)); ++k) s += util::fmt("%s[\"%s\",%lld]", k ? "," : "", kGifts[k].name, (long long)kGifts[k].price);
    s += util::fmt("],\"gave\":%s,\"date\":", g_ini.geti("gift_day", 0) == today() ? "true" : "false");
    if (d.state.empty()) s += "null";
    else {
        s += util::fmt("{\"state\":\"%s\",\"kind\":\"%s\",\"place\":%s,\"today\":%s,\"steps\":[", d.state.c_str(), d.kind.c_str(), phone::js(placeName(d)).c_str(), d.day == today() ? "true" : "false");
        if (d.kind == "in") s += util::fmt("[\"Something from your stove or fridge\",%d],[\"Sit down together\",%d],[\"Talk to them\",%d]", step("food"), step("sat"), step("talk"));
        else s += util::fmt("[\"Take them along\",%d],[\"Stay a while at the place\",%d]", livein::follows() ? 1 : 0, step("came"));
        s += "]}";
    }
    return s + util::fmt(",\"out\":%s}", biz::nightOut(0).empty() ? "false" : "true");
}
std::string lab(const std::string& sub, const std::string& arg) {  // feel [set N | did N | ask in|out | day N | present | forget | flip | press ACT ARG]
    load();
    if (sub == "set") g_ini.seti("now", atoi(arg.c_str()) * 10), save(), phone::touch();
    else if (sub == "did") did(Moment(std::clamp(atoi(arg.c_str()), 0, 10)));
    else if (sub == "ask") { Date d{"asked", arg == "out" ? "out" : "in", arg == "out" ? biz::nightOut(unsigned(g_rng())) : "", today()}; setDate(d); }
    else if (sub == "asknow") noDate(), g_ini.seti("ask_day", today()), save();
    else if (sub == "present") g_ini.seti("present_day", today()), save();
    else if (sub == "forget") { g_ini = util::Ini{}; save(), phone::touch(); }
    else if (sub == "press") { const size_t sp = arg.find(' '); return request(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    const Date d = date();
    return util::fmt("%s, %d (%s), evening '%s' %s day %d (today %d), near %.0f s, missing %.0f s; %s", on() ? "on" : "off", value(), kWord[levelOf(value())], d.state.c_str(), planText(d).c_str(), d.day, today(), g_near, g_missing,
                     g_ini.get("moments", "").c_str());
}
}  // namespace feelings
