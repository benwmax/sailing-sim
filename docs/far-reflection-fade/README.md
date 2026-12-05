# Far reflection fade (deep dive item 5, Dec 2026)

Far out, at a grazing view, the water is almost all reflection. Single Layer Water traces it with Lumen at half
resolution, denoises it, and the reflected clouds get 16-24 samples. That noise crawls as grain on a far sea
(docs/far-grain-tests/). A common answer in games is to stop using the traced reflection a few hundred metres out and
show a stable sky reflection there.

M_WaterV4 (`FAR_REFL_CODE`, make_materials.py) does that by share. Past `FarRefl.x` m (all of it by `.y`), a share `.z`
of the traced specular (the SLW BSDF's Specular input) moves onto the emissive, as the sky light's captured cubemap
(`SkyLightEnvMapSample`) along the same mirror direction. It uses the same Fresnel (F0 = 0.08 x Specular, as the
engine's) and the drawn roughness. Foam keeps its own look (the share is 0 under foam). The mirror direction comes from
the shade's final facet, already lifted above the horizon (docs/far-water-speckle/).

`AWaterSurface::FarReflParams` sets the vector. The share is `kDefaultFarReflShare`, 0 (off) until the A/B picks one.
Then it becomes a per-tier value in code, with no material change. Switches:

- `-SailingFarReflFade=<share>[,<start m>,<end m>]` (stills; e.g. `1,400,1500`)
- `-SailingClassicFarReflection` (0 whatever the default)

Test: `SailingSim.Visual.FarGrain.ReflParams`.

What it gives up: the far water no longer reflects the shore, ships or anything not in the sky light's capture. Past
400 m at a grazing angle that is mostly sky anyway. The sky light capture also updates in steps (real-time capture
spreads its faces over frames), which is slow and smooth, not grain.

Cost: one cubemap sample and a few ALU ops per water pixel. The traced reflection is still computed (SLW has no
per-pixel switch for it), so this cures the noise, not the cost.
