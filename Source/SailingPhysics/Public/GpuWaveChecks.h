#pragma once

#include "SailingPhysicsApi.h"
#include <string>
#include <vector>

namespace Sailing
{
	/**
	 * docs/gpu-water/: the GPU short waves' checks without a GPU. FGpuWaveReference runs the compute shaders' own arithmetic
	 * (SailingWaveFFTCommon.ush) pass by pass in float; these hold it to the CPU water (FWaveDetail, double). Shared by the
	 * automation tests (SailingSim.Visual.GpuWater.*) and the standalone tool (scripts/gpu-water-check.sh).
	 */
	struct FGpuWaveCheck
	{
		std::string Name;
		bool bPass = false;
		std::vector<std::string> Lines; // what it measured, one finding a line
	};

	namespace GpuWaveChecks
	{
		/** Every field of every cascade (chop, ripples, capillaries, long chop) at 5, 10 and 15 m/s and four times up to a day,
		 *  modes packed at the minute: within 1e-4 of the field's largest value (the Jacobian 1e-4 absolute). */
		SAILINGPHYSICS_API FGpuWaveCheck MatchesCpu();
		/** The phase in float: 90 s past the base time (the most the modes are ever behind), and a base at 1e6 s: within
		 *  4.9e-4 of the field's largest value (a half-float step, the maps' storage), the Jacobian 2.5e-4. */
		SAILINGPHYSICS_API FGpuWaveCheck LongClock();
		/** The chop's whitecap Jacobian (blur and central differences) within 1e-4 of FWaveDetail's, at 3 to 15 m/s (the
		 *  blur from one texel to two). */
		SAILINGPHYSICS_API FGpuWaveCheck CapJacobian();
		/** The fold table (both chops, the long one turned and sampled) within 2e-3 of the CPU's (the ramp multiplies 20x). */
		SAILINGPHYSICS_API FGpuWaveCheck FoldTable();
		/** Mips are the box averages of the level above (1e-6), down to 1 x 1. */
		SAILINGPHYSICS_API FGpuWaveCheck Mips();
		/** The transform's forward sense then its inverse over N^2 gives the input back (1e-5): the wake solver's (PR 2). */
		SAILINGPHYSICS_API FGpuWaveCheck RoundTrip();
		/** Part 2, the wake solver (FGpuWakeReference): a free surface stepped once over 4/30 s, twice over 2/30 s and four
		 *  times over 1/30 s comes out the same (the modes are solved exactly over any step), within 1e-4 of its height. */
		SAILINGPHYSICS_API FGpuWaveCheck WakeExactSteps();
		/** A hull-sized pressure patch driven straight at 1.5 m/s (length Froude number 0.35) leaves a Kelvin wake: its
		 *  highest waves lie 15 to 24 degrees off the track (19.5 in theory), measured 4 to 14 m astern. */
		SAILINGPHYSICS_API FGpuWaveCheck WakeKelvin();
		/** Stepping at the frames' own times (a jittery 45-75 fps) instead of a fixed 30 Hz gives the same wake: RMS height
		 *  difference within 10% of the wake's RMS, foam within 15% in total. */
		SAILINGPHYSICS_API FGpuWaveCheck WakeFrameTime();
		/** Part 3 (hull flow), bubbles on the fine grid (SW_WakeBubbles): behind a patch at 2.6 m/s the bubbles (over 0.2)
		 *  reach at least 2 m further astern than the foam and cover more water, stay within 0..1, and 6 s after she has
		 *  gone between a tenth and three quarters of them is left (they fade, but outlast the foam). */
		SAILINGPHYSICS_API FGpuWaveCheck WakeBubbles();
		/** Part 3, waterline foam for another boat (SW_WakeLap): a patch at rest with Lap 0.5 rings itself with foam at 0.5,
		 *  one cell wide, and adds none under her or a metre off; with Lap 0 (the player's) none. */
		SAILINGPHYSICS_API FGpuWaveCheck WakeLap();
		/** Part 3, the fine hull grid: the patch at 2.6 m/s on a 0.0625 m grid that follows her (HullFlow::kFineFollowShare)
		 *  against the main 0.25 m grid. Averaged onto the main cells inside the fine grid's blend (HullFlow::FineWeight 1)
		 *  the two agree (correlation over 0.8), and the fine one holds more of the short waves (higher slope RMS). */
		SAILINGPHYSICS_API FGpuWaveCheck WakeFineGrid();
		/** Part 3, the layout (HullFlow.h): on High and Ultra the fine grid holds the J/22, the Hobie 16 and a 12.8 m cat with a
		 *  metre to spare each end inside its full-weight water, the patch's edge stays out of the sponge, the frigate gets
		 *  none; the rings drop only under the patch, a ring cell in from its edge. */
		SAILINGPHYSICS_API FGpuWaveCheck HullFlowLayout();
		/** All of the above, in order. */
		/** docs/gpu-spray/ (V6): a drop, a sheet and mist flown 1.5 s at 60 fps in float by the GPU's own arithmetic
		 *  (SailingSprayCommon.ush) against UpdateSpray's fly loop in double: within 1 cm and 1 cm/s. */
		SAILINGPHYSICS_API FGpuWaveCheck SprayFly();
		/** V6: the GPU's aboard test (SP_InsideHull over GpuSpray::HullBoxFor) against the hull's own surfaces (deck half beam,
		 *  sheer, bottom) on the J/22, the Hobie 16 and the frigate: a point 0.25 m (a fifth of a slim hull's half beam)
		 *  inside every surface is aboard, one as far outside isn't, and over her whole box at least 90% of points agree. */
		SAILINGPHYSICS_API FGpuWaveCheck SprayHull();
		SAILINGPHYSICS_API std::vector<FGpuWaveCheck> RunAll();
	}
}
