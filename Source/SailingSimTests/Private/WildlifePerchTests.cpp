#include "Misc/AutomationTest.h"
#include "LakeData.h"
#include "Wildlife.h"
#include "WildlifeActor.h"
#include <cmath>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// docs/wildlife-perch/: birds of a "perch" habitat stand on markers and towers (FBirdFlocks::SetPerches) now and then, no
// more of them than a perch holds, at its top over the water; a boat flushes them and they never float at a perch's height;
// a bird without the habitat, or a world without perches, is laid exactly as before.
namespace WildlifePerchTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr double LakeR = 3000.0;
	FWildlifeWorld RoundLake()
	{
		FWildlifeWorld W;
		W.HeightAt = [](double N, double E)
		{
			const double R = FMath::Sqrt(N * N + E * E);
			return R < LakeR ? -(0.3 + 6.7 * (1.0 - R / LakeR)) : (R - LakeR) * 0.2;
		};
		return W;
	}
	FString Table(const TCHAR* Habitats)
	{
		return FString::Printf(TEXT("{\"world\": \"Test\", \"water\": \"fresh\", \"box\": [-96.6, 32.8, -96.5, 32.9], \"species\": [")
			TEXT("{\"id\": \"cormorants\", \"name\": \"cormorants\", \"kind\": \"bird\", \"style\": \"fast_low\", \"size_m\": 1.2, \"flush_m\": 40, ")
			TEXT("\"months\": [1,1,1,1,1,1,1,1,1,1,1,1], \"habitats\": [%s], \"activity\": \"day\", \"group\": {\"typical\": 4, \"p90\": 9}, ")
			TEXT("\"water\": \"any\"}]}"), Habitats);
	}
	FWildlifeConditions Noon()
	{
		FWildlifeConditions C;
		C.Month = 6; C.LocalHour = 12.0; C.SunElevationDeg = 60.0; C.WindKn = 6.0;
		return C;
	}
	FBirdObservers Cam(double N, double E, bool bBoat, double Heading = 0.0, double Speed = 0.0)
	{
		FBirdObservers O;
		O.CamNorth = N; O.CamEast = E; O.CamUp = 3.0;
		if (bBoat)
		{
			FBirdObservers::FBoat B;
			B.North = N; B.East = E; B.HeadingRad = Heading; B.SpeedMs = Speed; B.bPlayer = true;
			O.Boats.push_back(B);
		}
		return O;
	}
	/** 24 markers on a ring 250 to 900 m out, tops 4.5 m over the datum. */
	std::vector<FBirdFlocks::FBirdPerch> Ring()
	{
		std::vector<FBirdFlocks::FBirdPerch> Out;
		for (int32 K = 0; K < 24; ++K)
		{
			const double A = 2.0 * PI * K / 24.0, R = 250.0 + 650.0 * (K % 4) / 3.0;
			FBirdFlocks::FBirdPerch P;
			P.North = R * FMath::Cos(A); P.East = R * FMath::Sin(A); P.Top = 4.5; P.Capacity = 3;
			Out.push_back(P);
		}
		return Out;
	}
	int32 PerchOf(const std::vector<FBirdFlocks::FBirdPerch>& Perches, double N, double E)
	{
		for (int32 K = 0; K < int32(Perches.size()); ++K)
			if (FMath::Sqrt(FMath::Square(Perches[K].North - N) + FMath::Square(Perches[K].East - E)) < 0.6) return K;
		return -1;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifePerchesTest, "SailingSim.Wildlife.Perches", WildlifePerchTestsLocal::Flags)
bool FSailingWildlifePerchesTest::RunTest(const FString&)
{
	using namespace WildlifePerchTestsLocal;
	FWildlifeTable Perching, Plain;
	std::string Err;
	if (!Perching.LoadText(TCHAR_TO_UTF8(*Table(TEXT("\"open_water\", \"perch\""))), &Err) ||
		!Plain.LoadText(TCHAR_TO_UTF8(*Table(TEXT("\"open_water\""))), &Err))
	{
		AddError(FString::Printf(TEXT("table: %s"), UTF8_TO_TCHAR(Err.c_str())));
		return false;
	}
	TestTrue(TEXT("\"perch\" read"), Perching.Birds[0].bPerches);
	TestFalse(TEXT("no perch habitat"), Plain.Birds[0].bPerches);
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	const FWildlifeConditions C = Noon();
	const std::vector<FBirdFlocks::FBirdPerch> Perches = Ring();
	const double Level = 0.4;   // a tide 0.4 m over the datum: the tops stand 4.1 m over the water

	// A bird without the habitat is laid exactly as without perches.
	{
		FBirdFlocks A, B;
		A.Reset(Plain, 7); B.Reset(Plain, 7);
		A.SetDensityScale(4.0); B.SetDensityScale(4.0);
		B.SetPerches(Perches); B.SetWaterLevel(Level);
		const FBirdObservers O = Cam(0.0, 0.0, false);
		for (int32 K = 0; K < 3000; ++K) { A.Update(0.2, C, O, Map); B.Update(0.2, C, O, Map); }
		bool bSame = A.Draw().size() == B.Draw().size();
		for (size_t K = 0; bSame && K < A.Draw().size(); ++K)
			bSame = A.Draw()[K].Key == B.Draw()[K].Key && A.Draw()[K].North == B.Draw()[K].North && A.Draw()[K].Up == B.Draw()[K].Up;
		TestTrue(TEXT("no perch habitat: the same birds as without perches"), bSame);
	}

	// Perching birds over 20 minutes on 8 seeds: some stand on the perches, at the top, no more than a perch holds, and every
	// bird standing that high is on a perch.
	int32 SeenOnPerch = 0, Over = 0, Stray = 0, Floating = 0;
	for (int32 Seed = 1; Seed <= 8; ++Seed)
	{
		FBirdFlocks F;
		F.Reset(Perching, uint64_t(Seed));
		F.SetDensityScale(4.0);
		F.SetBusySpells(false);
		F.SetPerches(Perches);
		F.SetWaterLevel(Level);
		const FBirdObservers O = Cam(0.0, 0.0, false);
		for (int32 K = 0; K < 6000; ++K)
		{
			F.Update(0.2, C, O, Map);
			if (K % 300 != 0) continue;
			TArray<int32> On;
			On.Init(0, int32(Perches.size()));
			for (const FBirdDraw& D : F.Draw())
			{
				if (D.State == EBirdState::OnWater && D.Up > 0.5) ++Floating;
				if (D.State != EBirdState::Standing || D.Up < 0.5) continue;
				const int32 P = PerchOf(Perches, D.North, D.East);
				if (P < 0 || FMath::Abs(D.Up - (4.5 - Level)) > 0.01) { ++Stray; continue; }
				++On[P];
				++SeenOnPerch;
			}
			for (int32 N : On) Over += N > 3;
		}
	}
	AddInfo(FString::Printf(TEXT("%d bird sightings on perches (8 seeds, a look a minute)"), SeenOnPerch));
	TestTrue(TEXT("birds stand on the perches"), SeenOnPerch >= 20);
	TestEqual(TEXT("no perch holds more than its 3"), Over, 0);
	TestEqual(TEXT("every bird standing high is at a perch's top"), Stray, 0);
	TestEqual(TEXT("none floats at a perch's height"), Floating, 0);

	// She sails at the nearest occupied perch: birds still on it as she comes within 150 m are flushed by her (within their
	// 40 m and a boat's length), and none of them is left floating in the air while they go. (A flock whose stay runs out
	// before she is near leaves on its own, as a raft does.)
	{
		int32 Runs = 0, Flushed = 0, Bad = 0;
		for (int32 Seed = 1; Seed <= 16; ++Seed)
		{
			FBirdFlocks F;
			F.Reset(Perching, uint64_t(Seed));
			F.SetDensityScale(4.0);
			F.SetBusySpells(false);
			F.SetPerches(Perches);
			F.SetWaterLevel(Level);
			for (int32 K = 0; K < 3000; ++K) F.Update(0.2, C, Cam(0.0, 0.0, false), Map);
			int32 Target = -1;
			double Nearest = 1e18;
			for (const FBirdDraw& D : F.Draw())
			{
				const int32 P = D.State == EBirdState::Standing && D.Up > 0.5 ? PerchOf(Perches, D.North, D.East) : -1;
				const double R2 = P >= 0 ? Perches[P].North * Perches[P].North + Perches[P].East * Perches[P].East : 1e18;
				if (R2 < Nearest) { Target = P; Nearest = R2; }
			}
			if (Target < 0) continue;
			const double TN = Perches[Target].North, TE = Perches[Target].East, Bearing = FMath::Atan2(TE, TN);
			const double Dist = FMath::Sqrt(TN * TN + TE * TE), Speed = 2.5, Dt = 1.0 / 30.0;
			double BN = 0.0, BE = 0.0;
			bool bCounted = false, bByHer = false;
			int32 Before = 0;
			for (int32 K = 0; K < int32((Dist - 8.0) / Speed / Dt); ++K)
			{
				BN += Speed * FMath::Cos(Bearing) * Dt;
				BE += Speed * FMath::Sin(Bearing) * Dt;
				F.Update(Dt, C, Cam(BN, BE, true, Bearing, Speed), Map);
				for (const FBirdDraw& D : F.Draw()) Bad += D.State == EBirdState::OnWater && D.Up > 0.5;
				const double ToGo = FMath::Sqrt(FMath::Square(TN - BN) + FMath::Square(TE - BE));
				if (!bCounted && ToGo < 150.0)
				{
					int32 On = 0;
					for (const FBirdDraw& D : F.Draw()) On += D.State == EBirdState::Standing && PerchOf(Perches, D.North, D.East) == Target;
					if (On == 0) break;   // gone on their own before she was near
					bCounted = true;
					++Runs;
					Before = F.Stats().Flushes;
				}
				if (bCounted && !bByHer && F.Stats().Flushes > Before) bByHer = ToGo < 40.0 + 15.0;
			}
			int32 StillThere = 0;
			for (const FBirdDraw& D : F.Draw()) StillThere += D.State == EBirdState::Standing && PerchOf(Perches, D.North, D.East) == Target;
			Flushed += bCounted && bByHer && StillThere == 0;
		}
		AddInfo(FString::Printf(TEXT("%d of %d occupied perches she came to were flushed by her"), Flushed, Runs));
		TestTrue(TEXT("occupied perches to sail at"), Runs >= 3);
		TestEqual(TEXT("every one flushed as she came"), Flushed, Runs);
		TestEqual(TEXT("none floating in the air while they go"), Bad, 0);
	}
	// A pile's one bird stands on its middle; a flock placed by a perch (-SailingBirdRaft) stands on it.
	{
		std::vector<FBirdFlocks::FBirdPerch> Piles;
		for (int32 K = 0; K < 48; ++K)
		{
			FBirdFlocks::FBirdPerch P;
			const double A = 2.0 * PI * K / 48.0, R = 250.0 + 650.0 * (K % 4) / 3.0;
			P.North = R * FMath::Cos(A); P.East = R * FMath::Sin(A); P.Top = 2.0; P.Ring = 0.0; P.Capacity = 1;
			Piles.push_back(P);
		}
		int32 OnPile = 0, OffMiddle = 0;
		for (int32 Seed = 1; Seed <= 4; ++Seed)
		{
			FBirdFlocks F;
			F.Reset(Perching, uint64_t(Seed));
			F.SetDensityScale(4.0);
			F.SetBusySpells(false);
			F.SetPerches(Piles);
			for (int32 K = 0; K < 3000; ++K)
			{
				F.Update(0.2, C, Cam(0.0, 0.0, false), Map);
				if (K % 300 != 0) continue;
				for (const FBirdDraw& D : F.Draw())
				{
					if (D.State != EBirdState::Standing || D.Up < 0.5) continue;
					const int32 P = PerchOf(Piles, D.North, D.East);
					if (P < 0) continue;
					++OnPile;
					OffMiddle += FMath::Sqrt(FMath::Square(Piles[P].North - D.North) + FMath::Square(Piles[P].East - D.East)) > 0.02;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%d bird sightings on piles"), OnPile));
		TestTrue(TEXT("birds on the piles"), OnPile >= 10);
		TestEqual(TEXT("a pile's bird on its middle"), OffMiddle, 0);
		FBirdFlocks F;
		F.Reset(Perching, 3);
		F.SetPerches(Perches);
		F.SetWaterLevel(Level);
		TestTrue(TEXT("placed by a perch"), F.PlaceRaft("cormorants", Perches[0].North + 1.0, Perches[0].East, 5));
		for (int32 K = 0; K < 10; ++K) F.Update(0.2, C, Cam(Perches[0].North - 300.0, Perches[0].East, false), Map);
		int32 Placed = 0;
		for (const FBirdDraw& D : F.Draw())
			Placed += D.State == EBirdState::Standing && PerchOf(Perches, D.North, D.East) == 0 && FMath::Abs(D.Up - (4.5 - Level)) < 0.01;
		TestEqual(TEXT("a placed flock stands on the perch, as many as it holds"), Placed, 3);
	}

	// The worlds' perches: Galveston Bay's beacons and lights; Ray Hubbard's marina pilings, each over the water.
	for (const TCHAR* World : { TEXT("GalvestonBay"), TEXT("RayHubbard") })
	{
		FLakeData Lake;
		if (!Lake.Load(FLakeData::DefaultDirectory(), World)) { AddError(FString::Printf(TEXT("%s did not load"), World)); continue; }
		std::vector<FBirdFlocks::FBirdPerch> Got;
		AWildlifeActor::PerchesFor(Lake, Got);
		int32 Wet = 0;
		for (const FBirdFlocks::FBirdPerch& P : Got) Wet += Lake.Terrain.HeightAt(P.North, P.East) < 0.5;
		AddInfo(FString::Printf(TEXT("%s: %d perches, %d over water"), World, int32(Got.size()), Wet));
		TestTrue(FString::Printf(TEXT("%s has perches"), World), Got.size() >= 20);
		TestTrue(FString::Printf(TEXT("%s: nearly all over the water"), World), Wet >= int32(0.9 * Got.size()));
		// Regression (Bean 06:19): the tops are the models' standing surfaces. A beacon's platform is its top; a steel tower's
		// deck 9.1/9.68 of it (the mole tower's gallery 8.5/9.68); a marina pile's one bird on its middle, on the cap.
		int32 K = 0, Beacons = 0, Towers = 0, Piles = 0, Wrong = 0;
		const bool bMole = Lake.Iala == TEXT('A');
		for (const FNavaid& N : Lake.Navaids)
		{
			const bool bTower = N.Kind == TEXT("light");
			if (!bTower && N.Kind != TEXT("beacon")) continue;
			if (K >= int32(Got.size())) { ++Wrong; break; }
			const FBirdFlocks::FBirdPerch& P = Got[size_t(K++)];
			const double Top = bTower ? FMath::Max(N.Light.HeightM, 6.0) : FMath::Max(N.Light.HeightM, 4.5);
			const double Want = !bTower ? Top : Top * (bMole ? 8.5 : 9.1) / 9.68;
			const double WantRing = !bTower ? 0.3 : (bMole ? 1.0 : 0.45);
			Wrong += P.North != N.X || P.East != N.Y || FMath::Abs(P.Top - Want) > 1e-6 || P.Ring != WantRing;
			(bTower ? Towers : Beacons) += 1;
		}
		for (; K < int32(Got.size()); ++K)
		{
			const FBirdFlocks::FBirdPerch& P = Got[size_t(K)];
			++Piles;
			Wrong += P.Ring != 0.0 || P.Capacity != 1 || (FMath::Abs(P.Top - 2.0) > 1e-6 && FMath::Abs(P.Top - 1.6) > 1e-6);
		}
		AddInfo(FString::Printf(TEXT("%s: %d beacons, %d towers, %d piles checked"), World, Beacons, Towers, Piles));
		TestEqual(FString::Printf(TEXT("%s: every perch at its model's standing top and ring"), World), Wrong, 0);
		if (FCString::Strcmp(World, TEXT("RayHubbard")) == 0) TestTrue(TEXT("the lake's piles are checked"), Piles >= 100);
		else TestTrue(TEXT("the bay's towers are checked"), Towers >= 1);
	}
	return true;
}

#endif
