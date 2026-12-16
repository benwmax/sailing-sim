#include "Misc/AutomationTest.h"
#include "LakeData.h"
#include "Marina.h"
#include "MarinaActor.h"
#include "MooringMotion.h"
#include "BerthContact.h"
#include "DockMotion.h"
#include "WaterTouch.h"
#include "MarinaWind.h"
#include "WorldKit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags EnvFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockMotionTest, "SailingSim.Visual.DockMotion", EnvFlags)
bool FDockMotionTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FMarina& M = Lake.Marina;
	TestTrue(TEXT("Movement is opt-in"), M.bDockMotion && !FMarina().bDockMotion);
	FKitGeometry Fixed;
	FDockMotion Dock;
	AMarinaActor::BuildGeometry(M, nullptr, [](const FString&) { return true; }, Fixed, true, &Dock);
	TestEqual(TEXT("One mesh per unit"), Dock.Geometry.Num(), Dock.Units.Num());
	int32 Fingers = 0;
	for (const auto& Unit : Dock.Units)
	{
		if (Unit.Parent != INDEX_NONE)
		{
			++Fingers;
			TestTrue(TEXT("Finger anchored to a row"), Dock.Units[Unit.Parent].Parent == INDEX_NONE);
		}
		const auto& Piece = Dock.Geometry.FindChecked(Unit.Key);
		TestFalse(TEXT("No pile shafts on floats"), Piece[EKitLook::Pilings].UV1.ContainsByPredicate([](FVector2D UV) { return UV.X > 0.; }));
		const FTransform Pose = FDockMotion::Pose(Unit, 2., -3.);
		const FVector A(Unit.A * 100., 45.), B(Unit.B * 100., 45.);
		TestTrue(TEXT("Hinge stays seated"), Pose.TransformPosition(A).Equals(A+FVector(0,0,2), 0.001));
		TestTrue(TEXT("Rigid deck"), FMath::IsNearlyEqual((Pose.TransformPosition(A)-Pose.TransformPosition(B)).Size(), (A-B).Size(), 0.001));
	}
	TestEqual(TEXT("One finger per slip"), Fingers, M.Slips.Num());
	Sailing::FWaterRing Boat;
	Boat.North = Boat.East = 2.;
	std::vector<Sailing::FWaterRing> Rings(Sailing::FTouchRingTable::PerCell, Boat);
	Sailing::FWaterRing Edge = Boat;
	Edge.North = 4.1;
	Sailing::FWaterRing Free = Boat;
	Free.North = 6.;
	Dock.Contacts = {Edge, Free};
	Dock.AppendContacts(Rings);
	TestTrue(TEXT("Boat crests have priority across cell edges"),
		Rings.size() == Sailing::FTouchRingTable::PerCell + 1 && Rings.back().North == 6.);
	TestEqual(TEXT("Calm stays still"), FDockMotion::Lift(1., FVector2D::ZeroVector, 0., 0., 0.), 0.);
	TestTrue(TEXT("Storm response bounded"), FMath::Abs(FDockMotion::Lift(2., FVector2D::ZeroVector, 35., 4., 6.)) <= 8.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockConstructionTest, "SailingSim.Visual.DockConstruction", EnvFlags)
bool FDockConstructionTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	FMarina& M = Lake.Marina;
	TestTrue(TEXT("Physical docks are opt-in"), M.bDockConstruction && !FMarina().bDockConstruction);
	auto All = [](const FString&) { return true; };
	FKitGeometry Built;
	AMarinaActor::BuildGeometry(M, nullptr, All, Built, true);
	const FKitSection& Tops = Built[EKitLook::Decking];
	const FKitSection& Sides = Built[EKitLook::Pilings];
	TestTrue(TEXT("Exposed end grain"), Sides.UV1.ContainsByPredicate([](FVector2D T) { return T.X == -1.; }));
	const int32 Joint = Sides.UV1.IndexOfByPredicate([](FVector2D T) { return T.X == -2.; });
	if (!TestTrue(TEXT("Opposing joint faces"), Joint >= 0 && Joint + 36 < Sides.V.Num())) return false;
	// Eight side and bevel quads plus one underside per plank. Third side meets the next first side.
	TestTrue(TEXT("Clear drainage gap measures 8 mm"), FMath::IsNearlyEqual(
		FVector::Distance(Sides.V[Joint+17], Sides.V[Joint+36]), 0.8, 0.001));
	const int32 First = Tops.UV1.IndexOfByPredicate([](FVector2D T) { return T.Y < 0.; });
	if (!TestTrue(TEXT("Individual plank tops"), First >= 0 && First + 7 < Tops.V.Num())) return false;
	TestTrue(TEXT("Bevels plus open joint measure 15 mm"), FMath::IsNearlyEqual(
		FVector::Distance(Tops.V[First+3], Tops.V[First+4]), 1.5, 0.001));
	TestTrue(TEXT("Top faces up"), Tops.N[First].Z > 0.999);
	M.bDockConstruction = false;
	FKitGeometry Classic;
	AMarinaActor::BuildGeometry(M, nullptr, All, Classic, true);
	TestTrue(TEXT("Legacy geometry is smaller"), Classic[EKitLook::Decking].V.Num() < Tops.V.Num());
	TestTrue(TEXT("Steel mountings added"), Classic[EKitLook::Steel].V.Num() < Built[EKitLook::Steel].V.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockSurfaceTest, "SailingSim.Visual.DockSurfaces", EnvFlags)
bool FDockSurfaceTest::RunTest(const FString& Parameters)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	TestTrue(TEXT("Scanned surfaces are opt-in"), Lake.Marina.bDockSurfaces && !FMarina().bDockSurfaces);
	FKitGeometry G;
	AMarinaActor::BuildGeometry(Lake.Marina, nullptr, [](const FString&) { return true; }, G, true);
	const FKitSection& Wood = G[EKitLook::Pilings];
	TestEqual(TEXT("All timber vertices tagged"), Wood.UV1.Num(), Wood.V.Num());
	TestTrue(TEXT("Pile radius recorded"), Wood.UV1.ContainsByPredicate([](FVector2D T) { return FMath::IsNearlyEqual(T.X, 0.15, 0.001); }));
	TestTrue(TEXT("Horizontal beams remain distinct"), Wood.UV1.Contains(FVector2D::ZeroVector));
	TestTrue(TEXT("Finger width recorded"), G[EKitLook::Decking].UV1.ContainsByPredicate([](FVector2D T) { return FMath::IsNearlyEqual(T.X, 0.6, 0.001); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarinaWindTest, "SailingSim.Visual.MarinaWind", EnvFlags)
bool FMarinaWindTest::RunTest(const FString& Parameters)
{
	const FVector Air(4., 6., 0.);
	const FVector Load = MarinaWind::Load(Air);
	TestTrue(TEXT("Load follows local air velocity"), Load.GetSafeNormal().Equals(Air.GetSafeNormal()));
	TestTrue(TEXT("Porch is sheltered on the lee side"), MarinaWind::Shelter(Air, Air.GetSafeNormal()) <
		MarinaWind::Shelter(-Air, Air.GetSafeNormal()));
	TestTrue(TEXT("Gale load is bounded"), FMath::IsNearlyEqual(MarinaWind::Load(100.*Air).Size(),1.));
	TestTrue(TEXT("Calm canvas hangs vertically"), MarinaWind::Tangent(FVector::ZeroVector,1.,2.).Equals(-FVector::UpVector));
	for (int32 I=0; I<60; ++I)
	{
		const FVector T = MarinaWind::Tangent(Load, I/60., I/10.);
		if (!T.IsUnit() || T.Dot(Air) <= 0.)
		{
			AddError(TEXT("Cloth stretched or inverted"));
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerthContactTest, "SailingSim.Visual.BerthContact", EnvFlags)
bool FBerthContactTest::RunTest(const FString& Parameters)
{
	using namespace BerthContact;
	FBerthedBoat Slip;
	const FVector Eye(-105., 129.7, 54.);
	const FVector Other(Eye.X, -Eye.Y, Eye.Z);
	TestTrue(TEXT("Standard finger face includes rub rail"), FMath::IsNearlyEqual(Face(Slip, Eye), 144., 0.001));
	Slip.SlipWidth = 4.2f;
	TestTrue(TEXT("Wider slips preserve clearance"), FMath::IsNearlyEqual(Face(Slip, Eye), 174., 0.001));
	Slip.OpenSide = 1;
	TestTrue(TEXT("No contact on open side"), Face(Slip, Eye) == 0. && Face(Slip, Other) > 0.);
	TestTrue(TEXT("No contact past finger tip"), Face(Slip, FVector(-400., -120., 54.)) == 0.);
	Slip.PierY = 2.f;
	TestTrue(TEXT("Pier contact only on tied side"), Face(Slip, Eye) == 188. && Face(Slip, Other) == 0.);
	TestTrue(TEXT("Slack line cannot push"), Pull(FVector(102., 0., 0.), 100., 10.).IsZero());
	const FVector Loaded = Pull(FVector(0., -109., 35.), 100., 10.);
	TestTrue(TEXT("Loaded line pulls horizontally toward cleat"), Loaded.Y < 0. && Loaded.Z == 0.);
	const FVector Rail(-295., -77., 77.);
	TestTrue(TEXT("Quarter spring clears topsides"), SpringLead(Rail, FVector(365., -85., -30.), true).Y < -120.);
	TestTrue(TEXT("Short stern tie stays straight"), SpringLead(Rail, FVector(10., -85., -30.), true).IsZero());
	const double R = Radius(false, false);
	for (int32 I = 0; I < 100; ++I)
	{
		const double Intrusion = I * 0.3;
		const double Residual = Intrusion - Limit(Intrusion, R);
		if (Residual < 0. || Residual > 0.3 * R) AddError(TEXT("Fender travel exceeded"));
	}
	const FTransform Free = Fender(Eye, 6., 12., R, 5., 0., 22., 1.);
	const FTransform Pressed = Fender(Eye, 6., -2., R, 5., 0., 22., 1.);
	const FTransform Far = Fender(Eye, 6., -2., R, 5., 0., 22., 0.);
	TestTrue(TEXT("Compression is local and anchored"), Pressed.GetTranslation().Equals(Eye)
		&& Pressed.GetScale3D().Y < 1. && Pressed.GetScale3D().X > 1.);
	TestTrue(TEXT("Detail fades to free suspension"), Free.Equals(Far));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingMooringMotionTest, "SailingSim.Visual.MooringMotion", EnvFlags)
bool FSailingMooringMotionTest::RunTest(const FString& Parameters)
{
	using namespace MooringMotion;
	FBerthedBoat End;
	TestTrue(TEXT("Standard inner berth takes the four hitches"), End.UsesHitches());
	for (int32 Side : {-1, 1})
	{
		End.OpenSide = -Side;
		TestFalse(TEXT("No floating hitches on the outer edge"), End.UsesHitches() || End.HasFinger(-Side));
		TestTrue(TEXT("Keep the remaining finger"), End.HasFinger(Side));
	}
	const auto Calm = Sample(0., 1., 0., 0., 0., 0., 0., false, 1.);
	TestTrue(TEXT("Still water and no wind stay at rest"), Calm.Offset.Equals(FTransform::Identity));
	const auto Far = Sample(2., 1., 28., 1., 3., 1., -1., false, 0.);
	TestTrue(TEXT("Culling restores the original transform"), Far.Offset.Equals(FTransform::Identity) && Far.Strength == 0.);
	const auto A = Sample(2., 1., 5., 0.03, 0.04, 0.01, 0.02, false, 1.);
	const auto B = Sample(2., 3., 5., 0.03, 0.04, 0.01, 0.02, false, 1.);
	TestFalse(TEXT("Adjacent slips have distinct phases"), A.Offset.Equals(B.Offset));
	const auto Cruiser = Sample(2., 1., 5., 0.03, 0.04, 0.01, 0.02, true, 1.);
	TestTrue(TEXT("Heavier cruisers respond less"), Cruiser.Strength < A.Strength);
	TestTrue(TEXT("Shortening a line restores slack"), Sag(10., 100., 96.) > Sag(10., 100., 100.));
	TestTrue(TEXT("Sag matches the mesh at rest"), FMath::IsNearlyEqual(Sag(10., 100., 100.), 10.));
	TestTrue(TEXT("Tension takes up slack"), Sag(10., 100., 107.) == 0.);
	for (int32 I = 0; I < 600; ++I)
	{
		const auto Storm = Sample(I / 30., 3., 40., -2., 2., -1., 1., false, 1.);
		if (Storm.Offset.ContainsNaN() || Storm.Offset.GetTranslation().Size() > 15. || FMath::Abs(Storm.Swing) > 8.)
		{
			AddError(TEXT("Moored boat escaped its motion envelope"));
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSlipWearTest, "SailingSim.Visual.SlipWear", EnvFlags)
bool FSailingSlipWearTest::RunTest(const FString& Parameters)
{
	// Environment E1 (docs/environment-1): no two neighbouring slips share a dress, a dock clutter set or a cover, and the
	// wear seeds are a pure function of the structure's id, the same on the Mac and the PC.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const FMarina& M = Lake.Marina;
	if (!TestTrue(TEXT("Marina loads"), M.IsLoaded())) return false;
	TArray<FSlipLook> Looks;
	AssignSlipLooks(M, Looks);
	TestEqual(TEXT("One look per slip"), Looks.Num(), M.Slips.Num());
	int32 Pairs = 0, Clashes = 0;
	TestTrue(TEXT("Rush Creek opts in to moored detail"),M.bMooredDetail && !FMarina().bMooredDetail);
	TSet<int32> Dresses, Clutters, Covers, Finishes;
	for (int32 I = 0; I < M.Slips.Num(); ++I)
	{
		Dresses.Add(Looks[I].Dress);
		Clutters.Add(Looks[I].Clutter);
		Covers.Add(Looks[I].Cover);
		Finishes.Add(Looks[I].Finish);
		TestTrue(TEXT("Finish in range"), Looks[I].Finish>=0 && Looks[I].Finish<FSlipLook::NumFinish);
		TestTrue(TEXT("Dress in range"), Looks[I].Dress >= 0 && Looks[I].Dress < FSlipLook::NumDress);
		TestTrue(TEXT("Clutter in range"), Looks[I].Clutter >= 0 && Looks[I].Clutter < FSlipLook::NumClutter);
		TestTrue(TEXT("Cover in range"), Looks[I].Cover >= 0 && Looks[I].Cover < FSlipLook::NumCover);
		for (int32 J = I + 1; J < M.Slips.Num(); ++J)
		{
			if (!AreNeighbourSlips(M.Slips[I], M.Slips[J])) continue;
			++Pairs;
			TestTrue(TEXT("Distinct neighbouring finishes"),Looks[I].Finish!=Looks[J].Finish);
			const bool bClash = Looks[I].Dress == Looks[J].Dress || Looks[I].Clutter == Looks[J].Clutter || Looks[I].Cover == Looks[J].Cover;
			if (bClash && Clashes++ < 5)
			{
				AddError(FString::Printf(TEXT("%s and %s share a look (dress %d/%d, clutter %d/%d, cover %d/%d)"), *M.Slips[I].Id, *M.Slips[J].Id,
					Looks[I].Dress, Looks[J].Dress, Looks[I].Clutter, Looks[J].Clutter, Looks[I].Cover, Looks[J].Cover));
			}
		}
	}
	TestTrue(TEXT("Neighbour pairs found (both sides of every row)"), Pairs > M.Slips.Num());
	TestEqual(TEXT("No neighbours share a dress, clutter set or cover"), Clashes, 0);
	TestEqual(TEXT("Every dress is used"), Dresses.Num(), FSlipLook::NumDress);
	TestEqual(TEXT("Every clutter set is used"), Clutters.Num(), FSlipLook::NumClutter);
	TestEqual(TEXT("Every cover is used"), Covers.Num(), FSlipLook::NumCover);
	TestEqual(TEXT("All hull finishes used"), Finishes.Num(), FSlipLook::NumFinish);
	TArray<FSlipLook> Again;
	AssignSlipLooks(M, Again);
	bool bSame = Again.Num() == Looks.Num();
	for (int32 I = 0; bSame && I < Looks.Num(); ++I) bSame = Again[I].Dress == Looks[I].Dress && Again[I].Clutter == Looks[I].Clutter && Again[I].Cover == Looks[I].Cover;
	TestTrue(TEXT("Looks are deterministic"), bSame);
	for (int32 I=0; I<Looks.Num(); ++I) TestEqual(TEXT("Repeatable hull finish"),Looks[I].Finish,Again[I].Finish);
	FMarina Classic=M;
	Classic.bMooredDetail=false;
	AssignSlipLooks(Classic,Again);
	TestFalse(TEXT("Original sites use catalogue colours"),Again.ContainsByPredicate([](const FSlipLook& L){return L.Finish!=INDEX_NONE;}));

	// The id hash is pinned (FNV-1a over UTF-16 then lowbias32): the PC's 2-byte TCHAR and the Mac's 4-byte one must agree.
	TestEqual(TEXT("IdOf is platform independent"), int64(FWearSeed::IdOf(TEXT("rcyc.dock.a.n01"))), int64(993655941));
	TestTrue(TEXT("IdAt ignores sub-centimetre noise"), FWearSeed::IdAt(FVector2D(-120.3, 57.8)) == FWearSeed::IdAt(FVector2D(-120.3001, 57.8001)));

	// Ranges and the stain band by site and contact with the water.
	double MeanAge = 0.0, SunSW = 0.0, SunN = 0.0;
	constexpr int32 N = 2000;
	for (int32 I = 0; I < N; ++I)
	{
		const uint32 Id = FWearSeed::IdAt(FVector2D(I * 3.7, -I * 1.3));
		const FWearSeed W = FWearSeed::Make(Id, EWearSite::Lake, EWearWater::Fixed, 225.f);
		const FWearSeed Same = FWearSeed::Make(Id, EWearSite::Lake, EWearWater::Fixed, 225.f);
		if (W.Age != Same.Age || W.Care != Same.Care || W.Sun != Same.Sun || W.Wet != Same.Wet || W.Variant != Same.Variant)
		{
			AddError(TEXT("FWearSeed::Make is not a function of its inputs"));
			break;
		}
		if (W.Age < 0.f || W.Age > 25.f || W.Care < 0.f || W.Care > 1.f || W.Sun < 0.f || W.Sun > 1.f || W.Variant < 0 || W.Variant >= FWearSeed::Variants)
		{
			AddError(FString::Printf(TEXT("Seed out of range: age %.2f care %.2f sun %.2f variant %d"), W.Age, W.Care, W.Sun, W.Variant));
			break;
		}
		MeanAge += W.Age / N;
		SunSW += W.Sun / N;
		SunN += FWearSeed::Make(Id, EWearSite::Lake, EWearWater::Fixed, 45.f).Sun / N;
		TestTrue(TEXT("A lake piling's band spans the drawdown"), W.Wet >= 0.3f && W.Wet <= 0.9f);
		const FWearSeed Float = FWearSeed::Make(Id, EWearSite::Gulf, EWearWater::Floating, 0.f);
		TestTrue(TEXT("A float's band rides the water"), Float.Wet >= 0.05f && Float.Wet <= 0.25f);
		TestEqual(TEXT("A house is dry"), FWearSeed::Make(Id, EWearSite::Bay, EWearWater::Dry, 0.f).Wet, 0.f);
		TestTrue(TEXT("The Gulf's splash band is higher than the lake's"), FWearSeed::Make(Id, EWearSite::Gulf, EWearWater::Fixed, 0.f).Wet > W.Wet);
	}
	TestTrue(TEXT("Ages spread over 0-25 years"), FMath::Abs(MeanAge - 12.5) < 1.0);
	TestTrue(TEXT("South-west faces bleach more than north-east ones"), SunSW > SunN + 0.5);
	float Packed[FWearSeed::NumFloats];
	FWearSeed::Make(7u, EWearSite::Bay, EWearWater::Dry, 0.f, 3).Write(Packed);
	TestEqual(TEXT("Slot 4 is the site"), Packed[4], 1.f);
	TestEqual(TEXT("Slot 5 is the variant"), Packed[5], 3.f);
	AddInfo(FString::Printf(TEXT("%d slips, %d neighbour pairs, mean age %.1f yr, sun SW %.2f NE %.2f"), M.Slips.Num(), Pairs, MeanAge, SunSW, SunN));
	return true;
}

#endif
