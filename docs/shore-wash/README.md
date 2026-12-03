# Shore wash: waves that reach the bank

Bean, Dec 2 2026: "there are no waves lapping at the shore, the water just meets the shore and stops."
Plan: the Claude Doc "Shoreline wave action plan". Moving sketch of the maths: the "Shoreline Motion Preview" artifact
(source kept in the project files as `shoreline-waves/shoreline-motion-preview.html`).

## Step 1 (this page): the shore field. Code only, nothing drawn changes

`M_WaterV4` flattens every wave in the last 0.6 m of depth and draws a foam line that pulses in place. Nothing travels to
the bank, because the water has no idea where the bank is or which way it faces: the shore map held one number a cell,
the depth.

The shore map now holds four floats a cell (`AWaterSurface::BuildShoreField`, built on the same worker, right after
`BuildShoreDepth`):

| Channel | What | Used by |
| --- | --- | --- |
| R | depth, m (0 on land), exactly as before | everything that read the map before |
| G | seconds a wave takes from here to the waterline | step 2: the wave train's phase |
| B, A | the unit direction that wave travels (north, east) | step 2: the wave train's slope |

`Sailing::FShoreTravel` (`ShoreWash.h`, plain C++) solves the time by fast sweeping from the waterline out, with the
shallow-water speed `sqrt(g d)`. Lines of equal time are the crests, so they bend to the ground without being told to:
they lag over a shelf, lead off a steep bank and close round a rock. Three limits keep it well behaved:

- under 8 cm the speed is held (a broken wave runs in as a bore; it does not slow to nothing);
- past 1.5 m the speed is held too, so the map does not depend on the day's wave period (the shore's wave train has
  faded out by then);
- a cell 5.5 cm deep or less counts as waterline, so the docks' stamps (5 cm at their edge) are lapped against as before.

Cost: 16 ms for 512 x 512 on one cloud core, on the worker that already builds the map, only when the map is rebuilt
(128 m of boat travel or 5 cm of level). The texture grows from 1 MB to 4 MB (`PF_A32B32G32R32F`, the format the hull clip
map already uses); it is uploaded only on a rebuild.

`Sailing::FShoreWash` holds the run-up itself for step 2: set-up and swash by Stockdon et al. 2006 from the wave height,
its period and the bank's slope, the fast-in slow-out stroke, and the depth a wave breaks in (McCowan's 0.78, after
Green's-law shoaling). The same formula gives 13 cm up a 1 in 10 bank for the lake's fresh-breeze chop (0.25 m at
2.2 s) and 0.6 m up a 1 in 20 beach for a 1 m swell at 8 s, which is the point: the ocean beaches later are the same
code with bigger inputs.

Tests: `SailingSim.Visual.ShoreTravel` (a plane bank against the sum of its cells' crossing times, a rock, open
water), `SailingSim.Visual.ShoreWash` (the run-up numbers and the stroke), `SailingSim.Lake.ShoreField` (the real map
at the club ramp: depth untouched, a time and a direction in the shallows).

Checked in the cloud: the header builds standalone with clang (`-Wall -Wextra -Werror -Wshadow`) and the numbers in
the tests are from that build. Not run here: the Unreal build and the automation tests (Mac and PC).

## Step 2 (next pull request, needs the label): what is drawn

The water reads the new channels for a wave train that travels to the bank with foam that moves with it; the bank
draws a sheet of water that runs up and drains, and a wet band that follows it. One switch turns it all off.
