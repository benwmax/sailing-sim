#include "BowWave4.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace
	{
		double Smooth(double A, double B, double X)
		{
			if (X <= A) return 0.0;
			if (X >= B) return 1.0;
			const double T = (X - A) / (B - A);
			return T * T * (3.0 - 2.0 * T);
		}
		constexpr double kDeg = 3.14159265358979323846 / 180.0;
	}

	bool StrutCrossing(const Vec3& Top, const Vec3& Foot, double SeaTop, double SeaFoot, Vec3& Out)
	{
		const double A = Top.Z - SeaTop, B = Foot.Z - SeaFoot;   // height over the sea at each end
		if ((A > 0.0) == (B > 0.0) || A == B) return false;
		const double T = A / (A - B);
		Out = Vec3(Top.X + (Foot.X - Top.X) * T, Top.Y + (Foot.Y - Top.Y) * T, Top.Z + (Foot.Z - Top.Z) * T);
		return true;
	}

	FStrutSpray StrutSprayFor(double Speed, double Dense)
	{
		FStrutSpray S;
		const double K = Smooth(3.0, 8.0, Speed);
		if (K <= 0.0) return S;
		const double D = std::clamp(Dense, 0.25, 3.0);
		// About 90 quads a second a strut at full speed on High (a narrow sheet off the leading edge either side, the rooster
		// tail off the trailing edge), 2.5x on Ultra's pool.
		S.SheetsPerS = 45.0 * K * D;
		S.DropsPerS = 35.0 * K * D;
		S.MistPerS = 10.0 * K * D;
		// The tail stands 0.3-0.8 m at 15-20 kn (Moth footage): up at 1.5-3.5 m/s at full speed.
		S.UpMin = 0.6 + 0.9 * K;
		S.UpMax = 1.2 + 2.3 * K;
		S.ForwardMin = 0.25;
		S.ForwardMax = 0.6;
		S.Side = 0.3 + 0.5 * K;
		S.SizeMin = 0.02 + 0.02 * K;
		S.SizeMax = 0.05 + 0.07 * K;
		S.LifeMin = 0.3;
		S.LifeMax = 0.6 + 0.3 * K;
		return S;
	}

	FStrutKick StrutKickFor(double Speed)
	{
		FStrutKick K;
		if (Speed < 2.0) return K;
		const double F = Smooth(2.0, 8.0, Speed);
		K.bKick = true;
		K.Radius = 0.08;
		K.Down = 0.05 * F;     // m/s a frame (a few frames a grid step): a thin V, a fraction of a hull's
		K.Foam = 0.35 + 0.35 * F;
		return K;
	}

	double BowPeelFor(double HullFroude, double SlamPulse)
	{
		return std::max(Smooth(0.38, 0.55, HullFroude), 0.6 * std::clamp(SlamPulse, 0.0, 1.0));
	}

	void PeelSection(double U, double ShoulderU, double ShoulderReach, double ShoulderHeight, double Width,
		double& OutReach, double& OutHeight)
	{
		OutReach = ShoulderReach;
		OutHeight = ShoulderHeight;
		if (U <= ShoulderU || ShoulderU >= 1.0) return;
		const double S = std::min((U - ShoulderU) / (1.0 - ShoulderU), 1.0);
		const double L = std::max(std::min(1.5 * ShoulderHeight, 0.45 * Width), 0.0);
		const double A0 = kPeelStartDeg * kDeg, Turn = kPeelTurnDeg * kDeg;
		// A circular arc of length L turning by Turn: its direction A0 - Turn s, so x' = L cos, z' = L sin.
		OutReach = ShoulderReach + L / Turn * (std::sin(A0) - std::sin(A0 - Turn * S));
		OutHeight = ShoulderHeight + L / Turn * (std::cos(A0 - Turn * S) - std::cos(A0));
	}
}
