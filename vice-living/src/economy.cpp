// The economy (issue #12): what makes money something to look after. Prices move by district, places cost money to run,
// homes have bills, homes and businesses can be bought with a loan, and every midnight is written down in the Books.
//
// This file keeps what belongs to no single place: the rules, the day counter, the market, the loans and the books.
// businesses.cpp runs midnight and works out each business; homes.cpp works out rent, bills and what a home is worth.
//
// Two files in the data folder: economy.ini, written once with its explanations and only read after that (it is the
// player's), and economy-state.ini, which is ours.
#include "worlds.h"
#include "config.h"
#include "career.h"
#include "kerosene.h"
#include "story.h"

#include <atomic>
#include <cmath>
#include <ctime>
#include <functional>
#include <memory>
#include <random>

namespace homes {
bool charge(int64_t price, std::string* how);
std::string cantAfford(int64_t price);
std::string moneyText(int64_t v);
std::string payBack(int64_t amount);
int64_t toBuckMe(int64_t amount);  // how much of it BuckMe took
bool takeAllBut(int64_t keep, const std::function<void(int64_t)>& took, std::string* why);
}
namespace homes { bool isYours(const std::string& id); }
namespace biz { bool isYours(const std::string& id); int64_t held(); void hold(int64_t amount); int64_t takeHeld(int64_t most); }
namespace needs { void set(bool to); bool on(); }
namespace fitting { char playing(); }
namespace phone { std::string js(const std::string& s); void touch(); }

namespace economy {
struct Day { int64_t takings = 0, costs = 0, rent = 0, bills = 0, loans = 0, fees = 0; int64_t net() const; };
int64_t Day::net() const { return takings - costs + rent - bills - loans - fees; }

namespace {
util::Ini g_set, g_state;
bool g_loaded = false;

struct Loan { std::string kind, id, name; int64_t left = 0, daily = 0; int days = 0; };  // left: what paying it off today costs
std::vector<Loan> g_loans;

constexpr int kMaxLoans = 3, kHistory = 14, kWeek = 7;

const char* const kSettings =
    "# Vice Living's economy. Change a number, save the file and start the game again.\n"
    "# The easiest switch is in the phone, not here: Businesses > Books and Loans > Economy.\n"
    "\n"
    "# How much businesses take in, how much everything costs to buy, how much businesses cost to run and how high the\n"
    "# bills at home are, in percent (100 = as intended, 50 = half, 200 = double).\n"
    "income_percent=100\n"
    "price_percent=100\n"
    "costs_percent=100\n"
    "bills_percent=100\n"
    "\n"
    "# 1 = on, 0 = off.\n"
    "# market: prices go up and down in each part of the map.   loans: buying with a loan.\n"
    "# tenants: tenants can pay late, need a repair or move out.\n"
    "market=1\n"
    "loans=1\n"
    "tenants=1\n";

std::wstring dir(const wchar_t* f) { return util::dataDir() + L"\\" + f; }

std::mt19937& rng() { static std::mt19937 r{std::random_device{}()}; return r; }

int64_t num(const std::string& s) { return _atoi64(s.c_str()); }

void saveLoans() {
    std::string all;
    for (const Loan& l : g_loans) {
        std::string name = l.name;
        for (char& c : name) if (c == '|' || c == ';') c = ' ';
        all += (all.empty() ? "" : ";") + util::fmt("%s|%s|%s|%lld|%lld|%d", l.kind.c_str(), l.id.c_str(), name.c_str(), (long long)l.left, (long long)l.daily, l.days);
    }
    g_state.set("loans", all);
}

void save() { g_state.save((worlds::dir() + L"economy-state.ini"), "# Vice Living's own notes about prices, loans and the books. The settings are in economy.ini.\n"); }

void load() {
    if (g_loaded) return;
    g_loaded = true;
    if (!util::fileExists(dir(L"economy.ini"))) util::writeFile(dir(L"economy.ini"), kSettings);
    g_set.load(dir(L"economy.ini"));
    g_state.load((worlds::dir() + L"economy-state.ini"));
    for (const std::string& one : util::split(g_state.get("loans"), ';')) {
        const std::vector<std::string> f = util::split(one, '|');
        if (f.size() < 6) continue;
        Loan l;
        l.kind = f[0]; l.id = f[1]; l.name = f[2]; l.left = num(f[3]); l.daily = num(f[4]); l.days = atoi(f[5].c_str());
        if (l.left > 0 && l.days > 0) g_loans.push_back(l);
    }
}

int percent(const char* key, int lo, int hi) { load(); return std::clamp(g_set.geti(key, 100), lo, hi); }

float indexOf(const std::string& district) { load(); return std::clamp(g_state.getf("idx." + district, 100.f), 70.f, 135.f); }

int64_t round5000(int64_t v) { return std::max<int64_t>(5000, (v + 2500) / 5000 * 5000); }
}  // namespace

// ---- the rules -----------------------------------------------------------------------------------
int mode() { load(); return std::clamp(g_state.geti("mode", 1), 0, 2); }  // 0 relaxed (as before v1.19), 1 normal, 2 hard
const char* modeName(int m) { return m == 0 ? "Relaxed" : m == 2 ? "Hard" : "Normal"; }
bool marketOn() { return mode() > 0 && g_set.geti("market", 1) != 0; }
bool loansOn() { load(); return g_set.geti("loans", 1) != 0; }
bool tenantsOn() { return mode() > 0 && g_set.geti("tenants", 1) != 0; }
int incomePercent() { return percent("income_percent", 0, 1000) * (mode() == 2 ? 85 : 100) / 100; }
int costsPercent() { return mode() == 0 ? 0 : percent("costs_percent", 0, 1000) * (mode() == 2 ? 140 : 100) / 100; }
int billsPercent() { return mode() == 0 ? 0 : percent("bills_percent", 0, 1000) * (mode() == 2 ? 150 : 100) / 100; }

int chance(int n) { return std::uniform_int_distribution<int>(0, std::max(0, n - 1))(rng()); }  // 0..n-1

// ---- the calendar --------------------------------------------------------------------------------
int day() { load(); return g_state.geti("day", 0); }  // our own count of midnights

int weekday() {  // 0 Sunday .. 6 Saturday
    const int w = CLOCK::GET_CLOCK_DAY_OF_WEEK();
    return w >= 0 && w <= 6 ? w : day() % 7;
}

int dateNumber() {  // the game's date as a number that goes up by one at midnight; -1 when it makes no sense
    const int y = CLOCK::GET_CLOCK_YEAR(), m = CLOCK::GET_CLOCK_MONTH(), d = CLOCK::GET_CLOCK_DAY_OF_MONTH();
    if (y < 1900 || y > 2200 || m < 0 || m > 12 || d < 1 || d > 31) return -1;
    std::tm t{};
    t.tm_year = y - 1900; t.tm_mon = m; t.tm_mday = d; t.tm_hour = 12;
    const __time64_t s = _mkgmtime64(&t);
    return s < 0 ? -1 : (int)(s / 86400);
}

// ---- the market ----------------------------------------------------------------------------------
// Each district has an index: 100 is what the place is listed at. It wanders a few percent a day and is pulled back.
int64_t priceNow(const std::string& district, int64_t base) {
    const int pct = percent("price_percent", 10, 1000);
    if (!marketOn()) return pct == 100 ? base : round5000(base * pct / 100);
    return round5000((int64_t)((double)base * indexOf(district) / 100.0 * pct / 100.0));
}

// What homes cost and what they sell for (v1.21), set in the phone's Economy page: 10 to 500% of the usual price, and 0 to 100% of
// a home's price back when you sell it (80% is usual). A home keeps the setting it was bought at, so changing it earns nothing.
int homePrices() { load(); return std::clamp(g_state.geti("home_prices", 100), 10, 500); }
int homeSale() { load(); return std::clamp(g_state.geti("home_sale", 80), 0, 100); }

int indexPercent(const std::string& district) { return marketOn() ? (int)std::lround(indexOf(district)) : 100; }

int weekChange(const std::string& district) {  // percent, against the oldest price we remember of the last week
    if (!marketOn()) return 0;
    const std::vector<std::string> h = util::split(g_state.get("week." + district), ',');
    if (h.empty() || h[0].empty()) return 0;
    const float then = (float)atof(h[0].c_str());
    return then < 1.f ? 0 : (int)std::lround((indexOf(district) / then - 1.f) * 100.f);
}

void marketDay(const std::vector<std::string>& districts) {
    load();
    std::uniform_real_distribution<float> step(-3.f, 3.f);
    for (const std::string& d : districts) {
        const float was = indexOf(d);
        std::vector<std::string> h = util::split(g_state.get("week." + d), ',');
        if (h.size() == 1 && h[0].empty()) h.clear();
        h.push_back(util::fmt("%.1f", was));
        while (h.size() > kWeek) h.erase(h.begin());
        std::string all;
        for (const std::string& v : h) all += (all.empty() ? "" : ",") + v;
        g_state.set("week." + d, all);
        g_state.setf("idx." + d, std::clamp(was + (100.f - was) * 0.06f + step(rng()), 75.f, 130.f));
    }
    g_state.seti("day", day() + 1);
}

// "3% more than a week ago": for the menu and the phone. Empty when there is nothing to say.
std::string marketText(const std::string& district) {
    if (!marketOn()) return "";
    const int w = weekChange(district), i = indexPercent(district);
    std::string s = i >= 108 ? "Prices are high in " + district : i <= 92 ? "Prices are low in " + district : "Prices are normal in " + district;
    if (w) s += util::fmt(", %s %d%% this week", w > 0 ? "up" : "down", std::abs(w));
    return s;
}

// ---- what can't be paid --------------------------------------------------------------------------
int64_t overdue() { load(); return num(g_state.get("overdue", "0")); }

// Settles one or more midnights that ended below zero. Returns true when it was paid.
bool settle(int64_t amount) {
    load();
    std::string how;
    const bool enough = homes::cantAfford(amount).empty();  // also when the balances can't be read just now
    if (enough && homes::charge(amount, &how)) {
        g_state.set("overdue", "0");
        g_state.seti("late", 0);
        g_state.set("carried", "");
        save();  // now: a crash before the next save would charge it again
        util::log("economy: %lld paid (%s)", (long long)amount, how.c_str());
        return true;
    }
    g_state.set("overdue", util::fmt("%lld", (long long)amount));
    g_state.set("carried", enough ? "1" : "");
    if (enough) {  // the payment itself failed, not your purse: it goes to the next midnight, with no late day and no fee
        save();
        util::log("economy: %lld didn't go through, carried over to the next midnight", (long long)amount);
        return false;
    }
    g_state.seti("late", g_state.geti("late", 0) + 1);
    save();
    util::log("economy: %lld can't be paid, overdue for %d days", (long long)amount, g_state.geti("late", 0));
    return false;
}

void clearOverdue() { load(); g_state.set("overdue", "0"); g_state.seti("late", 0); g_state.set("carried", ""); save(); }

bool carried() { load(); return g_state.geti("carried", 0) != 0; }  // what is overdue only failed to go through

int64_t lateFee() {  // 5% a day, for a week at most: it never runs away
    const int64_t o = overdue();
    return o <= 0 || carried() || g_state.geti("late", 0) > 7 ? 0 : std::max<int64_t>(50, o * 5 / 100 / 10 * 10);
}

// ---- loans ---------------------------------------------------------------------------------------
int64_t downPayment(int64_t price) { return price / 5; }
int loanDays(const std::string& kind) { return kind == "home" ? 60 : 40; }
int64_t loanDaily(const std::string& kind, int64_t price) {
    const int64_t borrowed = price - downPayment(price);
    return (borrowed * (kind == "home" ? 115 : 112) / 100 / loanDays(kind) + 9) / 10 * 10;
}

std::string cantBorrow(int64_t price) {
    load();
    if (!loansOn()) return "Loans are switched off";
    if (overdue() > 0) return "Pay your overdue bills first";
    if (std::count_if(g_loans.begin(), g_loans.end(), [](const Loan& l) { return !career::rests(l.id); }) >= kMaxLoans) return "You have three loans already: pay one off first";
    return homes::cantAfford(downPayment(price));
}

void borrow(const std::string& kind, const std::string& id, const std::string& name, int64_t price) {
    load();
    Loan l;
    l.kind = kind; l.id = id; l.name = name;
    l.left = price - downPayment(price); l.daily = loanDaily(kind, price); l.days = loanDays(kind);
    g_loans.push_back(l);
    saveLoans(); save();
    util::log("economy: loan of %lld for %s, %lld a day for %d days", (long long)l.left, name.c_str(), (long long)l.daily, l.days);
}

int64_t owes(const std::string& kind, const std::string& id) {
    load();
    for (const Loan& l : g_loans) if (l.kind == kind && l.id == id) return l.left;
    return 0;
}

void closeLoan(const std::string& kind, const std::string& id) {
    load();
    g_loans.erase(std::remove_if(g_loans.begin(), g_loans.end(), [&](const Loan& l) { return l.kind == kind && l.id == id; }), g_loans.end());
    saveLoans(); save();
}

// From before a career from nothing (v1.24), or on something of a part of the mod that's switched off (v1.30): no payments for now.
static bool waits(const Loan& l) { return career::rests(l.id) || !config::part(l.kind == "home" ? config::Homes : config::Businesses); }
int64_t loansTotal() { load(); int64_t t = 0; for (const Loan& l : g_loans) if (!waits(l)) t += l.daily; return t; }

int64_t loansDay(std::vector<std::string>* news) {  // today's payments; what can't be paid becomes overdue, not a longer loan
    load();
    // A loan on a place that isn't yours any more (the game stopped in the middle of a sale) is closed.
    g_loans.erase(std::remove_if(g_loans.begin(), g_loans.end(), [](const Loan& l) {
        const bool gone = l.kind == "home" ? !homes::isYours(l.id) : !biz::isYours(l.id);
        if (gone) util::log("economy: the loan for %s is closed, the place is sold", l.name.c_str());
        return gone;
    }), g_loans.end());
    int64_t due = 0;
    for (Loan& l : g_loans) {
        if (waits(l)) continue;
        due += l.daily;
        l.left -= l.left / std::max(1, l.days);
        if (--l.days <= 0) { l.left = 0; news->push_back("The loan for " + l.name + " is paid off"); }
    }
    g_loans.erase(std::remove_if(g_loans.begin(), g_loans.end(), [](const Loan& l) { return l.days <= 0; }), g_loans.end());
    saveLoans();
    return due;
}

// ---- the books -----------------------------------------------------------------------------------
void write(const Day& d) {
    load();
    std::vector<std::string> h = util::split(g_state.get("books"), ';');
    if (h.size() == 1 && h[0].empty()) h.clear();
    h.push_back(util::fmt("%d|%lld|%lld|%lld|%lld|%lld|%lld", day(), (long long)d.takings, (long long)d.costs, (long long)d.rent, (long long)d.bills, (long long)d.loans, (long long)d.fees));
    while (h.size() > kHistory) h.erase(h.begin());
    std::string all;
    for (const std::string& v : h) all += (all.empty() ? "" : ";") + v;
    g_state.set("books", all);
    save();
}

bool introduced() { load(); return g_state.geti("intro", 0) != 0; }
void setIntroduced() { load(); g_state.seti("intro", 1); save(); }

int64_t aside() { load(); return std::max<int64_t>(0, num(g_state.get("aside", "0"))); }  // put aside for a fresh start
bool freshOn() { load(); return aside() > 0 || g_state.geti("fresh", 0) != 0; }  // savings and a linked bank account wait until it's over (homes.cpp)
void setMode(int m);
int64_t savings() {  // what of them can be spent: on a fresh start only what came in since (BuckMe can be full, and that's earned money)
    if (!freshOn()) return biz::held();
    const std::string then = g_state.get("fs.held");
    return then.empty() ? 0 : std::max<int64_t>(0, biz::held() - num(then));
}
// (v1.24) What a fresh start changes besides the money: the economy, needs, and for a career the overdue bills of what rests now
void noteBesides(bool bills) {
    if (!g_state.get("fs.mode").empty()) return;
    g_state.seti("fs.mode", mode()), g_state.seti("fs.needs", needs::on() ? 1 : 0), g_state.set("fs.held", std::to_string(biz::held()));
    if (bills) g_state.set("fs.overdue", std::to_string(overdue())), g_state.seti("fs.late", g_state.geti("late", 0)), g_state.set("overdue", "0"), g_state.seti("late", 0), g_state.set("carried", "");
    save();
}
void besidesBack() {
    if (g_state.get("fs.mode").empty()) return;  // begun with an older version: nothing written down
    const int m = g_state.geti("fs.mode", 1), late = g_state.geti("fs.late", 0);
    const bool need = g_state.geti("fs.needs", 0) != 0;
    if (const int64_t o = num(g_state.get("fs.overdue", "0")); o > 0) g_state.set("overdue", std::to_string(overdue() + o)), g_state.seti("late", std::max(late, g_state.geti("late", 0)));
    for (const char* k : {"fs.mode", "fs.needs", "fs.held", "fs.overdue", "fs.late"}) g_state.set(k, "");
    save(), setMode(m), needs::set(need);
}

// What a fresh start put aside is in our own file; what it was taken from is in the game's save. A crash before the game saved, or an
// older save loaded, brings one back without the other. So what you have (pocket and BuckMe) is written down while it matters (fs.last),
// with the most it has been on the fresh start, or the least since its end (fs.edge), and the game's date and time when the money was
// moved (fs.at; fs.took: when the fresh start began). The first good reading after a load is held against them. A save with an earlier
// time than that is from before it: the money it brings back isn't aside any more, or what it lacks is aside again. When the time says
// nothing (somebody set the clock back), the sums have to: more than you ever had on the fresh start, and what you had before it, give or
// take 5%; or less than you ever had since the end. Anything in between can be a save from the middle: then nothing changes. Money is
// never dropped on a guess.
std::atomic<bool> g_moving{false};  // our own transaction is running
std::atomic<bool> g_asLoaded{false};  // lab: as if a save had just been loaded
int64_t clockNow() {  // the game's date and time in minutes; -1 when it makes no sense
    const int d = dateNumber();
    return d < 0 ? -1 : int64_t(d) * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
}
bool moneyNow(int64_t* total) {  // pocket and BuckMe
    int64_t cash = 0, bal[4] = {};
    if (wallet::read(&cash) != wallet::Result::Ok || wallet::balances(bal) != wallet::Result::Ok) return false;
    *total = cash + bal[1];
    return true;
}
void remember(const char* kind, int64_t part, int64_t now, int64_t before) {
    g_state.set("fs.kind", kind), g_state.set("fs.bank", std::to_string(part)), g_state.set("fs.last", std::to_string(now));
    g_state.set("fs.edge", std::to_string(now)), g_state.set("fs.before", std::to_string(before));
    g_state.set("fs.at", std::to_string(clockNow()));
    g_state.set("fs.who", std::string(1, fitting::playing() ? fitting::playing() : '-')), g_state.set("fs.run", std::to_string(GetCurrentProcessId()));
}
// Every 2 s from businesses.cpp, on the UI fiber; `loaded`: a loading screen has just ended.
void watch(double now, bool loaded) {
    static double checkAt = -1, wroteAt = 0;
    static int64_t before = -1, ticked = -1;  // ticked: the game's time at the last turn of this session
    static bool first = true;
    load();
    const std::string kind = g_state.get("fs.kind");
    if (first) {  // another run of the game: its save has been loaded. The mod reloaded in the same run: only a payment that was cut short
        first = false;
        if (num(g_state.get("fs.paying", "0")) > 0 || (!kind.empty() && g_state.get("fs.run") != std::to_string(GetCurrentProcessId()))) loaded = true;
    }
    if (kind.empty() || g_moving) { ticked = -1; return; }
    if (g_asLoaded.exchange(false)) loaded = true;
    if (loaded) checkAt = now + 10.0, before = -1;
    // A clock that somebody sets back while you play is no older save: the times written down go back with it.
    if (const int64_t t = clockNow(); checkAt > 0 || t < 0) ticked = -1;
    else {
        if (ticked >= 0 && t < ticked) {
            for (const char* k : {"fs.at", "fs.took"})
                if (const int64_t w = num(g_state.get(k, "-1")); w >= 0) g_state.set(k, std::to_string(std::max<int64_t>(0, w - (ticked - t))));
            save();
        }
        ticked = t;
    }
    int64_t is = 0;
    if (!moneyNow(&is) || g_state.get("fs.who") != std::string(1, fitting::playing() ? fitting::playing() : '-')) return;
    const int64_t last = num(g_state.get("fs.last", "0")), part = num(g_state.get("fs.bank", "0"));
    const int64_t edge = num(g_state.get("fs.edge", "0")), had = num(g_state.get("fs.before", "0"));
    const int64_t clock = clockNow(), at = num(g_state.get("fs.at", "-1")), took = num(g_state.get("fs.took", "-1"));
    const bool older = clock >= 0 && at >= 0 && clock < at;  // this game's time is from before the money was moved
    if (checkAt > 0) {
        if (now < checkAt) return;
        if (is != before) { before = is, checkAt = now + 3.0; return; }  // two readings that agree
        checkAt = -1;
        if (const int64_t was = num(g_state.get("fs.paying", "0"))) {  // being paid in when the mod was stopped: what went in isn't aside any more
            const int64_t in = std::min(aside(), std::max<int64_t>(0, is - (was - 1)));
            util::log("economy: a payment was cut short: you had %lld and have %lld, so %lld of %lld went in", (long long)(was - 1), (long long)is, (long long)in, (long long)aside());
            g_state.set("aside", std::to_string(aside() - in)), g_state.set("fs.paying", "0"), g_state.set("fs.last", std::to_string(is)), save();
            return phone::touch();
        }
        g_state.set("fs.run", std::to_string(GetCurrentProcessId()));
        const char* how = older ? "its time is earlier" : "by the sums";
        if (kind == "take" && aside() > 0 && is > last &&
            (std::llabs(is - had) <= had / 20 ? older || (part >= 5000 && is > edge && is - last >= part / 2) : older && is >= had / 2 && is - last >= part / 2)) {
            util::log("economy: your money went from %lld to %lld over a load: the save is from before the fresh start (%s), %lld isn't aside any more", (long long)last, (long long)is, how, (long long)aside());
            // (what it was is kept: a save from the fresh start can be loaded after this one)
            g_state.set("fs.bank", std::to_string(aside())), g_state.set("fs.on", std::to_string(last)), g_state.set("fs.last", std::to_string(is));
            g_state.set("aside", "0"), g_state.seti("fresh", 0), g_state.set("fs.kind", "undone"), save(), besidesBack();
            util::notify("This save is from before your fresh start: your money is in it, and the fresh start is off");
            return phone::touch();
        }
        const int64_t on = num(g_state.get("fs.on", "0"));
        const bool again = kind == "back" ? is < last && (older ? clock >= took : is < edge && last - is >= 5000)
                         : kind == "undone" && !older && part > 0 && last - is >= std::max<int64_t>(1, part / 2) && std::llabs(is - on) <= std::max<int64_t>(2000, on / 10);
        if (again) {  // what was spent since stays spent: the things are still yours
            const int64_t back = kind == "undone" ? part : std::min(part, last - is);
            util::log("economy: your money went from %lld to %lld over a load: the save is from before %lld was given back (%s), %lld of it is aside again", (long long)last, (long long)is, (long long)part, how, (long long)back);
            g_state.set("aside", std::to_string(aside() + back)), g_state.seti("fresh", 1), remember("take", back, is, is + back);
            g_state.set("fs.at", std::to_string(took)), save(), noteBesides(false);
            util::notify("This save is from your fresh start: %s is put aside for you again", homes::moneyText(back).c_str());
            return phone::touch();
        }
        if (std::llabs(is - last) >= 5000) util::log("economy: your money went from %lld to %lld over a load: nothing changes (%s, edge %lld, before %lld%s)", (long long)last, (long long)is, kind.c_str(), (long long)edge, (long long)had, older ? ", its time is earlier" : "");
        if (!older) g_state.set("fs.last", std::to_string(is));
        save();
        return;
    }
    if (older) return;  // a game from before all this: what it has says nothing about yours
    if (kind == "take" ? is > edge : is < edge) g_state.set("fs.edge", std::to_string(is));  // written with fs.last, below
    // at once when it moved by much: a game closed in between would take the old sums for another save's (reviewed 25 Dec)
    if (is != last && (now - wroteAt > 10.0 || std::llabs(is - last) >= 1000)) wroteAt = now, g_state.set("fs.last", std::to_string(is)), save();
}
void setMode(int m) { load(); g_state.seti("mode", std::clamp(m, 0, 2)); save(); util::log("economy: %s", modeName(mode())); }

// A home that was fixed up and sold isn't for sale as a fixer-upper again for two weeks.
void noteFlip(const std::string& id) { load(); g_state.seti("flip." + id, day() + 14); save(); }
bool justFlipped(const std::string& id) { load(); return g_state.geti("flip." + id, 0) > day(); }

// ---- the phone and the lab -----------------------------------------------------------------------
std::string phoneJson() {
    load();
    std::string s = util::fmt("\"eco\":{\"fresh\":%s,\"aside\":%lld,\"homePrices\":%d,\"homeSale\":%d,\"mode\":%d,\"choose\":%d,\"day\":%d,\"overdue\":%lld,\"canLoan\":%s,\"loans\":[", freshOn() ? "true" : "false", (long long)aside(), homePrices(), homeSale(), mode(), tenantsOn() ? 1 : 0, day(), (long long)overdue(), loansOn() ? "true" : "false");
    for (size_t i = 0; i < g_loans.size(); ++i) {
        const Loan& l = g_loans[i];
        s += util::fmt("%s{\"kind\":%s,\"id\":%s,\"name\":%s,\"left\":%lld,\"daily\":%lld,\"days\":%d}", i ? "," : "", phone::js(l.kind).c_str(), phone::js(l.id).c_str(),
                       phone::js(l.name).c_str(), (long long)l.left, (long long)l.daily, l.days);
    }
    s += "],\"books\":[";
    bool first = true;
    for (const std::string& one : util::split(g_state.get("books"), ';')) {
        const std::vector<std::string> f = util::split(one, '|');
        if (f.size() < 7) continue;
        s += util::fmt("%s[%lld,%lld,%lld,%lld,%lld,%lld,%lld]", first ? "" : ",", (long long)num(f[0]), (long long)num(f[1]), (long long)num(f[2]), (long long)num(f[3]), (long long)num(f[4]), (long long)num(f[5]), (long long)num(f[6]));
        first = false;
    }
    s += "],\"market\":{";
    first = true;
    if (marketOn())
        for (const auto& p : g_state.kv)
            if (p.first.compare(0, 4, "idx.") == 0) {
                const std::string d = p.first.substr(4);
                s += util::fmt("%s%s:[%d,%d]", first ? "" : ",", phone::js(d).c_str(), indexPercent(d), weekChange(d));
                first = false;
            }
    return s + "}}";
}

// The phone's requests: mode0-2, payoff (id: "home/ID" or "biz/ID"), payextra ("home/ID/AMOUNT"), paybills, withdraw.
std::string phoneAct(const std::string& act, const std::string& id) {
    load();
    if (act.compare(0, 4, "mode") == 0 && act.size() == 5) {
        setMode(act[4] - '0');
        return util::fmt("The economy is now %s", modeName(mode()));
    }
    // A fresh start (v1.22): play from the bottom up without losing anything. Your money but $500 is put aside, the economy goes to
    // Hard and needs come on. It's all given back when you end it.
    if (act == "fresh") {
        if (freshOn()) return "You're on a fresh start already";
        if (story::on()) return "Not during a mission";
        jobs::post("A fresh start", [forCareer = id == "career", mark = std::shared_ptr<void>((g_moving = true, nullptr), [](void*) { g_moving = false; })] {
            if (freshOn()) return;
            std::string why;
            int64_t all = 0;
            if (!moneyNow(&all)) return util::notify("Your money can't be read just now: try again in a moment");
            const bool ok = homes::takeAllBut(500, [all](int64_t part) {
                g_state.set("aside", std::to_string(aside() + part)), g_state.seti("fresh", 1), remember("take", aside(), all - aside(), all);
                g_state.set("fs.took", g_state.get("fs.at")), save();
            }, &why);
            if (!ok) {  // BuckMe didn't let go of it: what came out of your pocket goes back, and there's no fresh start
                const int64_t cash = aside();
                if (cash) homes::payBack(cash);
                g_state.set("aside", "0"), g_state.seti("fresh", 0), g_state.set("fs.kind", ""), save();
                util::log("economy: no fresh start: %s", why.c_str());
                util::notify("Your money couldn't be put aside just now (%s): no fresh start%s. Try again in a moment", why.c_str(), cash ? ", and your cash is in BuckMe" : "");
                return phone::touch();
            }
            const int64_t got = aside();
            g_state.seti("fresh", 1), save();
            noteBesides(forCareer), setMode(forCareer ? 1 : 2), needs::set(true);
            util::log("economy: a fresh start, %lld put aside", (long long)got);
            if (forCareer) career::begun(true);
            if (got > 0) util::notify("A fresh start: %s is put aside for you. A motel is a good first night.", homes::moneyText(got).c_str());
            else util::notify("A fresh start: you had less than $500, so nothing is put aside");
            phone::touch();
        });
        return "Starting fresh";
    }
    if (act == "freshend") {
        if (!freshOn()) return "Nothing is put aside";
        if (story::on()) return "Not during a mission";
        if (const std::string who = g_state.get("fs.who"); aside() > 0 && (who == "M" || who == "F") && who != std::string(1, fitting::playing() ? fitting::playing() : '-'))
            return util::fmt("It's %s money: play as %s to take it back", who == "F" ? "Lucia's" : "Jason's", who == "F" ? "Lucia" : "Jason");
        jobs::post("Your money back", [ends = id == "career", mark = std::shared_ptr<void>((g_moving = true, nullptr), [](void*) { g_moving = false; })] {
            const int64_t had = aside();
            if (!freshOn()) { if (ends) career::finish(); return; }
            int64_t all = 0;
            if (had > 0 && !moneyNow(&all)) return util::notify("BuckMe can't be read just now: try again in a moment");
            // paid in first, then taken off; fs.paying (what you had before, plus one) settles it when the mod is stopped in between
            if (had > 0) g_state.set("fs.paying", std::to_string(all + 1)), save();
            const int64_t in = homes::toBuckMe(had);
            g_state.set("aside", std::to_string(had - in)), g_state.set("fs.paying", "0"), remember("back", in, all + in, all), save();
            const std::string to = in >= had ? "to BuckMe" : homes::payBack(had - in);  // what BuckMe is too full for: the bank, or your savings
            g_state.set("aside", "0"), g_state.seti("fresh", 0), save(), besidesBack();
            if (ends) career::finish();  // only once the money is back
            util::log("economy: the fresh start is over, %lld back", (long long)had);
            if (had > 0) util::notify("Your %s is back: %s", homes::moneyText(had).c_str(), in > 0 && in < had ? ("most of it in BuckMe, the rest " + to).c_str() : to.c_str());
            else util::notify("The fresh start is over");
            phone::touch();
        });
        return "Your money is on its way back";
    }
    if (act == "hpup" || act == "hpdown" || act == "hpusual") {  // what homes cost
        g_state.seti("home_prices", act == "hpusual" ? 100 : std::clamp(homePrices() + (act == "hpup" ? 10 : -10), 10, 500)), save();
        util::log("economy: homes cost %d%%", homePrices());
        return util::fmt("Homes cost %d%% of the usual price", homePrices());
    }
    if (act == "svup" || act == "svdown" || act == "svusual") {  // and sell for
        g_state.seti("home_sale", act == "svusual" ? 80 : std::clamp(homeSale() + (act == "svup" ? 10 : -10), 0, 100)), save();
        util::log("economy: homes sell for %d%%", homeSale());
        return util::fmt("You get %d%% of a home's price back", homeSale());
    }
    if (act == "paybills") {
        const int64_t o = overdue();
        if (o <= 0) return "Nothing is overdue";
        const std::string no = homes::cantAfford(o);
        if (!no.empty()) return no;
        jobs::post("Paying the bills", [] {
            const int64_t due = overdue();
            std::string how;
            if (due <= 0 || !homes::charge(due, &how)) return;
            clearOverdue();
            util::notify("Your overdue bills are paid: %s (%s)", homes::moneyText(due).c_str(), how.c_str());
            phone::touch();
        });
        return "Paid " + homes::moneyText(o);
    }
    if (act == "withdraw") {  // savings into BuckMe: what doesn't fit stays in them
        if (biz::held() <= 0) return "Your savings are empty";
        if (savings() <= 0) return "Your savings wait until the fresh start is over";
        jobs::post("Moving your savings", [] {
            const int64_t had = savings();
            if (had <= 0) return;
            const int64_t moved = homes::toBuckMe(had);  // paid in first, then taken off: a crash in between loses nothing
            if (moved > 0) biz::takeHeld(moved);
            util::notify(moved > 0 ? "%s moved out of your savings" : "BuckMe is full: your savings stay where they are", homes::moneyText(moved).c_str());
            phone::touch();
        });
        return "Moving your savings to BuckMe";
    }
    if (act == "payextra") {  // part of a loan early: the days stay, the daily payment goes down with it
        const size_t slash = id.find('/'), last = id.rfind('/');
        if (slash == std::string::npos || last == slash) return "Unknown request";
        const std::string kind = id.substr(0, slash), what = id.substr(slash + 1, last - slash - 1);
        const int64_t amount = num(id.substr(last + 1));
        if (amount <= 0) return "Unknown request";
        const int64_t left = owes(kind, what);
        if (left <= 0) return "There is no loan on that";
        if (amount >= left) return phoneAct("payoff", kind + "/" + what);
        const std::string no = homes::cantAfford(amount);
        if (!no.empty()) return no;
        jobs::post("Paying off part of a loan", [kind, what, amount] {
            std::string how;
            if (owes(kind, what) <= amount || !homes::charge(amount, &how)) return;
            for (Loan& l : g_loans)
                if (l.kind == kind && l.id == what) {
                    l.daily = std::max<int64_t>(1, (int64_t)std::ceil(double(l.daily) * double(l.left - amount) / double(l.left)));
                    l.left -= amount;
                    util::notify("%s paid off the loan (%s): %s left, %s a day", homes::moneyText(amount).c_str(), how.c_str(), homes::moneyText(l.left).c_str(), homes::moneyText(l.daily).c_str());
                }
            saveLoans(); save();
            phone::touch();
        });
        return util::fmt("%s paid off the loan", homes::moneyText(amount).c_str());
    }
    if (act == "payoff") {
        const size_t slash = id.find('/');
        const std::string kind = id.substr(0, slash), what = slash == std::string::npos ? "" : id.substr(slash + 1);
        const int64_t left = owes(kind, what);
        if (left <= 0) return "There is no loan on that";
        const std::string no = homes::cantAfford(left);
        if (!no.empty()) return no;
        jobs::post("Paying off a loan", [kind, what] {
            const int64_t due = owes(kind, what);
            std::string how;
            if (due <= 0 || !homes::charge(due, &how)) return;
            closeLoan(kind, what);
            util::notify("Loan paid off: %s (%s)", homes::moneyText(due).c_str(), how.c_str());
            phone::touch();
        });
        return "Paid off for " + homes::moneyText(left);
    }
    return "Unknown request";
}

std::string lab(const std::string& sub, const std::string& arg) {
    load();
    if (sub == "mode") { setMode(atoi(arg.c_str())); return util::fmt("economy mode %d %s", mode(), modeName(mode())); }
    if (sub == "date") return util::fmt("date number %d, weekday %d, %d-%d-%d %02d:%02d, our day %d", dateNumber(), weekday(), CLOCK::GET_CLOCK_YEAR(), CLOCK::GET_CLOCK_MONTH(), CLOCK::GET_CLOCK_DAY_OF_MONTH(),
                                        CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), day());
    if (sub == "add") { CLOCK::ADD_TO_CLOCK_TIME(atoi(arg.c_str()), 0, 0); return "clock moved on " + arg + " hours"; }
    if (sub == "index") {  // index <percent>|<district>
        const std::vector<std::string> f = util::split(arg, '|');
        if (f.size() < 2) return "index <percent>|<district>";
        g_state.setf("idx." + f[1], (float)atof(f[0].c_str())); save();
        return util::fmt("%s is at %d%%", f[1].c_str(), indexPercent(f[1]));
    }
    if (sub == "overdue") { g_state.set("overdue", util::fmt("%lld", (long long)num(arg))); g_state.seti("late", num(arg) > 0 ? 1 : 0); g_state.set("carried", ""); save(); return util::fmt("overdue %lld", (long long)overdue()); }
    if (sub == "state") return util::fmt("mode %d, day %d, overdue %lld, %d loans costing %lld a day", mode(), day(), (long long)overdue(), (int)g_loans.size(), (long long)loansTotal());
    if (sub == "savings") {  // savings [amount]: what they hold, or set it
        if (!arg.empty()) { biz::takeHeld(biz::held()); biz::hold(num(arg)); }
        return util::fmt("savings %lld", (long long)biz::held());
    }
    if (sub == "fsload") {  // fsload MONEY [BEFORE|-] [older]: as if a save were loaded now and you had had MONEY until then (BEFORE: before the fresh start; older: the save's time is from before the money moved)
        const auto f = util::split(arg, ' ');
        g_state.set("fs.last", std::to_string(num(arg))), g_state.set("fs.edge", std::to_string(num(arg)));
        if (f.size() > 1 && f[1] != "-") g_state.set("fs.before", f[1]);
        const bool older = f.size() > 2 && f[2] == "older";
        g_state.set("fs.at", std::to_string(clockNow() + (older ? 60 : 0)));
        if (older && g_state.get("fs.kind") == "back") g_state.set("fs.took", std::to_string(clockNow() - 60));
        save(), g_asLoaded = true;
        return "as after a load, from " + arg;
    }
    int64_t all = -1;
    if (sub == "fresh") moneyNow(&all);
    if (sub == "fresh") return util::fmt("fresh %d, money %lld, aside %lld, kind %s, from BuckMe %s, last %s, who %s, at %s, took %s, now %lld", freshOn() ? 1 : 0, (long long)all, (long long)aside(), g_state.get("fs.kind").c_str(), g_state.get("fs.bank").c_str(), g_state.get("fs.last").c_str(), g_state.get("fs.who").c_str(), g_state.get("fs.at").c_str(), g_state.get("fs.took").c_str(), (long long)clockNow());
    if (sub == "json") return phoneJson();
    return "economy: state date add mode index overdue savings json";
}
}  // namespace economy
