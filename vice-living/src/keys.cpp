// Vice Living's own keyboard filter (v1.11.5): keeps keys from the game while Rearrange House has them, whatever
// loads the mod. ViceHook 0.14.2 in mods\ hides them through blockGameInput, but VISE's own ViceHook bridge doesn't
// (under VODKA Esc still opened the pause menu and V the map: VISE issue #334). So, as Kerosene does (pads.cpp, its
// keyboard part, copied byte for byte so the two share their stubs and one block of keys): every way the layer and the
// game read the keyboard gets a stub in memory of its own, never freed, reading one block (KeyBlock: the keys, and
// until when).
//   GetAsyncKeyState, GetKeyState     in the layer's own modules' imports (its .exe, the DLLs beside it, the game image)
//   GetKeyboardState, GetRawInputData   (VODKA reads the keyboard through raw input)
//   the game's GameInput keyboard reading: GetKeyCount / GetKeyState
// A stub another copy put there (Kerosene's) is used as it is. The keys come back by themselves 0.4 s after the last
// frame that asked (keys::blockAll), so nothing sticks if Vice Living stops.
#include "kerosene.h"
#include "config.h"
#include "keys.h"
#include <tlhelp32.h>
#include <cstddef>
#include <cstring>

namespace keys {
namespace {
bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    return static_cast<const BYTE*>(p) + n <= static_cast<const BYTE*>(mbi.BaseAddress) + mbi.RegionSize;
}

void* stubDataOf(const void* code, const unsigned char* tmpl, size_t size, const size_t* imm, int nimm) {
    if (!readable(code, size)) return nullptr;
    const BYTE* c = static_cast<const BYTE*>(code);
    for (size_t i = 0; i < size; ++i) {
        bool inImm = false;
        for (int k = 0; k < nimm; ++k) inImm = inImm || (i >= imm[k] && i < imm[k] + 8);
        if (!inImm && c[i] != tmpl[i]) return nullptr;
    }
    void* d = nullptr;
    std::memcpy(&d, c + imm[0], sizeof(d));
    return d;
}

void* makeCode(const unsigned char* tmpl, size_t size, const size_t* imm, int nimm, void* data) {
    auto* code = static_cast<BYTE*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return nullptr;
    std::memcpy(code, tmpl, size);
    for (int k = 0; k < nimm; ++k) std::memcpy(code + imm[k], &data, sizeof(data));
    DWORD old = 0;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(code, 0, MEM_RELEASE);
        return nullptr;
    }
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return code;
}

void* tickCount64() { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64")); }

bool writeSlot(void** slot, void* value) {
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(slot, value);
    VirtualProtect(slot, sizeof(void*), old, &old);
    return true;
}

const unsigned char kKeyStub[] = {  // GetAsyncKeyState / GetKeyState(int vk) -> SHORT
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF,
    0x12, 0x89, 0xC3, 0x81, 0xFE, 0xFF, 0x00, 0x00, 0x00, 0x77, 0x2B, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49,
    0x3B, 0x43, 0x08, 0x73, 0x09, 0x41, 0x0F, 0xA3, 0x73, 0x10, 0x73, 0x02, 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28,
    0x5B, 0x5E, 0xC3};
const unsigned char kKbsStub[] = {  // GetKeyboardState(BYTE[256]) -> BOOL
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x85, 0xDB, 0x74, 0x3E, 0x48, 0x85, 0xF6, 0x74, 0x39, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A,
    0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x17, 0x31, 0xC9, 0x41, 0x0F, 0xA3, 0x4B, 0x10, 0x73, 0x04, 0x80, 0x24, 0x0E, 0x7F,
    0xFF, 0xC1, 0x81, 0xF9, 0x00, 0x01, 0x00, 0x00, 0x72, 0xEB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
const unsigned char kRawStub[] = {  // GetRawInputData(h, cmd, data, size, headerSize) -> UINT
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xD6, 0x4C, 0x89, 0xC7, 0x48, 0x8B, 0x44, 0x24, 0x70, 0x48, 0x89, 0x44,
    0x24, 0x20, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x12, 0x89, 0xC3, 0x81, 0xFE, 0x03,
    0x00, 0x00, 0x10, 0x75, 0x5D, 0x48, 0x85, 0xFF, 0x74, 0x58, 0x83, 0xFB, 0xFF, 0x74, 0x53, 0x83, 0xFB, 0x28, 0x72, 0x4E,
    0x83, 0x3F, 0x01, 0x75, 0x49, 0x66, 0xF7, 0x47, 0x1A, 0x01, 0x00, 0x75, 0x41, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A,
    0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x1F, 0x0F, 0xB7, 0x4F, 0x1E, 0x81, 0xF9, 0xFF, 0x00, 0x00, 0x00, 0x77, 0x13, 0x41,
    0x0F, 0xA3, 0x4B, 0x10, 0x73, 0x0C, 0x66, 0xC7, 0x47, 0x1E, 0xFF, 0x00, 0x66, 0xC7, 0x47, 0x18, 0x00, 0x00, 0x89, 0xD8,
    0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xC3};
const unsigned char kGisStub[] = {  // IGameInputReading::GetKeyState(count, GameInputKeyState*) -> uint32
    0x56, 0x57, 0x53, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48, 0x81, 0xEC, 0x28, 0x0C, 0x00, 0x00, 0x48, 0x89, 0xCE, 0x41,
    0x89, 0xD4, 0x4D, 0x89, 0xC5, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49,
    0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x7B, 0x4D,
    0x85, 0xED, 0x74, 0x76, 0x48, 0x89, 0xF1, 0xBA, 0x00, 0x01, 0x00, 0x00, 0x4C, 0x8D, 0x44, 0x24, 0x20, 0x41, 0xFF, 0x12,
    0x89, 0xC3, 0x81, 0xFB, 0x00, 0x01, 0x00, 0x00, 0x76, 0x05, 0xBB, 0x00, 0x01, 0x00, 0x00, 0x45, 0x31, 0xF6, 0x31, 0xFF,
    0x39, 0xDF, 0x73, 0x42, 0x48, 0x6B, 0xC7, 0x0C, 0x48, 0x8D, 0x4C, 0x04, 0x20, 0x0F, 0xB6, 0x51, 0x08, 0x49, 0xBA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x0F, 0xA3, 0x53, 0x10, 0x72, 0x1C, 0x45, 0x39,
    0xE6, 0x73, 0x14, 0x4D, 0x6B, 0xCE, 0x0C, 0x48, 0x8B, 0x01, 0x4B, 0x89, 0x44, 0x0D, 0x00, 0x8B, 0x41, 0x08, 0x43, 0x89,
    0x44, 0x0D, 0x08, 0x41, 0xFF, 0xC6, 0xFF, 0xC7, 0xEB, 0xBA, 0x44, 0x89, 0xF0, 0x44, 0x39, 0xE0, 0x41, 0x0F, 0x47, 0xC4,
    0xEB, 0x16, 0x48, 0x89, 0xF1, 0x44, 0x89, 0xE2, 0x4D, 0x89, 0xE8, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x41, 0xFF, 0x12, 0x48, 0x81, 0xC4, 0x28, 0x0C, 0x00, 0x00, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5B, 0x5F, 0x5E,
    0xC3};
const unsigned char kGicStub[] = {  // IGameInputReading::GetKeyCount() -> uint32
    0x56, 0x57, 0x53, 0x41, 0x56, 0x48, 0x81, 0xEC, 0x28, 0x0C, 0x00, 0x00, 0x48, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D,
    0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x53, 0x48, 0x89, 0xF1, 0xBA, 0x00, 0x01, 0x00, 0x00, 0x4C, 0x8D, 0x44,
    0x24, 0x20, 0x41, 0xFF, 0x52, 0x20, 0x89, 0xC3, 0x81, 0xFB, 0x00, 0x01, 0x00, 0x00, 0x76, 0x05, 0xBB, 0x00, 0x01, 0x00,
    0x00, 0x45, 0x31, 0xF6, 0x31, 0xFF, 0x39, 0xDF, 0x73, 0x25, 0x48, 0x6B, 0xC7, 0x0C, 0x0F, 0xB6, 0x54, 0x04, 0x28, 0x49,
    0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x0F, 0xA3, 0x53, 0x10, 0x72, 0x03,
    0x41, 0xFF, 0xC6, 0xFF, 0xC7, 0xEB, 0xD7, 0x44, 0x89, 0xF0, 0xEB, 0x10, 0x48, 0x89, 0xF1, 0x49, 0xBA, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x12, 0x48, 0x81, 0xC4, 0x28, 0x0C, 0x00, 0x00, 0x41, 0x5E, 0x5B, 0x5F, 0x5E,
    0xC3};
const size_t kKeyStubImm[] = {10, 33, 47};
const size_t kKbsStubImm[] = {11, 35, 49};
const size_t kRawStubImm[] = {24, 75, 89};
const size_t kGisStubImm[] = {27, 41, 119, 193};
const size_t kGicStubImm[] = {17, 31, 101, 137};
struct KeyBlock {
    uint32_t magic;
    uint32_t unused;
    volatile ULONGLONG until;  // +8  the keys are kept while GetTickCount64() is below this
    BYTE bits[32];             // +16 bit vk: kept from the game
};
static_assert(offsetof(KeyBlock, until) == 8 && offsetof(KeyBlock, bits) == 16, "the stubs read these offsets");
struct KeyData {
    void* orig;      // +0
    KeyBlock* kb;    // +8
    void* now;       // +16 GetTickCount64
    uint32_t magic;  // +24
    uint32_t kind;   // +28 the stub's template (KeyKind)
    void* orig2;     // +32 GetKeyCount's: the reading's own GetKeyState
};
static_assert(offsetof(KeyData, kb) == 8 && offsetof(KeyData, now) == 16 && offsetof(KeyData, orig2) == 32,
              "the stubs read these offsets");
enum KeyKind { kKeyPoll, kKeyBoard, kKeyRaw, kKeyGiState, kKeyGiCount };
struct KeyTemplate { const unsigned char* code; size_t size; const size_t* imm; int nimm; };
const KeyTemplate kKeyTemplates[] = {
    {kKeyStub, sizeof(kKeyStub), kKeyStubImm, 3}, {kKbsStub, sizeof(kKbsStub), kKbsStubImm, 3},
    {kRawStub, sizeof(kRawStub), kRawStubImm, 3}, {kGisStub, sizeof(kGisStub), kGisStubImm, 4},
    {kGicStub, sizeof(kGicStub), kGicStubImm, 4}};
constexpr uint32_t kKbMagic = 0x424B4B52;  // "RKKB"
constexpr uint32_t kKdMagic = 0x444B4B52;  // "RKKD"
constexpr int kSlotKeyCount = 14, kSlotKeyState = 15;

KeyBlock* g_kb = nullptr;  // made once (or found through another copy's stub, Kerosene's too); never freed

KeyData* keyStubAt(void* code) {
    for (const KeyTemplate& t : kKeyTemplates) {
        auto* d = static_cast<KeyData*>(stubDataOf(code, t.code, t.size, t.imm, t.nimm));
        if (d && readable(d, sizeof(KeyData)) && d->magic == kKdMagic && readable(d->kb, sizeof(KeyBlock)) &&
            d->kb->magic == kKbMagic)
            return d;
    }
    return nullptr;
}

KeyBlock* keyBlock() {
    if (g_kb) return g_kb;
    auto* b = static_cast<KeyBlock*>(VirtualAlloc(nullptr, sizeof(KeyBlock), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!b) return nullptr;
    b->magic = kKbMagic;
    g_kb = b;
    return b;
}

bool putKeyStub(void** slot, KeyKind kind, void* orig2 = nullptr) {
    void* cur = *slot;
    if (KeyData* x = keyStubAt(cur)) {
        if (!g_kb) g_kb = x->kb;
        return true;
    }
    if (!readable(cur, 1) || !keyBlock()) return false;
    auto* d = static_cast<KeyData*>(VirtualAlloc(nullptr, sizeof(KeyData), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!d) return false;
    d->orig = cur;
    d->kb = g_kb;
    d->now = tickCount64();
    d->magic = kKdMagic;
    d->kind = uint32_t(kind);
    d->orig2 = orig2;
    const KeyTemplate& t = kKeyTemplates[kind];
    void* code = d->now ? makeCode(t.code, t.size, t.imm, t.nimm, d) : nullptr;
    return code && writeSlot(slot, code);  // on failure the data (and code) stay unused: harmless
}

bool hookReadingKeys(void** vtbl) {
    if (!readable(vtbl + kSlotKeyCount, 2 * sizeof(void*))) return false;
    void* state = vtbl[kSlotKeyState];
    if (KeyData* x = keyStubAt(state)) state = x->orig;  // the original, for GetKeyCount's stub
    if (!putKeyStub(&vtbl[kSlotKeyState], kKeyGiState)) return false;
    return putKeyStub(&vtbl[kSlotKeyCount], kKeyGiCount, state);
}

typedef HRESULT(WINAPI* GiCreateFn)(void** out);
typedef HRESULT(WINAPI* GiCurrentFn)(void* self, uint32_t kind, void* device, void** out);
typedef ULONG(WINAPI* GiReleaseFn)(void* self);
char g_giWhy[256] = "";
void* g_giInput = nullptr;

GiCreateFn findGameInputCreate(BYTE* base) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    std::snprintf(g_giWhy, sizeof(g_giWhy), "import directory rva 0x%X size 0x%X", unsigned(dir.VirtualAddress),
                  unsigned(dir.Size));
    if (!dir.VirtualAddress || dir.VirtualAddress >= nt->OptionalHeader.SizeOfImage) return nullptr;
    int descriptors = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name && descriptors < 512;
         ++d, ++descriptors) {
        if (d->Name >= nt->OptionalHeader.SizeOfImage) break;
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), "gameinput.dll") != 0) continue;
        auto* names = d->OriginalFirstThunk ? reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk) : nullptr;
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (size_t i = 0; iat[i].u1.Function; ++i) {
            bool match = !names;  // no names: GameInputCreate is gameinput.dll's only export
            if (names) {
                if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) {
                    match = IMAGE_ORDINAL64(names[i].u1.Ordinal) == 1;
                } else {
                    const auto* ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
                    match = std::strcmp(reinterpret_cast<const char*>(ibn->Name), "GameInputCreate") == 0;
                }
            }
            if (match) return reinterpret_cast<GiCreateFn>(iat[i].u1.Function);
        }
        return nullptr;
    }
    std::snprintf(g_giWhy + std::strlen(g_giWhy), sizeof(g_giWhy) - std::strlen(g_giWhy),
                  "; %d descriptors, none named GameInput.dll", descriptors);
    return nullptr;
}

GiCreateFn findGameInputCreateByName(BYTE* base) {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD imageSize = nt->OptionalHeader.SizeOfImage;
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    static const char kName[] = "GameInput.dll";
    for (WORD si = 0; si < nt->FileHeader.NumberOfSections; ++si) {
        const DWORD ch = sec[si].Characteristics;  // initialized, readable, not code (.rdata and the like)
        if ((ch & IMAGE_SCN_MEM_EXECUTE) || !(ch & IMAGE_SCN_MEM_READ) || sec[si].VirtualAddress >= imageSize) continue;
        BYTE* lo = base + sec[si].VirtualAddress;
        const size_t len = std::min<size_t>(sec[si].Misc.VirtualSize, imageSize - sec[si].VirtualAddress);
        if (!readable(lo, len)) continue;
        for (size_t i = 0; i + sizeof(kName) <= len; ++i) {
            if (lo[i] != 'G' || std::memcmp(lo + i, kName, sizeof(kName)) != 0) continue;  // includes the NUL
            const DWORD nameRva = DWORD(lo + i - base);
            for (size_t j = 12; j + 8 <= len; j += 4) {
                DWORD v;
                std::memcpy(&v, lo + j, 4);
                if (v != nameRva) continue;
                IMAGE_IMPORT_DESCRIPTOR d;
                std::memcpy(&d, lo + j - 12, sizeof(d));
                if (!d.FirstThunk || d.FirstThunk >= imageSize || d.OriginalFirstThunk >= imageSize) continue;
                const auto* iat = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d.FirstThunk);
                std::snprintf(g_giWhy, sizeof(g_giWhy), "found by name: entry at rva 0x%X, IAT rva 0x%X",
                              unsigned(lo + j - 12 - base), unsigned(d.FirstThunk));
                const uintptr_t fn = uintptr_t(iat[0].u1.Function);
                const uintptr_t b = uintptr_t(base);
                // Bound: an address outside the game image (the layer's code), not an unbound ordinal or name RVA.
                if (fn && (fn < b || fn >= b + imageSize) && !(fn >> 63)) return reinterpret_cast<GiCreateFn>(fn);
                return nullptr;
            }
        }
    }
    std::snprintf(g_giWhy + std::strlen(g_giWhy), sizeof(g_giWhy) - std::strlen(g_giWhy),
                  "; the name GameInput.dll was not found in the image either");
    return nullptr;
}

int giCreate() {
    auto* base = static_cast<BYTE*>(getGameBase());
    if (!base) return 3;
    GiCreateFn create = findGameInputCreate(base);
    if (!create) create = findGameInputCreateByName(base);
    if (!create) return 1;
    void* input = nullptr;
    if (FAILED(create(&input)) || !input) return 2;
    g_giInput = input;  // kept (never released): asked for readings while the game runs
    return 0;
}

int g_imports = 0;         // keyboard import slots with a stub (ours or another copy's)
int g_giTables = 0;        // GameInput keyboard reading tables with the stubs
bool g_giDone = false;     // tried for good (hooked, or can't)
ULONGLONG g_next = 0;      // the next install try (every 3 s until both are in)
int g_tries = 0;

bool startsWithI(const char* s, const char* prefix) {
    for (; *prefix; ++s, ++prefix)
        if (tolower(static_cast<unsigned char>(*s)) != tolower(static_cast<unsigned char>(*prefix))) return false;
    return true;
}

// The keyboard imports of one module get their stubs (pads.cpp's patchModuleImports, its keyboard half).
void patchModuleImports(HMODULE mod, int* keys) {
    auto* base = reinterpret_cast<BYTE*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    if (!dir.VirtualAddress || dir.VirtualAddress >= size) return;
    int descriptors = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name && d->Name < size && descriptors < 512;
         ++d, ++descriptors) {
        if (startsWithI(reinterpret_cast<const char*>(base + d->Name), "xinput")) continue;
        if (!d->FirstThunk || d->FirstThunk >= size || !d->OriginalFirstThunk || d->OriginalFirstThunk >= size) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (size_t i = 0; iat[i].u1.Function && i < 4096; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal) || names[i].u1.AddressOfData >= size) continue;
            const char* fn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData)->Name;
            int kind = -1;
            if (!std::strcmp(fn, "GetAsyncKeyState") || !std::strcmp(fn, "GetKeyState")) kind = kKeyPoll;
            else if (!std::strcmp(fn, "GetKeyboardState")) kind = kKeyBoard;
            else if (!std::strcmp(fn, "GetRawInputData")) kind = kKeyRaw;
            if (kind >= 0 && putKeyStub(reinterpret_cast<void**>(&iat[i].u1.Function), KeyKind(kind))) ++*keys;
        }
    }
}

// The layer's own modules: its .exe and the DLLs in its folder, and the game image; not Windows', ViceHook's, SDL's, an
// xinput DLL, Kerosene's or ours (both read the keys themselves). Overlays and other tools stay untouched.
bool patchable(const wchar_t* path, HMODULE mod) {
    if (mod == GetModuleHandleW(nullptr) || mod == static_cast<HMODULE>(getGameBase())) return true;
    static wchar_t exeDir[MAX_PATH] = L"";
    if (!exeDir[0]) {
        GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
        if (wchar_t* slash = wcsrchr(exeDir, L'\\')) slash[1] = 0;
    }
    const size_t el = wcslen(exeDir);
    if (!el || _wcsnicmp(path, exeDir, el) != 0) return false;
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    if (_wcsnicmp(name, L"xinput", 6) == 0 || _wcsicmp(name, L"ViceHook.dll") == 0 || _wcsicmp(name, L"SDL3.dll") == 0 ||
        _wcsicmp(name, L"Kerosene.asi") == 0)
        return false;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&patchable), &self);
    return mod != self;
}

int patchLayer() {
    int keys = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me))
        if (patchable(me.szExePath, me.hModule)) patchModuleImports(me.hModule, &keys);
    CloseHandle(snap);
    return keys;
}

// The game's GameInput keyboard reading: 1 hooked, 0 not there yet, 2 can't be had, -1 a fault.
int giHookKeys() {
    if (!g_giInput) {
        const int r = giCreate();
        if (r == 3) return 0;  // the game isn't there yet
        if (r != 0) return 2;
    }
    void** ivt = *static_cast<void***>(g_giInput);
    void* reading = nullptr;
    constexpr uint32_t kKindKeyboard = 0x10;
    if (FAILED(reinterpret_cast<GiCurrentFn>(ivt[4])(g_giInput, kKindKeyboard, nullptr, &reading)) || !reading) return 0;
    void** vtbl = *static_cast<void***>(reading);
    if (hookReadingKeys(vtbl)) ++g_giTables;
    reinterpret_cast<GiReleaseFn>(vtbl[2])(reading);
    return 1;
}

#ifdef _MSC_VER
int patchLayerGuarded() { __try { return patchLayer(); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
int giHookKeysGuarded() { __try { return giHookKeys(); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
#else
int patchLayerGuarded() { return patchLayer(); }
int giHookKeysGuarded() { return giHookKeys(); }
#endif

// Every 3 s until the layer's imports and the game's reading have the stubs (the game image comes a little later).
void install() {
    if (config::console()) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_next || (g_imports > 0 && g_giDone) || g_tries >= 20) return;
    g_next = now + 3000;
    ++g_tries;
    if (g_imports <= 0) {
        g_imports = patchLayerGuarded();
        if (g_imports > 0) util::log("keys: %d keyboard import(s) of the layer kept from the game while Rearrange House asks", g_imports);
        else if (g_imports < 0) util::log("keys: a fault while looking at the layer's keyboard imports: left alone"), g_imports = 0, g_tries = 20;
    }
    if (!g_giDone) {
        const int r = giHookKeysGuarded();
        if (r != 0) g_giDone = true;
        if (r == 1 && g_giTables > 0) util::log("keys: the game's own keyboard reading (GameInput) has the filter too");
        else if (r == 2) util::log("keys: the game's GameInput couldn't be reached (%s)", g_giWhy[0] ? g_giWhy : "no detail");
        else if (r < 0) util::log("keys: a fault while filtering the game's GameInput keyboard: left alone");
    }
    if (g_tries >= 20 && g_imports <= 0 && g_giTables <= 0) util::log("keys: no keyboard path of the layer could be filtered; ViceHook's blockGameInput only");
}
}  // namespace

void tick() { install(); }

bool on() { return g_kb && (g_imports > 0 || g_giTables > 0); }

void blockAll() {
    if (!g_kb) return;
    for (int i = 0; i < 32; ++i) g_kb->bits[i] = 0;
    for (int vk = 0x08; vk < 0xFF; ++vk) g_kb->bits[vk >> 3] |= BYTE(1 << (vk & 7));
    g_kb->until = GetTickCount64() + 400;
}

}  // namespace keys
