# Hobie 16 stern water A/B, #830 at 7353ba53 (package Windows-pr830-7353ba53-hero), PC, Nov 30 2026

stern2 shot (a)'s photo camera (`-SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"`), lake launch 1, Hobie, 10 kn, TWA 90,
14:00, crew off, 3840x2160 Ultra. Full frames (1920 wide) and 2400x900 crops of the water behind the transoms
(`crop-water-*`), one per version.

**Switches on this build** (source check, 7353ba53): there is **no `-SailingClassicWakeGrid`** and **no transom-churn
switch** (the churn comes from the hull-clip map inside M_WaterV4). Run instead, with the switches that exist and touch that
water: **default**, `-SailingClassicHullClip`, `-SailingNoHullClip` (WaterSurface.cpp 1397/1405), `-SailingNoFoamGrid` (the
wake foam grid, 2907), `-SailingNoBowWave`.

| Version | faceted, angular lighter planes fanning behind each transom | blocky white streaks behind the hulls |
|---|---|---|
| default | there | there |
| ClassicHullClip | there, the same | there |
| NoHullClip | **changed on the right**: that fan narrows to a thin white ribbon; the left is as default | there |
| NoFoamGrid | there, the same | there |
| NoBowWave | there, the same | there |

(Photo mode isn't frame-locked like film mode, so small differences between versions are expected.)

**Read: none of these switches removes either artefact.** Neither is the foam grid, the bow wave or the hull clip itself
(NoHullClip only reshapes one side). The flat, angular, semi-transparent shapes look like **spray sheet quads** (M_Spray
sheets off the transoms). This build has no spray switch; #855's packages do (`-SailingNoSpray`, `-SailingSprayOnly=sheet`).
The artefacts are the same with `-SailingClassicHobie16`, so the stock Hobie on `Windows-pr855-c48ba6d8` with that camera,
default vs NoSpray vs SprayOnly=sheet, would settle it in about 3 minutes. Offered.
