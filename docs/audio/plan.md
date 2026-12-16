# Phased game audio implementation plan

[Research and decisions](README.md) · [Sources and generation](sources.md)

**Status: proposed. No phase has started.** Estimates are engineering and sound-design effort, excluding equipment availability and any licensing delays. Re-estimate after the first listening comparison.

| Phase | Depends on | Deliverable | Days |
| --- | --- | --- | ---: |
| A0 | Existing build | Baseline and verified output matrix | 1–2 |
| A1 | A0 | Spatial routing, perspectives and fallback | 3–5 |
| A2 | A0, coordinate with A1 | Cleared pilot library and generated variants | 3–5 |
| A3 | A1–A2 | J/22 water and wave response | 4–7 |
| A4 | A3 | Rig, sail and boat feedback, first listening milestone | 3–5 |
| A5 | A4 listening approval | Geographic soundscapes, weather and fleet | 3–5 |
| A6 | A5 | Dynamic mixes, controls and release checks | 3–5 |
| **Total** | | | **20–34** |

Surround verification and routing come before authoring the full library. Keep the current mix selectable during development for comparisons and fallback. Separate audio changes from sailing physics changes. When a needed signal is missing, expose read-only telemetry or document the approximation.

## Recommended calendar as of 16 December 2026

**Start A0 on Monday 18 January 2027**, provided the January build is stable and the Mac and Windows test slots are free. Start A1 after the baseline, provisionally 20 January. If release fixes are still active, move both to the first clear build window. These dates are recommendations, with no jobs booked.

The [project roadmap](https://github.com/benwmax/sailing-hub/blob/main/docs/roadmap.md) lists the 22 December slice, 8 January Steam page, 11 January Playtest and 15 January slice update. The internal 16 December handoff treats 22 December as a checkpoint and targets 8 January freeze, 12 January RC and tentative 15 January release. The schedules differ on publication. Protect the same build window under either plan.

| Window | Recommended scope |
| --- | --- |
| Through 15 January | Keep audio off the release path. Preserve build capacity for integration, performance regression checks, packaging and playtest fixes. |
| 18 January–5 February | Work on an isolated branch. Baseline first, then spatial routing and source auditions. Compare water changes only after verifying the current wave and wake interfaces. |
| 8 February demo milestone | Keep the demo on its proven mix. A0–A4 take 14–24 working days sequentially and leave little or no time for demo stabilization. |
| February before Next Fest | Target the Rush Creek comparison on the development branch. If test capacity is constrained, defer the listening decision. Keep the festival build stable through 1 March. |
| From 2 March | After pilot approval, budget 6–10 working days for A5–A6 plus regression time. Review readiness before the 29 March launch decision. Defer wider rollout if playtest or Early Access fixes take priority. |

## A0 — Establish a repeatable baseline

1. Record the current J/22 departure described below. Save build, boat, view, route, weather, current, time of day, traffic, control sequence and random seeds where available. Include idle, steady sailing and a storm stress case.
2. On Mac and Windows log the OS layout, Unreal device name, reported speaker map, sample rate and actual rendered channel count. Test one speaker at a time with labelled signals at low level. Confirm side versus rear order, center, LFE and polarity. Record missing equipment as unverified.
3. Capture the final mix and available stems. Measure integrated and short-term loudness, true peak, channel levels, voice count, audio thread cost, memory, stream stalls and underruns. Compare packaged playback with editor playback. Use [Audio Insights](https://dev.epicgames.com/documentation/unreal-engine/routing-mixing-in-metering-with-audio-insights-in-unreal-engine) where available in the installed engine.
4. Listen for loop recurrence, pitch steps, noise buildup, missing cues and viewpoint discontinuities. Agree per-platform voice, CPU and memory limits from the baseline before adding layers.

**Exit evidence** — A repeatable scenario, captures, output matrix, named performance budgets and ranked listening issues. Channel captures can validate routing while physical speaker tests remain pending.

## A1 — Spatial scene and signal routing

1. Keep physics sampling in [SailboatPawn](../../Source/SailingSim/Private/SailboatPawn.cpp). Pass a coherent snapshot of continuous parameters plus timestamped events to [SailingAudio](../../Source/SailingSim/Private/SailingAudio.cpp). Smooth continuous parameters on the audio side. Preserve short transients across frame-rate changes. Keep asset loading and simulation access off the audio render thread.
2. Extend the existing group mix with the category submixes in the [design](README.md). Route existing individual samples first. Split the mono synth into independently controllable groups as needed. Verify the master gain is applied once across synth, samples, signals, voice and traffic.
3. Define boat-local anchors for bow, port and starboard waterlines, stern, mast, main, jib and hardware. Use boat geometry and fitting data with documented fallback offsets. Keep shoreline and vessel emitters in world space. Limit panning jumps when the listener passes close to an anchor.
4. Apply the camera rules in the design. Test with existing sounds before replacing them. Keep the existing cue override, pack and procedural paths mutually exclusive for the same role. Test missing individual bands without losing the rest of the cue.
5. Detect output capabilities, expose the active layout and prototype stereo fallback and optional headphone HRTF. Verify layout changes on device reconnect. If switching requires reopening the device, document that behavior in settings.

**Exit evidence** — Rotate 360 degrees, tack, switch cameras, open the chart, seek a replay and re-center the world. A bow source stays at the bow, a marina source stays ashore, and no sound doubles, jumps in level or produces a false velocity burst. The stereo render retains all critical cues.

## A2 — Build a small, cleared library

1. Follow the [source workflow](sources.md). Prioritize close and distant bow flow, wake, lap, contact, spray, flutter, sail fill, a loaded line, ratchet and marina rigging. Track missing material explicitly.
2. Compare the existing synth, isolated recordings and hybrid versions at matched loudness. Start with several impact strengths and at least three distinct variants for frequent short events where available. Use a shuffled selection with cooldowns.
3. Prepare loops and one-shots through the [import pipeline](../../scripts/import_audio.py). Validate sample rate, channels, duration, bounds, licence records, loop flags, cooked availability and synth fallback. Test different offsets for unrelated layers and synchronized starts only where intentional.
4. Compare a long clean loop with a granular version for one water layer. Keep the simpler version unless listeners hear less repetition without added artifacts and the A0 budgets hold.

**Exit evidence** — A cue inventory linking each pilot sound to its intended position, physical driver, source, licence, processing history and fallback. Every imported candidate passes a cooked playback and seam check.

## A3 — Make water respond to the boat

1. Drive forward wash with water-relative velocity. Preserve direction for reverse travel. Where available, sample local horizontal flow at both sides and stern to capture yaw, heel, drift and orbital motion. Validate current subtraction exactly once. Keep mooring state independent of low speed.
2. Retain the existing 1, 3, 5 and 7 knot bands as a starting point. Smooth transitions and measure combined gain around hull speed. Blend restrained ambient water, bow cut, asymmetric side wash and trailing turbulence. Avoid correlated copies across channels.
3. Compare existing strip slam pulses with visible contacts first. Reuse them where reliable and avoid counting the same impact twice. At uncovered contact points track hull clearance relative to the simulated surface over time. Trigger entry on a dry-to-wet crossing with sufficient closing speed. Use hysteresis, minimum intervals and nearby-event merging. Reset histories on teleports. Keep small continuous laps separate from hard impacts.
4. Scale the transient, body resonance and spray tail independently. Include passing wakes where represented in the water query. If a visual wake has no corresponding query, log that gap and evaluate a separate encounter event before approximating it from wind.
5. Compare flat water and steep chop at five knots, a stationary boat in current, a boat drifting with current, sideways drift, reverse and wake encounters. Test at multiple frame rates.

**Exit evidence** — A passive drift produces little forward wash. A stationary hull in flowing water still makes sound. Comparable flow produces comparable wash across currents. Visible entries produce one coherent contact each, with no impact on simple upward pitch. Confirm timing against synchronized picture and telemetry.

## A4 — Sails, rig and first listening milestone

1. Track main and jib flow separately. Smooth strip fractions with distinct onset and release. Trigger fill once after sustained luff and reattachment. Keep normal attached flow quiet.
2. Preserve player-only winch feedback and silence for crew micro-trims. Separate sheet movement and direction per control. Drive clicks by accumulated travel and friction by movement and load. Avoid a duplicated click where slow events transition to the ratchet loop. Position sounds at the working fitting.
3. Use apparent wind at the boat. Audit whether shelter is already included before applying attenuation again. Distinguish broad airflow, gusts and brief stay resonance. Tie dock sounds to line load, surge or fender contact where available.
4. Tune the pilot balance before adding more content. Test soft luff, head to wind, repeated tacks, easing, reefing where supported and steady sailing. Ask listeners to identify luff onset, fill, trim direction and vessel approach without watching instruments.

### First milestone — Rush Creek departure

Use a J/22 in a moderate afternoon breeze. Begin tied up among distant halyards and birds. Depart, fill the sails, accelerate through the wash bands, tack, cross a passing wake and settle onto a steady course. Include several minutes with no scripted activity. Repeat with the camera facing aft and from chase view.

Compare the original and candidate at matched integrated loudness, preserving internal dynamics. Randomize playback order. Record cue recognition, location, realism, comfort, distracting repetitions and preference separately. Repeat on the owner's soundbar, headphones and available discrete speakers.

**Decision to expand** — Proceed when listeners can follow the maneuver by ear, the candidate improves comfort or realism without reducing cue recognition, and the A0 budgets hold. If results are mixed, isolate routing, recordings and event logic in separate comparisons before expanding.

## A5 — Environment, weather and fleet

1. Build place profiles for Rush Creek, open Lake Ray Hubbard, a sheltered cove, Galveston Bay, ship channels and the Gulf. Use local shore type and exposure for break sounds. Keep freshwater chop distinct from coastal swell. Fade profiles across boundaries.
2. Extend the existing lake shore voices for birds, cicadas, crickets and frogs. Schedule geographically appropriate wildlife with time, weather, distance, variant history and quiet intervals. Keep individual birds separate from continuous beds. Compare midday, dusk, night and post-storm conditions.
3. Preserve directional traffic motion, distinguish nearby engines from distant machinery and give navigation signals priority. Test approaching, overtaking and receding vessels in dense traffic.
4. Split rain on water, deck and sails. Localize approaching weather, preserve lightning-to-thunder delay and taper residual dripping. Check gusts and thunder against active sail cues.
5. Map anchors, hull resonances and hardware to other boat families. Verify fitted equipment exists before triggering it. Cap distant voices by audibility and priority, retaining important signals and avoiding synchronized restarts after virtualization.

**Exit evidence** — Compare the same maneuver across boats and locations. Leave a marina until it falls silent, return, then cross a weather boundary. No abrupt swaps, inland surf, persistent offshore dock sounds or repeated bird clusters. Dense traffic stays within budget.

## A6 — Final dynamics, accessibility and validation

1. Balance category gains first. Compare static, gently adaptive and night mixes using the [trial targets](README.md). Test a small temporary reduction of ambience around major transients and signals. Tune recovery by ear. Preserve quiet passages and remove adaptive processing where it adds no benefit.
2. Meter the final render after layout conversion. Check low-frequency buildup, mono compatibility, center balance, loss of detail on small speakers and true peaks during combined thunder, traffic and sail fill. Compare LFE enabled, muted and absent. Keep all meaningful cues in the mains.
3. Implement independent output, environment, dynamics and category controls with persistence, reset and supported-device fallback. Verify mute, minimum and maximum settings across every path. Preserve existing user volume settings, mono mode and caption directions. Check mono takes precedence over HRTF.
4. Extend [audio automation](../../Source/SailingSimTests/Private/AudioTests.cpp) for manifest coverage, partial packs, finite bounded gains, fades, repeat suppression, threshold chatter, event counts, listener resets and fallback. Pair headless logic checks with audible packaged tests on Mac and Windows.
5. Repeat the baseline route and worst-case fleet storm. Log peak voices, CPU, memory, stalls and underruns against A0. Reduce inaudible layers before sacrificing sailing feedback. Run a 60–90 minute uninterrupted sail at a fixed comfortable volume and record timestamps for fatigue, repetition and any urge to turn down a category.

### Playback acceptance matrix

| Playback path | Required check |
| --- | --- |
| Discrete 7.1 | Identify all channels, distinguish sides from rears and track a passing vessel through the rear field. |
| Discrete 5.1 | Confirm side/rear information survives layout conversion and no essential cue requires LFE. |
| Owner's virtual surround soundbar and sub | Test the actual exposed layout with HRTF off. Compare Wide and Natural for bass buildup, stable image and long-session comfort. |
| Stereo speakers | Verify pan continuity, mono fold-down and absence of phase cancellation or major loudness shifts. |
| Headphones | Compare stereo and a single HRTF pass. Check front/back confusion, near-ear harshness and fatigue during camera turns. |
| Laptop | Identify luff, sheet movement, passing traffic and weather without relying on deep bass. |

**Release evidence** — Save build and device identifiers, active channels, settings, captures, loudness and peak readings, performance deltas, listening notes and open failures. Record pass, fail or unverified for each platform and layout. Soundbar emulation alone cannot sign off discrete surround. Resolve clipping, lost cues, audible seams, unsupported asset rights and performance regressions before closing the work.
