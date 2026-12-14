#pragma once

#include "SailingPhysicsApi.h"

namespace Sailing
{
	struct FHullShape;

	/**
	 * docs/gpu-spray/ (V6): the GPU spray's arithmetic (Shaders/Private/SailingSprayCommon.ush, read as C++ through
	 * HlslShim.h) for the checks: SailingSim.Visual.GpuSpray.* holds it to AWaterSurface's own spray (SprayQuadFor, the fly
	 * loop) and GpuWaveChecks::SprayFly / SprayHull hold what needs no Unreal.
	 */
	namespace GpuSpray
	{
		/** The ush's kinds are AWaterSurface::ESprayKind's: drops 0, sheet 1, mist 2, spume 3. */
		struct FQuad { float Length = 0.f, Width = 0.f, Alpha = 0.f, Grain = 1.f; };
		SAILINGPHYSICS_API FQuad QuadFor(int Kind, float Size, float LifeFrac, float DistM, float AcrossMs, float RiseMs);
		SAILINGPHYSICS_API float InkPerAlpha(float Grain);
		/** One step of a drop's flight: V and P (m, m/s) move as SailingSpray.usf's StepCS moves them. */
		SAILINGPHYSICS_API void Fly(float P[3], float V[3], int Kind, const float Wind[3], float Dt);
		/** The quad's X axis and the motion across the view (SP_QuadAxisX). */
		SAILINGPHYSICS_API void QuadAxisX(const float ToCam[3], const float V[3], int Kind, float OutX[3], float& OutSmear);

		/** A hull as the GPU's aboard test sees it (SP_InsideHull): stations (stern x, widest x, bow x, centre y), beam (deck
		 *  half beams there, bottom z), sheer heights there and the shape (the deck edge's powers aft and forward), in the
		 *  boat's frame from her origin. */
		struct FHullBox { float Stations[4] = {}, Beam[4] = {}, Sheer[4] = {}, Shape[4] = {}; };
		SAILINGPHYSICS_API FHullBox HullBoxFor(const FHullShape& Hull, double MainDepth);
		SAILINGPHYSICS_API bool InsideHull(const FHullBox& Box, const float L[3]);
	}
}
