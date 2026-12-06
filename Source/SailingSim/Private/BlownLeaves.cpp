// Wet world (docs/wet-world/, storm plan item 4): the land wets in the rain and dries after it, and in a gale leaves torn off
// the trees on the shore fly downwind over the water. ASailingEnvironment's part; the plain logic is Sailing::FGroundWetness
// and Sailing::FBlownLeaf (SailingPhysics/Public/WetWorld.h), the look is in make_materials.py (wet_world.py's text).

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

namespace
{
	/** The most leaves in the air and afloat at once, by tier (none on Low; High has Medium's count for the storm budget,
	 *  Dec 5), or -SailingLeafBudget=<n> for measuring. */
	int32 WetWorldLeafBudget()
	{
		int32 Forced = -1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingLeafBudget="), Forced) && Forced >= 0) return FMath::Min(Forced, 1000);
		switch (USailingSettings::Get()->Quality)
		{
		case ESailingQuality::Low: return 0;
		// None on Medium and High: 5 to 8 cm leaves are a pixel or two from the water, and 60 never showed in the Dec 6 eye
		// check (storm research: a cost with no look). Ultra keeps them for close shore views.
		case ESailingQuality::Medium: return 0;
		case ESailingQuality::High: return 0;
		default: return 250;
		}
	}

	/** Puddles on the ground and the docks: Ultra only for the storm budget (Dec 5), or -SailingPuddles=0|1. */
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
	for (const Sailing::FBlownLeaf& L : BlownLeaves) N += L.bAlive ? 1 : 0;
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
	const int32 Budget = NoLeavesArg.Get() ? 0 : WetWorldLeafBudget();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (Budget <= 0 || !GM || !GM->GetLake().IsLoaded()) return;
	const double WindMs = AirMs.Size();
	const double Share = Sailing::BlownLeafShare(WindMs);
	if (Share <= 0.0 && GetBlownLeafCount() == 0) return;   // nothing to fly and nothing flying: costs nothing on a fair day
	if (!BlownLeafMesh)
	{
		if (bLeavesTried) return;
		bLeavesTried = true;
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/World/M_BlownLeaf.M_BlownLeaf"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Plane || !Mat)
		{
			SAIL_LOG(Display, TEXT("Blown leaves: off (%s missing: run make_materials.py)"), Mat ? TEXT("the engine's plane") : TEXT("M_BlownLeaf"));
			return;
		}
		BlownLeafMesh = NewObject<UInstancedStaticMeshComponent>(this);
		BlownLeafMesh->SetupAttachment(GetRootComponent());
		BlownLeafMesh->SetStaticMesh(Plane);
		BlownLeafMesh->SetMaterial(0, Mat);
		BlownLeafMesh->SetMobility(EComponentMobility::Movable);
		BlownLeafMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BlownLeafMesh->SetCastShadow(false);
		BlownLeafMesh->bAffectDistanceFieldLighting = false;
		BlownLeafMesh->bAffectDynamicIndirectLighting = false;
		BlownLeafMesh->bVisibleInRayTracing = false;
		BlownLeafMesh->SetCanEverAffectNavigation(false);
		BlownLeafMesh->SetNumCustomDataFloats(1);
		BlownLeafMesh->RegisterComponent();
		BlownLeaves.SetNum(Budget);
		// Every slot exists from the start (the instance count never changes, so the ISM is never re-added to the scene); a
		// waiting leaf sits at the camera at zero scale (parked far away it would drag the bounds under the lake: rain-deck).
		TArray<FTransform> Init;
		Init.Init(FTransform(FQuat::Identity, CamPos, FVector::ZeroVector), Budget);
		BlownLeafMesh->AddInstances(Init, false, true);
		for (int32 I = 0; I < Budget; ++I) BlownLeafMesh->SetCustomDataValue(I, 0, LeafRng.FRandRange(0.15f, 1.f), false);
		SAIL_LOG(Display, TEXT("Blown leaves: %d slots"), Budget);
	}
	const Sailing::FLakeTerrain& T = GM->GetLake().Terrain;
	const double Water = GM->GetLake().IsTidal() ? GM->GetTideHeight() : 0.0;
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamPos);
	const double Now = GM->GetSimTime();
	// Spawn: leaves a second at full gale, about a leaf's life in the air shared out (the budget fills in ~8 s), torn off
	// the trees and the bank upwind of the camera, from where there is land within 120 m upwind.
	const FVector2D Down = WindMs > 0.1 ? AirMs / WindMs : FVector2D(1.0, 0.0);
	const FVector2D Across(-Down.Y, Down.X);
	LeafSpawnDebt = FMath::Min(LeafSpawnDebt + SimDt * Share * Budget / 8.0, double(Budget));
	for (Sailing::FBlownLeaf& L : BlownLeaves)
	{
		if (LeafSpawnDebt < 1.0) break;
		if (L.bAlive) continue;
		LeafSpawnDebt -= 1.0;
		for (int32 Try = 0; Try < 4; ++Try)
		{
			const FVector2D P = Cam - Down * LeafRng.FRandRange(8.f, 120.f) + Across * LeafRng.FRandRange(-45.f, 45.f);
			const double Ground = T.HeightAt(P.X, P.Y);
			if (Ground < Water + 0.2) continue;
			const double Canopy = T.CanopyAt(P.X, P.Y);
			L = Sailing::FBlownLeaf();
			L.bAlive = true;
			L.Pos[0] = P.X; L.Pos[1] = P.Y;
			L.Pos[2] = Ground + (Canopy > 0.5 ? LeafRng.FRandRange(2.f, FMath::Max(3.f, float(Canopy) * 0.8f)) : LeafRng.FRandRange(0.2f, 1.5f));
			for (int32 A = 0; A < 3; ++A) { L.Spin[A] = LeafRng.FRandRange(0.f, 6.28f); L.SpinRate[A] = LeafRng.FRandRange(-9.f, 9.f); }
			L.Age = LeafRng.FRandRange(0.f, 3.f);   // decorrelates the updraught phases
			break;
		}
	}
	// Fly: the camera's air for every leaf (they live within ~150 m of it), each in its own gusts.
	const AWaterSurface* WaterSurface = nullptr;
	for (TActorIterator<AWaterSurface> It(GetWorld()); It; ++It) { WaterSurface = *It; break; }
	const double WaterWorldZ = WaterSurface ? WaterSurface->GetActorLocation().Z : 0.0;
	// -SailingDebugLeaves draws every leaf four times its size (to find them in an eye check) and logs the count.
	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugLeaves"));
	const float DebugScale = DebugArg.Get() ? 4.f : 1.f;
	TArray<FTransform> Xf;
	Xf.Reserve(BlownLeaves.Num());
	int32 Alive = 0;
	for (int32 I = 0; I < BlownLeaves.Num(); ++I)
	{
		Sailing::FBlownLeaf& L = BlownLeaves[I];
		if (L.bAlive)
		{
			const double Gust = 1.0 + 0.25 * FMath::Sin(Now * 1.7 + I * 2.399) + 0.1 * FMath::Sin(Now * 4.3 + I * 0.7);
			const double Air[2] = { AirMs.X * Gust, AirMs.Y * Gust };
			const double Ground = T.HeightAt(L.Pos[0], L.Pos[1]);
			L.Step(SimDt, Air, WindMs, FMath::Max(Ground, Water), Ground < Water);
			// Out of sight behind the camera or far downwind: free the slot.
			if (FVector2D(L.Pos[0] - Cam.X, L.Pos[1] - Cam.Y).SizeSquared() > 250.0 * 250.0) L.bAlive = false;
		}
		const double S = L.Scale();
		if (S <= 0.0)
		{
			Xf.Add(FTransform(FQuat::Identity, CamPos, FVector::ZeroVector));
			continue;
		}
		++Alive;
		FVector W = SailingFrame::ToWorld(GetWorld(), L.Pos[0], L.Pos[1], 0.0);
		W.Z = WaterWorldZ + (L.Pos[2] - Water) * 100.0 + (L.OnWater >= 0.0 ? 1.0 : 0.0);
		const FQuat Q = FQuat(FRotator(FMath::RadiansToDegrees(L.Spin[0]), FMath::RadiansToDegrees(L.Spin[1]), FMath::RadiansToDegrees(L.Spin[2])));
		const float Size = (0.05f + 0.03f * float((I * 37) % 11) / 10.f) * DebugScale;   // the plane is 1 m: 5 to 8 cm leaves
		Xf.Add(FTransform(Q, W, FVector(Size * S, Size * 0.7f * S, 1.f)));
	}
	BlownLeafMesh->BatchUpdateInstancesTransforms(0, Xf, true, true, false);
	if (DebugArg.Get() && GFrameCounter % 120 == 0)
	{
		SAIL_LOG(Display, TEXT("Blown leaves: %d of %d flying, wind %.1f m/s, share %.2f"), Alive, BlownLeaves.Num(), WindMs, Share);
	}
}
