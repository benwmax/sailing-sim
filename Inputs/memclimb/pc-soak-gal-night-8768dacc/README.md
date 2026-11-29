# 2 h Galveston night soak on main 8768dacc, PC RTX 4090, Nov 29 2026

**Package:** `Packaged\Windows-8768dacc` (Development, main with #852's upload-heap ini).
**Run:** 3840x2160 Ultra at 100%, Galveston (`-SailingWorld=1`), `-SailingHour=22 -SailingLightsOn`, the deep-water start
-20900 N 23500 E heading 120 (today's daytime soak's), `-SailingDemo`, crew off, `-SailingBench=7200 -SailingBenchTrace`.
Weather: the session's default (AfternoonBreeze at 22:00). 05:11 to 07:11 UTC. (A first try on Nov 28 was stopped at
minute 6 for Bean's pause; this is the full rerun from zero.) Bean's Saved held aside and restored (7B5CA7BE). Exit 0, no
crash; the only ensure is the frame-0 PSO-precache one every run on this PC logs.

## Memory (outside, every minute: `memory.csv`; every 5 min: `memory-5min.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 3 | 4178 | 13581 |
| 10 | 3621 | 13008 |
| 30 | 3685 | 13025 |
| 60 | 3750 | 13093 |
| 90 | 3785 | 13086 |
| 120 | 3748 | 13043 |

Minute 3 to 120: -4.6 MB/min (the first 10 minutes settle -570 MB); minute 60 to 120: **-0.8 MB/min. Flat** at night with
every light on.

## Frames (`-SailingBenchTrace`, 30 s to the end)

- 415,291 frames, **mean 58.0 fps, p99 24.2 ms**; 11 frames over 50 ms, 3 over 100 ms (max 135.9 ms, all in the first
  20 minutes).
- Per 10 minutes (`fps-per-10min.csv`): 60.4 down to 54.9-56.2 fps over the second hour, p99 22.9-25.4 ms. The boat sailed
  about 5 km west (23500 E to 18356 E at the far point), toward the lit western shore, which is the likely cause; it isn't a
  memory effect (memory flat).

## Track (`track.csv`)

- 11.2 km in two hours (light night air: 11-45 m a minute in the first 14 minutes), -21649..-20083 N, 18356..23514 E.
- **No grounding:** no aground lines; 16 shallow-water bear-aways; the one 5 m minute (4260 s) is a bear-away from shallow
  water with a runabout keeping clear, 110 m on either side.
