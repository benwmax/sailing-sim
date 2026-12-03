# Dec 9 rehearsal: 30 min Moth soak on main 88ddd68a (PC, Dec 3 2026, 01:09-01:40 local)

**Run:**
- `Packaged\Windows-main-88ddd68a`, `-SailingBoat=Lacewing`, Lake launch 1, 14 kn, `-SailingTWA=100 -SailingHoldTWA=100`, demo, 14:00, crew shown, 4K Ultra at 100%.
- `-SailingBench=1800`, memory every minute (`args.txt`, `memory.csv`).
- Bean's Saved was held aside and restored (7B5CA7BE).

## Result: exit 0, no crash, but the Moth capsized in the second minute and lay there for the rest of the run

**Positions** (`positions.txt`, the bench's line each minute):
- **0 s:** launch at 630 N, -560 E.
- **60 s:** 707 N, -69 E. That's 497 m in a minute, about 16 kn: she was foiling, on the held TWA 100 to the east.
- **120 s:** 720 N, -49 E, 24 m further, then **0.0-0.2 m a minute from 180 s to 1800 s**.
- **End frame** (`end-frame.webp`): she's capsized on her side in 9 ft of water, a few tens of metres off a wooded shore with a dock. The HUD reads -0.1 kn, heel tip "Heeling too much", "X Right the boat", true wind 5 kn S G5 (the shore's lee).
- **Bench:** `max_heel_deg` 85.2, `final_kn` 0.04.

**Why:**
- The demo holds TWA 100 with no turn. From launch 1 in a southerly that course runs her east-north-east into the shore inside two minutes.
- Near the bank the wind drops into the lee, and she went over. Nothing in the demo rights a capsized Moth, so she stayed down.
- That's a course problem, not a crash. But this run is **not a 30-minute sailing soak**: 28 of its 30 minutes are a capsized boat lying still.

## Performance (valid only as "a capsized Moth by the shore", 4K Ultra)

| Minutes | fps | frames over 30 ms | over 45 ms | longest ms |
|---|---|---|---|---|
| 0-10 | 44.5 | 18 | 9 | 853.2 (load) |
| 10-20 | 45.7 | 5 | 1 | 77.1 (at 1131 s: game 50.9 ms) |
| 20-30 | 46.6 | 4 | 0 | 30.6 |

- **Whole run:** 45.6 fps, p99 26.5 ms, max 476.6 ms (the load). Game thread 10.5 ms, render 21.9, GPU 21.3: render- and GPU-bound.
- **Memory:** private 14,344 MB at minute 10, 14,410 at 20, 14,421 at 30 (+77 MB). Not a leak signal over this short, mostly static run.
- `foreground` 0.000: the window wasn't in front.

## For a real Moth soak

- Hold a course that stays in open water for 30 min. Two options: a reach across the lake's long axis with the demo's tacking, or a start whose TWA 100 heading points down the lake rather than at the near shore.
- Count capsizes by `Quat::Tilt` (heel reads near 0 on a turtled boat).
- Rerun on the newest main once the course is chosen. Not queued: tell me the launch and TWA.
