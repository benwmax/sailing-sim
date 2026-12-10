#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

/**
 * Storm Lumen (docs/storm-lumen/): on High, Lumen's diffuse GI is off while the storm deck is closed (cloud darkness past
 * 0.7, back on under 0.6), because under a flat overcast it adds nothing for about 1.7 ms of the frame.
 *
 * How it is switched matters more than when. Until Dec 2026 it was r.Lumen.DiffuseIndirect.Allow, a scalability variable
 * whose change callback is an FGlobalComponentRecreateRenderStateContext (LumenDiffuseIndirect.cpp): every component in
 * the world dropped and rebuilt its render state, and the renderer took every primitive in again (distance field objects,
 * the global distance field, scene infos, ray tracing geometry). The Mac measured frames of 92, 133 and 67 ms as a deck
 * broke up (main 79074a1df, job phitch) and 167 and 142 ms at a storm session's first switch. With the variable at 0 the
 * engine also freed the Lumen surface cache, so the GI came back from nothing.
 *
 * Now the GI is switched per view: the show flag LumenGlobalIllumination, through its console variable
 * ShowFlag.LumenGlobalIllumination (0 forces the flag off, 2 leaves it alone). The engine applies it to the game
 * viewport's view family every frame (EngineShowFlagOverride), the flag is accessible in shipping builds, and
 * ShouldRenderLumenDiffuseGI reads it beside the scalability variable, so the renderer takes the same branch as before
 * (no diffuse GI, the same AO and reflection fallbacks) without any rebuild; the surface cache is kept.
 * -SailingClassicStormLumen brings back the old route, to compare.
 *
 * Plain logic (no engine types beyond the console manager) so SailingSim.Visual.StormLumen can drive it.
 */
namespace SailingStormLumen
{
	/** The deck closes past this cloud darkness... */
	inline constexpr double OffAbove = 0.7;
	/** ...and opens under this one (the gap keeps the edge from flickering). */
	inline constexpr double OnBelow = 0.6;

	/** The scalability variable the classic route sets (and the per-view route never touches). */
	inline const TCHAR* const ClassicVariable = TEXT("r.Lumen.DiffuseIndirect.Allow");
	/** The show flag's console variable the per-view route sets. */
	inline const TCHAR* const ShowFlagVariable = TEXT("ShowFlag.LumenGlobalIllumination");
	/** ShowFlag.* values: 0 forces the flag off, 1 forces it on, 2 is "no override" (the view's own flag, on). */
	inline constexpr int32 ShowFlagForceOff = 0;
	inline constexpr int32 ShowFlagNoOverride = 2;

	enum class ERoute : uint8
	{
		PerView,   // the show flag (default)
		Classic,   // the scalability variable (-SailingClassicStormLumen)
	};

	/** Should the GI be off now? bStormTier: High, and not -SailingFullStormLumen. */
	inline bool WantOff(bool bStormTier, double CloudDarkness, bool bOffNow)
	{
		return bStormTier && CloudDarkness > (bOffNow ? OnBelow : OffAbove);
	}

	/** The value the route's variable takes for a state. */
	inline int32 RouteValue(ERoute Route, bool bOff)
	{
		return Route == ERoute::Classic ? (bOff ? 0 : 1) : (bOff ? ShowFlagForceOff : ShowFlagNoOverride);
	}

	/** Sets the route's variable for the state; false when the variable doesn't exist in this build (the caller falls
	 *  back to the game viewport's own show flag). Only that one variable is written. */
	inline bool Apply(ERoute Route, bool bOff)
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Route == ERoute::Classic ? ClassicVariable : ShowFlagVariable);
		if (!Var) return false;
		Var->Set(*FString::FromInt(RouteValue(Route, bOff)), ECVF_SetByCode);
		return true;
	}
}
