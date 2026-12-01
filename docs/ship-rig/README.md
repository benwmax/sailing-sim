# A ship's rig on the model

The frigate *Commonwealth*'s yards brace and hoist, her spanker's boom and gaff swing, and each sail shows set, clewed up
or furled, following the physics (`docs/frigate-physics/`). The model's parts come from the build (`docs/shipkit-3`,
`docs/shipkit-5`): one mesh per spar and per sail state, all in the ship's frame.

## The table

`Tools/shipkit/frigate/rig_table.py <build dir> Source/SailingPhysics/Private/CommonwealthRigData.inl` turns the build's
`rig.json` and `sails.json` into the table the game reads (`ShipRig.h`, `CommonwealthRig()`). Edit the build or the script,
never the `.inl`. For each moving spar: its pivot and axis, how far it lowers, its brace limits (hoisted, and by hoist for
the yards that lower), how far its truss or parrel lets it come forward as it braces (hoisted and lowered), and what
turns it. For each sail: the spar it rides on, its objects (`Head` in every state, then one of `Set`, `Clewed`,
`Furled`), the plane its `Set` is mirrored about for the starboard tack, and its yard's limits and ease with it set.

The eleven square sails are the physics' (`FSquareRig::Sails`) in the same order. Spars with no sail of their own: the
crossjack braces with the mizzen topsail above it, the spanker's boom and gaff go with the main boom, the spritsail yard
stays square.

## The pose

`FShipRigPose::Update` takes the physics' state (`FShipRigInput`: each yard's angle, how much of each sail is out, which
are asked furled, the boom, the fore-and-aft sails' share set and side):

- A yard turns by the physics' angle, the model's way round (the physics' + is the starboard arm forward, the model's +
  the starboard arm aft), held inside the rigging's limits at its hoist and, with its sail set, the sail's. It comes
  forward by its ease table at that angle, then turns.
- A sail shows `Set` from half out, `Furled` when it is asked furled and in, and `Clewed` between (being clewed up or
  set, or loosed and waiting on its yard).
- A topsail, topgallant or royal asked furled is clewed up first; then its yard comes down its mast (30 s for the whole
  travel, braced nearly square by the lowered limits) and the sail shows furled on it. Loosed, the yard goes back up.
- The headsails, staysails and spanker are modelled on the port tack (lying to starboard); on the starboard tack the
  `Set` is mirrored about the plane through its stay (the gaff's for the spanker). They show `Clewed` while coming down
  and `Furled` when down.
- The boom and gaff turn with the physics' boom angle (+ to starboard in the physics, + to port in the model).

## In the game

`ShipModelVisuals.cpp`: when the boat is built, a ship with a rig (`ShipRigFor` her config name) binds her parts: a mesh
already on the boat named `SM_Frigate_<object>` (or its `_Light` twin) is used where it is, the rest are loaded from
`/Game/Boats/Frigate/Outside/` when they are in the project. Each frame after the physics, each part is put at its rest
transform moved by its spar's motion (a sail after its mirror), and only the sail's shown state is visible. A part is
moved only when its transform changes, so still spars keep their cached shadows.

## The set sail's shape

A square sail's `Set` is one rigid mesh, modelled with the yards square and the wind aft. `FShipRigPose::SetMotion` draws
it as the rig has it, as a rotation after a scale along the ship's axes (no shear, so the component transform holds it
exactly); the table's sails carry what it needs from sails.json (`rig_table.py`: the yard the clews sheet to, the
starboard clew in its yard's frame, the depth and the reef bands).

- **The foot to the yard below.** Braced, a topsail, topgallant or royal turned rigidly with its own yard left its clews up
  to 1.4 m from the yard below at 30 deg (the lower yards come forward on their trusses much further than the topsail
  yards on their parrels, and the masts' heads stand apart). Now the mean of the two clews' gaps is closed: down the mast by
  shortening (or stretching, up to 10%) the sail from its head, fore and aft by swinging it about its head's line (the
  head stays on its yard exactly). Left: the gap sideways (0.1-0.2 m braced: swinging the sail about a fore-and-aft line
  would lift a head yardarm off its yard as much) and the twist where a yard is held braced less than the one below by
  its own limits (the fore topsail at 27 deg over the fore yard at 30: 0.66 m at each clew, one forward, one aft). Square,
  the clews are at the yard below exactly, as before. A course's clews go to the ship's side and are left as they were.
- **Reefs.** A topsail or topgallant is reefed as the ship does it: its yard comes down its mast by the band's depth
  (`Reefs[n - 1]` of the depth, at the hoist's pace), and the foot drawn to the yard below shortens the sail by that much.
  A reefed set sail's yard keeps its set limits (the limits by hoist are a lowered yard's among the rigging; the physics
  braces a reefed topsail as sharp as a whole one). A course's band is taken up at its head over `ReefSeconds` (20 s): the
  sail is shortened from the yard and its foot rises. The cloth over the band is drawn squeezed into the shortened sail,
  not rolled on the yard (the model has no reefed objects). A topgallant set over a reefed topsail would need stretching
  past 10% and is left short of its yard (the sail plans take the topgallants in first).
- **Aback.** A set sail whose physics strip reads `ESailFlow::Backed` (heaving to, caught aback in a tack) turns its belly
  through flat over `AbackSeconds` (2.5 s) to lie aft, `AbackBelly` (0.35) of the drawing belly's depth, against its mast
  and rigging (a negative scale along the ship's X about the yard). Filling again it comes back the same way. The headsails,
  staysails and spanker have no backed look yet.

## No crew on her

Bean, Nov 28 2026: the frigate draws no crew in any setting (not needed for the release). `ASailboatPawn::CrewShown` is
false for a square-rigged ship whatever Settings > Show crew or `-SailingShowCrew` says, the player's or an AI's or the
ghost. Her watch's eight figures (`ShipWatchCount`, placed at their stations by `CrewPlacement`'s ship branch) are still
built and posed hidden, as any boat's are with Show crew off (the cockpit view reads the helm's head), so the placement
tests keep holding their stations; `SailingSim.Smoke.ShowCrewShip` holds that none is drawn.

## Tests

`SailingSim.ShipRig.Table`, `.Motion`, `.Pose`, `.SetShape` (`Source/SailingSimTests/Private/ShipRigTests.cpp`);
`SailingSim.Visual.ShipWatch.Deck`, `.Stations` (`ShipWatchTests.cpp`).

The fleet's per-boat checks run on her too (frigate wiring 11): the hull clip map, the chase camera rigs and mounts, the
capture mounts (her helm eye is on her quarterdeck, so its ceiling is her sheer plus a man's height), the spinnaker and jib
head rules, and the crew checks (feet, hull clearance, spacing, standing feet) over her deck watch (`CrewFigureCount`: the
figures the game draws, her watch, not her 450). Still skipped until her model is in the game: the pawn-level rig clearance
checks (`SailingSim.Visual.RigClearance*`) and the MetaHuman cap (her watch are stand-ins).
