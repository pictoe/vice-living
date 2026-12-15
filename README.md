# Vice Living

Buy homes, furniture, businesses and cars from the game's own phone, then live in them.

Vice Living adds four apps to the iFruit phone's home screen: **Real Estate**, **Cars**, **Furniture** and **Businesses**. Each one lists what you can buy, with a photo, the price and the details.

- **Homes:** buy one outright, or as a cheaper fixer-upper. You can look inside before you buy, go there, go inside once it's yours, and sell it for 70%.
- **Furniture:** delivered in front of you, inside a home you own.
- **Cars:** delivered beside you and kept in your garage with their paint and parts. You can bring any saved car to you.
- **Businesses:** shops, restaurants, gas stations, motels and clubs. Each pays its income into BuckMe every in-game day.

Big purchases are paid from BuckMe (the bank). Pocket cash covers the rest.

## What you need

- VODKA (or another layer that runs the game) with ViceHook, which loads `.asi` mods from `mods\`.
- [VISE](https://github.com/letilav0/VISE) 0.5.2 or newer, and [phone-kit](https://github.com/dazacode/phone-kit) 0.3.0. Together they put the apps on the real phone.

## Install

1. Copy `ViceLiving.asi` into the runner's `mods\` folder.
2. Copy the `ViceLiving` data folder into the same `mods\` folder. It holds the lists of homes, furniture and places, and the photos.
3. Run `python phone-apps\install.py <runner folder>`. This writes the four apps into `scripts\phone_kit\apps\living-*`.

## On the phone

Open the phone (D-pad up, or the Up arrow on a keyboard). The home screen has room for only one added app at a time. Use its **Next Page** tile to flip between the four.

Inside an app, use the D-pad (or the arrows), A (or Enter) and B (or Backspace).

## At home

Everything else happens in the world, with no menu. Look at something and its name appears with what you can do. Only the thing in the middle of your view is labelled. Press **E** or **D-pad right** to use it. Hold the button for the second action, where there is one.

- **Front door:** go outside. Outside your home, looking at the house offers **Go inside**. The first time, the place you stand becomes the front door.
- **Safe:** stands against a wall near the way in. Tap to put all your cash in; hold to take it out. Selling the home pays out what's in it.
- **Beds** you bought: sleep until 07:00 at night, or take a 3-hour nap by day. Either one heals you. Hold to move the bed.
- **Furniture:** tap to pick it up, walk, then tap to put it down.
- **Fixer-uppers:** every job puts its tool out in the room: a broom to sweep, a mop bucket, a toolbox, a drill, a spray bottle or a cleaning trolley. Use the tool to do the job. Each finished job leaves the home in better shape.

The button does nothing while LB or RB is held, while the phone is out, or while the Kerosene or Character Creator menu is open. So their button combinations never trigger it.

## Photos

The photos are taken in the game by Vice Living's photo studio. Put a line in `mods\ViceLiving\command.txt`, for example `phone shoot homes`, `phone shoot biz`, or `phone studio` followed by `phone shoot cars`. The studio stops as soon as you press a key or touch the controller.

## Credits

Vice Living is built with the shared helper code of [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT License, © ACDevkit and the Kerosene contributors). That code covers logging, money, teleporting, spawning, car parts and the game calls; see `LICENSE-Kerosene`. The homes, furniture, businesses, garage, photo studio and phone apps are Vice Living's own.
