# Main 21527c55 on Windows (PC, Dec 1-2 2026)

**What's in it:** plain origin/main **21527c55**, with #863 (sine-free hashes) merged on top of 13645790.

**Setup:**
- Worktree `D:\dev\ss-fix-wt\pr862-f92d8d39`, moved clean to 21527c55, LFS pulled, crew junction.
- No merges, nothing pushed.
- MSVC build succeeded, 0 project warnings, 0 errors.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Visual | 113 | 110 | 3 | 0 | 14 min |
| SailingSim.Smoke | 39 | 38 | 1 | 0 | 1 min |
| SailingSim.Fleet | 19 | 11 | 8 | 0 | 18 min |
| SailingSim.Physics (PolarGate included) | 99 | 89 | 10 | 0 | 98 min |

**All pass. No failures.**

**Warnings:** this PC's usual ones only:
- The missing audio samples.
- The offline HTTP probe.
- The git-ignored `.detail` files.
- J22HeroMesh's tolerance note.

**Package:** `Windows-main-21527c55` (Development, warmed). It's the "before" side for #865's and #846's runs and the base of the lake soak.

Files: `test-*.json`, `status.txt`.
