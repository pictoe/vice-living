// House parties (v1.20): throw one from the Real Estate app at a home of yours while you're in it. It costs money, your
// friends come in one after another, find a place on the floor, dance, drink and cheer, and it's good for your Fun.
// It ends by itself after about three of the game's hours, and at once when you leave, get into trouble or hit somebody.
//
// Everything that takes time is a step in tick(), never a wait there. Only paying and making people run as jobs.
#include "config.h"
#include "career.h"
#include "kerosene.h"
#include "feelings.h"
#include "livein.h"
#include "party.h"
#include "standing.h"
#include "parts.h"
#include "built.h"
#include "engine.h"

#include <algorithm>
#include <cmath>

namespace homes {
std::string homeHereId();
std::string cantAfford(int64_t price);
bool payFor(int64_t price, std::string* how);
std::string payBack(int64_t amount);
std::string moneyText(int64_t v);
bool petPlace(const std::string& id, Vector3* at);
std::vector<Vector3> partySpots(int most);
bool stillAt(const std::string& id);
bool insideOf(const std::string& id, const Vector3& p);
}
namespace phone { void touch(); }
namespace needs { void fun(int by); }
namespace skills { void did(const std::string& kind); }  // skills.cpp (v1.26)
namespace neighbours { void heardParty(const std::string& id); const char* comesToo(const std::string& id, const char** name); }

namespace party {
namespace {
constexpr int64_t kPrice = 250;
constexpr int kMost = 5;
constexpr double kLasts = 360;      // real seconds: three of the game's hours
constexpr double kWalk = 14;        // longest walk to a place on the floor, then they're put there
constexpr double kOut = 12;         // longest walk back out
const char* const kLook[] = {
    "a_f_y_aa_hiphop_casual_mixed_mid_00", "a_m_y_aa_nightlife_casual_mixed_mid_00", "a_f_y_aa_nightlife_casual_mixed_mid_00",
    "a_m_y_aa_hiphop_casual_mixed_mid_00", "a_f_y_aa_genpop_casual_mixed_mid_00", "a_m_y_aa_genpop_casual_mixed_mid_00",
    "a_f_y_kl_genpop_casual_mixed_mid_00", "a_m_y_aa_localnightlife_casual_mixed_mid_00", "a_f_y_aa_localnightlife_casual_mixed_mid_00"};
const char* const kDo[] = {
    "stand_dance_hiphop_low", "stand_drink", "stand_dance_latin_low", "stand_dance_hiphop_med", "stand_dance_techno_low", "stand_cheer",
    "stand_dance_latin_med", "stand_dance_rock_low", "stand_drink_cellphone", "stand_dance_techno_med", "stand_dance_latin_drink_low", "stand_cheer_drink"};
constexpr int kLooks = int(std::size(kLook)), kDos = int(std::size(kDo));

enum Step { Walking, Clearing, Starting, Checking, Busy, Leaving };
struct Guest {
    Ped e{};
    Entity prop{};       // what they carried, let go of a moment ago
    Vector3 spot{};
    float heading = 0;
    Step step = Walking;
    double at = 0, until = 0;
    int doing = 0, refused = 0;
    std::string name;    // Card Night: what they're called, how they play, and the seat they're on (v1.29)
    float bold = 0.5f;
    bool seat = false, sofa = false, settled = false, held = false, her = false;  // held: sat down by hand
    Vector3 on{};
};
std::vector<Guest> g_guests;
std::vector<Vector3> g_spots;
std::vector<livein::Spot> g_seats;   // Card Night: a seat for each of g_spots (kind Floor: none left, they stand)
bool g_cards = false;
std::string g_id, g_label;           // the home it's at; empty: no party
Vector3 g_door{};
double g_started = 0, g_next = 0, g_fun = 0, g_gone = 0, g_wanted = 0, g_tick = 0;
int g_come = 0, g_came = 0, g_failed = 0, g_look = 0;
unsigned g_number = 0;               // which party this is: a job that comes back late can tell
bool g_starting = false, g_making = false, g_ending = false, g_refund = false;
std::string g_lateAt;                // where a friend the game gave up on may still turn up, and until when we look
double g_lateTill = 0, g_lateLook = 0;

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool busy(const Ped& e) { return TASK::PED_HAS_USE_SCENARIO_TASK(e) != FALSE; }

void intoYourRoom(const Ped& e) {  // people made indoors are only drawn once they're in the room's list
    const Ped me = game::me();
    const int in = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    if (in) INTERIOR::FORCE_ROOM_FOR_ENTITY(e, in, INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me));
    ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
}
// Which guests are here, on disk: after the mods reload in the middle of a party this module knows nothing, and
// they'd stand in the house for good. Only good for this run of the game.
std::wstring noteFile() { return util::dataDir() + L"\\party.on"; }
void note() {
    if (g_id.empty()) { DeleteFileW(noteFile().c_str()); return; }
    FILE* f = _wfopen(noteFile().c_str(), L"wb");
    if (!f) return;
    fprintf(f, "%lu\n", GetCurrentProcessId());
    for (const Guest& g : g_guests) {
        fprintf(f, "%llu %llu\n", (unsigned long long)g.e.a, (unsigned long long)g.e.b);
    }
    fclose(f);
}
bool looksLikeOne(const Entity& e) {
    const uint64_t model = game::modelOf(e);
    for (const char* look : kLook) if (util::modelKey(look) == model) return true;
    return false;
}
void leftOver() {
    FILE* f = _wfopen(noteFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    int sent = 0;
    if (fscanf(f, "%lu", &run) == 1 && run == GetCurrentProcessId()) {
        unsigned long long a = 0, b = 0;
        while (fscanf(f, "%llu %llu", &a, &b) == 2) {
            Ped e{};
            e.a = a, e.b = b;
            if (!game::exists(e) || !looksLikeOne(e)) continue;
            Entity prop = PED::_GET_FIRST_ENTITY_PED_IS_CARRYING(e);
            if (game::exists(prop)) game::deleteEntity(prop);
            game::deleteEntity(e);
            ++sent;
        }
        util::log("party: %d guests left over from before the reload sent home", sent);
    }
    fclose(f);
    DeleteFileW(noteFile().c_str());
}
void step(Guest& g, Step to, double now) { g.step = to, g.at = now; }
void walk(Guest& g, const Vector3& to) { TASK::TASK_GO_TO_COORD_ANY_MEANS(g.e, to, 1.0f, Entity{}, FALSE, 0, -1.f); }
void letGo(Guest& g) {
    if (game::exists(g.prop)) game::deleteEntity(g.prop);
    g.prop = PED::_GET_FIRST_ENTITY_PED_IS_CARRYING(g.e);
    if (game::exists(g.prop)) PED::DETACH_CARRIABLE_ENTITY(g.prop, FALSE, FALSE);
}
void remove(Guest& g) {
    if (game::exists(g.e)) letGo(g);
    if (game::exists(g.prop)) game::deleteEntity(g.prop);
    if (game::exists(g.e)) game::deleteEntity(g.e);
    g.e = Ped{}, g.prop = Entity{};
}
void over(const char* why) {
    const std::string where = g_id;
    util::log("party: over at %s (%s), %d came", g_label.c_str(), why, g_came);
    for (Guest& g : g_guests) remove(g);
    g_guests.clear(), g_spots.clear(), g_id.clear(), g_ending = false;
    const bool played = std::exchange(g_cards, false);  // (Card Night is paid at its table, and nobody next door hears it)
    g_seats.clear();
    if (played) homes::chairsBack();
    if (!g_came) g_refund = !played;  // nobody was there yet, whatever ended it
    else {
        skills::did("party");
        if (!played) neighbours::heardParty(where);
        if (where == livein::home()) feelings::did(feelings::Moment::Party);  // (v1.29)
    }
    note();
    phone::touch();
}
// The game can still make a friend after we've stopped waiting for them: nobody would ever send that one home.
void lateOnes(double now) {
    if (g_lateAt.empty() || g_making || now < g_lateLook) return;
    g_lateLook = now + 1;
    for (Ped p : game::nearbyPeds(40.f, 60)) {
        if (p == game::me() || !looksLikeOne(p) || !homes::insideOf(g_lateAt, game::coords(p))) continue;
        bool ours = false;
        for (const Guest& g : g_guests) ours = ours || g.e == p;
        if (ours) continue;
        util::log("party: a friend who came too late is sent home");
        game::deleteEntity(p);
    }
    if (now > g_lateTill) g_lateAt.clear();
}
void windUp(double now, const char* tell, const char* why) {  // everyone out through where they came in
    if (g_id.empty() || g_ending) return;
    g_ending = true;
    phone::touch();
    util::log("party: winding up (%s)", why);
    if (tell && *tell) util::notify("%s", tell);
    for (Guest& g : g_guests) if (game::exists(g.e)) { if (std::exchange(g.held, false)) homes::otherUp(g.e, g.spot); else TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE); step(g, Leaving, now); g.until = 0; }
}
void bringOne(double now) {
    const Vector3 spot = g_spots[size_t(g_come)];
    Vector3 from = g_door;
    // You're standing where they come in, or somebody is still there: a moment later, or right where they'll dance.
    if (flat(from, game::coords(game::me())) < 1.1f) {
        if (now - g_started < 8) { g_next = now + 1; return; }
        from = spot;
    }
    const char *who = nullptr, *next = g_come == 0 ? neighbours::comesToo(g_id, &who) : nullptr;  // (v1.26) the first one is from next door, when you get along
    const std::string look = next ? next : kLook[g_look++ % kLooks], nextName = next ? who : "";
    const unsigned number = g_number;
    const float heading = std::atan2(-(spot.x - from.x), spot.y - from.y);
    g_making = true;
    // let go with the job, however that ends (skipped too); unless it was let go in the job already, when the next may be under way
    const std::shared_ptr<bool> mark(new bool(true), [](bool* m) { if (*m) g_making = false; delete m; });
    const std::string place = g_id;
    const int nth = g_come;
    const bool posted = jobs::post("party guest", [=] {
        Ped e{};
        std::string why;
        util::log("party: calling %s", look.c_str());
        const uint64_t key = util::modelKey(look);
        bool ok = game::loadModel(key, 6000);  // first, so that making them doesn't have to wait for it
        if (!ok) why = "their model didn't load";
        else if (ok = config::person(key, from, heading, &e, &why); !ok) g_lateAt = place, g_lateTill = util::now() + 60;
        *mark = g_making = false;
        if (number != g_number || g_id.empty() || g_ending) { if (ok) sendAway(e); return; }
        if (!ok) { ++g_failed; util::log("party: %s didn't come (%s)", look.c_str(), why.c_str()); return; }
        engine::entity::keep(H(e));
        engine::ped::ignoreEvents(H(e));
        intoYourRoom(e);
        util::log("party: %s is made", look.c_str());
        if (!nextName.empty()) util::notify("%s from next door came too", nextName.c_str());
        Guest g;
        g.e = e, g.spot = spot, g.doing = int(g_guests.size()) * 5 + int(number) * 3;
        // They face the middle of the floor, each a little off.
        g.heading = std::atan2(-(g_door.x - spot.x), g_door.y - spot.y) + 0.35f * float(int(g_guests.size()) % 3 - 1);
        if (g_cards) {
            static const char* const kHer[] = {"Tasha", "Marisol", "Dee", "Yvette", "Carmen", "Shay"}, *const kHim[] = {"Marcus", "Hector", "Troy", "Andre", "Luis", "Benny"};
            const bool her = look.find("_f_") != std::string::npos;
            for (int k = 0; k < 6; ++k) {  // (nobody twice at one table)
                g.her = her, g.name = (her ? kHer : kHim)[(int(number) + int(g_guests.size()) + k) % 6];
                if (std::none_of(g_guests.begin(), g_guests.end(), [&](const Guest& o) { return o.name == g.name; })) break;
            }
            g.bold = float((unsigned(g.name[0]) * 7u + unsigned(g.name.size()) * 13u) % 11u) / 10.f;  // each has a way of playing, always the same
            if (size_t(nth) < g_seats.size() && g_seats[size_t(nth)].kind == livein::Kind::Seat)
                g.seat = true, g.sofa = g_seats[size_t(nth)].sofa, g.on = g_seats[size_t(nth)].at, g.heading = g_seats[size_t(nth)].heading;
        }
        g.step = Walking, g.at = util::now();
        walk(g, spot);
        g_guests.push_back(g), ++g_came;
        note();
        util::log("party: guest %d is here (%s)", int(g_guests.size()), look.c_str());
    });
    if (!posted) { g_next = now + 1; return; }  // too much waiting its turn: a moment later
    ++g_come;
    g_next = now + 3.5;
}
// One guest's next step. False: they're gone.
bool tend(Guest& g, double now) {
    if (!game::exists(g.e)) return false;
    const double in = now - g.at;
    switch (g.step) {
    case Walking: {
        const Vector3 p = game::coords(g.e);
        const bool there = flat(p, g.spot) < 0.45f && std::fabs(p.z - g.spot.z) < 1.8f;
        if (!there && in < kWalk) return true;
        if (!there) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.e, Vector3{g.spot.x, g.spot.y, g.spot.z + 1.0f}, FALSE, FALSE, FALSE, -1.0f);
        util::log("party: a guest %s", there ? "walked to their place" : "was put in their place");
        TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE);
        intoYourRoom(g.e);
        return step(g, Clearing, now), true;
    }
    case Clearing:
        if (busy(g.e) && in < 5) return true;
        if (busy(g.e)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.e, FALSE, TRUE);
        letGo(g);
        ENTITY::SET_ENTITY_HEADING(g.e, g.heading);
        return step(g, Starting, now), true;
    case Starting:
        if (in < 0.4) return true;
        if (game::exists(g.prop)) game::deleteEntity(g.prop);
        g.prop = Entity{};
        if (g_cards) {
            static const char* const kChair[] = {"sit_chair", "sit_chair_drink"}, *const kSofa[] = {"sit_sofa_middle", "sit_sofa_middle_drink"}, *const kStand[] = {"stand_drink", "stand_drink_cellphone"};
            const uint32_t what = util::joaat((g.seat ? g.sofa ? kSofa : kChair : kStand)[g.doing % 2]);
            if (g.seat) TASK::TASK_START_SCENARIO_AT_POSITION(g.e, what, g.on, g.heading, -1, TRUE, TRUE, 0, -1.0f, FALSE);
            else TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g.e, what, -1, TRUE, 0, -1.0f, FALSE);
            return step(g, Checking, now), true;
        }
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g.e, util::joaat(kDo[g.doing % kDos]), -1, TRUE, 0, -1.0f, FALSE);
        return step(g, Checking, now), true;
    case Checking:
        if (in < 1.6) return true;
        if (g_cards) {
            if (!busy(g.e) && g.refused < 3) return ++g.refused, ++g.doing, step(g, Starting, now), true;
            const float off = flat(game::coords(g.e), g.seat ? g.on : g.spot);
            if (busy(g.e) && g.seat && (off > 0.55f || game::coords(g.e).z - g.on.z > 0.18f)) {  // it plays, but they stand beside the chair (seen in the game, 30 Dec): sat down by hand, then
                if (in < 4.0) return true;
                util::log("cards: %s is %.2f m beside the chair, %.2f up", g.name.c_str(), off, game::coords(g.e).z - g.on.z);
                if (!jobs::post("a guest sits down", [e = g.e, at = g.on, hd = g.heading, her = g.her, stand = g.spot] {
                        const bool on = homes::otherSits(e, at, hd, her, stand);
                        for (Guest& o : g_guests) if (o.e == e) {
                            if (on && o.step == Leaving) homes::otherUp(e, stand);  // (the evening ended meanwhile)
                            else if (on) o.held = true;
                            else if (o.step != Leaving) o.seat = false, step(o, Starting, util::now());
                        }
                    })) return true;
                letGo(g);
                g.settled = true, g.refused = 0, g.until = 1e18;
                return step(g, Busy, now), true;
            }
            if (busy(g.e) && !g.settled) util::log("cards: %s %s (%.2f m from the place)", g.name.c_str(), g.seat ? "sits" : "stands", off);
            if (!busy(g.e)) util::log("cards: %s just stands there", g.name.c_str());
            g.settled = true, g.refused = 0, g.until = now + 120 + float(g.doing * 7 % 40);
            return step(g, Busy, now), true;
        }
        if (busy(g.e)) {
            util::log("party: a guest does %s", kDo[g.doing % kDos]);
            g.refused = 0, g.until = now + 45 + (g.doing * 7) % 25;
            return step(g, Busy, now), true;
        }
        util::log("party: %s didn't start", kDo[g.doing % kDos]);
        ++g.doing;
        if (++g.refused >= 4) { g.refused = 0, g.until = now + 20; return step(g, Busy, now), true; }  // just stands there for a bit
        return step(g, Starting, now), true;
    case Busy:
        if (now < g.until) return true;
        g.doing += 1;
        TASK::CLEAR_PED_TASKS(g.e, TRUE, FALSE);
        return step(g, Clearing, now), true;
    case Leaving:
        if (g.until == 0) {  // first out of whatever they were doing
            if (busy(g.e) && in < 4) return true;
            letGo(g);
            walk(g, g_door);
            g.until = now + kOut;
            return true;
        }
        if (game::exists(g.prop)) { game::deleteEntity(g.prop); g.prop = Entity{}; }
        if (now < g.until && flat(game::coords(g.e), g_door) > 0.9f) return true;
        remove(g);
        return false;
    }
    return true;
}
}  // namespace

bool isGuest(const Entity& e) {
    for (const Guest& g : g_guests) if (g.e.a == e.a && g.e.b == e.b) return true;
    return g_making && looksLikeOne(e);  // one that's only just being made isn't on the list yet
}
bool on() { return !g_id.empty() && !g_ending; }
bool cardsOn() { return on() && g_cards; }
bool atCards() { return !g_id.empty() && g_cards; }
bool seatTaken(const Vector3& at) {
    if (atCards()) for (const livein::Spot& s : g_seats) if (s.kind == livein::Kind::Seat && flat(s.at, at) < 0.5f && std::fabs(s.at.z - at.z) < 0.8f) return true;
    return false;
}
std::vector<Player> players() {
    std::vector<Player> v;
    if (cardsOn()) for (const Guest& g : g_guests) if (game::exists(g.e)) v.push_back({g.name, g.bold, g.settled});
    return v;
}
std::string hereId() { return on() ? g_id : std::string(); }
std::string endingId() { return g_ending ? g_id : std::string(); }
int64_t price() { return kPrice; }

// From the phone, at a home of yours that's fit to live in. The answer is what the app shows.
std::string start(const std::string& id, const std::string& label) {
    if (!g_id.empty() || g_starting) return "There's a party on already";
    if (homes::homeHereId() != id) return "Go to " + label + " first: a party needs its host";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Not with the police after you";
    if (const std::string no = homes::cantAfford(kPrice); !no.empty()) return no;
    const bool queued = jobs::post("party", [id, label, mark = parts::held(g_starting)] {  // held till it's done: finding room and paying both take a moment
        Vector3 door{};
        if (homes::homeHereId() != id) return util::notify("Go back inside first: a party needs its host");
        if (!homes::petPlace(id, &door)) return;
        std::vector<Vector3> spots = homes::partySpots(kMost);
        util::log("party: %d places on the floor at %s", int(spots.size()), label.c_str());
        if (spots.size() < 2) return util::notify("There's no room for a party there: clear some floor first");
        std::string how;
        if (!homes::payFor(kPrice, &how)) return util::notify("%s", how.c_str());
        g_spots = spots, g_door = door, g_id = id, g_label = label;
        g_guests.clear(), g_come = 0, g_came = 0, g_failed = 0, g_ending = false, g_making = false;
        ++g_number;
        g_look = int(util::now()) % kLooks;
        note();
        g_started = util::now(), g_next = g_started + 3, g_fun = g_started + 30, g_gone = 0, g_wanted = 0;
        g_cards = false, g_seats.clear();
        util::log("party: started at %s (%s)", label.c_str(), how.c_str());
        career::did("party"), standing::didHere("party");
        util::notify("Party at %s (%s, %s): your friends are on their way", label.c_str(), homes::moneyText(kPrice).c_str(), how.c_str());
        phone::touch();
    });
    if (!queued) { return "Busy just now: try again in a moment"; }
    return "Calling your friends";
}
// Three friends for cards: round your biggest table, that's where most seats are close together. A seat is kept free for you.
std::string cardNight(const std::string& id, const std::string& label, std::function<std::string()> paid) {
    if (!g_id.empty() || g_starting) return "You have guests already";
    if (homes::homeHereId() != id) return "Go home first: they come to where you are";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Not with the police after you";
    const bool queued = jobs::post("card night", [id, label, paid, mark = parts::held(g_starting)] {
        Vector3 door{};
        if (homes::homeHereId() != id) return util::notify("Go back inside first: they come to where you are");
        if (!homes::petPlace(id, &door)) return;
        const Vector3 me = game::coords(game::me());
        std::vector<livein::Spot> chairs, stand, take;
        for (const livein::Spot& s : homes::liveSpots(id)) {
            if (s.kind == livein::Kind::Floor) stand.push_back(s);
            else if (s.kind == livein::Kind::Seat && s.at.z - s.stand.z < 0.9f && std::fabs(s.at.z - me.z) < 2.0f) chairs.push_back(s);
        }
        Vector3 on{};
        const auto gone = [&](const Vector3& at) { return [at](const livein::Spot& s) { return flat(s.at, at) < 0.5f && std::fabs(s.at.z - at.z) < 0.8f; }; };
        if (livein::sitsAt(&on)) chairs.erase(std::remove_if(chairs.begin(), chairs.end(), gone(on)), chairs.end());  // whoever lives with you sits there
        const bool seated = homes::yourSeat(&on);
        if (seated) chairs.erase(std::remove_if(chairs.begin(), chairs.end(), gone(on)), chairs.end());
        size_t most = 0;
        for (const livein::Spot& c : chairs) {
            std::vector<livein::Spot> with;
            for (const livein::Spot& o : chairs) if (flat(o.at, c.at) < 2.2f) with.push_back(o);
            if (with.size() > most) most = with.size(), take = with;
        }
        std::sort(take.begin(), take.end(), [&](const livein::Spot& a, const livein::Spot& b) { return flat(a.at, me) > flat(b.at, me); });  // the one nearest to you stays free
        livein::Spot yours;
        if (take.size() > 1 && !seated) yours = take.back(), take.pop_back();
        if (take.size() > 3) take.resize(3);
        util::log("cards: %zu seats at %s, %zu of them together, %zu for the guests", chairs.size(), label.c_str(), most, take.size());
        if (take.empty()) return util::notify("They need something to sit on: put a few chairs round a table, or a sofa");
        for (const livein::Spot& s : stand) if (take.size() < 2) take.push_back(s);
        for (livein::Spot& s : take) if (s.kind == livein::Kind::Seat) homes::chairOut(&s);  // (before paying: it takes a moment, and the table looks for its guests from then on)
        homes::chairOut(&yours);
        if (const std::string no = paid(); !no.empty()) return homes::chairsBack(), util::notify("%s", no.c_str());
        g_seats = take, g_spots.clear();
        for (const livein::Spot& s : take) g_spots.push_back(s.stand);
        g_door = door, g_id = id, g_label = label, g_cards = true;
        g_guests.clear(), g_come = 0, g_came = 0, g_failed = 0, g_ending = false, g_making = false;
        ++g_number;
        g_look = int(util::now()) % kLooks;
        note();
        g_started = util::now(), g_next = g_started + 2, g_fun = g_started + 60, g_gone = 0, g_wanted = 0;
        util::notify("Card Night at %s: your friends are on their way", label.c_str());
        phone::touch();
    });
    return queued ? "Calling your friends" : "Busy just now: try again in a moment";
}
std::string stop() {
    if (!on()) return "There's no party on";
    windUp(util::now(), "", "you called it a night");
    return "Party's over: everyone's on their way out";
}

void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    static bool looked = false;
    if (!looked) { looked = true; leftOver(); }
    if (g_refund) g_refund = !jobs::post("party money", [] {  // paying waits for the game: never on the main loop
        const std::string where = homes::payBack(kPrice);
        util::notify("Nobody had come to the party, so your money's back%s%s", where.empty() ? "" : " ", where.c_str());
    });
    lateOnes(now);
    if (g_id.empty()) return;
    // Left, taken away by a mission, or swapped to somebody elsewhere: nobody's left behind in an empty house.
    if (homes::stillAt(g_id)) g_gone = 0;
    else if (!g_gone) g_gone = now;
    else if (now - g_gone > 3) {
        if (!g_ending) util::notify(g_cards ? "You left, so Card Night at %s is over" : "You left, so the party at %s is over", g_label.c_str());
        return over("you left");
    }
    if (!g_ending) {
        const bool wanted = PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0;
        if (!wanted) g_wanted = 0;
        else if (!g_wanted) g_wanted = now;
        for (const Guest& g : g_guests) {
            if (!game::exists(g.e) || !(engine::ped::isDown(H(g.e)) || engine::entity::damagedBy(H(g.e), H(game::me())))) continue;
            windUp(now, g_cards ? "Nobody stays for a fight" : "That's the end of the party: nobody stays for a fight", "a guest was hurt");
            break;
        }
        if (g_wanted && now - g_wanted > 2) windUp(now, "The police are after you: everyone's leaving", "wanted");
        if (!g_cards && now - g_started > kLasts) windUp(now, "That was a good party. Everyone's heading home", "time's up");
    }
    if (!g_ending) {
        if (!g_making && g_come < int(g_spots.size()) && now >= g_next) bringOne(now);
        if (g_guests.empty() && !g_making && g_come >= int(g_spots.size()) && g_failed >= g_come) {
            return over("nobody came");
        }
        if (now >= g_fun && !g_guests.empty()) g_fun = now + 30, needs::fun(5);
    }
    for (size_t i = 0; i < g_guests.size();) {
        if (tend(g_guests[i], now)) ++i;
        else g_guests.erase(g_guests.begin() + long(i));
    }
    if (g_ending && g_guests.empty() && !g_making) over("everyone went home");
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "stop") return stop();
    if (sub == "long") { g_started = util::now() - kLasts; return "time's up"; }
    if (sub == "hand") {  // hand N: guest N sits down by hand (tests)
        const size_t k = size_t(atoi(arg.c_str()));
        if (k >= g_guests.size() || k >= g_seats.size() || !game::exists(g_guests[k].e)) return "no such guest";
        Guest& g = g_guests[k];
        const livein::Spot s = g_seats[k];
        g.seat = true, g.on = s.at, g.heading = s.heading;
        letGo(g), step(g, Busy, util::now()), g.until = 1e18;
        jobs::post("a guest by hand", [e = g.e, s, her = g.her] { const bool on = homes::otherSits(e, s.at, s.heading, her, s.stand); for (Guest& o : g_guests) if (o.e == e) o.held = on; });
        return util::fmt("%s sits at %.2f %.2f %.2f", g.name.c_str(), s.at.x, s.at.y, s.at.z);
    }
    int busyNow = 0;
    for (const Guest& g : g_guests) busyNow += game::exists(g.e) && busy(g.e);
    return g_id.empty() ? std::string("no party") : util::fmt("party at %s: %d guests, %d dancing or drinking, %.0f s in", g_label.c_str(), int(g_guests.size()), busyNow, util::now() - g_started);
}
}  // namespace party
