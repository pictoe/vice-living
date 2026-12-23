// Pads the game's own layer doesn't show us (PlayStation, Switch Pro): Kerosene's HID reader, built in here with
// three things around it.
//  - A reload: its thread holds a reference to this file, so ViceHook could never let the old copy go and the new
//    one never started. We keep the thread's handle and wait for its end just before a reload.
//  - A remapped pad (Steam, DS4Windows) comes in twice, and maybe with other letters. Its raw buttons then stay out.
//  - Its lines reach our log.
#include "kerosene.h"

#include <mutex>
#include <string>
#include <vector>

static HANDLE g_hidThread = nullptr;  // script thread only
static HANDLE WINAPI hidCreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, LPDWORD id) {
    HANDLE t = CreateThread(sa, stack, fn, arg, flags, id);
    if (g_hidThread) CloseHandle(g_hidThread), g_hidThread = nullptr;
    if (t) DuplicateHandle(GetCurrentProcess(), t, GetCurrentProcess(), &g_hidThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    return t;
}

#define CreateThread hidCreateThread
#define readHid readHidRaw
#include "pads.cpp"  // Kerosene's
#undef readHid
#undef CreateThread

#include "hidpads.h"

namespace pads {
namespace {
// The buttons the game's layer shows by itself (also a virtual pad made from the keyboard).
WORD layerButtons() {
    typedef BOOL(WINAPI * GetPadStateFn)(util::Pad*);
    static GetPadStateFn hook = nullptr;
    static DWORD(WINAPI* xinput)(DWORD, void*) = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) hook = reinterpret_cast<GetPadStateFn>(GetProcAddress(vh, "getPadState"));
        if (!hook)
            if (HMODULE m = GetModuleHandleW(L"xinput1_4.dll")) xinput = reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(GetProcAddress(m, "XInputGetState"));
    }
    WORD bits = 0;
    if (hook) {
        util::Pad p{};
        if (hook(&p)) bits = p.buttons;
    } else if (xinput) {
        for (DWORD i = 0; i < 4; ++i) {
            struct { DWORD packet; util::Pad pad; } s{};
            if (xinput(i, &s) == ERROR_SUCCESS) bits |= s.pad.buttons;
        }
    }
    return bits;
}

constexpr ULONGLONG kLook = 60;  // how long the layer may take to show the same press, ms
constexpr ULONGLONG kTap = 60;   // a tap that ended while we were looking is held this long after it's first given out
bool g_alone = false;            // the last press came from the raw reader only
ULONGLONG g_since = 0;           // this press began (0 = none)
bool g_out = false;              // this press is kept out: the layer shows it too
WORD g_tap = 0;                  // what was pressed so far while looking
ULONGLONG g_tapAt = 0;           // when that was first given out (0 = not yet)

void flushLines() {
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        lines.swap(g_logs);
    }
    for (const std::string& l : lines) util::log("%s", l.c_str());
}
}  // namespace

bool readHid(util::Pad* io, int* family) {
    util::Pad raw{};
    int fam = -1;
    const bool any = readHidRaw(&raw, &fam);
    const ULONGLONG now = GetTickCount64();
    static ULONGLONG nextFlush = 0;
    if (now >= nextFlush) nextFlush = now + 1000, flushLines();

    WORD give = 0;
    if (raw.buttons && !g_since) g_since = now, g_out = false, g_tap = 0, g_tapAt = 0;
    if (g_since) {
        if (!g_out && layerButtons()) {
            g_out = true;
            if (g_alone) util::log("pads: this pad also comes through the game's layer: its raw buttons stay out");
            g_alone = false;
        }
        g_tap |= raw.buttons;
        const ULONGLONG age = now - g_since;
        if (!g_out) {
            if (g_alone) give = raw.buttons;
            else if (age >= kLook) give = raw.buttons ? raw.buttons : g_tap;
        }
        if (!raw.buttons) {
            // The time counts from when it was given out: several places read the pad in one frame, and at a few frames a
            // second the look and the hold would both be over before any of them saw it.
            bool tapLeft = !g_out && !g_alone && g_tap;
            if (tapLeft && age >= kLook) {
                if (!g_tapAt) g_tapAt = now;
                tapLeft = now - g_tapAt < kTap;
            }
            if (!tapLeft) {
                if (!g_out) g_alone = true;
                g_since = 0;
                if (g_out || !give) give = 0;
            }
        } else if (!g_out && !g_alone && age >= kLook) {
            g_alone = true;
        }
    }
    raw.buttons = give;
    if (any || give) {
        io->buttons |= give;
        io->leftTrigger = std::max(io->leftTrigger, raw.leftTrigger), io->rightTrigger = std::max(io->rightTrigger, raw.rightTrigger);
        if (std::abs(int(raw.lx)) + std::abs(int(raw.ly)) > std::abs(int(io->lx)) + std::abs(int(io->ly))) io->lx = raw.lx, io->ly = raw.ly;
        if (std::abs(int(raw.rx)) + std::abs(int(raw.ry)) > std::abs(int(io->rx)) + std::abs(int(io->ry))) io->rx = raw.rx, io->ry = raw.ry;
        if (give && fam >= 0 && family) *family = fam;
    }
    return any || give;
}

void stopAndWait() {
    g_stop.store(true);
    if (!g_hidThread) return;
    const DWORD r = WaitForSingleObject(g_hidThread, 400);  // it wakes at least every 50 ms
    util::log("pads: reader %s before the reload", r == WAIT_OBJECT_0 ? "ended" : "still busy");
    CloseHandle(g_hidThread), g_hidThread = nullptr;
}
}  // namespace pads
