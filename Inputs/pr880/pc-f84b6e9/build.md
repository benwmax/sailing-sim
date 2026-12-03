# #880 capsize water step 1 at f84b6e9b + main on the PC (Dec 3 2026, 08:35-08:59 local)

**Source:** branch `claude/project-thread-7r6qjx` (refs/pull/880/head) tip f84b6e9b, merged with origin/main 4f07c3bbf. It already contains it, so HEAD is f84b6e9b. Not pushed.

| Step | Result |
|---|---|
| MSVC build (CapsizeWater.h/.cpp, CapsizeWaterVisuals.cpp, CapsizeWaterTests.cpp) | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.CapsizeWater` | 3: 2 clean, **1 failed: `Kick`** |
| `SailingSim.Visual` | 133: 129 clean, 3 with warnings, **1 failed: the same `CapsizeWater.Kick`** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

**The failure:**

> `SailingSim.Visual.CapsizeWater.Kick`: Expected 'The ring travels outward' to be true.
> Info: Kick: foam 0.71 at once, 0.001 after 30 s; ring 1.08 m out at 0.5 s, 1.29 m at 1.5 s

The other two pass:
- **Contacts:** going over, 15 entries, strongest 11.7; righting: 1239 sail drains; churn 1449.
- **Draft:** upright within 0.099 m of the formula's.

The Kick test is fixed at c1477e1 (`../pc-c1477e1/`).

## Stills: Ultra 1080p Sunfish knockdown

**Setup:** uncooked, the game's own screenshot. `-SailingBoat=Sunfish -SailingKnockdownAt=4,95`, lake launch 1, 12 kn, demo, crew shown. Top is #880; bottom is `-SailingClassicCapsizeWater`.

- **`pair-sunfish-capsize-6s.webp`** (2 s after the knockdown): she's heeled with the sail at the water. The two are nearly alike; #880 adds a small white splash at the sail's head.
- **`pair-sunfish-capsize-8s.webp`** (4 s after): she's on her side, the sailor on the hull.
  - **#880 shows a big curved sheet of white water** thrown up and out from the boat's lee side, several metres long, trailing off downwind.
  - It's opaque white with a smooth, rounded face rather than spray or droplets. It reads more like a solid white surface than broken water at this frame.
  - Classic shows only dark disturbed water.
