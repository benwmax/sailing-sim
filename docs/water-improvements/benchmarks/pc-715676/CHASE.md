# Residual stutter · actual chase and controls

A normal bench ignores OnLook. The [diagnostic build](PROBES.md) injects look and zoom into the existing pawn, keeping the ordinary chase arm and lag, with no film camera. It bypasses the scripted look rejection in that process only. This tests the camera stack below device input. It does not exercise physical mouse polling, OS presentation or normal gameplay shake. No changes to forces, physics integration or shaders.

[Path samples](chase-path.jpg) · [CPU](drivea.csv) · [GPU](drived.csv) · [GPU with correction](drivee.csv). Real-time timings are [separate](PERFORMANCE.md). Use the adjacent image triplets to check flags. Count a frame once when either region loses >25% at 960 × 540 after area averaging. These regions are exploratory when the boat changes size. Some contain boat, shadow or HUD. Treat a camera change as a discontinuity for both neighbors too.

| Script time after warm-up | Requested movement | 4K CPU A | 4K GPU D | 4K GPU E |
|---|---|---:|---:|---:|
| 0–3 s | +60°/s | 0 | 11 | 2 |
| 3–6 s | ±210°/s, reversing every 0.25 s | 0 | 0 | 0 |
| 6–9 s | +35°/s with zoom in, out, back | 0 | 1 | 0 |
| 9–12 s | Chase ↔ helm every 0.5 s | 6 guards | 6 guards | 6 guards |

First three windows use indices 1–538. Logged positions, rotations, boat and clocks agree across all three runs. Radius about 7.2–40.0 m in the zoom. 308 finest moves, 432 ring events, max step 16.79 m. D and E each had 114 patch moves. All 12 D flags and both E flags were on patch moves. [Frame 52](chase52.jpg) shows part of the water blurred with a sharp boundary across the lower foreground. E also flagged 58. Both are patch-only. The water snaps back the next frame. No evidence here of a CPU-only repeating flash on the same moves.

The guard fired at 541, 571, 601, 631, 661 and 691. E sent 113 overrides, skipping the guarded move. Whole-image detail changes around these cuts cannot establish bad history. Check the first newly visible surface before judging ghosting. [Held photo](held.csv) kept boat and clocks fixed, with 177 finest moves and no flags. Photo ignores wheel zoom and retains its own camera. The 1080p CPU chase with zero requested blur also had no pre-cut flags. Separate 1080p film-path D and E with blur zero had 114 moves and no flags. Blur strongly exposes the velocity fault. Disabling blur is a weak acceptance test.

**Close chase, 1080p.** D → E before cuts gave 12 → 2 distinct flags, 11 → 1 on patch moves. At [344](turn.jpg) the sail crosses the sample on reversal in both, so exclude that incident from claims about water. Compare [zoom at 400](zoom.jpg). No reported fine grid on the F (CPU wake) or G (no hull flow) orbit. F had no pooled losses. G had three foreground and three near, with all three near on finest moves. These are single 1080p screens.

**Commonwealth, Gulf launch 2.** [65 m path and control](long.jpg) at 1080p High. A/B had no pooled flags, C had 64 foreground and 167 near. The J/22 screen often includes ship here. The result identifies places to look. A/C max component discrepancies were 6.9 mm camera, 5.7 mm boat, 0.0023° rotation. No pixel parity claim. Use a hull mask for repeating the count.

**Legacy-style 20 s chase.** 4K High, same Gulf setup, ordinary camera, 1,200 frames, 47 finest moves and 89 ring events in each. Original historical crop bounds were unavailable. At 720 × 405 area-averaged grayscale, compute each adjacent pair's mean absolute difference for open water x=[180,340), y=[272,360), wash x=[255,320), y=[199,238) and full image. Count values >2× each series median. [A](legacya-change.csv) had 0/0/0, [C](legacyc-change.csv) had 22/11/24. Adjacent differences may double count a one-frame event. Whole image includes HUD, and this test does not reproduce historical absolute counts. Boat position differed by at most 2.8 mm per axis.

**Remaining limits.** No blinded normal-speed human scores. No per-pixel disocclusion masks, end-to-end display pacing, rebase, in-session GPU toggle or full gate. The held test confirms a static simulation, not all pause transitions. Keep W01 open.
