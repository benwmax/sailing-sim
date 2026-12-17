// Wet world (docs/wet-world/, storm plan item 4): the land wets in the rain and dries after it, and a strong gust strips a
// burst of leaves off the trees upwind that streams past the camera (docs/wet-world/blown-leaves.md). ASailingEnvironment's
// part; the plain logic is Sailing::FGroundWetness, FLeafLook, FLeafPiece, LeafBurst (SailingPhysics/Public/WetWorld.h), the
// look is in make_materials.py (wet_world.py's text; build_blown_leaves).

#include "SailingEnvironment.h"
#include "BenchRunner.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "LakeData.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "ShorePlants.h"
#include "WaterSurface.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/**
	 * The blown leaves' numbers (Sailing::FLeafLook): 80 pieces of 24 cm on Medium, High and Ultra, none on Low (the storm
	 * thread's pick G4 from W939L4, Dec 12; -SailingNoBlownLeaves is the one-line cut). One argument for the
	 * ladder, -SailingLeafLook=<count>,<box m>,<height m>,<size cm>,<speed share>,<turns/s>,<min px>,<wind from>,<wind full>
	 * (any prefix, empty fields keep the default); -SailingLeafBudget=<n> is the count alone (the first design's switch).
	 * -SailingDebugLeaves: 80 pieces of 30 cm in flat magenta, a full burst in any weather, wrapped round the box (never
	 * spent), and a log line a second of how many are in the air and in view. Low has none.
	 */
	Sailing::FLeafLook BlownLeafLook(bool bDebug)
	{
		Sailing::FLeafLook L;
		int32 Budget = -1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingLeafBudget="), Budget) && Budget >= 0) L.Count = FMath::Min(Budget, 1000);
		FString Text;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingLeafLook="), Text, false)) L = Sailing::FLeafLook::Parse(TCHAR_TO_ANSI(*Text), L);
		if (bDebug)
		{
			if (L.Count <= 0) L.Count = 80;
			if (Text.IsEmpty()) L.SizeCm = 30.0;
		}
		if (USailingSettings::Get()->Quality == ESailingQuality::Low && !bDebug) L.Count = 0;
		return L;
	}

	/** Puddles on bare flat ground (docks and decks have none on any tier): Ultra only for the storm budget
	 *  (High cost 1 ms of Lumen on the club beach, Dec 12), or -SailingPuddles=0|1. */
	bool WetWorldPuddles()
	{
		int32 Forced = -1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingPuddles="), Forced) && Forced >= 0) return Forced != 0;
		return USailingSettings::Get()->Quality == ESailingQuality::Ultra;
	}

	FVector2D WetWorldCameraMap(const UWorld* World, FVector& OutCamPos)
	{
		OutCamPos = FVector::ZeroVector;
		if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0)) OutCamPos = Cam->GetCameraLocation();
		return SailingFrame::ToMap(World, OutCamPos);
	}
}

int32 ASailingEnvironment::GetBlownLeafCount() const
{
	int32 N = 0;
	for (const Sailing::FLeafPiece& L : LeafPieces) N += L.bAlive ? 1 : 0;
	return N;
}

void ASailingEnvironment::UpdateWetWorld(float SimDt, double WindMs)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !WorldCollection) return;
	FVector CamPos;
	const FVector2D CamMap = WetWorldCameraMap(GetWorld(), CamPos);
	const double Rain = GM->GetRainAt(CamMap.X, CamMap.Y);
	// Daylight dries: the sun's share, less under a storm's deck.
	const double Daylight = (1.0 - NightAmount) * (1.0 - 0.7 * FMath::Clamp(GM->GetWeatherState().CloudDarkness, 0.0, 1.0));
	GroundWet.Step(SimDt, Rain, WindMs, Daylight);
	FLinearColor Wet(float(GroundWet.Sheen), float(GroundWet.Wet), WetWorldPuddles() ? float(GroundWet.Soak) : 0.f, 0.f);
	// -SailingClassicWet: the land stays dry whatever the weather (compared stills); -SailingWet=<0..1> holds it at that
	// wetness (film, soaked and puddles alike) for stills of the wet look in fair weather.
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicWet"));
	float Forced = -1.f;
	if (ClassicArg.Get()) Wet = FLinearColor(0.f, 0.f, 0.f, 0.f);
	else if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWet="), Forced) && Forced >= 0.f)
	{
		const float F = FMath::Clamp(Forced, 0.f, 1.f);
		Wet = FLinearColor(F, F, WetWorldPuddles() ? F : 0.f, 0.f);
	}
	UKismetMaterialLibrary::SetVectorParameterValue(this, WorldCollection, TEXT("Wetness"), Wet);
	// -SailingStillPlants: reeds, grass and trees hold still (the plants keep their still materials too: ShorePlants.cpp).
	// -SailingDebugFlip: 2, which the trees read as "every crown fully flipped" (wet_world.TREE_FLIP; their sway stays 1x, the
	// reeds and grass bend twice as far): to judge the gusts' pale leaf undersides at a distance.
	static SailingArgs::FCachedFlag StillArg(TEXT("SailingStillPlants"));
	static SailingArgs::FCachedFlag FlipArg(TEXT("SailingDebugFlip"));
	UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("PlantWind"), StillArg.Get() ? 0.f : FlipArg.Get() ? 2.f : 1.f);
	// The gust waves' run (summed, never speed x time in the shader: see FGustTravel).
	GustRun.Step(SimDt, WindMs);
	UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("GustTravel"), float(GustRun.M));
	// How far the shore plants move (per tier, -SailingPlantWindRange=<m>): the material's fade follows it.
	UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("PlantWindRange"), SailingPlants::WindRangeM());
}

void ASailingEnvironment::UpdateBlownLeaves(const FVector& CamPos, float SimDt, const FVector2D& AirMs)
{
	static SailingArgs::FCachedFlag NoLeavesArg(TEXT("SailingNoBlownLeaves"));
	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugLeaves"));
	static SailingArgs::FCachedFlag EarlyArg(TEXT("SailingLeafEarly"));
	static uint32 LookGen = MAX_uint32;
	static float ForcedBurst = -1.f;
	const bool bDebug = DebugArg.Get();
	if (LookGen != SailingArgs::Generation())
	{
		LookGen = SailingArgs::Generation();
		LeafLook = BlownLeafLook(bDebug);
		if (NoLeavesArg.Get()) LeafLook.Count = 0;
		// -SailingLeafBurst=<0..1>: the burst held at that strength wherever the camera is (stills, the clip's ladder).
		ForcedBurst = -1.f;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingLeafBurst="), ForcedBurst);
		if (bDebug && ForcedBurst < 0.f) ForcedBurst = 1.f;
	}
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (LeafLook.Count <= 0 || !GM || !GM->GetLake().IsLoaded()) return;
	const Sailing::FLakeTerrain& T = GM->GetLake().Terrain;
	const double Water = GM->GetLake().IsTidal() ? GM->GetTideHeight() : 0.0;
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamPos);
	const double WindMs = AirMs.Size();
	const FVector2D Down = WindMs > 0.1 ? AirMs / WindMs : FVector2D(1.0, 0.0);
	const FVector2D Across(-Down.Y, Down.X);
	const double Half = 0.5 * LeafLook.BoxM;
	const double RealDt = FMath::Max(double(GetWorld()->GetDeltaSeconds()), 1e-3);

	// The trees upwind: the nearest crowns (canopy over 3 m on land) on a march upwind every half second, from the BOAT and
	// from the camera, each along five lines across the box, the nearer answer kept. From the boat so every camera agrees
	// (Dec 11, W939L: the chase capture camera logged no trees where the helm found them 10 m upwind); the box itself still
	// rides with the camera.
	LeafTreeAge += RealDt;
	if (LeafTreeAge >= 0.5)
	{
		LeafTreeAge = 0.0;
		LeafTreeDistM = 1e9;
		TArray<FVector2D, TInlineAllocator<2>> From;
		if (const APawn* Boat = UGameplayStatics::GetPlayerPawn(this, 0)) From.Add(SailingFrame::ToMap(GetWorld(), Boat->GetActorLocation()));
		From.Add(Cam);
		for (const FVector2D& O : From)
		{
			for (double D = 0.0; D <= LeafLook.TreeFarM && D < LeafTreeDistM; D += 10.0)
			{
				bool bFound = false;
				for (double S = -Half; S <= Half + 1e-6 && !bFound; S += 0.5 * Half)
				{
					const FVector2D P = O - Down * D + Across * S;
					bFound = T.HeightAt(P.X, P.Y) > Water + 0.3 && T.CanopyAt(P.X, P.Y) > 3.0;
				}
				if (bFound) { LeafTreeDistM = D; break; }
			}
		}
	}
	// The burst where pieces are born (the box's upwind face): the wind, the trees, the crowns' gust wave there.
	const FVector2D Face = Cam - Down * Half;
	const double Wave = Sailing::LeafGustWave(Face.X, Face.Y, Down.X, Down.Y, GustRun.M);
	LeafBurstNow = ForcedBurst >= 0.f ? FMath::Clamp(double(ForcedBurst), 0.0, 1.0) : Sailing::LeafBurst(WindMs, LeafTreeDistM, Wave, LeafLook);
	const int32 Alive0 = GetBlownLeafCount();
	if (LeafBurstNow <= 0.0 && Alive0 == 0)
	{
		// Nothing to fly and nothing flying: the instances are hidden and nothing else runs (a fair day, open water).
		if (BlownLeafMesh && bLeavesShown) { BlownLeafMesh->SetVisibility(false); bLeavesShown = false; }
		LeafSpawnDebt = 0.0;
		return;
	}
	if (!BlownLeafMesh)
	{
		if (bLeavesTried) return;
		bLeavesTried = true;
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		const TCHAR* MatPath = EarlyArg.Get() ? TEXT("/Game/World/M_BlownLeafEarly.M_BlownLeafEarly") : TEXT("/Game/World/M_BlownLeaf.M_BlownLeaf");
		UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, MatPath, nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Plane || !Mat)
		{
			SAIL_LOG(Display, TEXT("Blown leaves: off (%s missing: run make_materials.py)"), Mat ? TEXT("the engine's plane") : MatPath);
			return;
		}
		BlownLeafMesh = NewObject<UInstancedStaticMeshComponent>(this);
		BlownLeafMesh->SetupAttachment(GetRootComponent());
		BlownLeafMesh->SetStaticMesh(Plane);
		BlownLeafMid = UMaterialInstanceDynamic::Create(Mat, this);
		BlownLeafMesh->SetMaterial(0, BlownLeafMid ? static_cast<UMaterialInterface*>(BlownLeafMid) : Mat);
		if (BlownLeafMid)
		{
			BlownLeafMid->SetScalarParameterValue(TEXT("Debug"), bDebug ? 1.f : 0.f);
			// The shipped tones (W939L4 pick G4, Dec 12): matt leaves never brighter than a grey storm sky (the material's own
			// defaults, 0.035/0.30, glowed in the rain's light). Set here so no material rebuild was needed; the argument wins.
			BlownLeafMid->SetVectorParameterValue(TEXT("LeafDark"), FLinearColor(0.03f, 0.04f, 0.016f, 1.f));
			BlownLeafMid->SetVectorParameterValue(TEXT("LeafPale"), FLinearColor(0.07f, 0.085f, 0.055f, 1.f));
		}
		// -SailingLeafTones=<dark r,g,b,pale r,g,b>: the two faces' tones (in the rain's light: 1 is a white card in daylight).
		FString Tones;
		if (BlownLeafMid && FParse::Value(SailingArgs::Dev(), TEXT("SailingLeafTones="), Tones, false))
		{
			TArray<FString> V;
			Tones.ParseIntoArray(V, TEXT(","));
			if (V.Num() >= 6)
			{
				BlownLeafMid->SetVectorParameterValue(TEXT("LeafDark"), FLinearColor(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2]), 1.f));
				BlownLeafMid->SetVectorParameterValue(TEXT("LeafPale"), FLinearColor(FCString::Atof(*V[3]), FCString::Atof(*V[4]), FCString::Atof(*V[5]), 1.f));
			}
			else SAIL_LOG(Warning, TEXT("Blown leaves: -SailingLeafTones needs six numbers (dark r,g,b,pale r,g,b), got %d: tones left at the material's"), V.Num());
		}
		// The tones as the material instance holds them (proof an argument applied).
		FLinearColor DarkNow(0.f, 0.f, 0.f, 0.f), PaleNow(0.f, 0.f, 0.f, 0.f);
		if (BlownLeafMid)
		{
			BlownLeafMid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LeafDark")), DarkNow);
			BlownLeafMid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LeafPale")), PaleNow);
		}
		SAIL_LOG(Display, TEXT("Blown leaves: tones dark %.3f,%.3f,%.3f pale %.3f,%.3f,%.3f"), DarkNow.R, DarkNow.G, DarkNow.B, PaleNow.R, PaleNow.G, PaleNow.B);
		BlownLeafMesh->SetMobility(EComponentMobility::Movable);
		BlownLeafMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BlownLeafMesh->SetCastShadow(false);
		BlownLeafMesh->bAffectDistanceFieldLighting = false;
		BlownLeafMesh->bAffectDynamicIndirectLighting = false;
		BlownLeafMesh->bVisibleInRayTracing = false;
		BlownLeafMesh->SetCanEverAffectNavigation(false);
		BlownLeafMesh->SetNumCustomDataFloats(2);
		BlownLeafMesh->RegisterComponent();
		LeafPieces.SetNum(LeafLook.Count);
		// Every slot exists from the start (the instance count never changes, so the ISM is never re-added to the scene); a
		// waiting piece sits at the camera at zero scale (parked far away it would drag the bounds under the lake: rain-deck).
		TArray<FTransform> Init;
		Init.Init(FTransform(FQuat::Identity, CamPos, FVector::ZeroVector), LeafLook.Count);
		BlownLeafMesh->AddInstances(Init, false, true);
		bLeavesShown = true;
		LeafLastCam = CamPos;
		SAIL_LOG(Display, TEXT("Blown leaves: %d pieces of %.0f cm in a %.0f x %.0f m box, %s"), LeafLook.Count, LeafLook.SizeCm,
			LeafLook.BoxM, LeafLook.HeightM, EarlyArg.Get() ? TEXT("M_BlownLeafEarly") : TEXT("M_BlownLeaf (after motion blur)"));
	}
	if (!bLeavesShown) { BlownLeafMesh->SetVisibility(true); bLeavesShown = true; }

	// Heights: map metres for the pieces, the water actor's Z for drawing (as the old leaves and the drips do).
	const AWaterSurface* WaterSurface = nullptr;
	if (TActorIterator<AWaterSurface> It(GetWorld()); It) WaterSurface = *It;   // the first water surface, or none
	const double WaterWorldZ = WaterSurface ? WaterSurface->GetActorLocation().Z : 0.0;
	const double CamZ = Water + (CamPos.Z - WaterWorldZ) / 100.0;
	const double Floor = FMath::Max(Water + 0.3, CamZ - 0.5 * LeafLook.HeightM);
	const double Ceil = Floor + LeafLook.HeightM;
	const double Air[2] = { AirMs.X, AirMs.Y };

	auto Born = [&](Sailing::FLeafPiece& L, bool bAnywhere)
	{
		L = Sailing::FLeafPiece();
		L.bAlive = true;
		const double A = bAnywhere ? LeafRng.FRandRange(-Half, Half) : -Half;
		const FVector2D P = Cam + Down * A + Across * LeafRng.FRandRange(-Half, Half);
		L.Pos[0] = P.X; L.Pos[1] = P.Y;
		L.Pos[2] = LeafRng.FRandRange(float(Floor), float(Ceil));
		L.Vel[0] = LeafLook.SpeedShare * Air[0]; L.Vel[1] = LeafLook.SpeedShare * Air[1];
		L.Turn = LeafRng.FRandRange(0.f, 6.28f);
		L.TurnRate = 6.2831853 * LeafLook.TurnsPerS * LeafRng.FRandRange(0.67f, 1.33f) * (LeafRng.FRand() < 0.5f ? -1.0 : 1.0);
		L.Fall = LeafRng.FRandRange(1.f, 2.f);
		L.Flutter = LeafRng.FRandRange(0.f, 6.28f);
		L.Size = LeafRng.FRandRange(0.75f, 1.25f);
	};
	// Born on the upwind face at the burst's rate: the box's count crosses it once per transit at full burst. Debug fills
	// the whole box at once and never spends a piece (they wrap).
	const double Transit = LeafLook.BoxM / FMath::Max(LeafLook.SpeedShare * WindMs, 1.0);
	LeafSpawnDebt = FMath::Min(LeafSpawnDebt + SimDt * LeafBurstNow * LeafLook.Count / Transit, double(LeafLook.Count));
	for (Sailing::FLeafPiece& L : LeafPieces)
	{
		if (L.bAlive) continue;
		if (bDebug) { Born(L, true); continue; }
		if (LeafSpawnDebt < 1.0) break;
		LeafSpawnDebt -= 1.0;
		Born(L, Alive0 == 0 && LeafBurstNow > 0.5);   // a burst that starts on the camera fills the box, not only its face
	}

	// Fly, then draw: each piece faces the camera, stretched along its motion on screen by one frame's travel.
	const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0);
	double PixelRad = 0.0;
	double CosView = 0.0;
	FVector CamFwd = FVector::ForwardVector;
	if (PCM)
	{
		FVector2D VS(0.0, 0.0);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(VS);
		const double HalfFov = FMath::DegreesToRadians(0.5 * PCM->GetFOVAngle());
		if (VS.X > 1.0) PixelRad = 2.0 * FMath::Tan(HalfFov) / VS.X;
		CamFwd = PCM->GetCameraRotation().Vector();
		const double Aspect = VS.Y > 1.0 ? VS.X / VS.Y : 16.0 / 9.0;
		CosView = FMath::Cos(FMath::Atan(FMath::Tan(HalfFov) * FMath::Sqrt(1.0 + 1.0 / (Aspect * Aspect))));   // the frame's corner
	}
	const FVector CamVel = (CamPos - LeafLastCam) / RealDt;
	LeafLastCam = CamPos;
	TArray<FTransform> Xf;
	Xf.Reserve(LeafPieces.Num());
	int32 Alive = 0, InView = 0;
	for (int32 I = 0; I < LeafPieces.Num(); ++I)
	{
		Sailing::FLeafPiece& L = LeafPieces[I];
		if (L.bAlive)
		{
			L.Step(SimDt, Air, LeafLook.SpeedShare);
			const FVector2D Rel(L.Pos[0] - Cam.X, L.Pos[1] - Cam.Y);
			const double A = FVector2D::DotProduct(Rel, Down), S = FVector2D::DotProduct(Rel, Across);
			const bool bOut = FMath::Abs(A) > Half + 1.0 || FMath::Abs(S) > Half + 1.0;
			const double Ground = FMath::Max(T.HeightAt(L.Pos[0], L.Pos[1]), Water);
			if (bDebug && (bOut || L.Pos[2] < Floor))
			{
				// Wrapped round the box: out of one face, back in at the opposite one, at the same place along the other axis.
				const double A2 = FMath::Abs(A) > Half + 1.0 ? -FMath::Sign(A) * Half : A;
				const double S2 = FMath::Abs(S) > Half + 1.0 ? -FMath::Sign(S) * Half : S;
				const FVector2D P = Cam + Down * A2 + Across * S2;
				L.Pos[0] = P.X; L.Pos[1] = P.Y;
				if (L.Pos[2] < Floor) L.Pos[2] = Ceil;
			}
			else if (bOut || L.Pos[2] < Ground || L.Pos[2] > Ceil + 5.0) L.bAlive = false;
		}
		if (!L.bAlive)
		{
			Xf.Add(FTransform(FQuat::Identity, CamPos, FVector::ZeroVector));
			BlownLeafMesh->SetCustomDataValue(I, 1, 0.f, false);
			continue;
		}
		++Alive;
		FVector W = SailingFrame::ToWorld(GetWorld(), L.Pos[0], L.Pos[1], 0.0);
		W.Z = WaterWorldZ + (L.Pos[2] - Water) * 100.0;
		const FVector ToPiece = W - CamPos;
		const double Dist = ToPiece.Size() / 100.0;
		const FVector N = Dist > 1e-3 ? ToPiece / (Dist * 100.0) : CamFwd;
		double DrawM = 0.0, Fade = 0.0;
		Sailing::LeafDrawSize(L.Size * LeafLook.SizeCm / 100.0, Dist, PixelRad, LeafLook.MinPx, DrawM, Fade);
		if (FVector::DotProduct(N, CamFwd) > CosView && Fade > 0.05) ++InView;
		// Its motion across the view (cm/s): the piece's own (map and Unreal axes agree: X north, Y east) less the camera's.
		FVector V = FVector(L.Vel[0], L.Vel[1], L.Vel[2]) * 100.0 - CamVel;
		V -= FVector::DotProduct(V, N) * N;
		const double TravelM = V.Size() * RealDt / 100.0;
		FVector Along = V.SizeSquared() > 1.0 ? V.GetSafeNormal() : FVector::CrossProduct(N, FVector::UpVector).GetSafeNormal();
		if (Along.IsNearlyZero()) Along = FVector::RightVector;
		const FQuat Q = FRotationMatrix::MakeFromXZ(Along, -N).ToQuat();
		const double Len = DrawM + TravelM;
		const double Wid = DrawM * 0.55 * L.Width();
		Xf.Add(FTransform(Q, W, FVector(Len, Wid, 1.0)));   // the plane is 1 m
		BlownLeafMesh->SetCustomDataValue(I, 0, float(L.Pale()), false);
		// A dash a frame long dims by its stretch (the same light spread along it), never under half.
		BlownLeafMesh->SetCustomDataValue(I, 1, float(Fade * FMath::Max(0.5, DrawM / FMath::Max(Len, 1e-6))), false);
	}
	BlownLeafMesh->BatchUpdateInstancesTransforms(0, Xf, true, true, true);   // teleport: no velocities (the dash is the blur)
	LeafLogAge += RealDt;
	// -SailingLogLeaves: the same line a second without the debug look (counts and light in the real look's clips).
	static SailingArgs::FCachedFlag LogArg(TEXT("SailingLogLeaves"));
	if ((bDebug || LogArg.Get()) && LeafLogAge >= 1.0)
	{
		FLinearColor LeafLightNow(0.f, 0.f, 0.f, 0.f);
		if (BlownLeafMid) BlownLeafMid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LeafLight")), LeafLightNow);
		const float LeafLightG = LeafLightNow.G;
		LeafLogAge = 0.0;
		SAIL_LOG(Display, TEXT("Blown leaves: %d of %d in the air, %d in view, burst %.2f (wave %.2f), trees upwind %s, wind %.1f m/s, px %.2f mrad, light %.3f"),
			Alive, LeafPieces.Num(), InView, LeafBurstNow, Wave, LeafTreeDistM > 1e8 ? TEXT("none") : *FString::Printf(TEXT("%.0f m"), LeafTreeDistM),
			WindMs, PixelRad * 1000.0, LeafLightG);
	}
}
