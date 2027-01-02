// Kerosene - Businesses (2026-12-15): buy the places on the map (shops, restaurants, gas stations, motels, clubs,
// barbers, garages...) and they pay you every in-game day. The game has no business you can own in free roam
// (GAME-INTERNALS.md 7), so this is our own: the places come from Kerosene\locations.txt (named, with their district),
// prices and income are ours, steady per place. Income is paid at midnight (game clock) into BuckMe; what BuckMe can't
// hold goes to your savings. Kept in Kerosene\businesses.ini: own.<id>=1, paid.<id>, uncollected, lastday.
#include "addons.h"
#include <utility>
#include <set>
#include "kerosene.h"
#include "worlds.h"
#include "labels.h"
#include "parts.h"
#include "lang.h"
#include "config.h"
#include "counter.h"
#include "staff.h"
#include "standing.h"
#include "career.h"
#include "crime.h"
#include "dealer.h"
#include "doors.h"
// bank.cpp: the link to Leonida Account
namespace bank { bool linked(); bool allIncome(); bool add(int64_t, const std::string&); void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); void news(const std::string& line); }
#include <functional>
#include <random>
namespace economy {  // economy.cpp: prices that move, running costs, loans, the books
void watch(double now, bool loaded); bool freshOn();
struct Day { int64_t takings = 0, costs = 0, rent = 0, bills = 0, loans = 0, fees = 0; int64_t net() const; };
int mode(); bool loansOn(); int incomePercent(); int costsPercent(); int chance(int n); int weekday(); int dateNumber();
int64_t priceNow(const std::string& district, int64_t base); std::string marketText(const std::string& district);
void marketDay(const std::vector<std::string>& districts);
int64_t overdue(); bool settle(int64_t amount); void clearOverdue(); int64_t lateFee(); bool carried();
int64_t downPayment(int64_t price); int loanDays(const std::string& kind); int64_t loanDaily(const std::string& kind, int64_t price);
std::string cantBorrow(int64_t price); void borrow(const std::string& kind, const std::string& id, const std::string& name, int64_t price);
int64_t owes(const std::string& kind, const std::string& id); void closeLoan(const std::string& kind, const std::string& id);
int64_t loansDay(std::vector<std::string>* news); void write(const Day& d);
bool introduced(); void setIntroduced();
}
namespace phone { void touch(); }
namespace needs { bool great(); bool unwashed(); }  // needs.cpp
namespace skills { void did(const std::string& kind); int worth(const char* key); }  // skills.cpp (v1.26)
namespace trouble { int placeNow(); }  // trouble.cpp
namespace word { int off(const std::string& id); void bought(const std::string& id); }  // word.cpp (v1.31)
namespace night { std::string json(int i); void sold(const std::string& id); }  // night.cpp (v1.31)
namespace backroom { std::string json(int i); void midnight(std::vector<std::string>* news); void sold(const std::string& id); }  // backroom.cpp (v1.30)
namespace garages { std::vector<std::pair<Vector3, std::string>> houseFronts(); }  // garages.cpp: customers' driveways
namespace homes {  // homes.cpp: the most open flat ground near a place
std::string payBack(int64_t amount);
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
void day(int64_t* rent, int64_t* bills, std::vector<std::string>* news);  // homes.cpp: one midnight for your homes
void districts(std::vector<std::string>* out);  // homes.cpp: the areas its homes are in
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
    int blipKind = 0;  // the blip drawn: 0 for sale, 1 yours, 2 Crane's (career.cpp)
    bool blipHigh = false;  // drawn over the ground, whose height isn't known yet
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
std::wstring iniPath() { return worlds::dir() + L"businesses.ini"; }
void saveIni() { g_ini.save(iniPath(), "Vice Living: your businesses (Businesses page). own.<place id>=1, paid.<id>: price paid, uncollected: your savings, money BuckMe had no room for"); }
bool owned(const Place& p) { return g_ini.geti("own." + p.id, 0) == 1; }
std::map<std::string, std::string> g_lines;  // an add-on's places for sale, as they're written down when you buy one (place.<id>)

void load() {
    g_loaded = true;
    g_all.clear(), g_cats.clear();
    g_ini.load(iniPath());
    std::set<std::string> seen;  // the community list has a few places twice (Pizza This, La Cascara Motel): listed twice, one bought paid twice (v1.11.1)
    for (const std::string& raw : config::part(config::Businesses) ? util::readLines(util::dataDir() + L"locations.txt") : std::vector<std::string>()) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 9) continue;
        const Band* b = bandOf(util::trim(f[6]));
        if (!b) continue;
        Place p;
        p.id = util::trim(f[0]), p.region = util::trim(f[4]), p.district = util::trim(f[5]), p.category = b->cat, p.name = unquote(f[8]);
        if (p.district.empty() || p.district == "Leonida (unspecified)") p.district = "Rural Leonida";  // shown on the phone, by area
        if (p.district == "Other") p.district = p.region;  // ("Vice Beach / Other": the part of the city says more)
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
    bool kept = false;
    g_lines.clear();
    for (const addon::Folder& a : addon::on())  // (v1.26) add-ons': name|kind|x|y|z|area|price|income
        for (const addon::Line& l : config::part(config::Businesses) ? addon::lines(a, "businesses.txt", 7) : std::vector<addon::Line>()) {
            Place p;
            p.name = addon::clean(l.f[0], 40), p.district = p.region = addon::clean(l.f[5], 30);
            const Band* b = nullptr;
            for (const Band& k : kBands) if (l.f[1] == k.cat || l.f[1] == k.shown) b = &k;
            char *ex = nullptr, *ey = nullptr, *ez = nullptr;
            p.at = game::vec(strtof(l.f[2].c_str(), &ex), strtof(l.f[3].c_str(), &ey), strtof(l.f[4].c_str(), &ez));
            const auto wrong = [&](const char* what) { addon::bad(a.name, "businesses.txt", l.nr, what); };
            if (!b) { wrong("there's no such kind of business"); continue; }
            if (p.name.empty() || p.district.empty()) { wrong("it needs a name and an area"); continue; }
            if (*ex || *ey || *ez || l.f[2].empty() || l.f[3].empty() || l.f[4].empty() || !(std::fabs(p.at.x) < 14000.f && std::fabs(p.at.y) < 14000.f && p.at.z > -60.f && p.at.z < 1500.f)) { wrong("that place isn't on the map"); continue; }
            p.price = addon::price(l.f[6]), p.income = l.f.size() > 7 && !l.f[7].empty() ? addon::price(l.f[7]) : std::max<int64_t>(100, (p.price / 40 + 50) / 100 * 100);
            if (p.price < 1000 || p.income <= 0 || p.income > p.price / 10) { wrong("a price of $1,000 or more, and at most a tenth of it as income"); continue; }
            p.id = util::fmt("AD%08X", util::joaat((a.name + "/" + p.name).c_str())), p.category = b->cat;
            if (!seen.insert(p.id).second) { wrong("that name is there twice"); continue; }
            const std::string line = util::fmt("%s|%s|%.3f|%.3f|%.3f|%s|%lld|%lld", p.name.c_str(), b->cat, p.at.x, p.at.y, p.at.z, p.district.c_str(), (long long)p.price, (long long)p.income);
            if (owned(p)) { if (g_ini.get("place." + p.id) != line) g_ini.set("place." + p.id, line), kept = true; }
            else if (std::any_of(g_ini.kv.begin(), g_ini.kv.end(), [&](const auto& k) {  // yours already, from that add-on under another folder name
                         if (k.first.rfind("place.AD", 0) != 0 || g_ini.geti("own." + k.first.substr(6), 0) != 1) return false;
                         const std::vector<std::string> f = util::split(k.second, '|');
                         return f.size() >= 5 && f[0] == p.name && std::hypot(strtof(f[2].c_str(), nullptr) - p.at.x, strtof(f[3].c_str(), nullptr) - p.at.y) < 5.f;
                     })) { seen.erase(p.id); addon::added(a.name, "places"); continue; }
            g_lines[p.id] = line;
            if (std::find(g_cats.begin(), g_cats.end(), p.category) == g_cats.end()) g_cats.push_back(p.category);
            addon::photo(a, l.f[0], util::dataDir() + L"phone\\biz\\" + util::toWide(p.id) + L".jpg");
            g_all.push_back(p), addon::added(a.name, "places");
        }
    // One you own whose add-on is switched off or gone: yours as it was (what it is was written down when you bought it)
    for (const auto& k : g_ini.kv) {
        if (k.first.rfind("place.AD", 0) != 0) continue;
        Place p;
        p.id = k.first.substr(6);
        const std::vector<std::string> f = util::split(k.second, '|');
        const Band* b = nullptr;
        if (f.size() >= 8) for (const Band& x : kBands) if (f[1] == x.cat) b = &x;
        if (!b || !owned(p) || !seen.insert(p.id).second) continue;
        p.name = f[0], p.category = b->cat, p.district = p.region = f[5];
        p.at = game::vec(strtof(f[2].c_str(), nullptr), strtof(f[3].c_str(), nullptr), strtof(f[4].c_str(), nullptr));
        p.price = atoll(f[6].c_str()), p.income = atoll(f[7].c_str());
        if (std::find(g_cats.begin(), g_cats.end(), p.category) == g_cats.end()) g_cats.push_back(p.category);
        util::log("businesses: %s is yours, though its add-on isn't there", p.name.c_str());
        g_all.push_back(p);
    }
    if (kept) saveIni();
    std::sort(g_all.begin(), g_all.end(), [](const Place& a, const Place& b) { return a.district != b.district ? a.district < b.district : a.name < b.name; });
    util::log("businesses: %zu places for sale or owned", g_all.size());
}

std::string shownCat(const std::string& c) {
    const Band* b = bandOf(c);
    return b ? b->shown : c;
}
// ---- more to do (2026-12-19, #9): upgrades and restock runs ----
// Upgrades: up to 3 levels, each +20% income, costing a quarter of the price times the level (paid counts them, so a sale
// gives 80% of them back too). Restocked: +50% income for the next 3 paydays, after a run to a supplier and back.
constexpr int kMaxLevel = 3, kBoostDays = 3;
int levelOf(const Place& p) { return std::min(kMaxLevel, std::max(0, g_ini.geti("lvl." + p.id, 0))); }
int boostOf(const Place& p) { return std::max(0, g_ini.geti("boost." + p.id, 0)); }
// Rating (v1.17): 0 to 50 tenths of a star, 3 stars to start. Deliveries on time, restocks and upgrades raise it; late or
// dropped orders lower it. It moves income from -30% (no stars) through 0 (3 stars) to +20% (5 stars).
constexpr int kRepStart = 30;
int repOf(const Place& p) { return std::min(50, std::max(0, g_ini.geti("rep." + p.id, kRepStart))); }
void addRep(const Place& p, int d) { g_ini.seti("rep." + p.id, std::min(50, std::max(0, repOf(p) + d))); }
// Prices (v1.17), as The Sims' markup: low makes 15% less but customers like it (+0.1 star each payday), high makes 20% more
// and they grumble (-0.1 star each payday). 0 low, 1 normal, 2 high.
int priceOf(const Place& p) { return std::min(2, std::max(0, g_ini.geti("price." + p.id, 1))); }
const char* priceName(int k) { return k == 0 ? "Low" : k == 2 ? "High" : "Normal"; }
// A manager (v1.17): restocks the place by themself whenever its stock runs out, and takes a quarter of its income for it.
bool hasManager(const Place& p) { return g_ini.geti("mgr." + p.id, 0) == 1; }
std::string managerName(const Place& p) { return hasManager(p) ? g_ini.get("mgrwho." + p.id) : std::string(); }  // (v1.30) one of your own people, moved up; "": from an agency
std::vector<staff::Worker> staffOf(const Place& p) { return staff::at(g_ini, p.id); }  // (v1.23) the people hired by name
int restockDays(const Place& p) { return kBoostDays + staff::extraDays(staffOf(p)); }
// How full the shelves are (v1.23): a restock's days end at a midnight, and the shelves empty evenly till then, hour by hour.
int minuteOfDay() { return CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(); }
void stockUp(const Place& p) {
    const int d = restockDays(p);
    g_ini.seti("boost." + p.id, d), g_ini.seti("full." + p.id, d * 1440 - minuteOfDay());
}
int stockPct(const Place& p) {
    const int left = boostOf(p) * 1440 - minuteOfDay(), full = std::max(1440, g_ini.geti("full." + p.id, restockDays(p) * 1440));
    return boostOf(p) <= 0 ? 0 : std::clamp((left * 100 + full - 1) / full, 1, 100);
}
std::string starsText(int rep) { return util::fmt("%d.%d stars", rep / 10, rep % 10); }
int64_t upgradeCost(const Place& p) { return levelOf(p) >= kMaxLevel ? 0 : (p.price / 4 * (levelOf(p) + 1) + 2500) / 5000 * 5000; }
// A chain (v1.30): places of the same kind buy together, and every one of them runs cheaper. Percent off the running costs.
int chainSize(const Place& p) {
    static std::map<std::string, int> n;  // (counted once a second: the phone asks for all 600 places in one go)
    static double at = -10;
    if (const double now = util::now(); now - at > 1) {
        at = now, n.clear();
        for (const Place& q : g_all) if (owned(q) && !career::rests(q.id)) ++n[q.category];
    }
    const auto it = n.find(p.category);
    return owned(p) && it != n.end() ? it->second : 0;
}
int chainPercent(const Place& p) { const int n = chainSize(p); return n < 2 ? 0 : std::min(12, 2 * n); }
// The books (v1.19, issue #12). Takings: 125% of the place's base income, moved by its level, rating, prices and stock and by
// the day of the week. Costs (rent, power, staff): 25% of the base whatever the day brings, a little more per level, and the
// manager's wage. A place left alone nets what it did before; a bad week with an empty shop can cost you.
int64_t takingsOf(const Place& p) {
    int64_t t = p.income * economy::incomePercent() / 100 * (economy::mode() == 0 ? 100 : 125) / 100;
    t = t * (100 + 20 * levelOf(p)) / 100 * (70 + repOf(p)) / 100 * (priceOf(p) == 0 ? 85 : priceOf(p) == 2 ? 120 : 100) / 100;
    if (economy::mode() == 0 && hasManager(p)) t = t * 75 / 100;  // relaxed: no costs, the manager takes a share as before
    t = t * (100 + staff::takingsPercent(staffOf(p)) + standing::takings(p.district)) / 100;  // (v1.30: and how the area likes you)
    return boostOf(p) > 0 ? t * 3 / 2 : t;
}
int64_t wageOf(const Place& p, bool ours = false) { return p.income * (ours || !managerName(p).empty() ? 20 : 25) / 100 * (100 + 20 * levelOf(p)) / 100; }  // a manager's, a day; one of your own people does it for less
int64_t costsOf(const Place& p) {
    const std::vector<staff::Worker> team = staffOf(p);
    const int64_t pay = staff::wages(team, p.income);  // (people are paid in a relaxed economy too)
    if (economy::mode() == 0) return pay;
    const int64_t run = p.income * 25 / 100 * (100 + 10 * levelOf(p)) / 100 * economy::costsPercent() / 100;
    return run * (100 - std::min(60, staff::savedPercent(team) + chainPercent(p))) / 100 + (hasManager(p) ? wageOf(p) : 0) + pay;
}
int64_t round100(int64_t v) { return (v >= 0 ? v + 50 : v - 50) / 100 * 100; }
int64_t incomeOf(const Place& p) { return round100(takingsOf(p) - costsOf(p)); }  // what an average day leaves you
// How busy a day is, in percent (0 Sunday .. 6 Saturday); every row averages 100 over the week.
int busy(const Place& p, int weekday) {
    static const int kNight[7] = {100, 80, 80, 90, 100, 120, 130}, kShops[7] = {95, 90, 90, 95, 100, 110, 120},
                     kStay[7] = {100, 85, 85, 90, 100, 120, 120}, kWork[7] = {70, 105, 105, 105, 105, 110, 100};
    const int d = ((weekday % 7) + 7) % 7;
    if (p.category == "Food & Drink" || p.category == "Entertainment & Leisure") return kNight[d];
    return p.category == "Shops" ? kShops[d] : p.category == "Hotels & Motels" ? kStay[d] : p.category == "Services" ? kWork[d] : 100;
}
// (v1.24) what somebody had before a career from nothing rests: it earns, costs and counts nothing till that's over
bool counts(const Place& p) { return owned(p) && !career::rests(p.id); }
int shutFor(const Place& p) { const int left = g_ini.geti("shut." + p.id, 0) - economy::dateNumber(); return left > 2 ? 0 : std::max(0, left); }  // (v1.28) closed by the police, that many more days; two at most, so more than that is from a later save
int64_t priceOfPlace(const Place& p) {
    const int64_t v = economy::priceNow(p.district, p.price);
    return owned(p) ? v : v * career::asks(p.id) / 100 * (100 - standing::cheaper(p.district)) / 100 * (100 - word::off(p.id)) / 100 / 100 * 100;  // (Crane wants more for one, or less; and who's liked there pays less, v1.30)
}
// What it sells for: 80% of today's price and of what its upgrades cost, more with a good rating and less with a bad one.
int64_t worthOf(const Place& p) {
    int64_t up = 0;
    for (int k = 0; k < levelOf(p); ++k) up += (p.price / 4 * (k + 1) + 2500) / 5000 * 5000;
    const int64_t v = (priceOfPlace(p) + up) * 80 / 100 * (85 + repOf(p) / 2) / 100 / 100 * 100;
    // taken from Crane at a cut price: it isn't money for nothing ("paid." has the upgrades in it)
    return g_ini.geti("crane." + p.id, 0) == 1 ? std::min(v, _atoi64(g_ini.get("paid." + p.id, std::to_string(v)).c_str())) : v;
}
int64_t dailyTotal() {
    int64_t t = 0;
    for (const Place& p : g_all) t += counts(p) ? incomeOf(p) : 0;
    return t;
}
int64_t uncollected() { return _atoi64(g_ini.get("uncollected", "0").c_str()); }

// Income: into BuckMe, what it has no room for into your savings or the linked bank account (homes.cpp refund); all of it to
// the bank account with bank.ini income=bank.
void deposit(int64_t amount) {
    if (bank::linked() && bank::allIncome() && !economy::freshOn()) bank::add(amount, "Vice Living: business income");  // (not on a fresh start: the account waits until it's over)
    else homes::payBack(amount);
}

// Something happens at one of your places (v1.17), at most one a payday, about one payday in four: a review, a break-in
// (none at a place you've locked up at its door), a health inspection at a restaurant or bar (an upgraded place or one
// with a manager passes). Returns what the day's income loses to it. The dev command biz event KIND picks the next one.
std::string g_nextEvent;
std::string guarded(const Place& p, std::mt19937& rng) {  // who of your people stopped it, "" when nobody did
    const std::vector<staff::Worker> team = staffOf(p);
    if (std::uniform_int_distribution<int>(0, 99)(rng) >= staff::guardPercent(team)) return "";
    const staff::Worker* best = nullptr;
    for (const staff::Worker& w : team) if (w.role == staff::Guard && (!best || w.skill > best->skill)) best = &w;
    return best ? best->name : "";
}
// The end of a day for the people at a place: they learn, they're glad or sorry to work there, and nobody works for nothing for long.
// (v1.30) One who has got good at it asks for more money. One who steals is caught sooner or later, sooner with somebody on security.
// SAID: something came up today already, at whichever of your places; the rest of them wait for another day.
std::string them(const staff::Worker& w, const std::string& words, const std::string& plain) { return w.name + "\n" + words + "\n" + plain; }
void staffDay(Place& p, bool paid, std::vector<std::string>* news, bool* said) {
    std::vector<staff::Worker> team = staffOf(p);
    if (team.empty()) return;
    static std::mt19937 rng{GetTickCount() ^ 0x57AFFu};
    const auto chance = [&](int percent) { return int(rng() % 100) < percent; };
    const bool guard = std::any_of(team.begin(), team.end(), [](const staff::Worker& w) { return w.role == staff::Guard; });
    for (auto w = team.begin(); w != team.end();) {
        const staff::Trait t = staff::trait(w->name);
        bool gone = false;
        if (!paid) {
            w->mood = std::max(0, w->mood - (t == staff::Loyal ? 6 : 15));
            if (++w->unpaid >= staff::quitsAfter(*w)) {
                news->push_back(p.name + "\n\n" + util::fmt("%s has quit at %s: %d days without pay", w->name.c_str(), p.name.c_str(), w->unpaid));
                util::log("businesses: %s quit at %s, unpaid", w->name.c_str(), p.name.c_str());
                addRep(p, -1), gone = true;
            }
        } else {
            w->unpaid = 0;
            w->mood = std::clamp(w->mood + (w->mood < 60 ? 2 : w->mood > 60 ? -1 : 0) + (repOf(p) >= 40 ? 1 : 0) - (shutFor(p) > 0 ? 3 : 0), 0, 100);
            if (w->skill < staff::kTopSkill && ++w->days >= staff::learnDays(*w)) {
                w->days = 0, ++w->skill;
                news->push_back(p.name + "\n\n" + util::fmt("%s has got better at the job: skill %d of 5, for %s a day now", w->name.c_str(), w->skill, homes::moneyText(staff::wage(*w, p.income)).c_str()));
                util::log("businesses: %s at %s is skill %d now", w->name.c_str(), p.name.c_str(), w->skill);
            }
            if (w->raise > 0 && --w->raise == 0) {  // three days without an answer are one
                w->mood = std::max(0, w->mood - 20);
                news->push_back(them(*w, "Never mind about the money. I get it.", util::fmt("%s at %s got no answer about the pay, and isn't happy", w->name.c_str(), p.name.c_str())));
            } else if (!*said && w->raise == 0 && w->found != 2 && w->skill >= 3 && w->pay < staff::kTopPay && t != staff::Loyal && chance(7)) {
                w->raise = 3, *said = true;
                news->push_back(them(*w, "Boss, I've got good at this. Could we talk about my pay?", util::fmt("%s at %s asks for a raise. Answer on the place's Staff page", w->name.c_str(), p.name.c_str())));
                util::log("businesses: %s at %s asks for a raise", w->name.c_str(), p.name.c_str());
            } else if (!*said && t == staff::Sticky && w->found == 0 && chance(guard ? 22 : 9)) {
                w->found = 2, *said = true;
                news->push_back(p.name + "\n\n" + util::fmt("The till at %s was short again, and it was %s. What now? It's up to you, on the place's Staff page", p.name.c_str(), w->name.c_str()));
                util::log("businesses: %s is caught stealing at %s", w->name.c_str(), p.name.c_str());
            } else if (!*said && t == staff::Short && w->role == staff::Counter && chance(6)) {
                addRep(p, -2), *said = true;
                news->push_back(p.name + "\n\n" + util::fmt("%s shouted at a customer at %s. People talk about it: its rating is %s now", w->name.c_str(), p.name.c_str(), starsText(repOf(p)).c_str()));
            } else if (w->mood < 20 && chance(20)) {
                news->push_back(them(*w, "I've found something else. Take care, boss.", util::fmt("%s has quit at %s and works somewhere else now", w->name.c_str(), p.name.c_str())));
                util::log("businesses: %s quit at %s, mood %d", w->name.c_str(), p.name.c_str(), w->mood);
                gone = true;
            }
        }
        w = gone ? team.erase(w) : w + 1;
    }
    staff::set(g_ini, p.id, team);
}
int64_t dayEvent(std::vector<std::string>* news, bool* fine) {
    static std::mt19937 rng{GetTickCount() ^ 0x5EEDu};
    std::vector<int> mine;
    for (int i = 0; i < int(g_all.size()); ++i) if (counts(g_all[size_t(i)])) mine.push_back(i);
    if (mine.empty()) return 0;
    std::string kind = g_nextEvent;
    g_nextEvent.clear();
    Place& p = g_all[size_t(mine[std::uniform_int_distribution<size_t>(0, mine.size() - 1)(rng)])];
    if (kind.empty()) {
        const int r = std::uniform_int_distribution<int>(0, 99)(rng);
        const int badReview = priceOf(p) == 2 ? 10 : boostOf(p) == 0 ? 5 : 3;
        const bool isNew = g_ini.geti("new." + p.id, 0) > 0;  // the first three nights only good things happen (v1.21: a fine came the night it was bought)
        kind = r < 7 ? "review" : isNew ? "" : r < 7 + badReview ? "badreview" : r < 13 + badReview ? "breakin" : r < 18 + badReview && p.category == "Food & Drink" ? "inspection"
               : r >= 18 + badReview && r < 23 + badReview && (p.category == "Shops" || p.category == "Gas Stations") ? "shoplifters" : "";
    }
    for (int i : mine)
        if (const int64_t n = g_ini.geti("new." + g_all[size_t(i)].id, 0); n > 0) g_ini.set("new." + g_all[size_t(i)].id, n > 1 ? std::to_string(n - 1) : "");
    int64_t lost = 0;
    if ((kind == "breakin" || kind == "shoplifters") && std::uniform_int_distribution<int>(0, 99)(rng) < standing::quieter(p.district)) {  // (v1.30)
        util::log("businesses: nobody dared at %s (%s, %d%%)", p.name.c_str(), p.district.c_str(), standing::quieter(p.district));
        if (standing::feared(p.district) >= 30) news->push_back(p.name + "\n\n" + util::fmt("Somebody tried the door of %s last night, heard whose place it is and left", p.name.c_str()));
        return 0;
    }
    if (kind == "review") {
        addRep(p, 3);
        news->push_back(p.name + "\n\n" + util::fmt("A glowing review for %s: its rating is %s now", p.name.c_str(), starsText(repOf(p)).c_str()));
    } else if (kind == "badreview") {
        addRep(p, -2);
        news->push_back(p.name + "\n\n" + util::fmt("A bad review for %s%s: its rating is %s now", p.name.c_str(),
                                  priceOf(p) == 2 ? " (\"too expensive\")" : boostOf(p) == 0 ? " (\"half the shelves were empty\")" : "", starsText(repOf(p)).c_str()));
    } else if (kind == "breakin") {
        if (g_ini.geti("locked." + p.id, 0) == 1) {
            util::log("businesses: a break-in at %s was stopped by its locked doors", p.name.c_str());
            news->push_back(p.name + "\n\n" + util::fmt("Someone tried to break into %s last night, but it was locked up", p.name.c_str()));
        } else if (const std::string who = guarded(p, rng); !who.empty()) {
            news->push_back(p.name + "\n\n" + util::fmt("Someone tried to break into %s last night. %s sent them running.", p.name.c_str(), who.c_str()));
        } else {
            lost = std::max<int64_t>(100, takingsOf(p) / 2 / 100 * 100);
            addRep(p, -1);
            news->push_back(p.name + "\n\n" + util::fmt("%s was broken into last night: %s of the day's takings gone. Lock it up at its door to keep thieves out.", p.name.c_str(),
                                      homes::moneyText(lost).c_str()));
        }
    } else if (kind == "shoplifters") {
        if (const std::string who = guarded(p, rng); !who.empty()) {
            addRep(p, 1);
            news->push_back(p.name + "\n\n" + util::fmt("%s caught shoplifters at %s today and got it all back", who.c_str(), p.name.c_str()));
        } else {
            lost = std::max<int64_t>(50, takingsOf(p) / 6 / 10 * 10);
            news->push_back(p.name + "\n\n" + util::fmt("Shoplifters took %s worth from %s today. Somebody on security would keep an eye out.", homes::moneyText(lost).c_str(), p.name.c_str()));
        }
    } else if (kind == "inspection") {
        if (levelOf(p) > 0 || hasManager(p)) {
            addRep(p, 1);
            news->push_back(p.name + "\n\n" + util::fmt("%s passed a health inspection", p.name.c_str()));
        } else {
            lost = std::min<int64_t>(2500, std::max<int64_t>(100, takingsOf(p) / 4 / 100 * 100)), *fine = true;
            addRep(p, -1);
            news->push_back(p.name + "\n\n" + util::fmt("%s failed a health inspection: a %s fine. An upgrade or a manager would have passed it.", p.name.c_str(), homes::moneyText(lost).c_str()));
        }
    }
    if (!kind.empty()) util::log("businesses: event at %s: %s, lost %lld, rating %d", p.name.c_str(), kind.c_str(), (long long)lost, repOf(p));
    return lost;
}

// Every midnight that has passed: business takings and costs, rent, bills and loan payments, settled as one sum.
void payday(int days = 1) {
    std::vector<std::string> news, areas;
    homes::districts(&areas);
    for (const Place& p : g_all) if (std::find(areas.begin(), areas.end(), p.district) == areas.end()) areas.push_back(p.district);
    // Places bought before v1.19 had no costs or bills: the first midnight only tells about them, the next one counts.
    const bool firstTime = !economy::introduced() && economy::mode() != 0;
    economy::Day sum;
    int n = 0;
    bool waived = false;  // the first midnight let costs or bills off: tell about them, also when nothing else moved today
    for (int k = 0; k < days; ++k) {
        economy::marketDay(areas);
        economy::Day d;
        bool fine = false;
        const int64_t lost = dayEvent(&news, &fine);
        (fine ? d.fees : d.takings) += fine ? lost : -lost;
        const int weekday = economy::weekday() - (days - k);  // the day that just ended
        n = 0;
        for (Place& p : g_all) {
            if (!counts(p)) continue;
            ++n;
            if (shutFor(p) > 0) { d.costs += costsOf(p) / 10 * 10; continue; }  // nobody buys anything there, and the bills go on
            const int64_t mood = economy::mode() == 0 ? 100 : int64_t(busy(p, weekday)) * (85 + economy::chance(31)) / 100;
            d.takings += takingsOf(p) * mood / 100 / 10 * 10;
            if (const int s = staff::stolenPercent(staffOf(p)); s > 0) d.takings -= takingsOf(p) * s / 100 / 10 * 10;  // (v1.30: nobody tells you, but the books show it)
            if (const int64_t r = g_ini.geti("robbed." + p.id, 0); r > 0) d.takings -= r, g_ini.set("robbed." + p.id, "");  // (trouble.cpp)
            d.costs += costsOf(p) / 10 * 10;
            if (priceOf(p) != 1) addRep(p, priceOf(p) == 0 ? 1 : -1);  // how the customers take its prices
            if (boostOf(p) > 0) {  // a restock lasts kBoostDays paydays
                g_ini.seti("boost." + p.id, boostOf(p) - 1);
                if (boostOf(p) == 0 && !hasManager(p)) news.push_back(p.name + "\n\n" + p.name + " needs restocking: its extra income has run out");
            }
            if (hasManager(p) && boostOf(p) == 0) {  // the manager restocks it for the next days
                stockUp(p);
                util::log("businesses: the manager restocked %s", p.name.c_str());
            }
        }
        d.takings = std::max<int64_t>(0, d.takings);
        homes::day(&d.rent, &d.bills, &news);
        career::midnight(&news), crime::midnight(&news), dealer::midnight(&news), backroom::midnight(&news), standing::midnight(&news);
        if (firstTime && k == 0) waived |= d.costs > 0 || d.bills > 0, d.costs = d.bills = 0;
        d.loans = economy::loansDay(&news);
        economy::write(d);
        sum.takings += d.takings, sum.costs += d.costs, sum.rent += d.rent, sum.bills += d.bills, sum.loans += d.loans, sum.fees += d.fees;
    }
    saveIni();
    const size_t kMost = 4;  // a long sleep can bring a lot of news
    for (size_t i = 0; i < news.size() && i < kMost; ++i) bank::news(news[i]);
    if (news.size() > kMost) util::log("economy: %zu more notes not shown", news.size() - kMost);
    const int64_t biz = sum.takings - sum.costs - sum.fees, old = economy::overdue(), late = economy::lateFee();
    const int64_t today = biz + sum.rent - sum.bills - sum.loans, net = today - old - late;
    util::log("businesses: payday %lld from %d places, rent %lld from %d homes, bills %lld, loans %lld, overdue %lld + %lld, net %lld, %d day(s)", (long long)biz, n, (long long)sum.rent, homes::rentedCount(),
              (long long)sum.bills, (long long)sum.loans, (long long)old, (long long)late, (long long)net, days);
    phone::touch();
    if (!n && !sum.rent && !sum.bills && !sum.loans && !old && !waived) return;
    bool paid = true;
    if (net < 0 && !homes::cantAfford(-net).empty()) crime::payNight();  // (the shops' money counts for tonight's bills)
    if (net >= 0) {
        if (old > 0) economy::clearOverdue();
        if (net > 0) deposit(net);
    } else paid = economy::settle(-net) || economy::carried();  // (carried: the payment failed, not your purse)
    std::vector<std::string> people;  // (v1.23) your staff: what they've learned, who had enough of working for nothing
    bool said = false;
    std::set<std::string> unpaidIn;
    for (Place& p : g_all) if (counts(p)) {
        if (!paid && !staffOf(p).empty() && unpaidIn.insert(p.district).second) standing::did(p.district, "bill");
        for (int k = 0; k < (paid ? days : 1); ++k) staffDay(p, paid, &people, &said);
    }  // (one missed payment is one day without pay)
    saveIni();
    for (size_t i = 0; i < people.size() && i < 3; ++i) bank::news(people[i]);
    if (firstTime) {
        economy::setIntroduced();
        bank::tell("Vice Living", "New: from the next midnight your places have running costs and bills, and prices move. The Businesses app shows it all under Books and Loans, and you can switch it to Relaxed there.", "", true);
    }
    if (!n && !sum.rent && !sum.bills && !sum.loans && !old) return;  // (only the notice to show)
    std::string what;
    const auto part = [&](const std::string& t) { what += (what.empty() ? "" : ", ") + lang::show(t); };  // (each in the chosen language: no line of a language file fits the whole list, issue #46)
    if (n) part((n == 1 ? std::string("business ") : std::string("businesses ")) + homes::moneyText(biz));
    if (sum.rent) part("rent " + homes::moneyText(sum.rent));
    if (sum.bills) part("bills " + homes::moneyText(-sum.bills));
    if (sum.loans) part("loans " + homes::moneyText(-sum.loans));
    if (old) part("overdue " + homes::moneyText(-(old + late)));
    if (!paid && economy::carried()) bank::tell("Vice Living", util::fmt("Today's payment didn't go through: %s. %s is added to the next midnight, with nothing on top (or pay it in the Businesses app, Books and Loans).", what.c_str(), homes::moneyText(-net).c_str()), "", true);
    else if (!paid) bank::tell("Vice Living", util::fmt("You can't cover today: %s. %s is overdue, and it grows 5%% a day for a week at most (Businesses app, Books and Loans).", what.c_str(), homes::moneyText(-net).c_str()), "", true);
    else bank::tell("Vice Living", util::fmt("%s: %s%s (%s)", lang::show(days > 1 ? util::fmt("The last %d days", days) : "Today").c_str(), net > 0 ? "+" : "", homes::moneyText(net).c_str(), what.c_str()), "", true);
    util::log("businesses: uncollected now %lld", (long long)uncollected());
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

uint32_t iconOf(const Place& p) {
    if (p.category == "Gas Stations") return labels::kPump;
    if (p.category == "Food & Drink") return labels::kCutlery;
    if (p.category == "Entertainment & Leisure") return labels::kCocktail;
    if (p.category == "Hotels & Motels") return labels::house();
    if (p.category == "Services") {
        const std::string n = util::lower(p.name);
        for (const char* w : {"auto", "car ", "cars", "motor", "tire", "repair", "garage", "body shop", "custom"})
            if (n.find(w) != std::string::npos) return labels::kCarKey;
    }
    return labels::kBasket;
}
// Owned places are green like your homes, those for sale white and smaller; they go up once their height is known.
void updateBlips() {
    if (!engine::blips::available()) return;
    labels::dropOldMarkers();
    for (Place& p : g_all) {
        const int kind = owned(p) ? 1 : career::cranes(p.id) ? 2 : 0;
        const bool want = kind || g_ini.geti("map." + p.id, 0) == 1;  // (v1.18, #9: one for sale shown from the phone)
        if (p.blip && engine::blips::exists(p.blip) && (kind != p.blipKind || (p.blipHigh && knownZ(p) != 0.f))) engine::blips::remove(p.blip);  // bought or sold: the other size; its height is known now
        if (!p.blip || !engine::blips::exists(p.blip)) p.blipKind = kind;
        if (p.blip && !engine::blips::exists(p.blip)) p.blip = 0;
        if (!want) { if (p.blip) engine::blips::remove(p.blip), p.blip = 0; continue; }
        if (knownZ(p) == 0.f) learnZ(p, groundUnder(p));
        // One of Crane's you've never been near shows at once, 30 m over the ground you stand on, as a restock run's marker does
        if (!p.blip && (knownZ(p) != 0.f || kind == 2)) {
            p.blipHigh = knownZ(p) == 0.f;
            p.blip = engine::blips::addAt(engine::Vec3{p.at.x, p.at.y, p.blipHigh ? game::coords(game::me()).z + 30.f : knownZ(p)}, kind == 2 ? labels::goThere(iconOf(p)) : util::joaat(kind == 1 ? "blip_style_safehouse" : "blip_style_store"));
            engine::blips::setIcon(p.blip, iconOf(p));
            engine::blips::setScale(p.blip, kind == 1 ? 0.8f : kind == 2 ? 0.7f : 0.6f);
            labels::nameBlip(p.blip, "place_" + p.id, kind == 1 ? p.name : kind == 2 ? "Crane's: " + p.name : "For sale: " + p.name, !kind);
        }
    }
}

void buy(int i, bool loan = false, int64_t won = 0) {  // WON: at an auction, for that much (v1.31)
    jobs::post("Buying a business", [i, loan, won] {
        Place& p = g_all[size_t(i)];
        if (owned(p)) return util::notify("You already own it");
        const int64_t price = won > 0 ? won : priceOfPlace(p), now = loan ? economy::downPayment(price) : price;
        const std::string no = loan ? economy::cantBorrow(price) : std::string();
        if (!no.empty()) return util::notify("%s", no.c_str());
        std::string how;
        const bool cranes = career::cranes(p.id) || word::off(p.id) > 0 || won > 0;  // ("crane.": it sells for no more than was paid)
        if (!homes::charge(now, &how)) return util::notify("Can't buy %s: %s", p.name.c_str(), how.c_str());
        g_ini.seti("own." + p.id, 1), g_ini.set("paid." + p.id, std::to_string(price)), g_ini.seti("new." + p.id, 3);
        if (cranes) g_ini.seti("crane." + p.id, 1);
        word::bought(p.id);
        if (const auto l = g_lines.find(p.id); l != g_lines.end()) g_ini.set("place." + p.id, l->second);
        if (loan) economy::borrow("biz", p.id, p.name, price);  // first: a crash in between must not leave it yours for the down payment
        saveIni();
        if (loan) util::notify("You own %s: %s down (%s) and %s a day for %d days. It makes about %s a day.", p.name.c_str(), homes::moneyText(now).c_str(), how.c_str(),
                               homes::moneyText(economy::loanDaily("biz", price)).c_str(), economy::loanDays("biz"), homes::moneyText(incomeOf(p)).c_str());
        else util::notify("You own %s (%s, %s). It makes about %s a day.", p.name.c_str(), homes::moneyText(price).c_str(), how.c_str(), homes::moneyText(incomeOf(p)).c_str());
        standing::did(p.district, "bought");
        updateBlips();
        phone::touch();
        ui::refresh();
    });
}
void sell(int i) {
    jobs::post("Selling a business", [i] {
        Place& p = g_all[size_t(i)];
        if (!owned(p)) return;
        if (career::rests(p.id)) return util::notify("%s", career::restsText().c_str());
        const int64_t back = worthOf(p), owe = economy::owes("biz", p.id), left = back - owe;
        std::string how;
        if (left < 0 && !homes::charge(-left, &how)) return util::notify("Can't sell %s: its loan is %s more than it brings in, and you can't cover that", p.name.c_str(), homes::moneyText(-left).c_str());
        for (const char* k : {"own.", "paid.", "lvl.", "boost.", "rep.", "price.", "mgr.", "new.", "staff.", "robbed.", "full.", "crane.", "place.", "shut.", "mgrwho."}) g_ini.set(std::string(k) + p.id, "");
        backroom::sold(p.id), night::sold(p.id);
        saveIni();
        if (owe > 0) economy::closeLoan("biz", p.id);
        const std::string where = left > 0 ? homes::payBack(left) : "to BuckMe";  // a sale isn't income: BuckMe first
        if (owe > 0) util::notify("Sold %s for %s: %s paid off its loan, %s", p.name.c_str(), homes::moneyText(back).c_str(), homes::moneyText(owe).c_str(),
                                  left >= 0 ? (homes::moneyText(left) + " back " + where).c_str() : (homes::moneyText(-left) + " of it from you").c_str());
        else util::notify("Sold %s: %s back %s", p.name.c_str(), homes::moneyText(back).c_str(), where.c_str());
        updateBlips();
        phone::touch();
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
    if (d > 40.f) return;  // the community list's places are approximate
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
    stockUp(p), addRep(p, 3), saveIni();
    career::did("restock"), standing::did(p.district, "restock");
    util::notify("%s is restocked: it makes %s a day for the next %d days", p.name.c_str(), homes::moneyText(incomeOf(p)).c_str(), restockDays(p));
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
        addRep(p, 2);
        g_ini.set("paid." + p.id, std::to_string(_atoi64(g_ini.get("paid." + p.id, std::to_string(p.price)).c_str()) + cost));
        saveIni();
        standing::did(p.district, "upgrade");
        util::notify("%s upgraded to level %d (%s, %s): it makes %s a day now", p.name.c_str(), levelOf(p), homes::moneyText(cost).c_str(), how.c_str(),
                     homes::moneyText(incomeOf(p)).c_str());
        ui::refresh();
    });
}


// ---- delivery shifts (v1.17): work at your own business. The idea is Blue Collar Jobs' food delivery (Vehicle Missions by
// kingofkfcjamal, on Portwatch: collect an order at the business, take it to the customer, a bonus for being early); this
// code is our own. Hold E / D-pad right at a door of your business: you have the first order. Take it to the customer's
// house (a red objective on the map, the driveway of a house garage 0.3 to 1.5 km away), get out and press E at the
// door. Then back to the business for the next one, five in a shift. Pay goes into the business's takings (BuckMe), with a
// tip when you're early; late orders pay half, and an order left an hour (5 min past its time) is dropped. Each one moves
// the business's rating. ----
// (v1.24) hired: the place isn't yours. You work for somebody else there: three orders, the first one waits there, the pay goes to you.
struct Shift { bool hired = false; int place = -1, stage = 0, order = 0, blip = 0, early = 0, late = 0, dropped = 0; Vector3 to{}; std::string area; double due = 0, allowed = 0; int64_t earned = 0; std::vector<int> used; };
Shift g_shift;
int orders() { return g_shift.hired ? 3 : 5; }
constexpr double kDropAfter = 5 * 60;  // past its time
std::mt19937 g_rng{GetTickCount()};
std::string goodsOf(const Place& p) {
    const std::string& c = p.category;
    return c == "Food & Drink" ? "food order" : c == "Shops" ? "shopping" : c == "Gas Stations" ? "can of fuel" : c == "Hotels & Motels" ? "guest's luggage"
         : c == "Entertainment & Leisure" ? "party supplies" : "parcel";
}
int64_t orderPay(const Place& p, bool hired = false) {
    if (hired) return std::clamp<int64_t>((p.income / 16 + 5) / 10 * 10, 300, 450);  // somebody else's place: wages
    const int64_t base = std::min<int64_t>(1200, std::max<int64_t>(200, p.income / 12));
    return (base * (100 + 20 * levelOf(p)) / 100 + 5) / 10 * 10;
}
void shiftBlip(const Vector3& at) {
    if (!engine::blips::available()) return;
    const engine::Vec3 v{at.x, at.y, at.z};
    if (g_shift.blip && engine::blips::exists(g_shift.blip)) { engine::blips::moveTo(g_shift.blip, v); return; }
    g_shift.blip = engine::blips::addAt(v, util::joaat("blip_style_objective"));
    engine::blips::setPriority(g_shift.blip, 10);
}
void endShift(const char* why) {
    if (g_shift.place < 0) return;
    if (g_shift.blip) engine::blips::remove(g_shift.blip);
    const Place& p = g_all[size_t(g_shift.place)];
    const int done = g_shift.order - (g_shift.stage == 1 ? 1 : 0) - g_shift.dropped;
    const std::string end = why ? why : "";
    if (end == "done" && done > 0) career::did(g_shift.hired ? "work" : "shift");
    if (why && g_shift.hired && done > 0) util::notify("Shift over at %s: %d deliver%s, %s earned", p.name.c_str(), done, done == 1 ? "y" : "ies", homes::moneyText(g_shift.earned).c_str());
    else if (why && done + g_shift.dropped > 0)
        util::notify("Shift over at %s: %d deliver%s, %s earned. Rating %s.", p.name.c_str(), done, done == 1 ? "y" : "ies", homes::moneyText(g_shift.earned).c_str(), starsText(repOf(p)).c_str());
    else if (why) util::notify("Shift over at %s", p.name.c_str());
    util::log("businesses: shift at %s ended (%s): %d delivered, %d early, %d late, %d dropped, %lld earned, rating %d", p.name.c_str(), why ? why : "-", done, g_shift.early,
              g_shift.late, g_shift.dropped, (long long)g_shift.earned, repOf(p));
    g_shift = Shift{};
    phone::touch();
    ui::refresh();
}
void rate(const Place& p, int d) { if (!g_shift.hired) addRep(p, d); }  // somebody else's place has no rating of ours
// The next order: a customer's house 0.3 to 1.5 km from the business (further if none), not one already visited this shift.
bool nextOrder() {
    Place& p = g_all[size_t(g_shift.place)];
    const auto fronts = garages::houseFronts();
    std::vector<int> cand;
    for (float hi : {1500.f, 3000.f, 6000.f}) {
        for (int k = 0; k < int(fronts.size()); ++k) {
            const float d = std::hypot(fronts[size_t(k)].first.x - p.at.x, fronts[size_t(k)].first.y - p.at.y);
            if (d >= 300.f && d <= hi && std::find(g_shift.used.begin(), g_shift.used.end(), k) == g_shift.used.end()) cand.push_back(k);
        }
        if (!cand.empty()) break;
    }
    if (cand.empty()) return false;
    const int k = cand[std::uniform_int_distribution<size_t>(0, cand.size() - 1)(g_rng)];
    g_shift.used.push_back(k);
    g_shift.to = fronts[size_t(k)].first, g_shift.area = fronts[size_t(k)].second;
    ++g_shift.order;
    g_shift.stage = 1;
    const Vector3 me = game::coords(game::me());
    const float d = game::dist(me, g_shift.to);
    g_shift.allowed = 60.0 + d / 9.0;  // about 32 km/h door to door, a minute to get going
    g_shift.due = util::now() + g_shift.allowed;
    shiftBlip(g_shift.to);
    const int secs = int(g_shift.allowed);
    util::notify("Order %d of %d: take the %s to a house in %s, %.1f km. Be there within %d:%02d for a tip.", g_shift.order, orders(), goodsOf(p).c_str(),
                 g_shift.area.c_str(), d / 1000.f, secs / 60, secs % 60);
    util::log("businesses: shift at %s: order %d to (%.1f, %.1f, %.1f) in %s, %.0f m, %.0f s", p.name.c_str(), g_shift.order, g_shift.to.x, g_shift.to.y, g_shift.to.z,
              g_shift.area.c_str(), d, g_shift.allowed);
    phone::touch();
    ui::refresh();
    return true;
}
std::string startShift(int i) {
    Place& p = g_all[size_t(i)];
    if (!owned(p)) return "You don't own it";
    if (shutFor(p) > 0) return "The police closed it: no shifts today";
    if (!counts(p)) return career::restsText();
    if (g_shift.place >= 0) return g_shift.place == i ? "Your shift here is on" : "You're on a shift at " + g_all[size_t(g_shift.place)].name;
    if (g_run.place >= 0) return "Finish the restock run first";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    g_shift = Shift{};
    g_shift.place = i;
    if (!nextOrder()) { g_shift = Shift{}; return "No customers near enough"; }
    util::log("businesses: shift started at %s", p.name.c_str());
    return "Shift started";
}
// (v1.25, #37) From the phone, wherever you are: at the place as holding E at its door does, else its marker first and the first order there.
Vector3 markAt(const Place& p);
std::string shiftFromPhone(int i) {
    const Place& p = g_all[size_t(i)];
    if (g_shift.place == i) { endShift("ended"); return "Shift over"; }
    const Vector3 me = game::coords(game::me());
    const float d = std::hypot(p.at.x - me.x, p.at.y - me.y);
    if (d < 40.f || !owned(p) || !counts(p) || shutFor(p) > 0 || g_shift.place >= 0 || g_run.place >= 0 || PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return startShift(i);
    g_shift = Shift{};
    g_shift.place = i, g_shift.stage = 2;
    shiftBlip(markAt(p));
    util::log("businesses: shift started at %s from the phone, %.0f m away", p.name.c_str(), d);
    ui::refresh();
    return util::fmt("Pick up the first order at %s, %.1f km away. It's marked on the map.", p.name.c_str(), d / 1000.f);
}
// Where a place's marker goes: on its ground, or 30 m over yours while its height isn't known (a marker under the ground crashed the game).
Vector3 markAt(const Place& p) {
    const float z = knownZ(p);
    return game::vec(p.at.x, p.at.y, z != 0.f ? z : game::coords(game::me()).z + 30.f);
}
// ---- work for somebody else (v1.24, the career's first money): four places near you that need a hand today. ----
std::vector<int> g_work;
int g_workDay = -1;
void findWorkNow() {
    const Vector3 me = game::coords(game::me());
    std::vector<std::pair<float, int>> cand;
    for (int i = 0; i < int(g_all.size()); ++i) {
        const Place& p = g_all[size_t(i)];
        if (owned(p) || career::cranes(p.id) || p.category == "Hotels & Motels") continue;
        if (util::joaat((p.id + std::to_string(economy::dateNumber())).c_str()) % 3) continue;  // one in three needs somebody today
        cand.push_back({std::hypot(p.at.x - me.x, p.at.y - me.y), i});
    }
    std::sort(cand.begin(), cand.end());
    g_work.clear(), g_workDay = economy::dateNumber();
    for (const auto& c : cand) if (g_work.size() < 4) g_work.push_back(c.second);
}
std::string startHired(int i) {
    const Place& p = g_all[size_t(i)];
    if (owned(p)) return "That's yours: hold E at its door for a shift there";
    if (g_shift.place >= 0) return "You're on a shift at " + g_all[size_t(g_shift.place)].name;
    if (g_run.place >= 0) return "Finish the restock run first";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    g_shift = Shift{};
    g_shift.hired = true, g_shift.place = i, g_shift.stage = 2;
    shiftBlip(markAt(p));
    const float d = std::hypot(p.at.x - game::coords(game::me()).x, p.at.y - game::coords(game::me()).y);
    util::log("businesses: hired at %s %s, %.0f m away", p.id.c_str(), p.name.c_str(), d);
    util::notify("You're hired! Pick up the first order at %s (%s), %.1f km away. It's marked on the map.", p.name.c_str(), p.district.c_str(), d / 1000.f);
    ui::refresh();
    return "You're hired at " + p.name;
}
// The order handed over at the customer's door
void handOver() {
    if (g_shift.place < 0 || g_shift.stage != 1) return;
    Place& p = g_all[size_t(g_shift.place)];
    const double left = g_shift.due - util::now();
    int64_t pay = orderPay(p, g_shift.hired);
    std::string how;
    if (left >= 30.0) {
        const int64_t tip = (pay * 30 / 100 + 5) / 10 * 10;
        pay += tip, ++g_shift.early, rate(p, 2);
        how = util::fmt("%s, with a %s tip for being early", homes::moneyText(pay).c_str(), homes::moneyText(tip).c_str());
    } else if (left >= 0.0) {
        rate(p, 1);
        how = homes::moneyText(pay) + ", on time";
    } else {
        pay /= 2, ++g_shift.late, rate(p, -1);
        how = homes::moneyText(pay) + ", half: it was late";
    }
    if (needs::great()) {  // looked after yourself (needs.cpp)
        const int64_t more = (pay / 10 + 5) / 10 * 10;
        if (more > 0) pay += more, how += util::fmt(", plus %s for feeling great", homes::moneyText(more).c_str());
    } else if (needs::unwashed()) {  // (v1.29, Hard)
        const int64_t less = (pay / 10 + 5) / 10 * 10;
        if (less > 0) pay -= less, how += util::fmt(", less %s: you could use a shower", homes::moneyText(less).c_str());
    }
    if (const int64_t more = (pay * standing::tips(p.district) / 100 + (standing::tips(p.district) < 0 ? -5 : 5)) / 10 * 10; more) {  // (v1.30) how the area takes you
        pay += more;
        how += more > 0 ? util::fmt(", plus %s because they know you here", homes::moneyText(more).c_str()) : util::fmt(", less %s: they'd rather have you gone again", homes::moneyText(-more).c_str());
    }
    if (const int64_t more = (pay * skills::worth("people") / 100 + 5) / 10 * 10; more > 0) pay += more, how += util::fmt(", plus %s because they like you", homes::moneyText(more).c_str());
    if (left >= 0.0) skills::did("delivery"), standing::did(p.district, "delivery");
    g_shift.earned += pay;
    saveIni();
    jobs::post("Delivery pay", [pay] { deposit(pay); });
    util::log("businesses: shift: order %d handed over, %.0f s to spare, paid %lld, rating %d", g_shift.order, left, (long long)pay, repOf(p));
    if (g_shift.order >= orders()) {
        g_shift.stage = 2;  // (this one counts too: the last line said one too few)
        util::notify("Delivered: %s.", how.c_str());
        return endShift("done");
    }
    g_shift.stage = 2;
    shiftBlip(markAt(p));
    phone::touch();
    util::notify("Delivered: %s. Back to %s for the next order.", how.c_str(), p.name.c_str());
    ui::refresh();
}
// UI fiber, twice a second while a shift is on
void shiftTick(double now) {
    if (g_shift.place < 0) return;
    Place& p = g_all[size_t(g_shift.place)];
    if (owned(p) == g_shift.hired) return endShift(g_shift.hired ? "it's yours now" : "sold");
    if (g_shift.blip && !engine::blips::exists(g_shift.blip)) g_shift.blip = 0, shiftBlip(g_shift.stage == 1 ? g_shift.to : markAt(p));
    const Vector3 me = game::coords(game::me());
    if (g_shift.stage == 2 && knownZ(p) == 0.f) if (const float z = groundUnder(p); z != 0.f) learnZ(p, z), shiftBlip(markAt(p));  // near enough to see its ground
    if (g_shift.stage == 1 && now > g_shift.due + kDropAfter) {  // the customer gave up
        ++g_shift.dropped, rate(p, -3), standing::did(p.district, "dropped"), saveIni();
        util::log("businesses: shift: order %d dropped", g_shift.order);
        if (g_shift.order >= orders()) { util::notify("The customer gave up on the order."); return endShift("done"); }
        g_shift.stage = 2;
        shiftBlip(markAt(p));
        util::notify("The customer gave up on the order. Back to %s for the next one.", p.name.c_str());
        return;
    }
    if (g_shift.stage == 2 && std::hypot(me.x - p.at.x, me.y - p.at.y) < 25.f) {  // back at the business: the next order is ready
        if (!nextOrder()) endShift("no customers");
    }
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
    // Beside the road and not where a car stands (v1.24): the rays only meet the map, so people ended up on a parked car's
    // roof or in the traffic. Only when there's no such spot: the road, and then anywhere.
    const std::vector<doors::PoolVeh> cars = doors::poolVehicles();
    bool road = false;
    const auto taken = [&cars, &road](const Vector3& g) {
        for (const doors::PoolVeh& c : cars)
            if (std::hypot(c.at.x - g.x, c.at.y - g.y) < 3.6f && std::fabs(c.at.z - g.z) < 4.f) return true;
        return !road && PATHFIND::IS_POINT_ON_ROAD(g, Entity{}) != FALSE;
    };
    const std::vector<float> rings{7.f, 11.f, 15.f, 20.f, 26.f, 33.f, 40.f, 50.f};
    bool found = homes::openSpotNear(place, rings, 3.0f, taken, spot, &clear);
    if (!found) road = true, found = homes::openSpotNear(place, rings, 3.0f, taken, spot, &clear);
    if (!found && !homes::openSpotNear(place, rings, 3.0f, nullptr, spot, &clear)) {
        util::log("businesses: out front: no ground found, staying");
        return false;
    }
    for (const Place& pl : g_all)
        if (pl.at.x == place.x && pl.at.y == place.y && knownZ(pl) == 0.f) learnZ(pl, groundUnder(pl));
    util::log("businesses: out front: %d of 12 clear%s", clear, !found ? ", a car near" : road ? ", on the road" : "");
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
    m.info("Makes", "About this much an in-game day after its running costs, at midnight, into BuckMe.", [i] { return homes::moneyText(incomeOf(g_all[size_t(i)])) + " a day"; });
    m.info("Market", "What places cost in this area against the usual.", [i] { return economy::marketText(g_all[size_t(i)].district); });
    m.action("Go There", "Free fast travel to it. Places come from a community map and are approximate.", [i] { goTo(i); });
    if (!owned(p))
        m.action("Buy", "Paid from pocket cash when it covers it, else from BuckMe.", [i] { buy(i); }).val([i] { return homes::moneyText(priceOfPlace(g_all[size_t(i)])); });
    else
        m.action("Sell", "80% of today's price and of its upgrades, more with a good rating. Any loan on it is paid off first.", [i] { sell(i); })
            .val([i] { return homes::moneyText(worthOf(g_all[size_t(i)])); });
    if (!owned(p) && economy::loansOn())
        m.action("Buy With A Loan", "A fifth now, the rest in daily payments at midnight.", [i] { buy(i, true); })
            .val([i] { return homes::moneyText(economy::downPayment(priceOfPlace(g_all[size_t(i)]))) + " down"; });
}

}  // namespace

// Your businesses' markers, for the "Vice Living" section of the map's list (homes.cpp sends it)
std::string mapMarks() {
    std::string s;
    for (const Place& p : g_all)
        if (p.blip && (p.blipKind || g_ini.geti("map." + p.id, 0) == 1)) s += labels::mark(p.blip, iconOf(p), p.blipKind == 1);
    return s;
}

// Your savings (v1.19): money BuckMe had no room for. It pays for things too, and can be moved back (economy.cpp withdraw).
bool isYours(const std::string& id) { if (!g_loaded) load(); return g_ini.geti("own." + id, 0) == 1; }
int64_t held() { if (!g_loaded) load(); return std::max<int64_t>(0, uncollected()); }
void hold(int64_t amount) {
    if (amount <= 0) return;
    g_ini.set("uncollected", std::to_string(held() + amount)), saveIni();
}
int64_t takeHeld(int64_t most) {
    const int64_t n = std::min(held(), std::max<int64_t>(0, most));
    if (n > 0) g_ini.set("uncollected", std::to_string(held() - n)), saveIni();
    return n;
}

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
        m.link("My Businesses", g_mine, "The places you own.").val([n] { return std::to_string(n); });
        m.link("For Sale", g_sale, "Shops, restaurants and bars, gas stations, motels, clubs, services.");
    };
    ui::get(g_mine).rebuild = [](ui::Menu& m) {
        bool any = false;
        for (int i = 0; i < int(g_all.size()); ++i) {
            if (!owned(g_all[size_t(i)])) continue;
            any = true;
            m.link(g_all[size_t(i)].name, g_page, shownCat(g_all[size_t(i)].category) + ", " + g_all[size_t(i)].district, [i] { g_cur = i; }).photo(photoOf(g_all[size_t(i)]))
                .val([i] { return homes::moneyText(incomeOf(g_all[size_t(i)])) + "/day"; });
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
            m.link(p.name, g_page, p.district + ". Pays " + homes::moneyText(incomeOf(p)) + " a day.", [i] { g_cur = i; }).photo(photoOf(p))
                .val([i] { return homes::moneyText(priceOfPlace(g_all[size_t(i)])); });
        }
    };
    ui::get(g_page).rebuild = placePage;
    return g_main;
}

// Any fiber: this mod is about to move the game's clock on (a night's sleep, a meal). Those days are no loaded save, whatever a loading screen says.
std::atomic<double> g_clockByUs{-1e9};
void clockByUs() { g_clockByUs = util::now(); }
// UI fiber: payday when the game clock passes midnight (sleeping through it counts); blips for what you own.
void tick(double now) {
    static double next = 0, nextRun = 0;
    if (now >= nextRun && g_loaded) nextRun = now + 0.5, runTick(now), shiftTick(now);
    static bool wasLoading = false;
    static double loadingSince = 0;
    // GET_IS_LOADING_SCREEN_ACTIVE. (v1.25, #37) One that never ends is no load: a runner that always says yes would mean no payday, ever.
    if (!vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)) loadingSince = 0;
    else {
        if (loadingSince == 0) loadingSince = now;
        if (now - loadingSince < 600.0) wasLoading = true;
    }
    if (now < next) return;
    next = now + 2.0;
    if (!g_loaded) load();
    static double blipsAt = 0;
    if (now - blipsAt > 5.0) blipsAt = now, updateBlips();
    const int h = CLOCK::GET_CLOCK_HOURS();
    // The game's date tells how many midnights have passed (v1.19: a clock set back is no payday, a loaded save neither).
    static int lastDate = -1;
    const int date = economy::dateNumber();
    int days = date > 0 && lastDate > 0 ? date - lastDate : date <= 0 && g_lastHour >= 0 && h < g_lastHour ? 1 : 0;
    bool loaded = std::exchange(wasLoading, false);
    if (loaded && days >= 1 && days <= 2 && now - g_clockByUs < 15.0) util::log("businesses: slept past midnight under a loading screen: it counts"), loaded = false;
    // (v1.25, #37) A midnight the clock simply ran past is a payday whatever else is said: no load, and also when the date stands still
    // (a mod that holds it). The date may follow a moment later: that one day isn't counted twice.
    static int lastMinute = -1, ahead = 0;
    static double aheadAt = 0;
    const int minute = h * 60 + CLOCK::GET_CLOCK_MINUTES();
    if (lastMinute >= 0 && g_loaded) {
        const int step = (minute - lastMinute + 1440) % 1440;
        if (lastMinute > minute && step <= 20) {
            if (loaded && days == 1) util::log("businesses: midnight passed under a loading screen: it counts"), loaded = false;
            if (days == 0 && !ahead && !loaded) util::log("businesses: midnight passed and the date stands still: it counts"), days = 1, ahead = 1, aheadAt = now;
        } else if (ahead && days >= 1 && now - aheadAt < 60.0) --days, ahead = 0;
        if (ahead && now - aheadAt >= 60.0) ahead = 0;
    }
    economy::watch(now, loaded);  // (v1.22) a fresh start and the save that was loaded
    if (loaded && days) util::log("businesses: a save was loaded, %d days on: no payday", days);
    else if (days >= 1 && days <= 7) {
        if (!jobs::post("Payday", [days] { payday(days); })) { if (aheadAt == now) ahead = 0; return; }  // too much waiting: these days count next time
    } else if (days) util::log("businesses: the date moved %d days, no payday", days);
    lastDate = date;
    g_lastHour = h, lastMinute = minute;
}

std::string phoneAct(const std::string& act, const std::string& id);
std::string staffAct(const std::string& act, const std::string& arg);
std::string staffJson(const Place& p);
std::vector<staff::Worker> lookingFor(const Place& p);
void withWorker(const std::string& id, const std::string& name, const std::function<void(Place&, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator)>& fn);
// ---- the keys to your places (v1.16, issue #9; doors.cpp): a door within 25 m of a place you own is yours. Its doors open
// for you, staff-only ones too, and you can lock them all; a wanted level that starts there is cleared (homes.cpp). ----
int placeOfDoor(const Vector3& p) {
    if (!g_loaded) load();
    int best = -1;
    float bd = 25.f;
    for (size_t i = 0; i < g_all.size(); ++i) {
            const Vector3& a = g_all[i].at;  // the list's places have no height (z 0): on the map, flat
            const float d = a.z == 0.f ? std::hypot(p.x - a.x, p.y - a.y) : game::dist(p, a);
            if (d < bd && owned(g_all[i])) bd = d, best = int(i);  // (the distance first: asked about all 613 for every door about, it took 7 ms a frame)
        }
    return best;
}
bool ownedNear(const Vector3& p, float r) {  // a place of yours within r m (flat)
    if (!g_loaded) load();
    for (const Place& pl : g_all) if (std::hypot(p.x - pl.at.x, p.y - pl.at.y) < r && owned(pl)) return true;
    return false;
}
bool atYourPlace(const Vector3& p) { return placeOfDoor(p) >= 0; }
// (v1.29) a restaurant, bar or club of yours to take somebody to, "" without one; and where a place of yours is, by its id
std::string nightOut(unsigned roll) {
    std::vector<const Place*> can;
    if (placeCount()) for (const Place& p : g_all) if (owned(p) && (p.category == "Food & Drink" || p.category == "Entertainment & Leisure")) can.push_back(&p);
    return can.empty() ? "" : can[roll % can.size()]->id;
}
bool yourPlace(const std::string& id, Vector3* at, std::string* name) {
    if (!placeCount()) return false;
    for (const Place& p : g_all) if (p.id == id && owned(p)) { *at = p.at, *name = p.name; return true; }
    return false;
}
Vector3 whereIs(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].at : Vector3{}; }
bool lockedByYou(int i) { return i >= 0 && i < int(g_all.size()) && g_ini.geti("locked." + g_all[size_t(i)].id, 0) == 1; }
void setLocked(int i, bool on) {
    if (i < 0 || i >= int(g_all.size())) return;
    g_ini.set("locked." + g_all[size_t(i)].id, on ? "1" : "");
    saveIni();
}
std::string placeName(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].name : std::string(); }
// Delivery shifts (v1.17): what holding the button at a door of place i does ("" for nothing), and doing it.
std::string shiftHold(int i) {
    if (i < 0 || i >= int(g_all.size()) || !counts(g_all[size_t(i)])) return "";
    if (g_shift.place == i) return "End the shift";
    return g_shift.place < 0 && g_run.place < 0 ? "Work a delivery shift" : "";
}
void shiftToggle(int i) {
    if (g_shift.place == i) return endShift("ended");
    const std::string r = startShift(i);
    if (r != "Shift started") util::notify("%s", r.c_str());
}
// The customer's door while you carry an order: E hands it over. On foot within 5 m of the driveway.
bool deliverySpot(const Vector3& me, Vector3* at, std::string* label, std::string* tap) {
    if (g_shift.place < 0 || g_shift.stage != 1) return false;
    if (std::hypot(me.x - g_shift.to.x, me.y - g_shift.to.y) > 5.f || std::fabs(me.z - g_shift.to.z) > 4.f) return false;
    *at = me;  // where you stand: the prompt shows wherever you look (the marker is often under your car)
    *label = util::fmt("Customer: order %d of %d", g_shift.order, orders());
    *tap = "Hand over the " + goodsOf(g_all[size_t(g_shift.place)]);
    return true;
}
void deliver() { handOver(); }

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "test" || sub == "untest") {  // test|untest ID: owned for testing, nothing paid (the keys to it, v1.16)
        if (!g_loaded) load();
        int i = -1;
        for (size_t k = 0; k < g_all.size(); ++k) if (g_all[k].id == arg) i = int(k);
        if (i < 0) return "no such id";
        g_ini.set("own." + g_all[size_t(i)].id, sub == "test" ? "1" : ""); g_ini.set("shut." + g_all[size_t(i)].id, "");
        if (sub == "untest") {
            if (g_shift.place == i) endShift(nullptr);
            for (const char* k : {"locked.", "rep.", "price.", "mgr.", "boost.", "full.", "lvl.", "new.", "staff.", "robbed.", "mgrwho."}) g_ini.set(std::string(k) + g_all[size_t(i)].id, "");
            if (sub == "untest") backroom::sold(g_all[size_t(i)].id), night::sold(g_all[size_t(i)].id);
        }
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
    if (sub == "shift") {  // shift ID: start one there (as holding the button at its door); shift: where it stands; shift end
        if (arg == "end") { endShift("ended"); return "ended"; }
        if (!arg.empty()) { const int i = byId(arg); if (i < 0) return "no such id"; return startShift(i); }
        if (g_shift.place < 0) return "no shift";
        const Vector3 me = game::coords(game::me());
        return util::fmt("shift at %s, order %d stage %d, to (%.1f, %.1f, %.1f) %.0f m, %.0f s left, earned %lld, rating %d", g_all[size_t(g_shift.place)].name.c_str(),
                         g_shift.order, g_shift.stage, g_shift.to.x, g_shift.to.y, g_shift.to.z, game::dist(me, g_shift.to), g_shift.due - util::now(), (long long)g_shift.earned,
                         repOf(g_all[size_t(g_shift.place)]));
    }
    if (sub == "staff") {  // staff ID: who works there and who's looking for work
        const int i = byId(arg);
        if (i < 0) return "no such id";
        const Place& p = g_all[size_t(i)];
        return util::fmt("%s: level %d, takes %lld, costs %lld, makes %lld%s", p.name.c_str(), levelOf(p), (long long)takingsOf(p), (long long)costsOf(p), (long long)incomeOf(p), staffJson(p).c_str());
    }
    for (const char* k : {"employ", "dismiss", "raise", "noraise", "bonus", "train", "forgive", "promote"}) if (sub == k) return staffAct(sub, arg);  // PLACE:NAME
    if (sub == "worker") {  // worker PLACE:NAME|FIELD|N (mood, raise, pay, found, skill, days): to try what comes of it
        const auto f = util::split(arg, '|');
        const size_t c = f.empty() ? std::string::npos : f[0].find(':');
        if (f.size() < 3 || c == std::string::npos) return "biz worker PLACE:NAME|FIELD|N";
        const int v = atoi(f[2].c_str());
        withWorker(f[0].substr(0, c), f[0].substr(c + 1), [&](Place&, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator w) { (f[1] == "mood" ? w->mood : f[1] == "raise" ? w->raise : f[1] == "pay" ? w->pay : f[1] == "found" ? w->found : f[1] == "skill" ? w->skill : w->days) = v; });
        return phoneAct("nothing", f[0].substr(0, c)) + "; " + lab("staff", f[0].substr(0, c));
    }
    if (sub == "traits") {  // who of the people looking for work is what
        const int i = byId(arg);
        if (i < 0) return "no such id";
        std::string o;
        for (const staff::Worker& w : lookingFor(g_all[size_t(i)])) o += util::fmt("%s %s %d trait %d (%s); ", w.name.c_str(), staff::roleName(w.role), w.skill, int(staff::trait(w.name)), staff::says(w));
        return o;
    }
    if (sub == "event") { g_nextEvent = arg; return "next payday's event: " + (arg.empty() ? std::string("random") : arg); }  // review|badreview|breakin|inspection
    if (sub == "deliver") { if (g_shift.stage != 1) return "nothing to hand over"; handOver(); return "handed over"; }
    if (sub == "stock") {  // biz stock ID [fill]
        const int i = byId(util::split(arg, ' ')[0]);
        if (i < 0) return "no such id";
        const Place& p = g_all[size_t(i)];
        if (arg.find(" fill") != std::string::npos) stockUp(p), saveIni();
        return util::fmt("%s: stock %d%%, %d paydays, %d of %d minutes", p.name.c_str(), stockPct(p), boostOf(p), std::max(0, boostOf(p) * 1440 - minuteOfDay()), g_ini.geti("full." + p.id, 0));
    }
    if (sub == "rep") { const int i = byId(arg); if (i < 0) return "no such id"; return util::fmt("%s: rating %d, income %lld", g_all[size_t(i)].name.c_str(), repOf(g_all[size_t(i)]), (long long)incomeOf(g_all[size_t(i)])); }
    return "biz count|find NAME|buy ID|sell ID|go ID|payday|restock ID|upgrade ID|run|shift [ID|end]|deliver|rep ID";
}

// Phone (2026-12-15): the Businesses app is this feature's main page; the photo studio walks every place.
int phonePage() { return g_main; }
int placeCount() { if (!g_loaded) load(); return int(g_all.size()); }
int mine() { return placeCount() ? int(std::count_if(g_all.begin(), g_all.end(), [](const Place& p) { return owned(p); })) : 0; }
std::string placeId(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].id : std::string(); }
Vector3 placeAt(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].at : Vector3{}; }
bool frontSpot(Vector3 place, Vector3* spot) { return frontSpotOf(place, spot); }

// The people at a place, and who's looking for work there today: [name, job, skill, wage, what they do, what people say about them,
// their mood in a word, mood, days left to answer about a raise, 1 caught at the till, pay in percent, what a course costs or 0, what a bonus costs or 0].
int64_t courseCost(const staff::Worker& w, int64_t base) { return w.skill >= staff::kTopSkill || w.trained == economy::dateNumber() ? 0 : staff::wage(w, base) * 8; }
int64_t bonusCost(const staff::Worker& w, int64_t base) { return w.mood >= 95 ? 0 : staff::wage(w, base) * 3; }
std::vector<staff::Worker> lookingFor(const Place& p) { return staff::applicants(p.id, economy::dateNumber(), staffOf(p), standing::better(p.district)); }
std::string staffJson(const Place& p) {
    const std::vector<staff::Worker> team = staffOf(p);
    const auto list = [&](const std::vector<staff::Worker>& v, bool ours) {
        std::string s;
        for (const staff::Worker& w : v) {
            s += util::fmt("%s[%s,%s,%d,%lld,%s,%s", s.empty() ? "" : ",", phone::js(w.name).c_str(), phone::js(staff::roleName(w.role)).c_str(), w.skill,
                           (long long)staff::wage(w, p.income), phone::js(staff::what(w)).c_str(), phone::js(staff::says(w)).c_str());
            if (ours) s += util::fmt(",%s,%d,%d,%d,%d,%lld,%lld", phone::js(staff::feels(w)).c_str(), w.mood, w.raise, w.found == 2 ? 1 : 0, w.pay, (long long)courseCost(w, p.income), (long long)bonusCost(w, p.income));
            s += "]";
        }
        return s;
    };
    std::string s = util::fmt(",\"spots\":%d,\"rdays\":%d,\"staff\":[%s],\"jobs\":[%s]", staff::places(levelOf(p)), restockDays(p), list(team, true).c_str(), list(lookingFor(p), false).c_str());
    if (const std::string m = managerName(p); !m.empty()) s += ",\"mgrn\":" + phone::js(m);
    else if (!hasManager(p) && economy::mode() != 0) s += util::fmt(",\"wageo\":%lld", (long long)round100(wageOf(p, true)));
    return s;
}

// For trouble.cpp: somebody starts something at a place of yours.
bool troubleOn() { return economy::mode() != 0 && !counter::on() && g_ini.geti("trouble", 1) == 1 && g_shift.place < 0 && g_run.place < 0; }
bool troubleCan(int i, Vector3* at) {
    if (!g_loaded) load();
    if (i < 0 || i >= int(g_all.size())) return false;
    const Place& p = g_all[size_t(i)];
    if (!counts(p) || knownZ(p) == 0.f || g_ini.geti("locked." + p.id, 0) == 1) return false;
    const int h = CLOCK::GET_CLOCK_HOURS();
    if (p.category == "Entertainment & Leisure" ? h >= 5 && h < 16 : h < 7 || h >= 22) return false;  // closed
    *at = game::vec(p.at.x, p.at.y, knownZ(p));
    return true;
}
std::string guardedNow(int i) { static std::mt19937 rng{GetTickCount() ^ 0x6A2Du}; return guarded(g_all[size_t(i)], rng); }
std::string anybodyAt(int i) {
    const std::vector<staff::Worker> v = staffOf(g_all[size_t(i)]);
    for (const staff::Worker& w : v) if (w.role != staff::Guard) return w.name;
    return v.empty() ? std::string() : v[0].name;
}
int guardSkill(int i) { int b = 0; for (const staff::Worker& w : staffOf(g_all[size_t(i)])) if (w.role == staff::Guard) b = std::max(b, w.skill); return b; }
bool troubleMine(int i) { return i >= 0 && i < int(g_all.size()) && owned(g_all[size_t(i)]); }
int64_t troubleOver(int i, bool saved) {
    if (!troubleMine(i)) return 0;
    const Place& p = g_all[size_t(i)];
    int64_t lost = 0;
    standing::did(p.district, saved ? "trouble" : "robbed");
    if (saved) addRep(p, 2), career::did("trouble");
    else {
        lost = std::max<int64_t>(50, takingsOf(p) / 4 / 10 * 10);
        g_ini.set("robbed." + p.id, std::to_string(g_ini.geti("robbed." + p.id, 0) + lost));  // off the next payday's takings
        addRep(p, -1);
    }
    saveIni();
    return lost;
}
// For crew.cpp, which puts them by the door when you come by.
std::vector<staff::Worker> crewOf(int i, bool* night) {
    if (i < 0 || i >= int(g_all.size()) || !owned(g_all[size_t(i)])) return {};
    if (night) *night = g_all[size_t(i)].category == "Entertainment & Leisure";
    return staffOf(g_all[size_t(i)]);
}
bool anyCrewNear(const Vector3& at, float r) {
    if (!g_loaded) load();
    for (const Place& p : g_all) if (std::hypot(at.x - p.at.x, at.y - p.at.y) < r && owned(p) && !staffOf(p).empty()) return true;
    return false;
}
std::string crewLine(int i, const staff::Worker& w) {
    const Place& p = g_all[size_t(i)];
    static int turn = 0;
    const bool other = ++turn % 2 == 0;
    if (w.found == 2) return "I can explain. About the till. I only borrowed it!";  // (v1.30)
    if (w.raise > 0) return "So, boss. Did you think about my pay?";
    if (w.unpaid) return util::fmt("I haven't been paid for %s, boss. %s", w.unpaid == 1 ? "a day" : "two days", w.unpaid == 1 ? "Is everything all right?" : staff::quitsAfter(w) > 3 ? "I'm not going anywhere, but please." : "One more and I'm gone.");
    if (w.mood < 30 && other) return "Honestly? I've liked it better here.";
    if (w.role == staff::Stock) {
        const int d = boostOf(p);
        if (d > 0 && !other) return d == 1 ? "The stock will last till tomorrow." : util::fmt("We have stock for another %d days.", d);
        if (d <= 0) return hasManager(p) ? "The shelves are empty, but there's a delivery on its way." : "The shelves are nearly empty. We could do with a restock run.";
        return "Everything's counted, and it's all where it should be.";
    }
    if (w.role == staff::Guard) return other ? "All quiet, boss." : "Nobody gets past me. Well, hardly anybody.";
    if (!other) return util::fmt("We're making about %s a day right now.", homes::moneyText(incomeOf(p)).c_str());
    const int r = repOf(p);
    return r >= 40 ? util::fmt("People love this place: %s!", starsText(r).c_str()) : r <= 20 ? util::fmt("Customers are grumbling. We're down to %s.", starsText(r).c_str()) : util::fmt("Steady as she goes. %s, last I looked.", starsText(r).c_str());
}

std::string phoneJson() {
    if (!g_loaded) load();
    std::string s = util::fmt("\"bizIncome\":%lld,\"biz\":[", (long long)dailyTotal());
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Place& p = g_all[i];
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"cat\":%s,\"area\":%s,\"price\":%lld,\"income\":%lld,\"owned\":%s", i ? "," : "",
                       phone::js(p.id).c_str(), phone::js(p.name).c_str(), phone::js(shownCat(p.category)).c_str(), phone::js(p.district).c_str(),
                       (long long)priceOfPlace(p), (long long)incomeOf(p), owned(p) ? "true" : "false");
        if (g_ini.geti("map." + p.id, 0) == 1) s += ",\"map\":true";
        if (career::cranes(p.id)) s += util::fmt(",\"crane\":%d", career::asks(p.id));
        if (owned(p) && career::rests(p.id)) s += ",\"rests\":true";
        if (owned(p) && shutFor(p) > 0) s += util::fmt(",\"shut\":%d", shutFor(p));
        if (owned(p))  // what it sells for, a day's takings and costs, what its loan still costs
            s += util::fmt(",\"sells\":%lld,\"takes\":%lld,\"costs\":%lld,\"owes\":%lld", (long long)worthOf(p), (long long)round100(takingsOf(p)), (long long)round100(costsOf(p)), (long long)economy::owes("biz", p.id));
        else if (economy::loansOn())
            s += util::fmt(",\"down\":%lld,\"daily\":%lld", (long long)economy::downPayment(priceOfPlace(p)), (long long)economy::loanDaily("biz", priceOfPlace(p)));
        if (owned(p) && economy::mode() != 0) s += util::fmt(",\"wage\":%lld", (long long)round100(wageOf(p)));
        if (counter::hasTill(int(i))) s += ",\"till\":true";
        if (owned(p)) s += staffJson(p) + "," + counter::regularsJson(int(&p - g_all.data())) + backroom::json(int(i)) + night::json(int(i));
        if (const int c = chainPercent(p); c > 0) s += util::fmt(",\"chain\":[%d,%d]", chainSize(p), c);
        if (trouble::placeNow() == int(i)) s += ",\"trouble\":true";
        if (owned(p))  // level, the next upgrade's cost (0: top level), restocked days left, the run under way for it
            s += util::fmt(",\"lvl\":%d,\"up\":%lld,\"boost\":%d,\"stock\":%d,\"rep\":%d,\"prices\":%d,\"mgr\":%s,\"shift\":%s,\"run\":%s", levelOf(p), (long long)upgradeCost(p), boostOf(p), stockPct(p), repOf(p), priceOf(p), hasManager(p) ? "true" : "false",
                           phone::js(g_shift.place == int(i) ? (g_shift.stage == 1 ? util::fmt("Order %d of %d: take it to the house in %s", g_shift.order, orders(), g_shift.area.c_str())
                                                                                     : g_shift.order ? util::fmt("Order %d of %d done: back here for the next", g_shift.order, orders()) : "Pick up the first order at " + p.name) : std::string()).c_str(),
                           phone::js(g_run.place == int(i) ? (g_run.stage == 1 ? "Pick up the supplies at " + g_run.supName : "Bring the supplies back here") : std::string()).c_str());
        s += "}";
    }
    return s + "]";
}
// ---- for career.cpp (v1.24) ----
void ownedIds(std::vector<std::string>* out) { if (!g_loaded) load(); for (const Place& p : g_all) if (owned(p)) out->push_back(p.id); }
int countOwned(int rep) { if (!g_loaded) load(); return int(std::count_if(g_all.begin(), g_all.end(), [&](const Place& p) { return counts(p) && repOf(p) >= rep; })); }
int64_t incomeNow() { if (!g_loaded) load(); return dailyTotal(); }
int64_t washes(int* places) {  // what your places can hide in their own takings a night (dealer.cpp)
    if (!g_loaded) load();
    int64_t v = 0;
    *places = 0;
    for (const Place& p : g_all) if (counts(p)) v += takingsOf(p) * 40 / 100, ++*places;
    return v / 10 * 10;
}
int indexOf(const std::string& id) {
    if (!g_loaded) load();
    for (size_t i = 0; i < g_all.size(); ++i) if (g_all[i].id == id) return int(i);
    return -1;
}
Vector3 markerAt(int i) { return markAt(g_all[size_t(i)]); }
bool onJob() { return g_shift.place >= 0 || g_run.place >= 0; }
// For counter.cpp (v1.29): you behind your own counter
std::string placeKind(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].category : std::string(); }
bool openNow(int i) {
    const int h = CLOCK::GET_CLOCK_HOURS();
    return i >= 0 && i < int(g_all.size()) && counts(g_all[size_t(i)]) && !lockedByYou(i) && !shutFor(g_all[size_t(i)]) && (placeKind(i) == "Entertainment & Leisure" ? h >= 16 || h < 5 : h >= 7 && h < 22);
}
int64_t counterPay(int i) { return std::max<int64_t>(40, orderPay(g_all[size_t(i)]) * 35 / 100); }  // (standing in the warm for four minutes: a third of a drive across town)
void counterDone(int i, int64_t earned, int rating) {
    if (i < 0 || i >= int(g_all.size())) return;
    if (rating && counts(g_all[size_t(i)])) addRep(g_all[size_t(i)], rating), saveIni();  // (sold in the middle of the shift: no longer your name)
    if (earned > 0) jobs::post("Counter takings", [earned] { deposit(earned); });
    ui::refresh();
}
// Where you stand, as a line of an add-on's businesses.txt (v1.26): in the middle of its kind's prices, in the area of the place next to it
std::string placeLine(const std::string& name, const std::string& kind, std::string* why) {
    if (!g_loaded) load();
    const Band* b = nullptr;
    for (const Band& k : kBands) if (kind == k.cat || kind == k.shown) b = &k;
    if (!b) return *why = "Pick what kind of business it is", "";
    const Vector3 me = game::coords(game::me());
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()) || game::vehicle().valid()) return *why = "Stand outside, in front of its door", "";
    const Place* near1 = nullptr;
    for (const Place& p : g_all) if (!near1 || game::dist(p.at, me) < game::dist(near1->at, me)) near1 = &p;
    if (near1 && game::dist(near1->at, me) < 12.f) return *why = "This is " + near1->name + " already", "";
    const int64_t price = (b->lo + (b->hi - b->lo) / 3) / 5000 * 5000;
    return util::fmt("%s|%s|%.1f|%.1f|%.1f|%s|%lld", name.c_str(), b->cat, me.x, me.y, me.z, near1 ? near1->district.c_str() : "Leonida", (long long)price);
}
void areasHeld(std::map<std::string, int>* liked) {  // (v1.30) what you own says something about you there (standing.cpp)
    if (!placeCount()) return;
    for (const Place& p : g_all) if (owned(p)) (*liked)[p.district] += 8 + 4 * levelOf(p) + (repOf(p) >= 40 ? 5 : 0);
}
int64_t placeIncome(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].income : 0; }
bool placeCounts(int i) { return i >= 0 && i < int(g_all.size()) && counts(g_all[size_t(i)]); }
int placeShut(int i) { return i >= 0 && i < int(g_all.size()) ? shutFor(g_all[size_t(i)]) : 0; }
int placeStars(int i) { return i >= 0 && i < int(g_all.size()) ? repOf(g_all[size_t(i)]) : 0; }  // 0 to 50
int placeBusy(int i, int weekday) { return i >= 0 && i < int(g_all.size()) ? busy(g_all[size_t(i)], weekday) : 100; }
int placeGuard(int i) { return i >= 0 && i < int(g_all.size()) ? staff::guardPercent(staffOf(g_all[size_t(i)])) : 0; }
void shutPlace(int i, int days) {
    if (i < 0 || i >= int(g_all.size())) return;
    g_ini.seti("shut." + g_all[size_t(i)].id, economy::dateNumber() + days), saveIni(), phone::touch();
    util::log("businesses: %s is shut for %d days", g_all[size_t(i)].name.c_str(), days);
}
std::string placeArea(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].district : std::string(); }
int64_t placeWorth(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].price : 0; }
bool isBank(const std::string& name) { const std::string n = util::lower(name); return n.find("bank") != std::string::npos && n.find("wine") == std::string::npos; }  // nobody takes over a bank, or sells it protection
int64_t lotValue(const std::string& id) { const int i = indexOf(id); return i >= 0 && !owned(g_all[size_t(i)]) ? priceOfPlace(g_all[size_t(i)]) : 0; }  // auction.cpp (v1.31)
bool ownedId(const std::string& id) { const int i = indexOf(id); return i >= 0 && owned(g_all[size_t(i)]); }
void buyAt(const std::string& id, int64_t price) { if (const int i = indexOf(id); i >= 0) buy(i, false, price); }
bool rumorPlace(const std::string& area, int roll, std::string* id, std::string* name) {  // word.cpp (v1.31): one that's for sale there
    if (!g_loaded) load();
    std::vector<const Place*> can;
    // (no name with a question mark: the map's list isn't sure of it)
    for (const Place& p : g_all) if ((area.empty() || p.district == area) && !owned(p) && !isBank(p.name) && !career::cranes(p.id) && p.name.find('?') == std::string::npos) can.push_back(&p);
    if (can.empty()) return false;
    // one you could pay, if there is one; else one of the cheaper ones
    std::sort(can.begin(), can.end(), [](const Place* a, const Place* b) { return priceOfPlace(*a) < priceOfPlace(*b); });
    size_t n = 0;
    while (n < can.size() && homes::cantAfford(priceOfPlace(*can[n]) * 85 / 100).empty()) ++n;
    can.resize(n ? n : (can.size() + 2) / 3);
    const Place& p = *can[size_t(roll) % can.size()];
    return *id = p.id, *name = p.name, true;
}
std::vector<std::string> rivalPlaces(int n) {  // places for sale around your own, not next door to each other, the middling ones
    if (!g_loaded) load();
    Vector3 c = game::coords(game::me());
    for (const Place& p : g_all) if (counts(p)) { c = p.at; break; }
    std::vector<std::pair<float, const Place*>> close;
    for (const Place& p : g_all)
        if (!owned(p) && !isBank(p.name) && p.price >= 90000 && p.price <= 600000) close.push_back({std::hypot(p.at.x - c.x, p.at.y - c.y), &p});
    std::sort(close.begin(), close.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<const Place*> got;
    for (const float apart : {250.f, 60.f, 0.f})
        for (const auto& q : close) {
            if (int(got.size()) >= n) break;
            if (q.first < 80.f && apart > 0.f) continue;
            if (std::none_of(got.begin(), got.end(), [&](const Place* o) { return o == q.second || o->name == q.second->name || std::hypot(o->at.x - q.second->at.x, o->at.y - q.second->at.y) < apart; })) got.push_back(q.second);
        }
    std::vector<std::string> ids;
    for (const Place* p : got) ids.push_back(p->id);
    return ids;
}
int worstDay(int points, std::string* name) {  // a rumour about one of yours: the best rated has the most to lose
    Place* best = nullptr;
    for (Place& p : g_all) if (counts(p) && (!best || repOf(p) > repOf(*best))) best = &p;
    if (!best) return -1;
    addRep(*best, -points), saveIni();
    *name = best->name;
    return repOf(*best);
}
void findWork() { if (!g_loaded) load(); findWorkNow(); }
std::string startWork(const std::string& id) { const int i = indexOf(id); return i < 0 ? std::string("No such place") : startHired(i); }
std::string quitWork() {
    if (g_shift.place < 0 || !g_shift.hired) return "You aren't working for anybody";
    endShift("ended");
    return "You're done for today";
}
std::string workText() {
    if (g_shift.place < 0 || !g_shift.hired) return "";
    const std::string& at = g_all[size_t(g_shift.place)].name;
    return g_shift.stage == 1 ? util::fmt("Order %d of %d: take it to the house in %s", g_shift.order, orders(), g_shift.area.c_str())
         : g_shift.order ? util::fmt("Order %d of %d done: back to %s for the next", g_shift.order, orders(), at.c_str()) : "Pick up the first order at " + at;
}
std::string workJson() {  // [[id, name, area, what an order pays], ...]
    if (!g_loaded) load();
    if (g_work.empty() || g_workDay != economy::dateNumber()) findWorkNow();
    std::string s;
    for (int i : g_work) {
        const Place& p = g_all[size_t(i)];
        s += util::fmt("%s[%s,%s,%s,%lld]", s.empty() ? "" : ",", phone::js(p.id).c_str(), phone::js(p.name).c_str(), phone::js(p.district).c_str(), (long long)orderPay(p, true));
    }
    return "[" + s + "]";
}
// What you say to one of your people: employ|dismiss, and (v1.30) raise|noraise|forgive|promote, bonus|train (which cost something): PLACE:NAME
bool g_paying = false;
void withWorker(const std::string& id, const std::string& name, const std::function<void(Place&, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator)>& fn) {
    const auto at = std::find_if(g_all.begin(), g_all.end(), [&](const Place& p) { return p.id == id; });
    if (at == g_all.end() || !owned(*at)) return;
    std::vector<staff::Worker> team = staffOf(*at);
    const auto w = std::find_if(team.begin(), team.end(), [&](const staff::Worker& x) { return x.name == name; });
    if (w == team.end()) return;
    fn(*at, team, w);
    staff::set(g_ini, id, team), saveIni(), phone::touch(), ui::refresh();
}
std::string staffAct(const std::string& act, const std::string& arg) {
    const size_t c = arg.find(':');
    if (c == std::string::npos) return "Unknown request";
    const std::string id = arg.substr(0, c), name = arg.substr(c + 1);
    const auto at = std::find_if(g_all.begin(), g_all.end(), [&](const Place& p) { return p.id == id; });
    if (at == g_all.end()) return "No such place";
    if (!owned(*at)) return "You don't own it";
    std::vector<staff::Worker> team = staffOf(*at);
    if (act == "employ") {
        if (int(team.size()) >= staff::places(levelOf(*at))) return levelOf(*at) < kMaxLevel ? "There's no work for more people. An upgrade makes room for one." : "There's no work for more people";
        const std::vector<staff::Worker> jobs = lookingFor(*at);
        const auto w = std::find_if(jobs.begin(), jobs.end(), [&](const staff::Worker& x) { return x.name == name; });
        if (w == jobs.end()) return name + " has found work somewhere else";
        team.push_back(*w), staff::set(g_ini, id, team), saveIni();
        career::did("hire"), standing::did(at->district, "hired");
        util::log("businesses: %s: %s hired, %zu people now, makes %lld", at->name.c_str(), name.c_str(), team.size(), (long long)incomeOf(*at));
        phone::touch(), ui::refresh();
        return util::fmt("%s starts today. %s makes about %s a day now.", name.c_str(), at->name.c_str(), homes::moneyText(incomeOf(*at)).c_str());
    }
    const auto w = std::find_if(team.begin(), team.end(), [&](const staff::Worker& x) { return x.name == name; });
    if (w == team.end()) return name + " doesn't work there any more";
    if (act == "bonus" || act == "train") {
        const bool course = act == "train";
        const int64_t cost = course ? courseCost(*w, at->income) : bonusCost(*w, at->income);
        if (!cost) return course ? (w->skill >= staff::kTopSkill ? "There's nothing left to learn" : "One course a day is enough") : "Couldn't be happier as it is";
        if (const std::string no = homes::cantAfford(cost); !no.empty()) return no;
        if (g_paying) return "One moment";
        if (!jobs::post(course ? "a course" : "a bonus", [id, name, course, cost, mark = parts::held(g_paying)] {
                std::string how;
                bool there = false;  // (they may have quit, or you sold the place, while this waited for its turn)
                withWorker(id, name, [&](Place& p, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator) { there = owned(p); });
                if (!there) return util::notify("%s doesn't work there any more", name.c_str());
                if (!homes::charge(cost, &how)) return util::notify("%s", how.c_str());
                withWorker(id, name, [&](Place& p, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator x) {
                    if (!course) {
                        x->mood = std::min(100, x->mood + 20);
                        util::notify("%s got a bonus (%s, %s): \"Thank you, boss!\"", name.c_str(), homes::moneyText(cost).c_str(), how.c_str());
                        return;
                    }
                    x->trained = economy::dateNumber(), x->days += 3, x->mood = std::min(100, x->mood + 4);
                    if (x->days >= staff::learnDays(*x)) {
                        x->days = 0, ++x->skill;
                        util::notify("%s is back from a course (%s, %s): skill %d of 5 now", name.c_str(), homes::moneyText(cost).c_str(), how.c_str(), x->skill);
                    } else util::notify("%s took a course (%s, %s): the next step isn't far now", name.c_str(), homes::moneyText(cost).c_str(), how.c_str());
                });
                util::log("businesses: %s for %s: %lld", course ? "a course" : "a bonus", name.c_str(), (long long)cost);
            })) return "Too much is going on: try again in a moment";
        return course ? "Booking a course" : "Paying a bonus";
    }
    std::string said;
    if (act == "dismiss") {
        said = util::fmt("%s doesn't work at %s any more", name.c_str(), at->name.c_str());
        if (w->found != 2) standing::did(at->district, "fired");  // (nobody holds it against you with a thief)
        team.erase(w);
    } else if (act == "raise" || act == "noraise") {
        if (w->raise <= 0) return name + " isn't asking for anything right now";
        w->raise = 0;
        if (act == "raise") w->pay = std::min(staff::kTopPay, w->pay + 10), w->mood = std::min(100, w->mood + 22), said = util::fmt("%s: \"You won't regret it, boss.\" %s a day now", name.c_str(), homes::moneyText(staff::wage(*w, at->income)).c_str());
        else w->mood = std::max(0, w->mood - 14), said = util::fmt("%s: \"All right. Maybe another time.\"", name.c_str());
    } else if (act == "forgive") {
        if (w->found != 2) return "There's nothing to forgive";
        const bool honest = economy::chance(100) < 65;  // (nobody tells you which it is)
        w->found = honest ? 1 : 0, w->mood = honest ? 90 : 70, said = util::fmt("%s: \"It won't happen again. I swear.\"", name.c_str());
        util::log("businesses: %s is forgiven, %s", name.c_str(), honest ? "and honest from now on" : "and hasn't learned a thing");
    } else if (act == "promote") {
        if (hasManager(*at)) return "It has a manager already";
        if (w->skill < 4) return name + " isn't ready for that: skill 4 at least";
        team.erase(w), g_ini.set("mgr." + id, "1"), g_ini.set("mgrwho." + id, name), career::did("hire"), standing::did(at->district, "hired");
        said = util::fmt("%s runs %s now and keeps it stocked", name.c_str(), at->name.c_str());
    } else return "Unknown request";
    staff::set(g_ini, id, team), saveIni();
    util::log("businesses: %s: %s %s, %zu people now, makes %lld", at->name.c_str(), act.c_str(), name.c_str(), team.size(), (long long)incomeOf(*at));
    phone::touch(), ui::refresh();
    return said;
}
// A word with one of them in person (crew.cpp): it does them good, once a day.
void crewTalked(int i, const std::string& name) {
    if (i < 0 || i >= int(g_all.size())) return;
    withWorker(g_all[size_t(i)].id, name, [](Place&, std::vector<staff::Worker>&, std::vector<staff::Worker>::iterator w) {
        if (w->talk != economy::dateNumber()) w->talk = economy::dateNumber(), w->mood = std::min(100, w->mood + 6);
    });
}

std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    for (const char* k : {"employ", "dismiss", "raise", "noraise", "bonus", "train", "forgive", "promote"}) if (act == k) return staffAct(act, id);
    int i = -1;
    for (size_t k = 0; k < g_all.size(); ++k)
        if (g_all[k].id == id) i = int(k);
    if (i < 0) return "No such place";
    if (act == "buy") {
        const std::string no = owned(g_all[size_t(i)]) ? std::string() : homes::cantAfford(priceOfPlace(g_all[size_t(i)]));
        if (!no.empty()) return no;
        buy(i);
        return "Buying " + g_all[size_t(i)].name;
    }
    if (act == "loan") {
        const std::string no = owned(g_all[size_t(i)]) ? "You own it already" : economy::cantBorrow(priceOfPlace(g_all[size_t(i)]));
        if (!no.empty()) return no;
        buy(i, true);
        return "Buying " + g_all[size_t(i)].name + " with a loan";
    }
    if (act == "sell" && career::rests(id)) return career::restsText();
    if (act == "sell") { if (g_run.place == i) endRun("sold"); if (g_shift.place == i) endShift("sold"); sell(i); return "Selling " + g_all[size_t(i)].name; }
    if (act == "go") { goTo(i); return "Going to " + g_all[size_t(i)].name; }
    if (act == "map") {  // (v1.18, issue #9) this one on the map, or off it
        const bool on = g_ini.geti("map." + id, 0) != 1;
        g_ini.seti("map." + id, on ? 1 : 0), saveIni(), updateBlips();
        return on ? labels::shown(g_all[size_t(i)].name) : g_all[size_t(i)].name + " is off the map";
    }
    if (act == "upgrade") {
        const Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        if (levelOf(p) >= kMaxLevel) return "It's at the top level";
        const std::string no = homes::cantAfford(upgradeCost(p));
        if (!no.empty()) return no;
        upgrade(i);
        return "Upgrading " + p.name;
    }
    if (act == "price0" || act == "price1" || act == "price2") {
        const Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        g_ini.seti("price." + p.id, act[5] - '0'), saveIni();
        util::log("businesses: %s prices set to %s", p.name.c_str(), priceName(priceOf(p)));
        ui::refresh();
        return util::fmt("%s prices: %s. It makes %s a day now.", p.name.c_str(), priceName(priceOf(p)), homes::moneyText(incomeOf(p)).c_str());
    }
    if (act == "hire" || act == "fire") {
        Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        g_ini.set("mgr." + p.id, act == "hire" ? "1" : ""), g_ini.set("mgrwho." + p.id, "");
        saveIni();
        if (act == "hire") career::did("hire");
        util::log("businesses: %s: manager %s", p.name.c_str(), act == "hire" ? "hired" : "let go");
        ui::refresh();
        return act == "hire" ? util::fmt("A manager runs %s now: it makes %s a day, and they restock it at midnight whenever it runs out.", p.name.c_str(), homes::moneyText(incomeOf(p)).c_str())
                             : util::fmt("You let %s's manager go.", p.name.c_str());
    }
    if (act == "shift") return shiftFromPhone(i);
    if (act == "restock") return g_shift.place >= 0 ? "Finish your delivery shift first" : startRun(i);
    if (act == "cancelrun") { if (g_run.place != i) return "No run under way for it"; endRun("cancelled"); return "Restock run cancelled"; }
    return "Unknown request";
}

std::string shutOne(int days) {  // the police close one of your places
    std::vector<Place*> can;
    for (Place& p : g_all) if (counts(p) && !shutFor(p)) can.push_back(&p);
    if (can.empty()) return "";
    Place& p = *can[size_t(economy::chance(int(can.size()))) % can.size()];
    g_ini.seti("shut." + p.id, economy::dateNumber() + days), saveIni(), phone::touch();
    util::log("businesses: %s is shut for %d days", p.name.c_str(), days);
    return p.name;
}
}  // namespace biz
