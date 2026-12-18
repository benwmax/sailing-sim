#include "Misc/AutomationTest.h"
#include "HR69Walk.h"
#include "HR69Platform.h"
#include "SailboatPawn.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HR69Rig.h"
#include "BoatModel.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69WalkTest, "SailingSim.Fleet.HR69Walk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69WalkTest::RunTest(const FString&)
{
	using namespace HR69Walk;
	TestTrue(TEXT("Companionway landing clear"), Clear(Entrance()));
	TestFalse(TEXT("Inside the saloon table"), Clear(FVector2D(-0.5, 0.95)));
	TestFalse(TEXT("Forward writing table"), Clear(FVector2D(4.43, 1.17)));
	TestFalse(TEXT("Engine bay strainers"), Clear(FVector2D(-5.75, -.2)));
	TestTrue(TEXT("A hitch cannot take the camera through the engine room"),
		Move(FVector2D(-1.75, 0), FVector2D(-5, 0)).X > -2);
	// Flood the floor at 5 cm. All the open rooms need to connect to the bottom of the steps.
	auto Metres = [](FIntPoint P) { return FVector2D(P.X * .05, P.Y * .05); };
	TArray<FIntPoint> Stack = { FIntPoint(-35, -13) };
	TSet<FIntPoint> Visited;
	while (Stack.Num())
	{
		const FIntPoint P = Stack.Pop(EAllowShrinking::No);
		if (Visited.Contains(P) || !Clear(Metres(P))) continue;
		Visited.Add(P);
		for (const FIntPoint D : { FIntPoint(1,0), FIntPoint(0,1), FIntPoint(-1,0), FIntPoint(0,-1) })
			Stack.Add(P + D);
	}
	for (const FIntPoint P : { FIntPoint(-80, -7), FIntPoint(-124, 0), FIntPoint(-125, 25), FIntPoint(-60, 30),
		FIntPoint(-62, -33), FIntPoint(-20, -17), FIntPoint(40, -20), FIntPoint(40, 18),
		FIntPoint(68, -22), FIntPoint(68, 17), FIntPoint(90, 0), FIntPoint(-100, 30), FIntPoint(-145, -23),
		FIntPoint(103, -17), FIntPoint(-105, -9), FIntPoint(-97, -24) })
		TestTrue(FString::Printf(TEXT("Can walk to %s"), *Metres(P).ToString()), Visited.Contains(P));
	return true;
}

#if WITH_EDITOR
// Check the buffers Unreal actually draws on non-Nanite hardware. Simplifying
// tiny bevels can collapse tangent frames even when the FBX source is sound.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69HelmTest, "SailingSim.Visual.HR69Helm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69HelmTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Boats/HR69/SM_HR69_Cockpit"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_HelmPedestal"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_PortHelmPedestal"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_ChartPlotter"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_InstrumentRepeaters") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!TestNotNull(Path, Mesh)) continue;
		const int32 Index = Mesh->GetMaterialIndex(TEXT("HR69Helm"));
		if (!TestTrue(FString(Path) + TEXT(" instrument material slot"), Index != INDEX_NONE)) continue;
		const UMaterialInterface* Panel = Mesh->GetMaterial(Index);
		FLinearColor Values;
		TestTrue(FString(Path) + TEXT(" heading, speed and apparent wind inputs"),
			Panel && Panel->GetVectorParameterValue(TEXT("Telemetry"), Values));
	}
	const UStaticMesh* Wheel = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/HR69/SM_HR69_Wheel"));
	if (TestNotNull(TEXT("Steering wheel"), Wheel))
	{
		const FBox Bounds = Wheel->GetBoundingBox();
		TestTrue(TEXT("Rim centred on shaft"), FMath::Abs(Bounds.GetCenter().Y) < .1 && FMath::Abs(Bounds.GetCenter().Z) < .1);
		TestTrue(TEXT("Hands on 45 cm grip"), FMath::IsNearlyEqual(Bounds.GetExtent().Y, 46.6, .3));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69WiperTest, "SailingSim.Visual.HR69Wipers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHR69WiperTest::RunTest(const FString&)
{
	using namespace HR69Wipers;
	TestEqual(TEXT("No lens rain under hardtop"), LensExposure(FVector(-372,16,298)), 0.f);
	TestEqual(TEXT("Helm in partial shelter"), LensExposure(FVector(-622,-88,313)), .25f);
	TestEqual(TEXT("Lens rain above roof"), LensExposure(FVector(-372,16,390)), 1.f);
	TestEqual(TEXT("Lens rain on foredeck"), LensExposure(FVector(100,0,285)), 1.f);
	FDrive Drive;
	TestFalse(TEXT("No idle uploads"), Drive.Step(.1, .6f));
	Drive.Toggle();
	Drive.Step(.5, .6f);
	TestTrue(TEXT("Only swept strips clear"), Drive.Clear[Samples - 1] > .79f && Drive.Clear[0] == 0.f);
	TestTrue(TEXT("Opposite arms, parallel blades"), FMath::IsNearlyEqual(Drive.Pose(2).GetLocation().Y, -PivotY, .01)
		&& FMath::IsNearlyEqual(Drive.Pose(5).GetLocation().Y, PivotY, .01)
		&& Drive.Pose(2).GetRotation().Equals(Drive.Pose(5).GetRotation()));
	Drive.Cycle();
	Drive.Step(.25, .6f);
	TestTrue(TEXT("Fast reaches inner limit"), Drive.Clear[0] > .97f && FMath::IsNearlyEqual(Drive.Pose(5).GetLocation().Y, 4., .01));
	Drive.Toggle();
	Drive.Step(.6, .6f);
	TestTrue(TEXT("Parks with residual clear patch"), Drive.Phase == 0. && Drive.Clear[Samples - 1] > .9f);
	TestTrue(TEXT("Final wet upload"), Drive.Step(3., .6f) && !Drive.bRecovering);
	Drive.Cycle();
	Drive.Toggle();
	Drive.Step(2.5, .6f);
	TestTrue(TEXT("Intermittent pauses at park"), Drive.Phase == 0. && Drive.Dwell == 2.5);
	FDrive Fine = Drive;
	Drive.Step(4.1, .6f);
	for (int32 I=0; I<410; ++I) Fine.Step(.01, .6f);
	float Error = 0.f;
	for (int32 I=0; I<Samples; ++I) Error = FMath::Max(Error, FMath::Abs(Drive.Clear[I] - Fine.Clear[I]));
	TestTrue(TEXT("Long frames crossing dwell and reversal preserve the wipe"), Error < .0001f && Drive.Phase > .5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoatGlazingTest, "SailingSim.Visual.Glazing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoatGlazingTest::RunTest(const FString&)
{
	const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/HR69/SM_HR69_Glass"));
	if (!Mesh || !Mesh->GetRenderData() || Mesh->GetRenderData()->LODResources.IsEmpty())
	{
		AddError(TEXT("Missing yacht glazing"));
		return false;
	}
	const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
	TestEqual(TEXT("One translucent section"), Lod.Sections.Num(), 1);
	const FStaticMeshVertexBuffer& Vertices = Lod.VertexBuffers.StaticMeshVertexBuffer;
	if (!TestTrue(TEXT("Glass class UV channel"), Vertices.GetNumTexCoords() >= 2)) return false;
	uint32 Classes = 0;
	bool bSill = false, bTop = false, bAligned = true;
	for (uint32 Index=0; Index<Vertices.GetNumVertices(); ++Index)
	{
		const int32 Kind = FMath::RoundToInt(FMath::Abs(Vertices.GetVertexUV(Index, 1).Y - .5f) - 1.5f);
		const FVector2f UV = Vertices.GetVertexUV(Index, 0);
		if (Kind == 0 && UV.X > 2.f)
		{
			const FVector3f Pos = Lod.VertexBuffers.PositionVertexBuffer.VertexPosition(Index);
			bAligned &= FMath::Abs(FMath::Abs(Pos.Y) - 100.f * FMath::Abs(UV.X - 3.f)) < .2f
				&& FMath::Abs(Pos.Z - (256.5f + UV.Y * 94.07f)) < .2f;
			bSill |= UV.Y < .01f;
			bTop |= UV.Y > .96f;
		}
		if (Kind >= 0 && Kind < 4) Classes |= 1u << Kind;
	}
	TestTrue(TEXT("Blade coordinates line up with the imported pane"), bSill && bTop && bAligned);
	TestEqual(TEXT("Screen, cabin, hull and hatch panes"), Classes, 15u);
	const UMaterialInterface* Glass = Mesh->GetMaterial(0);
	if (!TestNotNull(TEXT("Mixed glazing"), Glass)) return false;
	float Clear=0, Hull=0, Cabin=0, Roof=0;
	TestTrue(TEXT("Keep the view from the helm clear and the roof darkest"),
		Glass->GetScalarParameterValue(TEXT("ScreenDensity"), Clear) &&
		Glass->GetScalarParameterValue(TEXT("HullDensity"), Hull) &&
		Glass->GetScalarParameterValue(TEXT("CabinDensity"), Cabin) &&
		Glass->GetScalarParameterValue(TEXT("RoofDensity"), Roof) &&
		Clear > 0 && Clear < .25f && Clear < Hull && Hull < Cabin && Cabin < Roof && Roof < 1);
	// The J/22 hero's cabin acrylic keeps its own smoked glass: M_J22HeroGlass, with the pane finish and the texture
	// loop's Age and Care haze (docs/texloop-acrylic), at the importer's opacities.
	const UMaterial* HeroGlass = LoadObject<UMaterial>(nullptr, TEXT("/Game/Boats/J22Hero/M_J22HeroGlass"));
	for (const TCHAR* Part : { TEXT("PortlightAcrylic"), TEXT("HatchAcrylic") })
	{
		const FString Path = FString(TEXT("/Game/Boats/J22Hero/MI_J22H_")) + Part;
		const UMaterialInterface* Acrylic = LoadObject<UMaterialInterface>(nullptr, *Path);
		float Opacity = 0, IsAcrylic = 0, Age = 0, Care = 0;
		TestTrue(Path, HeroGlass && Acrylic && Acrylic->GetMaterial() == HeroGlass &&
			Acrylic->GetScalarParameterValue(TEXT("Opacity"), Opacity) && Opacity == (Part[0] == 'P' ? .8f : .6f) &&
			Acrylic->GetScalarParameterValue(TEXT("Acrylic"), IsAcrylic) && IsAcrylic == 1.f);
		// Weathering: Age unset (-1: the boat as baked, as in play) and Care 0.5 until the pawn's AgeDevPart sets them.
		TestTrue(Path + TEXT(" weathers by Age and Care"), Acrylic &&
			Acrylic->GetScalarParameterValue(TEXT("Age"), Age) && Age == -1.f &&
			Acrylic->GetScalarParameterValue(TEXT("Care"), Care) && Care == .5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69FallbackTest, "SailingSim.Visual.HR69Fallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHR69FallbackTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Boats/HR69/SM_HR69_Cockpit"), TEXT("/Game/Boats/HR69/SM_HR69_Wheel"),
		TEXT("/Game/Boats/HR69/SM_HR69_SwimPlatform"), TEXT("/Game/Boats/HR69/SM_HR69_Transom"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_BathingPlatform"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_BowRollerAndAnchor"),
		TEXT("/Game/Boats/HR69/SM_HR69_Boom"), TEXT("/Game/Boats/HR69/SM_HR69_Interior"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_MastWinchesAndHalyardOrganisers") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!TestNotNull(Path, Mesh) || !TestNotNull(Path, Mesh->GetRenderData())) continue;
		const int32 Triangles = Mesh->GetNumTriangles(0);
		TestTrue(FString::Printf(TEXT("%s fallback triangle budget"), Path), Triangles > 0 && Triangles <= 40000);
		const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
		const FStaticMeshVertexBuffer& Buffer = Lod.VertexBuffers.StaticMeshVertexBuffer;
		int32 Bad = 0;
		for (uint32 I = 0; I < Buffer.GetNumVertices(); ++I)
		{
			if (Buffer.VertexTangentX(I).IsNearlyZero() || Buffer.VertexTangentY(I).IsNearlyZero() ||
				Buffer.VertexTangentZ(I).IsNearlyZero()) ++Bad;
		}
		AddInfo(FString::Printf(TEXT("%s fallback, %d triangles, %d collapsed frames"), Path, Triangles, Bad));
		TestEqual(FString::Printf(TEXT("%s collapsed tangent frames"), Path), Bad, 0);
	}
	return true;
}
#endif


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69PlatformTest, "SailingSim.Visual.HR69Platform",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHR69PlatformTest::RunTest(const FString&)
{
	using namespace HR69Platform;
	// Inspect the entire stroke, including both reversals and the piston overlap.
	TestFalse(TEXT("Stay clear of the centre guard rail"), HR69Walk::OnStern({-10.70, 0.}, true));
	TestFalse(TEXT("No step through the port gate"), HR69Walk::OnStern({-10.75, -1.21}, true));
	TestFalse(TEXT("No step into the tender"), HR69Walk::OnStern({-10.98, 0.}, true));
	double Previous = 0;
	for (int32 I = 0; I <= 100; ++I)
	{
		const double Phase = I * .01;
		const FPose Pose(Phase);
		const FVector Pin = Pose.Door.TransformPosition(Foot);
		TestTrue(TEXT("Door rotates about the sill"), Pose.Door.TransformPosition(Hinge).Equals(Hinge, .001));
		TestTrue(TEXT("Piston meets the moving lug"), Pose.Rod.TransformPosition(Foot).Equals(Pin, .001));
		TestTrue(TEXT("Barrel stays pinned to garage"), Pose.Barrel.TransformPosition(Head).Equals(Head, .001));
		const FVector Axis = (Foot - Head).GetSafeNormal();
		const FVector SleeveEnd = Pose.Tube.TransformPosition(Head + 158 * Axis);
		const double Exposed = FVector::Distance(SleeveEnd, Pin);
		TestTrue(TEXT("Piston remains engaged without striking the gland"), Exposed > 9 && Exposed < 82.4);
		TestTrue(TEXT("Stroke increases monotonically"), Exposed > Previous);
		Previous = Exposed;
	}
	TestTrue(TEXT("Reverse without jumping"), FMath::IsNearlyEqual(Advance(Advance(.41, true, .3), false, .3), .41, 1.e-7));

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingPlatformWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	ASailboatPawn* Pawn = World->SpawnActor<ASailboatPawn>();
	if (TestNotNull(TEXT("Spawn player"), Pawn))
	{
		Pawn->SetBoat(int32(Sailing::EBoatType::HR69));
		Pawn->Boat.GetMooringLines().emplace_back();
		auto View = [&] { Pawn->OnButton(FInputActionValue(true), TEXT("CockpitView")); };
		auto Walk = [&](double Forward, double Right, int32 Frames)
		{
			Pawn->OnAxis(FInputActionValue(float(-Forward)), TEXT("MainSheet"));
			Pawn->OnAxis(FInputActionValue(float(Right)), TEXT("Tiller"));
			for (int32 I = 0; I < Frames; ++I) Pawn->UpdateCockpitCamera(.05f);
		};
		if (TestEqual(TEXT("All moving pieces loaded"), Pawn->PlatformParts.Num(), int32(PartCount) + 3))
		{
			Pawn->UpdatePlatform(2.5f);
			TestTrue(TEXT("Half stroke"), Pawn->PlatformParts[Leaf]->GetRelativeTransform().Equals(FPose(.5).Door, .001));
			TestFalse(TEXT("Ladder stays off moving platform"), Pawn->PlatformParts[Boarding]->IsVisible());
			View();
			if (TestTrue(TEXT("Twin pantographs and blades at helm"), Pawn->HasWipers()))
			{
				const FTransform Rest = Pawn->WiperParts[2]->GetRelativeTransform();
				Pawn->OnButton(FInputActionValue(true), TEXT("Wipers"));
				Pawn->UpdateWipers(.5f);
				TestFalse(TEXT("Helm starts blade"), Rest.Equals(Pawn->WiperParts[2]->GetRelativeTransform()));
				Pawn->OnButton(FInputActionValue(true), TEXT("WiperSpeed"));
				Pawn->UpdateWipers(.25f);
				TestTrue(TEXT("Change speed in motion"), Pawn->Wipers.Phase == .5);
				Pawn->OnButton(FInputActionValue(true), TEXT("Wipers"));
				Pawn->UpdateWipers(.5f);
				TestTrue(TEXT("Off returns to parked pose"), Rest.Equals(Pawn->WiperParts[2]->GetRelativeTransform(), .001));
			}
			View();
			TestTrue(TEXT("Moored view cycle reaches the aft deck"), Pawn->WalkArea == ASailboatPawn::EWalkArea::Stern);
			Walk(1,0,60);
			TestTrue(TEXT("Moving platform blocks access"), Pawn->WalkPosition.X >= -10.72);
			Pawn->UpdatePlatform(3);
			TestTrue(TEXT("Boarding slide emerging"), Pawn->PlatformParts[BoardingSlide]->GetRelativeLocation().X > 0.);
			Pawn->UpdatePlatform(1.5f);
			Walk(1,0,12);
			TestTrue(TEXT("Extending ladder blocks access"), Pawn->WalkPosition.X >= HR69Walk::TopX);
			const FTransform Partial = Pawn->PlatformParts[Swim4]->GetRelativeTransform();
			TestFalse(TEXT("Swim rails extending"), Partial.Equals(FTransform::Identity));
			Pawn->Boat.GetMooringLines().clear();
			Pawn->UpdatePlatform(.4f);
			Pawn->Boat.GetMooringLines().emplace_back();
			Pawn->UpdatePlatform(.4f);
			TestTrue(TEXT("Reversing retraces swim stroke"), Partial.Equals(Pawn->PlatformParts[Swim4]->GetRelativeTransform(), .001));
			Pawn->UpdatePlatform(1);
			for (int32 I = BoardingSlide; I < Cylinder; ++I)
				TestTrue(TEXT("Ladder seated"), Pawn->PlatformParts[I]->IsVisible() &&
					Pawn->PlatformParts[I]->GetRelativeTransform().Equals(FTransform::Identity, .001));
			Walk(1,0,60);
			TestTrue(TEXT("Walk down to the teak"), Pawn->WalkPosition.X < -11.7 && FMath::IsNearlyEqual(HR69Walk::DeckHeight(Pawn->WalkPosition), .45, 1.e-5));
			Walk(0,1,60);
			TestTrue(TEXT("Walk across without leaving the edge"), Pawn->WalkPosition.Y < -1.4 && Pawn->WalkPosition.Y >= -1.48);
			Walk(-1,0,40);
			TestTrue(TEXT("Tender garage blocks forward motion"), Pawn->WalkPosition.X <= -11.10);
			Walk(1,0,20);
			Walk(0,-1,43);
			Walk(-1,0,90);
			TestTrue(TEXT("Return via the ladder"), Pawn->WalkPosition.X > -9.);
			Walk(1,0,90);
			TestTrue(TEXT("Standing on the platform at cast-off"), Pawn->WalkPosition.X < HR69Walk::BottomX);
			Pawn->ToggleDockLines();
			Pawn->UpdateRigVisuals(.1f);
			TestTrue(TEXT("Cast off returns walker to helm"), Pawn->WalkArea == ASailboatPawn::EWalkArea::None && Pawn->bCockpit);
			Pawn->UpdatePlatform(1);
			TestTrue(TEXT("Platform remains level as ladders retract"), Pawn->PlatformParts[Leaf]->GetRelativeTransform().Equals(FTransform::Identity));
			TestFalse(TEXT("Boarding feet lifting"), Pawn->PlatformParts[Boarding4]->GetRelativeTransform().Equals(FTransform::Identity));
			Pawn->UpdatePlatform(7);
			TestTrue(TEXT("Closed and latched"), Pawn->ClosedTransom->IsVisible() && !Pawn->PlatformParts[Leaf]->IsVisible());
			View();
			TestTrue(TEXT("Original cabin view still accessible underway"), Pawn->WalkArea == ASailboatPawn::EWalkArea::Cabin);
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69DeckTest, "SailingSim.Visual.HR69Deck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69DeckTest::RunTest(const FString&)
{
	// Gallery captures and the two stern states retain their boat-local frames in centimetres.
	auto Bounds = [this](const TCHAR* Part, bool bGallery = true)
	{
		const FString Path = FString(bGallery ? TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_")
			: TEXT("/Game/Boats/HR69/SM_HR69_")) + Part;
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		return TestNotNull(Path, Mesh) ? Mesh->GetBoundingBox() : FBox(ForceInit);
	};
	const FBox Door = Bounds(TEXT("Transom"), false);
	const FBox Open = Bounds(TEXT("SwimPlatform"), false);
	const FBox Teak = Bounds(TEXT("BathingPlatform"));
	const FBox Steps = Bounds(TEXT("BoardingLadder"));
	const FBox Water = Bounds(TEXT("TelescopicSwimLadder"));
	TestTrue(TEXT("Door and detachable lifelines stow at the transom"), Door.Min.X > -1100 && Door.Max.X < -1040 && Door.Min.Z > 40);
	TestTrue(TEXT("Platform reaches the sill and extends aft of the transom"),
		Teak.IsInsideOrOn(HR69Platform::Hinge) && Teak.Min.X < HR69Platform::Hinge.X - 110 &&
		Teak.Max.X > HR69Platform::Hinge.X + 8 && Teak.Max.X < HR69Platform::Hinge.X + 9);
	TestTrue(TEXT("Boarding ladder seats on the teak and reaches the deck"), Teak.Intersect(Steps) && Steps.Max.Z > 170);
	// Nanite can pad the preview bounds. Check the deployed component itself for depth.
	TestTrue(TEXT("Swim ladder reaches below the water and belongs to the open assembly"),
		Teak.Intersect(Water) && Water.Min.Z < -60 && Open.IsInsideOrOn(Water.GetCenter()) && Open.Min.Z <= Water.Min.Z + 1.);
	const FBox Anchor = Bounds(TEXT("PloughAnchor"));
	const FBox Cable = Bounds(TEXT("AnchorChain"));
	const FBox Swivel = Bounds(TEXT("AnchorSwivel"));
	TestTrue(TEXT("Anchor sits in the roller channel"), Anchor.Intersect(Bounds(TEXT("BowspritAndRollers"))));
	TestTrue(TEXT("Swivel joins the shank to the chain"), Anchor.Intersect(Swivel) && Swivel.Intersect(Cable));
	TestTrue(TEXT("Chain reaches the stopper and windlass"),
		Cable.Intersect(Bounds(TEXT("ChainStopper"))) && Cable.Intersect(Bounds(TEXT("ElectricWindlass"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69RigTest, "SailingSim.Visual.HR69Rig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69RigTest::RunTest(const FString&)
{
	auto Load = [this](const TCHAR* Part)
	{
		const FString Path = FString::Printf(TEXT("/Game/Boats/HR69/SM_HR69_%s"), Part);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		TestNotNull(Path, Mesh);
		return Mesh;
	};
	auto Point = [this](UStaticMesh* Part, FName Name) -> FVector
	{
		const UStaticMeshSocket* S = Part ? Part->FindSocket(Name) : nullptr;
		if (!TestNotNull(Name.ToString(), S)) return FVector::ZeroVector;
		return S->RelativeLocation;
	};
	UStaticMesh* Hull = Load(TEXT("Hull"));
	UStaticMesh* Mast = Load(TEXT("Mast"));
	UStaticMesh* Boom = Load(TEXT("Boom"));
	UStaticMesh* Car = Load(TEXT("Traveler"));
	UStaticMesh* High = Load(TEXT("SheetBlock"));
	UStaticMesh* Low = Load(TEXT("ReturnBlock"));
	// Static turns and moving lines must share the same colourway. Check
	// the imported Pack V on the turntable meshes, including FBX's V flip.
	auto CheckBraid = [this](const TCHAR* Part, int32 Look)
	{
		const FString Path = FString::Printf(TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_%s"), Part);
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!TestNotNull(Path, Mesh) || !TestNotNull(Path, Mesh->GetRenderData())) return;
		const auto& Vertices = Mesh->GetRenderData()->LODResources[0].VertexBuffers.StaticMeshVertexBuffer;
		if (!TestTrue(Path + TEXT(" carries the cover and pack UV sets"), Vertices.GetNumTexCoords() >= 2)) return;
		int32 Count = 0;
		for (uint32 I = 0; I < Vertices.GetNumVertices(); ++I)
		{
			const FVector2f Pack = Vertices.GetVertexUV(I, 1);
			if (FMath::IsNearlyEqual(FMath::Abs(Pack.Y - .5f), Look + 1.5f, .01f)) ++Count;
		}
		TestTrue(Path + TEXT(" retains the braided cover"), Count > 100);
	};
	CheckBraid(TEXT("PrimaryWinch"), 11);
	CheckBraid(TEXT("WhippedFigureEight"), 11);
	CheckBraid(TEXT("MainsheetEyeSplice"), 0);
	CheckBraid(TEXT("HalyardCoil"), 4);
	const Sailing::FBoatConfig C = Sailing::FBoatConfig::Make(Sailing::EBoatType::HR69);
	const FVector Pivot(C.MainLuffX * 100, 0, C.BoomZ * 100);
	const FVector Centre = Point(Hull, TEXT("Traveler_C"));
	const double Travel = FMath::Abs(Centre.X - Pivot.X) * FMath::Tan(FMath::DegreesToRadians(C.TravelerRangeDeg));
	TestTrue(TEXT("Car stops before the end buffers"), Travel + 12.6 < Point(Hull, TEXT("Traveler_S")).Y);
	TestTrue(TEXT("Upper swivel seats below its cross pin"),
		(Point(Boom,TEXT("SheetSwivel")) + FVector(0,0,6.4)).Equals(Point(Boom,TEXT("Boom_Mainsheet")),.01));
	for (const TCHAR* Side : { TEXT("P"), TEXT("S") })
	{
		const FVector Lead = Point(Hull, *FString::Printf(TEXT("JibLead_%s"), Side));
		const FVector Entry = Point(Hull, *FString::Printf(TEXT("JibWinch_%s"), Side));
		const FVector Drum(-494., Side[0] == TEXT('S') ? 204. : -204., Entry.Z);
		const FVector Radius = Entry - Drum;
		TestTrue(TEXT("Genoa sheet lands on the first wrap outside the drum"),
			FMath::IsNearlyEqual(Radius.Size(), 11.84, .08) && FMath::IsNearlyEqual(Entry.Z, 237.24, .1));
		TestTrue(TEXT("Genoa sheet enters clockwise on a tangent"),
			FMath::Abs(FVector::DotProduct((Entry - Lead).GetSafeNormal2D(), Radius)) < .05 &&
			FVector::CrossProduct(Radius, Entry - Lead).Z > 0.);
		for (const TCHAR* Stay : { TEXT("Lower"), TEXT("Upper") })
		{
			const bool bUpper = FCString::Strcmp(Stay, TEXT("Upper")) == 0;
			const FVector Pin = Point(Hull, *FString::Printf(TEXT("Chainplate%s_%s"), Stay, Side));
			const FVector End = Point(Hull, *FString::Printf(TEXT("Swage%s_%s"), Stay, Side));
			const FName Tip = bUpper ? FName(*FString::Printf(TEXT("SpreaderTip_%s"), Side)) : FName(TEXT("LowerTang"));
			const FVector Top = Point(Hull, TEXT("MastStep")) + Point(Mast, Tip);
			TestTrue(TEXT("Swage on the shroud centreline"), (Pin + (Top-Pin).GetSafeNormal()*49.608).Equals(End,.03));
		}
	}
	for (int32 Step = -12; Step <= 12; ++Step)
	{
		const FTransform Swing(FRotator(0, Step*C.MainMaxEaseDeg/12., 0), Pivot);
		TestTrue(TEXT("Gooseneck seats on its pin"), Swing.TransformPosition(Point(Boom,TEXT("GooseneckHub"))).Equals(Point(Hull,TEXT("GooseneckPin")),.01));
		TestTrue(TEXT("Vang heel stays on its pin"), Swing.TransformPosition(Point(Boom,TEXT("VangHub"))).Equals(Point(Hull,TEXT("VangPin")),.01));
		for (double Offset : { -Travel, 0., Travel })
		{
			const FVector CarPin = Centre + Point(Car,TEXT("CarSwivel")) + FVector(0,Offset,0);
			const HR69Rig::FTackle Tackle(Swing.TransformPosition(Point(Boom,TEXT("SheetSwivel"))), CarPin);
			FVector A[4], B[4];
			for (int32 K = 0; K < 4; ++K)
			{
				A[K] = Tackle.Upper.TransformPosition(Point(High,HR69Rig::UpperFall(K)));
				B[K] = Tackle.Lower.TransformPosition(Point(Low,HR69Rig::LowerFall(K)));
				TestTrue(TEXT("Separate upper and lower sheaves"), FVector::Dist(A[K],B[K]) > 70.);
				for (int32 J = 0; J < K; ++J)
				{
					// Closest transverse spacing along the straight, loaded sheet.
					const FVector From = A[K]-A[J], Delta = B[K]-B[J]-From;
					const double T = FMath::Clamp(-FVector::DotProduct(From,Delta)/FMath::Max(Delta.SizeSquared(),1.e-8), 0., 1.);
					TestTrue(TEXT("Four 16 mm falls stay clear"), (From + Delta*T).Size() > 1.6);
				}
			}
		}
	}
	return true;
}
#endif
