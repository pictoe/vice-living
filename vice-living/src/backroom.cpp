// Vice Living - a back room (v1.30): see backroom.h. Businesses, cards, dirty money and heat each had a life of their own: this is where they
// meet. Any restaurant, bar or club of yours can have one. Every night it makes about a third of what the place makes, in dirty money, more
// where you're feared. Every night it warms things up, and when it's hot already the police may walk in: that night's money is gone and the
// place is closed for two days. Somebody on security sees them coming more often than not. The room itself is yours for good.
//
// backrooms.ini: on.<place>=1, made.<place> (all it has made), last.<place> (last night, -1: they came), nights.<place>.
#include "backroom.h"
#include "config.h"
#include "crime.h"
#include "dealer.h"
#include "parts.h"
#include "standing.h"
#include "worlds.h"

#include <algorithm>
#include <cmath>

namespace economy { int chance(int n); int incomePercent(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace homes { std::string moneyText(int64_t v); }
namespace biz {
int placeCount(); int indexOf(const std::string& id); std::string placeId(int i); std::string placeName(int i); std::string placeArea(int i); std::string placeKind(int i);
int64_t placeIncome(int i); bool placeCounts(int i); int placeShut(int i); int placeGuard(int i); void shutPlace(int i, int days); bool yourPlace(const std::string& id, Vector3* at, std::string* name);
bool lockedByYou(int i);
}

namespace backroom {
namespace {
util::Ini g_ini;
bool g_read = false, g_paying = false;
void load() { if (!g_read) g_read = true, g_ini.load(worlds::dir() + L"backrooms.ini"); }
void save() { g_ini.save(worlds::dir() + L"backrooms.ini", "Vice Living: the back rooms of your bars, restaurants and clubs"); }
bool kind(int i) { const std::string k = biz::placeKind(i); return k == "Food & Drink" || k == "Entertainment & Leisure"; }
bool has(const std::string& id) { load(); return g_ini.geti("on." + id, 0) == 1; }
bool wanted() { return config::part(config::Underworld); }
int64_t cost(int i) { return std::max<int64_t>(8000, biz::placeIncome(i) * 4 / 500 * 500); }
int64_t nightly(int i) { return std::max<int64_t>(200, biz::placeIncome(i) * economy::incomePercent() / 100 * 32 / 100 * (100 + standing::feared(biz::placeArea(i)) / 2) / 100 / 10 * 10); }
int risk(int i) {  // percent, that they walk in tonight
    const int r = std::clamp((crime::heatNow() - 30) / 4, 0, 15);
    return r * (100 - biz::placeGuard(i) * 2 / 3) / 100;
}
}  // namespace

bool on(const std::string& id) { const int i = biz::indexOf(id); return wanted() && has(id) && i >= 0 && biz::placeCounts(i) && !biz::placeShut(i); }
std::string canPlay(const std::string& id, Vector3* at, std::string* name) {
    if (!wanted() || !has(id) || !biz::yourPlace(id, at, name)) return "There's no back room there";
    const int i = biz::indexOf(id);
    if (!biz::placeCounts(i)) return "It rests during your career";
    if (biz::placeShut(i)) return "The police closed it: no cards tonight";
    const Vector3 me = game::coords(game::me());
    if (std::hypot(me.x - at->x, me.y - at->y) > 45.f) return "Go there first: they play in the back";
    if (const int h = CLOCK::GET_CLOCK_HOURS(); h >= 5 && h < 20) return "They play from 8 PM to 5 AM";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    return "";
}
std::string json(int i) {  // "back":{"on":..,"cost":..,"night":..,"risk":..,"made":..,"last":..}
    if (!wanted() || !kind(i)) return "";
    const std::string id = biz::placeId(i);
    std::string s = util::fmt(",\"back\":{\"night\":%lld,\"risk\":%d", (long long)nightly(i), risk(i));
    if (has(id)) s += util::fmt(",\"on\":1,\"made\":%lld,\"last\":%d,\"nights\":%d", (long long)_atoi64(g_ini.get("made." + id, "0").c_str()), g_ini.geti("last." + id, 0), g_ini.geti("nights." + id, 0));
    else s += util::fmt(",\"cost\":%lld", (long long)cost(i));
    return s + "}";
}
void sold(const std::string& id) { load(); for (const char* k : {"on.", "made.", "last.", "nights."}) g_ini.set(k + id, ""); save(); }

void midnight(std::vector<std::string>* news) {
    load();
    if (!wanted()) return;
    int64_t sum = 0;
    int n = 0;
    bool came = false;
    for (int i = 0; i < biz::placeCount(); ++i) {
        const std::string id = biz::placeId(i);
        if (!has(id) || !biz::placeCounts(i) || biz::placeShut(i)) continue;
        g_ini.seti("nights." + id, g_ini.geti("nights." + id, 0) + 1);
        if (!came && economy::chance(100) < risk(i)) {
            came = true, g_ini.seti("last." + id, -1), biz::shutPlace(i, 2), crime::warmUp(-15), standing::did(biz::placeArea(i), "backlost");
            news->push_back(biz::placeName(i) + "\n\n" + util::fmt("The police walked into the back room of %s: the night's money is gone, and the place is closed for two days", biz::placeName(i).c_str()));
            util::log("backroom: the police came to %s", id.c_str());
            continue;
        }
        const int64_t v = nightly(i) * (75 + economy::chance(51)) / 100 / 10 * 10;
        sum += v, ++n, g_ini.seti("last." + id, int(v)), g_ini.set("made." + id, std::to_string(_atoi64(g_ini.get("made." + id, "0").c_str()) + v));
        crime::warmUp(3), standing::did(biz::placeArea(i), "backroom");
    }
    save();
    if (sum <= 0) return;
    util::log("backroom: %lld from %d rooms, heat %d", (long long)sum, n, crime::heatNow());
    jobs::post("the back rooms", [sum, n] {
        dealer::earn("the back rooms", sum, [sum, n](const std::string& where) {
            util::notify(n == 1 ? "The back room made %s last night, %s" : "Your back rooms made %s last night, %s", homes::moneyText(sum).c_str(), where.c_str());
        });
    });
}
std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    const int i = biz::indexOf(id);
    Vector3 at; std::string name;
    if (i < 0 || !biz::yourPlace(id, &at, &name)) return "You don't own it";
    if (act == "close") {
        if (!has(id)) return "There's no back room there";
        g_ini.set("on." + id, ""), save(), phone::touch();
        util::log("backroom: closed at %s", id.c_str());
        return "No more cards at " + name;
    }
    if (act != "open") return "Unknown request";
    if (has(id)) return "It has one already";
    if (!kind(i)) return "Only a restaurant, a bar or a club has room for that";
    const int64_t v = g_ini.geti("nights." + id, 0) > 0 ? 0 : cost(i);  // (closed once and opened again: it's built already)
    if (const std::string no = dealer::cantAfford(v); v > 0 && !no.empty()) return no;
    if (g_paying) return "One moment";
    if (!jobs::post("a back room", [id, name, v, mark = parts::held(g_paying)] {
            std::string how = "nothing to pay", n;
            if (Vector3 a; !biz::yourPlace(id, &a, &n)) return util::notify("%s isn't yours any more", name.c_str());  // (sold while this waited for its turn)
            if (v > 0 && !dealer::charge(v, &how)) return util::notify("%s", how.c_str());
            g_ini.set("on." + id, "1"), g_ini.seti("nights." + id, std::max(1, g_ini.geti("nights." + id, 0))), save(), phone::touch();
            util::log("backroom: open at %s for %lld (%s)", id.c_str(), (long long)v, how.c_str());
            util::notify("There's a back room at %s now. They play from 8 PM to 5 AM, and the house takes its share.", name.c_str());
        })) return "Too much is going on: try again in a moment";
    return "Clearing out the storeroom";
}
std::string lab(const std::string& sub, const std::string& arg) {  // back open|close|night ID
    load();
    if (sub == "open" || sub == "close") return phoneAct(sub, arg);
    std::vector<std::string> news;
    if (sub == "night") midnight(&news);
    const int i = biz::indexOf(arg);
    std::string s;
    for (const std::string& n : news) s += n.substr(n.rfind('\n') + 1) + "; ";
    return s + (i < 0 ? "back open|close|night ID" : json(i));
}
}  // namespace backroom
