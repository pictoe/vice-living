// The mouse in the phone's apps (issue #67).
//
// Who has the mouse in the game differs from runner to runner and from mod to mod: the camera, raw input, a cursor kept in the middle. A low-level
// hook hears it before all of them, and takes nothing away. But the whole PC's mouse waits for such a hook. So it only writes down what it's
// told, in a ring without locks, and tick() makes movement of it. It has a thread of its own, which takes it out again when the app closes,
// when another window is in front, and when nobody asks for half a second (the game stands still, the script is gone).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "mouse.h"

#include <windows.h>
#include <atomic>
#include "track.h"

namespace mouse {
namespace {
constexpr float kWide = 690, kHigh = 1206;  // a page
constexpr float kSpeed = 1.6f;              // the page's pixels for one of the screen's
constexpr unsigned kRing = 1024;            // an 8000 Hz mouse at 15 frames a second needs half of it
struct Event { WPARAM what; POINT at; DWORD data; };
Event g_ring[kRing];
std::atomic<unsigned> g_put{0};             // written by the hook alone
unsigned g_got = 0;                         // from here on all is for the script's tick alone
std::atomic<bool> g_want{false};
std::atomic<ULONGLONG> g_asked{0};
HANDLE g_thread = nullptr;
DWORD g_id = 0;
Track g_track;
Screen g_screen;
bool g_known = false, g_shown = false;
float g_x = kWide / 2, g_y = kHigh / 2;
ULONGLONG g_leftAt = 0, g_rightAt = 0, g_wheelAt = 0;

LRESULT CALLBACK hook(int code, WPARAM what, LPARAM l) {
    if (code == HC_ACTION) {
        const MSLLHOOKSTRUCT& m = *reinterpret_cast<const MSLLHOOKSTRUCT*>(l);
        if (!(m.flags & LLMHF_INJECTED)) {
            const unsigned i = g_put.load(std::memory_order_relaxed);
            g_ring[i % kRing] = {what, m.pt, m.mouseData};
            g_put.store(i + 1, std::memory_order_release);
        }
    }
    return CallNextHookEx(nullptr, code, what, l);
}
bool inFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
DWORD WINAPI run(void*) {
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&hook), &me);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);  // the hook is called in this thread: never late, even while the game loads
    HHOOK h = nullptr;
    const UINT_PTR timer = SetTimer(nullptr, 0, 50, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        const bool use = g_want && GetTickCount64() - g_asked < 500 && inFront();
        if (use && !h) h = SetWindowsHookExW(WH_MOUSE_LL, &hook, me, 0);
        else if (!use && h) UnhookWindowsHookEx(h), h = nullptr;
    }
    if (h) UnhookWindowsHookEx(h);
    KillTimer(nullptr, timer);
    return 0;
}
// Where the cursor is, in real pixels. A process that Windows scales is told others, so this thread asks as one that isn't, for as long as it asks.
struct Plain {
    using Set = HANDLE(WINAPI*)(HANDLE);
    Set set = reinterpret_cast<Set>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext")));
    HANDLE was = set ? set(HANDLE(-4)) : nullptr;  // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    ~Plain() { if (was) set(was); }
};
Screen screen() {  // (where the asking above doesn't help, the scaling is worked out)
    Screen s;
    MONITORINFOEXW i{};
    i.cbSize = sizeof i;
    DEVMODEW d{};
    d.dmSize = sizeof d;
    if (GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY), reinterpret_cast<MONITORINFO*>(&i)) && i.rcMonitor.right > i.rcMonitor.left &&
        EnumDisplaySettingsW(i.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmPelsWidth) {
        s.left = i.rcMonitor.left, s.top = i.rcMonitor.top, s.realLeft = d.dmPosition.x, s.realTop = d.dmPosition.y;
        s.realRight = s.realLeft + long(d.dmPelsWidth), s.realBottom = s.realTop + long(d.dmPelsHeight);
        s.k = double(d.dmPelsWidth) / (i.rcMonitor.right - i.rcMonitor.left);
    }
    return s;
}
}  // namespace

void open() {
    g_x = kWide / 2, g_y = kHigh / 2, g_shown = true;
    g_got = g_put, g_known = false, g_track = Track();
    g_asked = GetTickCount64(), g_want = true;
    if (!g_thread) g_thread = CreateThread(nullptr, 0, &run, nullptr, 0, &g_id);
}
void close() { g_want = false; }
void stop() {
    g_want = false;
    if (!g_thread) return;
    while (WaitForSingleObject(g_thread, 20) == WAIT_TIMEOUT) PostThreadMessageW(g_id, WM_QUIT, 0, 0);  // (again: a thread that has just begun has no queue yet)
    CloseHandle(g_thread), g_thread = nullptr;
}
News tick() {
    News n{g_x, g_y, g_shown, false, 0, 0, 0};
    if (!g_want) return n;
    const ULONGLONG now = GetTickCount64();
    g_asked = now;
    const unsigned put = g_put.load(std::memory_order_acquire);
    if (!inFront()) { g_got = put, g_known = false, g_track = Track(); return n; }  // (what happened in another window isn't ours)
    const Plain plain;
    if (!g_known) g_known = true, g_screen = screen();
    RECT r{};
    const bool held = GetClipCursor(&r) && r.right - r.left <= 2 && r.bottom - r.top <= 2;
    if (put - g_got > kRing) g_got = put - kRing;
    float dx = 0, dy = 0;
    for (; g_got != put; ++g_got) {
        const Event e = g_ring[g_got % kRing];
        if (e.what == WM_MOUSEMOVE) { const Pt d = g_track.moved(g_screen, {e.at.x, e.at.y}, held); dx += float(d.x), dy += float(d.y); }
        else if (e.what == WM_LBUTTONDOWN) ++n.left, g_leftAt = now;
        else if (e.what == WM_RBUTTONDOWN) ++n.right, g_rightAt = now;
        else if (e.what == WM_MOUSEWHEEL) n.wheel += float(short(HIWORD(e.data))) / WHEEL_DELTA, g_wheelAt = now;
    }
    CURSORINFO c{};
    c.cbSize = sizeof c;
    if (GetCursorInfo(&c) && g_put.load(std::memory_order_acquire) == put) g_track.settle(g_screen.real({c.ptScreenPos.x, c.ptScreenPos.y}));
    n.moved = dx != 0 || dy != 0;
    if (n.moved || n.left || n.wheel != 0) g_shown = true;
    g_x = std::min(kWide - 1, std::max(0.f, g_x + dx * kSpeed)), g_y = std::min(kHigh - 1, std::max(0.f, g_y + dy * kSpeed));
    n.x = g_x, n.y = g_y, n.shown = g_shown;
    return n;
}
bool echo(const std::string& pad) {  // (JF PC Native Controls, for one, plays a pad for the game)
    if (!g_want) return false;
    const ULONGLONG at = pad == "a" ? g_leftAt : pad == "b" ? g_rightAt : pad == "x" || pad == "y" ? 0 : g_wheelAt;
    return at && GetTickCount64() - at < 450;
}
void hide() { g_shown = false; }
}  // namespace mouse
