#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "BoatModel.h"
#include "HullClip.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags HullClipFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

/**
 * docs/boat-water-clip/: the water's hull clip map holds every boat's hulls (FHullShape::BottomZ, the maxi's sections,
 * both of a catamaran's hulls, a trimaran's amas): the drawn sea at rest drops below the bottom wherever it is inside a
 * hull, and nowhere outside, between the hulls included.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualHullClipTest, "SailingSim.Visual.HullClip", HullClipFlags)
bool FVisualHullClipTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		const FBoatConfig Cfg = FBoatConfig::Make(EBoatType(T));
		const FBoatModel Model(Cfg);
		const double Depth = Model.HullDepth();
		FHullClipMap Map;
		Map.Build(Cfg.Hulls, Depth);
		const FString Name = UTF8_TO_TCHAR(Cfg.Name);
		if (!TestTrue(FString::Printf(TEXT("%s: map built"), *Name), Map.IsBuilt())) continue;
		const double CellX = Map.SizeX / FHullClipMap::Cols, CellY = Map.SizeY / FHullClipMap::Rows;
		int32 Inside = 0, Outside = 0, BadBottom = 0, Wet = 0, Pits = 0;
		double WorstBottom = 0.0, WorstPit = 0.0;
		TArray<int32> HullsSeen;
		HullsSeen.SetNumZeroed(int32(Cfg.Hulls.size()));
		// Half-cell offsets so the samples fall between texel centres (the bilinear filter's worst case).
		for (double X = Map.X0 + 0.37 * CellX; X < Map.X0 + Map.SizeX; X += 1.5 * CellX)
		{
			for (double Y = Map.Y0 + 0.41 * CellY; Y < Map.Y0 + Map.SizeY; Y += 1.5 * CellY)
			{
				// The hull this point is in, and how far inside it is.
				int32 In = -1;
				double Margin = -1e9, Bottom = 0.0;
				for (int32 H = 0; H < int32(Cfg.Hulls.size()); ++H)
				{
					const FHullShape& S = Cfg.Hulls[H];
					const double Stern = S.HasStations() ? S.Stations.front().X : S.SternX;
					const double Bow = S.HasStations() ? S.Stations.back().X : S.BowX;
					const double M = FMath::Min(S.DeckHalfBeam(X) - FMath::Abs(Y - S.CenterY), FMath::Min(X - Stern, Bow - X));
					if (M > Margin) { Margin = M; In = H; Bottom = S.BottomZ(X, Y - S.CenterY, Depth); }
				}
				// The calm sea's surface (Z = 0 in the body frame, upright).
				const double Drop = Map.Drop(X, Y, 0.0, 1.0);
				if (Margin > 2.0 * FMath::Max(CellX, CellY) + 0.05)
				{
					++Inside;
					// A texel can't follow a feature finer than itself (the frigate: her 22 x 11 cm texels across the near-vertical
					// deadwood and the run up to her counter, where the skin drops 2 m in one texel): the allowance grows by the
					// bottom's change across a texel. Small boats' hulls change a centimetre or two per texel.
					const FHullShape& S = Cfg.Hulls[In];
					double Var = 0.0;
					for (const FVector2D& D : { FVector2D(CellX, 0.0), FVector2D(-CellX, 0.0), FVector2D(0.0, CellY), FVector2D(0.0, -CellY) })
					{
						Var = FMath::Max(Var, FMath::Abs(S.BottomZ(X + D.X, Y + D.Y - S.CenterY, Depth) - Bottom));
					}
					// Where the water can reach (the bottom up to 10 cm above the calm sea), the map is the hull.
					const double Err = Bottom < 0.1 ? FMath::Abs(Map.Sample(X, Y).Bottom - Bottom) : 0.0;
					WorstBottom = FMath::Max(WorstBottom, FMath::Max(Err - Var, 0.0));
					BadBottom += Err > 0.03 + Var ? 1 : 0;
					// Where the bottom is under the water, the water must end up under the bottom (5 mm: the filter).
					if (Bottom < -0.02)
					{
						++HullsSeen[In];
						Wet += -Drop > Bottom + 0.005 + Var ? 1 : 0;
					}
				}
				else if (Margin < -FMath::Max(CellX, CellY))
				{
					++Outside;
					Pits += Drop > 1e-4 ? 1 : 0;
					WorstPit = FMath::Max(WorstPit, Drop);
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: samples inside (%d) and outside (%d)"), *Name, Inside, Outside), Inside > 100 && Outside > 100);
		TestEqual(FString::Printf(TEXT("%s: map bottom off the hull by > 3 cm past a texel's own change (worst %.3f m)"), *Name, WorstBottom), BadBottom, 0);
		TestEqual(FString::Printf(TEXT("%s: water left above the bottom inside a hull"), *Name), Wet, 0);
		TestEqual(FString::Printf(TEXT("%s: water dropped outside the hulls (worst %.3f m)"), *Name, WorstPit), Pits, 0);
		for (int32 H = 0; H < HullsSeen.Num(); ++H)
		{
			const FHullShape& S = Cfg.Hulls[H];
			// Every immersed hull is clipped at rest; an ama clear of the water at rest is clipped once she heels it in
			// (water 10 cm above its keel line amidships drops below its bottom).
			if (S.DepthOffset <= 0.0) TestTrue(FString::Printf(TEXT("%s: hull %d clipped"), *Name, H), HullsSeen[H] > 10);
			const double AmidX = S.HasStations() ? 0.5 * (S.Stations.front().X + S.Stations.back().X) : S.MaxBeamX;
			const double KeelZ = S.BottomZ(AmidX, 0.0, Depth);
			// (Past the keel line by no more than the bottom's change across a texel, as inside the hulls above: the rebuilt
			// Hobie 16's deep V rises 7 cm in one 2 cm texel off her keel, so the map's bottom there is the texel's, and the
			// water ends 5 mm over the knife-edge keel line, inside the hull's skin: docs/hobie16-10.)
			double KeelVar = 0.0;
			for (const FVector2D& D : { FVector2D(CellX, 0.0), FVector2D(-CellX, 0.0), FVector2D(0.0, CellY), FVector2D(0.0, -CellY) })
			{
				KeelVar = FMath::Max(KeelVar, FMath::Abs(S.BottomZ(AmidX + D.X, D.Y, Depth) - KeelZ));
			}
			const double KeelWater = KeelZ + 0.1 - Map.Drop(AmidX, S.CenterY, KeelZ + 0.1, 1.0);
			TestTrue(FString::Printf(TEXT("%s: hull %d clipped once immersed (water %.3f m over the keel line, texel %.3f)"), *Name, H, KeelWater - KeelZ, KeelVar),
				KeelWater < KeelZ + FMath::Min(KeelVar, 0.02));
		}
		// Heeled 25 deg: water up to 15 cm above the lee sheer inside the gunwale still drops below the deck.
		const FHullShape& Main = Cfg.Hulls[0];
		const double MidX = Main.HasStations() ? 0.5 * (Main.Stations.front().X + Main.Stations.back().X) : Main.MaxBeamX;
		const double EdgeY = Main.CenterY + Main.DeckHalfBeam(MidX) - 0.3;
		const double SheerZ = Main.SheerHeight(MidX);
		TestTrue(FString::Printf(TEXT("%s: water over the sheer drops inside the gunwale"), *Name),
			Map.Drop(MidX, EdgeY, SheerZ + 0.1, FMath::Cos(FMath::DegreesToRadians(25.0))) > 0.1);
	}
	// M_WaterV4 mirrors FHullClipMap::Drop (keep them in step).
	FString Script;
	if (FFileHelper::LoadFileToString(Script, *FPaths::Combine(FPaths::ProjectDir(), TEXT("scripts/make_materials.py"))))
	{
		TestTrue(TEXT("M_WaterV4's drop is FHullClipMap::Drop's"), Script.Contains(TEXT("max(0.0, 1.1 * himm + 0.03 * saturate(himm / 0.05)) / max(HullClipD.z, 0.3)) * hedge")));
		TestTrue(TEXT("M_WaterV4's cap is FHullClipMap::MaxDrop (HullClipH.w)"), Script.Contains(TEXT("hin = min(max(HullClipH.w, 2.0), ")));
		TestTrue(TEXT("M_WaterV4's edge fade is FHullClipMap::Drop's"), Script.Contains(TEXT("saturate(min(hc.b, hc.a) / (hbz < hc.g ? 0.05 : 0.15))")));
	}
	return true;
}

/**
 * docs/cabin-water-knockdown/: the clip comes off past 60 deg of tilt and back on after 1.5 s under 57. The Mac's
 * 45 kn gale run: a 74 deg knockdown, then she sailed on at 55 deg (the old switch waited for 50, the sea in her cabin).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualHullClipOverTest, "SailingSim.Visual.HullClipOverSwitch", HullClipFlags)
bool FVisualHullClipOverTest::RunTest(const FString& Parameters)
{
	using Sailing::FHullClipOverSwitch;
	constexpr double Dt = 1.0 / 60.0;
	FHullClipOverSwitch S;
	bool bOff = false;
	for (int32 I = 0; I < 60; ++I) bOff = S.Update(45.0 + 15.0 * I / 60.0, Dt);
	TestFalse(TEXT("On up to 60 deg"), bOff);
	TestTrue(TEXT("Off past 60 deg"), S.Update(60.5, Dt));
	TestTrue(TEXT("Still off at 74 deg"), S.Update(73.7, Dt));
	// Back to 58: inside the band, stays off however long.
	for (int32 I = 0; I < 120; ++I) bOff = S.Update(58.0, Dt);
	TestTrue(TEXT("Off at 58 deg (the band)"), bOff);
	// At 54.6 (the gale still): off for 1.5 s, then on.
	int32 Frames = 0;
	while (S.Update(54.6, Dt) && Frames < 1000) ++Frames;
	TestTrue(FString::Printf(TEXT("Back on at 54.6 deg after about 1.5 s (%d frames)"), Frames), Frames >= 88 && Frames <= 91);
	// A roll back over 57 restarts the hold: no flicker at the edge.
	S.Reset();
	S.Update(65.0, Dt);
	bOff = false;
	for (int32 I = 0; I < 600; ++I) bOff = S.Update(I % 120 < 80 ? 54.0 : 62.0, Dt);   // a 2 s roll, 1.33 s of it under 57
	TestTrue(TEXT("Rolling 54-62 deg keeps it off (no popping each roll)"), bOff);
	// A long frame (a hitch) counts its whole length.
	S.Reset();
	S.Update(65.0, Dt);
	TestFalse(TEXT("A 1.5 s frame under 57 brings it back"), S.Update(50.0, 1.5));
	return true;
}

#endif
