# Traced Gulf run on main dfe29020: what the game-thread spikes are (PC, Dec 3 2026, 01:46-02:25 local)

**Why:** the 1 h Gulf soak on 88ddd68a (`../gulf-88ddd68a/`) had 147 game-thread frames of 44-68 ms with render and GPU normal. This run names them.

**Run:**
- `Packaged\Windows-main-dfe29020`, the soak's settings: Gulf launch 2, swell 1.5, demo, 15:00, crew off, 4K Ultra at 100%.
- 30 min with `-statnamedevents`.
- A `-trace=cpu,frame` trace was started at 1200 s and stopped at 1500 s (`-SailingExecAt=1200:Trace.File...;1500:Trace.Stop`), 1.5 GB. The trace stays on the PC.

**Whole run:** 53.0 fps, p99 23.5 ms; game 13.5 ms (p99 20.9), render 18.8. The same picture as the 88ddd68a soak: spikes of 45-51 ms on the game thread, 10-19 frames over 45 ms per 10 min.

## The 21 game-thread ticks over 40 ms in the traced 5 minutes (`long-ticks.txt`)

| Ticks | Where the time goes (self time) |
|---|---|
| **1** (2,641 ms at 1200.5 s) | `StaticMeshComponent` 2,628 ms: the **trace's own start** (the first traced frame), not the game's. Ignore. |
| **2-3** (62.5 ms) | "Game thread idle time" 47 ms: the game thread waiting for the render thread on the frames right after the trace start. Ignore. |
| **14 of the other 18** (40.6-46.2 ms) | **`SailboatPawn` (the player's pawn's Tick) with 24-29 ms of its own time**, outside every named scope inside it. In tick 4 its only children are `Sailing_BoatPhysics` 0.01 ms and `MoveComponent` 0.01 ms. |
| **4 of the other 18** (40.6-44.1 ms) | **`TrafficManager` > `Sailing_Traffic` > `Sailing_TrafficStep` > `ParallelFor`: 27-30 ms** waiting (`ParallelFor.Wait`). The traffic boats' parallel step (tick 9: Sailing_TrafficStep 32.1 ms, its ParallelFor 29.6 ms). |

Summed over the 21: SailboatPawn self 403 ms (19 ms a tick); ParallelFor.Wait 100 ms; the named Sailing_* scopes are all small (traffic boat step 1.3 ms a tick, water 1.2, rig lines 1.0, boat visuals 0.7, wind-map rows 0.7).

**What it means:**
- The Gulf's 45 ms frames are one block of about 25-30 ms landing on the game thread, in one of two places:
  - unscoped time in the player pawn's Tick;
  - the traffic step's ParallelFor wait.
- Both are about the same size, which suggests one cause: the game thread waiting on work queued to the task workers. Candidates are the player boat's step job behind the traffic boats' (or the ocean FFT's) tasks, or the other way round.
- Neither shows on the lake or in Galveston's bay (one such frame in 2 h), where there is no swell and no ocean.

**Next step:**
- Export the *worker threads'* events for two of these ticks (4 and 9) from the trace kept on the PC. That shows what the workers were running while the game thread waited. One Insights call, about a minute. I didn't run it here because an editor was running tests.
- A `TRACE_CPUPROFILER_EVENT_SCOPE` around the waits in `ASailboatPawn::Tick` (the step job's completion) would name the pawn's 25 ms directly.

`status.txt` is the run's log.
