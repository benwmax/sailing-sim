# Mac motion pilot · December 14

Game source 6fcd2ea1f. Apple M5 Pro, macOS 27.2.1, Metal, Unreal 5.8 editor game, High at 960 × 540. Run the [protocol](../VALIDATION.md) with 14 s bench, 5 s warm-up, 15 kn lake, J/22, 90° hold, seed 7, 0.5 blur and 60 Hz fixed step. Each recording lasts 12 s. The debug bar at the top is outside both samples. The editor raised its known DoubleFloat.cpp origin ensure at frame 2 before capture. Inspect packaged behavior separately.

## What the screen measures

For each original PNG, take grayscale absolute vertical differences, average within equal vertical strips and take the median across strips. This quantifies fine detail without subtracting two images of a moving camera. The foreground spans x=[30,930), y=[396,516), 15 strips. A second region below the hull spans x=[360,600), y=[360,405), 10 strips. These fixed regions can include foam, reflection or shadow. The second region was chosen to be closer to the patch than the broad foreground.

Loss is one minus the current detail divided by the mean of its two neighbors. Count losses above 25% as review candidates. The first and last frames lack a neighbor, leaving 718 eligible frames. This threshold is a diagnostic convention. It does not measure human perception or catch every jump. Align by matching waterframe to image gframe, since each record carries the prior water tick. See [foreground CSV](mac-orbit.csv). The optional orbit_sharpness.py tool supports --near for the second region.

A and C differ only by the ring override mode, with identical logged camera and boat positions. All 103 large foreground losses in C matched a finest-ring move. Compare frame 357. A had none. B held bearing and had none. Keep mode 3. This does not resolve reports from the real chase camera or variable frame times.

## GPU finding

| Run | Finest moves | Patch moves | Foreground losses >25% | Near losses >25% | Near p99 loss |
|---|---:|---:|---:|---:|---:|
| A CPU mode 3 | 119 | 0 | 0 | 0 | 7.7% |
| B CPU held bearing | 48 | 0 | 0 | unmeasured | unmeasured |
| C CPU mode 0 | 119 | 0 | 103 | 110 | 61.3% |
| D GPU control | 119 | 114 | 12 | 99 | 53.6% |
| E GPU with -SailingCalmHullPatch | 119 | 114 | 0 | 0 | 7.9% |

All 99 near drops in D coincided with patch movement. Of 73 eligible patch-only frames without any ring move, 63 exceeded 25% in D and zero in E. Median loss on these frames fell from 42.1% to 0.74%. The corrected run submitted 114 overrides. No cut guard fired. Compare frame 123 side by side, especially the water between the white hull and the foreground. The camera and boat positions matched to logged precision on A/C/D/E. B matched boat positions. All five runs matched sim and render clocks to 10 microseconds. All 3,600 log entries had waterframe one less than gframe.

This supports correcting false mesh velocity when the experimental GPU patch recenters. It cannot explain CPU-only stutter. Keep the experiment opt-in pending real-time chase, 4K Windows and Mac comparisons, rapid turns, cuts, rebase, pause, toggling and performance tests. Repeat without concurrent headless tests (A overlapped the automation run). Do not infer gameplay FPS from offline captures.
