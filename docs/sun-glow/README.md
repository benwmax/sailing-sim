# Sun glow through the wave crests

GTA 6 water research, idea 1 (Bean Dec 3 2026: "water updates if possible" for the Dec 11 slice, else after it).

## What it does

Looking toward a low sun, the thin tops of the waves glow green-blue: sunlight passes through the crest and scatters
toward the eye. Sea of Thieves (SIGGRAPH 2018) draws it as a fake subsurface term from the sun, the view and the wave's
height; this is the same idea on M_WaterV4 (Medium and High; Low's M_Water is unchanged).

`SUN_GLOW_CODE` in `scripts/make_materials.py`, added to the Single Layer Water BSDF's emissive:

- a Henyey-Greenstein forward lobe (g 0.5) of the sun's illuminance (`SkyAtmosphereLightIlluminance`, so the weather's
  dimming of the sun dims it too): 0.48 looking straight at the sun, 0.2 at 37 deg off it, 0.06 at 90;
- coloured by the water body's own albedo after a metre of its extinction (the blended lake/sea body M_WaterV4 already
  uses), so Lake Ray Hubbard's silt hardly glows (about 0.01 of the sun) and the open sea glows teal (0.04, 0.12, 0.09);
- only on the crests (the drawn height `LongN.w`, swell, chop and wakes included, over the sea's significant height near
  the camera, `SunGlow.y` = `FWaveField::SignificantHeightAt`), more on steep faces, more for a low sun (to 0.3 above
  about 50 deg), never through foam, through the surface's own transmission (`BodyT`).

Cost: one short custom node per water pixel, no textures. Estimate 0.05-0.15 ms on High; measured on the gates.

## Switches

- `-SailingClassicSunGlow`: off (the water as before), for A/B stills.
- `-SailingSunGlow=<f>`: strength (default 1, held 0..10), for tuning stills.
- Test: `SailingSim.Visual.SunGlow` (the switch, and that the built M_WaterV4 takes `SunGlow`).

## Rebuild

Material PR: the Mac runs `MATERIALS_ONLY=build_water_v4` in `make_materials.py` after merging main, commits only
`Content/Materials/M_WaterV4.uasset`, then Visual tests and `gate.sh --scope water`.

## Stills wanted

Gulf, 15 kn, `-SailingHour=18` (low sun), chase and helm-eye cameras facing the sun (`-SailingCamYaw` toward it) and
away from it, each with and without `-SailingClassicSunGlow`; one midday pair; one lake pair (should hardly change).

## After Dec 11 (ideas 2-5, plan only)

2. Clear tropical water and sea-floor caustics (for the Miami-Bimini-Nassau map): a tropical water body in
   `WaterBodyFor` (low extinction, blue albedo), a caustics term on the sea floor under shallow clear water (an animated
   texture pair projected along the sun, faded by depth). Est. 0.1-0.3 ms. Wait for the map.
3. Long wake memory: a coarse grid (about 2 m cells over 500 m) that keeps foam and smoothed water behind each boat for
   1-2 minutes, fed by `FWakeGrid`'s edge. GPU about 0.1 ms, worker 0.1-0.3 ms.
4. Long-wave FFT (docs/long-wave-fft phase 2): switch on the measured 0.42 ms (4 workers) FFT for the storm sea; same
   item as the backlog's "FFT storm sea".
5. Ocean surf: the shoreline wave plan's phase 3 (breakers on ocean beaches), after the shore wash steps.

Gate ocean features by the water body or ocean mask: the storm view has about 1 ms spare on High.
