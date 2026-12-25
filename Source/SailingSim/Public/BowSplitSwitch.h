// Bow split (docs/bow-split/, BowSplit.h): the Christmas V1 boat-water pass at the bow. Its switch lives here so the pawn's
// curl (BoatModelVisuals.cpp) and the spray (WaterSurface.cpp) read one switch without touching AWaterSurface's header.

#pragma once

#include "CoreMinimal.h"

namespace SailingBowSplit
{
	/** sailing.BowSplit (1 on, the default) and not -SailingClassicBowSplit; off with the bow crash kit (it reads its strips). */
	SAILINGSIM_API bool On();
	/** Medium bow spray (docs/bow-split/): on Medium, a small spray pool for the player's bow (peel, wings, slams, green
	 *  water) where Medium drew no boat spray. Off by default (sailing.MediumBowSpray 0, -SailingMediumBowSpray=0|1) until
	 *  Bean picks it; needs the bow split's kit (BowCrash) only for the wings. */
	SAILINGSIM_API bool MediumBowSpray();
	/** The Medium pool with it on: 300 quads (a quarter of High's 1,200, so every count scales by 0.25). */
	inline constexpr int32 kMediumBowPool = 300;
}
