# W05 · Water aboard experiment

[Launch deck.html](deck.html) · [Measured test output](tests.csv)

This is a 2D flow study. It uses the first 65 rows in rails.csv for the J/22. Hull X is forward, Y starboard and Z up. Positive heel lowers port, positive pitch lowers the bow. The deck plan, raised centerline, paired cockpit drains, mast, cabin and coamings are schematic. The model does not know the actual cockpit volume or scupper plumbing.

## Algorithm

- Advance at 1/120 s with a bounded catch-up interval. Sample one head sea using a deep-water wavelength approximation and boat speed to advance encounter phase. The additional crest is a prescribed pulse. The illustrated exterior bands show the regular wave. Heel and pitch are imposed.
- Sample each rail in 128 fixed segments using interpolated sheer. Apply a visual inflow proportional to segment length and overtopping depth raised to 1.5, capped at 0.22 m of driving depth. Distribute it across a narrow strip. If a fine bow tip falls between cell centers, route to the nearest valid deck cell on that side.
- Accelerate face velocities using the free surface slope, linear drag and a speed limit. Transfer donor depth across open faces and scale all outward transfers to the available volume. Block solid cells. Drain exposed edges above the exterior water level and use two local outlets in the cabin layout. No air entrainment or actual 3D overhang is simulated.
- For production, supply actual incident velocity, deck height and contact timestamps. Preserve the source volume across quality levels. Separate sustained immersion from new breaking impact. Add an actual rail-to-deck ribbon and break it into spray only where it tears. Keep the existing film as a low-cost fallback.

## Repeated tests on this Mac

Headless Chrome ran five cases on each of 48, 96 and 144 longitudinal cells. Each starts dry with cabin, 100% scuppers, 3.4 s period and 5 kn. Run 240 steps then level, close all inflow, set height to zero and run 600 more. The bow case is 12° down and 1.1 m wave height. This differs from the interactive Bow plunge preset.

| Test | 48 | 96 | 144 |
|---|---:|---:|---:|
| Flat, upright or 20° heel, liters aboard | 0 | 0 | 0 |
| ±32° heel, liters entered by 2 s | 127.42 | 127.42 | 127.42 |
| ±32° heel, liters retained at 2 s | 56.84 | 44.78 | 39.85 |
| ±32° heel, liters after 5 s drainage | 2.38 | 2.30 | 2.19 |
| Bow case, liters retained at 2 s | 119.42 | 119.20 | 119.14 |

All runs stayed finite and nonnegative. Mirrored rolls matched to within 0.000001 L. The largest volume accounting error was below 0.00000001 L. Three additional 30 s checks at 96 cells included 45° heel, 18° pitch, 1.8 m waves at 1.5 s and 14 kn simultaneously. No numeric divergence. The 390 px viewport fit without horizontal overflow. Pause, reset, crest, layout and drain controls were exercised.

**Remaining limitation.** Rail inflow is consistent after the revision, but water retained at 32° still varies with grid resolution. The coarse case holds about 43% more than the fine case. Prefer the middle resolution for visual iteration. Replace stair-stepped edge discharge with length-weighted boundary flux and converge against finer steps before treating volumes as quantitative. A small residual film can remain. The coefficients are artistic starting points. Do not use these liters for stability, weight or flooding gameplay.
