// Vice Living - Clothes (2026-12-16): the Boutique phone app sells the game's whole wardrobe catalogue, the pieces no
// store stocks included, straight into the wardrobe of the lead you're playing. The list is ViceLiving\clothes.txt
// (category|item|label|M or F|price; made by character-creator\tools\clothes_data.py from the game's catalog_sp: an
// item's type gives its category, the body it fits Jason or Lucia). A piece is filed where the game itself would file a
// purchase (wallet::ownWhereItGoes, reason "purchased"), so it shows in the game's own wardrobe and stays.
#include "kerosene.h"
#include "fitting.h"
#include "ownclothes.h"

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
struct Item { std::string cat, label; uint32_t id = 0; char who = 0; int price = 0; bool own = false; std::string about; };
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
    for (const own::Piece& p : own::pieces()) g_items.push_back({p.group.empty() ? "Accessories" : p.group, p.name, p.id, p.who, p.price, true, p.about});
    // The list for the phone, written once (again when the packs' pieces are in): i item, n name, c category, w who, p price,
    // o 1 and d its line for a piece from a clothes pack
    std::string s = "[";
    for (size_t i = 0; i < g_items.size(); ++i)
        s += util::fmt("%s{\"i\":\"%08X\",\"n\":%s,\"c\":%s,\"w\":\"%c\",\"p\":%d%s}", i ? "," : "", g_items[i].id, phone::js(g_items[i].label).c_str(),
                       phone::js(g_items[i].cat).c_str(), g_items[i].who, g_items[i].price, g_items[i].own ? (",\"o\":1,\"d\":" + phone::js(g_items[i].about)).c_str() : "");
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
// The game's own pieces the lead you play has, of those in the shop (v1.21: "Put On" on a piece that's yours): read from the
// wardrobe once a minute, when you change leads and after buying something.
std::vector<uint32_t> g_mine;
double g_mineAt = 0;
const std::vector<uint32_t>& mine() {
    static char who = 0;
    const char now = playing();
    if (now && (now != who || g_mineAt == 0 || util::now() - g_mineAt > 60)) {
        wardrobe::Contents c;
        std::string why;
        const double t = util::now();
        if (wardrobe::load(game::basePed(), &c, &why, now == 'M' ? 1 : 0)) {
            g_mine.clear();
            for (const wardrobe::Owned& o : c.items) g_mine.push_back(o.item);
            std::sort(g_mine.begin(), g_mine.end());
            if (now != who || g_mineAt == 0) util::log("clothes: %zu pieces in %s's wardrobe (%.1f ms)", g_mine.size(), now == 'M' ? "Jason" : "Lucia", (util::now() - t) * 1000);
        } else if (now != who) g_mine.clear(), util::log("clothes: %s's wardrobe couldn't be read: %s", now == 'M' ? "Jason" : "Lucia", why.c_str());
        who = now, g_mineAt = util::now();
    }
    return g_mine;
}
bool isMine(uint32_t id) { const auto& v = mine(); return std::binary_search(v.begin(), v.end(), id); }
const char* leadName(char who) { return who == 'M' ? "Jason" : "Lucia"; }

void buy(uint32_t id) {
    jobs::post("buy clothes", [id] {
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
        g_mineAt = 0;
        if (fitting::on()) {
            fitting::bought(item.id);
            return util::notify("%s is in %s's wardrobe (%s, %s)", item.label.c_str(), leadName(item.who), homes::moneyText(item.price).c_str(), how.c_str());
        }
        util::notify("%s is in %s's wardrobe (%s, %s). Put it on from its page in the Boutique, or at a wardrobe", item.label.c_str(), leadName(item.who),
                     homes::moneyText(item.price).c_str(), how.c_str());
    });
}
}  // namespace

void ownListChanged() { load(); }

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
    std::string mine, on;
    for (const Item& it : g_items) {
        if (!it.own) {
            if (it.who == who && isMine(it.id)) mine += util::fmt("%s\"%08X\"", mine.empty() ? "" : ",", it.id);
            continue;
        }
        if (own::owns(it.id)) mine += util::fmt("%s\"%08X\"", mine.empty() ? "" : ",", it.id);
        if (own::wears(it.id)) on += util::fmt("%s\"%08X\"", on.empty() ? "" : ",", it.id);
    }
    return "\"clothesWho\":\"" + (who ? std::string(1, who) : std::string()) + "\",\"clothesCount\":" + std::to_string(g_items.size()) + ",\"clothesMine\":[" + mine + "],\"clothesOn\":[" + on + "]";  // (fmt would cut a long list)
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
    if (act == "try") {  // the fitting room (fitting.cpp)
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        return fitting::ask(item);
    }
    if (act == "wear" && !it->own) {  // one of the game's own that's in the wardrobe
        if (playing() != it->who) return it->label + " is " + leadName(it->who) + "'s: play as " + leadName(it->who);
        if (!isMine(item)) return it->label + " isn't yours yet";
        wardrobe::wearItem(game::me(), item);
        return "Putting on " + it->label;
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
    const uint32_t item = uint32_t(strtoul(arg.c_str(), nullptr, 16));
    if (sub == "buy") { const Item* it = find(item); if (!it) return "no such piece"; buy(item); return "buying " + it->label; }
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
        Piece p{it.id, it.own ? "Originals" : it.cat, it.label, it.label, "", it.price, it.cat};
        const size_t a = it.label.rfind(" (");  // "Bucket Hat (Black Woven)": the piece, and its colour
        if (!it.own && a != std::string::npos && a > 0 && it.label.back() == ')') p.design = it.label.substr(0, a), p.colour = it.label.substr(a + 2, it.label.size() - a - 3);
        v.push_back(p);
    }
    return v;
}
char playing() { return clothes::playing(); }
bool owns(uint32_t id) { return own::isOwn(id) ? own::owns(id) : clothes::isMine(id); }
void buy(uint32_t id) { clothes::buy(id); }
}  // namespace fitting
