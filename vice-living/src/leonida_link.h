// Leonida Account link (optional). Leonida Account is a separate bank mod (a VISE Luau script,
// https://github.com/wnonymoux-rgb/leonida-account) that keeps money in accounts outside the game's
// pocket cash and BuckMe. When its small plugin leonida-link.asi is loaded, a purchase that pocket
// cash and BuckMe can't cover is paid from the playing character's Leonida account instead.
// Without leonida-link.asi nothing here does anything: Vice Living pays as before.
//
// The plugin is looked up on every call (never kept): a mod reload can unload it.
#pragma once
#include <windows.h>
#include <cstdint>

namespace leonida {

// int LeonidaLink_Ask(int op, long long amount, const char* label, long long* balance)
// op 1 balance, op 2 pay. 1 done, 0 refused, -1 no answer. See leonida-link's source.
using AskFn = int(__cdecl*)(int, long long, const char*, long long*);

inline AskFn askFn() {
    const HMODULE m = GetModuleHandleW(L"leonida-link.asi");
    return m ? reinterpret_cast<AskFn>(GetProcAddress(m, "LeonidaLink_Ask")) : nullptr;
}

// A call that lands while the plugin is being unloaded is caught (no C++ objects here: SEH rules).
inline int askGuarded(AskFn f, int op, long long amount, const char* label, long long* balance) {
#ifdef _MSC_VER
    __try { return f(op, amount, label, balance); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
#else
    return f(op, amount, label, balance);
#endif
}

// True when leonida-link.asi is loaded (Leonida Account installed).
inline bool present() { return askFn() != nullptr; }

// The playing character's Leonida balance. False when there's no answer (not installed, not
// running, or not asked from the script thread).
inline bool balance(int64_t* out) {
    *out = 0;
    const AskFn f = askFn();
    if (!f) return false;
    long long b = 0;
    if (askGuarded(f, 1, 0, nullptr, &b) != 1) return false;
    *out = b;
    return true;
}

// Takes `amount` from the playing character's Leonida account. Worker fiber (the script thread).
// True when paid; *left is the balance after (or as it was, when refused).
inline bool pay(int64_t amount, const char* label, int64_t* left) {
    *left = 0;
    const AskFn f = askFn();
    if (!f || amount <= 0) return false;
    long long b = 0;
    const int r = askGuarded(f, 2, amount, label, &b);
    *left = b;
    return r == 1;
}

}  // namespace leonida
