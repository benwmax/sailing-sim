# #874 (coach queue, slices 1 and 2) at e1d228ed + main on the PC (Dec 3 2026, 00:02-00:06 local)

**Source:** branch tip e1d228ed (the shadowing fix), merged locally with origin/main b5d94fea5. e1d228ed already contains it, so HEAD is e1d228ed.

## Build: FAILED at the link, 10 errors

- **No compile errors**, and no C4251/C4458/C4459/C4456/C4457 lines: the shadowing fix holds on MSVC.
- **The link fails:** `UnrealEditor-SailingSimTests.dll : fatal error LNK1120: 10 unresolved externals`.
  - All ten are `SailCoach::FQueue` members that `CoachQueueTests.cpp` calls: `Words`, `HoldSeconds`, `Push`, `SetLive`, `Update`, `DropLive`, `Recall`, `Shown`, `IsSorted`, `Alpha`.
  - They're referenced from `FSailingCoachQueueTimingTest`, `LiveTest` and `RecallTest`.
  - The full lines are in `first-errors.txt`.

**Cause:**
- `class FQueue` in `Source/SailingSim/Public/UI/CoachQueue.h` (line 47) has no `SAILINGSIM_API`.
- On Windows each module is its own DLL. The tests module (`SailingSimTests`) can call only what SailingSim exports.
- The Mac's clang links the modules' symbols without the export, which is why it builds there.

**Fix:** `class SAILINGSIM_API FQueue`. Add the same to any other free function or class in `CoachQueue.h` the tests call (`FMessage` and `FStats` are plain structs used inline: fine).

**Tests:** UI, Drills, Slice and Career did not run (no editor binary).
