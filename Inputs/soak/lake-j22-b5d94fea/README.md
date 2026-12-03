# 1 h lake J/22 soak on main b5d94fea (PC, Dec 3 2026, 03:51-04:51 local)

Overnight fill-in (Bean's rule, via the coordinator).

**Run:**
- `Packaged\Windows-b5d94fea` (Development, packaged for the 16-view bench).
- `-SailingWorld=Lake -SailingLaunch=1 -SailingDemo -SailingBoat=J22`, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=3600 -SailingBenchTrace`, memory every minute (`args.txt`, `memory.csv`).
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: the full hour, exit 0, no crash, no grounding

- **Whole hour:** 51.2 fps, p99 23.6 ms, max 59.1 ms. Game 11.9 ms (p99 17.7), render 19.5, GPU 19.0.
- **Groundings:** none. No aground line in the log.
- **Track** (`positions.txt`, each minute):
  - The demo sailed about 100-125 m a minute the whole hour, never stopping.
  - It ran south from the launch (630 N) to about -1,900 N by minute 25.
  - Then it worked back and forth across the lake at about -2,000 to -2,180 N, between -600 and +80 E, to the end. Max heel 25.8 deg; 4.7 kn at the end.

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 50.7 | 20 | 9 | 854.0 (load) |
| 10-20 | 51.7 | 6 | 1 | 45.8 |
| 20-30 | 51.7 | 11 | 1 | 48.2 |
| 30-40 | 50.9 | 9 | 0 | 37.5 |
| 40-50 | 51.1 | 11 | 1 | 45.8 |
| 50-60 | 50.8 | 8 | 1 | 48.0 |

**Hitches over 45 ms after the load** (`frames-over-30ms.csv`):
- Seven frames of 45.8-59.1 ms in the hour, against the Gulf's 147 game-thread frames over 40 ms (`../gulf-88ddd68a/`).
- Three are around 195-214 s (game thread 29-46 ms).
- One render-thread frame of 45.6 ms is at 2892 s.
- The rest are single frames. The 1157 ms at 3603 s is the bench writing its results.

## Memory (`memory.csv`)

| Minute | Working set MB | Private MB |
|---|---|---|
| 10 | 3,666 | 14,259 |
| 30 | 3,660 | 14,218 |
| 50 | 3,737 | 14,362 |
| 60 | 3,664 | 14,255 |

Private bytes are flat: -4 MB from minute 10 to 60. **No leak.**

`end-frame.webp` is the last frame.
