// Vice Living: the clear-spot search Kerosene's vehicle spawner uses (vehicles.cpp, MIT, see LICENSE-Kerosene), alone:
// cars from the garage and the dealer are put down beside you with it.
#include "kerosene.h"
#include <map>

namespace vehicles {
namespace {
std::vector<Vehicle> g_spawned;  // none here: this mod keeps its own cars (garage.cpp)
Vehicle g_last;
int g_place = 0;
bool g_onRoad = false;  // the last spot found was a road slot
constexpr uint64_t kGetModelDimensions = 0x2FAB58182347222Aull;
constexpr float kGap = 1.2f;  // clear space kept between two vehicles' boxes

struct Footprint { float halfLen = 2.6f, halfWid = 1.15f, bottom = 1.0f; };  // bottom: origin height above the model's lowest point
struct Box { float x, y, z, heading, halfLen, halfWid; };
struct Spot { Vector3 pos; float heading = 0.f; float ground = 0.f; bool level = false; };

// GET_MODEL_DIMENSIONS (corroborated in the NativeDB, not verified): two vectors, read into 32-byte buffers so either
// vector layout fits. Anything implausible keeps the defaults (a typical car, its origin 1 m above its wheels' base:
// spawned a little high rather than in the ground). Cached per model.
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
    const bool ok = std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.3f && w < 15.f && l > 0.5f && l < 40.f &&
                    h > 0.3f && h < 25.f && mn[2] < 0.f && mn[2] > -6.f;
    if (ok) {
        f.halfWid = std::max(std::fabs(mn[0]), std::fabs(mx[0]));
        f.halfLen = std::max(std::fabs(mn[1]), std::fabs(mx[1]));
        f.bottom = -mn[2];
    }
    if (reported < 3) {  // enough to see in ViceHook.log whether the game answers
        ++reported;
        util::log("spawn: model 0x%016llX is %.1f x %.1f m, origin %.2f m above its base (%s)", (unsigned long long)key,
                  f.halfLen * 2, f.halfWid * 2, f.bottom, ok ? "the game's dimensions" : "no dimensions from the game: a typical car's");
    }
    if (cache.size() < 256) cache.emplace_back(key, f);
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
bool findSpot(const Footprint& fp, bool sideFirst, Spot* out) {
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
        const int rank = !found ? 1 : gz > baseZ - 2.5f ? 0 : 2;
        if (rank >= bestRank) continue;
        const float ground = rank == 0 ? gz : baseZ;
        if (!clear(Box{x, y, ground + fp.bottom, rh, fp.halfLen, fp.halfWid}, obs)) continue;
        if (!outdoors(x, y, ground)) continue;
        *out = Spot{game::vec(x, y, ground + fp.bottom + 0.35f), rh, ground, rank == 0};
        bestRank = rank;
        if (rank == 0) break;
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

// Vehicles just made, watched by tick for their first second.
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

}  // namespace vehicles
