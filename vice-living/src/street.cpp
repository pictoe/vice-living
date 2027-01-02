// Vice Living - your name on the street (v1.30): in an area that likes you, somebody waves now and then, in passing or from where they stand.
// Where you're feared, whoever you walk up to takes a step back. Both are the game's own movements (two friends who run into each other; people
// who are being threatened). Only strangers of the game's own who have nothing to do, and never in a mission. config.ini: street_greetings.
#include "street.h"
#include "clips.h"
#include "config.h"
#include "parts.h"
#include "standing.h"

#include <cmath>

namespace crime { std::string areaName(const Vector3& p); }
namespace economy { int chance(int n); }
namespace homes { std::string homeHereId(); bool ofYours(const Ped& p); }
namespace story { bool on(); }

namespace street {
namespace {
#define MEET "scripted@non_interactive_events@interaction@prototype@friend_run-in@wave@"
struct Move { const char *dict, *clip; float s; };
// (Looked at one by one on film: who walks, waves and looks to their right or left; who stands, waves and looks ahead. The others hardly lift a hand.)
constexpr Move kRight[] = {{MEET "from_right@single@stand@1f_1m", "action_ped_01", 4.f}, {MEET "from_right@high@stand@1f_1m", "action_ped_01", 4.3f}};
constexpr Move kLeft[] = {{MEET "from_left@look-at@stand@1f_1m", "action_ped_01", 4.9f}, {MEET "from_left@double@stand@1f_1m", "action_ped_01", 4.7f}};
constexpr Move kStill = {MEET "from_left@double@stand@1f_1m", "action_ped_00", 4.7f};
constexpr Move kBack = {"gameplay@interaction_ped@intimidation@on_foot@back_away@short", "back_away_fwd_0_80cm", 2.3f};

double g_next = 20.0, g_look = 0, g_areaAt = 0, g_until = 0;
std::string g_area;
bool g_busy = false, g_still = false;
Ped g_who{};
Move g_move{};
Ped g_test{};      // tests: somebody made for it
int g_forced = 0;  // tests: 1 a wave, 2 a step back, whatever the area thinks
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }

bool quiet(const Ped& me) {
    return story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || ENTITY::IS_ENTITY_DEAD(me) || clips::two || PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
}
// A stranger with nothing to do: somebody of the game's own, standing or walking, whom nobody else has plans for.
bool free(const Ped& p, const Ped& me) {
    if (game::exists(g_test) && p == g_test) return !ENTITY::IS_ENTITY_DEAD(p);
    return game::exists(p) && !(p == me) && !PED::IS_PED_A_PLAYER(p) && engine::ped::isHuman(H(p)) && !ENTITY::IS_ENTITY_DEAD(p) && !ENTITY::IS_ENTITY_A_MISSION_ENTITY(p) && !homes::ofYours(p) &&
           !game::spawnedByKerosene(p) && !engine::ped::inAnyVehicle(H(p)) && !engine::ped::isFleeing(H(p)) && !engine::ped::inCombatWith(H(p), H(me)) && !engine::ped::isRagdoll(H(p)) &&
           !TASK::PED_HAS_USE_SCENARIO_TASK(p) && ENTITY::IS_ENTITY_VISIBLE(p) && ENTITY::IS_ENTITY_ON_SCREEN(p);
}
void begin(const Ped& p, const Move& m, bool turn, bool still) {
    if (g_busy) return;
    jobs::post("somebody knows you", [p, m, turn, still, mark = parts::held(g_busy)] {
        if (!clips::load(m.dict, 2000)) return util::log("street: %s isn't there", m.dict);
        const Ped me = game::me();
        if (!free(p, me)) return clips::drop(m.dict);
        if (turn) {
            TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, me, 700, 0.f, 0.f, 0.f);
            WAIT(550);
            if (!free(p, me)) return clips::drop(m.dict);
        }
        clips::play(p, m.dict, m.clip);
        g_who = p, g_move = m, g_still = still, g_until = util::now() + m.s;
        util::log("street: %s, %.1f m away", m.dict == kBack.dict ? "steps back" : still ? "waves, standing" : "waves, walking", game::dist(game::coords(p), game::coords(me)));
    });
}
void end() {  // they go on with their day
    if (game::exists(g_who) && !ENTITY::IS_ENTITY_DEAD(g_who) && !engine::ped::isFleeing(H(g_who))) TASK::TASK_WANDER_STANDARD(g_who, 0.f, 0);
    clips::drop(g_move.dict);
    g_who = Ped{}, g_until = 0;
}
// What would somebody near do now? 0 nothing, 1 wave, 2 step back.
bool tryOne(int what, const Ped& me) {
    const Vector3 at = game::coords(me);
    for (const Ped& p : game::nearbyPeds(what == 2 ? 4.f : 10.f, 24)) {
        if (!free(p, me)) continue;
        const Vector3 q = game::coords(p), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
        const float d = std::hypot(at.x - q.x, at.y - q.y), speed = ENTITY::GET_ENTITY_SPEED(p);
        if (std::fabs(at.z - q.z) > 1.2f || d < 0.9f || speed > 2.2f) continue;
        const float ahead = (f.x * (at.x - q.x) + f.y * (at.y - q.y)) / d, right = (f.y * (at.x - q.x) - f.x * (at.y - q.y)) / d;
        if (what == 2) {
            if (d > 3.2f || ahead < 0.55f || speed > 2.1f) continue;  // (they have to see you coming)
            return begin(p, kBack, ahead < 0.94f, true), true;
        }
        if (d < 2.2f || ahead < 0.1f) continue;
        const bool still = speed < 0.25f;
        if (!still && (ahead > 0.97f && d < 4.f)) continue;  // (walking straight into you)
        const int k = economy::chance(2);
        return begin(p, still ? kStill : right > 0 ? kRight[k] : kLeft[k], still, still), true;
    }
    return false;
}
}  // namespace

void tick(double now) {
    if (g_until > 0) {
        if (now > g_until || !game::exists(g_who) || engine::ped::isFleeing(H(g_who)) || engine::ped::isRagdoll(H(g_who))) end();
        return;
    }
    if (now < g_look || g_busy) return;
    g_look = now + 0.6;
    if (!g_forced && (now < g_next || !config::may(config::Greetings))) return;
    const Ped me = game::me();
    if (engine::ped::inAnyVehicle(H(me)) || quiet(me) || !homes::homeHereId().empty()) return;
    if (now > g_areaAt) g_area = crime::areaName(game::coords(me)), g_areaAt = now + 8;
    const int l = standing::liked(g_area), f = standing::feared(g_area);
    const int what = g_forced ? g_forced : l < 30 && f < 30 ? 0 : economy::chance(l + f) < l ? (l >= 30 ? 1 : 0) : f >= 30 ? 2 : 0;
    if (!what) { g_next = now + 6; return; }
    if (!tryOne(what, me)) return;
    g_forced = 0;
    g_next = now + (std::max(l, f) >= 80 ? 20 : std::max(l, f) >= 55 ? 32 : 50) + economy::chance(30);
}
std::string lab(const std::string& sub, const std::string& arg) {  // street wave | back | who
    if (sub == "wave") { g_forced = 1; return "the next one who can, waves"; }
    if (sub == "back") { g_forced = 2; return "the next one who can, steps back"; }
    if (sub == "make") {  // make WALKS SIDE: somebody 8 m ahead of the camera, SIDE m to its right, who walks past you (1) or stands there (0)
        const auto a = util::split(arg, ' ');
        const bool walks = a.size() < 1 || a[0] != "0";
        const float side = a.size() > 1 ? float(atof(a[1].c_str())) : 1.5f;
        if (!jobs::post("a test passerby", [walks, side] {
                const Ped me = game::me();
                const Vector3 at = game::coords(me), r = CAM::GET_GAMEPLAY_CAM_ROT(2);
                const float h = r.z, fx = -std::sin(h), fy = std::cos(h), d = walks ? 8.f : 3.f;
                if (game::exists(g_test)) game::deleteEntity(g_test);
                const uint64_t key = util::modelKey("a_m_x_aa_criminalcity_casual_mixed_mid_00");
                if (!key || !game::loadModel(key, 5000)) return util::log("street: nobody to copy");
                std::string why;
                if (!config::person(key, game::vec(at.x + fx * d + fy * side, at.y + fy * d - fx * side, at.z - 1.f), h + 3.14159f, &g_test, &why)) return util::log("street: no passerby: %s", why.c_str());
                engine::entity::keep(H(g_test)), engine::ped::ignoreEvents(H(g_test));
                ENTITY::SET_ENTITY_VISIBLE(g_test, TRUE);
                parts::made(g_test.a, g_test.b, key);
                WAIT(300);
                if (walks) TASK::TASK_GO_TO_COORD_ANY_MEANS(g_test, game::vec(at.x - fx * 12 + fy * side, at.y - fy * 12 - fx * side, at.z), 1.1f, Entity{}, FALSE, 0, -1.f);
                util::log("street: a passerby");
            })) return "busy";
        return "coming";
    }
    if (sub == "play") {  // play DICT CLIP: on that somebody
        const auto a = util::split(arg, ' ');
        if (a.size() < 2 || !game::exists(g_test)) return "play DICT CLIP, after make";
        jobs::post("a test clip", [a] { if (clips::load(a[0].c_str(), 3000)) clips::play(g_test, a[0].c_str(), a[1].c_str()), util::log("street: plays"); else util::log("street: no such clip"); });
        return "going";
    }
    if (sub == "off") { g_forced = 0; return "as usual"; }
    std::string s = util::fmt("%s %d/%d, next in %.0f s;", g_area.c_str(), standing::liked(g_area), standing::feared(g_area), g_next - util::now());
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    for (const Ped& p : game::nearbyPeds(30.f, 14)) s += util::fmt(" %.1f m %s%s%s %.1f m/s;", game::dist(at, game::coords(p)), free(p, me) ? "free" : "busy", TASK::PED_HAS_USE_SCENARIO_TASK(p) ? " scenario" : "", ENTITY::IS_ENTITY_ON_SCREEN(p) ? "" : " unseen", ENTITY::GET_ENTITY_SPEED(p));
    return s;
}
}  // namespace street
