// Vice Living: homes, furniture, businesses and cars you buy, run from the phone's own apps (Vice Living's phone, v1.16).
// A mod of its own. It is built with Kerosene's shared helpers (MIT, see LICENSE-Kerosene), not inside Kerosene.
#include "kerosene.h"
#include "src/hidpads.h"
#include "src/keys.h"

HMODULE g_module = nullptr;
namespace bank { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }
namespace needs { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // needs.cpp: how Jason and Lucia are doing
namespace party { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // party.cpp: house parties
namespace economy { std::string lab(const std::string& sub, const std::string& arg); }  // economy.cpp: prices, loans, the books
namespace doors { std::string lab(const std::string& sub, const std::string& arg); }  // doors.cpp: the game's own doors
namespace homes { void frame(double now); void onKey(DWORD key, BOOL wasDown, BOOL isUp); }
namespace clothes { std::string lab(const std::string& sub, const std::string& arg); }
namespace pets { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // pets.cpp
namespace modshop { std::string lab(const std::string& sub, const std::string& arg); }  // modshop.cpp: the Cars app's Mod Shop
namespace garages { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // the Boutique (clothes.cpp)  // using the things in your homes (homes.cpp)

namespace {
// Developer commands without Kerosene's lab: a line in ViceLiving\command.txt ("phone shoot homes 5", "homes ...",
// "garage ...", "biz ...") runs once, and its answer goes to ViceHook.log.
void commands() {
    const std::wstring path = util::dataDir() + L"command.txt";
    if (!util::fileExists(path)) return;
    const std::vector<std::string> lines = util::readLines(path);
    DeleteFileW(path.c_str());
    for (const std::string& raw : lines) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> w;
        for (size_t a = 0, b; a < line.size(); a = b + 1) {
            b = line.find(' ', a);
            if (b == std::string::npos) b = line.size();
            if (b > a) w.push_back(line.substr(a, b - a));
        }
        auto at = [&](size_t i) { return i < w.size() ? w[i] : std::string(); };
        std::string rest;
        for (size_t i = 2; i < w.size(); ++i) rest += (rest.empty() ? "" : " ") + w[i];
        const std::string r = at(0) == "phone" ? phone::lab(at(1), rest) : at(0) == "homes" ? homes::lab(at(1), rest)
                            : at(0) == "garage" ? garage::lab(at(1), rest) : at(0) == "biz" ? biz::lab(at(1), rest)
                            : at(0) == "eco" ? economy::lab(at(1), rest) : at(0) == "needs" ? needs::lab(at(1), rest) : at(0) == "party" ? party::lab(at(1), rest) : at(0) == "clothes" ? clothes::lab(at(1), rest) : at(0) == "bank" ? bank::lab(at(1), rest) : at(0) == "garages" ? garages::lab(at(1), rest) : at(0) == "pets" ? pets::lab(at(1), rest) : at(0) == "shop" ? modshop::lab(at(1), rest) : at(0) == "doors" ? doors::lab(at(1), rest)
                            : "unknown command";
        util::log("command %s: %s", line.c_str(), r.c_str());
    }
}

void mainScript() {
    static bool started = false;
    if (started) return;
    started = true;
    // A reload lets this file go only when no thread of ours is left in it: end the controller reader first. (ViceHook
    // 0.10 and later, and VISE's copy of it; without the call the reader ends by itself a few seconds later.)
    if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
        if (auto reg = reinterpret_cast<void (*)(HMODULE, void (*)())>(GetProcAddress(vh, "unloadHandlerRegister"))) reg(g_module, pads::stopAndWait);
    models::load();
    homes::buildMenu();  // the features' own state; their pages aren't shown (the phone apps are)
    garage::buildMenu();
    biz::buildMenu();
    phone::buildMenu();
    util::log("Vice Living ready: homes %d, furniture %d, businesses %d, %s (phone apps: Real Estate, Cars, Furniture, Businesses, Rearrange House, Boutique, Pets)",
              homes::count(), homes::furnCount(), biz::placeCount(), garages::lab("count", "").c_str());
    double nextCmd = 0;
    for (;;) {
        const double now = util::now();
        game::learnRotationUnits();
        models::validateSome(40);
        teleport::tick(now);
        homes::tick(now);
        keys::tick();
        homes::frame(now);
        garage::tick(now);
        garages::tick(now);
        biz::tick(now);
        needs::tick(now);
        party::tick(now);
        phone::tick(now);
        bank::tick(now);
        pets::tick(now);
        if (now >= nextCmd) nextCmd = now + 0.25, commands();
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return false; }
void add(const char*, double) {}
}  // namespace perflog

void onKeyEvent(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) { homes::onKey(key, wasDown, isUp); }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, mainScript);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(onKeyEvent);
    } else if (reason == DLL_PROCESS_DETACH) {
        pads::shutdown();
        keyboardHandlerUnregister(onKeyEvent);
        scriptUnregister(module);
    }
    return TRUE;
}
