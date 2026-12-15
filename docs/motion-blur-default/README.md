# Motion blur off by default (Dec 22 release)

Bean's call (Dec 15 2026, "Default Off" on the sim thread's card): a new player sails with no motion blur, and can turn
it on in Settings > Graphics > Motion blur.

## Why

In real-time play the tier's light camera blur (`ApplyCameraLook`'s 0.25, a 90 degree shutter) smeared the water and the
wake near the boat on 50 to 86 frames of each Mac take; with the row Off, none
(https://claude.ai/artifact/L38jruh9fwGufpmdJk6jby). Fixed-step recordings miss it, which is why the gate stills never
showed it.

## What changed (code only, no material, Content or save-format change)

- The Motion blur row has two choices, **Off** and **On**. Auto is gone: it was the tier's look, which is what On gives on
  Medium and up anyway.
- `USailingSettings::MotionBlur` keeps -1 as its stored default. **-1 and 0 are Off for a player; only 1 is On.** Every save
  written before this change holds -1 (Auto, untouched by the player), so it reads as Off with no save migration, the
  save stays at version 1, and `SailingSim.Slice.SaveCarryOver` reads the fixtures back value for value. A player who had
  picked On keeps On; one who had picked Off keeps Off.
- `USailingSettings::BlurRow()` is the row in effect (`BlurRowFor`, pure, tested), and `BlurQualityFor` turns it into
  `r.MotionBlurQuality` in `ASailingGameMode::ApplyQualitySettings`: 4 for On, 0 for Off, untouched for the tier's look.
- **Benches** (`-SailingBench=`, `IsMeasuring`) keep the tier's look as before, so gate numbers are comparable with main.
- **Film mode** (a capture camera asking for blur, `CaptureMotionBlurAmount > 0`) keeps its own blur: Off leaves
  `r.MotionBlurQuality` alone there, and the capture camera sets 4 itself as before. Reference stills (blur 0) are as before.
- Other runs that ignore saved choices (`-SailingDemo`, `-SailingCapture=` stills, `-SailingShot=`, `-SailingDrill=`)
  now play with blur Off, as a new player does.
- `-SailingBlurRow=-1|0|1` sets the row for one run, not saved: -1 the tier's look (the old Auto, for main-beside-head
  comparisons in one build), 0 Off, 1 On. It wins over a bench too.
- `-SailingDebugRain`'s `Rain blur:` line prints the row in effect.

## Rain (#933, #942)

The rain blur term (`RainBlur.h`, `docs/rain-blur/`) and the late rain route (#942, keeps blur in rain) only matter when
the blur is drawn: for a player who turns On, for benches and for film mode. With the default Off neither changes what a
new player sees. #942's checks should run with `-SailingBlurRow=1` (or `-1`) in non-bench runs, or they compare two
pictures with no blur at all.

## Tests

`SailingSim.UI.GraphicsRows`: the default reads Off; an older save's -1 loads as is and reads Off; Off, On, a bench, and
`-SailingBlurRow` (On and the tier's look); `BlurQualityFor` for On, Off, Off in film mode, On in film mode and the
tier's look.
