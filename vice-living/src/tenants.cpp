// Vice Living - the people who rent your homes (v1.26). Put a home up for rent and three people want it: who they are, what they do, what they'd pay and
// what their last landlord says. You choose. They stay, pay, get tired of you or not; now and then something breaks, and you send somebody or go and fix it
// yourself, in the home itself, with the tools and the movements of the fixer-upper jobs (homes.cpp).
//
// Everything about a person follows from one number (who.<id>), so a save keeps no more than that, their mood and what is broken. Without tenants in the
// economy (Relaxed, or tenants=0) none of this runs: the rent just comes in, as before.
#include "worlds.h"
#include "kerosene.h"
#include "parts.h"

#include <algorithm>
#include <random>

namespace homes { std::string moneyText(int64_t v); std::string cantAfford(int64_t price); bool payFor(int64_t price, std::string* how); }
namespace economy { int chance(int n); bool tenantsOn(); int dateNumber(); }
namespace phone { std::string js(const std::string& s); void touch(); }
namespace skills { int worth(const char* key); }

namespace tenants {
namespace {
struct Job { const char* what; int late; };  // late: how often the rent waits for payday, 0 never .. 2 often
const Job kJobs[] = {{"Nurse", 0}, {"Line cook", 1}, {"Bartender", 1}, {"Bus driver", 0}, {"Musician", 2}, {"Teacher", 0}, {"Car salesperson", 1}, {"Lifeguard", 1}, {"Retired", 0},
                     {"Tattoo artist", 2}, {"Paramedic", 0}, {"Student", 2}, {"Mechanic", 1}, {"Office manager", 0}, {"Streamer", 2}, {"Boat captain", 1}, {"Hairdresser", 1}, {"Night guard", 0}};
const char* const kNames[] = {"Alma Reyes", "Curtis Bell", "Dana Whitlock", "Efrain Soto", "Gwen Tran", "Hollis Barnes", "Ines Duarte", "Jerome Pike", "Kendra Mott", "Luis Oquendo", "Mavis Greer", "Nate Colby",
                              "Odalys Peña", "Priya Nair", "Quincy Rhodes", "Rosa Lindqvist", "Sammy Fontaine", "Tessa Boyle", "Umberto Ricci", "Vera Kowalski", "Wade Hutchins", "Ximena Cruz", "Yusuf Demir", "Zelda Marsh"};
const char* const kCareful[] = {"Left the place cleaner than it was.", "Never heard a word of complaint.", "Fixed small things without asking."};
const char* const kSome[] = {"Pays, mostly. Fine neighbors.", "A bit of wear, nothing bad.", "Loud on Fridays, polite on Mondays."};
const char* const kRough[] = {"I'm still finding glitter.", "Ask about the door.", "Good luck. Really."};
struct Trouble { const char* text; const char* what; int chore; };  // chore: which of the repair jobs mends it (kChores in homes.cpp)
const Trouble kTroubles[] = {{"The pipe under the sink burst. We're standing in water!", "A burst pipe", 2}, {"There's a hole in the wall. Please don't ask.", "A hole in the wall", 0},
                             {"The shelves came down in the night. Scared us half to death.", "Shelves off the wall", 1}, {"Someone egged our windows. Can't see a thing.", "Egged windows", 4},
                             {"The plaster is coming off in big pieces.", "Falling plaster", 0}, {"The storm blew half the beach into the house.", "Sand everywhere", 3},
                             {"The blender exploded. It's on every surface.", "A kitchen to scrub", 5}, {"The cabinet door fell off. Then the other one.", "Broken cabinets", 1},
                             {"The washing machine ran over.", "A flooded floor", 2}};
// (v1.30) What they ask you for, each at most once while they live there. Yes or no on the home's page; three nights without an answer are a no, and a rude one.
struct Ask { const char *words, *what, *yes, *no; int glad, sour; };
enum Want { Cat, Paint, Birthday, Half, Lease, Friend, kWants };
const Ask kAsks[kWants] = {
    {"Would you mind a cat? Just a small one.", "Wants to keep a cat", "More wear on the home, and a happier tenant", "They'd have to do without", 14, 8},
    {"Can I paint the bedroom? I'd pay for it.", "Wants to paint the bedroom", "It costs you nothing", "It stays as it is", 12, 6},
    {"It's my birthday on Saturday. Is a party all right?", "Wants to throw a birthday party", "It gets loud, and something may break", "A quiet Saturday", 12, 9},
    {"It's been a rough month. Could I pay half for a few days?", "Asks to pay half the rent for three days", "Half the rent for three days", "The full rent, as agreed", 18, 14},
    {"I'd like to stay for good. Ten percent off, and I sign.", "Wants a long lease for 10% off", "30 days without looking for anybody else", "They stay as long as they like", 10, 4},
    {"A friend needs a room for a while. We'd pay more.", "Wants a friend to move in and pay 20% more", "More rent, and more wear on the home", "Just the one", 8, 6}};
struct Person { std::string name, job, says; int age = 0, offer = 100, care = 1, late = 0; };

util::Ini g_ini;
bool g_read = false;
bool g_paying = false;
void load() { if (!g_read) g_read = true, g_ini.load(worlds::dir() + L"tenants.ini"); }
void save() { g_ini.save(worlds::dir() + L"tenants.ini", "Vice Living: who rents your homes. who: the person (a number), mood 0-100, broke: what's broken, apps: who'd like to move in"); }
int get(const char* k, const std::string& id, int def = 0) { load(); return g_ini.geti(std::string(k) + "." + id, def); }
void set(const char* k, const std::string& id, int v) { load(); g_ini.set(std::string(k) + "." + id, std::to_string(v)); }
void drop(const char* k, const std::string& id) { load(); g_ini.set(std::string(k) + "." + id, ""); }

Person person(int seed) {
    std::mt19937 r{unsigned(seed)};
    const auto n = [&](size_t of) { return size_t(r() % of); };  // (the engine's own numbers: the same on every PC, unlike the library's distributions)
    Person p;
    p.name = kNames[n(std::size(kNames))];
    const Job& j = kJobs[n(std::size(kJobs))];
    p.job = j.what, p.late = j.late;
    p.age = p.job == "Retired" ? 62 + int(n(16)) : p.job == "Student" ? 19 + int(n(6)) : 23 + int(n(35));
    p.care = int(n(10)) < 4 ? 0 : int(n(10)) < 6 ? 1 : 2;  // 0 careful .. 2 hard on a home
    // Whoever is hard on things or pays late offers more: that's the choice
    p.offer = 88 + p.care * 9 + p.late * 6 + int(n(9));
    p.says = p.care == 0 ? kCareful[n(3)] : p.care == 1 ? kSome[n(3)] : kRough[n(3)];
    return p;
}
int seedOf(const std::string& id) {  // rented out before 1.26: somebody lives there already
    const int s = get("who", id);
    return s ? s : int(util::joaat(id.c_str()) & 0x3FFFFFFF) | 1;
}
int applicant(const std::string& id, int k) { return get("apps", id) + k * 7919; }
int wearOf(const std::string& id) { return get("wear", id); }
const char* moodWord(int m) { return m >= 70 ? "Happy" : m >= 45 ? "Fine" : m >= 25 ? "Annoyed" : "Furious"; }
std::string text(const Person& p, const std::string& label, const std::string& line, const std::string& note) { return p.name + ", " + label + "\n" + line + "\n" + note; }
std::string one(const Person& p) {
    return util::fmt("\"n\":%s,\"age\":%d,\"job\":%s,\"offer\":%d,\"says\":%s", phone::js(p.name).c_str(), p.age, phone::js(p.job).c_str(), p.offer, phone::js(p.says).c_str());
}
int64_t costOf(const std::string& id) { return get("cost", id, 150); }
}  // namespace

// Somebody out of the same crowd, for other parts (market.cpp): never retired, the people we have for the street are young
void stranger(int seed, std::string* name, std::string* job, bool* she) {
    static const char kShe[] = "fmfmfmfmfmfmffmfmfmfmfmf";  // kNames, one by one
    static_assert(sizeof(kShe) - 1 == std::size(kNames));
    Person p = person(seed);
    for (int k = 1; p.job == "Retired"; ++k) p = person(seed + k * 104729);
    *name = p.name, *job = p.job;
    for (size_t i = 0; i < std::size(kNames); ++i) if (p.name == kNames[i]) *she = kShe[i] == 'f';
}
bool on() { return economy::tenantsOn(); }
int percent(const std::string& id) {
    if (!on()) return 100;
    return (get("who", id) ? person(seedOf(id)).offer : 100) * (100 + get("deal", id)) / 100 / (get("half", id) > 0 ? 2 : 1);  // (what you two agreed on since, v1.30)
}  // of the rent you ask (they lived there before 1.26: what you ask)
// ---- finding somebody ----
bool looking(const std::string& id) { return get("apps", id) != 0; }
std::string advertise(const std::string& id) {  // three people who'd like it: the same three till tomorrow
    const int today = economy::dateNumber();
    if (looking(id) && get("day", id) == today) return "Nobody new today: choose one of the three, or look again tomorrow";
    set("apps", id, 1 + economy::chance(0x3FFFFFF)), set("day", id, today), save();
    util::log("tenants: three want %s (%d)", id.c_str(), get("apps", id));
    return "Three people want to live there: choose one";
}
std::string choose(const std::string& id, int k) {  // "" when that isn't possible
    if (!looking(id) || k < 0 || k > 2) return "";
    const int s = applicant(id, k);
    set("who", id, s), set("mood", id, 70), drop("apps", id), drop("broke", id), drop("cost", id), save();
    const Person p = person(s);
    util::log("tenants: %s moves into %s: %s, %d%% of the rent, care %d, late %d", p.name.c_str(), id.c_str(), p.job.c_str(), p.offer, p.care, p.late);
    return p.name;
}
void newcomer(const std::string& id) {  // you let the agency choose
    if (!looking(id)) set("apps", id, 1 + economy::chance(0x3FFFFFF));
    choose(id, economy::chance(3));
}
void forget(const std::string& id) { for (const char* k : {"who", "mood", "broke", "cost", "apps", "day", "nights", "want", "wait", "asked", "deal", "half", "lease", "wear"}) drop(k, id); save(); }
// ---- what they ask for (v1.30) ----
std::string answer(const std::string& id, bool yes) {
    const int w = get("want", id) - 1;
    if (w < 0 || w >= kWants) return "They aren't asking for anything";
    const Ask& a = kAsks[w];
    const Person p = person(seedOf(id));
    set("mood", id, std::clamp(get("mood", id, 70) + (yes ? a.glad : -a.sour), 0, 100)), drop("want", id), drop("wait", id);
    if (yes) {
        if (w == Cat || w == Friend) set("wear", id, wearOf(id) + 1);
        if (w == Friend) set("deal", id, get("deal", id) + 20);
        if (w == Lease) set("deal", id, get("deal", id) - 10), set("lease", id, 30);
        if (w == Half) set("half", id, 3);
        if (w == Birthday && economy::chance(100) < 35 && !get("broke", id)) set("broke", id, 7), set("cost", id, 240), set("nights", id, 0);  // (the blender)
    }
    save(), phone::touch();
    util::log("tenants: %s asked for %d at %s: %s, mood %d", p.name.c_str(), w, id.c_str(), yes ? "yes" : "no", get("mood", id, 70));
    return yes ? p.name + ": \"Thank you! You won't regret it.\"" : p.name + ": \"Oh. All right, then.\"";
}
// ---- one midnight ---- LABEL: the home; R: the rent asked times what they offered; ASK: 0 low, 1 normal, 2 high. Gives back for how many days it stands empty: 0, they stay.
// LIKED: the area thinks well of you, and so do they (v1.30).
int night(const std::string& id, const std::string& label, int64_t r, int ask, bool liked, bool* late, std::vector<std::string>* news) {
    const Person p = person(seedOf(id));
    int mood = get("mood", id, 70);
    const int broke = get("broke", id);
    mood += (ask == 0 ? 2 : ask == 2 ? -2 : 0) + (liked ? 1 : 0);
    if (const int n = get("half", id); n > 0) { if (n > 1) set("half", id, n - 1); else drop("half", id); }
    if (const int n = get("lease", id); n > 0) { if (n > 1) set("lease", id, n - 1); else drop("lease", id), set("deal", id, get("deal", id) + 10); }  // (the 10% off end with it)
    if (const int w = get("want", id); w > 0) {
        if (const int n = get("wait", id) + 1; n >= 3) mood -= kAsks[std::min(w, int(kWants)) - 1].sour + 4, drop("want", id), drop("wait", id), news->push_back(text(p, label, "I'll take that as a no, then.", p.name + " at " + label + " waited three days for an answer"));
        else set("wait", id, n);
    } else if (!broke && economy::chance(1000) < 70) {
        const int k = economy::chance(kWants), had = get("asked", id);
        if (!(had & 1 << k)) {
            set("want", id, k + 1), set("wait", id, 0), set("asked", id, had | 1 << k);
            news->push_back(text(p, label, kAsks[k].words, p.name + " at " + label + " has a question for you. Answer it on the home's page, in Real Estate"));
            util::log("tenants: %s asks for %d", id.c_str(), k);
        }
    }
    if (broke) {
        const int nights = get("nights", id) + 1;
        set("nights", id, nights), mood -= 9;
        if (nights == 3) news->push_back(text(p, label, "Hello? It's still broken here.", p.name + " is still waiting for a repair at " + label));
    } else {
        if (mood < 78) mood += 3;
        if (economy::chance(1000) < (p.care == 0 ? 40 : p.care == 1 ? 85 : 150) + 35 * wearOf(id)) {
            const int k = economy::chance(int(std::size(kTroubles)));
            const int64_t cost = std::max<int64_t>(90, (r * 7 / 10 + 60) / 10 * 10);
            set("broke", id, k + 1), set("cost", id, int(cost)), set("nights", id, 0);
            news->push_back(text(p, label, kTroubles[k].text, std::string(kTroubles[k].what) + " at " + label + ". Send somebody or fix it yourself: Real Estate"));
            util::log("tenants: %s: %s", id.c_str(), kTroubles[k].what);
        }
    }
    mood = std::clamp(mood, 0, 100);
    set("mood", id, mood);
    const int leave = get("lease", id) > 0 && mood >= 20 ? 0 : mood < 20 ? 260 : mood < 40 ? 70 : ask == 0 ? 3 : ask == 1 ? 10 : 35;
    if (economy::chance(1000) < leave) {
        const int days = ask == 0 ? 1 : ask == 1 ? 2 : 4;
        news->push_back(text(p, label, mood < 40 ? "I'm out. Find somebody else to ignore." : "I'm moving on. Thanks for everything, the keys are under the mat.",
                             util::fmt("%s left %s. Choose who's next in Real Estate, or somebody moves in in %d day%s", p.name.c_str(), label.c_str(), days, days == 1 ? "" : "s")));
        util::log("tenants: %s leaves %s (mood %d)", p.name.c_str(), id.c_str(), mood);
        forget(id);
        set("apps", id, 1 + economy::chance(0x3FFFFFF)), save();
        return days;
    }
    *late = economy::chance(1000) < (p.late == 0 ? 6 : p.late == 1 ? 30 : 75);
    if (*late) news->push_back(text(p, label, "Payday's tomorrow. You'll get double then, promise.", p.name + " at " + label + " is late with the rent and pays double tomorrow"));
    save();
    return 0;
}
// ---- repairs ----
int job(const std::string& id) { const int b = on() ? get("broke", id) : 0; return b > 0 && b <= int(std::size(kTroubles)) ? kTroubles[b - 1].chore : -1; }
void fixed(const std::string& id, bool byHand) {
    if (job(id) < 0) return;
    const Person p = person(seedOf(id));
    const int quick = get("nights", id) == 0 ? 6 : 0;
    set("mood", id, std::clamp(get("mood", id, 70) + (byHand ? 14 : 8) + quick + (byHand ? skills::worth("people") / 2 : 0), 0, 100));
    drop("broke", id), drop("cost", id), drop("nights", id), save(), phone::touch();
    util::log("tenants: %s mended%s, mood %d", id.c_str(), byHand ? " by you" : "", get("mood", id, 70));
    util::notify("%s: \"%s\"", p.name.c_str(), byHand ? "You came yourself? You're the best landlord I've had." : "All fixed. Thank you!");
}
std::string send(const std::string& id) {
    if (job(id) < 0) return "Nothing's broken there";
    if (g_paying) return "One moment";
    const int64_t cost = costOf(id);
    const std::string no = homes::cantAfford(cost);
    if (!no.empty()) return no;
    if (!jobs::post("a repair for your tenants", [id, cost, mark = parts::held(g_paying)] {
            std::string how;
            if (job(id) < 0) return;
            if (!homes::payFor(cost, &how)) return util::notify("%s", how.c_str());
            util::notify("Repair: %s (%s)", homes::moneyText(cost).c_str(), how.c_str());
            fixed(id, false);
        })) return "Too much is going on: try again in a moment";
    return "Sending somebody over";
}
// For the phone: ,"ten":{...} for a home that's rented, ,"apps":[...] for one you can choose somebody for
std::string json(const std::string& id, bool rented, bool empty) {
    if (!on()) return "";
    std::string s;
    if (rented && !empty) {
        const Person p = person(seedOf(id));
        const int m = get("mood", id, 70), b = get("broke", id);
        s += ",\"ten\":{" + one(p) + util::fmt(",\"mood\":%d,\"feels\":%s", m, phone::js(moodWord(m)).c_str());
        if (job(id) >= 0) s += util::fmt(",\"broke\":%s,\"cost\":%lld", phone::js(kTroubles[b - 1].what).c_str(), (long long)costOf(id));
        if (const int w = get("want", id) - 1; w >= 0 && w < kWants)
            s += util::fmt(",\"want\":[%s,%s,%s,%s,%d]", phone::js(kAsks[w].words).c_str(), phone::js(kAsks[w].what).c_str(), phone::js(kAsks[w].yes).c_str(), phone::js(kAsks[w].no).c_str(), 3 - get("wait", id));
        if (const int n = get("lease", id); n > 0) s += util::fmt(",\"lease\":%d", n);
        if (const int n = get("half", id); n > 0) s += util::fmt(",\"half\":%d", n);
        s += "}";
    }
    if (looking(id) && (!rented || empty)) {
        s += ",\"apps\":[";
        for (int k = 0; k < 3; ++k) s += (k ? ",{" : "{") + one(person(applicant(id, k))) + "}";
        s += "]";
    }
    return s;
}
std::string lab(const std::string& arg) {  // broke ID [N] | mood ID N | want ID N (1 to 6) | answer ID 1|0 | night ID N | ID
    const auto a = util::split(arg, ' ');
    if (a.empty() || a[0].empty()) return "tenants broke ID [N] | mood ID N | ID";
    if (a[0] == "broke" && a.size() > 1) return set("broke", a[1], a.size() > 2 ? atoi(a[2].c_str()) : 1), set("cost", a[1], 180), set("nights", a[1], 0), save(), phone::touch(), json(a[1], true, false);
    if (a[0] == "mood" && a.size() > 2) return set("mood", a[1], atoi(a[2].c_str())), save(), phone::touch(), json(a[1], true, false);
    if (a[0] == "want" && a.size() > 2) return set("want", a[1], std::clamp(atoi(a[2].c_str()), 1, int(kWants))), set("wait", a[1], 0), save(), phone::touch(), json(a[1], true, false);
    if (a[0] == "answer" && a.size() > 2) return answer(a[1], a[2] == "1") + json(a[1], true, false);
    if (a[0] == "night" && a.size() > 2) {  // so many nights at once: what they'd bring
        std::vector<std::string> news;
        int paid = 0, lates = 0, gone = 0;
        for (int k = 0; k < atoi(a[2].c_str()) && !gone; ++k) { bool late = false; gone = night(a[1], "a home", 1000, 1, false, &late, &news); lates += late, paid += !late && !gone; }
        std::string o = util::fmt("%d paid, %d late, %s; ", paid, lates, gone ? "then they left" : "still there");
        for (const std::string& n : news) o += n.substr(n.rfind('\n') + 1) + "; ";
        return o + json(a[1], true, false);
    }
    return json(a[0], true, false) + " | " + json(a[0], false, true);
}
}  // namespace tenants
