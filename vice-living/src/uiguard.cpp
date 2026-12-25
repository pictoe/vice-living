// A guard for a hole in the game itself (v1.21): the game closes at larp-image+0x100b750 when a piece of its interface still
// writes to an entry of its own data that has just been taken away. Seen with phone messages or corner notices close to
// trips; every mod that shows either can set it off.
//
// The code there turns "which entry, how far into it" into an address, and two functions of the game go through it: the one
// that reads (+0x650810) checks first whether the entry is still there and answers "nothing" when it isn't. The one that
// writes (+0x100b710) forgot to, though everything after it copes with "nothing". The guard puts the check in front for both:
//
//     100b750  mov rax, [rcx]          ->   jmp 100b775          (two bytes, written in one go)
//     100b753  the rest, as it was
//     100b775  (unused bytes between the two functions)  ->   test rcx, rcx / je 100b780 / mov rax, [rcx] / jmp 100b753
//     100b780  the game's own next function: rcx 0 gives 0
//
// Only when every byte there is the one expected (one version of the game). It lies wholly in the game's memory, so it needs
// nothing of ours afterwards: reloading or taking out the mod is safe. `ui_guard=0` in homes.ini leaves the game as it is.
#include <windows.h>

#include <cstring>

#include "kerosene.h"

namespace uiguard {
namespace {
constexpr uint64_t kAt = 0x100b750, kGap = 0x100b775;
const uint8_t kWas[] = {0x48, 0x8B, 0x01, 0x45, 0x31, 0xC9, 0x81, 0x78, 0x1C, 0x14, 0x00, 0x00, 0x80, 0x41, 0x0F, 0x94,
                        0xC1, 0x41, 0xC1, 0xE1, 0x05, 0x49, 0x01, 0xC9, 0x4A, 0x8D, 0x4C, 0x0A, 0x08, 0x44, 0x89, 0xC2,
                        0xE9, 0x0B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC,
                        0x31, 0xC0, 0x48, 0x85, 0xC9, 0x74, 0x0B};  // up to the next function's "nothing in, nothing out"
const uint8_t kStub[] = {0x48, 0x85, 0xC9, 0x74, 0x06, 0x48, 0x8B, 0x01, 0xEB, 0xD4};
static_assert(sizeof kStub <= 11, "it has to fit between the two functions");
static_assert(kGap + 5 + 0x06 == 0x100b780 && kGap + 10 - 0x2C == kAt + 3, "the two jumps");

// 1: done, 2: was done before (a reload), 0: other code there, -1: the memory can't be changed
int put(uint8_t* at) {
    __try {
        if (at[0] == 0xEB && at[1] == uint8_t(kGap - kAt - 2) && !memcmp(at + 2, kWas + 2, kGap - kAt - 2) && !memcmp(at + (kGap - kAt), kStub, sizeof kStub)) return 2;
        if (memcmp(at, kWas, sizeof kWas)) return 0;
        DWORD old = 0, tmp = 0;
        if (!VirtualProtect(at, sizeof kWas, PAGE_EXECUTE_READWRITE, &old)) return -1;
        memcpy(at + (kGap - kAt), kStub, sizeof kStub);  // nobody runs these bytes yet
        FlushInstructionCache(GetCurrentProcess(), at, sizeof kWas);
        *reinterpret_cast<volatile uint16_t*>(at) = uint16_t(0xEB | (uint16_t(kGap - kAt - 2) << 8));  // aligned: a game thread sees the old or the new one
        VirtualProtect(at, sizeof kWas, old, &tmp);
        FlushInstructionCache(GetCurrentProcess(), at, sizeof kWas);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
}

void start(bool on) {
    uint8_t* base = static_cast<uint8_t*>(getGameBase());
    if (!on || !base) { util::log("ui guard: off"); return; }
    const int r = put(base + kAt);
    util::log("ui guard: %s", r == 1 ? "in place" : r == 2 ? "in place already" : r == 0 ? "not needed or another version of the game: left alone" : "the game's code can't be changed: left alone");
}
}  // namespace uiguard
