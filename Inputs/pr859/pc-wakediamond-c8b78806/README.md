# #859 wake diamond on the PC, from the Mac's args (Dec 1 2026)

**Build:** packaged Development `Packaged\Windows-pr859-c8b78806` (PR head c8b78806). The Mac ran uncooked.

**Args:** the Mac's `../mac-wakediamond-c8b78806/args.txt`, unchanged. See `args.txt` for each exact command line.
- Comm, Gulf launch 2, 14 kn, TWA 100 held, 14:00, seed 1, `-benchmark -fps=60`, photo at 20 s, 1920x1080, 100% screen percentage, crew off.
- `-SailingQuality=High` and `Medium`.
- Cameras: ahead0 `45,0,7,180,-12` and ahead30 `40,23,7,210,-12`.
- Classic adds `-SailingClassicWakeGrid`.

**Files:**
- Eight stills, `comm-<camera>-<tier>-<classic|fixed>.webp`.
- Four compares, `compare-<camera>-<tier>-classic-left-fixed-right.webp`, in the Mac's layout: 960x540 halves with an 8 px gap.

**Runs:** all eight exited 0 and Bean's Saved was restored (7B5CA7BE). `results.txt` has the status lines. The only log errors are the frame-0 origin-precision ensure every run on this PC logs.

## What the PC shows

On the PC the classic grid has artifacts that the Mac's classic frames don't show, and the fix removes them on both tiers:

- **ahead0 High:**
  - Classic has a dark, mottled patch with jagged, faceted edges off the starboard bow, right of the stem.
  - Fixed has none. The water there is the smooth deep blue of the Mac's frames.
- **ahead0 Medium:**
  - Classic has a flat white foam sheet out from both bows, like a plane lying on the water.
  - Fixed has only a thin line of foam at the stem and waterline, as on the Mac.
- **ahead30 Medium:**
  - Classic has the same flat white sheet along the waterline aft of amidships.
  - Fixed has none.
- **ahead30 High:**
  - Classic and fixed are close. Both have the brown-gold speckle in the reflection under the hull.
  - Fixed has a cleaner waterline at the stem.

Against the Mac, the PC's fixed frames match the Mac's fixed frames closely: the same sea, ship pose and shadows, and the same angular rigging shadows on the water at the right edge, which are in both versions on both machines.

**One difference that isn't the wake:** the PC's packaged frames show the photo-mode key hint ("Fly: WASD fly, ...") and the speed at the bottom left, despite `-SailingNoHud`. The Mac's uncooked frames don't.
