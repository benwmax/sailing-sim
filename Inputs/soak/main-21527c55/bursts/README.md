# Tracing the two 21527c55 lake-soak bursts (PC, Dec 2 2026, 09:41 to 09:48 local)

**Target** (`../README.md`):
- **A:** 966-973 s into the soak. Game-thread bound, worst 160.8 ms. The boat was around (-918..-1031 N, -507 E).
- **B:** 5752-5760 s. Render-thread bound, worst 843.6 ms. The boat was around (-1797 N, -1332 E) to (-1671 N, -1403 E).

**Method:**
- Package `Windows-main-88ddd68a` (main 88ddd68a is 21527c55 plus #865).
- 4K Ultra, Lake demo, crew off, 150 s bench.
- `-trace=cpu,frame -statnamedevents` plus `-SailingBenchTrace`.
- Each run starts where the soak's boat was about a minute before its burst, on the soak's heading there, at the soak's clock hour then (`args.txt`):
  - **A:** `"-SailingStartAt=-810.7,-486.5,191" -SailingHour=15.25` (the soak at 900 s).
  - **B:** `"-SailingStartAt=-1797.0,-1332.1,331" -SailingHour=16.58` (the soak at 5700 s, just after a tack).
- Insights exported the game-thread ticks (`burst*-ticks.csv`), then the timing events of the four longest ticks on the game and render threads.

## Result: neither burst reproduced

| Run | Frames 5-150 s | Over 30 ms | Worst 5-150 s | Where the boat went |
|---|---|---|---|---|
| A | 7,513 | 0 | **25.9 ms** | (-811, -487) → (-910, -482) at 60 s → (-1011, -444) at 120 s. **It sailed through burst A's stretch** (the soak was at -918, -508 at its 960 s), within about 25 m of the soak's track. |
| B | 7,288 | 1 | 41.4 ms | (-1797, -1332) → (-1875, -1362) at 60 s → (-1842, -1419). **The demo sailed south and west, not north-west as in the soak**, so it never reached burst B's stretch. |

**The longest ticks in the traces are not bursts:** load at 8-10 s (800, 376 and 153 ms in A; 891, 379 and 173 ms in B) and the bench's exit write at about 153 s (1.1 s in both). So the exported per-scope files would only describe load and exit, and I haven't included them.

**What this says:**
- **Burst A isn't tied to the place or the clock hour.** The same stretch of water at the same hour was clean. It looks tied to time into the session (about 16 minutes in), or to something that built up over it: streaming, garbage collection, the weather's timeline, the birds.
- **Burst B is untested.** The demo autopilot doesn't replay the soak's tacks from a mid-course start.

**What would catch them:**
- **The soak itself, traced late.** Rerun the 2 h lake soak from launch and start an Insights trace before each burst:
  - With `-trace=cpu,frame` from launch: about 0.2 GB a minute (these 2.8 min traces were 0.51-0.53 GB), so roughly 4 GB to minute 20, and about 20 GB to minute 100.
  - Or with a `Trace.Start cpu,frame` console command at about 15 min and at about 95 min, if the package takes console input.
- For A alone, a 20-minute traced run from launch (about 4 GB) would cover it.

Neither is queued. Tell me which you want.

## From launch, burst A: the soak's exact course, 20 min traced (Dec 2, 09:56-10:16 local)

**Run:** `Windows-main-88ddd68a` with the soak's own args (`args-from-launch.txt`), plus `-SailingBench=1200 -trace=cpu,frame -statnamedevents`.

The trace is **3.87 GB** (`Artifacts\bench\bt2\traces\fullA.utrace`). It's kept on the PC; I won't delete it without Bean's word.

**The course matched the soak:**
- 900 s: (-809.0 N, -485.5 E), against the soak's (-810.7, -486.5).
- 960 s: (-915.4, -505.8), against (-918.2, -507.8).
- 1020 s: (-1030.3, -505.6), against (-1031.0, -506.2).

**Burst A did not happen:**
- Over 900-1100 s, the worst frame was 39 ms and none was over 45 ms.
- Over the whole run (10-1195 s): 51.6 fps, 11 frames over 30 ms, none over 45 ms, max 44.0 ms (`fullA-frames-over-25ms.csv`).

So burst A doesn't come back on 88ddd68a. That holds for the same course, the same place, the same time into the session and the same clock hour, with the trace running. The trace's own overhead may shift timings slightly, but a 160 ms, 7 s burst would still show.

Either it was a one-off in the 21527c55 run, or something #865 changed removed it. I can't tell which from here. A 20-minute untraced run on `Windows-main-21527c55` would separate them, if it matters.

**What the slowest frames that remain are** (the two longest ticks after load, self time per scope worked out from the exported events):

| Tick | Frame | Render thread, largest self times | Game thread |
|---|---|---|---|
| 342 s | 44.0 ms | **UpdateDistanceFieldObjectBuffers 17.4 ms**, ParallelFor 8.0, GlobalDistanceFieldUpdate 7.3, UpdateSection RT 6.5 | idle 32 ms (waiting); TrafficBoatStep 4.1, Sailing_Water 3.6 |
| 922 s | 39.0 ms | **UpdateDistanceFieldObjectBuffers 14.2 ms**, GlobalDistanceFieldUpdate 7.7, UpdateSection RT 7.5, ParallelFor 5.3 | idle 28 ms; WindMapRows 3.8, TrafficBoatStep 3.1, Water 3.0 |

The occasional 35-44 ms frames on the lake are the render thread refreshing the distance-field scene: `UpdateDistanceFieldObjectBuffers` plus `GlobalDistanceFieldUpdate`, about 21-25 ms together. That's the instance re-send pattern CLAUDE.md describes under the re-centre hitch.

## From launch, burst B: the soak's course for 101 min, traced from 89 to 101 min (Dec 2, 10:20-12:02 local)

**Run:** `Windows-main-88ddd68a`, the soak's own args, `-SailingBench=6100`.

**The trace window:** `-SailingExecAt="5340:Trace.File+<path>+cpu,frame;6060:Trace.Stop"`. The log confirms "Trace started" at bench 5340 s and "Trace.Stop" at 6060 s. That traced 12 minutes into **2.14 GB** (`Artifactsencht2	races\lateB.utrace`). It's kept.

**Burst B did not happen, and nothing like it did:**
- 5700-5800 s: the worst frame was 27 ms, none over 45 ms.
- Whole run, 10-6095 s: 52.2 fps, p99 22.9 ms, 77 frames over 30 ms, only 3 over 45 ms (46.6 at 332 s; 51.2 and 49.7 at 1013-1015 s), max 51.2 ms (`lateB-frames-over-30ms.csv`).
- Memory per minute is in `lateB-memory.csv`.

**But the course didn't hold for 95 minutes:**
- The boat matched the soak at 900/960 s within 3 m.
- By 5700 s she was at (-1730.5 N, -1100.9 E), against the soak's (-1797.0, -1332.1). The demo autopilot's tacks drift apart over an hour and a half.
- So this run never sailed burst B's stretch. It does show 101 minutes on 88ddd68a with no burst anywhere.

**The scope export for B failed:** the trace stops mid-frame, so the last tick ends at "+inf", and my export step choked on that number. With no frame over 27 ms in the traced window, there was no long tick worth naming. The trace is there if anyone wants it opened.

## Summary of the burst hunt

- **On 88ddd68a, over 20 + 101 minutes of the soak's course from launch (plus the two mid-course starts):** no burst. The worst frame anywhere was 51 ms, against the soak's 161 ms (A) and 844 ms (B).
- **Burst A's stretch was sailed on the same course at the same time into the session:** clean.
- **Burst B's stretch wasn't reached:** the demo course drifts over 95 minutes.
- **What's left:**
  - The bursts were one-offs on the 21527c55 run, or #865 (the only merge between 21527c55 and 88ddd68a) changed something.
  - An untraced 2 h soak on `Windows-main-21527c55` would show whether that build bursts again. Not queued.

## Repeat 2 h soak on 21527c55, untraced (Dec 2, 12:25-14:25 local). Recorded as is: Bean asked to set the bursts aside

**Run:** `Windows-main-21527c55`, the original soak's exact args (`repeat-soak-args.txt`).

**Result:**
- The full 2 h, exit 0.
- 51.5 fps, p99 22.4 ms, max 52.7 ms.
- After minute 10: 88 frames over 30 ms, 5 over 45 ms. **No burst like A (161 ms) or B (844 ms).**
- Private memory: 14,122 MB at min 10, 14,263 MB at min 110 (`repeat-soak-memory.csv`).

So the same build, args and course gave no burst the second time: on this evidence, the original bursts were one-offs.

No further burst work unless asked (Bean, Dec 2 20:40 UTC: "ignore the bursts for now").
