# Overnight soaks on main 806d5bb7 (PC, Nov 30 to Dec 1 2026)

**Package:** Development `Packaged\Windows-main-806d5bb7` (main with #862's hash fix).

Bean's Saved was held aside for each run and restored afterwards (7B5CA7BE).

## 1. 2 h lake soak, 4K Ultra: the full 2 h, exit 0, no crash

**Run:** 21:59 to 23:59 local (03:59 to 05:59 UTC), 3840x2160 Ultra, 100% screen percentage, crew off.

```
-SailingBench=7200 -SailingBenchTrace -SailingWorld=Lake -SailingLaunch=1 -SailingDemo -SailingHour=15 -SailingShowCrew=0
```

**Whole run:**
- 51.3 fps, p99 24.0 ms, max 45.6 ms (bench.json).
- From the trace: GPU 18.9 ms, game thread 11.7 ms, render thread 19.5 ms.
- GPU slices at the end: base 3.67, lumen 1.11, water 1.88, clouds and fog 4.49, post 2.65, other 1.57 (15.4 ms total).

**Crashes:** none. The only crash folders are the two frame-0 ensures every run on this PC logs (PSO precache, origin precision). No grounding line in the log.

| Minutes | fps | frames over 30 ms | longest ms |
|---|---|---|---|
| 0-10 | 51.0 | 18 | 824.4 (load) |
| 10-20 | 52.0 | 6 | 42.9 |
| 20-30 | 51.9 | 7 | 41.1 |
| 30-40 | 51.1 | 9 | 40.0 |
| 40-50 | 51.3 | 9 | 38.9 |
| 50-60 | 51.1 | 16 | 40.6 |
| 60-70 | 50.8 | 9 | 40.5 |
| 70-80 | 50.6 | 9 | 45.6 |
| 80-90 | 51.4 | 7 | 38.5 |
| 90-100 | 51.5 | 9 | 33.8 |
| 100-110 | 51.4 | 7 | 35.5 |
| 110-120 | 51.4 | 9 | 39.7 |

**Frame rate and hitches:**
- Flat at 50.6 to 52.0 fps for the whole 2 h.
- After the load, no frame over 50 ms (the 1.26 s frame after 7200 s is the bench writing its results at exit).
- 6 to 16 frames over 30 ms per 10 min, all under 46 ms.
- No ~350 ms render-thread spikes.

**Memory** (game process, every minute, `lake-memory.csv`):
- Working set: 3,603 MB at 10 min, 3,647 MB at 110 min (range 3,529 to 3,732 after minute 10).
- Private bytes: 14,204 MB at 10 min, 14,291 MB at 110 min, +87 MB over 100 min. No leak trend.

**Against the 83aa7652 lake soak** (Nov 25, same args except crew):
- Then: 53.7 fps, p99 23.0, max 48.7; GPU 18.1, game 9.8, render 18.6 ms.
- Now: 51.3 fps (-2.4), p99 24.0, max 45.6; GPU 18.9, game 11.7, render 19.5 ms.
- All three times are up by 0.8 to 1.9 ms, so the frame rate is lower. It's as steady as before, with no new spikes and no leak.

## 2. 60 min Galveston soak

Queued after the #859 reshoot. It will be added here.
