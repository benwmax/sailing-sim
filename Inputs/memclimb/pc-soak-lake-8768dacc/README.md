# 2 h Lake Ray Hubbard soak on main 8768dacc, PC RTX 4090, Nov 28 2026 (for the Dec 9 comparison)

**Package:** `Packaged\Windows-8768dacc` (Development, main with #852's upload-heap ini, warm).
**Run:** 3840x2160 Ultra at 100%, `-SailingWorld=Lake -SailingLaunch=1 -SailingDemo -SailingHour=15`, crew off,
`-SailingBench=7200 -SailingBenchTrace` (the #808 soak's course, at 4K). 18:31 to 20:31 UTC. Args in `args.txt`.
Bean's Saved held aside and restored (7B5CA7BE). Exit 0, no crash; the only ensures are the two frame-0 ones every run
on this PC logs (PSO precache, OriginMax).

## Memory (outside, every minute: `memory.csv`; every 5 min: `memory-5min.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 3 | 3593 | 14368 |
| 10 | 3490 | 14273 |
| 30 | 3463 | 14214 |
| 60 | 3553 | 14344 |
| 90 | 3543 | 14335 |
| 120 | 3529 | 14352 |

Minute 3 to 120: **-0.14 MB/min**; minute 60 to 120: +0.12 MB/min. Flat.

## Frames (`-SailingBenchTrace`, 30 s to the end)

- 355,524 frames, **mean 49.6 fps, p99 23.2 ms, max 63.5 ms**; 32 frames over 50 ms, none over 100 ms.
- Per 10 minutes (`fps-per-10min.csv`): 49.0 to 50.3 fps, p99 22.8 to 23.6 ms. No drift.

## Track (`track.csv`, one line a minute)

- 12.8 km sailed, inside -2299..630 N, -620..305 E (map frame, origin Rush Creek YC).
- **No grounding:** no aground lines; every minute moved at least 20 m (the short minutes are tacks); the demo bore away
  from shallow water 20 times and never stopped.
