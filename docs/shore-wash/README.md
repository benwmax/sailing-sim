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
| `M_WaterV4`, pixels | The wave train: crests are lines of equal travel time (the shore map's G), so they bend to the bed. Each wave leans forward as it shoals, grows by Green's law to 0.78 of the depth, breaks and runs in as a bore. Its foam is a narrow band of white water behind the bore's soft, wavering front (within three waves' travel of the line; it comes in with the wave height, full from 30 cm), and it reaches the waterline as the run-up starts. A wash lies at the water's edge in step with the run-up: full over the bank the water has climbed, gone a hand's depth out and within a metre or so of the waterline, and far off as wide as a pixel so the shore keeps a thin line that comes and goes. Both are a cover, drawn as lace: the foam texture's own bubble films (`T_FoamLace`'s R, the whitecaps' lace) at the caps' scale and at four times it, cut at a level the cover sets (a few threads when there is little, a net with white knots when there is a lot). It replaces the foam line that pulsed where it stood. |
| `M_WaterV4`, vertices | The water itself climbs the bank and drains with each wave: on the land beside the water (within about two cells of it) the surface rises by the whole level (Stockdon's set-up and swash for a 1 in 10 bank, each wave its own size, fast in and slow out), so the real surface meets the real ground where the level is. Over water it rises by 0.4 of it, gone by the depth the waves break in: round a dock or a piling the water only breathes. |
| `M_Ground` and `M_ShoreEdge` | What the water leaves: the band the last three waves wetted, drying from its top in 12 s; beads of bubbles along the water's edge; the lace a wave strands as it drains. No foam on a face steeper than about 40 degrees. The fixed wet band above stays at 45% as the damp ground. |

Why the pixels draw the train: the water mesh is half a metre to eight metres a vertex, too coarse for a wave train two
to four metres long. The run-up is the mesh's own: near the camera its vertices are half a metre apart; far off, where
they are metres apart, the rise is a blend between a vertex on land and one in the lake, and the bank's wet band and
beads (drawn per pixel at the true level) carry the edge.

Choices that keep it out of trouble:

- Along the shore each wave arrives a little early or late and each has its own size. Both are smooth sines on a 64 m
  tile, not hashed noise: the water and the bank are different materials and must read the same number at the same
  place (a hash that differs by one bit would tear the wet band from its wave).
- The wave sizes repeat every 1,024 waves, and the clock wraps there, so nothing jumps (about every 40 minutes, unseen).
- Before a pixel is too big for the wave, the train fades to flat water and its foam to the foam's mean; the foam's lace
  is the wash's soft bubble noise, not the foam texture (sailing-feedback #30's herringbone).
- The wet band keeps its gloss only on near-flat ground (feedback #29's cream glow on sloping wet banks).
- The level is one number along a shore (the run-up on a 1 in 10 bank), not each pixel's. The first stills (PC, Dec 3,
  `Inputs/pr876/pc-1befda3/`) had it follow the pixel's slope: a lidar bank's slope changes by the metre, the level with
  it, and the run-up broke into white and brown blocks. The cost: on a mud flat the same level reaches further than a
  real bore would (`FShoreWash` holds a flat's swash to a bore's reach; the banks can't until they can read a smooth
  slope, from the shore map or a vertex).
- The water that runs up the bank is the water: the surface's own rise, not ground drawn as a sheet. The first two cuts
  drew the sheet in the banks' materials (tinted ground under a foam line, the surface rising 0.4 of the way to meet
  it). On the game's stills (`Inputs/pr876/pc-05b654f4/`, `Inputs/pr876/mac-05b654f/`) the lace over it read as
  camouflage, then, thinned to a line, as a grey kerb laid along the waterline, the same width everywhere, beside a flat
  grey film on the water.
- The shore's foam is opaque lace or nothing, on one tone of its own. As the cover times the bubble noise it was a
  grey film (round 1, `mac-05b654f`), then a grey film with dark holes (round 2, `pc-9c88207a`): camouflage on the
  water both times, beside whitecaps that read as foam because they are white threads with clear gaps. A whitecap's
  tone (1 inside its mask, 0.5 beside it) also cut the film into hard-edged ovals at 20 kn. The wash keeps within a
  hand's depth of the edge (it reached 0.3 m of depth: a metre and more of film).
- Nothing in the foam has a hard edge along the shore map's cells: the bore's front is soft and wavers, its band is
  narrow, and the break depth fades in over half its depth. Round 2's bore (a hard front, a tail a fifth of a wave
  long, a cut-off in 7 cm of depth) drew flat wedges with straight sides.
- On Ray Hubbard's banks the water's edge hardly moves: the lidar bank is steep at the waterline, so a 10 cm run-up is
  a hand's width of ground. What reads as lapping is the foam: the band that runs in, the wash that comes and goes.
- The wash is tied to the waterline, not to the depth: it is there only where the map, read a cell away, is land
  or far shallower than here (and it widens with the pixel far off). By depth alone a shelf a few centimetres deep was
  white from side to side: the bulkhead lot on round 3's stills (`Inputs/pr876/pc-85dd5295/pair-bulkhead-05m`), a wide
  white band with dark holes. A slope taken from the map's differences would draw a second line at a shelf's outer lip.
  A dock's stamp (5 cm at its face) has no wash, only the bore's lace.
- The lace is the whitecaps' own: `T_FoamLace`'s bubble films through the caps' hex tiling (`FX_HEX`), cut by the cover,
  at 3.2 m a tile and at 12.8 m (cells half a metre wide whose films still show from a boat's length off). Rounds 3 to 5
  cut a web from the wash's value noise instead: along a beach's narrow line it read as lace, but on the bulkhead lot's
  wide shelf it was blotches with straight sides (the noise's 0.4 m lattice) at any cut
  (`Inputs/pr876/pc-02e73bef/`, `pc-cf2c6d5c/`). A lake's wavelets leave a net, never white water: the cut stops there
  under 0.2 m of wave height and reaches white water at 0.4 m.
- Only the land within about two cells of the water rises. The map says 0 for all land, so the whole level would flood
  a hollow or a low lot anywhere inland with every wave.
- Low (which draws `M_Water` and `M_Terrain`) and the garrigue's `M_Terrain` keep today's shore.

Off switch: `-SailingClassicShore` (the parameter's w is 0: the pulsing foam line and the fixed wet band, as before).
It is also off with `-SailingClassicWater`. `-SailingDebugShore` logs the wave clock, period and height the shore is
drawn with ("Shore wash: ..."), to read a still against: on a lee shore the sea at the boat is small and so is the wash.

Not chosen yet, to judge on the stills: how white the foam is on an ordinary day, how far the water's rise reads from a
boat's distance (the mesh is coarse there), and how the trains look round the docks (a dock's stamp in the shore map reads as a shallow, so waves turn toward it and
lap against it, as the old foam line did).

Checks without the engine (`python3 -I Tools/envloop/shore-wash/check_shore_wash.py`): the shader text, run on numpy by
`Tools/texloop/dock/hlsl_np.py`, gives `FShoreWash`'s numbers on eight reference rows to 5e-7 (the rows are in
`SailingSim.Visual.ShoreWash` too); the wet band is only where a wave has been and the banks' foam keeps to the water's
edge; crests and the bore's foam front travel toward the bank, the front reaches the waterline as the run-up starts and
the slope's sign is right; nothing is drawn with the wash off, with no waves or in deep water. The four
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
