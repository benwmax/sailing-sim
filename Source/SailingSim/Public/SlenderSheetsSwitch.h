// Slender-hull sheets (SlenderSheets.h): the switch, kept in BowCrashVisuals.cpp beside the bow split's.

#pragma once

#include "CoreMinimal.h"

namespace SailingSlenderSheets
{
	/** sailing.SlenderSheets (1 on, the default) and not -SailingClassicSlenderSheets; needs the bow crash kit (its wall and wings). */
	SAILINGSIM_API bool On();
}
