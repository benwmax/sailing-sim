#include "KelvinWake.h"
#include "Traffic.h"

#include <cmath>
#include <algorithm>

namespace Sailing
{
	namespace
	{
		constexpr double kTransverseShare = 0.35;
		// One stationary wave of the pattern (psi from t = tan psi) at track-frame point (x, y), added to the outputs in the
		// track frame. Weight: everything but the wavelength's own weights (decay, edge, near and far fades).
		void AddWave(double T, double Speed, double Length, double x, double y, double Weight, double& H, double& Gx, double& Gy)
		{
			const double CosPsi = 1.0 / std::sqrt(1.0 + T * T);
			const double SinPsi = T * CosPsi;
			const double K = kGravity / (Speed * Speed * CosPsi * CosPsi);
			const double Lambda = 2.0 * kPi / K;
			// Too short to see past her own disturbance (3% of her length, 0.4 m at least), and the long transverse waves of a
			// fast small boat (past 1.5 lengths) die away (Rabaud and Moisy 2013).
			const double MinLambda = std::max(0.03 * Length, 0.4);
			const double Short = SmoothStep(MinLambda, 2.0 * MinLambda, Lambda);
			const double Ratio = Lambda / (1.5 * Length);
			const double Long = 1.0 / (1.0 + Ratio * Ratio * Ratio * Ratio);
			const double A = Weight * Short * Long;
			if (A <= 1e-6) return;
			const double Ay = std::fabs(y);
			const double Phase = K * (x * CosPsi + Ay * SinPsi);
			const double C = std::cos(Phase), S = std::sin(Phase);
			H += A * C;
			// The phase is stationary in psi here, so its gradient is k (cos psi, sign(y) sin psi).
			Gx += -A * S * K * CosPsi;
			Gy += -A * S * K * SinPsi * (y < 0.0 ? -1.0 : 1.0);
		}
	}

	void FKelvinWake::Add(const FWakeSource& S, double X, double Y, double T, double& InOutHeight, double& InOutVz, double& InOutSlopeX, double& InOutSlopeY)
	{
		if (S.Amplitude <= 0.0 || S.Speed < 0.3 || S.Length <= 0.0) return;
		// Where she is now: carried on from T0 with her velocity over the ground.
		const double Dt = T - S.T0;
		const double PX = S.X + S.VX * Dt, PY = S.Y + S.VY * Dt;
		const double Fx = std::cos(S.Heading), Fy = std::sin(S.Heading);
		const double Dx = X - PX, Dy = Y - PY;
		const double x = Dx * Fx + Dy * Fy;     // along her heading (negative astern)
		const double y = -Dx * Fy + Dy * Fx;    // to starboard
		const double Behind = -x;
		if (Behind <= 0.0) return;
		const double R = std::sqrt(x * x + y * y);
		if (R >= FadeEndM) return;
		const double L = S.Length;
		// Fades: in from a quarter to one length astern (the wake grid's near field), out over 1-1.5 km.
		const double Fade = SmoothStep(0.25 * L, 1.0 * L, R) * (1.0 - SmoothStep(FadeStartM, FadeEndM, R));
		if (Fade <= 0.0) return;
		const double Theta = std::atan2(std::fabs(y), Behind);
		// Past the Kelvin angle the waves die within two or three degrees (the pattern's edge, smoothed).
		const double Over = std::max(Theta - KelvinAngle, 0.0) / (1.0 * kDegToRad);
		const double Edge = std::exp(-Over * Over);
		if (Edge < 1e-4) return;
		const double TanTh = std::min(std::tan(std::min(Theta, KelvinAngle)), 0.9999 * std::tan(KelvinAngle));
		const double Q = std::min(Theta / KelvinAngle, 1.0);
		const double Base = S.Amplitude * Fade * Edge;
		double H = 0.0, Gx = 0.0, Gy = 0.0;
		const double Rr = std::max(R, L);
		if (TanTh < 1e-6)
		{
			AddWave(0.0, S.Speed, L, x, y, Base * kTransverseShare * std::sqrt(L / Rr), H, Gx, Gy);
		}
		else
		{
			const double Disc = std::sqrt(std::max(1.0 - 8.0 * TanTh * TanTh, 0.0));
			const double TTrans = (1.0 - Disc) / (4.0 * TanTh);
			const double TDiv = (1.0 + Disc) / (4.0 * TanTh);
			// The transverse waves fade out toward the edge of the V, where the two systems meet in the cusp.
			// A third as tall as the diverging ones: inside the V a passing ship leaves a low swell, and a boat she passed
			// settles within a minute or so instead of riding her transverse train for the whole 1.5 km.
			const double TransW = kTransverseShare * (1.0 - SmoothStep(0.7, 1.0, Q));
			AddWave(TTrans, S.Speed, L, x, y, Base * TransW * std::sqrt(L / Rr), H, Gx, Gy);
			AddWave(TDiv, S.Speed, L, x, y, Base * std::cbrt(L / Rr), H, Gx, Gy);
		}
		// Track frame to the map frame.
		const double SlopeX = Gx * Fx - Gy * Fy;
		const double SlopeY = Gx * Fy + Gy * Fx;
		InOutHeight += H;
		InOutSlopeX += SlopeX;
		InOutSlopeY += SlopeY;
		// The pattern stands still in her frame: dh/dt = -(her velocity . grad h).
		InOutVz += -(S.VX * SlopeX + S.VY * SlopeY);
	}

	double FKelvinWake::Height(const FWakeSource& S, double X, double Y, double T)
	{
		double H = 0.0, Vz = 0.0, Sx = 0.0, Sy = 0.0;
		Add(S, X, Y, T, H, Vz, Sx, Sy);
		return H;
	}

	double FKelvinWake::ReachHeight(const FWakeSource& S, double X, double Y)
	{
		if (S.Amplitude <= 0.0 || S.Speed < 0.3 || S.Length <= 0.0) return 0.0;
		const double Dx = X - S.X, Dy = Y - S.Y;
		const double Ch = std::cos(S.Heading), Sh = std::sin(S.Heading);
		const double Along = Dx * Ch + Dy * Sh;          // ahead of her (negative astern)
		const double Across = std::fabs(-Dx * Sh + Dy * Ch);
		double R = 0.0;
		if (Along >= 0.0)
		{
			R = Across;                                   // her V sweeps over the point as she passes, at its offset
		}
		else
		{
			const double Th = std::atan2(Across, -Along);
			if (Th > KelvinAngle + 5.0 * kDegToRad) return 0.0;
			R = std::sqrt(Along * Along + Across * Across);
		}
		const double Fade = 1.0 - SmoothStep(FadeStartM, FadeEndM, R);
		return S.Amplitude * std::cbrt(S.Length / std::max(R, S.Length)) * Fade;
	}

	double FKelvinWake::AmplitudeFor(const FTrafficVessel& V)
	{
		if (V.IsSail() || V.bAnchored) return 0.0;
		// One length astern at her cruising speed (the brief's starting values, the ship's and tug's halved: at 0.5 m the
		// J/22 100 m off a 10 kn ship rolled 13 deg; tune by eye against the reference notes); slower, by the square of her speed (wave-making grows about as V^2), up to 1.5 times.
		double A0 = 0.0;
		switch (V.Kind)
		{
		case ETrafficKind::Ship: A0 = 0.25; break;       // ~0.45 m crest to trough 100 m off her track at 10 kn
		case ETrafficKind::TugAndTow: A0 = 0.15; break;
		case ETrafficKind::Trawler: A0 = 0.08; break;
		case ETrafficKind::Powerboat: A0 = 0.3; break;
		default: return 0.0;
		}
		const double Cruise = std::max(V.Power.Type.CruiseKnots * kKnot, 0.1);
		const double R = std::fabs(V.Power.Speed) / Cruise;
		return A0 * std::min(R * R, 1.5);
	}

	FWakeSource FKelvinWake::SourceFor(const FTrafficVessel& V, double T)
	{
		FWakeSource S;
		S.X = V.Power.X;
		S.Y = V.Power.Y;
		S.T0 = T;
		S.VX = V.Power.VX;
		S.VY = V.Power.VY;
		S.Heading = V.Power.Heading;
		S.Speed = std::max(V.Power.Speed, 0.0);
		S.Length = V.Power.Type.Length;
		S.Beam = V.Power.Type.Beam;
		S.Amplitude = AmplitudeFor(V);
		return S;
	}
}
