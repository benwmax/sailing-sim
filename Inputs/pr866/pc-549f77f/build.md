# #866 (wildlife on the water) at 549f77f3 + main on the PC (Dec 3 2026, 01:40-01:46 local)

**Source:** branch tip 549f77f3, merged locally with origin/main b5d94fea5 as 0ab8c6ae. Not pushed.

**Previously failing:** `SailingSim.Wildlife.WaterReactions` at 8f521fb on MSVC (0 dives: `../pc-8f521fb/`). **It passes now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, **0 errors** (nothing to name from `866-build.log`) |
| `SailingSim.Wildlife` | 24: 24 clean (WaterReactions, WaterBudget, WaterFeeds, WaterJumps, WaterTables, WaterWhen, FloatOnWater, BoatAvoidance and the rest) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning (the missing `/Game/Audio/Samples/S_*` sounds), 0 failed |
