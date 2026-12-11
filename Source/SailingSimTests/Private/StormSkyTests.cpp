#include "Misc/AutomationTest.h"
#include "StormSky.h"
#include "SailingSettings.h"
#include "Weather.h"
#include "CloudSky.h"

// docs/sky-churn/ (storm plan rank 2): the storm cloud's churn (capped, rigid, gone before the sky cache) and the scud
// cards under its deck (StormSky.h). The shader's own blocks are checked offline by Tools/clouds/check_sky_churn.py.

namespace StormSkyTestsLocal
{
	constexpr EAutomationTestFlags StormSkyFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	Sailing::FWeatherState Storm(double Coverage)
	{
		Sailing::FWeatherState W;
		W.Front.bActive = true;
		W.bSquall = false;
		W.Sky[Sailing::ECloudLayer::Storm].Coverage = Coverage;
		W.Wind.SpeedKnots = 20.0;
		W.CloudDarkness = 0.8;
		return W;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSkyChurnTest, "SailingSim.Visual.SkyChurn", StormSkyTestsLocal::StormSkyFlags)
bool FSailingSkyChurnTest::RunTest(const FString&)
{
	using namespace SailingStormSky;
	// Only a thunderstorm churns: not a fair day, not the gale's squall line (it has no storm layer).
	Sailing::FWeatherState Fair;
	TestEqual(TEXT("A fair day: no churn"), ChurnAmount(Fair), 0.0);
	Sailing::FWeatherState Squall = StormSkyTestsLocal::Storm(1.0);
	Squall.bSquall = true;
	TestEqual(TEXT("A squall line: no churn"), ChurnAmount(Squall), 0.0);
	TestEqual(TEXT("A full storm: full churn"), ChurnAmount(StormSkyTestsLocal::Storm(1.0)), 1.0);
	TestTrue(TEXT("A building storm churns less"), ChurnAmount(StormSkyTestsLocal::Storm(0.2)) < 0.5);

	// The hard cap: whatever is asked, the rise moves at most kChurnMaxSpeedMs and the underside kUnderMaxSpeedMs, and a
	// hitch (a long frame) is stepped as a quarter second at most.
	FChurnClock C;
	C.Advance(1.0 / 60.0, 1000.0, 0.0, 0.0);
	TestTrue(TEXT("The rise is capped"), C.Rise <= kChurnMaxSpeedMs / 60.0 + 1e-9);
	FChurnClock U;
	U.Advance(0.1, 0.0, 300.0, 400.0);
	TestTrue(TEXT("The underside's drift is capped"), FMath::Abs(FMath::Sqrt(U.UnderX * U.UnderX + U.UnderY * U.UnderY) - kUnderMaxSpeedMs * 0.1) < 1e-9);
	TestTrue(TEXT("It keeps its direction"), FMath::Abs(U.UnderY / U.UnderX - 400.0 / 300.0) < 1e-9);
	FChurnClock H;
	H.Advance(5.0, kChurnMaxSpeedMs, 0.0, 0.0);
	TestTrue(TEXT("A 5 s hitch steps a quarter second"), FMath::Abs(H.Rise - 0.25 * kChurnMaxSpeedMs) < 1e-9);
	FChurnClock Back;
	Back.Advance(-1.0, 5.0, 1.0, 1.0);
	TestEqual(TEXT("Never backwards"), Back.Rise, 0.0);
	TestTrue(TEXT("Rise speed is capped for any outflow"), RiseSpeedFor(200.0) <= kChurnMaxSpeedMs && RiseSpeedFor(0.0) >= 2.0);

	// The grain rule: a frame's shift at 30 fps is far under the finest noise footprint the march samples (110 m, and the
	// 50 m Ultra may set).
	TestTrue(TEXT("Under 1% of the footprint a frame at 30 fps"), ShiftPerFrameShare(1000.0, 30.0) < 0.01);
	TestTrue(TEXT("Under 1% of Ultra's 50 m too"), ShiftPerFrameShare(1000.0, 30.0, 50.0) < 0.01);

	// Gone before the sky cache's panorama (the live clouds hand over from 4.5 km; the panorama has no time term).
	TestTrue(TEXT("The churn fades in before it ends"), kChurnNearM < kChurnFarM);
	TestTrue(TEXT("It ends by 4.5 km"), kChurnFarM <= 4500.0);

	// An hour at the cap keeps going forward smoothly (no wrap on the rise).
	FChurnClock Hour;
	double Last = 0.0;
	bool bSmooth = true;
	for (int32 I = 0; I < 3600 * 4; ++I)
	{
		Hour.Advance(0.25, kChurnMaxSpeedMs, 8.0, 0.0);
		bSmooth &= Hour.Rise > Last && Hour.Rise - Last <= 0.25 * kChurnMaxSpeedMs + 1e-6;
		Last = Hour.Rise;
	}
	TestTrue(TEXT("An hour of rise, every step forward and capped"), bSmooth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingScudCardsTest, "SailingSim.Visual.ScudCards", StormSkyTestsLocal::StormSkyFlags)
bool FSailingScudCardsTest::RunTest(const FString&)
{
	using namespace SailingStormSky;
	TestEqual(TEXT("No scud on Low"), ScudCardsFor(ESailingQuality::Low), 0);
	TestEqual(TEXT("8 on Medium"), ScudCardsFor(ESailingQuality::Medium), 8);
	TestEqual(TEXT("24 on High"), ScudCardsFor(ESailingQuality::High), 24);
	TestEqual(TEXT("40 on Ultra"), ScudCardsFor(ESailingQuality::Ultra), 40);

	auto Everywhere = [](double, double) { return 1.0; };
	auto Nowhere = [](double, double) { return 0.0; };
	TArray<FScudCard> Cards;
	for (const int32 N : { 8, 24, 40 })
	{
		PlanScud(1234.0, -5678.0, 0.0, 0.0, N, 520.0, Everywhere, Cards);
		TestTrue(*FString::Printf(TEXT("%d cards: no more than asked"), N), Cards.Num() <= N);
		// The grid holds about N cells in the ring: at least two thirds of them have a card (the rest are at the faded edge).
		TestTrue(*FString::Printf(TEXT("%d cards: the ring is filled (%d)"), N, Cards.Num()), Cards.Num() >= (2 * N) / 3);
		bool bInRing = true, bHeight = true, bSize = true;
		for (const FScudCard& C : Cards)
		{
			bInRing &= FMath::Sqrt(FMath::Square(C.X - 1234.0) + FMath::Square(C.Y + 5678.0)) <= kScudRingM;
			bHeight &= C.Z >= 0.5 * 520.0 - 1e-6 && C.Z <= 0.8 * 520.0 + 1e-6;
			bSize &= C.Width >= 350.0 && C.Width <= 900.0 && C.Height >= 120.0 && C.Height <= 300.0 && C.Width > C.Height;
		}
		TestTrue(TEXT("Every card in the ring"), bInRing);
		TestTrue(TEXT("Every card under the deck, half to four fifths of its base"), bHeight);
		TestTrue(TEXT("Ragged sheets wider than tall"), bSize);
	}
	PlanScud(0.0, 0.0, 0.0, 0.0, 24, 520.0, Nowhere, Cards);
	TestEqual(TEXT("No scud where the weather has none"), Cards.Num(), 0);
	PlanScud(0.0, 0.0, 0.0, 0.0, 0, 520.0, Everywhere, Cards);
	TestEqual(TEXT("No cards asked, none drawn"), Cards.Num(), 0);

	// A card belongs to its cell: as the grid drifts with the wind it moves by exactly the drift, keeping its seed and size,
	// and the cards near the camera stay (they only come and go at the ring's faded edge).
	TArray<FScudCard> A, B;
	PlanScud(0.0, 0.0, 0.0, 0.0, 24, 520.0, Everywhere, A);
	PlanScud(0.0, 0.0, 30.0, -12.0, 24, 520.0, Everywhere, B);
	int32 Kept = 0;
	bool bRigid = true;
	for (const FScudCard& Ca : A)
	{
		const FScudCard* Cb = B.FindByPredicate([&](const FScudCard& X) { return X.CellI == Ca.CellI && X.CellJ == Ca.CellJ; });
		if (!Cb) continue;
		++Kept;
		bRigid &= FMath::Abs(Cb->X - Ca.X - 30.0) < 1e-6 && FMath::Abs(Cb->Y - Ca.Y + 12.0) < 1e-6 && Cb->Seed == Ca.Seed && Cb->Width == Ca.Width;
	}
	TestTrue(TEXT("Cards move with the drift, same seed and size"), bRigid);
	TestTrue(TEXT("Most cards are the same cards a moment later"), Kept >= (3 * A.Num()) / 4);
	// The near ones never drop out between two frames.
	bool bNearKept = true;
	for (const FScudCard& Ca : A)
	{
		if (FMath::Sqrt(Ca.X * Ca.X + Ca.Y * Ca.Y) > 0.6 * kScudRingM) continue;
		bNearKept &= B.ContainsByPredicate([&](const FScudCard& X) { return X.CellI == Ca.CellI && X.CellJ == Ca.CellJ; });
	}
	TestTrue(TEXT("Cards near the camera stay put in the list"), bNearKept);

	// Speeds: the wind at their height, capped; downwind.
	const FVector2D V = ScudVelocity(20.0, 0.0);   // from +X (north): blows toward -X
	TestTrue(TEXT("Downwind"), V.X < 0.0 && FMath::Abs(V.Y) < 1e-9);
	TestTrue(TEXT("Faster than the 10 m wind"), V.Size() > 20.0 * Sailing::kKnot);
	TestTrue(TEXT("Capped in a hurricane"), ScudVelocity(150.0, 90.0).Size() <= kScudMaxSpeedMs + 1e-9);

	// Where: a thunderstorm's under and behind its shelf, not ahead of it; a gale's everywhere under a dark deck.
	TestEqual(TEXT("None 2 km ahead of the shelf"), StormScudAt(2000.0), 0.0);
	TestTrue(TEXT("Full 1 km behind the front"), StormScudAt(-1000.0) > 0.99);
	TestEqual(TEXT("Gone at the storm's back"), StormScudAt(-30000.0), 0.0);
	Sailing::FWeatherState Gale;
	Gale.Wind.SpeedKnots = 35.0;
	Gale.CloudDarkness = 0.8;
	TestTrue(TEXT("A gale under a dark deck: full scud"), GaleScud(Gale) > 0.99);
	Gale.Wind.SpeedKnots = 12.0;
	TestEqual(TEXT("A breeze: none"), GaleScud(Gale), 0.0);
	return true;
}
