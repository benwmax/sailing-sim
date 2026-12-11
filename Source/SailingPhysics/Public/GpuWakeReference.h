#pragma once

#include "SailingPhysicsApi.h"
#include <vector>

namespace Sailing
{
	/**
	 * docs/gpu-water/ part 2: the GPU wake solver (SailingWake.usf) pass by pass on the CPU, in float, through the shader's
	 * own arithmetic (Shaders/Private/SailingWakeCommon.ush via HlslShim.h). FWakeGrid (WakeGrid.cpp) is the solver it
	 * replaces; SailingSim.Visual.GpuWake.MatchesWakeGrid holds the two together step by step, and the standalone checks
	 * (GpuWakeChecks.h) hold what does not need Unreal: the Kelvin wake's angle and stepping at the frame's own time.
	 *
	 * Grids are row = x (north), column = y (east), cell (R, C) centred (R + 0.5, C + 0.5) cells from the corner. The hulls'
	 * draft and stir are stamped on the CPU (FWakeGrid::GpuStamp: the hull shapes stay in C++), the rest is here.
	 */
	struct SAILINGPHYSICS_API FGpuWakeReference
	{
		/** This step's hull stamp: per cell, the draft (m, faded into the sponge), stir and mid-stir (0..1); the push (m: the
		 *  draft, or a fitted hull's scaled section; docs/frigate-teeth/), the tunnel (0..1, bow wave 4) and the lane stamp
		 *  (0..1, a fitted hull's). Push, Tunnel and Lane may be left empty: push = draft, none of the others. */
		struct FStamp
		{
			std::vector<float> Depth, Stir, StirMid, Push, Tunnel, Lane;
		};
		/** A hull's reach terms (FWakeGrid::GpuHullTerms): its place from the grid's corner (m), the reach squared, the near
		 *  stir and its length Froude number. */
		struct FHullNear
		{
			float X = 0.f, Y = 0.f, ReachSq = 0.f, NearStir = 0.f, Froude = 0.f;
			/** Bow wave 4: her height limit (m) and her bow wave's spill point (length Froude number). */
			float MaxHeight = 0.6f, BowFoamFroude = 0.3f;
			/** Part 3 (hull flow): the waterline foam this hull lays beside her (0..1; 0 for the player's). */
			float Lap = 0.f;
		};
		/** A blow on the surface (FWakeGrid::FKick), its place from the grid's corner (m). */
		struct FKick
		{
			float X = 0.f, Y = 0.f, Radius = 0.3f, Down = 0.f, Foam = 0.f, Calm = 0.f;
		};

		int N = 0;
		float Cell = 0.25f;
		bool bBowFoam = true;
		bool bFold = true;
		/** Part 3: the fine hull grid's channel: bubbles (SW_WakeBubbles) in the slick's place. */
		bool bBubbles = false;
		/** docs/frigate-teeth/: FWakeGrid::StateLimit, LaneLifeFor (s) and bFillFitted. */
		float StateLimit = 0.6f;
		float LaneLife = 4.f;
		bool bFillFitted = true;
		std::vector<float> H, Velocity, Foam, Slick, Fold;
		std::vector<float> Depth, Stir, StirMid, PrevDepth, PrevStir, PrevStirMid;
		std::vector<float> Push, Tunnel, Lane, PrevLane, LaneFoam, Fill;
		/** The height the water draws (FWakeGrid::DrawnHeight). */
		float DrawnAt(int R, int C) const;
		bool bHasDepth = false;

		void Init(int InN, float InCell);
		/** Moves the grid by whole cells (DR rows north, DC columns east), as FWakeGrid::Follow: what stays inside keeps its
		 *  waves, the rest starts flat. */
		void Shift(int DR, int DC);
		void ApplyKicks(const std::vector<FKick>& Kicks);
		/** One step of Dt seconds (any length: the modes are solved exactly over it) forced by the stamp. */
		void Step(float Dt, const FStamp& Stamp, const std::vector<FHullNear>& Hulls);
		/** As the output texture's channels: height, foam, slick, fold. */
		float At(const std::vector<float>& Field, int R, int C) const { return Field[size_t(R) * size_t(N) + size_t(C)]; }
	};
}
