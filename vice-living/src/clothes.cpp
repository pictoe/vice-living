// Vice Living - Clothes (2026-12-16): the Boutique phone app sells the game's whole wardrobe catalogue, the pieces no
// store stocks included, straight into the wardrobe of the lead you're playing. The list is ViceLiving\clothes.txt
// (category|item|label|M or F|price; made by character-creator\tools\clothes_data.py from the game's catalog_sp: an
// item's type gives its category, the body it fits Jason or Lucia). A piece is filed where the game itself would file a
// purchase (wallet::ownWhereItGoes, reason "purchased"), so it shows in the game's own wardrobe and stays.
#include "kerosene.h"
#include "fitting.h"
#include "getlook.h"
#include "ownclothes.h"
#include "parts.h"
#include "salon.h"

#include <algorithm>
#include <atomic>

namespace homes {  // homes.cpp: Vice Living's money (pocket cash first, then BuckMe)
bool payFor(int64_t price, std::string* how);
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
void refundTo(int64_t amount);
std::string moneyText(int64_t v);
void wardrobeBought(bool male, uint32_t id);  // it waits at the wardrobe at home, to be put on there
}

namespace clothes {
namespace {
struct Item { std::string cat, label; uint32_t id = 0; char who = 0; int price = 0; bool own = false; std::string about; bool street = false; bool salon = false; float yaw = 0, z = 0, dist = 0; };
std::vector<Item> g_items;
struct Outfit { std::string key; char who = 0; std::vector<uint32_t> ids; std::string name; };
std::vector<Outfit> g_outfits;  // looks.txt (v1.22)
size_t g_racks = 0;  // how many of them are clothes: the salon's are after those
bool g_loaded = false;
constexpr uint64_t kJasonModel = 0xFBF1DAE41545B75Dull, kLuciaModel = 0x6B13B6B43F959856ull;

void load() {
    g_loaded = true;
    g_items.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"clothes.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 5) continue;
        Item it;
        it.cat = f[0], it.id = uint32_t(strtoul(f[1].c_str(), nullptr, 16)), it.label = f[2], it.who = f[3].empty() ? 0 : f[3][0], it.price = atoi(f[4].c_str());
        if (it.id && (it.who == 'M' || it.who == 'F') && it.price > 0) g_items.push_back(it);
    }
    for (const own::Piece& p : own::pieces()) g_items.push_back({p.group.empty() ? "Accessories" : p.group, p.name, p.id, p.who, p.price, true, p.about, p.street});
    // Jason's pieces of the game's women's aisles are men's leggings, briefs and sports tops: named for what they are (2026-12-19)
    for (Item& it : g_items) {
        if (it.who != 'M') continue;
        if (it.cat == "Bikini Bottoms & Leggings") it.cat = "Leggings & Briefs";
        else if (it.cat == "Bras & Bikini Tops") it.cat = "Sports Tops";
    }
    // Six pieces of the game's lists have no garment behind them, on nobody (all 7,923 were put on for their pictures, 25 Dec 2026): you'd pay for nothing.
    static const uint32_t kNothing[] = {0x640D1186, 0x75785A08, 0x7A7E3E68, 0x7AA07ADB, 0xAF9C28A3, 0x16FA97F6};
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [](const Item& it) { return std::find(std::begin(kNothing), std::end(kNothing), it.id) != std::end(kNothing); }), g_items.end());
    g_racks = g_items.size();
    // Salon & Tattoos (v1.22): hair, colours, make-up, nails, beards and tattoos of the game's own catalogue. One that's for both leads has two lines.
    for (const std::string& raw : util::readLines(util::dataDir() + L"salon.txt")) {
        const std::vector<std::string> f = util::split(util::trim(raw), '|');
        if (f.size() < 5 || f[0].empty() || f[0][0] == '#') continue;
        Item it;
        it.cat = f[0], it.id = uint32_t(strtoul(f[1].c_str(), nullptr, 16)), it.label = f[2], it.who = f[3].empty() ? 0 : f[3][0], it.price = atoi(f[4].c_str()), it.salon = true;
        if (f.size() > 5) sscanf(f[5].c_str(), "%f;%f;%f", &it.yaw, &it.z, &it.dist);  // where to look at it from
        if (it.id && (it.who == 'M' || it.who == 'F') && it.price > 0) g_items.push_back(it);
    }
    // The list for the phone, written once (again when the packs' pieces are in): i item, n name, c category, w who, p price,
    // o 1 and d its line for a piece from a clothes pack, o 2 for a street piece, o 3 for the salon (h 1: a tattoo clothes or hair cover, or too small to see), o 4 for a whole outfit (l: its pieces)
    std::string s = "[";
    for (size_t i = 0; i < g_items.size(); ++i)
        s += util::fmt("%s{\"i\":\"%08X\",\"n\":%s,\"c\":%s,\"w\":\"%c\",\"p\":%d%s}", i ? "," : "", g_items[i].id, phone::js(g_items[i].label).c_str(),
                       phone::js(g_items[i].cat).c_str(), g_items[i].who, g_items[i].price, g_items[i].salon ? (g_items[i].cat == "Tattoos" && g_items[i].dist <= 0 ? ",\"o\":3,\"h\":1" : ",\"o\":3") : g_items[i].street ? ",\"o\":2" : g_items[i].own ? (",\"o\":1,\"d\":" + phone::js(g_items[i].about)).c_str() : "");
    // Outfits (v1.22): looks put together from the pieces above. looks.txt: KEY|M or F|name|where it's worn|ITEM,ITEM,...
    g_outfits.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"looks.txt")) {
        const std::vector<std::string> f = util::split(util::trim(raw), '|');
        if (f.size() < 5 || f[0].empty() || f[0][0] == '#' || f[1].empty()) continue;
        std::string ids;
        Outfit o{f[0], f[1][0], {}, f[2]};
        std::vector<uint32_t> set;
        for (const std::string& x : util::split(f[4], ',')) set.push_back(uint32_t(strtoul(x.c_str(), nullptr, 16)));
        for (const uint32_t id : wardrobe::together(set)) {
            if (std::any_of(g_items.begin(), g_items.end(), [&](const Item& it) { return it.id == id && it.who == f[1][0] && !it.salon; })) ids += util::fmt("%s\"%08X\"", ids.empty() ? "" : ",", id), o.ids.push_back(id);
        }
        if (ids.empty()) continue;
        s += util::fmt("%s{\"i\":%s,\"n\":%s,\"c\":%s,\"w\":\"%c\",\"p\":0,\"o\":4,\"l\":[%s]}", s.size() > 1 ? "," : "", phone::js(f[0]).c_str(), phone::js(f[2]).c_str(), phone::js(f[3]).c_str(), f[1][0], ids.c_str());
        g_outfits.push_back(o);
    }
    util::writeFile(util::dataDir() + L"phone\\clothes.json", s + "]");
    util::log("clothes: %zu pieces for sale, %zu for the salon, %zu outfits", g_racks, g_items.size() - g_racks, g_outfits.size());
}
char playing();
const Item* find(uint32_t id) {  // the line of the lead you play first
    const char who = playing();
    const Item* any = nullptr;
    for (const Item& it : g_items) if (it.id == id) { if (it.who == who) return &it; if (!any) any = &it; }
    return any;
}
// 'M' playing Jason, 'F' Lucia, 0 someone else
char playing() {
    const uint64_t m = game::modelOf(game::basePed());
    return m == kJasonModel ? 'M' : m == kLuciaModel ? 'F' : 0;
}
// The game's own pieces the lead you play has, of those in the shop (v1.21: "Put On" on a piece that's yours): read from the
// wardrobe once a minute, when you change leads and after buying something.
// What was bought at the salon is written down here too (ViceLiving\salon-own.ini): the game keeps one haircut, one hair colour, one beard colour and
// one chest hair, so the one before would be for sale again.
std::atomic<int> g_paying{0};
std::vector<uint32_t> salonOwned(char who) {
    util::Ini ini;
    ini.load(util::dataDir() + L"salon-own.ini");
    std::vector<uint32_t> v;
    for (const std::string& h : util::split(ini.get(who == 'M' ? "jason" : "lucia"), ',')) if (const uint32_t id = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) v.push_back(id);
    return v;
}
std::vector<uint32_t> g_mine;
void salonKeep(char who, const std::vector<uint32_t>& ids) {
    std::vector<uint32_t> v = salonOwned(who);
    for (uint32_t id : ids) {
        if (std::find(v.begin(), v.end(), id) == v.end()) v.push_back(id);
        const auto at = std::lower_bound(g_mine.begin(), g_mine.end(), id);
        if (at == g_mine.end() || *at != id) g_mine.insert(at, id);
    }
    std::string s;
    for (uint32_t id : v) s += util::fmt("%s%08X", s.empty() ? "" : ",", id);
    util::Ini ini;
    ini.load(util::dataDir() + L"salon-own.ini");
    ini.set(who == 'M' ? "jason" : "lucia", s);
    ini.save(util::dataDir() + L"salon-own.ini", "# Vice Living: haircuts, colours, nails and tattoos each lead has paid for\n");
}
double g_mineAt = 0;
const std::vector<uint32_t>& mine() {
    static char who = 0;
    const char now = playing();
    // (Not while something's being tried on: the game counts hair and nails you have on as yours, bought or not.)
    if (now && (now != who || (!own::holding() && (g_mineAt == 0 || util::now() - g_mineAt > 60)))) {
        wardrobe::Contents c;
        std::string why;
        const double t = util::now();
        if (wardrobe::load(game::basePed(), &c, &why, now == 'M' ? 1 : 0)) {
            g_mine.clear();
            for (const wardrobe::Owned& o : c.items) g_mine.push_back(o.item);
            for (uint32_t id : salonOwned(now)) g_mine.push_back(id);
            std::sort(g_mine.begin(), g_mine.end());
            if (now != who || g_mineAt == 0) util::log("clothes: %zu pieces in %s's wardrobe (%.1f ms)", g_mine.size(), now == 'M' ? "Jason" : "Lucia", (util::now() - t) * 1000);
        } else if (now != who) g_mine.clear(), util::log("clothes: %s's wardrobe couldn't be read: %s", now == 'M' ? "Jason" : "Lucia", why.c_str());
        who = now, g_mineAt = util::now();
    }
    return g_mine;
}
bool isMine(uint32_t id) { const auto& v = mine(); return std::binary_search(v.begin(), v.end(), id); }
const char* leadName(char who) { return who == 'M' ? "Jason" : "Lucia"; }

bool wornNow(uint32_t id) {
    std::vector<metaped::Worn> is;
    return metaped::worn(game::me(), &is) && std::any_of(is.begin(), is.end(), [id](const metaped::Worn& p) { return p.item == id; });
}
// Haircuts, colours, brows, nails, chest hair: the game keeps one of each, so there's nothing to file: it's done, on you, and written down as paid for.
void buyStyle(const Item& item) {
    const bool room = fitting::on();
    if (isMine(item.id)) return util::notify("%s: %s has had that done already: Put On is free", item.label.c_str(), leadName(item.who));
    if (own::holding() && !room) return util::notify("One moment: you're getting dressed");
    const std::vector<uint32_t> before = mine();
    std::string how;
    if (!homes::payFor(item.price, &how)) return util::notify("%s", how.c_str());
    std::vector<uint32_t> was;  // what you had on when you asked
    if (std::vector<metaped::Worn> is; metaped::worn(game::me(), &is)) for (const metaped::Worn& p : is) was.push_back(p.item);
    if (!room) {
        own::tellCreator(item.id);
        wardrobe::wearOnNow(game::me(), item.id, true);
        for (int i = 0; i < 30 && !wornNow(item.id); ++i) WAIT(100);
    }
    if (!wornNow(item.id)) {
        homes::refundTo(item.price);
        if (!room) own::untellCreator(item.id, was, item.who);
        // and what was there before, if the place is empty now: nobody goes home bald
        std::vector<metaped::Worn> is;
        const uint32_t cat = own::catOf(item.id);
        if (playing() == item.who && metaped::worn(game::me(), &is) && std::none_of(is.begin(), is.end(), [cat](const metaped::Worn& p) { return p.cat == cat; }))
            for (uint32_t id : was) if (own::catOf(id) == cat) wardrobe::wearOnNow(game::me(), id);
        util::log("clothes: %08X %s didn't go on: paid back", item.id, item.label.c_str());
        return util::notify("%s won't go on you: your %s is back in BuckMe", item.label.c_str(), homes::moneyText(item.price).c_str());
    }
    std::vector<uint32_t> keep = {item.id};  // and what they had before, to come back to
    for (const Item& it : g_items) if (it.salon && it.who == item.who && std::binary_search(before.begin(), before.end(), it.id)) keep.push_back(it.id);
    salonKeep(item.who, keep);
    if (room && fitting::on()) fitting::bought(item.id);  // it's told to the Creator, and kept, when you leave
    else if (room)  // you left while it was being paid: your own clothes are going back on, and this after them
        jobs::post("your new look", [id = item.id, who = item.who] { if (playing() == who) own::tellCreator(id), wardrobe::wearItem(game::me(), id); });
    else wardrobe::wearItem(game::me(), item.id);
    util::log("clothes: bought %08X %s for %d", item.id, item.label.c_str(), item.price);
    util::notify("%s: done (%s, %s)", item.label.c_str(), homes::moneyText(item.price).c_str(), how.c_str());
}
// Into the game's own wardrobe, seen there afterwards
bool file(const Ped& ped, const Item& item, std::string* why) {
    int r = 0;
    for (int go = 0; go < 2 && r != 1 && r != 2; ++go) {  // "isn't ready yet" right after another change
        r = wallet::ownWhereItGoes(ped, item.id, why, util::joaat("purchased"));
        if (r != 1 && r != 2) WAIT(300);
    }
    bool there = false;
    for (int i = 0; i < 20 && !there; ++i) { WAIT(i ? 100 : 0); there = wallet::ownsIt(ped, item.id) == 1; }
    if (!there) util::log("clothes: %08X %s not filed (%d): %s", item.id, item.label.c_str(), r, why->c_str());
    return there;
}
// A whole look (v1.22): paid for at once, what you have already left out; what the game won't keep is paid back.
void buyAll(const std::vector<uint32_t>& ids) {
    jobs::post("buy a look", [ids, mark = parts::counted(g_paying)] {
        const char now = playing();
        const Ped ped = game::basePed();
        std::vector<Item> get;
        int64_t sum = 0;
        for (uint32_t id : ids) {
            const Item* it = find(id);
            if (!it || it->who != now || it->salon || (it->own ? own::owns(id) : wallet::ownsIt(ped, id) == 1)) continue;
            get.push_back(*it), sum += it->price;
        }
        if (get.empty()) return util::notify("All of that look is yours already");
        std::string how;
        if (!homes::payFor(sum, &how)) return util::notify("%s", how.c_str());
        int n = 0;
        int64_t back = 0;
        for (const Item& it : get) {
            std::string why;
            if (it.own) own::gain(it.id);
            else if (!file(ped, it, &why)) { back += it.price; continue; }
            else homes::wardrobeBought(it.who == 'M', it.id);
            ++n;
            fitting::bought(it.id);
        }
        if (back) homes::refundTo(back);
        g_mineAt = 0;
        if (n) fitting::lookBought();
        util::log("clothes: bought a look: %d of %zu pieces for %lld", n, get.size(), (long long)(sum - back));
        util::notify("%d piece%s of that look %s yours (%s, %s)%s", n, n == 1 ? "" : "s", n == 1 ? "is" : "are", homes::moneyText(sum - back).c_str(), how.c_str(),
                     back ? (": " + homes::moneyText(back) + " came back for what the wardrobe wouldn't take").c_str() : "");
    });
}
void buy(uint32_t id) {
    jobs::post("buy clothes", [id, mark = parts::counted(g_paying)] {
        const Item* it = find(id);
        if (!it) return util::notify("That piece isn't in the shop");
        const Item item = *it;
        const char now = playing();
        if (now != item.who) return util::notify("%s is for %s: play as %s to buy it", item.label.c_str(), leadName(item.who), leadName(item.who));
        if (item.own) {  // from a clothes pack: the game's wardrobe can't keep it, we do
            if (own::owns(item.id)) return util::notify("%s is yours already", item.label.c_str());
            std::string how;
            if (!homes::payFor(item.price, &how)) return util::notify("%s", how.c_str());
            own::gain(item.id);
            fitting::bought(item.id);
            util::log("clothes: bought %08X %s for %d (a pack's piece)", item.id, item.label.c_str(), item.price);
            util::notify("%s is yours (%s, %s). Put it on from its page in the Boutique", item.label.c_str(), homes::moneyText(item.price).c_str(), how.c_str());
            return;
        }
        if (item.salon && item.cat != "Tattoos") return buyStyle(item);
        const Ped ped = game::basePed();
        if (item.salon ? isMine(item.id) : wallet::ownsIt(ped, item.id) == 1)
            return util::notify(item.salon ? "%s: %s has that already" : "%s is in %s's wardrobe already", item.label.c_str(), leadName(item.who));
        std::string how;
        if (!homes::payFor(item.price, &how)) return util::notify("%s", how.c_str());
        std::string why;
        if (!file(ped, item, &why)) {
            homes::refundTo(item.price);
            return util::notify("%s couldn't be added (%s): your %s is back in BuckMe", item.label.c_str(), why.empty() ? "the game said no" : why.c_str(),
                                homes::moneyText(item.price).c_str());
        }
        util::log("clothes: bought %08X %s for %d", item.id, item.label.c_str(), item.price);
        if (item.salon) salonKeep(item.who, {item.id}), own::tellCreator(item.id);
        else homes::wardrobeBought(item.who == 'M', item.id);
        g_mineAt = 0;
        if (item.salon && !fitting::on()) {  // done, not hung in a wardrobe
            wardrobe::wearItem(game::me(), item.id);
            return util::notify("%s: done (%s, %s)", item.label.c_str(), homes::moneyText(item.price).c_str(), how.c_str());
        }
        if (fitting::taking()) {
            fitting::bought(item.id);
            if (item.salon) return util::notify("%s: done (%s, %s)", item.label.c_str(), homes::moneyText(item.price).c_str(), how.c_str());
            return util::notify("%s is in %s's wardrobe (%s, %s)", item.label.c_str(), leadName(item.who), homes::moneyText(item.price).c_str(), how.c_str());
        }
        util::notify("%s is in %s's wardrobe (%s, %s). Put it on from its page in the Boutique, or at a wardrobe", item.label.c_str(), leadName(item.who),
                     homes::moneyText(item.price).c_str(), how.c_str());
    });
}
}  // namespace

void ownListChanged() { load(); getlook::stale(); }

// The photo studio's list (phone.cpp): every piece, with who it fits and its category.
int count() { if (!g_loaded) load(); return int(g_racks); }
bool outfitAt(int i, std::string* key, char* who, std::vector<uint32_t>* ids, bool* dress) {
    if (!g_loaded) load();
    if (i < 0 || i >= int(g_outfits.size())) return false;
    *key = g_outfits[size_t(i)].key, *who = g_outfits[size_t(i)].who, *ids = g_outfits[size_t(i)].ids;
    *dress = std::any_of(ids->begin(), ids->end(), [&](uint32_t id) { return std::any_of(g_items.begin(), g_items.end(), [&](const Item& it) { return it.id == id && it.who == *who && (it.cat == "Dresses" || it.cat == "Unitards & Suits"); }); });
    return true;
}
bool itemAt(int i, uint32_t* id, char* who, std::string* cat, bool* street) {
    if (!g_loaded) load();
    if (i < 0 || size_t(i) >= g_racks) return false;
    *id = g_items[size_t(i)].id, *who = g_items[size_t(i)].who, *cat = g_items[size_t(i)].cat, *street = g_items[size_t(i)].street;
    return true;
}
std::string salonGroup(uint32_t id, char who) {
    if (!g_loaded) load();
    for (size_t i = g_racks; i < g_items.size(); ++i) if (g_items[i].id == id && g_items[i].who == who) return g_items[i].cat;
    return "";
}
bool salonBusy() { return g_paying > 0; }
bool salonAt(int i, uint32_t* id, char* who, std::string* cat, float view[3]) {
    if (!g_loaded) load();
    if (i < 0 || g_racks + size_t(i) >= g_items.size()) return false;
    const Item& it = g_items[g_racks + size_t(i)];
    *id = it.id, *who = it.who, *cat = it.cat, view[0] = it.yaw, view[1] = it.z, view[2] = it.dist;
    return true;
}
std::string phoneJson() {
    if (!g_loaded) load();
    const char who = playing();
    std::string mine, on;
    for (const Item& it : g_items) {
        if (!it.own) {
            if (it.who == who && isMine(it.id)) mine += util::fmt("%s\"%08X\"", mine.empty() ? "" : ",", it.id);
            if (it.salon && it.who == who && salon::wears(it.id)) on += util::fmt("%s\"%08X\"", on.empty() ? "" : ",", it.id);
            continue;
        }
        if (own::owns(it.id)) mine += util::fmt("%s\"%08X\"", mine.empty() ? "" : ",", it.id);
        if (own::wears(it.id)) on += util::fmt("%s\"%08X\"", on.empty() ? "" : ",", it.id);
    }
    return "\"clothesWho\":\"" + (who ? std::string(1, who) : std::string()) + "\",\"clothesCount\":" + std::to_string(g_items.size()) + ",\"clothesMine\":[" + mine + "],\"clothesOn\":[" + on + "]";  // (fmt would cut a long list)
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    if (act == "looks") return getlook::scan(), "Looking round";
    if (act == "trylook" || act == "buylook" || act == "wearlook") {  // a whole look (v1.22): its pieces, comma between
        std::vector<uint32_t> ids;
        int64_t sum = 0;
        for (const std::string& h : util::split(id, ',')) {
            const Item* p = find(uint32_t(strtoul(h.c_str(), nullptr, 16)));
            if (!p || p->salon || p->who != playing()) continue;
            ids.push_back(p->id);
            if (!(p->own ? own::owns(p->id) : isMine(p->id))) sum += p->price;
        }
        if (ids.empty()) return "None of that look fits who you're playing";
        ids = wardrobe::together(ids);
        if (act == "trylook") {
            const auto sorted = [](std::vector<uint32_t> v) { return std::sort(v.begin(), v.end()), v; };
            const auto o = std::find_if(g_outfits.begin(), g_outfits.end(), [&](const Outfit& x) { return x.who == playing() && sorted(x.ids) == sorted(ids); });
            return fitting::look(o != g_outfits.end() ? o->name : "Their Look", ids);
        }
        if (act == "buylook") {
            if (!sum) return "All of that look is yours already";
            const std::string no = homes::cantAfford(sum);
            if (!no.empty()) return no;
            buyAll(ids);
            return "Buying the look";
        }
        ids.erase(std::remove_if(ids.begin(), ids.end(), [](uint32_t p) { return !(own::isOwn(p) ? own::owns(p) : isMine(p)); }), ids.end());
        if (ids.empty()) return "None of that look is yours yet";
        fitting::putOn(ids);
        return "Putting the look on";
    }
    const uint32_t item = uint32_t(strtoul(id.c_str(), nullptr, 16));
    const Item* it = find(item);
    if (!it) return "No such piece";
    if (act == "buy") {
        const std::string no = homes::cantAfford(it->price);
        if (!no.empty()) return no;
        buy(item);
        return "Buying " + it->label;
    }
    if (act == "try") {  // the fitting room (fitting.cpp)
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        return fitting::ask(item);
    }
    if (act == "wear" && !it->own) {  // one of the game's own that's in the wardrobe
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        if (!isMine(item)) return it->label + " isn't yours yet";
        if (it->salon) own::tellCreator(item);
        else own::chose(item);
        wardrobe::wearItem(game::me(), item);
        return "Putting on " + it->label;
    }
    if (act == "takeoff" && it->salon) {
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        if (!salon::wears(item) || !salon::canTakeOff(item)) return it->label + " isn't on you";
        salon::takeOff(item);
        return "Taking off " + it->label;
    }
    if ((act == "wear" || act == "takeoff") && it->own) {
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        if (!own::owns(item)) return it->label + " isn't yours yet";
        act == "wear" ? own::wear(item) : own::takeOff(item);
        return (act == "wear" ? "Putting on " : "Taking off ") + it->label;
    }
    return "Unknown request";
}
// Dev commands (ViceLiving\command.txt "clothes ..."): buy ITEM, owns ITEM, count
std::string lab(const std::string& sub, const std::string& arg) {
    if (!g_loaded) load();
    if (sub == "count") return util::fmt("%zu pieces, playing %c", g_items.size(), playing() ? playing() : '?');
    if (sub == "salon") {  // salon: every hairstyle, colour, make-up, nail set and tattoo of the game to salon-dump.txt (tests)
        std::string o = util::fmt("# you are body %d\n", metaped::bodyGender(game::basePed()));
        const auto v = wardrobe::bodyItems();
        for (const auto& x : v) o += util::fmt("%08X|%s|%s|%d|%d|%d\n", x.id, x.kind.c_str(), x.name.c_str(), x.gender, x.body[0] ? 1 : 0, x.body[1] ? 1 : 0);
        util::writeFile(util::dataDir() + L"salon-dump.txt", o);
        return util::fmt("%zu written", v.size());
    }
    if (sub == "wear" || sub == "off") {  // wear|off ITEM: as the wardrobe does it, sold or not (tests)
        const uint32_t it = uint32_t(strtoul(arg.c_str(), nullptr, 16));
        sub == "wear" ? wardrobe::wearItem(game::me(), it) : wardrobe::takeOffItem(game::me(), it);
        return (sub == "wear" ? "putting on " : "taking off ") + wardrobe::itemLabel(it);
    }
    const uint32_t item = uint32_t(strtoul(arg.c_str(), nullptr, 16));
    if (sub == "looks") return salon::lab();
    if (sub == "buy") { const Item* it = find(item); if (!it) return "no such piece"; buy(item); return "buying " + it->label; }
    if (sub == "mine") return util::fmt("%08X: %s", item, isMine(item) ? "yours" : "for sale");  // as the Boutique says it
    if (sub == "owns") return util::fmt("%08X: owns %d", item, wallet::ownsIt(game::basePed(), item));
    return "clothes count | buy ITEM | owns ITEM";
}
}  // namespace clothes

// for the fitting room (fitting.cpp)
namespace fitting {
std::vector<Piece> pieces(char who) {
    if (!clothes::g_loaded) clothes::load();
    std::vector<Piece> v;
    for (const clothes::Item& it : clothes::g_items) {
        if (it.who != who) continue;
        Piece p{it.id, it.salon ? it.cat + ", Salon" : it.street ? it.cat + ", Street" : it.own ? "Originals" : it.cat, it.label, it.label, "", it.price, it.cat};
        const size_t a = it.label.rfind(" (");  // "Bucket Hat (Black Woven)": the piece, and its colour
        if ((!it.own || it.street) && a != std::string::npos && a > 0 && it.label.back() == ')') p.design = it.label.substr(0, a), p.colour = it.label.substr(a + 2, it.label.size() - a - 3);
        p.yaw = it.yaw, p.z = it.z, p.dist = it.dist;
        v.push_back(p);
    }
    return v;
}
char playing() { return clothes::playing(); }
bool owns(uint32_t id) { return own::isOwn(id) ? own::owns(id) : clothes::isMine(id); }
void buy(uint32_t id) { clothes::buy(id); }
void buyAll(const std::vector<uint32_t>& ids) { clothes::buyAll(ids); }
bool paying() { return clothes::g_paying > 0; }
}  // namespace fitting
