# The frigate in big seas: the waves' push on a long, low keel (Dec 10 2026)

Follow-up to `docs/frigate-gripe/` (#926). With #926 the frigate holds TWA 70 in the game's gusts in flat water, but in
the Gulf at 30 kn the Mac still saw her lose way 20 to 60 s in every 5 minutes, and on main she heeled to 89 deg again
and again at TWA 120 (Mac and PC). Offline in a calm sea she never passed about 30 deg.

## Cause

`docs/foil-inertia/` gives each wet foil Morison's inertia term across it, `rho (V + Ca V_R) a_y`, with
`V_R = pi (c/2)^2 span`: the added mass of a flat plate whose strips run along the span and whose width is the chord. That
is right for a fin deeper than its chord. The frigate's "keel" foil is her whole lateral plane, 48.7 m of chord on 6.5 m
of span (aspect 0.13). Taken across the chord it carries 12,200 m^3 of water, about 12,500 t, six times her own mass
(about 2,150 t, 3,800 t with her sway added mass). Every wave pushed her sideways and rolled her (the force acts 3 m below
the waterline) far harder than the water itself moves: she was thrown off course, griped, lost her way, and rolled to
80 to 90 deg running.

Turning the other wave terms off one at a time (offline, 30 kn, fetch 100 km, TWA 90; flat water 14.1 kn):

| change | speed | max heel |
|---|---|---|
| main | 4.1 kn, 39 s astern | 60 |
| added resistance off | 5.2 kn | 90 |
| speed damping off | 3.4 kn | 90 |
| foil lift lag off | 4.6 kn | 37 |
| **foil inertia off** | **13.6 kn** | 28 |
| orbital flow off (takes the inertia with it) | 13.9 kn | 30 |

The added resistance (0.3) and the slope push (already 0 for her) are not it.

## The fix

The strip runs along the plate's longer side, its width the shorter: `V_R = pi/4 min(c, s)^2 max(c, s)`. Fins deeper than
their chord (every keel, board and rudder of the J/22, Sunfish, ILCA, Catalina 22, maxi, Moth, Corsair) are unchanged to
the bit. It touches the foils that are longer than deep:

| boat, foil | chord x span | carried water before / after |
|---|---|---|
| Commonwealth keel | 48.7 x 6.5 m | 7.4x less |
| Bluebonnet (J-Class) keel | 14.1 x 4.5 m | 3.1x less |
| Lagoon 42 keels | 3.4 x 0.6 m | 5.9x less |
| Hobie 16 skegs | 3.6 x 0.15 m | 24x less |
| Catalina 30 keel | 1.2 x 1.1 m | 1.1x less |

For the frigate it is now about 1,700 t, close to the 1,600 t of sway added mass her hull already carries
(`AddedMassRatio` 0.75), as it should be.

## Numbers (offline, the game's physics standalone)

Gulf sea as `ASailingGameMode::UpdateOcean` builds it at 30 kn (FOcean developed wind sea plus 0.9 m swell, Hs 5.3 m),
the game's gusts (Mann tile, 0.12, shifts 8 deg), the #926 demo (its plan, yards braced, the gripe ease), 600 s, means
after the first two minutes, seeds 1, 3 and 7:

| course | before: speed | before: astern | before: max heel | after: speed | after: astern | after: max heel |
|---|---|---|---|---|---|---|
| TWA 70 | 2.5 to 7.0 kn | 0 to 140 s | 51 to 74 | 8.7 to 10.0 kn | 0 | 23 to 25 |
| TWA -70 | 0.9 to 2.6 kn | 115 to 199 s | 50 to 71 | 8.6 to 9.9 kn | 0 | 23 to 25 |
| TWA 90 | 6.9 to 10.1 kn | 0 to 86 s | 67 to 90 | 12.9 to 13.2 kn | 0 | 29 to 31 |
| TWA 120 | 11.5 to 12.7 kn | 0 | 88 to 90 | 14.1 to 14.8 kn | 0 | 34 to 41 |

Flat-water speeds in a steady 30 kn: 11.3, 14.1, 15.5 kn. Steady wind, the 100 km fetch sea (Hs 4.1 m): TWA 70 3.0 to
11.1 kn, TWA 90 4.1 to 13.6, TWA 120 8.9 to 15.4; max heel 90/60/84 to 23/48/36.

J-Class in the Gulf at 18 kn (Hs 2.1 m), steady: TWA 50 7.2 kn with 21 s astern to 11.3 kn, none; TWA 100 unchanged
(13.9). Catalina 30 unchanged. Lagoon 42 and Hobie 16 sailed the same before and after in the harness.

The polars, reference checks and PolarGate sail the calibration sea, where the term is off: unchanged.

## Test

`SailingSim.Physics.FrigateBigSea`: steady 30 kn in the Gulf's developed sea, TWA 90 double-reefed and TWA 120 all plain
sail, 300 s: never past 45 deg, over 13 and 14 kn (before: 82 and 79 deg, 11.6 and 10.9 kn; after: 28 and 31 deg, 13.9
and 15.6 kn).
