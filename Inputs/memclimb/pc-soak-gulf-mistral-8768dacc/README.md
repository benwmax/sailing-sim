# 90 min Gulf Mistral soak on main 8768dacc, PC RTX 4090, Nov 29 2026

**Run:** `Packaged\Windows-8768dacc`, 3840x2160 Ultra at 100%, `-SailingWorld=Gulf -SailingLaunch=2` (the offshore spot),
`-SailingDemo -SailingWeather=Mistral`, J/22, crew off, `-SailingBench=5400 -SailingBenchTrace` (`args.txt`), 11:44 to
13:14 UTC. Bean's Saved held aside and restored (7B5CA7BE). Exit 0, no crash.

## Read this first: the rain was not on throughout

- **The downpour was a squall in the first 6 minutes.** The far-lights log line's visibility (`visibility-utc.csv`, every
  5 s): 6 km at the start, 2-4 km from 11:48:01 to 11:49:56, back to 25 km by 11:50:31, and 25 km to the end (1,004 of
  1,079 samples). That matches the Mistral's squall line (`kSquallArrives`/`kSquallClears`) arriving and clearing,
  not a steady rain. The log has no rain-rate line, so I can't show the steady 1.5 mm/h was on; visibility says the
  heavy rain wasn't.
- **The final frame (`final-frame.webp`) shows the clearing:** the HUD reads 23 kn NW gusting 27 (not the preset's 32
  gusting 40), sky "Mistral · 55°F", blue sky and sun, a breaking sea with caps, spray, no rain or lens drops.
- A soak in steady rain needs the squall cued to stay (`-SailingPrologueStep`-style cue) or a long-raining day: not run.

## Knockdowns

- No capsize: no capsize or turtle lines; the only matching line is the start-up "Crew falls: on".
- **She was knocked down at least once: bench.json `max_heel_deg` 83.6** (crew falls trigger past 55 deg). It doesn't
  say when; the run kept going and ended at 4.1 kn, TWA 59, the demo in irons at the last frame ("You are in irons" tip).

## Memory (outside, every minute)

| Minute | Working set MB | Private MB |
|---|---|---|
| 3 | 3167 | 13571 |
| 10 | 3143 | 13567 |
| 30 | 3187 | 13649 |
| 45 | 3131 | 13594 |
| 60 | 3165 | 13629 |
| 75 | 3224 | 13692 |
| 90 | 3206 | 13675 |

Minute 10 to 90: +1.35 MB/min (+108 MB), wandering ±60 MB. Close to flat.

## Frames (30 s to the end)

- 272,876 frames, **mean 50.8 fps, p99 25.0 ms, max 88.8 ms**; 17 frames over 50 ms, none over 100.
- Per 10 minutes: 49.8 (squall) to 52.0 fps.

## Track

7.3 km in 90 min around -30000 N -8000 E; slow minutes (20-30 m) are tacks and irons. Deep water (59 ft at the end).

## Something to look at

**Brown blotches on the water** in the final frame (`final-frame-crop-brown-blobs.webp`, full resolution): soft
tan-brown patches a few metres across beside and behind the boat, like spray or mist quads lit wrong. Worth a still pair
with `-SailingDebugSpray` / `-SailingNoFarCaps` to see which system draws them.
