#pragma once

#include "SailingPhysicsApi.h"

namespace Sailing
{
	/**
	 * docs/frame-pacing/: named stretches of the physics for a CPU profiler. The game installs the hook (Unreal Insights
	 * events, PerfScopes.cpp); standalone it stays null and a phase costs one pointer test. Begin returns whether it traced
	 * (the end is sent only then); begin and end come on the same thread, nested. No behaviour depends on it.
	 */
	using FTracePhaseHook = bool (*)(const char* Name, bool bBegin);
	SAILINGPHYSICS_API extern FTracePhaseHook GTracePhaseHook;

	struct FTracePhase
	{
		explicit FTracePhase(const char* Name) : Hook(GTracePhaseHook) { bOpen = Hook && Hook(Name, true); }
		~FTracePhase() { End(); }
		void End()
		{
			if (bOpen) Hook(nullptr, false);
			bOpen = false;
		}
		FTracePhase(const FTracePhase&) = delete;
		FTracePhase& operator=(const FTracePhase&) = delete;
		FTracePhaseHook Hook;
		bool bOpen = false;
	};
}
