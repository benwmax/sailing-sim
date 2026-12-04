# 30 min Lagoon 42 lake soak on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 06:24-06:55 local)

**Run:**
- Packaged Development `Windows-a50d93d0`. The log confirms "Boat ready: Lagoon 42".
- `-SailingWorld=Lake -SailingLaunch=1 -SailingBoat=Lagoon -SailingDemo`, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=1800 -SailingBenchTrace -SailingCapture=Chase`: the chase capture view, for its per-frame telemetry.
- Exit 0. Bean's Saved was held and restored (7B5CA7BE).

## Does she end in irons? Yes. She spends almost the whole soak head to wind, going backwards.

From `soak30-lagoon.telemetry.csv`, about 1,800 s:
- **The start:** running at TWA 166-177 and 3.0-3.8 kn for the first seconds.
- **Then she comes head to wind and stays there:** |TWA| under 35 deg for **97%** of the run, sternway (STW below 0) for **95%**, mean STW **-1.48 kn**.
- **By 5 minutes:** mean |TWA| 4-19 deg, STW -1.0 to -1.9 kn.
- **The last 60 s:** STW -1.10 kn, |TWA| 13 deg, heading 189, TWS 12.2 kn.
- **Under 1 kn** (absolute) 230 s (12.8%), longest 30 s. That figure understates the stall, because she mostly drifts astern faster than 1 kn.
- **Capsizes:** none.
- **The log has no "Demo stuck" line.**
- **`end-frame.webp`** (chase capture, no HUD): she lies head to wind with both sails sheeted in, close to the shore and a pier on her right.

This is the same failure as the Hobie 16 soak (`../hobie-a50d93d0/`): the demo pilot never bears away once she is head to wind at lake launch 1 in the southerly. The Hobie at TWA 60 from launch 2 is next in this queue.

## Frame times (bench result)

| | |
|---|---|
| fps | **58.2** |
| p99 | 21.55 ms |
| longest in the window | 67.3 ms |
| frames over 45 ms after 20 s | 3 (one moment at 967 s) |
| game | 10.91 ms (p99 16.39) |
| render | 17.17 ms |
| GPU | 16.66 ms (water slice 0.70; total 13.74) |

**Memory (private):** min 1 14635.5 MB, min 10 14115.6 MB, min 20 14193.7 MB, min 30 14270.5 MB. No growth.
