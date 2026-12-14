# Performance notebook

Earlier Mac paired measurements at cb0971d3e from Inputs/mac-main/cb0971d3e/gpuwater-pair/out.txt. Five measured rounds per case. These measure the prior experimental path, before the patch experiment.

| Scene | FPS off → on | Mean total GPU delta | p99 ms off → on | Water CPU ms off → on |
|---|---|---|---|---|
| Storm Medium | 73.4 → 73.4 | +0.014 ms | 15.5 → 15.6 | 0.16 → 0.19 |
| Storm High | 57.7 → 55.7 | +0.640 ms | 20.4 → 21.0 | 0.83 → 1.71 |
| Hurricane High | 52.9 → 51.1 | +0.836 ms | 20.6 → 20.8 | 1.27 → 3.53 |

Investigate the higher water CPU time on High and check the logged ensures before enabling GPU by default. Compare interleaved matched pairs on each platform after warming shaders. Report medians, individual deltas and p99. Do not combine fixed-step recording timings with real-time results. Re-run noisy results and retain the original baseline.
