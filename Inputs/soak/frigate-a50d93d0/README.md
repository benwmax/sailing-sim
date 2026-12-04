# 30 min frigate (Commonwealth) Gulf soak on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 06:55-07:25 local)

**Run:**
- Packaged Development `Windows-a50d93d0`. The log confirms "Boat ready: Commonwealth".
- `-SailingWorld=Gulf -SailingLaunch=2 -SailingBoat=Commonwealth -SailingDemo`, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=1800 -SailingBenchTrace -SailingCapture=Chase`, for the telemetry.
- Exit 0. Bean's Saved was held and restored (7B5CA7BE).

## Sailing (telemetry, about 1,800 s): not in irons, but slow, pinched close to the wind

| | |
|---|---|
| mean STW | **1.41 kn** (max 3.55) |
| time under 1 kn | **627 s (34.8%)**, longest 57 s (1,440-1,497 s) |
| head to wind (\|TWA\| < 35 and STW < 1 kn) | 95 s (5.3%), longest 22 s |
| \|TWA\| | median **50 deg** (min 15, max 75) |
| heel | max 12.2 deg |
| capsizes | none |

**By 5 minutes:** STW 0.9-1.7 kn, |TWA| 47-53, under 1 kn 29-50%. **The last 60 s:** 2.11 kn, |TWA| 57, heading 236, TWS 12.5.

The demo holds her at about 50 deg to the true wind, which is close-hauled for a square-rigger. She makes little way and is under 1 kn a third of the time. She doesn't stall head to wind the way the Lagoon and Hobie did on the lake; her stall is a slow crawl at 50 deg.

`end-frame.webp` (chase capture): she is under full sail broadside to the camera, upright, square sails drawing.

## Frame times (bench result)

| | |
|---|---|
| fps | **54.1** |
| p99 | 23.05 ms |
| longest in the window | 47.3 ms |
| frames over 45 ms after 20 s | 1 (766 s, render and GPU-bound, GPU 42.6 ms) |
| game | 11.27 ms (p99 17.58) |
| render | 18.47 ms |
| GPU | 18.02 ms (base 3.88, clouds/fog 4.76, **water 0.64**, total 14.73) |

**Memory (private):** 13,505 MB at minute 1, 13,631 at 10, 13,893 at 20, 13,766 at 30. +261 MB over the run, the peak at 20 min; no steady climb.
