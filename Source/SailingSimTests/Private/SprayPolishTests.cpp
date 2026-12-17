#include "Misc/AutomationTest.h"
#include "SprayPolish.h"
#include "WaterSurface.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spray polish (SprayPolish.h): near bow sheets and drops are capped and softened after SprayQuadFor, keeping their ink;
// far quads, mist and spume pass unchanged.
namespace SprayPolishTestsLocal
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FQ { float L, W, A, G; };

	FQ Run(AWaterSurface::ESprayKind Kind, float Size, float Life, float DistM, float Across, float Rise)
	{
		const AWaterSurface::FSprayQuad Q = AWaterSurface::SprayQuadFor(Kind, Size, Life, DistM, Across, Rise);
		FQ R{ Q.Length, Q.Width, Q.Alpha, Q.Grain };
		SailingSprayPolish::Polish(Kind == AWaterSurface::ESprayKind::Sheet, Kind == AWaterSurface::ESprayKind::Drops, DistM,
			&AWaterSurface::SprayInkPerAlpha, R.L, R.W, R.A, R.G);
		return R;
	}

	float Ink(const FQ& Q) { return Q.A * AWaterSurface::SprayInkPerAlpha(Q.G) * Q.L * Q.W; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSprayPolishNearTest, "SailingSim.Visual.SprayPolish.Near", SprayPolishTestsLocal::TestFlags)
bool FSprayPolishNearTest::RunTest(const FString&)
{
	using namespace SprayPolishTestsLocal;
	using EK = AWaterSurface::ESprayKind;
	// A bow-crash sheet as WaterSurface.cpp spawns them (0.25-0.5 x Hs x 1.5 at Hs 0.6) through its life, 3 m from the camera.
	for (const float Size : { 0.25f, 0.45f })
	{
		for (const float Life : { 0.1f, 0.5f, 0.9f })
		{
			const AWaterSurface::FSprayQuad C = AWaterSurface::SprayQuadFor(EK::Sheet, Size, Life, 3.f, 4.f, 1.f);
			const FQ Classic{ C.Length, C.Width, C.Alpha, C.Grain };
			const FQ P = Run(EK::Sheet, Size, Life, 3.f, 4.f, 1.f);
			const FString At = FString::Printf(TEXT("sheet %.2f m at life %.1f"), Size, Life);
			TestTrue(At + TEXT(": length capped"), P.L <= SailingSprayPolish::kSheetCapM + 1e-4f);
			TestTrue(At + TEXT(": width capped"), P.W <= SailingSprayPolish::kSheetCapM + 1e-4f);
			TestTrue(At + TEXT(": aspect at most 2.5"), P.L <= SailingSprayPolish::kMaxAspect * P.W + 1e-4f);
			TestTrue(At + TEXT(": grain never above classic"), P.G <= Classic.G + 1e-6f);
			TestTrue(At + TEXT(": opacity in 0..1"), P.A >= 0.f && P.A <= 1.f);
			if (P.A < 1.f)
			{
				const float Ratio = Ink(P) / FMath::Max(Ink(Classic), 1e-9f);
				TestTrue(At + FString::Printf(TEXT(": ink kept within 10%% (%.3f)"), Ratio), FMath::Abs(Ratio - 1.f) <= 0.1f);
			}
		}
	}
	// A near clump of drops: capped at 0.35 m.
	const FQ D = Run(EK::Drops, 0.5f, 0.5f, 2.f, 6.f, -2.f);
	TestTrue(TEXT("near drops capped"), D.L <= SailingSprayPolish::kDropsCapM + 1e-4f && D.W <= SailingSprayPolish::kDropsCapM + 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSprayPolishFarTest, "SailingSim.Visual.SprayPolish.FarAndOthers", SprayPolishTestsLocal::TestFlags)
bool FSprayPolishFarTest::RunTest(const FString&)
{
	using namespace SprayPolishTestsLocal;
	using EK = AWaterSurface::ESprayKind;
	TestEqual(TEXT("near weight 1 inside 6 m"), SailingSprayPolish::NearWeight(4.f), 1.f);
	TestEqual(TEXT("near weight 0 past 15 m"), SailingSprayPolish::NearWeight(20.f), 0.f);
	// Far sheets keep their size and ink; only the grain softens.
	const AWaterSurface::FSprayQuad C = AWaterSurface::SprayQuadFor(EK::Sheet, 0.45f, 0.5f, 30.f, 4.f, 1.f);
	const FQ P = Run(EK::Sheet, 0.45f, 0.5f, 30.f, 4.f, 1.f);
	TestEqual(TEXT("far sheet length unchanged"), P.L, C.Length, 1e-5f);
	TestEqual(TEXT("far sheet width unchanged"), P.W, C.Width, 1e-5f);
	TestEqual(TEXT("far sheet grain softened"), P.G, SailingSprayPolish::kSheetGrain, 1e-6f);
	TestTrue(TEXT("far sheet ink kept"), FMath::Abs(Ink(P) / Ink(FQ{ C.Length, C.Width, C.Alpha, C.Grain }) - 1.f) < 1e-3f);
	// Mist and spume pass through untouched, near or far.
	for (const EK Kind : { EK::Mist, EK::Spume })
	{
		const AWaterSurface::FSprayQuad M = AWaterSurface::SprayQuadFor(Kind, 1.2f, 0.4f, 2.f, 5.f, 0.f);
		const FQ Q = Run(Kind, 1.2f, 0.4f, 2.f, 5.f, 0.f);
		TestTrue(TEXT("mist/spume unchanged"), Q.L == M.Length && Q.W == M.Width && Q.A == M.Alpha && Q.G == M.Grain);
	}
	// Off is the classic quad (the switch is read by the draw loop; Polish itself is only called when on).
	return true;
}

#endif
