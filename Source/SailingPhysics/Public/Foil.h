#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

namespace Sailing
{
	/** A keel or rudder as a finite wing, standing vertically in the boat's frame. */
	struct FFoilParams
	{
		Vec3 Center;                // body-frame center of pressure (m)
		double Area = 0.5;          // planform area (m^2)
		double Chord = 0.5;         // mean chord (m)
		double EffectiveAspectRatio = 2.0; // geometric AR doubled where the hull acts as an end plate
		double StallAngleDeg = 14.0;
		double ProfileDrag = 0.009; // section drag at zero lift
		double OswaldEfficiency = 0.9;

		/** Lift slope per radian for a finite wing (Helmbold, good for low aspect ratios). */
		double LiftSlope() const
		{
			const double A = EffectiveAspectRatio;
			return 2.0 * kPi * A / (2.0 + std::sqrt(A * A + 4.0));
		}
	};

	struct FFoilResult
	{
		Vec3 Force;              // body frame, N
		double AngleOfAttack = 0.0; // rad, signed
		double LiftCoefficient = 0.0;
		double DragCoefficient = 0.0;
		bool bStalled = false;
	};

	/**
	 * Forces on a foil from the fluid velocity relative to it (body frame; only the X and Y components
	 * are used). ChordDir points from leading edge to trailing edge in the body XY plane.
	 * LiftFactor < 1 models ventilation when the foil nears the surface.
	 */
	SAILINGPHYSICS_API FFoilResult ComputeFoil(const FFoilParams& Foil, const Vec3& FlowBody, const Vec3& ChordDir, double Density, double LiftFactor = 1.0);

	/** Lift and drag coefficients against angle of attack for a symmetric foil, with stall. */
	SAILINGPHYSICS_API void FoilCoefficients(const FFoilParams& Foil, double Alpha, double& OutCL, double& OutCD, bool& bOutStalled);

	/**
	 * docs/moth-physics/: a lifting hydrofoil lying flat in the boat's frame (span along body Y, chord along -X, lift along
	 * body +Z): a moth's main foil or rudder elevator. Its lift is in the body's XZ plane, so heeled it leans with her (heeled
	 * to windward it pulls her to windward). A trailing-edge flap shifts the zero-lift angle by FlapEffectiveness per radian
	 * of flap (thin-aerofoil theory gives 0.66 for a 30% chord flap; real flaps reach about 0.55 to 0.6 at small angles:
	 * Abbott and von Doenhoff, fig. 7.9, the 0.3c plain flap; 0.6 here). The vertical struts are ordinary FFoilDefs.
	 */
	struct FLiftingFoilParams
	{
		Vec3 Center;                 // body-frame centre of pressure (quarter chord, mid span), m
		double Span = 1.1;           // m
		double Area = 0.12;          // m^2
		double IncidenceDeg = 0.0;   // rigged angle to the body's X axis, + = leading edge up
		double FlapEffectiveness = 0.6;
		double FlapMinDeg = -5.0, FlapMaxDeg = 15.0;
		double StallAngleDeg = 13.5; // of the effective angle (geometric plus the flap's shift): CL max ~1.2 at AR 10
		double ProfileDrag = 0.0075; // section drag at zero lift (a polished carbon section at Re 1e6)
		double ProfileDragPerCL2 = 0.008; // the section's drag bucket: grows as the square of its lift
		double OswaldEfficiency = 0.92;  // a tapered T-foil's span loading
		double Chord() const { return Area / std::max(Span, 1e-3); }
		double AspectRatio() const { return Span * Span / std::max(Area, 1e-6); }
		FFoilParams AsWing() const
		{
			FFoilParams P;
			P.Center = Center; P.Area = Area; P.Chord = Chord(); P.EffectiveAspectRatio = AspectRatio();
			P.StallAngleDeg = StallAngleDeg; P.ProfileDrag = ProfileDrag; P.OswaldEfficiency = OswaldEfficiency;
			return P;
		}
	};

	/**
	 * Forces on a lifting foil (body frame) from the water's velocity relative to it (body frame: X and Z are used, the
	 * spanwise flow is not), the flap angle (rad, + = trailing edge down, more lift) and LiftFactor (the free surface and
	 * ventilation, 0..1). AngleOfAttack in the result is the effective angle (geometric + incidence + the flap's shift).
	 */
	SAILINGPHYSICS_API FFoilResult ComputeLiftingFoil(const FLiftingFoilParams& Foil, const Vec3& FlowBody, double FlapRad, double Density, double LiftFactor = 1.0);

	/**
	 * The free surface's loss of lift for a foil DepthOverChord chords under it, at the high Froude numbers a foiling moth
	 * sails at: the negative image vortex above the surface (Hough and Moran 1969's fit, as used in the Southampton moth
	 * VPP, Findlay and Turnock 2010): (16 h^2 + 1) / (16 h^2 + 2) with h in chords. 0.5 at the surface, 0.97 at 2 chords.
	 */
	SAILINGPHYSICS_API double FreeSurfaceLiftFactor(double DepthOverChord);
}
