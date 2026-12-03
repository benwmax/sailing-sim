| View | wash fps | classic fps | wash p99 ms | classic p99 ms | wash GPU ms | classic GPU ms |
|---|---|---|---|---|---|---|
| beach-05m | 50.8 | 51.8 | 22.85 | 22.27 | 19.09 | 18.81 |
| bulkhead-05m | 47.7 | 47.1 | 24.47 | 24.62 | 20.35 | 20.55 |
| slip | 44.5 | 46 | 27.52 | 25.02 | 21.83 | 21.19 |

## Slip at 4K Ultra six times, alternating (Dec 3 09:03-09:07 local, the same package; GPU slices on, so each bench line carries the water slice)

| Run | shore | fps | p99 ms | GPU ms | water slice ms |
|---|---|---|---|---|---|
| 1 | wash | 46 | 24.46 | 21.2 | 1.42 |
| 2 | classic | 46.2 | 24.36 | 21.1 | 1.4 |
| 3 | wash | 47.2 | 28.37 | 20.6 | 1.28 |
| 4 | classic | 46.2 | 23.75 | 21.1 | 1.27 |
| 5 | wash | 46 | 24.57 | 21.19 | 1.29 |
| 6 | classic | 46.1 | 25.27 | 21.14 | 1.39 |

Means: wash 46.4 fps, GPU 21.00 ms, water 1.33 ms; classic 46.2 fps, GPU 21.12 ms, water 1.35 ms. **No difference between wash and classic at the slip:** the earlier single pair (44.5 vs 46.0 fps, GPU 21.83 vs 21.19) was run-to-run variance. The water slice is 1.27-1.42 ms either way.
