# Vice Living on Project ReVIve

[Project ReVIve](https://github.com/VictoryX-dev/Revive) is another runtime for GTA VI's Xbox Series dump. Vice Living runs on it unchanged through ViceHook. ViceHook 0.3.2 finds ReVIve's game image (`vx-image-*.dll`) and binds the game's natives as it does under VODKA. One thing has to be set up differently.

**ReVIve loads every `.dll` and `.asi` in its `mods` folder itself.** ViceHook loads every `.asi` in its own folder too, from copies, so the two can't share a folder: every plugin would start twice. `ViceHookBoot.dll` (this folder, `boot.cpp`) solves it. It's the only file ViceHook needs in ReVIve's `mods` folder, and it loads ViceHook from a `vicehook` folder beside it, where the plugins live.

## Layout

```
<ReVIve folder>\
  revive-runtime.exe
  mods\
    ViceHookBoot.dll         from this release (or build it: build.bat, Visual Studio C++)
    (other DLL mods that ReVIve should load itself, e.g. a texture loader)
  vicehook\
    ViceHook.dll             from your ViceHook / VODKA install (mods\ViceHook.dll there)
    ViceHook.ini
    ViceLiving.asi
    ViceLiving\              the data folder, as under VODKA
    (other ViceHook plugins: Kerosene.asi, CharacterCreator.asi..., each with its folder)
```

`vicehook\ViceHookBoot.log` says whether ViceHook was loaded. `vicehook\ViceHook.log` is ViceHook's own log, with Vice Living's lines in it.

## Tested

On 2026-12-17, on an RTX 4070 Laptop GPU with ReVIve dev-2026.12.13-99-28e4583 and the Series S profile (`--console series-s`), Vice Living worked in the world: going into a home, placing furniture, sitting, Rearrange and Buy. Spawning furniture takes a few seconds longer than under VODKA.

Newer ReVIve builds (dev-2026.12.16-124) lost the GPU within a minute on that laptop, with or without mods. That's a ReVIve problem on NVIDIA, not Vice Living's.

The phone apps need VISE and phone-kit, which weren't tried under ReVIve.
