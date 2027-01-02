// Vice Living - your name around town (v1.30): see standing.h. Homes, shops, deliveries and the Underworld stood side by side and knew nothing of
// each other; an area ties them together. Be good to a place and it's good to you: more customers, better people, a lower price. Or be somebody
// nobody crosses: fewer break-ins, more protection money, and customers who count their change. Both at once is possible, and a balancing act.
//
// standing.ini: l.<area>, f.<area> (0 to 100), got.<area> (points today: liked:feared:date), last.<area> (the last deeds, newest first),
// top.<area> (the highest step there was a word for, liked:feared), begun=1.
#include "standing.h"
#include "config.h"
#include "parts.h"
#include "worlds.h"

#include <algorithm>
#include <map>

namespace economy { int dateNumber(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace crime { std::string areaName(const Vector3& p); void areasHeld(std::map<std::string, int>* feared); }
namespace biz { void areasHeld(std::map<std::string, int>* liked); int placeCount(); }
namespace homes { void areasHeld(std::map<std::string, int>* liked); }

namespace standing {
namespace {
constexpr int kDaily = 18;             // points an area gives on one day, of each kind: a name isn't made in an afternoon
constexpr int kSteps[] = {10, 30, 55, 80};
const char* const kLiked[] = {"Nobody knows you", "A familiar face", "Known around here", "Well liked", "One of their own"};
const char* const kFeared[] = {"No trouble", "Talked about", "Not to be crossed", "Feared", "You run the place"};
struct Deed { const char* what; int liked, feared; const char* text; };
const Deed kDeeds[] = {
    {"delivery", 1, 0, "An order on time"}, {"dropped", -3, 0, "An order that never came"}, {"counter", 3, 0, "A good shift at the counter"}, {"badcounter", -2, 0, "People waited at the counter"},
    {"restock", 2, 0, "Full shelves"}, {"upgrade", 5, 0, "A better place for everybody"}, {"bought", 4, 0, "You took over a business"}, {"hired", 2, 0, "Work for somebody from here"},
    {"fired", -1, 0, "Somebody lost their job"}, {"trouble", 5, 2, "You sent the troublemakers away"}, {"robbed", -3, -2, "Nobody stopped the troublemakers"}, {"crane", 5, 4, "You sent Crane's people home"},
    {"moved", 4, 0, "You bought a home here"}, {"repair", 1, 0, "A repair that was overdue"}, {"tenant", 4, 0, "You came yourself to fix it"}, {"chat", 2, 0, "A word with the neighbors"},
    {"party", 3, 0, "A party they still talk about"}, {"hideout", 2, 12, "You threw a gang out"}, {"protect", -2, 8, "A shop pays for your protection"}, {"collect", -2, 5, "You came for your money"},
    {"refused", 0, -4, "A shop owner said no to you"}, {"goods", 0, 3, "Goods that changed hands"}, {"car", -1, 2, "A car that was gone"}, {"corner", -1, 1, "What you sell on the corner"},
    {"burglar", -7, 3, "Somebody saw you in a house"}, {"arrest", -4, -3, "The police took you away"}, {"backroom", 1, 2, "A night in the back room"}, {"backlost", -2, -3, "The police closed the back room"},
    {"bill", -3, 0, "A day nobody got paid"}, {"night", 4, 0, "A night out at your place"}, {"badnight", -2, 0, "A night that went wrong"}, {"stayed", 3, 0, "Money you turned down"}, {"paidoff", -1, 4, "Paid to stay away"}};
struct Area { int liked = 0, feared = 0, gotL = 0, gotF = 0, date = -1, topL = 0, topF = 0; std::vector<std::string> last; };
std::map<std::string, Area> g_all;  // (asked about for all 600 places each time the phone reads the lists: in memory, the file only keeps it)
util::Ini g_ini;
bool g_read = false, g_dirty = false;

bool counts(const std::string& a) { return !a.empty() && a != "Other" && a != "Leonida (unspecified)" && a != "Counties & Wilderness" && a != "Vice City" && a != "Wherever you park it"; }
int step(int v) { int s = 0; while (s < 4 && v >= kSteps[s]) ++s; return s; }
void keep(const std::string& a, const Area& x) {
    g_ini.set("l." + a, x.liked ? std::to_string(x.liked) : ""), g_ini.set("f." + a, x.feared ? std::to_string(x.feared) : "");
    g_ini.set("got." + a, x.gotL || x.gotF ? util::fmt("%d:%d:%d", x.gotL, x.gotF, x.date) : ""), g_ini.set("top." + a, x.topL || x.topF ? util::fmt("%d:%d", x.topL, x.topF) : "");
    std::string l;
    for (const std::string& s : x.last) l += (l.empty() ? "" : "|") + s;
    g_ini.set("last." + a, l);
    g_dirty = true;
}
void save() { if (std::exchange(g_dirty, false)) g_ini.save(worlds::dir() + L"standing.ini", "Vice Living: how each area knows you. l: liked, f: feared (0 to 100)"); }
void load() {
    if (g_read) return;
    g_read = true;
    g_ini.load(worlds::dir() + L"standing.ini");
    for (const auto& kv : g_ini.kv) {
        const size_t dot = kv.first.find('.');
        if (dot == std::string::npos || kv.second.empty()) continue;
        const std::string k = kv.first.substr(0, dot);
        Area& x = g_all[kv.first.substr(dot + 1)];
        if (k == "l") x.liked = std::clamp(atoi(kv.second.c_str()), 0, 100);
        else if (k == "f") x.feared = std::clamp(atoi(kv.second.c_str()), 0, 100);
        else if (k == "got") sscanf_s(kv.second.c_str(), "%d:%d:%d", &x.gotL, &x.gotF, &x.date);
        else if (k == "top") sscanf_s(kv.second.c_str(), "%d:%d", &x.topL, &x.topF);
        else if (k == "last") x.last = util::split(kv.second, '|');
    }
}
// What you have there from before this version (or from a save of somebody else's) has made you a name already.
void begin() {
    load();
    if (g_ini.geti("begun", 0) == 1 || (!biz::placeCount() && config::part(config::Businesses))) return;
    std::map<std::string, int> l, f;
    biz::areasHeld(&l), homes::areasHeld(&l), crime::areasHeld(&f);
    for (const auto& k : l) if (counts(k.first)) { Area& x = g_all[k.first]; x.liked = std::max(x.liked, std::clamp(k.second, 0, 50)), x.topL = step(x.liked); }
    for (const auto& k : f) if (counts(k.first)) { Area& x = g_all[k.first]; x.feared = std::max(x.feared, std::clamp(k.second, 0, 50)), x.topF = step(x.feared); }
    for (const auto& k : g_all) keep(k.first, k.second);
    g_ini.seti("begun", 1), g_dirty = true, save();
    util::log("standing: begun, known in %zu areas from what you own", l.size() + f.size());
}
const Area* find(const std::string& a) {
    begin();
    const auto it = g_all.find(a);
    return it == g_all.end() ? nullptr : &it->second;
}
void told(const std::string& a, Area& x) {  // a step up for the first time: somebody says so
    const int l = step(x.liked), f = step(x.feared), t = takings(a), c = cheaper(a), q = quieter(a), p = protection(a);
    if (l > x.topL) {
        x.topL = l;
        if (l == 1) util::notify("People in %s start to say hello", a.c_str());
        else if (l == 2) util::notify("You're known around %s now: your places there make %d%% more", a.c_str(), t);
        else if (l == 3) util::notify("They like you in %s: your places there make %d%% more, and what you buy there costs %d%% less", a.c_str(), t, c);
        else util::notify("You're one of their own in %s: your places there make %d%% more, and what you buy there costs %d%% less", a.c_str(), t, c);
    }
    if (f > x.topF) {
        x.topF = f;
        if (f == 1) util::notify("People in %s lower their voice when you come by", a.c_str());
        else if (f == 2) util::notify("Nobody crosses you in %s: %d%% of troublemakers stay away from your places", a.c_str(), q);
        else if (f == 3) util::notify("They're afraid of you in %s: %d%% of troublemakers stay away, and shops pay you %d%% more", a.c_str(), q, p);
        else util::notify("You run %s: %d%% of troublemakers stay away, and shops pay you %d%% more", a.c_str(), q, p);
    }
}
}  // namespace

int liked(const std::string& area) { const Area* x = find(area); return x ? x->liked : 0; }
int feared(const std::string& area) { const Area* x = find(area); return x ? x->feared : 0; }
int takings(const std::string& area) { return liked(area) / 10; }
int cheaper(const std::string& area) { return liked(area) / 20; }
int quieter(const std::string& area) { return feared(area) * 4 / 10 + liked(area) / 10; }
int protection(const std::string& area) { return feared(area) * 3 / 10; }
int tips(const std::string& area) { return (liked(area) - feared(area)) / 8; }
int better(const std::string& area) { return step(liked(area)) * 5; }

void did(const std::string& area, const char* what, int times) {
    if (!counts(area) || times <= 0) return;
    const Deed* d = nullptr;
    for (const Deed& k : kDeeds) if (!strcmp(k.what, what)) d = &k;
    if (!d) return;
    begin();
    Area& x = g_all[area];
    if (const int today = economy::dateNumber(); x.date != today) x.date = today, x.gotL = x.gotF = 0;
    const int wasL = x.liked, wasF = x.feared;
    const auto move = [&](int by, int& v, int& got) {
        if (by > 0) by = std::clamp(kDaily - got, 0, by), got += by;
        v = std::clamp(v + by, 0, 100);
    };
    move(d->liked * times, x.liked, x.gotL), move(d->feared * times, x.feared, x.gotF);
    if (x.liked == wasL && x.feared == wasF) return;
    // the last five deeds, the same one in a row counted once: text:liked:feared
    int l = x.liked - wasL, f = x.feared - wasF;
    if (!x.last.empty()) {
        const auto p = util::split(x.last[0], ':');
        if (p.size() == 3 && p[0] == d->text) l += atoi(p[1].c_str()), f += atoi(p[2].c_str()), x.last.erase(x.last.begin());
    }
    x.last.insert(x.last.begin(), util::fmt("%s:%d:%d", d->text, l, f));
    if (x.last.size() > 5) x.last.resize(5);
    util::log("standing: %s: %s, liked %d -> %d, feared %d -> %d", area.c_str(), what, wasL, x.liked, wasF, x.feared);
    told(area, x), keep(area, x), save(), phone::touch();
}
void didHere(const char* what, int times) { did(crime::areaName(game::coords(game::me())), what, times); }

std::vector<std::string> known(int least) {
    begin();
    std::vector<std::string> v;
    for (const auto& k : g_all) if (counts(k.first) && (k.second.liked >= least || k.second.feared >= least)) v.push_back(k.first);
    return v;
}

// People forget: a point a day where nothing of yours reminds them, fear sooner than friendship.
void midnight(std::vector<std::string>*) {
    begin();
    std::map<std::string, int> here;
    biz::areasHeld(&here), homes::areasHeld(&here);
    for (auto& k : g_all) {
        Area& x = k.second;
        const int wasL = x.liked, wasF = x.feared;
        if (!here.count(k.first) || x.liked > 60) x.liked = std::max(0, x.liked - 1);
        if (economy::dateNumber() % 2) x.feared = std::max(0, x.feared - 1);
        if (x.liked != wasL || x.feared != wasF) keep(k.first, x);
    }
    save();
}

std::string phoneJson() {  // "names":[{"a":area,"l":..,"f":..,"lw":word,"fw":word,"t":takings,"c":cheaper,"q":quieter,"p":protection,"tip":..,"last":[[text,liked,feared],..]}]
    begin();
    std::string s = "\"names\":[";
    bool first = true;
    for (const auto& k : g_all) {
        const Area& x = k.second;
        if (!counts(k.first) || (!x.liked && !x.feared && x.last.empty())) continue;
        s += util::fmt("%s{\"a\":%s,\"l\":%d,\"f\":%d,\"lw\":%s,\"fw\":%s,\"t\":%d,\"c\":%d,\"q\":%d,\"p\":%d,\"tip\":%d,\"last\":[", first ? "" : ",", phone::js(k.first).c_str(), x.liked, x.feared,
                       phone::js(kLiked[step(x.liked)]).c_str(), phone::js(kFeared[step(x.feared)]).c_str(), takings(k.first), cheaper(k.first), quieter(k.first), protection(k.first), tips(k.first));
        first = false;
        for (size_t i = 0; i < x.last.size(); ++i) {
            const auto p = util::split(x.last[i], ':');
            if (p.size() == 3) s += util::fmt("%s[%s,%d,%d]", i ? "," : "", phone::js(p[0]).c_str(), atoi(p[1].c_str()), atoi(p[2].c_str()));
        }
        s += "]}";
    }
    return s + "]";
}
std::string lab(const std::string& sub, const std::string& arg) {  // name [AREA] | name did AREA|WHAT | name set AREA|LIKED|FEARED | name here WHAT | name night
    begin();
    const auto a = util::split(arg, '|');
    if (sub == "did" && a.size() > 1) did(a[0], a[1].c_str());
    else if (sub == "here" && !arg.empty()) didHere(arg.c_str());
    else if (sub == "set" && a.size() > 2) { Area& x = g_all[a[0]]; x.liked = std::clamp(atoi(a[1].c_str()), 0, 100), x.feared = std::clamp(atoi(a[2].c_str()), 0, 100), x.gotL = x.gotF = 0, x.topL = step(x.liked), x.topF = step(x.feared); keep(a[0], x), save(), phone::touch(); }
    else if (sub == "night") midnight(nullptr);
    std::string s;
    for (const auto& k : g_all) if (arg.empty() || k.first == a[0] || sub == "here")
        s += util::fmt("%s %d/%d (today %d/%d: +%d%%, -%d%%, quiet %d%%, protect +%d%%, tips %+d%%); ", k.first.c_str(), k.second.liked, k.second.feared, k.second.gotL, k.second.gotF, takings(k.first), cheaper(k.first), quieter(k.first), protection(k.first), tips(k.first));
    return s.empty() ? "nobody knows you anywhere" : s;
}
}  // namespace standing
