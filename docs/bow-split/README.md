# Bow split (Christmas V1 boat-water pass, PC)

Bean, Dec 16 2026: AAA boat-water visuals come first for the private beta; visual polish wins over strict realism
where they conflict. This is the PC's first pass at the bow, on the CPU side only. It changes no material and does not
touch the wake grid: the Mac is the single writer for both.

What changes (all behind `sailing.BowSplit`, default 1, and `-SailingClassicBowSplit`; it needs the bow crash kit on):

- **The split at the stem** (`UpdateBowWave`, `Sailing::StemCleft`): the curl's first rows climb her stem and a trough
  sits just outboard of them, so the water visibly parts at the cutwater. Its strength (`BowSplitStrength`) follows
  her hull Froude number (from 0.15, full by 0.38), how deep her stem is buried now, and the slam pulse.
- **Curls peeling down both shoulders** (`BowSplitPeel`): the bow wave 4 tongue overturns from a hull Froude number of
  0.24 (bow wave 4's own peel starts at 0.38), more with the stem buried and in a slam. Bow wave 4's peel is the floor.
- **A slam's crest travelling aft** (`FSlamTrail`): each hull keeps the last 1.6 s of its slam pulse; a station `Aft`
  metres aft of the stem shows the pulse from `Aft / max(speed, 1.5 m/s)` seconds ago, halved by 3 m aft.
- **Heel** (`BowSplitSideGain`, `BowSplitHeelK`): from 4 deg, full by 12, the lee side's curl and spray go to 1.5x and
  the windward side's to 0.4x (the bow crash kit's 1.3 / 0.6). In `UpdateSpray` the peel's lee share goes to 85% and the
  wings' drop count takes the same gain.
- **Windblown fine mist** (`BowMistPerSecond`): at a hull Froude number past 0.2 and 6 m/s of apparent wind, up to 14 small
  faint mist quads a second (High's pool size) leave the curl's lip; the droplet step carries them downwind. They count
  against the bow crash kit's pool share and stay small (0.25-0.5 m x the hull's size), so they don't hide the helm.

**Medium bow spray** (off by default until Bean picks it: `sailing.MediumBowSpray`, `-SailingMediumBowSpray=1`): Medium drew
no boat spray (its only pool was the smoking sea's). With it on, Medium gets a 300-quad pool (`kMediumBowPool`, a quarter of
High's 1,200, so every count scales by 0.25) and runs the spray step for the player's boat only: the peel, wings, slams,
green water and the mist above. No material change (M_Spray already draws on Medium).

Calm and the slip stay quiet: below a hull Froude number of 0.08 (about 1.2 kn on a J/22) nothing above does anything,
a slam or a buried stem included, and the curl itself is not drawn under 1.5 m/s.

Test: `SailingSim.Visual.BowSplit.*` (quiet, strength, heel, slam trail).

Impact timing (pass 2, `BowImpact.h`, `BowImpactSwitch.h`): a forward entry closing faster than 1 m/s throws its jet at the
contact (`BowImpactPromptShare`: all of it to 1 m/s, 45% from 2 m/s) and the rest of its drops, with the hard slam's
hanging mist, as the bow buries, `BowImpactDelaySeconds` later (0.35 x the flare's half-beam over the closing speed, 0.05 to
0.3 s), from the skin point in her body frame (`FBowCrashEvent::Body`), so it leaves where that part of her is by then. A bow
falling back after `FBowCrashEvent::DrySeconds` out of the water throws up to 1.6 times (`BowImpactReentryGain`). The
plunges wait in a per-boat `FBowPlungeQueue` (48 at most; a full queue throws at the contact as before) in
`BowCrashVisuals.cpp`. No new pool: the plunge's drops are the contact's, held. `sailing.BowImpact 0` or
`-SailingClassicBowImpact` compares; `SailingSim.Visual.BowImpact.*`.

Not in this pass (next): deck wash and runoff (`UpdateBoatWetness`, `UpdateDrips`), and anything needing M_BowWave, M_Spray or the wake grid (requests go to the Mac). `BowWave4Visuals.cpp` is the
foiler's struts and is unchanged.

Compare: matched captures with and without `-SailingClassicBowSplit` at bow, helm and chase, in calm water, chop and
`-SailingOceanGale`, on the J/22 and a catamaran, with frame times at matched resolution and screen percentage.
