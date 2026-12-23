// labels.h: names of our own on the game's map markers (v1.19, issue #9: "a section on the map with your houses").
// The game takes a marker's name as the hash of a text label it knows. ViceHook 0.16 and newer can give a label a text
// (textLabelSet, up to 256 labels a game), so each owned place gets a label of its own. Older ViceHooks can't: there the
// marker keeps the game's general name ("Safehouse"). Looked up while running, so the mod still loads on both.
// VISE's own ViceHook.dll says yes to a label the game doesn't have and then shows nothing: a marker with a blank name.
// There our script beside us names them instead (names below, homes.cpp sendMapSection, vice_living_phone.luau).
#pragma once
#include "kerosene.h"
#include <map>
#include <set>
#include <string>

namespace labels {
using SetFn = BOOL (*)(uint32_t, const char*);
inline SetFn setter() {
    static SetFn f = [] {
        SetFn r = nullptr;
        bool vise = false;
        for (const wchar_t* n : {L"ViceHook.dll", L"ViceHook.asi"})
            if (HMODULE m = GetModuleHandleW(n); m && !r) {
                r = reinterpret_cast<SetFn>(reinterpret_cast<void*>(GetProcAddress(m, "textLabelSet")));
                vise = vise || GetProcAddress(m, "vise_compat_vicehook_init");
            }
        // With VISE running, our script names every marker anyway (vice_living_phone.luau, name_marker), also beside ViceHook's
        // own ViceHook.dll. Naming them here too was never tested in that setup, and a crash on Show on the Map was reported
        // from it (issue #14): one way only. A VISE too old for text_key leaves the marker its general name.
        vise = vise || GetModuleHandleW(L"vise_core.dll");
        if (vise) r = nullptr;
        util::log("labels: map markers %s", vise ? "get their names from our script (VISE)" : r ? "can carry our own names" : "keep the game's names (this ViceHook has no textLabelSet)");
        return r;
    }();
    return f;
}
inline std::map<int, std::string>& names() { static std::map<int, std::string> m; return m; }  // marker -> what it should say
// key: which place (stays the same); text: what the map says; extra: only while there is plenty of room (places for sale:
// what you own must always get its name, and a game has 256 labels for every mod together)
inline bool nameBlip(int blip, const std::string& key, const std::string& text, bool extra = false) {
    static std::set<uint32_t> used;
    if (!blip || text.empty()) return false;
    std::string& said = names()[blip];
    said.clear();
    for (char ch : text) said += (ch == '"' || ch == '\\' || ch == ';' || static_cast<unsigned char>(ch) < 32) ? ' ' : ch;  // it goes through JSON
    SetFn set = setter();
    if (!set) return false;
    const uint32_t label = util::joaat(("vice_living_" + key).c_str());
    if (extra && !used.count(label) && used.size() >= 150) return false;
    if (!set(label, text.c_str())) return false;
    used.insert(label);
    vh::invoke<void>(0xDDBB343E2839E45Eull, blip, label);  // _BLIP_SET_TEXT_BY_HASH
    return true;
}
// Icons (v1.19, issue #9: "the marker doesn't show"): the names used before, blip_safehouse and blip_app_property, draw
// nothing and a black disc. These were all seen on the map; the ones without a name were found on the game's own markers.
constexpr uint32_t kBasket = 0x48B01986, kPump = 0x6A226E4E, kCutlery = 0x881D1193, kCocktail = 0x7602FCD1, kCarKey = 0x9FB3E473;
inline uint32_t house() { return util::joaat("blip_house"); }
inline uint32_t garage() { return util::joaat("blip_garage"); }
// One marker for our script: which, its icon in the "Vice Living" section of the map's own list (0: not in there, only
// named), its name (VISE 0.9.8; vl-phone\vice_living_phone.luau does it)
inline std::string mark(int blip, uint32_t icon) {
    const auto it = names().find(blip);
    return std::to_string(blip) + ":" + std::to_string(icon) + ":" + (it == names().end() ? "" : it->second) + ";";
}
}  // namespace labels
