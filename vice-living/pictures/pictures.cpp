// ViceLivingPictures.dll: gives the game the clothes packs' own pictures (plain PNG files), without changing a game file.
//
// The game reads its clothes' pictures through DirectStorage from data\ttdb\peds\decorations_<0..3>_3.ttpf: a table of chunks, a
// list of pictures sorted by key, then the pixels. When it opens number 3, this answers with a longer table and list, and
// with the new pictures' pixels for the part past the file's end. A DLL of its own because it must stay loaded: a reload of
// ViceLiving.asi (VISE's reload key) must not take away what the game goes on reading from.
//
// How that's done, the file's layout and the pixels' order come from VISE's vise-textures plugin and stream-texture tool
// (MIT, Copyright (c) 2026 letilav0) and, for the order, Mesa's addrlib (MIT): see THIRD-PARTY-NOTICES.txt. That plugin
// takes .dgtex files and needs the game beside the mod loader; this one takes PNG files, wherever the game is.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include "picturekey.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>

namespace {
using vlpic::Ref;
constexpr DWORD kImageSize = 0x0B06D000, kTimestamp = 0x6AF783D4;  // GTA VI 1.0.2.1
constexpr uint64_t kFactoryImport = 0x6793FB8;                    // where the game keeps DStorageGetFactory
constexpr GUID kFactoryIid = {0x62959D11, 0xD45F, 0x4884, {0xA0, 0xA3, 0xF7, 0x86, 0x2E, 0xA2, 0x43, 0xAE}};
constexpr int kOpenFile = 4, kCreateQueue = 10, kEnqueue = 3;
constexpr uint64_t kZlib = 1, kFromMemory = 1ull << 22;
constexpr wchar_t kPool[] = L"\\data\\ttdb\\peds\\decorations_3_3.ttpf";
constexpr uint32_t kSide = 1024, kLevels = 9, kBytes = 1441792;  // one picture: 1024 x 1024 with 9 sizes, in 64 KB tiles
constexpr uint32_t kPieces[] = {65536, 65536, 262144, 1048576};

std::mutex g_logLock;
std::deque<std::string> g_log;
void log(const char* f, ...) {
    char b[600];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    std::lock_guard<std::mutex> l(g_logLock);
    if (g_log.size() < 200) g_log.push_back(b);
}

// ---- PNG -> the game's pixels ----
struct Pixels { uint32_t w = 0, h = 0; std::vector<uint8_t> p; };  // RGBA
bool loadPng(const std::wstring& path, Pixels* out) {
    IWICImagingFactory* f = nullptr;
    IWICBitmapDecoder* d = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* c = nullptr;
    IWICBitmapScaler* s = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) && SUCCEEDED(d->GetFrame(0, &fr)) &&
        SUCCEEDED(f->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
        IWICBitmapSource* src = c;
        UINT w = 0, h = 0;
        if (SUCCEEDED(c->GetSize(&w, &h)) && (w != kSide || h != kSide) && SUCCEEDED(f->CreateBitmapScaler(&s)) &&
            SUCCEEDED(s->Initialize(c, kSide, kSide, WICBitmapInterpolationModeHighQualityCubic)))
            src = s;
        out->w = out->h = kSide;
        out->p.resize(size_t(kSide) * kSide * 4);
        ok = ((w == kSide && h == kSide) || src == s) && SUCCEEDED(src->CopyPixels(nullptr, kSide * 4, UINT(out->p.size()), out->p.data()));
    }
    if (s) s->Release();
    if (c) c->Release();
    if (fr) fr->Release();
    if (d) d->Release();
    if (f) f->Release();
    return ok;
}
Pixels half(const Pixels& a) {
    Pixels b;
    b.w = std::max(1u, a.w / 2), b.h = std::max(1u, a.h / 2);
    b.p.resize(size_t(b.w) * b.h * 4);
    for (uint32_t y = 0; y < b.h; ++y)
        for (uint32_t x = 0; x < b.w; ++x) {
            uint32_t c[3] = {}, plain[3] = {}, al = 0;
            for (int i = 0; i < 4; ++i) {
                const uint8_t* q = &a.p[(size_t(std::min(a.h - 1, y * 2 + (i >> 1))) * a.w + std::min(a.w - 1, x * 2 + (i & 1))) * 4];
                for (int k = 0; k < 3; ++k) c[k] += q[k] * q[3], plain[k] += q[k];  // a see-through pixel's colour doesn't bleed in
                al += q[3];
            }
            uint8_t* o = &b.p[(size_t(y) * b.w + x) * 4];
            for (int k = 0; k < 3; ++k) o[k] = uint8_t(al ? (c[k] + al / 2) / al : (plain[k] + 2) / 4);
            o[3] = uint8_t((al + 2) / 4);
        }
    return b;
}
struct Bits { uint64_t v[2] = {}; int n = 0; void put(uint32_t x, int bits) { for (int i = 0; i < bits; ++i, ++n) if (x >> i & 1) v[n >> 6] |= 1ull << (n & 63); } };
void bc7(const float px[16][4], uint8_t out[16]) {  // mode 6: one line of colours with 16 steps, alpha included
    float m[4] = {}, cov[4][4] = {}, v[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    for (int i = 0; i < 16; ++i) for (int k = 0; k < 4; ++k) m[k] += px[i][k] / 16;
    for (int i = 0; i < 16; ++i) for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) cov[a][b] += (px[i][a] - m[a]) * (px[i][b] - m[b]);
    for (int r = 0; r < 8; ++r) {
        float t[4] = {}, l = 0;
        for (int a = 0; a < 4; ++a) { for (int b = 0; b < 4; ++b) t[a] += cov[a][b] * v[b]; l += t[a] * t[a]; }
        l = std::sqrt(l);
        if (l > 1e-9f) for (int a = 0; a < 4; ++a) v[a] = t[a] / l;
    }
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 16; ++i) { float t = 0; for (int k = 0; k < 4; ++k) t += (px[i][k] - m[k]) * v[k]; lo = std::min(lo, t), hi = std::max(hi, t); }
    int c[2][4], p[2];
    float e[2][4];
    for (int s = 0; s < 2; ++s) {
        float best = 1e18f;
        for (int bit = 0; bit < 2; ++bit) {
            int q[4];
            float err = 0;
            for (int k = 0; k < 4; ++k) {
                const float want = m[k] + v[k] * (s ? hi : lo);
                q[k] = std::min(127, std::max(0, int(std::lround((want - bit) / 2))));
                err += (q[k] * 2 + bit - want) * (q[k] * 2 + bit - want);
            }
            if (err < best) { best = err, p[s] = bit; memcpy(c[s], q, sizeof q); }
        }
        for (int k = 0; k < 4; ++k) e[s][k] = float(c[s][k] * 2 + p[s]);
    }
    static const float w[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int idx[16];
    for (int i = 0; i < 16; ++i) {
        float best = 1e18f;
        idx[i] = 0;
        for (int s = 0; s < 16; ++s) {
            float d = 0;
            for (int k = 0; k < 4; ++k) { const float x = px[i][k] - (e[0][k] + (e[1][k] - e[0][k]) * w[s] / 64); d += x * x; }
            if (d < best) best = d, idx[i] = s;
        }
    }
    const int f = idx[0] >= 8;  // the first pixel's step has 3 bits
    Bits b;
    b.put(1 << 6, 7);
    for (int k = 0; k < 4; ++k) b.put(uint32_t(c[f][k]), 7), b.put(uint32_t(c[!f][k]), 7);
    b.put(uint32_t(p[f]), 1), b.put(uint32_t(p[!f]), 1);
    for (int i = 0; i < 16; ++i) b.put(uint32_t(f ? 15 - idx[i] : idx[i]), i ? 4 : 3);
    memcpy(out, b.v, 16);
}
void bc4(const uint8_t px[16][4], int ch, uint8_t out[8]) {  // one channel: two ends and six steps between them
    int hi = 0, lo = 255;
    for (int i = 0; i < 16; ++i) hi = std::max<int>(hi, px[i][ch]), lo = std::min<int>(lo, px[i][ch]);
    uint64_t v = uint64_t(hi) | uint64_t(lo) << 8;
    static const int code[8] = {0, 2, 3, 4, 5, 6, 7, 1};
    if (hi > lo) for (int i = 0; i < 16; ++i) v |= uint64_t(code[((hi - px[i][ch]) * 14 + (hi - lo)) / (2 * (hi - lo))]) << (16 + 3 * i);
    memcpy(out, &v, 8);
}
// Where a 16-byte block goes inside its 64 KB tile (Gfx10's 64 KB standard order for 16-byte elements)
uint32_t inTile(uint32_t x, uint32_t y) {
    static const int order[16] = {0, 0, 0, 0, 1, -1, 2, -2, -3, 3, -4, 4, -5, 5, -6, 6};  // the low four bits as vicerpf has them, checked against the game's own (vise-textures has the 4 KB tiles' there: scrambled in game)
    uint32_t a = 0;
    for (int b = 0; b < 16; ++b) {
        if (order[b] > 0) a |= (x >> (order[b] - 1) & 1) << b;
        else if (order[b] < 0) a |= (y >> (-order[b] - 1) & 1) << b;
    }
    return a;
}
std::vector<uint8_t> encode(Pixels a, vlpic::Kind kind) {
    std::vector<uint8_t> out(kBytes, 0);
    static const uint32_t start[3] = {393216, 131072, 65536};  // the three largest sizes; the small ones share the first tile
    for (uint32_t l = 0; l < kLevels; ++l) {
        if (l) a = half(a);
        const uint32_t n = std::max(1u, (kSide >> l) / 4);
        uint32_t tx = 0, ty = 0;
        if (l >= 3) {
            const uint32_t entry = 11 - (l - 3), place = entry > 6 ? 16u << entry : entry << 8;
            for (int b = 0; b < 6; ++b) tx |= (place >> (9 + 2 * b) & 1) << b, ty |= (place >> (8 + 2 * b) & 1) << b;
            tx *= 4, ty *= 4;
        }
        for (uint32_t by = 0; by < n; ++by)
            for (uint32_t bx = 0; bx < n; ++bx) {
                uint8_t raw[16][4], block[16];
                float px[16][4];
                for (int i = 0; i < 16; ++i) {
                    memcpy(raw[i], &a.p[(size_t(std::min(a.h - 1, by * 4 + uint32_t(i >> 2))) * a.w + std::min(a.w - 1, bx * 4 + uint32_t(i & 3))) * 4], 4);
                    for (int k = 0; k < 4; ++k) px[i][k] = raw[i][k];
                }
                if (kind == vlpic::Relief) bc4(raw, 0, block), bc4(raw, 1, block + 8);
                else bc7(px, block);
                const uint32_t at = l >= 3 ? inTile(bx + tx, by + ty) : start[l] + ((by / 64) * std::max(1u, n / 64) + bx / 64) * 65536 + inTile(bx & 63, by & 63);
                memcpy(&out[at], block, 16);
            }
    }
    return out;
}

// ---- what the packs ask for ----
struct Picture { Ref r; std::wstring path; std::vector<uint8_t> data; };
std::vector<Picture> g_pictures;
std::atomic<bool> g_made{false};
HANDLE g_madeEvent = nullptr;
std::wstring wide(const std::string& s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
std::string utf8(const std::wstring& w) {
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
void readPack(const std::wstring& dir, const std::string& pack, const std::wstring& file) {
    std::ifstream in((dir + file).c_str());
    for (std::string l; std::getline(in, l);) {
        const size_t e = l.find('='), a = l.find_first_not_of(" \t\xEF\xBB\xBF");
        if (a == std::string::npos || e == std::string::npos || l.compare(a, 7, "picture") != 0) continue;
        std::string v = l.substr(e + 1);
        v = v.substr(0, v.find('@'));
        size_t place = 0;
        for (size_t i = 0; i < v.size();) {
            i = v.find_first_not_of(" \t\r", i);
            if (i == std::string::npos) break;
            const size_t z = std::min(v.size(), v.find_first_of(" \t\r", i));
            Ref r;
            if (vlpic::parse(pack, v.substr(i, z - i), place++, &r) && !r.file.empty() &&
                std::none_of(g_pictures.begin(), g_pictures.end(), [&](const Picture& p) { return p.r.key == r.key; }))
                g_pictures.push_back({r, dir + wide(r.file), {}});
            i = z;
        }
    }
}
void readPacks(const std::wstring& root) {
    std::vector<std::wstring> dirs;
    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileW((root + L"*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != L'.') dirs.push_back(d.cFileName); while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(dirs.begin(), dirs.end());
    for (const std::wstring& n : dirs) {
        h = FindFirstFileW((root + n + L"\\*.txt").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do readPack(root + n + L"\\", utf8(n), d.cFileName); while (FindNextFileW(h, &d));
        FindClose(h);
    }
}
void makePictures() {
    const ULONGLONG t = GetTickCount64();
    std::atomic<size_t> next{0};
    std::vector<std::thread> team;
    const unsigned n = std::min<unsigned>(unsigned(g_pictures.size()), std::min(8u, std::max(2u, std::thread::hardware_concurrency() / 2)));
    for (unsigned i = 0; i < n; ++i)
        team.emplace_back([&] {
            const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
            for (size_t k; (k = next++) < g_pictures.size();) {
                Pixels p;
                if (loadPng(g_pictures[k].path, &p)) g_pictures[k].data = encode(std::move(p), g_pictures[k].r.kind);
                else log("%s couldn't be read as a PNG picture", g_pictures[k].r.file.c_str());
            }
            if (com) CoUninitialize();
        });
    for (std::thread& x : team) x.join();
    g_pictures.erase(std::remove_if(g_pictures.begin(), g_pictures.end(), [](const Picture& p) { return p.data.empty(); }), g_pictures.end());
    std::sort(g_pictures.begin(), g_pictures.end(), [](const Picture& a, const Picture& b) { return a.r.key < b.r.key; });
    log("%zu pictures made ready in %llu ms", g_pictures.size(), GetTickCount64() - t);
    g_made = true;
    SetEvent(g_madeEvent);
}

// ---- the longer file ----
struct Plan {
    std::wstring path;
    uint64_t fileSize = 0, size = 0, newSize = 0, index = 0;
    uint32_t chunks = 0, added = 0;
    uint8_t head[16] = {};
    std::vector<uint8_t> records;
    std::vector<uint64_t> keys, was, now;
    std::vector<uint8_t> data;
    std::atomic<const void*> file{nullptr};
    std::atomic<bool> swapped{false};
    std::atomic<ULONGLONG> served{0};
    std::atomic<int> reads{0};
};
std::atomic<Plan*> g_plan{nullptr};  // never freed: the game reads from it
uint64_t word(uint64_t fileAt, uint64_t at) { return fileAt / 256 | (at / 4096) << 30; }
bool readAt(std::ifstream& in, uint64_t at, void* to, size_t n) {
    in.seekg(std::streamoff(at));
    in.read(static_cast<char*>(to), std::streamsize(n));
    return in && size_t(in.gcount()) == n;
}
const char* planFile(const std::wstring& path, Plan* p) {
    p->path = path;
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return "couldn't be opened";
    in.seekg(0, std::ios::end);
    p->fileSize = uint64_t(in.tellg());
    uint8_t h[16];
    if (!readAt(in, 0, h, 16) || memcmp(h, "RDS5", 4)) return "isn't what it was";
    memcpy(&p->chunks, h + 4, 4);
    memcpy(&p->size, h + 8, 8);
    p->size &= 0x00FFFFFFFFFFFFFFull;
    if (p->chunks < 3 || p->chunks > 4000000) return "has an odd chunk table";
    p->was.resize(p->chunks);
    if (!readAt(in, 16, p->was.data(), size_t(p->chunks) * 8)) return "is cut short";
    p->index = (24 + uint64_t(p->chunks - 1) * 8 + 255) / 256 * 256;
    uint32_t n = 0, bytes = 0;
    if (!readAt(in, p->index, p->head, 16) || memcmp(p->head, "ETPF", 4)) return "has no list of pictures";
    memcpy(&n, p->head + 8, 4), memcpy(&bytes, p->head + 12, 4);
    if (!n || n > 1000000) return "has an odd list of pictures";
    p->records.resize(size_t(n) * 16), p->keys.resize(n);
    if (!readAt(in, p->index + 16, p->records.data(), p->records.size()) || !readAt(in, p->index + 16 + uint64_t(n) * 16, p->keys.data(), size_t(n) * 8)) return "is cut short";
    const uint64_t end = p->was.back();
    if ((end & 0x3FFFFFF) * 256 != p->fileSize || (end >> 30 & 0x3FFFFF) * 4096 != p->size) return "ends differently";
    p->now.assign(p->was.begin(), p->was.end() - 1);
    uint64_t at = p->size;
    auto inFile = [&](uint64_t v) { return p->fileSize + (v - p->size); };
    uint32_t& added = p->added;
    for (const Picture& pic : g_pictures) {
        if (pic.r.key <= p->keys.back()) continue;
        const uint64_t up = (at + 65535) / 65536 * 65536;
        if (up != at) p->now.push_back(word(inFile(at), at)), at = up;  // the gap before a tile's start
        const uint32_t a = 0x60FFC3FF, b = pic.r.kind == vlpic::Relief ? 0x0020029B : pic.r.kind == vlpic::ArtLinear ? 0x00200313 : 0x0020031B, c = uint32_t(at / 4096), d = 0;  // 1024 x 1024, 9 sizes, BC5 / BC7 / BC7 sRGB
        uint8_t rec[16];
        memcpy(rec, &a, 4), memcpy(rec + 4, &b, 4), memcpy(rec + 8, &c, 4), memcpy(rec + 12, &d, 4);
        p->records.insert(p->records.end(), rec, rec + 16);
        p->keys.push_back(pic.r.key);
        p->data.resize(size_t(at - p->size));
        p->data.insert(p->data.end(), pic.data.begin(), pic.data.end());
        for (uint32_t s : kPieces) p->now.push_back(word(inFile(at), at)), at += s;
        ++added;
    }
    if (!added) return "needs nothing";
    if (at / 4096 > 0x1FFFFF || inFile(at) / 256 > 0x3FFFFFF) return "has no room for them";
    p->newSize = at;
    p->now.push_back(word(inFile(at), at) | (end & ~((1ull << 52) - 1)) | (end & (15ull << 26)));
    n += added, bytes += 256 * added;
    memcpy(p->head + 8, &n, 4), memcpy(p->head + 12, &bytes, 4);
    return nullptr;
}

// ---- between the game and DirectStorage ----
struct Request { uint64_t options; void* to; uint64_t page; uint32_t toSize, pad; const void* from; uint64_t offset; uint32_t fromSize, between; uint64_t tag; const char* name; };
static_assert(sizeof(Request) == 0x48, "a DirectStorage request");
struct QueueDesc { uint64_t source; uint16_t room; int8_t priority; const char* name; uint64_t x; };
using GetFactory = HRESULT (*)(const GUID*, void**);
using OpenFile = HRESULT (*)(void*, const wchar_t*, const GUID*, void**);
using CreateQueue = HRESULT (*)(void*, const QueueDesc*, const GUID*, void**);
using Enqueue = void (*)(void*, const Request*);
std::atomic<OpenFile> g_open{nullptr};
std::atomic<Enqueue> g_enqueue{nullptr};
std::mutex g_swapLock;
uint64_t g_game = 0;

// Memory of the game's that can go away while it's read: this fails quietly where a plain read would fault (and fill the runner's log).
bool copyIn(void* to, const void* from, size_t n) { SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), from, to, n, &got) && got == n; }
uint64_t at8(uint64_t p) { uint64_t v = 0; copyIn(&v, reinterpret_cast<void*>(p), 8); return v; }
bool readable(uint64_t p, size_t n, bool code = false) {
    MEMORY_BASIC_INFORMATION m{};
    return p > 0x10000 && VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
           (!code || (m.Protect & 0xF0)) && p + n <= reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize;
}
bool pathIn(wchar_t* to, size_t room, const wchar_t* from) {
    __try {
        for (size_t i = 0; from && i + 1 < room; ++i) if (!(to[i] = from[i])) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
bool commit(uint64_t rec, uint64_t table, uint32_t n, uint64_t was, uint64_t now) {
    __try {
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(rec + 32), LONG64(table));
        InterlockedExchange(reinterpret_cast<volatile LONG*>(rec + 40), LONG(n));
        InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(rec + 8), LONG64(now), LONG64(was));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// The game's own record of the open file {.., size +8, .., file object, .., chunk table +32, count +40 from the object}: the longer table goes in
bool swapOne(Plan& p, uint64_t rec) {
    const uint64_t table = at8(rec + 32);
    if (uint32_t(at8(rec + 40)) != p.chunks || !readable(table, size_t(p.chunks) * 8)) return false;
    for (uint32_t k : {0u, 1u, p.chunks / 2, p.chunks - 1}) if (at8(table + 8ull * k) != p.was[k]) return false;
    void* fresh = VirtualAlloc(nullptr, p.now.size() * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);  // kept: the game reads it from now on
    if (!fresh) return false;
    memcpy(fresh, p.now.data(), p.now.size() * 8);
    return commit(rec, reinterpret_cast<uint64_t>(fresh), uint32_t(p.now.size()), p.size, p.newSize);
}
void swapTable(Plan& p) {
    const ULONGLONG t = GetTickCount64();
    const uint64_t want = reinterpret_cast<uint64_t>(p.file.load());
    static std::vector<uint8_t> buf(1 << 20);
    MEMORY_BASIC_INFORMATION m{};
    for (uint64_t at = 0x10000; !p.swapped && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m);) {
        const uint64_t lo = reinterpret_cast<uint64_t>(m.BaseAddress), hi = lo + m.RegionSize;
        if (hi <= at) break;
        at = hi;
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || (m.Protect & 0xFF) != PAGE_READWRITE || (m.Protect & (PAGE_GUARD | PAGE_WRITECOMBINE | PAGE_NOCACHE))) continue;
        for (uint64_t a = lo; a < hi && !p.swapped; a += buf.size()) {
            const size_t n = size_t(std::min<uint64_t>(buf.size(), hi - a));
            if (a == reinterpret_cast<uint64_t>(buf.data()) || !copyIn(buf.data(), reinterpret_cast<void*>(a), n)) continue;
            for (size_t i = 0; i + 48 <= n; i += 8)
                if (*reinterpret_cast<uint64_t*>(&buf[i]) == want && swapOne(p, a + i)) { p.swapped = true; break; }
        }
    }
    log("the game's table of the file %s (%llu ms)", p.swapped ? "is the longer one now" : "wasn't found yet", GetTickCount64() - t);
}
// Where the file really is: the runner gives the game names of its own, so the open files of this process are asked (the one just opened is among them).
std::wstring realPath(const wchar_t* given) {
    if (std::ifstream(given, std::ios::binary)) return given;
    std::wstring found;
    wchar_t s[1024];
    const size_t k = wcslen(kPool);
    for (uint64_t h = 4; h < 0x40000; h += 4) {
        const HANDLE f = reinterpret_cast<HANDLE>(h);
        if (GetFileType(f) != FILE_TYPE_DISK) continue;
        const DWORD n = GetFinalPathNameByHandleW(f, s, 1024, FILE_NAME_NORMALIZED);
        if (n > k && n < 1024 && !_wcsicmp(s + n - k, kPool) && !wcsstr(s, L"\\pack\\")) found = s;
    }
    return found;
}
HRESULT openFile(void* self, const wchar_t* path, const GUID* iid, void** out) {
    const HRESULT r = g_open.load()(self, path, iid, out);
    static thread_local wchar_t s[1024];
    if (FAILED(r) || !out || !pathIn(s, 1024, path)) return r;
    const size_t n = wcslen(s), k = wcslen(kPool);
    for (size_t i = 0; i < n; ++i) if (s[i] == L'/') s[i] = L'\\';
    if (n <= k || _wcsicmp(s + n - k, kPool) || wcsstr(s, L"\\pack\\")) return r;
    WaitForSingleObject(g_madeEvent, 15000);
    if (!g_made) { log("the pictures weren't ready in time"); return r; }
    Plan* p = g_plan;
    if (p && p->swapped) { p->file = *out; return r; }  // opened once more: the same longer file
    p = new Plan;
    const std::wstring real = realPath(s);
    if (real.empty()) { log("the game's file (%s) wasn't found: no pictures this time", utf8(s).c_str()); return r; }
    if (const char* why = planFile(real, p)) { log("the game's file %s: no pictures this time", why); return r; }
    p->file = *out;
    g_plan = p;
    log("the game opened its file: %zu pictures join %zu", size_t(p->added), p->keys.size() - p->added);
    return r;
}
void serve(void* q, const Request& r, const void* from, uint32_t n) {
    Request m = r;
    m.options = (r.options & ~kZlib) | kFromMemory;
    m.from = from, m.offset = 0, m.fromSize = n, m.between = 0;
    g_enqueue.load()(q, &m);
}
void enqueue(void* q, const Request* rq) {
    Plan* p = g_plan;
    Request r;
    if (!p || !copyIn(&r, rq, sizeof r) || r.from != p->file.load() || (r.options & kFromMemory)) return g_enqueue.load()(q, rq);
    const uint64_t recs = p->index + 16, n = p->keys.size();
    if (r.offset == p->index && r.toSize == 16) {  // about to read the list: the longer table goes in first
        if (!p->swapped) { std::lock_guard<std::mutex> l(g_swapLock); if (!p->swapped) swapTable(*p); }
        return serve(q, r, p->head, 16);
    }
    if (r.offset == recs && r.toSize == n * 16) return serve(q, r, p->records.data(), uint32_t(n * 16));
    if (r.offset == recs + n * 16 && r.toSize == n * 8) { p->served = GetTickCount64(); return serve(q, r, p->keys.data(), uint32_t(n * 8)); }
    if (r.offset >= p->fileSize && r.offset - p->fileSize + r.toSize <= p->data.size() && !(r.options & kZlib) && r.fromSize == r.toSize) {
        if (p->reads++ == 0) log("the game reads the new pictures");
        return serve(q, r, p->data.data() + (r.offset - p->fileSize), r.toSize);
    }
    g_enqueue.load()(q, rq);
}
bool patch(uint64_t slot, void* fn) {
    DWORD was = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slot), 8, PAGE_READWRITE, &was)) return false;
    InterlockedExchangePointer(reinterpret_cast<void**>(slot), fn);
    VirtualProtect(reinterpret_cast<void*>(slot), 8, was, &was);
    return true;
}
HRESULT callFactory(GetFactory f, void** o) { __try { return f(&kFactoryIid, o); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_FAIL; } }
HRESULT callQueue(CreateQueue f, void* self, const QueueDesc* d, void** o) { __try { return f(self, d, nullptr, o); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_FAIL; } }
uint64_t findGame() {
    MEMORY_BASIC_INFORMATION m{};
    void* last = nullptr;
    for (uint64_t at = 0x10000; VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m); at = reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || !m.AllocationBase || m.AllocationBase == last) continue;
        last = m.AllocationBase;
        const uint64_t b = reinterpret_cast<uint64_t>(last);
        uint8_t h[0x400];
        if (!copyIn(h, last, sizeof h) || h[0] != 'M' || h[1] != 'Z') continue;
        const uint32_t pe = *reinterpret_cast<uint32_t*>(h + 0x3C);
        if (pe > 0x300 || memcmp(h + pe, "PE\0\0", 4)) continue;
        if (*reinterpret_cast<uint32_t*>(h + pe + 8) == kTimestamp && *reinterpret_cast<uint32_t*>(h + pe + 0x50) == kImageSize) return b;
    }
    return 0;
}
const char* hook() {
    if (!g_game && !(g_game = findGame())) return "the game (1.0.2.1) isn't loaded";
    const uint64_t get = at8(g_game + kFactoryImport);
    if (!readable(get, 1, true)) return "DirectStorage isn't there";
    void *factory = nullptr, *queue = nullptr;
    if (FAILED(callFactory(reinterpret_cast<GetFactory>(get), &factory)) || !readable(reinterpret_cast<uint64_t>(factory), 8)) return "DirectStorage gave no factory";
    const uint64_t fm = at8(reinterpret_cast<uint64_t>(factory));
    const QueueDesc d{0, 16, 0, "Vice Living", 1};
    if (!readable(fm, 8 * (kCreateQueue + 1)) || !readable(at8(fm + 8 * kCreateQueue), 1, true) ||
        FAILED(callQueue(reinterpret_cast<CreateQueue>(at8(fm + 8 * kCreateQueue)), factory, &d, &queue)) || !readable(reinterpret_cast<uint64_t>(queue), 8)) return "DirectStorage made no queue";
    const uint64_t qm = at8(reinterpret_cast<uint64_t>(queue));
    if (!readable(qm, 8 * (kEnqueue + 1)) || !readable(at8(qm + 8 * kEnqueue), 1, true) || !readable(at8(fm + 8 * kOpenFile), 1, true)) return "DirectStorage looks different";
    g_enqueue = reinterpret_cast<Enqueue>(at8(qm + 8 * kEnqueue));
    g_open = reinterpret_cast<OpenFile>(at8(fm + 8 * kOpenFile));
    if (!patch(qm + 8 * kEnqueue, reinterpret_cast<void*>(&enqueue))) return "DirectStorage can't be changed";
    if (!patch(fm + 8 * kOpenFile, reinterpret_cast<void*>(&openFile))) { patch(qm + 8 * kEnqueue, reinterpret_cast<void*>(g_enqueue.load())); return "DirectStorage can't be changed"; }
    return nullptr;
}
std::wstring g_dir;
DWORD WINAPI work(void*) {
    const ULONGLONG t = GetTickCount64();
    readPacks(g_dir);
    if (g_pictures.empty()) { log("no pictures in the clothes packs"); return 0; }
    std::thread make(makePictures);
    const char* why = "";
    for (int i = 0; i < 3000 && (why = hook()); ++i) Sleep(i < 500 ? 10 : 50);
    if (why) log("%s: no pictures this time", why);
    else log("watching for the game's file, %llu ms after the start", GetTickCount64() - t);
    make.join();
    for (int tries = 0; !why && tries < 30;) {  // the list went out before the game's table was found: look again
        Sleep(250);
        Plan* p = g_plan;
        if (p && !p->swapped && p->served && GetTickCount64() - p->served >= 1000) {
            ++tries;
            { std::lock_guard<std::mutex> l(g_swapLock); if (!p->swapped) swapTable(*p); }
            Sleep(2000);
        } else if (p && p->swapped) break;
    }
    return 0;
}
}  // namespace

extern "C" __declspec(dllexport) void vlPicturesStart(const wchar_t* packs) {  // ...\ViceLiving\clothes\ ; the first call counts
    static std::atomic<bool> started{false};
    if (started.exchange(true)) return;
    g_dir = packs;
    g_madeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (HANDLE h = CreateThread(nullptr, 0, work, nullptr, 0, nullptr)) CloseHandle(h);
}
extern "C" __declspec(dllexport) int vlPicturesLog(char* out, int room) {  // one line, 0 none
    std::lock_guard<std::mutex> l(g_logLock);
    if (g_log.empty() || room < 2) return 0;
    strncpy_s(out, size_t(room), g_log.front().c_str(), _TRUNCATE);
    g_log.pop_front();
    return 1;
}
extern "C" __declspec(dllexport) int vlPicturesHave(uint64_t key) {  // 1 the game has this picture, 0 it hasn't (yet)
    const Plan* p = g_plan;
    return p && p->swapped && std::binary_search(p->keys.begin(), p->keys.end(), key);
}
BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }
