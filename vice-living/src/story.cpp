// Vice Living - story.cpp (2026-12-23, issue #17): our homes, guards and wanted-level help must keep out of the game's own
// missions. A player's mission wanted a wanted level that never came, and stood still with the controls locked.
// Three signs, any of them is enough (none covers every mission):
//   1. the flag the game's scripts set, read from where the game's own setter writes it (found by that setter's code, as VISE, MIT)
//   2. the words on the game's objective line ("Search the trailers for the crystal"): empty in everyday play (seen 2026-12-23
//      at Trailer 14, where the flag was 0; the place in memory as VISE's docs/objective-text.md has it, MIT)
//   3. a mission's own script running: those that have a script "<name>intro" beside them, and a few more by name
#include "kerosene.h"
#include "config.h"
#include "story.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace story {
namespace {
constexpr uint32_t kSetter = 0x3E95DE0;  // cmp [rip+d], cl; je +6; mov [rip+d], cl; ret
const volatile uint8_t* flagAt() {
    static const volatile uint8_t* at = [] () -> const volatile uint8_t* {
        if (config::console()) return nullptr;
        const uint8_t* c = reinterpret_cast<const uint8_t*>(getGameBase()) + kSetter;
        if (!util::memReadable(uint64_t(c), 16) || c[0] != 0x38 || c[1] != 0x0D || c[6] != 0x74 || c[7] != 0x06 || c[8] != 0x88 || c[9] != 0x0D || c[14] != 0xC3) return nullptr;
        int32_t a, b;
        memcpy(&a, c + 2, 4), memcpy(&b, c + 10, 4);
        const uint8_t* f = c + 6 + a;
        return f == c + 14 + b && util::memReadable(uint64_t(f), 1) ? f : nullptr;
    }();
    return at;
}
// The words on the objective line, "" when there are none.
std::string objective() {
    if (getGameVersion() != KEROSENE_GAME_BUILD || config::console()) return "";
    const uint64_t at = uint64_t(getGameBase()) + 0x9E24DE8;
    if (!util::memReadable(at, 8)) return "";
    const uint64_t ui = *reinterpret_cast<const uint64_t*>(at);
    if (!ui || !util::memReadable(ui + 0x130, 0x200)) return "";
    const char* s = reinterpret_cast<const char*>(ui + 0x130);
    return std::string(s, strnlen(s, 0x1FF));
}
constexpr const char* kMissions =
    "airportheistarmouredtruck airportheistbondbeach airportheistbondbus airportheistcateringtruck airportheistdatahack airportheistdrone "
    "airportheistfinale airportheistgangintegration airportheistrecruit airportheistscope airportheisttailbodybuilders airportheisttrainingmontage "
    "antiquechase antiquegive antiqueintro antiquerecover antiquesearch bankheistfinale bankheistprepacquireexplosives bankheistprepcartelkidnap "
    "bankheistpreppickupbombs bankheistpreprescuesafecracker bankheistsetup billionairefinale billionairefun billionairehouseattack billionairemeetboss "
    "billionairemotel billionairepenthouse billionairepickup billionairepregnant billionairered billionairevisitlawyer billionairewheelchairescape clubdeal "
    "clubgetevidence clubheli clublaunchparty clubmeet clubpromoter clubscuffle clubtowerblock clubvideo coastguardcargoship coastguardraid "
    "coastguardsnifferdog coastguardstealhelis cubanbankrobberydowntown cubanbankrobberyshorefronthqdowntown cubanbankrobberyshorefrontoceanbeach "
    "cubanintro cubanjewelrysearchrockridge cubanvaultrobbery dirtdiggerdatatheft dirtracerfinale dirtracermallrobbery dirtracerprepjob ecogroupaquarium "
    "ecogroupaquariumprotest ecogroupfinale ecogroupfracking ecogroupmonkeylab ecogroupmonkeylabprotest introairboat introbankaccount introplaneshepherd "
    "introprison introprologue keysbosscarcollateral keysbosscleanup keysbossneighborrent keysbossplanedinnerdate keysbossradarstation keysbosssalvagedrugs "
    "keysbossshoprent luciasmomhouseflip moneycardealership moneyescort moneyhotelmeet moneykidnap moneypartyhard motelambulance motelcheck "
    "motelgetpainkillers motelmontage motelmudclub motelrecoverrent motelstealcontracts robberbankjob robberboatchase robberdeathambush robbergetawaydriver "
    "robbergetawaydriverprep robbergetvehicle robberkilldriver roguedeputyplayerkidnapping safehousemovefurniture safehousetaxiflashback "
    "showroomferrycarsteal showroomtrailercardeliver smugglerdeliverymission smugglerrecoverplane smugglerrivaloperation streetracerlearntheropes "
    "stuntpromoterdirectedstunt06 stuntpromoterdirectedstunt08 stuntpromoterlaunchparty stuntpromoterpitch stuntpromoterplane stuntpromoterstadiumjump "
    "stuntpromotertrials survivalcompoundretestdefenses survivalcompoundtrap treasurehuntercharter treasurehunterplane treasurehunterrival "
    "treasurehunterrivalatsea ";
const std::map<uint32_t, std::string>& missions() {
    static const std::map<uint32_t, std::string> m = [] {
        std::map<uint32_t, std::string> v;
        for (const std::string& n : util::split(kMissions, ' ')) if (!n.empty()) v[util::joaat(n.c_str())] = n;
        return v;
    }();
    return m;
}
std::vector<uint32_t> running() {
    std::vector<uint32_t> v;
    SCRIPT::SCRIPT_THREAD_ITERATOR_RESET();
    for (int i = 0; i < 2000; ++i) {
        const int id = SCRIPT::SCRIPT_THREAD_ITERATOR_GET_NEXT_THREAD_ID();
        if (id == 0) break;
        if (const uint32_t h = uint32_t(SCRIPT::_GET_HASH_OF_THREAD(id))) v.push_back(h);
    }
    return v;
}
bool g_on = false;
double g_until = 0;
std::string g_what;
}  // namespace
bool on() { return g_on; }
const std::string& what() { return g_what; }
void tick(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 0.5;
    const volatile uint8_t* f = flagAt();
    std::string why = f && *f ? "the game's mission flag" : "";
    if (why.empty()) {
        const std::string o = objective();
        if (!o.empty()) why = "\"" + o + "\"";
    }
    if (why.empty())
        for (uint32_t h : running()) {
            const auto it = missions().find(h);
            if (it != missions().end()) { why = it->second; break; }
        }
    if (!why.empty()) g_until = std::max(g_until, now + 10.0), g_what = why;  // and a little after it: its last scene, the police it leaves you with
    const bool was = g_on;
    g_on = now < g_until;
    if (g_on != was) util::log("story: %s", g_on ? ("a mission is on (" + g_what + "): homes, guards and the wanted level are left to the game").c_str() : "the mission is over");
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "scripts") {
        std::vector<uint32_t> v = running();
        std::sort(v.begin(), v.end());
        const volatile uint8_t* f = flagAt();
        std::string s = util::fmt("flag %d, on %d; %zu threads:", f ? int(*f) : -1, g_on ? 1 : 0, v.size());
        for (size_t i = 0; i < v.size(); ++i) if (!i || v[i] != v[i - 1]) s += util::fmt(" %08X", v[i]);
        return s;
    }
    if (sub == "run") {  // run NODE: VISE's story flow starts a mission (tests, on VISE only)
        const uint32_t node = uint32_t(strtoul(arg.c_str(), nullptr, 16));
        return util::fmt("asked for %08X: %d", node, int(vh::invoke<BOOL>(0x5649534553544F01ull, node)));
    }
    if (sub == "nodes") {
        std::string s = util::fmt("running %d, status %08X; nodes", int(vh::invoke<BOOL>(0x5649534553544F05ull)), vh::invoke<uint32_t>(0x5649534553544F03ull));
        const uint32_t n = vh::invoke<uint32_t>(0x5649534553544F06ull);
        for (uint32_t i = 0; i < n && i < 60; ++i) s += util::fmt(" %08X", vh::invoke<uint32_t>(0x5649534553544F07ull, i));
        return s;
    }
    if (sub == "markers") {  // every marker on the map: handle, style, place (the pool as VISE reads it, MIT)
        const uint8_t* pool = *reinterpret_cast<const uint8_t* const*>(reinterpret_cast<const uint8_t*>(getGameBase()) + 0x7BC6828);
        if (!util::memReadable(uint64_t(pool), 0x40)) return "no pool";
        const uint64_t entries = *reinterpret_cast<const uint64_t*>(pool), flags = *reinterpret_cast<const uint64_t*>(pool + 0x28);
        const uint32_t stride = *reinterpret_cast<const uint32_t*>(pool + 8), count = *reinterpret_cast<const uint32_t*>(pool + 12), mask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (stride != 0x150 || count > 0x10000 || !util::memReadable(flags, 16) || !util::memReadable(entries, stride)) return "another shape";
        std::string s;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t f = reinterpret_cast<const uint32_t*>(flags)[i];
            if ((mask & ~f) || f >> 31) continue;
            const int h = int(i << 8 | f >> 24);
            const Vector3 at = HUD::GET_BLIP_COORDS(h);
            s += util::fmt(" %X:%08X:%.0f,%.0f,%.0f", h, *reinterpret_cast<const uint32_t*>(entries + size_t(i) * stride + 0x88), at.x, at.y, at.z);
        }
        return s;
    }
    if (sub == "go") {  // go X Y [Z]: to that place (tests)
        teleport::Request r;
        r.label = "a place on the map";
        const bool exact = !arg.empty() && arg[0] == '=';  // =X Y Z: at that height, under a bridge too
        if (sscanf(arg.c_str() + (exact ? 1 : 0), "%f %f %f", &r.to.x, &r.to.y, &r.to.z) < 2) return "go [=]X Y [Z]";
        if (exact) r.mode = teleport::Mode::Exact;
        return teleport::go(r) ? "going" : "busy";
    }
    if (sub == "flag") {  // flag on|off: as if a mission were on (tests)
        g_until = arg == "on" ? util::now() + 3600.0 : 0, g_what = "a test";
        return "a mission is " + arg;
    }
    return "story scripts|run NODE|nodes|flag on/off";
}
}  // namespace story
