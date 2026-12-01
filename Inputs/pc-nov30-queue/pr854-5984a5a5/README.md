# PR #854 Moth physics on the PC, head 5984a5a5 (Dec 1 2026)

**Setup:**
- The brief named 0c2d631d. The branch tip at 01:05 local was 5984a5a5, so that's what ran.
- Worktree `D:\dev\ss-fix-wt\pr854-cabd46d6`, moved clean to 5984a5a5. LFS pulled, crew junction in place.
- MSVC build succeeded, 0 project warnings.
- Nothing was pushed to the PR branch.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Visual | 111 | 107 | 3 | **1** | 13 min |
| SailingSim.Fleet | 19 | 11 | 8 | 0 | 18 min |
| SailingSim.Physics (PolarGate included) | 96 | 89 | 7 | 0 | 98 min |

**Fixed since cabd46d6:** `SailingSim.Fleet.ConfigsComplete` (12 vs 11) now passes.

## The one failure: `SailingSim.Visual.CrewFeet`

The test's message: "Lacewing 11, Helm crew 0 (stance 1, starboard tack, hike 0.0): left foot stands on the floor tilted: heel -0.40 m, toe -0.33 m".

Lacewing 11 is the PR's moth. The helm's left foot sits 7 cm lower at the heel than at the toe.

**Whether it's the missing Moth model:** probably, but I can't prove it from here. This PC has no Moth model or sockets file. Without sockets the crew's attach points come from the geometry (`CrewDerivedAttachPoints`), and the floor under a moth helm is the wing racks rather than a cockpit sole. A run on the Mac, with the model, would tell: if CrewFeet passes there, this is the missing model.

## Warnings: none is a test failure

- **8 Fleet polar tests and 5 Physics tests:** an HTTP connectivity probe timing out (google.com/generate_204, no network for the editor).
- **ChaseCamera.Pawn:** the `/Game/Audio/Samples/S_Wind` and `S_GustRumble` sounds aren't on the PC.
- **J22HeroMesh:** the hero's canoe body is 1.085 vs 1.052 m^3, and its centre of buoyancy is outside J22Mesh's tolerance. This is a warning, not a failure.
- **TreeSpecies, DemoShoalGuard, OceanSpectrum:** the git-ignored `GalvestonBay.detail`, `Marseille.detail` and `GulfPassage.detail` aren't in this worktree.

Files: `test-Visual.json`, `test-Fleet.json`, `test-Physics.json`, `status.txt`.
