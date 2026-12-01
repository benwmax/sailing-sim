# Untraced lake A/B: main 83aa7652 (Nov 25) vs 806d5bb7 (PC, Dec 1 2026, 07:05 to 07:37 local)

**Why:** the 2 h lake soak on 806d5bb7 ran at 51.3 fps, against 53.7 for the Nov 25 soak on 83aa7652 (-2.4). The traced runs (`../gt-trace-83aa7652-vs-806d5bb7/`) put the game thread up 1.36 ms but the fps only about 0.5 apart under tracing. This sizes it without the trace.

**Method:**
- Packages: `Windows-main-83aa7652` (packaged this morning for the traces) and `Windows-main-806d5bb7` (the soaks' package).
- The soaks' lake view and settings: launch 1, demo, 15:00, 3840x2160 Ultra at 100%, crew off.
- `-SailingBench=300 -SailingBenchTrace`, GPU slices on, no Insights trace.
- Alternated: 83aa7652, 806d5bb7, three times.
- Bean's Saved was restored after each run (7B5CA7BE).
- Game, render, RHI and GPU times are the means of the per-frame trace (the `stat unit` values) after the 3 s warm-up. The slices come from each bench.json's three ProfileGPU frames.

| Run | fps | p99 ms | game ms | render ms | RHI ms | GPU ms | water slice | base slice |
|---|---|---|---|---|---|---|---|---|
| 83aa7652 r1 | 52.0 | 22.34 | 10.46 | 19.23 | 7.23 | 18.70 | 1.52 | 3.97 |
| 806d5bb7 r1 | 50.1 | 23.05 | 11.28 | 19.94 | 7.13 | 19.36 | 1.77 | 3.97 |
| 83aa7652 r2 | 50.8 | 22.65 | 10.46 | 19.68 | 7.22 | 19.11 | 1.51 | 4.41 |
| 806d5bb7 r2 | 49.9 | 23.19 | 11.61 | 20.02 | 7.24 | 19.44 | 1.86 | 4.15 |
| 83aa7652 r3 | 50.7 | 22.70 | 10.52 | 19.70 | 7.18 | 19.12 | 1.50 | 4.09 |
| 806d5bb7 r3 | 50.5 | 23.16 | 11.68 | 19.78 | 7.30 | 19.24 | 1.78 | 3.89 |
| **83aa7652 mean** | **51.2** | 22.56 | 10.48 | 19.54 | 7.21 | 18.98 | 1.51 | 4.16 |
| **806d5bb7 mean** | **50.2** | 23.13 | 11.52 | 19.91 | 7.22 | 19.35 | 1.80 | 4.00 |
| Delta | **-1.0** | +0.57 | +1.04 | +0.37 | +0.01 | +0.37 | +0.29 | -0.16 |

The other slices (lumen, clouds and fog, post, other) moved by 0.15 ms or less, with no consistent sign.

## Result: the code costs about 1.0 fps; the other ~1.4 fps of the soak gap is not the code

**806d5bb7 is slower in all three pairs** (-1.9, -0.9 and -0.2 fps), -1.0 on the mean.
- p99 is +0.57 ms.
- The game thread is +1.04 ms, matching the traces' +1.36 ms of busy time (Sailing_Water, the birds, BoatVisuals).
- It doesn't set the frame on its own: the render thread and GPU are each about 19.5 ms, the game thread 11.5.
- The frame follows the render thread (+0.37 ms) and GPU (+0.37 ms). On the GPU it's the water slice, +0.29 ms (1.51 → 1.80) in every pair.

**The Nov 25 soak's 53.7 fps doesn't reproduce on today's 83aa7652 package: 51.2 here.**
- So about 2.5 fps of the soak-to-soak gap comes from the machine, the driver or the package, not from main's code.
- Against the soak's -2.4, the code accounts for about 1.0 fps.

**Next steps** (none queued):
- The water's +0.29 ms GPU and +0.53 ms game thread (Sailing_Water) is the one real code cost. A water-only A/B on the merges between the two shas would find which PR added it.
- The birds' +0.47 ms of game thread is hidden behind the render thread on this PC.

Files: `ab.csv` (every run), the six `bench.json` (without the Lumen pass list), `status.txt`.
