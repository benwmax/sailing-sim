#include "HullClip.h"
#include "SailingMath.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace
	{
		double SternOf(const FHullShape& H) { return H.HasStations() ? H.Stations.front().X : H.SternX; }
		double BowOf(const FHullShape& H) { return H.HasStations() ? H.Stations.back().X : H.BowX; }
		double WidestHalfBeam(const FHullShape& H)
		{
			if (!H.HasStations()) return H.MaxHalfBeam;
			double W = 0.0;
			for (const FHullShape::FStation& S : H.Stations) W = std::max(W, S.Y.empty() ? 0.0 : S.Y.back());
			return W;
		}
	}

	void FHullClipMap::Build(const std::vector<FHullShape>& Hulls, double InMainDepth)
	{
		Texels.clear();
		MainDepth = InMainDepth;
		if (Hulls.empty()) return;
		double MinX = 1e9, MaxX = -1e9, MinY = 1e9, MaxY = -1e9;
		for (const FHullShape& H : Hulls)
		{
			const double W = WidestHalfBeam(H);
			MinX = std::min(MinX, SternOf(H));
			MaxX = std::max(MaxX, BowOf(H));
			MinY = std::min(MinY, H.CenterY - W);
			MaxY = std::max(MaxY, H.CenterY + W);
		}
		// Two texels of open water round the hulls, so the clamped edge reads outside.
		const double PadX = 2.0 * (MaxX - MinX) / (Cols - 4), PadY = 2.0 * (MaxY - MinY) / (Rows - 4);
		X0 = MinX - PadX;
		Y0 = MinY - PadY;
		SizeX = MaxX - MinX + 2.0 * PadX;
		SizeY = MaxY - MinY + 2.0 * PadY;
		Texels.resize(size_t(Cols) * Rows);
		for (int R = 0; R < Rows; ++R)
		{
			const double Y = Y0 + (R + 0.5) * SizeY / Rows;
			for (int C = 0; C < Cols; ++C)
			{
				const double X = X0 + (C + 0.5) * SizeX / Cols;
				// The hull this point is most inside (or least outside): its skin is the one the water meets here.
				FTexel Best;
				double BestIn = -1e9;
				for (const FHullShape& H : Hulls)
				{
					const double LocalY = Y - H.CenterY;
					// Past the ends the side margin is the end section's (M_WaterV4's churn behind a transom reads it).
					const double Side = H.DeckHalfBeam(Clamp(X, SternOf(H), BowOf(H))) - std::fabs(LocalY);
					const double End = std::min(X - SternOf(H), BowOf(H) - X);
					const double In = std::min(Side, End);
					if (In <= BestIn) continue;
					BestIn = In;
					Best.Bottom = float(H.BottomZ(X, LocalY, MainDepth));
					Best.Sheer = float(H.SheerHeight(X));
					Best.Side = float(Side);
					Best.End = float(End);
				}
				Texels[size_t(R) * Cols + C] = Best;
			}
		}
		// How far inside her waterline's outline each texel is (docs/frigate-teeth/): the exact distance to the nearest
		// texel that is outside every hull or whose bottom is above the waterline (an overhang, the flare), by two passes
		// of the lower-envelope transform (Felzenszwalb and Huttenlocher 2012), the texels' width and height being different.
		const double Dx = SizeX / Cols, Dy = SizeY / Rows;
		const double Far = 1e12, Edge = 1e30;
		std::vector<double> Sq(Texels.size());
		for (size_t I = 0; I < Texels.size(); ++I) Sq[I] = std::min(Texels[I].Side, Texels[I].End) > 0.f && Texels[I].Bottom < 0.f ? Far : 0.0;
		std::vector<double> Line(size_t(std::max(Cols, Rows))), Z(size_t(std::max(Cols, Rows)) + 1);
		std::vector<int> V(size_t(std::max(Cols, Rows)));
		auto Transform = [&](int Count, double Step, size_t First, size_t Stride)
		{
			for (int I = 0; I < Count; ++I) Line[size_t(I)] = Sq[First + size_t(I) * Stride];
			int K = 0;
			V[0] = 0;
			Z[0] = -Edge;
			Z[1] = Edge;
			for (int Q = 1; Q < Count; ++Q)
			{
				// Where the parabola from Q meets the last one kept (in texels); the ones it overtakes go.
				auto Meet = [&](int P) { return ((Line[size_t(Q)] + Step * Step * Q * Q) - (Line[size_t(P)] + Step * Step * P * P)) / (2.0 * Step * Step * (Q - P)); };
				double At = Meet(V[size_t(K)]);
				while (K > 0 && At <= Z[size_t(K)])
				{
					--K;
					At = Meet(V[size_t(K)]);
				}
				if (At <= Z[size_t(K)]) { V[size_t(K)] = Q; continue; }   // K is 0 here: Q replaces the first
				++K;
				V[size_t(K)] = Q;
				Z[size_t(K)] = At;
				Z[size_t(K) + 1] = Edge;
			}
			K = 0;
			for (int Q = 0; Q < Count; ++Q)
			{
				while (Z[size_t(K) + 1] < Q) ++K;
				const int P = V[size_t(K)];
				Sq[First + size_t(Q) * Stride] = Step * Step * (Q - P) * (Q - P) + Line[size_t(P)];
			}
		};
		for (int R = 0; R < Rows; ++R) Transform(Cols, Dx, size_t(R) * Cols, 1);
		for (int C = 0; C < Cols; ++C) Transform(Rows, Dy, size_t(C), size_t(Cols));
		Inside.resize(Texels.size());
		for (size_t I = 0; I < Texels.size(); ++I) Inside[I] = float(std::sqrt(std::min(Sq[I], 1e6)));
	}

	bool FHullClipMap::FitsMesh(const std::vector<FHullShape>& Hulls)
	{
		for (const FHullShape& H : Hulls)
		{
			if (BowOf(H) - SternOf(H) >= FitMinLength) return true;
		}
		return false;
	}

	bool FHullClipMap::IsAboard(double X, double Y, double Z) const
	{
		if (Texels.empty()) return false;
		if (X < X0 - 1.0 || X > X0 + SizeX + 1.0 || Y < Y0 - 1.0 || Y > Y0 + SizeY + 1.0) return false;
		return Z < double(Sample(X, Y).Sheer) + 6.0;
	}

	void FHullClipMap::FitBlocks(const std::vector<FMeshRing>& Rings, double AxX, double AxY, double AyX, double AyY, bool bAboard, std::vector<float>& OutMargin, double GuardSquares) const
	{
		OutMargin.assign(size_t(BlockCols) * BlockRows, 0.f);
		if (Texels.empty() || Rings.empty()) return;
		const double Finest = Rings[0].Spacing;
		// The margin at each corner of the blocks: a block lies wholly in a ring's (square) hole only if its corners do.
		std::vector<float> Corner(size_t(BlockCols + 1) * (BlockRows + 1));
		for (int R = 0; R <= BlockRows; ++R)
		{
			const double Y = Y0 + SizeY * R / BlockRows;
			for (int C = 0; C <= BlockCols; ++C)
			{
				const double X = X0 + SizeX * C / BlockCols;
				const double Wx = X * AxX + Y * AyX, Wy = X * AxY + Y * AyY;
				double Margin = FitMargin(Finest, Finest, bAboard);
				for (size_t I = 1; I < Rings.size(); ++I)
				{
					const FMeshRing& Ring = Rings[I];
					const double Out = std::max(std::fabs(Wx - Ring.CenterX), std::fabs(Wy - Ring.CenterY));
					if (Out >= Ring.HoleHalf - (1.0 + GuardSquares) * Ring.Spacing) Margin = std::max(Margin, FitMargin(Ring.Spacing, Finest, bAboard));
				}
				Corner[size_t(R) * (BlockCols + 1) + C] = float(Margin);
			}
		}
		for (int R = 0; R < BlockRows; ++R)
		{
			for (int C = 0; C < BlockCols; ++C)
			{
				const size_t A = size_t(R) * (BlockCols + 1) + C, B = A + size_t(BlockCols) + 1;
				OutMargin[size_t(R) * BlockCols + C] = std::max(std::max(Corner[A], Corner[A + 1]), std::max(Corner[B], Corner[B + 1]));
			}
		}
	}

	bool FHullClipMap::HoldMargins(const std::vector<float>& Need, const std::vector<float>& Roomy, std::vector<float>& Held)
	{
		if (Need.size() != Roomy.size()) return false;
		if (Held.size() != Need.size())
		{
			Held = Roomy;
			return true;
		}
		bool bChanged = false;
		for (size_t I = 0; I < Need.size(); ++I)
		{
			if (Held[I] < Need[I] || Held[I] > Roomy[I])
			{
				Held[I] = Roomy[I];
				bChanged = true;
			}
		}
		return bChanged;
	}

	FHullClipMap FHullClipMap::Fitted(const std::vector<float>& BlockMargin) const
	{
		FHullClipMap Out = *this;
		if (Texels.empty() || Inside.size() != Texels.size() || BlockMargin.size() != size_t(BlockCols) * BlockRows) return Out;
		// (A texel's diagonal more: Inside is between texel centres, and a vertex reads the four texels round it.)
		const float Slack = float(std::sqrt(SizeX / Cols * SizeX / Cols + SizeY / Rows * SizeY / Rows));
		for (int R = 0; R < Rows; ++R)
		{
			for (int C = 0; C < Cols; ++C)
			{
				float Margin = BlockMargin[size_t(R / BlockTexels) * BlockCols + C / BlockTexels];
				if (Margin <= 0.f) continue;
				Margin += Slack;
				FTexel& T = Out.Texels[size_t(R) * Cols + C];
				// Under her waterline and near her skin: the sea keeps its level here (no drop). A texel whose bottom is
				// above the waterline is left alone: the waterline foam reads the gap under it.
				if (Inside[size_t(R) * Cols + C] > 0.f && Inside[size_t(R) * Cols + C] < Margin) T.Bottom = T.Sheer;
			}
		}
		return Out;
	}

	FHullClipMap::FTexel FHullClipMap::Sample(double X, double Y) const
	{
		if (Texels.empty()) return FTexel();
		const double U = Clamp((X - X0) / SizeX * Cols - 0.5, 0.0, double(Cols - 1));
		const double V = Clamp((Y - Y0) / SizeY * Rows - 0.5, 0.0, double(Rows - 1));
		const int C0 = std::min(int(U), Cols - 2), R0 = std::min(int(V), Rows - 2);
		const double TU = U - C0, TV = V - R0;
		auto At = [this](int R, int C) -> const FTexel& { return Texels[size_t(R) * Cols + C]; };
		auto Mix = [&](float FTexel::*F)
		{
			const double A = Lerp(double(At(R0, C0).*F), double(At(R0, C0 + 1).*F), TU);
			const double B = Lerp(double(At(R0 + 1, C0).*F), double(At(R0 + 1, C0 + 1).*F), TU);
			return float(Lerp(A, B, TV));
		};
		FTexel Out;
		Out.Bottom = Mix(&FTexel::Bottom);
		Out.Sheer = Mix(&FTexel::Sheer);
		Out.Side = Mix(&FTexel::Side);
		Out.End = Mix(&FTexel::End);
		return Out;
	}

	std::vector<float> FHullClipMap::Pixels() const
	{
		std::vector<float> Out;
		Out.reserve(Texels.size() * 4);
		for (const FTexel& T : Texels)
		{
			Out.push_back(T.Bottom);
			Out.push_back(T.Sheer);
			Out.push_back(T.Side);
			Out.push_back(T.End);
		}
		return Out;
	}

	double FHullClipMap::Drop(double X, double Y, double Z, double UpZ) const
	{
		if (Texels.empty()) return 0.0;
		const FTexel T = Sample(X, Y);
		const double Immersion = Z - T.Bottom;
		const double Fade = Z < T.Sheer ? 0.05 : 0.15;
		const double Edge = Clamp(std::min(T.Side, T.End) / Fade, 0.0, 1.0);
		return std::min(MaxDrop(), std::max(0.0, 1.1 * Immersion + 0.03 * Clamp(Immersion / 0.05, 0.0, 1.0)) / std::max(UpZ, 0.3)) * Edge;
	}
}
