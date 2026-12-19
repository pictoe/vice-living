// ViceLivingLink.asi: a small VISE plugin (plugins\) that carries Vice Living's messages over VISE's event bus (ABI 1.3,
// subscribe_event / emit_event). Vice Living itself is a ViceHook .asi and gets no VISE host table, so it finds this
// module by its exports and calls them. Luau mods see the same events through vise.events.on / vise.events.emit.
//
// Today the only partner is Leonida Account (a bank at the game's tellers, a Luau mod): events named "leonida_account.*"
// are queued here for Vice Living to read. Nothing else is forwarded. Without VISE, or with a VISE older than 0.5.0
// (ABI 1.3), this plugin isn't loaded or declines, and Vice Living works as before.
//
// vise.h is VISE's SDK header (MIT, letilav0/VISE; LICENSE-VISE beside it). The plugin declares ABI 1.3, the oldest
// with the event bus: the host table only ever grows at its end, so the fields used here sit where 1.3 put them.
#include <windows.h>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include "vise.h"

namespace {
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_sub{};
std::mutex g_lock;
struct Event { std::string name, json; };
std::deque<Event> g_in;  // events for Vice Living, oldest first
const char kPrefix[] = "leonida_account.";

vise_str_view_t sv(const char* s, size_t n) { return vise_str_view_t{s, n}; }
void log(const char* text) { if (g_host && g_host->log) g_host->log(g_host->ctx, VISE_LOG_INFO, sv(text, strlen(text))); }

// Script tick thread: only our partner's events are kept, and at most 64 (Vice Living reads them every frame)
void VISE_CALL onEvent(void*, vise_str_view_t name, vise_str_view_t payload) {
    if (!name.data || name.len < sizeof(kPrefix) - 1 || memcmp(name.data, kPrefix, sizeof(kPrefix) - 1) != 0) return;
    std::lock_guard<std::mutex> g(g_lock);
    if (g_in.size() >= 64) g_in.pop_front();
    g_in.push_back({std::string(name.data, name.len), payload.data ? std::string(payload.data, payload.len) : std::string()});
}
bool hasEvents(const vise_host_api_v1* h) {
    // the 1.3 fields must be inside the table the host gave us
    const size_t need = offsetof(vise_host_api_v1, emit_event) + sizeof(h->emit_event);
    return h && h->abi_major == 1 && h->abi_minor >= 3 && h->size >= need && h->subscribe_event && h->emit_event;
}
}  // namespace

extern "C" {
// For Vice Living. 1 while the event bus is up.
__declspec(dllexport) int VLL_Ready() { return g_host && vise_handle_valid(g_sub) ? 1 : 0; }
// Sends an event (name, JSON payload) to every listener but this plugin. Safe from any thread (queued for the next tick).
__declspec(dllexport) int VLL_Emit(const char* name, const char* json) {
    if (!VLL_Ready() || !name || !*name) return VISE_ERR_UNAVAILABLE;
    return int(g_host->emit_event(g_host->ctx, sv(name, strlen(name)), sv(json ? json : "", json ? strlen(json) : 0),
                                  VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF));
}
// The oldest event not read yet, copied with a NUL at the end. 1: one was there; 0: none; -1: too long for the buffers
// (that event is dropped).
__declspec(dllexport) int VLL_Next(char* name, int nameLen, char* json, int jsonLen) {
    std::lock_guard<std::mutex> g(g_lock);
    if (g_in.empty()) return 0;
    const Event e = g_in.front();
    g_in.pop_front();
    if (!name || !json || int(e.name.size()) >= nameLen || int(e.json.size()) >= jsonLen) return -1;
    memcpy(name, e.name.c_str(), e.name.size() + 1);
    memcpy(json, e.json.c_str(), e.json.size() + 1);
    return 1;
}

__declspec(dllexport) vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info) return VISE_ERR_INVALID_ARG;
    if (host->abi_major != 1) return VISE_ERR_ABI_MISMATCH;
    static const char name[] = "ViceLivingLink", version[] = "1.0", author[] = "Vice Living";
    info->size = sizeof(*info);
    info->abi_major = 1, info->abi_minor = 3;
    info->name = sv(name, sizeof(name) - 1), info->version = sv(version, sizeof(version) - 1), info->author = sv(author, sizeof(author) - 1);
    if (!hasEvents(host)) return VISE_ERR_NOT_SUPPORTED;
    g_host = host;
    static const char all[] = "*";  // exact names can't cover a prefix: everything, filtered in onEvent
    if (host->subscribe_event(host->ctx, sv(all, 1), &onEvent, nullptr, &g_sub) != VISE_OK) { g_host = nullptr; return VISE_ERR_UNAVAILABLE; }
    log("ViceLivingLink 1.0: event bus up (Vice Living <-> Leonida Account)");
    return VISE_OK;
}
__declspec(dllexport) void VISE_CALL vise_plugin_shutdown(const vise_host_api_v1* host) {
    if (!g_host || host != g_host) return;
    if (vise_handle_valid(g_sub) && g_host->unsubscribe_event) g_host->unsubscribe_event(g_host->ctx, g_sub);
    g_sub = vise_handle_t{};
    g_host = nullptr;
    std::lock_guard<std::mutex> g(g_lock);
    g_in.clear();
}
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
