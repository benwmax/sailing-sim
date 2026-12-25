#include "BowCrash.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	FBowCrashKick BowCrashKickFor(const FBowCrashEvent& E, double Scale)
	{
		// docs/bow-crash/: a ring the size of the bow's footprint on the water, a push of a quarter of the closing speed (the
		// capsize work's cap), and white water by how hard it hit. A slap on her side marks the sea less than the forefoot.
		const double Hard = Clamp((E.Closing - 0.45) / 1.55, 0.0, 1.0);
		FBowCrashKick K;
		K.Radius = (0.35 + 0.25 * Hard) * Clamp(Scale, 0.5, 1.5);
		K.Down = std::min(0.25 * std::max(E.Closing, 0.0), kBowCrashMaxDown) * (E.Kind == EBowCrashKind::Entry ? 1.0 : 0.6);
		K.Foam = (0.5 + 0.5 * Hard) * (E.Kind == EBowCrashKind::Entry ? 1.0 : 0.7);
		return K;
	}

	int BowCrashDropCount(const FBowCrashEvent& E, double Dense, double BoatSpeed)
	{
		// The one-point slam threw about 30 drops a frame over a hard slam's tenth of a second (Dt x 1800 x (closing - 0.45)).
		// A J/22 burying her bow at 1.5 m/s now gives 16 contacts (8 stations, both sides), 5 to 13 drops each at 6 kn by the
		// beam she meets the sea with; a beach cat's fine bows (half-beams of 5 to 10 cm) 3 or 4 each on both hulls.
		const double Fast = Clamp(BoatSpeed / 3.0, 0.5, 1.5);
		const double Hard = std::min(std::max(E.Closing, 0.0) / 1.5, 1.7);
		const double Count = Dense * Fast * Hard * (2.0 + 24.0 * E.Strength) * (E.Kind == EBowCrashKind::Entry ? 1.0 : 0.5);
		return int(std::min(std::floor(Count + 0.5), 24.0 * std::max(Dense, 0.25)));
	}

	std::vector<FBowCrashStation> FBowCrash::StationsFor(const FBoatConfig& Config)
	{
		std::vector<FBowCrashStation> Out;
		for (int HI = 0; HI < int(Config.Hulls.size()); ++HI)
		{
			const FHullShape& H = Config.Hulls[HI];
			const double L = H.BowX - H.SternX;
			if (L <= 0.5) continue;
			// The forward stations: 0.92 to 0.45 of BowX from the stem's top (raked bows overhang it), as the curl's span;
			// a hull whose BowX is not well forward of the middle (none so far) takes the forward quarter of her length.
			const bool bFrac = H.BowX > 0.3 * L;
			const double XF0 = bFrac ? 0.92 * H.BowX : H.BowX - 0.04 * L;
			const double XF1 = bFrac ? 0.45 * H.BowX : H.BowX - 0.3 * L;
			constexpr int kFore = 8, kSide = 4;
			for (int I = 0; I < kFore; ++I)
			{
				FBowCrashStation S;
				S.Hull = HI;
				S.X = XF0 + (XF1 - XF0) * I / double(kFore - 1);
				S.bFore = true;
				S.Index = I;
				Out.push_back(S);
			}
			// Along her sides aft of them, to the quarter.
			const double XS0 = XF1 - 0.5 * (XF0 - XF1) / (kFore - 1) - 0.05 * L, XS1 = H.SternX + 0.15 * L;
			for (int I = 0; I < kSide && XS0 > XS1; ++I)
			{
				FBowCrashStation S;
				S.Hull = HI;
				S.X = XS0 + (XS1 - XS0) * I / double(kSide - 1);
				S.bFore = false;
				S.Index = I;
				Out.push_back(S);
			}
		}
		return Out;
	}

	bool FBowCrash::SkinAtSea(const FHullShape& Hull, double X, double Side, double CanoeDepth, const Vec3& Origin, const Quat& Q,
		const std::function<double(double, double)>& SeaHeight, Vec3& OutBody, double& OutHalfBeam)
	{
		const double Deck = std::max(Hull.DeckHalfBeam(X), 0.02);
		auto SeaZ = [&](double Y, bool& bOk)
		{
			const Vec3 Z0 = Origin + Q.Rotate(Vec3(X, Y, 0.0)), Z1 = Origin + Q.Rotate(Vec3(X, Y, 1.0));
			const double Sea0 = SeaHeight(Z0.X, Z0.Y);
			const double Dz = Z1.Z - Z0.Z;
			bOk = std::fabs(Dz) > 0.05; // on her side or over: no sides to meet
			return bOk ? Clamp((Sea0 - Z0.Z) / Dz, -1.5, 1.5) : 0.0;
		};
		bool bOk = false;
		double YHull = Hull.CenterY + Side * Deck;
		double Zb = SeaZ(YHull, bOk);
		if (!bOk || Zb >= Hull.SheerHeight(X)) return false;
		if (Hull.BottomZ(X, 0.0, CanoeDepth) >= Zb) return false;
		double Lo = 0.0, Hi = Deck;
		for (int K = 0; K < 14; ++K)
		{
			const double Mid = 0.5 * (Lo + Hi);
			(Hull.BottomZ(X, Mid, CanoeDepth) < Zb ? Lo : Hi) = Mid;
		}
		OutHalfBeam = std::max(Hi, 0.02);
		YHull = Hull.CenterY + Side * OutHalfBeam;
		Zb = SeaZ(YHull, bOk);
		OutBody = Vec3(X, YHull, Zb);
		return true;
	}

	void FBowCrash::Configure(const FBoatConfig& Config, double CanoeDepth)
	{
		Hulls = Config.Hulls;
		Type = Config.Type;
		Depth = CanoeDepth;
		StationList = StationsFor(Config);
		Pulse.assign(Hulls.size(), 0.0);
		InWater.assign(Hulls.size(), 0);
		Reset();
	}

	void FBowCrash::Reset()
	{
		bHave = false;
		FrameEvents.clear();
		BowClosing = 0.0;
		const size_t N = StationList.size();
		PrevCentreZ.assign(N, 0.0);
		SinceDry.assign(N, 1e9);
		DrySpell.assign(N, 0.0);
		Armed.assign(N, 0);
		PrevAnchor.assign(2 * N, Vec3());
		Rest.assign(2 * N, 0.0);
		std::fill(Pulse.begin(), Pulse.end(), 0.0);
		std::fill(InWater.begin(), InWater.end(), 0);
	}

	double FBowCrash::MaxSlamPulse() const
	{
		double M = 0.0;
		for (const double P : Pulse) M = std::max(M, P);
		return M;
	}

	void FBowCrash::Update(double Dt, const Vec3& Origin, const Quat& Q, const std::function<void(double, double, double&, double&)>& Sea)
	{
		FrameEvents.clear();
		BowClosing = 0.0;
		const size_t N = StationList.size();
		if (N == 0 || Dt <= 0.0) return;
		if (PrevCentreZ.size() != N) Reset();
		// Capsizing (capsize water's contacts take over) or a jump (a reset, a teleport, a long hitch): start afresh.
		if (Q.Tilt() > Params.ActiveTiltDeg * kDegToRad)
		{
			Reset();
			return;
		}
		if (bHave && (Origin - PrevOrigin).Length() > 30.0 * Dt + 0.5) bHave = false;
		const double Decay = std::exp(-Dt / std::max(Params.PulseSeconds, 1e-3));
		for (double& P : Pulse) P *= Decay;
		std::fill(InWater.begin(), InWater.end(), 0);
		const double Speed = bHave ? (Origin - PrevOrigin).LengthXY() / Dt : 0.0;
		const Vec3 Fwd3 = Q.Rotate(Vec3(1.0, 0.0, 0.0));
		const Vec3 Fwd = Vec3(Fwd3.X, Fwd3.Y, 0.0).Normalized();
		const auto Height = [&Sea](double X, double Y) { double H = 0.0, Vz = 0.0; Sea(X, Y, H, Vz); return H; };
		double Closest = -1e9;

		for (size_t I = 0; I < N; ++I)
		{
			const FBowCrashStation& St = StationList[I];
			const FHullShape& H = Hulls[St.Hull];
			const double Deck = std::max(H.DeckHalfBeam(St.X), 0.02);
			// The centreline bottom (forward stations): dry or under, and how fast the sea closes on it.
			bool bEntry = false;
			double EntryClosing = 0.0;
			double EntryDry = 0.0;
			if (St.bFore)
			{
				const Vec3 W = Origin + Q.Rotate(Vec3(St.X, H.CenterY, H.BottomZ(St.X, 0.0, Depth)));
				double SeaH = 0.0, SeaVz = 0.0;
				Sea(W.X, W.Y, SeaH, SeaVz);
				const double Under = SeaH - W.Z;
				if (Under > 0.0) InWater[St.Hull] = 1;
				const double Closing = bHave ? SeaVz - (W.Z - PrevCentreZ[I]) / Dt : 0.0;
				if (bHave && Under > -0.15) Closest = std::max(Closest, Closing);
				if (bHave)
				{
					if (Under <= 0.0) Armed[I] = 1;
					else if (Armed[I] && SinceDry[I] <= Params.MinDrySeconds && Closing > Params.EntrySpeed)
					{
						bEntry = true;
						EntryClosing = Closing;
						EntryDry = DrySpell[I];
						Armed[I] = 0;
					}
					else if (SinceDry[I] > Params.MinDrySeconds) Armed[I] = 0;
				}
				SinceDry[I] = Under <= 0.0 ? 0.0 : SinceDry[I] + Dt;
				DrySpell[I] = Under <= 0.0 ? (bHave ? DrySpell[I] + Dt : 0.0) : 0.0;
				PrevCentreZ[I] = W.Z;
			}
			for (int K = 0; K < 2; ++K)
			{
				const double Side = K == 0 ? -1.0 : 1.0;
				const size_t J = 2 * I + K;
				const Vec3 A = Origin + Q.Rotate(Vec3(St.X, H.CenterY + Side * 0.5 * Deck, 0.0));
				const Vec3 AV = bHave ? (A - PrevAnchor[J]) / Dt : Vec3();
				PrevAnchor[J] = A;
				Rest[J] = std::max(0.0, Rest[J] - Dt);
				if (!bHave) continue;
				double Closing = 0.0;
				EBowCrashKind Kind = EBowCrashKind::Entry;
				if (bEntry)
				{
					Closing = EntryClosing;
				}
				else
				{
					// A slap: the sea at this side climbing her faster than SlapSpeed (one sample here; the skin only if it does).
					if (Rest[J] > 0.0 || Speed < Params.SlapBoatSpeed) continue;
					double SeaH = 0.0, SeaVz = 0.0;
					Sea(A.X, A.Y, SeaH, SeaVz);
					Closing = SeaVz - AV.Z;
					// (Forward stations: a plunge into a crest throws the wings; further aft it is a slap on her side.)
					if (St.bFore && Closing > Params.PlungeSpeed) Kind = EBowCrashKind::Entry;
					else if (Closing > Params.SlapSpeed) Kind = EBowCrashKind::Slap;
					else continue;
				}
				Vec3 Body;
				double Half = 0.0;
				if (!SkinAtSea(H, St.X, Side, Depth, Origin, Q, Height, Body, Half))
				{
					if (!bEntry) continue;
					// The forefoot meeting the sea: at its keel line.
					Body = Vec3(St.X, H.CenterY, H.BottomZ(St.X, 0.0, Depth));
					Half = 0.0;
				}
				FBowCrashEvent E;
				E.Kind = Kind;
				E.Hull = St.Hull;
				E.Station = int(I);
				E.bFore = St.bFore;
				E.Index = St.Index;
				E.Side = Side;
				E.At = Origin + Q.Rotate(Body);
				const Vec3 Out3 = Q.Rotate(Vec3(0.0, Side, 0.0));
				E.Outward = Vec3(Out3.X, Out3.Y, 0.0).Normalized();
				E.Forward = Fwd;
				E.Velocity = AV;
				E.Closing = Closing;
				// The water it has to push aside: an entering forefoot meets the flare above it, so at least half the deck's beam.
				E.HalfBeam = Kind == EBowCrashKind::Entry ? std::max(Half, 0.5 * Deck) : Half;
				E.Strength = Closing * E.HalfBeam;
				E.Body = Body;
				E.DrySeconds = bEntry ? EntryDry : 0.0;
				FrameEvents.push_back(E);
				Rest[J] = Params.RestSeconds;
			}
		}
		for (const FBowCrashEvent& E : FrameEvents)
		{
			const double Target = Clamp((E.Closing - Params.EntrySpeed) / std::max(Params.PulseSpeed - Params.EntrySpeed, 0.05), 0.0, 1.0);
			Pulse[E.Hull] = std::max(Pulse[E.Hull], Target);
		}
		BowClosing = Closest > -1e8 ? Closest : 0.0;
		PrevOrigin = Origin;
		bHave = true;
	}
}
