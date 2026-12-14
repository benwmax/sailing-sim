# W03 and W05 · Hull contact assessment

## The most useful change

Treat the waterline as a set of connected intervals on each hull, with stable station IDs. Use this for the player first. The current bow solver already finds skin points, while the over-rail detector collapses the entire wet region to a single maximum. Preserve the contact geometry through the visual pipeline before adding more particles.

## Findings from source

- **Different clocks.** BoatModelVisuals.cpp, UpdateBowWave, uses DrawnTime and DrawnBodyToWorld, with optional DrawnWakeHeightAt samples to meet the visible crest. UpdateBoatWetness uses GreenWaterOn at S.Time. WaterSurface.cpp, UpdateSpray, separately evaluates rail submergence at simulation time. A drawn hull, delayed GPU wake and simulation-time crossing can separate. Quantify this with frame IDs and positions before attributing any visible defect. Leave physics-time camera buffet independent.
- **Missing side.** GreenWater.cpp selects Hulls[0]. On the Hobie and Lagoon that hull is to port. The opposite hull is absent from the calculation. On the Corsair the central hull is sampled but both floats are excluded. Existing BowCrash events and bow sheets already support multiple hulls. Do not replace them with another whole-boat trigger.
- **Loss of shape.** Nine stations on each rail cover 90% of stern X through 92% of bow X. The aggregate side is depth-weighted, while the emitter is near the deepest point. Both rails flooded together can average almost to zero. UpdateSpray scales its inward push by the absolute side value. Port and starboard should each retain their own inward direction and entry length.
- **Scale.** The same nine samples are roughly 0.78 m apart on the J/22 and 6.23 m apart on Commonwealth. A fixed ±0.6 m spray origin can jump several meters when the deepest station changes on a ship. This is a geometric risk, not a captured visual failure.
- **Precision.** FineWorthIt in HullFlow.h gates fine water by absolute and relative cell size. The existing [GPU checks](../benchmarks/gpu-reference-mac.txt) exclude the frigate on both tiers. For long vessels, prototype narrow waterline strips tied to world samples. Reuse the W01 previous-transform treatment when recentering.

## Fleet controls

[Measured summary](sections.csv) and [65 positions per hull](rails.csv) cover 12 boat configurations and 16 physical hulls. Configurations come from FBoatConfig::Make, sampled uniformly from SternX to BowX using DeckHalfBeam and SheerHeight. At fixed origin and flat sea the geometric crossing angle is the minimum atan2(sheer, horizontal reach toward the low side) over samples. Positive heel lifts starboard. A 90 in an onset column denotes no reach on that side. The figures exclude trim, sinkage, heave, load and foil lift. They are test geometry, not predictions of real sailing limits.

| Boat | First test | Visible failure to reject |
|---|---|---|
| J/22 | 20°, 32°, mirrored 32°, then a bow plunge | Entire half-deck lights up on first contact |
| Sunfish | Low freeboard, roll and accelerated planing | Large keelboat plume on a small slap |
| ILCA 7 | Surf down the face, unload bow, re-enter | Persistent attached sheet over a dry bow |
| Catalina 22 | Slow heel through the crossing, cabin in view | Water crossing cabin walls |
| Catalina 30 | Larger freeboard, broad side impact | Copying the 22's entry height |
| Hobie 16 | Fly alternate hulls at equal speed | Spray on dry hull or water ponding on a trampoline |
| Corsair 880 | Alternate float immersion | Center hull alone drives all spray |
| Lagoon 42 | Inner waves meet, outer hulls load differently | Tunnel foam becoming water inside the bridge deck |
| Maxi 100 | Fast quartering sea | Gaps along a 3.47 m station interval |
| Bluebonnet | Track a long heeled waterline | Contact jumping or extending to a dry overhang |
| Commonwealth | Watch bow and parallel midbody from 65 m | Repeating teeth and grid-aligned wet bands |
| Lacewing 11 | Displacement to foil flight and touchdown | Hull wake persisting after lift-off |

## Implementation sequence

1. Record once per visual tick per nearby boat. Keep hull index, signed rail, longitudinal coordinate, previous/current water minus sheer, relative velocity, world skin point and normal. Carry the original time and origin. Never synchronously wait for GPU data.
2. Start with existing stations. Bisect wet/dry boundaries, split spans of high curvature and add intermediate probes on long hulls even when endpoints are dry. Budget by screen size. Interpolate zero crossings, preserve separate wet intervals and fade out on resurfacing. Reset history on teleports, origin changes and type swaps.
3. Use the actual deck topology to route each source. A sheet can reach a solid side deck, break through open space, or fall between hulls. Keep cockpit, trampoline, bridge deck and outer float masks distinct. Use outward flow at the stem and local tangential slip down the hull. Merge the trailing disturbance into the existing wake once.
4. Validate opposite-tack symmetry in calm water, two simultaneous wet spans, airborne hulls and the capsize handover. Inspect the same impact at 30, 60 and 120 fps. Reject duplicated impacts, abrupt wet-span jumps and dry-hull emitters. Preserve existing physical wakes and compare baseline boat telemetry.
