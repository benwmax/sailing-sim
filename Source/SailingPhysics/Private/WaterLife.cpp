#include "WaterLife.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Sailing
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kTwoPi = 2.0 * kPi;
		constexpr double kG = 9.81;
		constexpr double kKnot = 0.514444;
		constexpr double kRefreshSeconds = 5.0;
		constexpr size_t kMaxEvents = 160;       // live events (most are far jumps that last a few seconds)
		constexpr size_t kMaxJumps = 256;        // fish in the air at once
		constexpr double kScatterSeconds = 1.5;  // a scattered school's last flurry
		constexpr double kBowCheckSeconds = 1.0;

		double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		double Smooth(double Edge0, double Edge1, double X)
		{
			const double T = Clamp01((X - Edge0) / (Edge1 - Edge0));
			return T * T * (3.0 - 2.0 * T);
		}
		double WrapPi(double A)
		{
			while (A > kPi) A -= kTwoPi;
			while (A < -kPi) A += kTwoPi;
			return A;
		}
		double Exponential(FPortableRandom& R, double Mean) { return -Mean * std::log(std::max(1e-12, 1.0 - R.Uniform01())); }
		int IntIn(FPortableRandom& R, int Lo, int Hi) { return Hi <= Lo ? Lo : Lo + int(R.Uniform01() * double(Hi - Lo + 1) * 0.999999); }
		bool Has(const std::string& S, const char* Part) { return S.find(Part) != std::string::npos; }
		/** Dawn and dusk light (0 at night and from about 20 degrees of sun up): fish jump and feed more then. */
		double LowSun(double Elev) { return Smooth(-6.0, -1.0, Elev) * (1.0 - Smooth(10.0, 20.0, Elev)); }
		constexpr uint32_t kWet = HabOpenWater | HabShallows;
	}

	FWaterLifeBudget WaterLifeBudgetForTier(int Tier)
	{
		switch (Tier)
		{
		case 0: return {4, 24};
		case 1: return {8, 48};
		case 2: return {16, 96};
		default: return {24, 160};
		}
	}

	FWaterProfile WaterProfileFor(const FWaterAnimal& A)
	{
		// Start values (docs/wildlife-2/README.md has the sources); every rate is per km^2 of the animal's habitat in range, an
		// hour, at month weight 1 and full activity. Tune against video, as the birds were.
		FWaterProfile P;
		switch (A.Style)
		{
		case EWaterStyle::Jumper:
			P.SeeM = std::min(1500.0, 2200.0 * A.SizeM);
			P.EventsPerKm2Hour = 200.0;
			P.JumpsMin = 1; P.JumpsMax = 2; P.JumpUpMin = 0.2; P.JumpUpMax = 0.6; P.JumpSpeedMs = 2.0; P.FlopShare = 0.5;
			if (Has(A.Id, "mullet"))
			{
				// the bay's classic splash: two or three jumps in a row, 0.3 to 1 m up, often landing on the side. Galveston's
				// striped mullet jump everywhere; Marseille's thicklips mostly in the harbours.
				P.EventsPerKm2Hour = A.Water == "salt" && Has(A.Id, "striped") ? 1200.0 : 500.0;
				P.JumpsMin = 1; P.JumpsMax = 3; P.JumpUpMin = 0.3; P.JumpUpMax = 1.0; P.JumpSpeedMs = 2.5;
				P.GapMin = 0.8; P.GapMax = 3.0; P.FlopShare = 0.55;
			}
			else if (Has(A.Id, "gar") || Has(A.Id, "carp"))
			{
				// gar roll up to gulp air (a back and a swirl); carp and buffalo splash in the spring shallows
				P.EventsPerKm2Hour = 120.0;
				P.RollShare = 0.6; P.JumpsMin = 1; P.JumpsMax = 2; P.JumpUpMin = 0.15; P.JumpUpMax = 0.5; P.JumpSpeedMs = 1.5;
				P.FlopShare = 0.75; P.GapMin = 2.0; P.GapMax = 6.0;
			}
			if (A.Kind == "ray")
			{
				// devil rays leap up to about 2 m and land flat, sometimes a few times
				P.EventsPerKm2Hour = 0.6;
				P.SeeM = 1500.0; P.JumpsMin = 1; P.JumpsMax = 3; P.JumpUpMin = 1.0; P.JumpUpMax = 2.0; P.JumpSpeedMs = 3.0;
				P.FlopShare = 1.0; P.GapMin = 3.0; P.GapMax = 10.0; P.MinDepthM = 10.0;
			}
			P.MinDepthM = std::max(P.MinDepthM, 0.3);
			break;
		case EWaterStyle::School:
			P.SeeM = 1500.0;
			P.BaitM = std::min(0.15, A.SizeM);
			P.EventsPerKm2Hour = 1.5;
			if (Has(A.Id, "shad"))
			{
				// flickers and flips; boils when white bass and hybrid stripers drive them up (half the schools)
				P.EventsPerKm2Hour = 2.0; P.BaitM = 0.12; P.PredatorM = 0.35; P.PredatorShare = 0.5;
				P.SchoolRadiusMin = 4.0; P.SchoolRadiusMax = 15.0; P.LifeMin = 30.0; P.LifeMax = 180.0; P.FlickersPerSecond = 3.0;
			}
			else if (Has(A.Id, "menhaden") || Has(A.Id, "anchovy"))
			{
				// nervous water: a dark patch flickering at the surface, pelicans and gulls diving into it
				P.EventsPerKm2Hour = 3.0; P.BaitM = 0.12; P.PredatorM = 0.0; P.PredatorShare = 0.0;
				P.SchoolRadiusMin = 6.0; P.SchoolRadiusMax = 25.0; P.LifeMin = 60.0; P.LifeMax = 300.0; P.FlickersPerSecond = 5.0;
			}
			else if (A.SizeM >= 0.5)
			{
				// jacks, Spanish mackerel, tuna, bonito: the predators are the row; bait bursts out of the water ahead of them
				P.EventsPerKm2Hour = A.SizeM >= 0.9 ? 0.4 : 0.8;
				P.BaitM = 0.08; P.PredatorM = A.SizeM; P.PredatorShare = 1.0;
				P.SchoolRadiusMin = A.SizeM >= 0.9 ? 10.0 : 5.0; P.SchoolRadiusMax = A.SizeM >= 0.9 ? 30.0 : 20.0;
				P.LifeMin = 30.0; P.LifeMax = 150.0; P.FlickersPerSecond = 4.0;
			}
			P.FleeM = 15.0;
			P.MinDepthM = 1.0;
			break;
		case EWaterStyle::Fin:
			P.SeeM = 900.0;
			P.EventsPerKm2Hour = 0.25;
			P.FinUpM = 0.16 * A.SizeM;   // a 1.6 m blacktip's dorsal stands about 0.25 m
			P.CruiseMs = 1.0; P.LifeMin = 10.0; P.LifeMax = 30.0; P.FleeM = 30.0; P.MinDepthM = 1.0;
			if (A.Kind == "shark") { P.LeapShare = 0.08; P.SpinTurns = 2.5; P.JumpUpMin = 1.0; P.JumpUpMax = 2.5; P.JumpSpeedMs = 4.0; }
			if (Has(A.Id, "sunfish"))
			{
				// the ocean sunfish basks on its side or drifts with its tall dorsal flopping side to side
				P.EventsPerKm2Hour = 0.3; P.FinUpM = 0.2 * A.SizeM; P.CruiseMs = 0.3; P.FlopHz = 0.4;
				P.LifeMin = 30.0; P.LifeMax = 90.0; P.FleeM = 15.0; P.MinDepthM = 20.0;
			}
			break;
		case EWaterStyle::Head:
			if (A.Water == "fresh")
			{
				// sliders, cooters and softshells pop a head up by docks and in the shallows, shy of a boat
				P.SeeM = 300.0; P.EventsPerKm2Hour = 80.0; P.HeadUpM = 0.06; P.HeadSecondsMin = 3.0; P.HeadSecondsMax = 12.0;
				P.SurfacingsMin = 1; P.SurfacingsMax = 3; P.FleeM = 25.0; P.MinDepthM = 0.2;
			}
			else
			{
				// sea turtles breathe a few seconds with the head and the top of the shell up
				P.SeeM = 400.0; P.EventsPerKm2Hour = A.bRare ? 1.0 : 2.0; P.HeadUpM = 0.12; P.HeadSecondsMin = 5.0; P.HeadSecondsMax = 25.0;
				P.SurfacingsMin = 1; P.SurfacingsMax = 3; P.bShell = true; P.FleeM = 20.0; P.MinDepthM = 1.0;
			}
			break;
		default: break;
		}
		return P;
	}

	double FWaterLife::WeatherFactor(const FWaterAnimal& A, const FWildlifeConditions& C)
	{
		// a breeze's chop hides a splash long before 20 kn (whitecaps from about 12); a boil still shows (and its birds)
		const double Calm = 1.0 - Smooth(10.0, 18.0, C.WindKn);
		const double Rain = 1.0 - 0.7 * Smooth(0.5, 4.0, C.RainMmH);
		double F = (A.Style == EWaterStyle::School ? 0.2 + 0.8 * Calm : 0.05 + 0.95 * Calm) * Rain;
		if (Has(A.Id, "sunfish")) F *= 1.0 - 0.8 * Smooth(6.0, 14.0, C.WindKn);   // basks in calm water
		return F;
	}

	void FWaterLife::Reset(const FWildlifeTable& InTable, uint64_t Seed)
	{
		Table = InTable;
		BaseSeed = Seed;
		Rng.Reseed(HashCombine(Seed, 0x5741544552ull));   // its own stream: the birds' don't move when water life changes
		NextId = 1;
		Events.clear();
		Jumps.clear();
		LiveRings.clear();
		Drawn.clear();
		NewSplashes.clear();
		BirdSplashes.clear();
		DrawnRings.clear();
		FeedSpots.clear();
		const size_t N = Table.WaterLife.size();
		Profiles.clear();
		for (const FWaterAnimal& A : Table.WaterLife) Profiles.push_back(WaterProfileFor(A));
		RatePerS.assign(N, 0.0);
		StartedBy.assign(N, 0);
		Waiting.resize(N);
		for (size_t I = 0; I < N; ++I) Waiting[I] = Exponential(Rng, 1.0);
		RefreshT = 1e9;
		BowT = 0.0;
		St = FStats();
	}

	double FWaterLife::ExpectedPerHour(int Animal, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, double North, double East) const
	{
		if (Animal < 0 || Animal >= int(Table.WaterLife.size())) return 0.0;
		const FWaterAnimal& A = Table.WaterLife[size_t(Animal)];
		const FWaterProfile& P = Profiles[size_t(Animal)];
		std::vector<std::pair<uint32_t, double>> H;
		Map.Histogram(North, East, P.SeeM, H);
		double Area = 0.0;
		for (const auto& E : H) if ((E.first & A.Habitats) && (E.first & kWet)) Area += E.second;
		const int M = std::max(1, std::min(12, C.Month)) - 1;
		double Act = ActivityAt(A.Activity, C.LocalHour, C.SunElevationDeg);
		if (A.Style == EWaterStyle::Jumper || A.Style == EWaterStyle::School) Act *= 1.0 + 0.6 * LowSun(C.SunElevationDeg);
		return P.EventsPerKm2Hour * Area * A.Months[M] * Act * WeatherFactor(A, C) * DensityScale;
	}

	void FWaterLife::Refresh(const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, const FBirdObservers& Obs)
	{
		RefreshT = 0.0;
		LastCamN = Obs.CamNorth;
		LastCamE = Obs.CamEast;
		for (size_t I = 0; I < Table.WaterLife.size(); ++I)
			RatePerS[I] = ExpectedPerHour(int(I), C, Map, Obs.CamNorth, Obs.CamEast) / 3600.0;
	}

	bool FWaterLife::WaterAt(const FWildlifeHabitatMap& Map, double N, double E, double MinDepthM) const
	{
		if (!(Map.BitsAt(N, E) & kWet)) return false;
		return (FineHeight ? FineHeight(N, E) : Map.HeightAt(N, E)) < -MinDepthM;
	}

	const FBirdObservers::FBoat* FWaterLife::BoatNear(const FBirdObservers& Obs, double N, double E, double WithinM, double MinSpeedMs) const
	{
		const FBirdObservers::FBoat* Best = nullptr;
		double BestD = WithinM;
		for (const FBirdObservers::FBoat& B : Obs.Boats)
		{
			if (B.SpeedMs < MinSpeedMs) continue;
			const double D = std::hypot(B.North - N, B.East - E);
			if (D < BestD) { BestD = D; Best = &B; }
		}
		return Best;
	}

	void FWaterLife::Splash(double N, double E, double SizeM, double Strength, ESplashKind Kind, double Heading, double Speed)
	{
		FWaterSplash S;
		S.North = N; S.East = E;
		S.SizeM = float(SizeM);
		S.Strength = float(Clamp01(Strength));
		S.Kind = Kind;
		S.HeadingRad = float(Heading);
		S.SpeedMs = float(Speed);
		NewSplashes.push_back(S);
	}

	void FWaterLife::Ring(double N, double E, double SizeM, double Strength)
	{
		// a ring needs glassy to light water to show: gone in a breeze's chop
		const double S = Strength * (1.0 - Smooth(8.0, 16.0, WindKn));
		if (S < 0.05) return;
		FRingLive R;
		R.N = N; R.E = E;
		const double Sz = std::min(1.5, std::max(0.05, SizeM));
		R.R0 = 0.1 + 0.25 * Sz;
		R.Speed = 0.2 + 0.25 * std::min(1.0, Sz);   // small rings creep out at a few tenths of a m/s
		R.Life = 2.5 + 3.0 * Sz;
		R.Strength = S;
		R.Key = HashCombine(BaseSeed, NextId++);
		if (LiveRings.size() >= size_t(std::max(8, Budget.Rings * 3)))
			LiveRings.erase(LiveRings.begin());   // the oldest goes
		LiveRings.push_back(R);
	}

	void FWaterLife::AddBirdSplashes(const std::vector<FBirdSplash>& In)
	{
		for (const FBirdSplash& B : In)
		{
			FWaterSplash S;
			S.North = B.North; S.East = B.East;
			S.SizeM = B.SizeM;
			S.Kind = B.bPlunge ? ESplashKind::Plunge : ESplashKind::Landing;
			S.Strength = B.bPlunge ? 1.0f : 0.4f;
			BirdSplashes.push_back(S);
		}
	}

	bool FWaterLife::LandsInWater(double N, double E, double& Heading, double Reach) const
	{
		if (!CurMap) return true;
		for (int Try = 0; Try < 2; ++Try)
		{
			const double H = Heading + (Try ? kPi : 0.0);
			if (WaterAt(*CurMap, N + Reach * std::cos(H), E + Reach * std::sin(H), 0.1)) { Heading = WrapPi(H); return true; }
		}
		return false;
	}

	void FWaterLife::LaunchJump(FEvent& Ev, double N, double E, double Heading, double SizeM, double UpM, double Speed,
		bool bFlop, double Spin, FPortableRandom& R)
	{
		if (Jumps.size() >= kMaxJumps) return;
		if (!WaterAt(*CurMap, N, E, 0.1) || !LandsInWater(N, E, Heading, Speed * 2.0 * std::sqrt(2.0 * std::max(0.03, UpM) / kG) + 0.5 * SizeM)) return;
		FJump J;
		J.N = N; J.E = E;
		J.Heading = Heading;
		J.Speed = Speed;
		J.UpM = std::max(0.03, UpM);
		J.Air = 2.0 * std::sqrt(2.0 * J.UpM / kG);
		J.SizeM = SizeM;
		J.bFlop = bFlop;
		J.Roll = bFlop ? (R.Uniform01() < 0.5 ? -1.0 : 1.0) * R.Uniform(1.0, 1.5) : R.Uniform(-0.2, 0.2);
		J.Spin = Spin;
		J.Animal = uint16_t(Ev.Animal);
		J.Key = (Ev.Id << 16) | uint64_t(Ev.SubKey++ & 0xFFFFu);
		Jumps.push_back(J);
		Splash(N, E, SizeM, 0.35, ESplashKind::Exit, Heading, Speed);
		Ring(N, E, SizeM, 0.6);
	}

	void FWaterLife::Flicker(FEvent& Ev, double N, double E, double Heading, double SizeM, double UpM)
	{
		if (Jumps.size() >= kMaxJumps || !WaterAt(*CurMap, N, E, 0.1) || !LandsInWater(N, E, Heading, 1.0)) return;
		++St.Flickers;
		FJump J;
		J.N = N; J.E = E;
		J.Heading = Heading;
		J.Speed = Ev.Rng.Uniform(0.8, 2.0);
		J.UpM = std::max(0.03, UpM);
		J.Air = 2.0 * std::sqrt(2.0 * J.UpM / kG);
		J.SizeM = SizeM;
		J.bFlop = Ev.Rng.Uniform01() < 0.6;   // bait flips and lands any way up
		J.Roll = Ev.Rng.Uniform(-1.5, 1.5);
		J.Animal = uint16_t(Ev.Animal);
		J.Key = (Ev.Id << 16) | uint64_t(Ev.SubKey++ & 0xFFFFu);
		Jumps.push_back(J);
		Splash(N, E, SizeM, 0.3, ESplashKind::Flicker, Heading, J.Speed);
		Ring(N, E, SizeM, 0.35);
	}

	bool FWaterLife::Start(int Animal, const FWildlifeConditions&, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		const FWaterAnimal& A = Table.WaterLife[size_t(Animal)];
		const FWaterProfile& P = Profiles[size_t(Animal)];
		FEvent Ev;
		Ev.Animal = Animal;
		Ev.Style = A.Style;
		Ev.Id = NextId++;
		Ev.Rng.Reseed(HashCombine(BaseSeed, Ev.Id));
		bool bFound = false;
		for (int Try = 0; Try < 8 && !bFound; ++Try)
		{
			double N = 0.0, E = 0.0;
			if (!Map.Pick(A.Habitats & (HabAll & ~HabSky), Obs.CamNorth, Obs.CamEast, 0.0, P.SeeM, Ev.Rng, N, E)) break;
			if (!WaterAt(Map, N, E, P.MinDepthM)) continue;
			Ev.N = N; Ev.E = E;
			bFound = true;
		}
		if (!bFound) return false;
		Ev.Heading = Ev.Rng.Uniform(-kPi, kPi);
		switch (A.Style)
		{
		case EWaterStyle::Jumper:
			Ev.Steps = IntIn(Ev.Rng, P.JumpsMin, P.JumpsMax);
			Ev.bRoll = Ev.Rng.Uniform01() < P.RollShare;
			Ev.NextT = 0.0;
			Ev.Life = 60.0;   // ends after its last jump lands
			break;
		case EWaterStyle::School:
			Ev.Radius = Ev.Rng.Uniform(P.SchoolRadiusMin, P.SchoolRadiusMax);
			Ev.Life = Ev.Rng.Uniform(P.LifeMin, P.LifeMax);
			Ev.bPredators = Ev.Rng.Uniform01() < P.PredatorShare;
			break;
		case EWaterStyle::Fin:
			if (Ev.Rng.Uniform01() < P.LeapShare)
			{
				// a spinner shark's leap out of the bait: one spinning jump
				Ev.Style = EWaterStyle::Jumper;
				Ev.Steps = 1;
				Ev.NextT = 0.0;
				Ev.Life = 60.0;
				break;
			}
			Ev.Life = Ev.Rng.Uniform(P.LifeMin, P.LifeMax);
			Ev.bUp = true;
			++St.Fins;
			break;
		case EWaterStyle::Head:
			Ev.Steps = IntIn(Ev.Rng, P.SurfacingsMin, P.SurfacingsMax);
			Ev.NextT = 0.0;
			Ev.Life = 1e9;
			break;
		default: return false;
		}
		Events.push_back(Ev);
		++St.Started;
		++StartedBy[size_t(Animal)];
		return true;
	}

	void FWaterLife::StepEvent(FEvent& Ev, double Dt, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		const FWaterAnimal& A = Table.WaterLife[size_t(Ev.Animal)];
		const FWaterProfile& P = Profiles[size_t(Ev.Animal)];
		Ev.T += Dt;
		if (std::hypot(Ev.N - Obs.CamNorth, Ev.E - Obs.CamEast) > FarM + 300.0) { Ev.bDone = true; return; }
		switch (Ev.Style)
		{
		case EWaterStyle::Jumper:
		{
			if (Ev.Step >= Ev.Steps) { if (Ev.T >= Ev.NextT) Ev.bDone = true; return; }
			if (Ev.T < Ev.NextT) return;
			const bool bLeap = A.Style == EWaterStyle::Fin;   // a spinner shark
			if (!WaterAt(Map, Ev.N, Ev.E, 0.1)) { Ev.bDone = true; return; }
			if (Ev.bRoll)
			{
				// a back rolls up and over: no air, a swirl and a ring
				if (Jumps.size() < kMaxJumps)
				{
					FJump J;
					J.N = Ev.N; J.E = Ev.E;
					J.Heading = Ev.Heading;
					J.Speed = 0.6;
					J.UpM = 0.08 * A.SizeM;
					J.Air = 0.9 + 0.6 * A.SizeM;
					J.SizeM = A.SizeM;
					J.bBack = true;
					J.Animal = uint16_t(Ev.Animal);
					J.Key = (Ev.Id << 16) | uint64_t(Ev.SubKey++ & 0xFFFFu);
					Jumps.push_back(J);
					Splash(Ev.N, Ev.E, A.SizeM, 0.25, ESplashKind::Swirl, Ev.Heading, 0.6);
					Ring(Ev.N, Ev.E, A.SizeM, 0.8);
				}
				++St.Rolls;
				Ev.NextT = Ev.T + 1.5 + 0.6 * A.SizeM + Ev.Rng.Uniform(P.GapMin, P.GapMax);
			}
			else
			{
				const double Up = Ev.Rng.Uniform(P.JumpUpMin, P.JumpUpMax);
				const double Speed = P.JumpSpeedMs * Ev.Rng.Uniform(0.8, 1.2);
				const bool bFlop = Ev.Rng.Uniform01() < (bLeap ? 1.0 : P.FlopShare);
				LaunchJump(Ev, Ev.N, Ev.E, Ev.Heading, A.SizeM, Up, Speed, bFlop, bLeap ? P.SpinTurns : 0.0, Ev.Rng);
				++St.Jumps;
				const double Air = 2.0 * std::sqrt(2.0 * Up / kG);
				// the next jump starts a little on from where this one lands, about the same way
				const double On = Speed * Air + Ev.Rng.Uniform(1.0, 3.0);
				Ev.N += On * std::cos(Ev.Heading);
				Ev.E += On * std::sin(Ev.Heading);
				Ev.Heading = WrapPi(Ev.Heading + Ev.Rng.Uniform(-0.5, 0.5));
				Ev.NextT = Ev.T + Air + Ev.Rng.Uniform(P.GapMin, P.GapMax);
				if (!WaterAt(Map, Ev.N, Ev.E, 0.1)) Ev.Steps = Ev.Step + 1;   // heading ashore: that was the last
			}
			++Ev.Step;
			if (Ev.Step >= Ev.Steps) Ev.NextT = Ev.T + 2.0;   // the last one's in the air: wait for it to land
			return;
		}
		case EWaterStyle::School:
		{
			// the school drifts (driven faster with predators under it) and its patch grows, holds and fades
			const double Drift = Ev.bPredators ? 0.9 : 0.4;
			Ev.Heading = WrapPi(Ev.Heading + 0.15 * std::sin(0.11 * Ev.T + double(Ev.Id % 13)) * Dt);
			Ev.N += Drift * std::cos(Ev.Heading) * Dt;
			Ev.E += Drift * std::sin(Ev.Heading) * Dt;
			if (!WaterAt(Map, Ev.N, Ev.E, 0.5)) Ev.Heading = WrapPi(Ev.Heading + kPi * Dt);
			if (!Ev.bScatter)
			{
				Ev.Intensity = Smooth(0.0, 8.0, Ev.T) * (1.0 - Smooth(Ev.Life - 15.0, Ev.Life, Ev.T));
				if (const FBirdObservers::FBoat* B = BoatNear(Obs, Ev.N, Ev.E, Ev.Radius + P.FleeM, 1.0))
				{
					// a boat ran through it: the bait sprays away from her and the school goes down
					Ev.bScatter = true;
					Ev.ScatterT = 0.0;
					Ev.ScatterFrom = std::atan2(Ev.E - B->East, Ev.N - B->North);
					++St.Scattered;
				}
			}
			if (Ev.bScatter)
			{
				Ev.ScatterT += Dt;
				Ev.Intensity = std::max(0.0, 1.0 - Ev.ScatterT / (kScatterSeconds + 2.0));
				if (Ev.ScatterT < kScatterSeconds)
				{
					Ev.FlickerAcc += Dt * 14.0;
					while (Ev.FlickerAcc >= 1.0)
					{
						Ev.FlickerAcc -= 1.0;
						const double R = Ev.Radius * std::sqrt(Ev.Rng.Uniform01());
						const double At = Ev.Rng.Uniform(-kPi, kPi);
						const double H = Ev.ScatterFrom + Ev.Rng.Uniform(-1.0, 1.0);
						Flicker(Ev, Ev.N + R * std::cos(At), Ev.E + R * std::sin(At), H, P.BaitM * Ev.Rng.Uniform(0.8, 1.2), Ev.Rng.Uniform(0.05, 0.3));
					}
				}
				if (Ev.ScatterT > kScatterSeconds + 2.0) Ev.bDone = true;
				return;
			}
			if (Ev.T >= Ev.Life) { Ev.bDone = true; return; }
			// flickers over the patch, more over a bigger one and when it's boiling
			Ev.FlickerAcc += Dt * P.FlickersPerSecond * Ev.Intensity * std::max(0.4, Ev.Radius / 10.0) * (Ev.bPredators ? 1.3 : 1.0);
			while (Ev.FlickerAcc >= 1.0)
			{
				Ev.FlickerAcc -= 1.0;
				const double R = Ev.Radius * std::sqrt(Ev.Rng.Uniform01());
				const double At = Ev.Rng.Uniform(-kPi, kPi);
				Flicker(Ev, Ev.N + R * std::cos(At), Ev.E + R * std::sin(At), Ev.Rng.Uniform(-kPi, kPi),
					P.BaitM * Ev.Rng.Uniform(0.8, 1.2), Ev.Rng.Uniform(0.03, 0.2));
			}
			if (Ev.bPredators && P.PredatorM > 0.0)
			{
				// predators burst through: a bigger fish out of the water, bait spraying ahead of it
				Ev.BurstAcc += Dt * 0.35 * Ev.Intensity;
				while (Ev.BurstAcc >= 1.0)
				{
					Ev.BurstAcc -= 1.0;
					const double R = Ev.Radius * std::sqrt(Ev.Rng.Uniform01());
					const double At = Ev.Rng.Uniform(-kPi, kPi);
					const double PN = Ev.N + R * std::cos(At), PE = Ev.E + R * std::sin(At);
					const double H = Ev.Rng.Uniform(-kPi, kPi);
					LaunchJump(Ev, PN, PE, H, P.PredatorM, Ev.Rng.Uniform(0.2, 0.8), 3.0, Ev.Rng.Uniform01() < 0.4, 0.0, Ev.Rng);
					++St.Bursts;
					const int Bait = IntIn(Ev.Rng, 3, 7);
					for (int K = 0; K < Bait; ++K)
					{
						const double BA = H + Ev.Rng.Uniform(-0.6, 0.6);
						const double BD = Ev.Rng.Uniform(0.5, 2.5);
						Flicker(Ev, PN + BD * std::cos(BA), PE + BD * std::sin(BA), BA, P.BaitM, Ev.Rng.Uniform(0.1, 0.4));
					}
				}
			}
			return;
		}
		case EWaterStyle::Fin:
		{
			// cruising with a slow S, then down
			Ev.Heading = WrapPi(Ev.Heading + 0.25 * std::sin(0.35 * Ev.T + double(Ev.Id % 7)) * Dt);
			Ev.N += P.CruiseMs * std::cos(Ev.Heading) * Dt;
			Ev.E += P.CruiseMs * std::sin(Ev.Heading) * Dt;
			if (!WaterAt(Map, Ev.N, Ev.E, 0.6)) Ev.Heading = WrapPi(Ev.Heading + 1.5 * Dt);
			if (Ev.T < Ev.Life - 1.5 && BoatNear(Obs, Ev.N, Ev.E, P.FleeM, 0.5))
			{
				Ev.Life = Ev.T + 1.5;
				++St.Dived;
				++St.FinsDived;
			}
			if (Ev.T >= Ev.Life)
			{
				Splash(Ev.N, Ev.E, A.SizeM * 0.5, 0.2, ESplashKind::Swirl, Ev.Heading, P.CruiseMs);
				Ring(Ev.N, Ev.E, A.SizeM * 0.5, 0.5);
				Ev.bDone = true;
			}
			return;
		}
		case EWaterStyle::Head:
		{
			if (Ev.bUp)
			{
				Ev.UpT += Dt;
				// a little paddling about while up
				Ev.N += 0.1 * std::cos(Ev.Heading) * Dt;
				Ev.E += 0.1 * std::sin(Ev.Heading) * Dt;
				bool bDown = Ev.UpT >= Ev.UpFor;
				if (!bDown && BoatNear(Obs, Ev.N, Ev.E, P.FleeM, 0.3))
				{
					bDown = true;
					Ev.Steps = Ev.Step;   // a boat: down and gone
					++St.Dived;
					++St.HeadsDived;
				}
				if (bDown)
				{
					Ev.bUp = false;
					Splash(Ev.N, Ev.E, A.SizeM * 0.4, 0.3, ESplashKind::Swirl, Ev.Heading, 0.2);
					Ring(Ev.N, Ev.E, A.SizeM * 0.4, 0.7);
					if (Ev.Step >= Ev.Steps) { Ev.bDone = true; return; }
					Ev.NextT = Ev.T + Ev.Rng.Uniform(4.0, 15.0);
					// it comes up again a few metres on
					const double On = Ev.Rng.Uniform(2.0, 8.0);
					Ev.Heading = WrapPi(Ev.Heading + Ev.Rng.Uniform(-1.0, 1.0));
					const double NN = Ev.N + On * std::cos(Ev.Heading), NE = Ev.E + On * std::sin(Ev.Heading);
					if (WaterAt(Map, NN, NE, P.MinDepthM)) { Ev.N = NN; Ev.E = NE; }
				}
				return;
			}
			if (Ev.Step >= Ev.Steps) { Ev.bDone = true; return; }
			if (Ev.T >= Ev.NextT)
			{
				Ev.bUp = true;
				Ev.UpT = 0.0;
				Ev.UpFor = Ev.Rng.Uniform(P.HeadSecondsMin, P.HeadSecondsMax);
				++Ev.Step;
				++St.Heads;
				Ring(Ev.N, Ev.E, A.SizeM * 0.3, 0.4);
			}
			return;
		}
		default: Ev.bDone = true; return;
		}
	}

	void FWaterLife::StepJumps(double Dt)
	{
		for (FJump& J : Jumps) J.T += Dt;
		size_t W = 0;
		for (size_t I = 0; I < Jumps.size(); ++I)
		{
			FJump& J = Jumps[I];
			if (J.T >= J.Air)
			{
				const double N = J.N + J.Speed * J.Air * std::cos(J.Heading), E = J.E + J.Speed * J.Air * std::sin(J.Heading);
				if (!J.bBack)
				{
					const bool bBait = J.SizeM < 0.2;
					const ESplashKind K = bBait ? ESplashKind::Flicker : (J.bFlop ? ESplashKind::Flop : ESplashKind::Entry);
					// a flat landing throws up a sheet; a clean entry a small crown; more for a higher fall
					const double Strength = (J.bFlop ? 0.8 : 0.45) * std::min(1.0, 0.5 + J.UpM);
					Splash(N, E, J.SizeM, Strength, K, J.Heading, J.Speed);
					Ring(N, E, J.SizeM, J.bFlop ? 1.0 : 0.7);
				}
				continue;
			}
			if (W != I) Jumps[W] = J;
			++W;
		}
		Jumps.resize(W);
	}

	void FWaterLife::StepBowScatter(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		// Small fish in the shallows scatter ahead of a boat's bow (the plan's reactions): now and then a little flurry off
		// each side, 6 to 15 m ahead, from the school in season that lives there.
		BowT -= Dt;
		if (BowT > 0.0) return;
		BowT = kBowCheckSeconds;
		const FBirdObservers::FBoat* Boat = nullptr;
		for (const FBirdObservers::FBoat& B : Obs.Boats) if (B.bPlayer) Boat = &B;
		if (!Boat || Boat->SpeedMs < BowScatterKn * kKnot) return;
		const double Ahead = Rng.Uniform(6.0, 15.0);
		const double N = Boat->North + Ahead * std::cos(Boat->HeadingRad), E = Boat->East + Ahead * std::sin(Boat->HeadingRad);
		const uint32_t Bits = Map.BitsAt(N, E);
		if (!(Bits & kWet) || Map.HeightAt(N, E) > -0.3) return;
		const int M = std::max(1, std::min(12, C.Month)) - 1;
		int Best = -1;
		double BestW = 0.0;
		for (size_t I = 0; I < Table.WaterLife.size(); ++I)
		{
			const FWaterAnimal& A = Table.WaterLife[I];
			if (A.Style != EWaterStyle::School || !(A.Habitats & Bits) || A.SizeM > 0.3) continue;
			const double W = A.Months[M] * ActivityAt(A.Activity, C.LocalHour, C.SunElevationDeg) * WeatherFactor(A, C);
			if (W > BestW) { BestW = W; Best = int(I); }
		}
		const bool bShallow = (Bits & HabShallows) != 0;
		if (Best < 0 || Rng.Uniform01() >= 0.3 * BestW * (bShallow ? 1.0 : 0.25) * DensityScale) return;
		FEvent Ev;
		Ev.Animal = Best;
		Ev.Style = EWaterStyle::School;
		Ev.Id = NextId++;
		Ev.Rng.Reseed(HashCombine(BaseSeed, Ev.Id));
		Ev.N = N; Ev.E = E;
		Ev.Heading = Boat->HeadingRad;
		Ev.Radius = Rng.Uniform(1.5, 4.0);
		Ev.Life = 10.0;
		Ev.bScatter = true;
		Ev.ScatterFrom = Boat->HeadingRad;
		Events.push_back(Ev);
		++St.Scattered;
	}

	void FWaterLife::Update(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		NewSplashes.clear();
		WindKn = C.WindKn;
		CurMap = &Map;
		for (const FWaterSplash& B : BirdSplashes)
		{
			NewSplashes.push_back(B);
			Ring(B.North, B.East, B.SizeM * 0.5, B.Kind == ESplashKind::Plunge ? 1.0 : 0.5);
		}
		BirdSplashes.clear();
		if (Table.WaterLife.empty() || !Map.IsBuilt()) { Drawn.clear(); FeedSpots.clear(); DrawnRings.clear(); return; }
		Dt = std::max(0.0, std::min(Dt, 0.5));
		const double Moved = std::hypot(Obs.CamNorth - LastCamN, Obs.CamEast - LastCamE);
		if (Moved > 3000.0)
		{
			// a jump to another place: start again there
			Events.clear();
			Jumps.clear();
			LiveRings.clear();
		}
		RefreshT += Dt;
		if (RefreshT >= kRefreshSeconds || Moved > 200.0) Refresh(C, Map, Obs);

		// new events: a Poisson process per animal at its current rate
		for (size_t I = 0; I < Table.WaterLife.size(); ++I)
		{
			Waiting[I] -= RatePerS[I] * Dt;
			int Guard = 0;
			while (Waiting[I] <= 0.0 && Guard++ < 8)
			{
				Waiting[I] += Exponential(Rng, 1.0);
				if (Events.size() < kMaxEvents) Start(int(I), C, Obs, Map);
			}
		}
		for (FEvent& Ev : Events) StepEvent(Ev, Dt, Obs, Map);
		Events.erase(std::remove_if(Events.begin(), Events.end(), [](const FEvent& Ev) { return Ev.bDone; }), Events.end());
		StepBowScatter(Dt, C, Obs, Map);
		StepJumps(Dt);
		for (FRingLive& R : LiveRings) R.Age += Dt;
		LiveRings.erase(std::remove_if(LiveRings.begin(), LiveRings.end(), [](const FRingLive& R) { return R.Age >= R.Life; }), LiveRings.end());

		FeedSpots.clear();
		for (const FEvent& Ev : Events)
		{
			if (Ev.Style != EWaterStyle::School || Table.WaterLife[size_t(Ev.Animal)].Style != EWaterStyle::School) continue;
			// a boil with predators draws birds hardest; nervous water still pulls pelicans and gulls
			const double I = Ev.Intensity * (Ev.bPredators ? 1.0 : 0.6);
			if (I < 0.3 || Ev.bScatter) continue;
			FFeedingSpot S;
			S.North = Ev.N; S.East = Ev.E;
			S.RadiusM = Ev.Radius;
			S.Intensity = I;
			S.Id = Ev.Id;
			FeedSpots.push_back(S);
		}
		BuildDraw(Obs);
		St.Events = int(Events.size());
		St.RingsLive = int(LiveRings.size());
	}

	void FWaterLife::BuildDraw(const FBirdObservers& Obs)
	{
		Drawn.clear();
		std::vector<FWaterLifeDraw> All;
		auto InView = [&](double N, double E, double Up)
		{
			if (!Obs.bHasView) return true;
			const double DN = N - Obs.CamNorth, DE = E - Obs.CamEast, DU = Up - Obs.CamUp;
			const double L = std::sqrt(DN * DN + DE * DE + DU * DU);
			if (L < 1e-6) return true;
			return (DN * Obs.ViewNorth + DE * Obs.ViewEast + DU * Obs.ViewUp) / L >= Obs.ViewCosHalf;
		};
		auto Add = [&](FWaterLifeDraw D, double MaxM)
		{
			const double DN = D.North - Obs.CamNorth, DE = D.East - Obs.CamEast, DU = D.Up - Obs.CamUp;
			D.DistanceM = float(std::sqrt(DN * DN + DE * DE + DU * DU));
			if (D.DistanceM > MaxM) return;
			D.bInView = InView(D.North, D.East, D.Up);
			All.push_back(D);
		};
		for (const FJump& J : Jumps)
		{
			const double F = Clamp01(J.T / J.Air);
			FWaterLifeDraw D;
			D.North = J.N + J.Speed * J.T * std::cos(J.Heading);
			D.East = J.E + J.Speed * J.T * std::sin(J.Heading);
			D.HeadingRad = float(J.Heading);
			D.SizeM = float(J.SizeM);
			D.Animal = J.Animal;
			D.Key = J.Key;
			if (J.bBack)
			{
				// a back rolling up and over: its top rises a few centimetres, the body pitches from nose up to nose down
				D.Shape = EWaterShape::Back;
				D.Up = J.UpM * std::sin(kPi * F) - 0.05 * J.SizeM;
				D.PitchRad = float(0.6 * (1.0 - 2.0 * F));
				Add(D, BodyMaxM);
				continue;
			}
			D.Shape = EWaterShape::Fish;
			D.Up = 4.0 * J.UpM * F * (1.0 - F);
			// the body follows its path: nose up leaving, nose down going in (a fish rotates less than its path at the top)
			const double Vz = 4.0 * J.UpM * (1.0 - 2.0 * F) / std::max(0.05, J.Air);
			D.PitchRad = float(0.85 * std::atan2(Vz, std::max(0.3, J.Speed)));
			D.RollRad = float(J.Roll * Smooth(0.3, 1.0, F) + J.Spin * kTwoPi * F);
			D.Flex = float(std::sin(kTwoPi * (2.0 * J.T + double(J.Key % 5) * 0.2)) * (J.SizeM < 0.2 ? 0.8 : 0.35));
			Add(D, BodyMaxM);
		}
		for (const FEvent& Ev : Events)
		{
			const FWaterAnimal& A = Table.WaterLife[size_t(Ev.Animal)];
			const FWaterProfile& P = Profiles[size_t(Ev.Animal)];
			if (Ev.Style == EWaterStyle::Fin && !Ev.bDone)
			{
				FWaterLifeDraw D;
				D.Shape = EWaterShape::Fin;
				D.North = Ev.N; D.East = Ev.E;
				// rises over a second and a half, sinks over the last
				const double Rise = Smooth(0.0, 1.5, Ev.T) * (1.0 - Smooth(Ev.Life - 1.5, Ev.Life, Ev.T));
				D.Up = P.FinUpM * Rise;
				D.HeadingRad = float(Ev.Heading);
				D.RollRad = float(P.FlopHz > 0.0 ? 0.7 * std::sin(kTwoPi * P.FlopHz * Ev.T) : 0.0);
				D.SizeM = float(A.SizeM);
				D.Animal = uint16_t(Ev.Animal);
				D.Key = (Ev.Id << 16) | 0xFFFFu;
				if (D.Up > 0.01) Add(D, 1000.0);
			}
			else if (Ev.Style == EWaterStyle::Head && Ev.bUp)
			{
				const double Rise = Smooth(0.0, 0.4, Ev.UpT) * (1.0 - Smooth(Ev.UpFor - 0.6, Ev.UpFor, Ev.UpT));
				FWaterLifeDraw D;
				D.Shape = EWaterShape::Head;
				D.North = Ev.N; D.East = Ev.E;
				D.Up = P.HeadUpM * Rise;
				D.HeadingRad = float(Ev.Heading);
				D.PitchRad = 0.35f;
				D.SizeM = float(A.SizeM);
				D.Animal = uint16_t(Ev.Animal);
				D.Key = (Ev.Id << 16) | 0xFFFFu;
				if (D.Up > 0.005)
				{
					Add(D, 300.0);
					if (P.bShell)
					{
						// the shell's top, just awash, a little behind the head
						FWaterLifeDraw S = D;
						S.Shape = EWaterShape::Shell;
						const double Back = 0.45 * A.SizeM;
						S.North = Ev.N - Back * std::cos(Ev.Heading);
						S.East = Ev.E - Back * std::sin(Ev.Heading);
						S.Up = 0.03 * Rise;
						S.PitchRad = 0.0f;
						S.Key = (Ev.Id << 16) | 0xFFFEu;
						Add(S, 300.0);
					}
				}
			}
		}
		// in view first, then nearest, within the budget
		Rank.clear();
		for (size_t I = 0; I < All.size(); ++I)
			Rank.push_back({All[I].DistanceM * float(All[I].bInView ? 1.0 : ViewOutsideWeight), uint32_t(I)});
		const size_t Keep = std::min(Rank.size(), size_t(std::max(0, Budget.Bodies)));
		std::partial_sort(Rank.begin(), Rank.begin() + ptrdiff_t(Keep), Rank.end());
		for (size_t I = 0; I < Keep; ++I) Drawn.push_back(All[Rank[I].second]);
		St.Bodies = int(Drawn.size());

		DrawnRings.clear();
		Rank.clear();
		std::vector<FWaterRing> RingsAll;
		for (const FRingLive& R : LiveRings)
		{
			FWaterRing W;
			W.North = R.N; W.East = R.E;
			W.RadiusM = float(R.R0 + R.Speed * R.Age);
			const double Left = 1.0 - R.Age / R.Life;
			W.Alpha = float(R.Strength * Left * std::sqrt(Left));
			W.WidthM = float(0.04 + 0.12 * R.Speed * R.Age);
			W.Key = R.Key;
			const double D = std::hypot(R.N - Obs.CamNorth, R.E - Obs.CamEast);
			if (D > FarM || W.Alpha < 0.02) continue;
			Rank.push_back({float(D * (InView(R.N, R.E, 0.0) ? 1.0 : ViewOutsideWeight)), uint32_t(RingsAll.size())});
			RingsAll.push_back(W);
		}
		const size_t KeepR = std::min(Rank.size(), size_t(std::max(0, Budget.Rings)));
		std::partial_sort(Rank.begin(), Rank.begin() + ptrdiff_t(KeepR), Rank.end());
		for (size_t I = 0; I < KeepR; ++I) DrawnRings.push_back(RingsAll[Rank[I].second]);
		St.Rings = int(DrawnRings.size());
	}
}
