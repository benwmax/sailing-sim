# Main dfe29020 on the PC (Dec 2 2026, 19:53-22:10 local)

Worktree `D:\dev\ss-fix-wt\pr862-f92d8d39` moved to dfe29020 (origin/main, #867 merged on 88ddd68a). RTX 4090, UE 5.8.4.

## Result: clean build, no test failures, packaged

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim.Visual` | 113 tests: 110 clean, 3 with warnings, **0 failed** (14 min) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, **0 failed** (1 min) |
| `SailingSim.Fleet` | 19: 11 clean, 8 with warnings, **0 failed** (18 min) |
| `SailingSim.Physics` | 99: 92 clean, 7 with warnings, **0 failed** (98 min; TackLookAhead's 72 seeds are most of it) |
| `SailingSim.Wildlife` | 15: 15 clean (1 min) |
| Package | `Packaged\Windows-main-dfe29020` (Development); its 90 s warm-up exited 0. Bean's Saved restored (7B5CA7BE). |

No previously failing test to report: main 88ddd68a was all green on the PC too.

## The warnings (none is a game fault)

| Kind | Tests |
|---|---|
| The editor's internet probe timed out (`LogHttp ... generate_204`, a sandboxed test editor) | Fleet: Polar.Catalina22, Catalina30, Hobie16, ILCA7, J22, Lagoon42, Sunfish, Ship.Manoeuvres. Physics: GaleTackTiming, SurfingFlow, TackLookAhead, TackTime |
| `GalvestonBay.detail` / `GulfPassage.detail` not in the worktree (the git-ignored lidar shore detail) | Visual.TreeSpecies; Physics.DemoShoalGuard.Charts, DemoShoalGuard.Galveston, OceanSpectrum |
| `/Game/Audio/Samples/S_Wind` (and `S_GustRumble`) not found | Visual.ChaseCamera.Pawn, Smoke.AsyncPhysicsMatchesSync |
| `J22HeroMesh`: canoe 1.085 m^3 against the physics' 1.052, CB outside J22Mesh's tolerance | Visual.J22HeroMesh (a warning, as on 88ddd68a) |

The package is the one #871/#876's shore stills compare against.
