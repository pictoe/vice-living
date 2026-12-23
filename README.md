# Vice Living

**Live in Vice City.** Buy homes, furniture, garages, businesses, cars, boats, aircraft, clothes and pets from the game's own phone, then live in them: rearrange your home Sims-style, park in your own garage, lock up your own shop.

A mod for GTA VI on PC. Optional extra in the same release: the **Character Creator** (new faces, skin, eyes and body parts for Jason and Lucia).

**[⬇ Download the latest release](../../releases/latest)** · [Quick start](#quick-start) · [What you need](#what-you-need) · [How to play](#how-to-play) · [Troubleshooting](#troubleshooting) · [Changelog](CHANGELOG.md) · [Full manual](vice-living/README.md)

<p align="center">
  <img src="docs/img/realestate.jpg" width="19%" alt="Real Estate app on the in-game phone">
  <img src="docs/img/garages.jpg" width="19%" alt="Garages for sale">
  <img src="docs/img/cars.jpg" width="19%" alt="Cars app">
  <img src="docs/img/furniture.jpg" width="19%" alt="Furniture app">
  <img src="docs/img/boutique.jpg" width="19%" alt="Boutique app">
</p>

## Quick start

1. Close the game.
2. Download **ViceLiving.zip** from the [latest release](../../releases/latest) and unzip it anywhere.
3. Double-click **Install.cmd** and give it your runner's folder: the one with `vodka.exe` (or your runner) and a `mods` folder in it. You can also drag that folder onto `Install.cmd`.
4. Start the game, open the phone (**D-pad up** or the **Up arrow**) and find the seven Vice Living apps. With VISE 0.9.5 or newer, **Real Estate** is on the first page and the other six are on the second: press **Down** past the last row. With VISE 0.6 to 0.8 they're behind VISE's **Next Page** tile.

That's it. The installer works out where everything goes, checks every file, and keeps your homes, cars and furniture when you update. It never touches the game's own files.

<details><summary><b>Rather drag and drop?</b></summary>

The zip is laid out like your runner's folder. Copy its `mods`, `plugins` and `scripts` folders into the runner's folder (where `vodka.exe` is) and say yes to merging.

| Your setup | Where `ViceLiving.asi` and the `ViceLiving` folder go |
|---|---|
| `ViceHook.dll` is in your `mods` folder | `mods\` (as in the zip) |
| No `ViceHook.dll` in `mods` (VISE's own ViceHook bridge, VISE 0.8 and newer) | `plugins\`: move them there from `mods\` |

Copied only `mods`? That works too: on the first start Vice Living puts its two small helper files in place itself and asks you to restart the game once.
</details>

## What you need

| | Needed for | Tested with |
|---|---|---|
| **A runner** that loads `.asi` mods, such as [VODKA](https://github.com/skuza-oss/vodka) | everything | VODKA 0.7.7 |
| **ViceHook** in `mods\`, *or* VISE's own ViceHook bridge | loading Vice Living | ViceHook 0.3.2 (Kerosene's), 0.14.2 and 0.29.2; the bridge in VISE 0.8, 0.9.5 and 0.9.8 |
| **[VISE](https://github.com/letilav0/VISE)** 0.6 or newer | the phone apps | VISE 0.6.0, 0.8.0, 0.9.5 and 0.9.8 |
| **Microsoft Edge WebView2** | drawing the apps | built into Windows 10 and 11 |

You **don't** need phone-kit or Kerosene: everything Vice Living uses from them is built in. If you have them installed for other mods, leave them; they run side by side.

## How to play

**The phone is the shop.** Open it (**D-pad up** / **Up arrow**). In an app: **D-pad** / **arrow keys** to move, **A** / **Enter** to choose, **B** / **R** to go back.

| App | What you can do |
|---|---|
| **Real Estate** | Buy homes outright or as cheaper fixer-uppers, look inside first, pay at once or with a loan, rent them out, sell them again, throw a party. Also about 140 garages. |
| **Cars** | Buy any car, bike, boat, helicopter or plane, delivered near you. Bring your vehicles to you, go to them, sell them, claim insurance, and open the **Mod Shop**. Set your own prices in `my-prices.txt`. |
| **Furniture** | Over 1,800 pieces, delivered to your home's storage. |
| **Rearrange House** | A free camera over your home, as in The Sims: buy, move, turn, recolour or store anything, the house's own furniture too. Tidy away the mess a home comes with. |
| **Businesses** | Shops, bars, clubs, motels and more that pay you every in-game day. Upgrade them, do restock runs, set their prices, hire a manager, and watch their star rating. |
| **Boutique** | Every piece of clothing in the game (about 4,800), with a photo of each worn. |
| **Pets** | 56 animals to keep at home or take with you; the big dogs fight on your side. |

**Money:** every in-game midnight your businesses, rent, bills and loans are added up. **Books and Loans** (in Real Estate and Businesses) shows the result, your loans and savings, prices by area, and a **Relaxed**, **Normal** or **Hard** economy. To change the numbers yourself, edit `economy.ini` and `my-prices.txt`. [How it works](vice-living/README.md#the-economy)

**Everything else happens in the world.** Look at something and a prompt shows what you can do. Press **E** (or **D-pad right**) to use it, and hold it for the second action. Prompts show your controller's buttons when you play on a pad.

- **Your home:** the doors unlock for you (no kicking them in, no police), plus a safe, beds, chairs, wardrobes for your saved outfits, and repair jobs on fixer-uppers. Choose one to wake up in when the game starts and after you die.
- **Life at home:** a drink or a snack from the fridge, a meal at the cooker, a shower or a bath, a workout on the gym equipment, a look in the mirror. They fill up four needs (food, sleep, hygiene, fun). Nothing bad happens when one runs low, and one button in Real Estate turns needs off.
- **House parties:** invite up to five guests to a home you own, from its page in Real Estate.
- **Your garage:** its real door opens as you drive up. Drive in and press E to park; on foot, E takes a car out.
- **Your businesses:** staff-only doors open for you, and E at any door locks the place up or opens it again. Hold E there to work a **delivery shift**: take orders to customers' houses for pay and tips.
- **On the map:** what you own has its own icon and name. With VISE 0.9.8 the map key also has a **Vice Living** section.

The [full manual](vice-living/README.md) has every key, every feature and how each one works.

## Updating

Run the new **Install.cmd** the same way (or drag and drop over the old files). Your homes, furniture, cars, garages, businesses, pets and outfits are kept.

## Troubleshooting

About 40 seconds after the game starts, Vice Living checks its own setup and puts a message on screen if anything is missing.

| What happens | What to do |
|---|---|
| **No Vice Living apps on the phone** | With VISE 0.9.5 or newer, Real Estate is on the first page and the other six are on the second: press **Down** past the last row. With VISE 0.6 to 0.8, use the **Next Page** tile. Still none? Run `Install.cmd` again and check that VISE itself loads (a `vise.log` appears in the runner folder). |
| **A gamepad does nothing in the apps** | Update to v1.20 or newer, which reads PlayStation, Switch and Xbox pads itself. Still nothing? Open an issue with your pad's name, how it's connected, and `ViceHook.log` or `vise.log`. |
| **The apps open but can't buy anything ("ViceLiving.asi isn't running")** | `ViceLiving.asi` is in the wrong folder for your setup: see the table under [Quick start](#quick-start). Running `Install.cmd` again fixes it. |
| **An app stays dark** | WebView2 is missing, or an antivirus stopped `ViceLivingPhone.exe`. Pressing the app again restarts it. |
| **Nothing from Vice Living happens in game** | Look for a `Vice Living ready` line in `mods\ViceHook.log` (or in `vise.log` with VISE's bridge). If it isn't there, the mod isn't loaded: check the folder as above. |
| **Esc opens the pause menu in Rearrange House, or V opens the map** | Update to the latest release: older versions let those keys through to the game on VISE's own bridge. |

**Good to know:** your homes, businesses, loans and savings are kept in `ViceLiving\`, not in the game's save. Loading an older save brings back the money you had then, but doesn't undo what you bought. To go back to an earlier point, keep a copy of `ViceLiving\` next to your save.

**Found a bug?** [Open an issue](../../issues/new/choose) and include:
1. what you did, and what happened instead,
2. your versions: Vice Living, runner (e.g. VODKA 0.8.1), VISE, and whether `ViceHook.dll` is in `mods\`,
3. the end of `mods\ViceHook.log` (or `vise.log`), and `mods\ViceLiving\ViceLivingPhone.log` if the phone is involved.

## Character Creator (optional)

Pick a face, skin tone, eyes, lashes, teeth and body parts from any adult character in the game, for Jason or Lucia. The look stays through cutscenes, respawns and loads, and you can save looks. **End** opens the menu (on a pad, **RB + D-pad right**).

It's a separate download, **CharacterCreator.zip**, in the same release, and it now has its own repository too: [pictoe/character-creator](https://github.com/pictoe/character-creator). Vice Living doesn't need it. To install it, copy what's in the zip's `mods` folder into your runner's `mods\` folder. More: [its README](https://github.com/pictoe/character-creator#readme).

## Downloads in each release

| Zip | What it is |
|---|---|
| **ViceLiving.zip** | The mod, its data, every photo the apps show, and `Install.cmd`. |
| **CharacterCreator.zip** | Optional: the Character Creator. Its code and its own releases are at [pictoe/character-creator](https://github.com/pictoe/character-creator). |
| **ViceLiving-ReVIve-loader.zip** | Only for [Project ReVIve](https://github.com/VictoryX-dev/Revive): the loader it needs. |

## Building from source

Everything needed is in this repository. You need Visual Studio's C++ tools (the "Desktop development with C++" workload).

1. Download or clone the repository.
2. Run `vice-living\build.bat`. (The Character Creator builds from [its own repository](https://github.com/pictoe/character-creator).)
3. It writes `ViceLiving.asi` to `vice-living\build\`.

## Credits and licence

Vice Living builds in parts of [Kerosene](https://github.com/ACDevkit/Kerosene) with its developer's permission (MIT License, © ACDevkit and the Kerosene contributors; see `kerosene/LICENSE`). Its phone is a fork of [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0 by dazacode (MIT or Apache-2.0). [Real Garages VI](https://portwatch-vi.xyz/mods/#real-garages-vi) (korpsicle, MIT) showed how to place a delivered boat and where its marina and airfield spots are. Taking money out the game's way uses the removal step that the [viper](https://github.com/viper-community/viper) project's bank-balance-editor found; the code is our own. The ViceHook SDK is MIT, © Ethan Aldrich; its native list comes from the GTA VI NativeDB (CC BY 4.0). The Leonida Account link uses VISE's SDK header (MIT). Full details: [vice-living/README.md#credits](vice-living/README.md#credits).

The photos in ViceLiving.zip are screenshots taken in the game by the mod's own photo studio.

This is a fan project, not made by or connected with Rockstar Games.

portwatch-verify-ly7pcqnoiuzy
