#include "Misc/AutomationTest.h"
#include "RainV2.h"
#include "LightningComfort.h"

#if WITH_DEV_AUTOMATION_TESTS

// Rain v2 (docs/rain-v2/, RainV2.h): the layers per tier, each falling at a raindrop's speed, streaks never thinner than
// MinStreakPx, gust sheets that thicken the rain on a gust's side and stay bounded, the drop box, and a sun glint with no
// flash in it.

namespace
{
	constexpr EAutomationTestFlags RainV2Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainV2Test, "SailingSim.Visual.RainV2", RainV2Flags)

bool FRainV2Test::RunTest(const FString& Parameters)
{
	using namespace SailingRain;

	// Layers per tier: Low and Medium 2, High 3, Ultra 4 (the Dec 6 storm budget call).
	TestEqual(TEXT("Low draws 2 layers"), LayerCount(0), 2);
	TestEqual(TEXT("Medium draws 2 layers"), LayerCount(1), 2);
	TestEqual(TEXT("High draws 3 layers"), LayerCount(2), 3);
	TestEqual(TEXT("Ultra draws 4 layers"), LayerCount(3), 4);

	TestEqual(TEXT("-SailingRainLayers=3 on Medium draws 3"), LayerCountFor(1, 3), 3);
	TestEqual(TEXT("-SailingRainLayers is held to the four made"), LayerCountFor(3, 9), MaxLayers);
	TestEqual(TEXT("No -SailingRainLayers: the tier's count"), LayerCountFor(2, 0), 3);
	TestEqual(TEXT("-SailingRainLayers=2 on High draws 2"), LayerCountFor(2, 2), 2);

	for (int32 I = 0; I < MaxLayers; ++I)
	{
		const FLayer L = LayerAt(I);
		const FString N = FString::Printf(TEXT("Layer %d"), I);
		// The scroll is the drop's real fall: one cycle (HeightM / Stretch m) passes in cycle / FallMs seconds.
		TestEqual(N + TEXT(" falls at its drop speed"), L.Speed() * L.HeightM / L.Stretch, L.FallMs, 1e-3f);
		TestTrue(N + TEXT(" falls at a raindrop's speed (4-9 m/s)"), L.FallMs >= 4.f && L.FallMs <= 9.f);
		TestTrue(N + TEXT(" sits round the camera below and above it"), L.HeightM * 0.5f > L.LiftM);
		TestTrue(N + TEXT(" streaks 10-60 cm apart"), L.SpacingM() > 0.1f && L.SpacingM() < 0.6f);
		TestTrue(N + TEXT(" tail inside a cycle"), L.Tail() > 0.015f && L.Tail() <= 0.5f);
		TestTrue(N + TEXT(" ink in (0, 0.4]"), L.Opacity > 0.f && L.Opacity <= 0.4f);
		if (I > 0)
		{
			const FLayer P = LayerAt(I - 1);
			// Depth: each layer further out, finer (more columns) and fainter than the one inside it.
			TestTrue(N + TEXT(" further out"), L.RadiusM > P.RadiusM);
			TestTrue(N + TEXT(" finer"), L.Columns > P.Columns);
			// The near layer is the faint exception (half-seen lines at the lens); from the body of the rain out, fainter.
			if (I > 1) TestTrue(N + TEXT(" fainter"), L.Opacity < P.Opacity);
			TestTrue(N + TEXT(" streaks no longer"), L.StreakM <= P.StreakM);
		}
	}

	// Classic (-SailingClassicRain): the old pair and M_Rain's old defaults.
	{
		const FLayer A = ClassicLayer(0), B = ClassicLayer(1);
		TestEqual(TEXT("Classic near 4 m x 16 m"), A.RadiusM * 100.f + A.HeightM, 416.f);
		TestEqual(TEXT("Classic far 14 m x 40 m"), B.RadiusM * 100.f + B.HeightM, 1440.f);
		TestEqual(TEXT("Classic lifts 2 m and 6 m (200 and 600 cm, as before)"), A.LiftM + B.LiftM * 10.f, 62.f);
		TestEqual(TEXT("Classic columns = M_Rain default 180"), A.Columns, 180.f);
		TestEqual(TEXT("Classic fill = M_Rain default 0.65 (step(0.35, rnd))"), A.Fill, 0.65f);
	}

	// Gust sheets: 1 at the mean, thicker in a gust, thinner in a lull, bounded.
	TestEqual(TEXT("Sheet: the mean wind changes nothing"), SheetFactor(1.f), 1.f, 1e-6f);
	TestTrue(TEXT("Sheet: a gust thickens the rain"), SheetFactor(1.3f) > 1.3f);
	TestTrue(TEXT("Sheet: a lull thins it"), SheetFactor(0.8f) < 0.8f);
	TestEqual(TEXT("Sheet: held at its top"), SheetFactor(5.f), SheetMax, 1e-6f);
	TestEqual(TEXT("Sheet: held at its bottom"), SheetFactor(0.f), SheetMin, 1e-6f);

	// Sectors: compass bearings (+X north, +Y east), a gust to the north-east thickens that side only.
	{
		TestEqual(TEXT("Sector 2 is east"), SectorBearingDeg(2), 90.f);
		float F[SectorCount];
		const float Mean = 8.f;
		SectorFactors(1000.0, -500.0, Mean, [&](double X, double Y)
		{
			// A gust 30% over the mean centred north-east of the camera.
			const double DX = X - (1000.0 + 28.0), DY = Y - (-500.0 + 28.0);
			return Mean * (1.0 + 0.3 * FMath::Exp(-(DX * DX + DY * DY) / (25.0 * 25.0)));
		}, F);
		TestTrue(TEXT("Sheet: the gust's side (NE, sector 1) thickest"), F[1] > F[0] && F[1] > F[2] && F[1] > 1.3f);
		TestTrue(TEXT("Sheet: the far side (SW, sector 5) near the mean"), FMath::Abs(F[5] - 1.f) < 0.05f);
		TestEqual(TEXT("Sheet: read at a sector's centre"), SectorAt(F, 45.f), F[1], 1e-5f);
		TestEqual(TEXT("Sheet: halfway between N and NE"), SectorAt(F, 22.5f), 0.5f * (F[0] + F[1]), 1e-5f);
		TestEqual(TEXT("Sheet: wraps past north"), SectorAt(F, 337.5f), 0.5f * (F[7] + F[0]), 1e-5f);
		TestEqual(TEXT("Sheet: negative bearings wrap"), SectorAt(F, -22.5f), SectorAt(F, 337.5f), 1e-5f);
		float Calm[SectorCount];
		SectorFactors(0.0, 0.0, 0.5f, [](double, double) { return 3.0; }, Calm);
		TestEqual(TEXT("Sheet: none in a calm"), Calm[3], 1.f);
	}

	// The band pattern's depth leaves the rain at least half as thick as the sector says (never gone).
	TestTrue(TEXT("Sheet bands: shallow enough"), SheetBandDepth > 0.f && SheetBandDepth <= 0.5f);

	// The sheets' phase: the sim clock's travel, wrapped where both bands repeat (27 x 55 m), the same for the same time.
	TestEqual(TEXT("Sheet phase: repeat = 27 x SheetLengthM"), SheetRepeatM, 27.0 * double(SheetLengthM), 1e-9);
	TestEqual(TEXT("Sheet phase: 10 s at 8 m/s"), SheetPhase(10.0, 8.0), 80.0, 1e-9);
	TestEqual(TEXT("Sheet phase: wrapped after a long session"), SheetPhase(36000.0, 8.0), FMath::Fmod(288000.0, SheetRepeatM), 1e-6);
	TestTrue(TEXT("Sheet phase: never negative"), SheetPhase(5.0, -3.0) >= 0.0);

	// The drop box: Ultra by default, inside the box, moving with the drops' velocity, fixed in the world.
	TestEqual(TEXT("Drops: none on Low"), DropCount(0), 0);
	TestEqual(TEXT("Drops: 1,000 on Medium"), DropCount(1), 1000);
	TestEqual(TEXT("Drops: 1,000 on High"), DropCount(2), 1000);
	TestEqual(TEXT("Drops: 2,000 on Ultra"), DropCount(3), 2000);
	TestEqual(TEXT("-SailingRainDrops=2000 on High draws 2,000"), DropCountFor(2, 2000), 2000);
	TestEqual(TEXT("-SailingRainDrops is held to the box's most"), DropCountFor(3, 99999), MaxDrops);
	TestEqual(TEXT("-SailingRainDrops=0 draws none"), DropCountFor(3, 0), 0);
	TestEqual(TEXT("No -SailingRainDrops: the tier's count"), DropCountFor(3, -1), 2000);
	TestEqual(TEXT("-SailingRainDrops=6000 on Ultra draws 6,000"), DropCountFor(3, 6000), 6000);
	TestEqual(TEXT("Drops: a real drop near"), DropDrawnWidthCm(50.f), DropWidthCm, 1e-6f);
	TestTrue(TEXT("Drops: widened far out (1.5 px)"), DropDrawnWidthCm(600.f) > 1.f);
	TestEqual(TEXT("Drops: 2.5 px across inside 2 m"), DropDrawnWidthCm(150.f) / (150.f * DropPixelAngle), DropNearPx, 1e-4f);
	TestEqual(TEXT("Drops: the 1.5 px floor past 4 m"), DropDrawnWidthCm(450.f) / (450.f * DropPixelAngle), DropFarPx, 1e-4f);
	TestEqual(TEXT("Drops: full ink at 1-4 m"), DropInkAt(150.f) * DropInkAt(350.f), 1.f, 1e-6f);
	TestEqual(TEXT("Drops: gone by 6 m"), DropInkAt(600.f), 0.f, 1e-6f);
	TestEqual(TEXT("Drops: none at the lens"), DropInkAt(20.f), 0.f, 1e-6f);
	TestTrue(TEXT("Drops: the box keeps them close (half a side 4 m)"), DropBoxM * 0.5f <= 4.f);
	{
		const float Seed[3] = { 0.31f, 0.77f, 0.12f };
		const double V[3] = { -6.0, 3.0, -7.5 };
		const double Box = double(DropBoxM) * 100.0;
		const double Cam[3] = { 123456.0, -654321.0, 250.0 };
		double S0[3], S1[3], R0[3], R1[3];
		DropShift(4000.0, V[0], V[1], V[2], S0);
		DropShift(4000.0 + 1.0 / 60.0, V[0], V[1], V[2], S1);
		DropRelative(Seed, S0, Cam, R0);
		DropRelative(Seed, S1, Cam, R1);
		bool bInside = true, bMoves = true;
		for (int32 K = 0; K < 3; ++K)
		{
			bInside &= S0[K] >= 0.0 && S0[K] < Box && R0[K] >= -Box * 0.5 && R0[K] < Box * 0.5;
			const double Step = R1[K] - R0[K];
			bMoves &= FMath::Abs(Step - V[K] * 100.0 / 60.0) < 0.05 || FMath::Abs(FMath::Abs(Step) - Box) < 20.0;
		}
		TestTrue(TEXT("Drops: inside the box round the camera"), bInside);
		TestTrue(TEXT("Drops: a frame later moved by their velocity (or wrapped)"), bMoves);
		const double Cam2[3] = { Cam[0] + 50.0, Cam[1], Cam[2] };
		double R2[3];
		DropRelative(Seed, S0, Cam2, R2);
		TestEqual(TEXT("Drops: fixed in the world as the camera moves"), Cam2[0] + R2[0], Cam[0] + R0[0], 1e-6);
	}

	// Sun glint: none at night or behind the deck, strongest looking at a clear sun, tight, and never a flash: it does not
	// change from frame to frame with the lightning (RainGlow alone carries the flash, LightningComfort's cap holds).
	TestEqual(TEXT("Glint: none at night"), SunGlint(1.f, -5.f), 0.f);
	TestEqual(TEXT("Glint: none behind a closed deck"), SunGlint(0.f, 20.f), 0.f);
	TestEqual(TEXT("Glint: full for a clear sun"), SunGlint(1.f, 20.f), SunGlintGain, 1e-6f);
	TestTrue(TEXT("Glint: fades in as the sun rises"), SunGlint(1.f, 1.f) < SunGlint(1.f, 3.f));
	TestTrue(TEXT("Glint: tight (about 0.6 at 20 deg off the sun)"), GlintAt(1.f, FMath::Cos(FMath::DegreesToRadians(20.f))) < 0.65f);
	TestTrue(TEXT("Glint: gone at 60 deg off the sun"), GlintAt(1.f, 0.5f) < 0.01f);
	TestTrue(TEXT("Glint: under a white-out (brightest channel with the clear-day grey under 1.4)"),
		SailingLightning::RainBaseColor.B + SunGlintGain * SunGlintTint.R < 1.4f);

	// The near layer softened (Dec 6): two thirds as wide and as bright, as many streaks, the same length; the bold switch
	// keeps the first look.
	{
		const FLayer Soft = LayerAt(0), Bold = LayerAt(0, true);
		TestEqual(TEXT("Near: two thirds as wide"), Bold.Columns / Soft.Columns, 2.f / 3.f, 1e-4f);
		TestEqual(TEXT("Near: as many streaks"), Soft.Columns * Soft.Fill, Bold.Columns * Bold.Fill, 1e-3f);
		TestEqual(TEXT("Near: two thirds of the light"), Soft.Opacity / Bold.Opacity, 2.f / 3.f, 1e-4f);
		TestEqual(TEXT("Near: length unchanged"), Soft.Tail(), Bold.Tail(), 1e-6f);
		TestTrue(TEXT("Near: the faintest layer"), Soft.Opacity < LayerAt(1).Opacity);
	}

	// Sized for a gale's lean: a level sight line along the wind meets every drawn layer's wall at 72 deg, inside its
	// unfaded part, and the streaks keep their size and fall speed.
	for (int32 I = 0; I < MaxLayers; ++I)
	{
		const FLayer L = LayerAt(I), D = DrawnLayer(L);
		const float Along = D.RadiusM * FMath::Tan(FMath::DegreesToRadians(SizedLeanDeg)) + FMath::Abs(D.LiftM);
		TestTrue(FString::Printf(TEXT("Lean: layer %d meets a level sight line at %.0f deg"), I, SizedLeanDeg), Along <= 0.5f * D.HeightM * EdgeFadeKeep + 1e-3f);
		TestEqual(FString::Printf(TEXT("Lean: layer %d streak scroll unchanged"), I), D.Speed(), L.Speed(), 1e-4f);
		TestEqual(FString::Printf(TEXT("Lean: layer %d streak length unchanged"), I), D.Tail(), L.Tail(), 1e-4f);
	}

	// Streaks add light (RAIN_EMIT_CODE): through the translucent blend a streak of coverage c over a background b gives
	// RainColor x Lift x c + b x (1 - Veil x c), so on a dark backdrop it is a lighter line, never a darker one.
	{
		const float Lit = SailingLightning::RainBaseColor.G, Bg = 0.1f, C = 0.15f;
		const float Old = Lit * C * C + Bg * (1.f - C);
		const float New = Lit * StreakLift * C + Bg * (1.f - StreakVeil * C);
		TestTrue(TEXT("Light: the old wiring darkened even a dark backdrop's streak only slightly (the failed eye check)"), FMath::Abs(Old - Bg) < 0.02f);
		TestTrue(TEXT("Light: streaks add light on a dark backdrop"), New > Bg + 0.1f);
		TestTrue(TEXT("Light: the veil dims less than it lights"), StreakVeil < 1.f && StreakLift >= 1.f);
	}
	// Gust sheets in the far curtains (docs/rain-sheets): the old veil's mean, at least the old veil's contrast in calm rain (so
	// stills are no flatter than main's), troughs never quite clear at the strongest, flat with no depth, whole over the repeat
	// (the wrapped travel never jumps), the same frame for the same travel, depth by the gusts.
	{
		const int32 N = 25200;   // 0.5 m steps over the repeat
		auto Stats = [&](float Depth, double& Mean, double& RelSd, float& Min)
		{
			double Sum = 0.0, Sum2 = 0.0;
			Min = 1e9f;
			for (int32 K = 0; K < N; ++K)
			{
				const double S = CurtainSheetRepeatM * double(K) / double(N);
				const float V = CurtainVeilMean * (1.f + Depth * CurtainBand(S));
				Sum += V; Sum2 += double(V) * V; Min = FMath::Min(Min, V);
			}
			Mean = Sum / N;
			RelSd = FMath::Sqrt(FMath::Max(Sum2 / N - Mean * Mean, 0.0)) / CurtainVeilMean;
		};
		double MeanLo = 0.0, SdLo = 0.0, MeanHi = 0.0, SdHi = 0.0;
		float MinLo = 0.f, MinHi = 0.f;
		Stats(CurtainDepthMin, MeanLo, SdLo, MinLo);
		Stats(CurtainDepthMax, MeanHi, SdHi, MinHi);
		TestTrue(FString::Printf(TEXT("Sheets: the veil keeps the old mean 0.55 (%.4f, %.4f)"), MeanLo, MeanHi),
			FMath::Abs(MeanLo - 0.55) < 0.02 && FMath::Abs(MeanHi - 0.55) < 0.02);
		TestTrue(FString::Printf(TEXT("Sheets: calm rain at least as uneven as the old veil (relative sd %.3f, old 0.41)"), SdLo), SdLo >= 0.41);
		TestTrue(FString::Printf(TEXT("Sheets: the strongest keeps some rain in the troughs (thinnest %.3f)"), MinHi), MinHi > 0.02f);
		TestTrue(TEXT("Sheets: depth 0 is flat (the old mean)"), FMath::IsNearlyEqual(CurtainVeilAt(1234.5, 99.0, 1.0, 0.0, 0.0, 0.f), CurtainVeilMean));
		bool bWhole = true;
		for (double S = -20000.0; S < 30000.0; S += 137.3)
			bWhole &= FMath::IsNearlyEqual(CurtainBand(S), CurtainBand(S + CurtainSheetRepeatM), 1e-4f);
		TestTrue(TEXT("Sheets: whole over the repeat, so the wrapped travel never jumps"), bWhole);
		float Step = 0.f;
		for (double S = 0.0; S < CurtainSheetRepeatM; S += 1.0) Step = FMath::Max(Step, FMath::Abs(CurtainBand(S + 1.0) - CurtainBand(S)));
		TestTrue(FString::Printf(TEXT("Sheets: soft, no edge steps (largest 1 m step %.3f)"), Step), Step < 0.06f);
		const double DX = 0.6, DY = 0.8;
		TestEqual(TEXT("Sheets: the same travel draws the same veil"), CurtainVeilAt(3000.0, -800.0, DX, DY, 4321.0, 0.5f), CurtainVeilAt(3000.0, -800.0, DX, DY, 4321.0, 0.5f));
		TestEqual(TEXT("Sheets: travel moves the bands downwind"), CurtainVeilAt(1000.0 + 250.0 * DX, 500.0 + 250.0 * DY, DX, DY, 250.0, 0.5f),
			CurtainVeilAt(1000.0, 500.0, DX, DY, 0.0, 0.5f), 1e-4f);
		TestTrue(TEXT("Sheets: the bend stays within its reach"), FMath::Abs(CurtainBend(1234.0)) <= CurtainBendM + 1e-3f);
		TestEqual(TEXT("Sheets: calm rain takes the floor"), CurtainSheetDepth(0.5f), CurtainDepthMin);
		TestEqual(TEXT("Sheets: an outflow or a gale takes the most"), CurtainSheetDepth(3.f), CurtainDepthMax);
	}
	// The sheets' clock: summed at the wind, so a change of wind changes the speed, not the place.
	{
		FSheetClock Clock;
		Clock.Advance(100.0, 10.0);
		for (int32 K = 1; K <= 120; ++K) Clock.Advance(100.0 + K / 120.0, 10.0);
		TestEqual(TEXT("Sheet clock: 1 s at 10 m/s is 10 m"), Clock.TravelM, 10.0, 1e-6);
		Clock.Advance(101.5, 20.0);
		TestEqual(TEXT("Sheet clock: a stronger wind goes faster from here on, no jump"), Clock.TravelM, 20.0, 1e-6);
		Clock.Advance(50.0, 20.0);
		TestEqual(TEXT("Sheet clock: time going back starts again from there"), Clock.TravelM, 20.0, 1e-6);
		Clock.Advance(50.5, 20.0);
		TestEqual(TEXT("Sheet clock: ...and goes on"), Clock.TravelM, 30.0, 1e-6);
		Clock.TravelM = 13000.0;
		TestEqual(TEXT("Sheet clock: wrapped for the curtains"), Clock.Wrapped(CurtainSheetRepeatM), 400.0, 1e-6);
	}
	return true;
}

#endif
