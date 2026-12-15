#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"
#include "Waterspout.h"

namespace Sailing
{
	/**
	 * The waterspout's drawn look by stage (docs/waterspouts/, "First stages and decay"; Dec 18 2026 storm extra). On main
	 * (#906) only two pictures could be told apart from a boat: a spray ring and a funnel. This adds what a sailor sees first
	 * and last:
	 *
	 * - forming (dark spot and spiral, the first 16% of the life): a short funnel stub hanging under the cloud base (16% of
	 *   the base's height at the end of the dark spot, 40% by the end of the spiral, tapering to a point) and a low smoke of
	 *   spray on the water under it, with clear air between; the smoke grows into the spray ring;
	 * - decay, spread over the last 40% of the life: the funnel thins to DecayWidth of its mature width and leans to
	 *   DecayLeanDeg with an S-bend (the foot lagging behind its cloud), the spray at its foot dies first, and over the last
	 *   15% the foot draws up into the cloud (EndMode 0) or a gap opens at mid height (EndMode 1);
	 * - water marks (close range: the water's near wind map, 1.6 km round the boat): a dark, ragged patch of roughened water
	 *   round a calmer pale centre, then light and dark spiral bands turning with the vortex. Roughness only: the boats'
	 *   wind is never touched.
	 *
	 * Look only: FWaterspout's air (Strength, AirAt, its axis) is unchanged, so the boats feel exactly what they did. Every
	 * value is at run time (-SailingSpoutLook=key=value,...; Parse). Plain C++ for the tests.
	 */
	struct SAILINGPHYSICS_API FWaterspoutLook
	{
		// Forming.
		double StubDark = 0.16;      // funnel stub length (share of the cloud base) at the end of the dark spot
		double StubSpiral = 0.4;     // ... at the end of the spiral, before the main funnel lowers past it
		double StubOpacity = 1.0;    // how solid the stub is (storm thread, Dec 12: 0.16/0.4/1 read at 2 km by age 50 under a grey deck)
		double SmokeAcrossM = 36.0;  // the foot smoke's width (m), shrinking into the spray ring
		double SmokeHeightM = 4.0;   // its height (m) at the end of the spiral (half that as it starts)
		double SmokeOpacity = 0.35;  // its opacity at the water
		double SmokeFrom = 0.03;     // life share where it starts to show
		// Decay.
		double DecayFrom = 0.6;      // life share where width and lean start to move
		double EndFrom = 0.85;       // life share where the foot draws up (or the gap opens), to the end
		double DecayWidth = 0.4;     // width at the end, share of the mature width
		double DecayLeanDeg = 30.0;  // the lean (deg from upright, foot to top) at the end
		double DecayBend = 0.1;      // the S-bend's sway (share of the cloud base) at the end
		double SprayFrom = 0.7;      // life share where the spray at the foot starts to die ...
		double SprayEnd = 0.86;      // ... and is gone
		int EndMode = 0;             // 0: the foot draws up into the cloud; 1: a gap opens at mid height and widens
		// Seen from below (the Mac, Dec 12: from a boat near it, looking up 40 deg, the stub and the funnel's top read as a
		// hard glossy solid with a dark band, a smooth highlight and a hard rim). Faded in between BelowFromDeg and
		// BelowToDeg of view elevation to the ring, so level views do not change. Off (0) until picked from a ladder.
		double BelowFromDeg = 15.0;
		double BelowToDeg = 30.0;
		double BelowNormal = 0.0;    // 0..1: the rings' normals turned toward the camera (no lit band, no highlight, no dense rim)
		double BelowOpacity = 1.0;   // the opacity's scale at full weight (the rim no longer adds density)
		double BelowMelt = 0.0;      // 0..1: the top melts into the cloud over more of its length, and the tip softens
		double BelowKeepMature = 0.0;  // 0..1: how much of the melt is taken back as the spout matures (spray to mature
		                               // stage), so the forming stub melts and the mature column keeps its body (rung R4)
		// Water marks.
		double MarkGain = 6.0;       // m/s of wind added to the roughness in the dark patch
		double MarkRadiusM = 100.0;  // the dark patch's radius (m; ragged by 25%)
		double SpotRadiusM = 20.0;   // the pale centre's radius (m)
		double SpotCalm = 0.6;       // the centre's roughness taken away (share)
		int Arms = 3;                // spiral bands
		double ArmWind = 1.5;        // how tightly they wind (the log spiral's k: 1.5 puts the next arm 4x farther out)
		double ArmTurnS = 90.0;      // seconds for the pattern to turn once (with the spin)
		double ArmContrast = 0.75;   // 0..1: how much of the patch the light bands calm

		/** Reads "key=value,key=value" (keys as the fields' names, case ignored). Unknown keys and bad numbers are skipped and
		 *  counted in Rejected (the caller logs them). */
		void Parse(const char* Text, int& Rejected);
		/** One line of every value (the log). */
		void Describe(char* Out, int OutSize) const;
	};

	/** The water mark at a point: the roughness speed becomes Speed * (1 - Calm) + Add. */
	struct FSpoutMark
	{
		double Calm = 0.0;
		double Add = 0.0;
	};

	namespace SpoutLook
	{
		/** 0..1: the decay's progress for the look (0 until DecayFrom, 1 at the end of life). */
		SAILINGPHYSICS_API double DecayPhase(const FWaterspout& S, const FWaterspoutLook& L, double T);
		/** 0..1: the end phase (the draw-up or the gap), 0 until EndFrom. */
		SAILINGPHYSICS_API double EndPhase(const FWaterspout& S, const FWaterspoutLook& L, double T);
		/** The forming stub's length (share of the cloud base): 0 at birth, StubDark by the spiral, StubSpiral by the spray. */
		SAILINGPHYSICS_API double StubLength(const FWaterspout& S, const FWaterspoutLook& L, double T);
		/** The funnel's lowest drawn point (share of the cloud base): the stub or the lowering funnel, whichever is lower, and
		 *  rising back into the cloud in the end phase (EndMode 0). 1 when nothing hangs. */
		SAILINGPHYSICS_API double TipS(const FWaterspout& S, const FWaterspoutLook& L, double T);
		/** The funnel's radius (m) at a height share: main's shape, tapering to a point under a stub, thinning through decay. */
		SAILINGPHYSICS_API double RadiusAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T);
		/** 0..1: how solid the funnel is at a height share. Below (0..1, BelowWeight) is how far the view looks up at it. */
		SAILINGPHYSICS_API double OpacityAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T, double Below = 0.0);
		/** 0..1: the from-below look's weight for a view elevation (deg, camera to the ring). */
		SAILINGPHYSICS_API double BelowWeight(const FWaterspoutLook& L, double ElevationDeg);
		/** The axis at a height share, as a horizontal offset (m, map frame) from the foot: main's mature lean, then the
		 *  decay's lean along the drift with its S-bend. */
		SAILINGPHYSICS_API Vec3 AxisOffsetAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T);
		/** The skirt at the foot: the forming smoke, then main's spray ring, dying through decay. Strength 0..1 (its opacity
		 *  at the water), radius and height (m). */
		SAILINGPHYSICS_API void Skirt(const FWaterspout& S, const FWaterspoutLook& L, double T, double& Strength, double& RadiusM, double& HeightM);
		/** 0..1: how strong the water marks are (full through the dark spot and spiral, gone by the spray ring's middle). */
		SAILINGPHYSICS_API double MarkWeight(const FWaterspout& S, double T);
		/** The water mark at a map point (m). */
		SAILINGPHYSICS_API FSpoutMark MarkAt(const FWaterspout& S, const FWaterspoutLook& L, double X, double Y, double T);
	}
}
