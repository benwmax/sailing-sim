# #878 round 2 at 05a13da5 + main on the PC: which phase holds the slow ticks (Dec 3 2026, 09:07-09:48 local)

**Source:** branch `claude/project-thread-4vo2cu` tip 05a13da5, merged with origin/main 4f07c3bbf (HEAD 3ca1e0dd). Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| Package | `Packaged\Windows-pr878-05a13da5`, warm-up exit 0 |
| Traced Gulf run | 30 min, exit 0; `-trace=cpu,frame -statnamedevents`, 866 MB trace |
| Ticks analysed | 16,319 (after the trace's first 2 s); **12 over 40 ms** (same count as at 06930fff) |

## The answer

For each slow tick I took its longest `Sailing_PawnDemoPilot` or `Sailing_TrafficBoatStep` span. Inside that span, I took the self time of every nested `Sailing_Phys_*`, `Sailing_PawnDemo*` and `DemoGuard*` scope.

| Kind | Phase holding the time | Ticks | ms in that phase per tick |
|---|---|---|---|
| Demo pilot (GameThread) | **`Sailing_PawnDemoHelm`** | 11 | 22.7-31.0 |
| AI boat #2 Tern, Catalina 22 (Foreground Worker #1) | **`Sailing_Phys_TrafficPilot`** | 1 | 25.4 |

- **The demo pilot's 22-31 ms is all in `Sailing_PawnDemoHelm`.** In every one of the 11 ticks it is the only nested scope with self time; it carries the whole demo-pilot span to within 0.05 ms.
  - `Sailing_PawnDemoWind` and `Sailing_PawnDemoGuard` add nothing measurable.
  - So do `DemoGuardCheck`, `Index`, `CourseClear` and `PickEscape`: none shows self time in a slow tick.
  - At 06930fff the guard looked like the cause. With the round 2 scopes it's the helm.
- **Tern's step (28.8 ms) is in `Sailing_Phys_TrafficPilot`, 25.4 ms of it.** The rest of that span:
  - `Sailing_Phys_OrbitalFlow` 2.96 ms;
  - `Sailing_Phys_Hydrostatics` 0.35 ms;
  - `TrafficCurrent`, `TrafficWindAndTrim` and `BoatStep`'s other sub-phases: nothing measurable.
  - Only one Tern tick went over 40 ms in this run (three at 06930fff).

## Per tick

| Tick | Frame ms | Span | Span ms | Self time |
|---|---|---|---|---|
| 1 | 52.5 | demo pilot | 31.0 | PawnDemoHelm 31.01 |
| 2 | 44.7 | demo pilot | 31.0 | PawnDemoHelm 30.97 |
| 3 | 43.4 | demo pilot | 30.3 | PawnDemoHelm 30.29 |
| 4 | 42.7 | Tern step | 28.8 | Phys_TrafficPilot 25.41; Phys_OrbitalFlow 2.96; Phys_Hydrostatics 0.35 |
| 5 | 42.3 | demo pilot | 25.9 | PawnDemoHelm 25.90 |
| 6 | 42.3 | demo pilot | 26.2 | PawnDemoHelm 26.21 |
| 7 | 41.5 | demo pilot | 24.8 | PawnDemoHelm 24.79 |
| 8 | 40.9 | demo pilot | 26.6 | PawnDemoHelm 26.54 |
| 9 | 40.8 | demo pilot | 24.7 | PawnDemoHelm 24.64 |
| 10 | 40.3 | demo pilot | 23.3 | PawnDemoHelm 23.25 |
| 11 | 40.2 | demo pilot | 24.5 | PawnDemoHelm 24.47 |
| 12 | 40.0 | demo pilot | 22.7 | PawnDemoHelm 22.71 |

**Caveat:** both helm scopes have no scopes nested inside them. Anything inside the helm (or inside the traffic pilot) that the next round wants split needs scopes of its own. The per-tick CSV exports are kept on the PC (`Artifacts\bench\p878b\csv`).
