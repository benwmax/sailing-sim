# Deck wash and runoff

Christmas V1 boat-water pass (Bean, Dec 17 2026: "deck wash and runoff"). Visual only; nothing reaches the physics.

Before this pass only solid green water over the sheer (`GreenWaterOn`, storm look 2) put a sheet on the deck (`MPC_Boat`
`Wash`, `WashSide`), and it drained in a fixed 1.8 s (longer in a gale) wherever it came aboard. Now
(`DeckRunoff.h`, `ASailboatPawn::UpdateBoatWetness`, `UpdateDrips`):

- **Slam wash.** A forward entry at the stem's two stations closing past 1.4 m/s, with 2 m/s or more of way on, throws a
  sheet over the bow (`SlamWash`: half a sheet by 2.6 m/s) and wets the deck. Light hits and a hove-to boat put none aboard.
- **Drain by heel.** The sheet drains in the old time level and twice as fast at 20 degrees (`DrainSeconds`), gathering to
  the low rail as it goes (`DrainSide`: `WashSide` eases toward it, half a second at 15 degrees), so M_BoatSurface's wash
  mask, which already follows `WashSide`, moves to the lee deck.
- **Runoff.** While a sheet drains it pours off the low rail (thrown out a little, carried with her) and out of the
  cockpit drains on the transom: up to 90 drops a second (`RunoffRate`), more over the rail the more she heels
  (`RailShare`). They share `UpdateDrips`' pool (now 96; the rain's drips keep to 48) and draw as bigger drips (20-35 mm
  quads). High and Ultra, like the drips; `-SailingNoDrips` turns both off.

Material (its own commit, `BOAT_CODE` in `scripts/make_materials.py`, deck code only, agreed with the Mac): the wash's
ripples also run toward the rail it is draining to. It needs `M_BoatSurface` rebuilt in the editor
(`run-python.ps1 scripts/make_materials.py`); without the rebuild the C++ half works on the old ripples.

Compare: `sailing.DeckRunoff 0` or `-SailingClassicDeckRunoff`. Tests: `SailingSim.Visual.DeckRunoff.*`. Matched captures
(bow, helm, chase in calm, chop and `-SailingOceanGale`, J/22 and a catamaran, with frame times) are planned with the bow
split's.
