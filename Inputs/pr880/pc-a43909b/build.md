# #880 capsize water at a43909b3 + main on the PC (Dec 3 2026, 09:47-10:13 local)

**Source:** branch `claude/project-thread-7r6qjx` tip a43909b3, merged with origin/main 70992a18b (HEAD 25b4cbc8). Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.CapsizeWater` | **3: 3 clean** (`Kick` still passes, as at c1477e1) |
| `SailingSim.Visual` | 135: 132 clean, 3 with warnings, **0 failed** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

## Is there still a white wall or sheet? Yes, at the 8 s knockdown frame, but it has changed.

**Setup:** Ultra 1080p, uncooked, the game's own screenshot. `-SailingBoat=Sunfish -SailingKnockdownAt=4,95`, lake launch 1, 12 kn, demo, crew shown. Top is #880; bottom is `-SailingClassicCapsizeWater`.

- **`pair-sunfish-capsize-6s.webp`** (2 s after the knockdown): the two are alike. The sail lies at the water and there is no white sheet in either.
- **`pair-sunfish-capsize-8s.webp`** and the close crop **`crop-sunfish-capsize-8s.webp`** (4 s after): she's on her side with the sailor on the hull.
  - **#880 still throws up white water standing on edge.** There are two near-vertical white curtains at the rim of the dark trough beside the hull, plus a white streak running off downwind.
  - The bigger one, between the sailor and the boom, is roughly as tall as the hull is deep.
  - Compared with f84b6e9's single smooth, opaque, rounded sheet, these are streaked top to bottom with some see-through gaps. They read more like falling water than a solid surface.
  - They are still bright, mostly opaque and vertical. From this camera they still look like a white wall rather than spray or droplets.
  - Classic shows the same dark trough with no white.

## Natural capsize: not caught

- **Run 1 (`natural-find`, 90 s):** 24 kn, gust 1, TWA 90, demo, Chase capture. The telemetry's first `capsized` row is at **93.71 s**, only 0.3 s before the run ended (93.99 s). Max heel 87 deg.
- **Run 2 (`natural-shoot`):** HighResShot every 0.3 s on the bench clock from 90.7 to 95.2 s (16 frames). **She did not capsize in this run** (no `capsized` row; max heel 52 deg): the demo in gusts doesn't repeat.
- `natural-series.webp` (16 frames, 4 across, reduced) shows her upright and heeled under sail throughout. It says nothing about capsize water.
- To catch one, the next pass needs either:
  - a longer run that films continuously until the telemetry shows `capsized`; or
  - a seeded or deterministic trigger.
  Say which and I'll queue it.
