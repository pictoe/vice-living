// Vice Living - a night at your place (v1.31): see night.h.
//
// One program a day, at one of your restaurants, bars or clubs, booked on the phone till 10 PM and on from 8 PM to 2 AM. You pay for it first. How full
// it gets hangs on the place's stars, how well the area likes you, the day of the week and your people, and on whether they've seen the same thing
// there the night before. A big program in a place nobody knows loses money; the same one at a place with a name is the best night of the week.
//
// Anything can be left to your people: then it's numbers, and now and then somebody spoils it. Be there, in a place with a room you can walk into, and the
// guests are really inside (six at most, made one after another where you came in, like friends at a party): a word with them (E) does the place's name
// good, and whoever had too many is yours to show the door. Nobody is made while you're outside, and everybody is gone when you leave.
//
// night.ini: on.* is tonight's: id, kind, day, full (percent), hour (the last one counted), lost (percent of the takings), host (hours you were there),
// out (shown the door), met (talked to), door (1: you stood at it, atdoor.cpp) and doorstars. weekly=<place>:<program>: the same every Friday and Saturday (booked at noon).
// last.<place>=<kind>:<day>:<full>:<what it made>. nights: how many there were.
#include "night.h"
#include "config.h"
#include "atdoor.h"
#include "engine.h"
#include "parts.h"
#include "staff.h"
#include "standing.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>

namespace economy { int chance(int n); int dateNumber(); int weekday(); int incomePercent(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace homes {
std::string moneyText(int64_t v);
std::string cantAfford(int64_t price);
bool payFor(int64_t price, std::string* how);
std::string payBack(int64_t amount);
bool groundHit(Vector3 a, Vector3 b, Vector3* at);
bool solidHit(Vector3 a, Vector3 b, Vector3* at);
bool ofYours(const Ped& p);
}
namespace biz {  // businesses.cpp
int indexOf(const std::string& id); int placeOfDoor(const Vector3& p);
std::string placeId(int i); std::string placeName(int i); std::string placeArea(int i); std::string placeKind(int i);
int64_t placeIncome(int i); bool placeCounts(int i); int placeShut(int i); int placeGuard(int i); int placeStars(int i); int placeBusy(int i, int weekday);
bool yourPlace(const std::string& id, Vector3* at, std::string* name); bool lockedByYou(int i);
std::vector<staff::Worker> crewOf(int i, bool* night);
void counterDone(int i, int64_t earned, int rating);
}
namespace counter { bool on(); }

namespace night {
namespace {
constexpr int kFrom = 20, kTill = 26, kBookTill = 22;   // 8 PM, 2 AM, the last booking at 10 PM
constexpr int kMost = 6;                                // of them really there: the game has room for so many people of scripts
constexpr double kWalk = 16, kOut = 14, kPatience = 55; // seconds: longest way in, longest way out, how long the others put up with somebody
struct Program { const char *id, *name; int cost, take, full, stars, spoilt; const char* doing[6]; };
// COST and TAKE: percent of the place's income of a day (TAKE: with a full house). FULL: how many come of themselves. SPOILT: percent, each hour, that somebody has had too many.
const Program kPrograms[] = {
    {"quiet", "A Quiet Evening", 30, 75, 52, 1, 3, {"stand_drink", "stand_drink_cellphone", "stand_drink", "stand_cheer_drink", "stand_drink_cellphone", "stand_drink"}},
    {"happy", "Happy Hour", 50, 92, 68, 0, 22, {"stand_drink", "stand_cheer_drink", "stand_dance_latin_drink_low", "stand_drink", "stand_cheer", "stand_drink_cellphone"}},
    {"dj", "DJ Night", 90, 190, 46, 1, 15, {"stand_dance_hiphop_low", "stand_dance_techno_med", "stand_dance_hiphop_med", "stand_drink", "stand_dance_techno_low", "stand_dance_latin_med"}},
    {"live", "Live Music", 140, 270, 40, 3, 8, {"stand_cheer", "stand_dance_rock_low", "stand_cheer_drink", "stand_dance_latin_low", "stand_drink", "stand_cheer"}},
};
constexpr int kKinds = int(std::size(kPrograms));
const char* const kLook[] = {"a_f_y_aa_nightlife_casual_mixed_mid_00", "a_m_y_aa_nightlife_casual_mixed_mid_00", "a_f_y_aa_localnightlife_casual_mixed_mid_00", "a_m_y_aa_localnightlife_casual_mixed_mid_00",
                             "a_f_y_kl_genpop_casual_mixed_mid_00", "a_m_y_aa_genpop_casual_mixed_mid_00", "a_f_y_aa_hiphop_casual_mixed_mid_00", "a_m_y_aa_hiphop_casual_mixed_mid_00"};
constexpr int kLooks = int(std::size(kLook));

util::Ini g_ini;
bool g_read = false, g_paying = false;
void load() { if (!g_read) g_read = true, g_ini.load(worlds::dir() + L"night.ini"); }
void save() { g_ini.save(worlds::dir() + L"night.ini", "Vice Living: tonight's program at one of your places, and how the last ones went"); }
int get(const char* k) { return g_ini.geti(std::string("on.") + k, 0); }
void set(const char* k, int v) { g_ini.seti(std::string("on.") + k, v); }

struct Tonight { int place = -1, kind = 0, day = 0, full = 0; };
Tonight tonight() {
    load();
    Tonight t;
    const std::string id = g_ini.get("on.id");
    if (id.empty()) return t;
    t.place = biz::indexOf(id), t.kind = std::clamp(get("kind"), 0, kKinds - 1), t.day = get("day"), t.full = get("full");
    return t;
}
void wipe() { for (const char* k : {"id", "kind", "day", "full", "hour", "lost", "host", "out", "met", "paid", "door", "doorstars"}) g_ini.set(std::string("on.") + k, ""); save(), phone::touch(); }
int hoursIn(const Tonight& t) { return (economy::dateNumber() - t.day) * 24 + CLOCK::GET_CLOCK_HOURS(); }  // since the midnight before it: 20 is when it begins
bool kind(int i) { const std::string k = biz::placeKind(i); return k == "Food & Drink" || k == "Entertainment & Leisure"; }
int64_t part(int i, int percent) { return std::max<int64_t>(50, biz::placeIncome(i) * economy::incomePercent() / 100 * percent / 100 / 10 * 10); }
struct Last { int kind = -1, day = -1000, full = 0; int64_t made = 0; };
Last lastAt(int i) {
    load();
    Last l;
    const auto p = util::split(g_ini.get("last." + biz::placeId(i)), ':');
    if (p.size() == 4) l.kind = atoi(p[0].c_str()), l.day = atoi(p[1].c_str()), l.full = atoi(p[2].c_str()), l.made = _atoi64(p[3].c_str());
    return l;
}
int expected(int i, int k) {  // percent of a full house
    const Last l = lastAt(i);
    const int ago = economy::dateNumber() - l.day;
    int best = 0;
    for (const staff::Worker& w : biz::crewOf(i, nullptr)) if (w.role != staff::Guard) best = std::max(best, w.skill);
    const std::string area = biz::placeArea(i);
    int v = kPrograms[k].full + (biz::placeStars(i) - 30) * 7 / 10 + standing::liked(area) / 4 - standing::feared(area) / 10 + (biz::placeBusy(i, economy::weekday()) - 100) / 2 + best * 2;
    if (ago >= 0 && ago <= 2) v -= (l.kind == k ? 20 : 0) + (ago <= 1 ? 12 : 0);  // not the same again, and not every night
    return std::clamp(v, 5, 100);
}

// ---- who's really there ----
enum Step { Walking, Clearing, Starting, Checking, Busy, Spoiling, Leaving };
struct Guest { Ped e{}; Entity prop{}; Vector3 at{}; float heading = 0; Step step = Walking; double since = 0, until = 0; int doing = 0, refused = 0; bool met = false; };
std::vector<Guest> g_guests;
std::vector<Vector3> g_spots;
Vector3 g_in{};
Vector3 g_from{}, g_lookedFrom{};  // where guests start from (the door, or a place further in), and where you stood when their places were looked for                 // where you came in: so do they
int g_come = 0, g_failed = 0, g_visit = 0, g_bad = -1;   // g_bad: who has had too many
bool g_inside = false, g_making = false, g_searched = false, g_ending = false;
double g_tick = 0, g_since = 0, g_next = 0, g_wanted = 0;

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool busy(const Ped& e) { return TASK::PED_HAS_USE_SCENARIO_TASK(e) != FALSE; }
bool ok(const Ped& e) { return game::exists(e) && !ENTITY::IS_ENTITY_DEAD(e) && !engine::ped::isDown(H(e)); }
void intoYourRoom(const Ped& e) {  // (people made indoors are only drawn once they're in the room's list)
    const Ped me = game::me();
    if (const int in = INTERIOR::GET_INTERIOR_FROM_ENTITY(me)) INTERIOR::FORCE_ROOM_FOR_ENTITY(e, in, INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me));
    ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
}
void letGo(Guest& g) {
    if (game::exists(g.prop)) game::deleteEntity(g.prop);
    g.prop = PED::_GET_FIRST_ENTITY_PED_IS_CARRYING(g.e);
    if (game::exists(g.prop)) PED::DETACH_CARRIABLE_ENTITY(g.prop, FALSE, FALSE);
}
void remove(Guest& g) {
    if (game::exists(g.e)) letGo(g);
    if (game::exists(g.prop)) game::deleteEntity(g.prop);
    if (game::exists(g.e)) game::deleteEntity(g.e);
    g.e = Ped{}, g.prop = Entity{};
}
void nobody(const char* why) {  // all of them gone, at once
    if (!g_guests.empty()) util::log("night: %zu guests gone (%s)", g_guests.size(), why);
    for (Guest& g : g_guests) remove(g);
    g_guests.clear(), g_spots.clear(), g_inside = g_searched = g_ending = false, g_come = g_failed = 0, g_bad = -1, ++g_visit;
}
void to(Guest& g, Step s, double now) { g.step = s, g.since = now; }
void sendOut(Guest& g, double now) { TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE), to(g, Leaving, now), g.until = 0; }
void everybodyOut(double now, const char* why) {
    if ((!g_inside && g_guests.empty()) || std::exchange(g_ending, true)) return;  // (nobody here to send home: the next night starts afresh)
    util::log("night: everybody goes home (%s)", why);
    g_bad = -1;
    for (Guest& g : g_guests) if (game::exists(g.e) && g.step != Leaving) sendOut(g, now);
}
// Places on the floor round where you stand: level with it, nothing within arm's reach, a clear line from you, room between them and off the way in.
// Looked for around you, up to 8 m and in sight. A hall or a flight of stairs has room for one or two: further in it's looked for again, and
// whoever comes then starts from where you stood the last time, when the door is far off by now.
void findSpots(int visit) {
    const Vector3 me = game::coords(game::me());
    const float floor = me.z - 1.f;
    std::vector<Vector3> v = g_spots;
    const size_t had = v.size();
    std::vector<Ped> others;
    for (const Ped& p : game::nearbyPeds(12.f, 30)) if (game::exists(p) && !(p == game::me())) others.push_back(p);
    for (float r = 1.7f; r < 8.1f && v.size() < size_t(kMost); r += 0.7f) {
        for (int k = 0; k < 14 && v.size() < size_t(kMost); ++k) {
            const float a = float(k * 5 % 14) * 0.4488f + r, x = me.x + std::cos(a) * r, y = me.y + std::sin(a) * r;
            Vector3 g;
            if (!homes::groundHit(game::vec(x, y, floor + 1.4f), game::vec(x, y, floor - 0.5f), &g) || std::fabs(g.z - floor) > 0.3f) continue;
            bool free = flat(g, g_from) > 1.5f;
            for (const Vector3& o : v) free = free && flat(o, g) > 1.35f;
            for (const Ped& p : others) free = free && flat(game::coords(p), g) > 0.9f;
            for (const float up : {0.4f, 1.0f, 1.6f}) {
                const Vector3 c = game::vec(x, y, g.z + up);
                if (up == 1.0f) free = free && !homes::solidHit(game::vec(me.x, me.y, floor + up), c, nullptr);
                for (int d = 0; free && d < 8; ++d) free = !homes::solidHit(c, game::vec(x + std::cos(d * 0.7854f) * 0.5f, y + std::sin(d * 0.7854f) * 0.5f, c.z), nullptr);
            }
            if (free) v.push_back(g);
        }
        WAIT(0);
    }
    if (visit != g_visit) return;
    if (flat(g_from, me) > 12.f || std::fabs(g_from.z + 1.f - me.z) > 1.5f) g_from = game::vec(g_lookedFrom.x, g_lookedFrom.y, g_lookedFrom.z - 1.f);
    g_spots = v, g_searched = true, g_lookedFrom = me;
    util::log("night: %zu places on the floor here, %zu of them new", v.size(), v.size() - had);
}
void bring(double now) {
    Vector3 from = g_from;
    const Vector3 at = g_spots[size_t(g_come)];
    if (flat(from, game::coords(game::me())) < 1.4f) {  // you stand in the way: a moment later, or right at their place
        if (now - g_since < 14) { g_next = now + 1; return; }
        from = at;
    }
    const char* look = kLook[(g_visit * 3 + g_come) % kLooks];
    const float face = std::atan2(-(at.x - from.x), at.y - from.y);
    g_making = true;
    const std::shared_ptr<bool> mark(new bool(true), [](bool* m) { if (*m) g_making = false; delete m; });
    if (!jobs::post("a guest of the night", [=, visit = g_visit, nth = g_come] {
            Ped e{};
            std::string why = "their model didn't load";
            const uint64_t key = util::modelKey(look);
            const bool made = game::loadModel(key, 6000) && config::person(key, game::vec(from.x, from.y, from.z + 0.05f), face, &e, &why);
            *mark = g_making = false;
            if (visit != g_visit || g_ending) { if (made) game::deleteEntity(e); return; }
            if (!made) { ++g_failed; return util::log("night: nobody came: %s", why.c_str()); }
            parts::made(e.a, e.b, key);
            engine::entity::keep(H(e)), engine::ped::ignoreEvents(H(e));
            intoYourRoom(e);
            Guest g;
            g.e = e, g.at = at, g.doing = nth, g.since = util::now();
            g.heading = std::atan2(-(g_in.x - at.x), g_in.y - at.y) + 0.5f * float(nth % 3 - 1);
            TASK::TASK_GO_TO_COORD_ANY_MEANS(e, at, 1.0f, Entity{}, FALSE, 0, -1.f);
            g_guests.push_back(g);
            util::log("night: guest %zu is here", g_guests.size());
        })) { g_next = now + 1; return; }
    ++g_come, g_next = now + 3.5;
}
bool tend(Guest& g, int k, double now) {  // false: gone
    if (!game::exists(g.e)) return false;
    const double in = now - g.since;
    switch (g.step) {
    case Walking: {
        const Vector3 p = game::coords(g.e);
        const bool there = flat(p, g.at) < 0.5f && std::fabs(p.z - g.at.z) < 1.8f;
        if (!there && in < kWalk) return true;
        if (!there) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.e, game::vec(g.at.x, g.at.y, g.at.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
        util::log("night: a guest %s", there ? "walked to their place" : "was put in their place");
        TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE), intoYourRoom(g.e), to(g, Clearing, now);
        return true;
    }
    case Clearing:
        if (busy(g.e) && in < 5) return true;
        if (busy(g.e)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.e, FALSE, TRUE);
        letGo(g), ENTITY::SET_ENTITY_HEADING(g.e, g.heading), to(g, Starting, now);
        return true;
    case Starting:
        if (in < 0.4) return true;
        if (game::exists(g.prop)) game::deleteEntity(g.prop);
        g.prop = Entity{};
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g.e, util::joaat(kPrograms[k].doing[g.doing % 6]), -1, TRUE, 0, -1.0f, FALSE);
        to(g, Checking, now);
        return true;
    case Checking:
        if (in < 1.6) return true;
        if (!busy(g.e) && ++g.refused < 4) { ++g.doing, to(g, Starting, now); return true; }
        if (busy(g.e)) util::log("night: a guest does %s", kPrograms[k].doing[g.doing % 6]);
        g.refused = 0, g.until = now + 45 + g.doing * 7 % 25, to(g, Busy, now);
        return true;
    case Busy:
        if (now < g.until) return true;
        ++g.doing, TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE), to(g, Clearing, now);
        return true;
    case Spoiling: return true;
    case Leaving:
        if (g.until == 0) {
            if (busy(g.e) && in < 4) return true;
            letGo(g), TASK::TASK_GO_TO_COORD_ANY_MEANS(g.e, g_in, 1.2f, Entity{}, FALSE, 0, -1.f), g.until = now + kOut;
            return true;
        }
        if (game::exists(g.prop)) game::deleteEntity(g.prop), g.prop = Entity{};
        if (now < g.until && flat(game::coords(g.e), g_in) > 0.9f) return true;
        remove(g);
        return false;
    }
    return true;
}
void spoils(int place, double now) {  // somebody has had too many: there's a guest for it
    std::vector<int> can;
    for (size_t i = 0; i < g_guests.size(); ++i) if (g_guests[i].step == Busy && ok(g_guests[i].e)) can.push_back(int(i));
    if (can.empty() || g_bad >= 0) return;
    g_bad = can[size_t(economy::chance(int(can.size())))];
    Guest& g = g_guests[size_t(g_bad)];
    TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE), letGo(g), to(g, Spoiling, now);
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(g.e, game::me(), -1, 0.f, 0.f, 0.f);
    util::notify("Somebody at %s has had too many and gets on everybody's nerves. Show them the door.", biz::placeName(place).c_str());
    util::log("night: guest %d has had too many", g_bad);
}

// ---- the evening ----
void spoilt(const Tonight& t, const char* why) {
    set("lost", std::min(60, get("lost") + 12)), save(), phone::touch();
    util::log("night: spoilt at %s (%s), %d%% lost", biz::placeId(t.place).c_str(), why, get("lost"));
}
void hour(const Tonight& t, bool there) {  // another one has gone by
    const Program& p = kPrograms[t.kind];
    if (there) set("host", get("host") + 1);
    const std::string area = biz::placeArea(t.place);
    if (economy::chance(100) >= p.spoilt * (100 - standing::quieter(area)) / 100) return;
    if (there && g_guests.size() > 2) return spoils(t.place, util::now());
    if (economy::chance(100) < biz::placeGuard(t.place)) { set("out", get("out") + 1); return util::log("night: security showed somebody the door"); }
    spoilt(t, "nobody did anything about it");
}
void finish(const Tonight& t, bool early) {
    const Program& p = kPrograms[t.kind];
    const int hours = std::clamp(hoursIn(t) - kFrom, 0, kTill - kFrom), host = std::min(get("host"), hours), lost = get("lost");
    int64_t made = part(t.place, p.take) * t.full / 100 * (100 - lost) / 100 * (100 + 4 * host) / 100;
    if (early) made = made * hours / (kTill - kFrom);
    made = made / 10 * 10;
    const int64_t paid = _atoi64(g_ini.get("on.paid", "0").c_str());
    int stars = t.full >= 70 ? p.stars + 1 : t.full >= 45 ? p.stars : t.full < 25 ? -1 : 0;
    if (lost >= 24) stars -= 2; else if (lost) stars -= 1;
    if (get("met") >= 4) ++stars;
    stars += get("doorstars");
    if (early) stars = std::min(stars, 0);
    const std::string id = biz::placeId(t.place), name = biz::placeName(t.place);
    util::log("night: over at %s: %s, %d%% full, %d%% lost, %d h with you, %d met, %d shown out: made %lld for %lld, stars %+d%s", id.c_str(), p.id, t.full, lost, host, get("met"), get("out"), (long long)made, (long long)paid, stars, early ? ", early" : "");
    g_ini.set("last." + id, util::fmt("%d:%d:%d:%lld", t.kind, t.day, t.full, (long long)(made - paid))), g_ini.seti("nights", g_ini.geti("nights", 0) + 1);
    biz::counterDone(t.place, made, stars);
    if (!early && (stars > 0 || stars < 0)) standing::did(biz::placeArea(t.place), stars > 0 ? "night" : "badnight");
    wipe();
    const std::string left = made >= paid ? homes::moneyText(made - paid) + " more than it cost" : homes::moneyText(paid - made) + " less than it cost";
    const std::string how = t.full >= 85 ? "People stood in line outside" : t.full >= 60 ? "It was a full house" : t.full >= 35 ? "It was half full" : "Hardly anybody came";
    bank::tell("Vice Living", util::fmt("%s at %s is over. %s: it made %s, %s", p.name, name.c_str(), how.c_str(), homes::moneyText(made).c_str(), left.c_str()), "");
}
std::string book(int i, int k) {
    if (i < 0 || !biz::placeCounts(i) || !kind(i)) return "Only at a restaurant, a bar or a club of yours";
    const Tonight t = tonight();
    if (t.place >= 0) return t.place == i ? "There's a program for tonight already" : "You have a program tonight at " + biz::placeName(t.place);
    if (biz::placeShut(i)) return "The police closed it: nothing tonight";
    if (biz::lockedByYou(i)) return "It's locked: open its doors first";
    const int h = CLOCK::GET_CLOCK_HOURS(), day = economy::dateNumber();
    if (day < 0) return "Try again in a moment";
    if (h < 6) return "Too late for tonight. Plan the next one from 6 AM on";
    if (h >= kBookTill) return "Too late for tonight: book it before 10 PM";
    if (lastAt(i).day == day) return "They've had their night already. Tomorrow again";
    const int64_t cost = part(i, kPrograms[k].cost);
    if (const std::string no = homes::cantAfford(cost); !no.empty()) return no;
    if (g_paying) return "One moment";
    const std::string id = biz::placeId(i);
    if (!jobs::post("a night out", [=, mark = parts::held(g_paying)] {
            Vector3 at; std::string name, how;
            if (!biz::yourPlace(id, &at, &name) || tonight().place >= 0) return;  // (sold, or booked elsewhere, while this waited)
            if (!homes::payFor(cost, &how)) return util::notify("%s", how.c_str());
            g_ini.set("on.id", id), set("kind", k), set("day", day), set("full", std::clamp(expected(i, k) - 8 + economy::chance(17), 5, 100)), set("hour", std::max(kFrom, h) - 1), g_ini.set("on.paid", std::to_string(cost)), save();
            phone::touch();
            util::log("night: %s booked at %s for %lld (%s), %d%% will come", kPrograms[k].id, id.c_str(), (long long)cost, how.c_str(), get("full"));
            util::notify(h >= kFrom ? "%s at %s: the first ones are coming in" : "%s at %s, tonight from 8 PM to 2 AM", kPrograms[k].name, name.c_str());
        })) return "Too much is going on: try again in a moment";
    return "Booking it";
}
// Every Friday and Saturday (v1.31): booked at noon, when it can be. What's in the way is said once.
std::string weeklyAt(int* i) {
    load();
    const std::string w = g_ini.get("weekly");
    const size_t q = w.rfind(':');
    *i = q == std::string::npos ? -1 : biz::indexOf(w.substr(0, q));
    return q == std::string::npos ? std::string() : w.substr(q + 1);
}
void weekly() {
    static int s_hour = -1;
    const int h = CLOCK::GET_CLOCK_HOURS(), day = economy::dateNumber(), week = economy::weekday();
    if (h == s_hour || day < 0) return;
    s_hour = h;
    int i;
    const std::string id = weeklyAt(&i);
    if (id.empty() || h < 12 || h >= kBookTill || (week != 5 && week != 6) || g_ini.geti("weeklyday", -1) == day || story::on()) return;
    g_ini.seti("weeklyday", day), save();
    if (i < 0 || !biz::placeCounts(i)) return;
    for (int k = 0; k < kKinds; ++k)
        if (id == kPrograms[k].id)
            if (const std::string said = book(i, k); said != "Booking it" && tonight().place != i) bank::tell("Vice Living", util::fmt("No %s at %s tonight: %s", kPrograms[k].name, biz::placeName(i).c_str(), said.c_str()), "");
}
}  // namespace

int doorOpen() {
    const Tonight t = tonight();
    const int h = t.place >= 0 ? hoursIn(t) : 0;
    return t.place >= 0 && h >= kFrom && h < kTill && (!get("door") || atdoor::on()) ? t.place : -1;
}
int fullNow() { const Tonight t = tonight(); return t.place >= 0 ? t.full : 0; }
void fromDoor(int place, int more, int lost) {
    if (const Tonight t = tonight(); t.place < 0 || t.place != place) return;
    set("door", 1), set("full", std::clamp(get("full") + more, 5, 100)), set("lost", std::min(60, get("lost") + lost)), save(), phone::touch();
}
void doorDone(int place, int stars) {
    if (const Tonight t = tonight(); t.place < 0 || t.place != place) return;
    set("door", 1), set("doorstars", stars), save(), phone::touch();
}
std::string json(int i) {  // "eve":{"list":[[id,name,cost,expected full,with that it makes],..]} or "eve":{"on":1|2,"name":..,"full":..,"lost":..,"out":..,"paid":..}; "last":[name,full,made]
    if (!kind(i) || !biz::placeCounts(i)) return "";
    const Tonight t = tonight();
    std::string s = ",\"eve\":{";
    if (t.place == i) {
        const int h = hoursIn(t);
        s += util::fmt("\"on\":%d,\"name\":%s,\"full\":%d,\"lost\":%d,\"out\":%d", h < kFrom ? 1 : 2, phone::js(kPrograms[t.kind].name).c_str(), t.full, get("lost"), get("out"));
    } else {
        s += t.place >= 0 ? "\"other\":" + phone::js(biz::placeName(t.place)) + "," : std::string();
        s += "\"list\":[";
        for (int k = 0; k < kKinds; ++k) {
            const int full = expected(i, k);
            s += util::fmt("%s[\"%s\",%s,%lld,%d,%lld]", k ? "," : "", kPrograms[k].id, phone::js(kPrograms[k].name).c_str(), (long long)part(i, kPrograms[k].cost), full, (long long)(part(i, kPrograms[k].take) * full / 100 / 10 * 10));
        }
        s += "]";
    }
    if (const Last l = lastAt(i); l.kind >= 0 && l.kind < kKinds) s += util::fmt(",\"last\":[%s,%d,%lld]", phone::js(kPrograms[l.kind].name).c_str(), l.full, (long long)l.made);
    int wi;
    if (const std::string w = weeklyAt(&wi); wi == i && !w.empty()) s += ",\"weekly\":\"" + w + "\"";
    if (t.place == i && hoursIn(t) >= kFrom && !get("door")) s += ",\"door\":true";
    return s + "}";
}
std::string phoneAct(const std::string& act, const std::string& arg) {
    const size_t q = arg.rfind(':');
    const int i = biz::indexOf(act == "book" || act == "weekly" ? arg.substr(0, q) : arg);
    if (act == "weekly") {  // PLACE:PROGRAM, and the same once more: not any longer
        if (i < 0 || q == std::string::npos || !biz::placeCounts(i) || !kind(i)) return "Only at a restaurant, a bar or a club of yours";
        load();
        for (const Program& p : kPrograms)
            if (arg.substr(q + 1) == p.id) {
                const bool off = g_ini.get("weekly") == arg;
                g_ini.set("weekly", off ? "" : arg), g_ini.set("weeklyday", ""), save(), phone::touch();
                util::log("night: every Friday and Saturday: %s", off ? "nothing" : arg.c_str());
                return off ? "Nothing planned for the weekends" : std::string(p.name) + ", every Friday and Saturday";
            }
        return "Unknown request";
    }
    if (act == "book") {
        if (q != std::string::npos) for (int k = 0; k < kKinds; ++k) if (arg.substr(q + 1) == kPrograms[k].id) return book(i, k);
        return "Unknown request";
    }
    if (act != "end") return "Unknown request";
    const Tonight t = tonight();
    if (i < 0 || t.place != i) return "There's nothing on tonight";
    if (hoursIn(t) < kFrom) {  // called off in time: half of it comes back
        const int64_t back = _atoi64(g_ini.get("on.paid", "0").c_str()) / 2;
        wipe();
        util::log("night: called off at %s", biz::placeId(i).c_str());
        if (back > 0) jobs::post("called off", [back] { homes::payBack(back); });
        return "Called off: half the money comes back";
    }
    everybodyOut(util::now(), "you ended it"), finish(t, true);
    return "Last orders: everybody goes home";
}
void sold(const std::string& id) {
    load();
    if (g_ini.get("on.id") == id) nobody("sold"), wipe();
    if (const std::string w = g_ini.get("weekly"); w.rfind(id + ":", 0) == 0) g_ini.set("weekly", "");
    g_ini.set("last." + id, ""), save();
}
bool isThem(const Entity& e) {
    for (const Guest& g : g_guests) if (g.e.a == e.a && g.e.b == e.b) return true;
    return false;
}
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, int* who) {
    if (g_guests.empty() || g_ending) return false;
    int best = -1;
    float reach = 2.0f;
    for (size_t i = 0; i < g_guests.size(); ++i) {
        const Guest& g = g_guests[i];
        if (!ok(g.e) || (int(i) != g_bad && (g.met || g.step != Busy))) continue;
        const float d = game::dist(game::coords(g.e), me) - (int(i) == g_bad ? 0.8f : 0.f);
        if (d < reach) reach = d, best = int(i);
    }
    if (best < 0) return false;
    *who = best, *at = game::coords(g_guests[size_t(best)].e);
    *label = best == g_bad ? "Somebody who has had too many" : "One of your guests", *tap = best == g_bad ? "Show them the door" : "Say hello";
    return true;
}
void use(int who) {
    if (who < 0 || who >= int(g_guests.size()) || !ok(g_guests[size_t(who)].e)) return;
    Guest& g = g_guests[size_t(who)];
    const Tonight t = tonight();
    if (t.place < 0 || g.step == Leaving) return;
    if (who == g_bad) {
        static int asked = 0;
        int skill = 0;
        for (const staff::Worker& w : biz::crewOf(t.place, nullptr)) if (w.role == staff::Guard) skill = std::max(skill, w.skill);
        if (++asked < 3 && economy::chance(100) >= 55 + 8 * skill) return util::notify("\"One more! Just one more, and then I'm gone!\"");
        asked = 0, g_bad = -1;
        set("out", get("out") + 1), save(), phone::touch();
        sendOut(g, util::now());
        util::notify("\"All right, all right. I know where the door is.\" The others raise their glasses to you.");
        return util::log("night: you showed one the door");
    }
    if (g.met) return;
    g.met = true, set("met", get("met") + 1), save();
    static const char* const kHello[] = {"\"So this is your place? I love it here!\"", "\"Best night in weeks. Thank you!\"", "\"My friends are on their way. Is there still room?\"",
                                         "\"You should do this every week!\"", "\"Who picked the music? They're good!\"", "\"We came all the way across town for this.\""};
    util::notify("%s", kHello[(who + g_visit) % int(std::size(kHello))]);
    util::log("night: a word with guest %d, %d tonight", who, get("met"));
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    const Ped me = game::me();
    if (!config::part(config::Businesses) || !game::exists(me) || !parts::settled() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const Tonight t = tonight();
    weekly();
    if (t.place < 0) {
        if (!g_ini.get("on.id").empty()) wipe();  // (a place out of an add-on that isn't there any more)
    } else if (const int h = hoursIn(t); economy::dateNumber() >= 0) {
        if (h < 0 || !biz::placeCounts(t.place)) { util::log("night: dropped (%d h)", h), nobody("dropped"), wipe(); return; }  // an older game was loaded, or the place rests
        for (int k = get("hour") + 1; k < std::min(h, kTill); ++k) {  // every hour that's over
            set("hour", k), save();
            hour(t, (g_inside || atdoor::on()) && k == h - 1);
        }
        if (h >= kTill) { atdoor::close(), everybodyOut(now, "2 AM"), finish(t, false); return; }
    }
    // the room
    const Vector3 at = game::coords(me);
    const bool on = t.place >= 0 && hoursIn(t) >= kFrom && !story::on();
    const bool here = INTERIOR::GET_INTERIOR_FROM_ENTITY(me) != 0 && (t.place >= 0 ? biz::placeOfDoor(at) == t.place : flat(at, g_in) < 25.f);
    if (!here) {
        if (g_inside && flat(at, g_in) > 12.f) nobody("you left");
        else if (!g_inside && !g_guests.empty() && flat(at, g_in) > 20.f) nobody("you left");
        if (!g_inside) return;
    } else if (on && !g_inside && !g_ending) g_inside = true, g_searched = false, g_in = g_from = game::vec(at.x, at.y, at.z - 1.f), g_lookedFrom = at, g_since = now, g_next = now + 4, util::log("night: you're in at %s", biz::placeName(t.place).c_str());
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) == 0) g_wanted = 0;
    else if (!g_wanted) g_wanted = now;
    else if (now - g_wanted > 3 && !g_guests.empty()) everybodyOut(now, "the police");
    for (const Guest& g : g_guests)
        if (!g_ending && game::exists(g.e) && (engine::ped::isDown(H(g.e)) || engine::entity::damagedBy(H(g.e), H(me)))) {
            if (t.place >= 0) spoilt(t, "a guest was hurt"), spoilt(t, "a guest was hurt");
            util::notify("Nobody stays for a fight: your guests are leaving"), everybodyOut(now, "a guest was hurt");
            break;
        }
    if (on && here && g_inside && !g_ending && !g_making && !counter::on()) {
        // the places are looked for once you've come in a bit, so that the door stays free
        const int all = std::min(kMost, 2 + t.full * 5 / 100);
        const bool further = g_searched && g_come >= int(g_spots.size()) && int(g_spots.size()) < all && (flat(at, g_lookedFrom) > 4.f || std::fabs(at.z - g_lookedFrom.z) > 1.5f);
        if ((further || (!g_searched && (flat(at, g_in) > 2.5f || now - g_since > 12))) && now >= g_next) {
            g_next = now + 2;
            jobs::post("room for guests", [visit = g_visit, mark = parts::held(g_making)] { if (visit == g_visit) findSpots(visit); });
        } else if (g_searched && now >= g_next) {
            const int want = std::min(int(g_spots.size()), all);
            if (g_come < want && g_failed < 3) bring(now);
        }
    }
    if (g_bad >= 0 && g_bad < int(g_guests.size()) && now - g_guests[size_t(g_bad)].since > kPatience) {
        Guest& g = g_guests[size_t(g_bad)];
        g_bad = -1;
        if (economy::chance(100) < biz::placeGuard(t.place)) set("out", get("out") + 1), save(), sendOut(g, now), util::notify("Your security has shown somebody the door");
        else spoilt(t, "you did nothing about it"), sendOut(g, now), util::notify("Some of your guests have had enough and left");
    }
    for (size_t i = 0; i < g_guests.size();) {
        if (tend(g_guests[i], t.place >= 0 ? t.kind : 0, now)) { ++i; continue; }
        g_guests.erase(g_guests.begin() + long(i));
        if (g_bad == int(i)) g_bad = -1; else if (g_bad > int(i)) --g_bad;
    }
    if (g_ending && g_guests.empty() && !g_making && (!here || t.place < 0)) nobody("over");
}
std::string lab(const std::string& sub, const std::string& arg) {  // eve book ID:KIND | eve end ID | eve bad | eve hour | eve over | eve
    if (sub == "book" || sub == "end") return phoneAct(sub, arg);
    if (sub == "again") { load(); for (auto& [k, v] : g_ini.kv) if (k.rfind("last.", 0) == 0) v.clear(); save(); return "every place may have another night today"; }
    if (sub == "weekly") return phoneAct(sub, arg);
    const Tonight t = tonight();
    if (t.place < 0) return "nothing on tonight, " + std::to_string(g_ini.geti("nights", 0)) + " so far";
    if (sub == "bad") spoils(t.place, util::now());
    else if (sub == "hour") hour(t, g_inside);
    else if (sub == "full") set("full", std::clamp(atoi(arg.c_str()), 5, 100)), save();
    else if (sub == "over") everybodyOut(util::now(), "lab"), finish(t, false);
    else if (sub == "use") use(atoi(arg.c_str()));
    int doing = 0;
    for (const Guest& g : g_guests) doing += game::exists(g.e) && busy(g.e);
    const Vector3 at = game::coords(game::me());
    util::log("night: you at (%.1f, %.1f, %.1f), room %d by you, %d by the spot, place of the door %d of %d, story %d, settled %d, ending %d", at.x, at.y, at.z, INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()),
              INTERIOR::GET_INTERIOR_AT_COORDS(at), biz::placeOfDoor(at), t.place, story::on(), parts::settled(), g_ending);
    return util::fmt("%s at %s: hour %d, %d%% full, %d%% lost, %d out, %d met, %d h hosted; %s, %zu places, %zu guests, %d busy, bad %d", kPrograms[t.kind].id, biz::placeId(t.place).c_str(), hoursIn(t), t.full, get("lost"), get("out"), get("met"), get("host"),
                     g_inside ? "you're in" : "you're out", g_spots.size(), g_guests.size(), doing, g_bad);
}
}  // namespace night
