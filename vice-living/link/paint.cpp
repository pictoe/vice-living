#define NOMINMAX
#include "paint.h"

#include <windows.h>
#include <objidl.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

#include "jsre.h"

namespace paint {
namespace {
using namespace Gdiplus::DllExports;
using ustr = std::u16string;
constexpr float kWide = 345, kSide = 12, kIn = kWide - 2 * kSide;
constexpr uint32_t kWhite = 0xFAFAFA, kMoney = 0x3dd68c, kGround = 0xFF09090B;

// ---- where it goes ---------------------------------------------------------------------------------------------------
uint32_t* g_px = nullptr;
int g_w = 0, g_h = 0;
float g_s = 2, g_top = 0;  // device pixels for one unit; the page's place
bool g_on = false, g_rtl = false;  // painting, or only measuring
Gdiplus::GpGraphics* g_g = nullptr;
uint32_t g_color = kMoney, g_deep = 0;
std::wstring g_dir;

uint32_t a(uint32_t rgb, float alpha) { return uint32_t(std::min(255.f, std::max(0.f, alpha * 255 + .5f))) << 24 | (rgb & 0xFFFFFF); }
uint32_t mix(uint32_t x, uint32_t y, float t) {  // t of x in y
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= uint32_t((x >> s & 255) * t + (y >> s & 255) * (1 - t) + .5f) << s;
    return o;
}
void blend(uint32_t* p, uint32_t argb, float cover) {
    const uint32_t k = uint32_t((argb >> 24) * cover + .5f);
    if (!k) return;
    if (k >= 255) { *p = 0xFF000000 | argb; return; }
    uint32_t o = 0xFF000000;
    for (int s = 0; s < 24; s += 8) { const uint32_t v = (argb >> s & 255) * k + (*p >> s & 255) * (255 - k) + 127; o |= (v / 255) << s; }
    *p = o;
}
struct Box { int x0, y0, x1, y1; };
Box device(float x, float y, float w, float h) {
    if (g_rtl) x = kWide - x - w;
    return {int(std::floor(x * g_s + .5f)), int(std::floor((y - g_top) * g_s + .5f)), int(std::floor((x + w) * g_s + .5f)), int(std::floor((y + h - g_top) * g_s + .5f))};
}
float cover(const Box& b, float r, int x, int y) {  // how much of a pixel a box with round corners takes
    const float hx = (b.x1 - b.x0) * .5f, hy = (b.y1 - b.y0) * .5f;
    const float qx = std::fabs(x + .5f - (b.x0 + hx)) - hx + r, qy = std::fabs(y + .5f - (b.y0 + hy)) - hy + r;
    const float d = std::sqrt(std::max(qx, 0.f) * std::max(qx, 0.f) + std::max(qy, 0.f) * std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
    return std::min(1.f, std::max(0.f, .5f - d));
}
template <class Color> void fill(const Box& b, float r, Color color) {
    const int ri = int(std::ceil(r));
    for (int y = std::max(0, b.y0); y < std::min(g_h, b.y1); ++y) {
        uint32_t* const row = g_px + size_t(y) * size_t(g_w);
        const bool corner = y < b.y0 + ri || y >= b.y1 - ri;
        for (int x = std::max(0, b.x0); x < std::min(g_w, b.x1); ++x)
            blend(row + x, color(x, y), corner && (x < b.x0 + ri || x >= b.x1 - ri) ? cover(b, r, x, y) : 1);
    }
}
void box(float x, float y, float w, float h, float r, uint32_t argb) {
    if (!g_on || w <= 0 || h <= 0) return;
    const Box b = device(x, y, w, h);
    fill(b, std::min(r * g_s, std::min(b.x1 - b.x0, b.y1 - b.y0) * .5f), [&](int, int) { return argb; });
}
void ring(float x, float y, float w, float h, float r, float wide, uint32_t argb) {
    if (!g_on) return;
    const Box b = device(x, y, w, h);
    const int t = std::max(1, int(wide * g_s + .5f));
    const Box in{b.x0 + t, b.y0 + t, b.x1 - t, b.y1 - t};
    const float ro = std::min(r * g_s, std::min(b.x1 - b.x0, b.y1 - b.y0) * .5f), ri = std::max(0.f, ro - t);
    const int edge = int(std::ceil(ro)) + t;
    for (int yy = std::max(0, b.y0); yy < std::min(g_h, b.y1); ++yy) {
        const bool end = yy < b.y0 + edge || yy >= b.y1 - edge;
        for (int xx = std::max(0, b.x0); xx < std::min(g_w, b.x1); ++xx) {
            if (!end && xx >= b.x0 + t && xx < b.x1 - t) { xx = b.x1 - t - 1; continue; }
            blend(g_px + size_t(yy) * size_t(g_w) + xx, argb, cover(b, ro, xx, yy) - cover(in, ri, xx, yy));
        }
    }
}
void slope(float x, float y, float w, float h, float r, uint32_t from, uint32_t to) {  // from one corner to the other
    if (!g_on) return;
    const Box b = device(x, y, w, h);
    const float n = float(std::max(1, b.x1 - b.x0 + b.y1 - b.y0));
    fill(b, r * g_s, [&](int xx, int yy) { return 0xFF000000 | mix(to, from, float(xx - b.x0 + yy - b.y0) / n); });
}

// ---- photos ----------------------------------------------------------------------------------------------------------
struct Photo { std::vector<uint32_t> px; uint64_t used; };
std::map<std::wstring, Photo> g_photos;
uint64_t g_clock = 0;
size_t g_held = 0;
const Photo* photo(const ustr& file, int w, int h, bool whole) {  // covers w x h, or stands in it as a whole
    if (w <= 0 || h <= 0 || w > 2000 || h > 2000) return nullptr;
    std::wstring path = g_dir + L"\\" + std::wstring(file.begin(), file.end());
    for (wchar_t& c : path) if (c == '/') c = '\\';
    const std::wstring key = path + L"|" + std::to_wstring(w) + L"|" + std::to_wstring(h) + (whole ? L"w" : L"c");
    auto it = g_photos.find(key);
    if (it == g_photos.end()) {
        Photo p{{}, 0};
        Gdiplus::GpImage* img = nullptr;
        UINT iw = 0, ih = 0;
        if (GdipLoadImageFromFile(path.c_str(), &img) == 0 && img) {
            GdipGetImageWidth(img, &iw), GdipGetImageHeight(img, &ih);
            if (iw && ih) {
                p.px.assign(size_t(w) * size_t(h), 0);
                Gdiplus::GpBitmap* to = nullptr;
                Gdiplus::GpGraphics* g = nullptr;
                if (GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(p.px.data()), &to) == 0 && GdipGetImageGraphicsContext(to, &g) == 0) {
                    GdipSetInterpolationMode(g, Gdiplus::InterpolationModeHighQualityBicubic), GdipSetPixelOffsetMode(g, Gdiplus::PixelOffsetModeHalf);
                    const float k = whole ? std::min(float(w) / iw, float(h) / ih) : std::max(float(w) / iw, float(h) / ih);
                    const float dw = iw * k, dh = ih * k;
                    Gdiplus::GpImageAttributes* at = nullptr;
                    GdipCreateImageAttributes(&at), GdipSetImageAttributesWrapMode(at, Gdiplus::WrapModeTileFlipXY, 0, FALSE);  // no pale edges
                    GdipDrawImageRectRect(g, img, (w - dw) / 2, (h - dh) / 2, dw, dh, 0, 0, float(iw), float(ih), Gdiplus::UnitPixel, at, nullptr, nullptr);
                    GdipDisposeImageAttributes(at), GdipFlush(g, Gdiplus::FlushIntentionSync);
                }
                if (g) GdipDeleteGraphics(g);
                if (to) GdipDisposeImage(to);
            }
            GdipDisposeImage(img);
        }
        g_held += p.px.size();
        it = g_photos.emplace(key, std::move(p)).first;
        while (g_held > (12u << 20) / 4 * 3 && g_photos.size() > 1) {  // 36 MB of them at most
            auto old = g_photos.end();
            for (auto k = g_photos.begin(); k != g_photos.end(); ++k) if (k != it && (old == g_photos.end() || k->second.used < old->second.used)) old = k;
            g_held -= old->second.px.size(), g_photos.erase(old);
        }
    }
    it->second.used = ++g_clock;
    return it->second.px.empty() ? nullptr : &it->second;
}
bool picture(const ustr& file, float x, float y, float w, float h, float r, bool whole = false) {
    if (!g_on || file.empty()) return false;
    const Box b = device(x, y, w, h);
    if (b.y1 <= 0 || b.y0 >= g_h) return true;
    const Photo* const p = photo(file, b.x1 - b.x0, b.y1 - b.y0, whole);
    if (!p) return false;
    fill(b, r * g_s, [&](int xx, int yy) {
        const uint32_t c = p->px[size_t(yy - b.y0) * size_t(b.x1 - b.x0) + size_t(xx - b.x0)], al = c >> 24;
        if (al == 255 || !al) return c;
        uint32_t o = al << 24;
        for (int s = 0; s < 24; s += 8) o |= std::min(255u, (c >> s & 255) * 255 / al) << s;
        return o;
    });
    return true;
}

// ---- letters ---------------------------------------------------------------------------------------------------------
enum { kPlain, kSemi, kBold };
enum { kNear, kMid, kFar };
std::map<int, Gdiplus::GpFont*> g_fonts;
std::map<int, Gdiplus::GpStringFormat*> g_ways;
ULONG_PTR g_token = 0;
int script(const ustr& s) {  // which letters it needs
    int k = 0;
    for (char16_t c : s) {
        if ((c >= 0x2E80 && c < 0xA000) || (c >= 0xAC00 && c < 0xD7B0) || (c >= 0xF900 && c < 0xFB00) || c >= 0xFF00) return 1;
        if ((c >= 0x2190 && c < 0x2C00) || (c >= 0xD800 && c < 0xE000)) k = 2;
    }
    return k;
}
Gdiplus::GpFont* font(float size, int weight, int letters) {
    const int key = int(size * 10) * 16 + weight * 4 + letters;
    const auto it = g_fonts.find(key);
    if (it != g_fonts.end()) return it->second;
    static const wchar_t* const kNames[3][3][5] = {
        {{L"Segoe UI", L"Arial", L"Liberation Sans", L"DejaVu Sans", nullptr}, {L"Segoe UI Semibold", L"Segoe UI", L"Arial", L"Liberation Sans", L"DejaVu Sans"}, {L"Segoe UI", L"Arial", L"Liberation Sans", L"DejaVu Sans", nullptr}},
        {{L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"Segoe UI", L"Arial"}, {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"Segoe UI", L"Arial"}, {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"Segoe UI", L"Arial"}},
        {{L"Segoe UI Symbol", L"DejaVu Sans", L"Segoe UI", L"Arial", nullptr}, {L"Segoe UI Symbol", L"DejaVu Sans", L"Segoe UI", L"Arial", nullptr}, {L"Segoe UI Symbol", L"DejaVu Sans", L"Segoe UI", L"Arial", nullptr}}};
    Gdiplus::GpFont* f = nullptr;
    for (const wchar_t* n : kNames[letters][weight]) {
        Gdiplus::GpFontFamily* fam = nullptr;
        if (!n || GdipCreateFontFamilyFromName(n, nullptr, &fam) != 0 || !fam) continue;
        const bool bold = weight == kBold || (weight == kSemi && !wcsstr(n, L"Semibold"));
        if (GdipCreateFont(fam, size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel, &f) != 0) f = nullptr;
        GdipDeleteFontFamily(fam);
        if (f) break;
    }
    return g_fonts[key] = f;
}
Gdiplus::GpStringFormat* way(int align, bool wrap) {
    const int key = align * 4 + wrap * 2 + g_rtl;
    const auto it = g_ways.find(key);
    if (it != g_ways.end()) return it->second;
    Gdiplus::GpStringFormat* f = nullptr;
    GdipCreateStringFormat((g_rtl ? 1 : 0) | (wrap ? 0x2000 : 0x1000), 0, &f);
    GdipSetStringFormatAlign(f, Gdiplus::StringAlignment(align)), GdipSetStringFormatTrimming(f, Gdiplus::StringTrimmingEllipsisCharacter);
    return g_ways[key] = f;
}
struct Size { float w, h; };
std::unordered_map<std::string, Size> g_sizes;
Size measure(const ustr& s, float size, int weight, float w, bool wrap) {
    if (s.empty()) return {0, 0};
    std::string key(reinterpret_cast<const char*>(s.data()), s.size() * 2);
    key += char(weight), key += char(wrap), key += std::to_string(int(size * 10)) + "," + std::to_string(int(w * 4)) + (g_rtl ? "r" : "");
    const auto it = g_sizes.find(key);
    if (it != g_sizes.end()) return it->second;
    Gdiplus::GpFont* const f = font(size, weight, script(s));
    const Gdiplus::RectF room(0, 0, w + size / 3, 4000);
    Gdiplus::RectF got;
    if (!f || GdipMeasureString(g_g, reinterpret_cast<const wchar_t*>(s.data()), int(s.size()), f, &room, way(kNear, wrap), &got, nullptr, nullptr) != 0) return {0, size * 1.33f};
    if (g_sizes.size() > 4000) g_sizes.clear();
    return g_sizes[key] = {std::max(0.f, got.Width - size / 3), got.Height};
}
// Text in a box as wide as w; returns how high it is. lines 0: as many as it takes.
float text(const ustr& s, float size, int weight, uint32_t argb, float x, float y, float w, int align = kNear, int lines = 0) {
    if (s.empty()) return 0;
    const bool wrap = lines != 1;
    float h = measure(s, size, weight, w, wrap).h;
    const float one = lines ? measure(u"Ag", size, weight, 1000, false).h : 0;
    if (lines > 1) h = std::min(h, one * lines);
    if (!g_on || y - g_top + h < 0 || (y - g_top) * g_s > g_h) return h;
    Gdiplus::GpFont* const f = font(size, weight, script(s));
    Gdiplus::GpSolidFill* b = nullptr;
    if (!f || GdipCreateSolidFill(argb, &b) != 0) return h;
    const float m = size / 6;
    const Gdiplus::RectF room((g_rtl ? kWide - x - w : x) - m, y - g_top, w + 2 * m, h + (lines == 1 ? 1.f : lines ? size * .25f : size));
    GdipDrawString(g_g, reinterpret_cast<const wchar_t*>(s.data()), int(s.size()), f, &room, way(align, wrap), b);
    GdipDeleteBrush(b);
    return h;
}
float wide(const ustr& s, float size, int weight) { return s.empty() ? 0 : measure(s, size, weight, 2000, false).w; }
ustr upper(ustr s) { for (char16_t& c : s) c = re::upper(c); return s; }

// ---- rows ------------------------------------------------------------------------------------------------------------
const ustr& at(const Line& l, size_t k) { static const ustr none; return k < l.v.size() ? l.v[k] : none; }
bool flag(const ustr& s, char16_t c) { return s.find(c) != ustr::npos; }
void stand(float x, float y, float w, float h, float r, bool focus) {  // a row's ground
    box(x, y, w, h, r, focus ? a(mix(g_color, kWhite, .8f), .25f) : a(kWhite, .075f));
    ring(x, y, w, h, r, 2, focus ? a(g_color, 1) : a(kWhite, .07f));
}
void playing(const ustr& c, float x, float y, float w, float h, bool away) {  // a card: "10♥", or its back
    const bool back = c == u"\u25a0", red = !c.empty() && (c.back() == 0x2665 || c.back() == 0x2666);
    box(x, y, w, h, w / 7, a(back ? 0x2b7a57 : 0xf4f1ea, away ? .55f : 1));
    if (back) { ring(x, y, w, h, w / 7, 2, a(0xf4f1ea, 1)); return; }
    if (c.empty()) return;
    const uint32_t ink = a(red ? 0xc21f32 : 0x16181d, away ? .6f : 1);
    const float s = w * .48f;
    text(c.substr(0, c.size() - 1), s, kBold, ink, x, y + h / 2 - s * 1.25f, w, kMid, 1);
    text(c.substr(c.size() - 1), s, kPlain, ink, x, y + h / 2 - s * .1f, w, kMid, 1);
}
void bar(float x, float y, float w, float part, uint32_t rgb) {
    box(x, y, w, 7, 3.5f, a(kWhite, .14f));
    if (part > 0) box(x, y, std::max(7.f, w * std::min(1.f, part)), 7, 3.5f, a(rgb, 1));
}
float meter(const ustr& s) { return s.empty() ? 0 : float(wcstod(std::wstring(s.begin(), s.end()).c_str(), nullptr)); }
uint32_t dye(const ustr& s) { return uint32_t(wcstoul(std::wstring(s.begin(), s.end()).c_str() + 1, nullptr, 16)) & 0xFFFFFF; }

float cellHigh(const Line& l, float w) {
    const ustr &name = at(l, 1), &line = at(l, 2), &how = at(l, 3);
    if (l.cols == 7) return 42;  // a letter to press
    if (flag(how, 'k')) return 84;
    const float in = w - 10, pic = l.cols == 5 || l.cols == 3 || flag(how, 'f') ? in : flag(how, 't') ? in * 4 / 3 : in * 10 / 16;
    float h = 5 + pic + 7;
    if (!name.empty()) h += 5 + text(name, 13, kSemi, 0, 0, 0, in - 4, kNear, 2);
    if (!line.empty()) h += 2 + text(line, l.cols == 3 ? 11.f : 12.f, kPlain, 0, 0, 0, in - 4, kNear, l.cols == 3 ? 2 : 0);
    return h;
}
void cell(const Line& l, float x, float y, float w, float h, bool focus) {
    const ustr &name = at(l, 1), &line = at(l, 2), &how = at(l, 3), &mark = at(l, 5);
    if (l.cols == 7) {
        stand(x, y, w, h, 10, focus);
        text(name, name.size() > 3 ? 10.f : 16.f, kSemi, a(kWhite, 1), x + 1, y + (h - (name.size() > 3 ? 13 : 21)) / 2, w - 2, kMid, 1);
        return;
    }
    if (flag(how, 'k')) {
        if (focus) ring(x + (w - 58) / 2, y, 58, 82, 10, 2, a(g_color, 1));
        playing(name, x + (w - 48) / 2, y + 7 - (flag(how, 'o') ? 9 : 0), 48, 68, flag(how, 'o'));
        return;
    }
    const bool on = flag(how, 'o');
    if (on && l.cols == 5) box(x, y, w, h, 10, a(g_color, 1)); else stand(x, y, w, h, 13, focus);
    if (on && l.cols != 5) ring(x, y, w, h, 13, 2, a(g_color, .7f));
    if (on && l.cols == 5 && focus) ring(x, y, w, h, 10, 2, a(kWhite, 1));
    const float in = w - 10, pic = l.cols == 5 || l.cols == 3 || flag(how, 'f') ? in : flag(how, 't') ? in * 4 / 3 : in * 10 / 16;
    const float px = x + 5, py = y + 5;
    if (!at(l, 4).empty()) box(px, py, in, pic, 8, a(dye(at(l, 4)), 1));
    else slope(px, py, in, pic, 8, mix(g_color, 0x18181b, .34f), 0x18181b);
    if (!picture(l.pic, px, py, in, pic, 8, flag(how, 'f')) && !mark.empty()) text(mark, 24, kBold, a(g_color, .75f), px, py + pic / 2 - 16, in, kMid, 1);
    float yy = py + pic + 5;
    if (!name.empty()) yy += text(name, 13, kSemi, a(kWhite, 1), px + 2, yy, in - 4, kNear, 2) + 2;
    if (!line.empty()) text(line, l.cols == 3 ? 11.f : 12.f, kPlain, a(kWhite, .8f), px + 2, yy, in - 4, l.cols == 3 ? kMid : kNear, l.cols == 3 ? 2 : 0);
}

float row(const Line& l, float y, bool focus) {  // paints it, or only says how high it is
    const ustr& kind = at(l, 0);
    const float x = kSide, w = kIn;
    const char16_t k = kind.empty() ? u't' : kind[0];
    if (k == 't') {
        const ustr& s = at(l, 2);
        const char16_t how = at(l, 1).empty() ? u'l' : at(l, 1)[0];
        if (how == 'p' || how == 'w') return 8 + text(s, 24, kBold, a(how == 'w' ? 0xff7a70 : kMoney, 1), x + 2, y + 2, w - 4) + 4;
        if (how == 'n') return 8 + text(s, 13, kPlain, a(kWhite, .72f), x + 2, y + 6, w - 4) + 5;
        if (how == 'e') return 34 + text(s, 15, kPlain, a(kWhite, .65f), x + 12, y + 30, w - 24, kMid) + 30;
        if (how == 'x') {  // what has been typed
            const bool none = flag(at(l, 3), 'h');
            box(x, y + 2, w, 42, 10, a(kWhite, .06f)), ring(x, y + 2, w, 42, 10, 1, a(kWhite, .25f));
            text(s, 18, kPlain, a(kWhite, none ? .45f : 1), x + 11, y + 11, w - 22, kNear, 1);
            return 52;
        }
        if (how == 'q') {
            const float h = text(s, 14, kPlain, 0, 0, 0, w - 28);
            box(x, y + 2, w, h + 20, 14, a(mix(g_color, kWhite, .8f), .17f));
            text(s, 14, kPlain, a(kWhite, .95f), x + 14, y + 12, w - 28);
            return h + 34;
        }
        if (how == 'c') {  // cards on the table
            std::vector<ustr> cards;
            for (size_t i = 0; i < s.size();) { const size_t e = std::min(s.find(u' ', i), s.size()); cards.push_back(s.substr(i, e - i)), i = e + 1; }
            float cx = x + (w - cards.size() * 54.f + 6) / 2;
            for (const ustr& c : cards) playing(c, cx, y + 8, 48, 68, false), cx += 54;
            return 86;
        }
        return 2 + text(s, 14, kPlain, a(kWhite, .84f), x + 2, y + 1, w - 4) + 5;
    }
    if (k == 's') return 14 + text(upper(at(l, 1)), 12, kBold, a(g_color, .95f), x + 4, y + 13, w - 8) + 6;
    if (k == 'b') {
        const ustr& how = at(l, 2);
        const float th = text(at(l, 1), 15, kSemi, 0, 0, 0, w - 24, kMid), h = std::max(42.f, th + 18);
        const bool o = flag(how, 'o');
        if (o) stand(x, y, w, h, 12, focus);
        else box(x, y, w, h, 12, a(flag(how, 'd') ? 0xb91c1c : g_deep, 1));
        if (!o && focus) ring(x, y, w, h, 12, 2.5f, a(kWhite, 1));
        text(at(l, 1), 15, kSemi, a(kWhite, 1), x + 12, y + (h - th) / 2, w - 24, kMid);
        return h + 8;
    }
    if (k == 'r') {
        const ustr &name = at(l, 1), &right = at(l, 2), &line = at(l, 3), &how = at(l, 4), &badge = at(l, 5), &mark = at(l, 6);
        if (flag(how, 'm')) {  // a card: photo, name, price, a line
            const float pw = mark.empty() && l.pic.empty() ? 0.f : 124.f, ph = pw > 0 ? 74.f : 0.f, tx = x + 9 + (pw ? pw + 11 : 4), tw = x + w - 10 - tx;
            const float bw = badge.empty() ? 0 : wide(badge, 11, kBold) + 14;
            const int lines = g_rtl ? 0 : pw ? 1 : 0;
            const float th = text(name, 15, kSemi, 0, 0, 0, tw - bw, kNear, lines), rh = text(right, 15, kBold, 0, 0, 0, tw, kNear, 1), lh = text(line, 13, kPlain, 0, 0, 0, tw, kNear, pw ? 2 : 0);
            const float h = std::max(ph, th + rh + lh + 4) + 18;
            stand(x, y, w, h, 14, focus);
            if (pw) {
                slope(x + 9, y + 9, pw, ph, 10, mix(g_color, 0x18181b, .34f), 0x18181b);
                if (!picture(l.pic, x + 9, y + 9, pw, ph, 10)) text(mark, 26, kBold, a(g_color, .75f), x + 9, y + 28, pw, kMid, 1);
            }
            float yy = y + (h - th - rh - lh - 2) / 2;
            yy += text(name, 15, kSemi, a(kWhite, 1), tx, yy, tw - bw, kNear, lines);
            yy += text(right, 15, kBold, a(kMoney, 1), tx, yy, tw, kNear, 1) + 1;
            text(line, 13, kPlain, a(kWhite, .74f), tx, yy, tw, kNear, pw ? 2 : 0);
            if (bw > 0) box(x + w - bw - 8, y + 8, bw, 18, 9, a(g_deep, 1)), text(badge, 11, kBold, a(kWhite, 1), x + w - bw - 8, y + 9, bw, kMid, 1);
            return h + 7;
        }
        if (flag(how, 'q')) {  // a line that leads somewhere
            const float th = text(name, 14, kPlain, 0, 0, 0, w - 34), h = th + 12;
            if (focus) stand(x, y, w, h, 10, true);
            text(name, 14, kPlain, a(kWhite, .92f), x + 8, y + 6, w - 34), text(u"\u203a", 18, kPlain, a(g_color, .9f), x + w - 22, y + h / 2 - 13, 14, kFar, 1);
            return h + 4;
        }
        const bool tick = flag(how, 'g') || flag(how, 'y');
        const float tx = x + 14 + (tick ? 32 : 0), full = x + w - 30 - tx;
        float rw = wide(right, 14, kPlain);
        if (rw > full * .62f) rw = full * .5f;
        const float nw = full - (rw > 0 ? rw + 8 : 0), th = text(name, 16, kSemi, 0, 0, 0, nw), rh = text(right, 14, kPlain, 0, 0, 0, rw + 1), h = std::max(std::max(th, rh) + 24, 46.f);
        stand(x, y, w, h, 14, focus);
        if (tick) {
            const bool got = flag(how, 'y');
            if (got) box(x + 13, y + h / 2 - 11, 22, 22, 11, a(g_color, 1)), text(u"\u2713", 14, kPlain, a(0x06231f, 1), x + 13, y + h / 2 - 10, 22, kMid, 1);
            else ring(x + 13, y + h / 2 - 11, 22, 22, 11, 2, a(g_color, .65f));
        }
        text(name, 16, kSemi, a(kWhite, flag(how, 'y') ? .6f : 1), tx, y + (h - th) / 2, nw);
        text(right, 14, kPlain, a(kWhite, .78f), x + w - 30 - rw, y + (h - rh) / 2, rw + 1, kFar);
        text(u"\u203a", 20, kPlain, a(g_color, .85f), x + w - 24, y + h / 2 - 15, 14, kFar, 1);
        return h + 7;
    }
    if (k == 'f') {
        const size_t n = (l.v.size() - 1) / 2;
        if (!n) return 0;
        const float cw = (w - float(n - 1) * 6) / float(n);
        float h = 0;
        for (size_t i = 0; i < n; ++i) h = std::max(h, text(at(l, 1 + i * 2), n > 3 ? 15.f : 17.f, kBold, 0, 0, 0, cw - 8, kMid) + text(at(l, 2 + i * 2), n > 3 ? 11.f : 13.f, kPlain, 0, 0, 0, cw - 6, kMid));
        for (size_t i = 0; i < n; ++i) {
            const float cx = x + i * (cw + 6);
            box(cx, y, cw, h + 16, 10, a(kWhite, .075f)), ring(cx, y, cw, h + 16, 10, 1, a(kWhite, .07f));
            const float b = text(at(l, 1 + i * 2), n > 3 ? 15.f : 17.f, kBold, a(kWhite, 1), cx + 4, y + 8, cw - 8, kMid);
            text(at(l, 2 + i * 2), n > 3 ? 11.f : 13.f, kPlain, a(kWhite, .84f), cx + 3, y + 8 + b, cw - 6, kMid);
        }
        return h + 24;
    }
    if (k == 'i') {
        const ustr &color = at(l, 2), &how = at(l, 3), &mark = at(l, 4);
        const float h = flag(how, 'f') ? 300 : flag(how, 'w') ? w : w * 9 / 16;
        if (flag(how, 'f')) box(x, y + 2, w, h, 12, a(0x18181b, 1));
        else if (!color.empty()) box(x, y + 2, w, h, 14, a(dye(color), 1));
        else slope(x, y + 2, w, h, 14, mix(g_color, 0x18181b, .34f), 0x18181b);
        if (!picture(l.pic, x, y + 2, w, h, 14, flag(how, 'f') || flag(how, 'c')) && color.empty()) text(mark, 44, kBold, a(g_color, .75f), x, y + h / 2 - 28, w, kMid, 1);
        return h + 12;
    }
    if (k == 'm') {
        const ustr &p = at(l, 1), &q = at(l, 2), &how = at(l, 4);
        float h = 4;
        if (!p.empty() || !q.empty()) { const float rw = wide(q, 14, kSemi); h += text(p, 14, kPlain, a(kWhite, .85f), x + 2, y + 2, w - rw - 14); text(q, 14, kSemi, a(kWhite, 1), x + w - rw - 3, y + 2, rw + 2, kFar, 1); h += 4; }
        bar(x, y + h, w, meter(at(l, 3)), how == u"low" ? 0xffb35c : how == u"hot" ? 0xff5f57 : p.empty() ? g_color : kMoney);
        return h + 18;
    }
    if (k == 'k') {
        const ustr &p = at(l, 1), &q = at(l, 2);
        float rw = wide(q, 14, kSemi);
        if (rw > w * .7f) rw = w * .55f;
        const float h = std::max(text(p, 14, kPlain, a(kWhite, .85f), x + 2, y + 6, w - rw - 14), text(q, 14, kSemi, a(kWhite, 1), x + w - rw - 3, y + 6, rw + 2, kFar));
        box(x, y + h + 12, w, 1, 0, a(kWhite, .09f));
        return h + 14;
    }
    return 0;
}
float head(const Page& p) {
    float y = 14;
    y += text(p.title, 25, kBold, a(kWhite, 1), kSide + 2, y, kIn - 4) + 3;
    box(kSide + 2, y, 30, 4, 2, a(g_color, 1));
    y += 9;
    if (!p.sub.empty()) y += text(p.sub, 13, kPlain, a(kWhite, .82f), kSide + 2, y, kIn - 4) + 2;
    return y + 9;
}
}  // namespace

void draw(const Page& p, float* scroll, uint32_t* px, int w, int h) {
    if (!g_token) { Gdiplus::GdiplusStartupInput in; if (Gdiplus::GdiplusStartup(&g_token, &in, nullptr) != 0) { g_token = 0; return; } }
    g_px = px, g_w = w, g_h = h, g_s = w / kWide, g_color = p.color, g_deep = p.deep, g_rtl = p.rtl, g_dir = p.dir;
    std::fill(px, px + size_t(w) * size_t(h), kGround);
    Gdiplus::GpBitmap* to = nullptr;
    if (GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(px), &to) != 0) return;
    if (GdipGetImageGraphicsContext(to, &g_g) != 0) { GdipDisposeImage(to); return; }
    GdipSetPixelOffsetMode(g_g, Gdiplus::PixelOffsetModeHalf), GdipSetTextRenderingHint(g_g, Gdiplus::TextRenderingHintAntiAlias), GdipScaleWorldTransform(g_g, g_s, g_s, Gdiplus::MatrixOrderPrepend);
    // where everything stands
    g_on = false, g_top = 0;
    const float high = h / g_s;
    std::vector<std::pair<float, float>> place(p.rows.size());
    float y = head(p);
    for (size_t i = 0; i < p.rows.size();) {
        const Line& l = *p.rows[i];
        if (!l.grid) { const float n = row(l, y, false); place[i++] = {y, n}, y += n; continue; }
        size_t e = i;
        while (e < p.rows.size() && p.rows[e]->grid == l.grid) ++e;
        const float gap = l.cols == 7 ? 4.f : l.cols == 5 ? 6.f : l.cols == 3 ? 7.f : 9.f, cw = (kIn - gap * (l.cols - 1)) / l.cols;
        for (size_t k = i; k < e; k += size_t(l.cols)) {
            float n = 0;
            for (size_t m = k; m < std::min(e, k + size_t(l.cols)); ++m) n = std::max(n, cellHigh(*p.rows[m], cw));
            for (size_t m = k; m < std::min(e, k + size_t(l.cols)); ++m) place[m] = {y, n};
            y += n + gap;
        }
        y += 2, i = e;
    }
    const float all = y + 24, last = std::max(0.f, all - high);
    if (p.follow && p.focus >= 0 && size_t(p.focus) < place.size()) {
        const auto f = place[size_t(p.focus)];
        bool first = true;
        for (int i = 0; i < p.focus; ++i) if (p.rows[size_t(i)]->can && place[size_t(i)].first < f.first) first = false;
        if (first && f.first + f.second + 14 <= high) *scroll = 0;  // the first thing to choose: what stands above it shows too
        else if (f.first - 46 < *scroll) *scroll = f.first - 46;
        else if (f.first + f.second + 46 > *scroll + high) *scroll = f.first + f.second + 46 - high;
    }
    *scroll = std::min(last, std::max(0.f, *scroll));
    *scroll = std::floor(*scroll * g_s) / g_s;
    if (p.places) {
        p.places->assign(p.rows.size(), Place{0, 0, 0, 0});
        for (size_t i = 0, from = 0; i < p.rows.size(); ++i) {
            const Line& l = *p.rows[i];
            if (!l.grid || !i || p.rows[i - 1]->grid != l.grid) from = i;
            const float gap = l.cols == 7 ? 4.f : l.cols == 5 ? 6.f : l.cols == 3 ? 7.f : 9.f, cw = l.grid ? (kIn - gap * (l.cols - 1)) / l.cols : kIn;
            float x = kSide + (l.grid ? float((i - from) % size_t(l.cols)) * (cw + gap) : 0.f);
            if (g_rtl) x = kWide - x - cw;
            (*p.places)[i] = {x * g_s, (place[i].first - *scroll) * g_s, cw * g_s, place[i].second * g_s};
        }
    }
    // and now for real
    g_on = true, g_top = *scroll;
    Sleep(0);
    for (int yy = 0; yy < h && (yy / g_s + g_top) < 170; ++yy) {
        const uint32_t c = a(g_color, .2f * (1 - (yy / g_s + g_top) / 170));
        for (int xx = 0; xx < w; ++xx) blend(px + size_t(yy) * size_t(w) + xx, c, 1);
    }
    if (g_top < 120) head(p);
    for (size_t i = 0; i < p.rows.size(); ++i) {
        const Line& l = *p.rows[i];
        if (place[i].first + place[i].second < g_top - 2 || place[i].first > g_top + high + 2) continue;
        Sleep(0);  // (on a PS5 threads take turns with the game)
        if (!l.grid) { row(l, place[i].first, int(i) == p.focus); continue; }
        size_t from = i;
        while (from > 0 && p.rows[from - 1]->grid == l.grid) --from;
        const float gap = l.cols == 7 ? 4.f : l.cols == 5 ? 6.f : l.cols == 3 ? 7.f : 9.f, cw = (kIn - gap * (l.cols - 1)) / l.cols;
        cell(l, kSide + float((i - from) % size_t(l.cols)) * (cw + gap), place[i].first, cw, place[i].second, int(i) == p.focus);
    }
    if (all > high) { const float part = high / all; box(kWide - 4, g_top + 4 + (high - 8) * (1 - part) * (last > 0 ? *scroll / last : 0), 2.5f, (high - 8) * part, 1.2f, a(kWhite, .25f)); }
    if (!p.toast.empty()) {
        const float th = text(p.toast, 14, kPlain, 0, 0, 0, kIn - 30), ty = g_top + high - th - 40;
        g_on = true;
        box(kSide, ty, kIn, th + 26, 12, a(0x1c1c21, .97f)), ring(kSide, ty, kIn, th + 26, 12, 1, a(kWhite, .14f)), box(kSide, ty + 8, 4, th + 10, 2, a(g_color, 1));
        text(p.toast, 14, kPlain, a(kWhite, 1), kSide + 16, ty + 13, kIn - 30);
    }
    GdipFlush(g_g, Gdiplus::FlushIntentionSync), GdipDeleteGraphics(g_g), GdipDisposeImage(to);
    g_g = nullptr;
}

// ---- the picture's file ----------------------------------------------------------------------------------------------
std::string png(const uint32_t* px, int w, int h, int fw, int fh, bool game) {
    // The game takes the colors as linear light (issue #13): put into it here, as sdk\vl-phone.js does for the phone program's pages.
    static uint8_t light[256];
    static uint32_t crcs[256], revs[288];
    static uint8_t lens[288];
    if (!crcs[1]) {
        for (int i = 0; i < 256; ++i) { const double c = i / 255.0; light[i] = uint8_t((c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4)) * 255 + .5); }
        for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320 ^ c >> 1 : c >> 1; crcs[i] = c; }
        for (uint32_t i = 0; i < 288; ++i) {
            uint32_t code = i < 144 ? 0x30 + i : i < 256 ? 0x190 + i - 144 : i < 280 ? i - 256 : 0xC0 + i - 280;
            lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            uint32_t r = 0;
            for (int k = 0; k < lens[i]; ++k) r = r << 1 | (code & 1), code >>= 1;
            revs[i] = r;
        }
    }
    std::string raw(size_t(fw * 3 + 1) * size_t(fh), '\0');
    std::vector<uint8_t> was(size_t(fw) * 3, 0), now(size_t(fw) * 3, 0);
    for (int y = 0; y < fh; ++y) {
        uint8_t* o = reinterpret_cast<uint8_t*>(&raw[size_t(y) * size_t(fw * 3 + 1)]);
        for (int x = 0; x < fw; ++x) {
            const uint32_t c = y < h && x < w ? px[size_t(y) * size_t(w) + size_t(x)] : 0;
            for (size_t k = 0; k < 3; ++k) { const uint8_t v = uint8_t(c >> (16 - 8 * k)); now[size_t(x) * 3 + k] = game ? light[v] : v; }
        }
        *o++ = 2;  // each line as the difference to the one above
        for (size_t i = 0; i < now.size(); ++i) o[i] = uint8_t(now[i] - was[i]);
        std::swap(was, now);
    }
    std::string z = "\x78\x01";
    z.reserve(raw.size() / 4);
    uint64_t hold = 0;
    int bits = 0;
    const auto put = [&](uint32_t v, int n) { hold |= uint64_t(v) << bits, bits += n; while (bits >= 8) z += char(hold & 255), hold >>= 8, bits -= 8; };
    const auto sym = [&](uint32_t s) { put(revs[s], lens[s]); };
    put(3, 3);  // one block, the usual codes
    static const uint16_t kLen[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint16_t kDist[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    const uint8_t* const d = reinterpret_cast<const uint8_t*>(raw.data());
    const size_t n = raw.size();
    std::vector<int32_t> head(1 << 15, -1);
    for (size_t i = 0; i < n;) {
        size_t best = 0, away = 0;
        if (i + 4 <= n) {
            uint32_t v;
            memcpy(&v, d + i, 4);
            int32_t& slot = head[(v * 2654435761u) >> 17];
            if (slot >= 0 && i - size_t(slot) <= 32768) {
                size_t k = 0;
                const size_t most = std::min<size_t>(258, n - i);
                while (k < most && d[size_t(slot) + k] == d[i + k]) ++k;
                if (k >= 4) best = k, away = i - size_t(slot);
            }
            slot = int32_t(i);
        }
        if (!best) { sym(d[i++]); continue; }
        int l = 28;
        while (kLen[l] > best) --l;
        sym(257 + uint32_t(l));
        if (l >= 8 && l < 28) put(uint32_t(best - kLen[l]), (l - 4) / 4);
        int e = 29;
        while (kDist[e] > away) --e;
        uint32_t code = uint32_t(e), r = 0;
        for (int k = 0; k < 5; ++k) r = r << 1 | (code & 1), code >>= 1;
        put(r, 5);
        if (e >= 4) put(uint32_t(away - kDist[e]), (e - 2) / 2);
        i += best;
    }
    sym(256);
    if (bits) put(0, 8 - bits);
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < n;) { const size_t e = std::min(n, i + 5000); for (; i < e; ++i) s1 += d[i], s2 += s1; s1 %= 65521, s2 %= 65521; }
    const auto be = [](uint32_t v) { return std::string{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    z += be(s2 << 16 | s1);
    std::string out = "\x89PNG\r\n\x1a\n";
    const auto chunk = [&](const char* kind, const std::string& body) {
        const std::string all = kind + body;
        uint32_t c = ~0u;
        for (unsigned char b : all) c = crcs[(c ^ b) & 255] ^ c >> 8;
        out += be(uint32_t(body.size())) + all + be(~c);
    };
    chunk("IHDR", be(uint32_t(fw)) + be(uint32_t(fh)) + std::string("\x08\x02\0\0\0", 5)), chunk("IDAT", z), chunk("IEND", "");
    return out;
}
void done() {
    for (const auto& f : g_fonts) if (f.second) GdipDeleteFont(f.second);
    for (const auto& f : g_ways) GdipDeleteStringFormat(f.second);
    g_fonts.clear(), g_ways.clear(), g_photos.clear(), g_sizes.clear(), g_held = 0;
}
}  // namespace paint
