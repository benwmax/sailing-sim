# Free recordings and generated sound

[Design decisions](README.md) · [Implementation plan](plan.md)

This is an audition list. No entry has been selected for shipping. Descriptions and licence labels come from the source pages. Check them again at acquisition and save evidence for the specific file version.

## First auditions

The [project sample instructions](../../Audio/Samples/README.md) require CC0 for Freesound recordings and credit the creator anyway. This is narrower than the general policy for other libraries. For the first pass, prioritize isolated material that can follow one simulation variable.

| Candidate and creator | Listed licence | What to listen for |
| --- | --- | --- |
| [Sailboat Bow](https://freesound.org/people/myLoop/sounds/852108/) by myLoop | CC0 | Calm bow flow. Check the seam, recognizable bubbles and embedded wind before testing low speed. |
| [Sailboat wake in a light breeze](https://freesound.org/people/4billboards/sounds/512126/) by 4billboards | CC0 | About 91 seconds of stereo wake from a 37-foot boat. Extract fine hiss if the body sounds too large for a J/22. |
| [Sailing boat bow wave, distant perspective](https://freesound.org/people/Pfannkuchn/sounds/360630/) by Pfannkuchn | CC0 | Roughly eight-metre boat in calm water. Compare with the close bow perspective for external cameras. |
| [Calm wind at a marina](https://freesound.org/people/Pfannkuchn/sounds/360632/) by Pfannkuchn | CC0 | Distant rigging movement in a slip. Avoid repeating a distinctive cluster of mast strikes. |
| [Wind in a Dutch harbour](https://freesound.org/people/studio-nowhere/sounds/747493/) by studio-nowhere | CC0 | Many rigs in wind. Screen for microphone buffeting. Keep the marina ensemble ashore. |
| [Flapping fabric](https://freesound.org/people/GeorgeHopkins/sounds/448975/) by GeorgeHopkins | CC0 | Extract short flutter details. Check against the weight and tension of sailcloth before use. |

## References and exclusions

- [Tightening Sheet](https://freesound.org/people/iainmccurdy/sounds/645973/) by iainmccurdy, CC BY 4.0. Study the increasing resonance as the sheet loads. Reference only under the Freesound rule.
- [Sailing Ambience, Low Wind](https://freesound.org/people/iainmccurdy/sounds/645974/) and the [Sailing collection](https://freesound.org/people/iainmccurdy/packs/35879/) by iainmccurdy. Listen for boom motion and relative levels. Check each file independently before considering any CC0 candidate.
- [Sailing on sailboat waves](https://freesound.org/people/animatik/sounds/789929/) by animatik, CC BY-NC 4.0. Exclude from project assets and derivatives under the commercial-use policy.

## Additional libraries and existing recordings

| Source | Intended search and restrictions |
| --- | --- |
| [Freesound](https://freesound.org/) | Filter to CC0. Search for isolated hull slap, sail luff, loaded block, winch pawl, dock line strain, lake insects and rain on fiberglass. |
| [Sonniss Game Audio GDC archive](https://sonniss.com/gameaudiogdc/) | Look for professional weather, splashes, hardware and vessel passes. Review the bundle licence for game use and raw redistribution before storing files. AI/ML training is prohibited. |
| [Wikimedia Commons](https://commons.wikimedia.org/) | Look for geographically appropriate bird calls and rain. Verify author, licence, modifications and attribution per file. |
| [Pixabay sailing sounds](https://pixabay.com/sound-effects/search/sailing-boat/) | Secondary leads. Check the [content licence](https://pixabay.com/service/license-summary/), provenance and redistribution conditions before considering inclusion. |

The [current recording credits](../../Audio/Samples/CREDITS.md) cover [Gull 1](https://commons.wikimedia.org/wiki/File:Gull_1.ogg) by avphillips, public domain, [Larus atricilla](https://commons.wikimedia.org/wiki/File:Larus_atricilla.ogg) by Tony Phillips, CC BY 3.0, and [Rain on a veranda](https://commons.wikimedia.org/wiki/File:Rain_on_a_veranda_and_t.ogg) by ezwa, public domain. Reassess how well the roof rain translates to a deck before replacing it.

## Future acquisition and editing workflow

1. Apply the [commercial-use policy](../licences/README.md). Prefer CC0 or public domain. Outside Freesound, consider CC BY with complete attribution. Review share-alike conditions individually. Exclude NC, ND and unclear rights. Check both cooked game distribution and whether raw files may live in the repository.
2. Record creator, title, source page, file ID, retrieval date, licence version and link, evidence, checksum, original format and permitted uses. Link each derivative to its original and record edits or generation seed. Retain permitted originals separately from prepared clips.
3. Audition dry and level-matched on speakers and headphones. Reject clipping, unwanted speech or music, fixed action sequences, wind overload, obvious edits and incompatible scale. Listen in mono for phase loss. Reject a beautiful take if a captive gull or engine would follow hull speed.
4. Preserve source resolution during editing. Prepare 48 kHz assets compatible with the [existing pack](../../Inputs/audio/README.md). Use mono for localized fittings and independent water sources. Keep genuine stereo width where the recording represents a broad scene. Compare edited and cooked playback.
5. Test seams over repeated cycles. Use different lengths and start offsets for continuous layers. Use several distinct takes and avoid immediate repetition for one-shots. Adjust loudness in the scene, preserving useful differences between light and heavy events.
6. For accepted assets update the [manifest](../../Inputs/audio/manifest.json), [pack credits](../../Inputs/audio/CREDITS.md), [sample credits](../../Audio/Samples/CREDITS.md), [game credits](../../CREDITS.md) and [licence inventory](../licences/assets.csv) as appropriate. Verify coverage for every new Content or Audio file with the [licence checker](../../scripts/licence-check.sh). Reconcile the older all-synth description in the game credits when changing shipped content.

## Generation strategy

Start with the seeded [offline generator](../../Inputs/audio/scripts/synth.py) and [processing script](../../Inputs/audio/scripts/process.py). Keep deterministic variants for comparison. Use runtime synthesis for continuous response. Evaluate [MetaSounds](https://dev.epicgames.com/documentation/unreal-engine/metasounds-the-next-generation-sound-sources-in-unreal-engine) when audio-rate control or sample-accurate event timing improves the result enough to justify the cost.

| Gap | Experiment | Listen for |
| --- | --- | --- |
| Water texture | Blend clean flow with short, windowed splash grains and sparse damped bubble resonances. Vary density with turbulence. | A continuous surface without a repeating rhythm, clicks or a pitched cloud. |
| Heavy impacts | Excite a short hull resonance with a contact impulse, followed by delayed spray. Scale independently by entry energy. | A hollow fiberglass response without a subwoofer thud on every wave. |
| Rigging | Excite damped resonators with irregular contact impulses. Change pitch with available load data. | A brief metallic response that decays into quiet. |
| Cloth | Combine isolated fabric fragments with intermittent pressure bursts. Follow separate main and jib states. | Clear onset of luff and a single fill without machine-like repetition. |
| Winch and blocks | Schedule individual pawl clicks by movement, layer rope friction and vary resonance with tension. | Distinct trim and ease cues at low speed, smooth transitions to sustained motion. |

Generative AI is an optional later experiment for missing textures. Keep it outside the critical path. Verify the exact model, service tier, commercial terms, input rights and output provenance before considering generated material. Do not train on restricted libraries.
