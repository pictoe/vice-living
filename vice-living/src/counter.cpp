// Vice Living - work the counter (v1.29). A place of yours that you can go into has a till: stand behind it, press E, and customers come in
// one after the other. E gives them what they want; whoever doesn't wait long leaves a tip, and the place's rating goes up.
//
// Two regulars belong to every place: always the same two, by name and by face. "The usual, please" - you have to remember which of two things
// that was. After a while they know you, tip better and ask small favors.
//
// Now and then something is wrong: a banknote that feels thin, somebody who wants it cheaper, a thing that went into a jacket. Tap for one way,
// hold for the other. Nobody is ever hurt over it. counter.ini: shifts, r.<place>.<which> (how often you got it right), day.<place>.
//
// The tills are the game's own (prop_am_till_...). Whoever of the game's stands behind one is out of sight for as long as you do their job
// (config.ini: clear_strangers), and back where they were afterwards. The customers need make_people.
#include "counter.h"
#include "standing.h"

#include "career.h"
#include "clips.h"
#include "config.h"
#include "doors.h"
#include "engine.h"
#include "parts.h"

#include "staff.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace economy { int dateNumber(); int chance(int n); }
namespace homes {
std::string moneyText(int64_t v);
bool policeAfterYou();  // for something you did: not the star for being at your own place
bool groundHit(Vector3 a, Vector3 b, Vector3* at);
bool solidHit(Vector3 a, Vector3 b, Vector3* at);
bool wallTo(const Vector3& a, const Vector3& b, bool glass);
bool ofYours(const Ped& p);  // your partner, a guest, a pet, your staff
}
namespace needs { bool great(); bool unwashed(); }
namespace skills { void did(const std::string& what); int worth(const char* key); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace biz { std::string placeArea(int i); }
namespace biz {  // businesses.cpp
int placeOfDoor(const Vector3& p);
std::string placeName(int i);
std::string placeId(int i);
std::string placeKind(int i);                    // "Food & Drink", "Shops", ...
bool ownedNear(const Vector3& p, float r);
bool openNow(int i);
bool onJob();
int64_t counterPay(int i);                       // for one customer
void counterDone(int i, int64_t earned, int rating);  // into the takings, and the stars
}

namespace counter {
namespace {
constexpr int kCustomers = 6, kKnown = 4;        // in a shift; right so many times: they know you
constexpr double kWait = 26, kQuick = 11;        // how long somebody waits at the till; served by then: a tip
std::mt19937 g_rng{std::random_device{}()};
int roll(int a, int b) { return a + int(g_rng() % unsigned(std::max(1, b - a + 1))); }
bool chance(int percent) { return roll(0, 99) < percent; }
engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
bool ok(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p) && !engine::ped::isDown(H(p)); }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

util::Ini g_ini;
bool g_loaded = false;
std::wstring path() { return worlds::dir() + L"counter.ini"; }
void save() { g_ini.save(path(), "Vice Living: the counter shifts at your places, and how well the regulars know you"); }
void load() { if (!g_loaded) g_loaded = true, g_ini.load(path()); }

// ---- the tills ----
const char* const kTills[] = {"prop_am_till_01a", "prop_am_till_01b", "prop_am_till_02a", "prop_am_till_02b", "prop_am_till_03a", "prop_am_till_04a", "prop_am_till_scanner_01a"};
struct Till { Vector3 at{}, stand{}, them{}; float heading = 0; int place = -1; };  // STAND: behind it (the floor), looking HEADING; THEM: in front
std::vector<Till> g_tills;
double g_tillsAt = 0;
Vector3 g_tillsFrom{};
bool g_looking = false;
float g_front = 1.f;                             // which end of the model customers see: 1 its +y (tests: counter side)
bool tillModel(uint64_t key) {
    static std::vector<uint64_t> keys;
    if (keys.empty()) for (const char* m : kTills) keys.push_back(util::modelKey(m));
    return std::find(keys.begin(), keys.end(), key) != keys.end();
}
bool stood(const Vector3& till, float dx, float dy, Vector3* at) {  // open floor to stand on, that way from the till
    for (float d = 0.45f; d < 1.75f; d += 0.1f) {
        const float x = till.x + dx * d, y = till.y + dy * d;
        Vector3 g;
        if (!homes::solidHit(game::vec(x, y, till.z + 0.35f), game::vec(x, y, till.z - 1.9f), &g) || g.z > till.z - 0.55f || g.z < till.z - 1.6f) continue;
        bool free = true;
        for (int k = 0; free && k < 8; ++k) free = !homes::solidHit(game::vec(x, y, g.z + 1.25f), game::vec(x + std::cos(k * 0.7854f) * 0.28f, y + std::sin(k * 0.7854f) * 0.28f, g.z + 1.25f), nullptr);
        for (int k = 0; free && k < 8; ++k) free = !homes::solidHit(game::vec(x, y, g.z + 0.45f), game::vec(x + std::cos(k * 0.7854f) * 0.24f, y + std::sin(k * 0.7854f) * 0.24f, g.z + 0.45f), nullptr);
        if (!free) continue;
        *at = g;
        return true;
    }
    return false;
}
// counters.txt (ours): the tills that were tried out, a customer walked up to every one of them. ids|x y z: the till is theirs; -|x y z: there's no
// getting to it. A till that isn't listed (a place out of an add-on, say) is offered like the others.
struct Tried { std::vector<std::string> ids; Vector3 at{}; };
const std::vector<Tried>& tried() {
    static std::vector<Tried> v;
    static bool read = false;
    if (std::exchange(read, true)) return v;
    for (const std::string& raw : util::readLines(util::dataDir() + L"counters.txt")) {
        const std::vector<std::string> f = util::split(util::trim(raw), '|');
        Tried t;
        if (f.size() < 2 || f[0][0] == '#' || sscanf(f[1].c_str(), "%f %f %f", &t.at.x, &t.at.y, &t.at.z) != 3) continue;
        if (f[0] != "-") t.ids = util::split(f[0], ',');
        v.push_back(t);
    }
    return v;
}
bool offered(const Vector3& till, int place) {
    for (const Tried& t : tried())
        if (flat(t.at, till) < 0.6f && std::fabs(t.at.z - till.z) < 1.5f) return std::find(t.ids.begin(), t.ids.end(), biz::placeId(place)) != t.ids.end();
    return true;
}
void lookForTills() {  // jobs
    std::vector<Till> v;
    const Vector3 me = game::coords(game::me());
    for (const doors::PoolVeh& o : doors::poolObjects()) {
        if (!tillModel(o.model) || game::dist(o.at, me) > 30.f) continue;
        const Entity e = doors::handleOf(o);
        if (!game::exists(e) || !ENTITY::IS_ENTITY_VISIBLE(e)) continue;
        Till t;
        t.at = game::coords(e), t.place = biz::placeOfDoor(t.at);
        if (t.place < 0 || !offered(t.at, t.place)) continue;
        const float hd = game::heading(e), fx = -std::sin(hd) * g_front, fy = std::cos(hd) * g_front;  // towards the customers
        if (!stood(t.at, -fx, -fy, &t.stand) || !stood(t.at, fx, fy, &t.them)) continue;
        t.heading = std::atan2(-fx, fy);
        v.push_back(t);
        WAIT(0);
    }
    if (v.size() != g_tills.size()) util::log("counter: %zu tills of yours here", v.size());
    g_tills = v;
}

// ---- who comes ----
constexpr const char* kFirst[] = {"Marisol", "Dwayne", "Ines", "Terrence", "Yolanda", "Hank", "Priya", "Otis", "Carmen", "Leroy", "Bianca", "Walt", "Nadia", "Curtis", "Rosa", "Eddie"};  // (even: a woman)
struct Goods { const char* kind; std::vector<const char*> what; };
const Goods kGoods[] = {
    {"Food & Drink", {"an iced coffee", "a beer", "a Cuban sandwich", "fries, extra crispy", "a lemonade", "the soup of the day", "a slice of key lime pie", "a rum and cola"}},
    {"Shops", {"a pair of sunglasses", "sunscreen", "a phone charger", "a pack of gum", "a cap", "a bottle of water", "batteries", "a beach towel"}},
    {"Gas Stations", {"fuel on pump 2", "an energy drink", "a scratch card", "a bag of ice", "fuel on pump 4", "a hot dog", "a road map", "beef jerky"}},
    {"Hotels & Motels", {"a room for one night", "another towel", "the key to 12", "a late checkout", "a taxi for six o'clock", "a room by the pool", "a wake-up call", "change for the machine"}},
    {"Entertainment & Leisure", {"one ticket", "two tickets", "a locker", "a day pass", "tokens for twenty", "a seat at the front", "a drink with a straw", "a poster"}},
};
const std::vector<const char*>& goodsOf(int place) {
    const std::string k = biz::placeKind(place);
    for (const Goods& g : kGoods) if (k == g.kind) return g.what;
    static const std::vector<const char*> any = {"the usual form", "an appointment", "a copy of this", "a stamp", "a receipt", "a price list", "a business card", "a refund slip"};
    return any;
}
constexpr const char* kLooks[2][3] = {{"a_f_y_aa_genpop_casual_mixed_mid_00", "a_f_y_kl_genpop_casual_mixed_mid_00", "a_f_y_aa_hiphop_casual_mixed_mid_00"},
                                      {"a_m_y_aa_genpop_casual_mixed_mid_00", "a_m_y_aa_hiphop_casual_mixed_mid_00", "a_m_y_aa_localnightlife_casual_mixed_mid_00"}};
struct Regular { std::string name, key; const char* look; int usual, other; };  // USUAL and OTHER: of the goods
Regular regular(int place, int k) {
    const uint32_t h = util::joaat((biz::placeId(place) + "/regular").c_str());
    const int n = int(std::size(kFirst)), who = int((h >> (k * 9)) % unsigned(n / 2)) * 2 + k;  // the first is a woman, the second a man
    const std::vector<const char*>& g = goodsOf(place);
    const int usual = int((h >> (3 + k * 7)) % g.size()), other = int((usual + 1 + (h >> (11 + k * 5)) % (g.size() - 1)) % g.size());
    return {kFirst[who], "r." + biz::placeId(place) + "." + std::to_string(k), kLooks[k][(h >> (5 + k * 3)) % 3], usual, other};
}
int knows(const Regular& r) { load(); return std::max(0, g_ini.geti(r.key, 0)); }

enum What { Order, Usual, Fake, Good, Haggle, Pocket, Favor };
struct Customer { Ped e{}; What what = Order; int reg = -1, item = 0, other = 0; bool swapped = false, here = false, told = false; double since = 0, asked = 0; };
struct Shift {
    bool on = false;
    Till t;
    int n = 0, served = 0, happy = 0, regs = 0;
    int64_t earned = 0, tips = 0;
    Customer c;
    double next = 0, away = 0, police = 0;
    Vector3 from{};                              // where they come in
    std::vector<Ped> hidden;                     // whoever's job it is
} g;
int g_nr = 0;
bool g_busy = false, g_coming = false, g_always = false;
int g_force = -1;                                // tests: the next one is this kind
std::vector<Ped> g_gone;                         // they walk out

void hideStaff() {
    if (!config::may(config::Strangers)) return;
    const Ped me = game::me();
    for (const Ped& p : game::nearbyPeds(6.f, 12)) {
        if (!game::exists(p) || p == me || PED::IS_PED_A_PLAYER(p) || homes::ofYours(p)) continue;
        const Vector3 at = game::coords(p);
        if (flat(at, g.t.stand) > 1.7f || flat(at, g.t.stand) > flat(at, g.t.them)) continue;
        ENTITY::SET_ENTITY_VISIBLE(p, FALSE), ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
        parts::made(p.a, p.b, game::modelOf(p), true);
        g.hidden.push_back(p);
        util::log("counter: whoever worked there is out of sight (%016llX)", (unsigned long long)game::modelOf(p));
    }
}
void showStaff() {
    for (const Ped& p : g.hidden) if (game::exists(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE), ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
    g.hidden.clear();
}
void sendOff(Customer& c) {
    if (!game::exists(c.e)) { c = Customer{}; return; }
    if (ok(c.e)) engine::ped::clearTasks(H(c.e), false), TASK::TASK_GO_TO_COORD_ANY_MEANS(c.e, g.from, 1.1f, Entity{}, FALSE, 0, -1.f);
    g_gone.push_back(c.e);
    c = Customer{};
}
void over(const char* why, bool say) {
    if (!g.on) return;
    const int stars = g.happy >= 5 ? 2 : g.happy >= 3 ? 1 : g.served == 0 ? 0 : g.happy == 0 ? -1 : 0;
    util::log("counter: over (%s): %d of %d served, %d happy, %lld earned with %lld in tips, stars %+d", why, g.served, g.n, g.happy, (long long)g.earned, (long long)g.tips, stars);
    if (g.served) {
        biz::counterDone(g.t.place, g.earned, stars);
        g_ini.seti("shifts", g_ini.geti("shifts", 0) + 1), save();
        if (g.served >= 4) career::did("shift");
        if (stars > 0 || stars < 0) standing::did(biz::placeArea(g.t.place), stars > 0 ? "counter" : "badcounter");
        if (say) util::notify("%s: %d served, %s%s%s", biz::placeName(g.t.place).c_str(), g.served, homes::moneyText(g.earned).c_str(), g.tips ? util::fmt(" with %s in tips", homes::moneyText(g.tips).c_str()).c_str() : "",
                              stars > 0 ? ". People liked it: the rating is up" : stars < 0 ? ". People waited too long: the rating is down" : "");
    } else if (say) util::notify("You left the counter");
    TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
    sendOff(g.c), showStaff();
    g = Shift{}, ++g_nr, phone::touch();
}
std::string wish(const Customer& c) {
    const std::vector<const char*>& G = goodsOf(g.t.place);
    const std::string it = G[size_t(c.item) % G.size()];
    if (c.reg >= 0) {
        const Regular r = regular(g.t.place, c.reg);
        if (c.what == Favor) return r.name + ": \"Could you keep a parcel for me until tomorrow?\"";
        return knows(r) == 0 ? r.name + ": \"Hi, I'm new around here. I'll have " + it + ", please. I'll be back.\"" : knows(r) >= kKnown ? r.name + ": \"Hey, boss! The usual, please.\"" : r.name + ": \"The usual, please.\"";
    }
    static const char* const ask[] = {"\"Hi, %s, please.\"", "\"Can I get %s?\"", "\"I'd like %s, and I'm in a bit of a hurry.\"", "\"I'll take %s.\""};
    std::string s = util::fmt(ask[g_rng() % std::size(ask)], it.c_str());
    if (c.what == Fake) s += " The hundred they hold out feels thin, and it's all one shade of green.";
    if (c.what == Good) s += " They hold out a hundred: old and creased, with the strip in it.";
    if (c.what == Haggle) s += " \"But not at that price.\"";
    if (c.what == Pocket) s += " There's something under the jacket that wasn't there before.";
    return s;
}
void come() {  // jobs: the next one, from the door
    const int nr = g_nr;
    Customer c;
    const std::vector<const char*>& G = goodsOf(g.t.place);
    c.item = roll(0, int(G.size()) - 1);
    // each regular once a shift, if they come at all
    for (int k = 0; k < 2 && c.reg < 0; ++k)
        if (!(g.regs & 1 << k) && (g_force == Usual || g_force == Favor || (g_force < 0 && chance(g.n >= 2 ? 40 : 22)))) {
            const Regular r = regular(g.t.place, k);
            c.reg = k, g.regs |= 1 << k, c.item = r.usual, c.other = r.other, c.swapped = chance(50), c.what = g_force == Favor || (knows(r) >= kKnown && chance(35)) ? Favor : Usual;
        }
    if (c.reg < 0) { const int w = roll(0, 99); c.what = g_force >= 0 ? What(g_force) : w < 62 ? Order : w < 72 ? Fake : w < 80 ? Good : w < 91 ? Haggle : Pocket; }
    g_force = -1;
    const bool man = c.reg >= 0 ? c.reg == 1 : chance(50);
    const char* look = c.reg >= 0 ? regular(g.t.place, c.reg).look : kLooks[man ? 1 : 0][g_rng() % 3];
    const uint64_t key = util::modelKey(look);
    std::string why = "their model didn't load";
    const float hd = std::atan2(-(g.t.them.x - g.from.x), g.t.them.y - g.from.y);
    if (!game::loadModel(key, 5000) || !config::person(key, game::vec(g.from.x, g.from.y, g.from.z + 0.05f), hd, &c.e, &why)) { g.next = util::now() + 6; return util::log("counter: nobody came: %s", why.c_str()); }
    parts::made(c.e.a, c.e.b, key);
    if (nr != g_nr) { game::deleteEntity(c.e); return; }
    engine::entity::keep(H(c.e)), engine::ped::ignoreEvents(H(c.e));
    ENTITY::SET_ENTITY_VISIBLE(c.e, TRUE);  // (the game makes them hidden)
    TASK::TASK_GO_TO_COORD_ANY_MEANS(c.e, g.t.them, 1.15f, Entity{}, FALSE, 0, -1.f);
    c.since = c.asked = util::now();
    g.c = c, ++g.n;
    util::log("counter: customer %d of %d comes: kind %d%s, %.1f m to go", g.n, kCustomers, c.what, c.reg >= 0 ? (", regular " + regular(g.t.place, c.reg).name).c_str() : "", flat(g.from, g.t.them));
}
// Where they come in: the nearest door of the place, a step inside of it if the till can be seen from there, else in front of the building.
Vector3 wayIn(const Till& t) {
    Vector3 best = t.them;
    float most = 0;
    for (const doors::Door& d : doors::around(t.at, 28.f)) {
        if (biz::placeOfDoor(d.at) != t.place) continue;
        const float n = std::max(0.1f, flat(d.at, t.them)), dx = (d.at.x - t.them.x) / n, dy = (d.at.y - t.them.y) / n;
        if (n < 2.5f || (d.at.x - t.at.x) * (t.them.x - t.at.x) + (d.at.y - t.at.y) * (t.them.y - t.at.y) < 0.f) continue;  // (a door behind the counter is the staff's)
        Vector3 floor;
        if (!homes::groundHit(game::vec(d.at.x + dx * 1.4f, d.at.y + dy * 1.4f, t.them.z + 1.2f), game::vec(d.at.x + dx * 1.4f, d.at.y + dy * 1.4f, t.them.z - 1.6f), &floor)) continue;
        if (n > most) most = n, best = floor;
    }
    return best;
}
void begin(const Till& t) {
    jobs::post("the counter", [t, busy = parts::held(g_busy)] {
        if (g.on) return;
        load();
        g = Shift{}, ++g_nr;
        g.t = t, g.on = true, g.from = wayIn(t);
        if (flat(g.from, t.them) < 2.f) { g = Shift{}; return util::notify("There's no way in for customers here"); }
        const int nr = g_nr;
        hideStaff();
        const Ped me = game::me();
        const Vector3 was = game::coords(me);
        for (int i = 1; i <= 14; ++i) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(was.x + (t.stand.x - was.x) * i / 14, was.y + (t.stand.y - was.y) * i / 14, was.z), FALSE, FALSE, FALSE, 0.f); WAIT(0); }
        if (nr != g_nr || !g.on) return;  // (over already: the police, or you're hurt)
        ENTITY::SET_ENTITY_HEADING(me, t.heading);
        vh::invoke<void>(0x19A22EB794602C16ull, 0.32f, -0.08f);  // _CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH: over your shoulder, at whoever comes in (straight on, your head hides them)
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, 0x42F05C9Bu, -1, TRUE, 0, -1.0f, FALSE);  // stand_counter_shopkeeper
        g.next = util::now() + 3;
        g_ini.seti("day." + biz::placeId(t.place), economy::dateNumber()), save();
        util::log("counter: a shift at %s: stand %.1f %.1f %.1f, they stand at %.1f %.1f, come in at %.1f %.1f", biz::placeName(t.place).c_str(), t.stand.x, t.stand.y, t.stand.z, t.them.x, t.them.y, g.from.x, g.from.y);
        util::notify("You're at the counter. %d customers, and whoever doesn't wait long leaves a tip.", kCustomers);
    });
}
void answer(bool hold) {
    jobs::post("serve", [hold, nr = g_nr, busy = parts::held(g_busy)] {
        if (nr != g_nr || !g.on || !ok(g.c.e) || !g.c.here) return;
        Customer& c = g.c;
        const double waited = util::now() - c.since;
        const Ped me = game::me();
        int64_t pay = biz::counterPay(g.t.place), tip = 0;
        bool good = true;
        std::string say;
        const Regular r = c.reg >= 0 ? regular(g.t.place, c.reg) : Regular{};
        if (c.what == Usual) {
            const bool right = knows(r) == 0 || hold == c.swapped;
            if (right) g_ini.seti(r.key, knows(r) + 1), save(), tip = pay * (knows(r) > kKnown ? 60 : 30) / 100, say = knows(r) == 1 ? "\"Thanks! See you around.\"" : knows(r) == kKnown ? r.name + ": \"You remember everything. Best place in town.\"" : r.name + ": \"You remembered!\"";
            else good = false, pay = pay * 6 / 10, say = r.name + ": \"That's not my usual, but fine.\"";
        } else if (c.what == Favor) {
            if (!hold) tip = pay, pay = 0, say = r.name + ": \"You're the best. I'll tell everybody.\"";
            else pay = 0, good = false, say = r.name + ": \"Oh. Well, never mind.\"";
        } else if (c.what == Fake) {
            if (hold) say = "They shrug, and dig out a real one";
            else good = false, pay = -100, say = "At the bank they tell you: that hundred was fake";
        } else if (c.what == Good) {
            if (!hold) say = "It's a real one";
            else good = false, pay = 0, say = "\"That's my own money!\" They leave without it";
        } else if (c.what == Haggle) {
            if (!hold) pay = pay * 8 / 10, say = "\"Deal. I'll tell my friends.\"";
            else if (chance(55)) say = "\"Fine, fine.\" They pay in full";
            else pay = 0, good = false, say = "\"Then I'll go somewhere else.\"";
        } else if (c.what == Pocket) {
            if (hold) good = false, pay = pay / 2, say = "It leaves with them, whatever it was";
            else say = "They put it on the counter and pay for it too", pay = pay * 13 / 10;
        }
        if (good && c.reg < 0 && pay > 0 && waited < kQuick) tip = pay * std::max(0, (needs::unwashed() ? 5 : needs::great() ? 30 : 20) + standing::tips(biz::placeArea(g.t.place))) / 100;
        if (const int64_t more = pay * skills::worth("people") / 100; more > 0) pay += more;
        pay = pay / 5 * 5, tip = tip / 5 * 5;
        // handing it over: the game's own movement for somebody across a counter
        TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
        constexpr char kGive[] = "gameplay@interaction_ped@handover@sml_item_generic@hand@give@partial@stand@pocket@rh", kTake[] = "gameplay@interaction_ped@handover@sml_item_generic@hand@receive@partial@stand@from_stand@hold_rh_mid@rh";
        const bool gives = pay > 0 || c.what == Favor;
        if (gives && clips::load(kGive, 2000) && clips::load(kTake, 1500)) {
            ENTITY::SET_ENTITY_HEADING(me, g.t.heading);
            clips::play(c.e, kTake, "front_0");
            WAIT(350);
            clips::play(me, kGive, "front_0");
            for (const double t = util::now(); util::now() - t < 1.9 && nr == g_nr && ok(me);) WAIT(50);
            clips::drop(kGive), clips::drop(kTake);
        } else WAIT(500);
        if (nr != g_nr) return;
        g.earned += pay + tip, g.tips += tip, ++g.served, g.happy += good ? 1 : 0;
        skills::did("counter");
        if (say.empty()) say = tip ? "\"That was quick. Keep the change.\"" : "\"Thanks.\"";
        util::notify("%s%s", say.c_str(), pay < 0 ? (" \u00b7 -" + homes::moneyText(-pay)).c_str() : "");  // (what it all came to is said at the end: a customer here is worth a good part of the day's income, not the price of a lemonade)
        util::log("counter: customer %d: kind %d, %s, %s after %.0f s: %lld and %lld", g.n, c.what, hold ? "held" : "tapped", good ? "happy" : "not happy", waited, (long long)pay, (long long)tip);
        sendOff(g.c);
        g.next = util::now() + roll(2, 5);
        if (g.served >= kCustomers || g.n >= kCustomers) return over("the shift is over", true);
        if (ok(me) && flat(game::coords(me), g.t.stand) < 0.8f) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, 0x42F05C9Bu, -1, TRUE, 0, -1.0f, FALSE);
    });
}
void run(double now) {
    const Ped me = game::me();
    if (!ok(me)) return over("you went down", false);
    if (story::on()) return over("a mission began", false);
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) == 0) g.police = 0;  // (the game takes you for a trespasser behind some tills: homeWanted clears that star within a second)
    else if (!g.police) g.police = now;
    else if (now - g.police > 3) return over("the police", true);
    if (biz::placeOfDoor(g.t.at) != g.t.place) return over("it isn't yours any more", true);
    if (flat(game::coords(me), g.t.stand) > 2.4f && !g_busy) {
        if (!g.away) g.away = now;
        if (now - g.away > 3) return over("you walked off", true);
    } else g.away = 0;
    Customer& c = g.c;
    if (!c.e.valid()) {
        if (g.n >= kCustomers && !g_busy) return over("the shift is over", true);
        if (now > g.next && !g_coming && !g_busy) g.next = now + 4, jobs::post("a customer", [nr = g_nr, mark = parts::held(g_coming)] { if (nr == g_nr && g.on && !g.c.e.valid()) come(); });
        return;
    }
    if (g_busy) return;
    if (!ok(c.e)) { util::log("counter: that customer is gone"); if (game::exists(c.e)) g_gone.push_back(c.e); c = Customer{}, g.next = now + 4; return; }
    const Vector3 at = game::coords(c.e);
    if (!c.here) {
        if (flat(at, g.t.them) < 0.75f) {
            c.here = true, c.since = now;
            engine::ped::clearTasks(H(c.e), false);
            TASK::TASK_TURN_PED_TO_FACE_COORD(c.e, g.t.stand, -1);
            util::notify("%s", wish(c).c_str());
            util::log("counter: customer %d is at the till", g.n);
        } else if (now - c.asked > 7) c.asked = now, TASK::TASK_GO_TO_COORD_ANY_MEANS(c.e, g.t.them, 1.15f, Entity{}, FALSE, 0, -1.f);  // something came between
        else if (now - c.since > 40) {  // they don't find the way: stood there, if you don't see it
            util::log("counter: customer %d didn't find the way (%.1f m left)", g.n, flat(at, g.t.them));
            sendOff(c), g.next = now + 1;
        }
        return;
    }
    if (now - c.since > kWait) {
        util::notify(c.reg >= 0 ? "They have to go. Maybe tomorrow." : "\"Forget it.\" They didn't want to wait any longer");
        util::log("counter: customer %d didn't wait", g.n);
        sendOff(c), g.next = now + roll(2, 5);
    }
}
}  // namespace

bool on() { return g.on; }
bool isThem(const Entity& e) {
    if (e.valid() && g.c.e.a == e.a && g.c.e.b == e.b) return true;
    for (const Ped& p : g_gone) if (p.a == e.a && p.b == e.b) return true;
    return false;
}
// The till you're at. Whoever works there stands at it too and pushes you aside (seen 31 Dec: E did nothing, a metre along): behind the
// counter a step or two to the side counts as well.
const Till* tillAt(const Vector3& me, bool* behind) {
    const Till* best = nullptr;
    float nearest = 1e9f;
    for (const Till& t : g_tills) {
        const float d = flat(me, t.stand);
        if (d > 2.6f || d >= nearest || std::fabs(me.z - 1.f - t.stand.z) > 0.8f || biz::placeOfDoor(t.at) != t.place) continue;
        const bool staff = (me.x - t.at.x) * (t.stand.x - t.at.x) + (me.y - t.at.y) * (t.stand.y - t.at.y) > 0.f;
        if (d > 1.6f && (!staff || homes::solidHit(game::vec(me.x, me.y, me.z + 0.3f), game::vec(t.stand.x, t.stand.y, me.z + 0.3f), nullptr))) continue;
        best = &t, nearest = d, *behind = staff;
    }
    return best;
}
bool spot(const Vector3& me, Vector3* at, float* radius, std::string* label, std::string* tap, std::string* hold) {
    if (g_busy) return false;
    if (g.on) {
        if (!g.c.here || !ok(g.c.e)) return false;
        const Customer& c = g.c;
        const std::vector<const char*>& G = goodsOf(g.t.place);
        *at = game::coords(g.c.e), *radius = 4.f;
        *tap = c.what == Fake || c.what == Good ? "Take the money" : c.what == Haggle ? "20% off" : c.what == Pocket ? "Ask about the jacket" : c.what == Favor ? "Of course" : "Here you go";
        *hold = c.what == Fake || c.what == Good ? "Refuse it" : c.what == Haggle ? "The price is the price" : c.what == Pocket ? "Let it go" : c.what == Favor ? "Not today" : "";
        *label = c.reg >= 0 ? regular(g.t.place, c.reg).name : std::string("A customer");
        if (c.what == Usual && knows(regular(g.t.place, c.reg)) > 0) {  // which of the two was it?
            const std::string a = G[size_t(c.item) % G.size()], b = G[size_t(c.other) % G.size()];
            *label += ": the usual", *tap = c.swapped ? b : a, *hold = c.swapped ? a : b;
            for (std::string* s : {tap, hold}) if ((*s)[0] >= 'a') (*s)[0] = char((*s)[0] - 32);
        }
        return true;
    }
    if (g_tills.empty() || biz::onJob() || story::on()) return false;
    bool behind = false;
    if (const Till* p = tillAt(me, &behind)) {
        const Till& t = *p;
        *at = behind ? me : game::vec(t.stand.x, t.stand.y, me.z), *radius = 1.8f, *label = "Counter at " + biz::placeName(t.place), *hold = "";
        *tap = !biz::openNow(t.place) ? "Closed now" : !config::may(config::People) ? "No customers: see Playing on a Server" : !g_always && g_ini.geti("day." + biz::placeId(t.place), 0) == economy::dateNumber() ? "You worked here today" : "Work the counter";
        return true;
    }
    return false;
}
void use(bool hold) {
    if (g_busy) return;
    if (g.on) return answer(hold);
    if (hold) return;
    if (homes::policeAfterYou()) return util::notify("Lose the police first");
    bool behind = false;
    const Till* t = tillAt(game::coords(game::me()), &behind);
    if (!t) return;
    if (!biz::openNow(t->place)) return util::notify("It's closed at this hour");
    if (!config::may(config::People)) return;
    if (!g_always && g_ini.geti("day." + biz::placeId(t->place), 0) == economy::dateNumber()) return util::notify("One shift a day at each place");
    begin(*t);
}
void tick(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 0.15;
    static double last = 0;
    if (const double gap = now - std::exchange(last, now); gap > 1.0 && gap < 1e6) g.c.since += gap, g.c.asked += gap, g.next += gap;  // the pause menu, the map: nobody runs out of patience
    static bool wasLoading = false;
    if (!parts::settled()) { wasLoading = true; return; }
    if (std::exchange(wasLoading, false)) {
        if (game::exists(g.c.e)) game::deleteEntity(g.c.e);
        for (Ped& p : g_gone) if (game::exists(p)) game::deleteEntity(p);
        showStaff(), g_gone.clear(), g_tills.clear(), g = Shift{}, ++g_nr;
    }
    const Ped me = game::me();
    if (!game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const Vector3 at = game::coords(me);
    for (size_t i = 0; i < g_gone.size();) {  // out of the door, or out of your sight
        const bool here = game::exists(g_gone[i]);
        if (here && game::dist(game::coords(g_gone[i]), at) < 45.f && flat(game::coords(g_gone[i]), g.on ? g.from : at) > (g.on ? 1.2f : 0.f) && (g.on || ENTITY::IS_ENTITY_ON_SCREEN(g_gone[i]))) { ++i; continue; }
        if (here) game::deleteEntity(g_gone[i]);
        g_gone.erase(g_gone.begin() + long(i));
    }
    if (g.on) return run(now);
    if (now < g_tillsAt || g_looking) return;
    g_tillsAt = now + 2;
    static int tries = 0;  // (three times at one spot: the game may still be putting the things there)
    if (!INTERIOR::GET_INTERIOR_FROM_ENTITY(me) || !biz::ownedNear(at, 35.f)) { g_tills.clear(), tries = 0; return; }
    if (flat(at, g_tillsFrom) >= 6.f) tries = 0;
    else if (!g_tills.empty() || tries >= 3) return;
    ++tries, g_tillsFrom = at, g_tillsAt = now + 5;
    jobs::post("the tills", [mark = parts::held(g_looking)] { lookForTills(); });
}
bool hasTill(int place) {  // one that was tried out (counters.txt)
    static std::set<std::string> ids;
    if (ids.empty()) for (const Tried& t : tried()) ids.insert(t.ids.begin(), t.ids.end());
    return ids.count(biz::placeId(place)) > 0;
}
std::string regularsJson(int place) {
    std::string s = "\"regs\":[";
    for (int k = 0; k < 2; ++k) {
        const Regular r = regular(place, k);
        const int n = knows(r);
        s += util::fmt("%s[%s,%d,%s]", k ? "," : "", phone::js(n ? r.name : "").c_str(), n == 0 ? 0 : n < 2 ? 1 : n < kKnown ? 2 : 3, phone::js(n >= kKnown ? goodsOf(place)[size_t(r.usual)] : "").c_str());
    }
    return s + "]";
}
std::string lab(const std::string& sub, const std::string& arg) {  // tests: "counter ..."
    load();
    if (sub == "any") { g_always = arg != "0"; return g_always ? "as many a day as you like" : "one a day"; }
    if (sub == "side") { g_front = -g_front, g_tills.clear(), g_tillsAt = 0, g_tillsFrom = Vector3{}; return util::fmt("customers see the model's %cy now", g_front > 0 ? '+' : '-'); }
    if (sub == "next") { g_force = atoi(arg.c_str()); return util::fmt("the next one: kind %d", g_force); }
    if (sub == "do") { use(arg == "h"); return "done"; }
    if (sub == "off") { over("lab", true); return "off"; }
    if (sub == "look") {  // every till about, yours or not
        std::string s;
        int n = 0;
        const Vector3 me = game::coords(game::me());
        for (const doors::PoolVeh& o : doors::poolObjects()) {
            if (!tillModel(o.model) || game::dist(o.at, me) > 60.f) continue;
            const Entity e = doors::handleOf(o);
            if (!game::exists(e)) continue;
            const float hd = game::heading(e);
            Vector3 a{}, b{};
            const bool plus = stood(game::coords(e), -std::sin(hd), std::cos(hd), &a), minus = stood(game::coords(e), std::sin(hd), -std::cos(hd), &b);
            s += util::fmt(" %016llX at %.2f %.2f %.2f hd %.2f, +y %s %.2f, -y %s %.2f, place %d;", (unsigned long long)o.model, o.at.x, o.at.y, o.at.z, hd, plus ? "free" : "no", plus ? flat(a, o.at) : 0.f, minus ? "free" : "no", minus ? flat(b, o.at) : 0.f, biz::placeOfDoor(o.at)), ++n;
        }
        return util::fmt("%d tills:", n) + s;
    }
    if (sub == "go") {  // behind the first till of yours
        if (g_tills.empty()) return "no till of yours here";
        const Till& t = g_tills[size_t(atoi(arg.c_str())) % g_tills.size()];
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(t.stand.x, t.stand.y, t.stand.z + 1.0f), FALSE, FALSE, FALSE, -1.f);
        ENTITY::SET_ENTITY_HEADING(game::me(), t.heading);
        vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.1f);
        return util::fmt("behind the till at %s", biz::placeName(t.place).c_str());
    }
    if (sub == "at") {  // behind the till of yours at X Y
        float x = 0, y = 0;
        if (sscanf(arg.c_str(), "%f %f", &x, &y) != 2) return "at X Y";
        for (size_t i = 0; i < g_tills.size(); ++i) if (std::hypot(g_tills[i].at.x - x, g_tills[i].at.y - y) < 0.4f) return lab("go", std::to_string(i));
        return "no till of yours there";
    }
    if (sub == "regs") { const int p = biz::placeOfDoor(game::coords(game::me())); return p < 0 ? "no place of yours here" : regularsJson(p); }
    return util::fmt("%s, %zu tills of yours here; %d of %d came, %d served, %d happy, %lld earned; %s; %zu hidden, %zu walking out", g.on ? "a shift" : "no shift", g_tills.size(), g.n, kCustomers, g.served, g.happy, (long long)g.earned,
                     g.c.e.valid() ? util::fmt("a customer of kind %d%s, %.1f m from the till%s", g.c.what, g.c.reg >= 0 ? " (regular)" : "", game::exists(g.c.e) ? flat(game::coords(g.c.e), g.t.them) : -1.f, g.c.here ? ", waiting" : "").c_str() : "nobody",
                     g.hidden.size(), g_gone.size());
}
}  // namespace counter
