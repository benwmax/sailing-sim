# #889 at bac9e165 + main 76112d6e (PC, Dec 4): lee-side bow crash with debug

- Merge: HEAD 8a8bddb2 (parents bac9e165, 76112d6e), clean.
- MSVC build: succeeded, 0 warnings, 0 errors. No tests run (build and package only, per the brief).
- Package: Windows-pr889-bac9e165-m76112d6e. J/22, Gulf launch 2, Ultra, 1080p, hour 15, Chase capture, 45 s warm-up, `-SailingDebugBowCrash` on every run.
- Lee side: `-SailingCaptureBearing=30` (lee bow) and `=90` (lee abeam). Every shot also taken with `-SailingClassicBowCrash`.

## Telemetry at the still (about 49 s)

| shot | #889 STW / heel | classic STW / heel |
|---|---|---|
| slam b30 (16 kn, 1.5 m swell, TWA 45) | 5.89 kn / 11.9 | 5.39 / 11.8 |
| slam b90 | 5.61 / 12.0 | 5.54 / 11.7 |
| wall b30 (26 kn, TWA 110, spinnaker) | 7.50 / 14.8 | 6.49 / 3.1 |
| wall b90 | 7.15 / 6.5 | 7.85 / 16.3 |
| heel b30 (23 kn, TWA 50) | 7.15 / 10.9 | 7.14 / 10.8 |
| heel b90 | 7.14 / 10.7 | 7.17 / 11.0 |

Slam sits in the asked 5-6 kn. The wall at 26 kn only reaches 7-8 kn (not a speed wall in the planing sense; the J/22 is a displacement boat), and the spinnaker runs roll a lot (heel 3-16 at the still moment). Heel at 23 kn TWA 50 settles near 11, not 15.

## BowCrash debug lines

47 once-a-second lines per still run (58 in the clip run); classic runs log none, as expected. Sums over each run:

| run | slaps | max closing m/s | spray thrown | refused | seconds with a slap |
|---|---|---|---|---|---|
| slam b30 | 80 | 3.80 | 12528 | 0 | 21 |
| slam b90 | 56 | 3.82 | 9824 | 0 | 17 |
| slam clip (b30) | 25 | 2.30 | 6629 | 0 | 9 |
| wall b30 | 147 | 4.16 | 20803 | **841** | 29 |
| wall b90 | 144 | 4.16 | 20813 | **976** | 33 |
| heel b30 | 96 | 3.18 | 13866 | 0 | 23 |
| heel b90 | 85 | 3.18 | 12143 | 0 | 24 |

Only the wall runs hit the pool limit (spray refused 841 and 976). Typical lines, quoted:

    slam-b30:  BowCrash debug: 1.0 s entries 21 slaps 7 max closing 3.80 m/s bow spray thrown 742 refused 0 (pool share)
    slam-b30:  BowCrash debug: 1.0 s entries 0 slaps 0 max closing 0.00 m/s bow spray thrown 0 refused 0 (pool share)
    wall-b30:  BowCrash debug: 1.0 s entries 14 slaps 5 max closing 4.16 m/s bow spray thrown 294 refused 0 (pool share)
    heel-b30:  BowCrash debug: 1.0 s entries 25 slaps 6 max closing 1.73 m/s bow spray thrown 732 refused 0 (pool share)

Every line of every run is in bowcrash-debug-lines.txt.

## Slam clip (10 s, fixed step, bearing +30)

STW 4.80-6.37 kn (mean 5.62), heel mean 14.5; identical in both takes. Contact sheets: slam-clip-sheet.webp, slam-clip-classic-sheet.webp (every 10th frame).

Burst crop, full size (640x360 from 1920x1080, frame 18 = 1.8 s into the clip, the frame where the water area differs most between the takes): slam-clip-burst-crop.webp vs slam-clip-burst-crop-classic.webp. #889 throws a thin sheet of spray forward off the forefoot; classic shows a foam patch at the same spot. The difference is small at this distance.

## Files

- slam/wall/heel -b30/-b90 -pair.webp: left #889, right classic.
- bowcrash-debug-lines.txt, slam-clip sheets, burst crops.
