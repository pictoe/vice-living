// Vice Living: homes, furniture, businesses and cars you buy, run from the phone's own apps (Vice Living's phone, v1.16).
// A mod of its own. It is built with Kerosene's shared helpers (MIT, see LICENSE-Kerosene), not inside Kerosene.
#include "kerosene.h"
#include "src/face.h"
#include "src/fitting.h"
#include "src/getlook.h"
#include "src/hidpads.h"
#include "src/keys.h"
#include "src/lang.h"
#include "src/livein.h"
#include "src/notes.h"
#include "src/ownclothes.h"
#include "src/parts.h"
#include "src/salon.h"
#include "src/story.h"

HMODULE g_module = nullptr;
namespace bank { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }
namespace needs { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // needs.cpp: how Jason and Lucia are doing
namespace trouble { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // trouble.cpp: trouble at your place
namespace crew { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // crew.cpp: your staff in person
namespace party { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // party.cpp: house parties
namespace economy { std::string lab(const std::string& sub, const std::string& arg); }  // economy.cpp: prices, loans, the books
namespace career { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // career.cpp: from $500 to the city
namespace crime { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // crime.cpp: the Underworld app
namespace welcome { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // welcome.cpp: the first words
namespace doors { std::string lab(const std::string& sub, const std::string& arg); }  // doors.cpp: the game's own doors
namespace uiguard { void start(bool on); }  // uiguard.cpp: a hole in the game's own interface code, closed
namespace backup { void daily(); }  // backup.cpp: a copy of your homes, cars and outfits, once a day
namespace homes { void letGo(); void frame(double now); void onKey(DWORD key, BOOL wasDown, BOOL isUp); }
namespace own { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // ownclothes.cpp: your own clothes, as items of their own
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
                            : at(0) == "fit" ? fitting::lab(at(1), rest) : at(0) == "crew" ? crew::lab(at(1), rest) : at(0) == "trouble" ? trouble::lab(at(1), rest) : at(0) == "look" ? getlook::lab(at(1), rest) : at(0) == "live" ? livein::lab(at(1), rest) : at(0) == "part" ? parts::lab(at(1), rest) : at(0) == "face" ? face::lab(at(1), rest) : at(0) == "eco" ? economy::lab(at(1), rest) : at(0) == "story" ? story::lab(at(1), rest) : at(0) == "needs" ? needs::lab(at(1), rest) : at(0) == "party" ? party::lab(at(1), rest) : at(0) == "own" ? own::lab(at(1), rest) : at(0) == "clothes" ? clothes::lab(at(1), rest) : at(0) == "bank" ? bank::lab(at(1), rest) : at(0) == "garages" ? garages::lab(at(1), rest) : at(0) == "pets" ? pets::lab(at(1), rest) : at(0) == "shop" ? modshop::lab(at(1), rest) : at(0) == "doors" ? doors::lab(at(1), rest)
                            : at(0) == "lang" ? lang::lab(at(1), rest) : at(0) == "welcome" ? welcome::lab(at(1), rest) : at(0) == "career" ? career::lab(at(1), rest) : at(0) == "crime" ? crime::lab(at(1), rest) : "unknown command";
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
    jobs::g_run = parts::job;
    backup::daily();  // before anything of yours is read or written
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"homes.ini");
        uiguard::start(ini.geti("ui_guard", 1) == 1);
    }
    lang::begin();
    notes::begin();
    models::load();
    homes::buildMenu();  // the features' own state; their pages aren't shown (the phone apps are)
    garage::buildMenu();
    biz::buildMenu();
    phone::buildMenu();
    util::log("Vice Living ready: homes %d, furniture %d, businesses %d, %s (phone apps: Real Estate, Cars, Furniture, Businesses, Rearrange House, Boutique, Pets, Career, Underworld)",
              homes::count(), homes::furnCount(), biz::placeCount(), garages::lab("count", "").c_str());
    for (int k = 0; k < 10; ++k) WAIT(0);  // the game deletes nothing for a script in its very first moment
    parts::clearMade();
    parts::letGo("homes", homes::letGo);
    double nextCmd = 0;
    for (;;) {
        const double now = util::now();
        game::learnRotationUnits();
        parts::watchWorld(now);
        models::validateSome(40);
        // each on its own: a fault in one rests that one (parts.cpp). The names are what the player is told.
        parts::run("trips", teleport::tick, now);
        parts::run("homes", homes::tick, now);
        parts::run("keys", [](double) { keys::tick(); }, now);
        parts::run("homes", homes::frame, now);
        parts::run("cars", garage::tick, now);
        parts::run("cars", vtrackers::tick, now);  // take off what garage.cpp asked for (never called here before v1.21: #15)
        parts::run("cars", vnokey::tick, now);
        parts::run("garages", garages::tick, now);
        parts::run("businesses", biz::tick, now);
        parts::run("mission check", story::tick, now);
        parts::run("originals", own::tick, now);
        parts::run("salon", salon::tick, now);
        parts::run("own face", face::tick, now);
        parts::run("needs", needs::tick, now);
        parts::run("parties", party::tick, now);
        parts::run("staff by the door", crew::tick, now);
        parts::run("trouble at your place", trouble::tick, now);
        parts::run("partner at home", livein::tick, now);
        parts::run("phone apps", phone::tick, now);
        parts::run("bank and messages", bank::tick, now);
        parts::run("pets", pets::tick, now);
        parts::run("career", career::tick, now);
        parts::run("underworld", crime::tick, now);
        parts::run("first words", welcome::tick, now);
        parts::run("corner messages", [](double) { notes::frame(); }, now);
        if (now >= nextCmd) nextCmd = now + 0.25, parts::run("commands", [](double) { commands(); }, now);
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
        own::early(module);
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
