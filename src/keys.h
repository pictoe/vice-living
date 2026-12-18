#pragma once
// Vice Living's own keyboard filter (keys.cpp): keys kept from the game whatever loads the mod (VISE's bridge too).
namespace keys {
void tick();      // script thread, every frame: puts the filter in (retries every 3 s until it's in)
bool on();        // some keyboard path of the layer or the game has the filter
void blockAll();  // this frame: every key kept from the game (lapses 0.4 s after the last call)
}  // namespace keys
