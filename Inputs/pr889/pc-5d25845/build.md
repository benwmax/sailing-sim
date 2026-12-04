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
