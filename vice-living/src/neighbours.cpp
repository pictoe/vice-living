// Vice Living - the people next door (v1.26). Now and then somebody knocks while you're at home: your neighbour, always the same one at
// each home. The first time with something to eat, to say welcome; later to borrow a little money (and to bring it back with something
// on top), with a parcel that was left with them, about last night's party, or just to say hello. E at the front door answers it.
//
// Only by day, in a home of yours with a front door the mod knows, never on missions, with the police after you or during a party.
// neighbours=0 in homes.ini turns it off. What they think of you is kept in neighbours.ini.
#include "market.h"
#include "standing.h"
#include "config.h"
#include "worlds.h"
#include "kerosene.h"
#include "engine.h"
#include "parts.h"
#include "story.h"
#include "clips.h"
#include "doors.h"
#include "owed.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace homes {  // homes.cpp
std::string visitHome();                                               // the home you're in, when somebody could knock there
bool visitFree();                                                      // and you aren't in the middle of something
bool visitsOn();
bool doorstep(const std::string& id, Vector3* step, Vector3* sill, float* heading);  // worker fiber: where they stand, the door, the way they look
std::string parcel(const std::string& id);                             // worker fiber: a small piece of furniture into its storage; its name
std::string cantAfford(int64_t price);
bool payFor(int64_t price, std::string* how);
}
namespace needs { std::string used(const std::string& kind, bool held); void fun(int by); }
namespace skills { void did(const std::string& kind); }
namespace party { bool on(); std::string endingId(); }
namespace economy { int dateNumber(); }

namespace neighbours {
namespace {
enum Stage { None, Coming, Knocking, Talking, Going };
enum Why { Welcome, Borrow, PayBack, Noise, Parcel, Hello };
const char* const kWhy[] = {"welcome", "borrow", "payback", "noise", "parcel", "hello"};
struct Face { const char* look; const char* name; };
const Face kFaces[] = {
    {"a_f_y_aa_genpop_casual_mixed_mid_00", "Denise"}, {"a_m_y_aa_genpop_casual_mixed_mid_00", "Marcus"}, {"a_f_y_kl_genpop_casual_mixed_mid_00", "Tori"},
    {"a_m_y_aa_hiphop_casual_mixed_mid_00", "Andre"},   {"a_f_y_aa_hiphop_casual_mixed_mid_00", "Kayla"},  {"a_m_y_aa_localnightlife_casual_mixed_mid_00", "Reggie"},
    {"a_f_y_aa_localnightlife_casual_mixed_mid_00", "Simone"}};
constexpr const char* kKnock = "gameplay@interaction_prop@ambient@door_knocking@rh@var_01";
constexpr double kFirst = 75;        // seconds at home before the first visit
constexpr double kGiveUp = 50;       // seconds they wait at the door
constexpr double kPatience = 60;     // and for an answer once you've opened

util::Ini g_ini;
bool g_read = false;
Stage g_stage = None;
Why g_why = Hello;
std::string g_id;
Ped g_e{};
Vector3 g_step{}, g_sill{};
uint64_t g_door = 0;
double g_tick = 0, g_since = 0, g_knock = 0, g_again = 0, g_home = 0, g_roll = 0, g_not = 0;
std::string g_homeId, g_guest;  // g_guest: the home whose neighbour is at the party
int g_knocks = 0, g_took = 0, g_visit = 0;  // g_took: knocks whose animation was seen playing
bool g_making = false;
std::mt19937 g_rng{GetTickCount() ^ 0x6e65u};

std::wstring file() { return worlds::dir() + L"neighbours.ini"; }
void load() { if (!g_read) g_read = true, g_ini.load(file()); }
void save() { g_ini.save(file(), "# Vice Living: the people next door, and what they think of you\n"); }
Owed g_owed{g_ini, save};
int get(const char* what, const std::string& id, int def = 0) { load(); return g_ini.geti(std::string(what) + "." + id, def); }
void set(const char* what, const std::string& id, int to) { load(); g_ini.set(std::string(what) + "." + id, std::to_string(to)); }
void like(int by) { set("like", g_id, std::clamp(get("like", g_id) + by, -5, 10)); }
const Face& face(const std::string& id) { return kFaces[util::joaat(id.c_str()) % std::size(kFaces)]; }
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
void say(const std::string& text) { util::notify("%s: \"%s\"", face(g_id).name, text.c_str()); }

void leave(Entity e) { ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&e)); }  // the street's again
void shut() { if (g_door) doors::setOpen(g_door, 0.f); g_door = 0; }
void go(const char* why, float speed = 1.0f) {  // they turn round and leave
    util::log("neighbours: %s leaves %s (%s)", face(g_id).name, g_id.c_str(), why);
    if (game::exists(g_e)) {
        clips::stop(g_e, kKnock, "base");
        TASK::CLEAR_PED_TASKS(g_e, TRUE, FALSE);
        const float dx = g_step.x - g_sill.x, dy = g_step.y - g_sill.y, n = std::max(0.1f, std::hypot(dx, dy));
        TASK::TASK_GO_TO_COORD_ANY_MEANS(g_e, game::vec(g_step.x + dx / n * 25.f, g_step.y + dy / n * 25.f, g_step.z), speed, Entity{}, FALSE, 0, -1.f);
    }
    g_stage = Going, g_since = util::now(), ++g_visit;
}
void gone() {
    if (game::exists(g_e)) game::deleteEntity(g_e);
    shut();
    g_e = Ped{}, g_stage = None, g_id.clear(), ++g_visit;
    jobs::post("knocking put away", [] { if (g_stage == None) clips::drop(kKnock); });
}
void come(const std::string& id, Why why) {
    g_id = id, g_why = why, g_stage = Coming, g_since = util::now(), g_knocks = g_took = 0, ++g_visit;
    const bool sent = jobs::post("a visitor", [id, why, visit = g_visit, held = parts::held(g_making)] {
        Vector3 step, sill;
        float hd = 0;
        if (visit != g_visit) return;
        const auto no = [&](const char* what) { util::log("neighbours: nobody comes to %s: %s", id.c_str(), what); g_not = util::now() + 1200; if (visit == g_visit) g_stage = None, g_id.clear(); };
        if (!homes::doorstep(id, &step, &sill, &hd)) return no("no room at its door");
        const Face& f = face(id);
        const uint64_t key = util::modelKey(f.look);
        Ped e{};
        std::string what = "their model didn't load";
        if (!game::loadModel(key, 6000) || !config::person(key, step, hd, &e, &what)) return no(what.c_str());
        engine::entity::keep(H(e)), engine::ped::ignoreEvents(H(e));
        ENTITY::SET_ENTITY_VISIBLE(e, TRUE);  // the game makes them hidden
        parts::made(e.a, e.b, key);
        clips::load(kKnock, 3000);
        if (visit != g_visit) { game::deleteEntity(e); return; }
        g_e = e, g_step = step, g_sill = sill;
        doors::Door d;
        g_door = doors::ownDoor(sill, 1.6f, &d) ? d.id : 0;
        g_stage = Knocking, g_since = util::now(), g_knock = g_since + 0.8;  // (somebody only just made still gets their first task from the game)
        util::log("neighbours: %s at the door of %s (%s), %.1f %.1f %.1f, door %016llX", f.name, id.c_str(), kWhy[why], step.x, step.y, step.z, (unsigned long long)g_door);
    });
    if (!sent) g_stage = None, g_id.clear();
}
int loan(const std::string& id) { return 40 + 20 * std::clamp(get("like", id), 0, 5); }
void open() {  // you're face to face
    g_stage = Talking, g_since = util::now();
    clips::stop(g_e, kKnock, "base");
    TASK::TASK_TURN_PED_TO_FACE_ENTITY(g_e, game::me(), -1, 0.f, 0.f, 0.f);
    set("day", g_id, economy::dateNumber());
    if (g_why == Welcome) say(std::string("Hi! I'm ") + face(g_id).name + " from next door. Welcome to the street! I made too much lasagna, so this one's yours.");
    else if (g_why == Borrow) say(util::fmt("Hey, bit awkward: could you lend me %s till the day after tomorrow?", homes::moneyText(loan(g_id)).c_str()));
    else if (g_why == PayBack) say("Here's what I owe you, and a little extra. You really helped me out.");
    else if (g_why == Noise) say("That party of yours! Nobody on this street slept a minute.");
    else if (g_why == Parcel) say("They left this parcel with me. It has your name on it.");
    else say("Just wanted to see how you're doing. Nice having you next door!");
    save();
}
Why pick(const std::string& id, int day) {
    if (!get("met", id)) return Welcome;
    if (get("owes", id) > 0 && (day >= get("due", id) || get("due", id) > day + 2)) return PayBack;  // (or an older save was loaded)
    if (const int d = get("party", id, -1); d >= 0 && day - d <= 1 && get("noise", id, -9) < d) return Noise;
    const int r = int(g_rng() % 100);
    if (r < 40 && get("owes", id) <= 0) return Borrow;
    if (r < 70 && get("like", id) >= 2) return Parcel;
    return Hello;
}
}  // namespace

const char* comesToo(const std::string& id, const char** name) {  // party.cpp: somebody you've met and get along with is a guest; their look
    if (!get("met", id) || get("like", id) < 2 || !homes::visitsOn()) return nullptr;
    *name = face(id).name;
    g_guest = id;
    return face(id).look;
}
void heardParty(const std::string& id) {  // party.cpp: one is over, and people came
    if (g_guest == id) set("like", id, std::min(10, get("like", id) + 1)), util::log("neighbours: %s had a good time", face(id).name);  // (nobody complains about a party they were at)
    else set("party", id, economy::dateNumber());
    g_guest.clear(), save();
}
bool knocking(const std::string& id) { return g_stage == Knocking && g_id == id; }  // the front door's prompt says so
bool talking(const std::string& id) { return g_stage == Talking && g_id == id; }
bool opened() { return g_door != 0; }  // a real door stands open for them
// You sold that home, or tenants moved in: what they still owe you comes now; sold, whoever buys it next is a stranger to them
void movedOut(const std::string& id, bool sold) {
    const int back = get("owes", id);
    if (back <= 0 && !sold) return;
    set("owes", id, 0);
    if (sold) for (const char* k : {"met", "like", "owes", "due", "day", "noise"}) g_ini.set(std::string(k) + "." + id, "");
    if (back > 0) g_owed.add(back);
    save();
    if (back > 0) g_owed.pay("a neighbour pays back", back, [back, who = std::string(face(id).name)](const std::string& where) { util::notify("%s from next door paid back the %s, %s", who.c_str(), homes::moneyText(back).c_str(), where.c_str()); });
}
void answer() {  // E at the door: it opens
    if (g_stage != Knocking) return;
    if (g_door) doors::setOpen(g_door, 1.f);
    open();
}
bool about() { return g_stage != None; }  // market.cpp: one visit at a time
bool isThem(const Entity& e) { return (g_e.a && g_e.a == e.a && g_e.b == e.b) || market::isThem(e); }  // (v1.31) and who comes to see a home that's for sale
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold) {
    if (g_stage != Talking || !game::exists(g_e)) return false;
    *at = game::coords(g_e);
    if (game::dist(*at, me) > 3.6f) return false;
    *label = std::string(face(g_id).name) + " from next door";
    *tap = g_why == Welcome ? "Say thank you" : g_why == Borrow ? "Lend them " + homes::moneyText(loan(g_id)) : g_why == PayBack ? "Take the money" : g_why == Noise ? "Say sorry" : g_why == Parcel ? "Take the parcel" : "Have a chat";
    *hold = g_why == Borrow ? "Not today" : g_why == Noise ? "Close the door on them" : "";
    return true;
}
void use(bool hold) {
    if (g_stage != Talking) return;
    const std::string id = g_id;
    if (g_why == Welcome) {
        set("met", id, 1), like(2);
        util::notify("Lasagna from %s%s", face(id).name, needs::used("stove", false).c_str());
    } else if (g_why == Borrow) {
        if (hold) like(-1), say("All right. Forget I asked.");
        else {
            const int much = loan(id);
            if (const std::string no = homes::cantAfford(much); !no.empty()) return util::notify("%s", no.c_str());
            if (!jobs::post("a loan to a neighbour", [id, much] {
                    std::string how;
                    if (!homes::payFor(much, &how)) return util::notify("%s", how.c_str());
                    set("owes", id, much), set("due", id, economy::dateNumber() + 2), set("like", id, std::min(10, get("like", id) + 1)), save();
                    util::notify("%s lent to %s (%s)", homes::moneyText(much).c_str(), face(id).name, how.c_str());
                })) return util::notify("Busy just now: try again in a moment");
        }
    } else if (g_why == PayBack) {
        const int back = get("owes", id) * 6 / 5;
        set("owes", id, 0), like(1), g_owed.add(back), save();
        g_owed.pay("a neighbour pays back", back, [id, back](const std::string& where) { util::notify("%s back from %s%s%s", homes::moneyText(back).c_str(), face(id).name, where.empty() ? "" : " ", where.c_str()); });
    } else if (g_why == Noise) {
        set("noise", id, get("party", id, -1)), like(hold ? -2 : 0);
        if (!hold) say("Well, thanks for saying so. Invite me next time!");
    } else if (g_why == Parcel) {
        like(1);
        jobs::post("a parcel", [id] {
            const std::string what = homes::parcel(id);
            util::notify(what.empty() ? "The parcel was empty" : "In the parcel: %s. It's in storage: open Rearrange House on the phone to place it", what.c_str());
        });
    } else like(1), needs::fun(10), say("Good talk. See you around!");
    save();
    if (!hold) skills::did("chat"), standing::didHere("chat");
    go(hold ? "sent away" : "a good word");
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    const Ped me = game::me();
    if (!parts::settled() || !game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) { if (g_stage != None && !g_making) gone(); return; }
    static double owed = 0;
    if (now >= owed) owed = now + 20, load(), g_owed.look();
    const std::string id = homes::visitHome();
    if (id != g_homeId) g_homeId = id, g_home = now, g_roll = now + kFirst;
    if (g_stage == None) {
        if (id.empty() || now < g_roll || now < g_not || g_making) return;
        g_roll = now + 60;
        const int hour = CLOCK::GET_CLOCK_HOURS(), day = economy::dateNumber();
        const bool due = get("owes", id) > 0 && day >= get("due", id);  // they come to pay you back, visits or not
        if ((!homes::visitsOn() && !due) || day < 0 || hour < 9 || hour >= 21 || !homes::visitFree() || market::busy() || story::on() || party::on() || !party::endingId().empty() || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || ENTITY::IS_ENTITY_DEAD(me)) return;
        const bool met = get("met", id) != 0;
        const int last = get("day", id, -9);  // (later than today: an older save was loaded)
        if (last == day || (met && !due && int(g_rng() % 100) >= 12)) return;  // at most once a day, and once you've met not every day
        return come(id, pick(id, day));
    }
    if (g_stage == Coming) {
        if (!g_making && now - g_since > 5) util::log("neighbours: whoever was on the way got lost"), gone();
        return;
    }
    if (!game::exists(g_e)) return gone();
    const Vector3 at = game::coords(me), him = game::coords(g_e);
    if (g_stage != Going && (engine::ped::isDown(H(g_e)) || engine::entity::damagedBy(H(g_e), H(me)))) {
        like(-5), set("met", g_id, 1), save();
        util::log("neighbours: that's no way to treat %s", face(g_id).name);
        if (!engine::ped::isDown(H(g_e))) return go("hurt", 3.0f);  // off they run
        shut(), leave(g_e);
        g_e = Ped{}, g_stage = None, g_id.clear(), ++g_visit;
        return;
    }
    if (g_stage != Going && (story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0 || flat(at, g_step) > 40.f)) return go("you're busy or away");
    if (g_stage == Knocking) {
        if (flat(at, him) < 2.4f && std::fabs(at.z - him.z) < 1.5f && homes::visitHome().empty()) return open();  // you came out to them
        if (now - g_since > kGiveUp) { util::notify("Whoever was at the door has gone again"); set("day", g_id, economy::dateNumber()), save(); return go("nobody answered"); }
        if (g_again && now >= g_again) {  // it didn't take: once more
            g_again = 0;
            if (clips::playing(g_e, kKnock, "base")) ++g_took;
            else util::log("neighbours: the knock didn't take, again"), clips::load(kKnock, 0), clips::play(g_e, kKnock, "base");
        }
        if (now >= g_knock) {
            g_knock = now + 8, ++g_knocks;
            clips::play(g_e, kKnock, "base"), g_again = now + 0.5;
            if (g_knocks == 1) util::notify("Someone's knocking at the front door");
        }
        return;
    }
    if (g_stage == Talking) {
        if (now - g_since > kPatience) return go("no answer");
        return;
    }
    if (flat(at, g_step) < 6.f && now - g_since < 4) return;
    if (g_door && now - g_since > 3) shut();
    if (now - g_since > 25 || flat(him, g_step) > 22.f || (now - g_since > 6 && !homes::visitHome().empty() && !ENTITY::IS_ENTITY_ON_SCREEN(g_e))) gone();
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "come") {  // come [welcome|borrow|payback|noise|parcel|hello]
        const std::string id = homes::visitHome();
        if (id.empty()) return "not in a home somebody can knock at";
        if (g_stage != None) return "somebody's here already";
        int w = -1;
        for (int i = 0; i < int(std::size(kWhy)); ++i) if (arg == kWhy[i]) w = i;
        g_not = 0;
        come(id, w >= 0 ? Why(w) : pick(id, economy::dateNumber()));
        return "on their way";
    }
    if (sub == "answer") { answer(); return "opened"; }
    if (sub == "use") { use(arg == "hold"); return "said it"; }
    if (sub == "go") { if (g_stage == Knocking || g_stage == Talking) go("lab"); return "going"; }
    if (sub == "like") { set("like", homes::visitHome(), atoi(arg.c_str())), save(); return "so be it"; }
    if (sub == "due") { const std::string id = homes::visitHome(); set("due", id, 0), save(); return "their loan is due"; }
    if (sub == "forget") { const std::string id = homes::visitHome(); for (const char* k : {"met", "like", "owes", "due", "day", "noise"}) set(k, id, k[0] == 'd' && k[1] == 'a' ? -9 : 0); save(); return "strangers again"; }
    static const char* const kStage[] = {"nobody", "on their way", "knocking", "talking", "going"};
    const std::string id = g_id.empty() ? homes::visitHome() : g_id;
    std::string s = std::string(kStage[g_stage]) + (id.empty() ? "" : util::fmt(" at %s: %s, met %d, like %d, owes %d", id.c_str(), face(id).name, get("met", id), get("like", id), get("owes", id)));
    if (game::exists(g_e)) { const Vector3 p = game::coords(g_e); s += util::fmt("; at %.2f %.2f %.2f, step %.2f %.2f %.2f, clip %d, knocked %d", p.x, p.y, p.z, g_step.x, g_step.y, g_step.z, clips::playing(g_e, kKnock, "base") ? 1 : 0, g_took); }
    return s;
}
}  // namespace neighbours
