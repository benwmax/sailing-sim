# SailingSim audio research and design decisions

16 December 2026 · Research and planning only · Unreal Engine 5.8.3

The listening goal is a long, relaxing sail with enough detail to steer and trim by ear. A player looking away from the instruments should hear the jib begin to luff, feel the boat accelerate through the water and locate a passing vessel. Between those events, leave room for quiet.

- [Recording shortlist, licences and generation methods](sources.md)
- [Phased implementation plan and listening tests](plan.md)

No assets have been auditioned, downloaded or generated for this spike. The assessment below is based on repository inspection and published documentation. Audible defects, performance costs and device support still need measurement.

## Decisions from the design discussion

| Question | Decision |
| --- | --- |
| What should a long sail feel like? | Natural and relaxing. Preserve clear sailing feedback without exaggerating every action. |
| Which system is the reference? | The owner's soundbar and subwoofer emulate 7.1. Use them for everyday listening and fatigue tests. Verify discrete 5.1 and 7.1 independently. The proprietary connection is out of scope. |
| What else must work? | Stereo speakers, headphones and small speakers. Author one spatial scene that adapts to the active device. |
| How should we source audio? | Free recordings and reproducible synthesis. Assume no boat recording sessions. No paid library or generative service dependency. |
| What drives the listener? | Camera-dependent hybrid perspective, selected under delegated design discretion. Keep useful feedback in chase view and let distance take over in cinematic views. |
| What ships first? | Prove a J/22 departure from Rush Creek Yacht Club on Lake Ray Hubbard before expanding to the fleet, coast and Gulf. |
| Which technology? | Start with the existing C++ simulation and Unreal Audio Mixer. Evaluate MetaSounds for layers that need sample-accurate timing. Defer middleware and Atmos pending a demonstrated need. |

## Current implementation and research findings

Baseline checked against main at `877891d25`. The manifest includes retired material. Keep the synthesized soft knocks as the comparison for new lap sounds. The old lapping loops were retired for audible warbling.

| Evidence | Design consequence |
| --- | --- |
| The [manifest](../../Inputs/audio/manifest.json) has 48 entries. 43 are script-built and five come from three Commons recordings. The four mono hull wash loops each run 16 seconds. | Audition real water first. Equal loop lengths can expose recurring patterns when several bands play together. |
| [Boat audio](../../Source/SailingSim/Private/SailboatPawn.cpp) places wind to windward and attaches one-shots to the boat with a 2D fallback. Other player pack loops remain unplaced. [World audio](../../Source/SailingSim/Private/SailingAudio.cpp) already positions marina and vessel sources with distance filtering. | Extend placement to continuous hardware, bow and wake sounds. Design wider near-field emitters for extended surfaces. |
| UpdateSound derives wash and hull speed ratio from BoatSpeed. [Boat telemetry](../../Source/SailingPhysics/Public/BoatModel.h) distinguishes speed over ground from signed forward SpeedThroughWater. | Separate hull flow from navigation speed. Account for reverse motion and sideways drift. A boat carried by current can move quickly over ground with little wash. |
| BowSlam combines a pitch-rate and speed estimate with a strip impact pulse when available. Chop in UpdatePackSound follows true wind. | Pitching up and entering water can sound alike. Check the existing pulse before adding contact detection. Test closing velocity against actual wave encounters, including wakes in light wind. |
| Main and jib strip states are aggregated. Sheet control changes are summed. | Preserve per-sail and per-sheet information before aggregation. Opposing adjustments can cancel in a combined signal. |
| [Sample preparation](../../Inputs/audio/README.md) targets common RMS or peak values. The mono boat synth applies tanh to its own sum. | Balance perceived loudness in context and meter the complete output, including samples and traffic. Synth saturation cannot protect the final mix. |
| [Single-cue overrides](../../Audio/Samples/README.md) take precedence over pack layers, with synth fallback. [Audio tests](../../Source/SailingSimTests/Private/AudioTests.cpp) cover manifest mapping and equal-power fades. | Preserve fallback behavior and extend coverage to partial packs, event timing, spatial routing and perceived transitions. |

## The acoustic scene

**Water first.** Keep a quiet surrounding water bed. Add a forward cutting sound, independent port and starboard flow and a softer trailing wake. Use heel and local flow to change the balance. Trigger small laps, hollow hull contacts, heavy re-entry and spray separately. At five knots the texture of steady flow may be similar in flat water and chop, but contact events should tell the two apart immediately.

**Wind and sails.** Give broad air movement a gentle directional bias. Let apparent wind, shelter and gusts excite individual stays and fabric. Sparse jib flutter should precede sustained flogging when the simulation supports it. Cloth should settle as flow attaches. A fill after a tack deserves one tension transient. Avoid a permanent whistle or a blanket of high-frequency hiss.

**Hardware and hull.** Place ratchets, lines, blocks and halyards at their fittings. Vary rhythm with movement and resonance with load where measured. Dock line strain and fender squeak belong at contact points. Give each hull family a distinct body resonance and fitting layout. Reserve structural creaks for changes in load.

**Nature and weather.** Put birds, vegetation, marinas and surf in the world. Thin their activity with distance, time and weather. Separate rain on water, cloth and deck. Keep the approaching front directional and preserve thunder travel time. Allow residual dripping and quiet after weather clears.

## Playback and perspective

Request automatic layout detection first. A virtual 7.1 label alone does not establish eight discrete channels. If the soundbar endpoint exposes stereo, send a balanced stereo render. If it exposes multichannel PCM, use the verified layout. Disable game binaural processing for speakers and external virtualization. On headphones, offer conventional stereo or one HRTF renderer after checking platform support. Avoid stacking it with OS spatial processing.

| View | Listener behavior |
| --- | --- |
| Cockpit and free look | Use the head position and view orientation. Sources stay attached to the boat or world as the player turns. |
| Close orbit and chase | Move with the camera. Gradually retain a little sail and trim detail as distance increases, using a gain curve on the existing source to avoid doubling. |
| Distant cinematic and replay | Follow the active camera, fade retained detail away and let environmental distance dominate. |
| Masthead, where available | Emphasize air and nearby rigging. Attenuate hull wash with distance. |
| Chart | Retain the last sailing listener. Resume smoothly on exit. |

Interpolate changes in perspective. Reset velocity history on cuts, replay seeks and world-origin shifts to avoid false Doppler. Keep UI independent of camera movement.

With the listener facing forward, expect the bow and jib ahead, hull flow beside the cockpit and wake behind. Rotate this image naturally when looking aft. Avoid fixed speaker assignments or identical copies in surrounds. Leave fundamental impact energy in the main channels. Use optional LFE for rare slams and thunder after testing bass management. A subwoofer can play redirected bass even when no dedicated LFE signal is authored.

[Unreal spatialization](https://dev.epicgames.com/documentation/unreal-engine/spatialization-overview-in-unreal-engine?lang=en-US), [audio device information](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/AudioMixerCore/FAudioPlatformDeviceInfo?lang=en-US), [Apple speaker configuration](https://support.apple.com/en-ie/guide/audio-midi-setup/ams1005/mac) and [Dolby bass management](https://professionalsupport.dolby.com/s/article/What-is-Bass-Management-and-do-I-need-it-in-my-studio) inform the playback tests.

## Mixing and controls

Route water, wind, sails, boat hardware, nature, weather, traffic, signals, voice and UI to independently metered groups. Keep race signals and spoken cues intelligible during storms. Extend the [existing controls](../../Source/SailingSim/Public/SailingSettings.h) for master, boat, world, weather and signals. Preserve mono playback and directional captions. See [Unreal submixes](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-submixes-in-unreal-engine) and [Xbox audio accessibility guidance](https://learn.microsoft.com/en-us/xbox/accessibility/xbox-accessibility-guidelines/105).

Keep three settings independent.

| Control | Options |
| --- | --- |
| Output | Auto, stereo, 5.1 or 7.1 where supported. Display the active layout and fall back safely. |
| Listening environment | Home theater, soundbar, speakers, headphones or laptop. Offer HRTF for headphones and LFE trim only when applicable. |
| Dynamic range | Wide for full transient contrast, Natural for everyday use, Night for lower peaks and more audible quiet details. |

Start the owner's listening tests with **Auto / Soundbar / Wide**, HRTF off and neutral LFE trim. Natural is the proposed general default. Small-speaker tuning belongs to the environment setting.

Wide playback dynamics preserve contrast between a slip and a storm. Adaptive HDR mixing is a separate technique. Trial a short, bounded reduction of competing ambience around strong events, then recover smoothly. Compare with a static mix at matched loudness. Reject audible pumping, disappearing rig feedback or a continuous wind bed that drives the whole mix down. The [Wwise HDR guide](https://www.audiokinetic.com/download/documents/Wwise_HDR_UserGuide_en.pdf) provides a reference for the technique.

### Starting points for listening tests

These are hypotheses for the Wide mix at a documented reference gain, not platform requirements or measured results. Use [ITU-R BS.1770](https://www.itu.int/rec/R-REC-BS.1770/en) loudness and true-peak metering. Measure each output render separately. LUFS does not specify acoustic volume in the room.

| Measurement | Trial value |
| --- | --- |
| Representative normal sailing sequence, integrated | About −24 LUFS |
| Quiet marina, short-term | −34 to −29 LUFS |
| Active sailing, short-term | −27 to −21 LUFS |
| Severe weather, short-term | −21 to −17 LUFS |
| Final true peak, including downmixes | At most −1 dBTP |
| Loudness range over the same mixed-weather route | Wide 12–18 LU, Night 5–8 LU |

Do not normalize individual scenes to these numbers. Preserve transitions and adjust by ear after matching comparison levels. Document changes and reasons in the future listening report.
