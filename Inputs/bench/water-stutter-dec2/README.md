# Water stutter recordings A-E: main 88ddd68a on the PC (Dec 2 2026, 18:45-19:00 local)

**Question:** does the water hitch every 1.5-2 s, and which settings remove it?

**Answer from these clips:** no clip shows a hitch every 1.5-2 s, and none shows the water jumping. That includes the as-is build (A), so these recordings don't reproduce the stutter. The variants can't be ranked against a hitch that isn't there.

## How they were recorded

- `Packaged\Windows-main-88ddd68a` (Development), Lake demo, 1920x1080, on the player path (no `-SailingBench`, so the player's display settings apply).
- Bean's Saved was held aside and restored after each run (7B5CA7BE).
- ffmpeg `gfxcapture` of the game window only (`max_framerate=60`, lossless x264rgb). Each run's first frame was checked to be the game (`*-probe.webp`).
- 15 s per clip, starting after the load.

| Clip | Change |
|---|---|
| A-asis | none |
| B-nomotionblur | `r.MotionBlurQuality 0` |
| C-velocitypass0-cooked | `r.Water.SingleLayer.VelocityOutputPass 0` (ExecCmds) |
| D-maxfps30 / E-maxfps40 | `t.MaxFPS 30` / `40` |
| A-stopped | wind 0 (boat stopped) |
| A-uncooked, C-velocitypass0-uncooked | the editor binary, uncooked; C's line in a temporary `[SystemSettings]` (restored, git status clean) |

## Method (`wst2_analyse.py`, `wst2_even.py`)

**Per captured frame:**
- The mean absolute pixel change in two open-water patches left and right of the boat.
- The frame's capture time.
- A frame whose patches didn't change at all counts as a repeat: the game hadn't drawn a new one.

**Then:**
- Spikes: new frames moving more than 2.5x the clip's median.
- Gaps over 40 ms.
- The autocorrelation peak between 0.5 and 4 s, to find a rhythm.
- Evenness: the share of new frames moving under half or over 1.5x the median.

## Results (`motion-summary.json`, `evenness.json`, `motion-A-E.webp`)

| Clip | New frames/s while recorded | Repeats | Spikes over 2.5x | Gaps over 40 ms | Strongest rhythm (0.5-4 s) | Frames over 1.5x |
|---|---|---|---|---|---|---|
| A-asis | 41 | 130 | 0 | 1 | 2.48 s, r 0.10 | 3.8% |
| B-nomotionblur | 37 | 157 | 0 | 17 | 2.11 s, r 0.12 | 6.7% |
| C-velocitypass0-cooked | 40 | 140 | 0 | 19 | 0.61 s, r 0.12 | 6.7% |
| D-maxfps30 | (cap) | 224 | 0 | 93 | 0.99 s, r 0.58 (the 30-in-60 beat) | 0% |
| E-maxfps40 | (cap) | 203 | 0 | 45 | 2.35 s, r 0.14 | 1.1% |
| A-stopped | 41 | 129 | 0 | 6 | 3.54 s, r 0.13 | 7.4% |
| A-uncooked | 59 | 7 | 0 | 1 | 2.43 s, r 0.11 | 6.3% |
| C-velocitypass0-uncooked | 58 | 15 | 0 | 2 | 2.40 s, r 0.10 | 5.1% |

- **No spikes in any clip,** and no frame where the water stops and then moves under half the median (0% everywhere). A held-then-caught-up step would show here.
- **No rhythm:** every autocorrelation peak is r 0.10-0.14, which is noise. The one exception is D, where the 30 fps cap beats against the 60 Hz capture.
- **The repeats are the frame rate, not a hitch.** The cooked game ran about 41 new frames a second while recording, so about one capture frame in six repeats, spread evenly (red ticks in the plot). The uncooked runs drew 58-59 a second and barely repeat.
- **Recording costs frame rate.** Cooked A unrecorded is about 50 fps on this view, so the capture and encode take about 9. A judder this small could be hidden or caused by the capture itself.

## What this leaves

- Bean's 1.5-2 s hitch may need conditions these clips didn't have: a different view, Ultra at 4K, VSync on a 60 Hz display, or a longer session.
- A video capture at 41 fps can't settle it. **An in-game per-frame log of the water's clocks would:** the detail blend clock that #868 fixes, and the wave and wake updates. See `../small-wave-stutter-868/`: its `DetailBlendClock` test shows main's detail clock running under half speed 25-30% of frames on the PC's recorded frame times. That is a texture-level judder this pixel measure can't separate from camera motion.
- Raw clips (lossless, about 1.4 GB each) stay on the PC in `Artifacts\bench\wst2\`.
