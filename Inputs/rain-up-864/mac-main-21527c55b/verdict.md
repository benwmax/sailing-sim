# Which way the rain falls on main 21527c55b (#864 merged)

**Verdict: down, head first.** Established from the code and the engine mesh. The frames alone don't settle it.

## Why (three facts)

1. **M_Rain moves its streaks toward V = 0.** `RAIN_CODE` (make_materials.py) draws a streak where
   `y = frac(uv.y * Stretch + T * Speed * k + c)` is between 0 and 0.09.
   - A streak's shape sits at fixed `y`. As `T` grows, `uv.y` falls for the same `y`, so every streak travels toward V = 0.
   - At a fixed point `y` rises: the sharp onset (0 to 0.015) arrives first and the fade (0.015 to 0.09) trails, so the head
     leads.
2. **The engine cylinder has V = 0 at its top.** `/Engine/BasicShapes/Cylinder`'s side vertices, read in the editor
   (`engine-cylinder-uvs.txt`; the caps share the rim rows):

   | z | V |
   |---|---|
   | +50 | 0.0 |
   | +30 | 0.2 |
   | +10 | 0.4 |
   | -10 | 0.6 |
   | -30 | 0.8 |
   | -50 | 1.0 |

   So before #864, with only the wind lean (near identity), the streaks went up: the bug.
3. **#864 turns the sheet over before the lean.** `ASailingEnvironment::UpdateRain` uses `Lean * FQuat(X, pi)`. The half
   turn about X puts V = 0 at the bottom, so the streaks now travel down, head below and tail above. The lean then tilts
   them with the wind, as before.

## The frames

Two one-second recordings on the packaged main game, every frame at a fixed 60 fps step:
- `-SailingWeather=Thunderstorm -SailingHour=16`, held TWA 90, 12 kn.
- `-SailingWeatherTime=120` and `200`.
- The gifs are the bench recorder's (every other frame).

What they show:
- The near streaks are faint against the grey sky, and the lens drops and the boat dominate the picture.
- Cross-correlating the frames' moving parts gave shifts of a few pixels either way: the camera and the clouds, not the
  streaks, which should move tens of pixels a frame.
- A viewer watching the gif at full size is the human check; the code says down.
