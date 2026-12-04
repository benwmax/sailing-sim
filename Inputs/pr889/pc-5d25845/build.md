# #889 vessel water (bow crash kit, power vessels riding waves) at 5d25845f + main on the PC (Dec 4 2026, 12:53-13:22 local)

**Source:** branch `claude/project-thread-gporak` tip 5d25845f (the speed wall of spray), merged locally with origin/main b64ba97bd as 4a18a20e. Not pushed. This was its first compile.

| Step | Result |
|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors**; no C4251/shadowing/link lines |
| `SailingSim.Visual` | 145: 141 clean, 4 with warnings, **0 failed** |

**The new tests, all passing:**
- **`BowCrash.Drop`:** J/22 dropped bow first at 1.5 m/s: 8 port and 8 starboard entries, 8 stations, strongest 0.58, pulse 1.00.
- **`BowCrash.Chop`:** J/22 in a 1 m head sea for a minute: 972 contacts (378 slams, 594 slaps), at most 8 a frame, 96 drops a frame before the cap, push 0.21 m/s.
- **`BowCrash.BothHulls`:** types 5 and 7, dropped bow first: 16 entries on each hull.
- **`BowCrash.QuietFlat`:** passes.
- **`VesselRide`:** a powerboat in a 1 m chop: bow/stern gap mean 0.17 m, worst 0.50 m, pitch up to 13.2 deg. The ship: pitch up to 0.23 deg, roll 1.89 deg.

## Stills: Ultra 1920x1080, Gulf launch 2, 20 kn, `-SailingSwell=1.5`, TWA 45 held, J/22, demo

These use the bench screenshot with `-SailingNoHud`, and the chase camera placed by `-SailingCamYaw`/`-SailingCamPitch`/`-SailingCamDist`. Each pair is #889 (top) and `-SailingClassicBowCrash` (bottom).

**The bow views missed the bow, my error.** I took yaw 180 to be ahead of her; the frames show it is astern. So:
- **`pair-j22-bow140-4m`:** at 4 m the camera sits inside the sails. The frame is mostly sailcloth, with a little sea on the right; no bow is visible.
- **`pair-j22-bow220-4m`:** a view from over the starboard quarter looking aft along the wake.
  - #889 shows a broader, brighter band of white water spreading from the quarter into the wake than classic does.
  - The bow isn't in the frame.
- **`pair-j22-above`** (pitch -60, 15 m, from astern):
  - Her wake behind the transom is a wider, brighter white streak in #889.
  - At the bow (lower left of the hull) neither take shows a crash or spray sheet at this moment.

**A re-shoot with the camera ahead** (yaw near 0 ± 40, 6-8 m) would show the bow crash itself. Say the word and I'll queue it. The Hobie and speed stills were dropped in the trimmed schedule.

## Re-shoot with the camera ahead (Dec 4, 13:40-13:45 local)

The setup is the same, re-shot on the same package with `-SailingCamPitch=-6 -SailingCamDist=7` at yaw 0, 40 and 320 (`pair-j22-ahead-yaw*.webp`; #889 top, classic bottom).

**These still don't look at the bow.** Yaw 0 is from astern and above the cockpit, looking forward along her. Yaw 40 and 320 are from her quarters. So the chase camera's yaw turns about a point behind her: no setting of it puts the camera ahead of the stem.
- **yaw 0:** the cockpit and crew from behind, the bow out of frame. The two takes look the same.
- **yaw 40:** from the port quarter. A little white water at the bow (lower left of the hull) in both takes, a touch more in #889.
- **yaw 320:** from the starboard quarter. A small splash at the stem (right edge) in both, about the same.

**A bow view needs a camera placed ahead of her:** `-SailingPhoto=<s> -SailingPhotoCam="<fwd m>,<right m>,<up m>,<yaw>,<pitch>"` (photo mode, e.g. `"8,-3,1.5,180,-5"`), or `-SailingCamWorld` with capture. I can do that if wanted.

## Bow views at last (Dec 4 14:41-14:46 local)

**Setup:** Chase capture with `-SailingCaptureBearing=-30`, a bearing off her bow; with TWA positive the lee side is port, so negative. That finally puts the camera ahead of her on the lee bow.
- Capture mode has no distance or height control, so it isn't exactly the brief's 8 m out and 2 m up.
- The telemetry gives speed and heel. Each pair is #889 on top and `-SailingClassicBowCrash` below, labelled with speed and heel at the frame (the bench's end, 12 s).

| View | Args | STW kn (#889 / classic) | heel deg (#889 / classic) |
|---|---|---|---|
| `bow-speedwall.webp` | 20 kn, TWA 110 | 8.99 / 8.73 | -0.9 / -1.3 |
| `bow-slam.webp` | 12 kn, 1.5 m swell, TWA 45 | 3.21 / 3.18 | 2.3 / 2.2 |
| `bow-heel.webp` | 16 kn, TWA 50 | 5.14 / 5.16 | 11.5 / 11.7 |

- **Speed wall at 9 kn:** a thin sheet of streaked spray runs back from her forefoot along the lee bow in #889. Classic shows a little less. The difference is small at this size.
- **The slam and heel views missed their targets.** In 12 s she hadn't reached the briefed 6 kn or 15 deg: 3.2 kn and about 2 deg in the slam run, 11.5 deg in the heel run.
  - The slam view shows no bow spray in either take.
- **The 10 s slam recording** (`bow-slam-clip.webp`, `bow-slam-clip-classic.webp`: every 5th frame of 100, 0.1 s apart under a fixed step, each labelled with time, STW and heel):
  - She goes 2.5-4.8 kn with 2-6 deg of heel, still accelerating from the start.
  - No slam spray shows in any frame of either run.
  - Catching a slam needs a longer warm-up (30-60 s, so she is up to 6 kn in the swell) or a stronger wind.

## slam2 and heel2: a 45 s warm-up (Dec 4 14:58-15:07 local)

Chase capture at `-SailingCaptureBearing=-30`, `-SailingBenchWarmup=45`; the still is the bench shot at about 49 s. Each pair is #889 on top and classic below, labelled with speed and heel.

| Pair | Args | STW kn (#889 / classic) | heel deg (#889 / classic) |
|---|---|---|---|
| `slam2.webp` | Gulf, 1.5 m swell, 16 kn, TWA 45 | 5.40 / 5.40 | 12.1 / 11.7 |
| `heel2.webp` | 16 kn, TWA 50 | 5.77 / 5.76 | 9.3 / 9.2 (under 13, so rerun at 20 kn) |
| `heel2-20kn.webp` | 20 kn, TWA 50 | 6.77 / 6.77 | 12.6 / 12.4 |

**The 10 s slam clips** (`slam2-clip.webp` and `slam2-clip-classic.webp`):
- Every 5th frame of 100, 0.1 s apart under a fixed step, from 45 s on; each labelled with time, STW and heel.
- She is up to speed: 4.8-6.3 kn, heel 10-17 deg.
- **Both runs throw white water off the stem as she meets the swell**, at the same moments (about 46.5, 47, 49.5, 51 and 52.5 s), because the runs are deterministic.
- At this tile size the #889 and classic bursts look about the same. A full-size crop of one burst would be needed to judge the new kit's shape.
- Heel never reached 13 at 16 kn; at 20 kn it is 12.6.

## wall3 and slam3 (Dec 4 15:07-15:12 local)

**`wall3.webp`:** Gulf, 20 kn, TWA 100 held, 45 s warm-up, Chase capture at bearing -90.
- **She did not pass 10 kn:** 7.05 kn (#889) and 7.07 kn (classic), heel 7.2.
- **The camera came out on her windward side, not the lee:** the deck and cockpit face the camera.
  - So in Chase capture a negative bearing is to windward here, with TWA positive.
  - That means the earlier "lee bow" shots at -30 were probably from the weather bow too. +90 and +30 would be the lee side.
- Capture mode takes no pitch or distance, so the framing is the preset's.
- A little white water shows along her waterline forward in both takes; no clear wall of spray at 7 kn.

**The slam3 clips** (`slam3-clip.webp`, `slam3-clip-classic.webp`): lake, 20 kn, TWA 45, 45 s warm-up, bearing -30.
- She sails at 5.1-6.1 kn.
- Lake chop gives smaller bow bursts than the Gulf swell, about the same in both takes.
