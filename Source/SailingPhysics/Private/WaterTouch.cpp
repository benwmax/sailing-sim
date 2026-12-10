#include "WaterTouch.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace
	{
		constexpr double kTouchPi = 3.14159265358979323846;

		double Clamped(double V, double Lo, double Hi) { return std::min(std::max(V, Lo), Hi); }

		/** Per kind at a 1 m splasher (a gull's span, a big mullet's length): push (m/s), radius (m), foam, calm. */
		struct FKickBase { double Down, Radius, Foam, Calm; };
		FKickBase KickBase(ESplashKind K)
		{
			switch (K)
			{
			// A bird folding into a dive: a column and crown, a ring, white bubbles for a second or two (the doc's table).
			case ESplashKind::Plunge:  return { 0.09, 0.30, 0.55, 0.0 };
			// A gull or a duck settling: a skid along its path and a little foam, a weak ring.
			case ESplashKind::Landing: return { 0.03, 0.35, 0.25, 0.0 };
			// A fish landing flat on its side or belly: the loudest slap.
			case ESplashKind::Flop:    return { 0.08, 0.30, 0.40, 0.0 };
			// Back in head first: a small hole and drops.
			case ESplashKind::Entry:   return { 0.04, 0.18, 0.20, 0.0 };
			// Leaving the water: a thin crown.
			case ESplashKind::Exit:    return { 0.025, 0.15, 0.10, 0.0 };
			// A back rolling or a fin going down: water welling up (a push up, not down) and a smooth patch, no white.
			case ESplashKind::Swirl:   return { -0.03, 0.45, 0.0, 0.45 };
			default:                   return { 0.0, 0.1, 0.0, 0.0 };   // Flicker: bait's drops, under the grid's cell
			}
		}
	}

	FTouchKick TouchKickFor(const FWaterSplash& S)
	{
		FTouchKick K;
		const FKickBase B = KickBase(S.Kind);
		if (B.Down == 0.0 && B.Foam == 0.0 && B.Calm == 0.0) return K;
		// Bigger animals push more water: the push by size^0.75 (a pelican's 2.2 m span about 1.8 x a gull's), the patch by
		// size^0.5 (a tern's hole is smaller than a gull's, not a third of it).
		const double Size = Clamped(double(S.SizeM), 0.1, 2.5);
		const double Strength = Clamped(double(S.Strength), 0.0, 1.0);
		K.bKick = true;
		K.Down = Clamped(B.Down * std::pow(Size, 0.75) * (0.4 + 0.6 * Strength), -kTouchMaxDown, kTouchMaxDown);
		K.Radius = Clamped(B.Radius * std::sqrt(Size), 0.1, 0.8);
		K.Foam = Clamped(B.Foam * (0.5 + 0.5 * Strength) * std::sqrt(Size), 0.0, 0.8);
		K.Calm = Clamped(B.Calm * std::sqrt(Size), 0.0, 0.6);
		return K;
	}

	FTouchSpray TouchSprayFor(const FWaterSplash& S, double Dense)
	{
		FTouchSpray Out;
		const double Size = Clamped(double(S.SizeM), 0.05, 2.5);
		const double Strength = Clamped(double(S.Strength), 0.0, 1.0);
		const double D = Clamped(Dense, 0.25, 3.0);
		// Throw speeds by sqrt(size): a drop thrown by a 0.3 m mullet flies about half as fast as a pelican's.
		const float V = float(std::sqrt(Size) * (0.5 + 0.5 * Strength));
		const float Sz = float(std::sqrt(Size));
		auto Count = [&](double Base, double PerM) { return int(std::min(24.0, std::floor(D * (Base + PerM * Size) * (0.4 + 0.6 * Strength) + 0.5))); };
		auto Add = [&](int Kind, int N, float OutMin, float OutMax, float UpMin, float UpMax, float SizeMin, float SizeMax, float LifeMin, float LifeMax, float Cone, float Carry)
		{
			if (N <= 0 || Out.NumParts >= 3) return;
			FTouchSprayPart& P = Out.Parts[Out.NumParts++];
			P.Kind = Kind; P.Count = N;
			P.OutMin = OutMin; P.OutMax = OutMax; P.UpMin = UpMin; P.UpMax = UpMax;
			P.SizeMin = SizeMin; P.SizeMax = SizeMax; P.LifeMin = LifeMin; P.LifeMax = LifeMax;
			P.Cone = Cone; P.Carry = Carry;
		};
		const float AllRound = float(kTouchPi);
		switch (S.Kind)
		{
		case ESplashKind::Plunge:
			// The column: drops straight up, a crown of small sheets round the hole, and a little mist off a big bird.
			Add(0, Count(4.0, 6.0), 0.1f * V, 0.6f * V, 1.6f * V, 3.4f * V, 0.03f * Sz, 0.07f * Sz, 0.5f, 0.9f, AllRound, 0.f);
			Add(1, Count(3.0, 3.0), 0.5f * V, 1.2f * V, 0.8f * V, 1.8f * V, 0.10f * Sz, 0.22f * Sz, 0.35f, 0.55f, AllRound, 0.f);
			if (Size > 1.2) Add(2, std::max(1, Count(0.0, 1.0)), 0.1f, 0.3f, 0.2f, 0.5f, 0.4f * Sz, 0.8f * Sz, 0.8f, 1.4f, AllRound, 0.f);
			break;
		case ESplashKind::Landing:
			// The skid: low sheets ahead along its path, at half its speed, and a few drops.
			Add(1, Count(2.0, 2.0), 0.3f * V, 0.8f * V, 0.3f * V, 0.8f * V, 0.08f * Sz, 0.18f * Sz, 0.3f, 0.5f, 0.6f, 0.5f);
			Add(0, Count(2.0, 3.0), 0.2f * V, 0.7f * V, 0.5f * V, 1.2f * V, 0.02f * Sz, 0.05f * Sz, 0.4f, 0.7f, 0.9f, 0.4f);
			break;
		case ESplashKind::Flop:
			// The slap: a wide sheet out to both sides and drops.
			Add(1, Count(3.0, 6.0), 0.7f * V, 1.6f * V, 0.9f * V, 2.0f * V, 0.10f * Sz, 0.25f * Sz, 0.35f, 0.6f, AllRound, 0.f);
			Add(0, Count(3.0, 6.0), 0.4f * V, 1.2f * V, 1.2f * V, 2.6f * V, 0.02f * Sz, 0.05f * Sz, 0.45f, 0.8f, AllRound, 0.f);
			break;
		case ESplashKind::Entry:
			Add(1, Count(1.0, 1.0), 0.2f * V, 0.6f * V, 0.6f * V, 1.4f * V, 0.06f * Sz, 0.12f * Sz, 0.3f, 0.45f, AllRound, 0.f);
			Add(0, Count(2.0, 3.0), 0.2f * V, 0.8f * V, 0.9f * V, 1.9f * V, 0.02f * Sz, 0.04f * Sz, 0.4f, 0.7f, AllRound, 0.f);
			break;
		case ESplashKind::Exit:
			// A thin crown thrown on along its leap.
			Add(0, Count(2.0, 4.0), 0.2f * V, 0.5f * V, 1.0f * V, 2.2f * V, 0.015f * Sz, 0.035f * Sz, 0.4f, 0.7f, 0.8f, 0.4f);
			break;
		case ESplashKind::Flicker:
			Add(0, Count(1.0, 4.0), 0.2f, 0.6f, 0.4f, 0.9f, 0.01f, 0.025f, 0.25f, 0.45f, AllRound, 0.f);
			break;
		default:
			break;   // Swirl: no drops, only the boil
		}
		return Out;
	}

	void FTouchRingTable::Build(const std::vector<FWaterRing>& Rings, double CamNorth, double CamEast)
	{
		Data.assign(size_t(Cells) * size_t(Rows) * 4u, 0.f);
		NumPacked = NumSkipped = NumCrowded = 0;
		const double Half = 0.5 * Cells * CellM;
		CornerN = std::floor((CamNorth - Half) / CellM) * CellM;
		CornerE = std::floor((CamEast - Half) / CellM) * CellM;
		std::vector<unsigned char> Used(size_t(Cells) * size_t(Cells), 0);
		for (const FWaterRing& R : Rings)
		{
			if (NumPacked >= MaxRings) { ++NumSkipped; continue; }
			const double LN = R.North - CornerN, LE = R.East - CornerE;
			const double Reach = double(R.RadiusM) + ReachWidths * double(std::max(R.WidthM, 0.005f));
			const int R0 = int(std::floor((LN - Reach) / CellM)), R1 = int(std::floor((LN + Reach) / CellM));
			const int C0 = int(std::floor((LE - Reach) / CellM)), C1 = int(std::floor((LE + Reach) / CellM));
			if (R1 < 0 || C1 < 0 || R0 >= Cells || C0 >= Cells || R.Alpha <= 0.f) { ++NumSkipped; continue; }
			const int Index = NumPacked++;
			const size_t A = (size_t(Cells + Index / RingsPerRow) * size_t(Cells) + size_t(2 * (Index % RingsPerRow))) * 4u;
			Data[A + 0] = float(LN);
			Data[A + 1] = float(LE);
			Data[A + 2] = R.RadiusM;
			Data[A + 3] = std::max(R.WidthM, 0.005f);
			Data[A + 4] = std::min(std::max(R.Alpha, 0.f), 1.f);
			for (int Row = std::max(R0, 0); Row <= std::min(R1, Cells - 1); ++Row)
			{
				for (int Col = std::max(C0, 0); Col <= std::min(C1, Cells - 1); ++Col)
				{
					// The cell's nearest point to the centre must be inside the train's outer edge (the corners of a big
					// ring's box are outside it).
					const double NN = std::min(std::max(LN, Row * CellM), (Row + 1) * CellM) - LN;
					const double NE = std::min(std::max(LE, Col * CellM), (Col + 1) * CellM) - LE;
					if (NN * NN + NE * NE > Reach * Reach) continue;
					const size_t Cell = size_t(Row) * size_t(Cells) + size_t(Col);
					if (Used[Cell] >= PerCell) { ++NumCrowded; continue; }
					Data[Cell * 4u + Used[Cell]] = float(Index + 1);
					++Used[Cell];
				}
			}
		}
	}

	std::vector<int> FTouchRingTable::RingsAt(double North, double East) const
	{
		std::vector<int> Out;
		if (Data.empty()) return Out;
		const int Row = int(std::floor((North - CornerN) / CellM)), Col = int(std::floor((East - CornerE) / CellM));
		if (Row < 0 || Col < 0 || Row >= Cells || Col >= Cells) return Out;
		const size_t Cell = size_t(Row) * size_t(Cells) + size_t(Col);
		for (int K = 0; K < PerCell; ++K)
		{
			const float V = Data[Cell * 4u + size_t(K)];
			if (V > 0.5f) Out.push_back(int(V + 0.5f) - 1);
		}
		return Out;
	}

	void FTouchRingTable::RingOf(int Index, double& North, double& East, double& Radius, double& Width, double& Strength) const
	{
		North = East = Radius = Width = Strength = 0.0;
		if (Index < 0 || Index >= NumPacked) return;
		const size_t A = (size_t(Cells + Index / RingsPerRow) * size_t(Cells) + size_t(2 * (Index % RingsPerRow))) * 4u;
		North = CornerN + Data[A + 0];
		East = CornerE + Data[A + 1];
		Radius = Data[A + 2];
		Width = Data[A + 3];
		Strength = Data[A + 4];
	}

	double TouchRingProfile(double X)
	{
		// A wave packet: a cosine carrier one crest width to a half wave, under an envelope centred just inside the leading
		// crest, so the crest at x = 0 leads and two weaker ripples follow inside it (x < 0).
		if (X < -FTouchRingTable::ReachWidths || X > FTouchRingTable::ReachWidths) return 0.0;
		const double U = (X + 0.8) / 1.4;
		return std::cos(kTouchPi * X) * std::exp(-U * U);
	}

	double TouchRingProfileSlope(double X)
	{
		if (X < -FTouchRingTable::ReachWidths || X > FTouchRingTable::ReachWidths) return 0.0;
		const double U = (X + 0.8) / 1.4;
		const double E = std::exp(-U * U);
		return E * (-kTouchPi * std::sin(kTouchPi * X) - (2.0 * U / 1.4) * std::cos(kTouchPi * X));
	}

	double TouchRingSlope(double R, double Radius, double Width, double Strength)
	{
		const double W = std::max(Width, 0.005);
		return Clamped(Strength, 0.0, 1.0) * kTouchRingSlope * TouchRingProfileSlope((R - Radius) / W);
	}
}
