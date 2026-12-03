// Perf 1: named scopes around the game thread's big ticks. Each is an Unreal Insights CPU event (-trace=cpu) and also adds
// its wall time to a counter the bench reports per frame (bench.json "gt": {"boat_physics": ms, ...}). Scopes nest (the
// sails are inside the boat visuals), so the slices are inclusive and do not sum to the frame.
#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace SailingPerf
{
	enum class ESlice : uint8
	{
		BoatPhysics,   // the player's fixed-step loop (with the task: the join's wait)
		BoatVisuals,   // UpdateRigVisuals, every sailboat pawn
		Sails,         // sail cloth and meshes, every sailboat pawn
		Crew,          // crew figures and groom LOD
		RigLines,      // model rig (rig lines, traveler, mast bend)
		Telltales,
		BoatSound,
		BoatCapture,
		BoatLearning,  // drills, learning tips, chart and debrief checks, logbook, replay
		Water,         // AWaterSurface::Tick
		WaterUploads,  // its texture uploads
		Terrain,       // ALakeTerrainActor::Tick
		Trees,         // its tree re-binning
		Traffic,       // ATrafficManager::Tick
		TrafficStep,   // FTrafficSim::Step inside it
		Hud,           // SSailHud::Tick
		Streaming,     // world streaming: the tile loader's game-thread side, re-centres, the physics window's swaps
		Count
	};

	/** Seconds spent in each slice since the start (game thread only). */
	SAILINGSIM_API extern double GSliceSeconds[int32(ESlice::Count)];
	SAILINGSIM_API const TCHAR* SliceName(ESlice Slice);
	/** {"boat_physics":ms,...}: the slices' time per frame between two snapshots of GSliceSeconds, for bench.json. */
	SAILINGSIM_API FString SlicesJson(const double* Start, const double* End, int32 Frames);

	/** Perf 1 fix 4: the meshes an actor rebuilds or poses every frame (sails, telltales, rig lines; the crew's skinned
	 *  meshes and grooms) leave the ray-tracing scene, where each was rebuilt into a BLAS every frame. Lumen's hardware
	 *  traces barely see them; screen traces still do. The procedural hull (built once) stays. */
	SAILINGSIM_API void KeepDynamicMeshesOutOfRayTracing(AActor* Actor);

	/** stat unit's thread times (game and render thread without their waits, RHI thread, GPU), summed per frame. */
	struct SAILINGSIM_API FThreadTimes
	{
		double GameMs = 0.0, RenderMs = 0.0, RhiMs = 0.0, GpuMs = 0.0;
		TArray<float> Game; // per frame, for the 99th percentile
		void Sample();
		/** "game_ms":..,"game_p99_ms":..,"render_ms":..,"rhi_ms":..,"gpu_frame_ms":.. (no braces). */
		FString JsonFields() const;
	};

	struct FScope
	{
		explicit FScope(ESlice InSlice) : Slice(InSlice), Begin(FPlatformTime::Seconds()) {}
		~FScope() { GSliceSeconds[int32(Slice)] += FPlatformTime::Seconds() - Begin; }
		ESlice Slice;
		double Begin;
	};

	/** A scope that ends before its block does (SAILING_PERF_SCOPE_BEGIN/END), for a loop that keeps its indentation. */
	struct FManualScope
	{
		explicit FManualScope(ESlice InSlice) : Slice(InSlice), Begin(FPlatformTime::Seconds())
		{
#if CPUPROFILERTRACE_ENABLED
			bTraced = UE_TRACE_CHANNELEXPR_IS_ENABLED(CpuChannel);
			if (bTraced) FCpuProfilerTrace::OutputBeginDynamicEvent(SliceName(Slice));
#endif
		}
		~FManualScope() { End(); }
		void End()
		{
			if (Begin < 0.0) return;
			GSliceSeconds[int32(Slice)] += FPlatformTime::Seconds() - Begin;
			Begin = -1.0;
#if CPUPROFILERTRACE_ENABLED
			if (bTraced) FCpuProfilerTrace::OutputEndEvent();
#endif
		}
		ESlice Slice;
		double Begin;
		bool bTraced = false;
	};

	/** docs/frame-pacing/: an Insights CPU event only (no slice counter, so the bench's numbers are unchanged), with a name
	 *  made at run time (a boat's) or a literal. End() closes it before its block does; a null name traces nothing. */
	struct FTraceScope
	{
		explicit FTraceScope(const TCHAR* Name)
		{
#if CPUPROFILERTRACE_ENABLED
			bTraced = Name && UE_TRACE_CHANNELEXPR_IS_ENABLED(CpuChannel);
			if (bTraced) FCpuProfilerTrace::OutputBeginDynamicEvent(Name);
#endif
		}
		~FTraceScope() { End(); }
		void End()
		{
#if CPUPROFILERTRACE_ENABLED
			if (bTraced) FCpuProfilerTrace::OutputEndEvent();
#endif
			bTraced = false;
		}
		FTraceScope(const FTraceScope&) = delete;
		FTraceScope& operator=(const FTraceScope&) = delete;
		bool bTraced = false;
	};
}

/** A trace-only scope that ends at SAILING_TRACE_END(Name) (or its block's end), for a stretch that keeps its indentation. */
#define SAILING_TRACE_BEGIN(Name) SailingPerf::FTraceScope SailingTrace_##Name(TEXT("Sailing_") TEXT(#Name))
#define SAILING_TRACE_END(Name) SailingTrace_##Name.End()

#define SAILING_PERF_SCOPE_BEGIN(Slice) SailingPerf::FManualScope SailingPerfManual_##Slice(SailingPerf::ESlice::Slice)
#define SAILING_PERF_SCOPE_END(Slice) SailingPerfManual_##Slice.End()
#define SAILING_PERF_SCOPE(Slice) \
	TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_##Slice); \
	SailingPerf::FScope UE_JOIN(SailingPerfScope_, __LINE__)(SailingPerf::ESlice::Slice)
