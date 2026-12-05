# Wake blend: the wake moves every frame (Dec 4 2026)

Fix B of the Dec 4 water deep dive (brief: `water/visuals-dec4/fix-brief.md` in the project files).

## Fault

`FWakeGrid` steps at a fixed 1/30 s on a worker. `AWaterSurface::UpdateWakeGrid` uploaded each finished step, a frame
late, into one texture (`WakeGrid`) that `V4_WPO` and `V4_SHADE` read with no blend in time. At 45-60 fps the boats'
waves moved on some frames and held on others: a judder in the wake only (the boat, the chop after #868, the clouds are
smooth).

## Fix

- The grid counts its fixed steps (`FWakeGrid::StepCount`): the solver's own clock is that x 1/30 s. Each finished frame
  carries it.
- `AWaterSurface` keeps the last three finished steps in a ring of three textures (`WakeGridMaps`). A new step goes into
  the oldest slot; a frame with no new step (the worker ran with less than a step of time) goes over the newest again.
- `FWakeBlendClock` (WakeGrid.h, plain) runs a render clock in the solver's time: each frame it advances by the frame's
  sim time, leaning gently (5% of the error per step of time) toward one step behind the newest step, and is clamped to
  the three steps' span. It picks the two steps around it and the blend between them.
- `ApplyWakeBlend` binds them as `WakeGridPrev` and `WakeGrid` with their own rects (`WakeGridRectPrev`, `WakeGridRect`:
  the grid re-centres in whole cells between steps) and sets `WakeBlend`. The water reads height (vertex) and height,
  slopes, foam, slick and fold (pixel) from both and blends: 1 read becomes 2 in the vertex shader, 5 become 10 in the
  pixel shader inside the grid. Outside a grid a step reads as flat water.
- The foam grid's wake channel (`WakeFoamPixels`) still takes the newest step: unchanged.

Why three textures, not two: a step finishes when the frames have added up to 1/30 s, so its lag behind the frame jitters
by up to a step. With two the window is one step wide and the clock has to hold or jump whenever the jitter crosses it
(replayed on the PC's VSync-off trace: on pace on 96% of frames). With three it has two steps of room and runs at the
frames' own pace (100% on every trace).

The price: the drawn wake is about one step (33 ms) further behind the boat than before (about 60-75 ms in all, from the
frame-late upload and the step's own remainder): 10 cm at 6 kn.

## Switch and test

- `-SailingClassicWakeBlend`: the newest step alone, as before (side-by-side recordings, the Dec 9-10 sweep).
- `SailingSim.Visual.WakeBlendClock` replays the PC's four recorded frame traces (`DetailBlendTraces.inl`, shared with
  #868's `DetailBlendClock`) and exact 60 and 45 fps through the game's pipeline (`FWakeGrid::TakeSteps`, the frame-late
  arrival, `FWakeBlendClock`): the drawn wake's time advances by the frame's length within 10% on 99% of frames (100% in
  the offline replay), never steps back, and stays under 100 ms behind the frame; the old way replays as the judder (on
  pace on under 1% of frames). Also a worker late every seventh frame, photo mode holding the world, and a 250 ms hitch.

## QA review (Dec 4, separate critical reviewer)

PASS WITH NOTES. Fixed: when the steps came late the clock jumped back a step (random jittery frames with a late worker:
backward steps in many runs); it now holds at the newest step. The bow curl (`DrawnWakeHeightAt`) read the newest step
while the water drew the blend; it now blends the same two slots. Open note: inside the grid the pixel shader takes 10
wake reads on nearly every frame; if the water gate shows it, blend only the height and slopes (the brief's fallback).
