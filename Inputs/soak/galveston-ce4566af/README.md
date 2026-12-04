# 1 h Galveston Bay soak on main ce4566af, 4K Ultra (PC, Dec 3 2026, 18:03-19:04 local)

**Setup:** packaged Development `Windows-ce4566af`.
- Args: `-SailingBench=3600 -SailingBenchTrace`, 3840x2160 windowed, `-SailingQuality=Ultra -SailingScreenPct=100`.
- World: Galveston (`-SailingWorld=1`), started in open bay water (`-SailingStartAt=-20900,23500,120`, the earlier soaks' deep-water start).
- J/22 demo, `-SailingHour=15` (the bench reports hour 16.0), crew hidden.
- Exit 0. Bean's Saved was held aside and restored (7B5CA7BE).

## The hour (bench result, 3,599 s measured, 179,024 frames)

| | |
|---|---|
| fps | **49.7** (avg 20.10 ms) |
| p99 | **24.56 ms** |
| longest frame in the measured window | 55.87 ms |
| frames over 45 ms after the first 20 s | **6** (none over 56 ms) |
| game thread | 15.12 ms (p99 22.56) |
| render thread | 20.08 ms |
| RHI | 7.68 ms |
| GPU frame | 19.44 ms |

**GPU slices** (4 ProfileGPU frames after the window):

| base | lumen | water | clouds/fog | niagara | post | other | total |
|---|---|---|---|---|---|---|---|
| 3.84 | 1.07 | 1.90 | 4.36 | 0.01 | 2.68 | 1.57 | 15.43 ms |

**Game thread breakdown:** boat visuals 4.72, water 3.05, rig lines 2.14, traffic 1.93 (traffic step 1.77), boat physics 1.51, sails 1.19, crew 0.30 ms.

**By 10 minutes:**

| Minutes | fps | over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 49.3 | 26 | 7 | 761.3 (in the first 20 s, loading) |
| 10-20 | 49.7 | 40 | 2 | 52.9 |
| 20-30 | 49.5 | 18 | 2 | 50.4 |
| 30-40 | 49.8 | 31 | 1 | 51.2 |
| 40-50 | 49.4 | 35 | 1 | 55.9 |
| 50-60 | 50.5 | 10 | 0 | 33.2 |

The trace's last 1,201 ms frame (3,603 s) is the ProfileGPU capture after the measured window, not a soak hitch.

**The 6 frames over 45 ms after 20 s:**

| s | frame ms | game | render | GPU | bound by |
|---|---|---|---|---|---|
| 698 | 52.9 | 30.6 | 52.9 | 19.3 | render |
| 698 | 50.3 | 16.7 | 50.2 | 19.3 | render |
| 1216 | 46.6 | 45.7 | 21.2 | 20.8 | game |
| 1237 | 50.4 | 50.4 | 17.9 | 19.5 | game |
| 1921 | 51.2 | 52.2 | 24.2 | 19.4 | game |
| 2556 | 55.9 | 39.2 | 61.3 | 19.6 | render |

The trace had no CPU scopes, so these can't be split further.

## Memory (game process)

| minute | working set MB | private MB |
|---|---|---|
| 10 | 3,831 | 14,577 |
| 20 | 3,948 | 14,570 |
| 30 | 3,962 | 14,590 |
| 40 | 3,907 | 14,534 |
| 50 | 3,913 | 14,570 |
| 60 | 3,974 | 14,635 |

**Flat:** private memory stays at 14.5-14.6 GB from 10 to 60 minutes (+58 MB). Minute 0 is the launcher, before the game process.
