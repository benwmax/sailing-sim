# What draws the Hobie stern foam planes on the PC (Nov 30 2026)

Main **fd58ea5f** (package `Windows-main-fd58ea5f`, worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at fd58ea5f for the
uncooked runs), plus main **b0256925** (#861 merged) at the end. Stern-ab camera (`-SailingPhoto=12
"-SailingPhotoCam=-5.6,0,1.5,0,-22"`, lake launch 1, Hobie, 10 kn TWA 90 held, 14:00), crew off, 3840x2160 Ultra at
100% (1:1), D3D12, 15 s bench. Crops are 2600x1160 at 700,1000 of the 4K frame. Bean's Saved was 7B5CA7BE after
every run (`status.txt`, `args.txt`).

## Verdict

- **Not cooked-only.** Uncooked `UnrealEditor.exe -game` from the worktree, same args, draws the same straight-edged foam
  planes (`compare-cooked-top-uncooked-below.webp`: cooked on top, two uncooked runs below; `uncooked/`). They were
  already in High 4K and High 1080p before (`../pc-e62c54c0/`). So on this PC it's **D3D12 (or this GPU) against the
  Mac's Metal**, not the cook, the tier or the resolution.
- **Only `-SailingClassicWater` removes them** (V4 water off). No other single switch does:

| switch | planes | note |
|---|---|---|
| default | there | |
| ClassicWater | **gone** | V4 water off: smooth old water, no wake foam |
| ClassicFoam | there | the cells/lace become soft blotches; planes and bright bands stay |
| NoFoamGrid | there | so they aren't the W4 foam grid's trail (`persist`) alone |
| NoHullClip | there | the trails start lower and are shaped differently near the transoms; planes still in the starboard trail |
| ClassicHullClip | there | |
| NoBowWave | there | |
| NoFarCaps | there | |
| DebugFoam | (caps only) | the cap mask shows two small cap patches and nothing along the trails, so the planes are trail/wake foam, not caps |
| NoBoatDetail | there | |
| HideBoat | there | no hull in frame; the water draws them |
| NoDrips | there | |

(`sheet-12-switches.webp`, rows left to right in that order; each one 1:1 in `cooked/`.)

- **Still on main b0256925** (#861 merged; `cooked/cooked-b0256925-default-crop.webp`). With the trail's lace evened out
  by #861, the planes are easier to see: flat, hard-edged quads and wedges, a few metres across, in both trails.

## Read-only look at M_WaterV4 (make_materials.py at fd58ea5f and b0256925) for D3D-vs-Metal suspects

I didn't diff the cooked shader bytecode against the editor's: the uncooked run shows the planes too, so the cook isn't
it, and the material graph is the same for both. What the source shows on the suspects the sim thread named:

- **Derivatives / quads:** the foam pattern (`FX_HEX`/`FX_TAP`) samples `FoamTex` with **explicit gradients**
  (`Texture2DSampleGrad`, from `fdx = ddx(p.xy)`, `fdy = ddy(p.xy)` taken *outside* the `[branch]` that runs
  `FOAM_PAT()`). So quad divergence inside the branch can't corrupt its mips. Other `ddx/ddy/fwidth` uses are on
  boat, sail and rope materials or outside the foam branches. Low suspicion.
- **Mip bias / samplers:** `FoamTex` is a `LINEAR_COLOR` sampler with gradients given. `DetailA` uses
  `Texture2DSample` in the shade and `SampleLevel(…, 0)` in the vertex path. The wake, foam and shore grids use
  `SampleLevel(…, 0)`. A view mip bias (TSR) wouldn't explain High/TAA showing them too. Low suspicion.
- **Half floats:** `WakeGrid` is `PF_FloatRGBA` (half) on both platforms; `FoamGrid` and `ShoreMap` are `PF_R32_FLOAT`;
  `HullClipMap` is `PF_A32B32G32R32F`; detail maps are half with trilinear. The formats are the same on Windows and
  Mac, and D3D12 filters all of them. Material `half` is usually full float on D3D, so precision would be *worse* on
  Metal, not on the PC. Low suspicion.
- **Most likely, worth one test: the foam pattern's hash.** `FX_H2` is `frac(sin(dot(fmod(c, 289), (127.1, 311.7)…)) *
  43758.5453)`. Its `sin` arguments run up to about 1e5 radians. NVIDIA's hardware `sin` (D3D) loses accuracy on
  arguments that large, where Apple's Metal `sin` stays accurate. The hash sets each hex-tiling vertex's random
  offset and its 6 s phase (`FX_TAP`). The tiling is a triangle grid of about 0.9 m cells (fine taps, 3.2 m tile) and
  about 3.7 m cells (coarse streak channel, 12.8 m tile). A poor hash gives neighbouring vertices correlated offsets
  and phases, so the three-tap blend steps at triangle edges: **straight-edged facets a few metres across**, the size
  the PC shows. ClassicFoam keeps them because `trailOld` still reads the hex-tiled streak channel (`foamStreak`) at
  FoamLife 0. NoFoamGrid keeps them because the wake foam goes through the same pattern.
  - Suggested test (a material change, so not run here): swap `FX_H2` for an integer hash (e.g. pcg2d on `asuint` of
    the cell) and reshoot this still on the PC. Or, as a cheaper split, set the coarse streak channel to its mean
    everywhere (the Mac's round-3 knob) and see whether the planes go.

## Files

`cooked/cooked-<switch>-crop.webp` (12 + b0256925), `uncooked/uncooked-{default,default2,classicwater}-crop.webp`,
`sheet-12-switches.webp`, `compare-cooked-top-uncooked-below.webp`, `compare-default-nohullclip-nofoamgrid.webp`.
