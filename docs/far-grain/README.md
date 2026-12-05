# Far grain: the distant whitecaps (Dec 4 2026)

Fix C of the Dec 4 water deep dive (brief: `water/visuals-dec4/fix-brief.md` in the project files).

Bean (Dec 4): "i see the grain the most when i have the camera high above the boat looking out at the horizon. it's
especially bad if the weather is somewhat stormy. it seems like the distant waves all have a repeating pattern of
foam/whitecaps and so it looks like noise/grainy".

From a high camera the far-cap sprites are off (`FarCapSpriteWeight` fades by the view's slope), so everything far is
M_WaterV4's fold table (`DetailC`) and its fleck cells (`V4_SHADE`, make_materials.py).

## Faults and changes (shader only, far branch)

| | Fault | Change |
|---|---|---|
| C1 | `pr_ = saturate(fcov / 0.034)`: from 3.4% cover every cell held a dash, then `g_` brightened them all (a storm sea became a full lattice of identical dashes) | A cell holds a fleck at most 30% of the time; the rest of the cover is drawn as plain even cover (`farRest`); no brightening. Mean = cover |
| C2 | Cells are always five footprints across: the same density of 3-pixel dashes per screen area at every distance, to the horizon (film grain) | Where a cell is bigger than a real cap could fill (12-32 m x `FarCaps.w`: bigger in a blow and at sea), the flecks melt into plain cover. Only on views from above (slope to the pixel 0.01-0.03): low views keep their flecks (and on High the sprites) |
| C3 | One fleck a cell, centred in its middle tenth, every dash the same shape, size and direction | Half-length 0.15-0.42 of the cell (squared hash: many small, few big), place free (across within the cell, 0.2-0.7 along); a second layer at 1.37x the cell size (no common lattice), each layer carrying half the cover; the probability uses the sizes' mean area |
| C4 | Past the long waves' fade the caps came evenly | Cover x a mean-1 group factor (0.1-1.9) from two octaves of value noise in the wind frame, 6 and 25 peak wavelengths along, drifting downwind at the group speed (`FarCaps.y`, `.z`), weighted in as the mesh's waves fade |
| C5 | `DetailC` is one 23 m tile, fully read from mip 1.3 and still 8 texels a tile at mip 4: from a high camera most of the sea was one stamp repeated every 23 m, and the flecks inherit it | Read with hex tiling (three taps on a triangle grid, each corner at a random place in the tile, plain barycentric weights: the mean is exact), faded in at footprints of 2.5-4 table texels on views from above (slope 0.02-0.05), else from 8-16 texels (helm-eye caps stay on the crests the chop draws a few hundred metres out) |

C5's triangle grid is 0.6 of a tile across, not the brief's 1.3: at 1.3 a one-tile shift mostly kept the same three
corners and the cover still correlated 0.45 with itself one tile along; at 0.6 it is under 0.02 (offline check of the
same maths), with the mean within 0.5%.

`FarCaps` (vector, `AWaterSurface::FarCapsParams`): x 1 on (0 with `-SailingClassicFarCaps`), y the peak wavelength
(the wind sea's peak period by the growth law, `FWaveField::TargetPeakPeriod`, not the field's mean period: in the Gulf
that includes the swell; deep water), z the group speed, w the caps' size against 20 kn on the lake
(`FWaveDetail::CapBlurMeters` by wind x (1 + 0.6 storm strength) x 0.85-1.25 by the body's whitecap share, clamped
0.4-2.2).

## Cost

Far branch only: four fleck evaluations instead of two (hash ALU), two value-noise lookups (hash ALU), and two more
`DetailC` taps where the hex read is on. Target: under 0.1 ms on the water gate's storm view.

## Switch and tests

- `-SailingClassicFarCaps`: the far caps exactly as before (the old FLK code is kept behind it).
- `SailingSim.Visual.FarGrain.Flecks` (FarCapTests.cpp, `FarCapFleckV2` mirrors FLK2): the drawn mean is the cover within
  15% at 0.2%, 1%, 5% and 8% for a 2 m and a 16 m cell (offline: 96-100%), and no more than 30% of cells hold a fleck.
- `SailingSim.Visual.FarGrain.TableRepeat`: a one-tile table read far out correlates over 0.9 with itself one tile
  along; through the hex taps under 0.2, mean held within 5%.
- `SailingSim.Visual.FarGrain.Params`: `FarCapsParams`' wavelength, group speed and size.
- The old `SailingSim.Visual.FarCapFlecks` still holds the classic flecks.

An offline replica of before/after (not a game still) is in the project files: `water/visuals-dec4/far-grain-replica-80m.png`.
Stills: Mac and PC, lake and Gulf, 20/28/35 kn, camera 30 m and 80 m above the boat looking 5-10 deg under the horizon,
High and Medium, with and without `-SailingDebugFoam`: `Inputs/bench/water-grain-dec4/` on the inputs branch.

## QA review (Dec 4, separate critical reviewer)

PASS WITH NOTES. Fixed: the hex read moved low-view caps off the chop's crests 100-400 m out (now gated by view slope);
the cap groups followed the Gulf swell's period (now the wind sea's); the classic branch lost its `[branch]`. Open notes:
the far branch roughly doubles its ALU (the water gate's storm view and Ultra helm-eye decide); the drawn far mean is
the cover before the old `max(fleck, residue)`, as before.
