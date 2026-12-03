# #856 Lagoon physics at 12eb9afb + main on the PC (Dec 3 2026, 10:36-12:37 local)

**Source:** branch `claude/project-thread-ecoyil` tip 12eb9afb, merged locally with origin/main 70992a18b as 258296b7. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Physics` | 102: 92 clean, 10 with warnings, **0 failed** (98 min) |
| `SailingSim.Fleet` | 19: 10 clean, 9 with warnings, **0 failed** (18 min) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, **0 failed** |

**Warnings** (none from the game code):
- Missing sound samples, which aren't on the PC.
- An HTTP connectivity probe timing out.
- Physics `Charts`, `Galveston` and `OceanSpectrum` can't read the git-ignored `GalvestonBay`/`Marseille`/`GulfPassage` `.detail` files, which aren't on the PC.

**Fleet `Lagoon42`** (passes): model vs polar, worst error **17.0%** (10 kn, TWA 120: polar 6.27, model 5.21). The polar is an estimate (third-party cruising polar x1.10).

| TWS | TWA | polar | model | err % | heel | leeway |
|---|---|---|---|---|---|---|
| 6 | 60 | 2.75 | 3.08 | +12.1 | 0.3 | 6.6 |
| 6 | 90 | 3.41 | 3.74 | +9.6 | 0.3 | 2.8 |
| 6 | 120 | 3.63 | 3.27 | -10.0 | 0.1 | 1.0 |
| 6 | 150 | 2.64 | 2.73 | +3.5 | 0.0 | 0.5 |
| 10 | 60 | 4.51 | 4.83 | +7.1 | 0.9 | 7.1 |
| 10 | 90 | 5.61 | 5.95 | +6.1 | 0.6 | 3.0 |
| 10 | 120 | 6.27 | 5.21 | -17.0 | 0.3 | 1.1 |
| 10 | 150 | 4.73 | 4.39 | -7.1 | 0.2 | 0.5 |
| 16 | 60 | 7.15 | 7.06 | -1.3 | 2.2 | 7.6 |
| 16 | 90 | 7.81 | 8.53 | +9.3 | 1.3 | 3.6 |
| 16 | 120 | 8.36 | 7.65 | -8.5 | 1.1 | 1.1 |
| 16 | 150 | 7.37 | 6.74 | -8.5 | 0.7 | 0.8 |

**Fleet `Engines`:** "Lagoon 42: 7.8 kn ahead, 4.3 kn astern"; "Lagoon 42 split throttle: turning 4.8 deg/s at 0.98 kn".
