# Vice Living

Buy homes, furniture, businesses, cars, clothes and pets from the game's own phone, then live in them.

Vice Living adds seven apps to the iFruit phone's home screen: **Real Estate**, **Cars**, **Furniture**, **Businesses**, **Rearrange House**, **Boutique** and **Pets**. Each one lists what you can buy, with the price and the details.

- **Homes:** buy one outright, or as a cheaper fixer-upper. You can look inside before you buy, go there, go inside once it's yours, and sell it for 70%. A trip from the phone starts when you put the phone away.
- **Furniture:** bought inside a home you own. It goes into that home's storage until you place it with Rearrange House.
- **Cars:** delivered beside you (or to the road outside when you're indoors) and kept with their paint and parts. Each one left out in the world has a car marker on the map ("Parked Vehicle"). Bring any saved car to you, or sell it: 60% of what you paid, 10% of its price for one taken off the street.
- **Garages:** about 140 house garages across the map that no mission uses, for sale under Real Estate > Garages. A garage on a home's lot comes with that home.
- **Businesses:** shops, restaurants, gas stations, motels and clubs. Each pays its income into BuckMe every in-game day. Upgrade one three times, for 20% more income each time, or do a restock run for 50% more over the next three days (see below).
- **Clothes (Boutique):** every piece of the game's wardrobe, about 4,800 of them, the ones no store sells too. That covers T-shirts, shirts, hoodies, jackets, pants, dresses, swimwear, shoes, hats, glasses, masks, watches, jewellery and more. Jason's and Lucia's are listed apart, each piece with a photo of it worn. A piece you buy goes straight into the wardrobe of the lead you're playing, and you put it on at a wardrobe at home (it's offered first there) or in any clothes store's changing room. Another lead's pieces can be browsed but are bought as that lead.
- **Pets:** 56 animals: 31 dogs, a cat, parrots, rabbits, iguanas, tortoises and a box turtle, and farm animals (chickens, ducks, turkeys, a goat, a sheep, a pig, a cow and a bull). Each has a photo. See [Pets](#pets).

Big purchases are paid from BuckMe (the bank). Pocket cash covers the rest. Either way the money is taken through the game's own spending, as in a store. With [Leonida Account](#leonida-account) installed, its bank account covers what those two can't.

## More to do with what you own

- **Restock runs:** on one of your businesses in the Businesses app, press **Restock run**. A pink van on the map marks a supplier 0.4 to 2 km away. Go there, then bring the supplies back to the business within 20 minutes. It then makes 50% more for the next three paydays. **Cancel the run** stops it.
- **Upgrades:** up to three levels per business, each one adding 20% to its income. Each level costs a quarter of the price, times the level. A sale gives back 70% of what you paid for it, upgrades included.
- **Renting out a home:** in Real Estate, **Rent it out** finds tenants for one of your homes. They pay about 1/150 of its price every in-game day at midnight, with your businesses' income. While they live there, you can't go in. **Stop renting it out** sends them away. Homes a story mission uses can't be rented, and a fixer-upper needs its repairs done first.

## What you need

- VODKA (or another layer that runs the game) with ViceHook, which loads `.asi` mods from `mods\`.
- [VISE](https://github.com/letilav0/VISE) 0.5.2 or newer, and [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0. Together they put the apps on the real phone.

## Install

Close the game, then drag the runner folder (the one holding `mods\`) onto **Install.cmd**, or double-click it and type the folder. It copies `ViceLiving.asi` and the `ViceLiving` data folder into `mods\`, checks every file, and writes the seven apps into `scripts\phone_kit\apps\living-*`. With VISE, it also puts `ViceLivingLink.asi` into `plugins\` for the [Leonida Account](#leonida-account) link. It also changes phone-kit 0.3.0 in two places: three lines in its runtime fix the phone freezing after switching apps and make R on a keyboard work as the apps' Back, as B does on a pad; a fourth also sends the arrow keys and Enter through VISE, and a few lines in its app script count a key that arrives both ways once (#6); a fifth keeps VISE 0.9.5's own pad copy of the arrows, Enter and R from counting a second time. The old files are kept beside them (`-NoPhoneKitFix` skips this).

By hand: copy `ViceLiving.asi` and the `ViceLiving` folder into `mods\`, then run `python phone-apps\install.py <runner folder>`.

### Project ReVIve

Vice Living also runs on [Project ReVIve](https://github.com/VictoryX-dev/Revive), with ViceHook loaded by `ViceHookBoot.dll` from a folder of its own. See [revive/README.md](revive/README.md).

## On the phone

Open the phone (D-pad up, or the Up arrow on a keyboard). With VISE 0.9.5 or newer, the apps are on the home screen's next page: press Down past the last row. With an older VISE, the home screen has room for only one added app at a time: use its **Next Page** tile to flip between the seven.

Inside an app, use the D-pad (or the arrows), A (or Enter) and B (or R on a keyboard, the key the phone itself uses for Back). B or R on an app's first page goes back to the home screen.

## At home

Everything else happens in the world, with no menu. Look at something and its name appears with what you can do. Only the thing in the middle of your view is labelled. Press **E** or **D-pad right** to use it. Hold the button for the second action, where there is one.

- **Front door:** go outside. Outside your home, looking at the house offers **Go inside**. The first time, the place you stand becomes the front door.
- **Safe:** stands against a wall near the way in. Tap to put all your cash in; hold to take it out. Selling the home pays out what's in it.
- **Beds**, yours and the house's own (look at one): sleep until 07:00 at night, or take a 3-hour nap by day. Either one heals you, and you get up beside the bed. Hold to move a bed you bought.
- **Wardrobes and chests of drawers** (ones you bought, and the house's own): change clothes. Tap to put on your next saved outfit; hold to save what you're wearing as an outfit. A piece you bought in the Boutique and haven't worn yet is offered first. Jason and Lucia have 8 outfits each; when all 8 are used, saving goes over the one worn last. An outfit is clothes, shoes and accessories only: hair, face and makeup stay as they are, so the Character Creator's look is kept. Move a wardrobe of yours in Rearrange House. Outfits are kept in `ViceLiving\wardrobe.ini`.
- **Chairs and sofas:** tap to sit down, tap again to stand up. Hold to pick it up and move it instead. The house's own chairs, sofas and stools work too: look at one within a couple of metres and tap.
- **Furniture:** everything else: tap to pick it up, walk, then tap to put it down. It goes see-through while it cuts into a wall or other furniture. Putting it down slides it up to a metre clear; if there's no room, it says so and you keep carrying it.
  - Anything of yours standing on it (a lamp on a table) is carried with it and put down with it.
  - It can't block where you come in, the safe or a fixer-upper's tools: "Not here" says which.
  - A painting or frame put down facing a wall hangs on the wall at eye height, slid along it to where it fits. It needs a flat solid wall: not glass, a doorway, a pillar or another frame. Hold the button at a hung piece to turn it round.
- **Fixer-uppers:** every job puts its tool out in the room: a broom to sweep, a mop bucket, a toolbox, a drill, a spray bottle or a cleaning trolley. Use the tool to do the job. Each finished job leaves the home in better shape.

The button does nothing while LB or RB is held, while the phone is out, or while the Kerosene or Character Creator menu is open. So their button combinations never trigger it.

## Pets

Buy a pet in the **Pets** app and give it a name, on the D-pad or controller with the letter grid, with the keyboard in the text box, or from a list. Pets belong to Jason and Lucia both, as homes do. Rename one at any time from its page under **My Pets**.

- **At home:** a pet lives in one of your homes (the one you're in when you buy it, else your first). It's there walking about when you go in.
- **With you:** up to three pets follow you. In a car they ride along with you and get out beside you. One left behind, or stuck on a roof or behind a fence, is brought back to you.
- **At a pet:** E / D-pad right pets it (a dog barks back). Hold to send it home, or to take it with you. The app does the same from anywhere: **Bring to me**, **Send home**, **Live here** (the home you're in), **Rename** and **Give away**.
- **Fights:** the bigger dogs and the bull join in when someone fights you, on your side. Pets can't be hurt and never run off. Someone with a gun doesn't turn it on a pet; only fists and melee are aimed at one, and it shrugs those off.

Pets are kept in `ViceLiving\pets.ini`. Not yet: tricks such as sit and stay (this game's dogs have no sit animation a script can start that was found so far).

## Garages

Buy a garage in **Real Estate > Garages**. They're listed by area, cheapest first, with how many cars fit (1 to 4). A garage built onto a home, or on its lot, isn't sold on its own: it comes with the home, and the home's page says so.

- **Park:** drive up to the garage door and press **E** or **D-pad right**. The car goes inside with its paint and parts, and you're left standing at the door.
- **Take out:** on foot at the door, press **E** or **D-pad right**. With more than one car inside, hold the button to pick the next one. The car comes out on the driveway with you in it.
- **Sell:** from the garage's page, for 70% of what you paid. Take the cars out first. A home's garage goes when you sell the home, and any cars in it go back to your car list, where **Bring It Here** fetches them.

Owned garages have a car marker on the map.

## Insurance

A car of yours that's blown up, or sunk if it isn't a boat, is wrecked. It stays where it is and doesn't come back by itself, and **Bring It Here** and parking turn it away. In **Cars > My Garage** it shows as **Wrecked**: **Claim Insurance** costs 5% of what the car cost (its list price for a car you took off the street), at least $500, and delivers it beside you, repaired, with its paint and parts.

Indoors, a car you buy, bring or claim goes to the nearest road outside, facing the way it runs, never into the room.

## Rearrange House

A free camera over the home you're in, as in The Sims. Open the app and choose **Start Rearranging**. The phone goes back to its home screen; put it away (B, or R on a keyboard) and the camera starts.

| | Pad | Keyboard and mouse |
|---|---|---|
| Fly | left stick | WASD |
| Up / down | RT / LT | Space / Q |
| Look | right stick | mouse |
| Faster | left stick pressed in (L3) | Shift |
| Pick up the thing under the crosshair, then put it down | A | Enter or left click |
| Turn what you hold (tap: 15°, hold: keeps turning) | LB / RB | Z / X |
| Put it in storage | X | Delete |
| Buy: open the catalogue, then d-pad to browse, A to buy | D-pad right | F, then arrows, Enter |
| Colour: the next colour of what you hold or point at | D-pad left | V |
| Copy: buy another of what you point at | R3 (right stick pressed in) | G |
| Storage: choose, then A / Enter to place | Y, then d-pad | Tab, then arrows |
| Put back what you hold, close storage, or finish | B | Esc or right click |

- **Buy:** D-pad right (F) opens the whole furniture catalogue here, as The Sims' buy mode, with a photo of each piece and your cash and BuckMe. The piece you choose appears at the crosshair, the real thing, and follows it as anything you hold (room check, snapping, turning). Left / Right change the piece, Up / Down the category, Y / Tab sorts (by name, cheapest first, dearest first), A / Enter pays and puts it there, then shows the same piece again to place another. B / Esc closes the catalogue; nothing is paid for what you didn't place.
- **Copy:** point at any piece, yours or the house's, and press R3 (G): Buy opens on that same piece, to place another.
- **Colour:** D-pad left (V) steps what you hold or point at through the game's own colours for that piece: often white, greys, black, creams and browns. It's saved with the piece. On one of the house's own things, a copy in its place becomes yours, in the next colour.
- **The house's own furniture works too**, as long as the game made it a separate object; walls and built-in pieces can't be moved. A moved house item is hidden where it stood and a copy goes where you put it. Hidden items are found and hidden again whenever the game reloads the house.
- **Only where it fits:** what you hold goes where it has room, indoors in this home. It slides up to 60 cm clear of walls, glass and other furniture. Where it can't fit, it stays where it last fit and the line at the bottom says "No room there". Rugs can go anywhere. It also keeps clear of where you come in, the safe and a fixer-upper's tools.
- **Hanging things:** point a painting or frame at a wall and it hangs flat on it, slid up to 30 cm along it to where it fits. Glass, doorways, pillars, cupboards and other frames are refused, and the line at the bottom says why. Z X / LB RB turn it round.
- **Neat against walls:** a piece held within 25 cm of a wall, and nearly square to it, turns square and sits flush against it. Hold Ctrl to place it freely.
- **Undo:** Backspace or D-pad down steps back through what you placed or put in storage, up to 20 steps, until you close Rearrange.
- **The house's things back:** Home or D-pad up, pressed twice, puts everything of the house's own that you moved or stored back where the house had it. Your own furniture stays; anything of yours that stood on a moved house table is set down on the floor.
- **Big pieces stay on the floor:** sofas, beds, wardrobes and other big pieces go on the floor under the crosshair, never on a table.
- **What's on top comes too:** picking up a table or dresser picks up what stands on it, yours or the house's own (a lamp, a vase). Put it back or store it, and they go with it.
- **Storage** holds what you bought and haven't placed yet, plus what you put away. It's shared by all your homes: your own pieces stored in another home are listed too ("In ..."), and placing one moves it here. Pressing X / Delete twice on an item in storage sells your own pieces for half price, or throws away the house's.
- Selling the home brings all of the house's own furniture back. Your own furniture sells with it, for half of what it cost: the phone's Sell button shows the total.

## Leonida Account

[Leonida Account](https://github.com/wnonymoux-rgb/leonida-account) by wnonymoux-rgb is a bank mod for VISE 0.8.0 and newer. It adds an account at the game's bank tellers, kept in your story save. Vice Living works with it when it's installed:

- When neither pocket cash nor BuckMe can pay for something on its own, whichever holds more pays what it can, and your account pays the rest. BuckMe always keeps $1 then, as Leonida Account keeps it.
- Income that BuckMe can't take (the game's account limit grows with the story) goes into your account instead of waiting. With `income=bank` in `mods\ViceLiving\bank.ini`, all of it goes there.
- The apps show your account balance beside BuckMe.

The two mods talk over VISE's event bus. `plugins\ViceLivingLink.asi` is a small VISE plugin that carries the messages. The installer also adds a short block to Leonida Account's script that answers them (`link\leonida_account_link.luau`), and keeps the old file beside it. `-NoBankLink` skips both. Without Leonida Account, nothing changes.

## Photos

The photos are taken in the game by Vice Living's photo studio. Put a line in `mods\ViceLiving\command.txt`, for example `phone shoot homes`, `phone shoot biz`, `phone shoot clothes` (the Boutique's, on a stand-in of Jason's or Lucia's model), `phone shoot pets`, or `phone studio` followed by `phone shoot cars`. The studio stops as soon as you press a key or touch the controller.

## Credits

Vice Living is built with the shared helper code of [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT License, © ACDevkit and the Kerosene contributors). That code covers logging, money, teleporting, spawning, car parts and the game calls; see `LICENSE-Kerosene`. The homes, furniture, businesses, garage, photo studio and phone apps are Vice Living's own. The Leonida Account link uses VISE's SDK header (`link\vise.h`, MIT License, see `link\LICENSE-VISE`).
