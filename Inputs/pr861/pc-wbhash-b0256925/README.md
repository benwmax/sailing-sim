# WB_HASH test on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**. Each variant was patched into `scripts/make_materials.py`,
M_WaterV4 rebuilt with `run-python.ps1 make_materials.py -Only build_water_v4` (0 errors), shot, then restored with
`git checkout --` (0 tracked changes, `status.txt`). Nothing was committed or pushed to any PR branch. Bean's Saved was
7B5CA7BE after every run.

All shots are uncooked `UnrealEditor.exe -game`, High 1920x1080, `-benchmark -fps=60 -SailingSeed=1` (`args.txt`). Stern:
the stern-ab photo cam with `-SailingPhoto=5.02` (wake frame 300) and `=10.02` (600), crop 1300x580 at 350,500.
calm08 and helm12 are the end-of-bench frame (full frames).

- **A** (`wbhash-A-hoskins.patch`): `WB_HASH` becomes Dave Hoskins' hash12 ("Hash without Sine"), with the cell still
  wrapped by `fmod(c, 289)`. A Custom node can't declare a function, so it's two macros; `p3 += dot(p3, p3.yzx + 33.33)`
  adds the same d to each component, so `frac((p3.x + p3.y) * p3.z)` becomes
  `frac((p3.x + p3.y + 2d) * (p3.z + d))`.
- **B** (`wbhash-B-fmod17.patch`): the original sine hash with `fmod(c, 17.0)` instead of 289.

## Result: A removes the planes in the drawn foam. B doesn't.

`sheet-stern-default-A-B.webp` (crops): columns default, A, B; top row wake frame 300, bottom 600.

- **A:** both trails are soft-edged at both frames. **The straight-edged translucent panels are gone.** The foam reads
  as continuous wash with the lace texture, like the Mac's stills.
- **B:** the panels are still there at both frames, about as in default. So it isn't the cell wrap; it's the sine
  hash itself.
- **Default:** the panels as before.

`sheet-debug7-and-stern600-default-left-A-right.webp`: top row DebugFoam 7 (`wakeBreak`) at frame 300, default left and
A right; bottom row the drawn foam at 600, default left and A right.

- In `wakeBreak` with A the patches are rounder and the long straight cuts are mostly gone. **Some short straight seams
  remain** in the starboard trail (for example its lower edge). So the sine hash is most of the faceting at `wakeBreak`,
  but maybe not all. In the drawn foam (after the trail and pattern blend), A looks clean at this view at both frames.

`sheet-calm-helm-default-left-A-right.webp`: **A leaves the rest of the water as it was.** calm08 is PSNR 63.5 dB to
default, the same mirror and reflections; helm12 is 55.9 dB, the same chop and glints. The bubbles only feed boat foam
(`wakeBreak`), so this is expected.

## For the fix PR

`wbhash-A-hoskins.patch` is the change: three lines replacing the `WB_HASH` define at make_materials.py ~3993, nothing
else. The `FX_H2` sine hash (the foam pattern's hex tiling) didn't matter in pc-fxh2, but it is the same kind of hash,
so swapping it for hash12/pcg2d too would be consistent. If the remaining short seams in debug 7 matter, the next
candidate is the other `frac(sin(...))` hash in the shade code (`hsh`, DebugFoam only) or anything else seeded the same
way. They don't show in the drawn foam here.
