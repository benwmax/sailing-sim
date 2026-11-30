# PR #831 (Lagoon 42 rebuild) at 58f16721 on the PC, Nov 30 2026

Head 58f16721 ("Lagoon 42 slice 11: the light copy"), in the reused worktree `D:\dev\ss-fix-wt\pr852-30b9ea2f` detached
there (LFS pulled, crew junction). Build and the Visual and Fleet suites only, as asked; no speed checks or bench.

- **MSVC build: Succeeded, 0 project warnings, 0 errors.**
- **`SailingSim.Visual`: 108 tests, 108 pass** (105 clean, 3 with warnings), **0 failed** (`test-Visual.json`).
- **`SailingSim.Fleet`: 19 tests, 19 pass** (12 clean, 7 with warnings), **0 failed** (`test-Fleet.json`).

Every warning is one main 8768dacc carries on this PC too, none about the Lagoon 42: ChaseCamera.Pawn's missing audio
samples, J22HeroMesh's volume and buoyancy note, TreeSpecies' optional `GalvestonBay.detail`, and the HTTP-probe timeout
in seven of the long polar tests (Polar.Lagoon42 among them, the same timeout as the others).
