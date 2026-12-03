# Dec 9 rehearsal: 1 h Gulf soak, swell 1.5 m, on main 88ddd68a (PC, Dec 2 2026, 22:10-23:10 local)

**Run:**
- Package `Packaged\Windows-main-88ddd68a` (Development).
- `-SailingWorld=Gulf -SailingLaunch=2 -SailingSwell=1.5`, demo autopilot, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=3600 -SailingBenchTrace`, plus private memory every minute (`args.txt`, `memory.csv`).
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: the full hour, exit 0, no crash

**Whole hour:**
- 53.1 fps, p99 23.2 ms, max 93.2 ms (bench result).
- Game thread 13.3 ms (p99 20.4), render thread 18.8, GPU 18.3.
- Game-thread slices: water 2.9, boat visuals 4.0, traffic 1.7, rig lines 1.7, boat physics 1.4.

**Crashes:** no crash folder; the log has only the frame-0 PSO-precache callstack every run here logs.

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 54.1 | 59 | 10 | 598.6 (load) |
| 10-20 | 53.3 | 51 | 6 | 50.7 |
| 20-30 | 52.6 | 47 | 4 | 50.7 |
| 30-40 | 52.6 | 56 | 13 | 93.2 (tide step) |
| 40-50 | 53.0 | 58 | 12 | 51.2 |
| 50-60 | 53.1 | 63 | 20 | 54.0 |

(The last row of the trace, at the bench's exit, is the results write: 1147 ms.)

## The hitches (`frames-over-30ms.csv`)

- **The tide step at 2245 s** (logged "-24 cm", frame 119406) is the only render-thread hitch: seven frames of 49-93 ms of render. It's the same pattern as Galveston's two steps and what #846 targets (54 to 35 ms on the PC). #846 isn't in 88ddd68a.
- **Game-thread spikes of 44-50 ms:**
  - 147 frames over 40 ms of game thread after the load, about one every 10-90 s. The longest is 67.8 ms at 1880 s.
  - Render and GPU stay at 15-21 ms on those frames, so it's work on the game thread.
  - They thicken from minute 40 on (12-20 a 10-min block against 4-13 before).
  - Galveston's 2 h soak had one game-thread frame over 50 ms in two hours, so this is the Gulf's.
  - The bench JSON's slices are hour means and can't name the culprit. Candidates are the ocean's 30 Hz FFT and mask, traffic (1.7 ms mean) or the sea map's rebuilds. A trace of a few minutes (`-trace=cpu,frame`) would name it.

## Memory (`memory.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 1 | 3,683 | 14,030 |
| 11 | 3,063 | 13,368 |
| 31 | 3,118 | 13,490 |
| 51 | 3,211 | 13,577 |
| 60 | 3,209 | 13,579 |

Private bytes climb 211 MB from minute 11 to 60, about 4 MB a minute, and are flat over the last 10 min. The Galveston 2 h run rose 32 MB in 100 min. This is worth watching on a longer Gulf run, but it isn't a clear leak in one hour.

## Notes

- **End state** (`end-frame.webp`): the demo boat at 3.1 kn, head to wind ("Too close to the wind" tip), 61 ft of water. The bench ended mid-tack or in irons: `final_twa_deg` -7.1, `tacked` false. Nothing ran aground.
- **Window:** the bench JSON's `foreground` is 0.000 (the window wasn't in front through the hour). Windows doesn't throttle this game in the background as macOS does, but Gulf fps on a later rerun with the window in front would confirm the 53.1.
- **Against Galveston** (2 h, same package, same day): 50.3 fps there and 53.1 here. That's open sea against the bay's shore detail.
