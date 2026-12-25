// face.cpp: a lead with no head gets their own back (v1.21).
// A face picked in the Character Creator (or Kerosene's creator) isn't in the game's save, but the face it replaced is gone from
// it. So with the creator removed, or the save opened in another install, Jason or Lucia load as hair, eyes and teeth
// (seen 2026-12-24 in a fresh install). The creator puts a picked face on within seconds: this waits for it first.
#include "kerosene.h"
#include "face.h"
#include "parts.h"
#include "story.h"

#include <algorithm>

namespace face {
namespace {
constexpr uint64_t kLead[2] = {0xFBF1DAE41545B75Dull, 0x6B13B6B43F959856ull};  // Jason, Lucia
constexpr uint32_t kOwn[2] = {0x1FFA54DC, 0xDA41B1AE};                          // their own heads
constexpr uint32_t kHeads[] = {0x378AD10C, 0xC43CD230, 0x61326BC9};            // heads (alt, proxy)
constexpr uint32_t kWhole[] = {0xAC82AD6B, 0x20AAFA4D, 0x5E03C64B};            // a whole body, head and all (alt, proxy)
bool g_busy = false;

int leadOf(const Ped& p) {
    const uint64_t m = game::modelOf(p);
    return m == kLead[0] ? 0 : m == kLead[1] ? 1 : -1;
}
bool in(uint32_t c, const uint32_t (&a)[3]) { return std::find(std::begin(a), std::end(a), c) != std::end(a); }
// 1: a head is there; 0: none; -1: can't tell (nothing read yet, or a costume that is the whole body)
int headOn(const Ped& p, int* pieces) {
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w) || w.size() < 10) return -1;
    if (pieces) *pieces = int(w.size());
    for (const metaped::Worn& x : w) if (in(x.cat, kHeads)) return 1;
    for (const metaped::Worn& x : w) if (in(x.cat, kWhole)) return -1;
    return 0;
}
void putBack(Ped p, int who) {  // worker fiber
    metaped::PieceKey k;
    std::string why;
    if (!metaped::pieceKey(p, kOwn[who], &k, &why)) return util::log("face: %s's own head: %s", who ? "Lucia" : "Jason", why.c_str());
    k.hi = (k.hi & ~0x00FF0000u) | 0x000F0000u;  // at every distance
    for (int i = 0; i < 80 && game::exists(p) && metaped::pieceLoaded(k) != 1; ++i) {
        if (i % 10 == 0) metaped::requestPiece(k);
        WAIT(100);
    }
    if (!game::exists(p) || headOn(p, nullptr) != 0) return;
    metaped::wearPiece(p, k);
    for (int i = 0; i < 30 && headOn(p, nullptr) != 1; ++i) WAIT(50);
    util::log("face: %s had no head: their own is %s", who ? "Lucia" : "Jason", headOn(p, nullptr) == 1 ? "back on" : "still not on");
}
}  // namespace

void tick(double now) {
    static double next = 0, since = 0;
    static Ped last;
    static int tries = 0;
    if (now < next || g_busy) return;
    next = now + 2.0;
    const Ped p = game::me();
    const int who = leadOf(p);
    if (who < 0 || !game::exists(p) || !(p == game::basePed()) || story::on() || ENTITY::IS_ENTITY_DEAD(p) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        since = 0;
        return;
    }
    if (!(p == last)) last = p, since = 0, tries = 0;
    if (headOn(p, nullptr) != 0) { since = 0; return; }
    if (!since) { since = now; return; }
    if (now - since < 12 + tries * 20 || tries >= 4) return;
    ++tries;
    jobs::post("Your own face", [p, who, mark = parts::held(g_busy)] { putBack(p, who); });
}
std::string lab(const std::string& sub, const std::string&) {
    const Ped p = game::me();
    int n = 0;
    const int h = headOn(p, &n);
    if (sub == "off") {  // (testing) takes the head off, as in such a save
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w);
        for (const metaped::Worn& x : w) if (in(x.cat, kHeads)) metaped::removeItem(p, x.item, nullptr);
        return "the head is off";
    }
    const int who = leadOf(p);
    std::vector<metaped::Worn> w;
    metaped::worn(p, &w);
    bool own = false;
    for (const metaped::Worn& x : w) if (in(x.cat, kHeads) && who >= 0 && x.item == kOwn[who]) own = true;
    return util::fmt("head %d, %d pieces, %s", h, n, own ? "their own" : "somebody else's or none");
}
}  // namespace face
