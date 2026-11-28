#include "Foil.h"

namespace Sailing
{
	void FoilCoefficients(const FFoilParams& Foil, double Alpha, double& OutCL, double& OutCD, bool& bOutStalled)
	{
		const double Stall = Foil.StallAngleDeg * kDegToRad;
		const double A = std::fabs(Alpha);
		const double Slope = Foil.LiftSlope();

		// Attached flow: linear lift up to the stall angle.
		const double Attached = Slope * Sign(Alpha) * std::min(A, Stall);
		// Separated flow: a flat plate.
		const double FlatPlate = 1.05 * std::sin(2.0 * Alpha);
		const double Blend = SmoothStep(Stall, Stall + 8.0 * kDegToRad, A);

		OutCL = (1.0 - Blend) * Attached + Blend * FlatPlate;
		const double Induced = OutCL * OutCL / (kPi * Foil.EffectiveAspectRatio * Foil.OswaldEfficiency);
		OutCD = Foil.ProfileDrag + Induced + Blend * 1.2 * std::sin(Alpha) * std::sin(Alpha);
		bOutStalled = A > Stall;
	}

	FFoilResult ComputeFoil(const FFoilParams& Foil, const Vec3& FlowBody, const Vec3& ChordDir, double Density, double LiftFactor)
	{
		FFoilResult Result;
		const Vec3 U(FlowBody.X, FlowBody.Y, 0.0);
		const double Speed = U.Length();
		if (Speed < 1e-4)
		{
			return Result;
		}

		const double CrossZ = ChordDir.X * U.Y - ChordDir.Y * U.X;
		const double DotC = ChordDir.X * U.X + ChordDir.Y * U.Y;
		Result.AngleOfAttack = std::atan2(CrossZ, DotC);

		FoilCoefficients(Foil, Result.AngleOfAttack, Result.LiftCoefficient, Result.DragCoefficient, Result.bStalled);
		Result.LiftCoefficient *= LiftFactor;

		const double Q = 0.5 * Density * Speed * Speed * Foil.Area;
		const Vec3 FlowDir = U / Speed;
		const Vec3 LiftDir(-FlowDir.Y, FlowDir.X, 0.0);
		Result.Force = LiftDir * (Result.LiftCoefficient * Q) + FlowDir * (Result.DragCoefficient * Q);
		return Result;
	}

	FFoilResult ComputeLiftingFoil(const FLiftingFoilParams& Foil, const Vec3& FlowBody, double FlapRad, double Density, double LiftFactor)
	{
		FFoilResult Result;
		const double Speed = std::sqrt(FlowBody.X * FlowBody.X + FlowBody.Z * FlowBody.Z);
		if (Speed < 1e-4)
		{
			return Result;
		}
		// The water comes from ahead (-X in the body) and from below (+Z) when she sinks or her nose is up: angle up.
		const double Geometric = std::atan2(FlowBody.Z, -FlowBody.X);
		const double Flap = Clamp(FlapRad, Foil.FlapMinDeg * kDegToRad, Foil.FlapMaxDeg * kDegToRad);
		Result.AngleOfAttack = WrapAngle(Geometric + Foil.IncidenceDeg * kDegToRad + Foil.FlapEffectiveness * Flap);
		const FFoilParams Wing = Foil.AsWing();
		double CL = 0.0, CD = 0.0;
		FoilCoefficients(Wing, Result.AngleOfAttack, CL, CD, Result.bStalled);
		const double Span = kPi * Wing.EffectiveAspectRatio * Wing.OswaldEfficiency;
		// FoilCoefficients' drag is the profile, the induced drag and the stall's: keep the stall's, then the section's own
		// drag bucket, and the lift (with its induced drag) only as far as the surface lets it build.
		const double StallDrag = std::max(CD - Wing.ProfileDrag - CL * CL / Span, 0.0);
		Result.LiftCoefficient = CL * LiftFactor;
		const double CLW = Result.LiftCoefficient;
		Result.DragCoefficient = Foil.ProfileDrag + Foil.ProfileDragPerCL2 * CLW * CLW + CLW * CLW / Span + StallDrag;

		const double Q = 0.5 * Density * Speed * Speed * Foil.Area;
		const double DX = FlowBody.X / Speed, DZ = FlowBody.Z / Speed;
		const Vec3 LiftDir(DZ, 0.0, -DX); // perpendicular to the flow in the XZ plane: up for water coming from ahead
		Result.Force = LiftDir * (Result.LiftCoefficient * Q) + Vec3(DX, 0.0, DZ) * (Result.DragCoefficient * Q);
		return Result;
	}

	double FreeSurfaceLiftFactor(double DepthOverChord)
	{
		if (DepthOverChord <= 0.0) return 0.5;
		const double H2 = 16.0 * DepthOverChord * DepthOverChord;
		return (H2 + 1.0) / (H2 + 2.0);
	}
}
