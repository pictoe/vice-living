// Vice Living - a home of yours on the open market (v1.31): see market.h. Selling at once brings what it always did (homes.cpp, sellsFor()); this way takes
// a few days and brings more: up to nearly what the home costs on that day, and three quarters of what its furniture cost.
//   ask      a low price (somebody every day or so), a fair one, or a high one (now and then somebody, and they know it's a lot)
//   a buyer  one at a time: who they are, what matters to them, what they'd pay. Yes, no, or ask for more once: they may say no to that and go
//   showing  be at home while they wait, and they knock. Let them in and walk them through the rooms: each new one makes them like the place more or less.
//            What they want to see decides it: room, furniture, a tidy place, a good street. Their last word comes at the end, and it can't be less than before
// Never more than worth(): that stays below what the same home costs, for somebody the area likes too. Selling and buying back makes no money.
//
// market.ini: ask.<home> (1 low, 2 fair, 3 high), day.<home> (since when), and the buyer: who.<home> (a number: everything about them follows from it),
// offer.<home>, till.<home> (the last day it stands), seen.<home>, more.<home> (you've asked for more).
#include "market.h"
#include "clips.h"
#include "config.h"
#include "doors.h"
#include "engine.h"
#include "parts.h"
#include "standing.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace economy { int chance(int n); int dateNumber(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace skills { void did(const std::string& kind); int worth(const char* key); }
namespace party { bool on(); std::string endingId(); }
namespace tenants { void stranger(int seed, std::string* name, std::string* job, bool* she); }
namespace neighbours { bool about(); }
namespace homes {
std::string moneyText(int64_t v);
bool marketable(const std::string& id, std::string* name, std::string* area);    // yours, and nothing stands in the way of selling it
int64_t marketWorth(const std::string& id, int64_t* quick);                      // the most somebody pays, and what selling at once brings
bool sellAt(const std::string& id, int64_t price);
std::string visitHome(); bool visitFree(); bool canVisit(const std::string& id);
bool doorstep(const std::string& id, Vector3* step, Vector3* sill, float* heading);
int roomLook(const Vector3& at, int* mess);                                      // your own things within a few metres, on this floor; sets of mess showing
int roomsIn(const std::string& id);
}

namespace market {
namespace {
enum Stage { None, Coming, Knocking, Touring, Deciding, Going };
enum Want { Space, Style, Tidy, Street, kWants };
const char* const kWant[kWants] = {"Plenty of room", "Nice furniture", "A clean, tidy place", "A good street"};
struct Look { const char* model; bool she; };
const Look kLooks[] = {{"a_f_y_aa_genpop_casual_mixed_mid_00", true}, {"a_m_y_aa_genpop_casual_mixed_mid_00", false}, {"a_f_y_kl_genpop_casual_mixed_mid_00", true}, {"a_m_y_aa_localnightlife_casual_mixed_mid_00", false},
                       {"a_f_y_aa_localnightlife_casual_mixed_mid_00", true}, {"a_m_y_aa_hiphop_casual_mixed_mid_00", false}};
constexpr const char* kKnock = "gameplay@interaction_prop@ambient@door_knocking@rh@var_01";
constexpr int kAsk[4] = {0, 55, 100, 128};      // percent of the way from the quick price to its worth (high: beyond it, they bargain it down)
constexpr int kComes[4] = {0, 20, 10, 5};       // percent, each hour from 10 AM to 7 PM, that somebody writes
constexpr double kFirst = 14, kGiveUp = 60, kPatience = 75, kTour = 300;  // seconds: at home before they knock, at the door, for an answer, the longest showing
constexpr int kEnough = 6;                      // rooms: then they've seen enough

util::Ini g_ini;
bool g_read = false;
void load() { if (!g_read) g_read = true, g_ini.load(worlds::dir() + L"market.ini"); }
void save() { g_ini.save(worlds::dir() + L"market.ini", "Vice Living: homes of yours that are for sale, and who wants them"); }
int get(const char* k, const std::string& id, int def = 0) { load(); return g_ini.geti(std::string(k) + "." + id, def); }
int64_t big(const char* k, const std::string& id) { load(); return _atoi64(g_ini.get(std::string(k) + "." + id, "0").c_str()); }
void set(const char* k, const std::string& id, int64_t v) { load(); g_ini.set(std::string(k) + "." + id, v ? std::to_string(v) : ""); }
void noBuyer(const std::string& id) { for (const char* k : {"who", "offer", "till", "seen", "more"}) set(k, id, 0); }

struct Buyer { std::string name, first, job; bool she = false; int want = 0, look = 0; };
Buyer buyer(int seed) {
    Buyer b;
    tenants::stranger(seed, &b.name, &b.job, &b.she);
    b.first = b.name.substr(0, b.name.find(' ')), b.want = seed / 7 % kWants;
    std::vector<int> fit;
    for (int i = 0; i < int(std::size(kLooks)); ++i) if (kLooks[i].she == b.she) fit.push_back(i);
    b.look = fit[size_t(seed / 31) % fit.size()];
    return b;
}
int64_t hundred(int64_t v) { return v / 100 * 100; }
int64_t askAt(const std::string& id, int k) {
    int64_t quick = 0;
    const int64_t worth = homes::marketWorth(id, &quick);
    return hundred(quick + (worth - quick) * kAsk[std::clamp(k, 1, 3)] / 100);
}
int64_t capped(const std::string& id, int64_t v) {  // never more than it's worth today, never less than selling at once
    int64_t quick = 0;
    const int64_t worth = homes::marketWorth(id, &quick);
    return std::clamp(v, quick, std::max(quick, worth));
}
std::vector<std::string> listed() {
    load();
    std::vector<std::string> v;
    for (const auto& [k, x] : g_ini.kv) if (k.rfind("ask.", 0) == 0 && atoi(x.c_str()) > 0) v.push_back(k.substr(4));
    return v;
}
bool waiting(const std::string& id) { return get("who", id) > 0 && economy::dateNumber() <= get("till", id); }

// ---- somebody writes ----
void comes(const std::string& id, int want = -1) {
    std::string name, area;
    if (!homes::marketable(id, &name, &area)) return;
    int seed = 1 + economy::chance(0x3FFFFFF);
    for (int k = 0; k < 40 && want >= 0 && seed / 7 % kWants != want; ++k) seed = 1 + economy::chance(0x3FFFFFF);
    const int ask = std::clamp(get("ask", id), 1, 3);
    const int64_t v = capped(id, hundred(askAt(id, ask) * (86 + economy::chance(10) + standing::liked(area) / 25) / 100));
    set("who", id, seed), set("offer", id, v), set("till", id, economy::dateNumber() + 1), set("seen", id, 0), set("more", id, 0), save();
    const Buyer b = buyer(seed);
    util::log("market: %s (%s, wants %s) offers %lld for %s, asked %lld", b.name.c_str(), b.job.c_str(), kWant[b.want], (long long)v, id.c_str(), (long long)askAt(id, ask));
    bank::tell("Buyer, " + b.name, util::fmt("%s offers %s for %s", b.name.c_str(), homes::moneyText(v).c_str(), name.c_str()),
               util::fmt("I like %s. I could pay %s. Will you show me around?", name.c_str(), homes::moneyText(v).c_str()));
    phone::touch();
}

// ---- the showing ----
Stage g_stage = None;
std::string g_id, g_atHome, g_area;
Buyer g_b;
Ped g_e{};
Vector3 g_step{}, g_sill{};
uint64_t g_door = 0;
double g_tick = 0, g_since = 0, g_home = 0, g_knock = 0, g_not = 0, g_follow = 0, g_roomSince = 0, g_far = 0;
int g_visit = 0, g_mood = 50, g_hour = -1, g_knocks = 0;
struct Seen { int key = 0; Vector3 at{}; };
std::vector<Seen> g_rooms;   // what they were shown: a room of the game's, or another end of a big one (a whole open floor can be a single room to the game)
constexpr float kApart = 7.f;
bool g_making = false, g_selling = false;

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
void say(const char* text) { util::notify("%s: \"%s\"", g_b.first.c_str(), text); }
const char* any(std::initializer_list<const char*> l) { return *(l.begin() + economy::chance(int(l.size()))); }
void shut() { if (g_door) doors::setOpen(g_door, 0.f); g_door = 0; }
void to(Stage s) { g_stage = s, g_since = util::now(); }
void gone() {
    if (game::exists(g_e)) game::deleteEntity(g_e);
    shut(), ++g_visit;
    g_e = Ped{}, g_stage = None, g_id.clear(), g_rooms.clear();
    jobs::post("knocking put away", [] { if (g_stage == None) clips::drop(kKnock); });
}
void go(const char* why) {  // they thank you and leave
    util::log("market: %s leaves %s (%s)", g_b.first.c_str(), g_id.c_str(), why);
    if (game::exists(g_e)) {
        clips::stop(g_e, kKnock, "base");
        TASK::CLEAR_PED_TASKS(g_e, TRUE, FALSE);
        if (g_door) doors::setOpen(g_door, 1.f);
        const float dx = g_step.x - g_sill.x, dy = g_step.y - g_sill.y, n = std::max(0.1f, std::hypot(dx, dy));
        TASK::TASK_GO_TO_COORD_ANY_MEANS(g_e, game::vec(g_step.x + dx / n * 25.f, g_step.y + dy / n * 25.f, g_step.z), 1.0f, Entity{}, FALSE, 0, -1.f);
    }
    to(Going), ++g_visit;
}
void come(const std::string& id) {
    g_id = id, g_b = buyer(get("who", id)), g_knocks = 0, ++g_visit;
    to(Coming);
    const bool sent = jobs::post("a buyer", [id, visit = g_visit, look = g_b.look, held = parts::held(g_making)] {
        Vector3 step, sill;
        float hd = 0;
        if (visit != g_visit) return;
        const auto no = [&](const char* what) { util::log("market: nobody comes to %s: %s", id.c_str(), what); g_not = util::now() + 300; if (visit == g_visit) g_stage = None, g_id.clear(); };
        if (!homes::doorstep(id, &step, &sill, &hd)) return no("no room at its door");
        const uint64_t key = util::modelKey(kLooks[look].model);
        Ped e{};
        std::string what = "their model didn't load";
        if (!game::loadModel(key, 6000) || !config::person(key, step, hd, &e, &what)) return no(what.c_str());
        engine::entity::keep(H(e)), engine::ped::ignoreEvents(H(e));
        ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
        parts::made(e.a, e.b, key);
        clips::load(kKnock, 3000);
        if (visit != g_visit) { game::deleteEntity(e); return; }
        g_e = e, g_step = step, g_sill = sill;
        doors::Door d;
        g_door = doors::ownDoor(sill, 1.6f, &d) ? d.id : 0;
        to(Knocking), g_knock = g_since + 0.8;
        util::log("market: %s at the door of %s, door %016llX", g_b.name.c_str(), id.c_str(), (unsigned long long)g_door);
    });
    if (!sent) g_stage = None, g_id.clear();
}
void follow(double now, float speed) {
    TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(g_e, game::me(), game::vec(-0.9f, -1.0f, 0.f), speed, -1, 0.9f, TRUE, FALSE, FALSE, FALSE, FALSE);
    g_follow = now + 4;
}
// One more room: what they think of it, and a word about it.
void room(const Vector3& at) {
    int mess = 0;
    const int things = homes::roomLook(at, &mess), n = int(g_rooms.size());
    int by = 4;
    const char* text = "";
    if (mess > 0 && n > 1 && g_b.want == Tidy) by = -5, text = any({"It goes on in here.", "I see."});
    else if (mess > 0 && n == 1) {
        by = g_b.want == Tidy ? -16 : -8;
        text = any({"Did you have a party in here?", "Somebody should clean up before the next buyer comes.", "I'll try to picture it without the mess."});
    } else if (g_b.want == Tidy) by = 9, text = any({"Spotless. I like that.", "You could eat off this floor.", "You really look after it."});
    else if (g_b.want == Space) by = n > 2 ? 11 : 7, text = n > 2 ? any({"And there's more! I could get lost in here.", "So much room. My sofa fits twice."}) : any({"Good size, this one.", "I could do something with this space."});
    else if (g_b.want == Style) by = things >= 4 ? 15 : things >= 2 ? 9 : 1, text = things >= 4 ? any({"Who did this room? It's beautiful.", "Everything in here fits. Does it stay?"}) : things >= 2 ? any({"Nice pieces.", "I like that corner."}) : any({"A bit bare, isn't it?", "It needs a hand with taste."});
    else {
        const int l = standing::liked(g_area), f = standing::feared(g_area);
        by = f > l + 15 ? -4 : 6 + l / 15, text = f > l + 15 ? any({"Is it always this quiet outside? Too quiet?", "I heard things about this area."}) : any({"Nice view of the street.", "People said hello to me out there."});
    }
    if (things >= 3 && g_b.want != Style) by += 3;
    g_mood = std::clamp(g_mood + by, 0, 100);
    util::log("market: room %d, %d things, %d mess: %+d, mood %d", n, things, mess, by, g_mood);
    say(text);
}
void decide() {  // their last word: what they said before, and something on top when they like it
    const int64_t was = big("offer", g_id), v = std::max(was, capped(g_id, hundred(was * (100 + std::max(0, g_mood - 45) * 2 / 7) / 100)));
    set("offer", g_id, v), set("seen", g_id, 1), save();
    TASK::CLEAR_PED_TASKS(g_e, TRUE, FALSE), TASK::TASK_TURN_PED_TO_FACE_ENTITY(g_e, game::me(), -1, 0.f, 0.f, 0.f);
    util::log("market: %s saw %zu rooms of %s, mood %d: %lld, was %lld", g_b.first.c_str(), g_rooms.size(), g_id.c_str(), g_mood, (long long)v, (long long)was);
    util::notify(v > was ? "%s: \"I want it. %s, and that's more than I planned.\"" : "%s: \"It's all right. I'll stay with %s.\"", g_b.first.c_str(), homes::moneyText(v).c_str());
    skills::did("chat"), phone::touch(), to(Deciding);
}
std::string take(const std::string& id) {
    std::string name;
    if (!waiting(id)) return "They've bought something else";
    if (!homes::marketable(id, &name, nullptr)) return "It can't be sold just now";
    if (g_selling) return "One moment";
    const int64_t said = big("offer", id), now = capped(id, said);
    if (now < said * 99 / 100) {  // things were carried out since
        set("offer", id, now), save(), phone::touch();
        return util::fmt("There was more in it when they saw it. Now they pay %s", homes::moneyText(now).c_str());
    }
    const Buyer b = buyer(get("who", id));
    if (!jobs::post("sold to somebody", [id, now, name, b, mark = parts::held(g_selling)] {
            if (!waiting(id) || !homes::sellAt(id, now)) return;
            util::log("market: %s sold to %s for %lld", id.c_str(), b.name.c_str(), (long long)now);
            bank::tell("Buyer, " + b.name, util::fmt("%s moves into %s", b.name.c_str(), name.c_str()), any({"I've got the keys. Thank you!", "We're already carrying boxes. Thanks for everything.", "Best day of my life. Take care!"}));
        })) return "Too much is going on: try again in a moment";
    return "Selling " + name + " to " + b.first;
}
std::string more(const std::string& id) {
    if (!waiting(id)) return "They've bought something else";
    if (get("more", id)) return "You've asked once already";
    const Buyer b = buyer(get("who", id));
    std::string name, area;
    if (!homes::marketable(id, &name, &area)) return "It can't be sold just now";
    const int64_t was = big("offer", id), v = capped(id, hundred(was * (103 + economy::chance(4)) / 100));
    const int yes = 42 + standing::liked(area) / 4 + (get("seen", id) ? 15 : 0) + skills::worth("people"), r = economy::chance(100);
    set("more", id, 1);
    util::log("market: more for %s: rolled %d of %d, %lld to %lld", id.c_str(), r, yes, (long long)was, (long long)v);
    std::string s;
    if (r < yes && v > was) set("offer", id, v), s = util::fmt("All right: %s, and not a dollar more", homes::moneyText(v).c_str());
    else if (v <= was || r < yes + 35) s = util::fmt("%s is their last word", homes::moneyText(was).c_str());
    else {
        noBuyer(id), s = b.first + " has gone to look at something else";
        if (g_id == id && g_stage != None && g_stage != Going) go("you asked for too much");
    }
    save(), phone::touch();
    return s;
}
}  // namespace

bool isThem(const Entity& e) { return g_e.a && g_e.a == e.a && g_e.b == e.b; }
bool busy() { return g_stage != None && g_stage != Going; }  // neighbours.cpp: one visit at a time
bool knocking(const std::string& id) { return g_stage == Knocking && g_id == id; }
bool opened() { return g_stage >= Touring && g_door != 0; }
void forget(const std::string& id) {
    load();
    if (g_id == id && g_stage != None && g_stage != Going) go("not for sale any more");
    if (!get("ask", id) && !get("who", id)) return;
    set("ask", id, 0), set("day", id, 0), noBuyer(id), save();
}
void answer() {  // E at the door: in they come
    if (g_stage != Knocking) return;
    clips::stop(g_e, kKnock, "base");
    if (g_door) doors::setOpen(g_door, 1.f);
    homes::marketable(g_id, nullptr, &g_area);
    g_mood = 45, g_rooms.clear(), g_roomSince = g_since, g_far = 0;
    to(Touring), follow(g_since, 1.1f);
    util::log("market: showing %s to %s", g_id.c_str(), g_b.first.c_str());
    util::notify("%s: \"Hi, I'm here about the home.\" Walk them through the rooms: %s is what counts for them", g_b.name.c_str(), g_b.want == Space ? "plenty of room" : g_b.want == Style ? "nice furniture" : g_b.want == Tidy ? "a clean, tidy place" : "a good street");
}
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold) {
    if ((g_stage != Touring && g_stage != Deciding) || !game::exists(g_e)) return false;
    *at = game::coords(g_e);
    if (game::dist(*at, me) > 3.0f) return false;
    *hold = "";
    if (g_stage == Deciding) {
        *label = util::fmt("%s offers %s", g_b.first.c_str(), homes::moneyText(big("offer", g_id)).c_str()), *tap = "It's a deal", *hold = "I'll think about it";
        return true;
    }
    if (g_rooms.size() < 2) return false;
    *label = g_b.name, *tap = "That's all there is";
    return true;
}
void use(bool hold) {
    if (g_stage == Touring && !hold) return decide();
    if (g_stage != Deciding) return;
    if (hold) return say("Think about it. I'll wait till tomorrow."), go("you think about it");
    const std::string s = take(g_id);
    util::notify("%s", s.c_str());
    if (s.rfind("Selling", 0) == 0) go("sold");
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    const Ped me = game::me();
    if (!parts::settled() || !game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) { if (g_stage != None && !g_making) gone(); return; }
    load();
    const int day = economy::dateNumber(), h = CLOCK::GET_CLOCK_HOURS();
    if (day >= 0 && h != g_hour) {  // once an hour: does somebody write, has somebody waited too long?
        const bool first = g_hour < 0;
        g_hour = h;
        for (const std::string& id : first ? std::vector<std::string>() : listed()) {
            std::string name, area;
            if (!homes::marketable(id, &name, &area)) continue;
            if (const int who = get("who", id); who > 0) {
                if (day <= get("till", id) && get("till", id) <= day + 1) continue;  // (later than tomorrow: an older game was loaded)
                if (g_id == id && g_stage != None) continue;
                util::log("market: %s waited long enough for %s", buyer(who).name.c_str(), id.c_str());
                util::notify("%s has bought something else. %s is still for sale", buyer(who).name.c_str(), name.c_str());
                noBuyer(id), save(), phone::touch();
            } else if (h >= 10 && h <= 19 && !story::on() && economy::chance(100) < kComes[std::clamp(get("ask", id), 1, 3)] + standing::liked(area) / 20) comes(id);
        }
    }
    const std::string at = homes::visitHome();
    if (at != g_atHome) g_atHome = at, g_home = now;
    const bool free = homes::visitFree() && !story::on() && !party::on() && party::endingId().empty() && PLAYER::GET_PLAYER_WANTED_LEVEL(me) == 0 && !ENTITY::IS_ENTITY_DEAD(me);
    if (g_stage == None) {
        if (at.empty() || g_making || now - g_home < kFirst || now < g_not || h < 9 || h >= 21 || !free || neighbours::about() || !waiting(at) || get("seen", at)) return;
        return come(at);
    }
    if (g_stage == Coming) { if (!g_making && now - g_since > 5) gone(); return; }
    if (!game::exists(g_e)) return gone();
    const Vector3 p = game::coords(me), q = game::coords(g_e);
    if (g_stage != Going && (engine::ped::isDown(H(g_e)) || engine::entity::damagedBy(H(g_e), H(me)))) {
        util::log("market: that's no way to treat a buyer");
        util::notify("That was the last you'll hear of this buyer"), noBuyer(g_id), save(), phone::touch();
        if (!engine::ped::isDown(H(g_e))) return go("hurt");
        shut(), ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&g_e));
        g_e = Ped{}, g_stage = None, g_id.clear(), ++g_visit;
        return;
    }
    static double chased = 0;  // since when the police want you: a star for standing at your own place is taken back within seconds (homes.cpp)
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) <= 0) chased = 0;
    else if (!chased) chased = now;
    if (g_stage != Going && (story::on() || (chased && now - chased > 15) || flat(p, g_step) > 60.f)) return go("you're busy or away");
    if (g_stage == Knocking) {
        if (flat(p, q) < 2.4f && std::fabs(p.z - q.z) < 1.5f && at.empty()) return answer();  // you came out to them
        if (now - g_since > kGiveUp) { util::notify("%s has gone again. They'll try later", g_b.first.c_str()); g_not = now + 240; return go("nobody answered"); }
        if (now >= g_knock) {
            g_knock = now + 8;
            clips::play(g_e, kKnock, "base");
            if (++g_knocks == 1) util::notify("%s is at the front door to see the home", g_b.name.c_str());
        }
        return;
    }
    if (g_stage == Touring) {
        if (g_door && now - g_since > 9) shut();
        if (now - g_since > kTour) return decide();
        const float d = flat(p, q);
        const bool close = d < 7.f && std::fabs(p.z - q.z) < 2.4f;
        if (close) g_far = 0;
        else if (!g_far) g_far = now;
        else if (now - g_far > 9 && !ENTITY::IS_ENTITY_ON_SCREEN(g_e) && !at.empty()) {  // lost on the stairs: behind you again
            const float a = ENTITY::GET_ENTITY_HEADING(me) * 0.0174533f;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_e, game::vec(p.x + std::sin(a) * 1.1f, p.y - std::cos(a) * 1.1f, p.z), FALSE, FALSE, FALSE, -1.0f);
            g_far = now, g_follow = 0;
            util::log("market: %s was lost, and is behind you again", g_b.first.c_str());
        }
        if (now >= g_follow && d > 2.4f) follow(now, d > 7.f ? 2.0f : 1.1f);
        const int in = at == g_id ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0, key = in ? int(INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me)) : 0;
        bool fresh = key != 0, known = false;
        for (const Seen& o : g_rooms) fresh = fresh && (flat(o.at, p) > (key == o.key ? kApart : 2.5f) || std::fabs(o.at.z - p.z) > 2.3f), known = known || o.key == key;
        if (!fresh) g_roomSince = now;
        if (fresh && close && now - g_roomSince > (known ? 2.0 : 3.0)) {
            g_rooms.push_back({key, p}), g_roomSince = now;
            room(p);
            if (int(g_rooms.size()) >= std::clamp(homes::roomsIn(g_id), 2, kEnough)) g_since = now - kTour + 7;  // that was the last one: a moment, then their word
        }
        return;
    }
    if (g_stage == Deciding) {
        if (now - g_since > kPatience) return say("You know where to find me."), go("no answer");
        return;
    }
    if (flat(p, g_step) < 6.f && now - g_since < 4) return;
    if (g_door && (flat(q, g_step) > 2.5f || now - g_since > 20)) shut();
    if (now - g_since > 45 || flat(q, g_step) > 22.f || (now - g_since > 12 && !ENTITY::IS_ENTITY_ON_SCREEN(g_e))) gone();
}

std::string json(const std::string& id) {
    if (!homes::marketable(id, nullptr, nullptr)) return "";
    const int on = get("ask", id);
    std::string s = util::fmt(",\"market\":{\"asks\":[%lld,%lld,%lld],\"on\":%d,\"days\":%d", (long long)askAt(id, 1), (long long)askAt(id, 2), (long long)askAt(id, 3), on, on ? std::clamp(economy::dateNumber() - get("day", id), 0, 999) : 0);
    if (on && waiting(id)) {
        const Buyer b = buyer(get("who", id));
        s += util::fmt(",\"who\":{\"n\":%s,\"job\":%s,\"want\":%s,\"offer\":%lld,\"last\":%d,\"seen\":%d,\"more\":%d,\"visit\":%d}", phone::js(b.name).c_str(), phone::js(b.job).c_str(), phone::js(kWant[b.want]).c_str(), (long long)big("offer", id),
                       economy::dateNumber() >= get("till", id), get("seen", id), get("more", id), homes::canVisit(id) ? 1 : 0);
    }
    return s + "}";
}
std::string news() {
    std::string s = "\"offers\":[";
    int n = 0;
    for (const std::string& id : listed()) if (waiting(id) && homes::marketable(id, nullptr, nullptr)) s += (n++ ? "," : "") + phone::js(id);
    return s + "]";
}
std::string phoneAct(const std::string& act, const std::string& idk) {
    const size_t c = idk.rfind(':');
    const std::string id = act == "list" && c != std::string::npos ? idk.substr(0, c) : idk;
    std::string name;
    if (!homes::marketable(id, &name, nullptr)) return "It can't be sold just now";
    if (act == "list") {
        const int k = std::clamp(atoi(idk.c_str() + (c == std::string::npos ? 0 : c + 1)), 1, 3);
        const bool again = get("ask", id) > 0;
        if (!again) set("day", id, economy::dateNumber());
        set("ask", id, k), save(), phone::touch();
        util::log("market: %s for sale at %lld (%d)", id.c_str(), (long long)askAt(id, k), k);
        return again ? "The new price is out" : name + " is for sale";
    }
    if (!get("ask", id)) return "It isn't for sale";
    if (act == "off") { forget(id), phone::touch(), util::log("market: %s off the market", id.c_str()); return "Not for sale any more"; }
    if (act == "take") return take(id);
    if (act == "more") return more(id);
    if (act == "no") { noBuyer(id), save(), phone::touch(); if (g_id == id && g_stage != None && g_stage != Going) go("you said no"); return "You wait for somebody better"; }
    return "Unknown request";
}
std::string lab(const std::string& sub, const std::string& arg) {  // market buyer ID|WANT | market knock | market answer | market use [hold] | market hour | market
    const auto a = util::split(arg, '|');
    if (sub == "buyer" && !a.empty()) { if (!get("ask", a[0])) set("ask", a[0], 2), set("day", a[0], economy::dateNumber()); comes(a[0], a.size() > 1 ? atoi(a[1].c_str()) : -1); return json(a[0]); }
    if (sub == "knock") { g_not = 0, g_home = -1000; return "they'll knock"; }
    if (sub == "answer") { answer(); return "opened"; }
    if (sub == "use") { use(arg == "hold"); return "said it"; }
    if (sub == "hour") { g_hour = 99; return "asked again"; }
    static const char* const kStage[] = {"nobody", "on their way", "knocking", "looking around", "deciding", "going"};
    std::string s = util::fmt("%zu for sale; %s%s%s", listed().size(), kStage[g_stage], g_id.empty() ? "" : " at ", g_id.c_str());
    if (game::exists(g_e)) { const Vector3 p = game::coords(g_e); s += util::fmt("; %s at %.1f %.1f %.1f, %zu rooms, mood %d", g_b.name.c_str(), p.x, p.y, p.z, g_rooms.size(), g_mood); }
    return s;
}
}  // namespace market
