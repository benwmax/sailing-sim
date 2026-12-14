# Scene inventory and visual review

These are Windows starting points for W02–08. All scene-* runs use CPU mode 3, J/22 unless noted, High 1920 × 1080, seed 7, fixed 60 Hz. Most are 480 frames, ocean shore and wake 600, bankpass 1,440. See [full launch manifest](runs.csv). Use the matching scene name under the local review directory. Samples below refer to zero-based indices. Review sheets are JPEGs. The quantitative screens use lossless originals.

## Independent visual assessment

**Whitecaps.** Calm at 3 kn is quiet. In the [rain-free Gulf gale](open.jpg) there is a convincing increase in broken water and some crests brighten along their length. At [140–164](gale-detail.jpg), a horizontal white ribbon becomes a wider patch with holes, but many nearby marks are soft parallel ellipses. It is hard to distinguish one overturning lip, its plunging edge and the residual stain. The strongest cue is patch brightness. Motion blur contributes to the soft look. Test a fixed low oblique pass with blur on and off, matching sun, fetch and wind, before tuning coverage. Track crest speed and position through spill and decay. Prioritize a localized moving front with a trailing aerated region.

**Foam.** The [stern sequence](trail.jpg) shows the two shoulders feeding a persistent, widening center trail. The middle becomes a nearly solid bright slab against the sun. Edge islands and gaps are easier to see than differences in foam age. The [zoom triplet](zoom.jpg) is a useful warning against interpreting a short-lived loss of texture as a change in bubble lifetime. Separate fresh aeration from aging bubbles and compare shaded and backlit views with the same exposure. Follow holes through grid shifts and inspect the time from bow contact to wake response.

**Spray.** [Crest 144–162](impact.jpg) shows a concentrated fan growing at the hull as the boat meets the wave, then thinning. The contact helps communicate force. Thin bright streaks and the lens drops compete with the fan, and little detached spindrift can be followed away from the boat. [Storm and calm](scenes-0.jpg) show how quickly the low camera becomes obscured. Preserve the brief contact burst. Test distinct heavy drops falling back beside the hull and finer wind-carried mist under the same impact, with lens effects disabled for the diagnostic. Do not infer airborne spray density from the number of screen droplets.

These are judgments from sampled sequences and adjacent original frames. There is no calibrated field reference, masked particle count or blinded normal-speed rating here.

## Baseline index

| Phase | Runs after scene- | What to compare |
|---|---|---|
| W01/02 | pass, storm, calm | [Tripod](scenes-3.jpg) pans from a fixed location. Use the actual fixed-world shore views for fixed direction. Compare visibility in storm against the quiet lake. |
| W03 | tunnel, strut, stern, beam | [Low bow, foil and following sea](hulls.jpg). Separate the two cat hull contacts, thin foil tracks and transom convergence. [Beam](open.jpg) covers backlighting. |
| W03 controls | cat, foil, following | [Initial chase views](scenes-1.jpg). The foil boat grounds by 360, the cat sail partly obscures the tunnel and the following camera sees the bow. Use the deep-water retakes above. |
| W04 | crest, gale, calm, storm | Low camera in rain, overcast without rain, flat reference and chase in rain. Do not treat differing seas and winds as controlled pairs. |
| W05 | beat, recovery | [Helm views](scenes-2.jpg) at 20 kn and scripted 70° knockdown starting at sim 6 s over 1.5 s. Heel and recovery are clear, continuous rail inflow and routing around the cabin are hard to follow. |
| W06 | wash-dock-05m, wash-clay-blow, wash-bulkhead-05m | [Pilings and clay](scenes-3.jpg) and [bulkhead](scenes-4.jpg) from shore-wash/stills.csv with debug shore removed. White filaments cross the slip and bank, but local piling shadows and vertical wetting need a closer view. |
| W06 | wash-beach-lee, wash-beach-blow | [Same bank](scenes-4.jpg), 12 kn offshore versus 20 kn onshore. White networks grow broader and more connected in the blow. |
| W07 | beach, rock, wake, bankpass | [Galveston front, Marseille steep face and lake](scenes-5.jpg). The beach has a moving edge but no clearly connected breaker train. The cliff appears faceted with a sharp contact line and little visible impact spray. The ten-second traffic-enabled shot alone cannot establish delayed wake arrival. |
| W08 | dusk, beat, stern, beam | [Dusk](scenes-2.jpg) at 18.9 on Oct 22 loses most deck detail. Preserve helm contrast and inspect glare in daylight. These clips are silent. Audio remains open. |

[Bright-pixel trace](shore.csv) samples x=[180,1740), y=[855,1050) of every original 1080p frame. Percent of pixels with all RGB channels >190 had median 0.40% (10th–90th 0.17–0.79%) in the lee and 5.97% (1.75–13.58%) in the blow. At >160 medians were 1.99 and 11.25%. At >220 the median was zero in both. This is exposure-dependent and includes glints. Wind speed and direction both differ. Do not use it as a physical foam fraction or a shelter-only comparison.

The additional boat-relative shot files are [tunnel](tunnel.json), [strut](strut.json), [stern](stern.json), [gale](gale.json) and [beam](beam.json). Retain these camera parameters across phases. Before accepting W07, observe the incident wake and shoreline in the same shot, overlay bathymetric travel time and repeat without traffic.

The [24-second fixed bank camera](bankpass.jpg) catches the boat entering from the right and receding across reflected sunlight. The dark diagonal at 850 follows the rig shadow. The shot provides a moving source and a stationary reference, but the waterline itself is outside the crop. It cannot establish delayed shoreline wash. Record a wider oblique view with a marked bank before testing arrival.
