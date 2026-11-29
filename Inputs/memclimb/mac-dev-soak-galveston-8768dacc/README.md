# Mac Development soak on Galveston Bay, main 8768dacc

2 h, packaged Development, Galveston Bay, High at full resolution, the demo autopilot holding a reach from the deep-water launch 'Galveston Bay, off Clear Lake'
(-SailingWorld=1 -SailingLaunch=2 -SailingHoldTWA=90, shore lookout on), -SailingMetalPools off. Memory sampled from outside every 5 min:
`footprint -f bytes` (phys_footprint, GPU allocations included) and `ps` resident size. Fit after the first sample, without the exit sample.

Bench: "avg_fps":53.9 "p99_ms":21.34 "max_ms":610.84 "boat_n":2248,"boat_e":19751 "final_kn":5.95 "foreground":0.996 

| measure | slope | per hour | first | last | span |
|---|---|---|---|---|---|
| footprint | 20.9 MB/min | 1253 MB/h | 9627 MB | 11464 MB | 105 min |
| resident | 12.9 MB/min | 773 MB/h | 3258 MB | 4576 MB | 105 min |

Samples: mem.csv. Final frame: devsoakgal.png.
