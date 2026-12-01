# PR #854 Moth physics on the PC, head cabd46d6 (Nov 30 2026)

New worktree `D:\dev\ss-fix-wt\pr854-cabd46d6`, LFS pulled. MSVC build succeeded, 0 project warnings. Nothing was pushed
to the PR branch.

- **SailingSim.Physics** (PolarGate included): 96 tests, 87 succeeded, 9 with warnings, 0 failed, 98 min
  (`test-Physics.json`).
- **SailingSim.Fleet:** 19 tests, 9 succeeded, 9 with warnings, **1 failed**, 18 min (`test-Fleet.json`):
  - `SailingSim.Fleet.ConfigsComplete`: "Expected 'Every boat in the table' to be 12, but it was 11". The Moth adds
    a 12th boat, and one table (the fleet configs or the reference-polar list) still has 11.
