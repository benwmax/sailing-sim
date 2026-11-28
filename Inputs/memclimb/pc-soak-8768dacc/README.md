# 2 h Galveston soak on main 8768dacc (with #852's upload-heap ini), PC RTX 4090, Nov 28 2026

**Package:** `Packaged\Windows-8768dacc` (Development, built from main 8768dacc on the PC, warm).
**Run:** 3840x2160 Ultra at 100%, Galveston (`-SailingWorld=1`), start -20900 N 23500 E heading 120, `-SailingDemo`,
`-SailingHour=15`, crew off, `-SailingBench=7200 -SailingBenchTrace` (args in `args.txt`). 13:39 to 15:40 UTC.
Bean's Saved held aside and restored (7B5CA7BE). Exit 0, no crash; the only ensure is the frame-0 PSO-precache one every
run on this PC logs. No `.mem.csv` (main has no SoakMemory).

## Memory (outside, every minute: `memory.csv`; every 5 min: `memory-5min.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 3 | 4091 | 14772 |
| 10 | 3800 | 14472 |
| 30 | 3931 | 14475 |
| 60 | 3893 | 14442 |
| 90 | 3888 | 14438 |
| 120 | — | 14502 |

Minute 3 to 120: **-2.3 MB/min** (minute 60 to 120: +1.0 MB/min). Flat: the Galveston climb (+253 MB/min before the ini)
is gone over two hours.

## Frames (`-SailingBenchTrace`, from 30 s)

- 364,615 frames, **mean 50.8 fps, p99 25.6 ms**.
- 14 frames over 50 ms in two hours (53-63 ms, spread about every 8 min, render-thread bound); none over 100 ms except the
  bench's own end-of-run frame at 7203 s (1131 ms, the GPU-slice capture) and the first second of loading.
- Per 10 minutes (`fps-per-10min.csv`): 50.0 to 51.3 fps, p99 24.7 to 26.8 ms. No drift.

## Track (`track.csv`, one line a minute from the log)

- 13.65 km sailed, inside about 2.0 km N-S by 2.1 km E-W (-20900..-22990 N, 23500..25650 E).
- **No grounding:** no aground lines; every minute moved (the low minutes, 4.7 m at 82 and 24.6 m at 114, are tacks back
  on her own track at the box's north edge: 172 m before, 112 m after). The demo bore away from shallow water 19 times
  (`Demo: shallow water ahead`) and never stopped.
