// bar.h: a line of text in a dark box as wide as the line (v1.22). The boxes had fixed widths, or guessed ones: with all its
// keys on it, Rearrange House's line stuck out on both sides (2026-12-26), and a long outfit's name did in the prompt (2026-12-20).
// A line wider than the screen goes over two lines, broken between two keys (there are six spaces between them).
#pragma once
#include "kerosene.h"
#include "lang.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace bar {
// Widths as parts of the font's height: ViceHook and VISE both draw with Segoe UI Semibold (measured on a picture: 0.90 of the
// screen for a line this gives 0.907).
inline float em(const std::string& s) {
    static std::mutex m;
    static std::map<std::string, float> known;
    static HDC dc = nullptr;
    const std::lock_guard<std::mutex> hold(m);
    const auto it = known.find(s);
    if (it != known.end()) return it->second;
    if (!dc) {
        dc = CreateCompatibleDC(nullptr);
        if (HFONT f = CreateFontW(-1000, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI Semibold"); dc && f) SelectObject(dc, f);
    }
    const std::wstring w = util::toWide(s);
    SIZE z{};
    const float e = dc && GetTextExtentPoint32W(dc, w.c_str(), int(w.size()), &z) && z.cx > 0 ? float(z.cx) / 1000.f : float(w.size()) * 0.52f;
    if (known.size() > 500) known.clear();  // (a prompt with a distance in it never ends)
    return known[s] = e;
}
inline float width(const std::string& s, float size) { return em(s) * size / std::max(1.f, ui::winAspect()); }

// Centered, its box at y; more: how much further down it reaches than a box of one line.
inline float line(const std::string& english, float y, float size, float height, float least) {
    if (english.empty()) return 0.f;
    const std::string s = lang::show(english);  // (measured in the language it is shown in)
    const float w = width(s, size), pad = 0.03f, step = size * 1.5f, top = (height - size * 1.32f) / 2;
    std::string a = s, b;
    if (w + pad > 0.97f) {  // the break nearest to the middle
        const std::string gap = "      ";
        size_t best = std::string::npos;
        for (size_t p = s.find(gap); p != std::string::npos; p = s.find(gap, p + gap.size()))
            if (best == std::string::npos || std::abs(int(p) - int(s.size() / 2)) < std::abs(int(best) - int(s.size() / 2))) best = p;
        if (best != std::string::npos) a = s.substr(0, best), b = s.substr(best + gap.size());
    }
    const float wide = std::clamp(std::max(width(a, size), b.empty() ? 0.f : width(b, size)) + pad, least, 0.99f), more = b.empty() ? 0.f : step;
    drawRect(0.5f - wide / 2, y, wide, height + more, 0x000000A0);
    drawText(a.c_str(), 0.5f, y + top, size, 0xFFFFFFFF, 1);
    if (!b.empty()) drawText(b.c_str(), 0.5f, y + top + step, size, 0xFFFFFFFF, 1);
    return more;
}
}  // namespace bar
