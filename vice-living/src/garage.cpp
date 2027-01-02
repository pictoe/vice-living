// Kerosene - Garage (2026-12-14): as many cars as you like, not the game's one personal car.
//  * Save the car you're in: its model and every part fitted (paint, wrap, wheels: the Mod Shop's parts are kit items).
//  * Car Dealer: buy any road car, boat or aircraft at our own price (the game has no prices for them), delivered
//    beside you. Paid in cash, or BuckMe when the wallet can't cover it (homes::charge).
//  * Your cars stay where you left them: a saved car you got out of is remembered where it stands; when you go far
//    away it's taken out of the world, and it's back in the same place, with its parts, when you return.
//  * Bring It Here: any saved car, next to you, at once.
//  * Map markers (2026-12-17): each car of yours left out in the world has the game's personal-vehicle marker, at the
//    car while it's in the world, at its spot while it isn't. None while you drive it, in a garage, or wrecked.
//  * Selling (2026-12-17): the Cars app sells a car of yours for 60% of what you paid; one taken off the street (no
//    papers) for 10% of its list price. Not a wreck (claim it first), not the one you're sitting in.
//  * Insurance (2026-12-17): a car of yours that's destroyed (or sunk, not being a boat) is wrecked: it no longer comes
//    back by itself. The Cars app claims it: 5% of what it cost (at least $500) and it's delivered beside you, repaired,
//    with all its parts. (Before, a wreck came back whole for nothing once you'd been away from it.)
// Data: garage.txt, one car a line: name|model key|parts|placed|x|y|z|heading|price paid|kept in (a garage you own,
// garages.cpp)|wrecked (1)|what the workshop did (v1.21: four digits, engine 0-3, brakes 0-3, tires 0-1, body 0-1)|what is still broken on a
// project car (v1.23: bits of kFaults):what it sells for once nothing is
//  * Workshop (v1.21): engine, brakes, tires and body of a road car of yours, while you're beside it or it's kept in a garage of
//    yours. The game's own power, top speed, tire and body natives, set again whenever you drive it; braking is ours (Kerosene's
//    Brake Power, MIT, see LICENSE-Kerosene).
#include "prompts.h"
#include "worlds.h"
#include "addons.h"
#include "career.h"
#include "kerosene.h"
#include "lang.h"
#include "doors.h"
#include "config.h"
#include "parts.h"
#include "story.h"
#include "labels.h"
#include "rv.h"
#include "carprices.h"
#include "owed.h"

namespace garages {  // garages.cpp
bool have(const std::string& id);
std::string labelOf(const std::string& id);
bool inRoom(const std::string& id, const Vector3& p);       // in that garage's room
std::string roomAt(const Vector3& p, int* spaces);          // the garage of yours whose room that is, "" for none
std::vector<std::pair<Vector3, float>> slots(const std::string& id, float len, float wide);  // where cars can stand, the best first (on the floor, facing the door)
bool slotFree(const std::string& id, Vector3 at, float heading, float len, float wide);      // nothing solid in the way there. Jobs only
bool floorAt(const Vector3& p, float* z);                   // the floor under p, 2.5 m down at most
bool roomReady(const std::string& id);                      // the last owner's things are out of the cars' way
bool closeTo(const std::string& id, const Vector3& me, float r);  // you're that near its door, and its floor is there
}
namespace story { bool on(); }
namespace crime { bool wantsCar(const Vehicle& v); }  // crime.cpp: the car of an order you're bringing
namespace phone { void touch(); }  // phone.cpp: write the app's list again soon
namespace vehicles {  // vehspot.cpp
bool lastOnRoad();  // the last spot was a road slot
int kindOf(uint64_t key);  // 0 road, 1 boat, 2 helicopter, 3 plane (v1.16)
bool waterSpotFor(uint64_t key, Vector3* pos, float* heading);
bool airSpotFor(uint64_t key, Vector3* pos, float* heading, float* run);
float lengthOf(uint64_t key);
float reachOf(uint64_t key);  // how far its body reaches from its middle
}
namespace tenants { void stranger(int seed, std::string* name, std::string* job, bool* she); }  // who rents a car of yours (v1.31)
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace auction { bool waiting(const std::string& id); void carDelivered(const std::string& id); }
namespace homes { bool solidHit(Vector3 a, Vector3 b, Vector3* at); bool groundHit(Vector3 a, Vector3 b, Vector3* at); Vector3 viewDir(); }
namespace economy { int chance(int n); int dateNumber(); int incomePercent(); void noteFlip(const std::string& id); bool justFlipped(const std::string& id); }  // economy.cpp
namespace modshop { void forget(); bool open(); }  // modshop.cpp: the list of cars changed (a car's place in it may be another car now)

#include <algorithm>
#include <cmath>
#include <random>

namespace homes {
std::string payBack(int64_t amount);  // into BuckMe, what it has no room for elsewhere; says where it went
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
std::string useKey();
bool workHere(const char* name, const uint32_t (&scenarios)[3], float heading, double secs);  // homes.cpp, worker: a job of work where you stand; false: you walked off
}

namespace skills { void did(const std::string& kind); int worth(const char* key); }  // skills.cpp (v1.26)
namespace needs { void fun(int by); }
namespace homes { std::string yourPlace(const Vector3& p); bool homeWithin(const Vector3& p, float r); }  // a home, a business or a garage of yours that you're at; "" when it isn't
namespace garage {
int keptIn(const std::string& gid, std::vector<int>* list);  // below
namespace {

struct Car {
    std::string name;
    uint64_t key = 0;
    std::vector<uint32_t> items;
    bool placed = false;  // it has a spot it comes back to
    Vector3 at{};
    float heading = 0.f;
    int64_t paid = 0;
    std::string in;       // kept in one of your garages (its id): not in the world till it's taken out
    bool wrecked = false; // destroyed: comes back only through an insurance claim
    Vehicle v;            // in the world now (this session)
    bool busy = false;    // a job is making or removing it
    int blip = 0;         // its map marker (this session)
    int kind = -1;        // 0 road, 1 boat, 2 helicopter, 3 plane (vehicles::kindOf, asked once)
    bool anchored = false;  // a boat at anchor (this session)
    bool driven = false;    // you were in it a moment ago (this session)
    int tune[4] = {};       // the workshop's work: engine, brakes, tires, body
    int fix = 0;            // a project car (v1.23): what is still broken on it, bits of kFaults
    int64_t flip = 0;       // and what it sells for once nothing is; 0: an ordinary car
    bool isHome = false;    // of your Journeys the one that's your home now (this session)
    bool held = false;      // stands in a garage of yours, held in place till you get in (this session)
    bool noRoom = false;    // kept in one, but there's no room to stand: it's only in the list, as before 1.30 (this session)
    int tries = 0;          // how often that was looked for since you came
    bool taken = false;     // a car of the street that's yours now: ours to take away too (this session)
    double later = 0;       // its spot has no ground yet: looked at again then, the others go first (this session)
};
struct Tune { const char* id; const char* name; int most; int64_t cost[3]; const char* what[3]; };
const Tune kTunes[] = {
    {"engine", "Engine", 3, {2500, 7500, 15000}, {"Sharper throttle", "Pulls harder, a higher top speed", "All it can take"}},
    {"brakes", "Brakes", 3, {2000, 5000, 10000}, {"Better pads", "Bigger discs", "Racing brakes"}},
    {"tires", "Tires", 1, {6000, 0, 0}, {"Bulletproof: they don't burst", "", ""}},
    {"body", "Body", 1, {12000, 0, 0}, {"Reinforced: it takes harder knocks", "", ""}},
};
bool tuned(const Car& c) { return c.tune[0] | c.tune[1] | c.tune[2] | c.tune[3]; }
// What can be wrong with a project car (v1.23): what the repair costs, in percent of the car's price and at least so much.
struct Fault { const char* id; const char* name; int percent; int64_t least; const char* what; const char* doing; uint32_t scenarios[3]; };
const Fault kFaults[] = {  // the work animations: the game's own, the first it takes (most are made for men, Inspect for women too)
    {"engine", "Engine", 12, 900, "It smokes and has no pull", "Fix the engine", {0x87E0781Fu, 0xA1784D18u, 0}},  // Clean Carpart, Inspect
    {"tires", "Tires", 3, 400, "All flat", "Put new tires on", {0x27E63611u, 0xA1784D18u, 0}},  // one of the kneeling ones
    {"body", "Bodywork", 9, 800, "The hood is gone, and the panels are bent", "Beat out the panels", {0x9315BEADu, 0xE4166A86u, 0xA1784D18u}},  // Hammer Wall, Weld
    {"clean", "Paint and interior", 3, 300, "Years of dirt", "Wash and polish it", {0x435A0DA1u, 0x0CD3EC7Bu, 0xBAE80858u}},  // Clean Window, Spray Bottle, Clean Bar (women too)
};
constexpr int kAllFaults = 15;
struct Bench { int car = -1, job = 0; float heading = 0; bool own = false; } g_bench;  // the project car you stand at, and the job there (workFrame)
std::vector<Car> g_cars;
bool g_loaded = false, g_dirty = false, g_stay = true;
int g_main = -1, g_car = -1, g_dealer = -1, g_dealerCat = -1, g_phone = -1;
int g_cur = -1, g_curCat = 0;
double g_saveAt = 0;

std::wstring path() { return worlds::dir() + L"garage.txt"; }

std::string freshName(const std::string& want, int but = -1);
void load() {
    g_loaded = true;
    g_cars.clear();
    for (const std::string& raw : config::part(config::CarsPart) ? util::readLines(path()) : std::vector<std::string>()) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 9) continue;
        Car c;
        c.name = f[0];
        c.key = strtoull(f[1].c_str(), nullptr, 16);
        for (const std::string& it : util::split(f[2], ','))
            if (!util::trim(it).empty()) c.items.push_back(uint32_t(strtoul(it.c_str(), nullptr, 16)));
        c.placed = f[3] == "1";
        c.at = game::vec(strtof(f[4].c_str(), nullptr), strtof(f[5].c_str(), nullptr), strtof(f[6].c_str(), nullptr));
        c.heading = strtof(f[7].c_str(), nullptr);
        c.paid = _atoi64(f[8].c_str());
        if (f.size() >= 10) c.in = util::trim(f[9]);
        if (f.size() >= 11) c.wrecked = util::trim(f[10]) == "1";
        if (f.size() >= 12)
            for (size_t k = 0; k < 4 && k < f[11].size(); ++k) c.tune[k] = std::clamp(f[11][k] - '0', 0, kTunes[k].most);
        if (f.size() >= 13) {
            c.fix = atoi(f[12].c_str()) & kAllFaults;
            if (const size_t at = f[12].find(':'); at != std::string::npos) c.flip = std::max<int64_t>(0, _atoi64(f[12].c_str() + at + 1));
        }
        if (c.key) g_cars.push_back(c);
    }
    for (size_t i = 1; i < g_cars.size(); ++i)  // two with one name (lists from before 1.22): what's written down about a car goes by its name
        for (size_t k = 0; k < i; ++k)
            if (g_cars[k].name == g_cars[i].name) { const std::string was = g_cars[i].name; g_cars[i].name = freshName(was, int(i)), g_dirty = true; career::alsoRests("car." + was, "car." + g_cars[i].name); util::log("garage: a second %s is %s now", was.c_str(), g_cars[i].name.c_str()); break; }
    // Cars bought before 1.22 carry the model's file name, with a number for a second one: they get the game's name too. One you named stays.
    for (Car& c : g_cars) {
        const models::Model* m = models::find(models::VEHICLES, c.key);
        const std::string old = m ? models::prettyName(m->name) : std::string(), now = models::vehicleName(c.key);
        if (old.empty() || now.empty() || now == old || c.name.compare(0, old.size(), old) != 0) continue;
        const std::string rest = c.name.substr(old.size());
        if (!rest.empty() && (rest[0] != ' ' || rest.size() < 2 || rest.find_first_not_of("0123456789", 1) != std::string::npos)) continue;
        util::log("garage: %s is called %s now", c.name.c_str(), (now + rest).c_str());
        c.name = now + rest, g_dirty = true;
    }
}
void save() {
    if (!config::part(config::CarsPart)) return;  // (not read, so not written either)
    std::string out = "# Vice Living garage: name|model key|parts|placed|x|y|z|heading|price paid|kept in|wrecked|workshop\n";
    for (const Car& c : g_cars) {
        std::string items;
        for (size_t i = 0; i < c.items.size(); ++i) items += util::fmt(i ? ",%08X" : "%08X", c.items[i]);
        // the parts go in on their own: util::fmt stops at 1,024 characters, and a car has up to ~150 parts (9 each). Cut short,
        // the line lost its last fields and the car was dropped when the list was read again (v1.0 to v1.7).
        out += c.name + util::fmt("|%016llX|", (unsigned long long)c.key) + items +
               util::fmt("|%d|%.2f|%.2f|%.2f|%.3f|%lld|", c.placed ? 1 : 0, c.at.x, c.at.y, c.at.z, c.heading, (long long)c.paid) + c.in + (c.wrecked ? "|1" : tuned(c) || c.flip ? "|0" : "") +
               (tuned(c) || c.flip ? util::fmt("|%d%d%d%d", c.tune[0], c.tune[1], c.tune[2], c.tune[3]) : "") + (c.flip ? util::fmt("|%d:%lld", c.fix, (long long)c.flip) : "") + "\n";
    }
    util::writeFile(path(), out);
    g_dirty = false;
}

std::string modelName(uint64_t key) {
    if (const std::string own = addon::carName(key); !own.empty()) return own;  // (v1.26)
    const std::string n = models::vehicleName(key);  // the game's own name for it (v1.22): "Blista (1985)", it said "Blista2" before
    return !n.empty() ? n : util::fmt("0x%016llX", (unsigned long long)key);
}
std::string modelName(const models::Model& m) { const std::string own = addon::carName(m.key); return own.empty() ? models::vehicleName(m) : own; }
// A name none of your others has (v1.22): two of one model were the same line twice in My Garage. "Willard", "Willard 2"...
std::string freshName(const std::string& want, int but) {
    for (int n = 1; n < 100; ++n) {
        const std::string s = n == 1 ? want : want + " " + std::to_string(n);
        bool taken = false;
        for (int i = 0; i < int(g_cars.size()) && !taken; ++i) taken = i != but && g_cars[size_t(i)].name == s;
        if (!taken) return s;
    }
    return want;
}
// A name spelled on the phone: letters, digits, space, - and ', at most 16; "" if nothing's left.
std::string cleanName(const std::string& in) {
    std::string o;
    for (char c : in) {
        if ((isalnum((unsigned char)c) || c == '-' || c == '\'') || (c == ' ' && !o.empty() && o.back() != ' ')) o += c;
        if (o.size() >= 16) break;
    }
    return util::trim(o);
}
// The same vehicle (v1.16, issue #10): equal handles, or both there with the same model at the same spot (two can't share
// one). On some setups (reported on VODKA 0.8.1 with VISE 0.9.5) the game hands back a car's handle with a different second
// word than the one it was made with, so equal handles alone missed your own car: parking then took it for one off the
// street, kept the copy outside on your list (it came back with its marker when deleted), and refused cars from the shop.
bool same(const Vehicle& a, const Vehicle& b) {
    if (!a.valid() || !b.valid()) return false;
    if (a == b) return true;
    if (!game::exists(a) || !game::exists(b) || game::modelOf(a) != game::modelOf(b)) return false;
    return game::dist(game::coords(a), game::coords(b)) < 0.25f;
}
int indexOf(const Vehicle& v) {
    if (!v.valid()) return -1;
    for (size_t i = 0; i < g_cars.size(); ++i)
        if (same(g_cars[i].v, v)) return int(i);
    return -1;
}

// ---- prices: our own list (the game's catalogue has none): carprices.h, and the player's own in my-prices.txt ----
const char kMyPrices[] =
    "# Your own vehicle prices. One line per vehicle: its name in the Cars app|price   for example\n"
    "#   Windsor Drop|400000\n"
    "# Write the price out: 400000, $400,000 or 400.000. A price of 0 takes it out of the shop.\n"
    "# The model names in vehicles.txt work too: windsor2|400000\n"
    "# Changes count within a few seconds, and updates of Vice Living never touch this file.\n";
std::map<std::string, int64_t> g_myPrices;
// "400000", "$400,000", "400.000" or "400 000", with or without a # remark after it; anything else is no price (-1).
int64_t readPrice(const std::string& text) {
    std::string num;
    const std::string t = util::trim(text.substr(0, text.find('#')));
    for (size_t i = 0; i < t.size(); ++i) {
        const char c = t[i];
        if (c >= '0' && c <= '9') { num += c; continue; }
        if (c == ' ' || c == '\t' || c == '\'' || (c == '$' && num.empty())) continue;
        if (c != ',' && c != '.') return -1;
        size_t n = 0;  // a thousands mark has three digits after it: "4.5" and "400,50" aren't guessed at
        while (i + 1 + n < t.size() && t[i + 1 + n] >= '0' && t[i + 1 + n] <= '9') ++n;
        if (n != 3 || num.empty()) return -1;
    }
    if (num.empty() || num.size() > 12) return -1;
    return std::min<int64_t>(std::stoll(num), 2000000000);
}
// Read when it's first needed and again whenever it changes; made (empty but for the explanation) if it was never there.
struct Band;
const Band* bandOf(const std::string& cat);  // the shop's kinds, further down

void myPrices() {
    static double next = 0;
    static uint64_t seen = 0, last = 0;
    static std::string bad;  // the first line that isn't right, for the player: said once you can see it
    static bool had = false;
    static int gone = 0;
    if (util::now() < next) return;
    next = util::now() + 3;
    if (!bad.empty() && game::exists(game::me()) && !vh::invoke<BOOL>(0x6F9A64F38E2B40A7)) {
        util::notify("my-prices.txt: \"%s\" isn't right, so it doesn't count", bad.c_str());
        bad.clear();
    }
    const std::wstring f = util::dataDir() + L"my-prices.txt";
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a)) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return;
        if (++gone < 2) return;  // an editor may save by swapping files: gone only when it's still gone the next time
        if (!had) {
            had = true;
            const HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);  // never over yours
            if (h == INVALID_HANDLE_VALUE) return;
            DWORD wrote = 0;
            WriteFile(h, kMyPrices, DWORD(sizeof(kMyPrices) - 1), &wrote, nullptr);
            CloseHandle(h);
        } else if (seen) {
            g_myPrices.clear();
            seen = 0;
            phone::touch();
        }
        return;
    }
    had = true;
    gone = 0;
    const uint64_t t = (uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime) ^ a.nFileSizeLow;
    if (t == seen) return;
    if (t != last) {  // just saved, perhaps not all of it yet: read it once it stays the same
        last = t;
        next = util::now() + 0.7;
        return;
    }
    const std::vector<std::string> lines = util::readLines(f);
    if (lines.empty() && a.nFileSizeLow > 3) return;  // something else has it open: the prices stay as they were until it can be read
    seen = t;
    std::map<std::string, int64_t> mine;
    bad.clear();
    for (const std::string& raw : lines) {
        const std::string l = util::trim(raw);
        const size_t bar = l.find('|');
        if (l.empty() || l[0] == '#') continue;
        std::string name = util::lower(util::trim(l.substr(0, bar)));
        const int64_t price = bar == std::string::npos ? -1 : readPrice(l.substr(bar + 1));
        bool known = false;
        for (const models::Model& m : models::list(models::VEHICLES))
            if ((util::lower(m.name) == name || util::lower(m.title) == name) && bandOf(m.category)) { known = true, name = util::lower(m.name); break; }  // (as it's called in the app, too)
        if (!known || price < 0) {
            util::log("garage: my-prices.txt: %s in \"%.80s\"", known ? "can't read the price" : "nothing for sale with that name", l.c_str());
            if (bad.empty()) bad = l.substr(0, 40);
            continue;
        }
        mine[name] = price;
    }
    const bool changed = mine != g_myPrices;
    g_myPrices.swap(mine);
    if (!g_myPrices.empty()) util::log("garage: %d of your own prices from my-prices.txt", int(g_myPrices.size()));
    if (changed) phone::touch();
}
// The set price of a model, or -1. own: with the player's own prices.
int64_t setPrice(const std::string& model, bool own) {
    const std::string name = util::lower(model);
    if (own) {
        myPrices();
        if (const auto it = g_myPrices.find(name); it != g_myPrices.end()) return it->second;
    }
    static const std::map<std::string, int64_t> ours = [] {
        std::map<std::string, int64_t> all;
        for (const ModelPrice& p : kModelPrices) all[util::lower(p.name)] = p.price;
        return all;
    }();
    const auto it = ours.find(name);
    return it == ours.end() ? -1 : it->second;
}
struct Band { const char* cat; int64_t lo, hi; };
const Band kBands[] = {
    {"Super", 420000, 1150000},       {"Sports", 95000, 320000},         {"Sports Classics", 70000, 420000},
    {"Muscle", 28000, 95000},         {"Coupes & Sedans", 9000, 65000},  {"SUVs & Pickups", 22000, 98000},
    {"Off-Road", 26000, 120000},      {"Motorcycles & Bicycles", 900, 42000}, {"Vans & Buses", 18000, 70000},
    {"Industrial & Utility", 45000, 160000}, {"Boats", 30000, 650000}, {"Planes", 280000, 2600000},
    {"Helicopters", 650000, 2100000},
};
const Band* bandOf(const std::string& cat) {
    for (const Band& b : kBands)
        if (cat == b.cat) return &b;
    return nullptr;  // trailers, trains, police and military: not for sale
}
// What the shop asks; 0: not for sale.
int64_t priceOf(const models::Model& m, bool own = true) {
    if (addon::gone(m.name)) return 0;
    const Band* b = bandOf(m.category);
    if (!b) return addon::carPrice(m.name);  // (police and military: only when an add-on sells one)
    if (const int64_t p = setPrice(m.name, own); p >= 0) return p;
    if (const int64_t p = addon::carPrice(m.name); p > 0) return p;  // (v1.26) an add-on's
    // A boat by its length (v1.16), $900 a square metre of length: a jet ski about $9,000, an 8 m dinghy $60,000, a 25 m
    // yacht $560,000.
    if (m.category == "Boats") {
        const float len = vehicles::lengthOf(m.key);
        const int64_t p = std::clamp<int64_t>(int64_t(900.0 * len * len), 3000, 2500000);
        return (p + 250) / 500 * 500;
    }
    // A model the list doesn't know (a newer game): somewhere in its category's range, always the same.
    const uint32_t h = util::joaat(m.name.c_str());
    const int64_t p = b->lo + int64_t(double(h % 1000) / 999.0 * double(b->hi - b->lo));
    return std::max<int64_t>(500, (p + 250) / 500 * 500);
}

// What one is worth: its price in the shop, or ours when the player took it out of the shop (0: police, military).
int64_t worthOf(uint64_t key) {
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m) return 0;
    const int64_t p = priceOf(*m);
    return p > 0 ? p : priceOf(*m, false);
}
// `paid` of a car that came with papers of the game's own (issue #20): nothing was paid to us for it.
constexpr int64_t kPapersOnly = 2;
bool registered(const Vehicle& v);
// Registered with the game since: it has papers, so it isn't a stolen one when it comes out again. (It sells for the tenth of its
// price any car does: the game may hand out another, and that mustn't be a way to make money.)
void papers(Car& c, const Vehicle& v) {
    if (c.paid <= 0 && registered(v)) c.paid = kPapersOnly, util::log("garage: %s is registered with the game: it keeps its papers", c.name.c_str());
}
// Insurance: 5% of what the car cost (its list price when it was saved off the street), at least $500 but never more than the
// car itself.
int64_t claimFee(const Car& c) {
    int64_t base = c.paid > kPapersOnly ? c.paid : worthOf(c.key);
    if (base <= 0) base = 50000;  // not for sale (police, military): as a mid-range car
    return std::min(base, std::max<int64_t>(500, (base / 20 + 50) / 100 * 100));
}
// 60% of what you paid. No papers: a tenth of its list price, and nobody gives over $100,000 for one of those (a jet). A car
// bought when prices were lower still sells for at least that.
// Your own hands on your own car (v1.31), at a place of yours: washed (by name and day, in carcare.ini), it shines for three days and sells for a
// little more; with dents in it, you straighten it out for the price of the parts.
util::Ini& care() {
    static util::Ini ini;
    static bool read = false;
    if (!std::exchange(read, true)) ini.load(worlds::dir() + L"carcare.ini");
    return ini;
}
void saveCare() { care().save(worlds::dir() + L"carcare.ini", "Vice Living: when you last washed each of your cars, what is bent on them, and who has rented one"); }
int bentMark(const Car& c) { return std::clamp(care().geti("bent." + c.name, 0), 0, 60); }  // percent, from a renter: it stays till you have it done
void clearCare(const std::string& name) { for (const char* k : {"washed.", "bent.", "dirty."}) care().set(k + name, ""); }
bool shines(const Car& c) { const int d = economy::dateNumber() - care().geti("washed." + c.name, -100); return d >= 0 && d < 3; }
int dented(const Vehicle& v) {  // percent: how much of it is bent (the body's and the engine's health: 1 when whole, on some versions 1000)
    const auto part = [](float h) { return !std::isfinite(h) ? 1.f : std::clamp(h > 1.5f ? h / 1000.f : h, 0.f, 1.f); };
    return int(std::lround((1.f - std::min(part(VEHICLE::GET_VEHICLE_BODY_HEALTH(v)), part(VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v)))) * 100.f));
}
int64_t dentCost(const Car& c, int percent) { return std::max<int64_t>(50, (worthOf(c.key) * 5 / 100 * percent / 100 * (100 - skills::worth("handy")) / 100 + 5) / 10 * 10); }
int64_t plainSale(const Car& c);
int64_t sellsFor(const Car& c) {
    const int64_t v = plainSale(c);
    if (const int bent = bentMark(c)) return std::max<int64_t>(v / 2, v - dentCost(c, bent) * 3 / 2);
    return shines(c) ? v + std::min<int64_t>(4000, v * 4 / 100 / 50 * 50) : v;
}
int64_t plainSale(const Car& c) {
    const int64_t bare = std::min<int64_t>(100000, (worthOf(c.key) / 10 + 50) / 100 * 100);
    if (c.flip > 0) return !c.fix ? c.flip : std::max(bare, (c.paid * 85 / 100 + 50) / 100 * 100);  // a project car: worth its money when it's done
    return c.paid > 0 ? std::max(bare, (c.paid * 6 / 10 + 50) / 100 * 100) : bare;
}
int64_t repairCost(uint64_t key, int k) { return std::max<int64_t>(kFaults[k].least, (worthOf(key) * kFaults[k].percent / 100 + 25) / 50 * 50); }
// Project cars (v1.23): three a day in the Cars app, the same ones all day: worn, cheap, each with two to four things broken. You pay 74%
// of the car's price less what the repairs cost, and done it sells for 88 to 102% of it. In a hard economy there is less in it.
struct Project { const models::Model* m; int fix; int64_t ask, sells; };
std::vector<Project> projects() {
    static std::vector<const models::Model*> pool;
    if (pool.empty())
        for (const models::Model& m : models::list(models::VEHICLES)) {
            const Band* b = bandOf(m.category);
            if (!b || !m.setup.empty() || m.state < 0 || m.category == "Boats" || m.category == "Planes" || m.category == "Helicopters" || m.category == "Industrial & Utility" || m.category == "Vans & Buses") continue;
            const int64_t p = priceOf(m, false);
            if (p >= 6000 && p <= 140000 && vehicles::lengthOf(m.key) > 2.6f && std::none_of(pool.begin(), pool.end(), [&](const models::Model* o) { return o->key == m.key; })) pool.push_back(&m);  // (no bicycles or motorcycles: they have no hood)
        }
    std::vector<Project> out;
    if (pool.size() < 10) return pool.clear(), out;
    std::mt19937 rng(uint32_t(economy::dateNumber()) * 2654435761u + 77u);
    std::vector<const models::Model*> had;
    for (int k = 0; k < 3; ++k) {
        const models::Model* m = pool[rng() % pool.size()];
        while (std::find(had.begin(), had.end(), m) != had.end()) m = pool[rng() % pool.size()];
        had.push_back(m);
        int fix = 0;
        for (const int most = 2 + int(rng() % 3); ((fix & 1) + (fix >> 1 & 1) + (fix >> 2 & 1) + (fix >> 3 & 1)) < most;) fix |= 1 << (rng() % 4);
        const int margin = 14 + int(rng() % 15);
        const int64_t worth = priceOf(*m, false);
        int64_t mend = 0;
        for (int f = 0; f < 4; ++f) if (fix & (1 << f)) mend += repairCost(m->key, f);
        if (economy::justFlipped("car." + util::lower(m->name))) continue;  // bought already
        out.push_back({m, fix, std::max<int64_t>(500, (worth * 74 / 100 - mend + 50) / 100 * 100), (worth * 74 / 100 + worth * margin / 100 * economy::incomePercent() / 100 + 50) / 100 * 100});
    }
    // The career's second chapter (v1.24): one that somebody with $4,000 can buy and fix, as a favor. Flat tires and years of dirt.
    if (career::cheapWreck()) {
        const models::Model* small = nullptr;
        for (size_t k = 0, at = rng() % pool.size(); k < pool.size() && !small; ++k) {
            const models::Model* m = pool[(at + k) % pool.size()];
            if (const int64_t p = priceOf(*m, false); p <= 14000 && std::find(had.begin(), had.end(), m) == had.end() && !economy::justFlipped("car." + util::lower(m->name))) small = m;
        }
        if (small) out.insert(out.begin(), Project{small, 2 | 8, 1200, (priceOf(*small, false) * 85 / 100 + 50) / 100 * 100});
    }
    return out;
}
// How a project car looks and drives for what's still broken on it. Set again whenever it's made, and after every repair.
void wear(const Vehicle& v, int fix, bool mended) {
    if (mended) VEHICLE::SET_VEHICLE_FIXED(v), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f), VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
    if (fix & 1) VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 330.f);
    if (fix & 2) for (int w = 0; w < 6; ++w) VEHICLE::SET_VEHICLE_TYRE_BURST(v, w, FALSE, 1000.f);
    if (fix & 4) VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 500.f), VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, 4, TRUE);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, fix & 8 ? 15.f : 0.f);
}
// What papers cost for a car off the street: 30% of its list price, $1,000 at least. It then counts as paid that much (so it
// sells for 60% of the fee at most: no money in it). -1: it has papers, or no dealer sells one (police, military).
int64_t papersFee(const Car& c) {
    const int64_t worth = worthOf(c.key);
    if (c.paid > 0 || worth <= 0) return -1;
    return std::max<int64_t>(1000, (worth * 3 / 10 + 50) / 100 * 100);
}
bool isBoat(uint64_t key) {
    const models::Model* m = models::find(models::VEHICLES, key);
    return m && m->category == "Boats";
}
int kindOf(Car& c) {
    if (c.kind < 0) c.kind = vehicles::kindOf(c.key);
    return c.kind;
}

// ---- where a boat or an aircraft goes (v1.16) ----
// Where one waits when there's no room for it near you. Marked in game by Real Garages VI (korpsicle, MIT:
// lib/real_garages_data.luau): two marina slips (z: the water), and Southpoint Airfield's aircraft stand (up to 22 m: a
// Nimbus fits, the jets don't) and its helipad.
struct Place { const char* name; float x, y, z, heading; int kind; float maxLen; };
const Place kPlaces[] = {
    {"Manatee Harbor Marina", 828.36f, 1755.30f, 0.60f, 3.49f, 1, 999.f},
    {"Peacock Bay, Pier 2", -932.07f, -2488.49f, 0.60f, 2.11f, 1, 19.f},
    {"Southpoint Airfield", -2789.46f, -4263.93f, 4.5f, 3.73f, 3, 22.f},
    {"Southpoint Airfield", -2776.73f, -4209.84f, 4.9f, 3.14f, 2, 999.f},
};
// Where a delivered vehicle goes: a car beside you (or out on the road); a boat onto open water near you; a helicopter onto
// open ground under open sky; a plane where it can taxi out. `orPlace`: when there's no room near you, the nearest marina or
// airfield that takes it (*place: its name). False, and why, when nowhere will do. Worker fiber.
bool deliverSpot(uint64_t key, bool orPlace, Vector3* at, float* hd, std::string* place, std::string* why) {
    place->clear();
    const int kind = vehicles::kindOf(key);
    if (kind == 0) {
        if (vehicles::spotFor(key, at, hd)) return true;
        *why = "No clear spot near you: move somewhere more open";
        return false;
    }
    if (kind == 1 ? vehicles::waterSpotFor(key, at, hd) : vehicles::airSpotFor(key, at, hd, nullptr)) return true;
    const float len = vehicles::lengthOf(key);
    if (orPlace) {
        const Vector3 me = game::coords(game::me());
        const Place* best = nullptr;
        for (const Place& p : kPlaces) {
            const bool takes = p.kind == kind || (p.kind == 3 && kind == 2);  // the aircraft stand takes a helicopter too
            if (!takes || len > p.maxLen) continue;
            if (!best || std::hypot(p.x - me.x, p.y - me.y) < std::hypot(best->x - me.x, best->y - me.y)) best = &p;
        }
        if (best) {
            *at = game::vec(best->x, best->y, best->z), *hd = best->heading, *place = best->name;
            return true;
        }
    }
    *why = kind == 1 ? "No open water near you: go to the shore or a pier"
         : kind == 2 ? "No open ground under open sky near you: go somewhere open"
         : orPlace ? "No room for a plane this big near you: buy it at Southpoint Airfield, where there's room on the field"
                   : "No room for a plane near you: go to an airfield or a long open stretch";
    return false;
}
// Destroyed: dead (blown up, burnt out), or under water and dead in it (a car, not a boat).
bool wreckedNow(const Car& c) {
    if (ENTITY::IS_ENTITY_DEAD(c.v)) return true;
    return !isBoat(c.key) && ENTITY::IS_ENTITY_IN_WATER(c.v) && ENTITY::GET_ENTITY_SUBMERGED_LEVEL(c.v) > 0.85f &&
           !VEHICLE::IS_VEHICLE_DRIVEABLE(c.v, FALSE, FALSE);
}

// ---- in the world ----
// Yours in the game's eyes too (issue #15). The game marks a car stolen as you get in, unless it was made yours: then the
// police (and mods that read the mark) stop you in it and the auto shops turn it away. Only for a car with papers.
bool stolen(const Vehicle& v) { return VEHICLE::IS_VEHICLE_STOLEN(v) != FALSE; }
// A car you registered the game's own way (issue #20): the game puts this mark on it when it brings one out (found by Real Garages VI, MIT).
constexpr int kRegistered = 0x05C88851;
bool registered(const Vehicle& v) { return DECORATOR::DECOR_EXIST_ON(v, kRegistered) && DECORATOR::DECOR_GET_BOOL(v, kRegistered); }
void giveTitle(const Vehicle& v) {
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, TRUE);
    VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
    vh::invoke<void>(0x61DEA2C9752A9062ull, v, FALSE);        // SET_VEHICLE_IS_WANTED
    vh::invoke<void>(0x83EC5DAEB55542D8ull, v, TRUE);         // SET_CAN_RESPRAY_VEHICLE
}
// The parts it wears now are the ones it comes back with. Before v1.21 that was read only when you parked it in a garage or
// used our own Mod Shop: a car left on the street after a visit to the game's mod shop lost what you paid for there.
void keepParts(Car& c) {
    if (modshop::open()) return;  // our shop shows parts on it too, and keeps what you buy itself
    std::vector<uint32_t> now = myshop::parts(c.v), had = c.items;
    std::sort(now.begin(), now.end()), std::sort(had.begin(), had.end());
    if (now.empty() || now == had) return;
    util::log("garage: %s: %zu parts now, %zu before: kept as it is", c.name.c_str(), now.size(), had.size());
    c.items = now, g_dirty = true;
}
// Worker fiber: makes car `i` at the spot with its parts back on. Its own vehicle: not one of the spawner's.
bool make(int i, Vector3 at, float heading) {
    if (i < 0 || i >= int(g_cars.size())) return false;
    const uint64_t key = g_cars[size_t(i)].key;
    if (!game::loadModel(key, 6000)) util::log("garage: model %016llX didn't report loaded", (unsigned long long)key);
    Vehicle v;
    bool ok = game::createVehicle(key, at, heading, &v);
    game::releaseModel(key);
    if (!ok || i >= int(g_cars.size())) return false;
    for (int k = 0; k < 3; ++k) WAIT(0);  // its parts are set up in its first frames
    Car& c = g_cars[size_t(i)];
    if (!c.items.empty()) {
        const int wrong = myshop::restore(v, c.items);
        util::log("garage: %s parts put back, %d not matched", c.name.c_str(), wrong);
    } else {
        c.items = myshop::parts(v), g_dirty = true;  // delivered to a marina or an airfield while you were away: its factory look
    }
    const int kind = kindOf(c);
    c.anchored = false;
    if (kind == 1 && ENTITY::IS_ENTITY_IN_WATER(v)) VEHICLE::SET_BOAT_ANCHOR(v, TRUE), c.anchored = true;  // stays where it's put
    if (kind >= 2) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, TRUE, 0, TRUE);
    if (vtrackers::enabled()) vtrackers::watch(v, true, c.name);  // the tracker comes off, the look stays
    if (vnokey::enabled()) vnokey::watch(v);
    if (c.paid > 0) giveTitle(v);
    if (c.fix) wear(v, c.fix, false);
    if (const int bent = bentMark(c)) VEHICLE::SET_VEHICLE_BODY_HEALTH(v, (VEHICLE::GET_VEHICLE_BODY_HEALTH(v) > 1.5f ? 10.f : 0.01f) * float(100 - bent));
    if (care().geti("dirty." + c.name, 0)) VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 15.f);
    c.v = v;
    util::log("garage: %s made at (%.1f, %.1f, %.1f), %zu parts put on", c.name.c_str(), at.x, at.y, at.z, c.items.size());
    return true;
}
// A car of yours out of the world. Deleted, a car you've driven comes back: the game makes it again where it last stood,
// 10-20 s later, with no owner (issue #10; seen here too, 2026-12-21, after driving into a garage and parking: 6 of 6, and
// also when you got out normally first, or after "not owned by the player" and "reset your last vehicle"). Let go instead,
// out of sight under the map: the game's own clean-up takes it within a minute and nothing comes back (4 of 4, also after
// going away and coming back). The handle isn't used again.
void letGo(Vehicle v) {
    if (!v.valid() || !game::exists(v) || v == game::vehicle()) return;
    const Vector3 q = game::coords(v);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, game::vec(q.x, q.y, -150.f), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    Entity ref = v;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
// Worker fiber: takes our copy of car `i` out of the world (never one you're in).
void unmake(int i) {
    if (i < 0 || i >= int(g_cars.size())) return;
    Vehicle v = g_cars[size_t(i)].v;
    g_cars[size_t(i)].v = Vehicle{};
    if (!v.valid() || !game::exists(v) || same(game::vehicle(), v)) return;
    if (game::spawnedByKerosene(v) || g_cars[size_t(i)].taken) letGo(v);
    g_cars[size_t(i)].held = false;
}

// ---- cars that stand in your garages (v1.30, issue #60) ----
// A kept car stood in a list only. Now it stands in the room, where you left it or in the next free place, and comes back
// there; get in and drive off, and it's out. Where there is no room (shelves, scaffolding), it stays in the list as before.
void bodyOf(uint64_t key, float* len, float* wide) {
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
    *len = mx[1] - mn[1], *wide = mx[0] - mn[0];
    if (!std::isfinite(*len) || *len < 1.f || *len > 20.f) *len = 4.8f;
    if (!std::isfinite(*wide) || *wide < 0.5f || *wide > 6.f) *wide = 2.0f;
}
bool inGarage(const Car& c) { return !c.in.empty() && garages::inRoom(c.in, c.at); }  // it has its place there
void hold(Car& c, bool on) {
    c.held = on;
    if (c.v.valid() && game::exists(c.v)) ENTITY::FREEZE_ENTITY_POSITION(c.v, on ? TRUE : FALSE);
}
// Worker fiber: the next free place in its garage for car `i`. false: none
bool findPlace(int i, Vector3* at, float* heading) {
    const Car& c = g_cars[size_t(i)];
    float len, wide;
    bodyOf(c.key, &len, &wide);
    const auto meets = [&](const Vector3& p, float hd, const Vector3& q, float l2, float w2) {  // two cars side by side or one behind the other
        const float dx = q.x - p.x, dy = q.y - p.y, al = std::fabs(-std::sin(hd) * dx + std::cos(hd) * dy), si = std::fabs(std::cos(hd) * dx + std::sin(hd) * dy);
        return std::fabs(q.z - p.z) < 2.5f && al < (len + l2) / 2 && si < (wide + w2) / 2 + 0.15f;
    };
    for (const auto& s : garages::slots(c.in, len, wide)) {
        const Vector3 me = game::coords(game::me());
        bool free = !meets(s.first, s.second, me, 0.9f, 0.9f);  // not onto you
        for (size_t k = 0; free && k < g_cars.size(); ++k) {
            if (int(k) == i || g_cars[k].in != c.in || !inGarage(g_cars[k])) continue;
            float l2, w2;
            bodyOf(g_cars[k].key, &l2, &w2);
            free = !meets(s.first, s.second, g_cars[k].at, l2, w2);
        }
        for (const Vehicle& o : game::nearbyVehicles(40.f, 24)) {
            if (!free) break;
            if (!game::exists(o) || (c.v.valid() && same(o, c.v))) continue;
            float l2, w2;
            bodyOf(game::modelOf(o), &l2, &w2);
            free = !meets(s.first, s.second, game::coords(o), l2, w2);
        }
        if (!free || !garages::slotFree(c.in, s.first, s.second, len, wide)) continue;
        *at = s.first, *heading = s.second;
        return true;
    }
    return false;
}
// Worker fiber: our copy of it put there, standing still. false: something pushed it away again (then it's in the list only)
bool stand(int i, Vector3 at, float heading) {
    Car& c = g_cars[size_t(i)];
    if (!c.v.valid() || !game::exists(c.v)) return false;
    hold(c, false);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, game::vec(at.x, at.y, at.z + 0.6f), FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_ROTATION(c.v, game::vec(0.f, 0.f, 0.f), 2, TRUE);
    ENTITY::SET_ENTITY_HEADING(c.v, heading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, TRUE, 0, TRUE);
    hold(c, true);  // at once: left to settle, something loose on the floor sent it a metre to the side
    WAIT(300);
    if (i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return false;
    Car& d = g_cars[size_t(i)];
    const Vector3 q = game::coords(d.v), r = ENTITY::GET_ENTITY_ROTATION(d.v, 2);
    if (std::hypot(q.x - at.x, q.y - at.y) > 0.5f || q.z - at.z > 1.6f || q.z < at.z - 0.5f || std::fabs(r.x) > 10.f || std::fabs(r.y) > 10.f) {
        hold(d, false);
        util::log("garage: %s doesn't stay there (moved %.1f m, %.1f up, pitch %.0f roll %.0f)", d.name.c_str(), std::hypot(q.x - at.x, q.y - at.y), q.z - at.z, r.x, r.y);
        return false;
    }
    d.at = q, d.heading = heading, hold(d, true);
    return true;
}
// The car you just got out of in a garage of yours: it's kept there now, where it stands. What's said about it.
std::string keep(const Vehicle& v, const std::string& gid) {
    int i = indexOf(v);
    if (i < 0) {  // a car off the street: it becomes one of yours, as it is
        Car c;
        c.key = game::modelOf(v), c.name = freshName(modelName(c.key)), c.taken = !game::spawnedByKerosene(v);
        g_cars.push_back(c);
        i = int(g_cars.size()) - 1;
    }
    Car& c = g_cars[size_t(i)];
    c.taken = c.taken || !game::spawnedByKerosene(v);  // (one you'd saved before, too: let go when you go away, or there are two of it)
    c.items = myshop::parts(v);  // what the Mod Shop put on it since
    papers(c, v);
    c.in = gid, c.placed = false, c.v = v, c.noRoom = false, c.driven = false;
    c.at = game::coords(v), c.heading = game::heading(v);
    save(), phone::touch();
    return c.name;
}
// UI fiber, as often as tick(): the car you've left standing in a garage of yours.
void leftInside(const Vehicle& mine) {
    static Vehicle last;
    static std::string told;  // that garage is full: said once for this car
    if (mine.valid()) { if (!same(last, mine)) last = mine, told.clear(); return; }
    if (!last.valid() || !game::exists(last) || ENTITY::IS_ENTITY_DEAD(last)) { last = Vehicle{}; return; }
    if (ENTITY::GET_ENTITY_SPEED(last) > 0.3f || !VEHICLE::IS_VEHICLE_SEAT_FREE(last, -1)) return;
    int spaces = 0;
    const std::string gid = garages::roomAt(game::coords(last), &spaces);
    if (gid.empty()) return;
    const int i = indexOf(last);
    if (i >= 0 && !g_cars[size_t(i)].in.empty()) { hold(g_cars[size_t(i)], true); last = Vehicle{}; return; }  // it lived there already
    if (!g_stay || story::on() || crime::wantsCar(last) || vehicles::kindOf(game::modelOf(last)) != 0) return;
    const int n = keptIn(gid, nullptr);
    if (n >= spaces) {
        if (told != gid) told = gid, util::notify("%s is full (%d of %d): this one isn't kept", garages::labelOf(gid).c_str(), n, spaces);
        return;
    }
    const std::string name = keep(last, gid);
    if (const int k = indexOf(last); k >= 0) hold(g_cars[size_t(k)], true);
    last = Vehicle{};
    util::log("garage: %s left in %s: kept there", name.c_str(), gid.c_str());
    util::notify("%s is kept in %s (%d of %d). Get in and drive off when you need it", name.c_str(), garages::labelOf(gid).c_str(), n + 1, spaces);
}
// UI fiber: what stands in your garages near you is there, in its place. true: a job for it was started
bool standKept(int i, const Vector3& me) {
    Car& c = g_cars[size_t(i)];
    if (c.noRoom && !garages::closeTo(c.in, me, 50.f)) c.noRoom = false, c.tries = 0;  // tried again each time you come
    if (c.noRoom || c.v.valid() || c.wrecked || !g_stay || !parts::settled()) return false;
    if (!garages::closeTo(c.in, me, 50.f) || !garages::roomReady(c.in)) return false;
    return jobs::post("garage", [i, in = c.in] {
        if (i >= int(g_cars.size()) || g_cars[size_t(i)].in != in || g_cars[size_t(i)].v.valid()) return;
        Car& c = g_cars[size_t(i)];
        Vector3 at = c.at; float h = c.heading, z = 0.f;
        if (!inGarage(c) && !findPlace(i, &at, &h)) {
            if (++c.tries >= 3) c.noRoom = true, util::log("garage: %s: no free place in %s: it stays in the list", c.name.c_str(), in.c_str());
            return;
        }
        const bool mineAgain = inGarage(c);
        if (!garages::floorAt(game::vec(at.x, at.y, at.z + 0.5f), &z)) return;  // its floor isn't there yet
        for (Vehicle o : game::nearbyVehicles(60.f, 30))  // the same car from before the mod was loaded again: nobody's now
            if (game::modelOf(o) == c.key && indexOf(o) < 0 && !same(o, game::vehicle()) && std::hypot(game::coords(o).x - at.x, game::coords(o).y - at.y) < 1.f && VEHICLE::IS_VEHICLE_SEAT_FREE(o, -1))
                game::deleteEntity(o), util::log("garage: %s: an old copy of it stood there", c.name.c_str());
        if (!make(i, at, h) || i >= int(g_cars.size())) return;
        if (!stand(i, game::vec(at.x, at.y, mineAgain ? z : at.z), h)) { g_cars[size_t(i)].noRoom = ++g_cars[size_t(i)].tries >= 3; unmake(i); return; }
        util::log("garage: %s stands in %s at (%.1f, %.1f)", g_cars[size_t(i)].name.c_str(), in.c_str(), g_cars[size_t(i)].at.x, g_cars[size_t(i)].at.y);
        g_dirty = true;
    });
}

// Getting in and out in there (v1.30). Where the last owner's things stood, the game knows no floor to walk on: its F did nothing beside
// a car, and getting out put you on the sidewalk. Its own walk to the door works when it's told to.
struct GetIn { Vehicle v; double until = 0, warp = 0, seat = 0; } g_getIn;
int besideCar(const Vector3& me) {  // on foot within arm's reach of a car that stands in a garage of yours. -1: none
    int best = -1;
    float bd = 1.3f;
    for (size_t i = 0; i < g_cars.size(); ++i) {
        const Car& c = g_cars[i];
        if (!inGarage(c) || c.wrecked || !c.v.valid() || !game::exists(c.v)) continue;
        float len, wide;
        bodyOf(c.key, &len, &wide);
        const Vector3 p = game::coords(c.v);
        const float h = game::heading(c.v), dx = me.x - p.x, dy = me.y - p.y;
        if (std::fabs(me.z - p.z) > 2.f) continue;
        const float al = std::max(0.f, std::fabs(-std::sin(h) * dx + std::cos(h) * dy) - len / 2), si = std::max(0.f, std::fabs(std::cos(h) * dx + std::sin(h) * dy) - wide / 2);
        if (const float d = std::hypot(al, si); d < bd) bd = d, best = int(i);
    }
    return best;
}
void enterCar(int i) {
    if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v) || game::vehicle().valid() || g_getIn.until > 0) return;
    Car& c = g_cars[size_t(i)];
    hold(c, false);
    TASK::TASK_ENTER_VEHICLE(game::me(), c.v, 8000, -1, 1.f, 1);
    g_getIn = {c.v, util::now() + 7.5, util::now() + 4.5, util::now() + 6.0};
}
void inOutFrame(double now) {
    static Vehicle last;
    static double fAt = 0;
    const Vehicle v = game::vehicle();
    if (g_getIn.until > 0) {
        const bool close = game::exists(g_getIn.v) && game::dist(game::coords(g_getIn.v), game::coords(game::me())) < 4.f;
        if (v.valid() || now > g_getIn.until || !close) {
            if (const int i = indexOf(g_getIn.v); i >= 0 && !v.valid()) hold(g_cars[size_t(i)], true), util::log("garage: you didn't get into %s, %.1f m from it", g_cars[size_t(i)].name.c_str(), game::dist(game::coords(g_getIn.v), game::coords(game::me())));
            g_getIn = GetIn{};
        } else if (g_getIn.warp > 0 && now > g_getIn.warp) {
            g_getIn.warp = 0;
            TASK::TASK_ENTER_VEHICLE(game::me(), g_getIn.v, 2000, -1, 1.f, 16);  // (the way to the door is shut: straight into the seat)
        } else if (g_getIn.seat > 0 && now > g_getIn.seat) {
            g_getIn.seat = 0;
            if (VEHICLE::IS_VEHICLE_SEAT_FREE(g_getIn.v, -1)) PED::SET_PED_INTO_VEHICLE(game::me(), g_getIn.v, -1), util::log("garage: no way to its door: put in the seat");
        }
    }
    if (v.valid()) { last = v, fAt = 0; return; }
    if (last.valid()) {  // you just got out
        const Vehicle out = last;
        last = Vehicle{};
        const std::string gid = game::exists(out) ? garages::roomAt(game::coords(out), nullptr) : std::string();
        const Vector3 me = game::coords(game::me());
        if (!gid.empty() && !garages::inRoom(gid, me) && game::dist(me, game::coords(out)) > 4.f && game::dist(me, game::coords(out)) < 60.f) {
            float len, wide;
            bodyOf(game::modelOf(out), &len, &wide);
            const Vector3 p = game::coords(out);
            const float h = game::heading(out);
            for (const auto& o : {std::make_pair(-wide / 2 - 0.65f, 0.3f), std::make_pair(wide / 2 + 0.65f, 0.3f), std::make_pair(-wide / 2 - 0.65f, -1.2f), std::make_pair(wide / 2 + 0.65f, -1.2f), std::make_pair(0.f, len / 2 + 0.7f), std::make_pair(0.f, -len / 2 - 0.7f)}) {
                Vector3 at = game::vec(p.x + std::cos(h) * o.first - std::sin(h) * o.second, p.y + std::sin(h) * o.first + std::cos(h) * o.second, p.z + 0.4f);
                float z = 0.f;
                if (!garages::inRoom(gid, at) || !garages::floorAt(at, &z) || !garages::slotFree(gid, game::vec(at.x, at.y, z), h, 0.6f, 0.6f)) continue;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(at.x, at.y, z + 1.f), FALSE, FALSE, FALSE, -1.0f);
                ENTITY::SET_ENTITY_HEADING(game::me(), h);
                util::log("garage: the game put you %.0f m away when you got out: back beside it", game::dist(me, p));
                break;
            }
        }
    }
    // F (or its button): if the game doesn't do anything about it within a moment, the mod does
    if (g_getIn.until <= 0 && fAt <= 0 && PAD::IS_CONTROL_JUST_PRESSED(0, util::joaat("INPUT_ENTER")) && besideCar(game::coords(game::me())) >= 0) fAt = now + 0.3;
    if (fAt > 0 && now >= fAt) {
        fAt = 0;
        if (!PED::IS_PED_GETTING_INTO_A_VEHICLE(game::me())) enterCar(besideCar(game::coords(game::me())));
    }
}

// Where a delivered car was put: beside you, or out on the road when you were indoors (vehspot.cpp).
std::string besideText(const Vector3& at) {
    const float d = game::dist(at, game::coords(game::me()));
    if (vehicles::lastOnRoad()) return util::fmt("out on the road, %.0f m away", d);
    return d < 16.f ? std::string("beside you") : util::fmt("%.0f m away", d);
}

// Where a delivered boat or aircraft was put (v1.16), as besideText says it for a car.
std::string deliveredText(const Vector3& at, const std::string& place, int kind) {
    if (!place.empty()) return "waiting for you at " + place + " (Go There in the Cars app)";
    const float d = game::dist(at, game::coords(game::me()));
    if (kind == 1) return util::fmt("on the water, %.0f m away", d);
    if (kind >= 2) return d < 25.f ? std::string("beside you") : util::fmt("%.0f m away, out in the open", d);
    return besideText(at);
}
// A spot far from you (a marina, an airfield): the vehicle is made there when you come near (tick), not now.
bool farFromYou(const Vector3& at) { return game::dist(at, game::coords(game::me())) > 250.f; }

// ---- rented out (v1.31) ----
// A road car of yours with papers can go to somebody for one, three or seven days: about 0.9% of its price a day. Who has it picks it up when you
// aren't looking, and it's in nobody's way till then: get in yourself, and the rental is off. Meanwhile it's "kept in" kOut, a garage that doesn't
// exist, so nothing else makes it, marks it on the map or lists it. It comes back in the morning after its last day, to where it was. Sometimes it's
// a day late (that day pays half more), dirty, or bent: then they leave money for part of it, and the rest is yours to do, at a workshop of yours.
// How you hand cars over makes your name with renters: washed ones get you more a day, bent ones less.
// carcare.ini: lent.<name> = day back|money|who|was kept in|days|late; stars = 10 to 50; owed (owed.h).
const std::string kOut = "~out";
constexpr int kMostOut = 3;
struct Lent { int back = -1; int64_t pay = 0; std::string who, was; int days = 1; bool late = false; int mood = 0; };
bool lentOf(const Car& c, Lent* l) {
    const std::vector<std::string> f = util::split(care().get("lent." + c.name), '|');
    if (f.size() < 6) return false;
    *l = {atoi(f[0].c_str()), _atoi64(f[1].c_str()), f[2], f[3], std::max(1, atoi(f[4].c_str())), f[5] == "1", f.size() > 6 ? atoi(f[6].c_str()) : 0};
    return true;
}
void noteLent(const Car& c, const Lent& l) { care().set("lent." + c.name, util::fmt("%d|%lld|%s|%s|%d|%d|%d", l.back, (long long)l.pay, l.who.c_str(), l.was.c_str(), l.days, l.late ? 1 : 0, l.mood)); }
bool isOut(const Car& c) { return c.in == kOut; }
Owed& rentOwed() { static Owed o(care(), saveCare); return o; }
int stars() { return std::clamp(care().geti("stars", 35), 10, 50); }
int64_t rentPerDay(const Car& c) {
    const int64_t v = std::min<int64_t>(4500, worthOf(c.key) * 9 / 1000) * economy::incomePercent() / 100 * (100 + (stars() - 35) * 4 / 3) / 100 * (shines(c) ? 110 : 100) / 100 * (100 - bentMark(c)) / 100;
    return std::max<int64_t>(20, (v + 5) / 10 * 10);
}
int64_t rentFor(const Car& c, int days) { return (rentPerDay(c) * days * (days >= 7 ? 90 : 100) / 100 + 5) / 10 * 10; }  // (a week is a little cheaper, for them)
std::string cantLend(Car& c) {
    if (kindOf(c) != 0) return "Only road cars can be rented out";
    if (c.wrecked) return "It's wrecked: claim it on insurance first";
    if (c.paid <= 0) return "Nobody rents a car without papers";
    if (c.fix) return "Fix what's broken on it first";
    if (c.key == rvKey()) return "That's a home of yours";
    if (career::rests("car." + c.name)) return career::restsText();
    if (c.v.valid() && game::exists(c.v) && same(game::vehicle(), c.v)) return "Get out of it first";
    if (!c.placed && c.in.empty()) return "Park it somewhere first";
    if (std::count_if(g_cars.begin(), g_cars.end(), isOut) >= kMostOut) return "Three cars out at once are enough";
    return std::string();
}
std::string outText(const Car& c) {
    Lent l;
    if (!lentOf(c, &l)) return c.name + " is rented out";
    const int left = l.back - economy::dateNumber();
    return left <= 0 ? c.name + " comes back today" : util::fmt("%s has %s for %d more day%s", l.who.c_str(), c.name.c_str(), left, left == 1 ? "" : "s");
}
std::string lend(int i, int days) {
    Car& c = g_cars[size_t(i)];
    if (isOut(c)) return outText(c);
    if (days != 1 && days != 3 && days != 7) return "Unknown request";
    if (const std::string no = cantLend(c); !no.empty()) return no;
    Lent l;
    std::string job;
    bool she = false;
    tenants::stranger(1 + economy::chance(0x3FFFFFFF), &l.who, &job, &she);
    l.back = economy::dateNumber() + days, l.pay = rentFor(c, days), l.was = c.in, l.days = days;
    l.mood = shines(c) ? 3 : bentMark(c) ? -4 : 0;  // (what they'll say about you when they bring it back)
    noteLent(c, l), saveCare();
    c.in = kOut, save(), phone::touch();
    util::log("garage: %s rented to %s (%s) for %d days, %lld, was in '%s'", c.name.c_str(), l.who.c_str(), job.c_str(), days, (long long)l.pay, l.was.c_str());
    return util::fmt("%s takes it for %s", l.who.c_str(), homes::moneyText(l.pay).c_str());
}
void backHome(Car& c, const Lent& l) {
    care().set("lent." + c.name, "");
    c.in = l.was.empty() || !garages::have(l.was) ? std::string() : l.was;
    if (c.in.empty() && !l.was.empty()) c.placed = false;  // (its garage is sold: Bring It Here fetches it)
    c.noRoom = false, c.tries = 0;
}
std::string callBack(int i) {
    Car& c = g_cars[size_t(i)];
    Lent l;
    if (!isOut(c)) return "It's here";
    lentOf(c, &l), backHome(c, l), saveCare(), save(), phone::touch();
    util::log("garage: %s called back from %s", c.name.c_str(), l.who.c_str());
    return c.name + " is back, and nobody pays";
}
void lentTick(const Vector3& me, const Vehicle& mine) {
    const int today = economy::dateNumber();
    if (today < 0 || !parts::settled()) return;
    rentOwed().look();
    for (size_t i = 0; i < g_cars.size(); ++i) {
        Car& c = g_cars[i];
        Lent l;
        if (!isOut(c) || career::rests("car." + c.name)) continue;  // (a life from nothing: what you had before rests)
        const bool known = lentOf(c, &l), here = c.v.valid() && game::exists(c.v);
        if (!known) { c.in.clear(), g_dirty = true; continue; }  // (an older game was loaded)
        if (here && same(c.v, mine)) {
            backHome(c, l), c.in.clear(), saveCare(), save(), phone::touch();
            util::notify("You take %s yourself: %s rents another one", c.name.c_str(), l.who.c_str());
            return;
        }
        if (here) {  // picked up when you aren't looking
            const float d = game::dist(game::coords(c.v), me);
            if (d > 90.f || (d > 12.f && !ENTITY::IS_ENTITY_ON_SCREEN(c.v))) { jobs::post("garage", [i] { if (i < g_cars.size() && isOut(g_cars[i])) unmake(int(i)); }); return; }
            continue;
        }
        if (l.back - today > l.days + 1) l.back = today + l.days, noteLent(c, l), saveCare();  // (an older game was loaded)
        const int h = CLOCK::GET_CLOCK_HOURS();
        if (today < l.back || (today == l.back && h < 8) || story::on()) continue;
        if (c.placed && l.was.empty() && game::dist(c.at, me) < 60.f) {  // nothing appears in front of you: behind your back, or behind a wall
            const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), look = homes::viewDir();
            const float d = std::max(0.1f, std::hypot(c.at.x - cam.x, c.at.y - cam.y)), ahead = (look.x * (c.at.x - cam.x) + look.y * (c.at.y - cam.y)) / d;
            if (game::dist(c.at, me) < 12.f || (ahead > 0.35f && !homes::solidHit(cam, game::vec(c.at.x, c.at.y, c.at.z + 0.8f), nullptr))) continue;
        }
        const int luck = economy::chance(100), rough = l.days >= 7 ? 2 : 1;
        if (!l.late && luck < 12) {
            l.late = true, l.back = today + 1, l.pay += rentPerDay(c) * 3 / 2, noteLent(c, l), saveCare(), phone::touch();
            util::log("garage: %s comes a day late", c.name.c_str());
            bank::tell("Renter, " + l.who, util::fmt("%s comes back a day late", c.name.c_str()), util::fmt("I need %s one more day, sorry! I'll pay for it, and half a day on top.", c.name.c_str()));
            return;
        }
        const bool bent = luck >= 86 - 6 * rough, dirty = bent || luck < 12 + 22 * rough;
        int64_t pay = l.pay, left = 0;
        std::string how = "It's as you gave it to me";
        if (dirty) care().seti("dirty." + c.name, 1), care().set("washed." + c.name, ""), how = "It could use a wash";
        if (bent) {
            const int percent = std::min(60, bentMark(c) + 6 + economy::chance(16));
            left = (dentCost(c, percent - bentMark(c)) * 6 / 10 + 5) / 10 * 10;
            care().seti("bent." + c.name, percent);
            pay += left, how = util::fmt("There's a dent in it, sorry: %s on top for that", homes::moneyText(left).c_str());
        }
        care().seti("stars", std::clamp(stars() + l.mood, 10, 50));
        care().seti("rentals", care().geti("rentals", 0) + 1), care().set("rented", std::to_string(_atoi64(care().get("rented", "0").c_str()) + pay));
        backHome(c, l);
        rentOwed().add(pay), saveCare(), save(), phone::touch();
        util::log("garage: %s back from %s: %lld, %s, bent %d%%", c.name.c_str(), l.who.c_str(), (long long)pay, dirty ? "dirty" : "clean", bentMark(c));
        rentOwed().pay("rented car", pay, [pay, who = l.who, name = c.name, how](const std::string& where) {
            bank::tell("Renter, " + who, util::fmt("%s is back. %s, %s", name.c_str(), homes::moneyText(pay).c_str(), where.c_str()), util::fmt("%s is back where it was. %s. %s, %s.", name.c_str(), how.c_str(), homes::moneyText(pay).c_str(), where.c_str()));
        });
        return;
    }
}
void bringHere(int i) {
    jobs::post("Bringing your car", [i] {
        if (i < 0 || i >= int(g_cars.size())) return;
        if (g_cars[size_t(i)].wrecked) return util::notify("%s is wrecked: claim it on insurance in the Cars app", g_cars[size_t(i)].name.c_str());
        if (isOut(g_cars[size_t(i)])) return util::notify("%s", outText(g_cars[size_t(i)]).c_str());
        if (g_cars[size_t(i)].v.valid() && same(game::vehicle(), g_cars[size_t(i)].v)) return util::notify("You're in it");
        unmake(i);  // first: the search keeps clear of the vehicles around you, and this one isn't staying where it is
        Vector3 at; float hd;
        std::string place, why;
        if (!deliverSpot(g_cars[size_t(i)].key, false, &at, &hd, &place, &why)) return util::notify("%s", why.c_str());
        if (!make(i, at, hd)) return util::notify("Couldn't bring %s", g_cars[size_t(i)].name.c_str());
        Car& c = g_cars[size_t(i)];
        c.placed = true, c.at = at, c.heading = hd, c.in.clear(), g_dirty = true;
        const std::string where = deliveredText(at, place, kindOf(c));
        util::notify("%s is %s", c.name.c_str(), where == "beside you" ? "here" : where.c_str());
    });
}

void claim(int i) {
    jobs::post("Insurance claim", [i] {
        if (i < 0 || i >= int(g_cars.size())) return;
        if (!g_cars[size_t(i)].wrecked) return util::notify("%s isn't wrecked", g_cars[size_t(i)].name.c_str());
        if (g_cars[size_t(i)].v.valid() && game::exists(g_cars[size_t(i)].v) && same(game::vehicle(), g_cars[size_t(i)].v))
            return util::notify("Get out of the wreck first");
        Vector3 at; float hd;
        std::string place, why;
        if (!deliverSpot(g_cars[size_t(i)].key, true, &at, &hd, &place, &why)) return util::notify("%s", why.c_str());
        const int64_t fee = claimFee(g_cars[size_t(i)]);
        std::string how;
        if (!homes::charge(fee, &how)) return util::notify("Can't claim: %s", how.c_str());
        unmake(i);  // the wreck goes
        if (!farFromYou(at) && !make(i, at, hd)) { homes::refundBank(fee); return util::notify("%s couldn't be delivered: refunded", g_cars[size_t(i)].name.c_str()); }
        Car& c = g_cars[size_t(i)];
        c.wrecked = false, c.placed = true, c.at = at, c.heading = hd, c.in.clear();
        clearCare(c.name), saveCare();
        save();
        util::notify("Insurance paid out: %s is %s, repaired (%s, %s)", c.name.c_str(), deliveredText(at, place, kindOf(c)).c_str(), homes::moneyText(fee).c_str(), how.c_str());
        ui::refresh();
    });
}

void buyPapers(int i) {
    jobs::post("Papers", [i] {
        if (i < 0 || i >= int(g_cars.size())) return;
        const int64_t fee = papersFee(g_cars[size_t(i)]);
        const std::string name = g_cars[size_t(i)].name;
        if (fee <= 0) return util::notify(g_cars[size_t(i)].paid > 0 ? "%s has papers already" : "Nobody writes papers for %s", name.c_str());
        std::string how;
        if (!homes::charge(fee, &how)) return util::notify("Can't get papers: %s", how.c_str());
        Car& c = g_cars[size_t(i)];
        c.paid = fee;
        if (c.v.valid() && game::exists(c.v)) giveTitle(c.v);
        save();
        util::log("garage: papers for %s: %lld", name.c_str(), (long long)fee);
        util::notify("%s has papers now: it's legally yours (%s, %s)", name.c_str(), homes::moneyText(fee).c_str(), how.c_str());
        ui::refresh();
    });
}
void sell(int i) {
    jobs::post("Selling a car", [i] {
        if (i < 0 || i >= int(g_cars.size())) return;
        Car& c = g_cars[size_t(i)];
        if (c.wrecked) return util::notify("%s is wrecked: claim it on insurance first", c.name.c_str());
        if (isOut(c)) return util::notify("%s", outText(c).c_str());
        if (career::rests("car." + c.name)) return util::notify("%s", career::restsText().c_str());
        if (c.v.valid() && game::exists(c.v) && same(game::vehicle(), c.v)) return util::notify("Get out of %s first", c.name.c_str());
        const int64_t back = sellsFor(c);
        const std::string name = c.name;
        const bool flipped = c.flip > 0 && !c.fix;  // a project car, done
        unmake(i);
        if (c.v.valid() && game::exists(c.v)) return util::notify("Couldn't take %s away: try again", name.c_str());
        if (c.blip) engine::blips::remove(c.blip);
        g_cars.erase(g_cars.begin() + i);
        clearCare(name), saveCare();
        if (g_cur >= int(g_cars.size())) g_cur = -1;
        modshop::forget();
        save();
        const std::string where = homes::payBack(back);
        util::log("garage: sold %s for %lld", name.c_str(), (long long)back);
        if (flipped) career::did("flip");
        util::notify("Sold %s: %s back %s", name.c_str(), homes::moneyText(back).c_str(), where.c_str());
        ui::refresh();
    });
}

void saveCurrent(const std::string& typed) {
    const Vehicle v = game::vehicle();
    if (!v.valid()) return util::notify("Get in the car first");
    const int known = indexOf(v);
    Car c = known >= 0 ? g_cars[size_t(known)] : Car{};
    c.key = game::modelOf(v);
    c.items = myshop::parts(v);
    c.v = v;
    if (!util::trim(typed).empty()) c.name = freshName(util::trim(typed), known);
    if (c.name.empty()) c.name = freshName(modelName(c.key));
    papers(c, v);
    c.placed = false;  // you're in it: it gets its spot when you leave it
    if (known >= 0) g_cars[size_t(known)] = c;
    else g_cars.push_back(c);
    // keep it: a street car would otherwise be cleared away by the game once you walk off. Your own personal car is the game's.
    if (ENTITY::GET_ENTITY_POPULATION_TYPE(v) != 8u) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
    save();
    util::log("garage: saved %s (%016llX), %zu parts", c.name.c_str(), (unsigned long long)c.key, c.items.size());
    util::notify(known >= 0 ? "%s updated: %zu parts" : "%s is in your garage (%zu parts)", c.name.c_str(), c.items.size());
    ui::refresh();
}

void buy(const models::Model& m, const Project* pr = nullptr, const std::string& won = std::string()) {  // pr: that project car; won: under the hammer (auction.cpp)
    const int64_t price = pr ? pr->ask : priceOf(m);
    const int fix = pr ? pr->fix : 0;
    const int64_t flip = pr ? pr->sells : 0;
    if (price <= 0) return util::notify("%s isn't for sale", modelName(m).c_str());  // police, military, trailers, trains
    const uint64_t key = m.key;
    const std::string name = modelName(m);
    jobs::post("Buying a car", [key, name, price, fix, flip, won, raw = util::lower(m.name)] {
        if (!won.empty() && !auction::waiting(won)) return;  // (pressed twice while the first one was still on its way)
        Vector3 at; float hd;
        std::string place, why;
        if (!deliverSpot(key, true, &at, &hd, &place, &why)) return util::notify("Can't deliver %s: %s", name.c_str(), why.c_str());
        std::string how;
        if (!homes::charge(price, &how)) return util::notify("Can't buy %s: %s", name.c_str(), how.c_str());
        Car c;
        c.name = freshName(name), c.key = key, c.paid = price, c.placed = true, c.at = at, c.heading = hd, c.fix = fix, c.flip = flip;
        g_cars.push_back(c);
        const int i = int(g_cars.size()) - 1;
        if (!farFromYou(at)) {  // far away (a marina, an airfield): made when you come near, with its factory look then
            if (!make(i, at, hd)) { homes::refundBank(price); g_cars.pop_back(); return util::notify("%s couldn't be delivered: refunded", name.c_str()); }
            g_cars[size_t(i)].items = myshop::parts(g_cars[size_t(i)].v);  // its factory parts are its look
        }
        if (flip) career::did("wreck"), economy::noteFlip("car." + raw), util::log("garage: project car %s: %d broken, %lld when it's done", name.c_str(), fix, (long long)flip);
        save();
        if (!won.empty()) auction::carDelivered(won);
        util::notify("Bought %s for %s (%s): it's %s", name.c_str(), homes::moneyText(price).c_str(), how.c_str(), deliveredText(at, place, kindOf(g_cars[size_t(i)])).c_str());
        ui::refresh();
    });
}

std::string photoOf(uint64_t key) { return util::fmt("phone\\cars\\%016llx.jpg", (unsigned long long)key); }
std::string whereText(const Car& c) {
    if (c.wrecked) return "Wrecked: claim it on insurance";
    if (c.v.valid() && game::exists(c.v) && same(game::vehicle(), c.v)) return "You're in it";
    if (isOut(c)) return "Rented out";
    if (!c.in.empty()) return "In " + garages::labelOf(c.in);
    if (!c.placed) return "Out somewhere";
    const Vector3 me = game::coords(game::me());
    const float dx = c.at.x - me.x, dy = c.at.y - me.y, d = std::hypot(dx, dy);
    static const char* kDir[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    const float ang = std::atan2(dx, dy) * 57.2958f;  // 0 = north (+y), 90 = east (+x)
    const int k = int(std::floor((ang < 0 ? ang + 360.f : ang) / 45.f + 0.5f)) % 8;
    if (d < 30.f) return "Right here";
    return d < 1000.f ? util::fmt("%.0f m %s", d, kDir[k]) : util::fmt("%.1f km %s", d / 1000.f, kDir[k]);
}

}  // namespace
bool isYours(const Vehicle& v) { return indexOf(v) >= 0; }
// auction.cpp (v1.31): a good car under the hammer. ID: its model's number, as the phone writes it
namespace { const models::Model* lotOf(const std::string& id) {
    const uint64_t key = _strtoui64(id.c_str(), nullptr, 16);
    for (const models::Model& m : models::list(models::VEHICLES)) if (m.key == key) return &m;
    return nullptr;
} }
int64_t lotValue(const std::string& id) { const models::Model* m = lotOf(id); return m ? std::max<int64_t>(0, priceOf(*m)) : 0; }
bool lotCar(int roll, std::string* id, std::string* name) {
    std::vector<const models::Model*> can, pay;
    for (const models::Model& m : models::list(models::VEHICLES)) {
        if ((m.category != "Super" && m.category != "Sports" && m.category != "Sports Classics" && m.category != "Muscle") || !m.setup.empty() || m.state < 0 || priceOf(m) < 25000) continue;
        can.push_back(&m);
        if (homes::cantAfford(priceOf(m) * 85 / 100).empty()) pay.push_back(&m);
    }
    const auto& l = pay.empty() ? can : pay;
    if (l.empty()) return false;
    const models::Model& m = *l[size_t(roll) % l.size()];
    return *id = util::fmt("%016llx", (unsigned long long)m.key), *name = modelName(m), true;
}
void buyAt(const std::string& id, int64_t price) {
    if (const models::Model* m = lotOf(id)) { const Project won{m, 0, price, 0}; buy(*m, &won, id); }
}

int buildMenu() {
    g_main = ui::create("Garage", "garage");
    g_car = ui::create("Car", "garage");
    g_dealer = ui::create("Car Dealer", "garage");
    g_dealerCat = ui::create("Car Dealer", "garage");

    ui::get(g_main).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        const Vehicle v = game::vehicle();
        if (v.valid()) {
            const int known = indexOf(v);
            if (known >= 0) {
                m.action("Update This Car", "Saves the parts on it now (after the Mod Shop).", [] { saveCurrent(std::string()); });
            } else {
                m.action("Save This Car", "Into your garage with its paint and parts: it stays where you leave it, and you can call it any time.",
                         [] { ui::textInput("Name it:", modelName(game::modelOf(game::vehicle())), [](const std::string& s) { saveCurrent(s); }); });
            }
        }
        m.toggle("Cars Stay Where You Leave Them", &g_stay, "A saved car you got out of is back in the same spot when you return.");
        m.link("Car Dealer", g_dealer, "Buy any car, bike, boat or aircraft, delivered beside you.");
        if (g_cars.empty()) m.info("No Cars Saved", "Get in a car and choose Save This Car, or buy one.");
        for (size_t i = 0; i < g_cars.size(); ++i) {
            const int ci = int(i);
            m.link(g_cars[i].name, g_car, modelName(g_cars[i].key), [ci] { g_cur = ci; }).val([ci] {
                return ci < int(g_cars.size()) ? whereText(g_cars[size_t(ci)]) : std::string();
            }).photo(photoOf(g_cars[i].key));
        }
    };

    ui::get(g_car).rebuild = [](ui::Menu& m) {
        if (g_cur < 0 || g_cur >= int(g_cars.size())) { m.info("Gone", "This car was removed."); return; }
        const int ci = g_cur;
        const Car& c = g_cars[size_t(ci)];
        if (isOut(c)) { m.info(c.name, outText(c)); return; }  // (the Cars app calls it back)
        m.info(c.name, modelName(c.key), [ci] { return ci < int(g_cars.size()) ? whereText(g_cars[size_t(ci)]) : std::string(); }).photo(photoOf(c.key));
        m.action("Bring It Here", "Right next to you, with its paint and parts.", [ci] { bringHere(ci); });
        if (c.placed)
            m.action("Take Me To It", "Free fast travel to where it's parked.", [ci] {
                if (ci >= int(g_cars.size())) return;
                if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
                const Car& cc = g_cars[size_t(ci)];
                const float s = std::sin(cc.heading), co = std::cos(cc.heading);  // beside its door: 2.2 m to its left
                teleport::Request r;
                r.to = game::vec(cc.at.x - co * 2.2f, cc.at.y - s * 2.2f, cc.at.z + 0.5f);
                r.heading = true, r.headingRad = cc.heading, r.label = cc.name;
                teleport::go(r);
            });
        m.action("Rename", "Give it a name.", [ci] {
            ui::textInput("Name it:", g_cars[size_t(ci)].name, [ci](const std::string& s) {
                if (ci < int(g_cars.size()) && !util::trim(s).empty()) { g_cars[size_t(ci)].name = util::trim(s); save(); ui::refresh(); }
            });
        });
        if (c.paid > 0)
            m.action(util::fmt("Sell It (%s)", homes::moneyText(sellsFor(c)).c_str()), "60% of what you paid, into BuckMe. It's taken away.", [ci] {
                jobs::post("Selling a car", [ci] {
                    if (ci >= int(g_cars.size())) return;
                    if (g_cars[size_t(ci)].v.valid() && same(game::vehicle(), g_cars[size_t(ci)].v)) return util::notify("Get out of it first");
                    const int64_t back = sellsFor(g_cars[size_t(ci)]);
                    const std::string name = g_cars[size_t(ci)].name;
                    unmake(ci);
                    g_cars.erase(g_cars.begin() + ci);
                    const std::string where = homes::payBack(back);
                    save();
                    util::notify("Sold %s: %s back %s", name.c_str(), homes::moneyText(back).c_str(), where.c_str());
                    ui::pop();
                });
            });
        m.action("Remove From Garage", "Forget this car. A copy Kerosene made is taken away; a car you saved off the street stays as it is.", [ci] {
            jobs::post("Removing a car", [ci] {
                if (ci >= int(g_cars.size())) return;
                const std::string name = g_cars[size_t(ci)].name;
                unmake(ci);
                g_cars.erase(g_cars.begin() + ci);
                save();
                util::notify("%s removed from your garage", name.c_str());
                ui::pop();
            });
        });
    };

    ui::get(g_dealer).rebuild = [](ui::Menu& m) {
        auto& cats = models::categories(models::VEHICLES);
        for (size_t c = 0; c < cats.size(); ++c) {
            if (!bandOf(cats[c].name)) continue;
            const Band* b = bandOf(cats[c].name);
            const int ci = int(c);
            m.link(cats[c].name, g_dealerCat, util::fmt("%s to %s.", homes::moneyText(b->lo).c_str(), homes::moneyText(b->hi).c_str()),
                   [ci] { g_curCat = ci; ui::get(g_dealerCat).filter.clear(); });
        }
    };
    ui::get(g_dealerCat).rebuild = [](ui::Menu& m) {
        auto& cats = models::categories(models::VEHICLES);
        if (g_curCat < 0 || g_curCat >= int(cats.size())) return;
        auto& all = models::list(models::VEHICLES);
        const std::string f = util::lower(ui::get(g_dealerCat).filter);
        std::vector<uint64_t> seen;
        for (int i : cats[size_t(g_curCat)].items) {
            const models::Model& md = all[size_t(i)];
            if (!md.setup.empty() || md.state < 0 || priceOf(md) <= 0 || std::find(seen.begin(), seen.end(), md.key) != seen.end()) continue;  // 0: not for sale
            const std::string pretty = modelName(md);
            if (!f.empty() && util::lower(pretty).find(f) == std::string::npos) continue;
            seen.push_back(md.key);
            const int64_t price = priceOf(md);
            const int mi = i;
            m.action(pretty, util::fmt("Buy for %s: delivered beside you and kept in your garage.", homes::moneyText(price).c_str()),
                     [mi] { buy(models::list(models::VEHICLES)[size_t(mi)]); })
                .val([price] { return homes::moneyText(price); }).photo(photoOf(md.key));
        }
    };
    // Phone (2026-12-15): the Cars app. The dealer, then your own cars with their photos.
    g_phone = ui::create("Cars", "garage");
    ui::get(g_phone).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        m.link("Car Dealer", g_dealer, "Buy any car, bike, boat or aircraft, delivered beside you.");
        if (g_cars.empty()) m.info("No Cars Yet", "Buy one from the dealer, or save the one you're in (Garage).");
        for (size_t i = 0; i < g_cars.size(); ++i) {
            const int ci = int(i);
            m.link(g_cars[i].name, g_car, modelName(g_cars[i].key), [ci] { g_cur = ci; }).val([ci] {
                return ci < int(g_cars.size()) ? whereText(g_cars[size_t(ci)]) : std::string();
            }).photo(photoOf(g_cars[i].key));
        }
    };
    return g_main;
}

// Map markers: the game's own look for your car (style and icon tried in the lab's blip grid).
void updateBlips(const Vehicle& mine) {
    if (!engine::blips::available()) return;
    for (Car& c : g_cars) {
        const bool inWorld = c.v.valid() && game::exists(c.v);
        const bool want = c.placed && c.in.empty() && !c.wrecked && !(inWorld && same(c.v, mine));
        if (c.blip && !engine::blips::exists(c.blip)) c.blip = 0;
        if (!want) { if (c.blip) engine::blips::remove(c.blip); continue; }
        const Vector3 at = inWorld ? game::coords(c.v) : c.at;
        if (!c.blip) {
            c.blip = engine::blips::addAt(toVec3(at), util::joaat("blip_style_personal_vehicle"));
            if (c.blip) engine::blips::setIcon(c.blip, util::joaat("blip_car"));
            labels::nameBlip(c.blip, "car_" + c.name, c.name);  // two of the same car share one label
        } else {
            engine::blips::moveTo(c.blip, toVec3(at));
        }
    }
}

// UI fiber. Every 1.5 s: remember where saved cars were left; take far ones out of the world; bring back near ones.
// The workshop's work on the car you drive, every frame (v1.21): power and braking last only as long as they're asked for.
// How far a pedal is down, 0 to 1: by the player's own bindings, else the usual key (by its place on the keyboard: Z on a
// French one) or trigger.
float pedal(bool gas) {
    const float said = PAD::GET_CONTROL_NORMAL(0, util::joaat(gas ? "INPUT_VEH_ACCELERATE" : "INPUT_VEH_BRAKE"));
    util::Pad pad{};
    const float trigger = util::padState(&pad) ? float(gas ? pad.rightTrigger : pad.leftTrigger) / 255.f : 0.f;
    const UINT vk = MapVirtualKeyW(gas ? 0x11 : 0x1F, MAPVK_VSC_TO_VK);
    const float key = vk && (GetAsyncKeyState(int(vk)) & 0x8000) ? 1.f : 0.f;
    return std::clamp(std::max({said, trigger > 0.25f ? trigger : 0.f, key}), 0.f, 1.f);
}
void tuneFrame(double now) {
    static Vehicle s_car;
    static int s_at = -1, s_ms = -1;
    static double s_look = 0;
    const Vehicle v = game::vehicle();
    if (!v.valid() || !g_loaded) { s_at = -1, s_ms = -1, s_look = 0, s_car = Vehicle{}; return; }
    if (now >= s_look || !same(v, s_car)) {
        const bool fresh = !same(v, s_car);
        s_look = now + 2.0, s_car = v, s_at = -1;
        for (size_t i = 0; i < g_cars.size(); ++i)
            if (tuned(g_cars[i]) && g_cars[i].v.valid() && same(g_cars[i].v, v)) s_at = int(i);
        if (s_at >= 0) {
            const Car& c = g_cars[size_t(s_at)];
            static int s_top = -1;
            if (fresh) s_top = -1;
            if (c.tune[0] && s_top != c.tune[0]) {
                const float top[] = {0.f, 5.f, 10.f, 18.f};
                VEHICLE::MODIFY_VEHICLE_TOP_SPEED(v, top[c.tune[0]]), s_top = c.tune[0];
                util::log("garage: workshop: %s: engine %d, brakes %d, tires %d, body %d", c.name.c_str(), c.tune[0], c.tune[1], c.tune[2], c.tune[3]);
            }
            if (c.tune[2]) VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, FALSE);
            if (c.tune[3]) VEHICLE::SET_VEHICLE_STRONG(v, TRUE), VEHICLE::SET_VEHICLE_WHEELS_CAN_BREAK(v, FALSE);
        }
    }
    if (s_at < 0 || s_at >= int(g_cars.size()) || !same(g_cars[size_t(s_at)].v, v)) { s_ms = -1; return; }
    const Car& c = g_cars[size_t(s_at)];
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != game::me() || teleport::busy()) { s_ms = -1; return; }
    const float push[] = {0.f, 1.f, 2.f, 3.5f}, top[] = {0.f, 0.05f, 0.10f, 0.18f}, brake[] = {1.f, 1.3f, 1.6f, 2.f};
    const int ms = MISC::GET_GAME_TIMER(), step = s_ms < 0 ? 0 : ms - s_ms;
    s_ms = ms;
    if ((!c.tune[0] && !c.tune[1]) || step <= 0 || step > 250) return;
    if (ENTITY::IS_ENTITY_IN_AIR(v) || ENTITY::IS_ENTITY_IN_WATER(v)) return;
    const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, FALSE);  // GET_ENTITY_SPEED_VECTOR, in the world
    const Vector3 fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const float ground = std::sqrt(vel.x * vel.x + vel.y * vel.y), dt = std::min(0.1f, float(step) / 1000.f);
    if (vel.x * fwd.x + vel.y * fwd.y < 1.f || ground < 1.f) return;  // at a stand or rolling back the same key reverses
    const float gas = pedal(true), stop = pedal(false);
    if (c.tune[0] && gas > 0.1f && stop < 0.1f && VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v)) {
        // More pull where the car is heading, less of it the nearer its (raised) top speed. (The game's own call for more power,
        // SET_VEHICLE_CHEAT_POWER_INCREASE, does nothing here: measured on a runway, 2026-12-24.)
        const float most = std::max(20.f, VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(v)) * (1.f + top[c.tune[0]]), left = 1.f - ground / most;
        const float along = (vel.x * fwd.x + vel.y * fwd.y) / ground;  // sliding sideways: no push
        if (left > 0 && along > 0.85f) {
            const float more = push[c.tune[0]] * gas * std::min(1.f, left * 2.f) * dt;
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x + fwd.x * more, vel.y + fwd.y * more, vel.z + fwd.z * more));
        }
        return;
    }
    if (!c.tune[1] || stop < 0.25f) return;
    const float keep = std::max(0.f, ground - (brake[c.tune[1]] - 1.f) * 8.f * dt) / ground;
    ENTITY::SET_ENTITY_VELOCITY(v, game::vec(vel.x * keep, vel.y * keep, vel.z));
}
// Worker fiber: another car of yours stands where this one should be by now (it was rented out, and you put one there): a bit up or down the
// road then. 1: there's room, 0: none, -1: the ground isn't there yet.
int apart(int i, Vector3* at, float hd) {
    if (i < 0 || i >= int(g_cars.size())) return -1;
    if (kindOf(g_cars[size_t(i)]) != 0) return 1;  // (boats and aircraft: as before, at their place)
    float len0, wide0;
    bodyOf(g_cars[size_t(i)].key, &len0, &wide0);
    // One in the other, not just beside it: two cars parked close together stay as you left them
    const auto inside = [&](const Vector3& p, const Vector3& q, float h2, uint64_t key) {
        float l2, w2;
        bodyOf(key, &l2, &w2);
        const float dx = q.x - p.x, dy = q.y - p.y, al = std::fabs(-std::sin(hd) * dx + std::cos(hd) * dy), si = std::fabs(std::cos(hd) * dx + std::sin(hd) * dy);
        const float c = std::fabs(std::cos(h2 - hd)), s = std::fabs(std::sin(h2 - hd));
        return std::fabs(q.z - p.z) < 2.5f && al < (len0 + l2 * c + w2 * s) / 2 - 0.4f && si < (wide0 + w2 * c + l2 * s) / 2 - 0.4f;
    };
    const auto taken = [&](const Vector3& p) {
        for (int k = 0; k < int(g_cars.size()); ++k) {
            const Car& o = g_cars[size_t(k)];
            if (k == i || isOut(o) || !o.in.empty()) continue;
            const bool there = o.v.valid() && game::exists(o.v);
            if ((there || (o.placed && k < i)) && inside(p, there ? game::coords(o.v) : o.at, there ? game::heading(o.v) : o.heading, o.key)) return true;
        }
        return false;
    };
    if (!taken(*at)) return 1;
    Vector3 floor;
    if (!homes::groundHit(game::vec(at->x, at->y, at->z + 1.2f), game::vec(at->x, at->y, at->z - 2.5f), &floor)) return -1;
    const float up = at->z - floor.z, len = vehicles::lengthOf(g_cars[size_t(i)].key) + 1.5f;
    for (const int n : {1, -1, 2, -2, 3, -3}) {
        const Vector3 p = game::vec(at->x - std::sin(hd) * len * n, at->y + std::cos(hd) * len * n, at->z);
        Vector3 z;
        if (taken(p) || homes::solidHit(game::vec(at->x, at->y, at->z + 1.6f), game::vec(p.x - std::sin(hd) * (n > 0 ? 2.5f : -2.5f), p.y + std::cos(hd) * (n > 0 ? 2.5f : -2.5f), at->z + 1.6f), nullptr)) continue;
        if (!homes::groundHit(game::vec(p.x, p.y, p.z + 1.8f), game::vec(p.x, p.y, p.z - 2.5f), &z)) continue;
        bool other = false;
        for (const Vehicle& o : game::nearbyVehicles(150.f, 60)) if (game::exists(o) && game::dist(game::coords(o), p) < 4.5f) { other = true; break; }
        if (other) continue;
        util::log("garage: %s: another one of yours stands there: %.0f m along", g_cars[size_t(i)].name.c_str(), std::fabs(len * n));
        return *at = game::vec(p.x, p.y, z.z + up), 1;
    }
    return 0;
}
void tick(double now) {
    if (!config::part(config::CarsPart)) return;
    tuneFrame(now), inOutFrame(now);
    myPrices();
    if (const Vehicle v = game::vehicle(); v.valid())
        for (Car& c : g_cars) if (c.held && same(c.v, v)) hold(c, false);  // (v1.30) you got in: it can go
    static double next = 0;
    if (now < next) return;
    next = now + 1.5;
    if (!g_loaded) load();
    if (g_dirty && now >= g_saveAt) { save(); g_saveAt = now + 10.0; }
    if (g_cars.empty() || !game::exists(game::me())) return;
    const Vehicle mine = game::vehicle();
    updateBlips(mine);
    if (jobs::busy()) return;
    leftInside(mine);
    const Vector3 me = game::coords(game::me());
    lentTick(me, mine);
    for (size_t i = 0; i < g_cars.size(); ++i) {
        Car& c = g_cars[i];
        if (c.v.valid() && !game::exists(c.v)) c.v = Vehicle{};  // the game took it away: it comes back at its spot
        if (c.v.valid() && !c.wrecked && wreckedNow(c)) {
            c.wrecked = true, c.in.clear(), g_dirty = true, g_saveAt = 0;
            util::log("garage: %s wrecked", c.name.c_str());
            util::notify("%s is wrecked. Claim it on insurance in the Cars app (%s)", c.name.c_str(), homes::moneyText(claimFee(c)).c_str());
        }
        if (c.v.valid()) {
            if (isOut(c)) continue;  // (lentTick)
            if (same(c.v, mine)) {  // you drive it: a boat lets go of its anchor
                static double s_look = 0;
                if (c.paid > 0 && util::now() >= s_look) {  // a tracker keeps the mod shops from serving it (#15)
                    s_look = util::now() + 5.0;
                    if (vtrackers::look(c.v).item) vtrackers::watch(c.v, true, c.name);
                }
                // What the game's own mod shops put on it is kept too. Read on the move only: standing in a shop it may wear
                // something you're just looking at.
                static double s_parts = 0;
                if (util::now() >= s_parts && ENTITY::GET_ENTITY_SPEED(c.v) > 4.f) s_parts = util::now() + 10.0, keepParts(c);
                c.driven = true;
                // Done up somewhere else (a repair shop, a car wash): nothing of the renter's is left on it
                if (bentMark(c) && dented(c.v) < 2) care().set("bent." + c.name, ""), saveCare();
                // Where it stays if you're gone the next moment: Go There from the driver's seat leaves it on the street, and
                // the game may take it away before it was ever seen standing (it came back at its last parking spot).
                const Vector3 p = game::coords(c.v);
                if (!c.in.empty()) {  // (v1.30) out of the garage it was kept in, or still in there
                    if (garages::inRoom(c.in, p)) continue;
                    util::log("garage: %s driven out of %s", c.name.c_str(), c.in.c_str());
                    c.in.clear(), c.noRoom = false, g_dirty = true, g_saveAt = 0, phone::touch();
                }
                if (!ENTITY::IS_ENTITY_IN_AIR(c.v) && (!c.placed || game::dist(p, c.at) > 1.0f))
                    c.placed = true, c.at = p, c.heading = game::heading(c.v), g_dirty = true;
                if (c.paid > 0 && stolen(c.v)) {
                    giveTitle(c.v);
                    util::log("garage: %s was marked stolen: it's yours, mark %s", c.name.c_str(), stolen(c.v) ? "still there" : "taken off");
                }
                if (c.anchored) VEHICLE::SET_BOAT_ANCHOR(c.v, FALSE), c.anchored = false;
                continue;
            }
            if (c.driven && !mine.valid()) {  // you got out of it
                c.driven = false, keepParts(c);
                if (!care().get("dirty." + c.name).empty()) care().set("dirty." + c.name, ""), saveCare();  // (from now on the dirt is its own: a car wash counts too)
            }
            const Vector3 p = game::coords(c.v);
            if (!c.in.empty()) {  // standing in its garage: gone with the distance, back when you come
                if (game::dist(p, me) > 110.f) { const int ci = int(i); jobs::post("garage", [ci] { unmake(ci); }); return; }
                continue;
            }
            if (!c.anchored && kindOf(c) == 1 && ENTITY::GET_ENTITY_SPEED(c.v) < 0.5f && ENTITY::IS_ENTITY_IN_WATER(c.v) &&
                VEHICLE::IS_VEHICLE_SEAT_FREE(c.v, -1)) {
                VEHICLE::SET_BOAT_ANCHOR(c.v, TRUE), c.anchored = true;  // left on the water: it stays (it drifted off before)
                util::log("garage: %s at anchor", c.name.c_str());
            }
            if (ENTITY::GET_ENTITY_SPEED(c.v) < 0.5f && (!c.placed || game::dist(p, c.at) > 1.0f)) {
                c.placed = true, c.at = p, c.heading = game::heading(c.v), g_dirty = true;
            }
            if (g_stay && game::dist(p, me) > 350.f && game::spawnedByKerosene(c.v)) {
                const int ci = int(i);
                jobs::post("garage", [ci] { unmake(ci); });
                return;
            }
        } else if (!c.in.empty()) {
            if (standKept(int(i), me)) return;  // one a tick
        } else if (g_stay && c.placed && !c.wrecked && parts::settled() && game::dist(c.at, me) < 150.f) {
            const int ci = int(i);
            const Vector3 at = c.at;
            const float hd = c.heading;
            if (now < c.later) continue;
            jobs::post("garage", [ci, at, hd] {
                Vector3 to = at;
                if (const int room = apart(ci, &to, hd); room > 0) make(ci, to, hd);
                else if (room < 0) { if (ci < int(g_cars.size())) g_cars[size_t(ci)].later = util::now() + 5; }
                else g_cars[size_t(ci)].placed = false, g_dirty = true, util::notify("There's no room where %s stood: Bring It Here fetches it", g_cars[size_t(ci)].name.c_str());
            });
            return;  // one a tick
        }
    }
}

void goTo(int i);  // below: Go There

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "title") {  // what the game makes of the car you're in (or were in last): title | title give | title hot
        const Vehicle v = game::vehicle();
        if (!v.valid()) return "get in a car";
        if (arg == "give") giveTitle(v);
        if (arg == "hot") VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, FALSE), VEHICLE::SET_VEHICLE_IS_STOLEN(v, TRUE);
        const int i = indexOf(v);
        return util::fmt("%s: tracker %08X, stolen %d, operating stolen %d, population type %u, yours %s, paid %lld", modelName(game::modelOf(v)).c_str(), vtrackers::look(v).item, stolen(v) ? 1 : 0,
                         vh::invoke<BOOL>(0xEC62D94C3159124Cull, game::me()) ? 1 : 0, uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(v)),
                         i >= 0 ? "yes" : "no", i >= 0 ? (long long)g_cars[size_t(i)].paid : 0LL);
    }
    if (!g_loaded) load();
    if (sub == "list") {
        std::string out;
        for (size_t i = 0; i < g_cars.size(); ++i)
            out += util::fmt("[%zu] %s %s parts %zu placed %d at %.0f,%.0f in world %d; ", i, g_cars[i].name.c_str(), modelName(g_cars[i].key).c_str(),
                             g_cars[i].items.size(), g_cars[i].placed ? 1 : 0, g_cars[i].at.x, g_cars[i].at.y, g_cars[i].v.valid() && game::exists(g_cars[i].v) ? 1 : 0);
        return out.empty() ? "empty" : out;
    }
    if (sub == "save") { saveCurrent(arg); return "saving"; }
    if (sub == "skew") {  // skew N A|B (tests, issue #10): one word of car N's kept handle changed, as some setups hand it back
        int i = 0;
        char w = 'b';
        sscanf(arg.c_str(), "%d %c", &i, &w);
        if (i < 0 || i >= int(g_cars.size()) || !g_cars[size_t(i)].v.valid()) return "no such car in the world";
        Vehicle& v = g_cars[size_t(i)].v;
        if (w == 'p') {  // the same car's handle as the vehicle pool gives it (a second valid handle, when it differs)
            const Vector3 at = game::coords(v);
            for (const Vehicle& o : game::nearbyVehicles(8.f, 20))
                if (game::exists(o) && game::modelOf(o) == game::modelOf(v) && game::dist(game::coords(o), at) < 0.25f) { v = o; break; }
        } else {
            (w == 'a' ? v.a : v.b) ^= 0x100000000ull;
        }
        const Vehicle in = game::vehicle();
        return util::fmt("car %d word %c changed: exists %d, the same as the car you're in %d, == %d (kept %016llX %016llX, in %016llX %016llX)", i, w,
                         game::exists(v) ? 1 : 0, same(v, in) ? 1 : 0, v == in ? 1 : 0, (unsigned long long)v.a, (unsigned long long)v.b,
                         (unsigned long long)in.a, (unsigned long long)in.b);
    }
    if (sub == "regmark") {  // the car you're in gets the mark the game puts on a registered one (tests, issue #20)
        const Vehicle v = game::vehicle();
        if (!v.valid()) return "not in a car";
        DECORATOR::DECOR_SET_BOOL(v, kRegistered, TRUE);
        return registered(v) ? "marked as registered" : "the mark didn't take";
    }
    if (sub == "faceto") {  // faceto X Y: the car you're in turned to that point, the camera behind it (tests)
        float x = 0, y = 0;
        const Vehicle v = game::vehicle();
        if (sscanf(arg.c_str(), "%f %f", &x, &y) != 2 || !v.valid()) return "faceto X Y, in a car";
        const Vector3 at = game::coords(v);
        ENTITY::SET_ENTITY_HEADING(v, std::atan2(-(x - at.x), y - at.y));
        jobs::post("look ahead", [] { WAIT(300); vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.1f); });
        return "facing it";
    }
    if (sub == "getin") {
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        PED::SET_PED_INTO_VEHICLE(game::me(), g_cars[size_t(i)].v, -1);
        return "in";
    }
    if (sub == "steal") {  // steal [R]: into the nearest car off the street within R m (60), as a player taking one (tests, issue #10)
        const float r = arg.empty() ? 60.f : float(atof(arg.c_str()));
        const Vector3 me = game::coords(game::me());
        Vehicle best{};
        float bd = r;
        for (const Vehicle& o : game::nearbyVehicles(r, 60)) {
            if (!game::exists(o) || indexOf(o) >= 0 || game::spawnedByKerosene(o) || ENTITY::IS_ENTITY_DEAD(o) || vehicles::kindOf(game::modelOf(o)) != 0) continue;
            if (const models::Model* m = models::find(models::VEHICLES, game::modelOf(o)); m && m->category == "Trailers") continue;
            if (modelName(game::modelOf(o)).find("Trailer") != std::string::npos) continue;  // (a boat trailer has no wheel to sit at)
            const float d = game::dist(game::coords(o), me);
            if (d < bd) bd = d, best = o;
        }
        if (!best.valid()) return "no car off the street within " + util::fmt("%.0f m", r);
        const uint32_t before = uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(best));
        const int mission = ENTITY::IS_ENTITY_A_MISSION_ENTITY(best) ? 1 : 0;
        jobs::post("steal", [best, before, mission] {
            const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(best, -1);
            const bool had = game::exists(driver) && driver != game::me();
            int tries = 0;
            for (; tries < 4 && !(game::vehicle() == best); ++tries) {  // a seat somebody is still in doesn't take you
                if (had && game::exists(best) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(best, -1) == driver) TASK::CLEAR_PED_TASKS_IMMEDIATELY(driver, FALSE, FALSE), WAIT(200);
                PED::SET_PED_INTO_VEHICLE(game::me(), best, -1);
                WAIT(500);
            }
            util::log("garage: steal: %s, type %u mission %d before; now type %u mission %d; driver %d, tries %d, in it %d", modelName(game::modelOf(best)).c_str(), before, mission,
                      uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(best)), ENTITY::IS_ENTITY_A_MISSION_ENTITY(best) ? 1 : 0, had ? 1 : 0, tries, game::vehicle() == best ? 1 : 0);
        });
        return "taking a " + modelName(game::modelOf(best)) + util::fmt(" %.0f m away", bd);
    }
    if (sub == "away") {  // away R: your cars parked within R m of you go off the street (Bring It Here brings them): the tests' driveway
        const float r = arg.empty() ? 30.f : float(atof(arg.c_str()));
        const Vector3 me = game::coords(game::me());
        int n = 0;
        for (size_t i = 0; i < g_cars.size(); ++i) {
            Car& c = g_cars[i];
            if (!c.placed || !c.in.empty() || game::dist(c.at, me) > r || (game::exists(c.v) && same(game::vehicle(), c.v))) continue;
            unmake(int(i));
            c.placed = false, ++n;
        }
        if (n) save();
        return util::fmt("%d put away", n);
    }
    if (sub == "near") {  // near [R]: every vehicle within R m (tests): model, where, population type, ours
        const float r = arg.empty() ? 15.f : float(atof(arg.c_str()));
        std::string out;
        for (const Vehicle& o : game::nearbyVehicles(r, 40)) {
            if (!game::exists(o)) continue;
            const Vector3 q = game::coords(o);
            out += util::fmt("[%s at %.1f %.1f %.1f type %u mission %d ours %d script %08X kerosene %d] ", modelName(game::modelOf(o)).c_str(), q.x, q.y, q.z,
                             uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(o)), ENTITY::IS_ENTITY_A_MISSION_ENTITY(o) ? 1 : 0, indexOf(o),
                             uint32_t(ENTITY::GET_ENTITY_SCRIPT(o)), game::spawnedByKerosene(o) ? 1 : 0);
        }
        return out.empty() ? "none" : out;
    }
    if (sub == "objects") {  // objects [R]: the objects within R m of you (4), with where they stand (tests, issue #10: Southside's scaffolding)
        const float r = arg.empty() ? 4.f : float(atof(arg.c_str()));
        const Vector3 me = game::coords(game::me());
        std::string o;
        int n = 0;
        for (const auto& ob : doors::poolObjects()) {
            if (game::dist(ob.at, me) > r) continue;
            o += util::fmt("%016llX %.1f %.1f %.1f; ", (unsigned long long)ob.model, ob.at.x - me.x, ob.at.y - me.y, ob.at.z - me.z);
            if (++n % 25 == 0) util::log("garage: objects: %s", o.c_str()), o.clear();
        }
        util::log("garage: objects: %s", o.c_str());
        return util::fmt("%d within %.0f m", n, r);
    }
    if (sub == "lastveh") {  // tests (issue #10): the car you're in and the game's "last vehicle" handles
        auto desc = [](Vehicle v) {
            if (!v.valid() || !game::exists(v)) return std::string("none");
            const Vector3 q = game::coords(v);
            return util::fmt("%s at %.1f %.1f %.1f type %u mission %d ours %d", modelName(game::modelOf(v)).c_str(), q.x, q.y, q.z,
                             uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(v)), ENTITY::IS_ENTITY_A_MISSION_ENTITY(v) ? 1 : 0, indexOf(v));
        };
        Vehicle a{}, b{};
        const Entity ea = PLAYER::GET_PLAYERS_LAST_VEHICLE(), eb = PLAYER::VI_GET_PLAYERS_LAST_VEHICLE_B();
        std::memcpy(&a, &ea, sizeof(a) < sizeof(ea) ? sizeof(a) : sizeof(ea));
        std::memcpy(&b, &eb, sizeof(b) < sizeof(eb) ? sizeof(b) : sizeof(eb));
        return "in: " + desc(game::vehicle()) + " | last: " + desc(a) + " | last B: " + desc(b);
    }
    if (sub == "pool") {  // pool [R]: every vehicle in the game's pool within R m (tests, issue #10)
        const float r = arg.empty() ? 20.f : float(atof(arg.c_str()));
        const Vector3 me = game::coords(game::me());
        const auto all = doors::poolVehicles();
        std::string out = util::fmt("%d in the pool; ", int(all.size()));
        for (const auto& v : all)
            if (game::dist(v.at, me) < r) out += util::fmt("[%u %s at %.1f %.1f %.1f] ", v.slot, modelName(v.model).c_str(), v.at.x, v.at.y, v.at.z);
        return out;
    }
    if (sub == "tunes") {  // tunes N ABCD (tests): the workshop's work on car N set to that, nothing paid
        int i = -1; char t[8] = "";
        if (sscanf(arg.c_str(), "%d %4s", &i, t) != 2 || i < 0 || i >= int(g_cars.size()) || strlen(t) != 4) return "tunes N ABCD";
        for (int k = 0; k < 4; ++k) g_cars[size_t(i)].tune[k] = std::clamp(t[k] - '0', 0, kTunes[k].most);
        return "set";
    }
    if (sub == "face") {  // face H (tests): the car you're in turned that way (radians)
        const Vehicle v = game::vehicle();
        if (!v.valid()) return "not in a car";
        ENTITY::SET_ENTITY_HEADING(v, float(atof(arg.c_str())));
        return "turned";
    }
    if (sub == "clock") {  // clock SECS (tests): the speed of the car you're in, four times a second, in the log
        jobs::post("clock", [secs = std::clamp(atof(arg.c_str()), 1.0, 30.0)] {
            std::string s, p;
            for (const double t0 = util::now(); util::now() - t0 < secs; WAIT(250)) {
                const Vehicle v = game::vehicle();
                if (v.valid()) s += util::fmt("%.1f ", ENTITY::GET_ENTITY_SPEED(v)), p += util::fmt("%.1f/%.1f(%.1f/%.1f) ", PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_ACCELERATE")), PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_BRAKE")), pedal(true), pedal(false));
            }
            util::log("garage: clock: %s", s.c_str());
            util::log("garage: pedals: %s", p.c_str());
        });
        return "timing";
    }
    if (sub == "getout") { TASK::TASK_LEAVE_VEHICLE(game::me(), game::vehicle(), 0, Entity{}, 0, 0); return "out"; }
    if (sub == "bring") { bringHere(atoi(arg.c_str())); return "bringing"; }
    if (sub == "claim") { claim(atoi(arg.c_str())); return "claiming"; }
    if (sub == "sell") { sell(atoi(arg.c_str())); return "selling"; }
    if (sub == "projects") {  // today's project cars (v1.23): model, price, what it sells for when it's done, what's broken
        std::string s;
        for (const Project& p : projects()) s += util::fmt("%016llx %s %lld -> %lld fix %d; ", (unsigned long long)p.m->key, p.m->name.c_str(), (long long)p.ask, (long long)p.sells, p.fix);
        return s.empty() ? "none" : s;
    }
    if (sub == "stand") {  // stand N 0|1|2|3 (tests; N -1: the car that came last): on foot at car N's hood, a front wheel, a door or the trunk, facing it
        int i = -1, w = 0;
        const int read = sscanf(arg.c_str(), "%d %d", &i, &w);
        if (i < 0) i = int(g_cars.size()) - 1;
        if (read < 1 || i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "no such car here";
        const Car& c = g_cars[size_t(i)];
        const float l = vehicles::lengthOf(c.key) / 2, r = vehicles::reachOf(c.key), side = std::clamp(std::sqrt(std::max(0.f, r * r - l * l)), 0.7f, 1.5f) + 0.6f, h = game::heading(c.v);
        const float x = w == 0 || w == 3 ? 0.f : -side, y = w == 0 ? l + 0.6f : w == 1 ? l * 0.6f : w == 2 ? 0.f : -l - 0.6f;
        const Vector3 o = game::coords(c.v);
        const Vector3 to = game::vec(o.x + x * std::cos(h) - y * std::sin(h), o.y + x * std::sin(h) + y * std::cos(h), o.z + 0.6f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), to, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(o.x - to.x), o.y - to.y));
        return util::fmt("at %.1f %.1f %.1f", to.x, to.y, to.z);
    }
    if (sub == "park") {  // park N M D (tests, v1.31): car N's place is D m beside car M's: taken off the street and made there again
        int n = -1, k = -1; float d = 3.f;
        if (sscanf_s(arg.c_str(), "%d %d %f", &n, &k, &d) < 2 || n < 0 || k < 0 || n >= int(g_cars.size()) || k >= int(g_cars.size()) || n == k) return "park N M D";
        jobs::post("garage", [n, k, d] {
            if (n >= int(g_cars.size()) || k >= int(g_cars.size())) return;
            unmake(n);
            const Car& o = g_cars[size_t(k)];
            Car& c = g_cars[size_t(n)];
            c.at = game::vec(o.at.x + std::cos(o.heading) * d, o.at.y + std::sin(o.heading) * d, o.at.z), c.heading = o.heading, c.placed = true, c.later = 0, g_dirty = true;
            util::log("garage: test: %s goes to (%.1f, %.1f), %.1f m beside %s", c.name.c_str(), c.at.x, c.at.y, d, o.name.c_str());
        });
        return "parking";
    }
    if (sub == "apart") {  // apart N M (tests, v1.31): how far car N stands from car M, both in the world
        int n = -1, k = -1;
        if (sscanf_s(arg.c_str(), "%d %d", &n, &k) != 2 || n < 0 || k < 0 || n >= int(g_cars.size()) || k >= int(g_cars.size())) return "apart N M";
        const Car &a = g_cars[size_t(n)], &b = g_cars[size_t(k)];
        if (!a.v.valid() || !b.v.valid() || !game::exists(a.v) || !game::exists(b.v)) return "not both there";
        return util::fmt("%.1f m apart", game::dist(game::coords(a.v), game::coords(b.v)));
    }
    if (sub == "lend") {  // lend N DAYS | lend N back | lend N due (tests, v1.31)
        const std::vector<std::string> f = util::split(arg, ' ');
        const int i = f.empty() ? -1 : atoi(f[0].c_str());
        if (i < 0 || i >= int(g_cars.size())) return "no such car";
        Car& c = g_cars[size_t(i)];
        std::string o;
        Lent l;
        if (f.size() > 1 && f[1] == "back") o = callBack(i);
        else if (f.size() > 1 && f[1] == "due") { if (lentOf(c, &l)) l.back = economy::dateNumber() - 1, l.late = true, noteLent(c, l), saveCare(); }
        else if (f.size() > 1) o = lend(i, atoi(f[1].c_str()));
        const bool on = lentOf(c, &l);
        return util::fmt("%s; %s in '%s' placed %d there %d, lent %d to %s back %d (today %d) for %lld, was '%s'; bent %d dirty %d, a day %lld, stars %d, owed %lld", o.c_str(), c.name.c_str(), c.in.c_str(), c.placed,
                         c.v.valid() && game::exists(c.v), on, l.who.c_str(), l.back, economy::dateNumber(), (long long)l.pay, l.was.c_str(), bentMark(c), care().geti("dirty." + c.name, 0), (long long)rentPerDay(c), stars(), (long long)rentOwed().sum());
    }
    if (sub == "care") {  // care N [dent PERCENT|dirt|old] (tests, v1.31): how car N is, or so much of it bent, dirty, or washed days ago
        const std::vector<std::string> f = util::split(arg, ' ');
        const int i = f.empty() ? -1 : atoi(f[0].c_str());
        if (i < 0 || i >= int(g_cars.size()) || !g_cars[size_t(i)].v.valid() || !game::exists(g_cars[size_t(i)].v)) return "no such car about";
        const Car& c = g_cars[size_t(i)];
        if (f.size() > 2 && f[1] == "dent") VEHICLE::SET_VEHICLE_BODY_HEALTH(c.v, (VEHICLE::GET_VEHICLE_BODY_HEALTH(c.v) > 1.5f ? 10.f : 0.01f) * float(100 - atoi(f[2].c_str())));
        if (f.size() > 1 && f[1] == "dirt") VEHICLE::SET_VEHICLE_DIRT_LEVEL(c.v, 15.f);
        if (f.size() > 1 && f[1] == "old") care().set("washed." + c.name, "");
        return util::fmt("%s: body %.3f, engine %.3f, %d%% bent (%lld), %s, sells for %lld", c.name.c_str(), VEHICLE::GET_VEHICLE_BODY_HEALTH(c.v), VEHICLE::GET_VEHICLE_ENGINE_HEALTH(c.v), dented(c.v),
                         (long long)dentCost(c, dented(c.v)), shines(c) ? "shines" : "not washed", (long long)sellsFor(c));
    }
    if (sub == "bench") return g_bench.car < 0 ? std::string("no job here") : util::fmt("%s: %s", g_cars[size_t(g_bench.car)].name.c_str(), kFaults[g_bench.job].doing);
    if (sub == "wreck") {  // test: blow car N up where it stands
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g_cars.size()) || !g_cars[size_t(i)].v.valid() || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        jobs::post("Test wreck", [i] {  // you stand beside it: kept unhurt till the fire's out of reach
            const Ped me = game::me();
            ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE);
            if (i < int(g_cars.size()) && game::exists(g_cars[size_t(i)].v)) VEHICLE::EXPLODE_VEHICLE(g_cars[size_t(i)].v, TRUE, FALSE, Entity{});
            WAIT(10000);
            ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
        });
        return "boom";
    }
    if (sub == "loose") {  // loose N (tests): a kept car let go where it stands
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        hold(g_cars[size_t(i)], false);
        return "let go";
    }
    if (sub == "sweep") {  // sweep R (tests): cars of ours from before the mod was loaded again, nobody's now, within R m: gone
        int n = 0;
        for (Vehicle o : game::nearbyVehicles(float(atof(arg.c_str())), 60))
            if (indexOf(o) < 0 && !same(o, game::vehicle()) && ENTITY::IS_ENTITY_A_MISSION_ENTITY(o) && VEHICLE::IS_VEHICLE_SEAT_FREE(o, -1) && uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(o)) == 8) n += game::deleteEntity(o);
        return util::fmt("%d gone", n);
    }
    if (sub == "enter") {  // enter N [FLAG] (tests): the game's own way into car N: walking to its door
        int i = -1, flag = 1;
        sscanf(arg.c_str(), "%d %d", &i, &flag);
        if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        TASK::TASK_ENTER_VEHICLE(game::me(), g_cars[size_t(i)].v, 8000, -1, 1.f, flag);
        return "told to get in";
    }
    if (sub == "about") {  // about N (tests): what stands beside car N's driver's door, everything that can be hit
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        const Vehicle v = g_cars[size_t(i)].v;
        const Vector3 o = game::coords(v);
        const float h = game::heading(v);
        std::string out = util::fmt("car at %.1f %.1f %.1f; ", o.x, o.y, o.z);
        for (const float up : {-0.3f, 0.3f, 0.9f}) for (int k = 0; k < 8; ++k) {
            const float bx = o.x - std::cos(h) * 1.6f, by = o.y - std::sin(h) * 1.6f, a = h + 3.1416f / 4 * float(k);
            alignas(16) uint64_t hit[2] = {}, nrm[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {};
            const int t = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(bx, by, o.z + up), game::vec(bx - std::sin(a) * 0.8f, by + std::cos(a) * 0.8f, o.z + up), -1, game::me(), 0);
            if (vh::invoke<uint32_t>(0xAEF704E212175383ull, t, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            Entity e;
            std::memcpy(&e, ent, sizeof(e) < sizeof(ent) ? sizeof(e) : sizeof(ent));
            out += util::fmt("%.1f up, way %d: %.2f m %016llX; ", up, k, std::hypot(end[0] - bx, end[1] - by), game::exists(e) ? (unsigned long long)game::modelOf(e) : 0ull);
        }
        return out;
    }
    if (sub == "rooms") {  // rooms N [1]: what the game has you and car N filed under; 1: the car under your room
        int i = -1, put = 0;
        sscanf(arg.c_str(), "%d %d", &i, &put);
        if (i < 0 || i >= int(g_cars.size()) || !game::exists(g_cars[size_t(i)].v)) return "not in the world";
        const Vehicle v = g_cars[size_t(i)].v;
        if (put) INTERIOR::FORCE_ROOM_FOR_ENTITY(v, INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()), INTERIOR::GET_ROOM_KEY_FROM_ENTITY(game::me()));
        return util::fmt("you %d %08X, car %d %08X, at its place %d", int(INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me())), unsigned(INTERIOR::GET_ROOM_KEY_FROM_ENTITY(game::me())), int(INTERIOR::GET_INTERIOR_FROM_ENTITY(v)),
                         unsigned(INTERIOR::GET_ROOM_KEY_FROM_ENTITY(v)), int(INTERIOR::GET_INTERIOR_AT_COORDS(game::coords(v))));
    }
    if (sub == "kept") {  // (v1.30) what stands in your garages, and why not
        std::string o = util::fmt("stay %d settled %d busy %d; ", g_stay, parts::settled(), jobs::busy());
        const Vector3 me = game::coords(game::me());
        for (const Car& c : g_cars)
            if (!c.in.empty()) o += util::fmt("%s in %s: there %d held %d noroom %d near %d ready %d placed %d at %.1f %.1f; ", c.name.c_str(), c.in.c_str(), c.v.valid() && game::exists(c.v), c.held, c.noRoom,
                                              garages::closeTo(c.in, me, 50.f), garages::roomReady(c.in), inGarage(c), c.at.x, c.at.y);
        return o;
    }
    if (sub == "state") {
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= int(g_cars.size())) return "no such car";
        const Car& c = g_cars[size_t(i)];
        return util::fmt("%s wrecked %d fee %lld in world %d marker %d", c.name.c_str(), c.wrecked ? 1 : 0, (long long)claimFee(c), c.v.valid() && game::exists(c.v) ? 1 : 0,
                         c.blip && engine::blips::exists(c.blip) ? 1 : 0);
    }
    if (sub == "buy") {
        for (const models::Model& m : models::list(models::VEHICLES))
            if (m.name == arg && m.setup.empty()) { buy(m); return util::fmt("buying %s for %lld", arg.c_str(), (long long)priceOf(m)); }
        return "no such model";
    }
    if (sub == "give") {  // tests: as Buy, delivered the same way, but no money taken (BuckMe holds $100,000 at most: no plane fits)
        for (const models::Model& m : models::list(models::VEHICLES))
            if (m.name == arg && m.setup.empty()) {
                const uint64_t key = m.key;
                const std::string name = modelName(m);
                const int64_t price = priceOf(m);
                jobs::post("Test delivery", [key, name, price] {
                    Vector3 at; float hd;
                    std::string place, why;
                    if (!deliverSpot(key, true, &at, &hd, &place, &why)) return util::log("garage: give %s: %s", name.c_str(), why.c_str());
                    Car c;
                    c.name = name, c.key = key, c.paid = price, c.placed = true, c.at = at, c.heading = hd;
                    g_cars.push_back(c);
                    const int i = int(g_cars.size()) - 1;
                    if (!farFromYou(at) && !make(i, at, hd)) { g_cars.pop_back(); return util::log("garage: give %s: not made", name.c_str()); }
                    save();
                    util::log("garage: give %s: %s", name.c_str(), deliveredText(at, place, kindOf(g_cars[size_t(i)])).c_str());
                });
                return "giving " + arg;
            }
        return "no such model";
    }
    if (sub == "price") {
        for (const models::Model& m : models::list(models::VEHICLES))
            if (m.name == arg) return util::fmt("%s (%s): %lld", arg.c_str(), m.category.c_str(), (long long)priceOf(m));
        return "no such model";
    }
    if (sub == "go") { goTo(atoi(arg.c_str())); return "going"; }
    return "garage list|save NAME|bring N|claim N|sell N|wreck N|state N|buy MODEL|give MODEL|price MODEL|go N";
}

int phonePage() { return g_phone; }  // Phone: the Cars app

// ---- garages you own (garages.cpp) ----
// Its garage went (sold with its home): the cars kept in it go back to your list, where Bring It Here fetches them.
int releaseFrom(const std::string& gid) {
    if (!g_loaded) load();
    int n = 0;
    for (Car& c : g_cars) if (c.in == gid) {
        c.in.clear(), c.noRoom = false, ++n;
        if (c.v.valid() && !same(c.v, game::vehicle())) letGo(c.v), c.v = Vehicle{}, c.held = false;
    }
    if (n) save();
    return n;
}
// ---- for career.cpp and crime.cpp (v1.24) ----
void takeAway(const Vehicle& v) { letGo(v); }  // crime.cpp: a delivered car, out of the world for good
void ownedNames(std::vector<std::string>* out) { if (!g_loaded) load(); for (const Car& c : g_cars) out->push_back(c.name); }
bool isMine(const Vehicle& v) { return indexOf(v) >= 0; }
bool gameRegistered(const Vehicle& v) { return registered(v); }  // yours in the game's own books
int64_t listPrice(uint64_t key) {  // the shop's price before any economy mode; 0: not for sale
    const models::Model* m = models::find(models::VEHICLES, key);
    return m ? priceOf(*m, false) : 0;
}
int keptIn(const std::string& gid, std::vector<int>* list) {
    if (!g_loaded) load();
    if (list) list->clear();
    int n = 0;
    for (size_t i = 0; i < g_cars.size(); ++i)
        if (g_cars[i].in == gid) { ++n; if (list) list->push_back(int(i)); }
    return n;
}
int besideKept(const Vector3& me) { return besideCar(me); }
void getIn(int i) { enterCar(i); }
bool standsThere(int i) { return i >= 0 && i < int(g_cars.size()) && !g_cars[size_t(i)].in.empty() && g_cars[size_t(i)].v.valid() && game::exists(g_cars[size_t(i)].v); }  // (v1.30) you can just get in
bool keptCar(const Vehicle& v) { const int i = indexOf(v); return i >= 0 && !g_cars[size_t(i)].in.empty(); }
// Worker fiber: the car you're in stays where it stands, in the garage you're in, and you get out.
std::string leaveHere(const std::string& gid) {
    const Vehicle v = game::vehicle();
    if (!v.valid() || !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me())) return "Get in the driver's seat";
    if (vehicles::kindOf(game::modelOf(v)) != 0) return "Boats and aircraft don't go in a garage: they stay where you leave them";
    const std::string name = keep(v, gid);
    TASK::TASK_LEAVE_VEHICLE(game::me(), v, 0, Entity{}, 0, 0);
    return name + " is in " + garages::labelOf(gid);
}
std::string carName(int i) { return i >= 0 && i < int(g_cars.size()) ? g_cars[size_t(i)].name : std::string(); }
// Worker fiber: the car you're driving goes into garage `gid` and out of the world; you're left standing at standAt.
std::string park(const std::string& gid, Vector3 standAt, float standHeading) {
    if (!g_loaded) load();
    Vehicle v = game::vehicle();
    if (!v.valid() || !game::exists(v)) return "Drive a car up to the door";
    // (v1.18, issue #10) a car you took off the street, and the story's own cars for you, park too: the game counts any
    // car you've driven as its own (population type 8), so only cars from the shop could be parked before
    if (ENTITY::GET_ENTITY_POPULATION_TYPE(v) == 8u && !game::spawnedByKerosene(v) && indexOf(v) < 0)
        util::log("garage: park: a car the game holds (type 8, mission %d, script %08X): it's yours now", ENTITY::IS_ENTITY_A_MISSION_ENTITY(v) ? 1 : 0, uint32_t(ENTITY::GET_ENTITY_SCRIPT(v)));
    if (!(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me())) return "Get in the driver's seat";
    if (ENTITY::IS_ENTITY_DEAD(v)) return "It's wrecked: claim it on insurance in the Cars app";
    if (vehicles::kindOf(game::modelOf(v)) != 0) return "Boats and aircraft don't go in a garage: they stay where you leave them";
    int i = indexOf(v);
    if (i < 0) {  // a car off the street: it becomes one of yours, as it is
        Car c;
        c.key = game::modelOf(v);
        c.name = freshName(modelName(c.key));
        c.items = myshop::parts(v);
        g_cars.push_back(c);
        i = int(g_cars.size()) - 1;
    } else {
        g_cars[size_t(i)].items = myshop::parts(v);  // what the Mod Shop put on it since
    }
    Car& c = g_cars[size_t(i)];
    papers(c, v);
    c.in = gid, c.placed = false, c.v = Vehicle{}, c.noRoom = !g_stay, c.driven = false;
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);  // out of it, at once
    WAIT(0);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), standAt, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(game::me(), standHeading);
    for (int k = 0; k < 10 && PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE); ++k) WAIT(50);
    // (v1.30, issue #60) It stands inside, in the next free place. Is there none, the car itself goes: left outside, it was
    // a second copy of the one in the garage (and blocked the driveway when it came out, v1.11.2). Let go, not deleted (#10, see letGo).
    Vector3 at; float hd;
    c.v = v, c.taken = c.taken || !game::spawnedByKerosene(v);
    for (int k = 0; k < 40 && !garages::roomReady(gid); ++k) WAIT(100);
    if (g_stay && findPlace(i, &at, &hd) && stand(i, at, hd)) util::log("garage: park: it stands in the room at (%.1f, %.1f)", at.x, at.y);
    else {
        g_cars[size_t(i)].v = Vehicle{}, g_cars[size_t(i)].held = false, g_cars[size_t(i)].noRoom = true;
        letGo(v);
        util::log("garage: park: no room to stand: the car outside is gone");
    }
    save();
    ui::refresh();
    return c.name + " is in " + garages::labelOf(gid);
}
// Worker fiber: car `i` out of its garage at the spot (or beside you if that's taken), you at the wheel.
bool takeOut(int i, Vector3 at, float heading) {
    if (!g_loaded) load();
    if (i < 0 || i >= int(g_cars.size())) return false;
    // a car already on the driveway (the house's own, often): further down the driveway, else beside you
    const float fx = -std::sin(heading), fy = std::cos(heading);  // the way it faces: away from the door
    const std::vector<Vehicle> around = game::nearbyVehicles(25.f, 40);
    auto freeAt = [&](Vector3 p) {
        for (const Vehicle& o : around)
            if (game::exists(o) && !(g_cars[size_t(i)].v.valid() && same(o, g_cars[size_t(i)].v))) {
                const Vector3 q = game::coords(o);
                if (std::hypot(q.x - p.x, q.y - p.y) < 4.2f && std::fabs(q.z - p.z) < 3.f) {
                    util::log("garage: take out: %s %.1f m from (%.1f, %.1f) is in the way (type %u)", modelName(game::modelOf(o)).c_str(),
                              std::hypot(q.x - p.x, q.y - p.y), p.x, p.y, uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(o)));
                    return false;
                }
            }
        return true;
    };
    // the spot, then 3.2 m to either side of it, then further down the driveway (and its sides): never into a wall or
    // off the driveway's level. Only after all nine the game's own free spot nearby (once the street, 13 m off: v1.8).
    auto clearTo = [&](Vector3 p) {  // nothing solid between the door's spot and there
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(at.x, at.y, at.z + 1.f), game::vec(p.x, p.y, p.z + 1.f),
                                                                                  1 | 16, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        return !(vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF));
    };
    const float sx = fy, sy = -fx;  // sideways
    std::string why;  // what the last blocked line met (the log)
    bool smallOk = false;  // small loose things (a box, a bucket, a drawer unit) don't count: the car pushes them aside
    auto small = [](Entity e) {
        if (!game::exists(e) || !ENTITY::IS_ENTITY_AN_OBJECT(e)) return false;
        alignas(16) float mn[8] = {}, mx[8] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, game::modelOf(e), reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
        const float big = std::max({mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]});
        return std::isfinite(big) && big > 0.f && big < 1.3f;
    };
    auto blocked = [&](Vector3 a, Vector3 b) {  // the world, objects or plants between a and b
        Entity skip = game::me();
        for (int tries = 0; tries < 4; ++tries) {
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 1 | 16 | 256, skip, 7);
            alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {};
            const bool met = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF);
            if (!met) return false;
            Entity e{};
            std::memcpy(&e, ent, sizeof(e) < sizeof(ent) ? sizeof(e) : sizeof(ent));
            if (smallOk && small(e)) { skip = e; continue; }  // past it
            why = util::fmt("at %.1f m, %s", std::hypot(end[0] - a.x, end[1] - a.y),
                            game::exists(e) && ENTITY::IS_ENTITY_AN_OBJECT(e) ? util::fmt("object %016llX", (unsigned long long)game::modelOf(e)).c_str()
                            : game::exists(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) ? "a car" : "the building or ground");
            return true;
        }
        return false;
    };
    // the whole car fits there: from its middle out to its four corners, low and at the roof. The line from the door
    // alone let a car out into the hedge and fence beside a driveway (Garage 19, Vice-Dale: wedged, 2026-12-18)
    auto roomAt = [&](Vector3 p, float gz) {
        for (const float hgt : {0.45f, 1.1f})
            for (const float l : {2.3f, -2.3f})
                for (const float w : {1.0f, -1.0f}) {
                    const Vector3 m = game::vec(p.x, p.y, gz + hgt);
                    if (blocked(m, game::vec(p.x + fx * l + sx * w, p.y + fy * l + sy * w, gz + hgt))) {
                        why += util::fmt(" (corner %+.1f %+.1f, %.2f m up, ground %.2f, spot %.2f)", l, w, hgt, gz, p.z);
                        return false;
                    }
                }
        return true;
    };
    // room to drive off: 5.5 m clear ahead of the car's middle, along its middle and both sides (v1.18, issue #10: at Garage 1,
    // Southside the spot down the driveway had a fence a metre past the bonnet). Else the other way round, if that's clear.
    auto driveRoom = [&](Vector3 p, float gz, float dx, float dy) {
        for (const float w : {0.f, 0.85f, -0.85f}) {
            const Vector3 a = game::vec(p.x + sx * w, p.y + sy * w, gz + 0.6f);
            if (blocked(a, game::vec(a.x + dx * 5.5f, a.y + dy * 5.5f, a.z))) { why += util::fmt(" (ahead, side %+.2f)", w); return false; }
        }
        return true;
    };
    const Vector3 start = at;
    // the first spot that has room, from `from` on (0: the spot itself, then down the driveway and to its sides)
    auto pick = [&](int from, Vector3* out, float* hd) {
        int n = -1;
        for (float k : {0.f, 3.5f, 7.0f})
            for (float side : {0.f, 3.2f, -3.2f}) {
                if (++n < from) continue;
                const Vector3 p = game::vec(start.x + fx * k + sx * side, start.y + fy * k + sy * side, start.z);
                if (!freeAt(p)) continue;
                float gz;
                bool flip = false;
                if (k > 0.f || side != 0.f) {
                    if (!game::groundZ(game::vec(p.x, p.y, p.z + 2.f), &gz) || std::fabs(gz - start.z) > 1.0f || !clearTo(p)) continue;
                    if (!roomAt(p, gz)) { util::log("garage: take out: no room for the car at (%.1f, %.1f): %s", p.x, p.y, why.c_str()); continue; }
                    if (!driveRoom(p, gz, fx, fy)) {
                        if (!driveRoom(p, gz, -fx, -fy)) { util::log("garage: take out: no way to drive off from (%.1f, %.1f): %s", p.x, p.y, why.c_str()); continue; }
                        flip = true;
                        util::log("garage: take out: facing the other way at (%.1f, %.1f): blocked ahead", p.x, p.y);
                    }
                } else {  // the spot itself too (v1.18, issue #10): Garage 1, Southside has scaffolding in the middle of the room
                    if (!game::groundZ(game::vec(p.x, p.y, p.z + 1.5f), &gz) || std::fabs(gz - start.z) > 1.0f) gz = start.z - 0.3f;
                    smallOk = true;
                    const bool room = roomAt(p, gz);
                    smallOk = false;
                    if (!room) { util::log("garage: take out: something in the way at the spot itself (%.1f, %.1f): %s", p.x, p.y, why.c_str()); continue; }
                    // and a clear way out through the door (Garage 1, Southside: scaffolding between the room's middle and its door)
                    if (!driveRoom(p, gz, fx, fy)) { util::log("garage: take out: no clear way to the door from the spot itself (%.1f, %.1f): %s", p.x, p.y, why.c_str()); continue; }
                }
                *out = p, *hd = heading + (flip ? 3.14159265f : 0.f);
                return n;
            }
        return -1;
    };
    const int got = pick(0, &at, &heading);
    if (got < 0 && !vehicles::spotFor(g_cars[size_t(i)].key, &at, &heading)) return false;
    if (g_cars[size_t(i)].v.valid() && game::exists(g_cars[size_t(i)].v)) {  // (v1.30) it stands in the room: that very car
        Car& c = g_cars[size_t(i)];
        hold(c, false);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, game::vec(at.x, at.y, at.z + 0.4f), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_ROTATION(c.v, game::vec(0.f, 0.f, 0.f), 2, TRUE);
        ENTITY::SET_ENTITY_HEADING(c.v, heading);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, TRUE, 0, TRUE);
    } else if (!make(i, at, heading)) return false;
    Car& c = g_cars[size_t(i)];
    // Pushed out of something the lines didn't meet (v1.18, issue #10: the scaffolding in Garage 1, Southside lifted the car a
    // metre and tipped it): the game moves a car that's made inside something. Then on to the next spot.
    if (got == 0 && game::exists(c.v)) {
        WAIT(900);
        const Vector3 q = game::coords(c.v);
        const Vector3 r = ENTITY::GET_ENTITY_ROTATION(c.v, 2);
        if (std::hypot(q.x - at.x, q.y - at.y) > 0.5f || std::fabs(q.z - at.z) > 0.6f || std::fabs(r.x) > 10.f || std::fabs(r.y) > 10.f) {
            util::log("garage: take out: the car was pushed out of something at the spot itself (moved %.1f m, %.1f up, pitch %.0f roll %.0f)",
                      std::hypot(q.x - at.x, q.y - at.y), q.z - at.z, r.x, r.y);
            Vector3 next = at;
            float nh = heading;
            if (pick(1, &next, &nh) > 0 || vehicles::spotFor(c.key, &next, &nh)) {
                at = next, heading = nh;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, at, FALSE, FALSE, FALSE, 0.f);
                ENTITY::SET_ENTITY_ROTATION(c.v, game::vec(0.f, 0.f, 0.f), 2, TRUE);
                ENTITY::SET_ENTITY_HEADING(c.v, heading);
                VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, TRUE, 0, TRUE);
                util::log("garage: take out: moved on to (%.1f, %.1f)", at.x, at.y);
            }
        }
    }
    c.in.clear(), c.noRoom = false, c.placed = true, c.at = at, c.heading = heading;
    if (game::exists(c.v)) {
        const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(c.v);
        util::log("garage: take out at (%.1f, %.1f) heading %.2f (out: %.2f %.2f), the car faces %.2f %.2f, its heading %.2f", at.x, at.y, heading,
                  -std::sin(heading), std::cos(heading), fw.x, fw.y, ENTITY::GET_ENTITY_HEADING(c.v));
    }
    PED::SET_PED_INTO_VEHICLE(game::me(), c.v, -1);
    save();
    ui::refresh();
    return true;
}

// Go There (v1.16): to a vehicle of yours that's far away (one delivered to a marina or an airfield). A car: beside its
// driver's door, as Take Me To It. A boat: onto the water where it is, and into it. An aircraft: behind its tail. Worker fiber;
// the phone is away by then (a trip, phone.cpp).
void goTo(int i) {
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    if (teleport::busy()) return util::notify("Still teleporting");
    jobs::post("Going to your vehicle", [i] {
        if (i < 0 || i >= int(g_cars.size())) return;
        Car& c = g_cars[size_t(i)];
        if (c.wrecked) return util::notify("%s is wrecked: claim it on insurance in the Cars app", c.name.c_str());
        if (!c.in.empty()) return util::notify("%s is in %s", c.name.c_str(), garages::labelOf(c.in).c_str());
        if (!c.placed) return util::notify("%s isn't parked anywhere: Bring It Here", c.name.c_str());
        const int kind = kindOf(c);
        const float s = std::sin(c.heading), co = std::cos(c.heading), fx = -s, fy = co;  // fx, fy: the way it faces
        teleport::Request r;
        r.mode = teleport::Mode::Ground, r.quiet = true, r.label = c.name;
        r.heading = true, r.headingRad = c.heading;
        const float back = kind >= 2 ? vehicles::lengthOf(c.key) * 0.5f + 3.f : 0.f;
        r.to = kind == 0 ? game::vec(c.at.x - co * 2.2f, c.at.y - s * 2.2f, c.at.z + 0.5f)
             : kind == 1 ? game::vec(c.at.x, c.at.y, c.at.z + 1.f)
                         : game::vec(c.at.x - fx * back, c.at.y - fy * back, c.at.z + 0.5f);
        const teleport::Result res = teleport::land(r);
        if (!res.ok) return util::notify("Couldn't get to %s", c.name.c_str());
        if (i >= int(g_cars.size())) return;
        if (!(g_cars[size_t(i)].v.valid() && game::exists(g_cars[size_t(i)].v))) make(i, g_cars[size_t(i)].at, g_cars[size_t(i)].heading);
        const Car& cc = g_cars[size_t(i)];
        if (kind == 1 && cc.v.valid() && game::exists(cc.v)) PED::SET_PED_INTO_VEHICLE(game::me(), cc.v, -1);
        util::notify("At %s", cc.name.c_str());
    });
}

std::string brokenJson(uint64_t key, int fix) {  // [[id, name, what the repair costs, what's wrong], ...]
    std::string s;
    for (int k = 0; k < 4; ++k)
        if (fix & (1 << k)) s += util::fmt("%s[\"%s\",\"%s\",%lld,%s]", s.empty() ? "" : ",", kFaults[k].id, kFaults[k].name, (long long)repairCost(key, k), phone::js(kFaults[k].what).c_str());
    return "[" + s + "]";
}
bool besideYou(const Car& c) { return c.v.valid() && game::exists(c.v) && (same(c.v, game::vehicle()) || game::dist(game::coords(c.v), game::coords(game::me())) < 12.f + vehicles::reachOf(c.key)); }
void mended(Car& car, int k, int64_t cost, const std::string& how) {
    car.fix &= ~(1 << k);
    if (car.v.valid() && game::exists(car.v)) wear(car.v, car.fix, true);
    save();
    phone::touch();
    util::log("garage: project car %s: %s fixed for %lld, %d still broken", car.name.c_str(), kFaults[k].id, (long long)cost, car.fix);
    if (car.fix) util::notify("%s: %s fixed (%s, %s)", car.name.c_str(), kFaults[k].name, homes::moneyText(cost).c_str(), how.c_str());
    else career::did("fixed"), util::notify("%s is as good as new: it sells for %s now", car.name.c_str(), homes::moneyText(car.flip).c_str());
}
std::string mend(int i, const std::string& what) {  // a repair on a project car, as the workshop's work: beside it, or kept in a garage of yours
    const Car& c = g_cars[size_t(i)];
    int k = 0;
    while (k < 4 && what != kFaults[k].id) ++k;
    if (k == 4 || !c.flip) return "Unknown request";
    if (c.wrecked) return c.name + " is wrecked: claim it on insurance first";
    if (!(c.fix & (1 << k))) return "That's fixed already";
    if (c.in.empty() && !besideYou(c)) return "Stand beside it, or keep it in a garage of yours";
    const int64_t cost = repairCost(c.key, k);
    const std::string no = homes::cantAfford(cost);
    if (!no.empty()) return no;
    jobs::post("workshop", [i, k, key = c.key, cost] {
        if (i >= int(g_cars.size()) || g_cars[size_t(i)].key != key || !(g_cars[size_t(i)].fix & (1 << k))) return;
        std::string how;
        if (!homes::charge(cost, &how)) return util::notify("%s", how.c_str());
        mended(g_cars[size_t(i)], k, cost, how);
    });
    return std::string("Working on it: ") + util::lower(kFaults[k].name);
}

// Done yourself (v1.23): on foot beside it, E does the job you stand at (the hood for the engine, a corner for the tires, the doors for
// the body, anywhere for a wash) and hold E goes to the next one. You pay for the parts only: 60% of what the workshop asks.
int64_t partsCost(uint64_t key, int k) { return (repairCost(key, k) * 6 * (100 - skills::worth("handy")) / 1000 + 5) / 10 * 10; }  // (good hands waste less)
std::atomic<bool> g_mending{false};
// (v1.26) The trunk of a car of yours that you stand behind: on foot, the car still, upright and whole. AT: the lid's middle.
bool trunkNear(const Vector3& me, Entity* car, Vector3* at, std::string* name) {
    if (!g_loaded || g_mending || PED::IS_PED_IN_ANY_VEHICLE(game::me(), TRUE, FALSE, FALSE)) return false;
    for (Car& c : g_cars) {
        if (c.wrecked || (c.flip && c.fix) || !c.v.valid() || !game::exists(c.v) || kindOf(c) != 0) continue;
        const Vector3 o = game::coords(c.v);
        if (std::hypot(o.x - me.x, o.y - me.y) > 6.f || std::fabs(o.z - me.z) > 1.6f || ENTITY::GET_ENTITY_SPEED(c.v) > 0.2f) continue;
        const float l = vehicles::lengthOf(c.key) / 2;
        if (l < 1.5f) continue;  // a motorcycle
        const float h = game::heading(c.v), dx = me.x - o.x, dy = me.y - o.y;
        const float x = dx * std::cos(h) + dy * std::sin(h), y = -dx * std::sin(h) + dy * std::cos(h);  // right of it, ahead of it
        if (std::fabs(x) > 0.75f || y > -l + 0.15f || y < -l - 1.1f) continue;
        *car = c.v, *name = c.name;
        *at = game::vec(o.x + l * std::sin(h), o.y - l * std::cos(h), me.z);
        return true;
    }
    return false;
}
int g_turn = 0;  // hold E: the job after that one
bool yourPlaceHere(const Vector3& at) {  // (asked five times a second beside a car, over all homes and businesses: kept for a second)
    static Vector3 was{};
    static double when = -10;
    static bool is = false;
    if (const double now = util::now(); now - when > 1 || game::dist(at, was) > 3.f) when = now, was = at, is = homes::homeWithin(at, 50.f) || !homes::yourPlace(at).empty();
    return is;
}
bool workFrame(double now) {
    if (g_mending) return true;
    static double next = 0;
    if (now >= next) {
        next = now + 0.2;
        const int was = g_bench.car;
        g_bench = {};
        const Ped me = game::me();
        if (!game::exists(me) || !g_loaded || PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE) || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || story::on()) return false;
        const Vector3 at = game::coords(me);
        float best = 2.2f;
        for (size_t i = 0; i < g_cars.size(); ++i) {
            Car& c = g_cars[i];
            if (c.wrecked || !c.v.valid() || !game::exists(c.v) || ENTITY::GET_ENTITY_SPEED(c.v) > 0.3f) continue;
            const bool own = !c.flip || !c.fix;  // (v1.31) nothing of a project left on it: it's washed and straightened out, at a place of yours
            const Vector3 o = game::coords(c.v);
            if (std::fabs(o.z - at.z) > 1.6f) continue;
            const float h = game::heading(c.v), dx = at.x - o.x, dy = at.y - o.y;
            const float x = dx * std::cos(h) + dy * std::sin(h), y = -dx * std::sin(h) + dy * std::cos(h);  // right of it, ahead of it
            const float l = vehicles::lengthOf(c.key) / 2, r = vehicles::reachOf(c.key), w = std::clamp(std::sqrt(std::max(0.f, r * r - l * l)), 0.7f, 1.5f);
            const float nx = std::clamp(x, -w, w), ny = std::clamp(y, -l, l), d = std::hypot(x - nx, y - ny);
            if (d >= best) continue;
            std::vector<int> jobs;
            if (own) {
                if (kindOf(c) != 0 || !yourPlaceHere(at)) continue;
                if (dented(c.v) >= 4) jobs.push_back(2);
                if (!shines(c)) jobs.push_back(3);
                if (jobs.empty()) continue;
            }
            best = d;
            const bool front = std::fabs(y) > l * 0.8f && std::fabs(x) < w, corner = !front && std::fabs(y) > l * 0.35f;
            const int here = front && y > 0 ? 0 : front ? 2 : corner ? 1 : 2;  // the hood, the trunk lid, a wheel, a door
            if (!own) for (int k : {here, 0, 1, 2, 3}) if ((c.fix & (1 << k)) && !std::count(jobs.begin(), jobs.end(), k)) jobs.push_back(k);
            if (was != int(i)) g_turn = 0;
            const float tx = nx - x, ty = ny - y;  // to the nearest point of its body
            const float wx = tx * std::cos(h) - ty * std::sin(h), wy = tx * std::sin(h) + ty * std::cos(h);
            g_bench = {int(i), jobs[size_t(g_turn) % jobs.size()], d < 0.05f ? game::heading(me) : std::atan2(-wx, wy), own};
        }
    }
    if (g_bench.car < 0 || g_bench.car >= int(g_cars.size())) return false;
    const Car& c = g_cars[size_t(g_bench.car)];
    if (!g_bench.own && !(c.fix & (1 << g_bench.job))) return false;
    static int bent = 0;
    static double bentAt = 0;
    if (g_bench.own && now - bentAt > 0.5) bentAt = now, bent = game::exists(c.v) ? dented(c.v) : 0;
    const std::string doing = g_bench.own ? (g_bench.job == 3 ? "Wash " + c.name : "Straighten out " + c.name + "  (" + homes::moneyText(dentCost(c, bent)) + " in parts)")
                                          : std::string(kFaults[g_bench.job].doing) + "  (" + homes::moneyText(partsCost(c.key, g_bench.job)) + " in parts)";
    const bool more = g_bench.own ? bent >= 4 && !shines(c) : (c.fix & (c.fix - 1)) != 0;
    if (prompts::show(doing, more ? "Another job" : "", util::now())) return true;
    std::string line = homes::useKey() + ":  " + doing;
    if (more) line += "      Hold " + homes::useKey() + ":  Another job";
    line = lang::show(line);
    const float w = std::clamp(float(line.size()) * 0.0056f + 0.04f, 0.40f, 0.96f);
    drawRect(0.5f - w / 2, 0.76f, w, 0.045f, 0x000000A0);
    lang::text(line.c_str(), 0.5f, 0.769f, 0.022f, 0xFFFFFFFF, 1);
    return true;
}
void workUse(bool tap, bool hold) {
    if (g_mending || g_bench.car < 0 || g_bench.car >= int(g_cars.size())) return;
    if (hold) { ++g_turn; return; }
    if (!tap) return;
    const int k = g_bench.job;
    const Car& c = g_cars[size_t(g_bench.car)];
    if (g_bench.own) {
        const int64_t cost = k == 3 || !game::exists(c.v) ? 0 : dentCost(c, dented(c.v));
        if (const std::string no = cost ? homes::cantAfford(cost) : std::string(); !no.empty()) return util::notify("%s", no.c_str());
        jobs::post("your car", [i = g_bench.car, k, name = c.name, cost, heading = g_bench.heading, mark = parts::held(g_mending)] {
            const auto still = [&] { return i < int(g_cars.size()) && g_cars[size_t(i)].name == name && g_cars[size_t(i)].v.valid() && game::exists(g_cars[size_t(i)].v); };
            if (!still()) return;
            if (!homes::workHere(k == 3 ? "Wash your car" : "Straighten it out", kFaults[k].scenarios, heading, k == 3 ? 10.0 : 9.0)) return util::notify("You left it half done");
            std::string how;
            if (!still() || (cost > 0 && !homes::charge(cost, &how))) return util::notify("%s", how.empty() ? "That car is gone" : how.c_str());
            const Car& car = g_cars[size_t(i)];
            if (k == 3) {
                VEHICLE::SET_VEHICLE_DIRT_LEVEL(car.v, 0.f), GRAPHICS::WASH_DECALS_FROM_VEHICLE(car.v, 1.f);
                care().seti("washed." + name, economy::dateNumber()), care().set("dirty." + name, ""), saveCare();
                needs::fun(4);
                util::notify("%s shines again. For three days it sells for a little more", name.c_str());
            } else {
                VEHICLE::SET_VEHICLE_FIXED(car.v), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(car.v, 1000.f), VEHICLE::SET_VEHICLE_BODY_HEALTH(car.v, 1000.f);
                skills::did("carfix");
                care().set("bent." + name, ""), saveCare();
                util::notify("Not a dent left in %s (%s, %s)", name.c_str(), homes::moneyText(cost).c_str(), how.c_str());
            }
            util::log("garage: %s %s by hand for %lld, bent %d%% now", name.c_str(), k == 3 ? "washed" : "straightened out", (long long)cost, dented(car.v));
            g_turn = 0, phone::touch();
        });
        return;
    }
    const int64_t cost = partsCost(c.key, k);
    const std::string no = homes::cantAfford(cost);
    if (!no.empty()) return util::notify("%s", no.c_str());
    jobs::post("workshop", [i = g_bench.car, k, key = c.key, cost, heading = g_bench.heading, mark = parts::held(g_mending)] {
        const auto still = [&] { return i < int(g_cars.size()) && g_cars[size_t(i)].key == key && (g_cars[size_t(i)].fix & (1 << k)) != 0; };
        if (!still()) return;
        // (paid when it's done: walked off halfway costs nothing and mends nothing)
        if (!homes::workHere(kFaults[k].doing, kFaults[k].scenarios, heading, 9.0)) return util::notify("You left it half done");
        std::string how;
        if (!still() || !homes::charge(cost, &how)) return util::notify("%s", how.empty() ? "That car is gone" : how.c_str());
        skills::did("carfix");
        mended(g_cars[size_t(i)], k, cost, how);
        g_turn = 0;
    });
}

int mine() { if (!g_loaded) load(); return int(g_cars.size()); }  // welcome.cpp
std::string phoneJson() {
    if (!g_loaded) load();
    std::string s = util::fmt("\"rvKey\":\"%s\",", homes::rvRooms() ? util::fmt("%016llx", (unsigned long long)rvKey()).c_str() : "") + "\"dealer\":[";
    auto& cats = models::categories(models::VEHICLES);
    auto& all = models::list(models::VEHICLES);
    std::vector<uint64_t> seen;
    bool first = true;
    for (auto& cat : cats)
        for (int i : cat.items) {
            const models::Model& md = all[size_t(i)];
            if (!md.setup.empty() || md.state < 0 || priceOf(md) <= 0 || std::find(seen.begin(), seen.end(), md.key) != seen.end()) continue;  // 0: not for sale
            seen.push_back(md.key);
            s += util::fmt("%s{\"id\":\"%016llx\",\"name\":%s,\"cat\":%s,\"price\":%lld}", first ? "" : ",", (unsigned long long)md.key,
                           phone::js(modelName(md)).c_str(), phone::js(cat.name).c_str(), (long long)priceOf(md));
            first = false;
        }
    s += "],\"cars\":[";
    const Vector3 me = game::coords(game::me());
    const Vehicle mine = game::vehicle();
    for (size_t i = 0; i < g_cars.size(); ++i) {
        Car& c = g_cars[i];
        // near: you're in it or beside it (its Mod Shop opens); far: parked well away (Go There)
        const bool inWorld = c.v.valid() && game::exists(c.v);
        const bool isNear = inWorld && !c.wrecked && (same(c.v, mine) || game::dist(game::coords(c.v), me) < 12.f + vehicles::reachOf(c.key));
        const bool isFar = c.placed && c.in.empty() && !c.wrecked && !(inWorld && same(c.v, mine)) && game::dist(inWorld ? game::coords(c.v) : c.at, me) > 200.f;
        s += util::fmt("%s{\"i\":%zu,\"name\":%s,\"model\":%s,\"key\":\"%016llx\",\"where\":%s,\"in\":%s,\"wrecked\":%d,\"claim\":%lld,\"sells\":%lld,\"papers\":%d,\"papersFee\":%lld,\"kind\":%d,\"near\":%d,\"far\":%d,\"tune\":%s}", i ? "," : "", i,
                       phone::js(c.name).c_str(), phone::js(modelName(c.key)).c_str(), (unsigned long long)c.key,
                       phone::js(whereText(c)).c_str(), phone::js(c.in).c_str(), c.wrecked ? 1 : 0, (long long)claimFee(c),
                       (long long)sellsFor(c), c.paid == kPapersOnly ? 2 : c.paid > 0 ? 1 : 0, (long long)papersFee(c), kindOf(c), isNear ? 1 : 0, isFar ? 1 : 0,
                       kindOf(c) == 0 ? util::fmt("[%d,%d,%d,%d]", c.tune[0], c.tune[1], c.tune[2], c.tune[3]).c_str() : "null");
        if (career::rests("car." + c.name)) s.pop_back(), s += ",\"rests\":true}";
        Lent l;
        if (isOut(c) && lentOf(c, &l)) s.pop_back(), s += util::fmt(",\"lent\":{\"who\":%s,\"left\":%d,\"pay\":%lld,\"late\":%s}}", phone::js(l.who).c_str(), std::max(0, l.back - economy::dateNumber()), (long long)l.pay, l.late ? "true" : "false");
        else if (kindOf(c) == 0 && c.paid > 0 && !c.fix && !c.wrecked && c.key != rvKey()) s.pop_back(), s += util::fmt(",\"rent\":[%lld,%lld,%lld],\"bent\":%d,\"shines\":%s}", (long long)rentFor(c, 1), (long long)rentFor(c, 3), (long long)rentFor(c, 7), bentMark(c), shines(c) ? "true" : "false");
        if (c.flip) s.pop_back(), s += util::fmt(",\"flip\":%lld,\"broken\":%s}", (long long)c.flip, brokenJson(c.key, c.fix).c_str());
    }
    s += util::fmt("],\"renting\":[%d,%d,%lld],\"projects\":[", stars(), care().geti("rentals", 0), (long long)_atoi64(care().get("rented", "0").c_str()));
    first = true;
    for (const Project& p : projects()) {
        s += util::fmt("%s{\"id\":\"%016llx\",\"name\":%s,\"cat\":%s,\"ask\":%lld,\"flip\":%lld,\"broken\":%s}", first ? "" : ",", (unsigned long long)p.m->key, phone::js(modelName(*p.m)).c_str(),
                       phone::js(p.m->category).c_str(), (long long)p.ask, (long long)p.sells, brokenJson(p.m->key, p.fix).c_str());
        first = false;
    }
    s += "],\"tunes\":[";  // the workshop's list
    for (const Tune& t : kTunes) {
        s += util::fmt("%s{\"id\":\"%s\",\"name\":\"%s\",\"steps\":[", &t == kTunes ? "" : ",", t.id, t.name);
        for (int k = 0; k < t.most; ++k) s += util::fmt("%s[%lld,%s]", k ? "," : "", (long long)t.cost[k], phone::js(t.what[k]).c_str());
        s += "]}";
    }
    return s + "]";
}
// The app's "<place in the list>:<model key>" (2026-12-19; a bare place from older apps): the car at that place if it's still
// that model, else the first of that model, else -1. The list can change between the app drawing a page and a press (a car
// sold or bought meanwhile), and a place alone then picked another car.
int carFor(const std::string& id) {
    const size_t c = id.find(':');
    const int i = atoi(id.c_str());
    if (c == std::string::npos) return i >= 0 && i < int(g_cars.size()) ? i : -1;
    const uint64_t key = strtoull(id.c_str() + c + 1, nullptr, 16);
    if (i >= 0 && i < int(g_cars.size()) && g_cars[size_t(i)].key == key) return i;
    for (size_t k = 0; k < g_cars.size(); ++k)
        if (g_cars[k].key == key) return int(k);
    return -1;
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    // In the motorhome's rooms you're really at the camper, far from where it's parked: a car would be brought there.
    if (homes::inRv() && (act == "buy" || act == "project" || act == "claim" || act == "bring")) {
        const int i = act == "bring" ? carFor(id) : -1;
        return i >= 0 && g_cars[size_t(i)].isHome ? "You're in it" : "Step outside first";
    }
    if (act == "buy") {
        const uint64_t key = strtoull(id.c_str(), nullptr, 16);
        for (const models::Model& md : models::list(models::VEHICLES))
            if (md.key == key) {
                const std::string no = homes::cantAfford(priceOf(md));
                if (!no.empty()) return no;
                buy(md);
                return "Buying " + modelName(md);
            }
        return "No such car";
    }
    if (act == "lend" || act == "callback") {  // "<place>:<model>:<days>" (v1.31)
        const int i = carFor(id);
        return i < 0 ? "That car isn't in your garage any more" : act == "lend" ? lend(i, atoi(id.c_str() + id.rfind(':') + 1)) : callBack(i);
    }
    if (const int i = act == "buy" || act == "project" ? -1 : carFor(id); i >= 0 && isOut(g_cars[size_t(i)])) return outText(g_cars[size_t(i)]);
    if (act == "project") {  // one of today's project cars, by its model
        const uint64_t key = strtoull(id.c_str(), nullptr, 16);
        for (const Project& p : projects())
            if (p.m->key == key) {
                const std::string no = homes::cantAfford(p.ask);
                if (!no.empty()) return no;
                buy(*p.m, &p);
                return "Buying " + modelName(*p.m);
            }
        return "Somebody else bought that one";
    }
    if (act == "mend") {  // "<place>:<model>:<engine, tires, body or clean>" (v1.23)
        const int i = carFor(id);
        return i < 0 ? "That car isn't in your garage any more" : mend(i, id.substr(id.rfind(':') + 1));
    }
    if (act == "bring") {
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        if (g_cars[size_t(i)].wrecked) return g_cars[size_t(i)].name + " is wrecked: claim it on insurance";
        bringHere(i);
        return "Bringing " + g_cars[size_t(i)].name;
    }
    if (act == "sell") {
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        if (g_cars[size_t(i)].key == rvKey() && homes::inRv()) return "Step outside first";
        sell(i);
        return "Selling " + g_cars[size_t(i)].name;
    }
    if (act == "rename") {  // "<place>:<model>:<name>", no name: the model's own again (v1.22)
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        const size_t a = id.find(':'), b = a == std::string::npos ? a : id.find(':', a + 1);
        const std::string named = b == std::string::npos ? "" : cleanName(id.substr(b + 1));
        if (career::rests("car." + g_cars[size_t(i)].name)) return career::restsText();
        const std::string was = g_cars[size_t(i)].name;
        g_cars[size_t(i)].name = freshName(named.empty() ? modelName(g_cars[size_t(i)].key) : named, i);
        for (const char* k : {"washed.", "bent.", "dirty."}) if (const std::string v = care().get(k + was); !v.empty()) care().set(k + was, ""), care().set(k + g_cars[size_t(i)].name, v);
        saveCare();
        if (g_cars[size_t(i)].blip) engine::blips::remove(g_cars[size_t(i)].blip);  // its marker is made again, with the new name
        save();
        return "Now called " + g_cars[size_t(i)].name;
    }
    if (act == "papers") {
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        const std::string no = homes::cantAfford(papersFee(g_cars[size_t(i)]));
        if (!no.empty()) return no;
        buyPapers(i);
        return "Papers for " + g_cars[size_t(i)].name;
    }
    if (act == "tune") {  // "<place>:<model>:<engine, brakes, tires or body>" (v1.21)
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        const Car& c = g_cars[size_t(i)];
        const std::string what = id.substr(id.rfind(':') + 1);
        size_t k = 0;
        while (k < 4 && what != kTunes[k].id) ++k;
        if (k == 4 || kindOf(g_cars[size_t(i)]) != 0) return "The workshop does road cars only";
        if (c.wrecked) return c.name + " is wrecked: claim it on insurance first";
        const bool here = c.v.valid() && game::exists(c.v) && (same(c.v, game::vehicle()) || game::dist(game::coords(c.v), game::coords(game::me())) < 12.f + vehicles::reachOf(c.key));
        if (c.in.empty() && !here) return "Stand beside it, or keep it in a garage of yours";
        if (c.tune[k] >= kTunes[k].most) return "It has that already";
        const int64_t cost = kTunes[k].cost[c.tune[k]];
        const std::string no = homes::cantAfford(cost);
        if (!no.empty()) return no;
        jobs::post("workshop", [i, k, key = c.key, was = c.tune[k], cost] {
            if (i >= int(g_cars.size()) || g_cars[size_t(i)].key != key || g_cars[size_t(i)].tune[k] != was) return;
            std::string how;
            if (!homes::charge(cost, &how)) return util::notify("%s", how.c_str());
            Car& car = g_cars[size_t(i)];
            ++car.tune[k];
            save();
            phone::touch();
            util::log("garage: workshop: %s: %s %d for %lld (%s)", car.name.c_str(), kTunes[k].id, car.tune[k], (long long)cost, how.c_str());
            util::notify("%s: %s fitted (%s, %s)", car.name.c_str(), kTunes[k].name, homes::moneyText(cost).c_str(), how.c_str());
        });
        return std::string("Working on the ") + util::lower(kTunes[k].name);
    }
    if (act == "claim") {
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        claim(i);
        return "Claiming " + g_cars[size_t(i)].name;
    }
    if (act == "go") {
        const int i = carFor(id);
        if (i < 0) return "That car isn't in your garage any more";
        goTo(i);
        return "Going to " + g_cars[size_t(i)].name;
    }
    return "Unknown request";
}

// ---- the motorhome (rv.h) ----
uint64_t rvKey() {
    static const uint64_t key = util::modelKey("journey");
    return key;
}
// (v1.25) Your own boat that you stand on (not at its wheel), lying still: there's a bed on board, or at least a deck.
bool boatUnderYou(Entity* e, std::string* name) {
    const Ped me = game::me();
    if (!g_loaded || PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return false;
    const Vector3 at = game::coords(me);
    for (Car& c : g_cars) {
        if (c.wrecked || !c.in.empty() || !game::exists(c.v) || game::dist(at, game::coords(c.v)) > 25.f) continue;
        if (kindOf(c) != 1 || ENTITY::GET_ENTITY_SPEED(c.v) > 1.5f || !PED::IS_PED_ON_SPECIFIC_VEHICLE(me, c.v)) continue;
        *e = c.v, *name = c.name;
        return true;
    }
    return false;
}
bool rvCar(RvCar* out) {
    if (!g_loaded) load();
    const Vector3 me = game::coords(game::me());
    const bool inside = homes::inRv();
    int best = -1;
    float rank = -1.f;
    for (size_t i = 0; i < g_cars.size(); ++i) {
        const Car& c = g_cars[i];
        if (c.key != rvKey()) continue;
        const float d = game::dist(me, game::exists(c.v) ? game::coords(c.v) : c.at);
        float r = c.wrecked ? 0.f : c.placed && c.in.empty() ? 2.f : 1.f;
        if (c.isHome && inside) r = 9.f;                       // the one you went into, whatever has become of it
        else if (r == 2.f && d < 25.f) r = 4.f - d / 25.f;     // the one you're standing at
        else if (c.isHome) r += 0.5f;
        if (r > rank) best = int(i), rank = r;
    }
    if (best < 0) return false;
    for (size_t i = 0; i < g_cars.size(); ++i) g_cars[i].isHome = int(i) == best;
    const Car& c = g_cars[size_t(best)];
    const bool here = game::exists(c.v);
    *out = {best, c.key, c.name, c.in, c.placed && c.in.empty(), c.wrecked, here ? c.v : Vehicle{}, here ? game::coords(c.v) : c.at, here ? game::heading(c.v) : c.heading};
    return true;
}
// ---- for the Mod Shop (modshop.cpp, v1.16) ----
int shopCar(const std::string& id) { if (!g_loaded) load(); return carFor(id); }
Vehicle shopVehicle(int i) {  // in the world now, not wrecked
    if (i < 0 || i >= int(g_cars.size())) return Vehicle{};
    const Car& c = g_cars[size_t(i)];
    return !c.wrecked && c.v.valid() && game::exists(c.v) ? c.v : Vehicle{};
}
std::string shopName(int i) { return i >= 0 && i < int(g_cars.size()) ? g_cars[size_t(i)].name : std::string(); }
uint64_t shopKey(int i) { return i >= 0 && i < int(g_cars.size()) ? g_cars[size_t(i)].key : 0; }
// What its parts are priced from: what you paid, else its list price, else a mid-range car's.
int64_t shopBase(int i) {
    if (i < 0 || i >= int(g_cars.size())) return 50000;
    const Car& c = g_cars[size_t(i)];
    if (c.paid > kPapersOnly) return c.paid;
    const int64_t p = worthOf(c.key);
    return p > 0 ? p : 50000;
}
const std::vector<uint32_t>& shopParts(int i) { static const std::vector<uint32_t> none; return i >= 0 && i < int(g_cars.size()) ? g_cars[size_t(i)].items : none; }
void shopKeep(int i, const std::vector<uint32_t>& items) {  // bought: these are its parts now
    if (i < 0 || i >= int(g_cars.size())) return;
    g_cars[size_t(i)].items = items;
    save();
}

}  // namespace garage
