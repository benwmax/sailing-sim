# J/22 tack prototype

Use `-SailingTackPrototype` on the player's three-person hero J/22. This is an opt-in visual study of an upwind tack, with fixed seating stations. It leaves the physics, controls and default animation unchanged. The helm wears blue, the trimmer yellow and the bow crew red.

## Reviewing the maneuver

Watch the stern view for the transfer behind the back, the cabin angle for the yellow vest gathering the new tail, and the beam view for the timing of all three sailors. The old demo sometimes crosses the cockpit, returns and crosses again in one turn. The new version prepares as the boat heads up, pauses short of the crossing until the wind changes sides and completes the exchange once. The helm leads. The trimmer stays on the loaded side a little longer and pulls in two stages.

[The action](../../Source/SailingSim/Private/J22Tack.cpp) is hand-authored with curves and inverse kinematics. The same boat-space targets drive the grips and drawn lines. It uses the J/22's cam leads, two jib tails and a rigid 90 cm extension. The main tail returns to the block for the handoff. The body still reacts to waves. The prototype bypasses idle clips and uses no recorded motion.

## Repeat the comparison on Mac

Build with `bash scripts/build.sh`. Run each camera twice, adding `-SailingTackPrototype` for the second take. Move the frames out of Saved/Bench/Tack between takes. Use an empty directory for each take. The screenshot sequence covers simulation seconds 8 through 19 at 30 Hz. At the inclusive endpoints there can be 331 frames. Use the first 330 for playback.

```sh
mkdir -p Saved/Bench/Tack
RESX=1280 RESY=720 bash scripts/run-game.sh 18 -nocrashreports -UseFixedTimeStep -FPS=30 \
  -SailingTackMovie -SailingNoCrewClips -SailingNoHud -SailingQuality=High -SailingWind=12 \
  -SailingCamTarget=-2.0,0,0.97 -SailingCamDist=1.93 -SailingCamYaw=14 -SailingCamPitch=-25
```

| Camera | Target in m | Distance in m | Yaw | Pitch |
|---|---|---:|---:|---:|
| Beam | -1.55,0,1.04 | 2.64 | -81 | -16 |
| Stern | -2.0,0,0.97 | 1.93 | 14 | -25 |
| Cabin | -1.54,0,0.92 | 1.76 | 139 | -19 |

The launch flag `-nocrashreports` avoids invoking the Mac crash client on the renderer's startup precision warning. The warning is still in the game log. This does not fix the renderer or change global settings.

## Limits

The pose keys describe one crew's technique. The trimmer starts with the lazy line already in reach. Timing after commitment is authored. Jib effort and working-tail sag follow a filtered estimate of the aerodynamic load. Line length, cleat engagement and load do not feed back into the sail model. There is no collision solver for clothing, ropes or crew. Visually inspect the crossed limbs, shoe contact, grip changes and boom clearance in particular. This mode is for the demo tack. It does not cover gybing, capsizes, rapid reversals or arbitrary crew positions.

Run `bash scripts/test.sh SailingSim.Visual.Crew` after the editor build. CrewJ22Work drives both directions at 30/60/120 Hz and checks the hand targets on installed MetaHuman bodies at 30 Hz. It estimates palm position from wrist and middle knuckle. The test uses representative fixed fittings and a stationary pivot to isolate the pose. It cannot guarantee live grip accuracy in waves.

## First review

All 17 tests matching SailingSim.Visual.Crew passed on the Mac. For closed hands (curl at least 0.8) in the controlled pose test, the estimates in cm were

| Old windward side | Role | Mean | Largest |
|---|---|---:|---:|
| Port | Helm | 0.25 | 3.46 |
| Port | Trimmer | 0.28 | 6.48 |
| Starboard | Helm | 0.37 | 5.77 |
| Starboard | Trimmer | 0.09 | 2.91 |

The largest miss happens during the trimmer's first gather. Contact accuracy alone missed a bad knee bend in an intermediate render. The test now checks knee direction during planted steps too. An important follow-up is to fit the hand curves to reach under changing heel and shorten the extremes of the gathers. The current grip test limits (1.5 cm mean, 8 cm peak) catch regressions in the prototype. They are looser than a production close-up would need.

## Second pass

The trimmer now uses the magnitude of the vector sum of the jib strip forces. The normalized response is F / (F + 85 N) with a 170 ms time constant when loading and 86 ms when unloading. Those are animation tuning values, not a measured sheet load or a hardware model. Each hand takes strain only during its own pull. The hips start moving ahead of the finishing stroke, followed by torso rotation and a tighter grip. The sheet still follows geometric targets and the strokes run on the tack clock. The cleat, friction and length of rope passing through the hands are not simulated.

The prototype uses smaller wrist bend limits (33 degrees flexion and 19 degrees deviation), relaxes alignment while a hand is open and closes the outer fingers ahead of the index finger. It corrects residual palm offset with short arm adjustments. The foot targets interpolate between the two landing surfaces with an 8.2 cm swing arc. The shoe rolls from toe-off to heel strike independently of the calf.

For the second comparison use the previous prototype as the left image. The detail reel crops each view and plays simulation seconds 11.8–17.4 at half speed. The full comparison plays 8–19 s at normal speed.

All 17 crew tests passed on the final second-pass build. In CrewJ22Work the synthetic load rises from zero to 0.7 during the finish. With this input, mean and worst closed-palm errors in cm were

| Old windward side | Role | Mean | Largest |
|---|---|---:|---:|
| Port | Helm | 1.39 | 4.74 |
| Port | Trimmer | 0.11 | 2.58 |
| Starboard | Helm | 1.44 | 5.91 |
| Starboard | Trimmer | 0.11 | 2.32 |

The straighter wrist pose comes with a cost in helm grip accuracy. The trimmer improved on peak error in both directions. Grip accuracy here is sampled on closed hands only, and is not a direct measurement of the visible skin contacting the rope. The production goal of consistent sub-centimeter contact remains open.
