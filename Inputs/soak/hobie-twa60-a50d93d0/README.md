# 30 min Hobie 16 soak, lake launch 2, TWA 60 held, on main a50d93d0, 4K Ultra (PC, Dec 4 2026, 07:25-07:55 local)

**Run:**
- Packaged Development `Windows-a50d93d0`. The log confirms "Boat ready: Hobie 16".
- `-SailingWorld=Lake -SailingLaunch=2 -SailingBoat=Hobie -SailingTWA=60 -SailingHoldTWA=60 -SailingDemo`, 15:00, crew off, 3840x2160 Ultra at 100%.
- `-SailingBench=1800 -SailingBenchTrace -SailingCapture=Chase`, for the telemetry.
- Exit 0. Bean's Saved was held and restored (7B5CA7BE).

## Does the irons stall repeat? Yes, for about 10 minutes in the middle, then she gets out of it

| | |
|---|---|
| **time under 1 kn** | **649 s (36.0%)**, longest 55 s (1,125-1,180 s) |
| head to wind (\|TWA\| < 35 and STW < 1 kn) | 646 s (35.8%): nearly all of the slow time is head to wind |
| \|TWA\| under 35 deg (any speed) | 52% |
| sternway (STW < 0) | 49% |
| mean STW | 4.16 kn (median 0.20, max 13.64) |
| capsizes | none (heel max 20.0) |

**By 5 minutes (from the telemetry):**

| s | STW kn | \|TWA\| | under 1 kn |
|---|---|---|---|
| 0-300 | 10.64 | 60 | 0% |
| 300-600 | 8.25 | 119 | 0% |
| 600-900 | 1.97 | 33 | 43% |
| 900-1200 | **-0.78** | **5** | 70% |
| 1200-1500 | **-0.70** | **6** | 76% |
| 1500-1800 | 5.79 | 40 | 27% |
| last 60 s | 9.02 | 60 | 0% |

**What happened:**
- For the first 10 minutes she sails well: 10.6 kn at TWA 60, then a spell at about TWA 119.
- From about 10 minutes she comes up head to wind. From 15 to 25 minutes she sits in irons going backwards (mean -0.7 kn, |TWA| 5-6).
- At about 25 minutes she bears away and finishes back at TWA 60 doing 9 kn (`end-frame.webp`: both sails drawing).
- So from launch 2 with TWA 60 held, the stall comes back but isn't permanent. The launch 1 soak (`../hobie-a50d93d0/`) never got out.
- **The log has no "Demo stuck" line** in either run.

## Frame times (bench result)

54.7 fps, p99 22.52 ms, longest 50.5 ms, 1 frame over 45 ms after 20 s. Game 11.41 ms (p99 17.14), render 18.25, GPU 17.74 (water 0.95, total 14.06).

**Memory (private):** 14,119 MB at minute 1, 14,229 at 10, 14,188 at 20, 13,952 at 30. No growth.
