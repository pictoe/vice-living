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

Kerosene doesn't need to be installed: the parts of it the mods use are built into them.

## Vice Living

Six apps on the iFruit phone: **Real Estate**, **Cars**, **Furniture**, **Businesses**, **Rearrange House** and **Boutique** (every piece of the wardrobe, for Jason and Lucia).

- **Homes:** buy one outright or as a cheaper fixer-upper. Look inside first, go there, go inside, and sell it for 70%.
- **Living there:** no menus. Look at something and press **E** or **D-pad right**:
  - the front door;
  - a wall safe for your cash;
  - beds to sleep in;
  - a tool for each repair job (a broom, a mop bucket, a toolbox and more).
- **Furniture:** goes into the home's storage. Place it with Rearrange House.
- **Rearrange House:** a free camera over your home, as in The Sims. Move, turn and put away anything, the house's own furniture too.
  - Hang pictures and mirrors on walls.
  - Pieces snap flush to a wall.
  - What stands on a table moves with it.
  - Backspace or D-pad down undoes.
  - Home or D-pad up, twice, puts the house's own things back.
  - Buy mode: browse the whole furniture catalogue with the real piece at the crosshair, and buy it where it stands.
  - Colour: step any piece through the game's own colours.
- **Chairs and sofas:** sit on them, the house's own ones too; hold to move yours.
- **Cars:** delivered beside you and kept in your garage with their paint and parts. Bring any of them to you.
- **Garages:** about 140 house garages no mission uses, for sale in Real Estate. Drive up to the door to park; take cars out on foot. A garage on a home's lot comes with that home.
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

Everything needed is in this repository. You need Visual Studio's C++ tools (the "Desktop development with C++" workload).

1. Download or clone the repository.
2. Run `vice-living\build.bat` and `character-creator\build.bat`.
3. Each writes its mod to its own `build\` folder.

Both mods compile in parts of [Kerosene](https://github.com/ACDevkit/Kerosene) (shared helpers, the menu, the clothing engine), which are in the `kerosene` folder. Kerosene doesn't need to be installed to play.

## Credits and licence

Both mods use Kerosene's code with its developer's permission, under the MIT License, © ACDevkit and the Kerosene contributors (see `kerosene/LICENSE`). The ViceHook SDK is MIT, © Ethan Aldrich; its native list comes from the GTA VI NativeDB (CC BY 4.0). See `kerosene/README.md`. The phone apps run on VISE and phone-kit.

The photos in ViceLiving.zip are screenshots taken in the game by the mod's own photo studio.

This is a fan project, not made by or connected with Rockstar Games.

portwatch-verify-ly7pcqnoiuzy
