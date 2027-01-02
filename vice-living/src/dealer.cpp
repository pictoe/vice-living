// Vice Living - the dealer career (v1.28), in the Underworld app: from a corner with ten bags to a city that works for you.
//
//   Corner   ten bags from Tyrone's man. "Work this corner", and people of the street come over with an offer: take it, or ask for more.
//            Somebody who pays far too well may be a cop. A corner has had enough after eight, and with police around nobody comes.
//   Runner   a package and three stops against the clock. Now and then one is a trap.
//   Crew     corners you worked can have somebody of yours: they sell every night what you bring them. Now and then a gang leans on them.
//   Supplier   a big sale after dark: a duffel bag, three people, and one time in four it's an ambush.
//   Kingpin   twice as many corners, twice the sales, and shipments that fill them all.
//
//   Dirty money   what crime brings in is dirty first. Your shops clean some of it every night, a contact cleans it at once for a quarter.
//                 It can always be spent on what the Underworld sells.
//
// Only grown-ups of the street are ever asked over (adults.inc), never a player, a story character or somebody on a mission.
// The handing over is the game's own movement for giving somebody a small thing (his scene with Tyrone has a buyer on a couch).
// dealer.ini: step, n.<what>, bag.<goods>, own.<n> (a corner of yours), shipped, held (paid for or in the bag, until the meeting is over) and held.from, dirty, push, owed; "fresh.<key>": the same for a career from nothing, forgotten when it ends
#include "dealer.h"
#include "standing.h"

#include "burglary.h"
#include "clips.h"
#include "config.h"
#include "skies.h"
#include "crime.h"
#include "doors.h"
#include "engine.h"
#include "mark.h"
#include "owed.h"
#include "parts.h"
#include "story.h"
#include "voices.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace economy { int dateNumber(); int incomePercent(); bool freshOn(); }
namespace homes { std::string cantAfford(int64_t price); bool charge(int64_t price, std::string* how); std::string homeHereId(); bool between(const Vector3& a, const Vector3& b); }
namespace biz { int64_t washes(int* places); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace phone { std::string js(const std::string& s); }

namespace dealer {
namespace {
constexpr uint64_t kGrownUps[] = {
#include "adults.inc"
};
bool grownUp(uint64_t key) { return std::binary_search(std::begin(kGrownUps), std::end(kGrownUps), key); }

struct Good { const char *id, *name, *one; int64_t buy, street; int step; };
constexpr Good kGoods[] = {{"weed", "Weed", "a bag of weed", 25, 60, 1}, {"pills", "Pills", "some pills", 45, 105, 2}, {"coke", "Coke", "a gram of coke", 90, 200, 3}};
constexpr int kKinds = int(std::size(kGoods)), kPocket = 40, kCornerFull = 8, kStops = 3;
struct Step { const char *name, *what, *key; int goal; };
constexpr Step kSteps[] = {{"The Corner", "bags sold", "sold", 12}, {"The Runner", "packages delivered", "runs", 3}, {"The Crew", "bags sold by your people", "crew", 60}, {"The Supplier", "big sales", "big", 3}, {"The Kingpin", "", "", 0}};

util::Ini g_ini;
bool g_loaded = false;
std::mt19937 g_rng{GetTickCount() ^ 0xDEA1u};
std::wstring path() { return worlds::dir() + L"dealer.ini"; }
void save() { g_ini.save(path(), "Vice Living: the dealer career and dirty money"); }
Owed g_owed{g_ini, save};
void load() { if (!g_loaded) g_loaded = true, g_ini.load(path()); }
std::string K(const std::string& k) { return economy::freshOn() ? "fresh." + k : k; }
int64_t num(const std::string& k) { return _atoi64(g_ini.get(K(k), "0").c_str()); }
void put(const std::string& k, int64_t v) { g_ini.set(K(k), v ? std::to_string(v) : ""); }
int step() { return std::clamp(int(num("step")), 1, int(std::size(kSteps))); }
int bags(int g) { return int(num(std::string("bag.") + kGoods[g].id)); }
void setBags(int g, int n) { put(std::string("bag.") + kGoods[g].id, std::max(0, n)); }
int allBags() { int n = 0; for (int g = 0; g < kKinds; ++g) n += bags(g); return n; }
int64_t rate(int64_t v) { return std::max<int64_t>(5, v * economy::incomePercent() / 100 / 5 * 5); }

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
bool chance(int percent) { return int(g_rng() % 100) < percent; }
bool police() { return PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0; }
bool ok(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p) && !engine::ped::isDown(H(p)); }

void did(const char* key, int n = 1) {  // N more of it: maybe a step up
    put(std::string("n.") + key, num(std::string("n.") + key) + n);
    const Step& s = kSteps[step() - 1];
    if (s.goal && num(std::string("n.") + s.key) >= s.goal) {
        put("step", step() + 1);
        util::log("dealer: step %d now", step());
        util::notify("You're moving up: %s. See Dealing in the Underworld app.", kSteps[step() - 1].name);
    }
    save(), phone::touch();
}

// ---- handing something over ----
struct Pose { float dist = 1.0f, side = 0.f, lead = 0.35f, out = 0.75f, over = 1.3f, gone = 2.2f; } g_pose;  // LEAD: the one who takes begins that much earlier (lab: deal pose DIST SIDE LEAD OUT OVER GONE)
#define HANDOVER "gameplay@interaction_ped@handover@sml_item_generic@hand@"
const char *kGive = HANDOVER "give@partial@stand@pocket@rh", *kTake = HANDOVER "receive@partial@stand@from_stand@hold_rh_mid@rh";
constexpr char kClip[] = "front_0", kGiveBig[] = "gameplay@interaction_ped@handover@med_duffle@hand@give@partial@stand@hold@rh", kTakeBig[] = "gameplay@interaction_ped@handover@med_duffle@hand@receive@partial@stand@hold@rh";
constexpr char kDuffel[] = "prop_am_con_bag_player_duffle_01a";
constexpr int kPalm = 7966;
Entity inHand(const char* model, const Ped& who) {  // out of sight until it's out of the pocket
    const uint64_t k = util::modelKey(model);
    Entity o;
    std::string why;
    if (!game::loadModel(k, 1500) || !config::may(config::People) || !vspawn::object(k, game::coords(who), &o, &why)) return {};
    parts::made(o.a, o.b, k);
    ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE), ENTITY::SET_ENTITY_VISIBLE(o, FALSE);
    return o;
}
void intoHand(const Entity& o, const Ped& who) {
    if (!game::exists(o) || !game::exists(who)) return;
    ENTITY::ATTACH_ENTITY_TO_ENTITY(o, who, PED::GET_PED_BONE_INDEX(who, kPalm), game::vec(0.f, 0.f, 0.f), game::vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
    ENTITY::SET_ENTITY_VISIBLE(o, TRUE);
}
// A bag somebody got from you: at their feet while they count the money, and away with them when they go.
struct Carried { Ped who; Entity o; double until = 0; };
std::vector<Carried> g_carried;
void setDown(const Entity& o, const Ped& who) {
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, game::modelOf(o), reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
    const float low = std::isfinite(mn[2]) && mn[2] < 0.f && mn[2] > -1.f ? -mn[2] : 0.f;
    const Vector3 at = game::offset(who, 0.45f, 0.12f, 0.f);
    ENTITY::DETACH_ENTITY(o, TRUE, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, game::vec(at.x, at.y, homes::floorUnder(at, at.z - 1.0f) + low), FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(o, game::heading(who));
    ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
}
void carriedTick(double now) {
    for (size_t i = 0; i < g_carried.size();) {
        const Carried& k = g_carried[i];
        const bool here = game::exists(k.who) && game::exists(k.o);
        if (here && ok(k.who) && now < k.until) { ++i; continue; }
        if (game::exists(k.o)) { Entity o = k.o; game::deleteEntity(o); }
        g_carried.erase(g_carried.begin() + long(i));
    }
}
// The game's own movements for giving somebody a small thing, for any two people. What A gives B (and then B gives A), each with the thing in the
// hand; HALF: once the first thing has changed hands. Jobs only. Where there's no room for it, it's done without.
void handOver(const Ped& a, const Ped& b, const char* first, const char* back, const std::function<void()>& half) {
    const Ped me = game::me(), who = a == me ? b : a;
    const auto both = [&] { return me == game::me() && ok(me) && ok(who) && !game::vehicle().valid(); };
    const auto plain = [&](const char* why) { util::log("dealer: handed over without the movement: %s", why); clips::drop(kGive), clips::drop(kTake); half(); };
    if (!both()) return plain("one of you is gone");
    const auto big = [](const char* what) { return what && strstr(what, "duffle"); };
    if (!clips::load(kGive, 2500) || !clips::load(kTake, 1500)) return plain("it didn't load");
    if ((big(first) || big(back)) && (!clips::load(kGiveBig, 2500) || !clips::load(kTakeBig, 1500))) return plain("the bag's didn't load");
    struct Bag { Entity o; ~Bag() { if (game::exists(o)) game::deleteEntity(o); } } bag;
    if (big(first)) bag.o = inHand(first, a), intoHand(bag.o, a);  // it's no pocket thing: in the hand from the start
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(me, who, 800, 0.f, 0.f, 0.f), TASK::TASK_TURN_PED_TO_FACE_ENTITY(who, me, 800, 0.f, 0.f, 0.f);
    for (const double t = util::now(); both() && util::now() - t < 0.7;) WAIT(50);
    if (!both()) return plain("one of you is gone");
    const Vector3 p = game::coords(me), q = game::coords(who);
    if (flat(p, q) > 3.2f || flat(p, q) < 0.1f || std::fabs(p.z - q.z) > 0.5f) return plain("too far apart, or a step between you");
    if (homes::between(p, q)) return plain("something is between you");
    const float hd = std::atan2(-(q.x - p.x), q.y - p.y), fx = -std::sin(hd), fy = std::cos(hd);
    TASK::CLEAR_PED_TASKS(who, TRUE, FALSE);
    ENTITY::SET_ENTITY_HEADING(me, hd);
    // a short slide to the right distance, not a jump
    const Vector3 to = game::vec(p.x + fx * g_pose.dist + fy * g_pose.side, p.y + fy * g_pose.dist - fx * g_pose.side, q.z);
    for (int i = 1; i <= 8 && both(); ++i) {
        const float k = float(i) / 8.f;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(who, game::vec(q.x + (to.x - q.x) * k, q.y + (to.y - q.y) * k, q.z), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(who, hd + 3.14159f);
        WAIT(0);
    }
    bool told = false;
    const double began = util::now();
    for (int leg = 0; leg < 2 && both(); ++leg) {
        const char* const what = leg ? back : first;
        if (!what || !*what) continue;
        const Ped giver = leg ? b : a, taker = leg ? a : b;
        const char *const give = big(what) ? kGiveBig : kGive, *const take = big(what) ? kTakeBig : kTake;
        const bool bagged = !leg && game::exists(bag.o);
        Entity thing = bagged ? bag.o : inHand(what, giver);
        if (big(what) && !bagged) intoHand(thing, giver);
        clips::play(taker, take, kClip);
        int at = -1;
        for (const double t = util::now() + g_pose.lead; both() && util::now() - t < 2.75;) {
            const double s = util::now() - t;
            if (at < 0 && s >= 0) at = 0, clips::play(giver, give, kClip);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, who, TRUE);
            if (at == 0 && s > g_pose.out) at = 1, intoHand(thing, giver);
            if (at == 1 && s > g_pose.over) {
                at = 2, intoHand(thing, taker);
                if (!told) told = true, half();
            }
            if (at == 2 && s > g_pose.gone) { at = 3; if (bagged && taker == who) setDown(thing, who); else game::deleteEntity(thing); }
            if (s > 0.5 && !clips::playing(me, me == giver ? give : take, kClip)) break;
            WAIT(0);
        }
        if (bagged && taker == who && at >= 2) { if (at == 2) setDown(thing, who); }  // (not gone: they take it along)
        else if (game::exists(thing)) game::deleteEntity(thing);
    }
    if (game::exists(bag.o) && ok(who) && b == who) {
        ENTITY::FREEZE_ENTITY_POSITION(bag.o, FALSE), intoHand(bag.o, who);
        g_carried.push_back({who, bag.o, util::now() + 60}), bag.o = Entity{};
    }
    if (!told) half();
    util::log("dealer: handed over in %.1f s", util::now() - began);
    for (const Ped& e : {me, who}) if (game::exists(e)) clips::stop(e, kGive, kClip, 0.3f), clips::stop(e, kTake, kClip, 0.3f);
    clips::drop(kGive), clips::drop(kTake);
    if (big(first) || big(back)) clips::drop(kGiveBig), clips::drop(kTakeBig);
}
constexpr char kMoney[] = "prop_am_com_cash_clip_pocket_01a", kMoneyBag[] = "prop_am_com_cash_bundle_bagged_01a";
const char* bagOf(int good) { static const char* const k[] = {"prop_am_com_drugs_weed_bagged_01a", "prop_am_com_drugs_molly_bag_small_01a", "prop_am_com_drugs_coke_bagged_01a"}; return k[size_t(good) % 3]; }

// ---- the corner ----
struct Customer { Ped p{}; int at = 0; double since = 0, asked = 0; int good = 0; int64_t pays = 0; bool nosy = false, more = false; } g_c;  // at: 1 on their way, 2 with you, 3 handing over
struct Corner { bool on = false; Vector3 at{}; std::string area; int sold = 0; int64_t made = 0; double next = 0, told = 0; } g_corner;
struct Spent { Vector3 at{}; int sold = 0, date = 0; };  // corners that had their share today
std::vector<Spent> g_spent;
std::vector<Ped> g_served;  // the last ones: not asked again
bool g_dealing = false;

void streetAgain(const Ped& p) {  // back to what they were doing
    if (!game::exists(p)) return;
    if (ok(p)) engine::ped::clearTasks(H(p), false), TASK::TASK_WANDER_STANDARD(p, 0.f, 0);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
    Entity ref = p;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void customerGoes() { if (g_c.p.valid()) streetAgain(g_c.p); g_c = Customer{}; }
Spent& spentHere(const Vector3& at) {
    const int today = economy::dateNumber();
    g_spent.erase(std::remove_if(g_spent.begin(), g_spent.end(), [&](const Spent& s) { return s.date != today; }), g_spent.end());
    for (Spent& s : g_spent) if (flat(s.at, at) < 110.f) return s;
    g_spent.push_back({at, 0, today});
    return g_spent.back();
}
void closeCorner(const char* why, bool tell = true) {
    if (!g_corner.on) return;
    util::log("dealer: the corner in %s is over (%s): %d sold, %lld", g_corner.area.c_str(), why, g_corner.sold, (long long)g_corner.made);
    if (g_c.at < 3) customerGoes();
    if (tell && *why) util::notify(g_corner.sold ? "%s %d sold, %s made." : "%s", why, g_corner.sold, homes::moneyText(g_corner.made).c_str());
    g_corner = Corner{}, phone::touch();
}
// Somebody of the street who could come over: a grown-up on foot, minding their own business. The game's own list of everybody says who is
// where; a handle is only made for the one or two that are asked. WHO: why the others aren't (tests)
Ped somebody(const Vector3& me, bool* cops, std::string* who = nullptr) {
    for (const Ped& p : game::nearbyPeds(50.f, 40))
        if (game::exists(p) && ok(p) && !engine::ped::isPlayer(H(p)) && engine::ped::side(H(p)) == util::joaat("cop")) *cops = true;
    std::vector<doors::PoolVeh> can;
    int all = 0, away = 0, model = 0;
    for (const doors::PoolVeh& v : doors::poolPeds()) {
        const float d = flat(v.at, me);
        ++all;
        if (d < 6.f || d > 48.f || std::fabs(v.at.z - me.z) > 3.f) { ++away; continue; }
        if (!grownUp(v.model)) { ++model; if (who && who->size() < 300) *who += util::fmt(" %016llx", (unsigned long long)v.model); continue; }
        can.push_back(v);
    }
    if (who) *who = util::fmt("%d people, %d too far or too near, %d not of the street, %zu could be asked;", all, away, model, can.size()) + *who;
    std::shuffle(can.begin(), can.end(), g_rng);
    int tries = 0;
    Entity second;
    for (const doors::PoolVeh& v : can) {
        if (++tries > 6) break;
        const Entity p = doors::handleOfPed(v);
        const char* no = !p.valid() || !game::exists(p) ? "no handle" : p == game::me() || p == game::basePed() || engine::ped::isPlayer(H(p)) ? "a player" : !ok(p) ? "down" :
                         game::spawnedByKerosene(p) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(p) ? "somebody's" : engine::ped::inAnyVehicle(H(p)) ? "in a car" : engine::ped::isFleeing(H(p)) || engine::ped::isRagdoll(H(p)) ? "running" :
                         std::any_of(g_served.begin(), g_served.end(), [&](const Ped& q) { return q == p; }) ? "had theirs" : nullptr;
        const bool behind = !no && homes::between(me, game::coords(p));  // a fence, a wall: only when nobody else is around
        if (who) *who += util::fmt(" [%.0f m %s]", flat(v.at, me), no ? no : behind ? "behind something" : "yes");
        if (!no && !behind) return p;
        if (!no && !second.valid()) second = p;
    }
    return second;
}
void offerOf(Customer& c) {
    std::vector<int> have;
    for (int g = 0; g < kKinds; ++g) for (int k = 0; k < std::min(bags(g), 4); ++k) have.push_back(g);
    c.good = have.empty() ? 0 : have[g_rng() % have.size()];
    const int hour = CLOCK::GET_CLOCK_HOURS();
    int per = 78 + int(g_rng() % 50);
    if (hour >= 21 || hour < 5) per = per * 120 / 100;
    c.nosy = chance(9);
    if (c.nosy) per = 165 + int(g_rng() % 40);  // far too much for a bag: a cop, or somebody with more money than sense
    c.pays = rate(kGoods[c.good].street * per / 100);
}
void cornerTick(double now) {
    if (!g_corner.on) return;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    if (g_c.at == 3 || g_dealing) return;
    if (!ok(me)) return closeCorner("You went down.");
    if (!config::may(config::People)) return closeCorner("This needs people on the street: switched off in the settings");
    if (story::on()) return closeCorner("", false);
    if (police()) return closeCorner("The police are after you: nobody buys now.");
    if (game::vehicle().valid() || flat(at, g_corner.at) > 45.f) return closeCorner("You left your corner.");
    if (!allBags()) return closeCorner("That was your last bag.");
    if (g_c.at == 0) {
        if (now < g_corner.next || PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) return;
        g_corner.next = now + 3;
        if (skies::wet() && chance(55)) {  // (v1.28) nobody likes to stand in the rain
            g_corner.next = now + 9;
            if (now > g_corner.told) g_corner.told = now + 90, util::notify("It's raining: fewer people stop");
            return;
        }
        Spent& s = spentHere(g_corner.at);
        if (s.sold >= kCornerFull) return closeCorner("Everybody around here has theirs. Try another corner.");
        bool cops = false;
        const Ped p = somebody(at, &cops);
        if (cops || !p.valid()) {
            if (now > g_corner.told) g_corner.told = now + 45, util::notify(cops ? "Police around: nobody comes over while they're here" : "Nobody around right now. Busy streets sell better.");
            return;
        }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        engine::ped::clearTasks(H(p), false);
        TASK::TASK_GO_TO_ENTITY(p, me, 25000, 1.2f, 1.0f);
        g_c = Customer{};
        parts::made(p.a, p.b, game::modelOf(p));  // (a reload of the mods would leave them standing here)
        g_c.p = p, g_c.at = 1, g_c.since = now, g_c.asked = now + 6;
        offerOf(g_c);
        g_served.push_back(p);
        if (g_served.size() > 24) g_served.erase(g_served.begin());
        util::log("dealer: somebody comes over from %.0f m, %lld for %s%s", flat(at, game::coords(p)), (long long)g_c.pays, kGoods[g_c.good].id, g_c.nosy ? ", nosy" : "");
        return;
    }
    if (!ok(g_c.p)) { g_c = Customer{}, g_corner.next = now + 8; return; }
    const float d = flat(game::coords(g_c.p), at);
    const auto gone = [&](double wait) { customerGoes(), g_corner.next = now + wait; };
    if (g_c.at == 1) {
        if (d < 1.9f) { TASK::TASK_TURN_PED_TO_FACE_ENTITY(g_c.p, me, -1, 0.f, 0.f, 0.f), g_c.at = 2, g_c.since = now; return; }
        if (now - g_c.since > 28) return gone(3);
        if (now > g_c.asked) g_c.asked = now + 6, TASK::TASK_GO_TO_ENTITY(g_c.p, me, 25000, 1.2f, 1.0f);  // (you moved, or something came between)
        return;
    }
    if (d > 4.5f || now - g_c.since > 25) return gone(6 + g_rng() % 6);  // no answer is one too
}
void sell() {
    if (g_c.at != 2 || g_dealing) return;
    g_c.at = 3;
    const Customer c = g_c;
    if (jobs::post("a sale", [c, two = parts::held(clips::two), mark = parts::held(g_dealing)] {
        bool sold = false, bust = false, ran = false;
        handOver(game::me(), c.p, bagOf(c.good), kMoney, [&] {
            if (bags(c.good) <= 0) return;
            setBags(c.good, bags(c.good) - 1);
            bust = c.nosy ? chance(55) : chance(crime::heatNow() / 25), ran = !bust && chance(4), sold = !bust && !ran;
            save();
        });
        g_c = Customer{}, g_corner.next = util::now() + 5 + g_rng() % 9;
        const std::string left = util::fmt("%d left", allBags());
        if (sold) {
            ++spentHere(g_corner.on ? g_corner.at : game::coords(game::me())).sold;
            g_corner.sold += 1, g_corner.made += c.pays;
            earn("a bag", c.pays, [c, left](const std::string&) { util::notify("%s. %s.", homes::moneyText(c.pays).c_str(), left.c_str()); });
            did("sold"), standing::didHere("corner");
            if (num("n.sold") % 3 == 0) crime::warmUp(1);
        } else if (ran) util::notify("They ran off without paying! %s.", left.c_str());
        else if (bust) crime::warmUp(6), crime::callPolice(crime::heatNow() > 60 ? 2 : 1), util::notify("That was a cop!");
        util::log("dealer: %s", sold ? "sold" : ran ? "they ran off" : bust ? "it was a cop" : "nothing changed hands");
        if (ran && ok(c.p)) {
            const Vector3 a = game::coords(game::me()), b = game::coords(c.p);
            const float d = std::max(0.1f, flat(a, b));
            engine::ped::clearTasks(H(c.p), false);
            TASK::TASK_GO_TO_COORD_ANY_MEANS(c.p, game::vec(b.x + (b.x - a.x) / d * 70.f, b.y + (b.y - a.y) / d * 70.f, b.z), 3.0f, Entity{}, FALSE, 0, -1.f);
            Entity ref = c.p;
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
        } else streetAgain(c.p);
    })) return;
    g_c.at = 2;
}
void haggle() {
    if (g_c.at != 2 || g_c.more) return;
    g_c.more = true, g_c.since = util::now();
    const int r = int(g_rng() % 100);
    if (r < 45) g_c.pays = std::max(g_c.pays + 5, rate(g_c.pays * 100 / std::max(1, economy::incomePercent()) * 130 / 100)), util::notify("\"All right, %s.\"", homes::moneyText(g_c.pays).c_str());
    else if (r < 78) util::notify("\"That's all I have.\"");
    else util::notify("\"Forget it.\""), customerGoes(), g_corner.next = util::now() + 6;
}
std::string startCorner() {
    if (g_corner.on) return "You're on a corner already";
    if (!config::may(config::People)) return "This needs people on the street: switched off in the settings";
    if (!allBags()) return "Nothing to sell: get some bags first";
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    const Ped me = game::me();
    if (game::vehicle().valid()) return "Get out of the car first";
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me) || !homes::homeHereId().empty()) return "Out on the street, not in here";
    const Vector3 at = game::coords(me);
    if (crime::theirGround(at)) return "This is a gang's ground: they'd have something to say about it";
    if (spentHere(at).sold >= kCornerFull) return "Everybody around here has theirs for today. Try another corner";
    g_corner = Corner{};
    g_corner.on = true, g_corner.at = at, g_corner.area = crime::areaName(at), g_corner.next = util::now() + 3;
    util::log("dealer: a corner in %s, %d bags", g_corner.area.c_str(), allBags());
    phone::touch();
    return "This is your corner now. Put the phone away and wait";
}

// ---- meeting somebody at a garage: your order, a package, a stop ----
struct Meet { char kind = 0; Vector3 to{}; std::string area; float way = 0; Ped p{}; bool trap = false, fought = false; std::vector<Ped> more; Mark mark; } g_m;  // 's' your order, 'p' the package, 'd' a stop, 'b' a big sale, 'k' a shipment, 'f' what came out of a house
bool g_coming = false;
int g_meetNr = 0;
std::vector<std::pair<Ped, double>> g_done;  // their part is over: gone once you are
struct Order { int good = 0, n = 0; int64_t price = 0; } g_order;
struct Big { int64_t goods = 0, pays = 0; std::string from; } g_big;  // what's in the bag: worth, and what they pay
const char* meetName(char kind) { return kind == 's' ? "Your order" : kind == 'p' ? "The package" : kind == 'b' ? "The buyers" : kind == 'k' ? "The shipment" : kind == 'f' ? "The fence" : "Next stop"; }
struct Run { bool on = false; int stop = 0; double left = 0, seen = 0; int64_t made = 0; } g_run;

int64_t minutesNow() { const int d = economy::dateNumber(); return d < 0 ? 0 : int64_t(d) * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(); }
void holding(int64_t v, const std::string& from = "", int64_t clean = 0) {  // clean: as much of it was clean money
    put("held", v), put("held.clean", clean), put("held.at", v > 0 ? minutesNow() : 0), g_ini.set(K("held.from"), from), save();
}
void refund(int64_t dirty, int64_t clean) {  // each comes back as what it was
    if (dirty > 0) put("dirty", num("dirty") + dirty);
    if (clean > 0) g_owed.add(clean), save(), g_owed.pay("a deal called off", clean, [clean](const std::string& where) { util::log("dealer: %lld clean money is back, %s", (long long)clean, where.c_str()); });
}
void giveBack(bool tell = true) {  // the game was closed, a save loaded, or the mod reloaded, on the way to a big sale or a shipment: nothing is lost
    const int64_t v = num("held");
    if (v <= 0 || g_m.kind) return;
    const std::string from = g_ini.get(K("held.from"), "");
    const bool goods = !from.empty() && crime::takeGoods(from, -v);
    // A save from before you paid has the clean money in it already: it came back with the save (the dirty part isn't in the game's saves)
    const int64_t clean = std::clamp<int64_t>(num("held.clean"), 0, v), at = num("held.at"), now = minutesNow();
    if (!goods) refund(v - clean, at > 0 && now > 0 && now < at ? 0 : clean);
    holding(0), phone::touch();
    if (tell) util::notify(goods ? "The run is off: the goods are back where they came from" : "The deal is off: you have your money back");
    util::log("dealer: %lld is back (%s)", (long long)v, from.empty() ? "money" : from.c_str());
}
bool unseen(const Vector3& at, float d) {  // nobody pops up before your eyes
    if (d > 45.f) return true;
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const bool deg = game::rotUnitsKnown() ? game::rotIsDegrees() : std::fabs(rot.z) > 6.3f;  // (as homes.cpp camDir)
    const float a = rot.z * (deg ? 0.0174533f : 1.f), x = at.x - cam.x, y = at.y - cam.y, l = std::sqrt(x * x + y * y);
    return l > 1 && (-std::sin(a) * x + std::cos(a) * y) / l < 0.45f;  // more than about 63 degrees off the middle
}
void meetOver() {
    for (const Ped& p : g_m.more) {
        g_done.push_back({p, util::now() + 40});
        if (ok(p) && !g_m.fought) engine::ped::clearTasks(H(p), false), TASK::TASK_WANDER_STANDARD(p, 0.f, 0);
    }
    if (g_m.p.valid()) g_done.push_back({g_m.p, util::now() + 40});
    if (ok(g_m.p)) engine::ped::clearTasks(H(g_m.p), false), TASK::TASK_WANDER_STANDARD(g_m.p, 0.f, 0);
    g_m.mark.off(), g_m = Meet{}, ++g_meetNr;
}
bool meetAt(char kind, float lo, float hi, const char* icon, const std::string& name) {
    meetOver();
    const Vector3 me = game::coords(game::me());
    Meet m;
    if (!crime::garageNear(me, lo, hi, &m.to, &m.area)) return false;
    m.kind = kind, m.way = flat(m.to, me);
    g_m = m;
    g_m.mark.at(m.to, icon, name, "deal_");
    util::log("dealer: a meeting (%c) in %s, %.0f m: %.1f %.1f %.1f", kind, m.area.c_str(), m.way, m.to.x, m.to.y, m.to.z);
    phone::touch();
    return true;
}
void runOver(const char* why) {
    util::log("dealer: the run is over: %s, %lld made", why, (long long)g_run.made);
    g_run = Run{}, meetOver(), phone::touch();
}
double legTime(float way) { return 55 + way / 9.0; }
void nextStop() {
    if (!meetAt('d', 500.f, 1500.f, "pill", util::fmt("Stop %d of %d", g_run.stop + 1, kStops))) return runOver("no place near enough");
    g_m.trap = g_run.stop > 0 && chance(16);
    g_run.left += legTime(g_m.way), g_run.seen = util::now();
}
void meetTick(double now) {
    for (size_t i = 0; i < g_done.size();) {
        const Ped p = g_done[i].first;
        const bool here = game::exists(p);
        if (here && flat(game::coords(p), game::coords(game::me())) < (now > g_done[i].second ? 30.f : 70.f)) { ++i; continue; }
        if (here) { Ped q = p; game::deleteEntity(q); }
        g_done.erase(g_done.begin() + long(i));
    }
    if (!g_m.kind) return;
    const Ped me = game::me();
    if (g_run.on) {
        if (!ok(me)) { util::notify("The packages are gone"); return runOver("you went down"); }
        if (g_run.stop < kStops && g_m.kind == 'd') {
            if (!story::on()) g_run.left -= std::clamp(now - g_run.seen, 0.0, 2.0);
            g_run.seen = now;
            if (g_run.left < -60) { util::notify("Nobody waits that long: the run is off"); voices::call(voices::Call::Missed); return runOver("far too late"); }
        }
    }
    if (g_m.kind == 'b' && !ok(me)) { util::notify("The bag is gone"), g_big = Big{}, holding(0); return meetOver(); }
    if (g_m.mark.blip && !engine::blips::exists(g_m.mark.blip)) g_m.mark.blip = 0;
    if (!g_m.mark.blip) g_m.mark.at(g_m.to, g_m.kind == 'f' ? "blip_cash" : "pill", meetName(g_m.kind), "deal_");
    if (g_m.p.valid() && !game::exists(g_m.p)) g_m.p = Ped{};
    const float d = flat(game::coords(me), g_m.to);
    static double again = 0;
    if (g_m.p.valid() || g_m.fought || g_coming || d > 90.f || d < 12.f || now < again || story::on() || !config::may(config::People)) return;
    again = now + 10;
    jobs::post("somebody at the garage", [to = g_m.to, nr = g_meetNr, held = parts::held(g_coming)] {
        static const char* const looks[] = {"a_m_x_aa_criminalcity_casual_mixed_mid_00", "a_m_x_aa_criminalcitycrime_casual_mixed_mid_00", "a_f_x_aa_criminalcity_mixed_mixed_mid_00"};
        const uint64_t key = util::modelKey(looks[g_rng() % 3]);
        const Vector3 me = game::coords(game::me());
        Ped p;
        std::string why;
        if (!grownUp(key) || !game::loadModel(key, 6000) || !config::person(key, to, std::atan2(-(me.x - to.x), me.y - to.y), &p, &why)) return util::log("dealer: nobody at the garage: %s", why.c_str());
        engine::entity::keep(H(p)), engine::ped::ignoreEvents(H(p));
        ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
        parts::made(p.a, p.b, key);
        WAIT(0);
        if (nr != g_meetNr) return void(game::deleteEntity(p));
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, 0x240964F6u, -1, TRUE, 0, -1.0f, FALSE);  // arms crossed
        g_m.p = p;
        // a big sale or a shipment: two more behind them, on the look-out
        if (g_m.kind == 'b' || g_m.kind == 'k')
            for (int k = 0; k < 2; ++k) {
                const uint64_t with = util::modelKey(looks[k]);
                const Vector3 at = game::offset(p, k ? 1.9f : -1.9f, -1.3f, 0.f);
                Ped q;
                if (!game::loadModel(with, 4000) || !config::person(with, at, std::atan2(-(me.x - to.x), me.y - to.y), &q, &why)) continue;
                engine::entity::keep(H(q)), engine::ped::ignoreEvents(H(q));
                ENTITY::SET_ENTITY_VISIBLE(q, TRUE);
                parts::made(q.a, q.b, with);
                WAIT(0);
                if (nr != g_meetNr) return void(game::deleteEntity(q));
                engine::ped::giveWeaponSet(H(q), 0), engine::ped::setAim(H(q), 14, 50);
                TASK::TASK_START_SCENARIO_IN_PLACE_HASH(q, 0x240964F6u, -1, TRUE, 0, -1.0f, FALSE);
                g_m.more.push_back(q);
            }
        util::log("dealer: they're at the garage, %zu", 1 + g_m.more.size());
    });
}
int fillCorners();  // below
void meet() {  // E beside them
    if (!g_m.kind || g_dealing) return;
    if (police()) return util::notify("Not with the police behind you: lose them first");
    if (g_m.fought) {
        const auto up = [](const Ped& p) { return ok(p) && flat(game::coords(p), game::coords(game::me())) < 60.f; };
        if (up(g_m.p) || std::any_of(g_m.more.begin(), g_m.more.end(), up)) return util::notify("Not while they're still standing");
    }
    if (g_m.trap && ok(g_m.p)) {
        util::notify("It's a trap!");
        util::log("dealer: a trap");
        engine::ped::giveWeaponSet(H(g_m.p), 0), engine::ped::setAim(H(g_m.p), 14, 50), engine::ped::clearTasks(H(g_m.p), true), engine::ped::fight(H(g_m.p), H(game::me()));
        for (const Ped& p : g_m.more) if (ok(p)) engine::ped::clearTasks(H(p), true), engine::ped::fight(H(p), H(game::me()));
        if (g_m.kind == 'b') { g_m.trap = false, g_m.fought = true; return; }  // (whoever is left standing has the money and the goods)
        g_done.push_back({g_m.p, util::now() + 240}), g_m.p = Ped{}, g_m.trap = false;  // (whoever lives, the stop can still be made)
        return;
    }
    jobs::post("a deal", [m = g_m, nr = g_meetNr, two = parts::held(clips::two), mark = parts::held(g_dealing)] {
        const auto off = [nr] { if (nr != g_meetNr) util::log("dealer: it was over before it was done"); return nr != g_meetNr; };  // you went down, or were caught, in the middle of it
        if (off()) return;
        if (m.kind == 'b' && !g_big.pays) return meetOver();
        const auto hand = [&](bool yours, const char* what, const char* back, const std::function<void()>& half) {
            if (!ok(m.p)) return half();
            if (yours) handOver(game::me(), m.p, what, back, half); else handOver(m.p, game::me(), what, back, half);
        };
        if (m.kind == 'f') {
            if (burglary::loot() <= 0) return meetOver();
            hand(true, kDuffel, kMoney, [] {});
            if (off()) return;
            meetOver();
            const int64_t v = burglary::sold();
            return earn("the fence", v, [v](const std::string& where) { util::notify("%s for the lot, %s", homes::moneyText(v).c_str(), where.c_str()); });
        }
        if (m.kind == 's') {
            const Order o = g_order;
            if (!o.n) return meetOver();
            std::string how;
            if (!charge(o.price, &how)) return util::notify("%s", how.c_str());
            setBags(o.good, bags(o.good) + o.n), save();  // paid is yours, whatever happens while it changes hands
            hand(false, bagOf(o.good), kMoney, [] {});
            if (!off()) g_order = Order{}, meetOver();
            phone::touch();
            util::log("dealer: %d %s for %lld (%s)", o.n, kGoods[o.good].id, (long long)o.price, how.c_str());
            util::notify("%d bags for %s, %s. Find a busy corner and open the Underworld app.", o.n, homes::moneyText(o.price).c_str(), how.c_str());
        } else if (m.kind == 'b') {
            const Big b = g_big;
            if (m.fought) util::log("dealer: the money is off them");
            else hand(true, kDuffel, kMoneyBag, [] {});
            if (off()) return;
            g_big = Big{}, meetOver(), holding(0), crime::warmUp(m.fought ? 9 : 5);
            earn("a big sale", b.pays, [b, fought = m.fought](const std::string& where) { util::notify(fought ? "You took their %s, and nobody will ask for it (%s)" : "%s for the lot, %s", homes::moneyText(b.pays).c_str(), where.c_str()); });
            did("big");
        } else if (m.kind == 'k') {
            hand(false, kDuffel, nullptr, [] {});
            if (off()) return;
            meetOver(), put("shipped", economy::dateNumber()), holding(0);
            const int n = fillCorners();
            crime::warmUp(8);
            const bool tipped = chance(45);
            if (tipped) crime::callPolice(3);
            util::notify(tipped ? "Somebody talked: police! Your people have the goods: %d corners are full." : "Your people take it from here: %d corners are full.", n);
        } else if (m.kind == 'p') {
            hand(false, bagOf(2), nullptr, [] {});
            if (off()) return;
            g_run.stop = 0, g_run.left = 30;
            nextStop();
            if (g_run.on) util::notify("%d stops, and they don't like waiting. The first is in %s.", kStops, g_m.area.c_str());
        } else {
            hand(true, bagOf(2), kMoney, [] {});
            if (off()) return;
            const bool late = g_run.left < 0;
            const int64_t pay = rate(150 + int64_t(m.way * 0.12f)) / (late ? 2 : 1);
            g_run.made += pay, ++g_run.stop;
            const bool last = g_run.stop >= kStops;
            earn("a stop", pay, [late, pay](const std::string&) { util::notify(late ? "%s: half, you're late" : "%s, right on time", homes::moneyText(pay).c_str()); });
            if (last) crime::warmUp(3), runOver("all of it delivered"), did("runs");
            else nextStop();
        }
    });
}
std::string order(const std::string& id) {  // GOODS:N
    const auto f = util::split(id, ':');
    if (g_run.on) return voices::call(voices::Call::Busy), "Finish your run first";
    if (g_m.kind == 'b' || g_m.kind == 'k') return "One thing at a time";
    for (int g = 0; g < kKinds; ++g) {
        if (f.empty() || f[0] != kGoods[g].id) continue;
        const int n = f.size() > 1 ? std::clamp(atoi(f[1].c_str()), 1, kPocket) : 10;
        if (kGoods[g].step > step()) return "Nobody sells you that yet";
        if (allBags() + n > kPocket) return util::fmt("You can carry %d bags at most", kPocket);
        if (story::on()) return "Not during a mission";
        const int64_t price = rate(kGoods[g].buy) * n;
        if (const std::string no = cantAfford(price); !no.empty()) return no;
        g_order = {g, n, price};
        if (!meetAt('s', 250.f, 900.f, "pill", "Your order")) return "Nobody can meet you here";
        voices::call(voices::Call::Goods);
        return util::fmt("Tyrone's man waits at a garage in %s: it's on the map", g_m.area.c_str());
    }
    return "Unknown request";
}
std::string startRun() {
    if (step() < 2) return "Sell on the corner first";
    if (g_run.on) return "You're on a run already";
    if (g_m.kind == 'b' || g_m.kind == 'k') return "One thing at a time";
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    if (!meetAt('p', 300.f, 1100.f, "pill", "The package")) return "Nobody can meet you here";
    g_run = Run{}, g_run.on = true, g_order = Order{};
    voices::call(voices::Call::Work);
    return util::fmt("The package waits at a garage in %s: it's on the map", g_m.area.c_str());
}

// ---- corners of your own ----
struct Own { bool on = false; Vector3 at{}; float way = 0; std::string area; int bags[kKinds] = {}; int gang = 0, last = 0; int64_t money = 0; Ped p{}; int away = 0; bool shown = false; Mark mark; } g_own[8];  // gang: the date it began; away: somebody hurt them, that day
struct Gang { int n = -1; std::vector<Ped> p; bool angry = false; } g_gang;  // who leans on corner N, while you're near
bool g_ownRead = false, g_ownComing = false;
int mostCorners() { const int s = step(); return s < 3 ? 0 : s == 3 ? 3 : s == 4 ? 5 : 8; }
int bagsAt(const Own& o) { int n = 0; for (const int b : o.bags) n += b; return n; }
void writeOwn(int i) {
    const Own& o = g_own[i];
    put("own." + std::to_string(i), 0);
    if (o.on) g_ini.set(K("own." + std::to_string(i)), util::fmt("%.2f|%.2f|%.2f|%.2f|%s|%d|%d|%d|%d|%d|%lld", o.at.x, o.at.y, o.at.z, o.way, o.area.c_str(), o.bags[0], o.bags[1], o.bags[2], o.gang, o.last, (long long)o.money));
}
void readOwn() {
    if (std::exchange(g_ownRead, true)) return;
    for (int i = 0; i < 8; ++i) {
        g_own[i].mark.off(), g_own[i] = Own{};
        const auto f = util::split(g_ini.get(K("own." + std::to_string(i)), ""), '|');
        if (f.size() < 11) continue;
        Own& o = g_own[i];
        const auto n = [&](size_t k) { return atoi(f[k].c_str()); };
        o.on = true, o.at = game::vec(float(atof(f[0].c_str())), float(atof(f[1].c_str())), float(atof(f[2].c_str()))), o.way = float(atof(f[3].c_str())), o.area = f[4];
        o.bags[0] = n(5), o.bags[1] = n(6), o.bags[2] = n(7), o.gang = n(8), o.last = n(9), o.money = _atoi64(f[10].c_str());
    }
}
int owned() { readOwn(); return int(std::count_if(std::begin(g_own), std::end(g_own), [](const Own& o) { return o.on; })); }
void gangGone() {
    for (const Ped& p : g_gang.p) if (p.valid()) g_done.push_back({p, util::now() + 30});
    g_gang = Gang{};
}
void sellerGone(Own& o) {
    o.mark.off();
    if (o.p.valid()) g_done.push_back({o.p, 0}); o.p = Ped{}; }
std::string noCorner(const Vector3& at) {  // "": there's room for one more of yours here
    if (owned() >= mostCorners()) return util::fmt("%d corners is all you can look after for now", mostCorners());
    for (const Own& o : g_own) if (o.on && flat(o.at, at) < 150.f) return "You have somebody close by already";
    return "";
}
std::string hire() {
    readOwn();
    if (step() < 3) return "Nobody works for you yet: move up first";
    const Ped me = game::me();
    if (game::vehicle().valid()) return "Get out of the car first";
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me) || !homes::homeHereId().empty()) return "Out on the street, not in here";
    const Vector3 at = game::coords(me);
    if (crime::theirGround(at)) return "This is a gang's ground: they'd have something to say about it";
    if (const std::string no = noCorner(at); !no.empty()) return no;
    const int64_t price = rate(600);
    if (const std::string no = cantAfford(price); !no.empty()) return no;
    jobs::post("somebody for a corner", [at, price, way = ENTITY::GET_ENTITY_HEADING(me)] {
        std::string how;
        if (const std::string no = noCorner(at); !no.empty()) return util::notify("%s", no.c_str());  // (asked twice before the first was paid)
        if (!charge(price, &how)) return util::notify("%s", how.c_str());
        for (int i = 0; i < 8; ++i) {
            Own& o = g_own[i];
            if (o.on) continue;
            o = Own{}, o.on = true, o.at = at, o.way = way, o.area = crime::areaName(at);
            for (int g = 0; g < kKinds; ++g) o.bags[g] = bags(g), setBags(g, 0);
            writeOwn(i), save(), closeCorner("", false), phone::touch();
            util::log("dealer: corner %d in %s is yours, %d bags there", i, o.area.c_str(), bagsAt(o));
            if (const int n = bagsAt(o)) util::notify("Somebody of yours works this corner from now on (%s, %s). They have your %d bags.", homes::moneyText(price).c_str(), how.c_str(), n);
            else util::notify("Somebody of yours works this corner from now on (%s, %s). They need bags.", homes::moneyText(price).c_str(), how.c_str());
            return;
        }
    });
    return "Making a call";
}
Own* ownOf(const std::string& id, int* i) {
    readOwn();
    *i = atoi(id.c_str());
    return id.empty() || *i < 0 || *i >= 8 || !g_own[*i].on ? nullptr : &g_own[*i];
}
int best() { int b = 0; for (int g = 0; g < kKinds; ++g) if (kGoods[g].step <= step()) b = g; return b; }
std::string sendBags(const std::string& id) {  // ten of the best, without a trip: a third dearer
    int i;
    Own* o = ownOf(id, &i);
    if (!o) return "That corner isn't yours";
    if (bagsAt(*o) + 10 > kPocket) return "They have plenty";
    const int g = best();
    const int64_t price = rate(kGoods[g].buy * 13 / 10) * 10;
    if (const std::string no = cantAfford(price); !no.empty()) return no;
    jobs::post("bags for a corner", [i, g, price] {
        std::string how;
        if (!g_own[i].on || !charge(price, &how)) return util::notify("%s", how.empty() ? "That corner isn't yours any more" : how.c_str());
        g_own[i].bags[g] += 10, writeOwn(i), save(), phone::touch();
        util::notify("10 bags of %s are on their way to %s: %s, %s", util::lower(kGoods[g].name).c_str(), g_own[i].area.c_str(), homes::moneyText(price).c_str(), how.c_str());
    });
    return "Making a call";
}
std::string letGoOf(const std::string& id) {
    int i;
    Own* o = ownOf(id, &i);
    if (!o) return "That corner isn't yours";
    if (allBags() + bagsAt(*o) > kPocket) return util::fmt("They still have %d bags there, and you can carry %d at most: sell some of yours first", bagsAt(*o), kPocket);
    for (int g = 0; g < kKinds; ++g) setBags(g, bags(g) + o->bags[g]);
    sellerGone(*o);
    if (g_gang.n == i) gangGone();
    *o = Own{}, writeOwn(i), g_ini.set(K("own." + std::to_string(i)), ""), save(), phone::touch();
    return "Nobody works that corner any more. What was left is in your pockets";
}
int fillCorners() {
    readOwn();
    int n = 0;
    for (int i = 0; i < 8; ++i) if (g_own[i].on) g_own[i].bags[best()] += std::max(0, kPocket - bagsAt(g_own[i])), writeOwn(i), ++n;
    save(), phone::touch();
    return n;
}
void nightOnCorners() {  // midnight
    readOwn();
    const int today = economy::dateNumber(), s = step();
    int sold = 0, dry = 0;
    int64_t made = 0;
    std::string leans, bust;
    for (int i = 0; i < 8; ++i) {
        Own& o = g_own[i];
        if (!o.on) continue;
        o.last = 0, o.money = 0;
        if (o.gang && !config::may(config::People)) o.gang = 0;  // nobody can stand there now
        if (o.gang && today > 0 && today - o.gang >= 3) {
            const std::string area = o.area;
            util::log("dealer: corner %d is lost", i);
            bank::tell("Tyrone", util::fmt("Nobody talked to them: your corner in %s is theirs now", area.c_str()), "");
            sellerGone(o);
            if (g_gang.n == i) gangGone();
            o = Own{}, g_ini.set(K("own." + std::to_string(i)), "");
            continue;
        }
        if (!o.gang) {
            int most = 8 + int(g_rng() % 7) + (s >= 5 ? 14 : s == 4 ? 4 : 0);
            for (int g = kKinds - 1; g >= 0; --g) {
                const int n = std::min(most, o.bags[g]);
                o.bags[g] -= n, most -= n, o.last += n, o.money += rate(kGoods[g].street) * n * 65 / 100;  // they keep a third
            }
            if (!o.last) ++dry;
            if (crime::heatNow() > 45 && chance(12)) { bust = o.area; for (int& b : o.bags) b = 0; }
            else if (config::may(config::People) && !o.gang && leans.empty() && chance(12)) o.gang = std::max(1, today), leans = o.area;
        }
        sold += o.last, made += o.money, writeOwn(i);
    }
    save();
    if (!owned()) return;
    util::log("dealer: the corners sold %d, %lld%s%s%s", sold, (long long)made, dry ? ", some had nothing" : "", leans.empty() ? "" : ", a gang leans on one", bust.empty() ? "" : ", one was raided");
    if (sold) {
        crime::warmUp(1 + owned() / 2);
        earn("the corners", made, [sold, made](const std::string& where) {
            bank::tell("Tyrone", util::fmt("Your people sold %d bags last night: %s, %s", sold, homes::moneyText(made).c_str(), where.c_str()), "");
        });
        did("crew", sold);
    }
    if (dry) bank::tell("Tyrone", dry == 1 ? "One of your corners has nothing to sell" : util::fmt("%d of your corners have nothing to sell", dry), "");
    if (!leans.empty()) bank::tell("Tyrone", util::fmt("A gang leans on your corner in %s. Nothing gets sold until somebody talks to them, and in three nights it's theirs", leans.c_str()), "");
    if (!bust.empty()) bank::tell("Tyrone", util::fmt("Police took everything your people had in %s", bust.c_str()), "");
}
bool makeOne(const char* look, const Vector3& at, float way, uint32_t scenario, bool gun, Ped* out) {  // jobs
    const uint64_t key = util::modelKey(look);
    std::string why;
    if (!grownUp(key) || !game::loadModel(key, 6000) || !config::person(key, at, way, out, &why)) { util::log("dealer: one didn't come: %s", why.c_str()); return false; }
    engine::entity::keep(H(*out)), engine::ped::ignoreEvents(H(*out));
    ENTITY::SET_ENTITY_VISIBLE(*out, TRUE);
    parts::made(out->a, out->b, key);
    WAIT(0);
    if (gun) engine::ped::giveWeaponSet(H(*out), 0), engine::ped::setAim(H(*out), 14, 50);
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(*out, scenario, -1, TRUE, 0, -1.0f, FALSE);
    return true;
}
constexpr const char* kSellers[] = {"a_m_x_aa_criminalcity_casual_mixed_mid_00", "a_f_x_aa_criminalcity_mixed_mixed_mid_00", "a_m_x_aa_criminalcitycrime_casual_mixed_mid_00"};
void ownTick(double now) {
    readOwn();
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    const int today = economy::dateNumber();
    static double again = 0;
    for (int i = 0; i < 8; ++i) {
        Own& o = g_own[i];
        if (!o.on) continue;
        const float d = flat(o.at, at);
        const int look = o.gang ? 2 : o.shown ? 1 : 0;  // on the map: when you want it there, and always when somebody leans on it
        static int was[8] = {};
        if (look != was[i] || (o.mark.blip && !engine::blips::exists(o.mark.blip))) o.mark.off(), was[i] = look;
        if (look && !o.mark.blip) o.mark.at(o.at, look == 2 ? "skull" : "pill", look == 2 ? "They want your corner" : "Your corner", look == 2 ? "corner2_" : "corner1_");
        if (o.p.valid() && !game::exists(o.p)) o.p = Ped{};
        if (o.p.valid() && !ok(o.p)) o.away = std::max(1, today), sellerGone(o), util::notify("Your seller in %s got hurt: they'll be back tomorrow", o.area.c_str());
        if (o.p.valid() && d > 140.f) sellerGone(o);
        if (g_gang.n == i) {
            for (const Ped& p : g_gang.p) if (!g_gang.angry && game::exists(p) && (engine::ped::isDown(H(p)) || engine::entity::damagedBy(H(p), H(me)))) g_gang.angry = true;
            if (g_gang.angry) {
                static double told = 0;
                if (now > told) { told = now + 4; for (const Ped& p : g_gang.p) if (ok(p) && !engine::ped::inCombatWith(H(p), H(me))) engine::ped::clearTasks(H(p), true), engine::ped::fight(H(p), H(me)); }
            }
            if (std::none_of(g_gang.p.begin(), g_gang.p.end(), [](const Ped& p) { return ok(p); })) {
                gangGone(), o.gang = 0, writeOwn(i), save(), crime::warmUp(4), phone::touch();
                util::log("dealer: corner %d is free again", i);
                util::notify("The corner in %s is yours again", o.area.c_str());
            } else if (d > 140.f) gangGone();
        }
        if (d > 90.f || d < 9.f || std::fabs(o.at.z - at.z) > 25.f || now < again || g_ownComing || story::on() || !config::may(config::People) || police()) continue;
        const bool seller = !o.p.valid() && o.away != std::max(1, today) && !o.gang, gang = o.gang && g_gang.n < 0;
        if ((!seller && !gang) || !unseen(o.at, d)) continue;
        again = now + 8;
        jobs::post("people at a corner", [i, gang, held = parts::held(g_ownComing)] {
            Own& c = g_own[i];
            if (!c.on) return;
            Ped p;
            if (!gang) { if (makeOne(kSellers[i % 3], c.at, c.way, 0x5c7082e0u, false, &p)) c.p = p; return; }  // stand_generic_gangvibe
            Gang they;  // (known as a gang once both stand there: before that nobody of them would be on their feet, and the corner free at once)
            they.n = i;
            for (int k = 0; k < 2; ++k) {
                const float a = c.way + (k ? 0.9f : -0.9f);
                if (makeOne(kSellers[k * 2], game::vec(c.at.x - std::sin(a) * 1.2f, c.at.y + std::cos(a) * 1.2f, c.at.z), c.way + (k ? -0.7f : 0.7f), k ? 0x209ce39du : 0x240964F6u, k == 0, &p)) they.p.push_back(p);
            }
            if (!they.p.empty()) g_gang = std::move(they);
            util::log("dealer: %zu of a gang at corner %d", g_gang.p.size(), i);
        });
    }
}
int cornerNear(const Vector3& me, float most) {
    int n = -1;
    for (int i = 0; i < 8; ++i) if (g_own[i].on && std::fabs(g_own[i].at.z - me.z) < 4.f) if (const float d = flat(g_own[i].at, me); d < most) most = d, n = i;
    return n;
}
int64_t payOff() { return rate(900); }
void useCorner(int i, bool hold) {
    Own& o = g_own[i];
    if (o.gang) {
        if (g_gang.n != i || g_gang.angry) return;
        if (hold) return void(jobs::post("paying them off", [i] {
            std::string how;
            const int64_t v = payOff();
            if (!g_own[i].on || !g_own[i].gang) return;
            if (!charge(v, &how)) return util::notify("%s", how.c_str());
            for (const Ped& p : g_gang.p) if (ok(p)) engine::ped::clearTasks(H(p), false), TASK::TASK_WANDER_STANDARD(p, 0.f, 0);
            gangGone(), g_own[i].gang = 0, writeOwn(i), save(), phone::touch();
            util::log("dealer: corner %d: paid off with %lld", i, (long long)v);
            util::notify("They take %s and leave (%s). For now.", homes::moneyText(v).c_str(), how.c_str());
        }));
        if (chance(35 + (engine::weapon::isGun(engine::weapon::held(H(game::me()))) ? 35 : 0))) {
            for (const Ped& p : g_gang.p) if (ok(p)) engine::ped::clearTasks(H(p), false), TASK::TASK_WANDER_STANDARD(p, 0.f, 0);
            gangGone(), o.gang = 0, writeOwn(i), save(), phone::touch();
            util::log("dealer: corner %d: they leave", i);
            return util::notify("They look at each other, and leave");
        }
        g_gang.angry = true;
        util::log("dealer: corner %d: a fight", i);
        return util::notify("They're not leaving!");
    }
    if (hold || !allBags()) return;
    const int room = std::max(0, kPocket - bagsAt(o));
    if (!room) return util::notify("They have plenty: %d bags", bagsAt(o));
    jobs::post("bags for your seller", [i, two = parts::held(clips::two), mark = parts::held(g_dealing)] {
        const auto give = [&] {
            Own& c = g_own[i];
            int most = std::max(0, kPocket - bagsAt(c)), n = 0;
            for (int g = 0; g < kKinds; ++g) { const int k = std::min(most, bags(g)); c.bags[g] += k, setBags(g, bags(g) - k), most -= k, n += k; }
            writeOwn(i), save(), phone::touch();
            util::log("dealer: %d bags for corner %d", n, i);
            util::notify("%d bags. They have %d now.", n, bagsAt(c));
        };
        if (ok(g_own[i].p)) {
            handOver(game::me(), g_own[i].p, bagOf(best()), nullptr, give);
            if (ok(g_own[i].p)) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g_own[i].p, 0x5c7082e0u, -1, TRUE, 0, -1.0f, FALSE);
        } else give();
    });
}

// ---- the big ones ----
std::string startBig(const std::string& id) {
    if (step() < 4) return "Nobody trusts you with that yet";
    if (g_run.on || g_m.kind) return "One thing at a time";
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    const int hour = CLOCK::GET_CLOCK_HOURS();
    if (hour >= 5 && hour < 20) return "They only come after dark: from 20:00 to 5:00";
    Big b;
    if (id == "own") {
        b.goods = crime::fullest(&b.from);
        if (b.goods < rate(2000)) return "None of your hideouts has enough to sell";
        b.goods = std::min(b.goods, rate(30000)), b.pays = b.goods * 135 / 100 / 10 * 10;
    } else {
        b.goods = rate(6000), b.pays = rate(10000);
        if (const std::string no = cantAfford(b.goods); !no.empty()) return no;
    }
    giveBack();  // (whatever is still held from a sale before)
    if (!meetAt('b', 700.f, 2200.f, "pill", meetName('b'))) return "Nobody can meet you here";
    g_m.trap = chance(26);
    if (!jobs::post("a duffel bag", [b, own = id == "own", nr = g_meetNr] {
        if (nr != g_meetNr) return;  // called off, or a save loaded, before the bag was packed
        std::string how;
        int64_t clean = 0;
        if (own) { if (!crime::takeGoods(b.from, b.goods)) return meetOver(), util::notify("The goods are gone from there"); }
        else if (!charge(b.goods, &how, &clean)) return meetOver(), util::notify("%s", how.c_str());
        g_big = b, holding(b.goods, b.from, clean);
        util::log("dealer: a big sale: %lld for %lld, %s", (long long)b.goods, (long long)b.pays, own ? b.from.c_str() : how.c_str());
        util::notify("The bag is packed. Three of them wait in %s, and they pay %s.", g_m.area.c_str(), homes::moneyText(b.pays).c_str());
    })) return meetOver(), "Try again in a moment";
    return "Packing the bag";
}
int64_t shipPrice() {  // what your corners have room for, cheaper than any other way
    readOwn();
    int room = 0;
    for (const Own& o : g_own) if (o.on) room += std::max(0, kPocket - bagsAt(o));
    return room * rate(kGoods[best()].buy * 7 / 10);
}
int shipWait() { const int64_t at = num("shipped"); return at && at <= economy::dateNumber() ? std::max(0, 3 - (economy::dateNumber() - int(at))) : 0; }
std::string startShip() {
    if (step() < 5) return "Nobody trusts you with that yet";
    if (g_run.on || g_m.kind) return "One thing at a time";
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    if (!owned()) return "You have no corners to fill";
    if (const int d = shipWait()) return util::fmt("The next one comes in %d day%s", d, d == 1 ? "" : "s");
    const int64_t price = shipPrice();
    if (!price) return "Your corners are full";
    if (const std::string no = cantAfford(price); !no.empty()) return no;
    giveBack();
    if (!meetAt('k', 1200.f, 3500.f, "pill", meetName('k'))) return "Nobody can meet you here";
    if (!jobs::post("a shipment", [price, nr = g_meetNr] {
        if (nr != g_meetNr) return;
        std::string how;
        int64_t clean = 0;
        if (!charge(price, &how, &clean)) return meetOver(), util::notify("%s", how.c_str());
        holding(price, "", clean);
        util::log("dealer: a shipment for %lld", (long long)price);
        util::notify("Paid: %s, %s. The shipment waits in %s.", homes::moneyText(price).c_str(), how.c_str(), g_m.area.c_str());
    })) return meetOver(), "Try again in a moment";
    return "Making a call";
}

// ---- cleaning it ----
constexpr int kFee = 25;
int push() { return std::clamp(int(num("push")), 0, 2); }
int64_t capacity(int* places) { static const int k[] = {1, 2, 4}; return biz::washes(places) * k[push()]; }
std::string wash(const std::string& id) {
    const int64_t have = num("dirty"), v = id == "all" ? have : std::min(have, _atoi64(id.c_str()));
    if (v <= 0) return "There's nothing to clean";
    jobs::post("cleaning money", [v] {
        const int64_t now = std::min(v, num("dirty")), clean = now * (100 - kFee) / 100;
        if (now <= 0) return;
        put("dirty", num("dirty") - now), g_owed.add(clean), save();
        util::log("dealer: %lld cleaned at once, %lld left of it", (long long)now, (long long)clean);
        if (now >= 5000) crime::warmUp(int(std::min<int64_t>(8, now / 5000)));
        g_owed.pay("clean money", clean, [clean](const std::string& where) { util::notify("%s of clean money, %s", homes::moneyText(clean).c_str(), where.c_str()); });
    });
    return "Making a call";
}
}  // namespace

void earn(const char* label, int64_t v, const std::function<void(const std::string& where)>& then) {
    load();
    if (!config::may(config::Dirty)) {
        g_owed.add(v), save();
        return g_owed.pay(label, v, then);
    }
    put("dirty", num("dirty") + v), save();
    util::log("dealer: %s: %lld, dirty (%lld now)", label, (long long)v, (long long)num("dirty"));
    then("dirty money"), phone::touch();
}
std::string cantAfford(int64_t price) { load(); return homes::cantAfford(price - std::min(price, num("dirty"))); }
bool charge(int64_t price, std::string* how, int64_t* clean) {
    load();
    const int64_t d = std::min(price, num("dirty"));
    if (clean) *clean = price - d;
    if (price > d && !homes::charge(price - d, how)) return false;
    if (d > 0) put("dirty", num("dirty") - d), save(), *how = price > d ? "dirty money first, then " + *how : "dirty money";
    return true;
}
std::string fence() {
    load();
    const int64_t v = burglary::loot();
    if (v <= 0) return "";
    if (g_m.kind == 'f') return "The fence waits in " + g_m.area;
    if (g_m.kind || g_run.on) return "Finish what you have going first: then call the fence from the Burglary page";
    if (!meetAt('f', 350.f, 1400.f, "blip_cash", "The fence")) return "No fence near here: call one from the Burglary page later";
    return util::fmt("%s for what's in the bag: the fence waits in %s", homes::moneyText(v).c_str(), g_m.area.c_str());
}
bool found(int g) {
    load();
    if (g < 0 || g >= kKinds || allBags() >= kPocket || !config::may(config::Deals)) return false;
    setBags(g, bags(g) + 1), save(), phone::touch();
    return true;
}
int seized(int percent, int64_t* dirty) {
    load();
    const int n = allBags() + (g_run.on ? kStops - g_run.stop : 0) + (g_big.pays ? 10 : 0);
    if (g_corner.on) closeCorner("", false);
    if (g_run.on) runOver("arrested");
    if (g_m.kind != 'k' && (g_big.pays || g_m.kind)) g_big = Big{}, g_order = Order{}, meetOver(), holding(0);  // (a shipment you paid for goes on waiting: it wasn't on you)
    for (int g = 0; g < kKinds; ++g) setBags(g, 0);
    *dirty = num("dirty") * percent / 100 / 10 * 10;
    put("dirty", num("dirty") - *dirty), save(), phone::touch();
    return n;
}
void midnight(std::vector<std::string>*) {
    if (!config::part(config::Underworld)) return;  // (v1.30) switched off: it all waits, as you left it
    load();
    if (config::may(config::Deals)) nightOnCorners();
    int places = 0;
    const int64_t v = std::min(num("dirty"), capacity(&places));
    if (v <= 0) return;
    put("dirty", num("dirty") - v), g_owed.add(v), save();
    if (push()) crime::warmUp(push() == 1 ? 6 : 15);
    util::log("dealer: %d places cleaned %lld, %lld left", places, (long long)v, (long long)num("dirty"));
    g_owed.pay("clean money", v, [v, places](const std::string& where) {
        bank::tell("Vice Living", util::fmt("%s of dirty money came out clean through your %d business%s, %s", homes::moneyText(v).c_str(), places, places == 1 ? "" : "es", where.c_str()), "");
    });
}
bool isThem(const Entity& e) {
    if (!e.valid()) return false;
    const auto is = [&](const Ped& p) { return p.a == e.a && p.b == e.b; };
    return is(g_c.p) || is(g_m.p) || std::any_of(g_m.more.begin(), g_m.more.end(), is) || std::any_of(g_gang.p.begin(), g_gang.p.end(), is) || std::any_of(std::begin(g_own), std::end(g_own), [&](const Own& o) { return is(o.p); }) || std::any_of(g_done.begin(), g_done.end(), [&](const auto& d) { return is(d.first); });
}
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold) {
    if (g_dealing) return false;
    if (g_corner.on && g_c.at == 2 && game::exists(g_c.p)) {
        *at = me;  // (beside you: the camera may look anywhere)
        *label = util::fmt("Wants %s: %s%s", kGoods[g_c.good].one, homes::moneyText(g_c.pays).c_str(), g_c.nosy ? ", and asks a lot of questions" : "");
        *tap = "Sell it", *hold = g_c.more ? "" : "Ask for more";
        return true;
    }
    if (const int i = g_ownRead && config::may(config::Deals) ? cornerNear(me, 3.2f) : -1; i >= 0 && !(g_m.kind && flat(me, g_m.to) < 6.f)) {
        const Own& o = g_own[i];
        *at = me, hold->clear(), tap->clear();
        if (o.gang) {
            if (g_gang.n != i || g_gang.angry) return false;
            *label = "They want your corner", *tap = "Tell them to leave", *hold = "Pay them " + homes::moneyText(payOff());
            return true;
        }
        if (!allBags()) return false;
        *label = util::fmt("Your corner: %d bags left", bagsAt(o)), *tap = "Give them your bags";
        return true;
    }
    if (!g_m.kind) return false;
    if (g_m.kind == 'b' && !g_big.pays) return false;
    const bool there = ok(g_m.p);
    const Vector3 p = there ? game::coords(g_m.p) : g_m.to;
    if (flat(me, p) > (there ? 2.6f : 5.f) || std::fabs(me.z - p.z) > 4.f) return false;
    *at = me;  // (beside you: the camera may look anywhere)
    *label = g_m.kind == 's' ? util::fmt("%d bags: %s", g_order.n, homes::moneyText(g_order.price).c_str()) : g_m.kind == 'p' ? std::string("The package") : g_m.kind == 'b' ? "The buyers: " + homes::moneyText(g_big.pays) : g_m.kind == 'k' ? std::string("The shipment") : g_m.kind == 'f' ? "The fence: " + homes::moneyText(burglary::loot()) : util::fmt("Stop %d of %d", g_run.stop + 1, kStops);
    *tap = g_m.fought ? "Take the money" : g_m.kind == 's' ? "Buy them" : g_m.kind == 'p' || g_m.kind == 'k' ? "Take it" : "Hand it over", hold->clear();
    return true;
}
void use(bool hold) {
    if (g_corner.on && g_c.at == 2) return hold ? haggle() : sell();
    const Vector3 me = game::coords(game::me());
    if (const int i = g_ownRead && config::may(config::Deals) ? cornerNear(me, 3.2f) : -1; i >= 0 && !(g_m.kind && flat(me, g_m.to) < 6.f)) return useCorner(i, hold);
    if (!hold) meet();
}
void tick(double now) {
    if (!config::part(config::Underworld)) return;
    static double next = 0, look = 0;
    if (now < next) return;
    next = now + 0.2;
    load();
    static bool wasLoading = false;
    if (!parts::settled()) { wasLoading = true; return; }
    if (std::exchange(wasLoading, false)) {  // a save was loaded: whoever was there isn't any more
        const bool was = g_corner.on || g_m.kind;
        // (or somebody else was played for a while: then they are all still there, and would stay for good)
        customerGoes();
        std::vector<Ped> left = g_m.more;
        left.push_back(g_m.p), left.insert(left.end(), g_gang.p.begin(), g_gang.p.end());
        for (Own& o : g_own) left.push_back(o.p), o.p = Ped{};
        for (Ped& p : left) if (p.valid() && game::exists(p)) game::deleteEntity(p);
        g_c = Customer{}, g_corner = Corner{}, g_run = Run{}, g_order = Order{}, g_big = Big{}, g_m.mark.off(), g_m = Meet{}, ++g_meetNr, g_gang = Gang{}, g_ownRead = false;
        for (auto& d : g_done) if (game::exists(d.first)) game::deleteEntity(d.first);
        for (auto& k : g_carried) if (game::exists(k.o)) game::deleteEntity(k.o);
        g_done.clear(), g_served.clear(), g_carried.clear();
        if (was) phone::touch();
    }
    carriedTick(now);
    if (!game::exists(game::me()) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (now > look) {
        look = now + 4, g_owed.look();
        if (!economy::freshOn()) {  // what a career from nothing had goes with it
            std::vector<std::string> old;
            for (const auto& kv : g_ini.kv) if (kv.first.rfind("fresh.", 0) == 0 && !kv.second.empty()) old.push_back(kv.first);
            for (const std::string& k : old) g_ini.set(k, "");
            if (!old.empty()) save();
        }
        static bool fresh = economy::freshOn();
        if (fresh != economy::freshOn()) { fresh = !fresh; for (Own& o : g_own) sellerGone(o); gangGone(), g_ownRead = false, giveBack(); }  // another set of corners
    }
    if ((g_corner.on || (g_m.kind && g_m.kind != 'f')) && !config::may(config::Deals)) closeCorner("", false), runOver("switched off"), g_order = Order{}, g_big = Big{};  // (what was held comes back below)
    if (g_m.kind == 'f' && (!config::may(config::BreakIns) || burglary::loot() <= 0)) meetOver();
    if (static double held = 0; now > held) { held = now + 1; if (!g_m.kind && !g_dealing) giveBack(); }
    cornerTick(now), meetTick(now);
    const bool deals = config::may(config::Deals), folks = deals && config::may(config::People);
    static bool stood = true;
    if (!folks && stood) { for (Own& o : g_own) sellerGone(o); gangGone(); }  // switched off: nobody of ours stays on the street, and no mark on the map
    stood = folks;
    if (deals) ownTick(now);
}
std::string phoneJson() {
    load();
    const int s = step();
    const Step& at = kSteps[s - 1];
    int places = 0;
    const int64_t cap = capacity(&places);
    std::string o = util::fmt("\"deal\":{\"on\":%s,\"people\":%s,\"step\":%d,\"name\":%s,\"what\":%s,\"n\":%lld,\"goal\":%d,\"pocket\":%d,\"goods\":[", config::may(config::Deals) ? "true" : "false", config::may(config::People) ? "true" : "false", s, phone::js(at.name).c_str(),
                              phone::js(at.what).c_str(), (long long)(at.goal ? num(std::string("n.") + at.key) : 0), at.goal, kPocket);
    for (int g = 0; g < kKinds; ++g)
        o += util::fmt("%s[%s,%s,%d,%lld,%lld,%d]", g ? "," : "", phone::js(kGoods[g].id).c_str(), phone::js(kGoods[g].name).c_str(), bags(g), (long long)rate(kGoods[g].buy), (long long)rate(kGoods[g].street), kGoods[g].step <= s ? 1 : 0);
    o += util::fmt("],\"corner\":%s,\"sold\":%d,\"made\":%lld,\"meet\":%s,\"run\":%d,\"stops\":%d", g_corner.on ? phone::js(g_corner.area).c_str() : "\"\"", g_corner.sold, (long long)g_corner.made,
                   phone::js(!g_m.kind ? std::string() : g_m.kind == 'f' ? "The fence waits in " + g_m.area : g_m.kind == 's' ? "Your order waits in " + g_m.area : g_m.kind == 'p' ? "The package waits in " + g_m.area : g_m.kind == 'b' ? "The buyers wait in " + g_m.area : g_m.kind == 'k' ? "The shipment waits in " + g_m.area : util::fmt("Stop %d of %d: %s", g_run.stop + 1, kStops, g_m.area.c_str())).c_str(), g_run.on ? 1 : 0, kStops);
    readOwn();
    std::string from;
    const int64_t goods = s >= 4 ? crime::fullest(&from) : 0;
    o += util::fmt(",\"most\":%d,\"hire\":%lld,\"send\":%lld,\"sendWhat\":%s,\"big\":[%lld,%lld,%lld,%lld],\"ship\":[%lld,%d],\"own\":[", mostCorners(), (long long)rate(600), (long long)(rate(kGoods[best()].buy * 13 / 10) * 10), phone::js(kGoods[best()].name).c_str(),
                   (long long)rate(6000), (long long)rate(10000), (long long)goods, (long long)(std::min(goods, rate(30000)) * 135 / 100 / 10 * 10), (long long)shipPrice(), shipWait());
    bool any = false;
    for (int i = 0; i < 8; ++i) if (const Own& c = g_own[i]; c.on) o += util::fmt("%s[%d,%s,%d,%d,%lld,%d]", any ? "," : "", i, phone::js(c.area).c_str(), bagsAt(c), c.last, (long long)c.money, c.gang ? 1 : 0), any = true;
    o += "]";
    return o + util::fmt(",\"dirtyOn\":%s,\"dirty\":%lld,\"cap\":%lld,\"places\":%d,\"push\":%d,\"fee\":%d}", config::may(config::Dirty) || num("dirty") > 0 ? "true" : "false", (long long)num("dirty"), (long long)cap, places, push(), kFee);
}
std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (act == "wash") return wash(id);
    if (act == "push") { put("push", (push() + 1) % 3), save(), phone::touch(); return push() == 0 ? "Careful: no questions asked" : push() == 1 ? "Twice as much a night, and some Heat" : "All they can, and a lot of Heat"; }
    if (!config::may(config::Deals)) return "Switched off: see Playing on a Server in the settings";
    if (act == "order") return order(id);
    if (act == "corner") return startCorner();
    if (act == "run") return startRun();
    if (act == "hire") return hire();
    if (act == "supply") return sendBags(id);
    if (act == "letgo") return letGoOf(id);
    if (act == "big") return startBig(id);
    if (act == "ship") return startShip();
    if (act == "map") {
        int i;
        Own* o = ownOf(id, &i);
        if (!o) return "That corner isn't yours";
        o->shown = !o->shown;
        return o->shown ? "It's on the map" : "Off the map again";
    }
    if (act == "stop") {
        if (g_corner.on) { closeCorner("You called it a day."); return "You're off the corner"; }
        if (g_run.on) { runOver("called off"); return "The run is off"; }
        if (g_m.kind == 'b' && g_big.pays) {  // the goods go back to where they came from; a bag you paid for is money again
            const Big b = std::exchange(g_big, Big{});
            meetOver();
            const int64_t clean = std::clamp<int64_t>(num("held.clean"), 0, b.goods);
            if (b.from.empty()) holding(0), refund((b.goods - clean) * 80 / 100, clean * 80 / 100), save();
            else giveBack(false);  // (a hideout you gave up meanwhile: their worth instead)
            phone::touch();
            return b.from.empty() ? "Called off. You get 80% back for the bag" : "Called off. The goods are back at the hideout";
        }
        if (g_m.kind == 'k') return "It's paid for: better go and get it";
        if (g_m.kind) { g_order = Order{}, meetOver(), phone::touch(); return "Called off"; }
        return "Nothing is going on";
    }
    return "Unknown request";
}
std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "act") { const size_t sp = arg.find(' '); return phoneAct(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    if (sub == "json") return phoneJson();
    if (sub == "pose") { sscanf_s(arg.c_str(), "%f %f %f %f %f %f", &g_pose.dist, &g_pose.side, &g_pose.lead, &g_pose.out, &g_pose.over, &g_pose.gone); return util::fmt("dist %.2f side %.2f lead %.2f out %.2f over %.2f gone %.2f", g_pose.dist, g_pose.side, g_pose.lead, g_pose.out, g_pose.over, g_pose.gone); }
    if (sub == "bags") { const auto f = util::split(arg, ' '); for (int g = 0; g < kKinds; ++g) if (!f.empty() && f[0] == kGoods[g].id) setBags(g, f.size() > 1 ? atoi(f[1].c_str()) : 10); save(), phone::touch(); return util::fmt("%d bags", allBags()); }
    if (sub == "step") { put("step", atoi(arg.c_str())), save(), phone::touch(); return util::fmt("step %d", step()); }
    if (sub == "dirty") { put("dirty", _atoi64(arg.c_str())), save(), phone::touch(); return util::fmt("%lld dirty", (long long)num("dirty")); }
    if (sub == "use") { use(arg == "hold"); return "pressed"; }
    if (sub == "who") { bool cops = false; std::string s; somebody(game::coords(game::me()), &cops, &s); return s + (cops ? "; police too" : ""); }
    if (sub == "street") {  // onto the pavement nearest to X Y (tests)
        Vector3 to{};
        if (sscanf_s(arg.c_str(), "%f %f %f", &to.x, &to.y, &to.z) < 2) return "street X Y [Z]";
        alignas(16) Vector3 at{};
        if (!PATHFIND::GET_SAFE_COORD_FOR_PED(to, TRUE, reinterpret_cast<Any>(&at), 0)) return "no pavement known there: the streets around you only";
        return util::fmt("%.1f %.1f %.1f: %s", at.x, at.y, at.z, jobs::post("a trip", [at] {
            teleport::Request r;
            r.to = at, r.mode = teleport::Mode::Exact, r.label = "a trip", r.remember = false;
            teleport::land(r);
        }) ? "going" : "busy");
    }
    if (sub == "take") {  // take 0-3: other ways of taking it (tests)
        static const char* const k[] = {HANDOVER "receive@partial@stand@from_stand@hold_rh_mid@rh", HANDOVER "receive@partial@stand@pocket@rh", HANDOVER "receive@partial@stand@from_stand@hold_lh_mid@lh", HANDOVER "receive@partial@stand@pocket@lh"};
        return kTake = k[atoi(arg.c_str()) & 3];
    }
    if (sub == "now") {  // whoever comes over is here at once, and patient (tests)
        if (!game::exists(g_c.p)) return "nobody is on their way";
        const Vector3 to = game::offset(game::me(), 0.f, 1.3f, 0.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_c.p, to, FALSE, FALSE, FALSE, 0.f);
        g_c.at = 2, g_c.since = util::now() + 60, g_c.nosy = false;
        engine::ped::clearTasks(H(g_c.p), false);
        return "here";
    }
    if (sub == "cam") {  // a camera beside the two of you (tests); cam off
        static int cam = -1;
        const float side = arg.empty() ? 2.6f : float(atof(arg.c_str()));
        jobs::post("a camera", [on = arg != "off", side] {
            if (cam >= 0) CAM::DESTROY_CAM(cam, FALSE), cam = -1;
            if (!on) return void(CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0));
            const Ped me = game::me();
            const Vector3 at = game::offset(me, side, 0.5f, 0.35f), to = game::offset(me, 0.f, 0.5f, 0.1f);
            const float ax = to.x - at.x, ay = to.y - at.y, az = to.z - at.z, k = game::rotUnitsKnown() && game::rotIsDegrees() ? 57.2957795f : 1.f;
            cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
            CAM::SET_CAM_COORD(cam, at, FALSE), CAM::SET_CAM_ROT(cam, game::vec(std::atan2(az, std::hypot(ax, ay)) * k, 0.f, std::atan2(-ax, ay) * k), 2, FALSE);
            CAM::SET_CAM_FOV(cam, 50.f), CAM::SET_CAM_ACTIVE(cam, TRUE), CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
        });
        return "looking";
    }
    if (sub == "nosy") { g_c.nosy = arg != "0"; return "as you say"; }
    if (sub == "trap") { g_m.trap = arg != "0"; return "as you say"; }
    if (sub == "go") {  // beside whoever waits, or the place itself (tests)
        if (!g_m.kind || teleport::busy()) return "nobody waits";
        const Vector3 to = ok(g_m.p) ? game::offset(g_m.p, 0.f, 1.3f, 0.f) : g_m.to;
        const bool far_ = !ok(g_m.p) && flat(to, game::coords(game::me())) > 60.f;
        return jobs::post("a trip", [to, far_] {
            teleport::Request r;
            r.to = far_ ? game::vec(to.x + 22.f, to.y, to.z) : to, r.mode = teleport::Mode::Ground, r.label = "a trip", r.remember = false;
            util::log("dealer: the trip %s", teleport::land(r).ok ? "landed" : "found no ground");
        }) ? "going" : "busy";
    }
    if (sub == "night") { nightOnCorners(); return "midnight on the corners"; }
    if (sub == "gang") { int i; Own* o = ownOf(arg, &i); if (!o) return "no such corner"; o->gang = std::max(1, economy::dateNumber()), sellerGone(*o), writeOwn(i), save(), phone::touch(); return "they lean on it"; }
    if (sub == "win") {  // whoever stands against you goes down (tests)
        int n = 0;
        for (const auto* l : {&g_gang.p, &g_m.more}) for (const Ped& p : *l) if (ok(p)) engine::entity::setHealthBy(H(p), 0, H(game::me())), ++n;
        if (g_m.fought && ok(g_m.p)) engine::entity::setHealthBy(H(g_m.p), 0, H(game::me())), ++n;
        return util::fmt("%d down", n);
    }
    if (sub == "own") { readOwn(); std::string s; for (int i = 0; i < 8; ++i) if (const Own& o = g_own[i]; o.on) s += util::fmt("%d %s %.1f %.1f %.1f, %d bags, last %d %lld, %s, seller %d; ", i, o.area.c_str(), o.at.x, o.at.y, o.at.z, bagsAt(o), o.last, (long long)o.money, o.gang ? "a gang" : "free", ok(o.p)); return s.empty() ? "no corners" : s; }
    if (sub == "forget") { closeCorner("", false), runOver("forgotten"), g_order = Order{}, g_big = Big{}, g_spent.clear(), g_served.clear(), g_ini = util::Ini{};
        for (Own& o : g_own) sellerGone(o);
        gangGone(), g_ownRead = false; DeleteFileW(path().c_str()); phone::touch(); return "forgotten"; }
    std::string s = util::fmt("step %d, %d bags, %lld dirty; corner %s", step(), allBags(), (long long)num("dirty"), g_corner.on ? "on" : "off");
    if (g_c.at) s += util::fmt("; customer %s, %.1f m, %lld%s", g_c.at == 1 ? "comes" : g_c.at == 2 ? "waits" : "deals", game::exists(g_c.p) ? flat(game::coords(g_c.p), game::coords(game::me())) : -1.f, (long long)g_c.pays, g_c.nosy ? ", nosy" : "");
    if (g_m.kind) s += util::fmt("; meeting %c at %.1f %.1f %.1f, %.0f m, %s", g_m.kind, g_m.to.x, g_m.to.y, g_m.to.z, flat(g_m.to, game::coords(game::me())), ok(g_m.p) ? "they're there" : "nobody there yet");
    if (g_run.on) s += util::fmt("; run stop %d, %.0f s left", g_run.stop + 1, g_run.left);
    if (!g_corner.on) { bool cops = false; const Ped p = somebody(game::coords(game::me()), &cops); s += util::fmt("; %s around%s", p.valid() ? "somebody" : "nobody", cops ? ", police too" : ""); }
    return s;
}
}  // namespace dealer
