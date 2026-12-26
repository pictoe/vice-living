// Kerosene - Businesses (2026-12-15): buy the places on the map (shops, restaurants, gas stations, motels, clubs,
// barbers, garages...) and they pay you every in-game day. The game has no business you can own in free roam
// (GAME-INTERNALS.md 7), so this is our own: the places come from Kerosene\locations.txt (named, with their district),
// prices and income are ours, steady per place. Income is paid at midnight (game clock) into BuckMe; what BuckMe can't
// hold goes to your savings. Kept in Kerosene\businesses.ini: own.<id>=1, paid.<id>, uncollected, lastday.
#include <utility>
#include <set>
#include "kerosene.h"
#include "labels.h"
// bank.cpp: the link to Leonida Account
namespace bank { bool linked(); bool allIncome(); bool add(int64_t, const std::string&); void tell(const std::string& from, const std::string& plain, const std::string& text, bool first = false); void news(const std::string& line); }
#include <functional>
#include <random>
namespace economy {  // economy.cpp: prices that move, running costs, loans, the books
void watch(double now, bool loaded); bool freshOn();
struct Day { int64_t takings = 0, costs = 0, rent = 0, bills = 0, loans = 0, fees = 0; int64_t net() const; };
int mode(); bool loansOn(); int incomePercent(); int costsPercent(); int chance(int n); int weekday(); int dateNumber();
int64_t priceNow(const std::string& district, int64_t base); std::string marketText(const std::string& district);
void marketDay(const std::vector<std::string>& districts);
int64_t overdue(); bool settle(int64_t amount); void clearOverdue(); int64_t lateFee(); bool carried();
int64_t downPayment(int64_t price); int loanDays(const std::string& kind); int64_t loanDaily(const std::string& kind, int64_t price);
std::string cantBorrow(int64_t price); void borrow(const std::string& kind, const std::string& id, const std::string& name, int64_t price);
int64_t owes(const std::string& kind, const std::string& id); void closeLoan(const std::string& kind, const std::string& id);
int64_t loansDay(std::vector<std::string>* news); void write(const Day& d);
bool introduced(); void setIntroduced();
}
namespace phone { void touch(); }
namespace needs { bool great(); }  // needs.cpp
namespace garages { std::vector<std::pair<Vector3, std::string>> houseFronts(); }  // garages.cpp: customers' driveways
namespace homes {  // homes.cpp: the most open flat ground near a place
std::string payBack(int64_t amount);
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
void day(int64_t* rent, int64_t* bills, std::vector<std::string>* news);  // homes.cpp: one midnight for your homes
void districts(std::vector<std::string>* out);  // homes.cpp: the areas its homes are in
int rentedCount();
bool openSpotNear(const Vector3& c, const std::vector<float>& rings, float zBand, const std::function<bool(const Vector3&)>& skip, Vector3* out, int* clearOut);
}

#include <algorithm>
#include <cmath>

namespace biz {
namespace {

struct Place {
    std::string id, name, district, region, category;
    Vector3 at{};
    int64_t price = 0, income = 0;
    int blip = 0;
    bool blipMine = false;  // the blip drawn is the owned kind
};
std::vector<Place> g_all;
std::vector<std::string> g_cats;
bool g_loaded = false;
util::Ini g_ini;
int g_main = -1, g_mine = -1, g_sale = -1, g_cat = -1, g_page = -1;
int g_cur = -1, g_curCat = 0;
int g_lastHour = -1;

struct Band { const char* cat; const char* shown; int64_t lo, hi; };
// price range per category; income is price / 40 a day (paid back in about 40 in-game days, ~32 hours of play)
const Band kBands[] = {
    {"Gas Stations", "Gas Stations", 350000, 750000},
    {"Food & Drink", "Restaurants & Bars", 120000, 480000},
    {"Shops", "Shops", 90000, 420000},
    {"Hotels & Motels", "Hotels & Motels", 400000, 1250000},
    {"Entertainment & Leisure", "Clubs & Venues", 250000, 950000},
    {"Services", "Services", 80000, 320000},
};
const Band* bandOf(const std::string& c) {
    for (const Band& b : kBands)
        if (c == b.cat) return &b;
    return nullptr;
}
// Not businesses: parks, landmarks, signs and the like that the community list files under these categories.
bool notABusiness(const std::string& name) {
    static const char* kSkip[] = {"park", "memorial", "statue", "sign", "beach", "trail", "church", "school", "stadium", "monument",
                                  "fountain", "garden", "lake", "river", "pier", "marina", "zoo", "museum", "library", "cemetery", "hospital",
                                  "underwater", "ruins"};
    const std::string n = util::lower(name);
    for (const char* k : kSkip)
        if (n.find(k) != std::string::npos) return true;
    return false;
}
std::string unquote(std::string s) {
    s = util::trim(s);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}
std::wstring iniPath() { return util::dataDir() + L"businesses.ini"; }
void saveIni() { g_ini.save(iniPath(), "Vice Living: your businesses (Businesses page). own.<place id>=1, paid.<id>: price paid, uncollected: your savings, money BuckMe had no room for"); }
bool owned(const Place& p) { return g_ini.geti("own." + p.id, 0) == 1; }

void load() {
    g_loaded = true;
    g_all.clear(), g_cats.clear();
    g_ini.load(iniPath());
    std::set<std::string> seen;  // the community list has a few places twice (Pizza This, La Cascara Motel): listed twice, one bought paid twice (v1.11.1)
    for (const std::string& raw : util::readLines(util::dataDir() + L"locations.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 9) continue;
        const Band* b = bandOf(util::trim(f[6]));
        if (!b) continue;
        Place p;
        p.id = util::trim(f[0]), p.region = util::trim(f[4]), p.district = util::trim(f[5]), p.category = b->cat, p.name = unquote(f[8]);
        if (p.district.empty() || p.district == "Leonida (unspecified)") p.district = "Rural Leonida";  // shown on the phone, by area
        if (p.name.empty() || notABusiness(p.name)) continue;
        if (!seen.insert(p.id).second) continue;
        if (p.id == "L306") continue;  // Taco Bomb, Kelly County: arriving there crashed the game 7 times (2026-12-15), owned or not
        p.at = game::vec(strtof(f[1].c_str(), nullptr), strtof(f[2].c_str(), nullptr), strtof(f[3].c_str(), nullptr));
        const uint32_t h = util::joaat(p.name.c_str());
        const int64_t raw2 = b->lo + int64_t(double(h % 1000) / 999.0 * double(b->hi - b->lo));
        p.price = (raw2 + 2500) / 5000 * 5000;
        p.income = (p.price / 40 + 50) / 100 * 100;
        if (std::find(g_cats.begin(), g_cats.end(), p.category) == g_cats.end()) g_cats.push_back(p.category);
        g_all.push_back(p);
    }
    std::sort(g_all.begin(), g_all.end(), [](const Place& a, const Place& b) { return a.district != b.district ? a.district < b.district : a.name < b.name; });
    util::log("businesses: %zu places for sale or owned", g_all.size());
}

std::string shownCat(const std::string& c) {
    const Band* b = bandOf(c);
    return b ? b->shown : c;
}
// ---- more to do (2026-12-19, #9): upgrades and restock runs ----
// Upgrades: up to 3 levels, each +20% income, costing a quarter of the price times the level (paid counts them, so a sale
// gives 80% of them back too). Restocked: +50% income for the next 3 paydays, after a run to a supplier and back.
constexpr int kMaxLevel = 3, kBoostDays = 3;
int levelOf(const Place& p) { return std::min(kMaxLevel, std::max(0, g_ini.geti("lvl." + p.id, 0))); }
int boostOf(const Place& p) { return std::max(0, g_ini.geti("boost." + p.id, 0)); }
// Rating (v1.17): 0 to 50 tenths of a star, 3 stars to start. Deliveries on time, restocks and upgrades raise it; late or
// dropped orders lower it. It moves income from -30% (no stars) through 0 (3 stars) to +20% (5 stars).
constexpr int kRepStart = 30;
int repOf(const Place& p) { return std::min(50, std::max(0, g_ini.geti("rep." + p.id, kRepStart))); }
void addRep(const Place& p, int d) { g_ini.seti("rep." + p.id, std::min(50, std::max(0, repOf(p) + d))); }
// Prices (v1.17), as The Sims' markup: low makes 15% less but customers like it (+0.1 star each payday), high makes 20% more
// and they grumble (-0.1 star each payday). 0 low, 1 normal, 2 high.
int priceOf(const Place& p) { return std::min(2, std::max(0, g_ini.geti("price." + p.id, 1))); }
const char* priceName(int k) { return k == 0 ? "Low" : k == 2 ? "High" : "Normal"; }
// A manager (v1.17): restocks the place by themself whenever its stock runs out, and takes a quarter of its income for it.
bool hasManager(const Place& p) { return g_ini.geti("mgr." + p.id, 0) == 1; }
std::string starsText(int rep) { return util::fmt("%d.%d stars", rep / 10, rep % 10); }
int64_t upgradeCost(const Place& p) { return levelOf(p) >= kMaxLevel ? 0 : (p.price / 4 * (levelOf(p) + 1) + 2500) / 5000 * 5000; }
// The books (v1.19, issue #12). Takings: 125% of the place's base income, moved by its level, rating, prices and stock and by
// the day of the week. Costs (rent, power, staff): 25% of the base whatever the day brings, a little more per level, and the
// manager's wage. A place left alone nets what it did before; a bad week with an empty shop can cost you.
int64_t takingsOf(const Place& p) {
    int64_t t = p.income * economy::incomePercent() / 100 * (economy::mode() == 0 ? 100 : 125) / 100;
    t = t * (100 + 20 * levelOf(p)) / 100 * (70 + repOf(p)) / 100 * (priceOf(p) == 0 ? 85 : priceOf(p) == 2 ? 120 : 100) / 100;
    if (economy::mode() == 0 && hasManager(p)) t = t * 75 / 100;  // relaxed: no costs, the manager takes a share as before
    return boostOf(p) > 0 ? t * 3 / 2 : t;
}
int64_t wageOf(const Place& p) { return p.income * 25 / 100 * (100 + 20 * levelOf(p)) / 100; }  // a manager's, a day
int64_t costsOf(const Place& p) {
    if (economy::mode() == 0) return 0;
    const int64_t run = p.income * 25 / 100 * (100 + 10 * levelOf(p)) / 100 * economy::costsPercent() / 100;
    return run + (hasManager(p) ? wageOf(p) : 0);
}
int64_t round100(int64_t v) { return (v >= 0 ? v + 50 : v - 50) / 100 * 100; }
int64_t incomeOf(const Place& p) { return round100(takingsOf(p) - costsOf(p)); }  // what an average day leaves you
// How busy a day is, in percent (0 Sunday .. 6 Saturday); every row averages 100 over the week.
int busy(const Place& p, int weekday) {
    static const int kNight[7] = {100, 80, 80, 90, 100, 120, 130}, kShops[7] = {95, 90, 90, 95, 100, 110, 120},
                     kStay[7] = {100, 85, 85, 90, 100, 120, 120}, kWork[7] = {70, 105, 105, 105, 105, 110, 100};
    const int d = ((weekday % 7) + 7) % 7;
    if (p.category == "Food & Drink" || p.category == "Entertainment & Leisure") return kNight[d];
    return p.category == "Shops" ? kShops[d] : p.category == "Hotels & Motels" ? kStay[d] : p.category == "Services" ? kWork[d] : 100;
}
int64_t priceOfPlace(const Place& p) { return economy::priceNow(p.district, p.price); }
// What it sells for: 80% of today's price and of what its upgrades cost, more with a good rating and less with a bad one.
int64_t worthOf(const Place& p) {
    int64_t up = 0;
    for (int k = 0; k < levelOf(p); ++k) up += (p.price / 4 * (k + 1) + 2500) / 5000 * 5000;
    return (priceOfPlace(p) + up) * 80 / 100 * (85 + repOf(p) / 2) / 100 / 100 * 100;
}
int64_t dailyTotal() {
    int64_t t = 0;
    for (const Place& p : g_all) t += owned(p) ? incomeOf(p) : 0;
    return t;
}
int64_t uncollected() { return _atoi64(g_ini.get("uncollected", "0").c_str()); }

// Income: into BuckMe, what it has no room for into your savings or the linked bank account (homes.cpp refund); all of it to
// the bank account with bank.ini income=bank.
void deposit(int64_t amount) {
    if (bank::linked() && bank::allIncome() && !economy::freshOn()) bank::add(amount, "Vice Living: business income");  // (not on a fresh start: the account waits until it's over)
    else homes::payBack(amount);
}

// Something happens at one of your places (v1.17), at most one a payday, about one payday in four: a review, a break-in
// (none at a place you've locked up at its door), a health inspection at a restaurant or bar (an upgraded place or one
// with a manager passes). Returns what the day's income loses to it. The dev command biz event KIND picks the next one.
std::string g_nextEvent;
int64_t dayEvent(std::vector<std::string>* news, bool* fine) {
    static std::mt19937 rng{GetTickCount() ^ 0x5EEDu};
    std::vector<int> mine;
    for (int i = 0; i < int(g_all.size()); ++i) if (owned(g_all[size_t(i)])) mine.push_back(i);
    if (mine.empty()) return 0;
    std::string kind = g_nextEvent;
    g_nextEvent.clear();
    Place& p = g_all[size_t(mine[std::uniform_int_distribution<size_t>(0, mine.size() - 1)(rng)])];
    if (kind.empty()) {
        const int r = std::uniform_int_distribution<int>(0, 99)(rng);
        const int badReview = priceOf(p) == 2 ? 10 : boostOf(p) == 0 ? 5 : 3;
        const bool isNew = g_ini.geti("new." + p.id, 0) > 0;  // the first three nights only good things happen (v1.21: a fine came the night it was bought)
        kind = r < 7 ? "review" : isNew ? "" : r < 7 + badReview ? "badreview" : r < 13 + badReview ? "breakin" : r < 18 + badReview && p.category == "Food & Drink" ? "inspection" : "";
    }
    for (int i : mine)
        if (const int64_t n = g_ini.geti("new." + g_all[size_t(i)].id, 0); n > 0) g_ini.set("new." + g_all[size_t(i)].id, n > 1 ? std::to_string(n - 1) : "");
    int64_t lost = 0;
    if (kind == "review") {
        addRep(p, 3);
        news->push_back(p.name + "\n\n" + util::fmt("A glowing review for %s: its rating is %s now", p.name.c_str(), starsText(repOf(p)).c_str()));
    } else if (kind == "badreview") {
        addRep(p, -2);
        news->push_back(p.name + "\n\n" + util::fmt("A bad review for %s%s: its rating is %s now", p.name.c_str(),
                                  priceOf(p) == 2 ? " (\"too expensive\")" : boostOf(p) == 0 ? " (\"half the shelves were empty\")" : "", starsText(repOf(p)).c_str()));
    } else if (kind == "breakin") {
        if (g_ini.geti("locked." + p.id, 0) == 1) {
            util::log("businesses: a break-in at %s was stopped by its locked doors", p.name.c_str());
            news->push_back(p.name + "\n\n" + util::fmt("Someone tried to break into %s last night, but it was locked up", p.name.c_str()));
        } else {
            lost = std::max<int64_t>(100, takingsOf(p) / 2 / 100 * 100);
            addRep(p, -1);
            news->push_back(p.name + "\n\n" + util::fmt("%s was broken into last night: %s of the day's takings gone. Lock it up at its door to keep thieves out.", p.name.c_str(),
                                      homes::moneyText(lost).c_str()));
        }
    } else if (kind == "inspection") {
        if (levelOf(p) > 0 || hasManager(p)) {
            addRep(p, 1);
            news->push_back(p.name + "\n\n" + util::fmt("%s passed a health inspection", p.name.c_str()));
        } else {
            lost = std::min<int64_t>(2500, std::max<int64_t>(100, takingsOf(p) / 4 / 100 * 100)), *fine = true;
            addRep(p, -1);
            news->push_back(p.name + "\n\n" + util::fmt("%s failed a health inspection: a %s fine. An upgrade or a manager would have passed it.", p.name.c_str(), homes::moneyText(lost).c_str()));
        }
    }
    if (!kind.empty()) util::log("businesses: event at %s: %s, lost %lld, rating %d", p.name.c_str(), kind.c_str(), (long long)lost, repOf(p));
    return lost;
}

// Every midnight that has passed: business takings and costs, rent, bills and loan payments, settled as one sum.
void payday(int days = 1) {
    std::vector<std::string> news, areas;
    homes::districts(&areas);
    for (const Place& p : g_all) if (std::find(areas.begin(), areas.end(), p.district) == areas.end()) areas.push_back(p.district);
    // Places bought before v1.19 had no costs or bills: the first midnight only tells about them, the next one counts.
    const bool firstTime = !economy::introduced() && economy::mode() != 0;
    economy::Day sum;
    int n = 0;
    bool waived = false;  // the first midnight let costs or bills off: tell about them, also when nothing else moved today
    for (int k = 0; k < days; ++k) {
        economy::marketDay(areas);
        economy::Day d;
        bool fine = false;
        const int64_t lost = dayEvent(&news, &fine);
        (fine ? d.fees : d.takings) += fine ? lost : -lost;
        const int weekday = economy::weekday() - (days - k);  // the day that just ended
        n = 0;
        for (Place& p : g_all) {
            if (!owned(p)) continue;
            ++n;
            const int64_t mood = economy::mode() == 0 ? 100 : int64_t(busy(p, weekday)) * (85 + economy::chance(31)) / 100;
            d.takings += takingsOf(p) * mood / 100 / 10 * 10;
            d.costs += costsOf(p) / 10 * 10;
            if (priceOf(p) != 1) addRep(p, priceOf(p) == 0 ? 1 : -1);  // how the customers take its prices
            if (boostOf(p) > 0) {  // a restock lasts kBoostDays paydays
                g_ini.seti("boost." + p.id, boostOf(p) - 1);
                if (boostOf(p) == 0 && !hasManager(p)) news.push_back(p.name + "\n\n" + p.name + " needs restocking: its extra income has run out");
            }
            if (hasManager(p) && boostOf(p) == 0) {  // the manager restocks it for the next days
                g_ini.seti("boost." + p.id, kBoostDays);
                util::log("businesses: the manager restocked %s", p.name.c_str());
            }
        }
        d.takings = std::max<int64_t>(0, d.takings);
        homes::day(&d.rent, &d.bills, &news);
        if (firstTime && k == 0) waived |= d.costs > 0 || d.bills > 0, d.costs = d.bills = 0;
        d.loans = economy::loansDay(&news);
        economy::write(d);
        sum.takings += d.takings, sum.costs += d.costs, sum.rent += d.rent, sum.bills += d.bills, sum.loans += d.loans, sum.fees += d.fees;
    }
    saveIni();
    const size_t kMost = 4;  // a long sleep can bring a lot of news
    for (size_t i = 0; i < news.size() && i < kMost; ++i) bank::news(news[i]);
    if (news.size() > kMost) util::log("economy: %zu more notes not shown", news.size() - kMost);
    const int64_t biz = sum.takings - sum.costs - sum.fees, old = economy::overdue(), late = economy::lateFee();
    const int64_t today = biz + sum.rent - sum.bills - sum.loans, net = today - old - late;
    util::log("businesses: payday %lld from %d places, rent %lld from %d homes, bills %lld, loans %lld, overdue %lld + %lld, net %lld, %d day(s)", (long long)biz, n, (long long)sum.rent, homes::rentedCount(),
              (long long)sum.bills, (long long)sum.loans, (long long)old, (long long)late, (long long)net, days);
    phone::touch();
    if (!n && !sum.rent && !sum.bills && !sum.loans && !old && !waived) return;
    bool paid = true;
    if (net >= 0) {
        if (old > 0) economy::clearOverdue();
        if (net > 0) deposit(net);
    } else paid = economy::settle(-net);
    if (firstTime) {
        economy::setIntroduced();
        bank::tell("Vice Living", "New: from the next midnight your places have running costs and bills, and prices move. The Businesses app shows it all under Books and Loans, and you can switch it to Relaxed there.", "", true);
    }
    if (!n && !sum.rent && !sum.bills && !sum.loans && !old) return;  // (only the notice to show)
    std::string what;
    const auto part = [&](const std::string& t) { what += (what.empty() ? "" : ", ") + t; };
    if (n) part((n == 1 ? std::string("business ") : std::string("businesses ")) + homes::moneyText(biz));
    if (sum.rent) part("rent " + homes::moneyText(sum.rent));
    if (sum.bills) part("bills " + homes::moneyText(-sum.bills));
    if (sum.loans) part("loans " + homes::moneyText(-sum.loans));
    if (old) part("overdue " + homes::moneyText(-(old + late)));
    if (!paid && economy::carried()) bank::tell("Vice Living", util::fmt("Today's payment didn't go through: %s. %s is added to the next midnight, with nothing on top (or pay it in the Businesses app, Books and Loans).", what.c_str(), homes::moneyText(-net).c_str()), "", true);
    else if (!paid) bank::tell("Vice Living", util::fmt("You can't cover today: %s. %s is overdue, and it grows 5%% a day for a week at most (Businesses app, Books and Loans).", what.c_str(), homes::moneyText(-net).c_str()), "", true);
    else bank::tell("Vice Living", util::fmt("%s: %s%s (%s)", days > 1 ? util::fmt("The last %d days", days).c_str() : "Today", net > 0 ? "+" : "", homes::moneyText(net).c_str(), what.c_str()), "", true);
    util::log("businesses: uncollected now %lld", (long long)uncollected());
}

// The place's ground height: locations.txt has none (z 0), and a blip under the ground crashed the game when you came
// near it (Taco Bomb, 6 times, 2026-12-15). Learned on a visit (Go There) or when you come within 120 m.
float knownZ(const Place& p) { return strtof(g_ini.get("z." + p.id, "0").c_str(), nullptr); }
void learnZ(const Place& p, float z) {
    if (!std::isfinite(z) || z == 0.f || std::fabs(knownZ(p) - z) < 0.5f) return;
    g_ini.set("z." + p.id, util::fmt("%.1f", z)), saveIni();
}
float groundUnder(const Place& p) {
    const Vector3 me = game::coords(game::me());
    if (std::hypot(me.x - p.at.x, me.y - p.at.y) > 120.f) return 0.f;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(p.at.x, p.at.y, me.z + 80.f), game::vec(p.at.x, p.at.y, me.z - 80.f), 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return 0.f;
    return end[2];
}

uint32_t iconOf(const Place& p) {
    if (p.category == "Gas Stations") return labels::kPump;
    if (p.category == "Food & Drink") return labels::kCutlery;
    if (p.category == "Entertainment & Leisure") return labels::kCocktail;
    if (p.category == "Hotels & Motels") return labels::house();
    if (p.category == "Services") {
        const std::string n = util::lower(p.name);
        for (const char* w : {"auto", "car ", "cars", "motor", "tire", "repair", "garage", "body shop", "custom"})
            if (n.find(w) != std::string::npos) return labels::kCarKey;
    }
    return labels::kBasket;
}
// Owned places are green like your homes, those for sale white and smaller; they go up once their height is known.
void updateBlips() {
    if (!engine::blips::available()) return;
    labels::dropOldMarkers();
    for (Place& p : g_all) {
        const bool want = owned(p) || g_ini.geti("map." + p.id, 0) == 1;  // (v1.18, #9: one for sale shown from the phone)
        if (p.blip && engine::blips::exists(p.blip) && owned(p) != p.blipMine) engine::blips::remove(p.blip);  // bought or sold: the other size
        if (!p.blip || !engine::blips::exists(p.blip)) p.blipMine = owned(p);
        if (p.blip && !engine::blips::exists(p.blip)) p.blip = 0;
        if (!want) { if (p.blip) engine::blips::remove(p.blip), p.blip = 0; continue; }
        if (knownZ(p) == 0.f) learnZ(p, groundUnder(p));
        if (!p.blip && knownZ(p) != 0.f) {
            p.blip = engine::blips::addAt(engine::Vec3{p.at.x, p.at.y, knownZ(p)}, util::joaat(owned(p) ? "blip_style_safehouse" : "blip_style_store"));
            engine::blips::setIcon(p.blip, iconOf(p));
            engine::blips::setScale(p.blip, owned(p) ? 0.8f : 0.6f);
            labels::nameBlip(p.blip, "place_" + p.id, owned(p) ? p.name : "For sale: " + p.name, !owned(p));
        }
    }
}

void buy(int i, bool loan = false) {
    jobs::post("Buying a business", [i, loan] {
        Place& p = g_all[size_t(i)];
        if (owned(p)) return util::notify("You already own it");
        const int64_t price = priceOfPlace(p), now = loan ? economy::downPayment(price) : price;
        const std::string no = loan ? economy::cantBorrow(price) : std::string();
        if (!no.empty()) return util::notify("%s", no.c_str());
        std::string how;
        if (!homes::charge(now, &how)) return util::notify("Can't buy %s: %s", p.name.c_str(), how.c_str());
        g_ini.seti("own." + p.id, 1), g_ini.set("paid." + p.id, std::to_string(price)), g_ini.seti("new." + p.id, 3);
        if (loan) economy::borrow("biz", p.id, p.name, price);  // first: a crash in between must not leave it yours for the down payment
        saveIni();
        if (loan) util::notify("You own %s: %s down (%s) and %s a day for %d days. It makes about %s a day.", p.name.c_str(), homes::moneyText(now).c_str(), how.c_str(),
                               homes::moneyText(economy::loanDaily("biz", price)).c_str(), economy::loanDays("biz"), homes::moneyText(incomeOf(p)).c_str());
        else util::notify("You own %s (%s, %s). It makes about %s a day.", p.name.c_str(), homes::moneyText(price).c_str(), how.c_str(), homes::moneyText(incomeOf(p)).c_str());
        updateBlips();
        phone::touch();
        ui::refresh();
    });
}
void sell(int i) {
    jobs::post("Selling a business", [i] {
        Place& p = g_all[size_t(i)];
        if (!owned(p)) return;
        const int64_t back = worthOf(p), owe = economy::owes("biz", p.id), left = back - owe;
        std::string how;
        if (left < 0 && !homes::charge(-left, &how)) return util::notify("Can't sell %s: its loan is %s more than it brings in, and you can't cover that", p.name.c_str(), homes::moneyText(-left).c_str());
        for (const char* k : {"own.", "paid.", "lvl.", "boost.", "rep.", "price.", "mgr.", "new."}) g_ini.set(std::string(k) + p.id, "");
        saveIni();
        if (owe > 0) economy::closeLoan("biz", p.id);
        const std::string where = left > 0 ? homes::payBack(left) : "to BuckMe";  // a sale isn't income: BuckMe first
        if (owe > 0) util::notify("Sold %s for %s: %s paid off its loan, %s", p.name.c_str(), homes::moneyText(back).c_str(), homes::moneyText(owe).c_str(),
                                  left >= 0 ? (homes::moneyText(left) + " back " + where).c_str() : (homes::moneyText(-left) + " of it from you").c_str());
        else util::notify("Sold %s: %s back %s", p.name.c_str(), homes::moneyText(back).c_str(), where.c_str());
        updateBlips();
        phone::touch();
        ui::refresh();
    });
}
// ---- restock runs (2026-12-19, #9): pick up supplies at a place 0.4 to 2 km away, bring them back ----
// Guided by a pink objective blip (this game build has no native to set the map's waypoint, and the GPS route is VISE's own).
// Blip heights: the community list has none, and a blip under the ground crashed the game (Taco Bomb): the blip starts 30 m
// over the ground you or the business stand on, and drops to the real ground once you're within 120 m of it.
struct Run { int place = -1, stage = 0; Vector3 sup{}; std::string supName; double started = 0; int blip = 0; bool grounded = false; };
Run g_run;
constexpr double kRunSecs = 20 * 60;
float groundAt(float x, float y) {
    const Vector3 me = game::coords(game::me());
    if (std::hypot(me.x - x, me.y - y) > 120.f) return 0.f;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, me.z + 80.f), game::vec(x, y, me.z - 80.f), 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return 0.f;
    return end[2];
}
void runBlipAt(const Vector3& at, bool exact) {
    if (!engine::blips::available()) return;
    const engine::Vec3 v{at.x, at.y, exact ? at.z : at.z + 30.f};
    if (g_run.blip && engine::blips::exists(g_run.blip)) { engine::blips::moveTo(g_run.blip, v); return; }
    g_run.blip = engine::blips::addAt(v, util::joaat("blip_style_objective"));
    engine::blips::setIcon(g_run.blip, util::joaat("blip_van"));
    engine::blips::setPriority(g_run.blip, 10);
}
void endRun(const char* why) {
    if (g_run.blip) engine::blips::remove(g_run.blip);
    if (why) util::log("businesses: restock run ended: %s", why);
    g_run = Run{};
    ui::refresh();
}
std::string startRun(int i) {
    Place& p = g_all[size_t(i)];
    if (!owned(p)) return "You don't own it";
    if (g_run.place >= 0) return g_run.place == i ? "This run is under way" : "Finish the run for " + g_all[size_t(g_run.place)].name + " first";
    if (boostOf(p) > 0) return util::fmt("Still stocked for %d more day%s", boostOf(p), boostOf(p) == 1 ? "" : "s");
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    // the supplier: a place 0.4 to 2 km from the business (wider if none), a different one each in-game day
    std::vector<std::pair<float, int>> cand;
    for (float lo : {400.f, 200.f})
        if (cand.empty())
            for (int k = 0; k < int(g_all.size()); ++k) {
                const Place& q = g_all[size_t(k)];
                const float d = std::hypot(q.at.x - p.at.x, q.at.y - p.at.y);
                if (k != i && !owned(q) && q.id != "L306" && d >= lo && d <= (lo > 300.f ? 2000.f : 4000.f)) cand.push_back({std::fabs(d - 900.f), k});
            }
    if (cand.empty()) return "No supplier near enough";
    std::sort(cand.begin(), cand.end());
    const int pick = cand[size_t((CLOCK::GET_CLOCK_DAY_OF_MONTH() + i) % int(std::min<size_t>(5, cand.size())))].second;
    const Place& q = g_all[size_t(pick)];
    g_run = Run{};
    g_run.place = i, g_run.stage = 1, g_run.sup = q.at, g_run.supName = q.name, g_run.started = util::now();
    const float baseZ = knownZ(p) != 0.f ? knownZ(p) : game::coords(game::me()).z;
    g_run.sup.z = baseZ;
    runBlipAt(g_run.sup, false);
    util::notify("Restock run: pick up supplies at %s (%s), %.1f km away. Pink van on the map.", q.name.c_str(), q.district.c_str(),
                 game::dist(game::coords(game::me()), q.at) / 1000.f);
    util::log("businesses: restock run for %s: supplies at %s %s (%.0f, %.0f), %.0f m from the business", p.name.c_str(), q.id.c_str(), q.name.c_str(), q.at.x, q.at.y,
              std::hypot(q.at.x - p.at.x, q.at.y - p.at.y));
    return "Restock run: supplies at " + q.name;
}
// UI fiber, twice a second while a run is on
void runTick(double now) {
    if (g_run.place < 0) return;
    Place& p = g_all[size_t(g_run.place)];
    if (!owned(p)) return endRun("sold");
    if (now - g_run.started > kRunSecs) { util::notify("The restock run for %s ran out of time", p.name.c_str()); return endRun("time"); }
    if (g_run.blip && !engine::blips::exists(g_run.blip)) g_run.blip = 0, runBlipAt(g_run.stage == 1 ? g_run.sup : p.at, g_run.grounded);
    const Vector3 me = game::coords(game::me());
    const Vector3 to = g_run.stage == 1 ? g_run.sup : game::vec(p.at.x, p.at.y, knownZ(p));
    const float d = std::hypot(me.x - to.x, me.y - to.y);
    if (!g_run.grounded && d < 120.f) {
        const float z = groundAt(to.x, to.y);
        if (z != 0.f) { g_run.grounded = true; runBlipAt(game::vec(to.x, to.y, z), true); if (g_run.stage == 2) learnZ(p, z); }
    }
    if (d > 40.f) return;  // the community list's places are approximate
    if (g_run.stage == 1) {
        g_run.stage = 2, g_run.grounded = false;
        const float z = knownZ(p);
        runBlipAt(game::vec(p.at.x, p.at.y, z != 0.f ? z : me.z), z != 0.f);
        g_run.grounded = z != 0.f;
        util::notify("Supplies loaded: take them back to %s (%.1f km)", p.name.c_str(), std::hypot(me.x - p.at.x, me.y - p.at.y) / 1000.f);
        util::log("businesses: restock run: supplies picked up at %s", g_run.supName.c_str());
        ui::refresh();
        return;
    }
    g_ini.seti("boost." + p.id, kBoostDays), addRep(p, 3), saveIni();
    util::notify("%s is restocked: it makes %s a day for the next %d days", p.name.c_str(), homes::moneyText(incomeOf(p)).c_str(), kBoostDays);
    endRun("done");
}
void upgrade(int i) {
    jobs::post("Upgrading a business", [i] {
        Place& p = g_all[size_t(i)];
        if (!owned(p) || levelOf(p) >= kMaxLevel) return;
        const int64_t cost = upgradeCost(p);
        std::string how;
        if (!homes::charge(cost, &how)) return util::notify("Can't upgrade %s: %s", p.name.c_str(), how.c_str());
        g_ini.seti("lvl." + p.id, levelOf(p) + 1);
        addRep(p, 2);
        g_ini.set("paid." + p.id, std::to_string(_atoi64(g_ini.get("paid." + p.id, std::to_string(p.price)).c_str()) + cost));
        saveIni();
        util::notify("%s upgraded to level %d (%s, %s): it makes %s a day now", p.name.c_str(), levelOf(p), homes::moneyText(cost).c_str(), how.c_str(),
                     homes::moneyText(incomeOf(p)).c_str());
        ui::refresh();
    });
}


// ---- delivery shifts (v1.17): work at your own business. The idea is Blue Collar Jobs' food delivery (Vehicle Missions by
// kingofkfcjamal, on Portwatch: collect an order at the business, take it to the customer, a bonus for being early); this
// code is our own. Hold E / D-pad right at a door of your business: you have the first order. Take it to the customer's
// house (a red objective on the map, the driveway of a house garage 0.3 to 1.5 km away), get out and press E at the
// door. Then back to the business for the next one, five in a shift. Pay goes into the business's takings (BuckMe), with a
// tip when you're early; late orders pay half, and an order left an hour (5 min past its time) is dropped. Each one moves
// the business's rating. ----
struct Shift { int place = -1, stage = 0, order = 0, blip = 0, early = 0, late = 0, dropped = 0; Vector3 to{}; std::string area; double due = 0, allowed = 0; int64_t earned = 0; std::vector<int> used; };
Shift g_shift;
constexpr int kOrders = 5;
constexpr double kDropAfter = 5 * 60;  // past its time
std::mt19937 g_rng{GetTickCount()};
std::string goodsOf(const Place& p) {
    const std::string& c = p.category;
    return c == "Food & Drink" ? "food order" : c == "Shops" ? "shopping" : c == "Gas Stations" ? "can of fuel" : c == "Hotels & Motels" ? "guest's luggage"
         : c == "Entertainment & Leisure" ? "party supplies" : "parcel";
}
int64_t orderPay(const Place& p) {
    const int64_t base = std::min<int64_t>(1200, std::max<int64_t>(200, p.income / 12));
    return (base * (100 + 20 * levelOf(p)) / 100 + 5) / 10 * 10;
}
void shiftBlip(const Vector3& at) {
    if (!engine::blips::available()) return;
    const engine::Vec3 v{at.x, at.y, at.z};
    if (g_shift.blip && engine::blips::exists(g_shift.blip)) { engine::blips::moveTo(g_shift.blip, v); return; }
    g_shift.blip = engine::blips::addAt(v, util::joaat("blip_style_objective"));
    engine::blips::setPriority(g_shift.blip, 10);
}
void endShift(const char* why) {
    if (g_shift.place < 0) return;
    if (g_shift.blip) engine::blips::remove(g_shift.blip);
    const Place& p = g_all[size_t(g_shift.place)];
    const int done = g_shift.order - (g_shift.stage == 1 ? 1 : 0) - g_shift.dropped;
    if (why && done + g_shift.dropped > 0)
        util::notify("Shift over at %s: %d deliver%s, %s earned. Rating %s.", p.name.c_str(), done, done == 1 ? "y" : "ies", homes::moneyText(g_shift.earned).c_str(), starsText(repOf(p)).c_str());
    else if (why) util::notify("Shift over at %s", p.name.c_str());
    util::log("businesses: shift at %s ended (%s): %d delivered, %d early, %d late, %d dropped, %lld earned, rating %d", p.name.c_str(), why ? why : "-", done, g_shift.early,
              g_shift.late, g_shift.dropped, (long long)g_shift.earned, repOf(p));
    g_shift = Shift{};
    ui::refresh();
}
// The next order: a customer's house 0.3 to 1.5 km from the business (further if none), not one already visited this shift.
bool nextOrder() {
    Place& p = g_all[size_t(g_shift.place)];
    const auto fronts = garages::houseFronts();
    std::vector<int> cand;
    for (float hi : {1500.f, 3000.f, 6000.f}) {
        for (int k = 0; k < int(fronts.size()); ++k) {
            const float d = std::hypot(fronts[size_t(k)].first.x - p.at.x, fronts[size_t(k)].first.y - p.at.y);
            if (d >= 300.f && d <= hi && std::find(g_shift.used.begin(), g_shift.used.end(), k) == g_shift.used.end()) cand.push_back(k);
        }
        if (!cand.empty()) break;
    }
    if (cand.empty()) return false;
    const int k = cand[std::uniform_int_distribution<size_t>(0, cand.size() - 1)(g_rng)];
    g_shift.used.push_back(k);
    g_shift.to = fronts[size_t(k)].first, g_shift.area = fronts[size_t(k)].second;
    ++g_shift.order;
    g_shift.stage = 1;
    const Vector3 me = game::coords(game::me());
    const float d = game::dist(me, g_shift.to);
    g_shift.allowed = 60.0 + d / 9.0;  // about 32 km/h door to door, a minute to get going
    g_shift.due = util::now() + g_shift.allowed;
    shiftBlip(g_shift.to);
    const int secs = int(g_shift.allowed);
    util::notify("Order %d of %d: take the %s to a house in %s, %.1f km. Be there within %d:%02d for a tip.", g_shift.order, kOrders, goodsOf(p).c_str(),
                 g_shift.area.c_str(), d / 1000.f, secs / 60, secs % 60);
    util::log("businesses: shift at %s: order %d to (%.1f, %.1f, %.1f) in %s, %.0f m, %.0f s", p.name.c_str(), g_shift.order, g_shift.to.x, g_shift.to.y, g_shift.to.z,
              g_shift.area.c_str(), d, g_shift.allowed);
    ui::refresh();
    return true;
}
std::string startShift(int i) {
    Place& p = g_all[size_t(i)];
    if (!owned(p)) return "You don't own it";
    if (g_shift.place >= 0) return g_shift.place == i ? "Your shift here is on" : "You're on a shift at " + g_all[size_t(g_shift.place)].name;
    if (g_run.place >= 0) return "Finish the restock run first";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
    g_shift = Shift{};
    g_shift.place = i;
    if (!nextOrder()) { g_shift = Shift{}; return "No customers near enough"; }
    util::log("businesses: shift started at %s", p.name.c_str());
    return "Shift started";
}
// The order handed over at the customer's door
void handOver() {
    if (g_shift.place < 0 || g_shift.stage != 1) return;
    Place& p = g_all[size_t(g_shift.place)];
    const double left = g_shift.due - util::now();
    int64_t pay = orderPay(p);
    std::string how;
    if (left >= 30.0) {
        const int64_t tip = (pay * 30 / 100 + 5) / 10 * 10;
        pay += tip, ++g_shift.early, addRep(p, 2);
        how = util::fmt("%s, with a %s tip for being early", homes::moneyText(pay).c_str(), homes::moneyText(tip).c_str());
    } else if (left >= 0.0) {
        addRep(p, 1);
        how = homes::moneyText(pay) + ", on time";
    } else {
        pay /= 2, ++g_shift.late, addRep(p, -1);
        how = homes::moneyText(pay) + ", half: it was late";
    }
    if (needs::great()) {  // looked after yourself (needs.cpp)
        const int64_t more = (pay / 10 + 5) / 10 * 10;
        if (more > 0) pay += more, how += util::fmt(", plus %s for feeling great", homes::moneyText(more).c_str());
    }
    g_shift.earned += pay;
    saveIni();
    jobs::post("Delivery pay", [pay] { deposit(pay); });
    util::log("businesses: shift: order %d handed over, %.0f s to spare, paid %lld, rating %d", g_shift.order, left, (long long)pay, repOf(p));
    if (g_shift.order >= kOrders) {
        util::notify("Delivered: %s.", how.c_str());
        return endShift("done");
    }
    g_shift.stage = 2;
    const float z = knownZ(p);
    shiftBlip(game::vec(p.at.x, p.at.y, z != 0.f ? z : game::coords(game::me()).z));
    util::notify("Delivered: %s. Back to %s for the next order.", how.c_str(), p.name.c_str());
    ui::refresh();
}
// UI fiber, twice a second while a shift is on
void shiftTick(double now) {
    if (g_shift.place < 0) return;
    Place& p = g_all[size_t(g_shift.place)];
    if (!owned(p)) return endShift("sold");
    if (g_shift.blip && !engine::blips::exists(g_shift.blip)) g_shift.blip = 0, shiftBlip(g_shift.stage == 1 ? g_shift.to : game::vec(p.at.x, p.at.y, knownZ(p)));
    const Vector3 me = game::coords(game::me());
    if (g_shift.stage == 1 && now > g_shift.due + kDropAfter) {  // the customer gave up
        ++g_shift.dropped, addRep(p, -3), saveIni();
        util::log("businesses: shift: order %d dropped", g_shift.order);
        if (g_shift.order >= kOrders) { util::notify("The customer gave up on the order."); return endShift("done"); }
        g_shift.stage = 2;
        shiftBlip(game::vec(p.at.x, p.at.y, knownZ(p) != 0.f ? knownZ(p) : me.z));
        util::notify("The customer gave up on the order. Back to %s for the next one.", p.name.c_str());
        return;
    }
    if (g_shift.stage == 2 && std::hypot(me.x - p.at.x, me.y - p.at.y) < 25.f) {  // back at the business: the next order is ready
        if (knownZ(p) == 0.f) learnZ(p, groundUnder(p));
        if (!nextOrder()) endShift("no customers");
    }
}

void stepOutFront(const Vector3 place);
// Never lands on the roof: landing on Taco Bomb's roof crashed the game 5 times in a row (2026-12-15, a plain lab tp
// too, about 2 s after landing), so land 25 m off it, then step to the lowest ground around it.
void goTo(int i) {
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    if (teleport::busy()) return util::notify("Still teleporting");
    const Vector3 place = g_all[size_t(i)].at;
    const std::string name = g_all[size_t(i)].name;
    jobs::post("Going to a business", [place, name] {
        teleport::Request r;
        r.to = game::vec(place.x, place.y + 25.f, 0.f);  // beside it, not on it; then the street (stepOutFront)
        r.mode = teleport::Mode::Ground;
        r.quiet = true;
        r.label = name;
        const teleport::Result res = teleport::land(r);
        if (!res.ok) return util::notify("Couldn't get to %s", name.c_str());
        stepOutFront(place);
        util::notify("Teleported to %s", name.c_str());
    });
}

// Worker fiber, after hovering over the place: the lowest ground on a ring around the place is the street or the lot out front.
bool frontSpotOf(const Vector3 place, Vector3* spot);
void stepOutFront(const Vector3 place) {
    {
        const Vector3 c = game::coords(game::me());
        if (std::hypot(c.x - place.x, c.y - place.y) > 40.f) return;
    }
    Vector3 at;
    if (!frontSpotOf(place, &at)) return;
    const float dx = place.x - at.x, dy = place.y - at.y, d = std::hypot(dx, dy);
    // A teleport of its own, not just the position: the first one's watch took a step down off a roof for sinking
    // through it and put you back on top (V-Rock Café, v1.11.1).
    teleport::Request r;
    r.to = game::vec(at.x, at.y, at.z + 1.0f), r.mode = teleport::Mode::Exact, r.quiet = true, r.remember = false, r.label = "out front";
    r.heading = true, r.headingRad = std::atan2(-dx, dy);
    const teleport::Result res = teleport::land(r);
    util::log("businesses: out front at (%.1f, %.1f, %.1f), %.1f m from the place%s", at.x, at.y, at.z, d, res.ok ? "" : ": couldn't step there");
}
// The street or lot out front (worker fiber, the place streamed in): the most open flat ground on rings around it,
// near the lowest dry ground (homes::openSpotNear), out to 50 m: a big building's roof filled 26 m (V-Rock Café, v1.11.1).
bool frontSpotOf(const Vector3 place, Vector3* spot) {
    // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING isn't in this build (calling it stalled the worker, 2026-12-15): look down
    // from above on rings around the place instead.
    int clear = 0;
    if (!homes::openSpotNear(place, {7.f, 11.f, 15.f, 20.f, 26.f, 33.f, 40.f, 50.f}, 3.0f, nullptr, spot, &clear)) {
        util::log("businesses: out front: no ground found, staying");
        return false;
    }
    for (const Place& pl : g_all)
        if (pl.at.x == place.x && pl.at.y == place.y && knownZ(pl) == 0.f) learnZ(pl, groundUnder(pl));
    util::log("businesses: out front: %d of 12 clear", clear);
    return true;
}
std::string photoOf(const Place& p) { return "phone\\biz\\" + p.id + ".jpg"; }

void placePage(ui::Menu& m) {
    if (g_cur < 0 || g_cur >= int(g_all.size())) return;
    const int i = g_cur;
    const Place& p = g_all[size_t(i)];
    m.title = p.name;
    m.info("What It Is", shownCat(p.category), [i] { return shownCat(g_all[size_t(i)].category); }).photo(photoOf(p));
    m.info("Where", p.region, [i] {
        const float d = game::dist(game::coords(game::me()), g_all[size_t(i)].at);
        return util::fmt("%s, %.1f km", g_all[size_t(i)].district.c_str(), d / 1000.f);
    });
    m.info("Makes", "About this much an in-game day after its running costs, at midnight, into BuckMe.", [i] { return homes::moneyText(incomeOf(g_all[size_t(i)])) + " a day"; });
    m.info("Market", "What places cost in this area against the usual.", [i] { return economy::marketText(g_all[size_t(i)].district); });
    m.action("Go There", "Free fast travel to it. Places come from a community map and are approximate.", [i] { goTo(i); });
    if (!owned(p))
        m.action("Buy", "Paid from pocket cash when it covers it, else from BuckMe.", [i] { buy(i); }).val([i] { return homes::moneyText(priceOfPlace(g_all[size_t(i)])); });
    else
        m.action("Sell", "80% of today's price and of its upgrades, more with a good rating. Any loan on it is paid off first.", [i] { sell(i); })
            .val([i] { return homes::moneyText(worthOf(g_all[size_t(i)])); });
    if (!owned(p) && economy::loansOn())
        m.action("Buy With A Loan", "A fifth now, the rest in daily payments at midnight.", [i] { buy(i, true); })
            .val([i] { return homes::moneyText(economy::downPayment(priceOfPlace(g_all[size_t(i)]))) + " down"; });
}

}  // namespace

// Your businesses' markers, for the "Vice Living" section of the map's list (homes.cpp sends it)
std::string mapMarks() {
    std::string s;
    for (const Place& p : g_all)
        if (p.blip && (p.blipMine || g_ini.geti("map." + p.id, 0) == 1)) s += labels::mark(p.blip, iconOf(p));
    return s;
}

// Your savings (v1.19): money BuckMe had no room for. It pays for things too, and can be moved back (economy.cpp withdraw).
bool isYours(const std::string& id) { if (!g_loaded) load(); return g_ini.geti("own." + id, 0) == 1; }
int64_t held() { if (!g_loaded) load(); return std::max<int64_t>(0, uncollected()); }
void hold(int64_t amount) {
    if (amount <= 0) return;
    g_ini.set("uncollected", std::to_string(held() + amount)), saveIni();
}
int64_t takeHeld(int64_t most) {
    const int64_t n = std::min(held(), std::max<int64_t>(0, most));
    if (n > 0) g_ini.set("uncollected", std::to_string(held() - n)), saveIni();
    return n;
}

int buildMenu() {
    g_main = ui::create("Businesses", "biz");
    g_mine = ui::create("My Businesses", "biz");
    g_sale = ui::create("Businesses For Sale", "biz");
    g_cat = ui::create("Businesses For Sale", "biz");
    g_page = ui::create("Business", "biz");

    ui::get(g_main).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        if (g_all.empty()) { m.info("No places", "ViceLiving\\locations.txt is missing or has no shops, restaurants or gas stations."); return; }
        int n = 0;
        for (const Place& p : g_all) n += owned(p) ? 1 : 0;
        m.info("Income", "What your businesses pay each in-game day, at midnight.", [] { return homes::moneyText(dailyTotal()) + " a day"; });
        m.link("My Businesses", g_mine, "The places you own.").val([n] { return std::to_string(n); });
        m.link("For Sale", g_sale, "Shops, restaurants and bars, gas stations, motels, clubs, services.");
    };
    ui::get(g_mine).rebuild = [](ui::Menu& m) {
        bool any = false;
        for (int i = 0; i < int(g_all.size()); ++i) {
            if (!owned(g_all[size_t(i)])) continue;
            any = true;
            m.link(g_all[size_t(i)].name, g_page, shownCat(g_all[size_t(i)].category) + ", " + g_all[size_t(i)].district, [i] { g_cur = i; }).photo(photoOf(g_all[size_t(i)]))
                .val([i] { return homes::moneyText(incomeOf(g_all[size_t(i)])) + "/day"; });
        }
        if (!any) m.info("None yet", "Buy one under For Sale.");
    };
    ui::get(g_sale).rebuild = [](ui::Menu& m) {
        for (size_t c = 0; c < g_cats.size(); ++c) {
            int n = 0;
            for (const Place& p : g_all) n += p.category == g_cats[c] && !owned(p) ? 1 : 0;
            const int ci = int(c);
            const Band* b = bandOf(g_cats[c]);
            m.link(shownCat(g_cats[c]), g_cat, util::fmt("%d places, %s to %s.", n, homes::moneyText(b->lo).c_str(), homes::moneyText(b->hi).c_str()),
                   [ci] { g_curCat = ci; ui::get(g_cat).filter.clear(); })
                .val([n] { return std::to_string(n); });
        }
    };
    ui::get(g_cat).rebuild = [](ui::Menu& m) {
        if (g_curCat < 0 || g_curCat >= int(g_cats.size())) return;
        m.title = shownCat(g_cats[size_t(g_curCat)]);
        m.action("Search...", "Find by name or district.", [] {
            ui::textInput("Search places:", ui::get(g_cat).filter, [](const std::string& s) { ui::get(g_cat).filter = s; ui::refresh(); });
        });
        const std::string f = util::lower(ui::get(g_cat).filter);
        for (int i = 0; i < int(g_all.size()); ++i) {
            const Place& p = g_all[size_t(i)];
            if (p.category != g_cats[size_t(g_curCat)] || owned(p)) continue;
            if (!f.empty() && util::lower(p.name).find(f) == std::string::npos && util::lower(p.district).find(f) == std::string::npos) continue;
            m.link(p.name, g_page, p.district + ". Pays " + homes::moneyText(incomeOf(p)) + " a day.", [i] { g_cur = i; }).photo(photoOf(p))
                .val([i] { return homes::moneyText(priceOfPlace(g_all[size_t(i)])); });
        }
    };
    ui::get(g_page).rebuild = placePage;
    return g_main;
}

// UI fiber: payday when the game clock passes midnight (sleeping through it counts); blips for what you own.
void tick(double now) {
    static double next = 0, nextRun = 0;
    if (now >= nextRun && g_loaded) nextRun = now + 0.5, runTick(now), shiftTick(now);
    static bool wasLoading = false;
    if (vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)) wasLoading = true;  // GET_IS_LOADING_SCREEN_ACTIVE
    if (now < next) return;
    next = now + 2.0;
    if (!g_loaded) load();
    static double blipsAt = 0;
    if (now - blipsAt > 5.0) blipsAt = now, updateBlips();
    const int h = CLOCK::GET_CLOCK_HOURS();
    // The game's date tells how many midnights have passed (v1.19: a clock set back is no payday, a loaded save neither).
    static int lastDate = -1;
    const int date = economy::dateNumber();
    const int days = date > 0 && lastDate > 0 ? date - lastDate : date <= 0 && g_lastHour >= 0 && h < g_lastHour ? 1 : 0;
    const bool loaded = std::exchange(wasLoading, false);
    economy::watch(now, loaded);  // (v1.22) a fresh start and the save that was loaded
    if (loaded && days) util::log("businesses: a save was loaded, %d days on: no payday", days);
    else if (days >= 1 && days <= 7) {
        if (!jobs::post("Payday", [days] { payday(days); })) return;  // too much waiting: these days count next time
    } else if (days) util::log("businesses: the date moved %d days, no payday", days);
    lastDate = date;
    g_lastHour = h;
}

std::string phoneAct(const std::string& act, const std::string& id);
// ---- the keys to your places (v1.16, issue #9; doors.cpp): a door within 25 m of a place you own is yours. Its doors open
// for you, staff-only ones too, and you can lock them all; a wanted level that starts there is cleared (homes.cpp). ----
int placeOfDoor(const Vector3& p) {
    if (!g_loaded) load();
    int best = -1;
    float bd = 25.f;
    for (size_t i = 0; i < g_all.size(); ++i)
        if (owned(g_all[i])) {
            const Vector3& a = g_all[i].at;  // the list's places have no height (z 0): on the map, flat
            const float d = a.z == 0.f ? std::hypot(p.x - a.x, p.y - a.y) : game::dist(p, a);
            if (d < bd) bd = d, best = int(i);
        }
    return best;
}
bool ownedNear(const Vector3& p, float r) {  // a place of yours within r m (flat)
    if (!g_loaded) load();
    for (const Place& pl : g_all) if (owned(pl) && std::hypot(p.x - pl.at.x, p.y - pl.at.y) < r) return true;
    return false;
}
bool atYourPlace(const Vector3& p) { return placeOfDoor(p) >= 0; }
bool lockedByYou(int i) { return i >= 0 && i < int(g_all.size()) && g_ini.geti("locked." + g_all[size_t(i)].id, 0) == 1; }
void setLocked(int i, bool on) {
    if (i < 0 || i >= int(g_all.size())) return;
    g_ini.set("locked." + g_all[size_t(i)].id, on ? "1" : "");
    saveIni();
}
std::string placeName(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].name : std::string(); }
// Delivery shifts (v1.17): what holding the button at a door of place i does ("" for nothing), and doing it.
std::string shiftHold(int i) {
    if (i < 0 || i >= int(g_all.size()) || !owned(g_all[size_t(i)])) return "";
    if (g_shift.place == i) return "End the shift";
    return g_shift.place < 0 && g_run.place < 0 ? "Work a delivery shift" : "";
}
void shiftToggle(int i) {
    if (g_shift.place == i) return endShift("ended");
    const std::string r = startShift(i);
    if (r != "Shift started") util::notify("%s", r.c_str());
}
// The customer's door while you carry an order: E hands it over. On foot within 5 m of the driveway.
bool deliverySpot(const Vector3& me, Vector3* at, std::string* label, std::string* tap) {
    if (g_shift.place < 0 || g_shift.stage != 1) return false;
    if (std::hypot(me.x - g_shift.to.x, me.y - g_shift.to.y) > 5.f || std::fabs(me.z - g_shift.to.z) > 4.f) return false;
    *at = me;  // where you stand: the prompt shows wherever you look (the marker is often under your car)
    *label = util::fmt("Customer: order %d of %d", g_shift.order, kOrders);
    *tap = "Hand over the " + goodsOf(g_all[size_t(g_shift.place)]);
    return true;
}
void deliver() { handOver(); }

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "test" || sub == "untest") {  // test|untest ID: owned for testing, nothing paid (the keys to it, v1.16)
        if (!g_loaded) load();
        int i = -1;
        for (size_t k = 0; k < g_all.size(); ++k) if (g_all[k].id == arg) i = int(k);
        if (i < 0) return "no such id";
        g_ini.set("own." + g_all[size_t(i)].id, sub == "test" ? "1" : "");
        if (sub == "untest") {
            if (g_shift.place == i) endShift(nullptr);
            for (const char* k : {"locked.", "rep.", "price.", "mgr.", "boost.", "lvl."}) g_ini.set(std::string(k) + g_all[size_t(i)].id, "");
        }
        saveIni();
        return (sub == "test" ? "owned for testing: " : "not yours now: ") + g_all[size_t(i)].name;
    }
    if (!g_loaded) load();
    if (sub == "count") {
        std::string out = util::fmt("%zu places:", g_all.size());
        for (const std::string& c : g_cats) {
            int n = 0;
            for (const Place& p : g_all) n += p.category == c;
            out += util::fmt(" %s %d", c.c_str(), n);
        }
        return out;
    }
    if (sub == "find") {
        for (int i = 0; i < int(g_all.size()); ++i)
            if (util::lower(g_all[size_t(i)].name).find(util::lower(arg)) != std::string::npos)
                return util::fmt("%s %s (%s) %lld pays %lld", g_all[size_t(i)].id.c_str(), g_all[size_t(i)].name.c_str(), g_all[size_t(i)].district.c_str(),
                                 (long long)g_all[size_t(i)].price, (long long)g_all[size_t(i)].income);
        return "none";
    }
    auto byId = [&](const std::string& id) {
        for (int i = 0; i < int(g_all.size()); ++i)
            if (g_all[size_t(i)].id == id) return i;
        return -1;
    };
    if (sub == "buy") { const int i = byId(arg); if (i < 0) return "no such id"; buy(i); return "buying"; }
    if (sub == "sell") { const int i = byId(arg); if (i < 0) return "no such id"; sell(i); return "selling"; }
    if (sub == "go") { const int i = byId(arg); if (i < 0) return "no such id"; goTo(i); return "going"; }
    if (sub == "payday") { payday(); return util::fmt("paid %lld, uncollected %lld", (long long)dailyTotal(), (long long)uncollected()); }
    if (sub == "restock") { const int i = byId(arg); if (i < 0) return "no such id"; return startRun(i); }
    if (sub == "upgrade") { const int i = byId(arg); if (i < 0) return "no such id"; return phoneAct("upgrade", arg); }
    if (sub == "run") return g_run.place < 0 ? "no run" : util::fmt("run for %s, stage %d, supplies at %s (%.0f, %.0f), %.0f s left", g_all[size_t(g_run.place)].name.c_str(),
                                                                  g_run.stage, g_run.supName.c_str(), g_run.sup.x, g_run.sup.y, kRunSecs - (util::now() - g_run.started));
    if (sub == "shift") {  // shift ID: start one there (as holding the button at its door); shift: where it stands; shift end
        if (arg == "end") { endShift("ended"); return "ended"; }
        if (!arg.empty()) { const int i = byId(arg); if (i < 0) return "no such id"; return startShift(i); }
        if (g_shift.place < 0) return "no shift";
        const Vector3 me = game::coords(game::me());
        return util::fmt("shift at %s, order %d stage %d, to (%.1f, %.1f, %.1f) %.0f m, %.0f s left, earned %lld, rating %d", g_all[size_t(g_shift.place)].name.c_str(),
                         g_shift.order, g_shift.stage, g_shift.to.x, g_shift.to.y, g_shift.to.z, game::dist(me, g_shift.to), g_shift.due - util::now(), (long long)g_shift.earned,
                         repOf(g_all[size_t(g_shift.place)]));
    }
    if (sub == "event") { g_nextEvent = arg; return "next payday's event: " + (arg.empty() ? std::string("random") : arg); }  // review|badreview|breakin|inspection
    if (sub == "deliver") { if (g_shift.stage != 1) return "nothing to hand over"; handOver(); return "handed over"; }
    if (sub == "rep") { const int i = byId(arg); if (i < 0) return "no such id"; return util::fmt("%s: rating %d, income %lld", g_all[size_t(i)].name.c_str(), repOf(g_all[size_t(i)]), (long long)incomeOf(g_all[size_t(i)])); }
    return "biz count|find NAME|buy ID|sell ID|go ID|payday|restock ID|upgrade ID|run|shift [ID|end]|deliver|rep ID";
}

// Phone (2026-12-15): the Businesses app is this feature's main page; the photo studio walks every place.
int phonePage() { return g_main; }
int placeCount() { if (g_all.empty()) load(); return int(g_all.size()); }
int mine() { return placeCount() ? int(std::count_if(g_all.begin(), g_all.end(), [](const Place& p) { return owned(p); })) : 0; }
std::string placeId(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].id : std::string(); }
Vector3 placeAt(int i) { return i >= 0 && i < int(g_all.size()) ? g_all[size_t(i)].at : Vector3{}; }
bool frontSpot(Vector3 place, Vector3* spot) { return frontSpotOf(place, spot); }

std::string phoneJson() {
    if (g_all.empty()) load();
    std::string s = util::fmt("\"bizIncome\":%lld,\"biz\":[", (long long)dailyTotal());
    for (size_t i = 0; i < g_all.size(); ++i) {
        const Place& p = g_all[i];
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"cat\":%s,\"area\":%s,\"price\":%lld,\"income\":%lld,\"owned\":%s", i ? "," : "",
                       phone::js(p.id).c_str(), phone::js(p.name).c_str(), phone::js(shownCat(p.category)).c_str(), phone::js(p.district).c_str(),
                       (long long)priceOfPlace(p), (long long)incomeOf(p), owned(p) ? "true" : "false");
        if (g_ini.geti("map." + p.id, 0) == 1) s += ",\"map\":true";
        if (owned(p))  // what it sells for, a day's takings and costs, what its loan still costs
            s += util::fmt(",\"sells\":%lld,\"takes\":%lld,\"costs\":%lld,\"owes\":%lld", (long long)worthOf(p), (long long)round100(takingsOf(p)), (long long)round100(costsOf(p)), (long long)economy::owes("biz", p.id));
        else if (economy::loansOn())
            s += util::fmt(",\"down\":%lld,\"daily\":%lld", (long long)economy::downPayment(priceOfPlace(p)), (long long)economy::loanDaily("biz", priceOfPlace(p)));
        if (owned(p) && economy::mode() != 0) s += util::fmt(",\"wage\":%lld", (long long)round100(wageOf(p)));
        if (owned(p))  // level, the next upgrade's cost (0: top level), restocked days left, the run under way for it
            s += util::fmt(",\"lvl\":%d,\"up\":%lld,\"boost\":%d,\"rep\":%d,\"prices\":%d,\"mgr\":%s,\"shift\":%s,\"run\":%s", levelOf(p), (long long)upgradeCost(p), boostOf(p), repOf(p), priceOf(p), hasManager(p) ? "true" : "false",
                           phone::js(g_shift.place == int(i) ? (g_shift.stage == 1 ? util::fmt("Order %d of %d: take it to the house in %s", g_shift.order, kOrders, g_shift.area.c_str())
                                                                                     : util::fmt("Order %d of %d done: back here for the next", g_shift.order, kOrders)) : std::string()).c_str(),
                           phone::js(g_run.place == int(i) ? (g_run.stage == 1 ? "Pick up the supplies at " + g_run.supName : "Bring the supplies back here") : std::string()).c_str());
        s += "}";
    }
    return s + "]";
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (g_all.empty()) load();
    int i = -1;
    for (size_t k = 0; k < g_all.size(); ++k)
        if (g_all[k].id == id) i = int(k);
    if (i < 0) return "No such place";
    if (act == "buy") {
        const std::string no = owned(g_all[size_t(i)]) ? std::string() : homes::cantAfford(priceOfPlace(g_all[size_t(i)]));
        if (!no.empty()) return no;
        buy(i);
        return "Buying " + g_all[size_t(i)].name;
    }
    if (act == "loan") {
        const std::string no = owned(g_all[size_t(i)]) ? "You own it already" : economy::cantBorrow(priceOfPlace(g_all[size_t(i)]));
        if (!no.empty()) return no;
        buy(i, true);
        return "Buying " + g_all[size_t(i)].name + " with a loan";
    }
    if (act == "sell") { if (g_run.place == i) endRun("sold"); if (g_shift.place == i) endShift("sold"); sell(i); return "Selling " + g_all[size_t(i)].name; }
    if (act == "go") { goTo(i); return "Going to " + g_all[size_t(i)].name; }
    if (act == "map") {  // (v1.18, issue #9) this one on the map, or off it
        const bool on = g_ini.geti("map." + id, 0) != 1;
        g_ini.seti("map." + id, on ? 1 : 0), saveIni(), updateBlips();
        return on ? labels::shown(g_all[size_t(i)].name) : g_all[size_t(i)].name + " is off the map";
    }
    if (act == "upgrade") {
        const Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        if (levelOf(p) >= kMaxLevel) return "It's at the top level";
        const std::string no = homes::cantAfford(upgradeCost(p));
        if (!no.empty()) return no;
        upgrade(i);
        return "Upgrading " + p.name;
    }
    if (act == "price0" || act == "price1" || act == "price2") {
        const Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        g_ini.seti("price." + p.id, act[5] - '0'), saveIni();
        util::log("businesses: %s prices set to %s", p.name.c_str(), priceName(priceOf(p)));
        ui::refresh();
        return util::fmt("%s prices: %s. It makes %s a day now.", p.name.c_str(), priceName(priceOf(p)), homes::moneyText(incomeOf(p)).c_str());
    }
    if (act == "hire" || act == "fire") {
        Place& p = g_all[size_t(i)];
        if (!owned(p)) return "You don't own it";
        g_ini.set("mgr." + p.id, act == "hire" ? "1" : "");
        saveIni();
        util::log("businesses: %s: manager %s", p.name.c_str(), act == "hire" ? "hired" : "let go");
        ui::refresh();
        return act == "hire" ? util::fmt("A manager runs %s now: it makes %s a day, and they restock it at midnight whenever it runs out.", p.name.c_str(), homes::moneyText(incomeOf(p)).c_str())
                             : util::fmt("You let %s's manager go.", p.name.c_str());
    }
    if (act == "restock") return g_shift.place >= 0 ? "Finish your delivery shift first" : startRun(i);
    if (act == "cancelrun") { if (g_run.place != i) return "No run under way for it"; endRun("cancelled"); return "Restock run cancelled"; }
    return "Unknown request";
}

}  // namespace biz
