# PR #853 Mac checks: claude/project-thread-xjsu7y at 32d8ff2

Run Nov 28 2026, 21:26-22:36 UTC, on the Mac (Apple M5 Pro), worktree `Artifacts/wt-frigate`, lock owner `frigate-853`.

## Build

`scripts/build.sh`: succeeded.

## Tests (one filter at a time)

| Filter | Result |
|---|---|
| SailingSim.ShipRig | 4/4 pass (Motion, Pose, SetShape, Table) |
| SailingSim.Smoke.ShowCrew | 2/2 pass (ShowCrew, ShowCrewShip) |
| SailingSim.ShipOutside | 4/4 pass (Commonwealth, Decks, Groups, Table) |
| SailingSim.Visual.HullClip | 1/1 pass |
| SailingSim.Visual.ShipWatch | 2/2 pass (Deck, Stations) |

## Gate (`scripts/gate.sh --scope boats --merge claude/project-thread-xjsu7y`)

The merge onto origin/main (8768dacc9) fast-forwarded, so the gate tree is 32d8ff2 itself.

Its full test run had 482 of 484 pass. Two failed:

- `SailingSim.Visual.RigClearance`: Catalina 22, the lazy jib sheet passes through crew 0's spine (8.4 cm, 16 samples)
  close-hauled on starboard, fresh (heel 22, TWA 45, boom -20).
- `SailingSim.Visual.SheetClearance`: Catalina 22, the same sheet (6.8 cm, 60 samples); Maxi 100, the lazy jib sheet
  passes through crew 4's spine (4.7 cm, 3 samples) 5.0 s into a tack.

**Both fail identically on origin/main 8768dacc9**, built in the same worktree. They predate this PR, which touches only
the frigate rig, the ship visuals and the Show crew toggle. The nightly's "PASS" for 8768dacc9 this morning likely
skipped tests on an unchanged hash.

Bench, rerun with `--no-tests` on 32d8ff2 (full recook): **gate: pass** (High at full resolution, floor 45).

| View | fps | p99 ms | GPU ms |
|---|---|---|---|
| beam8 | 59.3 | 19.02 | 16.15 |
| beat15 | 54.3 | 21.0 | 17.7 |
| marina | 54.8 | 19.35 | 16.92 |
| helm-eye | 54.7 | 20.62 | 17.01 |
| slip | 49.3 | 21.62 | 19.61 |
| crew | 50.6 | 21.94 | 18.72 |

Full CSV: `bench-boats.csv`.

## Still with crew forced on

`scripts/run-game.sh 20 -SailingBoat=Comm -SailingWorld=Gulf -SailingLaunch=2 -SailingShowCrew=1 -SailingShot=frigate-nocrew
-SailingCamYaw=120 -SailingCamPitch=-8` -> `frigate-nocrew.png` (Medium, 1440x1080, 90 fps).

No figures on deck. Enlarged, the deck shows guns, boats, gratings and red hammock cloths, and nothing upright. At this
camera distance a sailor would be only about 5-8 px tall, so a closer framing would be a stronger check. The dark shape
to her port side is a bird gliding low (wildlife), not a figure.
