// Vice Living - your staff in person (v1.23): the people you hired stand by the door of your business when you come by. Whoever
// guards the place is there day and night, the others while it's open. E beside one of them: a word about how it's going.
//
// They're made while you're still a way off, one at a time, with their back to the wall next to a door of the place, and taken away
// again when you've gone. Nobody is put anywhere the probes don't find room for them: then the place just has no one outside.
#include "kerosene.h"
#include "config.h"
#include "engine.h"
#include "parts.h"
#include "story.h"
#include "doors.h"
#include "staff.h"

#include <algorithm>
#include <cmath>

namespace homes {
bool groundHit(Vector3 a, Vector3 b, Vector3* at);  // the building or the ground between a and b, and no water over it
bool solidHit(Vector3 a, Vector3 b, Vector3* at);   // objects too
}
namespace biz {  // businesses.cpp
int placeOfDoor(const Vector3& p);
std::string placeName(int i);
std::vector<staff::Worker> crewOf(int i, bool* night);   // who works there; night: it's one of the places that open in the evening
std::string crewLine(int i, const staff::Worker& w);     // what they tell you
void crewTalked(int i, const std::string& name);         // a word with you does them good (v1.30)
bool anyCrewNear(const Vector3& at, float r);            // a place of yours with people within r m
}

namespace crew {
namespace {
constexpr float kCome = 45.f, kGone = 75.f;  // made when you're this near a door of the place, taken away when you're this far
constexpr int kMost = 3;
struct Look { const char* model; bool woman; };
const Look kLooks[] = {  // people of the city, the ones the house parties use
    {"a_f_y_aa_genpop_casual_mixed_mid_00", true}, {"a_m_y_aa_genpop_casual_mixed_mid_00", false}, {"a_f_y_kl_genpop_casual_mixed_mid_00", true},
    {"a_m_y_aa_hiphop_casual_mixed_mid_00", false}, {"a_f_y_aa_hiphop_casual_mixed_mid_00", true}};
struct One {
    Ped e{};
    staff::Worker w;
    Vector3 at{};
    float heading = 0;
    int doing = 0;       // which of their poses, 0 to 2
    double next = 0;     // when to look at them again
    bool posed = false;
};
std::vector<One> g_here;
int g_place = -1;             // the place they stand at
Vector3 g_door{};
bool g_making = false;
double g_tick = 0, g_later = 0;
int g_asked = 0, g_number = 0;   // people of this place seen to so far; which visit this is
int g_looks = 0;                 // searches for a place to stand that found none, this visit
double g_lookAt = 0;             // when the next one is due
std::vector<Vector3> g_spots;
std::vector<float> g_ways;
std::vector<std::string> g_hurt; // names of who got hurt, till the day after
int g_hurtDay = -1;
std::vector<Ped> g_down;         // they lie there till you've gone

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool open(bool night) { const int h = CLOCK::GET_CLOCK_HOURS(); return night ? h >= 16 || h < 5 : h >= 7 && h < 22; }
const Look& lookOf(const staff::Worker& w) {
    const uint32_t h = util::joaat(w.name.c_str());
    std::vector<const Look*> v;
    for (const Look& l : kLooks) if (l.woman == staff::woman(w.name)) v.push_back(&l);
    return *v[h % v.size()];
}
uint32_t poseOf(const One& o) {  // the game's own: Guard Unarmed is made for men only
    static const uint32_t stock[] = {0x34609DACu, 0x27800188u, 0x34609DACu}, counter[] = {0x27800188u, 0x03F4C5C7u, 0xC6315488u}, guard[] = {0xAD5C9085u, 0x240964F6u, 0xD80F2705u};
    const uint32_t* v = o.w.role == staff::Stock ? stock : o.w.role == staff::Guard ? guard : counter;
    const uint32_t s = v[(o.doing + int(util::joaat(o.w.name.c_str()) % 3)) % 3];
    return s == 0xAD5C9085u && staff::woman(o.w.name) ? 0x240964F6u : s;
}
void takeAway(const char* why) {
    if (!g_here.empty()) util::log("crew: %zu at %s sent home (%s)", g_here.size(), biz::placeName(g_place).c_str(), why);
    for (One& o : g_here) if (game::exists(o.e)) game::deleteEntity(o.e);
    for (Ped& e : g_down) if (game::exists(e)) game::deleteEntity(e);
    g_down.clear(), g_here.clear(), g_spots.clear(), g_ways.clear();
    g_place = -1, g_asked = 0, g_looks = 0, ++g_number;
}
// Where someone can stand by the door: on the ground you're coming over, 1.4 to 3.4 m from it, a wall close behind them and nothing in front.
void findSpots(const Vector3& door, const Vector3& from) {
    g_spots.clear(), g_ways.clear();
    struct Can { Vector3 at; float way, score; };
    std::vector<Can> can;
    for (float r : {1.5f, 2.0f, 2.6f, 3.3f}) {
        for (int k = 0; k < 20; ++k) {
            const float a = float(k) * 0.314159f, x = door.x + std::sin(a) * r, y = door.y + std::cos(a) * r;
            Vector3 g;
            if (!homes::groundHit(game::vec(x, y, door.z + 1.6f), game::vec(x, y, door.z - 2.6f), &g) || g.z > door.z + 0.7f) continue;
            const Vector3 chest = game::vec(x, y, g.z + 1.15f);
            if (homes::solidHit(chest, game::vec(from.x, from.y, from.z + 0.6f), nullptr)) continue;  // round a corner, or inside
            float wall = 9.f, way = 0;
            for (int d = 0; d < 12; ++d) {
                const float b = float(d) * 0.523599f;
                Vector3 h;
                if (!homes::solidHit(chest, game::vec(x + std::sin(b) * 1.2f, y + std::cos(b) * 1.2f, chest.z), &h)) continue;
                const float w = flat(h, chest);
                if (w < wall) wall = w, way = b;
            }
            if (wall < 0.32f || wall > 1.1f) continue;  // in the wall, or out in the open
            const float fx = -std::sin(way), fy = -std::cos(way);
            if (homes::solidHit(chest, game::vec(x + fx * 2.2f, y + fy * 2.2f, chest.z), nullptr)) continue;
            can.push_back({game::vec(x, y, g.z), std::atan2(-fx, fy), r + std::fabs(wall - 0.5f) * 2.f});
        }
        WAIT(0);
    }
    std::sort(can.begin(), can.end(), [](const Can& a, const Can& b) { return a.score < b.score; });
    for (const Can& c : can) {
        if (g_spots.size() >= size_t(kMost)) break;
        if (std::any_of(g_spots.begin(), g_spots.end(), [&](const Vector3& s) { return flat(s, c.at) < 1.3f; })) continue;
        g_spots.push_back(c.at), g_ways.push_back(c.way);
    }
    util::log("crew: %zu places to stand by the door of %s (%zu looked good)", g_spots.size(), biz::placeName(g_place).c_str(), can.size());
}
// Who is outside now: guards first, then the best at their job, nobody who got hurt today.
std::vector<staff::Worker> onDuty(int place) {
    bool night = false;
    std::vector<staff::Worker> v = biz::crewOf(place, &night), out;
    std::stable_sort(v.begin(), v.end(), [](const staff::Worker& a, const staff::Worker& b) { return (a.role == staff::Guard ? 10 : 0) + a.skill > (b.role == staff::Guard ? 10 : 0) + b.skill; });
    for (const staff::Worker& w : v)
        if ((w.role == staff::Guard || open(night)) && !std::count(g_hurt.begin(), g_hurt.end(), w.name) && out.size() < size_t(kMost)) out.push_back(w);
    return out;
}
void bring(const staff::Worker w, size_t spot) {
    jobs::post("crew", [w, spot, number = g_number, mark = parts::held(g_making)] {
        if (number != g_number || spot >= g_spots.size()) return;
        const Vector3 at = g_spots[spot];
        const float way = g_ways[spot];
        const Look& look = lookOf(w);
        const uint64_t key = util::modelKey(look.model);
        Ped e{};
        std::string why = "their model didn't load";
        const bool ok = game::loadModel(key, 6000) && config::person(key, game::vec(at.x, at.y, at.z + 0.05f), way, &e, &why);
        if (!ok) { util::log("crew: %s isn't there: %s", w.name.c_str(), why.c_str()); return; }
        if (number != g_number) { game::deleteEntity(e); return; }
        engine::entity::keep(H(e));
        ENTITY::SET_ENTITY_VISIBLE(e, TRUE);  // the game makes them hidden
        engine::ped::ignoreEvents(H(e));
        ENTITY::SET_ENTITY_HEADING(e, way);
        parts::made(e.a, e.b, key);
        One o;
        o.e = e, o.w = w, o.at = at, o.heading = way, o.next = util::now() + 0.6;
        g_here.push_back(o);
        util::log("crew: %s (%s) is at %s, %.1f m from the door", w.name.c_str(), staff::roleName(w.role), biz::placeName(g_place).c_str(), flat(at, g_door));
    });
}
void tend(One& o, double now) {
    if (now < o.next) return;
    o.next = now + 2;
    if (TASK::PED_HAS_USE_SCENARIO_TASK(o.e)) {
        if (!o.posed) o.posed = true, util::log("crew: %s stands there (%08X)", o.w.name.c_str(), poseOf(o));
        if (flat(game::coords(o.e), o.at) < 1.f) return;
    }
    if (flat(game::coords(o.e), o.at) > 1.f)  // bumped into, or pushed by a car
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o.e, game::vec(o.at.x, o.at.y, o.at.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(o.e, o.heading);
    ++o.doing, o.posed = false;
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(o.e, poseOf(o), -1, TRUE, 0, -1.0f, FALSE);
}
}  // namespace

bool isThem(const Entity& e) {
    for (const One& o : g_here) if (o.e.a == e.a && o.e.b == e.b) return true;
    for (const Ped& p : g_down) if (p.a == e.a && p.b == e.b) return true;
    return false;
}
// The one you stand beside: for the prompt (homes.cpp).
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, int* who) {
    for (size_t i = 0; i < g_here.size(); ++i) {
        const One& o = g_here[i];
        if (!game::exists(o.e) || game::dist(game::coords(o.e), me) > 2.2f) continue;
        *at = game::coords(o.e), *who = int(i), *tap = "Talk";
        *label = o.w.name + ", " + util::lower(staff::roleName(o.w.role));
        return true;
    }
    return false;
}
void talk(int i) {
    if (i < 0 || i >= int(g_here.size()) || !game::exists(g_here[size_t(i)].e)) return;
    const One& o = g_here[size_t(i)];
    for (const staff::Worker& w : biz::crewOf(g_place, nullptr))
        if (w.name == o.w.name) { util::notify("%s: %s", w.name.c_str(), biz::crewLine(g_place, w).c_str()), biz::crewTalked(g_place, std::string(w.name)); return; }
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.3;
    const Ped me = game::me();
    if (!game::exists(me) || !parts::settled() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const Vector3 at = game::coords(me);
    if (const int day = CLOCK::GET_CLOCK_DAY_OF_MONTH(); day != g_hurtDay) g_hurtDay = day, g_hurt.clear();
    if (g_place >= 0) {
        if (game::dist(at, g_door) > kGone) return takeAway("you've gone");
        const std::vector<staff::Worker> duty = onDuty(g_place);
        for (size_t i = 0; i < g_here.size();) {
            One& o = g_here[i];
            const bool gone = !game::exists(o.e);
            if (!gone && engine::ped::isDown(H(o.e))) {
                util::notify("%s got hurt at %s and won't be back at work today", o.w.name.c_str(), biz::placeName(g_place).c_str());
                util::log("crew: %s is hurt", o.w.name.c_str());
                g_hurt.push_back(o.w.name), g_down.push_back(o.e);
                g_here.erase(g_here.begin() + long(i));
                continue;
            }
            // let go, sold, or their day is over: away as soon as you don't stand next to them
            const bool works = std::any_of(duty.begin(), duty.end(), [&](const staff::Worker& w) { return w.name == o.w.name; });
            if (gone || (!works && game::dist(at, o.at) > 6.f)) {
                if (!gone) util::log("crew: %s is off", o.w.name.c_str()), game::deleteEntity(o.e);
                g_here.erase(g_here.begin() + long(i));
                continue;
            }
            tend(o, now), ++i;
        }
        if (g_making || now < g_later) return;
        if (g_spots.empty()) {  // the house wasn't solid yet when you came (0 places after a teleport), or there's no room by that door: once more, by its next one
            if (now < g_lookAt || g_looks >= 6 || !g_here.empty() || duty.empty()) return;
            std::vector<Vector3> its;
            for (const doors::Door& d : doors::around(at, kCome)) if (biz::placeOfDoor(d.at) == g_place) its.push_back(d.at);
            g_lookAt = now + 4;
            if (its.empty()) return;
            g_door = its[size_t(++g_looks) % its.size()];
            jobs::post("crew", [door = g_door, at, number = g_number, mark = parts::held(g_making)] { if (number == g_number) findSpots(door, at); });
            return;
        }
        // the next one who isn't here yet, on a place nobody stands on (somebody you hire while you're there walks in later: not under your eyes)
        for (const staff::Worker& w : duty) {
            if (std::any_of(g_here.begin(), g_here.end(), [&](const One& o) { return o.w.name == w.name; })) continue;
            if (g_asked >= 12) return;
            for (size_t s = 0; s < g_spots.size(); ++s) {
                if (std::any_of(g_here.begin(), g_here.end(), [&](const One& o) { return flat(o.at, g_spots[s]) < 1.f; }) || game::dist(at, g_spots[s]) < 9.f) continue;
                ++g_asked, g_later = now + 1.5;
                return bring(w, s);
            }
            return;
        }
        return;
    }
    if (g_making || now < g_later) return;
    g_later = now + 1.2;
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me) || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || story::on()) return;
    if (!biz::anyCrewNear(at, kGone)) return;  // (the doors are only looked through near a place of yours with people)
    for (const doors::Door& d : doors::around(at, kCome)) {
        const int p = biz::placeOfDoor(d.at);
        if (p < 0 || onDuty(p).empty()) continue;
        g_place = p, g_door = d.at, g_asked = 0, g_looks = 0, ++g_number, g_lookAt = now + 4;
        jobs::post("crew", [door = d.at, at, number = g_number, mark = parts::held(g_making)] { if (number == g_number) findSpots(door, at); });
        return;
    }
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "talk") { talk(atoi(arg.c_str())); return "talked"; }
    if (sub == "off") { takeAway("lab"); return "off"; }
    if (sub == "none") {  // as if the first search had found no place (tests): the next one is due
        for (One& o : g_here) if (game::exists(o.e)) game::deleteEntity(o.e);
        g_here.clear(), g_spots.clear(), g_ways.clear(), g_looks = 0, g_lookAt = 0;
        return "no places";
    }
    std::string s = g_place < 0 ? std::string("nobody") : util::fmt("%s, %zu places:", biz::placeName(g_place).c_str(), g_spots.size());
    for (const One& o : g_here) {
        const Vector3 c = game::exists(o.e) ? game::coords(o.e) : Vector3{};
        s += util::fmt(" %s (%s) at %.1f %.1f %.1f facing %.2f %s;", o.w.name.c_str(), staff::roleName(o.w.role), c.x, c.y, c.z, o.heading, !game::exists(o.e) || !ENTITY::IS_ENTITY_VISIBLE(o.e) ? "HIDDEN" : o.posed ? "posed" : "not posed");
    }
    return s;
}
}  // namespace crew
