# Rain drawn after motion blur (late route)

Dec 18 release, brief `extra-rain-after-motion-blur.md` (storm research thread, Bean's "Put all four in", Dec 11 2026).
Follows `docs/rain-blur/` (#933).

## Why

Since #933 the motion blur is switched off while rain falls, because the blur smeared the translucent rain streaks
(which write no velocity) by the velocity of the water behind them into blocky, dithered bars. That works, but the whole
picture loses its blur in rain. The late route keeps the blur on the world and draws the rain after it, so a streak can't
be smeared.

## What

- The rain layers (`M_RainLate`) and the near drops (`M_RainDropsLate`) are drawn in the engine's after-motion-blur
  translucency pass (`MTP_AfterMotionBlur`). `make_materials.py` builds both from the same code as `M_Rain` and
  `M_RainDrops` (`build_rain(late=True)`, `build_rain_drops(late=True)`).
- That pass draws **without a depth test** (UE 5.8 `TranslucentRendering.cpp`), so a late streak would draw over the
  sail, the mast and the cabin's inside. Both late materials fade each streak out where the scene is nearer than it:
  `saturate((SceneDepth - PixelDepth) / LateFade)`, `LateFade` 75 cm (`RainBlur.h LateFadeCm`), soft so the depth
  picture's jitter shows no edge.
- `RainBlur.h`: the route is live only when every streak the tier draws is late (`LateRouteLive`: the layers took
  `M_RainLate` and the drop box took `M_RainDropsLate` or draws no drops). Live, the rain term stays 1: the view keeps
  its 0.25 and the film camera its 0.5 in rain. A half-late rain keeps #933's rule (one normal-pass streak is enough to
  draw a bar).
- The far curtains and the rain wall are unchanged (they showed no bars).

## Switches

- On by default (`SailingRainBlur::LateByDefault`, Dec 12 2026, after the PC's W942 to W942I checks; a late cut is that one
  line back to false).
- `-SailingRainLate`: the late route (layers and drops).
- `-SailingRainEarly`: #933's rule whatever the default (streaks in the normal pass, blur off in rain).
- `-SailingRainLateFade=<cm>`: the depth fade, for tuning without a rebuild.
- `-SailingRainLateGain="g0,g1,g2,g3"`: each layer's strength in the late route, near to far (1 = today's). For the look
  ladder: drawn late, the fine far streaks the temporal upscaler used to erase survive (step A: about five times the
  streaks on matched crops, the big ones unchanged).
- `-SailingRainLateMinPx=<px>`: each layer streak's least width in the late route (RainV2's 1.5 px was there to stop far
  streaks flickering under TAA, which this pass does not have). The "Rain late:" log line gives the values in use.
- `-SailingRainLateDropGain=<g>`: the near drop box's strength in the late route (0 to 2; the layer gains do not reach
  the drops).
- `-SailingDebugRain`: the "Rain blur:" line names the route (`late`, `late asked, not live`, `normal`); the BeginPlay
  "Rain:" line says the same.
- `-SailingClassicRainBlur`: the blur in rain with the streaks in the normal pass (the bars, for pairs).

## Per-tier look (`RainBlur.h LateLookFor`)

Drawn late, the thin far streaks and the near drops that the normal pass's temporal AA used to fade read heavier: about
1.5 to 2 times the rain's ink on Medium and High in the chase (PC W942G/H). Ultra (TSR at native) matched at full. So the
TAA tiers draw their far layers and near drops lighter, picked by the storm thread on the PC (W942I, 0.85 to 1.2 of the
normal pass's ink in the chase and at the helm, bars 0):

| Tier | Layer gains, near to far | Near drop gain |
|---|---|---|
| Low, Medium | 1, 0.2 | 0.2 |
| High | 1, 0.3, 0.3 | 0.15 |
| Ultra | 1, 1, 1, 1 | 1 |

Known differences on High as shipped (storm thread and PC, W942J, against the normal pass): up to about 1.2 of its rain
in the chase view (over the boat about 1.4), and about 0.55 in front of the sail at the helm, where only the near drops
show (the soft 75 cm fade against the normal pass's hard depth test, unchecked).
`-SailingRainLateGain` and `-SailingRainLateDropGain` replace a tier's values.

## Step A (main 0b60239, no build, PC Ultra 1080p, storm thread's interim)

- `-SailingClassicRainBlur` alone: bars, as on main before #933.
- With `-SailingRainLate` (layers only were late then): the layers crisp with the blur on, but 4 of 120 stills showed
  short wide slabs near the camera: most likely the near drops (still in the normal pass), being checked with
  `-SailingNoRainDrops`. This build moves the drops too.

Step A page (PC, storm thread's verdict Dec 11 18:02 UTC): the slabs are the near drops under the kept blur; late layers
with the blur off, or with the drops hidden, are clean. Drawn late, the rain carries about five times the streaks (all
fine short far ones): hence the gain and min-width switches above.

## Checks (owed)

Bars (#933's Mac bench and the PC's Ultra bench, film take at 0.5), hiding (helm with sail/mast/boom, cabin inside,
chase; a tack at the helm), streak look against main (rain core, day, dusk, flash), real-speed motion (helm and chase,
Medium and High), order (spray, curtains, lens drops, capsized, underwater), cost (gate storm view, same-session pairs,
at most +0.1 ms; fair weather zero), Metal cook log for both late materials, `SailingSim.Visual.RainBlur`, `RainV2`.
Any bar, rain over the sail or the cabin's inside that the fade can't remove, or shimmer ends the item; #933 stays.
