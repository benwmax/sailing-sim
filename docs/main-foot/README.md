# Mainsail foot along the boom (Bean, Dec 10 2026)

Bean: "the mainsail's foot on the j22 and similar craft should run along the boom because there is a slot that you run it
through and it holds it tight. the foot of the sail should not billow out with wind."

## What real boats do

- **Bolt rope in the boom's groove** (attached foot): a rope sewn into the foot slides along a slot in the boom, so the
  whole foot is held to the boom and lies straight along it. The sail's draft starts just above it, sometimes over a narrow
  "shelf" of lighter cloth.
- **Loose-footed**: only the tack and clew are fixed (tack at the gooseneck, clew on the outhaul); the foot is cut with a
  curve and bellies away from the boom like any row of the sail.

Per boat (sources: International J/22 class rules 2021, owners' forums for the Catalina 22/30 and Hobie 16):

| Boat | Main's foot | Game |
| --- | --- | --- |
| J/22 | class rules: "the foot of the mainsail may be loose or have a boltrope"; club boats (Bean's lake) run the bolt rope in the groove; a foot shelf up to 200 mm is allowed | on the boom |
| Catalina 22 | bolt rope in the boom slot | on the boom |
| Hobie 16 | bolt rope in the boom track | on the boom |
| Sunfish | lateen, laced to the lower spar | on the boom |
| Bluebonnet (J-Class, 1930s) | foot on the boom | on the boom |
| ILCA 7 (Laser) | loose-footed (tack strap, clew outhaul) | loose |
| Catalina 30 | boom has a groove, but most of her mains today are loose-footed | loose (one-line flip) |
| Corsair 880, Lagoon 42, maxi, moth | modern loose-footed mains | loose |
| Commonwealth | square rig | n/a |

## What changed (drawing only)

`Sailing::MainFootOnBoom(EBoatType)` (BoatModel.h) says which boats hold the foot. The pawn calls
`FSailCloth::SetFootOnBoom` after the main's Init (it survives a reef's Init). For those mains, `FSailCloth::ComputeTarget`:

- draws the foot row straight along the boom, at the boom's angle (the bottom strip's angle less its twist, the physics'
  foot angle, which is also what the boom is drawn at);
- brings the draft and twist back over a shelf above it (`FootShelfM`: 0.35 of the foot, 0.4 to 3 m; J/22 about 1 m) with
  a smoothstep, so above the shelf the sail is exactly as before;
- in the cloth, the rows the boom holds are stiff and don't flog (as the head's rows).

The physics (forces, polars) is unchanged: the strips still carry their camber; only the drawn cloth lies on the boom.
Check: `SailingSim.Visual.MainFootOnBoom` (foot straight within 0.5 cm and at the boom's angle within 0.2 deg on both gybes;
unchanged above the shelf; a loose foot still bellies).
