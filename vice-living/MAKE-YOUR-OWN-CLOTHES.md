# Make your own clothes

A clothes pack adds new pieces to the Boutique. Each piece is an item of its own: it is copied from one of the game's
garments while the game runs, gets your colors and pictures, and nothing of the game is replaced or changed on disk.
Take the pack out and the piece is gone, with everything else as it was.

`ViceLiving\clothes\Piclyst` is a complete pack with nine pieces. Copy from it freely.

## Your first piece, in five steps

1. Make a folder in `ViceLiving\clothes`, for example `ViceLiving\clothes\My Pack`.
2. Find the garment to start from in `ViceLiving\phone\clothes.json` (open it with Notepad and search for the name).
   `"i"` is its number, `"n"` its name, `"w"` is `M` for Jason's clothes and `F` for Lucia's.
3. In your folder, make a text file, for example `clothes.txt`:

```
[night_tee]
name = Night Shift T-Shirt
for = Jason
copy = 6042DF35
group = T-Shirts & Tops
price = 45
about = For the late ones
like = C86EEA63
place = 0.46367 0.54679 0.057147 0.057147
picture = night.png
```

4. Put your picture `night.png` in the same folder. Square, 1024 x 1024, see-through where the cloth should show.
5. Start the game. The piece is in the phone's Boutique, under Originals.

Anything in the file that can't be read is named in the log (`ViceHook.log` or `vise.log`), with its line.

## What each line means

| Line | Meaning |
| --- | --- |
| `[key]` | The piece's own short name. Keep it once you have it: people's wardrobes remember the piece by pack and key. |
| `name`, `about`, `group`, `price` | What the Boutique shows. |
| `for` | `Jason` or `Lucia`. |
| `copy` | The garment it's made from (its number). It has to be one of that lead's. |
| `color` | One color, see below. As many lines as you like; what you leave out stays as it is on the copied garment. |
| `fabric` | A zone's cloth: `fabric = 1 navy_leather`, from a `[fabric navy_leather]` of your own or one of the game's by number. |
| `picture` | The picture, and optionally a second one for relief (a normal map): `picture = art.png relief.png`. |
| `place` | Where on the garment's layout the picture lies: left, top, width, height, from 0 to 1. |
| `like` | The print of the game's whose settings yours takes (how it is lit, stitched or printed). Leave it out for a flat print in its own colors. |

A photo for the Boutique: `<key>.jpg` in the pack, 480 x 270.

## Colors

`color = KIND LAYER ZONE RRGGBB`

- KIND: `base` (the cloth), `pattern` (stripes, checks and trims), `sheen`, `stitching`.
- LAYER: `0` to `3` for a cloth, from its main color to its highlights. `*` for all.
- ZONE: the part of the garment, `0` to `7`: body, sleeves, collar and so on. `*` for all.
- `none` in place of the color takes that color off.

Start with one line, for instance `color = base 0 * 203A8F`, look at it in the game, then go zone by zone.

A cloth of your own is written the same way and used with `fabric`:

```
[fabric navy_leather]
copy = D02EF2DE
color = base 0 * 0C1650
```

## Finding the right place for a picture

The front, back and sleeves of a garment share one square layout. Use a picture with a numbered grid first
(`place = 0 0 1 1`), look at where the numbers land on the garment, then set `place` to that part.
Two pictures on one garment: write two `picture` lines and give each its spot with `@`:
`picture = back.png @ 0.57 0.53 0.37 0.37`.

## Trying things out

Colors, prices and places can be changed while the game runs: save the file, then press the reload key of your mod
loader. New or changed PNG files need the game started again, because the game reads its list of pictures once.

## Sharing a pack

A pack is just its folder: zip it, and others unpack it into their `ViceLiving\clothes`. Only share pictures you made or
may share.
