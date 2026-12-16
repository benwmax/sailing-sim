# Storm underside rework (Dec 11 2026)

The storm's textured underside, the "whale's mouth" behind a shelf cloud's lip. This page covers what the rework changes,
the switches, and how it is proved and tuned on the Mac. It is a rework of #900's block, which never showed: on Dec 9 the
Mac saw only an even darkening of 1 to 6%, with no bands, on Medium or Ultra, even at four times strength and three stops
brighter (docs/storm-budget/, "Dec 9"). The plan behind it is the storm research thread's brief,
`extra-cloud-underside-rework.md`.

## What changed

- **A relief field the march can resolve.** R (0 to 1, mean 0.5) says how far the base hangs at a point. It lives in the
  storm front's own frame, so it travels with the storm.
  - Rolls parallel to the front line just behind the lip: a wave in `D`, its phase bent by the front's wander (`L`) and the
    coarse shape `nS`.
  - Lumps (`nS`, already filtered at the march step) take over further back, under the core.
  - The rolls fade where one march step crosses a quarter of their wavelength, so nothing varies faster than about four
    steps. The sky cache resolves them against its own, coarser step.
  - It reads no texture. #900's billow read at the footprint's mip averaged its 2 km tile flat, which is the likely reason
    nothing showed.
- **Levers that reach the screen.**
  - Pale faces are lit by emission in proportion to the extinction. This is how the shelf's face and `DeckGlow` are lit,
    and it reads at any depth into the base. A face is lit where it tilts toward the clear slot ahead of the storm (the
    rolls' own slope), and that light fades behind the lip.
  - The pale faces are lit by `SunLum`, which goes to nothing with the sun, so there is no glow at dusk or night.
  - A.x can darken pouches and brighten faces by varying the existing deck glow.
  - The density is unchanged, so the storm's shape, shadows and rain timing stay main's.
- **View samples only.** CloudSampleAttribute's `ShadowSampleDistance` is 0 on a view ray's sample and over 0 on a
  shadow sample (UE 5.8, MaterialExpressions.cpp). The block branches on it, so the shadow rays that cost #900's block
  1.3-1.4 ms on High's arriving shelf skip it. `make_materials.py` logs which pin it wired. If it can't find the pin, it
  says so and the block runs on the shadow samples as before; only the cost pair shows that.
- **The sky cache** stores no emission, so its copy of the field could only darken. In check A (Dec 12) that drew a hard
  dark band along the horizon at the split. The field now fades out between 3.5 km and the split (`CacheSplit.x`, 4.5 km)
  from the camera, so the cache's copy is zero. The cached sky keeps its original lighting.
- **Tiers.** Ultra uses the full variant. Medium and High keep churn by default.
  Use `-SailingUnderside=1` for the full variant throughout or `-SailingUnderSwap=1` to switch
  when a storm arrives. The new modulation multiplies the existing drifting deck shading.

## Run-time numbers (`StormUnderside.h`, `UNDER` in make_materials.py)

Three vectors, `CloudUnderA/B/C`, set by `ASailingEnvironment::UpdateStormSky` and copied to the sky cache. A look try
needs no rebuild.

| | x | y | z | w |
|---|---|---|---|---|
| A | deck-glow modulation 0 (DeckGlow x 1 +- x by the field, mean-free) | pale gain 0.012 (x SunLum) | lump share 0.35 | slope gain 1.0 |
| B | roll wavelength 900 m | clear slot's reach 2,500 m | warp 350 m | debug mode 0 |
| C | spare 0.5 (unused) | pale threshold 0 (only the field over it glows) | field paint 2.0 | reach over the base 400 m |

- `-SailingUnder="<n1,n2,...>"` overrides them in that order. A shorter list sets only the first numbers.
- `-SailingUnderDebug=<n>` sets the debug mode alone. The modes act on the storm's base only:
  - 1: field paint, R as false colour (red hangs low, blue the pouches). In the far sky cache it shows black (the cache keeps no emission).
  - 2: the pale lever, flat (no field).
  - 3: the sky light off.
  - 4: the albedo halved.
  - 5: the deck's own glow (DeckGlow) taken away where the field is: shows what lights the plain deck.
- Dec 12, after check A: the sky-light cut and the albedo cut moved the deck by only 1-2 grey of 255. Only emission
  reached the screen, and 85% of the as-built lift was an even veil (deck 94 against 46 off). So A.x now modulates the deck's
  own glow about its mean (pouches darker, faces brighter, the level unchanged), and C.y is a threshold on the pale faces, so
  that only the most lit faces glow. Both default to 0: the look as built, minus the dead cuts.
- The log line `Storm underside: A ..., B ..., C ...` shows the numbers in use.

## Switches

- `-SailingUnderside=0`: main's sky on Medium and High (the churn-only variant); on Ultra, the block off in the full one.
  One build prices the item.
- `-SailingUnderSwap=1`: #923's swap on Medium and High.
- `-SailingSkyVariant=full|churn|plain` holds one variant.

## Checks

- Offline: `python3 -I Tools/clouds/check_sky_churn.py`. It checks that the block is view samples only, changes no
  density, reads no texture, uses run-time numbers only, and that the cache resolves the rolls against its own step and
  its shadow rays skip the block. It also checks that the C++ defaults equal the material's.
- `SailingSim.Visual.StormUnderside.Args` and `.Materials`.
- Mac rebuild: `MATERIALS_ONLY=build_cloud_layers,build_cloud_cache`, then read the cook log for all five cloud materials.
- The proof, the look ladder, the stills and the cost limits are the brief's checks A to D. Results go here.

## Results

The combined weather branch still needs fresh Mac and Windows captures and frame times.
