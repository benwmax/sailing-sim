#include "PowerVesselActor.h"
#include "SailingAngles.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "SailingSettings.h"
#include "SailingGameMode.h"
#include "BenchRunner.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SailingAudio.h"
#include "Waves.h"
#include "HAL/IConsoleManager.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

using namespace Sailing;

namespace PowerVesselLocal
{
	// The release switch for vessel water Build 2 (docs/vessel-ride/). 0 here ships power vessels at height 0 with the scripted rock.
	int32 GPowerVesselRide = 1;
	FAutoConsoleVariableRef CVarPowerVesselRide(TEXT("sailing.PowerVesselRide"), GPowerVesselRide,
		TEXT("Power vessels ride the waves (1 on, 0 off: height 0 and a scripted rock, as before)."));
}

namespace
{
	const FLinearColor HullWhite(0.9f, 0.9f, 0.88f), HullDark(0.05f, 0.05f, 0.06f), HullSteel(0.35f, 0.36f, 0.38f);
	const FLinearColor NavRed(1.f, 0.04f, 0.03f), NavGreen(0.05f, 1.f, 0.2f), NavWhite(1.f, 0.95f, 0.85f);
	constexpr float Masthead[2] = { -112.5f, 112.5f };
	// Sidelights show from right ahead, cutting off within 1 to 3 degrees across the bow (Annex I, 9(a)): both are
	// seen from dead ahead.
	constexpr float Starboard[2] = { -2.f, 112.5f };
	constexpr float Port[2] = { -112.5f, 2.f };
	constexpr float AllRound[2] = { -180.f, 180.f };
}

APowerVesselActor::APowerVesselActor()
{
	PrimaryActorTick.bCanEverTick = false; // the traffic manager moves her
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(TEXT("/Game/Materials/M_Emissive.M_Emissive"));
	// Found here so the cook includes it: nothing else references M_Smoke, and a path-only LoadObject finds no package in
	// the packaged game. Each actor copies it from the class default, so it survives the front end's cast-off reload.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoke(TEXT("/Game/Materials/M_Smoke.M_Smoke"));
	Cube = CubeMesh.Object;
	Cylinder = CylinderMesh.Object;
	Cone = ConeMesh.Object;
	Sphere = SphereMesh.Object;
	ShapeMaterial = Basic.Object;
	EmissiveMaterial = Emissive.Object;
	SmokeMaterial = Smoke.Object;
}

UStaticMeshComponent* APowerVesselActor::Part(UStaticMesh* Mesh, const FVector& LocationM, const FVector& SizeM, const FLinearColor& Color, const FRotator& Rotation)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Root);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetRelativeLocation(LocationM * 100.0);
	C->SetRelativeRotation(Rotation);
	C->SetRelativeScale3D(SizeM); // basic shapes are 1 m across
	C->RegisterComponent();
	if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		C->SetMaterial(0, Mid);
	}
	Parts.Add(C);
	return C;
}

bool APowerVesselActor::Model(const TCHAR* Name, const FVector& LocationM, const FVector& Scale)
{
	// Visual V6: the Blender-built hulls (Tools/blender/build_vessels.py) on Medium and High; Low keeps the boxes.
	if (USailingSettings::Get()->Quality == ESailingQuality::Low) return false;
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Vessels/%s.%s"), Name, Name));
	if (!Mesh) return false;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Root);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetRelativeLocation(LocationM * 100.0);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	Parts.Add(C);
	return true;
}

void APowerVesselActor::Containers(float Beam)
{
	// Boxes stacked three to six high in the fourteen bays, a few bays light, colours of the big lines' fleets.
	UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Vessels/SM_Container_40.SM_Container_40"));
	if (!Box) return;
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(Root);
	C->SetStaticMesh(Box);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->NumCustomDataFloats = 3;
	C->RegisterComponent();
	static const FLinearColor Lines[] = { FLinearColor(0.02f, 0.06f, 0.20f), FLinearColor(0.35f, 0.03f, 0.02f), FLinearColor(0.45f, 0.45f, 0.42f),
		FLinearColor(0.02f, 0.15f, 0.07f), FLinearColor(0.55f, 0.20f, 0.02f), FLinearColor(0.20f, 0.12f, 0.05f), FLinearColor(0.70f, 0.70f, 0.68f),
		FLinearColor(0.03f, 0.10f, 0.22f), FLinearColor(0.08f, 0.08f, 0.09f) };
	uint32 Seed = uint32(GetUniqueID()) * 2654435761u;
	auto Rand = [&]() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / float(1 << 24); };
	const int32 Rows = FMath::FloorToInt32(Beam * 0.86f / 2.5f);
	for (int32 Bay = 0; Bay < 14; ++Bay)
	{
		const float X = -74.f + Bay * 12.8f;
		const int32 Base = 3 + int32(Rand() * 3.f);
		for (int32 R = 0; R < Rows; ++R)
		{
			const float Y = (R - 0.5f * (Rows - 1)) * 2.5f;
			const int32 Tiers = FMath::Max(0, Base + int32(Rand() * 2.f) - (R == 0 || R == Rows - 1 ? 1 : 0));
			for (int32 T = 0; T < Tiers; ++T)
			{
				const int32 I = C->AddInstance(FTransform(FVector(X, Y, 12.8f + T * 2.59f) * 100.0));
				const FLinearColor L = Lines[int32(Rand() * UE_ARRAY_COUNT(Lines)) % UE_ARRAY_COUNT(Lines)] * (0.85f + 0.3f * Rand());
				const float D[3] = { L.R, L.G, L.B };
				C->SetCustomData(I, TArrayView<const float>(D, 3), false);
			}
		}
	}
	Parts.Add(C);
}

void APowerVesselActor::Light(const FVector& LocationM, const FLinearColor& Color, float ArcFrom, float ArcTo)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Root);
	C->SetStaticMesh(Sphere);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetRelativeLocation(LocationM * 100.0);
	C->SetRelativeScale3D(FVector(0.2f));
	C->RegisterComponent();
	if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(EmissiveMaterial, this))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetScalarParameterValue(TEXT("Intensity"), 200.f);
		C->SetMaterial(0, Mid);
	}
	C->SetVisibility(false);
	FNavLight L;
	L.Mesh = C;
	L.Local = LocationM;
	L.ArcFrom = ArcFrom;
	L.ArcTo = ArcTo;
	Lights.Add(L);
	Parts.Add(C);
}

void APowerVesselActor::Build(ETrafficKind InKind, bool bTanker)
{
	Kind = InKind;
	// Sound (Visual V7): the engine where it is, and the gulls that follow a shrimper working her nets.
	if (Kind != ETrafficKind::Committee)
	{
		USailingWorldSynth* Engine = nullptr;
		const bool bOutboard = Kind == ETrafficKind::Powerboat;
		SailingSound::MakeWorldSound(this, Root, bOutboard ? EWorldSound::Outboard : EWorldSound::Diesel, bOutboard ? 350.f : (Kind == ETrafficKind::Ship ? 1500.f : 700.f), Engine);
		Voices.Add(Engine);
		if (Kind == ETrafficKind::Trawler)
		{
			USailingWorldSynth* Gulls = nullptr;
			SailingSound::MakeWorldSound(this, Root, EWorldSound::Gulls, 500.f, Gulls);
			Gulls->Level = 0.8f;
			Gulls->Rate = 1.f;
			Voices.Add(Gulls);
		}
	}
	auto Sidelights = [&](float X, float Y, float Z)
	{
		Light(FVector(X, Y, Z), NavGreen, Starboard[0], Starboard[1]);
		Light(FVector(X, -Y, Z), NavRed, Port[0], Port[1]);
	};
	auto Stern = [&](float X, float Z, const FLinearColor& Color = NavWhite) { Light(FVector(X, 0.f, Z), Color, 112.5f, 247.5f); };
	switch (Kind)
	{
	case ETrafficKind::Powerboat:
	{
		// A 21 ft center console: white hull, blue boot stripe, console and outboard.
		const bool bModel = Model(TEXT("SM_Vessel_Runabout"), FVector::ZeroVector);
		if (!bModel)
		{
			Part(Cube, FVector(-0.3, 0, 0.35), FVector(4.6, 2.3, 0.8), HullWhite);
			Part(Cube, FVector(2.3, 0, 0.4), FVector(1.7, 1.6, 0.75), HullWhite, FRotator(0, 0, 0));
			Part(Cube, FVector(-0.3, 0, -0.02), FVector(4.6, 2.32, 0.12), FLinearColor(0.05f, 0.15f, 0.45f));
			Part(Cube, FVector(0.4, 0, 1.2), FVector(0.7, 0.8, 1.0), HullWhite);
			Part(Cylinder, FVector(-2.75, 0, 0.6), FVector(0.35, 0.35, 1.2), HullDark);
			Part(Cylinder, FVector(-0.3, 0, 1.3), FVector(0.45, 0.45, 1.2), FLinearColor(0.9f, 0.6f, 0.1f));
		}
		// Rule 23(c): under 12 m, sidelights and an all-round white light instead of masthead and stern lights.
		Sidelights(2.6f, 0.6f, 0.95f);
		Light(FVector(-2.6f, 0.f, 2.4f), NavWhite, AllRound[0], AllRound[1]);
		if (!bModel) Part(Cylinder, FVector(-2.6, 0, 1.6), FVector(0.05, 0.05, 1.6), HullSteel);
		break;
	}
	case ETrafficKind::Trawler:
	case ETrafficKind::Committee:
	{
		const bool bCommittee = Kind == ETrafficKind::Committee;
		const float L = bCommittee ? 11.f : 21.f, B = bCommittee ? 3.8f : 6.5f;
		const float MastX = bCommittee ? 0.f : L * 0.02f, MastH = bCommittee ? 6.f : 11.f;
		const bool bModel = Model(bCommittee ? TEXT("SM_Vessel_Committee") : TEXT("SM_Vessel_Shrimper"), FVector::ZeroVector);
		if (!bModel)
		{
			Part(Cube, FVector(0, 0, 0.6), FVector(L * 0.85f, B, 2.0), bCommittee ? HullWhite : FLinearColor(0.15f, 0.3f, 0.2f));
			Part(Cube, FVector(L * 0.42f, 0, 0.8), FVector(L * 0.2f, B * 0.7f, 1.8), bCommittee ? HullWhite : FLinearColor(0.15f, 0.3f, 0.2f), FRotator(0, 45, 0));
			Part(Cube, FVector(L * 0.18f, 0, 2.6), FVector(L * 0.22f, B * 0.6f, 2.2), HullWhite);
			Part(Cylinder, FVector(MastX, 0, 1.6 + MastH * 0.5f), FVector(0.25, 0.25, MastH), HullSteel);
		}
		if (bCommittee)
		{
			// The race committee's orange flag, and at anchor: a white all-round light (Rule 30) and a black ball by day.
			Part(Cube, FVector(MastX - 0.6f, 0, 1.6 + MastH - 0.5f), FVector(1.2, 0.03, 0.8), FLinearColor(1.f, 0.35f, 0.02f));
			Light(FVector(L * 0.4f, 0.f, 4.f), NavWhite, AllRound[0], AllRound[1]);
			DayShapes.Add(Part(Sphere, FVector(L * 0.4f, 0, 3.4), FVector(0.6), HullDark));
			if (!bModel) Part(Cylinder, FVector(L * 0.4f, 0, 2.6), FVector(0.06, 0.06, 1.6), HullSteel);
			break;
		}
		// Outriggers swung out with the nets towing astern.
		if (!bModel)
		{
			Part(Cylinder, FVector(MastX, 4.5, 4.5), FVector(0.15, 0.15, 10.0), HullSteel, FRotator(0, 0, -60));
			Part(Cylinder, FVector(MastX, -4.5, 4.5), FVector(0.15, 0.15, 10.0), HullSteel, FRotator(0, 0, 60));
			Part(Cylinder, FVector(-12.0, 9.0, 0.8), FVector(0.04, 0.04, 26.0), HullDark, FRotator(80, 18, 0));
			Part(Cylinder, FVector(-12.0, -9.0, 0.8), FVector(0.04, 0.04, 26.0), HullDark, FRotator(80, -18, 0));
		}
		// Rule 26(b): trawling, green over white all-round; by day two cones with their points together.
		Light(FVector(MastX, 0.f, 1.6f + MastH + 0.6f), NavGreen, AllRound[0], AllRound[1]);
		Light(FVector(MastX, 0.f, 1.6f + MastH - 0.6f), NavWhite, AllRound[0], AllRound[1]);
		DayShapes.Add(Part(Cone, FVector(MastX + 0.4f, 0, 1.6 + MastH - 2.4f), FVector(0.8, 0.8, 0.8), HullDark, FRotator(180, 0, 0)));
		DayShapes.Add(Part(Cone, FVector(MastX + 0.4f, 0, 1.6 + MastH - 3.2f), FVector(0.8, 0.8, 0.8), HullDark));
		Sidelights(L * 0.2f, B * 0.32f, 3.4f);
		Stern(-L * 0.42f, 2.0f);
		break;
	}
	case ETrafficKind::TugAndTow:
	{
		// A towboat pushing two hopper barges ahead: 120 m in all. Barges forward of the tug.
		const FLinearColor Rust(0.35f, 0.15f, 0.07f), Hopper(0.18f, 0.18f, 0.2f);
		// Models: a jumbo hopper at the head of the tow, a shorter one behind it, the towboat's knees against that.
		if (!(Model(TEXT("SM_Barge_Hopper"), FVector(30.25, 0, 0)) && Model(TEXT("SM_Barge_Hopper"), FVector(-15.0, 0, 0), FVector(32.0 / 59.5, 1.0, 1.0))
			&& Model(TEXT("SM_Vessel_Towboat"), FVector(-45.0, 0, 0))))
		{
			Part(Cube, FVector(31.0, 0, 1.0), FVector(58.0, 10.6, 3.6), Rust);
			Part(Cube, FVector(31.0, 0, 3.0), FVector(52.0, 8.0, 0.8), Hopper);
			Part(Cube, FVector(-15.0, 0, 1.0), FVector(32.0, 10.6, 3.6), Rust);
			Part(Cube, FVector(-15.0, 0, 3.0), FVector(28.0, 8.0, 0.8), Hopper);
			Part(Cube, FVector(-45.0, 0, 1.4), FVector(26.0, 10.0, 3.6), HullWhite);
			Part(Cube, FVector(-46.0, 0, 5.4), FVector(12.0, 8.0, 4.4), HullWhite);
			Part(Cube, FVector(-46.0, 0, 9.3), FVector(6.0, 7.0, 3.4), FLinearColor(0.15f, 0.25f, 0.45f));
			Part(Cylinder, FVector(-46.0, 0, 13.5), FVector(0.3, 0.3, 5.0), HullSteel);
		}
		// Pushing ahead (Rule 24(c)): two masthead lights, sidelights, sternlight; sidelights also at the head of the tow.
		Light(FVector(-46.f, 0.f, 15.6f), NavWhite, Masthead[0], Masthead[1]);
		Light(FVector(-46.f, 0.f, 14.6f), NavWhite, Masthead[0], Masthead[1]);
		Sidelights(59.5f, 5.0f, 3.2f);
		Sidelights(-44.f, 3.6f, 9.0f);
		Stern(-58.f, 4.0f);
		// Restricted in her ability to maneuver (Rule 27(b)): red-white-red all-round; ball-diamond-ball by day.
		Light(FVector(-47.f, 0.f, 13.6f), NavRed, AllRound[0], AllRound[1]);
		Light(FVector(-47.f, 0.f, 12.8f), NavWhite, AllRound[0], AllRound[1]);
		Light(FVector(-47.f, 0.f, 12.0f), NavRed, AllRound[0], AllRound[1]);
		DayShapes.Add(Part(Sphere, FVector(-45.0, 0, 13.2), FVector(0.7), HullDark));
		DayShapes.Add(Part(Cube, FVector(-45.0, 0, 12.3), FVector(0.5, 0.5, 0.5), HullDark, FRotator(45, 0, 45)));
		DayShapes.Add(Part(Sphere, FVector(-45.0, 0, 11.4), FVector(0.7), HullDark));
		break;
	}
	case ETrafficKind::Ship:
	{
		// A product tanker: black topsides, red boot top, white house aft, a funnel; pipework on deck.
		const float L = 230.f, B = 32.f;
		if (bTanker && Model(TEXT("SM_Vessel_Tanker"), FVector::ZeroVector))
		{
			// The Gulf Pride (build_vessels.py tanker()): masthead lights on the foremast and higher on the radar mast aft
			// (Rule 23(a)), sidelights on the bridge wings, sternlight; constrained by her draft (Rule 28), three reds on
			// the radar mast; a cylinder by day.
			Light(FVector(100.f, 0.f, 26.f), NavWhite, Masthead[0], Masthead[1]);
			Light(FVector(-89.f, 0.f, 33.2f), NavWhite, Masthead[0], Masthead[1]);
			Sidelights(-86.f, B * 0.51f + 0.3f, 22.5f);
			Stern(-114.f, 8.5f);
			Light(FVector(-89.6f, 0.f, 31.f), NavRed, AllRound[0], AllRound[1]);
			Light(FVector(-89.6f, 0.f, 29.5f), NavRed, AllRound[0], AllRound[1]);
			Light(FVector(-89.6f, 0.f, 28.f), NavRed, AllRound[0], AllRound[1]);
			DayShapes.Add(Part(Cylinder, FVector(-87, 0, 29.5), FVector(1.5, 1.5, 3.0), HullDark));
			break;
		}
		if (!bTanker && Model(TEXT("SM_Vessel_Container"), FVector::ZeroVector))
		{
			// A feeder container ship: masthead lights on the foremast and higher aft (Rule 23(a)), sidelights on the
			// bridge wings, sternlight; constrained by her draft (Rule 28), three reds; a cylinder by day.
			Containers(B);
			Light(FVector(100.f, 0.f, 32.f), NavWhite, Masthead[0], Masthead[1]);
			Light(FVector(-90.f, 0.f, 43.f), NavWhite, Masthead[0], Masthead[1]);
			Sidelights(-92.f, B * 0.51f + 0.3f, 28.f);
			Stern(-115.f, 12.f);
			Light(FVector(-92.f, 0.f, 41.f), NavRed, AllRound[0], AllRound[1]);
			Light(FVector(-92.f, 0.f, 39.f), NavRed, AllRound[0], AllRound[1]);
			Light(FVector(-92.f, 0.f, 37.f), NavRed, AllRound[0], AllRound[1]);
			DayShapes.Add(Part(Cylinder, FVector(-88, 0, 38.5), FVector(1.5, 1.5, 3.0), HullDark));
			break;
		}
		Part(Cube, FVector(-5, 0, 4.0), FVector(L * 0.86f, B, 14.0), FLinearColor(0.07f, 0.08f, 0.1f));
		Part(Cube, FVector(L * 0.45f, 0, 4.5), FVector(L * 0.16f, B * 0.72f, 13.0), FLinearColor(0.07f, 0.08f, 0.1f), FRotator(0, 45, 0));
		Part(Cube, FVector(-5, 0, -2.2), FVector(L * 0.86f, B + 0.1f, 1.8), FLinearColor(0.45f, 0.07f, 0.06f));
		Part(Cube, FVector(-90, 0, 18.0), FVector(18.0, B * 0.9f, 14.0), HullWhite);
		Part(Cube, FVector(-92, 0, 26.5), FVector(10.0, B * 1.02f, 3.0), HullWhite);
		Part(Cylinder, FVector(-100, 0, 28.0), FVector(5.0, 5.0, 12.0), FLinearColor(0.75f, 0.1f, 0.08f));
		Part(Cube, FVector(10, 0, 11.6), FVector(150.0, 2.0, 1.2), FLinearColor(0.4f, 0.4f, 0.1f));
		Part(Cylinder, FVector(60, 0, 21.0), FVector(0.6, 0.6, 20.0), HullSteel);
		Part(Cylinder, FVector(-90, 0, 36.0), FVector(0.4, 0.4, 12.0), HullSteel);
		// Masthead lights forward and higher aft (Rule 23(a)), sidelights on the bridge wings, sternlight.
		Light(FVector(60.f, 0.f, 31.f), NavWhite, Masthead[0], Masthead[1]);
		Light(FVector(-90.f, 0.f, 42.f), NavWhite, Masthead[0], Masthead[1]);
		Sidelights(-86.f, B * 0.5f + 0.4f, 27.f);
		Stern(-114.f, 12.f);
		// Constrained by her draft (Rule 28): three all-round reds in a vertical line; a cylinder by day.
		Light(FVector(-92.f, 0.f, 40.f), NavRed, AllRound[0], AllRound[1]);
		Light(FVector(-92.f, 0.f, 38.f), NavRed, AllRound[0], AllRound[1]);
		Light(FVector(-92.f, 0.f, 36.f), NavRed, AllRound[0], AllRound[1]);
		DayShapes.Add(Part(Cylinder, FVector(-88, 0, 38.5), FVector(1.5, 1.5, 3.0), HullDark));
		break;
	}
	default:
		break;
	}
}

void APowerVesselActor::UpdateFrom(const FTrafficVessel& V, bool bDark, const FVector& Observer, float Time)
{
	const FVesselSnapshot S = V.Snapshot();
	for (USailingWorldSynth* Voice : Voices)
	{
		if (Voice->Kind == EWorldSound::Gulls) continue;
		const float Throttle = FMath::Clamp(float(FMath::Sqrt(S.VX * S.VX + S.VY * S.VY) / FMath::Max(V.Power.Type.CruiseKnots * 0.514444, 1.0)), 0.f, 1.f);
		Voice->Rate = Throttle;
		Voice->Level = 0.35f + 0.65f * Throttle;
	}
	// A little pitch and roll so she is not frozen on the water; heavier vessels move less.
	const float Motion = FMath::Clamp(6.f / float(V.Power.Type.Length), 0.02f, 0.6f);
	const FRotator Rot(Motion * FMath::Sin(Time * 0.9f + S.Id), FMath::RadiansToDegrees(S.Heading), Motion * 1.6f * FMath::Sin(Time * 0.7f + 2.f * S.Id));
	// Feedback #26: drawn back along her course to the world's render time (at most a step), as the water and the boats are.
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const double Lag = GM ? FMath::Clamp(GM->GetSimTime() - GM->GetRenderTime(), 0.0, 1.0 / 60.0) : 0.0;
	// Vessel water Build 2 (docs/vessel-ride/): she rides the sea drawn under her, at the render time: height the mean of the
	// waves at her bow, stern, beams and middle, pitch and roll their slopes, low-passed by her length (a powerboat follows
	// the chop, a ship hardly moves). A third of the scripted rock stays, so she is never frozen on flat water.
	static SailingArgs::FCachedFlag ClassicRideArg(TEXT("SailingClassicPowerVessels"));
	const double DrawX = S.X - S.VX * Lag, DrawY = S.Y - S.VY * Lag;
	if (GM && PowerVesselLocal::GPowerVesselRide != 0 && !ClassicRideArg.Get())
	{
		const FWaveField& Waves = GM->GetWaves();
		const double RenderT = GM->GetRenderTime();
		const float RideDt = LastRideTime < 0.f ? 0.f : FMath::Clamp(Time - LastRideTime, 0.f, 0.25f);
		LastRideTime = Time;
		Ride.Update(RideDt, DrawX, DrawY, S.Heading, V.Power.Type.Length, V.Power.Type.Beam,
			[&Waves, RenderT](double X, double Y) { return Waves.Height(X, Y, RenderT); });
		const double RockPitch = FMath::DegreesToRadians(0.33 * Motion * FMath::Sin(Time * 0.9f + S.Id));
		const double RockRoll = FMath::DegreesToRadians(0.33 * Motion * 1.6f * FMath::Sin(Time * 0.7f + 2.f * S.Id));
		const Quat Q = Quat::FromYawPitchRoll(S.Heading, Ride.PitchDown() + RockPitch, Ride.RollUp() + RockRoll);
		SetActorLocationAndRotation(SailingFrame::ToWorld(GetWorld(), DrawX, DrawY, Ride.Heave()), FQuat(Q.X, Q.Y, Q.Z, Q.W));
	}
	else
	{
		Ride.Reset();
		LastRideTime = -1.f;
		SetActorLocationAndRotation(SailingFrame::ToWorld(GetWorld(), DrawX, DrawY, 0.0), Rot);
	}
	const FVector D = Observer - GetActorLocation();
	const float Rel = SailingAngles::WrapDegrees(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X) - S.Heading));
	const float Dist = float(D.Size()) / 100.f;
	for (const FNavLight& L : Lights)
	{
		bool bArc;
		if (L.ArcTo > 180.f) bArc = Rel >= L.ArcFrom || Rel <= L.ArcTo - 360.f; // a sternlight's arc wraps through 180
		else bArc = Rel >= L.ArcFrom && Rel <= L.ArcTo;
		const bool bOn = bDark && bArc;
		L.Mesh->SetVisibility(bOn);
		// Drawn at least about two pixels across at any distance, as a light is seen.
		if (bOn) L.Mesh->SetRelativeScale3D(FVector(FMath::Max(0.25f, Dist * 0.0025f)));
	}
	for (UStaticMeshComponent* Shape : DayShapes) Shape->SetVisibility(!bDark);
	UpdateExhaust(V, Observer, Time);
}

void APowerVesselActor::UpdateExhaust(const FTrafficVessel& V, const FVector& Observer, float Time)
{
	static SailingArgs::FCachedFlag NoExhaustArg(TEXT("SailingNoExhaust"));
	if (USailingSettings::Get()->Quality != ESailingQuality::Ultra || Kind == ETrafficKind::Committee || Kind == ETrafficKind::Sailboat || NoExhaustArg.Get()) return;
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	if (!GM) return;
	const float Dt = LastExhaustTime < 0.f ? 0.f : FMath::Clamp(Time - LastExhaustTime, 0.f, 0.1f);
	LastExhaustTime = Time;
	const float DistM = float(FVector::Dist(Observer, GetActorLocation())) / 100.f;
	if (DistM > 3000.f && Puffs.Num() == 0) return;
	constexpr int32 kMaxPuffs = 64;
	if (!Exhaust)
	{
		if (!SmokeMaterial) SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Smoke.M_Smoke"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!SmokeMaterial) return;
		Exhaust = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Exhaust"));
		Exhaust->SetupAttachment(Root);
		Exhaust->SetStaticMesh(Sphere);
		Exhaust->SetMaterial(0, SmokeMaterial);
		Exhaust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Exhaust->SetCastShadow(false);
		Exhaust->SetUsingAbsoluteLocation(true);
		Exhaust->SetUsingAbsoluteRotation(true);
		Exhaust->SetUsingAbsoluteScale(true);
		Exhaust->NumCustomDataFloats = 2;
		Exhaust->RegisterComponent();
		TArray<FTransform> Hidden;
		// (Unused puffs are parked at the vessel, at zero scale: 10 km down at the world's origin they stretched the component's
		// bounds to a 5 km sphere, as the water's spray did.)
		Hidden.Init(FTransform(FQuat::Identity, GetActorLocation(), FVector::ZeroVector), kMaxPuffs);
		Exhaust->AddInstances(Hidden, false, true);
		ExhaustRng.Initialize(int32(V.Snapshot().Id) * 7919 + 13);
		UE_LOG(LogTemp, Display, TEXT("Exhaust: %s %d at %.0f, %.0f m"), ANSI_TO_TCHAR(TrafficKindName(Kind)), int32(V.Snapshot().Id), V.Snapshot().X, V.Snapshot().Y);
	}
	// Where the exhaust leaves her and what it looks like, by kind (stack positions read off the Blender vessels).
	const double L = V.Power.Type.Length;
	FVector StackM(0.0);
	float Shade = 0.08f, Alpha = 0.5f, Rate = 4.f, Size0 = 2.f, Size1 = 12.f, Life = 10.f, Rise = 2.f;
	switch (Kind)
	{
	case ETrafficKind::Ship:      StackM = FVector(-0.38 * L, 0.0, FMath::Max(0.12 * L, 8.0)); Shade = 0.05f; Alpha = 0.55f; Rate = 5.f; Size0 = 3.f; Size1 = 22.f; Life = 16.f; Rise = 3.f; break;
	case ETrafficKind::TugAndTow: StackM = FVector(-0.15 * L, 0.0, 7.0); Shade = 0.06f; Alpha = 0.5f; Rate = 5.f; Size0 = 1.5f; Size1 = 12.f; Life = 12.f; Rise = 2.5f; break;
	case ETrafficKind::Trawler:   StackM = FVector(0.05 * L, 0.0, 5.5); Shade = 0.08f; Alpha = 0.45f; Rate = 4.f; Size0 = 1.f; Size1 = 9.f; Life = 10.f; Rise = 2.f; break;
	default:                      StackM = FVector(-0.5 * L, 0.0, 0.4); Shade = 0.6f; Alpha = 0.12f; Rate = 6.f; Size0 = 0.4f; Size1 = 3.f; Life = 3.f; Rise = 0.3f; break; // a runabout's blue-grey haze
	}
	const FVesselSnapshot S = V.Snapshot();
	const FVector Vel(S.VX, S.VY, 0.0);
	const float Throttle = FMath::Clamp(float(Vel.Size() / FMath::Max(V.Power.Type.CruiseKnots * 0.514444, 1.0)), 0.f, 1.f);
	const FVector Stack = SailingFrame::ToMapCm(GetWorld(), GetActorTransform().TransformPosition(StackM * 100.0)) / 100.0;   // the puffs fly in the map frame
	const Vec3 W = GM->GetWind().VelocityAt(Vec3(Stack.X, Stack.Y, FMath::Max(Stack.Z, 2.0)), GM->GetSimTime());
	const FVector Wind(W.X, W.Y, 0.0);
	if (DistM <= 3000.f)
	{
		EmitDebt += Rate * (0.3f + 0.7f * Throttle) * Dt;
		while (EmitDebt >= 1.f && Puffs.Num() < kMaxPuffs)
		{
			EmitDebt -= 1.f;
			FPuff P;
			P.P = Stack + FVector(ExhaustRng.FRandRange(-0.3f, 0.3f), ExhaustRng.FRandRange(-0.3f, 0.3f), 0.f) * Size0;
			P.V = Vel + FVector(0, 0, Rise * ExhaustRng.FRandRange(0.7f, 1.3f));
			P.Life = Life * ExhaustRng.FRandRange(0.8f, 1.2f);
			P.Size0 = Size0; P.Size1 = Size1 * ExhaustRng.FRandRange(0.8f, 1.2f); P.Shade = Shade; P.Alpha = Alpha;
			Puffs.Add(P);
		}
		EmitDebt = FMath::Min(EmitDebt, 1.f);
	}
	// Each puff leaves the stack at her speed and settles to the wind's within a couple of seconds; its rise decays.
	for (int32 I = Puffs.Num() - 1; I >= 0; --I)
	{
		FPuff& P = Puffs[I];
		P.V.X += (Wind.X - P.V.X) * 0.6f * Dt;
		P.V.Y += (Wind.Y - P.V.Y) * 0.6f * Dt;
		P.V.Z *= FMath::Max(0.f, 1.f - 0.25f * Dt);
		P.P += P.V * Dt;
		P.Age += Dt;
		if (P.Age >= P.Life) Puffs.RemoveAtSwap(I);
	}
	TArray<FTransform> Xf;
	Xf.SetNumUninitialized(kMaxPuffs);
	for (int32 I = 0; I < kMaxPuffs; ++I)
	{
		if (I < Puffs.Num())
		{
			const FPuff& P = Puffs[I];
			const float A = P.Age / P.Life;
			const float Size = FMath::Lerp(P.Size0, P.Size1, FMath::Sqrt(A)); // spreads fast, then slowly
			Xf[I] = FTransform(FQuat::Identity, SailingFrame::FromMapCm(GetWorld(), P.P * 100.0), FVector(Size));
			Exhaust->SetCustomDataValue(I, 0, P.Shade, false);
			Exhaust->SetCustomDataValue(I, 1, P.Alpha * FMath::SmoothStep(0.f, 0.08f, A) * FMath::Square(1.f - A), false);
		}
		else
		{
			Xf[I] = FTransform(FQuat::Identity, GetActorLocation(), FVector::ZeroVector);
		}
	}
	Exhaust->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}
