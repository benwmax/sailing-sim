# PR #853 (frigate release 1: no crew on her, the set sails' shape) at 32d8ff29 on the PC, Nov 29 2026

Read-only: the reused worktree detached at 32d8ff29 (parent main 8768dacc), LFS pulled.

- **MSVC build:** Succeeded, 0 project warnings, 0 errors.
- **Full SailingSim suite:** 484 tests (main 482 + `ShipRig.SetShape`, `Smoke.ShowCrewShip`): **484 pass, 0 failed** (445
  clean, 39 with warnings), 153 min (`test-report.json`). The warnings are main's 37 plus 3 more HTTP-probe timeouts
  (BluebonnetUpwind, LeewayAndWeatherHelm, WakeGridShip), which come and go with the PC's connection; none new from the code.
- **`SailingSim.Smoke.ShowCrew`:** 2 tests (ShowCrew, ShowCrewShip), both pass; ShowCrew carries main's usual warning
  (the audio samples aren't on the PC) (`showcrew-report.json`).
- **Package:** `Packaged\Windows-pr853-32d8ff29` (Development), warmed.

## Stills (4K Ultra at 100%, Gulf launch 2, 12 kn, 15:00, demo at TWA 90; `stills/`, 1920-wide WebP; args in `args.txt`)

| Still | What | Read |
|---|---|---|
| `comm-sailing-wide` | CamDist 120, yaw 140, pitch -8 | She sails, sails set and drawing. **Her shadow on the water ends in hard straight edges** (a box with square corners running toward the camera): looks like a shadow range or cascade cut, worth a look |
| `comm-deck` | CamDist 60 | Deck, guns and rigging from above |
| `comm-helm-eye` | `-SailingCapture=HelmEye` | **The helm-eye camera sits inside the ship's wheel**: the wheel's spokes fill the left half. The J/22 eye height and offset don't suit her helm |
| `comm-crew-on` | CamDist 60, **`-SailingShowCrew=1`** | **No crew figures on her**: the log says `Crew figures hidden (8)` with Show crew on, and none are visible on deck |

20 s bench on each: 44.8 fps with crew on (`bench-lines.txt`).
