// The game builds a ped's look over several frames. A ped changed or deleted before that is done can take the game down (met by
// Kerosene's wearlook.cpp when deleting): who we dress or send away right after making them is waited for first.
#pragma once
#include "kerosene.h"
#include <algorithm>
#include <memory>
#include <vector>
inline void untilBuilt(const Ped& e) {  // worker fiber; up to 5 s
    if (!game::nativeOk(0x273014C35F437051ull)) { WAIT(500); return; }
    for (int i = 0; i < 100 && game::exists(e) && !PED::IS_PED_READY_TO_RENDER(e); ++i) WAIT(50);
    WAIT(100);
}
// Those of ours who are out of sight already and go in a moment: on no other list, and not to be cleared away before they're built.
inline std::vector<Ped>& going() { static std::vector<Ped> v; return v; }
inline bool isGoing(const Entity& e) { return std::any_of(going().begin(), going().end(), [&](const Ped& p) { return p == e; }); }
// Somebody of ours goes: at once when they're built, else out of sight now and gone once they are (later: something is being put on them).
inline void sendAway(Ped e, bool later = false) {
    if (!game::exists(e)) return;
    if (!later && (!game::nativeOk(0x273014C35F437051ull) || PED::IS_PED_READY_TO_RENDER(e))) { game::deleteEntity(e); return; }
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    going().push_back(e);
    const std::shared_ptr<void> mark(nullptr, [e](void*) { auto& v = going(); v.erase(std::remove(v.begin(), v.end(), e), v.end()); });
    if (!jobs::post("sent away", [e, mark] { untilBuilt(e); Ped gone = e; if (game::exists(gone)) game::deleteEntity(gone); })) game::deleteEntity(e);
}
