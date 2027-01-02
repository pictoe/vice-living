// Vice Living - Garages (2026-12-17): the garages no mission or activity uses (140 of the 175 house garages placed on the
// map), for sale in the Real Estate app. garages.txt comes from character-creator\homes\make_garages.py.
//  * The phone only sells them (buy, sell, go there), as with homes.
//  * At your garage's door, in a car: E / D-pad right parks it inside. It's kept there with its paint and parts (a car you
//    took off the street becomes one of your cars, garage.cpp) and is taken out of the world.
//  * On foot at the door: E takes the car out onto the driveway with you at the wheel; hold E for the next car.
//  * The door: the side of the garage with open, flat ground in front of it (and the roller door, an object, in it). It's
//    found the first time you come near and remembered in garages.ini.
//  * v1.16 (issue #9): the real roller door (doors.cpp) lifts as you come up to your garage and comes down when you've
//    gone. Drive in and stop: E parks it there. On foot, E takes a car out inside the garage, facing the open door.
// State: garages.ini (own.<id>=1, paid.<id>, door.<id>=x,y,z,heading). The cars: garage.txt's tenth column.
#include "prompts.h"
#include "worlds.h"
#include "career.h"
#include "config.h"
#include "story.h"
#include "kerosene.h"
#include "lang.h"
#include "parts.h"
#include "labels.h"
#include "doors.h"
#include "bar.h"
#include <map>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace garage {  // garage.cpp: the cars themselves
int keptIn(const std::string& gid, std::vector<int>* list);
std::string carName(int i);
std::string park(const std::string& gid, Vector3 standAt, float standHeading);  // worker fiber
bool takeOut(int i, Vector3 at, float heading);                                  // worker fiber
int releaseFrom(const std::string& gid);
int besideKept(const Vector3& me);               // on foot within reach of a car that stands in a garage of yours; -1
void getIn(int i);
bool standsThere(int i);                          // kept, and its car stands in the room: no need to take it out
bool keptCar(const Vehicle& v);                   // this one is kept in a garage of yours already
bool isYours(const Vehicle& v);
std::string leaveHere(const std::string& gid);    // worker fiber: it stays where it stands, and you get out
}
namespace homes {  // homes.cpp: a garage on a home's lot comes with the home
std::string payBack(int64_t amount);
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
bool ownsHome(const std::string& id);
std::string homeLabel(const std::string& id);
bool drivenByYou(const Vehicle& v);
void hideThing(const Entity& e);  // out of sight and out of the way, its light too; and back
void showThing(const Entity& e);
std::string useKey();  // the use key's name for the device in use (v1.16)
}

namespace phone { void touch(); }  // phone.cpp: write the apps' list again soon

namespace garages {
extern std::string g_justBought;  // below
void lastOwners(double now, const std::string& behind);  // below
namespace {

struct Garage {
    std::string id, label, district, region, design;
    Vector3 origin{};
    float yaw = 0.f;
    Vector3 mn{}, mx{};  // the room, local
    int spaces = 1;
    int64_t price = 0;
    std::string door;  // x,y,z,heading from the list (found by the studio's survey); garages.ini's door.<id> wins
    std::string home;  // the home whose lot it's on (homes.txt id): it comes with that home, never sold on its own
    int side = -1;     // the side its design has the roller door on (from the survey): preferred when it's open
    int blip = 0;
    bool blipMine = false;  // the blip drawn is the owned kind
};
std::vector<Garage> g_all;
util::Ini g_ini;
bool g_loaded = false;
std::atomic<bool> g_finding{false};
double g_nextFind = 0;
int g_pick = 0;                        // which kept car the door's prompt offers
std::string g_pickFor;
double g_fadeStart = 0, g_fadeUntil = 0;  // the screen darkens while a car goes in or comes out
std::atomic<bool> g_working{false};
std::string g_looked;  // the garage whose room was looked through for things in the way of the cars, twice at least

std::wstring listPath() { return util::dataDir() + L"garages.txt"; }
std::wstring iniPath() { return worlds::dir() + L"garages.ini"; }
void saveIni() { g_ini.save(iniPath(), "Vice Living: your garages. own.<id>=1, paid.<id>, door.<id>=x,y,z,heading (found in the game)"); }
bool owned(const Garage& g) { return config::part(config::Garages) && (g_ini.geti("own." + g.id, 0) == 1 || (!g.home.empty() && homes::ownsHome(g.home))); }

void load() {
    g_loaded = true;
    g_all.clear();
    for (const std::string& raw : util::readLines(listPath())) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 17) continue;
        Garage g;
        g.id = f[0], g.label = f[1], g.district = f[2], g.region = f[3];
        auto fl = [&](size_t i) { return strtof(f[i].c_str(), nullptr); };
        g.origin = game::vec(fl(4), fl(5), fl(6));
        g.yaw = fl(7);
        g.mn = game::vec(fl(8), fl(9), fl(10));
        g.mx = game::vec(fl(11), fl(12), fl(13));
        g.spaces = std::max(1, atoi(f[14].c_str()));
        g.price = _atoi64(f[15].c_str());
        g.design = f[16];
        if (f.size() >= 18) g.door = util::trim(f[17]);
        if (f.size() >= 19) g.home = util::trim(f[18]);
        if (f.size() >= 20) g.side = atoi(f[19].c_str());
        g_all.push_back(g);
    }
    g_ini.load(iniPath());
}

Vector3 world(const Garage& g, float x, float y, float z) {
    const float c = std::cos(g.yaw), s = std::sin(g.yaw);
    return game::vec(g.origin.x + x * c - y * s, g.origin.y + x * s + y * c, g.origin.z + z);
}
Vector3 centre(const Garage& g) { return world(g, (g.mn.x + g.mx.x) / 2, (g.mn.y + g.mx.y) / 2, g.mn.z); }
bool doorOf(const Garage& g, Vector3* at, float* heading) {
    const std::string known = g_ini.get("door." + g.id);
    const std::vector<std::string> f = util::split(known.empty() ? g.door : known, ',');
    if (f.size() < 4) return false;
    *at = game::vec(strtof(f[0].c_str(), nullptr), strtof(f[1].c_str(), nullptr), strtof(f[2].c_str(), nullptr));
    *heading = strtof(f[3].c_str(), nullptr);
    return true;
}
// the point just in front of the door (the car's spot is 3.6 m out; this is 1.6 m out)
Vector3 doorFront(Vector3 spot, float heading) {
    return game::vec(spot.x + std::sin(heading) * 2.0f, spot.y - std::cos(heading) * 2.0f, spot.z);
}

// Inside the garage's room (margin m round it)
bool inside(const Garage& g, const Vector3& p, float margin) {
    const float c = std::cos(g.yaw), s = std::sin(g.yaw), dx = p.x - g.origin.x, dy = p.y - g.origin.y;
    const float lx = dx * c + dy * s, ly = -dx * s + dy * c, lz = p.z - g.origin.z;
    return lx > g.mn.x - margin && lx < g.mx.x + margin && ly > g.mn.y - margin && ly < g.mx.y + margin && lz > g.mn.z - 1.5f && lz < g.mx.z + 1.0f;
}
// The real roller door (v1.16): the lockable door nearest the middle of the door's wall, within 4.5 m
bool realDoor(Vector3 spot, float hd, doors::Door* out) {
    const Vector3 wall = game::vec(spot.x + std::sin(hd) * 3.6f, spot.y - std::cos(hd) * 3.6f, spot.z);
    for (const doors::Door& d : doors::around(wall, 4.5f))
        if (doors::lockable(d) && std::fabs(d.at.z - wall.z) < 5.f) { *out = d; return true; }
    return false;
}
struct Lifted { uint64_t id; bool wasLocked, up; double since; };  // up: told to open (before that, only unlocked)
std::map<std::string, Lifted> g_lifted;  // garage id -> its door, lifted by us
bool lifted(const Garage& g) { const auto it = g_lifted.find(g.id); return it != g_lifted.end() && it->second.up; }
// UI fiber, a few times a second: your garages' doors up while you're at them (or in them), down when you've gone.
// Issue #13: not during a teleport or in the 3 s after one, while the place streams in or out; unlocked first and
// opened once the lock is off (a door is unlocked a frame or more after it's asked); 3 m of slack before it comes down again.
void doorTick(double now) {
    static double landed = -1e9;
    if (teleport::busy()) landed = now;
    if (now - landed < 3.0) return;
    const Vector3 me = game::coords(game::me());
    const bool driving = game::vehicle().valid();
    for (const Garage& g : g_all) {
        const bool mine = owned(g);
        const auto it = g_lifted.find(g.id);
        const bool held = it != g_lifted.end();
        if (!mine && !held) continue;
        Vector3 spot; float hd;
        if (!doorOf(g, &spot, &hd)) continue;
        const Vector3 front = doorFront(spot, hd);
        const float reach = (driving ? 14.f : 9.f) + (held ? 3.f : 0.f);
        const bool here = std::fabs(me.z - front.z) < 4.f && (std::hypot(me.x - front.x, me.y - front.y) < reach || inside(g, me, 0.5f));
        const bool at = mine && here;
        if (!mine && here) continue;  // just sold while you're in it: its door shuts once you're out, not on you
        if (at && !(held && it->second.up)) {
            doors::Door d;
            if (game::dist(me, front) > 40.f || !realDoor(spot, hd, &d)) continue;
            if (!held && (d.flags & 1u)) {  // unlocked now, opened at the next look
                doors::request(d.id, false);
                g_lifted[g.id] = {d.id, true, false, now};
                continue;
            }
            if (held && (d.flags & 1u) && now - it->second.since < 2.0) continue;  // still locked: up to 2 s
            if (!inside(g, me, 0.f)) lastOwners(now, g.id);
            doors::setOpen(d.id, 1.0f);
            g_lifted[g.id] = {d.id, held && it->second.wasLocked, true, now};
            util::log("garages: %s: its door %016llX up (flags %08X)", g.label.c_str(), (unsigned long long)d.id, d.flags);
        } else if (!at && held) {
            const Lifted l = it->second;
            g_lifted.erase(it);
            bool known = false;  // still in the game's door list
            for (const doors::Door& d : doors::all(false)) if (d.id == l.id) { known = true; break; }
            if (known && l.up) doors::setOpen(l.id, 0.0f);
            if (known && l.wasLocked) doors::request(l.id, true);
            util::log("garages: %s: its door %s", g.label.c_str(), known ? "down" : "is gone from the game's list");
        }
    }
}

// ---- finding the door (worker fiber, the garage streamed in) ----
struct Probe { bool hit = false; Vector3 end{}; Entity e{}; };
Probe probe(Vector3 a, Vector3 b, int flags) {
    Probe p;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, flags, game::me(), 4);  // 4: glass counts
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF) && std::isfinite(end[2])) {
        p.hit = true, p.end = game::vec(end[0], end[1], end[2]);
        std::memcpy(&p.e, ent, sizeof(p.e) < sizeof(ent) ? sizeof(p.e) : sizeof(ent));
    }
    return p;
}
struct SideScore { int clear = 0; bool ground = false; bool doorObj = false; float gz = 0; float score = -1; Vector3 spot{}; float heading = 0; };
std::string g_lastFind;
// Each side of the room: rays straight out from 0.7 m to 6 m in front of it (clear = nothing there: no house, no fence),
// ground 3.6 m out near the garage's floor height, and from inside the room a ray at the wall that meets an object right at
// the wall (the roller door; the walls themselves are the map).
bool findDoor(const Garage& g, Vector3* spot, float* heading, int force = -1) {
    const float floorZ = g.origin.z + g.mn.z;
    struct S { float x, y, nx, ny, w; };
    const float cx = (g.mn.x + g.mx.x) / 2, cy = (g.mn.y + g.mx.y) / 2;
    const S sides[4] = {{g.mn.x, cy, -1, 0, g.mx.y - g.mn.y}, {g.mx.x, cy, 1, 0, g.mx.y - g.mn.y},
                        {cx, g.mn.y, 0, -1, g.mx.x - g.mn.x}, {cx, g.mx.y, 0, 1, g.mx.x - g.mn.x}};
    const float c = std::cos(g.yaw), s = std::sin(g.yaw);
    const Vector3 mid = world(g, cx, cy, g.mn.z + 1.2f);
    SideScore best, forced;
    g_lastFind.clear();
    for (int k = 0; k < 4; ++k) {
        const S& sd = sides[k];
        const Vector3 wc = world(g, sd.x, sd.y, g.mn.z);
        const float nx = sd.nx * c - sd.ny * s, ny = sd.nx * s + sd.ny * c;  // outward, in the world
        const float tx = -ny, ty = nx;                                         // along the wall
        SideScore sc;
        for (float off : {-0.3f, 0.f, 0.3f}) {
            const float ox = tx * off * sd.w, oy = ty * off * sd.w;
            const Vector3 a = game::vec(wc.x + ox + nx * 0.7f, wc.y + oy + ny * 0.7f, floorZ + 1.0f);
            const Vector3 b = game::vec(wc.x + ox + nx * 6.0f, wc.y + oy + ny * 6.0f, floorZ + 1.0f);
            if (!probe(a, b, 17).hit) ++sc.clear;
        }
        const Vector3 g0 = game::vec(wc.x + nx * 3.6f, wc.y + ny * 3.6f, floorZ + 2.5f);
        const Probe down = probe(g0, game::vec(g0.x, g0.y, floorZ - 2.5f), 1);
        sc.ground = down.hit && std::fabs(down.end.z - floorZ) < 1.3f;
        sc.gz = down.hit ? down.end.z : floorZ;
        const Probe in = probe(mid, game::vec(wc.x + nx * 0.6f, wc.y + ny * 0.6f, floorZ + 1.2f), 16);
        const float wallD = std::hypot(wc.x - mid.x, wc.y - mid.y);
        sc.doorObj = in.hit && std::fabs(std::hypot(in.end.x - mid.x, in.end.y - mid.y) - wallD) < 0.5f;
        sc.score = float(sc.clear) * 2.f + (sc.ground ? 3.f : 0.f) + (sc.doorObj ? 4.f : 0.f) + (sd.w > 4.0f ? 0.5f : 0.f);
        if (k == g.side && sc.score >= 5.f) sc.score += 6.f;  // the design's door side, when there's open ground there
        sc.spot = game::vec(wc.x + nx * 3.6f, wc.y + ny * 3.6f, sc.gz);
        sc.heading = std::atan2(-nx, ny);  // facing away from the door, ready to drive off
        g_lastFind += util::fmt("side %d: clear %d ground %d door %d score %.1f; ", k, sc.clear, sc.ground ? 1 : 0, sc.doorObj ? 1 : 0, sc.score);
        if (sc.score > best.score) best = sc;
        if (k == force) forced = sc;
    }
    if (force >= 0 && force < 4) { *spot = forced.spot, *heading = forced.heading; return true; }  // chosen by eye (dev command side)
    if (best.score < 5.f) return false;  // no side with open ground: nothing streamed yet, or a garage you can't drive to
    *spot = best.spot, *heading = best.heading;
    return true;
}
void rememberDoor(const Garage& g, Vector3 at, float hd) {
    g_ini.set("door." + g.id, util::fmt("%.2f,%.2f,%.2f,%.3f", at.x, at.y, at.z, hd));
    saveIni();
}

// ---- blips ----
void updateBlips() {
    if (!engine::blips::available()) return;
    labels::dropOldMarkers();
    for (Garage& g : g_all) {
        const bool mine = owned(g);
        if (!mine && (g_ini.geti("map." + g.id, 0) != 1 || !config::part(config::Garages))) { if (g.blip) engine::blips::remove(g.blip); continue; }  // (v1.18, #9: one for sale shown from the phone)
        if (g.blip && !engine::blips::exists(g.blip)) g.blip = 0;
        if (g.blip && mine != g.blipMine) engine::blips::remove(g.blip);  // bought or sold: the other kind
        if (!g.blip) {
            g.blipMine = mine;
            g.blip = engine::blips::addAt(toVec3(centre(g)), util::joaat(mine ? "blip_style_safehouse" : "blip_style_store"));
            engine::blips::setIcon(g.blip, labels::garage());
            if (!mine) engine::blips::setScale(g.blip, 0.7f);
            labels::nameBlip(g.blip, "garage_" + g.id, mine ? g.label : "For sale: " + g.label, !mine);
        }
    }
}

int find(const std::string& id) {
    for (size_t i = 0; i < g_all.size(); ++i)
        if (g_all[i].id == id || g_all[i].label == id) return int(i);
    return -1;
}
int64_t sellsFor(const Garage& g) {
    const int64_t paid = _atoi64(g_ini.get("paid." + g.id, std::to_string(g.price)).c_str());
    return paid * 70 / 100;
}

void buy(int i) {
    if (i < 0) return;
    const Garage g = g_all[size_t(i)];
    if (owned(g)) return util::notify("%s is yours already", g.label.c_str());
    if (!g.home.empty()) return util::notify("%s comes with %s: buy the home in Real Estate", g.label.c_str(), homes::homeLabel(g.home).c_str());
    jobs::post("Buying a garage", [g] {
        if (owned(g)) return;  // Buy pressed twice: the first one bought it
        std::string how;
        if (!homes::charge(g.price, &how)) return util::notify("Can't buy %s: %s", g.label.c_str(), how.c_str());
        g_ini.seti("own." + g.id, 1);
        g_ini.set("paid." + g.id, std::to_string(g.price));
        saveIni();
        util::notify("You bought %s for %s (%s). %d space%s: drive up to its door to park.", g.label.c_str(), homes::moneyText(g.price).c_str(),
                     how.c_str(), g.spaces, g.spaces == 1 ? "" : "s");
    });
}
void sell(int i) {
    if (i < 0) return;
    Garage& g = g_all[size_t(i)];
    if (!owned(g)) return util::notify("%s isn't yours", g.label.c_str());
    if (!g.home.empty() && homes::ownsHome(g.home))
        return util::notify("%s goes with %s: it's sold with the home", g.label.c_str(), homes::homeLabel(g.home).c_str());
    if (career::rests(g.id)) return util::notify("%s", career::restsText().c_str());
    if (garage::keptIn(g.id, nullptr) > 0) return util::notify("Take your cars out of %s first", g.label.c_str());
    const int64_t back = g_ini.geti("test." + g.id, 0) == 1 ? 0 : sellsFor(g);
    for (const char* k : {"own.", "paid.", "test."}) g_ini.set(std::string(k) + g.id, "");
    saveIni();
    if (g.blip) engine::blips::remove(g.blip);
    const auto pay = [label = g.label, back] {  // waits for the wallet, so not on the phone's own thread
        const std::string where = homes::payBack(back);
        util::notify("Sold %s: %s back %s", label.c_str(), homes::moneyText(back).c_str(), where.c_str());
    };
    if (!jobs::post("Selling a garage", pay)) pay();
}
// Next to it, then the door (found now if it isn't known yet). Never onto its roof.
Vector3 offFrom(const Garage& g, int k) {  // 25 m off it: k 0 north, 1 east, 2 south, 3 west
    const Vector3 c = centre(g);
    static const float dx[4] = {0.f, 25.f, 0.f, -25.f}, dy[4] = {25.f, 0.f, -25.f, 0.f};
    return game::vec(c.x + dx[k & 3], c.y + dy[k & 3], 0.f);
}
void goTo(int i) {
    if (i < 0) return;
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    if (teleport::busy()) return util::notify("Still teleporting");
    const Garage g = g_all[size_t(i)];
    jobs::post("Going to a garage", [g] {
        Vector3 spot; float hd;
        const bool known = doorOf(g, &spot, &hd);
        teleport::Request r;
        r.mode = teleport::Mode::Ground;
        r.quiet = true, r.label = g.label;
        bool ok = false;
        // Your own garage: at the door, to park. One that isn't yours: out on the street in front, facing it (v1.11.1). At
        // a stranger's garage door you're in their yard, and the owner may attack (Garage 1, Port Gellhorn: wasted in 15 s).
        const bool mine = owned(g);
        if (known) {
            const float out = mine ? 2.0f : 16.0f;
            r.to = game::vec(spot.x + std::sin(hd) * out, spot.y - std::cos(hd) * out, spot.z);
            r.heading = true, r.headingRad = hd + 3.14159f;  // facing the door
            ok = teleport::land(r).ok;
        } else {
            // 25 m off it, north first; another side when the ground there doesn't load (a mansion's roof, the sea)
            for (int k = 0; k < 4 && !ok; ++k) { r.to = offFrom(g, k); ok = teleport::land(r).ok; }
        }
        if (!ok) return util::notify("Couldn't get to %s", g.label.c_str());
        if (!known) {
            WAIT(1500);  // its collision
            if (findDoor(g, &spot, &hd)) {
                rememberDoor(g, spot, hd);
                const float out = mine ? 2.0f : 16.0f;
                const Vector3 f = game::vec(spot.x + std::sin(hd) * out, spot.y - std::cos(hd) * out, spot.z);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(f.x, f.y, f.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
                ENTITY::SET_ENTITY_HEADING(game::me(), hd + 3.14159f);
            }
            util::log("garages: door of %s: %s", g.label.c_str(), g_lastFind.c_str());
        }
        util::notify("At %s", g.label.c_str());
    });
}

// ---- at the door ----
enum class Offer { None, Park, ParkInside, TakeOut, GetIn, Empty, Full };
struct Here { int g = -1; Offer what = Offer::None; Vector3 spot{}; float heading = 0; std::vector<int> cars; };
Here g_here;

void park(const Here h) {
    if (g_working) return;
    const Garage g = g_all[size_t(h.g)];
    if (h.what == Offer::ParkInside) {  // (v1.30) it stands there already: you only get out
        jobs::post("Parking", [g, mark = parts::held(g_working)] {
            const std::string r = garage::leaveHere(g.id);
            util::log("garages: left in %s: %s", g.label.c_str(), r.c_str());
            util::notify("%s", r.c_str());
        });
        return;
    }
    g_fadeStart = util::now(), g_fadeUntil = g_fadeStart + 2.4;
    jobs::post("Parking", [g, h, mark = parts::held(g_working)] {
        WAIT(700);  // dark first
        const Vector3 stand = doorFront(h.spot, h.heading);
        const std::string r = garage::park(g.id, game::vec(stand.x, stand.y, stand.z + 1.0f), h.heading + 3.14159f);
        util::log("garages: park in %s: %s", g.label.c_str(), r.c_str());
        util::notify("%s", r.c_str());
    });
}
void takeOut(const Here h, int car) {
    if (g_working) return;
    const Garage g = g_all[size_t(h.g)];
    g_fadeStart = util::now(), g_fadeUntil = g_fadeStart + 3.0;
    jobs::post("Taking a car out", [g, h, car, mark = parts::held(g_working)] {
        WAIT(700);
        Vector3 at = h.spot;  // garage::takeOut moves it beside you if the driveway is taken
        // the real door up (v1.16): the car comes out inside, facing the door (if it doesn't fit, takeOut moves it on out through the door)
        // In line with the door (v1.18, issue #10): straight out through it, at the room's middle depth. The room's middle
        // itself put the car among the shelving of Garage 1, Southside (a storeroom), off the line to the door.
        if (lifted(g)) {
            const Vector3 c = centre(g);
            const float fx = -std::sin(h.heading), fy = std::cos(h.heading);  // out through the door
            const float d = (h.spot.x - c.x) * fx + (h.spot.y - c.y) * fy;
            at = game::vec(h.spot.x - fx * d, h.spot.y - fy * d, h.spot.z);
        }
        const bool ok = garage::takeOut(car, game::vec(at.x, at.y, at.z + 0.3f), h.heading);
        util::log("garages: take out of %s: %s", g.label.c_str(), ok ? "done" : "failed");
        if (!ok) util::notify("Couldn't take it out: try again");
    });
}

}  // namespace

// The nearest garage of yours within r m of p (0 m inside its room), by name; "" if there's none (homes.cpp: guards, wanted level)
std::string yoursWithin(const Vector3& p, float r) {
    if (!g_loaded) load();
    std::string label;
    for (const Garage& g : g_all) {
        const float d = inside(g, p, 0.5f) ? 0.f : game::dist(p, g.origin);
        if (d < r && owned(g)) r = d, label = g.label;
    }
    return label;
}

// ---- the cars that stand in there (v1.30; garage.cpp keeps them) ----
bool have(const std::string& id) { if (!g_loaded) load(); const int i = find(id); return i >= 0 && owned(g_all[size_t(i)]); }  // garage.cpp: a rented car's place (v1.31)
bool inRoom(const std::string& id, const Vector3& p) { const int i = find(id); return i >= 0 && inside(g_all[size_t(i)], p, 0.1f); }
std::string roomAt(const Vector3& p, int* spaces) {
    if (!g_loaded) load();
    for (const Garage& g : g_all)
        if (game::dist(p, g.origin) < 40.f && inside(g, p, 0.f) && owned(g) && !career::rests(g.id)) { if (spaces) *spaces = g.spaces; return g.id; }
    return {};
}
bool floorAt(const Vector3& p, float* z) {  // straight down from p (the game's own ground height is the roof's here)
    const Probe d = probe(p, game::vec(p.x, p.y, p.z - 2.5f), 1 | 16);
    if (d.hit) *z = d.end.z;
    return d.hit;
}
bool closeTo(const std::string& id, const Vector3& me, float r) {
    const int i = find(id);
    if (i < 0) return false;
    const Vector3 c = centre(g_all[size_t(i)]);
    float z = 0.f;
    return game::dist(c, me) < r && floorAt(game::vec(c.x, c.y, c.z + 1.2f), &z) && std::fabs(z - c.z) < 0.8f;
}
// Side by side and, in a long room, one behind the other: the ones at the back first, all facing the door. Then the same
// places moved a little, for a room with a shelf along one wall.
struct Axes { Vector3 mid; float fx, fy, sx, sy, hd, deep, across, door; };  // the room seen from its door: f out through it, s to the side; door: how far its middle is off the room's
bool axes(const Garage& g, Axes* a) {
    Vector3 spot; float hd;
    if (!doorOf(g, &spot, &hd)) return false;
    const float c = std::cos(g.yaw), s = std::sin(g.yaw), fx = -std::sin(hd), fy = std::cos(hd);
    const bool alongX = std::fabs(fx * c + fy * s) > std::fabs(-fx * s + fy * c);  // out through the door, in the room's own frame
    *a = {centre(g), fx, fy, fy, -fx, hd, alongX ? g.mx.x - g.mn.x : g.mx.y - g.mn.y, alongX ? g.mx.y - g.mn.y : g.mx.x - g.mn.x, 0.f};
    a->door = (spot.x - a->mid.x) * a->sx + (spot.y - a->mid.y) * a->sy;
    return true;
}
std::vector<std::pair<Vector3, float>> slots(const std::string& id, float len, float wide) {
    std::vector<std::pair<Vector3, float>> v;
    const int i = find(id);
    Axes a;
    if (i < 0 || !axes(g_all[size_t(i)], &a)) return v;
    const float deep = a.deep, across = a.across;
    const int want = g_all[size_t(i)].spaces, fits = std::clamp(int((across - 0.3f) / (wide + 0.55f)), 1, 4), cols = std::min(fits, want);
    const int rows = std::clamp((want + cols - 1) / cols, 1, std::clamp(int((deep - 0.3f) / (len + 0.35f)), 1, 3));
    const float pitch = std::min(3.1f, (across - 0.2f) / float(cols)), spare = std::max(0.f, across / 2 - pitch * float(cols) / 2);
    const auto add = [&](int r, int k, float dOut, float dSide) {  // r 0: at the back wall
        float out = rows == 1 ? std::max(0.f, deep / 2 - len / 2 - 0.45f) : deep * ((float(r) + 0.5f) / float(rows) - 0.5f), side = std::clamp(a.door, -spare, spare) + pitch * (float(k) + 0.5f - float(cols) / 2);  // (one row: by the door, the workbench at the back stays)
        out += dOut, side += dSide;
        if (std::fabs(out) + len / 2 > deep / 2 + 0.1f || std::fabs(side) + wide / 2 > across / 2) return;
        v.push_back({game::vec(a.mid.x + a.fx * out + a.sx * side, a.mid.y + a.fy * out + a.sy * side, a.mid.z), a.hd});
    };
    for (const auto& d : {std::pair<float, float>{0.f, 0.f}, {0.f, 0.45f}, {0.f, -0.45f}, {0.6f, 0.f}, {-0.6f, 0.f}, {0.6f, 0.45f}, {0.6f, -0.45f}})
        for (int r = 0; r < rows; ++r) for (int k = 0; k < cols; ++k) add(r, k, d.first, d.second);
    return v;
}
std::string g_slotWhy;  // what was met there last (lab)
bool slotFree(const std::string& id, Vector3 at, float heading, float len, float wide) {
    const float fx = -std::sin(heading), fy = std::cos(heading), sx = fy, sy = -fx;
    const auto meets = [&](const Vector3& a, const Vector3& b) {
        const Probe p = probe(a, b, 1 | 16);
        if (!p.hit) return false;
        g_slotWhy = util::fmt("%.1f %.1f %.1f up, %016llX", p.end.x, p.end.y, p.end.z - at.z, game::exists(p.e) ? (unsigned long long)game::modelOf(p.e) : 0ull);
        if (game::exists(p.e) && ENTITY::IS_ENTITY_A_VEHICLE(p.e)) return false;  // (cars are looked at one by one)
        if (!game::exists(p.e) || !ENTITY::IS_ENTITY_AN_OBJECT(p.e)) return true;
        alignas(16) float mn[8] = {}, mx[8] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, game::modelOf(p.e), reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
        return std::max({mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]}) >= 0.9f;  // a bucket or a box is pushed aside
    };
    for (const float h : {0.28f, 0.6f, 1.1f})
        for (const float w : {0.f, 1.f, -1.f}) {  // along the car, its middle and both sides, and across both ends
            const float o = w * (wide / 2 - 0.05f), l = len / 2 - 0.1f;
            const Vector3 m = game::vec(at.x + sx * o, at.y + sy * o, at.z + h);
            if (meets(m, game::vec(m.x + fx * l, m.y + fy * l, m.z)) || meets(m, game::vec(m.x - fx * l, m.y - fy * l, m.z))) return false;
            if (w == 0.f) continue;
            const Vector3 a = game::vec(at.x + fx * l * w, at.y + fy * l * w, at.z + h);
            if (meets(a, game::vec(a.x + sx * wide / 2, a.y + sy * wide / 2, a.z)) || meets(a, game::vec(a.x - sx * wide / 2, a.y - sy * wide / 2, a.z))) return false;
        }
    for (float l = -len / 2 + 0.3f; l < len / 2 - 0.2f; l += 0.5f)  // and straight down: the lines above pass between the boards of a shelf
        for (const float w : {-0.35f, 0.f, 0.35f}) {
            const float x = at.x + fx * l + sx * wide * w, y = at.y + fy * l + sy * wide * w;
            if (meets(game::vec(x, y, at.z + 1.6f), game::vec(x, y, at.z + 0.3f))) return false;
        }
    return true;
}
// Room for the cars (v1.30): most of these garages are full of the last owner's things. What stands where the cars go, from
// there to the door, is put out of sight while the garage is yours; the workbench at the back and what hangs on the walls stays.
// A switch on the garage's page (junk.<id>=1) brings it all back.
struct Away { uint64_t key; Vector3 at; Entity e; };
std::map<std::string, std::vector<Away>> g_away;  // garage -> what was put out of sight there
bool clears(const Garage& g) { return config::part(config::CarsPart) && owned(g) && g_ini.geti("junk." + g.id, 0) != 1; }
void bringBack(const std::string& id) {
    const auto it = g_away.find(id);
    if (it == g_away.end()) return;
    int n = 0;
    for (const Away& a : it->second) if (game::exists(a.e)) homes::showThing(a.e), ++n;
    util::log("garages: %s: %d of the last owner's things shown again", id.c_str(), n);
    g_away.erase(it);
}
void clearRoom(double now) {
    static double next = 0;
    static int quiet = 0;  // looks in a row that found nothing new
    static std::string where;
    if (now < next) return;
    next = now + (quiet > 3 ? 4.0 : 1.0);
    for (const auto& kv : g_away) if (const int i = find(kv.first); i < 0 || !clears(g_all[size_t(i)])) return bringBack(kv.first);
    if (!parts::settled() || teleport::busy()) return;
    const Vector3 me = game::coords(game::me());
    const Garage* g = nullptr;
    for (const Garage& o : g_all) if (game::dist(me, o.origin) < 50.f && clears(o) && (!g || game::dist(me, o.origin) < game::dist(me, g->origin))) g = &o;
    Axes a;
    if (!g || !axes(*g, &a)) { where.clear(), g_looked.clear(); return; }
    if (where != g->id) where = g->id, quiet = 0, g_looked.clear();
    const float floorZ = g->origin.z + g->mn.z, len = 5.0f, wide = 2.1f;
    struct Lane { float from, to, side; };  // along the door's axis and across it, from the middle of the room
    std::vector<Lane> lanes;
    for (const auto& s : slots(g->id, len, wide)) {
        if (int(lanes.size()) >= g->spaces) break;
        const float dx = s.first.x - a.mid.x, dy = s.first.y - a.mid.y;
        lanes.push_back({dx * a.fx + dy * a.fy - len / 2 - 0.35f, a.deep / 2 + 0.3f, dx * a.sx + dy * a.sy});
    }
    std::vector<Away>& away = g_away[g->id];
    away.erase(std::remove_if(away.begin(), away.end(), [](const Away& x) { return !game::exists(x.e); }), away.end());
    std::vector<doors::PoolVeh> here;
    std::vector<doors::PoolVeh> all = doors::poolObjects();
    for (const doors::PoolVeh& o : doors::poolFixed()) if (game::dist(o.at, a.mid) < 15.f) all.push_back(o);  // what the room was made with: shelves, boxes, and the walls
    for (const doors::PoolVeh& o : all)
        if (std::isfinite(o.at.x) && inside(*g, o.at, 0.2f) && o.at.z > floorZ - 0.3f && std::none_of(away.begin(), away.end(), [&](const Away& x) { return x.key == o.model && game::dist(x.at, o.at) < 0.05f; }))
            here.push_back(o);
    const std::vector<doors::Door> leaves = doors::around(a.mid, a.deep + a.across);
    struct Foot { Vector3 at; float c, s, x0, x1, y0, y1, top; };
    const auto footOf = [](const doors::PoolVeh& o, const Entity& e) {
        alignas(16) float mn[8] = {}, mx[8] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, o.model, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
        const float h = game::heading(e);
        return std::make_pair(Foot{game::coords(e), std::cos(h), std::sin(h), mn[0], mx[0], mn[1], mx[1], game::coords(e).z + mx[2]}, game::coords(e).z + mn[2]);
    };
    static std::map<std::string, std::vector<Foot>> under;  // what went, for what lies on it
    std::vector<Foot>& gone = under[g->id];
    if (away.empty()) gone.clear();
    int n = 0;
    const auto hide = [&](const doors::PoolVeh& o, const Entity& e, const Foot& f) { homes::hideThing(e), away.push_back({o.model, o.at, e}), gone.push_back(f), ++n; };
    for (int round = 0; round < 3; ++round) {
        const int before = n;
        for (doors::PoolVeh& o : here) {
            if (!o.model) continue;  // gone already
            const float dx = o.at.x - a.mid.x, dy = o.at.y - a.mid.y, out = dx * a.fx + dy * a.fy, side = dx * a.sx + dy * a.sy;
            const bool close = std::any_of(lanes.begin(), lanes.end(), [&](const Lane& l) { return out > l.from - 2.f && out < l.to + 1.f && std::fabs(side - l.side) < wide / 2 + 2.f; });
            const bool on = std::any_of(gone.begin(), gone.end(), [&](const Foot& f) {
                const float x = (o.at.x - f.at.x) * f.c + (o.at.y - f.at.y) * f.s, y = -(o.at.x - f.at.x) * f.s + (o.at.y - f.at.y) * f.c;
                return x > f.x0 - 0.05f && x < f.x1 + 0.05f && y > f.y0 - 0.05f && y < f.y1 + 0.05f && o.at.z > f.at.z - 0.2f && o.at.z < f.top + 1.0f;
            });
            if (!on && (!close || round)) continue;
            if (std::any_of(leaves.begin(), leaves.end(), [&](const doors::Door& d) { return game::dist(d.at, o.at) < 0.6f; })) continue;
            const Entity e = doors::handleOf(o);
            if (!game::exists(e) || game::spawnedByKerosene(e) || ENTITY::GET_ENTITY_SCRIPT(e) != 0) { o.model = 0; continue; }
            const auto [f, low] = footOf(o, e);
            if (o.fixed && (f.x1 - f.x0 > 3.2f || f.y1 - f.y0 > 3.2f || f.top - low > 2.7f || f.top - low < 0.08f || low < floorZ - 0.15f || low > floorZ + 1.5f || f.top > floorZ + 2.75f)) {
                if (round == 0 && f.top - low > 0.3f && low < floorZ + 1.5f && quiet == 0 && !on)
                    util::log("garages: part of the building, stays: %016llX %.1f x %.1f x %.1f, %.2f up, at %.1f %.1f", (unsigned long long)o.model, f.x1 - f.x0, f.y1 - f.y0, f.top - low, low - floorZ, out, side);
                o.model = 0;
                continue;
            }
            bool meets = on;
            for (int u = 0; u <= 6 && !meets; ++u) for (int w = 0; w <= 6 && !meets; ++w) {
                const float x = f.x0 + (f.x1 - f.x0) * float(u) / 6.f, y = f.y0 + (f.y1 - f.y0) * float(w) / 6.f;
                const float px = f.at.x + x * f.c - y * f.s - a.mid.x, py = f.at.y + x * f.s + y * f.c - a.mid.y;
                const float po = px * a.fx + py * a.fy, ps = px * a.sx + py * a.sy;
                meets = low < floorZ + 1.5f && std::any_of(lanes.begin(), lanes.end(), [&](const Lane& l) { return po > l.from && po < l.to && std::fabs(ps - l.side) < wide / 2 + 0.4f; });
            }
            if (meets) hide(o, e, f), o.model = 0;
        }
        if (n == before && round) break;
    }
    // Still something solid where a car belongs? A whole side of a room can be one piece (Garage 1, Southside: shelves, cupboards and a rack in its middle,
    // 4.3 x 5.9 m in a room of 4.5 x 7): the car tipped over on it. So whatever isn't the room itself goes then.
    if (!n && quiet == 1) {
        std::vector<std::string> told;
        for (const Lane& l : lanes)
            for (float out = l.from + 0.5f; out < l.to - 0.4f; out += 0.3f)
                for (float w = -0.9f; w < 0.95f; w += 0.3f) {
                    const float px = a.mid.x + a.fx * out + a.sx * (l.side + w), py = a.mid.y + a.fy * out + a.sy * (l.side + w);
                    const Probe p = probe(game::vec(px, py, floorZ + 1.7f), game::vec(px, py, floorZ + 0.3f), 1 | 16);
                    if (!p.hit || (game::exists(p.e) && (ENTITY::IS_ENTITY_A_VEHICLE(p.e) || ENTITY::IS_ENTITY_AN_OBJECT(p.e)))) continue;
                    const doors::PoolVeh* best = nullptr;
                    float size = 1e9f;
                    for (const doors::PoolVeh& o : all) {
                        if (!o.fixed || !o.model || std::any_of(away.begin(), away.end(), [&](const Away& x) { return x.key == o.model && game::dist(x.at, o.at) < 0.05f; })) continue;
                        const Entity e = doors::handleOf(o);
                        if (!game::exists(e)) continue;
                        const auto [f, low] = footOf(o, e);
                        const float x = (p.end.x - f.at.x) * f.c + (p.end.y - f.at.y) * f.s, y = -(p.end.x - f.at.x) * f.s + (p.end.y - f.at.y) * f.c, lx = f.x1 - f.x0, ly = f.y1 - f.y0;
                        if (x < f.x0 - 0.05f || x > f.x1 + 0.05f || y < f.y0 - 0.05f || y > f.y1 + 0.05f || p.end.z < low - 0.05f || p.end.z > f.top + 0.05f) continue;
                        if (std::max(lx, ly) > 0.92f * std::max(a.deep, a.across) && std::min(lx, ly) > 0.92f * std::min(a.deep, a.across)) continue;  // the room
                        if (lx * ly < size) size = lx * ly, best = &o;
                    }
                    if (!best) { if (told.size() < 3) told.push_back(util::fmt("%.1f %.1f, %.2f up", out, l.side + w, p.end.z - floorZ)); continue; }
                    const Entity e = doors::handleOf(*best);
                    const auto [f, low] = footOf(*best, e);
                    util::log("garages: in the way of the cars, a piece of the building: %016llX %.1f x %.1f x %.1f", (unsigned long long)best->model, f.x1 - f.x0, f.y1 - f.y0, f.top - low);
                    hide(*best, e, f);
                }
        for (const std::string& t : told) util::log("garages: %s: something solid stays at %s", g->label.c_str(), t.c_str());
    }
    quiet = n ? 0 : quiet + 1;
    if (quiet > 2) g_looked = g->id;
    if (n) util::log("garages: %s: %d things out of the way of the cars, %zu in all, of %zu", g->label.c_str(), n, away.size(), here.size());
    if (away.empty()) g_away.erase(g->id);
}
bool roomReady(const std::string& id) { const int i = find(id); return i < 0 || !clears(g_all[size_t(i)]) || g_looked == id; }  // looked through since you came

// The last owner's car in a garage of yours (issue #60: "the garage already had a car inside"): gone while you don't see it.
// The game puts it back each time you come. One you've driven stays, and what a script or another mod made.
std::string g_justBought;  // and you haven't been away from it since
void lastOwners(double now, const std::string& behind) {  // behind: this one's door is shut still and you're outside: nobody sees it go
    static double next = 0;
    if (behind.empty()) { if (now < next) return; next = now + 0.5; }
    if (!config::may(config::Cars) || !config::part(config::CarsPart) || story::on() || !parts::settled() || teleport::busy()) return;
    const Vector3 me = game::coords(game::me());
    if (std::none_of(g_all.begin(), g_all.end(), [&](const Garage& g) { return game::dist(me, g.origin) < 90.f && owned(g); })) { g_justBought.clear(); return; }
    for (Vehicle v : game::nearbyVehicles(100.f, 40)) {
        const Vector3 at = game::coords(v);
        const std::string gid = roomAt(at, nullptr);
        if (gid.empty() || garage::isYours(v) || homes::drivenByYou(v)) continue;
        const uint32_t pop = uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(v));
        if (pop < 1 || pop > 6 || ENTITY::IS_ENTITY_A_MISSION_ENTITY(v) || ENTITY::GET_ENTITY_SCRIPT(v) != 0 || game::spawnedByKerosene(v) || !VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1)) continue;
        // (the game makes it as you come near, often with the door open already: then it goes at once. Just bought, with you in
        // front of it, it waits till you look elsewhere)
        if (!behind.empty() ? gid != behind : g_justBought == gid && (game::dist(at, me) < 6.f || (ENTITY::IS_ENTITY_ON_SCREEN(v) && !ENTITY::IS_ENTITY_OCCLUDED(v)))) continue;
        game::deleteEntity(v);
        util::log("garages: the last owner's car in %s is gone", gid.c_str());
    }
}

// On the way out of a garage door (its first 8 m), anybody's: nothing of ours is put there
bool onDrive(const Vector3& p) {
    if (!g_loaded) load();
    for (const Garage& g : g_all) {
        Vector3 spot; float hd;
        if (game::dist(p, g.origin) > 40.f || !doorOf(g, &spot, &hd)) continue;
        const float dx = p.x - spot.x, dy = p.y - spot.y, ox = -std::sin(hd), oy = std::cos(hd);
        const float out = dx * ox + dy * oy, side = std::fabs(dx * oy - dy * ox);
        if (side < 2.4f && std::fabs(out) < 6.f) return true;
    }
    return false;
}

void ownedIds(std::vector<std::string>* out) { if (!g_loaded) load(); for (const Garage& g : g_all) if (g_ini.geti("own." + g.id, 0) == 1) out->push_back(g.id); }  // career.cpp
// Your garages' markers, as biz::mapMarks
std::string mapMarks() {
    std::string s;
    for (const Garage& g : g_all)
        if (g.blip && (g.blipMine || g_ini.geti("map." + g.id, 0) == 1)) s += labels::mark(g.blip, labels::garage(), g.blipMine);
    return s;
}

// UI fiber, every frame (from homes::frame, which hands over E / D-pad right): true while a garage's door has the key.
bool frame(double now) {
    if (!g_loaded) load();
    if (now < g_fadeUntil) {
        const double t = now - g_fadeStart, left = g_fadeUntil - now;
        const float a = float(std::min({1.0, t / 0.6, left / 0.8}));
        drawRect(0.f, 0.f, 1.f, 1.f, uint32_t(a * 255.f) & 0xFF);
        return true;
    }
    static double nextLook = 0;
    if (now >= nextLook) {
        nextLook = now + 0.25;
        g_here = Here{};
        const Vector3 me = game::coords(game::me());
        const Vehicle v = game::vehicle();
        for (size_t i = 0; i < g_all.size() && config::part(config::Garages) && config::part(config::CarsPart); ++i) {  // (v1.30: without the Cars part no car can be kept)
            const Garage& g = g_all[i];
            if (!owned(g) || game::dist(me, g.origin) > 40.f) continue;
            Vector3 spot; float hd;
            if (!doorOf(g, &spot, &hd)) continue;
            const Vector3 front = doorFront(spot, hd);
            const float d = std::hypot(me.x - front.x, me.y - front.y);
            const bool in = inside(g, me, 0.f);
            if (std::fabs(me.z - front.z) > 3.f && !in) continue;
            Here h;
            h.g = int(i), h.spot = spot, h.heading = hd;
            garage::keptIn(g.id, &h.cars);
            if (v.valid() && in) {  // driven in through the real door (v1.16): stopped, it parks there
                if (ENTITY::GET_ENTITY_SPEED(v) > 1.5f || garage::keptCar(v)) continue;  // (one that's kept here: you're about to drive it out)
                h.what = int(h.cars.size()) >= g.spaces ? Offer::Full : Offer::ParkInside;
            } else if (const int by = !v.valid() && in ? garage::besideKept(me) : -1; by >= 0) {  // (v1.30) beside one that stands there
                h.what = Offer::GetIn, h.cars = {by};
            } else if (!v.valid() && in) {
                const bool none = h.cars.empty();
                h.cars.erase(std::remove_if(h.cars.begin(), h.cars.end(), garage::standsThere), h.cars.end());
                if (h.cars.empty() && !none) continue;
                h.what = none ? Offer::Empty : Offer::TakeOut;
            } else if (v.valid()) {
                if (d > 7.f || ENTITY::GET_ENTITY_SPEED(v) > 4.f || garage::keptCar(v)) continue;  // (one that's kept here stands in the door of a short garage)
                h.what = int(h.cars.size()) >= g.spaces ? Offer::Full : Offer::Park;
            } else {
                if (d > 3.5f) continue;
                h.what = h.cars.empty() ? Offer::Empty : Offer::TakeOut;
            }
            g_here = h;
            break;
        }
        if (g_here.g < 0 || g_here.what != Offer::TakeOut) g_pickFor.clear();
        else if (g_pickFor != g_all[size_t(g_here.g)].id) g_pickFor = g_all[size_t(g_here.g)].id, g_pick = 0;
    }
    if (g_here.g < 0 || g_working) return false;
    const Garage& g = g_all[size_t(g_here.g)];
    std::string tap, hold;
    switch (g_here.what) {
        case Offer::Park:
            tap = util::fmt("Park in %s  (%d of %d spaces used)", g.label.c_str(), int(g_here.cars.size()), g.spaces);
            if (lifted(g)) tap += ",  or drive in";
            break;
        case Offer::ParkInside: tap = util::fmt("Leave it here  (%d of %d spaces used)", int(g_here.cars.size()), g.spaces); break;
        case Offer::Full: tap = util::fmt("%s is full (%d spaces)", g.label.c_str(), g.spaces); break;
        case Offer::Empty: tap = util::fmt("%s: empty. Drive a car up to its door to park it", g.label.c_str()); break;
        case Offer::GetIn: tap = "Get in the " + garage::carName(g_here.cars[0]); break;
        case Offer::TakeOut: {
            if (g_pick >= int(g_here.cars.size())) g_pick = 0;
            tap = "Take out " + garage::carName(g_here.cars[size_t(g_pick)]);
            if (g_here.cars.size() > 1) hold = util::fmt("Next car (%d of %d)", g_pick + 1, int(g_here.cars.size()));
            break;
        }
        default: return false;
    }
    const bool acts = g_here.what == Offer::Park || g_here.what == Offer::ParkInside || g_here.what == Offer::TakeOut || g_here.what == Offer::GetIn;
    if (acts && prompts::show(g_here.what == Offer::Park ? util::fmt("Park it here  (%d of %d spaces used)", int(g_here.cars.size()), g.spaces) : tap, hold, util::now())) return true;
    std::string line = acts ? homes::useKey() + ":  " + tap : tap;
    if (!hold.empty()) line += "      Hold " + homes::useKey() + ":  " + hold;
    bar::line(line, 0.76f, 0.022f, 0.045f, 0.50f);
    return true;
}
void use(bool tap, bool hold) {
    if (g_here.g < 0 || g_working) return;
    if (hold && g_here.what == Offer::TakeOut && g_here.cars.size() > 1) { g_pick = (g_pick + 1) % int(g_here.cars.size()); return; }
    if (!tap) return;
    if (g_here.what == Offer::GetIn) return garage::getIn(g_here.cars[0]);
    if (g_here.what == Offer::Park || g_here.what == Offer::ParkInside) park(g_here);
    else if (g_here.what == Offer::TakeOut && g_pick < int(g_here.cars.size())) takeOut(g_here, g_here.cars[size_t(g_pick)]);
}

// UI fiber: blips, and the door of an owned garage you're near found once (worker).
void tick(double now) {
    if (!g_loaded) load();
    static double nextDoor = 0;
    if (now >= nextDoor && game::exists(game::me())) nextDoor = now + 0.4, doorTick(now);
    lastOwners(now, ""), clearRoom(now);
    static double nextBlips = 0;
    if (now >= nextBlips) nextBlips = now + 5.0, updateBlips();
    if (now < g_nextFind || g_finding || jobs::busy() || !game::exists(game::me())) return;
    g_nextFind = now + 3.0;
    const Vector3 me = game::coords(game::me());
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Garage& g = g_all[i];
        Vector3 s; float h;
        if (!owned(g) || doorOf(g, &s, &h) || game::dist(me, g.origin) > 45.f) continue;
        const Garage gg = g;
        jobs::post("garages", [gg, mark = parts::held(g_finding)] {
            Vector3 spot; float hd;
            if (findDoor(gg, &spot, &hd)) rememberDoor(gg, spot, hd), updateBlips();
            util::log("garages: door of %s: %s", gg.label.c_str(), g_lastFind.c_str());
        });
        return;
    }
}

// ---- the photo studio (phone.cpp shootGarages) ----
bool ownsAny() {
    if (!g_loaded) load();
    for (const Garage& g : g_all) if (owned(g)) return true;
    return false;
}
bool atYours() {  // in a garage of yours, or at its door
    const Vector3 me = game::coords(game::me());
    for (const Garage& g : g_all) {
        if (!owned(g) || game::dist(me, centre(g)) > 25.f) continue;
        Vector3 at; float hd = 0;
        if (inside(g, me, 0.5f) || (doorOf(g, &at, &hd) && game::dist(me, at) < 6.f)) return true;
    }
    return false;
}
int count() { if (!g_loaded) load(); return int(g_all.size()); }
std::string idOf(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].id : std::string(); }
Vector3 nearOf(int i, int k) { return offFrom(g_all[size_t(i)], k); }  // somewhere to land: 25 m off it (k: N, E, S, W)
// Worker fiber, the garage streamed in: its door (found now if `find` and not known yet), and a view of it from the
// driveway: the camera 9 m out and 2.4 m up, looking at the door's middle.
bool photoView(int i, bool find, Vector3* stand, Vector3* cam, Vector3* look) {
    if (i < 0 || i >= int(g_all.size())) return false;
    const Garage& g = g_all[size_t(i)];
    Vector3 spot; float hd;
    if (!doorOf(g, &spot, &hd)) {
        if (!find) return false;
        const bool ok = findDoor(g, &spot, &hd);
        util::log("garages: survey %s: %s-> %s", g.label.c_str(), g_lastFind.c_str(), ok ? "door found" : "no door");
        if (!ok) return false;
        rememberDoor(g, spot, hd);
    }
    const float fx = -std::sin(hd), fy = std::cos(hd);  // out from the door
    const Vector3 door = game::vec(spot.x - fx * 3.6f, spot.y - fy * 3.6f, spot.z + 1.4f);
    *stand = game::vec(spot.x + fx * 4.f, spot.y + fy * 4.f, spot.z);
    *cam = game::vec(door.x + fx * 9.f + fy * 1.5f, door.y + fy * 9.f - fx * 1.5f, door.z + 1.0f);
    *look = door;
    // a hedge, a tree or a fence between: the camera comes in front of it (not nearer than 3.5 m from the door)
    const Vector3 from = game::vec(door.x + fx * 0.6f, door.y + fy * 0.6f, door.z);
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, *cam, 1 | 16 | 256, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF) && std::isfinite(end[0])) {
        const float dx = cam->x - from.x, dy = cam->y - from.y, dz = cam->z - from.z, full = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float at = std::sqrt((end[0] - from.x) * (end[0] - from.x) + (end[1] - from.y) * (end[1] - from.y) + (end[2] - from.z) * (end[2] - from.z));
        const float t = std::max(3.5f, at - 0.6f) / std::max(full, 0.1f);
        if (t < 1.f) *cam = game::vec(from.x + dx * t, from.y + dy * t, from.z + dz * t);
    }
    return true;
}

// A home was sold (homes.cpp): its garage goes with it, and the cars kept there come back to your car list.
void homeSold(const std::string& homeId) {
    if (!g_loaded) load();
    for (Garage& g : g_all) {
        if (g.home != homeId) continue;
        const int n = garage::releaseFrom(g.id);
        if (g.blip) engine::blips::remove(g.blip), g.blip = 0;
        if (n) util::notify("%d car%s from %s %s back in your car list: Bring It Here fetches %s", n, n == 1 ? "" : "s", g.label.c_str(),
                            n == 1 ? "is" : "are", n == 1 ? "it" : "them");
    }
}

// Customers' houses for delivery shifts (businesses.cpp): the driveway in front of every house garage that isn't yours
// (the studio surveyed each door, so the height is real ground), with its district.
std::vector<std::pair<Vector3, std::string>> houseFronts() {
    if (!g_loaded) load();
    std::vector<std::pair<Vector3, std::string>> out;
    for (const Garage& g : g_all) {
        Vector3 at; float hd = 0;
        if (owned(g) || !doorOf(g, &at, &hd)) continue;
        out.push_back({at, g.district});
    }
    return out;
}
std::string labelOf(const std::string& id) {
    if (!g_loaded) load();
    const int i = find(id);
    return i < 0 ? id : g_all[size_t(i)].label;
}
int spacesOf(const std::string& id) {
    if (!g_loaded) load();
    const int i = find(id);
    return i < 0 ? 0 : g_all[size_t(i)].spaces;
}

std::string phoneJson() {
    if (!g_loaded) load();
    std::string s = "\"garages\":[";
    for (size_t i = 0; i < g_all.size() && config::part(config::Garages); ++i) {
        const Garage& g = g_all[i];
        std::vector<int> cars;
        const bool mine = owned(g);
        if (mine) garage::keptIn(g.id, &cars);
        std::string names;
        for (size_t k = 0; k < cars.size(); ++k) names += (k ? "," : "") + phone::js(garage::carName(cars[k]));
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"area\":%s,\"region\":%s,\"spaces\":%d,\"price\":%lld,\"owned\":%s,\"sells\":%lld,",
                       i ? "," : "", phone::js(g.id).c_str(), phone::js(g.label).c_str(), phone::js(g.district).c_str(), phone::js(g.region).c_str(),
                       g.spaces, (long long)g.price, mine ? "true" : "false", (long long)(mine && g.home.empty() ? sellsFor(g) : 0));
        if (g_ini.geti("map." + g.id, 0) == 1) s += "\"map\":true,";
        if (mine && g_ini.geti("junk." + g.id, 0) == 1) s += "\"junk\":true,";
        s += "\"home\":" + phone::js(g.home) + ",\"with\":" + phone::js(g.home.empty() ? std::string() : homes::homeLabel(g.home)) + ",\"cars\":[" + names + "]}";
    }
    return s + "]";
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    const int i = find(id);
    if (i < 0) return "No such garage";
    const std::string label = g_all[size_t(i)].label;
    if (act == "buy") {
        const std::string no = homes::cantAfford(g_all[size_t(i)].price);
        if (!no.empty()) return no;
        buy(i);
        return "Buying " + label;
    }
    if (act == "go") { goTo(i); return "Going to " + label; }
    if (act == "junk") {  // (v1.30) the last owner's things: out of the way of the cars, or all there
        if (!owned(g_all[size_t(i)])) return label + " isn't yours";
        const bool back = g_ini.geti("junk." + id, 0) != 1;
        g_ini.set("junk." + id, back ? "1" : ""), saveIni(), phone::touch();
        return back ? "The last owner's things are back in " + label : "There's room for your cars in " + label;
    }
    if (act == "map") {  // (v1.18, issue #9) this one on the map, or off it
        const bool on = g_ini.geti("map." + g_all[size_t(i)].id, 0) != 1;
        g_ini.seti("map." + g_all[size_t(i)].id, on ? 1 : 0), saveIni(), updateBlips();
        return on ? labels::shown(label) : label + " is off the map";
    }
    if (act == "sell") { sell(i); return "Selling " + label; }
    return "Unknown request";
}

// dev commands: garages list | count | test ID | untest ID | door ID | find ID | go ID | here | use | hold
std::string lab(const std::string& sub, const std::string& arg) {
    if (!g_loaded) load();
    if (sub == "count") {
        int own = 0;
        for (const Garage& g : g_all) own += owned(g) ? 1 : 0;
        return util::fmt("%d garages, %d yours", int(g_all.size()), own);
    }
    if (sub == "list") {  // nearest first
        const Vector3 me = game::coords(game::me());
        std::vector<int> o;
        for (int i = 0; i < int(g_all.size()); ++i) o.push_back(i);
        std::sort(o.begin(), o.end(), [&](int a, int b) { return game::dist(me, g_all[size_t(a)].origin) < game::dist(me, g_all[size_t(b)].origin); });
        std::string r;
        for (int k = 0; k < 8 && k < int(o.size()); ++k) {
            const Garage& g = g_all[size_t(o[size_t(k)])];
            r += util::fmt("%s=%s %d sp $%lld %.0fm%s; ", g.id.c_str(), g.label.c_str(), g.spaces, (long long)g.price, game::dist(me, g.origin), owned(g) ? " (yours)" : "");
        }
        return r;
    }
    const int i = find(arg);
    if (sub == "test") {  // owned for testing, nothing paid; untest wipes it
        if (i < 0) return "no such garage";
        g_ini.seti("own." + g_all[size_t(i)].id, 1), g_ini.seti("test." + g_all[size_t(i)].id, 1), g_ini.set("paid." + g_all[size_t(i)].id, "0");
        saveIni();
        return "owned for testing: " + g_all[size_t(i)].label;
    }
    if (sub == "untest") {
        if (i < 0) return "no such garage";
        if (g_ini.geti("test." + g_all[size_t(i)].id, 0) != 1) return "not a test garage";
        if (garage::keptIn(g_all[size_t(i)].id, nullptr) > 0) return "cars are in it";
        for (const char* k : {"own.", "paid.", "test.", "door."}) g_ini.set(std::string(k) + g_all[size_t(i)].id, "");
        saveIni();
        if (g_all[size_t(i)].blip) engine::blips::remove(g_all[size_t(i)].blip);
        return "test garage wiped: " + g_all[size_t(i)].label;
    }
    if (sub == "buy") { if (i < 0) return "no such garage"; buy(i); return "buying"; }
    if (sub == "sell") { if (i < 0) return "no such garage"; sell(i); return "selling"; }
    if (sub == "go") { if (i < 0) return "no such garage"; goTo(i); return "going to " + g_all[size_t(i)].label; }
    if (sub == "door") {
        if (i < 0) return "no such garage";
        Vector3 s; float h;
        if (!doorOf(g_all[size_t(i)], &s, &h)) return "door not known";
        return util::fmt("door spot %.2f %.2f %.2f heading %.3f", s.x, s.y, s.z, h);
    }
    if (sub == "side") {  // side ID K: its door put on side K (0-3) and you at it, facing it (choosing by eye where the finder can't)
        const size_t sp = arg.find(' ');
        const int k = sp == std::string::npos ? -1 : atoi(arg.c_str() + sp + 1);
        const int gi = find(arg.substr(0, sp));
        if (gi < 0 || k < 0 || k > 3) return "side ID K (0-3)";
        const Garage g = g_all[size_t(gi)];
        jobs::post("garages side", [g, k] {
            Vector3 spot; float hd;
            findDoor(g, &spot, &hd, k);
            rememberDoor(g, spot, hd);
            const Vector3 f = doorFront(spot, hd);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(f.x, f.y, f.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(game::me(), hd + 3.14159f);
            util::log("garages: side %d of %s: door %.2f %.2f %.2f %.3f", k, g.label.c_str(), spot.x, spot.y, spot.z, hd);
        });
        return "side set";
    }
    if (sub == "find") {  // find the door again now (forgets the old one)
        if (i < 0) return "no such garage";
        const Garage g = g_all[size_t(i)];
        g_ini.set("door." + g.id, ""), saveIni();
        jobs::post("garages find", [g] {
            Vector3 spot; float hd;
            const bool ok = findDoor(g, &spot, &hd);
            if (ok) rememberDoor(g, spot, hd);
            util::log("garages: find %s: %s -> %s", g.label.c_str(), g_lastFind.c_str(), ok ? util::fmt("door %.2f %.2f %.2f %.3f", spot.x, spot.y, spot.z, hd).c_str() : "none");
        });
        return "finding";
    }
    if (sub == "room") {  // room ID (v1.30): its floor, the places for cars there and whether each is free
        if (i < 0) return "no such garage";
        const Garage& g = g_all[size_t(i)];
        const Vector3 c = centre(g);
        float z = -99.f;
        const bool hit = floorAt(game::vec(c.x, c.y, c.z + 1.2f), &z);
        std::string o = util::fmt("floor %.2f ground %d %.2f ready %d away %zu; ", c.z, hit, z, roomReady(g.id), g_away.count(g.id) ? g_away[g.id].size() : size_t(0));
        for (const auto& s : slots(g.id, 4.7f, 2.0f)) o += util::fmt("%.1f %.1f %s; ", s.first.x, s.first.y, slotFree(g.id, s.first, s.second, 4.7f, 2.0f) ? "free" : ("blocked at " + g_slotWhy).c_str());
        return o;
    }
    if (sub == "near") {  // near X Y R (tests): every thing and piece of the building there, to the log: what it is, how big, hidden by us or not
        float x = 0, y = 0, r = 1.5f;
        if (sscanf(arg.c_str(), "%f %f %f", &x, &y, &r) < 2) return "near X Y R";
        jobs::post("near", [x, y, r] {
            std::vector<doors::PoolVeh> all = doors::poolObjects(), fixed = doors::poolFixed();
            all.insert(all.end(), fixed.begin(), fixed.end());
            for (const doors::PoolVeh& o : all) {
                if (!std::isfinite(o.at.x) || std::hypot(o.at.x - x, o.at.y - y) > r) continue;
                const Entity e = doors::handleOf(o);
                alignas(16) float mn[8] = {}, mx[8] = {};
                vh::invoke<void>(0x2FAB58182347222Aull, o.model, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
                bool ours = false;
                for (const auto& kv : g_away) for (const Away& a : kv.second) ours = ours || (a.key == o.model && game::dist(a.at, o.at) < 0.05f);
                util::log("garages: near: %016llX %s %.1f x %.1f x %.1f at %.1f %.1f %.1f: %s%s%s", (unsigned long long)o.model, o.fixed ? "fixed" : "thing", mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2], o.at.x, o.at.y, o.at.z,
                          game::exists(e) ? (ENTITY::IS_ENTITY_VISIBLE(e) ? "visible" : "not visible") : "no handle", ours ? ", ours to hide" : "", game::exists(e) && ENTITY::GET_ENTITY_SCRIPT(e) ? ", a script's" : "");
            }
        });
        return "looking";
    }
    if (sub == "left") {  // (tests) the cars in rooms of yours, and why each may stay
        std::string o = util::fmt("may %d story %d settled %d; ", config::may(config::Cars), story::on(), parts::settled());
        const Vector3 me = game::coords(game::me());
        for (const Vehicle& v : game::nearbyVehicles(100.f, 40)) {
            const std::string gid = roomAt(game::coords(v), nullptr);
            if (gid.empty()) continue;
            o += util::fmt("%016llX in %s yours %d driven %d pop %u mission %d script %d kerosene %d free %d dist %.1f screen %d occluded %d; ", (unsigned long long)game::modelOf(v), gid.c_str(), garage::isYours(v), homes::drivenByYou(v),
                           uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(v)), ENTITY::IS_ENTITY_A_MISSION_ENTITY(v), int(ENTITY::GET_ENTITY_SCRIPT(v) != 0), game::spawnedByKerosene(v), VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1),
                           game::dist(game::coords(v), me), ENTITY::IS_ENTITY_ON_SCREEN(v), ENTITY::IS_ENTITY_OCCLUDED(v));
        }
        return o;
    }
    if (sub == "junk") return i < 0 ? "no such garage" : phoneAct("junk", g_all[size_t(i)].id);  // the switch on its page
    if (sub == "here") {
        if (g_here.g < 0) {  // why not: the nearest garage of yours, how far from its door front, and the car's speed
            const Vector3 me = game::coords(game::me());
            const Vehicle v = game::vehicle();
            std::string why = "not at a garage door";
            float best = 1e9f;
            for (const Garage& g : g_all) {
                Vector3 spot; float hd;
                if (!owned(g) || game::dist(me, g.origin) > 60.f || !doorOf(g, &spot, &hd)) continue;
                const Vector3 f = doorFront(spot, hd);
                const float d = std::hypot(me.x - f.x, me.y - f.y);
                if (d >= best) continue;
                best = d;
                why = util::fmt("not at a garage door (%s: %.1f m from its front, %.1f m up or down, %s%s)", g.label.c_str(), d, me.z - f.z,
                                v.valid() ? "in a car" : "on foot", v.valid() ? util::fmt(" at %.1f m/s", ENTITY::GET_ENTITY_SPEED(v)).c_str() : "");
            }
            return why;
        }
        static const char* kWhat[] = {"none", "park", "park inside", "take out", "get in", "empty", "full"};
        return util::fmt("%s: %s, %d car(s) in it, door %s", g_all[size_t(g_here.g)].label.c_str(), kWhat[int(g_here.what)], int(g_here.cars.size()), lifted(g_all[size_t(g_here.g)]) ? "up" : "not lifted");
    }
    if (sub == "intoroom") {  // intoroom ID: you (or the car you're in) in the middle of the garage's room, facing its door (testing)
        if (i < 0) return "no such garage";
        Vector3 s0; float h;
        if (!doorOf(g_all[size_t(i)], &s0, &h)) return "door not known";
        const Vector3 c = centre(g_all[size_t(i)]);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::mover(), game::vec(c.x, c.y, s0.z + 0.6f), FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(game::mover(), h);
        return util::fmt("in the room at %.1f %.1f", c.x, c.y);
    }
    if (sub == "where") {  // where [ID]: you in the garage's own frame (its room is mn..mx)
        if (i < 0) return "no such garage";
        const Garage& g = g_all[size_t(i)];
        const Vector3 p = game::coords(game::me());
        const float c = std::cos(g.yaw), sn = std::sin(g.yaw), dx = p.x - g.origin.x, dy = p.y - g.origin.y;
        return util::fmt("me %.2f %.2f %.2f local %.2f %.2f %.2f room x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f inside %d", p.x, p.y, p.z, dx * c + dy * sn, -dx * sn + dy * c,
                         p.z - g.origin.z, g.mn.x, g.mx.x, g.mn.y, g.mx.y, g.mn.z, g.mx.z, inside(g, p, 0.f) ? 1 : 0);
    }
    if (sub == "use") { if (g_here.g < 0) return "not at a garage door"; use(true, false); return "used"; }
    if (sub == "hold") { if (g_here.g < 0) return "not at a garage door"; use(false, true); return util::fmt("picked %d", g_pick); }
    if (sub == "front") {  // stand at (on foot) or put the car you're in at the door's front
        if (i < 0) return "no such garage";
        Vector3 s; float h;
        if (!doorOf(g_all[size_t(i)], &s, &h)) return "door not known";
        const Vector3 f = doorFront(s, h);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::mover(), game::vec(s.x, s.y, s.z + 0.6f), FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(game::mover(), h + 3.14159f);
        if (!game::vehicle().valid()) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(f.x, f.y, f.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
        return "at the door";
    }
    return "garages count|list|test ID|untest ID|buy ID|sell ID|go ID|door ID|find ID|front ID|here|use|hold";
}

}  // namespace garages
