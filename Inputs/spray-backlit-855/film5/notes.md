# #855 at 85e8be35: film5, spume and mist alpha, PC, Nov 30 2026

pr855 worktree detached to 85e8be35 (code only): **MSVC build Succeeded, 0 warnings, 0 errors**. Dev package
`Packaged\Windows-pr855-85e8be35`. Takes as film4 (`rec.ps1` film mode, 4K Ultra, Gulf launch 2, Mistral from 315, 16:30,
demo TWA +65, chase camera, 120 frames at 1/30 s after 8 s), into the sun and sun behind, five versions, every take with
`-SailingDebugSprayLog`: **1** as is, **2** `-SailingSpumeAlpha=0.5`, **3** `-SailingSpumeAlpha=0.25`, **4**
`-SailingSpumeAlpha=0.25 -SailingMistAlpha=0.5`, **5** `-SailingNoSpray`. All 10 takes ran normally (120 frames each).

## "Spray:" lines from take 1 (`spray-log-take1.txt`)

Into the sun:

    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 145 sheet 4 mist 0 spume 5
    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 1909 sheet 26 mist 585 spume 344
    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 2196 sheet 33 mist 89 spume 561

Sun behind:

    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 143 sheet 4 mist 0 spume 7
    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 1943 sheet 17 mist 563 spume 335
    Spray: air 32.0 kn, gale 1.00, torn 1.00, spume share 1.00 scale 1.00; live drops 2189 sheet 32 mist 75 spume 550

## Light over the water band vs no spray (frame 60, rows 1100-2160)

| Version | into the sun | sun behind |
|---|---|---|
| 1 as is | +2.26 | +3.38 |
| 2 spume 0.5 | +0.62 | +1.87 |
| 3 spume 0.25 | +0.61 | +1.43 |
| 4 spume 0.25, mist 0.5 | **+0.46** | **+1.19** |
| (no-spray luma) | 60.99 | 62.08 |

## Do they still read at normal viewing size?

Judged on the full frame at 1920 and 640 wide (`*-f060-*.webp`), and the 2x crops (`zoom2x-*`, top to bottom: 1, 2, 3, 4, no spray).

| | tan streaks (spume) | round blotch (mist, sun behind) |
|---|---|---|
| 2 spume 0.5 | **gone** in both views | **still reads clearly**, if anything plainer without the streaks around it |
| 3 spume 0.25 | **gone** | **still reads clearly** |
| 4 spume 0.25 + mist 0.5 | **gone** | **fainter, but still visible** as a soft pale patch at the right of the frame |

Read: the spume alpha removes the streaks (0.5 is already enough; 0.25 adds little). The round blotch is the mist's and
only dims with the mist alpha; at 0.5 it's still there. Into the sun the frame is clean from version 2 on.
