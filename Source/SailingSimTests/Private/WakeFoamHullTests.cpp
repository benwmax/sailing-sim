#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "WakeGrid.h"

#if WITH_DEV_AUTOMATION_TESTS

// docs/wake-foam-hull/: a J/22 at 5 kn with the wake foam spread. The white just astern of her transom stays as strong as
// without the spread (the spread drained it into her bottom before), it still opens out wider behind her, and the spread
// still makes no white of its own.
namespace WakeFoamHullTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	struct FWake { double Contact = 0.0, Behind = 0.0, Wide = 0.0, Sum = 0.0; };
	// Drawn: M_WaterV4 draws the spread white as cover, sqrt (WakeFoamCover 1), the old foam as it is (0).
	FWake Sail(bool bSpread, bool bContact)
	{
		const Sailing::FBoatConfig Config;
		const Sailing::FBoatModel Model(Config);
		const Sailing::FHullShape& Shape = Config.Hulls[0];
		FWakeGrid Grid;
		Grid.Init(256, 0.25f);
		Grid.bFoamSpread = bSpread;
		Grid.bFoamHullContact = bContact;
		const float Speed = 2.6f;
		FWakeGrid::FHull Hull;
		Hull.Shape = &Shape;
		Hull.CanoeDepth = float(Model.HullDepth());
		Hull.Speed = Speed;
		Hull.Position = FVector2D(0.0, 0.0);
		TArray<FWakeGrid::FHull> Hulls = { Hull };
		const float Dt = FWakeGrid::kStepSeconds;
		for (int32 I = 0; I < 12 * 30; ++I)
		{
			Hulls[0].Position.X += Speed * Dt;
			Grid.Follow(Hulls[0].Position);
			Grid.Step(Dt, Hulls);
		}
		FWake W;
		auto Drawn = [bSpread](float F) { return bSpread ? FMath::Sqrt(FMath::Max(F, 0.f)) : double(F); };
		const FVector2D Stern = Hulls[0].Position + FVector2D(Shape.SternX, 0.0);
		int32 Nc = 0, Nb = 0;
		for (double X = 0.1; X <= 1.5; X += 0.1)
			for (double Y = -0.3; Y <= 0.3; Y += 0.1) { W.Contact += Drawn(Grid.FoamAt(Stern - FVector2D(X, -Y))); ++Nc; }
		for (double X = 1.5; X <= 6.0; X += 0.25)
			for (double Y = -0.3; Y <= 0.3; Y += 0.1) { W.Behind += Drawn(Grid.FoamAt(Stern - FVector2D(X, -Y))); ++Nb; }
		W.Contact /= Nc; W.Behind /= Nb;
		// How wide the white is 4 to 8 m astern (over 0.05).
		for (double X = 4.0; X <= 8.0; X += 0.5)
		{
			double Lo = 0.0, Hi = 0.0;
			for (double Y = -3.0; Y <= 3.0; Y += 0.05)
				if (Grid.FoamAt(Stern - FVector2D(X, -Y)) > 0.05) { Lo = FMath::Min(Lo, Y); Hi = FMath::Max(Hi, Y); }
			W.Wide += (Hi - Lo) / 9.0;
		}
		for (float F : Grid.Foam()) W.Sum += F;
		return W;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWakeFoamHullTest, "SailingSim.Visual.WakeFoamHull", WakeFoamHullTestsLocal::Flags)
bool FWakeFoamHullTest::RunTest(const FString&)
{
	using namespace WakeFoamHullTestsLocal;
	const FWake Off = Sail(false, true), First = Sail(true, false), Now = Sail(true, true);
	for (const TPair<const TCHAR*, FWake>& P : { TPair<const TCHAR*, FWake>(TEXT("no spread"), Off), TPair<const TCHAR*, FWake>(TEXT("first spread"), First), TPair<const TCHAR*, FWake>(TEXT("spread at the hull"), Now) })
		AddInfo(FString::Printf(TEXT("%s: drawn at the transom %.3f, 1.5-6 m astern %.3f, width 4-8 m %.2f m, total %.1f"), P.Key, P.Value.Contact, P.Value.Behind, P.Value.Wide, P.Value.Sum));
	TestTrue(TEXT("White at her transom to begin with"), Off.Contact > 0.1);
	TestTrue(*FString::Printf(TEXT("The spread at the hull keeps the transom's white as drawn (%.3f against %.3f without the spread)"), Now.Contact, Off.Contact), Now.Contact >= 0.95 * Off.Contact);
	TestTrue(*FString::Printf(TEXT("and more of it than the first spread (%.3f against %.3f)"), Now.Contact, First.Contact), Now.Contact >= First.Contact);
	TestTrue(TEXT("It still opens out wider behind her"), Now.Wide > Off.Wide);
	TestTrue(TEXT("and no wider than the first spread's"), Now.Wide <= First.Wide * 1.15 + 0.1);
	const double LifeGain = FMath::Exp(12.0 * (1.0 / 4.0 - 1.0 / double(FWakeGrid().FoamSpreadLife)));
	TestTrue(*FString::Printf(TEXT("No more white than the longer life and the kept stamp give (%.1f against %.1f x%.2f)"), Now.Sum, Off.Sum, LifeGain), Now.Sum <= 1.15 * LifeGain * Off.Sum);
	return true;
}

#endif
