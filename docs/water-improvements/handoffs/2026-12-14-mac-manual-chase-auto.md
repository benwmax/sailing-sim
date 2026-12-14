# Mac manual chase-camera handoff · December 14, 2026

The player drove both passes on the Mac. Settings were J/22, Lake Ray Hubbard, 15 kn, High, 1440 × 810 with 100% internal resolution, Metal and default CPU water. This used the Development editor game, real mouse and wheel input, and a demo pilot holding course. The frozen pass kept the same chase camera, held sim, render and wake time, and retained one short-wave detail pair throughout. The test harness was temporary.

## Capture and recovered timings

The sailing pass ran for 22.0 seconds. The frozen pass ran for 20.0 seconds before the game received an exit request, roughly two seconds before the scheduled finish. The camera and water telemetry saved on shutdown and includes all 2,596 consecutive frames from both passes, four player marks, and the phase change. The regular frame-time CSV and GPU counters require the scheduled finish and were lost. Timings below come from successive engine elapsed timestamps in the recovered camera log. These are approximate engine frame intervals, with large intervals potentially clamped, rather than wall time or GPU timing.

| Pass | Total time | Yaw travel after settling | Finest grid moves | Median interval | p99 | Maximum excluding screenshot frames |
|---|---:|---:|---:|---:|---:|---:|
| Sailing | 22.0 s | 653° | 171 | 17.56 ms | 21.59 ms | 29.10 ms |
| Frozen | 20.0 s | 468° | 73 | 13.89 ms | 20.42 ms | 25.05 ms |

Exclude the first 250 ms after each phase change and the four frames immediately following hitch marks from the sailing timing row. The passes differ in camera travel and the world update workload, so the frame-time difference cannot be attributed to water alone.

## What the marks show

The player marked four hitches while sailing and none while frozen. The marker shortcut also triggered an engine screenshot each time. The game log records the screenshots on the exact marker frames. The only four intervals above 33.3 ms in the sailing pass are the frames immediately after those screenshots. Neither the marker frames nor the frames immediately following them coincided with a water-grid move.

| Mark from driving start | Global frame | Largest interval in preceding second, excluding prior screenshot | Interval immediately after marker |
|---|---:|---:|---:|
| 8.35 s | 12732 | 22.10 ms | 399.99 ms |
| 8.91 s | 12743 | 22.10 ms | 166.70 ms |
| 12.06 s | 12923 | 20.91 ms | 155.35 ms |
| 16.72 s | 13201 | 19.84 ms | 159.62 ms |

The pre-marker data does not show a large whole-frame hitch. The marks are evidence of a perceived problem in the sailing pass. They do not establish whether it was water, chase motion, wake interpolation or another visual effect. The frozen pass had fewer grid moves and less camera travel, and there is no continuous video. Keep the current ring correction. For the next capture, use an unbound marker with no screenshot or overlay side effect, and compare the visible wake and water against the rest of the scene around the marked frame. GPU hull-patch validation remains separate.

[Recovered frame data](../benchmarks/mac-manual-chase-recovered.csv) includes camera pose, timing and water-grid state. The original camera log, game log and four screenshots are in the Mac workspace at Artifacts/mac-manual-chase-auto/capture.
