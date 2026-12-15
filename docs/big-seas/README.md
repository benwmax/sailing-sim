# Big seas: FFT long waves on the ocean (storm plan O6)

Storm plan item O6, for the Jan 15 update: irregular seas that come in groups and can stand 5 to 15 m, without visible
repeats. The physics part came first (#905); the drawing part and the game switch follow (see Drawing below), in for the
Dec 22 release behind `sailing.BigSeas`, **on by default** (Bean, Dec 15 2026, without a feel check; `sailing.BigSeas 0` or
`-SailingBigSeas=0` goes back to the classic ocean).

## In plain words

Today's ocean (the Gulf, Galveston's open water, the prologue's gale) builds its long waves on one square tile 480 m wide
that repeats like floor tiles. That is fine for a 1 m swell. For a big sea it falls apart. A hurricane sea's waves are
about 350 m long, so barely one fits on the tile, and about 16 wave trains end up carrying almost all of a 14 m sea. That
sea repeats exactly every 480 m, rolls through in lock step (a spot on the water nearly repeats its own up-and-down an hour
and a half later), and never throws the occasional much bigger wave that real seas do.

The new layout ("BigSeas") spreads the sea over 13 tiles of different sizes, each turned to a different angle, each
carrying one slice of wavelengths. No single tile carries more than about 40% of the sea, so no pattern repeats where you
could see it, waves arrive in groups the way they do in a real sea, and the biggest wave in three hours is about 1.6 to
1.9 times the average height of the highest third, as real seas give. It costs the same per update as today's layout.

What it means for sailing: the same wave height and period, but less regular. In two sea trials the average speed
hardly changed, but the J/22 met the odd bigger wave (her biggest tilt went from 33 to 41 degrees in a 3.5 m sea). Boats
will handle a bit differently, which is why **Bean does a feel check before it ships turned on**. With the drawing part
the waves you see are the waves the boat feels (to a tenth of a millimetre: the Drawn check).

## What is new and what is not

- `FOcean` (`Ocean.h`) is unchanged when `FOceanParams::Layout` is `Classic`, the default. `SailingSim.Physics.BigSeas.ClassicUnchanged`
  holds it to main's numbers (96 values, exact).
- `FOceanParams::Layout = EOceanLayout::BigSeas` makes every physics read (`Height`, `Sample`, `SampleExact`, the orbital
  flow and its acceleration, `SignificantHeight`, `MeanPeriod`, `Bands`) come from `FOceanSeas` (`OceanSeas.h`). The
  classic cascades are still configured for the same sea, so `FOcean::Evaluate` (what `AWaterSurface` uploads) keeps
  working: until the drawing part lands, the drawn sea and the felt sea would differ, which is why no game path sets it.
- `FOceanParams::DepthMeters` (0 = deep): BigSeas puts every wave on omega^2 = g k tanh(k h). Classic stays deep.
- The lake's long-wave FFT engine (`FLongWaves`, `docs/long-wave-fft/`) is a separate thing and still parked. BigSeas uses the
  same float FFT kernel (`FFft2D`) but its own spectrum: FOcean's, to the letter.
- The hurricane thread (O7, draft #903) feeds the sea through `FWeatherState`'s wind sea and swell fields, which
  `ASailingGameMode::UpdateOcean` copies into `FOceanParams`. That path is unchanged. Its 5 m cap can rise once BigSeas is
  on in the game; the checks cover seas to 14 m.

## The layout

| Cascade | Wavelengths | Tile | Turned |
|---|---|---|---|
| S60 | under 30 m | 60 m (FOcean's short cascade, unchanged) | 0° |
| L01 to L12 | 30-42, 42-60, 60-85, ... m (a root-two step each); L12 everything past 1,358 m | 8 of its shortest waves, less up to 6% on a golden-ratio sequence (231 m for L01 to 10.6 km for L12) | golden angle, cascade to cascade |

Each is 64 × 64. Six fields per cascade (height, its rate, two slopes, the surface's orbital velocity), two real fields packed
in each of three float transforms, evaluated on demand at 30 Hz keys and cached as FOcean does. A cascade with under a
thousandth of the sea doesn't run (the rest is scaled up so Hs stays exact): a fair Gulf day runs 8, a 14 m hurricane sea 11.

## How it was chosen (offline Python study)

`design_check.py` builds FOcean's spectrum on candidate layouts and measures what a sailor would notice, against a sea made
from 6,000 random frequencies. It lives in the project files (`fft-seas/design_check.py`, with `results.txt`), not in the
repo: a `.py` file would need the `bean-approved` label, and this PR needs none.

Candidates: 128² tiles four times apart; 64² tiles twice apart; 64² a root-two step apart with tiles 16 or 8 of their
shortest waves; 64² a fourth-root-of-two step apart. Hurricane 14 m (peak wavelength 358 m):

| Layout | Modes carrying 90% | Repeat in space (past 3 peak wavelengths) | Repeat in time (2 min to 3 h) | Biggest wave / Hs | Transforms |
|---|---|---|---|---|---|
| Classic (480 m + 60 m) | 16 | 1.00 | 0.86 | 1.24 | 2 cascades (double) |
| 128², 4× steps | 1,047 | 0.83 | 0.23 | 1.81 | about 7 times classic |
| 64², 2× steps | 490 | 0.68 | 0.22 | 1.88 | about 3.5 times |
| 64², √2 steps, tile 16 | 666 | 0.49 | 0.24 | 1.63 | about 6.5 times |
| **64², √2 steps, tile 8 (chosen)** | 161 | 0.49 | 0.36 | 1.63 | about 6.5 times (float, packed: the same ms as classic) |
| 64², 2^¼ steps, tile 8 | 180 | 0.41 | 0.37 | 1.47 | about 12 times |

The repeat is set by the share of the sea one cascade carries, so narrow (root-two) steps win. Tile 16 has finer spectral
resolution but puts the shortest waves of each cascade at four grid cells, where the physics' bilinear read is 14% off
the exact surface; tile 8 puts them at eight cells (4% off: classic is 6-8% on a fair day) for the same repeat numbers.

## Checks (`SailingSim.Physics.BigSeas.*`, `OceanSeasChecks.h`)

Five seas: a fair Gulf day (15 kn, 0.9 m swell at 9 s), the prologue's 3.5 m gale, a 6 m storm (Tp 10 s), 10 m and 14 m
hurricane seas (Tp 13 and 15 s). Run here on a standalone clang build of SailingPhysics (Linux, `-O2 -ffp-contract=off
-Wall -Wextra -Werror -Wshadow`), all pass:

| Check | Holds | Measured (big seas; classic in brackets where reported) |
|---|---|---|
| ClassicUnchanged | classic = main to 1e-7 | worst difference 0 |
| Spectrum | Hs 0.5%, Tm01 3%, modes in range | Hs exact; Tm01 within 0.4% of the continuous spectrum |
| MatchesDirectSum | grids = straight sum, 1e-4 | 8e-7 of each field's RMS |
| Interpolation | height within 6% RMS | 3.8-4.3% (classic 1.5-7.6%); slopes 20-25% for both (the 60 m short waves) |
| NoRepeat | under 0.6 | 0.49-0.59 (classic 1.00 at its tile) |
| NoTimeRepeat | under 0.5 | 0.36-0.43 (classic up to 0.86) |
| Groups | groupiness within 0.15, run within 0.6, biggest 1.45-2.3 Hs, of the reference | e.g. 14 m: groupiness 0.77 (reference 0.78, classic 0.59), biggest wave 1.80 Hs (1.70, classic 1.50) |
| Determinism | same bits in any order; 1 mm at t = 1e6 s | 0 of 30 grids differ; 2.4e-7 m |
| Depth | dispersion at 20 m | exact; 300 m waves at 0.63 of deep speed; Hs kept |
| SeaTrials | both sail | below |
| Cost | reported | 1.4-2.1 ms a key on one cloud core (classic 1.9-2.0) |

Sea trials (same seed, 60 s settle, 240 s measured):

| Trial | Speed | Slowest second | Pitch RMS | Heel | Biggest tilt |
|---|---|---|---|---|---|
| J/22 close-hauled, 20 kn, 3.5 m sea | 4.84 kn (classic 4.91) | 1.73 (2.24) | 5.0° (5.0) | 10.8° (10.5) | 41° (33) |
| Maxi reaching, 30 kn, 6 m sea | 20.79 kn (20.60) | 14.53 (15.36) | 2.6° (2.9) | 14.2° (14.4) | 35° (39) |

## Drawing (the follow-up to #905)

The switch: `sailing.BigSeas` (1 on, the default since Dec 15 2026; 0 the classic ocean) and `-SailingBigSeas=0|1` for one run,
which wins. `ASailingGameMode::BigSeasOn()` is the query (the hurricane's sea cap reads it: 5 m off, 12 m on).
`ASailingGameMode::UpdateOcean` sets `FOceanParams::Layout` from it each ocean update, so turning it in the console lays
the sea again. On the lake nothing changes (no ocean).

What the water reads, with no new texture or sampler slot in either water material:

- `OceanB` stays the 60 m tile. FOceanSeas' cascade 0 is FOcean's short cascade exactly, so it is uploaded from
  `FOceanSeas::PackShort` and read as before.
- `OceanA` is bound to an atlas instead of the 480 m tile (`AWaterSurface::BigSeasAtlas`, 264 x 199 RGBA32F, uploaded each
  frame, blended between the two 30 Hz keys as the physics blends them): cascades 1 to 12 in a 4 x 3 grid of 66^2 blocks
  (the 64^2 grid with a one-texel wrap gutter all round, so the hardware's bilinear read stays inside its block) and one
  last row of 12 texels, each cascade's (cos / cell, sin / cell, 1 = running, 0). `FOceanSeas::PackAtlas` writes it.
- `OceanParams.z` = 2 tells the shaders. `BIG_SEAS_HLSL` (make_materials.py) loops over the 12 cascades (running ones only),
  turns the map point onto each cascade's axes, wraps it into its block and adds height and slopes.
  - `M_WaterV4` (Medium and up): in the vertex shader only, inside the ocean mask's branch. Its slopes ride the long waves'
    interpolator (`LongN`), so the pixel shader reads only `OceanB`, as before. The shortest ladder waves are 30 m: eight
    vertices or more each inside the 4 m rings.
  - `M_Water` (Low): in both its vertex and pixel nodes, as its classic ocean term.
- `FOceanSeas::AtlasRead` is `BIG_SEAS_HLSL` line for line (the HLSL compiled as C++ against it: 1e-5 m apart, float
  rounding). `SailingSim.Physics.BigSeas.Drawn` holds AtlasRead plus the `OceanB` read to `FOceanSeas::Sample` at 1,200
  points over 20 km and six keys (worst 4e-5 Hs in height, 1e-4 of the slope RMS) and checks the table and every gutter.

Cost (unmeasured): 12 + 12 texture reads per water vertex on the open sea only (nothing on the lake: the mask's branch);
the CPU packs 12 grids it already evaluates for the physics and uploads 840 KB a frame. The Mac's water gate on the
Gulf and Ocean gale views with `-SailingBigSeas=1` says what it really costs; the ship-wake lesson (#907: code skipped by a
branch still cost registers) is why the lake storm view must stay at main's numbers too.

## Asked of the Mac and PC

Mac: build, `SailingSim.Physics.BigSeas` (about 3 minutes, most of it SeaTrials), the Physics suite, the boats gate, `scripts/polar.sh --quick`
and `--sea gale` (all unchanged: nothing reads BigSeas but the new tests). PC: MSVC build, the same tests, and the Cost
check's numbers (a key's grids).

For the drawing PR (needs `bean-approved` after its last push: make_materials.py): Mac `MATERIALS_ONLY=build_water,build_water_v4`
rebuild and commit of `M_Water`/`M_WaterV4`, build, `SailingSim.Physics.BigSeas` and `SailingSim.Visual`, the water gate as usual
(lake storm view at main's numbers), the Gulf and Ocean gale views with and without `-SailingBigSeas=1` (fps, GPU water
slice), and stills: Gulf gale from the chase camera and a low wide view, with and without, plus a 60 s recording with it on.
PC: MSVC build and the same tests.

## Left for later

- Reads (Dec 15 2026): the PC measured +4.4 ms of water CPU and +7 ms of game thread on Ultra 4K in the gale with big seas
  on (#934). `Height` read all six fields of both keys of 13 cascades, the corners worked out per field: 18 times classic's
  read. `FOceanSeas::ReadKeys` now finds the corners once per cascade for both keys and reads only the fields asked for
  (height alone for `Height`), wrapping by mask: 3 times faster, the same values to the bit. A read is still 6 to 11 times
  classic's (13 cascades against 2); the Cost check prints it and fails past 16.
- On by default since Dec 15 2026 (`SailingSim.Physics.BigSeas.DefaultOn`). Cost measured on the Mac (#934, 7f38e91): +1.1 to
  1.35 ms GPU on the Gulf and Ocean gale views (Ocean gale High 52.6 -> 49.7 fps). If GPU water (#902) moves the long waves to
  the GPU too, the physics keeps this CPU copy. CLAUDE.md's "off by default" line needs Bean's label to correct.
- Horizontal (choppy) displacement for sharper crests: drawing only, like classic.
- The 16 added-resistance bins stop at 500 m; a 17 s swell's longest waves fold into the last bin (harmless: a boat feels
  waves near her own length).
- The hurricane cap (O7): 5 m with big seas off, 12 m on (`ASailingGameMode::kBigSeasHurricaneCapM`, read where the hurricane starts; `-SailingHurricaneSeaCap=` still wins).
