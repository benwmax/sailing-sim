# Lagoon 42 slice 10: surfaces and wear (cloud)

The rebuilt Lagoon 42 now has a material on every surface that can age, and the texture loop's five wear levels
(new, a season, six years half-kept, thirty years well kept, twenty years neglected) are rendered and measured on her
the same way as the Catalina 22 and the J-Class. Everything here runs in Blender headless; nothing in the game changes
yet (the game side is slice 13, after the PC import).

## What changed on the model

- **Deck split.** Her deck was one "Topsides" slot. It is now `Deck` (the smooth gelcoat margins, cabin roof, hatches,
  cockpit mouldings), `NonSkidGrey` (the moulded non-skid panels on the side decks and the foredeck, one row and column
  in from every edge) and `Liner` (the inside mouldings). The saloon floor is `Floor` (laminate), not teak.
- **Salt water.** Her weathering uses the salt-water colours: clay-free grime, green slime and white salt film at the
  waterline, not the lake's brown.
- **New surfaces with their own wear:** the trampoline mesh (greys and greens, salt in the weave, frayed patches), the
  galley counter (dulls, stains, a limescale ring by the sink), the galvanised anchor and chain (dull, white bloom, rust),
  the saloon upholstery (worn arms, dingy seats). Stainless gets tea staining and rust bleed under fittings, painted
  aluminium gets grime.

## Her own detail maps

Made with numpy (no photos) by `Tools/shipkit/lagoon42/textures/textures_lagoon42.py` into `Inputs/lagoon42-detail`:

| Map | Tile | Size | Tiles | Repeat |
| --- | --- | --- | --- | --- |
| Trampoline (knotless square mesh) | 48 mm | 512 px, 10.7 px/mm | 0.201 / 0.284 | 0.0 / 0.001 |
| Upholstery (basket weave, melange) | 40 mm | 512 px, 12.8 px/mm | 0.725 / 0.33 | 0.0 / 0.005 |

Everything else uses the shared library's maps, already resident for the J/22. Her own maps cost **1.0 of the 6.0 MB**
High budget. The folder keeps its PNGs as plain git blobs (its `.gitattributes`), since cloud sessions cannot push LFS.

`maps.jpg` shows both maps.

## The ladder (all pass)

Distance from new (CIE76, on the albedo renders) at each level, and kept (L3) against neglected (L4). The rule: L4 at
least 8, L2 at least 4, L1 no more than L2 no more than L4, kept vs neglected at least 6.

| Kind | L1 | L2 | L3 | L4 | Kept/neglected |
| --- | --- | --- | --- | --- | --- |
| gelcoat, topsides | 0.6 | 4.6 | 2.8 | 8.1 | 6.0 |
| gelcoat, deck | 0.4 | 4.4 | 3.4 | 11.4 | 9.3 |
| gelcoat, liner | 0.6 | 4.2 | 3.4 | 10.0 | 7.5 |
| non-skid | 2.6 | 9.7 | 4.5 | 20.8 | 16.5 |
| antifouling | 12.6 | 22.9 | 15.4 | 25.3 | 13.5 |
| teak, oiled | 19.1 | 30.1 | 13.2 | 45.1 | 32.3 |
| canvas, acrylic | 3.3 | 18.7 | 9.5 | 28.7 | 20.2 |
| veneer and laminate | 1.4 | 6.8 | 11.2 | 12.2 | 14.1 |
| cushion fabric | 0.8 | 5.5 | 1.2 | 9.5 | 8.3 |
| counter | 2.2 | 14.6 | 4.4 | 16.9 | 12.6 |
| trampoline mesh | 16.0 | 30.9 | 23.1 | 34.2 | 11.5 |
| black plastic | 1.3 | 11.1 | 6.8 | 14.4 | 7.7 |
| stainless | 0.0 | 9.9 | 4.4 | 14.5 | 10.1 |
| aluminium | 0.7 | 7.6 | 3.0 | 11.3 | 8.5 |
| painted aluminium | 0.1 | 6.7 | 0.8 | 13.0 | 12.2 |
| galvanised | 5.3 | 6.1 | 6.8 | 18.1 | 11.8 |
| acrylic windows | 6.2 | 19.8 | 18.9 | 25.9 | 7.3 |

The topsides sit right at the kept/neglected line (6.0): a well-kept 30-year-old white hull and a neglected 20-year-old
one are close in colour from a dinghy; most of the difference is in the gloss, which the albedo check does not see.
White plastic (the mast's small fittings, switch faces) is not framed big enough in any wear view to measure; its dresser
is the Catalina's, whose ladder passes.

The antifouling reads as near-black navy (the library's colour), not pure black.

Sheets, each view at L0 to L4: `ladder_topsides.jpg`, `ladder_bottom.jpg`, `ladder_deck.jpg`, `ladder_trampoline.jpg`,
`ladder_teak.jpg`, `ladder_cushions.jpg`, `ladder_canvas.jpg`, `ladder_anchor.jpg`, `ladder_saloon.jpg`,
`ladder_galley.jpg`.

## Not run here

- The colour targets and blind rounds the Catalina had: they need reference photos picked on the Mac, so they wait.
- The game side. These new library entries go into `scripts/make_materials.py` in slice 13 (a Bean-label file):
  NonSkidGrey (kind 2), CushionGrey (11), Joinery and Floor (6), Upholstery (11), Counter (1), Trampoline (14),
  Galvanised (12); Spar maps to Aluminium, SailBag to SailCover.

## Size

Unchanged: 695,817 triangles, every part under its cap (`lagoon42_check.py --slice 10` passes). Sail areas unchanged.

## Reproduce

```
python3 -I Tools/shipkit/lagoon42/textures/textures_lagoon42.py
blender -b --factory-startup -P Tools/shipkit/lagoon42/build_lagoon42.py -- <out dir>
blender -b -P Tools/shipkit/lagoon42/textures/render_wear_lagoon42.py -- <out dir>/lagoon42.blend <wear dir> --res 800 --samples 24
python3 -I Tools/shipkit/lagoon42/textures/wear_check_lagoon42.py <wear dir> --sheets <sheets dir>
```
