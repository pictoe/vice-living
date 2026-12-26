// Vice Living: the clear-spot search Kerosene's vehicle spawner uses (vehicles.cpp, MIT, see LICENSE-Kerosene), alone:
// cars from the garage and the dealer are put down beside you with it.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace vehicles {
namespace {
std::vector<Vehicle> g_spawned;  // none here: this mod keeps its own cars (garage.cpp)
Vehicle g_last;
int g_place = 0;
bool g_onRoad = false;  // the last spot found was a road slot
constexpr uint64_t kGetModelDimensions = 0x2FAB58182347222Aull;
constexpr float kGap = 1.2f;  // clear space kept between two vehicles' boxes

struct Footprint { float halfLen = 2.6f, halfWid = 1.15f, bottom = 1.0f, height = 1.6f; bool known = false; };  // bottom: origin height above the model's lowest point; known: the game's own dimensions
struct Box { float x, y, z, heading, halfLen, halfWid; };
struct Spot { Vector3 pos; float heading = 0.f; float ground = 0.f; bool level = false; };

// GET_MODEL_DIMENSIONS (corroborated in the NativeDB, not verified): two vectors, read into 32-byte buffers so either
// vector layout fits. Anything implausible keeps the defaults (a typical car, its origin 1 m above its wheels' base:
// spawned a little high rather than in the ground), not cached. Sizes up to an airliner's (v1.16: the limits were a car's,
// and the Jet, 60 m, was sized as a car and put down on top of you).
Footprint footprint(uint64_t key) {
    static std::vector<std::pair<uint64_t, Footprint>> cache;
    static int reported = 0;
    for (const auto& c : cache)
        if (c.first == key) return c.second;
    Footprint f;
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (key && game::nativeOk(kGetModelDimensions))
        vh::invoke<void>(kGetModelDimensions, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    const bool ok = std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.3f && w < 100.f && l > 0.5f && l < 100.f &&
                    h > 0.3f && h < 35.f && mn[2] < 0.f && mn[2] > -15.f;
    if (ok) {
        f.known = true;
        f.halfWid = std::max(std::fabs(mn[0]), std::fabs(mx[0]));
        f.halfLen = std::max(std::fabs(mn[1]), std::fabs(mx[1]));
        f.bottom = -mn[2];
        f.height = h;
    }
    if (reported < 3) {  // enough to see in ViceHook.log whether the game answers
        ++reported;
        util::log("spawn: model 0x%016llX is %.1f x %.1f m, origin %.2f m above its base (%s)", (unsigned long long)key,
                  f.halfLen * 2, f.halfWid * 2, f.bottom, ok ? "the game's dimensions" : "no dimensions from the game: a typical car's");
    }
    if (ok && cache.size() < 256) cache.emplace_back(key, f);
    return f;
}

Box boxOf(const Vehicle& v) {
    const Vector3 p = game::coords(v);
    const Footprint f = footprint(game::modelOf(v));
    return Box{p.x, p.y, p.z, game::heading(v), f.halfLen, f.halfWid};
}

// Two boxes on the ground plane (separating axes), `gap` metres apart at least; boxes on another level don't touch.
bool overlap(const Box& a, const Box& b, float gap) {
    if (std::fabs(a.z - b.z) > 3.5f) return false;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float reach = std::hypot(a.halfLen, a.halfWid) + std::hypot(b.halfLen, b.halfWid) + gap;
    if (dx * dx + dy * dy > reach * reach) return false;
    const float axes[4][2] = {{-std::sin(a.heading), std::cos(a.heading)}, {std::cos(a.heading), std::sin(a.heading)},
                              {-std::sin(b.heading), std::cos(b.heading)}, {std::cos(b.heading), std::sin(b.heading)}};
    auto radius = [](const Box& o, const float* u) {
        const float fx = -std::sin(o.heading), fy = std::cos(o.heading);
        return o.halfLen * std::fabs(fx * u[0] + fy * u[1]) + o.halfWid * std::fabs(fy * u[0] - fx * u[1]);
    };
    for (const auto& u : axes)
        if (std::fabs(dx * u[0] + dy * u[1]) > radius(a, u) + radius(b, u) + gap) return false;
    return true;
}

bool ours(const Vehicle& v) {
    if (!v.valid()) return false;
    for (const Vehicle& o : g_spawned)
        if (o == v) return true;
    return false;
}

void prune() {
    g_spawned.erase(std::remove_if(g_spawned.begin(), g_spawned.end(), [](const Vehicle& v) { return !game::exists(v); }),
                    g_spawned.end());
    if (!game::exists(g_last)) g_last = Vehicle{};
}

// Everything a new vehicle must keep clear of, as it is right now: the vehicles around you (traffic, parked cars,
// the one you're in, every one this spawner made that still exists) and you.
std::vector<Box> obstacles() {
    std::vector<Vehicle> vs = game::nearbyVehicles(60.f, 64);
    Vehicle mine = game::vehicle();
    if (mine.valid()) vs.push_back(mine);
    for (const Vehicle& v : g_spawned) vs.push_back(v);
    std::vector<Box> out;
    for (size_t i = 0; i < vs.size(); ++i) {
        bool dup = false;
        for (size_t j = 0; j < i && !dup; ++j) dup = vs[j] == vs[i];
        if (dup || !game::exists(vs[i])) continue;
        out.push_back(boxOf(vs[i]));
    }
    Ped me = game::me();
    if (!mine.valid() && game::exists(me)) {
        const Vector3 p = game::coords(me);
        out.push_back(Box{p.x, p.y, p.z, 0.f, 0.6f, 0.6f});
    }
    return out;
}

bool clear(const Box& b, const std::vector<Box>& obs) {
    for (const Box& o : obs)
        if (overlap(b, o, kGap)) return false;
    return true;
}

// The game's road nodes (EXP: GET_CLOSEST_VEHICLE_NODE_WITH_HEADING is corroborated, not verified). Slots along the
// nearest roads ahead of you, nose to tail, facing the way the road runs (z: the road). Empty when the game gives
// nothing sensible.
constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull;
std::vector<Spot> roadSlots(const Vector3& from, float heading, const Footprint& fp, float reach = 40.f) {
    std::vector<Spot> out;
    if (!game::nativeOk(kClosestNode)) return out;
    std::vector<Spot> nodes;
    const float fx = -std::sin(heading), fy = std::cos(heading);
    for (float ahead : {8.f, 18.f, 0.f, 30.f, -15.f}) {
        alignas(16) float pos[8] = {};
        alignas(16) float hdg[4] = {};
        const Vector3 probe = game::vec(from.x + fx * ahead, from.y + fy * ahead, from.z);
        if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(probe, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE))
            continue;
        float h = hdg[0];
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || !std::isfinite(h)) continue;
        if (std::fabs(h) > 6.3f) h *= 0.0174533f;  // degrees, as in GTA V
        const float d = std::hypot(pos[0] - from.x, pos[1] - from.y);
        if (d > reach || std::fabs(pos[2] - from.z) > 8.f) continue;
        bool dup = false;
        for (const Spot& n : nodes) dup = dup || std::hypot(n.pos.x - pos[0], n.pos.y - pos[1]) < 3.f;
        if (!dup) nodes.push_back(Spot{game::vec(pos[0], pos[1], pos[2]), h, pos[2], true});
    }
    const float step = fp.halfLen * 2.f + kGap + 0.5f;
    for (const Spot& n : nodes) {
        const float rx = -std::sin(n.heading), ry = std::cos(n.heading);
        for (int k : {0, 1, -1, 2, -2, 3, -3}) {
            const float x = n.pos.x + rx * step * k, y = n.pos.y + ry * step * k;
            float gz = n.ground;
            const bool level = game::groundZ(game::vec(x, y, 0.f), &gz) && std::fabs(gz - n.ground) < 2.f;
            out.push_back(Spot{game::vec(x, y, (level ? gz : n.ground) + fp.bottom + 0.35f), n.heading, level ? gz : n.ground, true});
        }
    }
    return out;
}

// Under a roof: something solid up to 10 m straight above (a ceiling, a floor above). The game's interiors reach out
// over a home's yard and driveway, so being in one isn't being indoors.
bool roofed(float x, float y, float z) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, z + 1.2f), game::vec(x, y, z + 11.f), 1 | 16, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    return vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF);
}

// A clear spot near you for a vehicle of footprint `fp`. Beside You: a row just past your front, then beside you,
// then further rows ahead and behind, side by side like a car park, all facing your way (`sideFirst`: beside you
// before ahead of you, for when you're moving). On the Road: the road slots first. Its height: the ground there plus
// the model's own base height, when that ground is on your level. False when nothing nearby is clear: a crowded spot
// makes nothing rather than an overlap.
bool wet(float x, float y, float gz);  // below
bool waterZ(float x, float y, float hint, float* out);
bool findSpot(const Footprint& fp, bool sideFirst, Spot* out, bool orRoad = false) {
    g_onRoad = false;
    Ped me = game::me();
    if (!game::exists(me)) return false;
    const Vehicle mine = game::vehicle();
    const Entity ref = mine.valid() ? mine : me;
    const Vector3 rp = game::coords(ref);
    const float rh = game::heading(ref);
    const Footprint rf = mine.valid() ? footprint(game::modelOf(mine)) : Footprint{0.5f, 0.5f, 1.0f};
    const std::vector<Box> obs = obstacles();

    // The ground under you: the probe answers the highest surface (a bridge above you counts), so only one that's
    // just under you is believed; else your own height says where it is.
    float baseZ = rp.z - rf.bottom;
    { float gz; if (game::groundZ(rp, &gz) && gz <= rp.z + 0.5f && gz > rp.z - rf.bottom - 3.f) baseZ = gz; }

    // Indoors (a home, a shop): never in the room with you (v1.9; it was put down beside the sofa). The nearest road
    // outside first, facing the way it runs, then a spot near you that's outdoors; nothing at all rather than inside.
    const bool indoors = (INTERIOR::GET_INTERIOR_FROM_ENTITY(ref) != 0 || INTERIOR::GET_INTERIOR_AT_COORDS(rp) != 0) && roofed(rp.x, rp.y, baseZ);
    auto outdoors = [&](float x, float y, float z) {
        return !indoors || INTERIOR::GET_INTERIOR_AT_COORDS(game::vec(x, y, z + 1.f)) == 0 || !roofed(x, y, z);
    };
    if (indoors) util::log("spawn: you're indoors: the car goes outside");
    if ((g_place == 1 && ui::settings.experimental) || indoors) {
        for (const Spot& s : roadSlots(rp, rh, fp, indoors ? 90.f : 40.f)) {
            if (!outdoors(s.pos.x, s.pos.y, s.ground)) continue;
            if (clear(Box{s.pos.x, s.pos.y, s.ground + fp.bottom, s.heading, fp.halfLen, fp.halfWid}, obs)) {
                *out = s;
                g_onRoad = true;
                util::log("spawn: on the road, %.1f m from you", std::hypot(s.pos.x - rp.x, s.pos.y - rp.y));
                return true;
            }
        }
        util::log("spawn: no clear road slot nearby (or no road node from the game): placing it beside you");
    }

    const float fx = -std::sin(rh), fy = std::cos(rh), rx = std::cos(rh), ry = std::sin(rh);
    const float ahead = rf.halfLen + kGap + 0.8f + fp.halfLen;  // the first row: just past your front
    const float rowStep = fp.halfLen * 2.f + kGap + 0.8f;
    const float side = fp.halfWid * 2.f + kGap + 0.6f;
    const float beside = rf.halfWid + kGap + 0.6f + fp.halfWid;
    std::vector<std::pair<float, float>> local;  // (right, forward) from you
    if (sideFirst) { local.push_back({beside, 0.f}); local.push_back({-beside, 0.f}); }
    for (int row = 0; row < 3; ++row) {
        const float f = ahead + rowStep * row;
        local.push_back({0.f, f});
        for (int k = 1; k <= 3; ++k) { local.push_back({side * k, f}); local.push_back({-side * k, f}); }
        if (row == 0 && !sideFirst) { local.push_back({beside, 0.f}); local.push_back({-beside, 0.f}); }
    }
    for (int k = 0; k <= 2; ++k) {
        const float b = -(rf.halfLen + kGap + 0.8f + fp.halfLen);
        local.push_back({side * k, b});
        if (k) local.push_back({-side * k, b});
    }
    // 0 level ground, 1 no ground found there, 2 ground well below you (a drop: it lands); ground well above you
    // (a hillside, a wall, a roof over a tunnel) is never used: that's where a car ends up inside something.
    int bestRank = 3;
    for (const auto& l : local) {
        const float x = rp.x + rx * l.first + fx * l.second, y = rp.y + ry * l.first + fy * l.second;
        float gz = 0.f;
        const bool found = game::groundZ(game::vec(x, y, 0.f), &gz);
        if (found && gz > baseZ + 2.5f) continue;
        // never into the water (2026-12-26: off a pier the "ground" is the sea bed, and the car sank)
        if (float w; found ? wet(x, y, gz) : waterZ(x, y, baseZ, &w) && w > baseZ - 12.f) continue;
        const int rank = !found ? 1 : gz > baseZ - 2.5f ? 0 : 2;
        if (rank >= bestRank) continue;
        const float ground = rank == 0 ? gz : baseZ;
        if (!clear(Box{x, y, ground + fp.bottom, rh, fp.halfLen, fp.halfWid}, obs)) continue;
        if (!outdoors(x, y, ground)) continue;
        *out = Spot{game::vec(x, y, ground + fp.bottom + 0.35f), rh, ground, rank == 0};
        bestRank = rank;
        if (rank == 0) break;
    }
    if (orRoad && bestRank > 0)  // nothing level beside you (a pier, a slope): the nearest road
        for (const Spot& s : roadSlots(rp, rh, fp, 120.f)) {
            if (wet(s.pos.x, s.pos.y, s.ground) || !clear(Box{s.pos.x, s.pos.y, s.ground + fp.bottom, s.heading, fp.halfLen, fp.halfWid}, obs)) continue;
            *out = s;
            return true;
        }
    return bestRank < 3;
}

// Deletes vehicles this spawner made, never one you sit in (that one is returned, with any that wouldn't go).
std::vector<Vehicle> removeNow(const std::vector<Vehicle>& which) {
    std::vector<Vehicle> left, tried;
    const Vehicle cur = game::vehicle();
    for (Vehicle v : which) {
        if (!game::exists(v)) continue;
        if (v == cur) { left.push_back(v); continue; }
        Vehicle d = v;
        game::deleteEntity(d);
        tried.push_back(v);
    }
    if (tried.empty()) return left;
    WAIT(0);  // the physics world lets go of the deleted bodies before anything takes their place
    for (Vehicle v : tried) {
        if (!game::exists(v)) continue;
        Vehicle d = v;  // once more, then it stays (and counts as an obstacle)
        if (!game::deleteEntity(d)) left.push_back(v);
    }
    return left;
}

// ---- Vice Living (v1.16): boats onto the water, aircraft onto open ground ----
// The way Real Garages VI puts a delivered boat on the water (korpsicle, MIT: lib/real_garages_game.luau water_spot):
// rings around you, a spot with water at the hull's middle, bow, stern and both sides, deep enough everywhere.
constexpr uint64_t kIsHeli = 0xDCE4334788AF94EAull, kIsPlane = 0xA0948AB42D7BA0DEull, kWaterHeight = 0x5D9D3FC0230C96F5ull;
int g_probes = 0;  // shape tests in the current search (a plane's search is cut off past a budget)

// Something solid (the world, objects, plants) on the line from a to b.
bool probeHit(const Vector3& a, const Vector3& b) {
    ++g_probes;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 1 | 16 | 256, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    return vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF);
}
// The water's surface at (x, y), without waves; the reference height picks the body of water (as teleport.cpp's waterAt).
bool waterZ(float x, float y, float hint, float* out) {
    static const bool have = game::nativeOk(kWaterHeight);
    if (!have) return false;
    for (float ref : {hint + 3.f, std::max(hint, 0.f) + 40.f}) {
        alignas(16) float h[4] = {};
        if (!WATER::GET_WATER_HEIGHT_NO_WAVES(game::vec(x, y, ref), reinterpret_cast<Any>(h))) continue;
        if (std::isfinite(h[0]) && h[0] > -20.f && h[0] < 300.f) { *out = h[0]; return true; }
    }
    return false;
}
// Water over the ground here (a lake, the sea, a pool): its surface more than 0.3 m above the ground.
bool wet(float x, float y, float gz) {
    float w;
    return waterZ(x, y, gz, &w) && w > gz + 0.3f;
}
// Open water for a hull of footprint fp at (x, y), facing h: water at its middle, bow, stern and both sides on one level, at
// least `depth` deep (the highest thing under it that far below the surface: a pier over it counts as ground). Its surface.
bool openWater(float x, float y, float hint, float h, const Footprint& fp, float* surface) {
    float w;
    if (!waterZ(x, y, hint, &w) || std::fabs(w - hint) > 15.f) return false;
    const float depth = std::min(4.f, 1.5f + fp.halfLen * 0.05f);
    const float fx = -std::sin(h), fy = std::cos(h), rx = std::cos(h), ry = std::sin(h);
    const float half = fp.halfLen + 2.f, side = std::max(3.f, fp.halfWid + 1.5f);
    const float pts[5][2] = {{0.f, 0.f}, {half, 0.f}, {-half, 0.f}, {0.f, side}, {0.f, -side}};
    for (const auto& p : pts) {
        const float px = x + fx * p[0] + rx * p[1], py = y + fy * p[0] + ry * p[1];
        float pw, g;
        if (!waterZ(px, py, w, &pw) || std::fabs(pw - w) > 0.5f) return false;
        if (game::groundZ(game::vec(px, py, 0.f), &g) && g > w - depth) return false;
    }
    *surface = w;
    return true;
}
// Where you are and which way you face (your vehicle's when you're in one), how far out a delivery starts, and your ground.
struct Origin { Vector3 at; float heading = 0.f, clearance = 1.f, base = 0.f; };
bool origin(Origin* o) {
    const Ped me = game::me();
    if (!game::exists(me)) return false;
    const Vehicle mine = game::vehicle();
    const Entity ref = mine.valid() ? mine : me;
    o->at = game::coords(ref);
    o->heading = game::heading(ref);
    const Footprint rf = mine.valid() ? footprint(game::modelOf(mine)) : Footprint{0.5f, 0.5f, 1.0f, 1.8f};
    o->clearance = std::max(rf.halfLen, rf.halfWid);
    o->base = o->at.z - rf.bottom;
    float gz;
    if (game::groundZ(o->at, &gz) && gz <= o->at.z + 0.5f && gz > o->at.z - rf.bottom - 3.f) o->base = gz;
    return true;
}
const float kAngles[] = {0.f, 0.45f, -0.45f, 0.9f, -0.9f, 1.35f, -1.35f, 1.8f, -1.8f, 2.3f, -2.3f, 3.14159f};

// A boat: open water around you, ahead of you first, pointing away from you (it can motor off). Out to 220 m.
bool waterSpot(const Footprint& fp, Spot* out) {
    Origin o;
    if (!origin(&o)) return false;
    const std::vector<Box> obs = obstacles();
    const float first = fp.halfLen + o.clearance + 4.f;
    for (float step : {0.f, 10.f, 22.f, 36.f, 55.f, 80.f, 110.f, 150.f, 200.f}) {
        const float r = first + step;
        if (r > 225.f) break;
        for (float a : kAngles) {
            const float d = o.heading + a;
            const float x = o.at.x - std::sin(d) * r, y = o.at.y + std::cos(d) * r;
            float w;
            if (!openWater(x, y, o.at.z, d, fp, &w)) continue;
            if (!clear(Box{x, y, w, d, fp.halfLen, fp.halfWid}, obs)) continue;
            *out = Spot{game::vec(x, y, w + 0.3f), d, w, true};
            util::log("spawn: on the water %.0f m from you (surface %.2f)", r, w);
            return true;
        }
    }
    return false;
}

// A helicopter: level ground with open sky over its rotor, nothing at its height within the rotor's reach, near your level.
// Out to 150 m, nearest first.
// The nearest road (a car node) closer than `d` metres to (x, y, z): traffic would hit what's left there.
bool roadNear(float x, float y, float z, float d) {
    if (!game::nativeOk(kClosestNode)) return false;
    alignas(16) float pos[8] = {};
    alignas(16) float hdg[4] = {};
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(game::vec(x, y, z), reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE))
        return false;
    return std::isfinite(pos[0]) && std::hypot(pos[0] - x, pos[1] - y) < d && std::fabs(pos[2] - z) < 6.f;
}

// A helicopter: off the road where there's a spot (v1.16: one on a junction was shoved by traffic), else on it.
bool heliSpot(const Footprint& fp, Spot* out) {
    Origin o;
    if (!origin(&o)) return false;
    Spot onRoad;
    bool haveRoad = false;
    float roadR = 0.f;
    const std::vector<Box> obs = obstacles();
    const float reach = std::max(fp.halfLen, fp.halfWid) + 1.5f;
    const float first = reach + o.clearance + 2.f;
    g_probes = 0;
    for (float step : {0.f, 8.f, 16.f, 26.f, 38.f, 52.f, 70.f, 92.f, 120.f}) {
        const float r = first + step;
        if (r > 155.f) break;
        WAIT(0);  // a frame between rings: a long search doesn't stall the game
        for (float a : kAngles) {
            const float d = o.heading + a;
            const float x = o.at.x - std::sin(d) * r, y = o.at.y + std::cos(d) * r;
            float gz;
            if (!game::groundZ(game::vec(x, y, 0.f), &gz) || gz > o.base + 3.f || gz < o.base - 8.f || wet(x, y, gz)) continue;
            if (!clear(Box{x, y, gz + fp.bottom, o.heading, reach, reach}, obs)) continue;
            bool ok = true;
            for (int k = 0; k < 4 && ok; ++k) {  // level under the whole of it
                const float px = x + (k == 0 ? reach : k == 1 ? -reach : 0.f) * 0.7f, py = y + (k == 2 ? reach : k == 3 ? -reach : 0.f) * 0.7f;
                float g;
                ok = game::groundZ(game::vec(px, py, 0.f), &g) && std::fabs(g - gz) < 1.2f;
            }
            const float top = gz + std::max(fp.height, 2.5f);
            for (int k = 0; k < 8 && ok; ++k) {  // nothing at its sides, low or at the rotor
                const float ang = k * 0.785398f, ex = std::cos(ang) * reach, ey = std::sin(ang) * reach;
                ok = !probeHit(game::vec(x, y, gz + 1.0f), game::vec(x + ex, y + ey, gz + 1.0f)) &&
                     !probeHit(game::vec(x, y, top), game::vec(x + ex, y + ey, top));
            }
            for (int k = 0; k < 5 && ok; ++k) {  // open sky over the rotor
                const float px = x + (k == 1 ? reach : k == 2 ? -reach : 0.f), py = y + (k == 3 ? reach : k == 4 ? -reach : 0.f);
                ok = !probeHit(game::vec(px, py, gz + 1.5f), game::vec(px, py, gz + 30.f));
            }
            if (!ok) continue;
            const Spot s{game::vec(x, y, gz + fp.bottom + 0.35f), o.heading, gz, true};
            if (roadNear(x, y, gz, reach + 7.f)) {
                if (!haveRoad) onRoad = s, haveRoad = true, roadR = r;
                continue;
            }
            *out = s;
            util::log("spawn: helicopter %.0f m from you, off the road, %d shape tests", r, g_probes);
            return true;
        }
    }
    if (haveRoad) {
        *out = onRoad;
        util::log("spawn: helicopter %.0f m from you, by a road (nothing open off it), %d shape tests", roadR, g_probes);
        return true;
    }
    util::log("spawn: no open spot for a helicopter within 150 m (%d shape tests)", g_probes);
    return false;
}

// A plane: level open ground for its wings, and ahead of its nose a clear, level run to taxi out (no water, nothing in the
// way at the wheels or the wingtips). The spot with the longest run up to `want` metres; none with less than `need`. Out to
// 300 m. Worker fiber: it waits a frame between spots (hundreds of shape tests).
bool planeSpot(const Footprint& fp, Spot* out, float* runOut) {
    Origin o;
    if (!origin(&o)) return false;
    const std::vector<Box> obs = obstacles();
    const float len = fp.halfLen * 2.f, need = std::clamp(len * 4.f, 50.f, 140.f), want = std::clamp(len * 12.f, 150.f, 400.f);
    const float wing = fp.halfWid + 1.0f, first = std::max(fp.halfLen, fp.halfWid) + o.clearance + 3.f;
    float best = 0.f;
    Spot found;
    g_probes = 0;
    const double t0 = util::now();
    for (float step : {0.f, 15.f, 32.f, 52.f, 76.f, 104.f, 136.f, 172.f, 212.f, 256.f}) {
        const float r = first + step;
        if (r > 300.f) break;
        for (float a : kAngles) {
            if (g_probes > 9000 || util::now() - t0 > 6.0) break;
            const float d = o.heading + a;
            const float x = o.at.x - std::sin(d) * r, y = o.at.y + std::cos(d) * r;
            float gz;
            if (!game::groundZ(game::vec(x, y, 0.f), &gz) || gz > o.base + 4.f || gz < o.base - 10.f || wet(x, y, gz)) continue;
            if (probeHit(game::vec(x, y, gz + 1.5f), game::vec(x, y, gz + 25.f))) continue;  // under a roof or a tree
            WAIT(0);
            for (int k = 0; k < 8; ++k) {  // its heading: yours first, then round
                const float h = o.heading + k * 0.785398f;
                const float fx = -std::sin(h), fy = std::cos(h), rx = std::cos(h), ry = std::sin(h);
                if (!clear(Box{x, y, gz + fp.bottom, h, fp.halfLen + 1.f, wing}, obs)) continue;
                bool ok = true;
                for (float side : {wing, -wing})  // the wings: level ground and nothing at their height
                    if (ok) {
                        float g;
                        ok = game::groundZ(game::vec(x + rx * side, y + ry * side, 0.f), &g) && std::fabs(g - gz) < 1.5f &&
                             !probeHit(game::vec(x, y, gz + 1.6f), game::vec(x + rx * side, y + ry * side, gz + 1.6f));
                    }
                if (ok) ok = !probeHit(game::vec(x - fx * (fp.halfLen + 1.f), y - fy * (fp.halfLen + 1.f), gz + 1.2f), game::vec(x, y, gz + 1.2f));
                if (!ok) continue;
                // the run ahead of its nose, 10 m at a time
                float run = 0.f, prevZ = gz;
                Vector3 prev = game::vec(x + fx * fp.halfLen, y + fy * fp.halfLen, gz);
                while (run < want) {
                    const float s = fp.halfLen + run + 10.f;
                    const float px = x + fx * s, py = y + fy * s;
                    float g;
                    if (!game::groundZ(game::vec(px, py, 0.f), &g) || std::fabs(g - prevZ) > 1.5f || std::fabs(g - gz) > 6.f || wet(px, py, g)) break;
                    const Vector3 at = game::vec(px, py, g);
                    if (probeHit(game::vec(prev.x, prev.y, prevZ + 1.2f), game::vec(px, py, g + 1.2f))) break;
                    // the wings: at the tips, and halfway out at both wing heights (2026-12-21: a street sign's pole 3 m out
                    // from the middle stopped a Duster 5 m into a "100 m run" the tips and the middle had found clear)
                    struct Line { float side, up; };
                    const Line lines[] = {{fp.halfWid, 1.8f}, {-fp.halfWid, 1.8f}, {fp.halfWid * 0.5f, 1.0f}, {-fp.halfWid * 0.5f, 1.0f},
                                          {fp.halfWid * 0.5f, 2.4f}, {-fp.halfWid * 0.5f, 2.4f}, {0.f, 2.4f}};
                    bool tips = false;
                    for (const Line& ln : lines)
                        if (!tips) tips = probeHit(game::vec(prev.x + rx * ln.side, prev.y + ry * ln.side, prevZ + ln.up), game::vec(px + rx * ln.side, py + ry * ln.side, g + ln.up));
                    if (tips) break;
                    prev = at, prevZ = g, run += 10.f;
                }
                if (run >= need && run > best) {
                    best = run;
                    found = Spot{game::vec(x, y, gz + fp.bottom + 0.35f), h, gz, true};
                }
                if (best >= want) break;
            }
            if (best >= want) break;
        }
        if (best >= want || g_probes > 9000 || util::now() - t0 > 6.0) break;
    }
    util::log("spawn: plane (%.0f m long): %s, %d shape tests in %.1f s", len,
              best > 0.f ? util::fmt("a %.0f m run %.0f m from you", best, game::dist(found.pos, o.at)).c_str() : "no open stretch nearby", g_probes, util::now() - t0);
    if (best <= 0.f) return false;
    *out = found;
    if (runOut) *runOut = best;
    return true;
}

}  // namespace
bool lastOnRoad() { return g_onRoad; }
float baseHeight(const Entity& v) { return footprint(game::modelOf(v)).bottom; }
float halfLength(const Vehicle& v) { return footprint(game::modelOf(v)).halfLen; }
bool spotFor(uint64_t key, Vector3* pos, float* heading) {
    Spot s;
    if (!findSpot(footprint(key), false, &s)) return false;
    *pos = s.pos, *heading = s.heading;
    return true;
}
bool spotOrRoad(uint64_t key, Vector3* pos, float* heading) {  // (v1.22) where nothing beside you is level, a road near you
    Spot s;
    if (!findSpot(footprint(key), false, &s, true)) return false;
    *pos = s.pos, *heading = s.heading;
    return true;
}
// What a model is for delivery (v1.16): 0 a road vehicle, 1 a boat (jet skis too), 2 a helicopter, 3 a plane. The game's own
// answer, else the list's category (Real Garages VI found categories can't be trusted: a Cargobob is filed as military).
int kindOf(uint64_t key) {
    if (!key) return 0;
    static const bool heli = game::nativeOk(kIsHeli), plane = game::nativeOk(kIsPlane);
    if (heli && bool(vh::invoke<uint64_t>(kIsHeli, key) & 0xFF)) return 2;
    if (plane && bool(vh::invoke<uint64_t>(kIsPlane, key) & 0xFF)) return 3;
    if (game::modelIsBoat(key)) return 1;
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m) return 0;
    return m->category == "Boats" ? 1 : m->category == "Helicopters" ? 2 : m->category == "Planes" ? 3 : 0;
}
// A boat's or an aircraft's size: the model loaded first if the game doesn't know it yet. Worker fiber.
Footprint sized(uint64_t key) {
    Footprint f = footprint(key);
    if (f.known) return f;
    game::loadModel(key, 6000);
    f = footprint(key);
    game::releaseModel(key);
    if (!f.known) util::log("spawn: model 0x%016llX: no size from the game, not placed", (unsigned long long)key);
    return f;
}
// Worker fiber. A boat on open water near you; a helicopter on open ground under open sky; a plane where it can taxi out
// (`run`: the clear run ahead of it, metres). Not one whose size the game won't give: it could land on top of you.
bool waterSpotFor(uint64_t key, Vector3* pos, float* heading) {
    Spot s;
    g_onRoad = false;
    const Footprint f = sized(key);
    if (!f.known || !waterSpot(f, &s)) return false;
    *pos = s.pos, *heading = s.heading;
    return true;
}
bool airSpotFor(uint64_t key, Vector3* pos, float* heading, float* run) {
    Spot s;
    g_onRoad = false;
    if (run) *run = 0.f;
    const Footprint f = sized(key);
    const bool ok = f.known && (kindOf(key) == 3 ? planeSpot(f, &s, run) : heliSpot(f, &s));
    if (!ok) return false;
    *pos = s.pos, *heading = s.heading;
    return true;
}
float lengthOf(uint64_t key) { return sized(key).halfLen * 2.f; }
// How far its body reaches from its middle (no model load: for a vehicle in the world). "Beside it" is measured from there.
float reachOf(uint64_t key) { const Footprint f = footprint(key); return std::max(f.halfLen, f.halfWid); }

}  // namespace vehicles
