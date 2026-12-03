# #868 (small-wave detail blend clock) on the PC: 2b0d47cb + main dfe290200 (Dec 2 2026)

## Build and tests

- **Build:** clean, MSVC, 0 project warnings and 0 errors (`p868` log). Packaged `Windows-pr868-2b0d47cb` (Development), and its warm-up run exited 0.
- **`SailingSim.Visual`:** 114 tests: 111 clean, 3 with warnings, **0 failed** (14 min).

The three warnings:

| Test | Warning |
|---|---|
| `ChaseCamera.Pawn` | `/Game/Audio/Samples/S_Wind` and `S_GustRumble` not found |
| `J22HeroMesh` | canoe 1.085 m^3 against the physics' 1.052, and centre of buoyancy (-0.264, 0, -0.096) against (-0.277, 0, -0.077): outside J22Mesh's tolerance |
| `TreeSpecies` | `Content/TerrainData/GalvestonBay.detail` not readable |

None of them touches the water.

### `DetailBlendClock` (passed): the PC's own frame-time cases

The test runs main's clock ("before") and #868's clock ("now") on recorded PC frame times.

| Case | Clock | Under half speed | Over 1.5x | Advance error p95 (max) | Clamped |
|---|---|---|---|---|---|
| VSync off | before | 30.3% | 25.3% | 19.49 ms (43.47) | 540 |
| VSync off | now | 0.5% | 2.5% | 8.26 ms (40.68) | 0 |
| VSync on | before | 28.5% | 26.5% | 17.72 ms (21.89) | 520 |
| VSync on | now | 0.0% | 0.0% | 3.55 ms (6.68) | 0 |
| after #839 | before | 30.3% | 31.1% | 18.76 ms (23.39) | 536 |
| after #839 | now | 0.0% | 0.5% | 4.34 ms (10.51) | 0 |
| 40 fps cap | before | 25.0% | 0.0% | 18.49 ms (19.44) | 668 |
| 40 fps cap | now | 0.0% | 0.0% | 0.01 ms (0.63) | 0 |

The synthetic cases ("now" only):
- Exact 25 ms frames: 0 / 0 / 0.00 ms.
- 200 held frames: 0.2% / 0 / max 16.67 ms.
- A 250 ms hitch: 0.2% / 0.2% / max 235.83 ms, 2 restarts.

**On the PC's frame times, #868 takes the detail clock from about 30% of frames under half speed to 0-0.5%.**

## Recordings: #868 against `-SailingClassicDetailBlend`

**Setup:** same package, Lake demo, 1080p. gfxcapture of the game window, 20 s each. Bean's Saved held and restored. Method as in `../water-stutter-dec2/`.

| Clip | New frames/s while recorded | Repeats | Spikes over 2.5x | Strongest rhythm | Under half / over 1.5x | Motion CV |
|---|---|---|---|---|---|---|
| pr868-sailing | 44 | 151 | 0 | 1.26 s, r 0.16 | 0% / 5.4% | 0.224 |
| pr868-classic-sailing | 41 | 174 | 0 | 3.16 s, r 0.11 | 0% / 3.1% | 0.214 |
| pr868-still | 57 | 34 | 0 | 1.97 s, r 0.10 | 0% / 2.6% | 0.135 |
| pr868-classic-still | 54 | 57 | 0 | 2.04 s, r 0.11 | 0% / 1.6% | 0.127 |

`motion-868.webp` plots them.

**The two clocks can't be told apart in video.** Neither shows a jump or a rhythm. The pixel measure takes in the whole patch: long waves, camera and the detail together. A detail texture running at half speed for a frame moves too few pixels to stand out.

**The test is the evidence for #868, and it's green on the PC.** The video says only that #868 adds no visible hitch.

The raw clips stay on the PC (`Artifacts\bench\wst2\pr868-*.mkv`).
