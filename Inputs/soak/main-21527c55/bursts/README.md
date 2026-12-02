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
