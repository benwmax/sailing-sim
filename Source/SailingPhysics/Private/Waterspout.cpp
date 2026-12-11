#include "Waterspout.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace
	{
		double Smooth(double A, double B, double X)
		{
			const double T = std::clamp((X - A) / (B - A), 0.0, 1.0);
			return T * T * (3.0 - 2.0 * T);
		}
		// The Burgers-Rott vortex's peak: at r = 1.1209 rc, v = kPeakShape G / (2 pi rc).
		constexpr double kPeakShape = 0.6382;
	}

	double FWaterspout::LifeFrac(double T) const
	{
		if (!(LifeSeconds > 0.0)) return 1.0;
		return std::clamp((T - StartTime) / LifeSeconds, 0.0, 1.0);
	}

	EWaterspoutStage FWaterspout::StageAt(double T) const
	{
		if (!Alive(T)) return EWaterspoutStage::None;
		const double F = LifeFrac(T);
		if (F < kSpiralAt) return EWaterspoutStage::DarkSpot;
		if (F < kSprayAt) return EWaterspoutStage::Spiral;
		if (F < kMatureAt) return EWaterspoutStage::SprayRing;
		if (F < kDecayAt) return EWaterspoutStage::Mature;
		return EWaterspoutStage::Decay;
	}

	double FWaterspout::Strength(double T) const
	{
		if (!Alive(T)) return 0.0;
		const double F = LifeFrac(T);
		// The dark spot is a weak swirl (0.2), the spiral half grown, the spray ring all but full; decay lets it go.
		const double Grow = 0.2 * Smooth(0.0, 0.03, F) + 0.25 * Smooth(kSpiralAt, kSprayAt, F) + 0.55 * Smooth(kSprayAt, kMatureAt, F);
		const double Fade = 1.0 - Smooth(kDecayAt, 1.0, F);
		return Grow * Fade;
	}

	double FWaterspout::FunnelReach(double T) const
	{
		if (!Alive(T)) return 0.0;
		const double F = LifeFrac(T);
		// A funnel cloud lowers from the base from the spiral stage on and touches the water as it matures.
		return Smooth(0.5 * (kSpiralAt + kSprayAt), kMatureAt, F) * (1.0 - Smooth(0.92, 1.0, F));
	}

	double FWaterspout::SprayRing(double T) const
	{
		if (!Alive(T)) return 0.0;
		const double F = LifeFrac(T);
		return Smooth(kSprayAt - 0.02, kSprayAt + 0.04, F) * (1.0 - Smooth(kDecayAt + 0.05, 0.97, F));
	}

	double FWaterspout::Unravel(double T) const
	{
		return Alive(T) ? Smooth(kDecayAt - 0.02, 1.0, LifeFrac(T)) : 0.0;
	}

	double FWaterspout::FunnelTipS(double T) const
	{
		// Lowering from the cloud as FunnelReach grows; touched down at 0.02 (the spray hides the last few metres).
		return 1.0 - 0.98 * FunnelReach(T);
	}

	double FWaterspout::FunnelRadiusAt(double S, double T) const
	{
		const double Sc = std::clamp(S, 0.0, 1.0);
		// Condensation marks the core's low pressure: at the foot a little over half the core (a rope a few metres across),
		// widening as the 2.5th power up the height to four cores, and a collar flaring to seven under the cloud base.
		const double Grow = 0.6 + 0.4 * Strength(T);
		const double Foot = 0.55 * CoreRadius * Grow;
		const double Top = 4.0 * CoreRadius;
		const double Collar = 3.0 * CoreRadius * Smooth(0.82, 1.0, Sc);
		// Unravelling, it thins to a rope (to 40%).
		return (Foot + (Top - Foot) * std::pow(Sc, 2.5) + Collar) * (1.0 - 0.6 * Unravel(T));
	}

	double FWaterspout::FunnelOpacityAt(double S, double T) const
	{
		if (!Alive(T)) return 0.0;
		const double Tip = FunnelTipS(T);
		if (S < Tip) return 0.0;
		// In over the lowest 3% of the cloud base above the tip (about 20 m: the spray skirt's height, so they overlap); into
		// the cloud over the top 15% (to 30%: the base hides it).
		const double In = Smooth(Tip, std::min(Tip + 0.03, 1.0), S);
		const double Top = 1.0 - 0.7 * Smooth(0.85, 1.0, S);
		// Unravelling, it breaks into pieces: gaps that grow along the height (seeded, slowly moving), and the whole fades.
		const double U = Unravel(T);
		const double Wave = 0.5 + 0.5 * std::sin(S * 23.0 + 6.2832 * Seed + 0.15 * (T - StartTime));
		const double Gaps = 1.0 - U * Smooth(0.25, 0.6, Wave * U + 0.2 * U);
		return std::clamp(In * Top * Gaps * (1.0 - 0.5 * U), 0.0, 1.0);
	}

	double FWaterspout::SprayRingRadius(double T) const
	{
		return (10.0 + 10.0 * Seed) * (0.4 + 0.6 * SprayRing(T)) * (0.5 + 0.5 * Strength(T)) * std::sqrt(CoreRadius / 8.0);
	}

	double FWaterspout::SprayRingHeight(double T) const
	{
		return (8.0 + 12.0 * Strength(T)) * SprayRing(T);
	}

	Vec3 FWaterspout::FootAt(double T) const
	{
		const double Age = std::max(T - StartTime, 0.0);
		// A slow wander off its drift: two sines across and along the drift, periods 2.5 to 5 minutes.
		const double P1 = 150.0 + 150.0 * Seed, P2 = 230.0 + 70.0 * (1.0 - Seed);
		const double DriftL = std::sqrt(DriftX * DriftX + DriftY * DriftY);
		const double Ax = DriftL > 1e-6 ? DriftX / DriftL : 1.0, Ay = DriftL > 1e-6 ? DriftY / DriftL : 0.0;
		const double Across = WanderM * std::sin(2.0 * kPi * Age / P1 + 6.0 * Seed);
		const double Along = 0.5 * WanderM * std::sin(2.0 * kPi * Age / P2 + 3.0 + 4.0 * Seed);
		// (Starting at the start: the sines' values at age 0 taken off, so it forms where it was placed.)
		const double Across0 = WanderM * std::sin(6.0 * Seed), Along0 = 0.5 * WanderM * std::sin(3.0 + 4.0 * Seed);
		const double DA = Across - Across0, DL = Along - Along0;
		return Vec3(X0 + DriftX * Age + Ax * DL - Ay * DA, Y0 + DriftY * Age + Ay * DL + Ax * DA, 0.0);
	}

	Vec3 FWaterspout::TopAt(double T) const
	{
		// The cloud runs ahead of the foot, which the sea drags: about 15 s of drift as it stands, up to two and a half minutes
		// as it decays (the tilted, roped-out funnel).
		const double Lead = 15.0 + 135.0 * Unravel(T);
		const Vec3 Foot = FootAt(T);
		return Vec3(Foot.X + DriftX * Lead, Foot.Y + DriftY * Lead, CloudBaseM);
	}

	Vec3 FWaterspout::AxisAt(double Z, double T) const
	{
		const Vec3 Foot = FootAt(T), Top = TopAt(T);
		const double S = std::clamp(Z / std::max(CloudBaseM, 1.0), 0.0, 1.0);
		// The lower part stands nearly upright and the upper leans: the lean grows as s^1.6.
		const double B = std::pow(S, 1.6);
		return Vec3(Foot.X + (Top.X - Foot.X) * B, Foot.Y + (Top.Y - Foot.Y) * B, Z);
	}

	double FWaterspout::Circulation() const
	{
		return PeakWindMs * 2.0 * kPi * CoreRadius / kPeakShape;
	}

	double FWaterspout::TangentialAt(double R, double Rc, double G)
	{
		if (!(R > 1e-6) || !(Rc > 1e-6)) return 0.0;
		return G / (2.0 * kPi * R) * (1.0 - std::exp(-(R * R) / (Rc * Rc)));
	}

	Vec3 FWaterspout::AirAt(double X, double Y, double Z, double T) const
	{
		const double S = Strength(T);
		if (!(S > 0.0)) return Vec3();
		const Vec3 Axis = AxisAt(std::max(Z, 0.0), T);
		const double Dx = X - Axis.X, Dy = Y - Axis.Y;
		const double R = std::sqrt(Dx * Dx + Dy * Dy);
		const double Reach = kReachCores * CoreRadius;
		if (R >= 2.0 * Reach) return Vec3();
		const double Height = 1.0 - Smooth(200.0, std::max(CloudBaseM, 201.0), Z);
		const double Vt = S * TangentialAt(R, CoreRadius, Circulation()) * (1.0 - Smooth(Reach, 2.0 * Reach, R)) * Height;
		if (!(R > 1e-6)) return Vec3(0.0, 0.0, S * 0.4 * PeakWindMs);
		const double Ux = Dx / R, Uy = Dy / R;
		// Counterclockwise seen from above (Spin +1) with +X north and +Y east: north of the axis the air runs west, so the
		// swirl is (Uy, -Ux) times Spin. Inflow at the surface, a quarter of the swirl, gone by 30 m.
		const double Inflow = 0.25 * Vt * std::exp(-std::max(Z, 0.0) / 30.0);
		const double Up = S * 0.4 * PeakWindMs * std::exp(-(R * R) / (CoreRadius * CoreRadius)) * Height;
		return Vec3(Spin * Uy * Vt - Ux * Inflow, -Spin * Ux * Vt - Uy * Inflow, Up);
	}

	Vec3 FWaterspoutField::AirAt(double X, double Y, double Z, double T) const
	{
		Vec3 Sum;
		for (int I = 0; I < Num; ++I)
		{
			const Vec3 A = Spouts[I].AirAt(X, Y, Z, T);
			Sum.X += A.X;
			Sum.Y += A.Y;
		}
		return Sum;
	}

	bool FWaterspoutField::Add(const FWaterspout& S)
	{
		if (Num >= kMax) return false;
		Spouts[Num++] = S;
		return true;
	}

	void FWaterspoutField::RemoveDead(double T)
	{
		int Kept = 0;
		for (int I = 0; I < Num; ++I)
		{
			if (T < Spouts[I].StartTime + Spouts[I].LifeSeconds && T >= Spouts[I].StartTime - 1.0) Spouts[Kept++] = Spouts[I];
		}
		Num = Kept;
	}

	double FWaterspoutSpawner::Uniform()
	{
		// SplitMix64: seeded, the same on every compiler.
		State += 0x9E3779B97F4A7C15ull;
		uint64_t Z = State;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		Z ^= Z >> 31;
		return double(Z >> 11) * (1.0 / 9007199254740992.0);
	}

	FWaterspout FWaterspoutSpawner::Make(double X, double Y, double T, double DownwindX, double DownwindY, double CloudBaseM, const double U[6])
	{
		FWaterspout S;
		S.X0 = X;
		S.Y0 = Y;
		S.StartTime = T;
		S.LifeSeconds = 240.0 + 840.0 * U[0];
		const double L = std::sqrt(DownwindX * DownwindX + DownwindY * DownwindY);
		const double Dx = L > 1e-9 ? DownwindX / L : 1.0, Dy = L > 1e-9 ? DownwindY / L : 0.0;
		const double Drift = 4.0 + 4.0 * U[1];
		S.DriftX = Dx * Drift;
		S.DriftY = Dy * Drift;
		S.CoreRadius = 6.0 + 5.0 * U[2];
		S.PeakWindMs = 24.0 + 10.0 * U[3];
		S.Spin = U[4] < 0.7 ? 1.0 : -1.0;
		S.Seed = U[5];
		S.WanderM = 25.0 + 35.0 * U[5];
		S.CloudBaseM = std::clamp(CloudBaseM, 300.0, 1500.0);
		return S;
	}

	void FWaterspoutSpawner::Update(double T, double PerHour, double BoatX, double BoatY, double DownwindX, double DownwindY, double CloudBaseM, FWaterspoutField& Field)
	{
		Field.RemoveDead(T);
		if (!(PerHour > 0.0))
		{
			NextAt = -1.0;
			return;
		}
		// (A clock that jumped back, or the first frame: draw the next arrival from now.)
		// The first one of a session comes within a minute (a player who picked the card wants to see one), then Poisson.
		if (!bStarted) { NextAt = T + Uniform() * FirstWithinS; bStarted = true; }
		else if (NextAt < 0.0 || T < LastT) NextAt = T + -std::log(std::max(1.0 - Uniform(), 1e-12)) * 3600.0 / PerHour;
		LastT = T;
		if (T < NextAt) return;
		NextAt = T + -std::log(std::max(1.0 - Uniform(), 1e-12)) * 3600.0 / PerHour;
		if (Field.Num >= kMaxAlive) return;
		const double L = std::sqrt(DownwindX * DownwindX + DownwindY * DownwindY);
		const double Dx = L > 1e-9 ? DownwindX / L : 1.0, Dy = L > 1e-9 ? DownwindY / L : 0.0;
		const double Upwind = 1500.0 + 2000.0 * Uniform();
		const double Across = (Uniform() * 2.0 - 1.0) * 1500.0;
		double U[6];
		for (double& V : U) V = Uniform();
		Field.Add(Make(BoatX - Dx * Upwind - Dy * Across, BoatY - Dy * Upwind + Dx * Across, T, Dx, Dy, CloudBaseM, U));
	}
}
