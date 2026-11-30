# PR #858 (frigate shadows) at a129e800 on the PC, Nov 30 2026

Fresh worktree `D:\dev\ss-fix-wt\pr858-a129e800` (detached, LFS pulled, crew junction).

- **MSVC build: Succeeded, 0 project warnings, 0 errors.**
- **Tests:** `SailingSim.ShipOutside` 5/5 and `SailingSim.ShipWalk` 8/8, all clean, no warnings (`test-*.json`).
- **Dev package** `Packaged\Windows-pr858-a129e800`, warmed.

## Stills from her helm (3840x2160 Ultra, `-SailingBoat=Comm`, Gulf launch 2, 12 kn, demo TWA 90, `-SailingCapture=HelmEye`, no HUD)

- **17:00** (`pr858-helm-h17`, `crop-h17-deck-shadows`): low warm sun along the spar deck; the gun carriages and rails cast
  only faint, short shadows and the deck reads fairly evenly lit.
- **21:00** (`pr858-helm-h21`, `crop-h21-deck-lanterns`): night sky with stars; **lantern light falls in warm pools on the
  guns, rails and mainmast** while the open deck between stays dark. The wheel right in front of the camera is lit very
  brightly, presumably by a lantern at the helm.
- **Framing caveat (not #858's):** the HelmEye camera still sits inside the ship's wheel (as on #853), so the wheel's
  spokes fill the left half of both stills; the deck is read through the gap. A photo-mode camera beside the wheel
  would frame the deck better.

## fps (4K Ultra at 100%, 20 s, 15:00, `-SailingBenchTrace`; `fps-bench-lines.txt`)

| View | avg fps | p99 ms | max ms |
|---|---|---|---|
| Helm eye (`-SailingCapture=HelmEye`) | **47.7** | 24.28 | 27.17 |
| Gun deck (`-SailingWalkAt=Gun,-19,0,0`, the frigate-perf view) | **48.8** | 27.21 | 33.71 |
