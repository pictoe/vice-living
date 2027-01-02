// Vice Living - organized crime (v1.24): the Underworld app. The game has 35 gang hideouts, each with its own people, cash and product;
// once one is robbed nothing more happens there. So: clear one out, and it's yours to run.
//
//   Operations  a hideout you took over makes product every day, four days' worth at most. Take it to a buyer yourself (the full
//               price, and now and then somebody tells the police) or send somebody (60%).
//   Car orders  three cars a day that a buyer wants, picked from what really drives around where you've been. Steal one anywhere,
//               leave it at the garage on the map.
//   Protection  up to six shops pay you every night. The owner comes out for a word when you turn up (trouble.cpp). Now and then
//               one doesn't pay: go and ask.
//   Heat        0 to 100. Every job adds, every day takes some off. Over 20, an operation can be raided at midnight.
//
// The game fills most hideouts with its own armed people as you come near. Where it has nobody (some fill only in a mission), a hideout
// you marked on the map gets a crew from us: the same models, at the places its layout gives them. At a hideout that's yours the people
// are on your side. The loot and the missions there stay the game's.
// crime.ini: lawyer (1: paid every night), op.<hideout>, stock.<hideout>, back.<hideout> (the date its old crew came back), map.<hideout>, shop.<place>, late.<place>, heat, day, order.*, seen.*
#include "lang.h"
#include "config.h"
#include "worlds.h"
#include "crime.h"
#include "standing.h"
#include "career.h"
#include "burglary.h"
#include "cleaner.h"
#include "dealer.h"
#include "owed.h"
#include "engine.h"
#include "labels.h"
#include "mark.h"
#include "parts.h"
#include "story.h"
#include "doors.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>

namespace economy { int dateNumber(); int incomePercent(); int mode(); }
namespace homes { std::string moneyText(int64_t v); std::string payBack(int64_t amount); std::string cantAfford(int64_t price); bool charge(int64_t price, std::string* how); }
namespace biz {
int placeCount(); std::string placeName(int i); std::string placeId(int i); std::string placeArea(int i); Vector3 placeAt(int i); int64_t placeWorth(int i);
int indexOf(const std::string& id); bool isYours(const std::string& id); bool isBank(const std::string& name); std::string shutOne(int days);
}
namespace trouble { bool visitShop(int i, bool late); int shopNow(); }
namespace garage { void takeAway(const Vehicle& v); bool isMine(const Vehicle& v); bool gameRegistered(const Vehicle& v); int64_t listPrice(uint64_t key); }
namespace garages { std::vector<std::pair<Vector3, std::string>> houseFronts(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace phone { std::string js(const std::string& s); void touch(); }

namespace crime {
namespace {
std::string areaAt(const Vector3& p);
constexpr int kDays = 4, kShops = 6, kOrders = 3, kSeen = 60;
struct Stand { Vector3 at{}; float way = 0; };
struct Hideout { std::string id, crew, kind, name, area, about; Vector3 at{}; int64_t setup = 0, day = 0; std::vector<std::string> people; std::vector<Stand> spots; int blip = 0; bool mine = false; };
std::vector<Hideout> g_all;
util::Ini g_ini;
bool g_loaded = false;
std::mt19937 g_rng{GetTickCount() ^ 0xC21Eu};

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
std::wstring path() { return worlds::dir() + L"crime.ini"; }
void save() { g_ini.save(path(), "Vice Living: the Underworld app (hideouts you run, shops you protect, heat)"); }
Owed g_owed{g_ini, save};
void load() {
    if (g_loaded) return;
    g_loaded = true;
    g_ini.load(path());
    for (const std::string& raw : util::readLines(util::dataDir() + L"hideouts.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 11) continue;
        Hideout h;
        h.id = f[0], h.at = game::vec(strtof(f[1].c_str(), nullptr), strtof(f[2].c_str(), nullptr), strtof(f[3].c_str(), nullptr));
        h.crew = f[4], h.kind = f[5], h.name = f[6], h.area = f[7], h.setup = _atoi64(f[8].c_str()), h.day = _atoi64(f[9].c_str()), h.about = f[10];
        if (f.size() > 12) {
            h.people = util::split(f[11], ',');
            for (const std::string& s : util::split(f[12], ';')) {
                Stand p;
                if (sscanf_s(s.c_str(), "%f %f %f %f", &p.at.x, &p.at.y, &p.at.z, &p.way) == 4) h.spots.push_back(p);
            }
        }
        g_all.push_back(h);
    }
    util::log("crime: %zu hideouts", g_all.size());
}
bool runs(const Hideout& h) { return g_ini.geti("op." + h.id, 0) == 1 && !career::rests("op." + h.id); }
bool back(const Hideout& h) { return g_ini.geti("back." + h.id, 0) > 0 && runs(h); }  // its old crew stands there again (v1.28)
int64_t stockOf(const Hideout& h) { return _atoi64(g_ini.get("stock." + h.id, "0").c_str()); }
int64_t dayOf(const Hideout& h) { return h.day * economy::incomePercent() / 100 / 100 * 100; }
Hideout* find(const std::string& id) { for (Hideout& h : g_all) if (h.id == id) return &h; return nullptr; }

int heat() { return std::clamp(g_ini.geti("heat", 0), 0, 100); }
void warm(int d) { g_ini.seti("heat", std::clamp(heat() + d, 0, 100)), save(); }
int64_t bribe() { return std::max(500, heat() * 100); }
bool police() { return PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0; }

// ---- markers ----
void updateBlips() {
    if (!engine::blips::available()) return;
    labels::dropOldMarkers();
    for (Hideout& h : g_all) {
        const bool mine = runs(h) && !back(h), want = mine || back(h) || g_ini.geti("map." + h.id, 0) == 1;
        if (h.blip && engine::blips::exists(h.blip) && (!want || mine != h.mine)) engine::blips::remove(h.blip), h.blip = 0;
        if (h.blip && !engine::blips::exists(h.blip)) h.blip = 0;
        if (!want || h.blip) continue;
        h.mine = mine;
        h.blip = engine::blips::addAt(engine::Vec3{h.at.x, h.at.y, h.at.z}, mine ? util::joaat("blip_style_safehouse") : labels::goThere(labels::kPill));
        engine::blips::setIcon(h.blip, labels::kPill);
        engine::blips::setScale(h.blip, 0.7f);
        labels::nameBlip(h.blip, "hide_" + h.id, mine ? h.name : back(h) ? "They want it back: " + h.name : "Hideout: " + h.name);
    }
}
// A driveway between lo and hi metres away (any car gets there), the area in *area
bool driveway(const Vector3& from, float lo, float hi, Vector3* to, std::string* area) {
    const auto fronts = garages::houseFronts();
    std::vector<size_t> can;
    for (float reach : {hi, hi * 2.f, hi * 5.f}) {
        for (size_t k = 0; k < fronts.size(); ++k) if (const float d = flat(fronts[k].first, from); d >= lo && d <= reach) can.push_back(k);
        if (!can.empty()) break;
    }
    if (can.empty()) return false;
    const auto& f = fronts[can[g_rng() % can.size()]];
    *to = f.first, *area = f.second;
    return true;
}

// ---- taking a hideout over ----
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
std::vector<Ped> g_crew;     // people of ours standing at a hideout
std::string g_crewAt;        // which one
bool g_crewMine = false, g_making = false, g_angry = false;
int g_visit = 0;
bool ofUs(const Entity& e) { return std::any_of(g_crew.begin(), g_crew.end(), [&](const Ped& p) { return p.a == e.a && p.b == e.b; }); }
// The sides the game's gangs and criminals are on (their relationship groups, read at the hideouts themselves)
bool gangSide(uint32_t s) {
    static const uint32_t k[] = {0xB94FC338u /* "criminal" */, 0x35ABD691u /* San4San */, 0x2B2C5C38u /* Guardia */, 0x701A77A4u /* PTT */, 0xCC7D7358u /* Kolt */, 0x8C74960Fu /* Final Chapter */, 0xB85C6736u /* Kingfishers, gun runners */};
    return std::find(std::begin(k), std::end(k), s) != std::end(k);
}
// Somebody who belongs to a hideout: by their side, or by their model (the independent ones each have a side of their own)
bool theirs(const Ped& p) {
    const uint32_t side = engine::ped::side(H(p));
    if (side == util::joaat("cop") || side == util::joaat("player")) return false;
    if (gangSide(side)) return true;
    const models::Model* m = models::find(models::PEDS, game::modelOf(p));
    return m && (m->category.rfind("Gangs", 0) == 0 || m->category.rfind("Criminals", 0) == 0);
}
// Who still stands there: anybody of a gang or a guard, or fighting you, within 45 m. down: the ones who don't any more
struct Stood { Ped p; bool down = false; };
std::vector<Stood> g_stood;  // the ones we saw standing at the hideout you're at (the game's list of people leaves the fallen out)
int guardsNear(const Vector3& at, bool note = false) {
    int n = 0;
    const Ped me = game::me();
    for (const Ped& p : game::nearbyPeds(120.f, 80)) {
        if (!game::exists(p) || p == me || p == game::basePed() || flat(game::coords(p), at) > 45.f || (game::spawnedByKerosene(p) && !ofUs(p))) continue;
        const uint32_t side = engine::ped::side(H(p));
        if (side == util::joaat("cop") || side == util::joaat("player")) continue;
        if (!ofUs(p) && !theirs(p) && !engine::ped::inCombatWith(H(p), H(me))) continue;
        if (ENTITY::IS_ENTITY_DEAD(p) || engine::ped::isDown(H(p))) continue;
        ++n;
        if (note && g_stood.size() < 80 && std::none_of(g_stood.begin(), g_stood.end(), [&](const Stood& s) { return s.p.a == p.a && s.p.b == p.b; })) g_stood.push_back({p});
    }
    return n;
}
bool cleared(const Hideout& h) { return g_ini.geti("clear." + h.id, 0) == economy::dateNumber(); }
void sendAway() {  // ours go once nobody looks (the same way as the handed over cars)
    for (Ped& p : g_crew) if (game::exists(p)) game::deleteEntity(p);
    g_crew.clear(), g_crewAt.clear(), g_angry = false, ++g_visit;
}
double g_crewNext = 0;
void bringCrew(const Hideout& h, bool mine) {
    if (util::now() < g_crewNext || g_making || h.people.empty() || h.spots.empty()) return;
    g_crewAt = h.id, g_crewMine = mine, g_angry = false;
    const int visit = ++g_visit;
    if (!jobs::post("a crew", [id = h.id, people = h.people, spots = h.spots, mine, visit, held = parts::held(g_making)] {
        bool beside = false;
        const size_t most = std::min<size_t>(mine ? 3 : 6, spots.size());
        for (size_t k = 0; k < most && visit == g_visit; ++k) {
            if (flat(game::vec(spots[k].at.x, spots[k].at.y, 0), game::coords(game::me())) < 8.f) { beside = true; continue; }  // not out of thin air beside you
            const uint64_t key = util::modelKey(people[k % people.size()].c_str());
            Ped p;
            std::string why;
            if (!game::loadModel(key, 6000) || !config::person(key, game::vec(spots[k].at.x, spots[k].at.y, spots[k].at.z + 0.05f), spots[k].way, &p, &why)) { util::log("crime: one didn't come: %s", why.c_str()); continue; }
            if (visit != g_visit) { game::deleteEntity(p); break; }
            engine::entity::keep(H(p)), engine::ped::ignoreEvents(H(p));
            ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
            parts::made(p.a, p.b, key);
            WAIT(0);
            if (visit != g_visit) { game::deleteEntity(p); break; }
            if (!mine && k % 2 == 0) engine::ped::giveWeaponSet(H(p), 0), engine::ped::setAim(H(p), 18, 60);
            TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, k % 2 ? 0x27800188u : 0x240964F6u, -1, TRUE, 0, -1.0f, FALSE);  // arms crossed, or waiting (as in trouble.cpp)
            g_crew.push_back(p);
            if (g_angry) engine::ped::clearTasks(H(p), true), engine::ped::fight(H(p), H(game::me()));  // the fight began before this one was there
        }
        util::log("crime: %zu people of ours at %s%s", g_crew.size(), id.c_str(), mine ? ", on your side" : "");
        if (visit != g_visit || !g_crew.empty()) return;
        if (beside) g_crewAt.clear(), g_crewNext = util::now() + 12;  // you stood right there: tried again in a while
        else if (!mine) g_ini.seti("clear." + id, economy::dateNumber()), g_ini.set("back." + id, ""), save();  // nobody could be put there: it's empty
    })) g_crewAt.clear();
}
void anger(const char* why) {
    if (g_angry || g_crewMine) return;
    g_angry = true;
    util::log("crime: a fight at %s (%s)", g_crewAt.c_str(), why);
    const Ped me = game::me();
    for (Ped& p : g_crew) if (game::exists(p) && !engine::ped::isDown(H(p))) engine::ped::clearTasks(H(p), true), engine::ped::fight(H(p), H(me));
}
void hideTick(double now) {
    static std::string here;
    static double since = 0, quiet = 0;
    static int most = 0;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    Hideout* h = nullptr;
    float d = 85.f;
    for (Hideout& q : g_all) if (const float e = flat(q.at, at); e < d && std::fabs(q.at.z - at.z) < 30.f) d = e, h = &q;
    if (!g_crewAt.empty() && !g_making) if (const Hideout* c = find(g_crewAt); !c || flat(c->at, at) > 140.f || c->id != (h ? h->id : c->id)) sendAway();
    if (!h) { here.clear(); return; }
    if (here != h->id) here = h->id, since = now, quiet = 0, most = 0, g_stood.clear();
    if (story::on()) { if (!g_crew.empty() && !g_making) sendAway(); since = now; return; }
    const bool again = back(*h), mine = g_ini.geti("op." + h->id, 0) == 1 && !again;
    if (mine) {  // yours: the game's own people there take your side
        if (career::rests("op." + h->id)) return;
        int n = 0;
        const uint32_t us = util::joaat("player");
        for (const Ped& p : game::nearbyPeds(90.f, 80)) {
            if (!game::exists(p) || p == me || ENTITY::IS_ENTITY_DEAD(p) || ofUs(p) || game::spawnedByKerosene(p) || flat(game::coords(p), h->at) > 50.f || ENTITY::IS_ENTITY_A_MISSION_ENTITY(p) == 0) continue;
            const uint32_t side = engine::ped::side(H(p));
            if (side == us) { ++n; continue; }
            if (!theirs(p)) continue;
            engine::ped::setSide(H(p), us), engine::ped::forgetTarget(H(p), H(me)), ++n;
            if (engine::ped::inCombatWith(H(p), H(me))) engine::ped::clearTasks(H(p), true);
        }
        most = std::max(most, n);
        if (!most && now - since > 12 && g_crew.empty() && !g_making && g_crewAt.empty()) bringCrew(*h, true);
        return;
    }
    const int n = guardsNear(h->at, true);
    int down = 0;
    for (Stood& s : g_stood) {
        if (!s.down && game::exists(s.p) && (ENTITY::IS_ENTITY_DEAD(s.p) || engine::ped::isDown(H(s.p)))) s.down = true;
        down += s.down;
    }
    most = std::max(most, n);
    if (cleared(*h) && !again) return;
    if (!most && !down && (again || g_ini.geti("map." + h->id, 0) == 1) && now - since > 12 && g_crew.empty() && !g_making && g_crewAt.empty()) return bringCrew(*h, false);  // (the game takes 3 to 9 s)
    if (!g_crew.empty() && !g_angry && !g_crewMine) {
        for (const Ped& p : g_crew) {
            if (!game::exists(p)) continue;
            if (engine::ped::isDown(H(p)) || engine::entity::damagedBy(H(p), H(me))) { anger("you hit one"); break; }
            if (game::dist(game::coords(p), at) < 9.f) { anger("you came too close"); break; }
        }
        if (!g_angry && engine::ped::isShooting(H(me)) && d < 50.f) anger("shots");
    }
    if (n || !down || !most || g_making) { quiet = 0; return; }
    if (quiet == 0) quiet = now;
    if (now - quiet < 2.5) return;
    if (again) {
        g_ini.set("back." + h->id, ""), warm(5), updateBlips(), phone::touch();
        util::log("crime: %s is yours again: %d down", h->id.c_str(), down);
        return util::notify("They won't be back soon: %s is yours", h->name.c_str());
    }
    g_ini.seti("clear." + h->id, economy::dateNumber()), g_ini.seti("map." + h->id, 1), warm(6);
    updateBlips(), phone::touch();
    util::log("crime: %s is cleared: %d down, %d at most", h->id.c_str(), down, most);
    util::notify("Nobody's left at %s. Take it over today: go to the middle of it, or use its page in the Underworld app.", h->name.c_str());
}
std::string take(Hideout& h) {
    if (g_ini.geti("op." + h.id, 0) == 1) return runs(h) ? "It's yours already" : career::restsText();
    if (flat(game::coords(game::me()), h.at) > 90.f) {
        g_ini.seti("map." + h.id, 1), save(), updateBlips();
        return "Go there first: it's on the map now";
    }
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    if (const int n = guardsNear(h.at); n > 0) return n == 1 ? std::string("One of their people is still standing") : util::fmt("%d of their people are still standing", n);
    if (!cleared(h)) {
        if (g_ini.geti("map." + h.id, 0) != 1) g_ini.seti("map." + h.id, 1), save(), updateBlips();
        return "Have a look around first: somebody runs this place";
    }
    if (const std::string no = dealer::cantAfford(h.setup); !no.empty()) return no;
    jobs::post("taking over", [id = h.id] {
        Hideout* const h = find(id);
        if (!h || g_ini.geti("op." + id, 0) == 1) return;
        std::string how;
        if (!dealer::charge(h->setup, &how)) return util::notify("Can't take over %s: %s", h->name.c_str(), how.c_str());
        g_ini.seti("op." + id, 1), g_ini.set("stock." + id, std::to_string(dayOf(*h))), g_ini.set("back." + id, ""), warm(10);
        util::log("crime: %s is taken over (%lld, %s)", id.c_str(), (long long)h->setup, how.c_str());
        career::did("hideout"), standing::did(areaAt(h->at), "hideout");
        updateBlips(), phone::touch();
        util::notify("%s works for you now (%s, %s). It makes %s of product a day, and there's a day's worth waiting.", h->name.c_str(), homes::moneyText(h->setup).c_str(), how.c_str(), homes::moneyText(dayOf(*h)).c_str());
    });
    return "Taking over " + h.name;
}

// ---- the goods to a buyer ----
struct Run { std::string op; Vector3 to{}; std::string area; int64_t value = 0; double spent = 0, seen = 0; float way = 0; bool told = false; Mark mark; } g_run;
// The buyer: somebody who stands at the garage when you get there, and leaves after the deal (or when it's off)
Ped g_buyer{};
bool g_buyerComing = false;
double g_buyerBye = 0;
void buyerLeaves(double now) {
    if (!g_buyer.valid() || g_buyerBye > 0) return;
    g_buyerBye = now + 40;
    if (game::exists(g_buyer) && !engine::ped::isDown(H(g_buyer))) engine::ped::clearTasks(H(g_buyer), false), TASK::TASK_WANDER_STANDARD(g_buyer, 0.f, 0);
}
void buyerTick(double now, float d) {
    if (g_buyer.valid()) {
        const bool here = game::exists(g_buyer);
        const float away = here ? game::dist(game::coords(g_buyer), game::coords(game::me())) : 999.f;
        if (!here || away > 150.f || (g_buyerBye > 0 && (now > g_buyerBye || away > 70.f))) { if (here) game::deleteEntity(g_buyer); g_buyer = Ped{}, g_buyerBye = 0; }
        return;
    }
    static double again = 0;
    if (g_run.op.empty() || d > 90.f || d < 12.f || g_buyerComing || now < again) return;
    again = now + 10;
    jobs::post("the buyer", [to = g_run.to, op = g_run.op, held = parts::held(g_buyerComing)] {
        static const char* const looks[] = {"a_m_x_aa_criminalcity_casual_mixed_mid_00", "a_m_x_aa_criminalcitycrime_casual_mixed_mid_00", "a_f_x_aa_criminalcity_mixed_mixed_mid_00"};
        const uint64_t key = util::modelKey(looks[g_rng() % 3]);
        Ped p;
        std::string why;
        const Vector3 me = game::coords(game::me());
        if (game::loadModel(key, 6000) && config::person(key, to, std::atan2(-(me.x - to.x), me.y - to.y), &p, &why)) {
            engine::entity::keep(H(p)), engine::ped::ignoreEvents(H(p));
            ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
            parts::made(p.a, p.b, key);
            WAIT(0);
            if (g_run.op != op) game::deleteEntity(p);
            else TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, 0x240964F6u, -1, TRUE, 0, -1.0f, FALSE), g_buyer = p, g_buyerBye = 0, util::log("crime: the buyer is there");
        } else util::log("crime: the buyer didn't come: %s", why.c_str());
    });
}
void backInStock() {  // a run that was cut short (a save, a reload, the game closed) loses nothing: crime.ini remembers what was in the trunk
    const std::string op = g_ini.get("run.op");
    const int64_t v = _atoi64(g_ini.get("run.value", "0").c_str());
    if (op.empty()) return;
    g_ini.set("run.op", ""), g_ini.set("run.value", "");
    if (g_ini.geti("op." + op, 0) == 1 && v > 0) g_ini.set("stock." + op, std::to_string(_atoi64(g_ini.get("stock." + op, "0").c_str()) + v)), util::log("crime: %lld of goods back at %s", (long long)v, op.c_str());
    save(), phone::touch();
}
void endRun(const char* why, bool back = false) {
    if (g_run.op.empty()) return;
    if (back) backInStock();
    else g_ini.set("run.op", ""), g_ini.set("run.value", ""), save();
    util::log("crime: the run for %s is over: %s", g_run.op.c_str(), why);
    g_run.mark.off(), g_run = Run{};
    phone::touch();
}
// A raid is told before it comes (v1.28): be there in time, take the goods, and get away with them.
struct Raid { std::string op; double left = 0, seen = 0; Mark mark; } g_raid;
void raidStart(Hideout& h, double secs = 0) {
    const float far_ = flat(h.at, game::coords(game::me()));
    g_raid.mark.off(), g_raid = Raid{}, g_raid.op = h.id, g_raid.left = secs > 0 ? secs : std::min(900.0, 150 + far_ / 14.0), g_raid.seen = util::now();
    util::log("crime: a raid on %s in %.0f s, %.0f m away", h.id.c_str(), g_raid.left, far_);
}
void raidOver(bool saved) {
    Hideout* const h = find(std::exchange(g_raid.op, ""));
    g_raid.mark.off(), g_raid = Raid{};
    if (h && !saved) {
        const int64_t lost = stockOf(*h);
        g_ini.set("stock." + h->id, "0"), warm(-20);
        util::log("crime: %s is raided: %lld gone", h->id.c_str(), (long long)lost);
        bank::tell("Vice Living", lost > 0 ? "The police raided " + h->name + ": " + homes::moneyText(lost) + " of product is gone" : "The police raided " + h->name + " and found nothing", "");
        if (flat(h->at, game::coords(game::me())) < 90.f) callPolice(2);
    }
    phone::touch();
}
void raidTick(double now) {
    if (g_raid.op.empty()) return;
    const Hideout* const h = find(g_raid.op);
    if (!h || !runs(*h)) return raidOver(true);
    if (!story::on()) g_raid.left -= std::clamp(now - g_raid.seen, 0.0, 2.0);
    g_raid.seen = now;
    if (g_raid.mark.blip && !engine::blips::exists(g_raid.mark.blip)) g_raid.mark.blip = 0;
    if (!g_raid.mark.blip) g_raid.mark.at(h->at, "star", "The police are coming", "raid_");
    if (g_raid.left <= 0) raidOver(false);
}
std::string sellYourself(Hideout& h, bool fromRaid = false) {
    if (!runs(h)) return "It isn't yours";
    if (back(h)) return "Their old crew stands there: send them away first";
    if (!g_run.op.empty()) return "Finish the run you're on first";
    const int64_t v = stockOf(h);
    if (v <= 0) return "Nothing is ready yet: it makes product every night";
    if (story::on()) return "Not during a mission";
    if (police() && !fromRaid) return "Lose the police first";
    Run r;
    if (!driveway(game::coords(game::me()), 1200.f, 3500.f, &r.to, &r.area)) return "No buyer near enough";
    r.op = h.id, r.value = v, r.seen = util::now(), r.way = flat(game::coords(game::me()), r.to);
    g_ini.set("stock." + h.id, "0"), g_ini.set("run.op", h.id), g_ini.set("run.value", std::to_string(v)), save();
    g_run = r;
    g_run.mark.at(r.to, "pill", "Buyer");
    util::log("crime: a run for %s: %lld to %s, %.0f m", h.id.c_str(), (long long)v, r.area.c_str(), r.way);
    util::notify("The goods are in your trunk: %s worth. The buyer waits at a garage in %s, %.1f km away.", homes::moneyText(v).c_str(), r.area.c_str(), r.way / 1000.f);
    phone::touch();
    return "The buyer waits in " + r.area;
}
std::string sendSomebody(Hideout& h) {
    if (!runs(h)) return "It isn't yours";
    if (back(h)) return "Their old crew stands there: send them away first";
    if (g_raid.op == h.id) return "Nobody goes there now: the police are coming";
    const int64_t v = stockOf(h) * 60 / 100 / 10 * 10;
    if (v <= 0) return "Nothing is ready yet: it makes product every night";
    g_ini.set("stock." + h.id, "0"), warm(2);
    dealer::earn("sold", v, [v, name = h.name](const std::string& where) { util::notify("The goods from %s are sold: %s for you, %s", name.c_str(), homes::moneyText(v).c_str(), where.c_str()); });
    util::log("crime: somebody sells for %s: %lld", h.id.c_str(), (long long)v);
    return "Somebody is on their way";
}
void runTick(double now) {
    const Ped me = game::me();
    const float d = g_run.op.empty() ? 9999.f : flat(game::coords(me), g_run.to);
    buyerTick(now, d);
    if (g_run.op.empty()) return buyerLeaves(now);
    if (ENTITY::IS_ENTITY_DEAD(me)) { util::notify("The goods are gone: %s lost", homes::moneyText(g_run.value).c_str()); return endRun("you went down"); }
    if (!story::on()) g_run.spent += std::clamp(now - g_run.seen, 0.0, 2.0);  // only time you had: no missions, no pauses
    g_run.seen = now;
    if (g_run.spent > 25 * 60) { util::notify("The buyer didn't wait any longer: the goods are lost"); return endRun("too late"); }
    if (g_run.mark.blip && !engine::blips::exists(g_run.mark.blip)) g_run.mark.blip = 0;
    if (!g_run.mark.blip) g_run.mark.at(g_run.to, "pill", "Buyer");
    if (!g_run.told && d < g_run.way / 2) {  // halfway: did somebody talk?
        g_run.told = true;
        if (!story::on() && !police() && int(g_rng() % 100) < 20 + heat() / 3) {
            util::log("crime: somebody talked (heat %d)", heat());
            if (config::may(config::Police)) util::notify("Somebody talked: the police know what's in your trunk! Lose them first.");
            callPolice(heat() > 60 ? 3 : 2);
        }
    }
}

// ---- car orders ----
struct Seen { int n = 0; std::string area; };
std::map<uint64_t, Seen> g_seen;
bool g_seenIn = false, g_seenNew = false;
struct Order { uint64_t key = 0; std::string name, area; int64_t pay = 0; bool done = false; };
std::vector<Order> g_orders;
int g_orderDate = -1;
struct Hot { Vehicle v{}; int order = -1; Vector3 to{}; std::string area; bool out = false, told = false; double left = 0; Mark mark; } g_hot;
std::vector<Vehicle> g_gone;  // handed over: taken away once you've walked off

void seenIn() {
    if (std::exchange(g_seenIn, true)) return;
    for (const auto& kv : g_ini.kv) {
        if (kv.first.rfind("seen.", 0) != 0) continue;
        const std::vector<std::string> f = util::split(kv.second, '|');
        if (f.size() == 2) g_seen[std::strtoull(kv.first.c_str() + 5, nullptr, 16)] = {atoi(f[0].c_str()), f[1]};
    }
}
std::string areaAt(const Vector3& p) {
    std::string a;
    float best = 1e9f;
    for (int i = 0; i < biz::placeCount(); ++i) if (const float d = flat(biz::placeAt(i), p); d < best) best = d, a = biz::placeArea(i);
    return a;
}
void lookAround() {  // one vehicle of the street a time: what drives around here is what a buyer can ask for
    seenIn();
    const std::vector<doors::PoolVeh> v = doors::poolVehicles();
    if (v.empty()) return;
    const doors::PoolVeh& c = v[g_rng() % v.size()];
    if (flat(c.at, game::coords(game::me())) > 250.f) return;
    const models::Model* m = models::find(models::VEHICLES, c.model);
    if (!m) return;
    for (const char* no : {"Boats", "Planes", "Helicopters", "Trailers", "Trains", "Emergency", "Military", "Motorcycles & Bicycles"}) if (m->category == no) return;
    if (garage::listPrice(c.model) < 4000) return;
    auto it = g_seen.find(c.model);
    if (it == g_seen.end()) {
        if (int(g_seen.size()) >= kSeen) return;
        it = g_seen.emplace(c.model, Seen{0, areaAt(c.at)}).first;
        g_seenNew = true;
    } else if (++it->second.n > 9999 || it->second.n % 8) return;
    if (it->second.n % 8 == 0 && it->second.n) it->second.area = areaAt(c.at);
    char hex[24];
    snprintf(hex, sizeof hex, "seen.%016llx", (unsigned long long)c.model);
    g_ini.set(hex, std::to_string(it->second.n) + "|" + it->second.area);
}
void writeOrders() {
    for (int k = 0; k < kOrders; ++k) {
        const std::string key = "order." + std::to_string(k);
        if (k >= int(g_orders.size())) { g_ini.set(key, ""); continue; }
        const Order& o = g_orders[size_t(k)];
        g_ini.set(key, util::fmt("%016llx|%s|%lld|%d", (unsigned long long)o.key, o.area.c_str(), (long long)o.pay, o.done ? 1 : 0));
    }
    g_ini.seti("order.date", g_orderDate), save();
}
void ordersToday() {
    const int date = economy::dateNumber();
    if (g_orderDate < 0) {  // as they were when the game was closed
        g_orderDate = g_ini.geti("order.date", 0);
        for (int k = 0; k < kOrders; ++k) {
            const std::vector<std::string> f = util::split(g_ini.get("order." + std::to_string(k)), '|');
            if (f.size() < 4) continue;
            Order o;
            o.key = std::strtoull(f[0].c_str(), nullptr, 16), o.area = f[1], o.pay = _atoi64(f[2].c_str()), o.done = f[3] == "1", o.name = models::vehicleName(o.key);
            if (!o.name.empty()) g_orders.push_back(o);
        }
    }
    if (date <= 0) return;
    if (date != g_orderDate) {
        if (g_hot.order >= 0) return;  // one is on its way: the list waits for it
        g_orders.clear(), g_orderDate = date;
    }
    if (int(g_orders.size()) >= kOrders) return;
    seenIn();
    // a cheap one, a middling one and a dear one, of what has been seen on the streets; anything when there's no such thing yet
    static const int64_t kLo[] = {4000, 20000, 60000}, kHi[] = {20000, 60000, 100000000};
    bool added = false;
    while (int(g_orders.size()) < kOrders) {
        const size_t k = g_orders.size();
        std::vector<uint64_t> can;
        for (const auto& s : g_seen) {
            const int64_t p = garage::listPrice(s.first);
            if (p >= kLo[k] && p < kHi[k] && std::none_of(g_orders.begin(), g_orders.end(), [&](const Order& o) { return o.key == s.first; })) can.push_back(s.first);
        }
        if (can.empty() && g_seen.size() >= 12)
            for (const auto& s : g_seen) if (std::none_of(g_orders.begin(), g_orders.end(), [&](const Order& o) { return o.key == s.first; })) can.push_back(s.first);
        if (can.empty()) break;
        const uint64_t key = can[g_rng() % can.size()];
        Order o;
        o.key = key, o.name = models::vehicleName(key), o.area = g_seen[key].area;
        o.pay = std::clamp<int64_t>((garage::listPrice(key) * 18 / 100 + 50) / 100 * 100, 900, 30000) * economy::incomePercent() / 100 / 10 * 10;
        if (o.name.empty()) { g_seen.erase(key); continue; }
        g_orders.push_back(o), added = true;
    }
    if (added) writeOrders(), phone::touch(), util::log("crime: %zu cars on the list", g_orders.size());
}
void hotOff(const char* why, bool sold = false) {
    if (g_hot.order < 0) return;
    util::log("crime: the car is off: %s", why);
    if (!sold && g_hot.v.valid() && game::exists(g_hot.v)) { Entity ref = g_hot.v; ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref)); }  // the street's again
    g_hot.mark.off(), g_hot = Hot{};
    phone::touch();
}
void hotTick(double now) {
    const Ped me = game::me();
    const Vehicle in = game::vehicle();
    if (g_hot.order < 0) {
        if (!in.valid() || story::on() || VEHICLE::GET_PED_IN_VEHICLE_SEAT(in, -1) != me) return;
        const uint64_t key = game::modelOf(in);
        for (size_t k = 0; k < g_orders.size(); ++k) {
            if (g_orders[k].done || g_orders[k].key != key || garage::isMine(in) || garage::gameRegistered(in)) continue;
            Hot h;
            if (!driveway(game::coords(me), 700.f, 2500.f, &h.to, &h.area)) return;
            h.v = in, h.order = int(k);
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(in, TRUE, TRUE);  // it's still there when you get out for a moment
            g_hot = h;
            g_hot.mark.at(h.to, "blip_van", "The car goes here");
            util::log("crime: a %s from the list, to %s, %.0f m", g_orders[k].name.c_str(), h.area.c_str(), flat(h.to, game::coords(me)));
            util::notify("That's the %s from the list! Leave it at the garage in %s, %.1f km away: %s in one piece.", g_orders[k].name.c_str(), h.area.c_str(), flat(h.to, game::coords(me)) / 1000.f, homes::moneyText(g_orders[k].pay).c_str());
            phone::touch();
            return;
        }
        return;
    }
    if (!game::exists(g_hot.v)) return hotOff("it's gone");
    if (garage::isMine(g_hot.v) || garage::gameRegistered(g_hot.v)) { util::notify("You kept the %s: the buyer waits for another one", g_orders[size_t(g_hot.order)].name.c_str()); return hotOff("it's yours now", true); }  // (sold or let go it would be gone from your garage too)
    if (ENTITY::IS_ENTITY_DEAD(g_hot.v) || VEHICLE::GET_VEHICLE_ENGINE_HEALTH(g_hot.v) <= 0.f) { util::notify("Nobody wants the %s like that", g_orders[size_t(g_hot.order)].name.c_str()); return hotOff("wrecked"); }
    if (g_hot.mark.blip && !engine::blips::exists(g_hot.mark.blip)) g_hot.mark.blip = 0;
    if (!g_hot.mark.blip) g_hot.mark.at(g_hot.to, "blip_van", "The car goes here");
    const Vector3 at = game::coords(g_hot.v);
    const bool inIt = in.valid() && in == g_hot.v, there = flat(at, g_hot.to) < 9.f && std::fabs(at.z - g_hot.to.z) < 5.f;
    if (!inIt && flat(game::coords(me), at) > 300.f) return hotOff("left behind");
    if (!there) { g_hot.told = false; return; }
    if (police()) { if (!std::exchange(g_hot.told, true)) util::notify("Not with the police behind you: lose them first"); return; }
    if (inIt) { if (ENTITY::GET_ENTITY_SPEED(g_hot.v) < 1.f && !std::exchange(g_hot.told, true)) util::notify("This is the place. Get out and leave it here."); return; }
    if (ENTITY::GET_ENTITY_SPEED(g_hot.v) > 0.5f) return;
    Order& o = g_orders[size_t(g_hot.order)];
    const float body = VEHICLE::GET_VEHICLE_BODY_HEALTH(g_hot.v), engine = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(g_hot.v);  // this game counts them from 0 to 1
    const bool bent = body < 0.7f || engine < 0.6f;
    const int64_t pay = bent ? o.pay / 2 : o.pay;
    o.done = true, writeOrders(), warm(5);
    util::log("crime: the car's body %.2f, engine %.2f", body, engine);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_hot.v, 2);
    g_gone.push_back(g_hot.v);
    dealer::earn("car sold", pay, [pay, bent, name = o.name](const std::string& where) {
        util::notify(bent ? "%s for the %s, %s: half, with those dents" : "%s for the %s, %s", homes::moneyText(pay).c_str(), name.c_str(), where.c_str());
    });
    career::did("car"), standing::didHere("car");
    hotOff("handed over", true);
}

// ---- protection ----
std::vector<int> g_near;
bool shopOf(const std::string& id) { return g_ini.geti("shop." + id, 0) == 1 && !career::rests("shop." + id) && !biz::isYours(id); }
int64_t shopPays(int i) { return std::max<int64_t>(150, biz::placeWorth(i) / 400 / 10 * 10) * economy::incomePercent() / 100 * (100 + standing::protection(biz::placeArea(i))) / 100 / 10 * 10; }  // a tenth of what it makes, more where they're afraid of you (v1.30)
std::vector<int> shops() {
    std::vector<int> v;
    for (int i = 0; i < biz::placeCount(); ++i) if (shopOf(biz::placeId(i))) v.push_back(i);
    return v;
}
void lookForShops() {
    const Vector3 me = game::coords(game::me());
    std::vector<std::pair<float, int>> c;
    for (int i = 0; i < biz::placeCount(); ++i) {
        const std::string id = biz::placeId(i);
        if (biz::isBank(biz::placeName(i))) continue;
        if (biz::isYours(id) || shopOf(id) || career::cranes(id) || career::rests("shop." + id) || g_ini.geti("no." + id, 0) == economy::dateNumber()) continue;
        c.push_back({flat(biz::placeAt(i), me), i});
    }
    std::sort(c.begin(), c.end());
    g_near.clear();
    for (const auto& q : c) if (g_near.size() < 6) g_near.push_back(q.second);
}
std::string visit(const std::string& id, bool late) {
    const int i = biz::indexOf(id);
    if (i < 0) return "No such place";
    if (career::rests("shop." + id)) return career::restsText();
    if (!late && int(shops().size()) >= kShops) return util::fmt("%d shops is all your people can look after", kShops);
    if (story::on()) return "Not during a mission";
    if (police()) return "Lose the police first";
    if (!trouble::visitShop(i, late)) return "You have something else going on: deal with that first";
    return biz::placeName(i) + " is on the map: go there, the owner comes out";
}
}  // namespace

bool protects(const std::string& id) { load(); return shopOf(id); }
int heatNow() { load(); return heat(); }
void warmUp(int d) { load(), warm(d), phone::touch(); }
void callPolice(int stars) {
    if (config::may(config::Police)) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(game::me(), stars);
    else warmUp(6 * stars);
}
bool garageNear(const Vector3& from, float lo, float hi, Vector3* to, std::string* area) { return driveway(from, lo, hi, to, area); }
int hideoutCount() { load(); return int(std::count_if(g_all.begin(), g_all.end(), [](const Hideout& h) { return runs(h); })); }
std::string areaName(const Vector3& p) { return areaAt(p); }
void areasHeld(std::map<std::string, int>* feared) {  // (v1.30) what you run says something about you there (standing.cpp)
    load();
    for (const Hideout& h : g_all) if (g_ini.geti("op." + h.id, 0) == 1) (*feared)[areaAt(h.at)] += 18;
    for (int i : shops()) (*feared)[biz::placeArea(i)] += 8;
}
int64_t fullest(std::string* id) {
    load();
    int64_t most = 0;
    for (const Hideout& h : g_all) if (runs(h) && !back(h) && h.id != g_raid.op && stockOf(h) > most) most = stockOf(h), *id = h.id;
    return most;
}
bool takeGoods(const std::string& id, int64_t v) {
    load();
    const Hideout* h = find(id);
    if (!h || !runs(*h) || stockOf(*h) < v) return false;
    g_ini.set("stock." + id, std::to_string(stockOf(*h) - v)), save(), phone::touch();
    return true;
}
void shopOver(int i, bool paid, bool late) {
    load();
    const std::string id = biz::placeId(i), name = biz::placeName(i);
    util::log("crime: %s: %s%s", id.c_str(), late ? "late with the money, " : "", paid ? "pays" : "doesn't pay");
    if (!paid) {
        standing::did(biz::placeArea(i), "refused");
        g_ini.seti("no." + id, economy::dateNumber());
        if (late) g_ini.set("shop." + id, ""), g_ini.set("late." + id, ""), util::notify("%s doesn't pay you any more", name.c_str());
        g_near.clear(), save();
        return phone::touch();
    }
    const int64_t a = shopPays(i);
    if (late) {
        g_owed.add(a * 2), g_ini.set("late." + id, ""), warm(2), standing::did(biz::placeArea(i), "collect");
        g_owed.pay("late money", a * 2, [v = a * 2, name](const std::string& where) { util::notify("%s from %s, %s. They won't be late again soon.", homes::moneyText(v).c_str(), name.c_str(), where.c_str()); phone::touch(); });
        return;
    }
    g_ini.seti("shop." + id, 1), warm(4), g_near.clear();
    career::did("protect"), standing::did(biz::placeArea(i), "protect");
    util::notify("%s pays you %s every night from now on", name.c_str(), homes::moneyText(a).c_str());
    phone::touch();
}
void ownedIds(std::vector<std::string>* out) {
    load();
    for (const Hideout& h : g_all) if (g_ini.geti("op." + h.id, 0) == 1) out->push_back("op." + h.id);
    for (int i : shops()) out->push_back("shop." + biz::placeId(i));
}
bool wantsCar(const Vehicle& v) { return g_hot.v.valid() && v.valid() && g_hot.v == v; }
std::string mapMarks() {
    if (!config::part(config::Underworld)) return {};
    std::string s;
    for (const Hideout& h : g_all) if (h.blip) s += labels::mark(h.blip, labels::kPill, h.mine);
    return s;
}
namespace { std::string g_takeAt, g_raidAt; }
bool theirGround(const Vector3& at) {
    load();
    for (const Hideout& h : g_all) {
        if (flat(h.at, at) > 160.f || std::fabs(h.at.z - at.z) > 40.f || (runs(h) && !back(h))) continue;
        if (flat(h.at, at) < 45.f) return true;
        for (const Stand& s : h.spots) if (flat(s.at, at) < 25.f) return true;
    }
    return false;
}
bool isThem(const Entity& e) { return ofUs(e) || dealer::isThem(e) || (g_buyer.a == e.a && g_buyer.b == e.b && e.valid()); }
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap) {
    g_takeAt.clear(), g_raidAt.clear();
    if (!g_raid.op.empty() && g_run.op.empty())
        if (const Hideout* h = find(g_raid.op); h && flat(h->at, me) < 7.f && std::fabs(h->at.z - me.z) < 4.f && stockOf(*h) > 0) {
            g_raidAt = h->id;
            *at = me, *label = util::fmt("%s of goods, %d:%02d left", homes::moneyText(stockOf(*h)).c_str(), int(g_raid.left) / 60, int(g_raid.left) % 60), *tap = "Get them out";
            return true;
        }
    if (g_run.op.empty())
        for (const Hideout& h : g_all) {
            if (flat(h.at, me) > 6.f || std::fabs(h.at.z - me.z) > 4.f || !cleared(h) || g_ini.geti("op." + h.id, 0) == 1) continue;
            g_takeAt = h.id;
            *at = me, *label = h.name + ": " + homes::moneyText(h.setup), *tap = "Take it over";
            return true;
        }
    if (g_run.op.empty() || flat(me, g_run.to) > 5.f || std::fabs(me.z - g_run.to.z) > 4.f) return false;
    *at = me, *label = "The buyer: " + homes::moneyText(g_run.value), *tap = "Hand over the goods";
    return true;
}
void handOver() {
    if (Hideout* h = g_raidAt.empty() ? nullptr : find(g_raidAt)) {
        const std::string said = sellYourself(*h, true);
        if (g_run.op != h->id) return util::notify("%s", said.c_str());
        util::log("crime: the goods are out of %s, %.0f s left", h->id.c_str(), g_raid.left);
        raidOver(true), warm(-10), career::did("raid");
        util::notify("Out with it: they're here!");
        g_run.told = true;  // (they know already)
        return callPolice(3);
    }
    if (Hideout* h = g_takeAt.empty() ? nullptr : find(g_takeAt)) return util::notify("%s", take(*h).c_str());
    if (g_run.op.empty()) return;
    if (police()) return util::notify("Not with the police behind you: lose them first");
    const int64_t v = g_run.value;
    endRun("sold"), warm(4);
    dealer::earn("sold", v, [v](const std::string& where) { util::notify("Sold: %s, %s. Pleasure doing business.", homes::moneyText(v).c_str(), where.c_str()); });
    career::did("sold"), standing::didHere("goods");
}

// ---- getting caught (v1.28) ----
int64_t lawyerFee() { return 250 * economy::incomePercent() / 100; }
void caught() {  // jobs: the game has let you go again
    if (!config::may(config::Arrests)) return;
    const bool lawyer = g_ini.geti("lawyer", 0) == 1, easy = economy::mode() == 0;
    const int hot = heat();
    int64_t dirty = 0;
    burglary::seized();
    cleaner::seized();
    const int bags = dealer::seized(easy ? 0 : lawyer ? 10 : 30, &dirty);
    const bool goods = !g_run.op.empty();
    if (goods) endRun("arrested");
    standing::didHere("arrest");
    if (!bags && !goods && dirty <= 0 && hot < 20) return util::log("crime: arrested, with nothing on you");
    int64_t bail = (500 + int64_t(hot) * 40) * economy::incomePercent() / 100 / 10 * 10;
    if (lawyer) bail /= 2;
    std::string how, told = "You're out";
    const auto also = [&](const std::string& t) { told += ". " + lang::show(t); };  // sentence by sentence: glued together no other language would know it
    if (!easy && homes::cantAfford(bail).empty() && homes::charge(bail, &how)) told = util::fmt("You're out: %s bail, %s", homes::moneyText(bail).c_str(), how.c_str());
    else bail = 0;
    told = lang::show(told);
    if (bags || goods) also(goods ? "They kept the goods" : util::fmt("They kept your %d bag%s", bags, bags == 1 ? "" : "s"));
    if (dirty > 0) also(homes::moneyText(dirty) + " of dirty money is gone");
    if (hot >= 60 && !lawyer && !easy) if (const std::string name = biz::shutOne(2); !name.empty()) also(name + " is closed by the police for two days");
    if (lawyer) also("Your lawyer got you off lightly");
    warm(-40), phone::touch();
    util::log("crime: arrested: heat %d, bail %lld, %d bags, %lld dirty%s%s", hot, (long long)bail, bags, (long long)dirty, goods ? ", the goods" : "", lawyer ? ", a lawyer" : "");
    bank::tell("Vice Living", told, "");
}
void caughtTick(double now) {
    static double since = 0;
    const Ped me = game::me();
    if (story::on()) { since = 0; return; }  // a mission's own arrests are the game's business
    if (PLAYER::IS_PLAYER_BEING_ARRESTED(me, TRUE)) { if (since == 0) util::log("crime: they're arresting you"); since = now; return; }
    if (since == 0 || now - since < 4 || CAM::IS_SCREEN_FADED_OUT() || ENTITY::IS_ENTITY_DEAD(me)) return;
    since = 0;
    if (police()) return util::log("crime: you got away from them");  // (they let go of you, and are still after you)
    jobs::post("after an arrest", caught);
}

namespace { int64_t g_nightSum = 0; int g_nightShops = 0; }
void payNight() {  // jobs only
    const int64_t v = std::min(std::exchange(g_nightSum, 0), g_owed.sum());
    const int n = std::exchange(g_nightShops, 0);
    if (v <= 0) return;
    const std::string where = homes::payBack(v);
    g_owed.add(-v), save();
    bank::tell("Vice Living", util::fmt("Protection money from %d shop%s: %s, %s", n, n == 1 ? "" : "s", homes::moneyText(v).c_str(), where.c_str()), "");
    phone::touch();
}
void midnight(std::vector<std::string>* news) {
    if (!config::part(config::Underworld)) return;  // (v1.30) switched off: it all waits, as you left it
    load();
    int64_t sum = 0;
    int n = 0;
    for (int i : shops()) {
        const std::string id = biz::placeId(i);
        if (const int late = g_ini.geti("late." + id, 0); late > 0) {
            if (late >= 3) g_ini.set("shop." + id, ""), g_ini.set("late." + id, ""), news->push_back(biz::placeName(i) + "\n\n" + biz::placeName(i) + " doesn't pay you any more: nobody came to ask for it");
            else g_ini.seti("late." + id, late + 1);
            continue;
        }
        if (g_rng() % 100 < 10) { g_ini.seti("late." + id, 1), news->push_back(biz::placeName(i) + "\n\n" + biz::placeName(i) + " hasn't paid you tonight. Pay them a visit (Underworld app, Protection)"); continue; }
        sum += shopPays(i), ++n;
    }
    const int was = heat(), risk = std::clamp((was - 20) / 4, 0, 20);
    if (g_ini.geti("lawyer", 0) == 1) jobs::post("a lawyer", [] {
        std::string how;
        if (dealer::cantAfford(lawyerFee()).empty() && dealer::charge(lawyerFee(), &how)) return util::log("crime: the lawyer took %lld", (long long)lawyerFee());
        g_ini.set("lawyer", ""), save(), phone::touch();
        bank::tell("Vice Living", "You couldn't pay your lawyer: they don't work for you any more", "");
    });
    int raided = 0;
    if (!g_raid.op.empty()) raidOver(false);
    std::vector<Hideout*> quiet;
    for (Hideout& h : g_all) {
        if (!runs(h)) continue;
        if (back(h)) {  // nothing is made while they stand there; after three nights the goods are gone too
            if (economy::dateNumber() - g_ini.geti("back." + h.id, 0) >= 3 && stockOf(h) > 0) g_ini.set("stock." + h.id, "0"), news->push_back(h.name + "\n\nNobody sent them away: the goods at " + h.name + " are gone");
            continue;
        }
        const int64_t d = dayOf(h);
        if (!raided && int(g_rng() % 100) < risk) {
            const int64_t lost = stockOf(h);
            if (lost > 0 && config::may(config::Police) && !story::on() && g_run.op.empty() && g_raid.op.empty()) {
                raided = 1, raidStart(h);
                news->push_back(h.name + util::fmt("\n\nSomebody at the station talked: the police raid %s in %d minutes. Get the goods out: it's on your map", h.name.c_str(), std::max(1, int(g_raid.left / 60))));
                continue;
            }
            g_ini.set("stock." + h.id, "0"), raided = 1;
            news->push_back(h.name + "\n\n" + (lost > 0 ? "The police raided " + h.name + ": " + homes::moneyText(lost) + " of product is gone" : "The police raided " + h.name + " and found nothing"));
            continue;
        }
        g_ini.set("stock." + h.id, std::to_string(std::max(stockOf(h), std::min(d * kDays, stockOf(h) + d))));  // (more than fits, from a run that was off: kept)
        quiet.push_back(&h);
    }
    if (!raided && !quiet.empty() && g_ini.geti("back.last", 0) + 3 <= economy::dateNumber() && config::may(config::People) && std::none_of(g_all.begin(), g_all.end(), back) && g_rng() % 100 < 8) {
        Hideout& h = *quiet[g_rng() % quiet.size()];
        g_ini.seti("back." + h.id, std::max(1, economy::dateNumber())), g_ini.seti("back.last", economy::dateNumber());
        util::log("crime: %s is back at %s", h.crew.c_str(), h.id.c_str());
        news->push_back(h.name + "\n\n" + h.crew + " want " + h.name + " back: their people stand there again, and nothing is made until you send them away");
        updateBlips();
    }
    g_owed.add(sum), g_ini.seti("heat", std::clamp(was - 12 - (raided ? 20 : 0) + n, 0, 100)), save();
    if (sum > 0) {  // paid after this, the night's own sums aren't settled yet; sooner when the bills need it (businesses.cpp)
        g_nightSum += sum, g_nightShops = n;
        jobs::post("protection", [mark = parts::counted(g_owed.going)] { payNight(); });
        util::log("crime: %lld from %d shops, heat %d", (long long)sum, n, heat());
    }
    phone::touch();
}

void tick(double now) {
    if (!config::part(config::Underworld)) return;
    static double next = 0, blips = 0, look = 0, list = 0;
    if (now < next) return;
    next = now + 0.5;
    load();
    const Ped me = game::me();
    static bool wasLoading = false;
    if (!parts::settled()) { wasLoading = true; return; }
    if (std::exchange(wasLoading, false)) {
        const bool ran = !g_run.op.empty();
        g_raid.mark.off(), g_raid = Raid{};
        endRun("a save was loaded", true), hotOff("a save was loaded"), sendAway(), g_stood.clear();  // (or the other one took over for a while: whoever still stands there goes)
        for (const Vehicle& v : g_gone) garage::takeAway(v);
        g_gone.clear();
        if (g_buyer.valid() && game::exists(g_buyer)) game::deleteEntity(g_buyer);
        g_buyer = Ped{}, g_buyerBye = 0;
        if (ran) util::notify("The run is off: the goods are back where they came from");
    }
    if (!game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (now > look) g_owed.look();
    if (g_run.op.empty() && !g_ini.get("run.op").empty()) backInStock();  // the game was closed on the way
    if (now > blips) blips = now + 5, updateBlips();
    if (now > look && !story::on()) look = now + 3, lookAround();
    if (now > list) list = now + 5, ordersToday();
    runTick(now), raidTick(now), hotTick(now), hideTick(now), caughtTick(now);
    for (size_t i = 0; i < g_gone.size();) {
        if (game::exists(g_gone[i]) && flat(game::coords(g_gone[i]), game::coords(me)) < 45.f) { ++i; continue; }
        garage::takeAway(g_gone[i]);
        g_gone.erase(g_gone.begin() + long(i));
    }
}

std::string phoneJson() {
    load();
    std::string s = util::fmt("\"crime\":{\"heat\":%d,\"bribe\":%lld,\"lawyer\":[%d,%lld],\"places\":[", heat(), (long long)bribe(), g_ini.geti("lawyer", 0), (long long)lawyerFee());
    int64_t day = 0;
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Hideout& h = g_all[i];
        const bool own = runs(h);
        if (own) day += dayOf(h);
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"crew\":%s,\"kind\":%s,\"area\":%s,\"about\":%s,\"setup\":%lld,\"day\":%lld", i ? "," : "", phone::js(h.id).c_str(), phone::js(h.name).c_str(), phone::js(h.crew).c_str(), phone::js(h.kind).c_str(),
                       phone::js(h.area).c_str(), phone::js(h.about).c_str(), (long long)h.setup, (long long)dayOf(h));
        if (own) s += util::fmt(",\"own\":true,\"stock\":%lld,\"full\":%lld", (long long)stockOf(h), (long long)(dayOf(h) * kDays));
        if (back(h)) s += ",\"back\":true";
        if (own && g_raid.op == h.id) s += util::fmt(",\"raid\":%d", std::max(1, int(g_raid.left / 60 + 0.5)));
        if (!own && cleared(h)) s += ",\"clear\":true";
        if (g_ini.geti("map." + h.id, 0) == 1) s += ",\"map\":true";
        s += "}";
    }
    s += util::fmt("],\"day\":%lld,\"run\":%s,\"orders\":[", (long long)day, phone::js(g_run.op.empty() ? std::string() : util::fmt("Take the goods to the garage in %s", g_run.area.c_str())).c_str());
    for (size_t k = 0; k < g_orders.size(); ++k) {
        const Order& o = g_orders[k];
        s += util::fmt("%s[%s,%s,%lld,%d]", k ? "," : "", phone::js(o.name).c_str(), phone::js(o.area).c_str(), (long long)o.pay, o.done ? 1 : g_hot.order == int(k) ? 2 : 0);
    }
    s += "],\"car\":" + phone::js(g_hot.order < 0 ? std::string() : util::fmt("Leave it at the garage in %s", g_hot.area.c_str())) + ",\"shops\":[";
    int64_t sum = 0;
    bool first = true;
    for (int i : shops()) {
        const int late = g_ini.geti("late." + biz::placeId(i), 0);
        if (!late) sum += shopPays(i);
        s += util::fmt("%s[%s,%s,%s,%lld,%d]", std::exchange(first, false) ? "" : ",", phone::js(biz::placeId(i)).c_str(), phone::js(biz::placeName(i)).c_str(), phone::js(biz::placeArea(i)).c_str(), (long long)shopPays(i), late);
    }
    s += util::fmt("],\"most\":%d,\"night\":%lld,\"visit\":%s,\"near\":[", kShops, (long long)sum, phone::js(trouble::shopNow() >= 0 ? biz::placeId(trouble::shopNow()) : std::string()).c_str());
    for (size_t k = 0; k < g_near.size(); ++k)
        s += util::fmt("%s[%s,%s,%s,%lld]", k ? "," : "", phone::js(biz::placeId(g_near[k])).c_str(), phone::js(biz::placeName(g_near[k])).c_str(), phone::js(biz::placeArea(g_near[k])).c_str(), (long long)shopPays(g_near[k]));
    return s + "]}";
}

std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (act == "look") { lookForShops(), phone::touch(); return "The shops around you"; }
    if (act == "offer") return visit(id, false);
    if (act == "late") return shopOf(id) ? visit(id, true) : std::string("They don't pay you");
    if (act == "leave") {
        if (!shopOf(id)) return "They don't pay you";
        g_ini.set("shop." + id, ""), g_ini.set("late." + id, ""), save(), phone::touch();
        return "You leave them alone from now on";
    }
    if (act == "bribe") {
        if (heat() <= 0) return "Nobody is looking for you";
        const int64_t v = bribe();
        if (const std::string no = dealer::cantAfford(v); !no.empty()) return no;
        jobs::post("bribe", [] {
            const int64_t v = bribe();
            if (heat() <= 0) return;  // pressed twice
            std::string how;
            if (!dealer::charge(v, &how)) return util::notify("%s", how.c_str());
            warm(-40), phone::touch();
            util::log("crime: a bribe of %lld, heat %d now", (long long)v, heat());
            util::notify("Some files got lost at the station (%s, %s)", homes::moneyText(v).c_str(), how.c_str());
        });
        return "Making a call";
    }
    if (act == "lawyer") {
        const bool on = g_ini.geti("lawyer", 0) != 1;
        if (on) if (const std::string no = dealer::cantAfford(lawyerFee()); !no.empty()) return no;
        g_ini.set("lawyer", on ? "1" : ""), save(), phone::touch();
        return on ? "A lawyer works for you: " + homes::moneyText(lawyerFee()) + " every midnight" : "You let your lawyer go";
    }
    if (act == "stoprun") { if (g_run.op.empty()) return "You aren't on a run"; endRun("called off"); return "You threw the goods away"; }
    Hideout* const h = find(id);
    if (!h) return "Unknown request";
    if (act == "map") {
        const bool on = g_ini.geti("map." + id, 0) != 1;
        g_ini.seti("map." + id, on ? 1 : 0), save(), updateBlips(), phone::touch();
        return on ? labels::shown(h->name) : h->name + " is off the map";
    }
    if (act == "take") return take(*h);
    if (act == "sell") return sellYourself(*h);
    if (act == "send") return sendSomebody(*h);
    if (act == "drop") {
        if (!runs(*h)) return "It isn't yours";
        g_owed.add(h->setup / 2), g_ini.set("op." + id, ""), g_ini.set("stock." + id, ""), g_ini.set("back." + id, ""), save(), updateBlips();
        if (g_run.op == id) endRun("given up");
        g_owed.pay("given up", h->setup / 2, [v = h->setup / 2, name = h->name](const std::string& where) { util::notify("%s belongs to somebody else now: %s for you, %s", name.c_str(), homes::moneyText(v).c_str(), where.c_str()); phone::touch(); });
        return "Selling " + h->name;
    }
    return "Unknown request";
}

std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "act") { const size_t sp = arg.find(' '); return phoneAct(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    if (sub == "json") return phoneJson();
    if (sub == "heat") { g_ini.seti("heat", atoi(arg.c_str())), save(), phone::touch(); return util::fmt("heat %d", heat()); }
    if (sub == "own") { Hideout* h = find(arg); if (!h) return "no such hideout"; g_ini.seti("op." + arg, 1), g_ini.set("stock." + arg, std::to_string(dayOf(*h) * 2)), save(), updateBlips(), phone::touch(); return "yours, two days' worth in it"; }
    if (sub == "owed") { g_owed.add(_atoi64(arg.c_str())), save(); return "due, as if it had been cut short"; }
    if (sub == "stock") { const auto f = util::split(arg, ' '); if (f.size() < 2 || !find(f[0])) return "stock HIDEOUT N"; g_ini.set("stock." + f[0], f[1]), save(), phone::touch(); return "has it"; }
    if (sub == "shop") { if (biz::indexOf(arg) < 0) return "no such place"; g_ini.seti("shop." + arg, 1), save(), phone::touch(); return "pays you"; }
    if (sub == "night") { std::vector<std::string> n; midnight(&n); std::string s = "midnight"; for (std::string l : n) { std::replace(l.begin(), l.end(), '\n', ' '); s += "; " + l; } return s; }
    if (sub == "trip") {  // trip X Y [Z], or trip ID [N]: to an exact spot (without Z: onto the ground there), or a hideout's Nth standing place (tests: works after a hot swap too)
        Vector3 to{};
        const std::vector<std::string> w = util::split(arg, ' ');
        const int given = sscanf_s(arg.c_str(), "%f %f %f", &to.x, &to.y, &to.z);
        if (given < 2) {
            const Hideout* h = w.empty() ? nullptr : find(w[0]);
            if (!h) return "trip X Y [Z], or trip HIDEOUT [N]";
            to = h->at;
            if (w.size() > 1 && !h->spots.empty()) to = h->spots[size_t(atoi(w[1].c_str())) % h->spots.size()].at;
        }
        if (teleport::busy()) return "still on the way";
        return jobs::post("a trip", [to, given] {
            teleport::Request r;
            r.to = to, r.mode = given == 2 ? teleport::Mode::Ground : teleport::Mode::Exact, r.label = "a trip", r.remember = false;
            const teleport::Result res = teleport::land(r);
            util::log("crime: the trip %s, %d ms", res.ok ? "landed" : "found no ground", res.ms);
        }) ? "going" : "busy";
    }
    if (sub == "guards") {
        Hideout* h = find(arg);
        if (!h) return "no such hideout";
        const int n = guardsNear(h->at), down = int(std::count_if(g_stood.begin(), g_stood.end(), [](const Stood& s) { return s.down; }));
        std::string s = util::fmt("%d there, %d down, %.0f m away, %zu of ours%s%s", n, down, flat(h->at, game::coords(game::me())), g_crew.size(), g_angry ? ", angry" : "", cleared(*h) ? ", cleared" : "");
        for (const Ped& p : g_crew) if (game::exists(p)) { const Vector3 c = game::coords(p); s += util::fmt("; at %.1f %.1f %.1f%s%s", c.x, c.y, c.z, ENTITY::IS_ENTITY_VISIBLE(p) ? "" : " HIDDEN", engine::ped::isDown(H(p)) ? " down" : ""); }
        return s;
    }
    if (sub == "caught") { jobs::post("after an arrest", caught); return "let go again"; }
    if (sub == "arrested") return util::fmt("%d/%d, wanted %d, dark %d", PLAYER::IS_PLAYER_BEING_ARRESTED(game::me(), TRUE), PLAYER::IS_PLAYER_BEING_ARRESTED(game::me(), FALSE), PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()), CAM::IS_SCREEN_FADED_OUT());
    if (sub == "icons") {  // (v1.30) icons side by side on the map, 60 m apart, nine a row, to see which draw: crime icons STYLE|off NAME|0xHASH ...
        static std::vector<int> up;
        for (int& b : up) engine::blips::remove(b);
        up.clear();
        const auto f = util::split(arg, ' ');
        if (f.size() < 2) return "gone";
        const auto hash = [](const std::string& n) { return n.rfind("0x", 0) == 0 ? uint32_t(strtoul(n.c_str(), nullptr, 16)) : util::joaat(n.c_str()); };
        const Vector3 me = game::coords(game::me());
        for (size_t k = 1; k < f.size(); ++k) {
            const int b = engine::blips::addAt(engine::Vec3{me.x + float((k - 1) % 9) * 60.f - 240.f, me.y - float((k - 1) / 9) * 60.f - 60.f, me.z}, hash(f[0]));
            engine::blips::setIcon(b, hash(f[k])), up.push_back(b);
        }
        return util::fmt("%d up", int(up.size()));
    }
    if (sub == "raid") { const auto f = util::split(arg, ' '); Hideout* h = f.empty() ? nullptr : find(f[0]); if (!h || !runs(*h)) return "not yours"; raidStart(*h, f.size() > 1 ? atof(f[1].c_str()) : 0), phone::touch(); return "they're coming"; }
    if (sub == "back") { Hideout* h = find(arg); if (!h || !runs(*h)) return "not yours"; g_ini.seti("back." + arg, std::max(1, economy::dateNumber())), save(), updateBlips(), phone::touch(); return "they're back"; }
    if (sub == "win") {  // (tests) everybody who runs the place goes down, as if you had done it
        const Hideout* h = find(arg);
        if (!h) return "no such hideout";
        int n = 0;
        for (const Ped& p : game::nearbyPeds(110.f, 120))
            if (game::exists(p) && flat(game::coords(p), h->at) < 45.f && (ofUs(p) || theirs(p)) && !engine::ped::isDown(H(p))) engine::entity::setHealthBy(H(p), 0, H(game::me())), ++n;
        return util::fmt("%d went down", n);
    }
    if (sub == "clear") { Hideout* h = find(arg); if (!h) return "no such hideout"; g_ini.seti("clear." + arg, economy::dateNumber()), save(), phone::touch(); return "cleared today"; }
    if (sub == "where") { Hideout* h = find(arg); return h ? util::fmt("%.1f %.1f %.1f", h->at.x, h->at.y, h->at.z) : std::string("no such hideout"); }
    if (sub == "cars") {  // the cars around you, with what the game says of their state (tests)
        std::string s;
        for (const Vehicle& v : game::nearbyVehicles(80.f, 30)) if (game::exists(v)) s += util::fmt("%s body %.2f engine %.2f; ", models::vehicleName(game::modelOf(v)).c_str(), VEHICLE::GET_VEHICLE_BODY_HEALTH(v), VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v));
        return s;
    }
    if (sub == "harm") {  // harm BODY ENGINE: set on the nearest car, and what the game says then (tests)
        float b = 1, e = 1, best = 30.f;
        sscanf_s(arg.c_str(), "%f %f", &b, &e);
        Vehicle v{};
        for (const Vehicle& q : game::nearbyVehicles(30.f, 30)) if (const float d = flat(game::coords(q), game::coords(game::me())); game::exists(q) && d < best) best = d, v = q;
        if (!v.valid()) return "no car";
        VEHICLE::SET_VEHICLE_BODY_HEALTH(v, b), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, e);
        return util::fmt("%s %.0f m: body %.3f engine %.3f", models::vehicleName(game::modelOf(v)).c_str(), best, VEHICLE::GET_VEHICLE_BODY_HEALTH(v), VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v));
    }
    if (sub == "order") {  // order: today's list; order here: the car you're in is on it (tests)
        if (arg == "here" && game::vehicle().valid()) {
            Order o;
            o.key = game::modelOf(game::vehicle()), o.name = models::vehicleName(o.key), o.area = "here", o.pay = 1000;
            if (g_orders.empty()) g_orders.push_back(o); else g_orders[0] = o;
        }
        std::string s = util::fmt("%zu seen;", g_seen.size());
        for (const Order& o : g_orders) s += util::fmt(" %s in %s %lld%s;", o.name.c_str(), o.area.c_str(), (long long)o.pay, o.done ? " done" : "");
        if (g_hot.order >= 0) s += util::fmt(" on its way to %.1f %.1f %.1f", g_hot.to.x, g_hot.to.y, g_hot.to.z);
        return s;
    }
    if (sub == "forget") { endRun("forgotten"), hotOff("forgotten"), g_ini = util::Ini{}, g_seen.clear(), g_orders.clear(), g_orderDate = 0, g_near.clear(); DeleteFileW(path().c_str()); updateBlips(), phone::touch(); return "forgotten"; }
    std::string s = util::fmt("%zu hideouts, heat %d, %zu shops, %zu cars seen, run %s", g_all.size(), heat(), shops().size(), g_seen.size(), g_run.op.empty() ? "none" : g_run.op.c_str());
    if (!g_run.op.empty()) s += util::fmt(" to %.1f %.1f %.1f, %.0f m", g_run.to.x, g_run.to.y, g_run.to.z, flat(g_run.to, game::coords(game::me())));
    for (const Hideout& h : g_all) if (runs(h)) s += util::fmt("; %s %lld", h.id.c_str(), (long long)stockOf(h));
    return s;
}
}  // namespace crime
