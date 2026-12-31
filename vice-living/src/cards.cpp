// cards.cpp (v1.29): see cards.h; the rules and how the guests play are in cardgame.h. The guests are a party's guests who sit down instead
// of dancing (party.cpp). What you bring to the table is paid when you open it and paid back when you get up; it stands in cards.ini
// until then, with what's in the pot of a hand that's still on, so that a closed game never costs you anything.
#include "cards.h"

#include <algorithm>

#include "cardgame.h"
#include "career.h"
#include "config.h"
#include "kerosene.h"
#include "owed.h"
#include "parts.h"
#include "party.h"
#include "worlds.h"

namespace homes { std::string cantAfford(int64_t price); bool payFor(int64_t price, std::string* how); std::string homeHereId(); std::string labelOf(const std::string& id); }
namespace economy { int dateNumber(); }
namespace needs { void fun(int by); }
namespace phone { void touch(); void cardsFile(const std::string& json); std::string js(const std::string& s); }

namespace cards {
namespace {
constexpr int64_t kStakes[] = {100, 500, 2000};  // what everybody brings; a bet is a twentieth of it
util::Ini g_ini;
bool g_read = false, g_opening = false, g_met = false;
std::wstring file() { return worlds::dir() + L"cards.ini"; }
void save() { g_ini.save(file(), "# Vice Living: Card Night. chips: what's yours on the table, paid back to you when you get up\n"); }
void load() { if (!g_read) g_read = true, g_ini.load(file()); }
Owed g_owed{g_ini, save};
cardgame::Table g_t;
std::string g_home;        // where the table stands, "" none
int64_t g_stake = 0;
int g_hands = 0;
double g_next = 0;
long long g_seq = 0;       // goes up with everything that changes on the table
std::string g_said;        // the last thing worth telling

int64_t yours() { return g_t.s.empty() ? 0 : g_t.s[0].chips + (g_t.phase == cardgame::Phase::Done ? 0 : g_t.s[0].put); }
void keep() { g_ini.set("chips", yours() > 0 ? std::to_string(yours()) : ""); save(); }
// The game's clock in minutes. What you brought was paid at a time of the game's: when a save from before that is loaded, its money was never touched.
int64_t clockNow() { const int d = economy::dateNumber(); return d < 0 ? -1 : int64_t(d) * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(); }
bool beforeIt() {
    const int64_t at = _atoi64(g_ini.get("at", "0").c_str()), now = clockNow();
    return at > 0 && now >= 0 && now + 15 < at;
}
void nothingOpen() { g_ini.set("chips", ""), g_ini.set("buyins", ""), g_ini.set("at", ""); }
std::string card(int c) { return std::string(1, "23456789TJQKA"[cardgame::rankOf(c)]) + "cdhs"[cardgame::suitOf(c)]; }
const char* phaseName() {
    switch (g_t.phase) {
    case cardgame::Phase::First: return "first";
    case cardgame::Phase::Draw: return "draw";
    case cardgame::Phase::Second: return "second";
    case cardgame::Phase::Done: return "done";
    default: return "idle";
    }
}
void show() {
    std::string s = util::fmt("{\"seq\":%lld,\"on\":%s,\"home\":%s,\"stake\":%lld,\"bet\":%lld,\"pot\":%lld,\"phase\":\"%s\",\"yours\":%s,\"call\":%lld,\"canRaise\":%s,\"hands\":%d,\"said\":%s,\"stakes\":[", ++g_seq, g_home.empty() ? "false" : "true",
                              phone::js(g_home).c_str(), (long long)g_stake, (long long)(g_t.s.empty() ? 0 : g_t.betNow()), (long long)g_t.pot(), phaseName(), g_t.yourTurn() ? "true" : "false",
                              (long long)(g_t.s.empty() ? 0 : g_t.toCall(0)), !g_t.s.empty() && g_t.canRaise(0) ? "true" : "false", g_hands, phone::js(g_said).c_str());
    for (size_t k = 0; k < std::size(kStakes); ++k) s += (k ? "," : "") + std::to_string(kStakes[k]);
    s += "],\"seats\":[";
    for (int k = 0; k < g_t.n(); ++k) {
        const cardgame::Seat& x = g_t.s[size_t(k)];
        const bool dealt = g_t.phase != cardgame::Phase::Idle && x.put > 0, open = dealt && (k == 0 || (g_t.shown && x.in));
        s += util::fmt("%s{\"n\":%s,\"chips\":%lld,\"in\":%s,\"dealer\":%s,\"did\":%s,\"won\":%lld,\"cards\":[", k ? "," : "", phone::js(x.name).c_str(), (long long)x.chips, x.in ? "true" : "false",
                       dealt && g_t.dealer == k ? "true" : "false", phone::js(x.did).c_str(), (long long)x.won);
        if (open) for (int c = 0; c < 5; ++c) s += (c ? ",\"" : "\"") + card(x.hand[size_t(c)]) + "\"";
        s += "],\"hand\":" + phone::js(open ? cardgame::kindName(cardgame::score(x.hand)) : "") + "}";
    }
    phone::cardsFile(s + "]}");
}
// How the hand ended, in words
void ended() {
    using namespace cardgame;
    int best = -1, winners = 0;
    for (int k = 0; k < g_t.n(); ++k) if (g_t.s[size_t(k)].won > 0) { ++winners; if (best < 0 || g_t.s[size_t(k)].won > g_t.s[size_t(best)].won) best = k; }
    if (best < 0) return;
    const Seat& w = g_t.s[size_t(best)];
    const std::string how = g_t.shown ? std::string(" with ") + util::lower(kindName(score(w.hand))) : ": everybody else folded";
    g_said = winners > 1 && w.won * 2 <= g_t.pot() + 1 ? "The pot is shared" : best == 0 ? "You win " + homes::moneyText(w.won) + how : w.name + " wins " + homes::moneyText(w.won) + how;
    ++g_hands;
    util::log("cards: hand %d: %s (pot %lld); you have %lld", g_hands, g_said.c_str(), (long long)g_t.pot(), (long long)g_t.s[0].chips);
    if (g_hands % 5 == 0) needs::fun(5);
}
void after() {  // you did something: the guests go on, and it's written down
    g_t.play();
    if (g_t.phase == cardgame::Phase::Done) ended();
    keep(), show();
}
// Whoever has sat down since the last hand gets a place at the table; whoever has gone gets up
void seats() {
    if (g_t.phase != cardgame::Phase::Idle && g_t.phase != cardgame::Phase::Done) return;
    const std::vector<party::Player> here = party::players();
    bool changed = false;
    for (size_t k = 1; k < g_t.s.size();)
        if (std::none_of(here.begin(), here.end(), [&](const party::Player& p) { return p.name == g_t.s[k].name; })) g_t.s.erase(g_t.s.begin() + long(k)), g_t.dealer = 0, changed = true;
        else ++k;
    for (const party::Player& p : here) {
        if (!p.sits || g_t.n() >= 5 || std::any_of(g_t.s.begin(), g_t.s.end(), [&](const cardgame::Seat& x) { return x.name == p.name; })) continue;
        cardgame::Seat x;
        x.name = p.name, x.chips = g_stake, x.bold = p.bold;
        g_t.s.push_back(x), changed = true, g_met = true;
        util::log("cards: %s sits down (boldness %.2f)", p.name.c_str(), p.bold);
        util::notify("%s sits down to play", p.name.c_str());
    }
    if (changed) show();
}
void getUp(const char* why) {  // the table is closed: what's yours goes back to you
    if (g_home.empty()) return;
    // (in the middle of a hand of yours: what you put in comes back too when it wasn't you who ended it)
    const bool never = beforeIt();
    const int64_t v = never ? 0 : yours(), won = v - g_stake * std::max(1, g_ini.geti("buyins", 1));
    util::log("cards: the table is closed (%s): %d hands, %lld back to you, %+lld", why, g_hands, (long long)v, (long long)won);
    const std::string word = won > 0 ? "you won " + homes::moneyText(won) : won < 0 ? "you lost " + homes::moneyText(-won) : "you broke even";
    nothingOpen();
    if (!g_met) g_ini.set("day", "");  // nobody came: that wasn't today's evening
    g_owed.add(v), save();
    if (never) util::log("cards: this save is from before the table: nothing was paid in it");
    else if (v > 0) g_owed.pay("card money", v, [word, v](const std::string& where) { util::notify("Card night's over: %s. %s is back with you, %s", word.c_str(), homes::moneyText(v).c_str(), where.c_str()); });
    else util::notify("Card night's over: %s", word.c_str());
    g_t = cardgame::Table{}, g_home.clear(), g_stake = 0, g_hands = 0, g_said.clear(), g_met = false;
    show(), phone::touch();
}
std::string openAt(const std::string& id, int stake) {
    if (!g_home.empty()) return "You have a table open already";
    if (g_opening) return "One moment";
    if (stake < 0 || stake >= int(std::size(kStakes))) return "Unknown request";
    if (homes::homeHereId() != id) return "Go home first: they come to where you are";
    if (!config::may(config::People)) return "Switched off: see Playing on a Server in the settings";
    if (g_ini.geti("day", 0) == economy::dateNumber() && g_ini.geti("day", 0) > 0) return "They've had enough cards for today. Tomorrow?";
    const int64_t v = kStakes[stake];
    if (const std::string no = homes::cantAfford(v); !no.empty()) return no;
    const std::string said = party::cardNight(id, homes::labelOf(id), [id, v, mark = parts::held(g_opening)]() -> std::string {  // called from its job, when there's room for them: pay now
        std::string how;
        if (!homes::payFor(v, &how)) return how;
        g_t = cardgame::Table{}, g_home = id, g_stake = v, g_hands = 0, g_met = false, g_said = "They're on their way";
        g_t.unit = std::max<int64_t>(2, v / 20);
        cardgame::Seat you;
        you.name = "You", you.chips = v;
        g_t.s.push_back(you);
        g_ini.seti("day", economy::dateNumber()), g_ini.seti("buyins", 1), g_ini.set("at", std::to_string(std::max<int64_t>(0, clockNow())));
        keep(), show(), phone::touch();
        util::log("cards: a table for %lld at %s (%s)", (long long)v, id.c_str(), how.c_str());
        return "";
    });
    return said;
}
}  // namespace

bool on() { return !g_home.empty(); }
std::string request(const std::string& act, const std::string& arg) {
    load();
    using cardgame::Phase;
    if (act == "open") { const size_t c = arg.rfind(':'); return c == std::string::npos ? "Unknown request" : openAt(arg.substr(0, c), atoi(arg.c_str() + c + 1)); }
    if (g_home.empty()) return "No table is open";
    if (act == "leave") {
        // Getting up in the middle of a hand folds it: what you put in stays in the pot.
        if (g_t.phase != Phase::Idle && g_t.phase != Phase::Done) { if (g_t.s[0].in) { g_t.s[0].in = false; } g_t.s[0].put = 0; }
        party::stop();
        getUp("you got up");
        return "You call it a night";
    }
    if (act == "deal") {
        seats();
        if (g_t.n() < 2) return g_met ? "Nobody is left to play with" : "They're still on their way";
        if (g_t.s[0].chips <= 0) return "You're out of chips";
        if (!g_t.deal()) return g_t.phase == Phase::Idle || g_t.phase == Phase::Done ? "Nobody else has chips left" : "The hand is still on";
        g_said.clear();
        after();
        return "Cards are dealt";
    }
    if (act == "again") {
        if (g_t.s[0].chips > 0 || (g_t.phase != Phase::Idle && g_t.phase != Phase::Done)) return "You still have chips";
        if (const std::string no = homes::cantAfford(g_stake); !no.empty()) return no;
        if (g_opening) return "One moment";
        const bool sent = jobs::post("chips", [v = g_stake, mark = parts::held(g_opening)] {
            std::string how;
            if (g_home.empty() || g_t.s.empty() || g_t.s[0].chips > 0) return;
            if (!homes::payFor(v, &how)) return util::notify("%s", how.c_str());
            if (g_home.empty() || g_t.s.empty()) {  // paying takes a moment, and the evening ended meanwhile
                g_owed.add(v), save();
                return g_owed.pay("card money", v, [v](const std::string& where) { util::notify("%s is back with you, %s", homes::moneyText(v).c_str(), where.c_str()); });
            }
            g_t.s[0].chips = v, g_t.s[0].put = 0;
            g_ini.seti("buyins", g_ini.geti("buyins", 1) + 1);
            keep(), show();
            util::notify("%s more on the table (%s)", homes::moneyText(v).c_str(), how.c_str());
        });
        return sent ? "Buying more chips" : "One moment";
    }
    if (!g_t.yourTurn()) return "It's not your turn";
    if (act == "change") {
        if (g_t.phase != Phase::Draw) return "Not now";
        g_t.change(0, atoi(arg.c_str()) & 31);
    } else {
        if (g_t.phase == Phase::Draw) return "Choose which cards to change first";
        if (act == "fold") g_t.fold(0);
        else if (act == "call") g_t.call(0);
        else if (act == "raise") g_t.raise(0);
        else return "Unknown request";
    }
    const std::string did = g_t.s[0].did;
    after();
    return did;
}
void tick(double now) {
    if (now < g_next) return;
    g_next = now + 0.5;
    load();
    if (!parts::settled() || parts::hidden()) return;  // (a save is being loaded: which one, and what's in its pockets, is known when it's there)
    if (g_home.empty()) {
        static double look = 0;
        if (g_opening || now < look) return;
        look = now + 20;
        if (const int64_t left = _atoi64(g_ini.get("chips", "0").c_str()); left > 0) {  // the game was closed at the table
            if (beforeIt()) util::log("cards: %lld on the table, but this save is from before it", (long long)left);
            else g_owed.add(left);
            nothingOpen(), save();
        }
        g_owed.look();
        return;
    }
    if (party::hereId() != g_home) return getUp("the guests are gone");
    seats();
    if (g_met && g_t.n() < 2) return party::stop(), getUp("nobody left");
}
std::string lab(const std::string& sub, const std::string& arg) {  // cards [ACT ARG | auto N | fresh]
    load();
    std::string r;
    if (sub == "fresh") g_ini.set("day", ""), save();
    else if (sub == "auto") {  // plays N hands for you, the way a guest does
        for (int k = 0; k < atoi(arg.c_str()) && ((g_t.phase != cardgame::Phase::Done && g_t.phase != cardgame::Phase::Idle) || (g_t.n() > 1 && g_t.deal())); ++k) {  // (the hand on the table first)
            for (int q = 0; q < 50 && g_t.phase != cardgame::Phase::Done; ++q) { g_t.play(); if (g_t.yourTurn()) g_t.guest(0); }
            ended();
        }
        keep(), show();
    } else if (!sub.empty()) r = request(sub, arg) + "; ";
    std::string s = r + util::fmt("table '%s' stake %lld, %s, pot %lld, %d hands;", g_home.c_str(), (long long)g_stake, phaseName(), (long long)g_t.pot(), g_hands);
    for (const cardgame::Seat& x : g_t.s) s += util::fmt(" %s %lld%s", x.name.c_str(), (long long)x.chips, x.in ? "" : " (out)");
    return s + util::fmt("; owed %lld", (long long)g_owed.sum());
}
}  // namespace cards
