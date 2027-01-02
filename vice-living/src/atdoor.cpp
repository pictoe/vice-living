// Vice Living - the door of your own bar or club (v1.31): see atdoor.h.
//
// While a program of yours is on (night.cpp, 8 PM to 2 AM), stand outside at the door of the place and press E: eight come up to you, one after the
// other, and a few of them wait in line. Tap: in you go. Hold: not tonight. What they say and what you see is all you have to go by:
//   most are fine, and every one of them makes the night fuller. A full house is full: whoever you still let in makes others leave
//   three names are on tonight's list (the prompt says them). Somebody who says they're on it may not be
//   some have had too many already, or carry something heavy: let in, they spoil the evening, most of the time
//   money to get past the line is money; the others in line have eyes, though
// How you did it counts for the place's stars at the end of the night, next to all the rest. Once a night.
//
// Also at a place you can't go into: the line is outside. They come from down the street and go in at the door, where they're taken away. Three in line
// and two on their way at most. Over when you leave the door, get into a car, are wanted or hurt, or when the night is.
#include "atdoor.h"
#include "config.h"
#include "counter.h"
#include "doors.h"
#include "engine.h"
#include "night.h"
#include "parts.h"
#include "story.h"

#include <algorithm>
#include <cmath>

namespace economy { int chance(int n); }
namespace phone { void touch(); }
namespace homes {
std::string moneyText(int64_t v);
bool policeAfterYou();
bool groundHit(Vector3 a, Vector3 b, Vector3* at);
bool solidHit(Vector3 a, Vector3 b, Vector3* at);
}
namespace biz { int placeOfDoor(const Vector3& p); std::string placeName(int i); Vector3 whereIs(int i); bool onJob(); void counterDone(int i, int64_t earned, int rating); }

namespace atdoor {
namespace {
constexpr int kPeople = 8, kLine = 3, kAll = 5;      // in a night; waiting at once; with those on their way in or off
constexpr double kPatience = 40;                     // at the front: then they go somewhere else
enum What { Fine, Group, Listed, Liar, Drunk, Bribe, Heavy, Writer, Again, kWhats };
enum Step { Coming, Waiting, In, Off };
struct Person { Ped e{}; What what = Fine; int many = 1, place = 0; Step step = Coming; double since = 0, asked = 0; bool turned = false, argued = false; std::string text; };
struct Door { bool on = false; int place = -1, come = 0, in = 0, off = 0, name = 0, failed = 0; int64_t money = 0; Vector3 stand{}, way{}, from{}, line[kLine]{}; double next = 0; std::string list[3]; } g;
std::vector<Person> g_all;
int g_nr = 0, g_force = -1;
bool g_busy = false, g_making = false;
double g_tick = 0;
constexpr const char* kLooks[] = {"a_f_y_aa_nightlife_casual_mixed_mid_00", "a_m_y_aa_nightlife_casual_mixed_mid_00", "a_f_y_aa_localnightlife_casual_mixed_mid_00", "a_m_y_aa_localnightlife_casual_mixed_mid_00",
                                  "a_f_y_aa_hiphop_casual_mixed_mid_00", "a_m_y_aa_hiphop_casual_mixed_mid_00", "a_f_y_kl_genpop_casual_mixed_mid_00", "a_m_y_aa_genpop_casual_mixed_mid_00"};
constexpr const char* kNames[] = {"Kayla", "Marcus", "Dana", "Andre", "Bianca", "Trey", "Simone", "Luis", "Nadia", "Cole", "Jasmine", "Dominic", "Renee", "Malik", "Tess", "Hector"};  // she and he by turns, as in kLooks

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool ok(const Ped& e) { return game::exists(e) && !ENTITY::IS_ENTITY_DEAD(e) && !engine::ped::isDown(H(e)); }
bool outside() { return INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()) == 0 && !PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE); }
void go(const Ped& e, const Vector3& to) { TASK::TASK_GO_TO_COORD_ANY_MEANS(e, to, 1.0f, Entity{}, FALSE, 0, -1.f); }
bool clear(const Vector3& a, const Vector3& b) { return !homes::solidHit(game::vec(a.x, a.y, a.z + 0.9f), game::vec(b.x, b.y, b.z + 0.9f), nullptr); }
bool ground(float x, float y, float z, Vector3* at) { return homes::groundHit(game::vec(x, y, z + 1.6f), game::vec(x, y, z - 2.2f), at); }
Person* front() {
    for (Person& p : g_all) if (p.place == 0 && p.step == Waiting && ok(p.e)) return &p;
    return nullptr;
}
std::string listText() { return g.list[0] + ", " + g.list[1] + ", " + g.list[2]; }

// The door you're standing at: the nearest real one of that place within reach, else (a place you can't go into) the front of its building
// (a place on the map is a point; the way in of a club can be 40 m off, round the corner: its own doors share its interior)
bool doorFound(const Vector3& me, int place, Vector3* at) {
    std::vector<doors::Door> all;
    for (const doors::Door& d : doors::around(me, 5.f)) {
        if (!d.placed || std::fabs(d.at.z - me.z) > 2.5f) continue;
        if (biz::placeOfDoor(d.at) == place) return *at = d.at, true;
        const int in = INTERIOR::GET_INTERIOR_AT_COORDS(d.at);
        if (!in) continue;
        if (all.empty()) all = doors::around(me, 60.f);
        for (const doors::Door& o : all)
            if (o.placed && INTERIOR::GET_INTERIOR_AT_COORDS(o.at) == in && biz::placeOfDoor(o.at) == place) return *at = d.at, true;
    }
    // none: the front of the building, when it's right between you and the place on the map
    if (biz::placeOfDoor(me) != place) return false;
    const Vector3 mark = biz::whereIs(place);
    const float n = std::hypot(mark.x - me.x, mark.y - me.y);
    Vector3 hit;
    if (n < 1.f || !homes::solidHit(game::vec(me.x, me.y, me.z + 0.2f), game::vec(me.x + (mark.x - me.x) / n * 3.2f, me.y + (mark.y - me.y) / n * 3.2f, me.z + 0.2f), &hit)) return false;
    return *at = game::vec(hit.x - (mark.x - me.x) / n * 0.4f, hit.y - (mark.y - me.y) / n * 0.4f, me.z - 1.f), true;
}
bool doorHere(const Vector3& me, int place, Vector3* at) {  // (asked with every prompt: looked for again once a second, or when you've moved)
    static struct { double when = -10; Vector3 me{}, at{}; int place = -2; bool is = false; } s;
    if (const double now = util::now(); now - s.when > 1 || s.place != place || flat(s.me, me) > 0.7f) s.when = now, s.me = me, s.place = place, s.is = doorFound(me, place, &s.at);
    return *at = s.at, s.is;
}
// Where they stand in line, and where they come from: away from the door, over ground that's level and free
bool layout(const Vector3& me) {
    const float floor = me.z - 1.f;
    float dx = me.x - g.way.x, dy = me.y - g.way.y;
    const float n = std::hypot(dx, dy), look = game::heading(game::me());
    const float base = n > 0.8f ? std::atan2(-dx, dy) : look;
    for (const float off : {0.f, 0.5f, -0.5f, 1.f, -1.f, 1.5f, -1.5f, 2.1f, -2.1f}) {
        const float a = base + off, x = -std::sin(a), y = std::cos(a);
        bool free = true;
        Vector3 last = game::vec(me.x, me.y, floor);
        for (int k = 0; free && k < kLine; ++k) {
            const float d = 1.75f + 1.25f * k;
            free = ground(me.x + x * d, me.y + y * d, floor, &g.line[k]) && std::fabs(g.line[k].z - last.z) < 0.5f && clear(last, g.line[k]);
            last = g.line[k];
        }
        if (!free) continue;
        float most = 0;
        for (int k = 0; k < 16; ++k) {  // from down the street: the farthest spot they can walk in from
            const float b = a + (k % 2 ? -1.f : 1.f) * float((k + 1) / 2) * 0.25f;
            for (const float d : {22.f, 17.f, 12.f, 8.f}) {
                Vector3 p;
                if (d <= most || !ground(g.line[kLine - 1].x - std::sin(b) * d, g.line[kLine - 1].y + std::cos(b) * d, floor, &p) || std::fabs(p.z - floor) > 1.2f || !clear(g.line[kLine - 1], p)) continue;
                most = d, g.from = p;
                break;
            }
        }
        if (most > 0) return util::log("atdoor: they line up %.0f degrees off, and come from %.0f m away", off * 57.3f, most), true;
        WAIT(0);
    }
    return false;
}
std::string words(Person& p, bool she) {
    static const char* const two[] = {"\"Hi! Two, please.\"", "\"Evening. It's the two of us.\"", "\"We heard the music from the corner. Two?\""};
    static const char* const one[] = {"\"Just me tonight.\"", "\"Hey. Is it any good in there?\"", "\"My friends are inside already.\""};
    static const char* const four[] = {"\"There are four of us. Is there still room?\"", "\"Four, please. We've been looking forward to this all week.\""};
    const auto any = [](const auto& l) { return std::string(l[size_t(economy::chance(int(std::size(l))))]); };
    switch (p.what) {
    case Fine: p.many = economy::chance(3) == 0 ? 4 : 1 + economy::chance(2); return p.many == 4 ? any(four) : p.many == 2 ? any(two) : any(one);
    case Group: p.many = 9; return "\"There are nine of us. It's a birthday!\"";
    case Listed: p.many = 2; return "\"I'm on the list. " + g.list[size_t(economy::chance(3))] + ", plus one.\"";
    case Liar: {
        std::string n;
        do n = kNames[size_t(economy::chance(int(std::size(kNames) / 2)) * 2 + (she ? 0 : 1))]; while (n == g.list[0] || n == g.list[1] || n == g.list[2]);
        p.many = 2;
        return "\"I'm on the list. " + n + ", plus one.\"";
    }
    case Drunk: p.many = 1; return economy::chance(2) ? "\"Heeey, boss! I'm fine. Totally fine.\" They hold on to the wall." : "\"Is this... is this the one with the music?\" You smell it from here.";
    case Bribe: p.many = 2; return "\"We don't do lines. There's a hundred in it for you.\"";
    case Heavy: p.many = 1; return "\"Evening.\" Something heavy is tucked into the waistband.";
    case Writer: p.many = 1; return "\"I write about nights like this one. Mind if I have a look?\"";
    case Again: p.many = 1; return "\"You threw me out once. I've learned my lesson. Honest.\"";
    default: return "";
    }
}
void drop(Person& p) { if (game::exists(p.e)) game::deleteEntity(p.e); p.e = Ped{}; }
void letGo(Person& p) {  // off they go, and the game has one more passer-by
    if (!game::exists(p.e)) return;
    engine::ped::clearTasks(H(p.e), false), go(p.e, g.from), p.step = Off, p.since = util::now(), p.place = -1;
}
void lineUp() {  // whoever is in line: first, second, third, without a gap
    int k = 0;
    for (Person& q : g_all) {
        if (q.step != Coming && q.step != Waiting) continue;
        const int place = std::min(k++, kLine - 1);
        if (q.place == place) continue;
        q.place = place, q.step = Coming, q.turned = false, q.since = util::now(), go(q.e, g.line[place]);
    }
}
void over(const char* why, bool say) {
    if (!g.on) return;
    util::log("atdoor: over (%s): %d came, %d let in, %d sent away, name %+d, %lld taken", why, g.come, g.in, g.off, g.name, (long long)g.money);
    if (g.in + g.off > 0) {
        night::doorDone(g.place, g.name >= 4 ? 1 : g.name <= -3 ? -1 : 0);
        if (g.money > 0) biz::counterDone(g.place, g.money, 0);
        if (say) util::notify("The line is gone: %d let in, %d sent away%s. %s", g.in, g.off, g.money ? (", " + homes::moneyText(g.money) + " in your pocket").c_str() : "",
                              g.name >= 4 ? "They'll talk about your door, and they'll say good things" : g.name <= -3 ? "People have things to say about your door" : "The rest is up to your people");
    } else if (say) util::notify("You left the door");
    for (Person& p : g_all) if (p.step == Coming || p.step == Waiting) letGo(p);
    const Vector3 from = g.from;  // (they still walk there)
    g = Door{}, g.from = from, ++g_nr, phone::touch();
}
void come(double now) {
    const int nr = g_nr, nth = g.come;
    g_making = true, ++g.come, g.next = now + 4 + economy::chance(5);
    const std::shared_ptr<bool> mark(new bool(true), [](bool* m) { if (*m) g_making = false; delete m; });
    const bool sent = jobs::post("somebody at the door", [=] {
        Person p;
        const int w = economy::chance(100);
        p.what = g_force >= 0 ? What(g_force) : w < 40 ? Fine : w < 50 ? Group : w < 60 ? Listed : w < 70 ? Liar : w < 80 ? Drunk : w < 86 ? Bribe : w < 92 ? Heavy : w < 96 ? Writer : Again;
        g_force = -1;
        int look = economy::chance(int(std::size(kLooks)));
        p.text = words(p, look % 2 == 0);
        if (p.what == Listed)  // (whose name it is: a woman's or a man's)
            for (size_t k = 0; k < std::size(kNames); ++k) if (p.text.find(kNames[k]) != std::string::npos) look = look / 2 * 2 + int(k % 2);
        const uint64_t key = util::modelKey(kLooks[look]);
        std::string why = "their model didn't load";
        const float hd = std::atan2(-(g.line[0].x - g.from.x), g.line[0].y - g.from.y);
        const bool made = game::loadModel(key, 6000) && config::person(key, game::vec(g.from.x, g.from.y, g.from.z + 0.05f), hd, &p.e, &why);
        *mark = g_making = false;
        if (nr != g_nr) { if (made) game::deleteEntity(p.e); return; }
        if (!made) { ++g.failed, --g.come; return util::log("atdoor: nobody came: %s", why.c_str()); }
        parts::made(p.e.a, p.e.b, key);
        engine::entity::keep(H(p.e)), engine::ped::ignoreEvents(H(p.e));
        ENTITY::SET_ENTITY_VISIBLE(p.e, TRUE);
        p.place = std::min(int(std::count_if(g_all.begin(), g_all.end(), [](const Person& q) { return q.step == Coming || q.step == Waiting; })), kLine - 1), p.since = util::now();
        go(p.e, g.line[p.place]);
        g_all.push_back(p);
        util::log("atdoor: %d of %d comes: kind %d, %d people", nth + 1, kPeople, p.what, p.many);
    });
    if (!sent) *mark = g_making = false, --g.come;
}
void answer(Person& p, bool in) {
    const int full = night::fullNow();
    std::string say;
    int lost = 0;
    if (in) {
        ++g.in;
        int more = p.many;
        if (full + more > 100) lost += 4, --g.name, say = "It's too full inside: some are leaving again";  // (100 is a full house)
        switch (p.what) {
        case Fine: if (say.empty()) ++g.name; break;
        case Group: if (say.empty()) g.name += 2, say = "Nine people sing on their way in"; break;
        case Listed: ++g.name; break;
        case Liar: --g.name, say = "The real one is going to ask about that"; break;
        case Drunk: if (economy::chance(100) < 70) lost += 8, --g.name, say = "You hear a glass break before the door is shut"; break;
        case Bribe: g.money += 100, --g.name, say = "The others in line saw that"; break;
        case Heavy: if (economy::chance(100) < 65) lost += 12, g.name -= 2, say = "Somebody screams inside. Your people get them out again"; break;
        case Writer: g.name += 3, say = "\"Thank you. I'll be kind.\""; break;
        case Again: if (economy::chance(100) < 35) lost += 8, say = "They haven't learned a thing"; else ++g.name, say = "They shake your hand"; break;
        default: break;
        }
        night::fromDoor(g.place, more, lost);
        engine::ped::clearTasks(H(p.e), false), go(p.e, g.way), p.step = In, p.since = util::now(), p.place = -1;
    } else {
        if (p.what == Heavy && !std::exchange(p.argued, true) && economy::chance(100) < 50) { p.asked = util::now(); return util::notify("\"Do you know who I am?\" They don't move."); }
        ++g.off;
        switch (p.what) {
        case Fine: if (full + p.many <= 100) --g.name, say = "\"But there's room!\""; else ++g.name, say = "\"Full already? Next time we'll be early.\""; break;
        case Group: if (full + p.many <= 100) g.name -= 2, say = "\"On a birthday?\""; else ++g.name; break;
        case Listed: g.name -= 2, say = "\"My name is right there!\""; break;
        case Liar: ++g.name, say = "\"Worth a try.\""; break;
        case Drunk: ++g.name, say = "They wave to you and go home"; break;
        case Bribe: ++g.name, say = "The others in line like that"; break;
        case Heavy: g.name += 2, say = "They spit on the ground and go"; break;
        case Writer: g.name -= 3, say = "\"That's going to be a short article.\""; break;
        case Again: say = "\"Fair enough.\""; break;
        default: break;
        }
        letGo(p);
    }
    util::log("atdoor: kind %d %s, %d%% full now, name %+d, %d lost", p.what, in ? "let in" : "sent away", night::fullNow(), g.name, lost);
    if (!say.empty()) util::notify("%s", say.c_str());
    lineUp();
}
void begin(int place, const Vector3& me) {
    jobs::post("your door", [=, busy = parts::held(g_busy)] {
        if (g.on) return;
        for (Person& p : g_all) drop(p);
        g_all.clear(), g = Door{}, ++g_nr;
        if (!doorHere(me, place, &g.way)) return;
        g.stand = me, g.place = place;
        if (!layout(me)) return util::notify("There's no room for a line here: stand a little further from the wall");
        for (int k = 0; k < 3; ++k) do g.list[k] = kNames[size_t(economy::chance(int(std::size(kNames))))]; while ((k > 0 && g.list[k] == g.list[0]) || (k > 1 && g.list[k] == g.list[1]));
        g.on = true, g.next = util::now() + 1;
        ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(g.line[0].x - me.x), g.line[0].y - me.y));
        vh::invoke<void>(0x19A22EB794602C16ull, 0.30f, -0.06f);  // _CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH: over your shoulder, at who comes up to you
        util::log("atdoor: at %s: stand %.1f %.1f %.1f, the door %.1f %.1f, they come from %.1f %.1f, list %s", biz::placeName(place).c_str(), me.x, me.y, me.z, g.way.x, g.way.y, g.from.x, g.from.y, listText().c_str());
        util::notify("The door is yours. On tonight's list: %s", listText().c_str());
    });
}
}  // namespace

bool on() { return g.on; }
bool isThem(const Entity& e) {
    for (const Person& p : g_all) if (p.e.a == e.a && p.e.b == e.b) return true;
    return false;
}
bool spot(const Vector3& me, Vector3* at, float* radius, std::string* label, std::string* tap, std::string* hold) {
    if (g_busy) return false;
    if (g.on) {
        const Person* p = front();
        if (!p) return false;
        *at = game::coords(p->e), *radius = 4.f, *label = p->text, *tap = "In you go", *hold = "Not tonight";
        if (p->what == Listed || p->what == Liar) *label += " On it: " + listText();
        return true;
    }
    const int place = night::doorOpen();
    if (place < 0 || !outside() || story::on() || biz::onJob() || counter::on()) return false;
    Vector3 way;
    if (!doorHere(me, place, &way)) return false;
    *at = game::vec(way.x, way.y, me.z), *radius = flat(way, me) + 0.5f, *label = biz::placeName(place) + util::fmt(", %d%% full", night::fullNow()), *hold = "";
    *tap = config::may(config::People) ? "Stand at the door" : "Nobody in line: see Playing on a Server";
    return true;
}
void use(bool hold) {
    if (g.on) { if (Person* p = front()) answer(*p, !hold); return; }
    if (hold || g_busy || !config::may(config::People)) return;
    if (const int place = night::doorOpen(); place >= 0) begin(place, game::coords(game::me()));
}
void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.25;
    if (!g.on && g_all.empty()) return;
    const Ped me = game::me();
    if (!game::exists(me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) { over("somebody else now", false); for (Person& p : g_all) drop(p); g_all.clear(); return; }
    const Vector3 at = game::coords(me);
    if (g.on && !g_busy) {
        if (night::doorOpen() != g.place) over("the night is over", true);
        else if (flat(at, g.stand) > 6.f || !outside()) over("you left", true);
        else if (homes::policeAfterYou() || ENTITY::IS_ENTITY_DEAD(me) || story::on()) over("police or worse", false);
    }
    if (g.on)
        for (const Person& p : g_all)
            if (game::exists(p.e) && engine::entity::damagedBy(H(p.e), H(me))) { night::fromDoor(g.place, 0, 20), g.name -= 6, util::notify("Nobody stands in line for that"), over("somebody was hurt", false); break; }
    for (size_t i = 0; i < g_all.size();) {
        Person& p = g_all[i];
        const double in = now - p.since;
        bool gone = !game::exists(p.e);
        if (!gone && engine::ped::isDown(H(p.e))) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&p.e)), p.e = Ped{}, gone = true;  // a car, or whatever: not your doing
        if (!gone && p.step == Coming) {
            const Vector3 q = game::coords(p.e), to = g.line[p.place];
            if (flat(q, to) < 0.7f || (in > 16 && flat(q, to) < 2.5f)) p.step = Waiting, p.since = p.asked = now, TASK::CLEAR_PED_TASKS(p.e, TRUE, FALSE), TASK::TASK_TURN_PED_TO_FACE_ENTITY(p.e, me, -1, 0.f, 0.f, 0.f);
            else if (in > 28) util::log("atdoor: one didn't get here"), letGo(p);
        } else if (!gone && p.step == Waiting && p.place == 0) {
            if (now - p.asked > kPatience) { --g.name, ++g.off, util::notify("\"Never mind. We'll go somewhere else.\""), letGo(p); }
        } else if (!gone && p.step == In) gone = flat(game::coords(p.e), g.way) < 1.1f || in > 9;
        else if (!gone && p.step == Off) gone = flat(game::coords(p.e), g.from) < 2.f || in > 26 || (in > 8 && !ENTITY::IS_ENTITY_ON_SCREEN(p.e));
        if (gone) { drop(p), g_all.erase(g_all.begin() + long(i)); continue; }
        ++i;
    }
    if (!g.on || g_busy) return;
    lineUp();
    const int line = int(std::count_if(g_all.begin(), g_all.end(), [](const Person& p) { return p.step == Coming || p.step == Waiting; }));
    if (g.failed >= 3) return over("nobody can be made", true);
    if (g.come >= kPeople && line == 0 && !g_making) return over("that was all", true);
    if (g.come < kPeople && line < kLine && int(g_all.size()) < kAll && !g_making && now >= g.next) come(now);
}
void close() { over("the night is over", true); }  // night.cpp: before it counts the night
std::string lab(const std::string& sub, const std::string& arg) {  // door go | door in | door off | door next KIND | door over | door
    if (sub == "go") use(false);
    else if (sub == "in") use(false);
    else if (sub == "off") use(true);
    else if (sub == "next") g_force = std::clamp(atoi(arg.c_str()), 0, int(kWhats) - 1);
    else if (sub == "over") over("lab", true);
    else if (sub == "walk") { Vector3 to{}; if (sscanf(arg.c_str(), "%f %f %f", &to.x, &to.y, &to.z) == 3) TASK::TASK_GO_TO_COORD_ANY_MEANS(game::me(), to, 1.6f, Entity{}, FALSE, 0, -1.f); }  // you, over there on foot
    Vector3 at{}; float r = 0; std::string label, tap, hold;
    const bool asks = spot(game::coords(game::me()), &at, &r, &label, &tap, &hold);
    std::string s = util::fmt("on %d, place %d, %d came, %d in, %d off, name %+d, %lld, open %d (%d%% full), list %s; prompt %d '%s' [%s/%s];", g.on, g.place, g.come, g.in, g.off, g.name, (long long)g.money, night::doorOpen(), night::fullNow(), listText().c_str(), asks,
                              label.c_str(), tap.c_str(), hold.c_str());
    for (const Person& p : g_all) s += util::fmt(" kind %d step %d place %d at %.1f m;", p.what, p.step, p.place, game::exists(p.e) ? flat(game::coords(p.e), game::coords(game::me())) : -1.f);
    return s;
}
}  // namespace atdoor
