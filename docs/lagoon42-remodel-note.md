# Lagoon 42: pulled from the release, remodel to follow

On Dec 4 2026 Bean pulled the Lagoon 42 from the Dec 11 release: she "does not look very good". She gets a full remodel
and build after the release. That is all he has said about what looks wrong. **Before the remodel starts we need his
photos and notes**: which views, which parts (hulls, saloon, rig, sails, materials, the light copy), and what he
compared her against. This page doesn't guess at them.

## What changed for the release

These changes are in `Source/` only. No assets, physics, generators or data were deleted.

- **Menus.** No menu offers her, in any build. The Boat screen's strip skips her, and so does the in-game boat row.
  `SailCatalog::IsWithdrawnBoat` decides this, and today only the Lagoon is withdrawn.
- **Saved sessions.** A saved or carried-over session with her (`FSailSessionConfig::Boat`) sails the J/22.
- **What still works.** The dev args still sail her for the remodel and the tests: `-SailingBoat=Lagoon`,
  `-SailingShowroom=<type>`, `scripts/polar.sh --boat "Lagoon 42"`. Her physics (`Lagoon42()` in `Fleet.cpp`), her
  fleet model and her tests are unchanged.
- **Already hidden.** The slice build (`bSliceBuild`, `friday.ps1`) never listed her (`SailCatalog::InSliceBoat`).
  Nothing in the career, the AI traffic fleets, the marina's neighbours, the prologue or the lessons uses her.

To bring her back, take her out of `IsWithdrawnBoat` and the matching check in `UITests.cpp`
(`SailingSim.UI.SessionFlow`).

## What the remodel can reuse

- **The rebuild's generators, slices 0 to 11 (PR #831), in `Tools/shipkit/lagoon42/`:**
  - the size card and its check: `specs_lagoon42.json`, `lagoon42_check.py`;
  - the hulls, solved to the game's 15.5 t: `hull_lagoon42.py`, `lines_lagoon42.json`;
  - the bridge deck, cockpit with the raised port helm, saloon and walk map, and the appendages: `bridgedeck_`,
    `cockpit_`, `saloon_` and `appendages_lagoon42`;
  - the rig and sails: `rig_lagoon42`, `sails_lagoon42`;
  - textures and wear, the light copy, renders, the photo match and the reference pack: `refs.json` and
    `match_two_canoes`.
  - Write-ups: `docs/lagoon42-1` to `docs/lagoon42-12`.
- **Her physics on the rebuilt shape, slice 12 (#856, `docs/lagoon42-13`):**
  - `physics_inl_lagoon42.py` writes `Source/SailingPhysics/Private/Lagoon42HullData.inl`: 61 sections a hull,
    keels, rudders, saildrives, rig, sails and the helm's eye.
  - `Fleet.cpp` `Lagoon42()` builds her from it, including the freewheeling-propeller drag
    (`FEngineDef::SailingDragCdA`).
  - Tests: `SailingSim.Physics.L42*`.
- **The fleet model on those hulls:** `Content/Boats/Lagoon42` (`build_fleet.py`). Its forestay goes down to the
  rebuild's tack, and its self-tacking track is at the rebuild's x 0.62.
- **The rebuild's sockets:** `rig_lagoon42.sockets()`, slice 6 onward. The import (the old slice 13) never ran.

## Parked work, to pick up with the remodel

- **PR #886, a draft:**
  - `FIronsGuard`, a Lagoon-only crew technique out of irons (`docs/lagoon-irons/`);
  - the keel foil's balance point back at +0.3, which brings back her 16 kn reference tack.
  - It isn't hooked into the game yet: that was to follow the perf thread's #885.
- **The irons physics fix, planned for Dec 18:**
  - her hulls' side area, about 6.3 m² a station against 2 today;
  - her balance;
  - a low-speed trimmer technique.
  - Measurements are in `docs/lagoon-irons/README.md` on #886's branch.
- **The crew's helm and the cockpit camera** still sit at the old fleet model's starboard station. The rebuild's helm is
  raised to port, with the eye at (-2.36, -2.40, 3.20), and they move with the hero import.
