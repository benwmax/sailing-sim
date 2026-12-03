# Dec 9 rehearsal: 2 h Galveston soak on main 88ddd68a (PC, Dec 2 2026, 16:25-18:25 local)

**Run:**
- Package `Packaged\Windows-main-88ddd68a` (Development).
- The Galveston soaks' Bolivar Roads deep-water start, demo autopilot, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=7200 -SailingBenchTrace`, plus private memory every minute (`args.txt`).
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: the full 2 h, exit 0, no crash, no grounding

**Whole run:**
- 50.3 fps, p99 25.6 ms, max 65.6 ms (bench result).
- From the trace: GPU 19.3 ms, game thread 15.5 ms, render thread 19.8 ms.

**Crashes:** none. The crash folders hold only the frame-0 ensures every run on this PC logs. No grounding line in the log.

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 51.8 | 19 | 6 | 807.5 (load) |
| 10-20 | 51.7 | 28 | 3 | 62.9 (tide step) |
| 20-30 | 51.2 | 8 | 0 | 36.1 |
| 30-40 | 50.8 | 2 | 0 | 30.7 |
| 40-50 | 50.4 | 3 | 1 | 54.1 (tide step) |
| 50-60 | 50.4 | 18 | 0 | 37.0 |
| 60-70 | 48.6 | 28 | 0 | 38.7 |
| 70-80 | 49.1 | 50 | 1 | 51.2 |
| 80-90 | 49.7 | 61 | 0 | 43.0 |
| 90-100 | 49.7 | 40 | 0 | 41.5 |
| 100-110 | 50.0 | 69 | 0 | 41.3 |
| 110-120 | 50.1 | 42 | 0 | 36.9 |

## Hitches over 45 ms after the load (`frames-over-30ms.csv`)

| When | Frame | game / render ms | What |
|---|---|---|---|
| 817 s | 62.9, 52.5, 52.6 | render 52-67 | **the tide step** to -24 cm (logged at frame 42318) |
| 2968 s | 54.1 | render 54.9 | **the tide step** to -22 cm |
| 4330 s | 51.2 | **game** 52.8 | one game-thread frame |
| 7203 s | 1298 | | the bench writing its results at exit |

- **The tide steps are the only render-thread hitches over 50 ms.** That's the pattern #846 targets: on the PC it took the step from about 54 to about 35 ms (`../../pr846/pc-abbcabf9/`). #846 isn't in 88ddd68a.
- From minute 60 on, the frames over 30 ms rise (28-69 per 10 min, against 2-28 before), all under 44 ms. The fps dips 1-2 below the first hour. That's the boat's course into busier water, not a climb: memory is flat.

## Memory (`memory.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 10 | 3,855 | 14,607 |
| 30 | 3,973 | 14,607 |
| 60 | 3,935 | 14,564 |
| 90 | 3,990 | 14,623 |
| 110 | 4,004 | 14,639 |

Private bytes are +32 MB from minute 10 to 110. **No leak.**

**Against the 806d5bb7 Galveston soak** (1 h, Dec 1): 49.7 fps, p99 25.1. Today's first hour runs 50.4-51.8 fps.

`end-frame.webp` is the bench's last frame.
