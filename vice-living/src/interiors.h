// How a home looks inside (v1.27). Included by homes.cpp, inside namespace homes, after `designs`.
//
// The game has most layouts several times (Trailer 2 stands 28 times on the map), each place furnished another way, and all of it is in the
// layout itself: interior entity sets, switched on and off as a whole. ViceLiving\interiors.txt (homes\make_interiors.py, from the game's own
// lists) has each of those places as a "look", and the sets that are only a floor, walls, a kitchen or curtains as "parts" to choose by
// themselves. A home of yours can wear any of them. Nothing is made by a script: no object handles, none of the 400 places for things.
//
// homes.ini: look.<id>=its key ("" as it came), parts.<id>=Group:KEY;Group:KEY,
// lookhad.<id>=the looks and parts paid for in that home (going back to one is free).
// looks-came.ini: a home's id=the sets the game itself had on before the first change. One file for all your saves' worlds: it's about the map.
// The game puts its own list back whenever the house loads: keep() has the chosen ones on again, twice a second while you're in it.
namespace interiors {
struct Look { std::string key, name; std::vector<uint32_t> sets; };
struct Part { std::string group, key, name; std::vector<uint32_t> sets; };
struct Layout { std::vector<Look> looks; std::vector<Part> parts; std::set<uint32_t> all, safes; };

std::vector<uint32_t> hexes(const std::string& s, char between) {
    std::vector<uint32_t> v;
    for (const std::string& x : util::split(s, between))
        if (const uint32_t h = uint32_t(strtoul(x.c_str(), nullptr, 16))) v.push_back(h);
    return v;
}
std::string joined(const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t h : v) s += util::fmt("%s%08X", s.empty() ? "" : ",", h);
    return s;
}
std::map<std::string, std::string> g_native;  // home -> the look it comes with, where one of them was made from that very place
const std::map<std::string, Layout>& layouts() {
    static std::map<std::string, Layout> m;
    static bool read = false;
    if (read) return m;
    read = true;
    size_t looks = 0, parts = 0;
    for (const std::string& raw : util::readLines(util::dataDir() + L"interiors.txt")) {
        const auto f = util::split(util::trim(raw), '|');
        if (f.size() < 3 || f[0].empty() || f[0][0] == '#') continue;
        if (f[0] == "came") { g_native[f[1]] = f[2]; continue; }
        Layout& l = m[f[1]];
        if (f[0] == "look" && f.size() > 5) {
            Look k{f[2], f[3], hexes(f[5], ',')};
            if (k.sets.empty()) continue;
            l.all.insert(k.sets.begin(), k.sets.end()), l.looks.push_back(k), ++looks;
        } else if (f[0] == "sets") {  // every set of the layout: some homes come with one that no look has (two beds in each other, House 1 in Kelly County)
            const auto s = hexes(f[2], ',');
            l.all.insert(s.begin(), s.end());
            if (f.size() > 3) for (uint32_t x : hexes(f[3], ',')) l.safes.insert(x);
        } else if (f[0] == "part" && f.size() > 6) {
            Part p{f[2], f[3], f[4], hexes(f[6], '+')};
            l.all.insert(p.sets.begin(), p.sets.end()), l.parts.push_back(p), ++parts;
        }
    }
    util::log("homes: interiors: %zu looks and %zu parts for %zu layouts", looks, parts, m.size());
    return m;
}
const Layout* of(const Home& h) {
    if (h.lot || h.rv || h.motel) return nullptr;
    const auto it = layouts().find(layoutName(h));
    return it == layouts().end() ? nullptr : &it->second;
}
const Look* lookOf(const Layout& l, const std::string& key) {
    for (const Look& k : l.looks) if (k.key == key) return &k;
    return nullptr;
}
std::map<std::string, std::string> partsOf(const Home& h) {  // group -> key
    std::map<std::string, std::string> m;
    for (const std::string& x : util::split(g_ini.get("parts." + h.id), ';'))
        if (const size_t c = x.find(':'); c != std::string::npos) m[x.substr(0, c)] = x.substr(c + 1);
    return m;
}
util::Ini& cameIni() {
    static util::Ini ini;
    static bool read = false;
    if (!read) read = true, ini.load(util::dataDir() + L"looks-came.ini");
    return ini;
}
std::string came(const Home& h) { return cameIni().get(h.id); }
void setCame(const Home& h, const std::string& sets) {
    cameIni().set(h.id, sets);
    cameIni().save(util::dataDir() + L"looks-came.ini", "# Vice Living: what the game itself had on in a home before its first new look. Needed to put it back\n");
}
bool wears(const Home& h) { return !g_ini.get("look." + h.id).empty(); }
bool changed(const Home& h) { return !g_ini.get("look." + h.id).empty() || !g_ini.get("parts." + h.id).empty(); }

bool had(const Home& h, const std::string& what) { const auto v = util::split(g_ini.get("lookhad." + h.id), ','); return std::find(v.begin(), v.end(), what) != v.end(); }
void nowHad(const Home& h, const std::string& what) { if (!had(h, what)) g_ini.set("lookhad." + h.id, g_ini.get("lookhad." + h.id) + (g_ini.get("lookhad." + h.id).empty() ? "" : ",") + what); }

// What a designer takes: for a whole look a twentieth of the home, for a part a fifth of that. A home bought empty gets its furniture this way too.
int64_t lookPrice(const Home& h) { return std::clamp<int64_t>(priceOf(h) / 20, 4000, 90000) / 500 * 500; }
int64_t lookPrice(const Home& h, const std::string& key) { return (key.empty() || had(h, key) ? 0 : lookPrice(h)) + (unfurnished(h) ? oldFurniturePrice(h) : 0); }
int64_t partPrice(const Home& h) { return std::clamp<int64_t>(priceOf(h) / 100, 600, 12000) / 100 * 100; }
int64_t partPrice(const Home& h, const std::string& group, const std::string& key) { return key.empty() || key == "0" || had(h, group + ":" + key) ? 0 : partPrice(h); }

// Every set this home's choice has a say in, and whether it's on.
std::map<uint32_t, bool> wanted(const Home& h, const Layout& l) {
    std::map<uint32_t, bool> m;
    const Look* k = lookOf(l, g_ini.get("look." + h.id));
    const std::vector<uint32_t> base = k ? k->sets : hexes(came(h), ',');
    for (uint32_t s : l.all) m[s] = false;
    for (uint32_t s : messOf(h)) m[s] = false;  // (a look comes tidy)
    for (uint32_t s : base) m[s] = true;
    for (const auto& c : partsOf(h)) {
        for (const Part& p : l.parts) if (p.group == c.first) for (uint32_t s : p.sets) m[s] = false;
        for (const Part& p : l.parts) if (p.group == c.first && p.key == c.second) for (uint32_t s : p.sets) m[s] = true;
    }
    if (!k) for (uint32_t s : tidied(h)) m.erase(s);  // (Tidy Up has the say in those)
    if (!k) for (uint32_t s : tidied(h, "tidyon.")) m.erase(s);
    return m;
}
// The game never switches a furnishing off while its rooms stand when a safe or a cash box to break into is part of it (found in its code 2026-12-29:
// House 1 in Kelly County had its old bed and the new one in each other). Is one of those on that has to go?
bool held(const Layout& l, const std::map<uint32_t, bool>& want, int in = interiorHere()) {
    return in && std::any_of(want.begin(), want.end(), [&](const auto& w) { return !w.second && l.safes.count(w.first) && setOn(in, w.first); });
}
// (v1.30, issue 62) Something else may keep putting a set back, or the game's answer about it may never change: then the furniture came and went
// before the player's eyes, four times a second, for as long as they were at home. Four times within half a minute and it stays as it is, until
// the rooms are made anew or the player chooses again.
struct Tries { int n = 0; bool on = false, told = false; double first = 0; };
std::map<std::pair<int, uint32_t>, Tries> g_tries;
bool g_stubborn = false;  // (for the player: said once a session)
void freshTries(int in) { for (auto it = g_tries.begin(); it != g_tries.end();) it = !in || it->first.first == in ? g_tries.erase(it) : std::next(it); }
bool mayTry(int in, uint32_t s, bool on) {
    Tries& t = g_tries[{in, s}];
    const double now = util::now();
    if (t.n && t.on == on && t.n >= 4) {
        if (!t.told) t.told = true, util::log("homes: interiors: set %08X of %d doesn't stay %s: left as it is", s, in, on ? "on" : "off");
        if (!g_stubborn) g_stubborn = true, util::notify("Something keeps changing the furnishing of this home back: it stays as it is for now");
        return false;
    }
    if (!t.n || t.on != on || now - t.first > 30.0) t = Tries{0, on, false, now};
    ++t.n;
    return true;
}
int switchTo(const std::map<uint32_t, bool>& want) {
    const int in = interiorHere();
    int n = 0;
    if (!in) return 0;
    // What comes first, what goes after it: no moment without a floor or walls.
    for (const bool on : {true, false})
        for (const auto& w : want) if (w.second == on && setValid(in, w.first) && setOn(in, w.first) != on && mayTry(in, w.first, on)) setSwitch(in, w.first, on), ++n;
    return n;
}
// The same for rooms that don't stand (what sets they have the game doesn't know then: not asked).
int switchAhead(int in, const std::map<uint32_t, bool>& want, bool stands = false) {  // stands: they do, and only what they have is asked for
    int n = 0;
    if (!stands) freshTries(in);
    const auto isOn = [in](uint32_t s) { return vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, s) != FALSE; };
    for (const bool on : {true, false})
        for (const auto& w : want) if (w.second == on && (!stands || setValid(in, w.first)) && isOn(w.first) != on && (!stands || mayTry(in, w.first, on))) setSwitch(in, w.first, on), n += isOn(w.first) == on;
    return n;
}
bool built(int in) { return vh::invoke<BOOL>(0x2BA240376BEA9F2Dull, in) != FALSE; }  // IS_INTERIOR_READY
// A look chosen on the phone before you've ever been in: what the home came with, read while its rooms don't stand. False: not known from here.
bool readWas(const Home& h, const Layout& l, int in, float d) {
    std::set<uint32_t> all = l.all;
    for (uint32_t s : messOf(h)) all.insert(s);
    std::vector<uint32_t> on;
    for (uint32_t s : all) if (vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, s) != FALSE) on.push_back(s);
    if (on.empty()) return false;
    setCame(h, joined(on));
    util::log("homes: interiors: %s: came with %d sets, read from %.0f m away", h.id.c_str(), int(on.size()), d);
    return true;
}
// While you're out: switched as long as the rooms don't stand, so you never see the change, and nothing in them is held. (The game takes them down 30 to
// 45 s after you've gone, however far: too long for a dark screen.)
void ahead() {
    if (story::on()) return;
    const Vector3 me = game::coords(game::me());
    for (const Home& h : g_homes) {
        const float d = game::dist(h.origin, me);
        if (d > 1500.f || rented(h)) continue;
        const bool first = came(h).empty();  // (chosen on the phone before you've ever been in)
        if (first && (!owned(h) || !changed(h))) continue;  // (not yours any more, or not in this save's world: how it came goes back on)
        const Layout* l = of(h);
        const int in = l ? vh::invoke<int>(0xA3B96F8F322C9361ull, world(h, h.lx, h.ly, h.lz + 1.f, 1)) : 0;  // GET_INTERIOR_AT_COORDS
        if (!in) continue;
        if (built(in)) continue;
        if (first && !readWas(h, *l, in, d)) continue;  // (not known from here: when you come home)
        const auto want = wanted(h, *l);
        if (const int n = switchAhead(in, want)) util::log("homes: interiors: %s: %d set(s) switched for its look while you're out, %.0f m away", h.id.c_str(), n, d);
        else if (!changed(h) && std::all_of(want.begin(), want.end(), [&](const auto& w) { return (vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, w.first) != FALSE) == w.second; })) setCame(h, "");  // as it came again
    }
}
// Every frame, for a home of yours close by whose rooms are only coming up (you teleported home, or woke up there): the game puts what it had on there
// itself back on then, and a safe in it couldn't go any more once the rooms stand (29 Dec: Trailer 3 in Ambrosia, two furnishings in each other).
// (v1.29, issue 49) And once they stand, four times a second, while you're about but not in: until you stepped inside, the furniture of both looks
// stood in each other, to be seen through the door and the windows, and half of it went before your eyes. The same for what you tidied up.
void arriving(double now) {
    static std::string last;
    static bool stood = true;
    static std::map<std::string, double> next;
    if (story::on()) return;
    const Vector3 me = game::coords(game::me());
    for (const Home& h : g_homes) {
        if (game::dist(h.origin, me) > 120.f || !owned(h) || rented(h)) continue;
        const bool neat = !wears(h) && !tidied(h).empty();
        if (!changed(h) && !neat) continue;
        const Layout* l = of(h);
        if (!l && !neat) continue;
        const int in = vh::invoke<int>(0xA3B96F8F322C9361ull, world(h, h.lx, h.ly, h.lz + 1.f, 1));
        if (!in) continue;
        const bool up = built(in);
        if (up != stood || last != h.id) util::log("homes: interiors: %s: its rooms %s, you %.0f m away", h.id.c_str(), up ? "stand" : "are gone", game::dist(h.origin, me)), stood = up, last = h.id, next[h.id] = 0;
        if (up && now < next[h.id]) continue;
        next[h.id] = now + 0.25;
        std::map<uint32_t, bool> want;
        if (l && changed(h) && (!came(h).empty() || (!up && readWas(h, *l, in, game::dist(h.origin, me))))) want = wanted(h, *l);
        if (neat) {
            for (uint32_t s : tidied(h)) want[s] = false;
            for (uint32_t s : tidied(h, "tidyon.")) want[s] = true;
        }
        if (want.empty() || (up && l && held(*l, want, in))) continue;
        if (const int n = switchAhead(in, want, up)) util::log("homes: interiors: %s: %d set(s) switched for its look %s", h.id.c_str(), n, up ? "with you about" : "as you arrive");
    }
}
// Before the first change: what the game itself has on here. Only known when you're in it (else at your next visit, before anything is switched).
std::vector<uint32_t> was(const Home& h, const Layout& l) {
    std::vector<uint32_t> on = hexes(came(h), ',');
    const int hi = homeYouAreIn(), in = hi >= 0 && g_homes[size_t(hi)].id == h.id ? interiorHere() : 0;
    if (!on.empty() || !in) return on;
    std::set<uint32_t> all = l.all;
    for (uint32_t s : messOf(h)) all.insert(s);
    for (uint32_t s : all) if (setOn(in, s)) on.push_back(s);
    for (uint32_t s : tidied(h)) if (std::find(on.begin(), on.end(), s) == on.end()) on.push_back(s);  // (Tidy Up's doing, not the game's)
    for (uint32_t s : tidied(h, "tidyon.")) on.erase(std::remove(on.begin(), on.end(), s), on.end());
    return on;
}
bool noteWas(const Home& h, const Layout& l) {
    if (!came(h).empty()) return true;
    const std::vector<uint32_t> on = was(h, l);
    if (on.empty()) return false;
    setCame(h, joined(on));
    return true;
}
// Which of the looks is the one it came with ("": none of them). From the game's own map data (homes\make_interiors.py).
std::string native(const Home& h, const Layout& l) {
    const auto it = g_native.find(h.id);
    return it != g_native.end() && lookOf(l, it->second) ? it->second : "";
}
// Twice a second in a home of yours. Back to how it came: once nothing is left to switch, the game has it by itself again.
void keep() {
    static double aheadAt = 0;
    if (const double now = util::now(); now - aheadAt > 2.0) aheadAt = now, ahead();
    const int hi = homeYouAreIn();
    if (hi < 0 || story::on()) return;  // (a mission sets its scenes itself)
    const Home& h = g_homes[size_t(hi)];
    if (!changed(h) && came(h).empty()) return;
    const Layout* l = of(h);
    if (!l || !interiorHere() || !noteWas(h, *l)) return;
    const auto want = wanted(h, *l);
    if (held(*l, want)) return;  // (once you're out)
    if (const int n = switchTo(want)) util::log("homes: interiors: %s: %d set(s) switched for its look %s %s", h.id.c_str(), n, g_ini.get("look." + h.id).c_str(), g_ini.get("parts." + h.id).c_str());
    else if (!changed(h)) setCame(h, "");
}

// ---- a home design carries the look it was made in (designs::capture): "KEY", or "own KEY" for the one the home came with ----
std::string lookName(const Home& h, const std::string& key) { const Layout* l = of(h); const Look* k = l ? lookOf(*l, key) : nullptr; return k ? k->name : ""; }
std::string lookNote(const Home& h) {
    const Layout* l = of(h);
    if (!l) return "";
    const std::string now = g_ini.get("look." + h.id), n = now.empty() ? native(h, *l) : "";
    return !now.empty() ? now : n.empty() ? "own" : "own " + n;
}
std::string partsNote(const Home& h) { return of(h) ? g_ini.get("parts." + h.id) : ""; }
// What a design with that note makes of this home: its look and parts then. Nothing noted (a design from before 1.27): as it is.
std::pair<std::string, std::string> asks(const Home& h, const std::string& look, const std::string& parts) {
    const Layout* l = of(h);
    std::pair<std::string, std::string> to{g_ini.get("look." + h.id), g_ini.get("parts." + h.id)};
    if (!l || look.empty()) return to;
    if (!unfurnished(h)) {  // (bought empty: only its floors and walls)
        std::string key = look;
        if (look.compare(0, 3, "own") == 0) {
            key = look.size() > 4 ? look.substr(4) : "";
            if (native(h, *l).empty()) key = "";
        }
        if (!key.empty() && key == native(h, *l)) key = "";  // (this home has it by itself: nothing to pay)
        if (key.empty() || lookOf(*l, key)) to.first = key;
    }
    to.second = "";
    for (const std::string& x : util::split(parts, ';'))
        if (std::any_of(l->parts.begin(), l->parts.end(), [&](const Part& p) { return p.group + ":" + p.key == x; })) to.second += (to.second.empty() ? "" : ";") + x;
    return to;
}
bool differs(const Home& h, const std::string& look, const std::string& parts) { const auto to = asks(h, look, parts); return to.first != g_ini.get("look." + h.id) || to.second != g_ini.get("parts." + h.id); }
int64_t costOf(const Home& h, const std::string& look, const std::string& parts) {
    const auto to = asks(h, look, parts);
    const auto now = partsOf(h);
    int64_t cost = to.first == g_ini.get("look." + h.id) || to.first.empty() || had(h, to.first) ? 0 : lookPrice(h);
    for (const std::string& x : util::split(to.second, ';'))
        if (const size_t c = x.find(':'); c != std::string::npos) if (const auto it = now.find(x.substr(0, c)); it == now.end() || it->second != x.substr(c + 1)) cost += partPrice(h, x.substr(0, c), x.substr(c + 1));
    return cost;
}
// Worker, you in that home (paid: what costOf said is paid, or will be).
// False: not at once, but while you're out (see held), or when you're back in, if you've just walked out.
bool wear(const Home& h, const std::string& look, const std::string& parts, bool paid) {
    const Layout* l = of(h);
    if (!l) return true;
    g_ini.set("look." + h.id, look), g_ini.set("parts." + h.id, parts);
    if (paid) {
        if (!look.empty()) nowHad(h, look);
        for (const std::string& x : util::split(parts, ';')) if (!x.empty()) nowHad(h, x);
    }
    saveIni();
    if (!noteWas(h, *l)) {  // (written down all the same: it's paid for)
        util::log("homes: interiors: %s wears %s %s from your next visit on", h.id.c_str(), look.c_str(), parts.c_str());
        return false;
    }
    freshTries(0);
    const auto want = wanted(h, *l);
    const bool later = held(*l, want);
    const int n = later ? 0 : switchTo(want);
    util::log("homes: interiors: %s wears %s %s now: %d set(s) switched%s", h.id.c_str(), look.empty() ? "its own look" : look.c_str(), parts.c_str(), n, later ? " (the rest while you're out)" : "");
    g_spotsAt = 0;
    return !later;
}

// You in that home: does the look it has now still wait till you're out? (Nothing is furnished before that.)
bool pending(const Home& h) { const Layout* l = of(h); return l && changed(h) && !came(h).empty() && held(*l, wanted(h, *l)); }
// You in that home: would that look have to wait till you're out?
bool waits(const Home& h, const std::string& look, const std::string& parts) {
    const Layout* l = of(h);
    if (!l) return false;
    if (!noteWas(h, *l)) return true;
    const std::string a = g_ini.get("look." + h.id), b = g_ini.get("parts." + h.id);
    g_ini.set("look." + h.id, look), g_ini.set("parts." + h.id, parts);
    const bool yes = held(*l, wanted(h, *l));
    g_ini.set("look." + h.id, a), g_ini.set("parts." + h.id, b);
    return yes;
}

std::string whyNot(int i) {
    const Home& h = g_homes[size_t(i)];
    if (!owned(h)) return "Buy it first";
    if (rented(h)) return "Tenants live there";
    if (!of(h)) return "This home only comes one way";
    if (h.mission) return h.gas ? "Not this one: it's full of poison gas" : "Not this one: a story mission takes place there";
    if (story::on()) return "Not during a mission";
    if (game::exists(g_seatedEnt)) return "Stand up first";
    if (g_designing || build::g_on || g_carrying >= 0 || party::hereId() == h.id) return "Not just now: try again in a moment";
    return "";
}
// A whole look, or "" for how it came (free). Your own furniture goes to storage; how it stood is saved as a design first.
std::string choose(int i, const std::string& asked) {
    if (const std::string no = whyNot(i); !no.empty()) return no;
    const Home& h = g_homes[size_t(i)];
    const std::string key = asked == native(h, *of(h)) ? "" : asked;  // the one it came with: free
    const Look* k = lookOf(*of(h), key);
    if (!k && !key.empty()) return "That look isn't there any more";
    if (key == g_ini.get("look." + h.id) && g_ini.get("parts." + h.id).empty() && !unfurnished(h)) return "It looks like that already";
    if (!k && unfurnished(h)) return designs::refurnish(i);
    const int64_t price = lookPrice(h, key);
    if (const std::string no = cantAfford(price); !no.empty()) return no;
    g_designing = true;
    const std::shared_ptr<void> done(nullptr, [](void*) { g_designing = false; });
    if (!jobs::post("a new look", [i, key, price, done] {
            const Home& h = g_homes[size_t(i)];
            const Layout* l = of(h);
            const Look* k = l ? lookOf(*l, key) : nullptr;
            const bool here = homeYouAreIn() == i;
            std::string how;
            if (!l || !owned(h)) return;
            if (price > 0 && !pay(price, &how)) return util::notify("%s", how.c_str());
            const double t0 = util::now();
            if (here) g_fadeStart = t0, g_fadeUntil = t0 + 20.0, WAIT(600);
            const std::shared_ptr<void> light(nullptr, [here](void*) { if (here) g_fadeUntil = std::min(g_fadeUntil, util::now() + 0.8); });
            designs::Design was = designs::capture(h);
            if (!was.lines.empty()) was.file = designs::beforeFile(h), was.name = "How it was before", designs::write(was);
            g_ini.set("unf." + h.id, ""), g_ini.set("unf.at." + h.id, ""), g_ini.set("designin." + h.id, ""), saveIni();
            livein::makeRoom(h.id);
            designs::put(i, designs::Design{}, designs::Work{});  // yours to storage, the house's own back where it stood
            bool now = true;
            if (here) now = wear(h, key, "", true), WAIT(1500), g_spotsAt = 0;
            else {
                g_ini.set("look." + h.id, key), g_ini.set("parts." + h.id, "");
                if (k) nowHad(h, key);
                saveIni();
            }
            const std::string yours = was.lines.empty() ? "" : ". Your own furniture is in storage";
            if (k && price > 0) util::notify("%s has a new look: %s, %s (%s)%s", h.label.c_str(), k->name.c_str(), money(price).c_str(), how.c_str(), yours.c_str());
            else if (k) util::notify("%s has a new look: %s%s", h.label.c_str(), k->name.c_str(), yours.c_str());
            else util::notify("%s looks the way it came%s", h.label.c_str(), yours.c_str());
            if (!now) util::notify("The designer needs an empty house: it's done when you've been out for a minute");
            phone::touch();
        })) return "Too much is going on: try again in a moment";
    return k ? "The designer is on it" : "Putting it back";
}
// One part: GROUP:KEY, or GROUP: for the one it came with (free). Your furniture stays where it is.
std::string part(int i, const std::string& what) {
    if (const std::string no = whyNot(i); !no.empty()) return no;
    const Home& h = g_homes[size_t(i)];
    const Layout* l = of(h);
    const size_t c = what.find(':');
    if (c == std::string::npos) return "What part?";
    const std::string group = what.substr(0, c), key = what.substr(c + 1);
    const Part* p = nullptr;
    for (const Part& x : l->parts) if (x.group == group && x.key == key) p = &x;
    if (!p && !key.empty()) return "That one isn't there any more";
    auto now = partsOf(h);
    if (key.empty() ? !now.count(group) : now.count(group) && now[group] == key) return "It looks like that already";
    const int64_t price = partPrice(h, group, key);
    if (const std::string no = cantAfford(price); !no.empty()) return no;
    if (!jobs::post("a new part", [i, group, key] {
            const Home& h = g_homes[size_t(i)];
            const Layout* l = of(h);
            std::string how, name;
            if (!l || !owned(h)) return;
            const bool here = homeYouAreIn() == i;
            if (here && !noteWas(h, *l)) return util::notify("Not just now: try again in a moment");
            auto now = partsOf(h);
            if (key.empty() ? !now.count(group) : now.count(group) && now[group] == key) return;  // (asked for twice while something else went on: paid once)
            const int64_t price = partPrice(h, group, key);
            if (price > 0 && !pay(price, &how)) return util::notify("%s", how.c_str());
            if (key.empty()) now.erase(group);
            else now[group] = key;
            std::string s;
            for (const auto& x : now) s += (s.empty() ? "" : ";") + x.first + ":" + x.second;
            bool atOnce = true;
            if (here) atOnce = wear(h, g_ini.get("look." + h.id), s, true);
            else {
                g_ini.set("parts." + h.id, s);
                if (!key.empty()) nowHad(h, group + ":" + key);
                saveIni();
            }
            for (const Part& x : l->parts) if (x.group == group && x.key == key) name = x.name;
            if (price > 0) util::notify("%s: %s, %s (%s)", h.label.c_str(), name.c_str(), money(price).c_str(), how.c_str());
            if (!atOnce) util::notify("The designer needs an empty house: it's done when you've been out for a minute");
            phone::touch();
        })) return "Too much is going on: try again in a moment";
    return key.empty() ? "Putting it back" : "On it";
}
// For the phone: every layout's looks and parts once, and what each home of yours wears.
std::string json() {
    std::string s = "\"interiors\":{";
    bool first = true;
    for (const auto& e : layouts()) {
        s += std::string(first ? "" : ",") + phone::js(e.first) + ":{\"l\":[", first = false;
        for (size_t k = 0; k < e.second.looks.size(); ++k) s += (k ? ",[" : "[") + phone::js(e.second.looks[k].key) + "," + phone::js(e.second.looks[k].name) + "]";
        s += "],\"p\":[";
        for (size_t k = 0; k < e.second.parts.size(); ++k) { const Part& p = e.second.parts[k]; s += (k ? ",[" : "[") + phone::js(p.group) + "," + phone::js(p.key) + "," + phone::js(p.name) + "]"; }
        s += "]}";
    }
    return s + "}";
}
std::string json(const Home& h) {
    const Layout* l = owned(h) && !h.mission ? of(h) : nullptr;
    if (!l) return "";
    std::string p;
    for (const auto& x : partsOf(h)) p += (p.empty() ? "" : ",") + phone::js(x.first) + ":" + phone::js(x.second);
    return util::fmt(",\"wear\":{\"of\":%s,\"look\":%s,\"parts\":{%s},\"had\":%s,\"lp\":%lld,\"pp\":%lld,\"more\":%lld,\"nat\":%s}", phone::js(layoutName(h)).c_str(), phone::js(g_ini.get("look." + h.id)).c_str(), p.c_str(),
                     phone::js("," + g_ini.get("lookhad." + h.id) + ",").c_str(), (long long)lookPrice(h), (long long)partPrice(h), (long long)(unfurnished(h) ? oldFurniturePrice(h) : 0), phone::js(native(h, *l)).c_str());
}
}  // namespace interiors
