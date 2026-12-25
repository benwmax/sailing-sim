#include "Misc/AutomationTest.h"
#include "BareTestWorld.h"
#include "BoatModel.h"
#include "SailboatPawn.h"
#include "SailingSettings.h"
#include "WaterSurface.h"
#include "Gallery.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFleetSailFinishTest, "SailingSim.Visual.SailFinishes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FFleetSailFinishTest::RunTest(const FString&)
{
	using namespace Sailing;
	TGuardValue<ESailingQuality> Quality(USailingSettings::Get()->Quality, ESailingQuality::Ultra);
	FBareTestWorld TestWorld(TEXT("SailFinishWorld"));
	TestWorld.World->SpawnActor<AWaterSurface>(FVector::ZeroVector, FRotator::ZeroRotator);
	ASailboatPawn* Pawn = TestWorld.World->SpawnActor<ASailboatPawn>(FVector(1000., 0., 0.), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Boat spawns"), Pawn)) return false;
	auto Param = [this](const UMaterialInterface* Mat, const TCHAR* Name, float Expected)
	{
		float Value = -1.f;
		TestTrue(FString::Printf(TEXT("%s has %s"), *Mat->GetName(), Name), Mat->GetScalarParameterValue(Name, Value));
		TestTrue(FString::Printf(TEXT("%s %s = %.4f (got %.4f)"), *Mat->GetName(), Name, Expected, Value),
			FMath::IsNearlyEqual(Value, Expected, .00001f));
	};
	const UMaterial* Cloth = LoadObject<UMaterial>(nullptr, TEXT("/Game/Materials/M_SailCloth.M_SailCloth"));
	if (!TestNotNull(TEXT("Shared moving cloth"), Cloth)) return false;
	// Reuse one pawn to catch pocket and cloth parameters leaking across showroom changes.
	for (int32 I = 0; I < int32(EBoatType::Count); ++I)
	{
		const EBoatType Type = EBoatType(I);
		if (IsSquareRigged(Type)) continue;
		Pawn->SetBoat(I);
		Pawn->HoldForTests(65., 9.);
		TestWorld.Tick(3);
		const bool bJ = Type == EBoatType::Bluebonnet, bSmall = Type == EBoatType::Catalina22;
		const bool bBeach = Type == EBoatType::Hobie16, bCat = Type == EBoatType::Lagoon42;
		for (int32 K : { 0, 1, 2 })
		{
			if (K == 1 && !Pawn->GetBoatModel().GetConfig().HasJib()) continue;
			const UMaterialInterface* Mat = Pawn->GetSailMesh(K)->GetMaterial(0);
			if (!TestNotNull(TEXT("Sail instance"), Mat)) continue;
			TestTrue(TEXT("Sail uses the shared cloth"), Mat->GetMaterial() == Cloth);
			Param(Mat, TEXT("Detail"), 1.f);
			if (K == 2) { Param(Mat, TEXT("Layout"), 5.f); continue; }
			Param(Mat, TEXT("Cut"), bSmall ? 1.f : bJ ? 2.f : bCat ? 3.f : 0.f);
			Param(Mat, TEXT("Cloth"), bJ ? 1.f : Type == EBoatType::Moth ? 2.f : 0.f);
			if (bJ) Param(Mat, TEXT("PanelWidth"), .42545f);
			// Jib pockets: none on a plain jib; the Hobie's four full battens; the J/22 suit's three short pockets (High and
			// Ultra, the player's boat: the tiers are checked below); the Veyrholm 69's four furling pockets along the stay.
			if (K == 1) Param(Mat, TEXT("BattenCount"), bBeach ? 4.f : Type == EBoatType::J22 ? 3.f : Type == EBoatType::HR69 ? 4.f : 0.f);
			else if (bSmall || bJ || bBeach || bCat || Type == EBoatType::Moth)
				Param(Mat, TEXT("BattenCount"), bSmall ? 3.f : bJ ? 4.f : bBeach ? 8.f : bCat ? 6.f : 7.f);
		}
	}
	// The J/22 suit's jib pockets are sail detail (High and Ultra); below it her jib is plain. The Hobie's and the Veyrholm
	// 69's jib battens are the sail's own on every tier, and a plain jib has none on any.
	for (const ESailingQuality Tier : { ESailingQuality::Low, ESailingQuality::Medium, ESailingQuality::High, ESailingQuality::Ultra })
	{
		USailingSettings::Get()->Quality = Tier;
		const bool bDetail = Tier >= ESailingQuality::High;
		for (const EBoatType Type : { EBoatType::J22, EBoatType::Hobie16, EBoatType::HR69, EBoatType::Catalina30 })
		{
			Pawn->SetBoat(int32(Type));
			Pawn->HoldForTests(65., 9.);
			TestWorld.Tick(3);
			const UMaterialInterface* Mat = Pawn->GetSailMesh(1)->GetMaterial(0);
			if (!TestNotNull(TEXT("Jib instance"), Mat)) continue;
			Param(Mat, TEXT("Detail"), bDetail ? 1.f : 0.f);
			Param(Mat, TEXT("BattenCount"), Type == EBoatType::J22 ? (bDetail ? 3.f : 0.f) : Type == EBoatType::Catalina30 ? 0.f : 4.f);
		}
	}
	USailingSettings::Get()->Quality = ESailingQuality::Ultra;
	for (int32 K : { 0, 1 })
	{
		const FString Name = K == 0 ? TEXT("MI_Frigate_Sailcloth") : TEXT("MI_Frigate_SailclothFA");
		const FString Path = TEXT("/Game/Boats/Frigate/Materials/") + Name + TEXT(".") + Name;
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Path))
		{
			TestTrue(TEXT("Frigate canvas uses cloth"), Mat->GetMaterial() == Cloth);
			Param(Mat, TEXT("Cut"), K == 0 ? 4.f : 5.f);
			Param(Mat, TEXT("PanelWidth"), .5715f);
		}
		else AddError(Path);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFleetSailGalleryTest, "SailingSim.UI.Gallery.Sails",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FFleetSailGalleryTest::RunTest(const FString&)
{
	const auto Items = SailGallery::ScanRegistry();
	for (const TCHAR* Tag : { TEXT("C22Hero"), TEXT("Bluebonnet") })
	{
		const bool bJ = FString(Tag) == TEXT("Bluebonnet");
		for (const TCHAR* Part : { TEXT("Mainsail"), TEXT("Genoa"), bJ ? TEXT("ClewPatch") : TEXT("TackPatch"),
			bJ ? TEXT("ClothSeam") : TEXT("BattenPocket") })
		{
			const FString Key = FString::Printf(TEXT("/Game/Boats/%s/Details/Sails/SM_%s_%s"), Tag, Tag, Part);
			const auto* Item = SailGallery::Find(Items, Key);
			if (!TestNotNull(Key, Item)) continue;
			TestTrue(Key + TEXT(" searchable"), SailGallery::Matches(*Item, bJ ? TEXT("bluebonnet") : TEXT("weekender"), TEXT("Sails"), {}));
			UStaticMesh* Mesh = Cast<UStaticMesh>(Item->Mesh.TryLoad());
			if (!TestNotNull(TEXT("Sample loads"), Mesh)) continue;
#if WITH_EDITOR
			TestTrue(Key + TEXT(" cloth coordinates"), Mesh->GetNumUVChannels(0) >= 3);
			TestTrue(Key + TEXT(" metre precision"), Mesh->GetNumSourceModels() > 0 &&
				Mesh->GetSourceModel(0).BuildSettings.bUseFullPrecisionUVs);
#endif
			const UMaterialInterface* Mat = Mesh->GetMaterial(0);
			TestTrue(Key + TEXT(" uses the live shader"), Mat && Mat->GetMaterial() && Mat->GetMaterial()->GetName() == TEXT("M_SailCloth"));
		}
	}
	return true;
}
#endif

