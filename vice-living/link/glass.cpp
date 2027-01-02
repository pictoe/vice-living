// The phone's pages straight into one picture on the graphics card (v1.31, issues #64 and #45).
//
// Up to 1.30 every page was a file, and VISE made a new texture for it: two milliseconds of the game's time, and hundreds of textures made and
// thrown away while somebody scrolls. From 1.2.5 on, VISE copies new pixels into the picture that's there when the same name comes again in the
// same size (picture_rgba); 1.2.6 repaired a freeze in that. So the pages keep one picture, "vl_page", for as long as the game runs.
//
// Runners that draw with an engine of their own could go on showing an old page (issue #33 had that with equal sizes). So it's tried first, once in
// every run of the game: a small picture that nobody sees gets new pixels until VISE's log says they went into the one that was there. Until then,
// and wherever that line never comes, the pages go out as files like before.
#include "glass.h"

#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

namespace glass {
namespace {
using namespace Gdiplus::DllExports;
// What we need of VISE's vise_gameui_api_v1 (MIT, see LICENSE-VISE): its head, and two entries by their place. New ones are only added at its end.
struct Head { uint32_t size, version, available, reserved; void* ctx; };
constexpr size_t kRelease = 296, kRgba = 592;
using Release = vise_status_t(VISE_CALL*)(void*, uint64_t);
using Rgba = vise_status_t(VISE_CALL*)(void*, const char*, uint32_t, uint32_t, const uint8_t*, size_t, uint64_t*);
using GetApi = int(VISE_CALL*)(void*, uint32_t);

enum State { Waiting, Trying, On, Never };
const char* const kPage = "vl_page";
const char* const kTry = "vl_glass_try";
constexpr int kWide = 300, kHigh = 260;  // no other picture has this size: of two alike VISE takes none, and our icons are 256 x 256. It leaves smaller ones to the game
constexpr int kTries = 24;       // a quarter of a second apart, and only while an app is on screen
constexpr double kBetween = 0.25, kAgain = 0.12;

const vise_host_api_v1* g_host = nullptr;
void (*g_say)(const std::string&) = nullptr;
bool (*g_files)() = nullptr;
vise_handle_t g_tick{};
void* g_ctx = nullptr;
Rgba g_rgba = nullptr;
Release g_release = nullptr;
std::atomic<int> g_state{Waiting};
std::atomic<bool> g_open{false}, g_back{false};
int g_tries = 0;
uint64_t g_tryKey = 0;           // the small picture, let go of a moment after the script stopped drawing it
double g_since = 0;
uint64_t g_seen = 0;             // how far VISE's log has been read

struct Pic { std::vector<uint8_t> px; int w = 0, h = 0, seq = 0; std::string line; };  // line: the message it came with
std::mutex g_lock;               // guards the next two
Pic g_next;
bool g_has = false;
Pic g_shown;                     // the last one handed over; tick thread only
bool g_twice = false;            // ... which goes over a second time
double g_after = 0;

void note(vise_log_level_t level, const std::string& s) {
    const std::string t = "[ViceLiving] phone: " + s;
    if (g_host && g_host->log) g_host->log(g_host->ctx, level, vise_str_view_t{t.data(), t.size()});
}
struct Found { bool on = false, off = false; };
void VISE_CALL onLine(void* user, uint64_t, vise_log_level_t, vise_str_view_t m) {
    const std::string s(m.data ? m.data : "", m.data ? m.len : 0);
    if (s.compare(0, 15, "game ui picture") != 0) return;
    if (s.find("in-place update on") != std::string::npos) static_cast<Found*>(user)->on = true;
    if (s.find("in-place hooks unavailable") != std::string::npos) static_cast<Found*>(user)->off = true;
}
Found readLog() {
    Found f;
    g_host->read_log(g_host->ctx, g_seen, &onLine, &f, &g_seen);
    return f;
}
// 1.2.6 and newer; its number is what vise-bundle.json beside vise_core.dll says
bool newEnough(HMODULE core) {
    wchar_t p[MAX_PATH];
    const DWORD n = GetModuleFileNameW(core, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    std::wstring at(p, n);
    at = at.substr(0, at.find_last_of(L"\\/") + 1) + L"vise-bundle.json";
    FILE* f = _wfopen(at.c_str(), L"rb");
    if (!f) return false;
    char b[2048];
    const size_t k = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[k] = 0;
    int x = 0, y = 0, z = 0;
    const char* v = strstr(b, "\"version\"");
    if (!v || sscanf(v + 9, " : \"%d.%d.%d", &x, &y, &z) < 2) return false;
    return x * 1000000 + y * 1000 + z >= 1002006;
}
bool findVise() {
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const auto get = core ? reinterpret_cast<GetApi>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_gameui_api"))) : nullptr;
    if (!get || !newEnough(core)) return false;
    alignas(8) unsigned char t[kRgba + sizeof(void*)] = {};
    if (!get(t, uint32_t(sizeof t))) return false;
    Head h;
    memcpy(&h, t, sizeof h);
    if (h.size < sizeof t || !h.ctx) return false;
    g_ctx = h.ctx;
    memcpy(&g_rgba, t + kRgba, sizeof g_rgba);
    memcpy(&g_release, t + kRelease, sizeof g_release);
    return g_rgba && g_release;
}
std::string hex(uint64_t k) { char b[24]; snprintf(b, sizeof b, "0x%016llX", static_cast<unsigned long long>(k)); return b; }
void never(const std::string& why) {
    g_state = Never;
    note(VISE_LOG_INFO, "the pages go to the game as files (" + why + ")");
}
void tryIt(double now) {
    if (!g_open || now - g_since < kBetween) return;
    g_since = now;
    if (g_tries == 0) {
        if (g_files && g_files()) return never("chosen in config.ini");
        if (!findVise()) return never("putting them into one picture needs VISE 1.2.6 or newer");
    }
    const Found f = readLog();
    const bool works = f.on, cant = f.off || g_tries >= kTries;
    if (works || cant) {
        g_say("{\"t\":\"try\"}");
        g_since = now;
        if (!works) return never(f.off ? "VISE can't change a picture in place here" : "VISE made a new picture every time");
        g_state = On;
        return note(VISE_LOG_INFO, "the pages share one picture from here on (VISE copies them in place)");
    }
    std::vector<uint8_t> px(size_t(kWide) * kHigh * 4, uint8_t(g_tries * 7));
    for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    uint64_t key = 0;
    if (g_rgba(g_ctx, kTry, kWide, kHigh, px.data(), px.size(), &key) == VISE_OK && key) {
        g_tryKey = key;
        if (g_tries == 0) g_say("{\"t\":\"try\",\"key\":\"" + hex(key) + "\",\"name\":\"" + kTry + "\"}");
        g_state = Trying;
    }
    ++g_tries;
}
bool put(const Pic& p, uint64_t* key) { return g_rgba(g_ctx, kPage, uint32_t(p.w), uint32_t(p.h), p.px.data(), p.px.size(), key) == VISE_OK && *key; }
void VISE_CALL tick(void*, double dt) {
    static double now = 0;
    now += dt;
    if (g_state == Waiting || g_state == Trying) return tryIt(now);
    if (g_tryKey && now - g_since > 1) { if (g_release(g_ctx, g_tryKey) == VISE_OK || now - g_since > 20) g_tryKey = 0; }
    if (g_state != On) return;
    bool fresh = false;
    {
        std::lock_guard<std::mutex> g(g_lock);
        if (g_has) std::swap(g_shown, g_next), g_has = false, fresh = true;
    }
    uint64_t key = 0;
    if (fresh) {
        if (!put(g_shown, &key)) {
            never("VISE didn't take a page any more");
            if (!g_shown.line.empty()) g_say(g_shown.line);
            else g_back = true;
            return;
        }
        g_say("{\"t\":\"frame\",\"key\":\"" + hex(key) + "\",\"name\":\"" + kPage + "\",\"w\":" + std::to_string(g_shown.w) + ",\"h\":" + std::to_string(g_shown.h) + ",\"seq\":" + std::to_string(g_shown.seq) + "}");
        g_twice = true, g_after = now;
    } else if (g_twice && now - g_after > kAgain) {
        g_twice = false;  // VISE leaves a page out, without a word, while the card still has the last one to copy: the newest goes over twice
        put(g_shown, &key);
    }
}
void hand(std::vector<uint8_t>&& px, int w, int h, int seq, std::string line) {
    std::lock_guard<std::mutex> g(g_lock);
    g_next.px = std::move(px), g_next.w = w, g_next.h = h, g_next.seq = seq, g_next.line = std::move(line), g_has = true;
}
int number(const std::string& j, const char* key) {
    const std::string k = std::string("\"") + key + "\":";
    const size_t p = j.find(k);
    return p == std::string::npos ? 0 : atoi(j.c_str() + p + k.size());
}
}  // namespace

void start(const vise_host_api_v1* host, void (*toLuau)(const std::string&), bool (*files)()) {
    const size_t need = offsetof(vise_host_api_v1, read_log) + sizeof(host->read_log);
    g_host = host, g_say = toLuau, g_files = files;
    if (host->abi_minor < 7 || host->size < need || !host->read_log || !host->register_tick || host->register_tick(host->ctx, &tick, nullptr, &g_tick) != VISE_OK) g_state = Never;
}
void stop() {
    if (!g_host) return;
    if (vise_handle_valid(g_tick) && g_host->unregister_tick) g_host->unregister_tick(g_host->ctx, g_tick);
    g_tick = vise_handle_t{};
    g_state = Never, g_host = nullptr;
}
void opened(bool is) {
    g_open = is;
    if (is && g_state == On && g_files && g_files()) never("chosen in config.ini");
}
bool on() { return g_state == On; }
bool tookBack() { return g_back.exchange(false); }

void page(const uint32_t* px, int w, int h, int seq, bool light) {
    static uint8_t as[256];
    if (!as[255]) for (int i = 0; i < 256; ++i) { const double c = i / 255.0; as[i] = uint8_t((c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4)) * 255 + .5); }  // (as paint::png)
    std::vector<uint8_t> o(size_t(w) * size_t(h) * 4);
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
        const uint8_t r = uint8_t(px[i] >> 16), g = uint8_t(px[i] >> 8), b = uint8_t(px[i]);
        o[i * 4] = light ? as[r] : r, o[i * 4 + 1] = light ? as[g] : g, o[i * 4 + 2] = light ? as[b] : b, o[i * 4 + 3] = 255;
    }
    hand(std::move(o), w, h, seq, "");
}
bool frame(const std::wstring& scripts, const std::string& line) {
    if (!on()) return false;
    constexpr int kW = 690, kH = 1206;
    const size_t a = line.find("\"path\":\"");
    if (a == std::string::npos) return false;
    const std::string rel = line.substr(a + 8, line.find('"', a + 8) - a - 8);
    if (rel.compare(0, 19, "vice_living/frames/") != 0 || rel.find("..") != std::string::npos) return false;
    static ULONG_PTR token = 0;
    if (!token) { Gdiplus::GdiplusStartupInput in; if (GdiplusStartup(&token, &in, nullptr) != 0) { token = 0; return false; } }
    std::wstring file = scripts + L"\\" + std::wstring(rel.begin(), rel.end());
    std::replace(file.begin(), file.end(), L'/', L'\\');
    Gdiplus::GpBitmap* bmp = nullptr;
    if (GdipCreateBitmapFromFile(file.c_str(), &bmp) != 0 || !bmp) return false;
    UINT w = 0, h = 0;
    GdipGetImageWidth(bmp, &w), GdipGetImageHeight(bmp, &h);
    bool ok = false;
    if (w >= UINT(kW) && h >= UINT(kH)) {  // (a little larger than the page: own_size.rs in the host; its part is at the top left)
        const Gdiplus::GpRect r(0, 0, kW, kH);
        Gdiplus::BitmapData d{};
        if (GdipBitmapLockBits(bmp, &r, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &d) == 0) {
            std::vector<uint32_t> px(size_t(kW) * kH);
            for (int y = 0; y < kH; ++y) memcpy(&px[size_t(y) * kW], static_cast<const uint8_t*>(d.Scan0) + ptrdiff_t(y) * d.Stride, size_t(kW) * 4);
            GdipBitmapUnlockBits(bmp, &d);
            std::vector<uint8_t> o(px.size() * 4);
            for (size_t i = 0; i < px.size(); ++i) o[i * 4] = uint8_t(px[i] >> 16), o[i * 4 + 1] = uint8_t(px[i] >> 8), o[i * 4 + 2] = uint8_t(px[i]), o[i * 4 + 3] = 255;
            hand(std::move(o), kW, kH, number(line, "seq"), line);
            ok = true;
        }
    }
    GdipDisposeImage(bmp);
    return ok;
}
}  // namespace glass
