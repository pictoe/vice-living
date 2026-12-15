# Character Creator

Give Jason and Lucia a face, skin tone, eyes, lashes, teeth and body parts taken from any adult character in the game.

The look stays on through cutscenes, safe houses, respawns and loads. Garments can be worn in your own colours, and whole outfits are kept together.

## Keys

- **End** opens and closes the menu. On a controller, press **RB + D-pad right**.
- Both can be changed in `mods\CharacterCreator\settings.ini`, for example `menu_key=0x23` or `menu_pad=RB+Right`.
- Kerosene keeps F4 and RB + D-pad left, and Protagonist Swap keeps Home, so the three menus never open together.

## Install

1. Copy `CharacterCreator.asi` into the runner's `mods\` folder (ViceHook loads it).
2. Copy the `CharacterCreator` data folder into the same `mods\` folder.
   - `creator-catalog.tsv` lists every character's parts.
   - `creator.ini` holds your picks and saved looks.
   - `garments.ini` and `whole-outfit.ini` hold your clothes in your own colours.

## With Kerosene

Kerosene's **Body Shape** (face shape, body, height) and **Hair & Body** (hair, hair colour, brows, beard, makeup) are Kerosene's own pages and stay there.

When both mods are loaded, Kerosene's Wardrobe tells the Character Creator before it changes clothes, so the creator doesn't put an outfit back over your change.

Saved looks in this mod keep the creator's parts, not the body shape.

## Credits

The Character Creator is built with [Kerosene](https://github.com/ACDevkit/Kerosene)'s shared helpers, its menu and its clothing engine (MIT License, © ACDevkit and the Kerosene contributors; see `LICENSE-Kerosene`). The creator, its parts catalogue research and the garments are the Character Creator's own.
