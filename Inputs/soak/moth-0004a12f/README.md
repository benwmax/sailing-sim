# Moth soak rerun on #877 at 0004a12f + main (PC, Dec 3 2026, 06:56-07:26 local)

**Run:**
- #877's tip 0004a12f merged with origin/main b5d94fea5. MSVC build clean (0 warnings); packaged `Windows-pr877-0004a12f`.
- 30 min at 4K Ultra, the same recipe as `../moth-a2e3babd/`: `-SailingWorld=Lake -SailingLaunch=1 -SailingBoat=Lacewing -SailingWindFrom=270 -SailingWind=14 -SailingTWA=100 -SailingHoldTWA=100 -SailingDemo`, crew shown (`args.txt`).
- `-SailingCapture=Chase` was added for the per-frame telemetry, so **the fps below is from the Chase capture view without HUD**.
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: she sailed the whole 30 minutes in open water

**Track and depth** (`positions.txt`; `depths.csv`: the lake bake's depth below the pool at each minute's position, nearest cell and the shallowest of its 3x3; lake level offset 0.00 m):
- She sailed the lower lake the whole run, between -2,244 and 630 N and -560 and 740 E, about 270-650 m a minute. Mean speed over ground 16.8 kn, top 26.3 kn.
- At the end of the bench she was still foiling at 22.4 kn. The end frame (`end-frame.webp`) shows her up on her foils in open water; the sailor isn't in view from this side.
- **Minimum depth 3.37 m** (3x3) at 1260 s (-2,072 N, 560 E).
- **Under 4 m at 1 of the 31 positions** (that one). The next shallowest is 4.33 m at 780 s; everything else is 5.6-13 m.
- The a2e3babd run went onto the bank at minute 12 and stayed there.

**The demo's log** (`demo-log-lines.txt`):
- **"Demo: stuck … restarting from the launch": 0 lines.** She never got stuck.
- **"Demo: shallow water ahead … bearing away": 7 lines.** At 193 s (-1238 N, 360 E), 442 s (-1765 N, 98 E), 695 s (-1181 N, 457 E), 934 s (-1813 N, 389 E), 1091 s (-1014 N, 460 E), 1386 s (-1028 N, 703 E) and 1650 s (-1724 N, 113 E), bearing away to TWA 90, -150, 90, -90, 90, 90 and -120.
- So the 800 m lookout turned her off the shore seven times.

## Capsizes (the telemetry's `capsized` flag, `capsizes.csv`)

- **14 capsizes in 30 min, 22.4 s down in total, each up again in 1.3-1.8 s.**
- At 307, 414, 446, 808, 903, 939, 1062, 1213, 1223, 1374, 1622, 1655, 1732 and 1780 s.
- No long stretches down, no repeated capsizes in one place. Max heel 89.8 deg.

## Performance (Chase capture view, no HUD, 4K Ultra)

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 51.6 | 34 | 7 | 900.3 (load) |
| 10-20 | 51.4 | 34 | 3 | 998.9 |
| 20-30 | 53.0 | 26 | 0 | 38.4 |

- **Whole run:** 52.0 fps, p99 23.1 ms. Game 9.5 ms, render 19.2, GPU 18.6.
- **One stall at 657 s:** a 140 ms frame (render 114, GPU 109), then a **999 ms frame** with render 194 and game 23. It's a render-thread and GPU stall, not the game thread. Nothing is logged at that moment, so it reads like a one-off pipeline or shader compile hitch. It's not repeated in the run.
- **Memory:** private 14,045 MB at minute 9, 14,001 at 19, 14,035 at 29: flat.
