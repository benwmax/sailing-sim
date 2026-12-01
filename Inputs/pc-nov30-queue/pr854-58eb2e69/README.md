# PR #854 Moth physics on the PC, head 58eb2e69 (Dec 1 2026)

**Setup:**
- Watch build: the head moved from 5984a5a5.
- Worktree `D:\dev\ss-fix-wt\pr854-cabd46d6`, moved clean to 58eb2e69, LFS pulled.
- MSVC build succeeded, 0 project warnings.
- Nothing was pushed to the PR branch.

## The previous failure: `SailingSim.Visual.CrewFeet` now PASSES

On 5984a5a5 (and on its local merge with #832) it failed with "Lacewing 11, Helm crew 0 (stance 1, starboard tack, hike 0.0): left foot stands on the floor tilted: heel -0.40 m, toe -0.33 m". On 58eb2e69 it passes, with no warnings.

`SailingSim.Fleet.ConfigsComplete`, which failed on cabd46d6, still passes.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Visual | 111 | 107 | 4 | 0 | 13 min |
| SailingSim.Fleet | 19 | 12 | 7 | 0 | 18 min |
| SailingSim.Physics (PolarGate included) | 96 | 88 | 8 | 0 | 98 min |

**No failures.**

**Warnings:** all this PC's usual ones, none a failure:
- The offline HTTP probe.
- The missing `S_Wind`/`S_GustRumble` samples.
- The git-ignored `GalvestonBay`/`Marseille`/`GulfPassage` `.detail` files.

Files: `test-Visual.json`, `test-Fleet.json`, `test-Physics.json`, `status.txt`.
