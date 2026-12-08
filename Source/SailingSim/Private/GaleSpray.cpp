// Ocean gale extras (docs/gale-spray/): the release switch. The work is in AWaterSurface::UpdateSpray (the smoking sea, slam
// bursts, driving spray and the deck's hits), ASailboatPawn::UpdateBoatWetness (green water, the deck's rings) and the sails'
// cloth (the flog); the numbers are GaleSpray.h's.

#include "GaleSpray.h"
#include "BenchRunner.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Parse.h"

namespace GaleSprayLocal
{
	// The release switch. 0 here ships the spray, deck and sails as they were before the ocean gale extras.
	int32 GGaleSpray = 1;
	FAutoConsoleVariableRef CVarGaleSpray(TEXT("sailing.GaleSpray"), GGaleSpray,
		TEXT("Ocean gale extras (1 on, 0 off): smoking sea, slam plumes, driving spray onto the deck and lens, heavier green water, harder flogging. Open sea only."));
}

namespace GaleSprayLocal
{
	int32 GMediumSpray = 150;
	FAutoConsoleVariableRef CVarMediumSpray(TEXT("sailing.MediumSpray"), GMediumSpray,
		TEXT("Smoking sea on Medium: spray quads (0 none; 150 by default: half of Dec 6's 300 since they are drawn in view only; at most 1200). docs/gale-spray/"));
}

int32 SailingGaleSpray::MediumSprayCap()
{
	static SailingArgs::FOnce ArgOnce;
	if (ArgOnce.Take())
	{
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingMediumSpray="), V)) GaleSprayLocal::GMediumSpray = V;
	}
	return On() ? FMath::Clamp(GaleSprayLocal::GMediumSpray, 0, 1200) : 0;
}

float SailingGaleSpray::SmokeShare()
{
	static SailingArgs::FOnce ArgOnce;
	static float Share = SmokePoolShare;
	if (ArgOnce.Take())
	{
		Share = SmokePoolShare;
		float V = 0.f;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSmokeShare="), V)) Share = FMath::Clamp(V, 0.f, 1.f);
	}
	return Share;
}

bool SailingGaleSpray::On()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicGaleSpray"));
	return GaleSprayLocal::GGaleSpray != 0 && !ClassicArg.Get();
}
