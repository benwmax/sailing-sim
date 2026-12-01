# Wake diamond (Bean, Nov 28 2026)

Bean on Lake Ray Hubbard: "an odd diamond shape wake pattern around the frigate ... as if the wake is being doubled in front
of the boat as well as behind."

## Cause

The wake grid (`FWakeGrid`) solves the wave equation spectrally, so the grid is periodic: what leaves one edge enters the
opposite one unless the sponge (8 cells) absorbs it first. Its size was fixed per tier, whatever the boat: 64 m on High
(256 x 0.25 m), 38 m on Medium (128 x 0.3 m), 128 m with `-SailingUltraDetail`. The frigate Commonwealth's hull is 55 m
(65.5 m overall). On High her bow and stern sat inside the sponge (2 m of room ahead after the grid re-centred); on Medium
she was longer than the grid. Her bow and stern waves wrapped round, and her Kelvin wake was drawn ahead of her bow as
well as astern: the diamond. `SailingSim.Visual.WakeGridShip` ran her on a 128 m grid (256 x 0.5 m), which the game never
used, so it did not catch this.

A numpy replica of the solver (9 kn, 25 s): on the game's High grid there is no water ahead of her inside the grid at all;
on 256 x 0.75 m the surface's spread 3-20 m ahead is 0.013 m against 0.20 m astern; on 128 x 1.5 m, 0.04 against 0.22.

## Fix

- `FWakeGrid::CellFor`: the cell grows so the grid spans at least 3.5 of the player's boat lengths (frigate: 0.75 m cells
  on High, 1.5 m on Medium; same cell count, so the same cost). Boats up to 18 m on High (11 m on Medium) keep the tier's
  cell exactly. `AWaterSurface::UpdateWakeGrid` re-inits the grid when the player's boat length asks for a new cell.
- A hull that reaches the grid's edge (a ship passing a small boat's grid) has its pressure faded out over the band
  inside the sponge, so it never ends in a cliff at the edge whose waves the transform would start on the far side too.
- `-SailingClassicWakeGrid`: the tier's fixed grid, as before (A/B stills).
- Test `SailingSim.Visual.WakeGridAhead`.
