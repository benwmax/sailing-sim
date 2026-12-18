#include "SailboatPawn.h"
#include "Chart.h"
#include "CourseMarks.h"
#include "SailingAngles.h"
#include "Algo/AnyOf.h"
#include "HR69Walk.h"
#include "CrewOutfit.h"
#include "SailingFrame.h"
#include "WorldKit.h"
#include "BenchRunner.h"
#include "PerfScopes.h"
#include "SailingHUD.h"
#include "UI/SailFrontEnd.h"
#include "Handbook.h"
#include "UI/SailHud.h"
#include "UI/SailUIStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "SailSession.h"
#include "SailSave.h"
#include "GroomComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "PowerVesselActor.h"
#include "EngineUtils.h"
#include "Components/MeshComponent.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "HighResScreenshot.h"
#include "Engine/GameViewportClient.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "WaterSurface.h"
#include "SailingAudio.h"
#include "SoundCaptions.h"
#include "SailingEnvironment.h"
#include "RainBlur.h"
#include "TrafficManager.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "SailingBindings.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "FreeCamera.h"
#include "ChaseCamera.h"
#include "Engine/AssetManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Materials/MaterialParameterCollection.h"
#include "CrewAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/ConfigCacheIni.h"
#include "TrafficRigRate.h"
#include "UI/SailCatalog.h"

using namespace Sailing;

namespace
{
	/**
	 * The Controls screen's bindings to the player's Input.ini, written at once (the PC's settings check, Nov 4: a rebound
	 * key was gone at the next launch, and the tester build kept no Input.ini at all). BaseInput.ini saves only the
	 * sections in its [SectionsToSave], so DefaultInput.ini lists this one; the flush puts it on disk now rather than at
	 * exit, so a crash doesn't lose it.
	 */
	void SaveBindings(USailingInputSettings* Settings)
	{
		if (USailingSettings::IgnoresSavedChoices()) return;
		Settings->SaveConfig();
		if (GConfig) GConfig->Flush(false, Settings->GetClass()->GetConfigName());
	}

	FVector ToCm(const Vec3& V) { return FVector(V.X, V.Y, V.Z) * CmPerMeter; }
	FVector ToCm(double X, double Y, double Z) { return FVector(X, Y, Z) * CmPerMeter; }

	const FName NAME_Tiller(TEXT("Tiller"));
	const FName NAME_MainSheet(TEXT("MainSheet"));
	const FName NAME_JibSheet(TEXT("JibSheet"));
	const FName NAME_Traveler(TEXT("Traveler"));
	const FName NAME_Hike(TEXT("Hike"));
	const FName NAME_Vang(TEXT("Vang"));
	const FName NAME_Cunningham(TEXT("Cunningham"));
	const FName NAME_Outhaul(TEXT("Outhaul"));
	const FName NAME_Backstay(TEXT("Backstay"));
	const FName NAME_Look(TEXT("Look"));
	const FName NAME_Zoom(TEXT("Zoom"));

	bool IsButtonAction(FName Action)
	{
		return Action == TEXT("WingOnWing") || Action == TEXT("ToggleLearning") || Action == TEXT("ToggleDifficulty")
			|| Action == TEXT("ToggleHud") || Action == TEXT("ResetBoat") || Action == TEXT("Menu") || Action == TEXT("GameMenu") || Action == TEXT("ControlsCard") || Action == TEXT("DockLines") || Action == TEXT("MarinaStay") || Action == TEXT("BackJib")
			|| Action == TEXT("MenuUp") || Action == TEXT("MenuDown") || Action == TEXT("MenuLeft") || Action == TEXT("MenuRight")
			|| Action == TEXT("Spinnaker") || Action == TEXT("Reef") || Action == TEXT("Board") || Action == TEXT("Righting") || Action == TEXT("EngineNeutral")
			|| Action == TEXT("Chart") || Action == TEXT("Bearing") || Action == TEXT("Gps") || Action == TEXT("ClearPlot") || Action == TEXT("Wrist")
			|| Action == TEXT("CoachWhy") || Action == TEXT("LastTip") || Action == TEXT("LessonSteps")
			|| Action == TEXT("Logbook") || Action == TEXT("Replay") || Action == TEXT("Photo") || Action == TEXT("PhotoShot")
			|| Action == TEXT("Wipers") || Action == TEXT("WiperSpeed")
			|| Action == TEXT("CockpitView") || Action == TEXT("ChangeView") || Action == TEXT("CrewAction") || Action == TEXT("TravellerDump") || Action == TEXT("Station")
			|| Action == TEXT("PhotoRollReset") || Action == TEXT("PhotoToBoat") || Action == TEXT("PhotoOrbit") || Action == TEXT("PhotoHideUI")
			|| Action == TEXT("PhotoBack") || SailingBindings::IsPhotoPanelAction(Action)
			|| Action == TEXT("WalkUse") || Action == TEXT("WalkToHelm") || Action == TEXT("ShipOrders") || SailingBindings::IsOrdersAction(Action);
	}

	/** Controls the crew handles in the Simple layout. */
	bool IsCrewHandled(FName Action)
	{
		return Action == NAME_Traveler || Action == NAME_Vang || Action == NAME_Cunningham || Action == NAME_Outhaul || Action == NAME_Backstay;
	}

	enum EMenuRow { RowWorld, RowBoat, RowDrill, RowRace, RowGhost, RowTraffic, RowLaunch, RowLakeLevel, RowWeather, RowHour, RowSeed, RowDifficulty, RowControls, RowTrimAssist, RowLearning, RowQuality, RowVolume, RowKeys, RowCount };

	constexpr double kTrimAssistIdleSeconds = 4.0;
}

ASailboatPawn::ASailboatPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	BoatRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BoatRoot"));
	RootComponent = BoatRoot;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UStaticMesh* Cube = CubeFinder.Object;
	UStaticMesh* Cylinder = CylinderFinder.Object;
	ShapeMaterial = BasicMaterial.Object;

	CubeMesh = Cube;
	CylinderMesh = Cylinder;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmissiveFinder(TEXT("/Game/Materials/M_Emissive.M_Emissive"));
	SphereMesh = SphereFinder.Object;
	EmissiveMaterial = EmissiveFinder.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostFinder(TEXT("/Game/Materials/M_Ghost.M_Ghost"));
	GhostMaterial = GhostFinder.Object;

	// The hull, foils, spars and crew are built at runtime from the boat's particulars (RebuildBoatVisuals), so any
	// boat in the fleet can be sailed. What stays fixed: the hull mesh component, the pivots and the sails.
	HullMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HullMesh"));
	HullMesh->SetupAttachment(BoatRoot);
	HullMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BoomPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BoomPivot"));
	BoomPivot->SetupAttachment(BoatRoot);

	MastheadFly = CreateDefaultSubobject<USceneComponent>(TEXT("MastheadFly"));
	MastheadFly->SetupAttachment(BoatRoot);
	MastheadFly->SetRelativeLocation(FVector(100.f, 0.f, 935.f));
	FlyBoxes.Add(AddPart(TEXT("FlyArrow"), Cube, FVector(18.f, 0.f, 0.f), FVector(45.f, 2.5f, 2.5f), FRotator::ZeroRotator, MastheadFly));
	FlyBoxes.Add(AddPart(TEXT("FlyVane"), Cube, FVector(-8.f, 0.f, 0.f), FVector(12.f, 1.f, 10.f), FRotator::ZeroRotator, MastheadFly));

	MainSail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MainSail"));
	MainSail->SetupAttachment(BoatRoot);
	MainSail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	JibSail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("JibSail"));
	JibSail->SetupAttachment(BoatRoot);
	JibSail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpinSail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SpinSail"));
	SpinSail->SetupAttachment(BoatRoot);
	SpinSail->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	for (int32 I = 0; I < 6; ++I)
	{
		JibTelltales.Add(AddPart(*FString::Printf(TEXT("JibTelltale%d"), I), Cube, FVector::ZeroVector, FVector(18.f, 1.2f, 2.f)));
	}
	for (int32 I = 0; I < 3; ++I)
	{
		LeechTelltales.Add(AddPart(*FString::Printf(TEXT("LeechTelltale%d"), I), Cube, FVector::ZeroVector, FVector(22.f, 1.2f, 2.f)));
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(BoatRoot);
	CameraBoom->TargetArmLength = CameraDistance;
	CameraBoom->SocketOffset = FVector(0.f, 0.f, 300.f);
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 6.f;
	CameraBoom->bEnableCameraRotationLag = false;   // the player's rigs turn it on while nobody looks (ChaseRig.bSmoothYaw)
	CameraBoom->CameraRotationLagSpeed = ChaseCamera::YawLagSpeed;
	CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.f));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);

	CaptureCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("CaptureCamera"));
	CaptureCamera->SetupAttachment(BoatRoot);
	CaptureCamera->bAutoActivate = false;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LensFinder(TEXT("/Game/Materials/M_LensDistortion.M_LensDistortion"));
	LensDistortionAsset = LensFinder.Object;

	// Visual V2: the modelled boats (Tools/blender, scripts/make-boat-models.sh) and their material library.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> J22Hull(TEXT("/Game/Boats/J22/SM_J22_Hull.SM_J22_Hull"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> J22Mast(TEXT("/Game/Boats/J22/SM_J22_Mast.SM_J22_Mast"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> J22Boom(TEXT("/Game/Boats/J22/SM_J22_Boom.SM_J22_Boom"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> J22Rudder(TEXT("/Game/Boats/J22/SM_J22_Rudder.SM_J22_Rudder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rope(TEXT("/Game/Boats/Materials/MI_Boat_Rope.MI_Boat_Rope"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wire(TEXT("/Game/Boats/Materials/MI_Boat_Stainless.MI_Boat_Stainless"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Car(TEXT("/Game/Boats/Materials/MI_Boat_BlackPlastic.MI_Boat_BlackPlastic"));
	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> BoatMpc(TEXT("/Game/Boats/MPC_Boat.MPC_Boat"));
	J22HullMesh = J22Hull.Object;
	J22MastMesh = J22Mast.Object;
	J22BoomMesh = J22Boom.Object;
	J22RudderMesh = J22Rudder.Object;
	RopeMaterial = Rope.Object;
	WireMaterial = Wire.Object;
	CarMaterial = Car.Object;
	BoatParameters = BoatMpc.Object;
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Sailor(TEXT("/Game/Crew/SK_Sailor.SK_Sailor"));
	SailorMesh = Sailor.Object;
	for (const TCHAR* Slot : { TEXT("Jacket"), TEXT("PFD"), TEXT("Trousers"), TEXT("Boots"), TEXT("Skin"), TEXT("Cap"), TEXT("Glasses") })
	{
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_Crew%s.MI_Boat_Crew%s"), Slot, Slot));
		if (Mat.Succeeded()) CrewMaterials.Add(Slot, Mat.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SailMain(TEXT("/Game/Materials/MI_Sail_Main.MI_Sail_Main"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SailJib(TEXT("/Game/Materials/MI_Sail_Jib.MI_Sail_Jib"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SailSpin(TEXT("/Game/Materials/MI_Sail_Spinnaker.MI_Sail_Spinnaker"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Telltale(TEXT("/Game/Materials/M_Telltale.M_Telltale"));
	SailMainMaterial = SailMain.Object;
	SailJibMaterial = SailJib.Object;
	SailSpinMaterial = SailSpin.Object;
	TelltaleMaterial = Telltale.Object;
	TelltaleRibbons = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TelltaleRibbons"));
	TelltaleRibbons->SetupAttachment(BoatRoot);
	TelltaleRibbons->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TelltaleRibbons->SetCastShadow(false);
	RigLines = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RigLines"));
	RigLines->SetupAttachment(BoatRoot);
	RigLines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RigLines->SetCastShadow(true);

	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

UStaticMeshComponent* ASailboatPawn::AddPart(FName Name, UStaticMesh* Mesh, const FVector& LocationCm, const FVector& SizeCm, const FRotator& Rotation, USceneComponent* Parent)
{
	UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Part->SetupAttachment(Parent ? Parent : BoatRoot.Get());
	Part->SetStaticMesh(Mesh);
	Part->SetMaterial(0, ShapeMaterial);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetRelativeLocation(LocationCm);
	Part->SetRelativeRotation(Rotation);
	// Engine basic shapes are 100 cm across.
	Part->SetRelativeScale3D(SizeCm / 100.f);
	return Part;
}

UStaticMeshComponent* ASailboatPawn::AddBoatPart(UStaticMesh* Mesh, const FVector& LocationCm, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation, USceneComponent* Parent)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Parent ? Parent : BoatRoot.Get());
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetRelativeLocation(LocationCm);
	Part->SetRelativeRotation(Rotation);
	Part->SetRelativeScale3D(SizeCm / 100.f); // engine basic shapes are 100 cm across
	Part->RegisterComponent();
	if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Part->SetMaterial(0, Mid);
	}
	BoatParts.Add(Part);
	return Part;
}

UStaticMeshComponent* ASailboatPawn::AddRod(const Vec3& A, const Vec3& B, double DiameterM, const FLinearColor& Color)
{
	const FVector From = ToCm(A), To = ToCm(B);
	const FVector Dir = To - From;
	// The engine cylinder stands along Z: rotate Z onto the rod's direction.
	const FRotator Rot = FRotationMatrix::MakeFromZ(Dir.GetSafeNormal()).Rotator();
	return AddBoatPart(CylinderMesh, 0.5f * (From + To), FVector(DiameterM * CmPerMeter, DiameterM * CmPerMeter, Dir.Size()), Color, Rot);
}

void ASailboatPawn::SetBoat(int32 Type)
{
	if (WalkArea != EWalkArea::None) SetCockpitView(false);
	CameraShoreLiftCm = 0.f;   // #498: a new boat (another arm, another socket) eases onto its own shore floor
	const double StartSeconds = FPlatformTime::Seconds();
	const EBoatType BoatType = EBoatType(FMath::Clamp(Type, 0, int32(EBoatType::Count) - 1));
	const double Time = Boat.GetState().Time;
	TillerExtensionHingeCm.Reset();   // the extension as drawn is the next boat's
	TillerExtensionTipCm.Reset();
	FBoatConfig Config = FBoatConfig::Make(BoatType);
	float CrewKg = 0.f;
	if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingCrewKg="), CrewKg) && CrewKg > 0.f)
	{
		Config.CrewMass = CrewKg; // reference captures: the crew weight aboard the boat in the clip
	}
	// docs/speed-damping/: -SailingNoSpeedDamping sails every boat without the speed term in her heave and pitch damping
	// (before and after compares of her motion in waves).
	static SailingArgs::FCachedFlag NoSpeedDampingArg(TEXT("SailingNoSpeedDamping"));
	if (NoSpeedDampingArg.Get()) Config.HeaveDampingSpeedCoef = 0.0;
	Boat = FBoatModel(Config);
	Boat.GetMutableState().Time = Time; // the weather clock runs on
	if (const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr)
	{
		if (GM->GetLake().IsLoaded())
		{
			if (GM->GetLake().bStreamed) Boat.SetPassageAnchor(GM->GetLake().Anchor);
			Boat.SetTerrain(&GM->GetLake().Terrain);
			Boat.SetObstacles(&GM->GetLake().Obstacles);
		}
	}
	ApplyDifficulty();
	RebuildBoatVisuals();
	// Frame the boat: the chase rig for her size (docs/camera-views/: Chase at boom height, Overview the old high view,
	// Classic the old rig exactly for measured runs). A new arm and socket move the pitch limit with them (feedback #5).
	const FBoatConfig& C = Boat.GetConfig();
	ApplyChaseRig(true, false);
	ResetBoat();
	// The Phase 4 gate asks that every boat loads fast: building one is physics setup plus a few dozen meshes.
	UE_LOG(LogSailing, Log, TEXT("Boat ready: %hs in %.1f ms"), C.Name, (FPlatformTime::Seconds() - StartSeconds) * 1000.0);
}

void ASailboatPawn::BuildHullMesh()
{
	const FBoatConfig& C = Boat.GetConfig();
	const double Depth = Boat.HullDepth();
	TArray<FVector> ShellV, DeckV;
	TArray<int32> ShellT, DeckT;
	const int32 NX = 36, NY = 14;
	for (const FHullShape& H : C.Hulls)
	{
		const int32 Base = ShellV.Num(), DeckBase = DeckV.Num();
		for (int32 I = 0; I <= NX; ++I)
		{
			const double X = H.SternX + (H.BowX - H.SternX) * I / NX;
			const double B = H.DeckHalfBeam(X);
			const double Sheer = H.SheerHeight(X);
			for (int32 J = 0; J <= NY; ++J)
			{
				const double Y = -B + 2.0 * B * J / NY;
				ShellV.Add(ToCm(X, H.CenterY + Y, FMath::Min(H.BottomZ(X, Y, Depth), Sheer)));
				DeckV.Add(ToCm(X, H.CenterY + Y, Sheer));
			}
		}
		for (int32 I = 0; I < NX; ++I)
		{
			for (int32 J = 0; J < NY; ++J)
			{
				const int32 A = I * (NY + 1) + J, Bq = A + 1, Cq = A + NY + 1, D = Cq + 1;
				ShellT.Append({ Base + A, Base + Cq, Base + Bq, Base + Bq, Base + Cq, Base + D });   // facing down and out
				DeckT.Append({ DeckBase + A, DeckBase + Bq, DeckBase + Cq, DeckBase + Bq, DeckBase + D, DeckBase + Cq }); // facing up
			}
		}
		// Transom: close the stern between the shell and the deck.
		const int32 TBase = ShellV.Num();
		for (int32 J = 0; J <= NY; ++J)
		{
			const FVector Bottom = ShellV[Base + J]; // copy first: Add may reallocate the array it reads from
			ShellV.Add(Bottom);
			ShellV.Add(DeckV[DeckBase + J]);
		}
		for (int32 J = 0; J < NY; ++J)
		{
			const int32 A = TBase + 2 * J;
			ShellT.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
		}
	}
	auto Normals = [](const TArray<FVector>& V, const TArray<int32>& T)
	{
		TArray<FVector> N;
		N.SetNumZeroed(V.Num());
		for (int32 I = 0; I + 2 < T.Num(); I += 3)
		{
			const FVector F = FVector::CrossProduct(V[T[I + 1]] - V[T[I]], V[T[I + 2]] - V[T[I]]) * -1.0;
			N[T[I]] += F; N[T[I + 1]] += F; N[T[I + 2]] += F;
		}
		for (FVector& X : N) X = X.GetSafeNormal();
		return N;
	};
	HullMesh->ClearAllMeshSections();
	HullMesh->CreateMeshSection_LinearColor(0, ShellV, ShellT, Normals(ShellV, ShellT), {}, {}, {}, false);
	HullMesh->CreateMeshSection_LinearColor(1, DeckV, DeckT, Normals(DeckV, DeckT), {}, {}, {}, false);
	FLinearColor HullColor(0.94f, 0.94f, 0.92f);
	switch (bTrafficBoat ? EBoatType::Count : C.Type)
	{
	case EBoatType::J22: HullColor = FLinearColor(0.75f, 0.06f, 0.06f); break;      // the lesson boat stays red
	case EBoatType::Sunfish: HullColor = FLinearColor(0.95f, 0.72f, 0.10f); break;
	case EBoatType::Catalina30: HullColor = FLinearColor(0.08f, 0.13f, 0.30f); break;
	case EBoatType::Hobie16: HullColor = FLinearColor(0.10f, 0.45f, 0.75f); break;
	case EBoatType::Bluebonnet: HullColor = FLinearColor(0.03f, 0.07f, 0.24f); break; // her deep blue topsides (finish_bluebonnet.json)
	default: if (bTrafficBoat) HullColor = TrafficHullColor; break;
	}
	for (int32 Section = 0; Section < 2; ++Section)
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Section == 0 ? HullColor : FLinearColor(0.86f, 0.86f, 0.83f));
			HullMesh->SetMaterial(Section, Mid);
		}
	}
}

void ASailboatPawn::RebuildBoatVisuals()
{
	for (USceneComponent* Part : BoatParts) if (Part) Part->DestroyComponent();
	BoatParts.Reset();
	J22HullMaterial = nullptr;
	// The berthed dress was one of those parts: a boat without one (drawn from her config, or a ship) must not keep the last
	// one's pointer, and what the tick last showed for it starts again (the sails are shown again below).
	StowedDress = nullptr;
	bStowedShown = false;
	HelmInstruments = nullptr;
	HelmWheels.Reset();
	WiperParts.Reset();
	Wipers = {};
	Windscreen = nullptr;
	WipeHistory = nullptr;
	WiperDemoTime = -1.;
	ClosedTransom = nullptr;
	PlatformParts.Reset();
	PlatformPhase = 0.;
	RudderPivots.Reset();
	RudderAxes.Reset();
	Crew.Reset();
	CrewClothMids.Reset();
	ModelHull = ModelMast = ModelBoom = ModelRudder = TravelerCar = nullptr;
	ModelTillerExt = nullptr;
	ModelWheel = nullptr;
	WheelPivot = nullptr;
	KeelPivot = nullptr;
	ElevatorPivot = FlapPivot = WandPivot = nullptr;
	BladePivots.Reset();
	ModelTillerBar = nullptr;
	TillerArmCm = TillerBarRestCm = FVector::ZeroVector;
	bModelCar = false;
	KeelTurnShown = 0.0;
	WheelAxis = FVector::ForwardVector;
	WheelRimRadiusCm = 0.f;
	bTravelerHook = false;
	UpperSheetBlock = LowerSheetBlock = nullptr;
	MastMaterials.Reset();
	RigLines->ClearAllMeshSections();
	bRigLinesBuilt = false;
	RigLineKeys[0].Reset();
	RigLineKeys[1].Reset();
	RigLineKeys[2].Reset();
	// The model's rig, which the model path rebuilds each frame: a boat drawn from her config (Bluebonnet before her import)
	// had kept the last model boat's wires, so her sails kept off the maxi's shrouds and the rig tests read them as hers.
	SailObstacles.Reset();
	JibSailObstacles.Reset();
	bJibInsideShrouds = false;
	RigLineSamples.Reset();
	// Graphics G3: the livery (BoatLivery.h). The player's (and its ghost's) is the class's most common scheme as a club
	// boat; each AI boat draws its own. -SailingLiverySeed=<n> picks one (stills).
	{
		uint32 Seed = bTrafficBoat && !bGhost ? GetUniqueID() * 7919u + 1u : 0u;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingLiverySeed="), Seed);
		Livery = SampleBoatLivery(int32(Boat.GetConfig().Type), Seed);
		if (Boat.GetConfig().Type == EBoatType::HR69)
		{
			Livery.bTeak = true;
			Livery.bSparPainted = true;
			Livery.Spar = FLinearColor(.80f, .80f, .78f);
			Livery.Teak = FLinearColor(.44f, .29f, .165f);
			Livery.Boot = Livery.Cove = FLinearColor(.009f, .037f, .128f);
		}
		CrewSeed = Seed;
	}
	// Boat skins (docs/skins): the skin this boat wears, over her class's livery: the Customize screen's preview, else
	// (her own boat, not traffic or the ghost) -SailingSkin or the save's choice. No skin: nothing changes.
	{
		const int32 SkinType = int32(Boat.GetConfig().Type);
		if (bSkinPreview) { Skin = PreviewSkin; bHasSkin = true; }
		else bHasSkin = !bTrafficBoat && !bGhost && BoatSkinStore::Active(SkinType, Skin);
		if (bHasSkin) Skin.ApplyTo(Livery, SkinType);
		// A reused pawn may still hold the previous boat's skin.
		static const FBoatSkin DefaultSkin;
		(bHasSkin ? Skin : DefaultSkin).RopeColumns(SkinRopeColumns);
	}
	const FBoatModelMeshes Model = ModelMeshesFor(Boat.GetConfig().Type);
	bModelTravelerBridge = Model.bTravelerBridge;
	// A ship's outside model from her export (docs/frigate-import/, ShipOutsideVisuals.cpp): loaded under BoatRoot by
	// BindShipOutside below; no stand-in hull, foils, spars or deck structure under it.
	bShipOutsideModel = !Model.Hull && HasShipOutsideModel();
	if (Model.Hull)
	{
		HullMesh->ClearAllMeshSections();
		BuildModelVisuals(Model);
	}
	else if (bShipOutsideModel)
	{
		HullMesh->ClearAllMeshSections();
	}
	else
	{
		BuildHullMesh();
	}
	if (Model.Hull || bShipOutsideModel)
	{
		const FSoftObjectPath Fittings = DeckFittingsPath(Boat.GetConfig().Type);
		if (Fittings.IsValid())
		{
			if (UStaticMesh* Mesh = Cast<UStaticMesh>(Fittings.TryLoad()))
				AddModelPart(Mesh, BoatRoot, FVector::ZeroVector);
		}
	}

	const FBoatConfig& C = Boat.GetConfig();
	const FHullShape& Main = C.Hulls[0];
	const FLinearColor Dark(0.05f, 0.05f, 0.06f), Spar(0.55f, 0.56f, 0.58f), Wood(0.45f, 0.28f, 0.12f), Grey(0.25f, 0.25f, 0.27f), White(0.92f, 0.92f, 0.9f);
	const double DeckZ = C.bMultihull ? Main.SheerZ : Main.SheerHeight(C.MastX);

	// Keels, boards and rudders (a slender cat hull's own lift has no part to show).
	for (const FFoilDef& F : C.Foils)
	{
		if (ModelHull || bShipOutsideModel) break; // the model has its own keel, rudder and tiller
		if (F.Role == EFoilRole::HullLateral) continue;
		const double Span = F.Span(), Chord = F.Params.Chord, Thick = 0.06 * Chord + 0.015;
		if (F.Role != EFoilRole::Rudder)
		{
			AddBoatPart(CubeMesh, ToCm(F.Params.Center), FVector(Chord, Thick, Span) * CmPerMeter, Dark);
			continue;
		}
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(BoatRoot);
		Pivot->SetRelativeLocation(ToCm(F.Params.Center.X + 0.25 * Chord, F.Params.Center.Y, 0.0));
		Pivot->RegisterComponent();
		BoatParts.Add(Pivot);
		RudderPivots.Add(Pivot);
		RudderAxes.Add(FVector::UpVector);
		AddBoatPart(CubeMesh, ToCm(-0.25 * Chord, 0.0, F.Params.Center.Z), FVector(Chord, Thick, Span) * CmPerMeter, Dark, FRotator::ZeroRotator, Pivot);
		if (C.TillerLength > 0.6) // tiller boats; wheel steering shows no tiller
		{
			const double Hz = (C.bMultihull ? Main.SheerZ : Main.SheerHeight(F.Params.Center.X)) + 0.1;
			AddBoatPart(CubeMesh, ToCm(0.5 * C.TillerLength, 0.0, Hz), FVector(C.TillerLength, 0.04, 0.04) * CmPerMeter, Wood, FRotator::ZeroRotator, Pivot);
		}
	}

	// Mast, boom, forestay.
	if (!ModelHull && !bShipOutsideModel)
	{
	AddBoatPart(CylinderMesh, ToCm(C.MastX, 0.0, 0.5 * (DeckZ + C.MastheadZ)), FVector(C.MastDiameter, C.MastDiameter, C.MastheadZ - DeckZ) * CmPerMeter, Spar);
	BoomPivot->SetRelativeLocation(ToCm(C.MainLuffX, 0.0, C.BoomZ));
	AddBoatPart(CylinderMesh, ToCm(-0.5 * C.MainFootChord, 0.0, 0.0), FVector(0.7 * C.MastDiameter, 0.7 * C.MastDiameter, C.MainFootChord) * CmPerMeter, Spar, FRotator(90.f, 0.f, 0.f), BoomPivot);
	if (C.HasJib())
	{
		const FSailStripGeometry& Foot = C.Jib.Strips[0];
		const FSailStripGeometry& Head = C.Jib.Strips[C.Jib.NumStrips - 1];
		const double Slope = (Head.LuffX - Foot.LuffX) / FMath::Max(0.5 * (Head.ZBottom + Head.ZTop) - 0.5 * (Foot.ZBottom + Foot.ZTop), 0.1);
		const Vec3 Tack(Foot.LuffX - Slope * 0.5 * (Foot.ZTop - Foot.ZBottom), 0.0, Foot.ZBottom - 0.1);
		const Vec3 Hounds(Head.LuffX + Slope * 0.5 * (Head.ZTop - Head.ZBottom), 0.0, Head.ZTop + 0.1);
		AddRod(Tack, Hounds, 0.012, Spar);
	}
	}
	else
	{
		BoomPivot->SetRelativeLocation(ToCm(C.MainLuffX, 0.0, C.BoomZ));
	}
	MastheadFly->SetRelativeLocation(ToCm(C.MastX, 0.0, C.MastheadZ + 0.08));
	// pc/sunfish-fidelity: a Sunfish carries no masthead fly (class photos); her halyard cap is the model's. pc/ilca-fidelity:
	// nor does an ILCA, whose sail's sleeve goes over the masthead.
	MastheadFly->SetVisibility(C.Type != EBoatType::Sunfish && C.Type != EBoatType::ILCA7, true);
	BuildKitFittings();

	// Deck structure: a cabin on the keelboats; beams and trampolines on the cats; akas and nets on the trimaran.
	const double Loa = C.LengthOverall;
	switch (ModelHull || bShipOutsideModel ? EBoatType::Count : C.Type)
	{
	case EBoatType::J22: case EBoatType::Catalina22: case EBoatType::Catalina30:
	{
		const double Len = 0.33 * Loa, Width = 0.62 * C.Beam, Height = C.Type == EBoatType::J22 ? 0.25 : (C.Type == EBoatType::Catalina22 ? 0.4 : 0.55);
		const double X = C.MastX - 0.35 * Len;
		AddBoatPart(CubeMesh, ToCm(X, 0.0, Main.SheerHeight(X) + 0.5 * Height), FVector(Len, Width, Height) * CmPerMeter, White);
		// Cockpit sole, a step down aft.
		const double CX = Main.SternX + 0.17 * Loa;
		AddBoatPart(CubeMesh, ToCm(CX, 0.0, Main.SheerHeight(CX) + 0.01), FVector(0.25 * Loa, 0.55 * C.Beam, 0.02) * CmPerMeter, Grey);
		break;
	}
	case EBoatType::Hobie16:
	{
		const double Y = C.Hulls[1].CenterY - C.Hulls[0].CenterY, MidY = 0.5 * (C.Hulls[1].CenterY + C.Hulls[0].CenterY);
		for (double X : { C.MastX, -1.9 })
		{
			AddRod(Vec3(X, C.Hulls[0].CenterY, Main.SheerZ + 0.02), Vec3(X, C.Hulls[1].CenterY, Main.SheerZ + 0.02), 0.08, Spar);
		}
		AddBoatPart(CubeMesh, ToCm(0.5 * (C.MastX - 1.9), MidY, Main.SheerZ), FVector(C.MastX + 1.9, Y - 0.3, 0.01) * CmPerMeter, Grey);
		break;
	}
	case EBoatType::Lagoon42:
	{
		const double Inner = C.Hulls[1].CenterY - 0.6;
		AddBoatPart(CubeMesh, ToCm(-1.0, 0.0, 1.30), FVector(9.0, 2.0 * Inner, 0.5) * CmPerMeter, White);           // bridgedeck
		AddBoatPart(CubeMesh, ToCm(-0.6, 0.0, 2.45), FVector(6.2, 2.0 * C.Hulls[1].CenterY + 1.2, 1.8) * CmPerMeter, White); // saloon house
		AddBoatPart(CubeMesh, ToCm(1.5, 0.0, 2.80), FVector(0.1, 2.0 * C.Hulls[1].CenterY, 1.0) * CmPerMeter, Grey);     // windows
		AddBoatPart(CubeMesh, ToCm(-4.0, 0.0, 3.40), FVector(3.2, 4.0, 0.08) * CmPerMeter, Grey);                        // flybridge bimini
		AddBoatPart(CubeMesh, ToCm(4.3, 0.0, 1.20), FVector(4.0, 2.0 * Inner, 0.02) * CmPerMeter, Grey);                // forward trampoline
		break;
	}
	case EBoatType::Corsair880:
	{
		for (int32 H = 1; H <= 2; ++H)
		{
			const double Y = C.Hulls[H].CenterY;
			for (double X : { 1.2, -1.7 })
			{
				AddRod(Vec3(X, 0.6 * FMath::Sign(Y), Main.SheerZ - 0.1), Vec3(X, Y, C.Hulls[H].SheerZ), 0.14, White);
			}
			AddBoatPart(CubeMesh, ToCm(-0.25, 0.5 * (0.7 * FMath::Sign(Y) + Y), Main.SheerZ - 0.1), FVector(2.6, FMath::Abs(Y) - 0.9, 0.01) * CmPerMeter, Grey);
		}
		const double CX = Main.SternX + 1.3;
		AddBoatPart(CubeMesh, ToCm(C.MastX - 1.2, 0.0, Main.SheerZ + 0.2), FVector(2.4, 1.3, 0.4) * CmPerMeter, White);
		AddBoatPart(CubeMesh, ToCm(CX, 0.0, Main.SheerZ + 0.01), FVector(2.0, 1.0, 0.02) * CmPerMeter, Grey);
		break;
	}
	default:
		break;
	}

	// Outboards hang on the transom (inboards and saildrives are out of sight); a model that carries its own draws none
	// (round 12: the grey box read as a placeholder).
	for (const FEngineDef& E : C.Engines)
	{
		if (E.Position.X < Main.SternX + 0.2 && !(ModelHull && Model.bOwnOutboard))
		{
			AddBoatPart(CubeMesh, ToCm(E.Position.X - 0.1, E.Position.Y, E.Position.Z + 0.55), FVector(0.3, 0.25, 1.1) * CmPerMeter, Grey);
		}
	}

	// Crew (Visual V3): posed sailors (CrewPose.h), in the boat's crew colours (CrewOutfit.h).
	CrewFigures.Reset();
	CrewConfig.Reset(); // a copy of this config for the crew's animation (NewCrewBody)
	CrewGrooms.Reset();
	CrewLodParts.Reset();
	// Visual V7: MetaHumans on the player's boat on Medium and High when they are built (scripts/make-metahumans.sh);
	// the helm is the last figure, the trimmer the one before, the rest work the bow. -SailingBlenderCrew opts out.
	const bool bMeta = !bTrafficBoat && USailingSettings::Get()->Quality != ESailingQuality::Low
		&& !FParse::Param(SailingArgs::Dev(), TEXT("SailingBlenderCrew")) && LoadMetaCrew();
	// docs/crew-cost/: a big crew (the maxi's, Bluebonnet's twelve) has MetaHumans only aft (CrewFigureIsMetaHuman), SK_Sailor
	// forward of them; -SailingMetaCrew=<n> sets how many for measuring. A MetaHuman that fails to build stands in as SK_Sailor.
	int32 MetaCount = bMeta ? kMaxMetaHumanCrew : 0;
	if (bMeta) FParse::Value(SailingArgs::Dev(), TEXT("SailingMetaCrew="), MetaCount);
	// A square-rigged ship's company (the frigate's 450) is not a small boat's crew placed along her cockpit: her deck watch
	// (ShipWatchCount, CrewPlacement's stations: docs/ship-rig/) stands at its stations, SK_Sailor stand-ins all (a MetaHuman
	// is 1.5 ms of CPU each: docs/crew-cost/).
	const int32 NumFigures = CrewFigureCount(C);
	if (C.HasSquareRig()) MetaCount = 0;
	for (int32 I = 0; I < NumFigures; ++I)
	{
		if (CrewFigureIsMetaHuman(C.CrewCount, I, MetaCount))
		{
			const int32 CrewRole = CrewMetaHumanRole(C.CrewCount, I);
			if (USkeletalMeshComponent* Figure = AddMetaHumanFigure(CrewRole, I))
			{
				Crew.Add(Figure);
				CrewFigures.AddDefaulted_GetRef().Rig = CrewRole;
				continue;
			}
		}
		if (!SailorMesh) continue;
		USkeletalMeshComponent* Figure = NewCrewBody(SailorMesh, -1);
		for (const TPair<FName, TObjectPtr<UMaterialInterface>>& M : CrewMaterials) Figure->SetMaterialByName(M.Key, M.Value);
		// pc/crew-colours: the top in the crew's light polo colour and the life jacket bright (CrewOutfit.h), as the MetaHumans.
		const FCrewOutfit Outfit = SampleCrewOutfit(CrewSeed, I);
		const int32 JacketSlot = Figure->GetMaterialIndex(TEXT("Jacket"));
		if (JacketSlot >= 0)
		{
			if (UMaterialInstanceDynamic* Mid = Figure->CreateDynamicMaterialInstance(JacketSlot)) Mid->SetVectorParameterValue(TEXT("Color"), Outfit.Polo);
		}
		const int32 PfdSlot = Figure->GetMaterialIndex(TEXT("PFD"));
		if (PfdSlot >= 0)
		{
			if (UMaterialInstanceDynamic* Mid = Figure->CreateDynamicMaterialInstance(PfdSlot)) Mid->SetVectorParameterValue(TEXT("Color"), Outfit.Vest);
		}
		BoatParts.Add(Figure);
		Crew.Add(Figure);
		CrewFigures.AddDefaulted();
	}
	// Crew C5: falls (Physics Control on the MetaHumans; Ultra, or -SailingCrewFalls=1).
	SetupCrewFalls();

	// Sails as cloth (Visual V3); the telltales are ribbons drawn from it (the old cube telltales stay hidden).
	MainCloth.Init(C.Main, ESailKind::Main);
	MainCloth.SetFootOnBoom(Sailing::MainFootOnBoom(C.Type));   // docs/main-foot/ (kept across a reef's Init)
	JibCloth.Init(C.Jib, ESailKind::Jib);
	SpinCloth.Init(C.Spinnaker, ESailKind::Spinnaker);
	SpinRig = FSpinnakerRig();   // feedback #25: a new boat's rig starts from her own side and wind
	ClothMainHeadZ = C.Main.NumStrips > 0 ? C.Main.Strips[C.Main.NumStrips - 1].ZTop : -1.0;
	TelltaleRibbons->ClearAllMeshSections();
	bTelltalesBuilt = false;
	for (UStaticMeshComponent* T : JibTelltales) T->SetVisibility(false);
	for (UStaticMeshComponent* T : LeechTelltales) T->SetVisibility(false);
	// Per-class sail layouts (Visual V7): the Sunfish's striped sail, the Hobie's coloured panels and full battens,
	// tri-radial cruising and racing multihull mains with full battens, the ILCA's three short battens; the maxi's black
	// membrane main with six full battens (Layout 4: fibre paths from the corners, a few wide panels).
	// Sails look (docs/sails-look): each class's cloth width (the crosscut panels, the Sunfish's and Hobie's colour bands)
	// and whether its jib carries a clear window (the club keelboats').
	struct FSailLayout { float Layout, Battens, Full, PanelWidth = 0.9f, JibWindow = 0.f, JibBattens = 0.f, Cut = 0.f; };
	auto LayoutFor = [](EBoatType T) -> FSailLayout
	{
		switch (T)
		{
		case EBoatType::Sunfish: return { 1.f, 0.f, 0.f, 0.42f };
		case EBoatType::ILCA7: return { 0.f, 3.f, 0.f, 0.72f };
		case EBoatType::Hobie16: return { 2.f, 8.f, 1.f, 0.85f, 0.f, 4.f };
		case EBoatType::Corsair880: return { 3.f, 5.f, 1.f, 0.9f };
		case EBoatType::Lagoon42: return { 3.f, 6.f, 1.f, 1.0f, 0.f, 0.f, 3.f };
		case EBoatType::Catalina22: return { 0.f, 3.f, 0.f, 0.9f, 1.f, 0.f, 1.f };
		case EBoatType::Catalina30: return { 0.f, 4.f, 0.f, 1.0f, 1.f };
		// Furling membrane. The main pockets run up the mast, the jib's along the stay.
		case EBoatType::HR69: return { 6.f, 6.f, 1.f, 1.86f, 0.f, 4.f };
		case EBoatType::Maxi: return { 4.f, 6.f, 1.f, 3.4f };
		case EBoatType::Bluebonnet: return { 0.f, 4.f, 0.f, 16.75f * .0254f, 0.f, 0.f, 2.f }; // 18 inch cotton, 1.25 inch lap
		case EBoatType::Moth: return { 0.f, 7.f, 1.f, .72f };
		default: return { 0.f, 4.f, 0.f, 0.9f, 1.f };    // the J/22
		}
	};
	// The leech's forward travel per metre of height (the crosscut seams meet it at right angles), from the sail's strips.
	auto LeechLean = [](const Sailing::FSailGeometry& G) -> float
	{
		if (G.NumStrips < 2) return 0.25f;
		const Sailing::FSailStripGeometry& A = G.Strips[0];
		const Sailing::FSailStripGeometry& B = G.Strips[G.NumStrips - 1];
		const double Dz = 0.5 * (B.ZBottom + B.ZTop) - 0.5 * (A.ZBottom + A.ZTop);
		const double Dx = (B.LuffX - B.Chord) - (A.LuffX - A.Chord);
		return Dz > 0.1 ? float(FMath::Clamp(Dx / Dz, 0.0, 1.2)) : 0.25f;
	};
	const FSailLayout Lay = LayoutFor(C.Type);
	// Boat fidelity 4: M_SailCloth's sailmaker's detail (seams held on screen, stitching, tabling, corner patches, pocket
	// ends) on High and Ultra; Medium and Low keep the plain path. -SailingNoSailDetail compares.
	static SailingArgs::FCachedFlag NoSailDetailArg(TEXT("SailingNoSailDetail"));
	const float SailDetail = USailingSettings::Get()->Quality >= ESailingQuality::High && !NoSailDetailArg.Get() ? 1.f : 0.f;
	// Live sail material data: role (1 main, 2 jib, 3 spinnaker), hank
	// count shared with the geometry, and the Moth's film construction.
	// Reset these on every refit, including switches to a different class.
	const bool bSuitDetail = !bTrafficBoat && !bGhost && SailDetail > 0.f
		&& FilmViewMode() != EFilmViewMode::LightingOnly;
	int32 HankCount = 0;
	if (bSuitDetail && ModelHull && ModelMast && ModelHull->DoesSocketExist(TEXT("ForestayTack")) && ModelMast->DoesSocketExist(TEXT("Hounds")))
	{
		// The Catalina 22's high-cut genoa uses ~60 cm spacing. A larger
		// pitch suits the Catalina 30's longer genoa. Furling foils stay clear.
		if (C.Type == EBoatType::J22) HankCount = 8;
		if (C.Type == EBoatType::Catalina22) HankCount = 11;
		if (C.Type == EBoatType::Catalina30) HankCount = 15;
	}
	MainSail->SetCustomPrimitiveDataFloat(0, bSuitDetail ? 1.f : 0.f);
	MainSail->SetCustomPrimitiveDataFloat(2, bSuitDetail && C.Type == EBoatType::Moth ? 1.f : 0.f);
	JibSail->SetCustomPrimitiveDataFloat(0, bSuitDetail ? 2.f : 0.f);
	JibSail->SetCustomPrimitiveDataFloat(1, float(HankCount));
	SpinSail->SetCustomPrimitiveDataFloat(0, bSuitDetail ? 3.f : 0.f);
	RigLines->SetCustomPrimitiveDataFloat(0, bSuitDetail ? 1.f : 0.f);
	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(MainSail->GetMaterial(0)))
	{
		Mid->SetScalarParameterValue(TEXT("Detail"), SailDetail);
		// The J/22's class insignia and number; the other classes' numbers only (where the class carries one). The number
		// is composed from a digit strip in the marks atlas (Graphics G3: each boat its own, from the livery).
		FString Digits;
		for (TCHAR Ch : Livery.SailNumber) if (FChar::IsDigit(Ch)) Digits.AppendChar(Ch);
		Digits = Digits.Right(6);
		// #405 gap 4: the Sunfish carries the emblem too (the class's sails put it in the upper sail, the number centred
		// under it: Inputs/g3/boat-catalogue.json), the made-up one from make_sail_marks.py.
		const bool bEmblem = C.Type == EBoatType::J22 || C.Type == EBoatType::Sunfish;
		// Boat skins: a skin can take the class mark off (the number stays).
		const bool bMark = bEmblem && !(bHasSkin && Skin.Sails.bClassMark.IsSet() && !Skin.Sails.bClassMark.GetValue());
		// Film mode's lighting-only pass: no insignia or number (lighting only greys the cloth's colour, but the marks come
		// through in its transmission: PC rehearsal on main 6630fe1e).
		const bool bMarksShown = FilmViewMode() != EFilmViewMode::LightingOnly;
		Mid->SetScalarParameterValue(TEXT("Marks"), !bMarksShown ? 0.f : bMark ? 1.f : (Digits.IsEmpty() ? 0.f : 2.f));
		Mid->SetScalarParameterValue(TEXT("SailDigits"), float(Digits.Len()));
		Mid->SetScalarParameterValue(TEXT("SailNum"), Digits.IsEmpty() ? 0.f : float(FCString::Atoi(*Digits)));
		Mid->SetScalarParameterValue(TEXT("Battens"), Lay.Battens > 0.f ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("BattenCount"), Lay.Battens);
		Mid->SetScalarParameterValue(TEXT("FullBattens"), Lay.Full);
		Mid->SetScalarParameterValue(TEXT("Layout"), Lay.Layout);
		Mid->SetScalarParameterValue(TEXT("Height"), C.Main.NumStrips > 0 ? float(C.Main.Strips[C.Main.NumStrips - 1].ZTop - C.Main.Strips[0].ZBottom) : 1.f);
		Mid->SetScalarParameterValue(TEXT("Fade"), Livery.SailFade);   // fleet hero: the coloured cloth's sun fade
		Mid->SetScalarParameterValue(TEXT("LeechLean"), LeechLean(C.Main));
		Mid->SetScalarParameterValue(TEXT("PanelWidth"), Lay.PanelWidth);
		Mid->SetScalarParameterValue(TEXT("Pennant"), C.Type == EBoatType::HR69 ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("Window"), 0.f);
	}
	// The J carries cotton, the foiler film over scrim. Share the two texture
	// slots and reset the selector every time the showroom changes rigs.
	const bool bCotton = C.Type == EBoatType::Bluebonnet;
	const bool bFilm = C.Type == EBoatType::Moth;
	auto ClothMap = [bCotton, bFilm](const TCHAR* Suffix) -> UTexture*
	{
		if (!bCotton && !bFilm) return nullptr;
		const FString Name = FString(bCotton ? TEXT("T_JClass_Cotton_") : TEXT("T_Moth_Scrim_")) + Suffix;
		const FString Path = TEXT("/Game/Boats/Detail/") + Name + TEXT(".") + Name;
		return LoadObject<UTexture>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	UTexture* ClothN = ClothMap(TEXT("N"));
	UTexture* ClothM = ClothMap(TEXT("M"));
	const bool bClothMaps = ClothN && ClothM;
	// The hero's clean, club and neglected sails follow the same wear selection as
	// her moulding. Reapply defaults when the showroom reuses these two materials.
	float SailAge = -1.f, SailCare = 0.5f;
	if (J22HullMaterial && !bTrafficBoat)
	{
		SailAge = J22HullMaterial->K2_GetScalarParameterValue(TEXT("Age"));
		SailCare = J22HullMaterial->K2_GetScalarParameterValue(TEXT("Care"));
		if (SailAge < 0.f) SailAge = 6.f;
	}
	for (UProceduralMeshComponent* Sail : { MainSail.Get(), JibSail.Get() })
	{
		if (UMaterialInstanceDynamic* Mid = Sail ? Cast<UMaterialInstanceDynamic>(Sail->GetMaterial(0)) : nullptr)
		{
			Mid->SetScalarParameterValue(TEXT("Cut"), Lay.Cut);
			Mid->SetScalarParameterValue(TEXT("Cloth"), bClothMaps ? (bFilm ? 2.f : 1.f) : 0.f);
			Mid->SetScalarParameterValue(TEXT("Age"), SailAge);
			Mid->SetScalarParameterValue(TEXT("Care"), SailCare);
			// Denser mainsail cloth transmits less light than the jib. Keep the
			// Sunfish's dyed panels and the other classes' original transmission.
			float Transmission = C.Type == EBoatType::Sunfish && Sail == MainSail.Get() ? 0.20f : 0.34f;
			if (SailAge >= 0.f) Transmission = Sail == MainSail.Get() ? 0.28f : 0.37f;
			Mid->SetScalarParameterValue(TEXT("Translucency"), Transmission);
			Mid->SetScalarParameterValue(TEXT("Roughness"), bCotton ? 0.72f : 0.5f);   // (MI_Sail_Main's and MI_Sail_Jib's 0.5 for the rest)
			if (bClothMaps)
			{
				Mid->SetTextureParameterValue(TEXT("ClothN"), ClothN);
				Mid->SetTextureParameterValue(TEXT("ClothM"), ClothM);
			}
		}
	}
	// Graphics G8 (round 8, the race start: "drab colors"): a club race fleet isn't all white Dacron. Keelboats sailing as
	// traffic with a race wear profile, and a third of the rest, carry laminate sails: smoky grey, grey Mylar or tan aramid
	// (light enough that the dark sail numbers still read). The player's boat keeps the club's Dacron.
	FLinearColor SailColor = Lay.Layout == 4.f ? FLinearColor(0.035f, 0.036f, 0.04f) : FLinearColor(0.70f, 0.68f, 0.63f);
	// (Not Bluebonnet: a 1937 J's sails are cotton, whatever her profile.)
	if (bTrafficBoat && !bGhost && Lay.Layout == 0.f && C.Type != EBoatType::ILCA7 && !bCotton)
	{
		const uint32 H = (GetUniqueID() * 2654435761u) >> 8;
		if (Livery.Profile == 1 || (H % 100u) < 33u)
		{
			static const FLinearColor Laminates[] = { FLinearColor(0.30f, 0.30f, 0.31f), FLinearColor(0.42f, 0.42f, 0.41f), FLinearColor(0.40f, 0.29f, 0.13f) };
			SailColor = Laminates[(H / 100u) % UE_ARRAY_COUNT(Laminates)];
		}
	}
	// J-Class 15: her cotton's cream (sails_bluebonnet.json colour, sRGB 232 222 196, at the 0.77 the white Dacron is drawn at).
	if (bCotton) SailColor = FLinearColor(0.621f, 0.562f, 0.426f);
	// Boat skins: the skin's cloth colour. The class's white Dacron is drawn at 0.70 albedo, not the hex white's 0.9, so a
	// skin's colour is scaled the same way (a skin's white is the cloth the boat already has).
	if (bHasSkin && Skin.Sails.Cloth.IsSet())
	{
		const FLinearColor Cloth = Skin.Sails.Cloth.GetValue();
		SailColor = FLinearColor(Cloth.R * 0.77f, Cloth.G * 0.77f, Cloth.B * 0.77f);
	}
	// Film mode's lighting-only pass: neutral cloth (its colour comes through the transmission, which the show flag
	// leaves alone).
	if (FilmViewMode() == EFilmViewMode::LightingOnly) SailColor = FLinearColor(0.5f, 0.5f, 0.5f);
	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(MainSail->GetMaterial(0))) Mid->SetVectorParameterValue(TEXT("Color"), SailColor);
	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(JibSail->GetMaterial(0)))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), SailColor);
		Mid->SetScalarParameterValue(TEXT("Detail"), SailDetail);
		// (Set on every boat: the showroom reuses these materials.) Three short J/22 pockets, the four full Hobie jib battens, or the Veyrholm 69's furling pockets (LayoutFor).
		const bool bHobie = C.Type == EBoatType::Hobie16;
		const float Count = bSuitDetail && C.Type == EBoatType::J22 ? 3.f : Lay.JibBattens;
		Mid->SetScalarParameterValue(TEXT("Battens"), Count > 0.f ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("BattenCount"), Count);
		Mid->SetScalarParameterValue(TEXT("FullBattens"), bHobie ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("Layout"), Lay.Layout >= 2.f ? Lay.Layout : 0.f);
		Mid->SetScalarParameterValue(TEXT("Height"), C.Jib.NumStrips > 0 ? float(C.Jib.Strips[C.Jib.NumStrips - 1].ZTop - C.Jib.Strips[0].ZBottom) : 1.f);
		Mid->SetScalarParameterValue(TEXT("Fade"), Livery.SailFade);
		Mid->SetScalarParameterValue(TEXT("LeechLean"), LeechLean(C.Jib));
		Mid->SetScalarParameterValue(TEXT("PanelWidth"), Lay.PanelWidth);
		Mid->SetScalarParameterValue(TEXT("Pennant"), C.Type == EBoatType::HR69 ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("Window"), Lay.JibWindow);
	}
	// Realism audit 7: the spinnaker's own cloth (M_SailCloth Layout 5: horizontal panels, a radial head) and the
	// sailmaker's detail; it had kept the material's defaults, a main's crosscut lines on red nylon.
	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(SpinSail->GetMaterial(0)))
	{
		Mid->SetScalarParameterValue(TEXT("Detail"), SailDetail);
		Mid->SetScalarParameterValue(TEXT("Layout"), 5.f);
		Mid->SetScalarParameterValue(TEXT("Marks"), 0.f);
		Mid->SetScalarParameterValue(TEXT("Battens"), 0.f);
		Mid->SetScalarParameterValue(TEXT("Height"), C.Spinnaker.NumStrips > 0 ? float(C.Spinnaker.Strips[C.Spinnaker.NumStrips - 1].ZTop - C.Spinnaker.Strips[0].ZBottom) : 1.f);
		Mid->SetScalarParameterValue(TEXT("PanelWidth"), 1.0f);
		Mid->SetScalarParameterValue(TEXT("LeechLean"), 0.f);
		Mid->SetScalarParameterValue(TEXT("Window"), 0.f);
	}
	// The sails, telltales and running rigging live on from boat to boat, so each boat sets them for herself: shown, and the
	// jib where she has one. Hidden for a ship whose sails are the outside model's (shown by the rig's pose: no stand-in
	// cloth beside them). (The showroom's missing sails: only the jib was put back, so every boat shown after the frigate
	// kept her main and telltales hidden; the berthed dress's hiding is the tick's to redo, bStowedShown above.)
	const bool bStandInSails = !bShipOutsideModel;
	MainSail->SetVisibility(bStandInSails);
	JibSail->SetVisibility(bStandInSails && C.HasJib());
	if (TelltaleRibbons) TelltaleRibbons->SetVisibility(bStandInSails);
	if (RigLines) RigLines->SetVisibility(true);
	if (C.HasJib()) JibSail->ClearAllMeshSections();
	MainSail->ClearAllMeshSections();
	SpinSail->ClearAllMeshSections();
	SpinSail->SetVisibility(false);

	// Navigation lights (COLREGS Rule 25): red to port and green to starboard at the bow, white at the stern, and the
	// masthead (steaming) light on the front of the mast for motoring. Shown from sunset to sunrise.
	NavLights.Reset();
	const double BowZ = (C.bMultihull ? Main.SheerZ : Main.SheerHeight(Main.BowX - 0.4)) + 0.12;
	const double SternZ = (C.bMultihull ? Main.SheerZ : Main.SheerHeight(Main.SternX + 0.1)) + 0.15;
	const double BowY = C.bMultihull ? 0.5 * C.Beam - 0.3 : 0.3;
	const struct { FVector Pos; FLinearColor Colour; } Specs[] = {
		{ ToCm(Main.BowX - 0.4, -BowY, BowZ), FLinearColor(1.f, 0.05f, 0.03f) },
		{ ToCm(Main.BowX - 0.4, BowY, BowZ), FLinearColor(0.05f, 1.f, 0.2f) },
		{ ToCm(Main.SternX + 0.1, 0.0, SternZ), FLinearColor(1.f, 0.95f, 0.85f) },
		{ ToCm(C.MastX + 0.08, 0.0, DeckZ + 0.6 * (C.MastheadZ - DeckZ)), FLinearColor(1.f, 0.95f, 0.85f) },
	};
	for (const auto& Spec : Specs)
	{
		UStaticMeshComponent* Light = AddBoatPart(SphereMesh, Spec.Pos, FVector(6.f), Spec.Colour);
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(EmissiveMaterial, this))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Spec.Colour);
			Mid->SetScalarParameterValue(TEXT("Intensity"), 30.f);
			Light->SetMaterial(0, Mid);
		}
		Light->SetCastShadow(false);
		Light->SetVisibility(false);
		NavLights.Add(Light);
	}
	SailingPerf::KeepDynamicMeshesOutOfRayTracing(this);
	LoadWalkMap();   // a ship you can walk (docs/ship-walk/): her map, and her decks below as you go down
	BindShipOutside();   // a ship's outside model from her export (docs/frigate-import/)
	BindShipRig();   // a ship's yards and sails on the model (docs/ship-rig/)
	BindShipFrames();   // her tiller, wheel, doors and capstans (docs/ship-frames/)
}

void ASailboatPawn::SetSkinPreview(const FBoatSkin& InSkin)
{
	PreviewSkin = InSkin;
	bSkinPreview = true;
	RebuildBoatVisuals();
}

void ASailboatPawn::ClearSkinPreview()
{
	if (!bSkinPreview) return;
	bSkinPreview = false;
	RebuildBoatVisuals();
}

void ASailboatPawn::RefreshSkin()
{
	bSkinPreview = false;
	RebuildBoatVisuals();
}

const FWindField& ASailboatPawn::GetWind() const
{
	if (const ASailingGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr)
	{
		return GameMode->GetWind();
	}
	return FallbackWind;
}

void ASailboatPawn::HoldForTests(double TwaDeg, double WindKnots)
{
	FWindParams Params;
	Params.SpeedKnots = WindKnots;
	FallbackWind.SetParams(Params);
	bDemo = true;
	bDemoTacks = false;
	CrudeTackAt = -1.0;
	DemoPilot.TargetTWADeg = TwaDeg;
	DemoBaseTwa = TwaDeg;
	bDemoGuard = false; // the tests hold their angle wherever the test world puts her
	DemoPilot.MaxTiller = 0.8;
	// The held states are the rig's own trim, as the polars sail them (docs/trimmer-hands/).
	TrimAssist.Settings.bHands = false;
	bRecordRigLines = true;
	// On the point of sail from the start, with way on (as -SailingTWA's start does).
	const Vec3 O = Boat.OriginPosition();
	Boat.Reset(O.X, O.Y, FMath::DegreesToRadians(Params.FromDegrees - TwaDeg), 4.0 * kKnot);
}

FString ASailboatPawn::EasyRunJson() const
{
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const double Twa = T.TrueWindAngle * kRadToDeg;
	const bool bTacked = CrudeTackSign != 0 && Twa * CrudeTackSign < -FEasyAssists::kRealisticNoGoDeg && T.ForwardSpeed > 1.5 * kKnot;
	return FString::Printf(TEXT("\"easy\":%s,\"heel_cap_deg\":%.1f,\"max_heel_deg\":%.1f,\"crude_tack\":%s,\"tacked\":%s,\"final_twa_deg\":%.1f,\"final_kn\":%.2f"),
		EasyAssists.bEnabled ? TEXT("true") : TEXT("false"), EasyAssists.HeelCapDegFor(Boat.GetConfig()), RunMaxHeelDeg, CrudeTackSign != 0 ? TEXT("true") : TEXT("false"),
		bTacked ? TEXT("true") : TEXT("false"), Twa, T.ForwardSpeed / kKnot);
}

bool ASailboatPawn::IsTrimAssistActive() const
{
	// Easy mode: always on, back a few seconds after the player's own trim.
	if (EasyAssists.bEnabled) return Boat.GetState().Time - LastManualTrimTime > EasyAssists.TrimIdleSeconds;
	return USailingSettings::Get()->bTrimAssist && Boat.GetState().Time - LastManualTrimTime > kTrimAssistIdleSeconds;
}

void ASailboatPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	// Career 1: the session's time on the world clock (the boat's physics time) and the logbook's counts (rule 3).
	if (!bTrafficBoat && !bGhost && bLogStarted && !IsCaptureMode())
	{
		SailCareer::RecordSession(Boat.GetState().Time, Logbook.GetEntries().Num(), LogNm);
	}
	SaveVoyage();
	FinishCaptureTelemetry();
	Super::EndPlay(Reason);
}

void ASailboatPawn::FinishCaptureTelemetry()
{
	// The capture's telemetry is held in memory through the run (no disk on the game thread): write it now.
	if (CaptureTelemetry.IsOpen() && !CaptureTelemetry.Close()) SAIL_LOG(Warning, TEXT("Capture: the telemetry CSV could not be written"));
}

void ASailboatPawn::BeginPlay()
{
	Super::BeginPlay();
	if (const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>(); GM && !bTrafficBoat && !bGhost)
	{
		VoyageWorld = GM->GetLake().FileName;
		VoyageFile = FPaths::ChangeExtension(SailSaveStore::Path(), TEXT("voyage-") + VoyageWorld + TEXT(".json"));
	}
	// The handbook's "Came up today" starts empty on each sail (the map loads for every cast-off).
	if (!bTrafficBoat && !bGhost) SailHandbook::StartSail();

	// Boat detail pass: braided rope and 1x19 wire for the live rig lines (scripts/import_boat_detail.py), when imported;
	// otherwise the flat MI_Boat_Rope / MI_Boat_Stainless stay. -SailingFlatRope compares.
	if (!FParse::Param(SailingArgs::Dev(), TEXT("SailingFlatRope")))
	{
		if (UMaterialInterface* R = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Boats/Rope/M_RigRope.M_RigRope"), nullptr, LOAD_NoWarn | LOAD_Quiet)))
		{
			RopeMaterial = R;
			// Texture loop (docs/texture-loop/rope.md): -SailingBoatAge=<years>[,<care>] ages the lines with the hull.
			FString AgeArg, AgeStr, CareStr;
			if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingBoatAge="), AgeArg, false))
			{
				if (!AgeArg.Split(TEXT(","), &AgeStr, &CareStr)) { AgeStr = AgeArg; CareStr = TEXT("0.5"); }
				if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(R, this))
				{
					Mid->SetScalarParameterValue(TEXT("Age"), FCString::Atof(*AgeStr));
					Mid->SetScalarParameterValue(TEXT("Care"), FCString::Atof(*CareStr));
					RopeMaterial = Mid;
				}
			}
		}
		if (UMaterialInterface* W = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Boats/Rope/M_RigWire.M_RigWire"), nullptr, LOAD_NoWarn | LOAD_Quiet)))
		{
			WireMaterial = W;
		}
	}

	if (TActorIterator<AWaterSurface> It(GetWorld()); It)
	{
		Water = *It;
		WaterSurfaceZ = It->GetSurfaceZ();
	}
	StartLocation = SailingFrame::ToMapCm(GetWorld(), GetActorLocation());
	StartYaw = GetActorRotation().Yaw;
	if (const ASailingGameMode* GM = bTrafficBoat ? nullptr : GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		FLaunchSpot Spot;
		if (GM->GetLaunchSpot(Spot))
		{
			StartLocation = FVector(Spot.X, Spot.Y, 0.0) * CmPerMeter;
			StartYaw = Spot.HeadingDeg;
		}
		if (GM->GetLake().IsLoaded())
		{
			if (GM->GetLake().bStreamed) Boat.SetPassageAnchor(GM->GetLake().Anchor);
			Boat.SetTerrain(&GM->GetLake().Terrain);
			Boat.SetObstacles(&GM->GetLake().Obstacles);
		}
	}
	float StartTwa = 0.f;
	if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingTWA="), StartTwa))
	{
		// Point the boat so the wind is StartTwa off the starboard bow (TWA = wind from - heading).
		StartYaw = GetWind().GetParams().FromDegrees - StartTwa;
	}

	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (UStaticMeshComponent* Part : Parts)
	{
		const FString PartName = Part->GetName();
		FLinearColor Color(0.88f, 0.89f, 0.90f);
		if (PartName == TEXT("FlyArrow") || PartName == TEXT("FlyVane")) Color = FLinearColor(0.02f, 0.02f, 0.02f);
		else if (PartName.StartsWith(TEXT("JibTelltale")) || PartName.StartsWith(TEXT("LeechTelltale")))
		{
			// Red on port, green on starboard, as on a real boat; leech telltales red.
			const bool bStarboard = PartName.StartsWith(TEXT("JibTelltale")) && (PartName.Right(1).IsNumeric() && FCString::Atoi(*PartName.Right(1)) % 2 == 1);
			Color = bStarboard ? FLinearColor(0.05f, 0.7f, 0.1f) : FLinearColor(0.85f, 0.05f, 0.05f);
		}
		if (UMaterialInstanceDynamic* Mid = Part->CreateAndSetMaterialInstanceDynamic(0))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
	// Visual V3: Dacron cloth with seams, batten pockets and (on the J/22's main) the class insignia and sail number;
	// a red nylon spinnaker. Set per boat in RebuildBoatVisuals.
	MainSail->SetMaterial(0, UMaterialInstanceDynamic::Create(SailMainMaterial ? SailMainMaterial.Get() : ShapeMaterial.Get(), this));
	JibSail->SetMaterial(0, UMaterialInstanceDynamic::Create(SailJibMaterial ? SailJibMaterial.Get() : ShapeMaterial.Get(), this));
	SpinSail->SetMaterial(0, UMaterialInstanceDynamic::Create(SailSpinMaterial ? SailSpinMaterial.Get() : ShapeMaterial.Get(), this));
	for (UStaticMeshComponent* T : JibTelltales) T->SetVisibility(false);
	for (UStaticMeshComponent* T : LeechTelltales) T->SetVisibility(false);

	if (bTrafficBoat)
	{
		return; // the traffic manager picks her boat and puts her on the water (InitTraffic)
	}
	FString BoatArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBoat="), BoatArg))
	{
		// -SailingBoat=Hobie (the first letters of a fleet boat's name, any case; J22 is the J/22), for this run only.
		const int32 Match = USailingSettings::MatchBoatName(BoatArg);
		if (Match >= 0) USailingSettings::Get()->BoatType = Match;
		else SAIL_LOG(Warning, TEXT("-SailingBoat=%s matches no boat; sailing the %s"), *BoatArg, UTF8_TO_TCHAR(BoatTypeName(EBoatType(USailingSettings::Get()->BoatType))));
	}
	// Camera views (docs/camera-views/): the player's last view (Settings > Camera), or -SailingView=Chase|Overview|Helm|Drone|
	// ChaseBoat|Masthead|Transom|Bow.
	// A measured run or the demo that names no view keeps the old chase rig exactly (Classic), so benches don't move.
	{
		ChaseCamera::EView View = ChaseCamera::EView(FMath::Clamp(USailingSettings::Get()->CameraView, 0, int32(ChaseCamera::EView::Count) - 1));
		FString ViewArg;
		const bool bNamed = SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingView="), ViewArg) && ChaseCamera::Parse(ViewArg, View);
		if (!bNamed && (USailingSettings::IsMeasuring() || FParse::Param(SailingArgs::Dev(), TEXT("SailingDemo"))))
		{
			View = ChaseCamera::EView::Chase;
			ChaseRigKind = ChaseCamera::ERig::Classic;
		}
		else ChaseRigKind = View == ChaseCamera::EView::Overview ? ChaseCamera::ERig::Overview : ChaseCamera::ERig::Chase;
		bStartInHelm = View == ChaseCamera::EView::Helm;
		StartView = View;
	}
	SetBoat(USailingSettings::Get()->BoatType);
	// The rig's own pitch to start (Chase looks 4 deg down; Classic keeps the old 14); -SailingCamPitch below beats it.
	CameraPitch = ChaseRig.PitchDeg;
	if (!bCockpit) ApplyChaseRig(false, false);
	// -SailingHideBoat (stills): the player's boat and crew hidden, so the water's hull clip shows (docs/boat-water-clip/).
	static SailingArgs::FCachedFlag HideBoatArg(TEXT("SailingHideBoat"));
	if (HideBoatArg.Get()) SetActorHiddenInGame(true);

	// Sound: one synthesized voice for everything on board.
	Synth = NewObject<USailingSynthWave>(this);
	SoundComponent = NewObject<UAudioComponent>(this, TEXT("Sound"));
	SoundComponent->SetupAttachment(BoatRoot);
	SoundComponent->bAutoActivate = false;
	SoundComponent->bAllowSpatialization = false;
	SoundComponent->SetSound(Synth);
	SoundComponent->RegisterComponent();
	SoundComponent->Play();
	StartPlacedSounds();
	StartSampleLayer();
	if (!bTrafficBoat) SailingSound::EnsureMasterLimiter(this);

	bDemo = FParse::Param(SailingArgs::Dev(), TEXT("SailingDemo"));
	if (!bTrafficBoat && (bStartInHelm || FParse::Param(SailingArgs::Dev(), TEXT("SailingCockpit")))) SetCockpitView(true, false);
	else if (!bTrafficBoat && ChaseCamera::IsMounted(StartView)) SetCameraView(StartView, false);   // (-SailingCamYaw/Pitch below turn it)
	float HoldTwa = 0.f;
	if (bDemo)
	{
		bDemoTacks = !FParse::Value(SailingArgs::Dev(), TEXT("SailingHoldTWA="), HoldTwa);
		// Reset has not stepped the physics yet, so work out the starting tack from the wind and heading.
		const Vec3 W = GetWind().VelocityAt(Vec3(StartLocation.X / CmPerMeter, StartLocation.Y / CmPerMeter, 10.0), Boat.GetState().Time);
		DemoFirstSign = WrapAngle(std::atan2(-W.Y, -W.X) - FMath::DegreesToRadians(StartYaw)) >= 0.0 ? 1.0 : -1.0;
		// A positive -SailingHoldTWA holds whichever tack she starts on; a negative one is port, as -SailingTWA's sign
		// is (it had been flipped again by the port start's sign: TWA -60 with HoldTWA -60 tacked onto starboard).
		DemoPilot.TargetTWADeg = bDemoTacks ? 45.0 * DemoFirstSign : (HoldTwa < 0.f ? double(HoldTwa) : HoldTwa * DemoFirstSign);
		DemoPilot.MaxTiller = 0.8;
		DemoBaseTwa = DemoPilot.TargetTWADeg;
		DemoGuard.Reset();
		bDemoGuard = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoDemoGuard"));
		// A held angle frames the bench views and stills on their course: the lookout starts after their first minute.
		DemoGuard.StartAfterSeconds = bDemoTacks ? 0.0 : 60.0;
		// (the demo's chase angle off her bow; a mounted camera keeps its own aim: slice 4's stills ran with this added)
		if (!ChaseCamera::IsMounted(StartView))
		{
			CameraYaw = bDemoTacks ? 150.f : 210.f;
			CameraPitch = -14.f;
		}
		float CrudeAt = -1.f;
		if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingCrudeTackAt="), CrudeAt)) CrudeTackAt = CrudeAt;
	}
	if (!bTrafficBoat)
	{
		float PhotoSeconds = -1.f;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingPhoto="), PhotoSeconds)) PhotoAt = PhotoSeconds;
		SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingPhotoCam="), PhotoCamArg);
	}
	// Benchmarks and screenshots: camera angle (degrees) and distance (meters), and a drill to start in.
	// Reproducible inspection from the same landing and camera as the in-game walk.
	if (!bTrafficBoat && Boat.GetConfig().Type == EBoatType::HR69 && ModelHull && FParse::Param(SailingArgs::Dev(), TEXT("SailingCabin")))
	{
		SetCockpitView(true);
		EnterWalk(EWalkArea::Cabin);
	}
	if (!PlatformParts.IsEmpty() && IsTiedUp() && FParse::Param(SailingArgs::Dev(), TEXT("SailingDeckWalk")))
	{
		SetCockpitView(true);
		EnterWalk(EWalkArea::Stern);
	}
	SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingCamYaw="), CameraYaw); // the last one given wins (a still's own override)
	SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingCamPitch="), CameraPitch);
	float CamMeters = 0.f;
	if (SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingCamDist="), CamMeters))
	{
		CameraDistance = CamMeters * CmPerMeter;
		CameraBoom->TargetArmLength = CameraDistance;
		UpdateChaseSocket();
	}
	ApplyChaseRotation();
	// Clean stills outside the capture mode (the blind tests' marina views): no HUD, no on-screen engine messages.
	if (!bTrafficBoat && FParse::Param(SailingArgs::Dev(), TEXT("SailingNoHud")))
	{
		USailingSettings::Get()->bShowHud = false;
		GAreScreenMessagesEnabled = false;
	}
	// Stills of the boat's details (crew, fittings): -SailingCamTarget=<forward>,<starboard>,<up> m in the boat frame is
	// what the camera turns about, instead of 3 m over the hull's origin.
	FString CamTarget;
	if (SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingCamTarget="), CamTarget))
	{
		TArray<FString> P;
		CamTarget.ParseIntoArray(P, TEXT(","));
		if (P.Num() == 3)
		{
			CameraBoom->SetRelativeLocation(FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])) * CmPerMeter);
			CameraBoom->SocketOffset = FVector::ZeroVector;
			CameraBoom->bEnableCameraLag = false;
			bChaseCameraLag = false;
		}
	}
	// (the chase camera's pitch from the arguments under the arm's limit too, feedback #5)
	CameraPitch = ClampChasePitch(CameraPitch, -85.f, 20.f);
	ApplyChaseRotation();
	FString CaptureArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCapture="), CaptureArg))
	{
		CapturePreset = ParseCapturePreset(CaptureArg);
		SetupCapture();
		GAreScreenMessagesEnabled = false; // engine warnings (VSM overflow) would be burned into the still
	}
	FString DrillArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingDrill="), DrillArg))
	{
		for (int32 I = 1; I < int32(ESailingDrill::Count); ++I)
		{
			if (DrillArg.Equals(FString(DrillName(ESailingDrill(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase) || DrillArg == FLearningContent::DrillId(ESailingDrill(I)))
			{
				MenuDrill = ESailingDrill(I);
				StartDrill(MenuDrill);
			}
		}
	}
	// Graphics G4: a session from the front end starts its drill (the race starts with the traffic, TrafficManager.cpp).
	if (const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this); Session && Session->bHasActive && !bTrafficBoat && DrillArg.IsEmpty()
		&& Session->Active.Mode == ESailMode::Drill)
	{
		MenuDrill = ESailingDrill(FMath::Clamp(Session->Active.DrillIndex + 1, 1, int32(ESailingDrill::Count) - 1));
		if (!FDrillRunner::CanSail(MenuDrill, Boat.GetConfig())) MenuDrill = ESailingDrill::LeaveTheDock;   // an older session's jib drill
		StartDrill(MenuDrill);
	}
	if (FParse::Param(SailingArgs::Dev(), TEXT("SailingMenu"))) bMenuOpen = true; // screenshots of the settings menu
	if (FParse::Param(SailingArgs::Dev(), TEXT("SailingSpinnaker"))) Controls.bSpinnaker = Boat.GetConfig().HasSpinnaker(); // start with it up
}

void ASailboatPawn::ApplyDifficulty()
{
	// Easy mode is one switch (USailingSettings::IsEasy); what it does is the sim's (EasyAssists.h). Never on traffic boats
	// or the ghost: they sail as the boats are.
	const bool bEasy = !bTrafficBoat && !bGhost && USailingSettings::Get()->IsEasy();
	EasyAssists = FEasyAssists::For(Boat.GetConfig(), bEasy);
	EasyAssists.ApplyTo(Boat.GetMutableConfig(), Boat.TotalMass());
	EasyAssists.ApplyTo(TrimAssist.Settings);
	// docs/j22-crew-tack/: her crew hold the main through a tack the player calls on the helm (keelboats only, FAutoTrim
	// decides), in either mode; not on traffic boats, the ghost or in a measured run (benches and captures sail as before).
	TrimAssist.Settings.bCrewTacks = !bTrafficBoat && !bGhost && !USailingSettings::IsMeasuring();
	EasyHelm.Reset();
	// Prologue step 3: a scene's assisted limits (the maxi never capsizes or broaches in the mistral); never in normal
	// sailing, on traffic boats or the ghost.
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	FSceneLimits::For(!bTrafficBoat && !bGhost && GM && GM->GetScene()).ApplyTo(Boat.GetMutableConfig());
}

namespace
{
	/** -SailingReef=<n> on a square-rigger reefs her topsails (the frigate's sail stills, Nov 30 2026: the arg reached only a
	 *  fore-and-aft reef). Applied at the reset and again when a start clears the controls (StartDrill). */
	void SquareReefFromArg(const FBoatConfig& Cfg, int32 ReefArg, FBoatControls& Out)
	{
		for (int32 I = 0; I < int32(Cfg.Square.Sails.size()) && I < Sailing::kMaxSquareSails; ++I)
		{
			const Sailing::FSquareSailDef& Sq = Cfg.Square.Sails[size_t(I)];
			if (Sq.Kind == Sailing::ESquareSailKind::Topsail)
				Out.SquareReef[I] = (unsigned char)FMath::Clamp(ReefArg, 0, int32(Sq.ReefAreaFraction.size()));
		}
	}
}

void ASailboatPawn::ResetBoat()
{
	ReleaseVoyagePilot();
	CameraShoreLiftCm = 0.f;   // #498: the view starts again from where the boat starts
	bRopesStartAgain = true;   // rope physics: her loose ropes start again from the lay (UpdateModelRig)
	SnapChaseCamera();         // ... and is there at once, not flown there over the lake
	MarkCameraCut(3);          // docs/camera-cut/: a reset's view lands over three frames (p948b: the third was still blurred)
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		FLaunchSpot Spot;
		if (GM->GetLaunchSpot(Spot) && !FParse::Param(SailingArgs::Dev(), TEXT("SailingKeepStart")))
		{
			StartLocation = FVector(Spot.X, Spot.Y, 0.0) * CmPerMeter;
			StartYaw = Spot.HeadingDeg;
		}
	}
	float StartTwa = 0.f;
	const bool bTwaArg = FParse::Value(SailingArgs::Dev(), TEXT("SailingTWA="), StartTwa);
	if (bTwaArg)
	{
		StartYaw = GetWind().GetParams().FromDegrees - StartTwa; // recordings and benchmarks start on a set point of sail
	}
	// Prologue step 1: (re)start on the scene's checkpoint pose, the point of sail and speed the step starts from; a reset
	// while the scene runs takes it back to that checkpoint.
	double ResetSpeedKnots = StartSpeedKnots;
	if (ASailingGameMode* SceneGM = GetWorld()->GetAuthGameMode<ASailingGameMode>(); SceneGM && SceneGM->GetScene() && !bTrafficBoat && !bGhost)
	{
		double PoseTwa = 0.0, PoseKnots = 0.0;
		if (SceneGM->RestartScene(PoseTwa, PoseKnots) && !bTwaArg)
		{
			StartYaw = GetWind().GetParams().FromDegrees - PoseTwa;
			ResetSpeedKnots = PoseKnots;
		}
	}
	Boat.GetMooringLines().clear();
	HoistAfterCastOff.Cancel();
	if (bBowAnchor || bGuestPier) bSailsStowed = false;
	bGuestPier = false;
	StayUntil = -1.;
	const auto* FuelMode = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	bPassageFuel = !bTrafficBoat && !bGhost && !bShowroomPose && FuelMode && !FuelMode->GetLake().GuestQuay.IsEmpty() && !Boat.GetConfig().Engines.empty();
	Tank.Fill();
	bBowAnchor = false;
	// Soaks: -SailingMooring parks the player's boat on a buoy 12 m upwind of the start, head to wind with the sails up,
	// so the camera stays put (docs/budget/mac-soak-parked-2026-10-17.md).
	const bool bMooring = !bTrafficBoat && !bShowroomPose && FParse::Param(SailingArgs::Dev(), TEXT("SailingMooring"));
	// Reproducible guest-pier captures pair with -SailingCastOffAt.
	const bool bGuestStart = !bTrafficBoat && !bShowroomPose && !bGhost && !bMooring && FParse::Param(SailingArgs::Dev(), TEXT("SailingGuestStart"));
	if (bGuestStart) ResetSpeedKnots = 0.;
	if (bMooring) StartYaw = GetWind().GetParams().FromDegrees;
	// docs/frigate-gripe/: the demo's square-rigger starts no closer to the wind than a close reach, on the launch's tack. From
	// a launch heading near the wind's eye she was in irons from the first second, and a ship can't claw out of that (the
	// Mac's Gulf runs without -SailingTWA: astern from 20 s, restarted twice).
	if (!bMooring && !bTwaArg && !bTrafficBoat && !bGhost && !bShowroomPose && ResetSpeedKnots > 0.0 && Boat.GetConfig().HasSquareRig()
		&& (bDemo || FParse::Param(SailingArgs::Dev(), TEXT("SailingDemo"))))
	{
		const Vec3 W = GetWind().VelocityAt(Vec3(StartLocation.X / CmPerMeter, StartLocation.Y / CmPerMeter, 10.0), Boat.GetState().Time);
		StartYaw = float(Sailing::DemoShipStartYawDeg(std::atan2(-W.Y, -W.X) * kRadToDeg, StartYaw));
	}
	if (bShowroomPose && !bTrafficBoat)
	{
		// The showroom (a boat swapped in, or moved off the slip): on its spot and heading.
		StartLocation = FVector(ShowroomSpot.X, ShowroomSpot.Y, 0.0) * CmPerMeter;
		StartYaw = ShowroomYaw;
	}
	// Keep the clock running through a reset: the weather, wind and waves all run on it.
	const double Time = Boat.GetState().Time;
	if (bRestoringVoyage)
	{
		StartLocation = FVector(Voyage.Position, 0.) * CmPerMeter;
		StartYaw = Voyage.Heading;
		ResetSpeedKnots = 0.;
	}
	Boat.Reset(StartLocation.X / CmPerMeter, StartLocation.Y / CmPerMeter, FMath::DegreesToRadians(StartYaw), bMooring ? 0.0 : ResetSpeedKnots * kKnot);
	Boat.GetMutableState().Time = Time;
	StartClock.Reset(Time);   // #598: after the clock is put back (Reset zeroes it)
	if (bMooring)
	{
		const double Heading = FMath::DegreesToRadians(StartYaw);
		const double BowX = 0.45 * Boat.GetConfig().LengthOverall;
		FMooringLine Line;
		Line.BodyPoint = Vec3(BowX, 0.0, 0.5);
		Line.Anchor = Vec3(StartLocation.X / CmPerMeter + (BowX + 12.0) * FMath::Cos(Heading), StartLocation.Y / CmPerMeter + (BowX + 12.0) * FMath::Sin(Heading), 0.0);
		Line.Length = 12.0;
		Boat.GetMooringLines().push_back(Line);
	}
	Controls = FBoatControls();
	Controls.MainSheet = 0.45;
	Controls.JibSheet = 0.45;
	if (bGuestStart)
	{
		ToggleDockLines();
		SAIL_LOG(Display, TEXT("Guest start: %s"), *StatusMessage);
	}
	// -SailingSpinnaker: start with it up, whenever the boat is (re)started.
	if (!bTrafficBoat && FParse::Param(SailingArgs::Dev(), TEXT("SailingSpinnaker"))) Controls.bSpinnaker = Boat.GetConfig().HasSpinnaker();
	int32 ReefArg = 0;
	// A scene starts (and restarts) with its own sails: the maxi's gale reefs in the prologue.
	if (const ASailingGameMode* ReefGM = GetWorld()->GetAuthGameMode<ASailingGameMode>(); ReefGM && !bTrafficBoat && !bGhost && ReefGM->GetScene())
	{
		Controls.Reef = FMath::Clamp(ReefGM->GetSceneReefs(), 0, int32(Boat.GetConfig().ReefLuffFraction.size()));
	}
	if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingReef="), ReefArg))
	{
		Controls.Reef = FMath::Clamp(ReefArg, 0, int32(Boat.GetConfig().ReefLuffFraction.size()));
		SquareReefFromArg(Boat.GetConfig(), ReefArg, Controls);
	}
	TrimAssist.Reset();
	// docs/frigate-gripe/ (sailing-feedback #39): a square-rigger starts under way with her yards braced for the course she
	// starts on (square, a close reach had every sail aback from the first second).
	if (Boat.GetConfig().HasSquareRig() && !bMooring && ResetSpeedKnots > 0.0)
	{
		const Vec3 W = GetWind().VelocityAt(Vec3(StartLocation.X / CmPerMeter, StartLocation.Y / CmPerMeter, 10.0), Time);
		const double BraceTwa = WrapAngle(std::atan2(-W.Y, -W.X) - FMath::DegreesToRadians(StartYaw)) * kRadToDeg;
		Sailing::BraceYardsForCourse(Boat.GetConfig(), BraceTwa, Controls, Boat.GetMutableState());
	}
	// The default controls are all plain sail: her place on the officers' ladder starts there again, the demo chooses its
	// plan for the wind again, and its crew's gripe ease starts afresh (docs/frigate-gripe/).
	ShipSailPlan = 0;
	bDemoSailPlanSet = false;
	DemoGripe.Forget();
	DemoGripeTime = -1.0;
	// Prologue step 2: the crew start again from the reset boat (the scene's checkpoint moves the player as it re-enters).
	if (Stations.IsActive()) Stations.Reset(Boat, Controls, Stations.GetStation());
	KeyboardTiller = 0.f;
	// The sails start again from their shape too: cloth carried over a reset (a new spot, a new tack) can blow out.
	MainCloth.Reset();
	JibCloth.Reset();
	SpinCloth.Reset();
	SpinRig = FSpinnakerRig();   // (and the drawn spinnaker's side and wind: feedback #25)
	ApplyStateToTransform();
	Plot.Start(GetMapPosition(), Time); // the departure is a known position
	if (!bTrafficBoat) BeginRun(TEXT("Sail"));
}

const TCHAR* ASailboatPawn::TraceTickName(bool bAfterPhysics)
{
#if CPUPROFILERTRACE_ENABLED
	if (!UE_TRACE_CHANNELEXPR_IS_ENABLED(CpuChannel)) return nullptr;
	const int32 TraceRole = bGhost ? 2 : bTrafficBoat ? 1 : 0;
	if (TraceLabelBoat != Boat.GetConfig().Name || TraceLabelRole != TraceRole || TraceTickLabel.IsEmpty())
	{
		TraceLabelBoat = Boat.GetConfig().Name;
		TraceLabelRole = TraceRole;
		const TCHAR* TraceRoleText = TraceRole == 2 ? TEXT("ghost") : TraceRole == 1 ? TEXT("AI") : TEXT("player");
		TraceTickLabel = FString::Printf(TEXT("Sailing_PawnTick %s %hs (%s)"), *GetName(), TraceLabelBoat, TraceRoleText);
		TraceAfterLabel = FString::Printf(TEXT("Sailing_PawnAfterPhysics %s %hs (%s)"), *GetName(), TraceLabelBoat, TraceRoleText);
	}
	return bAfterPhysics ? *TraceAfterLabel : *TraceTickLabel;
#else
	(void)bAfterPhysics;
	return nullptr;
#endif
}

void ASailboatPawn::Tick(float DeltaSeconds)
{
	// docs/frame-pacing/: trace-only scopes (no slice counters, no behaviour) so a CPU trace names where a slow tick goes
	// and on which boat (the PC's Gulf trace had 24-29 ms of unscoped pawn tick).
	SailingPerf::FTraceScope NamedTick(TraceTickName(false));
	SAILING_TRACE_BEGIN(PawnSuperTick);
	Super::Tick(DeltaSeconds);
	SAILING_TRACE_END(PawnSuperTick);
	SAILING_TRACE_BEGIN(PawnPreamble); // keys, feedback recorder, showroom, photo-at
	// The chase camera's lag comes back once the arm has updated at the boat's new place (it ticks after the pawn).
	if (bChaseSnapPending && GFrameCounter > ChaseSnapFrame + 1)
	{
		bChaseSnapPending = false;
		if (CameraBoom) CameraBoom->bEnableCameraLag = bChaseCameraLag;
	}
	ApplyCameraCut();   // docs/camera-cut/: the second frame of a cut, after the arm has caught up
	if (bKeysOpen) PollKeyCapture();
	if (!bTrafficBoat && !bGhost)
	{
		const Sailing::FBoatTelemetry& Tel = Boat.GetTelemetry();
		FFeedbackSample Sample;
		Sample.T = Boat.GetState().Time;
		Sample.North = Boat.GetState().Position.X;
		Sample.East = Boat.GetState().Position.Y;
		Sample.HeadingDeg = FMath::RadiansToDegrees(Tel.Heading);
		Sample.SpeedKn = Tel.SpeedThroughWater * 1.943844;
		Sample.HeelDeg = FMath::RadiansToDegrees(Tel.Heel);
		Sample.TwaDeg = FMath::RadiansToDegrees(Tel.TrueWindAngle);
		Sample.TwsKn = Tel.TrueWindSpeed * 1.943844;
		Sample.Fps = DeltaSeconds > 0.f ? 1.0 / DeltaSeconds : 0.0;
		FeedbackRecorder.Offer(Sample);
	}
	// The showroom's swap: the load's own callback comes on the streamable manager's tick; whichever sees it done first.
	if (ShowroomLoad.IsValid() && ShowroomLoad->HasLoadCompleted()) FinishShowroomSwap();
	if (ShowroomStage != EShowroomStage::None && FreeCam && !bPhoto)
	{
		// The stage's camera: it turns and eases on its own (the menus feed it no input yet), and stays the view (a
		// stage set before the controller took the boat is otherwise lost to its view target).
		FreeCam->Update(DeltaSeconds, FFreeCameraInput());
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (PC && PC->GetViewTarget() != FreeCam && PC->PlayerCameraManager && PC->PlayerCameraManager->PendingViewTarget.Target != FreeCam) PC->SetViewTargetWithBlend(FreeCam, 0.6f, VTBlend_EaseInOut, 2.f);
	}
	if (PhotoAt >= 0.0 && !bTrafficBoat && !bPhoto && Boat.GetState().Time >= PhotoAt)
	{
		PhotoAt = -1.0;
		SetPhoto(true);
		TArray<FString> V;
		PhotoCamArg.ParseIntoArray(V, TEXT(","));
		if (FreeCam && V.Num() >= 3)
		{
			FreeCam->SetMode(EFreeCameraMode::Fly);   // (a still's place and look are its own: photo mode opens in orbit)
			const FRotator Heading(0.f, GetActorRotation().Yaw, 0.f);
			const FVector At = GetActorLocation() + Heading.RotateVector(FVector(FCString::Atod(*V[0]), FCString::Atod(*V[1]), FCString::Atod(*V[2])) * 100.0);
			const FRotator Look = V.Num() >= 5 ? FRotator(FCString::Atof(*V[4]), Heading.Yaw + FCString::Atof(*V[3]), 0.f) : (CameraBoom->GetComponentLocation() - At).Rotation();
			FreeCam->PlaceAt(At, Look);
			if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetViewTarget(FreeCam);
			SAIL_LOG(Display, TEXT("Photo camera at %.0f m from the boat, %.1f m up"), FreeCam->GetLeashDistanceM(),
				SailingFrame::ToMapCm(GetWorld(), FreeCam->GetActorLocation()).Z / 100.0);
		}
	}
	SAILING_TRACE_END(PawnPreamble);
	if (!bTrafficBoat && (bWatching || bPhoto))
	{
		SAILING_TRACE_BEGIN(PawnWatchOrPhoto);
		// The boat holds still (photo mode holds the world clock too: ASailingGameMode::SetWorldHeld); only the replay
		// and the cameras move.
		if (bPhoto && FreeCam)
		{
			FFreeCameraInput In;
			In.Move = FVector2D(HeldAxes.FindRef(TEXT("PhotoRight")), HeldAxes.FindRef(TEXT("PhotoForward")));
			In.Vertical = HeldAxes.FindRef(TEXT("PhotoUpDown"));
			In.Roll = HeldAxes.FindRef(TEXT("PhotoRoll"));
			In.bBoost = HeldAxes.FindRef(TEXT("PhotoBoost")) > 0.5f;
			In.bSlow = HeldAxes.FindRef(TEXT("PhotoSlow")) > 0.5f;
			UCameraComponent* Lens = FreeCam->GetCamera();
			UpdatePhotoPointer();
			if (IsPhotoAltHeld())
			{
				// X held (camera views slice 3): the left stick zooms the lens (a full push doubles the focal length in a
				// second), the right stick tilts; the camera holds its place meanwhile.
				const float Push = SailUI::UsingGamepad() ? float(In.Move.Y) : 0.f;
				if (FMath::Abs(Push) > 0.05f)
				{
					const float Focal = PhotoMath::FocalForFov(Lens->FieldOfView) * FMath::Pow(2.f, Push * DeltaSeconds);
					Lens->SetFieldOfView(FMath::Clamp(PhotoMath::FovForFocal(FMath::Clamp(Focal, PhotoMath::FocalMarks()[0], PhotoMath::FocalMarks().Last())), 10.f, 110.f));
					PhotoReadoutUntil = FPlatformTime::Seconds() + 2.0;
				}
				In.Move = FVector2D::ZeroVector;
				In.Roll = FMath::Clamp(In.Roll + PhotoAltRoll, -1.f, 1.f);
			}
			PhotoAltRoll = 0.f;
			FreeCam->Update(DeltaSeconds, In);
			// The lens: [ and ] (the twin-engine pivot keys) zoom in and out.
			const float Zoom = HeldAxes.FindRef(TEXT("ThrottleSplit"));
			if (Zoom != 0.f) Lens->SetFieldOfView(FMath::Clamp(Lens->FieldOfView - Zoom * 30.f * DeltaSeconds, 10.f, 110.f));
			UpdatePhotoLens();
		}
		UpdateGhost(DeltaSeconds);
		return;
	}
	if (bTrafficBoat)
	{
		// The traffic simulation sails her; draw where she is, her rig and sails, and her lights.
		{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnTrafficTransform); ApplyStateToTransform(); }
		// Held for photo mode, her sails hold their shape with her.
		const ASailingGameMode* HeldGM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		if (!HeldGM || !HeldGM->IsWorldHeld()) UpdateRigVisuals(DeltaSeconds);
		{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnNavLights); UpdateNavLights(); }
		return;
	}
	SAILING_TRACE_BEGIN(PawnChaseAndInput);
	// Settings > Field of view: the chase camera follows the row as it changes (photo mode keeps its lens, the capture
	// presets theirs, the cockpit sets its own each frame).
	if (!IsCameraPlaced() && !IsCaptureMode() && Camera && Camera->FieldOfView != USailingSettings::Get()->ChaseFov()) Camera->SetFieldOfView(USailingSettings::Get()->ChaseFov());
	UpdateChaseFollow(DeltaSeconds);
	ApplyHeldInputs(DeltaSeconds);
	PollPadRighting();
	if (Controls.bRighting && FMath::Abs(Boat.GetTelemetry().Heel) < 20.0 * kDegToRad && Boat.GetState().CrewOffsetZ > -0.05)
	{
		Controls.bRighting = false; // back aboard once she is up
	}
	SAILING_TRACE_END(PawnChaseAndInput);
	SAILING_TRACE_BEGIN(PawnDemoPilot);
	if (bDemo)
	{
		// docs/moth-physics/ (the PC's Moth soak, Dec 3: over in the shore's lee in minute 2, down for the other 28): capsized,
		// the demo's sailor rights her (bCapsized holds 2 s past the capsize tilt first; the righting ends above, back aboard).
		if (Boat.GetTelemetry().bCapsized) Controls.bRighting = true;
		// (The PC's soak on #877, Dec 3: she sailed onto a bank at 12 min and righted and fell back against it for the rest of
		// the run.) Aground for 20 s, or under half a knot ahead for 60 s (a righting and its restart take well under 20, an
		// irons recovery under 60), the demo starts her again from her launch, in deep water. docs/demo-irons/: ahead, not
		// through the water: the PC's Hobie soak (Dec 4) drifted astern head to wind at 0.7 kn for 30 min, which the old
		// test's |speed| < 0.5 kn never caught.
		{
			const FBoatTelemetry& Tm = Boat.GetTelemetry();
			const bool bStuck = Tm.bAground || Tm.ForwardSpeed < 0.5 * kKnot;
			DemoStuckFor = bStuck && Boat.GetState().Time > 20.0 ? DemoStuckFor + DeltaSeconds : 0.0;
			if (DemoStuckFor > (Tm.bAground ? 20.0 : 60.0))
			{
				DemoStuckFor = 0.0;
				++DemoRestarts;
				const Vec3 O = Boat.OriginPosition();
				UE_LOG(LogSailing, Log, TEXT("Demo: stuck at %.0f N %.0f E (t %.0f s, %s): restarting from the launch (%d)"), O.X, O.Y,
					Boat.GetState().Time, Tm.bAground ? TEXT("aground") : Tm.bInIrons ? TEXT("in irons") : TEXT("no way on"), DemoRestarts);
				ResetBoat();
				DemoGuard.Reset();
				DemoIrons.Reset();
				Controls.bRighting = false;
			}
			// docs/demo-irons/: the crew's irons recovery (backed jib, tiller over, main let run) runs in the physics step
			// (FBoatStepJob::DemoIrons); count and log each one.
			if (DemoIrons.IsRecovering() && !bDemoIronsLogged)
			{
				++DemoIronsRecoveries;
				const Vec3 O = Boat.OriginPosition();
				UE_LOG(LogSailing, Log, TEXT("Demo: in irons at %.0f N %.0f E (t %.0f s, TWA %.0f, %.1f kn): backing the jib (%d)"), O.X, O.Y,
					Boat.GetState().Time, Tm.TrueWindAngle * kRadToDeg, Tm.ForwardSpeed / kKnot, DemoIronsRecoveries);
			}
			bDemoIronsLogged = DemoIrons.IsRecovering();
		}
		// Close-hauled from the start, tack after 9 s and every 12 s after that; the camera drifts around the boat.
		const double T = Boat.GetState().Time;
		if (bDemoTacks && Boat.GetConfig().HasSquareRig())
		{
			// A square-rigger lies no closer than about six points (67.5 deg) and can't come about every 12 s: the frigate's
			// demo soak (Dec 3 2026) held her at TWA 50 tacking, 1.4 kn and under 1 kn a third of the time. She stays on
			// her first tack at 70 deg; the shoal guard still bears her away from the shore.
			DemoBaseTwa = 70.0 * DemoFirstSign;
		}
		else if (bDemoTacks)
		{
			// docs/demo-irons/: a multihull beats on longer legs a little freer (FDemoBeat: the Mac's 25 min Hobie 16 demo on
			// 12 s legs at 45 deg was in irons 28% of the time); keelboats keep the old schedule (the bench views).
			const FDemoBeat Beat = FDemoBeat::For(Boat.GetConfig());
			DemoGuard.BeatTwaDeg = Beat.BeatDeg;
			const int32 Leg = T < 9.0 ? 0 : 1 + int32((T - 9.0) / Beat.LegSeconds);
			DemoBaseTwa = Beat.BeatDeg * DemoFirstSign * (Leg % 2 == 0 ? 1.0 : -1.0);
		}
		DemoPilot.TargetTWADeg = DemoBaseTwa;
		// docs/frigate-gripe/: a square-rigger's demo carries the sail her officers would for the mean wind and her course (all
		// plain sail had her griping up into the wind and aback in a fresh, gusty breeze).
		if (Boat.GetConfig().HasSquareRig())
		{
			const int32 Plan = Sailing::DemoShipSailPlan(GetWind().GetParams().SpeedKnots, DemoBaseTwa, bDemoSailPlanSet ? ShipSailPlan : -1);
			bDemoSailPlanSet = true;
			if (Plan != ShipSailPlan)
			{
				DemoGripe.Reset(Boat.GetConfig(), Controls);
				Sailing::ApplyShipSailPlan(Boat.GetConfig(), Plan, Controls, FMath::Abs(DemoBaseTwa) > 155.0);
				ShipSailPlan = Plan;
				UE_LOG(LogSailing, Log, TEXT("Demo: %.0f kn of wind, the ship carries %s"), GetWind().GetParams().SpeedKnots,
					UTF8_TO_TCHAR(Sailing::ShipSailPlan(Plan).Name));
			}
		}
		// docs/demo-shoal-guard/ (sailing-feedback #31): left alone the demo beats until it meets the shore upwind and sits
		// there aground; its lookout reads the chart ahead and bears away while the water upwind is shallow.
		const ASailingGameMode* GuardGM = bDemoGuard ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
		if (GuardGM && GuardGM->GetLake().IsLoaded())
		{
			DemoGuard.Terrain = &GuardGM->GetLake().Terrain;
			DemoGuard.Obstacles = &GuardGM->GetLake().Obstacles;
			DemoGuard.Draft = Boat.GetConfig().Draft;
			// A foiler covers a lake's width in a few minutes (16 kn and up): her lookout starts at 15 s, not the held angle's
			// minute, and reads 800 m ahead, so she turns while she is well off the shore and its lee (a bank's trees take the
			// wind for hundreds of metres, and a moth flying out of the wind falls over).
			if (Boat.GetConfig().HasLiftingFoils())
			{
				DemoGuard.StartAfterSeconds = FMath::Min(DemoGuard.StartAfterSeconds, 15.0);
				DemoGuard.MaxLookM = FMath::Max(DemoGuard.MaxLookM, 800.0);
				// (and never under 300 m: slow after a capsize, she looked 150 m ahead and sailed onto a bank as she got going)
				DemoGuard.MinLookM = FMath::Max(DemoGuard.MinLookM, 300.0);
				// A bear-away's course is chosen again with 400 m of clear water left, not 60: at 10 m/s that was 6 s from the bank
				// (the PC soak's second minute on the bank; a course sweep on the chart with her capsizes' slow spells: 8 of 10
				// westerlies kept over 4 m with 400, 3 of 10 with 60).
				DemoGuard.RepickM = FMath::Max(DemoGuard.RepickM, 400.0);
			}
			DemoGuard.MastClearM = Boat.GetConfig().MastheadZ + 2.0;
			const Vec3 O = Boat.OriginPosition();
			double FromRad = 0.0, Factor = 1.0;
			{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnDemoWind); GetWind().ReadableAt(O.X, O.Y, T, FromRad, Factor); }
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnDemoGuard); // (its check, index, course and escape inside: Sailing_Phys_DemoGuard*)
			DemoPilot.TargetTWADeg = DemoGuard.Update(T, O.X, O.Y, FromRad, Boat.GetTelemetry().BoatSpeed, DemoBaseTwa, bDemoTacks);
			if (DemoGuard.Avoidances() != DemoGuardLogged)
			{
				DemoGuardLogged = DemoGuard.Avoidances();
				UE_LOG(LogSailing, Log, TEXT("Demo: shallow water ahead at %.0f N %.0f E (t %.0f s), bearing away to TWA %.0f"), O.X, O.Y, T, DemoGuard.AvoidTwaDeg());
			}
		}
		// docs/demo-irons/: after an irons recovery her helm builds way on a reach before heading up to the leg's angle, on the
		// tack she is on (a forced tack while she was stuck waits until she is moving).
		if (FDemoIrons::AppliesTo(Boat.GetConfig()))
		{
			DemoPilot.TargetTWADeg = DemoIrons.TargetTwaDeg(Boat, DemoPilot.TargetTWADeg, GetWind().GetParams().SpeedKnots);
		}
		// The run guard: off dead downwind by the gusts' margin (docs/hobie-run/); -SailingNoRunGuard compares without it.
		static SailingArgs::FCachedFlag NoRunGuardArg(TEXT("SailingNoRunGuard"));
		DemoPilot.Wind = NoRunGuardArg.Get() ? nullptr : &GetWind();
		{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnDemoHelm); Controls.Tiller = DemoPilot.Update(Boat); }
		// docs/frigate-gripe/ (sailing-feedback #39): a square-rigger gripes in the gusts under a press of sail (the PC's frigate
		// at -SailingHoldTWA=70 went astern, -0.2 kn in 22 kn and -1.1 in 30); with the helm hard up and still coming into the
		// wind, the crew brail the spanker and clew up the mizzen until she steers again.
		if (Boat.GetConfig().HasSquareRig() && !bHeldByUI)
		{
			// On the boat's clock: a held world (photo mode) does not count toward a gripe.
			const double GripeNow = Boat.GetState().Time;
			const double GripeDt = DemoGripeTime >= 0.0 ? FMath::Clamp(GripeNow - DemoGripeTime, 0.0, 0.5) : 0.0;
			DemoGripeTime = GripeNow;
			if (GripeDt > 0.0) DemoGripe.Update(Boat, DemoPilot.TargetTWADeg, DemoPilot.MaxTiller, GripeDt, Controls);
			if (DemoGripe.Eases() != DemoGripeLogged)
			{
				DemoGripeLogged = DemoGripe.Eases();
				const Vec3 O = Boat.OriginPosition();
				UE_LOG(LogSailing, Log, TEXT("Demo: griping at %.0f N %.0f E (t %.0f s, TWA %.0f, %.1f kn): spanker brailed, mizzen clewed up (%d)"), O.X, O.Y,
					Boat.GetState().Time, Boat.GetTelemetry().TrueWindAngle * kRadToDeg, Boat.GetTelemetry().ForwardSpeed / kKnot, DemoGripeLogged);
			}
		}
		if (CrudeTackAt >= 0.0 && T >= CrudeTackAt)
		{
			// A beginner's tack: the tiller hard over toward the boom (bow toward the wind), then let go.
			if (CrudeTackSign == 0) CrudeTackSign = Boat.GetTelemetry().TrueWindAngle >= 0.0 ? 1 : -1;
			Controls.Tiller = T < CrudeTackAt + 4.0 ? double(CrudeTackSign) : 0.0;
		}
		if (T > 5.0) RunMaxHeelDeg = FMath::Max(RunMaxHeelDeg, FMath::Abs(Boat.GetTelemetry().Heel) * kRadToDeg);
		if (bDemoTacks && !FParse::Param(SailingArgs::Dev(), TEXT("SailingTackMovie")))
		{
			CameraYaw = SailingAngles::WrapDegrees(CameraYaw + 4.f * DeltaSeconds);
		}
		ApplyChaseRotation();
	}
	SAILING_TRACE_END(PawnDemoPilot);
	SAILING_TRACE_BEGIN(PawnShipHelm);
	if (!bTrafficBoat && !bGhost) UpdateShipManoeuvre();
	if (bShipHelmsman && !bDemo && !ShipHandling.IsActive())
	{
		// docs/ship-walk/: while you walk her decks (or told him to take her), her helmsman holds the wind angle she had when
		// you left the wheel, a point up or down as you order (docs/ship-orders/).
		WalkPilot.Wind = &GetWind();
		Controls.Tiller = WalkPilot.Update(Boat);
	}

	SAILING_TRACE_END(PawnShipHelm);

	const FWindField& Wind = GetWind();
	const ASailingGameMode* GameMode = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FWaveField* Waves = GameMode ? &GameMode->GetWaves() : nullptr;
	const bool bSimple = USailingSettings::Get()->UseSimpleControls();
	if (GameMode)
	{
		// The tidal current where the boat is (it changes over minutes and kilometers, so once a frame is plenty).
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnWaterCurrent);
		const Vec3 O = Boat.OriginPosition();
		Boat.SetWaterCurrent(GameMode->GetCurrentAt(O.X, O.Y));
	}
	if (ShowroomStage != EShowroomStage::None && !bTrafficBoat)
	{
		// The showroom: she sails on (her speed and forces as ever) but is put back on her spot each frame, so she never
		// sails away during a long stay on the menu.
		const Vec3 O = Boat.OriginPosition();
		Vec3& P = Boat.GetMutableState().Position;
		P.X += ShowroomSpot.X - O.X;
		P.Y += ShowroomSpot.Y - O.Y;
	}
	// Online readiness (rule 3): the boat steps until it reaches the world clock, so every boat (and a second player's)
	// is on the same instant. Graphics G4: the front end and the loading screen hold the boat where it is while the world
	// keeps moving: its time is carried along with the clock instead. A boat more than a second off the clock (spawned,
	// reset or held) joins it where it is. Without a game mode (a bare test world) the boat keeps its own steps.
	SAILING_TRACE_BEGIN(PawnClock);
	int32 Steps = 0;
	if (ASailingGameMode* ClockMode = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		ClockMode->AdvanceClock(DeltaSeconds);
		const double Behind = ClockMode->GetSimTime() - Boat.GetState().Time;
		const bool bStill = bHeldByUI && !bTrafficBoat && ShowroomStage == EShowroomStage::None;
		if (bStill || FMath::Abs(Behind) > 1.0)
		{
			Boat.GetMutableState().Time = ClockMode->GetSimTime();
			PoseBeforeLast.bValid = false;   // joined the clock where she is: nothing to draw her from
		}
		else Steps = FMath::Clamp(FMath::RoundToInt32(Behind / Stepper.GetStepDt()), 0, 12);
	}
	else if (!(bHeldByUI && !bTrafficBoat && ShowroomStage == EShowroomStage::None))
	{
		Steps = Stepper.Advance(DeltaSeconds);
	}
	if (ShowroomStage != EShowroomStage::None && !bTrafficBoat)
	{
		// The showroom's helm holds a close reach on her side, whatever the wind does.
		ShowroomPilot.TargetTWADeg = 70.0 * ShowroomSide;
		Controls.Tiller = ShowroomPilot.Update(Boat);
	}
	SAILING_TRACE_END(PawnClock);
	SAILING_TRACE_BEGIN(PawnStepJob); // the job's inputs and the crew stations
	// Stowed in her slip (covered and furled, as drawn), the sails give no force (docs/dock-look/).
	if (IsAtGuestPier())
	{
		Controls.bSpinnaker = false;
		if (const auto* DockMode = GetWorld()->GetAuthGameMode<ASailingGameMode>())
			for (auto& Line : Boat.GetMooringLines()) Line.Anchor.Z = 1.28 + DockMode->GetLake().Terrain.GetLevelBelowPool();
	}
	if (bVoyagePilot) SteerVoyage();
	if (IsAtAnchor() || IsAtGuestPier()) Controls.Throttle = Controls.ThrottleSplit = 0.0;
	// A session tank on the island passage. Charge only powered physics
	// steps, never paused time or a night at the dock.
	if (bPassageFuel)
	{
		Tank.Run(Controls.Throttle, Controls.ThrottleSplit, Steps * Stepper.GetStepDt());
		if (Tank.Remaining <= 0.) Controls.Throttle = Controls.ThrottleSplit = 0.;
	}
	if (HoistAfterCastOff.bPending)
	{
		const FVector2D At = GetMapPosition();
		if (HoistAfterCastOff.Update(At.X, At.Y, Boat.GetTelemetry().TrueWindAngle, FHoistAfterCastOff::ClearMeters))
		{
			StatusMessage = TEXT("Clear of the dock: sails up");
			StatusUntil = Boat.GetState().Time + 3.0;
		}
	}
	Controls.bSailsDown = IsAtAnchor() || IsAtGuestPier() || (bSailsStowed && StowedDress && IsTiedUp()) || HoistAfterCastOff.bPending;
	// Perf 1: the steps run on a task when they can (BoatPhysicsTask.h); the join tick (TG_PostPhysics) does the rest.
	FBoatStepJob Job;
	Job.Boat = &Boat;
	Job.Controls = &Controls;
	Job.Trim = &TrimAssist;
	Job.Wind = &Wind;
	Job.Waves = Waves;
	Job.Steps = Steps;
	Job.StepDt = Stepper.GetStepDt();
	Job.BeforeLast = &PoseBeforeLast;
	Job.bTrimAssist = EasyAssists.bEnabled || USailingSettings::Get()->bTrimAssist; // IsTrimAssistActive, step by step
	Job.LastManualTrimTime = LastManualTrimTime;
	Job.LastManualHikeTime = LastManualHikeTime;
	if (ShowroomStage != EShowroomStage::None && !bTrafficBoat)
	{
		Job.bTrimAssist = true; // the showroom trims her sails (the player's hands are on the menus)
		Job.LastManualTrimTime = -1e9;
	}
	Job.TrimIdleSeconds = EasyAssists.bEnabled ? EasyAssists.TrimIdleSeconds : kTrimAssistIdleSeconds;
	Job.bSimple = bSimple;
	Job.Easy = &EasyAssists;
	Job.EasyHelm = &EasyHelm;
	Job.DemoIrons = bDemo && !bTrafficBoat && !bGhost && FDemoIrons::AppliesTo(Boat.GetConfig()) ? &DemoIrons : nullptr;
	if (!bTrafficBoat && !bGhost && Boat.GetConfig().HasSquareRig()) Job.Handling = &ShipHandling;
	UpdateStations(Job.StationInput);
	if (Stations.IsActive())
	{
		Job.Stations = &Stations;
		if (Steps > 0) { GrindTaps = 0; bTravellerDumpPressed = false; } // handed to this frame's steps
	}
	SAILING_TRACE_END(PawnStepJob);
	{
		SAILING_PERF_SCOPE(BoatPhysics);
		if (PhysicsTask.Start(this, PhysicsJoinTick, Job)) return;
	}
	NamedTick.End(); // (the after-physics part carries its own name)
	TickAfterPhysics(DeltaSeconds);
}

void ASailboatPawn::RegisterActorTickFunctions(bool bRegister)
{
	Super::RegisterActorTickFunctions(bRegister);
	FBoatPhysicsTask::RegisterJoin(this, PhysicsJoinTick, bRegister);
}

void ASailboatPawn::TraceBoatState()
{
	static SailingArgs::FCachedFlag TraceArg(TEXT("SailingTraceBoat"));
	const FBoatState& St = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const Vec3 O = Boat.OriginPosition();
	const bool bFinite = FMath::IsFinite(O.X) && FMath::IsFinite(O.Y) && FMath::IsFinite(O.Z) && FMath::IsFinite(St.Velocity.X)
		&& FMath::IsFinite(St.Velocity.Y) && FMath::IsFinite(St.Velocity.Z) && FMath::IsFinite(St.AngularVelocity.Z);
	const bool bDiverged = !bFinite || St.Velocity.Length() > 100.0 || St.AngularVelocity.Length() > 50.0;
	double Every = 0.0;
	const bool bTrace = TraceArg.Get() && FParse::Value(SailingArgs::Dev(), TEXT("SailingTraceBoat="), Every) && Every > 0.0;
	if (!(bDiverged && !bBoatDivergedLogged) && !(bTrace && St.Time >= NextBoatTraceAt)) return;
	if (bTrace) NextBoatTraceAt = St.Time + Every;
	const FString Line = FString::Printf(TEXT("t %.2f: at %.2f, %.2f, %.2f; vel %.3f, %.3f, %.3f m/s; spin %.3f, %.3f, %.3f rad/s; heading %.1f, heel %.1f, tilt %.1f deg; TWA %.1f; ")
		TEXT("tiller %.2f, main %.2f, jib %.2f, board %.2f, hike %.2f, aft %.2f, back jib %d; easy %d (recovering %d); contact %d, aground %d, depth %.2f m"),
		St.Time, O.X, O.Y, O.Z, St.Velocity.X, St.Velocity.Y, St.Velocity.Z, St.AngularVelocity.X, St.AngularVelocity.Y, St.AngularVelocity.Z,
		FMath::RadiansToDegrees(T.Heading), FMath::RadiansToDegrees(T.Heel), FMath::RadiansToDegrees(St.Orientation.Tilt()), FMath::RadiansToDegrees(T.TrueWindAngle),
		Controls.Tiller, Controls.MainSheet, Controls.JibSheet, Controls.Board, Controls.Hike, Controls.CrewAft, int32(Controls.bBackJib),
		int32(EasyAssists.bEnabled), int32(EasyHelm.IsRecovering()), int32(T.bCollision), int32(T.bAground), T.DepthUnderKeel);
	if (bDiverged && !bBoatDivergedLogged)
	{
		bBoatDivergedLogged = true;
		SAIL_LOG(Warning, TEXT("Boat state diverged (%hs): %s"), Boat.GetConfig().Name, *Line);
	}
	else SAIL_LOG(Display, TEXT("Boat trace: %s"), *Line);
}

void ASailboatPawn::TickAfterPhysics(float DeltaSeconds)
{
	SailingPerf::FTraceScope NamedTick(TraceTickName(true)); // docs/frame-pacing/: trace-only, as in Tick
	if (PhysicsTask.IsPending()) { SAILING_PERF_SCOPE(BoatPhysics); PhysicsTask.Wait(); }
	SAILING_TRACE_BEGIN(PawnRun);
	if (!bTrafficBoat && !bGhost) TraceBoatState();
	const ASailingGameMode* GameMode = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!bTrafficBoat && !bGhost) UpdateRun(DeltaSeconds);
	SAILING_TRACE_END(PawnRun);
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnTransform); ApplyStateToTransform(true); }
	UpdateRigVisuals(DeltaSeconds);
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnShipOutside); UpdateShipOutside(DeltaSeconds); }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnShipRig); UpdateShipRig(DeltaSeconds); }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnShipFrames); UpdateShipFrames(DeltaSeconds); }
	if (IsCaptureMode() && !bTrafficBoat) { SAILING_PERF_SCOPE(BoatCapture); UpdateCapture(DeltaSeconds); }

	if (Water)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnWakeHandOff);
		const FBoatTelemetry& T = Boat.GetTelemetry();
		const Vec3 O = Boat.OriginPosition();
		Water->SetBoatForWake(FVector2D(O.X, O.Y), T.Heading, T.BoatSpeed, T.Heel);
	}
	{ SAILING_PERF_SCOPE(BoatSound); UpdateSound(DeltaSeconds); }
	SAILING_TRACE_BEGIN(PawnCameras); // walk, cockpit and mounted cameras, deck streaming, below-deck adapt, buffet
	if (bCockpit && CanWalk() && !bTrafficBoat && (bWalking || HelmOnWalkMap()))
	{
		// A ship (docs/ship-walk/): her helm view is you at the wheel, and On deck walks you about her. A yacht's helm view
		// is her own cockpit view (below), and On deck walks.
		UpdateWalk(DeltaSeconds);
		UpdateWalkCamera(DeltaSeconds);
	}
	else if (bCockpit) UpdateCockpitCamera(DeltaSeconds);
	else if (IsMountedView()) UpdateMountedCamera(DeltaSeconds);
	if (!bTrafficBoat && !bGhost)
	{
		ApplyWalkAt();
		UpdateDeckStreaming();
		UpdateBelowAdapt(DeltaSeconds);
	}
	if (!bTrafficBoat && !bGhost) UpdateCameraBuffet(DeltaSeconds);
	SAILING_TRACE_END(PawnCameras);
	SAILING_PERF_SCOPE(BoatLearning); // the rest of the tick
	SAILING_TRACE_BEGIN(PawnDrills);

	// Drills: follow the boat and the crew's actions.
	const FBoatTelemetry& Tel = Boat.GetTelemetry();
	// (#604: touches while tied up, the boat working against her own dock, and just cast off are not counted or graded)
	{
		const Vec3 Here = Boat.OriginPosition();
		// (on the boat's clock: the physics time that passed, not the frame's)
		const double Now = Boat.GetState().Time;
		const double ContactDt = FMath::Clamp(Now - LastContactClock, 0.0, 1.0);
		LastContactClock = Now;
		DrillContacts.Update(Tel.bCollision, IsTiedUp(), Tel.BoatSpeed / kKnot, FVector2D(Here.X, Here.Y), ContactDt);
		DrillCollisions = DrillContacts.Collisions;
		MaxContactKnots = DrillContacts.MaxKnots;
	}
	if (DrillRunner.IsActive())
	{
		FDrillContext Ctx;
		Ctx.bTiedUp = IsTiedUp();
		Ctx.bBackJib = Controls.bBackJib;
		Ctx.MaxContactSpeed = MaxContactKnots;
		bDrillEasy |= EasyAssists.bEnabled;
		if (!DevFinishOutcome.IsEmpty()) { DrillRunner.Finish(DevFinishOutcome); DevFinishOutcome.Reset(); }
		else
		{
			// The lesson's time starts at the first frame she can be sailed (the loading screen and briefing hold her and add nothing), then runs as before.
			static SailingArgs::FCachedFlag ClassicDrillClockArg(TEXT("SailingClassicDrillClock"));
			const bool bClockHeld = bHeldByUI && !bTrafficBoat && !ClassicDrillClockArg.Get();
			const bool bClockWasStarted = DrillRunner.IsClockStarted();
			DrillRunner.Update(Boat, Ctx, DrillRunner.ClockStep(bClockHeld, DeltaSeconds));
			if (!bClockWasStarted && DrillRunner.IsClockStarted() && !bTrafficBoat && !bGhost)
				SAIL_LOG(Display, TEXT("Drill: %s clock started at the first free frame, %.2f s on the clock, boat time %.1f s"), DrillName(DrillRunner.GetDrill()), DrillRunner.GetElapsed(), Boat.GetState().Time);
		}
		// Graphics G4: a passed drill is remembered for the front end ("6 drills, N passed").
		if (DrillRunner.IsComplete() && !bTrafficBoat && !bGhost)
		{
			USailSessionSave* Save = USailSessionSave::Get();
			const int32 Index = int32(DrillRunner.GetDrill()) - 1;
			if (Index >= 0 && !Save->DrillsPassed.Contains(Index)) Save->DrillsPassed.Add(Index);
			// Career 1: the lesson's medal, from the runner and what the boat counted (rule 8), then the save.
			if (!bDrillGraded)
			{
				bDrillGraded = true;
				SAIL_LOG(Display, TEXT("Drill: %s finished, %s in %.0f s, %d contacts (hardest %.1f kn), %d infractions%s"), DrillName(DrillRunner.GetDrill()),
					*DrillRunner.GetOutcome(), DrillRunner.GetElapsed(), DrillCollisions, MaxContactKnots, DrillInfractions, bDrillEasy ? TEXT(", Easy") : TEXT(""));
				CareerAward = SailCareer::RecordRun(MakeCareerRun(DrillRunner, MaxContactKnots, DrillCollisions, DrillInfractions,
					FSailSave::WorldId(USailingSettings::Get()->World), FSailSave::BoatId(int32(Boat.GetConfig().Type)), bDrillEasy));
				if (CareerAward.IsValid()) AddLogEvent(FString::Printf(TEXT("Lesson: %s, %s medal (%d:%02d)"), DrillName(DrillRunner.GetDrill()),
					*FCareerContent::MedalName(CareerAward.Medal), int32(CareerAward.Seconds) / 60, int32(CareerAward.Seconds) % 60));
			}
			Save->Commit();
		}
	}
	SAILING_TRACE_END(PawnDrills);
	SAILING_TRACE_BEGIN(PawnSceneAndLearning);
	// Prologue step 1: the scripted scene follows this boat (the game mode owns it and judges it on the sim clock). The
	// crew-action button answers the call that asks for an action; step 2: the station merge reports the station and the
	// controls the player worked (UpdateStations).
	if (!bTrafficBoat && !bGhost)
	{
		if (ASailingGameMode* SceneGM = GetWorld()->GetAuthGameMode<ASailingGameMode>(); SceneGM && SceneGM->GetScene())
		{
			const Sailing::FScriptedScene& Scene = *SceneGM->GetScene();
			Sailing::FSceneInput In;
			In.Controls = Controls;
			In.Station = Stations.IsActive() ? Sailing::CrewStationName(Stations.GetStation()) : "helm";
			In.Worked = Stations.TakeWorked();
			const Sailing::FSceneStep* Step = Scene.GetStep();
			if (bCrewActionPressed && Step && Scene.GetPhase() == Sailing::FScriptedScene::EPhase::Calling && Step->Expect.Type == Sailing::ESceneExpect::Action)
			{
				In.Actions.push_back(Step->Expect.Action);
			}
			bCrewActionPressed = false;
			SceneGM->UpdateScene(Boat, In);
		}
	}
	UpdateDrillVisuals();
	if (!bTrafficBoat && !bGhost) UpdateLearning();
	SAILING_TRACE_END(PawnSceneAndLearning);
	SAILING_TRACE_BEGIN(PawnDevArgs);

	// Screenshots and the gate: -SailingChart=<m per pixel> opens the chart, -SailingPlotFix takes three bearings.
	if (!bChartArgsApplied && Boat.GetState().Time > 2.0 && GameMode)
	{
		bChartArgsApplied = true;
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingPlotFix")))
		{
			// The three nearest charted aids within 3 nm that spread around the horizon.
			const FVector2D Me = GetMapPosition();
			TArray<const FNavaid*> Aids;
			for (const FNavaid& N : GameMode->GetLake().Navaids) if (FVector2D::Distance(Me, FVector2D(N.X, N.Y)) < 5556.0) Aids.Add(&N);
			Aids.Sort([&](const FNavaid& A, const FNavaid& B) { return FVector2D::Distance(Me, FVector2D(A.X, A.Y)) < FVector2D::Distance(Me, FVector2D(B.X, B.Y)); });
			TArray<double> Taken;
			for (const FNavaid* N : Aids)
			{
				const double Brg = SailingNav::BearingDeg(Me, FVector2D(N->X, N->Y));
				bool bSpread = true;
				for (double T : Taken) { const double Cut = FMath::Abs(FMath::Fmod(Brg - T + 360.0, 180.0)); if (Cut < 40.0 || Cut > 140.0) bSpread = false; }
				if (!bSpread) continue;
				Taken.Add(Brg);
				RecordBearing(N->Name, FVector2D(N->X, N->Y));
				if (Taken.Num() == 3) break;
			}
		}
		double ChartZoom = 0.0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingChart="), ChartZoom) && GameMode->GetChart().IsLoaded())
		{
			SetChartOpen(true);
			ChartMetersPerPixel = ChartZoom;
			ChartCenter = GetMapPosition();
		}
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingNoGps"))) bShowGps = false;
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingLogOpen"))) bLogOpen = true;
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingKeys"))) { BuildKeyRows(); bKeysOpen = true; KeysMessage = TEXT("Up / Down choose, Enter then press the new key, Backspace restores the default, Esc closes"); }
	}

	// Scripted debrief checks: -SailingGhostAt=<s> resets then sails beside the ghost of the run so far;
	// -SailingWatchAt=<s> starts watching it. Dock stills (docs/dock-look/): -SailingCastOffAt=<s>[,<throttle>] casts off at
	// that sim time and holds the outboard there (-1 full astern .. 1 ahead; -0.4 by default, backing out of the slip).
	{
		static float StayAt = -1.f, GhostAt = -1.f, WatchAt = -1.f, CastOffAt = -1.f, CastOffThrottle = -0.4f;
		static bool bCastOff = false;
		static SailingArgs::FOnce Parsed;
		if (Parsed.Take())
		{
			StayAt = GhostAt = WatchAt = CastOffAt = -1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingStayAt="), StayAt);
			CastOffThrottle = -0.4f;
			bCastOff = false;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingGhostAt="), GhostAt);
			FParse::Value(SailingArgs::Dev(), TEXT("SailingWatchAt="), WatchAt);
			FString CastOffArg, AtStr, ThrottleStr;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCastOffAt="), CastOffArg, false))
			{
				if (!CastOffArg.Split(TEXT(","), &AtStr, &ThrottleStr)) AtStr = CastOffArg;
				CastOffAt = FCString::Atof(*AtStr);
				if (!ThrottleStr.IsEmpty()) CastOffThrottle = FMath::Clamp(FCString::Atof(*ThrottleStr), -1.f, 1.f);
			}
		}
		if (StayAt > 0.f && Boat.GetState().Time >= StayAt && IsAtGuestPier())
		{
			StayAt = -1.f;
			MarinaStay();
			if (StayPending()) MarinaStay();
		}
		if (CastOffAt > 0.f && Boat.GetState().Time >= CastOffAt)
		{
			CastOffAt = -1.f;
			if (IsTiedUp()) ToggleDockLines();
			bCastOff = true;
		}
		if (bCastOff) Controls.Throttle = CastOffThrottle;
		if (GhostAt > 0.f && Boat.GetState().Time >= GhostAt)
		{
			GhostAt = -1.f;
			ResetBoat();
			bGhostOn = !LastRun.IsEmpty();
			// Start 15 m to port of the ghost; on the same autopilot course she would sail exactly inside it.
			Sailing::FBoatState& S = Boat.GetMutableState();
			S.Position = S.Position + S.Orientation.Rotate(Sailing::Vec3(0.0, -15.0, 0.0));
		}
		if (WatchAt > 0.f && Boat.GetState().Time >= WatchAt)
		{
			WatchAt = -1.f;
			BeginRun(TEXT("Sail"));
			if (!LastRun.IsEmpty()) { SetWatching(true); WatchTime = 0.5 * LastRun.Duration(); }
		}
	}

	SAILING_TRACE_END(PawnDevArgs);

	// Dead reckoning on the compass heading and the log (speed through the water).
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnPlot);
		const FGeoAnchor& A = Boat.GetPassageAnchor();
		const FGridMetric Metric = A.bValid ? A.MetricAt(A.ToLatLon({ Plot.Dr.X, Plot.Dr.Y })) : FGridMetric{};
		Plot.Advance(GetHeadingTrueDeg() - FMath::RadiansToDegrees(Metric.ConvergenceRad),
			Tel.SpeedThroughWater * Metric.Scale, DeltaSeconds, Boat.GetState().Time);
	}
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnNavLights); UpdateNavLights(); }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnLogbook); UpdateLogbook(DeltaSeconds); }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnRecording); Recording.Record(Boat); }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_PawnGhost); UpdateGhost(DeltaSeconds); }
}

Sailing::FBoatModel* ASailboatPawn::InitTraffic(int32 Type, double X, double Y, double HeadingRad)
{
	SetBoat(Type);
	const double Time = Boat.GetState().Time;
	Boat.Reset(X, Y, HeadingRad, 2.0);
	Boat.GetMutableState().Time = Time;
	ApplyStateToTransform();
	return &Boat;
}

void ASailboatPawn::PoseForDisplay(double X, double Y, double Z, double HeadingRad)
{
	const double Time = Boat.GetState().Time;
	Boat.Reset(X, Y, HeadingRad, 0.0);
	TrimAssist.PlayerTrimmedMain(); // re-placed: the player's held ease goes (feedback #23)
	Boat.GetMutableState().Time = Time;
	Boat.GetMutableState().Velocity = Vec3();
	Boat.GetMutableState().Position.Z += Z - Boat.OriginPosition().Z;
	ApplyStateToTransform();
}

void ASailboatPawn::SetHorn(float Level, float Hz)
{
	if (!Synth) return;
	Synth->Params.HornLevel.store(Level);
	Synth->Params.HornHz.store(Hz);
}

bool ASailboatPawn::IsMotoring() const
{
	return !Boat.GetConfig().Engines.empty() && FMath::Abs(Controls.Throttle) > 0.02;
}

void ASailboatPawn::SetChartOpen(bool bOpen)
{
	bChartOpen = bOpen;
	// The chart covers the screen: skip drawing the world under it (the boat keeps sailing).
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport()) Viewport->bDisableWorldRendering = bOpen;
}

bool ASailboatPawn::HasChart() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM && GM->GetChart().Triangles.Num() > 0;
}

void ASailboatPawn::SetChartShownByMenu(bool bShow)
{
	if (!bShow)
	{
		if (bChartOpen) SetChartOpen(false);
		return;
	}
	if (!HasChart()) return;
	SetChartOpen(true);
	ChartCenter = bShowGps ? GetMapPosition() : Plot.Dr;
}

void ASailboatPawn::DragChart(const FVector2D& ScreenPixels)
{
	// The chart draws east to the right and north up (ASailingHUD::DrawChart's ToScreen): dragging the paper right shows
	// what lies to the west, dragging it down what lies to the north.
	ChartCenter += FVector2D(ScreenPixels.Y, -ScreenPixels.X) * ChartMetersPerPixel;
}

void ASailboatPawn::ZoomChart(float Notches)
{
	ChartMetersPerPixel = FMath::Clamp(ChartMetersPerPixel * FMath::Pow(0.8, double(Notches)), 0.5, 900.0);
}

void ASailboatPawn::ChartCommand(FName Action)
{
	if (Action == TEXT("Gps"))
	{
		bShowGps = !bShowGps;
		StatusMessage = bShowGps ? TEXT("GPS on: the chart shows where you are") : TEXT("GPS off: navigate by bearings and dead reckoning");
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("ClearPlot"))
	{
		Plot.Start(GetMapPosition(), Boat.GetState().Time);
		StatusMessage = TEXT("Plot cleared: dead reckoning from here");
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("ChartCentre"))
	{
		ChartCenter = bShowGps ? GetMapPosition() : Plot.Dr;
	}
}

FVector2D ASailboatPawn::GetMapPosition() const
{
	const Vec3 O = Boat.OriginPosition();
	return FVector2D(O.X, O.Y);
}

double ASailboatPawn::GetConvergenceDeg() const
{
	const FGeoAnchor& A = Boat.GetPassageAnchor();
	if (!A.bValid) return 0.0;
	const FVector2D P = GetMapPosition();
	return FMath::RadiansToDegrees(A.MetricAt(A.ToLatLon({ P.X, P.Y })).ConvergenceRad);
}

double ASailboatPawn::GetHeadingTrueDeg() const
{
	return SailingNav::NormalizeDeg(GetHeadingGridDeg() + GetConvergenceDeg());
}

double ASailboatPawn::GetHeadingGridDeg() const
{
	return SailingNav::NormalizeDeg(FMath::RadiansToDegrees(Boat.GetState().Orientation.Heading()));
}

void ASailboatPawn::SetCoachWhy(bool bOpen)
{
	if (bOpen == bCoachWhy) return;
	bCoachWhy = bOpen;
	if (bOpen)
	{
		// Bean, Dec 2 2026: the why pauses the game in lessons and free sail, never in a race.
		const ATrafficManager* TM = ATrafficManager::Find(GetWorld());
		const bool bRacing = TM && TM->GetRace() != nullptr;
		if (!bRacing && !UGameplayStatics::IsGamePaused(this))
		{
			UGameplayStatics::SetGamePaused(this, true);
			bPausedForWhy = true;
		}
	}
	else if (bPausedForWhy)
	{
		bPausedForWhy = false;
		UGameplayStatics::SetGamePaused(this, false);
	}
}

void ASailboatPawn::GlanceAtWrist()
{
	const double Now = FPlatformTime::Seconds();
	if (WristUpAt >= 0.0 && Now < WristDownAt - 0.3) { WristDownAt = Now + 0.3; return; }   // up: put it down
	WristUpAt = Now;
	WristDownAt = Now + WristHoldSeconds;
}

float ASailboatPawn::WristAlpha() const
{
	static SailingArgs::FCachedFlag WristArg(TEXT("SailingWrist"));
	if (WristArg.Get()) return 1.f;
	if (WristUpAt < 0.0) return 0.f;
	const double Now = FPlatformTime::Seconds();
	return float(FMath::Clamp(FMath::Min((Now - WristUpAt) / 0.2, (WristDownAt - Now) / 0.3), 0.0, 1.0));
}

bool ASailboatPawn::TakeBearing()
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const double Now = Boat.GetState().Time;
	StatusUntil = Now + 4.0;
	if (!GM || GM->GetLake().Navaids.Num() == 0)
	{
		StatusMessage = TEXT("Nothing charted to take a bearing on here");
		return false;
	}
	// Sight along the camera: the charted object nearest the line of sight within 6 degrees, in sight range.
	const FLakeData& Lake = GM->GetLake();
	const FVector2D Me = GetMapPosition();
	const double Sight = SailingNav::NormalizeDeg(Camera->GetComponentRotation().Yaw);
	const bool bDark = GM->IsDark();
	const double Visibility = FMath::Min(GM->GetWeatherState().VisibilityKm * 1000.0, 15000.0);
	FString BestName;
	FVector2D BestPos;
	double BestError = 6.0;
	auto Consider = [&](const FString& Name, const FVector2D& Pos, double Range)
	{
		const double Dist = FVector2D::Distance(Me, Pos);
		if (Dist > FMath::Min(Range, Visibility) || Dist < 20.0) return;
		const double Error = FMath::Abs(SailingAngles::WrapDegrees(SailingNav::BearingDeg(Me, Pos) - Sight));
		if (Error < BestError) { BestError = Error; BestName = Name; BestPos = Pos; }
	};
	for (const FNavaid& N : Lake.Navaids)
	{
		// By day, aids are seen to a few miles; at night only the lights, out to their range.
		const double Range = bDark ? (N.bLit ? (N.Light.RangeNm > 0.0 ? N.Light.RangeNm : 3.0) * SailingNav::MetersPerNauticalMile : 0.0) : 3.0 * SailingNav::MetersPerNauticalMile;
		Consider(N.Name.IsEmpty() ? FString(TEXT("Aid")) : SailingChart::PlaceName(N.Name), FVector2D(N.X, N.Y), Range);
	}
	if (!bDark)
	{
		for (const FLandmark& L : Lake.Landmarks)
		{
			Consider(L.Name.IsEmpty() ? FString(TEXT("Landmark")) : SailingChart::PlaceName(L.Name), FVector2D(L.X, L.Y), (L.bConspicuous ? 8.0 : 4.0) * SailingNav::MetersPerNauticalMile);
		}
	}
	if (BestName.IsEmpty())
	{
		StatusMessage = TEXT("No charted mark in your line of sight: turn the camera onto a buoy, beacon, light or landmark and press U");
		return false;
	}
	return RecordBearing(BestName, BestPos);
}

bool ASailboatPawn::RecordBearing(const FString& Name, const FVector2D& Object)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const double Variation = GM ? GM->GetLake().VariationDeg : 0.0;
	const FVector2D Me = GetMapPosition();
	const double Now = Boat.GetState().Time;
	// The hand-bearing compass reads magnetic; on Realistic it carries the usual degree or two of error.
	const double Convergence = GetConvergenceDeg();
	double Magnetic = SailingNav::TrueToMagnetic(SailingNav::BearingDeg(Me, Object) + Convergence, Variation);
	if (USailingSettings::Get()->Difficulty == ESailingDifficulty::Realistic)
	{
		Magnetic += (FMath::FRand() + FMath::FRand() + FMath::FRand() - 1.5) * 2.0;
	}
	SailingNav::FBearing B;
	B.ConvergenceDeg = Convergence;
	B.ObjectName = Name;
	B.Object = Object;
	B.MagneticDeg = SailingNav::NormalizeDeg(FMath::RoundToDouble(Magnetic));
	B.Time = Now;
	const bool bFix = Plot.AddBearing(B, Variation);
	if (bFix) AddLogEvent(FString::Printf(TEXT("Fix by bearings (last on %s, %03.0f M); cocked hat %.0f m"), *Name, B.MagneticDeg, Plot.FixSpread));
	StatusMessage = FString::Printf(TEXT("Bearing %03.0f M on %s%s"), B.MagneticDeg, *Name,
		bFix ? *FString::Printf(TEXT(": fix plotted (%s from the GPS position)"), *SailingNav::FormatDistance(FVector2D::Distance(Plot.Fix, Me)))
			: TEXT(" (take another at least 30 degrees away for a fix)"));
	StatusUntil = Now + 4.0;
	return true;
}

FLogEntry ASailboatPawn::MakeLogEntry(const TCHAR* Kind, const FString& Remarks) const
{
	FLogEntry E;
	E.Kind = Kind;
	E.Remarks = Remarks;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const FVector2D P = GetMapPosition();
	if (GM)
	{
		E.UnixTime = GM->GetUnixTime();
		const int32 Minutes = int32(FMath::Fmod(GM->GetLocalHour(), 24.0) * 60.0);
		E.Clock = FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
		// The bake's own transverse Mercator, inverted (docs/geo-anchor): the logbook's position is the chart's.
		const Sailing::FLatLon Geo = SailingNav::LatLonAt(GM->GetLake().Anchor, P);
		E.Latitude = Geo.LatDeg;
		E.Longitude = Geo.LonDeg;
		E.HeadingMagnetic = SailingNav::TrueToMagnetic(GetHeadingTrueDeg(), GM->GetLake().VariationDeg);
		E.WindFromDeg = SailingNav::NormalizeDeg(GM->GetWeatherState().Wind.FromDegrees + GetConvergenceDeg());
		E.WindKnots = T.TrueWindSpeed / kKnot;
		E.SeaMeters = GM->GetWaves().SignificantHeightAt(Boat.OriginPosition().X, Boat.OriginPosition().Y);
	}
	const Vec3 V = Boat.GetState().Velocity;
	E.SpeedKnots = FMath::Sqrt(V.X * V.X + V.Y * V.Y) / kKnot;
	E.CourseTrue = SailingNav::NormalizeDeg(FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)) + GetConvergenceDeg());
	E.LogNm = LogNm;
	return E;
}

namespace
{
	/** Plain words for each command (and its negative direction). */
	FString CommandLabel(FName Action, bool bNegative)
	{
		static const TMap<FString, TPair<FString, FString>> Names = {
			{ TEXT("Tiller"), { TEXT("Steer: bow to starboard"), TEXT("Steer: bow to port") } },
			{ TEXT("MainSheet"), { TEXT("Mainsheet: ease"), TEXT("Mainsheet: trim") } },
			{ TEXT("JibSheet"), { TEXT("Jib sheet: ease"), TEXT("Jib sheet: trim") } },
			{ TEXT("Traveler"), { TEXT("Traveler: to leeward"), TEXT("Traveler: to windward") } },
			{ TEXT("Hike"), { TEXT("Crew: hike out"), TEXT("Crew: move in") } },
			{ TEXT("Vang"), { TEXT("Vang: on"), TEXT("Vang: ease") } },
			{ TEXT("Cunningham"), { TEXT("Cunningham: on"), TEXT("Cunningham: ease") } },
			{ TEXT("Outhaul"), { TEXT("Outhaul: on"), TEXT("Outhaul: ease") } },
			{ TEXT("Backstay"), { TEXT("Backstay: on"), TEXT("Backstay: ease") } },
			{ TEXT("Throttle"), { TEXT("Engine: ahead"), TEXT("Engine: astern") } },
			{ TEXT("ThrottleSplit"), { TEXT("Twin engines: pivot to starboard"), TEXT("Twin engines: pivot to port") } },
			{ TEXT("WingOnWing"), { TEXT("Wing-on-wing"), TEXT("") } }, { TEXT("BackJib"), { TEXT("Back the jib"), TEXT("") } },
			{ TEXT("MarinaStay"), { TEXT("Stay until morning"), TEXT("") } },
			{ TEXT("DockLines"), { TEXT("Dock lines"), TEXT("") } }, { TEXT("Spinnaker"), { TEXT("Spinnaker up / down"), TEXT("") } },
			{ TEXT("Reef"), { TEXT("Reef"), TEXT("") } }, { TEXT("Board"), { TEXT("Board up / down"), TEXT("") } },
			{ TEXT("Righting"), { TEXT("Right a capsized boat"), TEXT("") } }, { TEXT("EngineNeutral"), { TEXT("Engine to neutral"), TEXT("") } },
			{ TEXT("ToggleLearning"), { TEXT("Learning mode"), TEXT("") } }, { TEXT("ToggleDifficulty"), { TEXT("Difficulty"), TEXT("") } },
			{ TEXT("ToggleHud"), { TEXT("Instruments"), TEXT("") } }, { TEXT("Wrist"), { TEXT("Glance at your wrist compass"), TEXT("") } },
			{ TEXT("CoachWhy"), { TEXT("Tips: why (pauses outside a race)"), TEXT("") } }, { TEXT("LastTip"), { TEXT("Tips: show the last tip again"), TEXT("") } },
			{ TEXT("LessonSteps"), { TEXT("Lesson: show all the steps"), TEXT("") } }, { TEXT("ResetBoat"), { TEXT("Reset the boat (hold)"), TEXT("") } },
			{ TEXT("Chart"), { TEXT("Chart"), TEXT("") } }, { TEXT("Bearing"), { TEXT("Take a bearing"), TEXT("") } },
			{ TEXT("Gps"), { TEXT("GPS on the chart"), TEXT("") } }, { TEXT("ClearPlot"), { TEXT("Clear the plot"), TEXT("") } },
			{ TEXT("Logbook"), { TEXT("Ship's log"), TEXT("") } }, { TEXT("Replay"), { TEXT("Watch your last run"), TEXT("") } },
			{ TEXT("Photo"), { TEXT("Photo mode"), TEXT("") } }, { TEXT("PhotoShot"), { TEXT("Take a photo / choose"), TEXT("") } },
			{ TEXT("PhotoForward"), { TEXT("Photo: fly forward"), TEXT("Photo: fly back") } },
			{ TEXT("PhotoRight"), { TEXT("Photo: fly right"), TEXT("Photo: fly left") } },
			{ TEXT("PhotoUpDown"), { TEXT("Photo: fly up"), TEXT("Photo: fly down") } },
			{ TEXT("PhotoRoll"), { TEXT("Photo: tilt right"), TEXT("Photo: tilt left") } }, { TEXT("PhotoRollReset"), { TEXT("Photo: level the camera"), TEXT("") } },
			{ TEXT("PhotoBoost"), { TEXT("Photo: fast (hold)"), TEXT("") } }, { TEXT("PhotoSlow"), { TEXT("Photo: slow (hold)"), TEXT("") } },
			{ TEXT("PhotoSpeed"), { TEXT("Photo: faster"), TEXT("Photo: slower") } }, { TEXT("PhotoToBoat"), { TEXT("Photo: back to the boat"), TEXT("") } },
			{ TEXT("PhotoOrbit"), { TEXT("Photo: orbit the boat / fly"), TEXT("") } }, { TEXT("PhotoHideUI"), { TEXT("Photo: hide the panel and hints"), TEXT("") } },
			{ TEXT("PhotoZoom"), { TEXT("Photo: zoom the lens in"), TEXT("Photo: zoom the lens out") } }, { TEXT("PhotoBack"), { TEXT("Photo: back (the panel, then out)"), TEXT("") } },
			{ TEXT("PhotoRowDown"), { TEXT("Photo panel: next row (closed: slower)"), TEXT("") } }, { TEXT("PhotoRowUp"), { TEXT("Photo panel: previous row (closed: faster)"), TEXT("") } },
			{ TEXT("PhotoValueUp"), { TEXT("Photo panel: more"), TEXT("") } }, { TEXT("PhotoValueDown"), { TEXT("Photo panel: less"), TEXT("") } },
			{ TEXT("PhotoPageNext"), { TEXT("Photo panel: next tab"), TEXT("") } }, { TEXT("PhotoPagePrev"), { TEXT("Photo panel: previous tab"), TEXT("") } },
			{ TEXT("PhotoResetTab"), { TEXT("Photo panel: reset the tab (hold on the pad)"), TEXT("") } },
			{ TEXT("PhotoAlt"), { TEXT("Photo: hold for zoom, tilt and speed on the sticks (keyboard: the pointer)"), TEXT("") } },
			{ TEXT("WalkForward"), { TEXT("On deck (ships): walk forward"), TEXT("On deck (ships): walk back") } },
			{ TEXT("WalkRight"), { TEXT("On deck (ships): step right"), TEXT("On deck (ships): step left") } },
			{ TEXT("WalkRun"), { TEXT("On deck (ships): run (hold)"), TEXT("") } }, { TEXT("WalkCrouch"), { TEXT("On deck (ships): crouch (hold)"), TEXT("") } },
			{ TEXT("WalkUse"), { TEXT("On deck (ships): take the ladder"), TEXT("") } }, { TEXT("WalkToHelm"), { TEXT("On deck (ships): back to the wheel"), TEXT("") } },
			{ TEXT("ShipOrders"), { TEXT("Ships: orders panel"), TEXT("") } },
			{ TEXT("OrdersUp"), { TEXT("Orders panel: previous order"), TEXT("") } }, { TEXT("OrdersDown"), { TEXT("Orders panel: next order"), TEXT("") } },
			{ TEXT("OrdersLeft"), { TEXT("Orders panel: previous tab"), TEXT("") } }, { TEXT("OrdersRight"), { TEXT("Orders panel: next tab"), TEXT("") } },
			{ TEXT("OrdersSelect"), { TEXT("Orders panel: give the order"), TEXT("") } }, { TEXT("OrdersClose"), { TEXT("Orders panel: close"), TEXT("") } },
			{ TEXT("Wipers"), { TEXT("Windshield wipers on / off"), TEXT("") } },
			{ TEXT("WiperSpeed"), { TEXT("Windshield wiper speed"), TEXT("") } },
			{ TEXT("CockpitView"), { TEXT("Cockpit view (the helm's eyes); on the Veyrholm 69, again to walk below (tied up: to her swim platform first)"), TEXT("") } },
			{ TEXT("ChangeView"), { TEXT("Change view (chase, overview, helm)"), TEXT("") } },
			{ TEXT("ControlsCard"), { TEXT("Controls card"), TEXT("") } }, { TEXT("Menu"), { TEXT("Pause menu (Esc too)"), TEXT("") } },
			{ TEXT("GameMenu"), { TEXT("Game menu: lesson, chart, logbook, controls"), TEXT("") } },
			{ TEXT("CrewAction"), { TEXT("Crew station: answer the captain"), TEXT("") } }, { TEXT("Grind"), { TEXT("Crew station: grind the jib winch"), TEXT("") } },
			{ TEXT("TravellerDump"), { TEXT("Crew station: dump the traveller"), TEXT("") } }, { TEXT("Station"), { TEXT("Crew station: move to the next"), TEXT("") } },
		};
		if (const TPair<FString, FString>* N = Names.Find(Action.ToString())) return bNegative && !N->Value.IsEmpty() ? N->Value : N->Key;
		return Action.ToString();
	}
}

void ASailboatPawn::BuildKeyRows()
{
	KeyRows.Reset();
	// One row per command and direction, showing its first keyboard key and its gamepad button (or the stick or
	// trigger that drives it: those stay on their axes). Mouse axes are not rows.
	const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	for (const FSailingKeyBinding& B : Bindings)
	{
		if (!SailingBindings::IsKeyboardKey(B.Key)) continue;
		if (!SailingBindings::IsRowAction(B.Action)) continue; // arrow keys stay arrows
		const bool bNeg = B.Scale < 0.f;
		if (KeyRows.ContainsByPredicate([&](const FKeyRow& R) { return R.Action == B.Action && R.bNegative == bNeg; })) continue;
		FKeyRow Row;
		Row.Action = B.Action;
		Row.bNegative = bNeg;
		Row.Label = CommandLabel(B.Action, bNeg);
		Row.Key = B.Key;
		Row.PadKey = SailingBindings::Find(Bindings, B.Action, bNeg, SailingBindings::EColumn::Gamepad);
		Row.PadAxis = SailingBindings::FindPadAxis(Bindings, B.Action, bNeg);
		KeyRows.Add(Row);
	}
}

void ASailboatPawn::PollKeyCapture()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !bCapturingKey || GFrameCounter <= CaptureFrame + 1) return;
	if (PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		bCapturingKey = false;
		KeysMessage = TEXT("Cancelled");
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::BackSpace))
	{
		// Restore this command's default key.
		bCapturingKey = false;
		const FKeyRow& Row = KeyRows[KeysIndex];
		for (const FSailingKeyBinding& B : GetDefault<USailingInputSettings>()->GetDefaults())
		{
			if (B.Action == Row.Action && (B.Scale < 0.f) == Row.bNegative && !B.Key.IsGamepadKey() && !B.Key.IsMouseButton() && !B.Key.IsAxis1D() && !B.Key.IsAxis2D())
			{
				AssignKey(KeysIndex, B.Key);
				break;
			}
		}
		return;
	}
	TArray<FKey> All;
	EKeys::GetAllKeys(All);
	for (const FKey& K : All)
	{
		if (K.IsGamepadKey() || K.IsMouseButton() || K.IsAxis1D() || K.IsAxis2D() || K.IsTouch() || K == EKeys::Escape || K == EKeys::BackSpace) continue;
		if (K.IsModifierKey()) continue;
		if (PC->WasInputKeyJustPressed(K))
		{
			bCapturingKey = false;
			AssignKey(KeysIndex, K);
			return;
		}
	}
}

bool ASailboatPawn::AssignKey(int32 Row, const FKey& Key)
{
	if (!KeyRows.IsValidIndex(Row)) return false;
	USailingInputSettings* Settings = GetMutableDefault<USailingInputSettings>();
	if (Settings->Bindings.Num() == 0) Settings->Bindings = Settings->GetDefaults();
	const FKeyRow Target = KeyRows[Row];
	const FString KeyName = SailingBindings::KeyLabel(Key);
	// The keyboard key or gamepad button (the column follows the key). If another command had it, it takes this one's
	// old key (a swap, so nothing is left without a key): SailingBindings::Assign, the same rule for both columns.
	const SailingBindings::FAssignResult R = SailingBindings::Assign(Settings->Bindings, Target.Action, Target.bNegative, Key);
	if (R.bRefused)
	{
		KeysMessage = FString::Printf(TEXT("%s stays on %s: it is the only way to pause from the controller"), *KeyName, *CommandLabel(R.OtherAction, false));
		return false;
	}
	if (!R.bChanged)
	{
		if (R.Old == Key) KeysMessage = FString::Printf(TEXT("%s: %s"), *Target.Label, *KeyName);
		else KeysMessage = SailingBindings::IsPadAxis(Key) ? FString(TEXT("Sticks and triggers stay on their axes")) : FString::Printf(TEXT("%s can't be bound here"), *KeyName);
		return false;
	}
	SaveBindings(Settings);
	RebuildMappings();
	BuildKeyRows();
	const FString Other = CommandLabel(R.OtherAction, R.bOtherNegative);
	KeysMessage = !R.bSwapped ? FString::Printf(TEXT("%s: %s"), *Target.Label, *KeyName)
		: R.Old.IsValid() ? FString::Printf(TEXT("%s: %s (swapped: %s now %s)"), *Target.Label, *KeyName, *Other, *SailingBindings::KeyLabel(R.Old))
		: FString::Printf(TEXT("%s: %s (%s has no button now)"), *Target.Label, *KeyName, *Other);
	return true;
}

void ASailboatPawn::PollPadRighting()
{
	// Keymap Dec 8 (docs/keymap-dec8/): on a controller, capsized, the righting button (A unless Righting has its own:
	// SailingBindings::RightingPadKey) puts the crew on the board. Upright, A stays the backstay's ease.
	if (bDemo || bTrafficBoat || bPhoto || bWalking || bMenuOpen || Controls.bRighting || !Boat.GetTelemetry().bCapsized) return;
	if (Boat.GetConfig().RightingLever <= 0.0) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || UGameplayStatics::IsGamePaused(this)) return;
	const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	// A button the player gave Righting itself fires the command through the mapping already.
	if (SailingBindings::Find(Bindings, TEXT("Righting"), false, SailingBindings::EColumn::Gamepad).IsValid()) return;
	const FKey Key = SailingBindings::RightingPadKey(Bindings);
	if (Key.IsValid() && Key.IsGamepadKey() && PC->WasInputKeyJustPressed(Key)) OnButton(FInputActionValue(true), TEXT("Righting"));
}

void ASailboatPawn::ResetKeys()
{
	USailingInputSettings* Settings = GetMutableDefault<USailingInputSettings>();
	Settings->Bindings = Settings->GetDefaults();
	SaveBindings(Settings);
	RebuildMappings();
	BuildKeyRows();
	KeysMessage = TEXT("Keys and buttons back to the defaults");
}

void ASailboatPawn::ResetKeysClassic()
{
	// The layout before the keymap of Dec 8 2026 (docs/keymap-dec8/), for anyone whose hands know it.
	USailingInputSettings* Settings = GetMutableDefault<USailingInputSettings>();
	Settings->Bindings = Settings->GetClassic();
	Settings->KeymapVersion = USailingInputSettings::CurrentKeymapVersion;
	SaveBindings(Settings);
	RebuildMappings();
	BuildKeyRows();
	KeysMessage = TEXT("Classic keys: the layout before December 2026 (hike on F and V, chart on P, reset on R)");
}

bool ASailboatPawn::Rebind(FName Action, bool bNegative, const FKey& Key)
{
	BuildKeyRows();
	const int32 Row = KeyRows.IndexOfByPredicate([&](const FKeyRow& R) { return R.Action == Action && R.bNegative == bNegative; });
	if (Row == INDEX_NONE) return false;
	return AssignKey(Row, Key);
}

// Bean's playtest (Oct 20): Esc opens the pause menu, as in most games (and the front end's Back closes it again). It is
// fixed, not one of the rebindable rows: a saved Input.ini keeps it, and the Controls screen's key capture still takes Esc
// as Cancel. Tab (the rebindable key) keeps working; the editor's play-in-editor stops on Esc before the game sees it.
void ASailboatPawn::MapFixedKeys(UInputMappingContext* Context, const TMap<FName, TObjectPtr<UInputAction>>& InActions)
{
	if (const TObjectPtr<UInputAction>* Menu = InActions.Find(TEXT("Menu")); Context && Menu && *Menu)
	{
		Context->MapKey(*Menu, EKeys::Escape).Triggers.Add(NewObject<UInputTriggerPressed>(Context));
	}
}

void ASailboatPawn::MakeActions(UObject* Outer, const TArray<FSailingKeyBinding>& Bindings, TMap<FName, TObjectPtr<UInputAction>>& InOutActions)
{
	for (const FSailingKeyBinding& Binding : Bindings)
	{
		TObjectPtr<UInputAction>& Action = InOutActions.FindOrAdd(Binding.Action);
		if (Action) continue;
		Action = NewObject<UInputAction>(Outer, *FString::Printf(TEXT("IA_%s"), *Binding.Action.ToString()));
		Action->ValueType = Binding.Action == NAME_Look ? EInputActionValueType::Axis2D
			: (IsButtonAction(Binding.Action) ? EInputActionValueType::Boolean : EInputActionValueType::Axis1D);
		// The Why key pauses the game (docs/hud-coaching/): it, and Esc, must still work to close it again.
		Action->bTriggerWhenPaused = Binding.Action == TEXT("CoachWhy") || Binding.Action == TEXT("Menu");
	}
}

UInputMappingContext* ASailboatPawn::BuildContext(UObject* Outer, FName Name, const TArray<FSailingKeyBinding>& Bindings,
	const TMap<FName, TObjectPtr<UInputAction>>& InActions, bool bPhotoContext)
{
	// A rebind builds new contexts while the old ones are still mapped: each gets a name of its own.
	UInputMappingContext* Context = NewObject<UInputMappingContext>(Outer, MakeUniqueObjectName(Outer, UInputMappingContext::StaticClass(), Name));
	// Photo mode's pad toggle is a half-second hold of its button (View): the controls card (and, in photo mode, the
	// orbit toggle) keep that button's tap. The dock lines are a hold of the right stick's click, whose tap changes the
	// view (docs/camera-views/). Every other button fires once, on the press.
	auto InThis = [bPhotoContext](const FSailingKeyBinding& B)
	{
		return bPhotoContext ? SailingBindings::InPhotoContext(B) : SailingBindings::InBoatContext(B);
	};
	TSet<FKey> HoldKeys;
	for (const FSailingKeyBinding& B : Bindings) if (SailingBindings::IsHoldAction(B.Action) && B.Key.IsGamepadKey() && InThis(B)) HoldKeys.Add(B.Key);
	for (const FSailingKeyBinding& Binding : Bindings)
	{
		if (!InThis(Binding)) continue;
		const TObjectPtr<UInputAction>* Action = InActions.Find(Binding.Action);
		if (!Action || !*Action) continue;
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(*Action, Binding.Key);
		if (Binding.Scale < 0.f) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
		if (FMath::Abs(Binding.Scale) != 1.f)
		{
			UInputModifierScalar* Scalar = NewObject<UInputModifierScalar>(Context);
			Scalar->Scalar = FVector(FMath::Abs(Binding.Scale));
			Mapping.Modifiers.Add(Scalar);
		}
		if (Binding.Action == TEXT("Throttle") && SailingBindings::IsPadAxis(Binding.Key))
		{
			// The throttle shares the left stick with the tiller: only a firm push forward or back moves it.
			UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(Context);
			Dead->LowerThreshold = ThrottleStickDeadZone;
			Dead->UpperThreshold = 1.f;
			Dead->Type = EDeadZoneType::Axial;
			Mapping.Modifiers.Insert(Dead, 0);
		}
		if (Binding.Action == NAME_Look && Binding.Key.IsGamepadKey())
		{
			// The pad's look (docs/camera-views/): a curve for fine aim near the centre, and degrees a second, not a frame,
			// so the camera turns at the same speed at 30 fps as at 120 (its scale was set per frame at 60).
			UInputModifierResponseCurveExponential* Curve = NewObject<UInputModifierResponseCurveExponential>(Context);
			Curve->CurveExponent = FVector(PadLookCurve, PadLookCurve, 1.0);
			Mapping.Modifiers.Insert(Curve, 0);
			Mapping.Modifiers.Add(NewObject<UInputModifierScaleByDeltaTime>(Context));
			UInputModifierScalar* PerSecond = NewObject<UInputModifierScalar>(Context);
			PerSecond->Scalar = FVector(60.0);
			Mapping.Modifiers.Add(PerSecond);
		}
		if (!IsButtonAction(Binding.Action)) continue;
		if (Binding.Action == TEXT("ResetBoat"))
		{
			// Keymap Dec 8 (docs/keymap-dec8/): resetting the boat is a one-second hold on any key or button, so a slip of
			// the hand can't end a run (the pause menu's Restart stays a click).
			UInputTriggerHold* Hold = NewObject<UInputTriggerHold>(Context);
			Hold->HoldTimeThreshold = ResetHoldSeconds;
			Hold->bIsOneShot = true;
			Mapping.Triggers.Add(Hold);
		}
		else if (HoldKeys.Contains(Binding.Key) && SailingBindings::IsHoldAction(Binding.Action))
		{
			UInputTriggerHold* Hold = NewObject<UInputTriggerHold>(Context);
			Hold->HoldTimeThreshold = 0.5f;
			Hold->bIsOneShot = true;
			Mapping.Triggers.Add(Hold);
		}
		else if (HoldKeys.Contains(Binding.Key))
		{
			UInputTriggerTap* Tap = NewObject<UInputTriggerTap>(Context);
			Tap->TapReleaseTimeThreshold = 0.5f;
			Mapping.Triggers.Add(Tap);
		}
		else
		{
			Mapping.Triggers.Add(NewObject<UInputTriggerPressed>(Context));
		}
	}
	if (!bPhotoContext) MapFixedKeys(Context, InActions);
	return Context;
}

void ASailboatPawn::ApplyMappingContexts()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UEnhancedInputLocalPlayerSubsystem* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!Subsystem || !MappingContext) return;
	Subsystem->ClearAllMappings();
	Subsystem->AddMappingContext(MappingContext, 0);
	if (bPhoto && PhotoContext) Subsystem->AddMappingContext(PhotoContext, PhotoContextPriority);
	if (HasShipOrders() && !bPhoto && ShipContext) Subsystem->AddMappingContext(ShipContext, ShipContextPriority);
	if (bWalking && !bPhoto && WalkContext) Subsystem->AddMappingContext(WalkContext, WalkContextPriority);
	if (ShipOrders.IsOpen() && HasShipOrders() && !bPhoto && OrdersContext) Subsystem->AddMappingContext(OrdersContext, OrdersContextPriority);
}

void ASailboatPawn::RebuildMappings()
{
	// The same actions (bound to the same handlers), mapped to the new keys.
	const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	MappingContext = BuildContext(this, TEXT("IMC_Sailboat_Rebound"), Bindings, Actions, false);
	PhotoContext = BuildContext(this, TEXT("IMC_Photo_Rebound"), Bindings, Actions, true);
	WalkContext = BuildWalkContext(this, TEXT("IMC_Walk_Rebound"), Bindings, Actions);
	ShipContext = BuildLayerContext(this, TEXT("IMC_Ship_Rebound"), Bindings, Actions, &SailingBindings::InShipContext);
	OrdersContext = BuildLayerContext(this, TEXT("IMC_Orders_Rebound"), Bindings, Actions, &SailingBindings::InOrdersContext);
	ApplyMappingContexts();
}

void ASailboatPawn::BeginRun(const FString& Label)
{
	// The run that just ended becomes the one to replay (if there was anything to it).
	if (Recording.Duration() > 20.0) LastRun = Recording;
	Recording.Begin(int32(Boat.GetConfig().Type), Label, Boat.GetState().Time);
}

ASailboatPawn* ASailboatPawn::EnsureGhost()
{
	if (GhostBoat && GhostBoat->GetBoatModel().GetConfig().Type == EBoatType(LastRun.BoatType)) return GhostBoat;
	if (GhostBoat) GhostBoat->Destroy();
	GhostBoat = GetWorld()->SpawnActorDeferred<ASailboatPawn>(ASailboatPawn::StaticClass(), GetActorTransform(), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!GhostBoat) return nullptr;
	GhostBoat->bTrafficBoat = true;
	GhostBoat->bGhost = true;
	GhostBoat->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	GhostBoat->AutoPossessAI = EAutoPossessAI::Disabled;
	GhostBoat->FinishSpawning(GetActorTransform());
	GhostBoat->InitTraffic(LastRun.BoatType, 0.0, 0.0, 0.0);
	GhostBoat->ApplyGhostMaterial();
	return GhostBoat;
}

void ASailboatPawn::ApplyGhostMaterial()
{
	UMaterialInterface* Ghost = GhostMaterial;
	if (!Ghost) return;
	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* M : Meshes)
	{
		M->SetCastShadow(false);
		for (int32 I = 0; I < FMath::Max(M->GetNumMaterials(), 4); ++I) M->SetMaterial(I, Ghost);
	}
	for (UStaticMeshComponent* L : NavLights) if (L) L->SetVisibility(false);
}

void ASailboatPawn::SetGhostFrame(const FReplayFrame& Frame)
{
	FReplay::Apply(Frame, Boat);
	ApplyStateToTransform();
}

FVector ASailboatPawn::LiftedOverWater(const FVector& WorldCm) const
{
	// Feedback #5's backstop: a view is lifted to CameraWaterClearM over the wave under it (heel, a sea bigger than the pitch
	// limit's allowance), the same height a frame later wherever it is clear, so it rides the surface without a jump.
	UWorld* World = GetWorld();
	if (!World) return WorldCm;
	const ASailingGameMode* GM = World->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return WorldCm;
	const FVector Map = SailingFrame::ToMapCm(World, WorldCm) / 100.0;
	const double FloorM = GM->GetWaves().Height(Map.X, Map.Y, GM->GetRenderTime()) + CameraWaterClearM;   // the sea as drawn (#26)
	return Map.Z < FloorM ? WorldCm + FVector(0.f, 0.f, float((FloorM - Map.Z) * 100.0)) : WorldCm;
}

namespace SailboatPawnShore
{
	static_assert(ASailboatPawn::BridgeDeckMarginM <= FLakeData::ObstacleBucketReachM && ASailboatPawn::CameraShoreClearM <= FLakeData::ObstacleBucketReachM,
		"the obstacle buckets must reach as far as the camera looks");

	/** How far from a segment's line the camera counts as at it: a deck's drawn width (the I-30's two roadways are wider
	 *  than the boat's radius) or a dock's clearance. */
	double Reach(const Sailing::FObstacleSegment& S)
	{
		return S.Radius + (S.Bottom > 0.0 ? ASailboatPawn::BridgeDeckMarginM : ASailboatPawn::CameraShoreClearM);
	}

	bool Within(const Sailing::FObstacleSegment& S, double X, double Y)
	{
		const double DX = S.BX - S.AX, DY = S.BY - S.AY;
		const double L2 = DX * DX + DY * DY;
		const double T = L2 > 1e-9 ? FMath::Clamp(((X - S.AX) * DX + (Y - S.AY) * DY) / L2, 0.0, 1.0) : 0.0;
		const double PX = S.AX + T * DX - X, PY = S.AY + T * DY - Y;
		return PX * PX + PY * PY <= FMath::Square(Reach(S));
	}
}

double ASailboatPawn::ShoreFloorM(const FLakeData& Lake, double X, double Y, double LensZ)
{
	double Floor = -1e9;
	// The ground: HeightAt is metres above the water already (on a coast the game mode sets the terrain's level below the
	// pool to the tide). Where it reads its stand-ins (off the map, a streamed tile not resident) the ground is unknown and
	// sets no floor (a view out there would otherwise jump 50 m up).
	if (Lake.Terrain.HasGroundAt(X, Y)) Floor = Lake.Terrain.HeightAt(X, Y) + CameraShoreClearM;
	// Docks and piers (Bottom at or under the water): a lens in or just around one goes over its top. Bridge decks (Bottom
	// above the water) set no floor: a lens in a deck goes under it (ShoreCeilingM).
	if (const TArray<int32>* Near = Lake.ObstaclesNear(X, Y))
	{
		for (const int32 I : *Near)
		{
			const Sailing::FObstacleSegment& S = Lake.Obstacles[I];
			if (LensZ < S.Bottom - CameraShoreClearM || LensZ > S.Top + CameraShoreClearM) continue;
			if (S.Bottom > 0.0) continue;   // a bridge deck: ShoreCeilingM
			if (SailboatPawnShore::Within(S, X, Y)) Floor = FMath::Max(Floor, S.Top + CameraShoreClearM);
		}
	}
	return Floor;
}

double ASailboatPawn::ShoreCeilingM(const FLakeData& Lake, double X, double Y, double LensZ)
{
	// #498: a bridge deck (an obstacle with its underside above the water: the slab Bottom..Top) the lens is in sends the view
	// under it, CameraShoreClearM below the underside: the J/22's chase lens sits about at the I-30 deck's height. Going over
	// a deck the lens is in the upper part of was tried (QA on #500): beside the I-30 the railway's lower deck sent the lens
	// over it, into the I-30's slab and on over the highway, riding the roadway for the whole approach; under every deck there
	// keeps the view on the water.
	double Ceiling = 1e9;
	if (const TArray<int32>* Near = Lake.ObstaclesNear(X, Y))
	{
		for (const int32 I : *Near)
		{
			const Sailing::FObstacleSegment& S = Lake.Obstacles[I];
			if (S.Bottom <= 0.0 || LensZ < S.Bottom - CameraShoreClearM || LensZ > S.Top + CameraShoreClearM) continue;
			if (SailboatPawnShore::Within(S, X, Y)) Ceiling = FMath::Min(Ceiling, S.Bottom - CameraShoreClearM);
		}
	}
	return Ceiling;
}
float ASailboatPawn::ShoreLiftStep(float CurrentCm, float TargetCm, float DeltaTime)
{
	// Away in about a fifth of a second, back over about a second, so a rock passing under the view doesn't pop it. A frame
	// with no time (a second CalcCamera in one frame, a paused world) keeps the lift it has.
	if (DeltaTime <= 0.f) return CurrentCm;
	// Away from an obstacle (up over the ground or a dock, down under a bridge deck) fast; back to rest slowly.
	const bool bAway = (TargetCm > CurrentCm && TargetCm > 0.f) || (TargetCm < CurrentCm && TargetCm < 0.f);
	return FMath::FInterpTo(CurrentCm, TargetCm, DeltaTime, bAway ? 10.f : 2.f);
}

FVector ASailboatPawn::ViewLocation() const
{
	if (IsCaptureMode()) return Camera->GetComponentLocation();
	return LiftedOverWater(Camera->GetComponentLocation() + FVector(0.f, 0.f, bCockpit || IsOnboardMount() ? 0.f : CameraShoreLiftCm));
}

void ASailboatPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	// Feedback #5: the chase and cockpit views stay over the water (the capture modes place their own camera).
	if (IsCaptureMode()) return;
	// #498: zoomed out near the shore, the chase view goes over the ground and the docks instead of into them, and under a
	// bridge deck rather than into it, eased
	// (ShoreLiftStep). The cockpit view and the cameras on the boat are untouched, and open water has no floor; the drone
	// and the chase boat are lifted as the chase camera is.
	if (bCockpit || IsOnboardMount())
	{
		CameraShoreLiftCm = 0.f;
	}
	else
	{
		float TargetCm = 0.f;
		const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
		if (GM && GM->GetLake().IsLoaded())
		{
			const FVector Map = SailingFrame::ToMapCm(GetWorld(), OutResult.Location) / 100.0;
			// Over the ground and the docks; under a bridge deck the lens is in, but never below the ground or a dock (a low
			// span over a bank). The water floor still holds after.
			const double Floor = ShoreFloorM(GM->GetLake(), Map.X, Map.Y, Map.Z);
			const double Ceiling = ShoreCeilingM(GM->GetLake(), Map.X, Map.Y, Map.Z);
			if (Floor > Map.Z) TargetCm = float((Floor - Map.Z) * 100.0);
			else if (Ceiling < Map.Z) TargetCm = float((FMath::Max(Ceiling, Floor) - Map.Z) * 100.0);
		}
		CameraShoreLiftCm = ShoreLiftStep(CameraShoreLiftCm, TargetCm, DeltaTime);
	}
	OutResult.Location = LiftedOverWater(OutResult.Location + FVector(0.f, 0.f, CameraShoreLiftCm));
}
float ASailboatPawn::MaxChasePitchDeg(float SocketUpCm, float ArmCm, float ClearCm)
{
	// The lens over the arm's origin (the hull at rest): SocketUp cos p - Arm sin p. Highest pitch keeping it ClearCm up:
	// R cos(p + phi) = ClearCm, R = |(SocketUp, Arm)|, phi = atan2(Arm, SocketUp).
	const float R = FMath::Sqrt(SocketUpCm * SocketUpCm + ArmCm * ArmCm);
	if (R <= ClearCm) return -89.f;
	return FMath::RadiansToDegrees(FMath::Acos(ClearCm / R) - FMath::Atan2(ArmCm, SocketUpCm));
}

float ASailboatPawn::ClampChasePitch(float Pitch, float MinDeg, float MaxDeg) const
{
	// Feedback #5's limit: the arm can't aim the lens under the water (CameraPitchClearM over the hull at rest), on top of
	// the look's own range; the CalcCamera lift stays the backstop for heel and waves.
	const float Limit = MaxChasePitchDeg(CameraBoom->SocketOffset.Z + CameraBoom->GetRelativeLocation().Z, CameraBoom->TargetArmLength, float(CameraPitchClearM * 100.0));
	return FMath::Clamp(Pitch, MinDeg, FMath::Max(MinDeg, FMath::Min(MaxDeg, Limit)));
}

void ASailboatPawn::AddCameraOrbit(const FVector2D& Delta, float ZoomDelta)
{
	CameraYaw = SailingAngles::WrapDegrees(CameraYaw + Delta.X);
	if (ZoomDelta != 0.f)
	{
		// (by ratio, inside the rig's range: the replay's orbit zooms as the chase camera does)
		CameraDistance = ChaseCamera::Zoom(ChaseRig, CameraDistance, ZoomDelta);
		CameraBoom->TargetArmLength = CameraDistance;
		UpdateChaseSocket();
	}
	CameraPitch = ClampChasePitch(CameraPitch + Delta.Y, -85.f, 20.f);
	ApplyChaseRotation();
}
void ASailboatPawn::UpdateGhost(float DeltaSeconds)
{
	if (bWatching)
	{
		WatchTime = FMath::Min(WatchTime + DeltaSeconds * WatchSpeed, LastRun.Duration());
	}
	const bool bShow = bWatching || (bGhostOn && !LastRun.IsEmpty());
	if (!bShow)
	{
		if (GhostBoat) GhostBoat->SetActorHiddenInGame(true);
		return;
	}
	// The ghost sails her run in step with yours (from the start of each), or at the replay's own time.
	const double T = bWatching ? WatchTime : Boat.GetState().Time - Recording.StartTime;
	FReplayFrame Frame;
	ASailboatPawn* G = EnsureGhost();
	if (!G) return;
	if (LastRun.Sample(T, Frame))
	{
		G->SetGhostFrame(Frame);
		G->SetActorHiddenInGame(false);
	}
	else
	{
		G->SetActorHiddenInGame(true);
	}
}

void ASailboatPawn::SetWatching(bool bOn)
{
	bWatching = bOn;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (bOn)
	{
		if (bPhoto) SetPhoto(false);
		WatchTime = 0.0;
		WatchSpeed = 1.f;
		UpdateGhost(0.f);
		if (PC && GhostBoat) PC->SetViewTargetWithBlend(GhostBoat, 0.5f);
		SetActorHiddenInGame(true); // the replay alone
	}
	else
	{
		if (PC) PC->SetViewTargetWithBlend(this, 0.5f);
		SetActorHiddenInGame(false);
		if (GhostBoat && !bGhostOn) GhostBoat->SetActorHiddenInGame(true);
	}
}

void ASailboatPawn::SetCockpitView(bool bOn, bool bAnnounce)
{
	if (WalkArea != EWalkArea::None)
	{
		WalkArea = EWalkArea::None;
		HeldAxes.Reset();
		CameraPitch = -14.f;
		CameraYaw = 0.f;
	}
	if (bOn) LeaveMountedView();   // (a ship's On deck, or any other way to the helm, from a mounted camera)
	if (!bOn && bWalking) SetWalking(false, false);
	bCockpit = bOn;
	if (bOn && CanWalk()) PlaceWalkerAtHelm();
	CockpitEye.bStarted = false;   // docs/cockpit-tack/: the steadied eye starts again where the head is
	CockpitAccel = CockpitHead = FVector::ZeroVector;
	CockpitPrevVel = FVector(Boat.GetState().Velocity.X, Boat.GetState().Velocity.Y, Boat.GetState().Velocity.Z);
	CockpitRoll = 0.f;
	MarkCameraCut();   // docs/camera-cut/: to or from the helm's eyes is a cut, not a move to blur across
	// The head is placed in the world each frame, free of the chase camera's arm and its lag.
	Camera->SetUsingAbsoluteLocation(bOn);
	Camera->SetUsingAbsoluteRotation(bOn);
	if (bOn) { CameraPitch = -8.f; CameraYaw = 0.f; }
	else
	{
		if (Crew.Num() > 0 && Crew.Last())
		{
			// (out of the cockpit the helm shows again, if the crew is shown: Settings > Show crew)
			Crew.Last()->SetVisibility(bCrewShownApplied, true);
			Crew.Last()->VisibilityBasedAnimTickOption = bCrewShownApplied ? EVisibilityBasedAnimTickOption::AlwaysTickPose : EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Camera->SetFieldOfView(USailingSettings::Get()->ChaseFov());
		// (back behind her at the rig's own height, not the helm's look)
		CameraPitch = ClampChasePitch(ChaseRig.PitchDeg, -85.f, 20.f);
		CameraYaw = 0.f;
		ApplyChaseRotation();
		SnapChaseCamera();
	}
	if (!bAnnounce) return;
	StatusMessage = bOn ? FString::Printf(TEXT("Helm view: you are at the helm. Look around; %s changes the view"), *SailingBindings::Label(TEXT("ChangeView"), false, SailUI::UsingGamepad()))
		: FString(TEXT("Chase camera"));
	StatusUntil = Boat.GetState().Time + 3.0;
}

void ASailboatPawn::UpdateChaseFollow(float DeltaSeconds)
{
	if (!CameraBoom) return;
	if (IsCameraPlaced() || IsCaptureMode() || bDemo)
	{
		CameraBoom->bEnableCameraRotationLag = false;
		return;
	}
	// Camera views (docs/camera-views/): while nobody turns it, the arm's direction follows the hull's with a lag, so a
	// tack turns the boat in the frame instead of spinning the world, and the yaw in the waves is smoothed; a look is direct.
	const float SinceLook = float(FPlatformTime::Seconds() - LastLookSeconds);
	CameraBoom->bEnableCameraRotationLag = ChaseRig.bSmoothYaw && bChaseCameraLag && !bChaseSnapPending && SinceLook > 0.5f;
	CameraBoom->CameraRotationLagSpeed = ChaseCamera::YawLagSpeed;
	// Settings > Camera returns behind: a while after the player looked away, the view eases back astern of her (only
	// after a look: stills that set a yaw keep it).
	if (ChaseRig.bSmoothYaw && LastLookSeconds > 0.0 && USailingSettings::Get()->bCameraRecentre)
	{
		const float Yaw = ChaseCamera::RecentreYaw(CameraYaw, DeltaSeconds, SinceLook);
		if (Yaw != CameraYaw)
		{
			CameraYaw = Yaw;
			ApplyChaseRotation();
		}
	}
}

void ASailboatPawn::ApplyChaseRotation()
{
	CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.f));
}

void ASailboatPawn::UpdateChaseSocket()
{
	CameraBoom->SocketOffset = FVector(0.f, 0.f, ChaseCamera::SocketUpCm(ChaseRig, CameraBoom->TargetArmLength));
}

void ASailboatPawn::ApplyChaseRig(bool bResetDistance, bool bResetPitch)
{
	const FBoatConfig& C = Boat.GetConfig();
	ChaseRig = ChaseCamera::RigFor(ChaseRigKind, C.LengthOverall, C.MastheadZ, C.BoomZ);
	CameraDistance = bResetDistance ? ChaseRig.ArmCm : FMath::Clamp(CameraDistance, ChaseRig.MinArmCm, ChaseRig.MaxArmCm);
	if (bResetPitch) CameraPitch = ChaseRig.PitchDeg;
	CameraBoom->SetRelativeLocation(FVector(0.f, 0.f, ChaseRig.PivotUpCm));
	CameraBoom->TargetArmLength = CameraDistance;
	UpdateChaseSocket();
	if (!IsCameraPlaced())   // (the helm view's and the mounted cameras' look are their own)
	{
		CameraPitch = ClampChasePitch(CameraPitch, -85.f, 20.f);
		ApplyChaseRotation();
	}
}

ChaseCamera::EView ASailboatPawn::GetCameraView() const
{
	if (bCockpit) return ChaseCamera::EView::Helm;
	if (IsMountedView()) return MountedView;
	return ChaseRigKind == ChaseCamera::ERig::Overview ? ChaseCamera::EView::Overview : ChaseCamera::EView::Chase;
}

void ASailboatPawn::SetCameraView(ChaseCamera::EView View, bool bRemember)
{
	if (View == ChaseCamera::EView::Helm)
	{
		LeaveMountedView();
		if (!bCockpit) SetCockpitView(true, false);
	}
	else if (ChaseCamera::IsMounted(View))
	{
		if (bCockpit) SetCockpitView(false, false);
		EnterMountedView(View);
	}
	else
	{
		LeaveMountedView();
		const ChaseCamera::ERig Kind = View == ChaseCamera::EView::Overview ? ChaseCamera::ERig::Overview : ChaseCamera::ERig::Chase;
		ChaseRigKind = Kind;
		if (bCockpit) SetCockpitView(false, false);
		CameraYaw = 0.f;
		ApplyChaseRig(true, true);
		SnapChaseCamera();
	}
	LastLookSeconds = -1e9;
	if (!bRemember) return;
	USailingSettings* Settings = USailingSettings::Get();
	Settings->CameraView = int32(View);
	Settings->Save();
	const FString Key = SailingBindings::Label(TEXT("ChangeView"), false, SailUI::UsingGamepad());
	const TCHAR* What = TEXT("Chase camera");
	switch (View)
	{
	case ChaseCamera::EView::Helm: What = TEXT("Helm view: you are at the helm"); break;
	case ChaseCamera::EView::Overview: What = TEXT("Overview: the high view, for your angle to the wind and the marks"); break;
	case ChaseCamera::EView::Drone: What = TEXT("Drone: high off your leeward quarter"); break;
	case ChaseCamera::EView::ChaseBoat: What = TEXT("Chase boat: alongside to leeward"); break;
	case ChaseCamera::EView::Masthead: What = TEXT("Masthead camera: looking down on the deck"); break;
	case ChaseCamera::EView::Transom: What = TEXT("Transom cam: looking forward over the cockpit"); break;
	case ChaseCamera::EView::Bow: What = TEXT("Bow camera: on the bow, looking ahead"); break;
	default: break;
	}
	StatusMessage = FString::Printf(TEXT("%s (%s changes the view)"), What, *Key);
	if (View == ChaseCamera::EView::Helm && Boat.GetConfig().Type == EBoatType::HR69 && ModelHull)
	{
		const FString HelmKey = SailingBindings::Label(TEXT("CockpitView"), false, SailUI::UsingGamepad());
		StatusMessage = IsTiedUp() && !PlatformParts.IsEmpty() ? FString::Printf(TEXT("At the helm of the Veyrholm 69. %s again to walk to the swim platform"), *HelmKey)
			: FString::Printf(TEXT("At the helm of the Veyrholm 69. %s again to go below"), *HelmKey);
	}
	if (View == ChaseCamera::EView::Helm && Boat.GetConfig().Type == EBoatType::HR69 && ModelHull && HasWipers())
		StatusMessage += FString::Printf(TEXT(". %s wipers, %s their speed"), *SailingBindings::Label(TEXT("Wipers"), false, SailUI::UsingGamepad()),
			*SailingBindings::Label(TEXT("WiperSpeed"), false, SailUI::UsingGamepad()));
	StatusUntil = Boat.GetState().Time + 3.0;
}

void ASailboatPawn::EnterWalk(EWalkArea Area)
{
	WalkArea = Area;
	HeldAxes.Reset();
	const bool bStern = Area == EWalkArea::Stern;
	WalkPosition = bStern ? HR69Walk::DeckEntrance() : HR69Walk::Entrance();
	CameraYaw = bStern ? 180.f : 25.f;
	CameraPitch = bStern ? -63.f : -13.f;
	if (Crew.Num() && Crew.Last()) Crew.Last()->SetVisibility(true, true);
	StatusMessage = bStern
		? TEXT("Aft deck   •   WASD to walk   •   Follow the starboard ladder down   •   Toggle cockpit view for the cabin")
		: TEXT("Below deck   •   WASD to walk   •   Mouse to look   •   Toggle cockpit view to return");
	StatusUntil = Boat.GetState().Time + 6.0;
}

void ASailboatPawn::UpdateCockpitCamera(float DeltaSeconds)
{
	if (WalkArea != EWalkArea::None)
	{
		const bool bStern = WalkArea == EWalkArea::Stern;
		// Reuse the player's forward/back and port/starboard key pairs. ApplyHeldInputs
		// ignores those axes while walking, including the frame the camera switches.
		if (!bMenuOpen && !bChartOpen && !bKeysOpen)
		{
			const FVector2D Input(-HeldAxes.FindRef(NAME_MainSheet), HeldAxes.FindRef(NAME_Tiller));
			const FVector2D Step = Input.GetClampedToMaxSize(1.0).GetRotated(CameraYaw) * (1.25 * FMath::Min(DeltaSeconds, 0.25f));
			WalkPosition = bStern ? HR69Walk::MoveOnStern(WalkPosition, Step, PlatformPhase == 1.)
				: HR69Walk::Move(WalkPosition, Step);
		}
		const FTransform Root = BoatRoot->GetComponentTransform();
		const double EyeZ = bStern ? HR69Walk::DeckHeight(WalkPosition) + 1.53 : 1.43;
		const FVector Eye = FVector(WalkPosition.X, WalkPosition.Y, EyeZ) * CmPerMeter;
		Camera->SetWorldLocationAndRotation(Root.TransformPosition(Eye), Root.GetRotation() * FRotator(CameraPitch, CameraYaw, 0).Quaternion());
		Camera->SetFieldOfView(FMath::Clamp(USailingSettings::Get()->ChaseFov(), 98.f, 105.f));
		return;
	}
	// The helm's head: on the windward side of the cockpit, about 0.8 m above the seat (or the rail when hiking).
	const FBoatConfig& C = Boat.GetConfig();
	const FBoatState& S = Boat.GetState();
	const int32 N = FMath::Max(C.CrewCount, 1);
	const double X = C.CrewCG.X + 0.55 * (0.5 * (N - 1) - (N - 1));
	const FHullShape& H = C.Hulls[0];
	const double Rail = C.bMultihull ? FMath::Abs(C.Hulls.back().CenterY) + 0.2 : H.DeckHalfBeam(X);
	const double Sheer = C.bMultihull ? H.SheerZ + 0.1 : H.SheerHeight(X);
	const float Side = S.CrewOffset != 0.0 ? float(FMath::Sign(S.CrewOffset)) : float(S.WindwardSide);
	FVector Eye = FVector(X, Side * FMath::Max(Rail - 0.3, 0.25), Sheer + 0.85) * CmPerMeter;
	// Better, the helm's own head where the crew model put it (the eyes about 10 cm ahead of the head bone and 8 cm above
	// it): the guess above sat inside the trimmer on the wheel boats and the Hobie (docs/cockpit-eye/).
	USkeletalMeshComponent* Helm = Crew.Num() > 0 ? Crew.Last().Get() : nullptr;
	if (Helm && Helm->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		Eye = BoatRoot->GetComponentTransform().InverseTransformPositionNoScale(Helm->GetBoneLocation(TEXT("head"))) + FVector(10.f, 0.f, 8.f);
	}
	// Stand at the raised helm so the sightline clears the coachroof even with crew hidden.
	if (C.Type == EBoatType::Lagoon42) Eye = FVector(-2.62, 2.34, 3.68) * CmPerMeter;
	// A ship's wheel (the frigate's double wheel, about 1.8 m across) fills the view from behind its hub: the eye stands at
	// the weather side of it, clear of the rim, where her deck and sails show past it (Nov 30 2026). -SailingWheelEyeBehind
	// keeps the helm's own head.
	static SailingArgs::FCachedFlag WheelBehindArg(TEXT("SailingWheelEyeBehind"));
	if (C.HasSquareRig() && !WheelBehindArg.Get()) Eye.Y = Side * 115.f;
	// docs/cockpit-tack/: through a tack or gybe the helm's head drops under the boom and bobs with their steps, and the
	// trimmer crosses just ahead of it: the eye follows it steadied (FCockpitEye), keeping off the other heads and the
	// boom, and leads the look a little into the turn. -SailingCockpitRaw is the head as it was.
	static SailingArgs::FCachedFlag CockpitRawArg(TEXT("SailingCockpitRaw"));
	float LeadDeg = 0.f;
	if (!CockpitRawArg.Get())
	{
		const double Now = S.Time;
		if (CameraYaw != CockpitLastYaw) CockpitLookedAt = Now;
		CockpitLastYaw = CameraYaw;
		FCockpitEyeInput EI;
		EI.RawEye = Eye;
		EI.bCrossing = CrewFigures.Num() > 0 && CrewFigures.Last().Crossing.bActive;
		const FTransform Root = BoatRoot->GetComponentTransform();
		for (int32 K = 0; K + 1 < Crew.Num(); ++K)
		{
			// (a hidden crew's heads are not in the way: Settings > Show crew)
			if (Crew[K] && Crew[K]->IsVisible() && Crew[K]->GetBoneIndex(TEXT("head")) != INDEX_NONE) EI.Heads.Add(Root.InverseTransformPositionNoScale(Crew[K]->GetBoneLocation(TEXT("head"))));
		}
		// The boom over the eye: within 30 cm across of its line from the gooseneck, along its foot.
		const double Along = (C.MainLuffX * CmPerMeter - Eye.X) / FMath::Max(FMath::Cos(S.BoomAngle), 0.2);
		const double BoomY = (C.MainLuffX * CmPerMeter - Eye.X) * FMath::Tan(S.BoomAngle);
		EI.bBoomOver = !C.bMultihull && Along > 0.0 && Along < C.MainFootChord * CmPerMeter && FMath::Abs(Eye.Y - BoomY) < 30.0;
		EI.bBoomNear = !C.bMultihull && Along > 0.0 && Along < C.MainFootChord * CmPerMeter && FMath::Abs(Eye.Y - BoomY) < 100.0;
		EI.BoomUnderZ = (C.BoomZ - 0.05) * CmPerMeter;
		FCrewCockpitWell W;
		if (CrewCockpitWell(C, W)) { EI.MinX = FMath::Max(W.X0, H.SternX + 0.1) * CmPerMeter; EI.MaxX = W.X1 * CmPerMeter; }
		EI.TurnRate = S.AngularVelocity.Z;
		EI.bPlayerLooking = Now - CockpitLookedAt < 2.0;
		Eye = CockpitEye.Step(EI, FMath::Max(DeltaSeconds, 1e-3f), LeadDeg);
	}

	if (C.Type == EBoatType::HR69)
	{
		// Sit high on the aft seat to look over the wheel and through the windscreen.
		Eye.X = FMath::Min(Eye.X, -622.0);
		Eye.Z = FMath::Max(Eye.Z, 313.0);
	}

	// Accelerations felt at the head (the boat's, low-passed over 0.3 s): surging forward pushes the head back, a wave
	// lifting the boat sinks it a little; plus a head-bob the neck lets through. A few centimetres at most.
	const float Dt = FMath::Max(DeltaSeconds, 1e-3f);
	const FVector Vel(S.Velocity.X, S.Velocity.Y, S.Velocity.Z);
	const FVector Acc = (Vel - CockpitPrevVel) / Dt;
	CockpitPrevVel = Vel;
	CockpitAccel += (Acc - CockpitAccel) * FMath::Clamp(Dt / 0.3f, 0.f, 1.f);
	const FVector AccBoat = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(CockpitAccel);
	const FVector Target = (-AccBoat * 1.2f).GetClampedToMaxSize(10.f); // cm per m/s^2, at most 10 cm
	CockpitHead += (Target - CockpitHead) * FMath::Clamp(Dt / 0.15f, 0.f, 1.f);

	// The head stays nearly upright as the boat heels: it leans a third of the heel, at most 8 degrees, so the
	// horizon tilts the way it does to a sailor (the heel lesson) without the instruments sliding off.
	const float Heel = float(FMath::RadiansToDegrees(Boat.GetTelemetry().Heel));
	CockpitRoll += (FMath::Clamp(Heel * 0.33f, -8.f, 8.f) - CockpitRoll) * FMath::Clamp(Dt / 0.4f, 0.f, 1.f);
	const FTransform BoatXf = BoatRoot->GetComponentTransform();
	const FVector World = BoatXf.TransformPosition(Eye + CockpitHead);
	// Feedback #26 (QA on #787): the heading and pitch she is drawn at (between her steps), not her last step's, or the
	// view turned up to a step ahead of the cockpit it sits in (a shake of a third of a degree in a tack).
	const FRotator DrawnOff = DrawnRotationOffset();
	const float Yaw = float(FMath::RadiansToDegrees(Boat.GetTelemetry().Heading)) + DrawnOff.Yaw + (bDemo ? 0.f : CameraYaw) + LeadDeg;
	// You are the helm: the helm's own figure is not drawn from inside it, but still posed (its head is the eye).
	if (Helm)
	{
		Helm->SetVisibility(false, true);
		Helm->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	const float Pitch = FMath::Clamp(CameraPitch, -45.f, 30.f) + 0.3f * (float(FMath::RadiansToDegrees(Boat.GetTelemetry().Pitch)) - DrawnOff.Pitch);   // (telemetry pitch is bow-down)
	Camera->SetWorldLocationAndRotation(World, FRotator(Pitch, Yaw, -CockpitRoll * Side));
	const float Fov = USailingSettings::Get()->ChaseFov();
	Camera->SetFieldOfView(C.Type == EBoatType::HR69 ? FMath::Max(Fov, 95.f) : Fov - 10.f);
}

void ASailboatPawn::EnterMountedView(ChaseCamera::EView View)
{
	if (!Camera || !ChaseCamera::IsMounted(View)) return;
	MountedView = View;
	ViewMount = ChaseCamera::MountFor(View, Boat.GetConfig());
	MountFov = ViewMount.FovDeg;
	bMountStarted = false;
	// (placed in the world each frame, as the helm view's head is; the look starts on the mount's own aim)
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	CameraBoom->bEnableCameraRotationLag = false;
	CameraYaw = 0.f;
	CameraPitch = 0.f;
	MarkCameraCut();   // docs/camera-cut/: a new mount is a cut (also mount to mount)
	UpdateMountedCamera(0.f);
}

void ASailboatPawn::LeaveMountedView()
{
	if (!IsMountedView()) return;
	MountedView = ChaseCamera::EView::Chase;
	bMountStarted = false;
	MarkCameraCut();   // docs/camera-cut/: off the mount (to the helm or the chase) is a cut
	if (!Camera) return;
	Camera->SetUsingAbsoluteLocation(false);
	Camera->SetUsingAbsoluteRotation(false);
	Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	Camera->SetFieldOfView(USailingSettings::Get()->ChaseFov());
}

void ASailboatPawn::UpdateMountedCamera(float DeltaSeconds)
{
	// Camera views slice 4 (docs/camera-views/): the mount from her config each frame (a boat change keeps the view), the
	// player's look as an offset from its aim that eases back after a while (Settings > Camera returns behind), the wheel's zoom.
	if (!IsMountedView() || !Camera || !BoatRoot) return;
	ViewMount = ChaseCamera::MountFor(MountedView, Boat.GetConfig());
	const float Dt = FMath::Max(DeltaSeconds, 0.f);
	if (LastLookSeconds > 0.0 && USailingSettings::Get()->bCameraRecentre && !bDemo)
	{
		const float SinceLook = float(FPlatformTime::Seconds() - LastLookSeconds);
		CameraYaw = ChaseCamera::RecentreYaw(CameraYaw, Dt, SinceLook);
		CameraPitch = ChaseCamera::RecentreYaw(CameraPitch, Dt, SinceLook);
	}
	const FTransform Xf = BoatRoot->GetComponentTransform();
	const FRotator BoatRot = Xf.Rotator();
	FVector Location;
	FRotator Rotation;
	if (ViewMount.bOnboard)
	{
		// On her: the lens rides the mount; its horizon follows a third of her heel and pitch (motion sickness: the helm
		// view's share), its aim her own (the masthead looks at her deck wherever the masthead has swung to).
		Location = Xf.TransformPosition(ViewMount.LocationM * CmPerMeter);
		if (ViewMount.bAim) Rotation = (Xf.TransformPosition(ViewMount.AimM * CmPerMeter) - Location).Rotation();
		else Rotation = FRotator(ViewMount.MountPitchDeg + ViewMount.RollShare * BoatRot.Pitch, BoatRot.Yaw + ViewMount.MountYawDeg, 0.f);
		Rotation.Roll = ViewMount.RollShare * BoatRot.Roll;
		Rotation.Yaw += CameraYaw;
	}
	else
	{
		// Off her: her heading followed with a lag (the yaw in the waves smoothed), on her leeward side, which changes only
		// after she has held a new tack a few seconds, swinging round her stern; at her mean waterline's height. The look
		// orbits it round her.
		const FVector Origin = Xf.GetLocation();
		const float Leeward = Boat.GetState().WindwardSide >= 0 ? -1.f : 1.f;
		if (!bMountStarted)
		{
			MountLeeward = Leeward;
			MountBearing = ChaseCamera::SideBearingDeg(ViewMount, MountLeeward);
			MountHeading = float(BoatRot.Yaw);
			MountWaterZ = float(Origin.Z);
			MountOtherTackS = 0.f;
			bMountStarted = true;
		}
		MountOtherTackS = Leeward != MountLeeward ? MountOtherTackS + Dt : 0.f;
		if (MountOtherTackS > ChaseCamera::SideHoldS)
		{
			MountLeeward = Leeward;
			MountOtherTackS = 0.f;
		}
		MountBearing = ChaseCamera::EaseBearing(MountBearing, ChaseCamera::SideBearingDeg(ViewMount, MountLeeward), Dt, ChaseCamera::SideSwingTauS);
		const float Follow = Dt > 0.f ? 1.f - FMath::Exp(-Dt / FMath::Max(ViewMount.FollowTauS, 0.05f)) : 0.f;
		MountHeading = FMath::UnwindDegrees(MountHeading + FMath::UnwindDegrees(float(BoatRot.Yaw) - MountHeading) * Follow);
		MountWaterZ += (float(Origin.Z) - MountWaterZ) * (Dt > 0.f ? 1.f - FMath::Exp(-Dt / 1.5f) : 0.f);
		const float Bearing = FMath::DegreesToRadians(MountHeading + MountBearing + CameraYaw);
		const double Range = double(ViewMount.RangeM) * CmPerMeter;
		Location = FVector(Origin.X + Range * FMath::Cos(Bearing), Origin.Y + Range * FMath::Sin(Bearing), MountWaterZ + double(ViewMount.HeightM) * CmPerMeter);
		Rotation = (FVector(Origin.X, Origin.Y, MountWaterZ + double(ViewMount.AimUpM) * CmPerMeter) - Location).Rotation();
		Rotation.Roll = 0.f;
	}
	Rotation.Pitch = FMath::Clamp(Rotation.Pitch + double(CameraPitch), -89.0, 60.0);
	Camera->SetWorldLocationAndRotation(Location, Rotation);
	Camera->SetFieldOfView(MountFov);
}

void ASailboatPawn::UpdateCameraBuffet(float DeltaSeconds)
{
	// Storm look (docs/storm-look/camera-buffet/): the slams and seas UpdateBoatWetness saw this frame, and the wind on the
	// camera, shake the view a little (FCameraBuffet). Settings > Camera shake turns it off; it never runs in photo mode,
	// the capture mode or a measured run (benches and stills stay steady). The chase camera sits at its arm's end with
	// nothing else in its relative transform; the cockpit view is placed each frame, so the shake is added after it.
	static SailingArgs::FCachedFlag NoShakeArg(TEXT("SailingNoCameraShake"));
	// (the drone and the chase boat aren't on her: they don't shake)
	const bool bOn = USailingSettings::Get()->bCameraShake && !USailingSettings::IsMeasuring() && !IsCaptureMode() && !bPhoto && !bWatching
		&& !NoShakeArg.Get() && Camera && !(IsMountedView() && !ViewMount.bOnboard);
	if (!bOn)
	{
		if (bBuffetApplied && Camera && !IsCameraPlaced()) Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		bBuffetApplied = false;
		CameraBuffet.Reset();
		return;
	}
	FCameraBuffetInput In;
	In.Dt = DeltaSeconds;
	In.Time = Boat.GetState().Time;
	In.SlamClosingMs = BuffetSlamClosing;
	In.GreenWaterM = BuffetGreenM;
	In.ApparentWindMs = Boat.GetTelemetry().ApparentWindSpeed;
	CameraBuffet.Step(In);
	const FVector Offset = FVector(CameraBuffet.OffsetX, CameraBuffet.OffsetY, CameraBuffet.OffsetZ) * CmPerMeter;
	const FRotator Turn(float(CameraBuffet.PitchDeg), float(CameraBuffet.YawDeg), float(CameraBuffet.RollDeg));
	if (IsCameraPlaced())
	{
		Camera->AddLocalOffset(Offset);
		Camera->AddLocalRotation(Turn);
	}
	else Camera->SetRelativeLocationAndRotation(Offset, Turn);
	bBuffetApplied = true;
}

void ASailboatPawn::UpdatePhotoLens()
{
	// Photo mode is a camera: a full-frame sensor focused by the panel (centre, the boat or a set distance) at its
	// aperture (f/2.8 to start, as before), exposure added to the metered bias, the panel's vignette, grain and look, and
	// the lens profile from Visual V1 (barrel distortion, vignetting and fringing, M_LensDistortion). docs/photo-mode/pc/.
	if (!FreeCam) return;
	UCameraComponent* Lens = FreeCam->GetCamera();
	FPostProcessSettings& PP = Lens->PostProcessSettings;
	const FPhotoSettings& S = PhotoSettings;
	const FVector Eye = Lens->GetComponentLocation();
	float Want = float(FVector::Dist(Eye, BoatRoot->GetComponentLocation())) / 100.f;
	if (S.Focus == EPhotoFocus::Manual) Want = S.ManualFocusM;
	else if (S.Focus == EPhotoFocus::Auto)
	{
		// What the centre of the frame sees: the first thing a trace meets, else the water (which has no collision)
		// under a camera looking down, else far off.
		const FVector Dir = Lens->GetForwardVector();
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PhotoFocus), false, FreeCam);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * 500000.0, ECC_Visibility, Q)) Want = Hit.Distance / 100.f;
		else
		{
			const double AboveM = SailingFrame::ToMapCm(GetWorld(), Eye).Z / 100.0 - FreeCam->WaveHeightAt(Eye);
			Want = Dir.Z < -0.01 ? float(FMath::Max(AboveM, 0.1) / -Dir.Z) : 2000.f;
		}
		Want = FMath::Min(Want, 2000.f);
	}
	// Eased like a lens motor (a fifth of a second), in log distance so near and far settle alike.
	const float Dt = FMath::Clamp(float(GetWorld()->GetDeltaSeconds()), 0.f, 0.1f);
	PhotoFocusM = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(PhotoFocusM, 0.1f)), FMath::Loge(FMath::Max(Want, 0.1f)), FMath::Clamp(Dt / 0.2f, 0.f, 1.f)));
	const bool bDof = S.ApertureStop < PhotoMath::NumApertures;
	PP.bOverride_DepthOfFieldFocalDistance = PP.bOverride_DepthOfFieldFstop = PP.bOverride_DepthOfFieldSensorWidth = true;
	PP.DepthOfFieldFocalDistance = bDof ? PhotoFocusM * 100.f : 0.f;   // 0 turns the depth of field off
	PP.DepthOfFieldFstop = PhotoMath::Aperture(S.ApertureStop);
	PP.DepthOfFieldSensorWidth = 36.f;
	// Exposure on top of the meter (never in place of it: Bean's band and Settings > Brightness stay under it).
	const ASailingEnvironment* Env = nullptr;
	if (TActorIterator<ASailingEnvironment> It(GetWorld()); It) Env = *It;   // (a for loop that breaks at once is an error under clang: -Wunreachable-code-loop-increment)
	const FPostProcessSettings* Scene = Env ? Env->GetSceneLook() : nullptr;
	if (Scene && !PhotoSettings.bLookTaken)
	{
		// The panel's vignette and grain start where the scene's look has them (the cinematic grade's on High).
		PhotoSettings.bLookTaken = true;
		PhotoSettings.Vignette = FMath::RoundToFloat((Scene->bOverride_VignetteIntensity ? Scene->VignetteIntensity : 0.4f) * 10.f) / 10.f;
		PhotoSettings.Grain = FMath::RoundToFloat((Scene->bOverride_FilmGrainIntensity ? Scene->FilmGrainIntensity : 0.f) * 10.f) / 10.f;
	}
	PP.bOverride_AutoExposureBias = Scene != nullptr && S.ExposureEV != 0.f;
	if (Scene) PP.AutoExposureBias = Scene->AutoExposureBias + S.ExposureEV;
	PP.bOverride_VignetteIntensity = PP.bOverride_FilmGrainIntensity = true;
	PP.VignetteIntensity = S.Vignette;
	PP.FilmGrainIntensity = S.Grain;
	PP.bOverride_ColorSaturation = S.Look == EPhotoLook::Mono;
	PP.ColorSaturation = FVector4(1.0, 1.0, 1.0, S.Look == EPhotoLook::Mono ? 0.0 : 1.0);
	if (LensDistortionAsset && !PP.WeightedBlendables.Array.ContainsByPredicate([&](const FWeightedBlendable& B) { return B.Object == LensDistortionAsset; }))
	{
		PP.AddBlendable(LensDistortionAsset, 1.f);
	}
	UpdatePhotoHullClip();
}

bool ASailboatPawn::PhotoHighTier()
{
	return USailingSettings::Get()->Quality >= ESailingQuality::High;
}

void ASailboatPawn::StepPhotoPanel(FName Action)
{
	// Camera views slice 3: the bumpers (Page Up/Down) change the tab, the D-pad's up and down (the arrows) the row on
	// it, its sides the value. With the panel closed, or X held, the D-pad's up and down set the speed instead, and a
	// bumper opens the panel where it was.
	const bool bRowKey = Action == TEXT("PhotoRowDown") || Action == TEXT("PhotoRowUp");
	if (bRowKey && (!bPhotoPanelOpen || IsPhotoAltHeld()))
	{
		StepPhotoSpeed(Action == TEXT("PhotoRowUp") ? 1 : -1);
		return;
	}
	const bool bPageKey = Action == TEXT("PhotoPageNext") || Action == TEXT("PhotoPagePrev");
	if (!bPhotoPanelOpen)
	{
		if (bPageKey) { bPhotoPanelOpen = true; bPhotoHideHints = false; }
		return;   // (closed, the value keys and the reset do nothing: nothing changes out of sight)
	}
	if (bRowKey) PhotoRow = PhotoMath::StepRowOnPage(PhotoRow, Action == TEXT("PhotoRowDown") ? 1 : -1);
	else if (bPageKey)
	{
		const int32 Page = (PhotoMath::PageOf(PhotoRow) + (Action == TEXT("PhotoPageNext") ? 1 : PhotoMath::NumPages - 1)) % PhotoMath::NumPages;
		PhotoRow = PhotoMath::FirstRowOf(Page);
	}
	else if (Action == TEXT("PhotoResetTab") && FreeCam)
	{
		// R (the right stick's click, held): this tab's rows back as photo mode opens them.
		UCameraComponent* Lens = FreeCam->GetCamera();
		float Fov = Lens->FieldOfView, Roll = FreeCam->GetRollDeg();
		const FPhotoSettings Was = PhotoSettings;
		PhotoMath::ResetPage(PhotoSettings, PhotoMath::PageOf(PhotoRow), Fov, Roll, Camera->FieldOfView);
		Lens->SetFieldOfView(FMath::Clamp(Fov, 10.f, 110.f));
		FreeCam->SetRollDeg(Roll);
		if (PhotoSettings.bHideMyBoat != Was.bHideMyBoat || PhotoSettings.bHideOthers != Was.bHideOthers || PhotoSettings.bHideCrew != Was.bHideCrew
			|| PhotoSettings.SunHour != Was.SunHour) ApplyPhotoScene(true);
		UpdatePhotoLens();
		SAIL_LOG(Display, TEXT("Photo panel: %s tab reset"), PhotoMath::PageName(PhotoMath::PageOf(PhotoRow)));
		return;
	}
	else if (Action == TEXT("PhotoResetTab")) return;
	else if (FreeCam)
	{
		UCameraComponent* Lens = FreeCam->GetCamera();
		float Fov = Lens->FieldOfView, Roll = FreeCam->GetRollDeg();
		const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		const float Clock = GM ? float(GM->GetWeatherState().HourOfDay) : 12.f;
		const FPhotoSettings Was = PhotoSettings;
		PhotoMath::StepRow(PhotoSettings, PhotoRow, Action == TEXT("PhotoValueUp") ? 1 : -1, Fov, Roll, PhotoHighTier(), Clock);
		Lens->SetFieldOfView(FMath::Clamp(Fov, 10.f, 110.f));
		FreeCam->SetRollDeg(Roll);
		if (PhotoSettings.bHideMyBoat != Was.bHideMyBoat || PhotoSettings.bHideOthers != Was.bHideOthers || PhotoSettings.bHideCrew != Was.bHideCrew
			|| PhotoSettings.SunHour != Was.SunHour) ApplyPhotoScene(true);
	}
	if (FreeCam)
	{
		SAIL_LOG(Display, TEXT("Photo panel: %s = %s"), PhotoMath::RowLabel(PhotoRow),
			*PhotoMath::RowValue(PhotoSettings, PhotoRow, FreeCam->GetCamera()->FieldOfView, FreeCam->GetRollDeg(), PhotoFocusM, PhotoHighTier()));
	}
}

void ASailboatPawn::SelectPhotoRow(EPhotoRow Row)
{
	if (!bPhoto || !bPhotoPanelOpen || Row >= EPhotoRow::Count) return;
	PhotoRow = Row;
}

void ASailboatPawn::SelectPhotoPage(int32 Page)
{
	if (!bPhoto || !bPhotoPanelOpen || Page < 0 || Page >= PhotoMath::NumPages) return;
	if (PhotoMath::PageOf(PhotoRow) != Page) PhotoRow = PhotoMath::FirstRowOf(Page);
}

void ASailboatPawn::StepPhotoValue(int32 Dir)
{
	if (bPhoto && bPhotoPanelOpen) StepPhotoPanel(Dir > 0 ? FName(TEXT("PhotoValueUp")) : FName(TEXT("PhotoValueDown")));
}

bool ASailboatPawn::IsPhotoAltHeld() const
{
	return bPhoto && HeldAxes.FindRef(TEXT("PhotoAlt")) > 0.5f;
}

void ASailboatPawn::StepPhotoSpeed(int32 Dir)
{
	// The base speed in eight steps; in orbit, the distance. Held keys repeat.
	if (!FreeCam || FPlatformTime::Seconds() < NextPhotoSpeedStep) return;
	FreeCam->StepSpeed(Dir > 0 ? 1 : -1);
	NextPhotoSpeedStep = FPlatformTime::Seconds() + 0.15;
	PhotoReadoutUntil = FPlatformTime::Seconds() + 2.0;
	if (FreeCam->GetMode() == EFreeCameraMode::Fly && USailingSettings::Get()->PhotoSpeed != FreeCam->GetSpeedIndex())
	{
		USailingSettings::Get()->PhotoSpeed = FreeCam->GetSpeedIndex();   // kept for the next photo session
		USailingSettings::Get()->Save();
	}
}

void ASailboatPawn::UpdatePhotoPointer()
{
	// Alt held on a keyboard (camera views slice 3): the pointer comes out over the panel, to click a tab, a row or a
	// value's arrows; let go, the mouse looks again. On a pad, X is the camera modifier and the pointer stays away.
	APlayerController* PC = Cast<APlayerController>(GetController());
	const ASailingHUD* Hud = PC ? PC->GetHUD<ASailingHUD>() : nullptr;
	const bool bWant = bPhoto && bPhotoPanelOpen && IsPhotoAltHeld() && !SailUI::UsingGamepad() && !(Hud && Hud->IsFrontEndOpen());
	if (bWant == bPhotoPointer || !PC) return;
	bPhotoPointer = bWant;
	PC->SetShowMouseCursor(bWant);
	if (bWant)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

bool ASailboatPawn::CrewShown() const
{
	// A square-rigged ship (the frigate Commonwealth) draws no crew at all, whatever Settings > Show crew or
	// -SailingShowCrew says, and on AI ships and the ghost too (Bean, Nov 28 2026: "the frigate can not have crew ... not
	// needed for mvp"). Her watch's figures are still built and placed (the cockpit eye reads the helm's head), only never drawn.
	if (Boat.GetConfig().HasSquareRig()) return false;
	return bTrafficBoat || bGhost || USailingSettings::Get()->IsShowCrew();
}

void ASailboatPawn::UpdateCrewShown()
{
	// Hide, never delete: the figures keep sailing the boat (the physics' crew weight, hiking, trim and stations never
	// read them), so switching back mid-sail just draws them again. Hidden, the helm stays posed (the cockpit view and the
	// onboard capture camera read its head bone) while the others skip their animation; crew falls stand down.
	if ((bTrafficBoat || bGhost) && !Boat.GetConfig().HasSquareRig()) return;   // (an AI ship or ghost frigate hides hers too)
	const bool bShow = CrewShown() && !bPhotoHidCrew;
	USkeletalMeshComponent* Signature = Crew.Num() > 0 ? Crew.Last().Get() : nullptr;
	if (bShow == bCrewShownApplied && Signature == CrewShownFor.Get()) return;
	const bool bWasHidden = !bCrewShownApplied;
	bCrewShownApplied = bShow;
	CrewShownFor = Signature;
	for (int32 I = 0; I < Crew.Num(); ++I)
	{
		USkeletalMeshComponent* Figure = Crew[I];
		if (!Figure) continue;
		const bool bHelm = I == Crew.Num() - 1;
		// (the cockpit view hides the helm itself; a hidden crew hides it here too: a ship's wheel view is the walker's camera,
		// which never hid it, so the frigate's helm stood drawn beside the wheel eye, Dec 3 2026)
		if (!(bCockpit && bHelm) || !bShow) Figure->SetVisibility(bShow, true);
		if (!bShow) Figure->VisibilityBasedAnimTickOption = bHelm ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones : EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		else if (bWasHidden) Figure->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	}
	// Hidden mid-fall: the recovery path (bodies back on their animation) and the fall forgotten.
	if (!bShow && bCrewFalls) { StandCrewUp(); CrewFalls.Reset(); }
	SAIL_LOG(Display, TEXT("Crew figures %s (%d)"), bShow ? TEXT("shown") : TEXT("hidden"), Crew.Num());
}

void ASailboatPawn::ApplyPhotoScene(bool bOn)
{
	// The panel's Scene page: my boat, the other boats, the crew hidden, and the time of day drawn. All of it drops on
	// the way out of photo mode (the world is held meanwhile, so no boat comes or goes). Only what the panel hid is shown
	// again (a ghost that was off stays off).
	const FPhotoSettings& S = PhotoSettings;
	static SailingArgs::FCachedFlag HideBoatArg(TEXT("SailingHideBoat"));
	const bool bHideMine = bOn && S.bHideMyBoat, bHideOthers = bOn && S.bHideOthers, bHideCrew = bOn && (S.bHideCrew || S.bHideMyBoat);
	if (bHideMine != bPhotoHidMine) SetActorHiddenInGame(bHideMine || HideBoatArg.Get());
	if (bHideCrew != bPhotoHidCrew) for (const TObjectPtr<USkeletalMeshComponent>& C : Crew) if (C) C->SetVisibility(!bHideCrew && CrewShown(), true);
	if (bHideOthers && PhotoHidden.IsEmpty())
	{
		auto Hide = [this](AActor* A) { if (A != this && !A->IsHidden()) { A->SetActorHiddenInGame(true); PhotoHidden.Add(A); } };
		for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It) Hide(*It);
		for (TActorIterator<APowerVesselActor> It(GetWorld()); It; ++It) Hide(*It);
	}
	else if (!bHideOthers)
	{
		for (const TWeakObjectPtr<AActor>& A : PhotoHidden) if (A.IsValid()) A->SetActorHiddenInGame(false);
		PhotoHidden.Reset();
	}
	bPhotoHidMine = bHideMine;
	bPhotoHidCrew = bHideCrew;
	if (ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>()) GM->SetDrawnHourOverride(bOn ? S.SunHour : -1.0);
}

void ASailboatPawn::UpdatePhotoHullClip()
{
	// With my boat hidden, the water's hull clip would leave her shape cut in the sea: switch it off (HullClipA's w, as
	// -SailingNoHullClip does). The water sets it each tick; the pawn ticks after the water while photo mode is open.
	if (!bPhoto || !PhotoSettings.bHideMyBoat) return;
	for (TActorIterator<AWaterSurface> It(GetWorld()); It; ++It)
	{
		TSet<UMaterialInstanceDynamic*> Done;
		TInlineComponentArray<UPrimitiveComponent*> Prims(*It);
		for (UPrimitiveComponent* Prim : Prims)
		{
			for (int32 I = 0; I < Prim->GetNumMaterials(); ++I)
			{
				UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Prim->GetMaterial(I));
				if (!M || Done.Contains(M)) continue;
				Done.Add(M);
				FLinearColor A;
				if (M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("HullClipA")), A) && A.A != 0.f)
				{
					M->SetVectorParameterValue(TEXT("HullClipA"), FLinearColor(A.R, A.G, A.B, 0.f));
				}
			}
		}
	}
}

void ASailboatPawn::SetPhoto(bool bOn)
{
	if (bOn == bPhoto) return;
	if (bOn && bWatching) SetWatching(false);
	bPhoto = bOn;
	APlayerController* PC = Cast<APlayerController>(GetController());
	// Online readiness rule 9: the hold is the game mode's single switch, so the traffic, the weather, the tide and the
	// water's time stop with the boat (before, only the boat stopped: it returns early from Tick in photo mode).
	if (ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>()) GM->SetWorldHeld(bOn);
	HeldAxes.Reset(); // the two contexts' keys overlap: nothing held carries across
	// The panel's scene settings (hidden boats, the drawn hour) hold while photo mode is open and drop when it closes;
	// the pawn ticks after the water meanwhile, so a hidden boat's hull clip stays off (UpdatePhotoHullClip).
	ApplyPhotoScene(bOn);
	for (TActorIterator<AWaterSurface> It(GetWorld()); It; ++It)
	{
		if (bOn) AddTickPrerequisiteActor(*It); else RemoveTickPrerequisiteActor(*It);
	}
	if (bOn)
	{
		// docs/photo-freefly/: a free camera (AFreeCamera) where the chase camera is, the same lens and grade; the view
		// blends over to it, so it opens without a jump. Its leash and orbit are about the boat.
		if (EnsureFreeCamera())
		{
			FreeCam->Limits = FFreeCameraLimits();
			FreeCam->SetAnchor(this, CameraBoom->GetComponentLocation() - GetActorLocation());
			// Camera views slice 2 (Bean's pick): it opens orbiting the boat from where the view was, at the speed step
			// last chosen; Y (or Tab) lets it fly free.
			FreeCam->SetMode(EFreeCameraMode::Orbit);
			FreeCam->SnapTo(ViewLocation(), Camera->GetComponentRotation());
			FreeCam->SetSpeedIndex(USailingSettings::Get()->PhotoSpeed);
			UCameraComponent* Lens = FreeCam->GetCamera();
			Lens->PostProcessSettings = Camera->PostProcessSettings;
			Lens->PostProcessBlendWeight = Camera->PostProcessBlendWeight;
			Lens->SetFieldOfView(Camera->FieldOfView);
			PhotoFocusM = float(FVector::Dist(ViewLocation(), BoatRoot->GetComponentLocation())) / 100.f;
			UpdatePhotoLens();
			if (PC) PC->SetViewTargetWithBlend(FreeCam, 0.3f);
		}
		PhotoHintUntil = FPlatformTime::Seconds() + 5.0;
		PhotoReadoutUntil = PhotoHintUntil;
		// (B closes the panel, then leaves: each visit starts with it open, or closed in the Off UI mode, where a tap of
		// View or H opens it)
		bPhotoPanelOpen = SailUI::UiMode() != SailUI::EUiMode::Off;
		bPhotoHideHints = false;
	}
	else if (PC)
	{
		// Back on the chase camera (untouched while flying), the boat where she was.
		PC->SetViewTargetWithBlend(this, 0.3f);
	}
	HeldAxes.FindOrAdd(TEXT("PhotoAlt")) = 0.f;   // (a release while the context changes never arrives)
	UpdatePhotoPointer();
	ApplyMappingContexts();
}

AFreeCamera* ASailboatPawn::EnsureFreeCamera()
{
	if (!FreeCam)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FreeCam = GetWorld()->SpawnActor<AFreeCamera>(ViewLocation(), Camera->GetComponentRotation(), Params);
	}
	return FreeCam;
}

void ASailboatPawn::SetShowroomStage(EShowroomStage Stage, bool bRelocate)
{
	if (bTrafficBoat || bGhost) return;
	const EShowroomStage Prev = ShowroomStage;
	if (Stage == Prev)
	{
		return;
	}
	ShowroomStage = Stage;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (Stage == EShowroomStage::None)
	{
		// Back on the chase camera, the boat held still where she is.
		bShowroomPose = false;
		if (PC && FreeCam && PC->GetViewTarget() == FreeCam) PC->SetViewTargetWithBlend(this, 0.6f, VTBlend_EaseInOut, 2.f);
		return;
	}
	if (Prev == EShowroomStage::None)
	{
		// Her spot: where she is, or (in the front end) open water near it when she is in her slip or close to the shore.
		const Vec3 O = Boat.OriginPosition();
		ShowroomSpot = FVector2D(O.X, O.Y);
		const double Twa = Boat.GetTelemetry().TrueWindAngle;
		ShowroomSide = Twa < 0.0 ? -1.0 : 1.0;
		ShowroomYaw = float(GetActorRotation().Yaw);
		const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		if (bRelocate && GM && GM->GetLake().IsLoaded())
		{
			const Sailing::FLakeTerrain& Terrain = GM->GetLake().Terrain;
			const FVector2D Open = SailShowroom::FindOpenWater([&Terrain](double X, double Y) { return Terrain.HeightAt(X, Y); }, O.X, O.Y);
			if (IsTiedUp() || !Open.Equals(ShowroomSpot, 0.5))
			{
				ShowroomSpot = Open;
				ShowroomYaw = float(GetWind().GetParams().FromDegrees - 70.0 * ShowroomSide);
				bShowroomPose = true;
				ResetBoat();
				SAIL_LOG(Display, TEXT("Showroom: moved to open water at (%.0f, %.0f)"), ShowroomSpot.X, ShowroomSpot.Y);
			}
		}
		ShowroomPilot = Sailing::FAutopilot();
		ShowroomPilot.MaxTiller = 0.6;
		if (EnsureFreeCamera())
		{
			FreeCam->Limits = FFreeCameraLimits();
			FreeCam->Limits.WaterClearM = 0.5; // the showroom's floor: half a metre over the waves
			FreeCam->GetCamera()->PostProcessSettings = Camera->PostProcessSettings;
			FreeCam->GetCamera()->SetFieldOfView(Camera->FieldOfView);
			FreeCam->SnapTo(ViewLocation(), Camera->GetComponentRotation());
			ApplyShowroomFraming(false);
			if (PC) PC->SetViewTargetWithBlend(FreeCam, 0.6f, VTBlend_EaseInOut, 2.f);
		}
		return;
	}
	ApplyShowroomFraming(false);
}

void ASailboatPawn::ApplyShowroomFraming(bool bKeepYaw)
{
	if (!FreeCam || ShowroomStage == EShowroomStage::None) return;
	// Inputs/ui-showroom/brief.md section 3: the showroom orbits the rig at 0.4 of its height from about 2.4 lengths (9 to
	// 40 m, zoom 0.6x to 1.6x), 3 to 35 deg above the water, from the starboard quarter, turning slowly when left alone;
	// the weather framing stands off about 4 lengths, higher, with the boat to the right of the panel and more sky.
	const FBoatConfig& C = Boat.GetConfig();
	FreeCam->SetAnchor(this, FVector(0.f, 0.f, float(C.MastheadZ) * 0.4f * CmPerMeter));
	const float Heading = float(GetActorRotation().Yaw);
	FFreeCameraOrbit O;
	O.EaseSeconds = 0.6f;
	if (ShowroomStage == EShowroomStage::Boat)
	{
		const float D = FMath::Clamp(float(C.LengthOverall) * 2.4f, 9.f, 40.f) * CmPerMeter;
		O.DistanceCm = D;
		O.MinDistanceCm = 0.6f * D;
		O.MaxDistanceCm = 1.6f * D;
		O.PitchDeg = -12.f;
		O.MinPitchDeg = -35.f;
		O.MaxPitchDeg = -3.f;
		O.YawDeg = Heading + 135.f + 180.f; // the camera on her starboard quarter, looking at her
		O.SpinDegPerSec = bShowroomSpin ? 6.f : 0.f;
		O.SpinIdleSeconds = 4.f;
	}
	else
	{
		const float D = FMath::Clamp(float(C.LengthOverall) * 4.f, 20.f, 90.f) * CmPerMeter;
		O.DistanceCm = D;
		O.MinDistanceCm = 0.7f * D;
		O.MaxDistanceCm = 1.5f * D;
		O.PitchDeg = -4.f;
		O.MinPitchDeg = -20.f;
		O.MaxPitchDeg = 10.f;
		O.YawDeg = Heading + 120.f + 180.f;
		O.LateralOffsetCm = -0.3f * D; // the pivot left of the view: the boat sits right of the panel
		O.UpOffsetCm = 0.12f * D;      // and the sky takes more of the frame
	}
	if (bKeepYaw && FreeCam->GetMode() == EFreeCameraMode::Orbit) O.YawDeg = float(FreeCam->GetActorRotation().Yaw);
	FreeCam->SetOrbit(O);
}

void ASailboatPawn::ShowroomLook(const FVector2D& DeltaDeg)
{
	if (FreeCam && ShowroomStage != EShowroomStage::None && FreeCam->GetMode() == EFreeCameraMode::Orbit) FreeCam->AddLook(DeltaDeg);
}

void ASailboatPawn::ShowroomZoom(int32 Notches)
{
	if (FreeCam && ShowroomStage != EShowroomStage::None && FreeCam->GetMode() == EFreeCameraMode::Orbit) FreeCam->StepSpeed(Notches);
}

void ASailboatPawn::ShowroomResetView()
{
	ApplyShowroomFraming(false);
}

void ASailboatPawn::SetShowroomAutoSpin(bool bOn)
{
	bShowroomSpin = bOn;
	if (!FreeCam || ShowroomStage != EShowroomStage::Boat || FreeCam->GetMode() != EFreeCameraMode::Orbit) return;
	// Only the spin changes: the camera keeps the yaw, pitch and distance it has now (SetOrbit eases to what it is given).
	FFreeCameraOrbit O = FreeCam->GetOrbit();
	O.SpinDegPerSec = bOn ? 6.f : 0.f;
	const FRotator R = FreeCam->GetActorRotation();
	O.YawDeg = float(R.Yaw);
	O.PitchDeg = float(R.Pitch);
	O.DistanceCm = float(FVector::Distance(FreeCam->GetActorLocation(), FreeCam->GetPivot()));
	FreeCam->SetOrbit(O);
}

float ASailboatPawn::GetShowroomViewBearing() const
{
	if (!FreeCam || ShowroomStage == EShowroomStage::None) return 0.f;
	// The camera looks at her along its yaw, so it stands on the opposite bearing.
	return SailingAngles::WrapDegrees(float(FreeCam->GetActorRotation().Yaw) + 180.f - float(GetActorRotation().Yaw));
}

void ASailboatPawn::ShowBoat(int32 Type)
{
	Type = FMath::Clamp(Type, 0, int32(EBoatType::Count) - 1);
	if (ShowroomLoad.IsValid() && ShowroomLoadType == Type) return;
	if (ShowroomLoad.IsValid()) { ShowroomLoad->CancelHandle(); ShowroomLoad.Reset(); }
	if (Type == GetBoatTypeIndex()) return;
	ShowroomLoadType = Type;
	ShowroomLoadStart = FPlatformTime::Seconds();
	// Inputs/ui-showroom/brief.md section 5: her meshes load off the game thread, then she is built in place.
	const TArray<FSoftObjectPath> Paths = ModelAssetPaths(EBoatType(Type));
	if (Paths.Num() > 0) ShowroomLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &ASailboatPawn::FinishShowroomSwap));
	if (!ShowroomLoad.IsValid() || ShowroomLoad->HasLoadCompleted()) FinishShowroomSwap();
}

void ASailboatPawn::FinishShowroomSwap()
{
	if (ShowroomLoadType < 0) return;
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || IsActorBeingDestroyed()) { ShowroomLoadType = -1; ShowroomLoad.Reset(); return; }
	const int32 Type = ShowroomLoadType;
	ShowroomLoadType = -1;
	const double Loaded = FPlatformTime::Seconds();
	// In place: where she is now, on her heading (or the showroom's spot when she is on a stage).
	if (!bShowroomPose)
	{
		const Vec3 O = Boat.OriginPosition();
		ShowroomSpot = FVector2D(O.X, O.Y);
		ShowroomYaw = float(GetActorRotation().Yaw);
	}
	const bool bWasPose = bShowroomPose;
	bShowroomPose = true;
	SetBoat(Type);
	bShowroomPose = bWasPose && ShowroomStage != EShowroomStage::None;
	const double Built = FPlatformTime::Seconds();
	// The shown boat's meshes stay resident; the one before is let go.
	ShowroomResident = ShowroomLoad;
	ShowroomLoad.Reset();
	ShowroomSwapTime = FPlatformTime::Seconds();
	ApplyShowroomFraming(true);
	SAIL_LOG(Display, TEXT("Showroom swap %hs: load %.0f ms, build %.0f ms"), Boat.GetConfig().Name,
		(Loaded - ShowroomLoadStart) * 1000.0, (Built - Loaded) * 1000.0);
}

void ASailboatPawn::TakePhoto()
{
	const FString Name = FString::Printf(TEXT("Sailing %s.png"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H%M%S")));
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Photos") / Name;
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	FViewport* View = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
	// The shot is the next frames' scene and canvas: keep the canvas clear until it is taken (HighResShot can take two).
	PhotoCleanFrame = GFrameCounter + 4;
	if (PhotoSettings.CaptureScale == 2 && PhotoHighTier() && View)
	{
		// 2x (High and Ultra): HighResShot renders the scene alone at twice the viewport, lens blendables included, no HUD.
		FHighResScreenshotConfig& Config = GetHighResScreenshotConfig();
		Config.SetResolution(View->GetSizeXY().X * 2, View->GetSizeXY().Y * 2);
		Config.SetFilename(Path);
		View->TakeHighResScreenShot();
	}
	else
	{
		FScreenshotRequest::RequestScreenshot(Path, false, false);
	}
	SessionPhotos.Add(Path);
	if (SessionPhotos.Num() > 8) SessionPhotos.RemoveAt(0);
	StatusMessage = FString::Printf(TEXT("Photo saved: %s"), *Name);
	StatusUntil = Boat.GetState().Time + 3.0;
	PhotoHintUntil = FPlatformTime::Seconds() + 2.5;
	SAIL_LOG(Display, TEXT("Photo saved to %s"), *Path);
}

void ASailboatPawn::AddLogEvent(const FString& Remarks)
{
	if (bLogStarted) Logbook.Add(MakeLogEntry(TEXT("Event"), Remarks));
}

void ASailboatPawn::UpdateLogbook(float DeltaSeconds)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || Boat.GetState().Time < 1.0) return;
	const FBoatTelemetry& T = Boat.GetTelemetry();
	if (!bLogStarted)
	{
		bLogStarted = true;
		FLaunchSpot Spot;
		const FString From = GM->GetLaunchSpot(Spot) ? Spot.Name : FString(TEXT("open water"));
		Logbook.Begin(ASailingGameMode::WorldDisplayName(USailingSettings::Get()->World), UTF8_TO_TCHAR(BoatDisplayName(Boat.GetConfig().Type)), GM->GetUnixTime(), GM->GetUtcOffsetHours());
		Logbook.Add(MakeLogEntry(TEXT("Event"), FString::Printf(TEXT("Underway from %s in the %hs; %s"), *From, BoatDisplayName(Boat.GetConfig().Type),
			*GM->GetWeatherDisplayName().ToLower())));
		// Watches on the half hour of the local clock.
		NextWatchUnix = FMath::CeilToDouble(GM->GetUnixTime() / 1800.0) * 1800.0;
		PassageIndex = GM->GetLake().Passage.Num() > 0 ? 0 : -1;
	}
	LogNm += FMath::Max(0.0, T.SpeedThroughWater) * DeltaSeconds / SailingNav::MetersPerNauticalMile;
	if (GM->GetUnixTime() >= NextWatchUnix)
	{
		Logbook.Add(MakeLogEntry(TEXT("Watch"), FString()));
		NextWatchUnix += 1800.0;
	}
	// Things worth writing down as they happen.
	if (T.bAground && !bWasAground) AddLogEvent(FString::Printf(TEXT("Aground in %.1f ft of water"), (T.DepthUnderKeel + Boat.GetConfig().Draft) / 0.3048));
	if (T.bCapsized && !bWasCapsized) AddLogEvent(TEXT("Capsized"));
	if (T.bVesselContact && !bWasTouching) AddLogEvent(TEXT("Contact with another vessel"));
	const bool bDrillDone = DrillRunner.IsComplete();
	if (bDrillDone && !bWasDrillComplete) AddLogEvent(FString::Printf(TEXT("Drill complete: %s"), DrillName(DrillRunner.GetDrill())));
	bWasAground = T.bAground;
	bWasCapsized = T.bCapsized;
	bWasTouching = T.bVesselContact;
	bWasDrillComplete = bDrillDone;
	if (!Voyage.Marks.IsEmpty())
	{
		const bool bPassed = Voyage.Advance(GetMapPosition());
		if (bPassed)
		{
			ForecastAt = -1.;
			AddLogEvent(TEXT("Passed ") + Voyage.Marks[Voyage.Next-1].Key);
			if (Voyage.Next == Voyage.Marks.Num()) { ReleaseVoyagePilot(); AddLogEvent(TEXT("Voyage complete")); }
		}
		if (bPassed || Boat.GetState().Time >= NextVoyageSave) SaveVoyage();
		return;
	}
	// The passage plan: mark each waypoint off as she comes within 0.2 nm of it.
	const TArray<TPair<FString, FVector2D>>& Plan = GM->GetLake().Passage;
	const double Arrival = GM->GetLake().ArrivalRadiusM;
	const double Radius = Arrival > 0 && PassageIndex == Plan.Num() - 1 ? Arrival : 370.0;
	if (PassageIndex >= 0 && PassageIndex < Plan.Num() && FVector2D::Distance(GetMapPosition(), Plan[PassageIndex].Value) <= Radius)
	{
		AddLogEvent(FString::Printf(TEXT("Passed %s"), *Plan[PassageIndex].Key));
		++PassageIndex;
		if (PassageIndex == Plan.Num()) AddLogEvent(FString::Printf(TEXT("Passage complete: %.1f nm by the log"), LogNm));
	}
}

void ASailboatPawn::UpdateNavLights()
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const bool bDark = GM && GM->IsDark();
	const bool bMotoring = FMath::Abs(Controls.Throttle) > 0.02 && !Boat.GetConfig().Engines.empty();
	// Rule 25: sidelights and sternlight under sail; Rule 23: add the masthead (steaming) light under power. Each shows
	// only over its arc (Rule 21): sidelights from right ahead to 22.5 degrees abaft the beam on their own side, the
	// sternlight over the 135 degrees astern, the masthead light over the 225 degrees forward.
	double Rel = 0.0, Dist = 0.0;
	if (const APlayerCameraManager* Cam = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->PlayerCameraManager.Get() : nullptr)
	{
		const FVector D = Cam->GetCameraLocation() - GetActorLocation();
		Rel = SailingAngles::WrapDegrees(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) - FMath::RadiansToDegrees(Boat.GetTelemetry().Heading));
		Dist = D.Size() / CmPerMeter;
	}
	const bool bArc[4] = { Rel <= 2.0 && Rel >= -112.5, Rel >= -2.0 && Rel <= 112.5, FMath::Abs(Rel) >= 112.5, FMath::Abs(Rel) <= 112.5 };
	// Seen as a point at any distance: a few centimeters close to, growing with range so it stays a couple of pixels.
	const float Size = FMath::Max(6.f, float(Dist) * 0.25f);
	for (int32 I = 0; I < NavLights.Num(); ++I)
	{
		if (!NavLights[I]) continue;
		const bool bOn = bDark && !IsAtGuestPier() && (IsAtAnchor() ? I == 3 : (I < 3 || bMotoring) && bArc[FMath::Min(I, 3)]);
		NavLights[I]->SetVisibility(bOn);
		if (bOn) NavLights[I]->SetRelativeScale3D(FVector(Size / 100.f));
	}
}

void ASailboatPawn::StartDrill(ESailingDrill Drill)
{
	if (Drill != ESailingDrill::None) BeginRun(FString(DrillName(Drill)));
	if (Drill != ESailingDrill::None && !bTrafficBoat && !bGhost) SAIL_LOG(Display, TEXT("Drill: %s started"), DrillName(Drill));
	ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (Drill == ESailingDrill::None)
	{
		DrillRunner.Stop();
		return;
	}
	if (GM && GM->GetLake().IsLoaded() && (Drill == ESailingDrill::LeaveTheDock || Drill == ESailingDrill::ReturnAndDock))
	{
		// Find the home club's main dock (the largest outline near the origin) and its westmost face.
		const FLakeDock* Main = nullptr;
		for (const FLakeDock& D : GM->GetLake().Docks)
		{
			if (D.bClosed && D.Points[0].Size() < 600.0 && (!Main || D.Points.Num() > Main->Points.Num())) Main = &D;
		}
		const double Time = Boat.GetState().Time;
		FVector2D Berth;
		double BerthHeading = 0.0;
		const double WindFromRad = GM->GetWeatherState().Wind.FromDegrees * kDegToRad;
		const FMarina& Marina = GM->GetLake().Marina;
		if (Drill == ESailingDrill::LeaveTheDock && Boat.GetConfig().Type == EBoatType::J22 && Marina.HomeSlip != INDEX_NONE)
		{
			// The J/22 starts in its own slip at the club (Visual V6), bow in, tied to the fingers.
			const FMarinaSlip& Home = Marina.Slips[Marina.HomeSlip];
			Boat.Reset(Home.Center.X, Home.Center.Y, Home.HeadingDeg * kDegToRad, 0.0);
			Boat.GetMutableState().Time = Time;
			Boat.GetMooringLines() = FindDockLines(Boat, GM->GetLake().Obstacles);
			bSailsStowed = true;   // Graphics G6: covered and furled until she casts off
			HoistAfterCastOff.Cancel();
		}
		else if (Drill == ESailingDrill::LeaveTheDock && FindBerth(GM->GetLake().Terrain, GM->GetLake().Obstacles, FVector2D::ZeroVector, 600.0, WindFromRad, Berth, BerthHeading, Boat.GetConfig()))
		{
			Boat.Reset(Berth.X, Berth.Y, BerthHeading, 0.0);
			Boat.GetMutableState().Time = Time;
			Boat.GetMooringLines() = FindDockLines(Boat, GM->GetLake().Obstacles);
			bSailsStowed = true;
		}
		else if (Drill == ESailingDrill::ReturnAndDock && GM->GetLake().LaunchSpots.Num() > 1)
		{
			const FLaunchSpot& Spot = GM->GetLake().LaunchSpots[1];
			// #510: toward the dock, but never closer than a close reach to the wind (the dock can lie upwind).
			const double Bearing = Main ? FMath::Atan2(Main->Points[0].Y - Spot.Y, Main->Points[0].X - Spot.X) : 0.0;
			const double Heading = FDrillRunner::ReturnStartHeading(Bearing, WindFromRad);
			Boat.Reset(Spot.X, Spot.Y, Heading, 2.0 * kKnot);
			Boat.GetMutableState().Time = Time;
			Boat.GetMooringLines().clear();
		}
		Controls = FBoatControls();
		Controls.MainSheet = Controls.JibSheet = 0.6;
		TrimAssist.Reset(); // a new start: no held ease or tack call carried over (feedback #23)
		if (!bTrafficBoat && FParse::Param(SailingArgs::Dev(), TEXT("SailingSpinnaker"))) Controls.bSpinnaker = Boat.GetConfig().HasSpinnaker();
		if (int32 StartReef = 0; !bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingReef="), StartReef))
		{
			Controls.Reef = FMath::Clamp(StartReef, 0, int32(Boat.GetConfig().ReefLuffFraction.size()));
			SquareReefFromArg(Boat.GetConfig(), StartReef, Controls);
		}
		ApplyStateToTransform();
	}
	MaxContactKnots = 0.0;
	StartClock.Reset(Boat.GetState().Time);
	DrillCollisions = DrillInfractions = 0;
	DrillContacts = FDrillContacts();
	DrillContacts.GraceMeters = Boat.GetConfig().LengthOverall;   // out of the slip: about a hull length
	bDrillGraded = false;
	bDrillEasy = EasyAssists.bEnabled;
	CareerAward = FCareerProgress::FAward();
	const double WindFrom = GM ? GM->GetWeatherState().Wind.FromDegrees * kDegToRad : 0.0;
	DrillRunner.Start(Drill, Boat, WindFrom);
	if (!bTrafficBoat) ++DrillSerial;
	bMenuOpen = false;
}

bool ASailboatPawn::DevFinishDrill(const FString& Outcome)
{
	if (!DrillRunner.IsActive() || bTrafficBoat || bGhost) return false;
	DevFinishOutcome = Outcome.IsEmpty() ? TEXT("-") : Outcome;
	return true;
}

void ASailboatPawn::UpdateLearning()
{
	// Graphics G7: the learning tips' events (Content/Learning/learning-tips.json), in learning mode only.
	if (!USailingSettings::Get()->bLearningMode) return;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	FLearningFrame F;
	F.Time = Boat.GetState().Time;
	F.TwaDeg = FMath::RadiansToDegrees(T.TrueWindAngle);
	F.Knots = T.SpeedThroughWater / kKnot;
	F.TwsKnots = T.TrueWindSpeed / kKnot;
	F.HeelLeewardDeg = FMath::RadiansToDegrees(T.Heel) * Boat.GetState().WindwardSide;
	F.HelmForce = T.HelmForce;
	F.DepthUnderKeel = T.DepthUnderKeel;
	F.Tiller = Controls.Tiller;
	F.MainSheet = Controls.MainSheet;
	F.JibSheet = Controls.JibSheet;
	F.bInIrons = T.bInIrons;
	F.bCapsized = FLearningEvents::IsKnockedDown(T.bCapsized, FMath::RadiansToDegrees(T.Heel));
	F.bAground = T.bAground;
	F.bCollision = T.bCollision;
	F.bVesselContact = T.bVesselContact;
	F.bBackJib = Controls.bBackJib;
	F.bTiedUp = IsTiedUp();
	F.bMotoring = FMath::Abs(Controls.Throttle) > 0.02 && !Boat.GetConfig().Engines.empty();
	auto Count = [](const FSailStripState* Strips, int32 N, ESailFlow A, ESailFlow B) { int32 K = 0; for (int32 I = 0; I < N; ++I) K += Strips[I].Flow == A || Strips[I].Flow == B; return K; };
	F.JibLuff = Count(T.JibStrips, T.NumJibStrips, ESailFlow::Luffing, ESailFlow::Backed);
	F.JibStall = Count(T.JibStrips, T.NumJibStrips, ESailFlow::Stalled, ESailFlow::Stalled);
	F.MainLuff = Count(T.MainStrips, T.NumMainStrips, ESailFlow::Luffing, ESailFlow::Backed);
	F.MainStall = Count(T.MainStrips, T.NumMainStrips, ESailFlow::Stalled, ESailFlow::Stalled);
	F.Drill = DrillRunner.GetDrill();
	F.bDinghy = FDrillRunner::IsDinghy(Boat.GetConfig());
	F.bSquareRig = Boat.GetConfig().HasSquareRig();
	F.bDrillActive = DrillRunner.IsActive();
	F.bDrillComplete = DrillRunner.IsComplete();
	F.DrillStep = DrillRunner.GetStep();
	const FVector2D Here(Boat.OriginPosition().X, Boat.OriginPosition().Y);
	if (F.bDrillActive && DrillRunner.GetMarks().IsValidIndex(DrillRunner.GetNextMark())) F.MarkDistance = FVector2D::Distance(Here, DrillRunner.GetMarks()[DrillRunner.GetNextMark()]);
	if (F.bDrillActive && DrillRunner.HasDummy()) F.DummyDistance = FVector2D::Distance(Here, DrillRunner.GetDummy());
	// The nearest dock face within 200 m, twice a second (the coast has thousands of segments).
	if (GM && F.Time >= NextDockScan)
	{
		NextDockScan = F.Time + 0.5;
		NearestDock = -1.0;
		double Best = 200.0;
		for (const FObstacleSegment& S : GM->GetLake().Obstacles)
		{
			if (S.Top > 1.5) continue;
			const FVector2D A(S.AX, S.AY), B(S.BX, S.BY);
			if (FMath::Min(FVector2D::Distance(Here, A), FVector2D::Distance(Here, B)) - FVector2D::Distance(A, B) > Best) continue;
			const double D = FMath::PointDistToSegment(FVector(Here, 0.0), FVector(A, 0.0), FVector(B, 0.0)) - S.Radius;
			if (D < Best) { Best = D; NearestDock = FMath::Max(0.0, D); }
		}
	}
	F.DockDistance = NearestDock;
	if (const ATrafficManager* TM = ATrafficManager::Find(GetWorld()))
	{
		const FRulesCoach::FAdvice& A = TM->GetCoach().GetAdvice();
		F.bAdvice = A.bActive;
		F.bGiveWay = A.bGiveWay;
		F.bStandOn = A.bStandOn;
		F.bRisk = A.bRisk;
		F.Encounter = A.Encounter;
		F.PlayerStatus = A.PlayerStatus;
		F.OtherStatus = A.OtherStatus;
		F.PlayerTack = A.PlayerTack;
		F.OtherTack = A.OtherTack;
		F.Cpa = A.Cpa;
		F.Tcpa = A.Tcpa;
		const std::vector<FTrafficEvent>& Events = TM->GetSim().Events();
		for (size_t I = FMath::Min(LearningTrafficEvents, Events.size()); I < Events.size(); ++I)
			F.bFiveBlasts |= Events[I].Type == FTrafficEvent::Signal && Events[I].Sound == ESoundSignal::FiveShort;
		LearningTrafficEvents = Events.size();
		// A big vessel at speed close by: her wake is coming.
		for (const FTrafficVessel& V : TM->GetSim().GetVessels())
		{
			if (V.IsSail() || V.Length() < 15.0) continue;
			const FVesselSnapshot S = V.Snapshot();
			if (S.Speed() > 8.0 * kKnot && FVector2D::Distance(Here, FVector2D(S.X, S.Y)) < 250.0) F.bBigWakeNear = true;
		}
	}
	if (GM)
	{
		const FWeatherState& W = GM->GetWeatherState();
		// A squall line in a gale (the mistral's) is no thunderstorm: no storm or lightning tips (the scene's captain
		// has the squall).
		F.Storm = W.bSquall ? EStormPhase::None : W.Storm;
		F.WindFromDeg = W.Wind.FromDegrees;
		F.bTidal = GM->GetLake().IsTidal();
	}
	const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
	if (Session && Session->bHasActive) F.AirTempF = Session->Active.Conditions.AirTempF;
	Learning.Update(F, FLearningContent::Get());
	// The handbook (docs/game-menu/): a tip that comes up with tips on is filed under its topic, and in today's list.
	if (Learning.ShownAt() != HandbookTipAt)
	{
		HandbookTipAt = Learning.ShownAt();
		const bool bTipsOn = !Session || !Session->bHasActive || Session->Active.bLearningTips;
		if (const FLearningTip* Tip = Learning.Current(F.Time); Tip && bTipsOn && IsPlayerControlled()) SailHandbook::NoteShown(Tip->Id);
	}
}

void ASailboatPawn::UpdateDrillVisuals()
{
	if (MarkMeshes.Num() == 0)
	{
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		auto Make = [&](UStaticMesh* Mesh, const FLinearColor& Color, const FVector& Scale)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Mesh);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetWorldScale3D(Scale);
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
			Mid->SetVectorParameterValue(TEXT("Color"), Color);
			C->SetMaterial(0, Mid);
			C->SetVisibility(false);
			return C;
		};
		// The kit's inflatable lesson mark and Type IV horseshoe buoy (docs/part-detail-loop/marks.md) once imported; until
		// then the engine shapes. Kit marks sit on the waterline at their own size and colours.
		UStaticMesh* KitMark = CourseMarks::Load(TEXT("LessonMark"));
		// The crew-overboard set (horseshoe, MOB pole with its flag, floating line) reads from far off; the bare horseshoe
		// is the fallback.
		UStaticMesh* KitBuoy = CourseMarks::Load(TEXT("MOBBuoy"));
		if (!KitBuoy) KitBuoy = CourseMarks::Load(TEXT("HorseshoeBuoy"));
		auto MakeKit = [&](UStaticMesh* Mesh, float YawDeg)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Mesh);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetWorldRotation(FRotator(0.f, YawDeg, 0.f));
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			C->SetVisibility(false);
			return C;
		};
		for (int32 I = 0; I < 3; ++I) MarkMeshes.Add(KitMark ? MakeKit(KitMark, 37.f + 113.f * I) : Make(Cylinder, FLinearColor(1.f, 0.35f, 0.02f), FVector(1.2f, 1.2f, 2.0f)));
		DummyMesh = KitBuoy ? MakeKit(KitBuoy, 20.f) : Make(Sphere, FLinearColor(1.f, 0.85f, 0.05f), FVector(0.6f));
		bKitDrillMarks = KitMark != nullptr;
		bKitDummy = KitBuoy != nullptr;
	}
	const TArray<FVector2D>& Marks = DrillRunner.GetMarks();
	for (int32 I = 0; I < MarkMeshes.Num(); ++I)
	{
		const bool bShow = DrillRunner.IsActive() && I < Marks.Num() && I >= DrillRunner.GetNextMark();
		MarkMeshes[I]->SetVisibility(bShow);
		if (bShow) MarkMeshes[I]->SetWorldLocation(SailingFrame::ToWorld(GetWorld(), Marks[I].X, Marks[I].Y, 0.0) + FVector(0.0, 0.0, WaterSurfaceZ + (bKitDrillMarks ? 0.f : 60.f)));
	}
	const bool bDummy = DrillRunner.IsActive() && DrillRunner.HasDummy();
	DummyMesh->SetVisibility(bDummy);
	if (bDummy) DummyMesh->SetWorldLocation(SailingFrame::ToWorld(GetWorld(), DrillRunner.GetDummy().X, DrillRunner.GetDummy().Y, 0.0) + FVector(0.0, 0.0, WaterSurfaceZ + (bKitDummy ? 0.f : 10.f)));
}

void ASailboatPawn::StartSampleLayer()
{
	// A recorded sample (Audio/Samples/<Cue>.wav, imported by scripts/import_audio.py as /Game/Audio/Samples/S_<Cue>)
	// plays in place of that synth voice, looping, its level driven by the same physics as the voice it replaces.
	SampleCues.SetNum(int32(ESailingCue::Count));
	uint32 Mask = 0;
	// Slice sound pass: the wind in the rigging plays from WindAt, a little to windward of the listener, half placed
	// (inside 10 m it turns toward both ears): the windward ear hears more of it, as on the water. The rest of the
	// boat's loops are all around the listener (unplaced).
	auto PlaceCueVoice = [this](UAudioComponent* A, ESailingCue Cue)
	{
		if (Cue == ESailingCue::Wind && WindAt)
		{
			A->SetupAttachment(WindAt);
			A->bAllowSpatialization = true;
			A->bOverrideAttenuation = true;
			A->AttenuationOverrides = SailingSound::SpatialSettings(100.f, 40.f, 10.f, 1.f);
		}
		else
		{
			A->SetupAttachment(BoatRoot);
			A->bAllowSpatialization = false;
		}
	};
	for (int32 K = 0; K < int32(ESailingCue::Count); ++K)
	{
		const FString Name = SailingCueName(ESailingCue(K));
		USoundBase* Wave = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Samples/S_%s.S_%s"), *Name, *Name));
		if (!Wave || bTrafficBoat) continue;
		UAudioComponent* A = NewObject<UAudioComponent>(this);
		PlaceCueVoice(A, ESailingCue(K));
		A->bAutoActivate = false;
		A->SetSound(Wave);
		A->SetVolumeMultiplier(0.f);
		A->RegisterComponent();
		A->Play();
		SampleCues[K] = A;
		Mask |= 1u << K;
	}
	// Graphics G7: the sample pack (Inputs/audio, /Game/Audio/Pack) for the cues no single recording replaces.
	if (!bTrafficBoat)
	{
		const TConstArrayView<SailingSound::FPackLoop> Loops = SailingSound::PackLoops();
		for (int32 I = 0; I < Loops.Num(); ++I)
		{
			if (Loops[I].bRetired || SampleCues[int32(Loops[I].Cue)]) continue;
			USoundBase* Wave = SailingSound::LoadPack(Loops[I].Asset);
			if (!Wave) continue;
			UAudioComponent* A = NewObject<UAudioComponent>(this);
			PlaceCueVoice(A, Loops[I].Cue);
			A->bAutoActivate = false;
			A->SetSound(Wave);
			A->SetVolumeMultiplier(0.f);
			A->RegisterComponent();
			A->Play();
			PackLoopComps.Add(A);
			PackLoopDefs.Add(I);
			Mask |= 1u << uint32(Loops[I].Cue);
		}
		for (uint8 K = 0; K < uint8(SailingSound::EPackShot::Count); ++K)
		{
			for (const FString& Asset : SailingSound::PackShots(SailingSound::EPackShot(K)))
			{
				if (USoundBase* Wave = SailingSound::LoadPack(Asset)) { PackShotSounds.Add(Wave); PackShotKinds.Add(K); }
			}
		}
		if (PackShotKinds.Contains(uint8(SailingSound::EPackShot::HalyardSlap)) && !SampleCues[int32(ESailingCue::HalyardSlap)]) Mask |= 1u << uint32(ESailingCue::HalyardSlap);
		if (PackLoopComps.Num()) SAIL_LOG(Display, TEXT("Sound: sample pack, %d loops and %d one-shots"), PackLoopComps.Num(), PackShotSounds.Num());
	}
	if (Synth) Synth->Params.SampledMask = Mask;
	if (Mask) SAIL_LOG(Display, TEXT("Sound: %d recorded samples in place of synth voices"), FMath::CountBits(Mask));
}

bool ASailboatPawn::IsPlayerTrimming()
{
	// Feedback #18: the player's own hand on a sheet (keys or stick held), not the trim assist or the crew.
	static const FName NAME_Grind(TEXT("Grind"));
	const double Now = Boat.GetState().Time;
	// A tapped grind keeps grinding after the key is up (GrindTapSeconds): hear it while the sheet still comes in.
	const double GrindM = Stations.IsActive() ? Stations.GetPlayerGrindM() : 0.0;
	if (GrindM > LastGrindM + 1e-4) LastGrindTime = Now;
	LastGrindM = GrindM;
	auto Held = [this](FName Action) { const float* V = HeldAxes.Find(Action); return V ? *V : 0.f; };
	SailingSound::FPlayerTrimInput In;
	In.bBlocked = bMenuOpen || bTrafficBoat || bGhost;
	In.Station = int32(Stations.GetStation());
	In.SecondsSinceManualTrim = Now - LastManualTrimTime;
	In.JibSheetHeld = Held(NAME_JibSheet);
	In.GrindHeld = Held(NAME_Grind);
	In.MainSheetHeld = Held(NAME_MainSheet);
	In.SecondsSinceGrind = Now - LastGrindTime;
	return SailingSound::IsPlayerTrimming(In);
}

void ASailboatPawn::UpdateSound(float DeltaSeconds)
{
	if (!Synth)
	{
		return;
	}
	const FBoatTelemetry& T = Boat.GetTelemetry();
	FSailingSoundParams& P = Synth->Params;
	P.ApparentWind = float(T.ApparentWindSpeed);
	int32 Luffing = 0, Streaming = 0;
	for (int32 I = 0; I < T.NumMainStrips; ++I) { Luffing += T.MainStrips[I].Flow == ESailFlow::Luffing || T.MainStrips[I].Flow == ESailFlow::Backed; Streaming += T.MainStrips[I].Flow == ESailFlow::Attached; }
	for (int32 I = 0; I < T.NumJibStrips; ++I) { Luffing += T.JibStrips[I].Flow == ESailFlow::Luffing || T.JibStrips[I].Flow == ESailFlow::Backed; Streaming += T.JibStrips[I].Flow == ESailFlow::Attached; }
	const float Strips = float(FMath::Max(T.NumMainStrips + T.NumJibStrips, 1));
	P.Luff = Luffing / Strips;
	P.Telltales = 0.3f + 0.7f * Streaming / Strips;
	P.BoatSpeed = float(T.BoatSpeed);
	P.HullSpeedRatio = float(T.BoatSpeed / (1.34 * std::sqrt(Boat.GetConfig().WaterlineLength / kFoot) * kKnot));
	// Bow slamming: the boat pitching quickly while making way.
	P.BowSlam = FMath::Clamp(float(FMath::Abs(Boat.GetState().AngularVelocity.Y)) * 3.f * FMath::Clamp(float(T.BoatSpeed) / 2.5f, 0.f, 1.f), 0.f, 1.f);
	// The bow crash kit (docs/bow-crash/): the slap is heard when the wings fly (the hardest hull's slam pulse, a third of a
	// second's decay), not only when she pitches fast.
	if (const Sailing::FBowCrash* Strip = AWaterSurface::BowCrashOn() && Water ? Water->BowCrashFor(this) : nullptr)
	{
		P.BowSlam = FMath::Clamp(P.BowSlam + 0.6f * float(Strip->MaxSlamPulse()), 0.f, 1.f);
	}
	const float Dt = FMath::Max(DeltaSeconds, 1e-3f);
	const float SheetRate = FMath::Clamp(float(-((Controls.MainSheet - PrevMainSheet) + (Controls.JibSheet - PrevJibSheet)) / Dt) * 2.f, -1.f, 1.f);
	PrevMainSheet = Controls.MainSheet;
	PrevJibSheet = Controls.JibSheet;
	// The player's mix (Settings > Audio): read once a frame for every synth and sample voice. P.Volume carries the
	// make-up gain (SailingSound::MasterGain) like every other voice.
	if (!bTrafficBoat) { SailingSound::UpdateMix(); SailingSound::TickAudioRecording(this); }
	P.Volume = SailingSound::MasterGain();
	P.GainBoat = SailingSound::GroupShare(SailingSound::EGroup::Boat);
	P.GainWeather = SailingSound::GroupShare(SailingSound::EGroup::Weather);
	P.GainSignals = SailingSound::GroupShare(SailingSound::EGroup::Signals);
	const bool bWinches = SailingSound::HasSheetWinches(Boat.GetConfig().Type);
	P.Winches = bWinches ? 1.f : 0.f;
	// Feedback #18: the winch clicks only when the player winches a sheet in, never for the crew's own small trims.
	P.TrimRate = SailingSound::AudibleTrimRate(SheetRate, bWinches, IsPlayerTrimming());

	float Rain = 0.f, Thunder = 0.f, Crack = 0.f;
	FVector2D StrikeDir(1.0, 0.0);
	float Loudest = -1.f;
	SailingSound::FHurricaneLevels RoarLevels;
	static SailingArgs::FCachedFlag NoRoar(TEXT("SailingNoHurricaneRoar"));
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		const auto& Weather = GM->GetWeatherState();
		Rain = float(Weather.Rain);
		if (Weather.Hurricane.bActive && !bTrafficBoat && !bGhost && !NoRoar.Get())
		{
			const Vec3 Position = Boat.OriginPosition();
			RoarLevels = SailingSound::FHurricaneLevels::At(Weather.Hurricane, Position.X, Position.Y, GM->GetSimTime());
			if (!GM->IsPreviewing())
			{
				using SailingSound::ERoarCue;
				const ERoarCue Cue = RoarCaptions.Update(RoarLevels);
				if (Cue != ERoarCue::None)
				{
					if (USoundCaptions* Captions = USoundCaptions::Get(this))
					{
						if (Cue == ERoarCue::Wall) Captions->Add(TEXT("Eyewall roaring"));
						else if (Cue == ERoarCue::Band) Captions->Add(TEXT("Rain band rushing past"));
						else Captions->Add(TEXT("The roar fades in the eye"));
					}
				}
			}
		}
		else if (!GM->IsPreviewing()) RoarCaptions = {};
	}
	P.HurricaneBand = RoarLevels.Band;
	P.HurricaneWall = RoarLevels.Wall;
	if (TActorIterator<ASailingEnvironment> It(GetWorld()); It)
	{
		for (const ASailingEnvironment::FThunder& Th : It->GetActiveThunder())
		{
			// Rolling envelope: quick rise, long irregular decay.
			const float Env = FMath::Clamp(Th.Age / FMath::Max(Th.Rise, 0.01f), 0.f, 1.f) * FMath::Exp(-Th.Age / (0.35f * Th.Duration)) * (0.7f + 0.3f * FMath::Sin(Th.Age * 7.f + Th.Duration));
			Thunder = FMath::Max(Thunder, Th.Loudness * Env);
			if (Th.Loudness > 0.6f && Th.Age < 0.25f) Crack = FMath::Max(Crack, Th.Loudness * (1.f - Th.Age / 0.25f));
			// The loudest peal now says where the thunder comes from.
			if (Th.Loudness * Env > Loudest)
			{
				Loudest = Th.Loudness * Env;
				const Vec3 O = Boat.OriginPosition();
				StrikeDir = FVector2D(Th.X - O.X, Th.Y - O.Y);
			}
		}
	}
	P.Rain = Rain;
	// Slice sound pass: the player's thunder plays from the strike (ThunderVoice), not in the boat's voice.
	P.Thunder = ThunderVoice ? 0.f : Thunder;
	P.ThunderCrack = ThunderVoice ? 0.f : Crack;
	UpdatePlacedSounds(Thunder, Crack, StrikeDir);

	// Visual V7: the wind's gusts and shelter at the boat, at rest in a slip, and a squall coming across the water.
	float Squall = 0.f;
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		const Vec3 O = Boat.OriginPosition();
		const double Now = Boat.GetState().Time;
		const FWindField& Wind = GM->GetWind();
		P.GustRatio = float(Wind.GustFactorAt(Vec3(O.X, O.Y, 10.0), Now));
		const double Mean = FMath::Max(Wind.MeanSpeedAtHeight(10.0), 0.5);
		P.WindShadow = FMath::Clamp(float(1.0 - Wind.VelocityAt(Vec3(O.X, O.Y, 10.0), Now).LengthXY() / (Mean * Wind.GustFactorAt(Vec3(O.X, O.Y, 10.0), Now))), 0.f, 1.f);
		const FGustFront& Front = Wind.GetFront();
		if (Front.bActive)
		{
			const double D = Front.DistanceAhead(O.X, O.Y, GM->GetSimTime());
			Squall = D > 0.0 ? FMath::Clamp(float(1.0 - D / 1500.0), 0.f, 1.f) : FMath::Clamp(float(1.0 + D / 250.0), 0.f, 1.f);
		}
	}
	P.Moored = FMath::Clamp(1.f - float(T.BoatSpeed) / 0.4f, 0.f, 1.f);
	// Feedback #19: a storm is not one steady loop. Rain comes in waves, the wind roars and lulls, wavelets slap the hull.
	const double SoundNow = GetWorld()->GetTimeSeconds();
	const float RainNow = FMath::Min(Rain * SailingSound::RainSwell(SoundNow, Rain), 1.2f);
	const SailingSound::FWindBuffet Buffet = SailingSound::WindBuffet(SoundNow, SailingSound::Storminess(float(T.ApparentWindSpeed), Rain, Squall));
	WindPitch = Buffet.Pitch;
	P.Buffet = Buffet.Level;
	P.Chop = SailingSound::ChopFor(float(T.TrueWindSpeed));
	P.RainDeck = RainNow;
	P.RainWater = RainNow;
	P.SailRain = bSailsStowed ? 0.f : RainNow;
	P.Squall = Squall;
	// The sample layer follows the same levels as the voices it replaces.
	if (SampleCues.Num() == int32(ESailingCue::Count))
	{
		const float Aws = float(T.ApparentWindSpeed) * (1.f - 0.55f * P.WindShadow.load());
		const float Levels[] = {
			FMath::Pow(FMath::Clamp(Aws / 12.f, 0.f, 1.5f), 1.5f) * Buffet.Level,                                     // Wind (roar and lull)
			FMath::Clamp((P.GustRatio.load() - 1.f) * 2.5f, 0.f, 1.f) * FMath::Clamp(Aws / 7.f, 0.f, 1.5f),            // GustRumble
			P.Luff.load() * FMath::Clamp(Aws / 8.f, 0.f, 2.f),                                                         // SailFlog
			P.Telltales.load() * FMath::Clamp(Aws / 8.f, 0.f, 1.5f) * 0.3f,                                            // Telltales
			FMath::Pow(FMath::Clamp(float(T.BoatSpeed) / 3.f, 0.f, 1.5f), 1.5f),                                       // BowWave
			FMath::Max3(P.Moored.load() * 0.5f, P.BowSlam.load(), 0.35f * P.Chop.load() * (1.f - P.Moored.load())),  // HullSlap (and a chop under way)
			bWinches ? FMath::Clamp(P.TrimRate.load(), 0.f, 1.f) : 0.f,                                                // Winch (none on a dinghy)
			bWinches ? FMath::Clamp(-P.TrimRate.load(), 0.f, 1.f) : FMath::Clamp(FMath::Abs(P.TrimRate.load()), 0.f, 1.f), // SheetBlock
			P.Moored.load() * FMath::Clamp(Aws / 8.f, 0.f, 1.f),                                                       // HalyardSlap
			RainNow, RainNow, Squall * Squall, Thunder };                                                              // RainDeck, RainWater, SquallHiss, Thunder
		for (int32 K = 0; K < int32(ESailingCue::Count); ++K)
		{
			if (SampleCues[K]) SampleCues[K]->SetVolumeMultiplier(Levels[K] * P.Volume.load() * SailingSound::GroupShare(SailingSound::CueGroup(ESailingCue(K))));
		}
		UpdatePackSound(P, Aws, Levels);
	}
}

void ASailboatPawn::PlayPackShot(uint8 Kind, float Volume, const FVector& AtCm)
{
	TArray<int32> Choices;
	for (int32 I = 0; I < PackShotKinds.Num(); ++I) if (PackShotKinds[I] == Kind) Choices.Add(I);
	if (Choices.Num() == 0 || Volume <= 0.01f) return;
	USoundBase* Sound = PackShotSounds[Choices[FMath::RandRange(0, Choices.Num() - 1)]];
	// Slice sound pass: at its part of the boat, carried with her (no falloff inside 40 m, so the chase camera hears it
	// as the cockpit does; within a few metres it turns toward both ears rather than jumping to one).
	if (OnBoardAttenuation && BoatRoot)
	{
		UGameplayStatics::SpawnSoundAttached(Sound, BoatRoot, NAME_None, AtCm, EAttachLocation::KeepRelativeOffset, false, Volume,
			FMath::FRandRange(0.95f, 1.05f), 0.f, OnBoardAttenuation);
	}
	else UGameplayStatics::PlaySound2D(this, Sound, Volume, FMath::FRandRange(0.95f, 1.05f));
}

void ASailboatPawn::StartPlacedSounds()
{
	if (bTrafficBoat) return;
	// Thunder: its own voice, moved each frame toward the strike (UpdatePlacedSounds). Inside 120 m it turns toward
	// both ears, so a rumble from the west leans west without leaving the east ear silent.
	ThunderAt = NewObject<USceneComponent>(this, TEXT("ThunderAt"));
	ThunderAt->SetupAttachment(BoatRoot);
	ThunderAt->SetUsingAbsoluteLocation(true);
	ThunderAt->SetUsingAbsoluteRotation(true);
	ThunderAt->RegisterComponent();
	USailingWorldSynth* Voice = nullptr;
	if (UAudioComponent* A = SailingSound::MakeWorldSound(this, ThunderAt, EWorldSound::Thunder, 2000.f, Voice))
	{
		A->AdjustAttenuation(SailingSound::SpatialSettings(2000.f, 200.f, 120.f, 30.f));
	}
	ThunderVoice = Voice;
	// The wind in the rigging's loops attach here (StartSampleLayer).
	WindAt = NewObject<USceneComponent>(this, TEXT("WindAt"));
	WindAt->SetupAttachment(BoatRoot);
	WindAt->SetUsingAbsoluteLocation(true);
	WindAt->SetUsingAbsoluteRotation(true);
	WindAt->RegisterComponent();
	OnBoardAttenuation = SailingSound::MakeAttenuation(this, 80.f, 40.f, 4.f, 1.f);
	// Spatial shore and marina sounds around the player.
	Soundscape = NewObject<USailingSoundscape>(this, TEXT("Soundscape"));
	Soundscape->RegisterComponent();
}

void ASailboatPawn::UpdatePlacedSounds(float ThunderLevel, float Crack, FVector2D StrikeDir)
{
	FVector Listener = BoatRoot ? BoatRoot->GetComponentLocation() : GetActorLocation();
	if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
	{
		Listener = PC->PlayerCameraManager->GetCameraLocation();
	}
	if (ThunderVoice && ThunderAt)
	{
		ThunderVoice->Level = ThunderLevel;
		ThunderVoice->Rate = Crack;
		if (ThunderLevel > 0.f || Crack > 0.f) ThunderAt->SetWorldLocation(SailingSound::AroundListener(Listener, StrikeDir.X, StrikeDir.Y, 80.f, 30.f));
	}
	if (WindAt && BoatRoot)
	{
		// To windward: the boat's heading (Unreal yaw is the compass heading: +X north, +Y east) plus the apparent wind's
		// angle (+ from starboard).
		const double Dir = FMath::DegreesToRadians(BoatRoot->GetComponentRotation().Yaw) + Boat.GetTelemetry().ApparentWindAngle;
		WindAt->SetWorldLocation(SailingSound::AroundListener(Listener, FMath::Cos(Dir), FMath::Sin(Dir), 5.f, 1.f));
	}
}

void ASailboatPawn::UpdatePackSound(const FSailingSoundParams& P, float Aws, const float* CueLevels)
{
	// Graphics G7: each pack loop is one band of its cue: the cue's level (as the synth voice it replaces) times the
	// band's crossfade weight over the parameter manifest.json names for it.
	using namespace SailingSound;
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const float Master = P.Volume.load();
	const float Vol = Master * GroupShare(EGroup::Boat);   // the one-shots are all on board
	const float Luff = P.Luff.load(), Speed = P.BoatSpeed.load(), Trim = P.TrimRate.load(), Slam = P.BowSlam.load(), Moored = P.Moored.load();
	const float Tied = IsTiedUp() ? 1.f : 0.f;
	const float Chop = FMath::Clamp((float(T.TrueWindSpeed) - 5.f) / 5.f, 0.f, 1.f);
	float Wind[3], Flog[3], Wash[4], Winch[2];
	static const float WindC[] = { 3.f, 7.f, 11.f }, FlogC[] = { 0.25f, 0.55f, 0.85f }, WashC[] = { 0.5f, 1.5f, 2.6f, 3.6f }, WinchC[] = { 0.2f, 0.7f };
	Crossfade(Aws, WindC, 3, Wind);
	Crossfade(Luff, FlogC, 3, Flog);
	if (Aws < 7.f) { Flog[1] = FMath::Sqrt(FMath::Square(Flog[1]) + FMath::Square(Flog[2])); Flog[2] = 0.f; }   // a strong flog needs a breeze
	Crossfade(Speed, WashC, 4, Wash);
	Wash[3] = FMath::Max(Wash[3], FMath::Clamp((P.HullSpeedRatio.load() - 0.9f) * 5.f, 0.f, 1.f));
	Crossfade(Trim, WinchC, 2, Winch);
	// Feedback #18: under way in a chop (the wind's sea, P.Chop, as HullSlap's level) the choppy lapping carries the
	// wavelets at the hull, not only at rest.
	float Lap[3] = { (1.f - Chop) * (1.f - Tied), Tied * (1.f - 0.5f * Chop), FMath::Max3(Chop * Moored, Slam, P.Chop.load() * (1.f - Moored)) };
	const float LapSum = FMath::Max(Lap[0] + Lap[1] + Lap[2], 1e-3f);
	for (float& L : Lap) L /= LapSum;
	const TConstArrayView<FPackLoop> Loops = PackLoops();
	const bool bSendPitch = FMath::Abs(WindPitch - WindPitchSet) > 0.002f;
	for (int32 I = 0; I < PackLoopComps.Num(); ++I)
	{
		const FPackLoop& L = Loops[PackLoopDefs[I]];
		const int32 B = L.Band;
		float W = 1.f;
		switch (L.Cue)
		{
		case ESailingCue::Wind: W = Wind[B]; break;
		case ESailingCue::SailFlog: W = Flog[B]; break;
		case ESailingCue::BowWave: W = Wash[B]; break;
		case ESailingCue::HullSlap: W = Lap[B]; break;
		case ESailingCue::Winch: W = Winch[B]; break;
		default: break;
		}
		PackLoopComps[I]->SetVolumeMultiplier(CueLevels[int32(L.Cue)] * W * Master * GroupShare(CueGroup(L.Cue)));
		// Feedback #19: the wind's loops rise in pitch with a surge and drop in a lull (UpdateSound's WindBuffet); sent only
		// when it has moved.
		if (L.Cue == ESailingCue::Wind && bSendPitch) PackLoopComps[I]->SetPitchMultiplier(WindPitch);
	}
	if (bSendPitch) WindPitchSet = WindPitch;
	if (PackShotSounds.Num() == 0) return;
	const double Now = GetWorld()->GetTimeSeconds();
	// Slice sound pass: where each one-shot happens on the boat (cm in BoatRoot's frame).
	const FBoatConfig& C = Boat.GetConfig();
	const FHullShape& Hull = C.Hulls[0];
	const double Lee = T.ApparentWindAngle >= 0.0 ? -1.0 : 1.0;   // wind from starboard: the leeward side is port (-Y)
	const FVector HalyardCm = ToCm(C.MastX, 0.0, Hull.SheerZ + 0.5 * (C.MastheadZ - Hull.SheerZ));
	const FVector SailCm = ToCm(C.MastX - 1.0, 0.0, C.BoomZ + 0.3 * (C.MastheadZ - C.BoomZ));
	const double CockpitX = Hull.SternX + 0.35 * (C.MastX - Hull.SternX);
	const FVector WinchCm = ToCm(CockpitX, Lee * 0.8 * Hull.DeckHalfBeam(CockpitX), Hull.SheerHeight(CockpitX) + 0.2);
	// The halyard on the mast, at rest or head to wind in a breeze.
	const float Slap = FMath::Max(Moored, T.bInIrons ? 1.f : 0.f) * FMath::Clamp(Aws / 8.f, 0.f, 1.f);
	if (Slap > 0.05f && Now >= NextHalyardShot)
	{
		PlayPackShot(uint8(EPackShot::HalyardSlap), Slap * 0.8f * Vol, HalyardCm);
		NextHalyardShot = Now + FMath::FRandRange(0.7, 3.0) / FMath::Max(Slap, 0.3f);
	}
	// A sail filling with a snap as a tack or jibe completes (luff from over 0.6 to under 0.2).
	if (Luff > 0.6f) LuffHighAt = Now;
	if (Luff < 0.2f && Now - LuffHighAt < 1.5 && LuffHighAt > 0.0)
	{
		PlayPackShot(uint8(EPackShot::SailFill), FMath::Clamp(Aws / 8.f, 0.2f, 1.f) * Vol, SailCm);
		LuffHighAt = -100.0;
	}
	// Winch clicks while the player winches in (Trim is already silent for the crew's own trims: AudibleTrimRate); a sheet
	// running out through its block when easing starts. A dinghy has no winch (SailingSound::HasSheetWinches): its sheet
	// runs through the blocks when it is pulled in too.
	const bool bWinches = HasSheetWinches(Boat.GetConfig().Type);
	if (bWinches && Trim > 0.03f && Trim < 0.3f && Now >= NextWinchClick)
	{
		PlayPackShot(uint8(EPackShot::WinchClick), 0.45f * Vol, WinchCm);
		NextWinchClick = Now + 0.14;
	}
	if (Trim < -0.3f && PrevTrimRate >= -0.3f) PlayPackShot(uint8(Trim < -0.6f ? EPackShot::SheetEaseFast : EPackShot::SheetEaseSlow), 0.7f * Vol, WinchCm);
	if (!bWinches && Trim > 0.3f && PrevTrimRate <= 0.3f) PlayPackShot(uint8(EPackShot::SheetEaseSlow), 0.5f * Vol, WinchCm);
	PrevTrimRate = Trim;
	// In the slip: the lines creak and the fenders squeak as she surges.
	if (Tied > 0.f && Now >= NextDockShot)
	{
		const float Surge = FMath::Clamp(float(Boat.GetState().Velocity.Length()) * 4.f + Chop * 0.5f + Aws / 20.f, 0.f, 1.f);
		if (NextDockShot > 0.0)
		{
			// Somewhere along her side, at the fenders and the cleats.
			const double X = FMath::FRandRange(0.6 * Hull.SternX, 0.6 * Hull.BowX);
			const FVector SideCm = ToCm(X, Hull.CenterY + (FMath::RandBool() ? 1.0 : -1.0) * Hull.DeckHalfBeam(X), 0.6 * Hull.SheerHeight(X));
			PlayPackShot(uint8(FMath::RandBool() ? EPackShot::DockCreak : EPackShot::FenderSqueak), (0.3f + 0.5f * Surge) * Vol, SideCm);
		}
		NextDockShot = Now + FMath::FRandRange(2.5, 8.0) / (0.4f + Surge);
	}
}

void ASailboatPawn::UpdateRun(float DeltaSeconds)
{
	// World streaming, measuring (docs/world-streaming): -SailingRun=<m/s>,<bearing deg>[,<turn after m>] slides the world
	// under the boat: she sails as she would (her velocity, and so the water and the apparent wind, are her own) while her
	// position runs on along the bearing, out and back every <turn after> metres. The streaming bench and soak cross tiles
	// and re-centres in seconds this way. She leaves the terrain and its obstacles behind (no grounding on the way).
	static uint32 Gen = MAX_uint32;
	static double Speed = 0.0, Bearing = 0.0, TurnAfter = 0.0;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Speed = 0.0;
		FString Arg;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingRun="), Arg, false))
		{
			TArray<FString> P;
			Arg.ParseIntoArray(P, TEXT(","));
			Speed = P.Num() > 0 ? FCString::Atod(*P[0]) : 0.0;
			Bearing = P.Num() > 1 ? FCString::Atod(*P[1]) : 0.0;
			TurnAfter = P.Num() > 2 ? FCString::Atod(*P[2]) : 0.0;
		}
	}
	if (Speed <= 0.0 || DeltaSeconds <= 0.f) return;
	if (!bRunning)
	{
		bRunning = true;
		Boat.SetTerrain(nullptr);
		Boat.SetObstacles(nullptr);
	}
	const double Step = Speed * DeltaSeconds;
	RunTravelled += Step;
	if (TurnAfter > 0.0 && RunTravelled >= TurnAfter) { RunTravelled = 0.0; RunSign = -RunSign; }
	const double A = FMath::DegreesToRadians(Bearing);
	FBoatState& S = Boat.GetMutableState();
	S.Position.X += RunSign * Step * FMath::Cos(A);
	S.Position.Y += RunSign * Step * FMath::Sin(A);
}

void ASailboatPawn::ApplyStateToTransform(bool bBetweenSteps)
{
	Vec3 Origin = Boat.OriginPosition();
	Quat Q = Boat.GetState().Orientation;
	DrawnTime = Boat.GetState().Time;
	// Feedback #26: the world clock moves in whole 1/120 s steps, so a frame of 16.7 ms moved her (and the water) by 8.3,
	// 16.7 or 25 ms as the frame times scattered about the step boundaries: a stutter on fine water at 60 fps. Drawn at
	// the clock's render time, between the pose before her last step and her pose now, she moves by each frame's length.
	// (Not in the showroom, which puts her back on her spot between steps, nor in a -SailingRun slide.)
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	if (bBetweenSteps)
	{
		if (!GM || bRunning || ShowroomStage != EShowroomStage::None
			|| !PoseBeforeLast.BlendTo(Origin, Q, Boat.GetState().Time, GM->GetRenderTime(), Stepper.GetStepDt(), kDrawBetweenStepsMaxM, kDrawBetweenStepsMaxTurnRad, DrawnTime))
		{
			DrawnTime = Boat.GetState().Time;   // (drawn where she is)
		}
	}
	else
	{
		PoseBeforeLast.bValid = false;   // re-placed, reset or not hers to step: from here, not from before
		if (bTrafficBoat && !bGhost && GM)
		{
			// An AI boat is stepped to the clock by the traffic simulation, which keeps no pose before: drawn back along her
			// velocity and turn to the render time (at most a step, 8 ms: straight lines are exact enough), so she moves
			// as smoothly as the water and the camera now do (QA on #787: alongside at a start she jittered 2-3 cm).
			// (From her own time: the traffic simulation's stepper can sit a step off the clock now and then. The ghost is
			// drawn as its replay is sampled: smoothly in the debrief, at her steps in a ghost race.)
			const double Lag = FMath::Clamp(Boat.GetState().Time - GM->GetRenderTime(), 0.0, 2.0 * Stepper.GetStepDt());
			if (Lag > 0.0)
			{
				const FBoatState& St = Boat.GetState();
				Origin = Origin - St.Velocity * Lag;
				const double Rate = St.AngularVelocity.Length();   // body frame
				if (Rate * Lag > 1e-7) Q = (Q * Quat::FromAxisAngle(St.AngularVelocity, -Rate * Lag)).Normalized();
				DrawnTime = St.Time - Lag;
			}
		}
	}
	DrawnOrigin = Origin;
	DrawnOrientation = Q;
	// World streaming: the physics is in the map frame (doubles), the actor in the render frame (SailingFrame.h).
	const FVector To = SailingFrame::ToWorld(GetWorld(), Origin.X, Origin.Y, Origin.Z) + FVector(0.0, 0.0, WaterSurfaceZ);
	// Put somewhere new (not sailed there): the chase camera starts at her rather than flying over (SnapChaseCamera).
	if (FVector::DistSquared(To, GetActorLocation()) > FMath::Square(ChaseSnapJumpCm)) SnapChaseCamera();
	SetActorLocationAndRotation(To, FQuat(Q.X, Q.Y, Q.Z, Q.W));
}

FRotator ASailboatPawn::DrawnRotationOffset() const
{
	const Quat& P = Boat.GetState().Orientation;
	const FRotator Phys = FQuat(P.X, P.Y, P.Z, P.W).Rotator();
	const FRotator Drawn = FQuat(DrawnOrientation.X, DrawnOrientation.Y, DrawnOrientation.Z, DrawnOrientation.W).Rotator();
	return FRotator(FRotator::NormalizeAxis(Drawn.Pitch - Phys.Pitch), FRotator::NormalizeAxis(Drawn.Yaw - Phys.Yaw), FRotator::NormalizeAxis(Drawn.Roll - Phys.Roll));
}

void ASailboatPawn::SnapChaseCamera()
{
	if (!CameraBoom) return;
	CameraBoom->bEnableCameraLag = false;
	CameraBoom->bEnableCameraRotationLag = false;   // (Tick turns the yaw's lag back on once the snap is over)
	bChaseSnapPending = true;
	ChaseSnapFrame = GFrameCounter;
	MarkCameraCut();   // (a snap is a jump of the view: reset, back to chase, a teleport)
}

void ASailboatPawn::MarkCameraCut(int32 Frames)
{
	if (bTrafficBoat || bGhost) return;
	static SailingArgs::FCachedFlag ClassicCutArg(TEXT("SailingClassicCameraCut"));
	if (ClassicCutArg.Get()) return;
	// (never shortens a longer cut already flagged: a reset's third frame survives a view change in the same frame)
	const uint64 Until = GFrameCounter + uint64(FMath::Max(Frames, 1) - 1);
	CameraCutUntilFrame = CameraCutsMarked > 0 ? FMath::Max(CameraCutUntilFrame, Until) : Until;
	++CameraCutsMarked;
	ApplyCameraCut();
}

void ASailboatPawn::ApplyCameraCut()
{
	if (!IsCameraCutPending()) return;
	// (the flag lasts until the viewport has drawn the frame: the engine clears it after Draw, so setting it twice is fine)
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void ASailboatPawn::UpdateRigVisuals(float DeltaSeconds)
{
	SAILING_PERF_SCOPE(BoatVisuals);
	VisualTime += DeltaSeconds;
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();

	// Casting off or resetting the boat must never leave an eye in the closing door.
	if (WalkArea == EWalkArea::Stern && (!IsTiedUp() || PlatformParts.IsEmpty()))
		SetCockpitView(true);
	UpdatePlatform(DeltaSeconds);
	UpdateWipers(DeltaSeconds);

	// docs/traffic-rig-rate/ (TrafficRigRate.h): an AI boat's or the ghost's rig lines, sails and telltales (procedural mesh
	// sections; each rebuild is an upload the render thread waits on) are rebuilt every frame near the camera and less often
	// farther off, holding their last shape in the boat's frame in between (the boom holds with them, so the sheets and the
	// main's foot stay on it). Sails changing sides, a sail set or dropped, or the boat coming back on screen rebuild at once.
	// The player's boat and the gallery's display are never paced; nor is any boat without a player camera (tests).
	const float FrameDt = DeltaSeconds;   // (the bow wave and wetness always step by the frame)
	float RigDt = DeltaSeconds;
	bool bRigDue = true;
	if (bTrafficBoat && !bGalleryDisplay)
	{
		const UWorld* World = GetWorld();
		const APlayerController* ViewPC = World ? World->GetFirstPlayerController() : nullptr;
		const APlayerCameraManager* Cam = ViewPC ? ViewPC->PlayerCameraManager.Get() : nullptr;
		const int32 Key = (S.MainSide >= 0 ? 1 : 0) | (S.JibSide >= 0 ? 2 : 0) | (S.SpinSide >= 0 ? 4 : 0) | (T.NumSpinStrips > 0 ? 8 : 0)
			| (bSailsStowed && IsTiedUp() ? 16 : 0);
		RigVisualPending += DeltaSeconds;
		if (Cam && RigVisualBuiltAt >= 0.0)
		{
			const UPrimitiveComponent* Seen = ModelHull ? static_cast<const UPrimitiveComponent*>(ModelHull.Get()) : static_cast<const UPrimitiveComponent*>(HullMesh.Get());
			const bool bOnScreen = !Seen || Seen->WasRecentlyRendered(0.25f);
			const double DistM = FVector::Dist(Cam->GetCameraLocation(), GetActorLocation()) / CmPerMeter;
			const bool bForce = Key != RigVisualKey || (bOnScreen && !bRigVisualOnScreen);
			bRigVisualOnScreen = bOnScreen;
			bRigDue = bForce || TrafficRigRate::Due(TrafficRigRate::IntervalSeconds(DistM, bOnScreen), TrafficRigRate::Phase(GetUniqueID()),
				RigVisualBuiltAt, VisualTime);
		}
		if (bRigDue)
		{
			RigDt = RigVisualPending;
			RigVisualPending = 0.f;
			RigVisualBuiltAt = VisualTime;
			RigVisualKey = Key;
		}
	}

	// Graphics G6: tied up in her slip, a keelboat's sails are stowed (the berthed dress), the boom on the centreline.
	if (GuestLines || bGuestPier) DrawGuestLines();
	const bool bStowed = IsAtAnchor() || IsAtGuestPier() || (bSailsStowed && StowedDress && IsTiedUp()) || (HoistAfterCastOff.bPending && StowedDress);
	if (bStowed != bStowedShown)
	{
		bStowedShown = bStowed;
		if (StowedDress) StowedDress->SetVisibility(bStowed);
		MainSail->SetVisibility(!bStowed);
		JibSail->SetVisibility(!bStowed && Boat.GetConfig().HasJib());
		if (TelltaleRibbons) TelltaleRibbons->SetVisibility(!bStowed);
		if (ModelMast) ModelMast->SetVisibility(!bStowed || !StowedDress);   // the dress carries its own (straight) mast and standing rig
		if (RigLines) RigLines->SetVisibility(!bStowed || !StowedDress);
		if (TravelerCar) TravelerCar->SetVisibility(!bStowed);
	}
	// Boom along -X turned by yaw psi points at (-cos psi, -sin psi); the sail chord is (-cos a, side sin a).
	// (Rig clearance: turned as the main's foot was last frame to keep it off the shrouds, FSailCloth::GetFootTurn.)
	if (bRigDue) BoomPivot->SetRelativeRotation(FRotator(0.f, bStowed ? 0.f : -FMath::RadiansToDegrees(S.BoomAngle) + FMath::RadiansToDegrees(MainCloth.GetFootTurn()), 0.f));
	// (A raked stock, Bluebonnet's: the rudder turns about its own axis, RudderAxes, rather than the vertical.)
	for (int32 K = 0; K < RudderPivots.Num(); ++K)
	{
		const FVector Axis = RudderAxes.IsValidIndex(K) ? RudderAxes[K] : FVector::UpVector;
		if (Axis.Equals(FVector::UpVector)) RudderPivots[K]->SetRelativeRotation(FRotator(0.f, -FMath::RadiansToDegrees(S.RudderAngle), 0.f));
		else RudderPivots[K]->SetRelativeRotation(FQuat(Axis, -S.RudderAngle));
	}
	// The foiling moth (docs/moth-physics): the elevator at the twist grip's angle, the flap where the wand's linkage has it,
	// the wand at its angle from the vertical (drawn at the 19 deg it trails flying, so turned by the difference; a positive
	// pitch takes a part's trailing edge down, and swings the trailing wand forward).
	if (ElevatorPivot) ElevatorPivot->SetRelativeRotation(FRotator(float(T.ElevatorDeg), 0.f, 0.f));
	if (FlapPivot) FlapPivot->SetRelativeRotation(FRotator(float(T.FlapDeg), 0.f, 0.f));
	if (WandPivot) WandPivot->SetRelativeRotation(FRotator(-float(T.WandDeg - Boat.GetConfig().Wand.SetAngleDeg), 0.f, 0.f));
	// Catalina 22 rebuild (docs/c22-13): the swing keel wound toward the physics' Board, the blade kicked up as the physics has it.
	if (KeelPivot || BladePivots.Num())
	{
		for (const FFoilDef& Foil : Boat.GetConfig().Foils)
		{
			if (KeelPivot && Foil.Swing.size() >= 2)
			{
				const double Target = KeelSwingTurn(Foil, Controls.Board, KeelPinM.X, KeelPinM.Y);
				const double Step = KeelWindRate * FMath::Max(double(DeltaSeconds), 0.0);
				KeelTurnShown = Target > KeelTurnShown ? FMath::Min(Target, KeelTurnShown + Step) : FMath::Max(Target, KeelTurnShown - Step);
				KeelPivot->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(KeelTurnShown), 0.0, 0.0));   // (a negative pitch takes the foot aft)
			}
			if (BladePivots.Num() && Foil.KickUpAngle > 0.0)
			{
				for (USceneComponent* BladePivot : BladePivots) BladePivot->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(BladeKickTurn(Foil, T.RudderKick)), 0.0, 0.0));
			}
		}
	}
	// Hobie 16 rebuild (docs/hobie16-11): the tiller crossbar stays on both arms' ends as the rudders turn.
	if (ModelTillerBar && RudderPivots.Num() >= 2)
	{
		FVector BarCm;
		double BarYaw = 0.0;
		TillerBarPose(RudderPivots[0]->GetRelativeLocation(), RudderPivots[1]->GetRelativeLocation(), TillerArmCm, TillerBarRestCm, S.RudderAngle, BarCm, BarYaw);
		ModelTillerBar->SetRelativeLocationAndRotation(BarCm, FRotator(0.0, BarYaw, 0.0));
	}
	// J-Class 14: her wheel turns with the rudder about its shaft (WheelTurnFor: 1.5 turns to hard over, the top to starboard
	// as the bow goes to starboard).
	if (WheelPivot) WheelPivot->SetRelativeRotation(FQuat(WheelAxis, WheelTurnFor(S.RudderAngle, Boat.GetConfig().MaxRudderAngleDeg)));
	// The Veyrholm 69's two wheels on one steering system (about three turns lock to lock).
	for (UStaticMeshComponent* Wheel : HelmWheels)
		Wheel->SetRelativeRotation(FRotator(0, 0, 540.0 * FMath::RadiansToDegrees(S.RudderAngle) / Boat.GetConfig().MaxRudderAngleDeg));
	// The fly points into the apparent wind (where it comes from).
	MastheadFly->SetRelativeRotation(FRotator(0.f, FMath::RadiansToDegrees(T.ApparentWindAngle), 0.f));

	const FBoatConfig& Cfg = Boat.GetConfig();
	{
		SAILING_PERF_SCOPE(Crew);
		UpdateCrewShown();
		UpdateCrewFigures(DeltaSeconds);
		// Hidden figures hold nothing: the tiller extension, mainsheet and jib tail lie where they rest.
		if (!bCrewShownApplied) { HelmGripCm.Reset(); MainGripCm.Reset(); JibGripCm.Reset(); }
		UpdateCrewFalls(DeltaSeconds);
		UpdateCrewGroomLOD();
	}

	if (ModelHull && bRigDue)
	{
		SAILING_PERF_SCOPE(RigLines);
		UpdateModelRig(RigDt);
	}
	// Probes: -SailingSailsDown with -SailingMooring strikes the player's sails: no cloth stepped or drawn, while the
	// physics, boom and hull ride the mooring as before (docs/budget/perf-sun-setters-2026-10-17.md, the parked VSM lead).
	static SailingArgs::FCachedFlag SailsDownArg(TEXT("SailingSailsDown"));
	const bool bSailsDown = IsAtAnchor() || IsAtGuestPier() || (!bTrafficBoat && !Boat.GetMooringLines().empty() && SailsDownArg.Get());
	if (bSailsDown)
	{
		MainSail->SetVisibility(false);
		JibSail->SetVisibility(false);
		if (TelltaleRibbons) TelltaleRibbons->SetVisibility(false);
	}
	if (!bRigDue)
	{
		// (paced: the sails, telltales and fittings hold their last shape this frame)
		if (ModelHull || bShipOutsideModel) UpdateBoatWetness(FrameDt);
		return;
	}
	DeltaSeconds = RigDt;   // the sails' cloth and the spinnaker's gybe timing take the time since they were last built
	if (bStowed || bSailsDown)
	{
		SpinSail->SetVisibility(false);
		SpinRig = FSpinnakerRig();
		UpdateKitFittings(); // the hanks and the head shackle go with the jib
		if (ModelHull || bShipOutsideModel) UpdateBoatWetness(FrameDt);
		return;
	}
	SAILING_PERF_SCOPE_BEGIN(Sails);
	// A reef changes the main's planform: rebuild its cloth.
	const double MainHead = Cfg.Main.NumStrips > 0 ? Cfg.Main.Strips[Cfg.Main.NumStrips - 1].ZTop : -1.0;
	if (MainHead != ClothMainHeadZ)
	{
		MainCloth.Init(Cfg.Main, ESailKind::Main);
		ClothMainHeadZ = MainHead;
		MainSail->ClearAllMeshSections();
	}
	// docs/sail-parallel/: the sails step side by side (UpdateSailCloths).
	TArray<FSailUpdate, TInlineAllocator<3>> SailUpdates;
	SailUpdates.Add({ MainSail, &MainCloth, T.MainStrips, S.MainSide });
	// Feedback #20 follow-up: the jib's head at the forestay's top on a model that has one (the hero J/22's is 42 cm under
	// the physics jib's head). Its Hounds is also the spinnaker's mast front below.
	const bool bHounds = ModelMast && ModelMast->DoesSocketExist(TEXT("Hounds"));
	const FVector Hounds = bHounds ? RigPoint(ModelMast, TEXT("Hounds")) : FVector::ZeroVector;
	if (Cfg.HasJib())
	{
		FVector JibHead;
		if (bHounds && JibHeadCm(Cfg, Hounds, JibHead)) JibCloth.SetHeadPoint(JibHead);
		else JibCloth.ClearHeadPoint();
		SailUpdates.Add({ JibSail, &JibCloth, T.JibStrips, S.JibSide });
	}
	SpinSail->SetVisibility(T.NumSpinStrips > 0);
	if (T.NumSpinStrips > 0)
	{
		// Feedback #20: the head on its halyard at the mast (the model mast's Hounds when it is forward of the config's front), over
		// the jib's head as its cloth draws it, the luff kept ahead of the jib's.
		const FSailCloth* Jib = Cfg.HasJib() ? &JibCloth : nullptr;
		SpinCloth.SetHeadPoint(SpinnakerHeadCm(Cfg, bHounds ? &Hounds : nullptr, Jib), Jib);
		// Feedback #25: a poled spinnaker between its tack on the pole's end and its clew on the sheet (the physics' foot swung
		// the clew metres out over the water); its pole, guy and sheet are drawn from SpinRig (UpdateModelRig).
		// QA on #728: the crew don't gybe the pole on every roll. The physics flips the sail's side within 2 deg of dead
		// downwind; the drawn rig follows once the new side has held for SpinGybeSeconds (or at once when it wasn't drawn),
		// and snaps across (a gybe) instead of smearing through the mast. The pole follows the apparent wind over a second.
		constexpr float SpinGybeSeconds = 1.f;
		const double Awa = FMath::Abs(T.ApparentWindAngle);
		if (!SpinRig.bValid) { SpinDrawSide = S.SpinSide >= 0 ? 1 : -1; SpinSideHeldFor = 0.f; SpinAwaDrawn = Awa; }
		else if ((S.SpinSide >= 0 ? 1 : -1) != SpinDrawSide)
		{
			SpinSideHeldFor += DeltaSeconds;
			if (SpinSideHeldFor >= SpinGybeSeconds) { SpinDrawSide = -SpinDrawSide; SpinSideHeldFor = 0.f; SpinCloth.Reset(); }
		}
		else SpinSideHeldFor = 0.f;
		SpinAwaDrawn = FMath::FInterpTo(SpinAwaDrawn, Awa, double(DeltaSeconds), 1.0);
		SpinRig = SpinnakerRigCm(Cfg, SpinDrawSide, SpinAwaDrawn, Controls.SpinSheet, SpinCloth.FootChord(), bHounds ? &Hounds : nullptr);
		if (SpinRig.bValid) SpinCloth.SetCorners(SpinRig.Tack, SpinRig.Clew);
		else SpinCloth.ClearCorners();
		if (!SpinCloth.HasCorners()) SpinRig = FSpinnakerRig();
		SailUpdates.Add({ SpinSail, &SpinCloth, T.SpinStrips, SpinRig.bValid ? SpinDrawSide : S.SpinSide });
	}
	else SpinRig = FSpinnakerRig();
	UpdateSailCloths(SailUpdates, DeltaSeconds);
	if (Cfg.HasJib()) JibClewCm = JibCloth.PointAt(1.f, 0.f); // where the jib sheets lead from
	UpdateKitFittings();
	SAILING_PERF_SCOPE_END(Sails);
	{ SAILING_PERF_SCOPE(Telltales); UpdateTelltaleRibbons(); }
	if (ModelHull || bShipOutsideModel)   // (a ship's outside model: her bow curl only, docs/frigate-teeth/)
	{
		UpdateBoatWetness(FrameDt);
	}
}

void ASailboatPawn::BuildSailMesh(UProceduralMeshComponent* Mesh, const FSailGeometry& Geo, const FSailStripState* Strips, int32 Side, bool bMain)
{
	const int32 N = Geo.NumStrips;
	const int32 Rows = N + 1;
	const int32 Cols = 10;

	// Shape at each row (strip boundary): interpolate the strips on either side.
	struct FRow { double Z, LuffX, Chord, Angle, Camber, Luff; };
	TArray<FRow, TInlineAllocator<8>> RowData;
	const double LuffSlope = N > 1 ? (Geo.Strips[N - 1].LuffX - Geo.Strips[0].LuffX) / (0.5 * (Geo.Strips[N - 1].ZBottom + Geo.Strips[N - 1].ZTop) - 0.5 * (Geo.Strips[0].ZBottom + Geo.Strips[0].ZTop)) : 0.0;
	const double LuffZ0 = 0.5 * (Geo.Strips[0].ZBottom + Geo.Strips[0].ZTop);
	for (int32 R = 0; R < Rows; ++R)
	{
		const int32 A = FMath::Clamp(R - 1, 0, N - 1);
		const int32 B = FMath::Clamp(R, 0, N - 1);
		FRow Row;
		Row.Z = R < N ? Geo.Strips[R].ZBottom : Geo.Strips[N - 1].ZTop;
		Row.LuffX = Geo.Strips[0].LuffX + LuffSlope * (Row.Z - LuffZ0);
		if (R == 0) Row.Chord = Geo.Strips[0].Chord * 1.15;
		else if (R == N) Row.Chord = FMath::Max(0.08, Geo.Strips[N - 1].Chord * 0.55);
		else Row.Chord = 0.5 * (Geo.Strips[A].Chord + Geo.Strips[B].Chord);
		Row.Angle = 0.5 * (Strips[A].AngleFromCenterline + Strips[B].AngleFromCenterline) * Side;
		Row.Camber = 0.5 * (Strips[A].Camber + Strips[B].Camber);
		auto Flutter = [](const FSailStripState& St) { return St.Flow == ESailFlow::Luffing || St.Flow == ESailFlow::Backed ? 1.0 : 0.0; };
		Row.Luff = 0.5 * (Flutter(Strips[A]) + Flutter(Strips[B]));
		// A backed sail bulges to windward.
		if (Strips[A].Flow == ESailFlow::Backed && Strips[B].Flow == ESailFlow::Backed)
		{
			Row.Camber = -Row.Camber;
		}
		RowData.Add(Row);
	}

	TArray<FVector> Verts;
	Verts.SetNumUninitialized(Rows * Cols * 2);
	for (int32 R = 0; R < Rows; ++R)
	{
		const FRow& Row = RowData[R];
		const Vec3 Chord = SailChordDir(Row.Angle, Side);
		const Vec3 Leeward = Vec3(Chord.Y, -Chord.X, 0.0) * Side;
		for (int32 C = 0; C < Cols; ++C)
		{
			const double U = double(C) / (Cols - 1);
			double Depth = 4.0 * Row.Camber * Row.Chord * U * (1.0 - U) * (1.0 + 0.3 * (1.0 - 2.0 * U)); // draft a little forward
			// Luffing: the front of the sail ripples and flogs.
			Depth += Row.Luff * 0.07 * Row.Chord * FMath::Sin(VisualTime * 24.0 + U * 9.0 + R * 1.3) * FMath::Sqrt(1.0 - U);
			const Vec3 P = Vec3(Row.LuffX, 0.0, Row.Z) + Chord * (U * Row.Chord) + Leeward * Depth;
			Verts[R * Cols + C] = ToCm(P);
		}
	}
	if (!bMain)
	{
		// Over the deck and cabin top, as the cloth's jib is (FSailCloth::KeepAboveFloor: a genoa's level foot at the tack's
		// height crossed the Catalina 30's trunk through a tack).
		const FBoatConfig& FloorCfg = Boat.GetConfig();
		for (int32 I = 0; I < Rows * Cols; ++I)   // (the front face: the back is copied from it below)
		{
			FVector& Q = Verts[I];
			const double Under = CrewFloorZ(FloorCfg, Q.X / CmPerMeter, Q.Y / CmPerMeter, bModelTravelerBridge) * CmPerMeter;
			if (Under > -1e8 && Q.Z < Under + FSailCloth::FloorGapCm) Q.Z = Under + FSailCloth::FloorGapCm;
		}
		JibClewCm = Verts[Cols - 1]; // the foot's leech end: where the jib sheets lead from
	}
	// Back face: same positions, separate vertices so it can carry the opposite normal.
	for (int32 I = 0; I < Rows * Cols; ++I)
	{
		Verts[Rows * Cols + I] = Verts[I];
	}

	TArray<FVector> Normals;
	Normals.SetNumUninitialized(Verts.Num());
	for (int32 R = 0; R < Rows; ++R)
	{
		for (int32 C = 0; C < Cols; ++C)
		{
			const FVector DU = Verts[R * Cols + FMath::Min(C + 1, Cols - 1)] - Verts[R * Cols + FMath::Max(C - 1, 0)];
			const FVector DV = Verts[FMath::Min(R + 1, Rows - 1) * Cols + C] - Verts[FMath::Max(R - 1, 0) * Cols + C];
			const FVector Nrm = FVector::CrossProduct(DU, DV).GetSafeNormal();
			Normals[R * Cols + C] = Nrm;
			Normals[Rows * Cols + R * Cols + C] = -Nrm;
		}
	}

	const bool bCreate = Mesh->GetNumSections() == 0;
	if (bCreate)
	{
		TArray<int32> Tris;
		for (int32 R = 0; R < Rows - 1; ++R)
		{
			for (int32 C = 0; C < Cols - 1; ++C)
			{
				const int32 V0 = R * Cols + C, V1 = V0 + 1, V2 = V0 + Cols, V3 = V2 + 1;
				Tris.Append({ V0, V2, V1, V1, V2, V3 });
				const int32 O = Rows * Cols;
				Tris.Append({ O + V0, O + V1, O + V2, O + V1, O + V3, O + V2 });
			}
		}
		TArray<FVector2D> UV;
		UV.SetNumZeroed(Verts.Num());
		Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV, {}, {}, false);
	}
	else
	{
		Mesh->UpdateMeshSection_LinearColor(0, Verts, Normals, {}, {}, {});
	}
}

void ASailboatPawn::UpdateTelltales()
{
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const FBoatConfig& Cfg = Boat.GetConfig();

	auto Place = [](UStaticMeshComponent* Tell, const Vec3& Attach, const FVector& Dir, float LengthCm)
	{
		const FVector D = Dir.GetSafeNormal();
		Tell->SetRelativeLocation(ToCm(Attach) + D * (LengthCm * 0.5f));
		Tell->SetRelativeRotation(D.Rotation());
	};

	// Jib luff telltales, windward (index 2k) and leeward (2k+1... colored by side) at three heights.
	for (int32 K = 0; K < 3 && Cfg.HasJib(); ++K)
	{
		const FSailStripState& St = T.JibStrips[K];
		const FSailStripGeometry& G = Cfg.Jib.Strips[K];
		const double Angle = St.AngleFromCenterline * S.JibSide;
		const Vec3 Chord = SailChordDir(Angle, S.JibSide);
		const Vec3 Leeward = Vec3(Chord.Y, -Chord.X, 0.0) * S.JibSide;
		const Vec3 Base = Vec3(G.LuffX, 0.0, 0.5 * (G.ZBottom + G.ZTop)) + Chord * 0.25;
		const FVector Aft(Chord.X, Chord.Y, 0.0);
		const float Flick = FMath::Sin(VisualTime * 30.f + K * 2.f);

		// Windward ribbon lifts and flutters when you pinch (angle of attack near the luff angle).
		const bool bWindwardLifting = St.Flow == ESailFlow::Luffing || St.Flow == ESailFlow::Backed || St.AlphaN < St.LuffAlpha + 3.0 * kDegToRad;
		const FVector WindwardDir = bWindwardLifting ? Aft * 0.4f + FVector(0, 0, 0.9f + 0.3f * Flick) : Aft + FVector(0, 0, 0.05f * Flick);
		// Leeward ribbon stalls (droops and twirls) when over-trimmed.
		const bool bLeewardStalled = St.Flow == ESailFlow::Stalled;
		const FVector LeewardDir = bLeewardStalled ? Aft * 0.3f + FVector(0, 0, -0.9f) + FVector(Leeward.X, Leeward.Y, 0) * (0.4f * Flick) : Aft + FVector(0, 0, 0.05f * Flick);

		// Index 2k = port side ribbon, 2k+1 = starboard side; which is windward depends on the jib's side.
		const Vec3 PortAttach = Base + Vec3(0, -0.02, 0);
		const Vec3 StbdAttach = Base + Vec3(0, 0.02, 0);
		const bool bJibOnStarboard = S.JibSide > 0; // wind from port: port ribbon is windward
		Place(JibTelltales[2 * K], PortAttach, bJibOnStarboard ? WindwardDir : LeewardDir, 18.f);
		Place(JibTelltales[2 * K + 1], StbdAttach, bJibOnStarboard ? LeewardDir : WindwardDir, 18.f);
	}

	// Main leech telltales at the leech of the upper three strips: stream aft when the flow leaves the leech cleanly.
	for (int32 K = 0; K < 3; ++K)
	{
		const int32 StripIndex = K + 1;
		const FSailStripState& St = T.MainStrips[StripIndex];
		const FSailStripGeometry& G = Cfg.Main.Strips[StripIndex];
		const double Angle = St.AngleFromCenterline * S.MainSide;
		const Vec3 Chord = SailChordDir(Angle, S.MainSide);
		const Vec3 Leeward = Vec3(Chord.Y, -Chord.X, 0.0) * S.MainSide;
		const Vec3 Leech = Vec3(G.LuffX, 0.0, 0.5 * (G.ZBottom + G.ZTop)) + Chord * G.Chord;
		const float Flick = FMath::Sin(VisualTime * 26.f + K * 1.7f);
		const FVector Aft(Chord.X, Chord.Y, 0.0);
		const FVector Dir = St.Flow == ESailFlow::Stalled
			? FVector(Leeward.X, Leeward.Y, 0) * 0.9f + Aft * 0.2f + FVector(0, 0, 0.3f * Flick) // curls behind the leech
			: (St.Flow == ESailFlow::Luffing ? Aft + FVector(0, 0, 0.5f * Flick) : Aft + FVector(0, 0, 0.05f * Flick));
		Place(LeechTelltales[K], Leech, Dir, 22.f);
	}
}

void ASailboatPawn::UpdateStations(FStationInput& Out)
{
	// Prologue step 2: crew-station mode while a scene runs (never on traffic boats or the ghost); normal sailing otherwise.
	Out = FStationInput();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FScriptedScene* Scene = GM && !bTrafficBoat && !bGhost ? GM->GetScene() : nullptr;
	// #402: a scene whose steps name no station (the first job) leaves the player on the boat's own helm and sheets.
	if (Scene && !Algo::AnyOf(Scene->GetSteps(), [](const FSceneStep& S) { return !S.Station.empty(); })) Scene = nullptr;
	if (!Scene)
	{
		if (Stations.IsActive()) Stations.Reset(Boat, Controls, ECrewStation::None);
		return;
	}
	if (!Stations.IsActive())
	{
		Stations.Config = FStationConfig::For(Boat.GetConfig());
		Stations.Reset(Boat, Controls, ECrewStation::JibTrimmer); // a new hand starts on the jib
		SceneStationSerial = 0;
	}
	if (Scene->GetStationSerial() != SceneStationSerial)
	{
		SceneStationSerial = Scene->GetStationSerial();
		Stations.MoveTo(Boat, CrewStationFromName(Scene->GetStation()));
	}
	if (bStationKeyPressed)
	{
		bStationKeyPressed = false;
		Stations.MoveTo(Boat, NextCrewStation(Stations.GetStation()));
	}
	auto Held = [this](FName Action)
	{
		const float* V = bMenuOpen ? nullptr : HeldAxes.Find(Action);
		return V ? double(*V) : 0.0;
	};
	Out.Wheel = Held(NAME_Tiller);
	Out.JibSheet = Held(NAME_JibSheet);
	Out.Grind = Held(TEXT("Grind"));
	Out.GrindTaps = GrindTaps;
	Out.MainSheet = Held(NAME_MainSheet);
	Out.Traveller = Held(NAME_Traveler);
	Out.bTravellerDump = bTravellerDumpPressed;
}

void ASailboatPawn::ApplyHeldInputs(float DeltaSeconds)
{
	const bool bSimple = USailingSettings::Get()->UseSimpleControls();
	auto Held = [this, bSimple](FName Action)
	{
		// (walking her decks, the keys are your feet's: the helmsman has her, WalkPilot)
		if (((WalkArea != EWalkArea::None) && (Action == NAME_MainSheet || Action == NAME_Tiller)) || bMenuOpen || bWalking || (bSimple && IsCrewHandled(Action))) return 0.f;
		const float* V = HeldAxes.Find(Action);
		return V ? *V : 0.f;
	};
	auto Adjust = [&](double& Value, FName Action, double Rate, double Lo, double Hi)
	{
		const float H = Held(Action);
		if (H != 0.f)
		{
			Value = FMath::Clamp(Value + H * Rate * DeltaSeconds, Lo, Hi);
			LastManualTrimTime = Boat.GetState().Time;
		}
	};
	// Prologue step 2: at a crew station the hands go to the station merge (UpdateStations), not straight to the controls.
	if (Stations.IsActive()) return;
	Adjust(Controls.MainSheet, NAME_MainSheet, 0.35, 0.0, 1.0);
	// Feedback #23: an ease by hand is kept when the trim assist takes over again; a trim by hand hands the main back to it.
	// (Before, the assist hauled the eased main back to its own trim 4 s after the key was let go.)
	if (const float MainHeld = Held(NAME_MainSheet); MainHeld > 0.f) TrimAssist.PlayerEasedMain(Boat, Controls.MainSheet);
	else if (MainHeld < 0.f) TrimAssist.PlayerTrimmedMain();
	// With the spinnaker up the jib-sheet keys trim the spinnaker sheet (the jib is in its shadow anyway).
	Adjust(Controls.bSpinnaker ? Controls.SpinSheet : Controls.JibSheet, NAME_JibSheet, 0.35, 0.0, 1.0);
	// Engine: throttle and (twin engines) the split, held to change; 0 is neutral.
	if (!Boat.GetConfig().Engines.empty())
	{
		const float Throttle = Held(TEXT("Throttle"));
		if (Throttle != 0.f) Controls.Throttle = FMath::Clamp(Controls.Throttle + Throttle * 0.5 * DeltaSeconds, -1.0, 1.0);
		const float Split = Held(TEXT("ThrottleSplit"));
		if (Boat.GetConfig().Engines.size() >= 2 && Split != 0.f) Controls.ThrottleSplit = FMath::Clamp(Controls.ThrottleSplit + Split * 0.8 * DeltaSeconds, -1.0, 1.0);
	}
	Adjust(Controls.Traveler, NAME_Traveler, 0.8, -1.0, 1.0);
	// (Hike is yours in both layouts.)
	Adjust(Controls.Hike, NAME_Hike, 0.8, -1.0, 1.0);
	if (Held(NAME_Hike) != 0.f) LastManualHikeTime = Boat.GetState().Time;
	Adjust(Controls.Vang, NAME_Vang, 0.5, 0.0, 1.0);
	Adjust(Controls.Cunningham, NAME_Cunningham, 0.5, 0.0, 1.0);
	Adjust(Controls.Outhaul, NAME_Outhaul, 0.5, 0.0, 1.0);
	Adjust(Controls.Backstay, NAME_Backstay, 0.5, 0.0, 1.0);

	// Tiller: follows the stick or keys, with a short ramp so tapping a key gives a small correction.
	if (bVoyagePilot && FMath::Abs(Held(NAME_Tiller)) > .05f) ReleaseVoyagePilot();
	Controls.Tiller = FMath::FInterpConstantTo(Controls.Tiller, Held(NAME_Tiller), DeltaSeconds, 2.5f);
}

void ASailboatPawn::OnAxis(const FInputActionValue& Value, FName Action)
{
	const float V = Value.Get<float>();
	HeldAxes.FindOrAdd(Action) = V;
	if (Action == TEXT("PhotoSpeed") && FreeCam && bPhoto && FMath::Abs(V) > 0.5f && FPlatformTime::Seconds() >= NextPhotoSpeedStep)
	{
		StepPhotoSpeed(V > 0.f ? 1 : -1);   // = and - (held, they repeat)
	}
	if (Action == TEXT("PhotoZoom") && FreeCam && bPhoto && FMath::Abs(V) > 0.5f && IsPhotoAltHeld())
	{
		StepPhotoSpeed(V > 0.f ? 1 : -1);   // Alt and the wheel: the speed
	}
	else if (Action == TEXT("PhotoZoom") && FreeCam && bPhoto && FMath::Abs(V) > 0.5f && FPlatformTime::Seconds() >= NextPhotoZoomStep)
	{
		// Camera views slice 2: the wheel zooms the lens from one focal mark to the next (the panel's Lens row: 14 to
		// 200 mm on full frame).
		UCameraComponent* Lens = FreeCam->GetCamera();
		Lens->SetFieldOfView(FMath::Clamp(PhotoMath::FovForFocal(PhotoMath::StepFocal(PhotoMath::FocalForFov(Lens->FieldOfView), V > 0.f ? 1 : -1)), 10.f, 110.f));
		NextPhotoZoomStep = FPlatformTime::Seconds() + 0.12;
		PhotoReadoutUntil = FPlatformTime::Seconds() + 2.0;
	}
}

void ASailboatPawn::OnAxisReleased(const FInputActionValue& Value, FName Action)
{
	HeldAxes.FindOrAdd(Action) = 0.f;
}

void ASailboatPawn::OnLook(const FInputActionValue& Value)
{
	// Ignore the camera in scripted runs, and clamp single events: capturing the mouse at launch can deliver one huge jump.
	float BenchSeconds = 0.f;
	if (bDemo || FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), BenchSeconds))
	{
		return;
	}
	const FVector2D Raw = Value.Get<FVector2D>().ClampAxes(-10.0, 10.0);
	// Settings > Look speed and Invert up and down (docs/camera-views/) for the cameras; the chart pans by the raw move.
	const USailingSettings* LookSettings = USailingSettings::Get();
	const float LookSpeed = FMath::Clamp(LookSettings->LookSpeed, 0.25f, 3.f);
	const FVector2D Delta(Raw.X * LookSpeed, Raw.Y * LookSpeed * (LookSettings->bInvertLook ? -1.f : 1.f));
	if (bWatching && GhostBoat)
	{
		GhostBoat->AddCameraOrbit(Delta, 0.f);
		return;
	}
	if (bPhoto)
	{
		// X held (camera views slice 3): the right stick's sideways push tilts the horizon instead (the look is per second:
		// back to the stick's push); with the pointer out (Alt), the mouse is the pointer's.
		if (IsPhotoAltHeld())
		{
			if (SailUI::UsingGamepad()) PhotoAltRoll = FMath::Clamp(float(Raw.X) / FMath::Max(60.f * GetWorld()->GetDeltaSeconds(), 1e-3f), -1.f, 1.f);
			return;
		}
		if (FreeCam) FreeCam->AddLook(Delta);
		return;
	}
	if (bChartOpen)
	{
		// The crosshair stays in the middle; the chart slides under it (mouse right = look east, up = north).
		ChartCenter += FVector2D(Raw.Y, Raw.X) * ChartMetersPerPixel * 4.0;
		return;
	}
	if (bWalking)
	{
		// On deck the look is your head's (UpdateWalk hands it to the walker).
		WalkLook += Delta;
		return;
	}
	if (!Delta.IsNearlyZero()) LastLookSeconds = FPlatformTime::Seconds();   // the chase eases back behind her after a while
	CameraYaw = SailingAngles::WrapDegrees(CameraYaw + Delta.X);
	// (the cockpit look keeps its own range: UpdateCockpitCamera clamps it; the arm's limit is the chase camera's)
	// (a mounted camera's look is an offset from its own aim: UpdateMountedCamera)
	CameraPitch = bCockpit ? FMath::Clamp(CameraPitch + Delta.Y, -75.f, (WalkArea != EWalkArea::None) ? 75.f : 5.f) : IsMountedView() ? FMath::Clamp(CameraPitch + Delta.Y, -60.f, 45.f)
		: ClampChasePitch(CameraPitch + Delta.Y, -75.f, 5.f);
	ApplyChaseRotation();
}

void ASailboatPawn::OnZoom(const FInputActionValue& Value)
{
	if (bChartOpen)
	{
		ZoomChart(Value.Get<float>());
		return;
	}
	if (bWatching && GhostBoat)
	{
		GhostBoat->AddCameraOrbit(FVector2D::ZeroVector, Value.Get<float>());
		return;
	}
	if (bPhoto) return; // the wheel is photo mode's speed (PhotoSpeed, in its own context)
	if (IsMountedView())
	{
		// (a mounted camera stays where it is mounted: the wheel zooms its lens)
		MountFov = ChaseCamera::ZoomFov(MountFov, Value.Get<float>());
		return;
	}
	// By ratio inside the rig's range (docs/camera-views/): a notch is the same share of the way near and far, and the
	// socket's push grows with the arm, so the boat keeps her place on screen.
	CameraDistance = ChaseCamera::Zoom(ChaseRig, CameraDistance, Value.Get<float>());
	CameraBoom->TargetArmLength = CameraDistance;
	UpdateChaseSocket();
	// (zoomed out, the pitch the limit allows is lower: the arm comes down with it rather than the lens going under)
	if (!bCockpit)
	{
		CameraPitch = ClampChasePitch(CameraPitch, -75.f, 5.f);
		ApplyChaseRotation();
	}
}

void ASailboatPawn::OnButton(const FInputActionValue& Value, FName Action)
{
	// Paused, only the Why key and Esc reach here (bTriggerWhenPaused), and only to close the why (docs/hud-coaching/).
	if (UGameplayStatics::IsGamePaused(this) && Action != TEXT("CoachWhy") && !(Action == TEXT("Menu") && bCoachWhy)) return;
	USailingSettings* Settings = USailingSettings::Get();
	if (bKeysOpen)
	{
		if (bCapturingKey) return; // the next key pressed is taken in Tick
		if (Action == TEXT("Menu")) { bKeysOpen = false; bMenuOpen = true; }
		else if (Action == TEXT("MenuUp") && KeyRows.Num()) KeysIndex = (KeysIndex + KeyRows.Num() - 1) % KeyRows.Num();
		else if (Action == TEXT("MenuDown") && KeyRows.Num()) KeysIndex = (KeysIndex + 1) % KeyRows.Num();
		else if (Action == TEXT("PhotoShot"))
		{
			bCapturingKey = true;
			CaptureFrame = GFrameCounter; // the Enter that started it is not the new key
			KeysMessage = FString::Printf(TEXT("Press the new key for \"%s\" (Escape cancels)"), *KeyRows[KeysIndex].Label);
		}
		return;
	}
	if (Action == TEXT("Photo"))
	{
		SetPhoto(!bPhoto);
		return;
	}
	if (Action == TEXT("CockpitView") && !bPhoto && !bWatching && bWalking)
	{
		// (on deck, \ takes you back to the wheel)
		SetWalking(false);
		return;
	}
	if (Action == TEXT("CockpitView") && !bPhoto && !bWatching)
	{
		// (\ goes straight to the helm and back to the last outside view)
		// The Veyrholm 69: from her helm the same key takes you below (her cabin walk); from below, back out.
		// Tied up with her platform down, the first press walks aft to the swim platform (and the next below).
		if (bCockpit && WalkArea == EWalkArea::None && IsTiedUp() && !PlatformParts.IsEmpty() && !Stations.IsActive())
		{
			EnterWalk(EWalkArea::Stern);
			return;
		}
		if (bCockpit && WalkArea != EWalkArea::Cabin && Boat.GetConfig().Type == EBoatType::HR69 && ModelHull && !Stations.IsActive())
		{
			EnterWalk(EWalkArea::Cabin);
			return;
		}
		SetCameraView(bCockpit ? (ChaseRigKind == ChaseCamera::ERig::Overview ? ChaseCamera::EView::Overview : ChaseCamera::EView::Chase) : ChaseCamera::EView::Helm, true);
		return;
	}
	if (Action == TEXT("ChangeView") && !bPhoto && !bWatching && !IsCaptureMode())
	{
		// Camera views (docs/camera-views/): Chase, Overview, Drone, Chase boat, Masthead, Transom, Bow, Helm, round again;
		// a ship has On deck after Helm.
		if (bWalking)
		{
			SetWalking(false, false);
			SetCameraView(ChaseCamera::EView::Chase, true);
		}
		else if (CanWalk() && GetCameraView() == ChaseCamera::EView::Helm) SetWalking(true);
		else SetCameraView(ChaseCamera::Next(GetCameraView()), true);
		return;
	}
	if (Action == TEXT("Replay"))
	{
		if (LastRun.IsEmpty() && !bWatching)
		{
			StatusMessage = TEXT("Nothing to replay yet: a run is kept when you reset, start a drill or start a race");
			StatusUntil = Boat.GetState().Time + 4.0;
			return;
		}
		SetWatching(!bWatching);
		return;
	}
	if (bPhoto)
	{
		if (Action == TEXT("PhotoShot")) TakePhoto();
		else if (Action == TEXT("Menu")) SetPhoto(false); // Esc (or the pad's Menu) leaves photo mode
		else if (Action == TEXT("PhotoToBoat") && FreeCam) FreeCam->SnapTo(ViewLocation(), Camera->GetComponentRotation());
		else if (Action == TEXT("PhotoOrbit") && FreeCam)
		{
			FreeCam->SetMode(FreeCam->GetMode() == EFreeCameraMode::Orbit ? EFreeCameraMode::Fly : EFreeCameraMode::Orbit);
			PhotoReadoutUntil = FPlatformTime::Seconds() + 2.0;
		}
		else if (Action == TEXT("PhotoRollReset") && FreeCam) FreeCam->ResetRoll();
		else if (Action == TEXT("PhotoHideUI"))
		{
			// A tap of View (H) opens or closes the panel; closed, the hints go with it for a clean frame.
			bPhotoPanelOpen = !bPhotoPanelOpen;
			bPhotoHideHints = !bPhotoPanelOpen;
		}
		else if (Action == TEXT("PhotoBack"))
		{
			// Bean's pick: B closes the panel first, then leaves.
			if (bPhotoPanelOpen || !bPhotoHideHints) { bPhotoPanelOpen = false; bPhotoHideHints = true; }
			else SetPhoto(false);
		}
		else if (SailingBindings::IsPhotoPanelAction(Action)) StepPhotoPanel(Action);
		return;
	}
	if (HasShipOrders() && OnOrdersButton(Action)) return;
	if (bWalking && OnWalkButton(Action)) return;
	if (bWatching)
	{
		// Scrub ten seconds at a time; play slower or faster.
		if (Action == TEXT("MenuLeft")) WatchTime = FMath::Max(0.0, WatchTime - 10.0);
		else if (Action == TEXT("MenuRight")) WatchTime = FMath::Min(LastRun.Duration(), WatchTime + 10.0);
		else if (Action == TEXT("MenuUp")) WatchSpeed = FMath::Min(WatchSpeed * 2.f, 16.f);
		else if (Action == TEXT("MenuDown")) WatchSpeed = FMath::Max(WatchSpeed * 0.5f, 0.25f);
		return;
	}
	// HUD coaching slice 2 (docs/hud-coaching/): Why, the last tip, the lesson's steps.
	if (Action == TEXT("CoachWhy")) { SetCoachWhy(!bCoachWhy); return; }
	if (Action == TEXT("Menu") && bCoachWhy) { SetCoachWhy(false); return; }   // Esc closes the why first
	if (Action == TEXT("LastTip")) { ++LastTipPresses; return; }
	if (Action == TEXT("LessonSteps")) { bLessonStepsOpen = !bLessonStepsOpen; return; }
	// The game menu (HUD coaching plan slice 3, docs/game-menu/): Tab, the controller's View, and the chart and logbook keys
	// open it (on their tab) wherever the front end runs; runs without it keep the old overlays.
	ASailingHUD* const MenuHud = [this]() -> ASailingHUD*
	{
		APlayerController* PC = Cast<APlayerController>(GetController());
		ASailingHUD* Hud = PC ? PC->GetHUD<ASailingHUD>() : nullptr;
		return Hud && Hud->UsesFrontEnd() && !bTrafficBoat ? Hud : nullptr;
	}();
	if (Action == TEXT("GameMenu"))
	{
		if (MenuHud) { bMenuOpen = false; bControlsCard = false; MenuHud->OpenGameMenu(-1); }
		else { bControlsCard = !bControlsCard; bMenuOpen = false; }
		return;
	}
	if (MenuHud && (Action == TEXT("Chart") || Action == TEXT("Logbook")))
	{
		bLogOpen = false;
		MenuHud->OpenGameMenu(int32(Action == TEXT("Chart") ? ESailScreen::Chart : ESailScreen::Logbook));
		return;
	}
	if (Action == TEXT("Menu"))
	{
		// Graphics G4: the Menu command (Esc, the controller's Menu) opens Pause (the old settings list stays for the runs
		// that start without the front end).
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ASailingHUD* Hud = PC->GetHUD<ASailingHUD>(); Hud && Hud->UsesFrontEnd() && !bTrafficBoat)
			{
				bMenuOpen = false;
				Hud->OpenPause();
				return;
			}
		}
		bMenuOpen = !bMenuOpen;
		bControlsCard = false;
		return;
	}
	if (Action == TEXT("ControlsCard"))
	{
		bControlsCard = !bControlsCard;
		bMenuOpen = false;
		return;
	}
	if (bMenuOpen)
	{
		if (Action == TEXT("MenuUp")) MenuIndex = (MenuIndex + RowCount - 1) % RowCount;
		else if (Action == TEXT("MenuDown")) MenuIndex = (MenuIndex + 1) % RowCount;
		else if (Action == TEXT("MenuLeft")) ChangeMenuValue(-1);
		else if (Action == TEXT("MenuRight")) ChangeMenuValue(1);
		return;
	}
	if (Action.ToString().StartsWith(TEXT("Menu")))
	{
		return;
	}
	if (Stations.IsActive())
	{
		// Prologue step 2: the station layer's buttons; the crew hold the boat's other commands (their keys are shared).
		if (Action == TEXT("Grind")) { ++GrindTaps; return; }
		if (Action == TEXT("TravellerDump")) { bTravellerDumpPressed = true; return; }
		if (Action == TEXT("Station")) { bStationKeyPressed = true; return; }
		if (Action == TEXT("WingOnWing") || Action == TEXT("ToggleLearning") || Action == TEXT("ToggleDifficulty") || Action == TEXT("DockLines")
			|| Action == TEXT("Spinnaker") || Action == TEXT("Reef") || Action == TEXT("Board") || Action == TEXT("Righting")
			|| Action == TEXT("EngineNeutral") || Action == TEXT("BackJib")) return;
	}
	if (Action == TEXT("Wipers") || Action == TEXT("WiperSpeed"))
	{
		if (!HasWipers() || Stations.IsActive() || WalkArea != EWalkArea::None) return;
		if (Action == TEXT("Wipers")) Wipers.Toggle();
		else Wipers.Cycle();
		StatusMessage = FString::Printf(TEXT("Wipers  %s%s"), Wipers.bPowered ? TEXT("") :
			Wipers.Phase > 0. ? TEXT("Parking  /  ") : TEXT("Off  /  "), Wipers.Label());
		StatusUntil = Boat.GetState().Time + 2.;
		return;
	}
	if (Action == TEXT("WingOnWing"))
	{
		Controls.bWingOnWing = !Controls.bWingOnWing;
	}
	else if (Action == TEXT("ToggleLearning"))
	{
		Settings->bLearningMode = !Settings->bLearningMode;
		Settings->Save();
	}
	else if (Action == TEXT("ToggleDifficulty"))
	{
		Settings->Difficulty = Settings->Difficulty == ESailingDifficulty::Easy ? ESailingDifficulty::Realistic : ESailingDifficulty::Easy;
		Settings->Save();
		ApplyDifficulty();
		if (ASailingGameMode* GameMode = GetWorld()->GetAuthGameMode<ASailingGameMode>())
		{
			GameMode->ApplyDifficultyToWind();
		}
	}
	else if (Action == TEXT("ToggleHud"))
	{
		// Graphics G4: H cycles the HUD: full, minimal (cluster, compass, drill, toasts), off (toasts only).
		// UI overhaul: the three modes are Helpful, Natural and Off, and the choice is saved (SailUI::SetUiMode).
		SailUI::SetUiMode(SailUI::EUiMode((SSailHud::Mode + 1) % 3));
	}
	else if (Action == TEXT("Wrist"))
	{
		// With the interface off the heading is on your wrist; in the other modes it is already on the screen.
		if (SSailHud::Mode == 2) GlanceAtWrist();
		else
		{
			StatusMessage = TEXT("The wrist compass is for sailing with the interface off. Your heading is at the top of the screen.");
			StatusUntil = Boat.GetState().Time + 3.0;
		}
	}
	else if (Action == TEXT("ResetBoat"))
	{
		ResetBoat();
	}
	else if (Action == TEXT("MarinaStay"))
	{
		MarinaStay();
	}
	else if (Action == TEXT("DockLines"))
	{
		ToggleDockLines();
	}
	else if (Action == TEXT("Spinnaker"))
	{
		const FBoatConfig& C = Boat.GetConfig();
		if (!C.HasSpinnaker())
		{
			StatusMessage = FString::Printf(TEXT("The %hs carries no spinnaker"), BoatDisplayName(C.Type));
		}
		else
		{
			Controls.bSpinnaker = !Controls.bSpinnaker;
			Controls.SpinSheet = 0.5;
			const TCHAR* Kind = C.bAsymmetricSpinnaker ? TEXT("Gennaker") : TEXT("Spinnaker");
			StatusMessage = FString::Printf(TEXT("%s %s"), Kind, Controls.bSpinnaker ? TEXT("up: Q/E trims its sheet") : TEXT("down"));
		}
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("Reef"))
	{
		const int32 Max = int32(Boat.GetConfig().ReefLuffFraction.size());
		Controls.Reef = Max == 0 ? 0 : (Controls.Reef + 1) % (Max + 1);
		StatusMessage = Max == 0 ? FString::Printf(TEXT("The %hs has no reef points"), BoatDisplayName(Boat.GetConfig().Type))
			: (Controls.Reef == 0 ? FString(TEXT("Reefs shaken out: full main")) : FString::Printf(TEXT("Reef %d in"), Controls.Reef));
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("Board"))
	{
		if (!Boat.GetConfig().HasBoard())
		{
			StatusMessage = TEXT("Fixed keel: nothing to raise");
		}
		else
		{
			Controls.Board = Controls.Board > 0.5 ? 0.25 : 1.0;
			StatusMessage = Controls.Board > 0.5 ? TEXT("Board down") : TEXT("Board up (less drag downwind, more leeway upwind)");
		}
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("Righting"))
	{
		Controls.bRighting = !Controls.bRighting;
		StatusMessage = Boat.GetConfig().RightingLever <= 0.0
			? FString::Printf(TEXT("This boat cannot be righted by her crew: hold %s to reset"), *SailingBindings::Label(TEXT("ResetBoat"), false, SailUI::UsingGamepad()))
			: FString(Controls.bRighting ? TEXT("Crew on the board (or the righting line): let the sheets go") : TEXT("Crew back aboard"));
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("EngineNeutral"))
	{
		Controls.Throttle = 0.0;
		Controls.ThrottleSplit = 0.0;
		if (bPassageFuel && IsAtGuestPier())
		{
			StatusMessage = FString::Printf(TEXT("Refuelled • %.2f%% added • Tank full"), Tank.Fill()*100.);
			AddLogEvent(StatusMessage);
		}
		else StatusMessage = Boat.GetConfig().Engines.empty() ? TEXT("No engine: sail her in") : TEXT("Engine in neutral");
		StatusUntil = Boat.GetState().Time + 2.0;
	}
	else if (Action == TEXT("Chart"))
	{
		const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		if (!GM || GM->GetChart().Triangles.Num() == 0)
		{
			StatusMessage = TEXT("No chart for this area: charts are for the coast (choose Galveston Bay or the Gulf when you set sail)");
			StatusUntil = Boat.GetState().Time + 3.0;
			return;
		}
		SetChartOpen(!bChartOpen);
		// Open on the boat if the GPS is on, else on the navigator's best position (the DR).
		if (bChartOpen) ChartCenter = bShowGps ? GetMapPosition() : Plot.Dr;
	}
	else if (Action == TEXT("Bearing"))
	{
		TakeBearing();
	}
	else if (Action == TEXT("Logbook"))
	{
		bLogOpen = !bLogOpen;
	}
	else if (Action == TEXT("Gps"))
	{
		bShowGps = !bShowGps;
		StatusMessage = bShowGps ? TEXT("GPS on: the chart shows where you are") : TEXT("GPS off: navigate by bearings (U) and dead reckoning");
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("ClearPlot"))
	{
		Plot.Start(GetMapPosition(), Boat.GetState().Time);
		StatusMessage = TEXT("Plot cleared: dead reckoning from here");
		StatusUntil = Boat.GetState().Time + 3.0;
	}
	else if (Action == TEXT("CrewAction"))
	{
		bCrewActionPressed = true;   // the scene reads it after this frame's physics (TickAfterPhysics)
	}
	else if (Action == TEXT("BackJib"))
	{
		Controls.bBackJib = !Controls.bBackJib;
		StatusMessage = Controls.bBackJib ? TEXT("Jib held aback (to windward)") : TEXT("Jib released");
		StatusUntil = Boat.GetState().Time + 2.5;
	}
}

void ASailboatPawn::DrawGuestLines()
{
	if (!IsAtGuestPier())
	{
		if (GuestLines) GuestLines->SetVisibility(false);
		return;
	}
	if (!GuestLines)
	{
		GuestLines = NewObject<UProceduralMeshComponent>(this);
		GuestLines->SetupAttachment(BoatRoot);
		GuestLines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GuestLines->SetCastShadow(false);
		GuestLines->RegisterComponent();
		GuestLines->SetMaterial(0, KitMaterial(EKitLook::Trim));
	}
	GuestLines->SetVisibility(true);
	FKitSection Rope;
	const FTransform Root = BoatRoot->GetComponentTransform();
	const FVector Up = Root.InverseTransformVectorNoScale(FVector::UpVector);
	for (const auto& L : Boat.GetMooringLines())
	{
		const FVector A(L.BodyPoint.X,L.BodyPoint.Y,L.BodyPoint.Z);
		const FVector B = Root.InverseTransformPosition(SailingFrame::ToWorld(GetWorld(), L.Anchor.X,L.Anchor.Y,L.Anchor.Z)) * .01;
		const FVector Side = FVector::CrossProduct(B-A, Up).GetSafeNormal();
		const double Sag = FMath::Clamp((L.Length - (B-A).Size()) * .85, 0., .28);
		FVector P = A;
		for (int I = 1; I <= 6; ++I)
		{
			const double U = I / 6.;
			const FVector Q = A + (B-A)*U - Up*(4.*Sag*U*(1.-U));
			for (const FVector Offset : {Up*.016, Side*.016})
			{
				Rope.Quad(P-Offset,P+Offset,Q+Offset,Q-Offset,{0,0},{0,1},{1,1},{1,0});
				Rope.Quad(P+Offset,P-Offset,Q-Offset,Q+Offset,{0,0},{0,1},{1,1},{1,0});
			}
			P = Q;
		}
	}
	if (!GuestLines->GetNumSections()) GuestLines->CreateMeshSection(0,Rope.V,Rope.T,Rope.N,Rope.UV,Rope.Col,Rope.Tan,false);
	else GuestLines->UpdateMeshSection(0,Rope.V,Rope.N,Rope.UV,Rope.Col,Rope.Tan);
}

void ASailboatPawn::MarinaStay()
{
	if (!IsAtGuestPier()) return;
	auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	if (!StayPending())
	{
		StayUntil = Boat.GetState().Time + 6.;
		StatusMessage = TEXT("Press again to stay until 07:00 local time");
		StatusUntil = StayUntil;
		return;
	}
	StayUntil = -1.;
	if (GM->StayOvernight(StatusMessage)) AddLogEvent(StatusMessage);
	StatusUntil = Boat.GetState().Time + 6.;
}

bool ASailboatPawn::ToggleDockLines()
{
	std::vector<FMooringLine>& Lines = Boat.GetMooringLines();
	const double Now = Boat.GetState().Time;
	if (!Lines.empty())
	{
		Lines.clear();
		if (bGuestPier)
		{
			bGuestPier = bSailsStowed = false;
			StayUntil = -1.;
			StatusMessage = TEXT("Guest lines cast off. Sails up.");
			SAIL_LOG(Display, TEXT("Guest lines released"));
			StatusUntil = Now + 3.;
			AddLogEvent(StatusMessage);
			return true;
		}
		if (bBowAnchor)
		{
			bBowAnchor = bSailsStowed = false;
			StatusMessage = TEXT("Anchor up");
			StatusUntil = Now + 3.0;
			AddLogEvent(StatusMessage);
			return true;
		}
		// Graphics G6: from her slip the sails stay furled as the lines come in and go up once she is clear of it or
		// her bow is near the wind (DockHoist.h: hoisted here, a following wind pinned her on the pier ahead).
		const bool bFromSlip = bSailsStowed && StowedDress;
		if (bFromSlip)
		{
			const FVector2D At = GetMapPosition();
			HoistAfterCastOff.CastOff(At.X, At.Y);
		}
		StatusMessage = bFromSlip ? TEXT("Lines cast off. Motor clear, the crew hoists once you're clear") : TEXT("Lines cast off");
		bSailsStowed = false;
		StatusUntil = Now + 3.0;
		return true;
	}
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().IsLoaded())
	{
		return false;
	}
	const auto State = GM->GetLake().GuestBerth(Boat, &Lines);
	if (State != FLakeData::EBerth::Away)
	{
		StatusUntil = Now + 3.;
		if (State != FLakeData::EBerth::Ready)
		{
			StatusMessage = FLakeData::BerthHint(State);
			return false;
		}
		bGuestPier = bSailsStowed = true;
		HoistAfterCastOff.Cancel();
		Controls.Throttle = Controls.ThrottleSplit = 0.;
		const auto* Face = GM->GetLake().NearestGuestFace(GetMapPosition(), 45.);
		StatusMessage = FString::Printf(TEXT("%s • Bow and stern secured. Sails down."), Face ? *Face->Name : TEXT("Guest pier"));
		AddLogEvent(StatusMessage);
		return true;
	}
	if (GM->GetLake().InArrivalArea(GetMapPosition()))
	{
		bBowAnchor = GM->GetLake().TrySetBowAnchor(Boat);
		StatusUntil = Now + 3.0;
		if (!bBowAnchor)
		{
			StatusMessage = Boat.GetState().Velocity.LengthXY() > 1.5 * kKnot
				? TEXT("Slow below 1.5 kn to anchor") : TEXT("Cannot anchor here. Check depth and keel clearance.");
			return false;
		}
		bSailsStowed = true;
		HoistAfterCastOff.Cancel();
		StatusMessage = TEXT("Bow anchor down");
		AddLogEvent(StatusMessage);
		return true;
	}
	if (Boat.GetTelemetry().BoatSpeed > 1.5 * kKnot)
	{
		StatusMessage = TEXT("Too fast to get a line ashore: slow below 1.5 kn");
		StatusUntil = Now + 3.0;
		return false;
	}
	Lines = FindDockLines(Boat, GM->GetLake().Obstacles);
	if (Lines.empty())
	{
		StatusMessage = TEXT("No dock within reach of two cleats: come alongside first");
		StatusUntil = Now + 3.0;
		return false;
	}
	StatusMessage = FString::Printf(TEXT("Tied up with %d lines"), int32(Lines.size()));
	if (!PlatformParts.IsEmpty()) StatusMessage += TEXT("   •   Platform lowering   •   Use cockpit view to walk aft");
	StatusUntil = Now + 3.0;
	return true;
}

TArray<TPair<FString, FString>> ASailboatPawn::GetMenuRows() const
{
	const USailingSettings* S = USailingSettings::Get();
	auto OnOff = [](bool b) { return FString(b ? TEXT("On") : TEXT("Off")); };
	TArray<TPair<FString, FString>> Rows;
	Rows.Add({ TEXT("Sailing area (restarts)"), FString(ASailingGameMode::WorldDisplayName(S->World)) });
	Rows.Add({ TEXT("Boat"), FString(BoatDisplayName(EBoatType(FMath::Clamp(S->BoatType, 0, int32(EBoatType::Count) - 1)))) });
	Rows.Add({ TEXT("Drill (Left/Right starts it)"), FString(DrillName(MenuDrill)) });
	FString RaceState = TEXT("None (Right starts one)");
	if (const ATrafficManager* TM = ATrafficManager::Find(GetWorld()))
	{
		if (const FRaceRunner* R = TM->GetRace()) RaceState = R->IsOver() ? FString(TEXT("Finished (Left ends it)")) : FString(TEXT("Racing (Left ends it)"));
	}
	Rows.Add({ TEXT("Race against the fleet"), RaceState });
	Rows.Add({ TEXT("Ghost of your last run"), LastRun.IsEmpty() ? FString(TEXT("(sail a run first)")) : (bGhostOn ? FString::Printf(TEXT("On: %s"), *LastRun.Label) : FString(TEXT("Off"))) });
	const int32 Traffic = FMath::Clamp(USailingSettings::Get()->TrafficLevel, 0, 2);
	Rows.Add({ TEXT("Traffic"), Traffic == 0 ? TEXT("None") : (Traffic == 1 ? TEXT("Light") : TEXT("Busy")) });
	FString Launch = TEXT("Open water");
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		const TArray<FLaunchSpot>& Spots = GM->GetLake().LaunchSpots;
		if (Spots.Num() > 0) Launch = Spots[FMath::Clamp(S->LaunchSpot, 0, Spots.Num() - 1)].Name;
	}
	Rows.Add({ TEXT("Launch spot"), Launch });
	FString Level = TEXT("Full pool");
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		const FLakeData& L = GM->GetLake();
		if (L.IsTidal())
		{
			Rows.Add({ TEXT("Water level"), FString::Printf(TEXT("Tidal: %+.1f ft above chart datum now"), GM->GetTideHeight() / 0.3048) });
			Level.Reset();
		}
		else Level = S->bGaugeLakeLevel ? FString::Printf(TEXT("Gauge %s: %.1f ft (%.1f ft low)"), *L.LevelDate, L.LevelFeet, L.PoolFeet - L.LevelFeet)
			: FString::Printf(TEXT("Full pool: %.1f ft"), L.PoolFeet);
		if (S->bGaugeLakeLevel != (L.Terrain.GetLevelBelowPool() > 0.0)) Level += TEXT(" (next start)");
	}
	if (!Level.IsEmpty()) Rows.Add({ TEXT("Lake level"), Level });
	Rows.Add({ TEXT("Weather"), FString(WeatherPresetName(EWeatherPreset(S->WeatherPreset))) });
	Rows.Add({ TEXT("Start time"), FString::Printf(TEXT("%02d:%02d"), int32(S->StartHour), int32(FMath::Fmod(S->StartHour, 1.f) * 60.f)) });
	Rows.Add({ TEXT("Weather seed"), FString::FromInt(S->WeatherSeed) });
	Rows.Add({ TEXT("Difficulty"), S->Difficulty == ESailingDifficulty::Easy ? TEXT("Easy") : TEXT("Realistic") });
	Rows.Add({ TEXT("Controls"), S->Difficulty == ESailingDifficulty::Easy ? TEXT("Simple (always on Easy)") : (S->ControlLayout == ESailingControlLayout::Simple ? TEXT("Simple") : TEXT("Full")) });
	Rows.Add({ TEXT("Trim assist"), OnOff(S->bTrimAssist) });
	Rows.Add({ TEXT("Learning mode"), OnOff(S->bLearningMode) });
	Rows.Add({ TEXT("Graphics quality"), S->Quality == ESailingQuality::Low ? TEXT("Low") : (S->Quality == ESailingQuality::Medium ? TEXT("Medium")
		: (S->Quality == ESailingQuality::High ? TEXT("High") : TEXT("Ultra (desktop GPU)"))) });
	Rows.Add({ TEXT("Volume"), FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S->Volume * 100.f)) });
	Rows.Add({ TEXT("Keys"), TEXT("Right: change your keys") });
	return Rows;
}

void ASailboatPawn::ChangeMenuValue(int32 Direction)
{
	USailingSettings* S = USailingSettings::Get();
	ASailingGameMode* GameMode = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	switch (MenuIndex)
	{
	case RowWorld:
		S->World = (S->World + 3 + Direction) % 3;
		S->LaunchSpot = 0;
		S->Save();
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
		break;
	case RowRace:
		if (ATrafficManager* TM = ATrafficManager::Find(GetWorld()))
		{
			if (Direction > 0 && !TM->IsRacing()) TM->StartRace(5, 300.0);
			else if (Direction < 0) TM->EndRace();
		}
		break;
	case RowKeys:
		if (Direction > 0)
		{
			BuildKeyRows();
			bKeysOpen = true;
			bMenuOpen = false;
			KeysIndex = 0;
			KeysMessage = TEXT("Up / Down choose, Enter then press the new key, Backspace restores the default, Esc closes");
		}
		break;
	case RowGhost:
		bGhostOn = !bGhostOn && !LastRun.IsEmpty();
		if (!bGhostOn && GhostBoat) GhostBoat->SetActorHiddenInGame(true);
		break;
	case RowTraffic:
		S->TrafficLevel = (S->TrafficLevel + 3 + Direction) % 3;
		S->Save();
		break;
	case RowBoat:
		do S->BoatType = (S->BoatType + int32(EBoatType::Count) + Direction) % int32(EBoatType::Count);
		while (SailCatalog::IsWithdrawnBoat(S->BoatType)); // pulled until rebuilt (docs/lagoon42-remodel-note.md)
		SetBoat(S->BoatType);
		break;
	case RowDrill:
		// #435: past the drills this boat can't sail (no heave to or figure-eight without a jib).
		do MenuDrill = ESailingDrill((int32(MenuDrill) + int32(ESailingDrill::Count) + Direction) % int32(ESailingDrill::Count));
		while (MenuDrill != ESailingDrill::None && !FDrillRunner::CanSail(MenuDrill, Boat.GetConfig()));
		StartDrill(MenuDrill);
		break;
	case RowLaunch:
		if (GameMode && GameMode->GetLake().LaunchSpots.Num() > 0)
		{
			const int32 N = GameMode->GetLake().LaunchSpots.Num();
			S->LaunchSpot = (S->LaunchSpot + N + Direction) % N;
			ResetBoat();
		}
		break;
	case RowLakeLevel:
		S->bGaugeLakeLevel = !S->bGaugeLakeLevel;
		break;
	case RowWeather:
		S->WeatherPreset = ESailingWeather((int32(S->WeatherPreset) + int32(EWeatherPreset::Count) + Direction) % int32(EWeatherPreset::Count));
		if (GameMode) GameMode->ApplyWeatherSettings();
		break;
	case RowHour:
		S->StartHour = FMath::Fmod(S->StartHour + Direction + 24.f, 24.f); // round the clock: night sailing too
		if (GameMode) GameMode->ApplyWeatherSettings();
		break;
	case RowSeed:
		S->WeatherSeed = FMath::Max(1, S->WeatherSeed + Direction);
		if (GameMode) GameMode->ApplyWeatherSettings();
		break;
	case RowDifficulty:
		S->Difficulty = S->Difficulty == ESailingDifficulty::Easy ? ESailingDifficulty::Realistic : ESailingDifficulty::Easy;
		ApplyDifficulty();
		if (GameMode) GameMode->ApplyDifficultyToWind();
		break;
	case RowControls:
		S->ControlLayout = S->ControlLayout == ESailingControlLayout::Simple ? ESailingControlLayout::Full : ESailingControlLayout::Simple;
		break;
	case RowTrimAssist:
		S->bTrimAssist = !S->bTrimAssist;
		break;
	case RowLearning:
		S->bLearningMode = !S->bLearningMode;
		break;
	case RowQuality:
		S->Quality = ESailingQuality((int32(S->Quality) + 4 + Direction) % 4);
		if (GameMode) GameMode->ApplyQualitySettings();
		break;
	case RowVolume:
		S->Volume = FMath::Clamp(S->Volume + 0.1f * Direction, 0.f, 1.f);
		break;
	default:
		break;
	}
	S->Save();
}

void ASailboatPawn::CreateInput()
{
	if (MappingContext)
	{
		return;
	}

	// Actions and the mapping contexts are built from USailingInputSettings (Input.ini), so keys can be rebound
	// without editing assets.
	const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	MakeActions(this, Bindings, Actions);
	// Every command the Controls screen can bring back (the defaults, the Classic keys) has its action from the start, so a
	// rebind or a preset maps it without a restart (keymap Dec 8: the difficulty's K is only in Classic).
	MakeActions(this, GetDefault<USailingInputSettings>()->GetDefaults(), Actions);
	MakeActions(this, GetDefault<USailingInputSettings>()->GetClassic(), Actions);
	MappingContext = BuildContext(this, TEXT("IMC_Sailboat"), Bindings, Actions, false);
	PhotoContext = BuildContext(this, TEXT("IMC_Photo"), Bindings, Actions, true);
	WalkContext = BuildWalkContext(this, TEXT("IMC_Walk"), Bindings, Actions);
	ShipContext = BuildLayerContext(this, TEXT("IMC_Ship"), Bindings, Actions, &SailingBindings::InShipContext);
	OrdersContext = BuildLayerContext(this, TEXT("IMC_Orders"), Bindings, Actions, &SailingBindings::InOrdersContext);
}

void ASailboatPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	CreateInput();
	ApplyMappingContexts();
}

void ASailboatPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	CreateInput();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		SAIL_LOG(Warning, TEXT("SailboatPawn expects an EnhancedInputComponent; check DefaultInput.ini."));
		return;
	}
	for (const TPair<FName, TObjectPtr<UInputAction>>& Pair : Actions)
	{
		const FName Name = Pair.Key;
		UInputAction* Action = Pair.Value;
		if (Name == NAME_Look)
		{
			Input->BindAction(Action, ETriggerEvent::Triggered, this, &ASailboatPawn::OnLook);
		}
		else if (Name == NAME_Zoom)
		{
			Input->BindAction(Action, ETriggerEvent::Triggered, this, &ASailboatPawn::OnZoom);
		}
		else if (IsButtonAction(Name))
		{
			// Each mapping's trigger decides when (BuildContext: the press, a hold or a tap).
			Input->BindAction(Action, ETriggerEvent::Triggered, this, &ASailboatPawn::OnButton, Name);
		}
		else
		{
			Input->BindAction(Action, ETriggerEvent::Triggered, this, &ASailboatPawn::OnAxis, Name);
			Input->BindAction(Action, ETriggerEvent::Completed, this, &ASailboatPawn::OnAxisReleased, Name);
			// The grinder is held (an axis) and tapped (each press is half a turn of the handle).
			if (Name == TEXT("Grind")) Input->BindAction(Action, ETriggerEvent::Started, this, &ASailboatPawn::OnButton, Name);
		}
	}
}

void ASailboatPawn::SetupCapture()
{
	if (CapturePreset == ECapturePreset::None || bTrafficBoat) return;
	const FCapturePresetInfo& Info = CapturePresetInfo(CapturePreset);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingCaptureBearing="), CaptureBearing);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingEV="), CaptureEV);
	if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingShot="), CaptureName)) CaptureName = TEXT("capture");

	// Film mode's layer passes (-SailingViewMode=wireframe|lightingonly|unlit): the editor's view modes on this viewport.
	if (GEngine) ApplyFilmViewMode(GEngine->GameViewport, GetWorld());

	// Film mode (FilmMode.h): the tripod's stand and lens, or the shot file's move (a shot that doesn't load falls back to
	// the chase camera, with the reason in the log, rather than filming nothing).
	float HFov = Info.HFovDeg;
	if (CapturePreset == ECapturePreset::Tripod)
	{
		FString TripodArg;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingTripod="), TripodArg, false);
		FilmTripod = FFilmTripod::Parse(TripodArg);
		HFov = float(FilmTripod.HFovDeg);
	}
	if (CapturePreset == ECapturePreset::Path)
	{
		FString ShotPath, Error;
		if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingShotFile="), ShotPath, false)) Error = TEXT("no -SailingShotFile=<path>");
		else
		{
			ShotPath = ShotPath.TrimQuotes();
			if (FPaths::IsRelative(ShotPath)) ShotPath = FPaths::ProjectSavedDir() / ShotPath;   // (relative to Saved, beside Bench)
			FilmShot.Load(ShotPath, Error);
		}
		if (!Error.IsEmpty() || FilmShot.Keys.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("Film shot: %s; filming from the chase camera instead"), *Error);
			CapturePreset = ECapturePreset::Chase;
			HFov = CapturePresetInfo(CapturePreset).HFovDeg;
		}
		else
		{
			HFov = float(FilmShot.Keys[0].HFovDeg);
			UE_LOG(LogTemp, Display, TEXT("Film shot: %s, %d keys over %.2f s"), *ShotPath, FilmShot.Keys.Num(), FilmShot.Duration());
		}
	}

	Camera->SetActive(false);
	CaptureCamera->SetActive(true);
	CaptureCamera->SetFieldOfView(HFov);
	CaptureCamera->bConstrainAspectRatio = false;
	if (CapturePreset == ECapturePreset::Path && FilmShot.Frame == EFilmFrame::Mount)
	{
		// A locked mount: rigid on the hull, heeling and pitching with her (placed every frame along the move).
		CaptureCamera->SetUsingAbsoluteLocation(false);
		CaptureCamera->SetUsingAbsoluteRotation(false);
	}
	else if (Info.bOnboard)
	{
		FVector Location;
		FRotator Rotation;
		OnboardCameraMount(CapturePreset, Boat.GetConfig(), 0.f, Location, Rotation);
		CaptureCamera->SetUsingAbsoluteLocation(false);
		CaptureCamera->SetUsingAbsoluteRotation(false);
		CaptureCamera->SetRelativeLocationAndRotation(Location, Rotation);
	}
	else
	{
		// A chase boat, drone or tripod does not heel with the boat: place and aim it in the world every frame.
		CaptureCamera->SetUsingAbsoluteLocation(true);
		CaptureCamera->SetUsingAbsoluteRotation(true);
	}

	// A still that can be compared: exposure locked, no motion blur, no depth of field. Film mode keeps motion blur
	// (-SailingMotionBlur=<amount>, or a 180 degree shutter with -SailingFilm) and boosts the offline quality.
	FPostProcessSettings& PP = CaptureCamera->PostProcessSettings;
	CaptureCamera->PostProcessBlendWeight = 1.f;
	CaptureBlur = CaptureMotionBlurAmount(SailingArgs::Dev());
	bCaptureBlurExplicit = CaptureMotionBlurExplicit(SailingArgs::Dev());
	CaptureBlurApplied = CaptureBlur;   // UpdateCapture takes it down in rain each frame (RainBlur.h)
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = CaptureBlur;
	if (CaptureBlur > 0.f)
	{
		PP.bOverride_MotionBlurMax = true;
		PP.MotionBlurMax = 5.f;   // percent of the screen width: a fast pan past the boat smears as a film camera's would
		if (IConsoleVariable* BlurQuality = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")); BlurQuality && BlurQuality->GetInt() < 4) BlurQuality->Set(4, ECVF_SetByCode);
	}
	if (IsFilmMode())
	{
		// Film mode's offline boost on this camera (the console variables are FilmQualityCVars, applied with the tier):
		// Lumen's reflections and final gather at their highest, reflections lit at the hit (the tripod run's dithered
		// stripes in the water's reflection: Inputs/reel-test/README.md).
		PP.bOverride_LumenReflectionQuality = PP.bOverride_LumenFinalGatherQuality = PP.bOverride_LumenRayLightingMode = true;
		PP.LumenReflectionQuality = 2.f;
		PP.LumenFinalGatherQuality = 2.f;
		PP.LumenRayLightingMode = ELumenRayLightingModeOverride::HitLighting;
	}
	if (!FMath::IsNaN(CaptureEV))
	{
		PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = CaptureEV;
		PP.AutoExposureBias = 0.f;
		bExposureFrozen = true;
	}
	if (IConsoleVariable* Dof = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DepthOfFieldQuality"))) Dof->Set(0, ECVF_SetByCode);
	if (Info.bBarrel && LensDistortionAsset)
	{
		LensDistortionMaterial = LensDistortionAsset;
		PP.AddBlendable(LensDistortionMaterial, 1.f);
	}

	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Bench");
	CaptureTelemetry.Open(Dir / (CaptureName + TEXT(".telemetry.csv")));
	UE_LOG(LogTemp, Display, TEXT("Reference capture: %s, %.0f deg, %s, motion blur %.2f%s"), CapturePresetInfo(CapturePreset).Name, HFov,
		FMath::IsNaN(CaptureEV) ? TEXT("auto exposure frozen at 2.5 s") : *FString::Printf(TEXT("EV100 %.1f"), CaptureEV), CaptureBlur,
		IsFilmMode() ? TEXT(", film quality") : TEXT(""));
}

void ASailboatPawn::UpdateCapture(float DeltaSeconds)
{
	CaptureElapsed += DeltaSeconds;
	if (CaptureCamera && CaptureBlur > 0.f)
	{
		// No motion blur while rain falls on this camera either (RainBlur.h, docs/rain-blur/): film mode's 180 degree shutter
		// smeared the rain streaks over the water into bars in the film masters. The capture camera's settings win over the
		// environment's, so the rain term is applied here too; an explicit -SailingMotionBlur=<a> still wins.
		static SailingArgs::FCachedFlag ClassicRainBlur(TEXT("SailingClassicRainBlur"));
		float Term = 1.f;
		if (TActorIterator<ASailingEnvironment> It(GetWorld()); It) Term = It->GetRainBlurTerm();
		CaptureBlurApplied = SailingRainBlur::CaptureAmount(CaptureBlur, bCaptureBlurExplicit, Term, ClassicRainBlur.Get());
		CaptureCamera->PostProcessSettings.MotionBlurAmount = CaptureBlurApplied;
	}
	const FCapturePresetInfo& Info = CapturePresetInfo(CapturePreset);
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();

	if (CapturePreset == ECapturePreset::HelmEye)
	{
		// The helmsman sits to windward and crosses over a couple of seconds after each tack.
		const float WantSide = T.TrueWindAngle >= 0.0 ? 1.f : -1.f;
		HelmSide = FMath::FInterpTo(HelmSide, WantSide, DeltaSeconds, 1.5f);
		FVector Location;
		FRotator Rotation;
		OnboardCameraMount(CapturePreset, Boat.GetConfig(), FMath::Sign(HelmSide), Location, Rotation);
		Location.Y *= FMath::Abs(HelmSide);
		// Better, the helm's own head where the crew model put it, as the cockpit view does (eyes 10 cm ahead of the head
		// bone, 8 cm above): the mount's guess from the crew's centre stood over the hero J/22's companionway, the view
		// forward half filled by the dark cabin below.
		USkeletalMeshComponent* HelmFigure = Crew.Num() > 0 ? Crew.Last().Get() : nullptr;
		if (HelmFigure && HelmFigure->GetBoneIndex(TEXT("head")) != INDEX_NONE)
		{
			// (Hidden below, as the camera is in its head: still posed, so the head bone moves with the helm.)
			HelmFigure->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Location = BoatRoot->GetComponentTransform().InverseTransformPositionNoScale(HelmFigure->GetBoneLocation(TEXT("head"))) + FVector(10.f, 0.f, 8.f);
		}
		// A ship's wheel: beside it, to weather, as the cockpit view (UpdateCockpitCamera).
		static SailingArgs::FCachedFlag CaptureWheelBehindArg(TEXT("SailingWheelEyeBehind"));
		if (Boat.GetConfig().HasSquareRig() && !CaptureWheelBehindArg.Get()) Location.Y = HelmSide * 115.f;
		CaptureCamera->SetRelativeLocationAndRotation(Location, Rotation);
		// We are the helmsman: hide the crew figures beside us (the camera is in one's head and the simple figures
		// would fill a phone's frame); those further forward stay in view, as in the reference clips.
		if (CapturePreset == ECapturePreset::HelmEye)
		{
			for (UPrimitiveComponent* Figure : Crew)
			{
				// With the figure's children (face, clothes, gear, hair), as the cockpit view hides the helm: the strand hair
				// round the camera alone cost 1.1 ms of GPU on High (perf-2).
				// The helm's own figure always (the eye is in its head, docs/helm-eye/): its origin is the boat's, so the
				// distance alone left its legs and tiller arm across the view.
				// (and never shows a crew Settings > Show crew hides)
				if (Figure) Figure->SetVisibility(bCrewShownApplied && Figure != Crew.Last() && FVector::Dist(Figure->GetComponentLocation(), CaptureCamera->GetComponentLocation()) > 2.2f * CmPerMeter, true);
			}
		}
	}
	if (CapturePreset == ECapturePreset::Path)
	{
		// Film mode's keyframed move (FFilmShot), on the recording's own clock: shot time 0 is the first recorded frame,
		// counted in frames under a fixed step (ASailingGameMode::GetFilmClock); without a bench, the capture's time.
		const double Clock = GM ? GM->GetFilmClock() : NAN;
		FFilmBoatPose Pose;
		const Vec3 O = DrawnOrigin;   // where she is drawn (between her steps, #26), so the framing holds her steady
		Pose.Origin = SailingFrame::ToWorld(GetWorld(), O.X, O.Y, 0.0);
		Pose.Origin.Z = WaterSurfaceZ;
		Pose.HeadingDeg = FMath::RadiansToDegrees(T.Heading) + DrawnRotationOffset().Yaw;
		Pose.MastheadM = Boat.GetConfig().MastheadZ;
		Pose.WorldAnchor = SailingFrame::FromMapCm(GetWorld(), StartLocation);   // (kept in the map frame: a re-centre moves the render frame)
		Pose.WorldAnchor.Z = WaterSurfaceZ;
		const FFilmCameraPose Cam = FilmShot.Evaluate(FMath::IsNaN(Clock) ? CaptureElapsed : Clock, Pose);
		if (Cam.bRelativeToHull) CaptureCamera->SetRelativeLocationAndRotation(Cam.Location, Cam.Rotation);
		else CaptureCamera->SetWorldLocationAndRotation(Cam.Location, Cam.Rotation);
		if (!FMath::IsNearlyEqual(CaptureCamera->FieldOfView, float(Cam.HFovDeg))) CaptureCamera->SetFieldOfView(float(Cam.HFovDeg));
	}
	else if (!Info.bOnboard)
	{
		if (FMath::IsNaN(CaptureBearing) && CaptureElapsed > 0.2)
		{
			// Stand to leeward by default, where the sails show their faces (+ = starboard).
			CaptureBearing = FMath::IsNaN(Info.DefaultBearingDeg) ? (T.TrueWindAngle >= 0.0 ? -90.f : 90.f) : Info.DefaultBearingDeg;
		}
		// -SailingCaptureAbsolute: the bearing is a compass bearing from the boat (a shore tripod set up where the scene's
		// reference stood, e.g. looking into an approaching storm), fixed when the stand is set.
		if (!FMath::IsNaN(CaptureBearing) && !bCaptureBearingResolved && FParse::Param(SailingArgs::Dev(), TEXT("SailingCaptureAbsolute")))
		{
			CaptureBearing = SailingAngles::WrapDegrees(CaptureBearing - float(FMath::RadiansToDegrees(T.Heading)));
		}
		bCaptureBearingResolved = true;
		const float Bearing = FMath::IsNaN(CaptureBearing) ? -90.f : CaptureBearing;
		// Where she is drawn (between her steps, #26), so the framing holds her steady.
		const Vec3 O = DrawnOrigin;
		const FVector Origin = SailingFrame::ToWorld(GetWorld(), O.X, O.Y, 0.0);
		const float Heading = float(FMath::RadiansToDegrees(T.Heading)) + DrawnRotationOffset().Yaw;
		FVector Location;
		FRotator Rotation;
		WorldCameraPose(CapturePreset, Origin, Heading, Bearing, float(Boat.GetConfig().MastheadZ), WaterSurfaceZ, Location, Rotation);
		if (CapturePreset == ECapturePreset::Tripod)
		{
			// Film mode's tripod: set up at -SailingTripod's distance and height off her bearing, then (below) it only pans.
			WorldCameraPoseAt(Origin, Heading, Bearing, float(FilmTripod.DistanceM), float(FilmTripod.HeightM), float(FilmTripod.AimFraction),
				float(Boat.GetConfig().MastheadZ), WaterSurfaceZ, Location, Rotation);
		}
		if (CapturePreset == ECapturePreset::ShoreTele || CapturePreset == ECapturePreset::Tripod)
		{
			// A tripod: it stays where it was set up and only pans.
			// (Kept in the map frame: a re-centre moves the render frame under it.)
			if (!bShoreStandSet && !FMath::IsNaN(CaptureBearing)) { ShoreStand = SailingFrame::ToMapCm(GetWorld(), Location); bShoreStandSet = true; }
			if (bShoreStandSet)
			{
				const float AimFraction = CapturePreset == ECapturePreset::Tripod ? float(FilmTripod.AimFraction) : 0.33f;
				const FVector Aim(Origin.X, Origin.Y, WaterSurfaceZ + AimFraction * float(Boat.GetConfig().MastheadZ) * CmPerMeter);
				Location = SailingFrame::FromMapCm(GetWorld(), ShoreStand);
				Rotation = (Aim - Location).Rotation();
			}
		}
		// Measuring the sky: -SailingCamWorld=<north m>,<east m>,<up m>,<heading deg>,<pitch deg> fixes the camera in the
		// world, relative to the boat's start (the weather's origin).
		FString CamWorld;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCamWorld="), CamWorld, false))
		{
			TArray<FString> P;
			CamWorld.ParseIntoArray(P, TEXT(","));
			if (P.Num() >= 5)
			{
				Location = SailingFrame::FromMapCm(GetWorld(), StartLocation) + FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])) * CmPerMeter;
				Location.Z = WaterSurfaceZ + FCString::Atof(*P[2]) * CmPerMeter;
				Rotation = FRotator(FCString::Atof(*P[4]), FCString::Atof(*P[3]), 0.f);
			}
		}
		// -SailingCamVessel=<kind>[,<distance m>,<bearing deg from her bow>]: frame the nearest traffic vessel of that kind
		// (ETrafficKind: 1 runabout, 2 trawler, 3 tug and tow, 4 ship, 5 committee boat) from the water, for the vessel models.
		FString CamVessel;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCamVessel="), CamVessel, false))
		{
			TArray<FString> P;
			CamVessel.ParseIntoArray(P, TEXT(","));
			const int32 Want = P.Num() > 0 ? FCString::Atoi(*P[0]) : 3;
			const APowerVesselActor* Best = nullptr;
			for (TActorIterator<APowerVesselActor> It(GetWorld()); It; ++It)
			{
				if (int32(It->GetKind()) != Want) continue;
				if (!Best || FVector::Dist(It->GetActorLocation(), Origin) < FVector::Dist(Best->GetActorLocation(), Origin)) Best = *It;
			}
			if (Best)
			{
				const float Dist = P.Num() > 1 ? FCString::Atof(*P[1]) : 120.f;
				const float Brg = P.Num() > 2 ? FCString::Atof(*P[2]) : 50.f;
				const FRotator Dir(0.f, Best->GetActorRotation().Yaw + Brg, 0.f);
				Location = Best->GetActorLocation() + Dir.Vector() * Dist * CmPerMeter;
				Location.Z = WaterSurfaceZ + 2.0 * CmPerMeter;
				Rotation = (Best->GetActorLocation() + FVector(0, 0, 3.0 * CmPerMeter) - Location).Rotation();
			}
		}
		CaptureCamera->SetWorldLocationAndRotation(Location, Rotation);
	}

	// Auto exposure settles in the first seconds; then it is held so the stills compare.
	if (!bExposureFrozen && CaptureElapsed > 2.5)
	{
		FPostProcessSettings& PP = CaptureCamera->PostProcessSettings;
		PP.bOverride_AutoExposureSpeedUp = PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedUp = PP.AutoExposureSpeedDown = 0.0001f;
		bExposureFrozen = true;
	}

	const Vec3 O = Boat.OriginPosition();
	const double Wave = GM ? GM->GetWaves().Height(O.X, O.Y, Boat.GetState().Time) : 0.0;
	CaptureTelemetry.Add(FCaptureTelemetryRow::FromBoat(CaptureElapsed, Boat, Controls, Wave));

	if (CaptureElapsed - CaptureSettingsWritten >= 1.0)
	{
		WriteCaptureSettings();
		CaptureSettingsWritten = CaptureElapsed;
	}
}

void ASailboatPawn::WriteCaptureSettings() const
{
	const FCapturePresetInfo& Info = CapturePresetInfo(CapturePreset);
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const FVector L = SailingFrame::ToMapCm(GetWorld(), CaptureCamera->GetComponentLocation());   // the map frame
	const FRotator R = CaptureCamera->GetComponentRotation();
	double SunElevation = 0.0, SunAzimuth = 0.0;
	FString Area, Date;
	double Latitude = 0.0, Longitude = 0.0, Hour = 0.0, Gust = 0.0;
	if (GM)
	{
		ASailingEnvironment::SunPosition(GM->GetWeatherState().HourOfDay, GM->GetDayOfYear(), GM->GetLake().Latitude, GM->GetLake().Longitude, GM->GetUtcOffsetHours(), SunElevation, SunAzimuth);
		Area = ASailingGameMode::WorldDisplayName(USailingSettings::Get()->World);
		Latitude = GM->GetLake().Latitude;
		Longitude = GM->GetLake().Longitude;
		Hour = GM->GetWeatherState().HourOfDay;
		Gust = GM->GetWind().GetParams().GustIntensity;
		Date = FDateTime::FromUnixTimestamp(int64(GM->GetUnixTime() + GM->GetUtcOffsetHours() * 3600.0)).ToString(TEXT("%Y-%m-%d"));
	}
	float SunThroughCloud = 1.f;
	double MeterEV = 0.0;
	if (TActorIterator<ASailingEnvironment> It(GetWorld()); It)
	{
		SunThroughCloud = It->GetCloudShade();
		MeterEV = It->GetCameraEV();
	}
	const FString Json = FString::Printf(
		TEXT("{\n  \"preset\": \"%s\",\n  \"hfov_deg\": %.1f,\n  \"barrel_distortion\": %s,\n  \"exposure\": \"%s\",\n")
		TEXT("  \"camera_m\": [%.2f, %.2f, %.2f],\n  \"camera_pitch_yaw_roll_deg\": [%.1f, %.1f, %.1f],\n  \"bearing_off_bow_deg\": %.0f,\n")
		TEXT("  \"area\": \"%s\",\n  \"latitude\": %.4f,\n  \"longitude\": %.4f,\n  \"date\": \"%s\",\n  \"clock_hour\": %.2f,\n")
		TEXT("  \"sun_elevation_deg\": %.1f,\n  \"sun_azimuth_deg\": %.1f,\n  \"sun_through_cloud\": %.2f,\n  \"meter_ev100\": %.2f,\n")
		TEXT("  \"true_wind_kn\": %.1f,\n  \"true_wind_from_deg\": %.0f,\n  \"gust_intensity\": %.2f,\n")
		TEXT("  \"boat\": \"%hs\",\n  \"reef\": %d,\n  \"spinnaker\": %s,\n  \"crew_kg\": %.0f,\n  \"seconds_into_capture\": %.1f,\n")
		TEXT("  \"motion_blur\": %.2f,\n  \"motion_blur_applied\": %.2f,\n  \"film_quality\": %s\n}\n"),
		Info.Name, CaptureCamera->FieldOfView, Info.bBarrel ? TEXT("true") : TEXT("false"),
		FMath::IsNaN(CaptureEV) ? TEXT("auto, frozen at 2.5 s") : *FString::Printf(TEXT("EV100 %.1f"), CaptureEV),
		L.X / CmPerMeter, L.Y / CmPerMeter, L.Z / CmPerMeter, R.Pitch, R.Yaw, R.Roll, FMath::IsNaN(CaptureBearing) ? 0.f : CaptureBearing,
		*Area, Latitude, Longitude, *Date, Hour, SunElevation, SunAzimuth, SunThroughCloud, MeterEV, // SunPosition works in degrees
		T.TrueWindSpeed / kKnot, FMath::Fmod(FMath::RadiansToDegrees(T.Heading + T.TrueWindAngle) + 720.0, 360.0), Gust,
		Boat.GetConfig().Name, Controls.Reef, Controls.bSpinnaker ? TEXT("true") : TEXT("false"), Boat.GetConfig().CrewMass, CaptureElapsed,
		CaptureBlur, CaptureBlurApplied, IsFilmMode() ? TEXT("true") : TEXT("false"));
	FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("Bench") / (CaptureName + TEXT(".camera.json"))));
}

void ASailboatPawn::UpdateCrewGroomLOD()
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if ((CrewGrooms.IsEmpty() && CrewLodParts.IsEmpty()) || !PC || !PC->PlayerCameraManager) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	// Crew LOD (docs/crew-lod): on High the player's crew bodies, outfits, polos, vests and shoes are held at LOD1 past
	// 1.5 m (0.8-1 ms of base pass and velocities in the crew view); Ultra and close-ups keep LOD0. The face syncs to its body (bSyncAttachParentLOD).
	const bool bHighOnly = USailingSettings::Get()->Quality == ESailingQuality::High;
	for (const TWeakObjectPtr<USkeletalMeshComponent>& P : CrewLodParts)
	{
		USkeletalMeshComponent* Part = P.Get();
		if (!Part) continue;
		const bool bFar = bHighOnly && FVector::Dist(Eye, Part->Bounds.Origin) > 150.0 && Part->GetNumLODs() > 1;
		const int32 Want = bFar ? 2 : 0; // SetForcedLOD counts from 1: 2 is LOD1, 0 lets it choose
		if (Part->GetForcedLOD() != Want) Part->SetForcedLOD(Want);
	}
	for (const TPair<TWeakObjectPtr<UGroomComponent>, int32>& G : CrewGrooms)
	{
		UGroomComponent* Hair = G.Key.Get();
		if (!Hair) continue;
		// Up close the groom picks its own LOD (strands or finer cards); from 6 m it stays on its last cards.
		const double Dist = FVector::Dist(Eye, Hair->Bounds.Origin);
#if PLATFORM_MAC
		// Crew LOD: the Mac binds only cards (SM5, no strand geometry), so the grooms stay on their coarsest cards at any
		// distance (the finer LODs ran the strands' visibility pass, 0.5 ms in the crew view). Windows keeps strands close.
		const int32 Want = G.Value;
#else
		const int32 Want = Dist > 600.0 ? G.Value : -1;
#endif
		if (Hair->GetForcedLOD() != Want) Hair->SetForcedLOD(Want);
		// Perf 1 fix 8: brows, beards and moustaches go past 8 m, the hair past 40 m (a few pixels; each groom drawn
		// costs its card interpolation on the render thread every frame).
		const bool bScalp = Hair->GroomAsset && Hair->GroomAsset->GetName().StartsWith(TEXT("Hair"));
		const bool bHide = Dist > (bScalp ? 4000.0 : 800.0);
		if (Hair->bHiddenInGame != bHide) { Hair->SetHiddenInGame(bHide); Hair->SetComponentTickEnabled(!bHide); }
	}
}

bool ASailboatPawn::LoadMetaCrew()
{
	if (MetaCrewRigs.Num() == NumMetaHumanRoles) return true;
	TArray<TObjectPtr<USkeletalMesh>> Meshes;
	TArray<FCrewRig> Rigs;
	for (int32 R = 0; R < NumMetaHumanRoles; ++R)
	{
		USkeletalMesh *Body = nullptr, *Face = nullptr, *Outfit = nullptr;
		if (!LoadMetaHumanCrew(R, Body, Face, Outfit)) return false;
		Meshes.Append({ Body, Face, Outfit });
		BuildCrewRig(Body, Rigs.AddDefaulted_GetRef());
	}
	CrewPFDMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Crew/Gear/SM_CrewPFD.SM_CrewPFD"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	CrewCapMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Crew/Gear/SM_CrewCap.SM_CrewCap"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	MetaCrewMeshes = Meshes;
	MetaCrewRigs = MoveTemp(Rigs);
	return true;
}

USkeletalMeshComponent* ASailboatPawn::NewCrewBody(USkeletalMesh* Mesh, int32 Rig)
{
	// Crew C1: posed by its own animation node on the animation worker threads (CrewAnimInstance.h).
	if (!CrewConfig) CrewConfig = MakeShared<const FBoatConfig>(Boat.GetConfig());
	USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(this);
	Body->SetupAttachment(BoatRoot);
	Body->SetSkeletalMesh(Mesh);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(UCrewAnimInstance::StaticClass());
	if (bTrafficBoat)
	{
		// AI boats' crew react too, at 15 Hz, and only while someone can see them.
		Body->SetComponentTickInterval(1.f / 15.f);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}
	Body->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick); // the pawn hands it the frame's input first
	Body->RegisterComponent();
	if (UCrewAnimInstance* Anim = Cast<UCrewAnimInstance>(Body->GetAnimInstance()))
	{
		Anim->Setup(MetaCrewRigs.IsValidIndex(Rig) ? MakeShared<const FCrewRig>(MetaCrewRigs[Rig]) : TSharedPtr<const FCrewRig>(), CrewConfig, Boat.HullDepth());
	}
	return Body;
}

namespace
{
	// The club's crew gear by default: the texture loop's L2 (docs/texture-loop: 6 years, Care 0.5).
	constexpr float kClubGearAge = 6.f;
	constexpr float kClubGearCare = 0.5f;
}

USkeletalMeshComponent* ASailboatPawn::AddMetaHumanFigure(int32 CrewRole, int32 Index)
{
	USkeletalMesh* BodyMesh = MetaCrewMeshes[3 * CrewRole];
	const FCrewRig& Rig = MetaCrewRigs[CrewRole];
	USkeletalMeshComponent* Body = NewCrewBody(BodyMesh, CrewRole);
	BoatParts.Add(Body);
	// Texture loop, crew fabric (docs/texloop-crewfabric): the crew gear's wear (M_CrewFabric's Age and Care: sun fade,
	// grime, pilling, sweat marks, mildew). By default the player's crew wear the club's gear at the loop's L2, several
	// seasons in use (Bean, Nov 9 2026: like the sailing school's vests); -SailingCrewAge=<years>[,<care 0..1>] sets it
	// (a negative age: new, as before), and -SailingBoatAge does the same, so a boat's stills show her crew at her age.
	float GearAge = bTrafficBoat ? -1.f : kClubGearAge, GearCare = kClubGearCare;
	{
		FString GearArg;
		if (!bTrafficBoat && (FParse::Value(SailingArgs::Dev(), TEXT("SailingCrewAge="), GearArg, false) || FParse::Value(SailingArgs::Dev(), TEXT("SailingBoatAge="), GearArg, false)))
		{
			FString AgeStr, CareStr;
			if (!GearArg.Split(TEXT(","), &AgeStr, &CareStr)) { AgeStr = GearArg; CareStr = TEXT("0.5"); }
			GearAge = FCString::Atof(*AgeStr);
			GearCare = FMath::Clamp(FCString::Atof(*CareStr), 0.f, 1.f);
		}
	}
	// Only on the crew cloth (M_CrewFabric): the boat library's materials read Age as the hull's.
	const auto WearGear = [GearAge, GearCare](UMaterialInstanceDynamic* Mid)
	{
		const UMaterial* Base = Mid ? Mid->GetMaterial() : nullptr;
		if (GearAge < 0.f || !Base || Base->GetName() != TEXT("M_CrewFabric")) return;
		Mid->SetScalarParameterValue(TEXT("Age"), GearAge);
		Mid->SetScalarParameterValue(TEXT("Care"), GearCare);
	};
	// The face and the clothes follow the body's bones (the face's own joints rest: no expressions).
	USkeletalMeshComponent* FacePart = nullptr;
	for (int32 K = 1; K <= 2; ++K)
	{
		if (!MetaCrewMeshes[3 * CrewRole + K]) continue;
		USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(this);
		if (K == 1) FacePart = Part;
		Part->SetupAttachment(Body);
		Part->SetSkeletalMesh(MetaCrewMeshes[3 * CrewRole + K]);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->RegisterComponent();
		Part->SetLeaderPoseComponent(Body);
		Part->SetDisablePostProcessBlueprint(true); // the face's RigLogic post-process would run for a resting face
		if (K == 2)
		{
			// The default garment comes white; sailing tops and shorts of each sailor's own colours.
			static const FLinearColor Shirts[] = { FLinearColor(0.02f, 0.04f, 0.12f), FLinearColor(0.35f, 0.36f, 0.38f), FLinearColor(0.18f, 0.02f, 0.02f), FLinearColor(0.03f, 0.12f, 0.16f) };
			static const FLinearColor Shorts[] = { FLinearColor(0.25f, 0.2f, 0.12f), FLinearColor(0.02f, 0.03f, 0.08f), FLinearColor(0.1f, 0.1f, 0.1f) };
			for (int32 M = 0; M < Part->GetNumMaterials(); ++M)
			{
				const UMaterialInterface* Base = Part->GetMaterial(M);
				const bool bShirt = Base && Base->GetName().Contains(TEXT("Shirt"));
				const FLinearColor Col = bShirt ? Shirts[CrewRole % UE_ARRAY_COUNT(Shirts)] : Shorts[CrewRole % UE_ARRAY_COUNT(Shorts)];
				// Graphics G3: the shorts in scanned cotton twill (M_CrewFabric), where it has been built.
				// Loaded each time (not cached in a static: a level reload collects it and the pointer would dangle).
				UMaterialInterface* ShortsCloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Crew/Fabric/MI_Crew_Shorts.MI_Crew_Shorts"), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!bShirt && ShortsCloth)
				{
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShortsCloth, this);
					Mid->SetVectorParameterValue(TEXT("Color"), Col);
					WearGear(Mid);
					Part->SetMaterial(M, Mid);
					continue;
				}
				if (UMaterialInstanceDynamic* Mid = Part->CreateDynamicMaterialInstance(M))
				{
					for (const TCHAR* Param : { TEXT("diffuse_color_1"), TEXT("diffuse_color_2"), TEXT("B_diffuse_color_1"), TEXT("C_color") }) Mid->SetVectorParameterValue(Param, Col);
				}
			}
		}
		BoatParts.Add(Part);
		// Graphics G3: the scripted polo (scripts/make-crew-clothes.sh) over the shorts, in place of the default T-shirt:
		// the outfit's shirt sections are hidden on every LOD and the polo follows the body like the rest.
		if (K == 2 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoPolo")))
		{
			const FString R = MetaHumanRoleName(CrewRole);
			USkeletalMesh* PoloMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Crew/MetaHumans/%s/Clothing/SKM_%s_Polo.SKM_%s_Polo"), *R, *R, *R), nullptr, LOAD_NoWarn | LOAD_Quiet);
			const FSkeletalMeshRenderData* Render = Part->GetSkeletalMeshAsset() ? Part->GetSkeletalMeshAsset()->GetResourceForRendering() : nullptr;
			if (PoloMesh && Render)
			{
				for (int32 L = 0; L < Render->LODRenderData.Num(); ++L)
				{
					const TArray<FSkelMeshRenderSection>& Sections = Render->LODRenderData[L].RenderSections;
					for (int32 S = 0; S < Sections.Num(); ++S)
					{
						// Graphics G8: by the asset's own slot material (the component's is a dynamic instance by now, named
						// MaterialInstanceDynamic_N, so a shirt recoloured above was never hidden).
						const TArray<FSkeletalMaterial>& Slots = Part->GetSkeletalMeshAsset()->GetMaterials();
						const int32 M = Sections[S].MaterialIndex;
						const UMaterialInterface* Mat = Slots.IsValidIndex(M) ? Slots[M].MaterialInterface.Get() : nullptr;
						if (Mat && Mat->GetName().Contains(TEXT("Shirt"))) Part->ShowMaterialSection(M, S, false, L);
					}
				}
				USkeletalMeshComponent* Polo = NewObject<USkeletalMeshComponent>(this);
				Polo->SetupAttachment(Body);
				Polo->SetSkeletalMesh(PoloMesh);
				Polo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Polo->RegisterComponent();
				Polo->SetLeaderPoseComponent(Body);
				// pc/crew-colours: a light polo (CrewOutfit.h, Bean's "lighter mix"; dark navy and maroon read near-black backlit).
				const FLinearColor Col = SampleCrewOutfit(CrewSeed, Index).Polo;
				for (int32 M = 0; M < Polo->GetNumMaterials(); ++M)
				{
					if (M == Polo->GetMaterialIndex(TEXT("Button"))) continue;
					if (UMaterialInstanceDynamic* Mid = Polo->CreateDynamicMaterialInstance(M))
					{
						Mid->SetVectorParameterValue(TEXT("Color"), M == Polo->GetMaterialIndex(TEXT("Rib")) ? Col * 0.92f : Col);
						WearGear(Mid);
						// Ultra audit item 7: its hem and cuffs move in the wind (UpdateCrewFigures feeds them).
						static SailingArgs::FCachedFlag StiffClothArg(TEXT("SailingStiffCrewCloth"));
						if (!StiffClothArg.Get()) CrewClothMids.Add(Mid);
					}
				}
				BoatParts.Add(Polo);
			}
		}
	}
	// Graphics G3: deck shoes (scripts/make-crew-clothes.sh, built round each sailor's feet and skinned from them).
	if (!FParse::Param(SailingArgs::Dev(), TEXT("SailingNoPolo")))
	{
		const FString R = MetaHumanRoleName(CrewRole);
		if (USkeletalMesh* ShoeMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Crew/MetaHumans/%s/Clothing/SKM_%s_Shoes.SKM_%s_Shoes"), *R, *R, *R), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			USkeletalMeshComponent* Shoes = NewObject<USkeletalMeshComponent>(this);
			Shoes->SetupAttachment(Body);
			Shoes->SetSkeletalMesh(ShoeMesh);
			Shoes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Shoes->RegisterComponent();
			Shoes->SetLeaderPoseComponent(Body);
			static const FLinearColor Leather[] = { FLinearColor(0.28f, 0.14f, 0.06f), FLinearColor(0.12f, 0.07f, 0.04f), FLinearColor(0.35f, 0.24f, 0.14f) };
			const int32 Upper = Shoes->GetMaterialIndex(TEXT("Upper"));
			if (Upper >= 0)
				if (UMaterialInstanceDynamic* Mid = Shoes->CreateDynamicMaterialInstance(Upper)) Mid->SetVectorParameterValue(TEXT("Color"), Leather[CrewRole % UE_ARRAY_COUNT(Leather)]);
			BoatParts.Add(Shoes);
		}
	}
	// Graphics G3: hair, brows and beard on the face. Strands on High and Ultra; the groom's cards on Medium.
	if (FacePart && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoGrooms")))
	{
		const bool bStrands = USailingSettings::Get()->Quality >= ESailingQuality::High;
		TArray<TPair<UGroomAsset*, UGroomBindingAsset*>> Grooms;
		LoadMetaHumanGrooms(CrewRole, Grooms);
		for (const TPair<UGroomAsset*, UGroomBindingAsset*>& G : Grooms)
		{
			// Under a cap the scalp hair would poke through its crown: only brows, beard and moustache.
			if (CrewRole != 0 && CrewCapMesh && G.Key->GetName().StartsWith(TEXT("Hair_"))) continue;
#if PLATFORM_MAC
			// The Mac draws cards (no strand geometry on its SM5 platform), 1.5 ms of GPU on High for the whole crew: the hair
			// and beard carry the look; brows and moustache cards are left off (their LOD 2+ has no cards built, so a forced LOD only hides the hair).
			const bool bMacCards = true;
#else
			const bool bMacCards = false;
#endif
			if (bMacCards && (G.Key->GetName().StartsWith(TEXT("Eyebrows_")) || G.Key->GetName().StartsWith(TEXT("Mustache_")))) continue;
			UGroomComponent* Hair = NewObject<UGroomComponent>(this);
			Hair->SetupAttachment(FacePart);
			Hair->SetUseCards(!bStrands);
			Hair->SetGroomAsset(G.Key, G.Value);
			Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// A groom made at runtime has no PostLoad, the only place UGroomComponent asks for its PSOs, so registering it
			// created the proxy with precaching never requested (the PSOPrecache.cpp:296 ensure at every launch since G3).
			// Asked here, with its asset, binding and cards set, as PostLoad does for a loaded one.
			Hair->PrecachePSOs();
			Hair->RegisterComponent();
			BoatParts.Add(Hair);
			// Graphics G8: the coarsest LOD that has a card mesh and draws cards (the build made cards for LODs 1 and 3 only:
			// LODs 2 and 4 draw nothing).
			int32 CardsLOD = -1;
			const TArray<FHairGroupsLOD>& Lods = G.Key->GetHairGroupsLOD();
			for (const FHairGroupsCardsSourceDescription& Cards : G.Key->GetHairGroupsCards())
			{
				const int32 L = Cards.LODIndex;
				if (!Cards.ImportedMesh || !Lods.IsValidIndex(Cards.GroupIndex) || !Lods[Cards.GroupIndex].LODs.IsValidIndex(L)) continue;
				const FHairLODSettings& Set = Lods[Cards.GroupIndex].LODs[L];
				if (Set.bVisible && Set.GeometryType == EGroomGeometryType::Cards) CardsLOD = FMath::Max(CardsLOD, L);
			}
			if (CardsLOD >= 0) CrewGrooms.Add({ Hair, CardsLOD });
		}
	}
	// The life jacket over the shirt, the cap over the head, each scaled to this skeleton and carried by the
	// chest and head bones: placed on the T-posed rest, relative to the bone's rest.
	const auto At = [&](const TCHAR* Bone) { return Rig.Rest(BodyMesh, Bone).GetLocation(); };
	const FVector Fwd = Rig.Frame.RotateVector(FVector::ForwardVector);
	const float Span = float(FVector::Dist(At(TEXT("upperarm_l")), At(TEXT("upperarm_r"))));
	const float Waist = float(At(TEXT("spine_01")).Z) + 3.f; // the hem at the navel, clear of the shorts' waistband
	const float Top = float(At(TEXT("neck_01")).Z) + 1.f;   // Graphics G6: up to the collarbones (the vest's shoulders)
	// pc/crew-colours: a bright life jacket, yellow, red or light blue (CrewOutfit.h; Graphics G6's royal blue school vests
	// read near-black backlit).
	const FLinearColor VestColour = SampleCrewOutfit(CrewSeed, Index).Vest;
	// Graphics G6: the life jacket tailored over this sailor's polo (Tools/blender/build_vest.py) and skinned like it, so it
	// wraps the body as it sits; the rigid one below where it has not been built (or with -SailingNoPolo).
	const FString VestRole = MetaHumanRoleName(CrewRole);
	USkeletalMesh* VestMesh = FParse::Param(SailingArgs::Dev(), TEXT("SailingNoPolo")) ? nullptr
		: LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Crew/MetaHumans/%s/Clothing/SKM_%s_Vest.SKM_%s_Vest"), *VestRole, *VestRole, *VestRole), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (VestMesh)
	{
		USkeletalMeshComponent* Vest = NewObject<USkeletalMeshComponent>(this);
		Vest->SetupAttachment(Body);
		Vest->SetSkeletalMesh(VestMesh);
		Vest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Vest->RegisterComponent();
		Vest->SetLeaderPoseComponent(Body);
		const int32 Shell = Vest->GetMaterialIndex(TEXT("PFD"));
		if (UMaterialInstanceDynamic* Mid = Shell >= 0 ? Vest->CreateDynamicMaterialInstance(Shell) : nullptr) { Mid->SetVectorParameterValue(TEXT("Color"), VestColour); WearGear(Mid); }
		BoatParts.Add(Vest);
	}
	else if (CrewPFDMesh && Span > 10.f && Top > Waist)
	{
		const FVector Chest = At(TEXT("spine_03"));
		// Over the shirt (mesh X is depth, Y width): the torso plus foam, centred a little ahead of the spine joints.
		// Graphics G6: deeper and centred further back, so it wraps the polo's back and sides (ahead of the spine it left the
		// polo showing through behind).
		const FTransform Place(Rig.Frame, FVector(Chest.X, Chest.Y, Waist) + Fwd * (0.06f * Span), FVector(0.0158f * Span, 0.0128f * Span, 0.0092f * (Top - Waist + 2.f)));
		UStaticMeshComponent* Pfd = NewObject<UStaticMeshComponent>(this);
		Pfd->SetStaticMesh(CrewPFDMesh);
		Pfd->SetupAttachment(Body, TEXT("spine_04"));
		Pfd->SetRelativeTransform(Place.GetRelativeTransform(Rig.Rest(BodyMesh, TEXT("spine_04"))));
		Pfd->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pfd->RegisterComponent();
		if (UMaterialInstanceDynamic* Mid = Pfd->CreateDynamicMaterialInstance(0)) { Mid->SetVectorParameterValue(TEXT("Color"), VestColour); WearGear(Mid); }
		BoatParts.Add(Pfd);
	}
	// The helm goes bare-headed (his hair and the trimmer's and bow's caps: crews are mixed).
	if (CrewCapMesh && CrewRole != 0)
	{
		// On the head: the scalp groom is left off under it (see the grooms above).
		const FVector Head = At(TEXT("head")) + FVector(0.f, 0.f, 11.0f) + Fwd * 0.8f;
		const FTransform Place(Rig.Frame, Head, FVector(0.106f, 0.105f, 0.076f));
		UStaticMeshComponent* Cap = NewObject<UStaticMeshComponent>(this);
		Cap->SetStaticMesh(CrewCapMesh);
		Cap->SetupAttachment(Body, TEXT("head"));
		Cap->SetRelativeTransform(Place.GetRelativeTransform(Rig.Rest(BodyMesh, TEXT("head"))));
		Cap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cap->RegisterComponent();
		static const FLinearColor Caps[] = { FLinearColor(0.8f, 0.8f, 0.78f), FLinearColor(0.02f, 0.04f, 0.12f), FLinearColor(0.35f, 0.3f, 0.2f) };
		if (UMaterialInstanceDynamic* Mid = Cap->CreateDynamicMaterialInstance(0)) { Mid->SetVectorParameterValue(TEXT("Color"), Caps[CrewRole % UE_ARRAY_COUNT(Caps)]); WearGear(Mid); }
		BoatParts.Add(Cap);
	}
	if (!bTrafficBoat)
	{
		// Crew LOD: every skinned part but the face (UpdateCrewGroomLOD holds them at LOD1 on High from 1.5 m).
		TArray<USceneComponent*> Kids;
		Body->GetChildrenComponents(false, Kids);
		CrewLodParts.Add(Body);
		for (USceneComponent* K : Kids)
			if (USkeletalMeshComponent* Sk = Cast<USkeletalMeshComponent>(K); Sk && Sk != FacePart) CrewLodParts.Add(Sk);
	}
	return Body;
}
