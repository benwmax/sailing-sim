# Ship wakes that reach and rock the boat (vessel water Build 3)

Bean, Dec 4 2026: "yes to a passing ship wake rocking the players boat". Before this, a power vessel's waves existed only
in the wake grid (`FWakeGrid`, about 48 m around the player's boat, visual only): a ship passing 200 m off left no waves
that ever reached you, and nothing a vessel did moved a boat.

## What it does

`FKelvinWake` (`Source/SailingPhysics/Public/KelvinWake.h`, plain C++) is the closed-form Kelvin pattern of a vessel at
steady speed in deep water:

- Two wave systems at each point astern inside the 19.47 deg wedge: the transverse waves (wavelength `2 pi V^2 / g` along
  her track: 17 m for a 10 kn ship) and the diverging waves (the V's arms). With `t = tan psi`, the waves at polar angle
  `theta` off her track are the roots of `2 tan(theta) t^2 - t + tan(theta) = 0`; each has `k = g / (V^2 cos^2 psi)` and
  phase `k (x cos psi + |y| sin psi)`.
- Height decays as `(L/r)^(1/3)` for the diverging waves and `(L/r)^(1/2)` for the transverse ones, which carry a third of
  the amplitude and fade toward the edge of the V (inside the V a ship leaves a low swell, so a boat settles within a minute
  or so). Past the Kelvin angle the waves die within a couple of degrees (the cusp, smoothed).
- Waves shorter than 3% of her length (0.4 m at least) are cut, and waves longer than 1.5 lengths fade, so a fast small
  boat (a powerboat at Froude 1+) draws a narrow V with no long waves astern (Rabaud and Moisy 2013).
- It fades in from a quarter of a length to one length astern (her near field belongs to the wake grid) and out over
  1 to 1.5 km.
- Slopes come from the stationary-phase gradient, and the vertical speed from the pattern standing still in her frame
  (`dh/dt = -V . grad h`), so the boats' added resistance, slope push and heave damping all see the wake.

`FWaveField` holds up to four sources (`SetWakeSources`). `Height`, `Sample` and `SampleAhead` add them; the orbital flow,
the bands and the sea map do not change. Without sources (polars, reference checks, tests without traffic) nothing
changes.

`ATrafficManager::UpdateWakeSources` hands the game mode the nearest four power vessels within 1.5 km plus their length
(ships, tugs, trawlers, powerboats; sail and anchored boats make none). Amplitude one length astern at cruising speed:
ship 0.25 m, tug 0.15, trawler 0.08, powerboat 0.3, scaled by (speed / cruise)^2 up to 1.5 times. A vessel turning faster
than 2 deg/s fades out by 8 deg/s (the closed form is for a straight track). Positions are carried on from the moment
they were handed over with each vessel's velocity.

`M_WaterV4` draws the same formula in its vertex shader (`ship_wake_terms()` in `scripts/make_materials.py`, parameters
`ShipWakeA0..3` = position now and heading cos/sin, `ShipWakeB0..3` = speed, length, amplitude), added to the height and
the long slopes after the long waves' distance fade. One loop over the sources (not four copies, so the vertex shader stays
small), skipped whole when there are none (`ShipWakeB0.z` 0: sources are packed first to last; docs/far-wake/ PR, Dec 5). That branch did not win back the idle cost (Mac, Dec 5: +0.47 ms High, +0.28 ms Medium on the lake storm view with no ships, the vertex shader's registers), so the wakes' code is compiled only into M_WaterV4's `ShipWakes` static-switch permutation, `MI_WaterV4_Ships` (two vertex nodes; the switch picks one). `AWaterSurface::UpdateWaterVariant` swaps the water to it when a wake source appears and back 30 s after the last one has gone, copying every parameter to the new instance (`CopyParameterOverrides`; log line `Water material ...`). The far wake lanes have their own switch, `FarWake` (docs/far-wake/), so there are three instances: `MI_WaterV4_Ships`, `MI_WaterV4_FarWake`, `MI_WaterV4_ShipsFarWake` (`WATER_V4_VARIANTS`). `-SailingShipVariant=on|off|auto` forces it for A/B benches. Until make_materials.py has built the instance the plain material draws (no ship wakes; physics unchanged). Only the drawn copy fades waves shorter than four vertex spacings
(the mesh can't carry them). `AWaterSurface::UpdateMaterial` pushes them each frame. Keep the HLSL in step with
`FKelvinWake::Add`: an offline check compiled the generated HLSL as C++ against `FKelvinWake::Add` at 60,000 points
(three vessels): largest height difference 1.3e-5 m, slope 7e-6.

## Switches

- `sailing.ShipWakes 0` (console) or `-SailingNoShipWakes` (one run): no sources, so the waves, the boats and the water
  are as before.

## Numbers (standalone harness, Dec 5 2026)

- 10 kn ship (230 m): transverse wavelength 16.96 m (expected 16.96); biggest waves at 19.5 deg, under 2% of that at
  23.5 deg; reaches a point 100 m off her track 51 s after she passes it.
- 18 kn powerboat (6.4 m): biggest waves within 4-10 deg of her track, a smooth lane behind her.
- J/22 lying still, no wind, flat water, 10 kn ship passing 100 m off: rolls and pitches 5.5 deg at most from rest and
  is back within 1 deg two minutes later.

## Tests

`SailingSim.Physics.ShipWake.Pattern` (wavelength, edge, arrival, a powerboat's narrow V), `.Slopes` (closed form against
finite differences), `.Field` (nothing changes without sources; `Height` and `Sample` add the wake; at most four),
`.RocksJ22` (she rocks 2-12 deg and settles under 1.5 deg).

## Feel check (Bean, before it ships on by default)

Galveston Bay with ship-channel traffic: `-SailingWorld=1 -SailingTraffic=2 -SailingTrafficNear -SailingNearShip=150,-55
-SailingWind=3` puts her 150 m to starboard of the tanker as it starts, beam-on to the wake's cusp waves (they run 35 deg
off the ship's track, forward and outward; `-SailingNearShip=<m>` alone leaves her on the ship's heading, where the
wake mostly pitches her: Mac, Dec 5: pitch 2-3x, roll unchanged). The wake reaches her about 110 s in. Compare with
`-SailingNoShipWakes`. Tune by eye: the amplitudes in `FKelvinWake::AmplitudeFor` and
`kTransverseShare` in KelvinWake.cpp.

## Not yet

The power vessels' own bow wave and wash near the hull (after Dec 11), a far wake map with lanes and slicks (V2), wakes
reflecting off the shore, wakes in shallow water (the closed form is deep water: in the channel's shallows the real V
widens), foam on the wake's crests.

## Which wakes are carried (Dec 6)

`ATrafficManager::UpdateWakeSources` keeps a moving power vessel only if `FKelvinWake::ReachHeight` at the player is at
least `MinReachHeight` (7 cm; 1.5 cm kept a powerboat 940 m off, reach 6 cm, and the slip view on the ship-wake permutation): the highest of her diverging waves that will pass the player while she holds her course
(abeam or ahead: at the offset from her track; astern inside her V plus 5 deg: at the distance; astern outside it: none,
she is drawing away). A far small boat or one drawing away would only switch the water to its ship-wake permutation (Mac,
Dec 6: two such sources at the slip cost 0.6 ms on High). `SailingSim.Physics.ShipWake.Reach`.
