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

#include "kerosene.h"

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
// 60% of the window's width at 16:9, right of the middle (the minimap and the game's messages are on the left), 480 x 270.
constexpr int kCropX = 37, kCropW = 60;
bool grab(const std::wstring& path, std::string* why) {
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
    const int dw = 480, dh = 270;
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
    for (const char* d : {"phone", "phone\\cars", "phone\\furniture", "phone\\homes", "phone\\biz", "phone\\icons"})
        CreateDirectoryW(file(d).c_str(), nullptr);
}
void wait(double s) {
    const double end = util::now() + s;
    while (util::now() < end) WAIT(0);
}
bool stopNow() {
    if (g_stop) return true;
    if (ui::anyInputHeld()) {  // you picked up the controller: the game is yours again
        util::log("phone studio: stopped, you pressed something");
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
    CAM::POINT_CAM_AT_COORD(g_cam, aim);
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
void begin(const char* what, int left) {
    ui::close();
    dirs();
    g_ini.load(iniPath());
    const Ped me = game::me();
    g_saved.at = game::coords(me), g_saved.heading = game::heading(me);
    g_saved.hh = CLOCK::GET_CLOCK_HOURS(), g_saved.mm = CLOCK::GET_CLOCK_MINUTES();
    CLOCK::SET_CLOCK_TIME(13, 0, 0, FALSE);
    CLOCK::PAUSE_CLOCK(TRUE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(me, FALSE);
    g_on = true, g_stop = false;
    g_done = g_had = g_failed = 0, g_left = left, g_what = what;
    util::log("phone studio: %s, %d to look at", what, left);
}
void end() {
    camOff();
    const Ped me = game::me();
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    landAt(g_saved.at, teleport::Mode::Exact, g_saved.heading, true);
    CLOCK::SET_CLOCK_TIME(g_saved.hh, g_saved.mm, 0, FALSE);
    CLOCK::PAUSE_CLOCK(FALSE, FALSE);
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
    d.ok = std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.02f && l > 0.02f && h > 0.02f && w < 80.f && l < 80.f && h < 40.f;
    return d;
}
// A 3/4 view of what stands at `e`: from the studio's side, 15 degrees down, far enough to fit it in the picture.
void frame(const Entity& e, const Dims& d, Vector3 toCam) {
    const Vector3 c = game::coords(e);
    const float w = d.ok ? d.mx.x - d.mn.x : 2.f, l = d.ok ? d.mx.y - d.mn.y : 2.f, h = d.ok ? d.mx.z - d.mn.z : 1.5f;
    const float zc = d.ok ? (d.mn.z + d.mx.z) * 0.5f : 0.6f;
    const float size = std::max(w, l);
    const float dist = std::max({size * 1.75f, h * 2.7f, 1.1f});
    const Vector3 at = game::vec(c.x, c.y, c.z + zc);
    camAt(game::vec(at.x + toCam.x * dist, at.y + toCam.y * dist, at.z + dist * 0.27f), at, 40.f);
}

void shootThings(bool cars, int most) {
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
            jobs.push_back({util::modelKey(m), m, "phone\\furniture\\" + m + ".jpg"});
        }
    }
    begin(cars ? "cars" : "furniture", int(jobs.size()));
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
        if (util::fileExists(file(j.path))) { ++g_had; continue; }
        const std::string key = (cars ? "car." : "furn.") + j.model;
        if (failedBefore(key)) continue;
        ++made;
        now(key);
        MISC::CLEAR_AREA(spot, 8.f, 0);
        std::string why;
        Dims d = dims(j.key);
        if (cars) {
            Vehicle v;
            if (!vspawn::vehicle(j.key, spot, faceHeading, &v, &why)) { fail(key, why); continue; }
            VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
            wait(0.4);
            frame(v, d, toCam);
            wait(1.3);
            if (grab(file(j.path), &why)) ++g_done; else fail(key, why);
            game::deleteEntity(v);
        } else {
            if (!game::loadModel(j.key, 6000)) { fail(key, "no such model"); continue; }
            Object o;
            const Vector3 at = game::vec(spot.x, spot.y, spot.z - (d.ok ? std::min(0.f, d.mn.z) : 0.f));
            const bool ok = vspawn::object(j.key, at, &o, &why);
            game::releaseModel(j.key);
            if (!ok) { fail(key, why); continue; }
            ENTITY::SET_ENTITY_HEADING(o, faceHeading);
            ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
            frame(o, d, toCam);
            wait(1.0);
            if (grab(file(j.path), &why)) ++g_done; else fail(key, why);
            game::deleteEntity(o);
        }
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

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
        if (!landAt(stand, teleport::Mode::Ground)) { fail(key, "couldn't land there"); continue; }
        wait(2.5);
        stand = game::coords(game::me());
        homes::photoView(i, &stand, &cam, &look);  // the roof is found once it's streamed in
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
void bizView(const Vector3& place, const Vector3& street, Vector3* cam, Vector3* look) {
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
        bizView(place, sp, &cam, &look);
        camAt(cam, look, 55.f);
        wait(2.0);
        std::string why;
        if (grab(file(path), &why)) ++g_done; else fail(key, why);
        DeleteFileW(file("phone\\studio-now.txt").c_str());
    }
    end();
}

// ---- the game's own phone (phone-kit apps, scripts\phone_kit\apps\kero-*): files they read and append to ----
// catalog.json: every home, piece of furniture, car and business with its price and whether you own it.
// requests.txt: lines "<seq>|<homes|garage|biz>|<action>|<id>" the apps append; carried out here, on the UI fiber, the
// way the menu rows do it. results.json: the last request's answer.
double g_nextCatalog = 3.0, g_nextRequests = 0;
std::string g_lastCatalog;
long long g_lastSeq = 0;
void writeCatalog() {
    int64_t b[4] = {};
    const bool money = wallet::balances(b) == wallet::Result::Ok;
    const std::string s = "{" + homes::phoneJson() + "," + garage::phoneJson() + "," + biz::phoneJson() +
                          util::fmt(",\"cash\":%lld,\"bank\":%lld}", money ? (long long)b[0] : -1LL, money ? (long long)b[1] : -1LL);
    if (s == g_lastCatalog) return;
    g_lastCatalog = s;
    dirs();
    util::writeFile(file("phone\\catalog.json"), s);
}
void readRequests(double now) {
    const std::wstring path = file("phone\\requests.txt");
    if (!util::fileExists(path)) return;
    const std::vector<std::string> lines = util::readLines(path);
    bool any = false;
    for (const std::string& raw : lines) {
        const std::string line = util::trim(raw);
        if (line.empty()) continue;
        std::vector<std::string> f;
        size_t a = 0;
        for (size_t b2; (b2 = line.find('|', a)) != std::string::npos; a = b2 + 1) f.push_back(line.substr(a, b2 - a));
        f.push_back(line.substr(a));
        if (f.size() < 4) continue;
        const long long seq = _atoi64(f[0].c_str());
        if (seq <= g_lastSeq) continue;
        g_lastSeq = seq;
        any = true;
        const std::string what = f[1], act = f[2], id = f[3];
        const std::string r = what == "homes" ? homes::phoneAct(act, id) : what == "garage" ? garage::phoneAct(act, id)
                            : what == "biz" ? biz::phoneAct(act, id) : std::string("Unknown request");
        util::log("phone app: %s %s %s: %s", what.c_str(), act.c_str(), id.c_str(), r.c_str());
        util::writeFile(file("phone\\results.json"), util::fmt("{\"seq\":%lld,\"text\":%s}", seq, js(r).c_str()));
    }
    if (any) {
        util::writeFile(path, "");
        g_nextCatalog = now + 2.5;  // a purchase is done by then: the apps see it owned
    }
}

}  // namespace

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

// UI fiber, every frame: the status bar's clock and money; while the studio works, no one walks into the picture.
void tick(double now) {
    if (g_on) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    }
    if (now >= g_nextRequests) g_nextRequests = now + 0.4, readRequests(now);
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
        else if (what == "homes") jobs::post("Phone studio", [most] { shootHomes(most); });
        else if (what == "biz") jobs::post("Phone studio", [most] { shootBiz(most); });
        else return "phone shoot cars|furniture|homes|biz [how many]";
        return "shooting " + what;
    }
    return "phone open | studio | shoot cars|furniture|homes|biz [N] | stop | status";
}

}  // namespace phone

namespace phoneui {
std::string clockText() { return phone::g_clock; }
std::string moneyText() { return phone::g_money; }
}  // namespace phoneui
