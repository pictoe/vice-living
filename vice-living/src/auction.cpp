// Vice Living - the auction house (v1.31): see auction.h. One lot every few days, known the day before: a home or a business that's for sale anyway, or a car.
// From 6 to 11 PM on its day you can take a seat (on the phone); the bidding starts when you do. Three others bid too, each with a limit nobody knows:
//   they bid one step at a time, sooner when they're far below their limit; now and then somebody skips a step
//   nobody for a while: going once, going twice, gone. A bid in between starts that over
//   you bid one step, or three at once: that costs more, and somebody may lose heart
// Without you it goes to one of them. What you win costs what you bid and sells for no more than that (homes.cpp and businesses.cpp: "word.", "crane."; a car
// always sells for a part of what was paid). The money is asked for at the end, and each bid only goes out when you could pay it.
//
// auction.ini: day (when it is), kind (home, biz, car), id, name, value, told (announced), done (the last day one was held), won (how many you've won).
// The bidding itself is in memory only: it takes two minutes. The phone reads it out of cards.json (phone.cpp), which the card table doesn't need meanwhile.
#include "auction.h"
#include "config.h"
#include "parts.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <vector>

namespace economy { int chance(int n); int dateNumber(); }
namespace phone { std::string js(const std::string& s); void touch(); void cardsFile(const std::string& json); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace cards { bool on(); }
namespace tenants { void stranger(int seed, std::string* name, std::string* job, bool* she); }
namespace homes { std::string moneyText(int64_t v); std::string cantAfford(int64_t price); bool rumorHome(const std::string& area, int roll, std::string* id, std::string* name); int64_t lotValue(const std::string& id); void buyAt(const std::string& id, int64_t price); bool ownedId(const std::string& id); bool inRv(); }
namespace biz { bool rumorPlace(const std::string& area, int roll, std::string* id, std::string* name); int64_t lotValue(const std::string& id); void buyAt(const std::string& id, int64_t price); bool ownedId(const std::string& id); }
namespace garage { bool lotCar(int roll, std::string* id, std::string* name); int64_t lotValue(const std::string& id); void buyAt(const std::string& id, int64_t price); }

namespace auction {
namespace {
constexpr int kFrom = 18, kTill = 23;      // 6 PM to 11 PM
constexpr int64_t kLeast = 40000;
constexpr int kOthers = 3, kYou = kOthers;
util::Ini g_ini;
bool g_read = false;
void load() { if (!g_read) g_read = true, g_ini.load(worlds::dir() + L"auction.ini"); }
void save() { g_ini.save(worlds::dir() + L"auction.ini", "Vice Living: what goes under the hammer next"); }
struct Lot { std::string kind, id, name; int day = -1; };
Lot lot() { load(); return {g_ini.get("kind"), g_ini.get("id"), g_ini.get("name"), g_ini.geti("day", -1)}; }
int64_t valueOf(const Lot& l) { return l.kind == "home" ? homes::lotValue(l.id) : l.kind == "biz" ? biz::lotValue(l.id) : l.kind == "car" ? garage::lotValue(l.id) : 0; }  // 0: not for sale any more

struct Other { std::string name; int64_t limit = 0; bool in = true; };
Other g_o[kOthers];
Lot g_lot;
bool g_live = false;
int g_lead = -1, g_calls = 0;              // g_lead: who bid the most, kYou for you; g_calls: 1 going once, 2 going twice
int64_t g_value = 0, g_price = 0, g_step = 0;
double g_act = 0, g_tick = 0;
long long g_seq = 0;
std::string g_over;                        // how it ended: won, lost, none
std::vector<std::string> g_said;           // the last few things you heard
int g_hour = -1;

int64_t round(int64_t v) { const int64_t r = v >= 400000 ? 5000 : v >= 100000 ? 1000 : v >= 20000 ? 500 : 100; return std::max(r, v / r * r); }
std::string first(const std::string& n) { return n.substr(0, n.find(' ')); }
void hear(const std::string& s) { g_said.push_back(s); if (g_said.size() > 4) g_said.erase(g_said.begin()); }
int64_t nextBid(int steps = 1) { return g_lead < 0 && steps == 1 ? g_price : g_price + g_step * (g_lead < 0 ? steps - 1 : steps); }  // (the first one pays the opening price)
void show() {
    std::string s = util::fmt("{\"seq\":%lld,\"on\":false,\"seats\":[],\"auction\":{\"live\":%s,\"kind\":%s,\"id\":%s,\"name\":%s,\"value\":%lld,\"price\":%lld,\"next\":%lld,\"jump\":%lld,\"lead\":%s,\"calls\":%d,\"over\":%s,\"said\":[", ++g_seq,
                              g_live ? "true" : "false", phone::js(g_lot.kind).c_str(), phone::js(g_lot.id).c_str(), phone::js(g_lot.name).c_str(), (long long)g_value, (long long)g_price, (long long)nextBid(), (long long)nextBid(3),
                              phone::js(g_lead == kYou ? "you" : g_lead < 0 ? "" : g_o[g_lead].name).c_str(), g_calls, phone::js(g_over).c_str());
    for (size_t i = 0; i < g_said.size(); ++i) s += (i ? "," : "") + phone::js(g_said[i]);
    s += "],\"others\":[";
    for (int i = 0; i < kOthers; ++i) s += util::fmt("%s[%s,%s]", i ? "," : "", phone::js(g_o[i].name).c_str(), g_o[i].in ? "1" : "0");
    phone::cardsFile(s + "]}}");
}
// The next lot: what's for sale anyway, in a day or three
bool choose(int day) {
    std::vector<std::string> kinds;
    if (config::part(config::Homes)) kinds.push_back("home"), kinds.push_back("home");
    if (config::part(config::Businesses)) kinds.push_back("biz");
    if (config::part(config::CarsPart)) kinds.push_back("car");
    for (int k = 0; k < 24 && !kinds.empty(); ++k) {
        Lot l;
        l.kind = kinds[size_t(economy::chance(int(kinds.size())))];
        const int roll = economy::chance(100000);
        if (!(l.kind == "home" ? homes::rumorHome("", roll, &l.id, &l.name) : l.kind == "biz" ? biz::rumorPlace("", roll, &l.id, &l.name) : garage::lotCar(roll, &l.id, &l.name)) || valueOf(l) < (k < 18 ? kLeast : 1) || (!g_ini.get("yours").empty() && g_ini.get("yoursid") == l.id)) continue;  // (something people come for, when there is)
        g_ini.set("kind", l.kind), g_ini.set("id", l.id), g_ini.set("name", l.name), g_ini.seti("day", day), g_ini.set("told", ""), save();
        util::log("auction: %s %s (%s) on day %d, worth %lld", l.kind.c_str(), l.id.c_str(), l.name.c_str(), day, (long long)valueOf(l));
        phone::touch();
        return true;
    }
    return false;
}
void past(int day) { for (const char* k : {"kind", "id", "name", "day", "told"}) g_ini.set(k, ""); g_ini.seti("done", day), save(), phone::touch(); }
// What you won is kept till it's really yours: no room for a car where you are, or the money spent meanwhile, and you can still have it, for two days.
bool isYours(const std::string& kind, const std::string& id) { return kind == "home" ? homes::ownedId(id) : biz::ownedId(id); }
void got() {
    if (g_ini.get("yours").empty()) return;
    util::log("auction: %s is yours", g_ini.get("yoursname").c_str());
    g_ini.seti("won", g_ini.geti("won", 0) + 1);
    for (const char* k : {"yours", "yoursid", "yoursname", "yoursat", "yourstill"}) g_ini.set(k, "");
    save(), phone::touch();
}
std::string claim() {
    const std::string kind = g_ini.get("yours"), id = g_ini.get("yoursid");
    const int64_t price = _atoi64(g_ini.get("yoursat", "0").c_str());
    if (kind.empty() || price <= 0) return "It isn't for sale any more";
    if (kind != "car" && isYours(kind, id)) return got(), "It's yours already";
    if (kind == "car" && homes::inRv()) return "Step outside first";
    if (const std::string no = homes::cantAfford(price); !no.empty()) return no;
    static double asked = -100;  // (not twice for one press too many)
    if (util::now() - asked < 8) return "One moment";
    asked = util::now();
    kind == "home" ? homes::buyAt(id, price) : kind == "biz" ? biz::buyAt(id, price) : garage::buyAt(id, price);
    return "Buying " + g_ini.get("yoursname");
}
void hammer() {
    g_live = false, g_calls = 3;
    const int day = economy::dateNumber();
    if (g_lead < 0) g_over = "none", hear("No bids. It goes back to the owner");
    else if (g_lead != kYou) g_over = "lost", hear(util::fmt("Sold to %s for %s", first(g_o[g_lead].name).c_str(), homes::moneyText(g_price).c_str()));
    else {
        g_over = "won", hear(util::fmt("Sold to you for %s", homes::moneyText(g_price).c_str()));
        g_ini.set("yours", g_lot.kind), g_ini.set("yoursid", g_lot.id), g_ini.set("yoursname", g_lot.name), g_ini.set("yoursat", std::to_string(g_price)), g_ini.seti("yourstill", day + 2);
        if (const std::string s = claim(); s.rfind("Buying", 0) != 0) util::notify("%s", s.c_str());
    }
    util::log("auction: %s for %lld of %lld (%s)", g_over.c_str(), (long long)g_price, (long long)g_value, g_lead == kYou ? "you" : g_lead < 0 ? "nobody" : g_o[g_lead].name.c_str());
    past(day), show();
}
double in(int from, int to) { return util::now() + (from + economy::chance(to - from + 1)) / 1000.0; }
void bid(int who, int steps) {
    g_price = nextBid(steps), g_lead = who, g_calls = 0, g_act = in(1500, 3400);
    hear(util::fmt("%s: %s", who == kYou ? "You" : first(g_o[who].name).c_str(), homes::moneyText(g_price).c_str()));
}
void turn() {  // something happens in the room
    std::vector<int> can;
    for (int i = 0; i < kOthers; ++i) {
        if (i == g_lead || !g_o[i].in) continue;
        if (g_o[i].limit >= nextBid()) can.push_back(i);
        else g_o[i].in = false, hear(util::fmt("%s shakes their head", first(g_o[i].name).c_str()));
    }
    for (size_t k = can.size(); k-- > 0;) {  // the nearer the limit, the longer they think
        const int i = can[k], room = int((g_o[i].limit - g_price) / std::max<int64_t>(1, g_step));
        if (economy::chance(100) >= (room > 6 ? 78 : room > 2 ? 58 : 40) - g_calls * 8) can.erase(can.begin() + long(k));
    }
    if (!can.empty()) {
        const int i = can[size_t(economy::chance(int(can.size())))];
        bid(i, economy::chance(100) < 12 && g_o[i].limit >= nextBid(2) ? 2 : 1);
    } else if (++g_calls >= 3) return hammer();
    else hear(g_calls == 1 ? "Going once" : "Going twice"), g_act = in(2300, 3000);
    show();
}
std::string start() {
    const Lot l = lot();
    const int h = CLOCK::GET_CLOCK_HOURS();
    if (g_live) return "You have a seat already";
    if (l.day != economy::dateNumber() || h < kFrom || h >= kTill) return "The doors are open from 6 PM to 11 PM on its day";
    if (cards::on()) return "You're at a card table";
    if (const std::string won = g_ini.get("yoursname"); !won.empty()) return "Pay for " + won + " first";
    const int64_t v = valueOf(l);
    if (v <= 0) { past(l.day); return "It isn't for sale any more"; }
    g_lot = l, g_value = v, g_price = round(v * (44 + economy::chance(12)) / 100), g_step = round(v / 40), g_lead = -1, g_calls = 0, g_over.clear(), g_said.clear();
    std::string s;
    for (int i = 0; i < kOthers; ++i) {
        std::string job;
        bool she = false;
        do tenants::stranger(1 + economy::chance(0x3FFFFFF), &g_o[i].name, &job, &she);
        while ((i > 0 && g_o[0].name == g_o[i].name) || (i > 1 && g_o[1].name == g_o[i].name));
        g_o[i].limit = v * (54 + economy::chance(26) + economy::chance(19)) / 100, g_o[i].in = true;
        s += util::fmt(" %s %lld", g_o[i].name.c_str(), (long long)g_o[i].limit);
    }
    g_live = true, g_act = in(3500, 5000);
    hear(util::fmt("We start at %s", homes::moneyText(g_price).c_str()));
    util::log("auction: %s (%s), worth %lld, from %lld in steps of %lld;%s", l.name.c_str(), l.kind.c_str(), (long long)v, (long long)g_price, (long long)g_step, s.c_str());
    show();
    return "You take a seat";
}
}  // namespace

bool live() { return g_live; }
bool waiting(const std::string& id) { return g_ini.get("yours") == "car" && g_ini.get("yoursid") == id; }  // garage.cpp: won, and not paid yet
void carDelivered(const std::string& id) { if (g_ini.get("yours") == "car" && g_ini.get("yoursid") == id) got(); }  // garage.cpp: paid and there
void tick(double now) {
    if (now < g_tick) return;
    g_tick = now + 0.2;
    if (!parts::settled() || parts::hidden()) return;
    if (static double look = 0; now > look) {
        look = now + 2, load();
        if (const std::string kind = g_ini.get("yours"); !kind.empty()) {
            const int day = economy::dateNumber(), till = g_ini.geti("yourstill", 0);
            if (kind != "car" && isYours(kind, g_ini.get("yoursid"))) got();
            else if (day > 0 && (day > till || till > day + 3)) {  // (more than that: an older game was loaded)
                if (day > till) bank::tell("Auction House", g_ini.get("yoursname") + " went to somebody else", "You didn't pay for it in two days. It went to somebody else.");
                for (const char* k : {"yours", "yoursid", "yoursname", "yoursat", "yourstill"}) g_ini.set(k, "");
                save(), phone::touch();
            }
        }
    }
    if (!g_live && !g_over.empty() && now > g_act + 75 && !cards::on()) g_over.clear(), g_said.clear(), show();  // (what it went for stays on the page for a while)
    if (g_live) {
        if (story::on() || ENTITY::IS_ENTITY_DEAD(game::me())) { g_lead = g_lead == kYou ? -1 : g_lead, g_live = false, g_over = "lost", past(economy::dateNumber()), show(), util::log("auction: you had to leave"); return; }
        if (now >= g_act) turn();
        return;
    }
    const int h = CLOCK::GET_CLOCK_HOURS(), day = economy::dateNumber();
    if (day < 0 || h == g_hour) return;
    g_hour = h;
    load();
    const Lot l = lot();
    if (l.kind.empty()) { const int done = g_ini.geti("done", day - 1); choose(std::max(day + 1, (done > day ? day : done) + 2 + economy::chance(2))); return; }
    if (l.day > day + 6) return past(day);  // (an older game was loaded)
    if (day > l.day || (day == l.day && h >= kTill)) { util::log("auction: %s went without you", l.name.c_str()); return past(l.day); }
    if (valueOf(l) <= 0) { util::log("auction: %s isn't for sale any more", l.name.c_str()); return past(day - 1); }
    if (g_ini.get("told").empty() && day >= l.day - 1 && h >= 9 && h < 21 && !story::on()) {
        g_ini.set("told", "1"), save();
        const char* when = day != l.day ? "tomorrow at 6 PM" : h < kFrom ? "today at 6 PM" : "right now, till 11 PM";
        bank::tell("Auction House", util::fmt("%s goes under the hammer %s", l.name.c_str(), when), util::fmt("%s goes under the hammer %s. It starts at about half of what it's worth. Take a seat in Real Estate.", l.name.c_str(), when));
    }
}
std::string json() {
    const Lot l = lot();
    std::string owe;
    if (const std::string kind = g_ini.get("yours"); !kind.empty())
        owe = util::fmt(",\"auctionWon\":{\"kind\":%s,\"id\":%s,\"name\":%s,\"price\":%s}", phone::js(kind).c_str(), phone::js(g_ini.get("yoursid")).c_str(), phone::js(g_ini.get("yoursname")).c_str(), g_ini.get("yoursat", "0").c_str());
    if (l.kind.empty() || valueOf(l) <= 0) return "\"auction\":null" + owe;
    const int in = l.day - economy::dateNumber(), h = CLOCK::GET_CLOCK_HOURS();
    return util::fmt("\"auction\":{\"kind\":%s,\"id\":%s,\"name\":%s,\"in\":%d,\"open\":%s,\"value\":%lld,\"won\":%d}", phone::js(l.kind).c_str(), phone::js(l.id).c_str(), phone::js(l.name).c_str(), in,
                     in == 0 && h >= kFrom && h < kTill ? "true" : "false", (long long)valueOf(l), g_ini.geti("won", 0)) + owe;
}
std::string phoneAct(const std::string& act, const std::string& arg) {
    if (act == "go") return start();
    if (act == "pay") return claim();
    if (!g_live) return "The bidding is over";
    if (act == "leave") {
        if (g_lead == kYou) return "You have the highest bid: you can't leave now";
        g_live = false, g_over = "lost", hear("You leave the room"), past(economy::dateNumber()), show();
        return "You leave the room";
    }
    if (act != "bid" && act != "jump") return "Unknown request";
    if (g_lead == kYou) return "The highest bid is yours already";
    const int steps = act == "jump" ? 3 : 1;
    if (const int64_t seen = _atoi64(arg.c_str()); seen > 0 && seen != nextBid(steps)) return "Somebody was faster: it's more now";  // never more than the button said
    if (const std::string no = homes::cantAfford(nextBid(steps)); !no.empty()) return no;
    bid(kYou, steps);
    if (steps > 1) for (Other& o : g_o) if (o.in && economy::chance(100) < 30) o.limit = std::min(o.limit, g_price), util::log("auction: %s loses heart", o.name.c_str());
    show();
    return "You bid " + homes::moneyText(g_price);
}
std::string lab(const std::string& sub, const std::string& arg) {  // auction next [home|biz|car] | auction today | auction go | auction auto | auction
    load();
    if (sub == "next") {
        for (int k = 0; k < 40; ++k) if (choose(economy::dateNumber() + 1) && (arg.empty() || g_ini.get("kind") == arg)) break;
        return json();
    }
    if (sub == "today") { g_ini.seti("day", economy::dateNumber()), save(), phone::touch(); return json(); }
    if (sub == "auto") {  // bids for you, without a break, till it's over
        for (int k = 0; k < 400 && g_live; ++k) { if (g_lead != kYou && phoneAct("bid", "").rfind("You bid", 0) != 0 && g_lead < 0) break; turn(); }
        return g_over + " at " + std::to_string(g_price);
    }
    if (!sub.empty()) return phoneAct(sub, arg);
    std::string s = json() + util::fmt("; live %d, price %lld, lead %d, calls %d, '%s'", g_live, (long long)g_price, g_lead, g_calls, g_over.c_str());
    for (const std::string& x : g_said) s += " | " + x;
    return s;
}
}  // namespace auction
