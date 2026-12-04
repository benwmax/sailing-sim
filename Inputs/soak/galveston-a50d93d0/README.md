# 1 h Galveston Bay soak on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 05:24-06:24 local)

**Run:** the same as `../galveston-ce4566af/`.
- Packaged Development `Windows-a50d93d0`, `-SailingBench=3600 -SailingBenchTrace`, 3840x2160 Ultra at 100%.
- `-SailingWorld=1 "-SailingStartAt=-20900,23500,120"` (open bay water), J/22 demo, 15:00, crew off.
- Exit 0. Bean's Saved was held and restored (7B5CA7BE).

## The hour, against ce4566af

| | a50d93d0 | ce4566af |
|---|---|---|
| fps | **50.7** | 49.7 |
| p99 | **27.73 ms** | 24.56 |
| longest in the measured window | 88.2 ms | 55.9 |
| frames over 45 ms after the first 20 s | **58** | 6 |
| game thread (p99) | 15.22 (24.01) | 15.12 (22.56) |
| render thread | 19.70 | 20.08 |
| GPU frame | 19.06 | 19.44 |
| GPU water slice | 1.87 | 1.90 |

**GPU slices:** base 3.82, lumen 1.08, water 1.87, clouds/fog 4.76, post 2.65, other 1.35 (total 15.55 ms).

**One burst holds 55 of the 58 slow frames: 436-444 s** (8-10 a second for about 9 s).
- Every one is game-bound: game 40-68 ms against render 20-29 and GPU 18-23. The frame rate dropped to about 25 fps for those seconds.
- The other three are at 1,309 s (2) and 3,370 s (1).
- **No cause found:**
  - The log around it has nothing but routine navaid lines; the boat was in open water (-21,132 N 23,440 E at 420 s).
  - It looks like a demo-autopilot tack: game-bound and seconds long, like the `PilotTackFaceAhead` ticks #878 found. #878 is not on main yet, but without a trace that's a guess.
- **Over 30 ms by 10 minutes:** 133 / 32 / 72 / 165 / 134 / 133. That is more than ce4566af's 10-40, while fps is slightly higher.

## Memory (game process)

| minute | working set MB | private MB |
|---|---|---|
| 0 | 55.2 | 39.0 |
| 10 | 3726.4 | 14658.4 |
| 20 | 3672.5 | 14600.3 |
| 30 | 3742.3 | 14547.7 |
| 40 | 3822.4 | 14633.6 |
| 50 | 3828.2 | 14634.9 |
| 60 | 3779.1 | 14587.4 |

Flat (no growth over the hour).
