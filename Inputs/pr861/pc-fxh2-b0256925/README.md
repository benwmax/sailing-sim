# FX_H2 / coarse-streak test on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**, clean before and after. Each variant was patched into
`scripts/make_materials.py`; `M_WaterV4` was rebuilt with `run-python.ps1 make_materials.py -Only build_water_v4`
("Materials built: 1 builders", 0 errors); then uncooked `UnrealEditor.exe -game` ran at 3840x2160 Ultra, 15 s bench.
The tracked files were restored after each variant (`git checkout --`), and the worktree ended with 0 tracked
changes (`status.txt`). Nothing was committed or pushed to any PR branch. Bean's Saved was 7B5CA7BE after every run.

- **Variant A** (`fxh2-variant-A.patch`): `FX_H2` becomes the pcg2d integer hash (Jarzynski & Olano 2020) on
  `asuint(float2(c_))`, written as nested macros (`FX_HA/FX_HB/FX_HX`), since a Custom node's code can't declare a
  function.
- **Variant B** (`fxh2-variant-B.patch`): in `FOAM_PAT()`, `foamStreak = FOAM_MEAN.y` (the coarse streak channel at its
  mean everywhere).

## Result

**Neither removes the planes.** `compare-stern-default-A-B.webp` stacks default, A and B (each crop 1:1 in
`stern-*-crop.webp`). The straight-edged translucent panels in both trails are in all three, about the same size and
place. A changes the fine foam detail (the cap lace near the port transom differs), and B evens out the long streaks,
but the facets stay.

So the sin hash's precision and the coarse streak channel are **ruled out**. The cause isn't in the foam *pattern*
(`FOAM_PAT`). It's upstream, in what decides *where the trail foam is drawn and how opaque*. From all the PC rounds:
only `-SailingClassicWater` removes it; `-SailingDebugFoam` shows it isn't caps; `-SailingNoFoamGrid`, `-SailingNoHullClip`
and `-SailingClassicHullClip` keep it; the cooked and uncooked builds both show it; High and 1080p too.

**Variant A doesn't hurt the look elsewhere.** Calm 08:00 at 3 kn (`compare-calm08-default-top-A-below.webp`) keeps the
mirror, and helm-eye at 12 kn (`compare-helm12-default-top-A-below.webp`) looks the same. The integer hash is a safe
swap if you want it for its own sake. It just isn't the fix.

## What's left to look at (not run)

Straight edges a metre or two across, in the wake/trail foam only, point at something *interpolated across triangles*
rather than computed per pixel. For example, a wake-foam input carried from the vertex stage (the wake grid's fold
`c.a`, `wakeFold`, or the Jacobian `J *= wakeFold` in the WPO path near line 3822) and interpolated over the water
rings' 0.5-2 m cells, then thresholded in `wakeBreak = saturate(wakeFoam * 2 - (1 - bubbles) * 1.1)`. A hard threshold
on a per-vertex value draws exactly these flat-edged panels. Why only D3D would show it (Metal may interpolate or
choose ring LODs differently, or the Mac's view sat on a finer ring) is the open question. Two cheap checks:
`-SailingWaterRings=7` against default on this stern view, and a debug colour of `wakeFoam` before the threshold.
