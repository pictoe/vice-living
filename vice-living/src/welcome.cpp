// Vice Living - the first words (v1.22). Somebody who just put the mod in had no sign in the game that it's there, or where its apps are.
// So, once: where they are and how to begin; and for who has played before, once a version, what's new. welcome.ini remembers it.
#include "kerosene.h"
#include "parts.h"
#include "story.h"

namespace homes { int mine(); }
namespace biz { int mine(); }
namespace garage { int mine(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); bool phoneHere(); }

namespace welcome {
namespace {
constexpr const char* kVersion = "1.22";
constexpr const char* kNew = "New in Vice Living 1.22, in the Boutique: whole Outfits, Get the Look (buy what somebody near you is wearing), and Salon & Tattoos.";
constexpr const char* kFirst = "Vice Living is on your phone: homes, cars, furniture, businesses, clothes and pets. Open it and press Down past the last row to find the apps.";
constexpr const char* kThen = "Short on cash? Real Estate has motel rooms by the night, and a first home on a loan. Go there from the app, and use E (D-pad right) at the door.";
util::Ini g_ini;
bool g_loaded = false;
double g_since = 0, g_second = 0;
std::wstring path() { return util::dataDir() + L"welcome.ini"; }
void say() {
    const bool fresh = homes::mine() + biz::mine() + garage::mine() == 0 && g_ini.get("told").empty();
    util::log("welcome: %s", fresh ? "new here" : "what's new");
    bank::tell("Vice Living", fresh ? kFirst : kNew, "");
    if (fresh) g_second = util::now() + 25;
    g_ini.set("told", kVersion);
    g_ini.save(path(), "# Vice Living: which version has said hello\n");
}
}  // namespace

void tick(double now) {
    if (g_second > 0 && now > g_second && !story::on()) g_second = 0, bank::tell("Vice Living", kThen, "");
    static double next = 0;
    if (now < next) return;
    next = now + 2;
    if (!g_loaded) g_loaded = true, g_ini.load(path());
    if (g_ini.get("told") == kVersion) { next = now + 3600; return; }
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
