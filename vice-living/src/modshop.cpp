// Vice Living - Mod Shop (v1.16): paint, wraps, liveries, wheels and parts for any car, bike, boat or aircraft of yours, from
// the Cars app, while you're in it or beside it. Highlight a part and it goes on the vehicle for you to see; buy it (Enter,
// twice) and it stays, saved with the vehicle (garage.txt); leave the kind of part and anything not bought comes off again.
// On foot you're turned to face the vehicle, so it's in view behind the phone. No camera of its own: the game draws the
// phone only from its own view (with a script camera on it was gone, tried 2026-12-21), and in a vehicle the phone view is
// from the driver's seat.
//
// Kerosene's Mod Shop rules, in a copy of our own (myshop.cpp, MIT, see LICENSE-Kerosene): the parts list
// (vehicle-parts.txt, made from the game's files: which parts each mod kit takes, their kinds and names), the fit and
// take-off natives, and the first-livery quirk. Real Garages VI's Rafi's Garage (korpsicle, MIT) showed the shape of it:
// a part on the car while it's highlighted, and leaving puts back what wasn't bought.
#include "kerosene.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

namespace garage {  // garage.cpp
int shopCar(const std::string& id);
Vehicle shopVehicle(int i);
std::string shopName(int i);
uint64_t shopKey(int i);
int64_t shopBase(int i);
void shopKeep(int i, const std::vector<uint32_t>& items);
}
namespace phone { void writeShop(const std::string& json); }
namespace vehicles { float reachOf(uint64_t key); }  // vehspot.cpp  // phone.cpp: phone\modshop.json and its served copy

namespace modshop {
namespace {
// ---- the parts list (Kerosene's vehicle-parts.txt format: T kinds, I parts, S shared lists, K kits) ----
struct Type { uint32_t slot = 0, none = 0; std::string group, label; };  // none: the item that stands for "nothing" in the slot
struct Part { uint32_t id = 0; int type = 0; std::string name; };
struct Kit { std::vector<uint32_t> items, lists; };
std::vector<Type> g_types;
std::vector<Part> g_parts;
std::unordered_map<uint32_t, int> g_at;  // item -> g_parts
std::unordered_map<uint32_t, std::vector<uint32_t>> g_lists;
std::unordered_map<uint32_t, Kit> g_kits;
bool g_read = false;

std::vector<uint32_t> hashes(const std::string& s) {
    std::vector<uint32_t> o;
    for (const std::string& h : util::split(s, ' '))
        if (uint32_t v = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) o.push_back(v);
    return o;
}
void readFile() {
    if (g_read) return;
    g_read = true;
    for (const std::string& l : util::readLines(util::dataDir() + L"vehicle-parts.txt")) {
        if (l.size() < 4 || l[1] != ' ') continue;
        const std::string r = l.substr(2);
        if (l[0] == 'T') {
            Type t;
            const size_t a = r.find(' '), bar = r.find('|');
            if (a == std::string::npos || bar == std::string::npos || bar < a + 19) continue;
            t.slot = uint32_t(strtoul(r.c_str() + a + 1, nullptr, 16));
            t.none = uint32_t(strtoul(r.c_str() + a + 10, nullptr, 16));
            t.group = r.substr(a + 19, bar - a - 19);
            t.label = util::trim(r.substr(bar + 1));
            g_types.push_back(t);
        } else if (l[0] == 'I' && r.size() > 10) {
            Part p;
            p.id = uint32_t(strtoul(r.c_str(), nullptr, 16));
            p.type = atoi(r.c_str() + 9);
            const size_t b = r.find(' ', 9);
            if (b == std::string::npos || p.type < 0 || p.type >= int(g_types.size())) continue;
            p.name = util::trim(r.substr(b + 1));
            g_at[p.id] = int(g_parts.size());
            g_parts.push_back(p);
        } else if (l[0] == 'S' && r.size() > 9) {
            g_lists[uint32_t(strtoul(r.c_str(), nullptr, 16))] = hashes(r.substr(9));
        } else if (l[0] == 'K' && r.size() > 9) {
            const std::vector<std::string> f = util::split(r.substr(9), '|');
            if (f.empty()) continue;
            Kit k;
            if (f.size() > 1) k.items = hashes(f[1]);
            if (f.size() > 2) k.lists = hashes(f[2]);
            g_kits[uint32_t(strtoul(r.c_str(), nullptr, 16))] = k;
        }
    }
    util::log("mod shop: %zu parts of %zu kinds for %zu mod kits", g_parts.size(), g_types.size(), g_kits.size());
}

// ---- the vehicle ----
using Fitted = std::vector<uint32_t>;
bool fitted(const Vehicle& v, Fitted* out, uint32_t* kit = nullptr) {
    vmods::Info in;
    std::vector<vmods::Part> l;
    out->clear();
    if (!vmods::inspect(v, &in) || !vmods::parts(in, &l)) return false;
    for (const vmods::Part& p : l) out->push_back(p.hash);
    std::sort(out->begin(), out->end());
    if (kit) *kit = vmods::kit(in);
    return true;
}
bool has(const Fitted& f, uint32_t id) { return std::binary_search(f.begin(), f.end(), id); }
// Worker fiber. The first livery on a vehicle without one goes on but doesn't show; the next one does (Kerosene, seen on a
// Cheetah and a Lowline): a bare vehicle gets another livery for a moment first. Stripes don't go on over a livery.
void put(const Vehicle& v, uint32_t id) {
    constexpr uint32_t kLivery = 0x805D8F10u, kNoLivery = 0x6DFC6011u, kOwnIt = 0x1AA839DFu, kOldSkool = 0xCF431576u;
    auto a = g_at.find(id);
    if (a != g_at.end() && g_types[size_t(g_parts[size_t(a->second)].type)].slot == kLivery) {
        const uint32_t now = myshop::inSlot(v, kLivery);
        if (!now || now == kNoLivery || !g_at.count(now)) {
            myshop::fit(v, id == kOwnIt ? kOldSkool : kOwnIt);
            WAIT(600);
        }
    }
    if (a != g_at.end() && g_types[size_t(g_parts[size_t(a->second)].type)].slot == 0x46268FEEu) {
        const uint32_t now = myshop::inSlot(v, kLivery);
        if (now && now != kNoLivery) {
            myshop::fit(v, kNoLivery);
            WAIT(250);
        }
    }
    myshop::fit(v, id);
}
// Worker fiber. Waits until the list of parts stops changing.
Fitted settled(const Vehicle& v, const Fitted& before, double most = 0.9) {
    Fitted a = before, b;
    const double t0 = util::now();
    double changed = 0;
    while (util::now() - t0 < most) {
        WAIT(40);
        if (!fitted(v, &b)) break;
        if (b != a) { a = b; changed = util::now(); }
        if (changed && util::now() - changed > 0.15) break;
    }
    return a;
}

// ---- the shop: the kinds of part this vehicle takes, as the app lists them ----
struct Kind { std::string group, label; std::vector<int> parts; std::vector<std::pair<uint32_t, uint32_t>> slots; };  // slots: (slot, none)
std::vector<Kind> g_kinds;
int g_car = -1;               // the vehicle's place in the garage list
std::string g_carId;          // as the app named it ("<place>:<model key>")
Vehicle g_v;
Fitted g_bought;              // its parts as bought: what a look at another part goes back to
uint32_t g_want = 0, g_showing = 0;  // the part to show on it, and the one on it to show (0: as bought)
bool g_open = false, g_working = false, g_hold = false;  // g_hold: tests, open without the phone out
double g_awaySince = 0;
int g_seq = 0;

const char* const kGroupOrder[] = {"Paint", "Wraps & Liveries", "Wheels & Tires", "Body", "Performance", "Engine & Exhaust", "Stance",
                                   "Lights & Neon", "Windows", "Interior", "Trim Finishes", "Motorcycle Parts", "License Plates", "Full Builds"};
int groupRank(const std::string& g) {
    for (int k = 0; k < int(std::size(kGroupOrder)); ++k)
        if (g == kGroupOrder[k]) return k;
    return -1;  // "Restore" (wear and dirt) and anything new: not sold
}
// The price of one part of a kind: a share of what the vehicle is worth, by kind (paint is cheap, performance dear).
int64_t priceOf(const Kind& k, int64_t base) {
    double f = 0.02;
    int64_t lo = 500;
    const std::string& g = k.group;
    if (g == "License Plates") return 150;
    if (g == "Paint") f = 0.012, lo = 300;
    else if (g == "Wraps & Liveries") f = 0.03, lo = 800;
    else if (g == "Wheels & Tires") f = k.label == "Wheels" ? 0.03 : 0.008, lo = k.label == "Wheels" ? 800 : 200;
    else if (g == "Performance") f = 0.06, lo = 2000;
    else if (g == "Lights & Neon") f = 0.01, lo = 300;
    else if (g == "Windows") f = 0.006, lo = 200;
    else if (g == "Interior") f = 0.012, lo = 300;
    else if (g == "Trim Finishes") f = 0.008, lo = 250;
    else if (g == "Full Builds") f = 0.12, lo = 5000;
    const int64_t p = std::min<int64_t>(250000, std::max<int64_t>(lo, int64_t(double(base) * f)));
    return (p + 25) / 50 * 50;
}
// The kinds of part a mod kit takes, grouped and in the order the app shows them.
void kindsFor(uint32_t kit) {
    g_kinds.clear();
    auto k = g_kits.find(kit);
    if (k == g_kits.end()) return;
    std::set<int> seen;
    std::vector<int> avail;
    auto add = [&](const std::vector<uint32_t>& l) {
        for (uint32_t id : l) {
            auto a = g_at.find(id);
            if (a != g_at.end() && seen.insert(a->second).second) avail.push_back(a->second);
        }
    };
    add(k->second.items);
    for (uint32_t l : k->second.lists) add(g_lists[l]);
    for (int i : avail) {
        const Type& t = g_types[size_t(g_parts[size_t(i)].type)];
        if (groupRank(t.group) < 0) continue;
        auto kd = std::find_if(g_kinds.begin(), g_kinds.end(), [&](const Kind& x) { return x.label == t.label && x.group == t.group; });
        if (kd == g_kinds.end()) { g_kinds.push_back(Kind{t.group, t.label, {}, {}}); kd = g_kinds.end() - 1; }
        kd->parts.push_back(i);
        if (std::find(kd->slots.begin(), kd->slots.end(), std::make_pair(t.slot, t.none)) == kd->slots.end()) kd->slots.push_back({t.slot, t.none});
    }
    std::stable_sort(g_kinds.begin(), g_kinds.end(), [](const Kind& a, const Kind& b) { return groupRank(a.group) < groupRank(b.group); });
}
const Kind* kindOfPart(uint32_t id, int* index = nullptr) {
    auto a = g_at.find(id);
    if (a == g_at.end()) return nullptr;
    for (size_t k = 0; k < g_kinds.size(); ++k)
        if (std::find(g_kinds[k].parts.begin(), g_kinds[k].parts.end(), a->second) != g_kinds[k].parts.end()) {
            if (index) *index = int(k);
            return &g_kinds[k];
        }
    return nullptr;
}

// phone\modshop.json: the vehicle, and each kind with its price, what's on now and every part ([id, name, on]).
void writeJson() {
    const int64_t base = garage::shopBase(g_car);
    std::string s = util::fmt("{\"seq\":%d,\"car\":%s,\"name\":%s,\"kinds\":[", ++g_seq, phone::js(g_carId).c_str(), phone::js(garage::shopName(g_car)).c_str());
    for (size_t k = 0; k < g_kinds.size(); ++k) {
        const Kind& kd = g_kinds[k];
        std::string on, parts;
        for (size_t j = 0; j < kd.parts.size(); ++j) {
            const Part& p = g_parts[size_t(kd.parts[j])];
            const bool isOn = has(g_bought, p.id);
            if (isOn && on.empty()) on = p.name;
            parts += util::fmt("%s[\"%08X\",%s,%d]", j ? "," : "", p.id, phone::js(p.name).c_str(), isOn ? 1 : 0);
        }
        // a kind that can be bare (a spoiler, a livery, neon): Take It Off. Not paint, wheels, tyres, plates or the interior.
        static const std::set<std::string> kBareable = {"Wraps & Liveries", "Body", "Performance", "Engine & Exhaust", "Lights & Neon", "Windows", "Motorcycle Parts", "Stance"};
        const bool off = kBareable.count(kd.group) && kd.label != "Wheel Size" && kd.label != "Suspension & Stance";
        s += util::fmt("%s{\"g\":%s,\"k\":%s,\"price\":%lld,\"on\":%s,\"off\":%d,\"parts\":[", k ? "," : "", phone::js(kd.group).c_str(), phone::js(kd.label).c_str(),
                       (long long)priceOf(kd, base), phone::js(on).c_str(), off ? 1 : 0) + parts + "]}";
    }
    phone::writeShop(s + "]}");
}

// On foot: turned to face the vehicle (radians; facing (dx, dy) is atan2(-dx, dy)), so it's in view behind the phone.
void faceIt() {
    const Ped me = game::me();
    if (game::vehicle().valid() || !game::exists(g_v)) return;
    const Vector3 a = game::coords(me), b = game::coords(g_v);
    if (std::hypot(b.x - a.x, b.y - a.y) < 0.5f) return;
    ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(b.x - a.x), b.y - a.y));
}

// Worker fiber, one at a time: puts on the part to show (g_want), or the vehicle back as bought, until it shows what's wanted.
void work() {
    if (g_working) return;
    g_working = true;
    jobs::post("Mod Shop", [] {
        for (int k = 0; k < 20; ++k) {
            const uint32_t want = g_open ? g_want : 0;
            if (want == g_showing || !game::exists(g_v)) break;
            const Vehicle v = g_v;
            if (g_showing && (!want || kindOfPart(want) != kindOfPart(g_showing))) {  // back as bought first
                myshop::restore(v, g_bought);
                g_showing = 0;
                continue;
            }
            Fitted before;  // nothing on to show, or one of the same kind (the new one takes its place)
            if (!fitted(v, &before)) break;
            put(v, want);
            settled(v, before, 0.6);
            g_showing = want;
        }
        if (!game::exists(g_v)) g_showing = 0;
        g_working = false;
    });
}

void close(const char* why) {
    if (!g_open) return;
    g_open = false, g_want = 0;
    if (g_showing) work();  // back as bought
    util::log("mod shop: closed (%s)", why);
}

// Worker fiber. Buys part `id` (kind price), fits it for good; the money back if it won't go on.
void buy(uint32_t id) {
    int ki = -1;
    const Kind* kd = kindOfPart(id, &ki);
    auto a = g_at.find(id);
    if (!kd || a == g_at.end()) return;
    const std::string name = g_parts[size_t(a->second)].name, label = kd->label;
    const int64_t price = priceOf(*kd, garage::shopBase(g_car));
    const Vehicle v = g_v;
    const int car = g_car;
    jobs::post("Mod Shop: buying", [id, name, label, price, v, car] {
        if (!game::exists(v)) return util::notify("The vehicle isn't here any more");
        Fitted before;
        if (!fitted(v, &before)) return util::notify("This vehicle's parts can't be read");
        if (has(g_bought, id)) return util::notify("%s is on it already", name.c_str());
        std::string how;
        if (!homes::charge(price, &how)) return util::notify("Can't buy %s: %s", name.c_str(), how.c_str());
        if (!has(before, id)) { put(v, id); before = settled(v, before); }
        if (!has(before, id)) {
            homes::refundBank(price);
            myshop::restore(v, g_bought);
            g_showing = 0;
            return util::notify("%s doesn't go with the parts on it: refunded", name.c_str());
        }
        g_bought = before, g_showing = 0, g_want = 0;
        garage::shopKeep(car, g_bought);
        writeJson();
        util::log("mod shop: bought %s (%s) for %lld", name.c_str(), label.c_str(), (long long)price);
        util::notify("%s: %s fitted (%s, %s)", label.c_str(), name.c_str(), homes::moneyText(price).c_str(), how.c_str());
    });
}
// Worker fiber. Takes a kind of part off (free): a slot that has a "nothing" item gets it, else what's there comes off.
void takeOff(int kind) {
    if (kind < 0 || kind >= int(g_kinds.size())) return;
    const auto slots = g_kinds[size_t(kind)].slots;
    const std::string label = g_kinds[size_t(kind)].label;
    const Vehicle v = g_v;
    const int car = g_car;
    jobs::post("Mod Shop: taking off", [slots, label, v, car] {
        if (!game::exists(v)) return;
        Fitted before;
        if (!fitted(v, &before)) return;
        if (g_showing) myshop::restore(v, g_bought), g_showing = 0;
        for (const auto& [slot, none] : slots) {
            const uint32_t now = myshop::inSlot(v, slot);
            if (none) myshop::fit(v, none);
            else if (now) myshop::takeOff(v, now);
        }
        const Fitted after = settled(v, before);
        if (after == before) return util::notify("%s: there's nothing to take off (some kinds always keep one)", label.c_str());
        g_bought = after;
        garage::shopKeep(car, g_bought);
        writeJson();
        util::notify("%s: taken off", label.c_str());
    });
}
}  // namespace

void forget() { if (g_open) close("the list of vehicles changed"); g_car = -1; }
bool open() { return g_open; }

// The Cars app: open (id "<place>:<model key>"), kind N (a kind's page: the vehicle back as bought), try PART (show it),
// untry, buy PART, off N (take that kind off), close.
std::string phoneAct(const std::string& act, const std::string& id) {
    if (act == "open") {
        readFile();
        if (g_types.empty()) return "The parts list (vehicle-parts.txt) is missing: install Vice Living again";
        const int i = garage::shopCar(id);
        if (i < 0) return "That vehicle isn't yours any more";
        const Vehicle v = garage::shopVehicle(i);
        const Vehicle mine = game::vehicle();
        if (!v.valid()) return "It isn't here: Bring It Here first";
        if (v != mine && game::dist(game::coords(v), game::coords(game::me())) > 12.f + vehicles::reachOf(game::modelOf(v))) return "Get in it, or stand beside it";
        if (ENTITY::GET_ENTITY_SPEED(v) > 1.5f) return "Stop first";
        Fitted f;
        uint32_t kit = 0;
        if (!fitted(v, &f, &kit) || !kit) return "The game doesn't say which parts this one has";
        kindsFor(kit);
        if (g_kinds.empty()) return "The game has no parts for this one";
        if (g_open && g_v != v) close("another vehicle");
        g_car = i, g_carId = id, g_v = v, g_bought = f, g_want = 0, g_showing = 0, g_open = true, g_awaySince = 0;
        writeJson();
        faceIt();
        util::log("mod shop: %s, %zu kinds", garage::shopName(i).c_str(), g_kinds.size());
        return "Mod Shop: " + garage::shopName(i);
    }
    if (!g_open) return "The Mod Shop is closed: open it again from your vehicle's page";
    if (act == "kind") {  // a kind's page opened: the vehicle as bought
        g_want = 0;
        work();
        return "";
    }
    if (act == "try") {
        const uint32_t p = uint32_t(strtoul(id.c_str(), nullptr, 16));
        g_want = has(g_bought, p) ? 0 : p;
        work();
        return "";
    }
    if (act == "untry") { g_want = 0; work(); return ""; }
    if (act == "buy") {
        const uint32_t p = uint32_t(strtoul(id.c_str(), nullptr, 16));
        auto a = g_at.find(p);
        if (a == g_at.end() || !kindOfPart(p)) return "Unknown part";
        g_want = 0;
        buy(p);
        return "Fitting " + g_parts[size_t(a->second)].name;
    }
    if (act == "off") { takeOff(atoi(id.c_str())); return "Taking it off"; }
    if (act == "close") { close("left in the app"); return ""; }
    return "Unknown request";
}

// UI fiber, every frame: the shop closes when the phone has been away a moment, the vehicle's gone or you walked off.
void tick(double now, bool phoneOut) {
    if (!g_open) return;
    if (!game::exists(g_v)) return close("the vehicle is gone");
    if (game::vehicle() != g_v && game::dist(game::coords(g_v), game::coords(game::me())) > 22.f + vehicles::reachOf(game::modelOf(g_v))) return close("you walked off");
    if (phoneOut || g_hold) { g_awaySince = 0; return; }
    if (!g_awaySince) g_awaySince = now;
    else if (now - g_awaySince > 0.8) close("the phone was put away");
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "state")
        return util::fmt("open %d car %d kinds %zu showing %08X want %08X bought %zu", g_open ? 1 : 0, g_car, g_kinds.size(), g_showing, g_want, g_bought.size());
    if (sub == "hold") { g_hold = arg != "0"; return g_hold ? "held open without the phone" : "closes with the phone"; }
    if (!sub.empty()) return phoneAct(sub, arg);  // the app's requests by hand: open ID | kind N | try PART | buy PART | off N | close
    return "shop state | hold 0|1 | open ID | kind N | try PART | untry | buy PART | off N | close";
}
}  // namespace modshop
