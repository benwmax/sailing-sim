#include "WildlifeActor.h"
#include "BenchRunner.h"
#include "LakeData.h"
#include "PowerVesselActor.h"
#include "SailboatPawn.h"
#include "SailingEnvironment.h"
#include "SailingFrame.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "SailingSim.h"
#include "WaterSurface.h"
#include "Async/Async.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include <cmath>
#include <string>

namespace WildlifeActorLocal
{
	constexpr double kHarbourCellM = 100.0;
	constexpr double kKnotsPerMs = 1.943844;
	constexpr double kRainMmHAtDownpour = 50.0;   // FWeatherState::Rain 1 is a downpour (about 50 mm/h)
	constexpr const TCHAR* kBirdFolder = TEXT("/Game/Wildlife/Birds");

	int32 MonthOfDay(int32 DayOfYear)
	{
		static const int32 Ends[12] = { 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 366 };
		for (int32 M = 0; M < 12; ++M) if (DayOfYear <= Ends[M]) return M + 1;
		return 12;
	}

	/** A sailboat's size for the birds (FBirdObservers::FBoat): her length, how far she reaches out from her centreline (half
	 *  her beam, her boom eased right out, a square rig's yards) and her masthead; MidX is her hull's middle ahead of the
	 *  model's origin. */
	void SailboatSize(const Sailing::FBoatConfig& C, Sailing::FBirdObservers::FBoat& B, double& MidX)
	{
		double Bow = 0.0, Stern = 0.0;
		for (const Sailing::FHullShape& H : C.Hulls) { Bow = FMath::Max(Bow, H.BowX); Stern = FMath::Min(Stern, H.SternX); }
		MidX = 0.5 * (Bow + Stern);
		B.LengthM = FMath::Max(C.LengthOverall, Bow - Stern);
		double Side = 0.5 * C.Beam;
		if (C.Main.NumStrips > 0) Side = FMath::Max(Side, C.MainFootChord * FMath::Sin(FMath::DegreesToRadians(C.MainMaxEaseDeg)));
		for (const Sailing::FSquareSailDef& S : C.Square.Sails) Side = FMath::Max(Side, 0.5 * S.FootWidth);
		B.SideM = Side;
		B.TopM = C.MastheadZ + 0.5;   // (the masthead's fittings and wind vane)
	}

	/** A power vessel's height over the water for the birds: her wheelhouse, a trawler's outriggers, a tug's, a ship's mast. */
	double VesselTopM(Sailing::ETrafficKind Kind)
	{
		switch (Kind)
		{
		case Sailing::ETrafficKind::Powerboat: return 3.0;
		case Sailing::ETrafficKind::Trawler: return 10.0;
		case Sailing::ETrafficKind::TugAndTow: return 12.0;
		case Sailing::ETrafficKind::Ship: return 45.0;
		case Sailing::ETrafficKind::Committee: return 6.0;
		default: return 10.0;
		}
	}

	int32 TierOf(ESailingQuality Q)
	{
		switch (Q)
		{
		case ESailingQuality::Low: return 0;
		case ESailingQuality::Medium: return 1;
		case ESailingQuality::High: return 2;
		default: return 3;
		}
	}

	/** The style's resting wing shape for M_BirdFar: dihedral (rad, up positive) and crank (the gull's bent wing). */
	void WingShape(Sailing::EBirdStyle S, float& Dihedral, float& Crank)
	{
		Dihedral = 0.05f;
		Crank = 0.f;
		switch (S)
		{
		case Sailing::EBirdStyle::FlapHang: Dihedral = 0.12f; Crank = 0.35f; break;      // the gull's M
		case Sailing::EBirdStyle::HoverPlunge: Dihedral = 0.1f; Crank = 0.3f; break;     // terns and the osprey's crooked wing
		case Sailing::EBirdStyle::Soaring: Dihedral = 0.22f; Crank = 0.f; break;         // a vulture's shallow V
		case Sailing::EBirdStyle::Shearing: Dihedral = -0.04f; Crank = 0.f; break;       // stiff, flat, a little drooped
		case Sailing::EBirdStyle::HeavyGlider: Dihedral = 0.02f; Crank = 0.1f; break;    // pelicans: flat, the hand drooped
		case Sailing::EBirdStyle::Wading: Dihedral = -0.08f; Crank = 0.1f; break;        // herons: bowed down
		default: break;
		}
	}
}

AWildlifeActor::AWildlifeActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

const TCHAR* AWildlifeActor::StyleMeshName(Sailing::EBirdStyle Style)
{
	switch (Style)
	{
	case Sailing::EBirdStyle::HeavyGlider: return TEXT("HeavyGlider");
	case Sailing::EBirdStyle::FlapHang: return TEXT("FlapHang");
	case Sailing::EBirdStyle::HoverPlunge: return TEXT("HoverPlunge");
	case Sailing::EBirdStyle::FastLow: return TEXT("FastLow");
	case Sailing::EBirdStyle::Shearing: return TEXT("Shearing");
	case Sailing::EBirdStyle::Soaring: return TEXT("Soaring");
	case Sailing::EBirdStyle::Wading: return TEXT("Wading");
	case Sailing::EBirdStyle::Insect: return TEXT("Insect");
	case Sailing::EBirdStyle::Raft: return TEXT("Raft");
	default: return TEXT("FlapHang");
	}
}

UInstancedStaticMeshComponent* AWildlifeActor::MakeIsm(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material, int32 Count, int32 Floats, bool bPrevTransforms)
{
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, Name);
	Ism->SetupAttachment(RootComponent);
	Ism->SetStaticMesh(Mesh);
	if (Material) Ism->SetMaterial(0, Material);
	Ism->SetMobility(EComponentMobility::Movable);
	// The pools' pattern (spray, drips, the bow wave, the cannon smoke, the bridges' vehicles): the component stays at an
	// identity transform in the render's world and every instance is placed in world space, each frame. (The first build
	// kept the instances in the actor's map frame and nothing drew, even ten times the size: docs/wildlife-1.)
	Ism->SetUsingAbsoluteLocation(true);
	Ism->SetUsingAbsoluteRotation(true);
	Ism->SetUsingAbsoluteScale(true);
	Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ism->SetCastShadow(false);
	Ism->SetCanEverAffectNavigation(false);
	// Out of the distance-field and Lumen scenes, and out of ray tracing (docs/recentre-hitch, docs/far-cap-sprites): every
	// instance moves every frame.
	Ism->bAffectDistanceFieldLighting = false;
	Ism->SetAffectDynamicIndirectLighting(false);
	Ism->bVisibleInRayTracing = false;
	Ism->NumCustomDataFloats = Floats;
	Ism->RegisterComponent();
	// Hidden instances wait at the camera at zero scale, and Tick parks them there again (docs/rain-deck: parked far away
	// they stretched the bounds under the lake and nothing drew).
	FVector Here = GetActorLocation();
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0)) Here = Cam->GetCameraLocation();
	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FQuat::Identity, Here, FVector::ZeroVector), Count);
	Ism->AddInstances(Hidden, false, true);
	// A body keeps its previous transform (DrawBirds sends it beside the new one), so the renderer's motion vectors follow
	// the bird; the pools never change size after this. The quads keep none, as before #845: in the PC's 4K film take of a
	// far pelican lift (Nov 29) their motion vectors drew the birds soft and speckled, with speckle on the water behind;
	// without them they are crisp.
	if (bPrevTransforms) Ism->SetHasPerInstancePrevTransforms(true);
	return Ism;
}

void AWildlifeActor::BeginPlay()
{
	Super::BeginPlay();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().IsLoaded())
	{
		SetActorTickEnabled(false);
		return;
	}
	const FLakeData& Lake = GM->GetLake();
	FString Text;
	const FString Path = FLakeData::DefaultDirectory() / Lake.FileName + TEXT(".wildlife.json");
	std::string Error;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !Table.LoadText(TCHAR_TO_UTF8(*Text), &Error))
	{
		SAIL_LOG(Warning, TEXT("Wildlife: no table for %s (%s): no birds"), *Lake.FileName, UTF8_TO_TCHAR(Error.c_str()));
		SetActorTickEnabled(false);
		return;
	}
	Tier = WildlifeActorLocal::TierOf(USailingSettings::Get()->Quality);
	const Sailing::FBirdBudget Budget = Sailing::BirdBudgetForTier(Tier);
	Flocks.Reset(Table, 0x5eedb1dULL ^ uint64(GetTypeHash(Lake.FileName)));
	Flocks.SetBudget(Budget);
	// docs/wildlife-perch/: markers and pilings (PerchesFor) carry the birds of a "perch" habitat now and then; -SailingNoPerches
	// compares.
	int32 PerchCount = 0;
	if (!FParse::Param(SailingArgs::Dev(), TEXT("SailingNoPerches")))
	{
		std::vector<Sailing::FBirdFlocks::FBirdPerch> Perches;
		PerchesFor(Lake, Perches);
		PerchCount = int32(Perches.size());
		Flocks.SetPerches(Perches);
	}
	Flocks.SetWaterLevel(GM->GetTideHeight());
	float Scale = 1.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWildlifeScale="), Scale)) Flocks.SetDensityScale(FMath::Max(0.0, double(Scale)));
	// docs/water-touches/: the water life, on its own random stream (adding it moves no bird), with the same density knob.
	bWaterLife = !Table.WaterLife.empty() && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoWaterLife"));
	if (bWaterLife)
	{
		WaterLife.Reset(Table, 0x3a7e71f3ULL ^ uint64(GetTypeHash(Lake.FileName)));
		WaterLife.SetBudget(Sailing::WaterLifeBudgetForTier(Tier));
		WaterLife.SetDensityScale(FMath::Max(0.0, double(Scale)));
	}
	float DebugK = 10.f;
	// (FParse::Param takes the bare flag only: -SailingDebugBirds=4 is read by the Value.)
	const bool bDebugValue = FParse::Value(SailingArgs::Dev(), TEXT("SailingDebugBirds="), DebugK);
	if (bDebugValue || FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugBirds")))
	{
		DebugSize = FMath::Max(1.0, double(DebugK));
		// And a few birds pinned in the view (30 to 160 m ahead): if those don't show, the drawing is at fault, not the
		// flocks or the aim.
		Markers = 3;
	}
	// -SailingDebugBirdsPlain: every bird drawn with the engine's default material (no silhouette, no per-instance data, no
	// dither): a grey square or body wherever an instance is, to tell the drawing from the bird materials.
	bPlainDebug = FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugBirdsPlain"));
	for (const Sailing::FWildBird& B : Table.Birds) Looks.Add(Sailing::BirdLookFor(B.Id, B.Style));
	// -SailingBirdRaft=<bird id>,<north m>,<east m>[,<count>]: one resting flock placed at a map spot (map metres, like
	// -SailingStartAt), there from the first frame and kept until a boat flushes it (films and checks of the flush).
	FString RaftArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBirdRaft="), RaftArg, false))
	{
		TArray<FString> Parts;
		RaftArg.TrimQuotes().ParseIntoArray(Parts, TEXT(","));
		const bool bPlaced = Parts.Num() >= 3 && Flocks.PlaceRaft(TCHAR_TO_UTF8(*Parts[0].TrimStartAndEnd()), FCString::Atod(*Parts[1]),
			FCString::Atod(*Parts[2]), Parts.Num() > 3 ? FCString::Atoi(*Parts[3]) : 0);
		if (!bPlaced)
		{
			FString Ids;
			for (const Sailing::FWildBird& B : Table.Birds) Ids += (Ids.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(UTF8_TO_TCHAR(B.Id.c_str()));
			SAIL_LOG(Warning, TEXT("Wildlife: -SailingBirdRaft=%s wants <bird id>,<north m>,<east m>[,<count>] with a bird of %s: %s"),
				*RaftArg, *Lake.FileName, *Ids);
		}
	}

	// The harbours the tables' marina, docks and boats habitats mean: 100 m cells round every dock, deck, moored boat and the
	// club's marina (the shore bake's own words for them).
	auto Mark = [this](const FVector2D& P)
	{
		const int32 I = FMath::FloorToInt32(P.X / WildlifeActorLocal::kHarbourCellM), J = FMath::FloorToInt32(P.Y / WildlifeActorLocal::kHarbourCellM);
		for (int32 A = -1; A <= 1; ++A) for (int32 B = -1; B <= 1; ++B) HarbourCells.Add(FIntPoint(I + A, J + B));
	};
	for (const FLakeDock& D : Lake.Docks) for (const FVector2D& P : D.Points) Mark(P);
	for (const FLakeDeck& D : Lake.Decks) for (const FVector2D& P : D.Outline) Mark(P);
	for (const FMooredBoat& B : Lake.MooredBoats) Mark(B.Center);
	if (Lake.Marina.IsLoaded())
	{
		const FBox2D Box = Lake.Marina.Bounds();
		for (double X = Box.Min.X; X <= Box.Max.X; X += WildlifeActorLocal::kHarbourCellM)
			for (double Y = Box.Min.Y; Y <= Box.Max.Y; Y += WildlifeActorLocal::kHarbourCellM) Mark(FVector2D(X, Y));
	}

	// The quads (every band until the bodies are imported) and a body component per flight style that has its mesh.
	QuadMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	FarMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wildlife/Birds/M_BirdFar.M_BirdFar"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	MidMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wildlife/Birds/M_BirdMid.M_BirdMid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (bPlainDebug)
	{
		FarMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
		if (MidMaterial) MidMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	if (!FarMaterial || !QuadMesh)
	{
		SAIL_LOG(Warning, TEXT("Wildlife: M_BirdFar is not built yet (scripts/make-birds.sh): no birds drawn"));
		SetActorTickEnabled(false);
		return;
	}
	const int32 Bodies = Budget.Mid + Budget.Near;
	const bool bBodies = Tier > 0;   // Low draws every bird as a quad
	StyleIsms.SetNum(int32(Sailing::EBirdStyle::Count));
	StylePool.Init(0, int32(Sailing::EBirdStyle::Count));
	int32 Missing = 0;
	for (int32 S = 0; S < int32(Sailing::EBirdStyle::Count); ++S)
	{
		bool bUsed = false;
		for (const Sailing::FWildBird& B : Table.Birds) bUsed |= int32(B.Style) == S;
		if (!bUsed || Bodies == 0 || !MidMaterial || !bBodies) continue;
		const FString Name = FString::Printf(TEXT("SM_Bird_%s"), StyleMeshName(Sailing::EBirdStyle(S)));
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), WildlifeActorLocal::kBirdFolder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh) { ++Missing; continue; }
		StylePool[S] = Bodies + Markers;
		StyleIsms[S] = MakeIsm(*Name, Mesh, MidMaterial, Bodies + Markers, MidFloats, true);
	}
	// Every bird can end up a quad: past the bodies' budget, too small on screen for a body, or with no body for its style.
	FarPool = Budget.Far + Bodies + Markers;
	FarIsm = MakeIsm(TEXT("BirdQuads"), QuadMesh, FarMaterial, FarPool, FarFloats, false);

	// Wildlife Phase 2b (docs/wildlife-2b): a body component per water-life mesh the table's animals use, each holding the
	// tier's whole budget (FWaterLifeBudget::Bodies: every body drawn could be a fish).
	static_assert(WaterFloats <= (FarFloats > MidFloats ? FarFloats : MidFloats), "FBirdPool::FBird holds the water bodies' floats");
	if (bWaterLife)
	{
		WaterIsms.SetNum(int32(EWaterMesh::Count));
		TArray<bool> Need;
		Need.Init(false, int32(EWaterMesh::Count));
		for (const Sailing::FWaterAnimal& A : Table.WaterLife)
		{
			const Sailing::FWaterProfile P = Sailing::WaterProfileFor(A);
			const bool bRay = A.Kind == "ray";
			const bool bTall = P.FlopHz > 0.0;
			WaterLooks.Add(WaterLookFor(A));
			WaterIsRay.Add(bRay ? 1 : 0);
			WaterTallFin.Add(bTall ? 1 : 0);
			WaterFinM.Add(float(P.FinUpM + FinBelowM));
			switch (A.Style)
			{
			case Sailing::EWaterStyle::Jumper:
				Need[int32(bRay ? EWaterMesh::Ray : EWaterMesh::Fish)] = true;
				if (P.RollShare > 0.0) Need[int32(EWaterMesh::Back)] = true;
				break;
			case Sailing::EWaterStyle::School: Need[int32(EWaterMesh::Fish)] = true; break;
			case Sailing::EWaterStyle::Fin:
				Need[int32(bTall ? EWaterMesh::FinTall : EWaterMesh::Fin)] = true;
				if (P.LeapShare > 0.0) Need[int32(EWaterMesh::Fish)] = true;   // a spinner shark's leap
				break;
			case Sailing::EWaterStyle::Head:
				Need[int32(EWaterMesh::Head)] = true;
				if (P.bShell) Need[int32(EWaterMesh::Shell)] = true;
				break;
			default: break;
			}
		}
		WaterMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wildlife/Water/M_WaterLifeMid.M_WaterLifeMid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (bPlainDebug && WaterMaterial) WaterMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
		WaterPool = Sailing::WaterLifeBudgetForTier(Tier).Bodies + Markers;
		int32 WaterMeshes = 0, WaterMissing = 0;
		const bool bBodiesOff = FParse::Param(SailingArgs::Dev(), TEXT("SailingNoWaterBodies"));
		for (int32 M = 0; M < int32(EWaterMesh::Count); ++M)
		{
			if (!Need[M] || !WaterMaterial || bBodiesOff) continue;
			const FString Name = FString::Printf(TEXT("SM_WaterLife_%s"), WaterMeshName(EWaterMesh(M)));
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Wildlife/Water/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Mesh) { ++WaterMissing; continue; }
			WaterIsms[M] = MakeIsm(*Name, Mesh, WaterMaterial, WaterPool, WaterFloats, true);
			++WaterMeshes;
		}
		SAIL_LOG(Display, TEXT("Wildlife: water life %d animals, %d body meshes of %d pooled %d each%s%s"), int32(Table.WaterLife.size()), WaterMeshes,
			WaterMeshes + WaterMissing, WaterPool, WaterMaterial ? TEXT("") : TEXT(", M_WaterLifeMid not built (scripts/make-water-life.sh)"),
			bBodiesOff ? TEXT(", bodies off (-SailingNoWaterBodies)") : TEXT(""));
	}

	FVector Cam = FVector::ZeroVector;
	FLaunchSpot Spot;
	if (GM->GetLaunchSpot(Spot)) Cam = FVector(Spot.X * 100.0, Spot.Y * 100.0, 200.0);
	StartMapBuild(Cam.X / 100.0, Cam.Y / 100.0, true);
	FString DebugNote = DebugSize > 0.0 ? FString::Printf(TEXT(", debug: every bird %.0fx its size and %d pinned in view"), DebugSize, Markers) : FString();
	if (bPlainDebug) DebugNote += TEXT(", debug: the engine's default material");
	SAIL_LOG(Display, TEXT("Wildlife: %s, %d birds in the table, tier %d budget far %d mid %d near %d, %d styles without a body mesh, %d harbour cells, %d perches%s"),
		*Lake.FileName, int32(Table.Birds.size()), Tier, Budget.Far, Budget.Mid, Budget.Near, Missing, HarbourCells.Num(), PerchCount, *DebugNote);
}

void AWildlifeActor::PerchesFor(const FLakeData& Lake, std::vector<Sailing::FBirdFlocks::FBirdPerch>& Out)
{
	Out.clear();
	auto Add = [&Out](double North, double East, double Top, double Ring, int Capacity)
	{
		Sailing::FBirdFlocks::FBirdPerch P;
		P.North = North;
		P.East = East;
		P.Top = Top;
		P.Ring = Ring;
		P.Capacity = Capacity;
		Out.push_back(P);
	};
	// A beacon's three-pile dolphin and a light's tower, at ANavaidsActor's sizes over the chart's datum (Tools/blender/
	// build_navaids.py): the dolphin's platform is its Top (0.9 m square, the light in its middle); the steel tower is scaled
	// Top / 9.68 and its deck is at 9.1 m (1.4 m square round a 0.24 m lantern); the IALA A mole tower's gallery at 8.5 m
	// (out to 1.45 m round a 0.58 m lantern). Buoys roll too much for a bird drawn standing.
	const bool bMole = Lake.Iala == TEXT('A');
	for (const FNavaid& N : Lake.Navaids)
	{
		const bool bTower = N.Kind == TEXT("light");
		if (!bTower && N.Kind != TEXT("beacon")) continue;
		const double Top = bTower ? FMath::Max(N.Light.HeightM, 6.0) : FMath::Max(N.Light.HeightM, 4.5);
		if (!bTower) Add(N.X, N.Y, Top, 0.3, 3);
		else if (bMole) Add(N.X, N.Y, Top * 8.5 / 9.68, 1.0, 4);
		else Add(N.X, N.Y, Top * 9.1 / 9.68, 0.45, 4);
	}
	// The marina's timber pilings (AMarinaActor::BuildGeometry's TimberPile calls: a row's every 9 m, alternating sides 0.2 m
	// off the deck's edge, 1.9 m tops; each finger's tip pile, 1.5 m), on the cap 0.1 m over the top, one bird in the middle.
	// They stand fixed while the floating docks move.
	const FMarina& M = Lake.Marina;
	for (const FMarinaRow& R : M.Rows)
	{
		if (R.Points.Num() < 2) continue;
		const FVector2D A = R.Points[0], B = R.Points.Last();
		const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
		const float Length = float(FVector2D::Distance(A, B));
		for (float X = 1.0f; X < Length; X += 9.f)
		{
			const FVector2D P = A + Dir * X + Left * ((int32(X / 9.f) % 2 ? 1.0 : -1.0) * (0.5 * R.Width + 0.2));
			Add(P.X, P.Y, 1.9 + 0.1, 0.0, 1);
		}
	}
	for (const FMarinaSlip& Slip : M.Slips)
	{
		const FVector2D OutDir = (Slip.FingerB - Slip.FingerA).GetSafeNormal();
		const FVector2D Along(OutDir.Y, -OutDir.X);
		const FVector2D Tip(Slip.FingerB.X + Along.X * 0.45, Slip.FingerB.Y + Along.Y * 0.45);
		Add(Tip.X, Tip.Y, 1.5 + 0.1, 0.0, 1);
	}
}

void AWildlifeActor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bMapBuilding) PendingMap.Wait();
	Super::EndPlay(Reason);
}

void AWildlifeActor::BuildWorld(Sailing::FWildlifeWorld& Out, double CenterN, double CenterE) const
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FLakeData& Lake = GM->GetLake();
	// A worker reads its own copy of the terrain (it shares the heights; a streamed world's window holds its tiles), never
	// the lake's (tiles are swapped under it). Heights over the water: on the coast the terrain is over the datum and the
	// water stands at the tide.
	auto Terrain = std::make_shared<const Sailing::FLakeTerrain>(Lake.bStreamed ? Lake.Terrain.WindowAround(CenterN, CenterE, MapHalfM + 500.0) : Lake.Terrain);
	const double Tide = GM->GetTideHeight();
	Out.HeightAt = [Terrain, Tide](double N, double E) { return Terrain->HeightAt(N, E) - Tide; };
	Out.CanopyAt = [Terrain](double N, double E) { return Terrain->CanopyAt(N, E); };
	if (HarbourCells.Num() > 0)
	{
		TSet<FIntPoint> Cells = HarbourCells;
		Out.IsHarbour = [Cells = MoveTemp(Cells)](double N, double E)
		{
			return Cells.Contains(FIntPoint(FMath::FloorToInt32(N / WildlifeActorLocal::kHarbourCellM), FMath::FloorToInt32(E / WildlifeActorLocal::kHarbourCellM)));
		};
	}
}

void AWildlifeActor::StartMapBuild(double CenterN, double CenterE, bool bWait)
{
	Sailing::FWildlifeWorld W;
	BuildWorld(W, CenterN, CenterE);
	MapTide = GetWorld()->GetAuthGameMode<ASailingGameMode>()->GetTideHeight();
	auto Build = [W = MoveTemp(W), CenterN, CenterE]()
	{
		auto M = std::make_shared<Sailing::FWildlifeHabitatMap>();
		M->Build(W, CenterN, CenterE, MapHalfM, MapCellM);
		return std::shared_ptr<const Sailing::FWildlifeHabitatMap>(M);
	};
	if (bWait)
	{
		const double T0 = FPlatformTime::Seconds();
		Map = Build();
		SAIL_LOG(Display, TEXT("Wildlife: habitat map at %.0f, %.0f in %.0f ms"), CenterN, CenterE, (FPlatformTime::Seconds() - T0) * 1000.0);
		return;
	}
	PendingMap = Async(EAsyncExecution::ThreadPool, MoveTemp(Build));
	bMapBuilding = true;
}

Sailing::FWildlifeConditions AWildlifeActor::Conditions(const FVector& CameraMapCm) const
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FLakeData& Lake = GM->GetLake();
	Sailing::FWildlifeConditions C;
	C.Month = WildlifeActorLocal::MonthOfDay(GM->GetDayOfYear());
	C.LocalHour = GM->GetLocalHour();
	double Elevation = 0.0, Azimuth = 0.0;
	ASailingEnvironment::SunPosition(C.LocalHour, GM->GetDayOfYear(), Lake.Latitude, Lake.Longitude, GM->GetUtcOffsetHours(), Elevation, Azimuth);
	C.SunElevationDeg = Elevation;
	const double N = CameraMapCm.X / 100.0, E = CameraMapCm.Y / 100.0;
	C.RainMmH = FMath::Clamp(GM->GetRainAt(N, E), 0.0, 1.0) * WildlifeActorLocal::kRainMmHAtDownpour;
	double From = 0.0, Factor = 1.0;
	GM->GetWind().ReadableAt(N, E, GM->GetSimTime(), From, Factor);
	C.WindKn = GM->GetWind().MeanSpeedAtHeight(10.0) * Factor * WildlifeActorLocal::kKnotsPerMs;
	C.WindFromDeg = FMath::RadiansToDegrees(From);
	// Phase 2c: a storm's gust front on its way sends the birds to shelter (FBirdFlocks: StormWarning)
	const Sailing::FGustFront& Front = GM->GetWind().GetFront();
	if (Front.bActive)
	{
		C.FrontAheadM = Front.DistanceAhead(N, E, GM->GetSimTime());
		C.FrontSpeedMs = Front.SpeedMs;
		C.FrontMoveDeg = Front.MoveDegrees;
	}
	return C;
}

void AWildlifeActor::GatherObservers(const FVector& CameraMapCm, Sailing::FBirdObservers& Out, double Dt)
{
	Out.CamNorth = CameraMapCm.X / 100.0;
	Out.CamEast = CameraMapCm.Y / 100.0;
	Out.CamUp = CameraMapCm.Z / 100.0;
	Out.Boats.clear();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;   // the ghost is a memory, not a boat
		const Sailing::FBoatTelemetry& T = It->GetBoatModel().GetTelemetry();
		const Sailing::Vec3 O = It->GetBoatModel().OriginPosition();
		Sailing::FBirdObservers::FBoat B;
		double MidX = 0.0;
		WildlifeActorLocal::SailboatSize(It->GetBoatModel().GetConfig(), B, MidX);
		B.North = O.X + MidX * FMath::Cos(T.Heading);
		B.East = O.Y + MidX * FMath::Sin(T.Heading);
		B.HeadingRad = T.Heading;
		B.SpeedMs = T.BoatSpeed;
		B.bPlayer = *It == Player;
		Out.Boats.push_back(B);
	}
	// Power vessels: their speed from how far they moved since the last update.
	for (TActorIterator<APowerVesselActor> It(GetWorld()); It; ++It)
	{
		const FVector P = SailingFrame::ToMapCm(GetWorld(), It->GetActorLocation());
		FVector& Last = LastVessel.FindOrAdd(TWeakObjectPtr<AActor>(*It), P);
		const FVector V = Dt > 1e-3 ? (P - Last) / Dt : FVector::ZeroVector;
		Last = P;
		Sailing::FBirdObservers::FBoat B;
		B.North = P.X / 100.0;
		B.East = P.Y / 100.0;
		B.SpeedMs = V.Size2D() / 100.0;
		B.HeadingRad = B.SpeedMs > 0.2 ? FMath::Atan2(V.Y, V.X) : FMath::DegreesToRadians(It->GetActorRotation().Yaw);
		const Sailing::FPowerVesselType Type = Sailing::FPowerVesselType::For(It->GetKind());
		B.LengthM = Type.Length;
		B.SideM = 0.5 * Type.Beam * (It->GetKind() == Sailing::ETrafficKind::Trawler ? 2.5 : 1.0);   // a trawler's outriggers
		B.TopM = WildlifeActorLocal::VesselTopM(It->GetKind());
		Out.Boats.push_back(B);
	}
	for (auto It = LastVessel.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();

	// The view: birds on screen (and just off it) take the drawing budget first.
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector F = Cam->GetCameraRotation().Vector();   // the map frame's axes are Unreal's (north x, east y, up z)
		double Aspect = 16.0 / 9.0;
		if (GEngine && GEngine->GameViewport)
		{
			FVector2D Size;
			GEngine->GameViewport->GetViewportSize(Size);
			if (Size.X > 16.0 && Size.Y > 16.0) Aspect = Size.X / Size.Y;
		}
		const double TanH = FMath::Tan(0.5 * FMath::DegreesToRadians(double(Cam->GetFOVAngle())));
		const double Corner = FMath::Atan(TanH * FMath::Sqrt(1.0 + 1.0 / (Aspect * Aspect))) + FMath::DegreesToRadians(ViewMarginDeg);
		Out.bHasView = true;
		Out.ViewNorth = F.X;
		Out.ViewEast = F.Y;
		Out.ViewUp = F.Z;
		Out.ViewCosHalf = FMath::Cos(FMath::Min(Corner, 0.5 * UE_DOUBLE_PI - 0.01));
	}
}

FTransform AWildlifeActor::FarQuad(const FVector& BirdCm, const FVector& CameraCm, double HeadingRad, double BankRad, double SpanM,
	double PixelAngle, double& OutSpanScale, double& OutCover, double* OutWiden)
{
	// Toward the camera (the quad's face, local +Z); the bird's right wing (heading north = 0 clockwise, banked).
	const FVector N = (CameraCm - BirdCm).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Fwd(FMath::Cos(HeadingRad), FMath::Sin(HeadingRad), 0.0);
	const FVector Right0(-FMath::Sin(HeadingRad), FMath::Cos(HeadingRad), 0.0);
	const FVector Span = (Right0 * FMath::Cos(BankRad) - FVector::UpVector * FMath::Sin(BankRad)).GetSafeNormal();
	// The span as the camera sees it: across the view. Seen end-on (flying across the view, wings toward the eye) the quad
	// keeps the screen's horizontal and a quarter of its width (the wings beat up and down in it).
	const FVector Across = Span - FVector::DotProduct(Span, N) * N;
	const double Seen = Across.Size();
	OutSpanScale = FMath::Clamp(Seen, 0.25, 1.0);
	// Nearly end-on the span's direction on screen is unreliable: blend to the screen's horizontal from a third seen down
	// to a tenth (no pop as the bird turns).
	const FVector Level = FVector::CrossProduct(FVector::UpVector, N).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
	FVector X = Level;
	if (Seen > 1e-6)
	{
		FVector A = Across / Seen;
		if (FVector::DotProduct(A, Level) < 0.0) A = -A;
		X = FMath::Lerp(Level, A, FMath::Clamp((Seen - 0.1) / 0.23, 0.0, 1.0)).GetSafeNormal(UE_SMALL_NUMBER, Level);
	}
	FVector Y = FVector::CrossProduct(N, X);
	// The silhouette is the same both ways round: keep the quad's y up the screen (the wings' beat reads up).
	if (Y.Z < 0.0) { X = -X; Y = -Y; }
	const double Dist = FVector::Dist(CameraCm, BirdCm) / 100.0;
	const double MinSpan = MinPixels * PixelAngle * Dist;
	const double Drawn = FMath::Max(SpanM, MinSpan);
	OutCover = Drawn > 0.0 ? FMath::Clamp(SpanM / Drawn, 0.0, 1.0) : 0.0;
	// Across the screen the quad is held at MinPixels too (a bird crossing the view, wings end-on, was under a pixel wide):
	// M_BirdFar draws the bird in its middle 1 / Widen.
	const double Width = FMath::Max(Drawn * OutSpanScale, MinSpan);
	if (OutWiden) *OutWiden = Width / FMath::Max(Drawn * OutSpanScale, 1e-6);
	const FQuat Q = FMatrix(X, Y, N, FVector::ZeroVector).ToQuat();
	return FTransform(Q, BirdCm, FVector(Width, Drawn, 1.0));
}

FTransform AWildlifeActor::BodyTransform(const FVector& BirdCm, double HeadingRad, double PitchRad, double BankRad, double SpanM)
{
	// FRotator: yaw about +Z from +X (north) toward +Y (east) is the heading; pitch nose up; roll right wing down.
	const FRotator R(FMath::RadiansToDegrees(PitchRad), FMath::RadiansToDegrees(HeadingRad), FMath::RadiansToDegrees(BankRad));
	return FTransform(R, BirdCm, FVector(SpanM));
}

AWildlifeActor::EWaterMesh AWildlifeActor::WaterMeshFor(Sailing::EWaterShape Shape, bool bRay, bool bTallFin)
{
	switch (Shape)
	{
	case Sailing::EWaterShape::Fish: return bRay ? EWaterMesh::Ray : EWaterMesh::Fish;
	case Sailing::EWaterShape::Back: return EWaterMesh::Back;
	case Sailing::EWaterShape::Fin: return bTallFin ? EWaterMesh::FinTall : EWaterMesh::Fin;
	case Sailing::EWaterShape::Head: return EWaterMesh::Head;
	case Sailing::EWaterShape::Shell: return EWaterMesh::Shell;
	default: return EWaterMesh::Fish;
	}
}

const TCHAR* AWildlifeActor::WaterMeshName(EWaterMesh Mesh)
{
	switch (Mesh)
	{
	case EWaterMesh::Fish: return TEXT("Fish");
	case EWaterMesh::Ray: return TEXT("Ray");
	case EWaterMesh::Back: return TEXT("Back");
	case EWaterMesh::Fin: return TEXT("Fin");
	case EWaterMesh::FinTall: return TEXT("FinTall");
	case EWaterMesh::Head: return TEXT("Head");
	case EWaterMesh::Shell: return TEXT("Shell");
	default: return TEXT("Fish");
	}
}

AWildlifeActor::FWaterLook AWildlifeActor::WaterLookFor(const Sailing::FWaterAnimal& Animal)
{
	// Field-guide colours as linear albedo: dark backs over pale bellies (the fish are countershaded), a devil ray black
	// above and white below, a shark's grey, a turtle's olive or brown. Matched by the table's id and kind.
	FWaterLook L;
	auto Set = [&L](float B0, float B1, float B2, float U0, float U1, float U2)
	{
		L.Back[0] = B0; L.Back[1] = B1; L.Back[2] = B2;
		L.Belly[0] = U0; L.Belly[1] = U1; L.Belly[2] = U2;
	};
	auto Has = [&Animal](const char* Word) { return Animal.Id.find(Word) != std::string::npos; };
	if (Animal.Kind == "ray") Set(0.02f, 0.02f, 0.025f, 0.70f, 0.70f, 0.68f);
	else if (Animal.Kind == "shark") Set(0.16f, 0.17f, 0.18f, 0.60f, 0.60f, 0.58f);
	else if (Animal.Kind == "turtle")
	{
		if (Has("lake")) Set(0.06f, 0.06f, 0.035f, 0.16f, 0.15f, 0.07f);   // sliders, cooters and softshells
		else Set(0.17f, 0.11f, 0.05f, 0.36f, 0.30f, 0.16f);                // loggerheads and Kemp's ridleys
		L.Wet = 0.6f;
	}
	else if (Has("sunfish")) Set(0.26f, 0.27f, 0.28f, 0.42f, 0.42f, 0.42f);
	else if (Has("gar") || Has("carp")) Set(0.10f, 0.10f, 0.05f, 0.34f, 0.32f, 0.20f);
	else if (Has("tuna") || Has("bonito")) Set(0.02f, 0.03f, 0.08f, 0.55f, 0.57f, 0.60f);
	else if (Has("jack") || Has("mackerel")) Set(0.08f, 0.14f, 0.13f, 0.55f, 0.53f, 0.40f);
	else if (Has("shad") || Has("menhaden") || Has("anchovy")) Set(0.07f, 0.11f, 0.12f, 0.66f, 0.68f, 0.67f);
	else if (Has("mullet")) Set(0.09f, 0.11f, 0.11f, 0.58f, 0.60f, 0.58f);
	return L;
}

FTransform AWildlifeActor::WaterBodyTransform(const Sailing::FWaterLifeDraw& D, double SurfaceCm, double ScaleM)
{
	// As the birds' bodies: yaw the heading (north = 0, clockwise), pitch nose up, roll right side down.
	const FQuat Q = FRotator(FMath::RadiansToDegrees(D.PitchRad), FMath::RadiansToDegrees(D.HeadingRad), FMath::RadiansToDegrees(D.RollRad)).Quaternion();
	const double UpCm = D.Up * 100.0;
	FVector At(D.North * 100.0, D.East * 100.0, SurfaceCm + UpCm);
	// A fin's origin is its tip: it leans about the water's surface under it, not about its tip.
	if (D.Shape == Sailing::EWaterShape::Fin) At = FVector(D.North * 100.0, D.East * 100.0, SurfaceCm) + Q.RotateVector(FVector(0.0, 0.0, UpCm));
	return FTransform(Q, At, FVector(ScaleM));
}

void AWildlifeActor::DrawBirds(const FVector& CameraMapCm)
{
	const std::vector<Sailing::FBirdDraw>& Draw = Flocks.Draw();
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	double Width = 1920.0;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 16.0) Width = Size.X;
	}
	const double Fov = FMath::DegreesToRadians(Cam ? double(Cam->GetFOVAngle()) : 90.0);
	const double PixelAngle = 2.0 * FMath::Tan(0.5 * Fov) / Width;
	// Built in the map frame (cm), put in the render's world just before they are sent (SailingFrame::ToWorldTransforms).
	// Unused instances wait at the camera at zero scale.
	const FTransform Parked(FQuat::Identity, CameraMapCm, FVector::ZeroVector);
	BodySlots.SetNum(StyleIsms.Num());
	FarSlots.Now.Reset();
	for (FBirdPool& P : BodySlots) P.Now.Reset();
	DrawnInView = 0;
	NearestInView.Reset();
	const double SizeScale = DebugSize > 0.0 ? DebugSize : 1.0;
	// Birds on the water ride the waves as drawn and paddle a little (Sailing::FloatOnWater, Bean Dec 2); the waves only
	// within 600 m (past it their heave is under a pixel), easing out from 300 m so no bird jumps.
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const double SeaTime = GM ? GM->GetRenderTime() : 0.0;   // the sea as drawn (as the buoys)
	const double ClockTime = GM ? GM->GetSimTime() : 0.0;    // held in photo mode, as the birds
	for (const Sailing::FBirdDraw& Src : Draw)
	{
		Sailing::FBirdDraw D = Src;
		if (GM && Sailing::WaterRide(D.State, D.Up) > 0.0)
		{
			double H = 0.0, Vz = 0.0, SlopeN = 0.0, SlopeE = 0.0;
			const double Reach = 1.0 - FMath::SmoothStep(300.0, 600.0, double(D.DistanceM));
			if (Reach > 0.0) GM->GetWaves().Sample(D.North, D.East, SeaTime, H, Vz, SlopeN, SlopeE);
			Sailing::FloatOnWater(D, Reach * H, Reach * SlopeN, Reach * SlopeE, ClockTime);
		}
		const Sailing::FBirdLook& L = Looks.IsValidIndex(D.Bird) ? Looks[D.Bird] : Sailing::FBirdLook();
		const FVector At(D.North * 100.0, D.East * 100.0, D.Up * 100.0);
		// Far birds drawn bigger than life by the screen's coarse pixels (Sailing::BirdSeenScale; none close by), so a gull
		// 500 m off reads as a bird and not a speck; bodies and quads alike, so a bird keeps its size as it turns into a body.
		const double SizeM = D.SizeM * SizeScale * Sailing::BirdSeenScale(D.DistanceM, PixelAngle);
		const int32 S = int32(D.Style);
		// A body: within the near and mid budgets, with a mesh for its style, and big enough on screen for its wings to show.
		const bool bBody = D.bBody && StyleIsms.IsValidIndex(S) && StyleIsms[S] && BodySlots[S].Now.Num() < StylePool[S] - Markers &&
			SizeM >= BodyMinPixels * PixelAngle * FMath::Max(double(D.DistanceM), 1.0);
		if (D.bInView)
		{
			// (Draw is in view first, nearest first: the first one on screen is the nearest.)
			if (DrawnInView++ == 0 && Table.Birds.size() > size_t(D.Bird))
			{
				const FVector Rel = At - CameraMapCm;
				NearestInView = FString::Printf(TEXT("%s %.0f m bearing %.0f elevation %.1f deg"), UTF8_TO_TCHAR(Table.Birds[D.Bird].Id.c_str()),
					D.DistanceM, FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(Rel.Y, Rel.X)) + 360.0, 360.0),
					FMath::RadiansToDegrees(FMath::Atan2(Rel.Z, Rel.Size2D())));
			}
		}
		if (bBody)
		{
			FBirdPool::FBird& B = BodySlots[S].Now.AddDefaulted_GetRef();
			B.Key = D.Key;
			B.Xf = BodyTransform(At, D.HeadingRad, D.PitchRad, D.BankRad, SizeM);
			float* Body = B.Data;
			Body[0] = D.WingPhase;
			Body[1] = D.WingAmp;
			Body[2] = D.Fold;
			Body[3] = D.Fade;
			Body[4] = L.Upper[0]; Body[5] = L.Upper[1]; Body[6] = L.Upper[2];
			Body[7] = L.Under[0]; Body[8] = L.Under[1]; Body[9] = L.Under[2];
			Body[10] = L.Tips;
			continue;
		}
		if (FarSlots.Now.Num() >= FarPool - Markers) continue;
		FBirdPool::FBird& Q = FarSlots.Now.AddDefaulted_GetRef();
		Q.Key = D.Key;
		double SpanScale = 1.0, Cover = 1.0, Widen = 1.0;
		Q.Xf = FarQuad(At, CameraMapCm, D.HeadingRad, D.BankRad, SizeM, PixelAngle, SpanScale, Cover, &Widen);
		if (DebugSize > 0.0) Cover = 1.0;
		// The side the camera sees: from below the underside, from above the back.
		const float Below = float(FMath::Clamp(0.5 + (D.Up - CameraMapCm.Z / 100.0) / FMath::Max(double(D.DistanceM) * 0.1, 1.0), 0.0, 1.0));
		float Dihedral = 0.f, Crank = 0.f;
		WildlifeActorLocal::WingShape(D.Style, Dihedral, Crank);
		float* Data = Q.Data;
		Data[0] = D.WingPhase;
		Data[1] = D.WingAmp;
		Data[2] = D.Fold;
		Data[3] = float(D.Fade * Cover);
		Data[4] = L.Tips;
		for (int32 C = 0; C < 3; ++C) Data[5 + C] = FMath::Lerp(L.Upper[C], L.Under[C], Below);
		Data[8] = Below;
		Data[9] = Dihedral;
		Data[10] = Crank;
		Data[11] = float(SpanScale);
		Data[12] = float(Widen);
	}
	DrawnQuads = FarSlots.Now.Num();
	DrawnBodies = 0;
	for (const FBirdPool& P : BodySlots) DrawnBodies += P.Now.Num();

	// Each pool's birds onto their instances (FBirdPool): a bird the pool drew last frame keeps its instance, a new one takes
	// the lowest free, the rest wait parked. Prev is what an instance held the frame before when it still holds the same
	// bird, else its own transform (a jump: a new bird, a bird gone, or the render's origin moved), so the renderer's
	// motion vectors are the birds' own motion and nothing streaks across the screen from a jump.
	const FVector RenderOrigin = SailingFrame::OriginCm(GetWorld());
	const bool bOriginMoved = bParkedSent && !RenderOrigin.Equals(ParkedOriginCm);
	TArray<int32> Slots;
	TArray<bool> Taken;
	// A body's wings likewise: PrevWing (MidPrevWing) gets its wing phase, amplitude and fold the frame before, or this
	// frame's on a jump, for M_BirdMid's previous-frame wing beat. (The quads send no previous transforms: MakeIsm.)
	auto Place = [&](FBirdPool& P, UInstancedStaticMeshComponent* Ism, int32 Pool, int32 Floats, int32 PrevWing, TArray<FTransform>& Xf, TArray<FTransform>& Prev)
	{
		Xf.Init(Parked, Pool);
		Prev.Init(Parked, Pool);
		P.Holder.SetNumZeroed(Pool);
		P.Last.SetNum(Pool);
		P.LastWing.SetNumZeroed(Pool);
		Taken.Init(false, Pool);
		Slots.SetNumUninitialized(P.Now.Num());
		for (int32 I = 0; I < P.Now.Num(); ++I)
		{
			const int32* Was = P.SlotOf.Find(P.Now[I].Key);
			Slots[I] = (Was && *Was < Pool - Markers) ? *Was : INDEX_NONE;
			if (Slots[I] != INDEX_NONE) Taken[Slots[I]] = true;
		}
		// (The budget above keeps a pool's birds within Pool - Markers, so a free one is always below that.)
		P.SlotOf.Reset();
		int32 Free = 0, Used = 0;
		for (int32 I = 0; I < P.Now.Num(); ++I)
		{
			if (Slots[I] == INDEX_NONE)
			{
				while (Taken[Free]) ++Free;
				Slots[I] = Free;
				Taken[Free] = true;
			}
			const int32 K = Slots[I];
			FBirdPool::FBird& B = P.Now[I];
			const bool bHeld = P.Holder[K] == B.Key && !bOriginMoved;
			Xf[K] = B.Xf;
			Prev[K] = bHeld ? P.Last[K] : B.Xf;
			if (PrevWing >= 0)
			{
				for (int32 C = 0; C < 3; ++C) B.Data[PrevWing + C] = bHeld ? P.LastWing[K][C] : B.Data[C];
			}
			P.LastWing[K] = FVector3f(B.Data[0], B.Data[1], B.Data[2]);
			Ism->SetCustomData(K, MakeArrayView(B.Data, Floats), false);
			P.SlotOf.Add(B.Key, K);
			Used = FMath::Max(Used, K + 1);
		}
		for (int32 K = 0; K < Pool; ++K) P.Holder[K] = 0;
		for (int32 I = 0; I < P.Now.Num(); ++I) P.Holder[Slots[I]] = P.Now[I].Key;
		return Used;
	};
	TArray<FTransform> FarXf, FarPrev;
	const int32 QuadsUsed = Place(FarSlots, FarIsm, FarPool, FarFloats, INDEX_NONE, FarXf, FarPrev);
	TArray<TArray<FTransform>> BodyXf, BodyPrev;
	BodyXf.SetNum(StyleIsms.Num());
	BodyPrev.SetNum(StyleIsms.Num());
	TArray<int32> BodiesUsed;
	BodiesUsed.Init(0, StyleIsms.Num());
	for (int32 S = 0; S < StyleIsms.Num(); ++S)
	{
		if (StyleIsms[S]) BodiesUsed[S] = Place(BodySlots[S], StyleIsms[S], StylePool[S], MidFloats, MidPrevWing, BodyXf[S], BodyPrev[S]);
	}

	// Wildlife Phase 2b (docs/wildlife-2b): the water life's bodies (WaterLife.Draw(): within the tier's budget, in view and
	// nearest first), each in its mesh's pool and held to its body's Key as the birds are, on the waves as drawn within
	// 600 m (as the birds on the water). A fin's mesh is scaled to the fin, the rest to the animal (a ray's to its width).
	WaterSlots.SetNum(WaterIsms.Num());
	for (FBirdPool& P : WaterSlots) P.Now.Reset();
	DrawnWaterBodies = 0;
	if (bWaterLife)
	{
		for (const Sailing::FWaterLifeDraw& D : WaterLife.Draw())
		{
			const int32 A = D.Animal;
			const EWaterMesh Mesh = WaterMeshFor(D.Shape, WaterIsRay.IsValidIndex(A) && WaterIsRay[A] != 0, WaterTallFin.IsValidIndex(A) && WaterTallFin[A] != 0);
			const int32 M = int32(Mesh);
			if (!WaterIsms.IsValidIndex(M) || !WaterIsms[M] || WaterSlots[M].Now.Num() >= WaterPool - Markers) continue;
			double H = 0.0, Vz = 0.0, SlopeN = 0.0, SlopeE = 0.0;
			const double Reach = 1.0 - FMath::SmoothStep(300.0, 600.0, double(D.DistanceM));
			if (GM && Reach > 0.0) GM->GetWaves().Sample(D.North, D.East, SeaTime, H, Vz, SlopeN, SlopeE);
			const bool bFin = Mesh == EWaterMesh::Fin || Mesh == EWaterMesh::FinTall;
			const double ScaleM = (bFin && WaterFinM.IsValidIndex(A) ? double(WaterFinM[A]) : double(D.SizeM)) * SizeScale;
			const FWaterLook L = WaterLooks.IsValidIndex(A) ? WaterLooks[A] : FWaterLook();
			FBirdPool::FBird& B = WaterSlots[M].Now.AddDefaulted_GetRef();
			B.Key = D.Key;
			B.Xf = WaterBodyTransform(D, Reach * H * 100.0, ScaleM);
			B.Data[0] = D.Flex;
			B.Data[1] = 1.f;
			B.Data[2] = L.Wet;
			for (int32 C = 0; C < 3; ++C) { B.Data[3 + C] = L.Back[C]; B.Data[6 + C] = L.Belly[C]; }
		}
	}
	TArray<TArray<FTransform>> WaterXf, WaterPrevXf;
	WaterXf.SetNum(WaterIsms.Num());
	WaterPrevXf.SetNum(WaterIsms.Num());
	TArray<int32> WaterUsed;
	WaterUsed.Init(0, WaterIsms.Num());
	for (int32 M = 0; M < WaterIsms.Num(); ++M)
	{
		if (!WaterIsms[M]) continue;
		WaterUsed[M] = Place(WaterSlots[M], WaterIsms[M], WaterPool, WaterFloats, WaterPrev, WaterXf[M], WaterPrevXf[M]);
		DrawnWaterBodies += WaterSlots[M].Now.Num();
	}

	// -SailingDebugBirds: a few birds pinned in the view whatever the flocks do, dark backs and pale undersides, each about
	// 3.5 deg across: quads 30, 60 and 120 m ahead 3 deg over the horizon (12 deg apart), a body each 40, 80 and 160 m
	// ahead just over it (above the camera's height, so over the water). They follow the camera: sent as jumps.
	MarkerQuad = -1;
	if (Markers > 0 && Cam)
	{
		const FRotator View = Cam->GetCameraRotation();
		const int32 BodyStyle = StyleIsms.IndexOfByPredicate([](const TObjectPtr<UInstancedStaticMeshComponent>& C) { return C != nullptr; });
		for (int32 K = 0; K < Markers; ++K)
		{
			const double Ahead = 30.0 * double(1 << K);
			const FVector QuadDir = FRotator(3.0, View.Yaw + 12.0 * (K - 1), 0.0).Vector();
			const FVector QuadAt = CameraMapCm + QuadDir * Ahead * 100.0;
			double SpanScale = 1.0, Cover = 1.0, Widen = 1.0;
			const int32 Q = FarPool - Markers + K;
			FarXf[Q] = FarPrev[Q] = FarQuad(QuadAt, CameraMapCm, FMath::DegreesToRadians(View.Yaw), 0.0, 0.06 * Ahead, PixelAngle, SpanScale, Cover, &Widen);
			const float Marker[FarFloats] = { 0.f, 0.f, 0.f, 1.f, 0.5f, 0.05f, 0.05f, 0.05f, 0.f, 0.12f, 0.35f, float(SpanScale), float(Widen) };
			FarIsm->SetCustomData(Q, MakeArrayView(Marker, FarFloats), false);
			if (K == 0) MarkerQuad = Q;
			if (BodyStyle == INDEX_NONE) continue;
			const double BodyAhead = 40.0 * double(1 << K);
			const FVector BodyAt = CameraMapCm + FRotator(0.5, View.Yaw + 12.0 * K - 6.0, 0.0).Vector() * BodyAhead * 100.0;
			const int32 B = StylePool[BodyStyle] - Markers + K;
			BodyXf[BodyStyle][B] = BodyPrev[BodyStyle][B] = BodyTransform(BodyAt, FMath::DegreesToRadians(View.Yaw + 30.0), 0.0, 0.2, 0.06 * BodyAhead);
			const float Look[MidFloats] = { 0.25f, 1.f, 0.f, 1.f, 0.05f, 0.05f, 0.05f, 0.85f, 0.85f, 0.85f, 0.f, 0.25f, 1.f, 0.f };
			StyleIsms[BodyStyle]->SetCustomData(B, MakeArrayView(Look, MidFloats), false);
		}
	}

	// Into the render's world (its origin follows the boat on a streamed world), and sent: only the instances held this
	// frame or the last (a style with no body either frame is left alone), every parked one again once the camera has
	// moved 500 m or the origin has. Sending every instance of every pool each frame cost up to 0.85 ms of game thread on
	// the PC at Ultra (Nov 26, 540 quads on the lake), the logic only 0.04 to 0.25 of it.
	const bool bFullSend = Markers > 0 || !bParkedSent || FVector::Dist(CameraMapCm, ParkedAtCm) > 50000.0 || !RenderOrigin.Equals(ParkedOriginCm);
	if (bFullSend)
	{
		bParkedSent = true;
		ParkedAtCm = CameraMapCm;
		ParkedOriginCm = RenderOrigin;
	}
	auto Send = [this, bFullSend](UInstancedStaticMeshComponent* Target, FBirdPool& P, TArray<FTransform>& Out, TArray<FTransform>* Prev, int32 UsedNow)
	{
		const int32 Count = bFullSend ? Out.Num() : FMath::Min(Out.Num(), FMath::Max(UsedNow, P.Sent));
		P.Sent = UsedNow;
		P.Last = Out;
		if (Count <= 0) return;
		Out.SetNum(Count, EAllowShrinking::No);
		if (!Prev)
		{
			Target->BatchUpdateInstancesTransforms(0, SailingFrame::ToWorldTransforms(GetWorld(), Out), true, true, true);
			return;
		}
		Prev->SetNum(Count, EAllowShrinking::No);
		// (bTeleport is only the physics' here: the motion vectors come from the previous transforms alone, UE 5.8)
		Target->BatchUpdateInstancesTransforms(0, SailingFrame::ToWorldTransforms(GetWorld(), Out),
			SailingFrame::ToWorldTransforms(GetWorld(), *Prev), true, true, false);
	};
	Send(FarIsm, FarSlots, FarXf, nullptr, QuadsUsed);
	for (int32 S = 0; S < StyleIsms.Num(); ++S)
	{
		if (StyleIsms[S]) Send(StyleIsms[S], BodySlots[S], BodyXf[S], &BodyPrev[S], BodiesUsed[S]);
	}
	for (int32 M = 0; M < WaterIsms.Num(); ++M)
	{
		if (WaterIsms[M]) Send(WaterIsms[M], WaterSlots[M], WaterXf[M], &WaterPrevXf[M], WaterUsed[M]);
	}
}

FString AWildlifeActor::DebugState(const FVector& CameraMapCm) const
{
	// Where the components and a pinned bird are, as the engine holds them (map metres), and what they draw with.
	auto InMap = [this](const FVector& WorldCm) { const FVector P = SailingFrame::ToMapCm(GetWorld(), WorldCm) / 100.0; return FString::Printf(TEXT("%.0f, %.0f, %.1f"), P.X, P.Y, P.Z); };
	auto Describe = [&InMap](const UInstancedStaticMeshComponent* C)
	{
		if (!C) return FString(TEXT("none"));
		const UMaterialInterface* M = C->GetMaterial(0);
		// (The mesh's own half size, cm: a body is built 100 cm across, so about 50 x 50 x 10.)
		const FVector Mesh = C->GetStaticMesh() ? FVector(C->GetStaticMesh()->GetBounds().BoxExtent) : FVector::ZeroVector;
		return FString::Printf(TEXT("%s: %d instances, %s%s, bounds at %s m half %.0f x %.0f x %.0f m, mesh half %.1f x %.1f x %.1f cm, %s"), *C->GetName(),
			C->GetInstanceCount(), C->IsRegistered() ? TEXT("registered") : TEXT("NOT registered"), C->IsVisible() ? TEXT(" visible") : TEXT(" HIDDEN"),
			*InMap(C->Bounds.Origin), C->Bounds.BoxExtent.X / 100.0, C->Bounds.BoxExtent.Y / 100.0, C->Bounds.BoxExtent.Z / 100.0, Mesh.X, Mesh.Y, Mesh.Z,
			M ? *M->GetName() : TEXT("no material"));
	};
	FString Out = FString::Printf(TEXT("camera at %s m; %s"), *InMap(SailingFrame::FromMapCm(GetWorld(), CameraMapCm)), *Describe(FarIsm));
	FTransform Xf;
	if (FarIsm && MarkerQuad >= 0 && FarIsm->GetInstanceTransform(MarkerQuad, Xf, true))
	{
		Out += FString::Printf(TEXT("; pinned quad at %s m scale %.2f x %.2f"), *InMap(Xf.GetLocation()), Xf.GetScale3D().X, Xf.GetScale3D().Y);
	}
	for (const TObjectPtr<UInstancedStaticMeshComponent>& C : StyleIsms)
	{
		if (C) { Out += TEXT("; ") + Describe(C); break; }
	}
	return Out;
}

void AWildlifeActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!GM || !Cam || !Map) return;
	const FVector CameraWorld = Cam->GetCameraLocation();
	const FVector CameraMap = SailingFrame::ToMapCm(GetWorld(), CameraWorld);
	const double N = CameraMap.X / 100.0, E = CameraMap.Y / 100.0;

	// A new habitat map when the camera has gone 1.5 km from this one's centre or the tide has moved 0.3 m (on a worker;
	// the old map serves meanwhile, and its window still covers the far band).
	if (bMapBuilding && PendingMap.IsReady())
	{
		Map = PendingMap.Get();
		PendingMap = TFuture<std::shared_ptr<const Sailing::FWildlifeHabitatMap>>();
		bMapBuilding = false;
	}
	// A streamed world's tiles round the start may still be arriving when the first map is built: once more at 5 s.
	const bool bSecond = !bSecondMap && GM->GetLake().bStreamed && GetWorld()->GetTimeSeconds() > 5.0;
	if (!bMapBuilding && (bSecond || FMath::Max(FMath::Abs(N - Map->CenterNorth()), FMath::Abs(E - Map->CenterEast())) > RebuildM
		|| FMath::Abs(GM->GetTideHeight() - MapTide) > 0.3))
	{
		bSecondMap |= bSecond;
		StartMapBuild(N, E, false);
	}

	// docs/water-touches/: jumps by a quay or a bank land in the water by the terrain itself (the map's 50 m cells put 5 to
	// 10% of the Vieux-Port's mullet splashes on the quays): a copy of the terrain round the camera, as BuildWorld's.
	if (bWaterLife && Map.get() != WaterHeightMap)
	{
		const FLakeData& Lake = GM->GetLake();
		auto Terrain = std::make_shared<const Sailing::FLakeTerrain>(Lake.bStreamed ? Lake.Terrain.WindowAround(N, E, MapHalfM + 500.0) : Lake.Terrain);
		const double Tide = GM->GetTideHeight();
		WaterLife.SetHeightAt([Terrain, Tide](double North, double East) { return Terrain->HeightAt(North, East) - Tide; });
		WaterHeightMap = Map.get();
	}
	// On the sim clock: held (photo mode) the birds hold too.
	const double Now = GM->GetSimTime();
	const double Dt = LastSimTime < 0.0 ? 0.0 : FMath::Clamp(Now - LastSimTime, 0.0, 0.25);
	LastSimTime = Now;
	Sailing::FBirdObservers Obs;
	GatherObservers(CameraMap, Obs, Dt);
	const double T0 = FPlatformTime::Seconds();
	const Sailing::FWildlifeConditions Cond = Conditions(CameraMap);
	// docs/water-touches/ (wildlife Phase 2b's wiring): boils draw the birds (before their update), the birds' plunges and
	// landings become the water's splashes and rings (after it, before the water life's own update).
	if (bWaterLife) Flocks.SetFeedingSpots(WaterLife.Feeds());
	Flocks.SetWaterLevel(GM->GetTideHeight());
	Flocks.Update(Dt, Cond, Obs, *Map);
	if (bWaterLife)
	{
		WaterLife.AddBirdSplashes(Flocks.Splashes());
		WaterLife.Update(Dt, Cond, Obs, *Map);
	}
	{
		if (!WaterActor.IsValid())
		{
			TActorIterator<AWaterSurface> It(GetWorld());
			if (It) WaterActor = *It;
		}
		if (AWaterSurface* Water = WaterActor.Get())
		{
			if (bWaterLife) Water->SetWaterTouches(WaterLife.Splashes(), WaterLife.Rings());
			else
			{
				// Without the water life the birds' splashes still mark the water (no rings: those come from FWaterLife).
				std::vector<Sailing::FWaterSplash> Birds;
				for (const Sailing::FBirdSplash& B : Flocks.Splashes())
				{
					Sailing::FWaterSplash S;
					S.North = B.North; S.East = B.East; S.SizeM = B.SizeM;
					S.Kind = B.bPlunge ? Sailing::ESplashKind::Plunge : Sailing::ESplashKind::Landing;
					S.Strength = B.bPlunge ? 1.f : 0.4f;
					Birds.push_back(S);
				}
				Water->SetWaterTouches(Birds, std::vector<Sailing::FWaterRing>());
			}
		}
	}
	const double UpdateMs = (FPlatformTime::Seconds() - T0) * 1000.0;
	DrawBirds(CameraMap);
	if (!bRaftsLogged && !Flocks.PlacedRafts().empty() && Flocks.PlacedRafts()[0].State != 0)
	{
		bRaftsLogged = true;
		for (const Sailing::FBirdFlocks::FRaftPlace& R : Flocks.PlacedRafts())
		{
			const FString Id = UTF8_TO_TCHAR(Table.Birds[size_t(R.Bird)].Id.c_str());
			if (R.State > 0) SAIL_LOG(Display, TEXT("Wildlife: placed a raft of %s at %.0f, %.0f (stays until a boat flushes it)"), *Id, R.North, R.East);
			else SAIL_LOG(Warning, TEXT("Wildlife: no raft of %s at %.0f, %.0f: it can't sit there (land, or too deep for a wader)"), *Id, R.North, R.East);
		}
	}
	if (GetWorld()->GetTimeSeconds() > NextLog)
	{
		NextLog = GetWorld()->GetTimeSeconds() + 10.0;
		const Sailing::FBirdFlocks::FStats& St = Flocks.Stats();
		UE_LOG(LogSailing, Log, TEXT("Wildlife: %d flocks, %d birds (%d resting), drawn %d quads %d bodies %d water bodies, %d in view (nearest %s), %d flushes, update %.3f ms"),
			St.Flocks, St.Birds, St.Resting, DrawnQuads, DrawnBodies, DrawnWaterBodies, DrawnInView, NearestInView.IsEmpty() ? TEXT("none") : *NearestInView,
			St.Flushes, UpdateMs);
		if (DebugSize > 0.0 || bPlainDebug) UE_LOG(LogSailing, Log, TEXT("Wildlife debug: %s"), *DebugState(CameraMap));
	}
}
