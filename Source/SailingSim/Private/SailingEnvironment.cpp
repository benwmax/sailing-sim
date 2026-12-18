#include "SailingEnvironment.h"
#include "LightningComfort.h"
#include "RainV2.h"
#include "RainBlur.h"
#include "StormSky.h"
#include "StormUnderside.h"
#include "StormSunShadows.h"
#include "GroundDress.h"
#include "SoundCaptions.h"
#include "SailingAudio.h"
#include "SailingFrame.h"
#include "SailingProbeCopy.h"
#include "BenchRunner.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "SailboatPawn.h"
#include "Async/Async.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "LakeData.h"
#include "WaterSurface.h"
#include "WorldKit.h"
#include "TreePlacement.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Storm.h"
#include "Haze.h"
#include "Skyline.h"
#include "Misc/FileHelper.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "VisualPipeline.h"
#include "FilmMode.h"
#include "SailingSettings.h"
#include "Engine/SkyLight.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "HAL/IConsoleManager.h"
#include "RHIGPUReadback.h"
#include "TextureResource.h"
#include <atomic>
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

using namespace Sailing;

namespace
{
	constexpr float kCloudBaseKm = 1.4f;

	// docs/sky-churn/: the compiled cloud materials (CLOUD_VARIANTS and CACHE_VARIANTS in make_materials.py): M_CloudLayers
	// (churn and the textured underside), _Churn (churn only: main's sky on Medium and High before Dec 11) and _Plain (the
	// sky before the storm sky). A block compiled in but switched off at run time still costs the march its registers, so
	// a tier gets a material with only the code it uses.
	// Ultra uses full. Lower tiers keep churn unless -SailingUnderside=1 forces full
	// or -SailingUnderSwap=1 selects full during storms on Medium and High.
	enum class ESkyVariant : uint8 { Full, Churn, Plain };

	/** -SailingUnderside=<0|1>, or -1 when not given. */
	int32 UndersideArg()
	{
		int32 Under = -1;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingUnderside="), Under);
		return Under < 0 ? -1 : (Under != 0 ? 1 : 0);
	}

	/** -SailingUnderSwap=1: #923's churn-in-fair-weather swap on Medium and High (for the cost pair). */
	bool UnderSwapArg()
	{
		int32 Swap = 0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingUnderSwap="), Swap);
		return Swap != 0;
	}

	bool SkyVariantArg(ESkyVariant& Out)
	{
		FString Arg;
		if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyVariant="), Arg)) return false;
		if (Arg.Equals(TEXT("full"), ESearchCase::IgnoreCase)) { Out = ESkyVariant::Full; return true; }
		if (Arg.Equals(TEXT("churn"), ESearchCase::IgnoreCase)) { Out = ESkyVariant::Churn; return true; }
		if (Arg.Equals(TEXT("plain"), ESearchCase::IgnoreCase)) { Out = ESkyVariant::Plain; return true; }
		return false;
	}

	/** Medium and High swap between the churn and full variants with the storm (UpdateSkyVariant) only with -SailingUnderSwap=1. */
	bool SkySwapsWithStorm()
	{
		ESkyVariant Unused = ESkyVariant::Full;
		if (SkyVariantArg(Unused) || UndersideArg() >= 0 || !UnderSwapArg()) return false;
		const ESailingQuality Q = USailingSettings::Get()->Quality;
		return Q == ESailingQuality::Medium || Q == ESailingQuality::High;
	}

	ESkyVariant PickSkyVariant()
	{
		const ESailingQuality Q = USailingSettings::Get()->Quality;
		ESkyVariant V = ESkyVariant::Full;
		if (Q < ESailingQuality::Ultra && UndersideArg() != 1) V = ESkyVariant::Churn;
		SkyVariantArg(V);
		return V;
	}

	/** docs/storm-underside/: the underside's twelve look numbers (StormUnderside.h), with -SailingUnder= and
	 *  -SailingUnderDebug= over the defaults; re-read when a bench list swaps the command line. */
	const float* UnderNumbers()
	{
		static uint32 Gen = MAX_uint32;
		static float N[SailingStormUnderside::kNumbers] = {};
		if (Gen != SailingArgs::Generation())
		{
			Gen = SailingArgs::Generation();
			FString List;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingUnder="), List, false);
			int32 Debug = -1;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingUnderDebug="), Debug);
			const int32 Set = SailingStormUnderside::Resolve(List, Debug, N);
			UE_LOG(LogSailing, Display, TEXT("Storm underside: A %.3f %.4f %.3f %.3f, B %.0f %.0f %.0f %.0f (debug), C %.3f %.3f %.3f %.0f (%d set by -SailingUnder)"),
				N[0], N[1], N[2], N[3], N[4], N[5], N[6], N[7], N[8], N[9], N[10], N[11], Set);
		}
		return N;
	}

	// The variant's material (always cooked: /Game/Materials), or the full one while a variant is not built yet.
	UMaterialInterface* SkyVariantMaterial(const TCHAR* Base, const TCHAR* Suffix, UMaterialInterface* Full)
	{
		if (!Suffix || !*Suffix) return Full;
		const FString Name = FString(Base) + Suffix;
		const FString Path = FString::Printf(TEXT("/Game/Materials/%s.%s"), *Name, *Name);
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M) UE_LOG(LogSailing, Warning, TEXT("Sky variant %s is not built yet; using %s"), *Name, Base);
		return M ? M : Full;
	}
}

namespace
{
	// docs/overcast-brightness/: a closed stratus deck (the cache steps aside over 0.8 too: bClosedDeck), its diffuse
	// transmission onto a level white surface, and the sky light's share of it under the deck.
	float ClosedDeck(const Sailing::FWeatherState& W) { return FMath::SmoothStep(0.8f, 0.95f, float(W.Sky[Sailing::ECloudLayer::Stratus].Coverage)); }
	constexpr float kDeckDiffuse = 0.3f;
	constexpr float kDeckSkyLight = 0.25f;
	// docs/horizon-sky-colour/: the share of the visibility's aerosol the atmosphere carries (the fog keeps the rest);
	// -SailingAtmoHaze=<share> for measuring.
	float AtmosphereHazeShare(float Share)
	{
		FParse::Value(SailingArgs::Dev(), TEXT("SailingAtmoHaze="), Share);
		return FMath::Clamp(Share, 0.f, 1.f);
	}
	// C2: the sky cache's panorama: 4096 x 512 half floats over elevations -3 to 33 degrees (a cumulus base at 2 km is
	// under 22 degrees from 5 km out), 96 steps from 5 km to 40 km, the sky light's share of the dome's view luminance.
	constexpr int32 kSkyCacheWidth = 4096;
	constexpr int32 kSkyCacheHeight = 512;
	constexpr float kSkyCacheElMin = -3.f;
	constexpr float kSkyCacheElMax = 33.f;
	constexpr int32 kSkyCacheSteps = 96;
	// pc/ultra-sky-cache (docs/ultra-sky-cache): Ultra's own, finer panorama (the far small cumulus are drawn from it).
	constexpr int32 kSkyCacheWidthUltra = 8192;
	constexpr int32 kSkyCacheHeightUltra = 1024;
	constexpr int32 kSkyCacheStepsUltra = 192;
	struct FSkyCacheSize { int32 Width, Height, Steps; };
	/** The panorama's size and march for this tier; -SailingSkyCacheSize=<w>,<h>,<steps> (measuring) overrides it. Read where
	 *  the targets are made and at each panorama's start (not cached: a bench list or a settings change can swap it); the
	 *  strips follow the targets' own size, and so does the shadow jitter's grid (feedback #8: one texel a block from 8192
	 *  wide, two below, so an override moves it with the panorama). */
	FSkyCacheSize SkyCacheSize()
	{
		const bool bUltra = USailingSettings::Get()->Quality == ESailingQuality::Ultra;
		FSkyCacheSize S = bUltra ? FSkyCacheSize{ kSkyCacheWidthUltra, kSkyCacheHeightUltra, kSkyCacheStepsUltra } : FSkyCacheSize{ kSkyCacheWidth, kSkyCacheHeight, kSkyCacheSteps };
		FString Arg;
		TArray<FString> Parts;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyCacheSize="), Arg, false) && Arg.ParseIntoArray(Parts, TEXT(",")) == 3)
		{
			S = { FMath::Clamp(FCString::Atoi(*Parts[0]), 256, 16384), FMath::Clamp(FCString::Atoi(*Parts[1]), 32, 4096), FMath::Clamp(FCString::Atoi(*Parts[2]), 8, 512) };
		}
		return S;
	}
	constexpr float kSkyCacheSplitM = 5000.f;
	constexpr float kNightDeckFullAtKm = 3.f; // docs/night-clouds/: the distance below which a ray's samples thin, under a night deck
	constexpr float kSkyCacheFarM = 40000.f;
	// docs/cloud-blocks/: past this many screen pixels a panorama knot (SkyCacheKnotPixels), the live clouds draw the
	// whole sky (a narrow lens: under about 42 deg on 3840 px, 21 deg on 1920); back under one pixel less. Playing views
	// (60-120 deg) are 1.4-5.6 px on screens up to 3840 px, under the band; on 5120 the narrowest (60 deg) is 7.5 px, in
	// it, so there the cache comes back after a zoom only from 65 deg up (docs/cloud-blocks/).
	constexpr float kSkyCacheMaxKnotPx = 8.f;
	// The two lighting terms' scales, matched to the live clouds' brightness at the seam (lake-towers, 17:00: the mean,
	// 90th and 20th percentiles of the cloud pixels): Ultra's live clouds, with twice the view and four times the shadow
	// samples, read brighter than High's. (Measured at view scale 2; feedback #22 raised it to 3: docs/cloud-shimmer.)
	constexpr float kSkyCacheSunHigh = 1.45f, kSkyCacheSkyHigh = 2.1f;
	constexpr float kSkyCacheSunUltra = 1.7f, kSkyCacheSkyUltra = 1.2f;
	// pc/ultra-cloud-tops: Ultra's cloud noise footprint floor (m) and cumulus top ramp (the material's 110 and 4 elsewhere).
	constexpr float kUltraCloudFootM = 60.f;
	constexpr float kUltraCloudEdgeTop = 5.f;
	// docs/exposure-band: the share of the exposure band the histogram may use on the dark side of the incident meter.
	constexpr float kExposureBandDark = 0.2f;
	/** Below decks (docs/ship-walk/): how far the exposure may open past the outside light's band, as an eye adapts to a
	 *  cabin lit through its skylights and by its lamps (a daylit cabin is 5 to 8 stops under the deck in the sun). */
	constexpr float kBelowDecksStops = 6.f;
	constexpr float kUltraCloudBillow2 = 1.5f;   // the second billow octave's weight (0, off, elsewhere)
}
namespace
{
	/** docs/ocean-grade/: the storm grade's sea look (VisualPipeline.h OceanGradeLook): 0 on the lake whatever the setting. */
	int32 EnvOceanLook(const UWorld* World)
	{
		const ASailingGameMode* GM = World ? World->GetAuthGameMode<ASailingGameMode>() : nullptr;
		return OceanGradeLook(GM && GM->GetLake().bOcean);
	}
}

ASailingEnvironment::ASailingEnvironment()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rain(TEXT("/Game/Materials/M_Rain.M_Rain"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(TEXT("/Game/Materials/M_Emissive.M_Emissive"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudLayers(TEXT("/Game/Materials/M_CloudLayers.M_CloudLayers"));
	CloudLayersMaterial = CloudLayers.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudCache(TEXT("/Game/Materials/M_CloudCache.M_CloudCache"));
	CloudCacheMaterial = CloudCache.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SkyProbeMat(TEXT("/Game/Materials/M_SkyEnvProbe.M_SkyEnvProbe"));
	SkyProbeMaterial = SkyProbeMat.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SkyDomeMat(TEXT("/Game/Materials/M_SkyDome.M_SkyDome"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LensWater(TEXT("/Game/Materials/M_LensWater.M_LensWater"));
	LensWaterMaterial = LensWater.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> WorldMpc(TEXT("/Game/World/MPC_World.MPC_World"));
	WorldCollection = WorldMpc.Object;
	// Visual V5: the sky dome, 200 km across the camera (a sky material: everything draws over it).
	SkyDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyDome"));
	SkyDome->SetupAttachment(RootComponent);
	SkyDome->SetStaticMesh(Sphere.Object);
	SkyDome->SetMaterial(0, SkyDomeMat.Object);
	SkyDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyDome->SetCastShadow(false);
	SkyDome->SetUsingAbsoluteScale(true);
	SkyDome->SetWorldScale3D(FVector(4.0e5f));
	SkyDome->SetVisibility(false);
	SkyDome->bVisibleInRayTracing = false;
	SkyDome->SetAffectDistanceFieldLighting(false);
	SkyDome->bAffectDynamicIndirectLighting = false;

	auto MakeRain = [&](const TCHAR* Name, float RadiusM, float HeightM)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Cylinder.Object);
		C->SetMaterial(0, Rain.Object);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetRelativeScale3D(FVector(RadiusM * 2.f, RadiusM * 2.f, HeightM));
		C->SetVisibility(false);
		return C;
	};
	// Rain v2 (RainV2.h): four layers made here, sized and switched on per tier in BeginPlay. The first two keep the old
	// components' names.
	{
		const TCHAR* Names[SailingRain::MaxLayers] = { TEXT("RainNear"), TEXT("RainFar"), TEXT("RainMid"), TEXT("RainMist") };
		for (int32 I = 0; I < SailingRain::MaxLayers; ++I)
		{
			const SailingRain::FLayer L = SailingRain::LayerAt(I);
			RainLayers.Add(MakeRain(Names[I], L.RadiusM, L.HeightM));
			// All four are centred on the camera, so their distance sort would flicker: the far ones draw first.
			RainLayers.Last()->TranslucencySortPriority = SailingRain::MaxLayers - I;
		}
	}

	// W5b: the storm's rain curtains and their foot, seen from afar (UpdateRainCurtains places and turns them).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Curtain(TEXT("/Game/Materials/M_RainCurtain.M_RainCurtain"));
	RainCurtains = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainCurtains"));
	RainCurtains->SetupAttachment(RootComponent);
	RainCurtains->SetStaticMesh(Plane.Object);
	RainCurtains->SetMaterial(0, Curtain.Object);
	RainCurtains->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainCurtains->SetCastShadow(false);
	RainCurtains->NumCustomDataFloats = 4;
	RainCurtains->bVisibleInRayTracing = false;
	RainCurtains->SetAffectDistanceFieldLighting(false);
	RainCurtains->bAffectDynamicIndirectLighting = false;
	RainCurtains->SetUsingAbsoluteLocation(true);
	RainCurtains->SetUsingAbsoluteRotation(true);
	RainCurtains->SetUsingAbsoluteScale(true);
	// Rain v2's drop box (RainV2.h): instances are made in BeginPlay for the tier; M_RainDrops places every drop itself.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DropsMat(TEXT("/Game/Materials/M_RainDrops.M_RainDrops"));
	RainDrops = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainDrops"));
	RainDrops->SetupAttachment(RootComponent);
	RainDrops->SetStaticMesh(Plane.Object);
	if (DropsMat.Object) RainDrops->SetMaterial(0, DropsMat.Object);
	RainDrops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainDrops->SetCastShadow(false);
	RainDrops->NumCustomDataFloats = 3;
	RainDrops->bVisibleInRayTracing = false;
	RainDrops->SetAffectDistanceFieldLighting(false);
	RainDrops->bAffectDynamicIndirectLighting = false;
	RainDrops->SetCanEverAffectNavigation(false);
	RainDrops->SetUsingAbsoluteRotation(true);
	RainDrops->SetUsingAbsoluteScale(true);
	RainDrops->BoundsScale = 20.f;   // every instance sits at the component; the material moves it up to 6 m away
	RainDrops->TranslucencySortPriority = SailingRain::MaxLayers + 1;   // nearest of the rain: drawn after the layers
	RainDrops->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WallMat(TEXT("/Game/Materials/M_RainWall.M_RainWall"));
	RainWall = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainWall"));
	RainWall->SetupAttachment(RootComponent);
	RainWall->SetStaticMesh(Plane.Object);
	RainWall->SetMaterial(0, WallMat.Object);
	RainWall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RainWall->SetCastShadow(false);
	RainWall->NumCustomDataFloats = 3;
	RainWall->bVisibleInRayTracing = false;
	RainWall->SetAffectDistanceFieldLighting(false);
	RainWall->bAffectDynamicIndirectLighting = false;
	RainWall->SetUsingAbsoluteLocation(true);
	RainWall->SetUsingAbsoluteRotation(true);
	RainWall->SetUsingAbsoluteScale(true);
	RainWall->SetVisibility(false);
	// docs/waterspouts/: the funnel's material (the meshes are made when the first spout forms: UpdateWaterspouts).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SpoutMat(TEXT("/Game/Materials/M_Waterspout.M_Waterspout"));
	SpoutMaterial = SpoutMat.Object;
	// docs/sky-churn/: the scud cards. Their material (M_Scud) is loaded at BeginPlay, so a build without the Mac's rebuilt
	// materials just shows no scud.
	ScudCards = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ScudCards"));
	ScudCards->SetupAttachment(RootComponent);
	ScudCards->SetStaticMesh(Plane.Object);
	ScudCards->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScudCards->SetCastShadow(false);
	ScudCards->NumCustomDataFloats = 5;   // amount, seed, width (m), height (m), sun through the deck
	// Draw order agreed with the rain (docs/storm-budget/): rain drop box 5, rain layers 4..1, curtains, wall and spray 0;
	// the scud is behind them all, far away under the deck.
	ScudCards->TranslucencySortPriority = -1;
	ScudCards->bVisibleInRayTracing = false;
	ScudCards->SetAffectDistanceFieldLighting(false);
	ScudCards->bAffectDynamicIndirectLighting = false;
	ScudCards->SetCanEverAffectNavigation(false);
	ScudCards->SetUsingAbsoluteLocation(true);
	ScudCards->SetUsingAbsoluteRotation(true);
	ScudCards->SetUsingAbsoluteScale(true);
	ScudCards->SetVisibility(false);

	Bolt = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Bolt"));
	Bolt->SetupAttachment(RootComponent);
	Bolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bolt->SetCastShadow(false);
	Bolt->SetMaterial(0, Emissive.Object);

	// The strike's channel lights the water and the boat around it (the cloud's inside is lit by M_CloudLayers).
	BoltLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BoltLight"));
	BoltLight->SetupAttachment(RootComponent);
	BoltLight->SetIntensity(0.f);
	BoltLight->SetAttenuationRadius(2000000.f);
	BoltLight->SetCastShadows(false);
	BoltLight->SetLightColor(FLinearColor(0.8f, 0.85f, 1.f));
	BoltLight->SetMobility(EComponentMobility::Movable);

	MoonLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("MoonLight"));
	MoonLight->SetupAttachment(RootComponent);
	MoonLight->SetIntensity(0.f);
	MoonLight->SetLightColor(FLinearColor(0.62f, 0.72f, 1.f));
	MoonLight->SetCastShadows(false);
	MoonLight->SetAtmosphereSunLight(true);
	MoonLight->SetAtmosphereSunLightIndex(1); // the atmosphere's second light: a dim blue night sky
	MoonLight->SetMobility(EComponentMobility::Movable);
	MoonLight->SetRelativeRotation(FRotator(-38.f, 140.f, 0.f));
	MoonLight->SetForwardShadingPriority(-1); // the sun stays the light for water, translucency and fog

	FlashLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("LightningFlash"));
	FlashLight->SetupAttachment(RootComponent);
	FlashLight->SetIntensity(0.f);
	FlashLight->SetLightColor(FLinearColor(0.8f, 0.85f, 1.f));
	FlashLight->SetCastShadows(false);
	FlashLight->SetAtmosphereSunLight(false);
	FlashLight->SetForwardShadingPriority(-2);
	FlashLight->SetMobility(EComponentMobility::Movable);
	// Lightning comfort: the flash lights the scene, not the fog (UpdateLightning keeps it; -SailingClassicLightning 1).
	FlashLight->VolumetricScatteringIntensity = 0.f;
}

void ASailingEnvironment::SunPosition(double ClockHour, double DayOfYear, double LatitudeDeg, double LongitudeDeg, double UtcOffsetHours, double& OutElevation, double& OutAzimuth)
{
	// Equation of time (minutes, Spencer's short form): sundials run up to 16 minutes ahead of or behind the clock.
	const double B = 2.0 * kPi * (DayOfYear - 81.0) / 365.0;
	const double EquationOfTime = 9.87 * std::sin(2.0 * B) - 7.53 * std::cos(B) - 1.5 * std::sin(B);
	const double Hour = ClockHour - UtcOffsetHours + LongitudeDeg / 15.0 + EquationOfTime / 60.0;
	const double Lat = LatitudeDeg * kDegToRad;
	// Declination (Spencer's Fourier series, good to a few hundredths of a degree).
	const double G = 2.0 * kPi * (DayOfYear - 1.0) / 365.0;
	const double Decl = 0.006918 - 0.399912 * std::cos(G) + 0.070257 * std::sin(G) - 0.006758 * std::cos(2.0 * G)
		+ 0.000907 * std::sin(2.0 * G) - 0.002697 * std::cos(3.0 * G) + 0.00148 * std::sin(3.0 * G);
	const double HourAngle = (Hour - 12.0) * 15.0 * kDegToRad;
	const double SinEl = std::sin(Lat) * std::sin(Decl) + std::cos(Lat) * std::cos(Decl) * std::cos(HourAngle);
	OutElevation = std::asin(Clamp(SinEl, -1.0, 1.0)) * kRadToDeg;
	// Azimuth clockwise from north (+X): east in the morning, west in the afternoon.
	const double Az = std::atan2(std::sin(HourAngle), std::cos(HourAngle) * std::sin(Lat) - std::tan(Decl) * std::cos(Lat));
	OutAzimuth = std::fmod(Az * kRadToDeg + 180.0 + 360.0, 360.0);
}

namespace
{
	// Perf 2: a directional light's virtual shadow map cache is keyed on its direction, so a sun turned a little every tick
	// threw the whole cache away every frame (4.6 ms of shadow depths on High at the helm's eye, the same with the cache
	// off). The lights move in 0.05 deg steps instead: about one step every 12 s at the sun's rate, a 1 cm shift of the
	// masthead's shadow; each step re-renders the shadow pages once.
	constexpr double kLightStepDeg = 0.05;

	bool LightTurned(const FRotator& Current, const FRotator& Want)
	{
		const double CosStep = FMath::Cos(FMath::DegreesToRadians(kLightStepDeg));
		return FVector::DotProduct(Current.Vector(), Want.Vector()) < CosStep;
	}
}

void ASailingEnvironment::FindSceneActors()
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Light && Light->IsUsedAsAtmosphereSunLight())
		{
			Sun = *It;
			// pc/skin-backlight (docs/skin-backlight): the sun lights subsurface transmission (an ear or a neck's edge glowing
			// against it). Lights default to no transmission, and the skin profile's transmission never ran.
			// -SailingNoSunTransmission compares.
			static SailingArgs::FCachedFlag NoTransmissionArg(TEXT("SailingNoSunTransmission"));
			if (!NoTransmissionArg.Get()) It->GetLightComponent()->SetTransmission(true);
		}
	}
	if (TActorIterator<ASkyLight> It(GetWorld()); It) SkyLightActor = *It;
	// docs/hull-water-bounce (measuring): -SailingSkyLowerHemisphere=<grey>: the sky light's lower hemisphere that colour
	// instead of black (what Lumen's rays below the horizon return where they miss: the water isn't in its scene).
	float LowerGrey = -1.f;
	if (SkyLightActor && FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyLowerHemisphere="), LowerGrey) && LowerGrey >= 0.f)
	{
		USkyLightComponent* SkyComp = SkyLightActor->GetLightComponent();
		SkyComp->bLowerHemisphereIsBlack = false;
		SkyComp->SetLowerHemisphereColor(FLinearColor(LowerGrey, LowerGrey, LowerGrey));
		SkyComp->RecaptureSky();
	}
	if (TActorIterator<AExponentialHeightFog> It(GetWorld()); It) Fog = *It;
	if (TActorIterator<AVolumetricCloud> It(GetWorld()); It) Clouds = *It;
	// Realism audit Oct 23 (docs/cumulus-rims/): the planet's ground under the atmosphere's multiple scattering is open
	// water and woods, about 0.1, not the engine's 0.4 grey, which lit the low sky grey from below (red over blue 0.51 at
	// 20 deg on the bridge view, 0.42 at 0.1).
	if (TActorIterator<ASkyAtmosphere> It(GetWorld()); It)
	{
		Atmosphere = *It;
		USkyAtmosphereComponent* Atmo = It->GetComponent();
		Atmo->SetGroundAlbedo(FLinearColor(0.1f, 0.1f, 0.1f).ToFColor(true));
	}
	if (TActorIterator<APostProcessVolume> It(GetWorld()); It) PostProcess = *It;
	// docs/hull-water-bounce (measuring): -SailingWaterGIProxy=<albedo> lays a 4 km plane of that grey at the water line,
	// hidden but lighting indirectly, so Lumen sees a stand-in for the water (its rings are procedural meshes: no distance
	// field, no surface cache cards) and the hull's bounce from below can be compared with and without it.
	float ProxyAlbedo = -1.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWaterGIProxy="), ProxyAlbedo) && ProxyAlbedo >= 0.f)
	{
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		TActorIterator<AWaterSurface> Water(GetWorld());
		if (Plane && Base && Water)
		{
			UStaticMeshComponent* Proxy = NewObject<UStaticMeshComponent>(this);
			Proxy->SetStaticMesh(Plane);
			Proxy->SetWorldLocation(FVector(Water->GetActorLocation().X, Water->GetActorLocation().Y, Water->GetActorLocation().Z - 3.0));
			Proxy->SetWorldScale3D(FVector(4000.0, 4000.0, 1.0));
			Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Proxy->SetCastShadow(false);
			Proxy->SetHiddenInGame(!FParse::Param(SailingArgs::Dev(), TEXT("SailingWaterGIProxyVisible")));   // visible: 3 cm under the water, for checking Lumen sees it
			Proxy->bAffectIndirectLightingWhileHidden = true;
			Proxy->RegisterComponent();
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(ProxyAlbedo, ProxyAlbedo, ProxyAlbedo));
			Proxy->SetMaterial(0, Mid);
			SAIL_LOG(Display, TEXT("Water GI proxy: albedo %.3f at z %.0f cm"), ProxyAlbedo, Water->GetActorLocation().Z);
		}
	}

	if (Sun) SunIntensity = Sun->GetLightComponent()->Intensity;
	if (Sun) if (UDirectionalLightComponent* SunDir = Cast<UDirectionalLightComponent>(Sun->GetLightComponent())) SunDir->SetForwardShadingPriority(1);
	if (SkyLightActor) SkyIntensity = SkyLightActor->GetLightComponent()->Intensity;
	if (Clouds)
	{
		UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
		if (CloudComp && CloudComp->GetMaterial())
		{
			CloudMaterial = UMaterialInstanceDynamic::Create(CloudComp->GetMaterial(), this);
			CloudComp->SetMaterial(CloudMaterial);
			// Ultra 3 and 4 (feedback #22, docs/cloud-shimmer), High 0.65 and 0.5 (docs/slip-clouds/); -SailingCloudScale overrides.
			ApplyTierCloudScales();
		}
	}
}

void ASailingEnvironment::ApplyTierCloudScales()
{
	if (!bLayeredClouds || !Clouds) return;
	UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
	if (!CloudComp) return;
	static SailingArgs::FCachedFlag FullStormArg(TEXT("SailingFullStormSamples"));
	float View = 1.f, Shadow = 1.f;
	CloudTierSampleScales(USailingSettings::Get()->Quality, FullStormArg.Get(), View, Shadow);
	FString Scales, A, B;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudScale="), Scales, false) && Scales.Split(TEXT(","), &A, &B))
	{
		View = FCString::Atof(*A);
		Shadow = FCString::Atof(*B);
	}
	if (!FMath::IsNearlyEqual(CloudComp->ViewSampleCountScale, View)) CloudComp->SetViewSampleCountScale(View);
	if (!FMath::IsNearlyEqual(CloudComp->ShadowViewSampleCountScale, Shadow)) CloudComp->SetShadowViewSampleCountScale(Shadow);
}

void ASailingEnvironment::BeginPlay()
{
	Super::BeginPlay();
	FindSceneActors();
	// Visual V5: the layered clouds on Medium and High (-SailingClassicSky keeps the Phase 8 sky, for measuring).
	bLayeredClouds = USailingSettings::Get()->Quality != ESailingQuality::Low && CloudLayersMaterial && Clouds
		&& !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicSky"));
	if (bLayeredClouds)
	{
		if (UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
		{
			const ESkyVariant Variant = PickSkyVariant();
			bSkyUnderside = Variant == ESkyVariant::Full;
			const TCHAR* Suffix = Variant == ESkyVariant::Churn ? TEXT("_Churn") : Variant == ESkyVariant::Plain ? TEXT("_Plain") : TEXT("");
			// (The material names are spelled out for Tools/clouds/check_sky_churn.py: /Game/Materials/M_CloudLayers_Churn.M_CloudLayers_Churn,
			// /Game/Materials/M_CloudLayers_Plain.M_CloudLayers_Plain, /Game/Materials/M_CloudCache_Plain.M_CloudCache_Plain.)
			CloudCacheVariant = SkyVariantMaterial(TEXT("M_CloudCache"), bSkyUnderside ? TEXT("") : TEXT("_Plain"), CloudCacheMaterial);
			UE_LOG(LogSailing, Log, TEXT("Sky variant: M_CloudLayers%s, %s"), Suffix, CloudCacheVariant ? *CloudCacheVariant->GetName() : TEXT("no cache"));
			CloudMaterial = UMaterialInstanceDynamic::Create(SkyVariantMaterial(TEXT("M_CloudLayers"), Suffix, CloudLayersMaterial), this);
			CloudComp->SetMaterial(CloudMaterial);
			// -SailingUnderSwap=1 on Medium and High: both variants loaded now, so the swap when a storm comes into play loads nothing.
			bSkyStormSwap = Variant == ESkyVariant::Churn && SkySwapsWithStorm();
			if (bSkyStormSwap)
			{
				SkyLayersFull = CloudLayersMaterial;
				SkyLayersChurn = CloudMaterial->Parent;
				SkyCacheFull = CloudCacheMaterial;
				SkyCachePlain = CloudCacheVariant;
			}
			// Graphics G1: more samples on the shadow rays inside the cloud (their jitter was most of the speckle) and, on
			// High and Ultra, along the view ray. -SailingCloudScale=<view>,<shadow> overrides, for measuring.
			const ESailingQuality Q = USailingSettings::Get()->Quality;
			// The shadow rays' samples over 4 km instead of the default 15: the same count, three times as dense where the
			// light is actually lost (a cloud's own few kilometres), so far less jitter (the grain) at no cost. On High, 3 km
			// (docs/storm-headroom/): 1.1 ms off the storm view, the clouds' slice 9.5 -> 7.9 ms, and the lake's cumulus, the
			// storm overhead and two storm skies from outside the same to within the frames' jitter.
			CloudComp->SetShadowTracingDistance(Q == ESailingQuality::High ? 3.f : 4.f);
			float ShadowKm = 0.f;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudShadowKm="), ShadowKm)) CloudComp->SetShadowTracingDistance(ShadowKm);
		}
		WeatherMapTexture = UTexture2D::CreateTransient(FWeatherMap::N, FWeatherMap::N, PF_FloatRGBA); // half floats (1024^2)
		WeatherMapTexture->SRGB = false;
		WeatherMapTexture->Filter = TF_Bilinear;
		WeatherMapTexture->AddressX = TA_Clamp;
		WeatherMapTexture->AddressY = TA_Clamp;
		WeatherMapTexture->CompressionSettings = TC_HDR;
		WeatherMapTexture->UpdateResource();
		if (CloudMaterial) CloudMaterial->SetTextureParameterValue(TEXT("WeatherMap"), WeatherMapTexture);
		CumulusTopTexture = UTexture2D::CreateTransient(FWeatherMap::N, FWeatherMap::N, PF_R16F);
		CumulusTopTexture->SRGB = false;
		CumulusTopTexture->Filter = TF_Bilinear;
		CumulusTopTexture->AddressX = TA_Clamp;
		CumulusTopTexture->AddressY = TA_Clamp;
		CumulusTopTexture->CompressionSettings = TC_HDR;
		CumulusTopTexture->UpdateResource();
		if (CloudMaterial) CloudMaterial->SetTextureParameterValue(TEXT("CumulusTop"), CumulusTopTexture);
		// Graphics G6 (measuring): each layer's extinction relative to CloudDensity, -SailingCloudLayerExt=<cu>,<st>,<storm>,<rain>
		// (the material's LayerExtinction default otherwise).
		FString LayerExt;
		if (CloudMaterial && FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudLayerExt="), LayerExt, false))
		{
			TArray<FString> Parts;
			LayerExt.ParseIntoArray(Parts, TEXT(","));
			if (Parts.Num() == 4)
			{
				CloudMaterial->SetVectorParameterValue(TEXT("LayerExtinction"), FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]),
					FCString::Atof(*Parts[2]), FCString::Atof(*Parts[3])));
			}
		}
		float MaxStepDepth = 0.f; // measuring: -SailingCloudStepDepth=<optical depth> (the material's MaxStepDepth otherwise)
		if (CloudMaterial && FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudStepDepth="), MaxStepDepth)) CloudMaterial->SetScalarParameterValue(TEXT("MaxStepDepth"), MaxStepDepth);
		// pc/ultra-cloud-tops (docs/ultra-cloud-tops): Ultra's own noise footprint floor, cumulus top ramp and second billow
		// octave. The material's defaults (110 m, 4, 0) stay every other tier's. Measuring: -SailingCloudFoot=<m>, -SailingCloudEdge=<ramp>,
		// -SailingCloudBillow2=<weight>.
		if (CloudMaterial)
		{
			const bool bUltraClouds = USailingSettings::Get()->Quality == ESailingQuality::Ultra;
			float Foot = bUltraClouds ? kUltraCloudFootM : 0.f, Edge = bUltraClouds ? kUltraCloudEdgeTop : 0.f, Billow2 = bUltraClouds ? kUltraCloudBillow2 : -1.f;
			// High has enough samples to resolve one finer octave. Keep it
			// footprint filtered and let the material fade it outside cumulus.
			if (USailingSettings::Get()->Quality == ESailingQuality::High)
			{
				if (const auto* Mode = GetWorld()->GetAuthGameMode<ASailingGameMode>())
				{
					const float Mix = Mode->GetLake().AtmosphereProfile.FairCloudMix;
					Foot = FMath::Lerp(110.f, 78.f, Mix);
					Edge = FMath::Lerp(4.f, 2.4f, Mix);
					Billow2 = 1.25f * Mix;
				}
			}
			FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudFoot="), Foot);
			FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudEdge="), Edge);
			FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudBillow2="), Billow2);
			if (Foot > 0.f) CloudMaterial->SetScalarParameterValue(TEXT("CloudFootFloor"), Foot);
			if (Edge > 0.f) CloudMaterial->SetScalarParameterValue(TEXT("CloudEdgeTop"), Edge);
			if (Billow2 >= 0.f) CloudMaterial->SetScalarParameterValue(TEXT("CloudBillow2"), Billow2);
			// docs/near-cloud-grain, docs/cloud-shimmer: the cumulus step cap's minimum step (Ultra 150 m; unset elsewhere).
			float CapStep = bUltraClouds ? CloudCapStepFloorM(ESailingQuality::Ultra) : -1.f;   // measuring: -SailingCloudCapStep=<m>
			FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudCapStep="), CapStep);
			if (CapStep >= 0.f) CloudMaterial->SetScalarParameterValue(TEXT("CloudCapStepFloor"), CapStep);
		}
		FString NoisePath; // measuring: -SailingCloudNoise=<volume texture path>
		if (CloudMaterial && FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudNoise="), NoisePath))
		{
			if (UTexture* Noise = LoadObject<UTexture>(nullptr, *NoisePath)) CloudMaterial->SetTextureParameterValue(TEXT("Shape"), Noise); // the shape volume (Graphics G1)
		}
	}
	if (bLayeredClouds)
	{
		SkyMaterial = SkyDome->CreateAndSetMaterialInstanceDynamic(0);
		SkyDome->SetVisibility(SkyMaterial != nullptr);
		if (SkyMaterial && WeatherMapTexture) SkyMaterial->SetTextureParameterValue(TEXT("WeatherMap"), WeatherMapTexture);
		// The moon's disc is drawn by the dome (with its phase); the atmosphere's own would be a flat white second sun.
		MoonLight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
		// C2 (Inputs/clouds-trees/plan.md): the sky cache, two panoramas of the far clouds (radiance terms and transmittance,
		// half floats) the dome cross-fades between; -SailingNoSkyCache keeps every cloud in the live march.
		bSkyCache = SkyMaterial && CloudMaterial && CloudCacheVariant && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoSkyCache"));
		if (bSkyCache)
		{
			CacheMaterial = UMaterialInstanceDynamic::Create(CloudCacheVariant, this);
			CacheMaterial->SetTextureParameterValue(TEXT("WeatherMap"), WeatherMapTexture);
			CacheMaterial->SetTextureParameterValue(TEXT("CumulusTop"), CumulusTopTexture);
			for (int32 I = 0; I < 2; ++I)
			{
				CacheTargets[I] = UKismetRenderingLibrary::CreateRenderTarget2D(this, SkyCacheSize().Width, SkyCacheSize().Height, RTF_RGBA16f, FLinearColor(0.f, 0.f, 1.f, 1.f));
				CacheTargets[I]->AddressX = TA_Wrap;
				CacheTargets[I]->AddressY = TA_Clamp;
			}
			SkyMaterial->SetTextureParameterValue(TEXT("CacheOld"), CacheTargets[0]);
			SkyMaterial->SetTextureParameterValue(TEXT("CacheNew"), CacheTargets[1]);
			if (UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
			{
				CacheTraceKm = CloudComp->TracingMaxDistance;
				CacheTraceMode = uint8(CloudComp->TracingMaxDistanceMode);
			}
		}
	}
	// Visual V5 (High, not in the capture mode): water on the lens.
	if (USailingSettings::Get()->Quality >= ESailingQuality::High && LensWaterMaterial && PostProcess
		&& !FCString::Strifind(SailingArgs::Dev(), TEXT("SailingCapture=")))
	{
		LensMaterial = UMaterialInstanceDynamic::Create(LensWaterMaterial, this);
		PostProcess->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, LensMaterial));
	}
	// Rain v2: each layer its own instance of M_Rain with its streaks (RainV2.h LayerAt). -SailingClassicRain keeps the old
	// two cylinders at their old sizes and leaves every new parameter at its default, which is the old formula.
	bClassicRain = FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicRain"));
	RainLayersOverride = 0;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainLayers="), RainLayersOverride);
	// Rain v2 light: streaks add light (RainV2.h StreakLift). For the eye check: -SailingRainLift=<f>, -SailingRainVeil=<f>,
	// -SailingRainOldBlend (v2's layers with the old darkening wiring), -SailingRainLate (M_RainLate, drawn after motion blur
	// so the temporal AA can't average thin moving streaks away).
	RainAddLight = FParse::Param(SailingArgs::Dev(), TEXT("SailingRainOldBlend")) ? 0.f : 1.f;
	bRainBoldNear = FParse::Param(SailingArgs::Dev(), TEXT("SailingRainBoldNear"));
	RainLift = SailingRain::StreakLift;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainLift="), RainLift);
	RainLift = FMath::Clamp(RainLift, 0.f, 50.f);
	RainVeil = SailingRain::StreakVeil;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainVeil="), RainVeil);
	RainVeil = FMath::Clamp(RainVeil, 0.01f, 1.f);
	static SailingArgs::FCachedFlag NoDropsArg(TEXT("SailingNoRainDrops"));
	// -SailingRainDrops=<n>: another count, for measuring (High's 2,000 come back with -SailingRainDrops=2000).
	int32 DropsOverride = -1;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainDrops="), DropsOverride);
	int32 Drops = (bClassicRain || NoDropsArg.Get())
		? 0 : SailingRain::DropCountFor(int32(USailingSettings::Get()->Quality), DropsOverride);
	// Keep the regular depth-tested pass. Late translucency has no depth attachment in UE 5.8.
	bContinuousRain = false;
	DropLastTime = -1.0;
	if (!bClassicRain && RainDrops && !NoDropsArg.Get() && DropsOverride != 0 &&
		FParse::Param(SailingArgs::Dev(), TEXT("SailingContinuousRain")))
	{
		if (UMaterial* Material = LoadObject<UMaterial>(nullptr, TEXT("/Game/Materials/M_RainContinuous.M_RainContinuous")))
		{
			RainDrops->SetMaterial(0, Material);
			bContinuousRain = true;
			// The volume replaces all streak layers, including on Low.
			if (DropsOverride < 0) Drops = FMath::Clamp(Drops * 3, 1500, SailingRain::MaxDrops);
		}
		else
		{
			SAIL_LOG(Warning, TEXT("Rain: missing M_RainContinuous, falling back to v2. Run build_rain_continuous."));
		}
	}
	RainDebugGain = bContinuousRain ? 1.6f : 1.f;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainGain="), RainDebugGain);
	RainDebugGain = FMath::Clamp(RainDebugGain, 0.f, 20.f);
	// Only retain camera blur if every visible streak and drop uses the late pass.
	const bool bKeepBlur = FParse::Param(SailingArgs::Dev(), TEXT("SailingRainKeepBlur"));
	if (!bContinuousRain && !bClassicRain && (bKeepBlur || FParse::Param(SailingArgs::Dev(), TEXT("SailingRainLate"))))
	{
		UMaterial* Late = LoadObject<UMaterial>(nullptr, TEXT("/Game/Materials/M_RainLate.M_RainLate"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const bool bNeedDrops = bKeepBlur && RainDrops && Drops > 0;
		UMaterial* LateDrops = bNeedDrops ? LoadObject<UMaterial>(nullptr, TEXT("/Game/Materials/M_RainDropsLate.M_RainDropsLate"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		// A stale cook can contain a material by this name in the normal pass.
		const bool bLateLayers = Late && Late->TranslucencyPass == MTP_AfterMotionBlur;
		const bool bLateDrops = LateDrops && LateDrops->TranslucencyPass == MTP_AfterMotionBlur;
		if (bLateLayers && (!bNeedDrops || bLateDrops))
		{
			for (UStaticMeshComponent* C : RainLayers)
				if (C) C->SetMaterial(0, Late);
			if (LateDrops) RainDrops->SetMaterial(0, LateDrops);
			bRainAfterBlur = bKeepBlur;
		}
		else
		{
			SAIL_LOG(Warning, TEXT("Rain: missing or stale late material %s, keeping normal passes and blur policy"), bLateLayers ? TEXT("M_RainDropsLate") : TEXT("M_RainLate"));
		}
	}
	RainMids.Reset();
	for (int32 I = 0; I < RainLayers.Num(); ++I)
	{
		UStaticMeshComponent* C = RainLayers[I];
		UMaterialInstanceDynamic* Mid = C ? C->CreateAndSetMaterialInstanceDynamic(0) : nullptr;
		RainMids.Add(Mid);
		if (!C) continue;
		// v2 draws each layer tall enough for a gale's lean (RainV2.h DrawnLayer), the same streaks in metres.
		const SailingRain::FLayer L = bClassicRain ? SailingRain::ClassicLayer(I) : SailingRain::DrawnLayer(SailingRain::LayerAt(I, bRainBoldNear));
		C->SetRelativeScale3D(FVector(L.RadiusM * 2.f, L.RadiusM * 2.f, L.HeightM));
		// -SailingDebugRainOpaque: the engine's plain grey on the layers, culling reversed so the camera inside sees the
		// walls: a grey wall round the camera means the mesh draws and M_Rain gives nothing; no wall, the layer isn't drawn.
		if (!bClassicRain && FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugRainOpaque")))
		{
			if (UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				C->SetMaterial(0, Plain);
				C->bReverseCulling = true;
				C->MarkRenderStateDirty();
			}
			continue;
		}
		if (!Mid || bClassicRain) continue;
		Mid->SetScalarParameterValue(TEXT("Columns"), L.Columns);
		Mid->SetScalarParameterValue(TEXT("Stretch"), L.Stretch);
		Mid->SetScalarParameterValue(TEXT("Speed"), L.Speed());
		Mid->SetScalarParameterValue(TEXT("Tail"), L.Tail());
		Mid->SetScalarParameterValue(TEXT("Fill"), L.Fill);
		Mid->SetScalarParameterValue(TEXT("Jitter"), L.Jitter);
		Mid->SetScalarParameterValue(TEXT("MinPx"), SailingRain::MinStreakPx);
		Mid->SetScalarParameterValue(TEXT("SheetOn"), 1.f);
		Mid->SetScalarParameterValue(TEXT("AddLight"), RainAddLight);
		Mid->SetScalarParameterValue(TEXT("Lift"), RainLift);
		Mid->SetScalarParameterValue(TEXT("Veil"), RainVeil);
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugRainSheets")))
		{
			Mid->SetScalarParameterValue(TEXT("Fill"), 0.5f);
		}
		// -SailingDebugRainFat: few, wide, full-height bands on every layer, impossible to miss if the layers draw at all.
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugRainFat")))
		{
			Mid->SetScalarParameterValue(TEXT("Columns"), 24.f);
			Mid->SetScalarParameterValue(TEXT("Fill"), 1.f);
			Mid->SetScalarParameterValue(TEXT("Tail"), 0.5f);
			Mid->SetScalarParameterValue(TEXT("Jitter"), 0.f);
			Mid->SetScalarParameterValue(TEXT("MinPx"), 0.f);
		}
	}
	// The drop box: its seeds are set once (a fixed stream, so every run has the same drops); the material does the rest.
	{
		RainDropsMid = nullptr;
		if (RainDrops)
		{
			RainDrops->ClearInstances();
			if (Drops > 0)
			{
				RainDropsMid = RainDrops->CreateAndSetMaterialInstanceDynamic(0);
				if (RainDropsMid && !bContinuousRain)
				{
					RainDropsMid->SetScalarParameterValue(TEXT("AddLight"), RainAddLight);
					RainDropsMid->SetScalarParameterValue(TEXT("Lift"), RainLift);
					RainDropsMid->SetScalarParameterValue(TEXT("Veil"), RainVeil);
				}
				FRandomStream Seeds(0x7A1D);
				TArray<FTransform> Xf;
				Xf.Init(FTransform::Identity, Drops);
				RainDrops->AddInstances(Xf, false);
				for (int32 I = 0; I < Drops; ++I)
				{
					RainDrops->SetCustomDataValue(I, 0, Seeds.FRand(), false);
					RainDrops->SetCustomDataValue(I, 1, Seeds.FRand(), false);
					RainDrops->SetCustomDataValue(I, 2, Seeds.FRand(), I == Drops - 1);
				}
			}
		}
	}
	SAIL_LOG(Display, TEXT("Rain: %s, %d layers, %d drops on this tier"), bContinuousRain ? TEXT("continuous") : bClassicRain ? TEXT("classic") : TEXT("v2"), RainLayersDrawn(),
		RainDrops ? RainDrops->GetInstanceCount() : 0);
	RainCurtainMaterial = RainCurtains->CreateAndSetMaterialInstanceDynamic(0);
	// docs/rain-curtain-shafts: the far curtains' and the rain wall's uneven shafts (M_RainCurtain/M_RainWall ShaftGain, 1 by
	// default, 0 flat). -SailingRainShafts=<f> tunes them without a material rebuild; unset, the wall keeps its plain material.
	float RainShafts = 1.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingRainShafts="), RainShafts))
	{
		RainShafts = FMath::Clamp(RainShafts, 0.f, 4.f);
		if (RainCurtainMaterial) RainCurtainMaterial->SetScalarParameterValue(TEXT("ShaftGain"), RainShafts);
		if (UMaterialInstanceDynamic* WallMID = RainWall ? RainWall->CreateAndSetMaterialInstanceDynamic(0) : nullptr)
			WallMID->SetScalarParameterValue(TEXT("ShaftGain"), RainShafts);
		SAIL_LOG(Display, TEXT("Rain curtains: shaft gain %.2f"), RainShafts);
	}
	if (UMaterialInterface* Scud = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Scud.M_Scud"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		ScudCards->SetMaterial(0, Scud);
		ScudMaterial = ScudCards->CreateAndSetMaterialInstanceDynamic(0);
	}
	BoltMaterial = Bolt->CreateAndSetMaterialInstanceDynamic(0);
	if (BoltMaterial)
	{
		BoltMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.9f, 1.f));
	}

	// Skip strikes that already happened if the weather starts partway through.
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		const double T = GM->GetWeatherTime();
		const auto& Strikes = GM->GetWeather().GetStrikes();
		while (NextStrike < int32(Strikes.size()) && Strikes[NextStrike].Time < T) ++NextStrike;
	}
}

void ASailingEnvironment::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM)
	{
		return;
	}
	FVector CamPos = FVector::ZeroVector;
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		CamPos = Cam->GetCameraLocation();
	}
	const FWeatherState& W = GM->GetWeatherState();
	// Held for photo mode: lightning and the rain curtains' fall stop with the world clock.
	const float SimDt = GM->IsWorldHeld() ? 0.f : DeltaSeconds;
	UpdateSun(GM->GetDrawnHour());   // photo mode's time of day draws another hour, the clock untouched
	UpdateClouds(DeltaSeconds);
	UpdateSkyVariant();
	UpdateCloudLayers(CamPos);
	UpdateSkyCache(CamPos, DeltaSeconds);
	UpdateLowerHemisphere(GetWorld()->GetTimeSeconds());
	UpdateHaze();
	UpdateSkyline(CamPos);
	AdvanceRainSheets();
	UpdateRain(CamPos);
	UpdateRainCurtains(CamPos, SimDt);
	UpdateRainWall(CamPos);
	UpdateWaterspouts(CamPos);
	UpdateStormSky(CamPos, SimDt);
	if (WorldCollection)
	{
		// The trees on the shore sway with the wind there (MPC_World.Wind: direction it blows toward, speed with gusts).
		const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), CamPos);
		const Vec3 V = GM->GetWind().VelocityAt(Vec3(CamMap.X, CamMap.Y, 10.0), GM->GetSimTime());
		const double Speed = V.LengthXY();
		const double Mean = FMath::Max(W.Wind.SpeedKnots * kKnot, 0.5);
		UKismetMaterialLibrary::SetVectorParameterValue(this, WorldCollection, TEXT("Wind"),
			FLinearColor(float(V.X / FMath::Max(Speed, 1e-3)), float(V.Y / FMath::Max(Speed, 1e-3)), float(Speed), float(FMath::Clamp(Speed / Mean - 1.0, 0.0, 1.0))));
		// Wet world (docs/wet-world/): the land wets and dries; the gale's leaves fly downwind off the shore.
		UpdateWetWorld(SimDt, Speed);
		UpdateBlownLeaves(CamPos, SimDt, FVector2D(V.X, V.Y));
		// Graphics G2: the water's height, for the wet band along the shores (M_Terrain).
		if (!WaterActor.IsValid()) { TActorIterator<AWaterSurface> It(GetWorld()); if (It) WaterActor = *It; }
		if (WaterActor.IsValid()) UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("WaterZ"), float(WaterActor->GetActorLocation().Z));
		// Waves at the shore (docs/shore-wash/): the water's wave clock, for the sheet of water on the banks (M_Ground, M_ShoreEdge).
		if (WaterActor.IsValid()) UKismetMaterialLibrary::SetVectorParameterValue(this, WorldCollection, TEXT("ShoreWash"), WaterActor->GetShoreWash());
		// E1: the world's wear site (0 lake, 1 bay, 2 Gulf) for M_WorldSurface's baked tiles, which carry no seed of their own.
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Site"), GM->GetLake().IsLoaded() ? float(int32(WearSiteFor(GM->GetLake()))) : 0.f);
		// marseille-look: the land's dress for M_Terrain and M_FarLand (0 prairie, 1 garrigue).
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Land"), GM->GetLake().IsLoaded() && GM->GetLake().IsGarrigue() ? 1.f : 0.f);
		// T1: the season on the trees, from the session's date (AutumnAmount, SpringAmount).
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Autumn"), AutumnAmount(GM->GetDayOfYear()));
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Spring"), SpringAmount(GM->GetDayOfYear()));
		// Track A: the grass's season on the ground (M_Ground: 0 summer green, 1 winter dormant).
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Season"), SailingGround::SeasonAmount(GM->GetDayOfYear()));
		// M_Ground's second, rotated texture scale inside 35 m (12 fetches a pixel instead of 6): Ultra only, after the Mac's
		// High world gate lost 8 fps on the shore views. -SailingGroundDetail=0|1 for compared stills.
		{
			float GroundDetail = USailingSettings::Get()->Quality == ESailingQuality::Ultra ? 1.f : 0.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingGroundDetail="), GroundDetail);
			UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("GroundDetail"), GroundDetail);
		}
		// Street lamps, lit windows and vehicle lights come on through dusk (and under a storm's darkness).
		UKismetMaterialLibrary::SetScalarParameterValue(this, WorldCollection, TEXT("Night"),
			FMath::Max(NightAmount, FMath::Clamp(float(W.CloudDarkness) * 1.4f - 0.6f, 0.f, 0.6f)));
	}
	UpdateLightning(SimDt, CamPos);
	UpdateRainLight();
}

void ASailingEnvironment::UpdateRainLight()
{
	// Rain takes the light (LightningComfort.h RainGlow, docs/lightning-comfort/rain-light.md): after UpdateLightning, so
	// it reads this frame's limited flash. -SailingClassicRainLight keeps M_Rain's fixed grey, for stills compared.
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicRainLight"));
	// Rain at dusk (docs/rain-dusk/, LightningComfort.h RainDuskLight): the glow also follows the sky's light through
	// sunset, which SceneAmbient's night ramp (from 2 degrees below the horizon) does not. -SailingClassicRainDusk keeps
	// the light as it was (SceneAmbient alone, floor 0.08); -SailingRainFloor=<f> moves the dimmest glow (RainAmbientFloor, 0.04);
	// -SailingDebugRainDusk logs the values every 2 s of game time.
	static SailingArgs::FCachedFlag ClassicDuskArg(TEXT("SailingClassicRainDusk"));
	static SailingArgs::FCachedFlag DebugDuskArg(TEXT("SailingDebugRainDusk"));
	static uint32 FloorGen = MAX_uint32;
	static float Floor = SailingLightning::RainAmbientFloor;
	if (FloorGen != SailingArgs::Generation())
	{
		FloorGen = SailingArgs::Generation();
		Floor = ClassicDuskArg.Get() ? SailingLightning::RainAmbientFloorClassic : SailingLightning::RainAmbientFloor;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingRainFloor="), Floor);
	}
	const float Dusk = ClassicDuskArg.Get() ? 1.f : RainDuskLight;
	const FLinearColor Glow = ClassicArg.Get() ? SailingLightning::RainBaseColor : SailingLightning::RainGlowAtDusk(SceneAmbient, Dusk, Flash, Floor);
	if (DebugDuskArg.Get())
	{
		static double LastLog = -1e9;
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastLog >= 2.0 || Now < LastLog)
		{
			LastLog = Now;
			UE_LOG(LogSailing, Log, TEXT("Rain dusk: sun elevation %.2f, scene ambient %.4f, dusk light %.4f%s, floor %.3f, flash %.3f, rain colour G %.4f (classic light %.4f)"),
				SunElevationDeg, SceneAmbient, Dusk, ClassicDuskArg.Get() ? TEXT(" (classic)") : TEXT(""), Floor, Flash, Glow.G,
				SailingLightning::RainGlow(SceneAmbient, Flash, SailingLightning::RainAmbientFloorClassic).G);
		}
	}
	// Rain v2: rain between you and a low, clear sun goes silver (RainV2.h SunGlint); steady, so it adds no flash.
	const float Glint = (bClassicRain || ClassicArg.Get()) ? 0.f : SailingRain::SunGlint(SunVisibility, SunElevationDeg);
	const FLinearColor GlintParam(float(SunDirection.X), float(SunDirection.Y), float(SunDirection.Z), Glint);
	for (UMaterialInstanceDynamic* Mid : RainMids)
	{
		if (!Mid) continue;
		Mid->SetVectorParameterValue(TEXT("RainColor"), Glow);
		if (!bClassicRain) Mid->SetVectorParameterValue(TEXT("SunGlint"), GlintParam);
	}
	if (RainDropsMid) RainDropsMid->SetVectorParameterValue(TEXT("RainColor"), Glow);   // the same light, the same limited flash
	// Blown leaves take the same light, as a share of the rain's daylight grey (1: a white card in daylight).
	if (BlownLeafMid)
	{
		const FLinearColor& B = SailingLightning::RainBaseColor;
		BlownLeafMid->SetVectorParameterValue(TEXT("LeafLight"), FLinearColor(Glow.R / B.R, Glow.G / B.G, Glow.B / B.B, 1.f));
	}
}

int32 ASailingEnvironment::RainLayersDrawn() const
{
	if (bContinuousRain) return 0;
	if (bClassicRain) return FMath::Min(2, RainLayers.Num());
	// -SailingRainLayers=<n> (read in BeginPlay): another count, for measuring the cost per layer. The tier is read live, so
	// a change of quality in Settings changes the layers at once (the drop box keeps BeginPlay's count until the next load).
	return FMath::Min(SailingRain::LayerCountFor(int32(USailingSettings::Get()->Quality), RainLayersOverride), RainLayers.Num());
}

namespace
{
	constexpr double kSynodicMonthDays = 29.530588853;
	constexpr double kNewMoon2000Unix = 947182440.0; // 2000-01-06 18:14 UTC
}

double ASailingEnvironment::MoonAgeDays(double UnixUtc)
{
	const double Age = FMath::Fmod((UnixUtc - kNewMoon2000Unix) / 86400.0, kSynodicMonthDays);
	return Age < 0.0 ? Age + kSynodicMonthDays : Age;
}

double ASailingEnvironment::MoonIllumination(double AgeDays)
{
	return 0.5 * (1.0 - FMath::Cos(2.0 * PI * AgeDays / kSynodicMonthDays));
}

void ASailingEnvironment::MoonPosition(double ClockHour, double DayOfYear, double AgeDays, double LatitudeDeg, double LongitudeDeg, double UtcOffsetHours, double& OutElevation, double& OutAzimuth)
{
	const double ElongationDeg = 360.0 * AgeDays / kSynodicMonthDays; // east of the sun
	SunPosition(ClockHour - ElongationDeg / 15.0, DayOfYear + 365.25 * ElongationDeg / 360.0, LatitudeDeg, LongitudeDeg, UtcOffsetHours, OutElevation, OutAzimuth);
}

void ASailingEnvironment::DumpExposureSettings(float EV, float Band, float IntoSun)
{
	// pc/exposure-band (measuring): -SailingDumpExposure logs, once and 6 s in, every exposure input the view blends: the
	// r.EyeAdaptation.* and r.DefaultFeature.AutoExposure* cvars, this actor's post-process settings and the view
	// target's camera post process (the capture camera's overrides), so two machines' logs can be diffed.
	static SailingArgs::FCachedFlag DumpArg(TEXT("SailingDumpExposure"));
	static SailingArgs::FOnce Once;
	if (!DumpArg.Get() || GetWorld()->GetTimeSeconds() < 6.0 || Once.Taken() || !Once.Take()) return;
	SAIL_LOG(Display, TEXT("ExposureDump: quality %d, incident EV100 %.3f, band %.3f, into-sun %.3f"), int32(USailingSettings::Get()->Quality), EV, Band, IntoSun);
	for (const TCHAR* Prefix : { TEXT("r.EyeAdaptation"), TEXT("r.DefaultFeature.AutoExposure"), TEXT("r.LocalExposure"), TEXT("r.Tonemapper") })
	{
		IConsoleManager::Get().ForEachConsoleObjectThatStartsWith(FConsoleObjectVisitor::CreateLambda([](const TCHAR* Name, IConsoleObject* Obj)
		{
			if (IConsoleVariable* V = Obj->AsVariable()) SAIL_LOG(Display, TEXT("ExposureDump: cvar %s = %s"), Name, *V->GetString());
		}), Prefix);
	}
	auto DumpPP = [](const TCHAR* Who, const FPostProcessSettings& P, float Weight)
	{
		SAIL_LOG(Display, TEXT("ExposureDump: %s weight %.2f | method %d (set %d) | min %.3f (set %d) max %.3f (set %d) | bias %.3f (set %d) | percent %.1f..%.1f (set %d/%d) | speed up %.4f down %.4f (set %d/%d) | histogram EV %.1f..%.1f (set %d/%d) | apply physical camera %d (set %d) | bias curve %s | meter mask %s | local exposure highlight %.2f shadow %.2f (set %d/%d)"),
			Who, Weight, int32(P.AutoExposureMethod.GetValue()), P.bOverride_AutoExposureMethod, P.AutoExposureMinBrightness, P.bOverride_AutoExposureMinBrightness,
			P.AutoExposureMaxBrightness, P.bOverride_AutoExposureMaxBrightness, P.AutoExposureBias, P.bOverride_AutoExposureBias,
			P.AutoExposureLowPercent, P.AutoExposureHighPercent, P.bOverride_AutoExposureLowPercent, P.bOverride_AutoExposureHighPercent,
			P.AutoExposureSpeedUp, P.AutoExposureSpeedDown, P.bOverride_AutoExposureSpeedUp, P.bOverride_AutoExposureSpeedDown,
			P.HistogramLogMin, P.HistogramLogMax, P.bOverride_HistogramLogMin, P.bOverride_HistogramLogMax,
			int32(P.AutoExposureApplyPhysicalCameraExposure), P.bOverride_AutoExposureApplyPhysicalCameraExposure,
			P.AutoExposureBiasCurve ? *P.AutoExposureBiasCurve->GetName() : TEXT("none"), P.AutoExposureMeterMask ? *P.AutoExposureMeterMask->GetName() : TEXT("none"),
			P.LocalExposureHighlightContrastScale, P.LocalExposureShadowContrastScale, P.bOverride_LocalExposureHighlightContrastScale, P.bOverride_LocalExposureShadowContrastScale);
	};
	if (PostProcess) DumpPP(TEXT("environment volume"), PostProcess->Settings, PostProcess->BlendWeight);
	if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		if (AActor* Target = CamMgr->GetViewTarget())
		{
			TInlineComponentArray<UCameraComponent*> Cameras(Target);
			for (UCameraComponent* C : Cameras) if (C && C->IsActive()) DumpPP(*FString::Printf(TEXT("camera %s"), *C->GetName()), C->PostProcessSettings, C->PostProcessBlendWeight);
		}
	}
}

void ASailingEnvironment::SetStormLumenOff(bool bOff, double CloudDarkness)
{
	if (bOff == bStormLumenOff) return;
	namespace SL = SailingStormLumen;
	// Off: the route of this run (-SailingClassicStormLumen = the old scalability variable). On: the route that turned it
	// off, so a variable is never left at "off" behind a changed switch.
	if (bOff)
	{
		static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicStormLumen"));
		StormLumenRoute = ClassicArg.Get() ? SL::ERoute::Classic : SL::ERoute::PerView;
	}
	const SL::ERoute Route = StormLumenRoute;
	const TCHAR* Via = Route == SL::ERoute::Classic ? SL::ClassicVariable : SL::ShowFlagVariable;
	bool bDone = false;
	if (Route == SL::ERoute::Classic || !bStormLumenOnViewport) bDone = SL::Apply(Route, bOff);
	if (!bDone && Route == SL::ERoute::PerView)
	{
		// No ShowFlag.LumenGlobalIllumination in this build: the game viewport's own flag, the same per-view switch.
		Via = TEXT("the game viewport's show flag");
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			Viewport->EngineShowFlags.SetLumenGlobalIllumination(!bOff);
			bDone = true;
		}
		bStormLumenOnViewport = bOff && bDone;
	}
	if (!bDone && bOff) return;   // nothing to switch here: stay on, and don't log a switch that didn't happen
	bStormLumenOff = bOff;
	// Traces and the hitch checks find the switch by these lines: keep their wording.
	UE_LOG(LogSailing, Log, TEXT("Storm Lumen: diffuse GI %s (cloud darkness %.2f) via %s"), bOff ? TEXT("off under the deck") : TEXT("back on"), CloudDarkness, Via);
}

void ASailingEnvironment::EndPlay(const EEndPlayReason::Type Reason)
{
	SetStormLumenOff(false, 0.0);   // the console variables (and the game viewport) outlive the map: a reload, or the editor after a run
	Super::EndPlay(Reason);
}

void ASailingEnvironment::ApplyCameraLook(bool bPhysicalCamera, double CloudDarkness)
{
	// Visual V1: one filmic look on Medium and High. The engine's filmic tone curve with a slight warm bias for Texas
	// afternoons (neutral under a storm deck), local exposure so a white sail against a bright sky keeps its detail,
	// modest bloom and lens flare, a little vignetting, per-object motion blur at a 90 degree shutter, and no chromatic
	// aberration or film grain. Depth of field stays off outside photo mode. Low keeps the Phase 8 post.
	FPostProcessSettings& PP = PostProcess->Settings;
	PP.bOverride_WhiteTemp = PP.bOverride_LocalExposureHighlightContrastScale = PP.bOverride_LocalExposureShadowContrastScale = bPhysicalCamera;
	PP.bOverride_BloomIntensity = PP.bOverride_LensFlareIntensity = PP.bOverride_SceneFringeIntensity = PP.bOverride_VignetteIntensity = bPhysicalCamera;
	PP.bOverride_MotionBlurAmount = PP.bOverride_MotionBlurMax = PP.bOverride_FilmGrainIntensity = bPhysicalCamera;
	// No motion blur while rain falls (RainBlur.h, docs/rain-blur/): the blur smeared the rain streaks by the water's
	// velocity behind them into bright dithered bars. -SailingClassicRainBlur keeps the blur in rain.
	static SailingArgs::FCachedFlag ClassicRainBlur(TEXT("SailingClassicRainBlur"));
	if (!bPhysicalCamera)
	{
		// Low sets no amount of its own (the engine's 0.5, drawn only if the player turned the Motion blur row on): in rain
		// it is overridden down with the same term, and left alone in fair weather.
		const float LowAmount = SailingRainBlur::ViewAmount(SailingRainBlur::EngineAmount, RainBlurTerm, ClassicRainBlur.Get());
		PP.bOverride_MotionBlurAmount = LowAmount < SailingRainBlur::EngineAmount;
		PP.MotionBlurAmount = LowAmount;
		ApplyCinematicLook(PP, CloudDarkness); // bCinematic is false on Low: clears its overrides
		return;
	}
	{
		// Feedback #24: and cooler again under a storm deck by day (StormGradeFor's WhiteTempOffset).
		static SailingArgs::FCachedFlag ClassicStormGrade(TEXT("SailingClassicStormGrade"));
		const FStormGrade Deck = StormGradeFor(StormGradeAmount(CloudDarkness, NightAmount), ClassicStormGrade.Get(), EnvOceanLook(GetWorld()));
		PP.WhiteTemp = FMath::Lerp(6900.f, 6500.f, FMath::Clamp(float(CloudDarkness) * 1.5f, 0.f, 1.f)) + Deck.WhiteTempOffset;
	}
	PP.LocalExposureHighlightContrastScale = 0.7f;
	PP.LocalExposureShadowContrastScale = 0.9f;
	PP.BloomIntensity = 0.35f;
	PP.LensFlareIntensity = 0.15f;
	PP.SceneFringeIntensity = 0.f;
	PP.VignetteIntensity = 0.25f;
	PP.MotionBlurAmount = SailingRainBlur::ViewAmount(SailingRainBlur::LookAmount, RainBlurTerm, ClassicRainBlur.Get());
	PP.MotionBlurMax = 2.f;
	PP.FilmGrainIntensity = 0.f;
	ApplyCinematicLook(PP, CloudDarkness);
}

void ASailingEnvironment::ApplyCinematicLook(FPostProcessSettings& PP, double CloudDarkness)
{
	// Graphics G8 (docs/graphics-8/cinematic): the look of a photograph, on top of the V1 look. Everything here is a
	// post-process setting or a constant: the sun and its light are not touched (Perf 2 steps the sun so the virtual
	// shadow map cache survives). The grade is a generated LUT (warm highlights, cool shadows, lifted blacks); the tone
	// curve a little steeper in the middle; bloom wider and softer (Ultra: an FFT convolution with a generated kernel
	// that carries a faint horizontal streak); lens flare on Ultra only; vignette and a fine grain on every tier.
	PP.bOverride_ColorGradingLUT = PP.bOverride_ColorGradingIntensity = bCinematic;
	PP.bOverride_FilmSlope = PP.bOverride_FilmToe = PP.bOverride_FilmShoulder = bCinematic;
	PP.bOverride_BloomMethod = PP.bOverride_BloomSizeScale = PP.bOverride_BloomConvolutionTexture = PP.bOverride_BloomConvolutionSize = bCinematic;
	PP.bOverride_LensFlareBokehSize = PP.bOverride_LensFlareThreshold = bCinematic;
	if (!bCinematic)
	{
		return;
	}
	// A member, not a static: the cast-off reload makes a new environment actor, whose textures must load again.
	if (!bTriedLookLoad)
	{
		bTriedLookLoad = true;
		CinematicLUT = LoadObject<UTexture>(nullptr, TEXT("/Game/Look/T_CinematicLUT.T_CinematicLUT"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		BloomKernel = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Look/T_BloomKernel.T_BloomKernel"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	}
	const float Dark = FMath::Clamp(float(CloudDarkness), 0.f, 1.f);
	const bool bUltra = USailingSettings::Get()->Quality == ESailingQuality::Ultra;
	// Under a storm deck the grade fades part of the way: gloom is grey, not teal and amber (feedback #24: but not dead
	// grey either; StormGradeFor, on the cloud darkness itself as before).
	static SailingArgs::FCachedFlag ClassicStormGrade(TEXT("SailingClassicStormGrade"));
	// The LUT fades on the cloud darkness itself, as before; the storm's darker edges only under a storm deck by day.
	const FStormGrade Storm = StormGradeFor(Dark, ClassicStormGrade.Get(), EnvOceanLook(GetWorld()));
	const FStormGrade Deck = StormGradeFor(StormGradeAmount(CloudDarkness, NightAmount), ClassicStormGrade.Get(), EnvOceanLook(GetWorld()));
	PP.ColorGradingLUT = CinematicLUT;
	PP.bOverride_ColorGradingLUT = CinematicLUT != nullptr;
	PP.ColorGradingIntensity = Storm.LutIntensity;
	PP.FilmSlope = 0.92f;      // engine 0.88
	PP.FilmToe = 0.58f;        // engine 0.55: a little deeper shadows before the LUT lifts them
	PP.FilmShoulder = 0.24f;   // engine 0.26
	PP.VignetteIntensity = Deck.Vignette;
	PP.FilmGrainIntensity = 0.06f;
	if (bUltra)
	{
		PP.BloomMethod = EBloomMethod::BM_FFT;
		PP.BloomConvolutionTexture = BloomKernel; // null: the engine's default kernel
		PP.bOverride_BloomConvolutionTexture = BloomKernel != nullptr;
		PP.BloomConvolutionSize = 1.f;
		PP.BloomIntensity = 0.5f;
		PP.LensFlareIntensity = 0.12f;   // 0.25 with a 3-wide bokeh drew a halo disc round the sun (Galveston dusk)
		PP.LensFlareBokehSize = 1.2f;
		PP.LensFlareThreshold = 6.f;
	}
	else
	{
		PP.BloomMethod = EBloomMethod::BM_SOG;
		PP.BloomIntensity = 0.6f;
		PP.BloomSizeScale = 6.f;   // engine 4: wider, softer
		PP.bOverride_BloomConvolutionTexture = PP.bOverride_BloomConvolutionSize = false;
		PP.bOverride_LensFlareBokehSize = PP.bOverride_LensFlareThreshold = false;
	}
}

const FPostProcessSettings* ASailingEnvironment::GetSceneLook() const
{
	return PostProcess ? &PostProcess->Settings : nullptr;
}

namespace
{
	/** docs/storm-sun-shadows/: -SailingClassicSunShadows (as before), -SailingStormSunShadows=0|1|2 (classic, snap only,
	 *  snap and rule: the default). Read again after a bench list swaps the command line. */
	SailingSunShadows::EMode StormSunShadowMode()
	{
		static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicSunShadows"));
		static uint32 Gen = MAX_uint32;
		static int32 Value = 2;
		if (Gen != SailingArgs::Generation())
		{
			Gen = SailingArgs::Generation();
			Value = 2;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingStormSunShadows="), Value);
			Value = FMath::Clamp(Value, 0, 2);
		}
		return ClassicArg.Get() ? SailingSunShadows::EMode::Classic : SailingSunShadows::EMode(Value);
	}
}

void ASailingEnvironment::UpdateSun(double Hour)
{
	const FWeatherState& W = GetWorld()->GetAuthGameMode<ASailingGameMode>()->GetWeatherState();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	double Elevation, Azimuth;
	// The sailing area's latitude and the session's date; through the whole day and night.
	SunPosition(Hour, GM->GetDayOfYear(), GM->GetLake().Latitude, GM->GetLake().Longitude, GM->GetUtcOffsetHours(), Elevation, Azimuth);
	// Night: below civil twilight the scene is lit by a dim, bluish sky (moonlight and town glow) and the eye does not
	// adapt all the way to darkness, so the water stays dark and the navigation lights stand out.
	const float Night = 1.f - FMath::SmoothStep(-12.f, -2.f, float(Elevation));
	NightAmount = Night;
	SunElevationDeg = float(Elevation);
	{
		// Rain at dusk (docs/rain-dusk/): the sky's light at this sun, under this sky, over the same sky's at 10 degrees: the
		// game's illuminance model with no direct beam (the diffuse sky and twilight: the light under a storm deck).
		// -SailingRainDuskPower=<k> shapes it for fitting to stills (1: in step with the light).
		static uint32 DuskGen = MAX_uint32;
		static float DuskPower = 1.f;
		if (DuskGen != SailingArgs::Generation())
		{
			DuskGen = SailingArgs::Generation();
			DuskPower = 1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingRainDuskPower="), DuskPower);
		}
		const double Dark = FMath::Clamp(double(W.CloudDarkness), 0.0, 1.0);
		RainDuskLight = SailingLightning::RainDuskLight(SceneIlluminanceLux(Elevation, 0.0, Dark),
			SceneIlluminanceLux(SailingLightning::RainDuskRefElevationDeg, 0.0, Dark), DuskPower);
	}
	SunDirection = FVector(FMath::Cos(Elevation * kDegToRad) * FMath::Cos(Azimuth * kDegToRad), FMath::Cos(Elevation * kDegToRad) * FMath::Sin(Azimuth * kDegToRad), FMath::Sin(Elevation * kDegToRad));
	const float NightFloorEV = FMath::Lerp(-5.f, -3.f, Night); // EV100 floor: no full adaptation to the dark
	const bool bPhysicalCamera = UsesPhysicalCamera(USailingSettings::Get()->Quality);
	if (PostProcess && !bPhysicalCamera && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoNightExposure")))
	{
		PostProcess->Settings.bOverride_AutoExposureMinBrightness = true;
		PostProcess->Settings.AutoExposureMinBrightness = NightFloorEV;
	}
	const double MoonAge = MoonAgeDays(GM->GetUnixTime());
	double MoonEl, MoonAz;
	MoonPosition(Hour, GM->GetDayOfYear(), MoonAge, GM->GetLake().Latitude, GM->GetLake().Longitude, GM->GetUtcOffsetHours(), MoonEl, MoonAz);
	// How much direct sun reaches the water and boat through the clouds: cloud shadows dim it where clouds pass, and a
	// solid overcast or storm deck also scatters it away.
	float CloudShade = (1.f - 0.82f * FMath::SmoothStep(0.45f, 1.f, float(W.CloudCover)) * (0.6f + 0.4f * float(W.CloudDarkness)))
		* (1.f - FMath::SmoothStep(0.3f, 0.7f, float(W.CloudDarkness)));
	// Visual V5: with the layered clouds, the sunlight on the lake is what passes through them toward the sun (a cumulus
	// shadow, the shelf cloud's arrival), not a guess from the cloud cover.
	if (bLayeredClouds && bHasWeatherMap && Elevation > 0.0)
	{
		const double E = Elevation * kDegToRad, A = Azimuth * kDegToRad;
		FVector Cam = FVector::ZeroVector;
		if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0)) Cam = SailingFrame::ToMapCm(GetWorld(), CamMgr->GetCameraLocation()) / CmPerMeter;
		const FGustFront& F = W.Front;
		const double Seen = LastWeatherMap.SunTransmittance(W.Sky, F, F.SpeedMs * (GM->GetSimTime() - F.StartTime), GM->GetWeatherTime(), Cam.X, Cam.Y,
			FMath::Cos(E) * FMath::Cos(A), FMath::Cos(E) * FMath::Sin(A), FMath::Sin(E));
		// docs/storm-sun-shadows/: the smoothing started from full sun, so a session that began under a storm deck lit the
		// boat and cast its hard shadow for the ~4 s the visibility took to fall. It now starts from the first real sample of
		// the cloud map, and again after a jump in weather time (a restart, a bench list's next view, a card); the shadow rule
		// is told, so it can start with the shadows already off. -SailingClassicSunShadows keeps the old fade-in.
		const double WeatherT = GM->GetWeatherTime();
		if (StormSunShadowMode() != SailingSunShadows::EMode::Classic
			&& (!bSunVisibilitySeeded || FMath::Abs(WeatherT - SunVisibilityWeatherTime) > SailingSunShadows::ReseedAfterJumpSeconds))
		{
			SunVisibility = float(Seen);
			bSunVisibilitySeeded = true;
			bSunVisibilityFresh = true;
		}
		else
		{
			SunVisibility = FMath::FInterpTo(SunVisibility, float(Seen), GetWorld()->GetDeltaSeconds(), 1.5f);
		}
		SunVisibilityWeatherTime = WeatherT;
		// docs/overcast-brightness/: the 12% floor stood for the light a deck scatters down. Under a closed deck that light
		// now comes from the deck itself (its base glows, DeckGlow below, and the sky light carries it to the ground), so the
		// direct beam has no floor there.
		// docs/sky-churn/ (the Mac's storm reference stills, Dec 5: the boat cast a sharp shadow on the water under the dark
		// storm deck on every tier): ClosedDeck reads only the stratus layer, so under a storm's or a gale's deck the floor
		// stayed at 12% and the light kept full shadows. A deck darker than 0.55 overhead now takes the floor away too. The
		// darkness is the boat's (W8, LocalizeStorm), but only the floor goes: the march toward the sun (SunVisibility) still
		// lights the water ahead of the shelf and in a fair day's gaps. -SailingClassicDeckSun compares.
		static SailingArgs::FCachedFlag ClassicDeckSun(TEXT("SailingClassicDeckSun"));
		const float DarkDeck = ClassicDeckSun.Get() ? 0.f : FMath::SmoothStep(0.55f, 0.85f, float(W.CloudDarkness));
		const float Floor = 0.12f * (1.f - FMath::Max(ClosedDeck(W), DarkDeck));
		CloudShade = Floor + (1.f - Floor) * SunVisibility;
	}
	// -SailingCloudShade=<0..1> (measuring): the direct sun reaching the camera held, so a cloud's shadow can be compared
	// still for still (the cells' shadows don't land at the same moment run to run).
	{
		static uint32 ShadeGen = MAX_uint32;
		static float ShadeArg = -1.f;
		if (ShadeGen != SailingArgs::Generation())
		{
			ShadeGen = SailingArgs::Generation();
			ShadeArg = -1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudShade="), ShadeArg);
		}
		if (ShadeArg >= 0.f) CloudShade = FMath::Clamp(ShadeArg, 0.f, 1.f);
	}
	if (PostProcess)
	{
		{
			const ASailboatPawn* Pawn = Cast<ASailboatPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
			// Photo mode's Natural look takes the grade off (docs/photo-mode/pc/).
			const bool bNatural = Pawn && Pawn->IsPhotoNatural();
			bCinematic = UsesCinematicLook(USailingSettings::Get()->Quality, USailingSettings::Get()->bCinematicLook && !bNatural, Pawn && Pawn->IsPhotoMode() && !bNatural, Pawn && Pawn->IsCaptureMode());
		}
		ApplyCameraLook(bPhysicalCamera, W.CloudDarkness);
		if (bPhysicalCamera)
		{
			// Visual V1: exposure follows the light, as an incident meter would (VisualPipeline.h), with a little room
			// for the histogram to react to framing.
			const double EV = CameraEV100(Elevation, CloudShade, W.CloudDarkness, MoonEl, MoonIllumination(MoonAge), NightFloorEV);
			LastCloudShade = CloudShade;
			LastCameraEV = EV;
			// Graphics G5: the haze is lit by the same light the exposure meters. A fixed inscattering colour stayed at
			// midday brightness while the exposure opened 4-5 stops for a low sun, so at sunset the horizon blew out
			// white and hid the sun's disc (the blind test's sunsets).
			static const double ClearNoonEV = CameraEV100(60.0, 1.0, 0.0, -90.0, 0.0, -20.0);
			HazeLight = FMath::Clamp(float(FMath::Pow(2.0, EV - ClearNoonEV)), 0.004f, 1.f);
			FPostProcessSettings& PP = PostProcess->Settings;
			PP.bOverride_AutoExposureMethod = PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = PP.bOverride_AutoExposureBias = true;
			PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
			// Under a storm deck the band narrows: the eye does not brighten the gloom much (Phase 8, fix 7).
			// In clear air the band matches the Phase 8 look (a camera's auto exposure, as in the reference clips) and fades out
			// under the deck. No lift: Phase 8's half stop in clear air (from the reference video) put the clear sky on the tone
			// curve's shoulder, half a stop over a still camera's, and washed the low sky and the dusk glow (Bean's choice,
			// docs/exposure-choice/).
			const float Dark = FMath::Clamp(float(W.CloudDarkness), 0.f, 1.f);
			const float Band = FMath::Lerp(1.f, 0.3f, Dark);
			// Graphics G5: looking into a low sun, a camera meters the bright sky and the scene goes deep (every sunset
			// photo); the incident meter alone left the blind test's sunsets nearly white. Up to 2.5 stops darker as the
			// view turns toward a sun below 20 degrees.
			float IntoSun = 0.f;
			static SailingArgs::FCachedFlag ClassicHazeArg(TEXT("SailingClassicHaze"));
			const bool bClassicHaze = ClassicHazeArg.Get();
			if (!bClassicHaze && Elevation > -2.0)
			{
				if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0))
				{
					const double E = Elevation * kDegToRad, A = Azimuth * kDegToRad;
					const FVector SunDir(FMath::Cos(E) * FMath::Cos(A), FMath::Cos(E) * FMath::Sin(A), FMath::Sin(E));
					const float Facing = float(FVector::DotProduct(CamMgr->GetCameraRotation().Vector(), SunDir));
					IntoSun = FMath::SmoothStep(0.5f, 0.95f, Facing) * (1.f - FMath::SmoothStep(8.f, 20.f, float(Elevation))) * (1.f - Dark);
				}
			}
			// docs/exposure-band (Bean's choice, Oct 26): the histogram may take the exposure only a fifth of the band darker
			// than the incident meter, the whole band brighter. With the full stop it sat a stop under the real light wherever
			// bright sky, cloud and sails filled the frame (the chase: 0.8 EV under, the water and crew a stop dark); at 0.2 it
			// is 0.15 EV under, and views the histogram already brightens (noon, dusk, storm) don't change. Measuring:
			// -SailingExposureBand=<dark>,<bright> (1,1 is the band as it was).
			static uint32 BandGen = MAX_uint32;
			static float BandDark = kExposureBandDark, BandBright = 1.f;
			if (BandGen != SailingArgs::Generation())
			{
				BandGen = SailingArgs::Generation();
				BandDark = kExposureBandDark;
				BandBright = 1.f;
				FString Arg, A, B;
				if (FParse::Value(SailingArgs::Dev(), TEXT("SailingExposureBand="), Arg, false) && Arg.Split(TEXT(","), &A, &B))
				{
					BandDark = FCString::Atof(*A);
					BandBright = FCString::Atof(*B);
				}
			}
			const ASailboatPawn* Aboard = Cast<ASailboatPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
			const float Below = Aboard ? Aboard->GetBelowDecksAdapt() : 0.f;
			PP.AutoExposureMinBrightness = float(EV) - Band * BandBright + 2.5f * IntoSun - kBelowDecksStops * Below;
			PP.AutoExposureMaxBrightness = float(EV) + Band * BandDark + 2.5f * IntoSun;
			PP.AutoExposureBias = USailingSettings::Get()->BrightnessBias();   // Settings > Brightness
			// Film mode (FilmMode.h): -SailingEV=<EV100> locks the exposure outside the capture mode too (the chase rig's
			// shots match the tripod's). The capture camera's own lock still wins in the capture mode.
			float FixedEV = 0.f;
			if (FixedExposureArg(FixedEV))
			{
				PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = FixedEV;
				PP.AutoExposureBias = 0.f;
			}
			DumpExposureSettings(float(EV), Band, IntoSun);
		}
	}
	if (MoonLight)
	{
		// Moonlight is about a thousandth of the sun here (not the real four hundred thousandth: the eye adapts and the
		// exposure floor keeps the night dark); it lights the atmosphere as its second sun, a deep blue sky.
		// Phase 8: the moon has its phase and its place in the sky for the date (a new moon leaves only the town glow).
		static SailingArgs::FCachedFlag NoMoonArg(TEXT("SailingNoMoon")); // profiling
		const bool bNoMoon = NoMoonArg.Get();
		const double Age = MoonAge;
		const float Up = FMath::SmoothStep(-3.f, 4.f, float(MoonEl));
		const float Lit = 0.15f + 0.85f * float(MoonIllumination(Age)) * Up;
		// The light keeps the moon's bearing but stays at least 25 deg up: the clouds' shadow rays toward a light near
		// the horizon cost several ms a frame (as with a low sun), and a low moon's light is dim anyway (Up above).
		const FRotator MoonRot(-FMath::Max(MoonEl, 25.0), MoonAz + 180.0, 0.0);
		if (LightTurned(MoonLight->GetComponentRotation(), MoonRot)) MoonLight->SetWorldRotation(MoonRot);
		MoonLight->SetIntensity(bNoMoon ? 0.f : SunIntensity * 0.0015f * Night * Lit);
		MoonLight->SetVisibility(!bNoMoon && Night > 0.f);
	}
	if (SkyMaterial)
	{
		auto Dir = [](double El, double Az) { const double E = El * kDegToRad, A = Az * kDegToRad; return FVector(FMath::Cos(E) * FMath::Cos(A), FMath::Cos(E) * FMath::Sin(A), FMath::Sin(E)); };
		const float Lit = float(MoonIllumination(MoonAge));
		// The moon's disc luminance: its light's illuminance over the disc's solid angle (as the atmosphere draws the sun).
		const float MoonLux = MoonLight ? MoonLight->Intensity : 0.f;
		UpdateSkyDome(Dir(Elevation, Azimuth), Dir(MoonEl, MoonAz), MoonLux / (PI * 0.0045f * 0.0045f) * 0.35f, Lit, Night * (1.f - float(W.CloudCover)), GM->GetUnixTime());
	}
	if (Sun)
	{
		// The light travels from the sun toward the ground.
		// Below the horizon the light stays just under it (the sky keeps its twilight glow) and fades out with the night.
		const FRotator SunRot(-FMath::Max(Elevation, -4.0), Azimuth + 180.0, 0.0);
		if (LightTurned(Sun->GetActorRotation(), SunRot)) Sun->SetActorRotation(SunRot);
		// The sky atmosphere is lit by this light too, so keep enough intensity for a grey storm sky and take the
		// direct light off the scene with the diffuse and specular scales instead (no glitter, no hard shadows).
		const float Intensity = FMath::Max(CloudShade, 0.35f);
		ULightComponent* SunComp = Sun->GetLightComponent();
		SunComp->SetIntensity(SunIntensity * Intensity * FMath::Lerp(1.f, 0.002f, Night));
		// Perf 2: the diffuse and specular scales rebuild the light (MarkRenderStateDirty), and a rebuilt light starts its
		// virtual shadow map cache afresh: under a storm deck, where they follow the cloud shade, that was every frame.
		// They step by 0.04 instead (each step one ordinary uncached frame); in sunshine they sit at 1 as before.
		const float Direct = FMath::Clamp(CloudShade / Intensity, 0.f, 1.f);
		// docs/storm-sun-shadows/: under a closed storm deck the steps above left the scale resting at 0.04 where 0 is
		// wanted, and the light kept full shadows: a hard black boat shadow on the water in a downpour, about 3 ms on High.
		// The scale now snaps to exactly 0 (as it snaps to 1 in sunshine), and the sun's shadows go off once it has sat at
		// 0 for a few seconds, back the moment Direct rises (StormSunShadows.h). -SailingClassicSunShadows compares.
		const SailingSunShadows::EMode ShadowMode = StormSunShadowMode();
		SailingSunShadows::EChange ShadowChange = SailingSunShadows::EChange::None;
		if (ShadowMode == SailingSunShadows::EMode::Full)
		{
			ShadowChange = SunShadowRule.Update(GM->GetSimTime(), SunComp->DiffuseScale, Direct, bSunVisibilityFresh);
		}
		else
		{
			SunShadowRule.Reset();
		}
		// Keep the existing shadow timing and the storm sky's intensity floor.
		static SailingArgs::FCachedFlag FadeArg(TEXT("SailingStormWaterFade"));
		const bool bFade = FadeArg.Get() && ShadowMode == SailingSunShadows::EMode::Full;
		if (bFade && !WaterActor.IsValid())
		{
			TActorIterator<AWaterSurface> It(GetWorld());
			if (It) WaterActor = *It;
		}
		const float Fade = bFade ? SailingSunShadows::WaterFade(SunShadowRule, GM->GetSimTime(), Direct, Elevation) : 0.f;
		if (WaterActor.IsValid()) WaterActor->SetStormWaterFade(Fade);
		float NewDiffuse = 0.f;
		// The frame the shadows come back the scale stays at 0, so the shadows exist before any sunlight shows.
		if (ShadowChange != SailingSunShadows::EChange::TurnedOn
			&& SailingSunShadows::NextDiffuse(SunComp->DiffuseScale, Direct, ShadowMode != SailingSunShadows::EMode::Classic, NewDiffuse))
		{
			SunComp->SetDiffuseScale(NewDiffuse);
			SunComp->SetSpecularScale(FMath::Square(NewDiffuse));
		}
		bSunVisibilityFresh = false;
		if (ShadowChange != SailingSunShadows::EChange::None)
		{
			UE_LOG(LogSailing, Log, TEXT("Storm sun shadows %s at sim %.2f s: wanted direct %.3f, applied diffuse %.3f, cloud shade %.3f, sun elevation %.1f, water fade %.3f"),
				ShadowChange == SailingSunShadows::EChange::TurnedOn ? TEXT("ON") : TEXT("OFF"), GM->GetSimTime(), Direct, SunComp->DiffuseScale, CloudShade, Elevation, Fade);
		}
		// Perf 3: two more setters rebuild the light the same way (the engine marks its render state dirty whenever the
		// value changes), and both follow the cloud shade, which the weather map moves a little every frame while the
		// clouds drift. A rebuilt light starts its virtual shadow map cache afresh, so every frame redrew every caster:
		// about 4 ms of render thread on the PC's parked soak, climbing as the sun's shadows lengthened (the +2 ms/h
		// frame-time drift; with the clock frozen the shade stopped moving and the drift went). They step by 0.04 like
		// the scales above, and snap to their sunshine value exactly.
		auto Stepped = [](float Current, float Want) { return FMath::Abs(Current - Want) > 0.04f || (Want >= 1.f && Current < 1.f); };
		// The haze and rain under a storm deck aren't sunlit: no glowing white fog (volumetric fog has no cloud shadow).
		const float Scatter = FMath::Clamp(CloudShade * 1.2f, 0.05f, 1.f);
		if (Stepped(SunComp->VolumetricScatteringIntensity, Scatter)) SunComp->SetVolumetricScatteringIntensity(Scatter);
		// Once the sun is down it casts no shadows, and the clouds' shadow rays toward it (which run the whole layer
		// when the light skims the horizon: night ran at two-thirds of day's frame rate) get only a few samples.
		// shadows from a sun within 2 degrees of the horizon are too long to see; none while a storm deck takes all the
		// direct sun (docs/storm-sun-shadows/)
		const bool bShadows = Elevation > 2.0 && SunShadowRule.bOn;
		if (SunComp->CastShadows != bShadows) SunComp->SetCastShadows(bShadows);
		const int32 CloudShadowSamples = Elevation < 0.0 ? 4 : (Elevation < 10.0 ? 6 : 80); // 80: the engine default
		if (CloudShadowSamples != AppliedCloudShadowSamples)
		{
			AppliedCloudShadowSamples = CloudShadowSamples;
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.Shadow.ViewRaySampleMaxCount")))
			{
				Var->Set(float(CloudShadowSamples), ECVF_SetByCode);
			}
		}
		if (UDirectionalLightComponent* Dir = Cast<UDirectionalLightComponent>(SunComp))
		{
			const float Disk = FMath::Square(CloudShade);
			if (Stepped(Dir->AtmosphereSunDiskColorScale.R, Disk)) Dir->SetAtmosphereSunDiskColorScale(FLinearColor(Disk, Disk, Disk));
			// Visual V5: the layered clouds shade themselves (their bases are dark because the cloud above shadows them),
			// so they are lit by the undimmed sun: the scene's light is cut for the deck's shadow, the clouds' is not.
			// That is what gives a storm its form: a lit shelf face and anvil top over a dark base.
			const float CloudLight = bLayeredClouds ? FMath::Clamp(1.f / FMath::Max(Intensity, 0.05f), 1.f, 4.f) : 1.f;
			// In 3% steps (perf-2): this rebuilds the light too, and its shadow cache with it.
			if (!Dir->CloudScatteredLuminanceScale.Equals(FLinearColor(CloudLight, CloudLight, CloudLight), 0.03f * CloudLight))
			{
				Dir->CloudScatteredLuminanceScale = FLinearColor(CloudLight, CloudLight, CloudLight);
				Dir->MarkRenderStateDirty();
			}
		}
	}
	if (CloudMaterial)
	{
		// W8: the sun as the shelf cloud's lit face sees it (M_CloudLayers emits it there): the luminance of a white
		// diffuser in the undimmed sun (the clouds get the undimmed sun, CloudScatteredLuminanceScale), warmer and
		// dimmer as it nears the horizon (the atmosphere's reddening, roughly).
		const float Low = 1.f - FMath::SmoothStep(4.f, 25.f, float(Elevation));
		const FLinearColor Tint = FMath::Lerp(FLinearColor(1.f, 0.97f, 0.93f), FLinearColor(1.f, 0.62f, 0.38f), Low) * (1.f - 0.6f * Low);
		const float Lum = Elevation > 0.0 ? SunIntensity / PI * (1.f - Night) : 0.f;
		const double E = Elevation * kDegToRad, A = Azimuth * kDegToRad;
		CloudMaterial->SetVectorParameterValue(TEXT("SunLum"), FLinearColor(Tint.R * Lum, Tint.G * Lum, Tint.B * Lum, float(FMath::Sin(E))));
		CloudMaterial->SetVectorParameterValue(TEXT("SunDir"), FLinearColor(float(FMath::Cos(E) * FMath::Cos(A)), float(FMath::Cos(E) * FMath::Sin(A)), float(FMath::Sin(E)), 0.f));
	}
	if (SkyLightActor)
	{
		// Under a storm's deck the whole sky is darker, not brighter: illuminance under a shelf cloud falls by one to two
		// orders of magnitude (Phase 8: STORM-001, SQ-001, C30-S-001 all go grey-dark as it passes over).
		// docs/overcast-brightness/: under a closed deck, a quarter. Lit from the glowing deck at full strength the ground
		// read about half the deck's brightness (a lawn's albedo is a fifth): grass, trees and water as bright as an overcast
		// that photos show near white over them. Measured against the G5 overcast shore (deck to trees about 9:1 there).
		SceneAmbient = FMath::Lerp(1.f, kDeckSkyLight, ClosedDeck(W)) * (1.f - 0.6f * float(W.CloudDarkness)) * FMath::Lerp(1.f, 0.08f, Night);
		SkyLightActor->GetLightComponent()->SetIntensity(SkyIntensity * SceneAmbient);
		SkyLightActor->GetLightComponent()->SetLightColor(FMath::Lerp(FLinearColor::White, FLinearColor(0.55f, 0.65f, 1.f), Night));
	}
}

void ASailingEnvironment::UpdateClouds(float DeltaSeconds)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FWeatherState& W = GM->GetWeatherState();
	if (CloudMaterial)
	{
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), FMath::Lerp(-0.2f, 0.6f, float(W.CloudCover)));
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), FMath::Lerp(0.007f, 0.016f, float(W.CloudDarkness)));
		CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), 0.85f * float(W.CloudDarkness));
	}
	if (Clouds)
	{
		if (UVolumetricCloudComponent* C = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (bLayeredClouds)
			{
				// docs/storm-high/: under a storm deck on High the clouds take fewer samples, shadow rays at half and the view
				// ray capped at 56 (from 80), easing in with the deck's darkness. The sun hardly reaches a deck that dark
				// (the shelf's face is lit by emission, not scattering), so its shadow rays decide little, and a dense grey
				// mass seen through rain shows no grain at 56 (2.5 ms of the storm view's 23.4 at full resolution; its stills
				// the same to within the rain's variance). The approach, with the lit shelf in a clear sky, keeps them all.
				// Since docs/slip-clouds/ fair weather on High starts lighter (view 0.65, shadow 0.5) and this block eases the
				// view scale back to 1 under the deck, so the storm samples as before (view 1 up to 56, shadow 0.5).
				// -SailingFullStormSamples compares (ApplyTierCloudScales gives it 1 and 1 with the tier's 80 cap);
				// -SailingCloudScale / -SailingCloudSamples (measuring) leave it alone.
				static SailingArgs::FCachedFlag FullStormArg(TEXT("SailingFullStormSamples"));
				const bool bMeasuringClouds = FCString::Strifind(SailingArgs::Dev(), TEXT("SailingCloudScale=")) != nullptr
					|| FCString::Strifind(SailingArgs::Dev(), TEXT("SailingCloudSamples=")) != nullptr;
				if (USailingSettings::Get()->Quality == ESailingQuality::High && !bMeasuringClouds && !FullStormArg.Get())
				{
					const float Storm = FMath::SmoothStep(0.4f, 0.75f, float(W.CloudDarkness));
					// docs/slip-clouds/: fair weather now starts from High's lighter scales (view 0.65, shadow 0.5); under the
					// deck the view scale eases back to 1 so the storm keeps exactly its old samples (scale 1, up to 56), and the
					// shadow rays stay at the storm's 0.5.
					const float FairShadow = CloudShadowSampleScale(ESailingQuality::High), FairView = CloudViewSampleScale(ESailingQuality::High);
					const float ShadowScale = FMath::RoundToFloat(FMath::Lerp(FairShadow, FMath::Min(FairShadow, 0.5f), Storm) * 10.f) / 10.f;   // 0.1 steps: a set rebuilds the proxy
					const float ViewScale = FMath::RoundToFloat(FMath::Lerp(FairView, 1.f, Storm) * 20.f) / 20.f;   // 0.05 steps
					// (Against the live values, not a cache: the tier's settings may be applied again under it.)
					if (!FMath::IsNearlyEqual(C->ShadowViewSampleCountScale, ShadowScale)) C->SetShadowViewSampleCountScale(ShadowScale);
					if (!FMath::IsNearlyEqual(C->ViewSampleCountScale, ViewScale)) C->SetViewSampleCountScale(ViewScale);
					const int32 ViewMax = FMath::RoundToInt(FMath::Lerp(80.f, 56.f, Storm));
					static IConsoleVariable* ViewMaxVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"));
					if (ViewMaxVar && ViewMaxVar->GetInt() != ViewMax)
					{
						ViewMaxVar->Set(float(ViewMax), ECVF_SetByCode);
						UE_LOG(LogSailing, Log, TEXT("Storm clouds: shadow samples x%.1f, view samples up to %d (cloud darkness %.2f)"), ShadowScale, ViewMax, W.CloudDarkness);
					}
				}
				// Storm Lumen (docs/storm-lumen/): under the storm deck the light is its flat overcast, and Lumen's diffuse GI
				// adds nothing the skylight doesn't show (the storm view's stills the same), for about 1.7 ms of its GPU
				// frame on High (44.7-45.6 to 46.9-47.7 fps, one session, Nov 2 2026). Off past 0.7 cloud darkness, back
				// on under 0.6 so the edge doesn't flicker; High only (Ultra keeps it, Medium and Low have no Lumen GI to
				// spare). -SailingFullStormLumen compares.
				// Switched per view since Dec 2026 (StormLumen.h): the scalability variable rebuilt every component's render
				// state at each switch (frames of 92-167 ms); -SailingClassicStormLumen brings that route back to compare.
				static SailingArgs::FCachedFlag FullStormLumenArg(TEXT("SailingFullStormLumen"));
				const bool bStormTier = USailingSettings::Get()->Quality == ESailingQuality::High && !FullStormLumenArg.Get();
				SetStormLumenOff(SailingStormLumen::WantOff(bStormTier, W.CloudDarkness, bStormLumenOff), W.CloudDarkness);
				// The tracer spans only the layers present: its samples go where the cloud is.
				double Base, Top;
				W.Sky.Span(Base, Top);
				C->SetLayerBottomAltitude(float(FMath::Max(0.0, Base - 0.05)));
				C->SetLayerHeight(float(FMath::Max(0.6, Top - Base + 0.1)));
				// Graphics G6: what the material needs to know its own march step (slab km, samples, the distance below
				// which the sample count drops in proportion, the tracing cap): it keeps each step's optical depth bounded.
				if (CloudMaterial)
				{
					static IConsoleVariable* MaxCount = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"));
					static IConsoleVariable* FullAt = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount"));
					const float Samples = FMath::Max(2.f, FMath::Min(UVolumetricCloudComponent::BaseViewRaySampleCount * C->ViewSampleCountScale,
						MaxCount ? MaxCount->GetFloat() : 96.f));
					CloudMaterial->SetVectorParameterValue(TEXT("Tracer"), FLinearColor(C->LayerHeight, Samples, FullAt ? FullAt->GetFloat() : 15.f, C->TracingMaxDistance));
					static IConsoleVariable* ShadowMax = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.Shadow.ViewRaySampleMaxCount"));
					const float ShadowSamples = FMath::Max(2.f, FMath::Min(UVolumetricCloudComponent::BaseShadowRaySampleCount * C->ShadowViewSampleCountScale,
						ShadowMax ? ShadowMax->GetFloat() : 80.f));
					CloudMaterial->SetVectorParameterValue(TEXT("TracerShadow"), FLinearColor(C->ShadowTracingDistance, ShadowSamples, 0.f, 0.f));
				}
			}
			else
			{
				C->SetLayerBottomAltitude(kCloudBaseKm);
				C->SetLayerHeight(FMath::Max(1.f, float(W.CloudTopKm) - kCloudBaseKm));
			}
		}
	}
	if (PostProcess)
	{
		// Eyes and cameras adapt only part of the way to the gloom under a storm: the scene should read dark (every storm
		// reference does), so hold exposure a stop and a half under where auto exposure would take it at full darkness.
		if (!UsesPhysicalCamera(USailingSettings::Get()->Quality)) // the physical camera meters the gloom itself
		{
			PostProcess->Settings.bOverride_AutoExposureBias = true;
			// (No half-stop lift in clear air: docs/exposure-choice/.)
			PostProcess->Settings.AutoExposureBias = -1.5f * float(W.CloudDarkness) + USailingSettings::Get()->BrightnessBias();   // + Settings > Brightness
			float FixedEV = 0.f;
			if (FixedExposureArg(FixedEV))   // -SailingEV (film mode), as on the physical camera's tiers
			{
				PostProcess->Settings.bOverride_AutoExposureMinBrightness = PostProcess->Settings.bOverride_AutoExposureMaxBrightness = true;
				PostProcess->Settings.AutoExposureMinBrightness = PostProcess->Settings.AutoExposureMaxBrightness = FixedEV;
				PostProcess->Settings.AutoExposureBias = 0.f;
			}
		}
		// Under the deck the light is grey, not blue: the sky's blue comes from above the cloud and never reaches the
		// lake (Phase 8 blind test: the storm frames read as a clear dusk). Fair-weather days are untouched.
		// (Not at night, docs/night-clouds/: under the deck then the light is the towns', warm off its base, and the grey cut
		// it to a colourless sheet.)
		// Feedback #24: grey, but with the storm's contrast and a cold cast in the shadows (StormGradeFor;
		// -SailingClassicStormGrade is the old saturation-only grade).
		static SailingArgs::FCachedFlag ClassicStormGrade(TEXT("SailingClassicStormGrade"));
		const FStormGrade Grade = StormGradeFor(StormGradeAmount(W.CloudDarkness, NightAmount), ClassicStormGrade.Get(), EnvOceanLook(GetWorld()));
		FPostProcessSettings& PP = PostProcess->Settings;
		PP.bOverride_ColorSaturation = PP.bOverride_ColorContrast = PP.bOverride_ColorGainShadows = PP.bOverride_ColorGainMidtones = true;
		// A low sun lights both the clouds and their reflection. Ease the
		// red channel as the direct beam reddens, leaving storms and the
		// night grade alone. Apply the same response on the sail and water.
		const float LowBeam = GM->GetLake().AtmosphereProfile.FairCloudMix *
			(1.f - FMath::SmoothStep(1.f, 13.f, SunElevationDeg)) *
			FMath::SmoothStep(-3.f, 0.f, SunElevationDeg) * (1.f - ClosedDeck(W)) *
			(1.f - FMath::SmoothStep(0.1f, 0.5f, float(W.CloudDarkness)));
		PP.ColorSaturation = FVector4(1.f - 0.12f * LowBeam, 1.f, 1.f, Grade.Saturation * (1.f - 0.17f * LowBeam));
		PP.ColorContrast = FVector4(1.f, 1.f, 1.f, Grade.Contrast);
		PP.ColorGainShadows = Grade.ShadowGain;
		PP.ColorGainMidtones = Grade.MidtoneGain;
	}
}

void ASailingEnvironment::AdvanceRainSheets()
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	// The rain a storm draws falls in its outflow (behind the front): the sheets go with the outflow there, at its gustiness.
	// Without a front, the session's wind. (The near layers' lean still follows the session's wind.)
	const bool bOutflow = W.Front.bActive;
	const double FromDeg = bOutflow ? W.Front.OutflowFromDegrees : W.Wind.FromDegrees;
	const double Knots = bOutflow ? W.Front.OutflowKnots : W.Wind.SpeedKnots;
	const double Intensity = bOutflow ? W.Front.OutflowGustIntensity : W.Wind.GustIntensity;
	SheetFromRad = FromDeg * kDegToRad;
	SheetDirX = -FMath::Cos(SheetFromRad);
	SheetDirY = -FMath::Sin(SheetFromRad);
	SheetSpeedMs = FMath::Max(Knots, 0.0) * kKnot;
	SheetGustMs = float(FMath::Max(Intensity, 0.0) * SheetSpeedMs);
	// Held for photo mode the clock stops with the world (no sim time passes). -SailingRainSheetFreeze holds it at 0 (the
	// bands stay put in the world: the control run that tells the field's travel from the camera's or a card's motion).
	static SailingArgs::FCachedFlag FreezeSheetsArg(TEXT("SailingRainSheetFreeze"));
	if (!FreezeSheetsArg.Get()) SheetClock.Advance(GM->GetSimTime(), SheetSpeedMs);
	// -SailingRainSheets=0: the curtains' old card-fixed veil (main's picture). -SailingRainSheetDepth=<f>: one depth whatever
	// the gusts (0 even, 0.5 three to one), for the look ladder.
	static SailingArgs::FCachedFlag DebugSheetsArg(TEXT("SailingDebugRainSheets"));
	int32 SheetsOn = 1;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingRainSheets="), SheetsOn);
	float DepthArg = -1.f;
	const bool bDepthArg = FParse::Value(SailingArgs::Dev(), TEXT("SailingRainSheetDepth="), DepthArg);
	CurtainDepth = SheetsOn == 0 ? -1.f : bDepthArg ? FMath::Clamp(DepthArg, 0.f, 0.95f) : DebugSheetsArg.Get() ? 1.f
		: SailingRain::CurtainSheetDepth(SheetGustMs);
	// -SailingRainSheetCells="<a m>,<b m>[,<bend m>]": the two noise cells and the bend, for the look ladder (quote it).
	SheetCellA = SailingRain::CurtainCellAM;
	SheetCellB = SailingRain::CurtainCellBM;
	SheetBend = SailingRain::CurtainBendM;
	FString Cells;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingRainSheetCells="), Cells, false))
	{
		TArray<FString> Parts;
		Cells.Replace(TEXT("\""), TEXT("")).ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 2)
		{
			SheetCellA = FMath::Clamp(FCString::Atof(*Parts[0]), 50.f, 3000.f);
			SheetCellB = FMath::Clamp(FCString::Atof(*Parts[1]), 50.f, 6000.f);
		}
		if (Parts.Num() >= 3) SheetBend = FMath::Clamp(FCString::Atof(*Parts[2]), 0.f, 2000.f);
	}
	if (DebugSheetsArg.Get() || FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugRain")))
	{
		const int64 Second = int64(FMath::FloorToDouble(GM->GetSimTime()));
		if (Second != SheetDebugSecond)
		{
			SheetDebugSecond = Second;
			SAIL_LOG(Display, TEXT("Rain sheets: t %lld s, %s wind from %.0f deg at %.1f m/s, gusts %.2f m/s, travel %.0f m (near %.0f, far %.0f), curtain depth %.2f, cells %.0f/%.0f m, bend %.0f m%s"),
				Second, bOutflow ? TEXT("outflow") : TEXT("session"), FromDeg, SheetSpeedMs, SheetGustMs, SheetClock.TravelM,
				SheetClock.Wrapped(SailingRain::SheetRepeatM), SheetClock.Wrapped(SailingRain::CurtainSheetRepeatM), CurtainDepth,
				SheetCellA, SheetCellB, SheetBend,
				SheetsOn == 0 ? TEXT(" (off: old veil)") : DebugSheetsArg.Get() ? TEXT(" (debug paint)") : TEXT(""));
			// Where the drawn curtains are (they never move: 2 km world cells, only turned to face the camera), and the camera.
			const APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
			const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamMgr ? CamMgr->GetCameraLocation() : FVector::ZeroVector);
			const double CamYaw = CamMgr ? CamMgr->GetCameraRotation().Yaw : 0.0;
			FString List;
			for (const FRainCurtain& C : Curtains)
			{
				const double Dx = C.X - Cam.X, Dy = C.Y - Cam.Y;
				const double Brg = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(Dy, Dx)) + 360.0, 360.0);
				const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
				// The same Amount UpdateRainCurtains gives the card (the debug paint ignores it past 0.001).
				const double Amt = FStormRain::Amount(C.Rate) * FMath::SmoothStep(700.0, 2500.0, D) * (1.0 - FMath::SmoothStep(22000.0, 26000.0, D))
					* FMath::SmoothStep(0.0, 1.0, C.Show);
				List += FString::Printf(TEXT(" [%.0f/%.1f N%.0f E%.0f a%.2f]"), Brg, D / 1000.0, C.X, C.Y, Amt);
			}
			SAIL_LOG(Display, TEXT("Rain sheets: camera N %.0f E %.0f m yaw %.1f%s, %d curtains [bearing deg/km, centre N E m, amount]:%s"), Cam.X, Cam.Y, CamYaw,
				FreezeSheetsArg.Get() ? TEXT(" (clock frozen)") : TEXT(""), Curtains.Num(), *List);
		}
	}
}

void ASailingEnvironment::UpdateRain(const FVector& CameraPos)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FWeatherState& W = GM->GetWeatherState();
	// W5b: the rain where the camera is (a storm's falls under its core, not everywhere at once).
	const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), CameraPos);
	const double RainHere = GM->GetRainAt(CamMap.X, CamMap.Y);
	const bool bRaining = RainHere > 0.01;
	if (LensMaterial && PostProcess)
	{
		// Settings > Graphics > Water on the lens (storm look): the blendable stays, its weight follows the setting
		// (a blendable at weight 0 is not drawn).
		const float LensWeight = USailingSettings::Get()->bLensWater ? 1.f : 0.f;
		for (FWeightedBlendable& Blend : PostProcess->Settings.WeightedBlendables.Array)
			if (Blend.Object == LensMaterial) Blend.Weight = LensWeight;
	}
	if (LensMaterial)
	{
		// The air over the glass: the wind less the camera's own motion, in screen axes (+y down), with gravity.
		const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 1e-3f);
		// Feedback #28: a cut, teleport, origin rebase or the first frame is no air (it made half the drops blink).
		const FVector CamVel = SailingLens::LensCameraVelocity((CameraPos - LastCameraPos) / CmPerMeter, Dt);
		LastCameraPos = CameraPos;
		const double From = W.Wind.FromDegrees * kDegToRad;
		const FVector Air = FVector(-FMath::Cos(From), -FMath::Sin(From), 0.0) * (W.Wind.SpeedKnots * kKnot) - CamVel.GetClampedToMaxSize(30.0);
		FVector Right(0, 1, 0), Up(0, 0, 1);
		if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator R = Cam->GetCameraRotation();
			Right = FRotationMatrix(R).GetUnitAxis(EAxis::Y);
			Up = FRotationMatrix(R).GetUnitAxis(EAxis::Z);
		}
		const FVector2f Screen(float(FVector::DotProduct(Air, Right)), float(-FVector::DotProduct(Air, Up)) + 3.f);
		// The air's whole speed (head-on air dries and moves drops too), with gravity's 3 m/s; both low-passed over 2 s so a
		// turn of the camera, the boat's pitch or the buffet don't fade the drops in and out together (feedback #28).
		LensAir.Update(Screen, float(FMath::Sqrt(Air.SizeSquared() + 9.0)), Dt);
		float Spray = 0.f;
		for (TActorIterator<AWaterSurface> It(GetWorld()); It; ++It) Spray = It->GetLensSpray();
		// Veyrholm 69 wipers: behind the swept windscreen the lens sees less of the rain and spray.
		float Exposure = 1.f;
		const ASailboatPawn* WiperPawn = Cast<ASailboatPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (WiperPawn && WiperPawn->HasWipers())
			Exposure = HR69Wipers::LensExposure(WiperPawn->GetActorTransform().InverseTransformPosition(CameraPos));
		LensMaterial->SetScalarParameterValue(TEXT("Rain"), float(RainHere) * Exposure);
		LensMaterial->SetScalarParameterValue(TEXT("Spray"), Spray * Exposure);
		LensMaterial->SetVectorParameterValue(TEXT("WindScreen"), FLinearColor(LensAir.Screen.X, LensAir.Screen.Y, LensAir.Speed, 0.f));
	}
	const int32 Drawn = RainLayersDrawn();
	{
		// RainBlur.h: the motion blur goes as the streaks come (the same rain value and the same test that shows the layers
		// and the drop box below), eased over a second; ApplyCameraLook reads it on the next frame.
		const bool bStreaks = bRaining && (Drawn > 0 || RainDropsMid != nullptr);
		RainBlurTerm = SailingRainBlur::Step(RainBlurTerm, SailingRainBlur::Target(float(RainHere), bStreaks && !bRainAfterBlur), GetWorld()->GetDeltaSeconds(), !bRainBlurSeeded);
		bRainBlurSeeded = true;
	}
	// -SailingDebugRain: once a sim second, what the rain round the camera is doing (is it raining here, how strong, which
	// layers draw), for stills where the rain can't be seen.
	static SailingArgs::FCachedFlag DebugRainArg(TEXT("SailingDebugRain"));
	bool bLogLayers = false;
	if (DebugRainArg.Get())
	{
		const int64 Second = int64(FMath::FloorToDouble(GM->GetSimTime()));
		if (Second != RainDebugSecond)
		{
			RainDebugSecond = Second;
			bLogLayers = true;
			if (bContinuousRain)
			{
				SAIL_LOG(Display, TEXT("Rain debug: t %lld s, continuous, %d layers drawn, %d drops, rain %.3f gain %.2f, ambient %.3f, flash %.2f"),
					Second, Drawn, RainDrops->GetInstanceCount(), RainHere, RainDebugGain, SceneAmbient, Flash);
			}
			else
			{
				SAIL_LOG(Display, TEXT("Rain debug: t %lld s, rain here %.3f (%s), %s, %d layers drawn, strength near %.3f, gain %.2f, ambient %.3f, flash %.2f, add light %.0f lift %.2f veil %.2f"),
					Second, RainHere, bRaining ? TEXT("raining") : TEXT("dry: hidden"), bClassicRain ? TEXT("classic") : TEXT("v2"), Drawn,
					float(RainHere) * (bClassicRain ? 0.35f : SailingRain::LayerAt(0, bRainBoldNear).Opacity) * RainDebugGain, RainDebugGain,
					SceneAmbient, Flash, bClassicRain ? 0.f : RainAddLight, RainLift, RainVeil);
			}
			static SailingArgs::FCachedFlag ClassicRainBlurArg(TEXT("SailingClassicRainBlur"));
			const bool bPhysical = UsesPhysicalCamera(USailingSettings::Get()->Quality);
			const float Base = bPhysical ? SailingRainBlur::LookAmount : SailingRainBlur::EngineAmount;
			SAIL_LOG(Display, TEXT("Rain blur: t %lld s, term %.2f, view amount %.3f (%s, %s), Motion blur row in effect %d"),
				Second, RainBlurTerm, SailingRainBlur::ViewAmount(Base, RainBlurTerm, ClassicRainBlurArg.Get()),
				bPhysical ? TEXT("look 0.25") : TEXT("Low, engine 0.5"), bRainAfterBlur ? TEXT("rain after blur") : ClassicRainBlurArg.Get() ? TEXT("classic: blur kept in rain") : TEXT("off in rain"),
				USailingSettings::Get()->BlurRow());
		}
	}
	for (int32 I = 0; I < RainLayers.Num(); ++I)
		if (RainLayers[I]) RainLayers[I]->SetVisibility(bRaining && I < Drawn);
	if (RainDrops) RainDrops->SetVisibility(bRaining && RainDropsMid != nullptr);
	if (bContinuousRain && RainDropsMid)
	{
		// Integrate wind instead of multiplying the latest gust by the whole simulation age.
		// Wrap in double precision before uploading to the GPU. Box size in metres.
		constexpr double Box = 16.0;
		const double Time = GM->GetSimTime();
		const double Dt = Time - DropLastTime;
		const FVector CameraM = SailingFrame::ToMapCm(GetWorld(), CameraPos) * 0.01;
		const Vec3 Local = GM->GetWind().VelocityAt(Vec3(CamMap.X, CamMap.Y, 10.0), Time);
		const FVector2D Wind(Local.X, Local.Y);
		FVector CameraVelocity = FVector::ZeroVector;
		if (DropLastTime < 0.0 || Dt < 0.0 || Dt > 1.0)
		{
			DropTravel = FVector2D::ZeroVector;
			DropGustPhase = 0.0;
		}
		else if (Dt > 1.e-6)
		{
			const FVector2D Step = (Wind + DropLastWind) * (0.5 * Dt);
			DropTravel.X = FMath::Fmod(DropTravel.X + Step.X, Box);
			DropTravel.Y = FMath::Fmod(DropTravel.Y + Step.Y, Box);
			DropGustPhase = FMath::Fmod(DropGustPhase + Step.Size() * 0.4, 2.0 * UE_DOUBLE_PI);
			CameraVelocity = (CameraM - DropLastCamera) / Dt;
			if (CameraVelocity.SizeSquared() > 10000.0) CameraVelocity = FVector::ZeroVector; // cut
		}
		DropLastTime = Time;
		DropLastCamera = CameraM;
		DropLastWind = Wind;
		if (!bRaining) return;

		RainDrops->SetWorldLocation(CameraPos);
		RainDropsMid->SetVectorParameterValue(TEXT("DropShift"), FLinearColor(
			float(FMath::Fmod(DropTravel.X - CameraM.X, Box)), float(FMath::Fmod(DropTravel.Y - CameraM.Y, Box)),
			float(FMath::Fmod(-CameraM.Z, Box)), float(Box)));
		RainDropsMid->SetVectorParameterValue(TEXT("Flow"), FLinearColor(
			float(Wind.X), float(Wind.Y), float(DropGustPhase), float(FMath::Fmod(Time, 96.0) / 96.0)));
		RainDropsMid->SetVectorParameterValue(TEXT("EyeVelocity"), FLinearColor(
			float(CameraVelocity.X), float(CameraVelocity.Y), float(CameraVelocity.Z), 0.f));
		RainDropsMid->SetScalarParameterValue(TEXT("Rain"), float(RainHere) * RainDebugGain);
		return;
	}
	if (!bRaining || RainMids.Num() == 0)
	{
		return;
	}
	// Visual V5: the rain slants with the wind it falls through (drops fall at about 7 m/s): the sheet leans downwind.
	const double From = W.Wind.FromDegrees * kDegToRad;
	const double Speed = W.Wind.SpeedKnots * kKnot;
	FQuat Rot;
	{
		const FVector Down = FVector(-FMath::Cos(From) * Speed, -FMath::Sin(From) * Speed, -7.0).GetSafeNormal();
		const FQuat Lean = FQuat::FindBetweenNormals(FVector(0, 0, -1), Down);
		// Rain fell upward (Bean, Dec 1 2026): M_Rain's streaks run toward the cylinder's V = 0 end, which on the engine's
		// cylinder is its top. Turning the sheet over first (half a turn about X) puts that end at the bottom, so the drops
		// fall, head first, with their tails above them. The cylinder is centred on its pivot, so it stays where it was.
		Rot = Lean * FQuat(FVector(1, 0, 0), UE_DOUBLE_PI);
	}
	// Rain v2 gust sheets (RainV2.h): the wind's gust in eight sectors round the camera, and the bands' travel downwind.
	FLinearColor SheetA(1.f, 1.f, 1.f, 1.f), SheetB(1.f, 1.f, 1.f, 1.f);
	static SailingArgs::FCachedFlag NoSheetsArg(TEXT("SailingNoRainGust"));
	// -SailingDebugRainSheets: the travelling bands alone and deep (every sector held at the mean, half the columns filled
	// on every layer), to see that they are there and which way they march before judging their strength.
	static SailingArgs::FCachedFlag DebugSheetsArg(TEXT("SailingDebugRainSheets"));
	const bool bSheets = !bClassicRain && !NoSheetsArg.Get();
	const double Now = GM->GetSimTime();
	if (bSheets && !DebugSheetsArg.Get())
	{
		float F[SailingRain::SectorCount];
		const Sailing::FWindField& Wind = GM->GetWind();
		SailingRain::SectorFactors(CamMap.X, CamMap.Y, float(Speed),
			[&](double X, double Y) { return Wind.VelocityAt(Vec3(X, Y, 10.0), Now).LengthXY(); }, F);
		SheetA = FLinearColor(F[0], F[1], F[2], F[3]);
		SheetB = FLinearColor(F[4], F[5], F[6], F[7]);
	}
	// The bands travel downwind with the wind the rain is in, on the sheets' clock (AdvanceRainSheets: one wave with the far
	// curtains' bands, docs/rain-sheets), wrapped so the phase stays small.
	const FLinearColor SheetWind(float(SheetDirX), float(SheetDirY), float(SheetClock.Wrapped(SailingRain::SheetRepeatM)),
		bSheets ? (DebugSheetsArg.Get() ? SailingRain::SheetDebugDepth : SailingRain::SheetBandDepth) : 0.f);
	for (int32 I = 0; I < Drawn && I < RainMids.Num(); ++I)
	{
		const SailingRain::FLayer L = bClassicRain ? SailingRain::ClassicLayer(I) : SailingRain::LayerAt(I, bRainBoldNear);
		if (UStaticMeshComponent* C = RainLayers[I])
		{
			C->SetWorldLocation(CameraPos + FVector(0.f, 0.f, L.LiftM * 100.f));
			C->SetWorldRotation(Rot);
		}
		UMaterialInstanceDynamic* Mid = RainMids[I];
		if (!Mid) continue;
		Mid->SetScalarParameterValue(TEXT("Rain"), float(RainHere) * (bClassicRain ? 0.35f : L.Opacity) * RainDebugGain);
		if (bLogLayers)
		{
			// Is the layer really there: registered, visible, round the camera, its size, its material and the values the
			// material instance holds (read back), so a still with no streaks can tell "not drawn" from "drawn too faint".
			UStaticMeshComponent* C = RainLayers[I];
			float RainP = -1.f, LiftP = -1.f, AddP = -1.f;
			Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Rain")), RainP);
			Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Lift")), LiftP);
			Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("AddLight")), AddP);
			const UMaterialInterface* Used = C ? C->GetMaterial(0) : nullptr;
			const UMaterial* Base = Used ? Used->GetMaterial() : nullptr;
			SAIL_LOG(Display, TEXT("Rain debug layer %d: registered %d visible %d hidden-in-game %d, offset from camera %s m, scale %s, bounds radius %.1f m, material %s (base %s, translucent %d, two-sided %d), Rain %.3f AddLight %.0f Lift %.2f, on screen %.2f s ago"),
				I, int32(C && C->IsRegistered()), int32(C && C->IsVisible()), int32(C && C->bHiddenInGame),
				C ? *((C->GetComponentLocation() - CameraPos) / 100.0).ToCompactString() : TEXT("-"),
				C ? *C->GetComponentScale().ToCompactString() : TEXT("-"), C ? C->Bounds.SphereRadius / 100.f : 0.f,
				Used ? *Used->GetName() : TEXT("none"), Base ? *Base->GetName() : TEXT("none"),
				Used ? int32(Used->GetBlendMode() == BLEND_Translucent) : -1, Used ? int32(Used->IsTwoSided()) : -1, RainP, AddP, LiftP,
				C ? float(GetWorld()->GetTimeSeconds() - C->GetLastRenderTimeOnScreen()) : -1.f);
		}
		if (bClassicRain) continue;
		Mid->SetScalarParameterValue(TEXT("SheetOn"), bSheets ? 1.f : 0.f);
		// The outer layers lean far over at 35 kn (about 70 deg): their ends fade so no rim shows against the sky.
		Mid->SetScalarParameterValue(TEXT("EdgeFade"), 1.f);
		Mid->SetVectorParameterValue(TEXT("SheetA"), SheetA);
		Mid->SetVectorParameterValue(TEXT("SheetB"), SheetB);
		Mid->SetVectorParameterValue(TEXT("SheetWind"), SheetWind);
	}
	// The drop box: it follows the camera (only its bounds care), the drops fall and drift on the sim clock.
	if (RainDrops && RainDropsMid)
	{
		const double VX = -FMath::Cos(From) * Speed, VY = -FMath::Sin(From) * Speed, VZ = -double(SailingRain::NearFallMs);
		double Shift[3];
		SailingRain::DropShift(Now, VX, VY, VZ, Shift);
		const FVector Dir = FVector(VX, VY, VZ).GetSafeNormal();
		RainDrops->SetWorldLocation(CameraPos);
		RainDropsMid->SetVectorParameterValue(TEXT("DropShift"), FLinearColor(float(Shift[0]), float(Shift[1]), float(Shift[2]), SailingRain::DropBoxM * 100.f));
		RainDropsMid->SetVectorParameterValue(TEXT("DropDir"), FLinearColor(float(Dir.X), float(Dir.Y), float(Dir.Z), 0.f));
		RainDropsMid->SetScalarParameterValue(TEXT("Rain"), float(RainHere) * SailingRain::DropOpacity * RainDebugGain);
	}
}

void ASailingEnvironment::UpdateRainCurtains(const FVector& CameraPos, float DeltaSeconds)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !RainCurtains) return;
	// -SailingNoRainCurtains: without them (comparisons, the cost on the bench).
	static SailingArgs::FCachedFlag NoCurtainsArg(TEXT("SailingNoRainCurtains"));
	const bool bOff = NoCurtainsArg.Get();
	if (bOff)
	{
		RainCurtains->SetVisibility(false);
		return;
	}
	const FWeatherState& W = GM->GetWeatherState();
	const double Now = GM->GetSimTime();
	const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), CameraPos);   // the rain field is in the map frame
	const double Cx = CamMap.X, Cy = CamMap.Y;
	constexpr double Cell = 2000.0, Reach = 26000.0;
	CurtainClock -= DeltaSeconds;
	if (CurtainClock <= 0.f)
	{
		// Twice a second: the rain field over a world grid of 2 km cells round the camera; the rainiest, nearest cells get a
		// curtain (cells stay put in the world, so curtains don't swim as the camera moves).
		CurtainClock = 0.5f;
		// docs/rain-sheets: a curtain entering or leaving the picked set used to pop on or off at full strength within a frame.
		// Now it fades in over CurtainFadeSeconds and a dropped one fades out (kept, not re-picked, until it is gone);
		// -SailingRainCurtainPop is the old pop.
		TArray<FRainCurtain> Before = MoveTemp(Curtains);
		Curtains.Reset();
		if (W.bStormRain)
		{
			int32 MaxCurtains = USailingSettings::Get()->Quality == ESailingQuality::Low ? 16 : 32;
			// -SailingRainCurtains=<n>: another cap, for measuring (docs/storm-cost/).
			int32 CapArg = 0;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingRainCurtains="), CapArg) && CapArg > 0) MaxCurtains = CapArg;
			const int64 I0 = int64(FMath::FloorToDouble(Cx / Cell)), J0 = int64(FMath::FloorToDouble(Cy / Cell));
			const int32 R = int32(Reach / Cell);
			TArray<TPair<double, FRainCurtain>> Scored;
			for (int32 DI = -R; DI <= R; ++DI)
			{
				for (int32 DJ = -R; DJ <= R; ++DJ)
				{
					const int64 I = I0 + DI, J = J0 + DJ;
					const uint32 H = HashCombine(GetTypeHash(I), GetTypeHash(J * 7919));
					FRainCurtain C;
					C.Cell = (uint64(uint32(int32(I))) << 32) | uint64(uint32(int32(J)));
					C.Seed = (H % 1000u) / 1000.0;
					C.X = (I + 0.5) * Cell + ((H >> 10) % 1000u / 1000.0 - 0.5) * 900.0;
					C.Y = (J + 0.5) * Cell + ((H >> 20) % 1000u / 1000.0 - 0.5) * 900.0;
					const double D = FMath::Sqrt(FMath::Square(C.X - Cx) + FMath::Square(C.Y - Cy));
					if (D > Reach) continue;
					C.Rate = W.RainRateAt(C.X, C.Y, 0.0, Now);
					if (C.Rate < 3.0) continue;
					Scored.Add({ FStormRain::Amount(C.Rate) / (1.0 + D / 8000.0), C });
				}
			}
			Scored.Sort([](const TPair<double, FRainCurtain>& A, const TPair<double, FRainCurtain>& B) { return A.Key > B.Key; });
			for (int32 K = 0; K < FMath::Min(MaxCurtains, Scored.Num()); ++K) Curtains.Add(Scored[K].Value);
			// Storm sky fix: each curtain is lit by what reaches it through the deck above it (toward the sun), not by the
			// open sky's light: under the shelf and core a veil read as a pale grey wall, lighter than the sea (game-04).
			const FGustFront& F = W.Front;
			for (FRainCurtain& C : Curtains)
			{
				C.Shade = SunDirection.Z > 0.0 ? LastWeatherMap.SunTransmittance(W.Sky, F, F.SpeedMs * (Now - F.StartTime), GM->GetWeatherTime(),
					C.X, C.Y, SunDirection.X, SunDirection.Y, SunDirection.Z) : 1.0;
			}
		}
		// The fade (also when the storm's rain ends: its curtains fade out rather than vanish). The first pick of the session
		// shows at once, so stills and benches that start in the storm see their curtains.
		if (bCurtainsPicked)
		{
			for (FRainCurtain& C : Curtains)
			{
				const FRainCurtain* Was = Before.FindByPredicate([&](const FRainCurtain& B) { return B.Cell == C.Cell; });
				C.Show = Was ? Was->Show : 0.0;
			}
			for (FRainCurtain& B : Before)
			{
				if (B.Show <= 0.0 || Curtains.ContainsByPredicate([&](const FRainCurtain& C) { return C.Cell == B.Cell; })) continue;
				B.bLeaving = true;
				Curtains.Add(B);
			}
		}
		bCurtainsPicked = true;
		if (RainCurtainMaterial)
		{
			// The storm's rain falls from the core's base; other rain from the stratus deck's.
			const double BaseM = W.Front.bActive && !W.bSquall ? FStormShape::CoreBaseM : FMath::Max(W.Sky[ECloudLayer::Stratus].BaseKm * 1000.0, 300.0);
			RainCurtainMaterial->SetScalarParameterValue(TEXT("RainBase"), float(BaseM));
		}
	}
	// docs/rain-sheets: the gust sheets' field (RainV2.h CurtainVeilAt), every frame (the travel moves).
	if (RainCurtainMaterial)
	{
		static SailingArgs::FCachedFlag DebugSheetsArg(TEXT("SailingDebugRainSheets"));
		const bool bDebug = DebugSheetsArg.Get() && CurtainDepth >= 0.f;
		RainCurtainMaterial->SetVectorParameterValue(TEXT("Sheets"), FLinearColor(float(SheetDirX), float(SheetDirY),
			float(SheetClock.Wrapped(SailingRain::CurtainSheetRepeatM)), CurtainDepth));
		RainCurtainMaterial->SetVectorParameterValue(TEXT("SheetShape"), FLinearColor(SheetCellA, SheetCellB, SheetBend, bDebug ? 1.f : 0.f));
		RainCurtainMaterial->SetScalarParameterValue(TEXT("SheetRepeat"), float(SailingRain::CurtainSheetRepeatM));
		RainCurtainMaterial->SetScalarParameterValue(TEXT("SheetBendCell"), SailingRain::CurtainBendCellM);
		// The debug paint: magenta, so the bands can't be taken for rain.
		if (bDebug) RainCurtainMaterial->SetVectorParameterValue(TEXT("RainColor"), FLinearColor(1.f, 0.f, 1.f, 1.f));
	}
	// Two instances per curtain (the veil, its foot), turned to face the camera every frame.
	const int32 Want = Curtains.Num() * 2;
	if (RainCurtains->GetInstanceCount() != Want)
	{
		RainCurtains->ClearInstances();
		for (int32 K = 0; K < Want; ++K) RainCurtains->AddInstance(FTransform::Identity, true);
	}
	RainCurtains->SetVisibility(Want > 0);
	if (Want == 0) return;
	const double BaseM = W.Front.bActive && !W.bSquall ? FStormShape::CoreBaseM : FMath::Max(W.Sky[ECloudLayer::Stratus].BaseKm * 1000.0, 300.0);
	// The foot runs ahead of the core toward where the storm is going.
	const double Move = W.Front.MoveDegrees * kDegToRad;
	const FVector FootShift = W.Front.bActive && !W.bSquall ? FVector(FMath::Cos(Move), FMath::Sin(Move), 0.0) * FStormRain::FootReachM : FVector::ZeroVector;
	static SailingArgs::FCachedFlag NoFadeArg(TEXT("SailingRainCurtainPop"));
	const double FadeStep = NoFadeArg.Get() ? 1.0 : FMath::Clamp(double(DeltaSeconds), 0.0, 0.25) / SailingRain::CurtainFadeSeconds;
	for (int32 K = 0; K < Curtains.Num(); ++K)
	{
		FRainCurtain& C = Curtains[K];
		C.Show = FMath::Clamp(C.Show + (C.bLeaving ? -FadeStep : FadeStep), 0.0, 1.0);
		const FVector P(C.X, C.Y, 0.0);
		FVector N = FVector(Cx, Cy, 0.0) - P;
		const double D = N.Size();
		N = D > 1.0 ? N / D : FVector(1, 0, 0);
		const FVector Up(0, 0, 1), Side = FVector::CrossProduct(Up, N);
		const FQuat Q(FMatrix(Side, Up, N, FVector::ZeroVector));
		// Near the camera the rain cylinders show the rain; far off the haze takes it.
		const double Fade = FMath::SmoothStep(700.0, 2500.0, D) * (1.0 - FMath::SmoothStep(22000.0, Reach, D));
		const double Amount = FStormRain::Amount(C.Rate) * Fade * FMath::SmoothStep(0.0, 1.0, C.Show);
		const FTransform Veil(Q, SailingFrame::FromMapCm(GetWorld(), (P + FVector(0, 0, 0.5 * BaseM)) * CmPerMeter), FVector(2200.0, BaseM, 1.0));
		const FTransform Foot(Q, SailingFrame::FromMapCm(GetWorld(), (P + FootShift + FVector(0, 0, 110.0)) * CmPerMeter), FVector(3300.0, 220.0, 1.0));
		RainCurtains->UpdateInstanceTransform(2 * K, Veil, true, false, true);
		RainCurtains->UpdateInstanceTransform(2 * K + 1, Foot, true, false, true);
		RainCurtains->SetCustomDataValue(2 * K, 0, float(Amount), false);
		RainCurtains->SetCustomDataValue(2 * K, 1, 0.f, false);
		RainCurtains->SetCustomDataValue(2 * K, 2, float(C.Seed), false);
		RainCurtains->SetCustomDataValue(2 * K + 1, 0, float(Amount * FMath::SmoothStep(15.0, 60.0, C.Rate)), false);
		RainCurtains->SetCustomDataValue(2 * K + 1, 1, 1.f, false);
		RainCurtains->SetCustomDataValue(2 * K + 1, 2, float(C.Seed), false);
		RainCurtains->SetCustomDataValue(2 * K, 3, float(C.Shade), false);
		RainCurtains->SetCustomDataValue(2 * K + 1, 3, float(C.Shade), false);
	}
	RainCurtains->MarkRenderStateDirty();
}

void ASailingEnvironment::UpdateSkyVariant()
{
	// -SailingUnderSwap=1 only (#923's Dec 9 design; the default since Dec 11 draws the full sky all session, docs/storm-underside/):
	// Medium and High draw the textured underside under a storm deck. Its code
	// costs the march even switched off (about 0.4 ms on High), so fair weather keeps the churn-only variant and the
	// sky takes the full one when a storm comes into play: at the start of a thunderstorm session, with a real day's
	// front or with new conditions from the menus, while the deck is still kilometres off (a storm sky's first front is
	// placed kFrontArrives ahead). It goes back only when the front is gone: new conditions, or a real day's storm window
	// closed (after kClear, when the storm layer is already empty), never while a deck is overhead. The same swap as the
	// water's ship wake variant (AWaterSurface::UpdateWaterVariant): a new instance with every value copied over.
	if (!bSkyStormSwap || !CloudMaterial) return;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	const bool bStormFront = W.Front.bActive && !W.bSquall;
	bool bWant = bSkyUnderside;
	if (bStormFront && W.Sky[ECloudLayer::Storm].Coverage > 0.0) bWant = true;
	else if (!bStormFront) bWant = false;
	if (bWant == bSkyUnderside) return;
	UMaterialInterface* NextParent = bWant ? SkyLayersFull.Get() : SkyLayersChurn.Get();
	UVolumetricCloudComponent* CloudComp = Clouds ? Clouds->FindComponentByClass<UVolumetricCloudComponent>() : nullptr;
	if (!NextParent || !CloudComp) return;
	const double Start = FPlatformTime::Seconds();
	UMaterialInstanceDynamic* Next = UMaterialInstanceDynamic::Create(NextParent, this);
	Next->CopyParameterOverrides(CloudMaterial);   // the weather map, cumulus tops and every value set so far
	CloudMaterial = Next;
	CloudComp->SetMaterial(CloudMaterial);
	bSkyUnderside = bWant;
	// The far clouds' panorama follows (the full cache keeps the still underside); it redraws column by column as before.
	UMaterialInterface* Cache = bWant ? SkyCacheFull.Get() : SkyCachePlain.Get();
	if (Cache)
	{
		CloudCacheVariant = Cache;
		if (CacheMaterial)
		{
			UMaterialInstanceDynamic* NextCache = UMaterialInstanceDynamic::Create(Cache, this);
			NextCache->CopyParameterOverrides(CacheMaterial);
			NextCache->SetScalarParameterValue(TEXT("CloudUnderside"), bWant ? 1.f : 0.f);
			CacheMaterial = NextCache;
			CacheColumn = 0;   // a panorama begun with the other variant starts over (it takes its values at column 0)
		}
	}
	SAIL_LOG(Display, TEXT("Sky variant: %s, %s (storm %s, %.2f ms)"), *NextParent->GetName(), Cache ? *Cache->GetName() : TEXT("no cache"),
		bWant ? TEXT("in play") : TEXT("gone"), (FPlatformTime::Seconds() - Start) * 1000.0);
}

void ASailingEnvironment::UpdateStormSky(const FVector& CameraPos, float DeltaSeconds)
{
	// docs/sky-churn/ (storm plan rank 2): the storm cloud churns and ragged scud races under its deck.
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	const double Now = GM->GetSimTime();
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CameraPos);
	const FGustFront& F = W.Front;

	// The textured underside on or off (CloudUnderside, copied to the sky cache) and its look numbers (CloudUnderA/B/C,
	// docs/storm-underside/): only the full variant has its code (PickSkyVariant). -SailingUnderside=0 turns it off in the
	// full one.
	if (CloudMaterial)
	{
		int32 UnderArg = bSkyUnderside ? 1 : 0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingUnderside="), UnderArg);
		CloudMaterial->SetScalarParameterValue(TEXT("CloudUnderside"), UnderArg != 0 ? 1.f : 0.f);
		const float* N = UnderNumbers();
		CloudMaterial->SetVectorParameterValue(TEXT("CloudUnderA"), SailingStormUnderside::Vector(N, 0));
		CloudMaterial->SetVectorParameterValue(TEXT("CloudUnderB"), SailingStormUnderside::Vector(N, 1));
		CloudMaterial->SetVectorParameterValue(TEXT("CloudUnderC"), SailingStormUnderside::Vector(N, 2));
	}

	// Churn. -SailingNoChurn compares; -SailingChurnSpeed=<m/s> sets the rise for look rounds (never past the hard cap).
	static SailingArgs::FCachedFlag NoChurnArg(TEXT("SailingNoChurn"));
	const double Churn = NoChurnArg.Get() ? 0.0 : SailingStormSky::ChurnAmount(W);
	if (CloudMaterial)
	{
		if (Churn > 0.0)
		{
			double Rise = SailingStormSky::RiseSpeedFor(F.SpeedMs + W.Wind.SpeedKnots * kKnot);
			double RiseArg = 0.0;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingChurnSpeed="), RiseArg)) Rise = RiseArg;
			// The underside drifts the way the outflow blows under it: along the front's travel, at its speed.
			const double Move = F.MoveDegrees * kDegToRad;
			const double Under = FMath::Max(F.SpeedMs, 4.0);
			SailingStormSky::FChurnClock Clock{ ChurnRise, ChurnUnderX, ChurnUnderY };
			Clock.Advance(DeltaSeconds, Rise, FMath::Cos(Move) * Under, FMath::Sin(Move) * Under);
			ChurnRise = Clock.Rise; ChurnUnderX = Clock.UnderX; ChurnUnderY = Clock.UnderY;
		}
		// x: the rise (m), y: the amount (0 off: the shader's blocks are skipped), zw: the underside's drift (m).
		CloudMaterial->SetVectorParameterValue(TEXT("Churn"), FLinearColor(float(ChurnRise), float(Churn), float(ChurnUnderX), float(ChurnUnderY)));
	}

	// Scud. -SailingNoScud compares; -SailingScudCards=<n> another count (measuring).
	static SailingArgs::FCachedFlag NoScudArg(TEXT("SailingNoScud"));
	int32 Cards = SailingStormSky::ScudCardsFor(USailingSettings::Get()->Quality);
	int32 CardsArg = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingScudCards="), CardsArg) && CardsArg >= 0) Cards = FMath::Min(CardsArg, 200);
	const bool bStorm = F.bActive && !W.bSquall;
	const double Gale = SailingStormSky::GaleScud(W);
	if (!ScudCards || !ScudMaterial || NoScudArg.Get() || Cards == 0 || (!bStorm && Gale <= 0.0))
	{
		if (ScudCards && ScudCards->GetInstanceCount() > 0) ScudCards->ClearInstances();
		if (ScudCards) ScudCards->SetVisibility(false);
		return;
	}
	const FVector2D V = SailingStormSky::ScudVelocity(W.Wind.SpeedKnots, W.Wind.FromDegrees);
	const double Dt = FMath::Clamp(double(DeltaSeconds), 0.0, 0.25);
	// Not wrapped: a wrap that isn't a whole number of cells moves every card at once, and a double keeps centimetres for
	// years at 25 m/s.
	ScudOffsetX += V.X * Dt;
	ScudOffsetY += V.Y * Dt;
	// (Wrapped every 1000 s: M_Scud's boil moves its noise 4 and 9 whole tiles in that time, so the wrap shows nothing.)
	ScudPhase = FMath::Fmod(ScudPhase + Dt, 1000.0);
	const double StormCover = FMath::Clamp(W.Sky[ECloudLayer::Storm].Coverage * 1.5, 0.0, 1.0);
	const double BaseM = bStorm ? FStormShape::ShelfBaseM : FMath::Max(W.Sky[ECloudLayer::Stratus].BaseKm * 1000.0, 300.0);
	const double FrontT = Now;
	TArray<SailingStormSky::FScudCard> Plan;
	SailingStormSky::PlanScud(Cam.X, Cam.Y, ScudOffsetX, ScudOffsetY, Cards, BaseM,
		[&](double X, double Y)
		{
			const double Storm = bStorm ? StormCover * SailingStormSky::StormScudAt(F.DistanceAhead(X, Y, FrontT)) : 0.0;
			return FMath::Max(Storm, Gale);
		}, Plan);
	// The sun reaching each card through the deck (as the rain curtains), by its cell, twice a second.
	auto CellKey = [](const SailingStormSky::FScudCard& C) { return (uint64(uint32(C.CellI)) << 32) | uint64(uint32(C.CellJ)); };
	auto ShadeOf = [&](const SailingStormSky::FScudCard& C)
	{
		return SunDirection.Z > 0.0 && bHasWeatherMap ? LastWeatherMap.SunTransmittance(W.Sky, F, F.SpeedMs * (Now - F.StartTime),
			GM->GetWeatherTime(), C.X, C.Y, SunDirection.X, SunDirection.Y, SunDirection.Z) : 1.0;
	};
	ScudShadeClock -= DeltaSeconds;
	if (ScudShadeClock <= 0.f)
	{
		ScudShadeClock = 0.5f;
		ScudShade.Reset();
		for (const SailingStormSky::FScudCard& C : Plan) ScudShade.Add(CellKey(C), ShadeOf(C));
	}
	else
	{
		// A card that came into the ring since the last refresh gets its own shade now (no jump at the next one).
		for (const SailingStormSky::FScudCard& C : Plan)
			if (!ScudShade.Contains(CellKey(C))) ScudShade.Add(CellKey(C), ShadeOf(C));
	}
	// A fixed instance count (the tier's cards): the plan's count changes as cards cross the ring's edge, and rebuilding the
	// ISM then re-adds every instance with empty custom data for a frame. Spare instances wait at the camera with zero scale
	// and no amount.
	if (ScudCards->GetInstanceCount() != Cards)
	{
		ScudCards->ClearInstances();
		for (int32 K = 0; K < Cards; ++K) ScudCards->AddInstance(FTransform::Identity, true);
	}
	ScudCards->SetVisibility(Plan.Num() > 0);
	if (Plan.Num() == 0) return;
	const int32 Spare = Cards - Plan.Num();
	for (int32 K = 0; K < Spare; ++K)
	{
		ScudCards->UpdateInstanceTransform(K, FTransform(FQuat::Identity, CameraPos, FVector::ZeroVector), true, false, true);
		ScudCards->SetCustomDataValue(K, 0, 0.f, false);
	}
	ScudMaterial->SetScalarParameterValue(TEXT("ScudPhase"), float(ScudPhase));
	const FVector CamMapCm = SailingFrame::ToMapCm(GetWorld(), CameraPos);
	for (int32 Pi = 0; Pi < Plan.Num(); ++Pi)
	{
		// Farthest first (after the spares): an ISM's translucent instances blend in index order, so the near cards draw
		// over the far ones.
		const int32 K = Spare + Pi;
		const SailingStormSky::FScudCard& C = Plan[Plan.Num() - 1 - Pi];
		const FVector P(C.X, C.Y, C.Z);
		// Facing the camera (the plane's +Z), its width level: a ragged sheet seen from wherever you are.
		FVector N = CamMapCm / CmPerMeter - P;
		N = N.SizeSquared() > 1.0 ? N.GetSafeNormal() : FVector(1, 0, 0);
		FVector Side = FVector::CrossProduct(FVector(0, 0, 1), N);
		Side = Side.SizeSquared() > 1e-6 ? Side.GetSafeNormal() : FVector(0, 1, 0);
		const FVector Up = FVector::CrossProduct(N, Side);
		const FQuat Q(FMatrix(Side, Up, N, FVector::ZeroVector));
		const FTransform T(Q, SailingFrame::FromMapCm(GetWorld(), P * CmPerMeter), FVector(C.Width, C.Height, 1.0));
		ScudCards->UpdateInstanceTransform(K, T, true, false, true);
		const double* Shade = ScudShade.Find(CellKey(C));   // always there (filled above)
		ScudCards->SetCustomDataValue(K, 0, float(C.Amount), false);
		ScudCards->SetCustomDataValue(K, 1, float(C.Seed), false);
		ScudCards->SetCustomDataValue(K, 2, float(C.Width), false);
		ScudCards->SetCustomDataValue(K, 3, float(C.Height), false);
		ScudCards->SetCustomDataValue(K, 4, float(Shade ? *Shade : 0.5), false);
	}
	ScudCards->MarkRenderStateDirty();
}

void ASailingEnvironment::UpdateRainWall(const FVector& CameraPos)
{
	// docs/storm-gloom/: seen from ahead of the storm, the air under its deck read as a lit, clear horizon (the gap under
	// the shelf, the horizon beneath the core: the height fog's inscatter, which takes no shadow from the deck). One long
	// card on the front's line under the core's leading edge, from the water to just under the shelf's base, unfogged and
	// lit by the sun through the deck (M_RainWall). It fades as the camera comes within a few kilometres of it: closer, the
	// haze and fog carry the storm's visibility (FWeatherState::LocalizeStorm). A marched gloom in the clouds looked the
	// same and cost 5 ms on the storm view (every view sample under the deck took shadow rays).
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !RainWall) return;
	static SailingArgs::FCachedFlag NoWallArg(TEXT("SailingNoRainWall"));
	const FWeatherState& W = GM->GetWeatherState();
	const FGustFront& F = W.Front;
	const double Now = GM->GetSimTime();
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CameraPos);
	constexpr double BehindM = 1200.0, TopM = 420.0, WidthM = 40000.0;
	const double CamAhead = F.bActive ? F.DistanceAhead(Cam.X, Cam.Y, Now) + BehindM : -1e9;
	const double Amount = F.bActive && !W.bSquall && !NoWallArg.Get()
		? FMath::Clamp(W.Sky[ECloudLayer::Storm].Coverage * 1.5, 0.0, 1.0) * FMath::SmoothStep(1500.0, 3500.0, CamAhead) : 0.0;
	RainWall->SetVisibility(Amount > 0.01);
	if (Amount <= 0.01) return;
	if (RainWall->GetInstanceCount() != 1)
	{
		RainWall->ClearInstances();
		RainWall->AddInstance(FTransform::Identity, true);
	}
	// On the front's line BehindM behind it, abeam of the camera, facing the way the storm moves.
	const double A = F.MoveDegrees * kDegToRad;
	const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.0);
	const FVector At = FVector(Cam.X, Cam.Y, 0.0) - Dir * CamAhead;
	const FVector Up(0, 0, 1), Side = FVector::CrossProduct(Up, Dir);
	const FQuat Q(FMatrix(Side, Up, Dir, FVector::ZeroVector));
	RainWall->UpdateInstanceTransform(0, FTransform(Q, SailingFrame::FromMapCm(GetWorld(), (At + FVector(0, 0, 0.5 * TopM)) * CmPerMeter),
		FVector(WidthM, TopM, 1.0)), true, false, true);
	const double Shade = SunDirection.Z > 0.0 ? LastWeatherMap.SunTransmittance(W.Sky, F, F.SpeedMs * (Now - F.StartTime), GM->GetWeatherTime(),
		At.X, At.Y, SunDirection.X, SunDirection.Y, SunDirection.Z) : 0.0;
	RainWall->SetCustomDataValue(0, 0, float(Amount), false);
	RainWall->SetCustomDataValue(0, 1, float(TopM), false);
	RainWall->SetCustomDataValue(0, 2, float(Shade), false);
	RainWall->MarkRenderStateDirty();
}

namespace
{
	bool ClassicStormGradeFlash()
	{
		static SailingArgs::FCachedFlag Classic(TEXT("SailingClassicStormGrade"));
		return Classic.Get();
	}

	bool ClassicLightning()
	{
		static SailingArgs::FCachedFlag Classic(TEXT("SailingClassicLightning"));
		return Classic.Get();
	}

	/** Stills and diagnosis (docs/lightning-comfort/): -SailingFlashHold[=<level>] holds the first strike's flash at that
	 *  level (1 without a value; a third with reduced flashes); -SailingFlashParts=<mask> keeps only some of the flash
	 *  (1 the flash light, 2 the cloud's glow, 4 the bolt and its light; 7 by default), to find what whites out a frame;
	 *  -SailingDebugFlash logs each flash and each strike held back by the comfort gap. */
	struct FFlashArgs { float HoldLevel = -1.f; int32 Parts = 7; bool bDebug = false; float CloudShare = SailingLightning::CloudGlowShare; float NightScale = SailingLightning::NightFlashLightScale; };
	const FFlashArgs& FlashArgs()
	{
		static uint32 Gen = MAX_uint32;
		static FFlashArgs Args;
		if (Gen != SailingArgs::Generation())
		{
			Gen = SailingArgs::Generation();
			Args = FFlashArgs();
			const TCHAR* Cmd = SailingArgs::Dev();
			if (FParse::Param(Cmd, TEXT("SailingFlashHold"))) Args.HoldLevel = 1.f;
			float Level = 0.f;
			if (FParse::Value(Cmd, TEXT("SailingFlashHold="), Level)) Args.HoldLevel = FMath::Clamp(Level, 0.f, 1.f);
			FParse::Value(Cmd, TEXT("SailingFlashParts="), Args.Parts);
			Args.bDebug = FParse::Param(Cmd, TEXT("SailingDebugFlash"));
			if (FParse::Value(Cmd, TEXT("SailingCloudFlash="), Args.CloudShare)) Args.CloudShare = FMath::Clamp(Args.CloudShare, 0.f, 1.f);
			if (FParse::Value(Cmd, TEXT("SailingNightFlash="), Args.NightScale)) Args.NightScale = FMath::Clamp(Args.NightScale, 0.f, 1.f);
		}
		return Args;
	}
}

void ASailingEnvironment::UpdateLightning(float DeltaSeconds, const FVector& CameraPos)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const auto& Strikes = GM->GetWeather().GetStrikes();
	const double T = GM->GetWeatherTime();
	const FVector2D Listener = SailingFrame::ToMap(GetWorld(), CameraPos);

	// W8: -SailingNoLightning for stills compared before and after (a flash lights the water white at random times).
	static SailingArgs::FCachedFlag NoLightningArg(TEXT("SailingNoLightning"));
	const bool bNoLightning = NoLightningArg.Get();
	// Lightning comfort (LightningComfort.h, docs/lightning-comfort/): one pulse a strike, three flashes a second at most;
	// Settings > Accessibility > Reduce lightning flashes (-SailingReduceFlashes=0|1) dims and slows them.
	// -SailingClassicLightning keeps the old 15 Hz flicker, the blinking bolt and the flash's fog glow, for stills compared.
	const bool bClassic = ClassicLightning();
	const bool bReduce = !bClassic && USailingSettings::Get()->IsReduceFlashes();
	LightningClock += DeltaSeconds;
	while (NextStrike < int32(Strikes.size()) && Strikes[NextStrike].Time <= T)
	{
		const FLightningStrike& S = Strikes[NextStrike++];
		if (bNoLightning) continue;
		const float Distance = FVector2D::Distance(FVector2D(S.X, S.Y), Listener);
		const float Near = FMath::Clamp(1.f - Distance / 15000.f, 0.f, 1.f);
		// Lightning comfort: a strike lights the scene only 0.4 s (reduced: a second) after the last flash began, so
		// there are never more than three flashes a second; its thunder sounds either way.
		const bool bMayFlash = bClassic || SailingLightning::MayFlash(LightningClock, FlashStart, bReduce);
		if (FlashArgs().bDebug)
		{
			UE_LOG(LogSailing, Log, TEXT("Lightning: strike at %.3f s (%.1f km), %s, night %.2f, flash light scale %.2f"), LightningClock, Distance / 1000.f,
				bMayFlash ? TEXT("flash") : TEXT("held back (comfort gap), thunder only"), NightAmount,
				bClassic ? 1.f : SailingLightning::FlashLightScale(NightAmount, FlashArgs().NightScale));
		}
		if (bMayFlash)
		{
			if (bClassic) Flash = FMath::Max(Flash, 0.35f + 0.65f * Near);
			FlashPeak = SailingLightning::Peak(0.35f + 0.65f * Near, bReduce);
			FlashStart = LightningClock;
			// Visual V5: the flash lights the cloud from inside around the strike (M_CloudLayers) and, for a ground
			// strike, the channel lights the water.
			FlashParams = FVector4f(float(S.X), float(S.Y), S.bCloudToGround ? 2500.f : 4500.f, 1.f);
			if (S.bCloudToGround)
			{
				BuildBolt(SailingFrame::ToWorld(GetWorld(), S.X, S.Y, 0.0), (bLayeredClouds ? 0.7f : kCloudBaseKm) * 1000.f * CmPerMeter);
				BoltTime = 0.f;
				BoltLight->SetWorldLocation(SailingFrame::ToWorld(GetWorld(), S.X, S.Y, 300.0));
			}
			// Light from the strike's direction.
			const FVector Dir = (FVector(Listener.X - S.X, Listener.Y - S.Y, -1500.f)).GetSafeNormal();
			FlashLight->SetWorldRotation(Dir.Rotation());
		}
		PendingThunder.Add({ float(FWeatherSystem::ThunderDelaySeconds(S, Listener.X, Listener.Y)), FMath::Clamp(2500.f / FMath::Max(Distance, 300.f), 0.1f, 1.f),
			float(S.X), float(S.Y), Distance });
	}

	// Feedback #19: a storm rumbles on between the strikes it shows: distant thunder from discharges hidden in the cloud
	// and the rain, heard but not seen (no flash, no bolt), from the cell's side of the sky. Only while a cell is active
	// within about 20 km (strikes within two minutes either side of now); more often the nearer it is.
	{
		float Nearness = 0.f;
		FVector2D Cell(0.0, 0.0);
		const int32 NumStrikes = int32(Strikes.size());
		for (int32 Si = FMath::Max(0, NextStrike - 40); Si < FMath::Min(NumStrikes, NextStrike + 40); ++Si)
		{
			const FLightningStrike& Near = Strikes[Si];
			if (FMath::Abs(Near.Time - T) > 120.0) continue;
			const float Closeness = FMath::Clamp(1.f - float(FVector2D::Distance(FVector2D(Near.X, Near.Y), Listener)) / 20000.f, 0.f, 1.f);
			if (Closeness > Nearness) { Nearness = Closeness; Cell = FVector2D(Near.X, Near.Y); }
		}
		if (Nearness <= 0.f || bNoLightning || T < NextRumble - 120.0 || T < LastRumbleCaption)   // no cell, or the clock went back
		{
			NextRumble = -1.0;
			LastRumbleCaption = FMath::Min(LastRumbleCaption, T - 25.0);
		}
		else if (NextRumble < 0.0) NextRumble = T + SailingSound::DistantRumbleGap(Nearness, RumbleRng.FRand());
		else if (T >= NextRumble)
		{
			// At least 8 km off and never nearer than the cell itself (up to 6 km past it), within 40 deg of its bearing:
			// loudness by the strikes' own law (2500 / distance), so never louder than the cell's own thunder.
			const FVector2D ToCell = Cell - Listener;
			const double Bearing = FMath::Atan2(ToCell.Y, ToCell.X) + FMath::DegreesToRadians(double(RumbleRng.FRandRange(-40.f, 40.f)));
			const float RollM = FMath::Max(float(ToCell.Size()), 8000.f) + RumbleRng.FRandRange(0.f, 6000.f);
			const FVector2D At = Listener + FVector2D(FMath::Cos(Bearing), FMath::Sin(Bearing)) * RollM;
			Thunder.Add({ FMath::Clamp(2500.f / RollM, 0.1f, 1.f), 0.f, float(RumbleRng.FRandRange(6.f, 10.f)), float(At.X), float(At.Y), float(RumbleRng.FRandRange(0.8f, 1.6f)) });
			// One caption at most every 25 s, so the captions don't scroll with rumbles.
			if (T - LastRumbleCaption >= 25.0)
			{
				LastRumbleCaption = T;
				if (USoundCaptions* Captions = USoundCaptions::Get(this)) Captions->AddFrom(TEXT("Thunder, distant"), At, FString(), 4.0);
			}
			NextRumble = T + SailingSound::DistantRumbleGap(Nearness, RumbleRng.FRand());
		}
	}

	// Stills (docs/storm-lumen/): -SailingFlashHold holds the storm's first strike at full flash, so a still shows the
	// scene lit by lightning (a flash lasts about 0.3 s; a bench's screenshot never lands on one).
	const bool bFlashHold = FlashArgs().HoldLevel >= 0.f && !bNoLightning && !Strikes.empty();
	if (bFlashHold)
	{
		const FLightningStrike& S = Strikes[0];
		FlashParams = FVector4f(float(S.X), float(S.Y), S.bCloudToGround ? 2500.f : 4500.f, 1.f);
		FlashLight->SetWorldRotation(FVector(Listener.X - S.X, Listener.Y - S.Y, -1500.f).GetSafeNormal().Rotation());
		Flash = FlashArgs().HoldLevel * (bReduce ? SailingLightning::ReducedPeak : 1.f);
	}
	else if (!bClassic)
	{
		// One pulse: up at once (reduced: over 0.15 s), then fading.
		Flash = SailingLightning::Level(FlashPeak, float(LightningClock - FlashStart), bReduce);
	}
	if (Flash > 0.f)
	{
		// The classic flash flickered at about 15 Hz (a few dips a strike); now it is one steady pulse.
		const float Flicker = (bClassic && !bFlashHold) ? SailingLightning::ClassicFlicker(GetWorld()->GetTimeSeconds()) : 1.f;
		// Feedback #24: 22 (was 14): a near strike lights the water and the sails past the gloom's own light for a moment.
		// Night flash (LightningComfort.h): the light is scaled down toward night, where the open exposure let a near
		// strike's first frame clip the sails and hull white.
		const float NightScale = bClassic ? 1.f : SailingLightning::FlashLightScale(NightAmount, FlashArgs().NightScale);
		FlashLight->SetIntensity((FlashArgs().Parts & 1) ? (ClassicStormGradeFlash() ? 14.f : 22.f) * Flash * Flicker * NightScale : 0.f);
		if (bClassic) Flash = FMath::Max(0.f, Flash - DeltaSeconds * SailingLightning::FadePerSecond);
	}
	else
	{
		FlashLight->SetIntensity(0.f);
	}
	// The flash lights the scene, not the fog: in rain the fog's scattering of a full-frame light whited out the frame
	// (docs/storm-lumen/stills/flash-new.jpg). Only on a change (it re-creates the light's render state).
	const float FogScattering = bClassic ? 1.f : SailingLightning::FlashFogScattering;
	if (FlashLight->VolumetricScatteringIntensity != FogScattering) FlashLight->SetVolumetricScatteringIntensity(FogScattering);
	if (BoltTime >= 0.f)
	{
		BoltTime += DeltaSeconds;
		// The bolt shows once for a quarter second (the classic look blinked three times, 8 Hz, with its light).
		const bool bVisible = SailingLightning::BoltVisible(BoltTime, bClassic) && (FlashArgs().Parts & 4) != 0;
		Bolt->SetVisibility(bVisible);
		if (BoltMaterial) BoltMaterial->SetScalarParameterValue(TEXT("Intensity"), 400.f * (bReduce ? SailingLightning::ReducedBoltGlow : 1.f));
		BoltLight->SetIntensity(bVisible ? 4.0e9f * (bReduce ? SailingLightning::ReducedBoltLight : 1.f) : 0.f);
		if (BoltTime > 0.4f) BoltTime = -1.f;
	}
	else
	{
		Bolt->SetVisibility(false);
		BoltLight->SetIntensity(0.f);
	}

	// Thunder arrives later, at the speed of sound.
	for (int32 I = PendingThunder.Num() - 1; I >= 0; --I)
	{
		PendingThunder[I].Delay -= DeltaSeconds;
		if (PendingThunder[I].Delay <= 0.f)
		{
			const FPendingThunder& Pt = PendingThunder[I];
			Thunder.Add({ Pt.Loudness, 0.f, 3.f + 4.f * (1.f - Pt.Loudness), Pt.X, Pt.Y, 0.15f });
			// Sound captions: what was heard and where from (close under 2 km, distant past 8 km).
			if (USoundCaptions* Captions = USoundCaptions::Get(this))
			{
				Captions->AddFrom(Pt.Distance < 2000.f ? TEXT("Thunder, close") : (Pt.Distance > 8000.f ? TEXT("Thunder, distant") : TEXT("Thunder")),
					FVector2D(Pt.X, Pt.Y), FString(), 4.0);
			}
			PendingThunder.RemoveAt(I);
		}
	}
	for (FThunder& Th : Thunder) Th.Age += DeltaSeconds;
	Thunder.RemoveAll([](const FThunder& Th) { return Th.Age > Th.Duration; });
}

void ASailingEnvironment::BuildBolt(const FVector& Ground, float CloudBaseCm)
{
	// Visual V5: a branching channel. The main stroke steps down from the cloud base in short tortuous segments (each
	// turning a little at random, drifting overall to the ground point); branches fork from it at random, run down and
	// out, thinner and fainter, and stop short of the ground. Built as camera-facing ribbons.
	FVector CamPos = Ground + FVector(-100000.f, 0.f, 0.f);
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		CamPos = Cam->GetCameraLocation();
	}
	FRandomStream Rng(int32(Ground.X * 0.013f + Ground.Y * 0.007f));
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FLinearColor> Colors;
	auto Ribbon = [&](const TArray<FVector>& Points, float Width, float Bright)
	{
		const int32 Base = Verts.Num();
		for (int32 I = 0; I < Points.Num(); ++I)
		{
			const FVector Along = (Points[FMath::Min(I + 1, Points.Num() - 1)] - Points[FMath::Max(I - 1, 0)]).GetSafeNormal();
			const FVector ToCam = (CamPos - Points[I]).GetSafeNormal();
			const float Taper = FMath::Lerp(1.f, 0.4f, float(I) / FMath::Max(1, Points.Num() - 1));
			const FVector Side = FVector::CrossProduct(Along, ToCam).GetSafeNormal() * Width * Taper * 0.5f;
			Verts.Add(Points[I] - Side);
			Verts.Add(Points[I] + Side);
			Colors.Add(FLinearColor(Bright, Bright, Bright));
			Colors.Add(FLinearColor(Bright, Bright, Bright));
			if (I > 0)
			{
				const int32 B = Base + (I - 1) * 2;
				Tris.Append({ B, B + 1, B + 2, B + 1, B + 3, B + 2, B, B + 2, B + 1, B + 1, B + 2, B + 3 });
			}
		}
	};
	// The stepped walk from a start toward a target.
	auto Walk = [&](FVector P, const FVector& Target, float StepCm, int32 MaxSteps, float Jitter)
	{
		TArray<FVector> Points = { P };
		for (int32 I = 0; I < MaxSteps; ++I)
		{
			const FVector ToTarget = Target - P;
			if (ToTarget.Size() < StepCm) { Points.Add(Target); break; }
			const FVector Dir = (ToTarget.GetSafeNormal() + FVector(Rng.FRandRange(-Jitter, Jitter), Rng.FRandRange(-Jitter, Jitter), Rng.FRandRange(-0.3f * Jitter, 0.3f * Jitter))).GetSafeNormal();
			P += Dir * StepCm * Rng.FRandRange(0.6f, 1.4f);
			Points.Add(P);
		}
		return Points;
	};
	const FVector Top = Ground + FVector(Rng.FRandRange(-1500.f, 1500.f) * CmPerMeter, Rng.FRandRange(-1500.f, 1500.f) * CmPerMeter, CloudBaseCm);
	const TArray<FVector> Main = Walk(Top, Ground, 4000.f, 200, 0.9f);
	Ribbon(Main, 350.f, 1.f);
	const int32 Branches = Rng.RandRange(4, 9);
	for (int32 B = 0; B < Branches; ++B)
	{
		const int32 From = Rng.RandRange(1, FMath::Max(2, Main.Num() / 2));
		const FVector Start = Main[FMath::Min(From, Main.Num() - 1)];
		const float Height = Start.Z - Ground.Z;
		const FVector Out = FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
		const FVector End = Start + Out * Height * Rng.FRandRange(0.3f, 0.7f) - FVector(0, 0, Height * Rng.FRandRange(0.25f, 0.6f));
		Ribbon(Walk(Start, End, 3000.f, 60, 1.1f), 160.f, 0.45f);
	}
	Bolt->SetWorldLocation(FVector::ZeroVector);
	Bolt->SetWorldRotation(FRotator::ZeroRotator);
	Bolt->CreateMeshSection_LinearColor(0, Verts, Tris, {}, {}, Colors, {}, false);
}

void ASailingEnvironment::UpdateCloudLayers(const FVector& CameraPos)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!bLayeredClouds || !CloudMaterial || !GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	const auto& Profile = GM->GetLake().AtmosphereProfile;
	// Keep severe weather and the parent clouds of waterspouts on the
	// original storm model. Live and cached skies share the Drift vector.
	const float FairMix = W.Front.bActive || W.Hurricane.bActive ? 0.f : Profile.FairCloudMix;
	const float DeckMix = Profile.DeckVariation * ClosedDeck(W) * (1.f - float(W.Rain)) *
		(1.f - FMath::SmoothStep(0.45f, 0.85f, float(W.CloudDarkness)));
	const double Tw = GM->GetWeatherTime();
	if (bWeatherMapPending && PendingWeatherMap.IsReady())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapHandOff);
		// docs/weather-map-handoff/: moved out of the future, not copied. TFuture::Get() returns a reference, and taking the
		// frame by value from it copied about 30 MB (the float map, the cumulus tops and both half images) on the game
		// thread every two seconds.
		FWeatherMapFrame Done;
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapTake);
			Done = PendingWeatherMap.Consume();
		}
		{
			// docs/weather-map-handoff/: the previous map is freed on a worker. Its float map and cumulus tops (about 20 MB)
			// cost 0.7 ms to free on the Mac and 2 ms on the PC when the move assignment dropped them here.
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapSwap);
			FWeatherMap* Old = new FWeatherMap(MoveTemp(LastWeatherMap));
			LastWeatherMap = MoveTemp(Done.Map);
			AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [Old]() { delete Old; });
		}
		LastWeatherMap.LandFraction = nullptr;
		bHasWeatherMap = true;
		bWeatherMapPending = false;
		struct { double X0, Y0; } Frame = { LastWeatherMap.OriginX(), LastWeatherMap.OriginY() };
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapUpload);
		// The worker's half images go to the render thread as they are (each owned by its upload's callback), not copied.
		// Only to a texture with a resource: without one (-nullrhi) UpdateTextureRegions drops the update and never calls
		// the callback, so the image leaked (AWaterSurface's CanUpload).
		if (WeatherMapTexture && WeatherMapTexture->GetResource())
		{
			TArray<FFloat16>* Half = new TArray<FFloat16>(MoveTemp(Done.Half));
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, FWeatherMap::N, FWeatherMap::N);
			WeatherMapTexture->UpdateTextureRegions(0, 1, Region, FWeatherMap::N * 8, 8, reinterpret_cast<uint8*>(Half->GetData()),
				[Half](uint8*, const FUpdateTextureRegion2D* R) { delete Half; delete R; });
		}
		if (CumulusTopTexture && CumulusTopTexture->GetResource() && Done.TopHalf.Num() == FWeatherMap::N * FWeatherMap::N)
		{
			TArray<FFloat16>* TopHalf = new TArray<FFloat16>(MoveTemp(Done.TopHalf));
			FUpdateTextureRegion2D* TopRegion = new FUpdateTextureRegion2D(0, 0, 0, 0, FWeatherMap::N, FWeatherMap::N);
			CumulusTopTexture->UpdateTextureRegions(0, 1, TopRegion, FWeatherMap::N * 2, 2, reinterpret_cast<uint8*>(TopHalf->GetData()),
				[TopHalf](uint8*, const FUpdateTextureRegion2D* R) { delete TopHalf; delete R; });
		}
		CloudMaterial->SetVectorParameterValue(TEXT("WeatherRect"), FLinearColor(float(Frame.X0), float(Frame.Y0), float(FWeatherMap::SizeMeters), 0.f));
		if (SkyMaterial) SkyMaterial->SetVectorParameterValue(TEXT("WeatherRect"), FLinearColor(float(Frame.X0), float(Frame.Y0), float(FWeatherMap::SizeMeters), 0.f));
	}
	// Repainted every two seconds on a worker (the layers change slowly; the map drifts with the clouds in between).
	WeatherMapAge += GetWorld()->GetDeltaSeconds();
	if (!bWeatherMapPending && WeatherMapAge > 2.0)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapLaunch);
		WeatherMapAge = 0.0;
		const FCloudSky Sky = W.Sky;
		const FGustFront Front = W.Front;
		// docs/hurricane/: the storm's deck (bands, eyewall, eye) in the sky, at the storm's clock (the sim's) now; the map
		// drifts with the clouds between paints. -SailingClassicHurricaneSky keeps the plain stratus.
		static SailingArgs::FCachedFlag ClassicHurricaneSky(TEXT("SailingClassicHurricaneSky"));
		const Sailing::FHurricane Hurricane = W.Hurricane.bActive && !ClassicHurricaneSky.Get() ? W.Hurricane : Sailing::FHurricane();
		const double HurricaneT = GM->GetSimTime();
		const FLakeData* Lake = GM->GetLake().IsLoaded() ? &GM->GetLake() : nullptr;
		// docs/waterspouts/: each spout's parent cloud, over the top of its funnel (where it meets the base).
		std::vector<FWeatherMap::FParentCell> Parents;
		{
			const Sailing::FWaterspoutField& Spouts = GM->GetWaterspouts();
			const double Now = GM->GetSimTime();
			for (int32 I = 0; I < Spouts.Num; ++I)
			{
				const Sailing::FWaterspout& S = Spouts.Spouts[I];
				if (!S.Alive(Now)) continue;
				const Sailing::Vec3 Top = S.TopAt(Now);
				FWeatherMap::FParentCell P;
				P.X = Top.X; P.Y = Top.Y;
				Parents.push_back(P);
			}
		}
		const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), CameraPos);   // the weather map is painted in the map frame
		const double Cx = CamMap.X, Cy = CamMap.Y;
		// World streaming: a copy of the terrain (it shares the heights): the tiles may be swapped while the worker reads.
		TSharedPtr<const Sailing::FLakeTerrain> Terrain;
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WeatherMapTerrainCopy);
			if (Lake) Terrain = MakeShared<const Sailing::FLakeTerrain>(Lake->Terrain);
		}
		PendingWeatherMap = Async(EAsyncExecution::ThreadPool, [Sky, Front, Terrain, Cx, Cy, Tw, Parents, Hurricane, HurricaneT, FairMix]()
		{
			FWeatherMap Map;
			Map.FairCloudMix = FairMix;
			Map.ParentCells = Parents;
			if (Hurricane.bActive) Map.DeckPresence = [Hurricane, HurricaneT](double X, double Y) { return Hurricane.DeckPresence(X, Y, HurricaneT); };
			if (Terrain)
			{
				// Cumulus build over the heated land, not the lake.
				Map.LandFraction = [Terrain](double X, double Y) { return FMath::Clamp((Terrain->HeightAt(X, Y) + 0.5) / 2.0, 0.0, 1.0); };
			}
			Map.Paint(Sky, Front, Cx, Cy, Tw);
			FWeatherMapFrame Out;
			Out.Half.SetNumUninitialized(int32(Map.Pixels().size()));
			for (int32 I = 0; I < Out.Half.Num(); ++I) Out.Half[I] = FFloat16(Map.Pixels()[I]);
			Out.TopHalf.SetNumUninitialized(int32(Map.CumulusTop().size()));
			for (int32 I = 0; I < Out.TopHalf.Num(); ++I) Out.TopHalf[I] = FFloat16(Map.CumulusTop()[I]);
			Out.Map = MoveTemp(Map);
			return Out;
		});
		bWeatherMapPending = true;
	}
	auto Layer = [](const FCloudLayer& L) { return FLinearColor(float(L.Coverage), float(L.BaseKm), float(L.TopKm), float(L.Density)); };
	CloudMaterial->SetVectorParameterValue(TEXT("LayerCumulus"), Layer(W.Sky[ECloudLayer::Cumulus]));
	CloudMaterial->SetVectorParameterValue(TEXT("LayerStratus"), Layer(W.Sky[ECloudLayer::Stratus]));
	// docs/overcast-brightness/: a closed deck's base glows with the sun diffused down through it, about 0.3 of it on a level
	// white surface for an overcast's stratus (optical depth about 20), less as the deck thickens toward rain and storm.
	CloudMaterial->SetVectorParameterValue(TEXT("DeckGlow"), FLinearColor(kDeckDiffuse * ClosedDeck(W) * (1.f - float(W.CloudDarkness)), 0.f, 0.f, 0.f));
	CloudMaterial->SetVectorParameterValue(TEXT("LayerCirrus"), Layer(W.Sky[ECloudLayer::Cirrus]));
	CloudMaterial->SetVectorParameterValue(TEXT("Drift"), FLinearColor(float(W.Sky.DriftX * Tw), float(W.Sky.DriftY * Tw), FairMix, DeckMix));
	if (SkyMaterial)
	{
		// Cirrus: coverage, the drift (m), its opacity.
		SkyMaterial->SetVectorParameterValue(TEXT("CirrusParams"), FLinearColor(float(W.Sky[ECloudLayer::Cirrus].Coverage), float(W.Sky.DriftX * Tw), float(W.Sky.DriftY * Tw), 0.8f));
		SkyDome->SetWorldLocation(CameraPos);
	}
	const FGustFront& F = W.Front;
	const double Move = F.MoveDegrees * kDegToRad;
	CloudMaterial->SetVectorParameterValue(TEXT("FrontA"), FLinearColor(float(F.StartX), float(F.StartY), float(FMath::Cos(Move)), float(FMath::Sin(Move))));
	// The game mode keeps the front on the physics clock (sim time), not the weather's.
	CloudMaterial->SetVectorParameterValue(TEXT("FrontB"), FLinearColor(float(F.SpeedMs * (GM->GetSimTime() - F.StartTime)), F.bActive ? 1.f : 0.f,
		float(W.Sky[ECloudLayer::Storm].Coverage), float(W.CloudDarkness)));
	// Lightning comfort: the cloud's glow held to a share of the flash (it alone whited the frame out); the classic look keeps it all.
	const float CloudGlow = ClassicLightning() ? 1.f : FlashArgs().CloudShare;
	CloudMaterial->SetVectorParameterValue(TEXT("Flash"), FLinearColor(FlashParams.X, FlashParams.Y, FlashParams.Z, (FlashArgs().Parts & 2) ? Flash * FlashParams.W * CloudGlow : 0.f));
	// Extinction per metre at full density: thicker in a storm.
	CloudMaterial->SetScalarParameterValue(TEXT("CloudDensity"), FMath::Lerp(0.045f, 0.065f, float(W.CloudDarkness)) /* Graphics G1: real cumulus extinction, 0.05-0.1 /m */);
}

/** docs/sky-lower-hemisphere: M_SkyEnvProbe's 2x1 target copied back without a stall (the render thread fills Value).
 *  docs/sky-probe-readback: through a buffer. A texture readback's Lock drained the GPU on Metal every time (30 ms on the
 *  render thread every two seconds); a buffer's waits only on its own fence, which IsReady has seen signalled. */
struct FSkyProbeReadback
{
	TUniquePtr<FRHIGPUBufferReadback> Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("SkyEnvProbe"));
	std::atomic<bool> bInFlight{ false };
	FCriticalSection Guard;
	FLinearColor Value = FLinearColor::Black;   // the sky's mean radiance
	FLinearColor Sun = FLinearColor::Black;     // the sun's illuminance on the horizontal water
	bool bHasValue = false;
};

namespace
{
	// The water's reflectance of a diffuse sky (Fresnel averaged over the hemisphere, cosine weighted: about 0.066 for n
	// 1.33) and the body's upwelling seen from above: a deep body's diffuse reflectance from its single-scattering albedo,
	// (1 - sqrt(1 - a)) / (1 + sqrt(1 - a)) per channel, times 0.55 for the light crossing the surface down and back up.
	// The albedos mirror WaterBodyFor (WaterSurface.cpp): lake, bay, Gulf, Marseille.
	constexpr float kWaterSkyFresnel = 0.066f;
	FLinearColor WaterUpwelling(int32 World)
	{
		const FLinearColor A = (World == 1 || World == 4) ? FLinearColor(0.15f, 0.20f, 0.14f)
			: World == 2 ? FLinearColor(0.08f, 0.16f, 0.13f)
			: World == 3 ? FLinearColor(0.02f, 0.09f, 0.16f)
			: FLinearColor(0.16f, 0.18f, 0.11f);
		auto R = [](float Albedo) { const float S = FMath::Sqrt(FMath::Max(0.f, 1.f - Albedo)); return 0.55f * (1.f - S) / (1.f + S); };
		return FLinearColor(R(A.R), R(A.G), R(A.B));
	}
}

void ASailingEnvironment::UpdateLowerHemisphere(double Now)
{
	static SailingArgs::FCachedFlag NoBounceArg(TEXT("SailingNoWaterBounce"));
	USkyLightComponent* SkyComp = SkyLightActor ? SkyLightActor->GetLightComponent() : nullptr;
	float FixedGrey = -1.f;   // measuring: -SailingSkyLowerHemisphere=<grey> sets a fixed grey instead (FindSceneActors)
	FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyLowerHemisphere="), FixedGrey);
	if (!SkyComp || NoBounceArg.Get() || FixedGrey >= 0.f || !SkyProbeMaterial || USailingSettings::Get()->Quality == ESailingQuality::Low) return;
	if (!SkyProbeTarget)
	{
		SkyProbeTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, 2, 1, RTF_RGBA16f, FLinearColor::Black);
		SkyProbe = MakeShared<FSkyProbeReadback, ESPMode::ThreadSafe>();
	}
	// The last readback, once it has landed. The water's radiance upward: its Fresnel reflection of the sky (0.066 of the
	// sky's mean radiance) and the body's upwelling of the sky and of the sun (R_body x their radiance and the sun's
	// horizontal illuminance over pi; the sun's specular glint isn't diffuse and stays out), in the sky light's own units
	// (the probe includes its intensity and colour, the lower hemisphere doesn't). Set only when it moves 2%.
	FLinearColor Probe = FLinearColor::Black, SunIll = FLinearColor::Black;
	bool bNew = false;
	{
		FScopeLock Lock(&SkyProbe->Guard);
		if (SkyProbe->bHasValue) { Probe = SkyProbe->Value; SunIll = SkyProbe->Sun; SkyProbe->bHasValue = false; bNew = true; }
	}
	if (bNew)
	{
		// docs/sky-probe-sun/: the sun's horizontal illuminance at the water from the light itself: its outer-space
		// illuminance and colour, through the transmittance toward it that the engine gives the scene's surfaces (on the
		// ground at the planet's top, computed on the CPU), times the sine of its elevation. M_SkyEnvProbe's second texel
		// drew it with SkyAtmosphereLightIlluminance through a canvas, which isn't a scene view: on Metal it read 0 now and
		// then, and everywhere it took the canvas camera's position for the light's path (about 16% less atmosphere than
		// the surfaces get). The probe's texel stays in the log for comparison.
		const FLinearColor ProbeSun = SunIll;
		if (Sun && Atmosphere && Atmosphere->GetComponent())
		{
			UDirectionalLightComponent* SunComp = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
			const float SunZ = SunComp ? FMath::Max(-float(SunComp->GetForwardVector().Z), 0.f) : 0.f;
			if (SunComp)
			{
				const FLinearColor T = Atmosphere->GetComponent()->GetAtmosphereTransmitanceOnGroundAtPlanetTop(SunComp);
				SunIll = SunComp->GetColoredLightBrightness() * T * SunZ;
			}
		}
		const FLinearColor Light = SkyComp->GetLightColor() * FMath::Max(SkyComp->Intensity, 1e-4f);
		const FLinearColor Body = WaterUpwelling(USailingSettings::Get()->World);
		// The probe's sun is the light through the atmosphere, not through the clouds: the clouds take the direct sun off the
		// scene by the light's diffuse scale (UpdateSun: its intensity keeps a 0.35 floor for the storm sky's sake), so the
		// sunlight that actually reaches the water is the probe's times that scale.
		const float SunDirect = Sun ? Sun->GetLightComponent()->DiffuseScale : 1.f;
		const FLinearColor Up = (FLinearColor(kWaterSkyFresnel, kWaterSkyFresnel, kWaterSkyFresnel) + Body) * Probe + Body * SunIll * (SunDirect / PI);
		const FLinearColor Lower(Up.R / FMath::Max(Light.R, 1e-4f), Up.G / FMath::Max(Light.G, 1e-4f), Up.B / FMath::Max(Light.B, 1e-4f));
		const float Change = FMath::Abs(Lower.GetLuminance() - AppliedLowerHemisphere.GetLuminance()) / FMath::Max(Lower.GetLuminance(), 1e-6f);
		if (AppliedLowerHemisphere.R < 0.f || Change > 0.02f)
		{
			SkyComp->bLowerHemisphereIsBlack = false;
			SkyComp->SetLowerHemisphereColor(Lower);
			const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
			UE_LOG(LogSailing, Log, TEXT("Water bounce: sky mean (%.4f, %.4f, %.4f), sun on the water (%.4f, %.4f, %.4f) (probe %.4f, %.4f, %.4f) x direct %.2f, lower hemisphere (%.5f, %.5f, %.5f), x sky light %.3f = (%.5f, %.5f, %.5f); sun light %.3f, cloud shade %.2f, cloud darkness %.2f"),
				Probe.R, Probe.G, Probe.B, SunIll.R, SunIll.G, SunIll.B, ProbeSun.R, ProbeSun.G, ProbeSun.B, SunDirect, Lower.R, Lower.G, Lower.B, SkyComp->Intensity,
				Lower.R * SkyComp->Intensity, Lower.G * SkyComp->Intensity, Lower.B * SkyComp->Intensity,
				Sun ? Sun->GetLightComponent()->Intensity : -1.f, LastCloudShade, GM ? float(GM->GetWeatherState().CloudDarkness) : -1.f);
			AppliedLowerHemisphere = Lower;
		}
	}
	// A new probe every two seconds: draw, copy back on the render thread, and poll until the copy is ready.
	if (!SkyProbe->bInFlight && Now >= NextSkyProbe)
	{
		NextSkyProbe = Now + 2.0;
		UCanvas* Canvas = nullptr;
		FVector2D Size;
		FDrawToRenderTargetContext Context;
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, SkyProbeTarget, Canvas, Size, Context);
		if (Canvas) Canvas->K2_DrawMaterial(SkyProbeMaterial, FVector2D::ZeroVector, FVector2D(2.0, 1.0), FVector2D::ZeroVector);
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
		SkyProbe->bInFlight = true;
		FTextureRenderTargetResource* Res = SkyProbeTarget->GameThread_GetRenderTargetResource();
		TSharedPtr<FSkyProbeReadback, ESPMode::ThreadSafe> State = SkyProbe;
		ENQUEUE_RENDER_COMMAND(SkyProbeCopy)([State, Res](FRHICommandListImmediate& RHICmdList)
		{
			if (Res && Res->GetRenderTargetTexture()) SailingCopyTexelsToReadback(RHICmdList, Res->GetRenderTargetTexture(), 2, *State->Readback);
			else State->bInFlight = false;
		});
	}
	else if (SkyProbe->bInFlight)
	{
		TSharedPtr<FSkyProbeReadback, ESPMode::ThreadSafe> State = SkyProbe;
		ENQUEUE_RENDER_COMMAND(SkyProbePoll)([State](FRHICommandListImmediate& RHICmdList)
		{
			if (!State->bInFlight || !State->Readback->IsReady()) return;
			if (const FVector4f* Px = static_cast<const FVector4f*>(State->Readback->Lock(2 * sizeof(FVector4f))))
			{
				FScopeLock Lock(&State->Guard);
				State->Value = FLinearColor(Px[0].X, Px[0].Y, Px[0].Z);
				State->Sun = FLinearColor(Px[1].X, Px[1].Y, Px[1].Z);
				State->bHasValue = true;
			}
			State->Readback->Unlock();
			State->bInFlight = false;
		});
	}
}

void ASailingEnvironment::UpdateSkyCache(const FVector& CameraPos, float DeltaSeconds)
{
	if (!bSkyCache || !CacheMaterial || !CloudMaterial || !SkyMaterial) return;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const FWeatherState& W = GM->GetWeatherState();
	// Not under a storm (yet): the shelf's lit face is emission in CLOUD_CODE and the deck's slate albedo, which the
	// cache's two lighting terms don't carry (its storm came out a black-brown deck). While a storm is in the sky the
	// live clouds take the whole sky back, as they were before the cache; it starts again when the storm has gone.
	// docs/night-clouds/: nor under a deck at night: its base lit by the towns is emission too, and the cache's night
	// ambient met the live deck in a bright rim. Scattered night cumulus keep the cache (M_SkyDome adds their glow).
	const bool bNightDeck = NightAmount > 0.5f && W.Sky[ECloudLayer::Stratus].Coverage > 0.3;
	// Realism audit 6 (docs/overcast-edge/): nor under a closed deck by day. The far deck is behind the haze (90% at the
	// horizon), so the cache's panorama hardly shows, and with the live clouds stopped at 5 km the overcast ended there
	// in a curved edge with clear-looking sky below it. The live march carries a deck to the horizon (as with
	// -SailingNoSkyCache).
	const bool bClosedDeck = W.Sky[ECloudLayer::Stratus].Coverage > 0.8;
	// docs/cloud-blocks/: nor through a narrow lens. The panorama's knots are 0.088 deg (a few pixels at a playing FOV);
	// through the film tripod's 26 deg lens on 3840 px one spans 13 px, and each knot's own jittered march stood on the far
	// clouds as a grid of soft squares in every cloud render-target mode. Past kSkyCacheMaxKnotPx the live march draws the
	// whole sky, as under a storm; under 7 px again the cache comes back. Measuring: -SailingSkyCacheMaxKnotPx=<px> (0: never).
	{
		float FovDeg = 0.f;
		if (const APlayerCameraManager* LensCam = UGameplayStatics::GetPlayerCameraManager(this, 0)) FovDeg = LensCam->GetFOVAngle();
		int32 ViewW = 0;
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) ViewW = GEngine->GameViewport->Viewport->GetSizeXY().X;
		static float MaxKnotPx = kSkyCacheMaxKnotPx;
		static SailingArgs::FOnce Parsed;
		if (Parsed.Take())
		{
			MaxKnotPx = kSkyCacheMaxKnotPx;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyCacheMaxKnotPx="), MaxKnotPx);
		}
		const float KnotPx = SkyCacheKnotPixels(CacheTargets[0] ? CacheTargets[0]->SizeX : 0, FovDeg, ViewW);
		const bool bNarrow = SkyCacheTooCoarse(KnotPx, bCacheNarrowLens, MaxKnotPx);
		if (bNarrow != bCacheNarrowLens)
		{
			SAIL_LOG(Display, TEXT("Sky cache: %s (a panorama knot spans %.1f px: %.1f deg across %d px)"),
				bNarrow ? TEXT("set aside for a narrow lens, the live clouds draw the whole sky") : TEXT("back"), KnotPx, FovDeg, ViewW);
			bCacheNarrowLens = bNarrow;
		}
	}
	const bool bStorm = (W.Front.bActive && W.Sky[ECloudLayer::Storm].Coverage > 0.02) || bNightDeck || bClosedDeck || bCacheNarrowLens;
	// docs/night-clouds/ (banding): under that deck the rays up through it keep their samples. UE thins a ray's samples in
	// proportion below r.VolumetricCloud.DistanceToSampleMaxCount; at the live clouds' 15 km a ray up through a 0.7 km
	// deck got 80 x 0.7 / 15, about 4, and the overcast came out in rings round the zenith. 3 km (Ultra's): about 19.
	if (IConsoleVariable* FullAtCv = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount")))
	{
		if (bNightDeck && FullAtCv->GetFloat() > kNightDeckFullAtKm)
		{
			NightDeckFullAtKm = FullAtCv->GetFloat();
			FullAtCv->Set(kNightDeckFullAtKm, ECVF_SetByCode);
		}
		else if (!bNightDeck && NightDeckFullAtKm > 0.f)
		{
			FullAtCv->Set(NightDeckFullAtKm, ECVF_SetByCode);
			NightDeckFullAtKm = 0.f;
		}
	}
	bCacheSuspended = bStorm;
	if (bStorm)
	{
		// docs/cloud-blocks/: a panorama cut short here starts again from its first column (and the camera then) when the
		// cache comes back: finished later from the old CacheCam, a photo fly-around kilometres off drew it from there.
		CacheColumn = 0;
		CacheColumnCarry = 0.f;
		if (bCacheReady)
		{
			bCacheReady = false;
			CacheColumn = 0;
			CloudMaterial->SetVectorParameterValue(TEXT("CacheSplit"), FLinearColor(kSkyCacheSplitM - 500.f, kSkyCacheSplitM, 0.f, 0.f));
			if (UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
			{
				CloudComp->TracingMaxDistanceMode = EVolumetricCloudTracingMaxDistanceMode(CacheTraceMode);
				CloudComp->SetTracingMaxDistance(CacheTraceKm);
			}
			if (CacheFullAtKm > 0.f) if (IConsoleVariable* FullAt = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount"))) FullAt->Set(CacheFullAtKm, ECVF_SetByCode);
		}
		SkyMaterial->SetVectorParameterValue(TEXT("CacheParams"), FLinearColor(0.f, 1.f, kSkyCacheElMin, kSkyCacheElMax));
		return;
	}
	// The dome cross-fades from the old panorama to the new one over half a second; the next refresh waits for it (it
	// draws into the old one).
	const float Blend = float(FMath::Clamp((Now - CacheSwapTime) / 0.5, 0.0, 1.0));
	SkyMaterial->SetVectorParameterValue(TEXT("CacheParams"), FLinearColor(bCacheReady ? 1.f : 0.f, Blend, kSkyCacheElMin, kSkyCacheElMax));
	FLinearColor SunLum;
	CloudMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("SunLum")), SunLum);
	// Measuring: -SailingSkyCacheLight=<sun>,<sky> scales the two lighting terms (matching the live clouds at the seam).
	const bool bUltraSky = USailingSettings::Get()->Quality == ESailingQuality::Ultra;
	static float SunScale = 1.f, SkyScale = 1.f;
	static bool bScales = false;
	if (!bScales)
	{
		bScales = true;
		SunScale = bUltraSky ? kSkyCacheSunUltra : kSkyCacheSunHigh;
		SkyScale = bUltraSky ? kSkyCacheSkyUltra : kSkyCacheSkyHigh;
		FString L, A, B;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyCacheLight="), L, false) && L.Split(TEXT(","), &A, &B)) { SunScale = FCString::Atof(*A); SkyScale = FCString::Atof(*B); }
	}
	SkyMaterial->SetVectorParameterValue(TEXT("CacheSun"), FLinearColor(SunScale, 0.f, 0.f, SkyScale));
	if (Blend < 1.f) return;

	// A whole panorama every four seconds: a strip of columns a frame (fair-weather cumulus drift a few tens of metres in
	// that time, nothing at 5 km and beyond).
	// docs/cloud-popin/: the first one is drawn four times as fast, behind the loading screen (it waits for it): handed
	// over in play, the sky changed in front of the player, its far clouds from the live march's coarse steps to the
	// panorama's and its near ones to their finer steps at once.
	const double Refresh = bCacheReady ? 4.0 : 1.0;
	if (CacheColumn == 0)
	{
		// Not before the first weather map (about 2 s in): started at once, the first panorama read the empty map with the
		// default WeatherRect and drew another sky's clouds for its first 4 s (seen on the Mac's recording).
		if (!bHasWeatherMap) return;
		// One camera and one set of cloud parameters for the whole panorama, so its strips agree.
		CacheRefreshStart = Now;
		const FVector CacheCam = SailingFrame::ToMapCm(GetWorld(), CameraPos);   // the material's positions are in the map frame
		CacheMaterial->SetVectorParameterValue(TEXT("CacheCam"), FLinearColor(float(CacheCam.X), float(CacheCam.Y), float(CacheCam.Z), 0.f));
		static const TCHAR* Vectors[] = { TEXT("WeatherRect"), TEXT("LayerCumulus"), TEXT("LayerStratus"), TEXT("LayerCirrus"), TEXT("FrontA"), TEXT("FrontB"),
			TEXT("Drift"), TEXT("LayerExtinction"), TEXT("SunLum"), TEXT("SunDir"), TEXT("TracerShadow"),
			TEXT("CloudUnderA"), TEXT("CloudUnderB"), TEXT("CloudUnderC") };   // docs/storm-underside/
		for (const TCHAR* Name : Vectors)
		{
			FLinearColor V;
			if (CloudMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), V)) CacheMaterial->SetVectorParameterValue(Name, V);
		}
		for (const TCHAR* Name : { TEXT("CloudDensity"), TEXT("MaxStepDepth"), TEXT("CloudFootFloor"), TEXT("CloudEdgeTop"), TEXT("CloudBillow2"), TEXT("CloudCapStepFloor"), TEXT("CloudUnderside") })   // pc/ultra-cloud-tops: Ultra's three as the live clouds
		{
			float S;
			if (CloudMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), S)) CacheMaterial->SetScalarParameterValue(Name, S);
		}
		// The slab (m) and the march: from where the live clouds hand over to 40 km, SkyCacheSize().Steps steps; the material's
		// step caps (CLOUD_CODE) read Tracer as the live material does.
		double BaseKm = 0.0, TopKm = 0.0;
		W.Sky.Span(BaseKm, TopKm);
		TopKm = FMath::Max(TopKm, double(W.CloudTopKm));
		CacheMaterial->SetVectorParameterValue(TEXT("CacheMax"), FLinearColor(kSkyCacheFarM, float(BaseKm * 1000.0 - 50.0), float(TopKm * 1000.0 + 100.0), float(SkyCacheSize().Steps)));
		CacheMaterial->SetVectorParameterValue(TEXT("Tracer"), FLinearColor(float(TopKm - BaseKm + 0.15), float(SkyCacheSize().Steps), 0.f, kSkyCacheFarM / 1000.f));
		CacheMaterial->SetVectorParameterValue(TEXT("CacheSplit"), FLinearColor(kSkyCacheSplitM - 500.f, kSkyCacheSplitM, 0.f, 0.f));
		CacheMaterial->SetVectorParameterValue(TEXT("CacheEl"), FLinearColor(kSkyCacheElMin, kSkyCacheElMax, 0.f, 0.f));
		// Shadow step (m), this refresh's number (its jitter) and its weight against the panorama before. Each replaces
		// the last: blended a third at a time, the clouds' drift between refreshes stacked into ghosts.
		++CacheRefreshes;
		// w: the shadow jitter's block in texels (feedback #8): every texel on Ultra's 8192-wide panorama (its 4 x 4 blocks
		// showed as squares), 2 x 2 on High's 4096 as before (the Mac measured per-texel jitter at up to 1.2 ms there). Read
		// from the targets, not the tier: they are made once in BeginPlay, and a live quality switch keeps them.
		// Measuring: -SailingSkyCacheJitter=<w> (0: the old fixed 2048 x 256 grid).
		float JitterBlock = CacheTargets[CacheBack]->SizeX >= kSkyCacheWidthUltra ? 1.f : 2.f;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingSkyCacheJitter="), JitterBlock);
		CacheMaterial->SetVectorParameterValue(TEXT("CacheShadow"), FLinearColor(300.f, float(CacheRefreshes % 97), 1.f, JitterBlock));
		CacheMaterial->SetTextureParameterValue(TEXT("CachePrev"), CacheTargets[1 - CacheBack]);
	}
	const int32 CacheW = CacheTargets[CacheBack]->SizeX, CacheH = CacheTargets[CacheBack]->SizeY;   // Ultra's finer panorama too
	CacheColumnCarry += float(CacheW) * DeltaSeconds / float(Refresh);
	const int32 Columns = FMath::Clamp(int32(CacheColumnCarry), 1, CacheW - CacheColumn);
	CacheColumnCarry = FMath::Max(0.f, CacheColumnCarry - float(Columns));
	UCanvas* Canvas = nullptr;
	FVector2D Size;
	FDrawToRenderTargetContext Context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, CacheTargets[CacheBack], Canvas, Size, Context);
	if (Canvas)
	{
		Canvas->K2_DrawMaterial(CacheMaterial, FVector2D(CacheColumn, 0.0), FVector2D(Columns, CacheH),
			FVector2D(double(CacheColumn) / CacheW, 0.0), FVector2D(double(Columns) / CacheW, 1.0));
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
	CacheColumn += Columns;
	if (CacheColumn < CacheW) return;

	// Done: the dome fades to it, and the next panorama goes into the other target.
	CacheColumn = 0;
	CacheRefreshSeconds = Now - CacheRefreshStart;
	SkyMaterial->SetTextureParameterValue(TEXT("CacheOld"), CacheTargets[1 - CacheBack]);
	SkyMaterial->SetTextureParameterValue(TEXT("CacheNew"), CacheTargets[CacheBack]);
	CacheBack = 1 - CacheBack;
	CacheSwapTime = Now;
	if (!bCacheReady)
	{
		// The first panorama: the live clouds hand the far ones over (fading out over the last 500 m before the cache's
		// start) and spend their samples on the near ones.
		bCacheReady = true;
		SkyMaterial->SetTextureParameterValue(TEXT("CacheOld"), CacheTargets[1 - CacheBack]);
		CloudMaterial->SetVectorParameterValue(TEXT("CacheSplit"), FLinearColor(kSkyCacheSplitM - 500.f, kSkyCacheSplitM, 1.f, 0.f));
		if (UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
		{
			CloudComp->TracingMaxDistanceMode = EVolumetricCloudTracingMaxDistanceMode::DistanceFromPointOfView;
			CloudComp->SetTracingMaxDistance(kSkyCacheSplitM / 1000.f);
		}
		// And the near rays keep all their samples: UE thins them in proportion on rays shorter than
		// r.VolumetricCloud.DistanceToSampleMaxCount (15 km below Ultra), so cut to 5 km a ray kept 15 km / 80 = 190 m
		// steps on High, the grain. At 5 km they step about 60 m (Ultra's 3 km stays).
		if (IConsoleVariable* FullAt = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount")))
		{
			if (FullAt->GetFloat() > kSkyCacheSplitM / 1000.f)
			{
				CacheFullAtKm = FullAt->GetFloat();
				FullAt->Set(kSkyCacheSplitM / 1000.f, ECVF_SetByCode);
			}
		}
		SAIL_LOG(Display, TEXT("Sky cache: first panorama in %.2f s (%dx%d, %d steps); live clouds now to %.1f km"), CacheRefreshSeconds,
			CacheTargets[0]->SizeX, CacheTargets[0]->SizeY, SkyCacheSize().Steps, kSkyCacheSplitM / 1000.f);
	}
	// This frame already shows the swapped textures: start the fade now. With the CacheParams set at the top (blend 1, and
	// before the first panorama, no cache) the dome flashed the new panorama for a frame, and the first handover showed
	// the sky without its far clouds for a frame (the live clouds already cut at 5 km).
	SkyMaterial->SetVectorParameterValue(TEXT("CacheParams"), FLinearColor(1.f, 0.f, kSkyCacheElMin, kSkyCacheElMax));
}

void ASailingEnvironment::UpdateSkyline(const FVector& CameraPos)
{
	constexpr int32 kAzimuths = 2048;
	constexpr double kFromM = 45000.0, kToM = 160000.0;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !SkyMaterial) return;
	if (!Skyline)
	{
		static SailingArgs::FCachedFlag NoSkylineArg(TEXT("SailingNoSkyline"));
		Skyline = MakeShared<Sailing::FSkyline, ESPMode::ThreadSafe>();
		TArray<uint8> Bytes;
		if (NoSkylineArg.Get() || !FFileHelper::LoadFileToArray(Bytes, *(FLakeData::DefaultDirectory() / (GM->GetLake().FileName + TEXT(".skyline"))), FILEREAD_Silent)
			|| !Skyline->Load(Bytes.GetData(), Bytes.Num()))
		{
			SkyMaterial->SetVectorParameterValue(TEXT("SkylineP"), FLinearColor(0.f, 25.f, 0.f, 0.f));
			return;
		}
		SkylineTex = UTexture2D::CreateTransient(kAzimuths, 1, PF_FloatRGBA);
		SkylineTex->SRGB = false;
		SkylineTex->Filter = TF_Bilinear;
		SkylineTex->AddressX = TA_Wrap;
		SkylineTex->AddressY = TA_Clamp;
		SkylineTex->UpdateResource();
		SkyMaterial->SetTextureParameterValue(TEXT("Skyline"), SkylineTex);
		SAIL_LOG(Display, TEXT("Skyline: %s.skyline loaded (mountains %.0f to %.0f km)"), *GM->GetLake().FileName, kFromM / 1000.0, kToM / 1000.0);
	}
	if (!Skyline->IsValid()) return;
	// The haze fades the mountains as it fades everything (Koschmieder: contrast exp(-3.912 d / V)).
	SkyMaterial->SetVectorParameterValue(TEXT("SkylineP"), FLinearColor(1.f, float(GM->GetWeatherState().VisibilityKm), 0.f, 0.f));
	if (bSkylinePending && PendingSkyline.IsReady())
	{
		bSkylinePending = false;
		const TArray<float> Result = PendingSkyline.Get();
		if (SkylineTex && SkylineTex->GetResource()) // no renderer (-nullrhi): the upload would drop the pixels unfreed
		{
			TArray<FFloat16Color>* Pixels = new TArray<FFloat16Color>();
			Pixels->SetNum(kAzimuths);
			for (int32 K = 0; K < kAzimuths; ++K)
			{
				FFloat16Color& P = (*Pixels)[K];
				P.R = FFloat16(Result[K]);                       // elevation angle, rad
				P.G = FFloat16(Result[kAzimuths + K] / 1000.f);  // distance, km
				P.B = FFloat16(0.f);
				P.A = FFloat16(1.f);
			}
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, kAzimuths, 1);
			SkylineTex->UpdateTextureRegions(0, 1, Region, kAzimuths * sizeof(FFloat16Color), sizeof(FFloat16Color), reinterpret_cast<uint8*>(Pixels->GetData()),
				[Pixels](uint8*, const FUpdateTextureRegion2D* Rg) { delete Pixels; delete Rg; });
		}
	}
	// Re-marched every 500 m (the parallax of a summit 45 km off is under a pixel per 500 m).
	if (bSkylinePending || FVector::Dist2D(CameraPos, SkylineAt) < 50000.0) return;
	SkylineAt = CameraPos;
	bSkylinePending = true;
	const double X = CameraPos.X / CmPerMeter, Y = CameraPos.Y / CmPerMeter, Eye = FMath::Max(CameraPos.Z / CmPerMeter, 1.0);
	PendingSkyline = Async(EAsyncExecution::ThreadPool, [Sky = Skyline, X, Y, Eye, Count = kAzimuths, From = kFromM, To = kToM]()
	{
		std::vector<float> Angles, Distances;
		Sky->Compute(X, Y, Eye, Count, From, To, Angles, Distances);
		TArray<float> Out;
		Out.Append(Angles.data(), int32(Angles.size()));
		Out.Append(Distances.data(), int32(Distances.size()));
		return Out;
	});
}

void ASailingEnvironment::UpdateHaze()
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!Fog || !GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	const int32 World = USailingSettings::Get()->World;
	// Koschmieder: visibility ~ 3.9 / extinction. Tuned so 25 km is a clear lake day; a downpour is 0.8 km
	// (FStormRain::VisibilityKm, storm look: METAR +TSRA is 1/4 to 1 statute mile).
	// Wide World Rendering PR 4: the clamp reaches 80 km now (a mistral day), FHaze (Haze.h).
	const float Density = float(Sailing::FHaze::FogDensity(W.VisibilityKm));
	UExponentialHeightFogComponent* F = Fog->GetComponent();
	// Perf 4: each fog setter marks the fog's render state dirty when its value changes, and the engine then rebuilds
	// the fog's scene proxy. The inscattering colour follows HazeLight (the metered light, new every frame) and the
	// density the visibility, so the fog was rebuilt every frame. Like the sun's setters (#110) they now move in steps,
	// 3% of the value here, and snap exactly to a lerp's ends (dry, full rain) and to zero.
	auto Stepped = [](float Current, float Want, float EndA = -1.f, float EndB = -1.f)
	{
		return Current != Want && (Want == EndA || Want == EndB || Want == 0.f || FMath::Abs(Current - Want) > 0.03f * FMath::Abs(Want));
	};
	auto SteppedColor = [](const FLinearColor& Current, const FLinearColor& Want)
	{
		return Current != Want && !Current.Equals(Want, 0.03f * FMath::Max3(Want.R, Want.G, Want.B));
	};
	// The haze's thickness: 50 m on the Texas coast and lake (falloff 0.2); a world can give its own scale height
	// (Marseille's sea haze lies under the dry air of a mistral, 400 m). Rain mixes it up toward 200 m.
	const double ScaleHeight = GM->GetLake().FogScaleHeightM;
	const float Dry = ScaleHeight > 0.0 ? float(Sailing::FHaze::HeightFalloff(ScaleHeight)) : 0.2f;
	const float Falloff = FMath::Lerp(Dry, 0.05f, float(W.Rain));
	if (Stepped(F->FogHeightFalloff, Falloff, Dry, 0.05f)) F->SetFogHeightFalloff(Falloff);
	// Visual V5: humidity haze. A humid Texas summer day is milky; a dry norther is crisp; on the bay and offshore,
	// sea-salt haze. The haze thickens the visibility's fog near the surface and whitens it.
	const bool bLow = USailingSettings::Get()->Quality == ESailingQuality::Low;
	const float Haze = FMath::Clamp(float(W.Sky.Haze) + (World >= 1 ? 0.2f : 0.f), 0.f, 1.f);
	const float HazeMul = bLow ? 1.f : FMath::Lerp(0.6f, 1.6f, Haze);
	const float Deck = FMath::SmoothStep(0.5f, 0.95f, float(W.Sky[ECloudLayer::Stratus].Coverage));
	// docs/horizon-sky-colour/: the haze's aerosol is a boundary layer a kilometre or so deep, and it is what whitens the
	// low sky. All of it was in the fog, 50 m deep, which does not reach the sky, so the atmosphere kept the engine's
	// alpine Mie (0.004 per km, about 200 km visibility): a pure Rayleigh horizon, cyan (green over blue 0.96 at 3 deg
	// before the tone curve, against 0.84 for a Preetham sky). Part of the visibility's aerosol now goes to the atmosphere
	// (Mie, its 1.2 km scale height, single-scattering albedo 0.9) and the fog keeps the rest, so the surface visibility
	// is unchanged. Not under a stratus deck or in rain: the clouds do not shadow the atmosphere, and its sunlit aerosol
	// would glow under them (the grey fog lights those skies). And not with the sun under about 12 degrees: there the
	// aerosol's long path dimmed the sunlit faces of the clouds to a dull brown and spread an orange glow over the sky
	// toward the sun, undoing the dusk stills' match (G5); the low sun keeps the fog's haze until the clouds' lighting
	// through the aerosol is checked on its own.
	{
		const double AerosolKm = Sailing::FHaze::AerosolExtinctionPerKm(W.VisibilityKm / HazeMul);
		const float Share = AtmosphereHazeShare(GM->GetLake().AtmosphereProfile.AerosolShare) *
			(1.f - Deck) * (1.f - float(W.Rain)) * FMath::SmoothStep(2.f, 12.f, SunElevationDeg);
		const float MieKm = Share * float(AerosolKm);
		if (Atmosphere)
		{
			USkyAtmosphereComponent* Atmo = Atmosphere->GetComponent();
			const float Scatter = FMath::Max(0.003996f, 0.9f * MieKm), Absorb = FMath::Max(0.000444f, 0.1f * MieKm);
			if (Stepped(Atmo->MieScatteringScale, Scatter, 0.003996f)) Atmo->SetMieScatteringScale(Scatter);
			if (Stepped(Atmo->MieAbsorptionScale, Absorb, 0.000444f)) Atmo->SetMieAbsorptionScale(Absorb);
		}
		FogShare = 1.f - MieKm / float(3.912 * HazeMul / FMath::Clamp(W.VisibilityKm, 0.5, 80.0));
	}
	if (bLow)
	{
		if (Stepped(F->FogDensity, Density * FogShare)) F->SetFogDensity(Density * FogShare);
		return;
	}
	const float HazeDensity = Density * HazeMul * FogShare;
	if (Stepped(F->FogDensity, HazeDensity)) F->SetFogDensity(HazeDensity);
	const FLinearColor Milky(0.62f, 0.66f, 0.72f), Crisp(0.42f, 0.52f, 0.68f), Sea(0.55f, 0.63f, 0.72f);
	// Realism audit 6: under a closed stratus deck the air is lit by the grey deck, not the blue sky: the haze goes neutral
	// grey with the deck (Crisp's blue under an overcast read as clear sky between the deck and the horizon).
	// docs/gulf-haze-band/: and no brighter than the deck that lights it. At (0.58, 0.60, 0.63) the haze at the horizon
	// read a third brighter than the overcast above it, a pale band along the sea's horizon (most of all on the Gulf, with
	// nothing on the horizon to hide it); a real overcast darkens toward the horizon if anything.
	const FLinearColor DeckGrey(0.36f, 0.37f, 0.39f);
	const FLinearColor Tint = FMath::Lerp(FMath::Lerp(Crisp, World >= 1 ? Sea : Milky, Haze), DeckGrey, Deck);
	// The haze glows with the daylight it scatters: under a storm deck and at night it goes dark with the sky.
	static SailingArgs::FCachedFlag ClassicHazeArg(TEXT("SailingClassicHaze"));   // Graphics G5 compare
	const bool bClassicHaze = ClassicHazeArg.Get();
	if (bClassicHaze)
	{
		const FLinearColor Inscatter = Tint * FMath::Lerp(1.f, 0.25f, float(W.CloudDarkness)) * FMath::Lerp(1.f, 0.004f, NightAmount);
		if (SteppedColor(F->FogInscatteringLuminance, Inscatter)) F->SetFogInscatteringColor(Inscatter);
	}
	else
	{
		// Graphics G5: lit by the metered light (HazeLight, which already carries the storm's gloom and the night), and
		// toward sunset the haze takes the low sun's colour, as the sky at the horizon does.
		const float Warm = 1.f - FMath::SmoothStep(0.f, 12.f, SunElevationDeg);
		const FLinearColor Sunset(1.25f, 0.82f, 0.55f);
		const FLinearColor Lit = FMath::Lerp(Tint, Tint * Sunset, Warm * (1.f - NightAmount));
		const FLinearColor Inscatter = Lit * FMath::Lerp(1.f, 0.6f, float(W.CloudDarkness)) * HazeLight;
		if (SteppedColor(F->FogInscatteringLuminance, Inscatter)) F->SetFogInscatteringColor(Inscatter);
		// Analytic fog reaches full opacity at the horizon, which hid the low sun's disc completely; real haze lets a few
		// percent of the disc through, and the disc is thousands of times the sky's brightness.
		const float MaxOpacity = FMath::Lerp(0.9f, 1.f, float(W.Rain));
		if (Stepped(F->FogMaxOpacity, MaxOpacity, 0.9f, 1.f)) F->SetFogMaxOpacity(MaxOpacity);
	}
	// Graphics G8 cinematic look: the haze glows toward a low sun (the analytic fog's directional inscattering, a
	// constant cost). Regional profiles can add a weaker forward-scattering
	// lobe in the natural look. Restore the original settings when inactive.
	if (!bFogDirectionalSaved)
	{
		bFogDirectionalSaved = true;
		SavedFogDirectional = FVector4f(F->DirectionalInscatteringExponent, F->DirectionalInscatteringStartDistance, 0.f, 0.f);
		SavedFogDirectionalColor = F->DirectionalInscatteringLuminance;
	}
	const float RegionalGlow = GM->GetLake().AtmosphereProfile.HorizonGlow * (1.f - Deck) * (1.f - float(W.Rain));
	if (bCinematic || (RegionalGlow > 0.f && SunElevationDeg < 25.f && NightAmount < 1.f))
	{
		const float Glow = (1.f - FMath::SmoothStep(4.f, 25.f, SunElevationDeg)) * (1.f - FMath::SmoothStep(0.2f, 0.6f, float(W.CloudDarkness))) * (1.f - NightAmount) * (bCinematic ? 1.f : RegionalGlow);
		F->SetDirectionalInscatteringExponent(6.f);
		F->SetDirectionalInscatteringStartDistance(800.f * CmPerMeter);
		const FLinearColor GlowColor = FLinearColor(1.f, 0.62f, 0.32f) * (0.9f * Glow * HazeLight);
		if (SteppedColor(F->DirectionalInscatteringLuminance, GlowColor)) F->SetDirectionalInscatteringColor(GlowColor);
	}
	else if (F->DirectionalInscatteringExponent != SavedFogDirectional.X || F->DirectionalInscatteringLuminance != SavedFogDirectionalColor)
	{
		F->SetDirectionalInscatteringExponent(SavedFogDirectional.X);
		F->SetDirectionalInscatteringStartDistance(SavedFogDirectional.Y);
		F->SetDirectionalInscatteringColor(SavedFogDirectionalColor);
	}
	// Volumetric fog: the sun scatters in it, so shafts show through gaps in the cloud (forward-scattering haze).
	if (!F->bEnableVolumetricFog) F->SetVolumetricFog(true);
	F->SetVolumetricFogScatteringDistribution(0.75f);
	// docs/far-haze/: the volumetric fog draws the haze inside its distance (3 km), where the analytic fog stops. Its
	// extinction scale was 0.12 to 0.3 by eye, which made the first 3 km five to eleven times clearer than the visibility
	// (a 25 km day showed the shore at 3 km as through 180 km), and the haze then started at full strength at 3 km: every
	// shore inside it the same dark band. 2 ln 2 gives it the analytic fog's extinction (the haze is already in the density).
	static SailingArgs::FCachedFlag ClassicVolumetricArg(TEXT("SailingClassicVolumetricHaze"));
	const float Extinction = ClassicVolumetricArg.Get() ? FMath::Lerp(0.12f, 0.3f, Haze) : float(Sailing::FHaze::VolumetricExtinctionScale);
	if (Stepped(F->VolumetricFogExtinctionScale, Extinction)) F->SetVolumetricFogExtinctionScale(Extinction);
	F->SetVolumetricFogAlbedo(FColor(240, 244, 250));
	float VolumetricDistance = float(FMath::Lerp(3000.f, 1200.f, float(W.Rain)) * CmPerMeter);
	// docs/far-haze/: where Lumen lights the scene, the volumetric fog takes its skylight from Lumen's translucency volume
	// (VolumetricFog.usf), which ends 80 m out. Past it the fog had only the sun's lobe: from there to 3 km the haze was
	// darker than the sky-lit analytic fog it hands over to, a grey veil over the low sky and the shores (at the matched
	// extinction, the horizon 15% darker). It stops at Lumen's volume now, and the analytic fog takes the haze from there;
	// the shafts it is for are the shadows of the boat and sails, close by.
	static const IConsoleVariable* GIMethod = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicGlobalIlluminationMethod"));
	static const IConsoleVariable* LumenVolumeEnd = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.TranslucencyVolume.EndDistanceFromCamera"));
	if (!ClassicVolumetricArg.Get() && GIMethod && LumenVolumeEnd && GIMethod->GetInt() == 1)
		VolumetricDistance = FMath::Min(VolumetricDistance, LumenVolumeEnd->GetFloat());
	if (Stepped(F->VolumetricFogDistance, VolumetricDistance, float(3000.f * CmPerMeter), float(1200.f * CmPerMeter))) F->SetVolumetricFogDistance(VolumetricDistance);
}

void ASailingEnvironment::UpdateSkyDome(const FVector& SunTrue, const FVector& MoonTrue, float MoonLuminance, float MoonLit, float Night, double UnixUtc)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!SkyMaterial || !GM) return;
	// Stars: local sidereal time from the date (GMST, IAU 1982 to a few seconds), then the rotation from the lake's
	// horizon frame (X north, Y east, Z up) to equatorial (X toward RA 0, Z the celestial pole).
	const double JD = UnixUtc / 86400.0 + 2440587.5;
	const double Gmst = FMath::Fmod(18.697374558 + 24.06570982441908 * (JD - 2451545.0), 24.0);
	const double Lst = (Gmst + GM->GetLake().Longitude / 15.0) * 15.0 * kDegToRad;
	const double Phi = GM->GetLake().Latitude * kDegToRad;
	const FVector M0(-FMath::Sin(Phi), 0.0, FMath::Cos(Phi)), West(0.0, -1.0, 0.0), Pole(FMath::Cos(Phi), 0.0, FMath::Sin(Phi));
	const FVector R0 = M0 * FMath::Cos(Lst) + West * FMath::Sin(Lst);
	const FVector R1 = M0 * FMath::Sin(Lst) - West * FMath::Cos(Lst);
	SkyMaterial->SetVectorParameterValue(TEXT("StarRot0"), FLinearColor(float(R0.X), float(R0.Y), float(R0.Z), 0.f));
	SkyMaterial->SetVectorParameterValue(TEXT("StarRot1"), FLinearColor(float(R1.X), float(R1.Y), float(R1.Z), 0.f));
	SkyMaterial->SetVectorParameterValue(TEXT("StarRot2"), FLinearColor(float(Pole.X), float(Pole.Y), float(Pole.Z), 0.f));
	// Star brightness tracks the moonlight's scale (both exposed by the same night exposure); a bright moon washes the
	// faint stars and the Milky Way out a little.
	const float StarScale = float(SunIntensity) * 0.006f * Night * (1.f - 0.6f * MoonLit);
	// City light domes (Visual V6; Wide World Rendering PR 3: from the world's <World>.farlights.json, up to four, the
	// brightest first: from Frioul, Marseille to the east and La Ciotat to the south-east at once). Each falls off with
	// distance from its light weight; the sky draws a dome toward each.
	struct FDome { float Glow, Az; };
	TArray<FDome, TInlineAllocator<8>> Domes;
	const TArray<FFarLightsData::FCity>& Cities = GM->GetLake().FarLights.Cities;
	if (Cities.Num() > 0)
	{
		FVector CamM = FVector::ZeroVector;
		if (APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0)) CamM = SailingFrame::ToMapCm(GetWorld(), PCM->GetCameraLocation()) / 100.0;   // the map frame (the city domes are)
		for (const FFarLightsData::FCity& C : Cities)
		{
			const double North = (C.XY.X - CamM.X) / 1000.0, East = (C.XY.Y - CamM.Y) / 1000.0;
			const double Km = FMath::Max(FMath::Sqrt(North * North + East * East), 5.0);
			// Capped: from inside a city's own lights (the Vieux-Port in Marseille) its dome is no brighter than Houston's
			// from Kemah.
			Domes.Add({ float(FMath::Min(C.Light * FMath::Pow(30.0 / Km, 1.5), 1.2)), float(FMath::Atan2(East, North)) });
		}
	}
	else
	{
		// A bake without far lights: the old Texas list (Dallas, Houston, Texas City, Fort Worth).
		struct FCityLL { double Lat, Lon, Light; };
		static const FCityLL Texas[] = { { 32.78, -96.80, 1.0 }, { 29.76, -95.37, 1.3 }, { 29.39, -94.92, 0.35 }, { 32.75, -97.33, 0.6 } };
		const double CosLat = FMath::Cos(GM->GetLake().Latitude * kDegToRad);
		for (const FCityLL& C : Texas)
		{
			const double North = (C.Lat - GM->GetLake().Latitude) * 111.2, East = (C.Lon - GM->GetLake().Longitude) * 111.2 * CosLat;
			const double Km = FMath::Max(FMath::Sqrt(North * North + East * East), 5.0);
			Domes.Add({ float(C.Light * FMath::Pow(30.0 / Km, 1.5)), float(FMath::Atan2(East, North)) });
		}
	}
	Domes.Sort([](const FDome& A, const FDome& B) { return A.Glow > B.Glow; });
	float GlowParams[8] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float GlowTotal = 0.f;
	const float GlowUnit = float(SunIntensity) * 0.006f * NightAmount * 1.1f;
	// The domes share the brightest one's light (the sky's total stays what the single dome gave: more domes spread it
	// round the horizon, they do not brighten the night).
	float Sum = 0.f;
	for (int32 I = 0; I < FMath::Min(Domes.Num(), 4); ++I) Sum += Domes[I].Glow;
	const float Share = (Domes.Num() > 0 && Sum > 0.f) ? Domes[0].Glow / Sum : 0.f;
	for (int32 I = 0; I < FMath::Min(Domes.Num(), 4); ++I)
	{
		GlowParams[2 * I] = Domes[I].Az;
		GlowParams[2 * I + 1] = Domes[I].Glow * Share * GlowUnit;
		GlowTotal += GlowParams[2 * I + 1];
	}
	SkyMaterial->SetVectorParameterValue(TEXT("NightParams"), FLinearColor(StarScale, GlowTotal, GlowParams[0], GetWorld()->GetTimeSeconds()));
	SkyMaterial->SetVectorParameterValue(TEXT("GlowDomesA"), FLinearColor(GlowParams[0], GlowParams[1], GlowParams[2], GlowParams[3]));
	SkyMaterial->SetVectorParameterValue(TEXT("GlowDomesB"), FLinearColor(GlowParams[4], GlowParams[5], GlowParams[6], GlowParams[7]));
	// docs/night-clouds/: the same domes light the clouds' bases from below: GlowLum.rgb is an opaque base's glow (CLOUD_CODE,
	// the live clouds; w 1 at night) and CloudGlow the same per unit of the domes' total for the far clouds the sky draws
	// from the cache. kCloudGlow: a base's glow per unit of the domes' total strength; -SailingCloudGlow=<scale> measures.
	constexpr float kCloudGlow = 0.35f;
	static float GlowScale = -1.f;
	if (GlowScale < 0.f) { GlowScale = 1.f; FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudGlow="), GlowScale); }
	SkyMaterial->SetScalarParameterValue(TEXT("CloudGlow"), kCloudGlow * GlowScale);
	if (CloudMaterial)
	{
		const float G = GlowTotal * kCloudGlow * GlowScale;
		CloudMaterial->SetVectorParameterValue(TEXT("GlowLum"), FLinearColor(G, 0.70f * G, 0.42f * G, GlowTotal > 0.f ? 1.f : 0.f));
		CloudMaterial->SetVectorParameterValue(TEXT("GlowDomesA"), FLinearColor(GlowParams[0], GlowParams[1], GlowParams[2], GlowParams[3]));
		CloudMaterial->SetVectorParameterValue(TEXT("GlowDomesB"), FLinearColor(GlowParams[4], GlowParams[5], GlowParams[6], GlowParams[7]));
	}
	SkyMaterial->SetVectorParameterValue(TEXT("MoonDir"), FLinearColor(float(MoonTrue.X), float(MoonTrue.Y), float(MoonTrue.Z), MoonTrue.Z > -0.02f ? MoonLuminance : 0.f));
	// Earthshine: the dark limb at about a few thousandths of the lit side (strongest near new moon).
	SkyMaterial->SetVectorParameterValue(TEXT("SunTrue"), FLinearColor(float(SunTrue.X), float(SunTrue.Y), float(SunTrue.Z), 0.004f * (1.f - MoonLit)));
}
