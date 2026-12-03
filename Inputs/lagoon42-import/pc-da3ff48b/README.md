# Lagoon 42 slice 13: PC follow-up and the push (Dec 2 2026, 23:10-23:30 local)

**Pushed** to `claude/project-thread-8xy0bl` (#870) on Bean's "push lagoon", once, no force: da3ff48b0..**2abce266d**
(a fast-forward; 10 LFS objects, 26 MB).

| Commit | What |
|---|---|
| d4929be14 | the PC hero import: `Content/Boats/Lagoon42Hero` (6 meshes) and `Inputs/lagoon42-import` (note, stills): `../pc-25cbef9/` |
| 1f12175fd | merge of the branch tip da3ff48b0 (4b0f5f05 the sheet to its box on the mast, da3ff48b the port helm), no conflict |
| 2abce266d | the classic fleet Lagoon re-imported from the branch's physics (`make-boat-models.ps1 -Parts fleet -Fleet Lagoon42`): `SM_Lagoon42_Hull`, `_Mast`, `_Boom`, `_Rudder` |

## Build and re-import

- **MSVC build:** clean (0 warnings) after the merge.
- **BoatExport:** canoe depth 0.858 m, displaced 14.753 m^3, centre of buoyancy (-0.197, 0, -0.303).
- **`build_fleet.py Lagoon42`:** LOA 12.790 m (physics 13.220), beam 7.680 (7.680), canoe 14.762 m^3 (14.753), CB (-0.194, 0, -0.304) (physics -0.197, 0, -0.303). Hull 354,609 triangles, 0 kit parts.
- **Licence:** `Content/Boats/Lagoon42/` is covered by the existing `Content/Boats/*` row.

## Tests

| Test | Before (pc-25cbef9) | Now |
|---|---|---|
| `Visual.FleetMesh` | **failed** (draft 1.270 against 1.377, canoe 15.414 against 14.753) | **passes** |
| `Visual.SheetClearance` | **failed** (jib sheet through the mast) | **passes**, with warnings: only missing `/Game/Audio/Samples/S_*` sounds, no clearance message |
| `Visual.Lagoon42HeroMesh` | passed | passes |
| `Visual.MultihullCrewSeat` | | passes |
| `Visual.CrewHullClearance` | | passes |
| `SailingSim.Visual.Crew` (16, all the feet tests) | | 16 pass |

## Stills (uncooked, Ultra, 1920x1080, Lake launch 1, 10 kn, TWA 60, crew shown; top hero, bottom classic)

- **`pair-beam.webp`:** `-SailingCapture=Chase -SailingCaptureBearing=90`, now broadside. The capture bearing is measured off the bow; `-SailingCamYaw` only turns the mounted views, which is why pc-25cbef9's beam view came out from astern.
- **`pair-stern-quarter.webp`** (bearing 150) and **`pair-bow-quarter.webp`** (bearing 40).
- **`pair-cockpit.webp`:** `-SailingCockpit -SailingShowCrew=1`, the port helm.
  - **The head sits under the roof, not up through the helm opening.** The hero's view fills with the hardtop's curved underside and its front lip, with water only at the left edge. It does not look forward over the roof.
  - The classic model's view, from the same seat, is over its flat cabin top past a winch.
  - The camera height or the opening's place in the hero needs a look.
