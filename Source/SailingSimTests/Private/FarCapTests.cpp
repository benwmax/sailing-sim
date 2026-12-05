#include "Misc/AutomationTest.h"
#include "WaterSurface.h"
#include "WaveDetail.h"

// docs/far-grain/ (Dec 4 2026; Bean: from a high camera the distant sea looks grainy, worst in a blow, "a repeating pattern
// of foam/whitecaps"). M_WaterV4's far caps (make_materials.py, V4_SHADE: the fold table DetailC and the FLK2 flecks) are
// mirrored here: the flecks' mean is the cover from a lake's light breeze to a gale, no more than three cells in ten hold
// a fleck however stormy, and the table no longer repeats every 23 m.

namespace
{
	constexpr EAutomationTestFlags FarCapFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	double Frac(double X) { return X - FMath::Floor(X); }

	/** The water's WHASH (Hoskins' hash12 of float3(c.xyx) * 0.1031): HASH12_HLSL. */
	double WHashRaw(double Cx, double Cy)
	{
		const double X = Frac(Cx * 0.1031), Y = Frac(Cy * 0.1031), Z = Frac(Cx * 0.1031);
		const double D = X * (Y + 33.33) + Y * (Z + 33.33) + Z * (X + 33.33);
		return Frac((X + Y + 2.0 * D) * (Z + D));
	}
	/** FLK_H: WHASH of the cell wrapped at 289. */
	double WHash(double Cx, double Cy) { return WHashRaw(FMath::Fmod(Cx, 289.0), FMath::Fmod(Cy, 289.0)); }

	/** One level of FLK2 (V4_SHADE) at a point (Q0 across the wind, Q1 downwind, drift included), cell Size, a layer's
	 *  cover, the footprint FootG and time T: the fleck's white, and the cover it leaves as plain even cover (OutRest). */
	double FarCapFleckV2(double Q0, double Q1, double Size, double Cover, double FootG, double T, double& OutRest)
	{
		const double A = Q0 / Size, B = Q1 / Size;
		const double I0 = FMath::Floor(A), I1 = FMath::Floor(B);
		const double F0 = A - I0, F1 = B - I1;
		const double Ep = T / 4.0 + WHash(I0 + 7.3, I1 + 7.3);
		const double Age = Frac(Ep), N = FMath::Floor(Ep);
		const double H = WHash(I0 + N * 3.17, I1 + N * 1.93);
		const double U = WHash(I0 + N + 4.4, I1 + N + 4.4);
		const double Hl = 0.15 + 0.27 * U * U, Hw = 0.214 * Hl;
		const double C0 = Hl + (1.0 - 2.0 * Hl) * WHash(I0 + N + 2.1, I1 + N + 2.1), C1 = 0.2 + 0.5 * WHash(I0 + N + 5.9, I1 + N + 5.9);
		const double Aa = FMath::Clamp(FootG / (Size * Hw), 1e-3, 1.0), Aam = FMath::Clamp(FootG / (Size * 0.214 * 0.24), 1e-3, 1.0);
		const double Ar = UE_DOUBLE_PI * 0.214 * 0.06408 * (1.0 + Aam * Aam / 12.0) + 0.005166;
		const double Br = 0.5 + 0.5 * WHash(I0 + N + 9.7, I1 + N + 9.7);
		const double K = Ar * 0.3413 * 0.75;
		const double Pr = FMath::Min(Cover / K, 0.3);
		OutRest = FMath::Max(Cover - 0.3 * K, 0.0);
		const double Dash = FMath::Clamp((1.0 - FMath::Sqrt(FMath::Square((F0 - C0) / Hl) + FMath::Square((F1 - C1) / Hw))) / Aa + 0.5, 0.0, 1.0);
		const double Tail = 0.35 * FMath::Clamp(1.0 - FMath::Sqrt(FMath::Square((F0 - C0) / (0.667 * Hl)) + FMath::Square((F1 - C1 - 0.381 * Hl) / (0.381 * Hl))), 0.0, 1.0);
		const double Life = FMath::Clamp(8.0 * Age, 0.0, 1.0) * FMath::Pow(1.0 - Age, 1.5);
		return FMath::Clamp((H < Pr ? 1.0 : 0.0) * FMath::Max(Dash, Tail) * Life * Br, 0.0, 1.0);
	}

	/** Both layers at one level (the second 1.37 times the cell, offset), as V4_SHADE adds them: white + plain cover. */
	double FarCapsDrawn(double Q0, double Q1, double Size, double Cover, double FootG, double T, bool* bOutLit = nullptr)
	{
		double R1 = 0.0, R2 = 0.0;
		const double F1 = FarCapFleckV2(Q0, Q1, Size, 0.5 * Cover, FootG, T, R1);
		const double F2 = FarCapFleckV2(Q0 + 37.1, Q1 + 11.3, 1.37 * Size, 0.5 * Cover, FootG, T, R2);
		if (bOutLit) *bOutLit = F1 > 0.0 || F2 > 0.0;
		return FMath::Clamp(F1 + F2, 0.0, 1.0) + R1 + R2;
	}

	/** V4_SHADE's C5 hex read of the fold table: the three corners' table offsets (in tiles) and plain weights at a map
	 *  point; Tile is the table's tile (m). */
	void FarCapHexTaps(double X, double Y, double Tile, double OutOff[3][2], double OutW[3])
	{
		const double Q0 = X / (0.6 * Tile), Q1 = Y / (0.6 * Tile);
		const double S0 = Q0, S1 = -0.57735027 * Q0 + 1.15470054 * Q1;
		const double B0 = FMath::Floor(S0), B1 = FMath::Floor(S1);
		const double T0 = S0 - B0, T1 = S1 - B1, Tz = 1.0 - T0 - T1;
		const double Hs = Tz <= 0.0 ? 1.0 : 0.0, Hs2 = 2.0 * Hs - 1.0;
		const double V[3][2] = { { B0 + Hs, B1 + Hs }, { B0 + Hs, B1 + 1.0 - Hs }, { B0 + 1.0 - Hs, B1 + Hs } };
		OutW[0] = -Tz * Hs2;
		OutW[1] = Hs - T1 * Hs2;
		OutW[2] = Hs - T0 * Hs2;
		for (int32 I = 0; I < 3; ++I)
		{
			const double C0 = FMath::Fmod(V[I][0], 289.0), C1 = FMath::Fmod(V[I][1], 289.0);
			OutOff[I][0] = WHashRaw(C0 + 0.37, C1 + 0.37);
			OutOff[I][1] = WHashRaw(C0 + 71.0, C1 + 13.0);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarGrainFlecksTest, "SailingSim.Visual.FarGrain.Flecks", FarCapFlags)
bool FFarGrainFlecksTest::RunTest(const FString&)
{
	// C1 + C3: the mean of the white and the plain cover is the cover (within 15%) at a lake's light breeze, a breeze, a
	// blow and a gale (Monahan x the storm scale: 0.2%, 1%, 5%, 8%), at a near and a far cell; never more than three cells
	// in ten hold a fleck (the old flecks lit every cell from 3.4% up).
	for (const double Size : { 2.0, 16.0 })
	{
		for (const double Cover : { 0.002, 0.01, 0.05, 0.08 })
		{
			double Sum = 0.0;
			int64 Count = 0;
			int64 CellsLit = 0, Cells = 0;
			const double Step = Size / 8.0;
			for (int32 K = 0; K < 16; ++K)
			{
				const double T = 1000.0 + K * 0.53;
				for (double X = 5000.0; X < 5000.0 + 100.0 * Size; X += Step)
				{
					for (double Y = -3000.0; Y < -3000.0 + 100.0 * Size; Y += Step)
					{
						Sum += FarCapsDrawn(X, Y, Size, Cover, Size / 5.0, T);
						++Count;
					}
				}
				// Lit cells: one sample at each first-layer cell's fleck place is not enough (it may sit anywhere), so
				// count a cell lit if any of its 64 samples is.
				for (int32 Ci = 0; Ci < 40; ++Ci)
				{
					for (int32 Cj = 0; Cj < 40; ++Cj)
					{
						bool bAny = false;
						for (int32 Si = 0; Si < 8 && !bAny; ++Si)
						{
							for (int32 Sj = 0; Sj < 8 && !bAny; ++Sj)
							{
								double Rest = 0.0;
								bAny = FarCapFleckV2((Ci + (Si + 0.5) / 8.0) * Size + 4000.0, (Cj + (Sj + 0.5) / 8.0) * Size, Size, 0.5 * Cover, Size / 5.0, T, Rest) > 0.0;
							}
						}
						CellsLit += bAny;
						++Cells;
					}
				}
			}
			const double Mean = Sum / double(Count);
			const double LitShare = double(CellsLit) / double(FMath::Max<int64>(Cells, 1));
			AddInfo(FString::Printf(TEXT("Cell %.0f m, cover %.3f: drawn mean %.4f (%.0f%% of the cover), cells holding a fleck %.0f%%"), Size, Cover, Mean, 100.0 * Mean / Cover, 100.0 * LitShare));
			TestTrue(FString::Printf(TEXT("Cell %.0f m, cover %.3f: the far caps average to the cover (within 15%%)"), Size, Cover), FMath::Abs(Mean / Cover - 1.0) < 0.15);
			TestTrue(FString::Printf(TEXT("Cell %.0f m, cover %.3f: no more than 30%% of cells hold a fleck"), Size, Cover), LitShare <= 0.31);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarGrainRepeatTest, "SailingSim.Visual.FarGrain.TableRepeat", FarCapFlags)
bool FFarGrainRepeatTest::RunTest(const FString&)
{
	// C5: the fold table (one 23 m tile of a cap mask) read far out, as the old read (one tile) and through the hex taps.
	// The drawn cover's correlation with itself one tile along each axis: 1 before (the same caps every 23 m), under 0.2
	// with the hex read (as SailingSim.Visual.CapRepeat holds the near caps). A random 5% mask stands in for the table.
	const double Tile = Sailing::FWaveDetail::ChopCascade().Tile;
	constexpr int32 TN = 128;
	TArray<float> Table;
	Table.SetNumUninitialized(TN * TN);
	for (int32 I = 0; I < TN * TN; ++I) Table[I] = WHash(double(I % TN) + 0.5, double(I / TN) + 0.5) < 0.05 ? 1.f : 0.f;
	auto Read = [&](double U, double V)
	{
		const int32 C = ((int32(FMath::Floor(Frac(U) * TN)) % TN) + TN) % TN, R = ((int32(FMath::Floor(Frac(V) * TN)) % TN) + TN) % TN;
		return double(Table[R * TN + C]);
	};
	constexpr int32 Side = 384;
	const double Step = 4.0 * Tile / Side;
	auto Field = [&](bool bHex)
	{
		TArray<double> F;
		F.SetNumUninitialized(Side * Side);
		for (int32 R = 0; R < Side; ++R)
		{
			for (int32 C = 0; C < Side; ++C)
			{
				const double X = 7000.0 + R * Step, Y = -2000.0 + C * Step;
				const double U = Y / Tile, V = X / Tile;
				if (!bHex)
				{
					F[R * Side + C] = Read(U, V);
					continue;
				}
				double Off[3][2], W[3];
				FarCapHexTaps(X, Y, Tile, Off, W);
				double Acc = 0.0, Ws = 0.0;
				for (int32 K = 0; K < 3; ++K)
				{
					Acc += W[K] * Read(U + Off[K][0], V + Off[K][1]);
					Ws += W[K];
				}
				F[R * Side + C] = Acc / FMath::Max(Ws, 1e-4);
			}
		}
		return F;
	};
	auto Corr = [&](const TArray<double>& F, int32 DR, int32 DC)
	{
		double Sa = 0.0, Sb = 0.0, Saa = 0.0, Sbb = 0.0, Sab = 0.0, N = 0.0;
		for (int32 R = 0; R + DR < Side; ++R)
		{
			for (int32 C = 0; C + DC < Side; ++C)
			{
				const double A = F[R * Side + C], B = F[(R + DR) * Side + C + DC];
				Sa += A; Sb += B; Saa += A * A; Sbb += B * B; Sab += A * B; N += 1.0;
			}
		}
		const double Ma = Sa / N, Mb = Sb / N;
		return (Sab / N - Ma * Mb) / FMath::Max(FMath::Sqrt((Saa / N - Ma * Ma) * (Sbb / N - Mb * Mb)), 1e-12);
	};
	const int32 TileSteps = FMath::RoundToInt(Tile / Step);
	const TArray<double> Before = Field(false), After = Field(true);
	double MeanB = 0.0, MeanA = 0.0;
	for (int32 I = 0; I < Side * Side; ++I) { MeanB += Before[I]; MeanA += After[I]; }
	MeanB /= Side * Side;
	MeanA /= Side * Side;
	const double B0 = Corr(Before, TileSteps, 0), B1 = Corr(Before, 0, TileSteps), A0 = Corr(After, TileSteps, 0), A1 = Corr(After, 0, TileSteps);
	AddInfo(FString::Printf(TEXT("Correlation one tile (%.1f m) along x, y: one tile %.2f, %.2f; hex read %.2f, %.2f. Mean cover %.4f, %.4f"), Tile, B0, B1, A0, A1, MeanB, MeanA));
	TestTrue(TEXT("One tile read: the caps repeat every tile"), FMath::Min(B0, B1) > 0.9);
	TestTrue(TEXT("Hex read: they don't (under 0.2)"), FMath::Max(A0, A1) < 0.2);
	TestTrue(TEXT("Hex read: the mean cover holds (within 5%)"), FMath::Abs(MeanA / MeanB - 1.0) < 0.05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarGrainParamsTest, "SailingSim.Visual.FarGrain.Params", FarCapFlags)
bool FFarGrainParamsTest::RunTest(const FString&)
{
	// AWaterSurface::FarCapsParams: off with the classic switch; the peak wavelength and group speed of a 4 s lake chop
	// and a 10 s sea; the caps' size grows from the lake's breeze to a Gulf gale, within its clamp.
	const FLinearColor Classic = AWaterSurface::FarCapsParams(true, 3.0, 10.0, 0.f, 0.4f);
	TestEqual(TEXT("Classic: off"), Classic.R, 0.f);
	const FLinearColor Lake = AWaterSurface::FarCapsParams(false, 2.5, 10.0, 0.f, 0.4f);
	const FLinearColor Gale = AWaterSurface::FarCapsParams(false, 8.0, 16.0, 1.f, 1.f);
	AddInfo(FString::Printf(TEXT("Lake 20 kn: peak %.1f m, group %.2f m/s, size %.2f. Gulf gale: %.1f m, %.2f m/s, size %.2f"), Lake.G, Lake.B, Lake.A, Gale.G, Gale.B, Gale.A));
	TestEqual(TEXT("On"), Lake.R, 1.f);
	TestTrue(TEXT("Lake: a 3 s peak, about 14 m"), FMath::IsNearlyEqual(Lake.G, 14.05f, 0.5f));
	TestTrue(TEXT("Group speed half the phase speed"), FMath::IsNearlyEqual(Lake.B, float(9.81 * 3.0 / (4.0 * UE_DOUBLE_PI)), 0.05f));
	TestTrue(TEXT("Gale caps bigger than the lake's"), Gale.A > Lake.A * 1.5f);
	TestTrue(TEXT("Size within its clamp"), Lake.A >= 0.4f && Gale.A <= 2.2f);
	return true;
}

// docs/far-reflection-fade/: M_WaterV4's FarRefl from -SailingFarReflFade (off by default until the grain A/B picks a share).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarReflParamsTest, "SailingSim.Visual.FarGrain.ReflParams", FarCapFlags)
bool FFarReflParamsTest::RunTest(const FString& Parameters)
{
	const FLinearColor Def = AWaterSurface::FarReflParams(false, FString());
	TestEqual(TEXT("Default share"), Def.B, AWaterSurface::kDefaultFarReflShare);
	TestEqual(TEXT("Default start"), Def.R, AWaterSurface::kDefaultFarReflStartM);
	TestEqual(TEXT("Default end"), Def.G, AWaterSurface::kDefaultFarReflEndM);
	const FLinearColor A = AWaterSurface::FarReflParams(false, TEXT("0.7"));
	TestEqual(TEXT("Share only"), A.B, 0.7f);
	TestEqual(TEXT("Share only keeps the start"), A.R, AWaterSurface::kDefaultFarReflStartM);
	const FLinearColor B = AWaterSurface::FarReflParams(false, TEXT("2,300,900"));
	TestEqual(TEXT("Share clamped to 1"), B.B, 1.f);
	TestEqual(TEXT("Start 300"), B.R, 300.f);
	TestEqual(TEXT("End 900"), B.G, 900.f);
	const FLinearColor C = AWaterSurface::FarReflParams(false, TEXT("0.5,800,200"));
	TestTrue(TEXT("End kept past the start"), C.G > C.R);
	TestEqual(TEXT("Classic: off"), AWaterSurface::FarReflParams(true, TEXT("1")).B, 0.f);
	return true;
}
