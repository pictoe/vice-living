// What a mouse hook is told, made into movement (see mouse.cpp). No Windows in here, so it can be tried on its own.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mouse {
struct Pt { long x, y; };
// The screen as the system tells this thread about it, where it really is, and how many real pixels one of the told ones is: with the
// display scaling at 125 %, 1.25. The hook always gets real ones.
struct Screen {
    long left = 0, top = 0, realLeft = 0, realTop = 0, realRight = 0, realBottom = 0;
    double k = 1;
    Pt real(Pt p) const { return {realLeft + std::lround((p.x - left) * k), realTop + std::lround((p.y - top) * k)}; }
};
struct Track {
    Pt last{0, 0};     // where the cursor was left
    bool any = false;
    static bool close(Pt a, Pt b, long by) { return std::labs(a.x - b.x) <= by && std::labs(a.y - b.y) <= by; }
    // to: where the mouse would take the cursor. held: a program keeps it on one spot, and that's last.
    Pt moved(const Screen& s, Pt to, bool held) {
        Pt d{0, 0};
        if (any && close(to, last, 400)) d = {to.x - last.x, to.y - last.y};  // (no hand moves it further than that between two messages)
        if (held && any) return d;
        last = to, any = true;
        if (s.realRight > s.realLeft) last = {std::min(s.realRight - 1, std::max(s.realLeft, to.x)), std::min(s.realBottom - 1, std::max(s.realTop, to.y))};
        return d;
    }
    // Once a frame: where the cursor really is. It differs when a program put it somewhere else. Rounded with scaling, so a little is nothing.
    void settle(Pt at) { if (!any || !close(at, last, 3)) last = at, any = true; }
};
}  // namespace mouse
