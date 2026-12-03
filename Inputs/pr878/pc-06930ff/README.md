# #878 trace scopes at 06930fff + main: the Gulf's slow game-thread ticks, named (PC, Dec 3 2026, 05:55-06:36 local)

**Source:** branch `claude/project-thread-4vo2cu` tip 06930fff, merged locally with origin/main b5d94fea5. MSVC build clean, packaged `Windows-pr878-06930fff` (Development).

**Run:** the gulf-trace-dfe29020 settings: Gulf launch 2, swell 1.5, demo, 15:00, crew off, 4K Ultra at 100%, 30 min, `-statnamedevents`, `-trace=cpu,frame` from 1200 to 1500 s (1.5 GB, kept on the PC).

**Result:** 53.0 fps, p99 23.1 ms, max 57.1 ms; game 13.3 ms (p99 20.6), render 18.8. **12 game-thread ticks over 40 ms** in the traced 5 minutes (40.6-48.8 ms), after skipping the trace's first 2 s. Every thread over each was exported (`slow-ticks.txt`).

## What holds the time

| Ticks | Scope with the time (game-thread self time) |
|---|---|
| **9 of 12** (1, 3, 4, 6, 7, 8, 9, 10, 12) | **`Sailing_PawnDemoPilot` 22.5-32.0 ms**, inside `Sailing_PawnTick SailboatPawn_2147482377 J/22 (player)`. Every other `Sailing_Pawn*` sub-scope is under 0.1 ms. |
| **3 of 12** (2, 5, 11) | **`Sailing_TrafficBoat #2 Tern Catalina 22 SailboatPawn_2147480638`**: one AI boat's step at 27.2-31.4 ms. In tick 2 it ran on the game thread; in 5 and 11 on a worker, with the game thread in `ParallelFor.Wait` 27.0-27.4 ms. The other boats (#1 Windsong J/22, #3 Osprey Catalina 30) take 0.6-2.7 ms. |

Summed over the 12 ticks: `Sailing_PawnDemoPilot` 248.9 ms. No other `Sailing_Pawn*` scope reaches 0.3 ms.

**What `Sailing_PawnDemoPilot` covers** (`SailboatPawn.cpp` 1407-1454 on the branch):
- The demo's autopilot block.
- `DemoGuard.Update(...)`, the shoal guard's lookout that reads the chart ahead (docs/demo-shoal-guard, sailing-feedback #31).
- `DemoPilot.Update`, the crude-tack and heel bookkeeping, and the chase camera's rotation.
- The 22-32 ms is almost certainly the lookout's march over the Gulf's terrain. Nothing else in the block is heavy, but the scope doesn't split it, so this is inferred, not measured.

**So the Gulf soak's 45 ms game-thread frames are mostly demo-only work.** The player doesn't run the demo pilot or its shoal guard. Only the 3 traffic-boat ticks (Tern's occasional 30 ms step) would reach a player.

**Next scopes** would settle both:
- one around `DemoGuard.Update`, with the look distance and cells marched in its name;
- one inside `FTrafficSim`'s boat step: substeps, collision, the swell solve.
