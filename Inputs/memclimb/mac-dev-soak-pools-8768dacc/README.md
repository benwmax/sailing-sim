# Mac Development soak with -SailingMetalPools, main 8768dacc

2 h, packaged Development, lake, High at full resolution, the demo autopilot holding a reach from the open-water launch
(-SailingLaunch=1 -SailingHoldTWA=90, shore lookout on), -SailingMetalPools ON (main 8768dacc with PR 848 merged locally; baseline without it: mac-dev-soak-8768dacc, 8.6 MB/min footprint). Memory sampled from outside every 5 min:
`footprint -f bytes` (phys_footprint, GPU allocations included) and `ps` resident size. Fit after the first sample, without the exit sample.

Bench: "avg_fps":55.3 "p99_ms":23.70 "max_ms":40.98 "boat_n":7087,"boat_e":1091 "final_kn":5.38 "foreground":1.000 

| measure | slope | per hour | first | last | span |
|---|---|---|---|---|---|
| footprint | 6.0 MB/min | 361 MB/h | 9445 MB | 9874 MB | 105 min |
| resident | 6.8 MB/min | 411 MB/h | 2862 MB | 3592 MB | 105 min |

Samples: mem.csv. Final frame: poolsoak.png.
