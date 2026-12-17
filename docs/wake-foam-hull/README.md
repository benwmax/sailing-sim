# Wake foam at the hull

The Christmas water's wake foam spread (`FWakeGrid::bFoamSpread`, `docs/xmas-water/`) and its cover
(`docs/wake-foam-cover/`) were compared on Dec 17 2026. Codex captured matched Medium chop chases on the Mac
(`53f637efe`, seed 7, 18 kn). The new foam was broader and more broken, with more texture across the wake. But its
contact at the transom was weaker and there were gaps astern.

## Cause

The spread step sets every cell under a hull to zero foam. The open cells next to her bottom mixed with those zeros,
so each step her bottom drained the white from her stern. The white she stamps as she leaves a cell was also diluted in
the same step it was laid. The code's comment says that stamp "stays (max)", but the code did not keep it.

## Fix (`bFoamHullContact`, on by default)

- To the spread, a neighbour under a hull is a wall, not a sink: it reads as the cell's own value, so no foam flows into
  her bottom.
- The white her stern stamps (`FoamFloor`) holds against the spread, fading over `FoamContactSeconds` (0.8 s: about
  2 m at 5 kn). The band opens out behind that, not at her transom.

Nothing paints a stripe. The floor is laid only where she has just been, at the stamp's own strength (0.7 down her
middle, thinning to nothing at her sides), and it is gone a couple of metres astern. A wall alone was not enough. In the
first test run it raised the white at the transom only from 0.33 to 0.37, against 0.71 without the spread: the spread
itself thins a narrow stamp. `-SailingClassicFoamContact` turns this off and gives the first spread. `-SailingClassicWakeFoam`
still turns off the spread and the cover.

## Test

`SailingSim.Visual.WakeFoamHull` sails a J/22 at 5 kn for 12 s on the High grid. It checks that:
- the white as drawn in the first 1.5 m astern of the transom is at least 0.95 of the no-spread value, and at least the
  first spread's. As drawn means `M_WaterV4`'s cover: the spread white drawn as its square root, the old foam as it is;
- the band 4 to 8 m astern is still wider than without the spread;
- the total white stays within the longer life's allowance.

The numbers are in the test's log.
