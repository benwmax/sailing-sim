# PR #830 (Hobie 16 rebuild) at 7353ba53 on the PC: build, import, tests, stills, and the content push (Nov 29 2026)

Worktree `D:\dev\ss-fix-wt\hobie16-006967a0`, detached at 7353ba53 (006967a0 + the C4459 fix: TillerBarPose's locals
Bar-prefixed), LFS pulled, crew junction to the main MetaHumans.

1. **MSVC build: Succeeded, 0 project warnings, 0 errors** (006967a0 failed on C4459; 7353ba53 builds).
2. **`make-hobie16-hero.ps1`: exit 0**, the Blender build and cut, then the import to `/Game/Boats/Hobie16Hero`
   (`make-hobie16-hero.txt`, `imported-lines.txt`). Seven parts imported (Hull 18 sockets Nanite, Mast 4 sockets,
   Boom 2, Rudder 3, RudderBlade, TillerBar, Car), no Python errors, no missing MI_Boat_ (so make_materials.py wasn't run):
   `Hobie16Hero: LOA 5.040 beam 2.410 hull bottom -0.331 blade tip -0.748; canoe 0.2951 m^3 at (-0.369, 0.000, -0.090)
   (build 0.2951)`, **as expected**.
3. **Tests: all pass, 0 failed, 0 not run** (`tests.txt`):

| Filter | tests | clean | with warnings |
|---|---|---|---|
| Visual.Hobie16HeroMesh / FleetMesh / HullClip / MultihullCrewSeat / CrewHullClearance | 1 each | 1 each | 0 |
| Visual.RigClearance / SheetClearance | 1 each | 0 | 1 each (the PC's missing audio samples) |
| Visual | 112 | 109 | 3 |
| Smoke | 38 | 37 | 1 |
| Fleet | 19 | 10 | 9 (HTTP-probe timeouts in the long polars) |
| World | 9 | 2 | 7 |
| Lake | 19 | 18 | 1 |
| Physics.PolarGate | 1 | 1 | 0 |
| Skin / ShipWalk / Drills | 10 / 8 / 10 | all | 0 |

   Every warning is one main 8768dacc carries on this PC too: the audio samples aren't imported here, optional terrain
   bakes (`*.detail`, `TexasCoast.height`) aren't on the PC, HTTP-probe timeouts, and J22HeroMesh's volume and buoyancy
   note (word for word as on main). None names the Hobie.
4. **Stills** (`stills/`, 1920-wide WebP of 4K Ultra; `args.txt`): Development package `Packaged\Windows-pr830-7353ba53-hero`,
   lake launch 1, `-SailingBoat=Hobie -SailingWind=10 -SailingTWA=90 -SailingHoldTWA=90`, demo, 14:00, crew off; each with
   the rebuilt model and with `-SailingClassicHobie16`.
   - `h16-chase-hero` / `-classic`: the chase view, both hulls, platform, rig and the 1288 sails.
   - `h16-stern-*` (CamDist 4.5, CamYaw 0 = astern, pitch -38) and `h16-stern180-*` (yaw 180): **these missed the brief**.
     From 4.5 m astern the mainsail fills the left half and only one hull's stern shows, so the rudders, crossbar and car
     aren't framed. A reshoot needs the camera lower and further aft, or `-SailingCamTarget` on the crossbar. Offered.
5. **Content pushed on Bean's "push 830":** the seven `Content/Boats/Hobie16Hero/*.uasset` (LFS, 4.2 MB uploaded) as one
   commit **6660505e** on top of 7353ba53, pushed to `claude/project-thread-nbza1s` as a fast-forward (the branch was still at
   7353ba53; no force). Nothing else in it.
