// Kerosene - Homes: buy a house, trailer, mansion or houseboat, go inside, sleep, keep cash in its safe, fix it up and furnish it.
//
// Where the homes come from (character-creator\homes\make_data.py -> Kerosene\homes.txt): every interior the game places in the
// world has a map file with its position and turn; the shared layouts list each room's box. Only homes with a finished inside that no
// story mission, side activity or random event uses are listed (GAME-INTERNALS.md 5.2, homes-and-missions.tsv): 128 of them.
// Going in is a teleport to the middle of the biggest room (the game's own doors stay as they are). The game's save knows nothing of
// this: what you own is in Kerosene\homes.ini, the furniture in Kerosene\homes-furniture.txt.
//
// Optional on top (the user asked for it, 2026-12-14): a home bought as a fixer-upper needs repairs, done room by room with the game's
// own work animations (hammering, drilling, mopping, sweeping, cleaning windows); furniture from the game's own furniture models, moved
// by picking it up and carrying it. Your partner (the other lead) can come home and help.
#include "ownclothes.h"
#include "fitting.h"
#include "kerosene.h"
#include "parts.h"
#include "built.h"
#include "livein.h"
#include "story.h"
#include "layouts.h"
#include "doors.h"
// bank.cpp: the link to Leonida Account
namespace bank { bool send(const char* name, const std::string& json); bool linked(); int64_t balance(); int64_t take(int64_t, const std::string&, std::string*); bool add(int64_t, const std::string&); void tell(const std::string& from, const std::string& plain, const std::string& text, bool first); }
#include "keys.h"
#include "labels.h"
#include "bar.h"
#include <cmath>
#include <algorithm>
#include <map>
#include <functional>
#include <set>
#include <atomic>
extern HMODULE g_module;  // main.cpp

namespace garages { bool frame(double now); void use(bool tap, bool hold); void homeSold(const std::string& homeId); std::string mapMarks(); std::string yoursWithin(const Vector3& p, float r); }  // garages.cpp: at your garage's door

namespace economy {  // economy.cpp: prices that move, bills, tenants, loans
bool freshOn();
int mode(); void setMode(int m); int dateNumber(); bool tenantsOn(); bool loansOn(); int billsPercent(); int chance(int n);
int64_t priceNow(const std::string& district, int64_t base); int homePrices(); int homeSale(); std::string marketText(const std::string& district);
int64_t downPayment(int64_t price); int loanDays(const std::string& kind); int64_t loanDaily(const std::string& kind, int64_t price);
std::string cantBorrow(int64_t price); void borrow(const std::string& kind, const std::string& id, const std::string& name, int64_t price);
int64_t owes(const std::string& kind, const std::string& id); void closeLoan(const std::string& kind, const std::string& id);
void noteFlip(const std::string& id); bool justFlipped(const std::string& id);
}
namespace phone { void touch(); }
namespace phone { bool tripWaiting(); }  // phone.cpp: Look Inside / Go There waiting for the phone to be put away

namespace pets { struct PetSpot { Vector3 at; Entity e; int index; std::string label, tap, hold; }; std::vector<PetSpot> spots(); void useSpot(int index, bool hold); bool isPet(const Entity& e); }  // pets.cpp
namespace doors { bool stuckDoor(const Vector3& me, Vector3* at); void tick(double now); bool bizDoorSpot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold, int* place); void toggleBiz(int place); }
namespace biz { void shiftToggle(int i); bool deliverySpot(const Vector3& me, Vector3* at, std::string* label, std::string* tap); void deliver(); }  // businesses.cpp: delivery shifts
namespace biz { bool atYourPlace(const Vector3& p); bool ownedNear(const Vector3& p, float r); std::string mapMarks(); }
namespace vehicles { int kindOf(uint64_t key); bool spotOrRoad(uint64_t key, Vector3* pos, float* heading); }  // vehspot.cpp: 0 road, 1 boat, 2 helicopter, 3 plane
namespace homes { bool ownedNear(const Vector3& p, float r); std::string cantAfford(int64_t price); }  // below
namespace needs { bool on(); void set(bool to); std::string tag(const std::string& kind); std::string line(); std::string used(const std::string& kind, bool held); std::string slept(int hours, bool night); }  // needs.cpp
namespace party { bool isGuest(const Entity& e); std::string start(const std::string& id, const std::string& label); std::string stop(); std::string hereId(); std::string endingId(); }  // party.cpp: house parties
namespace biz { int64_t held(); void hold(int64_t amount); int64_t takeHeld(int64_t most); }  // businesses.cpp: your savings, what BuckMe had no room for
namespace homes {
void boatNow(int i);  // the houseboat, where the story has it by now (below Rearrange House)
std::string notThere(int i);
bool noRooms(int i);  // the home's rooms aren't in the world at this point in the story
// the keys the prompts name, for the device in use (v1.16, defined by onKey)
bool padInUse();
std::string padNames(const std::string& xbox);
std::string K(const char* pad, const char* keyboard);
std::string K(const char* pad, const std::string& keyboard);
std::string useKey();
namespace {
struct Room { float x, y, w, d; };
struct Home {
    std::string id, kind, label, district, region, design;
    Vector3 origin{};
    float turn = 0, lx = 0, ly = 0, lz = 0, area = 0;
    int rooms = 0;
    int64_t price = 0;
    bool mission = false;  // a story mission takes place here: not sold (kMissionPlaces)
    bool gas = false;      // the game's Fumigation House: its gas kills you in a minute or two. Not sold either (mission is set too)
    bool motel = false;    // a motel room (motels.txt): rented by the night, never owned; `price` is for one night
    Vector3 door{};        // motels: where you stand outside its door
    float doorHd = 0;      // ... and the heading into the room
    std::vector<Room> roomList;
    const FrontDoor* front = nullptr;  // the layout's real front door (layouts.h), when it's known
    int blip = 0;
    bool blipMine = false;  // the blip drawn is the owned kind
};
// A piece of furniture in one of your homes. stored: in the home's storage (bought, not placed yet, or put away), not in the
// world. house: one of the house's own things you moved or put away (its model is "0x<key>"; it can't be sold).
unsigned g_pieceNr = 0;
struct Piece { std::string home, model, label; uint64_t key = 0; Vector3 at{}; float heading = 0; Entity e; bool trying = false; double next = 0; int price = 0;
               bool stored = false, house = false, buying = false;
               int tint = 0;
               bool safe = false;  // the home's safe, a piece only while Rearrange House holds it (issue #16); never saved
               unsigned nr = ++g_pieceNr; };  // nr: this piece, wherever it is in the list  // tint: the model's colour variant (SET_OBJECT_TINT_INDEX), 0 = its own  // buying: Rearrange's Buy preview, not paid for yet (never saved)
struct Furn { std::string cat, model, label; int price; std::string kind, design; };  // kind: Armchairs; design: one piece in all its colours

std::vector<Home> g_homes;
std::vector<Furn> g_furn;
std::vector<std::string> g_furnCats;
struct FurnKind { std::string cat, kind; };
std::vector<FurnKind> g_furnKinds;  // the departments' kinds, in the list's order
std::vector<Piece> g_pieces;
util::Ini g_ini;
bool g_loaded = false, g_showForSale = false, g_fixers = true;
int g_phoneRE = -1;
int g_main = -1, g_home = -1, g_mine = -1, g_sale = -1, g_district = -1, g_repairs = -1, g_furniture = -1, g_shop = -1, g_shopCat = -1, g_safe = -1;
int g_cur = -1;             // the home the home page shows
std::string g_curDistrict;  // the district page's district
int g_curCat = 0;           // the furniture shop's category
int g_selPiece = -1;
int g_carrying = -1;        // a piece being carried
float g_ahead = 2.0f;
int g_safeAmount = 2;
const std::vector<std::string> kSafeAmounts = {"$100", "$500", "$1,000", "$5,000", "$10,000", "All"};
const int64_t kSafeValues[] = {100, 500, 1000, 5000, 10000, -1};
double g_next = 0, g_forSaleShownAt = 0;
int g_partnerJob = 0;
bool g_partnerHome = false;  // the partner was brought home: kept visible until you leave

std::wstring homesTxt() { return util::dataDir() + L"homes.txt"; }
std::wstring iniPath() { return util::dataDir() + L"homes.ini"; }
std::wstring furnPath() { return util::dataDir() + L"homes-furniture.txt"; }

std::string money(int64_t v) {
    std::string s = std::to_string(v < 0 ? -v : v), o;
    for (size_t i = 0; i < s.size(); ++i) { if (i && (s.size() - i) % 3 == 0) o += ','; o += s[i]; }
    return (v < 0 ? "-$" : "$") + o;
}
bool owned(const Home& h) { return g_ini.geti("own." + h.id, 0) == 1; }
// Renting out (2026-12-19, #9): tenants pay a day's rent at midnight with the businesses' income (businesses.cpp payday),
// about 1/150 of the price. While they live there you can't go in. Never a home a story mission uses.
bool rented(const Home& h) { return owned(h) && g_ini.geti("rent." + h.id, 0) == 1; }
// ---- motels (v1.21): a room by the night or the week, paid at its door. Never owned: `stay.<id>` is the minute your time is
// up (the game's date and clock), `stayn.<id>` the nights paid for, `staywarn.<id>` which of the front desk's texts went out.
int stayNow() {
    const int d = economy::dateNumber();
    return d < 0 ? -1 : d * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
}
int stayEnds(const Home& h) { return h.motel ? g_ini.geti("stay." + h.id, 0) : 0; }
bool staying(const Home& h) { return stayEnds(h) > 0; }
bool yours(const Home& h) { return owned(h) || staying(h); }  // yours to use now: a home you own, or a motel room you've paid for
bool forSale(const Home& h) { return !h.motel && !h.mission && !owned(h); }
int64_t stayPrice(const Home& h, int nights) { return h.price * (nights / 7 * 5 + nights % 7); }  // seven nights for the price of five
std::string stayText(const Home& h) {
    const int days = stayEnds(h) / 1440 - stayNow() / 1440;
    return days <= 0 ? "till 11:00 today" : days == 1 ? "till 11:00 tomorrow" : util::fmt("till 11:00, %d days from now", days);
}
const char* spawnLabel(int i);  // the home you wake up in (v1.18, below)
void toggleSpawn(int i);
int64_t priceOf(const Home& h) {  // what it costs today (v1.19), at the price setting (v1.21): a home of yours at the one it was bought at
    const int pct = g_ini.geti("own." + h.id, 0) == 1 ? std::clamp(g_ini.geti("scale." + h.id, 100), 10, 500) : economy::homePrices();
    const int64_t v = economy::priceNow(h.district, h.price);
    return pct == 100 ? v : std::max<int64_t>(1000, v * pct / 100 / 100 * 100);
}
int64_t fixerPriceOf(const Home& h) { return priceOf(h) * 60 / 100 / 100 * 100; }
// The rent (v1.19): 1% of today's price a day, and you choose to ask less or more: a low rent keeps tenants, a high one loses them.
// Relaxed keeps the old 1/150 of the price and tenants who never leave.
int askOf(const Home& h) { return std::clamp(g_ini.geti("ask." + h.id, 1), 0, 2); }
// A furnished home brings in more: 1% of what the furniture standing in it cost, up to 30% on top.
int64_t furnishedExtra(const Home& h) {
    if (economy::mode() == 0) return 0;
    int64_t v = 0;
    for (const Piece& p : g_pieces) if (p.home == h.id && !p.house && !p.buying && !p.stored) v += p.price;
    return std::min(v / 100, priceOf(h) / 100 * 30 / 100);
}
int64_t rentAt(const Home& h, int ask) {
    const int percent = ask == 0 ? 80 : ask == 2 ? 125 : 100;
    if (economy::mode() == 0) return std::max<int64_t>(100, (h.price / 150 * percent / 100 + 50) / 100 * 100);
    return std::max<int64_t>(50, ((priceOf(h) / 100 + furnishedExtra(h)) * percent / 100 + 5) / 10 * 10);
}
int64_t rentOf(const Home& h) { return rentAt(h, askOf(h)); }
int emptyDays(const Home& h) { return g_ini.geti("empty." + h.id, 0); }  // rented out, but between tenants
// Power, water and property tax for a home you keep yourself: 1/5000 of its price a day.
int64_t billsOf(const Home& h) { return std::max<int64_t>(50, h.price / 5000 / 10 * 10) * economy::billsPercent() / 100; }
bool fixer(const Home& h) { return g_ini.geti("fixer." + h.id, 0) == 1; }
int condition(const Home& h) { return fixer(h) ? g_ini.geti("cond." + h.id, 35) : 100; }
void saveIni() { g_ini.save(iniPath(), "Vice Living: your homes (Homes page). own.<id>=1, door.<id>=x,y,z,heading, fixer/cond/done: repairs, safe.<id>: cash in its safe"); }

// ---- geometry: a point of the home's layout (metres, the layout's own axes) in the world ----
// Which way a layout turns: always this way. It used to be worked out in the game, once for each home, and kept: asked while the house was
// still coming in it could be got wrong for good (2026-12-24, a fresh install: Mansion 3 turned the other way, half its living room "outside",
// its door and seats in the wrong places). All 128 homes had been learned as 1 by then in two long-used games, so 1 it is; a -1 kept in
// somebody's homes.ini isn't read any more.
int turnSign(const Home&) { return 1; }
Vector3 world(const Home& h, float x, float y, float z, int sign) {
    const float a = h.turn * float(sign ? sign : 1), c = std::cos(a), s = std::sin(a);
    return game::vec(h.origin.x + x * c - y * s, h.origin.y + x * s + y * c, h.origin.z + z);
}
Vector3 inside(const Home& h, int sign) { return world(h, h.lx, h.ly, h.lz + 0.05f, sign); }
float layoutHeading(const Home& h, float localHeading, int sign) { return localHeading + h.turn * float(sign ? sign : 1); }
// The way in (v1.21): just inside the layout's real front door, facing the rooms. Without one known: the living room's middle.
Vector3 entry(const Home& h, int sign, float* heading = nullptr) {
    const FrontDoor* f = h.front;
    if (heading) *heading = h.motel ? h.doorHd : layoutHeading(h, f ? std::atan2(f->ox, -f->oy) : 0.f, sign);
    return f ? world(h, f->x - f->ox * f->in, f->y - f->oy * f->in, h.lz + f->dz + 0.05f, sign) : inside(h, sign);
}
// A motel room's door itself, at the room's floor: 1.2 m on from where you stand outside it.
Vector3 motelDoor(const Home& h) { return game::vec(h.door.x - std::sin(h.doorHd) * 1.2f, h.door.y + std::cos(h.doorHd) * 1.2f, h.origin.z + h.lz); }
int resolveSign(const Home& h) { return turnSign(h); }
Vector3 centre(const Home& h) { return world(h, h.lx, h.ly, h.lz, turnSign(h)); }
bool insideHome(const Home& h, const Vector3& p) {
    const int s = turnSign(h);
    const float a = -h.turn * float(s), c = std::cos(a), sn = std::sin(a);
    const float dx = p.x - h.origin.x, dy = p.y - h.origin.y;
    const float x = dx * c - dy * sn, y = dx * sn + dy * c;
    const float floorZ = h.origin.z + h.lz;  // the living room's floor: some homes sit metres below their origin (Mansion 3: 4 m)
    if (p.z < floorZ - 1.5f || p.z > floorZ + (h.motel ? 3.0f : 9.0f)) return false;  // motel rooms: another room is right above
    for (const Room& r : h.roomList)
        if (std::fabs(x - r.x) <= r.w / 2 + 0.3f && std::fabs(y - r.y) <= r.d / 2 + 0.3f) return true;
    return false;
}
// Where the camera points. This game gives its angles in radians (the photo studio reads them back so); a value
// past a radian range can only be degrees.
Vector3 camDir() {
    const Vector3 r = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const bool deg = game::rotUnitsKnown() ? game::rotIsDegrees() : (std::fabs(r.z) > 6.3f || std::fabs(r.x) > 1.6f);
    const float k = deg ? 0.01745329252f : 1.0f, px = r.x * k, yz = r.z * k;
    return game::vec(-std::sin(yz) * std::cos(px), std::cos(yz) * std::cos(px), std::sin(px));
}
// On the house's plan, with a margin (its outer walls and roof), from just under the floor to well above it.
bool onFootprint(const Home& h, const Vector3& p, float margin) {
    const int s = turnSign(h);
    const float a = -h.turn * float(s), c = std::cos(a), sn = std::sin(a);
    const float dx = p.x - h.origin.x, dy = p.y - h.origin.y;
    const float x = dx * c - dy * sn, y = dx * sn + dy * c;
    const float floorZ = h.origin.z + h.lz;
    if (p.z < floorZ - 2.f || p.z > floorZ + 15.f) return false;
    for (const Room& r : h.roomList)
        if (std::fabs(x - r.x) <= r.w / 2 + margin && std::fabs(y - r.y) <= r.d / 2 + margin) return true;
    return false;
}
// Outside: in front of the layout's lowest edge, 4 m out (the ground found there). A front door set by you wins.
bool doorOf(const Home& h, Vector3* at, float* heading) {
    if (h.motel) {
        *at = h.door, *heading = h.doorHd;
        return true;
    }
    if (h.front) {  // out on the step of the real front door, your back to it
        const FrontDoor& f = *h.front;
        const int s = turnSign(h);
        *at = world(h, f.x + f.ox * 1.5f, f.y + f.oy * 1.5f, h.lz + f.dz + 1.0f, s);  // at body height: you step down from there
        *heading = layoutHeading(h, std::atan2(-f.ox, f.oy), s);
        return true;
    }
    const std::string d = g_ini.get("door." + h.id);
    if (!d.empty()) {
        float x, y, z, hd;
        if (sscanf(d.c_str(), "%f,%f,%f,%f", &x, &y, &z, &hd) == 4) { *at = game::vec(x, y, z); *heading = hd; return true; }
    }
    float miny = 0;
    for (const Room& r : h.roomList) miny = std::min(miny, r.y - r.d / 2);
    *at = world(h, h.lx, miny - 4.0f, 1.0f, turnSign(h));
    *heading = layoutHeading(h, 3.14159f, turnSign(h));
    return false;
}

// ---- probes: what's solid around a point (the house must be streamed in: you're inside or next to it) ----
bool rayHit(Vector3 a, Vector3 b, Vector3* at) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
    if (at) *at = game::vec(end[0], end[1], end[2]);
    return true;
}
// Glass along a-b (2026-12-19): the first thing hit when glass counts (options 4), nearer than anything hit when it doesn't
// (options 7, which rayHit and anyHit use: their probes go through windows). The distance from a, or a negative one.
// rayHit, and objects count too (furniture)
bool rayHit17(Vector3 a, Vector3 b, Vector3* at) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 17, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
    if (at) *at = game::vec(end[0], end[1], end[2]);
    return true;
}
float glassAlong(Vector3 a, Vector3 b) {
    auto probe = [&](int opts, Vector3* at) {
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 17, game::me(), opts);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
        *at = game::vec(end[0], end[1], end[2]);
        return true;
    };
    Vector3 g, w;
    if (!probe(4, &g)) return -1.f;
    const float dg = std::hypot(g.x - a.x, g.y - a.y);
    if (probe(7, &w) && std::hypot(w.x - a.x, w.y - a.y) < dg + 0.1f) return -1.f;  // the same thing either way: not glass
    return dg;
}
// Like rayHit, but objects count too (flags 17: the building and objects, not peds).
bool anyHit(Vector3 a, Vector3 b, Vector3* at) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 17, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
    if (at) *at = game::vec(end[0], end[1], end[2]);
    return true;
}
// How open a ground spot is (v1.11.1): of 12 level rays 5 m long at waist height, how many hit no building or object.
// A walled yard or a gap between a hedge and a palm scores low; a street or a lot scores 10 to 12.
int openness(const Vector3& g) {
    int n = 0;
    const Vector3 a0 = game::vec(g.x, g.y, g.z + 1.0f);
    for (int k = 0; k < 12; ++k) {
        const float a = float(k) * 0.5236f;
        n += !anyHit(a0, game::vec(g.x + std::sin(a) * 5.f, g.y + std::cos(a) * 5.f, g.z + 1.0f), nullptr);
    }
    return n;
}
// Water over this ground (the river or sea bed under it), the way Kerosene's teleport asks (teleport.cpp waterAt).
bool underWater(const Vector3& g) {
    static const bool have = game::nativeOk(0x5D9D3FC0230C96F5ull);
    if (!have) return false;
    for (float ref : {g.z + 3.f, std::max(g.z, 0.f) + 40.f}) {
        alignas(16) float w[4] = {};
        if (WATER::GET_WATER_HEIGHT_NO_WAVES(game::vec(g.x, g.y, ref), reinterpret_cast<Any>(w)) && std::isfinite(w[0]) && w[0] > g.z + 0.3f &&
            w[0] < g.z + 80.f)
            return true;
    }
    return false;
}
}  // namespace
// The most open flat ground on rings around `c` (worker fiber, the place streamed in): looked down on from above, only
// dry ground within zBand of the lowest found (not roofs or wall tops), flat for 1.5 m around, nothing overhead for 3 m.
// The most open wins; between two about as open (one ray apart), the nearer. skip(p) leaves a spot out (a house's rooms).
bool openSpotNear(const Vector3& c, const std::vector<float>& rings, float zBand, const std::function<bool(const Vector3&)>& skip,
                  Vector3* out, int* clearOut) {
    const float top = std::max(c.z, game::coords(game::me()).z) + 30.f;
    std::vector<std::pair<Vector3, float>> hits;
    for (float r : rings)
        for (int k = 0; k < (r < 0.5f ? 1 : 16); ++k) {
            const float a = float(k) * 0.3927f, x = c.x + std::sin(a) * r, y = c.y + std::cos(a) * r;
            Vector3 g;
            if (rayHit(game::vec(x, y, top), game::vec(x, y, top - 120.f), &g) && !underWater(g)) hits.push_back({g, r});
        }
    if (hits.empty()) return false;
    float low = 1e9f;
    for (const auto& h : hits) low = std::min(low, h.first.z);
    struct Cand { Vector3 g; float r; int clear; };
    std::vector<Cand> cands;
    for (const auto& h : hits) {
        const Vector3 g = h.first;
        if (g.z > low + zBand || (skip && skip(g))) continue;
        if (anyHit(game::vec(g.x, g.y, g.z + 0.3f), game::vec(g.x, g.y, g.z + 3.3f), nullptr)) continue;  // under a roof or a tree
        bool flat = true;
        for (int k = 0; k < 4 && flat; ++k) {
            const float a = float(k) * 1.5708f, x = g.x + std::sin(a) * 1.5f, y = g.y + std::cos(a) * 1.5f;
            Vector3 f;
            flat = rayHit(game::vec(x, y, g.z + 2.f), game::vec(x, y, g.z - 2.f), &f) && std::fabs(f.z - g.z) < 0.6f;
        }
        if (flat) cands.push_back({g, h.second, openness(g)});
    }
    if (cands.empty()) return false;
    int most = 0;
    for (const Cand& k : cands) most = std::max(most, k.clear);
    const Cand* best = nullptr;
    for (const Cand& k : cands)
        if (k.clear >= most - 1 && (!best || k.r < best->r)) best = &k;
    *out = best->g;
    if (clearOut) *clearOut = best->clear;
    return true;
}
void setBerth(Home& h, int k);  // the houseboat's berths, below Rearrange House
namespace {
// The floor under (x, y), looked for from `from` down 3 m.
bool floorAt(float x, float y, float from, float* z) {
    Vector3 hit;
    if (!rayHit(game::vec(x, y, from), game::vec(x, y, from - 3.f), &hit)) return false;
    *z = hit.z;
    return true;
}

// ---- room for a piece: would a model, set at `at` turned `hd`, cut into a wall or other furniture? ----
// GET_MODEL_DIMENSIONS (read into 32-byte buffers, as vehicles.cpp does); kept once it's plausible (the model is loaded).
struct Box { float x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; bool ok = false; };
Box modelBox(uint64_t key) {
    static std::map<uint64_t, Box> cache;
    const auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    Box b;
    b.x0 = mn[0], b.y0 = mn[1], b.z0 = mn[2], b.x1 = mx[0], b.y1 = mx[1], b.z1 = mx[2];
    const bool fin = std::isfinite(b.x0) && std::isfinite(b.y0) && std::isfinite(b.z0) && std::isfinite(b.x1) && std::isfinite(b.y1) && std::isfinite(b.z1);
    b.ok = fin && b.x1 > b.x0 && b.y1 > b.y0 && b.z1 >= b.z0 && b.x1 - b.x0 < 20.f && b.y1 - b.y0 < 20.f && b.z1 - b.z0 < 10.f;
    if (b.ok) cache[key] = b;
    return b;
}
// Something solid (the building, objects; not peds) on the line a-b, other than `ignore`. g_whyNoRoom: what (for `homes fit`).
std::string g_whyNoRoom;
bool solidOn(Vector3 a, Vector3 b, const Entity& ignore) {  // glass and see-through things count (options 4, not 7)
    // Hidden things (a house's own piece you moved stays where it stood, invisible) and the piece itself don't count: the line
    // goes on past them (a probe stops at its first hit and ignores one entity).
    Entity skip = ignore;
    for (int tries = 0; tries < 4; ++tries) {
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 17, skip, 4);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
        Entity e;
        e.a = ent[0], e.b = ent[1];
        const Vector3 at = game::vec(end[0], end[1], end[2]);
        if (game::exists(e) && (e == ignore || !ENTITY::IS_ENTITY_VISIBLE(e))) {
            const float len = game::dist(a, b), done = game::dist(a, at) + 0.01f;
            if (len <= done) return false;
            const float t = done / len;
            a = game::vec(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
            skip = e;
            continue;
        }
        const char* what = !game::exists(e) ? "the building" : e == game::me() ? "YOU" : ENTITY::IS_ENTITY_A_PED(e) ? "a ped" : ENTITY::IS_ENTITY_AN_OBJECT(e) ? "an object" : "an entity";
        g_whyNoRoom = util::fmt("%s %016llX at %.2f %.2f %.2f on %.2f %.2f %.2f -> %.2f %.2f %.2f", what, game::exists(e) ? (unsigned long long)game::modelOf(e) : 0ull,
                                at.x, at.y, at.z, a.x, a.y, a.z, b.x, b.y, b.z);
        return true;
    }
    return true;  // something keeps being in the way
}
// True: nothing cuts the piece's outline (its four sides and two diagonals, 4 cm in, low and at 60% of its height).
// Rugs (under 15 cm tall), things that hang flat on a wall (under 12 cm deep) and models of unknown size always fit.
bool roomFor(uint64_t key, Vector3 at, float hd, const Entity& ignore) {
    const Box b = modelBox(key);
    if (!b.ok) return true;
    const float ht = b.z1 - b.z0;
    if (ht < 0.15f || std::min(b.x1 - b.x0, b.y1 - b.y0) < 0.12f) return true;
    const float m = 0.04f, cs = std::cos(hd), sn = std::sin(hd);
    const float xs[2] = {b.x0 + m, b.x1 - m}, ys[2] = {b.y0 + m, b.y1 - m};
    for (const float z : {b.z0 + std::min(0.12f, ht * 0.3f), b.z0 + ht * 0.6f}) {
        auto w = [&](float x, float y) { return game::vec(at.x + x * cs - y * sn, at.y + x * sn + y * cs, at.z + z); };
        const Vector3 c[4] = {w(xs[0], ys[0]), w(xs[1], ys[0]), w(xs[1], ys[1]), w(xs[0], ys[1])};
        for (int k = 0; k < 4; ++k) if (solidOn(c[k], c[(k + 1) % 4], ignore)) return false;
        if (solidOn(c[0], c[2], ignore) || solidOn(c[1], c[3], ignore)) return false;
    }
    return true;
}
// ---- what goes on a wall though it isn't flat (wall lamps, shelves, trophies), and what hangs from the ceiling (v1.21) ----
bool wordIn(const std::string& m, std::initializer_list<const char*> ws) {
    for (const char* w : ws) if (m.find(w) != std::string::npos) return true;
    return false;
}
bool wallWord(const std::string& m) {
    if (wordIn(m, {"wall_fridge", "wallart", "light_sconce_picture_stand"})) return false;
    return wordIn(m, {"sconce", "_wall_", "sign_neon", "towel_rail", "towel_ring", "towel_hook", "trophy_deer", "trophy_fish", "trophy_alligator", "trophy_beaver", "guitar_bracket", "toiletroll_hold", "handrail",
                      "dartboard", "rack_hooks", "speaker_wall", "orn_horns", "shower_tap", "bath_tap"});
}
bool ceilingWord(const std::string& m) {
    return wordIn(m, {"light_chandelier", "light_flush", "light_semiflush", "light_pendant", "light_fan_", "fan_ceiling", "speaker_ceiling", "surfboard_ceiling", "light_ceiling", "hanging_decor", "lantern_hanging",
                      "hanging_lantern", "pooltable_light"});
}
const std::set<uint64_t>& modelsOf(bool (*word)(const std::string&)) {
    static std::map<const void*, std::set<uint64_t>> sets;
    static size_t from = 0;
    if (from != g_furn.size()) sets.clear(), from = g_furn.size();
    auto it = sets.find(reinterpret_cast<const void*>(word));
    if (it == sets.end()) {
        it = sets.emplace(reinterpret_cast<const void*>(word), std::set<uint64_t>{}).first;
        for (const Furn& f : g_furn) if (word(f.model)) it->second.insert(util::modelKey(f.model));
    }
    return it->second;
}
bool wallMount(uint64_t key) { return modelsOf(wallWord).count(key) > 0; }
bool ceilingMount(uint64_t key) { return modelsOf(ceilingWord).count(key) > 0; }
// How far a model's lowest point is under its origin: most stand on it, a surfboard or a ball has it in its middle
float baseLift(uint64_t key) {
    const Box b = modelBox(key);
    return b.ok && std::fabs(b.z0) > 0.08f ? -b.z0 : 0.f;
}
// ---- hanging on a wall (paintings, frames, mirrors): flat, upright things ----
// Flat and upright: under 12 cm deep, at least 15 cm tall and wide. *depthX: the thin side is the model's x (else its y).
bool flatUpright(uint64_t key, bool* depthX = nullptr) {
    const Box b = modelBox(key);
    if (!b.ok) return false;
    const float w = b.x1 - b.x0, l = b.y1 - b.y0, ht = b.z1 - b.z0;
    if (ht < 0.15f || std::min(w, l) > 0.12f || std::max(w, l) < 0.15f) {
        if (!wallMount(key)) return false;
        if (depthX) *depthX = false;  // the game's wall things have their back at +y
        return true;
    }
    if (depthX) *depthX = w < l;
    return true;
}
// Goes on a wall: a flat upright piece that's art or a mirror, or anything else flat at least 30 cm both ways (a flat TV,
// the house's own paintings); not a book or a little photo frame that stands on a shelf.
bool hangable(const Piece& p) {
    const Box b = modelBox(p.key);
    if (!flatUpright(p.key) || !b.ok) return false;
    if (wallMount(p.key)) return true;
    for (const Furn& f : g_furn)
        if (f.model == p.model) return f.cat == "Wall Art" || f.cat == "Art" || f.cat == "Mirrors" || (std::max(b.x1 - b.x0, b.y1 - b.y0) >= 0.3f && b.z1 - b.z0 >= 0.3f);
    return std::max(b.x1 - b.x0, b.y1 - b.y0) >= 0.3f && b.z1 - b.z0 >= 0.3f;
}
// One of ours: placed furniture is not wall to hang things on
bool ourPiece(const Entity& e) {
    for (const Piece& p : g_pieces) if (p.e == e && game::exists(p.e)) return true;
    return false;
}
// A wall straight along a-b (glass counts): where, and which way it faces (its normal, flat).
bool wallOn(Vector3 a, Vector3 b, const Entity& ignore, Vector3* at, Vector3* n) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 1, ignore, 4);
    alignas(16) uint64_t hit[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {}, nrm[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
    const float len = std::hypot(nrm[0], nrm[1]);
    if (std::fabs(nrm[2]) > 0.3f || len < 0.5f) return false;  // a floor, a ceiling or a slope: not a wall
    *at = game::vec(end[0], end[1], end[2]);
    *n = game::vec(nrm[0] / len, nrm[1] / len, 0.f);
    return true;
}
// Where a flat piece hangs with its middle at `at` on a wall facing `n`, back 1 cm off it. side +1: its front is the model's
// + axis (frames are made both ways: a tap of turn flips it). False: not a flat piece.
bool hangPose(uint64_t key, Vector3 at, Vector3 n, int side, Vector3* origin, float* hd) {
    bool dx = false;
    if (!flatUpright(key, &dx)) return false;
    const Box b = modelBox(key);
    const float s = side < 0 ? -1.f : 1.f;
    // the model's thin axis points out of the wall (s * n): heading from it
    const float h = dx ? std::atan2(s * n.y, s * n.x) : std::atan2(-s * n.x, s * n.y);
    const float cs = std::cos(h), sn = std::sin(h);
    const float d0 = dx ? b.x0 : b.y0, d1 = dx ? b.x1 : b.y1;
    const float back = std::min(s * d0, s * d1);           // the face nearest the wall, along n
    const float cw = dx ? (b.y0 + b.y1) / 2 : (b.x0 + b.x1) / 2;  // the middle across
    const float cz = (b.z0 + b.z1) / 2;
    const Vector3 across = dx ? game::vec(-sn, cs, 0.f) : game::vec(cs, sn, 0.f);  // the model's other horizontal axis
    *origin = game::vec(at.x + n.x * (0.01f - back) - across.x * cw, at.y + n.y * (0.01f - back) - across.y * cw, at.z - cz);
    *hd = h;
    return true;
}
// Room on the wall: the wall behind is solid and flat under all four corners (not glass, slats, a beam or an edge), and
// nothing else hangs or stands across the piece's face, 3 cm out from the wall. wallAt: the wall point it was hung from.
std::string g_wallWhy;
bool g_wallLog = false;  // the wall check's details in the log (the test command; Rearrange runs it every frame)
bool wallRoom(uint64_t key, Vector3 origin, float hd, const Entity& ignore, Vector3 n, Vector3 wallAt, float* proud = nullptr) {
    bool dx = false;
    if (!flatUpright(key, &dx)) return true;
    const Box b = modelBox(key);
    const float cs = std::cos(hd), sn = std::sin(hd);
    const Vector3 across = dx ? game::vec(-sn, cs, 0.f) : game::vec(cs, sn, 0.f);
    const float a0 = (dx ? b.y0 : b.x0) + 0.03f, a1 = (dx ? b.y1 : b.x1) - 0.03f;
    const float cd = dx ? (b.x0 + b.x1) / 2 : (b.y0 + b.y1) / 2;  // the middle of its depth
    const Vector3 depth = dx ? game::vec(cs, sn, 0.f) : game::vec(-sn, cs, 0.f);
    // the wall: probed straight in at each corner, glass not counted (option 7). The corners must all hit, square on, within
    // 3 cm of each other; *proud: how far the frontmost of them stands out from the plane the piece was posed on
    const float plane = wallAt.x * n.x + wallAt.y * n.y;
    int corner = 0;
    float lo = 1e9f, hi = -1e9f;
    for (const float a : {a0, a1})
        for (const float z : {b.z0 + 0.03f, b.z1 - 0.03f}) {
            const Vector3 c = game::vec(origin.x + across.x * a + depth.x * cd, origin.y + across.y * a + depth.y * cd, origin.z + z);
            const float deep = std::max(0.f, (dx ? b.x1 - b.x0 : b.y1 - b.y0) / 2 - 0.06f);  // (a wall lamp's middle is further from the wall than a frame's)
            const Vector3 from = game::vec(c.x + n.x * 0.15f, c.y + n.y * 0.15f, c.z), to = game::vec(c.x - n.x * (0.25f + deep), c.y - n.y * (0.25f + deep), c.z);
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, 1, ignore, 7);
            alignas(16) uint64_t hit[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {}, nrm[4] = {};
            const bool got = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, nrm, ent, FALSE) == 2 && (hit[0] & 0xFF) && std::isfinite(end[2]);
            ++corner;
            if (!got) {
                const bool glass = solidOn(from, to, ignore);
                g_wallWhy = glass ? "that's glass" : "no wall behind it there (an edge or a gap)";
                if (g_wallLog) util::log("homes: wall check corner %d at %.2f %.2f %.2f, n %.2f %.2f: %s", corner, c.x, c.y, c.z, n.x, n.y, g_wallWhy.c_str());
                return false;
            }
            Entity he;
            he.a = ent[0], he.b = ent[1];
            if ((ent[0] || ent[1]) && ourPiece(he)) {  // another frame or mirror already there
                g_wallWhy = "something is in the way on the wall";
                if (g_wallLog) util::log("homes: wall check corner %d: one of your pieces is there", corner);
                return false;
            }
            const float off = end[0] * n.x + end[1] * n.y - plane, dot = nrm[0] * n.x + nrm[1] * n.y;
            if (dot < 0.9f) {
                g_wallWhy = "the wall isn't flat there";
                if (g_wallLog) util::log("homes: wall check corner %d: normal dot %.2f", corner, dot);
                return false;
            }
            lo = std::min(lo, off), hi = std::max(hi, off);
        }
    if (hi - lo > 0.03f) {
        g_wallWhy = "the wall isn't flat there";
        if (g_wallLog) util::log("homes: wall check: corners %.3f to %.3f off the plane", lo, hi);
        return false;
    }
    if (proud) *proud = hi;
    // the face: nothing across it, 3 cm out from the frontmost corner's plane
    for (const float z : {b.z0 + (b.z1 - b.z0) * 0.25f, b.z0 + (b.z1 - b.z0) * 0.75f}) {
        auto w = [&](float a) {
            const float out = 0.03f + hi;
            return game::vec(origin.x + across.x * a + depth.x * cd + n.x * out, origin.y + across.y * a + depth.y * cd + n.y * out, origin.z + z);
        };
        if (solidOn(w(a0), w(a1), ignore)) {
            g_wallWhy = "something is in the way on the wall";
            if (g_wallLog) util::log("homes: wall check face: %s", g_whyNoRoom.c_str());
            return false;
        }
    }
    g_wallWhy.clear();
    return true;
}
// A flat piece hung from wall point `at` (facing n): its pose set back on the wall's real plane under its four corners
// (the point aimed at may be a light switch or a trim), and room checked. False: it can't hang there (g_wallWhy says why).
bool hangFit(uint64_t key, Vector3 at, Vector3 n, int side, const Entity& ignore, Vector3* o, float* hd) {
    if (!hangPose(key, at, n, side, o, hd)) return false;
    float proud = 0;
    if (!wallRoom(key, *o, *hd, ignore, n, at, &proud)) return false;
    if (std::fabs(proud) < 0.005f) return true;
    at = game::vec(at.x + n.x * proud, at.y + n.y * proud, at.z);
    return hangPose(key, at, n, side, o, hd) && wallRoom(key, *o, *hd, ignore, n, at);
}
// hangFit, slid along the wall up to `reach` either way (every 10 cm, nearest first) to where it fits: beside a door or a
// switch. g_wallWhy keeps the reason the spot itself was refused.
bool hangSlide(uint64_t key, Vector3 at, Vector3 n, int side, const Entity& ignore, float reach, Vector3* o, float* hd) {
    // over 1.3 m tall (a floor mirror, a big canvas): it stands on the floor against the wall, 1 cm up
    const Box tb = modelBox(key);
    float fz = 0;
    if (tb.ok && tb.z1 - tb.z0 > 1.3f && floorAt(at.x + n.x * 0.25f, at.y + n.y * 0.25f, at.z, &fz)) at.z = fz + 0.01f + (tb.z1 - tb.z0) / 2;
    if (hangFit(key, at, n, side, ignore, o, hd)) return true;
    const std::string why = g_wallWhy;
    const Vector3 t = game::vec(-n.y, n.x, 0.f);  // along the wall
    for (float d = 0.1f; d <= reach + 0.001f; d += 0.1f)
        for (const float sg : {1.f, -1.f}) {
            const Vector3 a2 = game::vec(at.x + t.x * d * sg, at.y + t.y * d * sg, at.z);
            Vector3 w, wn;
            // the wall must be there along the slide too (the same plane, give or take 5 cm)
            if (!wallOn(game::vec(a2.x + n.x * 0.3f, a2.y + n.y * 0.3f, a2.z), game::vec(a2.x - n.x * 0.2f, a2.y - n.y * 0.2f, a2.z), ignore, &w, &wn)) continue;
            if (wn.x * n.x + wn.y * n.y < 0.95f || std::fabs((w.x - at.x) * n.x + (w.y - at.y) * n.y) > 0.05f) continue;
            if (hangFit(key, w, n, side, ignore, o, hd)) return true;
        }
    g_wallWhy = why;
    return false;
}

bool keepsWayClear(uint64_t key, Vector3 at, float hd, int self);  // below, with the spots
std::string g_noRoomWhy;  // why the last spot was refused, if it's a use spot it would cover ("" = no room)
// Indoors in home h: on its plan and under a roof (not out on a patio or in a courtyard).
bool indoors(const Home& h, const Vector3& p) {
    return insideHome(h, p) && rayHit(game::vec(p.x, p.y, p.z + 0.3f), game::vec(p.x, p.y, p.z + 12.f), nullptr);
}
// The nearest spot to *at (same height, within `reach`) with room for the piece, and indoors in `in` if given; false: none.
bool nearestRoom(uint64_t key, Vector3* at, float hd, const Entity& ignore, float reach, const Home* in = nullptr, int self = -1) {
    g_noRoomWhy.clear();
    auto fits = [&](const Vector3& c) { return (!in || indoors(*in, c)) && keepsWayClear(key, c, hd, self) && roomFor(key, c, hd, ignore); };
    if (fits(*at)) return true;
    for (float r = 0.15f; r <= reach + 0.001f; r += 0.15f)
        for (int k = 0; k < 8; ++k) {
            const float a = float(k) * 0.7853982f;
            const Vector3 c = game::vec(at->x + std::cos(a) * r, at->y + std::sin(a) * r, at->z);
            if (fits(c)) { *at = c; return true; }
        }
    return false;
}
// Flush to a wall (2026-12-16): a side of the piece within 25 cm of a wall and within 12 degrees of square to it turns square
// and moves 1 cm off it (the nearest such side). Only where it still has room; false: left as it was.
bool snapToWall(uint64_t key, Vector3* at, float* hd, const Entity& ignore) {
    const Box b = modelBox(key);
    if (!b.ok) return false;
    const float ht = b.z1 - b.z0, mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2, hx = (b.x1 - b.x0) / 2, hy = (b.y1 - b.y0) / 2;
    if (hx < 0.1f || hy < 0.1f) return false;  // a thin thing: hanging handles walls
    const float cs = std::cos(*hd), sn = std::sin(*hd);
    const Vector3 mid = game::vec(at->x + mx * cs - my * sn, at->y + mx * sn + my * cs, at->z + b.z0 + std::clamp(ht * 0.3f, 0.1f, 0.5f));
    float bestGap = 1e9f, bestHd = *hd;
    Vector3 bestMid{};
    const struct { float ux, uy, e; } sides[] = {{1, 0, hx}, {-1, 0, hx}, {0, 1, hy}, {0, -1, hy}};
    for (const auto& sd : sides) {
        const Vector3 w = game::vec(sd.ux * cs - sd.uy * sn, sd.ux * sn + sd.uy * cs, 0.f);
        Vector3 hit, nrm;
        if (!wallOn(mid, game::vec(mid.x + w.x * (sd.e + 0.25f), mid.y + w.y * (sd.e + 0.25f), mid.z), ignore, &hit, &nrm)) continue;
        const float gap = (hit.x - mid.x) * w.x + (hit.y - mid.y) * w.y - sd.e;
        const float dot = -(nrm.x * w.x + nrm.y * w.y);
        if (gap < -0.03f || gap > 0.25f || dot < 0.978f || gap >= bestGap) continue;
        // turn so this side faces the wall square on, about the middle; then 1 cm off the wall's plane
        const float turn = std::atan2(w.x * -nrm.y - w.y * -nrm.x, dot);
        const float dd = (hit.x - mid.x) * -nrm.x + (hit.y - mid.y) * -nrm.y;
        const float shift = dd - (sd.e + 0.01f);
        bestGap = gap, bestHd = *hd + turn;
        bestMid = game::vec(mid.x - nrm.x * shift, mid.y - nrm.y * shift, at->z);
    }
    if (bestGap > 1e8f) return false;
    const float c2 = std::cos(bestHd), s2 = std::sin(bestHd);
    const Vector3 o = game::vec(bestMid.x - (mx * c2 - my * s2), bestMid.y - (mx * s2 + my * c2), at->z);
    if (!roomFor(key, o, bestHd, ignore)) return false;
    *at = o, *hd = bestHd;
    return true;
}
// Big pieces (over 0.6 m2 of floor, or over 1 m tall: sofas, beds, wardrobes) stand on the floor, not on tables
bool floorOnly(uint64_t key) {
    const Box b = modelBox(key);
    return b.ok && ((b.x1 - b.x0) * (b.y1 - b.y0) > 0.6f || b.z1 - b.z0 > 1.0f);
}
// How many of the home's rooms have a floor at the expected height, with the layout turned one way or the other.
int roomsWithFloor(const Home& h, int sign, float floorZ) {
    int n = 0;
    for (const Room& r : h.roomList) {
        const Vector3 c = world(h, r.x, r.y, 0.f, sign);
        float z;
        if (floorAt(c.x, c.y, floorZ + 1.4f, &z) && std::fabs(z - floorZ) < 0.5f) ++n;
    }
    return n;
}

int nearestHome(const Vector3& p, bool ownedOnly, float* dist) {
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < int(g_homes.size()); ++i) {
        if (ownedOnly && !owned(g_homes[i])) continue;
        const float d = game::dist(p, centre(g_homes[i]));
        if (d < bd) bd = d, best = i;
    }
    if (dist) *dist = bd;
    return best;
}
int homeYouAreIn() {
    const Vector3 me = game::coords(game::me());
    for (int i = 0; i < int(g_homes.size()); ++i)
        if (game::dist(me, g_homes[i].origin) < 40.f && insideHome(g_homes[i], me) &&
            rayHit(game::vec(me.x, me.y, me.z + 0.5f), game::vec(me.x, me.y, me.z + 8.f), nullptr))  // a ceiling: not out on a patio
            return i;
    return -1;
}

// ---- loading ----
// Places where the game starts a story mission when you arrive, with people there who shoot you (seen 2026-12-15 at the
// Port Gellhorn trailer park: "Search the trailer for the crystal", then Wasted within 10 s). Homes within the radius
// aren't sold.
struct MissionPlace { float x, y, r; bool gas; };
const MissionPlace kMissionPlaces[] = {
    {-6401.f, 2756.7f, 70.f, false},  // Port Gellhorn trailer park: Trailers 11 and 14
    {-6546.8f, -41.6f, 12.f, true},   // House 4, Capri is the game's Fumigation House: poison gas in every room (seen 2026-12-24)
};
const char* kSafeName = "prop_am_rob_safe_reinforced_medium_01a";
constexpr const char* kBoatDesign = "int_hsb_1_gfa";  // the houseboat (its berths: below Rearrange House)
void load() {
    g_loaded = true;
    g_homes.clear();
    for (const bool motels : {false, true})
        for (const std::string& raw : util::readLines(motels ? util::dataDir() + L"motels.txt" : homesTxt())) {
            const std::string l = util::trim(raw);
            if (l.empty() || l[0] == '#') continue;
            const std::vector<std::string> f = util::split(l, '|');
            if (f.size() < (motels ? 18u : 16u)) continue;
            Home h;
            h.id = f[0], h.kind = f[1], h.label = f[2], h.district = f[3], h.region = f[4];
            h.origin = game::vec(strtof(f[5].c_str(), nullptr), strtof(f[6].c_str(), nullptr), strtof(f[7].c_str(), nullptr));
            h.turn = strtof(f[8].c_str(), nullptr), h.lx = strtof(f[9].c_str(), nullptr), h.ly = strtof(f[10].c_str(), nullptr), h.lz = strtof(f[11].c_str(), nullptr);
            h.rooms = atoi(f[12].c_str()), h.area = strtof(f[13].c_str(), nullptr), h.price = _atoi64(f[14].c_str()), h.design = f[15];
            if (f.size() > 16)
                for (const std::string& r : util::split(f[16], ';')) {
                    Room rm{};
                    if (sscanf(r.c_str(), "%f,%f,%f,%f", &rm.x, &rm.y, &rm.w, &rm.d) == 4) h.roomList.push_back(rm);
                }
            for (const MissionPlace& mp : kMissionPlaces)
                if (std::hypot(h.origin.x - mp.x, h.origin.y - mp.y) < mp.r) h.mission = true, h.gas = h.gas || mp.gas;
            for (const FrontDoor& fd : kFronts) if (h.design == fd.design) h.front = &fd;
            if (motels) {
                h.motel = true, h.front = nullptr;
                if (sscanf_s(f[17].c_str(), "%f,%f,%f,%f", &h.door.x, &h.door.y, &h.door.z, &h.doorHd) != 4) continue;
            }
            g_homes.push_back(h);
        }
    g_furn.clear(), g_furnCats.clear(), g_furnKinds.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"furniture.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 4) continue;
        // (v1.21: a kind and a design too; a list without them, or lines of your own, still work)
        g_furn.push_back({f[0], f[1], f[2], atoi(f[3].c_str()), f.size() > 4 && !f[4].empty() ? f[4] : f[0], f.size() > 5 && !f[5].empty() ? f[5] : f[1]});
        const Furn& nf = g_furn.back();
        if (std::none_of(g_furnKinds.begin(), g_furnKinds.end(), [&](const FurnKind& k) { return k.cat == nf.cat && k.kind == nf.kind; })) g_furnKinds.push_back({nf.cat, nf.kind});
        if (std::find(g_furnCats.begin(), g_furnCats.end(), f[0]) == g_furnCats.end()) g_furnCats.push_back(f[0]);
    }
    {   // the shop's list for the phone, written once: i model, n name, c department, k kind, d design, p price
        std::string s = "[";
        for (size_t i = 0; i < g_furn.size(); ++i)
            s += util::fmt("%s{\"i\":%s,\"n\":%s,\"c\":%s,\"k\":%s,\"d\":%s,\"p\":%d}", i ? "," : "", phone::js(g_furn[i].model).c_str(), phone::js(g_furn[i].label).c_str(), phone::js(g_furn[i].cat).c_str(),
                           phone::js(g_furn[i].kind).c_str(), phone::js(g_furn[i].design).c_str(), g_furn[i].price);
        util::writeFile(util::dataDir() + L"phone\\furniture.json", s + "]");
    }
    g_ini.load(iniPath());
    if (g_ini.geti("layouts", 0) < 121) {  // v1.21: the long trailers' safe stood in the bathroom, where you came in (issue #13): found a new place
        for (const Home& h : g_homes) if (h.design == "int_trl_5_gfa" && !g_ini.get("safeat." + h.id).empty()) g_ini.set("safeat." + h.id, "");
        g_ini.seti("layouts", 121), saveIni();
    }
    if (g_ini.geti("layouts", 0) < 122) {  // v1.22: every safe stood with its door to the wall (issue #16): turned round where it stands
        for (const Home& h : g_homes) {
            float x, y, z, a;
            if (sscanf(g_ini.get("safeat." + h.id).c_str(), "%f,%f,%f,%f", &x, &y, &z, &a) == 4) g_ini.set("safeat." + h.id, util::fmt("%.2f,%.2f,%.2f,%.3f", x, y, z, a - 3.14159265f));
        }
        g_ini.seti("layouts", 122), saveIni();
    }
    if (const int k = std::clamp(g_ini.geti("berth", 0), 0, 2); k > 0)  // the houseboat's, last time (issue #24)
        for (Home& h : g_homes) if (h.design == kBoatDesign) setBerth(h, k);
    // v1.21: homes learned the wrong way round (see turnSign) had their safe and front door worked out from that: worked out anew
    int turned = 0;
    for (const Home& h : g_homes)
        if (g_ini.geti("sign." + h.id, 1) == -1) { for (const char* k : {"safeat.", "door.", "sign."}) g_ini.set(k + h.id, ""); ++turned; }
    if (turned) saveIni(), util::log("homes: %d homes had been learned the wrong way round: their safes and doors are looked for again", turned);
    g_showForSale = g_ini.geti("show_for_sale", 0) == 1;
    g_fixers = g_ini.geti("fixer_uppers", 1) == 1;
    g_pieces.clear();
    for (const std::string& raw : util::readLines(furnPath())) {
        const std::string l = util::trim(raw);
        const std::vector<std::string> f = util::split(l, '|');
        if (l.empty() || l[0] == '#' || f.size() < 7) continue;
        Piece p;
        p.home = f[0], p.model = f[1], p.label = f[2];
        p.key = f[1].rfind("0x", 0) == 0 ? strtoull(f[1].c_str() + 2, nullptr, 16) : util::modelKey(f[1]);
        p.stored = f.size() > 8 && f[8] == "1", p.house = f.size() > 9 && f[9] == "1";
        p.at = game::vec(strtof(f[3].c_str(), nullptr), strtof(f[4].c_str(), nullptr), strtof(f[5].c_str(), nullptr));
        p.heading = strtof(f[6].c_str(), nullptr), p.price = f.size() > 7 ? atoi(f[7].c_str()) : 0;
        p.tint = f.size() > 10 ? atoi(f[10].c_str()) : 0;
        g_pieces.push_back(p);
    }
    util::log("homes: %zu homes, %zu furniture models, %zu pieces placed", g_homes.size(), g_furn.size(), g_pieces.size());
}
void saveFurniture() {
    std::string out = "# Vice Living: furniture in your homes. home|model|label|x|y|z|heading|price paid|in storage|the house's own|colour\n";
    for (const Piece& p : g_pieces)
        if (!p.buying && !p.safe)
        out += util::fmt("%s|%s|%s|%.3f|%.3f|%.3f|%.3f|%d|%d|%d|%d\n", p.home.c_str(), p.model.c_str(), p.label.c_str(), p.at.x, p.at.y, p.at.z, p.heading, p.price,
                         p.stored ? 1 : 0, p.house ? 1 : 0, p.tint);
    util::writeFile(furnPath(), out);
}

// ---- money: pocket cash first, BuckMe when it can't cover the price, then both together (the wallet holds at most $20,000) ----
// With Leonida Account (bank.cpp, 2026-12-19): what neither covers comes partly from the bank account.
// Since v1.11 the game's own removal takes the money (wallet::debit), as a purchase in a store does. Before, the new balance
// was written by hand, and a hand-written BuckMe can make the game refuse bank transactions (ATM, store purchases charged to
// BuckMe) until a reload. The old write is kept only for when the game's spending code isn't the expected one.
std::string refund(int64_t amount);
// The game took the order to pay, but the balance wasn't seen to drop within a few seconds: that counts as paid. Before, a payment
// that showed late was taken and the next account was charged as well, or the thing wasn't handed over.
bool taken(wallet::Result r, bool game, int64_t amount) {
    if (r == wallet::Result::Ok) return true;
    if (!game || r != wallet::Result::Unconfirmed) return false;
    util::log("homes: %lld was taken by the game, but the balance didn't show it yet: counted as paid", (long long)amount);
    return true;
}
bool pay(int64_t price, std::string* how) {
    if (price <= 0) { *how = "free"; return true; }
    int64_t cash = 0, bal[4] = {};
    if (wallet::read(&cash) != wallet::Result::Ok) cash = 0;
    const bool game = wallet::debitSupported();
    if (game ? cash >= price : cash - price >= 1) {
        const wallet::Result r = game ? wallet::debit(wallet::Bucket::Wallet, price) : wallet::set(cash - price);
        if (taken(r, game, price)) { *how = "paid in cash"; return true; }
        util::log("homes: cash %lld for %lld: %s; trying BuckMe", (long long)cash, (long long)price, wallet::text(r));
    }
    if (const wallet::Result r = wallet::balances(bal); r != wallet::Result::Ok) {
        std::string why = wallet::text(r);  // (#27: "can't be read" alone told nobody what to do)
        if (r == wallet::Result::Unsupported) wallet::supported(&why);
        util::log("homes: money can't be read: %s", why.c_str());
        *how = "your money can't be read: " + why;
        return false;
    }
    const int64_t bank = bal[1];
    if (game ? bank < price : bank - price < 1) {
        // Neither covers it alone: your savings first, then cash, BuckMe and the linked bank account (v1.19; before, cash and
        // BuckMe never added up: $8,000 and $5,000 couldn't buy a $10,000 thing). BuckMe keeps $1, as Leonida Account does: at $0 the game
        // drops the account, and that mod's deposits fail until an ATM deposit (tried 2026-12-19).
        const bool fresh = economy::freshOn();  // (v1.22) savings and the bank account wait until a fresh start is over
        const int64_t s = fresh ? 0 : std::min(price, biz::held()), c = std::min(price - s, std::max<int64_t>(0, game ? cash : cash - 1));
        const int64_t b = std::min(price - s - c, std::max<int64_t>(0, bank - 1)), rest = price - s - c - b;
        const bool linked = !fresh && bank::linked();
        if (rest > 0 && (!linked || (bank::balance() >= 0 && bank::balance() < rest))) {
            *how = util::fmt("not enough money: %s cash, %s in BuckMe", money(cash).c_str(), money(bank).c_str());
            if (linked) *how += util::fmt(", %s in the bank", money(bank::balance()).c_str());
            if (s > 0) *how += util::fmt(", %s in savings", money(s).c_str());
            return false;
        }
        // The bank goes first (all or nothing), then BuckMe, then cash: whatever fails, what was taken can be paid back.
        std::string why;
        if (rest > 0 && bank::take(rest, "Vice Living purchase", &why) != rest) { *how = "the bank didn't pay: " + why; return false; }
        const auto takeFrom = [&](wallet::Bucket from, int64_t has, int64_t part) {
            return part <= 0 ? wallet::Result::Ok : game ? wallet::debit(from, part) : wallet::set(has - part, nullptr, nullptr, from);
        };
        wallet::Result r = takeFrom(wallet::Bucket::Bank, bank, b);
        const bool fromBank = taken(r, game, b);
        if (fromBank) r = takeFrom(wallet::Bucket::Wallet, cash, c);
        if (!fromBank || !taken(r, game, c)) {
            if (rest > 0) bank::add(rest, "Vice Living: purchase undone");
            if (fromBank && b > 0) refund(b);
            *how = std::string(fromBank ? "cash" : "BuckMe") + " couldn't be charged: " + wallet::text(r);
            return false;
        }
        std::string text;
        const auto add = [&](int64_t part, const char* from) { if (part > 0) text += (text.empty() ? "" : ", ") + money(part) + " " + from; };
        add(s, "from your savings"), add(c, "in cash"), add(b, "from BuckMe"), add(rest, "from the bank");
        if (s > 0) biz::takeHeld(s);  // last: only taken once everything else has been paid
        *how = s + c + b > 0 ? text : "paid from the bank";
        return true;
    }
    const wallet::Result r = game ? wallet::debit(wallet::Bucket::Bank, price) : wallet::set(bank - price, nullptr, nullptr, wallet::Bucket::Bank);
    if (!taken(r, game, price)) { *how = std::string("BuckMe couldn't be charged: ") + wallet::text(r); return false; }
    *how = "charged to BuckMe";
    return true;
}
// Into BuckMe, as the game's own deposit (wallet::creditBank): writing the bank number by hand can make the game refuse bank
// transactions until a reload; the old write only where the deposit can't run. Worker fiber. The game's account has a limit
// that grows with the story, so what really went in is read from the balance, never worked out: the rest goes to the linked
// Leonida bank account, or into your savings (biz::hold) where there's none. Before v1.19 it was lost without a link.
// Returns where the money went, for the message: "to BuckMe", "$90,000 to BuckMe, $10,000 to your savings".
int64_t intoBuckMe(int64_t amount) {  // as much of it as BuckMe takes; returns how much that was
    if (amount <= 0) return 0;
    int64_t bal[4] = {}, before = -1, after = -1;
    if (wallet::balances(bal) == wallet::Result::Ok) before = bal[1];
    wallet::Result r = wallet::Result::Ok;
    if (wallet::bankCreditSupported()) {
        int64_t b = -1, a = -1;
        r = wallet::creditBank(amount, &b, &a);
        if (b >= 0) before = b;  // read the moment before the deposit
        if (r == wallet::Result::Ok) after = a;
    } else if (before >= 0) {
        r = wallet::set(std::min(wallet::kBuckMeCap, before + amount), nullptr, nullptr, wallet::Bucket::Bank);
    } else {
        r = wallet::Result::NotReady;
    }
    if (r != wallet::Result::Ok) util::log("homes: BuckMe deposit of %lld: %s", (long long)amount, wallet::text(r));
    // The balance follows a moment after the deposit. One the game took but hasn't booked yet gets up to 10 s more: calling it
    // "not in" too early would pay the same money out a second time elsewhere (your savings or the linked bank).
    const bool late = r == wallet::Result::Unconfirmed;
    for (int i = 0; i < (late ? 40 : 1); ++i) {
        WAIT(late ? 250 : 300);
        if (wallet::balances(bal) == wallet::Result::Ok) after = std::max(after, bal[1]);
        if (late && after > before) { util::log("homes: BuckMe deposit came in %d ms late", (i + 1) * 250); break; }
    }
    // The game took it, but the balance can't be read: it counts as in. Paying it out again elsewhere would be free money.
    if (before < 0 || after < 0) return r == wallet::Result::Ok || late ? amount : 0;
    return std::min(amount, std::max<int64_t>(0, after - before));
}
std::string refund(int64_t amount) {
    if (amount <= 0) return "to BuckMe";
    const int64_t got = intoBuckMe(amount), rest = amount - got;
    if (rest <= 0) return "to BuckMe";
    const bool linked = bank::linked();
    if (linked) bank::add(rest, "Vice Living");  // what the bank doesn't book now it keeps and tries again
    else biz::hold(rest);
    util::log("homes: BuckMe took %lld of %lld, %lld to %s", (long long)got, (long long)amount, (long long)rest, linked ? "the bank" : "savings");
    const std::string where = linked ? "to the bank" : "to your savings";
    return got > 0 ? money(got) + " to BuckMe, " + money(rest) + " " + where : where;
}

// ---- blips ----
void updateBlips() {
    if (!engine::blips::available()) return;
    labels::dropOldMarkers();
    for (Home& h : g_homes) {
        const bool want = yours(h) || (g_showForSale && !h.motel && !h.mission) || g_ini.geti("map." + h.id, 0) == 1;  // (v1.18, #9: one home for sale shown from the phone)
        if (!want) { if (h.blip) engine::blips::remove(h.blip); continue; }
        const bool mine = yours(h);
        if (h.blip && !engine::blips::exists(h.blip)) h.blip = 0;
        if (h.blip && mine != h.blipMine) engine::blips::remove(h.blip);  // bought or sold: the other kind of blip
        if (!h.blip) h.blipMine = mine;
        if (!h.blip) {
            h.blip = engine::blips::addAt(toVec3(centre(h)), util::joaat(mine ? "blip_style_safehouse" : "blip_style_store"));
            engine::blips::setIcon(h.blip, labels::house());
            if (!mine) engine::blips::setScale(h.blip, 0.7f);
            labels::nameBlip(h.blip, "home_" + h.id, mine ? h.label : (h.motel ? "Motel: " : "For sale: ") + h.label, !mine);
        }
    }
}
// What you own and what you put on the map yourself, for the "Vice Living" section of the map's list: sent when it changes, and now and then for a script that
// was loaded again. Without VISE 0.9.8 nobody listens and the markers stay in the game's own lists.
void sendMapSection(double now) {
    static std::string s_sent;
    static double s_at = -100;
    std::string all;
    for (const Home& h : g_homes)
        if (h.blip && (h.blipMine || g_ini.geti("map." + h.id, 0) == 1)) all += labels::mark(h.blip, labels::house());  // and one for sale you put on the map (#13)
    all += garages::mapMarks() + biz::mapMarks();
    const std::string mine = ";" + all;  // the rest only gets its name: all homes for sale at once, your parked cars
    for (auto it = labels::names().begin(); it != labels::names().end();) {
        if (!engine::blips::exists(it->first)) { it = labels::names().erase(it); continue; }
        if (mine.find(";" + std::to_string(it->first) + ":") == std::string::npos) all += labels::mark(it->first, 0);
        ++it;
    }
    labels::keepMarkers();
    if (all == s_sent && now - s_at < 15.0) return;
    s_sent = all, s_at = now;
    const size_t kPart = 25;  // markers in one message: small ones, whatever you own
    std::vector<std::string> parts(1);
    size_t n = 0;
    for (size_t p = 0, e; (e = all.find(';', p)) != std::string::npos; p = e + 1) {
        if (n && n % kPart == 0) parts.emplace_back();
        parts.back() += all.substr(p, e + 1 - p), ++n;
    }
    for (size_t i = 0; i < parts.size(); ++i)
        bank::send("vice_living.map.places", "{\"part\":" + std::to_string(i + 1) + ",\"of\":" + std::to_string(parts.size()) + ",\"list\":" + phone::js(parts[i]) + "}");  // (not util::fmt: it cuts at 1,023 characters)
}
void dropBlip(Home& h) { if (h.blip) engine::blips::remove(h.blip); }

// ---- going in and out ----
Ped partnerPed(bool spawn);
// People in a home's rooms: the game's nearby list, and the closest person to points across one room (`room`: it leaves
// out some people a script put there, Trailer 2, Lummox County's two, and the closest lookup gives one person a point:
// two in one room need two points). Not you, your character or your partner.
std::vector<Ped> peopleInHome(const Home& h, const Ped& partner, int room) {
    std::vector<Ped> out;
    auto add = [&](const Ped& p) {
        if (!game::exists(p) || p == game::me() || p == game::basePed() || p == partner || PED::IS_PED_A_PLAYER(p) || !insideHome(h, game::coords(p))) return;
        for (const Ped& o : out)
            if (o == p) return;
        out.push_back(p);
    };
    for (const Ped& p : game::nearbyPeds(40.f, 60)) add(p);
    if (h.roomList.empty()) return out;
    const int s = turnSign(h);
    const Room& r = h.roomList[size_t(room) % h.roomList.size()];
    const int nx = std::min(5, std::max(1, int(r.w / 1.5f))), ny = std::min(5, std::max(1, int(r.d / 1.5f)));
    for (int ix = 0; ix < nx; ++ix)
        for (int iy = 0; iy < ny; ++iy) {
            const float x = r.x - r.w / 2 + r.w * (float(ix) + 0.5f) / float(nx), y = r.y - r.d / 2 + r.d * (float(iy) + 0.5f) / float(ny);
            Ped found;
            if (PED::GET_CLOSEST_PED(world(h, x, y, h.lz + 0.8f, s), 1.6f, TRUE, TRUE, reinterpret_cast<Any>(&found), FALSE, FALSE, FALSE, FALSE)) add(found);
        }
    return out;
}
// The ones both ways above leave out (Trailer 2's dead man, from your second visit on: 2026-12-24): the game's own list of
// everybody says where they are, and a line through that place says who.
std::vector<Ped> peopleByPool(const Home& h) {
    std::vector<Ped> out;
    for (const auto& o : doors::poolPeds()) {
        if (!o.model || !std::isfinite(o.at.x) || game::dist(o.at, game::coords(game::me())) < 0.2f || !insideHome(h, o.at)) continue;
        Ped found;
        for (int k = 0; k < 9 && !found.valid(); ++k) {
            const float x = o.at.x + (k ? std::cos(k * 0.7854f) * 0.15f : 0.f), y = o.at.y + (k ? std::sin(k * 0.7854f) * 0.15f : 0.f);
            const int t = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, o.at.z + 1.1f), game::vec(x, y, o.at.z - 1.2f), 4 | 8, game::me(), 7);
            alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {};
            if (vh::invoke<uint32_t>(0xAEF704E212175383ull, t, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            Ped e;
            e.a = ent[0], e.b = ent[1];
            if (game::exists(e) && ENTITY::IS_ENTITY_A_PED(e) && game::modelOf(e) == o.model) found = e;
        }
        if (found.valid()) out.push_back(found);
    }
    return out;
}
// Hidden while you're in that home, back as they were once you're out (a script's people: deleting them could break it).
std::vector<Ped> g_hiddenPeople;
std::vector<std::pair<Ped, Vector3>> g_movedPeople;  // the dead ones among them, and where they lay: the game's "Loot" hung in the air over a hidden one (v1.22)
int g_hiddenHome = -1;
double g_hiddenCheck = 0;
void showHidden() {
    for (Ped& p : g_hiddenPeople)
        if (game::exists(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE), ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
    for (auto& [p, was] : g_movedPeople)
        if (game::exists(p)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, was, FALSE, FALSE, FALSE, -1.0f), ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    g_movedPeople.clear();
    if (!g_hiddenPeople.empty()) util::log("homes: %zu people shown again", g_hiddenPeople.size());
    g_hiddenPeople.clear(), g_hiddenHome = -1;
}
void hiddenTick(double now) {
    if (g_hiddenPeople.empty() || now - g_hiddenCheck < 0.5) return;
    g_hiddenCheck = now;
    if (g_hiddenHome < 0 || g_hiddenHome >= int(g_homes.size()) || !insideHome(g_homes[size_t(g_hiddenHome)], game::coords(game::me()))) return showHidden();
    if (g_homes[size_t(g_hiddenHome)].motel || story::on()) return;
    for (Ped& p : g_hiddenPeople) {
        if (!game::exists(p) || !ENTITY::IS_ENTITY_DEAD(p) || std::any_of(g_movedPeople.begin(), g_movedPeople.end(), [&](const auto& m) { return m.first == p; })) continue;
        const Vector3 was = game::coords(p);
        ENTITY::FREEZE_ENTITY_POSITION(p, TRUE), ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, game::vec(was.x, was.y, was.z - 40.f), FALSE, FALSE, FALSE, -1.0f);
        g_movedPeople.push_back({p, was}), parts::moved(p.a, p.b, game::modelOf(p), was);
        util::log("homes: a dead man out of the way (%.1f %.1f %.1f)", was.x, was.y, was.z);
    }
}
// Someone can be in the rooms when you go in (Trailer 2, Lummox County: two people a script put there, on Look Inside).
// Once you're in, people the world put there are sent away, and people a script made are hidden until you leave
// (v1.11.1). Looked for four times a second for 14 s, a room at a time, on the frame tick (the worker stays free): the game puts people in a
// while after the rooms stream in (Trailer 2's second one came after 4 s).
int g_clearHome = -1;
double g_clearUntil = 0, g_clearNext = 0;
int g_clearRoom = 0;
void clearStrangers(int i) { g_clearHome = i, g_clearUntil = util::now() + 16.0, g_clearNext = 0, g_clearRoom = 0; }
void strangerTick(double now) {
    if (g_clearHome < 0) return;
    if (g_clearHome >= int(g_homes.size())) { g_clearHome = -1; return; }
    if (now < g_clearNext || teleport::busy()) return;
    // One room a time. After those seconds it goes on, slowly, while you're there, and only for people a script put in: one
    // sat down on the couch of Trailer 2 later than that (v1.21). Police who come in after you are left alone.
    const bool late = now > g_clearUntil;
    g_clearNext = now + (late ? 1.0 : 0.25);
    const int i = g_clearHome;
    const Home& h = g_homes[size_t(i)];
    if (!insideHome(h, game::coords(game::me()))) {
        if (late) g_clearHome = -1;
        return;
    }
    if (late && story::on()) return;
    if (g_hiddenHome != i) showHidden();
    int gone = 0, hidden = 0;
    const Ped partner = partnerPed(false);
    std::vector<Ped> people = peopleInHome(h, partner, g_clearRoom);
    if (g_clearRoom++ % 4 == 1)
        for (const Ped& p : peopleByPool(h))
            if (!(p == game::me()) && !(p == game::basePed()) && !(p == partner) && !PED::IS_PED_A_PLAYER(p) && std::find(people.begin(), people.end(), p) == people.end()) people.push_back(p);
    for (Ped p : people) {
        if (pets::isPet(p) || party::isGuest(p) || livein::isThem(p) || isGoing(p)) continue;  // your own pets live here, friends you asked over, and the one who lives with you
        const uint32_t pop = ENTITY::GET_ENTITY_POPULATION_TYPE(p), sc = uint32_t(ENTITY::GET_ENTITY_SCRIPT(p));
        if (h.motel || (pop == 8 && sc != 0 && !game::spawnedByKerosene(p))) {  // a motel's people are the game's own: only hidden
            if (std::find(g_hiddenPeople.begin(), g_hiddenPeople.end(), p) != g_hiddenPeople.end()) continue;
            ENTITY::SET_ENTITY_VISIBLE(p, FALSE), ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
            g_hiddenPeople.push_back(p), g_hiddenHome = i, ++hidden;
            parts::made(p.a, p.b, game::modelOf(p), true);
            util::log("homes: %s: hid a person script %08X made", h.id.c_str(), sc);
        } else if (!late) gone += game::deleteEntity(p) ? 1 : 0;
    }
    if (gone || hidden) util::log("homes: %s: %d people sent out of the rooms, %d hidden till you leave", h.id.c_str(), gone, hidden);
}
// After a trip the camera still looked the way it did before: often at your face, in a small room (v1.21). It turns to look ahead with you.
void lookAhead() {
    jobs::post("look ahead", [] {
        for (int k = 0; k < 100 && teleport::busy(); ++k) WAIT(100);
        vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.08f);  // _CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH, in radians
    });
}
void enter(int i, bool rememberOutside) {
    if (i < 0) return;
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    Home& h = g_homes[size_t(i)];
    if (rented(h)) return util::notify("Tenants live in %s: stop renting it out first (Real Estate)", h.label.c_str());
    boatNow(i);
    if (noRooms(i)) {  // (v1.22, issue #24: you'd fall into the water under it)
        util::log("homes: %s: no rooms in the world at this point in the story: you stay here", h.id.c_str());
        return util::notify("%s", notThere(i).c_str());
    }
    if (rememberOutside && !h.motel && !h.front && g_ini.get("door." + h.id).empty()) {
        const Vector3 me = game::coords(game::me());
        if (game::dist(me, h.origin) < 60.f && !insideHome(h, me))
            g_ini.set("door." + h.id, util::fmt("%.2f,%.2f,%.2f,%.3f", me.x, me.y, me.z, game::heading(game::me()) + 3.14159f)), saveIni();
    }
    const int s = turnSign(h);
    // In a car, the teleport takes the car (it moves what you're in): you'd sit in it outside the rooms, or in them.
    // Out of it first, as parking in a garage does: the task cleared at once and a step beside it (clearing alone left
    // you in the seat, and the car was put in Trailer 2's rooms, v1.11.2).
    teleport::Request r;
    r.to = entry(h, s, &r.headingRad);
    r.mode = teleport::Mode::Exact;
    r.label = h.label;
    r.heading = true;
    if (!game::vehicle().valid()) teleport::go(r);
    else {
        if (teleport::busy()) return util::notify("Still teleporting");
        jobs::post("out of the car", [r] {
            const Ped me = game::me();
            const Vector3 beside = game::offset(game::vehicle(), -2.5f, 0.f, 0.f);
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
            WAIT(0);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, beside, FALSE, FALSE, FALSE, -1.0f);
            for (int k = 0; k < 20 && PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE); ++k) WAIT(50);
            if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return util::notify("Get out of the car first");
            teleport::land(r);
        });
    }
    lookAhead();
    clearStrangers(i);
}
// Go There at the wheel (issue #25): a teleport moves what you're in, so the car stood on the porch. You arrive on foot, and
// the car is set down on clear ground near you after that (or stays where you got out).
struct Ride { Vehicle v{}; Vector3 from; bool rode = false, ours = false; };  // rode: you sat in something; ours: kept from the game's clearing up by us
Ride stepOut() {  // worker fiber
    Ride ride;
    const Vehicle v = game::vehicle();
    if (!v.valid()) return ride;
    const Ped me = game::me();
    const Vector3 beside = game::offset(v, -2.5f, 0.f, 0.f);
    const bool drove = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me;
    ride.rode = true, ride.from = game::coords(v);
    if (drove && vehicles::kindOf(game::modelOf(v)) == 0) {
        ride.v = v;
        // a car off the street is cleared away by the game once you're far from it: not on this trip
        if (!ENTITY::IS_ENTITY_A_MISSION_ENTITY(v) && ENTITY::GET_ENTITY_POPULATION_TYPE(v) != 8u) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE), ride.ours = true;
    }
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    WAIT(0);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, beside, FALSE, FALSE, FALSE, -1.0f);
    for (int k = 0; k < 20 && PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE); ++k) WAIT(50);
    return ride;
}
void letRide(const Ride& ride) {  // the game's again
    Vehicle ref = ride.v;
    if (ride.ours && game::exists(ride.v)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void bringRide(const Ride& ride) {  // worker fiber, once you stand still at the other end
    if (!ride.rode) return;
    const std::shared_ptr<void> after(nullptr, [ride](void*) { letRide(ride); });
    Vector3 at;
    float hd = 0.f;
    if (game::dist(ride.from, game::coords(game::me())) < 60.f) return;  // it's near enough where it stands
    if (!ride.v.valid()) return util::notify("What you came in stayed where you got out");  // a boat, an aircraft, somebody else's wheel
    if (game::vehicle().valid()) return;
    if (!game::exists(ride.v)) return util::notify("Your car stayed where you got out");
    if (!vehicles::spotOrRoad(game::modelOf(ride.v), &at, &hd)) {
        util::log("homes: the car: no clear ground for it here, it stays behind");
        return util::notify("No room for your car here: it stayed where you got out");
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ride.v, at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(ride.v, hd);
    ENTITY::SET_ENTITY_VELOCITY(ride.v, game::vec(0.f, 0.f, 0.f));
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(ride.v, TRUE, 0, TRUE);
    util::log("homes: the car came along: %.1f m from you", game::dist(at, game::coords(game::me())));
}
void leave(int i) {
    if (i < 0) return;
    if (const Vehicle v = game::vehicle(); v.valid() && ENTITY::IS_ENTITY_IN_AIR(v) && vehicles::kindOf(game::modelOf(v)) >= 2) return util::notify("Land first");
    g_partnerHome = false;
    boatNow(i);
    Vector3 at;
    float hd;
    const bool set = doorOf(g_homes[size_t(i)], &at, &hd);
    teleport::Request r;
    r.to = at;
    r.mode = set ? teleport::Mode::Exact : teleport::Mode::Ground;
    r.label = "outside";
    r.heading = true, r.headingRad = hd;
    r.remember = false;
    static Ride s_ride;
    const bool riding = game::vehicle().valid();
    auto carToo = [riding] {
        if (!riding) return;
        jobs::post("the car after you", [] {
            for (int k = 0; k < 80 && teleport::busy(); ++k) WAIT(100);
            bringRide(s_ride), s_ride = Ride{};
        });
    };
    if (!riding) teleport::go(r);
    else {
        if (teleport::busy()) return util::notify("Still teleporting");
        jobs::post("out of the car", [r] {
            s_ride = stepOut();
            if (PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE)) { letRide(s_ride), s_ride = Ride{}; return util::notify("Get out of the car first"); }
            if (!teleport::land(r).ok) letRide(s_ride), s_ride = Ride{};
        });
    }
    lookAhead();
    if (set) return carToo();  // the spot you walked in from: kept as it is
    // No door remembered: the guess beside the house can be a gap between a hedge and a palm (Mansion 3). Once there,
    // step to the most open flat ground around the house, outside the rooms, facing it (v1.11.1).
    const int hi = i;
    const Vector3 guess = at;
    jobs::post("out front of a home", [hi, guess] {
        for (int k = 0; k < 80 && teleport::busy(); ++k) WAIT(100);
        WAIT(800);
        const Home& h = g_homes[size_t(hi)];
        const Vector3 me = game::coords(game::me());
        if (game::dist(me, guess) > 30.f) return;
        const int here = openness(game::vec(me.x, me.y, me.z - 1.0f));
        Vector3 spot;
        int clear = 0;
        // Around the whole house, not just the guess: the guess is often down the side. Ground near the house's floor
        // only (the lowest ground around a house by the water is the seabed).
        const float floorZ = h.origin.z + h.lz;
        auto skip = [&h, floorZ](const Vector3& p) { return p.z < floorZ - 4.f || p.z > floorZ + 1.5f || insideHome(h, p); };
        if (!openSpotNear(centre(h), {8.f, 12.f, 16.f, 20.f, 25.f, 30.f, 35.f}, 100.f, skip, &spot, &clear))
            return util::log("homes: %s outside: no open ground found, staying (%d of 12 clear)", h.id.c_str(), here);
        if (clear <= here) return util::log("homes: %s outside: staying, %d of 12 clear", h.id.c_str(), here);
        const Vector3 c = centre(h);
        teleport::Request r;  // a teleport of its own: the first one's watch takes a step down for sinking (businesses.cpp)
        r.to = game::vec(spot.x, spot.y, spot.z + 1.0f), r.mode = teleport::Mode::Exact, r.quiet = true, r.remember = false, r.label = "outside";
        r.heading = true, r.headingRad = std::atan2(-(c.x - spot.x), c.y - spot.y);
        if (!teleport::land(r).ok) return util::log("homes: %s outside: couldn't step to open ground", h.id.c_str());
        util::log("homes: %s outside: stepped %.1f m to open ground (%d of 12 clear, was %d)", h.id.c_str(), game::dist(spot, me), clear, here);
    });
    carToo();
}
// Some rooms have a guest of the game's own now and then: taken until they've gone.
bool motelTaken(const Home& h) {
    for (Ped p : peopleInHome(h, partnerPed(false), 0))
        if (!pets::isPet(p) && !party::isGuest(p) && !livein::isThem(p) && !game::spawnedByKerosene(p) && ENTITY::IS_ENTITY_VISIBLE(p)) return true;
    return false;
}
// Into the room first, then the money: a room that doesn't load costs nothing. Staying already: the nights are added on.
bool g_checkingIn = false;
void checkIn(int i, int nights) {
    if (i < 0 || g_checkingIn) return;
    const Home& h = g_homes[size_t(i)];
    const bool more = staying(h);
    if (!more && motelTaken(h)) return util::notify("Someone's staying in this room. Try another one");
    const int64_t price = stayPrice(h, nights);
    const std::string no = cantAfford(price);
    if (!no.empty()) return util::notify("%s", no.c_str());
    if (stayNow() < 0 || (!more && story::on())) return util::notify("The front desk is closed right now");
    if (!more && PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return util::notify("Lose the police first");
    const auto mark = parts::held(g_checkingIn);
    if (!more) enter(i, false);  // before the job: both wait their turn in the same queue
    jobs::post("motel check-in", [i, price, nights, more, mark] {
        for (int k = 0; k < 150 && teleport::busy(); ++k) WAIT(100);
        const Home& h = g_homes[size_t(i)];
        std::string how;
        const int now = stayNow();
        if (!more) {
            WAIT(700);
            if (!insideHome(h, game::coords(game::me()))) {
                util::log("homes: motel: %s: not in the room after the trip, nothing charged", h.id.c_str());
                return util::notify("Couldn't get into %s. You weren't charged", h.label.c_str());
            }
        }
        if (now < 0 || !pay(price, &how)) {
            util::log("homes: motel: %s: %s", h.id.c_str(), how.c_str());
            if (!more) leave(i);
            return util::notify("%s", how.empty() ? "The front desk is closed right now" : how.c_str());
        }
        // The first night ends at 11:00 the next morning; paid for after midnight, that same morning.
        const int first = ((now % 1440 < 5 * 60 ? 0 : 1) + now / 1440) * 1440 + 11 * 60;
        const int ends = more && stayEnds(h) > now ? stayEnds(h) + nights * 1440 : first + (nights - 1) * 1440;
        g_ini.seti("stay." + h.id, ends), g_ini.seti("stayn." + h.id, (more ? g_ini.geti("stayn." + h.id, 0) : 0) + nights), g_ini.seti("staywarn." + h.id, 0), saveIni();
        updateBlips(), phone::touch();
        util::log("homes: motel: %s: %d night%s for %lld (%s), %s", h.id.c_str(), nights, nights == 1 ? "" : "s", (long long)price, how.c_str(), stayText(h).c_str());
        util::notify("%s is yours %s (%s, %s)", h.label.c_str(), stayText(h).c_str(), money(price).c_str(), how.c_str());
    });
}
void endStay(int i) {
    const Home& h = g_homes[size_t(i)];
    for (const char* k : {"stay.", "stayn.", "staywarn."}) g_ini.set(k + h.id, "");
    saveIni(), updateBlips(), phone::touch();
    util::log("homes: motel: checked out of %s", h.id.c_str());
}
void motelTick(double now) {
    static double next = 0;
    static int over = 0;  // seconds in a row the clock has said a stay is over: a load shows another date for a moment
    if (now < next || g_checkingIn) return;
    next = now + 1.0;
    const int t = stayNow();
    if (t < 0 || !CAM::IS_SCREEN_FADED_IN() || teleport::busy()) { over = 0; return; }
    bool any = false;
    for (int i = 0; i < int(g_homes.size()); ++i) {
        const Home& h = g_homes[size_t(i)];
        if (!staying(h)) continue;
        const std::string desk = "Front desk, " + h.label.substr(0, h.label.find(','));
        const int ends = stayEnds(h), nights = std::max(1, g_ini.geti("stayn." + h.id, 1)), told = g_ini.geti("staywarn." + h.id, 0);
        if (ends - t > (nights + 1) * 1440) {  // an older save, or the clock put back: the nights you paid for, from now
            g_ini.seti("stay." + h.id, (t / 1440 + nights) * 1440 + 11 * 60), saveIni();
            util::log("homes: motel: %s: the date went back, the stay now ends %s", h.id.c_str(), stayText(h).c_str());
        } else if (t >= ends) {
            any = true;
            if (over < 3) continue;
            if (homeYouAreIn() != i) {
                endStay(i);
                bank::tell(desk, "Your stay at " + h.label + " is over", "You're all checked out. Come back and see us!", false);
            } else if (told < 2) {
                g_ini.seti("staywarn." + h.id, 2), saveIni();
                bank::tell(desk, "Checkout time at " + h.label + ": the room is let again once you step out", "It's past eleven, so the room goes to someone else once you step out. No rush.", false);
            }
        } else if (ends - t <= 120 && told < 1) {
            g_ini.seti("staywarn." + h.id, 1), saveIni();
            bank::tell(desk, "Checkout at " + h.label + " is at 11:00", "Checkout is at eleven. Want another night? Pay at the room's door.", false);
        }
    }
    over = any ? over + 1 : 0;
}

// ---- partner: the other lead, home with you ----
uint32_t partnerHash() {
    const Ped lucia = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(0xD058819Fu));
    return game::exists(lucia) && lucia == game::basePed() ? 0x072B3FF4u : 0xD058819Fu;
}
Ped partnerPed(bool spawn) {
    const uint32_t other = partnerHash();
    Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(other);
    Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    if (spawn) {
        p = PERSCHAR::_FORCE_SPAWN_PERSCHAR(pc);
        for (int k = 0; k < 40 && !game::exists(p); ++k) { WAIT(50); p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc); }
        if (!game::exists(p)) { util::log("homes: partner didn't spawn"); return Ped{}; }
        const Ped me = game::me();
        if (p == me) return Ped{};
        const Vector3 at = game::offset(me, 0.9f, 1.4f, 0.f);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, at, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(p, game::heading(me) + 3.14159f);
        ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
        WAIT(100);
        // The game keeps the lead you aren't playing out of the world (parked at 4000, 4000, 2500; SET_ENTITY_VISIBLE does
        // nothing). Played for a moment (CHANGE_PLAYER_PED there and back) it reports visible but still isn't drawn
        // (lab 2026-12-15 00:10), so that isn't done: the partner comes only when the game has them in the world.
        g_partnerHome = ENTITY::IS_ENTITY_VISIBLE(p) != FALSE;
        if (!g_partnerHome) { util::log("homes: partner is kept out of the world by the game"); return Ped{}; }
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(p, me, game::vec(-1.0f, -0.6f, 0.f), 1.0f, -1, 0.75f, TRUE, FALSE, FALSE, FALSE, FALSE);
        util::log("homes: partner is home with you");
    }
    return p;
}
std::string partnerName() {
    const Ped lucia = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(0xD058819Fu));
    return game::exists(lucia) && lucia == game::basePed() ? "Jason" : "Lucia";
}
bool partnerNear() {
    const Ped p = partnerPed(false);
    return g_partnerHome && game::exists(p) && p != game::me() && ENTITY::IS_ENTITY_VISIBLE(p) && game::dist(game::coords(p), game::coords(game::me())) < 25.f;
}

// ---- repairs (optional: homes bought as fixer-uppers) ----
struct Chore { const char* name; uint32_t scenarios[3]; int wall; const char* item; const char* itemName; };  // wall: 1 face a wall, 0 middle of the room. Tried in order.
// The game's own work animations (Animations > Work & Chores); most are made for men, so each job has fallbacks the game plays on women.
const Chore kChores[] = {
    {"Patch the wall", {0x9315BEADu, 0x4EDF0519u, 0xA1784D18u}, 1, "prop_am_toolbox_01a", "Toolbox"},          // Hammer Wall, Drill Wall, Inspect
    {"Put up shelves", {0x4EDF0519u, 0x9315BEADu, 0xA1784D18u}, 1, "prop_am_tool_drill_01a", "Drill"},          // Drill Wall, Hammer Wall, Inspect
    {"Mop the floor", {0x2BAB131Eu, 0x6013A401u, 0x6FCA9678u}, 0, "prop_am_mopbucket_01a", "Mop bucket"},           // Mop Floor Bucket #1 / #4, Grabber Arm Pickup Trash (women)
    {"Sweep up", {0x359B2A4Bu, 0x5D59F505u, 0x6FCA9678u}, 0, "prop_am_tool_broom_01a", "Broom"},                // Straw Broom, Dustpan, Grabber
    {"Clean the windows", {0x435A0DA1u, 0xBAE80858u, 0x0CD3EC7Bu}, 1, "prop_am_cleaning_trolley_01a", "Cleaning trolley"},       // Clean Window, Clean Bar (women too), Table Spray
    {"Wipe down the counters", {0xC1B4D5A9u, 0x0CD3EC7Bu, 0xBAE80858u}, 1, "prop_am_bottle_spray_01a", "Spray bottle"},  // Clean Table, Table Spray, Clean Bar
};
const int kChoreCount = int(sizeof(kChores) / sizeof(kChores[0]));
struct Task { int room; int chore; };
std::vector<Task> tasksOf(const Home& h) {
    std::vector<Task> t;
    for (int r = 0; r < int(h.roomList.size()); ++r) {
        const float a = h.roomList[r].w * h.roomList[r].d;
        const int n = a > 30.f ? 3 : a > 12.f ? 2 : 1;
        for (int k = 0; k < n; ++k) t.push_back({r, (r * 2 + k * 3) % kChoreCount});
    }
    return t;
}
bool taskDone(const Home& h, int i) { return g_ini.get("done." + h.id).find(util::fmt("|%d|", i)) != std::string::npos; }
void markDone(Home& h, int i) {
    std::string d = g_ini.get("done." + h.id);
    if (d.empty()) d = "|";
    if (d.find(util::fmt("|%d|", i)) == std::string::npos) d += util::fmt("%d|", i);
    g_ini.set("done." + h.id, d);
    const std::vector<Task> all = tasksOf(h);
    int n = 0;
    for (int k = 0; k < int(all.size()); ++k) n += taskDone(h, k);
    const int cond = 35 + (65 * n) / std::max(1, int(all.size()));
    g_ini.seti("cond." + h.id, cond);
    if (n >= int(all.size())) g_ini.seti("fixer." + h.id, 0), util::notify("%s is all fixed up", h.label.c_str());
    saveIni();
}
// Where to stand for a task: a room's middle, or 0.6 m off one of its walls (which wall follows the task's number), facing it.
void spotOf(const Home& h, const Task& t, int idx, Vector3* at, float* heading) {
    const Room& r = h.roomList[size_t(t.room)];
    float x = r.x, y = r.y, lh = 0.f;
    if (kChores[t.chore].wall) {
        switch (idx % 4) {
            case 0: y = r.y + r.d / 2 - 0.6f, lh = 0.f; break;              // the layout's +Y wall
            case 1: x = r.x + r.w / 2 - 0.6f, lh = -1.5708f; break;         // +X
            case 2: y = r.y - r.d / 2 + 0.6f, lh = 3.14159f; break;         // -Y
            default: x = r.x - r.w / 2 + 0.6f, lh = 1.5708f; break;         // -X
        }
    } else {
        x += 0.4f * float((idx % 3) - 1), lh = float(idx) * 1.1f;
    }
    const int s = turnSign(h);
    *at = world(h, x, y, h.lz + 0.05f, s);
    *heading = layoutHeading(h, lh, s);
}
// The height a job's spot is worked out at (a ped's hips: a metre over the floor). spotOf's height is the layout's floor;
// on that storey it is used, not your own height: stood on a stair, a step or a sofa, every spot came out "in furniture" and
// the jobs went onto sideboards (2026-12-18). On another storey (a metre and a half or more away), yours.
float jobStandZ(float layoutFloorZ, float myZ) {
    const float hips = layoutFloorZ + 1.0f;
    return std::fabs(myZ - hips) < 1.5f ? hips : myZ;
}
// Checks a spot against the house as it really is: a floor under it, and for wall jobs a wall in front of it (0.55 m away).
// When the layout's box and the walls disagree, the wall is found from the room's middle by looking along the job's direction.
void fitSpot(const Home& h, const Task& t, Vector3* at, float* heading) {
    const float standZ = at->z, floorZ = standZ - 1.0f;
    const Room& r = h.roomList[size_t(t.room)];
    const int s = turnSign(h);
    Vector3 c = world(h, r.x, r.y, 0.f, s);
    float z;
    if (!floorAt(c.x, c.y, floorZ + 1.4f, &z) || std::fabs(z - floorZ) > 0.5f) {  // this room isn't where the layout says: the living room then
        c = world(h, h.lx, h.ly, 0.f, s);
        util::log("homes: room %d has no floor where expected; using the living room", t.room + 1);
    }
    c.z = standZ;
    if (kChores[t.chore].wall) {
        const float dx = -std::sin(*heading), dy = std::cos(*heading);  // where the job faces
        Vector3 hit;
        if (rayHit(game::vec(c.x, c.y, standZ + 0.2f), game::vec(c.x + dx * 8.f, c.y + dy * 8.f, standZ + 0.2f), &hit)) {
            const float d = std::hypot(hit.x - c.x, hit.y - c.y);
            const float back = std::max(0.f, d - 0.55f);
            *at = game::vec(c.x + dx * back, c.y + dy * back, standZ);
        } else {
            *at = c;
        }
    } else {
        if (!floorAt(at->x, at->y, floorZ + 1.4f, &z) || std::fabs(z - floorZ) > 0.5f) *at = c;
        at->z = standZ;
    }
    util::log("homes: job spot %.2f %.2f %.2f heading %.2f", at->x, at->y, at->z, *heading);
}
bool female(const Ped& p) { return PED::IS_PED_MALE(p) == FALSE; }
// Worker fiber: starts the first of the job's animations the game takes on this ped (PED_HAS_USE_SCENARIO_TASK; the "active in
// scenario" check stays 0 even while one plays). Returns the scenario playing, 0 if none.
uint32_t startChore(const Ped& who, const Chore& c) {
    for (uint32_t sc : c.scenarios) {
        if (!sc) continue;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(who, FALSE, TRUE);
        WAIT(250);
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(who, sc, -1, TRUE, 0, -1.0f, FALSE);
        WAIT(1200);
        const bool on = TASK::PED_HAS_USE_SCENARIO_TASK(who) != FALSE;
        util::log("homes: chore '%s' scenario %08X on %s: %s", c.name, sc, female(who) ? "a woman" : "a man", on ? "playing" : "refused");
        if (on) return sc;
    }
    return 0;
}
// The game hands some chores' tools over at the end (a mop, a squeegee: carried, with the game's "Drop" prompt): taken away.
void dropTools(const Ped& who) {
    for (int k = 0; k < 4; ++k) {
        Entity c = PED::_GET_FIRST_ENTITY_PED_IS_CARRYING(who);
        if (!game::exists(c)) return;
        util::log("homes: took away a carried %016llX", (unsigned long long)game::modelOf(c));
        PED::DETACH_CARRIABLE_ENTITY(c, FALSE, FALSE);
        WAIT(0);
        game::deleteEntity(c);
        WAIT(0);
    }
}
void endChore(const Ped& who) {
    TASK::CLEAR_PED_TASKS(who, TRUE, FALSE);  // the exit animation puts the tool away
    for (int k = 0; k < 16 && TASK::PED_HAS_USE_SCENARIO_TASK(who); ++k) WAIT(250);
    if (TASK::PED_HAS_USE_SCENARIO_TASK(who)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(who, FALSE, TRUE);
    WAIT(500);
    dropTools(who);
}
// Worker fiber: who does the chore at the spot for `secs` seconds (or until you walk off). True if it ran to the end.
bool doChore(const Ped& who, const Chore& c, Vector3 at, float heading, double secs, bool isPlayer) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(who, at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(who, heading);
    startChore(who, c);
    const double end = util::now() + secs;
    while (util::now() < end) {
        WAIT(250);
        if (!game::exists(who)) return false;
        if (isPlayer && game::dist(game::coords(who), at) > 3.0f) { util::notify("Repair stopped"); return false; }
    }
    endChore(who);
    return true;
}
int nextTask(const Home& h, int after) {
    const std::vector<Task> all = tasksOf(h);
    for (int k = 0; k < int(all.size()); ++k) if (k != after && !taskDone(h, k)) return k;
    return -1;
}
// The partner's job: one in another room when there is one (two people don't share a corner).
int partnerTask(const Home& h, int mine) {
    const std::vector<Task> all = tasksOf(h);
    int any = -1;
    for (int k = 0; k < int(all.size()); ++k) {
        if (k == mine || taskDone(h, k)) continue;
        if (all[size_t(k)].room != all[size_t(mine)].room) return k;
        if (any < 0) any = k;
    }
    return any;
}
// Where a job's tool stands (the spots list checks it's open floor inside the house): the job is done there. A wall job
// faces the nearest wall within 1.6 m and stands 0.55 m from it. False when the tool has no spot yet.
std::map<std::string, std::vector<std::pair<int, Vector3>>> g_jobSpots;  // home id -> (task, where its tool stands)
bool toolSpot(const Home& h, const Task& t, int ti, Vector3* at, float* heading) {
    const auto it = g_jobSpots.find(h.id);
    if (it == g_jobSpots.end()) return false;
    for (const auto& j : it->second) {
        if (j.first != ti) continue;
        *at = j.second;
        *heading = float(ti) * 1.3f;
        // Clean the windows faces a window (2026-12-19): the nearest wall was often a painting or a plain wall, the probes
        // below don't see glass. The nearest pane within 3.5 m with floor in front of it; else the nearest wall, as before.
        if (std::string(kChores[t.chore].name) == "Clean the windows") {
            float best = 3.5f, bdx = 0, bdy = 0, ba = 0;
            for (int k = 0; k < 24; ++k) {
                const float a = float(k) * 0.2618f, dx = -std::sin(a), dy = std::cos(a);
                const float d = glassAlong(game::vec(at->x, at->y, at->z + 0.3f), game::vec(at->x + dx * 3.5f, at->y + dy * 3.5f, at->z + 0.3f));
                if (d < 0.f || d >= best) continue;
                float fz = 0.f;
                const float back = std::max(0.f, d - 0.55f);
                if (!floorAt(at->x + dx * back, at->y + dy * back, at->z + 0.4f, &fz) || std::fabs(fz - (at->z - 1.f)) > 0.4f) continue;
                best = d, bdx = dx, bdy = dy, ba = a;
            }
            if (best < 3.5f) {
                at->x += bdx * std::max(0.f, best - 0.55f), at->y += bdy * std::max(0.f, best - 0.55f), *heading = ba;
                util::log("homes: window %.1f m away, heading %.2f", best, ba);
                return true;
            }
            util::log("homes: no window near the trolley; the nearest wall");
        }
        if (kChores[t.chore].wall) {
            float best = 1.6f, bdx = 0, bdy = 0;
            for (int k = 0; k < 16; ++k) {
                const float a = float(k) * 0.3927f, dx = -std::sin(a), dy = std::cos(a);
                // a wall is tall: hit at chest and at head height about as far (a trailer's walls are objects, so these see objects too)
                Vector3 lo, hi;
                if (!anyHit(game::vec(at->x, at->y, at->z + 0.2f), game::vec(at->x + dx * 1.6f, at->y + dy * 1.6f, at->z + 0.2f), &lo) ||
                    !anyHit(game::vec(at->x, at->y, at->z + 0.7f), game::vec(at->x + dx * 1.6f, at->y + dy * 1.6f, at->z + 0.7f), &hi)) continue;
                const float d = std::hypot(lo.x - at->x, lo.y - at->y);
                if (std::fabs(std::hypot(hi.x - at->x, hi.y - at->y) - d) > 0.25f) continue;
                if (d < best) best = d, bdx = dx, bdy = dy, *heading = a;
            }
            if (best < 1.6f) at->x += bdx * (best - 0.55f), at->y += bdy * (best - 0.55f);
        }
        return true;
    }
    return false;
}
void startRepair(int hi, int ti) {
    jobs::post("repair", [hi, ti] {
        Home& h = g_homes[size_t(hi)];
        const std::vector<Task> all = tasksOf(h);
        if (ti < 0 || ti >= int(all.size())) return;
        Vector3 at; float hd;
        if (!toolSpot(h, all[size_t(ti)], ti, &at, &hd)) {
            spotOf(h, all[size_t(ti)], ti, &at, &hd);
            at.z = jobStandZ(at.z - 0.05f, game::coords(game::me()).z);  // a ped's position is its hips
            fitSpot(h, all[size_t(ti)], &at, &hd);
        }
        // your partner takes another job at the same time, when home with you
        const int pt = partnerNear() ? partnerTask(h, ti) : -1;
        if (pt >= 0) {
            const Ped p = partnerPed(false);
            Vector3 pa; float ph;
            if (!toolSpot(h, all[size_t(pt)], pt, &pa, &ph)) {
                spotOf(h, all[size_t(pt)], pt, &pa, &ph);
                pa.z = at.z;
                fitSpot(h, all[size_t(pt)], &pa, &ph);
            }
            if (game::dist(pa, at) < 1.5f) {  // same corner: step aside along the wall
                const float sx = std::cos(ph), sy = std::sin(ph);
                pa.x += sx * 1.6f, pa.y += sy * 1.6f;
            }
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, pa, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(p, ph);
            ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
            startChore(p, kChores[all[size_t(pt)].chore]);
            util::notify("%s: %s", partnerName().c_str(), kChores[all[size_t(pt)].chore].name);
        }
        util::notify("%s (room %d)", kChores[all[size_t(ti)].chore].name, all[size_t(ti)].room + 1);
        const bool ok = doChore(game::me(), kChores[all[size_t(ti)].chore], at, hd, 14.0, true);
        if (pt >= 0) {
            const Ped p = partnerPed(false);
            if (game::exists(p)) {
                endChore(p);
                TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(p, game::me(), game::vec(-1.0f, -0.6f, 0.f), 1.0f, -1, 0.75f, TRUE, FALSE, FALSE, FALSE, FALSE);
            }
            if (ok) markDone(h, pt);
        }
        if (ok) { markDone(h, ti); util::notify("Done. %s is at %d%%", h.label.c_str(), condition(h)); }
        ui::refresh();
    });
}

// ---- furniture ----
bool makePiece(Piece* p, std::string* why) {
    if (!game::loadModel(p->key, 8000)) { *why = "the game has no model of that name"; return false; }
    Entity e;
    const bool ok = vspawn::object(p->key, p->at, &e, why);
    game::releaseModel(p->key);
    if (!ok) return false;
    parts::made(e.a, e.b, p->key);
    ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
    ENTITY::SET_ENTITY_HEADING(e, p->heading);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    if (p->tint > 0) OBJECT::SET_OBJECT_TINT_INDEX(e, p->tint), ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, 0);
    p->e = e;
    return true;
}
// Worker: piece nr of the list is made again where it is. The list can change while the game makes it (you sell something, a preview goes),
// so nothing here points into it across the wait: the piece is looked up again. False: not made, or it's no longer yours.
Piece* pieceNr(unsigned nr) { for (Piece& p : g_pieces) if (p.nr == nr) return &p; return nullptr; }
bool comeBack(unsigned nr, std::string* why) {
    const Piece* const was = pieceNr(nr);
    if (!was) { *why = "it's gone"; return false; }
    if (game::exists(was->e)) return true;
    Piece c = *was;
    if (!makePiece(&c, why)) return false;
    Piece* const q = pieceNr(nr);
    if (!q || game::exists(q->e)) { game::deleteEntity(c.e); *why = "it's gone"; return q != nullptr; }
    q->e = c.e;
    if (q->at.x != c.at.x || q->at.y != c.at.y || q->at.z != c.at.z) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(q->e, q->at, FALSE, FALSE, FALSE, 0.f);
    if (q->heading != c.heading) ENTITY::SET_ENTITY_HEADING(q->e, q->heading);
    return true;
}
Vector3 floorAhead(float ahead) {
    Vector3 at = game::offset(game::me(), 0.f, ahead, 0.f);
    float z = 0;
    const Vector3 me = game::coords(game::me());
    at.z = game::groundZ(at, &z) && std::fabs(z - me.z) < 2.f ? z : me.z - 1.f;
    return at;
}
Piece* selPiece() { return g_selPiece >= 0 && g_selPiece < int(g_pieces.size()) ? &g_pieces[size_t(g_selPiece)] : nullptr; }
void putPiece(Piece* p) {
    if (game::exists(p->e)) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p->e, p->at, FALSE, FALSE, FALSE, 0.f); ENTITY::SET_ENTITY_HEADING(p->e, p->heading); }
    saveFurniture();
}
void buyPiece(const Furn f) {
    const int hi = homeYouAreIn();
    if (hi < 0 || !owned(g_homes[size_t(hi)])) return util::notify("Go inside one of your homes first");
    jobs::post("buy furniture", [f, hi] {
        std::string how;
        Piece p;
        p.home = g_homes[size_t(hi)].id, p.model = f.model, p.label = f.label, p.key = util::modelKey(f.model), p.price = f.price;
        p.at = floorAhead(g_ahead), p.heading = game::heading(game::me()) + 3.14159f;
        p.stored = true;  // into the home's storage: Rearrange House (the phone) puts it where you want it
        if (!game::loadModel(p.key, 8000)) return util::notify("%s: the game has no model of that name", f.label.c_str());
        game::releaseModel(p.key);
        if (!pay(f.price, &how)) return util::notify("%s", how.c_str());
        g_pieces.push_back(p);
        saveFurniture();
        util::notify("%s bought (%s, %s). It's in storage: open Rearrange House on the phone to place it", f.label.c_str(), money(f.price).c_str(), how.c_str());
        ui::refresh();
    });
}
// A flat piece (painting, frame, mirror) hung on the wall in front of you, at about eye height. False: no wall within
// 1.6 m, no room on it, or not a flat piece (then it goes on the floor as anything else).
bool hangAhead(Piece& p) {
    if (!hangable(p)) return false;
    const Ped me = game::me();
    Vector3 at, n;
    if (!wallOn(game::offset(me, 0.f, 0.f, 0.55f), game::offset(me, 0.f, 1.6f, 0.55f), p.e, &at, &n)) { g_wallWhy = "no wall in front of you"; return false; }
    Vector3 o;
    float hd = 0;
    for (const int side : {-1, 1}) {  // the game's frames face their model's -y / -x (seen 2026-12-16); else the side with room
        if (!hangSlide(p.key, at, n, side, p.e, 0.6f, &o, &hd)) continue;
        p.at = o, p.heading = hd;
        if (game::exists(p.e)) {
            ENTITY::DETACH_ENTITY(p.e, TRUE, FALSE);
            ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, o, FALSE, FALSE, FALSE, 0.f);
            ENTITY::SET_ENTITY_HEADING(p.e, hd);
            ENTITY::FREEZE_ENTITY_POSITION(p.e, TRUE);
        }
        return true;
    }
    return false;
}
// A hung piece turned round (its other face to the room), its back staying 1 cm off the same wall.
void turnRound(Piece& p) {
    if (!hangable(p) || !game::exists(p.e)) return;
    const Box b = modelBox(p.key);
    const float cs = std::cos(p.heading), sn = std::sin(p.heading);
    // the middle of the box in the world; turning about it by 180 degrees moves the origin to its mirror
    const float mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2;
    const Vector3 mid = game::vec(p.at.x + mx * cs - my * sn, p.at.y + mx * sn + my * cs, p.at.z);
    const float hd = p.heading + 3.14159265f;
    const float c2 = std::cos(hd), s2 = std::sin(hd);
    // (a box turned half round about its own middle fills the same space: the back stays 1 cm off the wall)
    const Vector3 o = game::vec(mid.x - (mx * c2 - my * s2), mid.y - (mx * s2 + my * c2), p.at.z);
    p.at = o, p.heading = hd;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, o, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(p.e, hd);
    saveFurniture();
    util::notify("%s turned round", p.label.c_str());
}
// Picking a piece up: it's held in front of you while you walk; Put Down sets it on the floor where you stand.
// ---- things standing on a piece go with it (2026-12-16): a lamp on a table, a vase on a dresser ----
// Riders: pieces of yours standing on the one picked up, attached to it while it moves, set down where they end up.
struct Rider { int k; uint64_t key; Vector3 local; float dh; };  // where it sits in the carrier's own axes
std::vector<Rider> g_riders;
int g_ridersOf = -1;
// q stands on p: its bottom within 6 cm of p's top, its middle over p's top (in p's own axes, 2 cm in from the edge). Or
// it's in p: on a chair's seat or a cupboard's shelf, lower than p's top but well off its bottom (a chair pushed in under
// a table stands on the floor and stays), and no bigger than p.
bool standsOn(const Piece& q, const Piece& p) {
    const Box bp = modelBox(p.key), bq = modelBox(q.key);
    if (!bp.ok || !bq.ok || bp.z1 - bp.z0 < 0.2f) return false;  // a rug holds nothing up
    const float top = p.at.z + bp.z1, base = q.at.z + bq.z0;
    const bool in = base < top && base > p.at.z + bp.z0 + 0.15f && bq.x1 - bq.x0 < 0.9f && bq.y1 - bq.y0 < 0.9f &&
                    (bq.x1 - bq.x0) * (bq.y1 - bq.y0) < 0.8f * (bp.x1 - bp.x0) * (bp.y1 - bp.y0);
    if (!in && std::fabs(base - top) > 0.06f) return false;
    const float cq = std::cos(q.heading), sq = std::sin(q.heading);
    const float mx = (bq.x0 + bq.x1) / 2, my = (bq.y0 + bq.y1) / 2;
    const float wx = q.at.x + mx * cq - my * sq - p.at.x, wy = q.at.y + mx * sq + my * cq - p.at.y;
    const float cp = std::cos(p.heading), sp = std::sin(p.heading);
    const float lx = wx * cp + wy * sp, ly = -wx * sp + wy * cp;
    return lx > bp.x0 + 0.02f && lx < bp.x1 - 0.02f && ly > bp.y0 + 0.02f && ly < bp.y1 - 0.02f;
}
// from/fromHd: where the carrier stood when q was on it, if it has moved since (the house's things are taken over a few
// frames after their table is picked up, and by then it follows the crosshair)
void attachRider(int carrier, int k, const Vector3* from = nullptr, float fromHd = 0.f) {
    if (carrier < 0 || k < 0 || carrier >= int(g_pieces.size()) || k >= int(g_pieces.size()) || k == carrier) return;
    Piece& p = g_pieces[size_t(carrier)];
    Piece& q = g_pieces[size_t(k)];
    if (!game::exists(p.e) || !game::exists(q.e)) return;
    const Vector3 pa = from ? *from : p.at;
    const float ph = from ? fromHd : p.heading;
    const float dx = q.at.x - pa.x, dy = q.at.y - pa.y, cp = std::cos(ph), sp = std::sin(ph);
    const Vector3 local = game::vec(dx * cp + dy * sp, -dx * sp + dy * cp, q.at.z - pa.z);
    ENTITY::FREEZE_ENTITY_POSITION(q.e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(q.e, FALSE, FALSE, FALSE);
    ENTITY::ATTACH_ENTITY_TO_ENTITY(q.e, p.e, -1, local, game::vec(0.f, 0.f, (q.heading - ph) * 57.29578f), FALSE, FALSE, FALSE, FALSE, 2);
    g_riders.push_back({k, q.key, local, q.heading - ph});
}
// Your pieces standing on piece k (and on those, a tray on a table: up to 3 deep) ride on it from now on
void gatherRiders(int k) {
    g_riders.clear(), g_ridersOf = k;
    if (k < 0 || k >= int(g_pieces.size())) return;
    std::vector<int> under{k};
    for (size_t u = 0; u < under.size() && u < 12; ++u)
        for (size_t j = 0; j < g_pieces.size(); ++j) {
            const Piece& q = g_pieces[j];
            if (int(j) == k || q.stored || !game::exists(q.e) || q.home != g_pieces[size_t(k)].home) continue;
            if (std::find(under.begin(), under.end(), int(j)) != under.end()) continue;
            if (standsOn(q, g_pieces[size_t(under[u])])) attachRider(k, int(j)), under.push_back(int(j));
        }
    if (!g_riders.empty()) util::log("homes: %zu thing(s) on %s go with it", g_riders.size(), g_pieces[size_t(k)].label.c_str());
}
// The riders set down on the carrier where it now stands (its at / heading set), or put away with it (store)
void releaseRiders(bool store) {
    int n = 0;
    const bool haveCarrier = g_ridersOf >= 0 && g_ridersOf < int(g_pieces.size());
    const Piece c = haveCarrier ? g_pieces[size_t(g_ridersOf)] : Piece{};
    const float cs = std::cos(c.heading), sn = std::sin(c.heading);
    for (const Rider& r : g_riders) {
        if (r.k < 0 || r.k >= int(g_pieces.size()) || g_pieces[size_t(r.k)].key != r.key) continue;
        Piece& q = g_pieces[size_t(r.k)];
        if (!game::exists(q.e)) continue;
        ENTITY::DETACH_ENTITY(q.e, FALSE, FALSE);
        if (store || !haveCarrier) {
            game::deleteEntity(q.e);
            q.e = Entity{}, q.stored = true;
        } else {
            q.at = game::vec(c.at.x + r.local.x * cs - r.local.y * sn, c.at.y + r.local.x * sn + r.local.y * cs, c.at.z + r.local.z);
            q.heading = c.heading + r.dh;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(q.e, q.at, FALSE, FALSE, FALSE, 0.f);
            ENTITY::SET_ENTITY_HEADING(q.e, q.heading);
            ENTITY::SET_ENTITY_COLLISION(q.e, TRUE, TRUE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(q.e, TRUE);
        }
        ++n;
    }
    g_riders.clear(), g_ridersOf = -1;
    if (n) saveFurniture();
}

void pickUp(int i) {
    jobs::post("pick up", [i] {
        if (i < 0 || i >= int(g_pieces.size())) return;
        Piece& p = g_pieces[size_t(i)];
        if (!game::exists(p.e)) return util::notify("That piece isn't here");
        const Ped me = game::me();
        ENTITY::FREEZE_ENTITY_POSITION(p.e, FALSE);
        ENTITY::SET_ENTITY_COLLISION(p.e, FALSE, FALSE, FALSE);
        alignas(16) float mn[8] = {}, mx[8] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, p.key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
        float half = std::max(std::fabs(mn[1]), std::fabs(mx[1]));
        if (!std::isfinite(half) || half < 0.1f || half > 4.f) half = 0.6f;
        ENTITY::ATTACH_ENTITY_TO_ENTITY(p.e, me, -1, game::vec(0.f, 0.45f + half, -0.45f), game::vec(0.f, 0.f, 180.f), FALSE, FALSE, FALSE, FALSE, 2);
        const uint32_t carry = uint32_t(g_ini.geti("carry_scenario", 0));
        if (carry) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, carry, -1, TRUE, 0, -1.0f, FALSE);
        g_carrying = i;
        gatherRiders(i);
        if (!g_riders.empty()) util::notify("Carrying %s and what's on it: walk to where it goes, then Put Down", p.label.c_str());
        else util::notify("Carrying %s: walk to where it goes, then Put Down", p.label.c_str());
        ui::refresh();
    });
}
void putDown() {
    jobs::post("put down", [] {
        if (g_carrying < 0 || g_carrying >= int(g_pieces.size())) return;
        Piece& p = g_pieces[size_t(g_carrying)];
        if (game::exists(p.e) && hangAhead(p)) {  // facing a wall with a painting: it goes on the wall
            releaseRiders(false);
            ENTITY::RESET_ENTITY_ALPHA(p.e);
            TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
            g_selPiece = g_carrying, g_carrying = -1;
            saveFurniture();
            util::notify("%s hung on the wall", p.label.c_str());
            return ui::refresh();
        }
        if (game::exists(p.e)) {
            // set down where it's held, on the floor; slid up to a metre to clear walls and other furniture
            Vector3 at = game::coords(p.e);
            float fz = 0;
            const Vector3 me = game::coords(game::me());
            at.z = floorAt(at.x, at.y, me.z + 0.3f, &fz) && std::fabs(fz - (me.z - 1.f)) < 1.2f ? fz : floorAhead(1.0f).z;
            const float hd = game::heading(p.e);
            const Home* in = nullptr;
            for (const Home& h : g_homes) if (h.id == p.home) in = &h;
            if (!nearestRoom(p.key, &at, hd, p.e, 1.05f, in)) {
                if (!g_noRoomWhy.empty()) util::notify("Not here: %s", g_noRoomWhy.c_str());
                else util::notify("No room here for %s: walk to a clearer spot", p.label.c_str());
                return;
            }
            ENTITY::DETACH_ENTITY(p.e, TRUE, FALSE);
            ENTITY::RESET_ENTITY_ALPHA(p.e);
            ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, FALSE);
            p.at = at;
            p.heading = hd;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, p.at, FALSE, FALSE, FALSE, 0.f);
            ENTITY::SET_ENTITY_HEADING(p.e, p.heading);
            ENTITY::FREEZE_ENTITY_POSITION(p.e, TRUE);
        }
        const size_t riders = g_riders.size();
        releaseRiders(false);
        TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
        g_selPiece = g_carrying;
        g_carrying = -1;
        saveFurniture();
        if (riders) util::notify("%s put down, with what was on it", p.label.c_str());
        else util::notify("%s put down", p.label.c_str());
        ui::refresh();
    });
}

// ---- sleeping, the safe ----
void sleepHere() {
    jobs::post("sleep", [] {
        const Ped me = game::me();
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        WAIT(250);
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, 0xCFA764BCu, -1, TRUE, 0, -1.0f, FALSE);  // Ground Sleep Pillow
        WAIT(1200);
        util::log("homes: sleep scenario %s", TASK::PED_HAS_USE_SCENARIO_TASK(me) ? "playing" : "refused");
        WAIT(4000);
        CLOCK::ADD_TO_CLOCK_TIME(8, 0, 0);
        ENTITY::SET_ENTITY_HEALTH(me, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE), Entity{}, FALSE, FALSE);
        PED::_RESTORE_PED_STAMINA(me, 100.f);
        WAIT(2000);
        TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
        const std::string rested = needs::slept(8, true);
        util::notify("Slept 8 hours. It's %02d:00%s", CLOCK::GET_CLOCK_HOURS(), rested.c_str());
    });
}
void safeMove(int hi, bool deposit) {
    jobs::post("safe", [hi, deposit] {
        Home& h = g_homes[size_t(hi)];
        const std::string key = "safe." + h.id;
        int64_t inSafe = _atoi64(g_ini.get(key, "0").c_str()), cash = 0;
        if (wallet::read(&cash) != wallet::Result::Ok) return util::notify("Your cash can't be read now");
        int64_t amt = kSafeValues[g_safeAmount];
        // Both ways through the game's own transactions where it can (v1.11): a hand-written number is kept only as the fallback.
        const bool game = wallet::debitSupported();
        if (deposit) {
            const int64_t most = game ? cash : cash - 1;  // the hand-written way can't empty the wallet (no cash item left to write)
            if (amt < 0) amt = most;
            amt = std::min(amt, most);
            if (amt <= 0) return util::notify("No cash to put in");
            const wallet::Result r = game ? wallet::debit(wallet::Bucket::Wallet, amt, nullptr, nullptr, true) : wallet::set(cash - amt);
            if (r != wallet::Result::Ok) return util::notify("Your cash couldn't be changed");
            inSafe += amt;
        } else {
            if (amt < 0) amt = inSafe;
            amt = std::min({amt, inSafe, wallet::kWalletCap - cash});
            if (amt <= 0) return util::notify(inSafe ? "Your wallet is full ($20,000)" : "The safe is empty");
            // The game's own pay-in (it works from $0 too); the hand-written way only when that can't run
            const wallet::Result r = game || cash <= 0 ? wallet::credit(game::me(), amt) : wallet::set(cash + amt);
            if (r != wallet::Result::Ok) return util::notify("Your cash couldn't be changed");
            inSafe -= amt;
        }
        g_ini.set(key, std::to_string(inSafe)), saveIni();
        util::notify("%s %s. In the safe: %s", deposit ? "Put in" : "Took out", money(amt).c_str(), money(inSafe).c_str());
        ui::refresh();
    });
}

// ---- buying and selling ----
void clearHomeThings(const std::string& id);  // its safe and job items, out of the world
// Two trailers are building sites inside: no bed, no seat, no kitchen (every trailer looked through, 2026-12-24). Real Estate says so before you pay.
bool bareInside(const Home& h) { return h.id == "Htw307inttrl2gfa" || h.id == "Hss40inttrl2gfa"; }
const char* notSold(const Home& h) { return h.gas ? "Not for sale: it's full of poison gas" : "Not for sale: a story mission takes place there"; }
void buy(int i, bool asFixer, bool loan = false) {
    jobs::post("buy home", [i, asFixer, loan] {
        Home& h = g_homes[size_t(i)];
        if (h.motel) return util::notify("Motel rooms aren't for sale");
        if (owned(h)) return util::notify("You own it already");
        if (h.mission) return util::notify("%s", notSold(h));
        if (asFixer && economy::justFlipped(h.id)) return util::notify("It was just fixed up: there's nothing left to repair. Buy it at the full price");
        boatNow(i);
        if (noRooms(i)) return util::notify("%s", notThere(i).c_str());  // nothing to go into: not a cent for it
        const int scale = economy::homePrices();  // read once: the setting can be changed while the bank answers
        const int64_t price = asFixer ? fixerPriceOf(h) : priceOf(h), now = loan ? economy::downPayment(price) : price;
        const std::string no = loan ? economy::cantBorrow(price) : std::string();
        if (!no.empty()) return util::notify("%s", no.c_str());
        std::string how;
        if (!pay(now, &how)) return util::notify("%s", how.c_str());
        if (loan) economy::borrow("home", h.id, h.label, price);
        if (scale != 100) g_ini.seti("scale." + h.id, scale);
        else g_ini.set("scale." + h.id, "");
        g_ini.seti("own." + h.id, 1);
        g_ini.set("paid." + h.id, std::to_string(price));
        if (asFixer) g_ini.seti("fixer." + h.id, 1), g_ini.seti("cond." + h.id, 35), g_ini.set("done." + h.id, "|");
        saveIni();
        dropBlip(h);
        updateBlips();
        phone::touch();
        if (loan) util::notify("You bought %s: %s down (%s) and %s a day for %d days", h.label.c_str(), money(now).c_str(), how.c_str(), money(economy::loanDaily("home", price)).c_str(), economy::loanDays("home"));
        else util::notify("You bought %s for %s (%s)%s", h.label.c_str(), money(price).c_str(), how.c_str(), asFixer ? ". It needs work: its tools are inside, use them to fix it up" : "");
        ui::refresh();
    });
}
// What a home's furniture adds to its sale: half of what it cost you (as The Sims' household value)
int64_t furnitureValue(const Home& h) {
    int64_t v = 0;
    for (const Piece& p : g_pieces) if (p.home == h.id && !p.house && !p.buying) v += p.price / 2;
    return v;
}
// What a home sells for (v1.19): 80% (or what the Economy page says) of today's price, less for one that still needs repairs, and half of what its furniture cost.
int64_t sellsFor(const Home& h) {
    const int part = fixer(h) ? 60 + 40 * std::clamp(condition(h) - 35, 0, 65) / 65 : 100;
    const int64_t v = priceOf(h) * economy::homeSale() / 100 * part / 100 / 100 * 100;
    return (h.gas ? std::max(v, int64_t(_atoi64(g_ini.get("paid." + h.id, "0").c_str()))) : v) + furnitureValue(h);  // (the gas house should never have been sold: all your money back)
}
void sell(int i) {
    jobs::post("sell home", [i] {
        Home& h = g_homes[size_t(i)];
        if (!owned(h)) return;
        const int64_t furn = furnitureValue(h), back = sellsFor(h);
        // A loan on it is paid off out of the sale and its safe; what they don't cover comes from you, or it can't be sold.
        const int64_t owe = economy::owes("home", h.id), left = back + _atoi64(g_ini.get("safe." + h.id, "0").c_str()) - owe;
        std::string how;
        if (left < 0 && !pay(-left, &how)) return util::notify("Can't sell %s: its loan is %s more than it brings in, and you can't cover that", h.label.c_str(), money(-left).c_str());
        if (party::hereId() == h.id) party::stop();
        livein::forget(h.id);
        if (!g_ini.get("done." + h.id).empty()) economy::noteFlip(h.id);  // bought as a fixer-upper, repaired or not
        for (size_t k = g_pieces.size(); k-- > 0;)
            if (g_pieces[k].home == h.id) { game::deleteEntity(g_pieces[k].e); g_pieces.erase(g_pieces.begin() + long(k)); }
        saveFurniture();
        const int64_t safe = _atoi64(g_ini.get("safe." + h.id, "0").c_str());
        for (const char* k : {"own.", "paid.", "scale.", "fixer.", "cond.", "done.", "safe.", "door.", "safeat.", "rent.", "ask.", "empty.", "late."}) g_ini.set(std::string(k) + h.id, "");
        saveIni();  // no longer yours before the money comes: it can't be sold twice
        if (owe > 0) economy::closeLoan("home", h.id);  // after the sale is on disk: a crash in between never leaves you a home with its loan gone
        const std::string where = left > 0 ? refund(left) : "to BuckMe";
        clearHomeThings(h.id);
        dropBlip(h);
        updateBlips();
        garages::homeSold(h.id);  // its garage, if it has one, goes with it
        g_selPiece = -1;
        util::notify("Sold %s: %s back %s%s%s", h.label.c_str(), money(back).c_str(), where.c_str(), furn ? util::fmt(", %s of it for the furniture", money(furn).c_str()).c_str() : "",
                     safe ? util::fmt(" (and %s from its safe)", money(safe).c_str()).c_str() : "");
        if (owe > 0) util::notify("%s of it paid off the loan", money(owe).c_str());
        phone::touch();
        ui::refresh();
    });
}

std::string photoOf(const Home& h) { return "phone\\homes\\" + h.id + ".jpg"; }
std::string kindLine(const Home& h) { return util::fmt("%s, %d room%s, %.0f m2, %s", h.kind.c_str(), h.rooms, h.rooms == 1 ? "" : "s", h.area, h.district.c_str()); }

// ---- pages ----
void homePage(ui::Menu& m) {
    if (g_cur < 0 || g_cur >= int(g_homes.size())) return;
    Home& h = g_homes[size_t(g_cur)];
    m.title = h.label;
    const int hi = g_cur;
    m.info("What It Is", kindLine(h), [hi] { return util::fmt("%d room%s, %.0f m2", g_homes[size_t(hi)].rooms, g_homes[size_t(hi)].rooms == 1 ? "" : "s", g_homes[size_t(hi)].area); }).photo(photoOf(h));
    m.info("Where", h.region, [hi] {
        const float d = game::dist(game::coords(game::me()), centre(g_homes[size_t(hi)]));
        return util::fmt("%s, %.1f km", g_homes[size_t(hi)].district.c_str(), d / 1000.f);
    });
    if (!owned(h)) {
        m.info("Price", "Paid from your pocket cash when it covers it, else from BuckMe.", [hi] { return money(priceOf(g_homes[size_t(hi)])); });
        m.info("Market", "What homes cost in this area against the usual.", [hi] { return economy::marketText(g_homes[size_t(hi)].district); });
        m.action("Look Inside", "Takes you inside to look around. Leave Home on the Homes page brings you back out.", [hi] { enter(hi, false); });
        m.action("Go To It", "Takes you outside it.", [hi] { leave(hi); });
        m.action("Buy", "Buy it, ready to move in.", [hi] { buy(hi, false); }).val([hi] { return money(priceOf(g_homes[size_t(hi)])); });
        if (economy::loansOn())
            m.action("Buy With A Loan", "A fifth now, the rest in daily payments at midnight.", [hi] { buy(hi, false, true); })
                .val([hi] { return money(economy::downPayment(priceOf(g_homes[size_t(hi)]))) + " down"; });
        if (g_fixers && !economy::justFlipped(h.id))
            m.action("Buy As A Fixer-Upper", "40% off, but it needs repairs: patching walls, shelves, mopping, sweeping, windows. Done room by room with "
                     "the game's own work animations, on your own or with your partner (Homes > Repairs).", [hi] { buy(hi, true); })
                .val([hi] { return money(fixerPriceOf(g_homes[size_t(hi)])); });
        return;
    }
    m.action("Go Home", "Takes you inside.", [hi] { enter(hi, false); });
    m.action("Go Outside", "Takes you out the front.", [hi] { leave(hi); });
    if (fixer(h)) m.link("Repairs", g_repairs, "What still needs doing.", [hi] { g_cur = hi; }).val([hi] { return util::fmt("%d%%", condition(g_homes[size_t(hi)])); });
    m.link("Furniture", g_furniture, "Buy, place, move and sell furniture here.", [hi] { g_cur = hi; });
    m.link("Safe", g_safe, "Cash kept here is safe from the police and from dying.", [hi] { g_cur = hi; })
        .val([hi] { return money(_atoi64(g_ini.get("safe." + g_homes[size_t(hi)].id, "0").c_str())); });
    m.action("Set Front Door Here", "Stand outside where you want to come out (by the front door, the driveway...) and press this.", [hi] {
        Home& hh = g_homes[size_t(hi)];
        const Vector3 me = game::coords(game::me());
        if (game::dist(me, hh.origin) > 80.f) return util::notify("Stand outside the home first");
        g_ini.set("door." + hh.id, util::fmt("%.2f,%.2f,%.2f,%.3f", me.x, me.y, me.z, game::heading(game::me()))), saveIni();
        util::notify("Front door set");
    });
    m.action("Sell", "Sells it for 80% of today's price, less while it needs repairs, and half of what its furniture cost (to BuckMe); cash left in its safe comes too. A loan on it is paid off first. Press twice.", [hi] {
        static double armed = 0;
        if (util::now() - armed > 4.0) { armed = util::now(); return util::notify("Press Sell again to sell %s", g_homes[size_t(hi)].label.c_str()); }
        armed = 0;
        sell(hi);
    });
}

}  // namespace

int buildMenu() {
    g_main = ui::create("Homes", "homes");
    g_home = ui::create("Home", "homes");
    g_mine = ui::create("My Homes", "homes");
    g_sale = ui::create("Homes For Sale", "homes");
    g_district = ui::create("Homes For Sale", "homes");
    g_repairs = ui::create("Repairs", "homes");
    g_furniture = ui::create("Furniture", "homes");
    g_shop = ui::create("Furniture Shop", "homes");
    g_shopCat = ui::create("Furniture Shop", "homes");
    g_safe = ui::create("Safe", "homes");

    ui::get(g_main).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        if (g_homes.empty()) { m.info("No homes list", "ViceLiving\\homes.txt is missing: run character-creator\\homes\\make_data.py."); return; }
        const int in = homeYouAreIn();
        const Vector3 me = game::coords(game::me());
        if (in >= 0 && owned(g_homes[size_t(in)])) {
            const int hi = in;
            m.info("You're Home", g_homes[size_t(in)].label, [hi] { return g_homes[size_t(hi)].label; });
            m.action("Sleep", "Lie down and sleep 8 hours: health and stamina back.", [] { sleepHere(); });
            if (fixer(g_homes[size_t(in)])) m.link("Repairs", g_repairs, "What still needs doing here.", [hi] { g_cur = hi; }).val([hi] { return util::fmt("%d%%", condition(g_homes[size_t(hi)])); });
            m.link("Furniture", g_furniture, "Buy, place, move and sell furniture here.", [hi] { g_cur = hi; });
            m.link("Safe", g_safe, "Cash kept here.", [hi] { g_cur = hi; });
            m.action(util::fmt("Bring %s Home", partnerName().c_str()), "Your partner comes in and stays with you; helps with repairs.", [] {
                jobs::post("partner", [] { const Ped p = partnerPed(true);
                util::notify(game::exists(p) ? "%s is here" : "%s can't come now: the game keeps the other lead out of the world in free roam", partnerName().c_str()); });
            });
            m.action("Leave Home", "Out the front door.", [hi] { leave(hi); });
        } else if (in >= 0) {
            const int hi = in;
            m.info("Looking Around", g_homes[size_t(in)].label, [hi] { return money(priceOf(g_homes[size_t(hi)])); });
            m.link("About This Home", g_home, "Price, buying.", [hi] { g_cur = hi; });
            m.action("Leave", "Back outside.", [hi] { leave(hi); });
        } else {
            float d = 0;
            const int nh = nearestHome(me, true, &d);
            if (nh >= 0 && d < 45.f) {
                const int hi = nh;
                m.action("Go Inside " + g_homes[size_t(nh)].label, "You're at your home: in you go.", [hi] { enter(hi, true); });
            }
            const int sale = nearestHome(me, false, &d);
            if (sale >= 0 && d < 45.f && forSale(g_homes[size_t(sale)])) {
                const int hi = sale;
                m.link("For Sale Here: " + g_homes[size_t(sale)].label, g_home, "The home you're next to is for sale.", [hi] { g_cur = hi; })
                    .val([hi] { return money(priceOf(g_homes[size_t(hi)])); });
            }
        }
        int n = 0;
        for (const Home& h : g_homes) n += owned(h);
        m.link("My Homes", g_mine, "The homes you own.").val([n] { return std::to_string(n); });
        m.link("Homes For Sale", g_sale, "Every home with a finished inside that no mission uses, by area.").val([] {
            int k = 0;
            for (const Home& h : g_homes) k += forSale(h);
            return std::to_string(k);
        });
        m.toggle("Show Homes For Sale On The Map", &g_showForSale, "Puts every home for sale on the map and minimap.", [] {
            g_ini.seti("show_for_sale", g_showForSale ? 1 : 0), saveIni(), updateBlips();
        });
        m.toggle("Fixer-Uppers", &g_fixers, "Offer homes for 40% off when you're happy to repair them yourself.", [] { g_ini.seti("fixer_uppers", g_fixers ? 1 : 0), saveIni(); });
    };
    ui::get(g_home).rebuild = homePage;
    // Phone (2026-12-15): the Real Estate app. Your homes, the areas, then every listing with its photo, cheapest first.
    g_phoneRE = ui::create("Real Estate", "homes");
    ui::get(g_phoneRE).rebuild = [](ui::Menu& m) {
        if (!g_loaded) load();
        int n = 0;
        for (const Home& h : g_homes) n += owned(h);
        m.link("My Homes", g_mine, "The homes you own: go home, furniture, the safe.").val([n] { return std::to_string(n); });
        m.link("Browse By Area", g_sale, "Every listing, area by area.");
        std::vector<int> idx;
        for (int i = 0; i < int(g_homes.size()); ++i)
            if (forSale(g_homes[size_t(i)])) idx.push_back(i);
        std::sort(idx.begin(), idx.end(), [](int a, int b) { return g_homes[size_t(a)].price < g_homes[size_t(b)].price; });
        for (int i : idx) {
            const Home& h = g_homes[size_t(i)];
            m.link(h.label, g_home, kindLine(h), [i] { g_cur = i; }).val([i] { return money(priceOf(g_homes[size_t(i)])); }).photo(photoOf(h));
        }
    };
    ui::get(g_mine).rebuild = [](ui::Menu& m) {
        bool any = false;
        for (int i = 0; i < int(g_homes.size()); ++i) {
            if (!owned(g_homes[size_t(i)])) continue;
            any = true;
            m.link(g_homes[size_t(i)].label, g_home, kindLine(g_homes[size_t(i)]), [i] { g_cur = i; }).photo(photoOf(g_homes[size_t(i)]));
        }
        if (!any) m.info("None yet", "Buy one in Homes For Sale.");
    };
    ui::get(g_sale).rebuild = [](ui::Menu& m) {
        std::vector<std::pair<std::string, int>> ds;
        for (const Home& h : g_homes) {
            if (!forSale(h)) continue;
            auto it = std::find_if(ds.begin(), ds.end(), [&](const auto& p) { return p.first == h.district; });
            if (it == ds.end()) ds.push_back({h.district, 1}); else ++it->second;
        }
        std::sort(ds.begin(), ds.end());
        for (const auto& d : ds) {
            const std::string name = d.first;
            m.link(name, g_district, util::fmt("%d homes for sale.", d.second), [name] { g_curDistrict = name; }).val([d] { return std::to_string(d.second); });
        }
    };
    ui::get(g_district).rebuild = [](ui::Menu& m) {
        m.title = g_curDistrict;
        for (int i = 0; i < int(g_homes.size()); ++i) {
            const Home& h = g_homes[size_t(i)];
            if (!forSale(h) || h.district != g_curDistrict) continue;
            m.link(h.label, g_home, kindLine(h), [i] { g_cur = i; }).val([i] { return money(priceOf(g_homes[size_t(i)])); }).photo(photoOf(h));
        }
    };
    ui::get(g_repairs).rebuild = [](ui::Menu& m) {
        if (g_cur < 0) return;
        Home& h = g_homes[size_t(g_cur)];
        const int hi = g_cur;
        m.title = "Repairs: " + h.label;
        m.info("Condition", "Goes up with each job done. At 100% the home is finished.", [hi] { return util::fmt("%d%%", condition(g_homes[size_t(hi)])); });
        if (!fixer(h)) { m.info("Nothing to fix", "This home is in good shape."); return; }
        if (homeYouAreIn() != hi) { m.action("Go Home", "Repairs are done inside.", [hi] { enter(hi, false); }); return; }
        m.action("Do The Next Job", util::fmt("Starts the next unfinished job (about 15 s; walk off to stop). With %s home, they take another job at the same time.",
                 partnerName().c_str()), [hi] { const int t = nextTask(g_homes[size_t(hi)], -1); if (t < 0) return util::notify("Nothing left"); startRepair(hi, t); });
        m.action(util::fmt("Bring %s Home", partnerName().c_str()), "Two pairs of hands: every job you start, they do one too.", [] {
            jobs::post("partner", [] { const Ped p = partnerPed(true); util::notify(game::exists(p) ? "%s is here" : "%s can't come now", partnerName().c_str()); });
        });
        const std::vector<Task> all = tasksOf(h);
        for (int k = 0; k < int(all.size()); ++k) {
            const int ti = k;
            m.action(util::fmt("Room %d: %s", all[size_t(k)].room + 1, kChores[all[size_t(k)].chore].name), "Do this job now.", [hi, ti] { startRepair(hi, ti); })
                .val([hi, ti] { return taskDone(g_homes[size_t(hi)], ti) ? std::string("Done") : std::string(); });
        }
    };
    ui::get(g_furniture).rebuild = [](ui::Menu& m) {
        if (g_cur < 0) return;
        const int hi = g_cur;
        const Home& h = g_homes[size_t(g_cur)];
        m.title = "Furniture: " + h.label;
        if (homeYouAreIn() != hi) { m.action("Go Home", "Furniture is placed inside.", [hi] { enter(hi, false); }); return; }
        m.link("Furniture Shop", g_shop, util::fmt("%zu pieces from the game's own furniture, delivered in front of you.", g_furn.size()));
        m.real("Delivery Distance", &g_ahead, 0.8f, 6.f, 0.2f, "%.1f m", "How far in front of you new furniture is set down.");
        if (g_carrying >= 0) { m.action("Put Down", "Sets what you carry on the floor in front of you.", [] { putDown(); }); return; }
        m.action("Select Nearest", "Selects the piece of furniture closest to you.", [] {
            const Vector3 me = game::coords(game::me());
            float best = 1e9f;
            for (int i = 0; i < int(g_pieces.size()); ++i) {
                if (g_pieces[size_t(i)].home != g_homes[size_t(g_cur)].id) continue;
                const float d = game::dist(me, g_pieces[size_t(i)].at);
                if (d < best) best = d, g_selPiece = i;
            }
            ui::refresh();
        });
        if (Piece* p = selPiece()) {
            static float turn = 0, lift = 0, slide = 0, side = 0;
            m.info("Selected", "The rows below move this piece.", [] { Piece* q = selPiece(); return q ? q->label : std::string("-"); });
            m.action("Pick Up And Carry", "Pick it up and carry it to where you want it, then Put Down.", [] { pickUp(g_selPiece); });
            m.real("Turn", &turn, -180.f, 180.f, 5.f, "%.0f deg", "Turns it.", [] {
                if (Piece* q = selPiece()) { static float last = 0; q->heading += (turn - last) * 0.0174533f; last = turn; putPiece(q); } });
            m.real("Height", &lift, -1.f, 3.f, 0.05f, "%.2f m", "Raises or lowers it.", [] {
                if (Piece* q = selPiece()) { static float last = 0; q->at.z += lift - last; last = lift; putPiece(q); } });
            m.real("Slide Forward/Back", &slide, -3.f, 3.f, 0.05f, "%.2f m", "Moves it away from you or towards you.", [] {
                if (Piece* q = selPiece()) { static float last = 0; const float hd = game::heading(game::me()); q->at.x -= std::sin(hd) * (slide - last); q->at.y += std::cos(hd) * (slide - last); last = slide; putPiece(q); } });
            m.real("Slide Left/Right", &side, -3.f, 3.f, 0.05f, "%.2f m", "Moves it sideways.", [] {
                if (Piece* q = selPiece()) { static float last = 0; const float hd = game::heading(game::me()); q->at.x += std::cos(hd) * (side - last); q->at.y += std::sin(hd) * (side - last); last = side; putPiece(q); } });
            m.action("Sell Piece", "Takes it away for half what you paid.", [] {
                jobs::post("sell piece", [] {
                    if (Piece* q = selPiece()) {
                        refund(q->price / 2);
                        game::deleteEntity(q->e);
                        g_pieces.erase(g_pieces.begin() + g_selPiece);
                        g_selPiece = -1;
                        saveFurniture();
                        util::notify("Sold");
                        ui::refresh();
                    }
                });
            });
            (void)p;
        }
    };
    ui::get(g_shop).rebuild = [](ui::Menu& m) {
        for (int c = 0; c < int(g_furnCats.size()); ++c) {
            int n = 0;
            for (const Furn& f : g_furn) n += f.cat == g_furnCats[size_t(c)];
            m.link(g_furnCats[size_t(c)], g_shopCat, util::fmt("%d pieces.", n), [c] { g_curCat = c; ui::get(g_shopCat).filter.clear(); }).val([n] { return std::to_string(n); });
        }
    };
    ui::get(g_shopCat).rebuild = [](ui::Menu& m) {
        if (g_curCat < 0 || g_curCat >= int(g_furnCats.size())) return;
        m.title = g_furnCats[size_t(g_curCat)];
        m.action("Search...", "Find by name (sofa, bed, lamp, plant...).", [] {
            ui::textInput("Search furniture:", ui::get(g_shopCat).filter, [](const std::string& s) { ui::get(g_shopCat).filter = s; ui::refresh(); });
        }).val([] { return ui::get(g_shopCat).filter; });
        const std::string flt = util::lower(m.filter);
        for (const Furn& f : g_furn) {
            if (f.cat != g_furnCats[size_t(g_curCat)]) continue;
            if (!flt.empty() && util::lower(f.label).find(flt) == std::string::npos) continue;
            const Furn copy = f;
            m.action(f.label, "Buy it: delivered in front of you. Model " + f.model + ".", [copy] { buyPiece(copy); }).val([copy] { return money(copy.price); })
                .photo("phone\\furniture\\" + f.model + ".jpg");
        }
    };
    ui::get(g_safe).rebuild = [](ui::Menu& m) {
        if (g_cur < 0) return;
        const int hi = g_cur;
        m.title = "Safe: " + g_homes[size_t(hi)].label;
        m.info("In The Safe", "Kept here until you take it out, even if you die or get arrested.", [hi] { return money(_atoi64(g_ini.get("safe." + g_homes[size_t(hi)].id, "0").c_str())); });
        m.list("Amount", &g_safeAmount, kSafeAmounts, "How much the rows below move.");
        if (homeYouAreIn() != hi) { m.action("Go Home", "The safe is opened inside.", [hi] { enter(hi, false); }); return; }
        m.action("Put Cash In", "From your pocket into the safe.", [hi] { safeMove(hi, true); });
        m.action("Take Cash Out", "From the safe into your pocket (it holds at most $20,000).", [hi] { safeMove(hi, false); });
    };
    return g_main;
}

// Every half second: map blips, furniture you left come back when you're near.
void boatTick(double now);
void tick(double now) {
    if (now < g_next) return;
    g_next = now + 0.5;
    if (!g_loaded) load();
    boatTick(now);
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (g_partnerHome) {
        const Ped p = partnerPed(false);
        if (game::exists(p) && p != me && !ENTITY::IS_ENTITY_VISIBLE(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    }
    static double blipsAt = 0;
    if (now - blipsAt > 5.0) blipsAt = now, updateBlips(), sendMapSection(now);
    // Whoever bought the gas house in an earlier version hears it, a while after the start and each time they go in
    static double gasAt = now + 25.0;
    if (now > gasAt) {
        gasAt = now + 5.0;
        static bool told = false, in = false;
        for (const Home& h : g_homes) {
            if (!h.gas || !owned(h)) continue;
            const bool here = insideHome(h, game::coords(me));
            if (told && (!here || in)) { in = here; continue; }
            told = true, in = here;
            util::notify("%s is full of poison gas (it's the game's Fumigation House). Sell it in Real Estate: you get back all you paid", h.label.c_str());
            util::log("homes: %s: the gas house is yours: told", h.id.c_str());
        }
    }
    const Vector3 at = game::coords(me);
    // Your home is yours: passers-by the street put inside (population 1-5, GTA's random kinds) are sent off. Never a
    // story character, a scene's cast, your partner or anyone Kerosene made.
    static double strangersAt = 0;
    if (now - strangersAt > 2.0 && !jobs::busy()) {
        strangersAt = now;
        const int in = homeYouAreIn();
        if (in >= 0 && yours(g_homes[size_t(in)])) {
            for (Ped q : game::nearbyPeds(25.f, 24)) {
                if (!game::exists(q) || q == me || game::spawnedByKerosene(q) || !PED::IS_PED_HUMAN(q)) continue;
                const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(q);
                if (pc.valid() && PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc)) continue;
                const uint32_t pop = ENTITY::GET_ENTITY_POPULATION_TYPE(q);
                if (pop < 1 || pop > 5 || ENTITY::IS_ENTITY_A_MISSION_ENTITY(q)) continue;
                if (!insideHome(g_homes[size_t(in)], game::coords(q))) continue;
                util::log("homes: a stranger (population %u) inside %s sent off", pop, g_homes[size_t(in)].label.c_str());
                game::deleteEntity(q);
            }
        }
    }
    for (Piece& p : g_pieces) {
        if (!parts::settled()) break;
        if (p.stored || p.trying || now < p.next || game::exists(p.e) || game::dist(at, p.at) > 80.f) continue;
        p.trying = true, p.next = now + 15.0;
        const unsigned nr = p.nr;
        const std::shared_ptr<void> trying(nullptr, [nr](void*) { if (Piece* q = pieceNr(nr)) q->trying = false; });
        jobs::post("furniture back", [nr, trying] {
            const Piece* const was = pieceNr(nr);
            if (!was || was->stored) return;
            const std::string label = was->label;
            std::string why;
            if (!comeBack(nr, &why)) return util::log("homes: %s: %s", label.c_str(), why.c_str());
            Piece* const q = pieceNr(nr);
            if (q && q->stored) game::deleteEntity(q->e), q->e = Entity{};  // put in storage meanwhile
        });
        break;
    }
}


namespace build { void forgetHome(const std::string& id); std::string houseName(uint64_t key); }  // Rearrange House (below)

// ---- living in a home (2026-12-15): things in the house are used where they are, with D-pad right (E on a keyboard,
// which the game's own bindings give D-pad right). The phone apps only shop. Tap to use; some things also take a hold.
namespace {
enum class Use { DoorIn, DoorOut, Through, Checkin, Safe, Bed, Job, Piece, PutDown, HouseSeat, Wardrobe, Pet, BizDoor, Deliver, Activity, Partner, Racks };
struct Spot { Use kind; Vector3 at; float radius; int home, arg; std::string label, tap, hold; float heading = 0; bool seen = true; int piece = -1; Entity e{}; };
std::vector<Spot> g_spots;
double g_spotsAt = 0;
std::map<std::string, Entity> g_safes;          // home id -> its safe in the world
std::string g_jobSpotsDone;                     // the done list they were worked out for
struct Bed { Vector3 at; float heading; int piece; };
std::vector<Bed> g_beds;
// Beds and benches that are part of the building (v1.22: the old camper's table bench and bunk): there's no object to find, so their
// places are written down for the layout. ViceLiving\built-in.txt: layout|bed or seat|x|y|its top above the living room's floor|degrees in
// the layout: the way you face on a seat, the way a bed's head end points|where you stand x|y|name
struct BuiltIn { std::string design; bool bed = false; float x = 0, y = 0, up = 0, hd = 0, sx = 0, sy = 0; std::string name; };
std::vector<BuiltIn>& builtIns() {
    static std::vector<BuiltIn> v;
    static bool read = false;
    if (read) return v;
    read = true;
    for (const std::string& raw : util::readLines(util::dataDir() + L"built-in.txt")) {
        const auto f = util::split(raw, '|');
        if (raw.empty() || raw[0] == '#' || f.size() < 9) continue;
        auto n = [&](int k) { const float q = float(atof(f[size_t(k)].c_str())); return std::isfinite(q) ? q : 0.f; };
        v.push_back({util::lower(f[0]), f[1] == "bed", n(2), n(3), n(4), n(5) * 0.0174533f, n(6), n(7), f[8]});
    }
    if (!v.empty()) util::log("homes: %zu beds and benches that are part of a building", v.size());
    return v;
}
std::string layoutName(const Home& h) { return util::lower(h.design) + (h.id.find("bespoke") != std::string::npos ? "_bespoke" : ""); }
bool builtInHere(const BuiltIn& b, const Home& h) { return b.design == layoutName(h) || b.design == util::lower(h.design); }
Vector3 builtInAt(const BuiltIn& b, const Home& h) { return world(h, b.x, b.y, h.lz + b.up, turnSign(h)); }
Vector3 builtInStand(const BuiltIn& b, const Home& h) { return world(h, b.sx, b.sy, h.lz + 0.05f, turnSign(h)); }

// The piece set at `at` turned `hd` leaves the home's use spots free: where you arrive (the front door's spot inside),
// the safe and the floor in front of it, the fixer-upper's tools. self: the piece being placed (its own spots don't count).
bool keepsWayClear(uint64_t key, Vector3 at, float hd, int /*self*/) {
    const Box b = modelBox(key);
    if (!b.ok) return true;
    static const uint64_t safe = util::modelKey(kSafeName);
    const float cs = std::cos(hd), sn = std::sin(hd);
    for (const Spot& sp : g_spots) {
        float need = 0;
        const char* what = "";
        if (sp.kind == Use::DoorOut) need = 0.7f, what = "where you come in";
        else if (sp.kind == Use::Safe && key != safe) need = 0.9f, what = "the safe";  // (it isn't in its own way: turned on the spot)
        else if (sp.kind == Use::Job) need = 0.6f, what = "a repair job's tool";
        else continue;
        if (std::fabs(sp.at.z - (at.z + b.z0)) > 2.2f) continue;  // another floor
        // the spot in the piece's own axes, then its distance to the footprint
        const float dx = sp.at.x - at.x, dy = sp.at.y - at.y;
        const float lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;
        const float ex = std::max({b.x0 - lx, 0.f, lx - b.x1}), ey = std::max({b.y0 - ly, 0.f, ly - b.y1});
        if (std::hypot(ex, ey) < need) { g_noRoomWhy = std::string("it would block ") + what; return false; }
    }
    return true;
}
std::string g_bedsFor;
double g_bedsAt = 0;
std::map<std::string, Entity> g_jobItems;
bool g_working = false;                         // a job is under way: its item stays away  // "<home id>#<job>" -> its item
bool g_useWas = false;
double g_useSince = 0;
bool g_holdFired = false;
std::atomic<bool> g_freshPress{false};  // a press onKey saw begin (the frame lets its hold fire again)
double g_fadeUntil = 0, g_fadeStart = 0;

// Another mod's menu is open (Kerosene F4 / RB + left, Character Creator End / RB + right): they use the d-pad then.
// Asked through their exports, looked up again whenever the module changes: Insert reloads the mods, and the Kerosene that
// was running is unloaded a second or so later. A pointer kept from before then pointed into freed memory, and the first
// call after it killed Vice Living's script without a word (found 2026-12-18). The guard covers a call that lands mid-unload.
int askMenu(int (*f)()) {
#ifdef _MSC_VER
    __try { return f(); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
#else
    return f();
#endif
}
// Other menus say on ViceHook's event bus when they open and close: Kerosene 0.13.4 and newer (it has no KeroseneMenuOpen,
// that's our own fork's), and ViceHook's own ViceMenu. Without this, D-pad right in Kerosene's menu also pressed the prompt
// behind it (found 2026-12-23 with 0.14.5). Looked up while running: a ViceHook older than 0.12 has no bus.
std::atomic<bool> g_keroOpen{false}, g_viceOpen{false};
void onMenuEvent(const char* name, const char*, void* ctx) {
    const bool open = name && std::strstr(name, "menu_opened");
    if (static_cast<std::atomic<bool>*>(ctx)->exchange(open) != open) util::log("homes: %s (%s)", open ? "another menu is open: prompts wait" : "the other menu closed", name);
}
void watchMenus() {  // script thread, once
    static bool done = false;
    if (done) return;
    done = true;
    using Sub = int (*)(HMODULE, const char*, void (*)(const char*, const char*, void*), void*);
    Sub sub = nullptr;
    for (const wchar_t* n : {L"ViceHook.dll", L"ViceHook.asi"})
        if (HMODULE m = GetModuleHandleW(n); m && !sub) sub = reinterpret_cast<Sub>(reinterpret_cast<void*>(GetProcAddress(m, "eventSubscribe")));
    int ok = 0;
    if (sub) {
        ok += sub(g_module, "kerosene.menu_opened", onMenuEvent, &g_keroOpen) > 0;
        ok += sub(g_module, "kerosene.menu_closed", onMenuEvent, &g_keroOpen) > 0;
        ok += sub(g_module, "menu_opened", onMenuEvent, &g_viceOpen) > 0;
        ok += sub(g_module, "menu_closed", onMenuEvent, &g_viceOpen) > 0;
    }
    util::log("homes: other menus: %s", ok == 4 ? "they tell us when they open" : sub ? "the event bus said no" : "no event bus in this ViceHook");
}
bool otherMenuOpen() {
    static HMODULE km = nullptr, cm = nullptr;
    static int (*kero)() = nullptr, (*creator)() = nullptr;
    const HMODULE k = GetModuleHandleW(L"Kerosene.asi"), c = GetModuleHandleW(L"CharacterCreator.asi");
    if (k != km) g_keroOpen = false, km = k;
    kero = k ?  // looked up every time: another build of a mod can sit at the same address after a reload
                reinterpret_cast<int (*)()>(reinterpret_cast<void*>(GetProcAddress(k, "KeroseneMenuOpen"))) : nullptr;
    creator = c ? reinterpret_cast<int (*)()>(reinterpret_cast<void*>(GetProcAddress(c, "CreatorMenuOpen"))) : nullptr;
    // A menu that goes away while it's open never says it closed, so the note above goes with its module. ViceMenu has
    // no known file name here: its note only holds while the menu bus that told us is still the same one.
    static HMODULE bus = nullptr;
    HMODULE b = GetModuleHandleW(L"ViceHook.dll");
    if (!b) b = GetModuleHandleW(L"ViceHook.asi");
    if (b != bus) bus = b, g_viceOpen = false;
    return g_keroOpen || g_viceOpen || (kero && askMenu(kero)) || (creator && askMenu(creator));
}
// D-pad right, or E (the game's own binding for D-pad right). Not with LB or RB held (the mods' combos), not with Ctrl or
// Alt, not while the phone is out or another mod's menu is open.
std::atomic<bool> g_keyDown{false}, g_tapQueued{false}, g_shoulder{false};
std::atomic<double> g_keyDownAt{0};
bool useHeld() {
    util::Pad pad{};
    const bool havePad = util::padState(&pad);
    if (havePad && (pad.buttons & 0x0300)) return false;  // LB, RB
    const bool key = GetAsyncKeyState('E') < 0 && GetAsyncKeyState(VK_CONTROL) >= 0 && GetAsyncKeyState(VK_MENU) >= 0;
    if (!key && !(havePad && (pad.buttons & 0x0008))) return false;  // XINPUT_GAMEPAD_DPAD_RIGHT
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE)) return false;
    return !otherMenuOpen();
}
// The safe: against a wall of the first room, where you come in. Its place is kept, so it's always in the same spot.
bool safeSpot(Home& h, Vector3* at_, float* hd) {
    const std::string k = g_ini.get("safeat." + h.id);
    float x, y, z, a;
    if (!k.empty() && sscanf(k.c_str(), "%f,%f,%f,%f", &x, &y, &z, &a) == 4) { *at_ = game::vec(x, y, z), *hd = a; return true; }
    if (homeYouAreIn() != int(&h - &g_homes[0])) return false;  // worked out from inside, where the walls are streamed
    // By the way in: the nearest wall around where you come in, 1.5 to 5 m off, so it's in view when you arrive.
    const int sg = turnSign(h);
    const Vector3 in = inside(h, sg);
    const float standZ = jobStandZ(in.z - 0.05f, game::coords(game::me()).z);  // the way in's floor: not a stair you stand on
    float bestD = 1e9f, bestA = 0;
    Vector3 wall{};
    // nothing of the house's stands there (issue #13: Trailer 1's safe stood partly inside a table): straight down over its corners and middle
    auto taken = [standZ](float x, float y) {
        for (const auto& o : {std::pair<float, float>{0.f, 0.f}, {0.3f, 0.3f}, {0.3f, -0.3f}, {-0.3f, 0.3f}, {-0.3f, -0.3f}}) {
            Vector3 hit;
            if (rayHit17(game::vec(x + o.first, y + o.second, standZ + 0.7f), game::vec(x + o.first, y + o.second, standZ - 0.75f), &hit)) return true;
        }
        return false;
    };
    for (const bool clear : {true, false}) {  // a clear place first, else the nearest wall as before
    if (!clear && bestD < 100.f) break;
    for (int k = 0; k < 16; ++k) {
        const float a = float(k) * 0.3926991f;
        const float dx = -std::sin(a), dy = std::cos(a);
        Vector3 hit;
        if (!rayHit(game::vec(in.x, in.y, standZ + 0.1f), game::vec(in.x + dx * 5.f, in.y + dy * 5.f, standZ + 0.1f), &hit)) continue;
        const float d = std::hypot(hit.x - in.x, hit.y - in.y);
        if (d < 1.5f || d >= bestD) continue;
        // a wall, not a table: it is there at head height too
        if (!rayHit(game::vec(in.x, in.y, standZ + 0.9f), game::vec(in.x + dx * (d + 0.3f), in.y + dy * (d + 0.3f), standZ + 0.9f), nullptr)) continue;
        if (clear && taken(hit.x - dx * 0.45f, hit.y - dy * 0.45f)) continue;
        bestD = d, bestA = a, wall = hit;
    }
    }
    if (bestD > 100.f) return false;
    const float dx = -std::sin(bestA), dy = std::cos(bestA);
    Vector3 at = game::vec(wall.x - dx * 0.45f, wall.y - dy * 0.45f, standZ);
    float fz = standZ - 1.f;
    floorAt(at.x, at.y, standZ + 0.4f, &fz);
    at.z = fz;
    *at_ = at;
    *hd = bestA;  // its door (-y, as on all the game's furniture) towards the room
    g_ini.set("safeat." + h.id, util::fmt("%.2f,%.2f,%.2f,%.3f", at_->x, at_->y, at_->z, *hd)), saveIni();
    return true;
}
void takeThingsOut(const std::string& id) {  // its safe and its jobs' tools, out of the world: they come back where they belong
    auto s = g_safes.find(id);
    if (s != g_safes.end()) game::deleteEntity(s->second), g_safes.erase(s);
    for (auto it = g_jobItems.begin(); it != g_jobItems.end();)
        if (it->first.rfind(id + "#", 0) == 0) game::deleteEntity(it->second), it = g_jobItems.erase(it);
        else ++it;
    g_jobSpots.erase(id);
    g_jobSpotsDone.clear();
}
void clearHomeThings(const std::string& id) {  // sold: the house's own things are back in their places too
    build::forgetHome(id);
    takeThingsOut(id);
}
std::set<std::string> g_safePending;
void keepSafe(Home& h) {
    Entity& e = g_safes[h.id];
    if (game::exists(e) || g_safePending.count(h.id) || !parts::settled()) return;
    Vector3 at; float hd;
    if (!safeSpot(h, &at, &hd)) return;
    const uint64_t key = util::modelKey(kSafeName);
    g_safePending.insert(h.id);
    const std::shared_ptr<void> mark(nullptr, [id = h.id](void*) { g_safePending.erase(id); });
    jobs::post("safe", [key, at, hd, id = h.id, mark] {
        Entity& ee = g_safes[id];
        if (game::exists(ee)) return;
        if (!game::loadModel(key, 6000)) return util::log("homes: no safe model");
        Entity o;
        std::string why;
        const bool ok = vspawn::object(key, at, &o, &why);
        game::releaseModel(key);
        if (!ok) return util::log("homes: safe: %s", why.c_str());
        parts::made(o.a, o.b, key);
        ENTITY::SET_ENTITY_HEADING(o, hd);
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        ee = o;
    });
}
// Beds: ones you bought, and the home's own (the game's bed models within the home, found once you're in).
// A mattress without a bed's name: the run-down trailers' beds are a blue box with one of these on it (v1.22). Not the ones made to
// stand against a wall or folded.
const std::set<uint64_t>& mattressKeys() {
    static const std::set<uint64_t> keys = [] {
        std::set<uint64_t> k;
        for (const char* m : {"prefab_am_rubbish_mattress_single_01", "prefab_am_rubbish_mattress_queen_01", "prefab_am_rubbish_mattress_b_single_01", "prefab_am_rubbish_mattress_b_queen_01",
                              "prop_am_rub_mattress_01a", "prop_am_mattress_double_02a", "prop_am_ld_mattress_csc_mom_flip"})
            k.insert(util::modelKey(m));
        return k;
    }();
    return keys;
}
bool isBedModel(const std::string& m) {
    return (m.find("_bed_") != std::string::npos && m.find("dog_bed") == std::string::npos && m.find("crib") == std::string::npos) || mattressKeys().count(util::modelKey(m));
}
// Where to lie on a bed: its place, and for a mattress its middle, its own top (sleepInBed counts 0.55 up from a bed's place) and
// the way it's long (some lie across: 2.1 m along x).
Bed bedOf(const Entity& e, uint64_t key, int piece) {
    Bed b{game::coords(e), game::heading(e), piece};
    const Box m = mattressKeys().count(key) ? modelBox(key) : Box{};
    if (!m.ok) return b;
    const float mx = (m.x0 + m.x1) / 2, my = (m.y0 + m.y1) / 2, hd = b.heading;
    b.at.x += mx * std::cos(hd) - my * std::sin(hd), b.at.y += mx * std::sin(hd) + my * std::cos(hd), b.at.z += m.z1 - 0.55f;
    if (m.x1 - m.x0 > m.y1 - m.y0) b.heading += 1.5708f;
    return b;
}
void findBeds(int hi) {
    Home& h = g_homes[size_t(hi)];
    g_beds.clear();
    g_bedsFor = h.id;
    for (int k = 0; k < int(g_pieces.size()); ++k) {
        const Piece& p = g_pieces[size_t(k)];
        if (p.home == h.id && isBedModel(p.model) && game::exists(p.e)) g_beds.push_back(bedOf(p.e, p.key, k));
    }
    for (const BuiltIn& b : builtIns())
        if (b.bed && builtInHere(b, h)) {
            Vector3 at = builtInAt(b, h);
            at.z -= 0.55f;  // (sleepInBed counts from a bed's own middle)
            g_beds.push_back({at, layoutHeading(h, b.hd, turnSign(h)), -1});
        }
}
const std::set<uint64_t>& bedKeys();  // below
// The house's own beds near you, whatever lies on them and wherever you look (v1.22: a box and a TV on the mattress in the run-down trailers, or
// the angle in House 4, and there was no bed). Looked for twice a second at most, only within a few metres.
struct HouseBed { Entity e; uint64_t key; Vector3 mid; };
const std::vector<HouseBed>& houseBeds(double now, const Vector3& me, const Home& h) {
    static std::vector<HouseBed> beds;
    static std::vector<doors::PoolVeh> cand, found;  // the bed models of the house. The game's whole list is gone through a part at a time:
    static double at = -100, all = -100;             // all of it in one frame was a hitch every 3 s
    static uint32_t next = 0;
    static std::string home;
    const auto take = [&](const std::vector<doors::PoolVeh>& list) {
        for (const auto& o : list) if (bedKeys().count(o.model) && game::dist(o.at, me) < 40.f) found.push_back(o);  // (the whole house: a look takes some seconds)
    };
    if (home != h.id) {  // just in: all of it, once
        const double t = util::now();
        found.clear(), next = 0;
        take(doors::poolObjects());
        cand.swap(found), found.clear(), all = now;
        util::log("homes: beds in the house looked for in %.1f ms", (util::now() - t) * 1000);
    } else if (next || now - all > 3.0) {
        const double t = util::now();
        take(doors::poolObjectsPart(2500, &next));
        static bool said = false;
        if (!said) said = true, util::log("homes: a part of the look for beds took %.2f ms", (util::now() - t) * 1000);
        if (!next) cand.swap(found), found.clear(), all = now;
    }
    if (home == h.id && now - at < 0.5) return beds;
    home = h.id, at = now, beds.clear();
    for (const auto& o : cand) {
        if (game::dist(o.at, me) > 4.f || !insideHome(h, game::vec(o.at.x, o.at.y, o.at.z + 0.3f))) continue;
        for (int k = 0; k < 17; ++k) {  // a line down onto it past what lies there gives the thing itself
            const float r = k ? (k < 9 ? 0.55f : 0.9f) : 0.f, x = o.at.x + std::cos(k * 0.7854f) * r, y = o.at.y + std::sin(k * 0.7854f) * r;
            const int sh = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, o.at.z + 1.6f), game::vec(x, y, o.at.z - 0.3f), 16, game::me(), 7);
            alignas(16) uint64_t hit[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {}, nrm[4] = {};
            if (vh::invoke<uint32_t>(0xAEF704E212175383ull, sh, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            Entity e;
            e.a = ent[0], e.b = ent[1];
            if (!game::exists(e) || game::modelOf(e) != o.model || !ENTITY::IS_ENTITY_VISIBLE(e)) continue;
            if (std::any_of(beds.begin(), beds.end(), [&](const HouseBed& b) { return b.e == e; }) || std::any_of(g_pieces.begin(), g_pieces.end(), [&](const Piece& p) { return p.e == e; })) break;
            if (mattressKeys().count(o.model) && !ENTITY::IS_ENTITY_UPRIGHT(e, 20.f)) break;
            const Bed b = bedOf(e, o.model, -1);
            beds.push_back({e, o.model, game::vec(b.at.x, b.at.y, end[2])});
            break;
        }
    }
    return beds;
}
// How long a bed's sleep is, in minutes (v1.22: exactly till the hour you chose, 07:00 unless you say so on the phone): from
// 20:00 to 06:00 the night through; by day, or with the alarm less than an hour off, a nap of three hours.
int wakeHour() { return std::clamp(g_ini.geti("wake_hour", 7), 5, 12); }
int sleepMinutes(bool* night) {
    const int hh = CLOCK::GET_CLOCK_HOURS(), left = (wakeHour() * 60 - hh * 60 - CLOCK::GET_CLOCK_MINUTES() + 1440) % 1440;
    *night = (hh >= 20 || hh < 6) && left >= 60 && left <= 16 * 60;  // (up at 5, to bed at half past: a nap, not a whole day)
    return *night ? left : 180;
}
std::string sleepWord() {
    bool night = false;
    sleepMinutes(&night);
    return night ? util::fmt("Sleep till %02d:00", wakeHour()) : "Take a nap";
}
void sleepInBed(const Bed b) {
    jobs::post("sleep", [b] {
        const Ped me = game::me();
        // where you stood by the bed: you're put back there when you wake (2026-12-18: lying on an upstairs bed of the
        // house's own, Jason sank through the floor and woke outside, a floor down)
        const Vector3 from = game::coords(me);
        const float fromHd = game::heading(me);
        g_fadeStart = util::now(), g_fadeUntil = g_fadeStart + 9.0;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        WAIT(200);
        const Vector3 top = game::vec(b.at.x, b.at.y, b.at.z + 0.55f);
        TASK::TASK_START_SCENARIO_AT_POSITION(me, 0xCFA764BCu, top, b.heading, -1, FALSE, TRUE, 0, -1.0f, FALSE);  // Ground Sleep Pillow, on the bed
        WAIT(1000);
        const Vector3 lay = game::coords(me);
        ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);  // lying still: nothing to sink through while the screen is dark
        WAIT(3000);
        bool night = false;
        const int mins = sleepMinutes(&night), hours = (mins + 30) / 60;
        CLOCK::ADD_TO_CLOCK_TIME(mins / 60, mins % 60, 0);
        const std::string rested = needs::slept(hours, night);  // at once: a look at the clock in between would count these hours as awake
        ENTITY::SET_ENTITY_HEALTH(me, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE), Entity{}, FALSE, FALSE);
        PED::_RESTORE_PED_STAMINA(me, 100.f);
        WAIT(2500);
        const Vector3 woke = game::coords(me);
        ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, from, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(me, fromHd);
        util::log("homes: slept: lay at %.2f %.2f %.2f (bed top %.2f), %.2f at the end; back up at %.2f %.2f %.2f", lay.x, lay.y, lay.z, top.z, woke.z, from.x, from.y, from.z);
        util::notify(!night ? "Napped. It's %02d:%02d%s" : "Good morning. It's %02d:%02d%s", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), rested.c_str());
    });
}
// ---- sitting on chairs and sofas, yours and the house's own (2026-12-16) ----
Entity g_seatedEnt{};   // what you sit on
double g_seatedAt = 0;  // when you sat down
Vector3 g_seatSpot{};   // where
Vector3 g_sitFrom{};    // where you stood before sitting down
bool seatWord(std::string m) {
    for (char& c : m) c = char(tolower(c));
    for (const char* no : {"wheelchair", "chairlift", "highchair", "massage", "workbench", "weight_bench", "barber"}) if (m.find(no) != std::string::npos) return false;
    for (const char* w : {"sofa", "chair", "stool", "bench", "couch", "seat", "settee", "lounger"}) if (m.find(w) != std::string::npos) return true;
    return false;
}
// A seat: furniture from the Chairs or Sofas shelves, or anything called a sofa, chair, stool, bench or couch
bool isSeat(const Piece& p) {
    for (const Furn& f : g_furn)
        if (f.model == p.model) { if (f.cat == "Chairs" || f.cat == "Sofas") return true; break; }
    return seatWord(p.model + " " + p.label);
}
// The game's own seat models, by key: the furniture list's chairs and sofas, and the seat names in objects.txt
const std::set<uint64_t>& seatKeys() {
    static std::set<uint64_t> keys;
    static bool made = false;
    if (made) return keys;
    made = true;
    for (const Furn& f : g_furn)
        if (f.cat == "Chairs" || f.cat == "Sofas" || seatWord(f.model + " " + f.label)) keys.insert(util::modelKey(f.model));
    for (const std::string& raw : util::readLines(util::dataDir() + L"objects.txt")) {
        if (raw.empty() || raw[0] == '#') continue;
        const auto f = util::split(raw, '|');
        if (f.size() < 2 || !seatWord(f[1])) continue;
        keys.insert(f.size() > 2 && f[2].rfind("0x", 0) == 0 ? strtoull(f[2].c_str() + 2, nullptr, 16) : util::modelKey(f[1]));
    }
    util::log("homes: %zu seat models known", keys.size());
    return keys;
}
// ---- Wardrobe (2026-12-17) ----------------------------------------------------------------------------------------
// At a wardrobe or chest of drawers in your home (one you bought, or the house's own) Jason or Lucia changes clothes:
// E puts on a piece bought in the Boutique that they haven't worn yet, else the next of their saved outfits; hold E
// saves what they wear as an outfit (8 each; when all are used it goes over the one worn last). Kept in
// ViceLiving\wardrobe.ini. The dressing is Kerosene's wardrobe code, compiled in: the whole outfit in one build of the
// game's own dressing, every piece 1:1, and the Character Creator told to let it stand.
constexpr int kOutfits = 8;
bool wardrobeWord(std::string m) {
    for (char& c : m) c = char(tolower((unsigned char)c));
    if (m.find("tool_drawer") != std::string::npos || m.find("rob_drawers") != std::string::npos || m.find("rub_drawers") != std::string::npos ||
        m.find("plastic") != std::string::npos)
        return false;
    for (const char* w : {"wardrobe", "drawers_unit", "cabinet_drawers", "dresser", "closet", "armoire", "drawer_"})
        if (m.find(w) != std::string::npos) return true;
    return false;
}
const std::set<uint64_t>& wardrobeKeys() {
    static std::set<uint64_t> keys;
    static bool made = false;
    if (made) return keys;
    made = true;
    for (const Furn& f : g_furn)
        if (wardrobeWord(f.model)) keys.insert(util::modelKey(f.model));
    for (const std::string& raw : util::readLines(util::dataDir() + L"objects.txt")) {
        if (raw.empty() || raw[0] == '#') continue;
        const auto f = util::split(raw, '|');
        if (f.size() < 2 || !wardrobeWord(f[1])) continue;
        keys.insert(f.size() > 2 && f[2].rfind("0x", 0) == 0 ? strtoull(f[2].c_str() + 2, nullptr, 16) : util::modelKey(f[1]));
    }
    util::log("homes: %zu wardrobe models known", keys.size());
    return keys;
}
// The game's own bed models, by key: the furniture list's beds and the bed names in objects.txt (the house's own beds, 2026-12-18)
const std::set<uint64_t>& bedKeys() {
    static std::set<uint64_t> keys;
    static bool made = false;
    if (made) return keys;
    made = true;
    for (const Furn& f : g_furn)
        if (isBedModel(f.model)) keys.insert(util::modelKey(f.model));
    for (const std::string& raw : util::readLines(util::dataDir() + L"objects.txt")) {
        if (raw.empty() || raw[0] == '#') continue;
        const auto f = util::split(raw, '|');
        if (f.size() < 2 || !isBedModel(f[1])) continue;
        keys.insert(f.size() > 2 && f[2].rfind("0x", 0) == 0 ? strtoull(f[2].c_str() + 2, nullptr, 16) : util::modelKey(f[1]));
    }
    util::log("homes: %zu bed models known", keys.size());
    return keys;
}
bool isWardrobe(const Piece& p) { return wardrobeKeys().count(p.key) != 0; }
util::Ini g_wd;
bool g_wdLoaded = false;
std::wstring wdPath() { return util::dataDir() + L"wardrobe.ini"; }
util::Ini& wd() {
    if (!g_wdLoaded) g_wdLoaded = true, g_wd.load(wdPath());
    return g_wd;
}
void wdSave() {
    g_wd.save(wdPath(), "# Vice Living: the home wardrobe. jason.N / lucia.N: a saved outfit (Kerosene's outfit list); .last: the one worn last;\n"
                        "# new.<lead>: pieces bought in the Boutique, not put on yet\n");
}
// "jason" / "lucia" for the lead you play, "" for anyone else
std::string leadKey() {
    const Ped me = game::me();
    if (!game::exists(me) || !wardrobe::isStoryCharacter(me)) return "";
    return PED::IS_PED_MALE(me) ? "jason" : "lucia";
}
std::string leadLabel(const std::string& k) { return k == "jason" ? "Jason" : "Lucia"; }
std::vector<int> savedOutfits(const std::string& lead) {
    std::vector<int> v;
    for (int n = 1; n <= kOutfits; ++n)
        if (!wd().get(util::fmt("%s.%d", lead.c_str(), n)).empty()) v.push_back(n);
    return v;
}
std::vector<uint32_t> newPieces(const std::string& lead) {
    std::vector<uint32_t> v;
    for (const std::string& t : util::split(wd().get("new." + lead), ','))
        if (const uint32_t id = uint32_t(strtoul(util::trim(t).c_str(), nullptr, 16))) v.push_back(id);
    return v;
}
void setNewPieces(const std::string& lead, const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t id : v) s += util::fmt("%s%08X", s.empty() ? "" : ",", id);
    wd().set("new." + lead, s);
    wdSave();
}
std::string pieceName(uint32_t id) {
    const std::string n = wardrobe::itemLabel(id);
    return n.empty() ? util::fmt("piece %08X", id) : n;
}
// An outfit's name: its jacket, top or dress, else its first piece the catalogue names
std::string outfitTitle(const std::string& list) {
    std::string first;
    for (const std::string& raw : util::split(list, ',')) {
        std::string t = util::trim(raw);
        if (t.rfind("live:", 0) == 0) t = t.substr(5);
        else if (t.empty() || t.find(':') != std::string::npos || t[0] == '=') continue;  // 1:1 pieces, looks
        const uint32_t id = uint32_t(strtoul(t.c_str(), nullptr, 16));
        if (!id) continue;
        const std::string n = wardrobe::itemLabel(id);
        if (n.empty()) continue;
        std::string g = wardrobe::itemGroup(id);
        for (char& c : g) c = char(tolower((unsigned char)c));
        for (const char* w : {"jacket", "coat", "dress", "top", "shirt", "hoodie", "sweat", "jumpsuit", "vest"})
            if (g.find(w) != std::string::npos) return n;
        if (first.empty()) first = n;
    }
    return first;
}
int nextOutfit(const std::string& lead) {
    const std::vector<int> v = savedOutfits(lead);
    if (v.empty()) return 0;
    const int last = wd().geti(lead + ".last", 0);
    for (int n : v) if (n > last) return n;
    return v.front();
}
int saveSlot(const std::string& lead) {  // the first free one, else the one worn last
    for (int n = 1; n <= kOutfits; ++n)
        if (wd().get(util::fmt("%s.%d", lead.c_str(), n)).empty()) return n;
    const int last = wd().geti(lead + ".last", 0);
    return last >= 1 && last <= kOutfits ? last : 1;
}
// The spot's words for the lead you play (false: not Jason or Lucia, so no wardrobe)
bool wardrobeWords(const std::string& name, std::string* label, std::string* tap, std::string* hold) {
    const std::string lead = leadKey();
    if (lead.empty()) return false;
    const std::vector<int> v = savedOutfits(lead);
    const std::vector<uint32_t> nw = newPieces(lead);
    *label = name + (v.empty() ? "" : util::fmt(" · %zu outfit%s", v.size(), v.size() == 1 ? "" : "s"));
    hold->clear();
    if (!nw.empty()) *tap = "Put on " + pieceName(nw.front()) + " (new)";
    else if (!v.empty()) {
        const int k = nextOutfit(lead);
        const std::string t = outfitTitle(wd().get(util::fmt("%s.%d", lead.c_str(), k)));
        *tap = util::fmt("Wear outfit %d", k) + (t.empty() ? "" : ": " + t);
    } else {
        *tap = "Save this outfit";
        return true;
    }
    const int slot = saveSlot(lead);
    *hold = int(v.size()) < kOutfits ? "Save this outfit" : util::fmt("Save over outfit %d", slot);
    return true;
}
// E (tap) / hold at a wardrobe. Returns what happened, for the dev command.
std::string useWardrobe(bool hold) {
    const std::string lead = leadKey();
    if (lead.empty()) { util::notify("Only Jason or Lucia change clothes here"); return "not Jason or Lucia"; }
    const std::vector<int> v = savedOutfits(lead);
    std::vector<uint32_t> nw = newPieces(lead);
    if (hold || (v.empty() && nw.empty())) {
        const std::string list = wardrobe::outfitNow();
        if (list.empty()) { util::notify("The wardrobe couldn't tell what %s is wearing", leadLabel(lead).c_str()); return "couldn't read the outfit"; }
        for (int n : v)
            if (wardrobe::outfitClothes(wd().get(util::fmt("%s.%d", lead.c_str(), n))) == wardrobe::outfitClothes(list)) {  // the same clothes
                wd().seti(lead + ".last", n), wdSave();
                util::notify("That's outfit %d already", n);
                return util::fmt("already outfit %d", n);
            }
        const int slot = saveSlot(lead);
        wd().set(util::fmt("%s.%d", lead.c_str(), slot), list);
        wd().seti(lead + ".last", slot);
        wdSave();
        const std::string t = outfitTitle(list);
        util::log("homes: wardrobe: %s saved outfit %d (%s): %s", leadLabel(lead).c_str(), slot, t.c_str(), list.c_str());
        util::notify("Saved as outfit %d in %s's wardrobe%s", slot, leadLabel(lead).c_str(), t.empty() ? "" : (": " + t).c_str());
        return util::fmt("saved outfit %d", slot);
    }
    if (!nw.empty()) {
        const uint32_t id = nw.front();
        nw.erase(nw.begin());
        setNewPieces(lead, nw);
        util::log("homes: wardrobe: %s puts on %08X %s", leadLabel(lead).c_str(), id, pieceName(id).c_str());
        if (!own::isOwn(id)) own::chose(id);
        wardrobe::wearItem(game::me(), id);
        return "putting on " + pieceName(id);
    }
    const int k = nextOutfit(lead);
    wd().seti(lead + ".last", k);
    wdSave();
    util::log("homes: wardrobe: %s wears outfit %d", leadLabel(lead).c_str(), k);
    if (!wardrobe::wearOutfit(wd().get(util::fmt("%s.%d", lead.c_str(), k)), util::fmt("outfit %d", k))) return util::fmt("outfit %d has pieces that aren't in the game now", k);
    own::outfitChosen(wd().get(util::fmt("%s.%d", lead.c_str(), k)));
    return util::fmt("wearing outfit %d", k);
}
Spot wardrobeSpot(Vector3 at, int home, int piece, const Entity& e, const std::string& name) {
    Spot sp{Use::Wardrobe, at, 1.6f, home, piece, "", "", ""};
    wardrobeWords(name, &sp.label, &sp.tap, &sp.hold);
    sp.piece = piece, sp.e = e;
    return sp;
}

// The top of entity e under (x, y): a line down onto it (other things in the way are passed through). False: not hit.
bool topOf(const Entity& e, float x, float y, float zTop, float zBottom, float* z) {
    Entity skip = game::me();
    float from = zTop;
    for (int i = 0; i < 4; ++i) {
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, from), game::vec(x, y, zBottom), 16, skip, 7);
        alignas(16) uint64_t hit[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {}, nrm[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
        Entity he;
        he.a = ent[0], he.b = ent[1];
        if (he == e) { *z = end[2]; return true; }
        skip = he, from = end[2] - 0.01f;
    }
    return false;
}
// Where you sit on seat e (model key, standing at `at` turned `heading`) and which way you face: away from its back (its
// tallest side), on the seat nearest `you`. `end`: at that end of it instead (1 or -1; false when it's too narrow to have
// two). `taken`: somebody sits there: the place beside them, or *full when there is none.
bool seatPose(const Entity& e, uint64_t key, Vector3 at, float heading, Vector3 you, Vector3* out, float* hd, int end = 0, const Vector3* taken = nullptr, bool* full = nullptr) {
    const Box b = modelBox(key);
    if (!b.ok || !game::exists(e)) return false;
    const float cs = std::cos(heading), sn = std::sin(heading);
    auto world = [&](float lx, float ly) { return game::vec(at.x + lx * cs - ly * sn, at.y + lx * sn + ly * cs, 0.f); };
    const float mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2, dx = b.x1 - b.x0, dy = b.y1 - b.y0;
    const float zt = at.z + b.z1 + 0.3f, zb = at.z + b.z0 - 0.05f;
    // the four sides' tops, 12% in from each edge: the tallest is the back
    const struct { float lx, ly, fx, fy; } sides[] = {{mx, b.y1 - 0.12f * dy, 0, -1}, {mx, b.y0 + 0.12f * dy, 0, 1}, {b.x1 - 0.12f * dx, my, -1, 0}, {b.x0 + 0.12f * dx, my, 1, 0}};
    float best = -1e9f, fx = 0, fy = -1;
    for (const auto& sd : sides) {
        const Vector3 w = world(sd.lx, sd.ly);
        float z = 0;
        if (topOf(e, w.x, w.y, zt, zb, &z) && z > best + 0.05f) best = z, fx = sd.fx, fy = sd.fy;
    }
    // the seat: from the middle a little toward the front; along the other way, the spot nearest you (35 cm in from the ends)
    const float ax = -fy, ay = fx;  // across, in the seat's own axes
    const float halfAcross = std::fabs(ax) > 0.5f ? dx / 2 : dy / 2, depth = std::fabs(fx) > 0.5f ? dx : dy;
    const float nlx = (you.x - at.x) * cs + (you.y - at.y) * sn, nly = -(you.x - at.x) * sn + (you.y - at.y) * cs;
    float t = (nlx - mx) * ax + (nly - my) * ay;
    const float room = std::max(0.f, halfAcross - 0.35f);
    t = std::clamp(t, -room, room);
    if (end) {
        if (room < 0.4f) return false;
        t = float(end) * std::min(room, 0.9f);
    }
    if (taken) {
        const float qx = (taken->x - at.x) * cs + (taken->y - at.y) * sn - mx, qy = -(taken->x - at.x) * sn + (taken->y - at.y) * cs - my;
        const float tt = qx * ax + qy * ay;
        if (std::fabs(tt) < halfAcross + 0.2f && std::fabs(qx * fx + qy * fy) < depth / 2 + 0.3f && std::fabs(t - tt) < 0.62f) {
            const float a = tt + 0.62f, c = tt - 0.62f;
            const bool aOk = a <= room + 0.1f, cOk = c >= -room - 0.1f;
            if (!aOk && !cOk) { if (full) *full = true; return false; }
            t = aOk && (!cOk || std::fabs(a - t) <= std::fabs(c - t)) ? a : c;
        }
    }
    const float slx = mx + ax * t + fx * 0.1f * depth, sly = my + ay * t + fy * 0.1f * depth;
    const Vector3 w = world(slx, sly);
    float seatZ = 0;
    if (!topOf(e, w.x, w.y, zt, zb, &seatZ)) seatZ = at.z + b.z0 + 0.45f;
    *out = game::vec(w.x, w.y, seatZ + float(atof(g_ini.get("sit_z", "0").c_str())));
    const float wfx = fx * cs - fy * sn, wfy = fx * sn + fy * cs;  // the front, in the world
    *hd = std::atan2(-wfx, wfy);
    return true;
}
// Where the game finds no room to sit you down (the camper's bench is tight behind its table: it just did nothing) you're put there by
// hand: held still and through things, until you get up.
Ped g_seatHeld{};
// Who is held there, on disk: the mod can be reloaded in the middle of it (the fitting room does the same).
std::wstring seatNote() { return util::dataDir() + L"seat.tmp"; }
void seatLeftOver() {
    FILE* f = _wfopen(seatNote().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    unsigned long long a = 0, b = 0;
    Vector3 up{};
    const int n = fscanf_s(f, "%lu %llu %llu %f %f %f", &run, &a, &b, &up.x, &up.y, &up.z);
    fclose(f), DeleteFileW(seatNote().c_str());
    if (n != 6 || run != GetCurrentProcessId()) return;
    Ped p{};
    p.a = a, p.b = b;
    if (!game::exists(p)) return;
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, TRUE);
    ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    if (game::dist(game::coords(p), up) < 3.f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, up, FALSE, FALSE, FALSE, -1.0f);
    util::log("homes: the mod was reloaded while you sat on a bench: you're standing again");
}
void seatLetGo() {
    if (!g_seatHeld.a && !g_seatHeld.b) return;
    DeleteFileW(seatNote().c_str());
    if (!game::exists(g_seatHeld)) { g_seatHeld = Ped{}; return; }
    ENTITY::SET_ENTITY_COLLISION(g_seatHeld, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(g_seatHeld, FALSE);
    if (game::dist(game::coords(g_seatHeld), g_seatSpot) < 1.5f && game::dist(g_sitFrom, g_seatSpot) < 3.f)  // not when a trip took you away
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_seatHeld, g_sitFrom, FALSE, FALSE, FALSE, -1.0f);
    g_seatHeld = Ped{};
}
// A moment after the game was asked to sit you down: did it? If not, by hand. True when it had to be.
bool seatByHand(const Ped& me, const Entity& sat, Vector3 at, float hd, uint32_t scenario) {
    const double t = util::now();
    for (;; WAIT(50)) {
        if (!game::exists(g_seatedEnt) || !(g_seatedEnt == sat) || !game::exists(me)) return false;  // up again already
        const Vector3 is = game::coords(me);
        const float off = std::hypot(is.x - at.x, is.y - at.y);
        const bool there = off < 0.6f && std::fabs(is.z - at.z) < 1.2f;
        // walked off, in a car or down: you've something else to do (2.5 s later you were pulled back to the seat from wherever you were)
        if (off > std::hypot(g_sitFrom.x - at.x, g_sitFrom.y - at.y) + 0.8f || PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || ENTITY::IS_ENTITY_DEAD(me)) {
            util::log("homes: seat: you went on without sitting down (%.2f m off)", off);
            g_seatedEnt = Entity{};
            return false;
        }
        if (!there && util::now() - t < 2.5) continue;
        util::log("homes: seat: %s after %.1f s (%.2f m off, %.2f m up)", there ? "there" : "not there", util::now() - t, off, is.z - at.z);
        if (there) return false;
        break;
    }
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
    g_seatHeld = me;
    if (FILE* f = _wfopen(seatNote().c_str(), L"wb")) fprintf(f, "%lu %llu %llu %.3f %.3f %.3f\n", GetCurrentProcessId(), (unsigned long long)me.a, (unsigned long long)me.b, g_sitFrom.x, g_sitFrom.y, g_sitFrom.z), fclose(f);
    ENTITY::SET_ENTITY_COLLISION(me, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(me, hd);
    WAIT(50);
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, scenario, -1, TRUE, 0, -1.0f, FALSE);
    return true;
}
void sitOnSeat(Entity e, std::string label) {
    jobs::post("sit", [e, label] {
        if (!game::exists(e)) return;
        const Ped me = game::me();
        Vector3 at;
        float hd = 0;
        Vector3 them{};
        const bool beside = livein::sitsAt(&them);  // the one who lives with you: sit beside them
        bool full = false;
        if (!seatPose(e, game::modelOf(e), game::coords(e), game::heading(e), game::coords(me), &at, &hd, 0, beside ? &them : nullptr, &full))
            return full ? util::notify("%s is sitting there", livein::name().c_str()) : util::notify("Can't sit there");
        const uint32_t sc = uint32_t(strtoul(g_ini.get("sit_scenario", "2D54E64B").c_str(), nullptr, 16));  // Sit Sofa Middle
        g_sitFrom = game::coords(me);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        WAIT(150);
        TASK::TASK_START_SCENARIO_AT_POSITION(me, sc, at, hd, -1, TRUE, TRUE, 0, -1.0f, FALSE);
        g_seatedEnt = e, g_seatedAt = util::now(), g_seatSpot = at;
        util::log("homes: sitting on %s at %.2f %.2f %.2f facing %.2f (scenario %08X)", label.c_str(), at.x, at.y, at.z, hd, sc);
        ui::refresh();
        if (seatByHand(me, e, at, hd, sc)) util::log("homes: no room there for the game's own way of sitting: by hand");  // (a sofa tight against a wall)
    });
}
// On a bench that's part of the building: no object, so you yourself stand for it (seatedOn, Stand up).
void sitAtPlace(Vector3 at, float hd, std::string label) {
    jobs::post("sit", [at, hd, label] {
        const Ped me = game::me();
        Vector3 them{};
        if (livein::sitsAt(&them) && std::hypot(them.x - at.x, them.y - at.y) < 0.5f) return util::notify("%s is sitting there", livein::name().c_str());
        g_sitFrom = game::coords(me);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        WAIT(150);
        const uint32_t sc = uint32_t(strtoul(g_ini.get("sit_scenario", "2D54E64B").c_str(), nullptr, 16));
        TASK::TASK_START_SCENARIO_AT_POSITION(me, sc, at, hd, -1, TRUE, TRUE, 0, -1.0f, FALSE);
        g_seatedEnt = me, g_seatedAt = util::now(), g_seatSpot = at;
        ui::refresh();
        const bool hand = seatByHand(me, me, at, hd, sc);
        util::log("homes: sitting on %s, part of the building, at %.2f %.2f %.2f facing %.2f%s", label.c_str(), at.x, at.y, at.z, hd, hand ? " (no room for the game: by hand)" : "");
    });
}
void sitOn(int k) {
    if (k >= 0 && k < int(g_pieces.size())) sitOnSeat(g_pieces[size_t(k)].e, g_pieces[size_t(k)].label);
}
bool seatedOn(const Entity& e) { return game::exists(g_seatedEnt) && e == g_seatedEnt; }
void standUp() {
    if (game::exists(g_seatHeld)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, TRUE);
    else TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
    seatLetGo();
    g_seatedEnt = Entity{};
    util::log("homes: standing up");
}
// Up at once, where you stood before sitting: to carry the seat away. The slow get-up with the seat lifted out from
// under you left you on whatever was above it (on the stairs, over a chair under them: 2026-12-18).
void standUpNow(bool carry = true) {
    const Ped me = game::me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
    seatLetGo();
    if (game::dist(g_sitFrom, g_seatSpot) < 3.f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, g_sitFrom, FALSE, FALSE, FALSE, -1.0f);
    g_seatedEnt = Entity{};
    if (!carry) return util::log("homes: up from the seat");
    util::log("homes: standing up to carry the seat, at %.2f %.2f %.2f", g_sitFrom.x, g_sitFrom.y, g_sitFrom.z);
}


// ---- Life at home (v1.17): the home's own things to use. Look at a fridge, cooker, sink, shower, bath, mirror or gym
// equipment in your home and press E (the house's fridge takes a hold too). This build of the game has no native that plays
// an animation on the player, and the game's scenarios for these (prop_sink_wash_hands, prop_treadmill...) only run for
// people the world places (tried 2026-12-22: none starts on the player). So, as with sleeping: the screen goes dark, a
// little time passes, and it's done: a drink heals a quarter, a snack or a meal all of it, a shower, bath or wash takes off
// blood and dirt, a workout brings your stamina back. A mirror turns the camera round to look at you (E or 15 s ends it).
// Sitting on the house's sofa or chair with a TV in front, hold E to watch it (the game's player TV pose). The kinds come
// from living.txt (names from the public object list of ragetools/vi-data, made by homes\make_living.py). ----
struct LifeUse { const char* kind; const char* label; const char* tap; const char* hold; float dark; int minutes, holdMinutes; };
const LifeUse kLife[] = {
    {"fridge", "Fridge", "Grab a drink", "Grab a snack", 3.5f, 5, 15},
    {"stove", "Stove", "Cook a meal", "", 6.0f, 45, 0},
    {"sink", "Sink", "Wash up", "", 3.5f, 5, 0},
    {"shower", "Shower", "Take a shower", "", 6.0f, 20, 0},
    {"bath", "Bath", "Take a bath", "", 6.5f, 40, 0},
    {"mirror", "Mirror", "Check yourself out", "", 0.f, 0, 0},
    {"treadmill", "Treadmill", "Work out", "", 6.0f, 60, 0},
    {"benchpress", "Weight bench", "Work out", "", 6.0f, 60, 0},
    {"bike", "Exercise bike", "Work out", "", 6.0f, 60, 0},
    {"dumbbell", "Dumbbells", "Lift weights", "", 5.0f, 30, 0},
};
const LifeUse* lifeUse(const std::string& kind) {
    for (const LifeUse& u : kLife) if (kind == u.kind) return &u;
    return nullptr;
}
const std::map<uint64_t, std::string>& lifeKinds() {
    static std::map<uint64_t, std::string> m;
    static bool made = false;
    if (made) return m;
    made = true;
    for (const std::string& raw : util::readLines(util::dataDir() + L"living.txt")) {
        if (raw.empty() || raw[0] == '#') continue;
        const auto f = util::split(raw, '|');
        if (f.size() >= 2) m[util::modelKey(util::trim(f[1]))] = util::trim(f[0]);
    }
    util::log("homes: %zu things to use at home known (living.txt)", m.size());
    return m;
}
std::string lifeKind(uint64_t key) {
    const auto& m = lifeKinds();
    const auto it = m.find(key);
    return it == m.end() ? std::string() : it->second;
}
// what's going on: the dark spell of a use, or the mirror's camera
struct LifeNow { std::string kind; bool hold = false; double started = 0, until = 0; Vector3 at{}; };
LifeNow g_life;
int g_mirrorCam = -1;
bool lifeActive() { return !g_life.kind.empty(); }
void mirrorOff() {
    if (g_mirrorCam < 0) return;
    CAM::SET_CAM_ACTIVE(g_mirrorCam, FALSE);
    CAM::DESTROY_CAM(g_mirrorCam, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 600, TRUE, FALSE, 0);
    g_mirrorCam = -1;
}
// the use's effect, with the screen dark (job)
void lifeEffect(const std::string& kind, bool held) {
    const Ped me = game::me();
    const int mx = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE), hp = ENTITY::GET_ENTITY_HEALTH(me);
    auto heal = [&](int add) { if (mx > 0 && hp < mx) ENTITY::SET_ENTITY_HEALTH(me, std::min(mx, hp + add), Entity{}, FALSE, FALSE); };
    std::string what;
    if (kind == "fridge") { heal(held ? mx : mx / 4); what = held ? "That hit the spot" : "Refreshing"; }
    else if (kind == "stove") { heal(mx); what = "A good meal. Fully healed"; }
    else if (kind == "shower" || kind == "bath" || kind == "sink") {
        PED::CLEAR_PED_BLOOD_DAMAGE(me);
        PED::CLEAR_PED_ENV_DIRT(me);
        PED::CLEAR_PED_WETNESS(me);
        what = kind == "sink" ? "Washed up" : "Fresh and clean";
    } else if (kind == "treadmill" || kind == "benchpress" || kind == "bike" || kind == "dumbbell") {
        PED::_RESTORE_PED_STAMINA(me, 100.f);
        g_ini.seti("workouts", g_ini.geti("workouts", 0) + 1);
        saveIni();
        what = util::fmt("Good workout (%d so far)", g_ini.geti("workouts", 0));
    }
    const LifeUse* u = lifeUse(kind);
    const int mins = u ? (held && u->holdMinutes ? u->holdMinutes : u->minutes) : 0;
    if (mins > 0) CLOCK::ADD_TO_CLOCK_TIME(0, mins, 0);
    if (!what.empty()) util::notify("%s%s", what.c_str(), needs::used(kind, held).c_str());
    util::log("homes: life: %s done (%s), health %d -> %d of %d, %d min on", kind.c_str(), held ? "hold" : "tap", hp, ENTITY::GET_ENTITY_HEALTH(me), mx, mins);
}
void lifeStart(const std::string& kind, bool hold, const Entity& e) {
    const LifeUse* u = lifeUse(kind);
    if (!u || lifeActive()) return;
    const bool held = hold && *u->hold;
    jobs::post("life", [kind, held, e, u] {
        const Ped me = game::me();
        const Vector3 at = game::coords(me);
        if (game::exists(e)) {  // face it
            const Vector3 o = game::coords(e);
            ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(o.x - at.x), o.y - at.y));  // (headings are radians in this build)
        }
        g_life = LifeNow{kind, held, util::now(), util::now() + (u->dark > 0 ? u->dark : 15.0), at};  // the mirror: 15 s
        util::log("homes: life: %s (%s) at %.2f %.2f %.2f", kind.c_str(), held ? u->hold : u->tap, at.x, at.y, at.z);
        if (kind == "mirror") {
            const std::string feel = needs::line();
            if (!feel.empty()) util::notify("%s", feel.c_str());
            // the camera turned round, a metre and a bit in front of your face, looking at it
            const float h = game::heading(me);
            const Vector3 face = game::vec(at.x, at.y, at.z + 0.65f);
            const Vector3 from = game::vec(face.x - std::sin(h) * 1.3f, face.y + std::cos(h) * 1.3f, face.z + 0.05f);
            g_mirrorCam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
            if (g_mirrorCam >= 0) {
                CAM::SET_CAM_COORD(g_mirrorCam, from, FALSE);
                const float ax = face.x - from.x, ay = face.y - from.y, az = face.z - from.z;
                const float yaw = std::atan2(-ax, ay) * 57.2957795f, pitch = std::atan2(az, std::hypot(ax, ay)) * 57.2957795f;
                const float k = game::rotUnitsKnown() && game::rotIsDegrees() ? 1.f : 0.01745329252f;
                CAM::SET_CAM_ROT(g_mirrorCam, game::vec(pitch * k, 0.f, yaw * k), 2, FALSE);
                CAM::SET_CAM_FOV(g_mirrorCam, 40.f);
                CAM::SET_CAM_ACTIVE(g_mirrorCam, TRUE);
                CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 600, TRUE, FALSE, 0);
            }
            return;
        }
        g_fadeStart = util::now(), g_fadeUntil = g_fadeStart + u->dark;
        WAIT(1600);  // dark by now
        lifeEffect(kind, held);
    });
}
// E again: the mirror's camera back now (a dark spell just runs out)
void lifeStop() {
    if (g_life.kind == "mirror") jobs::post("mirror off", [] { mirrorOff(); g_life = LifeNow{}; util::log("homes: life: mirror stopped"); });
}
// UI fiber: the time is up, or you walked off
void lifeTick(double now) {
    if (!lifeActive() || now - g_life.started < 1.0) return;
    const bool walked = game::dist(game::coords(game::me()), g_life.at) > 2.0f;
    if (now >= g_life.until || (walked && g_life.kind == "mirror")) {
        if (g_life.kind == "mirror") jobs::post("mirror off", [] { mirrorOff(); util::log("homes: life: mirror done"); });
        g_life = LifeNow{};
    }
}
// A TV in front of the seat you're on: the object list within 10 m, in the half you face
double g_tvAt = 0;
bool g_tvNear = false;
constexpr bool kWatchTv = false;  // (v1.18: not yet checked with real keys, so off in v1.17)
bool tvInFront(double now) {
    if (now - g_tvAt < 2.0) return g_tvNear;
    g_tvAt = now, g_tvNear = false;
    const Vector3 me = game::coords(game::me());
    const float h = game::heading(game::me()), fx = -std::sin(h), fy = std::cos(h);  // radians
    for (const auto& o : doors::poolObjects()) {
        const float dx = o.at.x - me.x, dy = o.at.y - me.y, d = std::hypot(dx, dy);
        if (d > 10.f || d < 0.8f || std::fabs(o.at.z - me.z) > 3.f || (dx * fx + dy * fy) / d < 0.2f) continue;
        if (lifeKind(o.model) == "tv") { g_tvNear = true; break; }
    }
    return g_tvNear;
}
void watchTv() {
    jobs::post("watch tv", [] {
        const Ped me = game::me();
        const Vector3 at = g_seatSpot;
        const float hd = game::heading(me);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
        WAIT(100);
        if (game::exists(g_seatHeld)) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, util::joaat("DPS_sit_sofa_watchtv"), -1, TRUE, 0, -1.0f, FALSE);  // (put there by hand)
        else TASK::TASK_START_SCENARIO_AT_POSITION(me, util::joaat("DPS_sit_sofa_watchtv"), at, hd, -1, TRUE, TRUE, 0, -1.0f, FALSE);  // the player's TV pose
        g_seatedAt = util::now();
        util::log("homes: life: watching TV from %.2f %.2f %.2f", at.x, at.y, at.z);
    });
}
void putAwayItems(const std::string& prefix) {
    for (auto it = g_jobItems.begin(); it != g_jobItems.end();) {
        if (prefix.empty() || it->first.rfind(prefix, 0) == 0) { game::deleteEntity(it->second); it = g_jobItems.erase(it); }
        else ++it;
    }
}
std::set<std::string> g_itemPending;  // tools being made: asked for once (the spots are rebuilt twice a second)
void putOutItem(const std::string& key, const char* model, Vector3 at, float heading) {
    if ((g_jobItems.count(key) && game::exists(g_jobItems[key])) || g_itemPending.count(key) || !parts::settled()) return;
    g_jobItems[key] = Entity{};
    g_itemPending.insert(key);
    const std::shared_ptr<void> mark(nullptr, [key](void*) { g_itemPending.erase(key); });
    jobs::post("job item", [key, m = std::string(model), at, heading, mark] {
        const uint64_t k = util::modelKey(m);
        if (!game::loadModel(k, 6000)) return util::log("homes: no model %s", m.c_str());
        float fz = at.z - 1.f;
        floorAt(at.x, at.y, at.z + 0.3f, &fz);
        Entity o;
        std::string why;
        const bool ok = vspawn::object(k, game::vec(at.x, at.y, fz), &o, &why);
        game::releaseModel(k);
        if (!ok) return util::log("homes: %s: %s", m.c_str(), why.c_str());
        parts::made(o.a, o.b, k);
        ENTITY::SET_ENTITY_HEADING(o, heading);
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        if (!g_jobItems.count(key)) { game::deleteEntity(o); return; }  // put away meanwhile
        if (game::exists(g_jobItems[key])) game::deleteEntity(g_jobItems[key]);
        g_jobItems[key] = o;
    });
}
// Open floor at p (p.z: a standing ped's hips): nothing stands on it. The floor probes above see only the building, and a
// house's counters, cupboards and sofas are objects: looked for straight down at the spot and 0.35 m round it. Our own
// tools and safes don't count (one may already stand on its spot).
bool openFloor(const Vector3& p) {
    float fz;
    if (!floorAt(p.x, p.y, p.z + 0.5f, &fz) || std::fabs(fz - (p.z - 1.0f)) > 0.3f) return false;  // a counter top isn't the floor
    static const float off[5][2] = {{0, 0}, {0.35f, 0}, {-0.35f, 0}, {0, 0.35f}, {0, -0.35f}};
    for (const auto& o : off) {
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(p.x + o[0], p.y + o[1], fz + 1.6f),
                                                                               game::vec(p.x + o[0], p.y + o[1], fz - 0.3f), 17, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) continue;
        if (end[2] < fz + 0.2f) continue;  // the floor itself, or a rug
        bool ours = false;
        for (const auto& j : g_jobItems) ours = ours || (game::exists(j.second) && game::dist(game::coords(j.second), game::vec(end[0], end[1], end[2])) < 1.0f);
        for (const auto& sf : g_safes) ours = ours || (game::exists(sf.second) && game::dist(game::coords(sf.second), game::vec(end[0], end[1], end[2])) < 1.0f);
        if (!ours) return false;
    }
    return true;
}
// Through a door that never opens: a metre on from it, on the side you aren't. False when it isn't in an outside wall.
bool acrossDoor(const Home& h, const Vector3& door, const Vector3& me, Vector3* to, bool* out) {
    const int s = turnSign(h);
    const float a = h.turn * float(s), c = std::cos(a), sn = std::sin(a);
    for (const auto& ax : {std::pair<float, float>{c, sn}, std::pair<float, float>{-sn, c}}) {  // the layout's own two directions
        const Vector3 p = game::vec(door.x + ax.first, door.y + ax.second, me.z), q = game::vec(door.x - ax.first, door.y - ax.second, me.z);
        auto in = [&](float k) { return insideHome(h, game::vec(door.x + ax.first * k, door.y + ax.second * k, me.z)); };  // (a room's box can reach a little past its wall)
        const bool pin = in(1.6f), qin = in(-1.6f);
        if (pin == qin) continue;
        const float side = (me.x - door.x) * ax.first + (me.y - door.y) * ax.second;
        *to = side > 0 ? q : p, *out = side > 0 ? !qin : !pin;
        return true;
    }
    return false;
}
void worldSeat(double now, const Vector3& me);  // below
void storeRacks(const Vector3& me);
void rebuildSpots(double now) {
    g_spots.clear();
    const Vector3 me = game::coords(game::me());
    // got up some other way (IS_PED_USING_ANY_SCENARIO says no while sitting like this, so: a metre from the seat)
    if (game::exists(g_seatedEnt) && now - g_seatedAt > 3.0 && game::dist(me, g_seatSpot) > 1.0f) g_seatedEnt = Entity{};
    if (!game::exists(g_seatedEnt)) seatLetGo();
    if (game::vehicle().valid()) return;
    if (lifeActive()) {  // doing something at home: E stops it
        const LifeUse* u = lifeUse(g_life.kind);
        g_spots.push_back({Use::Activity, me, 3.f, -1, -1, u ? u->label : "", "Stop", ""});
        return;
    }
    const int in = homeYouAreIn();
    for (int i = 0; i < int(g_homes.size()); ++i) {
        Home& h = g_homes[size_t(i)];
        if (h.motel && !staying(h)) {  // a free motel room: a night or a week, paid at its door
            if (in < 0 && game::dist(me, h.door) < 8.f && motelTaken(h))
                g_spots.push_back({Use::Checkin, motelDoor(h), 2.5f, i, 0, h.label, "Taken: someone's staying here", ""});
            else if (in < 0 && game::dist(me, h.door) < 60.f)
                g_spots.push_back({Use::Checkin, motelDoor(h), 2.5f, i, 0, h.label, "Stay a night: " + money(stayPrice(h, 1)), "Stay a week: " + money(stayPrice(h, 7))});
            continue;
        }
        if (!yours(h)) continue;
        if (in == i) {
            const int s = turnSign(h);
            g_spots.push_back({Use::DoorOut, h.motel ? motelDoor(h) : entry(h, s), 1.6f, i, 0, !h.motel ? "Front door" : stayNow() >= stayEnds(h) ? "Checkout time" : "Yours " + stayText(h), "Go outside",
                               h.motel ? "One more night: " + money(stayPrice(h, 1)) : rented(h) ? "" : spawnLabel(i)});
            if (h.motel && stayNow() >= stayEnds(h)) continue;  // past checkout: out, or another night
            if (!h.motel) keepSafe(h);  // nothing of yours is kept in a motel room
            Vector3 sa; float shd;
            if (!h.motel && safeSpot(h, &sa, &shd)) {
                const int64_t inSafe = _atoi64(g_ini.get("safe." + h.id, "0").c_str());
                g_spots.push_back({Use::Safe, game::vec(sa.x, sa.y, sa.z + 0.5f), 1.5f, i, 0, "Safe: " + money(inSafe), "Put your cash in", inSafe ? "Take cash out" : ""});
            }
            if (g_bedsFor != h.id || now - g_bedsAt > 3.0) findBeds(i), g_bedsAt = now;
            for (int b = 0; b < int(g_beds.size()); ++b) {
                Spot sp{Use::Bed, g_beds[size_t(b)].at, 2.2f, i, b, "Bed" + needs::tag("bed"), sleepWord(), ""};
                if (g_carrying < 0 && g_beds[size_t(b)].piece >= 0) sp.hold = "Move it", sp.piece = g_beds[size_t(b)].piece;  // your own bed: it moves like other furniture
                else if (!h.motel) sp.hold = spawnLabel(i);
                g_spots.push_back(sp);
            }
            if (g_carrying < 0 && !game::exists(g_seatedEnt))
                for (const BuiltIn& b : builtIns())
                    if (!b.bed && builtInHere(b, h)) g_spots.push_back({Use::HouseSeat, builtInAt(b, h), 1.8f, i, 0, b.name, "Sit down", "", layoutHeading(h, b.hd, s)});
            if (fixer(h)) {
                const std::string done = g_ini.get("done." + h.id);
                auto& js = g_jobSpots[h.id];
                if (g_jobSpotsDone != h.id + done) {
                    js.clear();
                    g_jobSpotsDone = h.id + done;
                    const std::vector<Task> all = tasksOf(h);
                    for (int t = 0; t < int(all.size()); ++t) {
                        if (taskDone(h, t)) continue;
                        Vector3 at; float hd;
                        spotOf(h, all[size_t(t)], t, &at, &hd);
                        at.z = jobStandZ(at.z - 0.05f, me.z);
                        fitSpot(h, all[size_t(t)], &at, &hd);
                        // indoors, not out on a patio (no ceiling over it): moved towards the way in until there is one
                        const Vector3 in = entry(h, turnSign(h));
                        auto roofed = [](const Vector3& p) { return rayHit(game::vec(p.x, p.y, p.z + 0.5f), game::vec(p.x, p.y, p.z + 7.f), nullptr); };
                        for (int k = 0; k < 24 && !roofed(at); ++k) {
                            const float dx = in.x - at.x, dy = in.y - at.y, l = std::hypot(dx, dy);
                            if (l < 0.6f) break;
                            at.x += dx / l * 0.5f, at.y += dy / l * 0.5f;
                        }
                        // clear of the other jobs, the safe and the way in (where you arrive): the nearest free floor around it
                        Vector3 sa{}; float shd = 0;
                        const bool hasSafe = safeSpot(h, &sa, &shd);
                        auto clear = [&](const Vector3& p) {
                            if (hasSafe && std::hypot(p.x - sa.x, p.y - sa.y) < 1.4f) return false;
                            if (std::hypot(p.x - in.x, p.y - in.y) < 1.6f) return false;
                            for (const auto& o : js) if (std::hypot(p.x - o.second.x, p.y - o.second.y) < 1.2f) return false;
                            return openFloor(p);
                        };
                        if (!clear(at)) {
                            const Vector3 base = at;  // at the player's height (the middle of the body)
                            const float bz = base.z - 1.0f;  // the floor you stand on (base may be on a counter)
                            // from a spot inside furniture the line to a candidate starts in it: then the house's outline instead
                            const bool baseOpen = openFloor(base);
                            bool found = false;
                            for (int pass = 0; pass < 2 && !found; ++pass)  // the second time closer to the others and the door
                                for (float r = 0.75f; r <= 5.0f && !found; r += 0.5f)
                                    for (int k = 0; k < 16 && !found; ++k) {
                                        const float a = hd + float(k) * 0.3927f;
                                        Vector3 q = game::vec(base.x + std::cos(a) * r, base.y + std::sin(a) * r, base.z);
                                        float fz;
                                        if (!floorAt(q.x, q.y, base.z + 0.5f, &fz) || std::fabs(fz - bz) > 0.4f) continue;
                                        if (baseOpen ? rayHit(game::vec(base.x, base.y, base.z + 0.5f), game::vec(q.x, q.y, q.z + 0.5f), nullptr)
                                                     : !onFootprint(h, q, 0.f)) continue;  // through a wall, or out of the house
                                        if (!roofed(q) || !openFloor(q)) continue;
                                        if (pass == 0 ? !clear(q) : (hasSafe && std::hypot(q.x - sa.x, q.y - sa.y) < 1.0f)) continue;
                                        at = q, found = true;
                                    }
                            util::log("homes: task %d moved from %.2f %.2f (%s) to %.2f %.2f%s", t, base.x, base.y, baseOpen ? "crowded" : "in furniture",
                                      at.x, at.y, found ? "" : ": no open floor found, left there");
                        }
                        js.push_back({t, at});
                    }
                }
                const std::vector<Task> all = tasksOf(h);
                for (const auto& j : js) {
                    const Chore& c = kChores[all[size_t(j.first)].chore];
                    const std::string key = h.id + "#" + std::to_string(j.first);
                    if (taskDone(h, j.first)) { if (g_jobItems.count(key)) game::deleteEntity(g_jobItems[key]), g_jobItems.erase(key); continue; }
                    if (!g_working) putOutItem(key, c.item, j.second, float(j.first) * 1.3f);
                    g_spots.push_back({Use::Job, j.second, 1.4f, i, j.first, std::string(c.itemName) + ": " + c.name, c.name, ""});
                }
            }
            if (g_carrying >= 0) g_spots.push_back({Use::PutDown, me, 99.f, i, 0, "", "Put it down here", ""});
            else {
                bool seatMine = false;
                for (const Piece& pc : g_pieces) seatMine = seatMine || (game::exists(pc.e) && pc.e == g_seatedEnt);
                if (game::exists(g_seatedEnt) && !seatMine) {  // sitting on one of the house's seats: getting up is always on offer
                    Spot sp{Use::HouseSeat, me, 1.6f, i, -1, build::houseName(game::modelOf(g_seatedEnt)), "Stand up", kWatchTv && tvInFront(now) ? "Watch TV" : ""};
                    if (sp.label == "The house's own") sp.label = "Seat";
                    sp.e = g_seatedEnt;
                    g_spots.push_back(sp);
                }
                // one of the house's own seats in the middle of the view, within reach: sit on it
                const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = camDir();
                const float reach = game::dist(cam, me) + 2.2f;
                const int sh = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(cam, game::vec(cam.x + dir.x * reach, cam.y + dir.y * reach, cam.z + dir.z * reach), 16, game::me(), 7);
                alignas(16) uint64_t hit[2] = {}, ent[2] = {};
                alignas(16) float end[4] = {}, nrm[4] = {};
                if (vh::invoke<uint32_t>(0xAEF704E212175383ull, sh, hit, end, nrm, ent, FALSE) == 2 && (hit[0] & 0xFF)) {
                    Entity se;
                    se.a = ent[0], se.b = ent[1];
                    bool mine = false;
                    for (const Piece& pc : g_pieces) mine = mine || (game::exists(pc.e) && pc.e == se);
                    if (!mine && game::exists(se) && ENTITY::IS_ENTITY_AN_OBJECT(se) && ENTITY::IS_ENTITY_VISIBLE(se) && wardrobeKeys().count(game::modelOf(se)) &&
                        !leadKey().empty()) {  // the house's own wardrobe or chest of drawers
                        std::string nm = build::houseName(game::modelOf(se));
                        for (char& c : nm) c = char(tolower((unsigned char)c));
                        g_spots.push_back(wardrobeSpot(game::vec(end[0], end[1], end[2]), i, -1, se, nm.find("drawer") != std::string::npos ? "Chest of drawers" : "Wardrobe"));
                    } else if (!mine && !seatedOn(se) && game::exists(se) && ENTITY::IS_ENTITY_AN_OBJECT(se) && ENTITY::IS_ENTITY_VISIBLE(se) && seatKeys().count(game::modelOf(se))) {
                        const std::string nm = build::houseName(game::modelOf(se));
                        Spot sp{Use::HouseSeat, game::vec(end[0], end[1], end[2]), 1.6f, i, -1, nm == "The house's own" ? "Seat" : nm, seatedOn(se) ? "Stand up" : "Sit down", ""};
                        sp.e = se;
                        g_spots.push_back(sp);
                    } else if (!mine && game::exists(se) && ENTITY::IS_ENTITY_AN_OBJECT(se) && ENTITY::IS_ENTITY_VISIBLE(se) && lifeUse(lifeKind(game::modelOf(se)))) {
                        const LifeUse* u = lifeUse(lifeKind(game::modelOf(se)));  // something of the house's to use (v1.17)
                        Spot sp{Use::Activity, game::vec(end[0], end[1], end[2]), 2.2f, i, -1, u->label + needs::tag(u->kind), u->tap, u->hold};
                        sp.e = se;
                        g_spots.push_back(sp);
                    } else if (!mine && game::exists(se) && ENTITY::IS_ENTITY_AN_OBJECT(se) && ENTITY::IS_ENTITY_VISIBLE(se) && bedKeys().count(game::modelOf(se)) &&
                               (!mattressKeys().count(game::modelOf(se)) || ENTITY::IS_ENTITY_UPRIGHT(se, 20.f))) {  // (not a mattress leaning on a wall)
                        // the house's own bed (2026-12-18: only beds you bought could be slept in, though the house's chairs could be sat on)
                        Spot sp{Use::Bed, game::vec(end[0], end[1], end[2]), 2.2f, i, -1, "Bed" + needs::tag("bed"),
                                sleepWord(), h.motel ? "" : spawnLabel(i)};
                        sp.e = se;
                        g_spots.push_back(sp);
                    }
                }
            }
            if (g_carrying < 0 && !game::exists(g_seatedEnt))
                for (const HouseBed& b : houseBeds(now, me, h)) {
                    if (std::any_of(g_spots.begin(), g_spots.end(), [&](const Spot& s) { return s.kind == Use::Bed && s.e == b.e; })) continue;  // (looked at: above)
                    Spot sp{Use::Bed, b.mid, 2.2f, i, -1, "Bed" + needs::tag("bed"), sleepWord(), h.motel ? "" : spawnLabel(i)};
                    sp.e = b.e;
                    g_spots.push_back(sp);
                }
            if (g_carrying < 0)
                for (int k = 0; k < int(g_pieces.size()); ++k)
                    if (g_pieces[size_t(k)].home == h.id && game::exists(g_pieces[size_t(k)].e) && !isBedModel(g_pieces[size_t(k)].model))
                        if (isWardrobe(g_pieces[size_t(k)]) && !leadKey().empty())  // E: change clothes, hold: save the outfit (moved in Rearrange House)
                            g_spots.push_back(wardrobeSpot(g_pieces[size_t(k)].at, i, k, g_pieces[size_t(k)].e, g_pieces[size_t(k)].label));
                        else if (isSeat(g_pieces[size_t(k)]))  // a chair or sofa: sit on it; hold to move it
                            g_spots.push_back({Use::Piece, seatedOn(g_pieces[size_t(k)].e) ? me : g_pieces[size_t(k)].at, 1.6f, i, k, g_pieces[size_t(k)].label,  // sitting: on you
                                               seatedOn(g_pieces[size_t(k)].e) ? "Stand up" : "Sit down", "Pick up and move"});
                        else if (const LifeUse* u = lifeUse(lifeKind(g_pieces[size_t(k)].key))) {  // yours to use (v1.17); hold moves it
                            Spot sp{Use::Activity, g_pieces[size_t(k)].at, 1.8f, i, -1, g_pieces[size_t(k)].label + needs::tag(u->kind), u->tap, "Pick up and move"};
                            sp.e = g_pieces[size_t(k)].e, sp.piece = k;
                            g_spots.push_back(sp);
                        } else
                            g_spots.push_back({Use::Piece, g_pieces[size_t(k)].at, 1.6f, i, k, g_pieces[size_t(k)].label, "Pick up and move",
                                               hangable(g_pieces[size_t(k)]) ? "Turn it round" : ""});  // a frame may hang back to front
        } else if (in < 0 && !rented(h)) {
            putAwayItems(h.id + "#");
            Vector3 d; float hd;
            if (doorOf(h, &d, &hd)) {
                if (h.motel) d = motelDoor(h);
                if (game::dist(me, d) < 60.f) g_spots.push_back({Use::DoorIn, d, 2.5f, i, 0, h.label, "Go inside", ""});
            } else if (game::dist(me, centre(h)) < 30.f) {
                Spot sp{Use::DoorIn, centre(h), 30.f, i, 0, "Your home: " + h.label, "Go inside", ""};
                sp.heading = 1.f;  // no front door yet: the house looked at from anywhere near (where you stand becomes the door)
                g_spots.push_back(sp);
            }
        }
    }
    if (g_carrying < 0) {  // a door of a business you own (doors.cpp): E locks or unlocks the place
        Vector3 at; std::string label, tap, hold; int place = -1;
        if (doors::bizDoorSpot(me, &at, &label, &tap, &hold, &place)) g_spots.push_back({Use::BizDoor, game::vec(at.x, at.y, me.z), 2.5f, -1, place, label, tap, hold});
        if (doors::stuckDoor(me, &at))
            for (int i = 0; i < int(g_homes.size()); ++i) {
                Vector3 to; bool out = false;
                if (!yours(g_homes[size_t(i)]) || rented(g_homes[size_t(i)]) || game::dist(me, g_homes[size_t(i)].origin) > 60.f || !acrossDoor(g_homes[size_t(i)], at, me, &to, &out)) continue;
                g_spots.push_back({Use::Through, game::vec(at.x, at.y, me.z), 1.8f, i, 0, "Glass door", out ? "Step outside" : "Step inside", ""});
                break;
            }
        if (biz::deliverySpot(me, &at, &label, &tap)) g_spots.push_back({Use::Deliver, at, 5.f, -1, 0, label, tap, ""});  // a delivery shift's customer
    }
    if (g_carrying < 0)  // your pets (pets.cpp): E pets one, hold sends it home or takes it along
        for (const pets::PetSpot& ps : pets::spots()) {
            Spot sp{Use::Pet, ps.at, 1.8f, -1, ps.index, ps.label, ps.tap, ps.hold};
            sp.e = ps.e;
            g_spots.push_back(sp);
        }
    Vector3 who{};
    std::string tap, hold;
    if (g_carrying < 0 && livein::spot(&who, &tap, &hold) && game::dist(who, me) < 6.f)  // the one who lives with you (livein.cpp)
        g_spots.push_back({Use::Partner, game::vec(who.x, who.y, who.z + 0.35f), 1.9f, -1, 0, livein::name(), tap, hold});
    if (in < 0 && g_carrying < 0) storeRacks(me), worldSeat(now, me);
}
// The racks of the city's real clothes stores (v1.22): a prompt at the counter opens the fitting room with what that store
// would have. ViceLiving\stores.txt: name|x|y|z|radius|new, street or both|kinds, split by ; (none: every kind).
struct RackSpot { std::string name; Vector3 at{}; float radius = 2.5f; int street = 2; std::vector<std::string> kinds; };
std::vector<RackSpot> g_racks;
void storeRacks(const Vector3& me) {
    static bool read = false;
    if (!read) {
        read = true;
        for (const std::string& l : util::readLines(util::dataDir() + L"stores.txt")) {
            const std::vector<std::string> f = util::split(l, '|');
            if (l.empty() || l[0] == '#' || f.size() < 6) continue;
            RackSpot r;
            r.name = f[0], r.at = game::vec(float(atof(f[1].c_str())), float(atof(f[2].c_str())), float(atof(f[3].c_str())));
            if (atof(f[4].c_str()) > 0) r.radius = float(atof(f[4].c_str()));
            r.street = f[5] == "new" ? 0 : f[5] == "street" ? 1 : 2;
            for (size_t a = 0; f.size() > 6 && a < f[6].size();) {
                const size_t b = std::min(f[6].find(';', a), f[6].size());
                r.kinds.push_back(util::trim(f[6].substr(a, b - a))), a = b + 1;
            }
            g_racks.push_back(r);
        }
        util::log("stores: %zu with racks to browse", g_racks.size());
    }
    if (g_racks.empty() || story::on() || fitting::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return;
    for (size_t i = 0; i < g_racks.size(); ++i)
        if (game::dist(g_racks[i].at, me) < g_racks[i].radius + 1.5f)
            g_spots.push_back({Use::Racks, g_racks[i].at, g_racks[i].radius, -1, int(i), g_racks[i].name, "Browse the racks", ""});
}
// Seats out in the world (v1.22): a chair, bench or lounger you look at, away from your homes: sit down as at home. Not during a
// mission or with the police after you, not one that's lying on its side or moving, and not where somebody sits already.
// `world_seats=0` in homes.ini turns it off.
void worldSeat(double now, const Vector3& me) {
    if (game::exists(g_seatedEnt)) {
        Spot sp{Use::HouseSeat, me, 1.6f, -1, -1, build::houseName(game::modelOf(g_seatedEnt)), "Stand up", ""};
        if (sp.label == "The house's own") sp.label = "Seat";
        sp.e = g_seatedEnt;
        g_spots.push_back(sp);
        return;
    }
    static double offAt = -100;
    static bool on = true;
    if (now - offAt > 10.0) offAt = now, on = g_ini.geti("world_seats", 1) == 1;
    if (!on || story::on() || PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0 || ENTITY::GET_ENTITY_SPEED(game::me()) > 3.f) return;
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = camDir();
    const float reach = game::dist(cam, me) + 2.2f;
    const int sh = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(cam, game::vec(cam.x + dir.x * reach, cam.y + dir.y * reach, cam.z + dir.z * reach), 16, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {}, nrm[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, sh, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return;
    Entity se;
    se.a = ent[0], se.b = ent[1];
    if (!game::exists(se) || !ENTITY::IS_ENTITY_AN_OBJECT(se) || !ENTITY::IS_ENTITY_VISIBLE(se) || !seatKeys().count(game::modelOf(se))) return;
    if (!ENTITY::IS_ENTITY_UPRIGHT(se, 15.f) || ENTITY::GET_ENTITY_SPEED(se) > 0.2f) return;
    Vector3 at;
    float hd = 0;
    if (!seatPose(se, game::modelOf(se), game::coords(se), game::heading(se), me, &at, &hd)) return;
    if (std::fabs(at.z - (me.z - 1.f)) > 0.95f) return;  // a stool on a counter, a chair on a truck
    Ped who{};
    if (PED::GET_CLOSEST_PED(game::vec(at.x, at.y, at.z + 0.4f), 0.55f, TRUE, TRUE, reinterpret_cast<Any>(&who), FALSE, FALSE, FALSE, FALSE) && game::exists(who) && !(who == game::me())) return;
    {  // pushed under a table, or a shelf over it: the building or another object just above the seat (not the seat's own back)
        const int over = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(at.x, at.y, at.z + 0.25f), game::vec(at.x, at.y, at.z + 1.0f), 1 | 16, se, 7);
        alignas(16) uint64_t h2[2] = {}, e2[2] = {};
        alignas(16) float p2[4] = {}, n2[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, over, h2, p2, n2, e2, FALSE) == 2 && (h2[0] & 0xFF)) return;
    }
    const std::string nm = build::houseName(game::modelOf(se));
    Spot sp{Use::HouseSeat, game::vec(end[0], end[1], end[2]), 1.6f, -1, -1, nm == "The house's own" ? "Seat" : nm, "Sit down", ""};
    sp.e = se;
    g_spots.push_back(sp);
}
// Which labels are in sight (no wall between the camera and the thing), checked twice a second.
std::string g_promptNow;  // the prompt on screen now (lab: homes prompt)
// A front door's point is at its floor (doorOf); with steps outside you stand lower, and the point hung over your head, where it
// never counted as looked at: no "Go inside" on the doorstep of a trailer (2026-12-24). So it follows the height you're at.
float pointZ(const Spot& sp, float myZ) {
    if (sp.kind != Use::DoorIn || std::fabs(sp.at.z - myZ) > 2.0f) return sp.at.z;
    return std::clamp(sp.at.z, myZ - 0.2f, myZ + 0.2f);
}
void checkSight() {
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    const float myZ = game::coords(game::me()).z;
    for (Spot& sp : g_spots) {
        if (sp.kind == Use::PutDown || (sp.kind == Use::DoorIn && sp.heading > 0.f)) continue;
        const Vector3 to = game::vec(sp.at.x, sp.at.y, pointZ(sp, myZ) + 0.4f);
        Vector3 hit;
        // a business door's spot is its hinge: the ray meets the door's leaf up to a metre and a half from it (v1.17: the
        // prompt at a bank's door came and went as you looked across the door)
        sp.seen = !rayHit(cam, to, &hit) || game::dist(hit, to) < (sp.kind == Use::BizDoor ? 1.6f : 0.8f);
    }
}
void act(const Spot& sp, bool hold) {
    switch (sp.kind) {
        case Use::DoorIn: enter(sp.home, true); break;
        case Use::DoorOut: if (!hold) leave(sp.home); else if (g_homes[size_t(sp.home)].motel) checkIn(sp.home, 1); else toggleSpawn(sp.home); break;
        case Use::Checkin: checkIn(sp.home, hold ? 7 : 1); break;
        case Use::Through: {
            const Ped me = game::me();
            Vector3 to; bool out = false;
            if (!acrossDoor(g_homes[size_t(sp.home)], sp.at, game::coords(me), &to, &out)) break;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, to, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(to.x - sp.at.x), to.y - sp.at.y));
            lookAhead();
            break;
        }
        case Use::Safe: g_safeAmount = 5; safeMove(sp.home, !hold); break;
        case Use::Partner: livein::use(hold); break;
        case Use::Pet: pets::useSpot(sp.arg, hold); break;  // all of it: in up to your pocket, out up to $20,000
        case Use::BizDoor: if (!hold) doors::toggleBiz(sp.arg); else biz::shiftToggle(sp.arg); break;
        case Use::Deliver: if (!hold) biz::deliver(); break;
        case Use::Bed:
            if (hold && sp.piece >= 0) { g_selPiece = sp.piece; pickUp(sp.piece); g_bedsAt = 0; break; }
            if (hold) { if (!g_homes[size_t(sp.home)].motel) toggleSpawn(sp.home); break; }  // the house's own bed: wake up in this home
            if (sp.arg < 0) { if (game::exists(sp.e)) sleepInBed(bedOf(sp.e, game::modelOf(sp.e), -1)); }  // the house's own
            else if (sp.arg < int(g_beds.size())) sleepInBed(g_beds[size_t(sp.arg)]);
            break;
        case Use::Job: {
            const std::string key = g_homes[size_t(sp.home)].id + "#" + std::to_string(sp.arg);
            if (g_jobItems.count(key)) game::deleteEntity(g_jobItems[key]), g_jobItems.erase(key);
            const auto mark = parts::held(g_working);
            startRepair(sp.home, sp.arg);
            jobs::post("job end", [mark] {});  // after the job (jobs run one at a time)
            break;
        }
        case Use::Activity:
            if (lifeActive()) { lifeStop(); break; }
            if (hold && sp.piece >= 0) { g_selPiece = sp.piece; pickUp(sp.piece); break; }
            lifeStart(lifeKind(game::modelOf(sp.e)), hold, sp.e);
            break;
        case Use::HouseSeat:
            if (seatedOn(sp.e) && hold) { watchTv(); break; }
            if (seatedOn(sp.e)) standUp();
            else if (sp.arg == 0) sitAtPlace(sp.at, sp.heading, sp.label);
            else sitOnSeat(sp.e, sp.label);
            break;
        case Use::Piece:
            if (sp.arg >= 0 && sp.arg < int(g_pieces.size()) && isSeat(g_pieces[size_t(sp.arg)])) {
                const bool on = seatedOn(g_pieces[size_t(sp.arg)].e);
                if (hold) { if (on) standUpNow(); g_selPiece = sp.arg; pickUp(sp.arg); }
                else if (on) standUp();
                else sitOn(sp.arg);
                break;
            }
            if (hold && sp.arg >= 0 && sp.arg < int(g_pieces.size())) { turnRound(g_pieces[size_t(sp.arg)]); break; }
            g_selPiece = sp.arg; pickUp(sp.arg); break;
        case Use::PutDown: putDown(); break;
        case Use::Wardrobe: useWardrobe(hold); break;
        case Use::Racks: if (sp.arg >= 0 && sp.arg < int(g_racks.size())) fitting::atStore(g_racks[size_t(sp.arg)].name, g_racks[size_t(sp.arg)].kinds, g_racks[size_t(sp.arg)].street); break;
    }
    g_spotsAt = 0;
}
}  // namespace

// ---- Tidy up (v1.18, issue #9d): a home's lived-in mess (clothes and shoes on the floor, litter, party leftovers, drugs) is
// the game's own, in interior entity sets: switched on or off as a whole, never one by one (the clothes have no collision and
// the game hands none of them to a script). ViceLiving\mess-sets.txt names the sets that are mess, per interior (found by
// switching each set of every home design the other way and naming what came and went: tools\make_mess_sets.py). Rearrange
// House's T (View on a pad) tidies the home you're in: those sets go off and stay off; again, the mess is back.
namespace {
// A set can hold the house's own furniture too (Mansion 3 after its party: the balloons, and the bed and lamps): the usual sets go on for it.
std::map<uint32_t, std::vector<uint32_t>>& messSwaps() { static std::map<uint32_t, std::vector<uint32_t>> m; return m; }
const std::map<std::string, std::vector<uint32_t>>& messSets() {
    static std::map<std::string, std::vector<uint32_t>> m;
    static bool read = false;
    if (read) return m;
    read = true;
    for (const std::string& raw : util::readLines(util::dataDir() + L"mess-sets.txt")) {
        if (raw.empty() || raw[0] == '#') continue;
        const auto f = util::split(raw, '|');
        if (f.size() < 2) continue;
        for (const std::string& h : util::split(f[1], ','))
            if (!h.empty()) {
                const auto sw = util::split(h, '>');  // SET>SET+SET (v1.22): those go on in its place
                m[util::lower(f[0])].push_back(uint32_t(strtoul(sw[0].c_str(), nullptr, 16)));
                if (sw.size() > 1) for (const std::string& o : util::split(sw[1], '+')) messSwaps()[uint32_t(strtoul(sw[0].c_str(), nullptr, 16))].push_back(uint32_t(strtoul(o.c_str(), nullptr, 16)));
            }
    }
    util::log("homes: tidy: mess sets known for %zu interiors", m.size());
    return m;
}
std::string interiorName(const Home& h) { return layoutName(h); }
const std::vector<uint32_t>& messOf(const Home& h) {
    static const std::vector<uint32_t> none;
    auto it = messSets().find(interiorName(h));
    return it == messSets().end() ? none : it->second;
}
int interiorHere() { return vh::invoke<int>(0xA89B909E4BE89767ull, game::me()); }  // GET_INTERIOR_FROM_ENTITY
bool setValid(int in, uint32_t s) { return in != 0 && vh::invoke<BOOL>(0x8EF037D92A900E8Full, in, s) != FALSE; }
bool setOn(int in, uint32_t s) { return setValid(in, s) && vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, s) != FALSE; }
void setSwitch(int in, uint32_t s, bool on) {
    if (on) vh::invoke<void>(0xEE3128C6E8B2F554ull, in, s, 0, TRUE);  // ACTIVATE_INTERIOR_ENTITY_SET
    else vh::invoke<void>(0xF85AE000CC47E5D3ull, in, s, TRUE);       // DEACTIVATE_INTERIOR_ENTITY_SET
}
std::vector<uint32_t> tidied(const Home& h, const char* key = "tidy.") {  // the sets we switched off there; "tidyon.": on, in their place
    std::vector<uint32_t> v;
    for (const std::string& x : util::split(g_ini.get(key + h.id), ','))
        if (!x.empty()) v.push_back(uint32_t(strtoul(x.c_str(), nullptr, 16)));
    return v;
}
int messShowing(const Home& h) {  // mess sets on in the home you're in
    const int in = interiorHere();
    int n = 0;
    for (uint32_t s : messOf(h)) n += setOn(in, s) ? 1 : 0;
    return n;
}
}  // namespace
// Worker fiber or script tick: tidy the home you're in, or bring its mess back. Returns what to say.
std::string tidyToggle(int hi) {
    if (hi < 0 || hi >= int(g_homes.size())) return "Stand in a home of yours";
    const Home& h = g_homes[size_t(hi)];
    const int in = interiorHere();
    const auto done = tidied(h);
    if (!done.empty()) {
        for (uint32_t s : tidied(h, "tidyon.")) if (setOn(in, s)) setSwitch(in, s, false);
        for (uint32_t s : done) if (setValid(in, s)) setSwitch(in, s, true);
        g_ini.set("tidy." + h.id, ""), g_ini.set("tidyon." + h.id, ""), saveIni();
        util::log("homes: tidy: %s: %zu mess set(s) back", h.label.c_str(), done.size());
        return "The mess is back";
    }
    std::string list, on;
    int n = 0;
    for (uint32_t s : messOf(h)) {
        if (!setOn(in, s)) continue;
        setSwitch(in, s, false), list += util::fmt("%s%08X", list.empty() ? "" : ",", s), ++n;
        if (const auto w = messSwaps().find(s); w != messSwaps().end())
            for (uint32_t o : w->second) if (setValid(in, o) && !setOn(in, o)) setSwitch(in, o, true), on += util::fmt("%s%08X", on.empty() ? "" : ",", o);
    }
    if (!n) { util::log("homes: tidy: %s (%s): nothing to tidy", h.label.c_str(), interiorName(h).c_str()); return "Nothing to tidy up here"; }
    g_ini.set("tidy." + h.id, list), g_ini.set("tidyon." + h.id, on), saveIni();
    util::log("homes: tidy: %s (%s): %d mess set(s) off: %s%s%s", h.label.c_str(), interiorName(h).c_str(), n, list.c_str(), on.empty() ? "" : ", on for them: ", on.c_str());
    return "Tidied up: the mess is gone";
}
bool tidyNow(int hi) { return hi >= 0 && hi < int(g_homes.size()) && !tidied(g_homes[size_t(hi)]).empty(); }
int messNow(int hi) { return hi >= 0 && hi < int(g_homes.size()) ? messShowing(g_homes[size_t(hi)]) : 0; }
// Twice a second in a home you tidied: the game puts its sets back as they were when the house loads again.
void keepTidy() {
    const int hi = homeYouAreIn();
    if (hi < 0) return;
    const auto done = tidied(g_homes[size_t(hi)]);
    if (done.empty()) return;
    const int in = interiorHere();
    int n = 0;
    for (uint32_t s : done) if (setOn(in, s)) setSwitch(in, s, false), ++n;
    for (uint32_t s : tidied(g_homes[size_t(hi)], "tidyon.")) if (setValid(in, s) && !setOn(in, s)) setSwitch(in, s, true);
    if (n) util::log("homes: tidy: %s: %d mess set(s) off again", g_homes[size_t(hi)].label.c_str(), n);
}


// ---- Rearrange House (2026-12-15): a free camera over the home you're in, as in The Sims. Opened from the phone's
// Rearrange House app. Everything that's an object can be moved, turned or put in storage, the house's own furniture
// too; what you buy waits in storage until you place it here. The house's own things are never changed in the game's
// files: one you move is hidden where it stood and a copy of it is yours (a piece with house=1); one you put away is
// hidden and waits in storage. The hidden ones are found again (and hidden again) whenever the game makes them anew.
namespace build {
struct Gone { std::string home; uint64_t key = 0; Vector3 at{}; Entity e; double next = 0; };
std::vector<Gone> g_gone;
bool g_goneLoaded = false;
std::wstring gonePath() { return util::dataDir() + L"homes-rearranged.txt"; }
void loadGone() {
    g_goneLoaded = true;
    g_gone.clear();
    for (const std::string& raw : util::readLines(gonePath())) {
        const std::vector<std::string> f = util::split(util::trim(raw), '|');
        if (f.size() < 5 || f[0].empty() || f[0][0] == '#') continue;
        Gone g;
        g.home = f[0], g.key = strtoull(f[1].c_str(), nullptr, 16);
        g.at = game::vec(strtof(f[2].c_str(), nullptr), strtof(f[3].c_str(), nullptr), strtof(f[4].c_str(), nullptr));
        g_gone.push_back(g);
    }
}
void saveGone() {
    std::string out = "# Vice Living: the house's own things you moved or put away (hidden where they stood). home|model key|x|y|z\n";
    for (const Gone& g : g_gone) out += util::fmt("%s|%016llX|%.3f|%.3f|%.3f\n", g.home.c_str(), (unsigned long long)g.key, g.at.x, g.at.y, g.at.z);
    util::writeFile(gonePath(), out);
}
void hideObj(const Entity& e) {
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, 0);
}

// A probe: what's first along a line (flags 1 the map, 16 objects), and the surface's slope.
struct Hit { bool ok = false; Vector3 at{}, normal{}; Entity e; };
Hit probe(Vector3 a, Vector3 b, int flags, const Entity& ignore, int options = 7) {  // options 7: glass and see-through ignored
    Hit r;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, flags, ignore, options);
    alignas(16) uint64_t hit[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {}, nrm[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, nrm, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return r;
    r.ok = true, r.at = game::vec(end[0], end[1], end[2]), r.normal = game::vec(nrm[0], nrm[1], nrm[2]);
    r.e.a = ent[0], r.e.b = ent[1];
    return r;
}
bool isPiece(const Entity& e) {
    for (const Piece& p : g_pieces) if (game::exists(p.e) && p.e == e) return true;
    return false;
}
// The house's own object of this model at this spot, if the game has made it (lines through where it stands). Our pieces
// don't count: a copy of it standing on the same spot (put back, or barely moved) would be found and hidden instead.
Entity findObject(uint64_t key, Vector3 at) {
    const Vector3 ends[][2] = {
        {game::vec(at.x, at.y, at.z + 2.5f), game::vec(at.x, at.y, at.z - 0.3f)},
        {game::vec(at.x + 1.2f, at.y, at.z + 0.4f), game::vec(at.x - 1.2f, at.y, at.z + 0.4f)},
        {game::vec(at.x, at.y + 1.2f, at.z + 0.4f), game::vec(at.x, at.y - 1.2f, at.z + 0.4f)},
        {game::vec(at.x - 1.2f, at.y, at.z + 0.9f), game::vec(at.x + 1.2f, at.y, at.z + 0.9f)},
        {game::vec(at.x, at.y - 1.2f, at.z + 0.9f), game::vec(at.x, at.y + 1.2f, at.z + 0.9f)},
    };
    for (const auto& l : ends) {
        Vector3 a = l[0];
        Entity skip = game::me();
        for (int tries = 0; tries < 3; ++tries) {
            const Hit h = probe(a, l[1], 16, skip);
            if (!h.ok || !game::exists(h.e)) break;
            if (isPiece(h.e)) {  // past it
                const float len = game::dist(a, l[1]), done = game::dist(a, h.at) + 0.01f;
                if (len <= done) break;
                const float t = done / len;
                a = game::vec(a.x + (l[1].x - a.x) * t, a.y + (l[1].y - a.y) * t, a.z + (l[1].z - a.z) * t);
                skip = h.e;
                continue;
            }
            if (game::modelOf(h.e) == key && std::hypot(game::coords(h.e).x - at.x, game::coords(h.e).y - at.y) < 0.4f) return h.e;
            break;
        }
    }
    return Entity{};
}
// Twice a second: near your home, its moved and stored house things stay hidden (the game makes them again when the
// house comes back into view).
void keepGone(double now) {
    if (!g_goneLoaded) loadGone();
    const Vector3 me = game::coords(game::me());
    for (Gone& g : g_gone) {
        if (game::dist(me, g.at) > 50.f) { g.e = Entity{}; continue; }
        if (game::exists(g.e) && isPiece(g.e)) {  // one of ours was taken for it (builds before 2026-12-16): shown again
            ENTITY::SET_ENTITY_VISIBLE(g.e, TRUE), ENTITY::SET_ENTITY_COLLISION(g.e, TRUE, TRUE, 0);
            g.e = Entity{};
        }
        if (game::exists(g.e) && game::modelOf(g.e) == g.key) {
            if (ENTITY::IS_ENTITY_VISIBLE(g.e)) hideObj(g.e);
            continue;
        }
        if (now < g.next) continue;
        g.next = now + 2.0;
        g.e = findObject(g.key, g.at);
        if (game::exists(g.e)) hideObj(g.e);
    }
}
void forgetHome(const std::string& id) {  // the home was sold: its own things come back
    if (!g_ini.get("tidy." + id).empty()) g_ini.set("tidy." + id, ""), saveIni();  // and its mess, when the house loads again
    for (size_t k = g_gone.size(); k-- > 0;)
        if (g_gone[k].home == id) {
            if (game::exists(g_gone[k].e)) ENTITY::SET_ENTITY_VISIBLE(g_gone[k].e, TRUE), ENTITY::SET_ENTITY_COLLISION(g_gone[k].e, TRUE, TRUE, 0);
            g_gone.erase(g_gone.begin() + long(k));
        }
    saveGone();
}

// A name for the house's own model: the furniture list's, if it's there.
std::string houseName(uint64_t key) {
    static std::map<uint64_t, std::string> names;
    if (names.empty())
        for (const Furn& f : g_furn) names[util::modelKey(f.model)] = f.label;
    auto it = names.find(key);
    return it != names.end() ? it->second : "The house's own";
}

// ---- the mode ----
bool g_want = false, g_on = false;
std::string g_shopFirst;       // a piece asked for on the phone (See It in the Room): Buy opens on it
bool g_shopFromPhone = false;  // ...and closing Buy ends Rearrange too, back to where you stood
extern bool g_shop;
extern double g_shopWant, g_shopMoved;
bool shopGoTo(const std::string& model);
double g_wantAt = 0;  // when the phone asked for it: a wait for the phone to go away ends after 120 s, as a trip's does
int g_home = -1;
int g_cam = -1;
Vector3 g_pos{}, g_vel{};
float g_yaw = 0, g_pitch = 0;
Vector3 g_lastGp{};
bool g_haveGp = false;
double g_last = 0;
bool g_down[256] = {};
std::vector<int> g_presses;  // keys and pad buttons pressed since the last frame
Entity g_hover;
int g_hoverPiece = -1;       // the piece under the crosshair, or -1 (the house's own thing: g_hover only)
Hit g_aim;                   // where the crosshair rests
int g_held = -1;             // the piece being moved
Vector3 g_heldFrom{};
float g_heldFromHd = 0, g_heldHd = 0, g_heldLift = 0;
bool g_heldFromStore = false;
bool g_heldOk = false;       // the held piece stands where it fits (a piece from storage: once it's found a spot)
Vector3 g_fitWant{}, g_fitAt{};  // the last spot asked for, and where it fit
float g_fitHd = 99.f;
bool g_fitOk = false;
double g_noRoomAt = 0;
struct Was { unsigned nr; uint64_t key; Vector3 at; float hd; bool stored; };
struct Undo { std::string label; std::vector<Was> moved; };  // the piece first, then what rode on it
std::vector<Undo> g_undo;      // Rearrange's undo (cleared when it closes)
float g_fitSnapHd = 0;        // the held piece's heading after snapping square to a wall
bool g_noSnap = false;         // Ctrl held: no snapping
bool g_snapped = false;        // the held piece sits flush to a wall
Vector3 g_target{};            // where the crosshair would put the held piece (before the room check)
int g_hangSide = -1;           // which way a hung piece faces (-1: the picture out, for the game's frames); a tap of turn flips it
std::atomic<int> g_busy{0};   // copies, pieces from storage and payments under way
bool g_paying = false;       // Buy: the money is being taken, the piece stays where it is
bool g_tray = false;
int g_traySel = 0;
double g_discardArmed = 0;
double g_resetArmed = 0;  // the house's things back: armed by a first press
double g_turnSince = 0;
bool g_mouseWas = false, g_rmouseWas = false;
std::string g_msg;
double g_msgUntil = 0;
double g_tidyAt = 0;  // the help line's tidy key: worked out once a second
int g_tidyState = 0;  // 0 nothing to tidy, 1 mess showing, 2 tidied
double g_afterUntil = 0;     // after leaving: the game gets no keys until the one that ended it is let go (Esc: the pause menu)

void say(const std::string& m) { g_msg = m, g_msgUntil = util::now() + 3.0; util::log("rearrange: %s", m.c_str()); }
void shopClose();
void dropPreview() {  // Buy's unpaid piece goes
    for (size_t k = g_pieces.size(); k-- > 0;)
        if (g_pieces[k].buying) {
            if (game::exists(g_pieces[k].e)) game::deleteEntity(g_pieces[k].e);
            g_pieces.erase(g_pieces.begin() + long(k));
        }
    g_held = -1, g_hoverPiece = -1;
}
// Keyboard layouts (v1.18, issue #9: AZERTY): Rearrange's letter keys go by their place on the keyboard, named and placed
// as on a US one (WASD to fly is ZQSD on a French keyboard). Letters come in by the player's layout and are turned into
// the US letter at the same place; the help line names the player's own letters.
const char kQwerty[] = "QWERTYUIOPASDFGHJKLZXCVBNM";
const uint8_t kScan[26] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1E, 0x1F, 0x20,
                           0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32};
std::string g_testLayout;  // tests: "azerty" stands in for a French keyboard (the PC's own layouts aren't changed)
HKL layout() {
    static HKL h = nullptr;
    static double at = -10;
    if (util::now() - at > 1.0) {
        at = util::now();
        DWORD pid = 0;
        const HWND w = GetForegroundWindow();
        const DWORD tid = w ? GetWindowThreadProcessId(w, &pid) : 0;
        if (tid && pid == GetCurrentProcessId()) h = GetKeyboardLayout(tid);  // the game window's
        if (!h) h = GetKeyboardLayout(0);
    }
    return h;
}
UINT vkToScan(int vk) {
    if (g_testLayout == "azerty") {  // French: A Z at Q W, Q at A, W at Z, M at ;
        switch (vk) { case 'A': return 0x10; case 'Z': return 0x11; case 'Q': return 0x1E; case 'W': return 0x2C; case 'M': return 0x27; }
        for (int i = 0; i < 26; ++i) if (kQwerty[i] == vk) return kScan[i];
        return 0;
    }
    return MapVirtualKeyExW(UINT(vk), MAPVK_VK_TO_VSC, layout());
}
int scanToVk(UINT sc) {
    if (g_testLayout == "azerty") {
        switch (sc) { case 0x10: return 'A'; case 0x11: return 'Z'; case 0x1E: return 'Q'; case 0x2C: return 'W'; case 0x32: return VK_OEM_COMMA; }
        for (int i = 0; i < 26; ++i) if (kScan[i] == sc) return kQwerty[i];
        return 0;
    }
    return int(MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK, layout()));
}
int toPlace(int vk) {  // the player's letter -> the US letter at its place
    if (vk < 'A' || vk > 'Z') return vk;
    const UINT sc = vkToScan(vk);
    for (int i = 0; i < 26; ++i) if (kScan[i] == sc) return kQwerty[i];
    return vk;
}
std::string keyName(char q) {  // the US letter's place -> the player's letter there
    for (int i = 0; i < 26; ++i)
        if (kQwerty[i] == q) {
            const int v = scanToVk(kScan[i]);
            if (v >= 'A' && v <= 'Z') return std::string(1, char(v));
            if (v == VK_OEM_COMMA) return ",";
        }
    return std::string(1, q);
}
bool held(int vk) { return vk > 0 && vk < 256 && g_down[vk]; }
using AsyncFn = SHORT(WINAPI*)(int);
bool mouseDown(int vk) {  // ViceHook's keyboard block hides keys from GetAsyncKeyState: its system call reads them all
    static AsyncFn fn = [] {
        HMODULE w = GetModuleHandleW(L"win32u.dll");
        AsyncFn f = w ? reinterpret_cast<AsyncFn>(GetProcAddress(w, "NtUserGetAsyncKeyState")) : nullptr;
        return f ? f : &GetAsyncKeyState;
    }();
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId() && (fn(vk) & 0x8000) != 0;
}
bool rotDeg() { return game::rotUnitsKnown() && game::rotIsDegrees(); }
Vector3 dir() { return game::vec(-std::sin(g_yaw) * std::cos(g_pitch), std::cos(g_yaw) * std::cos(g_pitch), std::sin(g_pitch)); }
// Storage: this home's, then your own pieces stored in your other homes (2026-12-17: one storage for all your homes, as
// The Sims' household inventory; placing one here moves it here). The house's own things stay with their house.
std::vector<int> stored() {
    std::vector<int> v;
    if (g_home < 0) return v;
    const std::string& here = g_homes[size_t(g_home)].id;
    for (int k = 0; k < int(g_pieces.size()); ++k)
        if (g_pieces[size_t(k)].stored && g_pieces[size_t(k)].home == here) v.push_back(k);
    for (int k = 0; k < int(g_pieces.size()); ++k) {
        const Piece& p = g_pieces[size_t(k)];
        if (!p.stored || p.house || p.buying || p.home == here) continue;
        for (const Home& h : g_homes)
            if (h.id == p.home) { if (owned(h)) v.push_back(k); break; }
    }
    return v;
}
std::string homeLabel(const std::string& id) {
    for (const Home& h : g_homes) if (h.id == id) return h.label;
    return id;
}

// ---- staying where the house can be seen (v1.21) ----
// The game draws the inside of a house only for a camera that stands in one of its rooms. In a wall, between the walls or over
// the ceiling it draws the yard and the windows hanging in the air, and the mode began over the ceiling in every ordinary
// house. GET_INTERIOR_FROM_COLLISION answers 0 for just those places (checked on House 5: every spot but the walls has a room).
bool g_rooms = false;       // this home answers for its rooms
bool g_outdoors = false;    // the camera is out in the yard: it flies as it likes
double g_pushSince = 0;     // pushing against a wall or the ceiling since
bool inRoom(const Vector3& p) { return INTERIOR::GET_INTERIOR_FROM_COLLISION(p) != 0; }
bool roomWithin(const Vector3& p, float r) {  // a camera there doesn't look through a wall it nearly touches
    if (!inRoom(p) || !inRoom(game::vec(p.x, p.y, p.z + r))) return false;
    for (const auto& d : {std::pair<float, float>{r, 0.f}, {-r, 0.f}, {0.f, r}, {0.f, -r}})
        if (!inRoom(game::vec(p.x + d.first, p.y + d.second, p.z))) return false;
    return true;
}
// Where a camera behind your shoulder has room, and the way it looks best from there
void startView(float yaw) {
    const Vector3 me = game::coords(game::me()), head = game::vec(me.x, me.y, me.z + 0.7f);
    g_outdoors = false, g_pushSince = 0;
    g_rooms = inRoom(head);
    if (!g_rooms) return;
    Vector3 up;
    const float top = rayHit(head, game::vec(head.x, head.y, head.z + 5.f), &up) ? up.z - 0.45f : head.z + 1.2f;
    auto open = [&](const Vector3& from, float w) {  // how far it can see that way
        const Vector3 f = game::vec(-std::sin(w), std::cos(w), 0.f);
        Vector3 hit;
        return rayHit(from, game::vec(from.x + f.x * 12.f, from.y + f.y * 12.f, from.z - 1.0f), &hit) ? game::dist(from, hit) : 12.f;
    };
    float best = yaw, sees = open(head, yaw);
    if (sees < 2.5f)
        for (int k = 1; k < 16; ++k)
            if (const float d = open(head, yaw + float(k) * 0.3927f); d > sees + 0.5f) sees = d, best = yaw + float(k) * 0.3927f;
    g_yaw = best;
    Vector3 at = game::vec(head.x, head.y, std::clamp(head.z + 1.2f, head.z, std::max(head.z, top)));
    if (!roomWithin(at, 0.15f)) at = head;
    for (float b = 0.2f; b <= 2.0f; b += 0.2f) {  // back from you
        const Vector3 q = game::vec(at.x + std::sin(best) * 0.2f, at.y - std::cos(best) * 0.2f, at.z);
        if (!roomWithin(q, 0.2f) || rayHit(head, q, nullptr)) break;
        at = q;
    }
    g_pos = at;
}
// The way it wants to go, kept to the rooms: along a wall it slides, and pushed for a moment it's through it (into the next
// room, or out into the yard); a ceiling or a floor takes a longer push.
Vector3 keepInRooms(const Vector3& next, const Vector3& want, double now) {
    if (g_outdoors && inRoom(next)) g_outdoors = false;
    if (g_outdoors || !g_rooms || roomWithin(next, 0.22f) || (!inRoom(g_pos) && inRoom(next))) { g_pushSince = 0; return next; }
    const Vector3 tries[] = {game::vec(next.x, g_pos.y, next.z), game::vec(g_pos.x, next.y, next.z), game::vec(next.x, next.y, g_pos.z), game::vec(next.x, g_pos.y, g_pos.z), game::vec(g_pos.x, next.y, g_pos.z)};
    const float flat = std::hypot(want.x, want.y);
    if (flat < 0.5f && std::fabs(want.z) < 0.5f) { g_pushSince = 0; return g_pos; }
    if (!g_pushSince) g_pushSince = now;
    const bool vertical = std::fabs(want.z) > flat;
    if (now - g_pushSince > (vertical ? 0.9 : 0.3)) {
        const float n = std::max(0.01f, std::sqrt(want.x * want.x + want.y * want.y + want.z * want.z));
        const Vector3 d = vertical ? game::vec(0.f, 0.f, want.z > 0 ? 1.f : -1.f) : game::vec(want.x / n, want.y / n, 0.f);
        for (float r = 0.2f; r < (vertical ? 1.8f : 1.5f); r += 0.1f) {
            const Vector3 q = game::vec(g_pos.x + d.x * r, g_pos.y + d.y * r, g_pos.z + d.z * r);
            if (r > 0.3f && roomWithin(q, 0.22f) && (vertical || rayHit(g_pos, q, nullptr) || r < 0.9f)) { g_pushSince = 0; return q; }
        }
        if (!vertical && now - g_pushSince > 1.4) {  // no room behind it: the yard (a longer push: rarely meant), when there's sky or a porch roof well over it
            const Vector3 q = game::vec(g_pos.x + d.x * 1.0f, g_pos.y + d.y * 1.0f, g_pos.z);
            if (!insideHome(g_homes[size_t(g_home)], q) || !rayHit(q, game::vec(q.x, q.y, q.z + 8.f), nullptr)) { g_pushSince = 0, g_outdoors = true; return q; }
        }
    }
    for (const Vector3& t : tries) if (roomWithin(t, 0.22f)) return t;
    return g_pos;
}

// You stand hidden and frozen while the camera flies: written down, as in the fitting room, so that a reload of the mods in the middle of it,
// or a fault of ours, never leaves you like that.
std::wstring youFile() { return util::dataDir() + L"rearrange.tmp"; }
void giveYouBack(const Ped& me) {
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    STREAMING::CLEAR_FOCUS();
    if (game::exists(me)) ENTITY::SET_ENTITY_VISIBLE(me, TRUE), ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    DeleteFileW(youFile().c_str());
}
void leftOver() {
    FILE* f = _wfopen(youFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    unsigned long long a = 0, b = 0;
    const int n = fscanf_s(f, "%lu %llu %llu", &run, &a, &b);
    fclose(f);
    Ped p{};
    p.a = a, p.b = b;
    if (n != 3 || run != GetCurrentProcessId()) { DeleteFileW(youFile().c_str()); return; }
    giveYouBack(p);
    util::log("rearrange: the mod was reloaded in Rearrange House: out of it");
}
void letGo() {  // the homes' code has faulted: nothing is worked out any more, only you are let go
    if (!g_on) return;
    dropPreview();
    g_on = g_want = g_tray = g_shop = false, g_held = -1;
    g_pieces.erase(std::remove_if(g_pieces.begin(), g_pieces.end(), [](const Piece& p) { return p.safe; }), g_pieces.end());
    if (g_cam >= 0) CAM::SET_CAM_ACTIVE(g_cam, FALSE), CAM::DESTROY_CAM(g_cam, FALSE);
    g_cam = -1;
    giveYouBack(game::me());
    util::log("rearrange: out of it after the fault");
}

void enterMode() {
    const int i = homeYouAreIn();
    if (i < 0 || !owned(g_homes[size_t(i)])) { g_want = false; return util::notify("Rearrange House works inside a home of yours"); }
    g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
    if (g_cam < 0) { g_want = false; return util::notify("Rearrange House: the game made no camera"); }
    if (game::exists(g_seatedEnt)) standUpNow(false);
    g_home = i;
    const Vector3 gp = CAM::GET_GAMEPLAY_CAM_COORD(), gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const bool deg = game::rotUnitsKnown() ? game::rotIsDegrees() : (std::fabs(gr.x) > 3.2f || std::fabs(gr.z) > 6.4f);
    const float k = deg ? 0.01745329f : 1.f;
    g_yaw = gr.z * k, g_pitch = -0.55f;
    g_pos = game::vec(gp.x, gp.y, gp.z + 1.2f);
    startView(g_yaw);
    g_vel = game::vec(0, 0, 0);
    g_haveGp = false;
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    const Ped me = game::me();
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(me, FALSE);
    if (FILE* f = _wfopen(youFile().c_str(), L"wb")) fprintf(f, "%lu %llu %llu\n", GetCurrentProcessId(), (unsigned long long)me.a, (unsigned long long)me.b), fclose(f);
    g_on = true, g_want = false;
    g_tray = false, g_held = -1, g_presses.clear();
    say("Rearranging " + g_homes[size_t(i)].label);
    g_shopFromPhone = false;
    if (!g_shopFirst.empty()) {  // See It in the Room, on the phone: Buy opens on that piece
        if (shopGoTo(g_shopFirst)) g_shop = true, g_shopFromPhone = true, g_shopMoved = 0, g_shopWant = util::now() + 0.4, util::log("rearrange: buy: open (%s, from the phone)", g_shopFirst.c_str());
        g_shopFirst.clear();
    }
}
void putBack();
void leaveMode() {
    if (g_shop) shopClose();
    if (g_held >= 0) putBack();
    g_undo.clear();
    if (g_cam >= 0) CAM::SET_CAM_ACTIVE(g_cam, FALSE), CAM::DESTROY_CAM(g_cam, FALSE);
    g_cam = -1;
    giveYouBack(game::me());
    g_on = false, g_tray = false;
    g_afterUntil = util::now() + 3.0;
    saveFurniture();
    g_bedsAt = 0, g_spotsAt = 0;
    util::log("rearrange: done");
}

// Picking up: your piece as it is; the house's own thing becomes a piece of yours (a copy where it stands, the original
// hidden), then is picked up.
// ---- undo (2026-12-16): Backspace / D-pad down steps back through what was placed or stored this time, up to 20 ----
// What piece k (and its riders) looked like before this change: from = its pose then; stored = it was in storage then
void remember(int k, Vector3 from, float fromHd, bool stored) {
    if (k < 0 || k >= int(g_pieces.size())) return;
    Undo u;
    u.label = g_pieces[size_t(k)].label;
    u.moved.push_back({g_pieces[size_t(k)].nr, g_pieces[size_t(k)].key, from, fromHd, stored});
    if (g_ridersOf == k)
        for (const Rider& r : g_riders)
            if (r.k >= 0 && r.k < int(g_pieces.size())) u.moved.push_back({g_pieces[size_t(r.k)].nr, r.key, g_pieces[size_t(r.k)].at, g_pieces[size_t(r.k)].heading, false});
    g_undo.push_back(u);
    if (g_undo.size() > 20) g_undo.erase(g_undo.begin());
}
void undo() {
    if (g_undo.empty()) return say("Nothing to undo");
    const Undo u = g_undo.back();
    g_undo.pop_back();
    int back = 0;
    for (const Was& w : u.moved) {
        Piece* const it = pieceNr(w.nr);  // that very piece, not one like it that took its place in the list
        if (!it || it->key != w.key) continue;  // gone since (sold, thrown away)
        Piece& p = *it;
        ++back;
        if (w.stored) {  // it came out of storage: back in
            if (game::exists(p.e)) game::deleteEntity(p.e);
            p.e = Entity{}, p.stored = true;
            continue;
        }
        p.at = w.at, p.heading = w.hd;
        if (p.stored || !game::exists(p.e)) {  // it went to storage: out again where it was
            jobs::post("undo", [nr = p.nr, mark = parts::counted(g_busy)] {
                std::string why;
                if (!comeBack(nr, &why)) return util::log("rearrange: undo: %s", why.c_str());
                if (Piece* q = pieceNr(nr)) q->stored = false, saveFurniture();
            });
            continue;
        }
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, p.at, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(p.e, p.heading);
        ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, 0);
        ENTITY::FREEZE_ENTITY_POSITION(p.e, TRUE);
    }
    saveFurniture();
    say(back ? "Undone: " + u.label + " is back as it was" : u.label + " is gone: that can't be undone");
}

void houseRiders(int k);
int g_holdNo = 0;  // counts what you took in hand: a place worked out for the piece before isn't this one's
void hold(int k, bool fromStore) {
    Piece& p = g_pieces[size_t(k)];
    g_held = k, g_heldFrom = p.at, g_heldFromHd = p.heading, g_heldHd = p.heading, g_heldFromStore = fromStore;
    g_heldOk = !fromStore, g_fitHd = 99.f, g_noRoomAt = 0;
    float fz = 0;
    ++g_holdNo;
    g_heldLift = !fromStore && floorAt(p.at.x, p.at.y, p.at.z + 0.3f, &fz) ? std::clamp(p.at.z - fz - baseLift(p.key), -0.3f, 0.6f) : 0.f;
    if (game::exists(p.e)) ENTITY::SET_ENTITY_COLLISION(p.e, FALSE, FALSE, 0);
    if (!fromStore) gatherRiders(k), houseRiders(k);
}
// The safe (issue #16): in hand it's a piece like the others; put down, its place is written where the safe's is kept.
bool isTheSafe(const Entity& e) {
    if (g_home < 0 || !game::exists(e)) return false;
    const auto it = g_safes.find(g_homes[size_t(g_home)].id);
    return it != g_safes.end() && it->second == e;
}
void holdSafe() {
    Piece p;
    p.home = g_homes[size_t(g_home)].id, p.model = kSafeName, p.label = "Safe", p.key = util::modelKey(kSafeName);
    p.at = game::coords(g_hover), p.heading = game::heading(g_hover), p.e = g_hover, p.safe = true;
    g_pieces.push_back(p);
    hold(int(g_pieces.size()) - 1, false);
}
void dropSafe() {  // no longer in hand: it isn't one of your pieces
    g_hoverPiece = -1;
    g_pieces.erase(std::remove_if(g_pieces.begin(), g_pieces.end(), [](const Piece& p) { return p.safe; }), g_pieces.end());
}
// tintTo: the copy in that colour (Colour on one of the house's things); else the original's own colour
void takeOver(Entity e, bool thenHold, bool toStore, int rideOn = -1, int tintTo = -1) {
    const uint64_t key = game::modelOf(e);
    const Vector3 at = game::coords(e);
    const float hd = game::heading(e);
    const std::string id = g_homes[size_t(g_home)].id;
    Piece p;
    p.home = id, p.model = util::fmt("0x%016llX", (unsigned long long)key), p.label = houseName(key), p.key = key, p.at = at, p.heading = hd, p.house = true;
    p.tint = tintTo >= 0 ? tintTo : std::max(0, OBJECT::GET_OBJECT_TINT_INDEX(e));
    Gone g;
    g.home = id, g.key = key, g.at = at, g.e = e;
    if (toStore) {
        hideObj(e);
        p.stored = true;
        g_pieces.push_back(p), g_gone.push_back(g);
        saveFurniture(), saveGone();
        return say(p.label + " put in storage");
    }
    const bool posted = jobs::post("take over", [p, g, thenHold, rideOn, mark = parts::counted(g_busy)]() mutable {
        std::string why;
        if (!makePiece(&p, &why)) return say(p.label + ": " + why);
        if (game::exists(g.e)) hideObj(g.e);
        g_pieces.push_back(p), g_gone.push_back(g);
        saveFurniture(), saveGone();
        if (thenHold && g_on) hold(int(g_pieces.size()) - 1, false);
        if (rideOn >= 0 && g_held == rideOn && g_ridersOf == rideOn) attachRider(rideOn, int(g_pieces.size()) - 1, &g_heldFrom, g_heldFromHd);
    });
    if (!posted) say("Too much at once: try again in a moment");
}
// The house's own things standing on piece k (a vase on its table): taken over as pieces, then riding on it. Found with
// probes straight down over its top (4 x 4), objects only; the hidden originals have no collision and aren't found.
void houseRiders(int k) {
    if (k < 0 || k >= int(g_pieces.size())) return;
    const Piece p = g_pieces[size_t(k)];
    const Box b = modelBox(p.key);
    if (!b.ok || b.z1 - b.z0 < 0.2f || !game::exists(p.e)) return;
    const float top = p.at.z + b.z1, cs = std::cos(p.heading), sn = std::sin(p.heading);
    std::vector<Entity> seen;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            const float lx = b.x0 + (b.x1 - b.x0) * (0.125f + 0.25f * float(i)), ly = b.y0 + (b.y1 - b.y0) * (0.125f + 0.25f * float(j));
            const float x = p.at.x + lx * cs - ly * sn, y = p.at.y + lx * sn + ly * cs;
            const Hit h = probe(game::vec(x, y, top + 0.9f), game::vec(x, y, top - 0.03f), 16, p.e);
            if (!h.ok || !game::exists(h.e) || ourPiece(h.e)) continue;
            bool dup = false;
            for (const Entity& e : seen) dup = dup || e == h.e;
            if (dup) continue;
            seen.push_back(h.e);
            const uint64_t key = game::modelOf(h.e);
            const Box bq = modelBox(key);
            if (!bq.ok || bq.z1 - bq.z0 > 1.6f) continue;  // tall things lean on walls, not on tables
            const float base = game::coords(h.e).z + bq.z0;
            if (std::fabs(base - top) > 0.06f) continue;
            takeOver(h.e, false, false, k);
        }
    if (!seen.empty()) util::log("homes: %zu of the house's things over %s", seen.size(), p.label.c_str());
}
void toStorage(int k) {
    Piece& p = g_pieces[size_t(k)];
    if (g_ridersOf == k && !g_riders.empty()) say(std::to_string(g_riders.size()) + " thing(s) on it went to storage too"), releaseRiders(true);
    if (game::exists(p.e)) game::deleteEntity(p.e);
    p.e = Entity{}, p.stored = true;
    if (g_held == k) g_held = -1;
    saveFurniture();
    say(p.label + " put in storage");
}
void takeOut(int k) {  // from storage to the crosshair, picked up (from another home's storage: it moves here)
    Piece& p = g_pieces[size_t(k)];
    if (p.home != g_homes[size_t(g_home)].id) {
        util::log("rearrange: %s moved here from %s", p.label.c_str(), homeLabel(p.home).c_str());
        p.home = g_homes[size_t(g_home)].id;
    }
    p.at = g_aim.ok ? g_aim.at : game::vec(g_pos.x + dir().x * 3.f, g_pos.y + dir().y * 3.f, g_pos.z - 1.f);
    p.heading = g_yaw;  // its front (-y) to you
    const bool posted = jobs::post("take out", [nr = p.nr, label = p.label, mark = parts::counted(g_busy)] {
        std::string why;
        if (!comeBack(nr, &why)) return say(label + ": " + why);
        Piece* const q = pieceNr(nr);
        if (!q) return;
        if (!g_on) { game::deleteEntity(q->e), q->e = Entity{}; return; }  // you left meanwhile: it stays in storage
        q->stored = false;
        hold(int(q - &g_pieces[0]), true);
    });
    if (!posted) say("Too much at once: try again in a moment");
}
void putBack() {  // what's held goes back where it was (from storage: back in storage)
    if (g_held < 0 || g_held >= int(g_pieces.size())) { g_held = -1; return; }
    Piece& p = g_pieces[size_t(g_held)];
    if (p.buying) { dropPreview(); return; }
    if (g_heldFromStore) { const int k = g_held; g_held = -1; toStorage(k); return; }
    p.at = g_heldFrom, p.heading = g_heldFromHd;
    if (game::exists(p.e)) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, p.at, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(p.e, p.heading);
        ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, 0);
    }
    releaseRiders(false);
    g_held = -1;
    dropSafe();
}
void place() {
    Piece& p = g_pieces[size_t(g_held)];
    if (!g_heldOk) return say("No room here: point at a clearer spot");
    if (p.safe) {
        g_ini.set("safeat." + p.home, util::fmt("%.2f,%.2f,%.2f,%.3f", p.at.x, p.at.y, p.at.z, p.heading)), saveIni();
        for (Spot& sp : g_spots) if (sp.kind == Use::Safe && sp.home == g_home) sp.at = game::vec(p.at.x, p.at.y, p.at.z + 0.5f);  // kept clear there from now on
        util::log("rearrange: the safe stands at %.2f %.2f %.2f now, turned %.2f", p.at.x, p.at.y, p.at.z, p.heading);
    } else remember(g_held, g_heldFrom, g_heldFromHd, g_heldFromStore);
    if (game::exists(p.e)) {
        ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, 0);
        ENTITY::FREEZE_ENTITY_POSITION(p.e, TRUE);
    }
    releaseRiders(false);
    g_held = -1;
    dropSafe();
    saveFurniture();
}
void discard(int k) {  // from storage: yours sold for half, the house's thrown away
    const Piece p = g_pieces[size_t(k)];
    // the money on the worker: the game's answer can take seconds, and the camera stood still for them
    if (!p.house && p.price > 0 && !jobs::post("furniture sold", [half = p.price / 2] { refund(half); })) return say("Too much at once: try again in a moment");
    g_pieces.erase(g_pieces.begin() + long(k));
    g_selPiece = -1, g_carrying = -1;
    saveFurniture();
    say(p.house ? p.label + " thrown away" : p.label + " sold for " + money(p.price / 2));
}

// The middle of a model's footprint, from its origin (some, like beds, have theirs at one end): the crosshair holds the
// middle. GET_MODEL_DIMENSIONS, read into 32-byte buffers as vehicles.cpp does. Cached per model; (0, 0) if implausible.
std::pair<float, float> middleOf(uint64_t key) {
    static std::map<uint64_t, std::pair<float, float>> cache;
    const auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    std::pair<float, float> c{0.f, 0.f};
    const float w = mx[0] - mn[0], l = mx[1] - mn[1];
    if (std::isfinite(w) && std::isfinite(l) && w > 0.f && l > 0.f && w < 20.f && l < 20.f) c = {(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2};
    util::log("rearrange: model %016llX is %.2f x %.2f m, middle %.2f %.2f from its origin", (unsigned long long)key, w, l, c.first, c.second);
    return cache[key] = c;
}
// Where the held piece goes: on what the crosshair rests on (a floor, a table), out from a wall it's pointed at.
bool placeAt(Vector3* out) {
    if (!g_aim.ok) return false;
    Vector3 a = g_aim.at;
    if (g_aim.normal.z < 0.6f) a = game::vec(a.x + g_aim.normal.x * 0.4f, a.y + g_aim.normal.y * 0.4f, a.z);
    float z = 0;
    const bool big = g_held >= 0 && g_held < int(g_pieces.size()) && floorOnly(g_pieces[size_t(g_held)].key);
    if (big) {  // the building's floor under the crosshair, down past furniture (frozen pieces stop flag-1 probes too; the floor
                // itself is an entity in some interiors, but not an object)
        float from = a.z + 0.2f;
        Entity skip = g_pieces[size_t(g_held)].e;
        bool got = false;
        for (int i = 0; i < 6 && !got; ++i) {
            const Hit h = probe(game::vec(a.x, a.y, from), game::vec(a.x, a.y, from - 3.f), 1, skip);
            if (!h.ok) break;
            if (game::exists(h.e) && ENTITY::IS_ENTITY_AN_OBJECT(h.e)) skip = h.e, from = h.at.z - 0.01f;
            else z = h.at.z, got = true;
        }
        if (!got) return false;
    } else if (g_aim.normal.z >= 0.6f) z = a.z;  // on what the crosshair rests on: a floor, a table
    else if (!floorAt(a.x, a.y, a.z + 0.2f, &z)) return false;
    const float base = g_held >= 0 && g_held < int(g_pieces.size()) ? baseLift(g_pieces[size_t(g_held)].key) : 0.f;
    *out = game::vec(a.x, a.y, z + base + (big ? std::min(g_heldLift, 0.05f) : g_heldLift));
    return true;
}

// ---- Buy (2026-12-16): the furniture catalogue inside Rearrange, as The Sims' buy mode. The piece under the crosshair is
// the real thing, held as anything else (room check, snapping, turning); A / Enter pays for it and puts it there. ----
bool g_shop = false;
int g_shopCat = 0, g_shopItem = 0, g_shopGen = 0;  // the kind (v1.21: armchairs, not all chairs) and the design in it
int g_shopVar = 0;      // which of the design's colours
double g_shopWant = 0;  // when the chosen piece is shown (browsing quickly loads only the one you stop at)
double g_shopMoved = 0;
int g_shopSort = 0;     // 0 by name, 1 cheapest first, 2 dearest first (Y / Tab)
const char* kShopSorts[] = {"by name", "cheapest first", "dearest first"};
// A kind's designs, each with its colours (places in g_furn)
const std::vector<std::vector<int>>& shopDesigns(int kind) {
    static std::vector<std::vector<int>> v;
    static int was = -1, sorted = -1;
    static size_t of = 0;
    if (was == kind && sorted == g_shopSort && of == g_furn.size()) return v;
    was = kind, sorted = g_shopSort, of = g_furn.size();
    v.clear();
    if (kind < 0 || kind >= int(g_furnKinds.size())) return v;
    std::map<std::string, size_t> at;
    for (int i = 0; i < int(g_furn.size()); ++i) {
        const Furn& f = g_furn[size_t(i)];
        if (f.kind != g_furnKinds[size_t(kind)].kind || f.cat != g_furnKinds[size_t(kind)].cat) continue;
        const auto it = at.find(f.design);
        if (it != at.end()) v[it->second].push_back(i);
        else at[f.design] = v.size(), v.push_back({i});
    }
    std::stable_sort(v.begin(), v.end(), [](const std::vector<int>& a, const std::vector<int>& b) {
        const Furn &x = g_furn[size_t(a[0])], &y = g_furn[size_t(b[0])];
        return g_shopSort == 0 ? x.label < y.label : g_shopSort == 1 ? x.price < y.price : x.price > y.price;
    });
    return v;
}
const Furn* shopChosen() {
    const auto& d = shopDesigns(g_shopCat);
    if (d.empty()) return nullptr;
    g_shopItem = std::clamp(g_shopItem, 0, int(d.size()) - 1);
    const std::vector<int>& c = d[size_t(g_shopItem)];
    g_shopVar = std::clamp(g_shopVar, 0, int(c.size()) - 1);
    return &g_furn[size_t(c[size_t(g_shopVar)])];
}
bool shopGoTo(const std::string& model) {  // Buy stands on that piece
    for (size_t k = 0; k < g_furnKinds.size(); ++k) {
        const auto& d = shopDesigns(int(k));
        for (size_t i = 0; i < d.size(); ++i)
            for (size_t c = 0; c < d[i].size(); ++c)
                if (g_furn[size_t(d[i][c])].model == model) { g_shopCat = int(k), g_shopItem = int(i), g_shopVar = int(c); return true; }
    }
    return false;
}
void shopPreview() {  // the chosen piece, at the crosshair, held
    dropPreview();
    const Furn* chosen = shopChosen();
    if (!chosen) return;
    const Furn f = *chosen;
    Piece p;
    p.home = g_homes[size_t(g_home)].id, p.model = f.model, p.label = f.label, p.key = util::modelKey(f.model), p.price = f.price, p.buying = true;
    p.at = g_aim.ok ? g_aim.at : game::vec(g_pos.x + dir().x * 3.f, g_pos.y + dir().y * 3.f, g_pos.z - 1.f);
    p.heading = g_yaw;  // its front (-y, as in the photos) to you, its back to the wall you look at (before 1.21 it was the other way round)
    const int gen = ++g_shopGen;
    g_shopWant = 0;
    jobs::post("buy preview", [p, gen]() mutable {
        if (gen != g_shopGen || !g_shop || !g_on) return;
        std::string why;
        if (!makePiece(&p, &why)) return say(p.label + ": " + why);
        if (gen != g_shopGen || !g_shop || !g_on) { game::deleteEntity(p.e); return; }
        g_pieces.push_back(p);
        hold(int(g_pieces.size()) - 1, true);
    });
}
// The catalogue's photos (phone\thumbs\<model>.jpg, 160 x 90 from the photo studio's), loaded as they're shown. Textures
// can't be freed, so at most 900 are loaded (58 KB each); past that the names alone show.
int shopThumb(const std::string& model, bool load = true) {
    static std::map<std::string, int> tex;
    const auto it = tex.find(model);
    if (it != tex.end()) return it->second;
    if (tex.size() >= 900 || !load) return -2;  // not loaded (rushing past pictures doesn't load them): not the same as having none
    const std::wstring w = util::dataDir() + L"phone\\thumbs\\" + std::wstring(model.begin(), model.end()) + L".jpg";
    int id = -1;
    if (util::fileExists(w)) {
        std::string path;
        for (wchar_t c : w) path += char(c < 128 ? c : '?');
        id = createTexture(path.c_str());
    }
    tex[model] = id;
    return id;
}
// Copy (The Sims' eyedropper): Buy opens on the piece under the crosshair, if the catalogue sells it
void shopCopy() {
    if (!game::exists(g_hover)) return say("Point at a piece of furniture to copy it");
    if (isTheSafe(g_hover)) return say("One safe is all a home gets");
    const uint64_t key = game::modelOf(g_hover);
    for (const Furn& f : g_furn)
        if (util::modelKey(f.model) == key && shopGoTo(f.model)) {
            g_shop = true, g_tray = false;
            util::log("rearrange: buy: open (copy of %s)", f.label.c_str());
            return shopPreview();
        }
    say("The catalogue doesn't sell that piece");
}
void shopOpen() {
    if (g_furnKinds.empty()) return say("The furniture list is empty");
    g_shop = true, g_tray = false;
    g_shopCat = std::clamp(g_shopCat, 0, int(g_furnKinds.size()) - 1);
    shopPreview();
    util::log("rearrange: buy: open");
}
void shopClose() {
    dropPreview();
    g_shop = false;
    util::log("rearrange: buy: closed");
}
void shopBuy() {
    if (g_held < 0 || g_held >= int(g_pieces.size()) || !g_pieces[size_t(g_held)].buying) return;
    if (!g_heldOk) return say("No room here: point at a clearer spot");
    // On the worker: the game's answer to a payment can take seconds. The piece stays where you put it meanwhile, and no key does anything.
    const bool posted = jobs::post("buy here", [bought = g_pieces[size_t(g_held)], mark = parts::counted(g_busy), still = parts::held(g_paying)]() mutable {
        std::string how;
        if (!pay(bought.price, &how)) return say(how);
        Piece* const q = pieceNr(bought.nr);
        const std::string line = util::fmt("%s bought for %s (%s)", bought.label.c_str(), money(bought.price).c_str(), how.c_str());
        if (!q || !g_on || g_held < 0 || g_held >= int(g_pieces.size()) || &g_pieces[size_t(g_held)] != q) {  // you were taken out of here meanwhile (a death)
            if (q) q->buying = false, saveFurniture();
            else bought.buying = false, bought.stored = true, bought.e = Entity{}, g_pieces.push_back(bought), saveFurniture();
            return util::notify("%s", (line + (q ? "" : ": it's in storage")).c_str());
        }
        q->buying = false;
        place();
        say(line);
        if (g_shop) shopPreview();  // the same piece again, to place another
    });
    if (!posted) say("Too much at once: try again in a moment");
}
void shopKey(int vk, bool ok, bool del, bool back) {
    const bool left = vk == VK_LEFT || vk == VK_GAMEPAD_DPAD_LEFT, right = vk == VK_RIGHT || vk == VK_GAMEPAD_DPAD_RIGHT;
    const bool up = vk == VK_UP || vk == VK_GAMEPAD_DPAD_UP, down = vk == VK_DOWN || vk == VK_GAMEPAD_DPAD_DOWN;
    auto moved = [] { dropPreview(), ++g_shopGen, g_shopMoved = util::now(), g_shopWant = util::now() + 0.3; };  // shown when you stop on it
    if (left || right) {
        const int n = int(shopDesigns(g_shopCat).size());
        if (n > 0) g_shopItem = (g_shopItem + (right ? 1 : -1) + n) % n;
        g_shopVar = 0;
        return moved();
    }
    if (up || down) {
        const int n = int(g_furnKinds.size());
        g_shopCat = (g_shopCat + (down ? 1 : -1) + n) % n, g_shopItem = 0, g_shopVar = 0;
        return moved();
    }
    if (del) {  // the next department (v1.21: 19 of them, 80 kinds)
        const int n = int(g_furnKinds.size());
        const std::string cat = g_furnKinds[size_t(g_shopCat)].cat;
        int k = g_shopCat;
        for (int i = 0; i < n && g_furnKinds[size_t(k)].cat == cat; ++i) k = (k + 1) % n;
        g_shopCat = k, g_shopItem = 0, g_shopVar = 0;
        return moved();
    }
    if (vk == 'V' || vk == VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON) {  // the design's next colour
        const auto& d = shopDesigns(g_shopCat);
        const int n = d.empty() ? 0 : int(d[size_t(std::clamp(g_shopItem, 0, int(d.size()) - 1))].size());
        if (n < 2) return say("It comes in one color");
        g_shopVar = (g_shopVar + 1) % n;
        return moved();
    }
    if (ok) return shopBuy();
    if (vk == VK_TAB || vk == VK_GAMEPAD_Y) {
        g_shopSort = (g_shopSort + 1) % 3, g_shopItem = 0, g_shopVar = 0;
        moved();
        return say(std::string("Sorted ") + kShopSorts[g_shopSort]);
    }
    if (back || vk == 'F') return g_shopFromPhone && back ? leaveMode() : shopClose();
}

// ---- Colour (2026-12-16): the game's own colour variants of a model (white, greys, black, creams...), 8 tried in turn ----
constexpr int kTints = 8;
void recolour() {
    int k = g_held >= 0 ? g_held : g_hoverPiece;
    if ((k >= 0 && k < int(g_pieces.size()) && g_pieces[size_t(k)].safe) || (k < 0 && isTheSafe(g_hover))) return say("The safe comes in one color");
    if (k >= 0 && k < int(g_pieces.size()) && game::exists(g_pieces[size_t(k)].e)) {
        Piece& p = g_pieces[size_t(k)];
        p.tint = (p.tint + 1) % kTints;
        OBJECT::SET_OBJECT_TINT_INDEX(p.e, p.tint);
        if (k != g_held) ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, 0), ENTITY::FREEZE_ENTITY_POSITION(p.e, TRUE);  // a new colour can leave it without
        if (!p.buying) saveFurniture();
        return say(util::fmt("%s: color %d of %d", p.label.c_str(), p.tint + 1, kTints));
    }
    if (game::exists(g_hover)) {  // one of the house's own: a copy of it in its place becomes yours, in the next colour
        const int next = (std::max(0, OBJECT::GET_OBJECT_TINT_INDEX(g_hover)) + 1) % kTints;
        takeOver(g_hover, false, false, -1, next);
        return say(util::fmt("%s: color %d of %d", houseName(game::modelOf(g_hover)).c_str(), next + 1, kTints));
    }
    say("Point at a piece of furniture to color it");
}

// The house's own things you moved or stored, in the home being rearranged
int houseMoved() {
    if (g_home < 0) return 0;
    const std::string& id = g_homes[size_t(g_home)].id;
    int n = 0;
    for (const Piece& p : g_pieces) n += p.house && p.home == id;
    return n;
}
// Everything of the house's goes back where the house had it: our copies go, the hidden originals come back. Your own
// furniture stays; a piece of yours that stood on a moved house table is set down on the floor under it.
void resetHouse() {
    if (g_home < 0 || g_held >= 0) return;
    const std::string id = g_homes[size_t(g_home)].id;
    std::vector<int> drop;
    for (size_t k = 0; k < g_pieces.size(); ++k) {
        const Piece& q = g_pieces[k];
        if (q.house || q.stored || q.home != id || !game::exists(q.e)) continue;
        for (const Piece& h : g_pieces)
            if (h.house && h.home == id && !h.stored && game::exists(h.e) && standsOn(q, h)) { drop.push_back(int(k)); break; }
    }
    for (int k : drop) {
        Piece& q = g_pieces[size_t(k)];
        float z = 0;
        if (floorAt(q.at.x, q.at.y, q.at.z - 0.05f, &z)) {
            q.at.z = z;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(q.e, q.at, FALSE, FALSE, FALSE, 0.f);
        }
    }
    int n = 0;
    for (size_t k = g_pieces.size(); k-- > 0;)
        if (g_pieces[k].house && g_pieces[k].home == id) {
            if (game::exists(g_pieces[k].e)) game::deleteEntity(g_pieces[k].e);
            g_pieces.erase(g_pieces.begin() + long(k));
            ++n;
        }
    forgetHome(id);  // the originals shown again, and no longer hidden when the house loads
    g_undo.clear(), g_riders.clear(), g_ridersOf = -1, g_hoverPiece = -1, g_selPiece = -1, g_resetArmed = 0;
    saveFurniture();
    say(util::fmt("%d of the house's own thing(s) back where the house had them", n) + (drop.empty() ? "" : util::fmt("; %d of yours set down on the floor", int(drop.size()))));
}

void act(int vk) {
    const bool ok = vk == VK_RETURN || vk == VK_GAMEPAD_A || vk == VK_LBUTTON;
    const bool del = vk == VK_DELETE || vk == VK_GAMEPAD_X;
    const bool back = vk == VK_ESCAPE || vk == VK_GAMEPAD_B || vk == VK_RBUTTON;
    const bool trayKey = vk == VK_TAB || vk == VK_GAMEPAD_Y;
    if (g_busy && !(back && !g_shop && !g_tray && g_held < 0)) return;  // (leaving is always possible)
    if (g_shop) return shopKey(vk, ok, del, back);
    if (g_tray) {
        std::vector<int> st = stored();
        if (st.empty()) g_tray = false;
        if (vk == VK_LEFT || vk == VK_GAMEPAD_DPAD_LEFT || vk == 'A') g_traySel = std::max(0, g_traySel - 1), g_discardArmed = 0;
        else if (vk == VK_RIGHT || vk == VK_GAMEPAD_DPAD_RIGHT || vk == 'D') g_traySel = std::min(int(st.size()) - 1, g_traySel + 1), g_discardArmed = 0;
        else if (ok && !st.empty()) { g_tray = false; takeOut(st[size_t(std::clamp(g_traySel, 0, int(st.size()) - 1))]); }
        else if (del && !st.empty()) {
            if (util::now() < g_discardArmed) { g_discardArmed = 0; discard(st[size_t(std::clamp(g_traySel, 0, int(st.size()) - 1))]); }
            else { g_discardArmed = util::now() + 3.0; }
        } else if (back || trayKey) g_tray = false;
        return;
    }
    const bool undoKey = vk == VK_BACK || vk == VK_GAMEPAD_DPAD_DOWN;
    if (g_held >= 0) {
        if (vk == 'V' || vk == VK_GAMEPAD_DPAD_LEFT) return recolour();
        if (ok) place();
        else if (del && g_pieces[size_t(g_held)].safe) say("The safe can be moved, not put away");
        else if (del) {
            if (!g_heldFromStore) remember(g_held, g_heldFrom, g_heldFromHd, false);
            toStorage(g_held);
        } else if (back) putBack();
        return;
    }
    if (undoKey) return g_resetArmed = 0, undo();
    if (vk == 'F' || vk == VK_GAMEPAD_DPAD_RIGHT) return g_resetArmed = 0, shopOpen();
    if (vk == 'V' || vk == VK_GAMEPAD_DPAD_LEFT) return g_resetArmed = 0, recolour();
    if (vk == 'G' || vk == VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON) return g_resetArmed = 0, shopCopy();
    if (vk == 'T' || vk == VK_GAMEPAD_VIEW) {  // tidy up (v1.18, issue #9d), or the mess back (not L3: held, it flies faster)
        g_resetArmed = 0;
        const int hi = g_home;
        jobs::post("tidy", [hi] { say(tidyToggle(hi)); g_tidyAt = 0; });
        return;
    }
    if (vk == VK_HOME || vk == VK_GAMEPAD_DPAD_UP) {  // the house's things back, on a second press within 4 s
        const int n = houseMoved();
        if (n == 0) return say("None of the house's own things have been moved");
        if (util::now() < g_resetArmed) return resetHouse();
        g_resetArmed = util::now() + 4.0;
        return say(util::fmt("Press again to put %d of the house's own thing(s) back where the house had them", n));
    }
    g_resetArmed = 0;
    if (ok) {
        if (g_hoverPiece >= 0) hold(g_hoverPiece, false);
        else if (isTheSafe(g_hover)) holdSafe();
        else if (game::exists(g_hover)) takeOver(g_hover, true, false);
    } else if (del && isTheSafe(g_hover)) say("The safe can be moved, not put away");
    else if (del) {
        if (g_hoverPiece >= 0) {
            gatherRiders(g_hoverPiece);  // what's on it goes to storage with it
            remember(g_hoverPiece, g_pieces[size_t(g_hoverPiece)].at, g_pieces[size_t(g_hoverPiece)].heading, false);
            toStorage(g_hoverPiece);
        }
        else if (game::exists(g_hover)) takeOver(g_hover, false, true);
    } else if (trayKey) {
        if (stored().empty()) say("Storage is empty: buy furniture on the phone, or put things away here");
        else g_tray = true, g_traySel = std::clamp(g_traySel, 0, int(stored().size()) - 1);
    } else if (back) leaveMode();
}

// What's under the crosshair: a piece of yours, or the house's own object (inside the home, not the safe or a job's tool).
bool hoverOn(const Entity& e) {
    for (int k = 0; k < int(g_pieces.size()); ++k)
        if (g_pieces[size_t(k)].e == e) { g_hoverPiece = k, g_hover = e; return true; }
    if (isTheSafe(e)) { g_hover = e; return true; }
    for (const auto& kv : g_safes) if (kv.second == e) return false;
    for (const auto& kv : g_jobItems) if (kv.second == e) return false;
    if (!onFootprint(g_homes[size_t(g_home)], game::coords(e), 0.5f)) return false;
    g_hover = e;
    return true;
}
bool smallBox(const Box& b) { return b.ok && b.x1 - b.x0 <= 0.9f && b.y1 - b.y0 <= 0.9f && b.z1 - b.z0 <= 0.9f; }
// The nearest of your small pieces (90 cm at most each way) whose box the line from `a` along `d` enters before `most` metres
int smallOnLine(Vector3 a, Vector3 d, float most) {
    int best = -1;
    float bestT = most;
    for (int k = 0; k < int(g_pieces.size()); ++k) {
        const Piece& p = g_pieces[size_t(k)];
        if (p.stored || p.home != g_homes[size_t(g_home)].id || !game::exists(p.e)) continue;
        const Box b = modelBox(p.key);
        if (!smallBox(b)) continue;
        const float c = std::cos(p.heading), s = std::sin(p.heading), wx = a.x - p.at.x, wy = a.y - p.at.y;  // into the piece's own axes
        const float o[3] = {wx * c + wy * s, -wx * s + wy * c, a.z - p.at.z}, v[3] = {d.x * c + d.y * s, -d.x * s + d.y * c, d.z};
        const float lo[3] = {b.x0, b.y0, b.z0}, hi[3] = {b.x1, b.y1, b.z1};
        float t0 = 0.f, t1 = bestT;
        for (int i = 0; i < 3 && t0 <= t1; ++i) {
            if (std::fabs(v[i]) < 1e-5f) { if (o[i] < lo[i] || o[i] > hi[i]) t0 = t1 + 1.f; continue; }
            const float u = (lo[i] - o[i]) / v[i], w = (hi[i] - o[i]) / v[i];
            t0 = std::max(t0, std::min(u, w)), t1 = std::min(t1, std::max(u, w));
        }
        if (t0 <= t1 && t0 > 0.05f) best = k, bestT = t0;
    }
    return best;
}
void aim() {
    const Vector3 d = dir();
    const Entity heldE = g_held >= 0 ? g_pieces[size_t(g_held)].e : Entity{};
    // glass stops the crosshair (options 4): nothing is placed or picked up through a window
    g_aim = probe(g_pos, game::vec(g_pos.x + d.x * 30.f, g_pos.y + d.y * 30.f, g_pos.z + d.z * 30.f), 17, game::exists(heldE) ? heldE : Entity(game::me()), 4);
    g_hover = Entity{}, g_hoverPiece = -1;
    if (g_held >= 0) return;
    // The line meets a small thing of yours: that's the one (a book on a chair, not the chair whose box is around it).
    if (g_aim.ok && game::exists(g_aim.e))
        for (const Piece& p : g_pieces)
            if (p.e == g_aim.e && smallBox(modelBox(p.key)) && hoverOn(g_aim.e)) return;
    // A small thing of yours (a lamp, a vase) is picked by its box, a little before what the line meets: its own shape is so
    // thin that the line slips past it to the sofa behind, or it hasn't got one yet just after it's placed.
    if (const int k = smallOnLine(g_pos, d, g_aim.ok ? game::dist(g_pos, g_aim.at) : 30.f); k >= 0) {
        g_hoverPiece = k, g_hover = g_pieces[size_t(k)].e;
        return;
    }
    if (g_aim.ok && game::exists(g_aim.e) && ENTITY::IS_ENTITY_AN_OBJECT(g_aim.e) && hoverOn(g_aim.e)) return;
    // (Things with no collision, issue #9d's floor clothes, meet no line and the game hands none of them to a script: they're
    // the house's mess, an interior entity set, and Tidy Up (T) takes them away.)
}

void draw() {
    const double now_ = util::now();
    if (now_ - g_tidyAt > 1.0) g_tidyAt = now_, g_tidyState = tidyNow(g_home) ? 2 : messNow(g_home) > 0 ? 1 : 0;
    drawRect(0.4985f, 0.497f, 0.003f, 0.006f, 0xFFFFFFE0);  // the crosshair
    if (game::exists(g_hover)) {
        float x, y;
        const Vector3 c = game::coords(g_hover);
        if (game::worldToScreen(game::vec(c.x, c.y, c.z + 0.3f), &x, &y)) {
            const bool safe = isTheSafe(g_hover);
            const std::string name = safe ? std::string("Safe") : g_hoverPiece >= 0 ? g_pieces[size_t(g_hoverPiece)].label : houseName(game::modelOf(g_hover));
            const bool yours = safe || (g_hoverPiece >= 0 && !g_pieces[size_t(g_hoverPiece)].house);
            drawText(name.c_str(), x, y - 0.03f, 0.02f, 0xFFFFFFFF, 1);
            drawText(yours ? "Yours" : "The house's", x, y - 0.006f, 0.014f, 0xFFFFFFB0, 1);
        }
    }
    std::string line;
    const float low = g_shop ? 0.12f : 0.f;  // the shop's strip sits low: the piece itself stands in the middle of the view (v1.21)
    int looks = 1;
    if (g_shop) {
        const Furn* chosen = shopChosen();
        const std::vector<std::vector<int>>& items = shopDesigns(g_shopCat);
        const int sel = std::clamp(g_shopItem, 0, std::max(0, int(items.size()) - 1));
        const bool still = now_ - g_shopMoved > 0.18;
        auto shown = [&](int k) -> const Furn& { return k == sel && chosen ? *chosen : g_furn[size_t(items[size_t(k)][0])]; };
        drawRect(0.15f, 0.525f + low, 0.70f, 0.26f, 0x000000C8);
        for (int o = -2; o <= 2; ++o) {  // the photos above the names
            const int k = sel + o;
            if (k < 0 || k >= int(items.size())) continue;
            const int t = shopThumb(shown(k).model, still);
            const float w = o == 0 ? 0.125f : 0.1f, x = 0.5f + float(o) * 0.14f - w / 2, y = (o == 0 ? 0.56f : 0.573f) + low;
            if (o == 0) drawRect(x - 0.004f, y - 0.006f, w + 0.008f, w * 0.5625f * 16.f / 9.f + 0.012f, 0xF0609CFF);
            if (t >= 0) drawImage(t, x, y, w, w * 0.5625f * 16.f / 9.f, o == 0 ? 1.f : 0.7f);
            else if (t == -1) {  // no photo of it
                drawRect(x, y, w, w * 0.5625f * 16.f / 9.f, 0x2A2A2EFF);
                drawText("No photo", x + w / 2, y + w * 0.44f, 0.013f, 0xFFFFFF70, 1);
            }
        }
        static int64_t cash = -1, bankNow = -1;
        static double readAt = -10;
        if (now_ - readAt > 1.0) {
            readAt = now_;
            int64_t c = 0, b[4] = {};
            cash = wallet::read(&c) == wallet::Result::Ok ? c : -1;
            bankNow = wallet::balances(b) == wallet::Result::Ok ? b[1] : -1;
        }
        if (cash >= 0 || bankNow >= 0)
            drawText(util::fmt("Cash %s      BuckMe %s", cash >= 0 ? money(cash).c_str() : "?", bankNow >= 0 ? money(bankNow).c_str() : "?").c_str(), 0.84f, 0.532f + low, 0.014f, 0xFFFFFF90, 2);
        if (!g_furnKinds.empty())
            drawText(util::fmt("%s  >  %s  (%d / %d)      %d / %d      %s", g_furnKinds[size_t(g_shopCat)].cat.c_str(), g_furnKinds[size_t(g_shopCat)].kind.c_str(), g_shopCat + 1, int(g_furnKinds.size()),
                               items.empty() ? 0 : sel + 1, int(items.size()), kShopSorts[g_shopSort]).c_str(), 0.5f, 0.532f + low, 0.016f, 0xFFFFFFB0, 1);
        for (int o = -2; o <= 2; ++o) {
            const int k = sel + o;
            if (k < 0 || k >= int(items.size())) continue;
            const Furn& f = shown(k);
            // names are longer now: the ones at the sides are cut to their column, the chosen one is whole
            std::string name = f.label;
            if (o != 0 && name.size() > 22) name = name.substr(0, 20) + "...";
            drawText(name.c_str(), 0.5f + float(o) * 0.14f, (o == 0 ? 0.703f : 0.71f) + low, o == 0 ? (name.size() > 26 ? 0.0165f : 0.021f) : 0.013f, o == 0 ? 0xFFFFFFFF : 0xFFFFFF90, 1);  // (a long one smaller: clear of its neighbors)
            if (o == 0) {
                const int n = looks = int(items[size_t(k)].size());
                drawText((money(f.price) + (n > 1 ? util::fmt("      color %d of %d", g_shopVar + 1, n) : std::string())).c_str(), 0.5f, 0.745f + low, 0.018f, 0x9CF29CFF, 1);
            }
        }
    }
    if (g_busy) line = "One moment...";
    else if (g_shop && g_held >= 0 && now_ - g_noRoomAt < 0.4) line = (g_noRoomWhy.empty() ? std::string("No room there") : "Not there: " + g_noRoomWhy) + "      " + K("D-pad left / right", "Left / Right") + ": piece      " + K("D-pad up / down", "Up / Down") + ": kind      " + K("B", "Esc") + ": close";
    else if (g_shop) line = K("A", "Enter") + ": buy it here      " + K("LB RB", build::keyName('Z') + " " + build::keyName('X')) + ": turn      " + K("D-pad left / right", "Left / Right") + ": piece      " + (looks > 1 ? K("R3", build::keyName('V')) + ": color      " : std::string()) + K("D-pad up / down", "Up / Down") + ": kind      " + K("X", "Delete") + ": department      " + K("Y", "Tab") + ": sort      " + K("B", "Esc") + ": close";
    else if (g_tray) {
        const std::vector<int> st = stored();
        const int sel = std::clamp(g_traySel, 0, std::max(0, int(st.size()) - 1));
        drawRect(0.15f, 0.70f, 0.70f, 0.085f, 0x000000C0);
        drawText(util::fmt("Storage  %d / %d", st.empty() ? 0 : sel + 1, int(st.size())).c_str(), 0.5f, 0.705f, 0.016f, 0xFFFFFFB0, 1);
        for (int o = -2; o <= 2; ++o) {
            const int k = sel + o;
            if (k < 0 || k >= int(st.size())) continue;
            const Piece& p = g_pieces[size_t(st[size_t(k)])];
            const std::string t = p.label + (p.house ? "" : "");
            drawText(t.c_str(), 0.5f + float(o) * 0.14f, 0.735f, o == 0 ? 0.021f : 0.016f, o == 0 ? 0xFFFFFFFF : 0xFFFFFF90, 1);
            if (o == 0 && p.home != g_homes[size_t(g_home)].id) drawText(("In " + homeLabel(p.home)).c_str(), 0.5f, 0.762f, 0.014f, 0x9CC8F2FF, 1);
        }
        if (!st.empty()) {
            const Piece& p = g_pieces[size_t(st[size_t(sel)])];
            line = K("D-pad left / right", "Left / Right") + ": choose      " + K("A", "Enter") + ": place it      " +
                   (util::now() < g_discardArmed ? (p.house ? K("X", "Delete") + " again: throw it away" : K("X", "Delete") + " again: sell for " + money(p.price / 2))
                                                 : (p.house ? K("X", "Delete") + ": throw away" : K("X", "Delete") + ": sell")) + "      " + K("B", "Esc") + ": close";
        }
    } else if (g_held >= 0 && now_ - g_noRoomAt < 0.4 && !g_noRoomWhy.empty()) line = "Not there: " + g_noRoomWhy + "      " + K("B", "Esc") + ": put it back";
    else if (g_held >= 0 && now_ - g_noRoomAt < 0.4) line = "No room there: it stays where it last fit      " + K("LB RB", build::keyName('Z') + " " + build::keyName('X')) + ": turn it      " + K("B", "Esc") + ": put it back";
    else if (g_held >= 0 && g_aim.ok && std::fabs(g_aim.normal.z) < 0.3f && hangable(g_pieces[size_t(g_held)]))
        line = K("A", "Enter / Click") + ": hang it here      " + K("LB RB", build::keyName('Z') + " " + build::keyName('X')) + ": flip it      " + K("X", "Delete") + ": to storage      " + K("B", "Esc") + ": put it back";
    else if (g_held >= 0) line = K("A", "Enter / Click") + ": put it here      " + K("LB RB", build::keyName('Z') + " " + build::keyName('X')) + ": turn      " + K("D-pad left", build::keyName('V')) + ": color      " + (padInUse() ? std::string() : std::string("Ctrl: don't snap      ")) + K("X", "Delete") + ": to storage      " + K("B", "Esc") + ": put it back";
    else {
        const int n = int(stored().size());
        line = (game::exists(g_hover) ? K("A", "Enter / Click") + ": move it      " + K("D-pad left", build::keyName('V')) + ": color      " + K("R3", build::keyName('G')) + ": buy another      " + K("X", "Delete") + ": put it in storage      " : std::string()) +
               K("D-pad right", build::keyName('F')) + ": buy      " + K("Y", "Tab") + util::fmt(": storage (%d)      ", n) + (g_undo.empty() ? std::string() : K("D-pad down", "Backspace") + ": undo      ") +
               (g_tidyState == 1 ? K("View", keyName('T')) + ": tidy up      " : g_tidyState == 2 ? K("View", keyName('T')) + ": the mess back      " : std::string()) +
               (util::now() < g_resetArmed ? K("D-pad up", "Home") + " AGAIN: put the house's things back      " : houseMoved() > 0 ? K("D-pad up", "Home") + ": the house's things back      " : std::string()) + K("B", "Esc") + ": done";
    }
    const float two = bar::line(line, 0.80f + low, 0.019f, 0.045f, 0.80f);
    if (!g_shop || now_ - g_shopMoved > 6.0) drawText((padInUse() ? padNames("Fly: left stick    Up / down: RT, LT    Look: right stick") : "Fly: " + keyName('W') + keyName('A') + keyName('S') + keyName('D') + "    Up / down: Space, " + keyName('Q') + "    Look: mouse    Shift: faster").c_str(), 0.5f, 0.86f + two + (g_shop ? 0.108f : 0.f), 0.014f, 0xFFFFFF90, 1);
    if (util::now() < g_msgUntil) bar::line(g_msg, 0.08f, 0.018f, 0.04f, 0.40f);
}

// Every frame while it's on (true: the mode has the frame).
bool frame(double now) {
    static bool first = true;
    if (first) first = false, leftOver();
    if (!g_on && now < g_afterUntil) {
        util::Pad pd{};
        const bool padHeld = util::padState(&pd) && (pd.buttons & 0x3000);  // A, B
        if (held(VK_ESCAPE) || held(VK_RETURN) || padHeld || now < g_afterUntil - 2.6) blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV), keys::blockAll();
        else g_afterUntil = 0;
    }
    if (g_want && !g_on && g_wantAt > 0 && now - g_wantAt > 120.0) {
        // 2026-12-19: the wait had no end. Start Rearranging, then another app, and Rearrange House began whenever the
        // phone went away, minutes later, in the middle of something else
        g_want = false, g_wantAt = 0;
        util::log("rearrange: dropped, the phone stayed out");
    }
    if (g_want && !g_on) {
        if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE)) {  // starts once the phone is put away
            bar::line("Put the phone away (B, or R) to start rearranging", 0.08f, 0.018f, 0.04f, 0.40f);
            return false;
        }
        enterMode();
        g_last = now;
    }
    if (!g_on) return false;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) { leaveMode(); return false; }
    const float dt = float(std::clamp(now - g_last, 0.0, 0.1));
    g_last = now;
    blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    keys::blockAll();  // our own filter too: VISE's bridge lets keys through blockGameInput (keys.cpp)
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    const bool menus = otherMenuOpen();
    // the mouse and the right stick turn the game's camera: this one follows its changes
    const Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float k = rotDeg() || std::fabs(gr.x) > 3.2f || std::fabs(gr.z) > 6.4f ? 0.01745329f : 1.f;
    if (g_haveGp && !menus) {
        float dy = (gr.z - g_lastGp.z) * k;
        while (dy > 3.14159265f) dy -= 6.2831853f;
        while (dy < -3.14159265f) dy += 6.2831853f;
        g_yaw += dy;
        g_pitch = std::clamp(g_pitch + (gr.x - g_lastGp.x) * k, -1.5f, 1.2f);
    }
    g_lastGp = gr, g_haveGp = true;
    // flying
    util::Pad pad{};
    const bool havePad = util::padState(&pad);
    float fx = 0, fy = 0, fz = 0;
    if (!menus && !g_tray) {
        if (held('W')) fy += 1;
        if (held('S')) fy -= 1;
        if (held('D')) fx += 1;
        if (held('A')) fx -= 1;
        if (held(VK_SPACE) || held('E')) fz += 1;
        if (held('Q') || held('C')) fz -= 1;
        if (havePad) {
            auto ax = [](SHORT v) { const float f = float(v) / 32767.f; return std::fabs(f) < 0.18f ? 0.f : f; };
            fx += ax(pad.lx), fy += ax(pad.ly);
            fz += float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
        }
    }
    const float speed = (held(VK_SHIFT) || held(VK_LSHIFT) || (havePad && (pad.buttons & 0x0040))) ? 9.f : 3.5f;
    const Vector3 fwd = game::vec(-std::sin(g_yaw), std::cos(g_yaw), 0.f), right = game::vec(std::cos(g_yaw), std::sin(g_yaw), 0.f);
    const Vector3 want = game::vec((fwd.x * fy + right.x * fx) * speed, (fwd.y * fy + right.y * fx) * speed, fz * speed);
    const float e = std::min(1.f, dt * 8.f);
    g_vel = game::vec(g_vel.x + (want.x - g_vel.x) * e, g_vel.y + (want.y - g_vel.y) * e, g_vel.z + (want.z - g_vel.z) * e);
    const Home& h = g_homes[size_t(g_home)];
    Vector3 next = game::vec(g_pos.x + g_vel.x * dt, g_pos.y + g_vel.y * dt, g_pos.z + g_vel.z * dt);
    // Down stops 35 cm over whatever is under the camera (2026-12-19): the only limit was 1 m under the main floor, so Q / LT
    // went through the floor into the dark under the house. A floor below an opening (stairs, a lower room) is still reached.
    float under = 0.f;
    if (next.z < g_pos.z && floorAt(next.x, next.y, g_pos.z + 0.1f, &under) && next.z < under + 0.35f) {
        next.z = std::min(g_pos.z, under + 0.35f);
        g_vel.z = 0.f;
    }
    const float floorZ = h.origin.z + h.lz;
    const Vector3 kept = keepInRooms(next, want, now);
    if (kept.x != next.x || kept.y != next.y || kept.z != next.z) g_vel = game::vec((kept.x - g_pos.x) / std::max(dt, 0.001f), (kept.y - g_pos.y) / std::max(dt, 0.001f), (kept.z - g_pos.z) / std::max(dt, 0.001f));
    if (const float v = std::sqrt(g_vel.x * g_vel.x + g_vel.y * g_vel.y + g_vel.z * g_vel.z); v > 9.f) g_vel = game::vec(0, 0, 0);  // it popped through a wall
    next = kept;
    if (onFootprint(h, game::vec(next.x, next.y, floorZ + 1.f), 4.f) && next.z > floorZ - 1.f && next.z < floorZ + 14.f) g_pos = next;  // kept over the house
    else g_vel = game::vec(0, 0, 0);
    CAM::SET_CAM_COORD(g_cam, g_pos, FALSE);
    const float ck = rotDeg() ? 57.2957795f : 1.f;
    CAM::SET_CAM_ROT(g_cam, game::vec(g_pitch * ck, 0.f, g_yaw * ck), 2, FALSE);
    CAM::SET_CAM_FOV(g_cam, 60.f);
    STREAMING::SET_FOCUS_POS_AND_VEL(g_pos, game::vec(0, 0, 0));
    aim();
    // the held piece follows the crosshair; LB / RB (Z / X) turn it
    if (g_held >= 0 && g_held < int(g_pieces.size()) && !g_paying) {
        Piece& p = g_pieces[size_t(g_held)];
        const bool l = held('Z') || (havePad && (pad.buttons & 0x0100)), r = held('X') || (havePad && (pad.buttons & 0x0200));
        // a flat piece (painting, frame, mirror) pointed at a wall hangs on it; a tap of turn flips it (its front may face the wall)
        const bool onWall = g_aim.ok && std::fabs(g_aim.normal.z) < 0.3f && hangable(p);
        if ((l || r) && !menus) {
            if (onWall) { if (g_turnSince == 0) g_turnSince = now, g_hangSide = -g_hangSide; }
            else if (g_turnSince == 0) g_turnSince = now, g_heldHd += (l ? 1.f : -1.f) * 0.2618f;  // a tap: 15 degrees
            else if (now - g_turnSince > 0.35) g_heldHd += (l ? 1.f : -1.f) * 1.6f * dt;    // held: round it goes
        } else g_turnSince = 0;
        Vector3 to;
        if (onWall && game::exists(p.e)) {
            const float nl = std::hypot(g_aim.normal.x, g_aim.normal.y);
            const Vector3 n = game::vec(g_aim.normal.x / nl, g_aim.normal.y / nl, 0.f);
            static Vector3 want{}, o{};
            static float hd = 0;
            static int sideWas = 0, noWas = -1;
            static uint64_t keyWas = 0;
            static bool ok = false;
            static std::string why;
            if (game::dist(want, g_aim.at) > 0.03f || sideWas != g_hangSide || keyWas != p.key || noWas != g_holdNo) {  // again only when the aim moves
                want = g_aim.at, sideWas = g_hangSide, keyWas = p.key, noWas = g_holdNo;
                const Vector3 front = game::vec(g_aim.at.x + n.x * 0.3f, g_aim.at.y + n.y * 0.3f, g_aim.at.z);
                const bool in = indoors(g_homes[size_t(g_home)], front);
                ok = in && hangSlide(p.key, g_aim.at, n, g_hangSide, p.e, 0.3f, &o, &hd);
                why = in ? g_wallWhy : "that's outside your home";
            }
            g_wallWhy = why;
            if (ok) {
                g_noRoomWhy.clear();
                p.at = o, p.heading = hd, g_heldHd = hd, g_heldOk = true;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, o, FALSE, FALSE, FALSE, 0.f);
                ENTITY::SET_ENTITY_HEADING(p.e, hd);
            } else g_noRoomAt = now, g_noRoomWhy = g_wallWhy.empty() ? "no room on that wall" : g_wallWhy;
        } else if (g_aim.ok && ceilingMount(p.key) && game::exists(p.e)) {  // from the ceiling over what the crosshair is on (v1.21)
            Vector3 a = g_aim.at;
            if (std::fabs(g_aim.normal.z) < 0.6f) a = game::vec(a.x + g_aim.normal.x * 0.4f, a.y + g_aim.normal.y * 0.4f, a.z);
            static Vector3 was{}, hung{};
            static float hdWas = 99.f;
            static uint64_t keyWas = 0;
            static int noWas = -1;
            static bool ok = false, flat = false;
            if (game::dist(was, a) > 0.03f || std::fabs(hdWas - g_heldHd) > 0.01f || keyWas != p.key || noWas != g_holdNo) {
                was = a, hdWas = g_heldHd, keyWas = p.key, noWas = g_holdNo;
                const Box b = modelBox(p.key);
                const Hit up = g_aim.normal.z < -0.6f ? g_aim : probe(game::vec(a.x, a.y, a.z + 0.05f), game::vec(a.x, a.y, a.z + 7.f), 1, p.e, 4);
                ok = false, flat = up.ok && up.normal.z < -0.6f && b.ok;
                if (flat) {
                    const float cs = std::cos(g_heldHd), sn = std::sin(g_heldHd), mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2;
                    // where the crosshair is, else the nearest spot on the same ceiling with room for it, as on the floor
                    for (float r = 0.f; r < 1.3f && !ok; r += 0.3f)
                        for (int k = 0; k < (r == 0.f ? 1 : 8) && !ok; ++k) {
                            const Vector3 c = game::vec(a.x + std::cos(k * 0.7853982f) * r, a.y + std::sin(k * 0.7853982f) * r, up.at.z);
                            if (r > 0.f) {
                                const Hit over = probe(game::vec(c.x, c.y, c.z - 0.3f), game::vec(c.x, c.y, c.z + 0.1f), 1, p.e, 4);
                                if (!over.ok || std::fabs(over.at.z - c.z) > 0.02f) continue;
                            }
                            const Vector3 o = game::vec(c.x - (mx * cs - my * sn), c.y - (mx * sn + my * cs), c.z - b.z1 - 0.005f);
                            ok = indoors(g_homes[size_t(g_home)], game::vec(c.x, c.y, c.z - 0.3f)) && roomFor(p.key, o, g_heldHd, p.e);
                            if (ok) hung = o;
                        }
                }
            }
            if (ok) {
                g_noRoomWhy.clear();
                p.at = hung, p.heading = g_heldHd, g_heldOk = true;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, p.at, FALSE, FALSE, FALSE, 0.f);
                ENTITY::SET_ENTITY_HEADING(p.e, p.heading);
            } else g_noRoomAt = now, g_noRoomWhy = flat ? "it's too big for this part of the ceiling" : "it needs a flat ceiling over it";
        } else if (placeAt(&to) && game::exists(p.e)) {
            g_target = to;
            const auto mid = middleOf(p.key);  // the piece's middle under the crosshair, not its origin
            const float cs = std::cos(g_heldHd), sn = std::sin(g_heldHd);
            to.x -= mid.first * cs - mid.second * sn, to.y -= mid.first * sn + mid.second * cs;
            // only where it fits: slid up to 60 cm clear of walls and other furniture, else it stays where it last fit
            const bool noSnap = held(VK_CONTROL) || held(VK_LCONTROL);
            if (game::dist(to, g_fitWant) > 0.03f || std::fabs(g_heldHd - g_fitHd) > 0.01f || noSnap != g_noSnap) {
                g_noSnap = noSnap;
                g_fitWant = to, g_fitHd = g_heldHd, g_fitAt = to;
                g_fitOk = nearestRoom(p.key, &g_fitAt, g_heldHd, p.e, 0.6f, &g_homes[size_t(g_home)]);
                g_fitSnapHd = g_heldHd;
                g_snapped = g_fitOk && !g_noSnap && snapToWall(p.key, &g_fitAt, &g_fitSnapHd, p.e);
            }
            if (g_fitOk) {
                g_noRoomWhy.clear();
                p.at = g_fitAt, p.heading = g_fitSnapHd, g_heldOk = true;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.e, g_fitAt, FALSE, FALSE, FALSE, 0.f);
                ENTITY::SET_ENTITY_HEADING(p.e, g_fitSnapHd);
            } else g_noRoomAt = now;
        }
    }
    // buttons: the keys ViceHook passed on, and the mouse's
    if (!menus) {
        const bool lm = mouseDown(VK_LBUTTON), rm = mouseDown(VK_RBUTTON);
        if (lm && !g_mouseWas) g_presses.push_back(VK_LBUTTON);
        if (rm && !g_rmouseWas) g_presses.push_back(VK_RBUTTON);
        g_mouseWas = lm, g_rmouseWas = rm;
        std::vector<int> ps;
        ps.swap(g_presses);
        for (int vk : ps) {
            if (!g_on) break;
            if ((vk == VK_GAMEPAD_DPAD_LEFT || vk == VK_GAMEPAD_DPAD_RIGHT) && havePad && (pad.buttons & 0x0300)) continue;  // RB / LB combos: the menus'
            act(vk);
        }
    } else g_presses.clear();
    if (g_on && g_shop && g_shopWant > 0 && now >= g_shopWant) shopPreview();
    if (g_on) draw();
    return true;
}
// Keys from ViceHook (the keyboard, and pad buttons as VK_GAMEPAD_*). True: the mode took it.
bool key(DWORD k, BOOL wasDown, BOOL isUp) {
    k = DWORD(toPlace(int(k)));  // AZERTY: the key at W's place flies forward, whatever its letter
    // a press is a down we hadn't seen down (the event's own was-down flag sometimes says "held" for a fresh press)
    const bool was = k < 256 ? g_down[k] : wasDown != FALSE;
    if (k < 256) g_down[k] = !isUp;
    if (!g_on) return false;
    if (!isUp && !was) g_presses.push_back(int(k));
    return true;
}
}  // namespace build
// ---- the houseboat's three berths (issue #24) ----
// The game has it at three marinas and the story moves it (Chapter 4: Peacock Bay's pier is empty). The one you own goes with it: its rooms,
// your furniture, its safe and its front door are carried over from the old berth to the new one.
struct Berth { const char* map; float x, y, z, turn; const char *district, *region; };
const Berth kBerths[] = {
    {"ds_29_raulshouseboat_01", -785.777f, -1985.209f, 1.284f, -0.5290f, "Peacock Bay", "Vice City"},
    {"sb_30_raulshouseboat_02", 1306.966f, -55.646f, 1.293f, -2.8077f, "Ocean Beach", "Vice Beach"},
    {"nb_01_nb_01_raulshouseboat", 590.333f, 3695.767f, 1.284f, 0.5619f, "Waning Sands", "Towns"},
};
bool mapOn(const char* name) { return STREAMING::IS_IPL_ACTIVE_HASH(util::joaat(name)) != 0; }
void setBerth(Home& h, int k) {
    const Berth& b = kBerths[k];
    h.origin = game::vec(b.x, b.y, b.z), h.turn = b.turn, h.district = b.district, h.region = b.region;
    h.label = std::string("Houseboat 1, ") + b.district;
}
// The game knows which rooms the world has from anywhere on the map (the names of its map parts say nothing: "not in" for rooms you
// stand in, 2026-12-26).
int roomsAt(const Home& h) {
    const Room r = h.roomList.empty() ? Room{0, 0, 1, 1} : h.roomList[0];
    return INTERIOR::GET_INTERIOR_AT_COORDS(world(h, r.x, r.y, 1.f, turnSign(h)));
}
bool g_labNoRooms = false;  // (tests: as if the story had taken it away)
bool noRooms(int i) {
    if (g_labNoRooms) return true;
    if (roomsAt(g_homes[size_t(i)])) return false;
    for (const Home& h : g_homes) if (roomsAt(h)) return true;  // the game knows the others' rooms: this one's really aren't there
    return false;
}
std::string notThere(int i) {
    const Home& h = g_homes[size_t(i)];
    return h.design == kBoatDesign ? "The houseboat isn't at any of its piers at this point in the story" : h.label + " isn't there at this point in the story";
}
int boatAt() {  // the berth it's at in this story, -1: none the game says
    if (g_labNoRooms) return -1;
    for (const Home& h : g_homes) {
        if (h.design != kBoatDesign) continue;
        Home t = h;
        const int now = std::clamp(g_ini.geti("berth", 0), 0, 2);  // where it is first: should the game ever know rooms at two piers, it stays
        for (const int k : {now, 0, 1, 2}) if (setBerth(t, k), roomsAt(t)) return k;
        break;
    }
    return -1;
}
void moveBoat(int i, int k) {
    Home& h = g_homes[size_t(i)];
    const Home was = h;
    setBerth(h, k);
    const float ca = std::cos(-was.turn), sa = std::sin(-was.turn), cb = std::cos(h.turn), sb = std::sin(h.turn), turned = h.turn - was.turn;
    auto over = [&](Vector3 p) {
        const float dx = p.x - was.origin.x, dy = p.y - was.origin.y, x = dx * ca - dy * sa, y = dx * sa + dy * ca;
        return game::vec(h.origin.x + x * cb - y * sb, h.origin.y + x * sb + y * cb, p.z - was.origin.z + h.origin.z);
    };
    int n = 0;
    for (Piece& p : g_pieces)
        if (p.home == h.id && !p.stored) {
            if (game::exists(p.e)) game::deleteEntity(p.e);
            p.e = Entity{}, p.at = over(p.at), p.heading += turned, ++n;
        }
    if (!build::g_goneLoaded) build::loadGone();
    for (build::Gone& g : build::g_gone) if (g.home == h.id) g.at = over(g.at), g.e = Entity{};
    for (const char* key : {"safeat.", "door."}) {
        float x, y, z, a;
        if (sscanf(g_ini.get(key + h.id).c_str(), "%f,%f,%f,%f", &x, &y, &z, &a) != 4) continue;
        const Vector3 q = over(game::vec(x, y, z));
        g_ini.set(key + h.id, util::fmt("%.2f,%.2f,%.2f,%.3f", q.x, q.y, q.z, a + turned));
    }
    g_ini.seti("berth", k), saveIni();
    saveFurniture(), build::saveGone();
    takeThingsOut(h.id);  // (not clearHomeThings: what you rearranged on it stays rearranged)
    dropBlip(h);
    updateBlips(), phone::touch();
    util::log("homes: the houseboat lies at %s now (%s): %d pieces of furniture carried over", h.district.c_str(), kBerths[k].map, n);
    if (owned(h)) util::notify("Your houseboat has moved to %s", h.district.c_str());
}
void boatTick(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 5.0;
    static int seen = -1, times = 0;  // the same answer three times: not while the game changes the map round
    if (!parts::settled() || !game::exists(game::me()) || CAM::IS_SCREEN_FADED_OUT()) { times = 0, seen = -1; return; }
    const int at = boatAt();
    times = at == seen ? times + 1 : 0, seen = at;
    if (at < 0 || times < 2 || at == g_ini.geti("berth", 0) || teleport::busy() || build::g_on) return;
    for (size_t i = 0; i < g_homes.size(); ++i) if (g_homes[i].design == kBoatDesign && homeYouAreIn() != int(i)) return moveBoat(int(i), at);
}

void boatNow(int i) {  // you're on your way there: to where the story has it by now
    if (i < 0 || g_homes[size_t(i)].design != kBoatDesign || homeYouAreIn() == i || build::g_on) return;
    const int at = boatAt();
    if (at >= 0 && at != g_ini.geti("berth", 0)) moveBoat(i, at);
}

// ---- which keys the prompts name (v1.16, issue #9): the device you used last. A pad's buttons, in its own labels
// (Cross, Circle, L1... on a PlayStation pad), or the keyboard's keys; they change as soon as you touch the other. ----
std::atomic<bool> g_padLast{false};
void notePad() {  // every frame: a button, a trigger or a stick well off centre
    util::Pad p{};
    if (!util::padState(&p)) return;
    const auto off = [](SHORT v) { return v > 16000 || v < -16000; };
    if (p.buttons || p.leftTrigger > 80 || p.rightTrigger > 80 || off(p.lx) || off(p.ly) || off(p.rx) || off(p.ry)) g_padLast = true;
}
bool padInUse() { return g_padLast; }
// "A", "LB RB", "D-pad right"...: Xbox names, given as the pad in use labels them.
std::string padNames(const std::string& xbox) {
    if (util::padFamily() != 1) return xbox;
    static const std::pair<const char*, const char*> kPs[] = {{"A", "Cross"}, {"B", "Circle"}, {"X", "Square"}, {"Y", "Triangle"}, {"LB", "L1"},
                                                              {"RB", "R1"}, {"LT", "L2"}, {"RT", "R2"}, {"View", "Create"}};
    std::string out, word;
    auto flush = [&] {
        std::string w = word;
        for (const auto& m : kPs)
            if (w == m.first) w = m.second;
        out += w, word.clear();
    };
    for (char c : xbox) {
        if (c == ' ' || c == '/' || c == ',') { flush(); out += c; } else word += c;
    }
    flush();
    return out;
}
// The key for the device in use: K("A", "Enter") is "A" (or "Cross") on a pad, "Enter" on the keyboard.
std::string K(const char* pad, const char* keyboard) { return padInUse() ? padNames(pad) : std::string(keyboard); }
std::string K(const char* pad, const std::string& keyboard) { return padInUse() ? padNames(pad) : keyboard; }
std::string useKey() { return K("D-pad right", "E"); }

// ViceHook's key events (pad buttons come as VK_GAMEPAD_*): E or D-pad right, not with LB/RB (the menus' combos).
// The pause menu and the map stop every script, and VISE goes on showing what was drawn last: our prompt stood on top of the
// menu (v1.21). So for the moment after their keys nothing of ours is drawn; it's back at once if nothing opened.
std::atomic<double> g_menuKeyAt{-10};
void onKey(DWORD key, BOOL wasDown, BOOL isUp) {
    if (!isUp && !wasDown && (key == VK_ESCAPE || key == 'P' || key == 'M' || key == 'V' || key == VK_GAMEPAD_MENU || key == VK_GAMEPAD_VIEW)) g_menuKeyAt = util::now();
    if (!isUp) g_padLast = key >= VK_GAMEPAD_A && key <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT;  // a key, or a pad button
    if (fitting::key(key, wasDown, isUp)) return;  // the fitting room has them
    if (build::key(key, wasDown, isUp)) return;  // Rearrange House has them
    if (key == 0xC7 || key == 0xC8) { g_shoulder = !isUp; return; }  // RB, LB
    if (key != 'E' && key != 0xCE) return;
    static double lastDown = 0;  // the last down event, repeats too
    const double now = util::now();
    // A press while we still think it's held: a fresh one when no down came for 1.2 s (a lost key-up; v1.18: the sink and the
    // shift door sometimes ignored E and hold E though the prompt was on screen). Not the event's was-down flag: it sometimes
    // calls a fresh press a repeat. Key repeat comes every ~30 ms after a first delay of up to 1 s.
    const bool stale = g_keyDown && now - lastDown > 1.2;
    if (!isUp) lastDown = now;
    if (!isUp && (!g_keyDown || stale || now - g_keyDownAt > 10.0)) {
        if (stale) util::log("homes: %s pressed while it was still down from %.1f s ago (a lost key-up): a fresh press", key == 'E' ? "E" : "D-pad right", now - g_keyDownAt);
        if (g_shoulder || GetAsyncKeyState(VK_CONTROL) < 0 || GetAsyncKeyState(VK_MENU) < 0) {
            util::log("homes: %s ignored: %s held", key == 'E' ? "E" : "D-pad right", g_shoulder ? "LB or RB" : "Ctrl or Alt");
            return;
        }
        g_keyDownAt = now, g_keyDown = true, g_freshPress = true;
    } else if (isUp && g_keyDown) {
        g_keyDown = false;
        if (util::now() - g_keyDownAt < 0.7) g_tapQueued = true;
    }
}
// for fitting.cpp
bool otherMenusUp() { return otherMenuOpen(); }
bool sightClear(const Vector3& a, const Vector3& b) { return !build::probe(a, b, 17, game::me(), 4).ok; }  // furniture and glass doors count too (4): the camera stood outside a glass front door
std::string keyFor(const char* pad, const char* keyboard) { return K(pad, keyboard); }
bool busyHere() { return build::g_on || build::g_want || g_carrying >= 0; }
void getUpNow() { if (game::exists(g_seatedEnt)) standUpNow(false); }
// Where you are, if it's your own: inside a home of yours or on its lot (25 m of the front door), at a business of yours
// (staff-only rooms too, v1.16, issue #9), in a garage of yours or within 30 m of it. "" anywhere else.
std::string yourPlace(const Vector3& p) {
    for (const Home& h : g_homes)
        if (yours(h) && game::dist(p, h.origin) < 40.f && (insideHome(h, p) || (!h.motel && game::dist(p, h.origin) < 25.f))) return h.label;  // a motel: the room only
    if (biz::atYourPlace(p)) return "your business";
    return garages::yoursWithin(p, 30.f);
}
// The police let go of you altogether (worker fiber): the level held at 0 for a second, as a clear alone leaves them searching,
// then what they have on file about you, your face and clothes (the red stars). Both as Kerosene's Clear Wanted Level does it.
void policeForget() {
    const Ped me = game::me();
    const int cap = PLAYER::GET_MAX_WANTED_LEVEL();
    PLAYER::SET_MAX_WANTED_LEVEL(0);
    PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);
    for (const double until = util::now() + 1.0; util::now() < until && game::exists(me);) {
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
        WAIT(0);
    }
    PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, FALSE);
    PLAYER::SET_MAX_WANTED_LEVEL(cap > 0 ? std::min(cap, 5) : 5);
    int top = 0;
    heat::clearNow(&top);
}
// At your own place the game may still take you for a trespasser and call the police (seen at a trailer: three stars, then
// shot on the porch; issue #9: a garage in a guarded yard). A wanted level that starts there is cleared. One you bring with
// you stays (from more than 120 m off: the yard round a garage counts as arriving), and so does one you earned: you shot, dragged a driver out or hurt someone in the last minute (looked for
// within 250 m of your places). homes.ini guards_leave_you=0: off, as with the guards below.
int wantedLevel() { return PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()); }  // by ped: with the player's index it always says 0 (seen with two stars up)
double g_shotAt = -1e9, g_crimeAt = -1e9;  // you last fired a gun; you last fired, dragged a driver out or hurt someone
void homeWanted(double now) {
    static double next = 0, nextHurt = 0, wantedAt = -1e9;
    static bool wasAround = false;
    static int arrived = 0;
    const Ped self = game::me();
    if (PED::IS_PED_SHOOTING(self)) g_shotAt = g_crimeAt = now;
    if (PED::IS_PED_JACKING(self)) g_crimeAt = now;
    if (now < next) return;
    next = now + 0.5;
    if (g_ini.geti("guards_leave_you", 1) != 1) { wasAround = false; return; }
    if (story::on()) {  // a mission's own police are part of it (issue #17: one waited for the level that was cleared here)
        arrived = std::max(arrived, wantedLevel()), wasAround = true, wantedAt = now;
        return;
    }
    const Vector3 me = game::coords(self);
    const std::string place = yourPlace(me);
    const bool here = !place.empty();
    if (now >= nextHurt) {
        nextHurt = now + 1.0;
        if (here || ownedNear(me, 250.f) || biz::ownedNear(me, 250.f) || !garages::yoursWithin(me, 250.f).empty())
            for (const Ped& p : game::nearbyPeds(60.f, 40))
                if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, self, TRUE, FALSE)) { g_crimeAt = now; break; }
    }
    const int lv = wantedLevel();
    const bool around = here || ownedNear(me, 120.f) || biz::ownedNear(me, 120.f) || !garages::yoursWithin(me, 120.f).empty();
    if (around && !wasAround) arrived = lv;
    wasAround = around;
    if (lv > 0) wantedAt = now;
    if (lv == 0 && arrived > 0 && now - wantedAt > 60.0) arrived = 0;  // you lost the police a minute ago: a new level is judged afresh
    if (around && lv > 0 && arrived == 0 && now - g_crimeAt < 60.0 && !here) arrived = lv;  // earned in the street outside: it stays
    if (!here || lv == 0 || arrived > 0) return;
    if (now - g_crimeAt < 60.0) {
        arrived = lv;
        util::log("homes: wanted level %d at %s stays: you shot, dragged a driver out or hurt someone %.0f s ago", lv, place.c_str(), now - g_crimeAt);
        return;
    }
    util::log("homes: wanted level %d at %s, just for being there (trespassing %d): cleared", lv, place.c_str(),
              vh::invoke<BOOL>(0xC5A271146D698CDFull, self, 0) ? 1 : 0);
    vh::invoke<void>(0x6D738559B1B46693ull, game::player());  // CLEAR_PLAYER_WANTED_LEVEL, by index and by ped (Kerosene does both)
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(self);
    // The police go on looking for a while, with your face and clothes on file: the red stars stay up. Forget that too (Kerosene's Clear Heat).
    jobs::post("homes: the police forget it", [] { policeForget(); });
}
// Private security around gated homes takes you for an intruder and goes after you, at a home you own or came to look at
// (issue #9), or at a garage of yours in a guarded yard. Near one of those, anyone who isn't police or part of a mission
// stops chasing you, as long as you started nothing: not after you fired a gun in the last minute, hurt them, or while
// you're wanted. homes.ini guards_leave_you=0: off.
int g_guardTry = -1;  // tests: which ways of winning the guards over are used (homes law try N); -1: the usual ones
// Someone else's security, by its relationship group: the guards at Mansion 1's gates and doors (seen 2026-12-23).
bool isSecurity(const Ped& p) { return PED::GET_PED_RELATIONSHIP_GROUP_HASH(p) == 0xB85C6736u; }
// Issue #16: the guards at a mansion you own kept attacking you at your own front door (called off, they started again at
// once: for the game you're a trespasser there). So at a home or garage of yours they work for you: in your group, each at
// their post, and after whoever attacks you. When you've gone they're the game's again, as they were.
struct Staff { Ped p; Hash group = 0; Ped after{}; double since = 0, toldAt = 0; int says = 0; };
std::vector<Staff> g_staff;
bool onStaff(const Ped& p) { for (const Staff& g : g_staff) if (g.p == p) return true; return false; }
// As Kerosene's bodyguards are kept: no law role of their model's (it would set them on you, or on duty), your group as
// their own too (the game puts them back in it), nothing from your side hurts them, and nothing around alarms them.
void onYourSide(const Ped& p) {
    const engine::Handle h = toHandle(p);
    const Hash mine = PED::GET_PED_RELATIONSHIP_GROUP_HASH(game::me());
    engine::ped::stripLaw(h);
    if (mine) engine::ped::setSide(h, mine), engine::ped::setHomeSide(h, mine);
    engine::ped::ignoreEvents(h);
    vh::invoke<void>(0xEFD72B9234D304F3ull, p, 0);  // not on the alert
}
// They stand up to whoever comes for you: their own profile lets them back off and run when they're outnumbered.
void standUp(const Ped& p, const Ped& foe) {
    namespace cb = engine::combat;
    using F = cb::Flag;
    static const cb::Style style = [] {
        cb::Style st;
        st.movement = cb::Movement::WillAdvance;
        st.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::DisableReactToBuddyShot, F::CanFightArmedPedsWhenNotArmed, F::UseCover,
                 F::CanChaseTargetOnFoot, F::UseSweptSphereFriendlyBlockingDetection};
        st.off = {F::AlwaysFlee, F::CanBeOverwhelmed, F::FleeIfVehicleDamaged, F::CanArrest, F::CanExecuteTarget, F::IntimidatedWhenDisarmed};
        return st;
    }();
    engine::ped::fight(toHandle(p), toHandle(foe));
    cb::apply(toHandle(p), style);  // after the task: it loads the profile's own settings
}
void toPost(Staff& g) { g.after = Ped{}; TASK::CLEAR_PED_TASKS(g.p, FALSE, FALSE); TASK::TASK_GUARD_CURRENT_POSITION(g.p, 5.f, 5.f, TRUE); }
void letGo(Staff& g) {
    if (!ENTITY::DOES_ENTITY_EXIST(g.p)) return;
    engine::ped::setSide(toHandle(g.p), g.group), engine::ped::setHomeSide(toHandle(g.p), g.group);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(g.p, FALSE);
    TASK::CLEAR_PED_TASKS(g.p, FALSE, FALSE);
    Ped ref = g.p;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void staffTick(double now, bool yours, const std::string& label) {
    const Ped me = game::me();
    for (size_t i = 0; i < g_staff.size();) {
        Staff& g = g_staff[i];
        const bool there = ENTITY::DOES_ENTITY_EXIST(g.p) && !ENTITY::IS_ENTITY_DEAD(g.p);
        const bool hurt = there && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(g.p, me, TRUE, FALSE);
        if (yours && there && !hurt) {
            onYourSide(g.p);
            // The game turned them on you after all? While one is after somebody else it says so of them too (seen, and
            // Kerosene's bodyguards the same): then it takes a hit or a gun on you.
            const engine::Handle h = toHandle(g.p);
            const bool says = engine::ped::inCombatWith(h, toHandle(me)), busy = !(g.after == Ped{});
            g.says = says ? g.says + 1 : 0;
            const bool aims = engine::ped::isShooting(h) && engine::ped::currentTarget(h) == toHandle(me);
            const bool hit = says && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(me, g.p, TRUE, FALSE);
            if (aims || hit || (!busy && g.says >= 2)) {
                g.says = 0;
                if (hit) ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(me);
                engine::ped::clearTasks(h, true);
                engine::ped::forgetTarget(h, toHandle(me));
                g.since = 0;
                if (now - g.toldAt > 5) g.toldAt = now, util::log("homes: guards: one turned on you: called off");
                toPost(g);
            }
            ++i;
            continue;
        }
        if (hurt) util::log("homes: guards: you hurt one of them: they don't work for you any more");
        letGo(g), g_staff.erase(g_staff.begin() + long(i));
    }
    if (!yours) return;
    Ped attacker{};
    float near_ = 50.f;
    for (const Ped& p : game::nearbyPeds(60.f, 60)) {
        const engine::Handle h = toHandle(p);
        if (p == me || engine::ped::isPlayer(h) || engine::ped::isDown(h) || onStaff(p)) continue;
        const bool fights = engine::ped::inCombatWith(h, toHandle(me));
        const float d = game::dist(game::coords(p), game::coords(me));
        if (isSecurity(p) && !ENTITY::IS_ENTITY_A_MISSION_ENTITY(p) && !ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, me, TRUE, FALSE) && g_staff.size() < 16) {
            Staff g{p, PED::GET_PED_RELATIONSHIP_GROUP_HASH(p)};
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
            onYourSide(p);
            if (fights) toPost(g);  // else they go on with what they do: standing at the gate, sitting at the desk
            static std::string told;
            if (g_staff.empty()) util::log("homes: guards: they work for you near %s", label.c_str());
            if (told != label) told = label, util::notify("The guards here work for you");
            g_staff.push_back(g);
            continue;
        }
        if (fights && d < near_) near_ = d, attacker = p;
    }
    for (Staff& g : g_staff) {
        const bool busy = !(g.after == Ped{}) && ENTITY::DOES_ENTITY_EXIST(g.after) && !engine::ped::isDown(toHandle(g.after)) &&
                          game::dist(game::coords(g.after), game::coords(me)) < 80.f && engine::ped::inCombatWith(toHandle(g.p), toHandle(g.after));
        if (busy || now - g.since < (g.after == attacker ? 6.0 : 1.0)) continue;
        if (!(attacker == Ped{})) {
            util::log("homes: guards: one goes after your attacker, model %08X, %.0f m from you", unsigned(ENTITY::GET_ENTITY_MODEL(attacker)), near_);
            g.after = attacker, g.since = now;
            standUp(g.p, attacker);
        } else if (!(g.after == Ped{})) {
            toPost(g), g.since = now;  // it's over: back to where they stand
        }
    }
}
// A home for sale with guards: they let you look around. Calling them off once they come is too late (they were on you in
// 10 s, 2026-12-23); with this they don't mind you at all. Off again when you leave, shoot or are wanted.
void lookAround(bool on) {
    static bool is = g_ini.geti("looking_around", 0) == 1;  // kept: a reload in the middle of it must still switch it off
    if (on == is) return;
    is = on;
    g_ini.set("looking_around", on ? "1" : ""), saveIni();
    vh::invoke<void>(0x76DA47ADCB9CF589ull, game::me(), on ? 1 : 0);  // SET_EVERYONE_IGNORE_PLAYER
    util::log("homes: guards: %s", on ? "they let you look around" : "no longer looking around");
}
void calmGuards(double now) {
    static double next = 0;
    if (g_guardTry > 0 && now >= next) {
        const Ped self = game::me();
        for (const Ped& p : game::nearbyPeds(60.f, 40)) {
            if (p == self || !isSecurity(p) || ENTITY::IS_ENTITY_DEAD(p)) continue;
            if (g_guardTry & 4) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
            if (g_guardTry & 8) vh::invoke<void>(0xEFD72B9234D304F3ull, p, 0);
        }
        if (g_guardTry & 32) vh::invoke<void>(0x76DA47ADCB9CF589ull, self, 1);
        if (g_guardTry & 64) vh::invoke<void>(0x3CDC5451252F7504ull, self, 1);
    }
    if (g_guardTry >= 0) {  // tests: only those ways, not the usual one
        if (now >= next) next = now + 0.5, staffTick(now, false, "");
        return;
    }
    static std::vector<Ped> calmed;  // told to ignore what goes on around them, until you leave or start something
    static std::string at;
    const Ped me = game::me();
    if (now < next) return;
    next = now + 0.5;
    const Vector3 pos = game::coords(me);
    const Home* site = nullptr;
    std::string yard;  // the garage of yours here, when no home of yours is
    const bool ours = g_ini.geti("guards_leave_you", 1) == 1 && !story::on();  // in a mission everyone is as the game wants them
    if (ours && now - g_shotAt > 60.0 && wantedLevel() == 0) {
        for (const Home& h : g_homes) {
            if (h.motel && !staying(h)) continue;
            const float d = game::dist(pos, h.origin);
            if (d < (owned(h) ? 120.f : 50.f) && (!site || owned(h))) site = &h;
        }
        if (!site || !owned(*site)) yard = garages::yoursWithin(pos, 120.f);
    }
    // Yours: the guards work for you. That doesn't end with a shot or a wanted level: they shoot along.
    std::string own;
    if (ours) {
        for (const Home& h : g_homes) if (owned(h) && game::dist(pos, h.origin) < 120.f) { own = h.label; break; }
        if (own.empty()) own = garages::yoursWithin(pos, 120.f);
    }
    staffTick(now, !own.empty(), own);
    lookAround(site && !owned(*site) && own.empty());
    if (!site && yard.empty()) {
        for (const Ped& p : calmed) if (ENTITY::DOES_ENTITY_EXIST(p)) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
        calmed.clear(), at.clear();
        return;
    }
    const std::string label = yard.empty() ? site->label : yard, spot = yard.empty() ? site->id : yard;
    for (const Ped& p : game::nearbyPeds(60.f, 40)) {
        const engine::Handle h = toHandle(p);
        if (onStaff(p) || !engine::ped::inCombatWith(h, toHandle(me)) || engine::ped::isPlayer(h) || !engine::ped::isHuman(h) || engine::ped::isDown(h)) continue;
        if (ENTITY::IS_ENTITY_A_MISSION_ENTITY(p) || ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(p, me, TRUE, FALSE)) continue;
        engine::ped::clearTasks(h, false);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        if (std::find(calmed.begin(), calmed.end(), p) == calmed.end()) calmed.push_back(p);
        if (calmed.size() > 40) calmed.erase(calmed.begin());
        util::log("homes: guards: model %08X, group %08X came after you near %s: called off", unsigned(ENTITY::GET_ENTITY_MODEL(p)),
                  unsigned(vh::invoke<uint32_t>(0x9D26A0FB82422FB7ull, p)), label.c_str());
        if (at != spot)
            at = spot, util::notify(!yard.empty() ? "Security knows your garage is here" : owned(*site) ? "Security knows you live here" : "Security lets you look around");
    }
}
namespace {
// ---- a home to wake up in (v1.18, issue #9): when the game starts, and after you die ----
// Chosen in the world: hold E at its front door inside, or at one of the house's own beds. One home, or none.
int homeIndex(const std::string& id) {
    for (int i = 0; i < int(g_homes.size()); ++i) if (g_homes[size_t(i)].id == id) return i;
    return -1;
}
bool isSpawn(int i) { return i >= 0 && !g_ini.get("spawn").empty() && g_ini.get("spawn") == g_homes[size_t(i)].id; }
const char* spawnLabel(int i) { return isSpawn(i) ? "Stop waking up here" : "Wake up here"; }
void toggleSpawn(int i) {
    if (i < 0) return;
    const Home& h = g_homes[size_t(i)];
    if (isSpawn(i)) {
        g_ini.set("spawn", ""), saveIni();
        util::log("homes: wake: no home to wake up in");
        return util::notify("You'll wake up where the game puts you again");
    }
    if (h.gas) return util::notify("Not here: the gas would kill you in your sleep");
    g_ini.set("spawn", h.id), saveIni();
    util::log("homes: wake: %s chosen", h.label.c_str());
    util::notify("You'll wake up in %s when the game starts and after you die", h.label.c_str());
}
// After dying, this game puts you back on a street near where you fell (2026-12-22: 45 m away, no hospital). A mission's
// restart puts you at its checkpoint, and this game build has no way to ask whether a mission is on, so: home only when
// you're back near where you fell and none of a mission's own people are around.
int missionPedsNear(float r, std::string* who = nullptr) {
    int n = 0;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    for (const Ped& p : game::nearbyPeds(r, 40)) {
        if (!game::exists(p) || p == me || ENTITY::IS_ENTITY_DEAD(p) || !ENTITY::IS_ENTITY_A_MISSION_ENTITY(p)) continue;
        if (game::spawnedByKerosene(p) || pets::isPet(p) || party::isGuest(p) || livein::isThem(p) || p == partnerPed(false)) continue;
        ++n;
        if (who) *who += util::fmt("%s%016llX at %.0f m", who->empty() ? "" : ", ", (unsigned long long)game::modelOf(p), game::dist(at, game::coords(p)));
    }
    return n;
}
bool wakeAtHome(const char* why) {
    const std::string id = g_ini.get("spawn");
    if (id.empty()) return false;
    const int i = homeIndex(id);
    if (i < 0 || !owned(g_homes[size_t(i)]) || rented(g_homes[size_t(i)])) {
        util::log("homes: wake: %s: %s isn't a home of yours to live in now", why, id.c_str());
        return false;
    }
    if (g_homes[size_t(i)].gas) { util::log("homes: wake: %s: not into the gas", why); return false; }
    const Ped me = game::me();
    if (insideHome(g_homes[size_t(i)], game::coords(me))) { util::log("homes: wake: %s: already in %s", why, g_homes[size_t(i)].label.c_str()); return false; }
    if (game::vehicle().valid() || teleport::busy()) { util::log("homes: wake: %s: in a car or on the move: staying", why); return false; }
    util::log("homes: wake: %s: into %s", why, g_homes[size_t(i)].label.c_str());
    enter(i, false);
    return true;
}
void wakeTick(double now) {
    static double at = 0, upSince = 0;
    static bool started = false, wasDead = false, inMission = false;
    static Vector3 fellAt{};
    if (now - at < 0.5) return;
    at = now;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (ENTITY::IS_ENTITY_DEAD(me)) {
        if (!wasDead) fellAt = game::coords(me), inMission = story::on();
        wasDead = true, upSince = 0;
        return;
    }
    if (CAM::IS_SCREEN_FADED_OUT() || !CAM::IS_SCREEN_FADED_IN() || teleport::busy()) { upSince = 0; return; }
    if (upSince == 0) upSince = now;
    if (!started) {
        if (now - upSince < 10.0) return;  // the story scripts settle after a load
        started = true, wasDead = false;
        // once per game: Insert reloads the mods in the same game, and that isn't waking up
        wchar_t b[4];
        if (GetEnvironmentVariableW(L"VICELIVING_WOKE", b, 4) == 0) {
            SetEnvironmentVariableW(L"VICELIVING_WOKE", L"1");
            if (!story::on()) wakeAtHome("game start");
        }
        return;
    }
    if (!wasDead || now - upSince < 3.0) return;
    wasDead = false;
    if (g_ini.get("spawn").empty()) return;
    const float d = game::dist(game::coords(me), fellAt);
    std::string who;
    const int mission = missionPedsNear(120.f, &who);
    if (d < 500.f && mission == 0 && !inMission && !story::on()) wakeAtHome("after dying");
    else util::log("homes: wake: back on your feet %.0f m from where you fell, %d mission people near, mission %s: staying (%s)", d, mission,
                   inMission || story::on() ? "on" : "off", who.c_str());
}
}  // namespace

void letGo() { build::letGo(), fitting::letGo(), seatLetGo(); }  // after a fault of this part (parts.cpp)
void frame(double now) {
    notePad();
    if (!g_loaded) return;
    static bool sat = false;
    if (!sat) sat = true, seatLeftOver(), wardrobe::hiddenLeftOver();
    homeWanted(now);
    watchMenus();
    calmGuards(now);
    wakeTick(now);
    motelTick(now);
    lifeTick(now);
    doors::tick(now);  // your homes' and businesses' real doors: open for you
    static double goneAt = 0;
    if (now - goneAt > 0.5) goneAt = now, build::keepGone(now), keepTidy();
    if (fitting::frame(now)) return;  // the Boutique's fitting room has the screen
    if (build::frame(now)) return;
    // a carried piece that cuts into a wall or other furniture shows see-through (Put Down slides it clear, or says there's no room)
    static double carryAt = 0;
    if (g_carrying >= 0 && g_carrying < int(g_pieces.size()) && now - carryAt > 0.2) {
        carryAt = now;
        const Piece& p = g_pieces[size_t(g_carrying)];
        if (game::exists(p.e)) {
            if (roomFor(p.key, game::coords(p.e), game::heading(p.e), p.e)) ENTITY::RESET_ENTITY_ALPHA(p.e);
            else ENTITY::SET_ENTITY_ALPHA(p.e, 120, FALSE);
        }
    }
    if (now - g_spotsAt > 0.5) g_spotsAt = now, rebuildSpots(now), checkSight();
    strangerTick(now);
    hiddenTick(now);
    // sleeping: the screen goes dark and comes back
    if (now < g_fadeUntil) {
        const double t = now - g_fadeStart, left = g_fadeUntil - now;
        const float a = float(std::min({1.0, t / 1.5, left / 1.5}));
        drawRect(0.f, 0.f, 1.f, 1.f, uint32_t(a * 255.f) & 0xFF);
        return;
    }
    if (now - g_menuKeyAt < 0.8) { g_promptNow.clear(); return; }
    if (phone::tripWaiting() && PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE)) {
        bar::line("Put the phone away (B, or R) to go", 0.08f, 0.018f, 0.04f, 0.40f);
    }
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE) || otherMenuOpen() || g_working || ENTITY::IS_ENTITY_DEAD(game::me())) {  // their buttons then; at work
        g_useWas = false, g_tapQueued = false, g_holdFired = true, g_promptNow.clear();
        return;
    }  // at work: nothing to offer until it's done
    if (!game::exists(g_seatedEnt) && garages::frame(now)) {  // (sitting down there: E is Stand up) at your garage's door: E / D-pad right is the garage's
        const bool gtap = g_tapQueued.exchange(false);
        if ((g_keyDown && !g_useWas) || g_freshPress.exchange(false)) g_holdFired = false;
        bool ghold = false;
        if (g_keyDown && !g_holdFired && now - g_keyDownAt > 0.7) g_holdFired = true, ghold = true;
        garages::use(gtap && !g_holdFired, ghold);
        g_useWas = g_keyDown;
        return;
    }
    const Vector3 me = game::coords(game::me());
    const Spot* best = nullptr;
    float bx = 0, by = 0, bs = 1e9f;
    // the game's idle camera (it takes over when you stand still a while, with bars top and bottom) isn't where you look:
    // no look-at prompts then (it offered a seat behind you, and the E that ended it found nothing); sitting and carrying still are
    const bool cinematic = CAM::IS_CINEMATIC_CAM_RENDERING();
    for (const Spot& sp : g_spots) {
        if (cinematic) break;
        if (sp.kind == Use::PutDown) continue;
        const float d = std::hypot(sp.at.x - me.x, sp.at.y - me.y);
        const bool wholeHouse = sp.kind == Use::DoorIn && sp.heading > 0.f;
        if (wholeHouse) {
            if (d > sp.radius) continue;
            // the view's middle line, walked a metre at a time: the first point over this house (trees and hedges in the way don't
            // matter). Each house has its own line: with two of yours side by side, the one looked at is the one meant
            const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = camDir();
            Vector3 lookHit{};
            float lookAt = 0;
            for (float t = 1.f; t < 45.f && lookAt == 0.f; t += 1.f) {
                lookHit = game::vec(cam.x + dir.x * t, cam.y + dir.y * t, cam.z + dir.z * t);
                if (onFootprint(g_homes[size_t(sp.home)], lookHit, 1.f)) lookAt = t;
            }
            if (lookAt == 0.f) continue;
            float x, y;
            if (!game::worldToScreen(lookHit, &x, &y)) x = 0.5f, y = 0.5f;
            const float score = 2.f + lookAt * 0.3f;  // anything nearer that's looked at comes first
            if (score < bs) bs = score, best = &sp, bx = x, by = y;
            continue;
        }
        // on your own doorstep going in is always on offer: with your back to the house the camera is squeezed against its wall
        // and the door is nowhere in the picture. Whatever you do look at comes first.
        if (sp.kind == Use::DoorIn && d < 1.0f && std::fabs(sp.at.z - me.z) <= 2.0f && 5.f < bs) bs = 5.f, best = &sp, bx = 0.5f, by = 0.55f;
        if (d > sp.radius + 1.2f || std::fabs(sp.at.z - me.z) > (wholeHouse ? 12.f : 2.0f) || !sp.seen) continue;
        float x, y;
        if (!game::worldToScreen(game::vec(sp.at.x, sp.at.y, pointZ(sp, me.z) + (sp.kind == Use::DoorIn || sp.kind == Use::DoorOut || sp.kind == Use::Checkin ? 0.8f : 0.4f)), &x, &y)) continue;
        if (std::fabs(x - 0.5f) > (wholeHouse || sp.kind == Use::Racks ? 0.25f : 0.17f) || y < (wholeHouse ? 0.05f : 0.2f) || y > 0.92f) continue;  // looked at
        const float score = std::fabs(x - 0.5f) * 3.f + std::fabs(y - 0.5f) * 1.5f + d * 0.1f;  // the middle of the view first
        if (score < bs) bs = score, best = &sp, bx = x, by = y;
    }
    if (g_carrying >= 0)
        for (const Spot& sp : g_spots) if (sp.kind == Use::PutDown) best = &sp;
    for (const Spot& sp : g_spots)  // at the customer's door on a shift: Hand over, wherever the camera looks (the idle camera too)
        if (sp.kind == Use::Deliver && g_carrying < 0) { best = &sp; bx = 0.5f, by = 0.55f; break; }
    if (lifeActive())  // at the mirror (the camera turned round) or the like: Stop, wherever the camera looks
        for (const Spot& sp : g_spots)
            if (sp.kind == Use::Activity) { best = &sp; bx = 0.5f, by = 0.55f; break; }
    if (game::exists(g_seatedEnt))  // sitting: getting up comes first, wherever the camera is
        for (const Spot& sp : g_spots)
            if ((sp.kind == Use::HouseSeat && sp.e == g_seatedEnt) ||
                (sp.kind == Use::Piece && sp.arg >= 0 && sp.arg < int(g_pieces.size()) && g_pieces[size_t(sp.arg)].e == g_seatedEnt)) {
                best = &sp;
                if (!game::worldToScreen(game::vec(me.x, me.y, me.z + 0.4f), &bx, &by) || bx < 0.1f || bx > 0.9f || by < 0.1f || by > 0.9f) bx = 0.5f, by = 0.55f;
                break;
            }
    // The game's idle camera (it comes on when you stand still a while) hides what you look at: the prompt you had before it
    // stays while you haven't moved, so E and hold E still do it (v1.18: E at a door, a sink, did nothing under it). Only a
    // spot that's still there: its own fresh text (a shift's "End the shift").
    static Spot idleKeep{};
    static bool idleKeepOk = false;
    static Vector3 idleKeepMe{};
    bool idleKept = false;
    // a press often ends the idle camera, and the camera comes back somewhere else: the kept prompt holds on 1.5 s after it
    // ends, and while a press that began by then is held (for hold E)
    static bool wasCinematic = false;
    static double cinematicEnd = -100;
    if (wasCinematic && !cinematic) cinematicEnd = now;
    wasCinematic = cinematic;
    const bool grace = !cinematic && !best && (now - cinematicEnd < 1.5 || (g_keyDown && g_keyDownAt < cinematicEnd + 1.5 && g_keyDownAt > cinematicEnd - 600));
    if (!cinematic && !grace) {
        idleKeepOk = best != nullptr;
        if (best) idleKeep = *best, idleKeepMe = me;
    } else if (!best && idleKeepOk && std::hypot(me.x - idleKeepMe.x, me.y - idleKeepMe.y) < 0.6f && std::fabs(me.z - idleKeepMe.z) < 1.f) {
        for (const Spot& sp : g_spots)
            if (sp.kind == idleKeep.kind && sp.home == idleKeep.home && sp.arg == idleKeep.arg && sp.piece == idleKeep.piece &&
                sp.e == idleKeep.e && sp.label.substr(0, sp.label.find(" (")) == idleKeep.label.substr(0, idleKeep.label.find(" ("))) { best = &sp; idleKept = true; break; }  // but for its need's percent, which moves
    } else if (!best) idleKeepOk = false;
    if (best && best->kind != Use::PutDown && !idleKept) {
        drawRect(bx - 0.003f, by - 0.005f, 0.006f, 0.010f, 0xFFFFFFC0);
        if (by > 0.71f && by < 0.81f) by = 0.71f;  // (v1.20) not under the prompt bar: its name reads above it
        drawText(best->label.c_str(), bx, by + 0.008f, 0.017f, 0xFFFFFFE0, 1);
    }
    g_promptNow = best ? best->label + " [" + best->tap + (best->hold.empty() ? "" : " | hold: " + best->hold) + "]" : std::string();
    if (best) {
        std::string line = best->tap.empty() ? std::string() : useKey() + ":  " + best->tap;
        if (!best->hold.empty()) line += (line.empty() ? "Hold " : "      Hold ") + useKey() + ":  " + best->hold;
        bar::line(line, 0.76f, 0.022f, 0.045f, 0.40f);  // above the game's own prompts (bottom centre)
    }
    const bool tap = g_tapQueued.exchange(false);
    static bool heldNothing = false;  // logged once a press: held with nothing to hold for
    if ((g_keyDown && !g_useWas) || g_freshPress.exchange(false)) g_holdFired = false, heldNothing = false;
    if (best && g_keyDown && !best->hold.empty() && !g_holdFired && now - g_keyDownAt > 0.7) g_holdFired = true, act(*best, true);
    else if (g_keyDown && !g_holdFired && !heldNothing && now - g_keyDownAt > 0.7) {
        heldNothing = true;
        util::log("homes: %s held: %s%s", useKey().c_str(), best ? "no hold here, at " : "nothing on offer", best ? best->label.c_str() : (cinematic ? " (the idle camera shows)" : ""));
    }
    if (best && tap && !g_holdFired) act(*best, false);
    else if (tap && !best) util::log("homes: %s tapped: nothing on offer%s", useKey().c_str(), cinematic ? " (the idle camera shows)" : "");
    g_useWas = g_keyDown;
}

// The Boutique (clothes.cpp): a piece bought for a lead waits at their wardrobe at home, to be put on there
void wardrobeBought(bool male, uint32_t id) {
    const std::string lead = male ? "jason" : "lucia";
    std::vector<uint32_t> v = newPieces(lead);
    v.erase(std::remove(v.begin(), v.end(), id), v.end());
    v.push_back(id);
    if (v.size() > 12) v.erase(v.begin());
    setNewPieces(lead, v);
}

// lab: homes list|enter ID|buy ID|leave|sign ID
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "pad") { g_padLast = arg == "1"; return padInUse() ? "prompts name the pad's buttons (" + padNames("A B X Y LB RB") + ")" : "prompts name the keyboard's keys"; }  // tests: pad 1|0
    if (!g_loaded) load();
    auto find = [&](const std::string& id) { for (int i = 0; i < int(g_homes.size()); ++i) if (g_homes[size_t(i)].id == id || g_homes[size_t(i)].label == id) return i; return -1; };
    if (sub == "wake") {  // wake [ID|none|now|die]: the home you wake up in (tests); now: as at the game's start; die: health to 0
        if (arg == "none") { g_ini.set("spawn", ""), saveIni(); return "no home to wake up in"; }
        if (arg == "now") return wakeAtHome("lab") ? "waking up at home" : "staying (see the log)";
        if (arg == "die") { jobs::post("die", [] { ENTITY::SET_ENTITY_HEALTH(game::me(), 0, Entity{}, FALSE, FALSE); }); return "dying"; }
        if (!arg.empty()) { const int i = find(arg); if (i < 0) return "no such home"; g_ini.set("spawn", g_homes[size_t(i)].id), saveIni(); }
        const std::string id = g_ini.get("spawn");
        return id.empty() ? std::string("no home to wake up in") : "waking up in " + (homeIndex(id) >= 0 ? g_homes[size_t(homeIndex(id))].label : id) + [] { std::string who; const int n = missionPedsNear(120.f, &who); return util::fmt("; %d mission people near", n) + (who.empty() ? "" : " (" + who + ")"); }();
    }
    if (sub == "enter") { const int i = find(arg); enter(i, false); return i < 0 ? "no such home" : "entering " + g_homes[size_t(i)].label; }
    if (sub == "leave") { const int i = homeYouAreIn(); leave(i); return i < 0 ? "not in a home" : "leaving"; }
    if (sub == "buy") { const int i = find(arg); if (i < 0) return "no such home"; buy(i, false); return "buying"; }
    if (sub == "fixer") { const int i = find(arg); if (i < 0) return "no such home"; buy(i, true); return "buying as a fixer-upper"; }
    if (sub == "sell") { const int i = find(arg); if (i < 0) return "no such home"; g_ini.seti("own." + g_homes[size_t(i)].id, 1); sell(i); return "selling"; }
    if (sub == "test" || sub == "testfixer") {  // owned for testing, nothing paid; "homes untest <id>" wipes it, nothing refunded
        const int i = find(arg);
        if (i < 0) return "no such home";
        const std::string id = g_homes[size_t(i)].id;
        g_ini.seti("own." + id, 1), g_ini.seti("test." + id, 1), g_ini.set("paid." + id, "0");
        if (sub == "testfixer") g_ini.seti("fixer." + id, 1), g_ini.seti("cond." + id, 35), g_ini.set("done." + id, "|");
        saveIni();
        updateBlips();
        return "owned for testing: " + g_homes[size_t(i)].label;
    }
    if (sub == "untest") {
        const int i = find(arg);
        if (i < 0) return "no such home";
        const std::string id = g_homes[size_t(i)].id;
        if (g_ini.geti("test." + id, 0) != 1) return "not a test home";
        for (size_t k = g_pieces.size(); k-- > 0;)
            if (g_pieces[k].home == id) { game::deleteEntity(g_pieces[k].e); g_pieces.erase(g_pieces.begin() + long(k)); }
        saveFurniture();
        for (const char* k : {"own.", "paid.", "scale.", "fixer.", "cond.", "done.", "safe.", "door.", "test.", "safeat."}) g_ini.set(std::string(k) + id, "");
        saveIni();
        clearHomeThings(id);
        dropBlip(g_homes[size_t(i)]);
        updateBlips();
        return "test home wiped: " + g_homes[size_t(i)].label;
    }
    if (sub == "list") {  // id=label $price @x,y (nearest first)
        const Vector3 me = game::coords(game::me());
        std::vector<int> o;
        for (int i = 0; i < int(g_homes.size()); ++i) o.push_back(i);
        std::sort(o.begin(), o.end(), [&](int a, int b) { return game::dist(me, g_homes[size_t(a)].origin) < game::dist(me, g_homes[size_t(b)].origin); });
        std::string r;
        for (int k = 0; k < 12 && k < int(o.size()); ++k) {
            const Home& h = g_homes[size_t(o[size_t(k)])];
            r += util::fmt("%s=%s $%lld %.0fm %s; ", h.id.c_str(), h.label.c_str(), (long long)h.price, game::dist(me, h.origin), fixer(h) || owned(h) ? "(owned)" : "");
        }
        return r;
    }
    if (sub == "ghosts") {  // ghosts [R]: the object list's things within R m (6) in this home that no probe meets (no collision: #9d's
        // clothes), and whether the game hands them back by model and place (tests)
        const float r = arg.empty() ? 6.f : float(atof(arg.c_str()));
        jobs::post("ghosts", [r] {
            const Vector3 me = game::coords(game::me());
            const int in = homeYouAreIn();
            std::string o;
            int n = 0, ghosts = 0;
            for (const auto& ob : doors::poolObjects()) {
                if (game::dist(ob.at, me) > r || (in >= 0 && !insideHome(g_homes[size_t(in)], ob.at))) continue;
                ++n;
                bool met = false;
                for (int opt : {4, 0}) {
                    const build::Hit a = build::probe(game::vec(ob.at.x, ob.at.y, ob.at.z + 1.5f), game::vec(ob.at.x, ob.at.y, ob.at.z - 0.5f), 16, game::me(), opt);
                    met = met || (a.ok && game::exists(a.e) && game::modelOf(a.e) == ob.model);
                }
                if (met) continue;
                ++ghosts;
                int ways = 0;  // which flag combinations hand it back: bit k = combination k
                const BOOL fl[5][3] = {{FALSE, FALSE, FALSE}, {FALSE, TRUE, FALSE}, {TRUE, FALSE, FALSE}, {FALSE, FALSE, TRUE}, {FALSE, TRUE, TRUE}};
                for (int k = 0; k < 5; ++k) {
                    const Entity a = vh::invoke<Entity>(0xB6C9BC961EBC05DDull, ob.at, 0.3f, ob.model, fl[k][0], fl[k][1], fl[k][2]);
                    if (game::exists(a) && game::modelOf(a) == ob.model) ways |= 1 << k;
                }
                o += util::fmt("%016llX %.2f %.2f %.2f w%d; ", (unsigned long long)ob.model, ob.at.x, ob.at.y, ob.at.z, ways);
                if (ghosts % 20 == 0) util::log("homes: ghost list: %s", o.c_str()), o.clear();
            }
            util::log("homes: ghosts: %d objects in %.0f m, %d no probe meets: %s", n, r, ghosts, o.c_str());
        });
        return "looking";
    }
    if (sub == "sets") {  // sets HASH,HASH,...: which of these entity sets the interior you're in has, and which are on (tests, #9d)
        const auto hs = util::split(arg, ',');
        jobs::post("sets", [hs] {
            const int in = vh::invoke<int>(0xA89B909E4BE89767ull, game::me());  // GET_INTERIOR_FROM_ENTITY
            std::string on, off;
            int valid = 0;
            for (const std::string& h : hs) {
                const uint32_t v = uint32_t(strtoul(h.c_str(), nullptr, 16));
                if (!vh::invoke<BOOL>(0x8EF037D92A900E8Full, in, v)) continue;  // _IS_INTERIOR_ENTITY_SET_VALID
                ++valid;
                (vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, v) ? on : off) += util::fmt("%08X ", v);  // IS_INTERIOR_ENTITY_SET_ACTIVE
            }
            util::log("homes: sets: interior %d: %zu asked, %d valid; on: %s; off: %s", in, hs.size(), valid, on.c_str(), off.c_str());
        });
        return "looking";
    }
    if (sub == "setscan") {  // setscan LABEL HASH,...: each set switched the other way a moment: the object list's things in it, to
        // ViceLiving\setscan.txt as LABEL|set|was on|key xN ... (tests, #9d)
        const size_t sp = arg.find(' ');
        const std::string label = sp == std::string::npos ? std::string("-") : arg.substr(0, sp);
        const auto hs = util::split(sp == std::string::npos ? arg : arg.substr(sp + 1), ',');
        jobs::post("setscan", [hs, label] {
            const int in = vh::invoke<int>(0xA89B909E4BE89767ull, game::me());
            const int hi = homeYouAreIn();
            auto list = [hi] {
                std::map<std::pair<uint64_t, int>, int> m;  // key, rounded x*10+y -> count
                for (const auto& o : doors::poolObjects())
                    if (hi < 0 || onFootprint(g_homes[size_t(hi)], o.at, 1.f)) ++m[{o.model, int(std::lround(o.at.x * 10)) * 100003 + int(std::lround(o.at.y * 10))}];
                return m;
            };
            for (const std::string& h : hs) {
                const uint32_t v = uint32_t(strtoul(h.c_str(), nullptr, 16));
                if (!vh::invoke<BOOL>(0x8EF037D92A900E8Full, in, v)) continue;
                const bool wasOn = vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, v) != FALSE;
                const auto before = list();
                if (wasOn) vh::invoke<void>(0xF85AE000CC47E5D3ull, in, v, TRUE);  // on: what goes when it's off
                else vh::invoke<void>(0xEE3128C6E8B2F554ull, in, v, 0, TRUE);     // off: what comes when it's on
                WAIT(800);
                const auto after = list();
                const auto& more = wasOn ? before : after;
                const auto& less = wasOn ? after : before;
                std::map<uint64_t, int> diff;
                for (const auto& kv : more) {
                    auto it = less.find(kv.first);
                    const int left = it == less.end() ? 0 : it->second;
                    if (left < kv.second) diff[kv.first.first] += kv.second - left;
                }
                std::string o;
                for (const auto& g : diff) o += util::fmt("%016llX x%d ", (unsigned long long)g.first, g.second);
                util::log("homes: setscan %08X: was %s; %zu -> %zu kinds; %zu kinds in it", v, wasOn ? "on" : "off", before.size(), after.size(), diff.size());
                if (FILE* f = _wfopen((util::dataDir() + L"setscan.txt").c_str(), L"ab")) {  // the whole of it (the log cuts lines at 1 KB)
                    const std::string line = util::fmt("%s|%08X|%d|", label.c_str(), v, wasOn ? 1 : 0) + o + "\n";
                    fwrite(line.data(), 1, line.size(), f);
                    fclose(f);
                }
                if (wasOn) vh::invoke<void>(0xEE3128C6E8B2F554ull, in, v, 0, TRUE);
                else vh::invoke<void>(0xF85AE000CC47E5D3ull, in, v, TRUE);
                WAIT(500);
            }
            util::log("homes: setscan done");
        });
        return "scanning";
    }
    if (sub == "set") {  // set HASH on|off: an entity set of the interior you're in (tests, #9d)
        const auto a = util::split(arg, ' ');
        if (a.size() < 2) return "set HASH on|off";
        const uint32_t v = uint32_t(strtoul(a[0].c_str(), nullptr, 16));
        const bool turnOn = a[1] == "on";
        jobs::post("set", [v, turnOn] {
            const int in = vh::invoke<int>(0xA89B909E4BE89767ull, game::me());
            if (turnOn) vh::invoke<void>(0xEE3128C6E8B2F554ull, in, v, 0, TRUE);  // ACTIVATE_INTERIOR_ENTITY_SET
            else vh::invoke<void>(0xF85AE000CC47E5D3ull, in, v, TRUE);            // DEACTIVATE_INTERIOR_ENTITY_SET
            WAIT(300);
            util::log("homes: set %08X %s: now %d", v, turnOn ? "on" : "off", vh::invoke<BOOL>(0xEDA0A7BDCD7EF35Dull, in, v) ? 1 : 0);
        });
        return "switching";
    }
    if (sub == "modelhide") {  // modelhide KEY X Y Z [off]: the game's own model hide at a spot (tests, #9d)
        const auto a = util::split(arg, ' ');
        if (a.size() < 4) return "modelhide KEY X Y Z [off]";
        const uint64_t key = strtoull(a[0].c_str(), nullptr, 16);
        const Vector3 at = game::vec(float(atof(a[1].c_str())), float(atof(a[2].c_str())), float(atof(a[3].c_str())));
        const bool off = a.size() > 4 && a[4] == "off";
        jobs::post("modelhide", [key, at, off] {
            if (off) vh::invoke<void>(0x8909DEC5C0C7567Aull, at, 0.3f, key, FALSE);
            else vh::invoke<void>(0x04C3BBD9F967B74Cull, at, 0.3f, key, FALSE, FALSE);
            WAIT(500);
            int left = 0;
            for (const auto& ob : doors::poolObjects()) if (ob.model == key && game::dist(ob.at, at) < 0.3f) ++left;
            util::log("homes: modelhide %016llX %s: %d left in the object list there", (unsigned long long)key, off ? "off" : "on", left);
        });
        return off ? "showing" : "hiding";
    }
    if (sub == "closest") {  // closest <model> <radius>: does GET_CLOSEST_OBJECT_OF_TYPE find it, called which way
        const size_t sp = arg.find(' ');
        const std::string model = arg.substr(0, sp);
        const float r = sp == std::string::npos ? 5.f : strtof(arg.c_str() + sp + 1, nullptr);
        const Vector3 me = game::coords(game::me());
        const uint32_t hsh = uint32_t(util::modelKey(model));
        const Entity a = vh::invoke<Entity>(0xB6C9BC961EBC05DDull, me, r, hsh, FALSE, FALSE, FALSE);
        const Entity b = vh::invoke<Entity>(0xB6C9BC961EBC05DDull, me.x, me.y, me.z, r, hsh, FALSE, FALSE, FALSE);
        return util::fmt("%s %08X: vec %d (%.1f %.1f %.1f), xyz %d (%.1f %.1f %.1f)", model.c_str(), hsh, game::exists(a) ? 1 : 0, game::coords(a).x, game::coords(a).y,
                         game::coords(a).z, game::exists(b) ? 1 : 0, game::coords(b).x, game::coords(b).y, game::coords(b).z);
    }
    if (sub == "testpiece") {  // testpiece MODEL [view]: a piece put in a test home for free (homes untest takes it away with the home);
        // view: 2 m out from you the way the camera looks, so it's in the middle of the view (tests can't turn the camera)
        const int hi = homeYouAreIn();
        if (hi < 0 || g_ini.geti("test." + g_homes[size_t(hi)].id, 0) != 1) return "stand in a test home";
        const auto a = util::split(arg, ' ');
        const std::string model = a.empty() ? "" : a[0];
        const bool view = a.size() > 1 && a[1] == "view";
        for (const Furn& f : g_furn)
            if (f.model == model) {
                jobs::post("test piece", [f, hi, view] {
                    Piece p;
                    p.home = g_homes[size_t(hi)].id, p.model = f.model, p.label = f.label, p.key = util::modelKey(f.model), p.price = 0;
                    p.at = floorAhead(g_ahead), p.heading = game::heading(game::me()) + 3.14159f;
                    if (view) {
                        const Vector3 me = game::coords(game::me()), d = camDir();
                        const float l = std::max(0.1f, std::hypot(d.x, d.y));
                        // open floor: the first of these distances where a line down meets the floor at your feet, not a counter
                        Vector3 at = game::vec(me.x + d.x / l * 2.f, me.y + d.y / l * 2.f, me.z - 1.f);
                        for (const float out : {2.f, 1.6f, 2.4f, 1.3f, 2.8f}) {
                            const Vector3 q = game::vec(me.x + d.x / l * out, me.y + d.y / l * out, me.z);
                            const build::Hit h = build::probe(game::vec(q.x, q.y, me.z + 1.0f), game::vec(q.x, q.y, me.z - 2.f), 17, game::me());
                            if (h.ok && std::fabs(h.at.z - (me.z - 1.f)) < 0.25f) { at = h.at; break; }
                        }
                        p.at = at, p.heading = std::atan2(d.x / l, -d.y / l);  // facing back at you (radians)
                    }
                    std::string why;
                    if (!makePiece(&p, &why)) return util::log("homes: test piece: %s", why.c_str());
                    g_pieces.push_back(p);
                    saveFurniture();
                });
                return "placing " + f.label;
            }
        return "no such furniture";
    }
    if (sub == "teston") {  // teston MODEL: a free piece (test home) set on top of the last piece placed, which is then selected
        const int hi = homeYouAreIn();
        if (hi < 0 || g_ini.geti("test." + g_homes[size_t(hi)].id, 0) != 1) return "stand in a test home";
        if (g_pieces.empty()) return "no piece to stand it on";
        for (const Furn& f : g_furn)
            if (f.model == arg) {
                jobs::post("test on", [f, hi] {
                    const int under = int(g_pieces.size()) - 1;
                    const Piece u = g_pieces[size_t(under)];
                    const Box bu = modelBox(u.key);
                    Piece p;
                    p.home = g_homes[size_t(hi)].id, p.model = f.model, p.label = f.label, p.key = util::modelKey(f.model), p.price = 0;
                    const Box bp = modelBox(p.key);
                    const float mx = (bu.x0 + bu.x1) / 2, my = (bu.y0 + bu.y1) / 2, cs = std::cos(u.heading), sn = std::sin(u.heading);
                    const float px = (bp.x0 + bp.x1) / 2, py = (bp.y0 + bp.y1) / 2;
                    p.heading = u.heading;
                    p.at = game::vec(u.at.x + (mx - px) * cs - (my - py) * sn, u.at.y + (mx - px) * sn + (my - py) * cs, u.at.z + bu.z1 - bp.z0);
                    std::string why;
                    if (!makePiece(&p, &why)) return util::log("homes: test on: %s", why.c_str());
                    g_pieces.push_back(p);
                    g_selPiece = under;
                    saveFurniture();
                    util::log("homes: test on: %s on %s: %s", p.label.c_str(), u.label.c_str(), standsOn(p, u) ? "stands on it" : "NOT on it");
                });
                return "placing " + f.label + " on top";
            }
        return "no such furniture";
    }
    if (sub == "build") { build::g_want = true; return "rearranging"; }
    if (sub == "camto") {  // camto FX FY FZ TX TY TZ: Rearrange's camera at F looking at T (testing; it flies on from there)
        float v[6] = {};
        if (sscanf(arg.c_str(), "%f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return "camto FX FY FZ TX TY TZ";
        if (!build::g_on) return "not rearranging";
        const float dx = v[3] - v[0], dy = v[4] - v[1], dz = v[5] - v[2];
        build::g_pos = game::vec(v[0], v[1], v[2]), build::g_vel = game::vec(0.f, 0.f, 0.f);
        build::g_yaw = std::atan2(-dx, dy), build::g_pitch = std::atan2(dz, std::hypot(dx, dy));
        return util::fmt("camera at %.2f %.2f %.2f", v[0], v[1], v[2]);
    }
    if (sub == "shopgo") {  // shopgo WORDS: Buy jumps to the first piece whose name has them (testing)
        if (!build::g_on || !build::g_shop) return "Buy isn't open";
        std::string w = arg;
        for (char& c : w) c = char(tolower(c));
        for (const Furn& f : g_furn)
            if (util::lower(f.label).find(w) != std::string::npos || f.model == w) {
                build::shopGoTo(f.model);
                build::shopPreview();
                return "showing " + f.label;
            }
        return "nothing called that";
    }
    if (sub == "hour") {  // hour N: the clock set to N:00 (testing lamps at night)
        CLOCK::SET_CLOCK_TIME(atoi(arg.c_str()) % 24, 0, 0, FALSE);
        return util::fmt("it's %02d:00", CLOCK::GET_CLOCK_HOURS());
    }
    if (sub == "value") {  // value: what the home you're in sells for, and its furniture's part (testing)
        const int hi = homeYouAreIn();
        if (hi < 0) return "not in a home";
        return util::fmt("%s sells for %lld, furniture %lld", g_homes[size_t(hi)].label.c_str(), (long long)sellsFor(g_homes[size_t(hi)]), (long long)furnitureValue(g_homes[size_t(hi)]));
    }
    if (sub == "tint") {  // tint N: the last piece's colour variant set to N, read back (testing)
        if (g_pieces.empty() || !game::exists(g_pieces.back().e)) return "no piece";
        const int n = atoi(arg.c_str());
        const Entity e = g_pieces.back().e;
        const int was = OBJECT::GET_OBJECT_TINT_INDEX(e);
        OBJECT::SET_OBJECT_TINT_INDEX(e, n);
        return util::fmt("%s tint %d -> %d, reads %d", g_pieces.back().label.c_str(), was, n, OBJECT::GET_OBJECT_TINT_INDEX(e));
    }
    if (sub == "keylayout") {  // keylayout [azerty|off]: Rearrange's keys as on a French keyboard (tests: the PC's layouts aren't touched)
        build::g_testLayout = arg == "azerty" ? "azerty" : "";
        return util::fmt("layout %s: fly %s%s%s%s, down %s, turn %s %s, buy %s, colour %s", arg == "azerty" ? "azerty (test)" : "the PC's", build::keyName('W').c_str(), build::keyName('A').c_str(),
                         build::keyName('S').c_str(), build::keyName('D').c_str(), build::keyName('Q').c_str(), build::keyName('Z').c_str(), build::keyName('X').c_str(), build::keyName('F').c_str(), build::keyName('V').c_str());
    }
    if (sub == "roommap") {  // roommap [STEP] [DZ]: the home you're in from above, DZ m over its floor: # the game knows a room there, . under a ceiling but no room (tests)
        const int in = homeYouAreIn();
        if (in < 0) return "not in a home";
        float step = 0.3f, dz = 1.5f;
        sscanf_s(arg.c_str(), "%f %f", &step, &dz);
        const Home& h = g_homes[size_t(in)];
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (const Room& r : h.roomList) x0 = std::min(x0, r.x - r.w / 2), x1 = std::max(x1, r.x + r.w / 2), y0 = std::min(y0, r.y - r.d / 2), y1 = std::max(y1, r.y + r.d / 2);
        const int s = turnSign(h);
        const float a = h.turn * float(s), c = std::cos(a), sn = std::sin(a);
        for (float y = y1; y >= y0; y -= step) {
            std::string l;
            for (float x = x0; x <= x1; x += step * 0.5f) {
                const Vector3 p = game::vec(h.origin.x + x * c - y * sn, h.origin.y + x * sn + y * c, h.origin.z + h.lz + dz);
                l += INTERIOR::GET_INTERIOR_FROM_COLLISION(p) ? '#' : rayHit(p, game::vec(p.x, p.y, p.z + 6.f), nullptr) ? '.' : ' ';
            }
            util::log("rm %6.2f %s", y, l.c_str());
        }
        return util::fmt("x from %.2f, a letter %.2f m", x0, step * 0.5f);
    }
    if (sub == "roomat") {  // roomat X Y Z: what the game says of that point, and the floor and ceiling there (tests)
        Vector3 p{};
        if (sscanf_s(arg.c_str(), "%f %f %f", &p.x, &p.y, &p.z) != 3) return "roomat X Y Z";
        Vector3 up{}, down{};
        const bool u = rayHit(p, game::vec(p.x, p.y, p.z + 9.f), &up), d = rayHit(p, game::vec(p.x, p.y, p.z - 9.f), &down);
        return util::fmt("at %d, from collision %d; ceiling %s%.2f, floor %s%.2f", INTERIOR::GET_INTERIOR_AT_COORDS(p), INTERIOR::GET_INTERIOR_FROM_COLLISION(p),
                         u ? "" : "none ", up.z, d ? "" : "none ", down.z);
    }
    if (sub == "campos") {  // campos: Rearrange's camera (tests)
        if (!build::g_on) return "not rearranging";
        return util::fmt("camera at %.2f %.2f %.2f", build::g_pos.x, build::g_pos.y, build::g_pos.z);
    }
    if (sub == "resethouse") {  // resethouse: Rearrange's Home / D-pad up pressed twice (testing)
        if (!build::g_on) return "not rearranging";
        build::act(VK_HOME), build::act(VK_HOME);
        return "done";
    }
    if (sub == "undo") {  // undo: Rearrange's undo, as Backspace does it (testing)
        if (!build::g_on) return "not rearranging";
        build::undo();
        return util::fmt("%d left to undo", int(build::g_undo.size()));
    }
    if (sub == "indoors") {  // indoors X Y Z: whether that spot counts as in the home you're in, and what is over it (testing)
        const int hi = homeYouAreIn();
        Vector3 p{}, up{};
        if (hi < 0 || sscanf_s(arg.c_str(), "%f %f %f", &p.x, &p.y, &p.z) != 3) return "homes indoors X Y Z, in a home";
        std::string s = util::fmt("on the plan %d, sign %d", insideHome(g_homes[size_t(hi)], p), turnSign(g_homes[size_t(hi)]));
        for (const int o : {7, 5, 4, 0}) {
            const build::Hit u = build::probe(game::vec(p.x, p.y, p.z + 0.3f), game::vec(p.x, p.y, p.z + 12.f), 1, game::me(), o);
            s += util::fmt("; options %d: %s %.2f", o, u.ok ? "over it at" : "nothing", u.at.z);
        }
        return s;
    }
    if (sub == "walllog") { g_wallLog = !g_wallLog; return g_wallLog ? "the wall checks are logged" : "off"; }
    if (sub == "held") {  // held: what Rearrange holds and where (testing)
        if (!build::g_on) return "not rearranging";
        if (build::g_held < 0 || build::g_held >= int(g_pieces.size()))
            return util::fmt("nothing held; aim %s at %.2f %.2f %.2f, entity %d object %d, hover %s", build::g_aim.ok ? "on something" : "at nothing", build::g_aim.at.x, build::g_aim.at.y,
                             build::g_aim.at.z, game::exists(build::g_aim.e) ? 1 : 0, game::exists(build::g_aim.e) && ENTITY::IS_ENTITY_AN_OBJECT(build::g_aim.e) ? 1 : 0,
                             build::g_hoverPiece >= 0 ? g_pieces[size_t(build::g_hoverPiece)].label.c_str() : game::exists(build::g_hover) ? "the house's" : "none") +
                   (game::exists(build::g_hover) ? util::fmt(" %016llX", (unsigned long long)game::modelOf(build::g_hover)) : std::string());
        const Piece& p = g_pieces[size_t(build::g_held)];
        const Vector3 eye = CAM::GET_FINAL_RENDERED_CAM_COORD();  // front: how far its front (-y) is turned from the camera, in degrees
        const float dx = eye.x - p.at.x, dy = eye.y - p.at.y, dl = std::max(0.01f, std::hypot(dx, dy));
        const float cosf = std::sin(p.heading) * dx / dl - std::cos(p.heading) * dy / dl;
        return util::fmt("%s at %.2f %.2f %.2f hd %.2f, ok %d, snap %d, target z %.2f, aim %.2f %.2f %.2f normal %.2f %.2f %.2f%s%s", p.label.c_str(), p.at.x, p.at.y, p.at.z, p.heading, build::g_heldOk ? 1 : 0, build::g_snapped ? 1 : 0, build::g_target.z,
                         build::g_aim.at.x, build::g_aim.at.y, build::g_aim.at.z, build::g_aim.normal.x, build::g_aim.normal.y, build::g_aim.normal.z,
                         g_noRoomWhy.empty() ? "" : ", ", g_noRoomWhy.c_str()) + util::fmt(", front turned %d from you", int(std::acos(std::max(-1.f, std::min(1.f, cosf))) * 57.3f));
    }
    if (sub == "hang") {  // hang MODEL: a free piece (test home) hung on the wall ahead of you, as Put Down does it
        const int hi = homeYouAreIn();
        if (hi < 0 || g_ini.geti("test." + g_homes[size_t(hi)].id, 0) != 1) return "stand in a test home";
        for (const Furn& f : g_furn)
            if (f.model == arg) {
                jobs::post("test hang", [f, hi] {
                    Piece p;
                    p.home = g_homes[size_t(hi)].id, p.model = f.model, p.label = f.label, p.key = util::modelKey(f.model), p.price = 0;
                    p.at = floorAhead(0.6f), p.heading = game::heading(game::me());
                    std::string why;
                    if (!makePiece(&p, &why)) return util::log("homes: test hang: %s", why.c_str());
                    g_wallLog = true;
                    const bool flat = hangable(p), ok = hangAhead(p);
                    g_wallLog = false;
                    util::log("homes: test hang %s: flat %d, %s at %.2f %.2f %.2f hd %.2f%s%s", f.label.c_str(), flat ? 1 : 0, ok ? "hung" : "NOT hung", p.at.x, p.at.y, p.at.z, p.heading, ok ? "" : ": ", ok ? "" : g_wallWhy.c_str());
                    if (!ok) game::deleteEntity(p.e);
                    else g_pieces.push_back(p), saveFurniture();
                });
                return "hanging " + f.label;
            }
        return "no such furniture";
    }
    if (sub == "sit") {  // sit: on the nearest seat of yours within 4 m, as its spot does it
        const Vector3 me = game::coords(game::me());
        int best = -1;
        float bd = 4.f;
        for (size_t k = 0; k < g_pieces.size(); ++k)
            if (!g_pieces[k].stored && game::exists(g_pieces[k].e) && isSeat(g_pieces[k]) && game::dist(me, g_pieces[k].at) < bd) bd = game::dist(me, g_pieces[k].at), best = int(k);
        if (arg == "ahead" || arg == "behind") {  // sit ahead: the house's own seat straight in front of you (testing: the game camera can't be
            // steered); sit behind: the one behind you, up to 5 m (from in front of a TV: the sofa that faces it)
            const Vector3 h = game::vec(me.x, me.y, me.z + 0.4f);
            const float hd = game::heading(game::me());  // radians
            const float sg = arg == "behind" ? -1.f : 1.f, fx = -std::sin(hd) * sg, fy = std::cos(hd) * sg;
            static const float kNear[] = {1.2f, 1.8f, 2.4f}, kFar[] = {1.2f, 1.8f, 2.4f, 3.0f, 3.6f, 4.2f, 4.8f};
            const bool wide = arg == "behind";
            for (const float out : wide ? std::vector<float>(std::begin(kFar), std::end(kFar)) : std::vector<float>(std::begin(kNear), std::end(kNear))) {  // at seat height (40 cm up) that far out
                const build::Hit a = build::probe(h, game::vec(h.x + fx * out, h.y + fy * out, me.z - 0.6f), 16, game::me());
                if (a.ok && game::exists(a.e) && !ourPiece(a.e) && seatKeys().count(game::modelOf(a.e))) {
                    const std::string nm = build::houseName(game::modelOf(a.e));
                    sitOnSeat(a.e, nm);
                    return "sitting on the house's " + nm;
                }
            }
            return "no house seat " + arg;
        }
        if (arg == "house" || best < 0) {  // sit house: the house's own seat in the middle of the view
            for (const Spot& sp : g_spots)
                if (sp.kind == Use::HouseSeat) { sitOnSeat(sp.e, sp.label); return "sitting on the house's " + sp.label; }
            if (arg == "house") return "no house seat in view";
        }
        if (best < 0) return "no seat within 4 m";
        sitOn(best);
        return "sitting on " + g_pieces[size_t(best)].label;
    }
    if (sub == "findbeds") {  // findbeds: the house's own beds near the home you're in, from above (testing)
        jobs::post("findbeds", [] {
            const int hi = homeYouAreIn();
            const Vector3 c = hi >= 0 ? g_homes[size_t(hi)].origin : game::coords(game::me());
            std::string o;
            std::set<uint64_t> got;
            for (float dx = -18.f; dx <= 18.f; dx += 0.6f)
                for (float dy = -18.f; dy <= 18.f; dy += 0.6f) {
                    const build::Hit a = build::probe(game::vec(c.x + dx, c.y + dy, c.z + 9.f), game::vec(c.x + dx, c.y + dy, c.z - 8.f), 16, game::me());
                    if (!a.ok || !game::exists(a.e) || !bedKeys().count(game::modelOf(a.e))) continue;
                    const Vector3 e = game::coords(a.e);
                    const uint64_t k = (uint64_t(int64_t(e.x * 10.f)) << 32) ^ uint64_t(int64_t(e.y * 10.f));
                    if (!got.insert(k).second) continue;
                    o += util::fmt("%s at %.2f %.2f %.2f heading %.2f; ", build::houseName(game::modelOf(a.e)).c_str(), e.x, e.y, e.z, game::heading(a.e));
                }
            util::log("homes: findbeds: %s", o.empty() ? "none" : o.c_str());
        });
        return "looking";
    }
    if (sub == "findstack") {  // findstack [R]: the house's own things standing on its other things within R m (8), for testing riders
        const float r = arg.empty() ? 8.f : float(atof(arg.c_str()));
        jobs::post("findstack", [r] {
            const Vector3 me = game::coords(game::me());
            std::vector<Entity> found;
            std::string o;
            for (float dx = -r; dx <= r; dx += 0.4f)
                for (float dy = -r; dy <= r; dy += 0.4f) {
                    const float x = me.x + dx, y = me.y + dy;
                    const build::Hit a = build::probe(game::vec(x, y, me.z + 2.f), game::vec(x, y, me.z - 1.5f), 16, game::me());
                    if (!a.ok || !game::exists(a.e) || ourPiece(a.e) || !ENTITY::IS_ENTITY_AN_OBJECT(a.e)) continue;
                    const Box ba = modelBox(game::modelOf(a.e));
                    if (!ba.ok || ba.z1 - ba.z0 > 1.6f) continue;
                    const build::Hit b = build::probe(game::vec(x, y, a.at.z - 0.01f), game::vec(x, y, me.z - 1.5f), 16, a.e);
                    if (!b.ok || !game::exists(b.e) || ourPiece(b.e) || !ENTITY::IS_ENTITY_AN_OBJECT(b.e)) continue;
                    if (std::fabs(game::coords(a.e).z + ba.z0 - b.at.z) > 0.06f) continue;
                    bool dup = false;
                    for (const Entity& e : found) dup = dup || e == b.e;
                    if (dup) continue;
                    found.push_back(b.e);
                    const Vector3 bc = game::coords(b.e);
                    o += util::fmt("%016llX on %016llX at %.2f %.2f %.2f (top %.2f); ", (unsigned long long)game::modelOf(a.e), (unsigned long long)game::modelOf(b.e), bc.x, bc.y, bc.z, b.at.z);
                    if (found.size() >= 8) break;
                }
            util::log("homes: findstack: %s", o.empty() ? "none" : o.c_str());
        });
        return "looking";
    }
    if (sub == "wardrobe") {  // wardrobe state|spot|use|save|forget N|new ITEM: the home wardrobe, for testing
        const std::string lead = leadKey();
        if (arg == "use" || arg == "save") return "wardrobe: " + useWardrobe(arg == "save");
        if (arg == "spot") {
            for (const Spot& sp : g_spots)
                if (sp.kind == Use::Wardrobe) return "wardrobe spot: " + sp.label + " | " + sp.tap + " | " + sp.hold;
            return "wardrobe spot: none";
        }
        if (arg.rfind("list ", 0) == 0) {  // list A,B,C: an outfit of these pieces, in the first free place (a test's: with one the game doesn't have)
            const int slot = lead.empty() ? 0 : saveSlot(lead);
            if (!slot) return "not Jason or Lucia";
            wd().set(util::fmt("%s.%d", lead.c_str(), slot), arg.substr(5)), wd().seti(lead + ".last", slot), wdSave();
            return util::fmt("wardrobe: outfit %d is %s", slot, arg.substr(5).c_str());
        }
        if (arg == "clear") {  // this lead's outfits and waiting pieces gone (a test's clean start)
            if (lead.empty()) return "not Jason or Lucia";
            for (int n = 1; n <= kOutfits; ++n) wd().set(util::fmt("%s.%d", lead.c_str(), n), "");
            wd().seti(lead + ".last", 0);
            setNewPieces(lead, {});
            return "wardrobe cleared";
        }
        if (arg.rfind("forget ", 0) == 0) {
            if (lead.empty()) return "not Jason or Lucia";
            wd().set(lead + "." + arg.substr(7), ""), wdSave();
            return "forgot outfit " + arg.substr(7);
        }
        if (arg.rfind("new ", 0) == 0) {
            if (lead.empty()) return "not Jason or Lucia";
            std::vector<uint32_t> v = newPieces(lead);
            v.push_back(uint32_t(strtoul(arg.c_str() + 4, nullptr, 16)));
            setNewPieces(lead, v);
            return "new piece waiting";
        }
        if (lead.empty()) return "wardrobe state: not Jason or Lucia";
        std::string sl;
        for (int n : savedOutfits(lead)) sl += util::fmt("%s%d", sl.empty() ? "" : ",", n);
        return util::fmt("wardrobe state: %s outfits [%s] last %d new %zu", lead.c_str(), sl.c_str(), wd().geti(lead + ".last", 0), newPieces(lead).size());
    }
    if (sub == "objs") {  // objs [R] [FILTER]: every object in the game's object pool within R m, named from our lists (issue #9d)
        float r = 6.f;
        char filt[64] = {};
        sscanf(arg.c_str(), "%f %63s", &r, filt);
        static std::map<uint64_t, std::string> names;
        if (names.empty()) {
            for (const std::string& raw : util::readLines(util::dataDir() + L"objects.txt")) {
                if (raw.empty() || raw[0] == '#') continue;
                const auto f = util::split(raw, '|');
                if (f.size() >= 2) names[f.size() >= 3 && f[2].rfind("0x", 0) == 0 ? strtoull(f[2].c_str(), nullptr, 16) : util::modelKey(f[1])] = f[1];
            }
            for (const Furn& f : g_furn) names[util::modelKey(f.model)] = f.model;
        }
        const Vector3 me = game::coords(game::me());
        std::map<std::string, int> count;
        int n = 0;
        for (const auto& o : doors::poolObjects()) {
            ++n;
            if (game::dist(o.at, me) > r) continue;
            const auto it = names.find(o.model);
            std::string nm = it != names.end() ? it->second : util::fmt("%016llX", (unsigned long long)o.model);
            if (!lifeKind(o.model).empty()) nm = "[" + lifeKind(o.model) + "] " + nm;  // something to use at home (v1.17)
            if (filt[0] && util::lower(nm).find(util::lower(filt)) == std::string::npos) continue;
            ++count[nm];
        }
        std::string out = util::fmt("%d objects; ", n);
        for (const auto& c : count) out += c.second > 1 ? util::fmt("%s x%d, ", c.first.c_str(), c.second) : c.first + ", ";
        return out;
    }
    if (sub == "lifego") {  // lifego KIND: next to the nearest thing of that kind on your floor within 30 m, facing it (tests, v1.17)
        const Vector3 me = game::coords(game::me());
        const int in = homeYouAreIn();
        if (in < 0) return "not inside a home";
        float bd = 30.f; Vector3 best{}; bool any = false;
        for (const auto& o : doors::poolObjects()) {  // inside: the prompts are only offered in the home
            const bool is = arg == "bed" ? bedKeys().count(o.model) != 0 : arg == "seat" ? seatKeys().count(o.model) != 0 : arg == "wardrobe" ? wardrobeKeys().count(o.model) != 0 : lifeKind(o.model) == arg;
            if (!is || std::fabs(o.at.z - me.z) > 9.f || !insideHome(g_homes[size_t(in)], o.at)) continue;  // any floor
            const float d = game::dist(o.at, me);
            if (d < bd) bd = d, best = o.at, any = true;
        }
        if (!any) return "no " + arg + " within 30 m in this home";
        const float dx = me.x - best.x, dy = me.y - best.y, l = std::max(0.1f, std::hypot(dx, dy));
        Vector3 to = game::vec(best.x + dx / l * 1.1f, best.y + dy / l * 1.1f, best.z + 0.5f);
        float gz = 0;
        to.z = game::groundZ(to, &gz) && gz < best.z + 0.5f && gz > best.z - 3.f ? gz + 0.05f : me.z;  // its floor
        bool stood = false;  // rather open floor beside it with no wall between
        for (float r = 0.9f; r < 2.2f && !stood; r += 0.3f)
            for (int k = 0; k < 16 && !stood; ++k) {
                Vector3 q = game::vec(best.x + std::cos(float(k) * 0.3927f) * r, best.y + std::sin(float(k) * 0.3927f) * r, best.z + 1.0f);
                float fz;
                if (!floorAt(q.x, q.y, best.z + 0.8f, &fz) || fz < best.z - 3.f) continue;
                const float up = fz - (g_homes[size_t(in)].origin.z + g_homes[size_t(in)].lz);
                if (up > 0.25f && up < 2.2f) continue;  // on a shelf or a step, not a floor
                if (!rayHit(game::vec(q.x, q.y, fz + 1.5f), game::vec(q.x, q.y, fz + 9.f), nullptr)) continue;
                q.z = fz + 1.0f;
                if (!insideHome(g_homes[size_t(in)], q) || !openFloor(q) || rayHit(game::vec(q.x, q.y, q.z + 0.6f), game::vec(best.x, best.y, std::max(best.z, fz) + 1.2f), nullptr)) continue;
                to = q, stood = true;
            }
        jobs::post("lifego", [to, best] {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), to, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(best.x - to.x), best.y - to.y));
        });
        return util::fmt("going to the %s at %.1f %.1f %.1f (%.1f m)", arg.c_str(), best.x, best.y, best.z, bd);
    }
    if (sub == "lifeuse") {  // lifeuse KIND [hold]: use the nearest thing of that kind within 4 m, as its prompt does (tests)
        const auto a = util::split(arg, ' ');
        const Vector3 me = game::coords(game::me());
        float bd = 4.f; Vector3 best{}; bool any = false;
        for (const auto& o : doors::poolObjects())
            if (lifeKind(o.model) == a[0] && game::dist(o.at, me) < bd) bd = game::dist(o.at, me), best = o.at, any = true;
        if (!any) return "no " + a[0] + " within 4 m";
        const LifeUse* u = lifeUse(a[0]);
        if (!u) return "nothing to do with a " + a[0];
        const bool hold = a.size() > 1 && a[1] == "hold";
        // no entity handle from the object list: face the point, and for things used in place, stand where it is
        jobs::post("lifeuse", [best] { ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(best.x - game::coords(game::me()).x), best.y - game::coords(game::me()).y)); });
        lifeStart(a[0], hold, Entity{});
        return util::fmt("using the %s %.1f m away (%s)", a[0].c_str(), bd, hold ? u->hold : u->tap);
    }
    if (sub == "prompt") return g_promptNow.empty() ? std::string(CAM::IS_CINEMATIC_CAM_RENDERING() ? "no prompt (the idle camera is showing)" : "no prompt") : "on screen: " + g_promptNow + (CAM::IS_CINEMATIC_CAM_RENDERING() ? " (kept under the idle camera)" : "");  // tests: what E would do now
    if (sub == "scene") {  // scene NAME [place]: play a scenario where you stand (at position, or "place": in place); 2.5 s on, log if it runs
        const auto a = util::split(arg, ' ');
        const std::string name = a.empty() ? "" : a[0];
        const bool inPlace = a.size() > 1 && a[1] == "place";
        jobs::post("scene", [name, inPlace] {
            const Ped me = game::me();
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, TRUE);
            WAIT(100);
            if (inPlace) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, util::joaat(name.c_str()), -1, TRUE, 0, -1.0f, FALSE);
            else TASK::TASK_START_SCENARIO_AT_POSITION(me, util::joaat(name.c_str()), game::coords(me), game::heading(me), -1, FALSE, FALSE, 0, -1.0f, FALSE);
            WAIT(2500);
            util::log("homes: scene %s (%s): using %d active %d", name.c_str(), inPlace ? "in place" : "at position",
                      PED::IS_PED_USING_ANY_SCENARIO(me, FALSE) ? 1 : 0, vh::invoke<BOOL>(0x7D37D33C55ECA06Bull, me, FALSE) ? 1 : 0);
        });
        return "playing " + name;
    }
    if (sub == "life") return lifeActive() ? util::fmt("doing: %s", g_life.kind.c_str()) : std::string("doing nothing");
    if (sub == "nocoll") {  // nocoll [R]: objects round you that a ray only meets when it doesn't skip things without collision (testing #9's clothes)
        const float r = arg.empty() ? 8.f : float(atof(arg.c_str()));
        jobs::post("nocoll", [r] {
            const Vector3 me = game::coords(game::me());
            std::vector<Entity> with4, with0;
            auto add = [](std::vector<Entity>& v, const Entity& e) { for (const Entity& f : v) if (f == e) return; v.push_back(e); };
            for (float dx = -r; dx <= r; dx += 0.35f)
                for (float dy = -r; dy <= r; dy += 0.35f)
                    for (int opt : {4, 0}) {
                        const build::Hit a = build::probe(game::vec(me.x + dx, me.y + dy, me.z + 1.2f), game::vec(me.x + dx, me.y + dy, me.z - 1.5f), 16, game::me(), opt);
                        if (a.ok && game::exists(a.e) && ENTITY::IS_ENTITY_AN_OBJECT(a.e)) add(opt ? with4 : with0, a.e);
                    }
            std::string o;
            int only = 0;
            for (const Entity& e : with0) {
                bool seen = false;
                for (const Entity& f : with4) seen = seen || f == e;
                if (seen) continue;
                ++only;
                const Vector3 c = game::coords(e);
                o += util::fmt("%s %016llX at %.1f %.1f %.1f; ", build::houseName(game::modelOf(e)).c_str(), (unsigned long long)game::modelOf(e), c.x, c.y, c.z);
            }
            util::log("homes: nocoll: %zu objects with option 4, %zu without; only without: %d: %s", with4.size(), with0.size(), only, o.c_str());
        });
        return "looking";
    }
    if (sub == "findseat" || sub == "findwardrobe") {  // findseat|findwardrobe [R]: the house's own seats / wardrobes within R m (8), for testing
        const float r = arg.empty() ? 8.f : float(atof(arg.c_str()));
        const bool wardrobes = sub == "findwardrobe";
        jobs::post("findseat", [r, wardrobes] {
            const Vector3 me = game::coords(game::me());
            std::vector<Entity> found;
            std::string o;
            for (float dx = -r; dx <= r && found.size() < 8; dx += 0.3f)
                for (float dy = -r; dy <= r && found.size() < 8; dy += 0.3f) {
                    const build::Hit a = build::probe(game::vec(me.x + dx, me.y + dy, me.z + 1.5f), game::vec(me.x + dx, me.y + dy, me.z - 1.5f), 16, game::me());
                    if (!a.ok || !game::exists(a.e) || ourPiece(a.e) || !ENTITY::IS_ENTITY_AN_OBJECT(a.e) || !(wardrobes ? wardrobeKeys() : seatKeys()).count(game::modelOf(a.e))) continue;
                    bool dup = false;
                    for (const Entity& e : found) dup = dup || e == a.e;
                    if (dup) continue;
                    found.push_back(a.e);
                    const Vector3 c = game::coords(a.e);
                    o += util::fmt("%s %016llX at %.2f %.2f %.2f hd %.2f; ", build::houseName(game::modelOf(a.e)).c_str(), (unsigned long long)game::modelOf(a.e), c.x, c.y, c.z, game::heading(a.e));
                }
            util::log("homes: %s: %s", wardrobes ? "findwardrobe" : "findseat", o.empty() ? "none" : o.c_str());
        });
        return "looking";
    }
    if (sub == "facecam") {  // facecam: turn to the way the camera looks (tests: a test piece then lands in view)
        const Vector3 d = camDir();
        const float hd = std::atan2(-d.x, d.y);  // radians
        jobs::post("facecam", [hd] { ENTITY::SET_ENTITY_HEADING(game::me(), hd); });
        return util::fmt("facing %.0f, as the camera", hd);
    }
    if (sub == "face") {  // face X Y: turn to face that point
        float x = 0, y = 0;
        if (sscanf(arg.c_str(), "%f %f", &x, &y) != 2) return "face X Y [local]";
        const Vector3 me = game::coords(game::me());
        if (arg.find("local") != std::string::npos && homeYouAreIn() >= 0) {  // a point of the home's own layout, and the camera behind you
            const Home& h = g_homes[size_t(homeYouAreIn())];
            const Vector3 p = world(h, x, y, h.lz, turnSign(h));
            ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(p.x - me.x), p.y - me.y));
            jobs::post("look ahead", [] { WAIT(300); vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.25f); });
            return "facing it";
        }
        ENTITY::SET_ENTITY_HEADING(game::me(), std::atan2(-(x - me.x), y - me.y));
        if (arg.find("ahead") != std::string::npos) jobs::post("look ahead", [] { WAIT(300); vh::invoke<void>(0x19A22EB794602C16ull, 0.f, -0.25f); });  // the camera too
        return "facing it";
    }
    if (sub == "use") {  // use NAME: the nearest thing of that name within 3 m, as its key does it (tests)
        const Vector3 me = game::coords(game::me());
        const Spot* s = nullptr;
        for (const Spot& sp : g_spots)
            if (sp.label.compare(0, arg.size(), arg) == 0 && game::dist(me, sp.at) < 3.f && (!s || game::dist(me, sp.at) < game::dist(me, s->at))) s = &sp;
        if (!s) return "nothing of that name here";
        const Spot sp = *s;
        act(sp, false);
        return "using " + sp.label + " [" + sp.tap + "]";
    }
    if (sub == "stand") { jobs::post("stand", [] { standUp(); }); return "standing up"; }
    if (sub == "turn") {  // turn: the nearest flat piece in the home you're in turned round, as its hold action does it
        const int hi = homeYouAreIn();
        if (hi < 0) return "not in a home";
        int best = -1;
        float bd = 4.f;
        const Vector3 me = game::coords(game::me());
        for (size_t k = 0; k < g_pieces.size(); ++k)
            if (g_pieces[k].home == g_homes[size_t(hi)].id && !g_pieces[k].stored && hangable(g_pieces[k]) && game::dist(me, g_pieces[k].at) < bd)
                bd = game::dist(me, g_pieces[k].at), best = int(k);
        if (best < 0) return "no flat piece within 4 m";
        const float h0 = g_pieces[size_t(best)].heading;
        jobs::post("test turn", [best] { turnRound(g_pieces[size_t(best)]); });
        return util::fmt("turning %s (heading %.2f)", g_pieces[size_t(best)].label.c_str(), h0);
    }
    if (sub == "wallpos") {  // wallpos [M]: stand M m (0.9) from the nearest wall, facing it (testing the room check)
        const Ped me = game::me();
        const Vector3 p = game::coords(me);
        const bool flatOnly = arg.rfind("flat", 0) == 0;
        std::string a2 = flatOnly ? util::trim(arg.substr(4)) : arg;
        float best = 1e9f, bx = 0, by = 0;
        for (int k = 0; k < 24; ++k) {
            const float a = float(k) * 0.2617994f, dx = std::cos(a), dy = std::sin(a);
            Vector3 hit;
            if (rayHit(game::vec(p.x, p.y, p.z), game::vec(p.x + dx * 6.f, p.y + dy * 6.f, p.z), &hit)) {
                const float d = std::hypot(hit.x - p.x, hit.y - p.y);
                // "wallpos flat": only a flat solid wall, 1.2 m across and 50 cm up (hits within 3 cm of each other)
                bool flat = true;
                if (flatOnly)
                    for (const auto& o : {std::make_pair(-0.6f, 0.f), std::make_pair(0.6f, 0.f), std::make_pair(-0.6f, 0.5f), std::make_pair(0.6f, 0.5f)}) {
                        Vector3 h2;
                        const Vector3 f0 = game::vec(p.x - dy * o.first, p.y + dx * o.first, p.z + o.second);
                        if (!rayHit(f0, game::vec(f0.x + dx * 6.f, f0.y + dy * 6.f, f0.z), &h2) || std::fabs(std::hypot(h2.x - f0.x, h2.y - f0.y) - d) > 0.09f) flat = false;  // 0.6 m off a ray up to 7.5 degrees off square: 8 cm
                    }
                if (flat && d < best) best = d, bx = dx, by = dy;
            }
        }
        if (best > 6.f) return "no wall within 6 m";
        const float keep = a2.empty() ? 0.9f : float(atof(a2.c_str()));
        const Vector3 to = game::vec(p.x + bx * (best - keep), p.y + by * (best - keep), p.z - 0.95f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, to, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(me, std::atan2(-bx, by));
        return util::fmt("wall %.2f m away; now %.2f m from it at %.2f %.2f, facing it", best, keep, to.x, to.y);
    }
    if (sub == "fit") {  // the pieces of the home you're in: where, and whether they have room there
        const int hi = homeYouAreIn();
        if (hi < 0) return "not in a home";
        std::string out;
        for (const Piece& p : g_pieces)
            if (p.home == g_homes[size_t(hi)].id && !p.stored && game::exists(p.e)) {
                const Vector3 c = game::coords(p.e);
                const Box b = modelBox(p.key);
                std::string on;
                for (const Piece& u : g_pieces)
                    if (&u != &p && u.home == p.home && !u.stored && game::exists(u.e) && standsOn(p, u)) on = " on " + u.label;
                out += util::fmt("[%s at %.2f %.2f %.2f hd %.2f, %.2fx%.2fx%.2f m%s: %s] ", p.label.c_str(), c.x, c.y, c.z, game::heading(p.e),
                                 b.x1 - b.x0, b.y1 - b.y0, b.z1 - b.z0, on.c_str(),
                                 !on.empty() ? "room" : roomFor(p.key, c, game::heading(p.e), p.e) ? "room" : ("CUTS " + g_whyNoRoom).c_str());
            }
        return out.empty() ? "no pieces out" : out;
    }
    if (sub == "probe") {  // what the middle of the view rests on: is the house's own furniture an entity a script can reach?
        const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = camDir();
        std::string o;
        for (int flags : {-1, 16, 1}) {
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(cam, game::vec(cam.x + dir.x * 30.f, cam.y + dir.y * 30.f, cam.z + dir.z * 30.f), flags, game::me(), 7);
            alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {};
            const uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);
            Entity e; e.a = ent[0]; e.b = ent[1];
            const bool ex = game::exists(e);
            o += util::fmt("flags %d: st %u hit %d at %.2f %.2f %.2f ent %llX:%llX exists %d", flags, st, int(hit[0] & 0xFF), end[0], end[1], end[2],
                           (unsigned long long)ent[0], (unsigned long long)ent[1], ex ? 1 : 0);
            if (ex) {
                const Vector3 c = game::coords(e);
                o += util::fmt(" obj %d model %08X at %.2f %.2f %.2f mission %d", ENTITY::IS_ENTITY_AN_OBJECT(e) ? 1 : 0, uint32_t(ENTITY::GET_ENTITY_MODEL(e)),
                               c.x, c.y, c.z, ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) ? 1 : 0);
            }
            o += "; ";
        }
        return o;
    }
    if (sub == "camcheck") {  // camcheck: which camera is showing (the game's idle camera takes over after a while)
        const Vector3 f = CAM::GET_FINAL_RENDERED_CAM_COORD(), g = CAM::GET_GAMEPLAY_CAM_COORD(), gr = CAM::GET_GAMEPLAY_CAM_ROT(2), fr = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
        return util::fmt("idle %d cinematic %d gameplay %d; final %.1f %.1f %.1f rot %.2f %.2f; gameplay %.1f %.1f %.1f rot %.2f %.2f",
                         CAM::IS_CINEMATIC_IDLE_CAM_RENDERING() ? 1 : 0, CAM::IS_CINEMATIC_CAM_RENDERING() ? 1 : 0, CAM::IS_GAMEPLAY_CAM_RENDERING() ? 1 : 0,
                         f.x, f.y, f.z, fr.x, fr.z, g.x, g.y, g.z, gr.x, gr.z);
    }
    if (sub == "spots") {
        std::string o;
        const Vector3 me = game::coords(game::me());
        for (const Spot& sp : g_spots)
            o += util::fmt("%d %s [%s] %.1f m (%.2f %.2f %.2f); ", int(sp.kind), sp.label.c_str(), sp.tap.c_str(), game::dist(me, sp.at), sp.at.x, sp.at.y, sp.at.z);
        for (const auto& kv : g_safes) o += util::fmt("safe %s exists %d at %.2f %.2f %.2f; ", kv.first.c_str(), game::exists(kv.second) ? 1 : 0,
                                                     game::coords(kv.second).x, game::coords(kv.second).y, game::coords(kv.second).z);
        const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = camDir();
        o += util::fmt("cam %.1f %.1f %.1f dir %.2f %.2f %.2f; ", cam.x, cam.y, cam.z, dir.x, dir.y, dir.z);
        for (const Spot& sp : g_spots)
            if (sp.kind == Use::DoorIn)
                for (float t = 1.f; t < 45.f; t += 1.f) {
                    const Vector3 q = game::vec(cam.x + dir.x * t, cam.y + dir.y * t, cam.z + dir.z * t);
                    if (onFootprint(g_homes[size_t(sp.home)], q, 1.f)) { o += util::fmt("over the house at %.0f m; ", t); break; }
                }
        { int hi = 0; for (const Spot& sp : g_spots) if (sp.home >= 0) { hi = sp.home; break; }  // pets' spots have no home
          const Home& h0 = g_homes[size_t(hi)];
          for (const Room& r : h0.roomList) o += util::fmt("room %.1f %.1f %.1fx%.1f; ", r.x, r.y, r.w, r.d);
          o += util::fmt("origin %.1f %.1f %.1f turn %.2f lz %.1f; ", h0.origin.x, h0.origin.y, h0.origin.z, h0.turn, h0.lz); }
        return o + util::fmt("beds %zu", g_beds.size());
    }
    if (sub == "ipl") {  // ipl NAME [on|off]: whether the game has that piece of map in (tests; on/off asks for it or lets it go)
        const size_t sp = arg.find(' ');
        const std::string n = arg.substr(0, sp), w = sp == std::string::npos ? "" : arg.substr(sp + 1);
        if (w == "on") STREAMING::REQUEST_IPL_HASH(util::joaat(n.c_str()));
        if (w == "off") STREAMING::REMOVE_IPL(util::joaat(n.c_str()));
        return util::fmt("%s %08X: %s", n.c_str(), util::joaat(n.c_str()), mapOn(n.c_str()) ? "in" : "not in");
    }
    if (sub == "norooms") return g_labNoRooms = arg == "on", util::fmt("as if there were no rooms: %s", g_labNoRooms ? "on" : "off");
    if (sub == "roomsknown") {  // the homes whose rooms the game knows from here, and the others
        int n = 0;
        std::string s;
        for (const Home& h : g_homes) if (roomsAt(h)) ++n; else s += util::fmt("%s (%s, %.0f m); ", h.label.c_str(), h.design.c_str(), game::dist(game::coords(game::me()), h.origin));
        return util::fmt("%d of %d known. Not: %s", n, int(g_homes.size()), s.c_str());
    }
    if (sub == "boats") {  // what the game says about each berth, asked several ways
        std::string s;
        for (const Home& h : g_homes) {
            if (h.design != kBoatDesign) continue;
            for (int k = 0; k < 3; ++k) {
                Home t = h;
                setBerth(t, k);
                s += util::fmt("[%d %s: map %d, rooms' map %d, interior %d, %.0f m away] ", k, kBerths[k].district, mapOn(kBerths[k].map), mapOn((std::string(kBerths[k].map) + "_int").c_str()),
                               roomsAt(t), game::dist(game::coords(game::me()), t.origin));
            }
        }
        return s;
    }
    if (sub == "berth") {  // berth [K]: where the houseboat is (K: carried over to that berth)
        int kept = 0;
        for (size_t i = 0; i < g_homes.size(); ++i) {
            if (g_homes[i].design != kBoatDesign) continue;
            if (!build::g_goneLoaded) build::loadGone();
            if (arg == "gone") { build::Gone g; g.home = g_homes[i].id, g.key = 1, g.at = g_homes[i].origin; build::g_gone.push_back(g), build::saveGone(); }  // as if one of its own things had been moved
            else if (!arg.empty()) moveBoat(int(i), std::clamp(atoi(arg.c_str()), 0, 2));
            for (const build::Gone& g : build::g_gone) if (g.home == g_homes[i].id && game::dist(g.at, g_homes[i].origin) < 30.f) ++kept;
        }
        return util::fmt("the game's: %d, ours: %d, of its own things moved: %d", boatAt(), g_ini.geti("berth", 0), kept);
    }
    if (sub == "resafe") { const int i = homeYouAreIn(); if (i < 0) return "not in a home"; g_ini.set("safeat." + g_homes[size_t(i)].id, ""); saveIni(); game::deleteEntity(g_safes[g_homes[size_t(i)].id]); g_jobSpotsDone.clear(); return "safe moves"; }
    if (sub == "pay") {  // pay N: N into your pocket the game's way (works from $0), for putting cash back after tests
        const int64_t n = _atoi64(arg.c_str());
        jobs::post("pay", [n] { int64_t b = 0, a = 0; const wallet::Result r = wallet::credit(game::me(), n, &b, &a); util::log("homes: pay %lld: %s, %lld -> %lld", (long long)n, wallet::text(r), (long long)b, (long long)a); });
        return "paying";
    }
    if (sub == "lead") {  // lead jason|lucia: the game's character swap (Kerosene's Swap Character), for the tests as Lucia
        const bool toJason = arg == "jason";
        if (arg != "jason" && arg != "lucia") return "lead jason|lucia";
        if (game::lead() == (toJason ? 1 : 0)) return util::fmt("already %s", arg.c_str());
        jobs::post("swap lead", [toJason] {
            std::string why;
            const bool ok = game::switchLead(toJason, &why);
            util::log("homes: lead: %s %s%s", toJason ? "Jason" : "Lucia", ok ? "now" : "not swapped: ", ok ? "" : why.c_str());
        });
        return "swapping";
    }
    if (sub == "spend") {  // spend cash|bank N: the game's own removal, as purchases use it; spend charge N: the purchase path; spend refund N: the way money is paid in
        const auto sp = arg.find(' ');
        const std::string where = arg.substr(0, sp);
        const int64_t n = sp == std::string::npos ? 0 : _atoi64(arg.c_str() + sp + 1);
        jobs::post("spend", [where, n] {
            int64_t b[4] = {}, a[4] = {};
            wallet::balances(b);
            std::string how = "-";
            if (where == "refund") { refund(n); WAIT(1500); wallet::balances(a); util::log("homes: spend refund %lld: BuckMe %lld -> %lld", (long long)n, (long long)b[1], (long long)a[1]); return; }
            const wallet::Result r = where == "charge" ? (pay(n, &how) ? wallet::Result::Ok : wallet::Result::Refused)
                                     : wallet::debit(where == "bank" ? wallet::Bucket::Bank : wallet::Bucket::Wallet, n, nullptr, nullptr, true);
            WAIT(1500);
            wallet::balances(a);
            util::log("homes: spend %s %lld: %s (%s); cash %lld -> %lld, BuckMe %lld -> %lld", where.c_str(), (long long)n, wallet::text(r), how.c_str(), (long long)b[0],
                      (long long)a[0], (long long)b[1], (long long)a[1]);
        });
        return "spending";
    }
    if (sub == "drop") { jobs::post("drop", [] { util::log("homes: carrying %d", PED::IS_PED_CARRYING_SOMETHING(game::me(), 0)); dropTools(game::me()); }); return "dropping"; }
    if (sub == "repair") {  // "homes repair [job number]": the next job, or that one (tests)
        const int i = homeYouAreIn(); if (i < 0) return "not in a home";
        const int want = arg.empty() ? -1 : atoi(arg.c_str()) - 1;
        startRepair(i, want >= 0 ? want : nextTask(g_homes[size_t(i)], -1)); return "repairing";
    }
    if (sub == "partner") { jobs::post("partner", [] { partnerPed(true); }); return "partner"; }
    if (sub == "sleep") { sleepHere(); return "sleeping"; }
    if (sub == "sleepfor") { bool night = false; const int m = sleepMinutes(&night); return util::fmt("%02d:%02d, %s, %d minutes", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), sleepWord().c_str(), m); }
    if (sub == "vis") {  // research: why the lead you aren't playing stays hidden
        jobs::post("vis", [] {
            const Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(partnerHash());
            Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
            auto st = [&](const char* when) {
                util::log("homes vis %s: exists %d visible %d to-script %d alpha %d coll? pos %.1f %.1f %.1f", when, game::exists(p) ? 1 : 0,
                          ENTITY::IS_ENTITY_VISIBLE(p) ? 1 : 0, ENTITY::IS_ENTITY_VISIBLE_TO_SCRIPT(p) ? 1 : 0, ENTITY::GET_ENTITY_ALPHA(p),
                          game::coords(p).x, game::coords(p).y, game::coords(p).z);
            };
            st("start");
            ENTITY::RESET_ENTITY_ALPHA(p); ENTITY::SET_ENTITY_ALPHA(p, 255, FALSE); ENTITY::SET_ENTITY_VISIBLE(p, TRUE); WAIT(0); st("alpha+visible");
            for (int k = 0; k < 90; ++k) { ENTITY::SET_ENTITY_VISIBLE(p, TRUE); WAIT(0); }
            st("after 90 frames of visible");
            PERSCHAR::_FORCE_DESPAWN_PERSCHAR(pc); WAIT(500);
            p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc); st("despawned");
            p = PERSCHAR::_FORCE_SPAWN_PERSCHAR(pc);
            for (int k = 0; k < 60 && !game::exists(p); ++k) { WAIT(50); p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc); }
            st("respawned");
            ENTITY::SET_ENTITY_VISIBLE(p, TRUE); WAIT(0); st("respawned+visible");
            PERSCHAR::_RETASK_PERSISTENT_CHARACTER(pc); WAIT(200); ENTITY::SET_ENTITY_VISIBLE(p, TRUE); WAIT(0); st("retask+visible");
        });
        return "vis";
    }
    if (sub == "safein" || sub == "safeout") { const int i = homeYouAreIn(); if (i < 0) return "not in a home"; g_safeAmount = atoi(arg.c_str()); safeMove(i, sub == "safein"); return "safe"; }
    if (sub == "furn") {
        for (const Furn& f : g_furn) if (f.model == arg) { buyPiece(f); return "buying " + f.label; }
        return "no such furniture";
    }
    if (sub == "pickup") { pickUp(g_selPiece >= 0 ? g_selPiece : int(g_pieces.size()) - 1); return "picking up"; }
    if (sub == "putdown") { putDown(); return "putting down"; }
    if (sub == "carry") { g_ini.seti("carry_scenario", int(strtoul(arg.c_str(), nullptr, 16))); saveIni(); return "carry scenario " + arg; }
    if (sub == "probe") {
        const int i = homeYouAreIn() >= 0 ? homeYouAreIn() : nearestHome(game::coords(game::me()), false, nullptr);
        if (i < 0) return "no home";
        const float floorZ = game::coords(game::me()).z - 1.0f;
        std::string o;
        for (int sg : {1, -1}) {
            o += util::fmt(" sign %d:", sg);
            for (const Room& r : g_homes[size_t(i)].roomList) {
                const Vector3 c = world(g_homes[size_t(i)], r.x, r.y, 0.f, sg);
                float z = -999;
                const bool f = floorAt(c.x, c.y, floorZ + 1.4f, &z);
                o += f ? util::fmt(" %.2f", z - floorZ) : std::string(" -");
            }
        }
        return g_homes[size_t(i)].id + o;
    }
    if (sub == "law") {  // law | law N 0|1: what the game holds against you here; try one of its "ignore" switches (tests)
        const Ped me = game::me();
        if (arg == "guard") {  // a stranger 18 m ahead, no part of any mission, comes after you as a guard would
            const Vector3 at = game::offset(me, 0.f, 18.f, 0.f);
            jobs::post("homes guard", [at] {
                Ped e{};
                std::string why;
                if (!vspawn::ped(util::modelKey("a_m_y_aa_genpop_casual_mixed_mid_00"), at, game::heading(game::me()) + 3.14159265f, &e, &why))
                    return util::log("homes: guard didn't come (%s)", why.c_str());
                PED::SET_PED_FLEE_ATTRIBUTES(e, 0, FALSE);
                PED::SET_PED_COMBAT_ATTRIBUTES(e, 5, TRUE), PED::SET_PED_COMBAT_ATTRIBUTES(e, 46, TRUE);
                engine::ped::fight(toHandle(e), toHandle(game::me()));
                Entity ref = e;
                ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));  // the town's again: not a mission's
                util::log("homes: a guard comes after you (mission entity %d)", ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) ? 1 : 0);
            });
            return "guard coming";
        }
        if (arg == "peds") {  // who is around, nearest first: distance, model, relationship group, gun, fighting you
            std::vector<std::pair<float, std::string>> v;
            for (const Ped& p : game::nearbyPeds(90.f, 60)) {
                const engine::Handle h = toHandle(p);
                if (engine::ped::isPlayer(h) || !engine::ped::isHuman(h) || engine::ped::isDown(h)) continue;
                const float d = game::dist(game::coords(p), game::coords(me));
                v.push_back({d, util::fmt("%.0f:%08X/%08X%s%s", d, unsigned(ENTITY::GET_ENTITY_MODEL(p)), unsigned(vh::invoke<uint32_t>(0x9D26A0FB82422FB7ull, p)),
                                          engine::weapon::isGun(engine::weapon::held(h)) ? " gun" : "", engine::ped::inCombatWith(h, toHandle(me)) ? " FIGHTS" : "") +
                                util::fmt(" rel%u sus%.2f at %.1f %.1f", unsigned(PED::GET_RELATIONSHIP_BETWEEN_PEDS(p, me)), vh::invoke<float>(0x54EB353FB695866Dull, p), game::coords(p).x, game::coords(p).y)});
            }
            std::sort(v.begin(), v.end());
            std::string o = util::fmt("me %08X health %d; %d peds", unsigned(vh::invoke<uint32_t>(0x9D26A0FB82422FB7ull, me)), int(ENTITY::GET_ENTITY_HEALTH(me)), int(v.size()));
            for (size_t k = 0; k < v.size() && k < 14; ++k) o += "; " + v[k].second;
            return o;
        }
        if (arg.rfind("try ", 0) == 0) { g_guardTry = atoi(arg.c_str() + 4); return util::fmt("ways %d", g_guardTry); }  // (tests) see calmGuards
        if (arg == "staff") {
            std::string r = util::fmt("%zu work for you", g_staff.size());
            for (const Staff& g : g_staff)
                r += util::fmt("; %.0f m at %.1f %.1f%s", game::dist(game::coords(g.p), game::coords(me)), game::coords(g.p).x, game::coords(g.p).y,
                               g.after == Ped{} ? "" : engine::ped::isDown(toHandle(g.after)) ? " (beat them)" : " after your attacker");
            return r;
        }
        if (arg == "clear") {  // the guards within 150 m are gone, so that new ones come (tests)
            int n = 0;
            for (const Ped& p : game::nearbyPeds(150.f, 100)) {
                if (p == me || (ENTITY::GET_ENTITY_MODEL(p) != 0xF9324D33u && ENTITY::GET_ENTITY_MODEL(p) != 0x13C72376u)) continue;  // and the test attacker
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
                Ped ref = p;
                PED::DELETE_PED(reinterpret_cast<Any>(&ref)), ++n;
            }
            engine::entity::setHealth(toHandle(me), 200);
            return util::fmt("%d gone", n);
        }
        if (arg == "attack") {  // someone goes for you (tests)
            const Vector3 at = game::offset(me, 3.f, 12.f, 0.f);  // from nowhere, 12 m in front of you
            jobs::post("attacker", [at] {
                Ped a{};
                std::string why;
                const uint64_t key = util::modelKey("a_f_y_aa_hiphop_casual_mixed_mid_00");
                if (!game::loadModel(key, 6000) || !vspawn::ped(key, at, 0.f, &a, &why)) return util::log("homes: guards: no attacker could be made: %s", why.c_str());
                engine::ped::fight(toHandle(a), toHandle(game::me()));
                util::log("homes: guards: an attacker is here");
            });
            return "someone from nowhere comes for you";
        }
        if (arg.rfind("make", 0) == 0) {  // make N: N guards of the mansions' own model in front of you, as the game would have put them (tests)
            const int n = std::clamp(atoi(arg.c_str() + 4), 1, 4);
            const Vector3 at = game::offset(me, 0.f, 6.f, 0.f), side = game::offset(me, 2.f, 6.f, 0.f);
            const bool keep = arg.find("keep") != std::string::npos;  // or the game takes them away again after a while
            jobs::post("guards", [at, side, n, keep] {
                const uint64_t key = util::modelKey("s_m_x_aa_privatesecurityhigh_00");
                if (!game::loadModel(key, 6000)) return util::log("homes: guards: the model didn't load");
                for (int k = 0; k < n; ++k) {
                    Ped g{};
                    std::string why;
                    const Vector3 a{at.x + (side.x - at.x) * float(k), at.y + (side.y - at.y) * float(k), at.z};
                    if (!vspawn::ped(key, a, 0.f, &g, &why)) return util::log("homes: guards: none could be made: %s", why.c_str());
                    engine::ped::setSide(toHandle(g), 0xB85C6736u);
                    Ped ref = g;
                    if (!keep) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));  // the game's, not ours: that's who gets hired
                    util::log("homes: guards: made one");
                }
            });
            return "guards on their way";
        }
        if (arg.rfind("visit", 0) == 0) {  // visit [M]: M m (2.5) in front of the nearest security guard within 150 m (tests)
            float m = 2.5f, from = 0.f;  // visit M FROM: the nearest one at least FROM m away
            sscanf(arg.c_str() + 5, "%f %f", &m, &from);
            Ped best{};
            float bd = 1e9f;
            for (const Ped& p : game::nearbyPeds(150.f, 100)) {
                const float d = game::dist(game::coords(p), game::coords(me));
                if (!(p == me) && (isSecurity(p) || onStaff(p)) && !ENTITY::IS_ENTITY_DEAD(p) && d >= from && d < bd) bd = d, best = p;
            }
            if (bd > 1e8f) return "no guards around";
            const Vector3 g = game::coords(best), mine = game::coords(me);  // on your side of them: in front of them there may be no floor (it dropped Jason under the map)
            const float len = std::max(0.1f, std::hypot(mine.x - g.x, mine.y - g.y));
            const Vector3 at{g.x + (mine.x - g.x) / len * m, g.y + (mine.y - g.y) / len * m, g.z + 0.1f};
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, at, FALSE, FALSE, FALSE, -1.0f);
            return util::fmt("beside the one %.0f m off", bd);
        }
        if (arg.rfind("rel ", 0) == 0) {  // rel N GROUP(hex): how that group and yours feel about each other, 0 companion .. 5 hate (tests)
            int n = 0; unsigned g = 0;
            if (sscanf(arg.c_str() + 4, "%d %x", &n, &g) != 2) return "rel N GROUP";
            const Hash mine = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me);
            PED::SET_RELATIONSHIP_BETWEEN_GROUPS(n, Hash(g), mine), PED::SET_RELATIONSHIP_BETWEEN_GROUPS(n, mine, Hash(g));
            return util::fmt("%08X and %08X: %d", g, unsigned(mine), n);
        }
        if (arg.rfind("alert ", 0) == 0) {  // alert N GROUP(hex): _SET_GUARD_ALERTNESS on everyone of that group within 90 m (tests)
            int n = 0, k = 0; unsigned g = 0;
            if (sscanf(arg.c_str() + 6, "%d %x", &n, &g) != 2) return "alert N GROUP";
            for (const Ped& p : game::nearbyPeds(90.f, 60))
                if (unsigned(PED::GET_PED_RELATIONSHIP_GROUP_HASH(p)) == g) vh::invoke<void>(0xEFD72B9234D304F3ull, p, n), ++k;
            return util::fmt("alertness %d for %d", n, k);
        }
        if (arg.rfind("stars", 0) == 0) {  // stars N [index]: the wanted level raised to N, as a restricted area does (by your ped, or by player index)
            const int n = arg.size() > 6 ? std::clamp(atoi(arg.c_str() + 6), 0, 5) : 1;
            if (n == 0) {  // none at all
                vh::invoke<void>(0x6D738559B1B46693ull, game::player());
                PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
                jobs::post("homes: clearing the search", [] { policeForget(); });
                return util::fmt("cleared; wanted %d now", wantedLevel());
            }
            if (arg.find("index") != std::string::npos) vh::invoke<void>(0x88C97E5E37D82C5Full, game::player(), n);  // VI_RAISE_PLAYER_WANTED_LEVEL
            else vh::invoke<void>(0x88C97E5E37D82C5Full, me, n);
            const std::string place = yourPlace(game::coords(me));
            const double ago = util::now() - g_crimeAt;
            return util::fmt("asked for %d; wanted %d now; at your place: %s; last crime %s", n, wantedLevel(),
                             place.empty() ? "no" : place.c_str(), ago > 1e8 ? "none" : util::fmt("%.0f s ago", ago).c_str());
        }
        static const struct { uint64_t hash; const char* name; } kIgnore[] = {
            {0x3C5C1656AED113D2ull, "law ignore"}, {0xE34DDDDEB5DCE9F9ull, "ambient law ignore"}, {0x8A9EF83DB9739893ull, "force law ignore"},
            {0x3DB4761858FD0535ull, "all law ignore"}, {0x7B8DBF7F6AEE79EDull, "suppress reactions"}, {0xC1633965659D7DBAull, "peds ignore crimes"},
            {0x3CDC5451252F7504ull, "police ignore"}, {0x76DA47ADCB9CF589ull, "everyone ignore"}};
        std::string o;
        if (!arg.empty()) {
            const int n = atoi(arg.c_str());
            const bool on = arg.size() > 2 && arg.back() == '1';
            if (n < 0 || n >= int(sizeof kIgnore / sizeof kIgnore[0])) return "no such switch";
            vh::invoke<void>(kIgnore[n].hash, me, on ? 1 : 0);
            o = util::fmt("%s %s; ", kIgnore[n].name, on ? "on" : "off");
        }
        o += "trespassing";
        for (int k = 0; k < 4; ++k) o += util::fmt(" %d", vh::invoke<BOOL>(0xC5A271146D698CDFull, me, k) ? 1 : 0);
        return o + util::fmt("; threatened %d; wanted %d; health %d", vh::invoke<BOOL>(0x6B0928717A6B6325ull, me) ? 1 : 0, wantedLevel(), int(ENTITY::GET_ENTITY_HEALTH(me)));
    }
    if (sub == "people") {  // people: everybody within 25 m by the game's own list, and who a line finds there
        const int i = homeYouAreIn();
        std::string o;
        for (const auto& v : doors::poolPeds())
            if (game::dist(v.at, game::coords(game::me())) < 25.f) o += util::fmt("[%016llX at %.1f %.1f %.1f] ", (unsigned long long)v.model, v.at.x, v.at.y, v.at.z);
        if (i >= 0)
            for (const Ped& p : peopleByPool(g_homes[size_t(i)]))
                o += util::fmt("{inside: %016llX dead %d visible %d pop %u script %08X} ", (unsigned long long)game::modelOf(p), ENTITY::IS_ENTITY_DEAD(p) ? 1 : 0, ENTITY::IS_ENTITY_VISIBLE(p) ? 1 : 0,
                               unsigned(ENTITY::GET_ENTITY_POPULATION_TYPE(p)), uint32_t(ENTITY::GET_ENTITY_SCRIPT(p)));
        return o.empty() ? "nobody" : o;
    }
    if (sub == "who") {  // who: everyone in the rooms here, by every way of asking for the closest person (dead ones too?)
        const int i = homeYouAreIn();
        if (i < 0) return "not in a home";
        const Home& h = g_homes[size_t(i)];
        const int s = turnSign(h);
        std::string o;
        std::vector<Ped> seen;
        for (const Room& r : h.roomList)
            for (float x = r.x - r.w / 2 + 0.4f; x < r.x + r.w / 2; x += 0.8f)
                for (float y = r.y - r.d / 2 + 0.4f; y < r.y + r.d / 2; y += 0.8f)
                    for (int f = 0; f < 8; ++f) {
                        Ped p;
                        if (!PED::GET_CLOSEST_PED(world(h, x, y, h.lz + 0.5f, s), 1.0f, TRUE, TRUE, reinterpret_cast<Any>(&p), f & 1, f >> 1 & 1, f >> 2 & 1, FALSE) || !game::exists(p)) continue;
                        bool had = false;
                        for (const Ped& q : seen) had |= q == p;
                        if (had) continue;
                        seen.push_back(p);
                        const Vector3 c = game::coords(p);
                        o += util::fmt("[flags %d%s dead %d visible %d pop %u script %08X model %016llX at %.1f %.1f %.1f] ", f, p == game::me() ? " YOU" : "", ENTITY::IS_ENTITY_DEAD(p) ? 1 : 0, ENTITY::IS_ENTITY_VISIBLE(p) ? 1 : 0,
                                       unsigned(ENTITY::GET_ENTITY_POPULATION_TYPE(p)), uint32_t(ENTITY::GET_ENTITY_SCRIPT(p)), (unsigned long long)game::modelOf(p), c.x, c.y, c.z);
                    }
        return o.empty() ? "nobody" : o;
    }
    if (sub == "local") {  // where you stand in the nearest home's own layout, and the walls round you (N of the layout first, anticlockwise)
        const Vector3 me = game::coords(game::me());
        const int i = homeYouAreIn() >= 0 ? homeYouAreIn() : nearestHome(me, false, nullptr);
        if (i < 0) return "no home";
        const Home& h = g_homes[size_t(i)];
        const int s = turnSign(h);
        const float a = -h.turn * float(s), c = std::cos(a), sn = std::sin(a), dx = me.x - h.origin.x, dy = me.y - h.origin.y;
        std::string o = util::fmt("%s: x %.2f y %.2f z %.2f heading %.2f sign %d walls", h.id.c_str(), dx * c - dy * sn, dx * sn + dy * c, me.z - 1.f - h.origin.z,
                                  game::heading(game::me()) - layoutHeading(h, 0.f, s), s);
        for (int k = 0; k < 8; ++k) {
            const float w = layoutHeading(h, float(k) * 0.7853982f, s), ux = -std::sin(w), uy = std::cos(w);
            Vector3 hit;
            o += rayHit(game::vec(me.x, me.y, me.z + 0.5f), game::vec(me.x + ux * 12.f, me.y + uy * 12.f, me.z + 0.5f), &hit) ? util::fmt(" %.1f", std::hypot(hit.x - me.x, hit.y - me.y)) : std::string(" -");
        }
        return o;
    }
    if (sub == "builtin") {  // builtin [clear | bed|seat X Y UP DEGREES STANDX STANDY NAME]: this layout's built-in beds and benches, tried out (built-in.txt keeps them)
        const int i = homeYouAreIn();
        if (i < 0) return "not in a home";
        const Home& h = g_homes[size_t(i)];
        const auto a = util::split(arg, ' ');
        if (arg == "clear") builtIns().clear();
        else if (a.size() >= 7) {
            BuiltIn b;
            b.design = layoutName(h), b.bed = a[0] == "bed", b.name = b.bed ? "Bed" : "Bench";
            b.x = float(atof(a[1].c_str())), b.y = float(atof(a[2].c_str())), b.up = float(atof(a[3].c_str())), b.hd = float(atof(a[4].c_str())) * 0.0174533f, b.sx = float(atof(a[5].c_str())), b.sy = float(atof(a[6].c_str()));
            if (a.size() > 7) b.name = arg.substr(arg.find(a[7], arg.find(a[6]) + a[6].size()));
            builtIns().push_back(b);
        }
        g_bedsAt = 0;
        std::string o = layoutName(h) + ":";
        for (const BuiltIn& b : builtIns())
            if (builtInHere(b, h)) o += util::fmt(" %s %.2f %.2f %.2f %.0f %.2f %.2f %s;", b.bed ? "bed" : "seat", b.x, b.y, b.up, b.hd / 0.0174533f, b.sx, b.sy, b.name.c_str());
        return o;
    }
    if (sub == "to") {  // to X Y [Z]: stand at that point of the nearest home's own layout (tests)
        float x = 0, y = 0, z = 1e9f;
        if (sscanf(arg.c_str(), "%f %f %f", &x, &y, &z) < 2) return "to X Y [Z]";
        const int i = homeYouAreIn() >= 0 ? homeYouAreIn() : nearestHome(game::coords(game::me()), false, nullptr);
        if (i < 0) return "no home";
        const Home& h = g_homes[size_t(i)];
        Vector3 p = world(h, x, y, z > 1e8f ? h.lz + 0.05f : z, turnSign(h));
        float f = 0;
        if (z > 1e8f && floorAt(p.x, p.y, p.z + 1.2f, &f)) p.z = f + 0.02f;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(p.x, p.y, p.z + 1.0f), FALSE, FALSE, FALSE, -1.0f);
        return util::fmt("at %.1f %.1f %.1f", p.x, p.y, p.z);
    }
    if (sub == "map") {  // map [STEP] [MARGIN]: the nearest home's layout seen from above, as its walls stand in the game (tests). + ours, . not ours,
                         // o something on the floor, | and _ a wall to the right of or below the cell, blank no floor; * the living point, @ you
        float step = 0.3f, margin = 1.2f;
        sscanf(arg.c_str(), "%f %f", &step, &margin);
        const int i = homeYouAreIn() >= 0 ? homeYouAreIn() : nearestHome(game::coords(game::me()), false, nullptr);
        if (i < 0) return "no home";
        jobs::post("homes map", [i, margin, step = std::max(0.15f, step)] {
            const Home& h = g_homes[size_t(i)];
            const int s = turnSign(h);
            const Vector3 me = game::coords(game::me());
            const float base = h.origin.z + h.lz;
            float x0 = h.lx, x1 = h.lx, y0 = h.ly, y1 = h.ly;
            for (const Room& r : h.roomList) x0 = std::min(x0, r.x - r.w / 2), x1 = std::max(x1, r.x + r.w / 2), y0 = std::min(y0, r.y - r.d / 2), y1 = std::max(y1, r.y + r.d / 2);
            x0 -= margin, x1 += margin, y0 -= margin, y1 += margin;
            util::log("homes map %s: x %.1f to %.1f across, y from %.1f down, step %.2f, floor %.2f", h.id.c_str(), x0, x1, y1, step, base);
            for (float y = y1; y >= y0; y -= step) {
                std::string row;
                for (float x = x0; x <= x1; x += step) {
                    const Vector3 p = world(h, x, y, h.lz, s), rt = world(h, x + step, y, h.lz, s), dn = world(h, x, y - step, h.lz, s);
                    float f = 0;
                    Vector3 hit;
                    const bool fl = floorAt(p.x, p.y, base + 1.7f, &f);
                    auto wall = [&](const Vector3& q) {  // at chest height and above the furniture: a wall, not a window or a cupboard
                        return rayHit(game::vec(p.x, p.y, base + 1.1f), game::vec(q.x, q.y, base + 1.1f), &hit) && rayHit(game::vec(p.x, p.y, base + 1.8f), game::vec(q.x, q.y, base + 1.8f), &hit);
                    };
                    char c = !fl ? ' ' : f > base + 0.3f ? 'o' : insideHome(h, game::vec(p.x, p.y, base + 1.f)) ? '+' : '.';
                    if (wall(rt)) c = '|';
                    else if (wall(dn)) c = '_';
                    if (std::fabs(x - h.lx) <= step / 2 && std::fabs(y - h.ly) <= step / 2) c = '*';
                    if (std::hypot(p.x - me.x, p.y - me.y) < step * 0.6f) c = '@';
                    row += c;
                }
                util::log("homes map %5.1f %s", y, row.c_str());
                WAIT(0);
            }
            util::log("homes map done");
        });
        return "mapping";
    }
    if (sub == "where") {
        const int i = homeYouAreIn();
        const Vector3 me = game::coords(game::me());
        float d = 0;
        const int n = nearestHome(me, false, &d);
        return util::fmt("in %s; nearest %s at %.1f m; interior here %d", i < 0 ? "-" : g_homes[size_t(i)].label.c_str(), n < 0 ? "-" : g_homes[size_t(n)].id.c_str(), d,
                         INTERIOR::GET_INTERIOR_AT_COORDS(me));
    }
    return util::fmt("%zu homes (sub: enter|leave|buy|fixer|sell|repair|partner|sleep|furn|pickup|putdown|carry|where)", g_homes.size());
}

bool charge(int64_t price, std::string* how) { return pay(price, how); }
// A fresh start (v1.22, economy.cpp): everything but KEEP out of your pocket and out of BuckMe (which makes up what your pocket is
// short of KEEP, and has $1 at least: see pay()). TOOK is told each part as soon as it's out, so it's
// written down before the next one. False: one of them couldn't be read or didn't let go of it. Worker fiber.
bool takeAllBut(int64_t keep, const std::function<void(int64_t)>& took, std::string* why) {
    const bool game = wallet::debitSupported();
    int64_t pocket = 0;
    for (int k = 0; k < 2; ++k) {
        wallet::Result r = wallet::Result::NotReady;
        bool done = false;
        for (int go = 0; go < 4 && !done; ++go) {  // the game's answer right after another payment can be "not ready"
            if (go) WAIT(700);
            int64_t cash = 0, bal[4] = {};
            r = k == 0 ? wallet::read(&cash) : wallet::balances(bal);
            if (r != wallet::Result::Ok) continue;
            const wallet::Bucket from = k ? wallet::Bucket::Bank : wallet::Bucket::Wallet;
            const int64_t has = k ? bal[1] : cash, stays = k ? std::max<int64_t>(1, keep - std::min(keep, pocket)) : keep;
            int64_t part = has - stays;
            if (k && go > 1) part -= std::max<int64_t>(200, part / 100);  // the balance can count a little that can't be taken (wallet.cpp): nearly all of it, then
            if (k == 0) pocket = cash;
            if (part <= 0) { done = true; break; }
            r = game ? wallet::debit(from, part) : wallet::set(has - part, nullptr, nullptr, from);
            if (taken(r, game, part)) took(part), done = true;
        }
        if (!done) { *why = std::string(k ? "BuckMe: " : "cash: ") + wallet::text(r); return false; }
    }
    return true;
}
// The phone apps' Buy, answered at once (2026-12-19): the purchase itself runs a moment later, and its "not enough money"
// went only to the game's feed, which doesn't show with the phone out: the app said "Buying..." and nothing happened. The
// same test as pay(); "" when it can be paid, or when the money can't be read (pay() decides then).
std::string cantAfford(int64_t price) {
    if (price <= 0) return "";
    int64_t cash = 0, bal[4] = {};
    if (wallet::read(&cash) != wallet::Result::Ok) cash = 0;
    const bool game = wallet::debitSupported();
    if (game ? cash >= price : cash - price >= 1) return "";
    if (wallet::balances(bal) != wallet::Result::Ok) return "";
    if (game ? bal[1] >= price : bal[1] - price >= 1) return "";
    const int64_t both = std::max<int64_t>(0, game ? cash : cash - 1) + std::max<int64_t>(0, bal[1] - 1) + (economy::freshOn() ? 0 : biz::held());  // BuckMe keeps $1
    if (both >= price) return "";
    std::string no = util::fmt("Not enough money: %s cash, %s in BuckMe", money(cash).c_str(), money(bal[1]).c_str());
    if (!economy::freshOn() && bank::linked()) {  // pay() takes the rest from the bank account
        if (bank::balance() < 0 || both + bank::balance() >= price) return "";
        no += util::fmt(", %s in the bank", money(bank::balance()).c_str());
    }
    if (biz::held() > 0 && !economy::freshOn()) no += util::fmt(", %s in savings", money(biz::held()).c_str());
    return no;
}
Ped partnerAround(float within) {
    const Ped p = partnerPed(false);
    if (!game::exists(p) || p == game::me() || !ENTITY::IS_ENTITY_VISIBLE(p) || ENTITY::IS_ENTITY_DEAD(p)) return Ped{};
    return game::dist(game::coords(p), game::coords(game::me())) < within ? p : Ped{};
}
std::string partnerLabel() { return partnerName(); }
bool anyHome() {  // one of your own that you can walk into: not one that's let out
    for (const Home& h : g_homes) if (yours(h) && !rented(h)) return true;
    return false;
}
bool seated() { return game::exists(g_seatedEnt); }  // needs.cpp: putting your feet up
bool fixersOn() { return g_fixers; }  // the phone's "Fixer-Uppers" button
void refundBank(int64_t amount) { refund(amount); }
int64_t toBuckMe(int64_t amount) { return intoBuckMe(amount); }
std::string payBack(int64_t amount) { return refund(amount); }  // the same, and says where it went ("to BuckMe")
std::string moneyText(int64_t v) { return money(v); }
bool payFor(int64_t price, std::string* how) { return pay(price, how); }  // for clothes.cpp
// For pets.cpp (2026-12-20)
std::string homeHereId() { const int i = homeYouAreIn(); return i >= 0 ? g_homes[size_t(i)].id : std::string(); }
bool isYours(const std::string& id) { return g_ini.geti("own." + id, 0) == 1; }
bool stillAt(const std::string& id) {  // inside, or out on its own patio or pool side
    const int i = homeIndex(id);
    if (i < 0) return false;
    const Vector3 me = game::coords(game::me());
    return insideHome(g_homes[size_t(i)], me) || onFootprint(g_homes[size_t(i)], me, 6.f);
}
bool insideOf(const std::string& id, const Vector3& p) {
    const int i = homeIndex(id);
    return i >= 0 && insideHome(g_homes[size_t(i)], p);
}
std::string petHomes() {  // the app's list of homes a pet can move to
    std::string s = "[";
    for (const Home& h : g_homes)
        if (yours(h) && !rented(h) && !h.motel) s += (s.size() > 1 ? "," : "") + ("[" + phone::js(h.id) + "," + phone::js(h.label) + "]");
    return s + "]";
}
std::string firstOwnedHome() {
    for (const Home& h : g_homes) if (owned(h) && !rented(h)) return h.id;
    return "";
}
bool petPlace(const std::string& id, Vector3* at) {  // where you come in: the pet walks about near it
    for (Home& h : g_homes) if (h.id == id && owned(h)) { *at = inside(h, resolveSign(h)); return true; }
    return false;
}
// For party.cpp: places on the floor of the home you're in, round where you come in, for people to stand and dance. Each has the
// floor under it, nothing within arm's reach, a clear line from the door, and room between it, the others and you.
std::vector<Vector3> partySpots(int most) {
    std::vector<Vector3> out;
    const int i = homeYouAreIn();
    if (i < 0) return out;
    Home& h = g_homes[size_t(i)];
    const Vector3 door = inside(h, resolveSign(h)), me = game::coords(game::me());
    const float floorZ = h.origin.z + h.lz;
    for (float r = 1.6f; r < 5.3f && int(out.size()) < most; r += 0.6f) {
        for (int k = 0; k < 12 && int(out.size()) < most; ++k) {
            const float a = float(k * 5 % 12) * 0.5236f + r;  // round and round, not one after the other: they'd all be on one side
            Vector3 p = game::vec(door.x + std::cos(a) * r, door.y + std::sin(a) * r, floorZ + 0.05f);
            if (!insideHome(h, p)) continue;
            float z = 0;
            if (!floorAt(p.x, p.y, floorZ + 1.4f, &z) || std::fabs(z - floorZ) > 0.3f) continue;
            p.z = z;
            bool ok = std::hypot(p.x - me.x, p.y - me.y) > 1.1f;
            for (const Vector3& q : out) ok = ok && std::hypot(p.x - q.x, p.y - q.y) > 1.3f;
            Vector3 hit{};
            for (const float up : {0.4f, 1.0f, 1.6f}) {
                const Vector3 c = game::vec(p.x, p.y, z + up);
                if (up != 1.6f) ok = ok && !anyHit(game::vec(door.x, door.y, floorZ + up), c, &hit);
                for (int d = 0; ok && d < 8; ++d) ok = !anyHit(c, game::vec(c.x + std::cos(d * 0.7854f) * 0.5f, c.y + std::sin(d * 0.7854f) * 0.5f, c.z), &hit);
            }
            if (ok) out.push_back(p);
        }
        WAIT(0);  // a ring a frame
    }
    return out;
}
void refundTo(int64_t amount) { refund(amount); }
// For livein.cpp: what the home you're in has for someone who lives there: beds, seats and kitchen things (yours and the house's
// own, found with lines down through the rooms) and places on the floor, each with a clear spot of floor beside it to stand.
Ped gamePartner() { return partnerPed(false); }
bool gamePartnerHere() {
    const Ped p = partnerPed(false);
    return game::exists(p) && !(p == game::me()) && ENTITY::IS_ENTITY_VISIBLE(p) && game::dist(game::coords(p), game::coords(game::me())) < 60.f;
}
std::vector<livein::Spot> liveSpots(const std::string& id) {
    using livein::Kind;
    std::vector<livein::Spot> out;
    const int i = homeYouAreIn();
    if (i < 0 || g_homes[size_t(i)].id != id) return out;
    const Home h = g_homes[size_t(i)];
    const float base = h.origin.z + h.lz;
    const int s = turnSign(h);
    // a clear place on the floor beside (x, y), starting `r` out; the side nearest the way in is as good as any
    auto beside = [&](const Vector3& c, float r, Vector3* at) {
        for (float d = r; d < r + 1.3f; d += 0.3f)
            for (int k = 0; k < 12; ++k) {
                const float a = float(k * 5 % 12) * 0.5236f;
                Vector3 p = game::vec(c.x + std::cos(a) * d, c.y + std::sin(a) * d, c.z);
                float z = 0;
                if (!insideHome(h, game::vec(p.x, p.y, base + 0.1f)) || !floorAt(p.x, p.y, c.z + 1.2f, &z) || std::fabs(z - c.z) > 0.35f) continue;
                Vector3 hit{};
                bool ok = true;
                for (const float up : {0.4f, 1.1f})
                    for (int q = 0; ok && q < 6; ++q) ok = !anyHit(game::vec(p.x, p.y, z + up), game::vec(p.x + std::cos(q * 1.0472f) * 0.35f, p.y + std::sin(q * 1.0472f) * 0.35f, z + up), &hit);
                if (!ok) continue;
                *at = game::vec(p.x, p.y, z);
                return true;
            }
        return false;
    };
    // the bed standing at `at`: itself, and the top of its mattress past what lies on it (a tray and a laptop in Mansion 3)
    auto mattress = [&](const Vector3& at, uint64_t key, Entity* e, float* top) {
        for (int k = 0; k < 9; ++k) {
            const float x = at.x + (k ? std::cos(k * 0.7854f) * 0.6f : 0.f), y = at.y + (k ? std::sin(k * 0.7854f) * 0.6f : 0.f);
            const build::Hit hit = build::probe(game::vec(x, y, at.z + 1.8f), game::vec(x, y, at.z - 0.3f), 17, game::me());
            if (!hit.ok || !game::exists(hit.e) || game::modelOf(hit.e) != key) continue;
            *e = hit.e, *top = hit.at.z;
            return true;
        }
        return false;
    };
    std::vector<Entity> seen;
    auto add = [&](const Entity& e, uint64_t key, float floorZ) {
        for (const Entity& o : seen) if (o == e) return;
        seen.push_back(e);
        const std::string life = lifeKind(key);
        const bool bed = bedKeys().count(key) != 0, seat = !bed && seatKeys().count(key) != 0, kitchen = life == "fridge" || life == "stove" || life == "sink";
        if (!bed && !seat && !kitchen) return;
        livein::Spot sp;
        sp.on = e;
        const Vector3 at = game::coords(e);
        const Box b = modelBox(key);
        const float reach = b.ok ? std::max(b.x1 - b.x0, b.y1 - b.y0) / 2 + 0.35f : 1.0f;
        if (!beside(game::vec(at.x, at.y, floorZ), kitchen ? 0.6f : std::min(1.6f, reach), &sp.stand)) return;
        if (bed) {  // on the mattress; the pose lies with its head behind it, and a bed's head end is ahead of it (2026-12-24)
            Entity same{};
            const bool plain = mattressKeys().count(key) != 0;  // a mattress: no bed under it to count from, and it may lean on a wall
            if (plain && !ENTITY::IS_ENTITY_UPRIGHT(e, 20.f)) return;
            float top = at.z + (plain && b.ok ? b.z1 : 0.55f);
            Vector3 mid = at;  // its middle: some beds have their origin at the head end (Mansion 3)
            if (b.ok) {
                const float hd = game::heading(e), mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2;
                mid.x += mx * std::cos(hd) - my * std::sin(hd), mid.y += mx * std::sin(hd) + my * std::cos(hd);
            }
            mattress(mid, key, &same, &top);
            const bool across = plain && b.ok && b.x1 - b.x0 > b.y1 - b.y0;  // a mattress lying the long way along x
            sp.kind = Kind::Bed, sp.at = game::vec(mid.x, mid.y, top), sp.heading = game::heading(e) + 3.14159f + (across ? 1.5708f : 0.f), sp.name = "bed";
        }
        else if (seat) {
            sp.kind = Kind::Seat, sp.name = "seat";
            // On a sofa they sit at one end: there's room for you beside them, and for them beside you.
            livein::Spot two = sp;
            if (seatPose(e, key, at, game::heading(e), sp.stand, &two.at, &two.heading, -1)) {
                two.sofa = sp.sofa = true;
                two.mid = two.at;
                out.push_back(two);
                if (!seatPose(e, key, at, game::heading(e), sp.stand, &sp.at, &sp.heading, 1)) return;
                sp.mid = out.back().mid = game::vec((two.at.x + sp.at.x) / 2, (two.at.y + sp.at.y) / 2, (two.at.z + sp.at.z) / 2);
            } else if (!seatPose(e, key, at, game::heading(e), sp.stand, &sp.at, &sp.heading)) return;
        } else sp.kind = Kind::Kitchen, sp.name = life, sp.at = sp.stand, sp.heading = std::atan2(-(at.x - sp.stand.x), at.y - sp.stand.y);
        out.push_back(sp);
    };
    for (const BuiltIn& b : builtIns()) {  // part of the building: no object to be on
        if (!builtInHere(b, h)) continue;
        livein::Spot sp;
        sp.kind = b.bed ? Kind::Bed : Kind::Seat, sp.name = b.bed ? "bed" : "seat";
        sp.at = builtInAt(b, h), sp.stand = builtInStand(b, h), sp.heading = layoutHeading(h, b.hd, s) + (b.bed ? 3.14159f : 0.f);
        out.push_back(sp);
    }
    for (const Piece& p : g_pieces)
        if (p.home == h.id && game::exists(p.e)) { float z = 0; const Vector3 c = game::coords(p.e); add(p.e, p.key, floorAt(c.x, c.y, c.z + 0.5f, &z) ? z : c.z); }
    int lines = 0;
    for (const Room& r : h.roomList)
        for (float x = r.x - r.w / 2 + 0.3f; x < r.x + r.w / 2; x += 0.55f)
            for (float y = r.y - r.d / 2 + 0.3f; y < r.y + r.d / 2 && lines < 2400; y += 0.55f) {
                const Vector3 a = world(h, x, y, h.lz + 1.9f, s);
                const build::Hit hit = build::probe(a, game::vec(a.x, a.y, base - 0.2f), 17, game::me());
                if (++lines % 40 == 0) WAIT(0);
                if (hit.ok && game::exists(hit.e) && ENTITY::IS_ENTITY_AN_OBJECT(hit.e) && ENTITY::IS_ENTITY_VISIBLE(hit.e)) add(hit.e, game::modelOf(hit.e), base);
            }
    // The beds upstairs or down: the lines above only cover the floor you come in on.
    for (const auto& o : doors::poolObjects()) {
        if (!bedKeys().count(o.model) || !insideHome(h, game::vec(o.at.x, o.at.y, o.at.z + 0.3f))) continue;
        Entity it{};
        float top = 0, fz = o.at.z, z = 0;  // fz: the floor round it (its own origin can be at any height)
        if (!mattress(o.at, o.model, &it, &top)) continue;
        for (int q = 0; q < 12; ++q)
            if (floorAt(o.at.x + std::cos(q * 0.5236f) * 1.6f, o.at.y + std::sin(q * 0.5236f) * 1.6f, o.at.z + 0.9f, &z) && z > o.at.z - 1.6f && z < fz) fz = z;
        const size_t had = out.size();
        add(it, o.model, fz);
        util::log("homes: a bed at %.1f %.1f %.1f, the floor at %.1f, its top at %.2f: %s", o.at.x, o.at.y, o.at.z, fz, top, out.size() > had ? "a place to sleep" : "no room beside it, or known already");
    }
    if (homeYouAreIn() != i) return {};
    // No bed in the house (House 2, Kelly County: a football fan's, 2026-12-24): they sleep on the sofa, along it.
    if (std::none_of(out.begin(), out.end(), [](const livein::Spot& x) { return x.kind == Kind::Bed; }))
        for (const livein::Spot& x : out)
            if (x.sofa) {
                livein::Spot sp = x;
                sp.kind = Kind::Bed, sp.sofa = false, sp.name = "sofa, for the night";
                sp.at = game::vec(x.mid.x + std::sin(x.heading) * 0.12f, x.mid.y - std::cos(x.heading) * 0.12f, x.mid.z);
                sp.heading = x.heading - 1.5708f;
                out.push_back(sp);
                break;
            }
    for (const Vector3& p : partySpots(5)) {
        livein::Spot sp;
        const Vector3 door = inside(h, s);
        sp.at = sp.stand = p, sp.heading = std::atan2(-(door.x - p.x), door.y - p.y), sp.name = "floor";
        out.push_back(sp);
    }
    int n[4] = {};
    for (const livein::Spot& sp : out) ++n[int(sp.kind)];
    util::log("homes: places to live at %s: %d beds, %d seats, %d in the kitchen, %d on the floor (%d lines)", h.id.c_str(), n[0], n[1], n[2], n[3], lines);
    return out;
}

// Phone (2026-12-15): the Real Estate and Furniture apps, and what the photo studio needs.
int phoneRealEstate() { return g_phoneRE; }
int phoneFurniture() { return g_shop; }
int count() { if (!g_loaded) load(); return int(g_homes.size()); }
int mine() { if (!g_loaded) load(); return int(std::count_if(g_homes.begin(), g_homes.end(), [](const Home& h) { return yours(h); })); }
bool ownedNear(const Vector3& p, float r) {  // doors.cpp: a home of yours within r m
    for (const Home& h : g_homes) if (yours(h) && game::dist(p, h.origin) < r) return true;
    return false;
}
// doors.cpp: a door on the lot of a home you own (its footprint, 2 m round it)
bool doorIsYours(const Vector3& p) {
    for (const Home& h : g_homes)
        if (yours(h) && game::dist(p, h.origin) < 80.f && onFootprint(h, p, h.motel ? 0.6f : 2.0f)) return true;  // a motel: not the neighbour's door
    return false;
}
// A gate on the ground of a home of yours (v1.22, issue #9): within 35 m of the house, and no other home we know is nearer.
float fromHouse(const Home& h, const Vector3& p) {
    const int s = turnSign(h);
    const float a = -h.turn * float(s), c = std::cos(a), sn = std::sin(a);
    const float dx = p.x - h.origin.x, dy = p.y - h.origin.y, x = dx * c - dy * sn, y = dx * sn + dy * c;
    float best = 1e9f;
    for (const Room& r : h.roomList)
        best = std::min(best, std::hypot(std::max(0.f, std::fabs(x - r.x) - r.w / 2), std::max(0.f, std::fabs(y - r.y) - r.d / 2)));
    return best;
}
bool gateIsYours(const Vector3& p) {
    float mine = 35.f, other = 1e9f;
    bool any = false;
    for (const Home& h : g_homes) {
        if (h.motel || game::dist(p, h.origin) > 110.f) continue;
        const float d = fromHouse(h, p);
        if (owned(h)) { if (d < mine) mine = d, any = true; }
        else other = std::min(other, d);
    }
    return any && mine <= other;
}
bool ownsHome(const std::string& id) {
    if (!g_loaded) load();
    for (const Home& h : g_homes) if (h.id == id) return owned(h);
    return false;
}
bool ownsAny() {
    if (!g_loaded) load();
    for (const Home& h : g_homes) if (owned(h)) return true;
    return false;
}
std::string homeLabel(const std::string& id) {
    if (!g_loaded) load();
    for (const Home& h : g_homes) if (h.id == id) return h.label;
    return id;
}
std::string idOf(int i) { return i >= 0 && i < int(g_homes.size()) ? g_homes[size_t(i)].id : std::string(); }
// A drone's view: up and back from the front of the layout, looking down at its middle.
bool photoView(int i, Vector3* stand, Vector3* cam, Vector3* look) {
    if (i < 0 || i >= int(g_homes.size())) return false;
    Home& h = g_homes[size_t(i)];
    const int s = resolveSign(h);
    float hd;
    doorOf(h, stand, &hd);
    (void)s;
    // The roof: rays straight down on a grid around the home; what's 2.5 to 25 m above its floor is the building (and
    // trees). Its middle is what the drone looks at; it comes from the front door's side, a little to one side.
    const Vector3 o = h.origin;
    float sx = 0, sy = 0, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    int hits = 0;
    for (int gx = -6; gx <= 6; ++gx)
        for (int gy = -6; gy <= 6; ++gy) {
            const float x = o.x + gx * 3.f, y = o.y + gy * 3.f;
            Vector3 p;
            if (!rayHit(game::vec(x, y, o.z + 50.f), game::vec(x, y, o.z - 10.f), &p)) continue;
            if (p.z < o.z + 2.5f || p.z > o.z + 25.f) continue;
            ++hits, sx += p.x, sy += p.y;
            x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
        }
    Vector3 c = o;
    float extent = 14.f;
    if (hits >= 6) c = game::vec(sx / hits, sy / hits, o.z), extent = std::max(10.f, std::max(x1 - x0, y1 - y0));
    // The front (2026-12-15): from outside the door, up a little, looking at the door and the building behind it, as a
    // listing photo would. The way out is from the building's middle through the door (else the door's own heading).
    const Vector3 d = *stand;
    float dx = d.x - c.x, dy = d.y - c.y;
    const float l = std::hypot(dx, dy);
    if (l < 1.5f) dx = -std::sin(hd), dy = std::cos(hd); else dx /= l, dy /= l;
    const float dist = std::max(13.f, std::min(26.f, extent * 0.9f));
    *look = game::vec(d.x * 0.65f + c.x * 0.35f, d.y * 0.65f + c.y * 0.35f, d.z + 2.5f);
    // Turned a little to one side; when a wall, a tree or another building stands between, the next angle round.
    static const float kAngles[] = {0.3f, -0.3f, 0.f, 0.65f, -0.65f, 1.0f, -1.0f, 1.35f, -1.35f};
    int tried = 0;
    bool clear = false;
    for (float a : kAngles) {
        ++tried;
        const float rx = dx * std::cos(a) - dy * std::sin(a), ry = dx * std::sin(a) + dy * std::cos(a);
        *cam = game::vec(d.x + rx * dist, d.y + ry * dist, d.z + dist * 0.3f + 2.f);
        const int sh = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(*cam, *look, 511, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, sh, hit, end, normal, ent, FALSE) != 2) continue;
        if (!(hit[0] & 0xFF) || game::dist(game::vec(end[0], end[1], end[2]), *look) < 5.f) { clear = true; break; }
    }
    if (!clear) {  // boxed in (an apartment over a street, a yard of trees): the drone's view from above after all
        const float a = 0.55f, rx = dx * std::cos(a) - dy * std::sin(a), ry = dx * std::sin(a) + dy * std::cos(a);
        const float away = std::max(18.f, extent * 1.3f);
        *look = game::vec(c.x, c.y, o.z + 2.0f);
        *cam = game::vec(c.x + rx * away, c.y + ry * away, o.z + away * 0.7f + 2.f);
    }
    util::log("homes: photo of %s: %d roof hits, %.0f m across, %s (angle %d)", h.id.c_str(), hits, extent, clear ? "from the front" : "from above", tried);
    return true;
}
int furnCount() { if (!g_loaded) load(); return int(g_furn.size()); }
int64_t rentTotal() {
    if (!g_loaded) load();
    int64_t t = 0;
    for (const Home& h : g_homes) t += rented(h) ? rentOf(h) : 0;
    return t;
}
int rentedCount() {
    int n = 0;
    for (const Home& h : g_homes) n += rented(h) ? 1 : 0;
    return n;
}
void districts(std::vector<std::string>* out) {
    if (!g_loaded) load();
    for (const Home& h : g_homes) if (std::find(out->begin(), out->end(), h.district) == out->end()) out->push_back(h.district);
}
// One midnight for your homes (v1.19, businesses.cpp payday): bills for the ones you keep, rent and tenants for the ones you let.
void day(int64_t* rent, int64_t* bills, std::vector<std::string>* news) {
    if (!g_loaded) load();
    bool changed = false;
    for (Home& h : g_homes) {
        if (!owned(h)) continue;
        if (!rented(h)) { *bills += billsOf(h); continue; }
        if (const int empty = emptyDays(h); empty > 0 && economy::tenantsOn()) {
            g_ini.seti("empty." + h.id, empty - 1), changed = true;
            if (empty == 1) news->push_back("Tenants, " + h.label + "\nWe've moved in, thank you! The rent starts tomorrow.\n" + "New tenants have moved into " + h.label + ". Rent comes in from tomorrow");
            continue;
        }
        const int64_t r = rentOf(h);
        if (!economy::tenantsOn()) { *rent += r; continue; }
        const int ask = askOf(h);
        if (g_ini.geti("late." + h.id, 0) == 1) {  // yesterday's rent comes with today's
            g_ini.set("late." + h.id, ""), changed = true;
            *rent += 2 * r;
            continue;
        }
        const int roll = economy::chance(1000), leave = ask == 0 ? 5 : ask == 1 ? 20 : 80;
        if (roll < leave) {
            const int days = ask == 0 ? 1 : ask == 1 ? 2 : 4;
            *rent += r;
            g_ini.seti("empty." + h.id, days), changed = true;
            news->push_back("Tenants, " + h.label + "\nWe've moved out. The keys are under the mat.\n" + util::fmt("Your tenants left %s. It stands empty for %d day%s until new ones move in", h.label.c_str(), days, days == 1 ? "" : "s"));
            util::log("homes: the tenants left %s, empty for %d days (asking %d)", h.id.c_str(), days, ask);
        } else if (roll < leave + 40) {
            g_ini.seti("late." + h.id, 1), changed = true;
            news->push_back("Tenants, " + h.label + "\nSorry, we're short today. You'll get double tomorrow, promise.\n" + "Your tenants at " + h.label + " are late with the rent. They'll pay double tomorrow");
        } else if (roll < leave + 70) {
            const int64_t cost = r / 2 / 10 * 10;
            *rent += r, *bills += cost;
            news->push_back("Tenants, " + h.label + "\nSomething broke here! We had it fixed, the bill is " + money(cost) + ".\n" + "Something broke at " + h.label + ". The repair is " + money(cost));
        } else *rent += r;
    }
    if (changed) saveIni();
}
std::string furnModel(int i) { return i >= 0 && i < int(g_furn.size()) ? g_furn[size_t(i)].model : std::string(); }

// Phone apps on the game's phone (phone-kit, 2026-12-15): the catalogue and what a page asks for.
std::string phoneJson() {
    if (!g_loaded) load();
    std::string s = "\"homes\":[";
    for (size_t i = 0, n = 0; i < g_homes.size(); ++i) {
        const Home& h = g_homes[i];
        if (h.motel || (h.mission && !owned(h))) continue;
        s += util::fmt("%s{\"id\":%s,\"name\":%s,\"kind\":%s,\"area\":%s,\"region\":%s,\"rooms\":%d,\"m2\":%.0f,\"price\":%lld,\"fixer\":%lld,\"owned\":%s,\"repair\":%d,\"sells\":%lld,"
                       "\"rent\":%lld,\"rented\":%s,\"story\":%s,\"gas\":%s,\"bare\":%s,\"map\":%s,\"down\":%lld,\"daily\":%lld,\"bills\":%lld,\"owes\":%lld,\"ask\":%d,\"asks\":[%lld,%lld,%lld],\"empty\":%d,\"extra\":%lld}",
                       n++ ? "," : "", phone::js(h.id).c_str(), phone::js(h.label).c_str(), phone::js(h.kind).c_str(), phone::js(h.district).c_str(),
                       phone::js(h.region).c_str(), h.rooms, h.area, (long long)priceOf(h), (long long)(economy::justFlipped(h.id) ? 0 : fixerPriceOf(h)), owned(h) ? "true" : "false",
                       owned(h) ? condition(h) : 100, (long long)(owned(h) ? sellsFor(h) : 0), (long long)rentOf(h), rented(h) ? "true" : "false",
                       h.mission ? "true" : "false", h.gas ? "true" : "false", bareInside(h) ? "true" : "false", g_ini.geti("map." + h.id, 0) == 1 ? "true" : "false",
                       (long long)economy::downPayment(priceOf(h)), (long long)economy::loanDaily("home", priceOf(h)), (long long)billsOf(h), (long long)economy::owes("home", h.id), askOf(h),
                       (long long)rentAt(h, 0), (long long)rentAt(h, 1), (long long)rentAt(h, 2), rented(h) ? emptyDays(h) : 0, (long long)furnishedExtra(h));
    }
    s += "],\"motels\":[";
    int m = 0;
    for (const Home& h : g_homes)
        if (h.motel)
            s += util::fmt("%s{\"id\":%s,\"name\":%s,\"area\":%s,\"region\":%s,\"m2\":%.0f,\"night\":%lld,\"week\":%lld,\"till\":%s,\"map\":%s}", m++ ? "," : "", phone::js(h.id).c_str(), phone::js(h.label).c_str(),
                           phone::js(h.district).c_str(), phone::js(h.region).c_str(), h.area, (long long)stayPrice(h, 1), (long long)stayPrice(h, 7), staying(h) ? phone::js(stayText(h)).c_str() : "null",
                           g_ini.geti("map." + h.id, 0) == 1 ? "true" : "false");
    s += util::fmt("],\"wake\":%d,\"saleMap\":%s", wakeHour(), g_showForSale ? "true" : "false");  // (the furniture has a file of its own: furniture.json)
    const int in = homeYouAreIn();
    s += util::fmt(",\"inHome\":%s", in >= 0 && owned(g_homes[size_t(in)]) ? phone::js(g_homes[size_t(in)].label).c_str() : "null");
    s += util::fmt(",\"partyAt\":%s,\"partyEnding\":%s", phone::js(party::hereId()).c_str(), phone::js(party::endingId()).c_str());
    s += util::fmt(",\"liveAt\":%s,\"liveName\":%s,\"liveNow\":%s", phone::js(livein::home()).c_str(), phone::js(livein::name()).c_str(), phone::js(livein::line()).c_str());
    s += ",\"storage\":[";  // what waits in storage, in the home you're in
    int n = 0;
    if (in >= 0 && owned(g_homes[size_t(in)]))
        for (const Piece& p : g_pieces)
            if (p.stored && p.home == g_homes[size_t(in)].id)
                s += util::fmt("%s{\"name\":%s,\"model\":%s,\"house\":%s}", n++ ? "," : "", phone::js(p.label).c_str(), phone::js(p.model).c_str(), p.house ? "true" : "false");
    s += "]";
    return s;
}
// Any other phone request takes back a Start Rearranging still waiting for the phone to go away (phone.cpp).
void dropRearrangeWait() {
    if (build::g_want && !build::g_on) util::log("rearrange: dropped, the phone was used for something else");
    if (!build::g_on) build::g_want = false, build::g_wantAt = 0, build::g_shopFirst.clear();
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    if (act == "salemap") {  // (v1.18, issue #9) every home for sale on the map, or none
        g_showForSale = !g_showForSale, g_ini.seti("show_for_sale", g_showForSale ? 1 : 0), saveIni(), updateBlips();
        return g_showForSale ? "Homes for sale are on the map" : "Homes for sale are off the map";
    }
    if (act == "needs") {  // (v1.20) food, sleep, hygiene and fun, or not (needs.cpp)
        needs::set(!needs::on());
        return needs::on() ? "Needs are on" : "Needs are off";
    }
    if (act == "alarm") {  // (v1.22) the hour a night's sleep ends: 5 to 12, one on with each press
        const int next = wakeHour() >= 12 ? 5 : wakeHour() + 1;
        g_ini.seti("wake_hour", next), saveIni();
        return util::fmt("You'll sleep till %02d:00", next);
    }
    if (act == "fixers") {  // (v1.19) offer homes that need repairs for 40% less, or not
        g_fixers = !g_fixers, g_ini.seti("fixer_uppers", g_fixers ? 1 : 0), saveIni();
        return g_fixers ? "Homes are offered as fixer-uppers too" : "No more fixer-uppers on offer";
    }
    if (act == "rearrange") {
        const int in = homeYouAreIn();
        if (in < 0 || !owned(g_homes[size_t(in)])) return "Go inside one of your homes first";
        build::g_want = true, build::g_wantAt = util::now();
        return "Put the phone away to start rearranging";
    }
    if (act == "seefurn") {  // (v1.21) See It in the Room: Rearrange opens with that piece at the crosshair, to buy or to leave
        const int in = homeYouAreIn();
        if (in < 0 || !owned(g_homes[size_t(in)])) return "Go inside one of your homes first";
        build::g_shopFirst = id;
        build::g_want = true, build::g_wantAt = util::now();
        return "Put the phone away to see it in the room";
    }
    if (act == "furn") {
        for (const Furn& f : g_furn)
            if (f.model == id) { const std::string no = cantAfford(f.price); if (!no.empty()) return no; buyPiece(f); return "Buying " + f.label; }
        return "No such piece";
    }
    int i = -1;
    for (size_t k = 0; k < g_homes.size(); ++k)
        if (g_homes[k].id == id) i = int(k);
    if (i < 0) return "No such home";
    const Home& h = g_homes[size_t(i)];
    if (h.motel && act == "more") {
        if (!staying(h)) return "Check in at the room's door first";
        const std::string no = cantAfford(stayPrice(h, 1));
        if (!no.empty()) return no;
        checkIn(i, 1);
        return "One more night at " + h.label;
    }
    if (h.motel && act == "checkout") {
        if (!staying(h)) return "You aren't staying there";
        if (homeYouAreIn() == i) return "Step outside first";
        endStay(i);
        return "Checked out of " + h.label;
    }
    if (h.motel && act != "go" && act != "map") return "Motel rooms are only rented";
    if (act == "buy" || act == "fixer") {
        const std::string no = owned(h) || h.mission ? std::string() : cantAfford(act == "fixer" ? fixerPriceOf(h) : priceOf(h));
        if (!no.empty()) return no;
    }
    if (act == "buy") { buy(i, false); return "Buying " + h.label; }
    if (act == "loan") {
        const std::string no = owned(h) ? "You own it already" : h.mission ? notSold(h) : economy::cantBorrow(priceOf(h));
        if (!no.empty()) return no;
        buy(i, false, true);
        return "Buying " + h.label + " with a loan";
    }
    if (act == "fixer") { buy(i, true); return "Buying " + h.label + " as a fixer-upper"; }
    if (act == "look" || act == "enter") {
        if (PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) > 0) return "Lose the police first";
        enter(i, false);
        return "Going inside " + h.label;
    }
    if (act == "party") {
        if (!owned(h)) return "That's not yours";
        if (rented(h)) return "Tenants live there";
        if (h.mission) return "Not at " + h.label;
        if (condition(h) < 100) return "Finish the repairs first";
        return party::start(h.id, h.label);
    }
    if (act == "livein") {  // (v1.21) the one you aren't playing moves in
        if (!owned(h)) return "That's not yours";
        if (rented(h)) return "Tenants live there";
        if (h.mission) return "Not at " + h.label;
        if (condition(h) < 100) return "Finish the repairs first";
        return livein::moveIn(h.id, h.label);
    }
    if (act == "liveout") return livein::moveOut();
    if (act == "meetup") return livein::meet(h.label);
    if (act == "partyend") return party::hereId() == h.id ? party::stop() : std::string("There's no party on");  // (its own word: pressed twice, it must not start another)
    if (act == "go") {
        boatNow(i);
        if (h.design == kBoatDesign && noRooms(i)) return notThere(i);  // (its door is on its deck: into the water)
        leave(i);
        return "Going to " + h.label;
    }
    if (act == "map") {  // (v1.18, issue #9) this one on the map, or off it
        const bool on = g_ini.geti("map." + h.id, 0) != 1;
        g_ini.seti("map." + h.id, on ? 1 : 0), saveIni(), updateBlips();
        return on ? labels::shown(h.label) : h.label + " is off the map";
    }
    if (act == "sell") { sell(i); return "Selling " + h.label; }
    if (act == "rent" || act == "unrent") {
        if (!owned(h)) return "It isn't yours";
        if (act == "unrent") {
            if (!rented(h)) return "Nobody rents it";
            for (const char* k : {"rent.", "late."}) g_ini.set(std::string(k) + h.id, "");  // (empty. stays: renting it out again isn't a way round the wait)
            saveIni(), updateBlips();
            util::log("homes: %s isn't rented out any more", h.label.c_str());
            return "Your tenants move out of " + h.label;
        }
        if (h.mission) return h.gas ? "Not this one: it's full of poison gas" : "Not this one: a story mission takes place there";
        if (homeYouAreIn() == i) return "Step outside first";
        if (party::hereId() == h.id) return "There's a party on there";
        if (condition(h) < 100) return "Finish the repairs first";
        livein::forget(h.id);
        g_ini.seti("rent." + h.id, 1), saveIni(), updateBlips();
        util::log("homes: %s rented out for %lld a day", h.label.c_str(), (long long)rentOf(h));
        return "Rented out: " + money(rentOf(h)) + " a day, paid at midnight";
    }
    if (act.size() == 4 && act.compare(0, 3, "ask") == 0 && act[3] >= '0' && act[3] <= '2') {  // what rent to ask: 0 low, 1 normal, 2 high
        if (!owned(h)) return "It isn't yours";
        g_ini.seti("ask." + h.id, act[3] - '0'), saveIni();
        util::log("homes: asking %lld a day for %s", (long long)rentOf(h), h.id.c_str());
        return "Rent: " + money(rentOf(h)) + " a day";
    }
    return "Unknown request";
}

}  // namespace homes
