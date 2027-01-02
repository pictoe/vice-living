// Vice Living - trouble at your place (v1.23). Now and then somebody starts something at a business of yours while you're out in the
// world. Whoever works there calls you: drive over before the time is up, tell them to leave (E) or settle it another way, and the
// place's rating goes up. Too late, and they've got away with a quarter of the day's takings. Good security often deals with it alone.
//
// Not in the relaxed economy, not on missions, with the police after you, at home or on a job for a business; once a day at most.
// trouble=0 in businesses.ini turns it off.
//
// The same people do more since v1.24. Crane, the career's rival, sends some to your places, and has three standing at the door of each
// of his: send them away and that place gets cheaper (career.cpp). And a shop owner comes out when you offer protection, or when you
// come for the money (crime.cpp). Those never come to you: they're there when you turn up, and gone when you walk away.
#include "kerosene.h"
#include "config.h"
#include "engine.h"
#include "parts.h"
#include "story.h"
#include "labels.h"
#include "career.h"
#include "standing.h"
#include "crime.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace homes { std::string homeHereId(); std::string moneyText(int64_t v); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace phone { void touch(); }
namespace biz {  // businesses.cpp
int placeCount();
std::string placeName(int i);
std::string placeArea(int i);
Vector3 placeAt(int i);
bool frontSpot(Vector3 place, Vector3* spot);
bool troubleCan(int i, Vector3* at);                     // one of yours, open now, and its height is known
bool troubleMine(int i);                                 // still yours
bool troubleOn();                                        // it's wanted at all, and you aren't on a job for a business
std::string guardedNow(int i);                           // who of your people dealt with it, "" when nobody did
std::string anybodyAt(int i);                            // who calls you, "" when nobody works there
int guardSkill(int i);
int64_t troubleOver(int i, bool saved);                  // rating and takings; what was lost
bool onJob();                                            // a delivery shift or a restock run is on
Vector3 markerAt(int i);                                 // where its marker goes, also when its height isn't known
}

namespace trouble {
namespace {
enum Stage { None, Called, There, Fight, Gone };
enum Who { Locals, CraneSent, CraneDoor, ShopOffer, ShopLate };
Who g_who = Locals;
bool atYours() { return g_who <= CraneSent; }
double g_look = 0, g_wait = 0;
struct Later { int place = -1; Who who = Locals; double till = 0; } g_later;  // a shop you were on your way to, when Crane's door came in between
const char* people() { return g_who == Locals ? "Troublemakers" : g_who <= CraneDoor ? "Crane's people" : "The owner"; }
struct Him { Ped e{}; bool out = false; };
Stage g_stage = None;
int g_place = -1, g_blip = 0, g_hour = -1, g_day = -1, g_visit = 0;
double g_till = 0, g_tick = 0, g_since = 0, g_warned = 0;
Vector3 g_at{}, g_front{};
std::vector<Him> g_them;
std::vector<Ped> g_left;      // who lies there or walks off: taken away once you've gone
std::string g_caller;
bool g_making = false;
std::mt19937 g_rng{GetTickCount() ^ 0x7120u};

void say(const std::string& from, const std::string& text) {  // from one of your people it's a text message of theirs
    if (from == "Vice Living") bank::tell(from, text, "");
    else bank::tell(from, from + ": " + text, text, true);
}
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
void mark(const Vector3& at) {
    if (!engine::blips::available() || g_who == CraneDoor) return;  // (Crane's places have a marker of their own)
    const engine::Vec3 v{at.x, at.y, at.z};
    if (g_blip && engine::blips::exists(g_blip)) { engine::blips::moveTo(g_blip, v); return; }
    g_blip = engine::blips::addAt(v, util::joaat("blip_style_objective"));
    engine::blips::setPriority(g_blip, 10);
    labels::nameBlip(g_blip, "trouble", (atYours() ? "Trouble at " : "A word with ") + biz::placeName(g_place));  // (named, it's also known after the mod is loaded again)
}
void unmark() { if (g_blip) engine::blips::remove(g_blip); g_blip = 0; }
void letThemGo() {
    for (Him& h : g_them) if (game::exists(h.e)) {
        if (!engine::ped::isDown(H(h.e))) engine::ped::clearTasks(H(h.e), false), TASK::TASK_WANDER_STANDARD(h.e, 0.f, 0);
        g_left.push_back(h.e);
    }
    g_them.clear();
}
void callOff(const char* why, bool tell) {  // nobody wins, nothing lost: a mission began, a save was loaded, the place was sold
    util::log("trouble: called off (%s)", why);
    if (tell && atYours()) say("Vice Living", "It has calmed down at " + biz::placeName(g_place) + " by itself.");
    unmark(), letThemGo(), g_stage = Gone, g_place = -1, ++g_visit;
    phone::touch();
}
void over(bool saved, const char* why) {
    util::log("trouble: over at %s: %s (%s)", biz::placeName(g_place).c_str(), saved ? "dealt with" : "they got away with it", why);
    if (!atYours()) {
        const int place = g_place;
        const Who was = g_who;
        unmark(), letThemGo(), g_stage = Gone, g_place = -1, ++g_visit;
        if (was == CraneDoor) { if (saved) standing::did(biz::placeArea(place), "crane"); career::doorOver(place, saved); }
        else crime::shopOver(place, saved, was == ShopLate);
        return phone::touch();
    }
    const std::string name = biz::placeName(g_place), who = g_caller.empty() ? "Vice Living" : g_caller;
    const int64_t lost = biz::troubleOver(g_place, saved);
    if (saved) say(who, g_caller.empty() ? "It's quiet again at " + name + ". People noticed: its rating went up." : "That's the last we'll see of them. Thank you, boss! (" + name + ": rating up)");
    else say(who, "They're gone, and so is " + homes::moneyText(lost) + " of today's takings at " + name + ".");
    unmark(), letThemGo(), g_stage = Gone, g_place = -1, ++g_visit;
    phone::touch();
}
bool begin(int i, const Vector3& at, Who whose = Locals) {
    g_who = whose;
    const Vector3 me = game::coords(game::me());
    if (const std::string who = biz::guardedNow(i); !who.empty()) {
        util::log("trouble: %s dealt with it at %s", who.c_str(), biz::placeName(i).c_str());
        say(who, (whose == CraneSent ? "Crane's people were making trouble at " : "Some guys were making trouble at ") + biz::placeName(i) + ". They won't be back.");
        biz::troubleOver(i, true);
        return true;
    }
    g_place = i, g_at = at, g_stage = Called, g_since = util::now(), g_warned = 0, ++g_visit;
    const double secs = std::clamp(double(flat(at, me)) / 9.0 + 120.0, 240.0, 600.0);
    g_till = g_since + secs;
    g_caller = biz::anybodyAt(i);
    mark(at);
    const std::string name = biz::placeName(i), mins = util::fmt("%d minutes", int(secs / 60));
    say(g_caller.empty() ? "Vice Living" : g_caller, g_caller.empty() ? (whose == CraneSent ? "Crane's people are making trouble at " : "Somebody is making trouble at ") + name + ". You have " + mins + " to get there: it's marked on the map."
                                                                              : (whose == CraneSent ? "Boss, Crane's people are making trouble here at " : "Boss, there are guys making trouble here at ") + name + "! Can you get here in " + mins + "?");
    util::log("trouble: at %s, %.0f m away, %.0f s", name.c_str(), flat(at, me), secs);
    phone::touch();
    return true;
}
// Somebody else's door (v1.24): they're there once you're near, and nothing is lost when you leave again.
void visitDoor(int i, Who whose, double secs) {
    g_who = whose, g_place = i, g_at = biz::markerAt(i), g_stage = Called, g_since = util::now(), g_warned = g_since, g_till = g_since + secs, ++g_visit, g_caller.clear();
    mark(g_at);
    util::log("trouble: %s at %s", people(), biz::placeName(i).c_str());
    phone::touch();
}
void bringThem() {
    jobs::post("trouble", [visit = g_visit, place = g_place, held = parts::held(g_making)] {
        Vector3 f;
        if (visit != g_visit) return;
        if (!biz::frontSpot(biz::placeAt(place), &f)) {
            if (!atYours()) {
                g_wait = util::now() + 60;
                if (g_who >= ShopOffer) util::notify("Nobody comes out at %s: try another shop", biz::placeName(place).c_str());
                return callOff("no room in front", false);
            }
            f = game::vec(g_at.x, g_at.y, g_at.z);
        }
        g_front = f;
        static const char* const looks[] = {"a_m_y_aa_localnightlife_casual_mixed_mid_00", "a_m_y_aa_genpop_casual_mixed_mid_00", "a_m_y_aa_nightlife_casual_mixed_mid_00"};
        const int n = g_who == CraneDoor ? 3 : g_who >= ShopOffer ? 1 : 2, first = int(g_rng() % 3);
        for (int k = 0; k < n && visit == g_visit; ++k) {
            const uint64_t key = util::modelKey(looks[(first + k) % 3]);
            Ped e{};
            std::string why = "their model didn't load";
            const float x = f.x + (n == 1 ? 0.f : k == 2 ? 0.f : k ? 0.9f : -0.9f), y = f.y + (k == 2 ? 1.1f : 0.f), way = k == 2 ? 3.1416f : k ? 1.5708f : -1.5708f;  // face to face
            if (!game::loadModel(key, 6000) || !config::person(key, game::vec(x, y, f.z + 0.05f), way, &e, &why)) { util::log("trouble: one didn't come: %s", why.c_str()); continue; }
            if (visit != g_visit) { game::deleteEntity(e); return; }
            engine::entity::keep(H(e)), engine::ped::ignoreEvents(H(e));
            ENTITY::SET_ENTITY_VISIBLE(e, TRUE);  // the game makes them hidden
            parts::made(e.a, e.b, key);
            WAIT(0);
            if (visit != g_visit) { game::deleteEntity(e); return; }
            TASK::TASK_START_SCENARIO_IN_PLACE_HASH(e, k ? 0x27800188u : 0x240964F6u, -1, TRUE, 0, -1.0f, FALSE);  // Wait, Arms Crossed
            g_them.push_back({e, false});
        }
        util::log("trouble: %zu of them at %.1f %.1f %.1f", g_them.size(), f.x, f.y, f.z);
        if (visit != g_visit) return;
        if (g_them.empty()) { g_wait = util::now() + 60; return callOff("nobody could be made", true); }
        g_stage = There, mark(f);
    });
}
void fight(const char* why) {
    if (g_stage != There) return;
    g_stage = Fight, g_since = util::now();
    util::log("trouble: a fight (%s)", why);
    for (Him& h : g_them) if (game::exists(h.e)) engine::ped::clearTasks(H(h.e), true), engine::ped::fight(H(h.e), H(game::me()));
}
void walkOff() {
    g_stage = Fight, g_since = util::now();
    const Vector3 me = game::coords(game::me());
    for (Him& h : g_them) {
        if (!game::exists(h.e)) continue;
        const Vector3 c = game::coords(h.e);
        const float d = std::max(0.5f, flat(c, me));
        h.out = true;
        engine::ped::clearTasks(H(h.e), false);
        TASK::TASK_GO_TO_COORD_ANY_MEANS(h.e, game::vec(c.x + (c.x - me.x) / d * 60.f, c.y + (c.y - me.y) / d * 60.f, c.z), 1.4f, Entity{}, FALSE, 0, -1.f);
    }
}
}  // namespace

bool isThem(const Entity& e) {
    for (const Him& h : g_them) if (h.e.a == e.a && h.e.b == e.b) return true;
    for (const Ped& p : g_left) if (p.a == e.a && p.b == e.b) return true;
    return false;
}
static bool g_labHit = false;  // (tests: as if you had hit them)
std::string hereId() { return g_stage == None || g_stage == Gone || g_place < 0 ? std::string() : std::to_string(g_place); }
int placeNow() { return g_stage == None || g_stage == Gone || !atYours() ? -1 : g_place; }
int shopNow() { return g_later.place >= 0 ? g_later.place : g_stage == None || g_stage == Gone || g_who < ShopOffer ? -1 : g_place; }
bool visitShop(int i, bool late) {  // crime.cpp: you're going there for a word with the owner
    if ((g_stage == Called || g_stage == There) && !atYours() && !g_making) callOff("another shop", false);  // changed your mind, on the way or at the door
    if (g_stage != None && g_stage != Gone) return false;
    g_later = Later{};
    visitDoor(i, late ? ShopLate : ShopOffer, 20 * 60);
    return true;
}
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap) {
    if (g_stage != There) return false;
    for (const Him& h : g_them) {
        if (!game::exists(h.e) || game::dist(game::coords(h.e), me) > 2.6f) continue;
        *at = game::coords(h.e), *label = std::string(people()) + " at " + biz::placeName(g_place);
        *tap = g_who == ShopOffer ? "Offer protection" : g_who == ShopLate ? "Ask for your money" : "Tell them to leave";
        return true;
    }
    return false;
}
void tellThem() {  // E: they go, or they don't. A gun in your hand and good security help
    if (g_stage != There) return;
    const uint32_t held = engine::weapon::held(H(game::me()));
    static const int kBase[] = {45, 35, 20, 60, 40};
    const int chance = std::min(90, kBase[g_who] + (atYours() ? 8 * biz::guardSkill(g_place) : 0) + (engine::weapon::isGun(held) ? 35 : 0));
    if (int(g_rng() % 100) < chance) {
        util::notify("%s", g_who == ShopOffer ? "\"Fine. You'll have it every night. Just keep it quiet.\"" : g_who == ShopLate ? "\"It's all here, count it. It won't happen again.\"" : "\"All right, all right. We're going.\"");
        util::log("trouble: they go (%d%%)", chance), walkOff();
        if (g_who >= ShopOffer) over(true, "they pay");
    } else util::notify("%s", g_who == ShopOffer ? "\"Protection? From who? From you?\"" : g_who == ShopLate ? "\"We're not paying you another cent!\"" : "\"Who's going to make us? You?\""), fight("they won't go");
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    const Ped me = game::me();
    static bool loaded = false;  // a save was loaded: whoever was there is gone
    if (!parts::settled()) { loaded = true; return; }
    if (loaded) { loaded = false, g_later = Later{}; if (g_stage != None && g_stage != Gone) return callOff("a save was loaded", false); }
    if (!game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const Vector3 at = game::coords(me);
    for (size_t i = 0; i < g_left.size();) {
        if (game::exists(g_left[i]) && game::dist(game::coords(g_left[i]), at) < 45.f) { ++i; continue; }
        if (game::exists(g_left[i])) game::deleteEntity(g_left[i]);
        g_left.erase(g_left.begin() + long(i));
    }
    if (g_stage == None || g_stage == Gone) {
        if (g_later.place >= 0 && (now > g_later.till || biz::troubleMine(g_later.place))) g_later = Later{};
        if (now >= g_look && now >= g_wait) {  // Crane's people (v1.24): at his own doors when you come by, or on their way to yours
            g_look = now + 2;
            const bool free = !biz::onJob() && !story::on() && PLAYER::GET_PLAYER_WANTED_LEVEL(me) == 0 && !ENTITY::IS_ENTITY_DEAD(me) && homes::homeHereId().empty();
            const bool crane = free && career::around();
            if (crane) for (int i : career::doors()) if (flat(biz::placeAt(i), at) < 70.f) return visitDoor(i, CraneDoor, 1e9);
            if (free && g_later.place >= 0) {  // the shop you were on your way to
                const Later l = std::exchange(g_later, Later{});
                return visitDoor(l.place, l.who, l.till - now);
            }
            if (crane) {
                if (biz::troubleOn() && career::sends(now)) {
                    std::vector<std::pair<int, Vector3>> can;
                    for (int i = 0; i < biz::placeCount(); ++i) {
                        Vector3 p;
                        if (biz::troubleCan(i, &p) && flat(p, at) > 150.f && flat(p, at) < 6000.f) can.push_back({i, p});
                    }
                    if (!can.empty()) {
                        const auto& c = can[g_rng() % can.size()];
                        career::sent(), begin(c.first, c.second, CraneSent);
                        return;
                    }
                }
            }
        }
        const int hour = CLOCK::GET_CLOCK_HOURS(), day = CLOCK::GET_CLOCK_DAY_OF_MONTH();
        if (hour == g_hour) return;
        const bool first = g_hour < 0;
        g_hour = hour;
        if (first || day == g_day || int(g_rng() % 100) >= 3) return;
        if (!biz::troubleOn() || story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || ENTITY::IS_ENTITY_DEAD(me) || !homes::homeHereId().empty()) return;
        std::vector<std::pair<int, Vector3>> can;
        for (int i = 0; i < biz::placeCount(); ++i) {
            Vector3 p;
            if (biz::troubleCan(i, &p) && flat(p, at) > 150.f && flat(p, at) < 2500.f) can.push_back({i, p});
        }
        if (can.empty()) return;
        g_day = day;
        const auto& c = can[g_rng() % can.size()];
        if (const std::string a = biz::placeArea(c.first); int(g_rng() % 100) < standing::quieter(a)) return util::log("trouble: nobody dares at %s (%s, %d%%)", biz::placeName(c.first).c_str(), a.c_str(), standing::quieter(a));
        begin(c.first, c.second);
        return;
    }
    if (g_blip && !engine::blips::exists(g_blip)) g_blip = 0, mark(g_stage == Called ? g_at : g_front);
    if (atYours() ? !biz::troubleMine(g_place) : biz::troubleMine(g_place)) return callOff("it isn't theirs any more", false);
    if (story::on()) return callOff("a mission", true);
    if (ENTITY::IS_ENTITY_DEAD(me)) return atYours() ? over(false, "you went down") : callOff("you went down", false);
    if (g_who == CraneDoor && g_stage != Fight && !g_making && g_later.place >= 0 && flat(at, biz::placeAt(g_later.place)) < 75.f) {  // at the shop itself by now: that first
        const Later l = std::exchange(g_later, Later{});
        callOff("the shop first", false);
        return visitDoor(l.place, l.who, l.till - now);
    }
    if (g_stage == Called) {
        if (now > g_till) return atYours() ? over(false, "too late") : callOff("too late", false);
        if (g_who == CraneDoor && flat(at, g_at) > 160.f) return callOff("you left", false);
        if (g_warned == 0 && g_till - now < 60) g_warned = now, util::notify("A minute left to get to %s", biz::placeName(g_place).c_str());
        if (g_who >= ShopOffer && !g_making && now >= g_look && flat(at, g_at) > 90.f) {  // past one of Crane's doors on the way: his people are there, and the shop waits
            g_look = now + 2;
            for (int i : career::doors())
                if (flat(biz::placeAt(i), at) < 70.f) {
                    const Later l{g_place, g_who, g_till};
                    callOff("one of Crane's doors first", false), g_later = l;
                    return visitDoor(i, CraneDoor, 1e9);
                }
        }
        if (!g_making && g_them.empty() && flat(at, g_at) < 75.f) bringThem();
        return;
    }
    // they're there
    if (flat(at, g_front) > 160.f) return atYours() ? over(false, "you left") : callOff("you left", false);
    if (g_stage == There) {
        if (atYours() && now > g_till + 90) return over(false, "you only watched");
        for (const Him& h : g_them)
            if (game::exists(h.e) && (engine::ped::isDown(H(h.e)) || engine::entity::damagedBy(H(h.e), H(me)))) return fight("you hit one of them");
        return;
    }
    if (g_who >= ShopOffer) {  // a shop owner who said no: a few blows change that, a body pays nobody
        for (Him& h : g_them) {
            if (h.out || !game::exists(h.e) || ENTITY::IS_ENTITY_DEAD(h.e) || engine::ped::isDown(H(h.e))) continue;
            if (!engine::entity::damagedBy(H(h.e), H(me)) && !g_labHit) {
                if (now - g_since > 120) return over(false, "they still won't");
                return;
            }
            util::notify("\"Okay, okay! Enough! You'll get your money!\"");
            util::log("trouble: they give in"), walkOff(), g_labHit = false;
            return over(true, "they pay");
        }
        return over(false, "nobody left to pay");
    }
    bool left = false;
    for (Him& h : g_them) {
        if (!game::exists(h.e) || engine::ped::isDown(H(h.e)) || flat(game::coords(h.e), g_front) > (h.out ? 11.f : 45.f)) continue;
        left = true;
        if (h.out && engine::entity::damagedBy(H(h.e), H(me))) h.out = false, engine::ped::fight(H(h.e), H(me));  // hit while walking away: that's asking for it
    }
    if (!left) return over(true, "they're gone");
    if (now - g_since > 180) return over(true, "long enough");
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "start") {  // start N (its place in the list; biz test prints it)
        const int i = atoi(arg.c_str());
        Vector3 p;
        if (!biz::troubleCan(i, &p)) return "not there: yours, open, and visited once";
        return begin(i, p) ? "started" : "not started";
    }
    if (sub == "door") {  // door N [offer|late]: Crane's people, or a shop owner, at that place (tests)
        const int i = atoi(arg.c_str());
        if (i < 0 || i >= biz::placeCount()) return "no such place";
        visitDoor(i, arg.find("offer") != std::string::npos ? ShopOffer : arg.find("late") != std::string::npos ? ShopLate : CraneDoor, 1200);
        return "there when you come: " + biz::placeName(i);
    }
    if (sub == "win") { if (g_stage == None || g_stage == Gone) return "nothing on"; over(true, "lab"); return "won"; }
    if (sub == "no") { if (g_stage != There) return "nobody there"; fight("lab"); return "they said no"; }
    if (sub == "hit") {  // hit [HEALTH]: the first of them is hurt by you, down to that share of their health (tests)
        g_labHit = arg.empty();
        for (const Him& h : g_them) if (game::exists(h.e)) { engine::entity::setHealthBy(H(h.e), int(ENTITY::GET_ENTITY_HEALTH(h.e) * (arg.empty() ? 0.8 : atof(arg.c_str()))), H(game::me())); return "hit"; }
        return "nobody there";
    }
    if (sub == "talk") { tellThem(); return "said it"; }
    if (sub == "late") { g_till = 0; return "time's up"; }
    static const char* const kStage[] = {"none", "called", "there", "fight", "gone"};
    std::string s = util::fmt("%s, place %d, %zu of them, %.0f s left", kStage[g_stage], g_place, g_them.size(), g_stage == Called ? g_till - util::now() : 0.0);
    s += util::fmt("; you %d", ENTITY::GET_ENTITY_HEALTH(game::me()));
    for (const Him& h : g_them) if (game::exists(h.e)) { s += util::fmt("; health %d gun %08X%s", ENTITY::GET_ENTITY_HEALTH(h.e), engine::weapon::held(H(h.e)), engine::ped::inCombatWith(H(h.e), H(game::me())) ? " fights" : ""); const Vector3 c = game::coords(h.e); s += util::fmt("; at %.1f %.1f %.1f%s", c.x, c.y, c.z, !ENTITY::IS_ENTITY_VISIBLE(h.e) ? " HIDDEN" : engine::ped::isDown(H(h.e)) ? " down" : ""); }
    return s;
}
}  // namespace trouble
