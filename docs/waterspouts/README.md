# Waterspouts (storm plan O9, Dec 18 batch 7)

Bean, Dec 4 2026: "also water spouts". A warm, light day at sea where fair-weather waterspouts form under the cloud line
offshore, drift with it and die within a quarter of an hour. Brief: `/mnt/project-files/storm/dec18-briefs/batch7-waterspouts-ocean-grade.md`.

## Where they come from

- **Waterspout day** Conditions card (`SailSession.cpp`, id `Waterspout`): 10 kn from 110 deg gusting 14, 11:30, Aug 20,
  90 F, sky `ESailSky::Waterspouts` (the fair cumulus afternoon, `EWeatherPreset::AfternoonBreeze`). Open sea only
  (`bOceanOnly`, `SailCatalog::IsOceanWorld`), like the Ocean gale card; the Sky row offers Waterspouts on the sea and
  `FitConditionsToWorld` takes it off the lake. The card's text says what to do: sail at right angles to a spout's track.
- **`-SailingWaterspout=<bearing deg>,<distance m>[,<age s>]`**: one spout placed from the boat (true bearing), at that age
  (default 240 s, mature), drifting with the wind, no wander. For stills and the knockdown run; works on any world. It is
  placed once the player's boat exists and held at that bearing and distance from her for 5 s while she is put at her
  start (Dec 8: placed on the first frame, before the boat, it went to the map's origin and the Mac's stills showed none).
  The log line gives the boat's and the foot's map positions. The bearing is a compass bearing; to frame one behind the
  boat, stand the capture camera opposite: `-SailingCaptureAbsolute -SailingCaptureBearing=270` with `-SailingWaterspout=90,...`.
- **`-SailingDebugWaterspout`**: a `Waterspout look:` line a spout every 5 s (foot, distance from the camera, stage, age,
  funnel tip, spray ring, opacity and radius 30% up, mesh shown or hidden, foot and 30% up on screen) and the funnel three
  times as dense.
- Nowhere else: no card, no arg, no spouts.

## The physics (`Source/SailingPhysics/Public/Waterspout.h`)

- Life in Golden's (1974) five stages as shares of a 4 to 18 minute life: dark spot (0-8%), spiral (8-16%), spray ring
  (16-26%, the funnel lowering from the cloud), mature (26-80%), decay (80-100%: tilts, thins, unravels).
- Air: a Burgers-Rott vortex, 24-34 m/s (47-66 kn) at 1.12 core radii (core 6-11 m), times the stage's strength, a little
  inflow at the surface, faded out between 10 and 20 core radii. Measured on an 8 m, 28 m/s spout: 55 kn at 9 m, 35 kn at
  20 m, 17 kn at 40 m, 9 kn at 80 m, 3 kn at 120 m, nothing past 160 m.
- Spawner (`FWaterspoutSpawner`): on the card, about six an hour, the first within a minute, at most three at once, born
  1.5-3.5 km upwind of the boat and up to 1.5 km either side (never within 500 m), drifting downwind at 4-8 m/s. Seeded.
- `FWindField` adds the spouts' air in `VelocityAt` (sails, hull, spray, AI boats). **The vortex is separable**:
  `sailing.WaterspoutAir 0` or `-SailingWaterspoutAir=0` keeps it off the boats; the water's near wind map still draws it
  (`SceneVelocityAt`: the dark spot and spiral on the water).
- J/22 knockdown (standalone, 12 kn, beam reach): her own heel 8 deg; a spout passing 9 m off heels her about 26 deg,
  30 m off about 22, and she is back to her own heel within 30 s; 270 m off changes nothing. That is a hard heel, not
  flat: the gust lasts a few seconds as the spout drifts past. If Bean wants it harsher, `PeakWindMs` (the spawner's
  24-34 m/s) and the drift speed are the knobs.

## The look (`Source/SailingSim/Private/WaterspoutVisuals.cpp`, `M_Waterspout`)

- Each spout is a procedural tube round its bent axis (40 rings x 20 sides inside 3 km, 20 x 12 beyond and on Medium,
  drawn to 15 km), rebuilt each frame from `FunnelRadiusAt` / `FunnelOpacityAt`: a rope a few metres across at the foot,
  widening up to a collar under the cloud base, lowering from the cloud as it forms, fading into the cloud (no hard edge),
  wriggling, thinning and breaking up as it dies.
- A spray skirt at its foot: 20-40 m across, 8-20 m tall, densest at the water (section 1, `Skirt` = 1).
- `M_Waterspout` (`build_waterspout` in `make_materials.py`): lit translucent, two-sided, no shadow, out of ray tracing
  and distance fields; see-through face-on and dense where the wall is seen edge-on, spiral streaks wound round it
  turning with its spin; cloud grey funnel (`FunnelColor`), white spray (`SprayColor`), `Density` 0.7. Lit, so it takes
  the scene's light (and the limited lightning flash) like the rain.
- `-SailingNoWaterspoutLook` hides them (air and wind map stay).
- Translucency sort priority 0 (with the curtains, rain wall and spray in the storm briefs' draw order).

## Checks (Mac)

Material change: `MATERIALS_ONLY=build_waterspout scripts/make-content.sh` (or the editor Python), then build, tests
`SailingSim.Physics.Waterspout` (Profile, Stages, Look, FarField, Spawner, Knockdown), `SailingSim.UI`, `SailingSim.Save`,
`SailingSim.Visual.OceanGrade`. Stills on the Gulf (`-SailingWorld=Gulf`, 10 kn from 110, 11:30):

- stages: `-SailingWaterspout=90,2000,<age>` with age 30 (dark spot), 75 (spiral), 120 (spray ring), 300 (mature), 560
  (decay), camera toward the bearing;
- close: `-SailingWaterspout=90,500,300`; far: `-SailingWaterspout=90,6000,300`;
- the card through `-SailingUIScript` (Conditions screen with the card selected, Medium and High);
- J/22 through a spout's foot: `-SailingWaterspout=0,150,300 -SailingDemo` recorded, heel in the telemetry;
- cost: storm/sea view with and without `-SailingNoWaterspoutLook`, Medium first (it has 0.79 ms spare), then High.

## Mac, Dec 8

- 190edd9ff: the spout draws. 500 m: a pale grey column beside the boat with a wide spray skirt; 2 km: a thin column and a
  spray puff on the horizon (reads well); 6 km: a faint hairline. Age 75 s (dark spot) shows nothing, 120 s a small spray
  puff, 300 and 560 s the full funnel. Its foot drifts toward a camera downwind of it (6 m/s with the cloud).
- Since then: the funnel meets the sky's own lowest cloud base (`FCloudSky::Span`; 700 m only without a volumetric layer),
  so it no longer stops short of the clouds; a `Waterspout: held` line gives where it was left once the boat was at her start.
- Known: the dark spot (the first 8% of a life) is in the wind map only, and at its 12.5 m texels and 0.2 strength it does
  not show on the water. Real ones are faint too; left as it is.
- p906d/e (269c720c7): cost noise with a spout in frame (High 15.71 vs 15.67 ms, Medium 12.45 vs 12.54). At 6 km the rope's
  lower half drew as a dashed line, so the funnel is now held at 1.5 px wide and fades by as much instead (as rain does).
  The decay stills were mature: the arg stretched the life to keep any age mature. It now keeps the spout's own life
  (660 s for the arg's spout), stretched only when the age is past it, so ages 30/75/120/300/560 are dark spot, spiral,
  spray ring, mature and decay as listed.
- p906f: seen from the water looking up, the funnel reached the base and ended in blue sky (fair cumulus are scattered
  cells, none over it). Each live spout now paints its parent cloud into the weather map over the funnel's top
  (`FWeatherMap::ParentCells`: a building cell 600 m in radius, as tall as the field's largest); `SailingSim.Visual.SpoutParentCloud`.
  The sky cache's panorama takes up a new cell within its own refresh.


## First stages and decay (Dec 18 storm extra, Dec 11)

Bean chose "Put all four in" on Dec 11 (brief: `/mnt/project-files/storm/dec18-briefs/extra-waterspout-first-stages.md`).
On #906 only two pictures could be told apart from a boat, a spray ring and a funnel: the dark spot and spiral were flat
marks seen edge-on (and below the wind map's 12.5 m cells), and the Mac's "decay" still (560 s of 660, life share 0.85) was
early in a decay packed into the last tenth. The drawn look by stage is now `WaterspoutLook.h` (`SpoutLook::*`, plain C++);
the air the boats feel (`FWaterspout::Strength`, `AirAt`, its axis) is untouched.

- **Forming** (dark spot and spiral, the first 16%): a funnel stub hanging under the cloud base, 16% of the base's height by
  the spiral and 40% by the spray ring, solid, tapering to a point (the storm thread's pick, Dec 12: at 8%/25%/0.8 it did not
  read at 2 km by age 50 under a grey deck; at these values a clear cone), with clear air under it; a low smoke of spray on the water,
  36 m across and 2 to 4 m high, that grows into main's spray ring. The smoke is the skirt section and is held at least 2 px
  tall far off (fading by as much), so it is drawn at any range, not only inside the wind map.
- **Water marks** (close range: the near wind map, 1.6 km round the boat): a ragged dark patch of rougher water, 100 m in
  radius, round a calmer pale centre 20 m in radius, then three light and dark spiral bands turning once in 90 s with the
  spin, faded out by the spray ring. Roughness only (`AWaterSurface::UpdateWindLevel`): not the map's direction, not the
  slow speed (slicks), never the boats' wind. A lopsided half-moon from the swirl itself is still under it (the spout is in
  `SceneVelocityAt`).
- **Decay**, spread over the last 40% of the life: from 0.6 the rope thins to 0.4 of its mature width and leans to 30 deg
  (foot to top) with an S-bend, its spray dies from 0.7 to 0.86, and from 0.85 the foot draws up into the cloud
  (`EndMode=0`) or a gap opens at mid height and widens (`EndMode=1`).

Values at run time, one argument: `-SailingSpoutLook=key=value,...` with the field names of `FWaterspoutLook` (StubDark,
StubSpiral, StubOpacity, SmokeAcrossM, SmokeHeightM, SmokeOpacity, SmokeFrom, DecayFrom, EndFrom, DecayWidth, DecayLeanDeg,
DecayBend, SprayFrom, SprayEnd, EndMode, MarkGain, MarkRadiusM, SpotRadiusM, SpotCalm, Arms, ArmWind, ArmTurnS,
ArmContrast); the log prints the values used (`Waterspout look values:`). `-SailingClassicWaterspout` draws #906's shape
and no marks, for pairs. `-SailingDebugWaterspout=2` paints the stub and the forming smoke magenta, makes the marks three
times as strong and logs the look's stage values every second. `-SailingWaterspout=<bearing>,<dist>,<age>,<life>` sets the
life too, so a still can reach any share of it (age 659 with life 660 is its last second).
No material change (the shape is built per ring on the CPU; the debug paint sets `FunnelColor`/`SprayColor` on instances).
Tests: `SailingSim.Visual.WaterspoutLook` (Forming, Decay, Marks, Args); `SailingSim.Physics.Waterspout.*` unchanged.

Stage sheet (the default spout lives 660 s): ages 20, 50, 75, 100, 120, 200, 300, 450, 520, 560, 600 and `659,660`;
cameras helm at 500 m and 2 km (`-SailingWaterspout=90,<d>,<age>`) and raised (`-SailingWaterspout=90,30,<age>
-SailingWaterspoutAir=0 -SailingCamDist=250 -SailingCamPitch=-14`); main against head.

### Seen from below (ladder, Dec 12)

From a boat near it, looking up 40 deg (the Mac's drone 3 m up at 476 m), the stub and the funnel's top read as a hard
glossy solid: a dark band and a smooth highlight (the lit translucent tube shades as a cylinder from its radial normals)
and a dense rim (`M_Waterspout`'s edge term). Code-only levers, faded in by the view's elevation to each ring between
`BelowFromDeg` and `BelowToDeg` (15 and 30) so level views do not change: `BelowNormal` turns the rings' normals toward the
camera (flat shading, no rim), `BelowOpacity` scales the opacity (the rim no longer adds density), `BelowMelt` melts the top
into the cloud from lower down and softens the tip. All off by default until a rung is picked; for example
`-SailingSpoutLook="BelowNormal=1,BelowOpacity=1.5,BelowMelt=0.6"`. Test: `SailingSim.Visual.WaterspoutLook.Below`.
The melt reaches both ends of the column (the tip's fade-in and the top's fade), so on a mature spout at melt 1 little of it
stays solid; `BelowKeepMature` (0..1, off) takes the melt back between the spray and mature stages, so the forming stub
melts and the mature column keeps its body. Rung R4 = `"BelowNormal=0.7,BelowOpacity=1.2,BelowMelt=1,BelowKeepMature=1"`.

Use `-SailingSoftWaterspout` for R4. Individual look overrides still apply. The mature body retains its density
while the last rings fade fully into the cloud when viewed from below. Compare level and raised views of the
same spout during formation and maturity. Wind and boat forces are unchanged.
