// Each part of the mod runs on its own (v1.21). A bug in the pets' code used to take the game down with it; now it is written
// to the log with its place in the file, the pets rest for a while, and homes, cars and the phone go on. The second time the
// same part does it, it rests until the game is started again.
//
// Caught are C++ exceptions, and faults that happen inside our own file. A fault inside the game's code is left alone: the
// game may be in the middle of something there, and its own crash report is the better answer. Built with /EHa, so what a
// faulting function held (a lock, a "busy" mark) is let go on the way out.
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
bool settled() { return g_shownAt > 0 && g_nowAt - g_shownAt >= 6.0; }
void letGo(const char* name, void (*fn)()) { letGos()[name] = fn; }
void run(const char* name, void (*fn)(double), double now) {
    static std::map<const void*, Part*> known;  // (looked up by the name's address: no string made every frame)
    Part*& p = known[name];
    if (!p) p = &g_parts[name];
    if (p->restUntil > now) return;
    struct Turn { void (*fn)(double); double now; bool fault; } t{fn, now, !g_faultIn.empty() && g_faultIn == name};
    if (t.fault) g_faultIn.clear();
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
    if (call([](void* v) { const Turn& x = *static_cast<Turn*>(v); if (x.fault) faultNow(); (*x.fn)(); }, &t)) return;
    const int n = ++g_parts["job " + label].faults;
    util::log("FAULT in the job \"%s\" (%d): %s. The job is dropped%s; the rest of the mod goes on", label.c_str(), n, place().c_str(), n >= 3 ? ", and isn't run again until the game is started again" : "");
    if (n == 1) util::notify("Vice Living: that didn't work (%s). The log says where it went wrong.", label.c_str());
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
