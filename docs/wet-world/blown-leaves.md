# Blown leaves you can see (Dec 11 2026)

Second design for the gale's blown leaves, for the Dec 18 release if it passes the storm thread's clip by Mon Dec 14 EOD CT
(brief: the storm thread's `dec18-briefs/extra-blown-leaves.md`). **On by default since Dec 12** (the storm thread's
pick G4 from W939L4: 80 pieces of 24 cm on Medium, High and Ultra, none on Low; tones dark 0.03,0.04,0.016, pale
0.07,0.085,0.055); `-SailingNoBlownLeaves` is the one-line cut. The material's own defaults stay at the first tones
(dark 0.035,0.05,0.02, pale 0.30,0.36,0.24, which glowed like confetti in the rain's light); `BlownLeaves.cpp` sets the
shipped tones on the instance at startup, so no rebuild was needed.

## Why the first design was never seen (from the code, not yet a measurement)

- 5 to 8 cm leaves (`BlownLeaves.cpp`, a 1 m plane scaled 0.05-0.08): about 6 pixels at 10 m, a pixel or two at 50 m.
- They flew at the wind's full speed (`FBlownLeaf`, 0.35 s drag): 33 cm a frame in 40 kn, six times their size.
- They were born on land 8 to 120 m upwind and freed 250 m out: a cloud over the shore, not a few round the camera.
- Their instance transforms were updated without teleport, so they wrote velocities: motion blur on a dry day smeared a
  5 cm piece across 30 cm, and the temporal AA averaged what was left (rain's Dec 11 bars were the same family).
- Lit two-sided foliage at albedo 0.1-0.16 under a storm deck: near black against dark water and trees.
- Only above 12.5 m/s at the camera; the storm view's wind is 9 to 14 m/s, so the share was small.
- The leaf material did **not** place instances from vector values (the CPU placed them); its only vector input was
  `MPC_World.Wetness` (.x/.y). Whether it compiled in the cook is step 0's first check.

## The new design

`WetWorld.h` (plain): `FLeafLook` (every number, run time), `LeafGustWave` (wet_world.TREE_FLIP's 70 m crown wave, line
for line), `LeafBurst`, `FLeafPiece`, `LeafDrawSize`. `BlownLeaves.cpp` draws them; `make_materials.py`'s
`build_blown_leaves` builds `M_BlownLeaf` and `M_BlownLeafEarly` (`MATERIALS_ONLY=build_blown_leaves`).

- **Where and when.** The nearest crowns upwind (canopy over 3 m on land, five lines across the box, from the boat and from the camera, the nearer kept, every 0.5 s: since Dec 11 W939L, where the chase camera found none beside trees 10 m upwind of the boat): full
  within 150 m, none past 200 m. Wind gate 9 to 13 m/s (18 to 25 kn). The burst follows the crowns' gust wave at the box's
  upwind face, a trickle (0.1) between gusts. Nothing to fly and nothing flying: the instances are hidden and nothing runs.
- **A box with the camera.** 30 m across (along and across the wind), 10 m high from the camera's height (never under the
  water). Pieces are born on the upwind face at the burst's rate (the box's count crosses once per transit at full burst)
  and die out of the box or on the water or the ground. A burst that starts on the camera fills the box.
- **Slower, larger, turning.** Half the wind's speed, a fall of 1 to 2 m/s, a sideways flutter (a tenth of its speed, about
  once a second) and a bob; 24 cm (+/-25%), never under 3 pixels and faded out by the time the floor is twice the real
  size; nothing within 1.5 m of the lens. Tumble 4.5 turns a second (+/-33%, either way): the face flips between a dark
  top and a pale underside, the width narrows edge-on.
- **A dash, not a dot.** Each piece faces the camera and is stretched along its motion across the view by one frame's
  travel (its velocity less the camera's), dimmed by the stretch (never under half). Instances teleport (no velocities):
  the dash is the blur.
- **After motion blur.** `M_BlownLeaf` is unlit translucent in the after-motion-blur pass, so neither the blur nor the
  temporal AA's history touches it; `-SailingLeafEarly` uses `M_BlownLeafEarly` (the ordinary pass) to compare. That
  pass draws without the depth test, no AA jitter, at the internal size scaled up (storm thread, UE 5.8 source, Dec 11),
  so the material fades a piece where the scene depth is nearer than its own (soft over 40 cm): leaves behind the sail,
  mast, hull or a trunk must not show through. Unknown until the PC stills: whether scene depth reads in that pass; if
  not, the early pass is the fallback and its smear must be solved there. Step 0 adds helm (sail and mast in frame),
  cabin and chase views, default vs `-SailingLeafEarly`, and a real-speed clip on Medium for shimmer.
- **Light.** The rain's (`UpdateRainLight`: `LeafLight` = the rain's glow over its daylight grey): dims at dusk, takes the
  limited lightning flash, never black under a deck. Tones `LeafDark` (0.035, 0.05, 0.02) and `LeafPale` (0.30, 0.36, 0.24).

## Switches

- `-SailingLeafLook=<count>,<box m>,<height m>,<size cm>,<speed share>,<turns/s>,<min px>,<wind from m/s>,<wind full m/s>`
  (any prefix; empty fields keep): the ladder, e.g. `-SailingLeafLook=40`, `=80`, `=160`, `=80,,,20`.
- `-SailingLeafBudget=<n>`: the count alone. `-SailingNoBlownLeaves`: none. Low has none unless debugging.
- `-SailingLeafBurst=<0..1>`: the burst held at that strength anywhere (stills).
- `-SailingLeafTones=<dark r,g,b,pale r,g,b>`: the two faces' tones (in the rain's light, 1 = white card in daylight).
- `-SailingDebugLeaves`: step 0's forced view: 80 pieces of 30 cm in flat magenta, a full burst in any weather, wrapped
  round the box (never spent), and once a second `Blown leaves: <n> of <N> in the air, <v> in view, burst ..., trees
  upwind ..., wind ..., px ... mrad`.
- `-SailingLeafEarly`: the ordinary translucency pass.
- `-SailingLogLeaves`: the debug view's line once a second (now with the light, `LeafLight.G`) in the real look. The
  first line also logs `Blown leaves: tones dark ... pale ...` as the material instance holds them (proof the tones applied).

## Checks

`SailingSim.Visual.BlownLeaves` (the argument, the burst's gates and trickle, the wave's travel, a piece's speed, fall,
flutter and flashes, the draw size's floor and fades). Step 0, ladder, clip and cost per the storm thread's brief; results
below as they land.

## Results

- (pending) Step 0: cook log line for `M_BlownLeaf` on main; `-SailingDebugLeaves` stills by a tree line and on open water.
