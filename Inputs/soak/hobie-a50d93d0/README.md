# 30 min Hobie 16 lake soak on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 03:35-04:06 local)

**Run:**
- Packaged Development `Windows-a50d93d0`.
- `-SailingWorld=Lake -SailingLaunch=1 -SailingBoat=Hobie -SailingDemo`, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=1800 -SailingBenchTrace`, memory every minute.
- The log confirms "Boat ready: Hobie 16". Exit 0. Bean's Saved was held and restored (7B5CA7BE).

## The headline: the demo spent the soak in irons, drifting backwards

- **Position each minute** (bench log): she went from 630 N -560 E to 1290 N -593 E. That is about 660 m in 30 min, steadily north at 13-38 m a minute (about 0.7 kn).
- **The wind:** from 180 (S), 14 kn gusting 16 per the HUD. Her steady northward track is downwind.
- **The end frame** (`end-frame.webp`, HUD on):
  - heading 200 T, apparent wind 3 deg, speed **-0.5 kn**, VMG -1.0 kn;
  - telltales panel "In irons - port";
  - the coaching tip "Stuck head to wind: push the tiller toward the boom and back the jib".
- **Read together**, the demo pilot put her head to wind and never bore away. She sailed backwards downwind for the whole run.
- **The log has no "Demo stuck" line**, and no other demo or capsize line. Its LogSailing lines are only far lights, water bounce, wildlife, positions and traffic calls.
- **Capsizes:** none logged, and none likely while drifting in irons. The bench has no telemetry outside capture mode, so this isn't confirmed frame by frame.

## Frame times (bench result, 1,800 s measured)

| | |
|---|---|
| fps | **50.0** (avg 20.0 ms) |
| p99 | **24.1 ms** |
| longest in the measured window | 35.1 ms |
| frames over 45 ms after the first 20 s | **0** (the 895 ms frame is load; the 1,114 ms frame at 1,803 s is the ProfileGPU capture after the window) |
| game thread | 11.03 ms (p99 16.57) |
| render thread | 19.99 ms |
| RHI | 7.14 ms |
| GPU frame | 19.45 ms |

**GPU slices:** base 4.48, lumen 1.15, **water 1.90**, clouds/fog 4.10, post 2.74, other 1.72 (total 16.08 ms).

**By 10 minutes:** 50.7 / 50.1 / 49.1 fps. Over 30 ms: 19, 3, 2.

## Memory (game process)

Private memory went 14,597 MB at minute 1, 14,278 at 11, 14,357 at 21, 14,397 at 30. Working set 4,109 to 3,800 MB. **Flat, no growth.**
