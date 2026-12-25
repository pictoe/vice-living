// The Boutique's fitting room (v1.21): "Try It On" on a piece's page puts it on you, with the camera in front of you, before
// you pay for it. Left / right: the next piece; up / down: the next kind; V (right stick): the next colour; the mouse or the
// right stick walks round you. What you wore goes back on when you leave; a piece you bought here stays on.
// The piece goes on the body only (the photo studio's way), never into the wardrobe, so a game closed in the middle of it
// leaves nothing behind: the next load dresses you from the wardrobe.
#include "kerosene.h"
#include "parts.h"
#include "fitting.h"
#include "keys.h"
#include "ownclothes.h"
#include "story.h"

#include <algorithm>
#include <atomic>

namespace homes {
std::string moneyText(int64_t v);
std::string cantAfford(int64_t price);
bool otherMenusUp();                                     // Kerosene's or the Character Creator's menu is open
bool sightClear(const Vector3& a, const Vector3& b);     // nothing solid between them
std::string keyFor(const char* pad, const char* keyboard);  // the name of a button on the device you used last
bool busyHere();                                         // Rearrange House is on, or you're carrying a piece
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
std::atomic<bool> g_on{false};
int g_cam = -1;
float g_yaw = 0, g_dist = 1.7f, g_z = 1.25f;  // where the camera stands round you (from the front), how far, at what height
float g_facing = 0;           // the way you face
Ped g_ped{};                  // the one trying things on: a switch in here must not dress the other lead
int g_health = 0;
Vector3 g_lastGp{};
bool g_haveGp = false, g_confirm = false;
double g_confirmAt = 0, g_applyAt = 0, g_msgAt = 0, g_leftAt = 0, g_last = 0;
std::string g_msg;
std::vector<metaped::Worn> g_was;  // what you came in with
std::atomic<int> g_jobs{0};
std::atomic<uint32_t> g_shown{0};  // the piece on you now (0: your own clothes)
uint32_t g_asked = 0;              // the piece last sent to the dresser
std::atomic<uint32_t> g_wont{0};   // the piece that was tried and wouldn't go on
std::vector<uint32_t> g_bought;    // bought in here: they stay on
std::vector<int> g_presses;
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
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    util::log("fitting: the mod was reloaded in the fitting room: out of it, dressed from the wardrobe");
    if (p == game::me() && !ENTITY::IS_ENTITY_DEAD(p)) jobs::post("Your own clothes", [] { wardrobe::dressFromWardrobe(true); });
}
bool same(const metaped::Worn& a, const metaped::Worn& b) { return a.item == b.item && a.cat == b.cat; }
bool has(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& p) { return p.item == item; }); }

// Worker: you wear what you came in with again. What's on you now that wasn't: off (or replaced by yours, which goes on).
bool ownClothesBack(const Ped& me) {
    for (int go = 0; go < 3; ++go) {
        std::vector<metaped::Worn> is;
        if (!metaped::worn(me, &is)) return false;
        std::vector<uint32_t> missing, extra;
        for (const metaped::Worn& p : g_was) if (p.item && !has(is, p.item)) missing.push_back(p.item);
        for (const metaped::Worn& p : is) if (p.item && !has(g_was, p.item)) extra.push_back(p.item);
        if (missing.empty() && extra.empty()) return true;
        for (uint32_t id : missing) wardrobe::wearOnNow(me, id);
        for (uint32_t id : extra) if (wardrobe::isOnNow(me, id)) wardrobe::takeOffNow(me, id);
        WAIT(50);
    }
    std::vector<metaped::Worn> is;
    metaped::worn(me, &is);
    return std::all_of(g_was.begin(), g_was.end(), [&](const metaped::Worn& p) { return !p.item || has(is, p.item); });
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
    g_asked = id, g_applyAt = 0;
    jobs::post("Trying it on", [id, name, mark = parts::counted(g_jobs)] {
        const Ped me = game::me();
        if (game::exists(me) && me == g_ped) {
            if (!ownClothesBack(me)) util::log("fitting: your own clothes didn't all go back on before %08X", id);
            bool ok = has(g_was, id);
            if (!ok && wardrobe::wearOnNow(me, id)) {  // (read from the body itself: leggings and briefs count as its lower half, which isOnNow leaves out)
                std::vector<metaped::Worn> is;
                ok = metaped::worn(me, &is) && has(is, id);
            }
            g_shown = ok ? id : 0;
            util::log("fitting: %08X %s %s", id, name.c_str(), ok ? "is on" : "didn't go on");
            if (!ok) g_wont = id, say("That one won't go on you here");
        }
    });
}
void build(char who) {
    g_kinds.clear();
    for (const Piece& p : pieces(who)) {
        auto k = std::find_if(g_kinds.begin(), g_kinds.end(), [&](const Kind& x) { return x.name == p.cat; });
        if (k == g_kinds.end()) g_kinds.push_back({p.cat, {}}), k = g_kinds.end() - 1;
        auto d = std::find_if(k->designs.begin(), k->designs.end(), [&](const Design& x) { return x.name == p.design; });
        if (d == k->designs.end()) k->designs.push_back({p.design, {}}), d = k->designs.end() - 1;
        d->looks.push_back(p);
    }
    for (Kind& k : g_kinds) std::sort(k.designs.begin(), k.designs.end(), [](const Design& a, const Design& b) { return a.name < b.name; });
}
bool goTo(uint32_t id) {
    for (size_t k = 0; k < g_kinds.size(); ++k)
        for (size_t d = 0; d < g_kinds[k].designs.size(); ++d)
            for (size_t l = 0; l < g_kinds[k].designs[d].looks.size(); ++l)
                if (g_kinds[k].designs[d].looks[l].id == id) { g_kind = int(k), g_design = int(d), g_look = int(l); return true; }
    return false;
}
// How each part of the body is framed: the height looked at, and how far the camera stands back.
void frameFor(const std::string& cat, float* z, float* dist) {
    static const float kZ[] = {1.60f, 1.36f, 1.18f, 0.62f, 0.20f, 0.85f, 0.95f, 1.58f, 0.85f}, kD[] = {0.95f, 1.1f, 2.3f, 2.3f, 1.4f, 1.3f, 2.9f, 0.8f, 1.3f};
    const int part = std::clamp(phone::bodyPartOf(cat), 0, 8);
    *z = kZ[part], *dist = kD[part];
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
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) { util::notify("Lose the police first"); return false; }
    if (homes::busyHere()) { util::notify("Finish what you're doing with the furniture first"); return false; }
    if (ENTITY::IS_ENTITY_DEAD(me) || ENTITY::IS_ENTITY_IN_WATER(me) || PED::IS_PED_FALLING(me)) return false;
    build(who);
    if (!goTo(want)) { util::notify("That piece isn't %s's", who == 'M' ? "Jason" : "Lucia"); return false; }
    g_was.clear();
    if (!metaped::worn(me, &g_was) || g_was.empty()) { util::notify("Your clothes couldn't be read just now: try again in a moment"); return false; }
    g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
    if (g_cam < 0) { util::notify("The game made no camera for the fitting room"); return false; }
    // Which way to face: the way with the most room in front (a wall there would hide you), the way you look first.
    const Vector3 c = game::coords(me);
    float best = -1.f, hd = game::heading(me);
    for (int i = 0; i < 16; ++i) {
        const float a = game::heading(me) + float((i + 1) / 2) * (i % 2 ? 1.f : -1.f) * 0.3927f;
        float clear = 0;
        for (float r = 0.6f; r <= 3.4f; r += 0.4f) {
            const Vector3 to = game::vec(c.x - std::sin(a) * r, c.y + std::cos(a) * r, c.z + 0.35f);
            if (!homes::sightClear(game::vec(c.x, c.y, c.z + 0.35f), to)) break;
            clear = r;
        }
        if (clear > best + 0.3f) best = clear, hd = a;
        if (best >= 3.2f) break;
    }
    g_ped = me, g_health = ENTITY::GET_ENTITY_HEALTH(me);
    note(true);
    turnTo(me, hd);
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 500, TRUE, FALSE, 0);
    const Piece* p = chosen();
    frameFor(p ? p->group : "", &g_z, &g_dist);
    g_yaw = 0.25f, g_haveGp = false, g_confirm = false, g_presses.clear(), g_bought.clear(), g_shown = 0, g_asked = 0, g_msg.clear();
    g_on = true;
    own::hold(true);  // the keeper of the packs' pieces: nothing in here counts as put on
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
    const std::vector<uint32_t> keep = g_bought;
    // however the job ends, the mod looks after your clothes again
    const std::shared_ptr<void> held(nullptr, [](void*) { g_shown = 0, own::hold(false); });
    jobs::post("Your own clothes", [keep, who, held] {
        const Ped now = game::me();
        if (!(now == who) || !game::exists(now)) {  // someone else now: the game dresses the one you left when you're back
            return util::log("fitting: you're someone else now: nobody is dressed");
        }
        const bool back = !ENTITY::IS_ENTITY_DEAD(now) && ownClothesBack(now);
        util::log("fitting: your own clothes %s", back ? "are back on" : "didn't all go back on: dressed from the wardrobe");
        if (!back && !ENTITY::IS_ENTITY_DEAD(now)) wardrobe::dressFromWardrobe(true);
        g_shown = 0;
        for (uint32_t id : keep) own::isOwn(id) ? own::wear(id) : wardrobe::wearItem(game::me(), id);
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
        if (owns(p->id) || std::count(g_bought.begin(), g_bought.end(), p->id)) {  // yours: it stays on when you leave
            if (!std::count(g_bought.begin(), g_bought.end(), p->id)) g_bought.push_back(p->id);
            return say(p->name + " stays on when you leave");
        }
        if (g_shown != p->id) return say(g_wont == p->id ? "That one won't go on you here" : "One moment: it's going on");
        const std::string no = homes::cantAfford(p->price);
        if (!no.empty()) return say(no);
        if (!g_confirm) { g_confirm = true, g_confirmAt = util::now(); return; }
        if (util::now() - g_confirmAt < 0.3) return;
        g_confirm = false;
        buy(p->id);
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
    const bool yours = owns(p->id) || std::count(g_bought.begin(), g_bought.end(), p->id);
    drawRect(0.27f, 0.735f, 0.46f, 0.112f, 0x000000B4);
    drawText(util::fmt("%s      %d / %d", k.name.c_str(), g_design + 1, int(k.designs.size())).c_str(), 0.5f, 0.742f, 0.015f, 0xFFFFFFB0, 1);
    drawText(d.name.c_str(), 0.5f, 0.763f, 0.024f, 0xFFFFFFFF, 1);
    const std::string colour = p->colour.empty() ? std::string() : p->colour + (d.looks.size() > 1 ? util::fmt("  (%d of %d)", g_look + 1, int(d.looks.size())) : std::string()) + "      ";
    drawText((colour + (yours ? "Yours" : homes::moneyText(p->price))).c_str(), 0.5f, 0.795f, 0.018f, yours ? 0x9CC8F2FF : 0x9CF29CFF, 1);
    const auto K = [](const char* pad, const char* kb) { return homes::keyFor(pad, kb); };
    const std::string line = g_confirm ? K("A", "Enter") + ": buy it for " + homes::moneyText(p->price) + "      " + K("B", "R") + ": no"
                                       : K("A", "Enter") + (yours ? ": keep it on" : ": buy") + "      " + K("D-pad", "Arrows") + ": next piece, next kind      " +
                                             (d.looks.size() > 1 ? K("R3", "V") + ": color      " : "") + K("Right stick", "Mouse") + ": turn      " + K("B", "R") + ": leave";
    drawText(line.c_str(), 0.5f, 0.824f, 0.015f, g_confirm ? 0xFFE08CFF : 0xFFFFFFD0, 1);
    if (!g_msg.empty() && util::now() - g_msgAt < 3.0) {
        drawRect(0.30f, 0.08f, 0.40f, 0.04f, 0x000000A0);
        drawText(g_msg.c_str(), 0.5f, 0.088f, 0.018f, 0xFFFFFFFF, 1);
    }
}
}  // namespace

bool on() { return g_on; }
std::string ask(uint32_t id) {
    if (g_on) return "You're in the fitting room already";
    g_want = id, g_wantAt = util::now();
    return "Put the phone away to try it on";
}
void drop() { g_want = 0; }
void bought(uint32_t id) {  // clothes.cpp: paid for and filed
    if (!g_on) return;
    g_bought.push_back(id);
    say("It's yours, and it stays on");
}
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
bool frame(double now) {
    static bool first = true;
    if (first) first = false, leftOver();
    if (!g_on && now - g_leftAt < 0.5) blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV), keys::blockAll();  // the key that left isn't the game's too
    if (g_want && !g_on) {
        if (now - g_wantAt > 60.0) { g_want = 0; return false; }
        if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE)) {
            drawRect(0.30f, 0.08f, 0.40f, 0.04f, 0x000000A0);
            drawText(("Put the phone away (" + homes::keyFor("B", "R") + ") to try it on").c_str(), 0.5f, 0.088f, 0.018f, 0xFFFFFFFF, 1);
            return false;
        }
        if (!enter()) return false;
        g_last = now;
    }
    if (!g_on) return false;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) { leave("the game took over"); return false; }
    if (!(me == g_ped)) { leave("you're someone else now"); return false; }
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
    frameFor(p ? p->group : "", &z, &dist);
    g_z += (z - g_z) * 0.10f, g_dist += (dist - g_dist) * 0.10f;
    const Vector3 c = game::coords(me);
    const float ground = c.z - 1.0f, a = g_facing + g_yaw;
    const Vector3 at = game::vec(c.x, c.y, ground + g_z);
    float r = g_dist;
    const Vector3 dir = game::vec(-std::sin(a), std::cos(a), 0.12f);
    while (r > 0.6f && !homes::sightClear(at, game::vec(at.x + dir.x * (r + 0.15f), at.y + dir.y * (r + 0.15f), at.z + dir.z * r))) r -= 0.15f;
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
    if (sub == "leave") { leave("lab"); return "leaving"; }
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
