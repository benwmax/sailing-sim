# Shore wash: waves that reach the bank

## Wind at the marina

Two existing settings control the wind details independently.

* `club_details` puts a striped signal flag on the generated clubhouse
  flagpole and hangs 27 moving pennants on the three porch lines. The
  design is decorative. The pole and attachments use clubhouse coordinates,
  orientation and ground height. The porch reduces the wind load most
  when the club is upwind. Rebuild pre-existing marina tiles once with
  `WorldKitLibrary.bake_marina` to remove the old rigid pennants.
* `moored_detail` enables backstay burgees on variants 2 and 4 and animated
  covers, halyards and tents. Boat space comes from each variant's sockets.
  Run `bash scripts/make-moored.sh` to regenerate attachments and meshes,
  then rebuild the editor for the updated `MooringPoints.inl`. The same
  assets work in all enabled marinas. No sailing meshes are changed.
* The game samples the local wind at the club and each berth on the render
  clock. Flags use strips with fixed segment length. The moored canvas
  material reads wind load and phase from instance floats 16–18. UV0 stores
  travel in centimetres and phase along the panel. Straps, tent ridge,
  stitched ribs and halyard ends have zero travel. UV1 keeps the existing
  packed material index. The cloth response is visual only.
* Check `SailingSim.Visual.MarinaWind` and `SailingSim.Visual.MooringMotion`.
  Compare calm and breezy conditions from the same fixed camera. Check
  both sides of the flag and the tent's attachments.

## Moored sailboats

Set top-level `"moored_detail": true` in a lake's `.marina.json` to use the
fitted covers, rigging and gelcoat palette. This setting works independently
of dock furniture. The marina selects meshes at load time, so changing the
flag needs no tile bake. The default is off. RayHubbard opts in.

* The J/22, Catalina 22 and Catalina 30 each have six instanced
  `SM_<class>_Moored` variants. A missing variant falls back to the matching
  `Berthed` mesh. Player boats retain the original assets.
* The palette is assigned by slip ID with adjacent and opposite slips
  checked for duplicate finishes. Boats moored alongside piers use a stable
  position seed. These visual choices do not change occupancy or handling.
* Run `bash scripts/make-moored.sh` when the shapes change. This builds class
  references and the optional meshes in `Artifacts/moored` and imports only
  the latter. Pass `--no-import` for a Blender-only preview. Reuse the
  generated assets across lakes. Check `SailingSim.Visual.SlipWear` and
  inspect the boom, foredeck, and rail attachments at sailing height.
* The same flag enables motion. Keep the split meshes and generated
  `Source/SailingSim/Private/MooringPoints.inl` together. Rebuild the editor
  after changing the generated points. Each boat samples local wind, wave
  height and slope on the render clock. Its hull and rig move together.
  The fenders pivot at the exported eyes. Visual line sag responds to the
  distance between the rail and the fixed dock end. This leaves player
  physics and marina collision unchanged.
* Standard 7.3 m fingers at 3.6 m spacing use the detailed hitch meshes.
  Other layouts route the line ends directly to generated cleat locations.
  The open end of each row omits the line to the missing finger.
  Alongside cruisers use the pier side and deck height from the layout.
* Line geometry stops at 35 m. Hull motion fades between 32 and 65 m.
  Within 24 m, rolling hulls contribute short ripple trains through the
  V4 water-touch table after wildlife. Classic water keeps hull movement
  without these normal effects. Low quality keeps the slips empty.
* Run `SailingSim.Visual.MooringMotion` for repeatable motion and tension
  checks. Inspect with a fixed camera over several seconds in a breeze.

## Activity on docks and piers

Set top-level `"dock_life": true` in a lake's `.marina.json` to enable the
dockside kit independently of the clubhouse and lawn. Rebuild the marina
tiles with `WorldKitLibrary.bake_marina` and save the changed meshes after
changing the flag or layout. If a site has no tile bake, it uses the same
placement code at runtime. Existing lakes default to off.

* `DockLife::Visit` in `Source/SailingSim/Private/DockLife.h` locates gear
  and sailors from one plan in local metres. Rows need at least 1.76 m of
  width and 3.4 m between fingers. Up to four groups sit along each row,
  one every six bays. The home berth and its immediate neighbours stay clear.
* Fixed piers and walks need at least 1.95 m of width. Up to three groups
  per segment start at 14 m and repeat every 32 m. Placement skips nearby
  gangway landings, short runs and structures replaced by scans.
* Carts, tool chests, bags, coils, folded covers and rail towels share the
  marina material sections. Berthed boats use the existing tented cover
  and flaked mainsail variants with adjacent slip variation.
* High and Ultra add up to eight sailors per marina in placement order.
  They use the lightweight crew skeleton, hand targets and idle motion.
  Animation updates only while rendered and the figures cull at 155 m.
  This scenery does not participate in navigation or collision.

Check any additional site-specific ladders and custom fittings visually.
Run `SailingSim.Lake.MarinaActivity` and `SailingSim.Visual.SlipWear` when
changing the placement rules.

## Waterfront buildings and club grounds

Set the top-level `"club_details": true` in a lake's `.marina.json` to use the
finished clubhouse, pool deck and nearby residential trim. Omit it to retain
the original kit. RayHubbard is the first enabled lake. The renderer uses
building kinds, centres, headings and sizes in metres. It does not look up
Rush Creek IDs or change dock collision.

* Orient the clubhouse ridge along local X with the porch facing +Y.
  The standard plan has an 18 m porch, a rear door at X = −11 m and a
  parking entrance on +X. Use a footprint at least 24 × 10 m and check
  setbacks for the picnic lawn and paths. For a different floor plan,
  adjust the door and porch layout in `BuildClubGrounds` and the matching
  trim, steps and planting gaps in `ClubDetails.h` together.
* Pool coping follows the water rectangle. Pools at least 9 × 4.8 m
  get parasols and loungers. Leave clear deck space at both short ends.
* Only full-detail houses within 175 m of a marina building get the extra
  window trim and seeded shutter variants.

When changing finishes, rebuild the shared house materials with
`MATERIALS_ONLY=build_house_kit_materials` in `scripts/make_materials.py`.
After enabling a site, run `WorldKitLibrary.bake_marina` and
`WorldKitLibrary.bake_houses` with the lake key and save changed tiles.
Check the entrances at ground level and the roof from sailing height.
The `SailingSim.Lake.MarinaDetails` test exercises both kit settings.

### Lawn, equipment and parking

Add `"club_grounds": true` alongside `"club_details": true` for the
furnished grounds. Leave it off for sites that only need the architecture.
The parts in `ClubGrounds.h` use the building's coordinate frame in metres.
For another standard plan, check these clearances before baking.

* The kayak rack sits 6.45 m past the parking end wall, opposite the
  first few parking spaces. Allow a 5 m run parallel to that wall.
* Five cars occupy spaces 1, 3, 4, 6 and 8 in the existing eight-stall row.
  Their positions follow the stall centre, spacing and terrain height.
* The DOCKS sign assumes the approach leads left toward the docks.
  Check the direction and adjust the arrow or lettering for other layouts.
* The three borders use the same endpoints for the masonry and High/Ultra
  plants. Check these against trees, roads and site-specific structures.

The terrain uses UV0.x above 1 only inside a fully mown club lawn. The
first extra unit controls lawn variation and the second controls traffic
wear. Other terrain retains its original 0–1 mowing mask. The lawn shader
uses the existing grass scans and noise. The low-quality terrain fallback
does not show the new wear. If the plan changes, update the walking routes
in `FMownSource::LawnDetail` to match. Regenerate `M_Ground.hlsl` from
`Tools/envloop/ground/ground_hlsl.py` after shader edits, update `M_Ground`
with `GROUND_SHADER_ONLY=1` in `scripts/import_ground.py`, and bake the
marina tiles after geometry edits. No additional physics obstacles are needed.

## Connecting the bank to inland trees

In a lake's `.marina.json`, set `grove_cover` and `shrub_cover` inside `shore_habitat`. Both are probabilities from 0 to 1 and default to zero. Rush Creek uses 0.73 and 0.86. The first controls additional regional trees, the second controls shrubs, saplings and grass at the margins. The earlier `understory` field controls the smaller ferns and grass growing on the bank itself.

High and Ultra select groups within `reach_m` of the marina bounds. Elevations are relative to normal pool so seasonal drawdown leaves trees on land. Tilted banks need water downhill and higher land inland. Stable site keys, separation between groups and structure clearances keep views open. The terrain material transitions from lawn to rough grass at each centre. Each marina has a budget of 80 groups with up to three trees and 35 smaller plants per group.

Trees use `TreeRegionFor` and the lake's existing species mix. Check the shared holly, dogwood, coralberry, elm and cedar set before enabling shrubs in a new biome. To rebuild the close canopy after the leaf atlas is imported, run `scripts/make_materials.py` in Unreal with `MATERIALS_ONLY=build_grove_crown`. The material applies to near trees throughout a location with generated grove trees. The middle and distant trees retain their opaque crowns.

## Natural banks at marinas

Set the optional fields below in the lake's `shore_habitat` object in `<Lake>.marina.json`. These examples use Rush Creek values. Each setting ranges from 0 to 1 and defaults to zero.

| Field | Example | Placement |
| --- | --- | --- |
| `rooted_cuts` | 0.64 | Scalloped clay ledges with branching roots on sloping ground 27–92 cm above normal pool |
| `driftwood` | 0.54 | Scanned trunks aligned with the local contour near the water, at least 6.8 m apart |
| `understory` | 0.78 | Short grass along the lips of cuts and groups of grass and ferns above the strand line |

These weights select candidate sites. Spacing, terrain and budgets determine the resulting density. Use `reach_m` to bound the search around the marina and `bank_top_m` to limit planting height. Check both close views and a wider view at normal pool. Use low water to verify the pieces remain at their original locations. Keep the regional ground material, tree bark material and scanned plants and trunks available in the project. The High and Ultra paths build visual geometry only. Unconfigured locations retain their previous shore dressing.

## Reusing the rock and bank geometry

For a marina, add these optional settings inside `shore_habitat` in the lake's `.marina.json`. Rush Creek uses the values below.

| Setting | Value | Effect |
| --- | --- | --- |
| `armour_m` | 0.87 | Nominal rock size in metres, from 0.45 to 1.6. The generated breakwater follows each line's width and height. |
| `shingle_cover` | 0.82 | Fraction of selected habitat patches receiving fine gravel or low grass. Set `stone_cover` and `grass_cover` to select those patches. |

Omit both to keep existing geometry. High and Ultra use six instanced Rock Moss Set 01 scans from the shore kit. The breakwater falls back to procedural rock if a scan or its material is missing. Replacement structures retain priority. These are visual instances without collision.

The ground pack's `bank_weathering` controls the gravel and silt blend. Regenerate `M_Ground.hlsl` with `Tools/envloop/ground/ground_hlsl.py` for the desired pack. Run `scripts/import_ground.py` in Unreal with `GROUND_SHADER_ONLY=1` to update the existing ground shader and build `M_BankStone` after importing the shore scans. The stone material uses the shared water level, wave height and rain parameters.

## Enabling shoreline interaction at another lake

Add an optional top-level field to the lake generator and its exported JSON. These are the Ray Hubbard settings.

```json
{
  "shore_water": {
    "bank_wash": 0.88,
    "bed_clarity": 0.72,
    "dock_shelter": 0.9,
    "rock_turbulence": 0.95
  }
}
```

Each control ranges from zero to one. Start with bank wash and clarity using the lake's terrain depths. Check the shallowest bank in both light and strong wind. For dock shelter and rock turbulence, supply marina obstacle lines for docks, moored boats and breakwaters. Individual decorative meshes do not automatically create contact zones.

High and Ultra use this profile with Water V4. Omitting the profile retains the previous rendering. The local contact texture refreshes with the shore depth field and keeps the original bed separate from obstacles. The wave solver still receives the same depths. Use `-SailingClassicShore` to compare against the older fixed wet band with moving wash disabled.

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
