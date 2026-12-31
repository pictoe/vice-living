// Vice Living - the first words (v1.22). Somebody who just put the mod in had no sign in the game that it's there, or where its apps are.
// So, once: where they are and how to begin; and for who has played before, once a version, what's new. welcome.ini remembers it.
#include "kerosene.h"
#include "parts.h"
#include "story.h"
#include "backup.h"

namespace homes { int mine(); }
namespace biz { int mine(); }
namespace garage { int mine(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); bool phoneHere(); }

namespace welcome {
namespace {
constexpr const char* kVersion = "1.29";
constexpr const char* kNew = "New in Vice Living 1.29: feelings and evenings together at home, Card Night with friends, work the counter of your own places, Clean-Up in Underworld, and needs that matter in Hard mode.";
constexpr const char* kFirst = "Vice Living is on your phone: homes, cars, furniture, businesses, clothes and pets. Open it and press Down past the last row to find the apps.";
constexpr const char* kThen = "Short on cash? Real Estate has motel rooms by the night, and a first home on a loan. Go there from the app, and use E (D-pad right) at the door.";
constexpr const char* kBack = "Your homes, cars and businesses from before are still there, in the copy Vice Living keeps. Open Real Estate and press Bring My Things Over.";
constexpr const char* kHere = "Your homes, cars and businesses are here again.";
util::Ini g_ini;
bool g_loaded = false;
bool g_here = false;  // your things came over at this start: said, whatever was said before
double g_since = 0, g_second = 0;
std::wstring path() { return util::dataDir() + L"welcome.ini"; }
void say() {
    const bool fresh = homes::mine() + biz::mine() + garage::mine() == 0 && g_ini.get("told").empty();
    util::log("welcome: %s", fresh ? "new here" : "what's new");
    const bool before = fresh && backup::found();
    bank::tell("Vice Living", backup::brought() ? kHere : before ? kBack : fresh ? kFirst : kNew, "");
    if (fresh && !before) g_second = util::now() + 25;
    g_ini.set("told", kVersion), g_here = false;
    g_ini.save(path(), "# Vice Living: which version has said hello\n");
}
}  // namespace

void tick(double now) {
    if (g_second > 0 && now > g_second && !story::on()) g_second = 0, bank::tell("Vice Living", kThen, "");
    static double next = 0;
    if (now < next) return;
    next = now + 2;
    if (!g_loaded) g_loaded = true, g_here = backup::brought(), g_ini.load(path());
    if (g_ini.get("told") == kVersion && !g_here) { next = now + 3600; return; }
    const Ped me = game::me();
    // Out in the world, nothing going on, for half a minute; and the apps are really on the phone: without VISE the start-up
    // check (phone.cpp) says what's missing, and this waits for a day they are.
    if (!bank::phoneHere() || !parts::settled() || !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) { g_since = 0; return; }
    if (g_since == 0) { g_since = now; return; }
    if (now - g_since > 30) say();
}
std::string lab(const std::string& sub, const std::string&) {
    if (sub == "now") { g_ini.set("told", ""), say(); return "said"; }
    if (sub == "off") { g_loaded = true, g_ini.set("told", kVersion), g_ini.save(path(), "# Vice Living: which version has said hello\n"); return "said already"; }
    return util::fmt("told %s; yours: %d homes, %d businesses, %d cars", g_ini.get("told", "nobody").c_str(), homes::mine(), biz::mine(), garage::mine());
}
}  // namespace welcome
