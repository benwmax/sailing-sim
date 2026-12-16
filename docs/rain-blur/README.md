# No motion blur while rain falls (Dec 18 release)

Brief: `/mnt/project-files/storm/dec18-briefs/extra-rain-motion-blur-bars.md` (storm research thread). Code only:
`Source/` and this page.

## The fault

In heavy rain, on some real-time frames, the rain streaks over the water turned into wide, short, upright bright blocks
with a dithered fill, over the lower half of the picture. Over the sky and the boat the streaks stayed thin. At least as
old as the Dec 9 build.

Counts on main `69b4042b4`, gate storm view, demo autopilot tacking, stills 1 s apart during normal play:

| Machine | Tier | Default blur | Blur amount 0 |
|---|---|---|---|
| Mac | Ultra | 9 of 120 | 0 of 120 |
| Mac | High | 3 of 60 | |
| Mac | Medium | 2 of 60 | |
| PC (1080p) | Ultra | 3 of 60 | 0 of 60 |
| PC (1080p) | High, Medium | 0 of 60 each | |

The PC's film masters (film mode's 180 degree shutter) show them too.

Cause: the rain streaks are translucent and write no velocity, so the engine's motion blur smears each streak by the
velocity of the surface behind it. Over the boat (still to the chase camera) and the sky that is about zero; over the
water streaming past it is not. Which real-time frames trigger it is not known (a fixed-step recording of 600 frames
shows none), but with the blur off there are none.

Judge this fault only from stills taken at least 1 s apart in normal play, never from a recorded clip: every clip frame
follows a capture hitch.

## The change (`RainBlur.h`)

A rain term, 1 with no rain and 0 once rain streaks are drawn round the camera, scales the motion blur amount:

- **Player's and chase view** (`ASailingEnvironment::ApplyCameraLook`): the look's 0.25 becomes 0.25 x term (Medium, High,
  Ultra). On Low, which sets no amount of its own, the engine's 0.5 is overridden down by the same term in rain only (it
  draws only if the player turned the Motion blur row on there).
- **Capture and film camera** (`ASailboatPawn::UpdateCapture`, each frame): film mode's 0.5 becomes 0.5 x term. An
  explicit `-SailingMotionBlur=<a>` still wins on that camera: it is a measuring switch, and whoever passes it gets
  exactly that blur, bars and all. Film takes in rain should pass no `-SailingMotionBlur=` (or `=0`).
- The term follows the same rain value and test that show the rain layers and the drop box (`UpdateRain`: the rain at
  the camera over 0.01, with layers or drops drawn), reaching 0 at rain 0.05 (the Light rain card, 1.5 mm/h, is about
  0.17), and moves at most 1 per second both ways, so the blur never pops. A new environment (a load, the cast-off
  reload) starts at its target.
- The player's Motion blur row keeps working: Off sets `r.MotionBlurQuality 0` (no blur in any weather); On means "on,
  except in rain". `MotionBlurMax` is untouched. From the Dec 22 release the row is Off by default and has no Auto
  (`docs/motion-blur-default/`), so the rain term only matters for a player who turns it On, for benches and for film mode.
- No material change.

Switches:

- `-SailingClassicRainBlur`: the old behaviour, blur in rain too (for main-beside-head comparisons in one build).
- `-SailingDebugRain`: once a sim second, besides the rain line, `Rain blur: t <s> s, term <t>, view amount <a> (...)`.
- The capture's `.camera.json` gains `motion_blur_applied` (the amount after the term) beside `motion_blur`.

Given up: the game's light motion blur (0.25, at most 2 percent of the width) is absent while it rains; the streaks
already carry the sense of motion.

### Post-launch test

`-SailingRainKeepBlur` draws streaks and any active near drops after motion blur.
It respects the player's blur setting. If a required material is missing or uses an earlier pass,
both layers keep the normal rendering path and rain still suppresses blur.
`-SailingRainLate` remains the streak-only comparison.
Regenerate `build_rain_late` and `build_rain_drops_late` before testing. Compare film and chase views
with blur on and off, including near drops, depth of field, bloom and bright water behind the rain.

## Tests

`SailingSim.Visual.RainBlur`: the target (1 dry, 0 in rain and on the Light and Steady rain cards), the ease (half in
half a second, gone in one, no overshoot on a hitch), the view and film amounts, the player's Off winning, an explicit
`-SailingMotionBlur` winning on the capture camera, and the classic switch restoring the blur.

## Results (head f2dcfb2d7 on main 69b4042b4, Dec 11 2026)

Passed by the storm research thread (look, bars and cost), Dec 11 11:35 UTC.

Bars, gate storm view (lake thunderstorm, weather time 200), demo tacking, lightning off, no blur overrides, 60 stills
1 s apart from 12 to 71 s, block detector plus eye:

| Machine | Tier | main | head |
|---|---|---|---|
| Mac | Ultra, run 1 / run 2 | 4 / 5 of 60 | 0 / 0 of 60 |
| Mac | Medium, run 1 / run 2 | 2 (+1 borderline) / 2 of 60 | 0 / 0 of 60 |
| PC 1080p | Ultra, run 1 / run 2 | 1 / 2 of 60 | 0 / 0 of 60 |

Totals: Mac main 13 of 240, head 0 of 240; PC main 3 of 120, head 0 of 120. Film take (PC, hero-b60 args, `-SailingFilm`,
Chase, 4K, 600 frames, no `-SailingMotionBlur=`): 0 bar frames against 42 on main; its `.camera.json` reads
`motion_blur` 0.50, `motion_blur_applied` 0.00.

The term (`-SailingDebugRain`, Mac High): fair weather term 1.00, amount 0.250 (as main); lake thunderstorm, Light rain and
Steady rain 0 every second; rain arriving: 1.00 to 5 s, 0.84 at 6 s, 0 from 7 s. The term drops when rain reaches the camera
(weather time about 177 in the thunderstorm, not the timeline's 210): that is when the streaks appear. **The rain-stopping
direction was not run on a machine**; it is covered by `SailingSim.Visual.RainBlur` (the term rises back toward 1 at 1 per
second: half back after half a second), and the change can only lower the blur, never raise it past the look's amount or
undo the player's Motion blur Off.

Still pairs (Mac High, 12 s, main beside head): fair weather and storm differ only by run-to-run motion (clouds, birds,
the boat: mean abs diff 4.88 and 4.86 of 255); the blur is the same on both in fair weather. In 4K film close-ups the bow
spray specks read as small dashes, as they do on main.

Cost (Mac, gate storm view, High at 100% screen percentage, same session, five alternating 20 s rounds; not the gate's
own storm number): main 56.90 fps, p99 21.20 ms, GPU 16.67 ms; head 57.14 fps, p99 21.02 ms, GPU 16.57 ms: noise.

Tests: RainBlur 1/1, Visual 194/194, Smoke 41/41 (Mac); MSVC 0 project warnings, same tests 0 failed (PC). Pages: Mac
https://claude.ai/artifact/T3kPv8bympnTdhX6DziiB2, PC https://claude.ai/artifact/AHTGVL4VoxcXAE7QbVk8XT.

## The look change, plainly

The game's light motion blur is absent while rain is falling, in play and in film mode, unless `-SailingMotionBlur=<a>` is
given for the capture camera.

## Checks (as asked)


1. Bars, main beside head (Mac): gate storm view, demo on, lightning off, stills every 1 s from 12 s to 72 s, Ultra and
   Medium, two runs each. Target: none on head.
2. The term: `-SailingDebugRain` shows 0.25 in fair weather, 0 in the lake thunderstorm, Light rain and Steady rain; a run
   where rain starts and stops moves smoothly both ways.
3. Nothing else changes: a fair-weather still pair identical; a storm pair differs only in the bars.
4. Cost: one same-session pair on the gate's storm view, High, warm-up and 5 alternating rounds.
5. Tests: RainBlur, Visual, Smoke.
6. PC: MSVC clean; check 1 on Ultra (two runs each, main and head); one film-mode take (`-SailingFilm`, no
   `-SailingMotionBlur=`) in the storm, checked for bars.
