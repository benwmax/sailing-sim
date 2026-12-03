# Shore wash: waves that reach the bank

Bean, Dec 2 2026: "there are no waves lapping at the shore, the water just meets the shore and stops."
Plan: the Claude Doc "Shoreline wave action plan". Moving sketch of the maths: the "Shoreline Motion Preview" artifact
(source kept in the project files as `shoreline-waves/shoreline-motion-preview.html`).

## Step 1: the shore field. Code only, nothing drawn changes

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

## Step 2: what is drawn (needs the label and the Mac's rebuilt materials)

Bean, Dec 3 2026: "i want to include this before dec 11 if possible", and the preview's defaults "look good" (foam 70,
the wet band dries in 12 s). This is the lake's version. An ocean beach's surf, a boat's wake washing ashore and the
shore's sound are later steps.

One wave clock drives everything, so the parts agree: `Sailing::FShoreWashDrive` (`ShoreWash.h`) counts waves at the
sea's period at the boat (the running sum of dt / period on the render clock, so the waves keep their place when the
period changes, and stop with the world in photo mode). `AWaterSurface` gives it to `M_WaterV4` as `ShoreWash` (clock in
cycles, period s, wave height m, on) and `ASailingEnvironment` to the banks as `MPC_World.ShoreWash`. The height is held
to 0.5 m and the period to 1.2 to 3.5 s: a lake's.

The HLSL is one text, `Tools/envloop/shore-wash/shore_wash.py`, pasted into each material's Custom node:

| Where | What it draws |
| --- | --- |
| `M_WaterV4`, pixels | The wave train: crests are lines of equal travel time (the shore map's G), so they bend to the bed. Each wave leans forward as it shoals, grows by Green's law to 0.78 of the depth, breaks and runs in as a bore that dies at the waterline. Its foam rides the broken crests (within three waves' travel of the line; it comes in with the wave height, full from 35 cm), and a thin wash lies at the waterline in step with the run-up. It replaces the foam line that pulsed where it stood. |
| `M_WaterV4`, vertices | The waterline itself rises and falls with each wave (0.4 of the level on a 1 in 10 bank), so the real water meets the sheet. |
| `M_Ground` and `M_ShoreEdge` | The sheet of water each wave sends up the bank (Stockdon's set-up and swash for a 1 in 10 bank, each wave its own size, fast in and slow out), a thin foam line at the edge of the water running in and a little lace behind it, and the band the last three waves wetted, drying from its top in 12 s. On a face steeper than about 40 degrees there is no sheet: the water only rises and falls. The fixed wet band above stays at 45% as the damp ground. |

Why the pixels and the banks draw it: the water mesh is half a metre to eight metres a vertex, too coarse for a wave
train two to four metres long or a sheet a metre wide.

Choices that keep it out of trouble:

- Along the shore each wave arrives a little early or late and each has its own size. Both are smooth sines on a 64 m
  tile, not hashed noise: the water and the bank are different materials and must read the same number at the same
  place (a hash that differs by one bit would tear the sheet from its wave).
- The wave sizes repeat every 1,024 waves, and the clock wraps there, so nothing jumps (about every 40 minutes, unseen).
- Before a pixel is too big for the wave, the train fades to flat water and its foam to the foam's mean; the foam's lace
  is the wash's soft bubble noise, not the foam texture (sailing-feedback #30's herringbone).
- A wet sheet keeps its gloss only on near-flat ground (feedback #29's cream glow on sloping wet banks).
- The sheet's level is one number along a shore (the run-up on a 1 in 10 bank, as the water's own rise), not each
  pixel's. The first stills (PC, Dec 3, `Inputs/pr876/pc-1befda3/`) had it follow the pixel's slope: a lidar bank's slope
  changes by the metre, the level with it, and the sheet broke into white and brown blocks. The cost: on a mud flat the
  same level reaches further than a real bore would (`FShoreWash` holds a flat's swash to a bore's reach; the banks
  can't until they can read a smooth slope, from the shore map or a vertex).
- The sheet is wet sand a little darker than the wet band (0.54 of dry), its foam a line a few centimetres wide at
  the moving edge. Lace at a third over a sheet 0.4 as dark as the sand read as camouflage (the same stills).
- Low (which draws `M_Water` and `M_Terrain`) and the garrigue's `M_Terrain` keep today's shore.

Off switch: `-SailingClassicShore` (the parameter's w is 0: the pulsing foam line and the fixed wet band, as before).
It is also off with `-SailingClassicWater`. `-SailingDebugShore` logs the wave clock, period and height the shore is
drawn with ("Shore wash: ..."), to read a still against: on a lee shore the sea at the boat is small and so is the wash.

Not chosen yet, to judge on the stills: how white the surf foam is on an ordinary day, the sheet's darkness and gloss,
and how the trains look round the docks (a dock's stamp in the shore map reads as a shallow, so waves turn toward it and
lap against it, as the old foam line did).

Checks without the engine (`python3 -I Tools/envloop/shore-wash/check_shore_wash.py`): the shader text, run on numpy by
`Tools/texloop/dock/hlsl_np.py`, gives `FShoreWash`'s numbers on eight reference rows to 5e-7 (the rows are in
`SailingSim.Visual.ShoreWash` too); the sheet is only where the ground is under the water's level; crests travel toward
the bank and the slope's sign is right; nothing is drawn with the wash off, with no waves or in deep water. The four
Custom node bodies (`V4_WPO`, `V4_SHADE`, `M_Ground`, `M_ShoreEdge`) were also compiled as functions with Slang's HLSL
front end in the cloud: a syntax and type check only. Not run here: Unreal's own shader compile, the build, the automation
tests, any frame in the game.

To rebuild on the Mac (after `scripts/build.sh`): `MATERIALS_ONLY=build_water_v4` for `make_materials.py` (it also adds
`MPC_World.ShoreWash`), `GROUND_MATERIAL_ONLY=1` for `import_ground.py`, and `scripts/make-shore-edges.sh
--material-only`. Then `scripts/test.sh SailingSim.Visual.Shore`, `SailingSim.Visual.WaveMatch` and the water and world
gates. Stills: `SCENES=docs/shore-wash/stills.csv OUT=<dir> scripts/capture-scenes.sh 8` (13 views at the env
stations with an onshore wind and the boat head to wind behind the camera, each beside `-SailingClassicShore`; a 5 m
view of something a metre wide wants 1:1 review). Views to judge: the club ramp and beach, the slip (docks), a clay cut bank and a mud flat, the bulkhead lots, a
calm day (nothing should show) and 20 kn; each with `-SailingClassicShore` beside it.
