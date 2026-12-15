# The sheets' audit

`SailingSim.Visual.SheetClearance` is the RigClearance of the running lines. What it checks:

- **The lines:** every drawn sheet (working and lazy jib sheets, the mainsheet's tackle), their tails and the vang. No
  boat draws spinnaker sheets yet.
- **The boats and conditions:** all nine boats, on the eight points of sail RigClearance holds, and through a tack and
  a gybe, sampled every third of a second while the autopilot turns her.
- **What each line is checked against:**
  - the solid boat (hull, deck, cabin trunk, cockpit: `CrewInsideBoat`);
  - the lifelines;
  - the crew's flesh;
  - the standing rig (shrouds, stays, spreaders, the trapeze wire) and the mast.
- **What isn't checked:** a few centimetres at each end of a line, where it meets its block, the clew or a hand.

A single sheet centreline sample deeper than the rope radius plus 1.5 cm inside the boat fails the audit.
The check excludes the first and last 6 cm along the chord at the fittings. The test also compares the
length along each drawn line with the straight distance between its ends. It lists detours above 1.4 times
that distance plus 10 cm. This flags spikes even when the entire rope clears the hull.

The following fail when they occur in more than two samples of a boat for the same line type.

- a drawn length greater than twice the straight distance plus 10 cm
- a vang more than 10 cm into the boat and over 40 cm from its fittings
- a sheet through a wire or the mast, away from both its ends
- a sheet more than 4 cm into a sailor, away from a hand holding it and off the deck. A line on the deck or the cockpit
  floor under a sailor is sat or lain on, which is realistic.

## How sheets drape

The sailing model limits the sail angles from sheet trim. The player's boat lays its ropes with the rope lay and rope
physics (docs/rope-lay, docs/rope-sim). AI boats, ghosts and `-SailingClassicRopes` use the classic lay, which draws a
parabola between fittings, with sag from slack and gravity in the boat frame. In the classic lay (`UpdateModelRig`), each ring
gets enough vertical lift to clear the deck, roof, cockpit or net by the rope radius plus 1 mm.
The solver interpolates lift between supports so the rope keeps its free sag between them.
It checks the straight spans between rings against the boat, crew and lifelines, resolving the
deepest contact on each span before bridging again. The fittings stay fixed.

This audit samples the player's boat, so it checks the rope lay; the classic lay's bridging (ported Dec 15 from
`codex/sheet-hull-clearance` 01036d175, written against an older main) is not exercised by it.

The audit uses the boat's simplified collision surfaces and the centreline before camera widening.
It can miss shallow intersections, individual pieces of deck hardware and contacts between samples.

## What it found on main (b236e158), and the fixes

| boat | contact | fix |
| --- | --- | --- |
| Catalina 30 | the lazy jib sheet through the mast through a tack | `UpdateModelRig`: the lazy sheet goes over the cabin top forward of the mast (`LazySheetVia`) only while the clew is forward of it too. An overlapping genoa's clew is aft of the mast during a tack; the sheet then crosses the cabin top aft of the mast, at the via's height, level with the clew. Mast: 3 samples down to 1. |
| Catalina 22 | the mainsheet's tackle through the helm's back through a tack (spine 4 cm, 5 samples) | `CrewPlacement`: her helm crosses forward of the tackle, which runs from the boom's end (`MainLuffX` less the foot) down to the transom. Before, they crossed at the tiller's end, under the tackle. |
| Sunfish | the mainsheet tail across the sailor's back while ducking under her boom | **done** (docs/sunfish-duck/): her sailor now stoops and kneels lower under the boom. |
| Maxi 100 | a lazy jib sheet under two seated crew in the gybe | on the deck under them: sat on, listed |
| Catalina 22 | the mainsheet against the top lifeline, close-hauled in a breeze | a sheet rubbing a lifeline: listed |
| every boat | sheets 2–7 cm "into" the deck and cabin top | lines lying on a surface (the drape): listed |

The test's stand-in mast starts at the sheer, so the Lagoon's vang foot, on her coachroof's mast step, read as mid-mast.
The vang isn't checked against the mast it's fixed to.

After the fixes: 0 failures, 48 kinds of contact listed. `SailingSim.Visual.RigClearance` and `SailingSim.Visual.Crew*`
still pass.
