# 90 min Lake Ray Hubbard Thunderstorm soak on main 8768dacc, PC RTX 4090, Nov 29 2026

**Run:** `Packaged\Windows-8768dacc`, 3840x2160 Ultra at 100%, `-SailingWorld=Lake -SailingLaunch=1 -SailingDemo -SailingHour=15
-SailingWeather=Thunderstorm`, crew off, `-SailingBench=5400 -SailingBenchTrace` (`args.txt`). 07:11 to 08:41 UTC. Bean's
Saved held aside and restored (7B5CA7BE). Exit 0, no crash, no capsize; the two frame-0 ensures every run logs.

## Read this first: the storm lasted about 6 minutes of the 90

The Thunderstorm preset's front reached the launch spot at once and passed. The far-lights log line's visibility
(`visibility-utc.csv`, every 5 s) was 1-3 km from 07:12 to 07:16 UTC and back to 20 km by 07:18, then 20 km to the end.
So rain, spray and lens water ran for the first ~6 minutes only; the other 84 minutes were the clearing breeze. A soak
that keeps her in the storm needs the storm held (for example `-SailingStormDelay` repeated, or a real stormy day): not run.

## Memory (outside, every minute)

| Minute | Working set MB | Private MB |
|---|---|---|
| 3 | 4214 | 15358 |
| 10 | 3458 | 14557 |
| 30 | 3471 | 14576 |
| 60 | 3495 | 14630 |
| 75 | 3582 | 14752 |
| 90 | 3567 | 14771 |

After the storm settles (minute 10): **+2.7 MB/min** to the end (+214 MB in 80 min; +122 MB of it between minutes 60
and 75). Small, but not flat like the other three soaks today; worth a longer clear-weather lake run to see if it keeps going.

## Frames (30 s to the end)

- 274,073 frames, **mean 51.0 fps, p99 24.1 ms, max 76.3 ms**; 6 frames over 50 ms, none over 100.
- Per 10 minutes: 47.7 fps in the storm's first 10 minutes, 49.7-52.9 after.

## Track

- 5.4 km in 90 min, steadily north-west (1257 N -1172 E at 14 min to 4365 N -3566 E at 85 min), often only 16-30 m a
  minute: slow, but moving every minute. No aground lines; 3 shallow-water bear-aways.
