# Water hashes without sine (Nov 30 2026)

## The cause

On the PC (RTX 4090, D3D12) the Hobie's wake foam showed straight-edged translucent planes behind the transoms that the
Mac never drew. Step by step (inputs branch, `Inputs/pr861/`):

- The wake grid's foam data is the same on both machines: `mac-wakedump-b0256925/` against `pc-wakedump-b0256925/`
  (same cells, values within 6e-6).
- At the same wake frames, `wakeFoam` (DebugFoam 5) matches; `wakeBreak` (DebugFoam 7) is the first stage that differs:
  the PC's patches are cut into straight-edged triangles, the Mac's are ragged (`mac-wakestills-b0256925/frames/compare/`).
- `wakeBreak` takes `bubbles`, value noise on `WB_HASH(c) = frac(sin(dot(fmod(c, 289), (127.1, 311.7))) * 43758.5453)`.
  Its sine argument runs to about 127,000 radians. The PC's GPU `sin` loses its range reduction that far out, so the
  "random" cells come out correlated along straight lines; the Mac's `sin` happened to stay noisy.
- Hoskins' hash12 ("Hash without Sine") in its place, still wrapped at 289, removes the planes on the PC
  (`pc-wbhash-b0256925/`: `sheet-stern-default-A-B.webp`, default left, hash12 right; `sheet-debug7-and-stern600-default-left-A-right.webp`).

## The change (`scripts/make_materials.py`)

Every sine hash on the water's surface whose argument can grow large now uses the same hash12:

| material | hash | argument before |
|---|---|---|
| M_WaterV4 | `WB_HASH` (wake bubbles), `FX_H2` (foam pattern taps), `FLK_H` (far flecks), all wrapped at 289 | up to ~1.3e5 rad |
| M_WaterV4 | rain rings' cell hash (map metres / 0.4, no wrap; now wrapped at 289) | up to ~1e6 rad far from the origin |
| M_WaterV4 | `SLK_H` (slicks and windrows; now wrapped at 289) | ~1e5 rad |
| M_WaterV4 | DebugFoam's pixel hash | ~2e5 rad at 4K |
| M_FarCap | caps' life hashes (`n` grows with the clock) | ~3e5 rad after an hour |
| M_BowWave | its five value noises (world position and the clock) | large |

Left as they were (small, bounded arguments): M_Spray's (seed 0..1, a few thousand radians at most) and M_RainCurtain's
column hash. Sine hashes in the boat, sail, sky, terrain and house materials are outside this change.

## Mac before and after

`*-before-after.jpg`: main above, this branch below, run-game on High at 1920x1080, `-benchmark -fps=60 -SailingSeed=1`.
The noise's pattern changes (different random cells), its character doesn't, and nothing new appears on the Mac.

![Hobie stern, wake frame 300](stern300-before-after.jpg)
![Hobie stern, wake frame 600](stern600-before-after.jpg)
![Helm eye, 12 kn](helm-before-after.jpg)
![Calm morning](calm-before-after.jpg)

## Cost

Packaged Development, High at full resolution (`PIN_HIGH=1`), 20 s; this branch benched first, main after a 90 s settle.

| build | storm fps (p99 ms) | helm-eye fps (p99 ms) |
|---|---|---|
| main | 48.2 (23.87) | 55.6 (19.44) |
| this branch | 48.6 (23.73) | 55.8 (19.38) |

## Follow-up: the rest of the game (branch claude/sinehash-world)

The same hash, in three slices. Before/after stills are `<slice>-<view>-before-after.jpg` (before above), run-game on High at
1920x1080, seeded.

### Slice 1: boat surfaces

| where | hashes | arguments before |
|---|---|---|
| M_BoatSurface `BOAT_CODE` (every boat: wear, scuffs, grain, rain beads and puddles, laid decks, wood) | 102 | boat-local cells in centimetres: up to 1e5-6e5 rad on a big boat |
| the hero J/22's `DETAIL_CODE` (import_j22_hero.py) | 29 | the same, and some in world metres (rain rings, beads) |

Left: the `PLASTIC_WEAR`, `ACRYLIC_WEAR`, `RUBBER_WEAR` and `WEBBING_WEAR` sections of `BOAT_CODE` (7 hashes), which the
hardware kit (`import_hardware_kit.py`) and the hero's glass copy; they change with the kit's own rebuild.

![hero in rain](s1-herorain-before-after.jpg)
![fleet J/22 in rain](s1-fleetrain-before-after.jpg)
![hero at 6 kn](s1-hero6-before-after.jpg)
![fleet J/22 at 6 kn](s1-fleet6-before-after.jpg)

### Slice 2: sky and clouds

| where | hashes | arguments before |
|---|---|---|
| M_CloudCache `CACHE_HEAD` (the far clouds' cache: its march jitter and the shadow jitter's value noise) | 6 | `floor(UV * 8192)` cells: up to ~2.7e5 rad |
| M_SkyDome `SKY_CODE` (cirrus value noise, star cells) | 6 | cirrus cells on the sky plane; stars `(ra, dec) / 0.006`: ~1.6e5 rad |

![midday sky](s2-skyday-before-after.jpg)
![storm](s2-storm-before-after.jpg)
![night sky](s2-night-before-after.jpg)
