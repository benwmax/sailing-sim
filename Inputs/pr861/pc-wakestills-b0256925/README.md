# Wake stills at fixed wake frames on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**: patched, built, run, restored with `git checkout --` and rebuilt
(0 tracked changes, `status.txt`). Nothing was committed or pushed to any PR branch. Bean's Saved was 7B5CA7BE after
every run.

## How each still is pinned to a wake frame (repeat this on the Mac)

Photo mode holds the world, wake included, from `-SailingPhoto=<s>` on, and the stern-ab photo camera is placed then.
With `-benchmark -fps=60`, wake frame n is uploaded at sim n/60 s (frame 300 at 5.0167 s, 600 at 10.0167 s: the dumps).
So `-SailingPhoto=5.02 / 6.02 / 10.02` freezes the wake just past wake frames 300 / 360 / 600, and the bench's
end-of-run screenshot shows it. The log (`wake-still.patch`, `-SailingStillWake=…`) confirms the clock stopped at sim
5.0500 / 6.05 / 10.05 s (frames 303 / 363 / 603 hold until the end), and held frames match the end still to 39-41 dB
PSNR (camera settling and TAA). The C++ patch is only for this log line; the stills themselves need no code change
beyond `wake-debug.patch` for DebugFoam 5-9.

Common args (`args.txt` has every exact line):

```
-game -windowed -nosplash -SailingBench=15 -SailingShot=<name> -benchmark -fps=60 -SailingSeed=1 -ResX=1920 -ResY=1080 -ForceRes
-SailingQuality=High -SailingScreenPct=100 -SailingNoHud -SailingNoGpuSlices -nocrashreports -SailingShowCrew=0 -SailingWorld=Lake
-SailingLaunch=1 -SailingBoat=Hobie -SailingWind=10 -SailingTWA=90 -SailingHoldTWA=90 -SailingHour=14 "-SailingPhotoCam=-5.6,0,1.5,0,-22"
-SailingPhoto=<5.02 | 6.02 | 10.02> [-SailingQuality=Medium | -SailingClassicWater | -SailingDebugFoam=<5..9>]
```

Names: `<tier>-<view>-wfNNNN` (`high-default-wf0300`, `medium-default-wf0600`, `high-classicwater-wf0300`,
`high-debug7-wf0600`, …), each as `-full.webp` (1920x1080) and `-crop.webp`. The crop box is the same on every image:
**1300x580 at 350,500** of the 1920x1080 frame (ffmpeg `crop=1300:580:350:500`). The photo-mode hint shows in the bottom
left of some stills (`-SailingNoHud` doesn't hide it); it's outside the water that matters.

## Results

`sheet-default-persistence-medium-classic.webp` (crops), in pairs: High 300 and High 360 on the top row, High 600 and
Medium 300 in the middle, Medium 600 and ClassicWater 300 at the bottom.

- **Persistence: the planes are there at all three moments**, wake frames 300, 360 and 600. Straight-edged translucent
  panels sit in both trails behind the transoms each time. They move and change shape with the wake, but they're
  always there; it isn't a one-frame event.
- **Medium (300, 600): planes there too.** Medium also draws M_WaterV4.
- **ClassicWater: no planes.** No wake foam is drawn, and its log shows no wake frames at all: classic water doesn't run
  the wake grid's upload.

`sheet-debug5-9-default-wf0300.webp`, wake frame 300, in pairs: debug 5 and 6 on the top row, 7 and 8 in the middle,
9 and the default view at the bottom.

- 5, `wakeFoam`: broad soft bands with straight sides along both trails.
- 6, `wakeFold`/2: flat, about 1.
- 7, `wakeBreak`: the bands thresholded into patches with straight, cut edges.
- 8, `trail`: large flat panels with hard edges.
- 9, all foam: the planes as drawn.

The same pattern shows at 600 (`high-debug*-wf0600-*.webp`).

These are the frames the Mac's set should match: same args, `-SailingPhoto` 5.02 / 6.02 / 10.02, the same crop box. If
the Mac's `wakeFoam` (debug 5) at these frames is smooth while the PC's has straight-sided bands, the difference sits
between the texture and `wakeFoam` in the shader (`c.g` at make_materials.py 3826), even though the CPU field (dump) and
the sampling (pc-wakesample) agree.
