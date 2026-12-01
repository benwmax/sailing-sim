# PR #832 Moth on the PC, head 18de159b (Nov 30 2026)

New worktree `D:\dev\ss-fix-wt\pr832-18de159b` (the old moth-bd020230 worktree has stale material edits from the import),
LFS pulled. MSVC build succeeded, 0 project warnings. Nothing was pushed to the PR branch. Bean's Saved was 7B5CA7BE
after every run.

- **SailingSim.Visual:** 111 tests, 108 succeeded, 3 with warnings, 0 failed.
- **SailingSim.Smoke:** 38 tests, 37 succeeded, 1 with warnings, 0 failed.
- **SailingSim.Fleet:** 19 tests, 10 succeeded, 9 with warnings, 0 failed.
- Dev package `Windows-pr832-18de159b`, warmed.

Gallery stills, 4K Ultra, by full asset path (`-SailingGallery=/Game/Boats/Moth/<part>`), 1920-wide webp:

| part | log | bounds |
|---|---|---|
| SM_Moth_Hull | 94,058 triangles (Nanite), 4 materials | 4.04 x 2.26 x 1.78 m |
| SM_Moth_Rudder | 9,264 triangles (Nanite), 2 materials | 1.95 x 0.96 x 1.99 m |
| SM_Moth_Mast | 2,904 triangles, 2 materials | 1.11 x 0.66 x 5.01 m |

These match the f7d54008 re-export (brackets on the hull, not the rudder).

**Sailing still at 12 kn: not possible on #832 alone.** The log says
`-SailingBoat=Moth matches no boat; sailing the J/22`. #832 has the Moth's models, but no fleet entry to sail; that's
#854 (Moth physics). `moth-sailing-12kn.webp` therefore shows a J/22 (48.3 fps, 4K Ultra) and isn't a Moth result. A
real sailing still needs #832 and #854 together, or main once both land.
