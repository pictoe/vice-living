// Each part of the mod runs on its own (v1.21). A bug in the pets' code used to take the game down with it; now it is written
// to the log with its place in the file, the pets rest for a while, and homes, cars and the phone go on. The second time the
// same part does it, it rests until the game is started again.
//
// Caught are C++ exceptions, and faults that happen inside our own file. A fault inside the game's code is left alone: the
// game may be in the middle of something there, and its own crash report is the better answer. Built with /EHa, so what a
// faulting function held (a lock, a "busy" mark) is let go on the way out.
//
// (v1.28) Where it left the game's code alone nobody knew afterwards who had called it: the runner stops every mod's script then, and its log
// has one address. So the calls that led there are written down, ours or another mod's, before anybody else deals with it.
#include "kerosene.h"
#include "parts.h"

#include <cstring>
#include <exception>
#include <map>
#include <vector>

extern HMODULE g_module;

namespace parts {
namespace {
struct Part { int faults = 0; double restUntil = 0; };
std::map<std::string, Part> g_parts;
std::string g_faultIn;            // lab: this part faults on its next turn
struct Fault { DWORD code; uint64_t at, address; char what[160]; } g_fault;

const char* volatile g_running = nullptr;  // the part whose turn it is
DWORD g_thread = 0;                         // the thread scripts run on
PVOID g_witness = nullptr;
char g_job[64] = "";                        // the job under way, if there is one
uint64_t moduleSize() {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_module);
    return reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(g_module) + dos->e_lfanew)->OptionalHeader.SizeOfImage;
}
int filter(const EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    const uint64_t at = uint64_t(r->ExceptionAddress), base = uint64_t(g_module);
    if (at < base || at >= base + moduleSize()) return EXCEPTION_CONTINUE_SEARCH;
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION && r->ExceptionCode != EXCEPTION_INT_DIVIDE_BY_ZERO && r->ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
    g_fault.code = r->ExceptionCode, g_fault.at = at - base, g_fault.address = r->NumberParameters > 1 ? uint64_t(r->ExceptionInformation[1]) : 0;
    g_fault.what[0] = 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
bool isCode(uint64_t a, MEMORY_BASIC_INFORMATION* m) {
    return a > 0x10000 && a < (1ull << 47) && VirtualQuery(reinterpret_cast<const void*>(a), m, sizeof *m) && m->State == MEM_COMMIT && (m->Protect & 0xF0) && !(m->Protect & (PAGE_GUARD | PAGE_NOACCESS));
}
// Is there a call right before A? (Else it's no way back, only something that looks like an address.)
bool afterCall(uint64_t a) {
    MEMORY_BASIC_INFORMATION m;
    if (!isCode(a - 8, &m) || !isCode(a, &m)) return false;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(a);
    if (p[-5] == 0xE8) return true;
    for (int k = 2; k <= 7; ++k) if (p[-k] == 0xFF && (p[-k + 1] & 0x38) == 0x10) return true;
    return false;
}
std::string placeOf(uint64_t a) {
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &m, sizeof m) || !m.AllocationBase) return util::fmt("0x%llX", (unsigned long long)a);
    char name[MAX_PATH] = "";
    GetModuleFileNameA(static_cast<HMODULE>(m.AllocationBase), name, MAX_PATH);
    const char* last = strrchr(name, '\\');
    const std::string n = uint64_t(m.AllocationBase) == uint64_t(getGameBase()) ? "game" : last ? last + 1 : "?";
    return util::fmt("%s+0x%llX", n.c_str(), (unsigned long long)(a - uint64_t(m.AllocationBase)));
}
LONG CALLBACK witness(EXCEPTION_POINTERS* e) {
    static uint64_t told[6];  // (only the script thread comes this far)
    static int n0 = 0;
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || GetCurrentThreadId() != g_thread) return EXCEPTION_CONTINUE_SEARCH;  // (an instruction the runner translates is one of these too: not a fault)
    const uint64_t at = uint64_t(r->ExceptionAddress), base = uint64_t(g_module);
    if ((at >= base && at < base + moduleSize()) || n0 >= 6) return EXCEPTION_CONTINUE_SEARCH;  // (our own file's: filter() has it)
    for (int i = 0; i < n0; ++i) if (told[i] == at) return EXCEPTION_CONTINUE_SEARCH;
    told[n0++] = at;
    std::string s;
    const uint64_t sp = e->ContextRecord->Rsp, top = uint64_t(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
    int n = 0;
    for (uint64_t p = sp & ~7ull; p + 8 <= top && p < sp + 0x6000 && n < 22; p += 8)
        if (const uint64_t a = *reinterpret_cast<const uint64_t*>(p); afterCall(a)) s += " < " + placeOf(a), ++n;
    util::log("a fault in the game's code (%08X at %s, address 0x%llX) while %s:", unsigned(r->ExceptionCode), placeOf(at).c_str(), (unsigned long long)(r->NumberParameters > 1 ? r->ExceptionInformation[1] : 0),
              g_running ? g_running : *g_job ? g_job : "none of our parts had its turn");
    for (size_t i = 0; i < s.size(); i += 800) util::log("  %s", s.substr(i, 800).c_str());
    return EXCEPTION_CONTINUE_SEARCH;
}
using Call = void (*)(void*);
bool callCpp(Call fn, void* with) {
    try {
        fn(with);
        return true;
    } catch (const std::exception& x) {
        g_fault = Fault{};
        strncpy_s(g_fault.what, x.what(), _TRUNCATE);
        return false;
    }
}
bool call(Call fn, void* with) {
    __try { return callCpp(fn, with); } __except (filter(GetExceptionInformation())) { return false; }
}
std::string place() {
    return g_fault.what[0] ? std::string("exception: ") + g_fault.what
                           : util::fmt("%08X at ViceLiving.asi+0x%llX (address 0x%llX)", g_fault.code, (unsigned long long)g_fault.at, (unsigned long long)g_fault.address);
}
#pragma warning(push)
#pragma warning(disable : 6011)
void faultNow() { volatile int* p = nullptr; *p = 1; }
#pragma warning(pop)
std::map<std::string, void (*)()>& letGos() { static std::map<std::string, void (*)()> m; return m; }
}  // namespace

static double g_shownAt = 0, g_hidAt = 0, g_nowAt = 0;
void gone() { if (g_witness) RemoveVectoredExceptionHandler(g_witness), g_witness = nullptr; }
void watchWorld(double now) {
    static double next = 0;
    g_nowAt = now;
    if (now < next) return;
    next = now + 0.25;
    if (!game::exists(game::me()) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        if (!g_hidAt) g_hidAt = now;
        if (now - g_hidAt > 8.0) g_shownAt = 0;  // a load; a trip's short fade leaves it settled
        return;
    }
    g_hidAt = 0;
    if (!g_shownAt) g_shownAt = now;
}
bool hidden() { return g_hidAt != 0; }
bool settled() { return g_shownAt > 0 && g_nowAt - g_shownAt >= 6.0; }
void letGo(const char* name, void (*fn)()) { letGos()[name] = fn; }
void run(const char* name, void (*fn)(double), double now) {
    static std::map<const void*, Part*> known;  // (looked up by the name's address: no string made every frame)
    Part*& p = known[name];
    if (!p) p = &g_parts[name];
    if (p->restUntil > now) return;
    struct Turn { void (*fn)(double); double now; bool fault; } t{fn, now, !g_faultIn.empty() && g_faultIn == name};
    if (t.fault) g_faultIn.clear();
    if (!g_thread) g_thread = GetCurrentThreadId(), g_witness = AddVectoredExceptionHandler(1, witness);
    struct Mark { ~Mark() { g_running = nullptr; } } mark;
    g_running = name;
    if (call([](void* v) { const Turn& x = *static_cast<Turn*>(v); if (x.fault) faultNow(); x.fn(x.now); }, &t)) return;
    ++p->faults;
    const bool forGood = p->faults > 1;
    p->restUntil = forGood ? 1e18 : now + 20.0;
    const std::string where = place();  // (letting go can fault too)
    if (const auto l = letGos().find(name); l != letGos().end() && !call([](void* v) { reinterpret_cast<void (*)()>(v)(); }, reinterpret_cast<void*>(l->second))) util::log("FAULT while the %s let go", name);
    util::log("FAULT in %s (%d): %s. It rests %s; the rest of the mod goes on", name, p->faults, where.c_str(), forGood ? "until the game is started again" : "for 20 seconds");
    if (forGood) util::notify("Vice Living: something went wrong with the %s. They rest until you start the game again; everything else goes on. The log says where.", name);
}
void job(const std::string& label, const std::function<void()>& fn) {
    struct Turn { const std::function<void()>* fn; bool fault; } t{&fn, !g_faultIn.empty() && g_faultIn == "job"};
    if (t.fault) g_faultIn.clear();
    // A job that is asked for again and again (a pet that should be here) would fail again and again: three times is enough.
    const auto had = g_parts.find("job " + label);
    if (had != g_parts.end() && had->second.faults >= 3) return;
    struct Mark { ~Mark() { *g_job = 0; } } mark;
    strncpy_s(g_job, label.c_str(), _TRUNCATE);
    if (call([](void* v) { const Turn& x = *static_cast<Turn*>(v); if (x.fault) faultNow(); (*x.fn)(); }, &t)) return;
    const int n = ++g_parts["job " + label].faults;
    util::log("FAULT in the job \"%s\" (%d): %s. The job is dropped%s; the rest of the mod goes on", label.c_str(), n, place().c_str(), n >= 3 ? ", and isn't run again until the game is started again" : "");
    if (n == 1) util::notify("Vice Living: that didn't work (%s). The log says where it went wrong.", label.c_str());
}
void aside(const char* what, const std::function<void()>& fn) {
    const std::string label = std::string("aside ") + what;
    const auto had = g_parts.find(label);
    if (had != g_parts.end() && had->second.faults >= 3) return;
    if (call([](void* v) { (*static_cast<const std::function<void()>*>(v))(); }, const_cast<std::function<void()>*>(&fn))) return;
    const int n = ++g_parts[label].faults;
    util::log("FAULT in %s (%d): %s. The rest of the mod goes on", what, n, place().c_str());
}
static std::wstring madeFile() { return util::dataDir() + L"made.on"; }
void made(uint64_t a, uint64_t b, uint64_t model, bool hid) {
    static bool begun = false;  // the first of this run begins the file anew
    FILE* f = _wfopen(madeFile().c_str(), begun ? L"ab" : L"wb");
    if (!f) return;
    if (!begun) begun = true, fprintf(f, "%lu\n", GetCurrentProcessId());
    fprintf(f, "%d %llu %llu %llu\n", hid ? 1 : 0, (unsigned long long)a, (unsigned long long)b, (unsigned long long)model);
    fclose(f);
}
// One of the game's own put out of the way while you're home: back where it was when the mod is reloaded in between.
void moved(uint64_t a, uint64_t b, uint64_t model, const Vector3& was) {
    made(a, b, model, true);
    if (FILE* f = _wfopen(madeFile().c_str(), L"ab")) fprintf(f, "2 %llu %llu %llu %.3f %.3f %.3f\n", (unsigned long long)a, (unsigned long long)b, (unsigned long long)model, was.x, was.y, was.z), fclose(f);
}
void clearMade() {
    FILE* f = _wfopen(madeFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    int hid = 0;
    std::vector<Entity> ours;
    char line[200];
    if (fgets(line, sizeof line, f) && sscanf(line, "%lu", &run) == 1 && run == GetCurrentProcessId()) {  // (another run of the game: those are long gone)
        unsigned long long a = 0, b = 0, m = 0;
        float x = 0, y = 0, z = 0;
        while (fgets(line, sizeof line, f)) {
            const int n = sscanf(line, "%d %llu %llu %llu %f %f %f", &hid, &a, &b, &m, &x, &y, &z);
            if (n < 4) continue;
            Entity e{};
            e.a = a, e.b = b;
            if (!game::exists(e) || game::modelOf(e) != m) continue;
            if (hid == 2) { if (n == 7) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, game::vec(x, y, z), FALSE, FALSE, FALSE, -1.0f), ENTITY::FREEZE_ENTITY_POSITION(e, FALSE); }
            else if (hid) ENTITY::SET_ENTITY_VISIBLE(e, TRUE), ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
            else ours.push_back(e);
        }
        for (Entity e : ours) game::deleteEntity(e);
        for (int k = 0; k < 10; ++k) WAIT(0);  // an object goes a moment later
        int left = 0;
        for (const Entity& e : ours) left += game::exists(e) ? 1 : 0;
        if (!ours.empty()) util::log("%zu pieces of ours from before the reload taken away%s: they're put down again", ours.size(), left ? util::fmt(" (%d wouldn't go)", left).c_str() : "");
    }
    fclose(f);
    DeleteFileW(madeFile().c_str());
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "fault") { g_faultIn = arg; return "the next turn of " + arg + " faults"; }
    std::string s;
    for (const auto& p : g_parts) if (p.second.faults) s += util::fmt("%s%s: %d", s.empty() ? "" : ", ", p.first.c_str(), p.second.faults);
    return util::fmt("%zu parts, faults: %s", g_parts.size(), s.empty() ? "none" : s.c_str());
}
}  // namespace parts
