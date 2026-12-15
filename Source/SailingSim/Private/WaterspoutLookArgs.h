#pragma once

#include "CoreMinimal.h"
#include "WaterspoutLook.h"

// docs/waterspouts/ (first stages and decay): the look's values from -SailingSpoutLook=key=value,... (read once, logged),
// shared by the funnel and skirt (WaterspoutVisuals.cpp) and the water marks (AWaterSurface's near wind map).
namespace SailingSpoutLookArgs
{
	/** The look's values, or nullptr under -SailingClassicWaterspout (main's #906 shape, no water marks). */
	const Sailing::FWaterspoutLook* Get();
	/** -SailingDebugWaterspout: 0 off, 1 (the bare switch) the log and a denser funnel, 2 also the new parts painted magenta
	 *  and the water marks three times as strong, with the log every second. */
	int32 DebugLevel();
}
