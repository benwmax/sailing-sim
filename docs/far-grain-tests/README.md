# Distant water grain: tests and winners (Dec 2026)

Bean (Dec 4): the far sea looks grainy, worst from a high camera looking at the horizon in a blow. #888 fixed the
far whitecaps' repeating lattice (docs/far-grain/). The deep dive (Claude Doc "Water visuals: deep dive and improvement
plan", items 3-5) names the image pipeline as the other source: far water is almost all reflection, and

- Medium and High use TAA, not TSR (Ultra has TSR);
- Single Layer Water's reflections are traced at half resolution (`r.Water.SingleLayer.Reflection.DownsampleFactor 2`);
- reflected clouds get 16 (Medium) or 24 (High) samples (`r.VolumetricCloud.ReflectionRaySampleMaxCount`; Ultra 48);
- High's resolution governor drops to 82% in heavy views (TAA then upsamples), outside the capture mode.

This page is the A/B that decides which of those ship as tier settings (`QualityCVars`, `VisualPipeline.cpp`), and
whether item 5, fading the far reflections to the sky's stable reflection in M_WaterV4, is worth a material change.

## The switch

`-SailingCVars="<name>=<value>;<name>=<value>"` (measuring only) sets console variables after the tier's own, at the end
of `ASailingGameMode::ApplyQualitySettings`, and logs each one read back: `Measure cvar <name>: asked <v>, live <v>`
(a name that doesn't exist says so). Check the live value in the log of every run. Quote the whole value.
Existing switches used here: `-SailingAA=4` (TSR), `-SailingScreenPct=<n>`, `-SailingNoFarCaps` (the far cap sprites).
Test: `SailingSim.Visual.MeasureCVars`.

## Variants

One launch per variant (not `FAST=1` lists: a list restores cvars at code priority and leaves some pinned for the
next view). Values must have no spaces (`bench-mac.sh` splits `ARGS` on spaces).

| Id | Args added | Tests |
|---|---|---|
| base | (none) | the tier as it ships |
| tsr | `-SailingAA=4` | TSR instead of TAA |
| slw1 | `-SailingCVars="r.Water.SingleLayer.Reflection.DownsampleFactor=1"` | full-resolution water reflections |
| cr48 | `-SailingCVars="r.VolumetricCloud.ReflectionRaySampleMaxCount=48"` | more reflected cloud samples |
| nolr | `-SailingCVars="r.Lumen.Reflections.Allow=0"` | no Lumen reflections anywhere (SLW falls back to screen-space + captures): a rough hint only |
| fade | `-SailingFarReflFade=1,400,1500` | item 5 itself, the far reflection fade (needs #896's M_WaterV4; skip until it is in the build) |
| nofc | `-SailingNoFarCaps` | far cap sprites off (High) |
| all | `-SailingAA=4 -SailingCVars="r.Water.SingleLayer.Reflection.DownsampleFactor=1;r.VolumetricCloud.ReflectionRaySampleMaxCount=48"` | the three settings together |

Check every run's log for `Measure cvar <name>: asked <v>, live <v>`. The first slw1 run must say `live 1`, not
`no such console variable`; if it says that, stop and report (the cvar name would be wrong in the tier too).

## Views (capture mode: fixed exposure, no governor, comparable)

Packaged build of this branch, `scripts/bench-mac.sh` (PC: `bench-win.ps1` with the same game args).

| View | Args |
|---|---|
| g35x | `-SailingWorld=Gulf -SailingWind=35 -SailingCapture=Drone -SailingCamWorld=0,0,80,90,-7` (Bean's case: high, across the wind, a blow) |
| g28u | `-SailingWorld=Gulf -SailingWind=28 -SailingCapture=Drone -SailingCamWorld=0,0,80,180,-7` |
| l28x | `-SailingWind=28 -SailingCapture=Drone -SailingCamWorld=0,0,30,90,-7` (the lake) |
| g20h | `-SailingWorld=Gulf -SailingWind=20 -SailingCapture=HelmEye` (the player's eye; nothing should change near the boat) |

Common to all: `-SailingHour=15 -SailingWindFrom=180 -SailingQuality=High -SailingScreenPct=100` (Medium:
`-SailingQuality=Medium -SailingScreenPct=67`).

Still (example, g35x tsr High):

    SHOT=g35x-tsr-High ARGS="-SailingWorld=Gulf -SailingWind=35 -SailingCapture=Drone -SailingCamWorld=0,0,80,90,-7 -SailingHour=15 -SailingWindFrom=180 -SailingQuality=High -SailingScreenPct=100 -SailingBenchWarmup=4 -SailingAA=4" scripts/bench-mac.sh 2

Clip, 3 s at a 30 fps fixed step, same args plus the film clock (frames land in `Saved/Bench/rec/`; keep them as an mp4):

    SHOT=g35x-tsr-High-clip RECORD=3 RECORD_INTERVAL=0.0333333 ARGS="<same> -benchmark -fps=30" scripts/bench-mac.sh 6

Matrix: High, all 4 views x every variant (fade once #896 is in); Medium, g35x x base, tsr, slw1, cr48. PC: the
High matrix, plus Ultra base and tsr on g35x.

Cost: the gate's storm view on High and Medium for base, tsr, slw1, cr48 and all, `PIN_HIGH=1 ONLY=storm
BENCH_EXTRA="<args>" scripts/bench-visual.sh`, GPU slices from bench.json (water, post, clouds_fog). The budget: High's
storm view keeps 45 fps (it sits at about 47).

Governor: one 60 s run in normal play, not capture mode, so the governor is live: `ARGS="-SailingWorld=Gulf
-SailingWind=35 -SailingHour=15 -SailingWindFrom=180 -SailingQuality=High -SailingCamPitch=-10 -SailingCamDist=40"
scripts/bench-mac.sh 60` (no `-SailingCapture`, no `-SailingScreenPct`; the chase camera, so not g35x's framing),
then the log's `Resolution governor:` lines. That shows whether play drops to 82% in a blow.

## Judging

The cloud measures the far band of every still and clip with `grain_measure.py` (project files,
water/grain-tests/): spatial grain = high-pass energy (frame minus a 2 px blur) between the horizon and 25% of the
image below it; crawl = each pixel's frame-to-frame change after its 5-frame mean, over the same band. Lower is calmer,
but a blur that hides real wave detail also scores low, so every winner is also looked at side by side, and against
the reference look in project files water/visuals-dec4/reference-targets.md.

A setting ships on a tier only if it cuts the far band's crawl by a clear margin (about 20% or more) and keeps the
storm view over its floor. Winners go in `QualityCVars` with a comment citing this page; `-SailingClassicGrainTier`
would not be needed (the A/B above is the record).

## Results (Mac, Dec 5 2026, d66c6bc53 + #896 with its M_WaterV4 built locally)

Storm view fps (GPU ms), Medium / High: base 64.3 (15.37) / 46.6 (20.52); tsr 59.8 (16.54) / 41.1 (23.36); slw1 63.4
(15.59) / 46.6 (20.55); cr48 62.0 (15.93) / 45.6 (20.99); all 57.5 (17.22) / 40.4 (23.80). The governor at 35 kn on
High only went down to 94%.

Crawl (frame-to-frame change in the far band, relative to its mean; lower is calmer), High unless noted:

| Variant | g28u | g35x | g35x Medium | l28x |
|---|---|---|---|---|
| base | .0117 | .0032 | .0034 | .0245 |
| tsr | .0120 | .0030 | .0025 | .0222 |
| slw1 | **.0082** | .0030 | .0030 | .0232 |
| cr48 | .0115 | .0031 | .0034 | .0246 |
| fade (1, 400-1500 m) | .0089 | .0030 | | .0244 |
| nofc | .0113 | .0030 | | .0237 |
| nolr | .0046 | .0027 | | .0234 |
| all | .0080 | .0029 | | .0206 |

slw1 raises the stills' spatial grain (g28u 3.55 -> 4.36): that is sharper reflected detail, not noise, since its crawl
falls. g20h (helm eye) wasn't comparable by number (each launch framed differently); by eye only nolr changed near the
boat.

Decisions:
- **Full-resolution water reflections ship on Medium and High** (`QualityCVars`): the one clear win at nearly no cost.
- TSR: not on the Mac tiers (Medium falls under 60, High under 45 in the storm view; little calmer).
- 48 reflected cloud samples: no measurable gain.
- The far reflection fade (#896) calms g28u by 24% on its own but takes the far sun glitter; it ships in the material
  off by default, to be weighed on top of full-resolution reflections (not measured together yet).
