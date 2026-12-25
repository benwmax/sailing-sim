# Miami to Bimini

![Passage from Miami across the Florida Straits to North Bimini](miami-bimini.png)

In the full build, choose **Free Sail → Miami to Bimini → Passage**. The five marks run
43.17 nautical miles from off Fowey Rocks to open water west of Alice Town.
The final leg starts off North Bimini and runs 1.55 nm northeast.
Free sailing also offers Mid-Straits, west of Bimini, Government Cut, Dinner Key, West of Alice Town and North Bimini guest pier.
For a development launch at the first mark use `-SailingSlice=0 -SailingWorld=MiamiBimini -SailingLaunch=0`.

## Voyage planner

In **Free Sail**, open **Chart** from the game menu (Tab). The planner works on charted worlds.
The separate Passage mode keeps the original marked course.

1. Start at **West of Alice Town**. Choose **Nassau guest pier** with the destination arrows
   (or the bracket keys) and press **Add destination** (V). Add Staniel Cay and George Town the same way.
2. Choose **Fit route** (F), then pan and zoom to inspect the course. To add your own waypoint at the end, place the chart
   crosshair and choose **+ Crosshair** (Insert). For a detour, undo the unstarted destination,
   add the waypoint first and select the destination again.
3. **Boat** selects the current boat's reference polar. The speed shown is a beam reach in
   12 kn of wind. **−1 kn** and **+1 kn** switch to a manual target and scale the same polar.
   Older checkpoints retain their manual speed until you select **Boat**. **ETA** is the last
   stop's arrival on the simulator's local clock, with a day suffix after midnight.
4. **Find leg** centres the next mark. Orange shows the current leg, blue shows future legs
   and grey shows the completed track between marks. Sail within 50 m to advance. Closely spaced turns use a smaller circle.
5. To continue later, start Free Sail in the same world, open Chart and choose **Resume** (R).
   The boat returns to the saved position and heading at rest. The current session supplies the boat,
   weather, time and fuel. Dock lines and sail trim are not restored. A shallower checkpoint
   than the current boat can use is refused. Choose **Clear** twice to delete the plan and start over.

### Departure, sailing turns and helm assistance

**Best departure** (N) compares leaving now with leaving after each full hour of waiting
through the next 24 simulated hours. It ranks arrival at the final destination including the wait,
then checks clearance on the existing route at the proposed times. While waiting, it checks the tide
at your current position every five simulated minutes and rules out departures
after a loss of keel clearance. It assumes you can hold that position. It leaves the clock, route and boat unchanged.
The normal ETA still assumes an immediate start.

On new legs over 900 m the planner tries opposite sailing angles if the target lies too far
upwind or downwind. It compares clear turning orders using the forecast and the selected boat's
speed table. If a rock or shoal blocks the preferred turn, it tries the opposite side.
The chart labels accepted manoeuvres **Tack** and **Gybe**. If the alternatives
do not clear the chart and tide checks, or the 64-mark limit leaves no room, the original
route remains. You may still need to tack manually, particularly as wind changes.

**Toggle pilot** (H on the chart) switches on steering toward the active mark in Free Sail.
Use GPS, cast off first and put the engine in neutral. The pilot corrects for current using
the boat's speed through water. Steer manually to disengage. It also releases the helm on
arrival, reset, loss of GPS, inadequate clearance under the keel or an unmanageable current.
The pilot stays off when loading a checkpoint. It does not trim sails, manage speed, avoid
traffic or dock. Keep watch and take over before close manoeuvres. Square rigs are excluded.

### Automatic routing

Both **Add destination** and **+ Crosshair** check the new leg on a background worker.
Wait for the new marks before adding the next stop. **Undo** removes the last unstarted
group including its generated turns. The planner retains the previous voyage if it cannot
find a path within the search limits or 64-mark cap. Try shorter legs via open water.

The planner starts with the existing approaches between Off Fowey Rocks, West of Alice Town,
Nassau, Staniel Cay and George Town when close to one of those endpoints. Elsewhere it starts
with the direct course. It samples depth at intervals of up to 8 m, allowing for draft plus
0.6 m under the keel at the predicted water level. It buffers charted coastlines, docks, rocks, wrecks and other hazards.
In the Bahamas it adds up to a metre of clearance for modelled coral using the same reef
coverage as the water renderer. This synthetic field cannot identify real reefs.

A bounded A* search looks for detours around blocked segments and favours greater clearance
on shallow approaches. It checks shortcuts before removing unnecessary turns. The worker
reads its own terrain tiles so planning across the banks leaves the live scene in place.
Choose **Check** (K) after a delay, overnight stay, boat change or speed adjustment.
It checks from your current position to the next mark and along the remaining legs.
It reports the first failing leg without changing the saved route. If the boat has moved
since the last check, run it again. Review the chart before continuing.
Small features may be missing from the data and narrow passes may be missed. Check tides,
bridge clearance, manoeuvring room, traffic and all turns yourself. Existing saved legs are
not automatically recalculated for a change of boat or tide. This is simulator guidance only.

### Tide, current and boat performance

The planner samples the simulated weather and current at most ten minutes or one nautical mile
apart, and at each turn. It interpolates reference speeds by wind strength and angle. When the
course calls for tacking or gybing outside the table, it estimates progress along the desired
track. Plain-sail data takes priority. Where the only data uses a spinnaker or gennaker, the
estimate assumes that sail. Some fleet tables are estimates. Strong wind and rain reduce speed.

The projected speed over ground accounts for set along and across the track, including the Gulf
Stream where modelled. **Current correction** is the predicted offset for the active leg in
degrees, positive to starboard. If wind or current prevents progress, the estimate waits at
that position and samples again. Tidal routes require an arrival inside the seven-day horizon.
The estimate refreshes each simulated minute and on leg changes. It excludes port stays,
terrain shelter and time lost during turns. The helm defaults to manual control.

**Arrival tide** is water level above chart datum at the final stop. Routing estimates the tide
along the proposed leg, then checks detours again at their predicted passage times. The check
interpolates between forecast samples and retains the lowest sampled tide during a wait.
Dry land and missing terrain stay blocked even at high tide. The Bahamas use the Virginia Key
proxy, so local differences between harbours are not modelled. Only the original Straits
crossing has the Gulf Stream field.

There is one checkpoint per profile and world, beside the profile file, for example
`Saved/SaveGames/profile.voyage-MiamiBimini.json`. It stores map coordinates in the world's
frame, the ordered marks, the active leg and planning speed. Edits, mark arrivals, a 30-second
simulation timer and leaving the session trigger writes.

## Guest piers and services

In **Free Sail → Miami to Bimini**, pick a guest pier to start offshore
under sail. All seven can be reached without reloading the world.

| Launch | Stop | Approach side |
| --- | --- | --- |
| 6 | North Bimini | Northeast, facing the channel |
| 7 | Alice Town | West |
| 8 | South Bimini | West |
| 9 | Gun Cay | West |
| 10 | Nassau | East |
| 11 | Staniel Cay | West |
| 12 | George Town | East |

The six added landings are fictional T-shaped piers. Each has a lit
walkway, a covered service counter and a 96 m docking face. Their shapes
appear on the simulator chart. See the [Bahamas extension](bahamas.md) for terrain sources,
coverage and limits beyond Bimini.

**Fuel.** In this world a powered player boat starts with a full tank on
reset. The simplified tank lasts twelve hours at full throttle. Consumption
scales with throttle, including reverse. When empty the engine loses thrust
and the sails remain available. The navigation panel shows fuel while
motoring, while tied up and below 15%. Use **Engine neutral** (default
**0**) while tied up to refill. The log records the amount added.

**Overnight.** Press **Y** while tied up and press it again within six
simulation seconds to confirm. Before 07:00 this advances to the same
morning. From 07:00 onward it advances to the following morning. The
simulator checks tide extremes against the draft at the boat's position
and declines a stay with less than 25 cm of clearance. The whole world uses the
Virginia Key tide proxy. The calendar, weather preset, sun and water level
update together. The hull stays secured and the engine consumes no fuel.
The skip does not run hours of physics or traffic. Fuel and the overnight
state are local to the current session.

## Docking at North Bimini

Choose **Free Sail → Miami to Bimini → North Bimini guest pier** in the J/22.
Use Medium or higher for the detailed pier, moored boats and lamps. Launch 6
starts under sail about 21 m off the long pier, on the channel side. The
occupied finger docks are on the opposite side. This stop is independent of
the passage finish off Alice Town.

Come alongside in either direction. Keep the hull within about 20 degrees
of parallel and slow to 1.5 kn or less over ground. The navigation panel
shows the bound control once bow and stern can each reach a different
pier cleat within 3.5 m. Press **Dock lines** (default **F** or right stick
click) to secure both lines, stow the sails and put the engine in neutral.
Press again to release both lines and raise the sails. The boat stays
under physics throughout. Lines stretch under load and the pier moves
relative to the hull with the tide.

Warm lamps on the island piers come on during twilight. Halyards sound
from two locations along the marina as the wind rises. Daytime gull calls
fade out at dusk and diminish in rain.

For a repeatable development start alongside, use
`-SailingSlice=0 -SailingWorld=MiamiBimini -SailingStartAt=3018.89,94510.93,308.77 -SailingGuestStart`.
Add `-SailingCastOffAt=6,0.25` to release after six simulation seconds.

## Arriving west of Alice Town

Try **Free Sail → Miami to Bimini → West of Alice Town** in the J/22 for a short start
inside the finish circle. In development builds the launch number is 5. Open the chart
(default **M**) and zoom in. The teal circle marks a 120 m game objective. Crossing it
after the preceding marks completes the passage. Anchoring is optional.

Slow below 1.5 kn over ground in the circle and press **Dock lines** (default **F**
or right stick click). The sails come down and the engine goes to neutral. Press again
to weigh anchor. The game uses a fixed seabed attachment and a stretchy line from
the bow, five times the vertical distance at deployment. The hull can drift and swing
until the line takes load. The simulation omits bottom type, dragging and chain dynamics.

The Bimini bake uses band 4 NOAA ENC rock, obstruction and wreck geometry. Magenta
crosses and outlines mark these features on the close-up chart. Unknown depths stay
unknown. Symbols do not create collision geometry. The finish is an exposed roadstead
in about 4.4 m of modelled water at datum, outside the harbour. It is a simulator
destination only. The underlying chart is too coarse to model the harbour entrance reliably.

## Island and water rendering

The Bimini terrain worker builds vegetation and waterfront structures with each
10 m terrain chunk. Outside the village, a fixed 20 m lattice in map metres keeps
placement stable across reloads. Palms have tapered trunks and arching fronds. On Medium and
higher, nearby broadleaf trees and shrubs use a second mesh section per wooded
chunk. Two-sided sprays use the existing M_TreeLeaves material and its leaf
and normal atlases. The textures approximate local foliage. Low and distant
chunks retain opaque crowns. Both sections are evicted together.

Alice Town mixes hipped and gabled cottages, two-storey galleries and flat-roofed
shops with awnings. The roof profile is chosen before detail is reduced so the
silhouette persists at the intermediate level. These buildings are illustrative
scenery with no surveyed footprints, interiors or collision.

The regional pack has no local street survey. Alice Town uses illustrative
24 m frontages and 28 m rows aligned with the island. Streets, shared paths
and lots follow the same bends. Cross streets and footpaths join rows where
the terrain permits. Each segment belongs to the chunk containing its midpoint.
Near and intermediate detail draw the network. At close range on Medium and
higher, garden walks meet the frontage and separate parking bays use the existing
car and pickup meshes. Parked vehicles are instanced per chunk and removed on
detail changes and eviction. Beach skiffs are hauled out on dry lots. These
vehicles and boats have no collision or traffic simulation.

The close shoreline uses a five-sample binomial kernel along each axis near
the transition between flat land and shallow sand. The rendered nodes can
drop by up to 64 cm or rise by up to 38 cm. A three-by-three subdivision of
waterline cells reduces visible triangle diagonals. This can shift the visible
edge of the beach. Terrain queries, the chart and grounding still use the
original data.

On Medium and higher the nearest chunks add paving from the steps through an
opening in a hedge or rail fence. Benches face the water, with striped parasols
at shops and on some open beach lots. Clumps of beach grass use the dry upper
beach. Small features sample the rendered terrain triangles within their chunk
and use the terrain height query beyond its edge. The cottage or beach lot owns
its landscaping, so moving the camera never creates a second copy. Separate
random streams keep existing trees and buildings in place. Low omits these
details. All of the furniture is decorative.

On Medium and higher the world kit uses the Bimini pier outlines and centrelines
for raised decks, timber supports, cleats and fenders. Heights, walkway widths and
fittings are illustrative. Low keeps the simple dock geometry.

On Medium and higher the long pier at North Bimini also has a floating marina
on its bank side. The marina loads when its terrain is resident and leaves
when the terrain is evicted. The original chart supplies the pier alignment.
Finger pontoons, power pedestals, fenders, cleats, mooring lines and boats
are illustrative. Each occupied berth requires more than 1.35 m of simulated
depth at datum at nine points across its footprint.
Within 650 m of the pier bend, five water samples per boat
drive heave, pitch and roll. The hull, rig and deck ends of both lines move
together. Cleats stay fixed. The moored boats and pontoons remain scenery
without hull collisions. Tie up on the channel face of the fixed pier.

Light traffic adds one six-knot runabout and Busy adds two on a fictional
circuit on the channel side. They use the traffic pilot and moving collision
hulls. The circuit loads within 1.25 km, checks the lane and shoulders for
1.25 m of water, and retires beyond 1.55 km. Nearby tender wakes use the
same Kelvin wave field as the water surface and player boat. The response
is intentionally small. The pier does not model wave diffraction or shelter.

For a close look, launch with `-SailingSlice=0 -SailingWorld=MiamiBimini
-SailingStartAt=3053,94472,125 -SailingTraffic=2`. Compare with
`-SailingNoShipWakes` to isolate passing wakes or `-SailingTraffic=0`
to remove the moving vessels. The BiminiShore test checks a full circuit
and compares bow motion with the same wind waves and the wake switched on
and off.

The Straits mesh is built at datum because the terrain actor already follows
the tide. The 1 m shore texture samples the same filtered beach nodes at the
current tide. The local west beach uses the shore wave clock and travel-time
field for crest displacement, breaking white water and the foam that drains
behind it. M_Terrain uses the same clock to shade wet sand and foam left by
the receding wash. The extra breakers fade in calm conditions and toward the harbour.
It changes neither wave forces on the boat nor the water depth for grounding.
Run `Tools/envloop/shore-wash/check_shore_wash.py` for shader expression tests
and `SailingSim.Visual.ShoreWash` and `SailingSim.Lake.ShoreField` in Unreal.

The sea atlas stores a procedural reef mask in the blue channel beside short-wave
intensity. The mask favours the Bimini bank between 1.6 and 10 m deep. The shader
adds smaller patches in map space and fades them with distance and viewing angle.
Nearby seabed chunks also scatter low coral clusters in this habitat. These are
visual details only. They do not establish coral locations, affect navigation or
change the height grid used for grounding.

On Medium and higher, the Straits use the Single Layer Water material. The sea atlas
stores a depth blend in the unused green channel beside short-wave intensity. The
shader uses the 1 m shore texture near the boat and blends to the wider sea grid as
the shore window ends. Both sample the same underlying bathymetry. Shallow colour
fades into offshore blue over 13 m of depth. The seabed darkens from 14 to 31 m and
is culled beyond 32 m. The swell mask still controls the waves independently.

Run `SailingSim.World.Streaming.BiminiShore` to check parking placement, shore height limits, deterministic placement, detail
reduction, mesh buffers, saltwater whitecaps and bottom coverage under the arrival mark.
After changing the water shader, rebuild the material and wake variants from the root.

```sh
MATERIALS_ONLY=build_water_v4 UnrealEditor-Cmd "$PWD/SailingSim.uproject" -run=pythonscript -script="$PWD/scripts/make_materials.py" -unattended -nullrhi
```

To inspect the island in a development game, use the following arguments.

```text
-SailingSlice=0 -SailingWorld=MiamiBimini -SailingStartAt=766,93728,10 -SailingHour=13 -SailingCapture=Tripod -SailingTripod=129,67,66 -SailingCaptureAbsolute -SailingCaptureBearing=238 -SailingBench=6 -SailingShot=bimini-preview
```

## What the crossing exercises

Miami and Bimini use 10 m grids. The Straits use a 200 m grid. Each pack keeps its own
projection. A sparse manifest maps 6.4 km destination tiles to overlapping packs.
A worker converts a lattice of points through latitude and longitude, interpolates the
source coordinates and samples the nearby blocks. The finer coastline takes priority
in shallow water. Offshore depths blend over a kilometre where the grids overlap.

The boat can change its local coordinate frame independently of terrain boundaries.
This route still uses one Miami-based grid for placing scenery and indexing destination
tiles. A global index and loading chart features by region remain future work.

Run `SailingSim.World.Streaming.Straits` in Unreal automation. It samples the track
both ways every 50 m or less, waits for streaming and probes J/22 grounding at each step.
It checks the return depth, terrain eviction, frame transitions and the original launches. The `SailingSim.World.Streaming.IslandPorts` test covers the added launches and both docking directions.
It also loads the hazard chart and tests the anchor under an imposed current for three minutes.
It does not measure live frame times or simulate a continuous sail.

## Florida Current

Choose the Mid-Straits launch to see the current immediately. With GPS on and a passage
mark active, the waypoint panel shows a course through the water in magnetic degrees.
It balances the current at the boat using the present speed through the water. It assumes
that course is sailable, ignores leeway and updates as the local flow changes. The time
estimate uses velocity toward the mark. A boat making no progress gets no arrival estimate.

The regional bake samples the finest available depth every 400 m. The model follows the
smoothed centreline between the 100 m contours and places the core a quarter of the way
across from Florida. The current falls off more sharply to the west and fades to zero at
grid samples shallower than 10 m. The shape and placement are approximations. The 1.58 m/s
peak uses the mean core velocity in [Archer et al., section 3.1](https://repository.library.noaa.gov/view/noaa/49908/noaa_49908_DS1.pdf).
This is a steady scenario. It omits meanders, eddies, seasonal changes and live observations.

The SSOC v1 file stores grid dimensions, spacing and origin followed by signed north/east
velocities in mm/s. Physics interpolates between samples and adds tidal flow where available.
The field stays in the passage grid across origin changes. Run
`SailingSim.World.Streaming.FloridaCurrent` for the core, bay, steering and drift tests.

## Data and limits

NOAA ENC provides chart features and depths, USGS 3DEP supplies Miami elevation and
NOAA CO-OPS Virginia Key supplies the tide proxy. Bimini has flat land and approximate
reef and harbour coverage. Grid spacing does not establish sounding accuracy. Use only in the simulator.

## Rebuild from the repository root

Use the coast Python environment. The fetch step reuses cached inputs. Refreshing
charts can change reference depths, so check those against the source before updating tests.

```sh
Tools/venv/bin/python -I Tools/coast/fetch_miami_bimini.py
Tools/venv/bin/python Tools/coast/build_coast.py MiamiBiscayne
Tools/venv/bin/python Tools/coast/build_coast.py FloridaStraits
Tools/venv/bin/python Tools/coast/build_coast.py Bimini
Tools/venv/bin/python -I Tools/coast/build_bahamas.py
Tools/venv/bin/python Tools/coast/compose_world.py MiamiBimini
Tools/venv/bin/python Tools/coast/miami_map.py Artifacts/ui
```

Import the PNGs with the Unreal Python commandlet from the project root.

```sh
UnrealEditor-Cmd "$PWD/SailingSim.uproject" -run=pythonscript -script="$PWD/scripts/import_ui_art.py" -unattended -nullrhi
```

Keep the seven `.region.tiles` files, `MiamiBimini.stream`, JSON metadata, chart and region manifest
together under `Content/TerrainData`. The individual member height grids are build inputs.
