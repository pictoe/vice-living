// Vice Living: homes, furniture, businesses and cars you buy, run from the phone's own apps (Vice Living's phone, v1.16).
// A mod of its own. It is built with Kerosene's shared helpers (MIT, see LICENSE-Kerosene), not inside Kerosene.
#include "src/backroom.h"
#include "src/standing.h"
#include "src/street.h"
#include "src/addons.h"
#include "src/config.h"
#include "kerosene.h"
#include "src/face.h"
#include "src/fitting.h"
#include "src/getlook.h"
#include "src/hidpads.h"
#include "src/padkeys.h"
#include "src/backup.h"
#include "src/keys.h"
#include "src/lang.h"
#include "src/cards.h"
#include "src/feelings.h"
#include "src/livein.h"
#include "src/ownclothes.h"
#include "src/parts.h"
#include "src/salon.h"
#include "src/story.h"
#include "src/worlds.h"
#include "src/prompts.h"
#include "src/vihomes.h"
#include "src/voices.h"

#include <psapi.h>  // K32EnumProcessModules

HMODULE g_module = nullptr;
namespace wardrobe { extern std::wstring (*g_outfitsDir)(); }
namespace bank { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }
namespace needs { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // needs.cpp: how Jason and Lucia are doing
namespace trouble { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // trouble.cpp: trouble at your place
namespace skills { std::string lab(const std::string& sub, const std::string& arg); }  // skills.cpp: what they get better at
namespace tenants { std::string lab(const std::string& arg); }  // tenants.cpp: who rents your homes
namespace neighbours { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // neighbours.cpp: the people next door
namespace crew { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // crew.cpp: your staff in person
namespace party { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // party.cpp: house parties
namespace economy { std::string lab(const std::string& sub, const std::string& arg); }  // economy.cpp: prices, loans, the books
namespace career { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // career.cpp: from $500 to the city
namespace dealer { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // dealer.cpp: the dealer career and dirty money
namespace burglary { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // burglary.cpp: other people's houses at night
namespace word { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // word.cpp: what people tell you first (v1.31)
namespace auction { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // auction.cpp: under the hammer (v1.31)
namespace atdoor { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // atdoor.cpp: the door of your club (v1.31)
namespace market { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // market.cpp: a home of yours on the open market (v1.31)
namespace night { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // night.cpp: tonight's program at a place of yours (v1.31)
namespace counter { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // counter.cpp: behind your own till (v1.29)
namespace cleaner { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // cleaner.cpp: somebody else's mess (v1.29)
namespace skies { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // skies.cpp: livelier weather (v1.28)
namespace haunt { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // haunt.cpp: the house nobody stays in (v1.28)
namespace config { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // config.cpp: config.ini
namespace crime { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // crime.cpp: the Underworld app
namespace notes { void begin(); void tick(double now); }  // notes.cpp: the mod's messages in the corner
namespace welcome { void tick(double now); std::string lab(const std::string& sub, const std::string& arg); }  // welcome.cpp: the first words
namespace doors { std::string lab(const std::string& sub, const std::string& arg); }  // doors.cpp: the game's own doors
namespace uiguard { void start(bool on); }  // uiguard.cpp: a hole in the game's own interface code, closed
namespace homes { void letGo(); void policeFiber(); void frame(double now); void onKey(DWORD key, BOOL wasDown, BOOL isUp); }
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
                            : at(0) == "fit" ? fitting::lab(at(1), rest) : at(0) == "crew" ? crew::lab(at(1), rest) : at(0) == "trouble" ? trouble::lab(at(1), rest) : at(0) == "name" ? standing::lab(at(1), rest) : at(0) == "street" ? street::lab(at(1), rest) : at(0) == "back" ? backroom::lab(at(1), rest) : at(0) == "tenants" ? tenants::lab(at(1) + (rest.empty() ? "" : " " + rest)) : at(0) == "next" ? neighbours::lab(at(1), rest) : at(0) == "skills" ? skills::lab(at(1), rest) : at(0) == "look" ? getlook::lab(at(1), rest) : at(0) == "live" ? livein::lab(at(1), rest) : at(0) == "feel" ? feelings::lab(at(1), rest) : at(0) == "cards" ? cards::lab(at(1), rest) : at(0) == "part" ? parts::lab(at(1), rest) : at(0) == "face" ? face::lab(at(1), rest) : at(0) == "eco" ? economy::lab(at(1), rest) : at(0) == "story" ? story::lab(at(1), rest) : at(0) == "needs" ? needs::lab(at(1), rest) : at(0) == "party" ? party::lab(at(1), rest) : at(0) == "own" ? own::lab(at(1), rest) : at(0) == "clothes" ? clothes::lab(at(1), rest) : at(0) == "bank" ? bank::lab(at(1), rest) : at(0) == "garages" ? garages::lab(at(1), rest) : at(0) == "pets" ? pets::lab(at(1), rest) : at(0) == "shop" ? modshop::lab(at(1), rest) : at(0) == "doors" ? doors::lab(at(1), rest)
                            : at(0) == "lang" ? lang::lab(at(1), rest) : at(0) == "vi" ? vihomes::lab(at(1), rest) : at(0) == "burg" ? burglary::lab(at(1), rest) : at(0) == "door" ? atdoor::lab(at(1), rest) : at(0) == "market" ? market::lab(at(1), rest) : at(0) == "auction" ? auction::lab(at(1), rest) : at(0) == "clean" ? cleaner::lab(at(1), rest) : at(0) == "counter" ? counter::lab(at(1), rest) : at(0) == "eve" ? night::lab(at(1), rest) : at(0) == "word" ? word::lab(at(1), rest) : at(0) == "haunt" ? haunt::lab(at(1), rest) : at(0) == "pad" ? padkeys::lab(at(1), rest) : at(0) == "sky" ? skies::lab(at(1), rest) : at(0) == "voice" ? voices::lab(at(1), rest) : at(0) == "worlds" ? worlds::lab(at(1), rest) : at(0) == "prompts" ? prompts::lab(at(1)) : at(0) == "welcome" ? welcome::lab(at(1), rest) : at(0) == "career" ? career::lab(at(1), rest) : at(0) == "crime" ? crime::lab(at(1), rest) : at(0) == "deal" ? dealer::lab(at(1), rest) : at(0) == "config" ? config::lab(at(1), rest) : at(0) == "addons" ? addon::command(at(1) + (rest.empty() ? "" : " " + rest)) : "unknown command";
        util::log("command %s: %s", line.c_str(), r.c_str());
    }
}

// Two copies of Vice Living in one game: every sign, prompt and payment came twice (Tequila's native engine loads native\mods beside the main
// folder's mods: issue #42). The one loaded first runs. Compared by where the file is: a reload loads the same file again.
static std::wstring otherCopy(HMODULE self) {
    wchar_t mine[MAX_PATH * 2], path[MAX_PATH * 2];
    std::vector<HMODULE> all(2048);
    DWORD need = 0;
    if (!GetModuleFileNameW(self, mine, DWORD(std::size(mine))) || !K32EnumProcessModules(GetCurrentProcess(), all.data(), DWORD(all.size() * sizeof(HMODULE)), &need)) return std::wstring();
    for (size_t i = 0; i < all.size() && i < need / sizeof(HMODULE); ++i) {
        const DWORD n = all[i] == self ? 0 : GetModuleFileNameW(all[i], path, DWORD(std::size(path)));
        const wchar_t* name = n && n < std::size(path) ? wcsrchr(path, L'\\') : nullptr;
        if (name && !_wcsicmp(name + 1, L"ViceLiving.asi") && _wcsicmp(path, mine)) return path;
    }
    return std::wstring();
}
static bool g_spare = false;
static void spareScript() {
    util::log("another copy of Vice Living runs already (%s): this one stays off. Run Install.cmd once: it keeps one", util::toUtf8(otherCopy(g_module)).c_str());
    for (;;) WAIT(60000);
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
    backup::bringNow();  // what you asked for from an earlier folder
    backup::daily();     // before anything of yours is read or written
    worlds::begin();  // which save's things these are
    wardrobe::g_outfitsDir = worlds::dir;
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"homes.ini");
        uiguard::start(ini.geti("ui_guard", 1) == 1 && !config::console());
    }
    addon::load();  // before the lists it adds to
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
        parts::run("bank and messages", bank::tick, now);  // first: it hears which save you're in
        parts::run("worlds", worlds::tick, now);
        if (worlds::changing()) { WAIT(0); continue; }  // about to start afresh in another save's world: nothing more is put into this one
        parts::watchWorld(now);
        models::validateSome(40);
        // each on its own: a fault in one rests that one (parts.cpp). The names are what the player is told.
        parts::run("trips", teleport::tick, now);
        parts::run("controller", padkeys::tick, now);
        parts::run("homes", homes::tick, now);
        parts::run("keys", [](double) { keys::tick(); }, now);
        parts::run("homes", homes::frame, now);
        parts::run("prompts", prompts::tick, now);
        parts::run("cars", garage::tick, now);
        parts::run("cars", vtrackers::tick, now);  // take off what garage.cpp asked for (never called here before v1.21: #15)
        parts::run("cars", vnokey::tick, now);
        parts::run("garages", garages::tick, now);
        parts::run("businesses", biz::tick, now);
        parts::run("mission check", story::tick, now);
        parts::run("add-ons", addon::tick, now);
        parts::run("originals", own::tick, now);
        parts::run("salon", salon::tick, now);
        parts::run("own face", face::tick, now);
        parts::run("needs", needs::tick, now);
        parts::run("parties", party::tick, now);
        parts::run("staff by the door", crew::tick, now);
        parts::run("trouble at your place", trouble::tick, now);
        parts::run("neighbours", neighbours::tick, now);
        parts::run("partner at home", livein::tick, now);
        parts::run("feelings", feelings::tick, now);
        parts::run("card night", cards::tick, now);
        parts::run("people who know you", street::tick, now);
        parts::run("voices", voices::tick, now);
        parts::run("phone apps", phone::tick, now);
        parts::run("pets", pets::tick, now);
        parts::run("career", career::tick, now);
        parts::run("config", config::tick, now);
        parts::run("underworld", crime::tick, now);
        parts::run("dealer", dealer::tick, now), parts::run("burglary", burglary::tick, now), parts::run("cleaner", cleaner::tick, now), parts::run("counter", counter::tick, now), parts::run("night", night::tick, now), parts::run("atdoor", atdoor::tick, now), parts::run("word", word::tick, now), parts::run("open market", market::tick, now), parts::run("auction", auction::tick, now);
        parts::run("skies", skies::tick, now), parts::run("haunt", haunt::tick, now);
        parts::run("first words", welcome::tick, now);
        parts::run("messages", notes::tick, now);
        if (now >= nextCmd) nextCmd = now + 0.25, parts::run("commands", [](double) { commands(); }, now);
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return false; }
void add(const char*, double) {}
}  // namespace perflog

void onKeyEvent(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) { padkeys::heard(key), homes::onKey(key, wasDown, isUp); }

std::wstring anotherCopy() { return otherCopy(g_module); }  // for phone.cpp's word to the player, 40 s after the start

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        if ((g_spare = !otherCopy(module).empty())) { scriptRegister(module, spareScript); return TRUE; }
        own::early(module);
        scriptRegister(module, mainScript);
        scriptRegister(module, jobs::workerMain);
        scriptRegister(module, homes::policeFiber);
        keyboardHandlerRegister(onKeyEvent);
    } else if (reason == DLL_PROCESS_DETACH) {
        parts::gone();
        if (g_spare) { scriptUnregister(module); return TRUE; }
        pads::shutdown();
        keyboardHandlerUnregister(onKeyEvent);
        scriptUnregister(module);
    }
    return TRUE;
}
