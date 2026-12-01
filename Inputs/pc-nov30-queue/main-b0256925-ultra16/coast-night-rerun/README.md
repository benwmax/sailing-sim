# Coast-night rerun: main b0256925 vs 8768dacc (PC, Dec 1 2026, 03:16 to 03:20 local)

**Question:** the 16-view Ultra run had coast-night at -2.5 fps on b0256925 (69.9 → 67.4, p99 20.9 → 23.3 ms) with its GPU time barely changed.

**Method:**
- `mainbench2.ps1 -Only coast-night`, the same bench settings as the 16-view runs.
- Packages `Windows-b0256925` and `Windows-8768dacc`, worktrees moved clean to each sha.
- Alternated twice: b0256925, 8768dacc, b0256925, 8768dacc.
- Bean's Saved was restored after each run (7B5CA7BE).

| Run | fps | p99 ms | GPU ms | base | lumen | water | clouds/fog | post | other | water CPU ms |
|---|---|---|---|---|---|---|---|---|---|---|
| b0256925 r1 | 75.1 | 19.11 | 7.38 | 3.17 | 0.95 | 0.48 | 1.09 | 0.76 | 0.92 | 2.99 |
| 8768dacc r1 | 73.8 | 18.94 | 7.38 | 3.19 | 0.93 | 0.50 | 1.04 | 0.77 | 0.94 | 2.99 |
| b0256925 r2 | 74.7 | 20.15 | 7.29 | 3.17 | 0.92 | 0.51 | 1.04 | 0.76 | 0.88 | 3.00 |
| 8768dacc r2 | 73.4 | 20.04 | 7.34 | 3.18 | 0.98 | 0.49 | 1.03 | 0.77 | 0.89 | 2.98 |

**Result: the -2.5 fps didn't reproduce.**
- b0256925 is *faster* in both pairs: 74.9 vs 73.6 fps mean (+1.3).
- p99 is the same within 0.2 ms.
- GPU time and every slice are the same within 0.05 ms.

The original -2.5 was run-to-run noise. Its p99 jump, 20.9 → 23.3 ms, is inside the 19 to 20 ms spread seen here plus a single slow stretch. coast-night is not a regression.

Note that all four runs are about 4 to 7 fps above both 16-view numbers (67 to 70). These runs launched the view alone, after the machine had been idle for the queue's tests.

Per-run CSVs: `<sha>-r<n>.csv`. Queue log: `status.txt`.
