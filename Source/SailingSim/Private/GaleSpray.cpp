// Ocean gale extras (docs/gale-spray/): the release switch. The work is in AWaterSurface::UpdateSpray (the smoking sea, slam
// bursts, driving spray and the deck's hits), ASailboatPawn::UpdateBoatWetness (green water, the deck's rings) and the sails'
// cloth (the flog); the numbers are GaleSpray.h's.

#include "GaleSpray.h"
#include "BenchRunner.h"
#include "HAL/IConsoleManager.h"

namespace GaleSprayLocal
{
	// The release switch. 0 here ships the spray, deck and sails as they were before the ocean gale extras.
	int32 GGaleSpray = 1;
	FAutoConsoleVariableRef CVarGaleSpray(TEXT("sailing.GaleSpray"), GGaleSpray,
		TEXT("Ocean gale extras (1 on, 0 off): smoking sea, slam plumes, driving spray onto the deck and lens, heavier green water, harder flogging. Open sea only."));
}

bool SailingGaleSpray::On()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicGaleSpray"));
	return GaleSprayLocal::GGaleSpray != 0 && !ClassicArg.Get();
}
