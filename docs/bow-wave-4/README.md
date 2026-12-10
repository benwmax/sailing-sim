# Bow wave 4: per-boat specials (cloud work list item 14, Dec 2026)

The parts of the bow-wave plan's phases 4-6 and the per-boat specials (V7) that need no new texture or material.
The fine bow grid and dense water patch at the hull (phase 4) and the bubbly wake (phase 5's bubbles) are the
"hull flow and bubbles" item for the Jan 15 update (work list item 16). Phase 5's drifting, ageing foam already ships:
the wake's foam feeds the W4 foam grid, which drifts it downwind and draws it as lace as it ages.

## What it does

- **The frigate's own wake limits** (`FWakeGrid::LimitsFor`, `FWakeGrid::FHull::MaxDepth/MaxHeight/BowFoamFroude`), **off by
  default** behind `sailing.BowWave4Limits` (1 turns them on): Bean saw the frigate's waves look like teeth on Dec 9, because her
  push already sits on the old 0.6 m ceiling; they stay off until her push is sized to the solver. When on: every hull
  used to share one draft limit (2.3 m) and one height limit (0.6 m). Now a hull's limits follow her waterline: up to 30 m the
  old ones exactly (every boat but the frigate; the maxi's 29.6 m keeps them); from 30 to 50 m they grow to a ship's. The
  frigate (52 m) counts 3.1 m of her draft and the water near her may stand 0.95 m. Power vessels keep the old limits (their
  wakes are the Kelvin wake's, #894).
- **A bone in her teeth** (with `sailing.BowWave4Limits` only). A fine bow's crest spills white from a length Froude number of 0.30 (bow wave 2). The frigate's bluff
  bow piles water at her stem from 0.14 (about 6 kn), full by 0.2 (8 kn).
- **White water between a catamaran's hulls** (`FWakeGrid::TunnelFor`, `TunnelAt`). The two inner bow waves meet on her
  centreline and heap into a broken crest that runs aft between the hulls. The grid now knows the water between her hulls
  (between the outermost hulls' inner sides, along the length they share, from a fifth of the way aft of the bows to just past
  the sterns) and spills it white by her speed for her length (from 0.25, full by 0.4). The curl on every hull came with #889.
- **Moth strut spray** (`BowWave4Visuals.cpp`, `Sailing::StrutCrossing`, `StrutSprayFor`, `StrutKickFor`). Flying, a Moth
  has no hull in the water, so it left no wake and no spray. Each lifting foil's strut now leaves a thin streak of white on the
  wake grid where it cuts the sea and throws sheets, drops and mist (a rooster tail under a metre at full speed) from 10% of
  the spray pool (High and Ultra), from 6 kn, full at 16 kn.
- **The peeling sheet** (bow-wave plan phase 6; `Sailing::BowPeelFor`, `PeelSection`, in `ASailboatPawn::UpdateBowWave`).
  Past hull speed (hull Froude number 0.38, full by 0.55) or in a slam, the curl's lip overturns: past its shoulder the sheet
  becomes a tongue that rises, curls over outward and down (an overhang) and ends clear of the sea, and the bow spray peels
  from the tongue's tip instead of the lip at her side.

## Switch and args

- `sailing.BowWave4 0|1` (console), `-SailingClassicBowWave4` (one run): everything above off at once.
- `-SailingDebugStrutSpray` logs once a second: strut crossings, grid blows, spray quads, refused (pool share).

## Checks

The grid tests ran offline: `WakeGrid.cpp` and the tests built with clang against a small stand-in for the engine types
(`-Wall -Wextra -Werror -Wshadow` clean), SailingPhysics as polar.sh builds it.

| Test | Offline result |
| --- | --- |
| `SailingSim.Visual.BowWave4Limits` | every boat but the frigate keeps 2.3 / 0.6 / 0.30; frigate 3.10 m, 0.95 m, 0.14; Hobie tunnel y -0.72..0.72, x -2.52..2.52 |
| `SailingSim.Visual.BowWave4Tunnel` | Hobie 16 at 12 kn: mean foam between the hulls 0.24 (patches to 0.93), 0 without |
| `SailingSim.Visual.BowWave4Frigate` | frigate at 8 kn: bow foam 1.00 (old limits 0.00); at 6 kn 0.07; highest 0.95 m; white share beside her 0.14 |
| `SailingSim.Visual.BowWave4Struts` | crossing, spray by speed, streak |
| `SailingSim.Visual.BowWave4Peel` | the tongue reaches 0.44 m, its tip curls back to 0.39 m and hangs 7 cm up (shoulder 30 cm) |

Every boat but the frigate runs the solver exactly as before (same limits, same spill share: the test holds it to bow wave 2's).
The game-side code (`BowWave4Visuals.cpp`, `UpdateBowWave`, `AWaterSurface::UpdateWakeGrid`) is not compiled yet: Mac and PC.

## To check on the Mac and PC

- Build (Mac), MSVC (PC), `SailingSim.Visual.BowWave4*`, `SailingSim.Visual` (WakeFold, BowCrest, CapsizeWater unchanged), Smoke.
- Stills with and without `-SailingClassicBowWave4`: the frigate at 8 kn from ahead and abeam (bone in her teeth); a Hobie 16 at
  12-16 kn from astern and low abeam (white between the hulls); the Moth flying at 15 kn (`-SailingDebugStrutSpray`); a J/22 or
  Sunfish planing in a gust past hull speed for the peel (or `-SailingKnockdownAt` slams).
- Water gate (boats scope, the strut spray and peel are game-thread work).
