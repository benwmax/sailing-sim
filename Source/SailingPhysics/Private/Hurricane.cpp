#include "Hurricane.h"
#include "SailingMath.h"
#include <algorithm>
#include <cmath>

// docs/hurricane/. Keep every formula in step with Tools/weather/hurricane_profile.py (SailingSim.Physics.Hurricane.Golden).

namespace Sailing
{
	namespace
	{
		constexpr double kEuler = 2.71828182845904523536;
	}

	double FHurricane::HollandSpeed(double R, double Vmax, double Rmax, double InB)
	{
		if (R <= 1.0) return 0.0;
		const double Y = std::pow(Rmax / R, InB);
		return Vmax * std::sqrt(Y * std::exp(1.0 - Y));
	}

	void FHurricane::CentreAt(double T, double& OutX, double& OutY) const
	{
		const double D = TrackMs * TimeScale * (T - T0);
		OutX = X0 + std::cos(TrackDeg * kDegToRad) * D;
		OutY = Y0 + std::sin(TrackDeg * kDegToRad) * D;
	}

	void FHurricane::Polar(double X, double Y, double T, double& OutR, double& OutBearing) const
	{
		double Cx, Cy;
		CentreAt(T, Cx, Cy);
		const double Dx = X - Cx, Dy = Y - Cy;
		OutR = std::sqrt(Dx * Dx + Dy * Dy);
		OutBearing = std::atan2(Dy, Dx);
	}

	double FHurricane::InflowDeg(double R) const
	{
		return Lerp(kInflowInnerDeg, kInflowOuterDeg, SmoothStep(RmaxM, 1.5 * RmaxM, R));
	}

	double FHurricane::CentralDropHpa() const
	{
		const double Vmax = VmaxKnots * kKnot;
		return Vmax * Vmax * kAirDensity * kEuler / B / 100.0;
	}

	double FHurricane::BandPresence(double X, double Y, double T) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		const double Rm = RmaxM;
		if (R < 0.5 * Rm) return 0.0;
		const double Env = SmoothStep(kBandInner * Rm, (kBandInner + 0.7) * Rm, R) * (1.0 - SmoothStep(0.6 * kBandOuter * Rm, kBandOuter * Rm, R));
		if (Env <= 0.0) return 0.0;
		// Counterclockwise angle is minus the bearing (the map frame's bearings run clockwise). Trailing spirals: along an arm
		// the angle falls as the radius grows, and the pattern turns cyclonically.
		const double Phi = -Th;
		const double Spiral = std::log(R / Rm) / std::tan(kBandPitchDeg * kDegToRad);
		const double Turn = 2.0 * kPi * (T - T0) / kBandPeriodS;
		const double P = kBandArms * (Phi + Spiral - Turn) + BandPhase;
		const double C = std::cos(P);
		const long long K = (long long)std::floor((P + kPi) / (2.0 * kPi));
		const int Arm = int(((K % kBandArms) + kBandArms) % kBandArms);
		static constexpr double Strength[kBandArms] = { 1.0, 0.75, 0.6 };
		// Convective cells strung along each band (bursts of heavy rain), drifting along it.
		const double Cells = 0.7 + 0.3 * std::sin(3.0 * Spiral + 0.7 * P + 2.0 * kPi * (T - T0) / 900.0);
		return Env * Strength[Arm] * SmoothStep(0.55, 0.9, C) * Cells;
	}

	double FHurricane::EyewallPresence(double X, double Y, double T) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		const double Z = (R / RmaxM - kEyewallR) / kEyewallW;
		return std::exp(-0.5 * Z * Z) * SmoothStep(kEyeR * RmaxM, (kEyeR + 0.25) * RmaxM, R);
	}

	void FHurricane::WindAt(double X, double Y, double T, double& OutVx, double& OutVy) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		const double Vmax = VmaxKnots * kKnot;
		double V = HollandSpeed(R, Vmax, RmaxM, B);
		V *= 1.0 + kBandWindBoost * BandPresence(X, Y, T);
		// Cyclonic: the point's bearing less 90 deg, turned further in toward the centre by the inflow.
		const double Motion = Th - 0.5 * kPi - InflowDeg(R) * kDegToRad;
		OutVx = V * std::cos(Motion);
		OutVy = V * std::sin(Motion);
		const double A = kAsymmetry * TrackMs * (Vmax > 0.0 ? V / Vmax : 0.0);
		OutVx += A * std::cos(TrackDeg * kDegToRad);
		OutVy += A * std::sin(TrackDeg * kDegToRad);
	}

	void FHurricane::WindKnotsFrom(double X, double Y, double T, double& OutKnots, double& OutFromDeg) const
	{
		double Vx, Vy;
		WindAt(X, Y, T, Vx, Vy);
		OutKnots = std::sqrt(Vx * Vx + Vy * Vy) / kKnot;
		OutFromDeg = std::fmod(std::atan2(Vy, Vx) * kRadToDeg + 180.0 + 360.0, 360.0);
	}

	double FHurricane::GustFactorAt(double X, double Y, double T) const
	{
		return kGustFactor + kBandGustAdd * BandPresence(X, Y, T);
	}

	double FHurricane::RainRateAt(double X, double Y, double T) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		const double Rm = RmaxM;
		const double Eye = SmoothStep(kEyeR * Rm, (kEyeR + 0.25) * Rm, R);
		const double Cdo = (1.0 - SmoothStep(0.7 * kCdoR * Rm, kCdoR * Rm, R)) * Eye;
		const double Outer = (1.0 - SmoothStep(4.0 * Rm, 10.0 * Rm, R)) * Eye;
		const double Rate = std::max(kEyewallMmH * EyewallPresence(X, Y, T), kBandMmH * BandPresence(X, Y, T));
		return std::max(std::max(Rate, kCdoMmH * Cdo), kOuterMmH * Outer);
	}

	double FHurricane::DeckPresence(double X, double Y, double T) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		const double Rm = RmaxM;
		const double Eye = SmoothStep(kEyeR * Rm, (kEyeR + 0.25) * Rm, R);
		const double Cdo = (1.0 - SmoothStep(0.7 * kCdoR * Rm, kCdoR * Rm, R)) * Eye;
		const double Between = 0.45 * (1.0 - SmoothStep(6.0 * Rm, 12.0 * Rm, R)) * Eye;
		// A band's cloud is solid wherever it rains at all (its presence is the rain's strength, which peaks near 0.6).
		return std::min(1.0, std::max(std::max(EyewallPresence(X, Y, T), 2.0 * BandPresence(X, Y, T)), std::max(Cdo, Between)));
	}

	EHurricaneZone FHurricane::ZoneAt(double X, double Y, double T) const
	{
		if (!bActive) return EHurricaneZone::Outside;
		double R, Th;
		Polar(X, Y, T, R, Th);
		if (R < (kEyeR + 0.1) * RmaxM) return EHurricaneZone::Eye;
		if (EyewallPresence(X, Y, T) > 0.5) return EHurricaneZone::Eyewall;
		if (BandPresence(X, Y, T) > 0.3) return EHurricaneZone::RainBand;
		if (R < 12.0 * RmaxM) return EHurricaneZone::OuterBands;
		return EHurricaneZone::Outside;
	}

	const char* FHurricane::ZoneName(EHurricaneZone Zone)
	{
		switch (Zone)
		{
		case EHurricaneZone::OuterBands: return "outer bands";
		case EHurricaneZone::RainBand: return "rain band";
		case EHurricaneZone::Eyewall: return "eyewall";
		case EHurricaneZone::Eye: return "eye";
		default: return "";
		}
	}

	void FHurricane::SeaAt(double X, double Y, double T, double CapM, double& OutWindHs, double& OutWindTp, double& OutSwellHs, double& OutSwellTp, double& OutSwellFromDeg) const
	{
		double R, Th;
		Polar(X, Y, T, R, Th);
		double Vx, Vy;
		WindAt(X, Y, T, Vx, Vy);
		const double U = std::max(std::sqrt(Vx * Vx + Vy * Vy), 1.0);
		// The wind sea: JONSWAP's fetch-limited growth on an equivalent fetch about the distance to the centre (waves in a
		// moving storm stay longer under its wind: Young 1988), no higher than fully developed (Pierson-Moskowitz).
		const double Fetch = Clamp(R, 50000.0, 300000.0);
		const double Xi = kGravity * Fetch / (U * U);
		OutWindHs = std::min(0.0016 * U * U / kGravity * std::sqrt(Xi), 0.21 * U * U / kGravity);
		OutWindTp = 1.0 / (3.5 * kGravity / U * std::pow(Xi, -0.33));
		// The storm's swell from its core (Hsu et al. 2000), from the centre's direction, longer farther out.
		const double Hmax = 0.2 * CentralDropHpa();
		OutSwellHs = Hmax * std::min(1.0, std::sqrt(2.0 * RmaxM / std::max(R, 1.0)));
		OutSwellTp = Lerp(11.0, 14.0, SmoothStep(2.0 * RmaxM, 8.0 * RmaxM, R));
		OutSwellFromDeg = std::fmod(Th * kRadToDeg + 180.0 + 360.0, 360.0);
		const double Total = std::sqrt(OutWindHs * OutWindHs + OutSwellHs * OutSwellHs);
		if (CapM > 0.0 && Total > CapM)
		{
			const double S = CapM / Total;
			OutWindHs *= S;
			OutSwellHs *= S;
		}
	}

	double FHurricane::PlaceForWind(double BoatX, double BoatY, double StartKnots, double FromDeg, double EyeMinutes)
	{
		bActive = true;
		T0 = 0.0;
		TimeScale = 1.0;
		StartKnots = Clamp(StartKnots, 20.0, 0.95 * VmaxKnots);
		// Symmetric first guess for the distance (outside Rmax, where the profile falls with the radius).
		double Lo = RmaxM, Hi = 40.0 * RmaxM;
		for (int I = 0; I < 60; ++I)
		{
			const double Mid = 0.5 * (Lo + Hi);
			(HollandSpeed(Mid, VmaxKnots, RmaxM, B) > StartKnots ? Lo : Hi) = Mid;
		}
		double R = 0.5 * (Lo + Hi);
		double Toward = (FromDeg + 180.0) * kDegToRad;
		BandPhase = 0.0;
		for (int Round = 0; Round < 2; ++Round)
		{
			// Round 0 puts the storm, then picks the bands' phase; round 1 puts it again with that phase, so the band's extra
			// wind is counted exactly.
			for (int Iter = 0; Iter < 8; ++Iter)
			{
				const double Th = Toward + 0.5 * kPi + InflowDeg(R) * kDegToRad;   // the boat's bearing from the centre
				TrackDeg = EyeMinutes > 0.0 ? std::fmod(Th * kRadToDeg + 3600.0, 360.0) : std::fmod(Th * kRadToDeg - 45.0 + 3600.0, 360.0);
				double L = 0.5 * R, H = 2.0 * R;
				for (int I = 0; I < 50; ++I)
				{
					const double Mid = 0.5 * (L + H);
					X0 = BoatX - std::cos(Th) * Mid;
					Y0 = BoatY - std::sin(Th) * Mid;
					double Kn, From;
					WindKnotsFrom(BoatX, BoatY, 0.0, Kn, From);
					(Kn > StartKnots ? L : H) = Mid;
				}
				R = 0.5 * (L + H);
				X0 = BoatX - std::cos(Th) * R;
				Y0 = BoatY - std::sin(Th) * R;
				double Kn, From;
				WindKnotsFrom(BoatX, BoatY, 0.0, Kn, From);
				const double Err = std::fmod(From - FromDeg + 540.0, 360.0) - 180.0;
				Toward -= Err * kDegToRad;
			}
			if (EyeMinutes > 0.0) TimeScale = R / (TrackMs * EyeMinutes * 60.0);
			if (Round == 0)
			{
				double Best = 0.0, BestScore = -1e9;
				constexpr int Steps = 240;
				for (int I = 0; I < Steps; ++I)
				{
					BandPhase = 2.0 * kPi * I / Steps;
					const double Score = BandPresence(BoatX, BoatY, kBandArriveS) - 2.0 * BandPresence(BoatX, BoatY, 0.0);
					if (Score > BestScore) { BestScore = Score; Best = BandPhase; }
				}
				BandPhase = Best;
			}
		}
		return R;
	}
}
