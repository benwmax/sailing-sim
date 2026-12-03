# #880 at 0cf8657d (SailFloats fix, main merged) on the PC (Dec 3 2026, 14:00-14:34 local)

**Source:** branch `claude/project-thread-7r6qjx` tip 0cf8657d, merged locally with origin/main ce4566af5 as c41cf5d1. Not pushed.

**Previously failing:** `SailingSim.Visual.CapsizeWater.SailFloats` at 581049dd ("The cloth hangs together (worst panel 13.90 of its length)"). **It passes now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.CapsizeWater` | **4: 4 clean** (SailFloats included) |
| `SailingSim.Visual.Sail` | 7: 6 clean, 1 with a warning, 0 failed |
| `SailingSim.Visual.HullClip` | 1: 1 clean |
| `SailingSim.Visual` | 138: 135 clean, 3 with warnings, **0 failed** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

**The SailFloats AddInfo line:**
> Jib at 95 deg: deepest free vertex 61.7 cm under without the water, 1.6 cm with it; 185 of 185 vertices whose shape is under lie at the surface; worst panel stretched 4.2 cm

At 581049dd the same line read 5.9 cm, 191 of 191, and a worst panel stretch of 13.90.

## Stills: sails on the water

**Setup:** Ultra 1080p, uncooked through `run-game.ps1`, the game's own screenshots (`-SailingRecord`, every 0.25 s from 2 to 12 s).
- A fixed step (`-benchmark -fps=20`) keeps the physics clock with the frames. The first try at 581049dd had none, and the knockdown never came there.
- Cameras: low abeam is `-SailingCapture=Chase -SailingCaptureBearing=90`; the drone is `-SailingCapture=Drone`.
- Each webp is four frames at 5, 6, 7 and 8 s. The label is the telemetry's heel at that frame.

**The heel by telemetry:**
- **Sunfish** (`4,95,1.2`): 4 deg until 4.5 s, 43 at 4.5, 83 at 5.0, then 72-84 to 8.5 s. Max 89. `capsized` is set. She is upright again by 9.5 s.
- **J/22** (`4,95,1.5`): 35 at 4.5 s, 67 at 5.0, then 79-84 to 8 s. Max 88.7. `capsized` is never set. She is back up by 9.5 s.
- **Neither boat reaches the 95 deg asked for.**

**What the frames show:**
- **`capsize-sunfish-drone.webp`:**
  - At 5.0 s (83 deg) the sail lies spread flat on the water beside the hull: a full triangle from above, with its shadow right under it.
  - At 6-8 s (73-78 deg) it reads as a narrow strip off the hull with a long shadow, so standing off the water rather than lying on it.
- **`capsize-sunfish-abeam.webp`** (the camera is on the hull's bottom side):
  - At 5.0 s the sail is low and curved behind the hull at the surface.
  - At 6-8 s the mast and sail rise steeply behind the hull, clear of the water from this side.
- **`capsize-j22-drone.webp`:**
  - At 5.0 s (67 deg) the sails stand off the hull with a big shadow.
  - **At 6-8 s (79-84 deg) both sails lie flat on the water beside the hull:** white triangles seen from above with little shadow. This is the clearest "sails floating" view.
  - Her transom churns white water.
- **`capsize-j22-abeam.webp`** (the bottom side again):
  - At 5-6 s the main and jib stand up beyond the hull with sharp creases in the cloth.
  - At 7-8 s they are hidden behind the hull, with only the masthead and a sail corner at the water showing.

**Abeam caveat:** Chase at bearing 90 put the camera on the bottom (windward) side of the hull for both boats. A view from the other beam (bearing 270) would show the sails on the water directly.

The PC also has every 0.25 s frame and the telemetry (`Artifacts\bench\p880g\cont`).
