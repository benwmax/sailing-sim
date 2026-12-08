# Far wake lanes (vessel water V2)

Before this, the wake grid (`FWakeGrid`, about 48 m round the player's boat) was the only place a boat's track showed. Past
it nothing marked where a ship or a boat had been. Real lanes (`/mnt/project-files/water/visuals-dec4/reference-targets.md` C, E4):

- as wide as her stern, widening to about one and a half beams by two lengths;
- white only for the first length or so, then a paler, smoother lane of the local water (the wind's ripples damped), with thin
  white lines along its edges;
- a ship's lane runs for minutes (to the horizon), a small boat's for under a minute; none in light air under sail.

## How

`FFarWakeMap` (`Source/SailingPhysics/Public/FarWake.h`, plain C++) is a wrap-around map of 1024 x 1024 cells of 4 m (4 km)
round the camera. Each cell holds, from the track nearest it: when she passed (render clock, s), how far across her track
it lies (m, signed), her beam (m; 0 = empty) and her looks (floor = white x 255, fraction = smoothing). Values are written
out 10 m past the widest the lane gets, and the distance across and the time change linearly there, so the shader weighs a
cell's four neighbours and draws a lane narrower than a cell with smooth edges. A cell keeps the newest track, except that a
lane's own width beats another track's margin (so a narrow lane doesn't cut a ship's). Moving the window clears the rows or
columns that now stand for new water; only changed cells are uploaded (`TakeDirty`).

`AWaterSurface::UpdateFarWake` (`FarWakeVisuals.cpp`, High and Ultra) stamps every sailboat (player and traffic; from her
stern) and every moving power vessel each frame, a segment whenever she has moved half a cell. Looks by kind and speed:

- sailboat: smoothing 0.7 x (speed - 0.5) / 2.5 m/s, white 0.5 from 5 to 9 kn;
- power vessel: smoothing 0.9 x speed / 3 m/s, white (speed - 1) / 3 m/s (a 10 kn ship full, a 3 kn trawler little).

`M_WaterV4` (`far_wake_hlsl()` in `scripts/make_materials.py`, texture `FarWakeMap` point-sampled, `FarWakeRect` = centre,
size, on) reads the cell under the pixel (one tap for most of the sea), then its four nearest. The look (`FFarWakeMap::Look`,
keep in step): life 45 s at a 2 m beam to 300 s at 27 m and up, white core for 6 to 45 s, half-width 0.5 beam growing to
0.75 over 0.3 of the life, edges 0.6 of the white for half the life. The smoothing joins the wake grid's slick (the same
`smoothing` the slicks use); the white is drawn with the boats' wash noise near the camera and its mean cover past 120 m.
Inside the wake grid the far lane hands over across the grid's outer tenth.

An offline check compiled the generated HLSL as C++ against `FFarWakeMap::Sample` + `Look` at 200,000 points (a weaving
ship and a J/22): smoothing within 3e-3, white within 1e-6.

## Switches

`sailing.FarWake 0` (console) or `-SailingNoFarWake` (one run). Medium and Low have no lanes.

## Tests

`SailingSim.Visual.FarWake.Lane` (a 32 m ship's lane 35 m wide 10 s astern and white, 48 m at 100 s with only edges white,
gone by 300 s; a J/22's lane about her beam wide and gone in a minute), `.Window` (first upload whole, then only what
changes; moving the window 1.5 km uploads only the 375 entering rows), `.Crossing`.

## Cost

16 MB for the map (CPU and GPU). Stamping is a few hundred cells a vessel a segment; uploads are the stamped blocks. The
shader adds one point tap per water pixel within 2 km, four more inside a lane. To be measured on the Mac's water gate.

## Not yet

Twin-screw ridges and a fast water bus's breaking ridges; lanes bending the Kelvin V for turning powerboats; foam memory
(cloud list item 9) is its own layer.

## Compiled only where drawn (Dec 6)

The lanes' pixel code is in M_WaterV4's `FarWake` static-switch permutation only (two shading nodes, a switch per
output; `WATER_V4_VARIANTS` in make_materials.py): `MI_WaterV4_FarWake`, or `MI_WaterV4_ShipsFarWake` with the ship
wakes. `AWaterSurface::WaterV4Parent` picks it when `FarWakeOn()` (High and Ultra, `sailing.FarWake`, no
`-SailingNoFarWake`), so the Medium water and the switched-off lanes don't carry it (Mac, Dec 6: the Medium slip view's
water slice was 1 ms heavier with the code present and the lanes off).
