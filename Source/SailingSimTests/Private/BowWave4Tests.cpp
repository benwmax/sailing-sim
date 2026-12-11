#include "Misc/AutomationTest.h"
#include "WakeGrid.h"
#include "BoatModel.h"
#include "BowWave4.h"

#if WITH_DEV_AUTOMATION_TESTS

// Bow wave 4 (docs/bow-wave-4/): each hull's own wake limits (the frigate's), the white water between a multihull's hulls,
// a foiler's strut spray and the bow wave's peeling sheet. The grid bounds here are first guesses: if the Mac's run
// disagrees, set them to the measured numbers (the README lists what each holds).
namespace BowWave4TestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** Sails her straight north at Speed for Seconds on a 256-cell grid, every hull, with her limits (and her tunnel when
	 *  bTunnel), and returns the grid. */
	void Sail(FWakeGrid& Grid, const Sailing::FBoatConfig& Config, float Speed, float Seconds, bool bOwnLimits, bool bTunnel, TArray<FWakeGrid::FHull>& OutHulls)
	{
		const Sailing::FBoatModel Model(Config);
		float Length = 0.f;
		for (const Sailing::FHullShape& S : Config.Hulls) Length = FMath::Max(Length, float(S.BowX - S.SternX));
		Grid.Init(256, FWakeGrid::CellFor(256, 0.25f, Length));
		Grid.bTunnelFoam = bTunnel;
		const FWakeGrid::FLimits Limits = bOwnLimits ? FWakeGrid::LimitsFor(float(Config.WaterlineLength)) : FWakeGrid::FLimits();
		float X0 = 0.f, X1 = 0.f, Y0 = 0.f, Y1 = 0.f;
		const bool bHasTunnel = FWakeGrid::TunnelFor(Config.Hulls, X0, X1, Y0, Y1);
		OutHulls.Reset();
		for (const Sailing::FHullShape& S : Config.Hulls)
		{
			FWakeGrid::FHull H;
			H.Shape = &S;
			H.CanoeDepth = float(Model.HullDepth());
			H.Speed = Speed;
			H.MaxDepth = Limits.MaxDepth;
			H.MaxHeight = Limits.MaxHeight;
			H.BowFoamFroude = Limits.BowFoamFroude;
			if (bHasTunnel && OutHulls.Num() == 0) { H.TunnelX0 = X0; H.TunnelX1 = X1; H.TunnelY0 = Y0; H.TunnelY1 = Y1; }
			OutHulls.Add(H);
		}
		const float Dt = 1.f / 60.f;
		for (int32 I = 0; I < int32(Seconds * 60.f); ++I)
		{
			for (FWakeGrid::FHull& H : OutHulls) H.Position.X += Speed * Dt;
			Grid.Follow(OutHulls[0].Position);
			Grid.Step(Dt, OutHulls);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowWave4LimitsTest, "SailingSim.Visual.BowWave4Limits", BowWave4TestsLocal::Flags)
bool FBowWave4LimitsTest::RunTest(const FString&)
{
	using namespace Sailing;
	// Every boat but the frigate keeps the old limits exactly (the J/22, Bluebonnet's 26 m and the maxi's 29.6 m waterlines).
	for (const EBoatType Type : { EBoatType::J22, EBoatType::Hobie16, EBoatType::Bluebonnet, EBoatType::Maxi, EBoatType::Moth })
	{
		const FWakeGrid::FLimits L = FWakeGrid::LimitsFor(float(FBoatConfig::Make(Type).WaterlineLength));
		TestTrue(FString::Printf(TEXT("%hs keeps the old limits (%.2f %.2f %.2f)"), BoatTypeName(Type), L.MaxDepth, L.MaxHeight, L.BowFoamFroude),
			L.MaxDepth == 2.3f && L.MaxHeight == 0.6f && L.BowFoamFroude == 0.3f);
	}
	const FWakeGrid::FLimits F = FWakeGrid::LimitsFor(float(FBoatConfig::Make(EBoatType::Commonwealth).WaterlineLength));
	AddInfo(FString::Printf(TEXT("frigate: depth %.2f m, height %.2f m, spills from Fr %.3f"), F.MaxDepth, F.MaxHeight, F.BowFoamFroude));
	TestTrue(TEXT("the frigate counts more of her draft"), F.MaxDepth > 2.9f && F.MaxDepth < 3.2f);
	TestTrue(TEXT("and stands higher"), F.MaxHeight > 0.9f && F.MaxHeight < 1.f);
	TestTrue(TEXT("her bluff bow spills at 6 kn"), F.BowFoamFroude < 0.15f);
	// The spill share is bow wave 2's for a fine bow.
	for (float Fr = 0.f; Fr < 0.6f; Fr += 0.01f)
	{
		const float Old = Fr > 0.3f ? FMath::SmoothStep(0.3f, 0.42f, Fr) : 0.f;
		if (!FMath::IsNearlyEqual(FWakeGrid::BowFoamShare(Fr, 0.3f), Old, 1e-6f)) { AddError(FString::Printf(TEXT("spill share differs at Fr %.2f"), Fr)); break; }
	}
	// The tunnel: a catamaran has one between her hulls, a monohull none.
	float X0 = 0.f, X1 = 0.f, Y0 = 0.f, Y1 = 0.f;
	TestFalse(TEXT("no tunnel under a J/22"), FWakeGrid::TunnelFor(FBoatConfig().Hulls, X0, X1, Y0, Y1));
	TestTrue(TEXT("a Hobie 16 has one"), FWakeGrid::TunnelFor(FBoatConfig::Make(EBoatType::Hobie16).Hulls, X0, X1, Y0, Y1));
	AddInfo(FString::Printf(TEXT("Hobie 16 tunnel x %.2f..%.2f, y %.2f..%.2f"), X0, X1, Y0, Y1));
	TestTrue(TEXT("between her hulls"), Y0 < 0.f && Y1 > 0.f && Y1 - Y0 > 1.f && X1 > X0 + 3.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowWave4TunnelTest, "SailingSim.Visual.BowWave4Tunnel", BowWave4TestsLocal::Flags)
bool FBowWave4TunnelTest::RunTest(const FString&)
{
	using namespace Sailing;
	// A Hobie 16 at 12 kn: white water between her hulls with the tunnel on, more than without it. Offline: mean 0.24
	// (patches to 0.93) with it, 0 without.
	const FBoatConfig Config = FBoatConfig::Make(EBoatType::Hobie16);
	auto TunnelFoam = [&](bool bTunnel)
	{
		FWakeGrid Grid;
		TArray<FWakeGrid::FHull> Hulls;
		BowWave4TestsLocal::Sail(Grid, Config, 6.f, 8.f, true, bTunnel, Hulls);
		FWakeGrid::FHull Probe = Hulls[0];
		float X0 = 0.f, X1 = 0.f, Y0 = 0.f, Y1 = 0.f;
		FWakeGrid::TunnelFor(Config.Hulls, X0, X1, Y0, Y1);
		Probe.TunnelX0 = X0; Probe.TunnelX1 = X1; Probe.TunnelY0 = Y0; Probe.TunnelY1 = Y1;
		double Sum = 0.0;
		int32 Cells = 0;
		const int32 N = Grid.Size();
		for (int32 R = 0; R < N; ++R)
			for (int32 C = 0; C < N; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize());
				if (Grid.TunnelAt(Probe, P) < 0.5f) continue;
				Sum += Grid.Foam()[R * N + C];
				++Cells;
			}
		return Cells > 0 ? float(Sum / Cells) : 0.f;
	};
	const float On = TunnelFoam(true), Off = TunnelFoam(false);
	AddInfo(FString::Printf(TEXT("Hobie 16 at 12 kn: mean foam between her hulls %.3f with the tunnel, %.3f without"), On, Off));
	TestTrue(TEXT("white water between her hulls"), On > Off + 0.05f);
	TestTrue(TEXT("not a solid white sheet"), On < 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowWave4FrigateTest, "SailingSim.Visual.BowWave4Frigate", BowWave4TestsLocal::Flags)
bool FBowWave4FrigateTest::RunTest(const FString&)
{
	using namespace Sailing;
	// The frigate at 8 kn: with her own limits a bone in her teeth (white beside her bow), none at the old ones (she was
	// under the old spill point); the surface stays inside her limit, and her sides are not one white sheet. Offline (the
	// grid built with clang against a stand-in for the engine types): bow foam 1.00 (old limits 0.00), highest 0.95 m, white
	// share beside her 0.14; at 6 kn 0.07.
	const FBoatConfig Config = FBoatConfig::Make(EBoatType::Commonwealth);
	const FHullShape& Hull = Config.Hulls[0];
	struct FOut { float BowFoam = 0.f; float Highest = 0.f; float SideWhite = 0.f; };
	auto Run = [&](bool bOwn)
	{
		FWakeGrid Grid;
		TArray<FWakeGrid::FHull> Hulls;
		BowWave4TestsLocal::Sail(Grid, Config, 4.1f, 20.f, bOwn, true, Hulls);
		FOut Out;
		const int32 N = Grid.Size();
		int32 Side = 0, White = 0;
		for (int32 R = 0; R < N; ++R)
			for (int32 C = 0; C < N; ++C)
			{
				const int32 I = R * N + C;
				Out.Highest = FMath::Max(Out.Highest, FMath::Abs(Grid.Heights()[I]));
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize()) - Hulls[0].Position;
				// Open water within 10 m of her side (her half beam where the cell is).
				const double Along = FMath::Clamp(P.X, Hull.SternX, Hull.BowX);
				const float Off = float(FMath::Abs(P.Y) - FMath::Max(Hull.DeckHalfBeam(Along), 0.0));
				if (Off < 0.f || Off > 10.f) continue;
				if (P.X > Hull.BowX - 8.0 && P.X < Hull.BowX + 1.0) Out.BowFoam = FMath::Max(Out.BowFoam, Grid.Foam()[I]);
				if (P.X > Hull.SternX && P.X < Hull.BowX) { ++Side; if (Grid.Foam()[I] > 0.5f) ++White; }
			}
		Out.SideWhite = Side > 0 ? float(White) / Side : 0.f;
		return Out;
	};
	const FOut Own = Run(true), Old = Run(false);
	AddInfo(FString::Printf(TEXT("frigate 8 kn: bow foam %.2f (old limits %.2f), highest %.2f m, white share beside her %.2f"), Own.BowFoam, Old.BowFoam, Own.Highest, Own.SideWhite));
	TestTrue(TEXT("a bone in her teeth"), Own.BowFoam > 0.3f && Own.BowFoam > Old.BowFoam + 0.1f);
	TestTrue(TEXT("inside her own height limit"), Own.Highest <= FWakeGrid::LimitsFor(float(Config.WaterlineLength)).MaxHeight + 1e-4f);
	TestTrue(TEXT("not a white sheet down her sides"), Own.SideWhite < 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowWave4StrutTest, "SailingSim.Visual.BowWave4Struts", BowWave4TestsLocal::Flags)
bool FBowWave4StrutTest::RunTest(const FString&)
{
	using namespace Sailing;
	// The Moth's struts: the crossing, the spray by speed and the grid's streak.
	Vec3 Cut;
	TestTrue(TEXT("a strut through the sea cuts it"), StrutCrossing(Vec3(1, 2, 0.6), Vec3(1, 2, -0.9), 0.1, 0.1, Cut) && FMath::IsNearlyEqual(Cut.Z, 0.1, 1e-9));
	TestFalse(TEXT("a strut clear of the sea does not"), StrutCrossing(Vec3(0, 0, 0.6), Vec3(0, 0, 0.2), 0.0, 0.0, Cut));
	TestTrue(TEXT("no spray at 4 kn"), StrutSprayFor(2.0, 1.0).Total() == 0.0);
	const FStrutSpray Slow = StrutSprayFor(5.0, 1.0), Fast = StrutSprayFor(9.0, 1.0);
	TestTrue(TEXT("more and higher spray faster"), Fast.Total() > Slow.Total() && Fast.UpMax > Slow.UpMax);
	TestTrue(TEXT("a tail under a metre"), Fast.UpMax * Fast.UpMax / (2.0 * 9.81) < 1.0);
	TestTrue(TEXT("no streak when slow"), !StrutKickFor(1.5).bKick && StrutKickFor(7.0).bKick);
	// The Moth has her two lifting foils and, flying, each strut cuts the sea (body z 0 to the foil).
	const FBoatConfig Moth = FBoatConfig::Make(EBoatType::Moth);
	TestTrue(TEXT("the Moth has lifting foils"), Moth.LiftingFoils.size() == 2);
	for (const FLiftingFoilDef& F : Moth.LiftingFoils) TestTrue(TEXT("each foil under her bottom"), F.Params.Center.Z < -0.3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowWave4PeelTest, "SailingSim.Visual.BowWave4Peel", BowWave4TestsLocal::Flags)
bool FBowWave4PeelTest::RunTest(const FString&)
{
	using namespace Sailing;
	// The peeling sheet: none under hull speed, full past it, and its tongue overhangs and ends clear of the sea.
	TestTrue(TEXT("no peel at 6 kn in a J/22"), BowPeelFor(0.35, 0.0) == 0.0);
	TestTrue(TEXT("full past Fr 0.55"), BowPeelFor(0.6, 0.0) == 1.0);
	TestTrue(TEXT("a slam peels it"), BowPeelFor(0.2, 1.0) > 0.5);
	double MaxReach = 0.0, MinHeight = 1e9, EndReach = 0.0, EndHeight = 0.0;
	for (int32 I = 0; I <= 100; ++I)
	{
		double R = 0.0, H = 0.0;
		PeelSection(I / 100.0, 0.3, 0.2, 0.3, 1.0, R, H);
		MaxReach = FMath::Max(MaxReach, R);
		MinHeight = FMath::Min(MinHeight, H);
		EndReach = R;
		EndHeight = H;
	}
	AddInfo(FString::Printf(TEXT("tongue: out to %.3f m, tip at %.3f m out and %.3f m up (shoulder 0.30 m)"), MaxReach, EndReach, EndHeight));
	TestTrue(TEXT("it overhangs (the tip curls back under)"), EndReach < MaxReach - 0.02);
	TestTrue(TEXT("its tip hangs clear of the sea"), MinHeight > 0.05 && EndHeight > 0.05);
	TestTrue(TEXT("it reaches out past the shoulder"), MaxReach > 0.35);
	return true;
}

#endif
