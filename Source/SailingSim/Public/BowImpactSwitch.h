// Bow impact timing (docs/bow-split/, BowImpact.h): the switch and each boat's waiting plunges live here (BowCrashVisuals.cpp),
// so AWaterSurface::UpdateSpray reads them without a change to AWaterSurface's header.

#pragma once

#include "CoreMinimal.h"
#include "BowImpact.h"

namespace SailingBowImpact
{
	/** sailing.BowImpact (1 on, the default) and not -SailingClassicBowImpact; needs the bow split (and so the bow crash kit). */
	SAILINGSIM_API bool On();
	/** The plunges one boat has waiting (made on first use). */
	SAILINGSIM_API Sailing::FBowPlungeQueue& QueueFor(const AActor* Boat);
	/** Forgets the queues of boats gone (destroyed) or not in Keep. */
	SAILINGSIM_API void Prune(const TSet<const AActor*>& Keep);
}
