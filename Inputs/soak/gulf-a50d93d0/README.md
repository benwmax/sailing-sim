# 1 h Gulf soak on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 04:07-05:07 local)

**Run:**
- Packaged Development `Windows-a50d93d0`.
- `-SailingWorld=Gulf -SailingLaunch=2 -SailingSwell=1.5 -SailingDemo`, 15:00, crew off, 3840x2160 Ultra at 100%. This is the spot of the #878 Gulf runs, without their trace.
- `-SailingBench=3600 -SailingBenchTrace`, memory every minute.
- Exit 0. Bean's Saved was held and restored (7B5CA7BE).

**#878 is not on main:** a50d93d0 does not contain 833ee1e9 (the round 4 TackFaceAhead fix), so this run has the old autopilot.

## The hour (bench result, 3,600 s measured, 191,543 frames after the first 20 s)

| | |
|---|---|
| fps | **53.5** (avg 18.69 ms) |
| p99 | **23.06 ms** |
| longest frame in the window | 89.8 ms |
| **frames over 40 ms** | **211** (32 / 34 / 43 / 27 / 39 / 36 per 10 minutes) |
| of those, game-thread bound (game >= render and GPU) | **181** |
| frames over 45 ms | 60 |
| game thread | 13.49 ms (p99 20.25) |
| render thread | 18.64 ms |
| RHI | 7.22 ms |
| GPU frame | 18.14 ms |

**GPU slices:** base 3.41, lumen 1.14, **water 1.90**, clouds/fog 4.20, post 2.57, other 1.46 (total 14.67 ms).

**Game thread:** traffic 1.69 ms, boat physics 1.38 ms.

Most of the over-40 frames are game-bound (game 44-62 ms against render and GPU near 18). That fits the #878 traces, where every slow tick was `PilotTackFaceAhead` (demo pilot or AI boat). Without a trace this run can't name the phase. The frame metric also counts more than the traces' "tick over 40 ms": 211 here against 9-12 per 30 min in the traced rounds 2 and 3. The two measures are not the same.

## Memory (game process)

| minute | working set MB | private MB |
|---|---|---|
| 1 | 3,423 | 13,660 |
| 10 | 3,210 | 13,347 |
| 20 | 3,162 | 13,365 |
| 30 | 3,239 | 13,462 |
| 40 | 3,278 | 13,470 |
| 50 | 3,313 | 13,508 |
| 60 | 3,259 | 13,455 |

**Flat:** private 13.3-13.5 GB throughout, minute 60 lower than minute 1.
