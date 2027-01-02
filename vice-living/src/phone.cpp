// Kerosene (local addition, 2026-12-15) - Phone.
//
// The game's own phone apps are compiled scripts with hashed names (data\ui\ui_content.rpf, the *.zscript files): no app
// can be added to them from a mod. So Kerosene draws its own phone (ui.cpp, drawPhone): a page marked `phone` and every
// page opened from it is shown as a phone screen, its rows as cards with a photo, a price and a line about them.
//
// Apps: Real Estate (homes.cpp), Cars (garage.cpp), Furniture (the furniture shop, homes.cpp), Businesses (businesses.cpp).
//
// The photos are taken in the game by the photo studio below (lab only): every car of the dealer and every piece of
// furniture is made in front of a scripted camera, every home is seen from a drone's height, every business from the
// street out front. Pictures go to Kerosene\phone\<cars|furniture|homes|biz>\ as JPEGs (the middle of the game window).

#include "backroom.h"
#include "night.h"
#include "market.h"
#include "auction.h"
#include "word.h"
#include "standing.h"
#include "addons.h"
#include <deque>
#include <fstream>
#include <iterator>
#include "kerosene.h"
#include "lang.h"
#include "worlds.h"
#include "backup.h"
namespace homes { int mine(); }
namespace biz { int mine(); }
namespace garage { int mine(); }
#include "prompts.h"
#include "getlook.h"
#include "cards.h"
#include "config.h"
#include "feelings.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

namespace clothes { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id);  // clothes.cpp
int count(); bool itemAt(int i, uint32_t* id, char* who, std::string* cat, bool* street); bool salonAt(int i, uint32_t* id, char* who, std::string* cat, float view[3]);
    bool outfitAt(int i, std::string* key, char* who, std::vector<uint32_t>* ids, bool* dress); }
namespace economy { int64_t savings(); std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // economy.cpp
namespace career { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // career.cpp (v1.24)
namespace dealer { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // dealer.cpp (v1.28)
namespace skies { std::string json(); }  // skies.cpp (v1.28)
namespace burglary { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // burglary.cpp (v1.28)
namespace cleaner { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // cleaner.cpp (v1.29)
namespace config { std::string json(); std::string act(const std::string& id); }  // config.cpp (v1.28)
namespace crime { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id); }  // crime.cpp (v1.24)
namespace pets { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id);  // pets.cpp
int kindCount(); bool kindAt(int i, std::string* model, uint64_t* key, std::string* cat); int coatsOf(int i); bool coatOn(const Ped& e, int coat); }
namespace garages { std::string phoneJson(); std::string phoneAct(const std::string& act, const std::string& id);  // garages.cpp
int count(); std::string idOf(int i); Vector3 nearOf(int i, int k); bool photoView(int i, bool find, Vector3* stand, Vector3* cam, Vector3* look); }

namespace needs { std::string phoneJson(); }
namespace homes { bool aboveView(int i, Vector3* stand, Vector3* cam, Vector3* look); void dropRearrangeWait(); bool fixersOn(); bool worldSeatsOn(); bool visitsOn(); bool voicesOn(); }
namespace fitting { void drop(); }
namespace biz { int64_t held(); }  // businesses.cpp: your savings
namespace bank { int64_t balance(); }  // bank.cpp: Leonida Account's balance, -1 without it
std::wstring anotherCopy();  // main.cpp: a second Vice Living in this game
namespace phone {
namespace {

int g_root = -1;
std::string g_clock = "12:00", g_money;
double g_nextStatus = 0;

// ---- photos: the middle of the game window, as a JPEG ----
HWND g_wnd = nullptr;
BOOL CALLBACK findWnd(HWND h, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    RECT r;
    GetClientRect(h, &r);
    if (r.right - r.left < 640) return TRUE;
    g_wnd = h;
    return FALSE;
}
bool gdiplus() {
    static bool tried = false, ok = false;
    static ULONG_PTR token = 0;
    if (!tried) {
        tried = true;
        Gdiplus::GdiplusStartupInput in;
        ok = Gdiplus::GdiplusStartup(&token, &in, nullptr) == Gdiplus::Ok;
    }
    return ok;
}
// 60% of the window's width at 16:9 in the middle (clear of the minimap in the corner), 480 x 270. It sat right of the middle while
// Kerosene drew its phone on the left; that phone is gone (2026-12-15), and the turn that made up for it left things at the edge.
constexpr int kCropX = 20, kCropW = 60;
// The game isn't DPI aware: with Windows scaling on, its window size reads scaled down while the screen copy is in real
// pixels, so the cut came from the upper left and the middle of the picture ended in its lower right corner (2026-12-15).
// This thread reads real pixels while it grabs.
struct RealPixels {
    using Fn = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
    Fn set = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"));
    DPI_AWARENESS_CONTEXT old = nullptr;
    RealPixels() { if (set) old = set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); }
    ~RealPixels() { if (set && old) set(old); }
};
int g_shotW = 480;  // the pictures' width; the sky studio takes them twice as big, to be cut out and made smaller
bool grab(const std::wstring& path, std::string* why) {
    RealPixels real;
    g_wnd = nullptr;
    EnumWindows(findWnd, 0);
    if (!g_wnd) return *why = "no game window", false;
    if (!gdiplus()) return *why = "GDI+ didn't start", false;
    RECT rc;
    GetClientRect(g_wnd, &rc);
    POINT tl{0, 0};
    ClientToScreen(g_wnd, &tl);
    const int sw = rc.right, sh = rc.bottom;
    const int cw = sw * kCropW / 100, ch = cw * 9 / 16, cx = sw * kCropX / 100, cy = (sh - ch) / 2;
    const int dw = g_shotW, dh = g_shotW * 9 / 16;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, dw, dh);
    HGDIOBJ old = SelectObject(mem, bmp);
    SetStretchBltMode(mem, HALFTONE);
    SetBrushOrgEx(mem, 0, 0, nullptr);
    if (GetForegroundWindow() == g_wnd) {
        StretchBlt(mem, 0, 0, dw, dh, screen, tl.x + cx, tl.y + cy, cw, ch, SRCCOPY | CAPTUREBLT);
    } else {
        HDC full = CreateCompatibleDC(screen);
        HBITMAP fb = CreateCompatibleBitmap(screen, sw, sh);
        HGDIOBJ fo = SelectObject(full, fb);
        PrintWindow(g_wnd, full, PW_CLIENTONLY | 0x2 /* PW_RENDERFULLCONTENT */);
        StretchBlt(mem, 0, 0, dw, dh, full, cx, cy, cw, ch, SRCCOPY);
        SelectObject(full, fo);
        DeleteObject(fb);
        DeleteDC(full);
    }
    int lit = 0;
    for (int k = 0; k < 25; ++k) lit += (GetPixel(mem, dw * (1 + k % 5) / 6, dh * (1 + k / 5) / 6) & 0xFFFFFF) > 0x101010;
    SelectObject(mem, old);
    bool ok = false;
    if (lit < 3) {
        *why = "the picture came out black";
    } else {
        Gdiplus::Bitmap b(bmp, nullptr);
        const CLSID jpeg = {0x557cf401, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        const GUID quality = {0x1d5be4b5, 0xfa4a, 0x452d, {0x9c, 0xdd, 0x5d, 0xb3, 0x51, 0x05, 0xe7, 0xeb}};
        Gdiplus::EncoderParameters ep;
        ULONG q = 86;
        ep.Count = 1;
        ep.Parameter[0].Guid = quality;
        ep.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
        ep.Parameter[0].NumberOfValues = 1;
        ep.Parameter[0].Value = &q;
        ok = b.Save(path.c_str(), &jpeg, &ep) == Gdiplus::Ok;
        if (!ok) *why = "the JPEG couldn't be written";
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return ok;
}

}  // namespace
std::wstring shopPhoto(const std::string& model) {  // (v1.26) an add-on's piece, where it was found
    const std::wstring to = util::dataDir() + L"phone\\furniture\\" + util::toWide(model) + L".jpg";
    CreateDirectoryW((util::dataDir() + L"phone\\furniture").c_str(), nullptr);
    std::string why;
    if (grab(to, &why)) return to;
    util::log("add-ons: no picture of %s: %s", model.c_str(), why.c_str());
    return L"";
}
namespace {
// ---- the photo studio (lab) ----
std::atomic<bool> g_stop{false};
bool g_on = false;
int g_cam = -1;
int g_done = 0, g_had = 0, g_failed = 0, g_left = 0;
std::string g_what;
struct Saved { Vector3 at{}; float heading = 0; int hh = 12, mm = 0; } g_saved;
util::Ini g_ini;

std::wstring iniPath() { return util::dataDir() + L"phone\\studio.ini"; }
std::wstring file(const std::string& rel) { return util::dataDir() + util::toWide(rel); }
void dirs() {
    for (const char* d : {"phone", "phone\\cars", "phone\\furniture", "phone\\homes", "phone\\biz", "phone\\icons", "phone\\clothes", "phone\\pets"})
        CreateDirectoryW(file(d).c_str(), nullptr);
}
// Cars and furniture: no passers-by or traffic while they're shot (beachgoers walked into the pictures, 2026-12-15).
bool g_quiet = false;
void quietFrame() {
    if (!g_quiet) return;
    static const bool ped = game::nativeOk(0x20E10293D13ADD21ull), scen = game::nativeOk(0x5E3FC76785AA9EBCull),
                      veh = game::nativeOk(0x03D84ECC9F9C8B14ull), rnd = game::nativeOk(0x6F1E15F3E06E2BBBull),
                      park = game::nativeOk(0xC729E2B501205689ull);
    if (ped) PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    if (scen) PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    if (veh) VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    if (rnd) VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    if (park) VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
}
// People already standing there (a group behind the spot stayed in every picture): hidden, never deleted (Lucia may be
// among them), and shown again when the studio ends.
std::vector<Ped> g_hidden;
void hidePeople() {
    for (const Ped& p : game::nearbyPeds(60.f, 64)) {
        if (!game::exists(p) || !ENTITY::IS_ENTITY_VISIBLE(p)) continue;
        if (std::any_of(g_hidden.begin(), g_hidden.end(), [&](const Ped& h) { return h.a == p.a && h.b == p.b; })) continue;
        ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
        g_hidden.push_back(p);
    }
}
void showPeople() {
    for (const Ped& p : g_hidden)
        if (game::exists(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    g_hidden.clear();
}
void wait(double s) {
    const double end = util::now() + s;
    while (util::now() < end) { quietFrame(); WAIT(0); }
}
bool stopNow() {
    if (g_stop) return true;
    if (ui::anyInputHeld()) {  // you picked up the controller: the game is yours again
        util::log("phone studio: stopped, you pressed something");
        g_stop = true;
    }
    const Ped me = game::me();
    if (!g_stop && (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me))) {  // the game took over (a death, a respawn): stop, don't fail the rest
        util::log("phone studio: stopped, the game has the player (dead or being made again)");
        g_stop = true;
    }
    return g_stop;
}
void camAt(Vector3 from, Vector3 at, float fov) {
    if (g_cam < 0) {
        g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
        if (g_cam < 0) return;
        CAM::SET_CAM_ACTIVE(g_cam, TRUE);
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    }
    CAM::SET_CAM_COORD(g_cam, from, FALSE);
    // The picture is cut right of the middle: turn the camera left so `at` lands in the middle of the picture.
    float aspect = 16.f / 9.f;
    g_wnd = nullptr;
    EnumWindows(findWnd, 0);
    RECT rc;
    if (g_wnd && GetClientRect(g_wnd, &rc) && rc.bottom > 0) aspect = float(rc.right) / float(rc.bottom);
    const float off = (float(kCropX) + float(kCropW) * 0.5f) / 100.f - 0.5f;  // of the window's width, right of the middle
    const float th = std::atan(2.f * off * aspect * std::tan(fov * 0.5f * 0.01745329f));
    const float dx = at.x - from.x, dy = at.y - from.y;
    const Vector3 aim = game::vec(from.x + dx * std::cos(th) - dy * std::sin(th), from.y + dx * std::sin(th) + dy * std::cos(th), at.z);
    // The rotation set outright, the way Freecam does (POINT_CAM_AT_COORD left things low and to the right, 2026-12-15).
    const float ax = aim.x - from.x, ay = aim.y - from.y, az = aim.z - from.z;
    const float yaw = std::atan2(-ax, ay) * 57.2957795f, pitch = std::atan2(az, std::hypot(ax, ay)) * 57.2957795f;
    // Radians unless the units are known to be degrees: before they're learned rotIsDegrees guesses degrees, and this
    // build read -15 back as -0.6 with the camera upside down (2026-12-15).
    const float k = game::rotUnitsKnown() && game::rotIsDegrees() ? 1.f : 0.01745329252f;
    CAM::SET_CAM_ROT(g_cam, game::vec(pitch * k, 0.f, yaw * k), 2, FALSE);
    const Vector3 got = CAM::GET_CAM_ROT(g_cam, 2);
    static int told = 0;
    const Vector3 gc = CAM::GET_CAM_COORD(g_cam);
    if (told++ < 6) util::log("phone studio: camera pitch %.1f yaw %.1f (%s) reads back %.3f %.3f %.3f; at %.1f %.1f %.1f, asked %.1f %.1f %.1f, looking at %.1f %.1f %.1f",
                              pitch, yaw, k == 1.f ? "degrees" : "radians", got.x, got.y, got.z, gc.x, gc.y, gc.z, from.x, from.y, from.z, at.x, at.y, at.z);
    CAM::SET_CAM_FOV(g_cam, fov);
}
void camOff() {
    if (g_cam < 0) return;
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_cam = -1;
}
bool landAt(Vector3 to, teleport::Mode mode, float heading = 0.f, bool face = false) {
    teleport::Request r;
    r.to = to;
    r.mode = mode;
    r.quiet = true;
    r.remember = false;
    r.label = "studio";
    r.heading = face, r.headingRad = heading;
    return teleport::land(r).ok;
}
// The studio's weather (v1.22): clouds drifted in under the sky studio and stood beside every piece (2026-12-24). Forced now and
// persistent with the clouds switched over at once (flag 2), and handed back at the end: see Kerosene's weather.cpp. "" hands it back.
// studio.ini weather=NAME picks another, weather=- leaves the game's.
void studioWeather(const std::string& name) {
    constexpr uint64_t kSet = 0x01F6A4A5A6E8B0E5ull;
    static uint32_t before = 0;
    if (!game::nativeOk(kSet)) return;
    if (!name.empty()) {
        const uint32_t h = util::joaat(name.c_str());
        if (!before) before = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        vh::invoke<void>(kSet, h, 1, 1, 0, 0.0f, 2, 0);
        util::log("phone studio: weather %s, the game has 0x%08X now%s", name.c_str(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME() == h ? "" : " (not taken)");
    } else if (before) {
        MISC::CLEAR_OVERRIDE_WEATHER();
        MISC::CLEAR_WEATHER_TYPE_PERSIST();
        vh::invoke<void>(kSet, before, 1, 0, 0, 0.0f, 0, 0);
        before = 0;
    }
}
void begin(const char* what, int left) {
    ui::close();
    dirs();
    g_ini.load(iniPath());
    const Ped me = game::me();
    g_saved.at = game::coords(me), g_saved.heading = game::heading(me);
    g_saved.hh = CLOCK::GET_CLOCK_HOURS(), g_saved.mm = CLOCK::GET_CLOCK_MINUTES();
    CLOCK::SET_CLOCK_TIME(13, 0, 0, FALSE);
    CLOCK::PAUSE_CLOCK(TRUE, FALSE);
    if (const std::string w = g_ini.get("weather", "am_clear_w"); w != "-") studioWeather(w);
    ENTITY::SET_ENTITY_VISIBLE(me, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE);  // landing on a roof or a ledge can't kill you while it works (a death at 06:06, 2026-12-15)
    g_on = true, g_stop = false;
    g_done = g_had = g_failed = 0, g_left = left, g_what = what;
    util::log("phone studio: %s, %d to look at", what, left);
}
void end() {
    g_quiet = false;
    showPeople();
    camOff();
    const Ped me = game::me();
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
    landAt(g_saved.at, teleport::Mode::Exact, g_saved.heading, true);
    CLOCK::SET_CLOCK_TIME(g_saved.hh, g_saved.mm, 0, FALSE);
    CLOCK::PAUSE_CLOCK(FALSE, FALSE);
    studioWeather("");
    g_on = false;
    DeleteFileW(file("phone\\studio-now.txt").c_str());
    util::log("phone studio: %s done: %d new, %d already had, %d failed%s", g_what.c_str(), g_done, g_had, g_failed, g_stop ? " (stopped)" : "");
    g_what.clear();
}
// What's being shot now, so a crash can be told apart next time (its id goes on the skip list).
void now(const std::string& key) { util::writeFile(file("phone\\studio-now.txt"), key); }
bool failedBefore(const std::string& key) { return g_ini.geti("fail." + key, 0) != 0; }
void fail(const std::string& key, const std::string& why) {
    ++g_failed;
    g_ini.seti("fail." + key, 1);
    g_ini.save(iniPath(), "Vice Living phone studio: fail.<key>=1 is skipped next time (delete the line to try again)");
    util::log("phone studio: %s failed: %s", key.c_str(), why.c_str());
}
void crashCheck() {
    const std::vector<std::string> lines = util::readLines(file("phone\\studio-now.txt"));
    const std::string last = lines.empty() ? std::string() : util::trim(lines[0]);
    if (last.empty()) return;
    util::log("phone studio: %s was being shot when the game last stopped: skipped from now on", last.c_str());
    g_ini.load(iniPath());
    g_ini.seti("fail." + last, 1);
    g_ini.save(iniPath(), "Vice Living phone studio: fail.<key>=1 is skipped next time (delete the line to try again)");
    DeleteFileW(file("phone\\studio-now.txt").c_str());
}

// The studio floor for cars and furniture: where `phone studio` was run (you stand there, things are made 12 m ahead).
bool studio(Vector3* stand, float* heading) {
    float x, y, z, h;
    if (sscanf(g_ini.get("studio").c_str(), "%f,%f,%f,%f", &x, &y, &z, &h) != 4) return false;
    *stand = game::vec(x, y, z), *heading = h;
    return true;
}
struct Dims { Vector3 mn{}, mx{}; bool ok = false; };
Dims dims(uint64_t key) {
    Dims d;
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
    d.mn = game::vec(mn[0], mn[1], mn[2]), d.mx = game::vec(mx[0], mx[1], mx[2]);
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    // Thin is fine (a picture frame is 1 cm deep, a rug 2 cm high: they were taken for "no size" and shot from 4 m away).
    d.ok = std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w >= 0.f && l >= 0.f && h >= 0.f &&
           std::max({w, l, h}) > 0.02f && w < 80.f && l < 80.f && h < 40.f;
    return d;
}
// A 3/4 view of what stands at `e`: from the studio's side, 15 degrees down, far enough to fit it in the picture.
void frame(const Entity& e, const Dims& d, Vector3 toCam) {
    const Vector3 c = game::coords(e);
    const float w = d.ok ? d.mx.x - d.mn.x : 2.f, l = d.ok ? d.mx.y - d.mn.y : 2.f, h = d.ok ? d.mx.z - d.mn.z : 1.5f;
    const float zc = d.ok ? (d.mn.z + d.mx.z) * 0.5f : 0.6f;
    const float size = std::max(w, l);
    const float dist = std::max({size * 1.75f, h * 2.7f, 0.8f});
    const Vector3 at = game::vec(c.x, c.y, c.z + zc);
    camAt(game::vec(at.x + toCam.x * dist, at.y + toCam.y * dist, at.z + dist * 0.27f), at, 40.f);
}

// check (2026-12-18): furniture whose model holds that text is shot twice, with it and after it's gone, into
// phone\check\<model>_a.jpg and _b.jpg, without touching the photos: the same picture twice means the game draws
// nothing of it (its mirrors), which a script compares (tools\invisible-furniture.py).
void shootThings(bool cars, int most, const std::string& check = "") {
    Vector3 stand;
    float hd;
    if (!studio(&stand, &hd)) { util::notify("Stand where things should be photographed and run: phone studio"); return; }
    struct Job { uint64_t key; std::string model, path; };
    std::vector<Job> jobs;
    if (cars) {
        auto& cats = models::categories(models::VEHICLES);
        auto& all = models::list(models::VEHICLES);
        std::vector<uint64_t> seen;
        for (auto& cat : cats)
            for (int i : cat.items) {
                const models::Model& md = all[size_t(i)];
                if (!md.setup.empty() || md.state < 0 || std::find(seen.begin(), seen.end(), md.key) != seen.end()) continue;
                seen.push_back(md.key);
                jobs.push_back({md.key, md.name, util::fmt("phone\\cars\\%016llx.jpg", (unsigned long long)md.key)});
            }
    } else {
        for (int i = 0; i < homes::furnCount(); ++i) {
            const std::string m = homes::furnModel(i);
            if (std::any_of(jobs.begin(), jobs.end(), [&](const Job& j) { return j.model == m; })) continue;
            if (!check.empty() && util::lower(m).find(check) == std::string::npos) continue;
            jobs.push_back({util::modelKey(m), m, check.empty() ? "phone\\furniture\\" + m + ".jpg" : "phone\\check\\" + m + "_a.jpg"});
        }
    }
    begin(cars ? "cars" : "furniture", int(jobs.size()));
    g_quiet = true;
    landAt(stand, teleport::Mode::Exact, hd, true);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const float fx = -std::sin(hd), fy = std::cos(hd);  // the way you faced
    Vector3 spot = game::vec(stand.x + fx * 12.f, stand.y + fy * 12.f, stand.z);
    float gz = 0;
    if (game::groundZ(spot, &gz)) spot.z = gz;
    // The camera looks back toward where you stand, a little to one side; the thing faces the camera at an angle.
    const float a = 0.5f;
    const Vector3 toCam = game::vec(-fx * std::cos(a) + fy * std::sin(a), -fy * std::cos(a) - fx * std::sin(a), 0.f);
    const float b = -0.6f;
    const Vector3 face = game::vec(-fx * std::cos(b) + fy * std::sin(b), -fy * std::cos(b) - fx * std::sin(b), 0.f);
    const float faceHeading = std::atan2(-face.x, face.y);
    int made = 0;
    for (const Job& j : jobs) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        if (check.empty() && util::fileExists(file(j.path))) { ++g_had; continue; }
        const std::string key = (cars ? "car." : "furn.") + j.model;
        if (check.empty() && failedBefore(key)) continue;
        ++made;
        now(key);
        MISC::CLEAR_AREA(spot, 15.f, 0);  // 8 m left beachgoers in the picture (and under a car)
        hidePeople();
        std::string why;
        Dims d = dims(j.key);
        if (cars) {
            Vehicle v;
            if (!vspawn::vehicle(j.key, spot, faceHeading, &v, &why)) { fail(key, why); continue; }
            VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
            wait(0.4);
            if (!d.ok) d = dims(j.key);  // loaded now
            frame(v, d, toCam);
            wait(1.3);
            if (grab(file(j.path), &why)) ++g_done; else fail(key, why);
            game::deleteEntity(v);
        } else {
            if (!game::loadModel(j.key, 6000)) { fail(key, "no such model"); continue; }
            d = dims(j.key);  // once the model is in
            Object o;
            // The beach's sand is drawn a few cm above its ground: rugs, towels and a tube of toothpaste sank out of sight
            // (2026-12-15). Low things are lifted just over it; tall ones a little, so legs don't sink either.
            const float tallness = d.ok ? d.mx.z - d.mn.z : 1.f;
            const float lift = tallness < 0.3f ? 0.08f : 0.03f;
            const Vector3 at = game::vec(spot.x, spot.y, spot.z + lift - (d.ok ? std::min(0.f, d.mn.z) : 0.f));
            const bool ok = vspawn::object(j.key, at, &o, &why);
            game::releaseModel(j.key);
            if (!ok) { fail(key, why); continue; }
            ENTITY::SET_ENTITY_HEADING(o, faceHeading + 3.14159265f);  // furniture's front is the other way round from a car's (sofas showed their backs)
            ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
            frame(o, d, toCam);
            wait(1.0);
            if (grab(file(j.path), &why)) ++g_done; else if (check.empty()) fail(key, why);
            game::deleteEntity(o);
            if (!check.empty()) { wait(0.6); grab(file("phone\\check\\" + j.model + "_b.jpg"), &why); }
        }
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// The sky studio (v1.21): a catalogue wants one plain colour behind a piece, and the beach had golf carts and umbrellas in
// every picture. Pieces hang high over the sea, so there is nothing but haze behind them; tools\furniture_photos.py cuts
// them out. phone\sky.txt: a model a line. phone sky X Y Z [heading] [wait] [how many]; pictures go to phone\sky\<model>.jpg.
// Seen from the front and a bit to the side; hanging things straight on, rugs from above. Each fills the picture the same,
// whatever its size. The next few are made while one is shot, so their textures are in by the time it's their turn.
void shootSky(Vector3 at, float hd, float waitS, int most) {
    std::vector<std::string> models;
    std::map<std::string, float> turned;  // model|degrees: a poster whose picture is on its other side
    for (const std::string& l : util::readLines(file("phone\\sky.txt"))) {
        const auto f = util::split(util::trim(l), '|');
        if (f.empty() || f[0].empty() || f[0][0] == '#') continue;
        models.push_back(f[0]);
        if (f.size() > 1) turned[f[0]] = float(atof(f[1].c_str())) * 0.01745329f;
    }
    if (models.empty()) { util::log("phone studio: no phone\\sky.txt"); return; }
    CreateDirectoryW(file("phone\\sky").c_str(), nullptr);
    begin("sky", int(models.size()));
    g_quiet = true, g_shotW = 960;
    const Ped me = game::me();
    ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    const float dx = -std::sin(hd), dy = std::cos(hd);  // from the piece toward the camera
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(at.x + dx * 14.f, at.y + dy * 14.f, at.z + 6.f), FALSE, FALSE, FALSE, 0.f);
    wait(2.5);
    struct Ready { std::string model, key; Object o{}; Dims d; bool ok = false; };
    std::deque<Ready> line;
    size_t next = 0;
    int made = 0, slot = 0;
    const float fov = 26.f;
    auto make = [&] {
        while (line.size() < 5 && next < models.size() && (most <= 0 || made < most)) {
            Ready r;
            r.model = models[next++], r.key = "sky." + r.model;
            --g_left;
            if (util::fileExists(file("phone\\sky\\" + r.model + ".jpg"))) { ++g_had; continue; }
            if (failedBefore(r.key)) continue;
            ++made;
            now(r.key);
            std::string why;
            const uint64_t k = util::modelKey(r.model);
            if (!game::loadModel(k, 6000)) { fail(r.key, "no such model"); continue; }
            r.d = dims(k);
            slot = (slot + 1) % 8;  // waiting behind the camera, as near to it as the one being shot
            const Vector3 w = game::vec(at.x + dx * 24.f + dy * float(slot - 4) * 5.f, at.y + dy * 24.f - dx * float(slot - 4) * 5.f, at.z - 6.f);
            r.ok = vspawn::object(k, w, &r.o, &why);
            game::releaseModel(k);
            if (!r.ok) { fail(r.key, why); continue; }
            ENTITY::FREEZE_ENTITY_POSITION(r.o, TRUE);
            line.push_back(r);
            break;  // one at a time: the picture in hand comes first
        }
    };
    for (int k = 0; k < 4; ++k) make();
    while (!line.empty() && !stopNow()) {
        make();
        Ready r = line.front();
        line.pop_front();
        now(r.key);
        const Dims& d = r.d;
        const float w = d.ok ? d.mx.x - d.mn.x : 1.f, l = d.ok ? d.mx.y - d.mn.y : 1.f, h = d.ok ? d.mx.z - d.mn.z : 1.f;
        const bool rug = h < 0.12f && std::min(w, l) > 0.25f && std::min(w, l) > h * 5.f;
        const bool hangs = !rug && std::min(w, l) < 0.16f && std::min(w, l) < std::max(w, l) * 0.22f && std::min(w, l) < h * 0.4f;
        // which way it's turned: its front (-y) to the camera, a bit to the side; a thing thin the other way a quarter more
        float turn = hangs ? 0.16f : rug ? 0.5f : 0.6f;
        if (hangs && w < l) turn += 1.5707963f;
        if (const auto t = turned.find(r.model); t != turned.end()) turn += t->second;
        // the camera's height, as an angle. Flat things are tipped toward it instead of seen from above: the sea glitters.
        const float heading = hd + 3.14159265f + turn, up = hangs ? 0.05f : 0.30f, tip = rug ? 0.70f : 0.f;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(r.o, at, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(r.o, heading);
        const float ch = std::cos(heading), sh = std::sin(heading), ct = std::cos(tip), st = std::sin(tip);
        auto tipped = [&](float x, float y, float z) {  // turned to its heading, then tipped over the line across the picture
            const float X = x * ch - y * sh, Y = x * sh + y * ch, a = X * dx + Y * dy, b = X * -dy + Y * dx;  // a: toward the camera, b: across
            const float A = a * ct + z * st, Z = z * ct - a * st;
            return game::vec(A * dx - b * dy, A * dy + b * dx, Z);
        };
        auto world = [&](float x, float y, float z) { const Vector3 v = tipped(x, y, z); return game::vec(at.x + v.x, at.y + v.y, at.z + v.z); };
        if (rug) {
            const Vector3 X = tipped(1, 0, 0), Y = tipped(0, 1, 0), Z = tipped(0, 0, 1);  // the columns of Rz(yaw) Rx(pitch) Ry(roll)
            ENTITY::SET_ENTITY_ROTATION(r.o, game::vec(std::asin(std::clamp(Y.z, -1.f, 1.f)), std::atan2(-X.z, Z.z), std::atan2(-Y.x, Y.y)), 2, TRUE);
        }
        const Vector3 mid = d.ok ? world((d.mn.x + d.mx.x) * 0.5f, (d.mn.y + d.mx.y) * 0.5f, (d.mn.z + d.mx.z) * 0.5f) : at;
        const Vector3 D = game::vec(dx * std::cos(up), dy * std::cos(up), std::sin(up)), R = game::vec(-dy, dx, 0.f);
        const Vector3 U = game::vec(-dx * std::sin(up), -dy * std::sin(up), std::cos(up));
        // near enough that the box around it just fits the picture
        const float ty = std::tan(fov * 0.5f * 0.01745329f) * float(kCropW) / 100.f, tx = ty * 16.f / 9.f;  // (the window is 16:9 too)
        float dist = 0.35f;
        for (int k = 0; k < 8; ++k) {
            const Vector3 c = d.ok ? world(k & 1 ? d.mx.x : d.mn.x, k & 2 ? d.mx.y : d.mn.y, k & 4 ? d.mx.z : d.mn.z) : at;
            const Vector3 v = game::vec(c.x - mid.x, c.y - mid.y, c.z - mid.z);
            const float x = std::fabs(v.x * R.x + v.y * R.y), y = std::fabs(v.x * U.x + v.y * U.y + v.z * U.z), z = v.x * D.x + v.y * D.y + v.z * D.z;
            dist = std::max({dist, z + x / (tx * 0.86f), z + y / (ty * 0.86f)});
        }
        camAt(game::vec(mid.x + D.x * dist, mid.y + D.y * dist, mid.z + D.z * dist), mid, fov);
        wait(waitS);
        std::string why;
        const bool got = grab(file("phone\\sky\\" + r.model + ".jpg"), &why);
        game::deleteEntity(r.o);
        if (got) {  // the same sky without it: what differs is the piece (tools\furniture_photos.py cuts it out)
            wait(std::max(0.2f, waitS * 0.5f));
            grab(file("phone\\sky\\" + r.model + ".sky.jpg"), &why);
            ++g_done;
        } else fail(r.key, why);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    for (Ready& r : line) game::deleteEntity(r.o);
    g_shotW = 480;
    end();
}

// Pets (2026-12-20): each animal of the Pets shop on the studio floor, held still and side-on, into phone\pets\<model>.jpg
// Dogs sit for it, head up (ANIMAL_DOG_SIT, the pose Companion Pets: K9 found, MIT): standing they sniff the sand. only: kinds with that in their model.
void shootPets(int most, const std::string& only = "") {
    Vector3 stand;
    float hd;
    if (!studio(&stand, &hd)) { util::notify("Stand where things should be photographed and run: phone studio"); return; }
    const int n = pets::kindCount();
    begin("pets", n);
    g_quiet = true;
    landAt(stand, teleport::Mode::Exact, hd, true);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const float fx = -std::sin(hd), fy = std::cos(hd);
    Vector3 spot = game::vec(stand.x + fx * 8.f, stand.y + fy * 8.f, stand.z);
    float gz = 0;
    if (game::groundZ(spot, &gz)) spot.z = gz;
    const float a = 0.5f;
    const Vector3 toCam = game::vec(-fx * std::cos(a) + fy * std::sin(a), -fy * std::cos(a) - fx * std::sin(a), 0.f);
    // side-on to the camera, the head a little toward it
    const float faceHeading = std::atan2(-toCam.x, toCam.y) + 1.25f;
    int made = 0;
    // a kind with more than one coat: a picture of each too, <model>.<coat>.jpg (v1.21)
    std::vector<std::pair<int, int>> want;
    for (int i = 0; i < n; ++i) {
        std::string m, ct;
        uint64_t mk = 0;
        if (!only.empty() && (!pets::kindAt(i, &m, &mk, &ct) || m.find(only) == std::string::npos)) continue;
        want.push_back({i, -1});
        for (int c = 0; pets::coatsOf(i) > 1 && c < pets::coatsOf(i); ++c) want.push_back({i, c});
    }
    g_left = int(want.size());
    for (const auto& [i, coat] : want) {
        std::string model, cat, why;
        uint64_t key = 0;
        if (!pets::kindAt(i, &model, &key, &cat)) continue;
        if (coat >= 0) model += "." + std::to_string(coat);
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string path = "phone\\pets\\" + model + ".jpg";
        if (util::fileExists(file(path))) { ++g_had; continue; }
        const std::string k = "pet." + model;
        if (failedBefore(k)) continue;
        ++made;
        now(k);
        MISC::CLEAR_AREA(spot, 15.f, 0);
        hidePeople();
        Ped e{};
        if (!vspawn::ped(key, spot, faceHeading, &e, &why)) { fail(k, why); continue; }
        if (coat >= 0 && !pets::coatOn(e, coat)) { game::deleteEntity(e); fail(k, "the coat didn't go on"); continue; }
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);
        const bool dog = model.find("_dog_") != std::string::npos;
        const bool tiny = model.find("maltese") != std::string::npos || model.find("terrieryorkshire") != std::string::npos ||
                          model.find("chihuahua") != std::string::npos || model.find("bulldogfrench") != std::string::npos;
        TASK::TASK_STAND_STILL(e, -1);
        wait(dog ? 0.3 : 0.8);
        ENTITY::SET_ENTITY_HEADING(e, faceHeading);
        ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
        if (dog) {
            static const char* const kSit[] = {"ANIMAL_DOG_SIT", "ANIMAL_DOG_SIT_SMALL"};
            const char* sits = nullptr;
            for (int t = 0; t < 2 && !sits; ++t) {
                TASK::TASK_START_SCENARIO_IN_PLACE_HASH(e, util::joaat(kSit[t]), -1, TRUE, 0, -1.f, FALSE);
                for (int w = 0; w < 8 && !sits; ++w) { wait(0.2); if (PED::IS_PED_USING_SCENARIO_HASH(e, util::joaat(kSit[t]))) sits = kSit[t]; }
            }
            wait(2.6);
            if (coat < 0) wait(2.5);  // the first of its kind: its fine shape is still loading
            util::log("phone studio: %s %s", model.c_str(), sits ? sits : "won't sit");
        }
        ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
        Dims d = dims(key);
        // the bedazzled tortoise says it's a few cm big (a close-up of its shell): its real size
        if (model.find("tortoise_bedazzled") != std::string::npos) d.ok = true, d.mn = game::vec(-0.45f, -0.6f, -0.3f), d.mx = game::vec(0.45f, 0.6f, 0.3f);
        // cattle stand far enough back that the studio's beach umbrella was in the way: seen from the other side
        const bool flip = model.find("cattle") != std::string::npos;
        // the small ones closer: the size the game gives a dog has room for a jump in it
        const float zoom = dog ? 0.85f : model.find("parrot") != std::string::npos || model.find("rabbit_marsh") != std::string::npos ? 0.6f : 1.f;
        if (d.ok && zoom < 1.f) d.mn.x *= zoom, d.mx.x *= zoom, d.mn.y *= zoom, d.mx.y *= zoom, d.mx.z = d.mn.z + (d.mx.z - d.mn.z) * (dog ? 1.12f : std::max(zoom, 0.7f));  // sitting, the head is above where it stands
        if (tiny) {  // the size the game gives these is that of a big dog
            const bool bully = model.find("bulldog") != std::string::npos;
            d.ok = true, d.mn = game::vec(bully ? -0.3f : -0.23f, -0.2f, bully ? -0.2f : -0.16f), d.mx = game::vec(bully ? 0.3f : 0.23f, 0.2f, bully ? 0.22f : 0.14f);
        }
        frame(e, d, flip ? game::vec(toCam.x * std::cos(1.f) + toCam.y * std::sin(1.f), toCam.y * std::cos(1.f) - toCam.x * std::sin(1.f), 0.f) : toCam);
        { const Vector3 c = game::coords(e);
          util::log("phone studio: %s at %.1f %.1f %.1f (spot %.1f %.1f %.1f) visible %d dims %d %.2f-%.2f", model.c_str(), c.x, c.y, c.z, spot.x, spot.y, spot.z,
                    ENTITY::IS_ENTITY_VISIBLE(e) ? 1 : 0, d.ok ? 1 : 0, d.mn.z, d.mx.z); }
        wait(1.2);
        if (grab(file(path), &why)) ++g_done; else fail(k, why);
        game::deleteEntity(e);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// Boutique pieces (2026-12-19): each worn by a stand-in of Jason or Lucia (a ped of their model, so their own wardrobe
// and look are never touched), on the studio floor, framed on the part of the body it goes on, into
// phone\clothes\<ITEM>.jpg. only: 'M' or 'F' for one lead's pieces, or one item's id; most: at most that many new photos.
// Where on the body a category goes: 0 head, 1 neck, 2 upper body, 3 legs, 4 feet, 5 wrist and hand, 6 the whole figure,
// 7 the ear (from the side), 8 the left wrist (watches).
int clothesPart(const std::string& c) {
    static const std::pair<const char*, int> parts[] = {
        {"Glasses", 0}, {"Hats & Caps", 0}, {"Masks", 0}, {"Helmets", 0}, {"Headphones & Earbuds", 0}, {"Earrings & Piercings", 7},
        {"Grills", 0}, {"Necklaces & Chains", 1}, {"Pants", 3}, {"Shorts", 3}, {"Skirts", 3}, {"Leggings", 3},
        {"Bikini Bottoms & Leggings", 3}, {"Leggings & Briefs", 3}, {"Shoes", 4}, {"Socks", 4}, {"Bracelets", 5}, {"Watches", 8},
        {"Rings", 5}, {"Gloves", 5}, {"Dresses", 6}, {"Swimsuits", 6}, {"Unitards & Suits", 6},
        {"Hairstyles", 0}, {"Hair Color", 0}, {"Facial Hair", 7}, {"Brow & Beard Color", 7}, {"Makeup", 7}, {"Brow Gel", 7}, {"Nails", 5}, {"Tattoos", 6}, {"Chest Hair", 1}};
    for (const auto& [name, part] : parts) if (c == name) return part;
    return 2;  // tops, shirts, hoodies, jackets, vests, body armour
}
// The stand-in's head as it is this moment (v1.22): where it is and which way the face looks. Fixed heights cut Lucia's hats and
// glasses off, and a stand-in that looked away was shot from behind.
bool headNow(const Ped& p, Vector3* at, Vector3* face) {
    const Vector3 c = game::coords(p);
    const float h = ENTITY::GET_ENTITY_HEADING(p);
    const Vector3 ahead = game::vec(-std::sin(h), std::cos(h), 0.f);
    for (const int bone : {31086, 21030}) {
        const Vector3 b = PED::GET_PED_BONE_COORDS(p, bone, Vector3{});
        if (!std::isfinite(b.z) || std::hypot(b.x - c.x, b.y - c.y) > 1.f || std::fabs(b.z - c.z) < 0.05f) continue;
        // whichever of the bone's three directions goes most the way the body faces is the way the face looks
        float best = 0.f;
        Vector3 to = ahead;
        for (int a = 0; a < 3; ++a) {
            const Vector3 q = PED::GET_PED_BONE_COORDS(p, bone, game::vec(a == 0 ? 0.2f : 0.f, a == 1 ? 0.2f : 0.f, a == 2 ? 0.2f : 0.f));
            const float x = (q.x - b.x) / 0.2f, y = (q.y - b.y) / 0.2f, along = x * ahead.x + y * ahead.y;
            if (!std::isfinite(along) || std::fabs(along) <= std::fabs(best) || std::fabs(along) > 1.2f) continue;
            best = along, to = game::vec(along < 0 ? -x : x, along < 0 ? -y : y, 0.f);
        }
        const float n = std::hypot(to.x, to.y);
        *at = b, *face = std::fabs(best) < 0.35f || n < 0.2f ? ahead : game::vec(to.x / n, to.y / n, 0.f);
        return true;
    }
    return false;
}
// Small things are shot close by, from where they show: how far the camera is, how far above the head's bone (or the hand's) it looks,
// and how far to the side of straight on.
struct Close { const char* cat; char on; float dist, up, side; };
const Close kClose[] = {{"Glasses", 'h', 0.66f, 0.055f, 0.3f}, {"Hats & Caps", 'h', 0.86f, 0.12f, 0.38f}, {"Masks", 'h', 0.78f, 0.05f, 0.32f},
    {"Helmets", 'h', 0.95f, 0.08f, 0.5f}, {"Headphones & Earbuds", 'h', 0.72f, 0.07f, 1.05f}, {"Earrings & Piercings", 'h', 0.5f, 0.02f, 1.2f},
    {"Grills", 'h', 0.42f, 0.0f, 0.1f}, {"Necklaces & Chains", 'n', 0.8f, -0.2f, 0.15f}, {"Hairstyles", 'h', 0.95f, 0.05f, 0.45f},
    {"Hair Color", 'h', 0.95f, 0.05f, 0.45f}, {"Facial Hair", 'h', 0.6f, 0.02f, 0.45f}, {"Brow & Beard Color", 'h', 0.6f, 0.04f, 0.4f},
    {"Makeup", 'h', 0.55f, 0.06f, 0.25f}, {"Brow Gel", 'h', 0.5f, 0.08f, 0.25f}, {"Watches", 'l', 0.6f, 0.03f, 0.f},
    {"Bracelets", 'r', 0.6f, 0.03f, 0.f}, {"Rings", 'r', 0.48f, -0.06f, 0.f}, {"Gloves", 'r', 0.72f, 0.f, 0.f}};
bool handsUp(const Ped& p, const std::string& cat) {
    for (const Close& k : kClose)
        if (cat == k.cat && (k.on == 'l' || k.on == 'r'))
            return PED::GET_PED_BONE_COORDS(p, k.on == 'l' ? 36029 : 6286, Vector3{}).z > game::coords(p).z + 0.12f;
    return false;
}
bool frameClose(const Ped& p, const std::string& cat, const Vector3& toCam) {
    const Close* w = nullptr;
    for (const Close& k : kClose) if (cat == k.cat) w = &k;
    if (!w) return false;
    Vector3 at, face;
    if (w->on == 'h' || w->on == 'n') {
        if (!headNow(p, &at, &face)) return false;
        if (w->on == 'n') { const float h = ENTITY::GET_ENTITY_HEADING(p); face = game::vec(-std::sin(h), std::cos(h), 0.f); }
        const float turn = face.x * toCam.y - face.y * toCam.x > 0 ? w->side : -w->side;  // toward the side the studio's background is on
        face = game::vec(face.x * std::cos(turn) - face.y * std::sin(turn), face.x * std::sin(turn) + face.y * std::cos(turn), 0.f);
    } else {
        const Vector3 c = game::coords(p);
        at = PED::GET_PED_BONE_COORDS(p, w->on == 'l' ? 36029 : 6286, Vector3{});
        const float out = std::hypot(at.x - c.x, at.y - c.y);
        if (!std::isfinite(at.z) || out > 1.2f || out < 0.03f) return false;
        const float sgn = w->on == 'l' ? -1.f : 1.f;  // from that side, a little in front
        face = game::vec(toCam.x * 0.5f + toCam.y * sgn * 0.87f, toCam.y * 0.5f - toCam.x * sgn * 0.87f, 0.f);
    }
    at.z += w->up;
    camAt(game::vec(at.x + face.x * w->dist, at.y + face.y * w->dist, at.z + 0.05f), at, 40.f);
    return true;
}
// 9: chest up, for a top whose trousers wouldn't stay on with it; 10: close on the chest. back: from behind, for an open top
// nothing would stay under.
void frameOn(const Ped& p, int part, const Vector3& toCam, float ground, float tall, bool back = false) {
    const Vector3 c = game::coords(p);
    // heights above the ground for a 1.8 m figure, and how far the camera stands back (40 degrees: 0.73 m of picture a metre)
    static const float kZ[] = {1.66f, 1.42f, 1.25f, 0.55f, 0.12f, 0.80f, 0.95f, 1.62f, 0.80f, 1.40f, 1.42f}, kDist[] = {0.95f, 1.0f, 1.7f, 2.6f, 1.15f, 0.9f, 3.2f, 0.7f, 0.9f, 1.2f, 0.85f};
    static const float kUp[] = {0.05f, 0.1f, 0.2f, 0.25f, 0.45f, 0.15f, 0.35f, 0.03f, 0.15f, 0.1f, 0.05f};  // the camera a little above what it looks at
    const float k = tall / 1.8f;
    Vector3 at = game::vec(c.x, c.y, ground + kZ[part] * k);
    Vector3 dir = back ? game::vec(-toCam.x, -toCam.y, 0.f) : toCam;
    if (part == 5 || part == 8) {  // the wrist hangs at the side: seen from that side, a little in front
        const float sgn = part == 8 ? -1.f : 1.f;  // watches on the other wrist
        const Vector3 side = game::vec(toCam.y * sgn, -toCam.x * sgn, 0.f);
        dir = game::vec(toCam.x * 0.5f + side.x * 0.87f, toCam.y * 0.5f + side.y * 0.87f, 0.f);
        at = game::vec(c.x + side.x * 0.22f * k, c.y + side.y * 0.22f * k, at.z);
    } else if (part == 7) {  // an ear: from that side, hair hides it from the front
        const Vector3 side = game::vec(toCam.y, -toCam.x, 0.f);
        dir = game::vec(toCam.x * 0.35f + side.x * 0.94f, toCam.y * 0.35f + side.y * 0.94f, 0.f);
        at = game::vec(c.x + side.x * 0.06f * k, c.y + side.y * 0.06f * k, at.z);
    }
    const float d = kDist[part] * k;
    camAt(game::vec(at.x + dir.x * d, at.y + dir.y * d, at.z + kUp[part] * k), at, 40.f);
}
void shootClothes(int most, const std::string& only) {
    Vector3 stand;
    float hd;
    if (!studio(&stand, &hd)) { util::notify("Stand where things should be photographed and run: phone studio"); return; }
    // one item's id, or several with commas between: those shot again whether or not they have a photo
    std::vector<uint32_t> onlyIds;
    if (only != "M" && only != "F" && only != "SAMPLE")
        for (const std::string& w : util::split(only, ','))
            if (w.size() == 8) onlyIds.push_back(uint32_t(strtoul(w.c_str(), nullptr, 16)));
    const bool onlyId = !onlyIds.empty();
    const bool sample = only == "SAMPLE";  // the second piece of each category of each lead, shot again (to check the framing)
    std::vector<std::string> seen;
    struct Job { uint32_t id; char who; int part; std::string cat; bool street; };
    std::vector<Job> todo;
    for (int i = 0; i < clothes::count(); ++i) {
        uint32_t id; char who; std::string cat; bool street = false;
        if (!clothes::itemAt(i, &id, &who, &cat, &street)) continue;
        if (street && who == 'F' && cat == "Bras & Bikini Tops") continue;  // no picture without knowing what it covers
        if (onlyId ? std::find(onlyIds.begin(), onlyIds.end(), id) == onlyIds.end() : (only == "M" || only == "F") && who != only[0]) continue;
        if (sample) {
            const std::string k = std::string(1, who) + cat;
            const auto n = std::count(seen.begin(), seen.end(), k);
            seen.push_back(k);
            if (n != 1) continue;
        }
        todo.push_back({id, who, clothesPart(cat), cat, street});
    }
    std::stable_sort(todo.begin(), todo.end(), [](const Job& a, const Job& b) { return a.who > b.who; });  // Jason's, then Lucia's
    begin("clothes", int(todo.size()));
    g_quiet = true;
    landAt(stand, teleport::Mode::Exact, hd, true);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const float fx = -std::sin(hd), fy = std::cos(hd);
    Vector3 spot = game::vec(stand.x + fx * 12.f, stand.y + fy * 12.f, stand.z);
    float gz = 0;
    if (game::groundZ(spot, &gz)) spot.z = gz;
    const float a = 0.35f;  // the camera a little to one side of straight on
    const Vector3 toCam = game::vec(-fx * std::cos(a) + fy * std::sin(a), -fy * std::cos(a) - fx * std::sin(a), 0.f);
    const float faceHeading = std::atan2(-toCam.x, toCam.y);
    MISC::CLEAR_AREA(spot, 15.f, 0);
    hidePeople();
    Ped model{};
    char modelWho = 0;
    std::string modelCat;
    float tall = 1.8f;
    int worn = 0, made = 0;
    auto drop = [&] { if (modelWho && game::exists(model)) game::deleteEntity(model); modelWho = 0; };
    for (const Job& j : todo) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string path = util::fmt("phone\\clothes\\%08X.jpg", j.id), key = util::fmt("cloth.%08X", j.id);
        if (!onlyId && !sample && util::fileExists(file(path))) { ++g_had; continue; }
        if (!onlyId && !sample && failedBefore(key)) continue;
        ++made;
        now(key);
        // A fresh stand-in for each category (and every 40 pieces): a piece replaces the last one of its kind, and pieces
        // of different kinds don't pile up (a piece taken off a stand-in stays on, 2026-12-19).
        if (modelWho != j.who || modelCat != j.cat || worn >= 40 || !game::exists(model)) {
            drop();
            std::string why;
            const uint64_t m = j.who == 'M' ? 0xFBF1DAE41545B75Dull : 0x6B13B6B43F959856ull;
            if (!vspawn::ped(m, game::vec(spot.x, spot.y, spot.z + 0.05f), faceHeading, &model, &why)) {
                util::log("phone studio: no stand-in for %s: %s", j.who == 'M' ? "Jason" : "Lucia", why.c_str());
                DeleteFileW(file("phone\\studio-now.txt").c_str());
                break;
            }
            modelWho = j.who, modelCat = j.cat, worn = 0;
            ENTITY::SET_ENTITY_VISIBLE(model, TRUE);  // a ped of a lead's model is made hidden
            ENTITY::SET_ENTITY_INVINCIBLE(model, TRUE);
            ENTITY::SET_ENTITY_HEADING(model, faceHeading);
            wait(1.5);
            ENTITY::FREEZE_ENTITY_POSITION(model, TRUE);
            // Tops, bottoms and whole-body pieces on the stand-in's body alone: its own camo shorts hid leggings and
            // briefs (they go under them). Hats, shoes, jewellery and the like are shown with its own clothes on.
            if (j.part == 2 || j.part == 3 || j.part == 6) {
                wardrobe::stripNow(model);
                wait(0.5);
                // Nobody looks undressed (2026-12-19): stripped, Lucia was topless and Jason in his underwear. Lucia keeps
                // a plain black bra on (unless the piece is one); with tops both wear plain trousers, with bottoms a plain top.
                if (j.who == 'F' && j.part != 6 && j.cat != "Bras & Bikini Tops") wardrobe::wearOnNow(model, 0xA9A944AFu);  // Eris Basics Cross Strap Bra (Black)
                if (j.part == 2) wardrobe::wearOnNow(model, j.who == 'M' ? 0x239BE3CCu : 0xCDAA0AAEu);  // Classic Joggers (Black) / Baggy Jeans (Dark Faded Black)
                if (j.part == 3) wardrobe::wearOnNow(model, j.who == 'M' ? 0xC2E3561Cu : 0x5768E641u);  // Basic Jersey T-Shirt (White) / Basic Scoop Neck Tank (White)
            } else if (j.who == 'F') {  // small things: plain jeans, and her hair tied up where it hid ears and necks (v1.22)
                // shoes and socks with short leggings: wide jeans hid all but the toes (26 Dec)
                if (j.part != 4 || !wardrobe::wearOnNow(model, 0x6845B408u)) wardrobe::wearOnNow(model, 0xCDAA0AAEu);
                if (j.part == 7 || j.part == 1 || j.cat == "Headphones & Earbuds") wardrobe::wearOnNow(model, 0x8BFE8FC2u);  // French Braid Updo
            }
            // How tall to frame them: their model's size reads 2.01 and 1.93 m, which put the camera over Lucia's head (2026-12-19).
            tall = j.who == 'M' ? 1.95f : 1.74f;
            const Vector3 mc = game::coords(model);
            util::log("phone studio: stand-in for %s, %.2f m tall, at %.1f %.1f %.1f (spot %.1f %.1f %.1f), visible %d", j.who == 'M' ? "Jason" : "Lucia", tall,
                      mc.x, mc.y, mc.z, spot.x, spot.y, spot.z, int(ENTITY::IS_ENTITY_VISIBLE(model)));
        }
        ++worn;
        // A plain white tank under every top, put on again each time (a top in its place takes it off): open shirts and
        // jackets showed a bare chest. Not under a bra or a sports top of Lucia's, which is the piece itself.
        if (j.part == 2 && !(j.who == 'F' && j.cat == "Bras & Bikini Tops"))
            wardrobe::wearOnNow(model, j.who == 'M' ? 0x6BE78B02u : 0x5768E641u);  // Basic Ringer Tank (White) / Basic Scoop Neck Tank (White)
        if (!wardrobe::wearOnNow(model, j.id)) { fail(key, "it wouldn't go on the stand-in"); DeleteFileW(file("phone\\studio-now.txt").c_str()); continue; }
        // Layers put back (2026-12-19, every photo looked over): some pieces take the plain ones off with them, and Lucia
        // stood in her underwear (a Henley tank, tied shirts), bare-chested under an open hoodie or a lace shrug, or
        // Jason bare under a chest guard. Each missing layer is put on again, or the next like it, as long as the piece
        // stays on; one that would take the piece off is left off, and the piece goes back on.
        auto layer = [&](const char* what, std::initializer_list<uint32_t> tries) {
            for (uint32_t t : tries) if (wardrobe::isOnNow(model, t)) return true;
            for (uint32_t t : tries) {
                if (!wardrobe::wearOnNow(model, t)) continue;
                if (wardrobe::isOnNow(model, j.id)) { util::log("phone studio: %08X: %s put back (%08X)", j.id, what, t); return true; }
                wardrobe::wearOnNow(model, j.id);
            }
            util::log("phone studio: %08X: no %s will go with it", j.id, what);
            return false;
        };
        bool legsBare = false;
        if (j.part == 2) {
            legsBare = j.who == 'M' ? !layer("trousers", {0x239BE3CCu}) :  // Classic Joggers (Black)
                !layer("trousers", {0xCDAA0AAEu, 0xA4189DCFu, 0x7D8094C9u, 0x6845B408u, 0xA425130Au});  // Baggy Jeans, two black leggings, cycle shorts, a pencil skirt
            if (j.who == 'F' && j.cat != "Bras & Bikini Tops") layer("bra", {0xA9A944AFu, 0x7C21D194u, 0xFD5C7893u});  // Cross Strap Bra (Black), two sports bras
            if (j.cat == "Body Armor" || j.cat == "Vests & Gilets")  // over a bare body these left the belly and back bare
                layer("top", j.who == 'M' ? std::initializer_list<uint32_t>{0x6BE78B02u, 0xC2E3561Cu, 0x6E7F7BAEu} : std::initializer_list<uint32_t>{0x5768E641u});
        }
        if (!wardrobe::isOnNow(model, j.id)) wardrobe::wearOnNow(model, j.id);
        // Never a picture of someone undressed (25 Dec). The stores' pieces were looked over by hand; of the street's nobody knows what they
        // cover. So Lucia keeps a plain bra or tank on with every one of them, and where neither stays on there's no picture (the street's own
        // bras aren't on the list at all: what they cover isn't known).
        if (j.street && (j.part == 2 || j.part == 3 || j.part == 6)) {
            std::string bare;
            if (j.who == 'F') {
                if (!layer("bra or tank", {0xA9A944AFu, 0x5768E641u, 0x7C21D194u, 0xFD5C7893u})) bare = "no plain bra or tank stays on with it";
            } else if (j.part == 3 && !layer("shirt", {0xC2E3561Cu, 0x6BE78B02u})) bare = "no shirt stays on with it";
            if (bare.empty() && !wardrobe::isOnNow(model, j.id)) bare = "it didn't stay on";
            if (!bare.empty()) {
                fail(key, "no picture: " + bare), drop();
                DeleteFileW(file("phone\\studio-now.txt").c_str());
                continue;
            }
        }
        // Most tops cover what a missing bra would, so the view is only changed by hand (studio.ini view.<ITEM>=back for an
        // open hoodie or a mesh top nothing stays under, close for a chest guard that takes everything else off, chest,
        // front); trousers that wouldn't stay on: chest up.
        const std::string view = g_ini.get(util::fmt("view.%08X", j.id), legsBare ? "chest" : "front");
        if (view != "front") util::log("phone studio: %08X: shot %s%s", j.id, view.c_str(), legsBare ? " (no trousers would stay on)" : "");
        // Arms crossed, the glove or the ring is out of sight (26 Dec): the pose is started over until the hands hang down.
        for (int t = 0; t < 6 && handsUp(model, j.cat); ++t) TASK::CLEAR_PED_TASKS_IMMEDIATELY(model, FALSE, FALSE), wait(0.6);
        const bool tight = view == "front" && frameClose(model, j.cat, toCam);
        if (!tight) frameOn(model, view == "close" ? 10 : view == "chest" ? 9 : j.part, toCam, spot.z, tall, view == "back");
        wait(1.1);
        if (tight) frameClose(model, j.cat, toCam), wait(0.2);  // they've moved a little meanwhile
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    drop();
    end();
}

// Outfits (v1.22): a whole look on a stand-in, into phone\\clothes\\<KEY>.jpg. No picture unless all of it is on.
void shootLooks(int most, const std::string& only) {
    Vector3 stand;
    float hd;
    if (!studio(&stand, &hd)) return;
    struct Job { std::string key; char who; std::vector<uint32_t> ids; bool dress; };
    std::vector<Job> todo;
    Job j;
    for (int i = 0; clothes::outfitAt(i, &j.key, &j.who, &j.ids, &j.dress); ++i)
        if (only.empty() || (only.size() == 1 ? j.who == only[0] : j.key.find(only) != std::string::npos)) todo.push_back(j);
    begin("looks", int(todo.size()));
    g_quiet = true;
    landAt(stand, teleport::Mode::Exact, hd, true);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const float fx = -std::sin(hd), fy = std::cos(hd), a = 0.35f;
    Vector3 spot = game::vec(stand.x + fx * 12.f, stand.y + fy * 12.f, stand.z);
    float gz = 0;
    if (game::groundZ(spot, &gz)) spot.z = gz;
    const Vector3 toCam = game::vec(-fx * std::cos(a) + fy * std::sin(a), -fy * std::cos(a) - fx * std::sin(a), 0.f);
    const float face = std::atan2(-toCam.x, toCam.y);
    MISC::CLEAR_AREA(spot, 15.f, 0);
    hidePeople();
    int made = 0;
    for (const Job& q : todo) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string path = "phone\\clothes\\" + q.key + ".jpg", key = "look." + q.key;
        if (only.size() < 2 && util::fileExists(file(path))) { ++g_had; continue; }
        if (only.size() < 2 && failedBefore(key)) continue;
        ++made;
        now(key);
        Ped model{};
        std::string why;
        if (!vspawn::ped(q.who == 'M' ? 0xFBF1DAE41545B75Dull : 0x6B13B6B43F959856ull, game::vec(spot.x, spot.y, spot.z + 0.05f), face, &model, &why)) {
            util::log("phone studio: no stand-in: %s", why.c_str());
            break;
        }
        ENTITY::SET_ENTITY_VISIBLE(model, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(model, TRUE);
        ENTITY::SET_ENTITY_HEADING(model, face);
        wait(1.5);
        ENTITY::FREEZE_ENTITY_POSITION(model, TRUE);
        // plain clothes on first, the look over them: what it doesn't replace stays
        wardrobe::stripNow(model);
        wait(0.4);
        if (q.who == 'F') wardrobe::wearOnNow(model, 0xA9A944AFu);              // Eris Basics Cross Strap Bra (Black)
        if (!q.dress) wardrobe::wearOnNow(model, q.who == 'M' ? 0x239BE3CCu : 0xCDAA0AAEu);   // Classic Joggers (Black) / Baggy Jeans (Dark Faded Black)
        if (q.who == 'M') wardrobe::wearOnNow(model, 0xC2E3561Cu);              // Basic Jersey T-Shirt (White)
        for (uint32_t id : q.ids) wardrobe::wearOnNow(model, id);
        std::string off;
        for (uint32_t id : q.ids) if (!wardrobe::isOnNow(model, id)) off += util::fmt(" %08X", id);
        if (!off.empty()) why = "not on:" + off;
        else {
            // from head to toe (frameOn's whole figure cuts off the head and the shoes), and larger than a single piece's picture
            const float k = q.who == 'M' ? 1.0f : 0.93f;
            const Vector3 c = game::coords(model), at = game::vec(c.x, c.y, spot.z + 0.98f * k);
            camAt(game::vec(at.x + toCam.x * 4.9f * k, at.y + toCam.y * 4.9f * k, at.z + 0.1f), at, 40.f);
            wait(1.4);
            g_shotW = 720;
            grab(file(path), &why);
            g_shotW = 480;
        }
        if (why.empty()) ++g_done; else fail(key, why);
        game::deleteEntity(model);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// Salon & Tattoos (v1.22), on the same stand-ins, in sportswear. SCAN: a tattoo from its four sides (phone\\scan\\M-ITEM-0..3.jpg, and M-none-0..3
// without any), for tools\\tattoo_views.py to find where on the body it sits. ONLY: M, F or items with commas between.
void shootSalon(int most, const std::string& only, bool scan) {
    Vector3 stand;
    float hd;
    if (!studio(&stand, &hd)) { util::notify("Stand where things should be photographed and run: phone studio"); return; }
    struct Job { uint32_t id; char who; std::string cat; float view[3]; };
    std::vector<Job> todo;
    Job j;
    for (int i = 0; clothes::salonAt(i, &j.id, &j.who, &j.cat, j.view); ++i) {
        if (only == "M" || only == "F" ? j.who != only[0] : !only.empty() && only.find(util::fmt("%08X", j.id)) == std::string::npos) continue;
        if (!scan || j.cat == "Tattoos") todo.push_back(j);
    }
    std::vector<uint32_t> his;  // hair colors and the like are for both under one id: hers get a picture of their own, ID-f.jpg
    for (const Job& q : todo) if (q.who == 'M') his.push_back(q.id);
    std::sort(his.begin(), his.end());
    std::stable_sort(todo.begin(), todo.end(), [](const Job& a, const Job& b) { return a.who > b.who; });
    begin("salon", int(todo.size()));
    g_quiet = true;
    CreateDirectoryW(file("phone\\scan").c_str(), nullptr);
    landAt(stand, teleport::Mode::Exact, hd, true);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const float fx = -std::sin(hd), fy = std::cos(hd), a = scan ? 0.f : 0.35f;
    Vector3 spot = game::vec(stand.x + fx * 12.f, stand.y + fy * 12.f, stand.z);
    float gz = 0;
    if (game::groundZ(spot, &gz)) spot.z = gz;
    const Vector3 toCam = game::vec(-fx * std::cos(a) + fy * std::sin(a), -fy * std::cos(a) - fx * std::sin(a), 0.f);
    const float faceHeading = std::atan2(-toCam.x, toCam.y);
    MISC::CLEAR_AREA(spot, 15.f, 0);
    hidePeople();
    Ped model{};
    char modelWho = 0;
    std::string modelCat;
    float tall = 1.8f;
    int worn = 0, made = 0;
    std::vector<metaped::Worn> bare;  // the stand-in as it is without any of these
    constexpr int kHand = 40;
    const float all[3] = {0, 0.98f, 4.9f};  // the whole of them in the picture, for the scan
    if (scan) g_shotW = 960;
    auto drop = [&] { if (modelWho && game::exists(model)) game::deleteEntity(model); modelWho = 0; };
    auto covered = [&](char who) {  // (as it's worn, not as the wardrobe lists it: the game files Lucia's shorts under the body)
        std::vector<metaped::Worn> is;
        metaped::worn(model, &is);
        const auto on = [&](uint32_t id) { return std::any_of(is.begin(), is.end(), [id](const metaped::Worn& p) { return p.item == id; }); };
        return who == 'F' ? on(0xA9A944AFu) && on(0x00897030u) : on(0xDEEE9478u);
    };
    auto shoot = [&](const std::string& path, const float view[3], int part, float turn, const std::string& cat = "") {
        ENTITY::SET_ENTITY_HEADING(model, faceHeading + turn);
        if (view[2] > 0) {
            const Vector3 c = game::coords(model), at = game::vec(c.x, c.y, spot.z + view[1]);
            camAt(game::vec(at.x + toCam.x * view[2], at.y + toCam.y * view[2], at.z + 0.08f), at, 40.f);
        } else if (part == kHand) {  // nails: the left hand from close by, where it hangs just now
            const auto hand = [&] { return PED::GET_PED_BONE_COORDS(model, 36029, Vector3{}); };
            const auto aim = [&] {
                const Vector3 at = hand();
                camAt(game::vec(at.x + toCam.x * 0.36f, at.y + toCam.y * 0.36f, at.z - 0.03f), game::vec(at.x, at.y, at.z - 0.06f), 34.f);
            };
            wait(0.4);
            for (int t = 0; t < 40 && hand().z - spot.z > 0.86f; ++t) wait(0.25);  // not while it's on the hip
            g_shotW = 640;
            aim(), wait(0.9), aim(), wait(0.15), aim(), wait(0.05);
            std::string why;
            const bool ok = grab(file(path), &why);
            g_shotW = 480;
            return ok ? std::string() : why;
        } else if (scan || !frameClose(model, cat, toCam)) frameOn(model, part, toCam, spot.z, tall);
        wait(scan ? 0.45 : 0.9);
        if (!scan && view[2] <= 0 && part != kHand && frameClose(model, cat, toCam)) wait(0.2);
        std::string why;
        return grab(file(path), &why) ? std::string() : why;
    };
    for (const Job& q : todo) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string path = scan ? util::fmt("phone\\scan\\%c-%08X-3.jpg", q.who, q.id) : util::fmt(q.who == 'F' && std::binary_search(his.begin(), his.end(), q.id) ? "phone\\clothes\\%08X-f.jpg" : "phone\\clothes\\%08X.jpg", q.id), key = util::fmt("salon.%08X", q.id);
        if (util::fileExists(file(path)) && only.size() < 8) { ++g_had; continue; }
        if (failedBefore(key) && only.size() < 8) continue;
        ++made;
        now(key);
        const bool skin = q.cat == "Tattoos" || q.cat == "Chest Hair";
        if (modelWho != q.who || modelCat != q.cat || worn >= 60 || !game::exists(model)) {
            drop();
            std::string why;
            if (!vspawn::ped(q.who == 'M' ? 0xFBF1DAE41545B75Dull : 0x6B13B6B43F959856ull, game::vec(spot.x, spot.y, spot.z + 0.05f), faceHeading, &model, &why)) {
                util::log("phone studio: no stand-in: %s", why.c_str());
                DeleteFileW(file("phone\\studio-now.txt").c_str());
                break;
            }
            modelWho = q.who, modelCat = q.cat, worn = 0, tall = q.who == 'M' ? 1.95f : 1.74f;
            ENTITY::SET_ENTITY_VISIBLE(model, TRUE), ENTITY::SET_ENTITY_INVINCIBLE(model, TRUE), ENTITY::SET_ENTITY_HEADING(model, faceHeading);
            wait(1.5);
            ENTITY::FREEZE_ENTITY_POSITION(model, TRUE);
            if (skin) {
                ENTITY::SET_ENTITY_VISIBLE(model, FALSE);
                wardrobe::stripNow(model);
                wait(0.5);
                if (q.who == 'F') wardrobe::wearOnNow(model, 0xA9A944AFu), wardrobe::wearOnNow(model, 0x00897030u);  // as in the fitting room
                else wardrobe::wearOnNow(model, 0xDEEE9478u);
                wait(0.5);
                if (!covered(q.who)) {  // never a picture of someone undressed
                    fail(key, "the stand-in's sportswear didn't stay on"), drop();
                    DeleteFileW(file("phone\\studio-now.txt").c_str());
                    continue;
                }
                ENTITY::SET_ENTITY_VISIBLE(model, TRUE);
                wait(0.3);
            }
            bare.clear(), metaped::worn(model, &bare);
            if (scan && !util::fileExists(file(util::fmt("phone\\scan\\%c-none-3.jpg", q.who))))
                for (int v = 0; v < 4; ++v) { shoot(util::fmt("phone\\scan\\%c-none-%d.jpg", q.who, v), all, 6, float(v) * 1.5707963f); }
        }
        ++worn;
        if (skin) {  // the last one off again: tattoos of different places pile up
            std::vector<metaped::Worn> is;
            if (metaped::worn(model, &is))
                for (const metaped::Worn& p : is)
                    if (p.item && std::none_of(bare.begin(), bare.end(), [&](const metaped::Worn& b) { return b.item == p.item; })) wardrobe::takeOffNow(model, p.item);
        }
        std::string bad;
        if (!wardrobe::wearOnNow(model, q.id)) bad = "it wouldn't go on the stand-in";
        else if (skin && !covered(q.who)) bad = "the stand-in's sportswear came off", drop();
        else if (scan) {
            for (int v = 0; v < 4 && bad.empty(); ++v) bad = shoot(util::fmt("phone\\scan\\%c-%08X-%d.jpg", q.who, q.id, v), all, 6, float(v) * 1.5707963f);
        } else bad = shoot(path, q.view, q.cat == "Nails" ? kHand : clothesPart(q.cat), q.view[2] > 0 ? -q.view[0] : q.cat == "Nails" ? -0.85f : 0.f, q.cat);
        if (bad.empty()) ++g_done; else fail(key, bad);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    g_shotW = 480;
    drop();
    end();
}

void bizView(const Vector3& place, const Vector3& street, Vector3* cam, Vector3* look, bool drone);
void shootHomes(int most) {
    const int n = homes::count();
    begin("homes", n);
    int made = 0;
    for (int i = 0; i < n; ++i) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string id = homes::idOf(i), path = "phone\\homes\\" + id + ".jpg", key = "home." + id;
        if (util::fileExists(file(path))) { ++g_had; continue; }
        if (failedBefore(key)) continue;
        Vector3 stand, cam, look;
        if (!homes::photoView(i, &stand, &cam, &look)) continue;
        ++made;
        now(key);
        camOff();
        if (!landAt(stand, id.rfind("int_", 0) == 0 ? teleport::Mode::Exact : teleport::Mode::Ground)) { fail(key, "couldn't land there"); continue; }  // (VI Interiors' homes: a highway runs over one)
        wait(2.5);
        stand = game::coords(game::me());
        homes::photoView(i, &stand, &cam, &look);  // the roof is found once it's streamed in
        // studio.ini homes_view=drone: from up and out like a business from above; else from the front (photoView).
        if (g_ini.get("homes_view", "front") == "drone") bizView(game::vec(look.x, look.y, stand.z), stand, &cam, &look, true);
        camAt(cam, look, 55.f);
        wait(1.4);
        // You go up out of the way: the game marks the doors and seats near you, and the marks were in the picture
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(stand.x, stand.y, stand.z + 45.f), FALSE, FALSE, FALSE, -1.0f);
        wait(0.9);
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// (v1.28) Their land from straight above: phone\homes\ID-above.jpg. You're up beside the camera, out of sight till the picture is taken.
void shootAbove(int most) {
    const int n = homes::count();
    begin("homes from above", n);
    int made = 0;
    for (int i = 0; i < n; ++i) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string id = homes::idOf(i), path = "phone\\homes\\" + id + "-above.jpg", key = "above." + id;
        Vector3 stand, cam, look;
        if (!homes::aboveView(i, &stand, &cam, &look)) continue;
        if (util::fileExists(file(path))) { ++g_had; continue; }
        if (failedBefore(key)) continue;
        ++made;
        now(key);
        camOff();
        if (!landAt(stand, id.rfind("int_", 0) == 0 ? teleport::Mode::Exact : teleport::Mode::Ground)) { fail(key, "couldn't land there"); continue; }
        wait(1.5);
        ENTITY::SET_ENTITY_VISIBLE(game::me(), FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(stand.x, stand.y, stand.z + 30.f), FALSE, FALSE, FALSE, -1.0f);
        camAt(cam, look, 40.f);
        wait(2.6);
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        ENTITY::SET_ENTITY_VISIBLE(game::me(), TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// Garages (2026-12-17): each one's door found (and remembered) on the way, the photo from its driveway. They go with the
// homes' photos (phone\homes), as the Real Estate app shows both.
void shootGarages(int most) {
    const int n = garages::count();
    begin("garages", n);
    int made = 0;
    for (int i = 0; i < n; ++i) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string id = garages::idOf(i), path = "phone\\homes\\" + id + ".jpg", key = "garage." + id;
        if (util::fileExists(file(path))) { ++g_had; continue; }
        if (failedBefore(key)) continue;
        ++made;
        now(key);
        camOff();
        bool landed = false;
        for (int k = 0; k < 4 && !landed; ++k) landed = landAt(garages::nearOf(i, k), teleport::Mode::Ground);
        if (!landed) { fail(key, "couldn't land there"); continue; }
        wait(2.5);
        Vector3 stand, cam, look;
        if (!garages::photoView(i, true, &stand, &cam, &look)) { fail(key, "no door found"); continue; }
        if (!landAt(stand, teleport::Mode::Ground)) { fail(key, "couldn't land at the door"); continue; }
        wait(1.0);
        camAt(cam, look, 55.f);
        wait(2.0);
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// Straight down from 60 m above: the first thing hit (a roof, a tree, the ground).
bool rayDown(float x, float y, float top, Vector3* out) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(x, y, top), game::vec(x, y, top - 120.f), 1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float end[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF) || !std::isfinite(end[2])) return false;
    *out = game::vec(end[0], end[1], end[2]);
    return true;
}
// A business from the street (2026-12-15): the roofs 2.5 to 20 m above the street around the place give the building's
// middle and size; the camera stands on the street's side of it, up a little and to one side, looking at its front.
void bizView(const Vector3& place, const Vector3& street, Vector3* cam, Vector3* look, bool drone = false) {
    const float g = street.z, top = g + 60.f;
    float sx = 0, sy = 0, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    int hits = 0;
    for (int gx = -5; gx <= 5; ++gx)
        for (int gy = -5; gy <= 5; ++gy) {
            Vector3 p;
            if (!rayDown(place.x + gx * 2.5f, place.y + gy * 2.5f, top, &p)) continue;
            if (p.z < g + 2.5f || p.z > g + 20.f) continue;
            ++hits, sx += p.x, sy += p.y;
            x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
        }
    Vector3 c = game::vec(place.x, place.y, g);
    float extent = 12.f;
    if (hits >= 5) c = game::vec(sx / hits, sy / hits, g), extent = std::max(9.f, std::min(30.f, std::max(x1 - x0, y1 - y0)));
    float dx = street.x - c.x, dy = street.y - c.y;
    const float l = std::hypot(dx, dy);
    if (l < 1.f) dx = 0.f, dy = -1.f; else dx /= l, dy /= l;
    if (drone) {  // from up and out on the street's side: the building and its block (when the street view showed a wall or a tree)
        // How tall it is: the highest thing within 12 m of its middle (a tower's roof is far above the 20 m the roof grid counts).
        float roof = g + 8.f;
        for (int gx = -2; gx <= 2; ++gx)
            for (int gy = -2; gy <= 2; ++gy) {
                Vector3 p;
                if (rayDown(c.x + gx * 5.f, c.y + gy * 5.f, g + 130.f, &p) && p.z > roof) roof = p.z;
            }
        const float tall = std::min(roof - g, 60.f);
        const float out = std::max({40.f, extent * 2.2f, tall * 1.1f});
        *look = game::vec(c.x, c.y, g + std::max(3.f, tall * 0.4f));
        static const float kAngles[] = {0.45f, -0.45f, 0.f, 0.9f, -0.9f, 1.35f, -1.35f, 2.2f, -2.2f, 3.14f};
        int tried = 0;
        for (float a : kAngles) {
            ++tried;
            const float rx = dx * std::cos(a) - dy * std::sin(a), ry = dx * std::sin(a) + dy * std::cos(a);
            *cam = game::vec(c.x + rx * out, c.y + ry * out, g + tall + out * 0.45f);
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(*cam, *look, 511, game::me(), 7);
            alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
            alignas(16) float end[4] = {};
            if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2) continue;
            if (!(hit[0] & 0xFF)) break;
            if (std::hypot(end[0] - c.x, end[1] - c.y) < extent * 0.6f + 4.f) break;
        }
        util::log("phone studio: business view from above: %d roof hits, %.0f m across, %.0f m tall, camera %.0f m out, angle %d", hits, extent, roof - g, out, tried);
        return;
    }
    const float dist = std::max(15.f, extent * 1.15f);
    *look = game::vec(c.x, c.y, g + 3.0f);
    // From the street's side, turned a little; when a tree or another building is in the way, the next angle round.
    static const float kAngles[] = {0.35f, -0.35f, 0.f, 0.75f, -0.75f, 1.15f, -1.15f};
    int tried = 0;
    for (float a : kAngles) {
        ++tried;
        const float rx = dx * std::cos(a) - dy * std::sin(a), ry = dx * std::sin(a) + dy * std::cos(a);
        *cam = game::vec(c.x + rx * dist, c.y + ry * dist, g + dist * 0.25f + 2.f);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(*cam, *look, 511, game::me(), 7);
        alignas(16) uint64_t hit[2] = {}, normal[2] = {}, ent[2] = {};
        alignas(16) float end[4] = {};
        if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2) continue;
        if (!(hit[0] & 0xFF)) break;  // nothing in the way at all
        if (std::hypot(end[0] - c.x, end[1] - c.y) < extent * 0.6f + 3.f) break;  // what it meets first is the building itself
    }
    util::log("phone studio: business view: %d roof hits, %.0f m across, camera %.0f m out, angle %d", hits, extent, dist, tried);
}

void shootBiz(int most) {
    const int n = biz::placeCount();
    // phone\biz-drone.txt: places whose street view was no good (a review moved those photos to phone\biz\poor): shot from above
    std::vector<std::string> drone;
    for (const std::string& l : util::readLines(file("phone\\biz-drone.txt"))) if (!util::trim(l).empty()) drone.push_back(util::trim(l));
    begin("businesses", n);
    int made = 0;
    for (int i = 0; i < n; ++i) {
        if (stopNow() || (most > 0 && made >= most)) break;
        --g_left;
        const std::string id = biz::placeId(i), path = "phone\\biz\\" + id + ".jpg", key = "biz." + id;
        if (util::fileExists(file(path))) { ++g_had; continue; }
        if (failedBefore(key)) continue;
        ++made;
        now(key);
        camOff();
        const Vector3 place = biz::placeAt(i);
        if (!landAt(game::vec(place.x, place.y + 25.f, 0.f), teleport::Mode::Ground)) { fail(key, "couldn't land there"); continue; }
        wait(2.0);
        Vector3 sp;
        if (!biz::frontSpot(place, &sp)) sp = game::coords(game::me());
        Vector3 cam, look;
        bizView(place, sp, &cam, &look, std::find(drone.begin(), drone.end(), id) != drone.end());
        camAt(cam, look, 55.f);
        wait(2.0);
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// ---- the game's own phone (Vice Living's phone host, v1.16; ViceLivingPhone.exe reads and appends): its files ----
// catalog.json: every home, piece of furniture, car and business with its price and whether you own it.
// requests.txt: lines "<seq>|<homes|garage|biz>|<action>|<id>" the apps append; carried out here, on the UI fiber, the
// way the menu rows do it. results.json: the last request's answer.
double g_nextCatalog = 3.0, g_nextRequests = 0;
std::string g_lastCatalog;
long long g_lastSeq = 0;

// (v1.30) One empty or impossible number in here ("made":, or nan) and no app opens at all: such a value becomes 0, and the log says which one.
std::string sound(std::string s) {
    bool in = false;
    size_t key = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (in) { if (c == '\\') ++i; else if (c == '"') in = false; continue; }
        if (c == '"') { in = true, key = i; continue; }
        if (c != ':' && c != ',' && c != '[') continue;
        size_t e = i + 1;
        const char n = e < s.size() ? s[e] : '}';
        const bool empty = c == ':' ? n == ',' || n == '}' || n == ']' : n == ',' || (c == ',' && n == ']');
        bool odd = n == 'i' || (n == 'n' && s.compare(e, 4, "null")) || (n == '-' && e + 1 < s.size() && (s[e + 1] == 'n' || s[e + 1] == 'i'));
        if (!empty && !odd) continue;
        if (odd) while (e < s.size() && s[e] != ',' && s[e] != '}' && s[e] != ']') ++e;
        static int s_told = 0;
        if (++s_told <= 5) util::log("the phone's list: no value after %s: 0 written", s.substr(key, std::min<size_t>(i - key + 1, 60)).c_str());
        s.replace(i + 1, e - i - 1, "0");
    }
    return s;
}
void writeCatalog() {
    int64_t b[4] = {};
    const bool money = wallet::balances(b) == wallet::Result::Ok;
    const std::string s = sound("{" + homes::phoneJson() + "," + garage::phoneJson() + "," + biz::phoneJson() + "," + clothes::phoneJson() + "," + getlook::json() + "," + garages::phoneJson() + "," + career::phoneJson() + "," + standing::phoneJson() + "," + word::json() + "," + market::news() + "," + auction::json() + "," + crime::phoneJson() + "," + dealer::phoneJson() + "," + burglary::phoneJson() + "," + cleaner::phoneJson() + ",\"sky\":" + skies::json() + ",\"config\":" + config::json() + "," + addon::phoneJson() + "," + pets::phoneJson() + "," + economy::phoneJson() + "," + needs::phoneJson() +
                          ",\"lang\":" + js(lang::code()) + ",\"langRow\":" + js(lang::row()) + lang::json() + ",\"world\":" + worlds::json() + (homes::mine() + biz::mine() + garage::mine() ? "" : backup::json()) + ",\"prompts\":" + prompts::json() + ",\"us\":" + feelings::json() +
                          util::fmt(",\"voices\":%s", homes::voicesOn() ? "true" : "false") + util::fmt(",\"knocks\":%s,\"fixers\":%s,\"seats\":%s,\"savings\":%lld,\"waits\":%lld,\"cash\":%lld,\"bank\":%lld,\"leonida\":%lld}", homes::visitsOn() ? "true" : "false", homes::fixersOn() ? "true" : "false", homes::worldSeatsOn() ? "true" : "false", (long long)economy::savings(), (long long)(biz::held() - economy::savings()), money ? (long long)b[0] : -1LL, money ? (long long)b[1] : -1LL,
                                    (long long)bank::balance()));  // Leonida Account's balance, -1 without it (bank.cpp)
    static bool s_shopFile = false;  // the Mod Shop's list (v1.16) is there from the start: written when it opens
    if (!s_shopFile) {
        s_shopFile = true;
        dirs();
        if (!util::fileExists(file("phone\\modshop.json"))) util::writeFile(file("phone\\modshop.json"), "{\"seq\":0,\"kinds\":[]}");
        util::writeFile(file("phone\\cards.json"), "{\"seq\":0,\"on\":false,\"seats\":[]}");  // (v1.29) no table is open when the game starts
    }
    if (s == g_lastCatalog) return;
    dirs();
    // Without this file every app only says it is waiting (issue #42). A failed write was neither tried again nor told.
    static int s_failed = 0;
    if (util::writeFile(file("phone\\catalog.json"), s)) { g_lastCatalog = s, s_failed = 0; return; }
    const unsigned long why = GetLastError();
    if (++s_failed == 1) util::log("could not write %s (Windows error %lu): the phone's apps have nothing to show", util::toUtf8(file("phone\\catalog.json")).c_str(), why);
    if (s_failed == 3) util::notify("Vice Living can't save in its own folder, so its phone apps stay empty. Move the game out of Program Files, or allow it in your antivirus.");
}
// Going somewhere waits until the phone is put away (issue #2, v1.11.1): a teleport with the phone in your hand takes it out
// of the hand, the phone closes its app ("the phone is not in the player's hand") and the game's phone stays on screen and
// won't put away. So Look Inside / Go There are held and run once the phone has been away for a moment.
struct Trip { std::string what, act, id; double at = 0, awaySince = 0; };
Trip g_trip;
bool travels(const std::string& what, const std::string& act) {
    return (what == "homes" && (act == "look" || act == "enter" || act == "go")) || ((what == "biz" || what == "garages" || what == "garage") && act == "go");
}
}  // namespace
}  // namespace phone
namespace modshop {  // modshop.cpp (v1.16): the Mod Shop in the Cars app
std::string phoneAct(const std::string& act, const std::string& id);
void tick(double now, bool phoneOut);
bool open();
}
namespace phone {
namespace {
std::string dispatch(const std::string& what, const std::string& act, const std::string& id) {
    if (const char* off = what == "homes" ? nullptr : config::partOff(what)) return std::string(off) + ": switched off in config.ini";  // (the settings are asked for as "homes")
    return what == "homes" ? homes::phoneAct(act, id) : what == "garage" ? garage::phoneAct(act, id)
         : what == "biz" ? biz::phoneAct(act, id) : what == "clothes" ? clothes::phoneAct(act, id)
         : what == "garages" ? garages::phoneAct(act, id) : what == "pets" ? pets::phoneAct(act, id)
         : what == "eco" ? economy::phoneAct(act, id) : what == "shop" ? modshop::phoneAct(act, id) : what == "career" ? career::phoneAct(act, id) : what == "crime" ? crime::phoneAct(act, id) : what == "deal" ? dealer::phoneAct(act, id) : what == "burg" ? burglary::phoneAct(act, id) : what == "clean" ? cleaner::phoneAct(act, id) : what == "config" ? config::act(act) : what == "us" ? feelings::request(act, id) : what == "cards" ? cards::request(act, id) : what == "back" ? backroom::phoneAct(act, id) : what == "eve" ? night::phoneAct(act, id) : what == "word" ? word::phoneAct(act, id) : what == "market" ? market::phoneAct(act, id) : what == "auction" ? auction::phoneAct(act, id) : what == "addons" ? addon::phoneAct(act, id) : what == "world" ? worlds::request(act, id) : std::string("Unknown request");
}
bool phoneOut() { return PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE) != FALSE; }
void tripTick(double now) {
    if (g_trip.what.empty()) return;
    if (now - g_trip.at > 120.0) {
        util::log("phone app: %s %s %s: dropped, the phone stayed out", g_trip.what.c_str(), g_trip.act.c_str(), g_trip.id.c_str());
        g_trip = Trip{};
        return;
    }
    if (phoneOut()) { g_trip.awaySince = 0; return; }
    if (!g_trip.awaySince) { g_trip.awaySince = now; return; }
    if (now - g_trip.awaySince < 0.6) return;  // the put-away animation finishes first
    const Trip t = g_trip;
    g_trip = Trip{};
    util::log("phone app: %s %s %s (phone away): %s", t.what.c_str(), t.act.c_str(), t.id.c_str(), dispatch(t.what, t.act, t.id).c_str());
}

// How it went (v1.21): a purchase's own answer is only "Buying Primo", and what came of it was said in the game's corner. The
// page shows that too: the first message after the answer goes into results.json as "more", once the catalogue has it.
struct Follow { long long seq = 0; double at = 0; std::string answer, more; } g_follow;
void noted(const char* text) {
    if (g_follow.seq && g_follow.more.empty() && util::now() - g_follow.at < 25.0) g_follow.more = text;
}
void followTick() {
    if (g_follow.more.empty()) return;
    writeCatalog();
    g_nextCatalog = util::now() + 15.0;
    util::writeFile(file("phone\\results.json"), "{\"seq\":" + std::to_string(g_follow.seq) + ",\"text\":" + js(g_follow.answer) + ",\"more\":" + js(g_follow.more) + "}");
    g_follow = Follow{};
}

// One request line "<seq>|<what>|<act>|<id>": carried out once (by its seq), answered in results.json. True if it was new.
bool handleRequest(const std::string& raw, double now) {
    const std::string line = util::trim(raw);
    if (line.empty()) return false;
    std::vector<std::string> f;
    size_t a = 0;
    for (size_t b2; (b2 = line.find('|', a)) != std::string::npos; a = b2 + 1) f.push_back(line.substr(a, b2 - a));
    f.push_back(line.substr(a));
    if (f.size() < 4) return false;
    const long long seq = _atoi64(f[0].c_str());
    if (seq <= g_lastSeq) return false;
    g_lastSeq = seq;
    const std::string what = f[1], act = f[2];
    std::string id = f[3];
    if (what == "addons") for (size_t k = 4; k < f.size(); ++k) id += "|" + f[k];  // FOLDER|NAME|KIND
    std::string r;
    // One thing waits for the phone to go away (2026-12-19): a trip and a Rearrange House start both did, and both ran
    // (v1.21: the fitting room and See It in the Room wait the same way)
    const bool rearranges = what == "homes" && (act == "rearrange" || act == "seefurn"), tries = what == "clothes" && (act == "try" || act == "trylook");
    if (rearranges || tries) g_trip = Trip{};
    if (!rearranges) homes::dropRearrangeWait();
    if (!tries) fitting::drop();
    if (travels(what, act) && phoneOut()) {
        g_trip = Trip{what, act, id, now, 0};
        r = "Put the phone away (B, or R) to go";
    } else {
        util::g_onNotify = noted;
        g_follow = Follow{seq, now, "", ""};
        r = dispatch(what, act, id);
        g_follow.answer = r;
        if (what == "shop") g_follow = Follow{};  // the Mod Shop's page has its own answers
    }
    util::log("phone app: %s %s %s: %s", what.c_str(), act.c_str(), id.c_str(), r.c_str());
    const std::string res = "{\"seq\":" + std::to_string(seq) + ",\"text\":" + js(r) + "}";
    util::writeFile(file("phone\\results.json"), res);
    return true;
}

void readRequests(double now) {
    const std::wstring path = file("phone\\requests.txt");
    if (!util::fileExists(path)) return;
    const std::vector<std::string> lines = util::readLines(path);
    bool any = false;
    for (const std::string& raw : lines) any = handleRequest(raw, now) || any;
    if (any) {
        util::writeFile(path, "");
        g_nextCatalog = now + 2.5;  // a purchase is done by then: the apps see it owned
    }
}

}  // namespace

bool tripWaiting() { return !g_trip.what.empty(); }

// Something the apps show has changed: write the catalogue on the next tick.
void touch() { g_nextCatalog = 0; }

// The Mod Shop's list for the vehicle it's open for (modshop.cpp): phone\modshop.json.
void writeShop(const std::string& json) {
    dirs();
    util::writeFile(file("phone\\modshop.json"), json);
}
void cardsFile(const std::string& json) {  // (v1.29) the card table: cards.cpp
    dirs();
    util::writeFile(file("phone\\cards.json"), json);
}

std::string js(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += char(c);
        else if (c < 0x20) o += util::fmt("\\u%04x", c);
        else o += char(c);
    }
    return o + "\"";
}

// ---- the phone: its home screen is a page; the apps are the features' own pages ----
int buildMenu() {
    g_root = ui::create("Phone", "phone");
    ui::get(g_root).phone = true;
    ui::get(g_root).rebuild = [](ui::Menu& m) {
        m.link("Real Estate", homes::phoneRealEstate(), "Homes for sale with photos and prices. Look inside, buy, or go there.").photo("phone\\icons\\realestate.png");
        m.link("Cars", garage::phonePage(), "The car dealer and your own cars.").photo("phone\\icons\\cars.png");
        m.link("Furniture", homes::phoneFurniture(), "Furniture for the home you're in, delivered in front of you.").photo("phone\\icons\\furniture.png");
        m.link("Businesses", biz::phonePage(), "Buy shops, bars, gas stations and motels: they pay every in-game day.").photo("phone\\icons\\businesses.png");
    };
    return g_root;
}

// The phone's two pieces outside Vice Living's folder (v1.16): scripts\vice_living_phone.luau, which VISE runs, and
// plugins\ViceLivingLink.asi, the VISE plugin that starts ViceLivingPhone.exe and carries the apps' messages. The release
// keeps a copy of each in ViceLiving\phone\, so dropping just the mods folder in is enough: at the start they're put in
// place when missing or older. VISE picks the script up at once; a new plugin loads at the next start.
static std::string readBytes(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::string();
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

// Copies src over dst when dst is missing or different. A loaded dst (the plugin) can't be written, but it can be renamed:
// it goes to <dst>.old (deleted at the next start) and the new one takes its name. "" when nothing changed.
static std::string placeCopy(const std::wstring& src, const std::wstring& dst) {
    const std::string want = readBytes(src);
    if (want.empty()) return std::string();
    if (util::fileExists(dst) && readBytes(dst) == want) return std::string();
    if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) return "copied";
    const std::wstring old = dst + L".old";
    DeleteFileW(old.c_str());
    if (MoveFileExW(dst.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING) && CopyFileW(src.c_str(), dst.c_str(), FALSE)) return "replaced";
    util::log("phone apps: could not put %s in place (error %lu)", util::toUtf8(dst).c_str(), GetLastError());
    return "failed";
}

static std::wstring parentDir(std::wstring p) {
    while (!p.empty() && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
    const size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? std::wstring() : p.substr(0, k);
}

// Once, just after the game starts: puts the pieces in place, then (40 s in) says what still keeps the apps from working.
void checkSetup(double now) {
    static double s_at = -1;
    static bool s_restart = false;
    if (s_at < 0) {
        s_at = now + 40.0;
        const std::wstring runner = parentDir(parentDir(util::dataDir()));   // <runner>\mods\ViceLiving\ (or plugins\)
        if (runner.empty()) return;
        DeleteFileW((runner + L"\\plugins\\ViceLivingLink.asi.old").c_str());
        if (config::console()) return;  // (each mod has a folder of its own there: they stay where the player copied them)
        if (CreateDirectoryW((runner + L"\\scripts").c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
            placeCopy(file("phone\\vl_map_homes.png"), runner + L"\\scripts\\vl_map_homes.png");  // the picture of our row in the map's list
            const std::string r = placeCopy(file("phone\\vice_living_phone.luau"), runner + L"\\scripts\\vice_living_phone.luau");
            if (!r.empty()) util::log("phone apps: scripts\\vice_living_phone.luau %s from ViceLiving\\phone", r.c_str());
        }
        const DWORD pa = GetFileAttributesW((runner + L"\\plugins").c_str());
        if (GetModuleHandleW(L"vise_core.dll") && pa != INVALID_FILE_ATTRIBUTES && (pa & FILE_ATTRIBUTE_DIRECTORY)) {
            const std::string r = placeCopy(file("phone\\ViceLivingLink.asi"), runner + L"\\plugins\\ViceLivingLink.asi");
            if (!r.empty()) util::log("phone apps: plugins\\ViceLivingLink.asi %s from ViceLiving\\phone", r.c_str());
            s_restart = r == "copied" || r == "replaced";
        }
        return;
    }
    if (s_at == 0 || now < s_at) return;
    s_at = 0;
    const std::wstring runner = parentDir(parentDir(util::dataDir()));
    std::vector<std::string> miss;
    HMODULE link = GetModuleHandleW(L"ViceLivingLink.asi");
    if (config::console()) {  // VIModLoader doesn't show VISE to a mod like this one, so the link is all there is to ask for
        if (link) return util::log("phone apps: on a console, the link is there");
        util::notify("Vice Living: the phone apps are missing ViceLiving/plugins/ViceLivingLink.asi. See its README.");
        return util::log("phone apps: on a console, and plugins\\ViceLivingLink.asi didn't start (it needs VISE/plugins/vise-luau.asi beside it)");
    }
    if (!GetModuleHandleW(L"vise_core.dll")) miss.push_back("VISE (the phone apps run on it: install VISE 0.6 or newer)");
    else if (s_restart) {
        util::log("phone apps: ViceLivingLink.asi was put into plugins\\ just now: they work from the next start of the game");
        util::notify("Vice Living: the phone apps were set up just now. Restart the game once to use them.");
        return;
    } else if (!link) miss.push_back("plugins\\ViceLivingLink.asi");
    else if (!GetProcAddress(link, "VLL_PhoneUp")) miss.push_back("the new plugins\\ViceLivingLink.asi (an older one is there)");
    if (!runner.empty() && !util::fileExists(runner + L"\\scripts\\vice_living_phone.luau")) miss.push_back("scripts\\vice_living_phone.luau");
    if (!config::simpleMay() && !util::fileExists(file("phone\\ViceLivingPhone.exe"))) miss.push_back("ViceLiving\\phone\\ViceLivingPhone.exe");
    if (!util::fileExists(file("phone\\app\\index.html"))) miss.push_back("ViceLiving\\phone\\app\\");
    if (const std::wstring twin = anotherCopy(); !twin.empty()) {
        util::log("two copies of Vice Living are in this game: this one runs, not %s (a copy older than 1.26 runs all the same)", util::toUtf8(twin).c_str());
        util::notify("There are two copies of Vice Living in this game. Close it and run Install.cmd once: it keeps one, with your homes.");
    }
    if (miss.empty()) { util::log("phone apps: everything they need is in place"); return; }
    std::string list;
    for (const std::string& m : miss) list += (list.empty() ? "" : ", ") + m;
    util::log("phone apps: missing %s. Copy the release's mods folder into the game folder (or run Install.cmd); README: Setup", list.c_str());
    util::notify("Vice Living: the phone apps are missing %s. See Setup in Vice Living's README.", list.c_str());
}

// UI fiber, every frame: the status bar's clock and money; while the studio works, no one walks into the picture.
void tick(double now) {
    checkSetup(now);
    if (g_on) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    }
    // the Mod Shop answers a highlighted part quicker: it goes on the vehicle as you scroll (v1.16)
    if (now >= g_nextRequests) g_nextRequests = now + (modshop::open() || cards::on() || auction::live() ? 0.12 : 0.4), readRequests(now);
    followTick();
    tripTick(now);
    modshop::tick(now, phoneOut());
    if (now >= g_nextCatalog) {
        g_nextCatalog = now + 15.0;
        writeCatalog();
    }
    if (now < g_nextStatus) return;
    g_nextStatus = now + 1.0;
    g_clock = util::fmt("%02d:%02d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES());
    int64_t b[4] = {};
    g_money = wallet::balances(b) == wallet::Result::Ok ? "BuckMe " + homes::moneyText(b[1]) : std::string();
}

std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "open") {
        ui::open();
        ui::push(g_root);
        return "phone open";
    }
    if (sub == "studio") {
        dirs();
        g_ini.load(iniPath());
        const Vector3 p = game::coords(game::me());
        g_ini.set("studio", util::fmt("%.2f,%.2f,%.2f,%.4f", p.x, p.y, p.z, game::heading(game::me())));
        g_ini.save(iniPath(), "Vice Living phone studio: fail.<key>=1 is skipped next time (delete the line to try again)");
        return "studio set here";
    }
    if (sub == "look") {  // look FX FY FZ TX TY TZ [secs]: a camera at F looking at T for a while (testing what's where; you aren't moved)
        float v[7] = {0, 0, 0, 0, 0, 0, 6};
        const int n = sscanf(arg.c_str(), "%f %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
        if (n < 6) return "look FX FY FZ TX TY TZ [secs]";
        jobs::post("look", [v] {
            for (double t0 = util::now(); util::now() - t0 < v[6];) { camAt(game::vec(v[0], v[1], v[2]), game::vec(v[3], v[4], v[5]), 55.f); WAIT(0); }
            camOff();
        });
        return "looking";
    }
    if (sub == "sky") {  // sky X Y Z [heading] [wait] [how many] (see shootSky)
        float v[6] = {0, 0, 0, 0, 0.8f, 0};
        if (g_on || sscanf(arg.c_str(), "%f %f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4, v + 5) < 3) return "phone sky X Y Z [heading] [wait] [how many]";
        dirs(), crashCheck(), g_ini.load(iniPath());
        const Vector3 at = game::vec(v[0], v[1], v[2]);
        const float hd = v[3], w = v[4];
        const int most = int(v[5]);
        jobs::post("Phone studio", [at, hd, w, most] { shootSky(at, hd, w, most); });
        return "shooting in the sky";
    }
    if (sub == "weather") { studioWeather(arg); return arg.empty() ? "the game's weather again" : "weather " + arg; }  // weather [NAME]: to see which has the clearest sky
    if (sub == "stop") { g_stop = true; return "stopping"; }
    if (sub == "status")
        return g_on ? util::fmt("shooting %s: %d new, %d had, %d failed, %d left", g_what.c_str(), g_done, g_had, g_failed, g_left)
                    : util::fmt("idle (last: %d new, %d had, %d failed)", g_done, g_had, g_failed);
    if (sub == "shoot") {
        if (g_on) return "already shooting";
        const std::string what = util::lower(arg.substr(0, arg.find(' ')));
        const int most = arg.find(' ') == std::string::npos ? 0 : atoi(arg.substr(arg.find(' ') + 1).c_str());
        dirs();
        crashCheck();
        g_ini.load(iniPath());
        if (what == "cars") jobs::post("Phone studio", [most] { shootThings(true, most); });
        else if (what == "furniture") jobs::post("Phone studio", [most] { shootThings(false, most); });
        else if (what == "check") {  // shoot check TEXT: furniture with TEXT in its model, with it and without (see shootThings)
            const std::string t = util::lower(arg.find(' ') == std::string::npos ? "" : util::trim(arg.substr(arg.find(' ') + 1)));
            if (t.empty()) return "phone shoot check TEXT";
            CreateDirectoryW(file("phone\\check").c_str(), nullptr);
            jobs::post("Phone studio", [t] { shootThings(false, 0, t); });
        }
        else if (what == "homes") jobs::post("Phone studio", [most] { shootHomes(most); });
        else if (what == "above") jobs::post("Phone studio", [most] { shootAbove(most); });
        else if (what == "biz") jobs::post("Phone studio", [most] { shootBiz(most); });
        else if (what == "garages") jobs::post("Phone studio", [most] { shootGarages(most); });
        else if (what == "pets") {  // shoot pets [N] [TEXT in the model]
            const size_t sp = arg.rfind(' ');
            const std::string only = util::split(arg, ' ').size() > 2 ? util::lower(arg.substr(sp + 1)) : "";
            jobs::post("Phone studio", [most, only] { shootPets(most, only); });
        }
        else if (what == "clothes") {  // shoot clothes [N] [M|F|ITEM[,ITEM...]|sample] (with items, N first: 0 for all)
            std::string only;
            for (const std::string& w : util::split(arg, ' '))
                if (w == "M" || w == "F" || w == "m" || w == "f" || (w.size() >= 8 && w.find_first_not_of("0123456789abcdefABCDEF,") == std::string::npos))
                    only = w.size() == 1 ? std::string(1, char(toupper(w[0]))) : w;
                else if (w == "sample") only = "SAMPLE";
            jobs::post("Phone studio", [most, only] { shootClothes(most, only); });
        }
        else if (what == "looks") {  // shoot looks [N] [M|F|part of a key]
            const std::vector<std::string> w = util::split(arg, ' ');
            const std::string t = w.size() > 1 && atoi(w.back().c_str()) == 0 ? w.back() : "";
            jobs::post("Phone studio", [most, t] { shootLooks(most, t); });
        }
        else if (what == "salon" || what == "tatscan") {  // shoot salon|tatscan [N] [M|F|ITEM,ITEM...]
            std::string only;
            for (const std::string& w : util::split(arg, ' ')) if (w == "M" || w == "F" || w.size() >= 8) only = w;
            jobs::post("Phone studio", [most, only, scan = what == "tatscan"] { shootSalon(most, only, scan); });
        }
        else return "phone shoot cars|furniture|homes|biz|garages|clothes [how many]";
        return "shooting " + what;
    }
    return "phone open | studio | shoot cars|furniture|homes|biz [N] | stop | status";
}

int bodyPartOf(const std::string& c) { return clothesPart(c); }  // for the fitting room

}  // namespace phone

namespace phoneui {
std::string clockText() { return phone::g_clock; }
std::string moneyText() { return phone::g_money; }
}  // namespace phoneui
