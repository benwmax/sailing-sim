# Lagoon 42 cockpit recheck: #870 at 1ca26bb1 on the PC (Dec 3 2026, 02:18-02:20 local)

**Source:** 1ca26bb14 "the cockpit eye at a standing helm's height over the hatch", checked out in the PC's Lagoon worktree (2 files, +6/-4 since b4f033c4). No push.

- **MSVC build:** clean.
- **`SailingSim.Visual.Lagoon42HeroMesh`:** passes.

**Still** (`l42d-cockpit-asis.webp`): uncooked, Ultra, 1920x1080, `-SailingBoat=Lagoon42 -SailingCockpit -SailingShowCrew=1`, Lake launch 1, 10 kn, close-hauled starboard. `before-b4f033c4.webp` is the previous round's frame from the same seat.

## How much of the frame the hatch rim or roof edge still fills

- **Hatch rim / roof edge:** now only a grey band along the bottom, about **13-15% of the frame height** (the last 100 or so of 720 rows). At b4f033c4 it was about 40%.
- **The roof's top surface:** the eye is now well above it, looking down and forward across it. The pale roof top fills most of the middle and right of the frame, from about 30% down to the rim band, so about half the frame.
- **Beyond the roof:** the mast foot, the jib and the boom track sit at its far edge. The lake, the far shore and the horizon fill the upper-left quarter.
- **Reading:** the view now looks forward over the roof as a standing helm's would. The roof itself is still the largest thing in view: the bows and the water just ahead of them stay hidden behind it.
