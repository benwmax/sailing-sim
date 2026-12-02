# PR #865 Moth phase 2 wiring on the PC, head fc799b852 (Dec 2 2026)

**The tree:**
- fc799b852 with origin/main **21527c55** merged locally: 14b9b906, parents fc799b852 and 21527c55b. The merge was clean.
- Nothing was pushed.
- Worktree `D:\dev\ss-fix-wt\pr865-0bcf7997`, moved to fc799b85.
- The brief named 0bcf7997; the head had moved to fc799b852 before this step started, and this is that head.

**Packages:**
- PR side: `Windows-pr865-fc799b85-m21527c5`.
- Main side of the stills: `Windows-main-21527c55`.

**Bean's Saved** was restored after every run (7B5CA7BE).

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| MSVC build | | Succeeded, 0 project warnings | | | 3 min |
| SailingSim.Visual | 113 | 110 | 3 | 0 | 14 min |
| SailingSim.Smoke | 39 | 38 | 1 | 0 | 1 min |
| SailingSim.Fleet | 19 | 11 | 8 | 0 | 18 min |
| SailingSim.UI | 46 | 44 | 2 | 0 | 0.5 min |
| SailingSim.Physics | 99 | 91 | 8 | 0 | 98 min |

**All pass.** Every crew test in Visual passes, including CrewFeet, CrewPose, CrewElbow, CrewHeldLine, CrewHullClearance and MetaHumanCrew.

**Warnings:**
- This PC's usual ones: missing audio samples, HTTP probe, git-ignored `.detail` files.
- UI.LoadingStill also logs a missing glyph for U+2190 (left arrow) in the UI font. Slate falls back to its last-resort font; it's not a failure.

## Lacewing show-crew stills: Ultra 1080p, main 21527c55 (left) vs PR (right)

**Args:** `-SailingBoat=Lacewing -SailingLaunch=1 -SailingDemo -SailingTWA=100 -SailingHoldTWA=100 -SailingWind=14 -SailingShowCrew=1`, 14:00, seed 1, `-benchmark -fps=60`, 14 s. The command lines are in `args.txt`.

**Framing:** chase, side and close views, plus a helm close-up (`-SailingCamDist=2.6 -SailingCamPitch=-15 "-SailingCamTarget=-1.2,0,0.6"`).

The chase views aren't photo-held, so the two builds sit at slightly different moments.

| View | Main 21527c55 | PR |
|---|---|---|
| **helm** (`compare-moth-helm-*`) | **The raised-arm pose:** the helm hikes with both arms up over his head, hands open, holding nothing. | **Fixed.** He hikes off the wing rack with his arms down and his hands in at his chest/front, toward the tiller extension. No raised arms. |
| **chase** | The plain stand-in Moth (white hull, no racks) with the helm's arm up. | The hero Moth: black wing racks and trampoline, dark mast, rigging. The helm hikes on the rack with his arms down. |
| **side** | The stand-in on its foils. | The hero Moth on its foils, with the wand and the rack outline. |
| **close** (the main from to leeward) | The sail and battens. | The same sail, now with the dark mast and rigging. |

**One thing to know about the PR's helm still:** large lens droplets appear across the frame. The close camera sits in the spray of a foiling Moth, and lens water is on outside the capture mode. It isn't a fault of the boat.

Files: `<view>-main.webp` / `<view>-pr.webp`, `compare-<view>-main-left-pr-right.webp`, `test-*.json`, `status.txt`, `args.txt`.
