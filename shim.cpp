// Character Creator: Kerosene's shared helpers and menu (MIT, see LICENSE-Kerosene) are compiled into this mod; this file
// stands in for the Kerosene features they call that this mod doesn't have. Body Shape, Hair & Body and the rest of
// the Wardrobe stay Kerosene's: from here they're simply not there (or off).
#include "kerosene.h"

namespace pads {
bool readHid(util::Pad*, int*) { return false; }
int connectedFamily() { return 0; }
void padSeen() {}
// While the creator's menu is open: ViceHook keeps the pad's d-pad, A and B and the keyboard from the game.
void block(uint32_t what) {
    uint32_t vh = what & (VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    if (what & kBlockMenuKeys) vh |= VH_BLOCK_KEYBOARD;
    if (vh) blockGameInput(vh);
}
}  // namespace pads
namespace wine { void noteToast() {} }
namespace remember { void changed() {} void pageBuilt(int) {} }
namespace settingsm { void save() {} }
namespace addons {
void teleported(Vector3, bool) {}
void entitySpawned(int, uint64_t, const Entity&) {}
void playerModelChanged(uint64_t, uint64_t) {}
std::vector<std::string> dataLines(int) { return {}; }
std::vector<std::pair<std::string, std::string>> themeSources() { return {}; }
}  // namespace addons
namespace animals { bool controlling() { return false; } void becameAnimal(const Ped&) {} }
namespace asplayer {
Snapshot capture(const Ped&) { return {}; }
void apply(const Ped&, const Snapshot&, bool, bool) {}
void keepOwn(const Ped&) {}
void release(const Ped&) {}
}  // namespace asplayer
namespace bodyguards { bool isBodyguard(const engine::Handle&) { return false; } }
namespace failsafe {
void beforeChange(const char*) {}
int buildMenu() { return -1; }
int health(const Ped&, int) { return -1; }
}  // namespace failsafe
namespace freecam { bool active() { return false; } bool ghostOn() { return false; } }
namespace noclip { bool active() { return false; } }
namespace bookmarks { void rememberSpot() {} void forgetLastSpot() {} }
namespace player { State& state() { static State s; return s; } }
namespace hashspawn { int buildMenu() { return -1; } void preset(int) {} }
namespace npc { void select(const Ped&) {} }
namespace wearlook {
bool active() { return false; }
bool anyOn() { return false; }
int look() { return -1; }
int start(uint64_t, int, std::string* why) { if (why) *why = "not in this mod"; return 0; }
int takeOff(std::string*, bool) { return 0; }
uint64_t model() { return 0; }
void chose(const Ped&) {}
}  // namespace wearlook
// Body Shape is Kerosene's: saved looks here keep the creator's parts, not the body's shape.
namespace bodyshape {
int buildMenu() { return -1; }
int rootMenu() { return -1; }
std::map<std::string, std::string> exportShape(int) { return {}; }
void importShape(int, const std::map<std::string, std::string>&) {}
}  // namespace bodyshape
namespace peds {
bool isLookSaved(uint64_t, int) { return false; }
void toggleSavedLook(uint64_t, int) {}
Ped clothingCandidate() { return Ped{}; }
std::string nameOf(uint64_t key) {
    const models::Model* m = models::find(models::PEDS, key);
    return m ? m->name : util::fmt("0x%016llX", (unsigned long long)key);
}
}  // namespace peds
