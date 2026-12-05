# Small-wave stutter (Dec 2 2026)

Bean, Dec 2: "the water still has a stutter... every 1.5-2 seconds... does not affect the boat or clouds". The research
spike found two faults in how the water is drawn (frames themselves are on time on the PC after #837/#839). This page is
fault 1, the short waves' blend. Fault 2 (each clipmap ring's grid snap giving one frame of false motion vectors) is a
Config line and waits on the PC's player-settings recordings.

## The fault

`FWaveDetail` (the short waves: chop, ripples, capillaries, long chop) is evaluated on a worker at 30 Hz, and
`AWaterSurface::UpdateDetail` blends two frames, also on a worker, for the instant the *next* frame draws them:
`Ahead = T + this frame's length`. The frame pair only advanced when the render clock `T` passed the newer frame, and the
blend weight was clamped to 1. So whenever `Ahead` had crossed the newer frame and `T` had not, the blend sat on the newer
frame (the chop held), and the next frame jumped to catch up.

Replaying the PC's recorded frame times (`Inputs/bench/stutter-main/`, `Inputs/bench/lake-streaks-837/stutter/` on the
inputs branch) through that logic: the chop moved under half speed on about 30% of frames and over 1.5 times on 20-30%.
Even at an exact 40 fps cap every fourth frame held. The beat between 30 Hz and the frame rate drifts, which is what
makes it come and go every second or two.

## The fix

- The pair follows `Ahead`, not `T` (`AWaterSurface::DetailAdvanceDue`).
- The restart guard (two frames evaluated on the game thread) is tested on `Ahead` and one step wider
  (`DetailNeedsRestart`): tested on `T` it would have fired every time the pair advanced ahead of the clock.
- The next frame's length is predicted from the render clock's own steps, smoothed (`DetailAhead`, factor 0.15, about six
  frames), not `GetDeltaSeconds`. A step of zero (photo mode holds the world) leaves the estimate alone, so the chop
  stands still and doesn't creep back. The plan said "the render clock's last step"; on the traces the last step alone
  doubled the advance error (the PC's frame times alternate), so it is smoothed:

| prediction | VSync off: off pace | p95 advance error |
|---|---|---|
| before (pair on `T`) | 55% | 20.5 ms |
| last step | 10% | 13.3 ms |
| smoothed step (this PR) | 2.2% | 8.0 ms |
| none (aim at `T`, a frame late) | 1.6% | 7.4 ms |

  (full 60 s VSync-off trace, main d8f2a3dc; "off pace" = under half or over 1.5 times the frame's length.)

`-SailingClassicDetailBlend` puts the old way back for side-by-side recordings.

## Test

`SailingSim.Visual.DetailBlendClock` replays 900 recorded frames from four PC traces
(`Source/SailingSimTests/Private/DetailBlendTraces.inl`) through the same helpers `UpdateDetail` uses, the worker frames
taken as ready, and holds: off pace on at most 4% of frames, p95 advance error under 10 ms, never clamped, no restarts
after the start, never backwards; the old way replays as the stutter (over 20% off pace). Also an exact 25 ms cap (every
advance within 0.1 ms), 200 held frames, and a 250 ms hitch.

Results of the replay (900 frames each, first 60 skipped):

| trace | before: slow / fast | now: slow / fast | now p95 |
|---|---|---|---|
| VSync off | 30.3% / 25.3% | 0.5% / 2.5% | 8.3 ms |
| VSync on | 28.5% / 26.5% | 0% / 0% | 3.6 ms |
| after #839 | 30.3% / 31.2% | 0% / 0.5% | 4.3 ms |
| 40 fps cap | 25.0% / 0% | 0% / 0% | 0.01 ms |
