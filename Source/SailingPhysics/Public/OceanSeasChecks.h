#pragma once

#include "SailingPhysicsApi.h"
#include "LongWaveChecks.h"
#include <vector>

namespace Sailing
{
	/**
	 * docs/big-seas/: the checks of FOcean's BigSeas layout (FOceanSeas), shared by the automation tests
	 * (SailingSim.Physics.BigSeas.*) and any standalone build of SailingPhysics. Each runs five seas (a fair Gulf day, the
	 * prologue's 3.5 m gale, a 6 m storm, 10 m and 14 m hurricane seas) and reports the classic layout beside the new one.
	 * FLongWaveCheck is the long-wave checks' result type (name, pass, one finding a line).
	 */
	namespace OceanSeasChecks
	{
		/** The classic layout is untouched: heights, rates, slopes and orbital flow at 8 points of two seas equal main's
		 *  (table from main 8eddba2, 1e-7 m). */
		SAILINGPHYSICS_API FLongWaveCheck ClassicUnchanged();
		/** Hs as configured (0.5%), Tm01 within 3% of the continuous spectrum's; each long cascade's modes inside its range. */
		SAILINGPHYSICS_API FLongWaveCheck Spectrum();
		/** Every field of every running cascade at grid nodes and three key times equals the straight sum over its modes
		 *  (1e-4 of the field's scale). */
		SAILINGPHYSICS_API FLongWaveCheck MatchesDirectSum();
		/** The physics' read (grids, bilinear, blended between keys) against the exact surface at 2,000 points: height within
		 *  6% RMS of the sea's (classic reported). */
		SAILINGPHYSICS_API FLongWaveCheck Interpolation();
		/** The field's correlation with itself at any lag from 3 peak wavelengths to 12 km (every cascade's repeat vectors and
		 *  20,000 random lags) stays under 0.6 (classic: 1.0 at its 480 m tile). */
		SAILINGPHYSICS_API FLongWaveCheck NoRepeat();
		/** A point's height correlates under 0.5 with itself 2 minutes to 3 hours later (classic reported). */
		SAILINGPHYSICS_API FLongWaveCheck NoTimeRepeat();
		/** Three hours at a point: the groupiness factor within 0.15 and the mean run of waves over the median height within
		 *  0.6 of a sea from 4,000 random frequencies, the biggest wave 1.45 to 2.3 Hs (classic reported). */
		SAILINGPHYSICS_API FLongWaveCheck Groups();
		/** Two oceans evaluating their cascades in different orders give the same grids to the bit; at t = 1e6 s a node is
		 *  within 1 mm of the straight sum. */
		SAILINGPHYSICS_API FLongWaveCheck Determinism();
		/** Finite depth: at 20 m every mode is on omega^2 = g k tanh(k h) and Hs is kept; 300 m waves slow to under 0.75 of
		 *  their deep speed. */
		SAILINGPHYSICS_API FLongWaveCheck Depth();
		/** Sea trials, classic against big seas, the same seed: the J/22 close-hauled in the 3.5 m gale sea and the maxi
		 *  reaching in the 6 m storm sea (speed, pitch, heel; reported for Bean's feel check). Passes if both sail. */
		SAILINGPHYSICS_API FLongWaveCheck SeaTrials();
		/** Time per key of all running cascades, big seas against classic (reported). */
		SAILINGPHYSICS_API FLongWaveCheck Cost();
		/** docs/big-seas/ (drawing): the shaders' reads of the atlas and OceanB (AtlasRead) match Sample; table and gutters. */
		SAILINGPHYSICS_API FLongWaveCheck Drawn();

		/** All of the above, in order. */
		SAILINGPHYSICS_API std::vector<FLongWaveCheck> RunAll();
	}
}
