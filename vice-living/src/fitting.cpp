// The Boutique's fitting room (v1.21): "Try It On" on a piece's page puts it on you, with the camera in front of you, before
// you pay for it. Left / right: the next piece; up / down: the next kind; V (right stick): the next colour; the mouse or the
// right stick walks round you. What you wore goes back on when you leave; a piece you bought here stays on.
// The piece goes on the body only (the photo studio's way), never into the wardrobe, so a game closed in the middle of it
// leaves nothing behind: the next load dresses you from the wardrobe.
#include "kerosene.h"
#include "lang.h"
#include "parts.h"
#include "fitting.h"
#include "keys.h"
#include "ownclothes.h"
#include "story.h"
#include "bar.h"

#include <algorithm>
#include <atomic>

namespace homes {
std::string moneyText(int64_t v);
std::string cantAfford(int64_t price);
bool otherMenusUp();                                     // Kerosene's or the Character Creator's menu is open
bool sightClear(const Vector3& a, const Vector3& b);     // nothing solid between them
std::string keyFor(const char* pad, const char* keyboard);  // the name of a button on the device you used last
bool busyHere();                                         // Rearrange House is on, or you're carrying a piece
void getUpNow();                                         // up from the seat you're on, at once
}
namespace phone { int bodyPartOf(const std::string& c); }

namespace fitting {
namespace {
struct Design { std::string name; std::vector<Piece> looks; };
struct Kind { std::string name; std::vector<Design> designs; };
std::vector<Kind> g_kinds;
int g_kind = 0, g_design = 0, g_look = 0;
uint32_t g_want = 0;          // asked for on the phone: starts when it's put away
double g_wantAt = 0;
double g_camSince = 0, g_camNext = 0;  // the game had no camera for us since then; asked again from then on
constexpr uint32_t kLook = 0xFFFFFFFEu;  // the piece that is a whole look
struct Set { std::string name; std::vector<uint32_t> ids; } g_set;  // the look asked for (no ids: none)
struct Over { std::vector<uint32_t> outer, head, tops; } g_over;  // what you came in with that lies over a look and isn't part of it; the look's own tops
constexpr uint32_t kAny = 0xFFFFFFFFu;  // g_want at a store: any piece it has
struct Store { std::string name; std::vector<std::string> kinds; int street = 2; Vector3 at{}; } g_store;  // whose racks these are (no name: the phone's Try It On)
std::atomic<bool> g_on{false};
std::atomic<bool> g_leaving{false};  // left, and the job that dresses you hasn't run yet: a purchase under way still counts
int g_cam = -1;
float g_yaw = 0, g_dist = 1.7f, g_z = 1.25f;  // where the camera stands round you (from the front), how far, at what height
float g_facing = 0;           // the way you face
Ped g_ped{};                  // the one trying things on: a switch in here must not dress the other lead
int g_health = 0;
Vector3 g_from{};                   // where you stand while it's open
Vector3 g_lastGp{};
bool g_haveGp = false, g_confirm = false;
double g_confirmAt = 0, g_applyAt = 0, g_msgAt = 0, g_leftAt = 0, g_last = 0;
std::string g_msg;
std::vector<metaped::Worn> g_was;  // what you came in with
std::vector<metaped::Worn> g_light;  // sportswear, for a tattoo to be seen; empty: not put on yet
std::atomic<int> g_jobs{0};
std::atomic<uint32_t> g_shown{0};  // the piece on you now (0: your own clothes)
std::atomic<uint32_t> g_asked{0};  // the piece last sent to the dresser
std::atomic<uint32_t> g_wont{0};   // the piece that was tried and wouldn't go on
std::vector<uint32_t> g_bought;    // bought in here: they stay on
std::vector<int> g_presses;
uint32_t g_faced = 0;              // the piece the camera has turned to
bool g_down[256] = {};

void say(const std::string& s) { g_msg = s, g_msgAt = util::now(); }
// Who stands frozen before the camera, on disk: the mod can be reloaded in the middle of it (livein.cpp does the same).
std::wstring noteFile() { return util::dataDir() + L"fitting.tmp"; }
void note(bool on) {
    if (!on) { DeleteFileW(noteFile().c_str()); return; }
    if (FILE* f = _wfopen(noteFile().c_str(), L"wb")) fprintf(f, "%lu %llu %llu\n", GetCurrentProcessId(), (unsigned long long)g_ped.a, (unsigned long long)g_ped.b), fclose(f);
}
void leftOver() {
    FILE* f = _wfopen(noteFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    unsigned long long a = 0, b = 0;
    const int n = fscanf_s(f, "%lu %llu %llu", &run, &a, &b);
    fclose(f);
    note(false);
    if (n != 3 || run != GetCurrentProcessId()) return;
    Ped p{};
    p.a = a, p.b = b;
    if (!game::exists(p)) return;
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(p, TRUE);  // (hidden while changing)
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    util::log("fitting: the mod was reloaded in the fitting room: out of it, dressed from the wardrobe");
    if (p == game::me() && !ENTITY::IS_ENTITY_DEAD(p)) jobs::post("Your own clothes", [] { wardrobe::dressFromWardrobe(true); });
}
bool same(const metaped::Worn& a, const metaped::Worn& b) { return a.item == b.item && a.cat == b.cat; }
bool has(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& p) { return p.item == item; }); }

std::vector<uint32_t> idsOf(const std::vector<metaped::Worn>& v) {
    std::vector<uint32_t> ids;
    for (const metaped::Worn& p : v) if (p.item) ids.push_back(p.item);
    return ids;
}
// How far out a top is worn: a T-shirt under a shirt, a shirt under a jacket. 0: anything else.
int layerOf(uint32_t cat) {
    static const char* const kLayers[] = {"tshirts tanktops", "shirts", "sweatshirts hoodies", "vests gilets", "jackets coats"};
    for (int i = 0; i < int(std::size(kLayers)); ++i)
        for (const std::string& n : util::split(kLayers[i], ' '))
            for (const char* pre : {"", "alt", "proxy"}) if (util::joaat((pre + n).c_str()) == cat) return i + 1;
    return 0;
}
// Worker: you wear exactly these again. What's on you now that isn't among them: off (or replaced by one of them, which goes on).
bool setTo(const Ped& me, const std::vector<metaped::Worn>& want) {
    const std::vector<uint32_t> wanted = idsOf(want);
    const int wants = wardrobe::coverOf(wanted, true);  // leggings you came in with count: they're what you had on your legs
    // Off with it. What `want` covers stays covered until its own pieces are on; what it leaves bare is meant to be (a tattoo's sportswear, or
    // you came in without a shirt), so nothing tried on in here stays on for that.
    const auto off = [&](uint32_t id) {
        const int on = wardrobe::coverOf({id}, true);
        if (!(on & ~wants)) return wardrobe::offSafely(me, id, wanted);
        std::vector<uint32_t> rest;
        for (uint32_t w : wardrobe::wornNow(me)) if (w != id && std::count(wanted.begin(), wanted.end(), w)) rest.push_back(w);
        return !(on & wants & ~wardrobe::coverOf(rest, true)) && wardrobe::takeOffNow(me, id);
    };
    for (int go = 0; go < 3; ++go) {
        std::vector<metaped::Worn> is;
        if (!metaped::worn(me, &is)) return false;
        std::vector<uint32_t> missing, extra;
        // From the inside out: the T-shirt put back on after the open shirt over it showed through the shirt.
        std::vector<metaped::Worn> back = want;
        std::stable_sort(back.begin(), back.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return layerOf(a.cat) < layerOf(b.cat); });
        for (const metaped::Worn& p : back) if (p.item && !has(is, p.item)) missing.push_back(p.item);
        for (const metaped::Worn& p : is) if (p.item && !has(want, p.item)) extra.push_back(p.item);
        std::stable_partition(missing.begin(), missing.end(), [](uint32_t id) { return !wardrobe::underwear(id); });  // (briefs put on before the dress took the trousers off)
        if (missing.empty() && extra.empty()) return true;
        for (uint32_t id : missing) wardrobe::wearOnNow(me, id);
        for (uint32_t id : extra) if (wardrobe::isOnNow(me, id)) off(id);
        WAIT(50);
    }
    // The Character Creator's parts (a borrowed face) are back a second or two after the hair: not taken for a failure before that
    std::vector<metaped::Worn> is;
    for (const double t = util::now(); game::exists(me); WAIT(100)) {
        is.clear(), metaped::worn(me, &is);
        if (std::all_of(want.begin(), want.end(), [&](const metaped::Worn& p) { return !p.item || has(is, p.item); })) {
            std::string still;  // clothes from in here that wouldn't come off: not yours to walk out in
            for (const metaped::Worn& p : is) if (p.item && metaped::covers(p.cat) && !has(want, p.item) && wardrobe::isOnNow(me, p.item)) off(p.item);
            is.clear(), metaped::worn(me, &is);
            for (const metaped::Worn& p : is) if (p.item && metaped::covers(p.cat) && !has(want, p.item) && wardrobe::isOnNow(me, p.item)) still += util::fmt(" %08X", p.item);
            if (still.empty()) return true;
            util::log("fitting: still on:%s", still.c_str());
            return false;
        }
        if (util::now() - t > 3.0 || ENTITY::IS_ENTITY_DEAD(me)) break;
    }
    std::string no;
    for (const metaped::Worn& p : want) if (p.item && !has(is, p.item)) no += util::fmt(" %08X", p.item);
    util::log("fitting: not back on:%s", no.c_str());
    return false;
}
bool ownClothesBack(const Ped& me) { return setTo(me, g_was); }
// Tattoos and chest hair are seen on skin: into shorts, Lucia with a sports bra, everything else that covers off. Out of sight while changing.
bool onSkin(const std::string& group) { return group == "Tattoos" || group == "Chest Hair"; }
void lighten(const Ped& me) {
    const struct Hide { Ped p; Hide(const Ped& q) : p(q) { ENTITY::SET_ENTITY_VISIBLE(p, FALSE); } ~Hide() { if (game::exists(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE); } } hide(me);
    std::vector<uint32_t> put;
    if (playing() == 'F') put = {0xA9A944AFu, 0x00897030u};  // Eris Basics Cross Strap Bra (Black), Eris Elite Shorts (Black)
    else put = {0xDEEE9478u};                                // Mid Thigh Swim Shorts (Black & White Marbled)
    // Nothing comes off before these are seen on, and they have to be on at the end: nobody stands there undressed.
    std::vector<metaped::Worn> is;
    auto dressed = [&] { is.clear(); return metaped::worn(me, &is) && std::all_of(put.begin(), put.end(), [&](uint32_t id) { return has(is, id); }); };
    for (int go = 0; go < 2 && !dressed(); ++go)
        for (uint32_t id : put) if (!has(is, id)) wardrobe::wearOnNow(me, id, true);
    // What they have to end up in: these, and all of yours that isn't clothing (hair, beard, eyes, other tattoos).
    std::vector<metaped::Worn> light;
    for (const metaped::Worn& p : g_was) if (p.item && !metaped::covers(p.cat)) light.push_back(p);
    if (dressed()) {
        const std::vector<metaped::Worn> over = is;
        for (const metaped::Worn& p : over) if (p.item && metaped::covers(p.cat) && !std::count(put.begin(), put.end(), p.item)) wardrobe::takeOffNow(me, p.item);
        WAIT(300);
        for (const metaped::Worn& p : is) if (std::count(put.begin(), put.end(), p.item)) light.push_back(p);
        if (dressed()) {
            // Trousers coming off take a borrowed face and the beard with them; the Character Creator puts its own back.
            for (const double t = util::now(); util::now() - t < 3.0 && !std::all_of(light.begin(), light.end(), [&](const metaped::Worn& p) { return has(is, p.item); }); dressed()) WAIT(100);
            setTo(me, light);
            if (dressed()) { g_light = light; return; }
        }
    }
    util::log("fitting: the sportswear wouldn't stay on: shown with your own clothes");
    ownClothesBack(me);
}
// A whole look on you (v1.22): its pieces one after another, then off with what you had over it that isn't part of it (your jacket
// would hide their shirt; their cap isn't your cap). Nothing that could bare you comes off: only what lies over the look's own pieces.
int wearSet(const Ped& me, const std::vector<uint32_t>& set, const Over& over) {
    std::vector<metaped::Worn> is;
    // All of it on first, and only then off with what it takes the place of: a dress made way for the shirt while the jeans were still loading.
    for (uint32_t id : set) if (is.clear(), !metaped::worn(me, &is) || !has(is, id)) wardrobe::wearOnNow(me, id);
    for (uint32_t w : wardrobe::wornNow(me))
        if (!std::count(set.begin(), set.end(), w)) {
            const std::vector<uint32_t> on = wardrobe::wornNow(me);
            if (std::any_of(set.begin(), set.end(), [&](uint32_t id) { return wardrobe::samePlace(id, w) && std::count(on.begin(), on.end(), id); })) wardrobe::offSafely(me, w, set);
        }
    is.clear();
    metaped::worn(me, &is);
    const int on = int(std::count_if(set.begin(), set.end(), [&](uint32_t id) { return has(is, id); }));
    if (on * 2 < int(set.size())) return on;
    for (uint32_t id : over.head) if (has(is, id)) wardrobe::takeOffNow(me, id);
    if (std::any_of(over.tops.begin(), over.tops.end(), [&](uint32_t id) { return has(is, id); }))  // (your jacket only when their top is really on)
        for (uint32_t id : over.outer) if (has(is, id)) wardrobe::takeOffNow(me, id);
    return on;
}
// What of yours lies over a look: a jacket or vest when it has a top of its own, and hats, glasses and masks it hasn't got.
Over overLook(char who, const std::vector<uint32_t>& set, const std::vector<metaped::Worn>& was) {
    std::vector<uint32_t> outer, head;
    Over off;
    bool jacket = false;
    const auto in = [](const std::string& g, std::initializer_list<const char*> l) { return std::any_of(l.begin(), l.end(), [&](const char* x) { return g == x; }); };
    for (const Piece& p : pieces(who)) {
        const bool o = in(p.group, {"Jackets & Coats", "Vests & Gilets", "Body Armor"}), h = in(p.group, {"Hats & Caps", "Glasses", "Masks", "Helmets", "Headphones & Earbuds"});
        if (std::count(set.begin(), set.end(), p.id)) {
            jacket = jacket || o;
            if (in(p.group, {"T-Shirts & Tops", "Shirts", "Dresses", "Hoodies", "Sweatshirts"})) off.tops.push_back(p.id);
        }
        if (!o && !h) continue;
        std::vector<uint32_t>& v = o ? outer : head;
        if (const uint32_t c = own::catOf(p.id); c && !std::count(v.begin(), v.end(), c)) v.push_back(c);
    }
    for (const metaped::Worn& w : was) {
        if (!w.item || std::count(set.begin(), set.end(), w.item)) continue;
        if (std::count(head.begin(), head.end(), w.cat)) off.head.push_back(w.item);
        else if (!jacket && std::count(outer.begin(), outer.end(), w.cat)) off.outer.push_back(w.item);
    }
    return off;
}
// Worker: a look that's on you is yours to keep on: in the wardrobe and in our own list, and what it took the place of isn't worn any more.
void keepLook(const Ped& me, const std::vector<uint32_t>& look, const std::vector<metaped::Worn>& was, const Over& over) {
    std::vector<uint32_t> gone = over.head;
    gone.insert(gone.end(), over.outer.begin(), over.outer.end());
    own::stays(look, was, gone);
    for (uint32_t id : look) own::isOwn(id) ? own::tellCreator(id) : (void)wardrobe::markNow(id);
    wardrobe::keepCovered(me);
}
// Worker: a look of yours on for good. With something of yours for the half it would leave bare.
void dressFor(const Ped& me, const std::vector<uint32_t>& look, const Over& over) {
    std::vector<metaped::Worn> was, is;
    if (look.empty() || !metaped::worn(me, &was)) return;
    if (!wardrobe::coverFor(me, look)) return util::notify("That look would leave you half dressed: put something else on with it first");
    const int n = wearSet(me, look, over);
    std::vector<uint32_t> on;
    metaped::worn(me, &is);
    for (uint32_t id : look) if (has(is, id)) on.push_back(id);
    util::log("fitting: a look of %zu on for good: %d on", look.size(), n);
    keepLook(me, on, was, over);
    if (on.size() < look.size()) util::notify("%zu of that look's %zu pieces went on just now", on.size(), look.size());
}
// The plain things a piece is shown with when it would leave you half dressed (a top tried on over a dress): the photo studio's.
std::vector<uint32_t> plainFor(int bare) {
    const bool her = playing() == 'F';
    std::vector<uint32_t> v;
    if (bare & 2) v.push_back(her ? 0xCDAA0AAEu : 0x239BE3CCu);  // Baggy Jeans (Dark Faded Black), Classic Joggers (Black)
    if (bare & 1) v.push_back(her ? 0x5768E641u : 0xC2E3561Cu);  // Basic Scoop Neck Tank (White), Basic Jersey T-Shirt (White)
    return v;
}
int costs(const Piece& p) {  // what's still to pay for it
    if (p.set.empty()) return p.price;
    int n = 0;
    std::vector<uint32_t> seen;  // (two pieces of one design are in each other's list of colours)
    for (const Kind& k : g_kinds) for (const Design& d : k.designs) for (const Piece& q : d.looks)
        if (q.set.empty() && std::count(p.set.begin(), p.set.end(), q.id) && !std::count(seen.begin(), seen.end(), q.id) && !owns(q.id) && !std::count(g_bought.begin(), g_bought.end(), q.id))
            n += q.price, seen.push_back(q.id);
    return n;
}
bool haveIt(const Piece& p) {
    const auto got = [](uint32_t id) { return owns(id) || std::count(g_bought.begin(), g_bought.end(), id) > 0; };
    return p.set.empty() ? got(p.id) : std::all_of(p.set.begin(), p.set.end(), got);
}
const Piece* chosen() {
    if (g_kinds.empty()) return nullptr;
    const Kind& k = g_kinds[size_t(std::clamp(g_kind, 0, int(g_kinds.size()) - 1))];
    if (k.designs.empty()) return nullptr;
    const Design& d = k.designs[size_t(std::clamp(g_design, 0, int(k.designs.size()) - 1))];
    return d.looks.empty() ? nullptr : &d.looks[size_t(std::clamp(g_look, 0, int(d.looks.size()) - 1))];
}
void apply() {  // the chosen piece on you, over your own clothes
    const Piece* p = chosen();
    if (!p || g_jobs) return;
    const uint32_t id = p->id;
    const std::string name = p->name;
    const bool skin = onSkin(p->group);
    if (!p->set.empty()) {
        g_asked = id, g_applyAt = 0;
        jobs::post("Trying it on", [set = p->set, over = g_over, mark = parts::counted(g_jobs)] {
            const Ped me = game::me();
            if (!game::exists(me) || !(me == g_ped)) return;
            wardrobe::Modest modest(me, set, idsOf(g_was));
            ownClothesBack(me);
            std::vector<uint32_t> with = set;  // nothing for the legs in it, and you're in a dress: plain trousers with it
            const std::vector<uint32_t> plain = plainFor(wardrobe::bares(wardrobe::wornNow(me), set));
            with.insert(with.begin(), plain.begin(), plain.end());
            if (!plain.empty()) say("Shown with something plain: the look has nothing for that half");
            const int n = wearSet(me, with, over) - int(plain.size());
            const bool ok = n * 2 >= int(set.size()) && modest.settle(false);
            g_shown = ok ? kLook : 0;
            util::log("fitting: a look of %zu: %d on", set.size(), n);
            if (!ok) g_wont = kLook, say("That look won't go on you here"), ownClothesBack(me);
            else if (n < int(set.size())) say(util::fmt("%d of its %zu pieces go on you together", n, set.size()));
        });
        return;
    }
    g_asked = id, g_applyAt = 0;
    jobs::post("Trying it on", [id, name, skin, mark = parts::counted(g_jobs)] {
        const Ped me = game::me();
        if (game::exists(me) && me == g_ped) {
            wardrobe::Modest modest(me, {id}, idsOf(skin && !g_light.empty() ? g_light : g_was));
            if (skin && !g_light.empty()) { if (!setTo(me, g_light)) util::log("fitting: the sportswear didn't all go back on before %08X", id); }
            else if (!ownClothesBack(me)) util::log("fitting: your own clothes didn't all go back on before %08X", id);
            if (skin && g_light.empty()) lighten(me);
            bool ok = has(skin ? g_light : g_was, id);
            if (!ok)
                for (uint32_t x : plainFor(wardrobe::bares(wardrobe::wornNow(me), {id}))) wardrobe::wearOnNow(me, x), say("Shown with something plain: it would leave you half dressed");
            const bool half = !ok && wardrobe::bares(wardrobe::wornNow(me), {id}) != 0;  // nothing plain went on with it
            if (!ok && !half && wardrobe::wearOnNow(me, id, true)) {  // (read from the body itself: leggings and briefs count as its lower half, which isOnNow leaves out)
                std::vector<metaped::Worn> is;
                ok = metaped::worn(me, &is) && has(is, id) && (skin || modest.settle(false));
            }
            g_shown = ok ? id : 0;
            util::log("fitting: %08X %s %s", id, name.c_str(), ok ? "is on" : "didn't go on");
            if (!ok) {
                g_wont = id, say(half ? "That one won't go on over what you wear" : "That one won't go on you here");
                setTo(me, skin && !g_light.empty() ? g_light : g_was);  // what came off for it goes on again
            }
        }
    });
}
bool sold(const Piece& p) {  // what this store has
    if (g_store.name.empty()) return true;
    if (p.cat.size() > 7 && p.cat.compare(p.cat.size() - 7, 7, ", Salon") == 0) return std::find(g_store.kinds.begin(), g_store.kinds.end(), p.group) != g_store.kinds.end();
    const bool street = p.cat.size() > 8 && p.cat.compare(p.cat.size() - 8, 8, ", Street") == 0;
    if (p.cat == "Originals" || (g_store.street == 0 && street) || (g_store.street == 1 && !street)) return false;
    return g_store.kinds.empty() || std::find(g_store.kinds.begin(), g_store.kinds.end(), p.group) != g_store.kinds.end();
}
void build(char who) {
    g_kinds.clear(), g_over = {};
    if (!g_set.ids.empty()) {  // a look: all of it, then each piece, with the colours it comes in
        const std::vector<Piece> all = pieces(who);
        Piece whole{kLook, "The Whole Look", g_set.name, g_set.name, "", 0, ""};
        for (uint32_t id : g_set.ids) {
            const auto p = std::find_if(all.begin(), all.end(), [id](const Piece& x) { return x.id == id; });
            if (p == all.end()) continue;
            whole.set.push_back(id);
            Design d{p->design, {*p}};
            for (const Piece& q : all) if (q.id != id && q.cat == p->cat && q.design == p->design) d.looks.push_back(q);
            g_kinds.push_back({p->group, {d}});
        }
        if (whole.set.empty()) { g_kinds.clear(); return; }
        g_over = overLook(who, whole.set, g_was);
        g_kinds.insert(g_kinds.begin(), Kind{"The Whole Look", {Design{whole.design, {whole}}}});
        return;
    }
    for (const Piece& p : pieces(who)) {
        if (!sold(p)) continue;
        auto k = std::find_if(g_kinds.begin(), g_kinds.end(), [&](const Kind& x) { return x.name == p.cat; });
        if (k == g_kinds.end()) g_kinds.push_back({p.cat, {}}), k = g_kinds.end() - 1;
        auto d = std::find_if(k->designs.begin(), k->designs.end(), [&](const Design& x) { return x.name == p.design; });
        if (d == k->designs.end()) k->designs.push_back({p.design, {}}), d = k->designs.end() - 1;
        d->looks.push_back(p);
    }
    for (Kind& k : g_kinds) std::sort(k.designs.begin(), k.designs.end(), [](const Design& a, const Design& b) { return a.name < b.name; });
    if (g_store.name.empty()) return;
    // a store's racks: its kinds in the order stores.txt has them; one with no list starts with what you'd look for first (Aline's opened on underwear)
    static const std::vector<std::string> first = {"T-Shirts & Tops", "Shirts", "Hoodies", "Jackets & Coats", "Pants", "Shorts", "Skirts", "Dresses", "Shoes", "Hats & Caps"};
    const std::vector<std::string>& order = g_store.kinds.empty() ? first : g_store.kinds;
    const auto rank = [&](const Kind& k) {
        for (size_t i = 0; i < order.size(); ++i) if (k.name.compare(0, order[i].size(), order[i]) == 0) return i;
        return order.size();
    };
    std::stable_sort(g_kinds.begin(), g_kinds.end(), [&](const Kind& a, const Kind& b) { return rank(a) < rank(b); });
}
bool goTo(uint32_t id) {
    if (id == kAny || id == kLook) { g_kind = g_design = g_look = 0; return !g_kinds.empty(); }
    for (size_t k = 0; k < g_kinds.size(); ++k)
        for (size_t d = 0; d < g_kinds[k].designs.size(); ++d)
            for (size_t l = 0; l < g_kinds[k].designs[d].looks.size(); ++l)
                if (g_kinds[k].designs[d].looks[l].id == id) { g_kind = int(k), g_design = int(d), g_look = int(l); return true; }
    return false;
}
// How each part of the body is framed: the height looked at, and how far the camera stands back.
void frameFor(const Piece* p, float* z, float* dist) {
    if (p && p->dist > 0) { *z = p->z, *dist = p->dist; return; }
    const std::string cat = p ? p->group : "";
    static const float kZ[] = {1.70f, 1.36f, 1.18f, 0.62f, 0.20f, 0.85f, 0.95f, 1.58f, 0.85f}, kD[] = {0.95f, 1.1f, 2.3f, 2.3f, 1.4f, 1.3f, 2.9f, 0.8f, 1.3f};
    const int part = std::clamp(phone::bodyPartOf(cat), 0, 8);
    *z = kZ[part], *dist = kD[part];
}
// How high the head really is, 1 for standing up: crouched, you stood 30 cm lower than the camera looked, and the text lay over
// your face (v1.22). The bone has one number in the older games and another in the newer; the one that's near you is used.
float headScale(const Ped& me, float ground) {
    const Vector3 c = game::coords(me);
    for (const int bone : {31086, 21030}) {
        const Vector3 h = PED::GET_PED_BONE_COORDS(me, bone, Vector3{});
        if (std::fabs(h.z - c.z) < 0.05f) continue;  // no such bone here: the native gives where you stand
        if (std::isfinite(h.z) && std::hypot(h.x - c.x, h.y - c.y) < 1.0f && h.z > ground + 0.5f && h.z < ground + 2.2f)
            return std::clamp((h.z - ground) / 1.64f, 0.45f, 1.0f);
    }
    return 1.0f;
}
// The left hand, when this body has the bone.
bool handAt(const Ped& me, Vector3* at) {
    const Vector3 c = game::coords(me), h = PED::GET_PED_BONE_COORDS(me, 36029, Vector3{});
    if (!std::isfinite(h.z) || std::hypot(h.x - c.x, h.y - c.y) > 1.2f || std::fabs(h.z - c.z) > 1.1f || std::hypot(h.x - c.x, h.y - c.y) < 0.03f) return false;
    *at = h;
    return true;
}
void turnTo(const Ped& me, float hd) { ENTITY::SET_ENTITY_HEADING(me, hd), g_facing = hd; }

bool enter() {
    const Ped me = game::me();
    const uint32_t want = g_want;
    g_want = 0;
    const char who = playing();
    if (!who || !(me == game::basePed())) { util::notify("The fitting room is for Jason and Lucia"); return false; }
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) { util::notify("Get out of the car first to try clothes on"); return false; }
    if (story::on()) { util::notify("Not during a mission"); return false; }
    if (g_leaving) { util::notify("One moment: you're still changing"); return false; }
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) { util::notify("Lose the police first"); return false; }
    if (homes::busyHere()) { util::notify("Finish what you're doing with the furniture first"); return false; }
    if (ENTITY::IS_ENTITY_DEAD(me) || ENTITY::IS_ENTITY_IN_WATER(me) || PED::IS_PED_FALLING(me)) return false;
    g_was.clear();
    if (!metaped::worn(me, &g_was) || g_was.empty()) { util::notify("Your clothes couldn't be read just now: try again in a moment"); return false; }
    build(who);
    if (!goTo(want)) {
        if (want == kLook) util::notify("None of that look is %s's", who == 'M' ? "Jason" : "Lucia");
        else if (want == kAny) util::notify("%s has nothing for %s", g_store.name.c_str(), who == 'M' ? "Jason" : "Lucia");
        else util::notify("That piece isn't %s's", who == 'M' ? "Jason" : "Lucia");
        return false;
    }
    homes::getUpNow();
    g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
    if (g_cam < 0) {  // seen once in a clothes store (25 Dec), and fine again soon after: asked for again for a few seconds
        const double now = util::now();
        if (!g_camSince) g_camSince = now, util::log("fitting: the game has no camera for us just now: trying again");
        if (now - g_camSince < 4.0) { g_want = want, g_camNext = now + 0.25; return false; }
        g_camSince = 0;
        util::notify("The game has no camera free for the fitting room: try again in a moment");
        return false;
    }
    if (g_camSince) util::log("fitting: camera given after %.1f s", util::now() - g_camSince), g_camSince = 0;
    util::log("fitting: camera %08X", unsigned(g_cam));
    // Which way to face: the way with the most room in front (a wall there would hide you), the way you look first.
    const Vector3 c = game::coords(me);
    // Looked along at the chest and at the knees: over a store's counter there's room for the face and none for the shoes.
    float best = -1.f, hd = game::heading(me);
    for (int i = 0; i < 16; ++i) {
        const float a = game::heading(me) + float((i + 1) / 2) * (i % 2 ? 1.f : -1.f) * 0.3927f;
        float clear = 0;
        for (const float up : {0.35f, -0.45f})
            for (float r = 0.6f; r <= 3.4f; r += 0.4f) {
                const Vector3 to = game::vec(c.x - std::sin(a) * r, c.y + std::cos(a) * r, c.z + up);
                if (!homes::sightClear(game::vec(c.x, c.y, c.z + up), to)) break;
                clear += 0.2f;  // (3.2 in all)
            }
        if (clear > best + 0.3f) best = clear, hd = a;
        if (best >= 3.1f) break;
    }
    g_ped = me, g_health = ENTITY::GET_ENTITY_HEALTH(me);
    note(true);
    turnTo(me, hd);
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 500, TRUE, FALSE, 0);
    const Piece* p = chosen();
    frameFor(p, &g_z, &g_dist), g_light.clear();
    g_yaw = 0.25f, g_haveGp = false, g_confirm = false, g_presses.clear(), g_bought.clear(), g_shown = 0, g_asked = 0, g_msg.clear(), g_faced = 0;
    g_on = true, g_from = game::coords(me);
    own::hold(true);  // the keeper of the packs' pieces: nothing in here counts as put on
    own::beforeTrying();
    g_applyAt = util::now() + 0.1;
    util::log("fitting: open for %s (%zu kinds, %.1f m clear in front)", who == 'M' ? "Jason" : "Lucia", g_kinds.size(), best);
    return true;
}
void leave(const char* why) {
    if (!g_on) return;
    g_on = false, g_leftAt = util::now();
    if (g_cam >= 0) CAM::SET_CAM_ACTIVE(g_cam, FALSE), CAM::DESTROY_CAM(g_cam, FALSE);
    g_cam = -1;
    CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 400, TRUE, FALSE, 0);
    const Ped who = g_ped;
    if (game::exists(who)) ENTITY::FREEZE_ENTITY_POSITION(who, FALSE);
    note(false);
    util::log("fitting: closed (%s), %zu bought", why, g_bought.size());
    // however the job ends, the mod looks after your clothes again
    g_leaving = true;
    const std::shared_ptr<void> held(nullptr, [](void*) { g_shown = 0, g_leaving = false, own::hold(false); });
    jobs::post("Your own clothes", [set = g_set.ids, over = g_over, who, held] {
        const Ped now = game::me();
        // (read here: a purchase that was still going through when you left is done by now, or it failed and nothing is yours)
        const bool look = std::count(g_bought.begin(), g_bought.end(), kLook) > 0;
        std::vector<uint32_t> keep, mine;
        for (uint32_t id : g_bought) if (id != kLook && !(look && std::count(set.begin(), set.end(), id))) keep.push_back(id);
        // (the list of what's yours stands still while you're in the fitting room: what you bought in here counts too)
        if (look) for (uint32_t id : set) if (owns(id) || std::count(g_bought.begin(), g_bought.end(), id)) mine.push_back(id);
        if (!(now == who) || !game::exists(now)) {  // someone else now: the game dresses the one you left when you're back
            return util::log("fitting: you're someone else now: nobody is dressed");
        }
        if (ENTITY::IS_ENTITY_DEAD(now)) return util::log("fitting: you died in there: the game dresses you");  // (what you bought is in the wardrobe)
        // the look you bought is on you, all of it yours and nothing plain with it: it stays on just as it is
        std::vector<uint32_t> all = keep;  // what may end up on you, underwear too
        all.insert(all.end(), mine.begin(), mine.end());
        wardrobe::Modest modest(now, all, idsOf(g_was));  // covered as you were when you came in
        std::vector<metaped::Worn> is;
        if (look && g_shown == kLook && !mine.empty() && mine.size() == set.size() && metaped::worn(now, &is) &&
            std::all_of(set.begin(), set.end(), [&](uint32_t id) { return has(is, id); }) &&
            [&] { for (uint32_t x : plainFor(3)) if (has(is, x) && !has(g_was, x) && !std::count(set.begin(), set.end(), x)) return false; return true; }()) {
            util::log("fitting: the look stays on (%zu pieces)", set.size());
            g_shown = 0;
            keepLook(now, set, g_was, over);
        } else {
            const bool back = ownClothesBack(now);
            util::log("fitting: your own clothes %s", back ? "are back on" : "didn't all go back on: dressed from the wardrobe");
            if (!back) wardrobe::dressFromWardrobe(true);
            g_shown = 0;
            if (!mine.empty()) dressFor(now, mine, over);
        }
        modest.settle();
        own::afterTrying();
        for (uint32_t id : keep) own::tellCreator(id), own::isOwn(id) ? own::wear(id) : (own::chose(id), wardrobe::wearItem(game::me(), id));
        std::vector<uint32_t> store;
        for (uint32_t id : keep) if (!own::isOwn(id)) store.push_back(id);
        if (!store.empty()) jobs::post("Your own clothes", [store, was = g_was, who, held] { if (game::me() == who) own::stays(store, was, {}); });
    });
}
void press(int vk) {
    const bool left = vk == VK_LEFT || vk == VK_GAMEPAD_DPAD_LEFT, right = vk == VK_RIGHT || vk == VK_GAMEPAD_DPAD_RIGHT;
    const bool up = vk == VK_UP || vk == VK_GAMEPAD_DPAD_UP, down = vk == VK_DOWN || vk == VK_GAMEPAD_DPAD_DOWN;
    const Kind& k = g_kinds[size_t(g_kind)];
    auto moved = [] { g_confirm = false, g_applyAt = util::now() + 0.25; };  // on you when you stop on it
    if (left || right) {
        const int n = int(k.designs.size());
        g_design = (g_design + (right ? 1 : -1) + n) % n, g_look = 0;
        return moved();
    }
    if (up || down) {
        const int n = int(g_kinds.size());
        g_kind = (g_kind + (down ? 1 : -1) + n) % n, g_design = 0, g_look = 0;
        return moved();
    }
    if (vk == 'V' || vk == VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON) {
        const int n = int(k.designs[size_t(g_design)].looks.size());
        if (n < 2) return say("It comes in one color");
        g_look = (g_look + 1) % n;
        return moved();
    }
    const Piece* p = chosen();
    if ((vk == VK_RETURN || vk == VK_GAMEPAD_A) && p) {
        if (haveIt(*p)) {  // yours: it stays on when you leave
            for (uint32_t id : p->set) if (!std::count(g_bought.begin(), g_bought.end(), id)) g_bought.push_back(id);
            if (!std::count(g_bought.begin(), g_bought.end(), p->id)) g_bought.push_back(p->id);
            return say(p->name + " stays on when you leave");
        }
        if (g_shown != p->id || g_asked != p->id || g_jobs) return say(g_wont == p->id ? "That one won't go on you here" : "One moment: it's going on");
        const std::string no = homes::cantAfford(costs(*p));
        if (!no.empty()) return say(no);
        if (paying()) return say("One moment: the last one is being paid for");
        if (!g_confirm) { g_confirm = true, g_confirmAt = util::now(); return; }
        if (util::now() - g_confirmAt < 0.3) return;
        g_confirm = false;
        if (!p->set.empty()) buyAll(p->set);  // (its pieces, and the look itself, are added when they're paid for)
        else buy(p->id);
        return say("Buying " + p->name);
    }
    if (vk == VK_BACK || vk == VK_ESCAPE || vk == 'R' || vk == VK_GAMEPAD_B) {
        if (g_confirm) { g_confirm = false; return; }
        return leave("you left");
    }
}
void draw() {
    const Piece* p = chosen();
    if (!p) return;
    const Kind& k = g_kinds[size_t(g_kind)];
    const Design& d = k.designs[size_t(g_design)];
    const bool yours = haveIt(*p);
    const int price = costs(*p);
    drawRect(0.27f, 0.735f, 0.46f, 0.112f, 0x000000B4);
    lang::text(util::fmt("%s%s      %d / %d", g_store.name.empty() ? "" : (g_store.name + ":  ").c_str(), k.name.c_str(), g_design + 1, int(k.designs.size())).c_str(), 0.5f, 0.742f, 0.015f, 0xFFFFFFB0, 1);
    lang::text(d.name.c_str(), 0.5f, 0.763f, 0.024f, 0xFFFFFFFF, 1);
    const std::string colour = p->colour.empty() ? std::string() : p->colour + (d.looks.size() > 1 ? util::fmt("  (%d of %d)", g_look + 1, int(d.looks.size())) : std::string()) + "      ";
    lang::text((colour + (yours ? "Yours" : homes::moneyText(price))).c_str(), 0.5f, 0.795f, 0.018f, yours ? 0x9CC8F2FF : 0x9CF29CFF, 1);
    const auto K = [](const char* pad, const char* kb) { return homes::keyFor(pad, kb); };
    const std::string line = g_confirm ? K("A", "Enter") + ": buy it for " + homes::moneyText(price) + "      " + K("B", "R") + ": no"
                                       : K("A", "Enter") + (yours ? ": keep it on" : ": buy") + "      " + K("D-pad", "Arrows") + ": next piece, next kind      " +
                                             (d.looks.size() > 1 ? K("R3", "V") + ": color      " : "") + K("Right stick", "Mouse") + ": turn      " + K("B", "R") + ": leave";
    lang::text(line.c_str(), 0.5f, 0.824f, 0.015f, g_confirm ? 0xFFE08CFF : 0xFFFFFFD0, 1);
    if (!g_msg.empty() && util::now() - g_msgAt < 3.0) bar::line(g_msg, 0.08f, 0.018f, 0.04f, 0.40f);
}
}  // namespace

bool on() { return g_on; }
uint32_t trying() { return g_on ? g_asked.load() : 0u; }
std::string ask(uint32_t id) {
    if (g_on) return "You're in the fitting room already";
    g_want = id, g_wantAt = util::now(), g_store = {}, g_set = {}, g_camSince = g_camNext = 0;
    return "Put the phone away to try it on";
}
std::string look(const std::string& name, const std::vector<uint32_t>& ids) {
    if (g_on) return "You're in the fitting room already";
    if (ids.empty()) return "There's nothing in that look";
    g_set = {name, wardrobe::together(ids)}, g_store = {}, g_want = kLook, g_wantAt = util::now(), g_camSince = g_camNext = 0;
    return "Put the phone away to try it on";
}
void putOn(const std::vector<uint32_t>& ids) {  // the phone's Put It All On
    std::vector<metaped::Worn> is;
    const char who = playing();
    if (!who || !metaped::worn(game::me(), &is)) return;
    const std::vector<uint32_t> set = wardrobe::together(ids);
    jobs::post("Changing", [set, over = overLook(who, set, is), who] {
        const Ped me = game::me();
        if (playing() != who || !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return;
        own::hold(true);
        const std::shared_ptr<void> held(nullptr, [](void*) { own::hold(false); });
        wardrobe::Modest modest(me, set);
        dressFor(me, set, over);
        modest.settle();
    });
}
void drop() { g_want = 0, g_camSince = g_camNext = 0; }
void atStore(const std::string& name, const std::vector<std::string>& kinds, int street) {
    if (g_on || g_want) return;
    g_set = {}, g_store = {name, kinds, street, game::coords(game::me())}, g_want = kAny, g_wantAt = util::now(), g_camSince = g_camNext = 0;
}
void bought(uint32_t id) {  // clothes.cpp: paid for and filed
    if (!taking()) return;
    g_bought.push_back(id);
    say("It's yours, and it stays on");
}
void lookBought() { if (taking()) g_bought.push_back(kLook); }
bool taking() { return g_on || g_leaving; }
bool key(DWORD k, BOOL wasDown, BOOL isUp) {
    const bool was = k < 256 ? g_down[k] : wasDown != FALSE;
    if (k < 256) g_down[k] = !isUp;
    if (!g_on) return false;
    if (!isUp && !was) g_presses.push_back(int(k));
    return true;
}
// The part has faulted: the camera and you are given back; what you wear is seen to by the job.
void letGo() { leave("a fault"); }
// Every frame; true: the fitting room has the screen.
bool g_watch = false;  // tests: every moment one of the halves is bare goes into the log
void watchBare(double now) {
    static int was = 3;
    static double since = 0;
    const Ped me = game::me();
    if (!game::exists(me) || CAM::IS_SCREEN_FADED_OUT()) return;
    const int c = wardrobe::coveredNow(me);
    static int seen = 0;  // frames in which that could be seen
    const int now1 = c != 3 && ENTITY::IS_ENTITY_VISIBLE(me) ? 1 : 0;
    if (c == was) { seen += now1; return; }
    if (was != 3) util::log("fitting: watch: %s bare for %.2f s, %d frames of it in sight", was == 0 ? "both" : was == 1 ? "legs" : "top", now - since, seen);
    was = c, since = now, seen = now1;
}
bool frame(double now) {
    wardrobe::modestFrame();
    if (g_watch) watchBare(now);
    static bool first = true;
    if (first) first = false, leftOver();
    if (!g_on && now - g_leftAt < 0.5) blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV), keys::blockAll();  // the key that left isn't the game's too
    if (g_want && !g_on) {
        if (now - g_wantAt > 60.0) { g_want = 0; return false; }
        if (!g_store.name.empty() && game::dist(game::coords(game::me()), g_store.at) > 3.f) { drop(); return false; }  // you walked away from the racks
        if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE)) {
            bar::line("Put the phone away (" + homes::keyFor("B", "R") + ") to try it on", 0.08f, 0.018f, 0.04f, 0.40f);
            return false;
        }
        if (own::holding() || wardrobe::changing() || (jobs::busy() && now - g_wantAt < 20.0)) return false;  // clothes may still be going on: what you came in with is read once they are
        if (now < g_camNext) return false;
        if (!enter()) return false;
        g_last = now;
    }
    if (!g_on) return false;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) { leave("the game took over"); return false; }
    if (!(me == g_ped)) { leave("you're someone else now"); return false; }
    if (game::dist(game::coords(me), g_from) > 3.f) { leave("you're somewhere else"); return false; }
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || story::on()) { leave("a mission or a car"); return false; }
    const int health = ENTITY::GET_ENTITY_HEALTH(me);
    if (health < g_health || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) { leave("trouble"); return false; }
    g_health = health;
    g_last = now;
    blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    keys::blockAll();
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    const bool menus = homes::otherMenusUp();
    const Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const bool deg = game::rotUnitsKnown() ? game::rotIsDegrees() : (std::fabs(gr.x) > 3.2f || std::fabs(gr.z) > 6.4f);
    const float k = deg ? 0.01745329f : 1.f;
    if (g_haveGp && !menus) {
        float dy = (gr.z - g_lastGp.z) * k;
        while (dy > 3.14159265f) dy -= 6.2831853f;
        while (dy < -3.14159265f) dy += 6.2831853f;
        g_yaw += dy;
    }
    g_lastGp = gr, g_haveGp = true;
    if (!menus) {
        std::vector<int> ps;
        ps.swap(g_presses);
        for (int vk : ps) if (g_on) press(vk);
        if (!g_on) return true;
    } else g_presses.clear();
    if (g_confirm && now - g_confirmAt > 6.0) g_confirm = false;
    if (g_applyAt > 0 && now >= g_applyAt && !g_jobs) apply();
    // the camera eases to the part of the body the piece is for, and comes nearer when something stands behind it
    const Piece* p = chosen();
    float z = g_z, dist = g_dist;
    frameFor(p, &z, &dist);
    // a tattoo is looked at from its own side, the rest from the front again
    static bool turned = false;
    if (p && p->id != g_faced) {
        g_faced = p->id;
        if (p->dist > 0) g_yaw = p->yaw, turned = true;
        else if (p->group == "Nails") g_yaw = 1.2f, turned = true;  // the back of the left hand
        else if (turned) g_yaw = 0.25f, turned = false;
    }
    const Vector3 c = game::coords(me);
    // Nails: the camera follows the left hand, wherever it hangs (it looked at your knees).
    static Vector3 side{};
    Vector3 aside{};
    Vector3 hand{};
    if (p && p->group == "Nails" && handAt(me, &hand)) z = hand.z - c.z + 0.95f, dist = 0.42f, aside = game::vec(hand.x - c.x, hand.y - c.y, 0.f);
    side.x += (aside.x - side.x) * 0.10f, side.y += (aside.y - side.y) * 0.10f;
    g_z += (z - g_z) * 0.10f, g_dist += (dist - g_dist) * 0.10f;
    const float ground = c.z - 1.0f, a = g_facing + g_yaw;
    static float tall = 1.0f;
    tall += ((hand.z != 0 ? 1.0f : headScale(me, ground)) - tall) * 0.10f;  // (a hand's height is measured)
    const Vector3 at = game::vec(c.x + side.x, c.y + side.y, ground + g_z * tall);
    float r = g_dist;
    // Something low in the way (a table, a counter): from higher up, over it.
    static float up = 0.12f;
    static double upAt = 0;
    static float upWant = 0.12f;
    const auto room = [&](float lift, float step) {
        float q = g_dist;
        while (q > std::min(0.6f, g_dist) && !homes::sightClear(at, game::vec(at.x - std::sin(a) * (q + 0.15f), at.y + std::cos(a) * (q + 0.15f), at.z + lift * q))) q -= step;
        return q;
    };
    if (now - upAt > 0.4) {
        upAt = now, upWant = 0.12f;
        float most = room(0.12f, 0.3f);
        for (const float lift : {0.5f, 0.9f}) {
            if (most >= std::min(1.3f, g_dist * 0.75f)) break;
            const float q = room(lift, 0.3f);
            if (q > most + 0.25f) most = q, upWant = lift;
        }
    }
    up += (upWant - up) * 0.12f;
    const Vector3 dir = game::vec(-std::sin(a), std::cos(a), up);
    r = room(up, 0.15f);
    const Vector3 from = game::vec(at.x + dir.x * r, at.y + dir.y * r, at.z + dir.z * r);
    CAM::SET_CAM_COORD(g_cam, from, FALSE);
    CAM::POINT_CAM_AT_COORD(g_cam, game::vec(at.x, at.y, at.z - g_dist * 0.10f));
    // no room to stand back that far: a wider picture shows as much of you (in a trailer half of a dress was cut off)
    static float fov = 45.f;
    const float wide = r < g_dist ? std::clamp(2.f * std::atan(0.4142f * g_dist / r) * 57.2958f, 45.f, 80.f) : 45.f;
    fov += (wide - fov) * 0.15f;
    CAM::SET_CAM_FOV(g_cam, fov);
    draw();
    return true;
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "try") return ask(uint32_t(strtoul(arg.c_str(), nullptr, 16)));
    if (sub == "cams") {  // which script cameras there are now (the game's own too)
        std::string s;
        int n = 0;
        for (int h = 0; h < 0x40000; ++h) if (CAM::DOES_CAM_EXIST(h)) { if (++n <= 60) s += util::fmt(" %X", h); }
        return util::fmt("%d cameras:", n) + s;
    }
    if (sub == "leave") { leave("lab"); return "leaving"; }
    if (sub == "pick") {  // pick ID: to that piece in the open room, as the arrow keys would
        const uint32_t id = uint32_t(strtoul(arg.c_str(), nullptr, 16));
        for (int k = 0; g_on && k < int(g_kinds.size()); ++k)
            for (int d = 0; d < int(g_kinds[size_t(k)].designs.size()); ++d)
                for (int l = 0; l < int(g_kinds[size_t(k)].designs[size_t(d)].looks.size()); ++l)
                    if (g_kinds[size_t(k)].designs[size_t(d)].looks[size_t(l)].id == id) return g_kind = k, g_design = d, g_look = l, g_confirm = false, g_applyAt = util::now() + 0.25, "picked";
        return g_on ? "not in here" : "the room isn't open";
    }
    if (sub == "bones") {  // where these bones are, above the ground
        const Ped me = game::me();
        const Vector3 c = game::coords(me);
        std::string s;
        for (const std::string& w : util::split(arg.empty() ? "31086 21030 12844 39317 0" : arg, ' ')) {
            const Vector3 h = PED::GET_PED_BONE_COORDS(me, atoi(w.c_str()), Vector3{});
            s += util::fmt("%s: %.2f %.2f %.2f; ", w.c_str(), h.x - c.x, h.y - c.y, h.z - c.z + 1.0f);
        }
        return s + util::fmt("scale %.2f", headScale(me, c.z - 1.0f));
    }
    if (sub == "cats") {  // what fills each place of the body, clothing only
        std::vector<metaped::Worn> is;
        metaped::worn(game::me(), &is);
        std::string s;
        for (const metaped::Worn& p : is) if (metaped::covers(p.cat) || metaped::listable(p.cat)) s += util::fmt("%s=%08X/%llX%s ", metaped::list({p.cat}).c_str(), p.item, (unsigned long long)(p.def & 0xFFFFFFFF), p.item && own::isOwn(p.item) ? "*" : "");
        return s;
    }
    if (sub == "watch") { g_watch = arg != "off"; return g_watch ? "watching" : "not watching"; }
    if (sub == "covered") {
        const int c = wardrobe::coveredNow(game::me());
        return util::fmt("top %s, legs %s", c & 1 ? "yes" : "no", c & 2 ? "yes" : "no");
    }
    if (sub == "worn") {
        std::vector<metaped::Worn> is;
        metaped::worn(game::me(), &is);
        std::string s;
        for (const metaped::Worn& p : is) s += util::fmt("%s%08X", s.empty() ? "" : " ", p.item);
        return util::fmt("%zu on: %s", is.size(), s.c_str());
    }
    const Piece* p = chosen();
    return util::fmt("%s, shown %08X, %s", g_on ? "on" : "off", g_shown.load(), p ? p->name.c_str() : "-");
}
}  // namespace fitting
