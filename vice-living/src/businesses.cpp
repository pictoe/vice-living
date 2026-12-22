// Kerosene - Businesses (2026-12-15): buy the places on the map (shops, restaurants, gas stations, motels, clubs,
// barbers, garages...) and they pay you every in-game day. The game has no business you can own in free roam
// (GAME-INTERNALS.md 7), so this is our own: the places come from Kerosene\locations.txt (named, with their district),
// prices and income are ours, steady per place. Income is paid at midnight (game clock) into BuckMe; what BuckMe can't
// hold waits under Uncollected. Kept in Kerosene\businesses.ini: own.<id>=1, paid.<id>, uncollected, lastday.
#include <set>
#include "kerosene.h"
// bank.cpp: the link to Leonida Account
namespace bank { bool linked(); bool allIncome(); bool add(int64_t, const std::string&); }
#include <functional>
namespace homes {  // homes.cpp: the most open flat ground near a place
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
int64_t rentTotal();  // homes.cpp: what your rented-out homes pay a day
int rentedCount();
bool openSpotNear(const Vector3& c, const std::vector<float>& rings, float zBand, const std::function<bool(const Vector3&)>& skip, Vector3* out, int* clearOut);
}

#include <algorithm>
#include <cmath>

namespace biz {
namespace {

struct Place {
    std::string id, name, district, region, category;
    Vector3 at{};
    int64_t price = 0, income = 0;
    int blip = 0;
};
std::vector<Place> g_all;
std::vector<std::string> g_cats;
bool g_loaded = false;
util::Ini g_ini;
int g_main = -1, g_mine = -1, g_sale = -1, g_cat = -1, g_page = -1;
int g_cur = -1, g_curCat = 0;
int g_lastHour = -1;

struct Band { const char* cat; const char* shown; int64_t lo, hi; };
// price range per category; income is price / 40 a day (paid back in about 40 in-game days, ~32 hours of play)
const Band kBands[] = {
    {"Gas Stations", "Gas Stations", 350000, 750000},
    {"Food & Drink", "Restaurants & Bars", 120000, 480000},
    {"Shops", "Shops", 90000, 420000},
    {"Hotels & Motels", "Hotels & Motels", 400000, 1250000},
    {"Entertainment & Leisure", "Clubs & Venues", 250000, 950000},
    {"Services", "Services", 80000, 320000},
};
const Band* bandOf(const std::string& c) {
    for (const Band& b : kBands)
        if (c == b.cat) return &b;
    return nullptr;
}
// Not businesses: parks, landmarks, signs and the like that the community list files under these categories.
bool notABusiness(const std::string& name) {
    static const char* kSkip[] = {"park", "memorial", "statue", "sign", "beach", "trail", "church", "school", "stadium", "monument",
                                  "fountain", "garden", "lake", "river", "pier", "marina", "zoo", "museum", "library", "cemetery", "hospital",
                                  "underwater", "ruins"};
    const std::string n = util::lower(name);
    for (const char* k : kSkip)
        if (n.find(k) != std::string::npos) return true;
    return false;
}
std::string unquote(std::string s) {
    s = util::trim(s);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}
std::wstring iniPath() { return util::dataDir() + L"businesses.ini"; }
void saveIni() { g_ini.save(iniPath(), "Vice Living: your businesses (Businesses page). own.<place id>=1, paid.<id>: price paid, uncollected: income BuckMe couldn't hold"); }
bool owned(const Place& p) { return g_ini.geti("own." + p.id, 0) == 1; }

void load() {
    g_loaded = true;
    g_all.clear(), g_cats.clear();
    g_ini.load(iniPath());
    std::set<std::string> seen;  // the community list has a few places twice (Pizza This, La Cascara Motel): listed twice, one bought paid twice (v1.11.1)
    for (const std::string& raw : util::readLines(util::dataDir() + L"locations.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 9) continue;
        const Band* b = bandOf(util::trim(f[6]));
        if (!b) continue;
        Place p;
        p.id = util::trim(f[0]), p.region = util::trim(f[4]), p.district = util::trim(f[5]), p.category = b->cat, p.name = unquote(f[8]);
        if (p.name.empty() || notABusiness(p.name)) continue;
        if (!seen.insert(p.id).second) continue;
        if (p.id == "L306") continue;  // Taco Bomb, Kelly County: arriving there crashed the game 7 times (2026-12-15), owned or not
        p.at = game::vec(strtof(f[1].c_str(), nullptr), strtof(f[2].c_str(), nullptr), strtof(f[3].c_str(), nullptr));
        const uint32_t h = util::joaat(p.name.c_str());
        const int64_t raw2 = b->lo + int64_t(double(h % 1000) / 999.0 * double(b->hi - b->lo));
        p.price = (raw2 + 2500) / 5000 * 5000;
        p.income = (p.price / 40 + 50) / 100 * 100;
        if (std::find(g_cats.begin(), g_cats.end(), p.category) == g_cats.end()) g_cats.push_back(p.category);
        g_all.push_back(p);
    }
    std::sort(g_all.begin(), g_all.end(), [](const Place& a, const Place& b) { return a.district != b.district ? a.district < b.district : a.name < b.name; });
    util::log("businesses: %zu places for sale or owned", g_all.size());
}

std::string shownCat(const std::string& c) {
    const Band* b = bandOf(c);
    return b ? b->shown : c;
}
// ---- more to do (2026-12-19, #9): upgrades and restock runs ----
// Upgrades: up to 3 levels, each +20% income, costing a quarter of the price times the level (paid counts them, so a sale
// gives 70% of them back too). Restocked: +50% income for the next 3 paydays, after a run to a supplier and back.
constexpr int kMaxLevel = 3, kBoostDays = 3;
int levelOf(const Place& p) { return std::min(kMaxLevel, std::max(0, g_ini.geti("lvl." + p.id, 0))); }
int boostOf(const Place& p) { return std::max(0, g_ini.geti("boost." + p.id, 0)); }
int64_t upgradeCost(const Place& p) { return levelOf(p) >= kMaxLevel ? 0 : (p.price / 4 * (levelOf(p) + 1) + 2500) / 5000 * 5000; }
int64_t incomeOf(const Place& p) {
    const int64_t base = p.income * (100 + 20 * levelOf(p)) / 100;
    return (boostOf(p) > 0 ? base * 3 / 2 : base) / 100 * 100;
}
int64_t dailyTotal() {
    int64_t t = 0;
    for (const Place& p : g_all) t += owned(p) ? incomeOf(p) : 0;
    return t;
}
int64_t uncollected() { return _atoi64(g_ini.get("uncollected", "0").c_str()); }

// Into BuckMe up to its cap; the rest waits. True if anything went in. With Leonida Account (bank.cpp) the rest goes to the
// bank account instead, or all of it with bank.ini income=bank.
bool deposit(int64_t amount) {
    if (bank::linked()) {  // all to the bank account, or into BuckMe with what it doesn't take going there (homes.cpp refund)
        if (bank::allIncome()) bank::add(amount, "Vice Living: business income");
        else homes::refundBank(amount);
        return true;
    }
    int64_t bal[4] = {};
    if (wallet::balances(bal) != wallet::Result::Ok) {
        g_ini.set("uncollected", std::to_string(uncollected() + amount)), saveIni();
        return false;
    }
    const int64_t room = std::max<int64_t>(0, wallet::kBuckMeCap - bal[1]);
    const int64_t in = std::min(room, amount);
    if (in > 0) homes::refundBank(in);
    g_ini.set("uncollected", std::to_string(uncollected() + (amount - in)));
    saveIni();
    return in > 0;
}

void payday() {
    const int64_t biz = dailyTotal(), rent = homes::rentTotal(), total = biz + rent;
    if (total <= 0) return;
    int n = 0;
    for (Place& p : g_all) {
        if (!owned(p)) continue;
        ++n;
        if (boostOf(p) > 0) {  // a restock lasts kBoostDays paydays
            g_ini.seti("boost." + p.id, boostOf(p) - 1);
            if (boostOf(p) == 0) util::notify("%s needs restocking: its extra income has run out", p.name.c_str());
        }
    }
    saveIni();
    deposit(total);
    const char* where = bank::linked() && bank::allIncome() ? "bank" : "BuckMe";
    const std::string what = n && rent ? util::fmt("Your business%s made %s and your tenants paid %s today (%s)", n == 1 ? "" : "es", homes::moneyText(biz).c_str(), homes::moneyText(rent).c_str(), where)
                           : rent ? util::fmt("Your tenants paid %s today (%s)", homes::moneyText(rent).c_str(), where)
                           : n == 1 ? util::fmt("Your business made %s today (%s)", homes::moneyText(biz).c_str(), where)
                           : util::fmt("Your %d businesses made %s today (%s)", n, homes::moneyText(biz).c_str(), where);
    util::notify("%s", what.c_str());
    util::log("businesses: payday %lld from %d places, rent %lld from %d homes, uncollected now %lld", (long long)biz, n, (long long)rent, homes::rentedCount(), (long long)uncollected());
}

// The place's ground height: locations.txt has none (z 0), and a blip under the ground crashed the game when you came
// near it (Taco Bomb, 6 times, 2026-12-15). Learned on a visit (Go There) or when you come within 120 m.
float knownZ(const Place& p) { return strtof(g_ini.get("z." + p.id, "0").c_str(), nullptr); }
void learnZ(const Place& p, float z) {
    if (!std::isfinite(z) || z == 0.f || std::fabs(knownZ(p) - z) < 0.5f) return;
    g_ini.set("z." + p.id, util::fmt("%.1f", z)), saveIni();
}
float groundUnder(const Place& p) {
    const Vector3 me = game::coords(game::me());
    if (std::hypot(me.x - p.at.x, me.y - p.at.y) > 120.f) return 0.f;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(p.at.x, p.at.y, me.z + 80.f), game::vec(p.at.x, p.at.y, me.z - 80.f), 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return 0.f;
    return end[2];
}

// Owned places get the same blip as a home for sale (style and icon as homes.cpp uses them), once their height is known.
void updateBlips() {
    if (!engine::blips::available()) return;
    for (Place& p : g_all) {
        const bool want = owned(p);
        if (p.blip && !engine::blips::exists(p.blip)) p.blip = 0;
        if (!want) { if (p.blip) engine::blips::remove(p.blip), p.blip = 0; continue; }
        if (knownZ(p) == 0.f) learnZ(p, groundUnder(p));
        if (!p.blip && knownZ(p) != 0.f) {
            p.blip = engine::blips::addAt(engine::Vec3{p.at.x, p.at.y, knownZ(p)}, util::joaat("blip_style_store"));
            engine::blips::setIcon(p.blip, util::joaat("blip_app_property"));
            engine::blips::setScale(p.blip, 0.8f);
        }
    }
}

void buy(int i) {
    jobs::post("Buying a business", [i] {
        Place& p = g_all[size_t(i)];
        if (owned(p)) return util::notify("You already own it");
        std::string how;
        if (!homes::charge(p.price, &how)) return util::notify("Can't buy %s: %s", p.name.c_str(), how.c_str());
        g_ini.seti("own." + p.id, 1), g_ini.set("paid." + p.id, std::to_string(p.price)), saveIni();
        util::notify("You own %s (%s, %s). It pays %s a day.", p.name.c_str(), homes::moneyText(p.price).c_str(), how.c_str(), homes::moneyText(incomeOf(p)).c_str());
        updateBlips();
        ui::refresh();
    });
}
void sell(int i) {
    jobs::post("Selling a business", [i] {
        Place& p = g_all[size_t(i)];
        if (!owned(p)) return;
        const int64_t back = _atoi64(g_ini.get("paid." + p.id, std::to_string(p.price)).c_str()) * 70 / 100;
        for (const char* k : {"own.", "paid.", "lvl.", "boost."}) g_ini.set(std::string(k) + p.id, "");
        saveIni();
        if (bank::linked()) homes::refundBank(back);  // a sale isn't income: BuckMe, what it can't take into the bank account
        else deposit(back);
        util::notify("Sold %s: %s back to BuckMe", p.name.c_str(), homes::moneyText(back).c_str());
        updateBlips();
        ui::refresh();
    });
}
// ---- restock runs (2026-12-19, #9): pick up supplies at a place 0.4 to 2 km away, bring them back ----
// Guided by a pink objective blip (this game build has no native to set the map's waypoint, and the GPS route is VISE's own).
// Blip heights: the community list has none, and a blip under the ground crashed the game (Taco Bomb): the blip starts 30 m
// over the ground you or the business stand on, and drops to the real ground once you're within 120 m of it.
struct Run { int place = -1, stage = 0; Vector3 sup{}; std::string supName; double started = 0; int blip = 0; bool grounded = false; };
Run g_run;
constexpr double kRunSecs = 20 * 60;
float groundAt(float x, float y) {
    const Vector3 me = game::coords(game::me());
    if (std::hypot(me.x - x, me.y - y) > 120.f) return 0.f;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, me.z + 80.f), game::vec(x, y, me.z - 80.f), 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return 0.f;
    return end[2];
}
void runBlipAt(const Vector3& at, bool exact) {
    if (!engine::blips::available()) return;
    const engine::Vec3 v{at.x, at.y, exact ? at.z : at.z + 30.f};
    if (g_run.blip && engine::blips::exists(g_run.blip)) { engine::blips::moveTo(g_run.blip, v); return; }
    g_run.blip = engine::blips::addAt(v, util::joaat("blip_style_objective"));
    engine::blips::setIcon(g_run.blip, util::joaat("blip_van"));
    engine::blips::setPriority(g_run.blip, 10);
}
void endRun(const char* why) {
    if (g_run.blip) engine::blips::remove(g_run.blip);
    if (why) util::log("businesses: restock run ended: %s", why);
    g_run = Run{};
    ui::refresh();
}
std::string startRun(int i) {
    Place& p = g_all[size_t(i)];
    if (!owned(p)) return "You don't own it";
    if (g_run.place >= 0) return g_run.place == i ? "This run is under way" : "Finish the run for " + g_all[size_t(g_run.place)].name + " first";
    if (boostOf(p) > 0) return util::fmt("Still stocked for %d more day%s", boostOf(p), boostOf(p) == 1 ? "" : "s");
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    // the supplier: a place 0.4 to 2 km from the business (wider if none), a different one each in-game day
    std::vector<std::pair<float, int>> cand;
    for (float lo : {400.f, 200.f})
        if (cand.empty())
            for (int k = 0; k < int(g_all.size()); ++k) {
                const Place& q = g_all[size_t(k)];
                const float d = std::hypot(q.at.x - p.at.x, q.at.y - p.at.y);
                if (k != i && !owned(q) && q.id != "L306" && d >= lo && d <= (lo > 300.f ? 2000.f : 4000.f)) cand.push_back({std::fabs(d - 900.f), k});
            }
    if (cand.empty()) return "No supplier near enough";
    std::sort(cand.begin(), cand.end());
    const int pick = cand[size_t((CLOCK::GET_CLOCK_DAY_OF_MONTH() + i) % int(std::min<size_t>(5, cand.size())))].second;
    const Place& q = g_all[size_t(pick)];
    g_run = Run{};
    g_run.place = i, g_run.stage = 1, g_run.sup = q.at, g_run.supName = q.name, g_run.started = util::now();
    const float baseZ = knownZ(p) != 0.f ? knownZ(p) : game::coords(game::me()).z;
    g_run.sup.z = baseZ;
    runBlipAt(g_run.sup, false);
    util::notify("Restock run: pick up supplies at %s (%s), %.1f km away. Pink van on the map.", q.name.c_str(), q.district.c_str(),
                 game::dist(game::coords(game::me()), q.at) / 1000.f);
    util::log("businesses: restock run for %s: supplies at %s %s (%.0f, %.0f), %.0f m from the business", p.name.c_str(), q.id.c_str(), q.name.c_str(), q.at.x, q.at.y,
              std::hypot(q.at.x - p.at.x, q.at.y - p.at.y));
    return "Restock run: supplies at " + q.name;
}
// UI fiber, twice a second while a run is on
void runTick(double now) {
    if (g_run.place < 0) return;
    Place& p = g_all[size_t(g_run.place)];
    if (!owned(p)) return endRun("sold");
    if (now - g_run.started > kRunSecs) { util::notify("The restock run for %s ran out of time", p.name.c_str()); return endRun("time"); }
    if (g_run.blip && !engine::blips::exists(g_run.blip)) g_run.blip = 0, runBlipAt(g_run.stage == 1 ? g_run.sup : p.at, g_run.grounded);
    const Vector3 me = game::coords(game::me());
    const Vector3 to = g_run.stage == 1 ? g_run.sup : game::vec(p.at.x, p.at.y, knownZ(p));
    const float d = std::hypot(me.x - to.x, me.y - to.y);
    if (!g_run.grounded && d < 120.f) {
        const float z = groundAt(to.x, to.y);
        if (z != 0.f) { g_run.grounded = true; runBlipAt(game::vec(to.x, to.y, z), true); if (g_run.stage == 2) learnZ(p, z); }
    }
    if (d > (g_run.stage == 1 ? 20.f : 25.f)) return;  // the community list's places are approximate
    if (g_run.stage == 1) {
        g_run.stage = 2, g_run.grounded = false;
        const float z = knownZ(p);
        runBlipAt(game::vec(p.at.x, p.at.y, z != 0.f ? z : me.z), z != 0.f);
        g_run.grounded = z != 0.f;
        util::notify("Supplies loaded: take them back to %s (%.1f km)", p.name.c_str(), std::hypot(me.x - p.at.x, me.y - p.at.y) / 1000.f);
        util::log("businesses: restock run: supplies picked up at %s", g_run.supName.c_str());
        ui::refresh();
        return;
    }
    g_ini.seti("boost." + p.id, kBoostDays), saveIni();
    util::notify("%s is restocked: it makes %s a day for the next %d days", p.name.c_str(), homes::moneyText(incomeOf(p)).c_str(), kBoostDays);
    endRun("done");
}
void upgrade(int i) {
    jobs::post("Upgrading a business", [i] {
        Place& p = g_all[size_t(i)];
        if (!owned(p) || levelOf(p) >= kMaxLevel) return;
        const int64_t cost = upgradeCost(p);
        std::string how;
        if (!homes::charge(cost, &how)) return util::notify("Can't upgrade %s: %s", p.name.c_str(), how.c_str());
        g_ini.seti("lvl." + p.id, levelOf(p) + 1);
        g_ini.set("paid." + p.id, std::to_string(_atoi64(g_ini.get("paid." + p.id, std::to_string(p.price)).c_str()) + cost));
        saveIni();
        util::notify("%s upgraded to level %d (%s, %s): it makes %s a day now", p.name.c_str(), levelOf(p), homes::moneyText(cost).c_str(), how.c_str(),
                     homes::moneyText(incomeOf(p)).c_str());
        ui::refresh();
    });
}

void stepOutFront(const Vector3 place);
// Never lands on the roof: landing on Taco Bomb's roof crashed the game 5 times in a row (2026-12-15, a plain lab tp
// too, about 2 s after landing), so land 25 m off it, then step to the lowest ground around it.
void goTo(int i) {
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    if (teleport::busy()) return util::notify("Still teleporting");
    const Vector3 place = g_all[size_t(i)].at;
    const std::string name = g_all[size_t(i)].name;
    jobs::post("Going to a business", [place, name] {
        teleport::Request r;
        r.to = game::vec(place.x, place.y + 25.f, 0.f);  // beside it, not on it; then the street (stepOutFront)
        r.mode = teleport::Mode::Ground;
        r.quiet = true;
        r.label = name;
        const teleport::Result res = teleport::land(r);
        if (!res.ok) return util::notify("Couldn't get to %s", name.c_str());
        stepOutFront(place);
        util::notify("Teleported to %s", name.c_str());
    });
}

// Worker fiber, after hovering over the place: the lowest ground on a ring around the place is the street or the lot out front.
bool frontSpotOf(const Vector3 place, Vector3* spot);
void stepOutFront(const Vector3 place) {
    {
        const Vector3 c = game::coords(game::me());
        if (std::hypot(c.x - place.x, c.y - place.y) > 40.f) return;
    }
    Vector3 at;
    if (!frontSpotOf(place, &at)) return;
    const float dx = place.x - at.x, dy = place.y - at.y, d = std::hypot(dx, dy);
    // A teleport of its own, not just the position: the first one's watch took a step down off a roof for sinking
    // through it and put you back on top (V-Rock Café, v1.11.1).
    teleport::Request r;
    r.to = game::vec(at.x, at.y, at.z + 1.0f), r.mode = teleport::Mode::Exact, r.quiet = true, r.remember = false, r.label = "out front";
    r.heading = true, r.headingRad = std::atan2(-dx, dy);
    const teleport::Result res = teleport::land(r);
    util::log("businesses: out front at (%.1f, %.1f, %.1f), %.1f m from the place%s", at.x, at.y, at.z, d, res.ok ? "" : ": couldn't step there");
}
// The street or lot out front (worker fiber, the place streamed in): the most open flat ground on rings around it,
// near the lowest dry ground (homes::openSpotNear), out to 50 m: a big building's roof filled 26 m (V-Rock Café, v1.11.1).
bool frontSpotOf(const Vector3 place, Vector3* spot) {
    // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING isn't in this build (calling it stalled the worker, 2026-12-15): look down
    // from above on rings around the place instead.
    int clear = 0;
    if (!homes::openSpotNear(place, {7.f, 11.f, 15.f, 20.f, 26.f, 33.f, 40.f, 50.f}, 3.0f, nullptr, spot, &clear)) {
        util::log("businesses: out front: no ground found, staying");
        return false;
    }
    for (const Place& pl : g_all)
        if (pl.at.x == place.x && pl.at.y == place.y && knownZ(pl) == 0.f) learnZ(pl, groundUnder(pl));
    util::log("businesses: out front: %d of 12 clear", clear);
    return true;
}
std::string photoOf(const Place& p) { return "phone\\biz\\" + p.id + ".jpg"; }

void placePage(ui::Menu& m) {
    if (g_cur < 0 || g_cur >= int(g_all.size())) return;
    const int i = g_cur;
    const Place& p = g_all[size_t(i)];
    m.title = p.name;
    m.info("What It Is", shownCat(p.category), [i] { return shownCat(g_all[size_t(i)].category); }).photo(photoOf(p));
    m.info("Where", p.region, [i] {
        const float d = game::dist(game::coords(game::me()), g_all[size_t(i)].at);
        return util::fmt("%s, %.1f km", g_all[size_t(i)].district.c_str(), d / 1000.f);
    });
    m.info("Pays", "Every in-game day at midnight, into BuckMe.", [i] { return homes::moneyText(g_all[size_t(i)].income) + " a day"; });
    m.action("Go There", "Free fast travel to it. Places come from a community map and are approximate.", [i] { goTo(i); });
    if (!owned(p))
        m.action("Buy", "Paid from pocket cash when it covers it, else from BuckMe.", [i] { buy(i); }).val([i] { return homes::moneyText(g_all[size_t(i)].price); });
    else
        m.action("Sell", "70% of what you paid, into BuckMe. It stops paying.", [i] { sell(i); })
            .val([i] { return homes::moneyText(_atoi64(g_ini.get("paid." + g_all[size_t(i)].id, "0").c_str()) * 70 / 100); });
}

}  // namespace

int buildMenu() {
    g_main = ui::create("Businesses", "biz");
    g_mine = ui::create("My Businesses", "biz");
    g_sale = ui::create("Businesses For Sale", "biz");
    g_cat = ui::create("Businesses For Sale", "biz");
    g_page = ui::create("Business", "biz");

    ui::get(g_main).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        if (g_all.empty()) { m.info("No places", "ViceLiving\\locations.txt is missing or has no shops, restaurants or gas stations."); return; }
        int n = 0;
        for (const Place& p : g_all) n += owned(p) ? 1 : 0;
        m.info("Income", "What your businesses pay each in-game day, at midnight.", [] { return homes::moneyText(dailyTotal()) + " a day"; });
        if (uncollected() > 0)
            m.action("Collect", "Income BuckMe couldn't hold when it was paid (BuckMe has a cap).", [] {
                jobs::post("Collecting", [] {
                    const int64_t u = uncollected();
                    g_ini.set("uncollected", "0"), saveIni();
                    deposit(u);
                    util::notify(uncollected() > 0 ? "BuckMe is full: %s still waiting" : "Collected", homes::moneyText(uncollected()).c_str());
                    ui::refresh();
                });
            }).val([] { return homes::moneyText(uncollected()); });
        m.link("My Businesses", g_mine, "The places you own.").val([n] { return std::to_string(n); });
        m.link("For Sale", g_sale, "Shops, restaurants and bars, gas stations, motels, clubs, services.");
    };
    ui::get(g_mine).rebuild = [](ui::Menu& m) {
        bool any = false;
        for (int i = 0; i < int(g_all.size()); ++i) {
            if (!owned(g_all[size_t(i)])) continue;
            any = true;
            m.link(g_all[size_t(i)].name, g_page, shownCat(g_all[size_t(i)].category) + ", " + g_all[size_t(i)].district, [i] { g_cur = i; }).photo(photoOf(g_all[size_t(i)]))
                .val([i] { return homes::moneyText(g_all[size_t(i)].income) + "/day"; });
        }
        if (!any) m.info("None yet", "Buy one under For Sale.");
    };
    ui::get(g_sale).rebuild = [](ui::Menu& m) {
        for (size_t c = 0; c < g_cats.size(); ++c) {
            int n = 0;
            for (const Place& p : g_all) n += p.category == g_cats[c] && !owned(p) ? 1 : 0;
            const int ci = int(c);
            const Band* b = bandOf(g_cats[c]);
            m.link(shownCat(g_cats[c]), g_cat, util::fmt("%d places, %s to %s.", n, homes::moneyText(b->lo).c_str(), homes::moneyText(b->hi).c_str()),
                   [ci] { g_curCat = ci; ui::get(g_cat).filter.clear(); })
                .val([n] { return std::to_string(n); });
        }
    };
    ui::get(g_cat).rebuild = [](ui::Menu& m) {
        if (g_curCat < 0 || g_curCat >= int(g_cats.size())) return;
        m.title = shownCat(g_cats[size_t(g_curCat)]);
        m.action("Search...", "Find by name or district.", [] {
            ui::textInput("Search places:", ui::get(g_cat).filter, [](const std::string& s) { ui::get(g_cat).filter = s; ui::refresh(); });
        });
        const std::string f = util::lower(ui::get(g_cat).filter);
        for (int i = 0; i < int(g_all.size()); ++i) {
            const Place& p = g_all[size_t(i)];
            if (p.category != g_cats[size_t(g_curCat)] || owned(p)) continue;
            if (!f.empty() && util::lower(p.name).find(f) == std::string::npos && util::lower(p.district).find(f) == std::string::npos) continue;
            m.link(p.name, g_page, p.district + ". Pays " + homes::moneyText(p.income) + " a day.", [i] { g_cur = i; }).photo(photoOf(p))
                .val([i] { return homes::moneyText(g_all[size_t(i)].price); });
        }
    };
    ui::get(g_page).rebuild = placePage;
    return g_main;
}

// UI fiber: payday when the game clock passes midnight (sleeping through it counts); blips for what you own.
void tick(double now) {
    static double next = 0, nextRun = 0;
    if (now >= nextRun && g_loaded) nextRun = now + 0.5, runTick(now);
    if (now < next) return;
    next = now + 2.0;
    if (!g_loaded) load();
    static double blipsAt = 0;
    if (now - blipsAt > 5.0) blipsAt = now, updateBlips();
    const int h = CLOCK::GET_CLOCK_HOURS();
    if (g_lastHour >= 0 && h < g_lastHour) jobs::post("Payday", [] { payday(); });  // the deposit waits for the game
    g_lastHour = h;
}

std::string phoneAct(const std::string& act, const std::string& id);
// ---- the keys to your places (v1.16, issue #9; doors.cpp): a door within 25 m of a place you own is yours. Its doors open
// for you, staff-only ones too, and you can lock them all; a wanted level that starts there is cleared (homes.cpp). ----
int placeOfDoor(const Vector3& p) {
    if (!g_loaded) load();
    int best = -1;
    float bd = 25.f;
    for (size_t i = 0; i < g_all.size(); ++i)
        if (owned(g_all[i])) {
            const Vector3& a = g_all[i].at;  // the list's places have no height (z 0): on the map, flat
            const float d = a.z == 0.f ? std::hypot(p.x - a.x, p.y - a.y) : game::dist(p, a);
            if (d < bd) bd = d, best = int(i);
        }
    return best;
}
bool ownedNear(const Vector3& p, float r) {  // a place of yours within r m (flat)
    if (!g_loaded) load();
    for (const Place& pl : g_all) if (owned(pl) && std::hypot(p.x - pl.at.x, p.y - pl.at.y) < r) return true;
    return false;
}
bool atYourPlace(const Vector3& p) { return placeOfDoor(p) >= 0; }
bool lockedByYou(int i) { return i >= 0 && i < int(g_all.size()) && g_ini.geti("locked." + g_all[size_t(i)].id, 0) == 1; }
void setLocked(int i, bool on) {
    if (i < 0 || i >= int(g_all.size())) return;
    g_ini.set("locked." + g_all[size_t(i)].id, on ? "1" : "");
    saveIni();
}
std::string placeName(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].name : std::string(); }

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "test" || sub == "untest") {  // test|untest ID: owned for testing, nothing paid (the keys to it, v1.16)
        if (!g_loaded) load();
        int i = -1;
        for (size_t k = 0; k < g_all.size(); ++k) if (g_all[k].id == arg) i = int(k);
        if (i < 0) return "no such id";
        g_ini.set("own." + g_all[size_t(i)].id, sub == "test" ? "1" : "");
        if (sub == "untest") g_ini.set("locked." + g_all[size_t(i)].id, "");
        saveIni();
        return (sub == "test" ? "owned for testing: " : "not yours now: ") + g_all[size_t(i)].name;
    }
    if (!g_loaded) load();
    if (sub == "count") {
        std::string out = util::fmt("%zu places:", g_all.size());
        for (const std::string& c : g_cats) {
            int n = 0;
            for (const Place& p : g_all) n += p.category == c;
            out += util::fmt(" %s %d", c.c_str(), n);
        }
        return out;
    }
    if (sub == "find") {
        for (int i = 0; i < int(g_all.size()); ++i)
            if (util::lower(g_all[size_t(i)].name).find(util::lower(arg)) != std::string::npos)
                return util::fmt("%s %s (%s) %lld pays %lld", g_all[size_t(i)].id.c_str(), g_all[size_t(i)].name.c_str(), g_all[size_t(i)].district.c_str(),
                                 (long long)g_all[size_t(i)].price, (long long)g_all[size_t(i)].income);
        return "none";
    }
    auto byId = [&](const std::string& id) {
        for (int i = 0; i < int(g_all.size()); ++i)
            if (g_all[size_t(i)].id == id) return i;
        return -1;
    };
    if (sub == "buy") { const int i = byId(arg); if (i < 0) return "no such id"; buy(i); return "buying"; }
    if (sub == "sell") { const int i = byId(arg); if (i < 0) return "no such id"; sell(i); return "selling"; }
    if (sub == "go") { const int i = byId(arg); if (i < 0) return "no such id"; goTo(i); return "going"; }
    if (sub == "payday") { payday(); return util::fmt("paid %lld, uncollected %lld", (long long)dailyTotal(), (long long)uncollected()); }
    if (sub == "restock") { const int i = byId(arg); if (i < 0) return "no such id"; return startRun(i); }
    if (sub == "upgrade") { const int i = byId(arg); if (i < 0) return "no such id"; return phoneAct("upgrade", arg); }
    if (sub == "run") return g_run.place < 0 ? "no run" : util::fmt("run for %s, stage %d, supplies at %s (%.0f, %.0f), %.0f s left", g_all[size_t(g_run.place)].name.c_str(),
                                                                  g_run.stage, g_run.supName.c_str(), g_run.sup.x, g_run.sup.y, kRunSecs - (util::now() - g_run.started));
    return "biz count|find NAME|buy ID|sell ID|go ID|payday|restock ID|upgrade ID|run";
}

// Phone (2026-12-15): the Businesses app is this feature's main page; the photo studio walks every place.
int phonePage() { return g_main; }
int placeCount() { if (g_all.empty()) load(); return int(g_all.size()); }
std::string placeId(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].id : std::string(); }
Vector3 placeAt(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].at : Vector3{}; }
bool frontSpot(Vector3 place, Vector3* spot) { return frontSpotOf(place, spot); }

std::string phoneJson() {
    if (g_all.empty()) load();
    std::string s = util::fmt("\"bizIncome\":%lld,\"biz\":[", (long long)dailyTotal());
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Place& p = g_all[i];
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"cat\":%s,\"area\":%s,\"price\":%lld,\"income\":%lld,\"owned\":%s", i ? "," : "",
                       phone::js(p.id).c_str(), phone::js(p.name).c_str(), phone::js(shownCat(p.category)).c_str(), phone::js(p.district).c_str(),
                       (long long)p.price, (long long)(owned(p) ? incomeOf(p) : p.income), owned(p) ? "true" : "false");
        if (owned(p))  // level, the next upgrade's cost (0: top level), restocked days left, the run under way for it
            s += util::fmt(",\"lvl\":%d,\"up\":%lld,\"boost\":%d,\"run\":%s", levelOf(p), (long long)upgradeCost(p), boostOf(p),
                           phone::js(g_run.place == int(i) ? (g_run.stage == 1 ? "Pick up the supplies at " + g_run.supName : "Bring the supplies back here") : std::string()).c_str());
        s += "}";
    }
    return s + "]";
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (g_all.empty()) load();
    int i = -1;
    for (size_t k = 0; k < g_all.size(); ++k)
        if (g_all[k].id == id) i = int(k);
    if (i < 0) return "No such place";
    if (act == "buy") {
        const std::string no = owned(g_all[size_t(i)]) ? std::string() : homes::cantAfford(g_all[size_t(i)].price);
        if (!no.empty()) return no;
        buy(i);
        return "Buying " + g_all[size_t(i)].name;
    }
    if (act == "sell") { if (g_run.place == i) endRun("sold"); sell(i); return "Selling " + g_all[size_t(i)].name; }
    if (act == "go") { goTo(i); return "Going to " + g_all[size_t(i)].name; }
    if (act == "upgrade") {
        const Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        if (levelOf(p) >= kMaxLevel) return "It's at the top level";
        const std::string no = homes::cantAfford(upgradeCost(p));
        if (!no.empty()) return no;
        upgrade(i);
        return "Upgrading " + p.name;
    }
    if (act == "restock") return startRun(i);
    if (act == "cancelrun") { if (g_run.place != i) return "No run under way for it"; endRun("cancelled"); return "Restock run cancelled"; }
    return "Unknown request";
}

}  // namespace biz
