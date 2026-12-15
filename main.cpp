// Character Creator: Jason's and Lucia's face, skin, eyes, lashes, teeth and body parts from any adult character in the
// game, kept on through cutscenes and loads, plus garments in your own colours. A mod of its own, with its own menu
// (End, or RB + d-pad right). Built with Kerosene's shared helpers and menu (MIT, see LICENSE-Kerosene), not inside Kerosene;
// Body Shape and Hair & Body stay Kerosene's pages.
#include "kerosene.h"

HMODULE g_module = nullptr;

namespace {
bool g_unloaded = false;

void uiMain() {
    static bool started = false;
    if (started) return;
    started = true;
    // Its own key and pad combo, apart from Kerosene's (F4, RB + d-pad left) and Protagonist Swap's (Home): CharacterCreator\settings.ini menu_key=0x23,
    // menu_pad=RB+Right.
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        ui::settings.keys[int(ui::Hotkey::Menu)] = ini.geti("menu_key", VK_END);
        const int pad = ui::padComboFromName(ini.get("menu_pad", "RB+Right"));
        ui::settings.pads[int(ui::Hotkey::Menu)] = pad ? pad : 0x0208;
        for (int h = 1; h < int(ui::Hotkey::Count); ++h) ui::settings.keys[h] = -1;  // Kerosene's other hotkeys aren't here
        ui::settings.showLogo = true;
        ui::settings.accent = ini.geti("accent", 1);  // Neon Pink: its own look, not Kerosene's
    }
    models::load();
    creator::buildMenu();  // the first page: what End opens
    util::log("Character Creator ready: %s or %s opens it", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
              ui::padComboName(ui::padCombo(ui::Hotkey::Menu)).c_str());
    util::toast("Character Creator ready: %s (pad: %s)", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                ui::padComboName(ui::padCombo(ui::Hotkey::Menu)).c_str());
    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!g_unloaded) {
            ui::tick(now, dt);
            game::learnRotationUnits();
            models::validateSome(40);
            creator_research::tick(now);
            garments::tick(now);
            creator::tick(now);
        }
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return false; }
void add(const char*, double) {}
}  // namespace perflog

// Kerosene's Wardrobe calls this (when this mod is loaded) right before it changes Jason's or Lucia's clothes: the
// creator lets that change stand instead of putting its whole outfit back.
extern "C" __declspec(dllexport) void CreatorWholeHold() { creator::wholeHold(); }

// Other mods ask this before acting on a button (Vice Living: D-pad right, which menus use too).
extern "C" __declspec(dllexport) int CreatorMenuOpen() { return ui::isOpen() || ui::textInputActive() ? 1 : 0; }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        g_unloaded = true;
        if (!reserved) garments::shutdown();
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        break;
    }
    return TRUE;
}
