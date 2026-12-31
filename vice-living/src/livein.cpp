// Jason or Lucia lives with you (v1.21): ask the one you aren't playing to move into a home of yours. They keep a day there:
// asleep at night, in the kitchen in the morning, out from ten to five, home in the evening on the sofa, dancing or on the
// phone. "Meet Up at Home" on the phone has them wait there for three of the game's hours whatever the time is. At home, E:
// a moment together (good for your Fun); hold E: they come along, on foot and in your car, until you're home again.
//
// The game keeps the lead you aren't playing out of the world in free roam (homes.cpp, partnerPed), so this is a person of our
// own with that lead's body, wearing what the game says they wear. They're only ever here while the game's own partner isn't.
#include "config.h"
#include "worlds.h"
#include "career.h"
#include "kerosene.h"
#include "parts.h"
#include "party.h"
#include "engine.h"
#include "clips.h"
#include "built.h"
#include "livein.h"
#include "feelings.h"
#include "story.h"
#include "voices.h"

#include <algorithm>
#include <cmath>

namespace phone { void touch(); }
namespace needs { void fun(int by); bool unwashed(); }
namespace economy { int dateNumber(); }

namespace livein {
namespace {
constexpr uint64_t kJasonModel = 0xFBF1DAE41545B75Dull, kLuciaModel = 0x6B13B6B43F959856ull;
constexpr int kStay = 180;          // the game's minutes they wait for you after Meet Up
enum class Plan { Sleep, Kitchen, Out, Sofa, Floor };
enum Step { Going, Settling, Starting, Checking, Busy, Following, Leaving };
struct Someone {
    Ped e{};
    Step step = Going;
    Plan plan = Plan::Floor;
    Spot spot{};
    double at = 0, until = 0, asked = 0;
    int doing = 0, refused = 0;
    bool went = false;              // out with you, away from home
    bool with = false;              // sitting with you: you sat down first (v1.23)
    double withAt = 0;              // since when, -1: counted already (v1.29)
    double lookAgain = 0;           // when to look for a place beside you again
} g_p;
util::Ini g_ini;
bool g_loaded = false, g_making = false;
std::vector<Spot> g_places;         // what the home has: beds, seats, the kitchen, places on the floor
double g_hug = 0;                    // till then a hug is on: nothing else for them meanwhile (v1.23)
double g_along = 0;                  // till then they're on their way with you through the motorhome's door
double g_tick = 0, g_since = 0, g_retry = 0, g_together = -1e9;
int g_line = 0;
std::string g_here;                 // the home they're in now

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool busy(const Ped& e) { return TASK::PED_HAS_USE_SCENARIO_TASK(e) != FALSE; }
void load() { if (!g_loaded) g_loaded = true, g_ini.load(worlds::dir() + L"livein.ini"); }
void save() { g_ini.save(worlds::dir() + L"livein.ini", "# Vice Living: where the one you aren't playing lives\n"); }
int64_t minutes() { return int64_t(economy::dateNumber()) * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(); }
char lead() { const uint64_t m = game::modelOf(game::basePed()); return m == kJasonModel ? 'M' : m == kLuciaModel ? 'F' : 0; }
bool waiting() { const int64_t left = int64_t(atoll(g_ini.get("meet", "0").c_str())) - minutes(); return left > 0 && left <= kStay; }
// You sit down at home: they come and sit with you, next to you when there's room, else on the seat nearest to you. They stay until
// you get up. Off with sit_with_you=0 in livein.ini.
bool sitsWithYou() { load(); return g_ini.geti("sit_with_you", 1) != 0 && feelings::level() > feelings::Distant; }
Plan planNow() {
    const int h = CLOCK::GET_CLOCK_HOURS();
    if (h >= 23 || h < 7) return waiting() || feelings::level() == feelings::Distant ? Plan::Sofa : Plan::Sleep;  // (v1.29: not beside you, when it has come to that)
    if (h < 10) return Plan::Kitchen;
    if (h < 17) return waiting() ? Plan::Floor : Plan::Out;
    if (h < 19) return Plan::Kitchen;
    return h % 2 ? Plan::Sofa : Plan::Floor;
}
const char* planText(Plan p) {
    switch (p) {
    case Plan::Sleep: return "asleep";
    case Plan::Kitchen: return "in the kitchen";
    case Plan::Out: return "out until 17:00";
    case Plan::Sofa: return "relaxing on the sofa";
    default: return "at home";
    }
}
// what they do in each part of the day, tried in turn until one plays
const std::vector<const char*>& things(Plan p) {
    static const std::vector<const char*> sleep = {"0xCFA764BC"},
        // (not 0x2D54E64B, the pose you sit in: it only plays on the player, everybody else just stands there: 2026-12-24)
        sofa = {"sit_sofa_middle_watchtv", "sit_chair_cellphone", "sit_sofa_middle_drink", "sit_sofa_middle", "sit_chair_read_magazine", "sit_sofa_middle_bored"},
        kitchen = {"stand_drink", "stand_clean_counter", "stand_eat_handheldfood", "stand_cellphone_text"},
        floor = {"stand_dance_hiphop_low", "stand_drink_cellphone", "stand_dance_latin_low", "stand_cellphone_text", "stand_drink"};
    return p == Plan::Sleep ? sleep : p == Plan::Sofa ? sofa : p == Plan::Kitchen ? kitchen : floor;
}
const std::vector<const char*>& thingsAt(const Spot& s, Plan p) {
    static const std::vector<const char*> chair = {"sit_chair_cellphone", "sit_chair_read_magazine", "sit_chair_drink", "sit_chair"};
    if (s.kind == Kind::Seat) return s.sofa ? things(Plan::Sofa) : chair;
    return things(s.kind == Kind::Bed || p == Plan::Sleep ? Plan::Sleep : p == Plan::Kitchen ? Plan::Kitchen : Plan::Floor);
}
uint32_t scenario(const char* n) { return n[0] == '0' && n[1] == 'x' ? uint32_t(strtoul(n, nullptr, 16)) : util::joaat(n); }
void step(Step to, double now) { g_p.step = to, g_p.at = now; }
void intoRoom(const Ped& e, const Entity& there = Entity{}) {  // there: something in the room they go to (a bed upstairs), else yours
    const bool own = game::exists(there) && INTERIOR::GET_INTERIOR_FROM_ENTITY(there) && INTERIOR::GET_ROOM_KEY_FROM_ENTITY(there);
    const Entity by = own ? there : Entity(game::me());
    const int in = INTERIOR::GET_INTERIOR_FROM_ENTITY(by);
    if (in) INTERIOR::FORCE_ROOM_FOR_ENTITY(e, in, INTERIOR::GET_ROOM_KEY_FROM_ENTITY(by));
    ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
}
// Who is here, on disk: after a reload of the mods nobody would know them any more. Only good for this run of the game.
std::wstring noteFile() { return util::dataDir() + L"livein.on"; }
void note() {
    if (!game::exists(g_p.e)) { DeleteFileW(noteFile().c_str()); return; }
    if (FILE* f = _wfopen(noteFile().c_str(), L"wb")) fprintf(f, "%lu %llu %llu\n", GetCurrentProcessId(), (unsigned long long)g_p.e.a, (unsigned long long)g_p.e.b), fclose(f);
}
void leftOver() {
    FILE* f = _wfopen(noteFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    unsigned long long a = 0, b = 0;
    if (fscanf(f, "%lu %llu %llu", &run, &a, &b) == 3 && run == GetCurrentProcessId()) {
        Ped e{};
        e.a = a, e.b = b;
        const uint64_t m = game::exists(e) ? game::modelOf(e) : 0;
        if ((m == kJasonModel || m == kLuciaModel) && !(e == game::me()) && !(e == game::basePed()) && !(e == homes::gamePartner())) {
            game::deleteEntity(e);
            util::log("livein: the one left over from before the reload is gone");
        }
    }
    fclose(f);
    DeleteFileW(noteFile().c_str());
}
void remove(const char* why) {
    sendAway(g_p.e);
    if (!g_here.empty()) util::log("livein: %s", why);
    g_p = Someone{}, g_here.clear(), g_places.clear();
    note();
}
// The clothes the other lead wears in the game, on our own (worker fiber).
void dress(const Ped& e, char who) {
    std::vector<uint32_t> want;
    const Ped real = homes::gamePartner();
    std::vector<metaped::Worn> v;
    if (game::exists(real) && metaped::worn(real, &v))
        for (const metaped::Worn& p : v) if (p.item && metaped::listable(p.cat)) want.push_back(p.item);
    const bool fromBody = !want.empty();
    if (want.empty()) {
        wardrobe::Contents c;
        std::string why;
        if (wardrobe::load(real, &c, &why, who == 'M' ? 1 : 0)) for (const wardrobe::Owned& o : c.items) if (o.worn) want.push_back(o.item);
    }
    if (want.empty()) return util::log("livein: what %s wears couldn't be read: they come as they are", who == 'M' ? "Jason" : "Lucia");
    int on = 0;
    wardrobe::Modest modest(e, want);
    for (uint32_t id : want) if (wardrobe::isOnNow(e, id) || wardrobe::wearOnNow(e, id)) ++on;
    v.clear();
    if (metaped::worn(e, &v))
        for (const metaped::Worn& p : v)
            if (p.item && metaped::listable(p.cat) && !metaped::hair(p.cat) && !metaped::covers(p.cat) && std::find(want.begin(), want.end(), p.item) == want.end()) wardrobe::takeOffNow(e, p.item);
    modest.settle(false);
    util::log("livein: dressed: %d of %zu pieces on (%s)", on, want.size(), fromBody ? "from their body" : "from their wardrobe");
}
const Spot* placeFor(Plan p) {  // the best place for it, else a place on the floor
    const Vector3 me = game::coords(game::me());
    const auto pick = [&](Kind k) -> const Spot* {
        const Spot* best = nullptr;
        float far_ = -1.f;
        for (const Spot& s : g_places) {
            if (s.kind != k || s.bad || party::seatTaken(s.at)) continue;
            const float d = flat(s.at, me);
            if (d < 0.9f) continue;                       // not where you stand or sit
            float score = -std::fabs(d - 3.5f);           // in sight of where you come in, not on top of you
            if (k == Kind::Seat && s.at.z - s.stand.z > 0.6f) score -= 100.f;  // a bar stool only when there's nothing lower: they lounge
            if (k == Kind::Seat && !s.sofa) score -= 40.f;  // and a chair only when there's no sofa
            if (!best || score > far_) best = &s, far_ = score;
        }
        return best;
    };
    const Spot* s = p == Plan::Sleep ? pick(Kind::Bed) : p == Plan::Kitchen ? pick(Kind::Kitchen) : p == Plan::Sofa ? pick(Kind::Seat) : nullptr;
    return s ? s : pick(Kind::Floor);
}
void make(double now, bool walkIn) {
    if (g_making || now < g_retry) return;
    const auto making = parts::held(g_making);
    const std::string id = home();
    const char who = lead() == 'M' ? 'F' : 'M';
    const Plan plan = planNow();
    const bool posted = jobs::post("someone's home", [=, making = making] {
        g_retry = util::now() + 30;  // (stopped halfway: not again at once)
        std::vector<Spot> places = homes::liveSpots(id);
        // Fresh from a trip the furniture is still coming in: nothing to sit on or sleep in was found then, and they danced the
        // night away (2026-12-24). Look again until there's no more of it than the time before (not waiting here: this is the
        // mod's one queue for such work).
        static int looks = 0;
        static ptrdiff_t had = 0;
        const ptrdiff_t real = std::count_if(places.begin(), places.end(), [](const Spot& s) { return s.kind != Kind::Floor; });
        if (!places.empty() && looks < 6 && (!looks || !real || real > had)) {
            ++looks, had = real, g_retry = util::now() + (real ? 1.5 : 3.0);
            return;
        }
        looks = 0, had = 0;
        if (places.empty()) { g_retry = util::now() + 20; return util::log("livein: no place for anybody at %s", id.c_str()); }
        g_places = places;
        const Spot* s = placeFor(plan);
        if (!s) { g_retry = util::now() + 10; return; }
        const Spot to = *s;
        Vector3 door = to.at;
        homes::petPlace(id, &door);
        const Vector3 from = walkIn ? door : to.stand;
        Ped e{};
        std::string why;
        if (!config::person(who == 'M' ? kJasonModel : kLuciaModel, game::vec(from.x, from.y, from.z + 0.05f), to.heading, &e, &why)) {
            g_retry = util::now() + 30;
            return util::log("livein: %s couldn't be made: %s", name().c_str(), why.c_str());
        }
        engine::entity::keep(H(e));
        engine::ped::ignoreEvents(H(e));
        untilBuilt(e);
        if (!game::exists(e)) return;
        dress(e, who);
        g_retry = 0;
        untilBuilt(e);
        // while they got dressed: you left, they moved out, you're the other one now, or a mission began
        if (homes::homeHereId() != id || home() != id || lead() == who || story::on()) return sendAway(e);
        intoRoom(e, walkIn ? Entity{} : to.on);
        g_p = Someone{}, g_p.e = e, g_p.plan = plan, g_p.spot = to, g_here = id;
        step(walkIn ? Going : Settling, util::now());
        if (walkIn) TASK::TASK_GO_TO_COORD_ANY_MEANS(e, to.stand, 1.0f, Entity{}, FALSE, 0, -1.f);
        note();
        util::log("livein: %s is at %s, %s (%s)", name().c_str(), id.c_str(), planText(plan), to.name.c_str());
    });
    if (!posted) g_retry = now + 2;
}
void change(double now) {  // the next thing to do, or the next part of the day
    TASK::CLEAR_PED_TASKS(g_p.e, TRUE, FALSE);
    const Plan p = planNow();
    if (p == Plan::Out) { step(Leaving, now), g_p.until = 0; util::log("livein: off to work"); return; }
    if (p != g_p.plan) {
        g_p.plan = p, g_p.doing = 0;
        if (const Spot* s = placeFor(p)) {
            g_p.spot = *s;
            step(Going, now), g_p.until = -1;  // out of what they were doing first
            util::log("livein: now %s (%s)", planText(p), s->name.c_str());
            return;
        }
    }
    ++g_p.doing;
    step(Settling, now);
}
// Home again, with you: they stay up with you for a while, whatever the time is.
void backHome(double now) {
    g_ini.set("meet", std::to_string(minutes() + kStay)), save();
    TASK::CLEAR_PED_TASKS(g_p.e, TRUE, FALSE);
    if (PED::IS_PED_IN_ANY_VEHICLE(g_p.e, FALSE, FALSE, FALSE)) TASK::TASK_LEAVE_ANY_VEHICLE(g_p.e, 0, 0);
    if (g_p.went) feelings::did(feelings::Moment::Out);
    g_here = home(), g_p.went = false, g_p.plan = Plan::Out;
    step(Busy, now), g_p.until = now + 1;
    const auto making = parts::held(g_making);
    jobs::post("someone's home", [making] { const auto v = homes::liveSpots(home()); if (!v.empty()) g_places = v; });
    util::log("livein: home again, with you");
}
void comeSit(double now) {
    if (now < g_p.lookAgain) return;
    g_p.lookAgain = now + 6;
    Vector3 you{};
    if (!homes::yourSeat(&you)) return;
    if (g_p.spot.kind == Kind::Seat && flat(g_p.spot.at, you) < 2.0f && std::fabs(g_p.spot.at.z - you.z) < 0.8f) { g_p.with = true; return; }  // there already
    jobs::post("sit with you", [] {
        Vector3 you{};
        if (!game::exists(g_p.e) || g_p.step != Busy || g_p.with || !homes::yourSeat(&you)) return;
        const Vector3 from = game::coords(g_p.e);
        if (std::fabs(from.z - you.z) > 1.8f || flat(from, you) > 14.f) return;  // on another floor, or at the far end of a mansion
        Spot to{};
        if (!homes::besideYou(from, &to) || party::seatTaken(to.at)) {
            const Spot* best = nullptr;
            float d = 2.8f;
            for (const Spot& s : g_places) {
                if (s.kind != Kind::Seat || s.bad || party::seatTaken(s.at) || std::fabs(s.at.z - you.z) > 0.8f || s.at.z - s.stand.z > 0.6f) continue;
                const float is = flat(s.at, you);
                if (is > 0.55f && is < d) best = &s, d = is;
            }
            if (!best) { g_p.lookAgain = util::now() + 60; return util::log("livein: no seat near yours"); }
            to = *best;
        }
        TASK::CLEAR_PED_TASKS(g_p.e, TRUE, FALSE);
        g_p.with = true, g_p.spot = to, g_p.doing = 0, g_p.refused = 0;
        step(Going, util::now()), g_p.until = -1;
        util::log("livein: comes to sit with you: %s, %.2f m away", to.name.c_str(), flat(to.at, you));
    });
}
void tend(double now) {
    Someone& g = g_p;
    Vector3 yours{};
    if (g.with && !homes::yourSeat(&yours)) {  // you got up: they stay a little longer, then on with their day
        g.with = false, g.lookAgain = 0, g.withAt = 0;
        if (g.step == Busy) g.until = std::min(g.until, now + 12);
    }
    const Ped me = game::me();
    const double in = now - g.at;
    switch (g.step) {
    case Going: {
        if (g.until == -1) {
            if (busy(g.e) && in < 4) return;
            g.until = 0, g.at = now;
            TASK::TASK_GO_TO_COORD_ANY_MEANS(g.e, g.spot.stand, 1.0f, Entity{}, FALSE, 0, -1.f);
            return;
        }
        const Vector3 p = game::coords(g.e);
        const bool there = flat(p, g.spot.stand) < 0.6f && std::fabs(p.z - g.spot.stand.z) < 1.8f;
        if (!there && in < 18) return;
        if (!there) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.e, game::vec(g.spot.stand.x, g.spot.stand.y, g.spot.stand.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
        TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE);
        intoRoom(g.e, g.spot.on);
        return step(Settling, now);
    }
    case Settling:
        if (busy(g.e) && in < 5) return;
        if (busy(g.e)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.e, FALSE, TRUE);
        ENTITY::SET_ENTITY_HEADING(g.e, g.spot.heading);
        return step(Starting, now);
    case Starting: {
        if (in < 0.4) return;
        const auto& list = thingsAt(g.spot, g.plan);
        const uint32_t sc = scenario(list[size_t(g.doing) % list.size()]);
        if (g.spot.kind == Kind::Bed || g.spot.kind == Kind::Seat) TASK::TASK_START_SCENARIO_AT_POSITION(g.e, sc, g.spot.at, g.spot.heading, -1, g.spot.kind == Kind::Seat, TRUE, 0, -1.0f, FALSE);
        else TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g.e, sc, -1, TRUE, 0, -1.0f, FALSE);
        return step(Checking, now);
    }
    case Checking: {
        if (in < 1.6) return;
        const auto& list = thingsAt(g.spot, g.plan);
        const char* what = list[size_t(g.doing) % list.size()];
        if (busy(g.e)) {
            // A chair pushed in under a table: they play it, but standing next to it (2026-12-24). Another seat, then.
            const float off = flat(game::coords(g.e), g.spot.at);
            if (g.spot.kind == Kind::Seat && off > 0.55f) {
                if (in < 7.0) return;
                util::log("livein: %.1f m beside the seat: another one", off);
                for (Spot& s : g_places) if (s.kind == Kind::Seat && flat(s.at, g.spot.at) < 0.1f) s.bad = true;
                g.spot.bad = true;
                if (g.with) g.with = false, g.lookAgain = now + 60;  // (no room beside you after all)
                if (const Spot* s = placeFor(g.plan)) g.spot = *s;
                step(Going, now), g.until = -1;
                return;
            }
            util::log("livein: does %s%s", what, g.spot.kind == Kind::Seat ? util::fmt(" (%.2f m from the seat, %.2f up, %s)", off, game::coords(g.e).z - g.spot.at.z, g.spot.sofa ? "a sofa" : "a chair").c_str() : g.spot.kind == Kind::Bed ? util::fmt(" (%.2f m from the middle of the %s)", off, g.spot.name.c_str()).c_str() : "");
            g.refused = 0, g.until = now + (g.spot.kind == Kind::Bed || g.plan == Plan::Sleep ? 1e6 : 50 + (g.doing * 7) % 30);
            return step(Busy, now);
        }
        util::log("livein: %s didn't start", what);
        ++g.doing;
        if (++g.refused < int(list.size())) return step(Starting, now);
        g.refused = 0, g.until = now + 25;  // just stands there for a bit
        return step(Busy, now);
    }
    case Busy:
        if (g.asked > 0) {  // a moment with you, then on with it
            if (now < g.asked) return;
            g.asked = 0;
            return step(Settling, now);
        }
        if (g.with) {  // with you: until you get up, whatever the hour
            if (now - g_together > 240) g_together = now, needs::fun(feelings::funOf(20)), voices::about(voices::When::Sofa, person());
            if (g.withAt == 0) g.withAt = now;
            else if (g.withAt > 0 && now - g.withAt > 15) g.withAt = -1, feelings::did(feelings::Moment::Sofa);
            else if (static double again = 0; g.withAt < 0 && now > again) again = now + 10, feelings::sitting();
            if (now < g.until) return;
            ++g.doing;
            TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE);
            return step(Settling, now);
        }
        if (g.plan != Plan::Sleep && planNow() != Plan::Out && sitsWithYou() && homes::yourSeat(&yours)) {
            comeSit(now);
            if (g.with) return;
        }
        if (now < g.until && planNow() == g.plan) return;
        return change(now);
    case Following: {
        const Vehicle v = game::vehicle();
        const Vector3 p = game::coords(g.e), m = game::coords(me);
        if (flat(p, m) > 150.f) {  // lost you: they make their own way
            util::notify("%s went home", name().c_str());
            return remove("lost you on the way: home by themselves");
        }
        if (now < g.until) return;
        g.until = now + 1.5;
        const bool riding = PED::IS_PED_IN_ANY_VEHICLE(g.e, FALSE, FALSE, FALSE) != FALSE;
        if (v.valid()) {
            if (riding) return;
            if (VEHICLE::IS_VEHICLE_SEAT_FREE(v, 0)) TASK::TASK_ENTER_VEHICLE(g.e, v, 12000, 0, flat(p, m) > 6.f ? 2.0f : 1.3f, 1), g.until = now + 6;
        } else if (riding) TASK::TASK_LEAVE_ANY_VEHICLE(g.e, 0, 0), g.until = now + 3;
        else if (flat(p, m) > 2.6f || busy(g.e)) TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(g.e, me, game::vec(-1.0f, -0.6f, 0.f), flat(p, m) > 9.f ? 2.2f : 1.1f, -1, 0.75f, TRUE, FALSE, FALSE, FALSE, FALSE), g.until = now + 4;
        return;
    }
    case Leaving: {
        Vector3 door = game::coords(g.e);
        homes::petPlace(g_here, &door);
        if (g.until == 0) {
            if (busy(g.e) && in < 4) return;
            TASK::TASK_GO_TO_COORD_ANY_MEANS(g.e, door, 1.0f, Entity{}, FALSE, 0, -1.f);
            g.until = now + 14;
            return;
        }
        if (now < g.until && flat(game::coords(g.e), door) > 0.9f) return;
        return remove("out for the day");
    }
    }
}
}  // namespace

std::string home() { load(); return g_ini.get("home", ""); }
std::string name() { return lead() == 'F' ? "Jason" : "Lucia"; }
bool isThem(const Entity& e) {
    if (game::exists(g_p.e) && g_p.e == e) return true;
    if (!g_making) return false;  // only just being made: not on the books yet
    const uint64_t m = game::modelOf(e);
    return (m == kJasonModel || m == kLuciaModel) && !(e == game::me()) && !(e == game::basePed());
}
std::string moveIn(const std::string& id, const std::string& label) {
    load();
    if (home() == id) return name() + " lives there already";
    if (!g_here.empty()) remove("moving");
    g_ini.set("home", id), save();
    util::log("livein: %s moves into %s", name().c_str(), id.c_str());
    career::did("livein");
    phone::touch();
    return name() + " lives at " + label + " now";
}
void makeRoom(const std::string& id) {  // the home is furnished anew: they come back to it, with the new places to sit and sleep
    if (home() == id && !g_here.empty()) remove("the home is furnished anew");
}
std::string moveOut() {
    load();
    if (home().empty()) return "Nobody lives with you";
    remove("moved out");
    g_ini.set("home", ""), g_ini.set("meet", "0"), save();
    phone::touch();
    return name() + " moved out";
}
void forget(const std::string& id) { if (home() == id) moveOut(); }  // the home was sold or rented out
std::string meet(const std::string& label) {
    load();
    if (home().empty()) return "Nobody lives with you";
    g_ini.set("meet", std::to_string(minutes() + kStay)), save();
    util::log("livein: meet up at %s", home().c_str());
    phone::touch();
    return name() + " waits for you at " + label;
}
std::string line() {  // for the phone: what they're up to
    if (home().empty()) return "";
    if (g_p.step == Following && game::exists(g_p.e)) return "with you";
    if (waiting()) return "waiting for you";
    return planText(planNow());
}
// (v1.23) A hug: the game's own, each of the two with their part of it. They walk up to you, then it's played on both. Where each stands was found by
// trying it out in the game (lab: live hug DIST SIDE TURN WHO DICT).
struct Hug { std::string dict = "scripted@non_interactive_events@interaction@close_goodbye@warm-embrace@generic@stand@1m_1f"; float dist = 0.55f, side = 0.f, turn = 0.f; int man = 0; float s = 7.8f, from = 0.3f; } g_how;
Hug g_peck = {"scripted@non_interactive_events@interaction@prototype@close_goodbye@kiss-cheek@stand@1m_1f", 0.7f, 0.f, 0.f, 0, 6.0f, 0.12f};  // (v1.29) a kiss on the cheek, for two who are inseparable
bool g_kissNext = false;  // hugs and kisses take turns then
bool kissNow() { return g_kissNext && feelings::level() == feelings::Inseparable; }
bool standing() {  // on their feet and free for it
    return game::exists(g_p.e) && (g_p.step == Following || ((g_p.step == Busy || g_p.step == Going || g_p.step == Checking || g_p.step == Starting) && (g_p.spot.kind == Kind::Floor || g_p.spot.kind == Kind::Kitchen)));
}
bool hug() {
    if (feelings::level() == feelings::Distant) return false;
    const Ped me = game::me(), e = g_p.e;
    if (util::now() < g_hug || !standing() || game::vehicle().valid() || PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE) || std::fabs(game::coords(me).z - game::coords(e).z) > 0.5f) return false;
    const bool kiss = kissNow();
    const Hug how = kiss ? g_peck : g_how;
    g_kissNext = !g_kissNext;
    const bool follows = g_p.step == Following, man = lead() == 'M';
    g_hug = util::now() + 16;
    if (!follows) g_p.asked = util::now() + 16, g_p.step = Busy;
    const bool sent = jobs::post("hug", [me, e, how, follows, man, mark = parts::held(clips::two)] {
        const auto over = [&](const char* why) { g_hug = 0; if (!follows && game::exists(g_p.e)) g_p.asked = util::now() + 0.5; if (why) util::log("livein: no hug: %s", why); clips::drop(how.dict.c_str()); };
        const auto both = [&] { return me == game::me() && game::exists(e) && g_p.e == e && !ENTITY::IS_ENTITY_DEAD(me) && !ENTITY::IS_ENTITY_DEAD(e) && !game::vehicle().valid(); };
        if (!clips::load(how.dict.c_str(), 2500)) return over("it didn't load");
        if (!both()) return over("one of you is gone");
        TASK::CLEAR_PED_TASKS(e, TRUE, FALSE);
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(me, e, 900, 0.f, 0.f, 0.f);
        TASK::TASK_GO_TO_ENTITY(e, me, 3000, how.dist, 1.0f);  // up to you
        const double t0 = util::now();
        while (both() && util::now() - t0 < 3.0 && (flat(game::coords(me), game::coords(e)) > how.dist + 0.25f || util::now() - t0 < 0.7)) WAIT(50);
        if (!both() || flat(game::coords(me), game::coords(e)) > 2.6f) return over("too far apart");
        if (homes::between(game::coords(me), game::coords(e))) return TASK::CLEAR_PED_TASKS(e, TRUE, FALSE), over("something is between you");  // (seen in a test: through a window)
        const Vector3 a = game::coords(me), b = game::coords(e);
        const float hd = std::atan2(-(b.x - a.x), b.y - a.y), fx = -std::sin(hd), fy = std::cos(hd);
        TASK::CLEAR_PED_TASKS(e, TRUE, FALSE);
        ENTITY::SET_ENTITY_HEADING(me, hd);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, game::vec(a.x + fx * how.dist + fy * how.side, a.y + fy * how.dist - fx * how.side, b.z), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(e, hd + 3.14159f + how.turn * 0.01745329f);
        const char* const part[2] = {"action_ped_00", "action_ped_01"};
        const char *mine = part[man ? how.man : 1 - how.man], *theirs = part[man ? 1 - how.man : how.man];
        clips::How h;
        h.from = how.from;  // (it begins with the two just standing there)
        clips::play(me, how.dict.c_str(), mine, h), clips::play(e, how.dict.c_str(), theirs, h);
        const auto on = [&](double s) {  // (arms go round each other: no pushing, asked for frame by frame, so it can't stay)
            for (const double t = util::now(); both() && util::now() - t < s && (util::now() - t < 0.4 || clips::playing(me, how.dict.c_str(), mine));) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, e, TRUE), WAIT(0);
        };
        on(0.4);
        const bool mineOn = both() && clips::playing(me, how.dict.c_str(), mine), theirsOn = both() && clips::playing(e, how.dict.c_str(), theirs);
        const double t1 = util::now();
        if (mineOn && theirsOn) voices::about(voices::When::Hug, person()), feelings::did(how.dict == g_peck.dict ? feelings::Moment::Kiss : feelings::Moment::Hug);  // (v1.28)
        if (mineOn) on(how.s * (1 - how.from) - 0.4);
        util::log("livein: a %s: you %s, they %s, %.1f s", how.dict == g_peck.dict ? "kiss" : "hug", mineOn ? "on" : "NOT on", theirsOn ? "on" : "NOT on", util::now() - t1 + 0.4);
        if (game::exists(me)) clips::stop(me, how.dict.c_str(), mine, 0.4f);
        if (game::exists(e)) clips::stop(e, how.dict.c_str(), theirs, 0.4f);
        over(nullptr);
    });
    if (!sent) g_hug = 0;
    return sent;
}
bool spot(Vector3* at, std::string* tap, std::string* hold) {
    if (!game::exists(g_p.e) || g_p.step == Leaving || util::now() < g_hug || PED::IS_PED_IN_ANY_VEHICLE(g_p.e, FALSE, FALSE, FALSE)) return false;
    *at = game::coords(g_p.e);
    const bool asleep = g_p.plan == Plan::Sleep && g_p.step == Busy && g_p.spot.kind == Kind::Bed;
    *tap = asleep ? "Wake up" : standing() && feelings::level() != feelings::Distant ? (kissNow() ? "Kiss" : "Hug") : g_p.step == Following ? "" : "Hang out";
    *hold = asleep ? "" : g_p.step == Following ? (homes::stillAt(home()) ? "Stay here" : "Go home") : "Come with me";
    return true;
}
bool isAt(Kind kind, Vector3* at) {
    if (!game::exists(g_p.e) || g_p.spot.kind != kind || (g_p.step != Busy && g_p.step != Checking && g_p.step != Starting && g_p.step != Settling)) return false;
    *at = g_p.spot.at;
    return true;
}
bool sitsAt(Vector3* at) { return isAt(Kind::Seat, at); }
bool liesAt(Vector3* at) { return isAt(Kind::Bed, at); }
void comeAlong() {
    if (g_p.step != Following || !game::exists(g_p.e)) return;
    g_along = util::now() + 20;
    jobs::post("they come along", [] {
        for (int k = 0; k < 150 && teleport::busy(); ++k) WAIT(100);
        WAIT(200);
        const Ped me = game::me();
        if (game::exists(g_p.e) && g_p.step == Following && flat(game::coords(g_p.e), game::coords(me)) > 30.f) {
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(g_p.e, FALSE, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_p.e, game::offset(me, 0.f, 1.0f, 0.f), FALSE, FALSE, FALSE, 0.f);
            util::log("livein: through the door with you");
        }
        g_along = 0;
    });
}
Ped person() { Ped p; if (game::exists(g_p.e)) p.a = g_p.e.a, p.b = g_p.e.b; return p; }
bool awake() { return game::exists(g_p.e) && g_p.plan != Plan::Sleep && g_p.step != Leaving; }
bool follows() { return game::exists(g_p.e) && g_p.step == Following; }
bool company() {
    return sitsWithYou() && game::exists(g_p.e) && g_p.plan != Plan::Sleep && (g_p.step == Busy || g_p.step == Going || g_p.step == Settling || g_p.step == Starting || g_p.step == Checking) &&
           homes::homeHereId() == g_here && flat(game::coords(g_p.e), game::coords(game::me())) < 14.f;
}
void use(bool hold) {
    if (!game::exists(g_p.e)) return;
    const double now = util::now();
    const Ped me = game::me();
    if (hold) {
        if (g_p.step == Following) {
            if (homes::stillAt(home())) { backHome(now); return util::notify("%s stays here", name().c_str()); }
            util::notify("%s heads home", name().c_str());
            return remove("sent home");
        }
        TASK::CLEAR_PED_TASKS(g_p.e, TRUE, FALSE);
        step(Following, now), g_p.until = now + 1.5, g_p.went = false, g_p.with = false;
        util::log("livein: comes along");
        return util::notify("%s comes with you", name().c_str());
    }
    if (now < g_hug) return;
    if (standing() && needs::unwashed() && feelings::level() != feelings::Distant) return util::notify("%s: \"Shower first. Then hugs.\"", name().c_str());  // (v1.29, Hard)
    if (hug()) {
        if (now - g_together > 240) g_together = now, needs::fun(feelings::funOf(20));
        return;
    }
    if (g_p.step == Following) return;
    if (g_p.plan == Plan::Sleep && g_p.spot.kind == Kind::Bed) {  // up they get, for an hour of the game's
        g_ini.set("meet", std::to_string(minutes() + 60)), save();
        if (voices::about(voices::When::Woken, person())) return;
        return util::notify("%s: \"Mmh... I'm up, I'm up.\"", name().c_str());
    }
    static const char* const kAwake[] = {"Good to have you home.", "I was just thinking about you.", "You look like you could use a break.", "We should throw a party in here sometime.", "This place is starting to feel like ours."};
    if (g_p.spot.kind == Kind::Floor || g_p.spot.kind == Kind::Kitchen) {
        TASK::CLEAR_PED_TASKS(g_p.e, TRUE, FALSE);
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(g_p.e, me, 4000, 0.f, 0.f, 0.f);
        g_p.asked = now + 5, g_p.step = Busy;
    }
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(me, g_p.e, 1200, 0.f, 0.f, 0.f);
    static const char* const kCold[] = {"Not now.", "I need a minute.", "We'll talk later, okay?"};
    const bool cold = feelings::level() == feelings::Distant;
    if (cold || !voices::about(voices::When::Ask, person())) util::notify("%s: \"%s\"", name().c_str(), cold ? kCold[size_t(g_line++) % std::size(kCold)] : kAwake[size_t(g_line++) % std::size(kAwake)]);  // (v1.28) out loud, else in words
    feelings::did(feelings::Moment::Talk);
    if (now - g_together > 240) g_together = now, needs::fun(feelings::funOf(20));
}
void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    static bool first = true;
    if (first) first = false, leftOver();
    const bool there = game::exists(g_p.e);
    if (!g_here.empty() && !there) { g_p = Someone{}, g_here.clear(), note(); g_retry = now + 20; }  // the game took them away
    const char who = lead();
    const bool can = who && !story::on() && game::me() == game::basePed() && !ENTITY::IS_ENTITY_DEAD(game::me()) && !CAM::IS_SCREEN_FADED_OUT() && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() &&
                     !homes::gamePartnerHere();
    if (!can) { if (there) remove("the story, or the game's own partner"); g_since = 0; return; }
    if (there && ENTITY::IS_ENTITY_DEAD(g_p.e)) {
        util::notify("%s is hurt and went to the hospital", name().c_str());
        remove("hurt");
        g_retry = now + 600;
        return;
    }
    if (there && game::modelOf(g_p.e) != (who == 'M' ? kLuciaModel : kJasonModel)) return remove("you switched");
    if (there && now < g_hug) return;
    if (there && g_p.step == Following) {
        if (now < g_along) return;
        // Home again: in the house after having been away from it (its patio isn't away).
        if (!homes::stillAt(home())) g_p.went = true;
        if (g_p.went && homes::homeHereId() == home()) return backHome(now);
        return tend(now);
    }
    if (g_making) return;
    const std::string id = home();
    if (id.empty()) { if (there) remove("no home"); return; }
    if (there) {
        if (!homes::stillAt(g_here)) { if (!g_since) g_since = now; if (now - g_since > 4) g_since = 0, remove("you left"); return; }
        g_since = 0;
        return tend(now);
    }
    if (homes::homeHereId() != id) { g_since = 0; return; }
    if (!g_since || !parts::settled()) g_since = now;  // since when you've been in without them
    if (now - g_since < 1.0 || planNow() == Plan::Out) return;
    make(now, now - g_since > 60);  // you've just come in: they're here already; home before them: they come in by the door
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "home") return moveIn(arg, arg);
    if (sub == "out") return moveOut();
    if (sub == "meet") return meet(home());
    if (sub == "use") { use(arg == "hold"); return "used"; }
    if (sub == "kiss") {  // kiss [DIST SIDE TURN MAN SECONDS FROM]
        sscanf_s(arg.c_str(), "%f %f %f %d %f %f", &g_peck.dist, &g_peck.side, &g_peck.turn, &g_peck.man, &g_peck.s, &g_peck.from);
        g_kissNext = true;
        return feelings::level() != feelings::Inseparable ? "not that close" : hug() ? "a kiss" : "not now";
    }
    if (sub == "hug") {  // hug [DIST SIDE TURN MAN SECONDS FROM DICT]: where the other one stands, and which part is the man's
        char dict[200] = {};
        const int n = sscanf_s(arg.c_str(), "%f %f %f %d %f %f %199s", &g_how.dist, &g_how.side, &g_how.turn, &g_how.man, &g_how.s, &g_how.from, dict, unsigned(sizeof dict));
        if (n == 7) g_how.dict = dict;
        g_how.man = g_how.man ? 1 : 0;
        return hug() ? "hugging" : "not now";
    }
    if (sub == "spots") {
        jobs::post("spots", [] { homes::g_tellSpots = true; for (const Spot& s : homes::liveSpots(homes::homeHereId())) util::log("livein: place %d %s at %.2f %.2f %.2f facing %.2f, stand %.2f %.2f %.2f", int(s.kind), s.name.c_str(), s.at.x, s.at.y, s.at.z, s.heading, s.stand.x, s.stand.y, s.stand.z); });
        return "looking";
    }
    if (sub == "sit") {  // sit MODE [NAME] (tests): on the best seat now, in that pose. MODE: 1 clear at once, 2 put there first, 4 not as a sitting one, 8 no teleport
        const int mode = atoi(arg.c_str());
        const size_t sp = arg.find(' ');
        const uint32_t sc = sp == std::string::npos ? scenario("sit_sofa_middle") : scenario(arg.c_str() + sp + 1);
        for (Spot& s : g_places) s.bad = false;
        const Spot* s = placeFor(Plan::Sofa);
        if (!s || !game::exists(g_p.e)) return "nobody, or no seat";
        const Spot at = *s;
        step(Busy, util::now()), g_p.until = util::now() + 60, g_p.spot = at;
        jobs::post("sit test", [at, mode, sc] {
            const Ped e = g_p.e;
            if (mode & 1) TASK::CLEAR_PED_TASKS_IMMEDIATELY(e, FALSE, TRUE); else TASK::CLEAR_PED_TASKS(e, TRUE, FALSE);
            WAIT(150);
            if (mode & 2) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, game::vec(at.at.x, at.at.y, at.at.z + 0.6f), FALSE, FALSE, FALSE, -1.0f), ENTITY::SET_ENTITY_HEADING(e, at.heading), WAIT(50);
            TASK::TASK_START_SCENARIO_AT_POSITION(e, sc, at.at, at.heading, -1, mode & 4 ? FALSE : TRUE, mode & 8 ? FALSE : TRUE, 0, -1.0f, FALSE);
            for (const int ms : {100, 400, 1500, 2000}) {
                WAIT(ms);
                const Vector3 p = game::coords(e);
                util::log("livein: sit test %d: %.2f %.2f %.2f, %.2f m from the seat (%.2f %.2f %.2f), %s", mode, p.x, p.y, p.z, flat(p, at.at), at.at.x, at.at.y, at.at.z, busy(e) ? "busy" : "idle");
            }
        });
        return "sitting them down";
    }
    const Vector3 p = game::exists(g_p.e) ? game::coords(g_p.e) : Vector3{};
    return util::fmt("lives at '%s', %s, plan %d, step %d, here %d at %.2f %.2f %.2f, doing %d, with you %d", home().c_str(), line().c_str(), int(planNow()), int(g_p.step), game::exists(g_p.e) ? 1 : 0, p.x, p.y, p.z, g_p.doing, g_p.with ? 1 : 0);
}
}  // namespace livein
