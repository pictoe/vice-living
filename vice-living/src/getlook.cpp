// Vice Living - Get the Look (v1.22, 2026-12-25). Somebody in the street wears something you like: the Boutique looks round you and
// says which of it can be yours. The game keeps what a person has on as items of its own list; a piece is found in the shop by its
// item, else by the piece it's made from (the game makes a colour of its own for some people), else by the same shape in the
// nearest colour. What the shop has nothing like is left out, and said.
#include "kerosene.h"
#include "fitting.h"
#include "getlook.h"
#include "ownclothes.h"
#include "parts.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>

namespace phone { std::string js(const std::string& s); void touch(); }

namespace getlook {
namespace {
// The body each model is built on, from the game's ped data (Kerosene's list): m, f, M / F (big), b (bodybuilder), k, i (a child), 0 not known.
struct BodyRow { uint32_t hash; char body; int scale; };
const BodyRow kBodies[] = {
#include "ped_bodies.inc"
};
char bodyOf(uint64_t model) {
    const models::Model* m = models::find(models::PEDS, model);
    if (!m) return 0;
    const uint32_t h = util::joaat(m->name.c_str());
    const BodyRow* end = kBodies + sizeof(kBodies) / sizeof(kBodies[0]);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    return r != end && r->hash == h ? r->body : 0;
}
struct Sell { uint32_t id = 0, parent = 0; own::Paints looks; };
struct Index { std::atomic<bool> stale{true}; std::unordered_map<uint32_t, std::vector<Sell>> byShape; std::unordered_map<uint32_t, bool> has; };
Index g_index[2];                  // Jason's, Lucia's; only the job touches them
std::atomic<int> g_jobs{0};
struct Someone { std::string who; float far_ = 0; bool front = false; int all = 0; std::vector<uint32_t> ids; std::string how, same; };
std::mutex g_mx;
std::vector<Someone> g_near;
int g_seq = 0;
char g_for = 0;

Index& index(char who) {
    Index& x = g_index[who == 'F'];
    if (!x.stale) return x;
    x.stale = false;
    x.byShape.clear(), x.has.clear();
    const double t = util::now();
    int n = 0;
    for (const fitting::Piece& p : fitting::pieces(who)) {
        if (p.dist > 0 || p.cat == "Originals" || (p.cat.size() > 7 && p.cat.compare(p.cat.size() - 7, 7, ", Salon") == 0)) continue;
        const std::vector<uint32_t> line = own::lineOf(p.id);
        if (line.empty()) continue;  // the game's list hasn't got it
        x.byShape[line.back()].push_back({p.id, line.size() > 1 ? line[1] : 0, own::paintsOf(p.id)});
        x.has[p.id] = true;
        if (++n % 150 == 0) WAIT(0);
    }
    util::log("get the look: %d pieces of %s's by %zu shapes (%.0f ms)", n, who == 'M' ? "Jason" : "Lucia", x.byShape.size(), (util::now() - t) * 1000);
    return x;
}
int apart(int a, int b) {  // how different two colours look, 0 to about 765
    if (a < 0 || b < 0) return a == b ? 0 : 250;
    const int r = (a >> 16 & 255) - (b >> 16 & 255), g = (a >> 8 & 255) - (b >> 8 & 255), c = (a & 255) - (b & 255), m = ((a >> 16 & 255) + (b >> 16 & 255)) / 2;
    return int(std::sqrt(double((512 + m) * r * r / 256 + 4 * g * g + (767 - m) * c * c / 256)));
}
// How different a piece of the shop looks from theirs: the cut, a print or none, the colours, the fabric.
int unlike(const own::Paints& a, const std::vector<uint32_t>& line, const Sell& s) {
    const own::Paints& b = s.looks;
    int d = (line.size() > 1 && line[1] == s.parent) || std::count(line.begin(), line.end(), s.id) ? 0 : 130;
    if (!a.print != !b.print) d += 170;
    else if (a.print && a.print != b.print) d += 60;
    if (a.main >= 0 || b.main >= 0) d += (apart(a.main, b.main) * 7 + apart(a.second, b.second) * 3) / 10;
    else if (a.palette != b.palette) d += 200;
    else for (int k = 0; k < 3; ++k) d += std::min(60, std::abs(int(a.tint >> (8 * k) & 255) - int(b.tint >> (8 * k) & 255)));
    if (a.weave >= 0 && b.weave >= 0) d += apart(a.weave, b.weave) * 6 / 10;  // denim's wash
    else if ((a.weave < 0) != (b.weave < 0)) d += 110;                        // plain cloth isn't lace or denim
    return d + (a.fabric == b.fabric ? 0 : 30);
}
// The shop's piece for one of theirs; how: '=' that very one, '^' as good as, '~' much like it, '-' its shape in another colour, 0 none
uint32_t match(const Index& x, uint32_t item, char* how) {
    *how = 0;
    if (x.has.count(item)) return *how = '=', item;
    const std::vector<uint32_t> line = own::lineOf(item);
    if (line.empty()) return 0;
    const auto s = x.byShape.find(line.back());
    if (s == x.byShape.end()) return 0;
    const own::Paints c = own::paintsOf(item);
    const Sell* best = nullptr;
    int least = 1 << 20;
    for (const Sell& q : s->second) {
        const int d = unlike(c, line, q);
        if (d < least) least = d, best = &q;
    }
    if (!best) return 0;
    *how = least <= 40 ? '^' : least < 200 ? '~' : '-';
    return best->id;
}
}  // namespace

void stale() { g_index[0].stale = g_index[1].stale = true; }
void scan() {
    if (g_jobs) return;
    jobs::post("Looking round", [mark = parts::counted(g_jobs)] {
        const char who = fitting::playing();
        std::vector<Someone> out;
        const Ped me = game::me();
        if (who && game::exists(me)) {
            const Index& shop = index(who);
            const Vector3 c = game::coords(me);
            const float hd = game::heading(me);
            for (const Ped& p : game::nearbyPeds(20.f, 30)) {
                if (p == me || !game::exists(p)) continue;
                const uint64_t model = game::modelOf(p);
                const char body = bodyOf(model);
                if (!body || body == 'k' || body == 'i') continue;  // an animal, somebody unknown; and nobody looks at a child's clothes
                std::vector<metaped::Worn> is;
                if (!metaped::worn(p, &is)) continue;  // (an animal)
                Someone s;
                // Underwear under something isn't part of the look, whether the shop has that something or not.
                static const uint32_t kUndies = util::joaat("undies"), kBras = util::joaat("bras");
                const auto wears = [&](std::initializer_list<const char*> l) {
                    return std::any_of(l.begin(), l.end(), [&](const char* c) { return std::any_of(is.begin(), is.end(), [h = util::joaat(c)](const metaped::Worn& w) { return w.item && w.cat == h; }); });
                };
                const bool legs = wears({"pants", "shorts", "cycling", "skirts", "dress", "costume"}), top = wears({"tshirts", "tanktops", "shirts", "sweatshirts", "hoodies", "dress", "costume"});
                std::vector<std::pair<uint32_t, char>> got;
                for (const metaped::Worn& w : is) {
                    if (!w.item || metaped::hair(w.cat) || !metaped::listable(w.cat) || (w.cat == kUndies && legs) || (w.cat == kBras && top)) continue;
                    char how = 0;
                    const uint32_t id = match(shop, w.item, &how);
                    ++s.all, s.how += how ? how : '.';
                    if (id) got.push_back({id, how == '~' ? '1' : how == '-' ? '0' : '2'});
                }
                if (!s.all) continue;
                for (const auto& g : got) s.ids.push_back(g.first);
                s.ids = wardrobe::together(s.ids);  // (those that go on you together)
                for (uint32_t id : s.ids) s.same += std::find_if(got.begin(), got.end(), [id](const auto& g) { return g.first == id; })->second;
                const Vector3 at = game::coords(p);
                s.far_ = game::dist(c, at);
                const float dx = at.x - c.x, dy = at.y - c.y, along = -std::sin(hd) * dx + std::cos(hd) * dy;
                s.front = along > 0 && along > 0.8f * std::hypot(dx, dy);
                s.who = model == 0xFBF1DAE41545B75Dull ? "Jason" : model == 0x6B13B6B43F959856ull ? "Lucia" : PED::IS_PED_MALE(p) ? "Man" : "Woman";
                out.push_back(s);
                WAIT(0);
            }
            // the one in front of you first, then the nearest; those with a single thing for you last
            const auto rank = [](const Someone& s) { return s.far_ - (s.front ? 6.f : 0.f) + (s.ids.size() < 2 ? 100.f : 0.f); };
            std::stable_sort(out.begin(), out.end(), [&](const Someone& a, const Someone& b) { return rank(a) < rank(b); });
        }
        {
            std::lock_guard<std::mutex> l(g_mx);
            g_near = out, ++g_seq, g_for = who;
        }
        size_t some = 0;
        for (const Someone& s : out) some += !s.ids.empty();
        util::log("get the look: %zu people near, %zu with something of yours to buy", out.size(), some);
        phone::touch();
    });
}
std::string json() {
    std::lock_guard<std::mutex> l(g_mx);
    std::string s = util::fmt("\"looks\":{\"seq\":%d,\"who\":\"%s\",\"near\":[", g_seq, g_for == 'M' ? "M" : g_for == 'F' ? "F" : "");
    int n = 0;
    for (const Someone& p : g_near) {
        if (p.ids.empty() || n >= 12) continue;
        std::string ids;
        for (uint32_t id : p.ids) ids += util::fmt("%s\"%08X\"", ids.empty() ? "" : ",", id);
        s += util::fmt("%s{\"n\":%s,\"d\":%d,\"f\":%d,\"t\":%d,\"s\":\"%s\",\"p\":[%s]}", n++ ? "," : "", phone::js(p.who).c_str(), std::max(1, int(p.far_ + 0.5f)), p.front ? 1 : 0, p.all, p.same.c_str(), ids.c_str());
    }
    return s + "]}";
}
// look scan | look list: who was near, and how each piece was found ("look raw": everybody's own items, for the tools)
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "scan") { scan(); return "looking round"; }
    if (sub == "raw") {
        std::string s;
        for (const Ped& p : game::nearbyPeds(arg.empty() ? 20.f : float(atof(arg.c_str())), 60)) {
            std::vector<metaped::Worn> is;
            if (p == game::me() || !game::exists(p) || !metaped::worn(p, &is)) continue;
            const char body = bodyOf(game::modelOf(p));
            if (!body || body == 'k' || body == 'i') continue;
            s += util::fmt("%016llX|%c|%d|", (unsigned long long)game::modelOf(p), body, metaped::bodyGender(p));
            const Index& shop = index(body == 'f' || body == 'F' ? 'F' : 'M');
            for (const metaped::Worn& w : is) {
                if (!w.item || !metaped::listable(w.cat)) continue;
                char how = 0;
                const uint32_t id = metaped::hair(w.cat) ? 0 : match(shop, w.item, &how);
                s += util::fmt("%08X:%08X:%08X:%c ", w.item, w.cat, id, metaped::hair(w.cat) ? 'h' : how ? how : '.');
            }
            s += "\n";
        }
        if (FILE* f = _wfopen((util::dataDir() + L"looks-raw.txt").c_str(), L"ab")) fwrite(s.data(), 1, s.size(), f), fclose(f);
        return util::fmt("%zu people written", size_t(std::count(s.begin(), s.end(), '\n')));
    }
    if (sub == "why") {  // look why ITEM: a piece's line, colours, and the shop's pieces of its shape (tests)
        const uint32_t id = uint32_t(strtoul(arg.c_str(), nullptr, 16));
        const std::vector<uint32_t> line = own::lineOf(id);
        std::string s = "line";
        for (uint32_t x : line) s += util::fmt(" %08X", x);
        if (line.empty()) return s;
        const own::Paints mine = own::paintsOf(id);
        s += util::fmt(" | #%06X #%06X weave %06X print %08X fabric %08X palette %08X tint %08X", mine.main < 0 ? 0xBAD : unsigned(mine.main), mine.second < 0 ? 0xBAD : unsigned(mine.second), mine.weave < 0 ? 0xBAD : unsigned(mine.weave), mine.print, mine.fabric, mine.palette, mine.tint);
        for (const Index& x : g_index) if (const auto q = x.byShape.find(line.back()); q != x.byShape.end()) {
            s += util::fmt(" | %zu of its shape:", q->second.size());
            int n = 0;
            std::vector<Sell> v = q->second;
            const own::Paints me = own::paintsOf(id);
            std::sort(v.begin(), v.end(), [&](const Sell& a, const Sell& b) { return unlike(me, line, a) < unlike(me, line, b); });
            for (const Sell& y : v) if (++n <= 8) s += util::fmt(" %08X^%08X#%06X print %08X: %d", y.id, y.parent, y.looks.main < 0 ? 0xFFFFFFu : unsigned(y.looks.main), y.looks.print, unlike(me, line, y));
        }
        return s + " | " + own::about(id);
    }
    if (sub == "go") {  // look go [N] [m|f]: before the Nth nearest grown-up on foot, face to face, and they stand still for half a minute (tests)
        int n = atoi(arg.c_str());
        const char only = arg.find('m') != std::string::npos ? 'm' : arg.find('f') != std::string::npos ? 'f' : 0;
        for (const Ped& p : game::nearbyPeds(150.f, 100)) {
            const char body = game::exists(p) ? bodyOf(game::modelOf(p)) : 0;
            if (!body || body == 'k' || body == 'i' || (only && body != only) || p == game::me() || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || n-- > 0) continue;
            const Vector3 c = game::coords(p);
            const float h = game::heading(p);
            TASK::TASK_STAND_STILL(p, 30000);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(c.x - std::sin(h) * 2.2f, c.y + std::cos(h) * 2.2f, c.z), FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(game::me(), h + 3.14159265f);
            return util::fmt("before %016llX (%c) at %.1f %.1f %.1f", (unsigned long long)game::modelOf(p), body, c.x, c.y, c.z);
        }
        return "nobody";
    }
    std::lock_guard<std::mutex> l(g_mx);
    std::string s = util::fmt("%zu near:", g_near.size());
    for (const Someone& p : g_near) s += util::fmt(" %s %.0f m%s %zu/%d %s;", p.who.c_str(), p.far_, p.front ? " in front" : "", p.ids.size(), p.all, p.how.c_str());
    return s;
}
}  // namespace getlook
