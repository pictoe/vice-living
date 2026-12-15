# Vice Living

Two mods for GTA VI on PC: **Vice Living**, which puts five shopping apps on the game's own phone and lets you live in what you buy, and the **Character Creator**, a menu that gives Jason and Lucia a new face, skin, eyes and body parts.

They're separate: install either one, or both.

## Download

Get the zips from the [Releases](../../releases) page:

- **ViceLiving.zip**: the mod, its data, every photo the phone apps show, and the app installer.
- **CharacterCreator.zip**: the mod and its parts catalogue.

## What you need

- The game running on PC through VODKA (or another runner) with **ViceHook**, which loads `.asi` mods from the runner's `mods\` folder.
- For Vice Living's phone apps: [VISE](https://github.com/letilav0/VISE) 0.5.2 or newer and [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0.
- For the app installer: Python 3.

## Vice Living

Five apps on the iFruit phone: **Real Estate**, **Cars**, **Furniture**, **Businesses** and **Rearrange House**.

- **Homes:** buy one outright or as a cheaper fixer-upper. Look inside first, go there, go inside, and sell it for 70%.
- **Living there:** no menus. Look at something and press **E** or **D-pad right**:
  - the front door;
  - a wall safe for your cash;
  - beds to sleep in;
  - a tool for each repair job (a broom, a mop bucket, a toolbox and more).
- **Furniture:** goes into the home's storage. Place it with Rearrange House.
- **Rearrange House:** a free camera over your home, as in The Sims. Move, turn and put away anything, the house's own furniture too.
- **Cars:** delivered beside you and kept in your garage with their paint and parts. Bring any of them to you.
- **Businesses:** each pays its income into BuckMe every in-game day.

Install:

1. Unzip **ViceLiving.zip**.
2. Copy what's in its `mods` folder (`ViceLiving.asi` and the `ViceLiving` folder) into the runner's `mods\` folder.
3. Install the apps: `python phone-apps\install.py <runner folder>`. It writes them to `scripts\phone_kit\apps\living-*`, with their photos.

How each part works: [vice-living/README.md](vice-living/README.md).

## Character Creator

Pick a face, skin tone, eyes, lashes, teeth and body parts from any adult character in the game, for Jason or Lucia. The look stays on through cutscenes, respawns and loads. Clothes can be worn in your own colours, and looks can be saved.

**End** opens the menu (on a controller, **RB + D-pad right**).

Install: unzip **CharacterCreator.zip**, then copy what's in its `mods` folder into the runner's `mods\` folder. Your picks and saved looks are written to `mods\CharacterCreator\creator.ini`.

More: [character-creator/README.md](character-creator/README.md).

## Building from source

Both mods are built with Visual Studio's C++ tools (`build.bat` in each folder). They compile in parts of [Kerosene](https://github.com/ACDevkit/Kerosene) (shared helpers, the menu, the clothing engine).

`build.bat` looks for the Kerosene source in `kerosene-src`, next to this repository's folder. Set the `KEROSENE` variable to use another place.

The mods were built against a newer Kerosene than any published one, so the public Kerosene may not build them. The downloads on the Releases page are ready to use.

## Credits and licence

Both mods use Kerosene's code under the MIT License, © ACDevkit and the Kerosene contributors (see `LICENSE-Kerosene` in each folder). The phone apps run on VISE and phone-kit.

The photos in ViceLiving.zip are screenshots taken in the game by the mod's own photo studio.

This is a fan project, not made by or connected with Rockstar Games.
