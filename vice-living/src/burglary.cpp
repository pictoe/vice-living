// Vice Living - burglary (v1.28), in the Underworld app: houses nobody of ours owns, at night.
//
// Three houses near you are on the page. Pick one, be at its door between 9 PM and 5 AM, force the lock. Inside, what the house really has
// lying about is what there is to take: TVs, laptops, watches, a roll of cash on the kitchen table, what's in the drawers, the safe.
// Nothing is put there for it (loot.inc knows the things by their model), and all of it is back once you've left.
//
// The bag has room for twelve. Running and heavy things make noise: with somebody asleep in the house that wakes them, else a neighbor
// calls. In some houses they come home after a while; you see the headlights first. Money you find is dirty money, the rest goes to a fence
// (dealer.cpp has the meeting). burglary.ini: loot (what the fence pays for what you carry), hit.<house> (the day you were there).
// config.ini: break_ins. The one asleep needs make_people, the police change_police.
#include "burglary.h"
#include "standing.h"

#include "clips.h"
#include "config.h"
#include "skies.h"
#include "cleaner.h"
#include "crime.h"
#include "dealer.h"
#include "engine.h"
#include "livein.h"
#include "mark.h"
#include "parts.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace economy { int dateNumber(); int incomePercent(); }
namespace homes { std::string moneyText(int64_t v); }
namespace phone { std::string js(const std::string& s); void touch(); }

namespace burglary {
namespace {
struct Known { uint64_t key; char kind; int worth, room; const char* name; };  // kind: t a thing, c money, g the dealer's goods (WORTH: which), s a safe, d drawers
constexpr Known kLoot[] = {
#include "loot.inc"
};
const Known* known(uint64_t key) {
    const Known* k = std::lower_bound(std::begin(kLoot), std::end(kLoot), key, [](const Known& a, uint64_t b) { return a.key < b; });
    return k != std::end(kLoot) && k->key == key ? k : nullptr;
}
constexpr uint64_t kGrownUps[] = {
#include "adults.inc"
};
constexpr int kRoom = 12, kDays = 5, kShare = 35;  // room in the bag; days until a house is worth it again; what a fence pays of a hundred
std::mt19937 g_rng{std::random_device{}()};
int roll(int a, int b) { return a + int(g_rng() % unsigned(std::max(1, b - a + 1))); }
bool chance(int percent) { return roll(0, 99) < percent; }
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
bool ok(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p) && !engine::ped::isDown(H(p)); }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

util::Ini g_ini;
bool g_loaded = false;
std::wstring path() { return worlds::dir() + L"burglary.ini"; }
void save() { g_ini.save(path(), "Vice Living: what you still have to sell, and the houses you've been in"); }
void load() { if (!g_loaded) g_loaded = true, g_ini.load(path()); }
int64_t num(const std::string& k) { return _atoi64(g_ini.get(k, "0").c_str()); }

struct Thing { Entity e; const Known* what = nullptr; Vector3 at{}; bool gone = false; Vector3 stood{}; };  // (AT: where to reach, STOOD: the object itself)
struct Job {
    std::string id;                 // the house you picked
    homes::Stranger h;
    int at = 0;                     // 1: on the map, 2: the lock, 3: in it
    std::vector<Thing> things;
    int bag = 0, took = 0;
    int64_t worth = 0, cash = 0;    // of the things as new; money found
    float noise = 0;
    int said = 0;
    Ped sleeper{};                  // asleep in there
    bool sleeps = false, seen = false;
    double since = 0, home = 0, police = 0, out = 0;  // HOME: when they come home, POLICE: when they've called
    Mark mark;
} g;
int g_nr = 0;                       // which burglary: whatever was begun for an earlier one stops
bool g_busy = false;
std::vector<homes::Stranger> g_list;
int g_listDay = -1;
std::vector<Entity> g_hidden;
bool g_always = false;              // tests: any hour will do
int g_somebody = -1;                // tests: 1 somebody's always asleep, 0 never

bool dark() { const int h = CLOCK::GET_CLOCK_HOURS(); return g_always || h >= 21 || h < 5; }
bool police() { return PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0; }
bool hitLately(const std::string& id) { const int64_t d = num("hit." + id), today = economy::dateNumber(); return d && d <= today && today - d < kDays; }  // (an older save: a day that is still to come doesn't count)

void allBack() {
    for (const Entity& e : g_hidden) if (game::exists(e)) homes::outOfSight(e, false);
    g_hidden.clear();
}
void over(const char* why) {
    util::log("burglary: over: %s", why);
    g.mark.off();
    if (game::exists(g.sleeper)) { Ped p = g.sleeper; game::deleteEntity(p); }
    allBack();
    g = Job{}, ++g_nr, phone::touch();
}
void hush(float by) { g.noise = std::clamp(g.noise + (by > 0.f && skies::wet() ? by * 0.6f : by), 0.f, 100.f); }  // (rain on the roof covers some of it)

// ---- the movements: the game's own for forcing a lock, cracking a safe and stuffing a bag ----
constexpr char kLock[] = "gameplay@interaction_prop@ambient@lock_box@stand@locked@screwdriver@2h@mid", kSafe[] = "gameplay@interaction_prop@ambient@safes@screwdriver@safe_small_01c@crouch@low@2h",
               kDrawer[] = "gameplay@interaction_prop@looting@cabinet@high@door_lft@open@rh", kDriver[] = "prop_am_tool_screwdriver_02a";
#define GRAB "gameplay@interaction_prop@looting@generic@sml_item@stand@unarmed@"
const char* grabClip(float up, bool bag) {
    return up < 0.45f ? (bag ? GRAB "duffle@front@rh@ground" : GRAB "pocket@front@rh@ground") : up < 1.45f ? (bag ? GRAB "duffle@front@rh@mid" : GRAB "pocket@front@rh@mid") : (bag ? GRAB "duffle@front@rh@high" : GRAB "pocket@front@rh@high");
}
struct Tool {  // a screwdriver in the hand for as long as it lasts
    Entity o;
    explicit Tool(const char* model) {
        const uint64_t k = util::modelKey(model);
        std::string why;
        const Ped me = game::me();
        if (!game::loadModel(k, 1500) || !vspawn::object(k, game::coords(me), &o, &why)) return;
        parts::made(o.a, o.b, k);
        ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
        ENTITY::ATTACH_ENTITY_TO_ENTITY(o, me, PED::GET_PED_BONE_INDEX(me, 7966), game::vec(0.f, 0.f, 0.f), game::vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
    }
    ~Tool() { if (game::exists(o)) game::deleteEntity(o); }
};
// One movement, facing TO; HALF comes at that share of it. False: you moved off, were hurt, or somebody else is played now: nothing was done.
bool act(const char* dict, const char* clip, float seconds, float speed, const Vector3& to, float share, const std::function<void()>& half) {
    const Ped me = game::me();
    const Vector3 from = game::coords(me);
    if (flat(from, to) > 0.15f) {
        TASK::TASK_TURN_PED_TO_FACE_COORD(me, to, 500);
        for (const double t = util::now(); util::now() - t < 0.45;) WAIT(0);
        ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(to.x - from.x), to.y - from.y));
    }
    const bool there = clips::load(dict, 2500);
    if (there) { clips::How how; how.speed = speed; clips::play(me, dict, clip, how); } else util::log("burglary: %s didn't load", dict);
    const double t0 = util::now(), all = seconds / speed;
    bool done = false, good = true;
    while (util::now() - t0 < all) {
        WAIT(0);
        if (!(me == game::me()) || !ok(me) || flat(game::coords(me), from) > 1.6f) { good = false; break; }
        if (!done && util::now() - t0 > all * share) done = true, half();
        if (there && util::now() - t0 > 0.6 && !clips::playing(me, dict, clip)) break;
    }
    if (good && !done) half();
    if (there && game::exists(me)) clips::stop(me, dict, clip, 0.3f);
    clips::drop(dict);
    return good;
}

// ---- somebody asleep ----
void sleeper(int nr) {  // jobs, in the house
    std::vector<livein::Spot> beds;
    for (const livein::Spot& s : homes::liveSpots(g.id)) if (s.kind == livein::Kind::Bed) beds.push_back(s);
    if (nr != g_nr || beds.empty() || !config::may(config::People)) return util::log("burglary: nobody asleep: %s", beds.empty() ? "no bed" : "no people wanted");
    const livein::Spot bed = beds[g_rng() % beds.size()];
    Ped p;
    std::string why;
    for (int k = 0; k < 4 && !p.valid(); ++k) {
        const uint64_t key = kGrownUps[g_rng() % std::size(kGrownUps)];
        if (game::loadModel(key, 3000) && config::person(key, bed.stand, bed.heading, &p, &why)) parts::made(p.a, p.b, key);
    }
    if (!p.valid()) return util::log("burglary: nobody asleep: %s", why.c_str());
    if (nr != g_nr) return void(game::deleteEntity(p));
    engine::entity::keep(H(p)), engine::ped::ignoreEvents(H(p));
    ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    if (bed.on.valid() && INTERIOR::GET_INTERIOR_FROM_ENTITY(bed.on)) INTERIOR::FORCE_ROOM_FOR_ENTITY(p, INTERIOR::GET_INTERIOR_FROM_ENTITY(bed.on), INTERIOR::GET_ROOM_KEY_FROM_ENTITY(bed.on));
    TASK::TASK_START_SCENARIO_AT_POSITION(p, 0xCFA764BCu, bed.at, bed.heading, -1, FALSE, TRUE, 0, -1.0f, FALSE);  // as whoever lives with you sleeps
    g.sleeper = p, g.sleeps = true;
    util::log("burglary: somebody is asleep at %.1f %.1f %.1f", bed.at.x, bed.at.y, bed.at.z);
}
void wakeUp(const char* why) {
    if (g.seen) return;
    g.seen = true, standing::didHere("burglar");
    const Ped p = g.sleeper, me = game::me();
    util::log("burglary: %s", why);
    if (!g.sleeps || !ok(p)) {
        g.police = util::now() + roll(8, 16);
        return util::notify("Somebody next door heard that. They're calling the police!");
    }
    engine::ped::clearTasks(H(p), true);
    if (chance(30)) {
        engine::ped::fight(H(p), H(me)), g.police = util::now() + 45;
        return util::notify("They're awake, and they're coming for you!");
    }
    TASK::TASK_COWER(p, -1, me, 0);
    g.police = util::now() + roll(12, 22);
    util::notify("They're awake! They're calling the police: get out!");
}

// ---- in and out ----
bool wanted(uint64_t key) { return known(key) != nullptr; }
// Trailers that stand nearly empty in the game: two things at most that anybody would buy (looked through in the game, 2 Jan). Others are remembered once you've been in one.
constexpr const char* kBare[] = {"Hky27inttrl5gfabespoke", "Hky35inttrl5gfabespoke", "Htw1005cinttrl2gfa", "Htw1003inttrl2gfa", "Hid12inttrl5gfabespoke5"};
bool bare(const std::string& id) { return g_ini.get("bare." + id) == "1" || std::any_of(std::begin(kBare), std::end(kBare), [&](const char* b) { return id == b; }); }
void look() {  // jobs: what there is, once the rooms are in the world. Asked again now and then: some things come in late
    const auto list = homes::lying(g.id, wanted);
    int n = 0;
    for (const homes::Lying& l : list) {
        if (std::any_of(g.things.begin(), g.things.end(), [&](const Thing& t) { return t.e == l.e; })) continue;
        g.things.push_back({l.e, known(l.key), l.at, false, game::coords(l.e)}), ++n;
    }
    if (n) util::log("burglary: %d things to take in %s, %zu in all", n, g.id.c_str(), g.things.size());
}
void begin(int nr, bool kicked) {  // jobs: you're standing in it
    g.at = 3, g.since = util::now(), g.mark.off();
    g_ini.set("hit." + g.id, std::to_string(economy::dateNumber())), save();
    crime::warmUp(kicked ? 8 : 5);
    WAIT(600);
    look();
    if (nr != g_nr) return;
    if (g_somebody < 0 ? chance(45) : g_somebody == 1) sleeper(nr);
    if (nr != g_nr) return;
    if (!g.sleeps && g_somebody < 0 && chance(50)) g.home = util::now() + (kicked ? roll(70, 130) : roll(110, 200));
    if (kicked) hush(45), g.said = 1;
    util::notify(kicked ? g.sleeps ? "That was loud, and somebody is asleep in here: not a sound now." : "That was loud, but nobody's home. Be quick." : g.sleeps ? "You're in. Somebody is asleep: walk, don't run." : "You're in, and nobody's home.");
    phone::touch();
}
// The game lets you kick a locked door in by itself (its "Break Open"). Then you've simply walked in: it counts, but everybody heard it.
void kickedIn(double now) {
    static double atDoor = 0;
    static int told = -1;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    if (!g_busy && !teleport::busy() && flat(at, g.h.door) < 3.f && std::fabs(at.z - g.h.door.z) < 2.5f) atDoor = now;
    if (g_busy || now - atDoor > 8 || teleport::busy() || story::on() || PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || !homes::inHouse(g.id)) return;
    if (!dark()) {
        if (std::exchange(told, g_nr) != g_nr) util::notify("By day the whole street is watching. Come back after 9 PM");
        return;
    }
    if (jobs::post("kicked in", [nr = g_nr, busy = parts::held(g_busy)] {
        if (nr == g_nr && g.at == 1) util::log("burglary: the door was kicked in"), begin(nr, true);
    })) atDoor = 0;
}
void breakIn() {
    jobs::post("break in", [nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 1) return;
        const homes::Stranger h = g.h;
        const float out = h.heading;  // your back to the door
        const Vector3 door = game::vec(h.door.x + std::sin(out) * 1.5f, h.door.y - std::cos(out) * 1.5f, h.door.z);
        g.at = 2;
        bool in = false;
        {
            const Tool tool(kDriver);
            const Vector3 me = game::coords(game::me()), at = game::vec(door.x - std::sin(out) * 0.75f, door.y + std::cos(out) * 0.75f, me.z);
            if (flat(me, at) < 2.5f) for (int i = 1; i <= 12; ++i) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(me.x + (at.x - me.x) * i / 12, me.y + (at.y - me.y) * i / 12, me.z), FALSE, FALSE, FALSE, 0.f); WAIT(0); }
            in = act(kLock, "lf_base", 5.0f, 1.f, door, 0.95f, [] {});
        }
        if (nr != g_nr) return;
        if (!in) { g.at = 1; return util::log("burglary: the lock held: you moved"); }
        homes::goInto(h.id);  // (a job of its own, behind this one: so what follows waits its turn behind that one)
        jobs::post("inside", [nr, busy, h] {
        const double t = util::now();
        while (nr == g_nr && util::now() - t < 20 && (!homes::inHouse(h.id) || teleport::busy() || !CAM::IS_SCREEN_FADED_IN())) WAIT(100);
        if (nr != g_nr) return;
        if (!homes::inHouse(h.id)) { g.at = 1; return util::log("burglary: not in the house"); }
        begin(nr, false);
        });
    });
}
void out(bool byDoor) {  // you're outside again
    const int64_t pays = g.worth * kShare / 100 * economy::incomePercent() / 100 / 10 * 10, cash = g.cash * economy::incomePercent() / 100 / 10 * 10;
    util::log("burglary: out%s after %.0f s: %d things worth %lld, the fence pays %lld; %lld in cash%s", byDoor ? "" : " on foot", util::now() - g.since, g.took, (long long)g.worth, (long long)pays, (long long)cash, g.seen ? "; heard" : "");
    const bool seen = g.seen, called = g.police > 0;
    g_ini.set("loot", std::to_string(num("loot") + pays)), save();
    if (g.seen) crime::warmUp(6);
    over("out");
    if (called && !police()) crime::callPolice(1);  // (they were on the phone already)
    const std::string rest = pays > 0 ? dealer::fence() : "";
    const std::string found = cash > 0 ? homes::moneyText(cash) + " in cash" : "";
    if (pays <= 0 && cash <= 0) return util::notify(seen ? "Out, with empty hands" : "Out. You left it as you found it.");
    if (cash > 0) dealer::earn("found", cash, [=](const std::string& where) { util::notify("%s, %s.%s%s", found.c_str(), where.c_str(), rest.empty() ? "" : " ", rest.c_str()); });
    else util::notify("%s", rest.c_str());
}
void leave() {
    if (g.at != 3) return;
    homes::goOutOf(g.id);  // (a job of its own, before this one)
    jobs::post("out of the house", [nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3) return;
        const double t = util::now();
        while (nr == g_nr && util::now() - t < 15 && (homes::inHouse(g.id) || teleport::busy())) WAIT(100);
        if (nr == g_nr && !homes::inHouse(g.id)) out(true);
    });
}

// ---- what's within reach ----
std::string roomLeft() { return util::fmt("bag %d of %d", g.bag, kRoom); }
void take(int i) {
    jobs::post("take it", [i, nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3 || i < 0 || i >= int(g.things.size()) || g.things[size_t(i)].gone) return;
        const Thing t = g.things[size_t(i)];
        const Known& k = *t.what;
        const auto mine = [&] { return nr == g_nr && !g.things[size_t(i)].gone; };
        const auto away = [&] {  // (a few things stand twice in one spot)
            for (Thing& o : g.things) if (!o.gone && o.what == t.what && game::dist(o.at, t.at) < 0.06f) o.gone = true, g_hidden.push_back(o.e), homes::outOfSight(o.e, true);
        };
        if (k.kind == 's') {
            const Tool tool(kDriver);
            if (!act(kSafe, "lf_base", 7.3f, 0.85f, t.at, 0.96f, [&] {
                    if (!mine()) return;
                    g.things[size_t(i)].gone = true, hush(14);
                    const int64_t v = std::clamp<int64_t>(g.h.price / 400, 250, 2600) * roll(60, 140) / 100 / 10 * 10;
                    g.cash += v;
                    util::log("burglary: the safe: %lld", (long long)v);
                    util::notify("The safe: %s", homes::moneyText(v).c_str());
                })) util::log("burglary: the safe stays shut: you moved");
            return;
        }
        if (k.kind == 'd') {
            act(kDrawer, "lf_base", 4.7f, 1.35f, t.at, 0.8f, [&] {
                if (!mine()) return;
                g.things[size_t(i)].gone = true, hush(3);
                const int r = roll(0, 99);
                if (r < 40) return util::notify("Socks and old bills");
                if (r < 75 || g.bag >= kRoom) { const int v = roll(2, 14) * 10; g.cash += v; return util::notify("%s under the socks", homes::moneyText(v).c_str()); }
                static const struct { const char* what; int worth; } small[] = {{"A gold chain", 700}, {"A pair of earrings", 450}, {"A nice watch", 900}, {"An old ring", 550}, {"A silver lighter", 250}};
                const auto& s = small[g_rng() % std::size(small)];
                g.worth += s.worth, ++g.bag, ++g.took;
                util::notify("%s! It goes in the bag (%d of %d)", s.what, g.bag, kRoom);
            });
            return;
        }
        if (k.kind == 't' && g.bag + k.room > kRoom) return util::notify("No room for that: %s", roomLeft().c_str());
        const float up = t.at.z - g.h.floor;
        act(grabClip(std::fmod(std::max(0.f, up), 3.0f), k.kind == 't'), "lf_base", 3.7f, k.room > 2 ? 1.05f : 1.5f, t.at, 0.42f, [&] {
            if (!mine()) return;
            away();
            hush(k.room > 2 ? 9.f : k.room == 2 ? 4.f : 1.f);
            if (k.kind == 'c') { const int64_t v = std::max<int64_t>(10, k.worth * roll(60, 150) / 100 / 5 * 5); g.cash += v; util::log("burglary: %s: %lld", k.name, (long long)v); return util::notify("%s: %s", k.name, homes::moneyText(v).c_str()); }
            if (k.kind == 'g') { const bool had = dealer::found(k.worth); if (!had) g.cash += 30; util::log("burglary: %s: %s", k.name, had ? "in your pocket" : "sold on"); return util::notify(had ? "%s: into your pocket" : "%s: somebody will give you $30 for it", k.name); }
            g.bag += k.room, g.worth += k.worth, ++g.took;
            util::log("burglary: took %s, %d, bag %d", k.name, k.worth, g.bag);
            if (g.bag >= kRoom) util::notify("The bag is full");
        });
    });
}
void house(double now) {  // while you're in it
    const Ped me = game::me();
    static double last = 0, again = 0;
    const float dt = float(std::clamp(now - last, 0.0, 0.5));
    if (const double gap = now - last; gap > 1.0 && now - gap >= g.since) for (double* t : {&g.home, &g.police, &g.since}) if (*t > 0) *t += gap;  // the pause menu, the map: nobody comes home meanwhile
    last = now;
    if (!ok(me)) { crime::warmUp(4); return over("you went down in there"); }
    if (story::on()) return over("a mission began");
    if (!homes::inHouse(g.id)) {
        if (!g.out) g.out = now;
        if (!teleport::busy() && !g_busy && now - g.out > 1.5) out(false);
        return;
    }
    g.out = 0;
    if (now > again) again = now + 6, jobs::post("what else there is", [nr = g_nr] {
        if (nr != g_nr || g.at != 3) return;
        look();
        if (!g.things.empty() || util::now() - g.since < 9 || bare(g.id)) return;
        g_ini.set("bare." + g.id, "1"), save(), phone::touch();  // (v1.31) not offered again
        util::log("burglary: nothing at all in %s", g.id.c_str());
        util::notify("Nothing in here is worth taking: somebody has moved out. Find another house");
    });
    // noise
    if (engine::ped::isShooting(H(me))) g.noise = 100;
    else if (PED::IS_PED_JUMPING(me)) hush(30 * dt);
    else if (TASK::IS_PED_SPRINTING(me)) hush(22 * dt);
    else if (TASK::IS_PED_RUNNING(me)) hush(9 * dt);
    else hush(-1.2f * dt);
    if (!g.seen) {
        if (g.noise >= 100 || (g.sleeps && game::exists(g.sleeper) && !ok(g.sleeper))) wakeUp(g.noise >= 100 ? "too loud" : "you did something to them");
        else if (g.noise > 70 && g.said < 2) g.said = 2, util::notify(g.sleeps ? "They're turning over. Not another sound." : "That was loud. Somebody next door put the light on.");
        else if (g.noise > 35 && g.said < 1) g.said = 1, util::notify("Quiet!");
        else if (g.noise < 20) g.said = 0;
    }
    if (g.home && !g.seen) {
        if (g.home > 0 && now > g.home) g.home = -(now + 30), util::notify("Headlights outside: they're coming home. Half a minute!"), util::log("burglary: they come home");
        else if (g.home < 0 && now > -g.home) g.home = 0, g.seen = true, standing::didHere("burglar"), g.police = now + 1, util::notify("They're at the door, and they've seen you!");
    }
    if (g.police > 0 && now > g.police) g.police = -1, crime::callPolice(2), util::log("burglary: the police are on their way");
}
}  // namespace

bool inside() { return g.at == 3; }
bool move(const char* dict, float seconds, float speed, const Vector3& to, float share, const std::function<void()>& half) { return act(dict, "lf_base", seconds, speed, to, share, half); }
const char* grab(float up, bool bag) { return grabClip(up, bag); }
std::string marked() { return g.at ? g.id : std::string(); }
bool isThem(const Entity& e) { return e.valid() && g.sleeper.a == e.a && g.sleeper.b == e.b; }
int64_t loot() { load(); return num("loot"); }
int64_t sold() { const int64_t v = loot(); g_ini.set("loot", ""), save(), phone::touch(); return v; }
void seized() {
    load();
    if (g.at) over("arrested");
    if (num("loot")) g_ini.set("loot", ""), save();
}
bool there(const Thing& t) { return game::exists(t.e) && ENTITY::IS_ENTITY_VISIBLE(t.e) && game::dist(game::coords(t.e), t.stood) < 0.4f; }  // (the game lets you pocket a wallet by itself, too: F)
std::vector<Offer> offers(const Vector3& me) {
    std::vector<Offer> v;
    if (!g.at || g_busy || story::on()) return v;
    if (g.at == 1) {
        if (flat(me, g.h.door) < 6.f && std::fabs(me.z - g.h.door.z) < 2.5f) v.push_back({game::vec(g.h.door.x, g.h.door.y, me.z), 2.6f, -1, g.h.label, police() ? "Not with the police behind you" : dark() ? "Force the lock" : "Come back after 9 PM"});
        return v;
    }
    if (g.at != 3) return v;
    v.push_back({g.h.in, 1.7f, -2, util::fmt("The way out: %s", roomLeft().c_str()), "Get out"});
    for (size_t i = 0; i < g.things.size(); ++i) {
        const Thing& t = g.things[i];
        if (t.gone || flat(t.at, me) > 2.2f || t.at.z > me.z + 1.5f || t.at.z < me.z - 1.35f) continue;
        if (!there(t) || homes::wallTo(me, t.at)) continue;
        const Known& k = *t.what;
        const std::string label = k.kind == 't' ? util::fmt("%s: %s, %s", k.name, homes::moneyText(k.worth).c_str(), roomLeft().c_str()) : k.name;
        v.push_back({t.at, 2.4f, int(i), label, k.kind == 's' ? "Crack it" : k.kind == 'd' ? "Go through them" : k.kind == 't' && g.bag + k.room > kRoom ? "No room in the bag" : "Take it"});
    }
    return v;
}
void use(int nr) {
    if (g_busy) return;
    if (nr == -2) return leave();
    if (nr >= 0) return take(nr);
    if (g.at != 1) return;
    if (police()) return util::notify("Not with the police behind you: lose them first");
    if (!dark()) return util::notify("People are up. Come back between 9 PM and 5 AM");
    breakIn();
}
void tick(double now) {
    if (!config::part(config::Underworld)) return;
    static double next = 0;
    if (now < next) return;
    next = now + 0.1;
    static bool wasLoading = false;
    if (!parts::settled()) { wasLoading = true; return; }
    if (std::exchange(wasLoading, false)) {  // a save was loaded, or somebody else was played for a while: then the sleeper is still there, and what you took out of sight
        if (g.sleeper.valid() && game::exists(g.sleeper)) { Ped p = g.sleeper; game::deleteEntity(p); }
        g.mark.off(), allBack(), g = Job{}, ++g_nr, g_list.clear();
    }
    if (!g.at) return;
    if (!config::may(config::BreakIns)) {
        if (g.at == 3 && homes::inHouse(g.id)) homes::goOutOf(g.id);  // (v1.29) without a job there is no prompt to leave by
        return over("switched off");
    }
    if (!game::exists(game::me()) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (g.at == 3) return house(now);
    if (g.at == 1) {
        if (g.mark.blip && !engine::blips::exists(g.mark.blip)) g.mark.blip = 0;
        if (!g.mark.blip) g.mark.at(g.h.door, "blip_house", g.h.label, "burg_");
        kickedIn(now);
    }
}

// ---- the phone ----
std::string find() {
    load();
    std::vector<homes::Stranger> all = homes::strangers(game::coords(game::me()), 3500.f);
    std::vector<homes::Stranger> pick;
    all.erase(std::remove_if(all.begin(), all.end(), [](const homes::Stranger& h) { return hitLately(h.id) || bare(h.id) || h.id == g.id || h.id == cleaner::marked(); }), all.end());
    if (all.size() > 18) all.resize(18);  // (nearest first)
    std::shuffle(all.begin(), all.end(), g_rng);
    for (const bool any : {false, true})  // one of every kind first: three trailers in a row are no choice
        for (const homes::Stranger& h : all)
            if (pick.size() < (g.at ? 2u : 3u) && std::none_of(pick.begin(), pick.end(), [&](const homes::Stranger& o) { return o.id == h.id || (!any && o.kind == h.kind); })) pick.push_back(h);
    const Vector3 me = game::coords(game::me());
    std::sort(pick.begin(), pick.end(), [&](const homes::Stranger& a, const homes::Stranger& b) { return flat(a.door, me) < flat(b.door, me); });
    if (g.at) pick.insert(pick.begin(), g.h);  // the one you've picked stays on the page
    g_list = pick, g_listDay = economy::dateNumber(), phone::touch();
    return pick.empty() ? "No house near here is worth it. Try another part of the state" : util::fmt("%zu houses to look at", pick.size());
}
std::string phoneJson() {
    load();
    const Vector3 me = game::coords(game::me());
    std::string o = util::fmt("\"burg\":{\"on\":%s,\"people\":%s,\"dark\":%s,\"room\":%d,\"days\":%d,\"share\":%d,\"loot\":%lld,\"job\":%s,\"in\":%s,\"list\":[", config::may(config::BreakIns) ? "true" : "false", config::may(config::People) ? "true" : "false",
                              dark() ? "true" : "false", kRoom, kDays, kShare, (long long)num("loot"), phone::js(g.at ? g.id : "").c_str(), g.at == 3 ? "true" : "false");
    for (size_t i = 0; i < g_list.size(); ++i) {
        const homes::Stranger& h = g_list[i];
        o += util::fmt("%s[%s,%s,%s,%s,%.0f]", i ? "," : "", phone::js(h.id).c_str(), phone::js(h.label).c_str(), phone::js(h.area).c_str(), phone::js(h.kind).c_str(), flat(me, h.door));
    }
    return o + "]}";
}
std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (!config::may(config::BreakIns)) return "Switched off: see Playing on a Server in the settings";
    if (act == "find") return g.at == 3 ? "Get out of this one first" : find();
    if (act == "go") {
        if (g.at >= 2) return "One at a time";
        if (story::on()) return "Not during a mission";
        for (const homes::Stranger& h : g_list)
            if (h.id == id) {
                if (hitLately(id)) return "Too soon: they've changed the lock";
                if (id == cleaner::marked()) return "That house is off the list";
                if (g.at) over("another house");
                g.id = id, g.h = h, g.at = 1, phone::touch();
                util::log("burglary: %s, %.0f m: door %.1f %.1f %.1f", id.c_str(), flat(h.door, game::coords(game::me())), h.door.x, h.door.y, h.door.z);
                return util::fmt("%s is on the map. %s", h.label.c_str(), dark() ? "It's dark enough" : "Be there between 9 PM and 5 AM");
            }
        return "That house is off the list";
    }
    if (act == "stop") {
        if (g.at == 3) return "Get out of the house first";
        if (!g.at) return "Nothing is going on";
        over("called off");
        return "Called off";
    }
    if (act == "sell") {
        if (num("loot") <= 0) return "You have nothing to sell";
        if (g.at >= 2) return "Get out of the house first";
        return dealer::fence();
    }
    return "Unknown request";
}
std::string lab(const std::string& sub, const std::string& arg) {  // tests: "burg ..."
    load();
    if (sub == "act") { const size_t sp = arg.find(' '); return phoneAct(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    if (sub == "json") return phoneJson();
    if (sub == "any") { g_always = arg != "0"; return g_always ? "any hour will do" : "at night only"; }
    if (sub == "somebody") { g_somebody = arg.empty() ? -1 : atoi(arg.c_str()); return util::fmt("somebody asleep: %d", g_somebody); }
    if (sub == "pick") {  // that house, wherever you are
        for (const homes::Stranger& h : homes::strangers(game::coords(game::me()), 1e9f)) if (h.id == arg) { g_list = {h}; g_ini.set("hit." + arg, ""); return phoneAct("go", arg); }
        return "no such house";
    }
    if (sub == "door") {
        if (!g.at) return "no house picked";
        return jobs::post("a trip", [at = g.h.door, hd = g.h.heading] {
            teleport::Request r;
            r.to = at, r.mode = teleport::Mode::Exact, r.label = "the door", r.heading = true, r.headingRad = hd + 3.14159f, r.remember = false;
            util::log("burglary: %s", teleport::land(r).ok ? "at the door" : "the trip failed");
        }) ? "going" : "busy";
    }
    if (sub == "in") { if (g.at == 1) breakIn(); return g.at ? "the lock" : "no house picked"; }
    if (sub == "count") return util::fmt("%zu in %s", homes::lying(arg, wanted).size(), arg.c_str());  // count ID (tests, v1.31): what there is to take in the home you're in
    if (sub == "walkin") { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), g.h.in, FALSE, FALSE, FALSE, -1.f); return "inside, as if the door had been kicked in"; }  // (tests: from the doorstep)
    if (sub == "list") {
        std::string o;
        for (size_t i = 0; i < g.things.size(); ++i) { const Thing& t = g.things[i]; if (arg.empty() || arg[0] == t.what->kind) o += util::fmt("%zu%c %s %s%s%.1f up; ", i, t.what->kind, t.what->name, t.gone ? "gone " : "", there(t) ? "" : !game::exists(t.e) ? "(no object) " : !ENTITY::IS_ENTITY_VISIBLE(t.e) ? "(unseen) " : "(moved) ", t.at.z - g.h.floor); }
        return util::fmt("%zu: ", g.things.size()) + o;
    }
    if (sub == "by") {  // beside thing N, looking at it
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g.things.size())) return "no such thing";
        const Thing& t = g.things[size_t(i)];
        const Ped me = game::me();
        const Vector3 from = g.h.in;
        const float dx = from.x - t.at.x, dy = from.y - t.at.y, n = std::max(0.1f, std::hypot(dx, dy));
        const float x = t.at.x + dx / n * 0.9f, y = t.at.y + dy / n * 0.9f, floor = homes::floorUnder(game::vec(x, y, t.at.z + 0.4f), g.h.floor);  // (the storey it's on)
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(x, y, floor + 1.0f), FALSE, FALSE, FALSE, -1.f);
        ENTITY::SET_ENTITY_HEADING(me, std::atan2(dx, -dy));
        vh::invoke<void>(0x19A22EB794602C16ull, 0.f, std::clamp(std::atan2(t.at.z - (floor + 1.6f), 0.9f) * 0.6f, -0.7f, 0.4f));  // _CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH
        return util::fmt("beside %s", t.what->name);
    }
    if (sub == "take") { take(atoi(arg.c_str())); return "taking it"; }
    if (sub == "noise") { g.noise = float(atof(arg.c_str())); return util::fmt("noise %.0f", g.noise); }
    if (sub == "home") { g.home = util::now() + atof(arg.c_str()); return "they come home"; }
    if (sub == "leave") { leave(); return "leaving"; }
    if (sub == "loot") { if (!arg.empty()) g_ini.set("loot", arg), save(), phone::touch(); return util::fmt("%lld for the fence", (long long)num("loot")); }
    return util::fmt("at %d %s, %zu things, bag %d, took %d, worth %lld, cash %lld, noise %.0f, %s, %s, hidden %zu, loot %lld", g.at, g.id.c_str(), g.things.size(), g.bag, g.took, (long long)g.worth, (long long)g.cash, g.noise,
                     g.sleeps ? ok(g.sleeper) ? "somebody asleep" : "somebody down" : "nobody", g.seen ? "heard" : "quiet", g_hidden.size(), (long long)num("loot"));
}
}  // namespace burglary
