// Vice Living - the career (v1.24): from a bag and $500 to the whole city. The mod had everything for it (motels, loans, wrecks to fix,
// staff, trouble at the door), but nothing that says where to begin or what for. So: eight chapters with three or four goals each,
// Marisol from a motel's front desk who tells you what's next, and from chapter 5 on Crane, who owns four places near yours and
// wants the rest. The goals are things you do anyway in the other apps; this file only counts them, pays for them and runs Crane.
//
// Nobody can get stuck: everything counts from the start of the career, whatever chapter you're in, and any goal can be skipped
// (its share of the chapter's money is lost). A career from nothing uses the Fresh Start (economy.cpp): your money is put aside,
// and what you owned before rests: no income, no costs, not for sale, not counted. End it and everything is as it was.
//
// career.ini: on, ch (1 to 8, 9: finished), n.<what> (how often done), done.<ch>.<goal> (1 done, 2 skipped), before (what rests),
// crane.ids, crane.<id> (what Crane asks, in percent), gone.<id>, door.<id> (the day its people were last sent away).
#include "career.h"
#include "owed.h"
#include "crime.h"
#include "kerosene.h"
#include "worlds.h"
#include "parts.h"
#include "story.h"

#include <algorithm>
#include <deque>
#include <random>
#include <set>

namespace economy { int day(); bool freshOn(); bool moneyNow(int64_t* total); std::string phoneAct(const std::string& act, const std::string& id); void setMode(int m); }
namespace homes {
std::string moneyText(int64_t v);
std::string payBack(int64_t amount);
void ownedIds(std::vector<std::string>* out);                 // homes you own (no motel rooms)
int countOwned(int64_t worth);                                // homes that count, worth at least that much
std::string gift(const std::string& model);                   // a piece of furniture into a home's storage; says where, "" when there's none
}
namespace biz {
void ownedIds(std::vector<std::string>* out);
int countOwned(int rep);                                      // businesses that count, rated at least that high (40: 4 stars)
int64_t incomeNow();                                          // a day, of those that count
int indexOf(const std::string& id);
bool isYours(const std::string& id);
std::string placeName(int i);
std::vector<std::string> rivalPlaces(int n);                  // some near yours for Crane
int worstDay(int points, std::string* name);                  // one of yours is talked down: its rating now, in tenths; -1: you have none
std::string workJson();                                       // places near you that have work today
void findWork();
std::string startWork(const std::string& id);
std::string quitWork();
std::string workText();                                       // how the shift is going, "" when there's none
}
namespace garage { void ownedNames(std::vector<std::string>* out); }  // garage.cpp
namespace garages { void ownedIds(std::vector<std::string>* out); }
namespace livein { std::string home(); }
namespace bank { void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); }
namespace phone { std::string js(const std::string& s); void touch(); }

namespace career {
namespace {
constexpr int kChapters = 8, kPlaces = 4, kFirstAsk = 130, kStep = 20, kLeast = 70;
const char* const kTrophy = "prop_am_trophy_business_01a";

struct Goal { const char *id, *text, *how; int64_t n; bool money = false; };
struct Chapter { const char *title, *say; int64_t pay; std::vector<Goal> goals; };
const std::vector<Chapter>& chapters() {
    static const std::vector<Chapter> c = {
        {"A Bag and $500", "You've got a bag, $500 and no plan. I've seen worse. Get a room for the night, work a shift for somebody and put some money together. Then we'll talk.", 1500, {
            {"motel", "Rent a motel room for the night", "The Real Estate app has the motels. Go to one and press E (D-pad right) at the room's door.", 1},
            {"work", "Work a delivery shift for somebody", "Find Work, below, shows who needs a hand today. Drive over for the first order, then bring each one to the customer's door.", 1},
            {"cash", "Get $2,500 together", "Your cash and BuckMe count together. Work another shift, or make it any other way you know.", 2500, true}}},
        {"Wheels and Grease", "There's always some wreck for sale in the Cars app, and I know somebody who lets one go for next to nothing. Fix it up yourself and sell it. My cousin started like that.", 4000, {
            {"wreck", "Buy a project car", "Cars app, Project Cars. The cheapest one is a favor to Marisol.", 1},
            {"fixed", "Fix everything that's broken on it", "Stand beside the car and press E (D-pad right) for each repair, or have it done from its page in My Garage.", 1},
            {"flip", "Sell it for a profit", "Its page in My Garage says what it sells for now that nothing is broken.", 1},
            {"car", "Steal a car to order", "Underworld app, Car Orders: three cars that somebody wants today. Find one on the street and leave it at the garage on the map.", 1}}},
        {"Four Walls", "You can't live at my front desk forever. There are trailers for $10,000, or a fifth of that now and the rest by the day. It's not much, but the key is yours.", 8000, {
            {"homes", "Buy a home of your own", "Real Estate app. \"Buy with a loan\" is on every home's page.", 1},
            {"furniture", "Buy three things for it", "Rearrange House has a shop: you put the piece where you want it and pay for it there. The Furniture app works too.", 3},
            {"bed", "Sleep in your own bed", "Press E (D-pad right) at a bed in a home you own. No bed there? The Furniture app has plenty.", 1}}},
        {"Open for Business", "Wages make somebody else rich. Get a place of your own: a fifth of the price now, the rest by the day. Keep the shelves full and find somebody good to help you.", 15000, {
            {"biz", "Buy your first business", "Businesses app. The small shops and services start at about $85,000, or $17,000 with a loan.", 1},
            {"restock", "Do a restock run", "On its page in the Businesses app: Restock run. Full shelves sell 50% more for three days.", 1},
            {"shift", "Deliver for your own place", "Hold E (D-pad right) at one of its doors, and bring all the orders to the customers.", 1},
            {"hire", "Hire somebody", "On its page in the Businesses app: Staff. Who's looking for work changes every day.", 1}}},
        {"Somebody Noticed", "Your place is doing well, and people talk. One of them is Crane, who thinks half this city is spoken for. Don't let anybody push you out.", 25000, {
            {"trouble", "Get rid of Crane's people", "They'll come to one of your places, and you'll get a message. Drive over and press E (D-pad right) beside them. Or send them away from one of Crane's own doors.", 1},
            {"rep", "Bring a place to 4 stars", "Deliveries on time, full shelves and low prices make a place popular.", 1},
            {"biz", "Own two businesses", "Two loans at the same time are fine. Three is the most.", 2},
            {"protect", "Offer a shop your protection", "Underworld app, Protection. The owner comes out for a word when you get there.", 1}}},
        {"The Good Life", "You stood up to Crane! Now take a breath. Money is for living. Fill that house with people.", 40000, {
            {"livein", "Have somebody move in with you", "On your home's page in the Real Estate app. Jason or Lucia, whoever you aren't.", 1},
            {"party", "Throw a party at home", "On your home's page in the Real Estate app, while you're there.", 1},
            {"pet", "Get a pet", "The Pets app. They live at home, or come along.", 1},
            {"clothes", "Buy three new things to wear", "The Boutique app. A whole outfit counts for every piece in it.", 3}}},
        {"Turf War", "Crane is still out there with four places and plenty of nerve. The people at those doors are only there for the pay. Send them home, and watch the price drop.", 75000, {
            {"cleared", "Clear out Crane's people twice", "Crane's places are on the map and on this app's Crane page. Go up to the people at the door and press E (D-pad right).", 2},
            {"taken", "Take over one of Crane's places", "On the Crane page. Every time you send the people at a door away, that place gets cheaper.", 1},
            {"biz", "Own four businesses", "The one you took over counts.", 4},
            {"hideout", "Take over a gang's hideout", "Underworld app, Hideouts. Clear out the people there, then take it over from its page while you're standing in it.", 1}}},
        {"Vice City Is Yours", "Finish it. Buy Crane out, bring in real money, and get yourself a proper house. I want to see that view.", 150000, {
            {"taken", "Take over all of Crane's places", "The people at each door come back every day, and so can you.", kPlaces},
            {"income", "Make $15,000 a day", "All your businesses together, after costs and wages. Upgrades, staff and full shelves help most.", 15000, true},
            {"bighome", "Own a home worth $150,000", "Real Estate app. A loan counts.", 1}}}};
    return c;
}
const char* const kEnd = "Look at you. I still have the bag you left at my front desk. The city is yours now. Don't forget to visit.";

util::Ini g_ini;
bool g_loaded = false;
std::set<std::string> g_before;       // what rests
std::vector<std::string> g_crane;     // Crane's places, taken ones too
double g_sendAt = 0, g_next = 0;
struct Say { double at; std::string from, text; };
std::deque<Say> g_say;
std::mt19937 g_rng{GetTickCount() ^ 0xCA4E3u};

std::wstring path() { return worlds::dir() + L"career.ini"; }
void save();
Owed g_owed{g_ini, save};
void save() { g_ini.save(path(), "Vice Living: your career (the Career app). Delete this file to forget it."); }
void lists() {
    g_before.clear(), g_crane.clear();
    for (const std::string& s : util::split(g_ini.get("before"), '|')) if (!s.empty()) g_before.insert(s);
    for (const std::string& s : util::split(g_ini.get("crane.ids"), '|')) if (!s.empty()) g_crane.push_back(s);
}
void load() {
    if (g_loaded) return;
    g_loaded = true;
    g_ini.load(path());
    lists();
}
bool on() { load(); return g_ini.geti("on", 0) == 1; }
int chapter() { load(); return std::clamp(g_ini.geti("ch", 1), 1, kChapters + 1); }
std::string key(int ch, size_t k) { return util::fmt("done.%d.%zu", ch, k); }
int state(int ch, size_t k) { return g_ini.geti(key(ch, k), 0); }  // 1 done, 2 skipped

void say(const std::string& from, const std::string& text, double in = 0) { g_say.push_back({util::now() + in, from, text}); }

int64_t value(const Goal& g) {
    const std::string id = g.id;
    int64_t v = 0;
    if (id == "cash") return economy::moneyNow(&v) ? v : 0;
    if (id == "homes") return homes::countOwned(0);
    if (id == "bighome") return homes::countOwned(150000);
    if (id == "biz") return biz::countOwned(0);
    if (id == "rep") return biz::countOwned(40);
    if (id == "income") return biz::incomeNow();
    if (id == "livein") return livein::home().empty() || rests(livein::home()) ? 0 : 1;
    if (id == "taken") return std::count_if(g_crane.begin(), g_crane.end(), [](const std::string& c) { return g_ini.geti("gone." + c, 0) == 1; });
    if (id == "cleared" || id == "trouble") {  // nobody is left to send away once Crane owns nothing; and at Crane's own doors it's them too
        if (!g_crane.empty() && std::all_of(g_crane.begin(), g_crane.end(), [](const std::string& c) { return g_ini.geti("gone." + c, 0) == 1; })) return 99;
        if (id == "trouble") return g_ini.geti("n.trouble", 0) + g_ini.geti("n.cleared", 0);
    }
    return g_ini.geti("n." + id, 0);
}
int64_t needed(const Goal& g) { return std::string(g.id) == "taken" && g.n == kPlaces ? std::max<int64_t>(1, int64_t(g_crane.size())) : g.n; }  // (out in the country there may be fewer)

int64_t worth(int ch) {  // all of a chapter's money. Starting over with what you have, what it paid before is off: those goals are met already
    const int64_t pay = chapters()[size_t(ch - 1)].pay;
    return g_ini.geti("nothing", 0) && economy::freshOn() ? pay : std::max<int64_t>(0, pay - _atoi64(g_ini.get("got." + std::to_string(ch), "0").c_str()));
}
int64_t payOf(int ch) {  // the chapter's money, less the share of what was skipped
    const Chapter& c = chapters()[size_t(ch - 1)];
    int64_t did = 0;
    for (size_t k = 0; k < c.goals.size(); ++k) did += state(ch, k) == 1;
    return (worth(ch) * did / int64_t(c.goals.size()) + 50) / 100 * 100;
}
void meetCrane() {
    if (!g_crane.empty()) return;
    g_crane = biz::rivalPlaces(kPlaces);
    std::string all;
    for (const std::string& id : g_crane) all += (all.empty() ? "" : "|") + id, g_ini.seti("crane." + id, kFirstAsk);
    g_ini.set("crane.ids", all);
    util::log("career: Crane has %zu places: %s", g_crane.size(), all.c_str());
}
void open(int ch) {  // a chapter begins
    if (ch > kChapters) return;
    say("Marisol", chapters()[size_t(ch - 1)].say, 8);
    if (ch == 5) meetCrane(), say("Crane", "Nice little place you have. Sell it while you still can.", 60), g_sendAt = util::now() + 240;
    if (ch >= 5) meetCrane();  // (chapter 5 was skipped by hand, or found nothing then)
}
void close(int ch) {  // a chapter is done: its money, and the next one
    const int64_t pay = payOf(ch);
    const std::string title = chapters()[size_t(ch - 1)].title;
    g_owed.add(pay);
    g_ini.seti("ch", ch + 1), g_ini.seti("day." + std::to_string(ch), economy::day() - g_ini.geti("began", 0) + 1), g_ini.set("paid." + std::to_string(ch), std::to_string(pay)), g_ini.set("got." + std::to_string(ch), std::to_string(_atoi64(g_ini.get("got." + std::to_string(ch), "0").c_str()) + pay)), save();
    util::log("career: chapter %d (%s) is done, %lld", ch, title.c_str(), (long long)pay);
    save();
    g_owed.pay("Career pay", pay, [ch, pay, title](const std::string& where) {
        util::notify(pay > 0 ? "Chapter done: %s. %s for you, %s" : "Chapter done: %s", title.c_str(), homes::moneyText(pay).c_str(), where.c_str());
        if (ch == kChapters)
            if (const std::string at = homes::gift(kTrophy); !at.empty()) bank::tell("Vice Living", "There's a trophy for you in storage at " + at + ": Rearrange House puts it where you want it.", "");
    });
    if (ch == kChapters) {
        say("Marisol", kEnd, 8);
        if (economy::freshOn()) say("Vice Living", "Your career is complete! What you had before it is still put aside: the Career app gives it back whenever you like.", 25);
    } else open(ch + 1);
    save(), phone::touch();
}
void look() {  // what has been reached since the last look
    const int ch = chapter();
    if (ch > kChapters) return;
    for (const std::string& id : g_crane) {  // a place of Crane's that's yours now
        if (g_ini.geti("gone." + id, 0) == 1 || !biz::isYours(id)) continue;
        g_ini.seti("gone." + id, 1), save();
        const bool last = !around();
        util::log("career: %s is taken from Crane%s", id.c_str(), last ? ", the last one" : "");
        if (last) say("Crane", "Fine. You win. I hear the Keys are nice this time of year.", 6);
        else say("Crane", "Keep it. I was tired of the place anyway.", 6);
        phone::touch();
    }
    const Chapter& c = chapters()[size_t(ch - 1)];
    size_t over = 0;
    for (size_t k = 0; k < c.goals.size(); ++k) over += state(ch, k) != 0;
    for (size_t k = 0; k < c.goals.size(); ++k) {
        if (state(ch, k) || value(c.goals[k]) < needed(c.goals[k])) continue;
        g_ini.seti(key(ch, k), 1), save(), ++over;
        util::log("career: chapter %d: %s, %zu of %zu", ch, c.goals[k].id, over, c.goals.size());
        util::notify("Career: %s (%d of %d)", c.goals[k].text, int(over), int(c.goals.size()));
        phone::touch();
    }
    if (over >= c.goals.size()) close(ch);
}
void start(bool fromNothing) {
    std::map<std::string, std::string> had;  // what each chapter has paid so far: once is enough for those who start with what they have
    for (int c = 1; c <= kChapters; ++c) if (const std::string k = "got." + std::to_string(c); !g_ini.get(k).empty()) had[k] = g_ini.get(k);
    if (g_owed.sum() > 0) had["owed"] = g_ini.get("owed");
    g_ini = util::Ini{};
    for (const auto& kv : had) g_ini.set(kv.first, kv.second);
    std::string all;
    if (fromNothing) {
        std::vector<std::string> v, cars;
        homes::ownedIds(&v), biz::ownedIds(&v), garages::ownedIds(&v), garage::ownedNames(&cars), crime::ownedIds(&v);
        for (const std::string& s : cars) v.push_back("car." + s);
        for (std::string s : v) {
            std::replace(s.begin(), s.end(), '|', ' ');
            all += (all.empty() ? "" : "|") + s;
        }
    }
    g_ini.set("before", all), g_ini.seti("on", 1), g_ini.seti("ch", 1), g_ini.seti("began", economy::day()), g_ini.seti("nothing", fromNothing ? 1 : 0);
    lists(), g_say.clear(), g_sendAt = 0;
    save();
    util::log("career: started %s, %zu things rest", fromNothing ? "from nothing" : "with what you have", g_before.size());
    open(1);
    phone::touch();
}
}  // namespace

bool rests(const std::string& id) {
    load();
    return !g_before.empty() && on() && economy::freshOn() && g_before.count(id) != 0;
}
void alsoRests(const std::string& was, const std::string& id) {
    load();
    if (!g_before.count(was) || !g_before.insert(id).second) return;
    std::string all;
    for (const std::string& s : g_before) all += (all.empty() ? "" : "|") + s;
    g_ini.set("before", all), save();
}
std::string restsText() { return "That's from before your career: it waits until you end it"; }
bool around() {
    if (!on() || chapter() < 5 || chapter() > kChapters) return false;
    return std::any_of(g_crane.begin(), g_crane.end(), [](const std::string& c) { return g_ini.geti("gone." + c, 0) == 0; });
}
bool cranes(const std::string& id) {
    if (!g_loaded || g_crane.empty()) { load(); if (g_crane.empty()) return false; }
    return g_ini.geti("on", 0) == 1 && chapter() <= kChapters && std::find(g_crane.begin(), g_crane.end(), id) != g_crane.end() && g_ini.geti("gone." + id, 0) == 0;
}
int asks(const std::string& id) { return cranes(id) ? std::clamp(g_ini.geti("crane." + id, kFirstAsk), kLeast, kFirstAsk) : 100; }
int doorFor(int i) {
    if (!around()) return 0;
    for (const std::string& id : g_crane)
        if (biz::indexOf(id) == i) return cranes(id) && !biz::isYours(id) && g_ini.geti("door." + id, -1) != economy::day() ? 3 : 0;
    return 0;
}
std::vector<int> doors() {
    std::vector<int> v;
    if (around()) for (const std::string& id : g_crane) if (const int i = biz::indexOf(id); doorFor(i)) v.push_back(i);
    return v;
}
void doorOver(int i, bool won) {
    for (const std::string& id : g_crane) {
        if (biz::indexOf(id) != i) continue;
        util::log("career: %s's people at %s: %s", "Crane", id.c_str(), won ? "sent away" : "still there");
        if (!won) return;
        const int was = asks(id), now = std::max(kLeast, was - kStep);
        g_ini.seti("door." + id, economy::day()), g_ini.seti("crane." + id, now), save();
        did("cleared");
        if (now < was) bank::tell("Vice Living", util::fmt("Crane's people have left %s. Crane asks %d%% of its price now, instead of %d%%.", biz::placeName(i).c_str(), now, was), "", true);
        else bank::tell("Vice Living", util::fmt("Crane's people have left %s. It won't get any cheaper than this.", biz::placeName(i).c_str()), "", true);
        if (now < was && g_ini.geti("n.cleared", 0) == 1) say("Crane", "You're making this expensive for both of us.", 20);
        phone::touch();
        return;
    }
}
bool sends(double now) { return g_sendAt > 0 && now >= g_sendAt && around(); }
void sent() { g_sendAt = 0; }
void midnight(std::vector<std::string>* news) {
    if (!around()) return;
    const int r = int(g_rng() % 100);
    if (r < 35) g_sendAt = util::now() + 60 + g_rng() % 240;
    else if (r < 50) {
        std::string name;
        const int rep = biz::worstDay(2, &name);
        if (rep >= 0) news->push_back("Crane has been telling stories about " + name + util::fmt(": its rating is %d.%d stars now", rep / 10, rep % 10));
    }
}
bool cheapWreck() {
    if (!on() || chapter() != 2) return false;
    return state(2, 0) == 0 && g_ini.geti("n.wreck", 0) == 0;
}
void did(const char* what, int n) {
    if (!on() || n <= 0) return;
    const std::string k = std::string("n.") + what;
    g_ini.seti(k, g_ini.geti(k, 0) + n), save();
    g_next = 0;  // looked at in a moment
}
void begun(bool fromNothing) { load(), start(fromNothing); }
void finish() {
    load();
    if (g_ini.geti("on", 0) == 0) return;
    biz::quitWork();
    g_ini.seti("on", 0), save(), g_say.clear(), g_sendAt = 0;
    util::log("career: ended in chapter %d", chapter());
    phone::touch();
}

void tick(double now) {
    if (now < g_next) return;
    g_next = now + 2;
    if (!parts::settled() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    load(), g_owed.look();  // (also when the career has ended since)
    if (!on()) return;
    if (story::on()) { for (Say& s : g_say) s.at = std::max(s.at, now + 5); return; }  // not in the middle of a mission
    look();
    if (chapter() == 5 && g_sendAt == 0 && state(5, 0) == 0) g_sendAt = now + (g_ini.geti("n.trouble", 0) ? 1e9 : 600);  // that goal needs them to come (again)
    for (size_t i = 0; i < g_say.size(); ++i) {
        if (now < g_say[i].at) continue;
        const Say s = g_say[i];
        g_say.erase(g_say.begin() + long(i));
        if (s.from == "Vice Living") bank::tell(s.from, s.text, "");
        else bank::tell(s.from, s.from + ": " + s.text, s.text);
        break;  // one at a time
    }
}

std::string phoneJson() {
    load();
    const int ch = chapter();
    std::string s = util::fmt("\"career\":{\"on\":%s,\"ch\":%d,\"of\":%d,\"fresh\":%s,\"nothing\":%s", on() ? "true" : "false", ch, kChapters, economy::freshOn() ? "true" : "false", g_ini.geti("nothing", 0) ? "true" : "false");
    s += ",\"story\":[";
    for (int k = 1; k <= kChapters; ++k) s += util::fmt("%s[%s,%lld,%d]", k > 1 ? "," : "", phone::js(chapters()[size_t(k - 1)].title).c_str(), (long long)chapters()[size_t(k - 1)].pay, g_ini.geti("day." + std::to_string(k), 0));
    s += "]";
    if (!on()) return s + "}";
    if (!g_before.empty() && economy::freshOn()) {  // (taken back early, or an older save: nothing rests any more)
        s += ",\"rests\":[";
        for (auto it = g_before.begin(); it != g_before.end(); ++it) s += (it == g_before.begin() ? "" : ",") + phone::js(*it);
        s += "]";
    }
    if (ch <= kChapters) {
        const Chapter& c = chapters()[size_t(ch - 1)];
        s += ",\"title\":" + phone::js(c.title) + ",\"say\":" + phone::js(c.say) + util::fmt(",\"pay\":%lld,\"goals\":[", (long long)worth(ch));
        for (size_t k = 0; k < c.goals.size(); ++k) {
            const Goal& g = c.goals[k];
            const int st = state(ch, k);
            const int64_t of = needed(g);
            int64_t v = st == 1 ? of : std::min(of, std::max<int64_t>(0, value(g)));
            if (g.money) v = v / 100 * 100;  // (not a new catalogue for every dollar)
            s += util::fmt("%s{\"id\":%s,\"t\":%s,\"h\":%s,\"n\":%lld,\"of\":%lld,\"m\":%s,\"s\":%d}", k ? "," : "", phone::js(g.id).c_str(), phone::js(g.text).c_str(), phone::js(g.how).c_str(), (long long)v, (long long)of,
                           g.money ? "true" : "false", st);
        }
        s += "]";
    } else s += ",\"say\":" + phone::js(kEnd);
    s += ",\"crane\":[";
    bool first = true;
    if (ch >= 5) for (const std::string& id : g_crane) {
        s += util::fmt("%s[%s,%d,%d,%d]", first ? "" : ",", phone::js(id).c_str(), asks(id), g_ini.geti("gone." + id, 0), doorFor(biz::indexOf(id)) ? 1 : 0);
        first = false;
    }
    return s + "],\"work\":" + biz::workJson() + ",\"shift\":" + phone::js(biz::workText()) + "}";
}

std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (act == "start") {
        if (on() && chapter() <= kChapters) return "Your career is under way";
        if (story::on()) return "Not during a mission";
        if (id != "nothing" || economy::freshOn()) { start(id == "nothing"); return "Your career begins"; }
        return economy::phoneAct("fresh", "career");  // begun() follows when your money is put aside
    }
    if (act == "stop") {
        if (!on()) return "No career is under way";
        if (economy::freshOn()) {
            const std::string r = economy::phoneAct("freshend", "career");  // finish() follows once the money is back
            return r != "Your money is on its way back" ? r : "Your career is over, and your money is on its way back";  // (or it's the other one's money, or a mission)
        }
        finish();
        return "Your career is over. What you bought is yours to keep";
    }
    if (act == "skip") {
        const int ch = chapter();
        if (!on() || ch > kChapters) return "Unknown request";
        const std::vector<Goal>& goals = chapters()[size_t(ch - 1)].goals;
        const size_t k = size_t(std::find_if(goals.begin(), goals.end(), [&](const Goal& g) { return id == g.id; }) - goals.begin());
        if (k >= goals.size()) return "That goal is behind you already";
        if (state(ch, k)) return "That goal is behind you already";
        g_ini.seti(key(ch, k), 2), save(), g_next = 0;
        util::log("career: chapter %d: %s skipped", ch, chapters()[size_t(ch - 1)].goals[k].id);
        phone::touch();
        return "Skipped";
    }
    if (act == "jobs") { biz::findWork(); phone::touch(); return "Here's who needs a hand today"; }
    if (act == "work") { const std::string r = biz::startWork(id); phone::touch(); return r; }
    if (act == "quit") { const std::string r = biz::quitWork(); phone::touch(); return r; }
    return "Unknown request";
}

std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "did") { const auto f = util::split(arg, ' '); if (f.empty() || f[0].empty()) return "did WHAT [N]"; did(f[0].c_str(), f.size() > 1 ? atoi(f[1].c_str()) : 1); return "noted"; }
    if (sub == "ch") {  // ch N: that chapter begins now (tests)
        g_ini.seti("ch", std::clamp(atoi(arg.c_str()), 1, kChapters)), save(), open(chapter()), save(), phone::touch();
        return util::fmt("chapter %d", chapter());
    }
    if (sub == "send") { if (!around()) return "Crane isn't around"; g_sendAt = 1; return "on their way"; }
    if (sub == "json") return phoneJson();
    if (sub == "act") { const size_t sp = arg.find(' '); return phoneAct(arg.substr(0, sp), sp == std::string::npos ? "" : arg.substr(sp + 1)); }
    if (sub == "forget") { g_ini = util::Ini{}, lists(), g_say.clear(), g_sendAt = 0; DeleteFileW(path().c_str()); phone::touch(); return "forgotten"; }
    std::string s = util::fmt("on %d, chapter %d, %zu rest, %zu of Crane's, %zu to say, send in %.0f;", on() ? 1 : 0, chapter(), g_before.size(), g_crane.size(), g_say.size(), g_sendAt > 0 ? g_sendAt - util::now() : -1.0);
    if (const int ch = chapter(); ch <= kChapters) {
        const Chapter& c = chapters()[size_t(ch - 1)];
        for (size_t k = 0; k < c.goals.size(); ++k) s += util::fmt(" %s %lld/%lld%s", c.goals[k].id, (long long)value(c.goals[k]), (long long)needed(c.goals[k]), state(ch, k) == 1 ? " done" : state(ch, k) == 2 ? " skipped" : "");
    }
    for (const std::string& id : g_crane) s += util::fmt("; %s %d%%%s%s", id.c_str(), asks(id), g_ini.geti("gone." + id, 0) ? " taken" : "", doorFor(biz::indexOf(id)) ? " guarded" : "");
    return s;
}
}  // namespace career
