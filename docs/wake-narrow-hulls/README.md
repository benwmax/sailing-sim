# The water behind a Hobie 16's sterns

The PC's stills of the rebuilt Hobie 16 from astern (inputs branch, `Inputs/pr830/pc-7353ba53/stern2/`) showed the water
behind each hull drawn as flat, straight-edged facets fanning back from the transom, with blocky white streaks in them.
The old Hobie model showed the same.

## What it was

The PC's switches (`Inputs/pr830/pc-7353ba53/stern-ab/`) ruled out the boat, the spray, the hull clip, the foam grid and
the bow wave; only `-SailingClassicWater` (no wake grid) removed both, and `-SailingHideBoat` kept both.

The wake grid (`FWakeGrid`) presses each hull on the water as a pressure, softened over a cell, on 0.25 m cells on High
and Ultra. A Hobie's hull is 0.36 m wide at the waterline and a deep V, under two cells: her pressure is a narrow spike
the grid can't carry, so her wake had a lot of waves at the grid's own scale. A standalone port of the step
(`wake_port.py`, numpy, the Hobie's drawn sections from `Hobie16HullData.inl`, 5 m/s):

| | energy past half the grid's shortest wave | open water foaming each step | second difference / slope |
| --- | --- | --- | --- |
| Hobie 16, softened once (before) | 7.4% | 1.08 m² | 0.40 |
| Hobie 16, softened twice (now) | 1.7% | 0.25 m² | 0.25 |
| J/22-sized hull, before | 0.4% | | 0.11 |
| J/22-sized hull, now | 0.07% | | 0.06 |

M_WaterV4 samples the grid bilinearly, so waves two or three cells long show as flat planes with creases between them:
the facets. They move the surface fast, so the foam rule (`kFoamRate`) whitened them in cell-sized blocks: the streaks.
The old formula hull was as narrow (the same 8% of its pressure past half the grid's shortest wave), so it showed too.

## The change

`FWakeGrid::StepOnce` softens the pressure once more, row by row and column by column (with the pass before it, a 5x5
binomial), within reach of a narrow hull: one under three cells across at its widest (`FWakeGrid::IsNarrow`, the stand-in
`MaxHalfBeam`; only the Hobie 16's, on High and Medium). The reach is her length plus 2 m from her origin, where her
pressure is long gone, so the switch leaves no seam. The Hobie's biggest wave, mostly the grid-scale spike beside each
hull, goes from 7.3 to 5.5 cm in the port.

Every other boat keeps the one pass. A first try softened every hull twice: a J/22-sized hull's biggest wave moved only 2%
in the port, but on the Mac the J/22's bow wave lost the white along her side (`SailingSim.Visual.BowCrest`).

## Tests

`SailingSim.Visual.WakeNarrowHulls`: the Hobie 16 at 5 m/s, second difference over slope under 0.33 and a wake of a few
centimetres. The other wake tests (`WakeGrid`, `BowCrest`, `WakeFold`, `WakeGridShip`) hold the J/22's and the ships'.
