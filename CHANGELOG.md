# Changelog

Each version's zips are on the [Releases](../../releases) page. Updating keeps your homes, furniture, cars and garages: they live in files the release doesn't have.

## v1.22: Street Style, Salon & Tattoos, real clothes stores and gates that open

### New: clothes, hair and tattoos

- **Get the Look.** Someone walks past in an outfit you like? Open the Boutique near them and press Get the Look: it lists the people around you and finds what they have on, or the nearest thing it sells. Try the whole look on, then buy all of it or only the pieces you want.
- **Outfits.** A new shelf in the Boutique with 101 whole outfits, put together from what people in Leonida really wear. Each is one picture and one price: try it all on, buy it in one go, or take just the shoes.
- **Street Style in the Boutique.** About 2,800 more pieces, over 600 designs: what the people of Leonida walk around in and no store sells. Try them on, buy them, put them on and take them off on the phone. They stay on when you load or switch.
- **Salon & Tattoos in the Boutique.** Over 1,300 of the game's own hairstyles, hair and brow colors, brow gels, nails and tattoos for Jason and Lucia. See them on you in the fitting room first; tattoos are shown in sportswear, from the side they're on. Two out of three tattoos have a picture; the rest are small or covered by clothes, and say so. You can wear several tattoos, one on each spot of the body, and a haircut or color you've paid for stays yours to come back to. All of it stays on when you load, restart or switch, and tattoos, nails and chest hair can be taken off again. Beards and make-up aren't in it: the game has no separate piece for them.
- **Browse the racks in the city's real clothes stores.** At the counter of Alpha Sports, This / That, Slinger or Aline's Thrift Store, look at the till and press E: the fitting room opens with what that store sells. Aline's has the street clothes.

### New: homes and cars

- **Gates open for you.** The gates on the land of a home you own unlock for you. The wide ones open as you drive up and shut again behind you, so you can finally get your car in. (#9)
- **Name your cars** on the phone, in My Garage. A second car of the same model gets a number, so you can tell them apart.
- **More beds and seats in the trailers.** The old campers' bed and table benches work now, and so do the plain mattresses in the run-down trailers. Mattresses you buy can be slept on too.
- **Sit down out in the world:** benches, chairs and loungers work the way they do at home. `world_seats=0` in homes.ini turns it off.
- **Three more motel rooms.** Two at the Sweetbay Inn in Capri, with palm trees on the walls ($350 a night), and the all-red room at the Velvet Palm in Watson Bay ($70).
- **An alarm clock.** Choose the hour you wake up, from 5 to 12, in Real Estate.

### New: money and keys

- **A first word in the game.** Put the mod in for the first time, and half a minute in it tells you where its apps are on the phone and how to begin. Played before? You get one line about what's new.
- **Fresh Start.** Play from $500 up on a hard economy. The rest of your money is put aside, and you get it back when you end it. Loading an older save doesn't lose it. Your homes, cars and businesses stay yours. In Books, on the Economy page.
- **Space and Ctrl on the phone.** Space selects and Ctrl goes back, next to Enter and R. Thanks to **snatvb** for this one. (#19)

### Changed

- **New pictures for all hats, glasses, masks, jewelry and watches:** closer, and you can see the piece. Lucia's were often cut off. A piece without a picture shows its color.
- A dress takes the place of a top and trousers. Put trousers or a top on over a dress, and something of yours goes on with them for the other half.
- **Cars have their real names** in the Cars app, My Garage and the Mod Shop: Blista (1985) instead of Blista2, Asterope GZ instead of Asterope2. Names you gave your cars stay. Your own prices in `my-prices.txt` can use either.
- Tidy Up clears the party balloons and confetti out of Mansion 3. The bed, lamps and candles stay.

### Fixed

- **A car you registered with the game** keeps its papers when you park it in a garage of yours. It isn't a stolen one when it comes out again, and one you register later gets its papers too. (#20)
- **"Your money can't be read."** The mod checked the game's money once at the start, and if the runner wasn't ready yet, you couldn't buy anything until the next start. Now it keeps trying, and if it still can't, the message says why. (#27)
- **Your houseboat moves with the story.** The game ties it up at another marina in some chapters. Yours goes along now, with its furniture and safe, and the mod tells you where it is. Before, you owned an empty pier. (#24)
- **Go Inside never drops you into nothing.** If a home's rooms aren't in the world at your point in the story, the mod says so and you stay where you are.
- **Go There and Go Outside from a car:** you step out in front of the door, and your car waits on clear ground close by. It ended up on the porch before. (#25)
- **No more text beside its box:** prompts and messages have a box as wide as the line, and take two lines when there is a lot to say.
- **The safe's door faces the room** instead of the wall, and new safes keep clear of tables and shelves. You can move and turn the safe in Rearrange House. (#13, #16)
- **Newer runners:** the installer finds Tequila, Clancy, Yotikz, Suspect, Darner and VIctory-Bogdy (AMD) folders by itself. On Coroq and VIctory-Bogdy for NVIDIA it tells you which folder it needs, and on larp-more-better 0.9 it tells you that VISE 1.0.1 can't show phone apps there yet.
- **Six pieces are out of the Boutique** (five shirts and a ring): there is nothing behind them in the game, so you'd have paid for nothing.
- **Installing on larp-more-better:** Install.cmd finds VISE in its `bin` folder now. It also tells you when F4 opens two menus at once (Kerosene's and VISE's) and which setting to change. (#21)
- **A T-shirt, hoodie or dress goes on over a sports bra or bikini top.** Before, the bra stayed and nothing else happened.
- **Taking the mod out leaves you dressed.** What you wear under a Street Style piece stays part of your outfit now. Before, a save opened without the mod could have you standing there without a top. The README's troubleshooting table says what else to know before you uninstall. (#26)
- **Updating keeps your own clothes packs.** Folders you made in `ViceLiving\clothes` move along when the installer finds an older copy of the mod somewhere else.
- Wanted by the police? The phone says so when you want to go inside a home, instead of "Going inside" and then nothing.
- Now and then a piece "wouldn't go on" and worked the second time. The mod waits now until the old one is really off.
- People you find dead in a trailer you own are out of the way while you're home, "Loot" prompt and all.
- Sofas and chairs right up against a wall: sometimes E did nothing. You sit down on every seat now.
- Two trailers are empty building sites inside. Real Estate says so before you buy.
- A saved outfit with pieces that aren't in the game any more (a clothes pack you took out) changes nothing, instead of leaving you half dressed.
- You wake exactly on the hour. Before, it could be up to 59 minutes late.

## v1.21: Originals, motels, a partner at home and a bigger furniture shop

### New: Originals, clothes no store has

- **Nine pieces to start with** in the Boutique, five for Jason and four for Lucia: varsity jackets, high tops, a polo, jeans and a tee. They are items of their own: nothing in the game is replaced to get them. Buy them on the phone, put them on and take them off there or at home. They stay on when you load, switch characters or reload the mod.
- **Make your own clothes.** Drop a folder with a small text file and your PNG pictures into `ViceLiving\clothes` and the piece is in the shop. MAKE-YOUR-OWN-CLOTHES.md shows how.
- **A fitting room.** "Try It On" puts a piece on you right where you stand: left and right for the next one, up and down for another kind, Enter or A to buy. Leave, and you wear what you came in.

### New: a furniture shop twice the size

- **Nearly 4,000 pieces in 19 departments,** sorted by what they are. One sofa is one entry with its colors on the page, not ten entries, and pictures and posters are a wall you look over.
- **See It in the Room** sets a piece down in front of you before you pay, with its front to you. Lamps and shelves hang on the wall or the ceiling.
- **New pictures** of every piece, pet and coat: furniture on a plain background, dogs sitting up for theirs.

### New: living together

- **Jason or Lucia can live with you.** Ask the one you aren't playing to move into a home of yours. They sleep at night, are in the kitchen in the morning, out in the day, and in the evening they watch TV, read or have a drink on the sofa. No bed in the house? Then they sleep on the sofa.
- **Meet Up at Home** has them wait for you there, whatever the hour. Press E or D-pad right at them for a moment together, hold it to take them along.

### New: motels

- **Five rooms at three motels:** the Easy Inn in Port Gellhorn, the Big Day in Ambrosia and the Sunlite in Ocean Beach. Press E or D-pad right at a room's door for a night, hold it for a week at the price of five nights. The real door opens and you can use what's in the room. Checkout is at 11:00, and the front desk texts you before.

### New: more to do with what you own

- **Go Home** is the first thing in Real Estate: one press to any home of yours.
- **House prices are yours to set,** from 10% to 500%, and so is what you get back when you sell. They are in Books and Loans.
- **A workshop** for cars you own: engine, brakes, bulletproof tires and a stronger body.
- **Pets have coats.** Choose one when you buy, or go to the groomer later. A pet keeps its coat now; before, it could come back in another. Move a pet to any home of yours from the phone.
- **Every app has its own color,** so you see at a glance where you are.

### Installing

- **Install.cmd finds your game itself,** refuses a wrong folder, and ends with a plain list when something is missing that would keep the mod from running. It writes `install-report.txt`, which is what to attach to an issue. It takes seconds now instead of minutes.
- **More than 32 VISE scripts** used to mean no phone apps at all, because VISE runs none of them then. The installer makes room in `vise.ini`.
- **It tells you about a newer version** and can get it for you, checked against the release's checksums.
- **Your homes, cars and outfits are backed up** to Documents\Vice Living\backup, once a day when you play and before every install. With a new runner in a new folder, the installer offers to bring them along.
- **Uninstall.cmd** takes the mod out and leaves what you own.
- **It knows which runners and VISE versions we have played with** and says so when yours isn't one. It warns about VISE 0.9.0, about a folder that mixes two VODKA versions, and when the launcher starts the game from another folder.

### Changed

- **Rearrange House always shows your house.** In ordinary houses it began above the ceiling, where only the yard was drawn. It begins in the room you're in and stays in the rooms.
- **The guards at a home you own work for you** (issue #16): they no longer mind you, and they go after whoever attacks you. At a home that's for sale they let you look around.
- **Restocking a business** works from anywhere around the building. A new business has no break-ins, bad reviews or inspections for its first three nights.
- **Mod shop work stays on your car,** also when you leave it on the street. A car you leave with Go There waits where you left it.
- **The phone tells you how it went** right after buying, selling or bringing a car, and the button you pressed stays the one that's picked.

### Fixed

- **A home full of poison gas.** House 4, Capri is where the game keeps its Fumigation House, and going in could kill you. It isn't for sale any more. If you own it, a message tells you, and selling it gives back all you paid.
- **Furniture you place faces you.** Rearrange House used to show you the back of every sofa and shelf first.
- **The map of homes for sale** no longer shows homes that aren't.
- **The front door** (issues #13 and #16): you come in and go out by it, not on the roof or behind the house, in all the big mansions and the houseboat too. Glass doors that the game never opens let you step through with E.
- **Missions** (issue #17): during the game's own missions Vice Living leaves the wanted level, the guards and where you wake up alone. A mission could stand still before.
- **Cars you paid for** (issue #15) aren't stolen ones to the police any more, and the game's own mod shops take them. Cars you bought before this version are put right by themselves. A car you took off the street can get papers in the Cars app.
- **The apps come back** after you switch characters (issue #14).
- **"Show on the Map"** (issue #13) can be found now: the place is in the map's own list, under Vice Living.
- **Arriving somewhere,** the camera looks ahead with you instead of back at your face.
- **People who turn up in your home** a little later than the rest are out of your way too.
- **Our prompts** no longer stay on the screen over the pause menu.
- **Homes laid out the wrong way round.** In a new install the mod could learn a home's floor plan mirrored and keep it: half a room counted as outside, and the front door, safe and seats sat in the wrong places. A home that was already wrong in your game puts itself right.
- **The game closing by itself** when a phone message or a corner notice came close to a trip. The game wrote to a piece of its own interface that was already gone. Vice Living closes that hole when it starts (`ui_guard=0` in homes.ini leaves the game as it is).
- **Jason or Lucia without a head.** After trying faces in the Character Creator and going back to their own, or after taking the creator out, a restart could leave them with hair, eyes and teeth only. Their own head comes back by itself within a few seconds of loading.

## v1.20: needs, parties and phone messages

### New: needs

- **Food, sleep, hygiene and fun.** Jason and Lucia each have four needs that fall slowly while you play them. What's at home fills them up: the fridge and the stove, a bed, a shower or a bath, a workout, a seat, your pets. The prompt shows where you stand, like "Fridge (Food 15%)".
- **No punishment.** Nothing bad happens when a need runs low; you get a message now and then. Keep all four up and you feel great: deliveries for your businesses pay 10% more.
- **Turn it off** with one button on the first page of the Real Estate app.

### New: house parties

- **Throw a party** from an owned home's page while you're in it, for $250. Up to five guests come in, find a place in the room and dance, drink or chat for about six minutes. It's good for your Fun. Send everyone home when you like, or just leave. If nobody can come, you get your money back. There's no music yet.

### New: messages on the game's phone

- **News about your homes, tenants and businesses comes as a phone message** instead of a line in the corner, and the app it's about gets a dot. This needs VISE 0.9.8; without it, news shows in the corner as before.

### Changed

- **Car prices make sense** (issue #12, thanks m3rcyz109). Every car, bike, plane and helicopter now has a price that fits it, so a luxury saloon no longer costs as much as an old hatchback. Boats still go by their length.
- **Set your own prices.** `my-prices.txt` in the ViceLiving data folder takes lines like `windsor2 | 400000`, and works while the game runs. A price of 0 takes a model off sale, and a line that isn't right is pointed out on screen. Prices, income and costs as a whole are still in `economy.ini`.
- **Cars you already own keep their value.** Selling pays 60% of what you paid, or a tenth of today's price if that's more. A tenth of the price is also what a vehicle without papers brings, at most $100,000. An insurance claim never costs more than the vehicle itself.
- **A second way to read a gamepad** (issue #14). The mod now also reads PlayStation (DualShock 4, DualSense) and Switch Pro pads straight from Windows, so its phone apps and prompts no longer depend on VISE for them. Xbox pads work as before. No PlayStation or Switch pad was available here, so this hasn't been tried on a real one: please report how yours does.
- **One press is one press.** A button held down while an app opens no longer presses something in it, and "Press again" can't be set off by one long press.
- **Things on a chair's seat or a shelf** move along when you move the furniture under them.

### Fixed

- **Names on the map** went missing when many homes were marked at once.
- **Reloading the mods in the game** could stop Vice Living on newer versions of ViceHook. It now stops cleanly and comes back.
- **A slow BuckMe deposit** could be counted as failed and paid a second time.

## v1.19: an economy

### New: the economy (issue #12)

- **One statement a day.** At midnight in the game, everything is added up: what your businesses took in, what they cost to run, rent, bills and loan payments. One message shows the total. **Books and Loans**, a new page in the Real Estate and Businesses apps, shows last night line by line and the week before it.
- **Relaxed, Normal or Hard.** Normal is the default. Relaxed keeps fixed prices, with no bills and no running costs, much as it was before. Hard means less income and higher costs. Change it any time under Economy in Books and Loans.
- **Prices that move.** Each neighborhood's homes and businesses get cheaper or dearer over time, from 25% under to 30% over the usual price. **Prices by Area** shows where they stand and what's for sale there, so you can buy low and sell high.
- **Loans.** Buy a home or a business with 20% down and pay the rest a day at a time, three loans at most. Pay extra or pay it all off whenever you like. If you run short, the rest is overdue and comes off your next income. Nobody takes your home away.
- **Fix up and sell.** Homes now sell for 80% of what they're worth that day (it was 70%), plus half of what the furniture in them cost. Real Estate's first page can switch fixer-uppers on or off.
- **Tenants behave like tenants.** Ask low, normal or high rent; a furnished home brings up to 30% more. Now and then someone moves out, pays a day late or needs a repair.
- **Businesses cost money to run,** and no two days are the same: shops and clubs are busier at the weekend.
- **Your own numbers.** `economy.ini` sets income, prices, costs and bills in percent, and turns moving prices, loans and tenants on or off.

### New: your places on the map (issue #9)

- **Your homes show on the map now.** Owned homes had no visible marker, because the mod used icon names the game doesn't have. Homes, garages and businesses, yours and the ones for sale, now have icons that fit: a house, a garage, a gas pump, cutlery and so on.
- **Markers say which place they are.** Each one carries the place's own name, with "(for sale)" behind it if it isn't yours. With VISE 0.9.8 there's also a **Vice Living** section in the map key with everything you own. Tested on VISE 0.9.8; the names haven't been tested with ViceHook's own `ViceHook.dll` in `mods\`.
- **Guards leave you alone at home.** Near a home you own, or one you're looking at, private security no longer attacks you just for being there. They still fight back if you start it. To turn it off, set `guards_leave_you=0` in `ViceLiving\homes.ini` with the game closed.

### Changed

- **Pay with everything you have.** A purchase that's more than your cash or your BuckMe alone now takes from both.
- **Savings.** BuckMe can only hold so much, depending on your game. Money that didn't fit after a sale was lost. Now it waits under **Savings** in Books and Loans, and you can buy homes and businesses with it.
- **Clearer phone pages.** Pages scroll properly, buttons are easier to read, and places outside the city show an area name.
- **Newer versions of other mods.** Works on VISE 0.9.8 and next to Kerosene 0.14.5 (F4 menu). The prompts at home wait while Kerosene's menu is open, so a press in the menu no longer also uses what's behind it.
- **Phone colours are no longer washed out:** dark pages are dark again. The idea came from Stebulous (issue #13), thank you!

### Fixed

- **Crash after closing the map with a phone app open** (issue #13). The phone swapped and removed its app's picture while the game was paused. Now it only does that while the game is running. The same steps that crashed the game here before the change no longer do, ten times in a row.
- **Your own garage in a restricted place** no longer leaves you with a wanted level (issue #9). The game still gives you a star for being there; within a second or so the mod clears it. Stars you brought with you, or earn by shooting, stay.
- **A garage could be paid for twice** when Buy was pressed again while the first payment was still going through.
- **Hiring a manager, letting them go and hiring again** no longer restocks the business for free each time.
- **Selling a garage while you stand in it** no longer shuts you in: its door closes once you're out.
- **Small things are easier to pick in Rearrange House.** Pointing at a thin lamp could pick the sofa behind it, so storing the lamp put the sofa away instead.

## v1.18: tidy up, wake up at home, garages take any car

### New

- **Tidy Up** (issue #9). Many homes come lived-in: clothes and shoes on the floor, litter, party leftovers, drugs. That mess belongs to the house itself, which is why it couldn't be picked up (the clothes in House 6, La Perle). In Rearrange House, press **T** (**View** on a controller, **Create** on a PlayStation pad) and it's cleared away, and it stays gone every time you come back. Press it again to bring it back. 11 of the game's home designs have mess to clear; a few small things that are part of the room itself stay.
- **Wake up here** (issue #9). Hold **E** / **D-pad right** at the front door inside one of your homes, or at one of the house's own beds. You then start in that home when the game loads and after you die. Hold it again to stop. One home at a time. When you die during a mission (mission people nearby), the game's own respawn is kept.
- **Show on the Map** (issue #9). A home, garage or business for sale has **Show on the Map** on its page in the phone; Real Estate's first page can put every home for sale on the map at once. A marker turns into the owned kind when you buy the place.

### Fixed

- **Garages take any car** (issue #10). A car you take off the street, or one of the story's own cars, was turned away at the garage: the game counts every car you've driven as its own. Now they park like a bought car, and from then on they're yours in the Cars app.
- **Garage 1, Southside** (issue #10). It's really a storeroom, full of shelving with scaffolding in it, and a car taken out came out on top of it. A car now comes out inside a garage only when there's a clear way from there to the door. Otherwise it comes out on the driveway, ready to drive off.
- **E sometimes did nothing** at a sink, shower or shift door, though its prompt was on screen. Two causes: the mod could miss you letting go of the key, and the game's idle camera (the one with black bars that starts when you stand still) hid the prompt and swallowed the press. Now a missed key-up counts as a fresh press, and under the idle camera the prompt you had before it stays while you stand there, so E and hold E still work. At a customer's door on a shift, Hand over shows wherever you look.
- **Other keyboards** (issue #9). Rearrange House reads its letter keys by where they sit on the keyboard. On a French AZERTY keyboard you fly with ZQSD, go down with A and turn with W X, and the help line names your own keys.

## v1.17: run your businesses, live in your home

### New: running a business

- **Delivery shifts.** At a door of a business you own, hold **E** / **D-pad right** to work a shift. You start with the first order: a red marker shows the customer's house, 0.3 to 1.5 km away. Get out at the driveway and press **E** to hand it over, then go back for the next one, five in a shift. Each order pays into the business's takings, with a 30% tip if you're early. Late orders pay half, and a customer gives up 5 minutes after the time. The food place delivers food, the gas station a can of fuel, the shop its shopping.
- **A rating for every business**, 0 to 5 stars, 3 to start. It moves the business's income from 30% less to 20% more. Orders on time, restocks, upgrades and good reviews raise it; late or dropped orders, bad reviews and break-ins lower it. The app shows it on the business's page.
- **Prices:** low, normal or high, on the business's page. Low makes 15% less and customers like it; high makes 20% more and they grumble. The rating moves a little every day either way.
- **Managers.** Hire one on the business's page: they restock it whenever its stock runs out, for a quarter of its income.
- **Something happens** about one day in four: a glowing or a bad review, a break-in that takes half the day's takings (none at a place you've locked up at its door), or a health inspection at a restaurant or bar (pass it with an upgrade or a manager).

### New: life at home

- **The home's own things work.** Look at one and press **E**: the **fridge** for a drink (hold at the house's own fridge for a snack), the **cooker** to cook a meal, the **sink** to wash up, the **shower** or **bath** to wash off blood and dirt, a **treadmill**, **weight bench**, **exercise bike** or **dumbbells** to work out. Drinks, snacks and meals heal you; a workout brings your stamina back. The screen goes dark for a moment and a little time passes, as when you sleep: this version of the game can't play those animations on the player yet.
- **Mirrors:** the camera turns round so you can see yourself for 15 seconds. **E** again, or walking off, puts it back sooner.
- A fridge, cooker, sink, shower, bath or mirror you buy in the Furniture app works the same way; holding the button moves it.

### Fixed

- At a business's door, the **lock** prompt could flicker or not show while you looked at the middle of the door: it only counted when you looked near the hinge. It now shows wherever on the door you look.

### Changed

- The Character Creator's code has its own repository now, [pictoe/character-creator](https://github.com/pictoe/character-creator). **CharacterCreator.zip** is still in every Vice Living release, as an optional download.

### For modders

- `living.txt`: the things you can use at home, by kind (`fridge|mint_fridge_com_01a`). Made by `homes\make_living.py` from the public object list of [ragetools/vi-data](https://github.com/ragetools/vi-data).
- `biz shift ID`, `biz shift`, `biz shift end`, `biz deliver`, `biz rep ID`, `biz event KIND`; `homes lifego KIND`, `homes lifeuse KIND [hold]`, `homes life`, `homes prompt` (what E would do now), `homes scene NAME [place]`; `doors stepto`. `homes objs` marks things you can use with their kind.

### Thanks

The ideas for shifts, managers and events came from other mods on [Portwatch](https://portwatch-vi.xyz/mods/): Blue Collar Jobs by kingofkfcjamal (delivery jobs with an early bonus), tcat's AIO (running a business at its counter) and Dirty Money (break-ins). Their code isn't used: Vice Living's is its own.

## v1.16.1: parked cars stay parked (#10, for real)

### Fixed

- **A car you park comes back (#10).** v1.16 fixed the mod losing track of the car, but the real cause was the game itself. When a mod deletes a car you've driven, the game makes it again 10 to 20 seconds later, where you last left it, as a car nobody owns: that's the copy that showed up with its map marker. It happened here too, every time, once the car had been driven into the garage. Vice Living no longer deletes the car. It moves it out of sight and hands it back to the game, whose own clean-up removes it within a minute, and nothing comes back. The same goes for every other time Vice Living takes one of your cars out of the world: when you go far from it, Bring It Here, insurance and selling.

### For modders

- `garage pool [R]`: every vehicle in the game's own vehicle list within R m. The script's nearby-vehicle list misses some, including the copies from #10.
- `homes objs [R] [FILTER]`: every object within R m from the game's object list, named where Vice Living knows the model.

### Tested

- #10 with real keys: a car driven into Garage 19 and parked with E made a copy every time on v1.16 (6 of 6), and none with this fix (also after leaving the area and coming back). The test suite now drives the car with real keys, parks it, and checks the game's own vehicle list 25 s later: it fails on v1.16 and passes on v1.16.1.
- Driving into a garage under your own control works (steered in, E parked it inside).
- A car you drove, left 900 m away and come back to: one car, not two.

## v1.16: its own phone, keys to your places, real garage doors, boats, aircraft and a Mod Shop
- **New: Vice Living has its own phone now.** The apps used to run through phone-kit, and most "the apps don't work" reports (#3, #7, #8) came from how phone-kit was set up or where it looked for files. Vice Living now carries its own copy of that code (a fork of phone-kit, MIT / Apache-2.0, see Credits), so nothing depends on phone-kit's version or setup. phone-kit can stay installed for other mods: the two run side by side.
- **Drag and drop:** the release zip is laid out like the game folder (`mods\`, `plugins\`, `scripts\`). Copy those folders in and you're done. Copied only `mods\`? `ViceLiving.asi` puts the other two pieces in place itself on the first start and asks for one restart. About 40 seconds in, it checks that everything is in place and says on screen what's missing, if anything. The README's new **Setup** section lists what goes where and what to check.
- **Fix:** leaving an app could show the phone's lock screen (the passcode keypad) instead of the home screen.
- **Fix (#6):** with VISE 0.9.5, the arrow keys inside an app also turned the home screen's pages underneath. The home screen now waits while an app is open.
- **Fix (#7):** the phone could stay stuck on an app's screen after you left it.
- **New: the keys to your home (#9).** The real doors of a home you own unlock as you come near and lock again when you've gone. Walk in and out through the front door like the owner: no kicking it in, and no police.
- **New: the keys to your businesses (#9).** The doors of a business you own open for you, staff-only ones too (a bank's back office), and walking around inside doesn't get you a wanted level. At any of its doors, E / D-pad right locks the whole place up, or unlocks it again.
- **New: real garage doors (#9).** Your garage's roller door goes up as you come up to it and comes down once you've gone. Drive in, stop and press E / D-pad right to park it there. A car you take out comes out inside the garage, facing the open door, with you at the wheel. Parking at the door without driving in still works.
- **New: controller prompts (#9).** Every prompt now names the keys of what you used last: keyboard keys, or the controller's buttons (Cross, Circle, L1... on a PlayStation pad). That covers the E prompt at things in your home, garage doors and all of Rearrange House's lines.
- **Fix (#10):** a car parked in a garage after taking it out could come back outside with its map marker, and the garage's list got a second copy of it. On some setups the game hands out a different handle for the same car; Vice Living now also knows the car by its model and place. Cars bought in a shop park too. Thanks to JavaFaSchifo for the report and the first fix.
- **New: a Mod Shop in the Cars app.** On a vehicle's page in **My Garage**, **Mod Shop** opens when you're in it or standing beside it. It works on cars, bikes, boats, helicopters and planes, with whatever that vehicle's mod kit has: paint and finishes, liveries and wraps, wheels and tyres, body parts, engine and performance, lights, window tint, interior colour and trim. Highlight a part and it goes on the vehicle so you can see it; press twice to buy it. What you buy stays on the vehicle and is saved with it, and leaving a kind of part takes off what you only looked at. **Take It Off** (free) is there for parts a vehicle can do without. Prices follow what the vehicle is worth. Kerosene isn't needed for it.
- **New: boats are delivered onto the water.** A boat you buy or bring goes onto open water near you, pointing out to sea, instead of the street. With no water near you it goes to Manatee Harbor Marina or Peacock Bay's Pier 2, and the app says where. A boat left on the water drops anchor and stays where you left it.
- **New: helicopters and planes are delivered where they can fly.** A helicopter goes onto open, level ground under open sky, off the road where there's room. A plane gets open ground for its wings and a clear run to taxi out. With no room near you, they go to Southpoint Airfield. A plane too big for that (an airliner) is bought at the airfield, where there's room on the field.
- **New: Go There** for a vehicle of yours that's far away. It takes you to it, into a boat's driver's seat.
- **Boats are priced by their length.** A kayak cost $473,500 before; now it's $9,500, a dinghy $60,500 and an 18 m yacht $288,500.
- Boats and aircraft don't go into a garage: they stay where you leave them.
- **Fix:** a helicopter or plane could be sized as a car and put down on top of you. The game's sizes are now read for vehicles up to an airliner's, and one whose size the game won't give isn't placed.
- **Not yet (#9):** removing clothes lying on floors in Rearrange House. None of the homes checked had loose clothes the crosshair misses, so what they are isn't known yet. Say which home they're in (a screenshot helps) and they're next.
- **Thanks** to [Real Garages VI](https://portwatch-vi.xyz/mods/#real-garages-vi) (korpsicle, MIT License): how to put a boat on the water, the marina and airfield spots, and the shape of a phone mod shop came from it. And to johnbgd for the suggestions in #9.
- **New (for modders):** `doors near | keys | open | shut | lock | unlock`, `biz test | untest`, `garages where | intoroom`, `shop state | hold | open | kind | try | buy | off | close` and `garage give MODEL | go N` in `ViceLiving\command.txt`.
- **Tested with real presses:** walking out of and back into an owned mansion through its front door; locking and unlocking a bank at its door with E; driving out of a garage through its open door; the apps (opening, Back, switching apps, buying) on VISE 0.6, and on VISE 0.9.5 beside phone-kit's own app; the Mod Shop in a car and on a boat; a boat onto the water, a helicopter in an empty lot, a plane and an airliner at the airfield. Plus the full test run on both.
- **Not tested:** driving in through a garage door with real presses (the test drive slid past it; parking inside was tested with the car put there), a plane taking off from where it was put, and a real controller (the pad wording was switched on by a test command).

## v1.15.1: VISE 0.9.5
- **Fix:** with VISE 0.9.5, one press of an arrow key moved two rows in the apps, Enter went two pages deep, and R went back two pages. VISE 0.9.5 also turns those keys into controller presses, so each arrived twice. Install.cmd now changes one more line in phone-kit: the controller copy is skipped while the same key is held on the keyboard. A real controller works as before.
- **VISE 0.9.5's phone home screen** has no Next Page tile: the apps are on the next page, press Down past the last row. The README and Install.cmd say so.
- **Tested on VISE 0.9.5** (its own ViceHook bridge): installing over v1.15, the apps on the home screen's pages, and in the apps Down, Enter and R with real presses (one row and one page each). Plus the full test run.

## v1.15: Pets
- **New: a Pets app.** Buy one of 56 animals: 31 dogs, a cat, parrots, rabbits, iguanas, tortoises and a box turtle, and farm animals (chickens, ducks, turkeys, a goat, a sheep, a pig, a cow and a bull). Each has a photo taken in the game. Pets belong to Jason and Lucia both, as homes do.
- **Name it** when you buy it, or rename it later from its page under **My Pets**. Spell the name on the letter grid with the D-pad, type it in the text box with the keyboard, or pick one from the list.
- **A pet lives at one of your homes** and walks about there when you go in. **Up to three come with you**: they follow you, ride along in your car and get out with you, and one that falls behind or gets stuck on a roof or behind a fence is brought back to you.
- **At a pet, E / D-pad right pets it** (a dog barks back). Hold it to send the pet home, or to take it with you. The app does the same from anywhere: **Bring to me**, **Send home**, **Live here**, **Rename** and **Give away**.
- **Fights:** the bigger dogs and the bull join in on your side when someone fights you. Pets can't be hurt and never run off. Someone with a gun doesn't turn it on a pet.
- **Fix (#6):** on some PCs the arrow keys didn't move through the apps, while R still went back. The arrows reach the apps through phone-kit's plugin, and R through VISE's own input. Install.cmd now also sends the arrows and Enter through VISE's input, and phone-kit's app script counts a key that arrives both ways only once. Tested with phone-kit's keyboard route switched off: the arrows and Enter still worked. With both on, each press moved one row.
- **Fix:** v1.14's Install.cmd didn't put the Boutique's 4,825 photos into the app, so the Boutique still showed grey letters. The photos were in the zip, but only the test installer used them. Run v1.15's Install.cmd and the photos are there.
- **New (for modders):** `phone shoot pets [N]` in `ViceLiving\command.txt` photographs the pets for the app, and `pets list | buy | rename | home | along | use | out` test them.
- **Not yet:** tricks such as sit and stay. No sit or lie-down animation a script can start was found for this game's dogs.
- **Tested with real presses:** the Pets app (browsing, the name page's letter grid, buying a named dog), the app list's new Pets slot, and the arrows in the apps; in the game, petting, a pet following you outside and riding in a car, and a pet joining a fist fight. Plus the full test run on ViceHook in `mods\` and on VISE's own bridge.

## v1.14: photos for the Boutique
- **New: every piece in the Boutique has a photo.** All 4,825 pieces now show a picture instead of a grey letter. A category's list shows each piece as a card with its photo, and a piece's own page shows it large. Each photo was taken in the game on Jason's or Lucia's model and framed on where the piece is worn: the head for hats, glasses and masks, the ear for earrings, the wrist for watches and bracelets, the feet for shoes, and the whole figure for dresses and swimsuits.
- **The models are dressed.** Each piece is shown over plain clothes (a white tee or tank, jeans or joggers, and a bra on Lucia), so nothing looks bare. Where a piece takes the other clothes off with it, they are put back on after it. A few pieces can't have anything worn under them: Lucia's open zip hoodies and see-through mesh tops, and the motocross chest guards. These are shown from behind or as a close crop.
- **Fix:** a long prompt at a wardrobe, such as "Wear outfit 1: Void Varsity Jacket (Midnight Blue & White)", ran out past its dark box. The box at homes and garage doors now grows with its line.
- **New (for modders):** the photo studio can shoot clothes with `phone shoot clothes [N] [M|F|ITEM[,ITEM...]|sample]` in `ViceLiving\command.txt`. With item ids, give N first (0 for all). It dresses a stand-in of Jason's or Lucia's model, so the lead you play and their wardrobe are never touched. A `view.<ITEM>=front|back|chest|close` line in `phone\studio.ini` changes how one piece is framed.
- **Tested with real presses:**
  - the Boutique's photo cards and piece pages;
  - "Not enough money" in the Boutique, Cars and Furniture;
  - Rearrange House's buy bar (F, sorting, buying and placing a piece, and its "not enough money");
  - the home wardrobe's E and hold E.

  Plus the full test run on ViceHook in `mods\` and on VISE's own bridge.

## v1.13: more to do with what you own, and the Leonida Account link
- **New: restock runs.** On one of your businesses in the Businesses app, press **Restock run**. A pink van on the map marks a supplier 0.4 to 2 km away. Pick the supplies up there, then bring them back within 20 minutes. The business then makes 50% more for the next three paydays.
- **New: business upgrades.** Up to three levels, each adding 20% to the business's income. A level costs a quarter of the price, times the level. Selling gives back 70% of what you paid, upgrades included.
- **New: renting out a home.** In Real Estate, **Rent it out** finds tenants for one of your homes. They pay about 1/150 of its price every in-game day at midnight, with your businesses' income. While they live there you can't go in; **Stop renting it out** sends them away. Homes a story mission uses can't be rented, and a fixer-upper needs its repairs finished first.
- **New: [Leonida Account](https://github.com/wnonymoux-rgb/leonida-account) works with Vice Living (#4).** That mod adds a bank account at the game's tellers. When neither pocket cash nor BuckMe can pay for something on its own, the one holding more pays what it can and your account pays the rest. BuckMe keeps $1, as Leonida Account keeps it. Income that BuckMe can't take (the game's account limit) goes into your account instead of waiting. Set `income=bank` in `mods\ViceLiving\bank.ini` to send all of it there. The apps show your account's balance beside BuckMe. The two mods talk over VISE's event bus through a small VISE plugin, `plugins\ViceLivingLink.asi`. Install.cmd also adds a short block to Leonida Account's script that answers it, keeping the old file beside it. Without Leonida Account nothing changes.
- **Fix:** Jason's pieces in the game's women's aisles were listed in the Boutique as "Bikini Bottoms & Leggings" and "Bras & Bikini Tops". They are men's leggings, briefs and sports tops, and are now listed as **Leggings & Briefs** and **Sports Tops**.
- **Fix:** Go There to the Xero Gas Station in Ambrosia landed about 30 m away, outside a farm-supply store, and its photo showed that store. It now lands under the station's canopy, with a new photo.
- **Looked into:** the phone not opening right after standing up from a seat. Sitting down and standing up with E, then opening the phone at once and again 3 s later, worked every time, so nothing was changed. If it happens again, please say which seat and what you pressed.
- **Tested with real presses:** buying a car with BuckMe and the bank together, an upgrade, a restock run, renting a home out, and the Boutique's new categories; plus the full test run on ViceHook in `mods\` and on VISE's own bridge.
- **Updated after release:** ViceLiving.zip was replaced with one whose installer leaves Leonida Account alone when its own script already has a version of the link that differs from Vice Living's (for example after its author takes the change in). Nothing else in the zip changed.

## v1.12: a big round of bug fixes
Found by playing every phone app and Rearrange House with real key presses, as you would, not only through test commands.

- **Fix:** pressing Buy in a phone app without enough money showed "Buying…" and then nothing happened. The game's own "not enough money" message doesn't show while the phone is out. The app now tells you straight away, for example "Not enough money: $4,909 cash, $34,064 in BuckMe". This works in every shop: homes, fixer-uppers, garages, furniture, cars, businesses and the Boutique.
- **Fix:** on a keyboard, nothing went back a page in the apps. Backspace, which the README named, never did, and Esc opens the game's pause menu. Now **R**, the key the phone itself shows for Back, goes back a page, and on an app's first page back to the home screen. Install.cmd changes one more line in phone-kit for this, keeping the old file beside it.
- **Fix:** selling a car left the app on an empty "Gone" page. With more than one car, it could show the next car instead, with its Sell button under the cursor. A sale now takes you back to the list, for cars, homes, garages and businesses.
- **Fix:** the car buttons (Bring It Here, Sell, Claim Insurance) named a car only by its place in your garage list. If the list changed between opening the page and pressing (a car bought or sold meanwhile), the button could act on a different car. They now name the car by its model too, and refuse if it's gone.
- **Fix:** Start Rearranging waits for you to put the phone away. If you opened another app instead, Rearrange House started the next time you put the phone away, even minutes later in the middle of something else. Now any other phone action cancels it, and it gives up after 2 minutes, as Go There does. Start Rearranging also cancels a Go There or Look Inside still waiting, so the two can't both happen.
- **Fix:** in Rearrange House, flying down (Q / LT) went through the floor into the dark under the house. The camera now stops just above whatever is under it. Stairs and lower floors can still be reached.
- **Fix:** the fixer-upper job "Clean the windows" turned Jason to the nearest wall, often a painting or a plain wall: the check that looks for walls sees through glass. It now finds the nearest window within 3.5 m and cleans that.
- **Tested with real presses:** the "not enough money" answer for a home, a garage and a business; buying and selling cars from BuckMe, Bring It Here from indoors, buying furniture and placing it in Rearrange House, sitting on it, buying clothes in the Boutique, and the full test run (on ViceHook in `mods\` and on VISE's own bridge).

## v1.11.7: garage cars, fixer-upper jobs and carried chairs
- **Fix:** taking a car out of a garage with a busy driveway could put it into the hedge or fence beside it. Jason was stuck in the car, and it soon counted as wrecked. The car now comes out only where the whole car fits, else on the road nearby.
- **Fix:** fixer-upper jobs took their height from where you stood when you arrived. Standing on a stair or a step put the tools and the jobs on top of sideboards, with Jason standing on the furniture to work. Jobs now go on the house's floor. The safe had the same problem and now always goes on the floor by the way in.
- **Fix:** holding E on the chair you sit on, to carry it, could leave Jason on top of whatever was above the chair, like the stairs. He now stands up where he was before sitting, then picks it up.

## v1.11.6: the house's own beds, and a reload no longer stops Vice Living
- **New:** the house's own beds can be slept in. Look at one and press E / D-pad right, as with its chairs and sofas. Before, only beds you bought worked.
- **Fix:** after sleeping, you get up beside the bed where you lay down. On an upstairs bed, Jason sank through the floor and woke outside, a floor down.
- **Fix:** reloading the mods with Insert stopped Vice Living a second later: no prompts at home, the phone apps' purchases went unanswered. It kept a link to Kerosene's menu from before the reload, and that Kerosene was unloaded. Nothing else had this problem.
- **Fix:** when you stand still a while, the game shows its idle camera (bars at the top and bottom). Vice Living used that camera to decide what you're looking at, so it could offer a seat behind you, and the E that ended the idle camera then did nothing. Prompts now wait for your own camera. Getting up from a seat still works from the idle camera.

## v1.11.5: phone apps on any drive, keys kept from the game
- **Fix (issue #3):** with the game folder right on a drive (like `E:\VODKA`), the phone apps opened empty. phone-kit 0.3.0 can't find any app's files in that layout (its log says `no file catalog in app.json`). Vice Living now keeps a copy of what the apps read in `scripts\phone_kit\vice-living\`, and the apps send purchases through phone-kit's own log when the usual way isn't there. Other folder layouts work as before.
- **Fix:** on VISE's own ViceHook bridge (no `ViceHook.dll` in `mods\`), keys pressed in Rearrange House also reached the game: Esc opened the pause menu, V the map. Vice Living now keeps the keyboard from the game itself while you rearrange, on either loader.
- **Fix:** in the phone apps, B back to a list puts the highlight on the item you came from, not the top of the list.
- **Fix:** the apps' BuckMe balance now updates whenever it changes. It used to wait for a change in its number of digits. An update while you're on a page keeps the highlight where it was.
- **Fix:** a Buy or Sell button you pressed once and then left goes back to its label after 4 seconds without moving the highlight to the page's first button.
- **Fix:** "1 rooms" now reads "1 room" (Trailer 1, Salton).

## v1.11.4: no more invisible mirrors
- **Fix:** 82 of the 83 mirrors in the furniture shop are pieces the game draws nothing of (only a reflection it never sets up), so you paid for something you couldn't see. They're no longer sold, and the shop's Mirrors aisle is gone. The bedroom standing mirror, which does show, is still in Bedroom. Mirrors you already bought stay where you put them and can still be sold.
- **New photos:** a vintage compass, a bag of gems and a crystal ornament had no shop photo; they have one now.

## v1.11.3: newer VISE and ViceHook
- **Tested** on the newest loaders: VISE 0.8.0 with ViceHook 0.14.2 in `mods\` passes the whole test run (198 checks), phone apps included.
- **Fix:** VISE 0.8.0's installer asks you to move `mods\ViceHook.dll` out. Without it nothing loaded Vice Living from `mods\`. `Install.cmd` now sees this and puts the mod in `plugins\`, where VISE's own ViceHook bridge runs it, with the phone apps pointed there. A copy left in the other folder is turned off, and your homes, cars and outfits come along.
- **Known issue on VISE's own bridge:** keys pressed in Rearrange House also reach the game (Esc opens the pause menu, V the map). Keep ViceHook in `mods\` (or put 0.14.2 back with its `install.bat`) for the full mod.

## v1.11.2: better landing spots
- **Fix:** **Go There** to a business could leave you on its roof or in a walled pen (V-Rock Café). You now land on the most open flat ground out front, up to 50 m away, and stay there: the teleport's safety check used to put you back on the roof.
- **Fix:** **Go Outside** at a home you've never walked into from outside (no door remembered) could put you in a gap down the side of the house (Mansion 3: between a hedge and a palm). You now land on open ground around the house, facing it.
- **Fix:** people a game script left in a home (two in Trailer 2, Lummox County) are hidden while you look around, and come back when you leave. People the world put there are sent away.
- **Fix:** **Look Inside** or **Go Inside** while sitting in a car took the car along, so you sat in it outside the home instead of standing in its rooms. You get out of the car first now.
- **Fix:** parking a car in a garage now makes sure the car outside is really gone (it retries), so taking it out again doesn't find a copy of it on the driveway.
- **Tested as Lucia:** the Boutique, her cash, her home, bringing Jason home and her home wardrobe all work while playing Lucia.

## v1.11.1: phone fixes from a full test
- **Fix (issue #2):** after **Look Inside**, **Go There**, **Go Home** or **Go Outside**, the phone stayed stuck on screen and couldn't be put away. A teleport with the phone in your hand took it out of the hand and left the game's phone screen behind. Now the app goes back to the phone's home screen, and the trip starts as soon as you put the phone away (B, or R on the keyboard). A note at the top of the screen says so.
- **Fix:** **Go There** for a garage that isn't yours put you right at its door, in the owner's yard, and some owners attack (Garage 1, Port Gellhorn). You now arrive out in front of it. Your own garages still take you to the door, to park.
- **Fix:** three businesses were listed twice. Buying Pizza This (Ocean Beach) or La Cascara Motel (Port Gellhorn) paid its income twice a day. The underwater ruins and research station are no longer for sale as clubs.

## v1.11: purchases paid the game's way
- **Fix:** buying a home, furniture, a car, a garage, a business, clothes or an insurance claim now takes the money the way a store does, through the game's own spending. Before, the mod wrote the new balance in by hand, and a hand-written BuckMe can make the game refuse bank payments (the ATM, store purchases charged to BuckMe) until you reload. If that happened to you, loading your save puts it right.
- Putting cash in a home's wall safe goes the same way, and you can now put in every last dollar.

## v1.10.1: what furniture is for
- A piece's page in **Furniture** now says what it does once placed: a bed to sleep in, a seat to sit on, or a wardrobe to change clothes at.

## v1.10: wardrobes at home
- Every **wardrobe and chest of drawers** in your home, the ones you buy and the house's own, is a wardrobe. Tap E / D-pad right to change into your next saved outfit; hold to save what you're wearing. Jason and Lucia keep 8 outfits each.
- A piece bought in the **Boutique** waits at the wardrobe: it's the first thing offered there, so you can put it on as soon as you're home.
- An outfit is the clothes, shoes and accessories, put back exactly. Hair, face and makeup stay as they are, so a Character Creator look is never undone by a change of clothes.

## v1.9.2: your cars on the map
- Each car of yours left out in the world has the game's own **Parked Vehicle** marker on the map, so you can find where you left it. It follows the car, and goes while you drive it, while it's in a garage, or when it's wrecked.

## v1.9.1: sell your cars
- **Sell** a car from its page in **Cars > My Garage**: 60% of what you paid. A car you took off the street has no papers and sells for 10% of its price. A wreck has to be claimed first, and you can't sell the car you're sitting in.

## v1.9: insurance, installer, phone fix
- **Insurance:** a car of yours that's blown up (or sunk, if it isn't a boat) is wrecked. It no longer comes back whole by itself once you've been away. Open it in **Cars > My Garage** and **Claim Insurance** (5% of what it cost, at least $500): it's delivered beside you, repaired, with its paint and parts.
- **Fix (issue #1):** the phone froze or stayed blank after switching between apps (Boutique and Furniture most often) until the game was restarted. B on an app's first page now leaves the app instead of going back into the previous app's page.
- **phone-kit fixes**, applied by the installer to your own copy of phone-kit 0.3.0 (the old file is kept beside it): an app's frames are let go when you switch apps, and a slow first frame no longer closes the app.
- **Installer:** `Install.cmd`. Drag the runner folder onto it, or run it and type the folder. It copies and checks every file and puts the six apps on the phone. Python is no longer needed.
- **Fix:** the phone apps couldn't read their data when the runner folder wasn't named `vodka-win64`.
- **Cars:** a car kept in a garage has a **Go to** button for that garage.
- **Garages:** a car taken out comes out on the driveway beside the door when something's parked in front, not out on the street. A 15th home garage (House 1, Kelly County) now comes with its home, with its photo, and three garage doors were corrected.

## v1.8: garages
- About 140 house garages that no mission uses are for sale in **Real Estate > Garages**, with photos, by area. Drive up to the door to park; take cars out on foot. Sell for 70% once empty.
- A garage on a home's lot comes with the home.
- Fix: a car with a lot of parts could disappear from your car list after a restart.

## v1.7.1: Project ReVIve support
- A loader (`ViceLiving-ReVIve-loader.zip`) so the mod runs on Project ReVIve too.

## v1.7: shared storage, sorting
- One storage for all your homes: place a piece stored in another home and it moves here.
- Buy mode sorts by name or price.

## v1.6: Boutique, catalogue photos, Copy
- **Boutique** app: every piece of the wardrobe, Jason's and Lucia's.
- Buy mode shows a photo of each piece. **Copy** (G / R3) opens Buy on the piece you point at.

## v1.5: buy mode and colours
- **Buy mode** in Rearrange: the whole catalogue at the crosshair.
- **Colour**: step any piece through the game's own colours.
- Selling a home pays back half of what its furniture cost.

## v1.4: put the house's things back
- Home or D-pad up twice puts the house's own furniture back where it was.

## v1.3: sit anywhere at home
- Sit on the house's own chairs, sofas and stools. Fixed: Stand Up sometimes stopped working.

## v1.2 and v1.2.1: hang, snap, undo, sit
- Pictures and mirrors hang on walls. Pieces snap flush to walls. Undo. What stands on a table moves with it.

## v1.1
- Furniture only goes where it fits; nothing passes through windows.

## v1.0
- First release: Real Estate, Cars, Furniture, Businesses and Rearrange House, plus the Character Creator.
