# 2 h lake soak on main 21527c55 (PC, Dec 2 2026, 05:15 to 07:15 local)

**Package:** Development `Packaged\Windows-main-21527c55`. Its build passed Visual, Smoke, Fleet and Physics: `../../main-21527c55/pc-check/`.

**Run:** the lake soaks' settings (`args.txt`): 3840x2160 Ultra at 100%, Lake launch 1, demo autopilot, 15:00, crew off.

```
-SailingBench=7200 -SailingBenchTrace -SailingWorld=Lake -SailingLaunch=1 -SailingDemo -SailingHour=15 -SailingShowCrew=0
```

Bean's Saved was held aside and restored (7B5CA7BE).

## Result: the full 2 h, exit 0, no crash; two hitch bursts the 806d5bb7 soak didn't have

**Whole run** (`lake-bench-result.json`):
- 50.8 fps, p99 23.4 ms.
- From the trace: GPU 19.1 ms, game thread 12.5 ms, render thread 19.7 ms.

**Crashes:** none. The crash folders hold only the frame-0 ensures every run on this PC logs. No grounding line in the log.

| Minutes | fps | frames over 30 ms | longest ms |
|---|---|---|---|
| 0-10 | 50.3 | 21 | 1029.0 (load) |
| **10-20** | 51.2 | **86** | **160.8** |
| 20-30 | 51.5 | 7 | 39.0 |
| 30-40 | 50.9 | 8 | 41.9 |
| 40-50 | 50.9 | 10 | 41.8 |
| 50-60 | 50.7 | 13 | 39.6 |
| 60-70 | 50.2 | 9 | 40.9 |
| 70-80 | 50.0 | 9 | 42.1 |
| 80-90 | 50.7 | 9 | 37.7 |
| **90-100** | 51.0 | **28** | **843.6** |
| 100-110 | 51.2 | 5 | 41.7 |
| 110-120 | 51.3 | 6 | 41.0 |

Outside the two bursts, it's flat at 50.0-51.5 fps, with 5-13 frames over 30 ms per 10 min, none over 43 ms.

### The two bursts (`lake-frames-over-30ms.csv`)

| | When | Frames over 45 ms | Worst | Thread |
|---|---|---|---|---|
| **A** | 966-973 s (min 16), about 7 s | 40 | 160.8 ms | **Game thread:** mean game 53.5 ms, render 28.7, GPU 18.9 |
| **B** | 5752-5760 s (min 96) | 10 | **843.6 ms** (then 321, 90) | **Render thread:** the 843 ms frame is render 697 ms with game 322 ms; the 321 ms frame is render 229 ms |

**Where the boat was:**
- A: between (-918 N, -508 E) and (-1031 N, -506 E) on the demo course.
- B: between (-1797 N, -1332 E) and (-1671 N, -1403 E).

**The log has nothing at either time:** only the periodic wildlife, far-light and water-bounce lines. No tide or recentre line, no traffic line, no warnings.

**Against the 806d5bb7 lake soak** (`../../bench/soak-main-806d5bb7/`, same args):
- Then: 51.3 fps, p99 24.0, no frame over 50 ms after the load.
- Now: 50.8 fps, p99 23.4.
- **These two bursts are new.**
- Between those mains came the merged Hobie, Lagoon, Moth (physics and art), #861/#862 water, #863 hashes and the frigate work. I haven't traced either burst.
- A short trace at the same course positions would name them: `-trace=cpu,frame`, with the bench started at the matching time or with `-SailingStartAt` there.

## Memory (`lake-memory.csv`, game process, every minute)

| Minute | Working set MB | Private MB |
|---|---|---|
| 10 | 3,316 | 14,052 |
| 30 | 3,412 | 14,149 |
| 60 | 3,426 | 14,194 |
| 90 | 3,416 | 14,220 |
| 110 | 3,356 | 14,130 |

Private bytes are +78 MB from minute 10 to 110, peaking at minute 90 and then falling. **No leak trend.**
