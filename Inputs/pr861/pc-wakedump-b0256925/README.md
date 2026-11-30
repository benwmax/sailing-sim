# Wake foam dump on the PC, main b0256925 (Nov 30 2026), local only

A dev-only dump of the wake grid, applied locally to worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**, built
(0 project warnings), run, then restored with `git checkout --` and rebuilt (0 tracked changes, `status.txt`). Nothing
was committed or pushed to any PR branch. Bean's Saved was 7B5CA7BE after every run.

## The patch (`wake-dump.patch`, against b0256925)

- `WakeGrid.h/.cpp`: public `LastShiftR`, `LastShiftC`, `ShiftCount`, set in `FWakeGrid::Follow` (the re-centre shift
  in whole cells: rows north, columns east).
- `WaterSurface.cpp`: `-SailingDumpWake=<n>[+<n2>...]`. In `AWaterSurface::UpdateWakeGrid`, on the n-th wake frame
  handed to the upload (counted from 1), just before `UploadHalfs`, it writes to `Saved/Bench/wakedump-NNNN`:
  - `-float.raw`: RGBA float32, N x N x 4, as the worker made it (R height, G foam, B slick, A fold);
  - `-half.raw`: the FFloat16 bytes exactly as passed to `UploadHalfs`;
  - `-<channel>-{float,half}.png`: 16-bit grey, both stages on the float stage's min..max.
  
  It also logs one line: frame, sim time, N, cell, origin, last shift and shift count, row pitch, and float/half
  min/max and non-finite counts per channel.

## Run (repeat these exactly on the Mac)

```
git checkout --detach b0256925
git apply wake-dump.patch            # then build the editor (scripts/build.sh)
UnrealEditor <SailingSim.uproject> -game -windowed -ResX=3840 -ResY=2160 -nosplash -SailingBench=15 -SailingShot=wd \
  -benchmark -fps=60 -SailingSeed=1 -ForceRes -SailingQuality=Ultra -SailingScreenPct=100 -SailingNoHud -SailingNoGpuSlices \
  -nocrashreports -SailingDumpWake=300+600 -SailingShowCrew=0 -SailingWorld=Lake -SailingLaunch=1 -SailingBoat=Hobie \
  -SailingWind=10 -SailingTWA=90 -SailingHoldTWA=90 -SailingHour=14 -SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"
```

No `-SailingDemo`. `-benchmark -fps=60` gives a fixed frame step, so wake frame 300 lands at sim 5.0167 s and 600 at
10.0167 s. (On the Mac use `-ResX/-ResY` the display allows; the wake grid doesn't depend on resolution.) The PC's
exact line, with the uproject path, is in `args.txt`. Then compare the raw files' sha256 (`raw-sha256.txt`) or the
foam CSVs.

## PC results

**Repeatable:** two runs gave byte-identical raw files at both frames (`raw-sha256.txt`).

| dump | sim time | N, cell | origin (map m) | last shift / count | foam min..max (float / half) |
|---|---|---|---|---|---|
| 300 | 5.0167 s | 256, 0.25 m | 600.5, -576.0 | 10, 64 cells / 1 | 0..0.754972 / 0..0.754883 |
| 600 | 10.0167 s | 256, 0.25 m | 603.5, -560.0 | 12, 64 cells / 2 | 0..0.798609 / 0..0.798828 |

Row pitch 2048 bytes (half RGBA, 256 x 8); no non-finite values in any channel. (So the grid is 256 x 0.25 m = 64 m,
not the material's default `WakeGridRect` of 128 over 25.6 m that I quoted before.)

### Which stage shows the straight edges: the CPU field

`foam-0600-zoom8x-float-top-half-below.webp` shows the foam channel around the Hobie's trails at 8x nearest-neighbour,
gamma 0.4: float on top, half below. The full channels are `wakedump-NNNN-<channel>-{float,half}.webp` at 4x, gamma 0.5.
The foam values themselves are in `foam-0300-float.csv` and `foam-0600-float.csv`.

- **The CPU field already has the hard-edged structure.** The trails are thin, mostly one-cell (0.25 m) lines laid as
  straight segments with kinks, a few in parallel, with short soft smears across the track. Through the shader's
  bilinear read and `wakeBreak = saturate(wakeFoam*2 - (1-bubbles)*1.1)`, lines like these become flat, straight-edged
  bands and wedges a metre or more across: the planes.
- **The conversion doesn't add them.** Half equals float to about 3 significant figures (foam max 0.754972 vs
  0.754883), and the half previews match the float ones pixel for pixel by eye.
- **So it's not the D3D12 upload's pitch or orientation.** Row pitch is 2048 bytes as the texture expects, and the
  upload is fed exactly these bytes.

Whether this field differs on the Mac is the open question. If the Mac's dump at frame 300/600 (same args) has the same
straight one-cell trails, the field is the same everywhere, and the Mac's softer look comes from somewhere else (its
wake grid frame, its foam path, or its view). If the Mac's foam is broader and smoother, the CPU fill
(`FWakeGrid::Step`'s foam source, compiled by MSVC on the PC and clang on the Mac) is where to look.
