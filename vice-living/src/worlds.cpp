// worlds.cpp: a world of its own for a save (v1.27, asked for in issue #47).
// What you own is in files beside the mod, so every story save sees the same homes and businesses. Here one save can have a set of its own:
// VISE keeps a few bytes for us inside that save (vise.gameui.save_get / save_set, read and written by scripts\vice_living_phone.luau), and they
// name the folder its things are in: ViceLiving\worlds\<id>\. A save without our bytes uses the shared files, exactly as before.
// Another save with another world: the parts of this mod hold hundreds of values in memory, so nothing is swapped underneath them. The new id is
// noted in worlds\active.txt and ViceHook starts its plugins afresh, which reads everything from the right folder.
// An answer that isn't clear (an old VISE, a save that couldn't be read) never switches anything.
// New Game: VISE keeps the last save's bytes then, so the new story would have gone on in the old one's homes. The game's own date tells: beside
// the id stands the last date that save was at, and a new story begins on 1 January 1970 (loaded saves are in 2019).
#include "kerosene.h"
#include "cards.h"
#include "auction.h"
#include "config.h"
#include "lang.h"
#include "parts.h"
#include "story.h"
#include "worlds.h"

#include <algorithm>
#include <random>

namespace bank { bool send(const char* name, const std::string& json); }
namespace economy { int dateNumber(); }

namespace worlds {
namespace {
std::string g_id;            // the world these files belong to; "" = the shared one
bool g_begun = false;
std::string g_state;         // what the script last said: "" nothing yet, "ok", "unknown" (this save couldn't be read), "none" (this VISE can't)
std::string g_saveId, g_was; // the save's world, and the one it had before you went back to the shared one
int g_gen = -1, g_at = -1;     // g_at: the game's date that save was last seen at (days since 1970)
double g_differs = 0, g_nextAsk = 0, g_asked = 0;
bool g_changing = false, g_tell = false;  // g_tell: you've just asked for this in the phone
bool g_new = false;                       // a new game has begun: say once that it shares its homes, when the story lets you
int g_newGen = -1;                        // ...and only as long as it's that one that is played: a load moves the number on

std::wstring root() { return util::dataDir() + L"worlds\\"; }
std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // (an id is eight letters and digits)
bool good(const std::string& id) {
    return id.size() == 8 && std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
bool there(const std::string& id) { return good(id) && GetFileAttributesW((root() + wide(id)).c_str()) != INVALID_FILE_ATTRIBUTES; }
std::string field(const std::string& payload, const char* key) {  // "id=1a2b3c4d;was=…"
    for (const std::string& part : util::split(payload, ';'))
        if (part.rfind(std::string(key) + "=", 0) == 0) return part.substr(strlen(key) + 1);
    return std::string();
}
// What's yours, by file. Everything else in the folder came with the mod or is a setting for the whole game.
const wchar_t* const kYours[] = {L"homes.ini", L"homes-furniture.txt", L"homes-rearranged.txt", L"home-lamps.txt", L"garage.txt", L"garages.ini", L"businesses.ini", L"economy-state.ini",
                                 L"bank.ini", L"pets.ini", L"crime.ini", L"dealer.ini", L"burglary.ini", L"cleaner.ini", L"counter.ini", L"haunt.ini", L"needs.ini", L"career.ini", L"skills.ini", L"neighbours.ini", L"tenants.ini", L"livein.ini", L"feelings.ini", L"cards.ini",
                                 L"standing.ini", L"backrooms.ini", L"night.ini", L"word.ini", L"carcare.ini", L"market.ini", L"auction.ini", L"wardrobe.ini", L"salon-own.ini", L"clothes-own.ini", L"outfits.ini"};
// How you've set the mod up comes along into a new world; what you own doesn't.
void settingsInto(const std::wstring& to) {
    auto some = [&](const wchar_t* file, const std::function<bool(const std::string&)>& wanted) {
        std::string out;
        for (const std::string& raw : util::readLines(util::dataDir() + file)) {
            const std::string l = util::trim(raw);
            const size_t eq = l.find('=');
            if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
            if (wanted(util::trim(l.substr(0, eq)))) out += l + "\r\n";
        }
        if (!out.empty()) util::writeFile(to + file, out);
    };
    some(L"homes.ini", [](const std::string& k) { return (k.find('.') == std::string::npos && k != "spawn" && k != "front_door" && k != "berth") || k.rfind("sign.", 0) == 0; });
    some(L"bank.ini", [](const std::string& k) { return k == "income"; });
    some(L"needs.ini", [](const std::string& k) { return k == "on"; });
    some(L"livein.ini", [](const std::string& k) { return k == "sit_with_you"; });
    some(L"feelings.ini", [](const std::string& k) { return k == "on"; });
    some(L"economy-state.ini", [](const std::string& k) { return k == "mode"; });
}
std::string newId() {
    std::random_device rd;
    for (;;) {
        const std::string id = util::fmt("%08x", unsigned(rd() ^ GetTickCount()));
        if (!there(id)) return id;
    }
}
std::string payloadFor(const std::string& id, const std::string& was) {
    const int d = economy::dateNumber();
    return id.empty() ? (was.empty() ? "" : "was=" + was) : "id=" + id + (d >= 0 ? ";at=" + std::to_string(d) : "");
}
bool intoSave(const std::string& payload) { return config::may(config::Saves) && bank::send("vice_living.world_set", util::fmt("{\"gen\":%d,\"data\":\"%s\"}", g_gen, payload.c_str())); }
bool startAgain() {
    g_changing = true;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    const auto again = vh ? reinterpret_cast<void (*)()>(GetProcAddress(vh, "requestPluginReload")) : nullptr;
    if (again) again();
    return again != nullptr;
}
void startAfresh(const std::string& id) {
    CreateDirectoryW(root().c_str(), nullptr);
    if (!util::writeFile(root() + L"active.txt", id + (g_new && id.empty() ? util::fmt("\r\nnew %lu %d", GetCurrentProcessId(), g_newGen) : util::now() - g_asked < 60.0 && g_asked > 0 ? std::string("\r\nasked") : std::string()))) {
        util::log("worlds: can't write worlds\\active.txt: staying in %s", g_id.empty() ? "the shared world" : g_id.c_str());
        g_differs = 1e18;
        return;
    }
    g_changing = true;
    util::log("worlds: this save's world is %s, this one is %s: the mods start afresh", id.empty() ? "the shared one" : id.c_str(), g_id.empty() ? "the shared one" : g_id.c_str());
    if (startAgain()) return;
    util::notify("This save has homes and businesses of its own. Start the game again to be in them.");
}
// A save with a world of its own, and the game still in it: note the date, and see when a new story has begun instead.
void keepDate(double now) {
    static double next = 0, back = 0, wrote = 0;
    if (now < next) return;
    next = now + 2.0;
    const int d = economy::dateNumber();
    if (g_state != "ok" || g_id.empty() || g_saveId != g_id || d < 0) { back = 0; return; }
    if (d < g_at && d < 365 && story::on()) {  // before the date it was at, in the year only a new story is in, and in its first mission
        if (!back) back = now;
        else if (now - back > 20.0) {
            util::log("worlds: a new game (day %d, the save was at day %d): it doesn't take the homes of %s along", d, g_at, g_id.c_str());
            if (intoSave(payloadFor("", g_id))) g_new = true, g_newGen = g_gen;
            else if (static bool told = false; !told && !config::may(config::Saves)) told = true, util::notify("A new story, but the homes of the one before: Vice Living may not write into your saves. Allow it in Real Estate, Settings, Playing on a Server");
            back = 0, next = now + 20.0;
        }
        return;
    }
    back = 0;
    if (d > g_at && parts::settled() && now - wrote > 15.0) wrote = now, intoSave(payloadFor(g_id, ""));
}
}  // namespace

void begin() {
    if (g_begun) return;
    g_begun = true;
    std::string id;
    const std::vector<std::string> lines = util::readLines(root() + L"active.txt");
    if (!lines.empty()) id = util::trim(lines[0]);
    g_tell = lines.size() > 1 && util::trim(lines[1]) == "asked";
    unsigned long run = 0;
    g_new = id.empty() && lines.size() > 1 && sscanf_s(lines[1].c_str(), "new %lu %d", &run, &g_newGen) == 2 && run == GetCurrentProcessId();
    if (!id.empty() && !there(id)) {
        util::log("worlds: %s was the last one, but its folder is gone: the shared one", id.c_str());
        id.clear();
    }
    g_id = id;
    if (!g_id.empty()) util::log("worlds: in the world %s", g_id.c_str());
}
std::wstring dir() {
    begin();
    return g_id.empty() ? util::dataDir() : root() + wide(g_id) + L"\\";
}
// From the moment the save names another world: the date and the money are that save's already, and a new day would be booked into this one.
bool changing() { return g_changing || (g_differs > 0 && g_differs < 1e17); }

void heard(const std::string& state, const std::string& payload, int generation) {
    if (state != g_state || generation != g_gen) util::log("worlds: the save says %s%s%s (%d)", state.c_str(), payload.empty() ? "" : ": ", payload.c_str(), generation);
    g_state = state, g_gen = generation;
    if (g_new && state == "ok" && generation != g_newGen) {  // another save was loaded: not the new game any more
        g_new = false;
        if (g_id.empty()) util::writeFile(root() + L"active.txt", "");
    }
    if (state != "ok") return;
    const std::string id = field(payload, "id"), was = field(payload, "was"), at = field(payload, "at");
    g_at = at.empty() ? -1 : atoi(at.c_str());
    g_saveId = good(id) ? id : "", g_was = good(was) ? was : "";
}

void tick(double now) {
    if (g_changing) return;
    if (g_tell && parts::settled()) {
        g_tell = false;
        util::writeFile(root() + L"active.txt", g_id);
        util::notify(g_id.empty() ? "This save shares its homes and businesses with your other saves again. Save your game to keep it that way."
                                  : "This save has homes and businesses of its own now. Save your game to keep it that way.");
    }
    static double calm = 0;  // (after a load the mission is over at once, and the save's new number comes a few seconds later: seen in the game)
    if (!g_new || !parts::settled() || story::on()) calm = 0;
    else if (!calm) calm = now;
    if (g_new && g_id.empty() && g_saveId.empty() && calm && now - calm > 20.0) {
        g_new = false;
        util::writeFile(root() + L"active.txt", "");
        util::notify("This new game shares its homes and businesses with your other saves. To give it its own: Real Estate, Settings, This Save");
    }
    keepDate(now);
    if (now >= g_nextAsk) g_nextAsk = now + (g_state.empty() ? 3.0 : 20.0), bank::send("vice_living.world_ask", "{\"v\":1}");
    if (g_state != "ok" || g_saveId == g_id) { g_differs = 0; return; }
    if (!g_saveId.empty() && !there(g_saveId)) {  // its folder was deleted, or the save is from another computer
        static std::string told;
        if (told != g_saveId) {
            told = g_saveId;
            util::log("worlds: this save wants %s, and there's no such folder", g_saveId.c_str());
            util::notify("This save had homes and businesses of its own, but their folder is gone (ViceLiving, worlds, %s). You see the shared ones.", g_saveId.c_str());
        }
        if (g_id.empty()) return;
    }
    if (!g_differs) g_differs = now;
    if (now - g_differs < 1.0 || ((jobs::queued() || jobs::busy()) && now - g_differs < 15.0)) return;  // nothing half done
    startAfresh(there(g_saveId) ? g_saveId : "");
}

bool afresh() { return startAgain(); }
std::string request(const std::string& act, const std::string& arg) {
    if (g_state != "ok") return g_state == "unknown" ? "This save can't be read right now. Load it again, then try once more" : "This needs a newer VISE (0.6 or later)";
    if (!config::may(config::Saves)) return "Switched off: see Playing on a Server in the settings";
    if (g_changing) return "One moment";
    if (auction::live()) return "Finish the auction first";
    if (cards::on()) return "Finish Card Night first";  // (what you brought is on the table, in these files)
    if (act == "shared") {
        if (g_id.empty()) return "This save shares its homes and businesses already";
        if (!intoSave(payloadFor("", g_id))) return "The phone can't reach the save right now. Try again";
        g_asked = util::now();
        return "Back to the homes and businesses all saves share. Save your game to keep it";
    }
    if (act != "own") return "";
    if (!g_id.empty()) return "This save has its own homes and businesses already";
    std::string id = arg == "back" ? g_was : newId();
    if (arg == "back" && !there(id)) return "Those are gone";
    if (arg != "back") {
        const std::wstring to = root() + wide(id) + L"\\";
        CreateDirectoryW(root().c_str(), nullptr);
        if (!CreateDirectoryW(to.c_str(), nullptr)) return "Vice Living can't write in its folder";
        if (arg == "copy") {
            int n = 0;
            for (const wchar_t* f : kYours) n += CopyFileW((util::dataDir() + f).c_str(), (to + f).c_str(), FALSE) ? 1 : 0;
            util::log("worlds: %s begins with a copy of %d files", id.c_str(), n);
        } else settingsInto(to);
        util::writeFile(to + L"about.txt", "What one of your saves has of its own in Vice Living: homes, cars, businesses, outfits. Deleting this folder deletes them.\r\n");
    }
    if (!intoSave(payloadFor(id, ""))) return "The phone can't reach the save right now. Try again";
    g_asked = util::now();
    return "This save gets homes and businesses of its own. Save your game to keep it";
}

std::string json() {
    return util::fmt("{\"can\":%s,\"own\":%s,\"back\":%s}", g_state == "ok" ? "true" : "false", g_id.empty() ? "false" : "true", there(g_was) ? "true" : "false");
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "own" || sub == "shared") return request(sub, arg);
    return util::fmt("here %s; the save says %s, %s%s, was %s (%d), last at day %d", g_id.empty() ? "shared" : g_id.c_str(), g_state.empty() ? "nothing" : g_state.c_str(), g_saveId.empty() ? "shared" : g_saveId.c_str(),
                     g_changing ? ", changing" : "", g_was.empty() ? "-" : g_was.c_str(), g_gen, g_at);
}
}  // namespace worlds
