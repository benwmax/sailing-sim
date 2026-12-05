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

| Id | Args added | Tests |
|---|---|---|
| base | (none) | the tier as it ships |
| tsr | `-SailingAA=4` | TSR instead of TAA |
| slw1 | `-SailingCVars="r.Water.SingleLayer.Reflection.DownsampleFactor=1"` | full-resolution water reflections |
| cr48 | `-SailingCVars="r.VolumetricCloud.ReflectionRaySampleMaxCount=48"` | more reflected cloud samples |
| nolr | `-SailingCVars="r.Lumen.Reflections.Allow=0"` | no traced reflections at all: the stand-in for item 5 (far reflections faded to the sky's) |
| nofc | `-SailingNoFarCaps` | far cap sprites off (High) |
| all | `-SailingAA=4 -SailingCVars="r.Water.SingleLayer.Reflection.DownsampleFactor=1;r.VolumetricCloud.ReflectionRaySampleMaxCount=48"` | the three settings together |

`nolr` is not a candidate to ship (near reflections of the boat and shore would go): if it is clearly the calmest far
sea, item 5 is worth building, since it does the same only past a few hundred metres.

## Views (capture mode: fixed exposure, no governor, comparable)

Common: `-SailingCapture=Drone -SailingHour=15 -SailingWindFrom=180 -SailingBenchWarmup=4 -SailingScreenPct=100` (High)
or `-SailingScreenPct=67` (Medium), and `-SailingQuality=High|Medium`.

| View | Args |
|---|---|
| g35x | `-SailingWorld=Gulf -SailingWind=35 -SailingCamWorld=0,0,80,90,-7` (Bean's case: high, across the wind, a blow) |
| g28u | `-SailingWorld=Gulf -SailingWind=28 -SailingCamWorld=0,0,80,180,-7` |
| l28x | `-SailingWind=28 -SailingCamWorld=0,0,30,90,-7` (the lake) |
| g20h | `-SailingWorld=Gulf -SailingWind=20 -SailingCapture=HelmEye` (the player's eye; nothing should change near the boat) |

For each view: one still and a 3 s clip (30 fps fixed step, the same recording mode as #888's `clip-gulf-35kn-80m-across`),
since the grain is mostly frame-to-frame crawl that a still can't show.

Matrix: High, all 4 views x all 7 variants (28 runs); Medium, g35x x base, tsr, slw1, cr48 (4 runs).

Cost: the gate's storm view on High and Medium with base, tsr, slw1, cr48 and all (`ONLY=storm BENCH_EXTRA="<args>"
scripts/bench-visual.sh`), GPU slices from bench.json (water, post, clouds_fog). The budget: High's storm view keeps 45 fps
(it sits at about 47).

Governor: one 60 s normal (not capture) run of g35x on High with `-SailingBench=60`, and the log's
`Resolution governor:` lines, to see whether play drops to 82% where the grain shows.

## Judging

The cloud measures the far band of every still and clip with `grain_measure.py` (project files,
water/grain-tests/): spatial grain = high-pass energy (frame minus a 2 px blur) between the horizon and 25% of the
image below it; crawl = each pixel's frame-to-frame change after its 5-frame mean, over the same band. Lower is calmer,
but a blur that hides real wave detail also scores low, so every winner is also looked at side by side, and against
the reference look in project files water/visuals-dec4/reference-targets.md.

A setting ships on a tier only if it cuts the far band's crawl by a clear margin (about 20% or more) and keeps the
storm view over its floor. Winners go in `QualityCVars` with a comment citing this page; `-SailingClassicGrainTier`
would not be needed (the A/B above is the record).
