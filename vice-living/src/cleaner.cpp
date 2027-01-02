// Vice Living - Clean-Up (v1.29), in the Underworld app: somebody had a night nobody should hear about, and the owner is on the way home.
//
// Three houses are on the page, none of them anybody's of ours. Take one, go in by the front door (they left it open), and the clock runs:
// clothes, bottles, litter all over the rooms. Sweep it, pick it up, carry the bags out to the street. What we put there is ours and goes
// away with the job; nothing of the house itself is touched. Clothes, bottles and litter is all it ever is.
//
// What it pays goes by the house, by how much of it you did, and by how well they know you (trust, 0 to 5). It's dirty money. Now and then
// something worth money lies in between: leave it where they'll find it, or pocket it and hope nobody counts.
// cleaner.ini: trust, day (the last day you did one), did.<house>, jobs. config.ini: break_ins, as it's somebody else's house.
#include "cleaner.h"

#include "burglary.h"
#include "clips.h"
#include "config.h"
#include "crime.h"
#include "dealer.h"
#include "engine.h"
#include "mark.h"
#include "parts.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace economy { int dateNumber(); int incomePercent(); }
namespace homes { std::string moneyText(int64_t v); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace phone { std::string js(const std::string& s); void touch(); }

namespace cleaner {
namespace {
constexpr int kDays = 6, kTrust = 5, kBagHolds = 4;  // days until a house comes up again; how well they can know you; spots until a bag is full
constexpr char kFrom[] = "Renata";                    // who sends you there
std::mt19937 g_rng{std::random_device{}()};
int roll(int a, int b) { return a + int(g_rng() % unsigned(std::max(1, b - a + 1))); }
bool chance(int percent) { return roll(0, 99) < percent; }
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
bool ok(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p) && !engine::ped::isDown(H(p)); }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

util::Ini g_ini;
bool g_loaded = false;
std::wstring path() { return worlds::dir() + L"cleaner.ini"; }
void save() { g_ini.save(path(), "Vice Living: Clean-Up in the Underworld app: how well they know you, and where you've been"); }
void load() { if (!g_loaded) g_loaded = true, g_ini.load(path()); }
int64_t num(const std::string& k) { return _atoi64(g_ini.get(k, "0").c_str()); }
int trust() { return int(std::clamp<int64_t>(num("trust"), 0, kTrust)); }
void trustBy(int d) { g_ini.set("trust", std::to_string(std::clamp(trust() + d, 0, kTrust))), save(); }

// What lies about. Models of the game's own, by how you get rid of them.
struct Kind { const char* say; const char* tap; std::vector<const char*> models; int most; };  // MOST: so many of them together
const Kind kSweep = {"Litter all over the floor", "Sweep it up", {"prop_am_rub_litter_01a", "prop_am_rub_litter_02b", "prop_am_rub_litter_03a", "prop_am_rub_litter_04a", "prop_am_rub_litter_event_01a"}, 1};
const Kind kPick[] = {
    {"Clothes", "Pick them up", {"prop_am_clothpile_02a", "prop_am_clothpile_02b", "prop_am_collect_tshirt_cherrypopper_01a", "prop_am_cs_shoe_highheel_01a", "prop_am_cs_oldshoe_01a"}, 2},
    {"Bottles and cans", "Pick them up", {"prop_am_beer_barracho_bottle_01a", "prop_am_beer_benedict_bottle_01a_open", "prop_am_beer_barracho_can_01a_open", "prop_am_beer_dreich_can_02a", "prop_am_beer_duke40_bottle_01a", "prop_am_rub_litter_26a"}, 4},
    {"What's left of the food", "Pick it up", {"prop_am_pizza_box_barrenland_01a", "prop_am_food_bucket_chicken_01a", "prop_am_cup_paper_ecola_01a", "prop_am_cup_paper_01a", "prop_am_rub_litter_14a", "prop_am_rub_litter_36a"}, 4},
};
struct Dear { const char* model; const char* say; int worth; };
constexpr Dear kDear[] = {{"prop_am_excon_watch_crowex_01a", "A Crowex watch", 900}, {"prop_am_jewel_bling_01a", "A gold chain", 700}, {"prop_am_excon_gold_necklace_01a", "A gold necklace", 800}, {"prop_am_excon_watch_novak_01a", "A Novak watch", 600}};
constexpr char kBag[] = "prop_am_binbag_07a";
constexpr int kPalms[] = {7966, 37709};  // right, left: where a bag hangs (tried in the game: the angle is the same for both)

struct Mess { Vector3 at{}; const Kind* kind = nullptr; int dear = -1; bool gone = false; std::vector<Entity> things; };
struct Bag { Vector3 at{}; Entity e; bool taken = false; };
struct Job {
    std::string id;
    homes::Stranger h;
    int at = 0;              // 1: on the map, 2: on your way in, 3: in it, 4: out with bags in your hands
    std::vector<Mess> mess;
    std::vector<Bag> bags;
    int filled = 0, carrying = 0, out = 0;  // spots in the bag that's open; bags in your hands; bags out in the street
    int kept = -1;           // 0: you left the dear thing, 1: you pocketed it
    int said = 0;
    double till = 0, since = 0, away = 0;
    Ped who{};               // you, when you went in
    Mark mark;
} g;
int g_nr = 0;
bool g_busy = false, g_always = false;  // ALWAYS: tests: as many a day as you like
std::vector<homes::Stranger> g_list;
struct Street { std::vector<Entity> bags; Vector3 at{}; double since = 0; } g_street;  // the last job's bags, outside
double g_plenty = 0;                    // tests: so many seconds, whatever the size

bool police() { return PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0; }
bool today() { const int64_t d = num("day"); return !g_always && d && d == economy::dateNumber(); }
bool lately(const std::string& id) { const int64_t d = num("did." + id), t = economy::dateNumber(); return d && d <= t && t - d < kDays; }
int64_t pays(const homes::Stranger& h) { return std::clamp<int64_t>(h.price / 260, 800, 4000) * (100 + 12 * trust()) / 100 * economy::incomePercent() / 100 / 10 * 10; }
int doneSpots() { return int(std::count_if(g.mess.begin(), g.mess.end(), [](const Mess& m) { return m.dear < 0 && m.gone; })); }
int allSpots() { return int(std::count_if(g.mess.begin(), g.mess.end(), [](const Mess& m) { return m.dear < 0; })); }
int bagsIn() { return int(std::count_if(g.bags.begin(), g.bags.end(), [](const Bag& b) { return !b.taken; })); }
bool tidy() { return allSpots() && doneSpots() == allSpots() && !bagsIn() && !g.carrying; }

void wipe() {  // everything we put there
    for (Mess& m : g.mess) for (Entity& e : m.things) if (game::exists(e)) game::deleteEntity(e);
    for (Bag& b : g.bags) if (game::exists(b.e)) game::deleteEntity(b.e);
}
void over(const char* why, bool out = false) {  // OUT: you're still in there: nobody has a prompt to leave a stranger's house without a job, so out you go
    util::log("cleaner: over: %s", why);
    if (out && homes::inHouse(g.id)) homes::goOutOf(g.id);
    g.mark.off(), wipe();
    g = Job{}, ++g_nr, phone::touch();
}
Entity put(const char* model, const Vector3& at, float hd) {  // jobs; on the floor, as it stands on its own
    const uint64_t k = util::modelKey(model);
    Entity o;
    std::string why;
    if (!game::loadModel(k, 1500) || !vspawn::object(k, at, &o, &why)) { util::log("cleaner: no %s: %s", model, why.c_str()); return {}; }
    parts::made(o.a, o.b, k);
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, k, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
    const float low = std::isfinite(mn[2]) && mn[2] < 0.f && mn[2] > -1.f ? -mn[2] : 0.f;
    ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, game::vec(at.x, at.y, at.z + low + 0.005f), FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(o, hd);
    ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
    if (const int in = INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()); in && !INTERIOR::GET_INTERIOR_FROM_ENTITY(o)) {  // (filed under no room it would be seen from some sides only)
        const int there = INTERIOR::GET_INTERIOR_FROM_COLLISION(game::vec(at.x, at.y, at.z + 0.5f));
        INTERIOR::FORCE_ROOM_FOR_ENTITY(o, there ? there : in, INTERIOR::GET_ROOM_KEY_FROM_ENTITY(game::me()));
    }
    return o;
}
void inHand(Entity& e, int hand) {  // a bag you took: it hangs from your hand till you're out
    if (hand >= int(std::size(kPalms)) || !game::exists(e)) { if (game::exists(e)) game::deleteEntity(e); return; }
    const Ped me = game::me();
    ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::ATTACH_ENTITY_TO_ENTITY(e, me, PED::GET_PED_BONE_INDEX(me, kPalms[hand]), game::vec(0.f, 0.f, 0.f), game::vec(0.f, 90.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
}
void streetOff() {
    for (Entity& e : g_street.bags) if (game::exists(e)) game::deleteEntity(e);
    g_street = Street{};
}
void bagsDown() {  // you're out: what you carried stands beside you, and stays till you're gone
    const int n = std::min(g.carrying, 4);
    g.out += g.carrying, g.carrying = 0;
    if (n < 1) return;
    streetOff();
    const Ped me = game::me();
    g_street.at = game::coords(me), g_street.since = util::now();
    jobs::post("the bags in the street", [n, me] {
        if (!ok(me) || me != game::me()) return;
        constexpr float kAt[][2] = {{0.75f, 0.25f}, {-0.75f, 0.2f}, {0.95f, -0.4f}, {-0.95f, -0.4f}};
        for (int i = 0; i < n; ++i) {
            const Vector3 p = game::offset(me, kAt[i][0], kAt[i][1], 0.4f);
            if (const Entity e = put(kBag, game::vec(p.x, p.y, homes::floorUnder(p, p.z - 1.4f)), roll(0, 628) / 100.f); game::exists(e)) g_street.bags.push_back(e);
        }
    });
}
bool laid(Mess& m) {  // jobs; what belongs to it, lying round its middle
    if (m.dear >= 0) { m.things.push_back(put(kDear[m.dear].model, m.at, roll(0, 628) / 100.f)); return game::exists(m.things.back()); }
    std::vector<const char*> from = m.kind->models;
    std::shuffle(from.begin(), from.end(), g_rng);
    const int n = m.kind->most > 1 ? roll(2, m.kind->most) : 1;
    for (int i = 0; i < n; ++i) {
        const float a = (i * 360.f / n + roll(-30, 30)) * 0.01745f, r = n > 1 ? roll(16, 34) / 100.f : 0.f;
        const Vector3 at = game::vec(m.at.x + std::cos(a) * r, m.at.y + std::sin(a) * r, m.at.z);
        if (const Entity e = put(from[size_t(i) % from.size()], at, roll(0, 628) / 100.f); game::exists(e)) m.things.push_back(e);
    }
    return !m.things.empty();
}
void begin(int nr) {  // jobs: you're standing in it
    const std::vector<Vector3> spots = homes::openFloors(g.id, 14);
    if (nr != g_nr) return;
    if (spots.size() < 4) { util::notify("%s: \"Never mind, somebody was there already.\"", kFrom); return over("no room for it in this house", true); }
    g.mess.clear(), g.bags.clear(), g.filled = 0, g.who = game::me();
    const size_t dear = chance(45) && spots.size() > 6 ? size_t(roll(3, int(spots.size()) - 1)) : spots.size();
    for (size_t i = 0; i < spots.size(); ++i) {
        Mess m;
        m.at = spots[i];
        if (i == dear) m.dear = roll(0, int(std::size(kDear)) - 1);
        else m.kind = i % 3 == 0 ? &kSweep : &kPick[size_t(roll(0, int(std::size(kPick)) - 1))];
        if (laid(m)) g.mess.push_back(m);
        if (nr != g_nr) { for (Entity& e : m.things) if (game::exists(e)) game::deleteEntity(e); return; }
    }
    if (allSpots() < 4) { util::notify("%s: \"Never mind, somebody was there already.\"", kFrom); return over("nothing could be put there", true); }
    g.at = 3, g.since = util::now(), g.mark.off();
    const double secs = g_plenty > 0 ? g_plenty : 90.0 + 21.0 * allSpots();
    g.till = g.since + secs;
    g_ini.set("day", std::to_string(economy::dateNumber())), g_ini.set("did." + g.id, std::to_string(economy::dateNumber())), save();
    util::log("cleaner: at work in %s: %d spots%s, %.0f s", g.id.c_str(), allSpots(), dear < spots.size() ? " and something dear" : "", secs);
    util::notify("What a night they had. %d spots to clean, and the owner is here in %d minutes.", allSpots(), int(secs / 60 + 0.5));
    phone::touch();
}
void goIn() {
    jobs::post("clean-up", [nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 1) return;
        g.at = 2;
        const std::string id = g.id;
        homes::goInto(id);  // (a job of its own, behind this one)
        jobs::post("inside", [nr, busy, id] {
            const double t = util::now();
            while (nr == g_nr && util::now() - t < 20 && (!homes::inHouse(id) || teleport::busy() || !CAM::IS_SCREEN_FADED_IN())) WAIT(100);
            if (nr != g_nr) return;
            if (!homes::inHouse(id)) { g.at = 1; return util::log("cleaner: not in the house"); }
            WAIT(400);
            begin(nr);
        });
    });
}
void settle(const char* how) {  // you're done with it, one way or the other
    const int all = allSpots(), did = doneSpots(), left = bagsIn() + g.carrying;
    const double share = all ? double(did) / all - 0.08 * left : 0.0;
    int64_t pay = pays(g.h);
    const bool whole = tidy(), kept = g.kept == 1, found = kept && chance(40), honest = g.kept == 0;
    const double secs = util::now() - g.since;
    util::log("cleaner: %s after %.0f s: %d of %d spots, %d bags left, %s: pays %lld whole", how, secs, did, all, left, kept ? found ? "pocketed, found out" : "pocketed" : honest ? "left it" : "nothing dear seen", (long long)pay);
    over(how);
    if (share < 0.5) {
        trustBy(-1);
        return bank::tell(kFrom, std::string(kFrom) + ": \"You call that clean? Forget the money.\"", "You call that clean? Forget the money.");
    }
    if (!whole) pay = int64_t(pay * share * share);
    if (found) pay = pay * 6 / 10;
    pay = pay / 10 * 10;
    if (whole) trustBy(found ? -1 : 1), g_ini.set("jobs", std::to_string(num("jobs") + 1)), save();
    else if (found) trustBy(-1);
    crime::warmUp(2);
    const std::string say = found ? "Something is missing in there, and you know what. That comes off your money." : !whole ? "Not perfect. Neither is what you get for it." : honest ? "Spotless, and the jewelry is still there. I like that." : "Spotless. As if nobody had been there.";
    bank::tell(kFrom, std::string(kFrom) + ": \"" + say + "\"", say);
    dealer::earn("a clean-up", pay, [pay](const std::string& where) { util::notify("%s, %s", homes::moneyText(pay).c_str(), where.c_str()); });
}

// ---- what you do in there ----
void bagUp(const Vector3& at) {  // jobs: a spot more in the bag; the full one stands where you are
    const int nr = g_nr;
    if (++g.filled < kBagHolds && doneSpots() < allSpots()) return;
    g.filled = 0;
    const Vector3 me = game::coords(game::me());
    Bag b;
    b.at = game::vec(at.x, at.y, homes::floorUnder(game::vec(at.x, at.y, me.z), at.z));
    b.e = put(kBag, b.at, roll(0, 628) / 100.f);
    if (nr != g_nr) { if (game::exists(b.e)) game::deleteEntity(b.e); return; }  // (over while it was being made)
    g.bags.push_back(b);
    if (doneSpots() == allSpots()) util::notify("That was the last of it. Now the bags: out to the street with them.");
    else util::notify("The bag is full: take it out with you later");
}
void clean(int i) {
    jobs::post("clean it", [i, nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3 || i < 0 || i >= int(g.mess.size()) || g.mess[size_t(i)].gone) return;
        const Vector3 at = g.mess[size_t(i)].at;
        const auto gone = [&] {
            if (nr != g_nr || g.mess[size_t(i)].gone) return;
            Mess& m = g.mess[size_t(i)];
            m.gone = true;
            for (Entity& e : m.things) if (game::exists(e)) game::deleteEntity(e);
            m.things.clear();
        };
        bool did = false;
        if (g.mess[size_t(i)].kind == &kSweep) did = homes::chore(false, at, 5.0);
        else did = burglary::move(burglary::grab(0.f, true), 3.7f, 1.35f, at, 0.42f, gone);
        if (nr != g_nr) return;
        if (!did && !g.mess[size_t(i)].gone) return util::log("cleaner: spot %d: you moved off", i);
        gone();
        util::log("cleaner: spot %d done, %d of %d", i, doneSpots(), allSpots());
        bagUp(at);
        phone::touch();
    });
}
void dear(int i, bool keep) {
    jobs::post("something dear", [i, keep, nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3 || i < 0 || i >= int(g.mess.size()) || g.mess[size_t(i)].gone) return;
        const Dear& d = kDear[g.mess[size_t(i)].dear];
        const auto done = [&] {
            if (nr != g_nr || g.mess[size_t(i)].gone) return;
            Mess& m = g.mess[size_t(i)];
            m.gone = true, g.kept = keep ? 1 : 0;
            if (keep) for (Entity& e : m.things) if (game::exists(e)) game::deleteEntity(e);
        };
        if (!keep) { done(); return util::notify("%s: you leave it where they'll find it", d.say); }
        const bool whole = burglary::move(burglary::grab(0.f, false), 3.7f, 1.5f, Vector3(g.mess[size_t(i)].at), 0.42f, done);
        if (nr != g_nr || (!whole && !g.mess[size_t(i)].gone)) return;
        const int64_t v = int64_t(d.worth) * roll(70, 130) / 100 * economy::incomePercent() / 100 / 10 * 10;
        util::log("cleaner: pocketed %s: %lld", d.say, (long long)v);
        dealer::earn("pocketed", v, [v, say = std::string(d.say)](const std::string& where) { util::notify("%s: %s, %s. Hope nobody counts.", say.c_str(), homes::moneyText(v).c_str(), where.c_str()); });
    });
}
void takeBag(int i) {
    jobs::post("the bag", [i, nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3 || i < 0 || i >= int(g.bags.size()) || g.bags[size_t(i)].taken) return;
        const auto done = [&] {
            if (nr != g_nr || g.bags[size_t(i)].taken) return;
            g.bags[size_t(i)].taken = true, ++g.carrying;
            inHand(g.bags[size_t(i)].e, g.carrying - 1);
        };
        const bool whole = burglary::move(burglary::grab(0.f, true), 3.7f, 1.6f, Vector3(g.bags[size_t(i)].at), 0.42f, done);
        if (nr != g_nr || (!whole && !g.bags[size_t(i)].taken)) return;
        util::log("cleaner: bag %d in your hands, %d left", i, bagsIn());
        util::notify(bagsIn() ? "%d in your hands, %d to go" : doneSpots() == allSpots() ? "All of them. Out by the door." : "All of them, so far", g.carrying, bagsIn());
    });
}
void goOut() {
    if (g.at != 3) return;
    homes::goOutOf(g.id);  // (a job of its own, before this one)
    jobs::post("out of the house", [nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || g.at != 3) return;
        const double t = util::now();
        while (nr == g_nr && util::now() - t < 15 && (homes::inHouse(g.id) || teleport::busy())) WAIT(100);
        if (nr != g_nr || homes::inHouse(g.id)) return;
        bagsDown();
        settle("out by the door");
    });
}
void work(double now) {  // while you're in it
    const Ped me = game::me();
    if (!ok(me)) return over("you went down in there");
    if (story::on()) return over("a mission began");
    if (me != g.who) return over("you're somebody else now");
    if (PLAYER::IS_PLAYER_BEING_ARRESTED(me, TRUE)) return;  // (seized() follows)
    if (!homes::inHouse(g.id)) {
        if (!g.away) g.away = now;
        if (!teleport::busy() && !g_busy && now - g.away > 1.5) bagsDown(), settle("out on foot");
        return;
    }
    g.away = 0;
    const double left = g.till - now;
    if (left < 60 && g.said < 1 && left > 0) g.said = 1, util::notify("One minute left");
    if (left <= 0 && g.said < 2) g.said = 2, util::notify("A car stops outside: that's the owner. Out, now!"), util::log("cleaner: the owner is there");
    if (left < -25) {
        util::notify("The owner is at the door, and has never seen you before");
        trustBy(-1), over("caught by the owner", true);
        crime::warmUp(4), crime::callPolice(1);
    }
}
}  // namespace

bool inside() { return g.at == 3; }
std::string marked() { return g.at ? g.id : std::string(); }
void seized() { load(); if (g.at) over("arrested"); }
std::vector<Offer> offers(const Vector3& me) {
    std::vector<Offer> v;
    if (!g.at || g_busy || story::on()) return v;
    if (g.at == 1) {
        if (flat(me, g.h.door) < 6.f && std::fabs(me.z - g.h.door.z) < 2.5f) v.push_back({game::vec(g.h.door.x, g.h.door.y, me.z), 2.6f, -1, g.h.label, police() ? "Not with the police behind you" : "Go in and clean up", ""});
        return v;
    }
    if (g.at != 3) return v;
    const int left = allSpots() - doneSpots();
    v.push_back({g.h.in, 1.7f, -2, left ? util::fmt("The way out: %d of %d done", doneSpots(), allSpots()) : bagsIn() ? util::fmt("The way out: %d bag%s still in here", bagsIn(), bagsIn() == 1 ? "" : "s") : std::string("The way out: all clean"),
                 left || bagsIn() ? "Leave it like this" : "Get out", ""});
    for (size_t i = 0; i < g.mess.size(); ++i) {
        const Mess& m = g.mess[i];
        if (m.gone || flat(m.at, me) > 2.4f || std::fabs(m.at.z + 1.f - me.z) > 1.2f) continue;
        if (m.dear >= 0) v.push_back({m.at, 2.4f, int(i), kDear[m.dear].say, "Leave it for them to find", "Pocket it"});
        else v.push_back({m.at, 2.4f, int(i), m.kind->say, m.kind->tap, ""});
    }
    for (size_t i = 0; i < g.bags.size(); ++i)
        if (const Bag& b = g.bags[i]; !b.taken && flat(b.at, me) < 2.4f && std::fabs(b.at.z + 1.f - me.z) < 1.2f) v.push_back({b.at, 2.4f, 1000 + int(i), "A full bag", "Take it with you", ""});
    return v;
}
void use(int nr, bool hold) {
    if (g_busy) return;
    if (nr == -2) return goOut();
    if (nr >= 1000) return takeBag(nr - 1000);
    if (nr >= 0) {
        if (nr >= int(g.mess.size())) return;
        return g.mess[size_t(nr)].dear >= 0 ? dear(nr, hold) : clean(nr);
    }
    if (g.at != 1) return;
    if (police()) return util::notify("Not with the police behind you: lose them first");
    if (burglary::inside()) return;
    goIn();
}
void tick(double now) {
    if (!config::part(config::Underworld)) return;
    static double next = 0;
    if (now < next) return;
    next = now + 0.1;
    static double last = 0;
    if (const double gap = now - std::exchange(last, now); gap > 1.0 && gap < 1e6) g.till += gap, g.since += gap, g.away = 0;  // the pause menu, the map: their clock stands still too
    static bool wasLoading = false;
    if (!parts::settled()) { wasLoading = true; return; }
    if (std::exchange(wasLoading, false)) { g.mark.off(), wipe(), streetOff(), g = Job{}, ++g_nr, g_list.clear(); }
    if (g_street.since && now - g_street.since > 20 && game::exists(game::me()) && (now - g_street.since > 600 || flat(game::coords(game::me()), g_street.at) > 60.f)) streetOff();
    if (!g.at) return;
    if (!config::may(config::BreakIns)) return over("switched off", true);
    if (!game::exists(game::me()) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (g.at == 3) return work(now);
    if (g.at == 1) {
        if (g.mark.blip && !engine::blips::exists(g.mark.blip)) g.mark.blip = 0;
        if (!g.mark.blip) g.mark.at(g.h.door, "bottle", g.h.label, "clean_");
    }
}

// ---- the phone ----
std::string find() {
    load();
    std::vector<homes::Stranger> all = homes::strangers(game::coords(game::me()), 4000.f), pick;
    all.erase(std::remove_if(all.begin(), all.end(), [](const homes::Stranger& h) { return lately(h.id) || h.id == g.id || h.id == burglary::marked(); }), all.end());
    if (all.size() > 18) all.resize(18);  // (nearest first)
    std::shuffle(all.begin(), all.end(), g_rng);
    for (const bool any : {false, true})
        for (const homes::Stranger& h : all)
            if (pick.size() < (g.at ? 2u : 3u) && std::none_of(pick.begin(), pick.end(), [&](const homes::Stranger& o) { return o.id == h.id || (!any && o.kind == h.kind); })) pick.push_back(h);
    const Vector3 me = game::coords(game::me());
    std::sort(pick.begin(), pick.end(), [&](const homes::Stranger& a, const homes::Stranger& b) { return flat(a.door, me) < flat(b.door, me); });
    if (g.at) pick.insert(pick.begin(), g.h);  // the one you've taken stays on the page
    g_list = pick, phone::touch();
    return pick.empty() ? "Nothing near here. Try another part of the state" : util::fmt("%zu places need it", pick.size());
}
std::string phoneJson() {
    load();
    const Vector3 me = game::coords(game::me());
    std::string o = util::fmt("\"clean\":{\"on\":%s,\"trust\":%d,\"most\":%d,\"jobs\":%lld,\"today\":%s,\"job\":%s,\"in\":%s,\"done\":%d,\"all\":%d,\"list\":[", config::may(config::BreakIns) ? "true" : "false", trust(), kTrust, (long long)num("jobs"),
                              today() ? "true" : "false", phone::js(g.at ? g.id : "").c_str(), g.at == 3 ? "true" : "false", doneSpots(), allSpots());
    for (size_t i = 0; i < g_list.size(); ++i) {
        const homes::Stranger& h = g_list[i];
        o += util::fmt("%s[%s,%s,%s,%s,%.0f,%lld]", i ? "," : "", phone::js(h.id).c_str(), phone::js(h.label).c_str(), phone::js(h.area).c_str(), phone::js(h.kind).c_str(), flat(me, h.door), (long long)pays(h));
    }
    return o + "]}";
}
std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (!config::may(config::BreakIns)) return "Switched off: see Playing on a Server in the settings";
    if (act == "find") return g.at == 3 ? "Finish this one first" : find();
    if (act == "go") {
        if (g.at >= 2) return "One at a time";
        if (story::on()) return "Not during a mission";
        if (today()) return "One a day: people would talk";
        for (const homes::Stranger& h : g_list)
            if (h.id == id) {
                if (lately(id)) return "You were there not long ago";
                if (id == burglary::marked()) return "That house is off the list";
                if (g.at) over("another house");
                g.id = id, g.h = h, g.at = 1, phone::touch();
                util::log("cleaner: %s, %.0f m, pays %lld", id.c_str(), flat(h.door, game::coords(game::me())), (long long)pays(h));
                return util::fmt("%s is on the map. The door is open", h.label.c_str());
            }
        return "That house is off the list";
    }
    if (act == "stop") {
        if (g.at >= 2) return "Get out of the house first";
        if (!g.at) return "Nothing is going on";
        over("called off");
        return "Called off";
    }
    return "Unknown request";
}
std::string lab(const std::string& sub, const std::string& arg) {  // tests: "clean ..."
    load();
    if (sub == "act") { const size_t sp = arg.find(' '); return phoneAct(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    if (sub == "json") return phoneJson();
    if (sub == "any") { g_always = arg != "0"; return g_always ? "as many a day as you like" : "one a day"; }
    if (sub == "secs") { g_plenty = atof(arg.c_str()); return util::fmt("%.0f s for a house", g_plenty); }
    if (sub == "left") { g.till = util::now() + atof(arg.c_str()); return "the clock is set"; }
    if (sub == "trust") { if (!arg.empty()) g_ini.set("trust", arg), save(), phone::touch(); return util::fmt("trust %d", trust()); }
    if (sub == "pick") {
        for (const homes::Stranger& h : homes::strangers(game::coords(game::me()), 1e9f)) if (h.id == arg) { g_list = {h}; g_ini.set("did." + arg, ""); return phoneAct("go", arg); }
        return "no such house";
    }
    if (sub == "door") {
        if (!g.at) return "no house picked";
        return jobs::post("a trip", [at = g.h.door, hd = g.h.heading] {
            teleport::Request r;
            r.to = at, r.mode = teleport::Mode::Exact, r.label = "the door", r.heading = true, r.headingRad = hd + 3.14159f, r.remember = false;
            util::log("cleaner: %s", teleport::land(r).ok ? "at the door" : "the trip failed");
        }) ? "going" : "busy";
    }
    if (sub == "in") { if (g.at == 1) goIn(); return g.at ? "in" : "no house picked"; }
    if (sub == "list") {
        std::string o;
        for (size_t i = 0; i < g.mess.size(); ++i) o += util::fmt("%zu %s%s %.1f %.1f %.1f x%zu; ", i, g.mess[i].dear >= 0 ? kDear[g.mess[i].dear].say : g.mess[i].kind->say, g.mess[i].gone ? " (gone)" : "", g.mess[i].at.x, g.mess[i].at.y, g.mess[i].at.z, g.mess[i].things.size());
        return o;
    }
    if (sub == "by") {  // beside spot N (1000+: a bag), looking at it
        const int i = atoi(arg.c_str());
        if (i < 0 || (i < 1000 ? i >= int(g.mess.size()) : i - 1000 >= int(g.bags.size()))) return "no such spot";
        const Vector3 at = i < 1000 ? g.mess[size_t(i)].at : g.bags[size_t(i - 1000)].at;
        const Ped me = game::me();
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(at.x + 0.7f, at.y, at.z + 1.0f), FALSE, FALSE, FALSE, -1.f);
        ENTITY::SET_ENTITY_HEADING(me, 1.5708f);
        vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.5f);  // _CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH
        return "beside it";
    }
    if (sub == "do") { use(atoi(arg.c_str()), arg.find('h') != std::string::npos); return "on it"; }
    if (sub == "leave") { goOut(); return "leaving"; }
    if (sub == "drop") { over("lab"); return "the job is gone, and you're where you are"; }
    return util::fmt("at %d %s, %d of %d spots, %zu bags (%d in there, %d in your hands), kept %d, %.0f s left, trust %d, jobs %lld", g.at, g.id.c_str(), doneSpots(), allSpots(), g.bags.size(), bagsIn(), g.carrying, g.kept, g.at == 3 ? g.till - util::now() : 0.0,
                     trust(), (long long)num("jobs"));
}
}  // namespace cleaner
