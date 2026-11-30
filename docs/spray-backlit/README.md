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

## PC check of the light (film2, inputs 79feaa17, `Inputs/spray-backlit-855/film2/`)

At e3316597 (the Mac's M_Spray rebuild): the light the spray adds to the water band fell by about a third (into the sun
+3.0 -> +1.7 luma, sun behind +4.2 -> +2.9) and the blotches are greyer, but they are still there, same places and sizes.
Midday is not dimmer (+0.2 to +0.3 luma). So the light was part of it; the rest is how much spume there is.

## Less crest spume short of a full gale

The blotches are the crest spume: one streak per breaking crest within 60 m of the camera, 0.6-1.2 m growing to 2.5
times that, at any wind over 12.6 kn. The soak's sea is built in 28 kn (the Mistral's 32 eased behind the squall), Gale
0.5. Beaufort 6 is "probably some spray", Beaufort 7 foam "begins to be blown in streaks" (the water's own streaks,
M_WaterV4); a veil off every crest is a gale's.

`FGaleSpray::Spume` (the share of breaking crests that leave a streak) and `SpumeScale` (its size) are 0.25 and 0.4
below the gale and grow with Gale squared to 1 at 32 kn: at 28 kn 0.44 and 0.55, a quarter of the ink; at 32 kn and up
exactly as before. `-SailingClassicSpume` keeps every crest's full-size streak. `SailingSim.Visual.GaleSpray` holds it.
Code only (no asset).

## PC check of the spume cut (film3, inputs 01669ce3, `Inputs/spray-backlit-855/film3/`)

At 7158f343: the blotches are still there at main's places and sizes, more diffuse and about a quarter dimmer. So the
spume is not most of it.

## Isolating by kind

`-SailingSprayOnly=<kinds>` (comma list of `drops`, `fardrops`, `sheet`, `mist`, `spume`) draws only those spray kinds;
the rest are hidden at draw time, so the simulation and its random draws are unchanged. `drops` are crest and bow drops
within 25 m, `fardrops` those past it (drawn as grown smooth discs). At a full gale (`Spume` 1) no extra random draw is
taken, so 32 kn and up is the same run as `-SailingClassicSpume`.

## Which kind (film4, inputs f995c473, `Inputs/spray-backlit-855/film4/`)

Light over the water band against `-SailingNoSpray` (into the sun / sun behind): all +2.36 / +3.58, spume +2.06 / +2.74,
mist +0.11 / +0.17, drops +0.24 / +0.13, sheet +0.03 / +0.12, far drops +0.01 / +0.04. Into the sun every tan streak is
spume; with the sun behind the round tan blotch is a mist puff and the fainter streaks are spume. So it is the spume,
and the spume cut did less than its numbers say (a quarter of the ink at 28 kn): the soak's spray wind is to be read
from the log. A 34 kn take was not identical with and without `-SailingClassicSpume`, so its spray wind is under 32 kn too.

Measuring: `-SailingDebugSprayLog` logs the spray's wind, `Gale`, `Torn`, `Spume`, `SpumeScale` and the live count by
kind every 5 s; `-SailingSpumeAlpha=<f>` and `-SailingMistAlpha=<f>` scale those kinds' opacity at draw time.

## Fainter spume and mist (film5, inputs 04b5f697, `Inputs/spray-backlit-855/film5/`)

The log at the soak's spot reads air 32.0 kn, gale 1.00, spume share 1.00: a full gale, so the cut above never engaged
there. Scaling the opacity at draw time (band luma over NoSpray, into the sun / sun behind): as is +2.26 / +3.38, spume
x0.5 +0.62 / +1.87, spume x0.25 +0.61 / +1.43, spume x0.25 and mist x0.5 +0.46 / +1.19. The tan streaks are gone from
x0.5; the round mist puff with the sun behind still shows at x0.5.

So `SprayQuadFor`'s peak opacity is now `kSpumeAlpha` 0.08 (was 0.18, x0.44) and `kMistAlpha` 0.08 (was 0.22, x0.36), at
every wind. The spume cut below the gale stays. To compare with the old opacity: `-SailingSpumeAlpha=2.25
-SailingMistAlpha=2.75`. `SailingSim.Visual.SprayQuad` holds the new peaks.

## History

The first try (fbeeb1bd) assumed the blotches came only looking toward the sun (the facing side unlit) and mirrored the
normal to the sun's side. The film A/B showed the blotches with the sun behind too, and that version unchanged there, so
it was replaced.

## Not changed here

The clumps of drops off crests close to the camera show as small rows of short bars (`SPRAY_CODE`'s 9 x 6 drop grid
stretched by the motion blur). A separate fix.
