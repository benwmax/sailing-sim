#include "Misc/AutomationTest.h"
#include "RainV2.h"
#include "LightningComfort.h"

#if WITH_DEV_AUTOMATION_TESTS

// Rain v2 (docs/rain-v2/, RainV2.h): the layers per tier, each falling at a raindrop's speed, streaks never thinner than
// MinStreakPx, gust sheets that thicken the rain on a gust's side and stay bounded, and a sun glint with no flash in it.

namespace
{
	constexpr EAutomationTestFlags RainV2Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainV2Test, "SailingSim.Visual.RainV2", RainV2Flags)

bool FRainV2Test::RunTest(const FString& Parameters)
{
	using namespace SailingRain;

	// Layers per tier: Low and Medium 2, High 3, Ultra 4 (the deep dive's tier table).
	TestEqual(TEXT("Low draws 2 layers"), LayerCount(0), 2);
	TestEqual(TEXT("Medium draws 2 layers"), LayerCount(1), 2);
	TestEqual(TEXT("High draws 3 layers"), LayerCount(2), 3);
	TestEqual(TEXT("Ultra draws 4 layers"), LayerCount(3), 4);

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
			TestTrue(N + TEXT(" fainter"), L.Opacity < P.Opacity);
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
	return true;
}

#endif
