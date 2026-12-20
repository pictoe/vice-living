// Vice Living - Clothes (2026-12-16): the Boutique phone app sells the game's whole wardrobe catalogue, the pieces no
// store stocks included, straight into the wardrobe of the lead you're playing. The list is ViceLiving\clothes.txt
// (category|item|label|M or F|price; made by character-creator\tools\clothes_data.py from the game's catalog_sp: an
// item's type gives its category, the body it fits Jason or Lucia). A piece is filed where the game itself would file a
// purchase (wallet::ownWhereItGoes, reason "purchased"), so it shows in the game's own wardrobe and stays.
#include "kerosene.h"

#include <algorithm>

namespace homes {  // homes.cpp: Vice Living's money (pocket cash first, then BuckMe)
bool payFor(int64_t price, std::string* how);
std::string cantAfford(int64_t price);  // homes.cpp: why a price can't be paid now, "" if it can
void refundTo(int64_t amount);
std::string moneyText(int64_t v);
void wardrobeBought(bool male, uint32_t id);  // it waits at the wardrobe at home, to be put on there
}

namespace clothes {
namespace {
struct Item { std::string cat, label; uint32_t id = 0; char who = 0; int price = 0; };
std::vector<Item> g_items;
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
        // Jason's pieces of the game's women's aisles are men's leggings, briefs and sports tops: named for what they are (2026-12-19)
        if (it.who == 'M' && it.cat == "Bikini Bottoms & Leggings") it.cat = "Leggings & Briefs";
        else if (it.who == 'M' && it.cat == "Bras & Bikini Tops") it.cat = "Sports Tops";
        if (it.id && (it.who == 'M' || it.who == 'F') && it.price > 0) g_items.push_back(it);
    }
    // The list for the phone, written once (it never changes while the game runs): i item, n name, c category, w who, p price
    std::string s = "[";
    for (size_t i = 0; i < g_items.size(); ++i)
        s += util::fmt("%s{\"i\":\"%08X\",\"n\":%s,\"c\":%s,\"w\":\"%c\",\"p\":%d}", i ? "," : "", g_items[i].id, phone::js(g_items[i].label).c_str(),
                       phone::js(g_items[i].cat).c_str(), g_items[i].who, g_items[i].price);
    util::writeFile(util::dataDir() + L"phone\\clothes.json", s + "]");
    util::log("clothes: %zu pieces for sale", g_items.size());
}
const Item* find(uint32_t id) {
    for (const Item& it : g_items) if (it.id == id) return &it;
    return nullptr;
}
// 'M' playing Jason, 'F' Lucia, 0 someone else
char playing() {
    const uint64_t m = game::modelOf(game::basePed());
    return m == kJasonModel ? 'M' : m == kLuciaModel ? 'F' : 0;
}
const char* leadName(char who) { return who == 'M' ? "Jason" : "Lucia"; }

void buy(uint32_t id) {
    jobs::post("buy clothes", [id] {
        const Item* it = find(id);
        if (!it) return util::notify("That piece isn't in the shop");
        const Item item = *it;
        const char now = playing();
        if (now != item.who) return util::notify("%s is for %s: play as %s to buy it", item.label.c_str(), leadName(item.who), leadName(item.who));
        const Ped ped = game::basePed();
        if (wallet::ownsIt(ped, item.id) == 1) return util::notify("%s is in %s's wardrobe already", item.label.c_str(), leadName(item.who));
        std::string how;
        if (!homes::payFor(item.price, &how)) return util::notify("%s", how.c_str());
        std::string why;
        int r = 0;
        for (int go = 0; go < 2 && r != 1 && r != 2; ++go) {  // "isn't ready yet" right after another change
            r = wallet::ownWhereItGoes(ped, item.id, &why, util::joaat("purchased"));
            if (r != 1 && r != 2) WAIT(300);
        }
        bool there = false;
        for (int i = 0; i < 20 && !there; ++i) { WAIT(i ? 100 : 0); there = wallet::ownsIt(ped, item.id) == 1; }
        if (!there) {
            homes::refundTo(item.price);
            util::log("clothes: %08X %s not filed (%d): %s", item.id, item.label.c_str(), r, why.c_str());
            return util::notify("%s couldn't be added (%s): your %s is back in BuckMe", item.label.c_str(), why.empty() ? "the game said no" : why.c_str(),
                                homes::moneyText(item.price).c_str());
        }
        util::log("clothes: bought %08X %s for %d", item.id, item.label.c_str(), item.price);
        homes::wardrobeBought(item.who == 'M', item.id);
        util::notify("%s is in %s's wardrobe (%s, %s). Put it on at a wardrobe at home, or in a clothes store", item.label.c_str(), leadName(item.who),
                     homes::moneyText(item.price).c_str(), how.c_str());
    });
}
}  // namespace

// The photo studio's list (phone.cpp): every piece, with who it fits and its category.
int count() { if (!g_loaded) load(); return int(g_items.size()); }
bool itemAt(int i, uint32_t* id, char* who, std::string* cat) {
    if (!g_loaded) load();
    if (i < 0 || size_t(i) >= g_items.size()) return false;
    *id = g_items[size_t(i)].id, *who = g_items[size_t(i)].who, *cat = g_items[size_t(i)].cat;
    return true;
}
std::string phoneJson() {
    if (!g_loaded) load();
    const char who = playing();
    return util::fmt("\"clothesWho\":\"%s\",\"clothesCount\":%zu", who ? std::string(1, who).c_str() : "", g_items.size());
}
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    const uint32_t item = uint32_t(strtoul(id.c_str(), nullptr, 16));
    const Item* it = find(item);
    if (!it) return "No such piece";
    if (act == "buy") {
        const std::string no = homes::cantAfford(it->price);
        if (!no.empty()) return no;
        buy(item);
        return "Buying " + it->label;
    }
    return "Unknown request";
}
// Dev commands (ViceLiving\command.txt "clothes ..."): buy ITEM, owns ITEM, count
std::string lab(const std::string& sub, const std::string& arg) {
    if (!g_loaded) load();
    if (sub == "count") return util::fmt("%zu pieces, playing %c", g_items.size(), playing() ? playing() : '?');
    const uint32_t item = uint32_t(strtoul(arg.c_str(), nullptr, 16));
    if (sub == "buy") { const Item* it = find(item); if (!it) return "no such piece"; buy(item); return "buying " + it->label; }
    if (sub == "owns") return util::fmt("%08X: owns %d", item, wallet::ownsIt(game::basePed(), item));
    return "clothes count | buy ITEM | owns ITEM";
}
}  // namespace clothes
