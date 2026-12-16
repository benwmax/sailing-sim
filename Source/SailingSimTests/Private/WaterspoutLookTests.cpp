// The waterspout's first stages and decay as drawn (WaterspoutLook.h, docs/waterspouts/ "First stages and decay"): a stub
// under the cloud and a low smoke on the water while it forms, with clear air between; a dark patch and spiral bands on the
// water (roughness only); a decay spread over the last 40% of the life that thins, leans and S-bends the rope, kills the
// spray first and draws the foot up into the cloud (or opens a gap). The air the boats feel is FWaterspout's, untouched.
#include "Misc/AutomationTest.h"
#include "Waterspout.h"
#include "WaterspoutLook.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace WaterspoutLookTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	// The spout the launch arg makes for stills (middling draws): 660 s, 8.5 m core, 29 m/s, drifting 6 m/s, base 629 m.
	FWaterspout Middling()
	{
		const double U[6] = { 0.5, 0.5, 0.5, 0.5, 0.5, 0.0 };
		FWaterspout S = FWaterspoutSpawner::Make(0.0, 0.0, 0.0, 1.0, 0.0, 629.0, U);
		S.WanderM = 0.0;
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookFormingTest, "SailingSim.Visual.WaterspoutLook.Forming", WaterspoutLookTestsLocal::Flags)
bool FSailingWaterspoutLookFormingTest::RunTest(const FString&)
{
	using namespace WaterspoutLookTestsLocal;
	const FWaterspout S = Middling();
	const FWaterspoutLook L;
	const double Life = S.LifeSeconds;
	const double DarkEnd = FWaterspout::kSpiralAt * Life - 1.0, SpiralEnd = FWaterspout::kSprayAt * Life - 1.0;
	// The stub: hanging under the base from the dark spot, 16% of it by the spiral, about 40% by the spray ring.
	TestTrue(TEXT("A stub hangs by the end of the dark spot (about 16% of the base)"), FMath::Abs(SpoutLook::StubLength(S, L, DarkEnd) - 0.16) < 0.01);
	TestTrue(TEXT("... about 40% by the end of the spiral"), FMath::Abs(SpoutLook::StubLength(S, L, SpiralEnd) - 0.4) < 0.02);
	TestTrue(TEXT("The drawn tip is the stub's"), FMath::Abs(SpoutLook::TipS(S, L, DarkEnd) - (1.0 - SpoutLook::StubLength(S, L, DarkEnd))) < 0.01);
	TestTrue(TEXT("The stub is seen (solid a little above its tip)"), SpoutLook::OpacityAt(S, L, SpoutLook::TipS(S, L, DarkEnd) + 0.04, DarkEnd) > 0.5);
	TestTrue(TEXT("It tapers: narrower near its tip than at the base"),
		SpoutLook::RadiusAt(S, L, SpoutLook::TipS(S, L, DarkEnd) + 0.01, DarkEnd) < 0.5 * SpoutLook::RadiusAt(S, L, 0.99, DarkEnd));
	TestTrue(TEXT("Clear air between the stub and the water"), SpoutLook::OpacityAt(S, L, 0.3, SpiralEnd) == 0.0);
	// The smoke on the water: low, 30 to 50 m across, growing into the spray ring.
	// (Read late in the spiral, before the spray ring starts to gather it in.)
	double Str = 0.0, R = 0.0, H = 0.0;
	SpoutLook::Skirt(S, L, 0.13 * Life, Str, R, H);
	AddInfo(FString::Printf(TEXT("Smoke late in the spiral: %.2f, %.0f m across, %.1f m high"), Str, 2.0 * R, H));
	TestTrue(TEXT("Smoke on the water through the spiral"), Str > 0.2 && Str < 0.6);
	TestTrue(TEXT("... 2 to 5 m high"), H >= 2.0 && H <= 5.0);
	TestTrue(TEXT("... 30 to 50 m across"), 2.0 * R >= 30.0 && 2.0 * R <= 50.0);
	SpoutLook::Skirt(S, L, 0.5 * Life, Str, R, H);
	TestTrue(TEXT("Main's spray ring when mature (8 to 20 m high)"), Str > 0.99 && H >= 8.0 && H <= 20.0);
	// Mature: main's picture (touched down, solid, as wide as main's).
	TestTrue(TEXT("Touched down when mature"), SpoutLook::TipS(S, L, 0.45 * Life) < 0.03);
	TestTrue(TEXT("Mature width as main's"), FMath::Abs(SpoutLook::RadiusAt(S, L, 0.5, 0.45 * Life) - S.FunnelRadiusAt(0.5, 0.45 * Life)) < 0.05);
	TestTrue(TEXT("Mature opacity as main's"), FMath::Abs(SpoutLook::OpacityAt(S, L, 0.5, 0.45 * Life) - S.FunnelOpacityAt(0.5, 0.45 * Life)) < 0.05);
	// No pops: the tip, the skirt and the funnel's opacity (its mean over the height: a single height jumps as the tip
	// sweeps past it) move by little from one half second to the next.
	auto MeanOpacity = [&](double T)
	{
		double Sum = 0.0;
		for (int32 K = 0; K < 100; ++K) Sum += SpoutLook::OpacityAt(S, L, (K + 0.5) / 100.0, T);
		return Sum / 100.0;
	};
	double LastTip = SpoutLook::TipS(S, L, 0.0), LastStr = 0.0, LastA = 0.0;
	double WorstTip = 0.0, WorstStr = 0.0, WorstA = 0.0;
	for (double T = 0.5; T < Life; T += 0.5)
	{
		const double Tip = SpoutLook::TipS(S, L, T), A = MeanOpacity(T);
		SpoutLook::Skirt(S, L, T, Str, R, H);
		WorstTip = FMath::Max(WorstTip, FMath::Abs(Tip - LastTip));
		WorstStr = FMath::Max(WorstStr, FMath::Abs(Str - LastStr));
		WorstA = FMath::Max(WorstA, FMath::Abs(A - LastA));
		LastTip = Tip;
		LastStr = Str;
		LastA = A;
	}
	AddInfo(FString::Printf(TEXT("Largest step in half a second: tip %.3f, skirt %.3f, mean opacity %.3f"), WorstTip, WorstStr, WorstA));
	TestTrue(TEXT("No pops between stages"), WorstTip < 0.05 && WorstStr < 0.08 && WorstA < 0.03);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookDecayTest, "SailingSim.Visual.WaterspoutLook.Decay", WaterspoutLookTestsLocal::Flags)
bool FSailingWaterspoutLookDecayTest::RunTest(const FString&)
{
	using namespace WaterspoutLookTestsLocal;
	const FWaterspout S = Middling();
	FWaterspoutLook L;
	const double Life = S.LifeSeconds;
	const double Mature = SpoutLook::RadiusAt(S, L, 0.5, 0.5 * Life);
	auto LeanDeg = [&](double T)
	{
		const Vec3 Top = SpoutLook::AxisOffsetAt(S, L, 1.0, T);
		return FMath::RadiansToDegrees(FMath::Atan2(FMath::Sqrt(Top.X * Top.X + Top.Y * Top.Y), S.CloudBaseM));
	};
	AddInfo(FString::Printf(TEXT("Lean: mature %.1f, at 0.8 %.1f, at the end %.1f deg; width at 0.85 %.2f of mature"), LeanDeg(0.5 * Life),
		LeanDeg(0.8 * Life), LeanDeg(0.999 * Life), SpoutLook::RadiusAt(S, L, 0.5, 0.85 * Life) / Mature));
	// Spread over the last 40%: moving from 0.6, clearly dying by 0.8 (the Mac's 560 s still was 0.85: alike on main).
	TestTrue(TEXT("Unchanged before 0.6 of its life"), FMath::Abs(SpoutLook::RadiusAt(S, L, 0.5, 0.59 * Life) - Mature) < 0.01);
	TestTrue(TEXT("Thinner by 0.8"), SpoutLook::RadiusAt(S, L, 0.5, 0.8 * Life) < 0.8 * Mature);
	TestTrue(TEXT("Thin at the end (DecayWidth)"), SpoutLook::RadiusAt(S, L, 0.5, 0.999 * Life) < 0.45 * Mature);
	TestTrue(TEXT("Leaning 25 to 35 deg at the end"), LeanDeg(0.999 * Life) > 25.0 && LeanDeg(0.999 * Life) < 35.0);
	TestTrue(TEXT("Leaning more than mature by 0.8"), LeanDeg(0.8 * Life) > LeanDeg(0.5 * Life) + 8.0);
	// The S-bend: the lower part swung off the plain lean (the same look without the bend), the top where it was.
	const double T9 = 0.95 * Life;
	FWaterspoutLook Straight = L;
	Straight.DecayBend = 0.0;
	const Vec3 Q = SpoutLook::AxisOffsetAt(S, L, 0.25, T9), Q0 = SpoutLook::AxisOffsetAt(S, Straight, 0.25, T9);
	const Vec3 Top = SpoutLook::AxisOffsetAt(S, L, 1.0, T9), Top0 = SpoutLook::AxisOffsetAt(S, Straight, 1.0, T9);
	TestTrue(TEXT("An S-bend: the lower part swung off the plain lean"), FMath::Sqrt(FMath::Square(Q.X - Q0.X) + FMath::Square(Q.Y - Q0.Y)) > 20.0);
	TestTrue(TEXT("... the top where it was"), FMath::Abs(Top.X - Top0.X) < 1.0 && FMath::Abs(Top.Y - Top0.Y) < 1.0);
	// The spray dies first, the foot draws up last.
	double Str = 0.0, R = 0.0, H = 0.0;
	SpoutLook::Skirt(S, L, 0.87 * Life, Str, R, H);
	TestTrue(TEXT("Spray gone at 0.87"), Str < 0.01);
	TestTrue(TEXT("... while the funnel still reaches the water"), SpoutLook::TipS(S, L, 0.87 * Life) < 0.1 && SpoutLook::OpacityAt(S, L, 0.2, 0.87 * Life) > 0.1);
	TestTrue(TEXT("The foot draws up into the cloud at the end"), SpoutLook::TipS(S, L, 0.97 * Life) > 0.7);
	// The gap mode: the foot stays down and the middle breaks.
	L.EndMode = 1;
	TestTrue(TEXT("Gap mode: the foot stays"), SpoutLook::TipS(S, L, 0.97 * Life) < 0.1);
	TestTrue(TEXT("... a gap at mid height"), SpoutLook::OpacityAt(S, L, 0.45, 0.97 * Life) < 0.02);
	TestTrue(TEXT("... with funnel below it"), SpoutLook::OpacityAt(S, L, 0.08, 0.97 * Life) > 0.02);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookMarksTest, "SailingSim.Visual.WaterspoutLook.Marks", WaterspoutLookTestsLocal::Flags)
bool FSailingWaterspoutLookMarksTest::RunTest(const FString&)
{
	using namespace WaterspoutLookTestsLocal;
	const FWaterspout S = Middling();
	const FWaterspoutLook L;
	const double Life = S.LifeSeconds;
	const double TDark = 0.05 * Life, TSpiral = 0.13 * Life;
	const Vec3 Foot = S.FootAt(TDark);
	// The dark spot: rough water in a ragged patch, calmer in the middle, nothing past it.
	const FSpoutMark Centre = SpoutLook::MarkAt(S, L, Foot.X, Foot.Y, TDark);
	const FSpoutMark Ring = SpoutLook::MarkAt(S, L, Foot.X + 45.0, Foot.Y, TDark);
	const FSpoutMark Out = SpoutLook::MarkAt(S, L, Foot.X + 130.0, Foot.Y, TDark);
	TestTrue(TEXT("A calm pale centre"), Centre.Calm > 0.4 && Centre.Add < 0.1);
	TestTrue(TEXT("Rough water round it"), Ring.Add > 4.0);
	TestTrue(TEXT("Nothing past the patch"), Out.Add == 0.0 && Out.Calm == 0.0);
	// The spiral: light and dark bands round a circle, at least three wind-map cells (37.5 m) wide along it.
	const Vec3 F2 = S.FootAt(TSpiral);
	double Lo = 1e9, Hi = -1e9;
	int32 Changes = 0;
	bool bWasHigh = false;
	const int32 N = 360;
	const double Rad = 60.0;
	for (int32 K = 0; K <= N; ++K)
	{
		const double A = 2.0 * PI * K / N;
		const double V = SpoutLook::MarkAt(S, L, F2.X + Rad * FMath::Cos(A), F2.Y + Rad * FMath::Sin(A), TSpiral).Add;
		Lo = FMath::Min(Lo, V);
		Hi = FMath::Max(Hi, V);
	}
	const double Mid = 0.5 * (Lo + Hi);
	for (int32 K = 0; K <= N; ++K)
	{
		const double A = 2.0 * PI * K / N;
		const bool bHigh = SpoutLook::MarkAt(S, L, F2.X + Rad * FMath::Cos(A), F2.Y + Rad * FMath::Sin(A), TSpiral).Add > Mid;
		if (K > 0 && bHigh != bWasHigh) ++Changes;
		bWasHigh = bHigh;
	}
	AddInfo(FString::Printf(TEXT("Spiral at 60 m: %.1f to %.1f m/s, %d band edges round the circle"), Lo, Hi, Changes));
	TestTrue(TEXT("Bands of different roughness"), Hi - Lo > 2.0);
	TestTrue(TEXT("Two or three arms: 4 to 6 band edges (each band over 37.5 m along the circle)"), Changes >= 4 && Changes <= 6);
	// They turn with the spin.
	const double A0 = SpoutLook::MarkAt(S, L, F2.X + Rad, F2.Y, TSpiral).Add;
	const Vec3 F3 = S.FootAt(TSpiral + 15.0);
	const double A1 = SpoutLook::MarkAt(S, L, F3.X + Rad, F3.Y, TSpiral + 15.0).Add;
	TestTrue(TEXT("The bands turn"), FMath::Abs(A1 - A0) > 0.3);
	// Gone by the spray ring's middle, and never on a mature spout.
	TestTrue(TEXT("Gone when mature"), SpoutLook::MarkWeight(S, 0.3 * Life) == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookBelowTest, "SailingSim.Visual.WaterspoutLook.Below", WaterspoutLookTestsLocal::Flags)
bool FSailingWaterspoutLookBelowTest::RunTest(const FString&)
{
	using namespace WaterspoutLookTestsLocal;
	// Seen from below: level views unchanged (the weight is 0 under BelowFromDeg), the defaults change nothing at all, and
	// with the melt on the stub fades into the cloud over more of its length.
	const FWaterspout S = Middling();
	FWaterspoutLook L;
	TestTrue(TEXT("No weight on a level view"), SpoutLook::BelowWeight(L, 10.0) == 0.0);
	TestTrue(TEXT("Full weight looking well up"), SpoutLook::BelowWeight(L, 35.0) > 0.999);
	const double T = 0.07 * S.LifeSeconds;
	const double Tip = SpoutLook::TipS(S, L, T);
	const double Near = Tip + 0.8 * (1.0 - Tip);
	TestTrue(TEXT("The defaults change nothing from below"), FMath::Abs(SpoutLook::OpacityAt(S, L, Near, T, 1.0) - SpoutLook::OpacityAt(S, L, Near, T, 0.0)) < 1e-9);
	L.BelowMelt = 1.0;
	TestTrue(TEXT("Nothing changes at weight 0 with the melt on"), FMath::Abs(SpoutLook::OpacityAt(S, L, Near, T, 0.0) - SpoutLook::OpacityAt(S, FWaterspoutLook(), Near, T, 0.0)) < 1e-9);
	TestTrue(TEXT("Melting into the cloud from below"), SpoutLook::OpacityAt(S, L, Near, T, 1.0) < 0.8 * SpoutLook::OpacityAt(S, L, Near, T, 0.0));
	TestTrue(TEXT("... gone at the base"), SpoutLook::OpacityAt(S, L, 0.999, T, 1.0) < 0.01);
	// BelowKeepMature (R4): the forming stub still melts, the mature column from below is as without the melt.
	FWaterspoutLook K = L;
	K.BelowKeepMature = 1.0;
	TestTrue(TEXT("Keep: the forming stub melts as before"), FMath::Abs(SpoutLook::OpacityAt(S, K, Near, T, 1.0) - SpoutLook::OpacityAt(S, L, Near, T, 1.0)) < 1e-9);
	const double TM = 0.45 * S.LifeSeconds;
	TestTrue(TEXT("Keep: the mature cap melts into cloud"), SpoutLook::OpacityAt(S, K, 0.999, TM, 1.0) < 0.01);
	FWaterspoutLook NoMelt = L;
	NoMelt.BelowMelt = 0.0;
	for (double Sh : { 0.2, 0.5, 0.8 })
	{
		TestTrue(TEXT("Keep: the mature column keeps its body from below"), FMath::Abs(SpoutLook::OpacityAt(S, K, Sh, TM, 1.0) - SpoutLook::OpacityAt(S, NoMelt, Sh, TM, 1.0)) < 1e-9);
	}
	TestTrue(TEXT("Without keep the mature column melts from below"), SpoutLook::OpacityAt(S, L, 0.8, TM, 1.0) < 0.8 * SpoutLook::OpacityAt(S, K, 0.8, TM, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookArgsTest, "SailingSim.Visual.WaterspoutLook.Args", WaterspoutLookTestsLocal::Flags)
bool FSailingWaterspoutLookArgsTest::RunTest(const FString&)
{
	FWaterspoutLook L;
	int Rejected = 0;
	L.Parse("EndMode=1, decayleandeg = 20,DecayFrom=0.5,Bogus=2,Arms=x", Rejected);
	TestEqual(TEXT("Mode read"), L.EndMode, 1);
	TestTrue(TEXT("Case and spaces ignored"), FMath::Abs(L.DecayLeanDeg - 20.0) < 1e-9);
	TestTrue(TEXT("A share read"), FMath::Abs(L.DecayFrom - 0.5) < 1e-9);
	TestEqual(TEXT("Unknown keys and bad numbers counted"), Rejected, 2);
	TestEqual(TEXT("A bad number leaves the default"), L.Arms, 3);
	FWaterspoutLook Odd;
	Rejected = 0;
	Odd.Parse("DecayFrom=0.9,EndFrom=0.5,SprayEnd=0.2", Rejected);
	TestTrue(TEXT("Shares kept in order"), Odd.EndFrom >= Odd.DecayFrom && Odd.SprayFrom < Odd.SprayEnd);
	FWaterspoutLook Bad;
	Rejected = 0;
	Bad.Parse("SmokeFrom=0.08,EndMode=5", Rejected);
	TestTrue(TEXT("The smoke starts before the spiral (no 0/0 ramp)"), Bad.SmokeFrom < FWaterspout::kSpiralAt);
	TestEqual(TEXT("End mode held to 0 or 1"), Bad.EndMode, 1);
	return true;
}

#endif
