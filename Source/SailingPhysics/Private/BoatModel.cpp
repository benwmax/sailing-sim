#include "BoatModel.h"
#include "TracePhase.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Sailing
{
	namespace
	{
		// FBoatConfig::AddedResistanceCoef's speed term saturates at this Froude number (times its speed cap): 2 m/s on
		// the J/22's 5.79 m waterline, where the added resistance was first calibrated (docs/wave-physics/).
		constexpr double AddedResistanceFroude = 0.2654;
		// The waves' slope push takes each hull column's immersion below her mean waterplane averaged over this long:
		// longer than the encounter period of the waves that slope her (the maxi meets the gale's 7 s sea every 5 s
		// upwind), so the push is the linear one at her mean attitude, and still short enough to follow a tack's heel
		// or a capsize. From 6 s up the maxi's mean push in the gale stops changing; the J/22 stays neutral (her mean
		// push beating in 15 kn and running in 6 kn is under 1 N).
		constexpr double kSlopeVolumeSeconds = 8.0;
	}

	const char* BoatTypeName(EBoatType Type)
	{
		switch (Type)
		{
		case EBoatType::J22: return "J/22";
		case EBoatType::Sunfish: return "Sunfish";
		case EBoatType::ILCA7: return "ILCA 7 (Laser)";
		case EBoatType::Catalina22: return "Catalina 22";
		case EBoatType::Catalina30: return "Catalina 30";
		case EBoatType::Hobie16: return "Hobie 16";
		case EBoatType::Corsair880: return "Corsair 880";
		case EBoatType::Lagoon42: return "Leopard 45";
		case EBoatType::HR69: return "HR 69";
		case EBoatType::Maxi: return "Maxi 100";
		case EBoatType::Bluebonnet: return "Bluebonnet";
		case EBoatType::Commonwealth: return "Commonwealth";
		case EBoatType::Moth: return "Lacewing 11";
		default: return "Boat";
		}
	}

	const char* BoatDisplayName(EBoatType Type)
	{
		// Plain descriptive names (Bean, Dec 3 2026): no real class, builder or brand in player-facing text.
		switch (Type)
		{
		case EBoatType::J22: return "Club Keelboat 22";
		case EBoatType::Sunfish: return "Club Dinghy 14";
		case EBoatType::ILCA7: return "Racing Dinghy 14";
		case EBoatType::Catalina22: return "Weekender 22";
		case EBoatType::Catalina30: return "Cruiser 30";
		case EBoatType::Hobie16: return "Beach Cat 16";
		case EBoatType::Corsair880: return "Trimaran 29";
		case EBoatType::Lagoon42: return "Cruising Cat 45";
		case EBoatType::Maxi: return "Maxi 100";
		case EBoatType::Bluebonnet: return "Bluebonnet";
		case EBoatType::Commonwealth: return "Commonwealth";
		case EBoatType::Moth: return "Lacewing 11";
		case EBoatType::HR69: return "Veyrholm 69";   // her player-facing name (the save id stays HR69)
		default: return "Boat";
		}
	}

	void FHullShape::StationAt(double X, int& OutI, double& OutT) const
	{
		const int N = int(Stations.size());
		int I = 0;
		while (I < N - 2 && Stations[I + 1].X < X) ++I;
		OutI = I;
		OutT = Clamp((X - Stations[I].X) / std::max(Stations[I + 1].X - Stations[I].X, 1e-6), 0.0, 1.0);
	}

	double FHullShape::StationBottomZ(int I, double T, double AbsY) const
	{
		const FStation& A = Stations[I];
		const FStation& B = Stations[I + 1];
		const int N = int(std::min(A.Y.size(), B.Y.size()));
		double PrevY = Lerp(A.Y[0], B.Y[0], T), PrevZ = Lerp(A.Z[0], B.Z[0], T);
		if (AbsY <= PrevY) return PrevZ;
		for (int K = 1; K < N; ++K)
		{
			const double Y = Lerp(A.Y[K], B.Y[K], T), Z = Lerp(A.Z[K], B.Z[K], T);
			if (AbsY <= Y) return Lerp(PrevZ, Z, (AbsY - PrevY) / std::max(Y - PrevY, 1e-6));
			PrevY = Y;
			PrevZ = Z;
		}
		return PrevZ;
	}

	double FHullShape::DeckHalfBeam(double X) const
	{
		if (HasStations())
		{
			if (X > Stations.back().X || X < Stations.front().X) return 0.02;
			int I = 0; double T = 0.0;
			StationAt(X, I, T);
			return std::max(Lerp(Stations[I].Y.back(), Stations[I + 1].Y.back(), T), 0.02);
		}
		if (X > MaxBeamX)
		{
			const double U = (X - MaxBeamX) / (BowX - MaxBeamX + 0.02);
			return MaxHalfBeam * std::sqrt(std::max(0.0, 1.0 - U * U));
		}
		const double U = (MaxBeamX - X) / AftLength;
		return std::max(MaxHalfBeam - TransomBeamLoss * U * U, 0.02);
	}

	double FHullShape::SheerHeight(double X) const
	{
		if (HasStations())
		{
			int I = 0; double T = 0.0;
			StationAt(X, I, T);
			return Lerp(Stations[I].Sheer, Stations[I + 1].Sheer, T);
		}
		return SheerZ + SheerRise * std::max(0.0, (X - SheerRiseFromX) / std::max(BowX - SheerRiseFromX, 1e-3));
	}

	double FHullShape::KeelLineDepth(double X, double MainDepth) const
	{
		if (HasStations())
		{
			int I = 0; double T = 0.0;
			StationAt(X, I, T);
			return -StationBottomZ(I, T, 0.0) + (MainDepth - StationDepth);
		}
		const double D = MainDepth * DepthScale;
		const double U = (X - WaterlineMidX) / WaterlineHalfLength;
		if (std::fabs(U) <= 1.0)
		{
			return D * (1.0 - U * U) - DepthOffset;
		}
		return -(std::fabs(U) - 1.0) * WaterlineHalfLength * (U > 0.0 ? BowOverhangSlope : SternOverhangSlope) - DepthOffset;
	}

	double FHullShape::BottomZ(double X, double Y, double MainDepth) const
	{
		if (HasStations())
		{
			int I = 0; double T = 0.0;
			StationAt(X, I, T);
			return StationBottomZ(I, T, std::fabs(Y)) - (MainDepth - StationDepth);
		}
		const double D = KeelLineDepth(X, MainDepth);
		const double B = std::max(DeckHalfBeam(X), 1e-3);
		const double R = std::min(std::fabs(Y) / B, 1.0);
		const double RP = BilgePower == 4.0 ? R * R * R * R : std::pow(R, BilgePower);
		return -D + (D + SheerHeight(X)) * RP;
	}

	void BuildSail(FSailGeometry& Sail, int NumStrips, double ZFoot, double ZHead, double FootChord, double HeadChord,
		double RoachFraction, double LuffXFoot, double LuffXHead, double TargetArea)
	{
		Sail.NumStrips = NumStrips;
		if (NumStrips <= 0) { Sail.TotalArea = 0.0; return; }
		const double DZ = (ZHead - ZFoot) / NumStrips;
		double Area = 0.0;
		for (int I = 0; I < NumStrips; ++I)
		{
			FSailStripGeometry& S = Sail.Strips[I];
			const double H = (I + 0.5) / NumStrips;
			S.ZBottom = ZFoot + DZ * I;
			S.ZTop = S.ZBottom + DZ;
			S.HeightFraction = H;
			S.LuffX = Lerp(LuffXFoot, LuffXHead, H);
			S.Chord = Lerp(FootChord, HeadChord, H) + RoachFraction * FootChord * std::sin(kPi * H);
			S.Area = S.Chord * DZ;
			Area += S.Area;
		}
		const double Scale = TargetArea / Area;
		for (int I = 0; I < NumStrips; ++I)
		{
			Sail.Strips[I].Chord *= Scale;
			Sail.Strips[I].Area *= Scale;
		}
		Sail.TotalArea = TargetArea;
	}

	void FBoatConfig::BuildMain(int Reefs)
	{
		const int N = int(ReefLuffFraction.size());
		const int R = Reefs < 0 ? 0 : (Reefs > N ? N : Reefs);
		const double F = R == 0 ? 1.0 : ReefLuffFraction[R - 1];
		// A reef lowers the sail: the head comes down, the new foot (the reef cringle) is a little shorter.
		const double HeadZ = MainFootZ + (MainHeadZ - MainFootZ) * F;
		const double FootChord = MainFootChord * (0.9 + 0.1 * F);
		const int Strips = Main.NumStrips > 0 ? Main.NumStrips : 4;
		BuildSail(Main, Strips, MainFootZ, HeadZ, FootChord, MainHeadChord, MainRoach, MainLuffX, Lerp(MainLuffX, MainLuffXHead, F), MainArea * std::pow(F, 1.3));
		if (!ReefJibFraction.empty() && JibArea > 0.0 && Jib.NumStrips > 0)
		{
			// The smaller headsail for this reef, tacked at the same point: luff and foot each shrink by the square root.
			const int JR = std::min(R, int(ReefJibFraction.size()));
			const double JF = JR == 0 ? 1.0 : ReefJibFraction[JR - 1];
			const double S = std::sqrt(JF);
			BuildSail(Jib, Jib.NumStrips, JibFootZ, JibFootZ + (JibHeadZ - JibFootZ) * S, JibFootChord * S, JibHeadChord, 0.0, JibLuffX,
				Lerp(JibLuffX, JibLuffXHead, S), JibArea * JF);
		}
	}

	bool FBoatConfig::HasBoard() const
	{
		for (const FFoilDef& F : Foils) if (F.bRetractable) return true;
		return false;
	}

	namespace
	{
#include "J22HullData.inl"

		/** The J/22's hull: the hero model's sections (kJ22Sections), drawn as they are, so the boat that floats is the
		 *  boat the player sees (docs/shape-loop, Nov 10 2026: the class rules' Plan E). Physics, the water's hull clip
		 *  and (through BoatExport's hull_stations) the classic and berthed J/22 models all read the stations. The
		 *  parameters below are only the parametric fallback BoatExport also writes: they match the stations aft (widest
		 *  1.223 m a side at x -0.66, 0.61 at the transom), but their half-ellipse is fuller than the real bow (0.94
		 *  against 0.61 a side at x 2 m). */
		FHullShape J22Hull()
		{
			FHullShape H;
			for (const FJ22Section& S : kJ22Sections)
			{
				FHullShape::FStation St;
				St.X = S.X; St.Sheer = S.Sheer;
				St.Y.assign(S.Y, S.Y + kJ22SectionPoints);
				St.Z.assign(S.Z, S.Z + kJ22SectionPoints);
				H.StationDepth = std::max(H.StationDepth, -S.Z[0]);
				H.Stations.push_back(St);
			}
			H.MaxHalfBeam = 1.223; H.MaxBeamX = -0.66; H.AftLength = 2.75; H.TransomBeamLoss = 0.61;
			return H;
		}
	}

	FBoatConfig::FBoatConfig()
	{
		// J/22: LOA 22 ft 6 in, LWL 19 ft, beam 8 ft, 1,790 lb, 700 lb ballast. One hull, fin keel, transom rudder.
		Hulls.push_back(J22Hull());
		Staysail.NumStrips = 0; // only a ship has staysails (docs/frigate-physics/)

		// Residuary resistance per unit weight against Froude number. Shape follows the Delft series for a
		// light-displacement keelboat; tuned against the J/22 polar.
		Residuary = { { 0.00, 0.0000 }, { 0.10, 0.0002 }, { 0.15, 0.0005 }, { 0.20, 0.0012 }, { 0.25, 0.0025 }, { 0.30, 0.0050 },
			{ 0.35, 0.0100 }, { 0.40, 0.0220 }, { 0.45, 0.0480 }, { 0.50, 0.0800 }, { 0.55, 0.1000 }, { 0.60, 0.1100 },
			// Past the hump a displacement keelboat's wave drag keeps climbing (Delft series); she is not a planing hull.
			// Flat here, she surfed to 12.5 kn in 20 kn of wind; the references are bursts of 9-12 kn and rare peaks near
			// her 16 kn record (Phase 8: J22-H-003, J22-S-001).
			{ 0.70, 0.1400 }, { 0.80, 0.1700 }, { 0.90, 0.2000 }, { 1.00, 0.2300 } };

		// Balance (Phase 8): the keel's side force includes the canoe body's (folded into its area below), so the rudder
		// sits in the downwash of the lower-aspect hull-and-keel system, more than a bare fin's: 1.7 x. With the
		// heel-induced yaw, she carries the weather helm the tuning guides describe: about 1 deg of rudder at 6 kn,
		// 1.5 at 10, 4-5 at 15 kn, growing as she heels.
		KeelDownwashFactor = 1.7;
		HeelYawCoef = 0.06;
		// J/22 crews keep her nearly flat upwind: traveler down, backstay on, ease in the puffs past about 13 deg
		// (North Sails and Quantum J/22 guides).
		TrimHeelLimitDeg = 13.0;
		// With the rudder now carrying its share of the side force (and its drag), the hull's form factor comes back to
		// the ITTC norm for a fair keelboat hull: the earlier 1.10 was standing in for that missing rudder drag.
		FormFactor = 1.04;

		// Fin keel, 3 ft 10 in draft. The canoe body's own side force is folded into the keel's area.
		FFoilDef Keel;
		Keel.Role = EFoilRole::Keel;
		// Swept fin. Its centre (the keel and canoe body's centre of lateral resistance, a balance knob) moved aft with the
		// sails when the mast went to its class position (boat kit phase 2: 0.70 -> 0.45), which holds the Phase 8 helm:
		// upwind rudder angles within 0.1 deg of before.
		Keel.Params.Center = Vec3(0.45, 0.0, -0.70);
		Keel.Params.Area = 0.95;
		Keel.Params.Chord = 0.80;
		Keel.Params.EffectiveAspectRatio = 3.0;
		Keel.Params.StallAngleDeg = 16.0;
		Keel.Params.ProfileDrag = 0.008;
		Keel.VentStartDeg = 60.0; Keel.VentEndDeg = 85.0; Keel.VentDepth = 0.9;
		// The fin's foot, from the class keel template (boat kit phase 3): at MPC the trailing edge is 3.00 to 3.03 m
		// forward of the hull datum and the chord 0.59 to 0.62 m, which in this frame runs from x -0.49 to +0.11. The
		// boat touches bottom there, not under the balance knob above.
		Keel.ContactLeadingX = 0.11; Keel.ContactTrailingX = -0.49;
		Foils.push_back(Keel);

		// Transom-hung rudder.
		FFoilDef Rudder;
		Rudder.Role = EFoilRole::Rudder;
		Rudder.Params.Center = Vec3(-3.00, 0.0, -0.45);
		Rudder.Params.Area = 0.34;
		Rudder.Params.Chord = 0.36;
		Rudder.Params.EffectiveAspectRatio = 3.0;
		Rudder.Params.StallAngleDeg = 14.0;
		Rudder.Params.ProfileDrag = 0.008;
		Rudder.VentStartDeg = 30.0; Rudder.VentEndDeg = 55.0; Rudder.VentDepth = 0.8; // ventilation
		Foils.push_back(Rudder);

		// Fractional sloop: P 25.0 ft, E 9.75 ft, I 26.0 ft, J 8.8 ft. 223 sq ft (20.7 m^2) main + 100% jib.
		// The class's J is 8.8 ft (2.68 m, keelindex and Good Old Boat) from the forestay tack to the mast's front face,
		// so the mast stands at x 0.65 and the main's luff on its aft face (boat kit phase 2; the mast was at 1.0, 35 cm
		// forward of the real one, which the dock photo match had pointed to as well).
		MastX = 0.65; MainLuffX = 0.60; MainLuffXHead = 0.60;
		Main.NumStrips = 4;
		BuildMain(0);
		Main.LiftSlope = 3.65;
		Main.InducedAspectRatio = 4.5;
		Main.BaseCamber = 0.12;

		BuildSail(Jib, 4, 0.75, 8.25, 2.75, 0.12, 0.0, 3.40, 0.85, 9.2);
		Jib.LiftSlope = 4.1;
		Jib.InducedAspectRatio = 4.5;
		Jib.BaseCamber = 0.13;

		// Symmetric spinnaker on a pole, hoisted to the hounds: 30.94 m^2 as measured on the ORC one-design certificate
		// (Visual V3; the 16.3 m^2 used before was about half the real sail and left her slow downwind in a breeze).
		BuildSail(Spinnaker, 4, 0.9, 7.9, 5.2, 1.5, 0.0, 3.6, 2.6, 30.94);
		Spinnaker.LiftSlope = 2.6;
		Spinnaker.InducedAspectRatio = 2.2;
		Spinnaker.BaseCamber = 0.20;
		Spinnaker.MaxLift = 1.18; // with the full 30.94 m^2 (Visual V3): ORC 9.4 kn at 135 deg in 20 kn
		Spinnaker.ParasiteDrag = 0.30;

		ReefLuffFraction = { 0.82 };
		Draft = 1.16;

		// Most J/22s carry a small outboard on a transom bracket (4 hp is typical).
		FEngineDef Outboard;
		Outboard.Position = Vec3(-3.45, 0.35, -0.35);
		Outboard.MaxThrustN = 450.0;
		Outboard.PropSpeedKnots = 6.5;
		Outboard.PropDiameter = 0.20;
		Engines.push_back(Outboard);
	}

	FBoatModel::FBoatModel(const FBoatConfig& InConfig)
		: Config(InConfig)
	{
		Mass = Config.HullRigMass + Config.BallastMass + Config.CrewMass;
		CenterOfGravity = (Config.HullRigCG * Config.HullRigMass + Config.BallastCG * Config.BallastMass + Config.CrewCG * Config.CrewMass) / Mass;

		const Vec3& K = Config.RadiiOfGyration;
		Inertia = Vec3(Mass * K.X * K.X, Mass * K.Y * K.Y, Mass * K.Z * K.Z);
		EffectiveInertia = Inertia + Inertia.Mul(Config.AddedInertiaRatio);
		EffectiveMass = Vec3(Mass, Mass, Mass) + Config.AddedMassRatio * Mass;

		BuildHull();
		BuildContactPoints();
		Reset(0.0, 0.0, 0.0, 0.0);

		// A ballasted keelboat knocked flat still rights herself while her righting moment is positive (the J/22 to about
		// 107 deg crewed; her ORC certificate gives 104 light): only past that angle is she capsized. Cleated in a gale on
		// flat water she lies at up to 97 deg and comes back when the sheets go. Dinghies and multihulls past 70 deg are over.
		if (!Config.bMultihull && Config.BallastMass > 0.0)
		{
			double Lo = 70.0, Hi = 180.0; // 5 deg scan, then bisect to a tenth (about 30 righting-moment solves)
			for (double Deg = 75.0; Deg <= 180.0; Deg += 5.0)
			{
				if (RightingMomentAt(Deg * kDegToRad) <= 0.0) { Hi = Deg; break; }
				Lo = Deg;
			}
			while (Hi - Lo > 0.1)
			{
				const double Mid = 0.5 * (Lo + Hi);
				(RightingMomentAt(Mid * kDegToRad) > 0.0 ? Lo : Hi) = Mid;
			}
			CapsizeTiltRad = Clamp(Lo, 70.0, 175.0) * kDegToRad; // self-righting to 180 (the maxi): turtled still counts
		}
	}

	namespace
	{
		constexpr int kStationsX = 26, kStationsY = 12;

		/** How much of a fixed appendage's volume is under water with its centroid this far above the surface (m):
		 *  all of it 0.5 m down, none 0.5 m up (a fin and bulb a metre deep through the surface). */
		double AppendageWet(double HeightAboveWater) { return Clamp(0.5 - HeightAboveWater, 0.0, 1.0); }
	}

	double FBoatModel::SubmergedVolumeUpright(double Depth) const
	{
		double Volume = 0.0;
		for (const FHullShape& H : Config.Hulls)
		{
			const double DX = (H.BowX - H.SternX) / kStationsX;
			for (int I = 0; I < kStationsX; ++I)
			{
				const double X = H.SternX + DX * (I + 0.5);
				const double B = H.DeckHalfBeam(X);
				const double DY = 2.0 * B / kStationsY;
				for (int J = 0; J < kStationsY; ++J)
				{
					const double Y = -B + DY * (J + 0.5);
					Volume += std::max(0.0, -H.BottomZ(X, Y, Depth)) * DX * DY;
				}
			}
		}
		return Volume;
	}

	void FBoatModel::BuildHull()
	{
		// Find the canoe-body depth that floats the boat (with crew) at the design waterline.
		// Fixed appendages float their own volume (FBoatConfig::AppendageVolume); the canoe body carries the rest.
		const double Target = Mass / kWaterDensity - Config.AppendageVolume;
		double Lo = 0.02, Hi = 3.0;
		// A ship's sections run deeper than the small boats' 3 m search (the frigate's 5.9 m): search past them.
		for (const FHullShape& H : Config.Hulls) Hi = std::max(Hi, 1.5 * H.StationDepth);
		for (int I = 0; I < 60; ++I)
		{
			const double Mid = 0.5 * (Lo + Hi);
			(SubmergedVolumeUpright(Mid) < Target ? Lo : Hi) = Mid;
		}
		CanoeDepth = 0.5 * (Lo + Hi);

		Columns.clear();
		DesignHullVolume.assign(Config.Hulls.size(), 0.0);
		DesignVolume = 0.0;
		for (int HullIndex = 0; HullIndex < int(Config.Hulls.size()); ++HullIndex)
		{
			const FHullShape& H = Config.Hulls[HullIndex];
			const double DX = (H.BowX - H.SternX) / kStationsX;
			for (int I = 0; I < kStationsX; ++I)
			{
				const double X = H.SternX + DX * (I + 0.5);
				const double B = H.DeckHalfBeam(X);
				const double DY = 2.0 * B / kStationsY;
				for (int J = 0; J < kStationsY; ++J)
				{
					const double Y = -B + DY * (J + 0.5);
					const double ZB = H.BottomZ(X, Y, CanoeDepth);
					const double ZT = H.SheerHeight(X);
					if (ZT - ZB > 0.02)
					{
						Columns.push_back({ X, H.CenterY + Y, ZB, ZT, DX * DY, HullIndex });
						DesignHullVolume[HullIndex] += std::max(0.0, -ZB) * DX * DY;
					}
				}
			}
			DesignVolume += DesignHullVolume[HullIndex];
		}
	}

	Vec3 FBoatModel::DesignBuoyancyCentre() const
	{
		// The same columns the hydrostatics use, each cut at the design waterline (body Z = 0).
		double V = 0.0;
		Vec3 M;
		for (const FColumn& C : Columns)
		{
			if (C.ZBottom >= 0.0) continue;
			const double Vol = -C.ZBottom * C.Area;
			V += Vol;
			M += Vec3(C.X, C.Y, 0.5 * C.ZBottom) * Vol;
		}
		return V > 0.0 ? M * (1.0 / V) : Vec3();
	}

	void FBoatModel::BuildContactPoints()
	{
		BottomPoints.clear();
		BottomPointFoil.clear();
		OutlinePoints.clear();
		OutlineEdges.clear();
		// Foil tips (leading and trailing edge) and points along each hull's keel line.
		for (const FFoilDef& F : Config.Foils)
		{
			if (F.Role == EFoilRole::HullLateral) continue;
			const double TipZ = std::max(F.Params.Center.Z - 0.5 * F.Span(), -Config.Draft);
			const double Half = 0.4 * F.Params.Chord;
			const double LeadX = F.HasContactFootprint() ? F.ContactLeadingX : F.Params.Center.X + Half;
			const double TrailX = F.HasContactFootprint() ? F.ContactTrailingX : F.Params.Center.X - Half;
			BottomPoints.push_back(Vec3(LeadX, F.Params.Center.Y, TipZ));
			BottomPoints.push_back(Vec3(TrailX, F.Params.Center.Y, TipZ));
			const int Index = int(&F - Config.Foils.data());
			BottomPointFoil.push_back(2 * Index);
			BottomPointFoil.push_back(2 * Index + 1);
		}
		for (const FHullShape& H : Config.Hulls)
		{
			for (double U : { 0.75, 0.0, -0.65 })
			{
				const double X = H.WaterlineMidX + U * H.WaterlineHalfLength;
				BottomPoints.push_back(Vec3(X, H.CenterY, -H.KeelLineDepth(X, CanoeDepth)));
				BottomPointFoil.push_back(-1);
			}
			// Deck edge at the rail: bow, three stations each side, the transom corners and middle.
			const int First = int(OutlinePoints.size());
			const double Len = H.BowX - H.SternX;
			OutlinePoints.push_back(Vec3(H.BowX - 0.05, H.CenterY, H.SheerHeight(H.BowX) - 0.2));
			for (double U : { 0.8, 0.55, 0.25 })
			{
				const double X = H.SternX + U * Len;
				const double B = 0.97 * H.DeckHalfBeam(X);
				OutlinePoints.push_back(Vec3(X, H.CenterY + B, H.SheerHeight(X) - 0.2));
				OutlinePoints.push_back(Vec3(X, H.CenterY - B, H.SheerHeight(X) - 0.2));
			}
			const double BT = 0.8 * H.DeckHalfBeam(H.SternX + 0.05);
			OutlinePoints.push_back(Vec3(H.SternX + 0.05, H.CenterY + BT, H.SheerZ - 0.2));
			OutlinePoints.push_back(Vec3(H.SternX + 0.05, H.CenterY - BT, H.SheerZ - 0.2));
			OutlinePoints.push_back(Vec3(H.SternX, H.CenterY, H.SheerZ - 0.2));
			// The edges round the deck, bow to stern down the starboard side and back up the port side (indices from
			// First: 0 bow, 1/3/5 starboard and 2/4/6 port stations, 7/8 transom corners, 9 the transom's middle).
			const double MidX = 0.5 * (H.BowX + H.SternX);
			static const int Ring[] = { 0, 1, 3, 5, 7, 9, 8, 6, 4, 2 };
			const int NRing = int(sizeof(Ring) / sizeof(Ring[0]));
			for (int I = 0; I < NRing; ++I)
			{
				FOutlineEdge Edge;
				Edge.A = First + Ring[I];
				Edge.B = First + Ring[(I + 1) % NRing];
				const Vec3& PA = OutlinePoints[size_t(Edge.A)];
				const Vec3& PB = OutlinePoints[size_t(Edge.B)];
				Vec3 N(PB.Y - PA.Y, -(PB.X - PA.X), 0.0);
				const Vec3 Mid = (PA + PB) * 0.5;
				if (N.X * (Mid.X - MidX) + N.Y * (Mid.Y - H.CenterY) < 0.0) N = N * -1.0; // away from the hull's middle
				if (N.LengthXY() < 1e-6) continue;
				Edge.Out = N.Normalized();
				Edge.HalfA = std::fabs(PA.Y - H.CenterY);
				Edge.HalfB = std::fabs(PB.Y - H.CenterY);
				OutlineEdges.push_back(Edge);
			}
		}
		// The mast as a spar, not just its head: a bridge deck is a slab a few metres thick, and a deck lower than the
		// masthead but with its top below it (a 5 m deck under a 9.2 m mast) must still stop her (#503). The spar runs
		// from 2 m (above the boom, clear of other hulls) to the masthead; the probes only gather the nearby decks, the
		// contact itself is made once per deck where the spar crosses its slab (ContactObstacles).
		MastPoints.clear();
		if (Config.MastheadZ > 2.0)
		{
			for (double Z = 2.0; Z < Config.MastheadZ - 0.55; Z += 1.0) MastPoints.push_back(Vec3(Config.MastX, 0.0, Z));
			MastPoints.push_back(Vec3(Config.MastX, 0.0, Config.MastheadZ - 0.05));
		}
	}

	std::vector<Vec3> FBoatModel::CleatPoints() const
	{
		// Bow cleat on the centerline (multihulls: the bows of the outer hulls), quarters and midship springs.
		std::vector<Vec3> Cleats;
		const FHullShape& Port = Config.Hulls.front();
		const FHullShape* Stbd = &Config.Hulls.front();
		const FHullShape* Left = &Port;
		for (const FHullShape& H : Config.Hulls)
		{
			if (H.CenterY > Stbd->CenterY) Stbd = &H;
			if (H.CenterY < Left->CenterY) Left = &H;
		}
		const double Z = Port.SheerZ - 0.1;
		if (Config.Hulls.size() == 1)
		{
			const FHullShape& H = Port;
			Cleats.push_back(Vec3(H.BowX - 0.25, 0.0, H.SheerHeight(H.BowX - 0.25)));
			const double BQ = 0.75 * H.DeckHalfBeam(H.SternX + 0.25);
			Cleats.push_back(Vec3(H.SternX + 0.25, BQ, Z));
			Cleats.push_back(Vec3(H.SternX + 0.25, -BQ, Z));
			const double BS = H.DeckHalfBeam(0.0);
			Cleats.push_back(Vec3(0.0, BS, Z));
			Cleats.push_back(Vec3(0.0, -BS, Z));
		}
		else
		{
			for (const FHullShape* H : { Left, Stbd })
			{
				const double Side = H->CenterY >= 0.0 ? 1.0 : -1.0;
				const double Out = H->CenterY + Side * 0.8 * H->MaxHalfBeam;
				Cleats.push_back(Vec3(H->BowX - 0.3, H->CenterY, H->SheerHeight(H->BowX - 0.3)));
				Cleats.push_back(Vec3(H->SternX + 0.3, Out, Z));
				Cleats.push_back(Vec3(0.0, Out, Z));
			}
		}
		return Cleats;
	}

	void FBoatModel::SetObstacles(const std::vector<FObstacleSegment>* InObstacles)
	{
		Obstacles = InObstacles;
		ObstacleBuckets.clear();
		ObstacleRows = ObstacleCols = 0;
		if (!Obstacles || Obstacles->empty()) return;
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
		for (const FObstacleSegment& S : *Obstacles)
		{
			MinX = std::min({ MinX, S.AX - S.Radius, S.BX - S.Radius }); MaxX = std::max({ MaxX, S.AX + S.Radius, S.BX + S.Radius });
			MinY = std::min({ MinY, S.AY - S.Radius, S.BY - S.Radius }); MaxY = std::max({ MaxY, S.AY + S.Radius, S.BY + S.Radius });
		}
		const double Margin = 1.0; // hull points within contact distance (radius + 0.1 m) of a segment
		ObstacleX0 = MinX - Margin;
		ObstacleY0 = MinY - Margin;
		ObstacleRows = int((MaxX - ObstacleX0 + Margin) / ObstacleCell) + 1;
		ObstacleCols = int((MaxY - ObstacleY0 + Margin) / ObstacleCell) + 1;
		ObstacleBuckets.assign(size_t(ObstacleRows) * ObstacleCols, {});
		for (int I = 0; I < int(Obstacles->size()); ++I)
		{
			const FObstacleSegment& S = (*Obstacles)[I];
			const double Pad = S.Radius + Margin;
			const int R0 = int((std::min(S.AX, S.BX) - Pad - ObstacleX0) / ObstacleCell), R1 = int((std::max(S.AX, S.BX) + Pad - ObstacleX0) / ObstacleCell);
			const int C0 = int((std::min(S.AY, S.BY) - Pad - ObstacleY0) / ObstacleCell), C1 = int((std::max(S.AY, S.BY) + Pad - ObstacleY0) / ObstacleCell);
			for (int R = std::max(R0, 0); R <= std::min(R1, ObstacleRows - 1); ++R)
				for (int C = std::max(C0, 0); C <= std::min(C1, ObstacleCols - 1); ++C)
					ObstacleBuckets[size_t(R) * ObstacleCols + C].push_back(I);
		}
	}

	void FBoatModel::Reset(double X, double Y, double Heading, double Speed)
	{
		FoilLag.clear(); // docs/foil-lag/: the lags start again from the flow she meets
		LiftingVent.clear(); // docs/moth-physics/: attached, the linkage at the wand's set point
		FlapAngle = Config.Wand.FlapAtSetDeg * kDegToRad;
		const int Reef = State.Reef;
		Passage = {};
		State = FBoatState();
		State.Reef = Reef;
		State.Orientation = Quat::FromAxisAngle(Vec3(0, 0, 1), Heading);
		State.Position = Vec3(X, Y, 0.0) + State.Orientation.Rotate(CenterOfGravity);
		State.Velocity = State.Orientation.Forward() * Speed;
		Telemetry = FBoatTelemetry();
		RudderKick = 0.0;
		MainMeanLift = 0.0;
		bColumnMeanFresh = true;
		// A square rig starts with every sail drawing and the yards square (the controls set them from the first step).
		for (int I = 0; I < int(Config.Square.Sails.size()) && I < kMaxSquareSails; ++I) State.SquareOut[I] = 1.0;
	}

	void FBoatModel::ResetFlying(double X, double Y, double Heading, double Speed)
	{
		Reset(X, Y, Heading, Speed);
		if (!Config.HasLiftingFoils() || !Config.Wand.Has()) return;
		// The wand's pivot a Length x cos(set) over the water: the body origin that far less the pivot's own height.
		State.Position.Z += Config.Wand.Length * std::cos(Config.Wand.SetAngleDeg * kDegToRad) - Config.Wand.Pivot.Z;
		Telemetry.WandDeg = Config.Wand.SetAngleDeg;
	}

	Vec3 FBoatModel::PointVelocityWorld(const Vec3& BodyPoint) const
	{
		const Vec3 R = State.Orientation.Rotate(BodyPoint - CenterOfGravity);
		const Vec3 OmegaWorld = State.Orientation.Rotate(State.AngularVelocity);
		return State.Velocity + OmegaWorld.Cross(R);
	}

	double FBoatModel::ResistanceCoefficient(double Froude) const
	{
		const auto& T = Config.Residuary;
		const int N = int(T.size());
		if (N == 0) return 0.0;
		if (Froude >= T[N - 1].first)
		{
			return T[N - 1].second;
		}
		for (int I = 1; I < N; ++I)
		{
			if (Froude < T[I].first)
			{
				const double U = (Froude - T[I - 1].first) / (T[I].first - T[I - 1].first);
				return Lerp(T[I - 1].second, T[I].second, U);
			}
		}
		return T[N - 1].second;
	}

	double FBoatModel::RightingMomentAt(double HeelRad) const
	{
		// Find the sinkage that supports the boat at this heel, then take the buoyancy moment about the CG.
		const Quat Q = Quat::FromAxisAngle(Vec3(1, 0, 0), HeelRad);
		auto Evaluate = [&](double Sink, double& OutVolume, double& OutMomentX)
		{
			OutVolume = 0.0;
			OutMomentX = 0.0;
			for (const FColumn& C : Columns)
			{
				const Vec3 Bottom = Q.Rotate(Vec3(C.X, C.Y, C.ZBottom) - CenterOfGravity) + Vec3(0, 0, CenterOfGravity.Z - Sink);
				const Vec3 Top = Q.Rotate(Vec3(C.X, C.Y, C.ZTop) - CenterOfGravity) + Vec3(0, 0, CenterOfGravity.Z - Sink);
				if (Bottom.Z >= 0.0 && Top.Z >= 0.0) continue;
				// Fraction of the column below the water, whichever end is down.
				const double F = Bottom.Z < Top.Z ? Clamp(-Bottom.Z / (Top.Z - Bottom.Z), 0.0, 1.0) : Clamp(-Top.Z / (Bottom.Z - Top.Z), 0.0, 1.0);
				const Vec3 Low = Bottom.Z < Top.Z ? Bottom : Top, High = Bottom.Z < Top.Z ? Top : Bottom;
				const double Vol = C.Area * (C.ZTop - C.ZBottom) * F;
				const Vec3 P = Low + (High - Low) * (0.5 * F) - Vec3(0, 0, CenterOfGravity.Z - Sink);
				OutVolume += Vol;
				OutMomentX += P.Y * Vol; // buoyancy up at lateral offset Y from the CG
			}
			if (Config.AppendageVolume > 0.0)
			{
				const Vec3 P = Q.Rotate(Config.AppendageCentre - CenterOfGravity);
				const double Vol = Config.AppendageVolume * AppendageWet(P.Z + CenterOfGravity.Z - Sink);
				OutVolume += Vol;
				OutMomentX += P.Y * Vol;
			}
		};
		const double Target = Mass / kWaterDensity;
		double Lo = -3.0, Hi = 3.0, Vol = 0.0, MX = 0.0;
		for (int I = 0; I < 60; ++I)
		{
			const double Mid = 0.5 * (Lo + Hi);
			Evaluate(Mid, Vol, MX);
			(Vol < Target ? Lo : Hi) = Mid;
		}
		Evaluate(0.5 * (Lo + Hi), Vol, MX);
		// Buoyancy (up) at +Y produces a moment about +X of +Y * F (Y x Z = X). Positive heel lifts starboard,
		// so a righting moment is negative about X; report it as a positive number.
		return -MX * kWaterDensity * kGravity;
	}

	void FBoatModel::SampleOrbitalFlow(const FWaveField* Waves)
	{
		const FBoatConfig& C = Config;
		bOrbitalFlow = Waves && C.WaveOrbitalFlowScale != 0.0 && !Waves->GetParams().bCalibrationSea && !C.Hulls.empty();
		if (!bOrbitalFlow) return;
		// Stations at the ends of her (first) waterline: the rudder sits near the aft one, so the flow it meets on a face
		// differs from the keel's (the yaw the waves give her, and a broach). Depths: the canoe body's middle and the
		// deepest foil's centre; the orbital speed falls off with depth as exp(-k d), fast for the short chop.
		const FHullShape& Hull = C.Hulls[0];
		const double Lwl = Hull.WaterlineLength();
		OrbitalX[0] = Hull.WaterlineMidX - 0.5 * Lwl;
		OrbitalX[1] = Hull.WaterlineMidX + 0.5 * Lwl;
		OrbitalDepth[0] = 0.5 * std::max(CanoeDepth * Hull.DepthScale - Hull.DepthOffset, 0.02);
		double Deepest = OrbitalDepth[0] + 0.2;
		for (const FFoilDef& F : C.Foils) Deepest = std::max(Deepest, -F.Params.Center.Z);
		OrbitalDepth[1] = Deepest;
		const Vec3 Origin = OriginPosition();
		for (int S = 0; S < 2; ++S)
		{
			const Vec3 P = Origin + State.Orientation.Rotate(Vec3(OrbitalX[S], 0.0, 0.0));
			for (int D = 0; D < 2; ++D)
			{
				double U, V, Ax, Ay;
				Waves->OrbitalFlow(P.X, P.Y, State.Time, OrbitalDepth[D], U, V, Ax, Ay);
				OrbitalFlow[S][D] = Vec3(U, V, 0.0) * C.WaveOrbitalFlowScale;
				OrbitalAccel[S][D] = Vec3(Ax, Ay, 0.0);
			}
		}
	}

	Vec3 FBoatModel::OrbitalFlowAt(const Vec3& BodyPoint) const
	{
		if (!bOrbitalFlow) return Vec3();
		const double A = Clamp((BodyPoint.X - OrbitalX[0]) / std::max(OrbitalX[1] - OrbitalX[0], 1e-3), 0.0, 1.0);
		const double B = Clamp((-BodyPoint.Z - OrbitalDepth[0]) / std::max(OrbitalDepth[1] - OrbitalDepth[0], 1e-3), 0.0, 1.0);
		const Vec3 Shallow = OrbitalFlow[0][0] * (1.0 - A) + OrbitalFlow[1][0] * A;
		const Vec3 Deep = OrbitalFlow[0][1] * (1.0 - A) + OrbitalFlow[1][1] * A;
		return Shallow * (1.0 - B) + Deep * B;
	}

	Vec3 FBoatModel::OrbitalAccelerationAt(const Vec3& BodyPoint) const
	{
		if (!bOrbitalFlow) return Vec3();
		const double A = Clamp((BodyPoint.X - OrbitalX[0]) / std::max(OrbitalX[1] - OrbitalX[0], 1e-3), 0.0, 1.0);
		const double B = Clamp((-BodyPoint.Z - OrbitalDepth[0]) / std::max(OrbitalDepth[1] - OrbitalDepth[0], 1e-3), 0.0, 1.0);
		const Vec3 Shallow = OrbitalAccel[0][0] * (1.0 - A) + OrbitalAccel[1][0] * A;
		const Vec3 Deep = OrbitalAccel[0][1] * (1.0 - A) + OrbitalAccel[1][1] * A;
		return Shallow * (1.0 - B) + Deep * B;
	}

	// docs/frame-pacing/: the trace hook (null unless the game installs one; TracePhase.h).
	FTracePhaseHook GTracePhaseHook = nullptr;

	void FBoatModel::Step(double Dt, const FBoatControls& Controls, const FWindField& Wind, const FWaveField* Waves)
	{
		FTracePhase StepPhase("Sailing_Phys_BoatStep"); // (trace-only phases through this step: TracePhase.h)
		CurrentWaves = Waves;
		FTracePhase OrbitalPhase("Sailing_Phys_OrbitalFlow");
		SampleOrbitalFlow(Waves);
		OrbitalPhase.End();
		const FBoatConfig& C = Config;
		const Quat& Q = State.Orientation;
		const Vec3 Origin = OriginPosition();
		const Vec3 CGWorld = State.Position;
		const Vec3 OmegaWorld = Q.Rotate(State.AngularVelocity);
		const int NumHulls = int(C.Hulls.size());

		Vec3 ForceWorld(0.0, 0.0, -Mass * kGravity);
		Vec3 TorqueWorld;
		auto AddWorldForce = [&](const Vec3& F, const Vec3& PointWorld)
		{
			ForceWorld += F;
			TorqueWorld += (PointWorld - CGWorld).Cross(F);
		};
		Vec3 ForceBody, TorqueBody;
		auto AddBodyForce = [&](const Vec3& F, const Vec3& BodyPoint)
		{
			ForceBody += F;
			TorqueBody += (BodyPoint - CenterOfGravity).Cross(F);
		};
		auto WaterAt = [&](const Vec3& P) { return Waves ? Waves->Height(P.X, P.Y, State.Time) : 0.0; };

		// Hydrostatics and heave/roll/pitch damping: each hull column against the water surface.
		FTracePhase HydroPhase("Sailing_Phys_Hydrostatics");
		double HullVolume[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
		if (ColumnMeanVolume.size() != Columns.size()) { ColumnMeanVolume.assign(Columns.size(), 0.0); bColumnMeanFresh = true; }
		ColumnWater.resize(Columns.size());
		double SlopeSurge = 0.0, CalmDrag = 0.0, WaveDrag = 0.0, WaveFoilSurge = 0.0; // telemetry (docs/wave-physics/, docs/foil-inertia/)
		double RudderWet = -1.0; // telemetry: the most immersed rudder's wet share (docs/ilca-tiller/)
		// docs/speed-damping/: with way on, the bottom's lift damps her heave and pitch: her motion along her bottom's normal.
		// Not her roll (the keel's lift and the calibrated roll damping carry that, and the heel tables and broaches were
		// tuned on them), and not her yaw: turning while heeled moves her bow up or down in the world, but along her
		// bottom, not through it (counted, it slowed the maxi's gale tacks). It damps her against the water's own heave
		// and pitch along her (FlowMeanV, FlowSlope: a line fitted to the water's vertical velocity over her columns), not
		// against each column's own wave and not against still water. Measured against each column's wave, chop near her
		// length lifted her wherever she sat on a face (the water there rises), so she locked onto it and surfed (the J/22
		// at 8.5 kn on a 15 kn reach, 15% over her polar); chop much shorter than her sums out of the fitted line. Measured
		// against still water, it fought her riding the long waves: in the prologue gale's 3.5 m sea the J/22 reached at
		// 4.5 kn instead of 6.0. It is a displacement hull's: it grows with her speed to her hull speed (Froude 0.4) and
		// fades out by Froude 0.55, where she climbs her own bow wave and surfs and her calibrated surfing takes over. Held
		// on past hull speed, the maxi ran slower in the gale's sea than on flat water (SailingSim.Physics.Surfing).
		constexpr double kSpeedDampingFullFroude = 0.4;
		constexpr double kSpeedDampingGoneFroude = 0.55;
		const double SqrtGL = std::sqrt(kGravity * std::max(C.WaterlineLength, 0.5));
		const double WayRaw = std::fabs(Q.Unrotate(State.Velocity - WaterCurrent).X);
		const double WayMs = std::min(WayRaw, kSpeedDampingFullFroude * SqrtGL)
			* (1.0 - SmoothStep(kSpeedDampingFullFroude, kSpeedDampingGoneFroude, WayRaw / SqrtGL));
		const double SpeedDamping = C.HeaveDampingSpeedCoef * kWaterDensity * WayMs;
		const Vec3 PitchAxis = Q.Right();
		const Vec3 OmegaPitch = PitchAxis * PitchAxis.Dot(OmegaWorld);
		const Vec3 Axis = Q.Up();
		const bool bUpright = Axis.Z >= 0.0;
		// First the water at each column's low end (the bottom when upright, the deck when inverted), and per hull the
		// plane through it (area-weighted least squares): her mean waterplane in these waves, for the slope push.
		double PlaneW[8] = {}, PlaneX[8] = {}, PlaneY[8] = {}, PlaneH[8] = {}, PlaneXX[8] = {}, PlaneXY[8] = {}, PlaneYY[8] = {}, PlaneXH[8] = {}, PlaneYH[8] = {};
		Vec3 FwdH = Q.Forward(); FwdH.Z = 0.0;
		{ const double FL = std::sqrt(FwdH.X * FwdH.X + FwdH.Y * FwdH.Y); FwdH = FL > 1e-6 ? FwdH * (1.0 / FL) : Vec3(1.0, 0.0, 0.0); }
		double FlowU[8] = {}, FlowV[8] = {}, FlowUU[8] = {}, FlowUV[8] = {};
		for (size_t I = 0; I < Columns.size(); ++I)
		{
			const FColumn& Col = Columns[I];
			FColumnWater& CW = ColumnWater[I];
			const Vec3 Base = Origin + Q.Rotate(Vec3(Col.X, Col.Y, Col.ZBottom));
			CW.Low = bUpright ? Base : Base + Axis * (Col.ZTop - Col.ZBottom);
			CW.Water = CW.VZ = CW.SlopeX = CW.SlopeY = 0.0;
			CW.bNear = CW.Low.Z < 1.0; // well clear of any lake chop otherwise
			if (!CW.bNear) continue;
			if (Waves) Waves->Sample(CW.Low.X, CW.Low.Y, State.Time, CW.Water, CW.VZ, CW.SlopeX, CW.SlopeY);
			if (Col.Hull >= 8) continue;
			const int H = Col.Hull;
			const double W = Col.Area, X = CW.Low.X - Origin.X, Y = CW.Low.Y - Origin.Y;
			PlaneW[H] += W; PlaneX[H] += W * X; PlaneY[H] += W * Y; PlaneH[H] += W * CW.Water;
			PlaneXX[H] += W * X * X; PlaneXY[H] += W * X * Y; PlaneYY[H] += W * Y * Y; PlaneXH[H] += W * X * CW.Water; PlaneYH[H] += W * Y * CW.Water;
			const double U = X * FwdH.X + Y * FwdH.Y;
			FlowU[H] += W * U; FlowV[H] += W * CW.VZ; FlowUU[H] += W * U * U; FlowUV[H] += W * U * CW.VZ;
		}
		// docs/speed-damping/: per hull, the water's vertical velocity along her as a line (least squares over her columns):
		// the long waves' heave and pitch at her scale, which the speed term damps her against. Chop much shorter than her
		// sums out of it.
		double FlowMeanU[8] = {}, FlowMeanV[8] = {}, FlowSlope[8] = {};
		for (int H = 0; H < NumHulls && H < 8; ++H)
		{
			if (PlaneW[H] <= 0.0) continue;
			const double MU = FlowU[H] / PlaneW[H], MV = FlowV[H] / PlaneW[H];
			const double Suu = FlowUU[H] / PlaneW[H] - MU * MU;
			FlowMeanU[H] = MU; FlowMeanV[H] = MV;
			if (Suu > 1e-6) FlowSlope[H] = (FlowUV[H] / PlaneW[H] - MU * MV) / Suu;
		}
		double PlaneMeanX[8] = {}, PlaneMeanY[8] = {}, PlaneMeanH[8] = {}, PlaneSlopeX[8] = {}, PlaneSlopeY[8] = {};
		for (int H = 0; H < NumHulls && H < 8; ++H)
		{
			if (PlaneW[H] <= 0.0) continue;
			const double MX = PlaneX[H] / PlaneW[H], MY = PlaneY[H] / PlaneW[H], MH = PlaneH[H] / PlaneW[H];
			const double Sxx = PlaneXX[H] / PlaneW[H] - MX * MX, Sxy = PlaneXY[H] / PlaneW[H] - MX * MY, Syy = PlaneYY[H] / PlaneW[H] - MY * MY;
			const double Sxh = PlaneXH[H] / PlaneW[H] - MX * MH, Syh = PlaneYH[H] / PlaneW[H] - MY * MH;
			const double Det = Sxx * Syy - Sxy * Sxy;
			PlaneMeanX[H] = MX; PlaneMeanY[H] = MY; PlaneMeanH[H] = MH;
			if (Det > 1e-9) { PlaneSlopeX[H] = (Sxh * Syy - Syh * Sxy) / Det; PlaneSlopeY[H] = (Syh * Sxx - Sxh * Sxy) / Det; }
		}
		for (size_t I = 0; I < Columns.size(); ++I)
		{
			const FColumn& Col = Columns[I];
			const FColumnWater& CW = ColumnWater[I];
			double& MeanVolume = ColumnMeanVolume[I];
			if (!CW.bNear) { MeanVolume = 0.0; continue; }
			const double Len = Col.ZTop - Col.ZBottom;
			const Vec3& Low = CW.Low;
			const double Rise = std::max(std::fabs(Axis.Z) * Len, 1e-6);
			const Vec3 Dir = bUpright ? Axis : -Axis;
			// The waves' pressure along the slope (Froude-Krylov surge and sway): what pushes a boat down a face, surfing.
			// Under a wave the water's pressure falls along the surface's slope (rho times the water's own acceleration,
			// -g grad eta at the surface), so the column feels rho g V (-slope) sideways as well as rho g V up. Summed
			// over the hull it is the linear Froude-Krylov force, filtered by her own sectional areas: waves near her
			// length and longer push her (the surf), chop much shorter than her sums out along her. V is the column's
			// immersion below her mean waterplane in these waves (the plane through the water along her hull), averaged
			// over kSlopeVolumeSeconds: on a long wave she keeps her own trim and immersion, and the chop at her ends
			// does not count. That keeps the push first order. The instant immersion's correlation with the slope (her
			// bow lifting clear of short chop, her pitch and heave lagging the waves) is a second-order drift that this
			// column model gets wrong and the added resistance below already carries, calibrated. So on flat water the
			// push is zero, and over a wave she does not ride it averages out; only time spent on a face (or a back)
			// nets anything. Left out: the decay with depth (small for the waves that slope her) and diffraction (surge
			// added mass, 0.05 of her mass). The hull, keels and rudders meet the waves' orbital flow (OrbitalFlowAt,
			// docs/surfing/): a drag and lift on the water's motion, not a second slope push (the pressure is all here).
			// Still left out: the wave's inertia on the foils (the water's acceleration past them).
			if (C.WaveSlopeForceScale != 0.0 && Col.Hull < 8)
			{
				const int H = Col.Hull;
				const double Plane = PlaneMeanH[H] + PlaneSlopeX[H] * (Low.X - Origin.X - PlaneMeanX[H]) + PlaneSlopeY[H] * (Low.Y - Origin.Y - PlaneMeanY[H]);
				const double PlaneVolume = Col.Area * Len * Clamp((Plane - Low.Z) / Rise, 0.0, 1.0);
				// After a reset she is upright on her design waterline: start each average at its immersion there (a boat
				// reset into a crest is briefly far deeper, and carried for seconds that would shove her down the wave).
				MeanVolume = bColumnMeanFresh ? Col.Area * Clamp(-Col.ZBottom, 0.0, Len)
					: MeanVolume + (PlaneVolume - MeanVolume) * std::min(1.0, Dt / kSlopeVolumeSeconds);
				if (MeanVolume > 0.0)
				{
					const Vec3 SlopePush = Vec3(-CW.SlopeX, -CW.SlopeY, 0.0) * (kWaterDensity * kGravity * MeanVolume * C.WaveSlopeForceScale);
					SlopeSurge += SlopePush.Dot(Q.Forward());
					AddWorldForce(SlopePush, Low + Dir * (0.5 * MeanVolume / (Col.Area * Len) * Len));
				}
			}
			if (Low.Z >= CW.Water) continue;
			const double F = Clamp((CW.Water - Low.Z) / Rise, 0.0, 1.0);
			const double Volume = Col.Area * Len * F;
			const Vec3 Point = Low + Dir * (0.5 * F * Len);
			const Vec3 PointVel = State.Velocity + OmegaWorld.Cross(Point - CGWorld);
			const double Wet = std::min(1.0, F * Len / 0.1);
			double Damping = -C.HeaveDamping * Col.Area * Wet * (PointVel.Z - CW.VZ);
			if (SpeedDamping > 0.0)
			{
				double WaterW = 0.0;
				if (Col.Hull < 8)
				{
					const int H = Col.Hull;
					const double U = (Point.X - Origin.X) * FwdH.X + (Point.Y - Origin.Y) * FwdH.Y;
					WaterW = FlowMeanV[H] + FlowSlope[H] * (U - FlowMeanU[H]);
				}
				Damping -= SpeedDamping * Col.Area * Wet * (State.Velocity.Z + OmegaPitch.Cross(Point - CGWorld).Z - WaterW);
			}
			AddWorldForce(Vec3(0.0, 0.0, kWaterDensity * kGravity * Volume + Damping), Point);
			if (Col.Hull < 8) HullVolume[Col.Hull] += Volume;
		}
		bColumnMeanFresh = false;

		HydroPhase.End();
		FTracePhase BuoyCrewPhase("Sailing_Phys_AppendageCrewKeel");
		// The fixed appendages' buoyancy at their centroid (out of the water only when she is far over or turtled).
		if (C.AppendageVolume > 0.0)
		{
			const Vec3 P = Origin + Q.Rotate(C.AppendageCentre);
			const double Wet = AppendageWet(P.Z - WaterAt(P));
			if (Wet > 0.0) AddWorldForce(Vec3(0.0, 0.0, kWaterDensity * kGravity * C.AppendageVolume * Wet), P);
			if (Wet > 0.0 && bOrbitalFlow && C.WaveFoilInertiaScale != 0.0)
			{
				// docs/foil-inertia/: the bulb in the waves' acceleration: rho V (1 + Ca) a across it, Ca 0.86 for a prolate
				// spheroid four times as long as it is wide moving sideways (Lamb's k2; Newman, Marine Hydrodynamics, table 4.3),
				// rho V (1 + 0.08) along it (k1).
				const Vec3 Accel = Q.Unrotate(OrbitalAccelerationAt(C.AppendageCentre));
				const double Scale = kWaterDensity * C.AppendageVolume * Wet * C.WaveFoilInertiaScale;
				const Vec3 WaveForce(Scale * 1.08 * Accel.X, Scale * 1.86 * Accel.Y, 0.0);
				WaveFoilSurge += WaveForce.X;
				AddBodyForce(WaveForce, C.AppendageCentre);
			}
		}

		// Crew: the CG assumes them on the centerline; moving them out (or onto the board) adds a gravity moment.
		{
			const Vec3 CrewWorld = Q.Rotate(Vec3(State.CrewOffsetX, State.CrewOffset, State.CrewOffsetZ));
			TorqueWorld += CrewWorld.Cross(Vec3(0.0, 0.0, -C.CrewMass * kGravity));
		}

		// A swing keel's iron: the CG has it down, so raised it adds the moment of its weight moved up and aft (docs/c22-11).
		for (const FFoilDef& F : C.Foils)
		{
			if (!F.bRetractable || F.Swing.size() < 2 || F.SwingMass <= 0.0) continue;
			const FFoilDef::FSwingPoint Down = F.SwingAt(1.0);
			const FFoilDef::FSwingPoint Now = F.SwingAt(Clamp(Controls.Board, 0.0, 1.0));
			const Vec3 Moved = Q.Rotate(Vec3(Now.MassX - Down.MassX, 0.0, Now.MassZ - Down.MassZ));
			TorqueWorld += Moved.Cross(Vec3(0.0, 0.0, -F.SwingMass * kGravity));
		}

		BuoyCrewPhase.End();
		FTracePhase ResistancePhase("Sailing_Phys_HullResistance");
		// Hull resistance per hull (ITTC-57 friction + residuary by Froude number), along the hull's motion.
		const double HeelAbs = std::fabs(Q.Heel());
		double MaxFroude = 0.0;
		for (int H = 0; H < NumHulls; ++H)
		{
			const FHullShape& Hull = C.Hulls[H];
			const double Vol = H < 8 ? HullVolume[H] : 0.0;
			if (Vol < 1e-5) continue;
			const double HullDepthHere = std::max(CanoeDepth * Hull.DepthScale - Hull.DepthOffset, 0.02);
			const Vec3 HullPoint(Hull.WaterlineMidX, Hull.CenterY, -0.5 * HullDepthHere);
			const Vec3 HullVel = Q.Unrotate(PointVelocityThroughWater(HullPoint));
			const double U = HullVel.X;
			const double V = std::fabs(U);
			const double Lwl = Hull.WaterlineLength();
			if (V > 1e-4)
			{
				// Planing: the flat run aft lifts the hull as it speeds up, so less of it is wet. The residuary table is
				// towing-tank style data that already includes the hull's dynamic lift, so wave drag is charged on the
				// whole weight this hull carries (buoyancy plus lift); the lift only shrinks the wetted area.
				const double Froude = V / std::sqrt(kGravity * Lwl);
				double Lift = 0.0;
				if (Hull.PlaningLift > 0.0 && U > 0.0)
				{
					const double Bottom = 0.7 * Lwl * 2.0 * Hull.MaxHalfBeam;
					Lift = 0.5 * kWaterDensity * V * V * Bottom * Hull.PlaningLift * SmoothStep(0.35, 0.9, Froude)
						* Clamp(Vol / std::max(DesignHullVolume[H], 1e-3), 0.0, 1.0) * std::max(0.0, std::cos(HeelAbs));
					AddWorldForce(Vec3(0.0, 0.0, Lift), Origin + Q.Rotate(Vec3(Hull.WaterlineMidX - 0.1 * Lwl, Hull.CenterY, 0.0)));
				}
				const double Wetted = C.WettedAreaCoef * std::sqrt(Vol * Lwl);
				const double Re = std::max(V * 0.7 * Lwl / kWaterViscosity, 1e4);
				const double LogRe = std::log10(Re) - 2.0;
				const double Cf = 0.075 / (LogRe * LogRe);
				const double Friction = 0.5 * kWaterDensity * V * V * Wetted * Cf * C.FormFactor * (1.0 + C.HeelFrictionCoef * std::sin(HeelAbs));
				MaxFroude = std::max(MaxFroude, Froude);
				const double Carried = kWaterDensity * kGravity * Vol + Lift;
				const double Residuary = Carried * ResistanceCoefficient(Froude) * (1.0 + C.HeelResiduaryCoef * std::sin(HeelAbs) * std::sin(HeelAbs));
				// Added resistance in waves, from the actual sea state.
				double WaveResistance = 0.0;
				if (Waves)
				{
					// Summed over the sea's spectrum (Gerritsma-Beukelman shape): a hull pitches and heaves most, and so
					// loses most, in waves near her own length; chop much shorter than her barely moves her, and a
					// long swell she simply rides over. Into the waves the peak moves to longer waves as she goes faster
					// (she meets them more often, so a longer wave still matches her pitch period). Each band counts by
					// how far it comes from ahead.
					const Vec3 Fwd = Q.Forward();
					const double HullBeam = 2.0 * Hull.MaxHalfBeam;
					double Sum = 0.0;
					// The ocean's bins only as far as its mask lets the open sea in where she is (none in a bay). W3: the
					// lake's own bands as the sea map has them where she is (a lee shore's short chop, a shoal's TMA).
					if (Waves->GetSeaMap()) Waves->BandsAt(State.Position.X, State.Position.Y, LocalSeaBands);
					const std::vector<FWaveBand>& SeaBands = Waves->GetSeaMap() ? LocalSeaBands : Waves->Bands();
					const size_t OceanFrom = Waves->OceanBandStart();
					const double OceanShare = OceanFrom < SeaBands.size() ? Waves->OceanShareAt(State.Position.X, State.Position.Y) : 0.0;
					for (size_t BandIndex = 0; BandIndex < SeaBands.size(); ++BandIndex)
					{
						const FWaveBand& Band = SeaBands[BandIndex];
						const double BandShare = BandIndex >= OceanFrom ? OceanShare : 1.0;
						const double IntoWaves = -(std::cos(Band.Direction) * Fwd.X + std::sin(Band.Direction) * Fwd.Y);
						const double Ratio = Band.Wavelength / Lwl;
						const double PeakEnd = 1.2 + 1.0 * Froude * std::max(IntoWaves, 0.0);
						const double R4 = Ratio * Ratio * Ratio * Ratio;
						double Response = R4 / (0.25 + R4);
						if (Ratio > PeakEnd)
						{
							// Past her peak she starts to ride the waves (heave and pitch follow the surface, the relative
							// motion that costs her goes): Jinkine & Ferdinande's long-wave form (1974; carried into
							// STAwave-2 and ITTC 7.5-04-01-01.2), w^11 exp(11/14 (1 - w^14)) in the frequency against the
							// peak's, w = sqrt(peak length / length). About 20% of the peak at 1.5 x its wavelength, 5% at 2 x,
							// as the Delft yachts' measured curves fall (Gerritsma & Keuning). The size effect: the gale's
							// 76 m sea is 2.6 waterlines for the maxi and far past her peak, where a 6 m boat's 15 m chop is
							// near hers. (Before docs/wave-physics/ the tail was a Lorentzian that kept a third at 2.6.)
							const double W2 = PeakEnd / Ratio, W14 = W2 * W2 * W2 * W2 * W2 * W2 * W2;
							Response *= std::pow(W2, 5.5) * std::exp(11.0 / 14.0 * (1.0 - W14));
						}
						// The mean of a sea's added resistance is 2 x the integral of the response (per zeta_a^2) over the
						// spectrum (ORC VPP 2023 eq. 6.61): twice each band's variance. (Before docs/wave-physics/ this was
						// four times, (Hs/2)^2; the coefficients doubled with it, so the change alone moves nothing.)
						Sum += Response * 2.0 * Band.Variance * BandShare * (1.0 + IntoWaves) * (1.0 + IntoWaves) * 0.25;
					}
					// Speed: the response grows as the Froude number to the 1.5 (Jinkine & Ferdinande's amplitude: she
					// meets the waves faster and pitches harder) up to AddedResistanceFroude, where a keelboat's pitching
					// saturates; a beach cat's keeps growing past it, linearly (her speed cap, as she was calibrated). By
					// Froude number, not m/s: a 30 m boat at 4 kn is barely moving through her waves (Fn 0.12), where the
					// J/22 is at Fn 0.27 (the old 2 m/s, so her saturated beat is unchanged); the 1.5 spares light air.
					const double SpeedRatio = Clamp(Froude / AddedResistanceFroude, 0.0, C.AddedResistanceSpeedCap);
					WaveResistance = C.AddedResistanceCoef * kWaterDensity * kGravity * Sum * HullBeam * HullBeam / Lwl
						* (SpeedRatio < 1.0 ? SpeedRatio * std::sqrt(SpeedRatio) : SpeedRatio) * Clamp(Vol / std::max(DesignHullVolume[H], 1e-3), 0.0, 1.0);
				}
				CalmDrag += Friction + Residuary;
				WaveDrag += WaveResistance;
				// Going astern, the transom leads: much more form drag than with the bow first.
				AddBodyForce(Vec3(-Sign(U) * (Friction + Residuary + WaveResistance) * (U < 0.0 ? 1.6 : 1.0), 0.0, 0.0), HullPoint);
			}
			// Cross-flow drag at two stations: sway resistance and yaw damping at low speed.
			const double Share = Vol / std::max(DesignVolume, 1e-6);
			for (double StationX : { 0.328 * Lwl, -0.328 * Lwl })
			{
				const Vec3 P(StationX, Hull.CenterY, -0.12);
				const double VY = Q.Unrotate(PointVelocityThroughWater(P)).Y;
				AddBodyForce(Vec3(0.0, -0.5 * kWaterDensity * C.HullLateralCd * C.HullLateralArea * Share * VY * std::fabs(VY), 0.0), P);
			}
		}
		{
			// Munk moment: the canoe body wants to turn broadside to its motion (part of weather helm).
			const Vec3 CGVelBody = Q.Unrotate(State.Velocity - WaterCurrent - OrbitalFlowAt(Vec3(CenterOfGravity.X, 0.0, -OrbitalDepth[0])));
			TorqueBody.Z += -C.MunkAddedMass * CGVelBody.X * CGVelBody.Y;
			if (C.HeelYawCoef > 0.0 && !C.Hulls.empty())
			{
				// Heel-induced yaw toward windward (positive heel = heeled to port, wind from starboard: bow to starboard).
				const double L = C.Hulls[0].WaterlineLength();
				const double Heel = Clamp(Q.Heel(), -60.0 * kDegToRad, 60.0 * kDegToRad);
				TorqueBody.Z += C.HeelYawCoef * 0.5 * kWaterDensity * CGVelBody.X * std::fabs(CGVelBody.X) * L * L * HullDepth() * std::sin(Heel);
			}
			TorqueBody.Z += -C.YawDampingLinear * State.AngularVelocity.Z;
			TorqueBody.X += -C.ExtraRollDamping * State.AngularVelocity.X;
			if (C.HeelCapDeg > 0.0)
			{
				// Easy mode: no capsize. Measured by the tilt (pitch counts: the gale tacks of FSceneLimits are tuned to it), on
				// the heel's side. That side used to be Sign(Heel), and the push Over^2 unbounded: a Sunfish in irons put down bow
				// first on a bank read far past her cap with her heel near zero, the push flipped every step and she ran off to
				// 1e17 m in under a second. Now the side ramps over the first 2 degrees of heel and the push is held to nine times
				// the cap's (Over <= 3), so no step can fire her over; otherwise it is the cap it was.
				const double Soft = std::max(C.HeelCapSoftDeg, 0.5) * kDegToRad;
				const double Over = std::min(std::max(Q.Tilt() - C.HeelCapDeg * kDegToRad + Soft, 0.0) / Soft, 3.0);
				const double Side = Clamp(Q.Heel() / (2.0 * kDegToRad), -1.0, 1.0);
				TorqueBody.X += -Side * Mass * kGravity * C.HeelCapLeverM * Over * Over;
			}
		}

		ResistancePhase.End();
		FTracePhase EnginePhase("Sailing_Phys_Engines");
		// Engines: thrust lags the throttle by about a second; it falls off toward the propeller's pitch speed.
		double PropWash[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
		double PropWashX[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
		// Twin engines: the split runs one ahead and one astern. With the throttle in neutral the skipper balances
		// them (the one going ahead is eased to match the weaker one astern), so the boat pivots in place.
		const bool bPivot = C.Engines.size() >= 2 && std::fabs(Controls.Throttle) < 0.05 && std::fabs(Controls.ThrottleSplit) > 0.0;
		for (int E = 0; E < int(C.Engines.size()) && E < 4; ++E)
		{
			const FEngineDef& Eng = C.Engines[E];
			double Throttle = Clamp(Controls.Throttle, -1.0, 1.0);
			if (C.Engines.size() >= 2) Throttle = Clamp(Throttle + (Eng.Position.Y < 0.0 ? 1.0 : -1.0) * Controls.ThrottleSplit, -1.0, 1.0);
			if (bPivot && Throttle > 0.0) Throttle *= Eng.ReverseFraction;
			const double Target = Throttle * Eng.MaxThrustN * (Throttle < 0.0 ? Eng.ReverseFraction : 1.0);
			State.EngineThrust[E] = MoveToward(State.EngineThrust[E], Target, Eng.MaxThrustN * Dt);
			const double T = State.EngineThrust[E];
			if (Eng.SailingDragCdA > 0.0)
			{
				// Under sail (thrust off) the locked propeller and its leg drag through the water, fading out as the engine
				// takes up the load (the thrust model's efficiency already holds the propeller's own losses under power).
				const double Idle = Clamp(1.0 - std::fabs(T) / (0.05 * Eng.MaxThrustN), 0.0, 1.0);
				const Vec3 PropWorld = Origin + Q.Rotate(Eng.Position);
				const double Wet = Clamp((WaterAt(PropWorld) - PropWorld.Z) / 0.2, 0.0, 1.0);
				const Vec3 Flow = Q.Unrotate(PointVelocityThroughWater(Eng.Position));
				const double Speed = Flow.Length();
				if (Idle * Wet > 0.0 && Speed > 1e-4)
					AddBodyForce(Flow * (-0.5 * kWaterDensity * Eng.SailingDragCdA * Idle * Wet * Speed), Eng.Position);
			}
			if (std::fabs(T) < 1e-3) continue;
			const double U = Q.Unrotate(PointVelocityThroughWater(Eng.Position)).X;
			const double Vp = Eng.PropSpeedKnots * kKnot;
			// Astern the propeller works backward through its own wake: the thrust is gone by about half the pitch speed.
			const double Eff = T > 0.0 ? std::max(0.0, 1.0 - (U / Vp) * std::fabs(U / Vp)) : std::max(0.0, 1.0 - (U < 0.0 ? (U / (0.5 * Vp)) * (U / (0.5 * Vp)) : 0.0));
			// The propeller has to be in the water to push.
			const Vec3 PropWorld = Origin + Q.Rotate(Eng.Position);
			const double Submerged = Clamp((WaterAt(PropWorld) - PropWorld.Z) / 0.2, 0.0, 1.0);
			const double Thrust = T * Eff * Submerged;
			const double Walk = T < 0.0 ? -Eng.PropWalk * std::fabs(Thrust) : 0.0; // right-handed prop astern: stern to port
			AddBodyForce(Vec3(Thrust, Walk, 0.0), Eng.Position);
			if (Thrust > 0.0 && Eng.Hull < 8)
			{
				// Slipstream over a rudder just aft: steerage at low speed, the way you kick the stern around a dock.
				const double Disc = 0.25 * kPi * Eng.PropDiameter * Eng.PropDiameter;
				PropWash[Eng.Hull] = std::max(PropWash[Eng.Hull], 0.5 * std::sqrt(2.0 * Thrust / (kWaterDensity * Disc)));
				PropWashX[Eng.Hull] = Eng.Position.X;
			}
		}

		EnginePhase.End();
		FTracePhase FoilPhase("Sailing_Phys_Foils");
		// Keels, boards and rudders.
		double Hinge = 0.0;
		{
			double HullDownwash[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
			bool bHasDownwash[8] = { false, false, false, false, false, false, false, false };
			const double Board = Clamp(Controls.Board, 0.0, 1.0);
			auto Immersion = [&](const FFoilParams& P)
			{
				const double Half = 0.5 * P.Area / std::max(P.Chord, 1e-3);
				const Vec3 Root = Origin + Q.Rotate(P.Center + Vec3(0, 0, Half));
				const Vec3 Tip = Origin + Q.Rotate(P.Center - Vec3(0, 0, Half));
				const double Water = WaterAt(Origin + Q.Rotate(P.Center));
				const double Low = std::min(Root.Z, Tip.Z), High = std::max(Root.Z, Tip.Z);
				if (High - Low < 0.05) return Low < Water ? 1.0 : 0.0;
				return Clamp((Water - Low) / (High - Low), 0.0, 1.0);
			};
			for (int Pass = 0; Pass < 2; ++Pass) // lifting foils first (their downwash reaches the rudders)
			{
				for (const FFoilDef& F : C.Foils)
				{
					const bool bRudder = F.Role == EFoilRole::Rudder;
					if (bRudder != (Pass == 1)) continue;
					FFoilParams P = F.Params;
					if (F.bRetractable && !F.Swing.empty())
					{
						// A swing keel turns about its pin: what hangs below the stub at this Board, and where (docs/c22-11).
						const FFoilDef::FSwingPoint S = F.SwingAt(Board);
						if (S.Area < 0.01) continue;
						P.Area = S.Area;
						P.Center.X = S.X;
						P.Center.Z = S.Z;
					}
					else if (F.bRetractable)
					{
						if (Board < 0.02) continue;
						const double Span = F.Span();
						P.Area *= Board;
						P.Center.Z += 0.5 * (1.0 - Board) * Span;
					}
					if (!F.KickUp.empty() && RudderKick > 0.0)
					{
						// A kick-up rudder pushed up by the bottom: the blade's part still under the water (docs/c22-11).
						const FFoilDef::FKickPoint K = F.KickAt(RudderKick);
						if (K.Area < 0.005) continue;
						P.Area = K.Area;
						P.Center.X = K.X;
						P.Center.Z = K.Z;
					}
					const double Wet = Immersion(P);
					if (bRudder) RudderWet = std::max(RudderWet, Wet);
					if (Wet <= 0.0) continue;
					if (C.HasLiftingFoils() && Wet < 1.0)
					{
						// docs/moth-physics/: a foiler's struts pierce the surface. Their side force acts on the wet part (the middle
						// of what is under the water, not of the whole strut), and the spray sheet thrown off where they cut the
						// surface costs 0.24 of q on the thickness squared (Hoerner, Fluid-Dynamic Drag, 10-13; t/c 0.12).
						const double Span = F.Span();
						P.Center.Z -= 0.5 * Span * (1.0 - Wet);
						const Vec3 Through = Q.Unrotate(PointVelocityThroughWater(P.Center));
						const double Thick = 0.12 * P.Chord;
						const double Spray = 0.5 * kWaterDensity * Through.X * std::fabs(Through.X) * 0.24 * Thick * Thick;
						AddBodyForce(Vec3(-Spray, 0.0, 0.0), P.Center + Vec3(0.0, 0.0, 0.5 * Span * Wet));
					}
					if (bOrbitalFlow && C.WaveFoilInertiaScale != 0.0)
					{
						// docs/foil-inertia/: the waves' inertia on the foil (Morison's inertia term). The water accelerating past
						// a fin pushes it with rho (V + Ca V_R) a: its own displaced volume (Froude-Krylov) and the water it carries
						// with it (diffraction). A fin is a flat plate across the flow: Ca = 1 on V_R = pi (c/2)^2 span (DNV-RP-C205
						// table A-1, a flat plate's added mass per length rho pi a^2 with a the half chord; Newman, Marine
						// Hydrodynamics, 4.13). Along the chord it has no added mass, only its volume: a NACA section of t/c 0.12
						// holds 0.68 t c per length. The other half of Morison's term, the added mass the fin drags when it moves
						// itself, is already in the boat's sway and yaw (FBoatConfig::AddedMassRatio, AddedInertiaRatio).
						// docs/frigate-big-seas/: the strip runs along the plate's longer side and its width is the shorter one. A
						// fin deeper than its chord is the case above; a low, long plane (the frigate's keel, 48.7 m by 6.5 m, the
						// J-Class's, a catamaran's skegs) carries pi/4 span^2 per metre of chord. Taking the chord as the width there
						// gave the frigate's keel 12,500 t of carried water, about six times her own mass: the waves threw her
						// sideways and over (89 deg) and she lost her way in a developed sea.
						const double Span = P.Area / std::max(P.Chord, 1e-3);
						const double Volume = 0.68 * 0.12 * P.Chord * P.Chord * Span;
						const double Width = std::min(P.Chord, Span), Length = std::max(P.Chord, Span);
						const double Carried = 1.0 * kPi * 0.25 * Width * Width * Length;
						const Vec3 Accel = Q.Unrotate(OrbitalAccelerationAt(P.Center));
						const double Scale = kWaterDensity * Wet * C.WaveFoilInertiaScale;
						const Vec3 WaveForce(Scale * Volume * Accel.X, Scale * (Volume + Carried) * Accel.Y, 0.0);
						WaveFoilSurge += WaveForce.X;
						AddBodyForce(WaveForce, P.Center);
					}
					const double Vent = 1.0 - F.VentDepth * SmoothStep(F.VentStartDeg * kDegToRad, F.VentEndDeg * kDegToRad, HeelAbs);
					Vec3 Flow = -Q.Unrotate(PointVelocityThroughWater(P.Center));
					const size_t FoilIndex = size_t(&F - C.Foils.data());
					FFoilResult R;
					// docs/foil-lag/: a foil's circulation builds over the chords it travels, not at once (Wagner 1925). R. T.
					// Jones's (1940) fit of Wagner's function, phi(s) = 1 - 0.165 e^(-0.0455 s) - 0.335 e^(-0.3 s) with s the
					// semi-chords travelled (s = 2 U t / c), as a lag on the angle of attack (Leishman, Principles of Helicopter
					// Aerodynamics, 8.14; Katz and Plotkin, Low-Speed Aerodynamics, 13.10): alpha_eff = alpha (1 - A1 - A2) +
					// A1 x1 + A2 x2, each x_i following alpha at b_i 2U/c per second. Steady, alpha_eff = alpha: no polar or steady
					// point moves, and the faster she sails the quicker it catches up. Adrift, the fin's angle swings round
					// with every roll and wave while she makes almost no way: its lift hardly builds (the quasi-steady fin sculled
					// her along at 0.4-0.8 kn). The flow is turned to alpha_eff before the foil reads it.
					auto LagFlow = [&](Vec3 In, const Vec3& ChordDir) -> Vec3
					{
						if (!bOrbitalFlow || C.FoilLiftLagScale == 0.0) return In;
						if (FoilLag.size() != 2 * C.Foils.size()) FoilLag.assign(2 * C.Foils.size(), std::nan(""));
						const double Alpha = std::atan2(ChordDir.X * In.Y - ChordDir.Y * In.X, ChordDir.X * In.X + ChordDir.Y * In.Y);
						double& X1 = FoilLag[2 * FoilIndex];
						double& X2 = FoilLag[2 * FoilIndex + 1];
						if (std::isnan(X1) || std::isnan(X2)) { X1 = X2 = Alpha; return In; }
						const double U = std::max(Vec3(In.X, In.Y, 0.0).Length(), 1e-3);
						const double Rate = 2.0 * U / std::max(P.Chord, 1e-3);
						constexpr double A1 = 0.165, B1 = 0.0455, A2 = 0.335, B2 = 0.3;
						X1 += WrapAngle(Alpha - X1) * (1.0 - std::exp(-B1 * Rate * Dt));
						X2 += WrapAngle(Alpha - X2) * (1.0 - std::exp(-B2 * Rate * Dt));
						const double Turn = C.FoilLiftLagScale * (A1 * WrapAngle(X1 - Alpha) + A2 * WrapAngle(X2 - Alpha));
						const double Cs = std::cos(Turn), Sn = std::sin(Turn);
						return Vec3(In.X * Cs - In.Y * Sn, In.X * Sn + In.Y * Cs, In.Z);
					};
					if (!bRudder)
					{
						Flow = LagFlow(Flow, Vec3(-1, 0, 0));
						R = ComputeFoil(P, Flow, Vec3(-1, 0, 0), kWaterDensity, Vent);
						if (F.Hull < 8 && !bHasDownwash[F.Hull])
						{
							bHasDownwash[F.Hull] = true;
							HullDownwash[F.Hull] = C.KeelDownwashFactor * 2.0 * R.LiftCoefficient / (kPi * P.EffectiveAspectRatio);
						}
					}
					else
					{
						// The rudder sits in the keel's wake: the keel turns the flow by its downwash angle, so the rudder
						// sees less leeway than the keel does. That is why a boat carries weather helm.
						const double Downwash = F.Hull < 8 ? HullDownwash[F.Hull] : 0.0;
						const double Cs = std::cos(-Downwash), Sn = std::sin(-Downwash);
						Flow = Vec3(Flow.X * Cs - Flow.Y * Sn, Flow.X * Sn + Flow.Y * Cs, Flow.Z);
						if (F.Hull < 8 && PropWash[F.Hull] > 0.0 && PropWashX[F.Hull] - P.Center.X < 3.0 && PropWashX[F.Hull] > P.Center.X - 0.5)
						{
							Flow.X -= PropWash[F.Hull];
						}
						const Vec3 Chord(-std::cos(State.RudderAngle), std::sin(State.RudderAngle), 0.0);
						Flow = LagFlow(Flow, Chord);
						R = ComputeFoil(P, Flow, Chord, kWaterDensity, Vent);
						const double Speed = Vec3(Flow.X, Flow.Y, 0.0).Length();
						Hinge += R.LiftCoefficient * 0.5 * kWaterDensity * Speed * Speed * P.Area * Wet * C.RudderStockToCP;
					}
					AddBodyForce(R.Force * Wet, P.Center);
				}
			}
		}

		// docs/moth-physics/: the lifting foils at the struts' feet, the wand and its flap.
		if (C.HasLiftingFoils()) ComputeLiftingFoils(Dt, Controls, Waves, ForceBody, TorqueBody);

		FoilPhase.End();
		// Sails and windage.
		{ FTracePhase SailPhase("Sailing_Phys_Sails"); ComputeSails(Dt, Controls, Wind, ForceBody, TorqueBody); }
		FTracePhase RigWaterPhase("Sailing_Phys_RigInWater");

		// Rig in the water (capsized): the sails and mast drag through the water and the sealed mast floats a little.
		{
			const Vec3 MastBase = Vec3(C.MastX, 0.0, C.BoomZ);
			const int N = 6;
			// The rig reaches as high as the sail does (a lateen's yard stands well above its short mast).
			const double RigTopZ = std::max(C.MastheadZ, C.Main.NumStrips > 0 ? C.Main.Strips[C.Main.NumStrips - 1].ZTop : C.MastheadZ);
			const double SegLen = (RigTopZ - C.BoomZ) / N;
			const double MastSegVol = 0.25 * kPi * C.MastDiameter * C.MastDiameter * SegLen;
			const double SparSegVol = 0.001 * C.SparFloatLiters / N;
			for (int I = 0; I < N; ++I)
			{
				const Vec3 Body = MastBase + Vec3(0.0, 0.0, (I + 0.5) * SegLen);
				const double SegVol = (Body.Z <= C.MastheadZ ? MastSegVol : 0.0) + SparSegVol;
				const Vec3 P = Origin + Q.Rotate(Body);
				const double Depth = WaterAt(P) - P.Z;
				if (Depth <= 0.0) continue;
				const double Wet = Clamp(Depth / 0.3, 0.0, 1.0);
				const Vec3 Vel = State.Velocity + OmegaWorld.Cross(P - CGWorld) - WaterCurrent;
				// The sail beside this part of the mast acts as a large flat plate in the water.
				const double PlateArea = (C.Main.TotalArea + (C.HasJib() ? C.Jib.TotalArea : 0.0)) / N;
				// Quadratic drag, capped at what one step can take out of this point's motion: the masthead of a dinghy
				// has an effective mass of a couple of kilograms, so uncapped drag would overshoot and blow up.
				const Vec3 R = P - CGWorld;
				const double R2 = R.X * R.X + R.Y * R.Y + R.Z * R.Z;
				const double PointMass = 1.0 / (1.0 / Mass + R2 / std::min(EffectiveInertia.X, EffectiveInertia.Y));
				// A sail lying on the water sinks only as fast as the water can flow round a plate that size, so slow motion
				// is resisted too (drag on at least 0.6 m/s): a capsized dinghy lies on her side for a while before she
				// turns turtle, as in the Phase 8 references (SUN-S-004, SUN-S-006, H16-C-004).
				const double Coef = std::min(0.5 * kWaterDensity * 1.2 * PlateArea * std::max(Vel.Length(), 0.6) * Wet, 0.3 * PointMass / Dt);
				const Vec3 Drag = Vel * -Coef;
				AddWorldForce(Drag + Vec3(0.0, 0.0, kWaterDensity * kGravity * SegVol * Wet), P);
			}
		}

		RigWaterPhase.End();
		FTracePhase ContactPhase("Sailing_Phys_Contact");
		// Contact: the bottom (grounding), docks and bridges, dock lines.
		Telemetry.bAground = false;
		Telemetry.bCollision = false;
		Telemetry.DepthUnderKeel = 100.0;
		// MaxOutSpeed > 0 (contacts with a bridge deck): the spring may give the point at most that much outward speed
		// in a step, and friction at most takes the slip out. A hull pitched or capsized under a deck lies metres inside
		// its capsule, and the plain spring then fires the boat out at tens of metres a second (#504): capped, she is
		// eased out. Docks and piles keep the plain spring.
		auto Contact = [&](const Vec3& PointWorld, const Vec3& Normal, double Penetration, double Stiffness, double Damping, double Friction, const Vec3& SurfaceVel = Vec3(), double MaxOutSpeed = 0.0)
		{
			const Vec3 Vel = State.Velocity + OmegaWorld.Cross(PointWorld - CGWorld) - SurfaceVel;
			const double Vn = Vel.Dot(Normal);
			// Damping capped at what one step can take out of the point's motion along the normal (its effective mass there,
			// half of it: several points touch at once). The gains are a J/22's, where the cap is far off; a Sunfish against
			// a pile has a few tens of kilograms at her ends, and the uncapped damping overshot each step until she spun off
			// at 300 kn (Galveston, SailingSim.Lake.InIronsAtLaunch).
			const Vec3 Rb = Q.Unrotate(PointWorld - CGWorld), Nb = Q.Unrotate(Normal), RxN = Rb.Cross(Nb);
			const double InvMass = Nb.X * Nb.X / EffectiveMass.X + Nb.Y * Nb.Y / EffectiveMass.Y + Nb.Z * Nb.Z / EffectiveMass.Z
				+ RxN.X * RxN.X / EffectiveInertia.X + RxN.Y * RxN.Y / EffectiveInertia.Y + RxN.Z * RxN.Z / EffectiveInertia.Z;
			const double Spring = MaxOutSpeed > 0.0 ? std::min(Stiffness * Penetration, MaxOutSpeed / (InvMass * Dt)) : Stiffness * Penetration;
			const double Fn = std::max(0.0, Spring - std::min(Damping, 0.5 / (InvMass * Dt)) * Vn);
			const Vec3 Vt = Vel - Normal * Vn;
			const double VtLen = Vt.Length();
			// Regularized Coulomb friction: smooth near zero slip so a grounded boat settles instead of jittering.
			Vec3 Ft = VtLen > 1e-6 ? Vt * (-Friction * Fn / std::max(VtLen, 0.05)) * std::min(1.0, VtLen / 0.05) : Vec3();
			if (MaxOutSpeed > 0.0 && VtLen > 1e-6)
			{
				const Vec3 Tb = Q.Unrotate(Vt / VtLen), RxT = Rb.Cross(Tb);
				const double InvMassT = Tb.X * Tb.X / EffectiveMass.X + Tb.Y * Tb.Y / EffectiveMass.Y + Tb.Z * Tb.Z / EffectiveMass.Z
					+ RxT.X * RxT.X / EffectiveInertia.X + RxT.Y * RxT.Y / EffectiveInertia.Y + RxT.Z * RxT.Z / EffectiveInertia.Z;
				const double FtMax = 0.5 * VtLen / (InvMassT * Dt);
				if (Ft.Length() > FtMax) Ft = Ft * (FtMax / Ft.Length());
			}
			AddWorldForce(Normal * Fn + Ft, PointWorld);
		};
		const double ContactScale = std::max(1.0, Mass / 1052.0); // stiffer contacts for heavier boats, same feel
		// A contact with a bridge deck may add at most this much outward speed (m/s) to its point in one step.
		const double kDeckOutSpeed = 3.0;
		double KickNeeded = 0.0;
		if (Terrain && Terrain->IsValid())
		{
			for (size_t K = 0; K < BottomPoints.size(); ++K)
			{
				Vec3 B = BottomPoints[K];
				const int FoilIndex = K < BottomPointFoil.size() ? BottomPointFoil[K] : -1;
				const FFoilDef* Foil = FoilIndex >= 0 ? &C.Foils[FoilIndex / 2] : nullptr;
				const double Side = FoilIndex >= 0 && FoilIndex % 2 == 1 ? -1.0 : 1.0; // leading or trailing probe
				if (Foil && Foil->bRetractable && !Foil->Swing.empty())
				{
					// The swing keel's foot where it is now: raised, she floats over shallows the keel down would hit.
					const FFoilDef::FSwingPoint S = Foil->SwingAt(Clamp(Controls.Board, 0.0, 1.0));
					B = Vec3(S.TipX + Side * 0.1, B.Y, S.TipZ);
				}
				if (Foil && !Foil->KickUp.empty())
				{
					// A kick-up rudder: the bottom pushes the blade up (the least kick that clears it) and never grounds her; only
					// kicked right up and still touching would it (it can't: the blade is then out of the water).
					auto TipWorld = [&](const FFoilDef::FKickPoint& KP) { return Origin + Q.Rotate(Vec3(KP.TipX + Side * 0.05, B.Y, KP.TipZ)); };
					auto Clear = [&](const FFoilDef::FKickPoint& KP) { const Vec3 T = TipWorld(KP); return T.Z - Terrain->HeightAt(T.X, T.Y); };
					double Need = 0.0;
					if (Clear(Foil->KickAt(0.0)) < 0.0)
					{
						Need = 1.0;
						double PrevKick = 0.0, PrevClear = -1.0;
						for (const FFoilDef::FKickPoint& KP : Foil->KickUp)
						{
							const double Now = Clear(KP);
							if (Now >= 0.0) { Need = PrevClear < 0.0 && Now > PrevClear ? PrevKick + (KP.Kick - PrevKick) * (-PrevClear) / (Now - PrevClear) : KP.Kick; break; }
							PrevKick = KP.Kick; PrevClear = Now;
						}
					}
					KickNeeded = std::max(KickNeeded, Need);
					const double Depth = Clear(Foil->KickAt(std::max(RudderKick, Need)));
					Telemetry.DepthUnderKeel = std::min(Telemetry.DepthUnderKeel, Depth);
					if (Need >= 1.0 && Depth < 0.0) Telemetry.bAground = true;
					continue;
				}
				const Vec3 P = Origin + Q.Rotate(B);
				const double Ground = Terrain->HeightAt(P.X, P.Y);
				Telemetry.DepthUnderKeel = std::min(Telemetry.DepthUnderKeel, P.Z - Ground);
				if (P.Z < Ground)
				{
					// Soft lake mud: firm enough to stop the boat, with a lot of friction.
					const double GX = (Terrain->HeightAt(P.X + 1.0, P.Y) - Terrain->HeightAt(P.X - 1.0, P.Y)) * 0.5;
					const double GY = (Terrain->HeightAt(P.X, P.Y + 1.0) - Terrain->HeightAt(P.X, P.Y - 1.0)) * 0.5;
					// Penetration capped: a boat put down inside the bank is eased out, not fired out.
					Contact(P, Vec3(-GX, -GY, 1.0).Normalized(), std::min(Ground - P.Z, 0.3), 2.5e5 * ContactScale, 3.0e4 * ContactScale, 0.8);
					Telemetry.bAground = true;
				}
			}
		}
		{
			// The kick-up rudder goes up at once and drops back over KickDownSeconds once the bottom lets it.
			double DownSeconds = 0.0;
			for (const FFoilDef& F : C.Foils) if (!F.KickUp.empty()) DownSeconds = std::max(DownSeconds, F.KickDownSeconds);
			RudderKick = KickNeeded >= RudderKick ? KickNeeded : std::max(KickNeeded, RudderKick - Dt / std::max(DownSeconds, 1e-3));
			Telemetry.RudderKick = RudderKick;
		}
		if (Obstacles && !Obstacles->empty() && ObstacleRows > 0)
		{
			for (const Vec3& HP : OutlinePoints)
			{
				const Vec3 P = Origin + Q.Rotate(HP);
				const int BR = int(std::floor((P.X - ObstacleX0) / ObstacleCell)), BC = int(std::floor((P.Y - ObstacleY0) / ObstacleCell));
				if (BR < 0 || BC < 0 || BR >= ObstacleRows || BC >= ObstacleCols) continue;
				for (const int SegmentIndex : ObstacleBuckets[size_t(BR) * ObstacleCols + BC])
				{
					const FObstacleSegment& S = (*Obstacles)[SegmentIndex];
					if (P.Z < S.Bottom || P.Z > S.Top) continue;
					const double SX = S.BX - S.AX, SY = S.BY - S.AY;
					const double Len2 = SX * SX + SY * SY;
					const double T = Len2 > 1e-9 ? Clamp(((P.X - S.AX) * SX + (P.Y - S.AY) * SY) / Len2, 0.0, 1.0) : 0.0;
					const double CX = S.AX + SX * T, CY = S.AY + SY * T;
					const double DX = P.X - CX, DY = P.Y - CY;
					const double Dist = std::sqrt(DX * DX + DY * DY);
					const double Pen = S.Radius + 0.1 - Dist;
					if (Pen > 0.0 && Dist > 1e-6)
					{
						// A hull point in a deck's slab is a boat pitched or capsized under the deck, metres inside its
						// capsule: eased out like the mast, not fired out. Docks and piles (Bottom below the water) as before.
						Contact(P, Vec3(DX / Dist, DY / Dist, 0.0), Pen, 1.5e5 * ContactScale, 2.0e4 * ContactScale, 0.3, Vec3(), S.Bottom > 0.0 ? kDeckOutSpeed : 0.0);
						Telemetry.bCollision = true;
					}
				}
			}
			// A pier end or a pile between two outline points (#3 of the Nov 11 physics review: a 0.5 m pier end went 1.8 m
			// into the J/22's side between stations 2 m apart): each end of a segment that leaves the side at more than 30
			// deg meets the deck edge where it projects onto it, pushed along the edge's outward normal. Only what the two
			// points' own contacts with that segment don't already give (so near a point the push is the point's, and
			// alongside a dock, where no end comes in, nothing changes). An end deeper than half the beam inside belongs to
			// the other side's edge.
			for (const FOutlineEdge& Edge : OutlineEdges)
			{
				const Vec3 PA = Origin + Q.Rotate(OutlinePoints[size_t(Edge.A)]);
				const Vec3 PB = Origin + Q.Rotate(OutlinePoints[size_t(Edge.B)]);
				Vec3 Out = Q.Rotate(Edge.Out);
				Out.Z = 0.0;
				if (Out.LengthXY() < 0.5) continue; // the edge lies near flat (on her side): the points do the work
				Out = Out.Normalized();
				const double EX = PB.X - PA.X, EY = PB.Y - PA.Y;
				const double ELen2 = EX * EX + EY * EY;
				if (ELen2 < 1e-6) continue;
				// The segments in the cells of the edge's two ends (an edge is a couple of metres, a cell 32: at most two cells,
				// and a bucket lists its segments in ascending order, so the second cell skips the first's by a binary search).
				auto CellOf = [&](const Vec3& P) -> const std::vector<int>*
				{
					const int BR = int(std::floor((P.X - ObstacleX0) / ObstacleCell)), BC = int(std::floor((P.Y - ObstacleY0) / ObstacleCell));
					if (BR < 0 || BC < 0 || BR >= ObstacleRows || BC >= ObstacleCols) return nullptr;
					return &ObstacleBuckets[size_t(BR) * ObstacleCols + BC];
				};
				const std::vector<int>* CellA = CellOf(PA);
				const std::vector<int>* CellB = CellOf(PB);
				if (CellB == CellA) CellB = nullptr;
				for (const std::vector<int>* Cell : { CellA, CellB })
				{
					if (!Cell) continue;
					for (const int SegmentIndex : *Cell)
					{
						if (Cell == CellB && CellA && std::binary_search(CellA->begin(), CellA->end(), SegmentIndex)) continue;
						const FObstacleSegment& S = (*Obstacles)[SegmentIndex];
						const double SX = S.BX - S.AX, SY = S.BY - S.AY;
						const double SLen = std::sqrt(SX * SX + SY * SY);
						// A point's own contact with this segment (as above), to leave out of the edge's.
						auto PointPen = [&](const Vec3& P)
						{
							if (P.Z < S.Bottom || P.Z > S.Top) return 0.0;
							const double T = SLen > 1e-9 ? Clamp(((P.X - S.AX) * SX + (P.Y - S.AY) * SY) / (SLen * SLen), 0.0, 1.0) : 0.0;
							const double DX = P.X - (S.AX + SX * T), DY = P.Y - (S.AY + SY * T);
							return std::max(S.Radius + 0.1 - std::sqrt(DX * DX + DY * DY), 0.0);
						};
						for (int End = 0; End < (SLen > 1e-6 ? 2 : 1); ++End)
						{
							const double CX = End == 0 ? S.AX : S.BX, CY = End == 0 ? S.AY : S.BY;
							// The segment must run away from the side from this end (a pile has no direction).
							if (SLen > 1e-6)
							{
								const double Away = ((End == 0 ? SX : -SX) * Out.X + (End == 0 ? SY : -SY) * Out.Y) / SLen;
								if (Away < 0.5) continue;
							}
							const double U = ((CX - PA.X) * EX + (CY - PA.Y) * EY) / ELen2;
							if (U <= 0.0 || U >= 1.0) continue;
							const Vec3 P = PA + (PB - PA) * U;
							if (P.Z < S.Bottom || P.Z > S.Top) continue;
							const double Outside = (CX - P.X) * Out.X + (CY - P.Y) * Out.Y; // the end's distance out from the edge
							// Half her beam where it meets the edge (at a fine bow a fixed half of the widest beam reached past the
							// other side: a pile off the port bow was pushed into her by the starboard edge, QA on #641).
							if (Outside < -0.5 * (Edge.HalfA + (Edge.HalfB - Edge.HalfA) * U)) continue;
							const double Pen = S.Radius + 0.1 - Outside - std::max(PointPen(PA), PointPen(PB));
							if (Pen > 0.0)
							{
								Contact(P, Out * -1.0, Pen, 1.5e5 * ContactScale, 2.0e4 * ContactScale, 0.3, Vec3(), S.Bottom > 0.0 ? kDeckOutSpeed : 0.0);
								Telemetry.bCollision = true;
							}
						}
					}
				}
			}
			// The mast against bridge decks: the decks near any point of the spar, each met once where the spar crosses
			// its slab (several probes on one deck would stack their springs and spin a light boat round, #504).
			if (!MastPoints.empty())
			{
				const Vec3 Base = Origin + Q.Rotate(MastPoints.front()), Head = Origin + Q.Rotate(MastPoints.back());
				const double LoZ = std::min(Base.Z, Head.Z), HiZ = std::max(Base.Z, Head.Z);
				MastSegments.clear();
				for (const Vec3& MP : MastPoints)
				{
					const Vec3 P = Origin + Q.Rotate(MP);
					const int BR = int(std::floor((P.X - ObstacleX0) / ObstacleCell)), BC = int(std::floor((P.Y - ObstacleY0) / ObstacleCell));
					if (BR < 0 || BC < 0 || BR >= ObstacleRows || BC >= ObstacleCols) continue;
					for (const int SegmentIndex : ObstacleBuckets[size_t(BR) * ObstacleCols + BC])
						if (std::find(MastSegments.begin(), MastSegments.end(), SegmentIndex) == MastSegments.end()) MastSegments.push_back(SegmentIndex);
				}
				for (const int SegmentIndex : MastSegments)
				{
					const FObstacleSegment& S = (*Obstacles)[SegmentIndex];
					const double SlabLo = std::max(S.Bottom, LoZ), SlabHi = std::min(S.Top, HiZ);
					if (SlabLo > SlabHi) continue;
					// The spar's point inside the slab nearest the deck: its crossing at the slab's bottom or top, whichever
					// leans closer (a heeled spar meets the face low or high, not in the middle). A spar lying flat
					// (HiZ = LoZ) is taken at its foot.
					const double SX = S.BX - S.AX, SY = S.BY - S.AY;
					const double Len2 = SX * SX + SY * SY;
					Vec3 P; double DX = 0.0, DY = 0.0, Dist = 1e30;
					for (const double ZAt : { SlabLo, SlabHi })
					{
						const double F = HiZ > LoZ + 1e-6 ? Clamp((ZAt - Base.Z) / (Head.Z - Base.Z), 0.0, 1.0) : 0.0;
						const Vec3 Pz = Base + (Head - Base) * F;
						const double T = Len2 > 1e-9 ? Clamp(((Pz.X - S.AX) * SX + (Pz.Y - S.AY) * SY) / Len2, 0.0, 1.0) : 0.0;
						const double Dx = Pz.X - (S.AX + SX * T), Dy = Pz.Y - (S.AY + SY * T);
						const double D = std::sqrt(Dx * Dx + Dy * Dy);
						if (D < Dist) { Dist = D; DX = Dx; DY = Dy; P = Pz; }
					}
					const double Pen = S.Radius + 0.1 - Dist;
					if (Pen > 0.0 && Dist > 1e-6)
					{
						// The push is taken low on the spar (within 2 m of the centre of gravity): the rig is rigid here,
						// so at the masthead the few kilograms behind it would make the spring soft and let the hull slide
						// on under the deck, pitched up on her transoms, while the real rig would bend or break. Low, the
						// deck stops the boat as a dock does, with a modest heel.
						const Vec3 Low(P.X, P.Y, std::min(P.Z, CGWorld.Z + 2.0));
						Contact(Low, Vec3(DX / Dist, DY / Dist, 0.0), Pen, 1.5e5 * ContactScale, 2.0e4 * ContactScale, 0.3, Vec3(), kDeckOutSpeed);
						Telemetry.bCollision = true;
					}
				}
			}
		}
		ContactPhase.End();
		FTracePhase VesselPhase("Sailing_Phys_VesselContactMooring");
		// Other vessels: the same contact as a dock, moving with the other hull (a fender-off, not a crash model).
		Telemetry.bVesselContact = false;
		for (const FObstacleSegment& S : MovingObstacles)
		{
			for (const Vec3& HP : OutlinePoints)
			{
				const Vec3 P = Origin + Q.Rotate(HP);
				if (P.Z < S.Bottom || P.Z > S.Top) continue;
				const double SX = S.BX - S.AX, SY = S.BY - S.AY;
				const double Len2 = SX * SX + SY * SY;
				const double T = Len2 > 1e-9 ? Clamp(((P.X - S.AX) * SX + (P.Y - S.AY) * SY) / Len2, 0.0, 1.0) : 0.0;
				const double DX = P.X - (S.AX + SX * T), DY = P.Y - (S.AY + SY * T);
				const double Dist = std::sqrt(DX * DX + DY * DY);
				const double Pen = S.Radius + 0.1 - Dist;
				if (Pen > 0.0 && Dist > 1e-6)
				{
					Contact(P, Vec3(DX / Dist, DY / Dist, 0.0), Pen, 1.5e5 * ContactScale, 2.0e4 * ContactScale, 0.3, Vec3(S.VX, S.VY, 0.0));
					Telemetry.bCollision = true;
					Telemetry.bVesselContact = true;
				}
			}
		}
		for (const FMooringLine& Line : Mooring)
		{
			const Vec3 P = Origin + Q.Rotate(Line.BodyPoint);
			const Vec3 D = Line.Anchor - P;
			const double Dist = D.Length();
			if (Dist > Line.Length && Dist > 1e-6)
			{
				const Vec3 Dir = D / Dist;
				const Vec3 Vel = State.Velocity + OmegaWorld.Cross(P - CGWorld);
				// Nylon dock line: stretchy, with damping only while it is being pulled tighter.
				const double Tension = (6000.0 * (Dist - Line.Length) + 1500.0 * std::max(0.0, -Vel.Dot(Dir))) * ContactScale;
				AddWorldForce(Dir * Tension, P);
			}
		}

		VesselPhase.End();
		FTracePhase IntegratePhase("Sailing_Phys_IntegrateCrewTelemetry");
		// Combine and integrate (semi-implicit Euler). Added mass and inertia act along body axes.
		ForceWorld += Q.Rotate(ForceBody);
		const Vec3 TorqueTotalBody = Q.Unrotate(TorqueWorld) + TorqueBody;
		const Vec3 AccelBody = Q.Unrotate(ForceWorld).Div(EffectiveMass);
		State.Velocity += Q.Rotate(AccelBody) * Dt;

		const Vec3& W = State.AngularVelocity;
		const Vec3 Gyro = W.Cross(Inertia.Mul(W));
		const Vec3 AngularAccel = (TorqueTotalBody - Gyro).Div(EffectiveInertia);
		State.AngularVelocity += AngularAccel * Dt;
		{
			// Crew C1: the accelerations the crew feel against gravity, smoothed over 25 ms.
			const double K = std::min(1.0, Dt / 0.025);
			Telemetry.AccelBody += (AccelBody - Telemetry.AccelBody) * K;
			Telemetry.AngularAccelBody += (AngularAccel - Telemetry.AngularAccelBody) * K;
		}

		if (PassageAnchor.bValid)
		{
			const FMapPoint Next = Passage.AdvanceGrid(PassageAnchor, { State.Position.X, State.Position.Y },
				{ State.Velocity.X * Dt, State.Velocity.Y * Dt });
			State.Position.X = Next.North;
			State.Position.Y = Next.East;
			State.Position.Z += State.Velocity.Z * Dt;
		}
		else State.Position += State.Velocity * Dt;
		const Vec3& W2 = State.AngularVelocity;
		const Quat Spin = State.Orientation * Quat(W2.X, W2.Y, W2.Z, 0.0);
		State.Orientation = Quat(
			State.Orientation.X + 0.5 * Spin.X * Dt, State.Orientation.Y + 0.5 * Spin.Y * Dt,
			State.Orientation.Z + 0.5 * Spin.Z * Dt, State.Orientation.W + 0.5 * Spin.W * Dt).Normalized();

		// Rudder: the helm holds the tiller with finite stiffness, so the rudder's hinge moment pushes it
		// toward streaming with the flow. That offset is the weather (or lee) helm you feel.
		const double Commanded = Clamp(Controls.Tiller, -1.0, 1.0) * C.MaxRudderAngleDeg * kDegToRad;
		const double RudderTarget = Clamp(Commanded - Hinge / C.HelmStiffness, -C.MaxRudderAngleDeg * kDegToRad, C.MaxRudderAngleDeg * kDegToRad);
		State.RudderAngle += (RudderTarget - State.RudderAngle) * std::min(1.0, Dt / C.RudderResponseTime);

		// Crew: to the windward side, sitting, hiking or out on the trapeze; on the board (or the righting line)
		// to bring a capsized boat back up.
		const double HeelNow = Q.Heel();
		const double TiltNow = Q.Tilt(); // like |heel|, but reads 180 deg turned turtle (the heel reads near 0 there)
		double TargetY, TargetZ = 0.0;
		const bool bRighting = Controls.bRighting && C.RightingLever > 0.0 && TiltNow > 50.0 * kDegToRad;
		if (bRighting && TiltNow > 150.0 * kDegToRad && !C.bMultihull)
		{
			// Turned turtle: stand on the edge of the upturned hull and lean right back on the board, which pulls her
			// onto her side first (then the usual righting below brings her up).
			TargetY = (HeelNow >= 0.0 ? 1.0 : -1.0) * (0.5 * C.Beam + 1.6 * C.RightingLever);
			TargetZ = -1.2 * C.RightingLever;
		}
		else if (bRighting)
		{
			// Heeled to port (positive heel): the port hull (or the port side) is down.
			double DownHullY = 0.0;
			for (const FHullShape& Hull : C.Hulls) if (HeelNow > 0.0 ? Hull.CenterY < DownHullY : Hull.CenterY > DownHullY) DownHullY = Hull.CenterY;
			TargetY = DownHullY;
			TargetZ = -C.RightingLever;
		}
		else if (TiltNow > 60.0 * kDegToRad)
		{
			// On its side: the crew has fallen in, or is hanging on at the centerline, until they try to right her.
			TargetY = 0.0;
		}
		else
		{
			const double Hike = Clamp(Controls.Hike, -1.0, 1.0);
			TargetY = State.WindwardSide * (Hike >= 0.0 ? C.CrewSitOut + C.CrewHikeOut * Hike : C.CrewSitOut * (1.0 + 2.0 * Hike));
		}
		// Fore and aft: dinghies only (the rest have nowhere to go), and only sailing (not righting or capsized).
		const double TargetX = bRighting || TiltNow > 60.0 * kDegToRad ? 0.0 : -Clamp(Controls.CrewAft, 0.0, 1.0) * C.CrewAftRange;
		State.CrewOffset = MoveToward(State.CrewOffset, TargetY, C.CrewMoveSpeed * Dt);
		State.CrewOffsetZ = MoveToward(State.CrewOffsetZ, TargetZ, C.CrewMoveSpeed * Dt);
		State.CrewOffsetX = MoveToward(State.CrewOffsetX, TargetX, 0.5 * C.CrewMoveSpeed * Dt);

		State.Time += Dt;

		// Telemetry.
		FBoatTelemetry& T = Telemetry;
		const Vec3 VelBody = Q.Unrotate(State.Velocity);
		T.BoatSpeed = State.Velocity.LengthXY();
		T.ForwardSpeed = VelBody.X;
		T.Heading = Q.Heading();
		T.Heel = Q.Heel();
		T.Pitch = Q.Pitch();
		// Leeway is measured through the water (what the keel feels); course over ground includes the current.
		const Vec3 VelWater = State.Velocity - WaterCurrent;
		T.SpeedThroughWater = Q.Unrotate(VelWater).X;
		T.Leeway = VelWater.LengthXY() > 0.2 ? WrapAngle(std::atan2(VelWater.Y, VelWater.X) - T.Heading) : 0.0;
		T.CourseOverGround = T.BoatSpeed > 0.05 ? std::atan2(State.Velocity.Y, State.Velocity.X) : T.Heading;
		const Vec3 TrueWind = Wind.VelocityAt(Vec3(CGWorld.X, CGWorld.Y, 10.0), State.Time);
		T.TrueWindSpeed = TrueWind.LengthXY();
		const double WindFrom = std::atan2(-TrueWind.Y, -TrueWind.X);
		T.TrueWindAngle = WrapAngle(WindFrom - T.Heading);
		T.VMG = T.TrueWindSpeed > 1e-3 ? State.Velocity.Dot(-TrueWind / T.TrueWindSpeed) : 0.0;
		const Vec3 Masthead = Vec3(C.MastX, 0.0, C.MastheadZ);
		const Vec3 MastheadWorld = BodyToWorld(Masthead);
		T.MastheadWindBody = Q.Unrotate(Wind.VelocityAt(MastheadWorld, State.Time) - PointVelocityWorld(Masthead));
		T.ApparentWindSpeed = T.MastheadWindBody.LengthXY();
		T.ApparentWindAngle = std::atan2(-T.MastheadWindBody.Y, -T.MastheadWindBody.X);
		T.RudderAngle = State.RudderAngle;
		// Weather helm: the hinge moment pushes the rudder toward turning the bow into the wind (the helm must hold it).
		T.HelmForce = -(Hinge / C.TillerLength) * State.WindwardSide;
		T.bInIrons = std::fabs(T.TrueWindAngle) < 35.0 * kDegToRad && T.ForwardSpeed < 0.5 * kKnot;
		T.Froude = T.BoatSpeed / std::sqrt(kGravity * std::max(C.WaterlineLength, 0.5));
		T.CalmResistance = CalmDrag;
		T.WaveResistance = WaveDrag;
		T.WaveSlopeSurge = SlopeSurge;
		T.WaveFoilSurge = WaveFoilSurge;
		T.RudderImmersion = RudderWet >= 0.0 ? RudderWet : 1.0;
		bool bAnyPlaning = false;
		for (const FHullShape& Hull : C.Hulls) bAnyPlaning |= Hull.PlaningLift > 0.0;
		T.bPlaning = (bAnyPlaning || C.bMultihull) && MaxFroude > 0.65 && HeelAbs < 40.0 * kDegToRad;
		T.bFlyingHull = false;
		if (C.bMultihull && NumHulls >= 2)
		{
			// A catamaran flies its windward hull; a trimaran its main hull (the windward ama is always up).
			if (NumHulls == 2)
			{
				for (int H = 0; H < 2; ++H) T.bFlyingHull |= HullVolume[H] < 0.01 * DesignVolume;
			}
			else
			{
				T.bFlyingHull = HullVolume[0] < 0.02 * DesignVolume;
			}
		}
		// A foiler flies once her hull is clear of the water (docs/moth-physics/).
		T.bFoiling = C.HasLiftingFoils() && HullVolume[0] < 0.02 * std::max(DesignHullVolume.empty() ? DesignVolume : DesignHullVolume[0], 1e-6)
			&& Q.Tilt() < 60.0 * kDegToRad;
		// Lying on her side or turned turtle (the heel alone reads near zero upside down).
		State.CapsizedTime = Q.Tilt() > CapsizeTiltRad ? State.CapsizedTime + Dt : 0.0;
		T.bCapsized = State.CapsizedTime > 2.0;

		// Windward side with hysteresis, from the apparent wind over the moving boat at masthead height. Not from the
		// masthead's own motion: a rolling mast swings the wind there from side to side, and a crew that followed it
		// would rock the boat (in a calm she rocked herself up to a knot). Not while knocked flat either.
		const Vec3 CrewWind = Q.Unrotate(Wind.VelocityAt(MastheadWorld, State.Time) - State.Velocity);
		const double CrewAwa = std::atan2(-CrewWind.Y, -CrewWind.X);
		if (CrewWind.LengthXY() > 0.5 && std::fabs(CrewAwa) > 15.0 * kDegToRad && std::fabs(CrewAwa) < 165.0 * kDegToRad && HeelAbs < 45.0 * kDegToRad)
		{
			State.WindwardSide = CrewAwa > 0.0 ? 1 : -1;
		}
	}

	void FBoatModel::ComputeLiftingFoils(double Dt, const FBoatControls& Controls, const FWaveField* Waves, Vec3& ForceBody, Vec3& TorqueBody)
	{
		const FBoatConfig& C = Config;
		const Quat& Q = State.Orientation;
		const Vec3 Origin = OriginPosition();
		auto WaterAt = [&](const Vec3& P) { return Waves ? Waves->Height(P.X, P.Y, State.Time) : 0.0; };
		FBoatTelemetry& T = Telemetry;
		if (LiftingVent.size() != C.LiftingFoils.size()) LiftingVent.assign(C.LiftingFoils.size(), 1.0);

		// The wand: its tip trails on the water, read where the tip lies (its last angle's reach).
		if (C.Wand.Has())
		{
			const FWandDef& W = C.Wand;
			const Vec3 Pivot = Origin + Q.Rotate(W.Pivot);
			const Vec3 Ahead = Vec3(Q.Forward().X, Q.Forward().Y, 0.0).Normalized();
			// (The moth's wand trails aft of its pivot, its paddle pushed back by the water: docs/moth-13.)
			const double Reach = W.Length * std::sin(Clamp(T.WandDeg, 0.0, 90.0) * kDegToRad);
			const double H = Pivot.Z - WaterAt(Pivot - Ahead * Reach);
			// Lifted clear (h past its length) the wand hangs upright on its stop; pushed under, it lies flat.
			const double Angle = std::acos(Clamp(H / W.Length, 0.0, 1.0));
			T.WandDeg = Angle * kRadToDeg;
			const double Set = W.SetAngleDeg - Clamp(Controls.RideHeight, -1.0, 1.0) * W.RideHeightRangeDeg;
			const double Command = (W.FlapAtSetDeg + W.GearingFlapPerWand * (T.WandDeg - Set)) * kDegToRad;
			FlapAngle += (Command - FlapAngle) * std::min(1.0, Dt / std::max(W.LagSeconds, 1e-3));
		}

		T.bVentilated = false;
		T.MainFoilLift = T.ElevatorLift = 0.0;
		for (size_t I = 0; I < C.LiftingFoils.size(); ++I)
		{
			const FLiftingFoilDef& F = C.LiftingFoils[I];
			FLiftingFoilParams P = F.Params;
			double Flap = 0.0;
			if (F.bWandFlap)
			{
				FlapAngle = Clamp(FlapAngle, P.FlapMinDeg * kDegToRad, P.FlapMaxDeg * kDegToRad);
				Flap = FlapAngle;
				T.FlapDeg = Flap * kRadToDeg;
			}
			if (F.bElevator)
			{
				P.IncidenceDeg += Clamp(Controls.ElevatorTrim, -1.0, 1.0) * C.ElevatorTrimRangeDeg;
				T.ElevatorDeg = P.IncidenceDeg;
			}
			// Depth: the centre's and each tip's (heeled, one tip comes up toward the surface).
			const Vec3 Centre = Origin + Q.Rotate(P.Center);
			const Vec3 TipA = Origin + Q.Rotate(P.Center + Vec3(0.0, 0.5 * P.Span, 0.0));
			const Vec3 TipB = Origin + Q.Rotate(P.Center - Vec3(0.0, 0.5 * P.Span, 0.0));
			const double Depth = WaterAt(Centre) - Centre.Z;
			const double DepthA = WaterAt(TipA) - TipA.Z, DepthB = WaterAt(TipB) - TipB.Z;
			const double MinTip = std::min(DepthA, DepthB), MaxTip = std::max(DepthA, DepthB);
			if (F.bWandFlap) T.MainFoilDepth = Depth;
			// The share of the span under the water (a tip out of it carries nothing).
			const double Wet = MaxTip <= 0.0 ? 0.0 : (MinTip >= 0.0 ? 1.0 : MaxTip / (MaxTip - MinTip));
			double& Vent = LiftingVent[I];
			if (MinTip < F.BreachDepth) Vent = std::max(F.VentedLift, Vent - (1.0 - F.VentedLift) * Dt / std::max(F.VentSeconds, 1e-3));
			else if (MinTip > F.ReattachChords * P.Chord()) Vent = std::min(1.0, Vent + (1.0 - F.VentedLift) * Dt / std::max(F.ReattachSeconds, 1e-3));
			T.bVentilated |= Vent < 0.9;
			if (Wet <= 0.0) continue;
			const double Surface = FreeSurfaceLiftFactor(std::max(Depth, 0.0) / std::max(P.Chord(), 1e-3));
			const Vec3 Flow = -Q.Unrotate(PointVelocityThroughWater(P.Center));
			const FFoilResult R = ComputeLiftingFoil(P, Flow, Flap, kWaterDensity, Surface * Vent);
			const Vec3 Force = R.Force * Wet;
			ForceBody += Force;
			TorqueBody += (P.Center - CenterOfGravity).Cross(Force);
			// Rolling, the wing meets the water at a different angle along its span: the lift's spread is a roll damping,
			// rho/2 V a S (b^2 / 12) p for a constant chord (the point model at the centre has none of it).
			const double V = std::sqrt(Flow.X * Flow.X + Flow.Z * Flow.Z);
			const double Slope = P.AsWing().LiftSlope() * Surface * Vent;
			TorqueBody.X += -0.5 * kWaterDensity * V * Slope * P.Area * Wet * (P.Span * P.Span / 12.0) * State.AngularVelocity.X;
			if (F.bWandFlap) T.MainFoilLift += Force.Z;
			if (F.bElevator) T.ElevatorLift += Force.Z;
		}
		// The hull's bottom over the water, under the main foil.
		{
			const double X = C.LiftingFoils.front().Params.Center.X;
			const Vec3 Bottom = Origin + Q.Rotate(Vec3(X, 0.0, -CanoeDepth));
			T.RideHeight = Bottom.Z - WaterAt(Bottom);
		}
	}

	template <typename FApparent>
	void FBoatModel::ComputeSquareSails(double Dt, const FBoatControls& Controls, const FApparent& Apparent, Vec3& ForceBody, Vec3& TorqueBody)
	{
		// docs/frigate-physics/: the square rig. Each sail is one panel at its centre, its chord the yard (SquareRig.h).
		const FSquareRig& R = Config.Square;
		const Quat& Q = State.Orientation;
		const Vec3 Origin = OriginPosition();
		FBoatTelemetry& T = Telemetry;
		const int N = std::min(int(R.Sails.size()), kMaxSquareSails);
		T.NumSquareSails = N;
		auto AngleFrom = [](const Vec3& AirBody) { return std::atan2(-AirBody.Y, -AirBody.X); };

		// The crew at the braces and the gear: yards and sails move toward the controls at their pace.
		for (int I = 0; I < N; ++I)
		{
			const FSquareSailDef& S = R.Sails[I];
			const double Target = YardAngleFor(R, I, Controls.Brace[std::min(std::max(S.Mast, 0), kMaxMasts - 1)]);
			State.YardAngle[I] = MoveToward(State.YardAngle[I], Target, R.BraceDegPerSecond * kDegToRad * Dt);
			const bool bSet = Controls.SquareSet[I] == ESailSet::Set;
			State.SquareOut[I] = MoveToward(State.SquareOut[I], bSet ? 1.0 : 0.0, Dt / std::max(bSet ? R.SetSeconds : R.ClewSeconds, 0.1));
		}

		// Each mast's apparent wind (at its canvas's centre) and how much of its canvas is drawing, for the interference.
		double MastAwa[kMaxMasts] = { 0, 0, 0 }, MastShare[kMaxMasts] = { 0, 0, 0 };
		for (int M = 0; M < std::min(R.NumMasts, kMaxMasts); ++M)
		{
			double Z = 0.0, A = 0.0, Out = 0.0;
			for (int I = 0; I < N; ++I)
			{
				if (R.Sails[I].Mast != M) continue;
				Z += R.Sails[I].MidZ() * R.Sails[I].Area;
				A += R.Sails[I].Area;
				Out += State.SquareOut[I] * R.Sails[I].Area;
			}
			if (A <= 0.0) continue;
			MastAwa[M] = AngleFrom(Apparent(Vec3(R.MastX[M], 0.0, Z / A)));
			MastShare[M] = Out / A;
		}

		for (int I = 0; I < N; ++I)
		{
			const FSquareSailDef& S = R.Sails[I];
			FSailStripState& St = T.SquareStrips[I];
			const int M = std::min(std::max(S.Mast, 0), kMaxMasts - 1);
			const double Psi = State.YardAngle[I];
			const Vec3 Normal(std::cos(Psi), -std::sin(Psi), 0.0); // the sail's fore face (square: forward)
			const Vec3 Centre(S.PivotX + Normal.X * S.ForeOffset, Normal.Y * S.ForeOffset, S.MidZ());
			St.AngleFromCenterline = Psi;
			St.CenterOfEffort = Centre;
			St.Camber = R.Camber * State.SquareOut[I];
			St.TwistFromFoot = 0.0;
			St.Force = Vec3();
			St.LiftCoefficient = St.DragCoefficient = 0.0;
			St.Flow = ESailFlow::Luffing;
			St.StallAlpha = SquareStallAlpha(R);
			St.LuffAlpha = R.LuffDeg * kDegToRad;

			const double Reef = (Controls.SquareReef[I] > 0 && int(Controls.SquareReef[I]) <= int(S.ReefAreaFraction.size()))
				? S.ReefAreaFraction[Controls.SquareReef[I] - 1] : 1.0;
			const double Out = State.SquareOut[I];
			const double Clewed = Controls.SquareSet[I] == ESailSet::Clewed || (Controls.SquareSet[I] == ESailSet::Furled && Out > 0.0) ? 1.0 - Out : 0.0;
			const Vec3 CentreWorld = Origin + Q.Rotate(Centre);
			const double Dry = Controls.bSailsDown ? 0.0 : 1.0 - Clamp((WaterHeightAt(CentreWorld.X, CentreWorld.Y) - CentreWorld.Z) / 0.3 + 0.5, 0.0, 1.0);
			Vec3 Air = Apparent(Centre);
			double Speed = Vec3(Air.X, Air.Y, 0.0).Length();
			double Awa = AngleFrom(Air);
			// Running, the masts abaft this one blanket it; close-hauled, the masts before it head its wind.
			double WindScale = 1.0;
			int Ahead = 0;
			for (int J = 0; J < std::min(R.NumMasts, kMaxMasts); ++J)
			{
				if (J > M) WindScale *= 1.0 - R.BlanketShare * MastShare[J] * SmoothStep(140.0 * kDegToRad, 175.0 * kDegToRad, std::fabs(MastAwa[J]));
				if (J < M && MastShare[J] > 0.5) ++Ahead;
			}
			const double Head = R.DownwashDegPerMast * kDegToRad * Ahead * (1.0 - SmoothStep(90.0 * kDegToRad, 120.0 * kDegToRad, std::fabs(Awa)));
			Awa -= (Awa >= 0.0 ? 1.0 : -1.0) * std::min(Head, std::fabs(Awa));
			Speed *= WindScale;
			const Vec3 U(-std::cos(Awa) * Speed, -std::sin(Awa) * Speed, 0.0);
			St.ApparentSpeed = Speed;
			St.ApparentAngle = Awa;
			if (Speed < 1e-3 || Dry <= 0.0) continue;
			const Vec3 FlowDir = U / Speed;
			const double Q2 = 0.5 * kAirDensity * Speed * Speed * Dry;

			// A sail hanging in its gear is windage only.
			Vec3 F = FlowDir * (Q2 * R.ClewedCdAShare * S.Area * Clewed);
			if (Out > 0.0)
			{
				// Full, the cloth sets sharper than its yard (SetsPastYardDeg); aback it lies against the rigging on the yard.
				const double Past = S.SetsPastYardDeg * kDegToRad * Clamp(std::fabs(Psi) / std::max(S.BraceLimitDeg * kDegToRad, 1e-3), 0.0, 1.0);
				const double PsiSail = Psi + (Psi >= 0.0 ? Past : -Past);
				const Vec3 SailNormal(std::cos(PsiSail), -std::sin(PsiSail), 0.0);
				const bool bFull = FlowDir.Dot(SailNormal) > 0.0;
				const Vec3 FaceNormal = bFull ? SailNormal : Normal;
				// Between the two planes (the wind through the yard's after face, past the cloth's): it shakes.
				const bool bBetween = !bFull && FlowDir.Dot(Normal) > 0.0;
				const double Across = bBetween ? 0.0 : FlowDir.Dot(FaceNormal); // > 0: the wind on its after face, full
				const double Alpha = std::asin(Clamp(std::fabs(Across), 0.0, 1.0));
				double CL, CD;
				ESailFlow Flow;
				SquareSailCoefficients(R, Alpha, CL, CD, Flow);
				if (!bFull)
				{
					CL *= R.BackedLiftShare;
					CD *= R.BackedDragShare;
					Flow = Alpha > 3.0 * kDegToRad ? ESailFlow::Backed : ESailFlow::Luffing;
				}
				const Vec3 Belly = bFull ? FaceNormal : FaceNormal * -1.0; // the way the wind pushes the cloth
				Vec3 Lift = Belly - FlowDir * Belly.Dot(FlowDir);
				const double LiftLength = Lift.Length();
				Lift = LiftLength > 1e-6 ? Lift / LiftLength : Vec3();
				const double Area = S.Area * Reef * Out;
				F += (Lift * CL + FlowDir * CD) * (Q2 * Area);
				St.AlphaN = bFull ? Alpha : -Alpha;
				St.LiftCoefficient = CL;
				St.DragCoefficient = CD;
				St.Flow = Flow;
			}
			St.Force = F;
			ForceBody += F;
			TorqueBody += (Centre - CenterOfGravity).Cross(F);
			T.DriveForce += F.X;
			T.HeelingForce += F.Y;
		}
	}

	void FBoatModel::ComputeSails(double Dt, const FBoatControls& Controls, const FWindField& Wind, Vec3& ForceBody, Vec3& TorqueBody)
	{
		// Reefs: rebuild the main when the crew takes one in or shakes one out.
		const int WantReef = std::max(0, std::min(Controls.Reef, int(Config.ReefLuffFraction.size())));
		if (WantReef != State.Reef)
		{
			Config.BuildMain(WantReef);
			State.Reef = WantReef;
		}

		const FBoatConfig& C = Config;
		const Quat& Q = State.Orientation;
		FBoatTelemetry& T = Telemetry;
		const bool bSpin = Controls.bSpinnaker && C.HasSpinnaker();
		T.NumMainStrips = C.Main.NumStrips;
		T.NumJibStrips = C.Jib.NumStrips;
		T.NumSpinStrips = bSpin ? C.Spinnaker.NumStrips : 0;
		T.DriveForce = 0.0;
		T.HeelingForce = 0.0;
		const Vec3 Origin = OriginPosition();

		auto Apparent = [&](const Vec3& BodyPoint)
		{
			return Q.Unrotate(Wind.VelocityAt(BodyToWorld(BodyPoint), State.Time) - PointVelocityWorld(BodyPoint));
		};
		auto AngleFrom = [](const Vec3& AirBody) { return std::atan2(-AirBody.Y, -AirBody.X); };

		// Apparent wind angle seen by each sail (mean over its strips at the luff), to decide its side and natural angle.
		auto MeanAngle = [&](const FSailGeometry& Geo)
		{
			Vec3 Sum;
			for (int I = 0; I < Geo.NumStrips; ++I)
			{
				const FSailStripGeometry& S = Geo.Strips[I];
				Sum += Apparent(Vec3(S.LuffX - 0.3 * S.Chord, 0.0, 0.5 * (S.ZBottom + S.ZTop)));
			}
			return AngleFrom(Sum);
		};

		const double MainAWA = MeanAngle(C.Main);
		const double JibAWA = C.HasJib() ? MeanAngle(C.Jib) : MainAWA;
		const double SpinAWA = bSpin ? MeanAngle(C.Spinnaker) : MainAWA;
		const double StayAWA = C.HasStaysail() ? MeanAngle(C.Staysail) : MainAWA;
		auto UpdateSide = [](int& Side, double AWA)
		{
			const double A = std::fabs(AWA);
			if (A > 2.0 * kDegToRad && A < 178.0 * kDegToRad)
			{
				Side = AWA > 0.0 ? -1 : 1; // sail lies on the side away from the wind
			}
		};
		UpdateSide(State.MainSide, MainAWA);
		UpdateSide(State.JibSide, JibAWA);
		UpdateSide(State.SpinSide, SpinAWA);
		UpdateSide(State.StaysailSide, StayAWA);
		// Fore-and-aft sails handed (a ship's spanker brailed in, headsails or staysails hauled down) take a crew about 20 s.
		State.MainOut = MoveToward(State.MainOut, Controls.bMainDown ? 0.0 : 1.0, Dt / 20.0);
		State.JibOut = MoveToward(State.JibOut, Controls.bJibDown ? 0.0 : 1.0, Dt / 20.0);
		State.StaysailOut = MoveToward(State.StaysailOut, Controls.bStaysailDown ? 0.0 : 1.0, Dt / 20.0);
		// Backing the jib: hold it out on the windward side (heaving to, pushing the bow off when in irons).
		// The sheet holds it on the side it was backed on (the windward side at that moment), whatever the boat does next.
		const bool bBacked = Controls.bBackJib && C.HasJib();
		if (bBacked)
		{
			if (State.BackedJibSide == 0)
			{
				State.BackedJibSide = JibAWA > 0.0 ? 1 : -1; // wind from starboard: jib held to starboard (windward)
			}
			State.JibSide = State.BackedJibSide;
		}
		else
		{
			State.BackedJibSide = 0;
		}
		// Wing-on-wing: deep enough downwind, the jib can be held out on the side opposite the main.
		const bool bWing = !bBacked && !bSpin && Controls.bWingOnWing && std::fabs(JibAWA) > 150.0 * kDegToRad;
		if (bWing)
		{
			State.JibSide = -State.MainSide;
		}

		// Shape from the controls.
		const double MainSheet = Clamp(Controls.MainSheet, 0.0, 1.0);
		const double JibSheet = Clamp(Controls.JibSheet, 0.0, 1.0);
		const double SpinSheet = Clamp(Controls.SpinSheet, 0.0, 1.0);
		const double Vang = Clamp(Controls.Vang, 0.0, 1.0);
		const double Cunningham = Clamp(Controls.Cunningham, 0.0, 1.0);
		const double Outhaul = Clamp(Controls.Outhaul, 0.0, 1.0);
		const double Backstay = Clamp(Controls.Backstay, 0.0, 1.0);

		const double LeechTension = std::max(Vang, Clamp(1.0 - MainSheet / 0.3, 0.0, 1.0));
		const double MainTwist = (2.0 + 20.0 * (1.0 - LeechTension) + 4.0 * Backstay) * kDegToRad;
		const double JibTwist = (5.0 + 10.0 * JibSheet) * kDegToRad;
		const double SpinTwist = (8.0 + 10.0 * SpinSheet) * kDegToRad;

		enum class ESail { Main, Jib, Spin, Stay };
		auto Camber = [&](ESail Which, double H)
		{
			double Value;
			if (Which == ESail::Main)
			{
				Value = C.Main.BaseCamber + 0.01 - 0.02 * H - Outhaul * 0.05 * (1.0 - H) * (1.0 - H) - Cunningham * 0.015 - Backstay * 0.04 * H;
			}
			else if (Which == ESail::Jib || Which == ESail::Stay)
			{
				Value = (Which == ESail::Stay ? C.Staysail.BaseCamber : C.Jib.BaseCamber) - Backstay * 0.03 + 0.02 * JibSheet;
			}
			else
			{
				return Clamp(C.Spinnaker.BaseCamber + 0.03 * SpinSheet, 0.10, 0.28);
			}
			return Clamp(Value, 0.04, 0.18);
		};

		// The sheet limits how far the sail can go out; the wind pushes it out to that limit or until it
		// lines up with the flow and luffs. A free sail weathervanes until even its foot (the least twisted part)
		// luffs, so a fully eased sail flogs instead of quietly driving from its lower panels.
		auto NaturalAngle = [&](double AWA, double MeanTwist, double LuffAlpha)
		{
			return std::fabs(AWA) - MeanTwist - LuffAlpha + 2.0 * kDegToRad;
		};
		const double MainLuff = -(0.4 * Camber(ESail::Main, 0.5) + 0.035);
		const double JibLuff = -(0.4 * Camber(ESail::Jib, 0.5) + 0.035);
		const double SpinLuff = -(0.4 * Camber(ESail::Spin, 0.5) + 0.035);
		const double MaxEase = C.MainMaxEaseDeg * kDegToRad;
		const double TravelerAngle = Clamp(Controls.Traveler, -1.0, 1.0) * C.TravelerRangeDeg * kDegToRad;
		const double MainLimit = std::max(TravelerAngle + MainSheet * MaxEase, -4.0 * kDegToRad);
		const double JibMin = C.JibMinAngleDeg * kDegToRad, JibMax = C.JibMaxAngleDeg * kDegToRad;
		const double JibLimit = JibMin + JibSheet * (JibMax - JibMin);
		const double MainTarget = Clamp(std::min(MainLimit, NaturalAngle(MainAWA, 0.0, MainLuff)), -4.0 * kDegToRad, MaxEase);
		const double JibTarget = (bWing || bBacked) ? std::min(JibLimit, JibMax)
			: Clamp(std::min(JibLimit, NaturalAngle(JibAWA, 0.0, JibLuff)), 0.0, JibMax);
		const double SpinLimit = (12.0 + SpinSheet * 85.0) * kDegToRad;
		const double SpinTarget = Clamp(std::min(SpinLimit, NaturalAngle(SpinAWA, 0.0, SpinLuff)), 0.0, 97.0 * kDegToRad);
		const double StayMin = C.StaysailMinAngleDeg * kDegToRad, StayMax = C.StaysailMaxAngleDeg * kDegToRad;
		const double StayTarget = Clamp(std::min(StayMin + JibSheet * (StayMax - StayMin), NaturalAngle(StayAWA, 0.0, JibLuff)), 0.0, StayMax);
		State.StaysailAngle = MoveToward(State.StaysailAngle, State.StaysailSide * StayTarget, 200.0 * kDegToRad * Dt);

		State.BoomAngle = MoveToward(State.BoomAngle, State.MainSide * MainTarget, 150.0 * kDegToRad * Dt);
		State.JibAngle = MoveToward(State.JibAngle, State.JibSide * JibTarget, 200.0 * kDegToRad * Dt);
		State.SpinAngle = bSpin ? MoveToward(State.SpinAngle, State.SpinSide * SpinTarget, 200.0 * kDegToRad * Dt) : State.SpinSide * 20.0 * kDegToRad;

		// Blanketing: running, the jib sits in the main's wind shadow; the spinnaker, flying forward, much less so.
		// With the spinnaker up, the jib also sits in the spinnaker's shadow.
		const double JibBlanket = (bWing ? 1.0 : 1.0 - 0.35 * SmoothStep(140.0 * kDegToRad, 170.0 * kDegToRad, std::fabs(JibAWA))) * (bSpin ? 0.55 : 1.0);
		const double SpinBlanket = 1.0 - 0.15 * SmoothStep(150.0 * kDegToRad, 175.0 * kDegToRad, std::fabs(SpinAWA));

		// Foot angle is measured from the centerline toward the sail's side; slightly negative means the boom is
		// pulled a little to windward of the centerline (traveler up in light air).
		auto DoSail = [&](ESail Which, const FSailGeometry& Geo, int Side, double FootAngleSigned, double Twist, double StallDelta,
			double DownwashAlpha, double DownwashMaxZ, double LiftScale, double WindScale, FSailStripState* Out, double Set = 1.0)
		{
			const double Foot = FootAngleSigned * Side;
			double MeanCL = 0.0;
			for (int I = 0; I < Geo.NumStrips; ++I)
			{
				const FSailStripGeometry& G = Geo.Strips[I];
				FSailStripState& S = Out[I];
				const double H = G.HeightFraction;
				S.TwistFromFoot = Twist * std::pow(H, 1.2);
				S.Camber = Camber(Which, H);
				const double Angle = std::min(Foot + S.TwistFromFoot, 100.0 * kDegToRad);
				S.AngleFromCenterline = Side * Angle;
				const Vec3 Chord = SailChordDir(Angle, Side);
				S.CenterOfEffort = Vec3(G.LuffX, 0.0, 0.5 * (G.ZBottom + G.ZTop)) + Chord * (0.42 * G.Chord);

				// A strip in the water (capsized) carries no wind; the rig drag in the water is handled with the mast.
				const Vec3 CoEWorld = Origin + Q.Rotate(S.CenterOfEffort);
				// (Furled and covered, bSailsDown: no force, as a sail in the water has none. docs/dock-look/: tied up in her slip
				// with the sails stowed, the physics still flew them, heeling her 3 deg and rocking her in the gusts.)
				const double Dry = Controls.bSailsDown ? 0.0 : 1.0 - Clamp((WaterHeightAt(CoEWorld.X, CoEWorld.Y) - CoEWorld.Z) / 0.3 + 0.5, 0.0, 1.0);
				const Vec3 Air = Apparent(S.CenterOfEffort) * WindScale;
				const Vec3 U(Air.X, Air.Y, 0.0);
				const double Speed = U.Length();
				S.ApparentSpeed = Speed;
				S.ApparentAngle = AngleFrom(Air);
				if (Speed < 1e-3 || Dry <= 0.0)
				{
					S.Force = Vec3();
					S.LiftCoefficient = S.DragCoefficient = 0.0;
					S.Flow = ESailFlow::Luffing;
					continue;
				}
				const double Alpha = std::atan2(Chord.X * U.Y - Chord.Y * U.X, Chord.X * U.X + Chord.Y * U.Y);
				S.AlphaN = -Side * Alpha;
				if (S.CenterOfEffort.Z < DownwashMaxZ)
				{
					S.AlphaN -= DownwashAlpha;
				}
				double CL, CD;
				SailCoefficients(Geo, S.AlphaN, S.Camber, StallDelta, CL, CD, S.LuffAlpha, S.StallAlpha, S.Flow);
				CL *= LiftScale;
				S.LiftCoefficient = CL;
				S.DragCoefficient = CD;
				MeanCL += std::max(CL, 0.0) / Geo.NumStrips;

				const double Q2 = 0.5 * kAirDensity * Speed * Speed * G.Area * Dry * Set;
				const Vec3 FlowDir = U / Speed;
				const Vec3 LiftDir(-FlowDir.Y, FlowDir.X, 0.0);
				S.Force = LiftDir * (-Side * CL * Q2) + FlowDir * (CD * Q2);
				ForceBody += S.Force;
				TorqueBody += (S.CenterOfEffort - CenterOfGravity).Cross(S.Force);
				T.DriveForce += S.Force.X;
				T.HeelingForce += S.Force.Y;
			}
			return MeanCL;
		};

		double JibHeadZ = 0.0, Downwash = 0.0;
		if (C.HasJib())
		{
			JibHeadZ = C.Jib.Strips[C.Jib.NumStrips - 1].ZTop;
			const double JibUpwash = 1.0 + 0.08 * Clamp(MainMeanLift / 1.4, 0.0, 1.0);
			const double JibCL = DoSail(ESail::Jib, C.Jib, State.JibSide, State.JibAngle, JibTwist, 0.0, 0.0, 0.0, JibUpwash, JibBlanket, T.JibStrips, State.JibOut);
			Downwash = 0.05 * JibCL;
		}
		if (bSpin)
		{
			DoSail(ESail::Spin, C.Spinnaker, State.SpinSide, State.SpinAngle, SpinTwist, 0.0, 0.0, 0.0, 1.0, SpinBlanket, T.SpinStrips);
		}
		MainMeanLift = DoSail(ESail::Main, C.Main, State.MainSide, State.BoomAngle, MainTwist, Cunningham * 2.0 * kDegToRad, Downwash, JibHeadZ, 1.0, 1.0, T.MainStrips, State.MainOut);
		T.NumStaysailStrips = C.Staysail.NumStrips;
		if (C.HasStaysail())
		{
			DoSail(ESail::Stay, C.Staysail, State.StaysailSide, State.StaysailAngle, JibTwist, 0.0, 0.0, 0.0, 1.0, JibBlanket, T.StaysailStrips, State.StaysailOut);
		}
		if (C.HasSquareRig())
		{
			ComputeSquareSails(Dt, Controls, Apparent, ForceBody, TorqueBody);
		}

		// Windage of the mast, rigging, topsides and crew. docs/frigate-physics/: a square rig's windage is spread over its
		// masts by their sail area (each mast's spars and rigging scale with the canvas they carry), so a ship's centre of
		// windage sits near her centre of effort, forward of the main mast, not at the main mast alone: lying a-hull or
		// with way off in a tack she falls off the wind as a ship does, instead of weathercocking head to wind.
		const FHullShape& Hull = C.Hulls.front();
		std::pair<Vec3, double> Windage[kMaxMasts + 1];
		int NumWindage = 0;
		const int WindageMasts = C.HasSquareRig() ? std::min(C.Square.NumMasts, kMaxMasts) : 0;
		double RigArea = 0.0;
		for (int M = 0; M < WindageMasts; ++M) RigArea += C.Square.AreaOn(M);
		// The rig first, then the hull: the order the forces were always summed in (a fore-and-aft boat bit for bit).
		if (RigArea > 0.0)
		{
			for (int M = 0; M < WindageMasts; ++M)
				Windage[NumWindage++] = { Vec3(C.Square.MastX[M], 0.0, 0.432 * C.MastheadZ), C.RigWindageCdA * C.Square.AreaOn(M) / RigArea };
		}
		else
		{
			Windage[NumWindage++] = { Vec3(C.MastX, 0.0, 0.432 * C.MastheadZ), C.RigWindageCdA };
		}
		Windage[NumWindage++] = { Vec3(Hull.WaterlineMidX - 0.35, 0.0, Hull.SheerZ + 0.18), C.HullWindageCdA };
		for (int W = 0; W < NumWindage; ++W)
		{
			const Vec3& Point = Windage[W].first;
			const double CdA = Windage[W].second;
			const Vec3 Air = Apparent(Point);
			const Vec3 U(Air.X, Air.Y, 0.0);
			const Vec3 F = U * (0.5 * kAirDensity * CdA * U.Length());
			ForceBody += F;
			TorqueBody += (Point - CenterOfGravity).Cross(F);
		}
	}
}
