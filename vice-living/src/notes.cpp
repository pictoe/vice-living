// The corner's box is ViceHook's: one line, about 50 characters, about four seconds. What's longer ran out of it over the
// game (85 of the 230 messages measured in English, more in other languages). Those go into a box of our own, just above
// it: the same look, wider, broken over lines, and on the screen for as long as they take to read. Short ones stay ViceHook's.
#include "notes.h"
#include "bar.h"
#include <atomic>
#include <cstring>
#include <vector>

namespace {
// Measured on VISE's ViceHook at 1920 x 1080, as parts of the screen.
constexpr float kLeft = 0.0151f, kBar = 0.0042f, kText = 0.0260f, kSize = 0.0190f, kFits = 0.2880f;
constexpr float kWide = 0.3600f, kPad = 0.0110f, kStep = kSize * 1.45f, kGap = 0.0080f, kBottom = 0.8500f;
constexpr size_t kMost = 3;
constexpr double kFade = 0.4;

struct Note { std::vector<std::string> lines; float wide = 0; double born = 0, until = 0; };
std::mutex g_lock;  // messages come from any thread
std::vector<Note> g_notes;
std::atomic<double> g_drawn{0};  // the last time frame() ran: when it doesn't, ViceHook's corner shows them as before

// Windows hands bar.h the regular Segoe UI for the semibold one on some machines, 2.5% narrower: a little room for that.
float width(const std::string& s) { return bar::width(s, kSize) * 1.03f; }

// How much of it goes on one line, in whole characters: Chinese has no spaces to break at.
size_t fits(const std::string& s) {
    if (width(s) <= kWide) return s.size();
    size_t n = 0, before = 0;
    for (size_t b = 1; b <= s.size(); ++b) {
        if (b < s.size() && (uint8_t(s[b]) & 0xC0) == 0x80) continue;  // inside a character
        if (n && width(s.substr(0, b)) > kWide) break;
        before = n, n = b;
    }
    for (const char* mark : {"，", "。", "、", "！", "？", "：", "；", "）", "”", "》"})  // these don't start a line: the character before goes along
        if (before && s.compare(n, strlen(mark), mark) == 0) return before;
    return n;
}

std::vector<std::string> broken(const std::string& s) {
    std::vector<std::string> out;
    std::string l;
    for (size_t a = 0; a <= s.size();) {
        const size_t b = std::min(s.find_first_of(" \n", a), s.size());
        const std::string w = s.substr(a, b - a), more = l.empty() ? w : w.empty() ? l : l + " " + w;
        if (!l.empty() && width(more) > kWide) out.push_back(l), l = w;
        else l = more;
        for (size_t n; (n = fits(l)) < l.size(); l.erase(0, n)) out.push_back(l.substr(0, n));
        if (b < s.size() && s[b] == '\n' && !l.empty()) out.push_back(l), l.clear();
        a = b + 1;
    }
    if (!l.empty()) out.push_back(l);
    return out;
}

bool take(const char* text) {
    const std::string s = util::trim(text ? text : "");
    if (s.empty() || util::now() - g_drawn > 2.0 || (s.find('\n') == std::string::npos && width(s) <= kFits)) return false;
    Note n;
    n.lines = broken(s);
    for (const std::string& l : n.lines) n.wide = std::max(n.wide, width(l));
    n.born = util::now(), n.until = n.born + std::clamp(1.5 + double(s.size()) * 0.055, 4.0, 11.0);
    const std::lock_guard<std::mutex> hold(g_lock);
    g_notes.push_back(std::move(n));
    if (g_notes.size() > kMost) g_notes.erase(g_notes.begin());
    return true;
}
uint32_t faded(uint32_t rgba, double part) { return (rgba & 0xFFFFFF00u) | uint32_t(double(rgba & 0xFFu) * std::clamp(part, 0.0, 1.0)); }
}  // namespace

namespace notes {
void begin() { util::g_corner = take; }
void frame() {
    const double now = util::now();
    g_drawn = now;
    const std::lock_guard<std::mutex> hold(g_lock);
    g_notes.erase(std::remove_if(g_notes.begin(), g_notes.end(), [now](const Note& n) { return now >= n.until; }), g_notes.end());
    float bottom = kBottom;
    for (size_t i = g_notes.size(); i-- > 0;) {  // the newest lowest
        const Note& n = g_notes[i];
        const double part = (n.until - now) / kFade;
        const float height = kPad * 2 + kSize * 1.32f + kStep * float(n.lines.size() - 1), top = bottom - height;
        drawRect(kLeft, top, kBar, height, faded(0xFF3F9CFF, part));
        drawRect(kLeft + kBar, top, kText - kLeft - kBar + n.wide + 0.0090f, height, faded(0x0C0F16E6, part));
        for (size_t k = 0; k < n.lines.size(); ++k) drawText(n.lines[k].c_str(), kText, top + kPad + kStep * float(k), kSize, faded(0xFFFFFFFF, part), 0);
        bottom = top - kGap;
    }
}
}  // namespace notes
