# Spray lit from behind (tan blotches on rough water)

## What was seen

The PC's 90-minute Gulf Mistral soak on main 8768dacc (inputs branch, `Inputs/memclimb/pc-soak-gulf-mistral-8768dacc/`)
ended on a frame at 16:30, 23 kn NW gusting 27, Ultra 4K, with the camera looking west toward a low sun. Soft tan-brown
patches lay on the water beside and behind the boat, and one soft puff a few metres across.

Pixel values from `final-frame.webp` (7 x 7 means, sRGB):

| Where | R, G, B |
|---|---|
| the puff | 215, 193, 151 |
| a patch near the bow | 151, 138, 95 |
| the water beside them | 48-57, 55-65, 39-45 |
| a whitecap's foam | 160, 155, 139 |
| the backlit mainsail | 228, 206, 169 |

The foam is close to neutral. The patches have the backlit sail's colour: sunlight only, with no blue from the sky.

## Cause

They are the spray `AWaterSurface::UpdateSpray` throws off breaking crests within 60 m of the camera (one spume streak per
crest, `docs/storm-look/crest-spray/`) and off the bow in a slam (mist), drawn by `M_Spray`.

`M_Spray` is lit translucent (`TLM_SURFACE`) and every quad is turned to face the camera, so its normal points at the
camera. Looking toward the sun, that side faces away from the sun: N.L is negative and the quad gets no sunlight. What is
left is the Henyey-Greenstein forward lobe on the emissive, which is the sun's illuminance alone, warm at 9 degrees
up. Over the dark sea a faint quad with only that light reads as a tan stain, not as white spray. With the sun behind the
camera (most of the stills so far, and every overcast storm) the side we see is lit, which is why it had not shown.

`M_FarCap` had the same fault ("turned to the camera in the vertex shader, half the caps were lit from behind") and was
fixed with a world-space normal.

## Fix

`M_Spray` now has a world-space normal (`build_spray` in `scripts/make_materials.py`):

- the quad's facing (`CameraVectorWS`) when it faces the sun, as before;
- otherwise that normal mirrored through the plane across the sun direction: the same |N.L|, and it keeps pointing up
  to the sky. Spray is a thin cloud of drops the light passes through, so its back is lit like its front.

Spray with the sun behind the camera is lit exactly as before. The forward lobe is unchanged, so backlit spray is now
the lit white plus the glow, never only the glow. The drips off the boom and the cannon smoke stand-in use `M_Spray` too
and get the same normal.

A/B: `-SailingClassicSprayLight` sets the material's `BackLit` to 0 (the old normal) on the spray's instance.

## Checking it

Needs the Mac's `MATERIALS_ONLY=build_spray scripts/make-content.sh` and the rebuilt `M_Spray.uasset`, then stills on
the PC, same run both ways:

```
SailingSim.exe -SailingWorld=Gulf -SailingLaunch=2 -SailingDemo -SailingWeather=Mistral -SailingHour=16.5
  -SailingQuality=Ultra -SailingScreenPct=100 -SailingShowCrew=0 -SailingCamYaw=<toward the sun> -SailingShot=spray-backlit
... and the same with -SailingClassicSprayLight
```

Also a pair with the sun behind the camera, which should match.

## Not changed here

The clumps of drops off the crests close to the camera show as small rows of short bars (the 9 x 6 drop grid in
`SPRAY_CODE` stretched with the quad's motion blur, many quads from one crest at once). Visible in the same frame, to the
right of the boat. A separate fix.

## First PC check (Nov 29, inputs 95ea736f, `Inputs/spray-backlit-855/`)

At 8ae6e060: MSVC clean, Dev package built. Into the sun, neither light showed blotches (the boat was far off, so little
spray was in the frame). **With the sun behind the camera, #855's frame had the tan blotches and the classic frame had
none.** With the sun behind, the sun-side normal is the quad's own facing, the same as classic, so the light alone
shouldn't differ there. The two runs weren't frame-matched (no film mode), so this may just be where the spray happened
to be. But it also means the blotches are not only a backlit effect, so the cause above is not proven.

Next: film-mode (frame-matched) takes of the soak's chase view, into the sun and with the sun behind, three ways each:
#855, `-SailingClassicSprayLight`, and `-SailingNoSpray` (new: no spray drawn at all, to show whether the blotches are
spray).
