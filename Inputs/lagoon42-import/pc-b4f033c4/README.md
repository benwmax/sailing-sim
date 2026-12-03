# Lagoon 42 cockpit fix check: #870 at b4f033c4 on the PC (Dec 3 2026, 01:05-01:09 local)

**Source:**
- b4f033c41 "the cockpit eye clears the hard top over the helm hatch", checked out in the PC's Lagoon worktree, on top of the pushed 2abce266d (4 files, +21/-2).
- No push.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 warnings, 0 errors |
| `SailingSim.Visual.Lagoon42HeroMesh` | passes |
| `SailingSim.Visual.MultihullCrewSeat` | passes |

**Stills:** uncooked, Ultra, 1920x1080, `-SailingBoat=Lagoon42 -SailingCockpit -SailingShowCrew=1`, Lake launch 1, 10 kn, close-hauled starboard.

## Does the view look forward over the roof? Partly: the eye is above the roof now

**`l42c-cockpit-asis.webp`:**
- **Before** (`../pc-da3ff48b/pair-cockpit.webp`): the camera sat under the hard top and the frame was its curved underside.
- **Now:** the eye is just above the roof's level, looking forward and across it. The top of the roof runs to the mast foot, with the jib, the sky and the lake to port beyond it. So the horizon, the jib and the water ahead are visible.
- **Still in the way:** the lower 40% of the frame is a large grey curved surface close to the eye, the rim of the helm hatch or the roof's edge right in front of the camera. The roof's top also fills the middle of the frame, so the view ahead is over a lot of roof. A helmsman standing at the port wheel would see the bow and the water ahead past the roof's edge. Here the line of sight is about level with the roof top.

**`l42c-cockpit-yaw-30.webp`:**
- `-SailingCamYaw=-30` changes nothing in the cockpit view: the frame is the same apart from motion, a mean pixel difference of 1.8 of 255.
- The cockpit view doesn't read the mounted cameras' yaw. A look toward the port bow would need its own argument, or a check with the photo camera.
