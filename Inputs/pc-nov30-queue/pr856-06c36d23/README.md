# PR #856 Lagoon 42 physics on the PC, head 06c36d23 (Nov 30 2026)

New worktree `D:\dev\ss-fix-wt\pr856-06c36d23`, LFS pulled. MSVC build succeeded, 0 project warnings. Nothing was pushed
to the PR branch.

- **SailingSim.Physics** (PolarGate included): 99 tests, 91 succeeded, 7 with warnings, **1 failed**, 98 min
  (`test-Physics.json`):
  - `SailingSim.Physics.L42Appendages`: "Expected 'Rudder's centre of pressure just aft of its stock' to be true"
    (logged twice, so likely for both rudders).
- **SailingSim.Fleet:** 19 tests, 9 succeeded, 10 with warnings, 0 failed, 18 min (`test-Fleet.json`).
