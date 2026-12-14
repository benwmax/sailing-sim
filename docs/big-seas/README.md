# Big seas: FFT long waves on the ocean (storm plan O6)

Storm plan item O6, for the Jan 15 update: irregular seas that come in groups and can stand 5 to 15 m, without visible
repeats. This is the **physics part only**, as code. Nothing in the game turns it on yet.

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
will handle a bit differently, which is why **Bean does a feel check before it ships turned on**. That needs the drawing
part first (the waves you see must be the waves the boat feels), which is a January material slot.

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

## Asked of the Mac and PC

Mac: build, `SailingSim.Physics.BigSeas` (about 3 minutes, most of it SeaTrials), the Physics suite, the boats gate, `scripts/polar.sh --quick`
and `--sea gale` (all unchanged: nothing reads BigSeas but the new tests). PC: MSVC build, the same tests, and the Cost
check's numbers (a key's grids).

## Left for later

- **Drawing (January, material slot, needs `bean-approved`)**: `AWaterSurface` uploads the running cascades (`FOceanSeas::Evaluate`,
  six interleaved floats a node) and `M_WaterV4`'s ocean term reads them, turned by each cascade's rotation. Then a game switch
  (`-SailingBigSeas` or a weather field) and Bean's feel check. Talk to the GPU water thread (item 7) first: if the long waves
  move to the GPU too, the physics keeps this CPU copy.
- Horizontal (choppy) displacement for sharper crests: drawing only, like classic.
- The 16 added-resistance bins stop at 500 m; a 17 s swell's longest waves fold into the last bin (harmless: a boat feels
  waves near her own length).
- The hurricane cap (O7): raise from 5 m when BigSeas is on in the game.
