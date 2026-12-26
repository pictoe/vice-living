# Vice Living

**Live in Vice City.** Buy homes, furniture, garages, businesses, cars, boats, aircraft, clothes and pets from the game's own phone, then live in them: rearrange your home Sims-style, have Jason or Lucia move in, park in your own garage, lock up your own shop.

A mod for GTA VI on PC. Optional extra in the same release: the **Character Creator** (new faces, skin, eyes and body parts for Jason and Lucia).

| Homes | Motel rooms | Garages | Businesses | Vehicles | Furniture | Clothes | Pets |
|---|---|---|---|---|---|---|---|
| 125 | 8 | 140 | 613 | 361 | 3,970 | 7,900+ | 56 |

**[⬇ Download the latest release](../../releases/latest)** · [Quick start](#quick-start) · [What you need](#what-you-need) · [How to play](#how-to-play) · [Troubleshooting](#troubleshooting) · [Changelog](CHANGELOG.md) · [Full manual](vice-living/README.md)

<p align="center">
  <img src="docs/img/realestate.jpg" width="19%" alt="Real Estate app on the in-game phone">
  <img src="docs/img/cars.jpg" width="19%" alt="Cars app">
  <img src="docs/img/furniture.jpg" width="19%" alt="Furniture app">
  <img src="docs/img/outfits.jpg" width="19%" alt="Whole outfits in the Boutique app">
  <img src="docs/img/pets.jpg" width="19%" alt="A dog in the Pets app, with a choice of coats">
</p>
<p align="center">
  <img src="docs/img/together.jpg" width="49%" alt="Jason comes home; Lucia is on the sofa with her phone">
  <img src="docs/img/motel.jpg" width="49%" alt="Jason walks into his motel room">
  <img src="docs/img/fitting-room.gif" width="49%" alt="Trying on hoodies in the fitting room">
  <img src="docs/img/shop.jpg" width="49%" alt="A jukebox from the furniture shop, seen in the room before buying">
</p>

## Quick start

1. Close the game.
2. Download **ViceLiving.zip** from the [latest release](../../releases/latest), right-click it and choose **Extract All**.
3. Double-click **Install.cmd** in the extracted folder. It looks for your game folder, or you drag the folder onto it.
4. Start the game and open the phone (**D-pad up** or the **Up arrow**). The apps are on its last home page: press **Down** past the last row.

The installer checks every file, backs up what you own first, and ends with a plain list if something is missing that would keep the mod from running. It never touches the game's own files. To take the mod out, use **Uninstall.cmd**: what you own stays.

Rather copy the files yourself? See [By hand](vice-living/README.md#by-hand) in the manual.

## What you need

| | Tested |
|---|---|
| **A runner** that loads `.asi` mods, such as VODKA | VODKA 0.7.7 and 0.8.1; homes, apps and menus also on larp-more-better 0.8.1 |
| **[VISE](https://github.com/letilav0/VISE)** 0.6 or newer, for the phone apps | 0.6.0, 0.8.0, 0.9.5, 0.9.8, 0.9.9, 0.9.10 and 1.0.1 |
| **ViceHook** in `mods\`, only with VISE 0.6 or 0.7 (newer ones bring their own) | 0.3.2 (Kerosene's), 0.14.2 and 0.29.2 |
| **Microsoft Edge WebView2**, which draws the apps | built into Windows 10 and 11 |

- **Don't mix VODKA versions in one folder.** Unpack a new one into a new, empty folder, then run Install.cmd on it: it offers to bring your things along.
- **On larp-more-better, stay on 0.8.1 for now.** Players report that VISE 1.0.1 can't show any mod's phone apps on its 0.9 yet.
- **Skip VISE 0.9.0.** Other mods have trouble with it.
- **One ViceHook is enough.** With VISE 0.9.0 to 0.9.8, a second one in `mods\` can crash the game at the start.

You don't need phone-kit or Kerosene: what Vice Living uses from them is built in. If you have them for other mods, leave them.

## How to play

**The phone is the shop.** In an app: **D-pad** / **arrow keys** to move, **A** / **Enter** / **Space** to choose, **B** / **R** / **Ctrl** to go back.

| App | What you can do |
|---|---|
| **Real Estate** | Buy homes outright or as cheaper fixer-uppers, look inside first, pay at once or with a loan, rent them out, sell them again. Go home with one press, have Jason or Lucia move in, throw a party. Also 140 garages and eight motel rooms. |
| **Cars** | Buy any car, bike, boat, helicopter or plane, delivered near you. Bring your vehicles to you, go to them, sell them, claim insurance. Change them in the **Mod Shop** and the **Workshop**. |
| **Furniture** | Nearly 4,000 pieces in 19 departments. **See It in the Room** sets one down in front of you before you pay. |
| **Rearrange House** | A free camera over your home, as in The Sims: buy, move, turn, recolor or store anything, the house's own furniture too. Tidy away the mess a home comes with. |
| **Businesses** | Shops, bars, clubs, motels and more that pay you every in-game day. Upgrade them, do restock runs, set their prices, hire a manager, and watch their star rating. |
| **Boutique** | Every piece of clothing the stores sell, about 2,800 more that the people of Leonida wear and no store has (**Street Style**), and **Originals** made for the mod. **Salon & Tattoos** has over 1,300 hairstyles, colors, nails and tattoos. **Outfits** has 101 complete looks, and **Get the Look** finds what the people around you wear. **Try It On** before you buy, or [make your own](vice-living/MAKE-YOUR-OWN-CLOTHES.md). |
| **Pets** | 56 animals, many with a choice of coats, to keep at home or take with you. The big dogs fight on your side. |

**Money:** every in-game midnight your businesses, rent, bills and loans are added up. **Books and Loans** (in Real Estate and Businesses) shows the result, your loans and savings, prices by area, what homes cost, and a **Relaxed**, **Normal** or **Hard** economy. **Fresh Start** plays it from $500 up and gives your money back when you end it. [How it works](vice-living/README.md#the-economy)

**Everything else happens in the world.** Look at something and a prompt shows what you can do. Press **E** (or **D-pad right**) to use it, and hold it for the second action. Prompts show your controller's buttons when you play on a pad.

- **Your home:** the doors unlock for you (no kicking them in, no police), plus a safe, beds, chairs, wardrobes for your saved outfits, and repair jobs on fixer-uppers. Choose one to wake up in when the game starts and after you die.
- **Life at home:** a drink or a snack from the fridge, a meal at the stove, a shower or a bath, a workout, a look in the mirror. They fill up four needs (food, sleep, hygiene, fun). Nothing bad happens when one runs low, and one button in Real Estate turns needs off.
- **Living together:** the one you aren't playing sleeps, makes a drink and watches TV on the sofa in the home you share, and comes along when you ask.
- **A motel room:** press **E** at its door for a night, hold it for a week.
- **In the clothes stores:** look at the till and press **E** to browse the racks: the fitting room opens with what that store sells.
- **Your garage and your gates:** they open as you drive up. Drive in and press E to park; on foot, E takes a car out.
- **Your businesses:** staff-only doors open for you, and E at any door locks the place up or opens it again. Hold E there to work a **delivery shift**: take orders to customers' houses for pay and tips.
- **On the map:** what you own has its own icon and name. With VISE 0.9.8 or newer the map key also has a **Vice Living** section.

The [full manual](vice-living/README.md) has every key, every feature and how each one works.

## Updating

Run the new **Install.cmd** the same way. Your homes, furniture, cars, garages, businesses, pets and outfits are kept, with a backup in `Documents\Vice Living\backup`.

## Troubleshooting

About 40 seconds after the game starts, Vice Living checks its own setup and puts a message on screen if anything is missing. Running **Install.cmd** again fixes most of it.

| What you see | What to do |
|---|---|
| **The game doesn't start, or closes at the start** | Start it once without mods, to see whether the runner itself works. Then look at the notes under [What you need](#what-you-need). |
| **No apps on the phone** | Press **Down** past the last row of the home screen. With VISE 0.6 to 0.8, use the **Next Page** tile. Not there either: run Install.cmd again, it says what's missing. |
| **"ViceLiving.asi isn't running"** | The mod is in the folder nothing loads. Restart the game once: it moves itself to the right one. |
| **An app stays dark** | WebView2 is missing, or an antivirus stopped `ViceLivingPhone.exe`. Allow it there, then press the app again. |
| **A gamepad does nothing in the apps** | Update to v1.20 or newer, which reads PlayStation, Switch and Xbox pads itself. Still nothing? Open an issue with your pad's name and how it's connected. |
| **My homes or cars are gone** | The last days are in `Documents\Vice Living\backup`. Copy a day's files into the `ViceLiving` folder with the game closed. |

[More of these](vice-living/README.md#if-something-doesnt-work) are in the manual.

**Good to know:** what you own is kept in the `ViceLiving` folder, not in the game's save. Loading an older save brings back the money you had then, but doesn't undo what you bought.

**Found a bug?** [Open an issue](../../issues/new/choose), say what you did and what happened instead, and attach `install-report.txt` from the `ViceLiving` folder. It names your runner, VISE and what's installed, and nothing about you. The end of `vise.log` or `mods\ViceHook.log` helps too.

## Character Creator (optional)

Pick a face, skin tone, eyes, lashes, teeth and body parts from any adult character in the game, for Jason or Lucia. The look stays through cutscenes, respawns and loads, and you can save looks. **End** opens the menu (on a pad, **RB + D-pad right**).

It's a separate download, **CharacterCreator.zip**, in the same release, and has its own repository: [pictoe/character-creator](https://github.com/pictoe/character-creator). Vice Living doesn't need it. How to install it is in [its README](https://github.com/pictoe/character-creator#readme).

## Downloads in each release

| File | What it is |
|---|---|
| **ViceLiving.zip** | The mod, its data, every photo the apps show, `Install.cmd` and `Uninstall.cmd`. |
| **CharacterCreator.zip** | Optional: the Character Creator. |
| **ViceLiving-ReVIve-loader.zip** | Only for [Project ReVIve](https://github.com/VictoryX-dev/Revive): the loader it needs. |
| **SHA256SUMS.txt** | The checksums of the files above, to check a download with `Get-FileHash ViceLiving.zip`. |

## Building from source

Everything needed is in this repository. You need Visual Studio's C++ tools (the "Desktop development with C++" workload).

1. Download or clone the repository.
2. Run `vice-living\build.bat`. (The Character Creator builds from [its own repository](https://github.com/pictoe/character-creator).)
3. It writes `ViceLiving.asi` and its two helpers to `vice-living\build\`.

## Credits and license

Vice Living builds in parts of [Kerosene](https://github.com/ACDevkit/Kerosene) with its developer's permission (MIT License, © ACDevkit and the Kerosene contributors; see `kerosene/LICENSE`). Its phone is a fork of [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0 by dazacode (MIT or Apache-2.0). [Real Garages VI](https://portwatch-vi.xyz/mods/#real-garages-vi) (korpsicle, MIT) showed how to place a delivered boat and where its marina and airfield spots are. Taking money out the game's way uses the removal step that the [viper](https://github.com/viper-community/viper) project's bank-balance-editor found; the code is our own. The ViceHook SDK is MIT, © Ethan Aldrich; its native list comes from the GTA VI NativeDB (CC BY 4.0). The Leonida Account link uses VISE's SDK header (MIT). Full details: [vice-living/README.md#credits](vice-living/README.md#credits).

The photos in ViceLiving.zip are screenshots taken in the game by the mod's own photo studio.

This is a fan project, not made by or connected with Rockstar Games.

portwatch-verify-ly7pcqnoiuzy
