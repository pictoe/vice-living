# Kerosene code used by both mods

The parts of [Kerosene](https://github.com/ACDevkit/Kerosene) that Vice Living and the Character Creator compile into their own `.asi` files: shared helpers, the menu, the clothing engine, wallet, teleports, spawning and vehicle parts. Used with the Kerosene developer's permission, under Kerosene's MIT License (`LICENSE`).

Only the files the two builds use are here. They come from a newer Kerosene than any published release, so they can differ from the public one. The Character Creator's code moved to [pictoe/character-creator](https://github.com/pictoe/character-creator), which has the same copy of this folder.

The mods don't need Kerosene installed to run. Players need only ViceHook.

- `src`, `include`: Kerosene's code. © ACDevkit and the Kerosene contributors, MIT.
- `sdk/vicehook`: the ViceHook SDK the mods build against: headers and `ViceHook.def`. MIT, © Ethan Aldrich; see `sdk/vicehook/LICENSE` and `sdk/vicehook/NOTICE.md`. `natives.h` is adapted from the GTA VI NativeDB of [ScriptHook VI](https://github.com/modpapi/scripthook-vi), licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
