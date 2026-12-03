# #880 at 581049dd (main merged) on the PC (Dec 3 2026, 13:29-13:59 local)

**Source:** branch `claude/project-thread-7r6qjx` tip 581049dd, merged locally with origin/main ce4566af5 as 4e7d63c9. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.CapsizeWater` | 4: 3 clean, **1 failed: `SailFloats`** |
| `SailingSim.Visual.Sail` | 7: 6 clean, 1 with a warning, 0 failed |
| `SailingSim.Visual.HullClip` | 1: 1 clean |
| `SailingSim.Visual` | 138: 133 clean, 4 with warnings, **1 failed: the same `SailFloats`** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

**The failure:**
> `SailingSim.Visual.CapsizeWater.SailFloats`: Expected 'The cloth hangs together (worst panel 13.90 of its length)' to be true.

**The SailFloats AddInfo line:**
> Jib at 95 deg: deepest free vertex 61.7 cm under without the water, 5.9 cm with it; 191 of 191 vertices whose shape is under lie at the surface; worst panel stretch 13.90

The other CapsizeWater lines:
- **Contacts:** going over, 14 entries, strongest 11.7; righting: 1239 sail drains; churn 1449.
- **Draft:** upright within 0.099 m of the formula's. Across her middle:
  - upright 1.55 m wide, 0.20 deep;
  - on her side 0.85 wide, 1.10 deep;
  - turtled 2.35 wide, 0.60 deep.
- **Kick:** ring 0.72 m out at 0.5 s, 2.26 m at 1.5 s.

0cf8657d (the SailFloats fix) passes CapsizeWater 4/4 on the PC (`../pc-0cf8657/`, report to follow).

## Stills: none usable, re-shot on 0cf8657d

The four recorded runs did not show a capsize: Sunfish and J/22, each abeam (Chase, bearing 90) and drone, every 0.25 s from 2 to 12 s.
- **What went wrong:** each recorded frame stalls the game (2.7 fps), and the physics clock, which the knockdown runs on, fell behind the bench clock. In 12 s of game time she never reached 4 s of physics time.
- **The evidence:** the telemetry shows her heel under 5 deg throughout, and the frames show her upright and sailing.
- **The re-shoot:** on 0cf8657d, with the same cameras and a fixed step (`-benchmark -fps=20`), so every frame is the same game time and the physics keeps up. Results go to `../pc-0cf8657/`.
