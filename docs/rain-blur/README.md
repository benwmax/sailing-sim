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
  except in rain". `MotionBlurMax` is untouched.
- No material change.

Switches:

- `-SailingClassicRainBlur`: the old behaviour, blur in rain too (for main-beside-head comparisons in one build).
- `-SailingDebugRain`: once a sim second, besides the rain line, `Rain blur: t <s> s, term <t>, view amount <a> (...)`.
- The capture's `.camera.json` gains `motion_blur_applied` (the amount after the term) beside `motion_blur`.

Given up: the game's light motion blur (0.25, at most 2 percent of the width) is absent while it rains; the streaks
already carry the sense of motion.

The proper fix (Jan 15): draw the rain after motion blur, so the world keeps its blur and the streaks stay sharp. That
is a change to the rain materials (`-SailingRainLate`'s `M_RainLate` is a start), with Bean's label, a Mac rebuild and
checks of depth of field and bloom on the rain.

## Tests

`SailingSim.Visual.RainBlur`: the target (1 dry, 0 in rain and on the Light and Steady rain cards), the ease (half in
half a second, gone in one, no overshoot on a hitch), the view and film amounts, the player's Off winning, an explicit
`-SailingMotionBlur` winning on the capture camera, and the classic switch restoring the blur.

## Checks owed (results go below)

1. Bars, main beside head (Mac): gate storm view, demo on, lightning off, stills every 1 s from 12 s to 72 s, Ultra and
   Medium, two runs each. Target: none on head.
2. The term: `-SailingDebugRain` shows 0.25 in fair weather, 0 in the lake thunderstorm, Light rain and Steady rain; a run
   where rain starts and stops moves smoothly both ways.
3. Nothing else changes: a fair-weather still pair identical; a storm pair differs only in the bars.
4. Cost: one same-session pair on the gate's storm view, High, warm-up and 5 alternating rounds.
5. Tests: RainBlur, Visual, Smoke.
6. PC: MSVC clean; check 1 on Ultra (two runs each, main and head); one film-mode take (`-SailingFilm`, no
   `-SailingMotionBlur=`) in the storm, checked for bars.
