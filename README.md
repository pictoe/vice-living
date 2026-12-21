# Vice Living

Two mods for GTA VI on PC: **Vice Living**, which puts seven shopping apps on the game's own phone and lets you live in what you buy, and the **Character Creator**, a menu that gives Jason and Lucia a new face, skin, eyes and body parts.

They're separate: install either one, or both.

**[Download](../../releases/latest)** · [Install](#install) · [What's in it](#vice-living) · [Character Creator](#character-creator) · [Problems?](#problems) · [Changelog](CHANGELOG.md)

<p align="center">
  <img src="docs/img/realestate.jpg" width="19%" alt="Real Estate app on the in-game phone">
  <img src="docs/img/garages.jpg" width="19%" alt="Garages for sale">
  <img src="docs/img/cars.jpg" width="19%" alt="Cars app">
  <img src="docs/img/furniture.jpg" width="19%" alt="Furniture app">
  <img src="docs/img/boutique.jpg" width="19%" alt="Boutique app">
</p>

## Download

Get the zips from the [latest release](../../releases/latest):

| Zip | What's in it |
|---|---|
| **ViceLiving.zip** | The mod, its data, every photo the phone apps show, and `Install.cmd`. |
| **CharacterCreator.zip** | The mod and its parts catalogue. |
| **ViceLiving-ReVIve-loader.zip** | Only for [Project ReVIve](https://github.com/VictoryX-dev/Revive): the loader it needs. |

## What you need

- The game running on PC through VODKA (or another runner) with **ViceHook** 0.3.2 or newer (tested up to 0.14.2), which loads `.asi` mods from the runner's `mods\` folder.
- VISE's installer (0.8.0) asks you to move `mods\ViceHook.dll` out. Either way works: with ViceHook 0.14.2 in `mods\`, or without it, when VISE's own bridge runs Vice Living from `plugins\` (`Install.cmd` sees this and picks the folder). The whole mod was tested both ways.
- For Vice Living's phone apps: VISE 0.5.2 or newer (tested up to 0.8.0) and [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0.

Kerosene doesn't need to be installed: the parts of it the mods use are built into them.

## Install

**Vice Living**

1. Close the game and unzip **ViceLiving.zip**.
2. Drag your runner folder (the one with `mods\` in it, such as `vodka-win64`) onto **Install.cmd**, or double-click it and type the folder.

It copies the mod, checks every file, and puts the seven apps on the phone (on the home screen's next page with VISE 0.9.5 or newer; behind its **Next Page** tile with an older VISE). Updating works the same way and keeps your homes, furniture, cars and garages.

<details><summary>Installing by hand</summary>

1. Copy what's in the zip's `mods` folder (`ViceLiving.asi` and the `ViceLiving` folder) into the runner's `mods\` folder, or into `plugins\` when only VISE's bridge is there (no `ViceHook.dll` in `mods\`).
2. Install the apps with Python 3: `python phone-apps\install.py <runner folder>`. It writes them to `scripts\phone_kit\apps\living-*`, with their photos.
3. Python skips the phone-kit fixes `Install.cmd` makes (see [Problems](#problems)).
</details>

**Character Creator:** unzip **CharacterCreator.zip** and copy what's in its `mods` folder into the runner's `mods\` folder.

## Vice Living

Six apps on the iFruit phone. The phone is the shop: you buy, sell and travel there. Everything else happens in the world: look at something and press **E** or **D-pad right** (hold for the second action).

| App | What you do with it |
|---|---|
| **Real Estate** | Buy a home outright or as a cheaper fixer-upper, look inside first, go there, rent it out for daily rent, sell for 70%. **Garages:** about 140 house garages no mission uses, with photos. A garage on a home's lot comes with the home. |
| **Cars** | Buy any car; it's delivered beside you and kept with its paint and parts. Bring any of your cars to you, or go to the garage it's parked in. Each has a marker on the map. Sell it for 60% of what you paid. A wrecked car comes back through an insurance claim. |
| **Furniture** | Over 1,800 pieces, by room. They go into your home's storage. |
| **Rearrange House** | A free camera over your home, as in The Sims. Move, turn, colour and put away anything, the house's own furniture too. Buy mode puts the real piece at the crosshair. |
| **Businesses** | Each pays its income into BuckMe every in-game day. Upgrade one three times (+20% each), or do a restock run to a supplier and back for +50% over three days. |
| **Boutique** | Every piece of the wardrobe (about 4,800, the ones no store sells too), Jason's and Lucia's, each with a photo of it worn. Put it on at a wardrobe at home. |
| **Pets** | 56 animals, from 31 dog breeds to cats, parrots, iguanas, tortoises and farm animals. Name it, and rename it any time. It lives at your home, or up to three follow you and ride in your car. Pet it with E. The bigger dogs and the bull fight on your side; pets can't be hurt. |

**At home:** the front door, a wall safe for your cash, beds to sleep in (the house's own too), a repair tool for each fixer-upper job, every chair and sofa to sit on, and wardrobes: tap to change into your next saved outfit, hold to save what you wear (8 outfits each for Jason and Lucia; hair and face stay as they are).

**Garages:** drive up to the door and press E / D-pad right to park. On foot at the door, E takes a car out (hold for the next one).

**Rearrange House keys:** Backspace / D-pad down undoes; Home / D-pad up twice puts the house's own things back; F / D-pad right opens Buy mode; V / D-pad left changes colour; G / R3 copies the piece you point at.

**Leonida Account:** with the [Leonida Account](https://github.com/wnonymoux-rgb/leonida-account) bank mod installed (VISE 0.8.0+), its account pays what cash and BuckMe can't, and takes the income BuckMe can't hold.

How each part works: [vice-living/README.md](vice-living/README.md).

## Character Creator

Pick a face, skin tone, eyes, lashes, teeth and body parts from any adult character in the game, for Jason or Lucia. The look stays on through cutscenes, respawns and loads. Clothes can be worn in your own colours, and looks can be saved.

**End** opens the menu (on a controller, **RB + D-pad right**).

Your picks and saved looks are written to `mods\CharacterCreator\creator.ini`.

More: [character-creator/README.md](character-creator/README.md).

## Problems?

| What happens | What to do |
|---|---|
| The phone stays blank or grey after switching apps | Fixed in v1.9 ([#1](../../issues/1)). Run the new `Install.cmd`. |
| The apps don't show on the phone | VISE and phone-kit must be installed first; then run `Install.cmd` again. With VISE 0.9.5 or newer they're on the home screen's next page (press Down past the last row); with an older VISE, behind its **Next Page** tile. |
| An app opens but its lists stay empty | Update to v1.11.5 or newer if your game folder is right on a drive (like `E:\VODKA`): phone-kit can't hand the apps their files there ([#3](../../issues/3)). Otherwise run `Install.cmd` again from the runner folder you play from: the apps point at that folder by name. |
| Nothing happens in game | Check `mods\ViceHook.log` (or `vise.log` on VISE's bridge) for a "Vice Living ready" line. ViceHook 0.3.2 or newer is needed. If VISE's installer moved `mods\ViceHook.dll` away, run `Install.cmd` again: it puts the mod in `plugins\`. |
| Esc in Rearrange House opens the pause menu, or V the map | Update to v1.11.5 or newer: older versions on VISE's own ViceHook bridge let those keys through to the game. |
| Nothing goes back a page in a phone app on a keyboard | Update to v1.12 and run `Install.cmd` again: R is the apps' Back (Backspace never was, and Esc opens the pause menu). B does it on a pad. |

**phone-kit fixes:** `Install.cmd` changes three lines in your own `scripts\phone_kit_runtime.luau` (phone-kit 0.3.0), keeping the old file as `phone_kit_runtime.luau.before-vice-living`. An app's frames are let go when you switch apps, and the handset gets 8 seconds instead of 1.5 to show a slow first frame, and R on a keyboard works as the apps' Back (v1.12), as B does on a pad. To leave phone-kit as it is, run `powershell -ExecutionPolicy Bypass -File install.ps1 -NoPhoneKitFix` instead.

Found a bug? [Open an issue](../../issues/new) with what you did and the end of `mods\ViceHook.log`.

## Building from source

Everything needed is in this repository. You need Visual Studio's C++ tools (the "Desktop development with C++" workload).

1. Download or clone the repository.
2. Run `vice-living\build.bat` and `character-creator\build.bat`.
3. Each writes its mod to its own `build\` folder.

Both mods compile in parts of [Kerosene](https://github.com/ACDevkit/Kerosene) (shared helpers, the menu, the clothing engine), which are in the `kerosene` folder. Kerosene doesn't need to be installed to play.

## Credits and licence

Both mods use Kerosene's code with its developer's permission, under the MIT License, © ACDevkit and the Kerosene contributors (see `kerosene/LICENSE`). Taking money out the game's way uses the removal step and record that the [viper](https://github.com/viper-community/viper) project's bank-balance-editor found; the code is our own. The ViceHook SDK is MIT, © Ethan Aldrich; its native list comes from the GTA VI NativeDB (CC BY 4.0). See `kerosene/README.md`. The phone apps run on VISE and phone-kit.

The photos in ViceLiving.zip are screenshots taken in the game by the mod's own photo studio.

This is a fan project, not made by or connected with Rockstar Games.

portwatch-verify-ly7pcqnoiuzy
