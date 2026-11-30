# #832 Moth re-export at f7d54008 (PC, Nov 29 2026)

Worktree `moth-bd020230`, new local branch `pc/moth-f7d54008` at f7d54008 (a fast-forward of 7f6fab1b; only
`export_game_moth.py`, `game_moth.json` and docs changed). Editor build up to date, then `make-moth.ps1` with no
`-Rebuild` (re-export from the existing `Artifacts\moth-build`, then reimport). Full runner log in `status.txt`.

**Local commit 18de159b** on `pc/moth-f7d54008`: `Content/Boats/Moth`, 18 files. **Not pushed** (waits for Bean's typed
"push 832").

## Counts

| Part | bd020230 | f7d54008 | expected |
|---|---|---|---|
| SM_Moth_Hull | 93,626 (twin 11,420) | **94,058** (twin 11,436) | 94,058 |
| SM_Moth_Rudder | 9,696 (twin 742) | **9,264** (twin 726) | 9,264 |

432 triangles moved from the rudder to the hull. Gallery bounds: rudder 1.95 x **0.96** x 1.99 m (was 1.95 x 1.02 x
1.99); hull unchanged at 4.04 x 2.26 x 1.78 m.

## Rudder bounds (FBX, as Blender reads it; Blender's y is Unreal's mirrored)

| | x | y | z |
|---|---|---|---|
| old rudder | -0.075..1.875 | -0.088..**0.934** | -1.403..0.591 |
| new rudder | -0.075..1.875 | -0.030..**0.934** | -1.403..0.591 |

The bracket side (the brackets sat beside the rudder head, 6-9 cm off the stock) came in from 0.088 to 0.030. The **0.93 m
side is unchanged: that's the tiller extension**, which still swings out to the side (see `gallery3-SM_Moth_Rudder.webp`).
If the "-0.9 m on the bracket side" in the brief meant the 0.93 m reach, it's the tiller extension, not the brackets.

## Stills

- `rudder-before-after-crop.webp`: left bd020230, right f7d54008, the same 1100x900 crop of the rudder head. The four
  bracket pads that floated beside the rudder head are gone; only the pintle block on the stock remains.
- `gallery3-SM_Moth_Rudder.webp`, `gallery3-SM_Moth_Hull.webp`: full gallery views (Ultra, 3840x2160, package
  `Windows-pr832-f7d54008-moth`, warmed once). The brackets now sit on the hull's transom under the gantry arms.

## Tests (same worktree, after the import)

- SailingSim.Visual: 111 tests, 108 succeeded, 3 with warnings, 0 failed (`test-Visual.json`).
- SailingSim.Fleet: 19 tests, 11 succeeded, 8 with warnings, 0 failed (`test-Fleet.json`); at bd020230 it was 10 / 9 / 0.
