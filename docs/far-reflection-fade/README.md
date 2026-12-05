# Far reflection fade (deep dive item 5, Dec 2026)

Far out, at a grazing view, the water is almost all reflection. Single Layer Water traces it with Lumen at half
resolution, denoises it, and the reflected clouds get 16-24 samples. That noise crawls as grain on a far sea
(docs/far-grain-tests/). A common answer in games is to stop using the traced reflection a few hundred metres out and
show a stable sky reflection there.

M_WaterV4 (`FAR_REFL_CODE`, make_materials.py) does that by share. Past `FarRefl.x` m (all of it by `.y`), a share `.z`
of the traced reflection moves onto the emissive, as the sky light's captured cubemap (`SkyLightEnvMapSample`) along
the same mirror direction at the drawn roughness. Both sides use the engine's split-sum reflectance (EnvBRDFApprox,
F0 A + F90 B with F90 = saturate(50 F0), F0 = 0.08 x Specular), so what moves adds up to what was there (checked
offline over roughness 0.1-0.6 and grazing to steep views). The traced side's Specular is solved back from its (1 - share)
of that total. Lowering Specular alone would not work: at a grazing look the reflection is almost all the F90 term, which
stays 1 until F0 drops under 0.02. Foam keeps its own look (the share is 0 under foam). The mirror direction comes from
the shade's final facet, already lifted above the horizon (docs/far-water-speckle/).

`AWaterSurface::FarReflParams` sets the vector. The share is `kDefaultFarReflShare`, 0 (off) until the A/B picks one.
Then it becomes a per-tier value in code, with no material change. Switches:

- `-SailingFarReflFade=<share>[,<start m>,<end m>]` (stills; e.g. `1,400,1500`)
- `-SailingClassicFarReflection` (0 whatever the default)

Test: `SailingSim.Visual.FarGrain.ReflParams`.

What it gives up: the Specular input also scales the sun's own specular, so the far sun glitter (low sun, High's Glitter)
fades by the same share past the start distance: check a still toward a low sun before picking a share. The sky light's
lower hemisphere is the water-bounce colour (`ASailingEnvironment`), so a rough sample near the horizon is a little
greyer than Lumen's sky hit. Also: the far water no longer reflects the shore, ships or anything not in the sky light's capture. Past
400 m at a grazing angle that is mostly sky anyway. The sky light capture also updates in steps (real-time capture
spreads its faces over frames), which is slow and smooth, not grain.

Off (share 0) there is no visual change, but the cubemap sample and the node's maths still run on every M_WaterV4
pixel (a graph node can't be branched around): one cubemap sample and a few dozen ALU ops. The traced reflection is still computed (SLW has no
per-pixel switch for it), so this cures the noise, not the cost.

Before any A/B: rebuild M_WaterV4 (`MATERIALS_ONLY=build_water_v4`) and take one still with `-SailingFarReflFade=1,0,1`:
the whole sea should show only the sky's reflection. If the material falls back to the default (the sky light's
reflection isn't bound in the SLW base pass), drop the emissive term and report.
