# Moth soak rerun on #877 (a2e3babd, "the demo rights a capsized boat; a foiler's lookout from 15 s, 800 m ahead") + main (PC, Dec 3 2026, 05:15-05:46 local)

**Run:**
- #877's tip a2e3babd merged with origin/main b5d94fea5. MSVC build clean; packaged `Windows-pr877-a2e3babd`.
- 30 min at 4K Ultra: `-SailingWorld=Lake -SailingLaunch=1 -SailingBoat=Lacewing -SailingWindFrom=270 -SailingWind=14 -SailingTWA=100 -SailingHoldTWA=100 -SailingDemo` with crew shown (`args.txt`).
- **`-SailingCapture=Chase` was added** for the per-frame telemetry (`capsized` is the Quat::Tilt state). So **the fps below is from the Chase capture view without HUD**, not the normal play camera.
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: she sailed 11 minutes, then ended up against the shore and stayed there

**Track and depth** (`positions.txt`; `depths.csv`: the lake bake's depth below the 435.5 ft pool at each minute's position, nearest 5 m cell and the shallowest of the 3x3 around it; the run's lake level offset was 0.00 m):

| Minutes | Where | Depth below pool |
|---|---|---|
| 0-4 | launch 630 N, -560 E, south-south-east to -1,736 N, 509 E, about 600 m a minute (foiling) | 9.3-12.0 m |
| 5 (300 s) | -2,266 N, 590 E | **1.74 m** |
| 6-11 | back north and around (-1,939 to -861 N, 286-821 E) | 12.4 m down to **4.9 m** at 600 s (5.1 at 540 s) |
| **12-30** (720 s on) | **-1,762 to -1,752 N, 743-749 E, moving 0-1 m a minute** | **-0.2 to -1.8 m: above the pool, the bake's land** (3x3 minimum -2.83 m at 1620 s) |

- **Minimum depth: -2.83 m**, so ground above water, at 1620 s.
- **Under 4 m: 20 of the 31 positions.** That's 300 s (1.74 m) and every position from 720 s to the end.
- The bench ends with her at -1,752 N, 749 E, -0.22 kn.
- **End frame** (`end-frame.webp`): the Moth on her side in shallow water against a concrete bulkhead or seawall, reeds beside her, the sailor on the hull.
- **Telemetry from 690 s:** heel 55-80 deg at 0.0-0.6 kn while the wind is 12-17 kn. She was pinned at the bank before the first capsize there.

**So the lookout didn't keep her off this shore.** Between 660 s (-1,506 N, 692 E, 10.3 m) and 720 s she covered about 260 m south-south-east to the bank and stayed. I can't tell from these files whether the guard turned her too late or turned her back into it.

## Capsizes (the telemetry's `capsized` flag, `capsizes.csv`)

- **Before the shore** (0-690 s): **6 capsizes, each up in 1.1-2.0 s** (290, 307, 408, 443, 542 and 685 s). The demo rights her far faster than the 10 s expected.
- **At the shore** (690-1800 s): **109 capsize flags**, 541 s down in total, the longest 34 s. She's righted, falls back against the bank, and so on, to the end.

## Performance (Chase capture view, no HUD, 4K Ultra)

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 50.5 | 41 | 10 | 860.5 (load) |
| 10-20 | 51.5 | 94 | 37 | 95.4 |
| 20-30 | 52.5 | 630 | 41 | 84.5 |

- **Whole run:** 51.5 fps, p99 26.9 ms, max 95.4 ms. Game 10.5 ms (p99 24.0), render 19.2, GPU 18.8.
- The over-30 ms frames climb while she lies against the bank (630 in the last 10 min). These are the capsize and righting cycles with the crew's ragdoll and contact work, not the sailing.
- **Memory:** private 14,211 MB at minute 9, 14,254 at 19, 14,282 at 30 (+71 MB over 21 min, `memory.csv`).
