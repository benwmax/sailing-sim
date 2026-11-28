# Mac Development soak, main 8768dacc

2 h, packaged Development, lake, High at full resolution, the demo autopilot holding a reach from the open-water launch
(-SailingLaunch=1 -SailingHoldTWA=90, shore lookout on), -SailingMetalPools off. Memory sampled from outside every 5 min:
`footprint -f bytes` (phys_footprint, GPU allocations included) and `ps` resident size. Fit after the first sample, without the exit sample.

Bench: "avg_fps":52.6 "p99_ms":31.58 "max_ms":44.36 "boat_n":6888,"boat_e":1029 "final_kn":5.82 "foreground":1.000 

| measure | slope | per hour | first | last | span |
|---|---|---|---|---|---|
| footprint | 8.6 MB/min | 519 MB/h | 9450 MB | 10411 MB | 105 min |
| resident | 12.0 MB/min | 720 MB/h | 2919 MB | 4202 MB | 105 min |

Samples: mem.csv. Final frame: devsoak.png.
