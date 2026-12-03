# #878 round 3 at fd9204e4 + main on the PC: which autopilot phase holds the slow ticks (Dec 3 2026, 12:48-13:29 local)

**Source:** branch `claude/project-thread-4vo2cu` tip fd9204e4, merged with origin/main f9f130dc9 (HEAD 2fbc86d5). Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| Package | `Packaged\Windows-pr878-fd9204e4`, warm-up exit 0 |
| Traced Gulf run | 30 min, exit 0; the same args and trace window as round 2; 870 MB trace |
| Ticks analysed | 16,365 (after the trace's first 2 s); **9 over 40 ms** (12 in round 2) |

## The answer: `Sailing_Phys_PilotTackFaceAhead`, in every slow tick

The method is the same as in round 2. For each slow tick I take the longest demo-pilot or traffic-boat-step span, then the self time of every nested scope inside it.

| Kind | Phase holding the time | Ticks | ms in that phase per tick |
|---|---|---|---|
| Demo pilot (GameThread) | **`Sailing_Phys_PilotTackFaceAhead`** | 7 | 23.4-29.6 |
| AI boat step (GameThread) | **`Sailing_Phys_PilotTackFaceAhead`** | 2 | 27.0-27.1 |

- **Demo helm:** in all 7 ticks, `PilotTackFaceAhead` is the only nested scope with self time, and it carries the whole demo-pilot span.
  - `PilotWaveSteer` and its `PilotSeaHeight` show nothing measurable.
  - So do `PilotRunGuardAndHelm` and its `PilotRunMargin`.
- **The AI boat this time is #1 Windsong (J/22), not Tern (Catalina 22).** Tern didn't go over 40 ms in this run. Windsong's 30.5-30.7 ms steps run on the GameThread:
  - `PilotTackFaceAhead` 27.0-27.1 ms;
  - `Sailing_Phys_OrbitalFlow` 3.0-3.3 ms;
  - `Sailing_Phys_Hydrostatics` 0.3 ms.
  - So the 25 ms that round 2 put under `TrafficPilot` is the same autopilot phase, for another AI boat.

## Per tick

| Tick | Frame ms | Span | Span ms | Self time |
|---|---|---|---|---|
| 1 | 52.7 | demo pilot | 29.6 | PilotTackFaceAhead 29.63 |
| 2 | 45.1 | Windsong step | 30.7 | PilotTackFaceAhead 27.00; OrbitalFlow 3.29; Hydrostatics 0.35 |
| 3 | 44.6 | demo pilot | 28.6 | PilotTackFaceAhead 28.56 |
| 4 | 43.7 | Windsong step | 30.5 | PilotTackFaceAhead 27.09; OrbitalFlow 3.00; Hydrostatics 0.32 |
| 5 | 43.2 | demo pilot | 27.1 | PilotTackFaceAhead 27.07 |
| 6 | 42.4 | demo pilot | 23.6 | PilotTackFaceAhead 23.60 |
| 7 | 40.9 | demo pilot | 25.9 | PilotTackFaceAhead 25.92 |
| 8 | 40.7 | demo pilot | 24.2 | PilotTackFaceAhead 24.16 |
| 9 | 40.1 | demo pilot | 23.4 | PilotTackFaceAhead 23.43 |

**Caveat:** `PilotTackFaceAhead` has no scopes nested inside it, so splitting it further needs scopes of its own. The per-tick CSV exports are kept on the PC (`Artifacts\bench\p878c\csv`).
