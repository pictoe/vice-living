# VIsion by Proper — Vice Living / Home Editor

An optional offline 3D editor for Vice Living's 10, 16 and 24 meter empty lots.
It opens with **Villa Corsa**, a furnished example on a 24 m lot. Select **Ground**
to see inside. Choose the yellow **➜ New** button to clear the example or
**Open .txt** to edit a saved design.

## Use the editor

Download `VIsion.zip` from the [releases](https://github.com/pictoe/vice-living/releases/latest), unpack it and open `index.html` in a desktop browser with WebGL 2 enabled.
Or [build the page yourself](#build-the-standalone-page) and open `build/index.html`.
Chrome and Edge support the local file picker. No server or game installation
is required to edit a layout.

1. Pick a lot size and floor. Drag an object from the library, or use **Add room**.
2. Select a piece and drag to move. Hold Ctrl for free placement. Use Q/E to
   rotate, Ctrl + wheel or Page Up/Down to change height, and Ctrl+D to duplicate. Shift-drag
   a wall to repeat it. Ctrl+Z undoes the last edit.
3. Use G for the slab grid, O for doors and L for lighting. These guides are
   editor overlays. Lamp arrows estimate fixture orientation.
4. Enter a filename and an optional in-game name. **Export .txt** before
   closing. Place the file in `ViceLiving/designs` and use
   **Rearrange House → Home Designs** on a matching empty lot.

WASD moves the camera relative to the view. Hold Shift for 3× speed. R and F change its height.
Shift-click to add or remove a piece. Release Shift and drag a selected
piece to move the group. Ctrl + wheel, Alt-drag or Page Up/Down adjusts group height.
Esc cancels an active drag or clears the selection. Ctrl+Z undoes one move.
Shift-drag a single wall to repeat it. Use I for item arrows, O for door
guides and L for lights. Rotate, duplicate and delete work on one piece.
Selection groups are temporary and do not change the TXT format.

## Catalog previews in v0.42

Rebuilt the remaining 316 previews that used extruded photo outlines.
The 4,569-entry catalog now uses modeled previews throughout. Open frames
and mesh have gaps, and left and right gate variants follow their own profiles.
These previews estimate the shapes from furniture references. Neon lettering,
ornamental patterns, fabric and small details are simplified.

## Railing previews in v0.41

All 16 Railings entries and 47 related building pieces now use open 3D geometry.
Stone balusters, stair rails, mesh, lattice and fence bars are approximations
based on reference photos. Catalog thumbnails show long rails broadside.
Placement and TXT exports use the original catalog dimensions and pivots.

## Export changes in v0.40

**Export raised copy** keeps the height suffix in custom Home Designs names.
For example, raising Villa Corsa by 10 cm creates Villa Corsa +10cm.
Only the copy's name is shortened if needed to fit the 40-byte limit.

Both TXT export options warn above 3,500 records after slab cleanup, including
house and moved records. Cancel to keep editing or save a backup. Vice Living
cannot open an over-limit file. Exactly 3,500 records are allowed.

## Furniture previews

The editor fits these approximations to the original catalog bounds.
Saved size block preferences still apply. Uncheck Show as size block
to see the new model if you previously enabled that override.

Select an item and use Show as size block in the Inspector to see its
catalog dimensions at the current scale. Uncheck to restore the model
or a fallback preview. The browser remembers this preference for all copies
of that model when local storage is available. Imported models take
priority. This display setting never changes the exported TXT.

Previews use sampled colors and custom geometry. A photo outline fallback
remains available for catalog variations.
Hidden sides and depth are estimates. No original photos or game meshes
are bundled. Link furniture photos for thumbnails and hover previews.
Local GLB and OBJ files take priority.

Exact copy replaces the entire destination level after confirmation
when occupied. Save a backup first. Ground → Upper leaves the roof
alone. Every piece moves vertically by the same amount. For an existing
roof, check its clearance and use Align Roof to walls if needed.
Ctrl+Z undoes a copy. Merge modes keep existing pieces and can skip
overlaps. Export cleanup can still change slab layouts. Turn it off
if you need the original slab records.

With Match wall tops enabled, Ground → Upper uses the highest wall,
panel or door at least 2 m tall and the dark slab height covering the
most area. In merge modes, slabs within 1 cm of that height are leveled together.
Other platforms keep their offsets. Without supports or dark slabs,
copies use 3.1 m spacing. Check split levels and unusually tall walls.

For an existing second story use Align Upper to walls, then Align Roof
to walls if needed. Each moves a whole level, including furniture.
Ctrl+Z undoes one operation. Slab cleanup applies to matched merges
and aligned levels when enabled. Replace destination dark slabs removes
all dark slabs on the target level. Leave it off to keep existing slabs
and skip overlapping copies. Check for gaps before exporting.

Measurements can be displayed in US or metric units. The file stores meters
and a single uniform scale per object. Verify clearances, stairs and door
movement in game. The support check uses catalog bounds.

The default previews are approximate. Optionally link your local
`ViceLiving/phone/furniture` photos or your own OBJ or self-contained GLB
models named by model ID. These previews are cached locally in the browser.
The Forget buttons remove the cached copies. No photos or game models are bundled.

## Slab cleanup

Normal and raised exports clean dark floor slabs by default. Export settings shows
the resulting piece count. Exact duplicates and lower filler fully covered by
wider scaled slabs are removed. Oversized tiles are split into standard 5 m and
1 m squares when they fit exactly. This preserves the walking surface and can
increase piece count and cost. Fractional footprints stay unchanged.
Uncheck cleanup to save the original editable slab layout.

## Build the standalone page

This tool builds separately from the mod. Use Node.js 20 or newer and npm.
The input is the generated `rooms/pieces.js` from [Room Viewer](../room-viewer/README.md).
Use the file from an extracted RoomViewer.zip or generate it with that tool's
`make.py`. Run these commands in this directory.

```sh
npm ci
npm run build -- "/path/to/RoomViewer/rooms/pieces.js"
```

If the catalog is already at `../room-viewer/rooms/pieces.js`, run
`npm run build` without arguments. Distribute `build/index.html` alone.
The page embeds the catalog, Villa Corsa and Three.js. Generated files and
dependencies stay out of version control. The sample TXT is also usable directly.

## Tests

Run `npm test` to check floor geometry. These tests do not need a catalog or browser.

For the optional offline browser test, build the page first, then run the following with Python 3.

```sh
python -m pip install playwright
python -m playwright install chromium
python tests/smoke_test.py
```

This checks offline startup, the sample export, a blank lot, duplication,
undo, naming, room creation, copying a floor up and toggling slab cleanup.
Set `CHROMIUM` to use a
local Chromium executable. This test does not launch Vice Living.

## Credits

VIsion and Villa Corsa by [Proper](https://github.com/properrrr).
Based on pictoe's Vice Living Room Viewer, including the catalog format,
design reader and writer, footprint and lot checks. Three.js and its add-ons
are distributed under MIT. The build includes the license in the page.
