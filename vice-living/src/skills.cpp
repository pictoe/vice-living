// Vice Living - skills (v1.26): what you do at home and at work, you get better at. Jason and Lucia each have four, from nothing to level 5,
// and every level is worth a little something. They belong to the needs (needs.cpp) and are turned off together with them.
//
//   Cooking      meals you cook                                    Food lasts longer
//   Fitness      workouts                                          Sleep lasts longer
//   Handiness    repairs in fixer-uppers, jobs on project cars     parts for project cars cost less
//   People       chats with your neighbor, parties, deliveries     customers pay you a little more on a shift
//
// At most 40 points a skill and day of the game's calendar: level 1 is a day or two away, level 5 some weeks. One file, skills.ini.
#include "worlds.h"
#include "kerosene.h"

#include <algorithm>

namespace needs { bool on(); std::string who(); bool bored(); }
namespace economy { int dateNumber(); }
namespace phone { void touch(); }

namespace skills {
namespace {
constexpr int kDaily = 40, kTop = 5;
constexpr int kNeed[kTop + 1] = {0, 50, 150, 300, 500, 750};  // points for each level
struct Skill { const char* key; const char* name; const char* how; const char* gain; int each; };  // gain: what it's worth, with EACH a level
const Skill kSkills[] = {
    {"cooking", "Cooking", "Cook at a stove", "Food lasts %d%% longer", 8},
    {"fitness", "Fitness", "Work out at home", "Sleep lasts %d%% longer", 8},
    {"handy", "Handiness", "Repair a fixer-upper, or a project car yourself", "Parts for project cars cost %d%% less", 5},
    {"people", "People", "Chat with your neighbor, throw a party, bring customers their orders", "Shifts pay %d%% more", 2},
};
struct Deed { const char* kind; int skill, points; };
const Deed kDeeds[] = {{"stove", 0, 10}, {"treadmill", 1, 10}, {"benchpress", 1, 10}, {"bike", 1, 10}, {"dumbbell", 1, 6},
                       {"repair", 2, 8}, {"carfix", 2, 10}, {"chat", 3, 6}, {"party", 3, 15}, {"delivery", 3, 3}, {"counter", 3, 2}};
util::Ini g_ini;
bool g_read = false;
std::wstring file() { return worlds::dir() + L"skills.ini"; }
void load() { if (!g_read) g_read = true, g_ini.load(file()); }
void save() { g_ini.save(file(), "# Vice Living: what Jason and Lucia are good at, in points\n"); }
int points(const std::string& who, int k) { return std::clamp(g_ini.geti(who + "." + kSkills[k].key, 0), 0, kNeed[kTop]); }
int levelOf(int points) {
    int l = 0;
    while (l < kTop && points >= kNeed[l + 1]) ++l;
    return l;
}
int find(const char* key) {
    for (int k = 0; k < int(std::size(kSkills)); ++k) if (!strcmp(kSkills[k].key, key)) return k;
    return -1;
}
void add(const std::string& who, int k, int by) {
    const int had = points(who, k), now = std::clamp(had + by, 0, kNeed[kTop]);
    if (had == now) return;
    g_ini.seti(who + "." + kSkills[k].key, now), save(), phone::touch();
    util::log("skills: %s: %s %d -> %d (level %d)", who.c_str(), kSkills[k].key, had, now, levelOf(now));
    if (levelOf(now) > levelOf(had))
        util::notify("%s is level %d now: %s", kSkills[k].name, levelOf(now), util::fmt(kSkills[k].gain, levelOf(now) * kSkills[k].each).c_str());
}
}  // namespace

// What a skill of whoever you are is worth now, in percent (0 when needs are off).
int worth(const char* key) {
    const int k = find(key);
    if (k < 0 || !needs::on()) return 0;
    const std::string who = needs::who();
    if (who.empty()) return 0;
    load();
    return levelOf(points(who, k)) * kSkills[k].each;
}
void did(const std::string& kind) {  // something was done that one of them learns from
    if (!needs::on()) return;
    const std::string who = needs::who();
    if (who.empty()) return;
    load();
    for (const Deed& d : kDeeds) {
        if (kind != d.kind) continue;
        const std::string day = std::to_string(economy::dateNumber()), key = "today." + who + "." + kSkills[d.skill].key, was = g_ini.get(key);
        const size_t colon = was.find(':');
        const int today = colon != std::string::npos && was.substr(0, colon) == day ? atoi(was.c_str() + colon + 1) : 0, by = std::min(needs::bored() ? (d.points + 1) / 2 : d.points, kDaily - today);
        if (by <= 0) return;
        g_ini.set(key, day + ":" + std::to_string(today + by));
        return add(who, d.skill, by);
    }
}
std::string json() {  // [[name, level, percent of the way to the next, what it's worth now or how to learn it], ...]
    const std::string who = needs::on() ? needs::who() : "";
    if (who.empty()) return "[]";
    load();
    std::string s;
    for (int k = 0; k < int(std::size(kSkills)); ++k) {
        const int p = points(who, k), l = levelOf(p);
        s += util::fmt("%s[\"%s\",%d,%d,\"%s\",\"%s\"]", s.empty() ? "" : ",", kSkills[k].name, l, l >= kTop ? 100 : (p - kNeed[l]) * 100 / (kNeed[l + 1] - kNeed[l]),
                       l ? util::fmt(kSkills[k].gain, l * kSkills[k].each).c_str() : "", kSkills[k].how);
    }
    return "[" + s + "]";
}
std::string lab(const std::string& sub, const std::string& arg) {  // skills [did KIND | cooking|fitness|handy|people POINTS | forget]
    load();
    const std::string who = needs::who();
    if (who.empty()) return "skills: you're neither of them";
    if (sub == "did") did(arg);
    if (sub == "forget") for (const Skill& s : kSkills) g_ini.set(who + "." + s.key, ""), g_ini.set("today." + who + "." + s.key, "");
    if (const int k = find(sub.c_str()); k >= 0) g_ini.seti(who + "." + sub, atoi(arg.c_str()));
    if (!sub.empty() && sub != "did") save(), phone::touch();
    std::string s = "skills: " + who + ":";
    for (int k = 0; k < int(std::size(kSkills)); ++k) s += util::fmt(" %s %d (level %d, %d%%)", kSkills[k].key, points(who, k), levelOf(points(who, k)), worth(kSkills[k].key));
    return s;
}
}  // namespace skills
