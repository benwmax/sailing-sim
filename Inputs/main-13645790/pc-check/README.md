# Main 13645790 on Windows (PC, Dec 1 2026)

**What's in it:** plain origin/main **13645790**, with the merged Hobie (#830), Lagoon (#831), Moth physics (#854) and Moth art (#832), checked together.

**Setup:**
- Worktree `D:\dev\ss-fix-wt\pr862-f92d8d39`, moved clean to 13645790, LFS pulled, crew junction.
- No merges, nothing pushed.
- MSVC build succeeded, 0 project warnings, 0 errors.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Visual | 113 | 109 | 4 | 0 | 13 min |
| SailingSim.Smoke | 39 | 38 | 1 | 0 | 1 min |
| SailingSim.Fleet (every boat's polar, Hobie 16, Lagoon 42 and Moth included) | 19 | 10 | 9 | 0 | 18 min |

**All pass. No failures.**

**Warnings:** this PC's usual ones only:
- The missing `S_Wind`/`S_GustRumble`/`S_SailFlog` samples.
- The offline HTTP probe in the long polar tests.
- J22HeroMesh's tolerance note.
- The git-ignored `.detail` files.

`SailingSim.Visual.FleetMesh` passes here, including the Lagoon 42. It's the test that fails on #856's branch (the Lagoon re-import not committed there yet).

**Run notes:**
- Visual and Smoke ran in one runner (rq2, 17:35-17:51 local). Fleet ran in the next (rq3, 18:55-19:14), after a fresh incremental build of the same tree. The first Fleet run was abandoned when I stopped rq2 to fix a variable-name bug of mine in the runner.
- Package: `Windows-main-13645790` (Development, warmed, exit 0). It's the "before" side of #864's rain stills.

Files: `test-Visual.json`, `test-Smoke.json`, `test-Fleet.json`, `status.txt`.
