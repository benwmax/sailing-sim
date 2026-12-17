# Shore wash on the garrigue

Marseille's land is the garrigue (`FLakeData::IsGarrigue`), so `ALakeTerrainActor` draws it with `M_Terrain`, not
`M_Ground`. Bimini and the Low tier do too. `M_WaterV4` climbs every bank with each wave (`shore_wash.WATER_VERTEX`,
docs/shore-wash), but until now only `M_Ground` and Bimini's beach vertices drew what the water leaves behind. On
Marseille's banks the water rose and fell over dry rock, with no wet band and no foam at its edge.

`M_Terrain` now runs `shore_wash.bank()` on the garrigue too, gated by `CA` (open water within 14 m), from 2 cm under
the calm line to 0.85 m over it. It's the same text and the same `MPC_World.ShoreWash` clock as `M_Ground` and
`M_ShoreEdge`. This adds the wet band up to the last waves' tops, drying in 12 s, and the bubble line and stranded lace
on ground flatter than about 40 degrees. Bimini's damp sand sheet stays on Bimini's beach vertices only. Lake worlds
use `M_Ground` and don't change. The Low tier has the wash off (`ShoreWash.w` is 0 off V4 water), so it doesn't change
either.

Cost: one branch on `M_Terrain` pixels within 0.85 m of the water on shore cells. The bank's text is a few dozen ALU and
no texture reads.

Check: a still of a Marseille bank on Medium in a breeze (for example `-SailingWorld=Marseille -SailingWind=14`, camera
on the Vieux-Port or Frioul shore). Compare against the parent commit. The wet band should come and go with the waves,
and no foam should show on vertical rock.
