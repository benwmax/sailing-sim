# PR #861 water facets on the PC: e62c54c0 vs main fd58ea5f (Nov 30 2026)

PR tip **e62c54c06** (`claude/water-facets-fix`); main **fd58ea5f** (its merge base, so the two builds differ only by
the PR). One worktree, `D:\dev\ss-fix-wt\pr861-e62c54c0`: main built and packaged as `Windows-main-fd58ea5f`, then the
PR head built (0 project warnings), tested and packaged as `Windows-pr861-e62c54c0`. Each package was warmed once.
Nothing was pushed to the PR branch. Bean's Saved was 7B5CA7BE after every run (`status.txt`, args in `args.txt`).

Tests on the PR build: **SailingSim.Visual** 111 tests (108 passed, 3 with warnings, 0 failed); **SailingSim.Smoke**
39 tests (38 passed, 1 with warnings, 0 failed).

Stills: packaged Development, D3D12, 3840x2160 Ultra at 100% (1:1), no HUD, 15 s bench, shot at the end; main then PR
for each view. `<view>-main.webp` / `<view>-pr.webp` are the full 4K frames; `compare-*` stack main (top) over PR.

## 1. Hobie stern (stern-ab camera `-5.6,0,1.5,0,-22`, 10 kn TWA 90, 14:00)

`stern-crop-main/pr.webp` (2600x1160 at 700,1000, 1:1), plus 1:1 crops of the open water behind the transoms
(`stern-1to1-middle-main-top.webp`) and of the starboard trail (`stern-1to1-stbdfoam-main-top.webp`).

- **Straight-edged foam planes: not gone.** The flat, hard-edged translucent wedges and blocks in and around both trails
  are in the same places and the same size on the PR.
- **Foam streaks: not gone.** The bright trails and their cellular texture look much the same at 1:1. Maybe a little
  softer in places, but there's no clear change.
- **Does D3D show the Mac's blotches on main?** Not as the Mac shows them. The Mac's main (`docs/water-facets/stern-before-after.jpg`)
  has khaki-and-dark pixel-stepped patches over the open water between the hulls. On the PC that water has khaki and dark
  ripple patches (`stern-1to1-middle`), but they follow the ripples, with no blocky stepping. On the PR they're a touch
  dimmer and about the same shape. So on D3D the blotches are faint at most. **The PC's visible defect is the foam
  planes**, which the Mac's main still never shows.
- The foam planes aren't an Ultra or 4K thing. Main at **High 4K** (`compare-stern-High4K-main-top.webp`, main top,
  PR below) and at **High 1920x1080** (`stern-High1080-main.webp`, the Mac's tier and size) show them just the same. The
  Mac's stills are uncooked `run-game` with Metal; these are a cooked Development package with D3D12. So the planes
  come from that difference (cooked vs uncooked, or D3D12 vs Metal) or from something only the PC hits. From switches2
  (`Inputs/pr830/pc-7353ba53/stern-ab/switches2/`): only `-SailingClassicWater` removes them, and `-SailingHideBoat`
  keeps them.

## 2. Other views (main top, PR below)

- **Calm 08:00, 3 kn** (`compare-calm08-main-top.webp`): **the mirror reflection is kept.** The hull's reflection and the
  sky in the far water look the same; the glassy gate works on D3D.
- **17:00 low sun, toward the sun** (`compare-graze17-main-top.webp`): **the far sparkle is kept.** The glitter path and
  the far water are unchanged. The near water in the boat's shadow is slightly flatter on the PR.
- **Helm-eye at 12 kn** (`compare-helm12-main-top.webp`): about the same. The near water beside the bow is a little
  flatter, with fewer small bright glints within about 30 m. The far water is unchanged.
- **Storm** (`storm-main/pr.webp`): no visible change (PSNR 35.2 dB, the closest pair).

Full-frame PSNR main vs PR (different runs, so wave phase counts too): stern 23.1, calm 27.9, graze17 29.1,
helm12 25.9, storm 35.2 dB.

## 3. fps at 4K Ultra (packaged, GPU slices on, 30 s each, alternating main/PR twice)

| view | main run 1 | PR run 1 | main run 2 | PR run 2 | main mean | PR mean |
|---|---|---|---|---|---|---|
| helm-eye 12 kn | 48.5 (p99 25.6) | 47.9 (26.3) | 47.7 (27.0) | 48.1 (27.1) | 48.1 | 48.0 |
| storm | 43.0 (27.6) | 42.7 (28.2) | 44.2 (27.5) | 42.9 (27.5) | 43.6 | 42.8 |

Helm-eye is unchanged. Storm reads 0.8 fps lower on the PR, but main's two runs differ by 1.2 fps themselves, so
that's within the noise of four runs. The 15 s still runs agree: storm 43.0 main vs 43.2 PR, helm 50.1 vs 50.2.

## 4. Against the Mac (`Inputs/water-facets/mac-6cb1f922/`, the PR's `docs/water-facets/`)

- The Mac's before/after shows the blotches between the hulls cleared and the trail's lace evened out. Its main never had
  the PC's straight-edged foam planes.
- On the PC the PR keeps calm, sparkle and storm the same and costs nothing measurable. But it doesn't touch the PC's
  main Hobie defect, the foam planes, at Ultra 4K, High 4K or High 1080p.
- A next step for the planes on the PC would be the switches2 set on this cooked main (`-SailingClassicFoam`,
  `-SailingNoFoamGrid`, `-SailingDebugFoam`) at 1:1, plus the same view in uncooked `run-game.ps1` on the PC. That would
  split cooked-vs-uncooked from D3D-vs-Metal.
