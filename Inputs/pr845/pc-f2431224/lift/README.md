# #845 asset head f2431224 (M_BirdFar without Has Pixel Animation) against main 8768dacc: the r3c far lift, PC, Nov 29 2026

Fresh worktree `D:\dev\ss-fix-wt\pr845-f2431224` (detached, LFS pulled; only Content/Wildlife/Birds differ from the last
head's assets). **MSVC build Succeeded, 0 project warnings, 0 errors**; Dev package `Packaged\Windows-pr845-f2431224`, warmed.
Main re-shot on the existing `Packaged\Windows-8768dacc` (not read from its encoded master, so the crops stay lossless).

Same take as `../../pc-b49b7af4/lift/`: the W20b r3c fixed set-up, camera 464 m from the raft (far quads), 13 deg lens,
film mode (`-benchmark -fps=60`, motion blur on), 3840x2160 Ultra, TSR at native, 1,320 frames each (48-92 s at 1/30 s).
**Boat telemetry byte-identical between the two builds.** The raft flushes in both.

Crops as before: 1280x220 at (0,1270), #845 top, main bottom, lossless: `pair-<frame>.webp` (858-936), `zoom2x-pair-0906/0918`,
and the lift as an animation (`lift-840-959-...webp`, 120 frames, q85).

| Frame | SSIM of the crop, #845 vs main |
|---|---|
| 858 / 870 / 882 | 0.9966 / 0.9965 / 0.9959 |
| 894 / 900 / 906 | 0.9949 / 0.9868 / 0.9810 |
| 912 / 918 / 924 / 936 | 0.9778 / 0.9782 / 0.9766 / 0.9848 |

(b49b7af4's were 0.994 falling to 0.968.)

## Read

- **The far birds now look like main's.** In the lift (`zoom2x-pair-0906`, `-0918`) the birds on both sides are crisp single
  shapes with sharp wings: the soft, blotchy, haloed birds b49b7af4 drew are gone.
- **The speckle on the water is in both builds now:** faint dark and orange flecks under the lift on main as well (e.g.
  `zoom2x-pair-0906`, bottom, at the right). It isn't #845's.
- **What still differs: some flying birds take different paths** from main once they lift (in `zoom2x-pair-0918` the
  upper birds sit at different places; resting and early-lift birds match). That accounts for the SSIM falling to 0.977
  during the lift. Each bird looks the same, they just aren't in the same place. Presumably the flight paths depend on
  something #845 changes; worth asking the wildlife thread if paths are meant to match main's.

Both takes are then encoded by `reel-encode.ps1` and their PNGs removed on a pass (test takes).
