# Tan blotches on rough water (spray lit square-on by a low sun)

## What was seen

The PC's 90-minute Gulf Mistral soak on main 8768dacc (inputs branch, `Inputs/memclimb/pc-soak-gulf-mistral-8768dacc/`)
ended on a frame at 16:30 (sun about 9 deg up), Ultra 4K, with soft tan-brown patches on the water beside and behind the
boat.

## What draws them

The film-mode A/B on the PC (inputs 87776685, `Inputs/spray-backlit-855/film/`: the soak's chase camera, into the sun
and with the sun behind, frame-matched by image) settled it:

- with `-SailingNoSpray` (new here: `UpdateSpray` is skipped) the blotches are gone in both views and every frame
  checked, so they are spray: the spume streaks `UpdateSpray` leaves on breaking crests within 60 m of the camera
  (`docs/storm-look/crest-spray/`), and slam mist;
- they look the same into the sun and with the sun behind.

## Why they are tan

Pixel means from the sun-behind frame (`sun-behind-f060-pr855.webp`, sRGB, less the water under them):

| | light on it, R : G : B |
|---|---|
| whitecap foam | 1 : 0.89 : 0.77 |
| the mainsail | 1 : 0.86 : 0.70 |
| a spray blotch | 1 : 0.76 : 0.50 |

The spray is lit by far more of the orange low sun than anything else. `M_Spray` (lit translucent, `TLM_SURFACE`) shades
each quad by its own normal, and every quad is turned to face the camera. With the sun low behind the camera that normal
looks straight at the sun: full Lambert sun, while the foam lying on the sea gets sin 9 deg of it (about a sixth) and
takes most of its light from the blue sky. A thin veil of that orange over the dark green sea reads as a tan stain. A
cloud of drops does not scatter sunlight back toward the sun like a white card (the drops' light goes forward: the
Henyey-Greenstein lobe `M_Spray` already adds on the emissive).

## Fix

`M_Spray` takes a world-space normal mostly up, leaning a little to the eye: `normalize(float3(V.xy * 0.4, 1))`, the
normal `M_FarCap` uses for its camera-facing caps for the same reason. Spray is lit like the foam under it (the sky above,
the sun by its height) and takes the foam's colour; looking toward the sun the forward lobe still makes it glow. With a
high sun it is lit much as before.

A/B: `-SailingClassicSprayLight` sets `UpNormal` 0 (the quad's facing, as before) on the spray's instance.
`-SailingNoSpray` draws no spray at all.

The drips off the boom and the cannon-smoke stand-in use `M_Spray` and get the same normal.

## History

The first try (fbeeb1bd) assumed the blotches came only looking toward the sun (the facing side unlit) and mirrored the
normal to the sun's side. The film A/B showed the blotches with the sun behind too, and that version unchanged there, so
it was replaced.

## Not changed here

The clumps of drops off crests close to the camera show as small rows of short bars (`SPRAY_CODE`'s 9 x 6 drop grid
stretched by the motion blur). A separate fix.
