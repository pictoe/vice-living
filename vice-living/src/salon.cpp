// Vice Living - the salon's work stays on (v1.22, 2026-12-25). The game's save keeps none of it: after a restart a bought haircut
// and a tattoo were gone, seen in the game that night. So ViceLiving\salon-own.ini has what each lead has on (jason.on, lucia.on:
// piece:category:the piece it took the place of) beside what they've paid for. What a load, a switch or a scene took off goes on
// again, what you changed yourself stays changed. A part the Character Creator keeps is its business: own::tellCreator says so.
#include "kerosene.h"
#include "ownclothes.h"
#include "parts.h"
#include "salon.h"
#include "story.h"

#include <algorithm>
#include <atomic>

namespace clothes { std::string salonGroup(uint32_t id, char who); bool salonBusy(); }  // clothes.cpp: "Tattoos", "Hairstyles"..., "" if it isn't the salon's; one is being paid

namespace salon {
namespace {
struct On { uint32_t id = 0, cat = 0, under = 0; double back = 0; int times = 0; };  // back: when it was put on again last, and how often within a minute
std::vector<On> g_on[2];  // Jason, Lucia
On g_was;                 // what the last one chosen took the place of
uint32_t g_wasFor = 0;
bool g_loaded = false;
std::atomic<int> g_jobs{0};
bool g_event = true;  // the game dressed them (a load, a switch, a scene): what's missing goes on again
double g_since = 0;
int g_tries = 0;
constexpr uint64_t kJasonModel = 0xFBF1DAE41545B75Dull, kLuciaModel = 0x6B13B6B43F959856ull;
char playing() {
    const uint64_t m = game::modelOf(game::basePed());
    return m == kJasonModel ? 'M' : m == kLuciaModel ? 'F' : 0;
}
std::vector<On>& on(char who) {
    if (!g_loaded) {
        g_loaded = true;
        util::Ini ini;
        ini.load(util::dataDir() + L"salon-own.ini");
        for (int i = 0; i < 2; ++i)
            for (const std::string& t : util::split(ini.get(i ? "lucia.on" : "jason.on"), ',')) {
                On o;
                if (sscanf(t.c_str(), " %x:%x:%x", &o.id, &o.cat, &o.under) != 3 || !o.id) continue;
                g_on[i].erase(std::remove_if(g_on[i].begin(), g_on[i].end(), [&](const On& q) { return q.cat == o.cat; }), g_on[i].end());  // one a place
                g_on[i].push_back(o);
            }
    }
    return g_on[who == 'F'];
}
void keep() {
    util::Ini ini;
    ini.load(util::dataDir() + L"salon-own.ini");
    for (int i = 0; i < 2; ++i) {
        std::string w;
        for (const On& o : g_on[i]) w += util::fmt("%s%08X:%08X:%08X", w.empty() ? "" : ",", o.id, o.cat, o.under);
        ini.set(i ? "lucia.on" : "jason.on", w);
    }
    ini.save(util::dataDir() + L"salon-own.ini", "# Vice Living: haircuts, colours, nails and tattoos each lead has paid for, and has on (piece:category:the piece before it)\n");
}
bool drop(std::vector<On>& l, uint32_t id) {
    const size_t n = l.size();
    l.erase(std::remove_if(l.begin(), l.end(), [id](const On& o) { return o.id == id; }), l.end());
    return l.size() != n;
}
// The Character Creator has a part of its own on there, and keeps it.
bool creators(uint32_t cat) {
    const HMODULE mod = GetModuleHandleW(L"CharacterCreator.asi");
    const auto keeps = mod ? reinterpret_cast<int (*)(uint32_t)>(reinterpret_cast<void*>(GetProcAddress(mod, "CreatorKeepsPart"))) : nullptr;
    return keeps && keeps(cat) == 1;
}
uint32_t itemIn(const std::vector<metaped::Worn>& v, uint32_t cat) { for (const metaped::Worn& p : v) if (p.cat == cat) return p.item; return 0; }
bool has(const std::vector<metaped::Worn>& v, uint32_t id) { return std::any_of(v.begin(), v.end(), [id](const metaped::Worn& p) { return p.item == id; }); }
void putBack(char who, std::vector<uint32_t> ids) {
    jobs::post("Your look", [who, ids, mark = parts::counted(g_jobs)] {
        for (uint32_t id : ids) {
            const Ped me = game::me();
            if (playing() != who || !game::exists(me) || !wears(id)) continue;
            std::vector<metaped::Worn> was, is;
            const uint32_t cat = own::catOf(id);
            metaped::worn(me, &was);
            wardrobe::wearOnNow(me, id);
            const bool ok = metaped::worn(me, &is) && has(is, id);
            if (const uint32_t old = itemIn(was, cat); !ok && old && !itemIn(is, cat)) wardrobe::wearOnNow(me, old);  // never left without
            util::log("salon: %08X %s", id, ok ? "is back on" : "didn't go back on");
        }
    });
}
}  // namespace

void chose(uint32_t id, char lead) {
    const char who = lead ? lead : playing();
    if (!who || clothes::salonGroup(id, who).empty()) return;
    std::vector<On>& l = on(who);
    On o;
    o.id = id, o.cat = own::catOf(id);
    std::vector<metaped::Worn> is;
    if (who == playing() && metaped::worn(game::me(), &is)) o.under = itemIn(is, o.cat);
    if (o.under == id) o.under = 0;
    g_was = On(), g_wasFor = id;
    for (const On& q : l)
        if (q.id == id || q.cat == o.cat) {  // one a place: a tattoo there goes under the needle again
            if (q.id != id) g_was = q;
            if (q.under && q.under != id) o.under = q.under;  // the one from before the salon, not the last of ours
        }
    l.erase(std::remove_if(l.begin(), l.end(), [&](const On& q) { return q.id == id || q.cat == o.cat; }), l.end());
    l.push_back(o);
    keep();
    g_event = true, g_since = util::now(), g_tries = 0;  // it's on its way: until it's there nothing is taken for your own change
}
void undo(uint32_t id, char lead) {
    const char who = lead ? lead : playing();
    if (!who || !drop(on(who), id)) return;
    if (g_wasFor == id && g_was.id) on(who).push_back(g_was);
    keep();
}
void theirs(uint32_t cat) {
    const char who = playing();
    if (!who) return;
    std::vector<On>& l = on(who);
    const size_t n = l.size();
    l.erase(std::remove_if(l.begin(), l.end(), [cat](const On& o) { return o.cat == cat; }), l.end());
    if (l.size() != n) keep();
}
bool wears(uint32_t id) {
    const char who = playing();
    if (!who) return false;
    const std::vector<On>& l = on(who);
    return std::any_of(l.begin(), l.end(), [id](const On& o) { return o.id == id; });
}
bool canTakeOff(uint32_t id) {
    const std::string g = clothes::salonGroup(id, playing());
    return g == "Tattoos" || g == "Nails" || g == "Brow Gel" || g == "Chest Hair";
}
void takeOff(uint32_t id) {
    jobs::post("Your look", [id, mark = parts::counted(g_jobs)] {
        const char who = playing();
        if (!who || !canTakeOff(id)) return;
        uint32_t under = 0;
        for (const On& o : on(who)) if (o.id == id) under = o.under;
        const Ped me = game::me();
        if (std::vector<metaped::Worn> now; metaped::worn(me, &now) && !has(now, id)) {  // it isn't there: only on the list
            drop(on(who), id), keep();
            wardrobe::unmarkNow(id);
            return util::log("salon: %08X wasn't on any more", id);
        }
        const bool ok = under ? wardrobe::wearOnNow(me, under, true) : wardrobe::takeOffNow(me, id);
        std::vector<metaped::Worn> is;
        const bool off = ok && metaped::worn(me, &is) && !has(is, id);
        const std::string name = wardrobe::itemLabel(id);
        util::log("salon: %08X %s, %08X back", id, off ? "off" : "didn't come off", under);
        if (off) drop(on(who), id), keep(), wardrobe::unmarkNow(id);
        util::notify(off ? "%s: off" : "%s didn't come off just now: try again in a moment", name.c_str());
    });
}

void tick(double now) {
    static double next = 0, seen = 0;
    static Ped last;
    if (now < next) return;
    next = now + 2.0;
    if (g_jobs || own::holding() || clothes::salonBusy()) return;
    const Ped me = game::me();
    const char who = playing();
    if (!who || !game::exists(me) || !(me == game::basePed()) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        g_event = true, g_since = now, g_tries = 0;
        return;
    }
    if (!(me == last) || now - seen > 15) g_event = true, g_since = now, g_tries = 0, last = me;
    seen = now;
    std::vector<On>& l = on(who);
    if (l.empty()) return;
    std::vector<metaped::Worn> is;
    if (!metaped::worn(me, &is) || is.empty()) return;
    std::vector<On> gone;
    for (const On& o : l) if (!has(is, o.id)) gone.push_back(o);
    if (gone.empty()) {
        if (g_event && now - g_since > 20) g_event = false, g_tries = 0;
        return;
    }
    if (now - g_since < 6) return;  // (your clothes first)
    if (story::on()) {  // on a mission the story sees to how they look: yours after it
        g_event = true, g_since = now, g_tries = 0;
        return;
    }
    std::vector<uint32_t> again;
    bool left = false;
    for (const On& o : gone) {
        const uint32_t there = itemIn(is, o.cat);
        if (!creators(o.cat)) {
            if (g_event && g_tries < 4) { again.push_back(o.id); continue; }
            // Another one of yours: left so. Nothing there, or the one from before: the game dressed them again (it does in some doorways),
            // and it goes back on; gone again and again within a minute, it's you who doesn't want it.
            if (!there || there == o.under) {
                if (g_event) continue;  // it won't stay on now: the next load or switch
                On& q = *std::find_if(l.begin(), l.end(), [&](const On& x) { return x.id == o.id; });
                if (now - q.back > 60) q.times = 0;
                if (q.times < 5) { q.back = now, ++q.times, again.push_back(o.id); continue; }
            }
        }
        util::log("salon: %08X was changed for %08X: left so", o.id, there);
        left = drop(l, o.id) || left;
    }
    if (left) keep();
    if (again.empty()) return;
    g_since = now;
    if (g_event) ++g_tries;
    util::log("salon: the game took %zu off: on again", again.size());
    putBack(who, again);
}

std::string lab() {  // clothes looks: what's kept on the lead you play
    std::string o;
    if (const char who = playing()) for (const On& q : on(who)) o += util::fmt("%08X:%08X:%08X ", q.id, q.cat, q.under);
    return o.empty() ? "nothing kept on" : o;
}
}  // namespace salon
