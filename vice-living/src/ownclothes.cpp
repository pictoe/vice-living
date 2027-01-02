// Vice Living - your own clothes (v1.21, 2026-12-23): new pieces of clothing that are items of their own, so nothing in the
// game is replaced. A recipe (ViceLiving\clothes\*.txt) says which of the game's garments to copy, in which colours, with
// which pictures on it; here the copy is added to the game's own lists while it runs. No game file is changed: without the
// mod they're simply not there.
//
// How the game keeps clothes (build 1.0.2.1, character-creator\newmodel\clothing-items.md):
//  * items: a row per item (its parent item gives the model, the colours' id, the prints it wears). The game has a function
//    that adds a row, for passers-by's clothes; it copies what it's given and holds the lock. Ours go in through it.
//  * colours: a hash table read without a lock, filled once while the game starts. Ours go into free places of it, the
//    entry first and the byte that makes it count last.
//  * prints: a list sorted by id. Ours is a longer copy of it, put in its place with one write.
// Pictures are the packs' own PNG files: ViceLivingPictures.dll (pictures\) gives them to the game while it starts.
#include "worlds.h"
#include "config.h"
#include "addons.h"
#include "kerosene.h"

#include "ownclothes.h"
#include "salon.h"
#include "fitting.h"
#include "parts.h"
#include "story.h"
#include "../pictures/picturekey.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <set>
#include <utility>

namespace clothes { void ownListChanged(); }

namespace own {
namespace {
constexpr uint64_t kItems = 0x0AB566C0, kColours = 0x08D47538, kPrints = 0x08F02DD8, kReserve = 0x026A9E0, kAdd = 0x3E4A090;
constexpr uint8_t kReserveSig[] = {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCB, 0x48, 0x8D, 0x0D};
constexpr uint8_t kAddSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68};
constexpr uint32_t kPrintTag = 0xD9F1087B;  // an item's tag that lists its prints
constexpr uint32_t kOwnColoursPrint = 0x9EC9F9F7;  // a print of the game's whose layer is drawn in the picture's own colours, over the whole garment

#pragma pack(push, 1)
struct List { uint32_t n, room; uint64_t at; };
struct Tag { uint32_t name, zero, n, room; uint64_t at; };                 // 0x18
struct Row { uint32_t item, parent, x8; int32_t packs; uint64_t packsAt; uint32_t cat, tint[2], colours; uint32_t x28, x2c; uint64_t tags; uint16_t tagN, tagRoom; uint32_t x3c, x40, x44; uint64_t x48, x50; };
struct Colour { uint32_t kind, rgb; uint8_t layer, zone; uint16_t x; };    // 12
struct Garment { uint32_t type, flags, fabric[8], a2[8], a3[8]; List f, c, i, t; };  // 0xA8, the fourth colour table's
struct Fabric { uint32_t type, parent; List f, c, i, t; uint32_t x48, x4c; };        // 0x50, the second's
#pragma pack(pop)
static_assert(sizeof(Row) == 0x58 && sizeof(Colour) == 12 && sizeof(Garment) == 0xA8 && sizeof(Fabric) == 0x50 && sizeof(Tag) == 0x18, "the game's layouts");

struct Paint { uint32_t kind; uint8_t layer, zone; uint32_t rgb; bool none; };
struct Picture { std::vector<uint64_t> keys;  float x = 0, y = 0, w = 1, h = 1; bool placed = false; };
struct FabricRecipe { std::string pack, key; uint32_t id = 0, copy = 0; std::vector<Paint> paints; };
struct Recipe {
    std::string pack, key, name, group, desc;
    char who = 0;
    int price = 0;
    uint32_t id = 0, copy = 0;
    std::vector<Paint> paints;
    std::vector<std::pair<int, std::string>> fabrics;  // zone, a fabric's id or one of our own by name
    std::vector<Picture> pictures;
    uint32_t like = 0;            // the print whose settings the pictures take (0: kOwnColoursPrint)
    float x = 0, y = 0, w = 1, h = 1;  // where on the garment's layout the pictures lie
    bool in = false;
};
std::vector<Recipe> g_recipes;
std::vector<FabricRecipe> g_fabrics;
// Street clothes (v1.22): the game's own pieces that only its people wear. No store has them and the game's wardrobe can't
// hold them, so they're kept the way the packs' pieces are. ViceLiving\clothes-street.txt: kind|item|name|M or F|price|a
// sold piece of the same kind[|the clothing pack it's in, when that's not the usual one].
struct Street { uint32_t id = 0, like = 0, pack = 0; char who = 0; int price = 0; std::string name, group; bool in = false; };
std::vector<Street> g_street;
struct Kept { char who; std::string name; };
std::map<uint32_t, Kept> g_kept;  // every piece Vice Living keeps itself, a pack's or a street one
bool g_loaded = false, g_ready = false, g_faulted = false;
std::string g_why;
uint64_t g_base = 0;

// Memory the game keeps pointing at: never given back, a reload of this mod included.
uint8_t* keep(size_t n) {
    static uint8_t* at = nullptr;
    static size_t left = 0;
    n = (n + 15) & ~size_t(15);
    if (n > left) {
        const size_t room = std::max<size_t>(n, 1 << 20);
        at = static_cast<uint8_t*>(VirtualAlloc(nullptr, room, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        left = at ? room : 0;
        if (!at) return nullptr;
    }
    uint8_t* p = at;
    at += n, left -= n;
    return p;
}
template <class T> T& ref(uint64_t p) { return *reinterpret_cast<T*>(p); }

uint32_t kindOf(const std::string& w) {
    return w == "base" ? 0xF574261Bu : w == "pattern" ? 0x587B7F6Du : w == "sheen" ? 0xEC2767CAu : w == "stitching" ? 0x1C85BDF6u : uint32_t(strtoul(w.c_str(), nullptr, 16));
}
std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> v;
    for (const std::string& w : util::split(s, ' ')) if (!util::trim(w).empty()) v.push_back(util::trim(w));
    return v;
}
uint32_t idOf(const std::string& what, const std::string& key) {
    const uint32_t h = util::joaat((what + key).c_str());
    return h ? h : 1;
}
bool paint(const std::string& value, std::vector<Paint>* out) {  // KIND LAYER ZONE RRGGBB|none, * for "any"
    const std::vector<std::string> w = words(value);
    if (w.size() != 4) return false;
    auto num = [](const std::string& s) { return uint8_t(s == "*" ? 255 : atoi(s.c_str())); };
    const uint32_t c = uint32_t(strtoul(w[3].c_str(), nullptr, 16));
    out->push_back({kindOf(w[0]), num(w[1]), num(w[2]), 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF), w[3] == "none"});
    return out->back().kind != 0;
}

void tell(const std::string& pack, const std::string& what, const std::string& wrong) {  // the log, and an add-on's page on the phone
    if (pack.rfind("addons/", 0) == 0) addon::bad(pack.substr(7), "", 0, (what.rfind(pack.substr(7) + "\\", 0) == 0 ? what.substr(pack.size() - 6) : what) + ": " + wrong);
    else util::log("own clothes: %s: %s", what.c_str(), wrong.c_str());
}
void readPack(const std::wstring& path, const std::string& pack, const std::string& file) {
    Recipe r;
    FabricRecipe f;
    int mode = 0, line = 0;  // 0 nothing yet, 1 a piece, 2 a fabric
    auto done = [&] {
        if (mode == 1) {
            if (!r.copy || r.name.empty() || !r.who) tell(pack, file, util::fmt("[%s] needs name, for and copy: left out", r.key.c_str()));
            else if (std::any_of(g_recipes.begin(), g_recipes.end(), [&](const Recipe& o) { return o.id == r.id; })) tell(pack, file, util::fmt("a second [%s]: left out", r.key.c_str()));
            else g_recipes.push_back(r);
        } else if (mode == 2 && f.copy) g_fabrics.push_back(f);
        mode = 0;
    };
    for (const std::string& raw : util::readLines(path)) {
        ++line;
        std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#' || l[0] == ';') continue;
        if (l[0] == '[') {
            done();
            std::string key = util::trim(l.substr(1, l.find(']') == std::string::npos ? std::string::npos : l.find(']') - 1));
            if (key.rfind("fabric ", 0) == 0) f = FabricRecipe(), f.pack = pack, f.key = util::trim(key.substr(7)), f.id = idOf("viceliving_fabric_", pack + "/" + f.key), mode = 2;
            else r = Recipe(), r.pack = pack, r.key = key, r.id = idOf("viceliving_clothes_", pack + "/" + key), mode = 1;
            continue;
        }
        const size_t e = l.find('=');
        if (e == std::string::npos || !mode) { tell(pack, file, util::fmt("line %d isn't a setting", line)); continue; }
        const std::string k = util::trim(l.substr(0, e)), v = util::trim(l.substr(e + 1));
        bool ok = true;
        if (k == "copy") (mode == 1 ? r.copy : f.copy) = uint32_t(strtoul(v.c_str(), nullptr, 16));
        else if (k == "colour" || k == "color") ok = paint(v, mode == 1 ? &r.paints : &f.paints);
        else if (mode == 2) ok = false;
        else if (k == "name") r.name = addon::clean(v, 60);
        else if (k == "about") r.desc = addon::clean(v, 300);
        else if (k == "group") r.group = v;
        else if (k == "price") r.price = std::max(0, atoi(v.c_str()));
        else if (k == "for") r.who = v.empty() ? 0 : v[0] == 'j' || v[0] == 'J' || v[0] == 'm' || v[0] == 'M' ? 'M' : 'F';
        else if (k == "fabric") { const std::vector<std::string> w = words(v); ok = w.size() == 2 && atoi(w[0].c_str()) >= 0 && atoi(w[0].c_str()) < 8; if (ok) r.fabrics.emplace_back(atoi(w[0].c_str()), w[1]); }
        else if (k == "like") r.like = uint32_t(strtoul(v.c_str(), nullptr, 16));
        else if (k == "place") ok = sscanf(v.c_str(), "%f %f %f %f", &r.x, &r.y, &r.w, &r.h) == 4 && r.w > 0.001f && r.h > 0.001f;
        else if (k == "picture") {  // NAMES [@ x y w h]
            Picture p;
            const size_t at = v.find('@');
            for (const std::string& w : words(at == std::string::npos ? v : v.substr(0, at))) {
                vlpic::Ref q;
                ok = ok && vlpic::parse(pack, w, p.keys.size(), &q);
                p.keys.push_back(q.key);
            }
            if (at != std::string::npos) p.placed = sscanf(v.c_str() + at + 1, "%f %f %f %f", &p.x, &p.y, &p.w, &p.h) == 4 && p.w > 0.001f && p.h > 0.001f, ok = ok && p.placed;
            ok = ok && !p.keys.empty() && p.keys.size() <= 5;
            if (ok) r.pictures.push_back(p);
        } else ok = false;
        if (!ok) tell(pack, file, util::fmt("line %d: \"%s\" isn't understood", line, addon::clean(l, 60).c_str()));
    }
    done();
}
void load() {
    g_loaded = true;
    g_recipes.clear(), g_fabrics.clear(), g_street.clear(), g_kept.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"clothes-street.txt")) {
        const std::vector<std::string> f = util::split(util::trim(raw), '|');
        if (f.size() < 6 || raw[0] == '#') continue;
        Street s;
        s.group = f[0], s.id = uint32_t(strtoul(f[1].c_str(), nullptr, 16)), s.name = f[2], s.who = f[3].empty() ? 0 : f[3][0], s.price = atoi(f[4].c_str());
        s.like = uint32_t(strtoul(f[5].c_str(), nullptr, 16)), s.pack = f.size() > 6 ? uint32_t(strtoul(f[6].c_str(), nullptr, 16)) : 0;
        if (s.id && (s.who == 'M' || s.who == 'F') && s.price > 0 && g_kept.emplace(s.id, Kept{s.who, s.name}).second) g_street.push_back(s);
    }
    const std::wstring dir = util::dataDir() + L"clothes\\";
    auto inside = [](const std::wstring& what, bool folders) {
        std::vector<std::wstring> v;
        WIN32_FIND_DATAW d{};
        HANDLE h = FindFirstFileW(what.c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) return v;
        do if (((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == folders && d.cFileName[0] != L'.') v.push_back(d.cFileName); while (FindNextFileW(h, &d));
        FindClose(h);
        std::sort(v.begin(), v.end());
        return v;
    };
    const std::vector<std::wstring> packs = inside(dir + L"*", true);  // a folder is a pack: its .txt files and PNG pictures
    for (const std::wstring& p : packs)
        for (const std::wstring& f : inside(dir + p + L"\\*.txt", false)) readPack(dir + p + L"\\" + f, util::toUtf8(p), util::toUtf8(p + L"\\" + f));
    // An add-on's clothes folder is a pack too (v1.26), called "addons/<Name>": ViceLivingPictures.dll names it the same way
    std::map<std::string, std::wstring> where;
    size_t more = 0;
    for (const addon::Folder& a : addon::on()) {
        const size_t had = g_recipes.size();
        const std::string pack = "addons/" + a.name;
        where[pack] = a.dir + L"clothes\\";
        for (const std::wstring& f : inside(where[pack] + L"*.txt", false)) readPack(where[pack] + f, pack, a.name + "\\clothes\\" + util::toUtf8(f)), ++more;
        addon::added(a.name, "clothes", int(g_recipes.size() - had));
    }
    // A piece's photo for the Boutique: <key>.jpg in its pack. The phone shows it from phone\clothes with the game's own.
    const std::wstring shown = util::dataDir() + L"phone\\clothes\\";
    for (const Recipe& r : g_recipes) {
        if (r.key.find_first_of("\\/:") != std::string::npos) continue;  // a name, not a way out of the folder
        const std::wstring from = (where.count(r.pack) ? where[r.pack] : dir + util::toWide(r.pack) + L"\\") + util::toWide(r.key) + L".jpg", to = shown + util::toWide(util::fmt("%08X.jpg", r.id));
        WIN32_FILE_ATTRIBUTE_DATA a{}, b{};
        if (!GetFileAttributesExW(from.c_str(), GetFileExInfoStandard, &a)) continue;
        if (GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &b) && a.nFileSizeLow == b.nFileSizeLow && !CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime)) continue;
        CreateDirectoryW((util::dataDir() + L"phone").c_str(), nullptr), CreateDirectoryW(shown.c_str(), nullptr);
        CopyFileW(from.c_str(), to.c_str(), FALSE);
    }
    for (const Recipe& r : g_recipes) g_kept[r.id] = {r.who, r.name};
    if (!packs.empty() || more) util::log("own clothes: %zu pieces and %zu fabrics in %zu packs", g_recipes.size(), g_fabrics.size(), packs.size());
}

// ---- the game's lists ----
bool readable(uint64_t p, size_t n) { return p > 0x10000 && util::memReadable(p, n); }
bool check() {
    static int state = 0;
    if (state) return state > 0;
    state = -1;
    if (config::console()) return g_why = "not on a console yet", false;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_base || !readable(g_base + kAdd, 16) || memcmp(reinterpret_cast<void*>(g_base + kAdd), kAddSig, sizeof kAddSig) || !readable(g_base + kReserve, 16) ||
        memcmp(reinterpret_cast<void*>(g_base + kReserve), kReserveSig, sizeof kReserveSig)) {
        g_why = "this game build keeps its clothes differently";
        util::log("own clothes: %s", g_why.c_str());
        return false;
    }
    state = 1;
    return true;
}
// The entry of `key` in one of the game's tables of 16s: its value, 0 not there. slot: bytes from one entry to the next.
uint64_t find(uint32_t groups, uint64_t table, uint32_t key, uint32_t slot, uint32_t head) {
    if (!groups || (groups & (groups - 1)) || !readable(table, 16)) return 0;
    const uint64_t size = 16 + 16ull * slot;
    for (uint32_t g = (key >> 7) & (groups - 1), tries = 0; tries < groups; ++tries, g = (g + 1) & (groups - 1)) {
        const uint8_t* c = reinterpret_cast<uint8_t*>(table + g * size);
        bool gap = false;
        for (int i = 0; i < 16; ++i) {
            if (c[i] == uint8_t(key & 0x7F) && ref<uint32_t>(table + g * size + 16 + i * slot) == key) return table + g * size + 16 + i * slot + head;
            gap = gap || c[i] >= 0x80;
        }
        if (gap) return 0;
    }
    return 0;
}
// A new entry (or the one there already, to be written over): where its value goes. *mark: the byte to set to `key & 0x7F` once it's written.
uint64_t place(uint32_t groups, uint64_t table, uint32_t key, uint32_t slot, uint32_t head, uint8_t** mark) {
    *mark = nullptr;
    if (const uint64_t v = find(groups, table, key, slot, head)) return v;
    if (!groups || (groups & (groups - 1)) || !readable(table, 16)) return 0;
    const uint64_t size = 16 + 16ull * slot;
    for (uint32_t g = (key >> 7) & (groups - 1), tries = 0; tries < groups; ++tries, g = (g + 1) & (groups - 1)) {
        uint8_t* c = reinterpret_cast<uint8_t*>(table + g * size);
        for (int i = 0; i < 16; ++i)
            if (c[i] >= 0x80) { *mark = c + i; ref<uint32_t>(table + g * size + 16 + i * slot) = key; return table + g * size + 16 + i * slot + head; }
    }
    return 0;
}
struct ItemMap { uint64_t vt; uint32_t room, n; uint64_t rows; uint32_t groups, used; uint64_t table; uint8_t valid; };
const Row* rowOf(uint32_t item) {
    const uint64_t maps = readable(g_base + kItems, 8) ? ref<uint64_t>(g_base + kItems) : 0;
    if (!readable(maps, 0x30)) return nullptr;
    const ItemMap& m = ref<ItemMap>(maps);
    if (!m.valid || m.n < 1000) return nullptr;
    const uint64_t e = find(m.groups, m.table, item, 12, 4);
    if (!e || ref<uint32_t>(e) >= m.n) return nullptr;
    const Row* r = reinterpret_cast<const Row*>(m.rows + uint64_t(ref<uint32_t>(e)) * sizeof(Row));
    return readable(reinterpret_cast<uint64_t>(r), sizeof(Row)) && r->item == item ? r : nullptr;
}
struct Tables { uint32_t groups, n; uint64_t table; };
Tables* colourTable(int k) {  // 1 the fabrics', 3 the garments'
    const uint64_t root = readable(g_base + kColours, 8) ? ref<uint64_t>(g_base + kColours) : 0;
    return readable(root, 0x40) ? reinterpret_cast<Tables*>(root + 16ull * k) : nullptr;
}
bool before(const Colour& a, const Colour& b) { return a.kind != b.kind ? a.kind < b.kind : a.zone != b.zone ? a.zone < b.zone : a.layer < b.layer; }
// The list with our colours in it, in memory of our own
bool repaint(List* l, const std::vector<Paint>& paints) {
    if (paints.empty()) return true;
    std::vector<Colour> v;
    if (l->n) {
        if (l->n > 512 || !readable(l->at, l->n * sizeof(Colour))) return false;
        v.assign(reinterpret_cast<Colour*>(l->at), reinterpret_cast<Colour*>(l->at) + l->n);
    }
    for (const Paint& p : paints) {
        auto it = std::find_if(v.begin(), v.end(), [&](const Colour& c) { return c.kind == p.kind && c.layer == p.layer && c.zone == p.zone; });
        if (p.none) { if (it != v.end()) v.erase(it); continue; }
        if (it != v.end()) it->rgb = p.rgb;
        else v.push_back({p.kind, p.rgb, p.layer, p.zone, 0});
    }
    std::sort(v.begin(), v.end(), before);
    uint8_t* at = keep(v.size() * sizeof(Colour) + 16);
    if (!at) return false;
    memcpy(at, v.data(), v.size() * sizeof(Colour));
    l->n = l->room = uint32_t(v.size()), l->at = reinterpret_cast<uint64_t>(at);
    return true;
}
bool addFabric(const FabricRecipe& f, std::string* why) {
    Tables* t = colourTable(1);
    const uint64_t from = t ? find(t->groups, t->table, f.copy, 0x58, 8) : 0;
    if (!from) { *why = util::fmt("the game has no fabric %08X", f.copy); return false; }
    Fabric v = ref<Fabric>(from);
    if (!repaint(&v.c, f.paints)) { *why = "the fabric's colors couldn't be read"; return false; }
    uint8_t* mark = nullptr;
    const uint64_t at = place(t->groups, t->table, f.id, 0x58, 8, &mark);
    if (!at) { *why = "no room for a fabric"; return false; }
    ref<Fabric>(at) = v;
    if (mark) { MemoryBarrier(); *mark = uint8_t(f.id & 0x7F); ++t->n; }
    return true;
}
bool addColours(const Recipe& r, uint32_t from, uint32_t id, std::string* why) {
    Tables* t = colourTable(3);
    const uint64_t src = t ? find(t->groups, t->table, from, 0xB0, 8) : 0;
    if (!src) { *why = util::fmt("the game has no colors %08X", from); return false; }
    Garment v = ref<Garment>(src);
    for (const auto& z : r.fabrics) {
        uint32_t id2 = 0;
        for (const FabricRecipe& f : g_fabrics) if (f.key == z.second && f.pack == r.pack) id2 = f.id;
        v.fabric[z.first] = id2 ? id2 : uint32_t(strtoul(z.second.c_str(), nullptr, 16));
    }
    if (!repaint(&v.c, r.paints)) { *why = "its colors couldn't be read"; return false; }
    uint8_t* mark = nullptr;
    const uint64_t at = place(t->groups, t->table, id, 0xB0, 8, &mark);
    if (!at) { *why = "no room for its colors"; return false; }
    ref<Garment>(at) = v;
    if (mark) { MemoryBarrier(); *mark = uint8_t(id & 0x7F); ++t->n; }
    return true;
}
// Prints: records of 0xE0 bytes {type, id +4, place +0x20 (12 floats), category +0x6C, layers +0xA0 {n, room, at}}, layers of 0x140
// {.., five picture keys +8, place +0xE0 (12 floats)}
//
// While a print is being put together for somebody, the game keeps a pointer to its record and writes what it has loaded into
// the record itself: two pointers (+0xC8, +0xD0) and two references (+0xD8, +0xDC), and six references in each layer (+0x120).
// So a record must never be copied with those in it: the game then gives the same texture back through both copies, and falls
// over (larp-image+0x136970, about 2 s after the world appeared in one start of three, 2026-12-24). Every copy starts empty.
constexpr uint32_t kPrint = 0xE0, kLayer = 0x140, kNoRef = 0x0FFFFFFF;
bool inUse(const uint8_t* p) {
    uint64_t v[2]; uint32_t r[2];
    memcpy(v, p + 0xC8, sizeof v), memcpy(r, p + 0xD8, sizeof r);
    return v[0] || v[1] || r[0] != kNoRef || r[1] != kNoRef;
}
void empty(uint8_t* p) {
    memset(p + 0xC8, 0, 16);
    memcpy(p + 0xD8, &kNoRef, 4), memcpy(p + 0xDC, &kNoRef, 4);
}
void emptyLayer(uint8_t* q) { memset(q + 0x120, 0, 20), memcpy(q + 0x134, &kNoRef, 4); }
List* printList() {
    const uint64_t root = readable(g_base + kPrints, 8) ? ref<uint64_t>(g_base + kPrints) : 0;
    return readable(root, 0x20) ? reinterpret_cast<List*>(root + 8) : nullptr;
}
uint8_t* printOf(const List& l, uint32_t id) {
    if (l.n < 1000 || l.n > 200000 || !readable(l.at, 16)) return nullptr;
    uint32_t lo = 0, hi = l.n;
    auto idAt = [&](uint32_t i) { return ref<uint32_t>(l.at + uint64_t(i) * kPrint + 4); };
    while (lo < hi) {
        const uint32_t m = (lo + hi) / 2;
        if (idAt(m) < id) lo = m + 1; else hi = m;
    }
    return lo < l.n && idAt(lo) == id ? reinterpret_cast<uint8_t*>(l.at + uint64_t(lo) * kPrint) : nullptr;
}
void lay(uint8_t* m, float x, float y, float w, float h) {  // the matrix that puts a picture there
    const float v[12] = {1 / w, 0, 0, 0, 0, 1 / h, 0, 0, -x / w, -y / h, 1, 0};
    memcpy(m, v, sizeof v);
}
bool makePrint(const Recipe& r, uint32_t was, uint32_t id, std::vector<uint8_t>* out, std::string* why) {
    const List* l = printList();
    if (!l) { *why = "the game's prints aren't loaded"; return false; }
    const uint8_t* like = printOf(*l, r.like ? r.like : kOwnColoursPrint);
    const uint8_t* own = was ? printOf(*l, was) : nullptr;
    if (!like) { *why = util::fmt("the game has no print %08X", r.like); return false; }
    const List& ll = *reinterpret_cast<const List*>(like + 0xA0);
    if (!ll.n || ll.n > 32 || !readable(ll.at, ll.n * kLayer)) { *why = "that print has no pictures to go by"; return false; }
    out->assign(like, like + kPrint);
    uint8_t* p = out->data();
    empty(p);
    memcpy(p + 4, &id, 4);
    if (own) memcpy(p + 0x6C, own + 0x6C, 4);
    lay(p + 0x20, r.x, r.y, r.w, r.h);
    uint8_t* layers = keep(r.pictures.size() * kLayer);
    if (!layers) { *why = "no memory"; return false; }
    for (size_t i = 0; i < r.pictures.size(); ++i) {
        const Picture& pic = r.pictures[i];
        uint8_t* q = layers + i * kLayer;
        memcpy(q, reinterpret_cast<uint8_t*>(ll.at) + std::min<size_t>(i, ll.n - 1) * kLayer, kLayer);
        for (size_t k = 0; k < 5; ++k) {
            const uint64_t key = k < pic.keys.size() ? pic.keys[k] : 0;
            memcpy(q + 8 + 8 * k, &key, 8);
        }
        emptyLayer(q);
        lay(q + 0xE0, pic.x, pic.y, pic.w, pic.h);
    }
    List nl{uint32_t(r.pictures.size()), uint32_t(r.pictures.size()), reinterpret_cast<uint64_t>(layers)};
    memcpy(p + 0xA0, &nl, sizeof nl);
    return true;
}
bool addPrints(std::vector<std::vector<uint8_t>>& v, std::string* why) {
    if (v.empty()) return true;
    List* l = printList();
    if (!l || !readable(l->at, size_t(l->n) * kPrint)) { *why = "the game's prints aren't loaded"; return false; }
    std::vector<std::vector<uint8_t>> fresh;
    for (auto& p : v) {
        uint32_t id;
        memcpy(&id, p.data() + 4, 4);
        if (uint8_t* have = printOf(*l, id)) memcpy(have + 8, p.data() + 8, 0xC8 - 8);  // a reload: ours is there, written again (not what the game has in it)
        else fresh.push_back(p);
    }
    if (fresh.empty()) return true;
    auto idAt = [](const uint8_t* p) { uint32_t i; memcpy(&i, p + 4, 4); return i; };
    std::sort(fresh.begin(), fresh.end(), [&](const auto& a, const auto& b) { return idAt(a.data()) < idAt(b.data()); });
    const uint32_t n = l->n + uint32_t(fresh.size());
    uint8_t* at = keep(size_t(n) * kPrint);
    if (!at) { *why = "no memory"; return false; }
    const uint8_t* old = reinterpret_cast<uint8_t*>(l->at);
    const auto layersOf = [](const uint8_t* p) { List ll; memcpy(&ll, p + 0xA0, sizeof ll); return ll; };
    size_t f = 0, o = 0, layers = 0, busy = 0;
    for (uint32_t i = 0; i < l->n; ++i) {
        const List ll = layersOf(old + size_t(i) * kPrint);
        if (ll.n > 64 || ll.n != ll.room) { *why = "the game's prints aren't as expected"; return false; }
        layers += ll.n;
    }
    uint8_t* room = layers ? keep(layers * kLayer) : nullptr;
    if (layers && !room) { *why = "no memory"; return false; }
    for (uint32_t i = 0; i < n; ++i) {
        const bool ours = f < fresh.size() && (o >= l->n || idAt(fresh[f].data()) < idAt(old + o * kPrint));
        uint8_t* p = at + size_t(i) * kPrint;
        memcpy(p, ours ? fresh[f].data() : old + o * kPrint, kPrint);
        ours ? ++f : ++o;
        if (ours) continue;
        busy += inUse(p);
        empty(p);
        List ll = layersOf(p);
        if (!ll.n) continue;
        if (!readable(ll.at, size_t(ll.n) * kLayer)) { *why = "the game's prints couldn't be read"; return false; }
        memcpy(room, reinterpret_cast<uint8_t*>(ll.at), size_t(ll.n) * kLayer);  // (layers of their own too: the old ones stay the old record's)
        for (uint32_t k = 0; k < ll.n; ++k) emptyLayer(room + size_t(k) * kLayer);
        ll.at = reinterpret_cast<uint64_t>(room), ll.room = ll.n;
        room += size_t(ll.n) * kLayer;
        memcpy(p + 0xA0, &ll, sizeof ll);
    }
    util::log("own clothes: %zu prints join the game's %u (%zu layers, %zu in use just now)", fresh.size(), l->n, layers, busy);
    l->at = reinterpret_cast<uint64_t>(at);  // the longer list first, then how long it is
    MemoryBarrier();
    l->n = l->room = n;
    return true;
}
bool addRow(const Recipe& r, const Row& from, uint32_t colours, uint32_t print, std::string* why) {
    std::vector<Tag> tags;
    if (from.tagN) {
        if (from.tagN > 64 || !readable(from.tags, from.tagN * sizeof(Tag))) { *why = "its tags couldn't be read"; return false; }
        tags.assign(reinterpret_cast<Tag*>(from.tags), reinterpret_cast<Tag*>(from.tags) + from.tagN);
    }
    uint32_t prints[1] = {print};
    if (print) {
        auto it = std::find_if(tags.begin(), tags.end(), [](const Tag& t) { return t.name == kPrintTag; });
        if (it == tags.end()) it = tags.insert(std::find_if(tags.begin(), tags.end(), [](const Tag& t) { return t.name > kPrintTag; }), Tag{kPrintTag, 0, 1, 1, 0});
        it->n = it->room = 1, it->at = reinterpret_cast<uint64_t>(prints);
    }
    Row row = from;
    row.item = r.id;
    if (!row.parent) row.parent = from.item;
    row.colours = colours;
    row.tags = reinterpret_cast<uint64_t>(tags.data()), row.tagN = row.tagRoom = uint16_t(tags.size());
    reinterpret_cast<void(__fastcall*)(uint8_t, uint64_t)>(g_base + kReserve)(0, 1);
    reinterpret_cast<void(__fastcall*)(uint8_t, const Row*)>(g_base + kAdd)(0, &row);  // copies all of it
    return rowOf(r.id) != nullptr;
}
int guarded(int (*fn)()) {
    __try { return fn(); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
std::string g_report;
int addAll() {
    std::string why;
    std::set<std::string> bad;
    for (const FabricRecipe& f : g_fabrics) if (!addFabric(f, &why)) tell(f.pack, "fabric " + f.key, why), bad.insert(f.pack + "/" + f.key);
    std::vector<std::vector<uint8_t>> prints;
    struct Go { Recipe* r; Row from; uint32_t colours, print; };
    std::vector<Go> go;
    for (Recipe& r : g_recipes) {
        const Row* from = rowOf(r.copy);
        r.in = false;
        why.clear();
        if (!from) { tell(r.pack, r.name, util::fmt("the game has no item %08X", r.copy)); continue; }
        if (std::any_of(r.fabrics.begin(), r.fabrics.end(), [&](const auto& z) { return bad.count(r.pack + "/" + z.second) != 0; })) continue;
        Go g{&r, *from, from->colours, 0};
        if (!r.paints.empty() || !r.fabrics.empty()) {
            g.colours = idOf("viceliving_colours_", r.pack + "/" + r.key);
            if (!addColours(r, from->colours, g.colours, &why)) { tell(r.pack, r.name, why); continue; }
        }
        if (!r.pictures.empty()) {
            uint32_t was = 0;
            for (int i = 0; i < from->tagN && i < 64 && readable(from->tags, from->tagN * sizeof(Tag)); ++i) {
                const Tag& t = ref<Tag>(from->tags + i * sizeof(Tag));
                if (t.name == kPrintTag && t.n && readable(t.at, 4)) was = ref<uint32_t>(t.at);
            }
            g.print = idOf("viceliving_print_", r.pack + "/" + r.key);
            std::vector<uint8_t> p;
            if (!makePrint(r, was, g.print, &p, &why)) { tell(r.pack, r.name, why); continue; }
            prints.push_back(p);
        }
        go.push_back(g);
    }
    if (!addPrints(prints, &why)) { util::log("own clothes: %s", why.c_str()); return 0; }
    int n = 0;
    for (Go& g : go) {
        if (rowOf(g.r->id)) { g.r->in = true, ++n; continue; }  // a reload: it's there
        why.clear();
        g.r->in = addRow(*g.r, g.from, g.colours, g.print, &why);
        if (g.r->in) ++n; else tell(g.r->pack, g.r->name, "the game didn't take it" + (why.empty() ? "" : ": " + why));
    }
    return n;
}
bool listsThere() {
    if (!rowOf(0xB06E17EEu)) return false;  // a jacket of the game's own
    const Tables* t = colourTable(3);
    const List* l = printList();
    return t && t->n > 1000 && l && l->n > 1000;
}

}  // namespace
bool isOwn(uint32_t id) { return g_kept.count(id) != 0; }
namespace {
// ---- yours: bought, put on, kept on ----
// The game's save keeps only its own pieces, so after a load, a switch or a scene the lead is back in the piece that was
// under ours. ViceLiving\clothes-own.ini has what each lead owns and wears; what the game took off goes on again, what
// you changed yourself stays changed.
struct On { uint32_t id, cat, under; std::vector<uint32_t> more; };  // more: what else of yours the game took off for it (v1.22: a tank top over a bra)
struct Lead { std::vector<uint32_t> owned; std::vector<On> on; };
Lead g_lead[2];  // Jason, Lucia
bool g_yours = false;
std::atomic<int> g_dressing{0};  // dressing jobs under way
std::atomic<int> g_trying{0};    // the fitting room is open, or your own clothes are going back on
constexpr uint64_t kJasonModel = 0xFBF1DAE41545B75Dull, kLuciaModel = 0x6B13B6B43F959856ull;
char playing() {
    const uint64_t m = game::modelOf(game::basePed());
    return m == kJasonModel ? 'M' : m == kLuciaModel ? 'F' : 0;
}
Lead& lead(char who) {
    if (!g_yours) {
        g_yours = true;
        util::Ini ini;
        ini.load(worlds::dir() + L"clothes-own.ini");
        for (int i = 0; i < 2; ++i) {
            const std::string k = i ? "lucia" : "jason";
            for (const std::string& t : util::split(ini.get(k + ".owned"), ',')) if (const uint32_t id = uint32_t(strtoul(util::trim(t).c_str(), nullptr, 16))) g_lead[i].owned.push_back(id);
            for (const std::string& t : util::split(ini.get(k + ".on"), ',')) {
                On o{};
                if (sscanf(t.c_str(), " %x:%x:%x", &o.id, &o.cat, &o.under) != 3 || !o.id) continue;
                const std::vector<std::string> f = util::split(t, ':');
                if (f.size() > 3) for (const std::string& m : util::split(f[3], '+')) if (const uint32_t id = uint32_t(strtoul(m.c_str(), nullptr, 16))) o.more.push_back(id);
                g_lead[i].on.push_back(o);
            }
        }
    }
    return g_lead[who == 'F'];
}
void keepYours() {
    util::Ini ini;
    for (int i = 0; i < 2; ++i) {
        std::string o, w;
        for (uint32_t id : g_lead[i].owned) o += util::fmt("%s%08X", o.empty() ? "" : ",", id);
        for (const On& p : g_lead[i].on) {
            w += util::fmt("%s%08X:%08X:%08X", w.empty() ? "" : ",", p.id, p.cat, p.under);
            for (size_t k = 0; k < p.more.size(); ++k) w += util::fmt("%s%08X", k ? "+" : ":", p.more[k]);
        }
        ini.set(i ? "lucia.owned" : "jason.owned", o), ini.set(i ? "lucia.on" : "jason.on", w);
    }
    ini.save(worlds::dir() + L"clothes-own.ini", "# Vice Living: the clothes packs' pieces each lead owns, and wears (piece:category:the piece under it)\n");
}
const Kept* kept(uint32_t id) {
    const auto it = g_kept.find(id);
    return it == g_kept.end() ? nullptr : &it->second;
}
// ---- The outfit the game keeps for each lead ----
// The game keeps what a lead wears as an outfit of its own, and dresses them from it again when a mask comes down to eat or smoke. Clothes put
// on piece by piece never got into it, so what they wore before came back. What you choose to wear goes into that outfit too. It's part
// of the save, so it's written only right after you chose something, never on a load or in a mission: those call it off, they don't put it off.
constexpr uint64_t kActiveOutfit = 0x191BF9A5317725A0ull, kOutfitHandle = 0x0E21C2761D0FB0EBull, kOutfitPieces = 0x279EBA5C6B88DD2Full;
constexpr uint64_t kOutfitPut = 0x702229C7017811F7ull, kOutfitTake = 0x015459341C6A1F83ull;
constexpr uint32_t kWardrobeOutfit = 0xEBB951C3u, kNoOutfit = 0x3DB5F65Au, kUsualPack = 0x44E21C90u;
struct Stored { uint32_t slot = 0; int handle = -1; std::vector<uint64_t> pieces; };  // a piece: its pack above, its item below
int copyPieces(uint64_t list, uint64_t* out, int room) {
    __try {
        const uint32_t n = *reinterpret_cast<const uint32_t*>(list + 8);
        if (n < 1 || n > uint32_t(room)) return -1;
        std::memcpy(out, reinterpret_cast<const void*>(list + 0x28), n * sizeof(uint64_t));
        return int(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool piecesOf(int h, std::vector<uint64_t>* out) {
    alignas(16) uint64_t got[4] = {};
    if (!(vh::invoke<int>(kOutfitPieces, h, got, 1) & 0xFF) || !got[0]) return false;
    uint64_t v[128];  // the pack is the second word of the two
    const int n = copyPieces(got[0], v, int(std::size(v)));
    if (n < 0) return false;
    out->assign(v, v + n);
    return true;
}
bool readStored(char who, Stored* out) {
    const uint32_t lead = who == 'M' ? 0x072B3FF4u : 0xD058819Fu;
    uint32_t slot = uint32_t(vh::invoke<int>(kActiveOutfit, lead, FALSE));
    if (slot != kWardrobeOutfit) slot = uint32_t(vh::invoke<int>(kActiveOutfit, lead, TRUE));
    if (!slot || slot == kNoOutfit) return false;
    const int h = vh::invoke<int>(kOutfitHandle, lead, slot);
    if ((uint32_t(h) & 0xFFFFu) == 0xFFFFu) return false;
    out->slot = slot, out->handle = h;
    return piecesOf(h, &out->pieces);
}
bool ours(uint32_t id) { return std::any_of(g_recipes.begin(), g_recipes.end(), [id](const Recipe& r) { return r.id == id; }); }  // made by the mod
// Clothes and what goes with them. Not masks, armour, bags or holsters: the game and other mods put those in and out themselves.
bool garment(uint32_t id) {
    static const std::set<uint32_t> no = {
        0x7505EF42u, 0xAD29236Eu, 0xD06BD5B2u, 0xB8F8D0AEu, 0x2406AF37u, 0x5519B61Au, 0xBF718B3Au, 0xD2F55047u, 0x398A31B5u,  // masks, bandanas, wraps (ski masks)
        0xF8BB65BEu, 0xD61925EEu, 0x67C09EC8u, 0x23858DCEu, 0xDF42DDF8u, 0x12805080u, 0x8E88BCDEu, 0xF31023B4u, 0xD8814344u,  // armour
        0x9BD332FBu, 0x2BEF17A5u, 0x3EFBF17Au, 0xE193801Eu, 0xF6C29CF8u, 0x423D8367u, 0xECA1A362u, 0x95C392B3u, 0x813B3D06u,  // holsters
        0xA0D27180u, 0x874E227Fu, 0x1C25FCFFu, 0x8D150D40u, 0xB699A081u, 0x5FA93914u, 0xB57E3AA1u, 0x9B20585Au, 0x6A3525F3u,  // bags
        0xBC87A0F7u, 0xF8F6EA7Du, 0xB6AA477Fu, 0x36F78B53u, 0x198C9A6Eu, 0xBB96160Du, 0x1ED4D745u, 0x75060BEDu, 0x9899D996u,  // slings, straps, parachutes
        0xA478703Eu, 0x6D7004FEu, 0x3E433B5Fu};                                                                               // lights
    const uint32_t cat = id ? catOf(id) : 0;
    return cat && !no.count(cat) && metaped::clothing({cat}) == 1;
}
std::string pieceList(const std::vector<uint64_t>& v) {
    std::vector<uint32_t> ids;
    for (uint64_t x : v) if (garment(uint32_t(x))) ids.push_back(uint32_t(x));
    std::sort(ids.begin(), ids.end());
    std::string s;
    for (uint32_t x : ids) s += util::fmt(" %08X%s", x, isOwn(x) ? "*" : "");
    return s;
}
bool hasItem(const std::vector<uint64_t>& v, uint32_t id) { return std::any_of(v.begin(), v.end(), [id](uint64_t x) { return uint32_t(x) == id; }); }
bool put(int h, uint64_t piece) { return (vh::invoke<int>(kOutfitPut, h, piece) & 0xFF) != 0; }
bool take(int h, uint32_t item) { return (vh::invoke<int>(kOutfitTake, h, item) & 0xFF) != 0; }
bool samePieces(std::vector<uint64_t> a, std::vector<uint64_t> b) { return std::sort(a.begin(), a.end()), std::sort(b.begin(), b.end()), a == b; }
// The old outfit again, all of it and nothing else, whatever became of it. False: it isn't, after three goes.
bool putBack(const Stored& was) {
    for (int go = 0; go < 4; ++go) {
        std::vector<uint64_t> now;
        const bool read = piecesOf(was.handle, &now);
        if (read && samePieces(now, was.pieces)) return true;
        if (go == 3) break;
        for (uint64_t x : now) if (!std::count(was.pieces.begin(), was.pieces.end(), x)) take(was.handle, uint32_t(x));
        for (uint64_t x : was.pieces) if (!std::count(now.begin(), now.end(), x)) put(was.handle, x);
    }
    return false;
}
// The clothes of `before` with the masks, bags and so on that are in it now.
Stored asBefore(const Stored& before, const Stored& now) {
    if (before.handle == -1 || before.slot != now.slot) return now;
    Stored s{now.slot, now.handle, {}};
    for (uint64_t x : before.pieces) if (garment(uint32_t(x))) s.pieces.push_back(x);
    for (uint64_t x : now.pieces) if (!garment(uint32_t(x))) s.pieces.push_back(x);
    return s;
}
void restore(char who, const Stored& before, const char* why) {
    Stored now;
    if (before.handle == -1 || !readStored(who, &now)) return;
    const Stored was = asBefore(before, now);
    if (samePieces(now.pieces, was.pieces)) return;
    util::log("own clothes: %s: the outfit the game keeps (%08X) was [%s ], the old one [%s ] is %s", why, now.slot, pieceList(now.pieces).c_str(), pieceList(was.pieces).c_str(),
              putBack(was) ? "back as a whole" : "NOT back as it was");
}
struct Choice { bool on = false; char who = 0; Ped ped{}; std::vector<uint32_t> pieces; Stored before; double at = 0, still = 0; std::vector<uint32_t> last; };
Choice g_choice;  // you chose clothes: into the outfit once these are on (a store's piece goes on in a job of its own)
Stored g_before;  // that outfit before anything was tried on: a piece that goes on takes others out of it at once
char g_beforeWho = 0;
bool mayWrite() { return !story::on() && parts::settled(); }
void store(const std::vector<uint32_t>& pieces) {
    Choice c;
    c.on = true, c.who = playing(), c.ped = game::me(), c.pieces = pieces, c.at = c.still = util::now();
    if (!mayWrite()) return g_choice = {}, util::log("own clothes: chosen in a mission or a load: the outfit the game keeps stays as it is");
    if (g_choice.on && g_choice.who == c.who && g_choice.ped == c.ped) c.before = g_choice.before;  // (the first of several)
    else if (g_before.handle != -1 && g_beforeWho == c.who) c.before = g_before;
    else if (!readStored(c.who, &c.before)) c.before = {};
    g_choice = c;
}
// What's on them now into the outfit the game keeps, and what it's in the place of out of it. All of it or nothing.
void storeOutfit(char who, const std::vector<metaped::Worn>& is, const Stored& before) {
    Stored was;
    if (!readStored(who, &was)) return util::log("own clothes: the outfit the game keeps couldn't be read: left as it is");
    std::vector<uint64_t> in, out;
    std::vector<uint32_t> body, made;
    for (const metaped::Worn& p : is) if (p.item) body.push_back(p.item), ours(p.item) ? made.push_back(p.item) : (void)0;
    for (const metaped::Worn& p : is) {  // (a piece the mod made isn't in the game without it: never into the save)
        if (!garment(p.item) || ours(p.item) || hasItem(was.pieces, p.item)) continue;
        in.push_back(p.keyAt >= 0 && uint32_t(p.key.lo) == p.item ? p.key.lo : uint64_t(kUsualPack) << 32 | p.item);
    }
    for (uint64_t x : was.pieces) {
        const uint32_t id = uint32_t(x);
        // what lies under one the mod made stays in it: that's what they'd wear without the mod
        if (!garment(id) || std::count(body.begin(), body.end(), id) || std::any_of(made.begin(), made.end(), [&](uint32_t m) { return wardrobe::sharesPlace(m, id); })) continue;
        out.push_back(x);
    }
    if (in.empty() && out.empty()) return util::log("own clothes: the outfit the game keeps (%08X) has it all already", was.slot);
    std::vector<uint64_t> want;  // all of it as it should be then, masks and bags in it as they were
    for (uint64_t x : was.pieces) if (!std::count(out.begin(), out.end(), x)) want.push_back(x);
    want.insert(want.end(), in.begin(), in.end());
    const Stored old = asBefore(before, was);
    const auto covers = [](const std::vector<uint64_t>& v) { return wardrobe::covers(std::vector<uint32_t>(v.begin(), v.end())); };  // (the item is the lower half)
    if ((wardrobe::covers(body) | covers(old.pieces)) & ~covers(want))  // never barer than they are, or than it was
        return util::log("own clothes: the outfit the game keeps would leave them half dressed: not written"), restore(who, before, "not written");
    for (uint64_t x : out) take(was.handle, uint32_t(x));
    size_t went = 0;
    for (uint64_t x : in) went += put(was.handle, x);
    Stored now;
    const bool ok = readStored(who, &now) && now.slot == was.slot && samePieces(now.pieces, want);
    util::log("own clothes: the outfit the game keeps (%08X): out [%s ], in [%s ], %zu of %zu taken: now [%s ]%s", was.slot, pieceList(out).c_str(), pieceList(in).c_str(), went, in.size(),
              pieceList(now.pieces).c_str(), ok ? "" : ": not as asked");
    if (!ok) util::log("own clothes: the old outfit is %s", putBack(old) ? "back as a whole" : "NOT back as it was");
}
// Once what you chose has settled on you. Never because the game changed your clothes (a shower, a bed, a mask).
void storeWhenDressed(double now) {
    static double next = 0;
    Choice& c = g_choice;
    if (!c.on || now < next) return;
    next = now + 0.25;
    const auto off = [&](const char* why) { c = {}, util::log("own clothes: %s: the outfit the game keeps stays as it is", why); };
    const Ped me = game::me();
    if (!parts::settled() || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return off("a load, or the screen went dark");
    if (story::on()) return off("a mission");
    if (!game::exists(me) || !(me == c.ped) || !(me == game::basePed()) || playing() != c.who || ENTITY::IS_ENTITY_DEAD(me)) return off("you're someone else now, or dead");
    if (now - c.at > 60) {
        const Choice was = c;
        return off("what you chose never settled"), restore(was.who, was.before, "it never settled");
    }
    if (g_dressing || wardrobe::changing()) { c.still = now; return; }
    std::vector<metaped::Worn> is;
    if (!metaped::worn(me, &is) || is.empty()) { c.still = now; return; }
    std::vector<uint32_t> ids;
    for (const metaped::Worn& p : is) if (garment(p.item)) ids.push_back(p.item);
    std::sort(ids.begin(), ids.end());
    if (ids != c.last) { c.last = ids, c.still = now; return; }
    const auto on = [&](uint32_t id) { return std::count(ids.begin(), ids.end(), id) > 0; };
    for (const On& o : lead(c.who).on) if (!on(o.id)) { c.still = now; return; }  // one of yours is still going on
    for (uint32_t id : c.pieces) if (!on(id)) { c.still = now; return; }  // it isn't on yet
    if (now - c.still < 1.5) return;
    if (Stored can; !readStored(c.who, &can)) {  // (seen once, 31 Dec, right after waking up at home) not at this moment: a second later, then
        const uint32_t lead = c.who == 'M' ? 0x072B3FF4u : 0xD058819Fu, slot = uint32_t(vh::invoke<int>(kActiveOutfit, lead, FALSE));
        util::log("own clothes: the outfit the game keeps can't be read just now (%08X, %08X, %08X): again in a moment", slot, uint32_t(vh::invoke<int>(kActiveOutfit, lead, TRUE)),
                  uint32_t(vh::invoke<int>(kOutfitHandle, lead, slot)));
        c.still = now;
        return;
    }
    const Choice done = std::exchange(c, {});
    storeOutfit(done.who, is, done.before);
}
// It's on now: into the list, in place of what was in its category.
void nowOn(char who, uint32_t id, const std::vector<metaped::Worn>& was, const std::vector<metaped::Worn>& is) {
    Lead& l = lead(who);
    On o{id, 0, 0, {}};
    for (const metaped::Worn& p : is) if (p.item == id) o.cat = p.cat;
    const auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& p) { return p.item == item; }); };
    const auto more = [&](uint32_t item) { if (item && item != id && !isOwn(item) && !in(is, item) && !std::count(o.more.begin(), o.more.end(), item)) o.more.push_back(item); };
    for (const metaped::Worn& p : was) if (p.cat == o.cat && p.item != id) o.under = p.item;
    for (size_t i = 0; i < l.on.size();) {
        const On q = l.on[i];
        // one of ours elsewhere on the body that this one pushed off is off for good: put back on, it would push this one off, and so on
        const bool pushed = q.cat != o.cat && in(was, q.id) && !in(is, q.id);
        if (q.cat != o.cat && !pushed) { ++i; continue; }
        if (pushed) more(q.under), util::log("own clothes: %08X made way for %08X", q.id, id);
        else if (q.id == o.under || q.id == id) o.under = q.under;  // one of ours was there: what was under that
        for (uint32_t m : q.more) more(m);
        l.on.erase(l.on.begin() + ptrdiff_t(i));
    }
    for (const metaped::Worn& p : was) if (p.cat != o.cat) more(p.item);
    l.on.push_back(o);
    keepYours();
}
// (v1.22) The game takes its own piece out of the outfit when ours goes on over it, and saves it that way: without the mod they'd
// stand there without a top. So what lies under ours stays in it.
void underOurs(char who) {
    const std::vector<On> all = lead(who).on;  // (each piece takes a moment, and you can take something off in it)
    for (const On& o : all) {
        const auto& now = lead(who).on;
        if (!isOwn(o.id) || playing() != who || std::none_of(now.begin(), now.end(), [&](const On& n) { return n.id == o.id; })) continue;
        if (o.under && !isOwn(o.under)) wardrobe::underNow(o.under);
        else for (uint32_t m : o.more) if (!isOwn(m) && wardrobe::samePlace(o.id, m)) wardrobe::underNow(m);  // (a tank top over a T-shirt: another kind)
    }
}
void putOn(std::vector<uint32_t> ids, bool say) {  // posts the job
    jobs::post("Dressing", [ids, say, mark = parts::counted(g_dressing)] {
        const char who = playing();
        wardrobe::Modest modest(game::me(), ids);
        for (uint32_t id : ids) {
            const Kept* r = kept(id);
            if (!r || r->who != who) continue;
            const Ped me = game::me();
            std::vector<metaped::Worn> was, is;
            metaped::worn(me, &was);
            if (!wardrobe::coverRest(me, id)) {  // (the game drops a dress when a top goes on over it)
                if (say) util::notify("%s would leave you half dressed: put something else on with it first", r->name.c_str());
                continue;
            }
            const bool ok = wardrobe::wearOnNow(me, id, say);
            metaped::worn(me, &is);
            const bool on = ok && std::any_of(is.begin(), is.end(), [id](const metaped::Worn& p) { return p.item == id; });
            util::log("own clothes: %s %s", r->name.c_str(), on ? "is on" : "didn't go on");
            if (!on)  // what had made way for it already goes back on
                for (const metaped::Worn& p : was)
                    if (p.item && wardrobe::sharesPlace(p.item, id) && std::none_of(is.begin(), is.end(), [&](const metaped::Worn& q) { return q.item == p.item; }))
                        util::log("own clothes: %08X back on: %s", p.item, wardrobe::wearOnNow(me, p.item) ? "done" : "not done");
            if (on) nowOn(who, id, was, is);
            if (say) util::notify(on ? "%s: on" : "%s didn't go on just now: try again in a moment", r->name.c_str());
        }
        // The game dressed them in the store's things again, and ours went on over them: off with what ours are in the place of.
        const Ped me = game::me();
        std::vector<uint32_t> ours;
        const std::vector<uint32_t> is = wardrobe::wornNow(me);
        for (const On& o : lead(who).on) if (std::count(is.begin(), is.end(), o.id)) ours.push_back(o.id);
        for (uint32_t x : is)
            if (!isOwn(x) && std::any_of(ours.begin(), ours.end(), [&](uint32_t o) { return wardrobe::samePlace(o, x) && wardrobe::sharesPlace(o, x); }))
                util::log("own clothes: %08X under ours: %s", x, wardrobe::offSafely(me, x, ours) ? "off" : "left on");
        modest.settle();
        if (!ours.empty()) underOurs(who), wardrobe::keepCovered(me);
    });
}
void keepOn(double now) {
    static Ped last;
    static double seen = 0, since = 0;
    static bool event = true;  // the game dressed them (a load, a switch, a scene): what's missing goes on again
    static int tries = 0;
    static std::vector<metaped::Worn> before;
    if (g_dressing || wardrobe::changing()) return;
    const Ped me = game::me();
    const char who = playing();
    if (!who || !game::exists(me) || !(me == game::basePed()) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        event = true, since = now, tries = 0;
        return;
    }
    if (!(me == last) || now - seen > 15) event = true, since = now, tries = 0, last = me, before.clear();
    seen = now;
    Lead& l = lead(who);
    if (l.owned.empty() && l.on.empty()) return;
    std::vector<metaped::Worn> is;
    if (!metaped::worn(me, &is) || is.empty()) return;
    for (const metaped::Worn& p : is)  // put on another way (an outfit at the wardrobe): it's worn from now on
        if (isOwn(p.item) && owns(p.item) && std::none_of(l.on.begin(), l.on.end(), [&](const On& o) { return o.id == p.item; })) {
            std::vector<metaped::Worn> there;  // what it's in the place of; the rest of the last outfit went with the outfit, not for this
            for (const metaped::Worn& q : before) if (q.cat == p.cat) there.push_back(q);
            nowOn(who, p.item, there, is);
            break;
        }
    std::vector<On> gone;
    for (const On& o : l.on) if (isOwn(o.id) && std::none_of(is.begin(), is.end(), [&](const metaped::Worn& p) { return p.item == o.id; })) gone.push_back(o);
    if (gone.empty()) {
        before = is;
        if (event && now - since > 20) event = false, tries = 0;
        return;
    }
    if (now - since < 4) return;
    // (a piece put on by its key can stay there too: that's no story outfit)
    // On a mission the story has them in an outfit: ours after it. (Only on a mission: a save can hold one in free roam for good, and the
    // jacket bought there never came back after a restart, 2026-12-24.)
    if (const uint32_t held = wardrobe::heldOutfit(); story::on() && held && !isOwn(held) && wardrobe::itemLabel(held).empty()) {
        static uint32_t told = 0;
        if (held != told) told = held, util::log("own clothes: the story holds an outfit (%08X): yours goes on after it", held);
        event = true, since = now, tries = 0;
        return;
    }
    auto itemIn = [](const std::vector<metaped::Worn>& v, uint32_t cat) { for (const metaped::Worn& p : v) if (p.cat == cat) return p.item; return 0u; };
    bool others = false;  // more than ours changed: the game dressed them again, to change something else
    for (const metaped::Worn& p : before) if (!isOwn(p.item) && itemIn(is, p.cat) != p.item) others = true;
    std::vector<uint32_t> again;
    for (const On& o : gone) {
        const uint32_t there = itemIn(is, o.cat);
        // trousers you chose over a dress of ours: the dress stays off (the ones it had made way for are only the game dressing them again)
        const auto chose = std::find_if(is.begin(), is.end(), [&](const metaped::Worn& p) {
            return p.item && !isOwn(p.item) && p.item != o.under && !std::count(o.more.begin(), o.more.end(), p.item) && wardrobe::samePlace(p.item, o.id) &&
                   std::none_of(before.begin(), before.end(), [&](const metaped::Worn& q) { return q.item == p.item; });
        });
        if (!event && chose != is.end()) {
            util::log("own clothes: %08X made way for %08X you chose", o.id, chose->item);
            l.on.erase(std::remove_if(l.on.begin(), l.on.end(), [&](const On& q) { return q.id == o.id; }), l.on.end());
            keepYours();
            continue;
        }
        if (event || (others && (!there || there == o.under))) { again.push_back(o.id); continue; }
        util::log("own clothes: %08X was changed for %08X: left so", o.id, there);
        l.on.erase(std::remove_if(l.on.begin(), l.on.end(), [&](const On& q) { return q.id == o.id; }), l.on.end());
        keepYours();
    }
    before = is;
    if (again.empty()) return;
    if (++tries > 4) return;  // it won't stay on now: the next load or switch
    since = now, event = true;
    util::log("own clothes: the game took %zu off: on again", again.size());
    putOn(again, false);
}
}  // namespace

const std::string& problem() { return g_why; }
bool ready() { return g_ready; }
bool owns(uint32_t id) { const Kept* r = kept(id); return r && std::count(lead(r->who).owned.begin(), lead(r->who).owned.end(), id); }
bool wears(uint32_t id) { const Kept* r = kept(id); return r && std::any_of(lead(r->who).on.begin(), lead(r->who).on.end(), [id](const On& o) { return o.id == id; }); }
void gain(uint32_t id) { const Kept* r = kept(id); if (r && !owns(id)) lead(r->who).owned.push_back(id), keepYours(); }
void wear(uint32_t id) { store({id}), putOn({id}, true); }
void chose(uint32_t id) {
    const char who = playing();
    if (!who || isOwn(id)) return;
    if (garment(id)) store({id});
    std::vector<On>& on = lead(who).on;
    const size_t n = on.size();
    on.erase(std::remove_if(on.begin(), on.end(), [&](const On& o) {
        const bool goes = o.cat == catOf(id) || wardrobe::samePlace(id, o.id);
        if (goes) util::log("own clothes: %08X makes way for %08X", o.id, id);
        return goes;
    }), on.end());
    if (on.size() != n) keepYours();
}
void stays(const std::vector<uint32_t>& ids, const std::vector<metaped::Worn>& was, const std::vector<uint32_t>& gone) {
    const char who = playing();
    std::vector<metaped::Worn> is;
    if (!who || ENTITY::IS_ENTITY_DEAD(game::me()) || !metaped::worn(game::me(), &is)) return;
    const auto in = [&](uint32_t item) { return std::any_of(is.begin(), is.end(), [item](const metaped::Worn& p) { return p.item == item; }); };
    std::vector<On>& on = lead(who).on;
    std::vector<uint32_t> unmark;
    for (uint32_t id : gone) {
        if (in(id)) continue;
        for (const On& o : on) if (o.id == id && o.under && !isOwn(o.under)) unmark.push_back(o.under);
        on.erase(std::remove_if(on.begin(), on.end(), [&](const On& o) { return o.id == id; }), on.end());
        if (!isOwn(id)) unmark.push_back(id);
    }
    for (uint32_t id : ids) {
        if (!in(id)) continue;
        if (isOwn(id)) {  // over what was in its own place, not what the rest of the look replaced
            const uint32_t cat = catOf(id);
            std::vector<metaped::Worn> there;
            for (const metaped::Worn& p : was) if (p.item && (p.cat == cat || wardrobe::sharesPlace(p.item, id))) there.push_back(p);
            nowOn(who, id, there, is);
            continue;
        }
        for (size_t i = 0; i < on.size();) {  // one of ours a store's piece took the place of: the keeper would put it back
            const On o = on[i];
            if (in(o.id) || !(o.cat == catOf(id) || wardrobe::samePlace(id, o.id))) { ++i; continue; }
            util::log("own clothes: %08X made way for %08X", o.id, id);
            on.erase(on.begin() + ptrdiff_t(i));
        }
    }
    keepYours();
    for (uint32_t id : unmark) if (!in(id)) wardrobe::unmarkNow(id);
    underOurs(who);
    std::vector<uint32_t> stay;
    for (uint32_t id : ids) if (in(id) && garment(id)) stay.push_back(id);
    store(stay);
}
void hold(bool on) {
    on ? ++g_dressing : --g_dressing, on ? ++g_trying : --g_trying;
    if (!on) { if (!g_trying) g_before = {}; return; }
    if (g_trying > 1 && g_before.handle != -1) return;
    g_beforeWho = playing();
    if (!g_beforeWho || !mayWrite() || !readStored(g_beforeWho, &g_before)) g_before = {};
}
// Trying a T-shirt on took the top you came in with out of the outfit the game keeps, and nothing put it back when you left without buying.
void afterTrying() {
    const Stored before = std::exchange(g_before, {});
    if (playing() == g_beforeWho && mayWrite()) restore(g_beforeWho, before, "tried on");
}
bool holding() { return g_trying > 0; }
void takeOff(uint32_t id) {
    jobs::post("Dressing", [id, mark = parts::counted(g_dressing)] {
        const Kept* r = kept(id);
        if (r && playing() == r->who) {
            uint32_t under = 0;
            std::vector<uint32_t> more;
            std::vector<On>& on = lead(r->who).on;
            for (const On& o : on) if (o.id == id) under = o.under, more = o.more;
            const Ped me = game::me();
            std::vector<uint32_t> back;  // what goes back on: is that enough?
            if (under && !isOwn(under)) back.push_back(under);
            const std::vector<uint32_t> now = wardrobe::wornNow(me);
            for (uint32_t m : more) if (std::none_of(now.begin(), now.end(), [&](uint32_t p) { return p != id && wardrobe::sharesPlace(m, p); })) back.push_back(m);
            Stored before;
            if (!readStored(r->who, &before)) before = {};
            wardrobe::Modest modest(me, back);
            if (!wardrobe::coverWithout(me, id, back)) return util::notify("%s stays on: there's nothing else of yours to put on there", r->name.c_str());
            on.erase(std::remove_if(on.begin(), on.end(), [id](const On& o) { return o.id == id; }), on.end());
            keepYours();
            const bool ok = under && !isOwn(under) ? wardrobe::wearOnNow(me, under) : wardrobe::takeOffNow(me, id) || !wardrobe::isOnNow(me, id);
            for (uint32_t m : more) {  // and what else had gone for it, where nothing else has taken its place
                std::vector<metaped::Worn> is;
                if (!ok || !metaped::worn(me, &is) || std::any_of(is.begin(), is.end(), [m](const metaped::Worn& p) { return p.item == m || (p.item && wardrobe::sharesPlace(m, p.item)); })) continue;
                const bool back = wardrobe::wearOnNow(me, m);
                util::log("own clothes: %08X back too: %s", m, back ? "done" : "not done");
            }
            modest.settle();
            wardrobe::keepCovered(me);
            util::log("own clothes: %s off, %08X back: %s", r->name.c_str(), under, ok ? "done" : "not done");
            if (const bool first = !g_choice.on; ok) {  // (after another choice, the old outfit is the one from before that)
                store({});
                if (first) g_choice.before = before;
            }
            util::notify(ok ? "%s: off" : "%s didn't come off just now: try again in a moment", r->name.c_str());
        }
    });
}
// An outfit chosen at the wardrobe: only its own pieces of ours are worn from now on.
void outfitChosen(const std::string& list) {
    const char who = playing();
    if (!who) return;
    std::vector<On>& on = lead(who).on;
    const size_t n = on.size();
    on.erase(std::remove_if(on.begin(), on.end(), [&](const On& o) { return list.find(util::fmt("%08X", o.id)) == std::string::npos; }), on.end());
    if (on.size() != n) keepYours();
}
std::vector<Piece> pieces() {
    std::vector<Piece> v;
    for (const Recipe& r : g_recipes) if (r.in) v.push_back({r.id, r.who, r.price, r.name, r.group, r.desc, false});
    for (const Street& s : g_street) if (s.in) v.push_back({s.id, s.who, s.price, s.name, s.group, "", true});
    return v;
}
// The picture helper: loaded as early as can be (the game reads its list of pictures once, while it starts) and never let go
DWORD WINAPI startPictures(void* module) {
    wchar_t at[MAX_PATH * 2] = {};
    GetModuleFileNameW(static_cast<HMODULE>(module), at, DWORD(std::size(at)));
    std::wstring dir(at);
    dir = dir.substr(0, dir.find_last_of(L'\\') + 1) + L"ViceLiving\\";
    if (HMODULE m = LoadLibraryW((dir + L"ViceLivingPictures.dll").c_str()))
        if (auto go = reinterpret_cast<void (*)(const wchar_t*)>(GetProcAddress(m, "vlPicturesStart"))) go((dir + L"clothes\\").c_str());
    return 0;
}
void early(void* module) {
    if (HANDLE h = CreateThread(nullptr, 0, startPictures, module, 0, nullptr)) CloseHandle(h);
}
void picturesLog() {
    static int (*next)(char*, int) = nullptr;
    if (!next) if (HMODULE m = GetModuleHandleW(L"ViceLivingPictures.dll")) next = reinterpret_cast<int (*)(char*, int)>(GetProcAddress(m, "vlPicturesLog"));
    char l[600];
    for (int i = 0; next && i < 8 && next(l, int(sizeof l)); ++i) util::log("pictures: %s", l);
}
void tick(double now) {
    if (g_ready && !g_faulted) storeWhenDressed(now);
    static double next = 0;
    if (now < next || g_faulted) return;
    next = now + 2.0;
    picturesLog();
    if (!g_loaded) load();
    if ((g_recipes.empty() && g_street.empty()) || !check()) return;
    if (g_ready && std::all_of(g_recipes.begin(), g_recipes.end(), [](const Recipe& r) { return !r.in || rowOf(r.id); })) return keepOn(now);
    if (!listsThere()) return;
    const int n = g_recipes.empty() ? 0 : guarded(addAll);
    if (n < 0) {
        g_faulted = true, g_why = "the game's lists weren't as expected";
        return util::log("own clothes: %s: switched off until the next start", g_why.c_str());
    }
    for (const Recipe& r : g_recipes) if (r.in) wardrobe::addPiece(r.id, r.copy, r.who == 'M', r.name, r.group);
    if (!g_recipes.empty()) util::log("own clothes: %d of %zu pieces are in the game", n, g_recipes.size());
    size_t there = 0;  // the street ones the game's list has (another version of the game can have others)
    for (Street& s : g_street) if ((s.in = rowOf(s.id) != nullptr)) ++there, wardrobe::addPiece(s.id, s.like, s.who == 'M', s.name, s.group, s.pack);
    if (!g_street.empty()) util::log("own clothes: %zu of %zu street pieces are in the game", there, g_street.size());
    g_ready = true;
    clothes::ownListChanged();
}
// Dev commands: own list | own kept (the outfit the game keeps) | own wear KEY | own reload
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "list") {
        std::string o = util::fmt("%s%s; ", g_ready ? "ready" : "not ready", g_why.empty() ? "" : (" (" + g_why + ")").c_str());
        for (const Recipe& r : g_recipes) o += util::fmt("%s %08X %c %s; ", r.key.c_str(), r.id, r.who, !r.in ? "out" : wears(r.id) ? "worn" : owns(r.id) ? "yours" : "in");
        return o;
    }
    if (sub == "kept") {
        Stored s;
        if (!readStored(playing(), &s)) return "couldn't be read";
        std::string packs;  // pieces from another pack than the usual one: which
        for (uint64_t x : s.pieces) if (uint32_t(x >> 32) != kUsualPack) packs += util::fmt(" %08X from %08X", uint32_t(x), uint32_t(x >> 32));
        return util::fmt("%08X, %zu pieces, clothes:", s.slot, s.pieces.size()) + pieceList(s.pieces) + (packs.empty() ? "" : "; other packs:" + packs);
    }
    if (sub == "reload") { load(); g_ready = false; return "read again"; }
    for (const Recipe& r : g_recipes)
        if (r.key == arg) {
            if (sub == "wear") { wear(r.id); return "putting on " + r.name; }
            if (sub == "off") { takeOff(r.id); return "taking off " + r.name; }
            if (sub == "give") { gain(r.id); return r.name + " is yours"; }
            if (sub == "drop") { std::vector<uint32_t>& o = lead(r.who).owned; o.erase(std::remove(o.begin(), o.end(), r.id), o.end()); keepYours(); return r.name + " isn't yours"; }
        }
    return "own list | own kept | own reload | own wear|off|give|drop KEY";
}
}  // namespace own

// For the Character Creator (its whole outfit goes on around our pieces): 1 when the item is one of them; cat: any item's category.
extern "C" __declspec(dllexport) int ViceLivingPiece(uint32_t item, uint32_t* cat) {
    if (cat) {
        const own::Row* r = own::rowOf(item);
        *cat = r ? r->cat : 0;
    }
    return own::isOwn(item) || salon::wears(item) ? 1 : 0;
}
// For it too: the fitting room is open, or your own clothes are going back on. Nothing it keeps on you is put on then.
// cat: the category of the piece being tried.
extern "C" __declspec(dllexport) int ViceLivingTryingOn(uint32_t* cat) {
    if (cat) {
        const own::Row* r = own::holding() ? own::rowOf(fitting::trying()) : nullptr;
        *cat = r ? r->cat : 0;
    }
    return own::holding() ? 1 : 0;
}
namespace own {
std::vector<uint32_t> lineOf(uint32_t id) {
    std::vector<uint32_t> v;
    for (const Row* r = rowOf(id); r && v.size() < 7; r = r->parent && r->parent != r->item ? rowOf(r->parent) : nullptr) v.push_back(r->item);
    return v;
}
Paints paintsOf(uint32_t id) {  // (the garment's own main colour first, as tools/people_clothes.py reads them)
    Paints p;
    uint32_t c = 0;
    for (uint32_t x : lineOf(id))
        if (const Row* r = rowOf(x)) {
            if (!p.palette && r->tint[0]) p.palette = r->tint[0], p.tint = r->tint[1];
            if (!c && r->colours) c = r->colours;
        }
    const Tables* t = c ? colourTable(3) : nullptr;
    const uint64_t at = t ? find(t->groups, t->table, c, 0xB0, 8) : 0;
    if (!at || !readable(at, sizeof(Garment))) return p;
    const Garment& g = ref<Garment>(at);
    for (uint32_t f : g.fabric) if (f) { p.fabric = f; break; }
    if (g.i.n && g.i.n < 64 && readable(g.i.at, 8)) p.print = ref<uint32_t>(g.i.at) ? ref<uint32_t>(g.i.at) : 1;
    if (!g.c.n || g.c.n > 512 || !readable(g.c.at, g.c.n * sizeof(Colour))) return p;
    const Colour* v = reinterpret_cast<const Colour*>(g.c.at);
    const auto rgb = [](uint32_t x) { return int((x & 255) << 16 | (x & 0xFF00) | (x >> 16 & 255)); };  // (kept as A B G R)
    for (const uint32_t kind : {0x1C85BDF6u, 0xF574261Bu, 0x587B7F6Du})
        for (uint32_t i = 0; i < g.c.n; ++i) {
            if (v[i].kind != kind || v[i].rgb >> 24 != 0xFF) continue;
            if (p.main < 0 && (v[i].layer == 0 || kind == 0xF574261Bu)) p.main = rgb(v[i].rgb);
            else if (p.second < 0 && v[i].layer == 1) p.second = rgb(v[i].rgb);
        }
    for (const uint32_t kind : {0x587B7F6Du, 0xDC2F61DAu})
        for (uint32_t i = 0; i < g.c.n && p.weave < 0; ++i) if (v[i].kind == kind && v[i].layer == 0 && v[i].rgb >> 24 == 0xFF) p.weave = rgb(v[i].rgb);
    return p;
}
std::string about(uint32_t id) {
    std::string s;
    for (uint32_t x : lineOf(id)) {
        const Row* r = rowOf(x);
        s += util::fmt("[%08X cat %08X tint %08X %08X packs %d x28 %u x40 %u col %08X", x, r->cat, r->tint[0], r->tint[1], r->packs, r->x28, r->x40, r->colours);
        const Tables* t = r->colours ? colourTable(3) : nullptr;
        if (const uint64_t at = t ? find(t->groups, t->table, r->colours, 0xB0, 8) : 0; at && readable(at, sizeof(Garment))) {
            const Garment& g = ref<Garment>(at);
            s += util::fmt(" type %08X fabrics", g.type);
            for (uint32_t f : g.fabric) if (f) s += util::fmt(" %08X", f);
            for (uint32_t i = 0; i < std::min(g.c.n, 14u); ++i) { const Colour& c = reinterpret_cast<const Colour*>(g.c.at)[i]; s += util::fmt(" %08X/%d/%d=%08X", c.kind, c.layer, c.zone, c.rgb); }
        }
        s += "] ";
    }
    return s;
}
uint32_t catOf(uint32_t id) { const Row* r = rowOf(id); return r ? r->cat : 0; }
// The salon sold you this: the Character Creator, if it keeps a part of its own there, keeps this one on from now. Else we do (salon.cpp).
void tellCreator(uint32_t item) {
    const Row* r = rowOf(item);
    if (!r) return;
    const HMODULE mod = GetModuleHandleW(L"CharacterCreator.asi");
    const auto takes = mod ? reinterpret_cast<int (*)(uint32_t, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(mod, "CreatorTakesPiece"))) : nullptr;
    if (takes && takes(item, r->cat) == 1) salon::theirs(r->cat);
    else salon::chose(item);
}
// It didn't go on after all: the Creator keeps what you wore of that kind before.
void untellCreator(uint32_t item, const std::vector<uint32_t>& was, char who) {
    const Row* r = rowOf(item);
    salon::undo(item, who);  // (whoever you are by now)
    if (who && who != fitting::playing()) return;
    for (uint32_t w : was)
        if (const Row* o = r ? rowOf(w) : nullptr; o && w != item && o->cat == r->cat) return tellCreator(w);
}
}  // namespace own
