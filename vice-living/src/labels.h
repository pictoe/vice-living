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

namespace bank { bool mapList(); }  // bank.cpp: the map's list has a "Vice Living" section (VISE 0.9.8 and newer)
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
// (v1.30: "the icon of the burglary house can't be seen, the one of the drugs is dark") All of this was looked at on the map.
// There are two kinds of icon: pins (a symbol cut into a filled shape: the house, the garage and these four) and symbols that
// stand alone (the van, the lock, the dollar). blip_style_objective paints both parts of a pin in the same pink, a blank
// shape; blip_style_mission paints its symbol black, and a symbol alone black too. blip_bag_drug is dark in every style,
// and a name the game has no icon for shows nothing (blip_contact_mission).
constexpr uint32_t kPill = 0x46D5D7EC, kSkull = 0x944E8C34, kBottle = 0xD78F60F5, kStar = 0xD244B25D;
inline uint32_t icon(const std::string& name) {
    return name == "pill" ? kPill : name == "skull" ? kSkull : name == "bottle" ? kBottle : name == "star" ? kStar : util::joaat(name.c_str());
}
inline uint32_t goThere(uint32_t icon) {  // the style of a place to go to, so that its icon can be seen
    static const std::set<uint32_t> kAlone{util::joaat("blip_van"), util::joaat("blip_car"), util::joaat("blip_lock"), util::joaat("blip_cash"), util::joaat("blip_weapon_pistol"), util::joaat("blip_npc"), util::joaat("blip_objective")};
    return util::joaat(kAlone.count(icon) ? "blip_style_objective" : "blip_style_mission");
}
// One marker for our script: which, its icon in the "Vice Living" section of the map's own list (0: not in there, only
// named), its name (VISE 0.9.8; vl-phone\vice_living_phone.luau does it); a '-' behind the icon: not yours, so it's pink there
inline std::string mark(int blip, uint32_t icon, bool yours = true) {
    const auto it = names().find(blip);
    return std::to_string(blip) + ":" + std::to_string(icon) + (yours ? ":" : "-:") + (it == names().end() ? "" : it->second) + ";";
}
// Our markers outlive the mod when it's loaded again in a running game (VISE's reload key): the new copy doesn't know them,
// and everything stood on the map twice. Their numbers are kept in the program's own environment, which does outlive it.
constexpr const wchar_t* kKept = L"VICE_LIVING_MARKERS";
inline void keepMarkers() {
    static std::wstring s_kept;
    std::wstring all;
    for (const auto& n : names()) if (all.size() < 30000) all += std::to_wstring(n.first) + L",";
    if (all != s_kept) s_kept = all, SetEnvironmentVariableW(kKept, all.empty() ? nullptr : all.c_str());
}
inline void dropOldMarkers() {  // before the first marker of this copy goes up
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    std::wstring all(32000, 0);
    all.resize(GetEnvironmentVariableW(kKept, all.data(), DWORD(all.size())));
    int n = 0;
    for (size_t p = 0, e; (e = all.find(L',', p)) != std::wstring::npos; p = e + 1) {
        int b = _wtoi(all.substr(p, e - p).c_str());
        if (b && engine::blips::exists(b)) engine::blips::remove(b), ++n;
    }
    if (n) util::log("labels: %d markers from before the reload taken off the map", n);
}
// "Trailer 1 is on the map": and where, as the map opens where you stand and the marker may be far away.
inline std::string shown(const std::string& what) {
    return what + (bank::mapList() ? " is on the map. Open the map and pick the house in the list on the left: it's under Vice Living" : " is on the map, as a small white marker: zoom out to find it");
}
}  // namespace labels
