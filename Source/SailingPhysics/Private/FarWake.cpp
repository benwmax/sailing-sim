#include "FarWake.h"

#include <cmath>
#include <algorithm>
#include <cstdlib>

namespace Sailing
{
	namespace
	{
		/** The widest a lane gets, as a share of her beam (a half-width of 0.75 beams: 1.5 beams across). */
		constexpr double kWidestHalf = 0.75;
	}

	FFarWakeMap::FFarWakeMap()
	{
		Cells.resize(size_t(Res) * Res);
	}

	void FFarWakeMap::Clear()
	{
		std::fill(Cells.begin(), Cells.end(), FFarWakeCell());
		bAllDirty = true;
		DirtyRows.clear();
		DirtyCols.clear();
		DirtyRects.clear();
	}

	void FFarWakeMap::ClearRow(long long Kx)
	{
		FFarWakeCell* Row = &Cells[size_t(Wrap(Kx)) * Res];
		std::fill(Row, Row + Res, FFarWakeCell());
		DirtyRows.push_back(Kx);
	}

	void FFarWakeMap::ClearCol(long long Ky)
	{
		const int C = Wrap(Ky);
		for (int R = 0; R < Res; ++R) Cells[size_t(R) * Res + C] = FFarWakeCell();
		DirtyCols.push_back(Ky);
	}

	void FFarWakeMap::Recentre(double X, double Y)
	{
		const long long NewX0 = (long long)std::floor(X / CellM) - Res / 2;
		const long long NewY0 = (long long)std::floor(Y / CellM) - Res / 2;
		if (!bPlaced || std::llabs(NewX0 - Kx0) >= Res || std::llabs(NewY0 - Ky0) >= Res)
		{
			Kx0 = NewX0;
			Ky0 = NewY0;
			bPlaced = true;
			Clear();
			return;
		}
		// The rows (columns) entering the window take the texture rows the leaving ones held: empty them.
		if (NewX0 > Kx0) for (long long K = Kx0 + Res; K < NewX0 + Res; ++K) ClearRow(K);
		else for (long long K = NewX0; K < Kx0; ++K) ClearRow(K);
		Kx0 = NewX0;
		if (NewY0 > Ky0) for (long long K = Ky0 + Res; K < NewY0 + Res; ++K) ClearCol(K);
		else for (long long K = NewY0; K < Ky0; ++K) ClearCol(K);
		Ky0 = NewY0;
	}

	void FFarWakeMap::Stamp(const FFarWakeSource& S, double T)
	{
		if (S.Beam <= 0.0) return;
		auto Found = Last.find(S.Id);
		if (Found == Last.end())
		{
			FLast L;
			L.X = S.SternX; L.Y = S.SternY; L.T = T; L.bSeen = true;
			Last.emplace(S.Id, L);
			return;
		}
		FLast& L = Found->second;
		L.bSeen = true;
		const double Dx = S.SternX - L.X, Dy = S.SternY - L.Y;
		const double Moved = std::sqrt(Dx * Dx + Dy * Dy);
		// A jump (a reset, a teleport, a long pause): start a new track rather than draw a lane across it.
		if (Moved > 60.0 || T - L.T > 5.0 || T < L.T)
		{
			L.X = S.SternX; L.Y = S.SternY; L.T = T; L.Segments = 0;
			return;
		}
		// Half a cell or a second, whichever first (a stopped boat lays nothing new).
		if (Moved < 0.5 * CellM && !(T - L.T >= 1.0 && Moved > 0.2)) return;
		Segment(L.X, L.Y, L.T, S.SternX, S.SternY, T, S);
		L.X = S.SternX; L.Y = S.SternY; L.T = T; ++L.Segments;
	}

	void FFarWakeMap::EndFrame()
	{
		for (auto It = Last.begin(); It != Last.end();)
		{
			if (!It->second.bSeen) It = Last.erase(It);
			else { It->second.bSeen = false; ++It; }
		}
	}

	void FFarWakeMap::Segment(double X0, double Y0, double T0, double X1, double Y1, double T1, const FFarWakeSource& S)
	{
		const double Dx = X1 - X0, Dy = Y1 - Y0;
		const double Len = std::sqrt(Dx * Dx + Dy * Dy);
		if (Len < 1e-6) return;
		const double Fx = Dx / Len, Fy = Dy / Len;          // along her track
		const double Sx = -Fy, Sy = Fx;                      // to starboard (x north, y east)
		const double Core = kWidestHalf * S.Beam;
		const double R = Core + MarginM;
		const bool bCap = Last.at(S.Id).Segments > 0;        // round the joint with the last segment (not behind a new track's start)
		const float Pack = float(std::floor(Clamp(S.White, 0.0, 1.0) * 255.0) + std::min(Clamp(S.Slick, 0.0, 1.0), 0.999));
		const long long Ax = (long long)std::floor((std::min(X0, X1) - R) / CellM), Bx = (long long)std::floor((std::max(X0, X1) + R) / CellM);
		const long long Ay = (long long)std::floor((std::min(Y0, Y1) - R) / CellM), By = (long long)std::floor((std::max(Y0, Y1) + R) / CellM);
		const long long X0c = std::max(Ax, Kx0), X1c = std::min(Bx, Kx0 + Res - 1);
		const long long Y0c = std::max(Ay, Ky0), Y1c = std::min(By, Ky0 + Res - 1);
		if (X0c > X1c || Y0c > Y1c) return;
		bool bAny = false;
		for (long long Kx = X0c; Kx <= X1c; ++Kx)
		{
			const double Cx = (Kx + 0.5) * CellM - X0;
			for (long long Ky = Y0c; Ky <= Y1c; ++Ky)
			{
				const double Cy = (Ky + 0.5) * CellM - Y0;
				const double Along = Cx * Fx + Cy * Fy;
				const double U = Cx * Sx + Cy * Sy;
				double Dist = std::fabs(U);
				if (Along > Len) continue;                        // the next segment's (or, at her stern, nothing yet)
				if (Along < 0.0)
				{
					if (!bCap) continue;
					Dist = std::sqrt(Cx * Cx + Cy * Cy);
				}
				if (Dist > R) continue;
				FFarWakeCell& C = At(Kx, Ky);
				const bool bNewCore = std::fabs(U) <= Core;
				const bool bOldCore = C.Beam > 0.f && std::fabs(C.U) <= kWidestHalf * C.Beam;
				if (C.Beam > 0.f && bOldCore && !bNewCore) continue;   // her margin never covers another lane
				const double Share = Clamp(Along / Len, 0.0, 1.0);
				C.T = float(T0 + (T1 - T0) * Share);
				C.U = float(U);
				C.Beam = float(S.Beam);
				C.Pack = Pack;
				bAny = true;
			}
		}
		if (bAny) DirtyRects.push_back({ X0c, Y0c, X1c, Y1c });
	}

	void FFarWakeMap::TakeDirty(std::vector<FFarWakeRect>& Out)
	{
		Out.clear();
		if (bAllDirty)
		{
			Out.push_back({ 0, 0, Res, Res });
			bAllDirty = false;
			DirtyRows.clear();
			DirtyCols.clear();
			DirtyRects.clear();
			return;
		}
		// Whole rows and columns: a run of them is one block (split where it wraps).
		auto Runs = [](std::vector<long long>& Ks, auto&& Emit)
		{
			std::sort(Ks.begin(), Ks.end());
			Ks.erase(std::unique(Ks.begin(), Ks.end()), Ks.end());
			for (size_t I = 0; I < Ks.size();)
			{
				size_t J = I + 1;
				while (J < Ks.size() && Ks[J] == Ks[J - 1] + 1 && Wrap(Ks[J]) != 0) ++J;
				Emit(Wrap(Ks[I]), int(J - I));
				I = J;
			}
			Ks.clear();
		};
		Runs(DirtyRows, [&](int R0, int N) { Out.push_back({ R0, 0, N, Res }); });
		Runs(DirtyCols, [&](int C0, int N) { Out.push_back({ 0, C0, Res, N }); });
		// Stamped blocks, each split into up to four where the window wraps.
		auto Pieces = [](long long K0, long long K1, int Starts[2], int Counts[2]) -> int
		{
			const int A = Wrap(K0);
			const int N = int(K1 - K0 + 1);
			if (A + N <= Res) { Starts[0] = A; Counts[0] = N; return 1; }
			Starts[0] = A; Counts[0] = Res - A; Starts[1] = 0; Counts[1] = N - (Res - A); return 2;
		};
		for (const FCellRect& D : DirtyRects)
		{
			int RS[2], RN[2], CS[2], CN[2];
			const int NR = Pieces(D.X0, D.X1, RS, RN), NC = Pieces(D.Y0, D.Y1, CS, CN);
			for (int I = 0; I < NR; ++I)
				for (int J = 0; J < NC; ++J) Out.push_back({ RS[I], CS[J], RN[I], CN[J] });
		}
		DirtyRects.clear();
	}

	bool FFarWakeMap::Sample(double X, double Y, FFarWakeCell& Out) const
	{
		// The shader's own steps: the cell under the point first (empty: no lane here), then its four nearest centres.
		const long long Nx = (long long)std::floor(X / CellM), Ny = (long long)std::floor(Y / CellM);
		if (!bPlaced || !InWindow(Nx, Ny) || At(Nx, Ny).Beam <= 0.f) return false;
		const double Qx = X / CellM - 0.5, Qy = Y / CellM - 0.5;
		const long long Bx = (long long)std::floor(Qx), By = (long long)std::floor(Qy);
		const double Fx = Qx - Bx, Fy = Qy - By;
		double W = 0.0, T = 0.0, U = 0.0, Beam = 0.0, Pack = 0.0;
		for (int I = 0; I < 2; ++I)
		{
			for (int J = 0; J < 2; ++J)
			{
				if (!InWindow(Bx + I, By + J)) continue;
				const FFarWakeCell& C = At(Bx + I, By + J);
				if (C.Beam <= 0.f) continue;
				const double Wt = (I ? Fx : 1.0 - Fx) * (J ? Fy : 1.0 - Fy);
				W += Wt; T += Wt * C.T; U += Wt * C.U; Beam += Wt * C.Beam; Pack += Wt * C.Pack;
			}
		}
		if (W <= 1e-9) return false;
		Out.T = float(T / W); Out.U = float(U / W); Out.Beam = float(Beam / W); Out.Pack = float(Pack / W);
		return true;
	}

	double FFarWakeMap::LifeFor(double Beam) { return 45.0 + (300.0 - 45.0) * Clamp((Beam - 2.0) / 25.0, 0.0, 1.0); }
	double FFarWakeMap::WhiteTimeFor(double Beam) { return 6.0 + (45.0 - 6.0) * Clamp((Beam - 2.0) / 25.0, 0.0, 1.0); }

	void FFarWakeMap::Look(const FFarWakeCell& C, double Now, double Aa, double& OutSlick, double& OutWhite)
	{
		OutSlick = 0.0;
		OutWhite = 0.0;
		if (C.Beam < 0.1f) return;
		const double Age = std::max(Now - double(C.T), 0.0);
		const double B = C.Beam;
		const double Life = LifeFor(B);
		const double Tw = WhiteTimeFor(B);
		const double White = std::floor(double(C.Pack)) / 255.0;
		const double Slk = double(C.Pack) - std::floor(double(C.Pack));
		const double Dist = std::fabs(double(C.U));
		// As wide as her stern, about one and a half beams by two lengths (0.3 of her lane's life).
		const double Hw = 0.5 * B * (1.0 + 0.5 * std::sqrt(Clamp(Age / (0.3 * Life), 0.0, 1.0)));
		const double Soft = std::max(0.25 * Hw, Aa);
		const double In = 1.0 - SmoothStep(Hw - Soft, Hw + Soft, Dist);
		const double Fade = 1.0 - SmoothStep(0.3 * Life, Life, Age);
		OutSlick = Slk * In * Fade;
		// White: the core for her first length or so, then thin lines along the edges for half the lane's life.
		const double CoreW = White * In * (1.0 - SmoothStep(0.3 * Tw, Tw, Age));
		const double Ew = std::max(0.08 * Hw + 0.3, Aa);
		const double E = (Dist - Hw) / Ew;
		const double EdgeW = 0.6 * White * std::exp(-E * E) * (1.0 - SmoothStep(0.15 * Life, 0.5 * Life, Age));
		OutWhite = std::max(CoreW, EdgeW);
	}
}
