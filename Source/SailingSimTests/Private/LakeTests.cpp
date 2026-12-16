#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "AutoTrim.h"
#include "Drills.h"
#include "SailingHUD.h"
#include "FixedStepper.h"
#include "LakeData.h"
#include "LakeTerrain.h"
#include "Marina.h"
#include "MarinaActor.h"
#include "GroundDress.h"
#include "WaterSurface.h"
#include "WorldKit.h"
#include "EasyAssists.h"
#include "Waves.h"
#include "Weather.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A synthetic lake: deep water for X < ShoalStart, rising linearly to Shore (height 0) and land beyond. */
	FLakeTerrain ShelvingLake(double ShoalStart, double Shore, double Depth = 5.0)
	{
		const int Rows = 200, Cols = 100;
		std::vector<float> H(Rows * Cols);
		for (int R = 0; R < Rows; ++R)
			for (int C = 0; C < Cols; ++C)
			{
				const double X = R * 2.0;
				H[R * Cols + C] = float(X < ShoalStart ? -Depth : -Depth + Depth * (X - ShoalStart) / (Shore - ShoalStart));
			}
		FLakeTerrain T;
		T.InitSynthetic(Rows, Cols, 2.0, 0.0, -100.0, H);
		return T;
	}

	/** The tests' scripted sailors trim as the polars do (docs/trimmer-hands/): what they test is the drill, not the hands. */
	FAutoTrim ScriptedTrim()
	{
		FAutoTrim Trim;
		Trim.Settings.bHands = false;
		return Trim;
	}

	void SailFor(FBoatModel& Boat, FBoatControls& C, const FWindField& Wind, double Seconds, FAutoTrim* Trim = nullptr, const TFunction<void()>& Each = nullptr)
	{
		for (int32 I = 0; I < int32(Seconds * PhysicsHz); ++I)
		{
			if (Trim)
			{
				const double Tiller = C.Tiller;
				C = Trim->Update(Boat, C, PhysicsDt);
				C.Tiller = Tiller;
			}
			if (Each) Each();
			Boat.Step(PhysicsDt, C, Wind);
		}
	}

	FWindField WindFrom(double Knots, double FromDeg)
	{
		FWindParams P;
		P.SpeedKnots = Knots;
		P.FromDegrees = FromDeg;
		return FWindField(P);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShorelineTest, "SailingSim.Lake.ShorelineMatchesMapData", Flags)
bool FSailingShorelineTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard"))))
	{
		return false;
	}
	TestTrue(TEXT("At least three shoreline checkpoints"), Lake.Checkpoints.Num() >= 3);
	for (const TPair<FString, FVector2D>& Cp : Lake.Checkpoints)
	{
		// Distance from the OpenStreetMap shoreline vertex to the terrain's zero contour (the water's edge in game).
		double Best = 1e9;
		for (int32 A = 0; A < 72; ++A)
		{
			const double Ang = A * 5.0 * kDegToRad;
			double Prev = Lake.Terrain.HeightAt(Cp.Value.X, Cp.Value.Y);
			for (double D = 0.25; D <= 30.0; D += 0.25)
			{
				const double H = Lake.Terrain.HeightAt(Cp.Value.X + FMath::Cos(Ang) * D, Cp.Value.Y + FMath::Sin(Ang) * D);
				if ((H < 0.0) != (Prev < 0.0) || FMath::Abs(Prev) < 1e-6) { Best = FMath::Min(Best, D - 0.125); break; }
				Prev = H;
			}
		}
		if (FMath::Abs(Lake.Terrain.HeightAt(Cp.Value.X, Cp.Value.Y)) < 0.01) Best = 0.0;
		AddInfo(FString::Printf(TEXT("%s: water's edge %.1f m from the map shoreline"), *Cp.Key, Best));
		TestTrue(FString::Printf(TEXT("%s shoreline within 5 m of map data"), *Cp.Key), Best <= 5.0);
	}
	// Depths are lake-like: deepest water near the dam is 10 to 16 m (TWDB 2015 survey: about 40 ft).
	double Deepest = 0.0;
	for (int R = 0; R < Lake.Terrain.GetRows(); R += 4)
		for (int C = 0; C < Lake.Terrain.GetCols(); C += 4)
			Deepest = FMath::Min(Deepest, Lake.Terrain.NodeHeight(R, C));
	AddInfo(FString::Printf(TEXT("Deepest point %.1f m below the conservation pool"), -Deepest));
	TestTrue(TEXT("Deepest water 10 to 16 m"), Deepest < -10.0 && Deepest > -16.0);
	TestTrue(TEXT("Launch spots are in water"), Lake.LaunchSpots.Num() >= 3 && Lake.Terrain.DepthAt(Lake.LaunchSpots[1].X, Lake.LaunchSpots[1].Y) > 1.5);
	TestTrue(TEXT("Bridges and docks became obstacles"), Lake.Obstacles.size() > 100);
	return true;
}

// Graphics G2: the 1 m lidar shore detail loads, covers the shore near the club, agrees with the 5 m grid away from the
// water's edge (same survey, finer), and has no steps: along transects, neighbouring 1 m samples never jump more than
// the steepest real bank does.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingNonFiniteHeightTest, "SailingSim.Lake.HeightAtNonFinite", Flags)
bool FSailingNonFiniteHeightTest::RunTest(const FString& Parameters)
{
	// The soak's crash-01 (Artifacts/soak-54ead319 on the PC): a boat position of 1.26e17 m reached EffectiveFetch from
	// the game mode's weather update, and int() of it indexed the shore detail's tile table far out of range. Non-finite
	// and far-off positions now read as land, and the fetch march from one stays finite.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FLakeTerrain& T = Lake.Terrain;
	TestTrue(TEXT("Shore detail loaded (the path that crashed)"), T.HasDetail());
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (const TPair<double, double>& P : { TPair<double, double>(NaN, 0.0), TPair<double, double>(0.0, NaN), TPair<double, double>(NaN, NaN),
		TPair<double, double>(Inf, 0.0), TPair<double, double>(0.0, -Inf), TPair<double, double>(1.2592402116827616e17, 5.448209933821165e16),
		TPair<double, double>(-3.0e15, 2.0e12) })
	{
		// (the last two finite but far off the map: crash-01's position, from its dump, and its mirror)
		TestEqual(TEXT("A non-finite or far-off position reads as land"), T.HeightAt(P.Key, P.Value), 50.0);
		TestTrue(TEXT("The fetch from it is finite"), FMath::IsFinite(T.EffectiveFetch(P.Key, P.Value, 0.5)));
	}
	TestTrue(TEXT("A finite position still reads the detail"), T.HeightAt(0.0, 0.0) < 50.0);
	// #498: HasGroundAt tells real ground from those stand-ins (the chase camera's shore floor ignores the stand-ins).
	for (const TPair<double, double>& P : { TPair<double, double>(NaN, 0.0), TPair<double, double>(Inf, 0.0), TPair<double, double>(-3.0e15, 2.0e12),
		TPair<double, double>(1.0e6, 0.0) })
		TestFalse(TEXT("No ground off the map or at a non-finite position"), T.HasGroundAt(P.Key, P.Value));
	TestTrue(TEXT("Ground at the club"), T.HasGroundAt(0.0, 0.0));
	TestFalse(TEXT("No terrain: no ground"), FLakeTerrain().HasGroundAt(0.0, 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCanopySmoothTest, "SailingSim.Lake.CanopySmooth", Flags)
bool FSailingCanopySmoothTest::RunTest(const FString& Parameters)
{
	// The terrain mesh colours its vertices by the tree canopy. CanopyAt is the nearest 20 m cell, and on the 1 m shore
	// mesh that drew the raster as lighter rectangles on the lawns (PC Ultra stills, Nov 2026). CanopyAtSmooth
	// interpolates between cell centres: equal to the cell at its centre, continuous across a cell edge, 0 off the raster.
	FLakeTerrain T;
	T.InitSyntheticTrees(3, 3, 20.0, 100.0, -40.0, { 0, 0, 0, 0, 255, 0, 0, 0, 0 });
	const double CX = 100.0 + 1.5 * 20.0, CY = -40.0 + 1.5 * 20.0; // the centre of the one wooded cell
	TestEqual(TEXT("At a cell centre the smooth canopy is the cell's"), T.CanopyAtSmooth(CX, CY), T.CanopyAt(CX, CY));
	TestEqual(TEXT("A full cell reads 12 m of canopy"), T.CanopyAtSmooth(CX, CY), 12.0);
	TestEqual(TEXT("Halfway to the next centre it is half"), T.CanopyAtSmooth(CX + 10.0, CY), 6.0);
	TestEqual(TEXT("Halfway on the diagonal it is a quarter"), T.CanopyAtSmooth(CX + 10.0, CY + 10.0), 3.0);
	TestEqual(TEXT("The empty neighbour's centre reads 0"), T.CanopyAtSmooth(CX + 20.0, CY), 0.0);
	// Continuous across the cell edge where the nearest cell steps from 12 to 0.
	const double Step = FMath::Abs(T.CanopyAt(CX + 9.99, CY) - T.CanopyAt(CX + 10.01, CY));
	const double Smooth = FMath::Abs(T.CanopyAtSmooth(CX + 9.99, CY) - T.CanopyAtSmooth(CX + 10.01, CY));
	TestTrue(TEXT("The nearest cell steps at the edge"), Step > 11.0);
	TestTrue(TEXT("The smooth canopy does not"), Smooth < 0.05);
	// Monotone between the centres (no overshoot), and 0 past the raster's edge and off the map.
	double Prev = 12.0;
	for (double D = 0.0; D <= 20.0; D += 1.0)
	{
		const double V = T.CanopyAtSmooth(CX + D, CY);
		TestTrue(TEXT("Falls monotonically from the wooded centre"), V <= Prev + 1e-9 && V >= 0.0);
		Prev = V;
	}
	TestEqual(TEXT("Past the raster's edge"), T.CanopyAtSmooth(100.0 - 25.0, CY), 0.0);
	TestEqual(TEXT("Far off the map"), T.CanopyAtSmooth(1.0e7, 1.0e7), 0.0);
	TestEqual(TEXT("Non-finite"), T.CanopyAtSmooth(std::numeric_limits<double>::quiet_NaN(), 0.0), 0.0);
	TestEqual(TEXT("No trees"), FLakeTerrain().CanopyAtSmooth(0.0, 0.0), 0.0);
	// On the real bake the two agree where the raster is flat and the smooth one never exceeds the densest neighbour.
	FLakeData Lake;
	if (TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard"))))
	{
		int Checked = 0;
		for (double X = -600.0; X <= 600.0; X += 37.0)
			for (double Y = -600.0; Y <= 600.0; Y += 41.0)
			{
				double MaxNear = 0.0;
				for (double DX = -20.0; DX <= 20.0; DX += 20.0)
					for (double DY = -20.0; DY <= 20.0; DY += 20.0) MaxNear = FMath::Max(MaxNear, Lake.Terrain.CanopyAt(X + DX, Y + DY));
				TestTrue(TEXT("Never above the densest neighbouring cell"), Lake.Terrain.CanopyAtSmooth(X, Y) <= MaxNear + 1e-9);
				++Checked;
			}
		AddInfo(FString::Printf(TEXT("%d club-shore points checked"), Checked));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShoreDetailTest, "SailingSim.Lake.ShoreDetail", Flags)
bool FSailingShoreDetailTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FLakeTerrain& T = Lake.Terrain;
	if (!TestTrue(TEXT("Shore detail loaded"), T.HasDetail())) return false;
	TestTrue(TEXT("Detail covers the shore within 2 km of the club"), T.HasDetailIn(-2000.0, -2000.0, 2000.0, 2000.0));
	// The band sits on the shore (#club-detail: build_shore_detail.py chose tiles in 60 m blocks for 64 m tiles, which slid
	// the band 6% of the distance from the grid origin; the club's ramp had none). The ramp, and almost every point where
	// the 5 m grid crosses the shoreline, has detail.
	double RampH;
	TestTrue(TEXT("The club's ramp (map 40, 138) has 1 m detail"), T.DetailHeightAt(40.0, 138.0, RampH));
	{
		FRandomStream ShoreRng(11);
		int32 Shore = 0, Covered = 0;
		for (int32 K = 0; K < 1000000 && Shore < 2000; ++K)
		{
			// Inside the 5 m grid (its last row and column hold the nodes R0 + 1, C0 + 1 read below).
			const double X = ShoreRng.FRandRange(T.GetOriginX(), T.GetOriginX() + (T.GetRows() - 2) * T.GetCell());
			const double Y = ShoreRng.FRandRange(T.GetOriginY(), T.GetOriginY() + (T.GetCols() - 2) * T.GetCell());
			const int32 R0 = FMath::FloorToInt((X - T.GetOriginX()) / T.GetCell()), C0 = FMath::FloorToInt((Y - T.GetOriginY()) / T.GetCell());
			const double H00 = T.NodeHeight(R0, C0), H01 = T.NodeHeight(R0, C0 + 1), H10 = T.NodeHeight(R0 + 1, C0), H11 = T.NodeHeight(R0 + 1, C0 + 1);
			const bool bWet = FMath::Min(FMath::Min(H00, H01), FMath::Min(H10, H11)) < 0.0, bDry = FMath::Max(FMath::Max(H00, H01), FMath::Max(H10, H11)) > 0.0;
			if (!bWet || !bDry) continue;   // not a shoreline cell of the 5 m grid
			++Shore;
			double Hd;
			Covered += T.DetailHeightAt(X, Y, Hd);
		}
		const double Share = Shore ? double(Covered) / Shore : 0.0;
		AddInfo(FString::Printf(TEXT("%d shoreline points of the 5 m grid, %.1f%% with 1 m detail"), Shore, Share * 100.0));
		TestTrue(FString::Printf(TEXT("The band follows the shoreline (%.1f%% of %d shoreline points have detail)"), Share * 100.0, Shore), Shore > 500 && Share > 0.97);
	}
	TArray<double> LandDiff;
	int32 Steps = 0, BigSteps = 0, Edges = 0;
	double WorstSeam = 0.0;
	FRandomStream Rng(7);
	const double Span = 64.0 * T.GetDetailCell();
	for (int32 K = 0; K < 3000; ++K)
	{
		const double X = Rng.FRandRange(-6000.0, 6000.0), Y = Rng.FRandRange(-6000.0, 6000.0);
		double Fine;
		if (!T.DetailHeightAt(X, Y, Fine)) continue;
		// The grid's own value, by its nodes (HeightAt prefers the detail).
		const double R = (X - T.GetOriginX()) / T.GetCell(), C = (Y - T.GetOriginY()) / T.GetCell();
		const int32 R0 = FMath::FloorToInt(R), C0 = FMath::FloorToInt(C);
		const double Coarse = FMath::Lerp(FMath::Lerp(T.NodeHeight(R0, C0), T.NodeHeight(R0, C0 + 1), C - C0), FMath::Lerp(T.NodeHeight(R0 + 1, C0), T.NodeHeight(R0 + 1, C0 + 1), C - C0), R - R0);
		if (Coarse > 2.0 && Fine > 2.0) LandDiff.Add(FMath::Abs(Fine - Coarse));
		// A transect across tiles and the band's edge: steps over 1.5 m per metre are walls (bulkheads, the dam), rare.
		double Prev = T.HeightAt(X, Y);
		for (int32 S = 1; S <= 80; ++S)
		{
			const double H = T.HeightAt(X + S, Y + 0.5 * S);
			++Steps;
			BigSteps += FMath::Abs(H - Prev) > 1.5 * FMath::Sqrt(1.25);
			Prev = H;
		}
		// The next tile edge north: both sides of it give the same height.
		const double Edge = T.GetOriginX() + FMath::CeilToDouble((X - T.GetOriginX()) / Span) * Span;
		double A, B;
		if (T.DetailHeightAt(Edge - 1e-6, Y, A) && T.DetailHeightAt(Edge + 1e-6, Y, B)) { WorstSeam = FMath::Max(WorstSeam, FMath::Abs(A - B)); ++Edges; }
	}
	LandDiff.Sort();
	const double Median = LandDiff.Num() ? LandDiff[LandDiff.Num() / 2] : 99.0;
	const double WallShare = Steps ? double(BigSteps) / Steps : 1.0;
	AddInfo(FString::Printf(TEXT("%d detail points; land |1 m - 5 m| median %.2f m; steps over 1.5 m %.3f%%; %d tile edges, worst seam %.3f m"),
		LandDiff.Num(), Median, WallShare * 100.0, Edges, WorstSeam));
	TestTrue(TEXT("Some of the sample points are in the shore band"), Steps > 8000);
	TestTrue(FString::Printf(TEXT("Land agrees with the 5 m grid (median %.2f m)"), Median), Median < 0.35);
	TestTrue(FString::Printf(TEXT("Walls are rare (%.3f%% of 1 m steps)"), WallShare * 100.0), WallShare < 0.002);
	TestTrue(FString::Printf(TEXT("Tiles meet without a seam (%.3f m)"), WorstSeam), Edges > 20 && WorstSeam < 0.02);
	return true;
}

/**
 * Graphics G6: the shore's houses from the G2 footprints (Tools/terrain/build_houses.py, HouseKit.cpp). They load with
 * the lake; the full-detail band is the houses within 400 m of the water; every wall faces out of its wing, every roof
 * plane faces up; a lidar ridge is kept; windows and doors only on the outside walls.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHousesTest, "SailingSim.Lake.Houses", Flags)
bool FSailingHousesTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	if (!TestTrue(TEXT("The G2 houses load (RayHubbard.houses)"), Lake.Houses.Num() > 30000)) return false;
	int32 Full = 0, Lidar = 0, Wings = 0;
	for (const FLakeHouse& H : Lake.Houses) { Full += H.bFullDetail; Lidar += H.bLidar; Wings += H.Wings.Num(); }
	AddInfo(FString::Printf(TEXT("%d houses, %d in the full-detail band, %d with lidar roofs, %d wings"), Lake.Houses.Num(), Full, Lidar, Wings));
	TestTrue(TEXT("About a third within 400 m of the water"), Full > Lake.Houses.Num() / 5 && Full < Lake.Houses.Num() / 2);
	TestTrue(TEXT("Most roofs measured by the lidar"), Lidar > Lake.Houses.Num() * 3 / 4);
	// The houses of one tile near the club, built as the game draws them.
	TMap<FIntPoint, TArray<int32>> Tiles;
	HouseTiles(Lake, Tiles);
	const TArray<int32>* Busiest = nullptr;
	for (const auto& KV : Tiles) if (FMath::Abs(KV.Key.X) <= 4 && FMath::Abs(KV.Key.Y) <= 4 && (!Busiest || KV.Value.Num() > Busiest->Num())) Busiest = &KV.Value;
	if (!TestNotNull(TEXT("A tile of houses near the club"), Busiest)) return false;
	FKitGeometry G;
	BuildHouseGeometry(Lake, *Busiest, G);
	const FKitSection& Wall = G[EKitLook::HouseWall];
	const FKitSection& Roof = G[EKitLook::HouseRoof];
	TestTrue(TEXT("Walls and roofs built"), Wall.V.Num() > 0 && Roof.V.Num() > 0);
	TestTrue(TEXT("Colour and tag per vertex"), Wall.Col.Num() == Wall.V.Num() && Wall.UV1.Num() == Wall.V.Num() && Roof.Col.Num() == Roof.V.Num());
	int32 RoofDown = 0;
	for (const FVector& N : Roof.N) RoofDown += N.Z < -0.01;
	TestEqual(TEXT("No roof plane faces down"), RoofDown, 0);
	// Each wing's four walls (the first quads per wing are its walls, in order): horizontal normals, facing out.
	int32 Inward = 0, Checked = 0, OpeningsInside = 0;
	for (const int32 K : *Busiest)
	{
		const FLakeHouse& H = Lake.Houses[K];
		for (const FLakeHouse::FWing& W : H.Wings)
		{
			const FVector2D C(W.X, W.Y);
			for (int32 Q = 0; Q + 3 < Wall.V.Num(); Q += 4)
			{
				const FVector Mid = 0.25 * (Wall.V[Q] + Wall.V[Q + 1] + Wall.V[Q + 2] + Wall.V[Q + 3]) / 100.0;
				const FVector2D D = FVector2D(Mid) - C;
				const double Yaw = FMath::DegreesToRadians(W.YawDeg);
				const double A = D.X * FMath::Cos(Yaw) + D.Y * FMath::Sin(Yaw), B = -D.X * FMath::Sin(Yaw) + D.Y * FMath::Cos(Yaw);
				// Quads on this wing's own wall planes (within 2 cm of one, inside its extent).
				const bool bOnLong = FMath::Abs(FMath::Abs(B) - W.HalfWidth) < 0.02 && FMath::Abs(A) < W.HalfLength - 0.1;
				const bool bOnEnd = FMath::Abs(FMath::Abs(A) - W.HalfLength) < 0.02 && FMath::Abs(B) < W.HalfWidth - 0.1;
				if (!bOnLong && !bOnEnd || FMath::Abs(Wall.N[Q].Z) > 0.01) continue;
				++Checked;
				Inward += FVector2D::DotProduct(FVector2D(Wall.N[Q]), D) < 0.0;
			}
		}
		// Glass (finish 3) and doors never inside another wing of the same house.
		for (int32 Q = 0; Q + 3 < Wall.V.Num(); Q += 4)
		{
			if (Wall.Col[Q].A < 3) continue;
			const FVector2D Mid = FVector2D(0.25 * (Wall.V[Q] + Wall.V[Q + 1] + Wall.V[Q + 2] + Wall.V[Q + 3]) / 100.0) + FVector2D(Wall.N[Q]) * 0.3;
			for (const FLakeHouse::FWing& W : H.Wings)
			{
				const double Yaw = FMath::DegreesToRadians(W.YawDeg);
				const FVector2D D = Mid - FVector2D(W.X, W.Y);
				if (FMath::Abs(D.X * FMath::Cos(Yaw) + D.Y * FMath::Sin(Yaw)) < W.HalfLength - 0.3 && FMath::Abs(-D.X * FMath::Sin(Yaw) + D.Y * FMath::Cos(Yaw)) < W.HalfWidth - 0.3) ++OpeningsInside;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Tile of %d houses: %d wall quads checked, %d facing in; %d roof quads"), Busiest->Num(), Checked, Inward, Roof.V.Num() / 4));
	TestTrue(TEXT("Walls checked"), Checked > 4 * Busiest->Num());
	TestEqual(TEXT("Every wall faces out of its wing"), Inward, 0);
	TestEqual(TEXT("No window or door inside another wing"), OpeningsInside, 0);
	// A lidar ridge: the main wing's highest roof vertex is the measured ridge (within the eave overhang's drop).
	int32 RidgeChecked = 0, RidgeOff = 0;
	for (const int32 K : *Busiest)
	{
		const FLakeHouse& H = Lake.Houses[K];
		if (!H.bLidar || H.Roof != FLakeHouse::Hip || H.Ridge <= H.Eave + 0.5f || H.Wings.Num() != 1) continue;
		FKitGeometry One;
		BuildHouseGeometry(Lake, TArray<int32>({ K }), One);
		double Top = -1e9, Ground = FMath::Max(double(Lake.Terrain.HeightAt(H.X, H.Y)), 0.15);
		for (const FVector& V : One[EKitLook::HouseRoof].V) Top = FMath::Max(Top, V.Z / 100.0);
		++RidgeChecked;
		RidgeOff += FMath::Abs(Top - Ground - H.Ridge) > 0.6;
	}
	AddInfo(FString::Printf(TEXT("%d lidar hip ridges checked, %d off by over 0.6 m"), RidgeChecked, RidgeOff));
	TestTrue(TEXT("Lidar ridges kept"), RidgeChecked > 3 && RidgeOff * 10 <= RidgeChecked);
	return true;
}

/**
 * Graphics G6: the shore's trees from the G2 lidar crowns (Tools/terrain/build_crowns.py). They load with the lake; every
 * placed crown keeps its measured height and a width near its crown radius; none stands in the water; the canopy-map
 * trees stay only outside the crowns' band; tall crowns are not all one species.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCrownsTest, "SailingSim.Lake.Crowns", Flags)
bool FSailingCrownsTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake Ray Hubbard data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	if (!TestTrue(TEXT("The lidar crowns load (RayHubbard.crowns)"), Lake.Crowns.Num() > 100000)) return false;
	int32 Full = 0, Cedar = 0;
	for (const FLakeCrown& C : Lake.Crowns) { Full += C.bFullDetail; Cedar += C.bCedar; }
	AddInfo(FString::Printf(TEXT("%d crowns, %d within 400 m of the water, %d red cedar"), Lake.Crowns.Num(), Full, Cedar));
	TestTrue(TEXT("Most kept crowns are in the full-detail band"), Full > Lake.Crowns.Num() / 2);
	TArray<FTreeInstance> Trees;
	PlaceCrownTrees(Lake.Terrain, Lake.Crowns, 1.f, Trees, ETreeRegion::CrossTimbers);
	TSet<FIntPoint> CrownCells;
	for (const FLakeCrown& C : Lake.Crowns) CrownCells.Add(FIntPoint(FMath::FloorToInt32(C.X / 100.f), FMath::FloorToInt32(C.Y / 100.f)));
	int32 Placed = 0, InWater = 0, MapInBand = 0, TooTall = 0, Tall = 0;
	int32 TallSpecies[int32(ETreeSpecies::Count)] = {};
	for (const FTreeInstance& I : Trees)
	{
		InWater += Lake.Terrain.HeightAt(I.Position.X, I.Position.Y) < 0.0;
		if (I.Crown > 0.f)
		{
			++Placed;
			TooTall += I.Height > 30.f;
			if (I.Height > 14.f) { ++Tall; TallSpecies[int32(I.Species)]++; }
		}
		else MapInBand += CrownCells.Contains(FIntPoint(FMath::FloorToInt32(I.Position.X / 100.0), FMath::FloorToInt32(I.Position.Y / 100.0)));
	}
	AddInfo(FString::Printf(TEXT("%d trees: %d from crowns, %d tall (post oak %d, live oak %d, cedar elm %d, sugarberry %d, black willow %d, cottonwood %d)"), Trees.Num(), Placed, Tall,
		TallSpecies[int32(ETreeSpecies::PostOak)], TallSpecies[int32(ETreeSpecies::LiveOak)], TallSpecies[int32(ETreeSpecies::CedarElm)],
		TallSpecies[int32(ETreeSpecies::Sugarberry)], TallSpecies[int32(ETreeSpecies::BlackWillow)], TallSpecies[int32(ETreeSpecies::Cottonwood)]));
	TestTrue(TEXT("Nearly every crown on land placed"), Placed > Lake.Crowns.Num() * 9 / 10);
	TestEqual(TEXT("No tree in the water"), InWater, 0);
	TestEqual(TEXT("No crown over 30 m"), TooTall, 0);
	TestEqual(TEXT("No canopy-map tree inside the crowns' band"), MapInBand, 0);
	TestTrue(TEXT("Tall crowns of more than one species"), TallSpecies[int32(ETreeSpecies::PostOak)] < Tall * 3 / 4 && TallSpecies[int32(ETreeSpecies::LiveOak)] > Tall / 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGroundingTest, "SailingSim.Lake.RunsAgroundInShallows", Flags)
bool FSailingGroundingTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain Lake = ShelvingLake(100.0, 220.0); // 1.16 m keel touches about 192 m out
	FBoatModel Boat;
	Boat.SetTerrain(&Lake);
	Boat.Reset(30.0, 0.0, 0.0, 4.0 * kKnot); // heading north into the shallows
	const FWindField Wind = WindFrom(10.0, 90.0); // beam reach
	FBoatControls C;
	FAutoTrim Trim = ScriptedTrim();
	FAutopilot Helm; // someone has to steer: she carries weather helm and rounds up if the tiller is let go
	Helm.TargetTWADeg = 90.0;
	bool bEverAground = false;
	SailFor(Boat, C, Wind, 90.0, &Trim, [&] { C.Tiller = Helm.Update(Boat); bEverAground |= Boat.GetTelemetry().bAground; });
	const double X = Boat.OriginPosition().X;
	AddInfo(FString::Printf(TEXT("Stopped at x = %.1f m, %.2f kn, depth under keel %.2f m"), X, Boat.GetTelemetry().BoatSpeed / kKnot, Boat.GetTelemetry().DepthUnderKeel));
	TestTrue(TEXT("Ran aground"), bEverAground);
	TestTrue(TEXT("Stopped by the bottom"), Boat.GetTelemetry().BoatSpeed < 0.6 * kKnot);
	TestTrue(TEXT("Stuck where the water is about as deep as the keel"), X > 170.0 && X < 215.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingObstacleTest, "SailingSim.Lake.DocksAndBridgesStopTheBoat", Flags)
bool FSailingObstacleTest::RunTest(const FString& Parameters)
{
	const FWindField Wind = WindFrom(10.0, 90.0);
	double MaxTiltDeg = 0.0;
	auto RunInto = [&](double Bottom, double Top, double Radius, EBoatType Type = EBoatType::J22)
	{
		std::vector<FObstacleSegment> Obs(1);
		Obs[0].AX = 60.0; Obs[0].AY = -60.0; Obs[0].BX = 60.0; Obs[0].BY = 60.0;
		Obs[0].Bottom = Bottom; Obs[0].Top = Top; Obs[0].Radius = Radius;
		FBoatModel Boat(FBoatConfig::Make(Type));
		MaxTiltDeg = 0.0;
		Boat.SetObstacles(&Obs);
		Boat.Reset(0.0, 0.0, 0.0, 4.0 * kKnot);
		FBoatControls C;
		FAutoTrim Trim = ScriptedTrim();
		FAutopilot Helm; // steered on a beam reach (with the tiller let go she would round up)
		Helm.TargetTWADeg = 90.0;
		bool bHit = false;
		SailFor(Boat, C, Wind, 40.0, &Trim, [&]
		{
			C.Tiller = Helm.Update(Boat);
			bHit |= Boat.GetTelemetry().bCollision;
			MaxTiltDeg = FMath::Max(MaxTiltDeg, FMath::RadiansToDegrees(Boat.GetState().Orientation.Tilt()));
		});
		return TPair<double, bool>(Boat.OriginPosition().X, bHit);
	};
	const auto Dock = RunInto(-2.0, 0.8, 0.25);
	TestTrue(TEXT("A dock stops the hull"), Dock.Value && Dock.Key < 60.0);
	const auto LowBridge = RunInto(6.0, 10.0, 8.0);
	TestTrue(TEXT("A 6 m bridge stops the 9.2 m mast"), LowBridge.Value && LowBridge.Key < 62.0);
	// Issue #503: a 5 m deck is a slab from 4 to 8 m, below the masthead; the mast itself must meet it.
	const auto RailBridge = RunInto(4.0, 8.0, 8.0);
	TestTrue(TEXT("A 5 m bridge stops the mast below its head"), RailBridge.Value && RailBridge.Key < 55.0);
	// A light boat: the push is taken low on the spar, so the deck stops her like a dock instead of letting her slide
	// under pitched up (a few kilograms at the masthead made the spring soft) or firing her out once her hull lay
	// inside the deck's capsule (the plain spring spun a Hobie at 30 rad/s).
	for (const double Deck : { 5.0, 7.0 })
	{
		const auto HobieBridge = RunInto(Deck - 1.0, Deck + 3.0, 8.0, EBoatType::Hobie16);
		AddInfo(FString::Printf(TEXT("Hobie 16 at the %.0f m bridge: stopped at %.1f m, tilted at most %.0f deg"), Deck, HobieBridge.Key, MaxTiltDeg));
		TestTrue(FString::Printf(TEXT("A %.0f m bridge stops the Hobie 16 at its face"), Deck), HobieBridge.Value && HobieBridge.Key < 55.0);
		TestTrue(TEXT("She heels against it without going over"), MaxTiltDeg < 60.0);
	}
	const auto HighBridge = RunInto(12.0, 16.0, 8.0);
	AddInfo(FString::Printf(TEXT("Dock: stopped at %.1f m. Low bridge: %.1f m. 5 m bridge: %.1f m. High bridge: sailed on to %.1f m"), Dock.Key, LowBridge.Key, RailBridge.Key, HighBridge.Key));
	TestTrue(TEXT("A 12 m bridge lets the boat pass under"), !HighBridge.Value && HighBridge.Key > 80.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingMooringTest, "SailingSim.Lake.DockLinesHold", Flags)
bool FSailingMooringTest::RunTest(const FString& Parameters)
{
	std::vector<FObstacleSegment> Dock(1);
	Dock[0].AX = -20.0; Dock[0].AY = 2.0; Dock[0].BX = 20.0; Dock[0].BY = 2.0; // a dock along the starboard side
	FBoatModel Boat;
	Boat.SetObstacles(&Dock);
	Boat.Reset(0.0, 0.0, 0.0, 0.0);
	TestTrue(TEXT("Too far from a dock: no lines"), FindDockLines(Boat, Dock, 0.5).empty());
	Boat.GetMooringLines() = FindDockLines(Boat, Dock);
	TestTrue(TEXT("Alongside: lines to at least two cleats"), Boat.GetMooringLines().size() >= 2);
	// 15 kn blowing her off the dock with sails luffing.
	const FWindField Wind = WindFrom(15.0, 90.0);
	FBoatControls C;
	C.MainSheet = C.JibSheet = 1.0;
	double MaxMove = 0.0;
	SailFor(Boat, C, Wind, 60.0, nullptr, [&] { MaxMove = FMath::Max(MaxMove, Boat.OriginPosition().LengthXY()); });
	AddInfo(FString::Printf(TEXT("Moved at most %.2f m in 60 s"), MaxMove));
	TestTrue(TEXT("Stays at the dock"), MaxMove < 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingMooredStillTest, "SailingSim.Lake.TiedUpSitsStill", Flags)
bool FSailingMooredStillTest::RunTest(const FString& Parameters)
{
	// docs/dock-look/: tied up alongside in light air she lies still (a few tenths of a degree in the gusts), not rolling.
	for (const double From : { 90.0, 270.0 })
	{
		std::vector<FObstacleSegment> Dock(1);
		Dock[0].AX = -20.0; Dock[0].AY = 2.0; Dock[0].BX = 20.0; Dock[0].BY = 2.0;
		FBoatModel Boat;
		Boat.SetObstacles(&Dock);
		Boat.Reset(0.0, 0.0, 0.0, 0.0);
		Boat.GetMooringLines() = FindDockLines(Boat, Dock);
		const FWindField Wind = WindFrom(6.0, From);
		FBoatControls C;
		C.MainSheet = C.JibSheet = 1.0;
		double Lo = 1e9, Hi = -1e9, MaxRate = 0.0, T = 0.0;
		SailFor(Boat, C, Wind, 40.0, nullptr, [&]
		{
			T += 1.0 / 120.0;
			if (T < 20.0) return;
			const double H = FMath::RadiansToDegrees(Boat.GetTelemetry().Heel);
			Lo = FMath::Min(Lo, H); Hi = FMath::Max(Hi, H);
			MaxRate = FMath::Max(MaxRate, FMath::Abs(FMath::RadiansToDegrees(Boat.GetState().AngularVelocity.X)));
		});
		AddInfo(FString::Printf(TEXT("6 kn from %.0f: heel %.2f .. %.2f deg, roll rate up to %.1f deg/s"), From, Lo, Hi, MaxRate));
		TestTrue(FString::Printf(TEXT("Alongside, 6 kn from %.0f: lies still"), From), Hi - Lo < 1.0 && MaxRate < 2.0);
	}
	// And in the J/22's home slip at the club (the drill's start), between its fingers and neighbours.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FMarina& M = Lake.Marina;
	if (!TestTrue(TEXT("Home slip"), M.HomeSlip != INDEX_NONE)) return false;
	const FMarinaSlip& Home = M.Slips[M.HomeSlip];
	// The wind from ahead, abeam and from astern and either quarter, gusty (the game's day: puffs and slow shifts).
	for (const double Rel : { 0.0, 90.0, 150.0, 180.0, 210.0, 270.0 })
	{
		const double From = FMath::Fmod(Home.HeadingDeg + Rel + 360.0, 360.0);
		FBoatModel Boat;
		Boat.SetTerrain(&Lake.Terrain);
		Boat.SetObstacles(&Lake.Obstacles);
		Boat.Reset(Home.Center.X, Home.Center.Y, Home.HeadingDeg * kDegToRad, 0.0);
		Boat.GetMooringLines() = FindDockLines(Boat, Lake.Obstacles);
		FWindParams WP;
		WP.SpeedKnots = 6.0;
		WP.FromDegrees = From;
		WP.GustIntensity = 0.15;
		WP.ShiftDegrees = 8.0;
		WP.ShiftPeriodSeconds = 60.0;
		const FWindField Wind(WP);
		FBoatControls C;
		C.MainSheet = C.JibSheet = 0.6;
		C.bSailsDown = true;   // the drill's start: covered and furled
		// The crew helper the game runs (its hiking chased "a little leeward heel" round her stern and rocked her).
		FAutoTrim Trim = ScriptedTrim();
		double Lo = 1e9, Hi = -1e9, MaxRate = 0.0, T = 0.0;
		int32 Contacts = 0;
		SailFor(Boat, C, Wind, 30.0, &Trim, [&]
		{
			T += 1.0 / 120.0;
			if (T < 10.0) return;
			const double H = FMath::RadiansToDegrees(Boat.GetTelemetry().Heel);
			Lo = FMath::Min(Lo, H); Hi = FMath::Max(Hi, H);
			MaxRate = FMath::Max(MaxRate, FMath::Abs(FMath::RadiansToDegrees(Boat.GetState().AngularVelocity.X)));
			Contacts += Boat.GetTelemetry().bCollision ? 1 : 0;
		});
		AddInfo(FString::Printf(TEXT("Home slip, 6 kn gusty from %.0f off the bow: %d lines, heel %.2f .. %.2f deg, roll rate up to %.1f deg/s, in contact %.0f%% of the time"),
			Rel, int32(Boat.GetMooringLines().size()), Lo, Hi, MaxRate, 100.0 * Contacts / (20.0 * 120.0)));
		TestTrue(FString::Printf(TEXT("Home slip, 6 kn from %.0f off the bow: lies still (under 1 deg of roll, 2 deg/s)"), Rel), Hi - Lo < 1.0 && MaxRate < 2.0);
		TestTrue(FString::Printf(TEXT("Home slip, 6 kn from %.0f off the bow: the crew don't lean her (under 2.5 deg)"), Rel), FMath::Max(FMath::Abs(Lo), FMath::Abs(Hi)) < 2.5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShelterTest, "SailingSim.Lake.WindShadowAndFetch", Flags)
bool FSailingShelterTest::RunTest(const FString& Parameters)
{
	// A 15 m wooded bluff along the north shore (X > 600), water to the south, wind from the north.
	const int Rows = 400, Cols = 100;
	std::vector<float> H(Rows * Cols);
	for (int R = 0; R < Rows; ++R) for (int C = 0; C < Cols; ++C) H[R * Cols + C] = R * 2.0 > 600.0 ? 15.0f : -6.0f;
	FLakeTerrain Lake;
	Lake.InitSynthetic(Rows, Cols, 2.0, 0.0, 0.0, H);
	FShelterMap Shelter;
	Shelter.Build(Lake, 0.0, 10.0);
	const double Near = Shelter.FactorAt(560.0, 100.0), Mid = Shelter.FactorAt(400.0, 100.0), Far = Shelter.FactorAt(50.0, 100.0);
	AddInfo(FString::Printf(TEXT("Wind behind a 15 m bluff: %.0f%% at 40 m, %.0f%% at 200 m, %.0f%% at 550 m (lee %.0f%%, open-water build %.0f%%)"),
		Near * 100, Mid * 100, Far * 100, Shelter.LeeAt(50.0, 100.0) * 100, Shelter.BuildAt(50.0, 100.0) * 100));
	TestTrue(TEXT("Sheltered right under the bluff"), Near < 0.5);
	TestTrue(TEXT("Recovering with distance"), Mid > Near && Far > Mid);
	// W1: the lee has gone 35 heights downwind; W3 (W6's LES): by 550 m of open water the wind has all but built.
	TestTrue(TEXT("No lee 35+ heights downwind"), Shelter.LeeAt(50.0, 100.0) > 0.98);
	TestTrue(TEXT("... the wind built from the shore"), Far > 0.97 && Far < 1.0);

	FWindParams P;
	P.SpeedKnots = 12.0;
	FWindField Wind(P);
	Wind.SetShelter(&Shelter);
	TestTrue(TEXT("The sails feel the shadow"), Wind.VelocityAt(Vec3(560, 100, 5), 0.0).Length() < 0.6 * Wind.VelocityAt(Vec3(50, 100, 5), 0.0).Length());
	TestEqual(TEXT("Fetch to the north shore from 300 m out"), Lake.FetchToward(300.0, 100.0, 0.0), 300.0, 4.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHeaveToTest, "SailingSim.Drills.HeaveTo", Flags)
bool FSailingHeaveToTest::RunTest(const FString& Parameters)
{
	const FWindField Wind = WindFrom(12.0, 0.0);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, -45.0 * kDegToRad, 4.0 * kKnot);
	FAutopilot Pilot;
	Pilot.TargetTWADeg = 45.0;
	FAutoTrim Trim = ScriptedTrim();
	FBoatControls C;
	C.MainSheet = C.JibSheet = 0.2;
	for (int32 I = 0; I < int32(30 * PhysicsHz); ++I) { C = Trim.Update(Boat, C, PhysicsDt); C.Tiller = Pilot.Update(Boat); Boat.Step(PhysicsDt, C, Wind); }

	FDrillRunner Drill;
	Drill.Start(ESailingDrill::HeaveTo, Boat, 0.0);
	// Back the jib and ease the main, hold her course while the backed jib takes her way off, then put the tiller to
	// leeward and hold it. (With the tiller over at full speed she carries her way through the wind and tacks.)
	C.bBackJib = true; C.JibSheet = 0.1; C.MainSheet = 0.8; C.Tiller = 0.0;
	FDrillContext Ctx;
	Ctx.bBackJib = true;
	for (int32 I = 0; I < int32(90 * PhysicsHz) && Drill.IsActive(); ++I)
	{
		if (I == int32(6 * PhysicsHz)) C.Tiller = 0.3;
		Boat.Step(PhysicsDt, C, Wind);
		Drill.Update(Boat, Ctx, PhysicsDt);
	}
	AddInfo(Drill.GetStatus());
	TestTrue(TEXT("Hove to within 90 s and held it 20 s"), Drill.IsComplete());
	{
		// #603: heave-to's steps follow her state. Hove to (step 4), then the jib let go and the sheets trimmed: past 3 kn
		// the list is back on backing the jib, not latched on "Stay hove to".
		FBoatModel Again;
		Again.Reset(0.0, 0.0, -45.0 * kDegToRad, 4.0 * kKnot);
		FAutopilot Helm;
		Helm.TargetTWADeg = 45.0;
		FAutoTrim T2 = ScriptedTrim();
		FBoatControls C2;
		C2.MainSheet = C2.JibSheet = 0.2;
		for (int32 I = 0; I < int32(30 * PhysicsHz); ++I) { C2 = T2.Update(Again, C2, PhysicsDt); C2.Tiller = Helm.Update(Again); Again.Step(PhysicsDt, C2, Wind); }
		FDrillRunner Hove;
		Hove.Start(ESailingDrill::HeaveTo, Again, 0.0);
		C2.bBackJib = true; C2.JibSheet = 0.1; C2.MainSheet = 0.8; C2.Tiller = 0.0;
		FDrillContext Backed;
		Backed.bBackJib = true;
		bool bHeld = false;
		for (int32 I = 0; I < int32(60 * PhysicsHz) && !bHeld; ++I)
		{
			if (I == int32(6 * PhysicsHz)) C2.Tiller = 0.3;
			Again.Step(PhysicsDt, C2, Wind);
			Hove.Update(Again, Backed, PhysicsDt);
			bHeld = Hove.GetStep() == 4;
		}
		TestTrue(TEXT("Hove to: on \"Stay hove to\""), bHeld);
		C2.bBackJib = false;
		FDrillContext Released;
		double Knots = 0.0;
		int32 StepAfter = 4;
		for (int32 I = 0; I < int32(40 * PhysicsHz) && Hove.IsActive(); ++I)
		{
			C2 = T2.Update(Again, C2, PhysicsDt);
			C2.Tiller = Helm.Update(Again);
			Again.Step(PhysicsDt, C2, Wind);
			Hove.Update(Again, Released, PhysicsDt);
			Knots = Again.GetTelemetry().BoatSpeed / kKnot;
			StepAfter = Hove.GetStep();
			if (Knots > 3.0) break;
		}
		AddInfo(FString::Printf(TEXT("Jib released: %.1f kn, step %d"), Knots, StepAfter));
		TestTrue(TEXT("Jib released and sailing past 3 kn: the list goes back to backing the jib"), Knots > 3.0 && StepAfter <= 1);
	}
	{
		// #603: return and dock's step is her speed far from the dock: slowed under 1.5 kn (step 1, "luff to slow down"),
		// then sailing on past 1.5 kn again, the list goes back to step 0 (the approach), not latched on step 1.
		FBoatModel Dock;
		Dock.Reset(0.0, 0.0, 90.0 * kDegToRad, 4.0 * kKnot);
		FDrillRunner Run;
		Run.Start(ESailingDrill::ReturnAndDock, Dock, 0.0);
		FAutopilot Hold;
		Hold.TargetTWADeg = 90.0;
		FAutoTrim Sheets = ScriptedTrim();
		FBoatControls DC;
		auto Sail = [&](bool bLetFly, TFunctionRef<bool(double)> Until)
		{
			for (int32 I = 0; I < int32(90 * PhysicsHz); ++I)
			{
				DC = Sheets.Update(Dock, DC, PhysicsDt);
				if (bLetFly) DC.MainSheet = DC.JibSheet = 1.0;
				Hold.TargetTWADeg = bLetFly ? 15.0 : 90.0;   // shoot up toward the wind to stop, bear away to go
				DC.Tiller = Hold.Update(Dock);
				Dock.Step(PhysicsDt, DC, Wind);
				Run.Update(Dock, FDrillContext(), PhysicsDt);
				if (Until(Dock.GetTelemetry().BoatSpeed / kKnot)) return true;
			}
			return false;
		};
		TestTrue(TEXT("Return and dock: shot up with the sheets free, she slows under 1.5 kn"), Sail(true, [](double Kn) { return Kn < 1.2; }));
		TestEqual(TEXT("... on step 1 (slowed)"), Run.GetStep(), 1);
		TestTrue(TEXT("... borne away and sheeted in, she is back over 1.5 kn"), Sail(false, [](double Kn) { return Kn > 2.0; }));
		TestEqual(TEXT("... and the list is back on step 0 (the approach)"), Run.GetStep(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTriangleTest, "SailingSim.Drills.SailATriangle", Flags)
bool FSailingTriangleTest::RunTest(const FString& Parameters)
{
	const FWindField Wind = WindFrom(10.0, 0.0);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, -60.0 * kDegToRad, 4.0 * kKnot);
	FDrillRunner Drill;
	Drill.Start(ESailingDrill::SailATriangle, Boat, 0.0);
	FAutoTrim Trim = ScriptedTrim();
	FAutopilot Pilot;
	FBoatControls C;
	int32 Tack = 1;
	// A simple helmsman: steer for the mark; if it is in the no-go zone, sail close-hauled and tack on the layline.
	for (int32 I = 0; I < int32(900 * PhysicsHz) && Drill.IsActive(); ++I)
	{
		const Vec3 O = Boat.OriginPosition();
		const FVector2D M = Drill.GetMarks()[Drill.GetNextMark()];
		const double Bearing = FMath::Atan2(M.Y - O.Y, M.X - O.X);
		const double MarkTwa = FMath::RadiansToDegrees(WrapAngle(0.0 - Bearing));
		if (FMath::Abs(MarkTwa) < 46.0)
		{
			if (FMath::Abs(MarkTwa) > 2.0 && FMath::Sign(MarkTwa) != Tack && FMath::Abs(MarkTwa) > 44.0) Tack = -Tack;
			Pilot.TargetTWADeg = 45.0 * Tack;
		}
		else
		{
			Pilot.TargetTWADeg = MarkTwa;
			Tack = MarkTwa > 0.0 ? 1 : -1;
		}
		C = Trim.Update(Boat, C, PhysicsDt);
		C.Tiller = Pilot.Update(Boat);
		Boat.Step(PhysicsDt, C, Wind);
		Drill.Update(Boat, FDrillContext(), PhysicsDt);
	}
	AddInfo(Drill.GetStatus());
	TestTrue(TEXT("Rounded all three marks within 15 minutes"), Drill.IsComplete());
	return true;
}

namespace
{
	/** What a careful helmsman aims for on a final approach: slower the closer they get (m/s). */
	double ApproachSpeed(double Distance) { return FMath::Clamp(0.06 * Distance, 0.35, 2.0); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOverboardTest, "SailingSim.Drills.CrewOverboard", Flags)
bool FSailingOverboardTest::RunTest(const FString& Parameters)
{
	// Quick-stop: head up, circle back and stop alongside, steered by a scripted helmsman.
	const FWindField Wind = WindFrom(10.0, 0.0);
	// #603: started on a boat just Reset (as the pawn does), on either tack, two and a half seconds of sailing straight on count
	// no tack: the list stays on its first step (the audit's port start opened on step 3 with 1 and 2 ticked).
	for (const double HeadingDeg : { -100.0, 100.0, -60.0, 60.0 })
	for (const ESailingDrill Kind : { ESailingDrill::CrewOverboardQuickStop, ESailingDrill::CrewOverboardFigureEight })
	{
		FBoatModel Straight;
		Straight.Reset(0.0, 0.0, HeadingDeg * kDegToRad, 5.0 * kKnot);
		FDrillRunner Run;
		Run.Start(Kind, Straight, 0.0);
		FAutoTrim StraightTrim = ScriptedTrim();
		FBoatControls SC;
		int32 MaxStep = 0;
		for (int32 I = 0; I < int32(2.5 * PhysicsHz); ++I)
		{
			SC = StraightTrim.Update(Straight, SC, PhysicsDt);
			SC.Tiller = 0.0;
			Straight.Step(PhysicsDt, SC, Wind);
			Run.Update(Straight, FDrillContext(), PhysicsDt);
			MaxStep = FMath::Max(MaxStep, Run.GetStep());
		}
		TestEqual(FString::Printf(TEXT("%s from a heading of %.0f: no tack counted, still on the first step"), DrillName(Kind), HeadingDeg), MaxStep, 0);
	}
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, -100.0 * kDegToRad, 5.0 * kKnot);
	FDrillRunner Drill;
	Drill.Start(ESailingDrill::CrewOverboardQuickStop, Boat, 0.0);
	FAutoTrim Trim = ScriptedTrim();
	FAutopilot Pilot;
	Pilot.MaxTiller = 0.7;
	FBoatControls C;
	bool bBelow = false, bStepBack = false;
	TArray<int32> StepsSeen;
	double T = 0.0;
	for (int32 I = 0; I < int32(240 * PhysicsHz) && Drill.IsActive(); ++I, T += PhysicsDt)
	{
		const Vec3 O = Boat.OriginPosition();
		const FVector2D Dmy = Drill.GetDummy();
		const double Dist = FVector2D::Distance(FVector2D(O.X, O.Y), Dmy);
		// Get well downwind of the person first, then come back up on a close reach so luffing can stop the boat.
		// (The wind blows from +X here.)
		if (!bBelow && O.X < Dmy.X - 25.0 && FMath::Abs(O.Y - Dmy.Y) < 25.0) bBelow = true;
		const FVector2D Aim = bBelow ? Dmy : Dmy - FVector2D(35.0, 0.0);
		const double Bearing = FMath::Atan2(Aim.Y - O.Y, Aim.X - O.X);
		const double MarkTwa = FMath::RadiansToDegrees(WrapAngle(0.0 - Bearing));
		if (T < 6.0)
		{
			Pilot.TargetTWADeg = -150.0; // keep going a moment, then circle
		}
		else
		{
			// Steer at the aim point, never higher than 50 degrees off the wind until the last few lengths, then shoot
			// up toward the wind so the luffing sails stop the boat.
			const double Sign = MarkTwa >= 0.0 ? 1.0 : -1.0;
			Pilot.TargetTWADeg = Sign * FMath::Max(FMath::Abs(MarkTwa), bBelow && Dist < 20.0 ? 0.0 : 50.0);
		}
		C = Trim.Update(Boat, C, PhysicsDt);
		// Final approach: luff to bleed speed, trimming in only to keep creeping toward them.
		if (bBelow && Dist < 40.0 && Boat.GetTelemetry().BoatSpeed > ApproachSpeed(Dist)) { C.MainSheet = 1.0; C.JibSheet = 1.0; }
		C.Tiller = Pilot.Update(Boat);
		Boat.Step(PhysicsDt, C, Wind);
		const int32 Before = Drill.GetStep();
		Drill.Update(Boat, FDrillContext(), PhysicsDt);
		// #603: the list never goes back (the person drifting past 15 m had put "approach" back to "keep turning").
		if (Drill.IsActive() && Drill.GetStep() < Before) { bStepBack = true; }
		StepsSeen.AddUnique(Drill.GetStep());
	}
	AddInfo(Drill.GetStatus());
	TestFalse(TEXT("The step list never went back"), bStepBack);
	TestTrue(TEXT("Every step was shown on the way"), StepsSeen.Contains(0) && StepsSeen.Contains(1) && StepsSeen.Contains(2));
	TestTrue(TEXT("Recovered the person overboard (stopped within 3 m)"), Drill.IsComplete());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDockingTest, "SailingSim.Drills.ReturnAndDock", Flags)
bool FSailingDockingTest::RunTest(const FString& Parameters)
{
	// A dock 60 m ahead, wind from ahead-ish: approach on a close reach, luff to slow, get lines on.
	std::vector<FObstacleSegment> Dock(1);
	Dock[0].AX = 60.0; Dock[0].AY = -30.0; Dock[0].BX = 60.0; Dock[0].BY = 30.0;
	const FWindField Wind = WindFrom(8.0, 30.0);
	FBoatModel Boat;
	Boat.SetObstacles(&Dock);
	Boat.Reset(0.0, 0.0, -20.0 * kDegToRad, 3.0 * kKnot);
	FDrillRunner Drill;
	Drill.Start(ESailingDrill::ReturnAndDock, Boat, 30.0 * kDegToRad);
	FBoatControls C;
	FAutoTrim Trim = ScriptedTrim();
	double MaxContact = 0.0;
	bool bTied = false;
	for (int32 I = 0; I < int32(180 * PhysicsHz) && Drill.IsActive(); ++I)
	{
		const Vec3 O = Boat.OriginPosition();
		const double ToDock = 60.0 - O.X;
		// Steer for the dock, luffing the sails as it gets close; turn alongside at the end.
		const double Heading = ToDock > 8.0 ? FMath::Atan2(0.0 - O.Y, ToDock) : 90.0 * kDegToRad;
		C.Tiller = Clamp(2.0 * WrapAngle(Heading - Boat.GetTelemetry().Heading) - 1.0 * Boat.GetState().AngularVelocity.Z, -0.6, 0.6);
		const double Tiller = C.Tiller;
		C = Trim.Update(Boat, C, PhysicsDt);
		C.Tiller = Tiller;
		if (ToDock < 60.0 && Boat.GetTelemetry().BoatSpeed > ApproachSpeed(ToDock)) { C.MainSheet = 1.0; C.JibSheet = 1.0; }
		Boat.Step(PhysicsDt, C, Wind);
		if (Boat.GetTelemetry().bCollision) MaxContact = FMath::Max(MaxContact, Boat.GetTelemetry().BoatSpeed / kKnot);
		if (!bTied && Boat.GetTelemetry().BoatSpeed < 1.0 * kKnot && ToDock < 4.0)
		{
			Boat.GetMooringLines() = FindDockLines(Boat, Dock);
			bTied = !Boat.GetMooringLines().empty();
		}
		FDrillContext Ctx;
		Ctx.bTiedUp = bTied;
		Ctx.MaxContactSpeed = MaxContact;
		Drill.Update(Boat, Ctx, PhysicsDt);
	}
	AddInfo(Drill.GetStatus());
	TestTrue(TEXT("Docked: lines on"), Drill.IsComplete() && bTied);
	TestTrue(TEXT("Gentle contact (under 1.5 kn)"), MaxContact < 1.5);
	return true;
}


/**
 * Free Sail job: the Club Racer tier's Sunfish lessons (Content/Career/career.json). The Sunfish sails the course and the
 * quick-stop with the same scripted helmsmen as the J/22's drill tests above; their times are what the lessons' gold
 * limits are checked against (gold must be reachable, with room for a person).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSunfishLessonsTest, "SailingSim.Drills.SunfishLessons", Flags)
bool FSailingSunfishLessonsTest::RunTest(const FString& Parameters)
{
	const FBoatConfig Sunfish = FBoatConfig::Make(EBoatType::Sunfish);
	double TriangleSeconds = 0.0, QuickStopSeconds = 0.0;
	{
		// #604 (FDrillContacts, GraceMeters 5 m here): tied up nothing counts; in the cast-off grace (until 5 m off) only a
		// ram counts (a fresh touch after 1 s clear at 1 kn or more); past it a touch counts once she makes 0.3 kn net over
		// 2 s, flicker within a second is one touch; a ram's hardest is its hull speed, a net touch's its net speed.
		const double Dt = 1.0 / 60.0;
		struct FMover { FDrillContacts C; FVector2D P = FVector2D::ZeroVector; };
		auto Run = [Dt](FMover& M, int32 Frames, double Kn, bool bTied, TFunctionRef<bool(int32)> Touch)
		{
			for (int32 I = 0; I < Frames; ++I) { M.P.X += Kn * kKnot * Dt; M.C.Update(Touch(I), bTied, Kn, M.P, Dt); }
		};
		auto Never = [](int32) { return false; };
		auto Always = [](int32) { return true; };
		FMover Rub;
		Run(Rub, 50, 0.0, true, [](int32 I) { return I % 2 == 0 || I > 40; });
		TestEqual(TEXT("Tied up: fifty frames of rubbing count no touch"), Rub.C.Collisions, 0);
		Run(Rub, 60, 0.3, false, [](int32 I) { return I % 3 != 0; });
		TestEqual(TEXT("Cast off, creeping along the dock: the flicker counts nothing"), Rub.C.Collisions, 0);
		Run(Rub, 40, 2.0, false, Always);   // a lurch at 2 kn, carried on from the dock (not fresh): still the grace
		TestEqual(TEXT("A lurch against the dock in the grace: nothing"), Rub.C.Collisions, 0);
		Run(Rub, 400, 1.5, false, Always);
		Run(Rub, 30, 1.5, false, Never);
		TestTrue(TEXT("Scraped on out of the slip at 1.5 kn: past 5 m"), Rub.C.IsGraceOver());
		TestEqual(TEXT("... the carried rub counts once"), Rub.C.Collisions, 1);
		TestTrue(FString::Printf(TEXT("... its hardest the net 1.5 (%.2f)"), Rub.C.MaxKnots), FMath::IsNearlyEqual(Rub.C.MaxKnots, 1.5, 0.1));
		FMover Back;   // cast off, drifted clear 6 m (past the grace), then back onto the dock at 0.4 kn: one touch
		Run(Back, 1, 0.0, true, Always);
		Run(Back, 1700, 0.4, false, Never);
		TestTrue(TEXT("Drifted 6 m clear: the grace is over"), Back.C.IsGraceOver());
		Run(Back, 400, -0.4, false, [](int32 I) { return I >= 300; });
		TestEqual(TEXT("... drifting back onto the dock at 0.4 kn: one touch"), Back.C.Collisions, 1);
		FMover Slide;   // under way, sliding along a finger at 0.35 kn with the contact flickering for 10 s: one touch
		Run(Slide, 300, 0.35, false, Never);
		Run(Slide, 600, 0.35, false, [](int32 I) { return I % 7 < 3; });
		TestEqual(TEXT("Sliding along a finger, contact flickering for 10 s: one touch"), Slide.C.Collisions, 1);
		FMover Drift;   // drifting at 0.2 kn against the dock: nothing
		Run(Drift, 240, 0.2, false, Never);
		Run(Drift, 600, 0.2, false, [](int32 I) { return I % 5 < 2; });
		TestEqual(TEXT("Drifting against the dock at 0.2 kn: no touch"), Drift.C.Collisions, 0);
		FMover Away;   // off the dock (9 m): a 1.5 kn ram, then 2 s clear and a 0.8 kn touch on the net: two
		Run(Away, 1, 0.0, true, Never);
		Run(Away, 360, 3.0, false, Never);
		Run(Away, 30, 1.5, false, Never);   // slowed to 1.5 kn before the dock
		Run(Away, 30, 1.5, false, Always);
		Run(Away, 120, 1.0, false, Never);
		Run(Away, 30, 0.8, false, Always);
		TestEqual(TEXT("Off the dock: two touches 2 s apart"), Away.C.Collisions, 2);
		TestTrue(FString::Printf(TEXT("... the hardest the ram's 1.5 (%.2f)"), Away.C.MaxKnots), FMath::IsNearlyEqual(Away.C.MaxKnots, 1.5, 0.05));
		FMover Ram;   // in the grace: reversed off, then driven into the dock at 1.5 kn (net over 2 s near zero): a ram on its approach
		Run(Ram, 1, 0.0, true, Never);
		Run(Ram, 120, 0.0, false, Never);
		Run(Ram, 60, -1.0, false, Never);
		Run(Ram, 50, 1.5, false, Never);
		TestTrue(FString::Printf(TEXT("Ram: the net over 2 s is low (%.2f kn)"), Ram.C.NetKnots()), Ram.C.NetKnots() < FDrillContacts::TouchKnots);
		Run(Ram, 20, 1.5, false, Always);
		TestEqual(TEXT("Reversed, then rammed at 1.5 kn in the grace: one touch"), Ram.C.Collisions, 1);
		TestTrue(FString::Printf(TEXT("... the hardest 1.5 (%.2f)"), Ram.C.MaxKnots), FMath::IsNearlyEqual(Ram.C.MaxKnots, 1.5, 0.05));
		FMover Head;   // cast off and driven ahead into the slip's head at 1.2 kn after 2 s clear: a ram in the grace
		Run(Head, 1, 0.0, true, Always);
		Run(Head, 120, 0.3, false, Never);
		TestFalse(TEXT("Still in the grace (0.6 m off)"), Head.C.IsGraceOver());
		Run(Head, 30, 1.2, false, Never);
		Run(Head, 20, 1.2, false, Always);
		TestEqual(TEXT("... and driving into the slip's head at 1.2 kn counts"), Head.C.Collisions, 1);
		FMover Lying;   // under way: a touch on the net at 1 kn, then lying alongside, the hull speed spiking to 2.4 kn
		Run(Lying, 120, 1.0, false, Never);
		Run(Lying, 1, 0.8, false, Always);
		for (int32 I = 0; I < 300; ++I) { Lying.C.Update(true, false, I % 10 == 0 ? 2.4 : 0.1, Lying.P, Dt); }
		TestEqual(TEXT("Lying alongside after a touch: still one"), Lying.C.Collisions, 1);
		TestTrue(FString::Printf(TEXT("... its hardest the net speed, not the 2.4 kn spikes in its first 0.5 s (%.2f)"), Lying.C.MaxKnots), Lying.C.MaxKnots > 0.5 && Lying.C.MaxKnots < 1.1);
		FMover Spike;   // a fresh touch at 0.3 kn after 1 s clear, the spring's 2.4 kn spike on its third frame: no ram
		Run(Spike, 1, 0.0, true, Never);
		Run(Spike, 90, 0.3, false, Never);
		Run(Spike, 2, 0.3, false, Always);
		Spike.C.Update(true, false, 2.4, Spike.P, Dt);
		Run(Spike, 20, 0.3, false, Always);
		TestEqual(TEXT("A 0.3 kn touch with a 2.4 kn spring spike, in the grace: not a ram"), Spike.C.Collisions, 0);
		FMover SpikePast;   // the same past the grace: counted on the net (or not), its hardest under 1 kn
		Run(SpikePast, 1, 0.0, true, Never);
		Run(SpikePast, 1300, 0.6, false, Never);
		Run(SpikePast, 120, 0.3, false, Never);
		Run(SpikePast, 2, 0.3, false, Always);
		SpikePast.C.Update(true, false, 2.4, SpikePast.P, Dt);
		Run(SpikePast, 20, 0.3, false, Always);
		TestTrue(FString::Printf(TEXT("... past the grace its hardest is under 1 kn (%.2f)"), SpikePast.C.MaxKnots), SpikePast.C.MaxKnots < 1.0);
		FMover Minute;   // cast off and lying alongside 70 s (past the 60 s timeout, but never clear), then 1 kn along the face 2 s
		Run(Minute, 1, 0.0, true, Always);
		Run(Minute, 70 * 60, 0.0, false, Always);
		TestFalse(TEXT("Lying alongside 70 s: still the grace (never clear)"), Minute.C.IsGraceOver());
		Run(Minute, 120, 1.0, false, Always);
		TestEqual(TEXT("... then sliding along the face at 1 kn for 2 s: nothing"), Minute.C.Collisions, 0);
		FMover Underway;   // a drill that starts under way (no cast-off): the first touch counts
		Run(Underway, 60, 0.6, false, [](int32 I) { return I >= 40; });
		TestEqual(TEXT("Under way from the start: a touch counts at once"), Underway.C.Collisions, 1);
	}
	{
		// #604: the Sunfish's leave-the-dock berth at Rush Creek, as the pawn picks it (FindBerth with her config), puts
		// her hull outside the dock (0.2 m off its face; her lines' 0.2 m of slack lets her lie against it, which is why
		// the rub must not count), and tied up with her sail luffing for a minute she counts no touch.
		FLakeData Lake;
		if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
		for (const double WindDeg : { 180.0, 0.0, 90.0, 270.0 })
		{
			FVector2D Berth;
			double Heading = 0.0;
			const double T0 = FPlatformTime::Seconds();
			if (!TestTrue(TEXT("A Sunfish berth near the club"), FindBerth(Lake.Terrain, Lake.Obstacles, FVector2D::ZeroVector, 600.0, WindDeg * kDegToRad, Berth, Heading, Sunfish))) return false;
			AddInfo(FString::Printf(TEXT("FindBerth (Sunfish, wind from %.0f): %.0f ms"), WindDeg, (FPlatformTime::Seconds() - T0) * 1000.0));
			FBoatModel Boat(Sunfish);
			Boat.SetTerrain(&Lake.Terrain);
			Boat.SetObstacles(&Lake.Obstacles);
			Boat.Reset(Berth.X, Berth.Y, Heading, 0.0);
			Boat.GetMooringLines() = FindDockLines(Boat, Lake.Obstacles);
			// The hull's footprint against the nearest dock face (its segment's radius included): never inside it.
			double Clear = 1e9;
			const FVector2D Fwd(FMath::Cos(Heading), FMath::Sin(Heading)), Side(-Fwd.Y, Fwd.X);
			for (const FObstacleSegment& O : Lake.Obstacles)
			{
				if (O.Top > 1.5) continue;
				const FVector2D A(O.AX, O.AY), B(O.BX, O.BY), AB = B - A;
				for (double U = -0.5; U <= 0.5; U += 0.25)
				for (const double V : { -0.5, 0.5 })
				{
					const FVector2D P = Berth + Fwd * (U * Sunfish.LengthOverall) + Side * (V * Sunfish.Beam);
					const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1e-9), 0.0, 1.0);
					Clear = FMath::Min(Clear, FVector2D::Distance(P, A + AB * T) - O.Radius);
				}
			}
			FBoatControls C;
			C.MainSheet = 1.0;   // let fly, luffing at the dock as the lesson starts
			const FWindField Wind = WindFrom(10.0, WindDeg);
			FDrillContacts Contacts;
			Contacts.GraceMeters = Sunfish.LengthOverall;
			int32 RawFrames = 0, LooseFrames = 0;
			const int32 Lines = int32(Boat.GetMooringLines().size());
			auto StepOnce = [&]()
			{
				Boat.Step(PhysicsDt, C, Wind);
				const Vec3 O = Boat.OriginPosition();
				Contacts.Update(Boat.GetTelemetry().bCollision, Boat.GetMooringLines().size() > 0, Boat.GetTelemetry().BoatSpeed / kKnot, FVector2D(O.X, O.Y), PhysicsDt);
			};
			for (int32 I = 0; I < int32(60 * PhysicsHz); ++I) { StepOnce(); RawFrames += Boat.GetTelemetry().bCollision; }
			const int32 TiedCount = Contacts.Collisions;
			// Lines off, still luffing alongside for 30 s (the crew hasn't sheeted in), the wind onto the dock or along it:
			// the flicker and the slow drift along the face count nothing.
			Boat.GetMooringLines().clear();
			double LooseMaxKn = 0.0;
			for (int32 I = 0; I < int32(30 * PhysicsHz); ++I)
			{
				StepOnce();
				LooseFrames += Boat.GetTelemetry().bCollision;
				if (Boat.GetTelemetry().bCollision) LooseMaxKn = FMath::Max(LooseMaxKn, Contacts.NetKnots());
			}
			AddInfo(FString::Printf(TEXT("Wind from %.0f: Sunfish berth (%.1f, %.1f), hull %.2f m clear of the dock, %d lines, %d contact frames in a minute tied up, %d in 30 s cast off and luffing (net over 2 s at most %.2f kn), grace %s, %d counted, %.1f m from the berth"),
				WindDeg, Berth.X, Berth.Y, Clear, Lines, RawFrames, LooseFrames, LooseMaxKn, Contacts.IsGraceOver() ? TEXT("over") : TEXT("still on"), Contacts.Collisions, FVector2D::Distance(FVector2D(Boat.OriginPosition().X, Boat.OriginPosition().Y), Berth)));
			TestTrue(TEXT("The berth puts the hull outside the dock"), Clear >= 0.0);
			TestTrue(TEXT("Her lines reach the dock"), Lines >= 2);
			TestTrue(TEXT("She does lie against the dock tied up (the case being tested)"), RawFrames > 0);
			TestEqual(TEXT("Tied up at her berth for a minute: no touch counted"), TiedCount, 0);
			TestEqual(TEXT("Cast off and luffing alongside 30 s: no touch counted"), Contacts.Collisions, 0);
		}
	}
	{
		const FWindField Wind = WindFrom(10.0, 0.0);
		FBoatModel Boat(Sunfish);
		Boat.Reset(0.0, 0.0, -60.0 * kDegToRad, 3.0 * kKnot);
		FDrillRunner Drill;
		Drill.Start(ESailingDrill::SailATriangle, Boat, 0.0);
		FAutoTrim Trim = ScriptedTrim();
		FAutopilot Pilot;
		FBoatControls C;
		int32 Tack = 1;
		for (int32 I = 0; I < int32(1200 * PhysicsHz) && Drill.IsActive(); ++I)
		{
			const Vec3 O = Boat.OriginPosition();
			const FVector2D M = Drill.GetMarks()[Drill.GetNextMark()];
			const double MarkTwa = FMath::RadiansToDegrees(WrapAngle(0.0 - FMath::Atan2(M.Y - O.Y, M.X - O.X)));
			if (FMath::Abs(MarkTwa) < 46.0)
			{
				if (FMath::Abs(MarkTwa) > 2.0 && FMath::Sign(MarkTwa) != Tack && FMath::Abs(MarkTwa) > 44.0) Tack = -Tack;
				Pilot.TargetTWADeg = 45.0 * Tack;
			}
			else
			{
				Pilot.TargetTWADeg = MarkTwa;
				Tack = MarkTwa > 0.0 ? 1 : -1;
			}
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind);
			Drill.Update(Boat, FDrillContext(), PhysicsDt);
		}
		AddInfo(FString::Printf(TEXT("Sunfish triangle: %s"), *Drill.GetStatus()));
		TestTrue(TEXT("The Sunfish rounds all three marks within 20 minutes"), Drill.IsComplete());
		TriangleSeconds = Drill.GetElapsed();
	}
	{
		const FWindField Wind = WindFrom(10.0, 0.0);
		FBoatModel Boat(Sunfish);
		Boat.Reset(0.0, 0.0, -100.0 * kDegToRad, 4.0 * kKnot);
		FDrillRunner Drill;
		Drill.Start(ESailingDrill::CrewOverboardQuickStop, Boat, 0.0);
		FAutoTrim Trim = ScriptedTrim();
		FAutopilot Pilot;
		Pilot.MaxTiller = 0.7;
		FBoatControls C;
		bool bBelow = false;
		double T = 0.0;
		for (int32 I = 0; I < int32(240 * PhysicsHz) && Drill.IsActive(); ++I, T += PhysicsDt)
		{
			const Vec3 O = Boat.OriginPosition();
			const FVector2D Dmy = Drill.GetDummy();
			const double Dist = FVector2D::Distance(FVector2D(O.X, O.Y), Dmy);
			if (!bBelow && O.X < Dmy.X - 20.0 && FMath::Abs(O.Y - Dmy.Y) < 20.0) bBelow = true;
			const FVector2D Aim = bBelow ? Dmy : Dmy - FVector2D(25.0, 0.0);
			const double MarkTwa = FMath::RadiansToDegrees(WrapAngle(0.0 - FMath::Atan2(Aim.Y - O.Y, Aim.X - O.X)));
			if (T < 4.0) Pilot.TargetTWADeg = -150.0;
			else
			{
				const double Sign = MarkTwa >= 0.0 ? 1.0 : -1.0;
				Pilot.TargetTWADeg = Sign * FMath::Max(FMath::Abs(MarkTwa), bBelow && Dist < 15.0 ? 0.0 : 50.0);
			}
			C = Trim.Update(Boat, C, PhysicsDt);
			if (bBelow && Dist < 30.0 && Boat.GetTelemetry().BoatSpeed > ApproachSpeed(Dist)) { C.MainSheet = 1.0; C.JibSheet = 1.0; }
			C.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind);
			Drill.Update(Boat, FDrillContext(), PhysicsDt);
		}
		AddInfo(FString::Printf(TEXT("Sunfish quick-stop: %s"), *Drill.GetStatus()));
		TestTrue(TEXT("The Sunfish recovers the person overboard"), Drill.IsComplete());
		QuickStopSeconds = Drill.GetElapsed();
	}
	AddInfo(FString::Printf(TEXT("Sunfish: triangle %.0f s, quick-stop %.0f s (the club-racer lessons' gold limits sit above these)"), TriangleSeconds, QuickStopSeconds));
	return true;
}

/**
 * The PC's soak (Nov 3 2026): a Sunfish left in irons at Rush Creek on Easy, free sail, ran off to 1e17 m after about ten
 * minutes and crashed the fetch in HeightAt. Here: the Rush Creek launch spot (where Continue puts her), the lake's
 * terrain and the marina's obstacles, the Afternoon breeze stepping as the game mode steps it, the Sunfish head to wind
 * with nobody on the helm, Realistic and Easy (its helm and trim, as FBoatStepJob runs them), 15 minutes of sim time:
 * she stays finite, under 20 kn, and somewhere on the lake.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSunfishIronsTest, "SailingSim.Lake.InIronsAtLaunch", Flags)
bool FSailingSunfishIronsTest::RunTest(const FString& Parameters)
{
	// The slice's boats left head to wind at the first launch spot, nobody on the helm, Realistic and Easy: Rush Creek
	// (the Sunfish's crash) and Galveston (her hang in UnwindDegrees on a 1e17 heading, after 13 minutes against a pier).
	// Easy is where both went wrong: the Sunfish sails it 15 minutes (her Galveston blow-up came at 13.75), the keelboats
	// 10. Realistic (the boat's own physics) is sailed by the Sunfish only, 10 minutes: about a minute in all.
	struct FIronsBoat { EBoatType Type; const TCHAR* Name; double EasyMinutes; double RealisticMinutes; };
	const FIronsBoat Boats[] = { { EBoatType::Sunfish, TEXT("Sunfish"), 15.0, 10.0 }, { EBoatType::J22, TEXT("J/22"), 10.0, 0.0 },
		{ EBoatType::Catalina22, TEXT("Catalina 22"), 10.0, 0.0 } };
	for (const TCHAR* World : { TEXT("RayHubbard"), TEXT("GalvestonBay") })
	{
		FLakeData Lake;
		if (!TestTrue(FString::Printf(TEXT("%s loads"), World), Lake.Load(FLakeData::DefaultDirectory(), World))) return false;
		if (!TestTrue(TEXT("Launch spots"), Lake.LaunchSpots.Num() > 0)) return false;
		const FLaunchSpot& Spot = Lake.LaunchSpots[0];
		for (const FIronsBoat& Kind : Boats)
		for (const bool bEasy : { false, true })
		{
			const double Minutes = bEasy ? Kind.EasyMinutes : Kind.RealisticMinutes;
			if (Minutes <= 0.0) continue;
			FWeatherSystem Weather;
			Weather.Configure(EWeatherPreset::AfternoonBreeze, 2027, 15.0, Spot.X, Spot.Y);
			FWeatherState W = Weather.Evaluate(0.0);
			FWindParams WP;
			WP.SpeedKnots = W.Wind.SpeedKnots;
			WP.FromDegrees = W.Wind.FromDegrees;
			FWindField Wind(WP);
			FWaveField Waves(7);
			FBoatModel Boat(FBoatConfig::Make(Kind.Type));
			Boat.SetTerrain(&Lake.Terrain);
			Boat.SetObstacles(&Lake.Obstacles);
			Boat.Reset(Spot.X, Spot.Y, W.Wind.FromDegrees * kDegToRad, 0.0);   // head to wind
			FEasyAssists Easy;
			Easy.bEnabled = bEasy;
			FEasyHelm Helm;
			FAutoTrim Trim = ScriptedTrim();
			if (bEasy)
			{
				Easy.ApplyTo(Boat.GetMutableConfig(), Boat.TotalMass());
				Easy.ApplyTo(Trim.Settings);
			}
			FBoatControls C;
			double MaxSpeed = 0.0, MaxFrom = 0.0, T = 0.0;
			bool bFinite = true;
			int32 Contacts = 0;
			for (int32 I = 0; I < int32(Minutes * 60 * PhysicsHz) && bFinite; ++I, T += PhysicsDt)
			{
				if (I % 2 == 0)
				{
					W = Weather.Evaluate(T);
					const Vec3 P = Boat.OriginPosition();
					FWeatherSystem::ApplyToWind(W, Wind, T, P.X, P.Y);
					FWaveParams WvP;
					WvP.WindSpeedKnots = W.Wind.SpeedKnots;
					WvP.WindFromDegrees = W.Wind.FromDegrees;
					WvP.FetchMeters = 3000.0;
					Waves.SetWind(WvP);
					Waves.Update(2.0 * PhysicsDt);
				}
				if (bEasy)
				{
					const double Tiller = C.Tiller;
					C = Trim.Update(Boat, C, PhysicsDt);
					C.Tiller = Tiller;
					Boat.Step(PhysicsDt, Helm.Update(Boat, C, Easy, PhysicsDt), Wind, &Waves);
				}
				else Boat.Step(PhysicsDt, C, Wind, &Waves);
				const Vec3 O = Boat.OriginPosition();
				const Vec3 V = Boat.GetState().Velocity;
				bFinite = FMath::IsFinite(O.X) && FMath::IsFinite(O.Y) && FMath::IsFinite(V.X) && FMath::IsFinite(V.Y) && V.Length() < 100.0;
				MaxSpeed = FMath::Max(MaxSpeed, V.Length() / kKnot);
				MaxFrom = FMath::Max(MaxFrom, FMath::Sqrt(FMath::Square(O.X - Spot.X) + FMath::Square(O.Y - Spot.Y)));
				Contacts += Boat.GetTelemetry().bCollision ? 1 : 0;
			}
			const Vec3 O = Boat.OriginPosition();
			const FString Case = FString::Printf(TEXT("%s, %s, %s"), World, Kind.Name, bEasy ? TEXT("Easy") : TEXT("Realistic"));
			AddInfo(FString::Printf(TEXT("%s: %.0f s, ended at %.1f, %.1f (%.0f m out at most), fastest %.1f kn, in contact %.0f s"), *Case,
				T, O.X, O.Y, MaxFrom, MaxSpeed, Contacts / PhysicsHz));
			TestTrue(FString::Printf(TEXT("%s: finite and under 100 m/s for %.0f minutes"), *Case, Minutes), bFinite);
			TestTrue(FString::Printf(TEXT("%s: never past 20 kn"), *Case), MaxSpeed < 20.0);
			TestTrue(FString::Printf(TEXT("%s: still on the lake"), *Case), MaxFrom < 5000.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLakeLevelTest, "SailingSim.Lake.GaugeLevel", Flags)
bool FSailingLakeLevelTest::RunTest(const FString& Parameters)
{
	// At the gauge reading the water is shallower everywhere by the deficit, and some shoals dry out.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	TestTrue(TEXT("A gauge reading is baked in"), !Lake.LevelDate.IsEmpty() && Lake.LevelFeet > 400.0 && Lake.LevelFeet < 440.0);
	const FLaunchSpot& Club = Lake.LaunchSpots[1];
	const double FullDepth = Lake.Terrain.DepthAt(Club.X, Club.Y);
	const double Low = (Lake.PoolFeet - Lake.LevelFeet) * 0.3048;
	Lake.Terrain.SetLevelBelowPool(Low);
	const double GaugeDepth = Lake.Terrain.DepthAt(Club.X, Club.Y);
	AddInfo(FString::Printf(TEXT("Gauge %s: %.2f ft, %.2f m low; depth off Rush Creek %.1f m at full pool, %.1f m today"), *Lake.LevelDate, Lake.LevelFeet, Low, FullDepth, GaugeDepth));
	TestTrue(TEXT("Depth drops by the deficit"), FMath::Abs((FullDepth - GaugeDepth) - Low) < 0.01);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingClubBerthTest, "SailingSim.Lake.ClubBerth", Flags)
bool FSailingClubBerthTest::RunTest(const FString& Parameters)
{
	// Leave-the-dock starts tied up at Rush Creek: the berth must float the boat, and the lines must reach.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	for (const double WindDeg : { 0.0, 90.0, 180.0, 270.0 })
	{
		FVector2D Berth;
		double Heading = 0.0;
		const double T0 = FPlatformTime::Seconds();
		if (!TestTrue(TEXT("A berth near the club"), FindBerth(Lake.Terrain, Lake.Obstacles, FVector2D::ZeroVector, 600.0, WindDeg * kDegToRad, Berth, Heading))) return false;
		AddInfo(FString::Printf(TEXT("FindBerth (J/22, wind from %.0f): %.0f ms"), WindDeg, (FPlatformTime::Seconds() - T0) * 1000.0));
		// Independent of FindBerth's own settle: the club's J/22 berth is the one off the club's dock, (35, 165) m (club shore
		// detail: with the 1 m shore a face 111 m out first won, and she ground along it).
		TestTrue(FString::Printf(TEXT("The J/22's berth is the club's, near (35, 165) (got %.0f, %.0f)"), Berth.X, Berth.Y), FVector2D::Distance(Berth, FVector2D(35.0, 165.0)) < 10.0);
		FBoatModel Boat;
		Boat.SetTerrain(&Lake.Terrain);
		Boat.SetObstacles(&Lake.Obstacles);
		Boat.Reset(Berth.X, Berth.Y, Heading, 0.0);
		Boat.GetMooringLines() = FindDockLines(Boat, Lake.Obstacles);
		FBoatControls C;
		C.MainSheet = C.JibSheet = 1.0;
		const FWindField Wind = WindFrom(12.0, WindDeg);
		bool bAground = false, bHit = false;
		for (int32 I = 0; I < int32(20 * PhysicsHz); ++I) { Boat.Step(PhysicsDt, C, Wind); bAground |= Boat.GetTelemetry().bAground; bHit |= Boat.GetTelemetry().BoatSpeed > 0.5 * kKnot && Boat.GetTelemetry().bCollision; }
		AddInfo(FString::Printf(TEXT("Wind from %.0f: berth at (%.0f, %.0f) m, %.1f m from the club, %d lines, %.1f m under the keel"), WindDeg, Berth.X, Berth.Y, Berth.Size(),
			int32(Boat.GetMooringLines().size()), Boat.GetTelemetry().DepthUnderKeel));
		TestTrue(TEXT("Lines reach the dock"), Boat.GetMooringLines().size() >= 2);
		TestFalse(TEXT("Afloat at the berth"), bAground);
		TestFalse(TEXT("Lies quietly against the dock"), bHit);
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockLifeTest, "SailingSim.Lake.MarinaActivity", Flags)
bool FDockLifeTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Site loads"),Lake.Load(FLakeData::DefaultDirectory(),TEXT("RayHubbard")))) return false;
	FMarina& M=Lake.Marina;
	TestTrue(TEXT("Dock life is opt-in"),M.bDockLife && !FMarina().bDockLife);
	auto Count=[&](bool Enabled,bool Generated)
	{
		M.bDockLife=Enabled;
		FKitGeometry Kit;
		AMarinaActor::BuildGeometry(M,&Lake.Terrain,[&](const FString&){return Generated;},Kit,true);
		const auto& Wall=Kit[EKitLook::HouseWall];
		TestEqual(TEXT("Props carry finish data"),Wall.Col.Num(),Wall.V.Num());
		TestFalse(TEXT("Finite prop positions"),Wall.V.ContainsByPredicate([](const FVector& P){return P.ContainsNaN();}));
		return Wall.V.Num();
	};
	TestTrue(TEXT("Equipment added to the dock tiles"),Count(true,true)>Count(false,true));
	TestEqual(TEXT("No equipment on replaced structures"),Count(true,false),Count(false,false));
	for (auto& L:M.Walkways) L.Width=1.f;
	for (auto& L:M.Piers) L.Width=1.f;
	for (auto& R:M.Rows) R.Width=1.f;
	TestEqual(TEXT("Narrow decks kept clear"),Count(true,true),Count(false,true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClubDetailsTest, "SailingSim.Lake.MarinaDetails", Flags)
bool FClubDetailsTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Club data loads"),Lake.Load(FLakeData::DefaultDirectory(),TEXT("RayHubbard")))) return false;
	FMarina& M=Lake.Marina;
	TestTrue(TEXT("Club detail is opt-in"),M.bClubDetails && !FMarina().bClubDetails);
	auto Buildings = [](const FString&){return true;};
	FKitGeometry NewKit, Classic;
	AMarinaActor::BuildGeometry(M,&Lake.Terrain,Buildings,NewKit,true);
	TestTrue(TEXT("Rush Creek opts in to the grounds"),M.bClubGrounds && !FMarina().bClubGrounds);
	SailingGround::FMownSource Lawn;
	Lawn.Build(Lake);
	if (TestEqual(TEXT("Only the club gets foot wear"),Lawn.ClubLawns.Num(),1))
	{
		const auto& Site=Lawn.ClubLawns[0];
		const auto P=Site.Centre+Site.Axis*(Site.Half.X+5.);
		TestTrue(TEXT("Walking route follows the rotated clubhouse"),Lawn.LawnDetail(P.X,P.Y)>1.8f);
		TestEqual(TEXT("Distant ground stays unchanged"),Lawn.LawnDetail(P.X+150.,P.Y),0.f);
	}
	M.bClubGrounds=false;
	Lawn.Build(Lake);
	TestTrue(TEXT("Disabling grounds clears lawn data"),Lawn.ClubLawns.IsEmpty());
	FKitGeometry Unfurnished;
	AMarinaActor::BuildGeometry(M,&Lake.Terrain,Buildings,Unfurnished,true);
	TestTrue(TEXT("Grounds add baked scenery"),NewKit[EKitLook::HouseWall].V.Num()>Unfurnished[EKitLook::HouseWall].V.Num());
	M.bClubDetails=false;
	AMarinaActor::BuildGeometry(M,&Lake.Terrain,Buildings,Classic,true);
	TestTrue(TEXT("New club includes the metal roof"),NewKit[EKitLook::HouseRoof].V.Num()>0);
	TestTrue(TEXT("Classic pool remains available"),!Classic[EKitLook::PoolWater].V.IsEmpty());
	TestTrue(TEXT("Pool surface, shutters and glass baked"),NewKit[EKitLook::PoolWater].V.IsEmpty() &&
		NewKit[EKitLook::HouseWall].V.Num()>Classic[EKitLook::HouseWall].V.Num());
	TestEqual(TEXT("Fixture positions retained in number"),NewKit.Lights.Num(),Classic.Lights.Num());
	for (const FKitSection& Sec : NewKit.Sections)
	{
		TestEqual(TEXT("All vertices have finish data"),Sec.Col.Num(),Sec.V.Num());
		TestFalse(TEXT("Finite positions"),Sec.V.ContainsByPredicate([](const FVector& V){return V.ContainsNaN();}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingMarinaTest, "SailingSim.Lake.Marina", Flags)
bool FSailingMarinaTest::RunTest(const FString& Parameters)
{
	// Visual V6: the drawn marina (AMarinaActor) and the physics see the same docks; the home slip floats a J/22.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FMarina& M = Lake.Marina;
	if (!TestTrue(TEXT("Marina loads"), M.IsLoaded())) return false;
	TestEqual(TEXT("Existing Rush Creek tile paths"), M.TilePrefix, FString(TEXT("Marina")));
	TestTrue(TEXT("Rush Creek uses graded armour"), M.Habitat.ArmourM >= 0.45f && M.Habitat.ArmourM <= 1.6f);
	TestTrue(TEXT("Rush Creek uses gravel patches"), M.Habitat.Shingle > 0.f && M.Habitat.Shingle <= 1.f);
	const FMarina DefaultMarina;
	TestEqual(TEXT("Unconfigured marina keeps original breakwater"), DefaultMarina.Habitat.ArmourM, 0.f);
	TestEqual(TEXT("Unconfigured bank keeps original cover"), DefaultMarina.Habitat.Shingle, 0.f);
	TestEqual(TEXT("Natural bank additions are opt-in"),
		DefaultMarina.Habitat.Cuts + DefaultMarina.Habitat.Drift + DefaultMarina.Habitat.Understory, 0.f);
	for (float Cover : {M.Habitat.Cuts, M.Habitat.Drift, M.Habitat.Understory})
		TestTrue(TEXT("Rush Creek loads natural bank settings"), Cover > 0.f && Cover <= 1.f);
	FShoreGroves Stand, Repeat;
	Stand.Build(Lake, ETreeRegion::CrossTimbers);
	Repeat.Build(Lake, ETreeRegion::CrossTimbers);
	TestTrue(TEXT("Stable groups across rebuilds"), Stand.Centres.Num()>0 && Stand.Centres==Repeat.Centres);
	TestTrue(TEXT("Club has both canopy and understory"), !Stand.Trees.IsEmpty() && !Stand.Plants.IsEmpty());
	TestTrue(TEXT("Local grove budget"), Stand.Centres.Num()<=80 && Stand.Trees.Num()<=240 && Stand.Plants.Num()<=2800);
	for (const auto& Tree : Stand.Trees)
	{
		TestTrue(TEXT("Grove roots above pool"), Tree.Ground-Lake.Terrain.GetLevelBelowPool()>0.75);
		TestTrue(TEXT("Regional species"), Tree.Species!=ETreeSpecies::SaltCedar);
	}
	for (const auto& Plant : Stand.Plants)
		TestTrue(TEXT("Shrubs on dry ground"), Lake.Terrain.HeightAt(Plant.Position.X,Plant.Position.Y)-Lake.Terrain.GetLevelBelowPool()>0.45);
	Lake.Marina.Habitat.Grove = Lake.Marina.Habitat.Brush = 0.f;
	Repeat.Build(Lake, ETreeRegion::CrossTimbers);
	TestTrue(TEXT("Other sites opt in"), Repeat.Centres.IsEmpty() && Repeat.Trees.IsEmpty() && Repeat.Plants.IsEmpty());
	TestEqual(TEXT("Other lakes have their own marina tiles"), FMarina::TileKey(TEXT("TestLake")), FString(TEXT("Marina_TestLake")));
	TestTrue(TEXT("Over a hundred slips"), M.Slips.Num() > 100);
	if (!TestTrue(TEXT("Home slip"), M.HomeSlip != INDEX_NONE)) return false;
	const FMarinaSlip& Home = M.Slips[M.HomeSlip];
	TestFalse(TEXT("Home slip is free"), Home.bOccupied);
	auto Covered = [&](const FVector2D& P, double Clear)
	{
		for (const FObstacleSegment& O : Lake.Obstacles)
		{
			const FVector2D A(O.AX, O.AY), B(O.BX, O.BY);
			const FVector2D AB = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1e-9), 0.0, 1.0);
			if (FVector2D::Distance(P, A + AB * T) <= O.Radius + Clear) return true;
		}
		return false;
	};
	int32 Missing = 0, Shallow = 0;
	M.ForEachObstacleLine([&](const TArray<FVector2D>& Pts, const FString&, float)
	{
		for (int32 I = 1; I < Pts.Num(); ++I)
			for (double T = 0.0; T <= 1.0; T += 0.1) Missing += Covered(FMath::Lerp(Pts[I - 1], Pts[I], T), 0.05) ? 0 : 1;
	});
	for (const FMarinaSlip& S : M.Slips) Shallow += Lake.Terrain.HeightAt(S.Center.X, S.Center.Y) > -1.2 ? 1 : 0;
	const double HomeDepth = -Lake.Terrain.HeightAt(Home.Center.X, Home.Center.Y);
	AddInfo(FString::Printf(TEXT("%d slips (%d occupied), home %s at (%.1f, %.1f) in %.1f m; %d slips under 1.2 m"), M.Slips.Num(),
		M.Slips.FilterByPredicate([](const FMarinaSlip& S) { return S.bOccupied; }).Num(), *Home.Id, Home.Center.X, Home.Center.Y, HomeDepth, Shallow));
	TestEqual(TEXT("Every drawn deck is an obstacle"), Missing, 0);
	TestTrue(TEXT("The home slip floats a J/22"), HomeDepth > 1.2);
	// Club docks pass 3: the launch ramp starts on dry ground, and only its dry part stops a boat.
	if (TestEqual(TEXT("One launch ramp"), M.Ramps.Num(), 1))
	{
		const FMarinaRamp& R = M.Ramps[0];
		const FVector2D Head = 0.5 * (R.In + R.Out), Wet = Head + R.Dir * (R.DryLength() + 3.0);
		AddInfo(FString::Printf(TEXT("Ramp head %.2f m up at (%.1f, %.1f), dry for %.1f of %.0f m"), R.Top, Head.X, Head.Y, R.DryLength(), R.Length));
		TestTrue(TEXT("The ramp's head is on dry ground"), Lake.Terrain.HeightAt(Head.X, Head.Y) > 0.25);  // the slab's bed, 5 cm under a Top of 0.35 m at least
		TestTrue(TEXT("The ramp runs down into the water"), R.DryLength() > 1.0 && R.DryLength() < R.Length);
		TestTrue(TEXT("The ramp's dry part is an obstacle"), Covered(Head + R.Dir * (0.5 * R.DryLength()), 0.0));
		TestFalse(TEXT("The submerged slab is not"), Covered(Wet, 0.0));
		// docs/ramp-cut (Bean, Nov 13 2026): a real grade, the slab level across its width and the ground cut or filled to
		// it. Along its centre line and both edges the ground is the slab's bed (5 cm under the concrete, FLakeData's ground
		// patch), never over the slab (a corner buried in the bank) and never far under it (a deck out over the water); past
		// the kerbs and the patch's margin the bank is its own. The bank's own height tells how deep the cut and fill go.
		const FVector2D Side(-R.Dir.Y, R.Dir.X);
		const double Grade = (R.Top - FMarinaRamp::Foot) / R.Length;
		TestTrue(FString::Printf(TEXT("The ramp's grade is a real one (%.1f %%)"), 100.0 * Grade), Grade > 0.115 && Grade < 0.155);
		double Over = 0.0, Under = 0.0, Cut = 0.0, Fill = 0.0, Spread = 0.0;
		for (const double S : { -0.5 * FMarinaRamp::Width, 0.0, 0.5 * FMarinaRamp::Width })
		{
			for (double D = 0.0; D <= R.Length; D += 0.5)
			{
				const FVector2D P = Head + R.Dir * D + Side * S;
				const double Bed = Lake.Terrain.HeightAt(P.X, P.Y), Bank = Lake.Terrain.NaturalHeightAt(P.X, P.Y), Z = R.ZAt(D);
				Over = FMath::Max(Over, Bed - Z);
				Under = FMath::Max(Under, Z - Bed);
				Cut = FMath::Max(Cut, Bank - Z);
				Fill = FMath::Max(Fill, Z - Bank);
			}
		}
		// Three metres out from either kerb (past the 1.5 m margin) the ground is the bank's.
		for (const double S : { -0.5 * FMarinaRamp::Width - FMarinaRamp::KerbWidth - 3.0, 0.5 * FMarinaRamp::Width + FMarinaRamp::KerbWidth + 3.0 })
		{
			for (double D = 0.0; D <= R.Length; D += 1.0)
			{
				const FVector2D P = Head + R.Dir * D + Side * S;
				Spread = FMath::Max(Spread, FMath::Abs(Lake.Terrain.HeightAt(P.X, P.Y) - Lake.Terrain.NaturalHeightAt(P.X, P.Y)));
			}
		}
		AddInfo(FString::Printf(TEXT("Ramp slab %.1f m at %.1f %%: bed at most %.2f m over it, %.2f m under it; cut %.2f m into the bank, fill %.2f m; %.3f m off the bank 3 m out"),
			R.Length, 100.0 * Grade, Over, Under, Cut, Fill, Spread));
		TestTrue(TEXT("The ground never covers the slab (centre line and both edges)"), Over < 0.02);
		TestTrue(TEXT("The slab lies on its bed (never 0.1 m over the ground)"), Under < 0.1);
		TestTrue(TEXT("The slab is cut into the bank somewhere"), Cut > 0.1);
		TestTrue(TEXT("The cut and the fill stay modest (under 2 m)"), Cut < 2.0 && Fill < 2.0);
		TestTrue(TEXT("The patch doesn't reach 3 m past the kerbs"), Spread < 0.001);
	}
	// Moored in the home slip, the boat lies between its fingers without touching them.
	FBoatModel Boat;
	Boat.SetTerrain(&Lake.Terrain);
	Boat.SetObstacles(&Lake.Obstacles);
	Boat.Reset(Home.Center.X, Home.Center.Y, FMath::DegreesToRadians(Home.HeadingDeg), 0.0);
	Boat.GetMooringLines() = FindDockLines(Boat, Lake.Obstacles);
	FBoatControls C;
	bool bHit = false;
	const FWindField Wind = WindFrom(8.0, 180.0);
	for (int32 I = 0; I < int32(20 * PhysicsHz); ++I)
	{
		Boat.Step(PhysicsDt, C, Wind);
		const bool bNow = Boat.GetTelemetry().BoatSpeed > 0.5 * kKnot && Boat.GetTelemetry().bCollision;
		if (bNow && !bHit)
		{
			AddInfo(FString::Printf(TEXT("Struck at %.2f s, (%.2f, %.2f) heading %.0f, speed %.2f m/s, %d lines"), I * PhysicsDt, Boat.GetState().Position.X, Boat.GetState().Position.Y,
				FMath::RadiansToDegrees(Boat.GetTelemetry().Heading), Boat.GetTelemetry().BoatSpeed, int32(Boat.GetMooringLines().size())));
		}
		bHit |= bNow;
	}
	TestTrue(TEXT("Lines reach the fingers"), Boat.GetMooringLines().size() >= 2);
	TestFalse(TEXT("Lies quietly in the home slip"), bHit);
	return true;
}

/**
 * docs/ramp-cut: FGroundPatch alone, on a synthetic sloping bank. Inside the slab's plan the ground is the slab's plane
 * (cut or fill), at its edge still the slab, across the margin a smooth return, past the margin the bank untouched; a
 * second patch over the first wins where they overlap; and the slab is fixed to the bank, so with the lake level moved
 * after the patch was laid the patched ground moves with the bank (the water's frame), not with the water.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGroundPatchTest, "SailingSim.Physics.GroundPatch", Flags)
bool FSailingGroundPatchTest::RunTest(const FString& Parameters)
{
	// A 200 x 200 m bank at 10 m cells falling 15 % east (+Y) and 3 % north: 2 m up at the origin.
	constexpr int32 Rows = 21, Cols = 21;
	std::vector<float> H;
	for (int32 R = 0; R < Rows; ++R)
		for (int32 C = 0; C < Cols; ++C) H.push_back(float(2.0 - 0.03 * (R * 10.0) - 0.15 * (C * 10.0)));
	FLakeTerrain T;
	T.InitSynthetic(Rows, Cols, 10.0, 0.0, 0.0, H);
	FGroundPatch P;
	P.HeadX = 100.0; P.HeadY = 50.0;       // the bank is 2 - 3 - 7.5 = -8.5 m here: the slab is laid well up on fill
	P.DirX = 0.0; P.DirY = 1.0;            // down the ramp east, down the bank
	P.Length = 15.0; P.HalfWidth = 2.7; P.Z0 = -8.0; P.Z1 = -10.1; P.Margin = 1.5;
	T.AddGroundPatch(P);
	auto Slab = [&](double Along) { return P.Z0 + (P.Z1 - P.Z0) * FMath::Clamp(Along / P.Length, 0.0, 1.0); };
	// Inside and on the edges (both kerbs, the head, the foot): the slab's plane.
	double Worst = 0.0;
	for (const double Across : { -2.7, -1.0, 0.0, 1.0, 2.7 })
		for (const double Along : { 0.0, 0.01, 4.0, 7.5, 14.99, 15.0 })
			Worst = FMath::Max(Worst, FMath::Abs(T.HeightAt(P.HeadX + Across, P.HeadY + Along) - Slab(Along)));
	TestTrue(FString::Printf(TEXT("Inside the slab and on its edges the ground is the slab (worst %.4f m)"), Worst), Worst < 1e-6);
	// Across the margin: between the slab and the bank, monotonic, the bank itself at the margin and beyond.
	const double Along = 7.5, Bank = T.NaturalHeightAt(P.HeadX + 2.7 + 0.75, P.HeadY + Along), Mid = T.HeightAt(P.HeadX + 2.7 + 0.75, P.HeadY + Along);
	TestTrue(FString::Printf(TEXT("Half way across the margin the ground is between the slab (%.2f) and the bank (%.2f): %.2f"), Slab(Along), Bank, Mid),
		(Mid - Slab(Along)) * (Bank - Mid) > 0.0 && FMath::Abs(Mid - 0.5 * (Slab(Along) + Bank)) < 1e-6);
	double Leak = 0.0;
	for (const double D : { 1.5, 1.6, 3.0, 20.0 })
		for (const FVector2D& Q : { FVector2D(P.HeadX + 2.7 + D, P.HeadY + Along), FVector2D(P.HeadX - 2.7 - D, P.HeadY + Along), FVector2D(P.HeadX, P.HeadY - D), FVector2D(P.HeadX, P.HeadY + P.Length + D) })
			Leak = FMath::Max(Leak, FMath::Abs(T.HeightAt(Q.X, Q.Y) - T.NaturalHeightAt(Q.X, Q.Y)));
	TestTrue(FString::Printf(TEXT("At and past the margin the bank is its own (worst %.6f m)"), Leak), Leak < 1e-9);
	// The margin's corner is round: diagonally off the foot's corner by the margin the bank is its own, and by half of it
	// in each direction (0.71 of the margin) the ground is still blended.
	const FVector2D Corner(P.HeadX + 2.7, P.HeadY + P.Length);
	TestTrue(TEXT("Past the corner's round margin the bank is its own"), FMath::IsNearlyEqual(T.HeightAt(Corner.X + 1.1, Corner.Y + 1.1), T.NaturalHeightAt(Corner.X + 1.1, Corner.Y + 1.1), 1e-9));
	TestFalse(TEXT("Inside the corner's round margin the ground is still blended"), FMath::IsNearlyEqual(T.HeightAt(Corner.X + 0.75, Corner.Y + 0.75), T.NaturalHeightAt(Corner.X + 0.75, Corner.Y + 0.75), 1e-6));
	// A second patch laid over the first wins where they overlap and leaves the first elsewhere.
	FGroundPatch Q = P;
	Q.HeadY = P.HeadY + 10.0; Q.Z0 = -5.0; Q.Z1 = -5.0;
	T.AddGroundPatch(Q);
	TestTrue(TEXT("The later patch wins where the two overlap"), FMath::IsNearlyEqual(T.HeightAt(P.HeadX, P.HeadY + 12.0), -5.0, 1e-6));
	TestTrue(TEXT("The first patch stays where the second doesn't reach"), FMath::IsNearlyEqual(T.HeightAt(P.HeadX, P.HeadY + 4.0), Slab(4.0), 1e-6));
	// The lake 0.6 m down (the water's frame rises 0.6 m): the bank and the slab both read 0.6 m higher.
	T.SetLevelBelowPool(0.6);
	TestTrue(TEXT("The slab is fixed to the bank: it rises with the bank when the water falls"), FMath::IsNearlyEqual(T.HeightAt(P.HeadX, P.HeadY + 4.0), Slab(4.0) + 0.6, 1e-6));
	TestTrue(TEXT("The untouched bank reads the level too"), FMath::IsNearlyEqual(T.HeightAt(P.HeadX, P.HeadY - 20.0), T.NaturalHeightAt(P.HeadX, P.HeadY - 20.0), 1e-9)
		&& FMath::IsNearlyEqual(T.NaturalHeightAt(P.HeadX, P.HeadY - 20.0), 2.0 - 0.03 * P.HeadX - 0.15 * (P.HeadY - 20.0) + 0.6, 1e-6));
	// A non-finite position keeps HeightAt's land stand-in (the patch's box test fails on NaN rather than passing it on).
	TestEqual(TEXT("A NaN position still reads as land through the patches"), T.HeightAt(std::numeric_limits<double>::quiet_NaN(), P.HeadY), 50.0);
	TestEqual(TEXT("An infinite position still reads as land through the patches"), T.HeightAt(P.HeadX, std::numeric_limits<double>::infinity()), 50.0);
	// A copy made after the patches keeps them (workers take copies).
	const FLakeTerrain W = T.WindowAround(P.HeadX, P.HeadY, 60.0);
	TestTrue(TEXT("A window onto the terrain keeps its patches"), FMath::IsNearlyEqual(W.HeightAt(P.HeadX, P.HeadY + 4.0), Slab(4.0) + 0.6, 1e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShoreMapRampTest, "SailingSim.Lake.ShoreMapAtRamp", Flags)
bool FSailingShoreMapRampTest::RunTest(const FString& Parameters)
{
	// docs/ramp-water-patch/: the water's shore map round the club's launch ramp and its pier. The docks' and the ramp's
	// stamps meet the lake's own depth without a step (a hard-edged square of lapping foam sat off the ramp's waterline
	// where the stamp's box stopped inside the ramp's half width), the waves lap at the waterline across the slab, and
	// over the submerged slab the map holds the water over it.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	if (!TestEqual(TEXT("One launch ramp"), Lake.Marina.Ramps.Num(), 1)) return false;
	const FMarinaRamp& R = Lake.Marina.Ramps[0];
	const FVector2D Head = 0.5 * (R.In + R.Out);
	// A quarter of the game's 1 m cells (kShoreCellM): a step of 0.2 m between cells is one the stamps' 0.6 m a metre
	// can't make, where at 1 m the old square's 0.62 m edge passed for a slope.
	constexpr int32 Res = 384;
	constexpr float Cell = 0.25f;
	const FVector2D Origin(FMath::GridSnap(Head.X - 0.5 * Res * Cell, 16.0), FMath::GridSnap(Head.Y - 0.5 * Res * Cell, 16.0));
	TArray<float> Depth, Bare;
	AWaterSurface::BuildShoreDepth(Lake, Lake.Terrain, Origin, Res, Cell, Depth);
	Bare.SetNumUninitialized(Res * Res);
	for (int32 I = 0; I < Res; ++I)
		for (int32 J = 0; J < Res; ++J) Bare[I * Res + J] = float(Lake.Terrain.DepthAt(Origin.X + (I + 0.5) * Cell, Origin.Y + (J + 0.5) * Cell));
	// M_WaterV4 reads the map up to 2 m (shoal, swash, the slopes' and the long waves' scale are all flat past it).
	auto Seen = [](float D) { return FMath::Min(D, 2.f); };
	int32 Steps = 0;
	float Worst = 0.f;
	for (int32 I = 0; I < Res; ++I)
	{
		for (int32 J = 0; J < Res; ++J)
		{
			for (const FIntPoint N : { FIntPoint(I + 1, J), FIntPoint(I, J + 1) })
			{
				if (N.X >= Res || N.Y >= Res) continue;
				const float Step = FMath::Abs(Seen(Depth[I * Res + J]) - Seen(Depth[N.X * Res + N.Y]));
				const float Own = FMath::Abs(Seen(Bare[I * Res + J]) - Seen(Bare[N.X * Res + N.Y]));
				// A stamp rises 0.6 m a metre; the lake's own bed rises as it does.
				if (Step > FMath::Max(Own, 0.6f * Cell) + 0.05f) { ++Steps; Worst = FMath::Max(Worst, Step); }
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Ramp head (%.1f, %.1f), %.2f m up, dry for %.1f m; steps in the shore map: %d (worst %.2f m)"),
		Head.X, Head.Y, R.Top, R.DryLength(), Steps, Worst));
	TestEqual(TEXT("The shore map has no step the bed doesn't"), Steps, 0);
	auto At = [&](const FVector2D& P)
	{
		const int32 I = FMath::FloorToInt((P.X - Origin.X) / Cell), J = FMath::FloorToInt((P.Y - Origin.Y) / Cell);
		return (I >= 0 && J >= 0 && I < Res && J < Res) ? Depth[I * Res + J] : -1.f;
	};
	// Just below the waterline on the slab's centre line: shallow enough to lap (M_WaterV4's swash, under 0.35 m).
	const float Lap = At(Head + R.Dir * (R.DryLength() + 0.5));
	TestTrue(FString::Printf(TEXT("The waves lap at the ramp's waterline (%.2f m)"), Lap), Lap >= 0.f && Lap < 0.35f);
	// Down the slab (past its waterline, short of its foot): the water over it (or less, where the bed is higher), never the
	// bed's depth beside it.
	const double T = FMath::Max(R.DryLength() + 1.5, 0.75 * R.Length);
	const double SlabZ = R.ZAt(T);
	const float OverSlab = At(Head + R.Dir * T);
	TestTrue(FString::Printf(TEXT("Over the slab, the water over it (%.2f m, slab %.2f m down)"), OverSlab, -SlabZ),
		OverSlab >= 0.f && OverSlab <= float(-SlabZ) + 0.15f);
	return true;
}

/**
 * #598: a lesson's start is not in the no-go zone, and nobody on the helm she doesn't get there before the player has had
 * time to take it: from Return and dock's start (FDrillRunner::ReturnStartMinTwaDeg off the wind at worst; Easy, trim
 * assist on, the tiller centred, as a new player starts), the first SailingNoGoTipHoldSeconds keep the true wind outside
 * Easy's warning band, for the J/22 and the Sunfish (weather helm rounds both up: from the old 60 degrees the J/22 was at 52
 * after 10 s, the Sunfish at 42). And the no-go tips wait for that hold, while irons still shows at once.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStartNotPinchingTest, "SailingSim.Drills.StartNotPinching", Flags)
bool FSailingStartNotPinchingTest::RunTest(const FString& Parameters)
{
	for (const EBoatType Type : { EBoatType::J22, EBoatType::Sunfish })
	for (const double StartTwa : { FDrillRunner::ReturnStartMinTwaDeg, -FDrillRunner::ReturnStartMinTwaDeg, 120.0 })
	{
		FBoatModel Boat(FBoatConfig::Make(Type));
		FEasyAssists Easy;
		Easy.bEnabled = true;
		Easy.ApplyTo(Boat.GetMutableConfig(), Boat.TotalMass());
		FAutoTrim Trim;
		Easy.ApplyTo(Trim.Settings);
		FEasyHelm Helm;
		const FWindField Wind = WindFrom(10.0, 0.0);
		Boat.Reset(0.0, 0.0, StartTwa * kDegToRad, 2.0 * kKnot);   // the drill's start: 2 kn, sheets at 0.6, tiller centred
		FBoatControls C;
		C.MainSheet = C.JibSheet = 0.6;
		double MinTwa = 180.0;
		for (int32 I = 0; I < int32(SailingNoGoTipHoldSeconds * PhysicsHz); ++I)
		{
			const FBoatControls Before = C;
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Before.Tiller;
			Boat.Step(PhysicsDt, Helm.Update(Boat, C, Easy, PhysicsDt), Wind);
			MinTwa = FMath::Min(MinTwa, FMath::Abs(Boat.GetTelemetry().TrueWindAngle) * kRadToDeg);
		}
		const FString Name = FString::Printf(TEXT("%s from TWA %.0f"), Type == EBoatType::J22 ? TEXT("J/22") : TEXT("Sunfish"), StartTwa);
		AddInfo(FString::Printf(TEXT("%s: lowest TWA %.0f in the first %.0f s"), *Name, MinTwa, SailingNoGoTipHoldSeconds));
		TestTrue(FString::Printf(TEXT("%s: outside Easy's warning band (%.0f) for the hold"), *Name, Easy.NoGoWarnDeg()), MinTwa >= Easy.NoGoWarnDeg());
	}
	// The tips: pinching just after the start, nothing about the no-go zone; after the hold, the cue; in irons at once.
	FEasyAssists Easy;
	Easy.bEnabled = true;
	FBoatControls C;
	FBoatTelemetry T;
	T.TrueWindAngle = 30.0 * kDegToRad;
	auto Has = [](const TArray<TPair<FString, int32>>& Out, const TCHAR* S) { return Out.ContainsByPredicate([S](const TPair<FString, int32>& P) { return P.Key.Contains(S); }); };
	TArray<TPair<FString, int32>> Held, After, Irons;
	SailingCollectBoatTips(T, 1.0, C, Easy, false, false, Held, true);
	SailingCollectBoatTips(T, 1.0, C, Easy, false, false, After, false);
	TestFalse(TEXT("Held: no \"Too close to the wind\""), Has(Held, TEXT("Too close to the wind")));
	TestTrue(TEXT("After the hold: \"Too close to the wind\""), Has(After, TEXT("Too close to the wind")));
	T.bInIrons = true;
	SailingCollectBoatTips(T, 1.0, C, Easy, false, false, Irons, true);
	TestTrue(TEXT("In irons shows during the hold"), Has(Irons, TEXT("head to wind")));
	// The pawn's clock for the hold (FSailStartClock, ASailboatPawn::GetSecondsSinceStart): a reset anchors it on the boat
	// clock as it carries on (100 s in), time held by the UI (loading, briefing) is left out, and a reset while held starts
	// counting only when the UI lets her go.
	FSailStartClock Clock;
	Clock.Reset(100.0);
	TestEqual(TEXT("Just reset"), Clock.Seconds(100.0), 0.0);
	TestEqual(TEXT("4 s later"), Clock.Seconds(104.0), 4.0);
	Clock.Hold(true, 104.0);
	TestEqual(TEXT("Held 20 s (a menu): the clock stops"), Clock.Seconds(124.0), 4.0);
	Clock.Hold(false, 124.0);
	TestEqual(TEXT("Released, 3 s on: 7"), Clock.Seconds(127.0), 7.0);
	Clock.Hold(true, 130.0);
	Clock.Reset(130.0);   // a lesson starts behind its loading screen and briefing
	TestEqual(TEXT("Reset while held: 0 through the loading"), Clock.Seconds(160.0), 0.0);
	Clock.Hold(false, 160.0);
	TestEqual(TEXT("Let go after 30 s of loading: 0, then counting"), Clock.Seconds(160.0), 0.0);
	TestTrue(TEXT("... 9 s after it is still in the hold"), Clock.Seconds(169.0) < SailingNoGoTipHoldSeconds);
	TestTrue(TEXT("... 11 s after it is past"), Clock.Seconds(171.0) > SailingNoGoTipHoldSeconds);
	return true;
}

#endif
