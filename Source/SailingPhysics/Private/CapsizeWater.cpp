#include "CapsizeWater.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	double CapsizeSplashScale(EBoatType Type)
	{
		// docs/capsize-water/: sized from the reference clips (a dinghy's slap is knee to waist high; a beach cat's or a
		// foiler's crash much bigger; the big boats bury a long rail).
		switch (Type)
		{
		case EBoatType::Sunfish:
		case EBoatType::ILCA7: return 1.0;
		case EBoatType::Hobie16: return 1.3;
		case EBoatType::Moth: return 1.5;
		case EBoatType::J22:
		case EBoatType::Catalina22:
		case EBoatType::Catalina30: return 1.2;
		case EBoatType::Commonwealth: return 2.5;
		case EBoatType::Corsair880:
		case EBoatType::Lagoon42:
		case EBoatType::Maxi:
		case EBoatType::Bluebonnet: return 2.0;
		default: return 1.0;
		}
	}

	std::vector<FWaterContactPoint> FCapsizeWater::PointsFor(const FBoatConfig& C, double CanoeDepth)
	{
		std::vector<FWaterContactPoint> Out;
		auto Add = [&Out](const Vec3& Body, double Area, EWaterPart Part, double Hold, double Swing = 0.0, bool bJib = false)
		{
			FWaterContactPoint P;
			P.Body = Body;
			P.Area = Area;
			P.Part = Part;
			P.HoldSeconds = Hold;
			P.Swing = Swing;
			P.bJib = bJib;
			Out.push_back(P);
		};
		// Each hull: the sheer both sides at seven stations (the rail that buries first), the keel line at five (the
		// bottom that comes up streaming).
		for (const FHullShape& H : C.Hulls)
		{
			const double L = H.BowX - H.SternX;
			if (L <= 0.1) continue;
			constexpr int kSheer = 7, kKeel = 5;
			for (int I = 0; I < kSheer; ++I)
			{
				const double X = H.SternX + L * (0.06 + 0.88 * I / double(kSheer - 1));
				const double Half = H.DeckHalfBeam(X), Z = H.SheerHeight(X);
				for (const double S : { -1.0, 1.0 }) Add(Vec3(X, H.CenterY + S * Half, Z), 0.3 * L / kSheer, EWaterPart::Hull, 1.0);
			}
			for (int I = 0; I < kKeel; ++I)
			{
				const double X = H.SternX + L * (0.12 + 0.76 * I / double(kKeel - 1));
				Add(Vec3(X, H.CenterY, H.BottomZ(X, 0.0, CanoeDepth)), H.MaxHalfBeam * L / kKeel, EWaterPart::Hull, 1.5);
			}
		}
		// The mast, every half metre or so up to the rig's top (a lateen's yard stands above its short mast).
		const double RigTopZ = std::max(C.MastheadZ, C.Main.NumStrips > 0 ? C.Main.Strips[C.Main.NumStrips - 1].ZTop : C.MastheadZ);
		if (RigTopZ > C.BoomZ + 0.5)
		{
			const int Count = std::min(16, std::max(4, int(std::ceil((RigTopZ - C.BoomZ) / 0.5))));
			const double Step = (RigTopZ - C.BoomZ) / Count;
			for (int I = 1; I <= Count; ++I)
			{
				Add(Vec3(C.MastX, 0.0, C.BoomZ + I * Step), std::max(C.MastDiameter, 0.03) * Step, EWaterPart::Mast, 1.5);
			}
		}
		// The boom, and the sails: two points a strip (mid-chord and the leech), swung on their angle each frame.
		if (C.Main.NumStrips > 0)
		{
			const FSailStripGeometry& Foot = C.Main.Strips[0];
			const Vec3 Gooseneck(Foot.LuffX, 0.0, C.BoomZ);
			const double Spar = std::max(C.MastDiameter, 0.03) * Foot.Chord;
			Add(Gooseneck, 0.5 * Spar, EWaterPart::Boom, 2.0, 0.5 * Foot.Chord);
			Add(Gooseneck, 0.5 * Spar, EWaterPart::Boom, 2.0, Foot.Chord);
			for (int S = 0; S < C.Main.NumStrips; ++S)
			{
				const FSailStripGeometry& G = C.Main.Strips[S];
				const Vec3 Luff(G.LuffX, 0.0, 0.5 * (G.ZBottom + G.ZTop));
				Add(Luff, 0.5 * G.Area, EWaterPart::Sail, 5.0, 0.5 * G.Chord);
				Add(Luff, 0.5 * G.Area, EWaterPart::Sail, 5.0, G.Chord);
			}
		}
		for (int S = 0; S < C.Jib.NumStrips; ++S)
		{
			const FSailStripGeometry& G = C.Jib.Strips[S];
			const Vec3 Luff(G.LuffX, 0.0, 0.5 * (G.ZBottom + G.ZTop));
			Add(Luff, 0.5 * G.Area, EWaterPart::Sail, 4.0, 0.5 * G.Chord, true);
			Add(Luff, 0.5 * G.Area, EWaterPart::Sail, 4.0, G.Chord, true);
		}
		// Boards, keels and rudders: the tip (the centre of pressure sits about 40% down the span).
		for (const FFoilDef& F : C.Foils)
		{
			if (F.Role == EFoilRole::HullLateral) continue;
			const Vec3 Tip = F.Params.Center - Vec3(0.0, 0.0, 0.6 * F.Span());
			Add(Tip, 0.5 * F.Params.Area, EWaterPart::Board, 2.0);
		}
		return Out;
	}

	Vec3 FCapsizeWater::BodyPointAt(const FWaterContactPoint& P, double BoomAngle, double JibAngle)
	{
		if (P.Swing == 0.0) return P.Body;
		// Aft along the centreline, turned out to the sail's side (+ angle = starboard, as FBoatState's).
		const double A = P.bJib ? JibAngle : BoomAngle;
		return P.Body + Vec3(-std::cos(A), std::sin(A), 0.0) * P.Swing;
	}

	void FCapsizeWater::Configure(const FBoatConfig& Config, double CanoeDepth)
	{
		ContactPoints = PointsFor(Config, CanoeDepth);
		Reset();
	}

	void FCapsizeWater::Reset()
	{
		bHave = false;
		Linger = 0.0;
		FrameEvents.clear();
		const size_t N = ContactPoints.size();
		PrevWorld.assign(N, Vec3());
		Depth.assign(N, -1.0);
		PrevDepth.assign(N, -1.0);
		Carry.assign(N, 0.0);
		Dry.assign(N, 1e9); // long out of the water: a first entry counts
	}

	void FCapsizeWater::Update(double Dt, const Vec3& Origin, const Quat& Orientation, double BoomAngle, double JibAngle,
		const std::function<double(double, double)>& WaterHeight)
	{
		FrameEvents.clear();
		const size_t N = ContactPoints.size();
		if (N == 0 || Dt <= 0.0) return;
		if (PrevWorld.size() != N) Reset();
		// Running only in a capsize or knockdown and for a while after (righting, the drain).
		Linger = Orientation.Tilt() > Params.ActiveTiltDeg * kDegToRad ? Params.LingerSeconds : std::max(0.0, Linger - Dt);
		if (Linger <= 0.0)
		{
			bHave = false;
			std::fill(Carry.begin(), Carry.end(), 0.0);
			std::fill(Dry.begin(), Dry.end(), 1e9);
			return;
		}
		// A jump (a reset, a teleport, a long hitch) makes no splash: start afresh from here.
		bool bJump = false;
		std::vector<Vec3> World(N);
		for (size_t I = 0; I < N; ++I)
		{
			World[I] = Origin + Orientation.Rotate(BodyPointAt(ContactPoints[I], BoomAngle, JibAngle));
			Depth[I] = WaterHeight(World[I].X, World[I].Y) - World[I].Z;
			if (bHave && (World[I] - PrevWorld[I]).Length() > 30.0 * Dt + 0.5) bJump = true;
		}
		if (bHave && !bJump)
		{
			for (size_t I = 0; I < N; ++I)
			{
				const FWaterContactPoint& P = ContactPoints[I];
				const Vec3 V = (World[I] - PrevWorld[I]) / Dt;
				const double Rate = (Depth[I] - PrevDepth[I]) / Dt; // + going under
				auto Emit = [&](EWaterContact Kind, double Strength)
				{
					FWaterContactEvent E;
					E.Kind = Kind;
					E.Part = P.Part;
					E.At = World[I];
					E.Velocity = V;
					E.Strength = Strength;
					E.Area = P.Area;
					FrameEvents.push_back(E);
				};
				if (PrevDepth[I] <= 0.0 && Depth[I] > 0.0 && Rate > Params.EntrySpeed && Dry[I] >= Params.MinDrySeconds) Emit(EWaterContact::Entry, P.Area * Rate * Rate);
				if (Depth[I] > 0.0)
				{
					Carry[I] = std::min(1.0, Carry[I] + Dt / 0.5);
					const double Through = V.LengthXY();
					if (Through > Params.DragSpeed) Emit(EWaterContact::Drag, P.Area * Through);
				}
				else if (Carry[I] > 0.0)
				{
					Emit(EWaterContact::Drain, Carry[I]);
					Carry[I] = std::max(0.0, Carry[I] - Dt / std::max(P.HoldSeconds, 0.1));
				}
				if (std::fabs(Depth[I]) < Params.ChurnBand && std::fabs(Rate) > Params.ChurnSpeed) Emit(EWaterContact::Churn, std::fabs(Rate));
			}
		}
		// How long each point has been out of the water (a jump keeps the count: it was out or in where it was).
		for (size_t I = 0; I < N; ++I) Dry[I] = Depth[I] > 0.0 ? 0.0 : Dry[I] + Dt;
		PrevWorld = World;
		PrevDepth = Depth;
		bHave = true;
	}
}
