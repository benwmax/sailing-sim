# PR #856 Lagoon 42 on the PC, head 65b46020 (Dec 1 2026)

**Setup:**
- Watch build: the head moved from 06c36d23.
- Worktree `D:\dev\ss-fix-wt\pr856-06c36d23`, moved clean to 65b46020, LFS pulled.
- MSVC build succeeded, 0 project warnings.
- Nothing was pushed to the PR branch.
- The PR has since moved again, to 12eb9afb. That head is queued next (prw2).

## The previous failure: `SailingSim.Physics.L42Appendages` now PASSES

It failed on 06c36d23 ("Rudder's centre of pressure just aft of its stock"). Commit 9affa0e4e fixed the test's sign. L42Hull and L42PropellerDrag also pass.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Physics | 99 | 92 | 7 | 0 | 99 min |
| SailingSim.Fleet (Polar.Lagoon42 included) | 19 | 9 | 10 | 0 | 18 min |
| SailingSim.Visual | 111 | 105 | 5 | **1** | 13 min |

## New failure: `SailingSim.Visual.FleetMesh` (Lagoon 42)

The 06c36d23 run had no Visual pass, so this is the first Visual result for #856 on the PC.

```
Expected 'Lagoon 42: draft 1.270 m (physics 1.377)' to be true.
Expected 'Lagoon 42: canoe volume 15.414 m^3 within 2% of the physics 14.753' to be true.
Expected 'Lagoon 42: centre of buoyancy (-0.196, -0.000, -0.425) within 2 cm of (-0.197, -0.000, -0.303)' to be true.
```

**What it means:** the fleet model's Lagoon hulls, as checked into this branch, don't match the physics' rebuilt hulls and keels.
- The model is 10.7 cm shallower.
- Its canoe volume is 4.5% bigger.
- Its centre of buoyancy is 12 cm lower.

This looks like a fleet model built before slice 12's physics hulls. A `make-boat-models` rerun for the Lagoon would show whether that's all it is.

## Warnings: none is a failure

They're this PC's usual ones:
- The offline HTTP probe.
- The missing `S_Wind`/`S_GustRumble` samples.
- The git-ignored `.detail` files.
- J22HeroMesh's tolerance warning.

Files: `test-Physics.json`, `test-Fleet.json`, `test-Visual.json`, `status.txt`.
