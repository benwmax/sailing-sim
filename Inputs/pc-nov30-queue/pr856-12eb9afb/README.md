# PR #856 Lagoon 42 on the PC, head 12eb9afb (Dec 1 2026)

**Setup:**
- Watch build: the head moved from 65b46020.
- Worktree `D:\dev\ss-fix-wt\pr856-06c36d23`, moved clean to 12eb9afb, LFS pulled.
- MSVC build succeeded, 0 project warnings.
- Nothing was pushed to the PR branch.

## The earlier failure: `SailingSim.Physics.L42Appendages` still PASSES

It failed on 06c36d23 and has passed since 65b46020. L42Hull and L42PropellerDrag pass too.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Physics | 102 | 93 | 9 | 0 | 98 min |
| SailingSim.Fleet (Polar.Lagoon42 included) | 19 | 12 | 7 | 0 | 18 min |
| SailingSim.Visual | 113 | 109 | 3 | 1 (expected) | 13 min |

## The expected failure: `SailingSim.Visual.FleetMesh` (Lagoon 42)

This is a known failure (coordinator, Dec 1 17:54 UTC). The re-imported Lagoon meshes aren't committed yet; the Mac will re-import and commit them. The numbers are the same as on 65b46020:

```
Expected 'Lagoon 42: draft 1.270 m (physics 1.377)' to be true.
Expected 'Lagoon 42: canoe volume 15.414 m^3 within 2% of the physics 14.753' to be true.
Expected 'Lagoon 42: centre of buoyancy (-0.196, -0.000, -0.425) within 2 cm of (-0.197, -0.000, -0.303)' to be true.
```

I'll recheck it on the head that brings the new meshes.

**Nothing else failed.**

**Warnings:** this PC's usual ones:
- The offline HTTP probe.
- The missing `S_Wind`/`S_GustRumble`/`S_SailFlog` samples. `S_SailFlog` is newly referenced on this head, and it's missing here the same way as the other two.
- The git-ignored `.detail` files.

Files: `test-Physics.json`, `test-Fleet.json`, `test-Visual.json`, `status.txt`.
