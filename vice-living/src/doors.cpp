// Real doors (v1.16, issue #9): the game's own door list, read with safe memory reads, so your own home's and
// business's doors open for you, and your garage's door lifts, instead of a teleport.
//
// The registry (research/vise-src/docs/re-deep/world-doors-1.0.2.1.md, build 1.0.2.1): a Swiss table at image +0x7C22880
// (u32 group count, u32 door count), its groups at +0x7C22888; a group is 16 control bytes then 16 (id, record) pairs.
// A record has the id at +0x10, the door object's pool handle at +0x2C (0x1FFFF: not streamed in), flags at +0x34
// (bit 0: locked; 0x01000001: never opens). Door natives are only ever called on ids read here, one door at a time:
// _GET_DOOR_FROM_HASH in bulk faulted the game's scripts, and _GET_DOOR_FROM_ENTITY faults on a non-door.
#include "doors.h"
#include "config.h"
#include "engine.h"
#include "story.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace homes { bool doorIsYours(const Vector3& p); bool gateIsYours(const Vector3& p); bool ownedNear(const Vector3& p, float r); }
namespace biz { bool ownedNear(const Vector3& p, float r); int placeOfDoor(const Vector3& p); bool lockedByYou(int i); void setLocked(int i, bool on); std::string placeName(int i); std::string shiftHold(int i); Vector3 whereIs(int i); }

namespace doors {
namespace {
constexpr uint64_t kTable = 0x7C22880, kObjPool = 0xABBE2E8, kVehPool = 0xABBE8C8, kPedPool = 0xABB6918,  // (vehicle pool: VISE's notes; people: as metaped.cpp has it)
                   kFixedPool = 0xABBE7C8;  // (v1.25) what's part of the map: walls, and in a house its cabinets, rugs and pictures (found with `doors pools`)
constexpr uint64_t REQUEST_DOOR_FLAGS = 0x395269F19E3F424Eull, SET_DOOR_OPEN_RATIO = 0xD86113579EC79365ull;

// Straight from memory, and still no crash when it's gone (v1.23: a system call for each of the 7,000 reads of the door list
// took 7 ms in one frame, more than once a second near your homes).
bool readAt(uint64_t p, void* out, size_t n) {
    if (p < 0x10000) return false;
    __try { memcpy(out, reinterpret_cast<const void*>(p), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> bool rd(uint64_t p, T* out) { return readAt(p, out, sizeof(T)); }
uint64_t base() { return config::console() ? 0 : reinterpret_cast<uint64_t>(getGameBase()); }  // (0: the game keeps them elsewhere)

float half(uint16_t h) {  // IEEE binary16
    const uint32_t s = (h >> 15) & 1, e = (h >> 10) & 0x1F, m = h & 0x3FF;
    float v = e == 0 ? std::ldexp(float(m), -24) : e == 31 ? NAN : std::ldexp(float(m | 0x400), int(e) - 25);
    return s ? -v : v;
}
}  // namespace


// The object a pool handle names, or 0 (the pool's own validity test).
uint64_t objectOf(uint32_t h) {
    uint64_t pool = 0, items = 0, flagsPtr = 0;
    uint32_t size = 0, cap = 0, mask = 0;
    if (!rd(base() + kObjPool, &pool) || !rd(pool, &items) || !rd(pool + 8, &size) || !rd(pool + 12, &cap) || !rd(pool + 40, &flagsPtr) ||
        !rd(pool + 48, &mask))
        return 0;
    const uint32_t idx = h & 0x1FFFF;
    uint32_t f = 0;
    if (idx >= cap || !rd(flagsPtr + uint64_t(idx) * 4, &f)) return 0;
    if ((f & 0x7FE0000) != (h & 0xFFFE0000) || (~f & mask) != 0) return 0;
    return items + uint64_t(idx) * size;
}

// Every live vehicle in the pool: position [e+0x38]+0x90 as an object's, model key [e+0x20]+0x60 (VISE's notes)
std::vector<PoolVeh> poolOf(uint64_t at, uint32_t from = 0, uint32_t n = 0, uint32_t* next = nullptr);
bool peek(uint64_t addr, void* out, size_t n) {
    if (addr < 0x10000) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(addr), out, n, &got) && got == n;
}
// The same for the thousands of reads of one look through a pool: straight from memory (a call each took 14 ms in all, a visible hitch), and
// still no crash when a thing goes in the middle of it.
bool quick(uint64_t addr, void* out, size_t n) {
    if (addr < 0x10000) return false;
    __try { memcpy(out, reinterpret_cast<const void*>(addr), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
std::vector<PoolVeh> poolVehicles() { return poolOf(kVehPool); }
std::vector<PoolVeh> poolObjects() { return poolOf(kObjPool); }
// A part of the same list, for one frame: n places from *next on, which becomes 0 at the end (all of it at once took 7 ms).
std::vector<PoolVeh> poolObjectsPart(uint32_t n, uint32_t* next) { return poolOf(kObjPool, *next, n, next); }
std::vector<PoolVeh> poolPeds() { return poolOf(kPedPool); }
std::vector<PoolVeh> poolFixedPart(uint32_t n, uint32_t* next) {
    std::vector<PoolVeh> v = poolOf(kFixedPool, *next, n, next);
    for (PoolVeh& o : v) o.fixed = true;
    return v;
}
std::vector<PoolVeh> poolFixed() { uint32_t from = 0; return poolFixedPart(0, &from); }

// (v1.23) From an object of the pool to the handle scripts use, the game's own way (the function every "closest object" call ends in). The game
// has a fixed number of handles and stops altogether when they run out: asking for the world's whole object list (ViceHook's worldGetAll and
// worldGetNear make one for every object) did just that. So: only for the few that are asked for, and only with plenty of room left.
constexpr uint64_t kToHandle = 0x2A6520, kHandlePool = 0x98F84A0;
const uint8_t kToHandleCode[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x89, 0xD6, 0x48, 0x89, 0xCF, 0xC5, 0xF8, 0x29, 0x44, 0x24, 0x20, 0x41, 0x83, 0xF8, 0x02, 0x74, 0x20, 0x41, 0x83, 0xF8, 0x01, 0x75, 0x1E, 0x48, 0x89, 0xF9};
bool callToHandle(uint64_t fn, uint64_t obj, Entity* out) {
    __try { reinterpret_cast<void (*)(uint64_t, Entity*, int)>(fn)(obj, out, 2); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static Entity handleIn(uint64_t where, const PoolVeh& o) {
    static int usable = -1;  // 1: the game's code there is the one we know
    if (!base() || !o.addr) return {};
    if (usable < 0) {
        uint8_t code[sizeof kToHandleCode] = {};
        usable = peek(base() + kToHandle, code, sizeof code) && !memcmp(code, kToHandleCode, sizeof code) ? 1 : 0;
        if (!usable) util::log("doors: another version of the game: no handles for things no line meets");
    }
    uint64_t pool = 0;
    uint32_t cap = 0, used = 0;
    if (!usable || !rd(base() + kHandlePool, &pool) || !rd(pool + 12, &cap) || !rd(pool + 16, &used)) return {};
    static double said = -1e9;
    if (cap > 100000 || used > cap || cap - used < 600) {
        if (util::now() - said > 60) said = util::now(), util::log("doors: %u of %u handles in use: none for things no line meets", used, cap);
        return {};
    }
    const std::vector<PoolVeh> now = poolOf(where, o.slot, 1, nullptr);  // still the same thing in that place?
    if (now.size() != 1 || now[0].addr != o.addr || now[0].model != o.model || game::dist(now[0].at, o.at) > 0.1f) return {};
    Entity e;
    if (!callToHandle(base() + kToHandle, o.addr, &e)) { usable = 0; util::log("doors: the game's handle function failed: not used again"); return {}; }
    return game::exists(e) && game::modelOf(e) == o.model ? e : Entity{};
}
Entity handleOf(const PoolVeh& o) { return handleIn(o.fixed ? kFixedPool : kObjPool, o); }
Entity handleOfPed(const PoolVeh& o) { return handleIn(kPedPool, o); }
std::string handleRoom() {
    uint64_t pool = 0;
    uint32_t cap = 0, used = 0;
    if (!base() || !rd(base() + kHandlePool, &pool) || !rd(pool + 12, &cap) || !rd(pool + 16, &used)) return "?";
    return util::fmt("%u of %u handles in use", used, cap);
}
std::vector<PoolVeh> poolOf(uint64_t at, uint32_t from, uint32_t n, uint32_t* next) {
    std::vector<PoolVeh> out;
    if (next) *next = 0;
    if (!base()) return out;
    uint64_t pool = 0, items = 0, flagsPtr = 0;
    uint32_t size = 0, cap = 0, mask = 0;
    if (!rd(base() + at, &pool) || !rd(pool, &items) || !rd(pool + 8, &size) || !rd(pool + 12, &cap) || !rd(pool + 40, &flagsPtr) ||
        !rd(pool + 48, &mask) || cap == 0 || cap > 65536 || size < 0x40 || size > 0x2000)
        return out;
    if (from >= cap) return out;
    const uint32_t to = n && n < cap - from ? from + n : cap;
    std::vector<uint32_t> flags(to - from);  // in one read (the object pool has 27,500 places)
    if (!peek(flagsPtr + uint64_t(from) * 4, flags.data(), flags.size() * 4)) return out;
    if (next && to < cap) *next = to;
    std::map<uint64_t, uint64_t> models;  // many are of one model
    for (uint32_t i = from; i < to; ++i) {
        if ((~flags[i - from] & mask) != 0) continue;
        const uint64_t e = items + uint64_t(i) * size;
        PoolVeh v;
        v.slot = i, v.addr = e;
        uint64_t head[4] = {};  // +0x20: what it's a thing of; +0x38: where it is
        const bool ok = quick(e + 0x20, head, sizeof(head));
        const uint64_t arch = head[0], m = head[3];
        if (ok && arch) {
            const auto had = models.find(arch);
            if (had != models.end()) v.model = had->second;
            else quick(arch + 0x60, &v.model, 8), models[arch] = v.model;
        }
        float xyz[3];
        if (ok && m && quick(m + 0x90, xyz, sizeof(xyz))) v.at = game::vec(xyz[0], xyz[1], xyz[2]);
        out.push_back(v);
    }
    return out;
}

// Every door in the registry (about 1,250; a millisecond). Only loaded ones when loadedOnly.
// A door's own record: its state, and where its object stands. False: the record isn't that door's any more.
bool readDoor(Door& d) {
    uint64_t idAt = 0;
    if (!rd(d.rec + 0x10, &idAt) || idAt != d.id) return false;
    d.handle = 0x1FFFF, d.flags = 0, d.obj = 0, d.placed = false;
    rd(d.rec + 0x2C, &d.handle), rd(d.rec + 0x34, &d.flags);
    uint16_t r = 0;
    if (rd(d.rec + 0xEA, &r)) d.ratio = half(r);
    if (d.handle != 0x1FFFF) d.obj = objectOf(d.handle);
    uint64_t m = 0;  // the object's transform: a pointer at +0x38, its position at +0x90 (found by scanning, 2026-12-21)
    float v[3];
    if (d.obj && rd(d.obj + 0x38, &m) && rd(m + 0x90, &v) && std::isfinite(v[0]) && std::fabs(v[0]) < 20000.f && std::fabs(v[1]) < 20000.f)
        d.at = game::vec(v[0], v[1], v[2]), d.placed = true;
    return true;
}
// N groups of the registry from *next on, which becomes 0 at the end (or when there is none).
void readPart(std::vector<Door>& out, bool loadedOnly, uint32_t n, uint32_t* next) {
    const uint32_t from = *next;
    *next = 0;
    uint32_t groups = 0;
    uint64_t g = 0;
    if (!base() || !rd(base() + kTable, &groups) || !rd(base() + kTable + 8, &g) || groups == 0 || groups > 4096 || (groups & (groups - 1))) return;
    const uint32_t to = n < groups - std::min(from, groups) ? from + n : groups;
    for (uint32_t i = from; i < to; ++i) {
        uint8_t ctrl[16];
        const uint64_t grp = g + uint64_t(i) * 0x110;
        if (!rd(grp, &ctrl)) return;
        for (int s = 0; s < 16; ++s) {
            if (ctrl[s] & 0x80) continue;
            Door d;
            if (!rd(grp + 16 + uint64_t(s) * 16, &d.id) || !rd(grp + 24 + uint64_t(s) * 16, &d.rec) || !readDoor(d)) continue;
            if (loadedOnly && !d.obj) continue;
            out.push_back(d);
        }
    }
    if (to < groups) *next = to;
}
std::vector<Door> all(bool loadedOnly) {
    std::vector<Door> out;
    uint32_t next = 0;
    readPart(out, loadedOnly, 1u << 20, &next);
    return out;
}
// (v1.25) The loaded doors, as read a moment ago. The whole list took 7 ms in one frame, more than once a second near your homes and
// businesses: tick() reads it in parts now, and this one all at once only when that's too long ago.
std::vector<Door> g_loaded;
double g_loadedAt = -1e9;
const std::vector<Door>& loaded() {
    if (util::now() - g_loadedAt > 2.5) g_loaded = all(true), g_loadedAt = util::now();
    return g_loaded;
}

void request(uint64_t id, bool locked) { vh::invoke<void>(REQUEST_DOOR_FLAGS, id, TRUE, 1, locked ? 1 : 0, 0); }
void setOpen(uint64_t id, float ratio) { vh::invoke<void>(SET_DOOR_OPEN_RATIO, id, ratio, FALSE, 2); }
// A door a script may unlock: a map door with a lock (0x01000000 set), not one of the doors that never open (0x01000001).
bool lockable(const Door& d) { return (d.flags & 0x01000000u) && d.flags != 0x01000001u; }

// Loaded doors within r m of p, nearest first.
std::vector<Door> around(const Vector3& p, float r) {
    std::vector<Door> v;
    for (Door d : loaded())
        if (d.placed && game::dist(d.at, p) < r + 3.f && readDoor(d) && d.placed && game::dist(d.at, p) < r) v.push_back(d);  // (its state as it is now)
    std::sort(v.begin(), v.end(), [&](const Door& a, const Door& b) { return game::dist(a.at, p) < game::dist(b.at, p); });
    return v;
}

// ---- the keys (UI fiber, every frame): the doors of your homes and businesses ----
namespace {
struct Changed { uint32_t flags; Vector3 at; bool gate = false; };
std::map<uint64_t, Changed> g_changed;  // doors we unlocked or locked: how they were, where they are
std::string g_lastKeys;
double g_next = 0;

// ---- gates (v1.22, issue #9: "I can't get my vehicle through") ----
// A gate is a door to the game. Unlocked, it swings open when you walk up to it, so unlocking the ones on your own ground (as
// the doors above) is enough on foot. A car it doesn't open for: the wide ones open as you drive up, and shut when you've gone.
uint64_t modelOf(const Door& d) {
    uint64_t arch = 0, key = 0;
    if (d.obj && quick(d.obj + 0x20, &arch, 8) && arch) quick(arch + 0x60, &key, 8);
    return key;
}
bool isGate(const Door& d) {
    static const std::set<uint64_t> keys = [] {
        std::set<uint64_t> s;
        for (const char* n : {
#include "gate-names.inc"
             }) s.insert(util::modelKey(std::string("prop_am_") + n));
        return s;
    }();
    return keys.count(modelOf(d)) > 0;
}
// How wide one leaf is, by its model: under 1.4 m it's for people.
bool forCars(uint64_t key) {
    static std::map<uint64_t, float> wide;
    float& w = wide[key];
    if (w <= 0.f) {
        alignas(16) float mn[8] = {}, mx[8] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
        const float a = mx[0] - mn[0], b = mx[1] - mn[1];
        if (std::isfinite(a) && std::isfinite(b) && a > 0.f && a < 30.f && b < 30.f) w = std::max(a, b);
    }
    return w >= 1.4f;
}
struct Gate { uint64_t id = 0; Vector3 at{}; bool open = false; double since = 0; };
std::map<uint64_t, Gate> g_gates;  // the wide ones on your ground, near you
void driveUp(double now) {
    if (g_gates.empty() || story::on()) return;  // (a mission's gates are the mission's)
    const Ped p = game::me();
    const Vector3 me = game::coords(p);
    const Vehicle v = game::vehicle();
    const bool driving = v.valid() && game::exists(v);
    const float speed = driving ? ENTITY::GET_ENTITY_SPEED(v) : 0.f;
    for (auto it = g_gates.begin(); it != g_gates.end();) {
        Gate& g = it->second;
        const float d = game::dist(me, g.at);
        if (!g.open && driving && d < std::min(28.f, 9.f + speed * 1.4f)) {
            setOpen(g.id, 1.f), g.open = true, g.since = now;
            util::log("doors: gate %016llX opens for your car (%.0f m)", (unsigned long long)g.id, d);
        } else if (g.open && now - g.since > 4.0 && d > (driving ? 16.f : 10.f)) {
            bool clear = true;  // nothing in its way
            for (const PoolVeh& c : poolVehicles()) clear = clear && game::dist(c.at, g.at) > 5.f;
            if (clear || d > 70.f) setOpen(g.id, 0.f), util::log("doors: gate %016llX shuts", (unsigned long long)g.id), g.open = false;
            else g.since = now;
        }
        if (!g.open && d > 80.f) it = g_gates.erase(it); else ++it;
    }
}
}  // namespace
void tick(double now) {
    if (!base() || !game::exists(game::me())) return;
    driveUp(now);
    static uint32_t part = 0;
    static std::vector<Door> reading;
    static bool mineNear = false;
    if (part == 0) {
        if (now < g_next) return;
        g_next = now + 0.75;
        // the door list is read only near a home or business of yours (or to put back doors we changed)
        const Vector3 me = game::coords(game::me());
        mineNear = homes::ownedNear(me, 80.f) || biz::ownedNear(me, 70.f);
        if (!mineNear && g_changed.empty()) return;
        reading.clear();
    }
    readPart(reading, true, 64, &part);
    if (part) return;
    g_loaded.swap(reading), g_loadedAt = now;
    const Vector3 me = game::coords(game::me());
    std::map<uint64_t, bool> seen;
    if (mineNear)
    for (const Door& d : around(me, 60.f)) {
        if (isGate(d) && !g_gates.count(d.id) && homes::gateIsYours(d.at) && forCars(modelOf(d))) g_gates[d.id] = {d.id, d.at};
        if (!lockable(d) && !g_changed.count(d.id)) continue;  // (one we locked reads as 0x01000001, the never-opening kind)
        const bool home = homes::doorIsYours(d.at) || (isGate(d) && homes::gateIsYours(d.at));
        const int place = home ? -1 : biz::placeOfDoor(d.at);
        if (!home && place < 0) continue;
        seen[d.id] = true;
        const bool want = place >= 0 && biz::lockedByYou(place);  // locked: only when you locked your business
        if (bool(d.flags & 1u) == want) continue;
        if (!g_changed.count(d.id)) g_changed[d.id] = {d.flags, d.at, isGate(d)};
        request(d.id, want);
        g_lastKeys = util::fmt("%s %016llX (%s)", want ? "locked" : "unlocked", (unsigned long long)d.id, home ? "your home" : biz::placeName(place).c_str());
        util::log("doors: %s", g_lastKeys.c_str());
    }
    // the ones you've walked away from (60 m), or that are no longer yours: as they were
    for (auto it = g_changed.begin(); it != g_changed.end();) {
        if (seen.count(it->first) || game::dist(me, it->second.at) < 60.f && (homes::doorIsYours(it->second.at) || (it->second.gate && homes::gateIsYours(it->second.at)))) { ++it; continue; }
        if (seen.count(it->first) == 0 && game::dist(me, it->second.at) < 60.f && biz::placeOfDoor(it->second.at) >= 0) { ++it; continue; }
        request(it->first, (it->second.flags & 1u) != 0);
        util::log("doors: %016llX back as it was (%s)", (unsigned long long)it->first, (it->second.flags & 1u) ? "locked" : "unlocked");
        it = g_changed.erase(it);
    }
}

// The nearest door of a home of yours that opens, on your floor (v1.23: E at the front door walks you through it).
bool ownDoor(const Vector3& me, float r, Door* out) {
    for (const Door& d : around(me, r)) {
        if (isGate(d) || (!lockable(d) && !g_changed.count(d.id)) || (d.flags & 1u) || std::fabs(d.at.z - me.z) > 2.2f || !homes::doorIsYours(d.at)) continue;
        *out = d;
        return true;
    }
    return false;
}
// A door of your home that the game keeps shut for good, unlocked or not (0x00200000: Mansion 1's glass doors to its pool, issue #16).
bool stuckDoor(const Vector3& me, Vector3* at) {
    for (const Door& d : around(me, 2.2f))
        if ((d.flags & 0x01200000u) == 0x01200000u && !(d.flags & 1u) && homes::doorIsYours(d.at)) { *at = d.at; return true; }
    return false;
}
// A business door you stand at: tap locks or unlocks the whole place; hold starts or ends a delivery shift (v1.17).
bool bizDoorSpot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold, int* place) {
    for (const Door& d : around(me, 2.5f)) {
        if (!lockable(d) && !g_changed.count(d.id)) continue;
        const int p = biz::placeOfDoor(d.at);
        if (p < 0 || homes::doorIsYours(d.at)) continue;
        *at = d.at, *place = p;
        *label = biz::placeName(p) + (biz::lockedByYou(p) ? ": locked" : ": open");
        *tap = biz::lockedByYou(p) ? "Unlock the doors" : "Lock the doors";
        *hold = biz::shiftHold(p);
        return true;
    }
    // (v1.25, #37) A place without a door the game can open (a front that's only painted on: Ricardo's Tires): its shift starts in front of it.
    const int p = biz::placeOfDoor(me);
    if (p < 0 || homes::doorIsYours(me)) return false;
    const Vector3 there = biz::whereIs(p);
    const float dx = there.x - me.x, dy = there.y - me.y, n = std::hypot(dx, dy);
    if (n > 18.f) return false;
    for (const Door& d : around(me, 45.f))
        if ((lockable(d) || g_changed.count(d.id)) && !isGate(d) && biz::placeOfDoor(d.at) == p) return false;
    *hold = biz::shiftHold(p);
    if (hold->empty()) return false;
    *at = n > 1.5f ? game::vec(me.x + dx / n * 1.2f, me.y + dy / n * 1.2f, me.z) : me;  // towards the place: look its way
    *place = p, *label = biz::placeName(p), tap->clear();
    return true;
}
void toggleBiz(int place) {
    const bool on = !biz::lockedByYou(place);
    biz::setLocked(place, on);
    util::notify(on ? "%s: locked up" : "%s: unlocked", biz::placeName(place).c_str());
    g_next = 0;  // at once
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "count") {
        const auto a = all(false), l = all(true);
        return util::fmt("%zu doors, %zu loaded", a.size(), l.size());
    }
    if (sub == "loaded") {  // the loaded doors: id, flags, ratio, object pointer and the object's first floats
        std::string o;
        for (const Door& d : all(true)) {
            o += util::fmt("%016llX f %08X r %.2f obj %llX; ", (unsigned long long)d.id, d.flags, d.ratio, (unsigned long long)d.obj);
        }
        return o;
    }
    if (sub == "pools") {  // pools FROM TO (hex, from the game's start): the game's lists there, and how many things of each are within 12 m of you (tests)
        uint64_t from = 0xABB0000, to = 0xABC8000;
        unsigned long long want = 0;  // a third number: only things of that model, wherever they are
        sscanf(arg.c_str(), "%llx %llx %llx", (unsigned long long*)&from, (unsigned long long*)&to, &want);
        const Vector3 me = game::coords(game::me());
        std::vector<uint64_t> seen;
        for (uint64_t at = from; at < to; at += 8) {
            uint64_t pool = 0, items = 0, flagsPtr = 0;
            uint32_t size = 0, cap = 0, mask = 0;
            if (!rd(base() + at, &pool) || pool < 0x10000 || !rd(pool, &items) || items < 0x10000 || !rd(pool + 8, &size) || !rd(pool + 12, &cap) || !rd(pool + 40, &flagsPtr) || !rd(pool + 48, &mask)) continue;
            if (cap < 16 || cap > 400000 || size < 0x40 || size > 0x4000 || !mask || std::count(seen.begin(), seen.end(), pool)) continue;
            seen.push_back(pool);
            int live = 0, here = 0;
            std::string some;
            for (uint32_t i = 0; i < cap; ++i) {
                uint32_t f = 0;
                if (!quick(flagsPtr + uint64_t(i) * 4, &f, 4)) break;
                if ((~f & mask) != 0) continue;
                ++live;
                uint64_t head[4] = {}, key = 0;
                float xyz[3];
                if (!quick(items + uint64_t(i) * size + 0x20, head, sizeof head) || !head[0] || !head[3] || !quick(head[0] + 0x60, &key, 8)) continue;
                if (want) { if (key == want) ++here, some += util::fmt(" place %u flags %X", i, f), quick(head[3] + 0x90, xyz, sizeof xyz) ? some += util::fmt(" at %.1f %.1f %.1f", xyz[0], xyz[1], xyz[2]) : some; continue; }
                if (!quick(head[3] + 0x90, xyz, sizeof xyz)) continue;
                if (game::dist(me, game::vec(xyz[0], xyz[1], xyz[2])) > 12.f) continue;
                if (++here <= 40) some += util::fmt(" %016llX", (unsigned long long)key);
            }
            if (live) util::log("doors: list at %llX: things of %u bytes, %d of %u in use, %d here:%s", (unsigned long long)at, size, live, cap, here, some.c_str());
        }
        return util::fmt("%zu lists", seen.size());
    }
    if (sub == "near") {  // near [R]: loaded doors within R m (30), nearest first
        const float r = arg.empty() ? 30.f : float(atof(arg.c_str()));
        const Vector3 me = game::coords(game::me());
        std::vector<Door> v;
        for (const Door& d : all(true)) if (d.placed && game::dist(d.at, me) < r) v.push_back(d);
        std::sort(v.begin(), v.end(), [&](const Door& a, const Door& b) { return game::dist(a.at, me) < game::dist(b.at, me); });
        std::string o = util::fmt("%zu: ", v.size());
        for (const Door& d : v) o += util::fmt("%016llX %.1f m (%.1f %.1f %.1f) f %08X r %.2f; ", (unsigned long long)d.id, game::dist(d.at, me), d.at.x, d.at.y, d.at.z, d.flags, d.ratio);
        return o;
    }
    if (sub == "scan") {  // offsets in the loaded doors' objects holding a point within 150 m of you (finding where the position is)
        const Vector3 me = game::coords(game::me());
        std::map<uint64_t, int> hits;
        int n = 0;
        for (const Door& d : all(true)) {
            ++n;
            for (uint64_t off = 0; off < 0x110; off += 4) {
                float v[3];
                if (rd(d.obj + off, &v) && std::isfinite(v[0]) && std::fabs(v[0] - me.x) < 150.f && std::fabs(v[1] - me.y) < 150.f && std::fabs(v[2] - me.z) < 60.f) ++hits[off];
            }
        }
        std::map<uint64_t, int> deep;  // through a pointer in the item: (pointer offset << 16) | offset
        for (const Door& d : all(true))
            for (uint64_t po = 0; po < 0x110; po += 8) {
                uint64_t q = 0;
                if (!rd(d.obj + po, &q) || q < 0x10000) continue;
                for (uint64_t off = 0; off < 0x200; off += 4) {
                    float v[3];
                    if (rd(q + off, &v) && std::isfinite(v[0]) && std::fabs(v[0] - me.x) < 150.f && std::fabs(v[1] - me.y) < 150.f && std::fabs(v[2] - me.z) < 60.f) ++deep[(po << 16) | off];
                }
            }
        std::string o = util::fmt("%d loaded doors; offsets:", n);
        for (const auto& kv : deep) if (kv.second * 2 >= n) o += util::fmt(" [+%llX]+%llX x%d", (unsigned long long)(kv.first >> 16), (unsigned long long)(kv.first & 0xFFFF), kv.second);
        o += ";";
        for (const auto& kv : hits) o += util::fmt(" +%llX x%d", (unsigned long long)kv.first, kv.second);
        uint64_t pool = 0; uint32_t size = 0;
        rd(base() + kObjPool, &pool), rd(pool + 8, &size);
        return o + util::fmt(" (item size %X)", size);
    }
    if (sub == "look") {  // what the view's middle rests on, and the door record whose object it is
        const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
        const float p = rot.x * 3.14159265f / 180.f, y = rot.z * 3.14159265f / 180.f;
        const Vector3 dir = game::vec(-std::sin(y) * std::cos(p), std::cos(y) * std::cos(p), std::sin(p));
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(cam, game::vec(cam.x + dir.x * 20.f, cam.y + dir.y * 20.f, cam.z + dir.z * 20.f), -1, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);
        Entity e;
        e.a = ent[0], e.b = ent[1];
        std::string o = util::fmt("hit %d at %.2f %.2f %.2f ent %llX:%llX", int(hit[0] & 0xFF), end[0], end[1], end[2], (unsigned long long)e.a, (unsigned long long)e.b);
        if (!game::exists(e)) return o + " (none)";
        const Vector3 c = game::coords(e);
        o += util::fmt(" model %08X at %.2f %.2f %.2f obj %d", uint32_t(ENTITY::GET_ENTITY_MODEL(e)), c.x, c.y, c.z, ENTITY::IS_ENTITY_AN_OBJECT(e) ? 1 : 0);
        for (const Door& d : all(true))
            if (d.obj == e.a || d.obj == e.b) o += util::fmt(" = door %016llX flags %08X ratio %.2f", (unsigned long long)d.id, d.flags, d.ratio);
        // where the position sits in the object (for reading loaded doors' places without a handle)
        for (const Door& d : all(true))
            if (d.obj == e.a || d.obj == e.b)
                for (uint64_t off = 0; off < 0x200; off += 4) {
                    float v[3];
                    if (rd(d.obj + off, &v) && std::fabs(v[0] - c.x) < 0.05f && std::fabs(v[1] - c.y) < 0.05f && std::fabs(v[2] - c.z) < 0.05f)
                        o += util::fmt(" pos at +%llX", (unsigned long long)off);
                }
        return o;
    }
    if (sub == "open" || sub == "shut" || sub == "unlock") {  // open|shut|unlock ID (hex)
        const uint64_t id = std::strtoull(arg.c_str(), nullptr, 16);
        for (const Door& d : all(false))
            if (d.id == id) {
                if (sub == "unlock") { vh::invoke<void>(REQUEST_DOOR_FLAGS, id, TRUE, 1, 0, 0); return util::fmt("asked to unlock (flags were %08X)", d.flags); }
                vh::invoke<void>(SET_DOOR_OPEN_RATIO, id, sub == "open" ? 1.0f : 0.0f, FALSE, 2);
                return util::fmt("asked to %s (flags %08X ratio %.2f)", sub.c_str(), d.flags, d.ratio);
            }
        return "no such door";
    }
    if (sub == "gates") {  // the wide gates on your ground here, and every gate within 60 m with whose it is
        std::string o = util::fmt("%zu for your car:", g_gates.size());
        for (const auto& g : g_gates) o += util::fmt(" %016llX (%.1f %.1f)%s", (unsigned long long)g.first, g.second.at.x, g.second.at.y, g.second.open ? " open" : "");
        o += "; near:";
        const Vector3 me = game::coords(game::me());
        for (const Door& d : around(me, 60.f)) if (isGate(d)) o += util::fmt(" %016llX %.0f m f %08X r %.2f%s%s;", (unsigned long long)d.id, game::dist(d.at, me), d.flags, d.ratio, forCars(modelOf(d)) ? " wide" : "", homes::gateIsYours(d.at) ? " yours" : "");
        return o;
    }
    if (sub == "ratio") {  // ratio ID R: opened to R (-1 to 1), to see which way it swings (tests)
        uint64_t id = 0; float r = 0;
        if (sscanf(arg.c_str(), "%llx %f", (unsigned long long*)&id, &r) != 2) return "ratio ID R";
        for (const Door& d : all(true)) if (d.id == id) { setOpen(id, r); return "asked"; }
        return "no such door";
    }
    if (sub == "stepto") {  // stepto: to the nearest door of a business of yours within 40 m, a metre out, facing it (tests)
        const Vector3 me = game::coords(game::me());
        for (const Door& d : around(me, 40.f)) {
            if ((!lockable(d) && !g_changed.count(d.id)) || biz::placeOfDoor(d.at) < 0 || homes::doorIsYours(d.at)) continue;
            const float dx = me.x - d.at.x, dy = me.y - d.at.y, l = std::max(0.1f, std::hypot(dx, dy));
            const Vector3 to = game::vec(d.at.x + dx / l * 1.0f, d.at.y + dy / l * 1.0f, d.at.z);
            jobs::post("stepto", [to, d] {
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), to, FALSE, FALSE, FALSE, -1.0f);
                ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(d.at.x - to.x), d.at.y - to.y));  // radians in this build
            });
            return util::fmt("stepping to door %016llX at %.1f %.1f %.1f", (unsigned long long)d.id, d.at.x, d.at.y, d.at.z);
        }
        return "no door of a business of yours within 40 m";
    }
    if (sub == "togglehere") {  // the business you're at: locked or unlocked, as its door's prompt does it
        const int p = biz::placeOfDoor(game::coords(game::me()));
        if (p < 0) return "not at a business of yours";
        toggleBiz(p);
        return biz::placeName(p) + (biz::lockedByYou(p) ? ": locked" : ": unlocked");
    }
    if (sub == "spot") {  // the door prompt you'd get here
        Vector3 at; std::string label, tap, hold; int place = -1;
        return bizDoorSpot(game::coords(game::me()), &at, &label, &tap, &hold, &place) ? label + " | " + tap + " | hold: " + hold : std::string("no business door within 2.5 m");
    }
    if (sub == "keys") return g_lastKeys.empty() ? std::string("nothing changed yet") : g_lastKeys + util::fmt("; %zu doors changed", g_changed.size());
    if (sub == "lock") { const uint64_t id = std::strtoull(arg.c_str(), nullptr, 16); request(id, true); return "asked to lock"; }
    return "doors: count | loaded | near [R] | look | keys | open|shut|unlock|lock ID";
}
}  // namespace doors
