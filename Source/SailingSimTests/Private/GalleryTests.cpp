#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshResources.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/WorldSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Gallery.h"
#include "GalleryStage.h"
#include "SailingSettings.h"
#include "UI/SailCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS

// The developer asset gallery (docs/gallery-core/, Inputs/gallery/brief.md G1).
namespace
{
	constexpr EAutomationTestFlags GalleryFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const FGalleryItem* ByName(const TArray<FGalleryItem>& Items, const TCHAR* Name)
	{
		return Items.FindByPredicate([Name](const FGalleryItem& I) { return I.Name.Equals(Name, ESearchCase::CaseSensitive); });
	}
}

// The list from a set of meshes: the folder table's categories and tags, an unknown folder in Other, twins grouped under
// their base, excluded folders left out, names split and numbered from 1, the eight boats added, the search.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGalleryIndexTest, "SailingSim.UI.Gallery.Index", GalleryFlags)
bool FSailingGalleryIndexTest::RunTest(const FString&)
{
	using namespace SailGallery;
	const TArray<FAssetRef> Meshes = {
		{ TEXT("/Game/Boats/Kit"), TEXT("SM_Kit_HornCleat") }, { TEXT("/Game/Boats/Kit"), TEXT("SM_Kit_HornCleat_Light") },
		{ TEXT("/Game/World/Trees"), TEXT("SM_LiveOak_0") }, { TEXT("/Game/World/Trees"), TEXT("SM_LiveOak_0_Far") }, { TEXT("/Game/World/Trees"), TEXT("SM_LiveOak_1") },
		{ TEXT("/Game/World/Houses"), TEXT("SM_HouseNear_Cottage") }, { TEXT("/Game/World/Houses"), TEXT("SM_House_Ranch") },
		{ TEXT("/Game/World/Landmarks"), TEXT("SM_Landmark_NotreDameGarde") },
		{ TEXT("/Game/World/Baked"), TEXT("SM_Marina_Tile_3") }, { TEXT("/Game/World/Far"), TEXT("SM_Far_12") },
		{ TEXT("/Game/Boats/J22Hero"), TEXT("SM_J22H_Hull") }, { TEXT("/Game/Boats/Lagoon42"), TEXT("SM_Lagoon42_Hull") },
		{ TEXT("/Game/World/Seabed"), TEXT("SM_Wreck") },
		{ TEXT("/Game/World/Trees"), TEXT("SM_Orphan_Far") },
		{ TEXT("/Game/Boats/C22Hero/Details/Deck"), TEXT("SM_C22Hero_CockpitTraveller") },
		{ TEXT("/Game/Boats/Bluebonnet/Details/Cabin"), TEXT("SM_Bluebonnet_SaloonUpholstery") },
	};
	int32 Other = 0;
	const TArray<FGalleryItem> Items = BuildIndex(Meshes, &Other);
	const int32 Boats = SailCatalog::Boats().Num();
	TestEqual(TEXT("Ten assets and the fleet: twins grouped, baked tiles and boat parts left out"), Items.Num(), 10 + Boats);
	const FGalleryItem* Traveller = ByName(Items, TEXT("Cockpit traveller"));
	TestTrue(TEXT("Weekender 22 traveller is searchable deck hardware"), Traveller
		&& Matches(*Traveller, TEXT("weekender 22 traveller"), TEXT("Deck hardware"), {}));
	const FGalleryItem* Upholstery = ByName(Items, TEXT("Bluebonnet saloon upholstery"));
	TestTrue(TEXT("Bluebonnet saloon upholstery is searchable cabin hardware"), Upholstery
		&& Matches(*Upholstery, TEXT("bluebonnet saloon"), TEXT("Cabin fittings"), {}));
	TestEqual(TEXT("One in Other"), Other, 1);
	const FGalleryItem* Cleat = ByName(Items, TEXT("Horn cleat"));
	TestTrue(TEXT("Kit: deck hardware, named, its light twin grouped"), Cleat && Cleat->Category == TEXT("Deck hardware") && Cleat->Light.IsValid()
		&& Cleat->Tags.Contains(TEXT("Has light version")) && Cleat->Tags.Contains(TEXT("Hero detail")) && Cleat->bHero);
	TestEqual(TEXT("Its key is the base mesh"), Cleat ? Cleat->Key : FString(), FString(TEXT("/Game/Boats/Kit/SM_Kit_HornCleat.SM_Kit_HornCleat")));
	const FGalleryItem* Oak1 = ByName(Items, TEXT("Live oak 1"));
	const FGalleryItem* Oak2 = ByName(Items, TEXT("Live oak 2"));
	TestTrue(TEXT("Numbered shapes are separate, counted from 1; the far twin under the first"), Oak1 && Oak2 && Oak1->Far.IsValid() && !Oak2->Far.IsValid()
		&& Oak1->Category == TEXT("Trees") && Oak1->Tags.Contains(TEXT("Has far version")));
	const FGalleryItem* Cottage = ByName(Items, TEXT("Cottage"));
	const FGalleryItem* Ranch = ByName(Items, TEXT("Ranch"));
	TestTrue(TEXT("Houses: near and far shore"), Cottage && Ranch && Cottage->Tags.Contains(TEXT("Near shore")) && Ranch->Tags.Contains(TEXT("Far shore"))
		&& Cottage->Category == TEXT("Houses & docks"));
	TestNotNull(TEXT("The names table: Notre-Dame de la Garde"), ByName(Items, TEXT("Notre-Dame de la Garde")));
	const FGalleryItem* Wreck = ByName(Items, TEXT("Wreck"));
	TestTrue(TEXT("A folder the table doesn't name: Other"), Wreck && Wreck->Category == TEXT("Other"));
	TestTrue(TEXT("A twin without its base stands alone"), ByName(Items, TEXT("Orphan far")) != nullptr);
	TestNull(TEXT("Baked tiles are not listed"), Find(Items, TEXT("/Game/World/Baked/SM_Marina_Tile_3")));
	TestNull(TEXT("Nor the boats' parts"), Find(Items, TEXT("/Game/Boats/J22Hero/SM_J22H_Hull")));
	const FGalleryItem* J22 = Find(Items, TEXT("Boat:0"));
	TestTrue(TEXT("The boats come whole, from the fleet"), J22 && J22->BoatType == 0 && J22->Category == TEXT("Boats") && J22->Tags.Contains(TEXT("Lesson boat")));
	TestTrue(TEXT("Sorted: boats first, Other last"), Items.Num() > 1 && Items[0].Category == TEXT("Boats") && Items.Last().Category == TEXT("Other"));

	// The search: every word, any case, against name, folder, category and tags; category and tags must match too.
	TestTrue(TEXT("'live oak' finds the oak"), Oak1 && Matches(*Oak1, TEXT("live OAK"), TEXT("All"), {}));
	TestTrue(TEXT("'kit cleat' finds the cleat by its folder"), Cleat && Matches(*Cleat, TEXT("kit cleat"), TEXT(""), {}));
	TestFalse(TEXT("'kit oak' finds nothing in the trees"), Oak1 && Matches(*Oak1, TEXT("kit oak"), TEXT(""), {}));
	TestFalse(TEXT("The category must match"), Oak1 && Matches(*Oak1, TEXT(""), TEXT("Deck hardware"), {}));
	TestTrue(TEXT("Tags AND together"), Cottage && Matches(*Cottage, TEXT(""), TEXT("Houses & docks"), { TEXT("Near shore") })
		&& !Matches(*Cottage, TEXT(""), TEXT(""), { TEXT("Near shore"), TEXT("Far shore") }));

	TestTrue(TEXT("Names: CamelCase split, sentence case"), DisplayName(TEXT("SM_Kit_HornCleat")).Equals(TEXT("Horn cleat"), ESearchCase::CaseSensitive));
	TestEqual(TEXT("Names: CamelCase split"), DisplayName(TEXT("SM_Kit_Block29")), FString(TEXT("Block 29")));
	TestEqual(TEXT("Names: underscores"), DisplayName(TEXT("SM_Buoy_Can")), FString(TEXT("Buoy can")));
	TestEqual(TEXT("Names: a prefix dropped"), DisplayName(TEXT("SM_Vessel_Committee")), FString(TEXT("Committee")));
	return true;
}

// The real registry: every static mesh under the gallery's folders is listed (as an entry or a twin of one), except the
// excluded folders; the kit's light twins and the trees' far twins are grouped.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGalleryRegistryTest, "SailingSim.UI.Gallery.Registry", GalleryFlags)
bool FSailingGalleryRegistryTest::RunTest(const FString&)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	FARFilter Filter;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	for (const FString& F : SailGallery::RootFolders()) Filter.PackagePaths.Add(FName(*F));
	Filter.bRecursivePaths = true;
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);
	const TArray<FGalleryItem> Items = SailGallery::ScanRegistry();
	TSet<FString> Listed;
	for (const FGalleryItem& I : Items)
	{
		for (const FSoftObjectPath& P : { I.Mesh, I.Light, I.Far }) if (P.IsValid()) Listed.Add(P.ToString());
	}
	int32 Expected = 0, Missing = 0;
	for (const FAssetData& D : Found)
	{
		if (SailGallery::IsExcluded(D.PackagePath.ToString(), D.AssetName.ToString())) continue;
		++Expected;
		if (!Listed.Contains(D.GetSoftObjectPath().ToString())) { ++Missing; if (Missing <= 5) AddInfo(FString::Printf(TEXT("Not listed: %s"), *D.GetObjectPathString())); }
	}
	AddInfo(FString::Printf(TEXT("%d meshes under the gallery's folders, %d to list, %d entries"), Found.Num(), Expected, Items.Num()));
	TestTrue(TEXT("Some meshes found"), Expected > 50);
	TestEqual(TEXT("Every one listed"), Missing, 0);
	const int32 WithLight = Items.FilterByPredicate([](const FGalleryItem& I) { return I.Light.IsValid(); }).Num();
	const int32 WithFar = Items.FilterByPredicate([](const FGalleryItem& I) { return I.Far.IsValid(); }).Num();
	TestTrue(FString::Printf(TEXT("Kit parts carry their light twins (%d)"), WithLight), WithLight > 10);
	TestTrue(FString::Printf(TEXT("Trees carry their far twins (%d)"), WithFar), WithFar > 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVeyrholmInventoryTest, "SailingSim.UI.Gallery.Veyrholm", GalleryFlags)
bool FVeyrholmInventoryTest::RunTest(const FString&)
{
	const TArray<FGalleryItem> Items = SailGallery::ScanRegistry();
	int32 Count = 0, SailSamples = 0;
	for (const FGalleryItem& Item : Items)
	{
		if (!Item.Tags.Contains(TEXT("Veyrholm 69"))) continue;
		++Count;
		UStaticMesh* Mesh = Cast<UStaticMesh>(Item.Mesh.TryLoad());
		if (!TestNotNull(Item.Name, Mesh)) continue;
		TestTrue(Item.Name, Mesh->GetBounds().SphereRadius > 0 && Mesh->GetStaticMaterials().Num() > 0);
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
			TestNotNull(Item.Name + TEXT(" material"), Slot.MaterialInterface.Get());
		if (UMaterialInterface* Mat = Mesh->GetMaterial(0); Mat && Mat->GetName().StartsWith(TEXT("MI_VeyrholmSail")))
		{
			++SailSamples;
			float Param = 0.f;
			const bool bMain = Mat->GetName().EndsWith(TEXT("Main"));
			TestTrue(Item.Name + TEXT(" furling layout"), Mat->GetScalarParameterValue(TEXT("Layout"), Param) && Param == 6.f);
			TestTrue(Item.Name + TEXT(" batten count"), Mat->GetScalarParameterValue(TEXT("BattenCount"), Param) && Param == (bMain ? 6.f : 4.f));
			TestTrue(Item.Name + TEXT(" sailcloth detail"), Mat->GetScalarParameterValue(TEXT("Detail"), Param) && Param == 1.f);
			const FStaticMeshRenderData* Data = Mesh->GetRenderData();
			TestTrue(Item.Name + TEXT(" sail coordinates"), Data && Data->LODResources.Num() > 0 &&
				Data->LODResources[0].VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords() >= 3);
		}
		TestTrue(Item.Name, Item.Category == TEXT("Cabin fittings") || Item.Category == TEXT("Deck hardware"));
	}
	TestTrue(TEXT("Both sails and the three full-scale details"), SailSamples >= 5);
	AddInfo(FString::Printf(TEXT("%d Veyrholm components in the registry"), Count));
	TestTrue(TEXT("The yacht's hardware, sails and furnishings are present"), Count >= 159);
	for (const TCHAR* Query : { TEXT("gooseneck"), TEXT("vang"), TEXT("chainplates"), TEXT("traveller"),
		TEXT("mainsheet block"), TEXT("primary winch"), TEXT("stopper knot"), TEXT("eye splice"), TEXT("halyard coil"),
		TEXT("center windshield"), TEXT("forward cabin window"), TEXT("windshield corner pane"), TEXT("windshield wiper"), TEXT("wiper arm"), TEXT("wiper blade"), TEXT("opening port frame"), TEXT("sliding roof hatch"),
		TEXT("gelcoat rubbing strake"), TEXT("hull outlet"), TEXT("portlight reveal"), TEXT("cockpit coaming"), TEXT("hardtop drip edge"),
		TEXT("furling mainsail"), TEXT("furling jib"), TEXT("sail clew"), TEXT("batten pocket"), TEXT("sailcloth panel seam"),
		TEXT("wheel"), TEXT("recliner"), TEXT("vanity"), TEXT("bunks"), TEXT("locker"),
		TEXT("mixer"), TEXT("reading light"), TEXT("push latch"), TEXT("berth"), TEXT("shower"),
		TEXT("washer"), TEXT("wet locker"), TEXT("engine"), TEXT("drinks cabinet"), TEXT("VHF"), TEXT("barometer"),
		TEXT("port helm pedestal"), TEXT("chart plotter"), TEXT("throttle"), TEXT("wind instrument"),
		TEXT("sail controls"), TEXT("cockpit table"), TEXT("helm seat"), TEXT("cockpit bench"),
		TEXT("instrument repeaters"), TEXT("cup holder"), TEXT("thruster"),
		TEXT("starboard helm pedestal"), TEXT("helm guard rail"), TEXT("engine display"), TEXT("cockpit drain"),
		TEXT("cockpit sole"), TEXT("locker ring pull"), TEXT("steering shaft"), TEXT("table compass"),
		TEXT("drop leaf hinge"), TEXT("cockpit speaker"), TEXT("hardtop trim"), TEXT("washboards"),
		TEXT("plough anchor"), TEXT("electric windlass"), TEXT("anchor chain"), TEXT("chain stopper"),
		TEXT("anchor swivel"), TEXT("bowsprit"), TEXT("boarding gate"), TEXT("lifeline turnbuckle"),
		TEXT("pelican hook"), TEXT("stanchion"), TEXT("pulpit"), TEXT("pushpit"), TEXT("mooring cleat"),
		TEXT("deck vent"), TEXT("deck latch"), TEXT("foredeck locker"), TEXT("closed transom"),
		TEXT("swim platform"), TEXT("boarding ladder"), TEXT("platform ram"), TEXT("platform cylinder"), TEXT("platform piston"), TEXT("platform sleeve"), TEXT("tender garage"),
		TEXT("boarding ladder slide"), TEXT("swim ladder handles"), TEXT("swim ladder stage"), TEXT("boarding ladder stage"),
		TEXT("telescopic swim ladder"), TEXT("inflatable tender"), TEXT("stern lifelines"),
		TEXT("deck hatch hinge"), TEXT("windlass foot switch"), TEXT("pulpit light"), TEXT("stern light"), TEXT("skylight frame"), TEXT("stern guard rail") })
	{
		const FString Search = FString(TEXT("Veyrholm 69 ")) + Query;
		TestTrue(Search, Items.ContainsByPredicate([&](const FGalleryItem& I)
		{
			return I.Mesh.IsValid() && SailGallery::Matches(I, Search, TEXT(""), {});
		}));
	}
	TestNull(TEXT("Composite cockpits stay off the turntable"),
		SailGallery::Find(Items, TEXT("/Game/Boats/HR69/SM_HR69_Cockpit")));
	TestNull(TEXT("Composite interiors stay off the turntable"),
		SailGallery::Find(Items, TEXT("/Game/Boats/HR69/SM_HR69_Interior")));
	return true;
}

// Exercise the registry, loaded boat materials and fallback vertex buffers together.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDeckHardwareTest, "SailingSim.UI.Gallery.DeckHardware", GalleryFlags)
bool FSailingDeckHardwareTest::RunTest(const FString&)
{
	const TArray<FGalleryItem> Items = SailGallery::ScanRegistry();
	struct FDetail
	{
		const TCHAR* Boat;
		const TCHAR* Part;
		const TCHAR* Search;
		const TCHAR* Finish;
	};
	const FDetail Details[] = {
		{ TEXT("C22Hero"), TEXT("CabinPortlight"), TEXT("weekender 22 portlight"), TEXT("PackFit") },
		{ TEXT("Bluebonnet"), TEXT("BronzePortlight"), TEXT("bluebonnet portlight"), TEXT("CastBronze") },
		{ TEXT("C22Hero"), TEXT("PulpitAndTerminals"), TEXT("weekender 22 pulpit"), TEXT("PackFit") },
		{ TEXT("C22Hero"), TEXT("HalyardCoils"), TEXT("weekender 22 halyard"), TEXT("PackFit") },
		{ TEXT("C22Hero"), TEXT("SheetWinchAndTrack"), TEXT("weekender 22 winch"), TEXT("PackFit") },
		{ TEXT("Bluebonnet"), TEXT("PrimaryCapstan"), TEXT("bluebonnet capstan"), TEXT("PackTrim") },
		{ TEXT("Bluebonnet"), TEXT("MooringCleat"), TEXT("bluebonnet mooring"), TEXT("CastBronze") },
		{ TEXT("Bluebonnet"), TEXT("ChainPipe"), TEXT("bluebonnet chain pipe"), TEXT("PackTrim") },
		{ TEXT("Bluebonnet"), TEXT("CowlDeckPlate"), TEXT("bluebonnet cowl"), TEXT("PackTrim") },
	};
	auto CheckFallback = [this](const UStaticMesh* Mesh)
	{
		if (!Mesh || !TestNotNull(*Mesh->GetName(), Mesh->GetRenderData())) return;
		const int32 Count = Mesh->GetNumTriangles(0);
		TestTrue(FString::Printf(TEXT("%s has %d triangles"), *Mesh->GetName(), Count), Count > 0 && Count <= 40000);
		const FStaticMeshVertexBuffer& Buffer = Mesh->GetRenderData()->LODResources[0].VertexBuffers.StaticMeshVertexBuffer;
		int32 Bad = 0;
		for (uint32 I = 0; I < Buffer.GetNumVertices(); ++I)
		{
			if (Buffer.VertexTangentX(I).IsNearlyZero() || Buffer.VertexTangentY(I).IsNearlyZero() ||
				Buffer.VertexTangentZ(I).IsNearlyZero()) ++Bad;
		}
		AddInfo(FString::Printf(TEXT("%s, %d triangles, %d collapsed frames"), *Mesh->GetName(), Count, Bad));
		TestEqual(FString::Printf(TEXT("%s collapsed tangent frames"), *Mesh->GetName()), Bad, 0);
	};
	for (const FDetail& D : Details)
	{
		const FString Path = FString::Printf(TEXT("/Game/Boats/%s/Details/Deck/SM_%s_%s"), D.Boat, D.Boat, D.Part);
		const FGalleryItem* Item = SailGallery::Find(Items, Path);
		if (!TestNotNull(*Path, Item)) continue;
		TestTrue(D.Search, SailGallery::Matches(*Item, D.Search, TEXT("Deck hardware"), {}));
		const UStaticMesh* Mesh = Cast<UStaticMesh>(Item->Mesh.TryLoad());
		if (!TestNotNull(D.Part, Mesh)) continue;
		CheckFallback(Mesh);
		if (FCString::Strcmp(D.Part, TEXT("HalyardCoils")) == 0)
		{
			// The pole lift padeye is high up the same spar. Including it makes the coils tiny on stage.
			const double Height = Mesh->GetBoundingBox().GetSize().Z;
			TestTrue(TEXT("Halyard coils and three cleats fit the lower metre of mast"), Height > 40. && Height < 100.);
		}
		const FString Finish = FString::Printf(TEXT("MI_Boat_%s_%s"), D.Boat, D.Finish);
		TestTrue(*Finish, Mesh->GetStaticMaterials().ContainsByPredicate([&](const FStaticMaterial& M)
			{ return M.MaterialInterface && M.MaterialInterface->GetName() == Finish; }));
	}
	for (const TCHAR* Path : { TEXT("/Game/Boats/C22Hero/SM_C22Hero_Rudder"), TEXT("/Game/Boats/C22Hero/SM_C22Hero_Boom"),
		TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Wheel"), TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Boom") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (TestNotNull(Path, Mesh)) CheckFallback(Mesh);
	}
	return true;
}

// The stage without a screen: a mesh shown (loaded, standing on the floor, framed), its stats, a forced LOD, the
// wireframe override and the overlay; the graphics snapshot round trip; the framing distance; the compare split.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGalleryStageTest, "SailingSim.Smoke.GalleryStage", GalleryFlags)
bool FSailingGalleryStageTest::RunTest(const FString&)
{
	TestEqual(TEXT("A 1 m sphere fills 70% of a 46.8 deg view from about 3.1 m"), AGalleryStage::FramingDistanceCm(100.f, 46.8f, 0.7f), 100.f / FMath::Sin(FMath::DegreesToRadians(46.8f * 0.35f)), 0.01f);
	TestEqual(TEXT("Tiers by name"), AGalleryStage::TierFromName(TEXT("ultra")), 3);
	TestEqual(TEXT("And an unknown one"), AGalleryStage::TierFromName(TEXT("Epic")), -1);
	const FIntPoint Size(8, 2);
	TArray<FColor> A, B;
	A.Init(FColor::Red, 16);
	B.Init(FColor::Blue, 16);
	const TArray<FColor> Split = AGalleryStage::CompareSplit(A, B, Size);
	TestTrue(TEXT("Compare: A left, the 3 px split white, B right"), Split.Num() == 16 && Split[0] == FColor::Red && Split[4] == FColor::White && Split[15] == FColor::Blue);

	SailGallery::FGraphicsSnapshot Was = SailGallery::FGraphicsSnapshot::Capture();
	USailingSettings* S = USailingSettings::Get();
	const ESailingQuality Q = S->Quality;
	S->Quality = Q == ESailingQuality::Ultra ? ESailingQuality::Low : ESailingQuality::Ultra;
	S->ShadowQuality = 2;
	TestTrue(TEXT("A change shows"), SailGallery::FGraphicsSnapshot::Capture() != Was);
	Was.Restore(nullptr, false);
	TestTrue(TEXT("Restore puts it back"), SailGallery::FGraphicsSnapshot::Capture() == Was && S->Quality == Q);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingGalleryWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	AGalleryStage* Stage = World->SpawnActor<AGalleryStage>();
	if (TestNotNull(TEXT("A stage"), Stage))
	{
		FGalleryItem Cube;
		Cube.Name = TEXT("Cube");
		Cube.Mesh = FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube"));
		Cube.Key = Cube.Mesh.ToString();
		Stage->Show(Cube);
		for (int32 I = 0; I < 300 && Stage->IsLoading(); ++I) { FlushAsyncLoading(); ++GFrameCounter; World->Tick(LEVELTICK_All, 1.f / 60.f); }
		const FGalleryStats St = Stage->GetStats();
		// The engine's cube is subdivided (48 triangles on this engine): the count is its LOD 0's.
		const UStaticMesh* CubeMesh = Cast<UStaticMesh>(Cube.Mesh.ResolveObject());
		const int32 Lod0 = CubeMesh && CubeMesh->GetRenderData() ? CubeMesh->GetRenderData()->LODResources[0].GetNumTriangles() : -1;
		TestTrue(FString::Printf(TEXT("Shown: the cube's LOD 0 triangles (%d)"), St.Triangles), St.Triangles >= 12 && St.Triangles == Lod0);
		TestTrue(TEXT("A metre across"), St.SizeM.Equals(FVector(1.0), 0.01));
		TestTrue(TEXT("Its path"), St.Path.Contains(TEXT("/Engine/BasicShapes/Cube")));
		const UStaticMeshComponent* D = Stage->FindComponentByClass<UStaticMeshComponent>();
		TestTrue(TEXT("Standing on the floor: its lowest point at the turntable"), D && FMath::IsNearlyEqual(float(D->Bounds.Origin.Z - D->Bounds.BoxExtent.Z), float(Stage->GetActorLocation().Z), 0.5f));
		Stage->SetDetail(EGalleryDetail::Lod, 0);
		TestEqual(TEXT("LOD 0 forced"), D ? D->ForcedLodModel : -1, 1);
		Stage->SetDetail(EGalleryDetail::Auto);
		TestEqual(TEXT("Auto again"), D ? D->ForcedLodModel : -1, 0);
		Stage->SetView(EGalleryView::Wireframe);
		const bool bWireMat = D && D->GetMaterial(0) && D->GetMaterial(0)->GetName() == TEXT("M_GalleryWire");
		TestTrue(TEXT("Wireframe: the wire material on every slot"), bWireMat);
		Stage->SetView(EGalleryView::LitWire);
		TestTrue(TEXT("Lit + wire: its own material with the wire over it"), D && D->GetMaterial(0) && D->GetMaterial(0)->GetName() != TEXT("M_GalleryWire")
			&& D->GetOverlayMaterial() && D->GetOverlayMaterial()->GetName() == TEXT("M_GalleryWire"));
		Stage->SetView(EGalleryView::Lit);
		TestTrue(TEXT("Lit: no overlay"), D && !D->GetOverlayMaterial());

		// G3: a whole boat, the player's assembly, still on the stage with her keel on the floor; a mesh again puts her away.
		FGalleryItem J22;
		J22.Key = TEXT("Boat:0");
		J22.Name = TEXT("J/22");
		J22.BoatType = 0;
		J22.Category = TEXT("Boats");
		Stage->Show(J22);
		++GFrameCounter;
		World->Tick(LEVELTICK_All, 1.f / 60.f);
		const FGalleryStats Whole = Stage->GetStats();
		const FBoxSphereBounds Box = Stage->SubjectBounds();
		AddInfo(FString::Printf(TEXT("J/22 whole: %d triangles in %d parts, %.2f x %.2f x %.2f m, lowest point %.2f m over the floor"), Whole.Triangles, Whole.Lods,
			Whole.SizeM.X, Whole.SizeM.Y, Whole.SizeM.Z, (Box.Origin.Z - Box.BoxExtent.Z - Stage->GetActorLocation().Z) / 100.0));
		TestTrue(TEXT("A whole boat is shown"), Stage->IsBoatShown() && Whole.Triangles > 1000 && Whole.Lods >= 4);
		TestTrue(TEXT("About her length (22 ft, with her rig's spread)"), Whole.SizeM.GetMax() > 6.0 && Whole.SizeM.GetMax() < 14.0);
		TestTrue(TEXT("Her keel on the floor (within 25 cm)"), FMath::Abs(float(Box.Origin.Z - Box.BoxExtent.Z - Stage->GetActorLocation().Z)) < 25.f);
		Stage->SetView(EGalleryView::LitWire);
		Stage->SetView(EGalleryView::Lit);
		Stage->Show(Cube);
		for (int32 I = 0; I < 60 && Stage->IsLoading(); ++I) { FlushAsyncLoading(); ++GFrameCounter; World->Tick(LEVELTICK_All, 1.f / 60.f); }
		TestFalse(TEXT("A mesh again: the boat put away"), Stage->IsBoatShown());
	}
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
