#include "WorldKit.h"
#include "SailingSim.h"
#include "LakeData.h"
#include "Marina.h"
#include "MarinaActor.h"
#include "DockMotion.h"
#include "FarRing.h"
#include "LakeTerrainActor.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "AssetCompilingManager.h"
#include "DistanceFieldAtlas.h"
#include "MeshCardBuild.h"
#include "Misc/SecureHash.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#endif

namespace
{
	uint32 WearHash(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return X;
	}
	float WearRand(uint32 Id, uint32 Stream) { return (WearHash(Id ^ WearHash(Stream * 0x9E3779B9u + 0x632BE5ABu)) & 0xFFFFFF) / float(0xFFFFFF); }
}

uint32 FWearSeed::IdOf(const FString& Name)
{
	// FNV-1a over the UTF-16 code units, so the Mac (4-byte TCHAR) and the PC (2-byte) agree.
	uint32 H = 2166136261u;
	for (const TCHAR C : Name) { H ^= uint32(C) & 0xFFFFu; H *= 16777619u; }
	return WearHash(H);
}

uint32 FWearSeed::IdAt(const FVector2D& PlanM)
{
	const int32 QX = FMath::RoundToInt32(PlanM.X * 4.0), QY = FMath::RoundToInt32(PlanM.Y * 4.0);
	return WearHash(uint32(QX) * 0x8DA6B343u ^ WearHash(uint32(QY) + 0x2545F491u));
}

FWearSeed FWearSeed::Make(uint32 Id, EWearSite Site, EWearWater Water, float FacingDeg, int32 InVariant)
{
	FWearSeed W;
	W.Site = Site;
	W.Age = 25.f * WearRand(Id, 1);
	// Older things are on average less kept, but a well-kept old boat is common.
	W.Care = FMath::Clamp(0.25f + 0.75f * WearRand(Id, 2) - 0.3f * W.Age / 25.f, 0.f, 1.f);
	// Texas afternoon sun comes from the south-west: those faces bleach, north faces stay damp and green.
	const float Face = FMath::Cos(FMath::DegreesToRadians(FacingDeg - 225.f));
	W.Sun = FMath::Clamp(0.5f + 0.35f * Face + 0.3f * (WearRand(Id, 3) - 0.5f), 0.f, 1.f);
	// The stain band: a float's rides the water (a few centimetres of scum); a fixed piling's spans the level's range: the
	// lake's drawdown in dry summers (the "bathtub ring", up to a metre at Ray Hubbard), the bay's tide plus splash, the
	// Gulf's surf.
	const float U = WearRand(Id, 4);
	switch (Water)
	{
	case EWearWater::Dry: W.Wet = 0.f; break;
	case EWearWater::Floating: W.Wet = 0.05f + 0.2f * U; break;
	case EWearWater::Fixed: W.Wet = Site == EWearSite::Lake ? 0.3f + 0.6f * U : (Site == EWearSite::Bay ? 0.5f + 0.5f * U : 0.9f + 0.7f * U); break;
	}
	W.Variant = InVariant >= 0 ? InVariant : int32(WearHash(Id ^ 0x5bd1e995u) % uint32(Variants));
	return W;
}

void FWearSeed::Write(float* Dst) const
{
	Dst[0] = Age;
	Dst[1] = Care;
	Dst[2] = Sun;
	Dst[3] = Wet;
	Dst[4] = float(uint8(Site));
	Dst[5] = float(Variant);
}

EWearSite WearSiteFor(const FLakeData& Lake)
{
	if (Lake.FileName.Contains(TEXT("Gulf"))) return EWearSite::Gulf;
	return Lake.IsCoast() ? EWearSite::Bay : EWearSite::Lake;
}

const FKitLookDesc& KitLook(EKitLook Look)
{
	static const FKitLookDesc Looks[int32(EKitLook::Count)] = {
		{ TEXT("Decking"), FLinearColor(0.42f, 0.40f, 0.36f), 0.85f, 1.f, 0.f, 0.f },   // weathered composite decking
		{ TEXT("Floats"), FLinearColor(0.025f, 0.025f, 0.024f), 0.55f, 11.f, 0.f, 0.f }, // black polyethylene floats, rub strips (pattern 11)
		{ TEXT("Pilings"), FLinearColor(0.32f, 0.27f, 0.21f), 0.9f, 9.f, 0.f, 0.f },    // treated pine pilings (G8: wood, pattern 9)
		{ TEXT("Metal"), FLinearColor(0.75f, 0.76f, 0.78f), 0.3f, 0.f, 0.f, 1.f },      // galvanized cleats and caps
		{ TEXT("White"), FLinearColor(0.85f, 0.86f, 0.84f), 0.45f, 10.f, 0.f, 0.f },    // dock boxes, pedestals (G8: weathered, pattern 10)
		{ TEXT("Siding"), FLinearColor(0.78f, 0.74f, 0.64f), 0.75f, 3.f, 1.f, 0.f },    // lap siding with windows
		{ TEXT("Roof"), FLinearColor(0.20f, 0.20f, 0.21f), 0.8f, 2.f, 0.f, 0.f },       // asphalt shingles
		{ TEXT("Concrete"), FLinearColor(0.62f, 0.60f, 0.56f), 0.85f, 4.f, 0.f, 0.f },  // concrete
		{ TEXT("PoolWater"), FLinearColor(0.10f, 0.45f, 0.55f), 0.05f, 0.f, 0.f, 0.f }, // pool
		{ TEXT("Trim"), FLinearColor(0.88f, 0.88f, 0.86f), 0.5f, 0.f, 0.f, 0.f },       // white trim and rails
		{ TEXT("Lamp"), FLinearColor(0.15f, 0.15f, 0.15f), 0.5f, 5.f, 0.f, 0.5f },      // painted steel lamp posts
		{ TEXT("Asphalt"), FLinearColor(0.11f, 0.11f, 0.11f), 0.9f, 6.f, 0.f, 0.f },    // road surface with lane markings
		{ TEXT("Steel"), FLinearColor(0.30f, 0.36f, 0.40f), 0.55f, 5.f, 0.f, 0.6f },    // painted steel girders
		{ TEXT("LampGlow"), FLinearColor(1.0f, 0.78f, 0.50f), 0.4f, 0.f, 0.f, 0.f },    // sodium/LED lamp heads (glow at night)
		{ TEXT("Riprap"), FLinearColor(0.50f, 0.47f, 0.42f), 0.9f, 7.f, 0.f, 0.f },     // granite and limestone riprap
		{ TEXT("HouseWall"), FLinearColor(0.7f, 0.66f, 0.58f), 0.8f, 0.f, 0.f, 0.f },   // M_HouseKitWall: colour and finish per vertex
		{ TEXT("HouseRoof"), FLinearColor(0.2f, 0.2f, 0.2f), 0.85f, 0.f, 0.f, 0.f },    // M_HouseKitRoof: NAIP roof colour per vertex
		{ TEXT("Door"), FLinearColor(0.30f, 0.10f, 0.06f), 0.45f, 0.f, 0.f, 0.f },      // painted door leaves (WORLD_LIBRARY "Door")
		{ TEXT("Glass"), FLinearColor(0.03f, 0.035f, 0.04f), 0.06f, 0.f, 0.f, 0.f },    // door lights (WORLD_LIBRARY "Glass")
	};
	return Looks[int32(Look)];
}

UMaterialInterface* KitMaterial(EKitLook Look)
{
	const TCHAR* Name = KitLook(Look).Name;
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/World/MI_World_%s.MI_World_%s"), Name, Name));
}

void FKitSection::Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2D& UA, const FVector2D& UB, const FVector2D& UC, const FVector2D& UD)
{
	const int32 I = V.Num();
	const FVector Nrm = FVector::CrossProduct(D - A, B - A).GetSafeNormal();
	const FProcMeshTangent Tg((B - A).GetSafeNormal(), false);
	for (const FVector& P : { A, B, C, D }) { V.Add(P * 100.0); N.Add(Nrm); Tan.Add(Tg); Col.Add(Paint); UV1.Add(Tag); }
	UV.Append({ UA, UB, UC, UD });
	T.Append({ I, I + 1, I + 2, I, I + 2, I + 3 });
}

void FKitSection::Tri(const FVector& A, const FVector& B, const FVector& C, const FVector2D& UA, const FVector2D& UB, const FVector2D& UC)
{
	// Front face up (or toward +Z's side): the same convention as Quad (normal = (C - A) x (B - A)).
	FVector P1 = B, P2 = C;
	FVector2D U1 = UB, U2 = UC;
	if (FVector::CrossProduct(C - A, B - A).Z < 0.0) { Swap(P1, P2); Swap(U1, U2); }
	const int32 I = V.Num();
	const FVector Nrm = FVector::CrossProduct(P2 - A, P1 - A).GetSafeNormal();
	const FProcMeshTangent Tg((P1 - A).GetSafeNormal(), false);
	// Stored as a quad with its last corner repeated: FKitGeometry::SplitTiles walks the vertices four at a time.
	for (const FVector& P : { A, P1, P2, P2 }) { V.Add(P * 100.0); N.Add(Nrm); Tan.Add(Tg); Col.Add(Paint); UV1.Add(Tag); }
	UV.Append({ UA, U1, U2, U2 });
	T.Append({ I, I + 1, I + 2, I, I + 2, I + 3 });
}

/** Ear-clipping triangulation of a simple polygon (no holes). Returns triangle indices into Points. */
TArray<int32> KitTriangulate(const TArray<FVector2D>& Points)
{
	TArray<int32> Result;
	TArray<int32> Idx;
	const int32 N = Points.Num();
	if (N < 3) return Result;
	double Area = 0.0;
	for (int32 I = 0; I < N; ++I) Area += FVector2D::CrossProduct(Points[I], Points[(I + 1) % N]);
	for (int32 I = 0; I < N; ++I) Idx.Add(Area > 0.0 ? I : N - 1 - I);
	int32 Guard = 0;
	while (Idx.Num() > 3 && Guard++ < N * N)
	{
		bool bClipped = false;
		for (int32 I = 0; I < Idx.Num(); ++I)
		{
			const int32 A = Idx[(I + Idx.Num() - 1) % Idx.Num()], B = Idx[I], C = Idx[(I + 1) % Idx.Num()];
			const FVector2D PA = Points[A], PB = Points[B], PC = Points[C];
			if (FVector2D::CrossProduct(PB - PA, PC - PB) <= 0.0) continue; // reflex
			bool bInside = false;
			for (int32 K : Idx)
			{
				if (K == A || K == B || K == C) continue;
				const FVector2D P = Points[K];
				if (FVector2D::CrossProduct(PB - PA, P - PA) > 0.0 && FVector2D::CrossProduct(PC - PB, P - PB) > 0.0 && FVector2D::CrossProduct(PA - PC, P - PC) > 0.0)
				{
					bInside = true;
					break;
				}
			}
			if (bInside) continue;
			Result.Append({ A, B, C });
			Idx.RemoveAt(I);
			bClipped = true;
			break;
		}
		if (!bClipped) break;
	}
	if (Idx.Num() == 3) Result.Append({ Idx[0], Idx[1], Idx[2] });
	return Result;
}

void FKitSection::Box(const FVector& C, const FVector& E, float YawDeg, bool bBottom)
{
	const FRotator R(0.f, YawDeg, 0.f);
	auto P = [&](float X, float Y, float Z) { return C + R.RotateVector(FVector(X * E.X, Y * E.Y, Z * E.Z)); };
	const float LX = 2.f * E.X, LY = 2.f * E.Y, LZ = 2.f * E.Z;
	Quad(P(-1, -1, 1), P(-1, 1, 1), P(1, 1, 1), P(1, -1, 1), { 0, 0 }, { LY, 0 }, { LY, LX }, { 0, LX });
	if (bBottom) Quad(P(-1, -1, -1), P(1, -1, -1), P(1, 1, -1), P(-1, 1, -1), { 0, 0 }, { LX, 0 }, { LX, LY }, { 0, LY });
	Quad(P(-1, -1, -1), P(-1, 1, -1), P(-1, 1, 1), P(-1, -1, 1), { 0, 0 }, { LY, 0 }, { LY, LZ }, { 0, LZ });
	Quad(P(1, 1, -1), P(1, -1, -1), P(1, -1, 1), P(1, 1, 1), { 0, 0 }, { LY, 0 }, { LY, LZ }, { 0, LZ });
	Quad(P(1, -1, -1), P(-1, -1, -1), P(-1, -1, 1), P(1, -1, 1), { 0, 0 }, { LX, 0 }, { LX, LZ }, { 0, LZ });
	Quad(P(-1, 1, -1), P(1, 1, -1), P(1, 1, 1), P(-1, 1, 1), { 0, 0 }, { LX, 0 }, { LX, LZ }, { 0, LZ });
}

void FKitSection::Span(const FVector2D& A, const FVector2D& B, float W, float Z0, float Z1, bool bBottom)
{
	const FVector2D M = 0.5 * (A + B);
	const FVector2D D = B - A;
	Box(FVector(M.X, M.Y, 0.5f * (Z0 + Z1)), FVector(0.5f * D.Size(), 0.5f * W, 0.5f * (Z1 - Z0)), float(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))), bBottom);
}

void FKitSection::Cylinder(const FVector& Base, float Radius, float Height, int32 Sides)
{
	for (int32 K = 0; K < Sides; ++K)
	{
		const float A0 = 2.f * UE_PI * K / Sides, A1 = 2.f * UE_PI * (K + 1) / Sides;
		const FVector P0(FMath::Cos(A0) * Radius, FMath::Sin(A0) * Radius, 0.f), P1(FMath::Cos(A1) * Radius, FMath::Sin(A1) * Radius, 0.f);
		const float U0 = Radius * A0, U1 = Radius * A1;
		Quad(Base + P1, Base + P0, Base + P0 + FVector(0, 0, Height), Base + P1 + FVector(0, 0, Height), { U1, 0 }, { U0, 0 }, { U0, Height }, { U1, Height });
		const int32 I = N.Num() - 4;
		N[I] = N[I + 3] = P1.GetSafeNormal();
		N[I + 1] = N[I + 2] = P0.GetSafeNormal();
	}
}

int32 FKitGeometry::NumQuads() const
{
	int32 Q = 0;
	for (const FKitSection& S : Sections) Q += S.V.Num() / 4;
	return Q;
}

void FKitGeometry::SplitTiles(double TileM, TMap<FIntPoint, FKitGeometry>& Out) const
{
	const double TileCm = TileM * 100.0;
	for (int32 K = 0; K < int32(EKitLook::Count); ++K)
	{
		const FKitSection& Src = Sections[K];
		for (int32 Q = 0; Q + 3 < Src.V.Num(); Q += 4)
		{
			const FVector C = 0.25 * (Src.V[Q] + Src.V[Q + 1] + Src.V[Q + 2] + Src.V[Q + 3]);
			FKitSection& D = Out.FindOrAdd(FIntPoint(FMath::FloorToInt32(C.X / TileCm), FMath::FloorToInt32(C.Y / TileCm))).Sections[K];
			const int32 I = D.V.Num();
			for (int32 J = 0; J < 4; ++J)
			{
				D.V.Add(Src.V[Q + J]); D.N.Add(Src.N[Q + J]); D.UV.Add(Src.UV[Q + J]); D.Tan.Add(Src.Tan[Q + J]);
				D.Col.Add(Src.Col[Q + J]); D.UV1.Add(Src.UV1[Q + J]);
			}
			D.T.Append({ I, I + 1, I + 2, I, I + 2, I + 3 });
		}
	}
}

FString FKitGeometry::TileAssetName(const FString& Prefix, const FIntPoint& Tile)
{
	auto Num = [](int32 X) { return X < 0 ? FString::Printf(TEXT("m%d"), -X) : FString::FromInt(X); };
	return FString::Printf(TEXT("SM_%s_%s_%s"), *Prefix, *Num(Tile.X), *Num(Tile.Y));
}

namespace
{
	// Components of a tide follower that would be in the distance fields of their own accord (MarkTideFollower), so a
	// quality change can put them back or take them out again (RefreshTideFollowers).
	const FName TideFollowerDFTag(TEXT("SailingTideFollowerDF"));

	bool IsCrownMesh(const UPrimitiveComponent* Component)
	{
		const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component);
		return Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/World/Trees/"));
	}

	bool IsTidalWorld(const UWorld* World)
	{
		const ASailingGameMode* GM = World ? World->GetAuthGameMode<ASailingGameMode>() : nullptr;
		return GM && GM->GetLake().IsLoaded() && GM->GetLake().Tides.HeightStations.size() > 0;
	}
}

bool TideFollowersSkipDistanceFields(const UWorld* World, bool bCrown)
{
	if (!IsTidalWorld(World)) return false;   // no tide, no steps
	// Only where Lumen traces in hardware (the live console variables: the tier, the RHI's support and -SailingLumenHW all
	// end up there, set by ApplyQualitySettings before any world actor builds). Software Lumen (Medium, or High without
	// hardware ray tracing) reads the mesh distance fields.
	const IConsoleVariable* RT = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable"));
	const IConsoleVariable* HW = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"));
	const bool bHardwareLumen = GRHISupportsRayTracing && RT && RT->GetInt() > 0 && HW && HW->GetInt() > 0;
	// -SailingTideDF=1 keeps every follower in the distance fields (as before); =2 takes out only the crowns, on Ultra, where
	// they are in ray tracing (measuring).
	int32 Keep = 0;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingTideDF="), Keep);
	if (Keep == 2) return bCrown && bHardwareLumen && USailingSettings::Get()->Quality == ESailingQuality::Ultra;
	return Keep == 0 && bHardwareLumen;
}

void MarkTideFollower(UPrimitiveComponent* Component, const UWorld* World)
{
	if (!Component || !IsTidalWorld(World)) return;
	Component->SetCanEverAffectNavigation(false);
	if (UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(Component)) Ism->SetUseConservativeBounds(true);
	if (Component->bAffectDistanceFieldLighting) Component->ComponentTags.AddUnique(TideFollowerDFTag);
	if (Component->ComponentTags.Contains(TideFollowerDFTag)) Component->bAffectDistanceFieldLighting = !TideFollowersSkipDistanceFields(World, IsCrownMesh(Component));
}

int32 RefreshTideFollowers(const UWorld* World)
{
	if (!IsTidalWorld(World)) return 0;
	int32 Changed = 0;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		if (It->GetWorld() != World || !It->ComponentTags.Contains(TideFollowerDFTag)) continue;
		const bool bWant = !TideFollowersSkipDistanceFields(World, IsCrownMesh(*It));
		if (It->bAffectDistanceFieldLighting == bWant) continue;
		It->bAffectDistanceFieldLighting = bWant;
		if (It->IsRegistered()) It->MarkRenderStateDirty();
		++Changed;
	}
	return Changed;
}

int32 SpawnKitTiles(AActor* Owner, const TMap<FIntPoint, FKitGeometry>& Tiles, const FString& Prefix, bool bProcedural,
	TFunctionRef<UMaterialInterface*(EKitLook)> Material, TArray<TObjectPtr<UPrimitiveComponent>>& Out, EComponentMobility::Type Mobility)
{
	int32 Baked = 0;
	// A Static tile can't attach to a movable root (the terrain actor's: it follows the tide): that actor keeps it instead.
	USceneComponent* const Root = Owner->GetRootComponent();
	ALakeTerrainActor* const Keeper = Mobility == EComponentMobility::Static && Root && Root->Mobility != EComponentMobility::Static
		? Cast<ALakeTerrainActor>(Owner) : nullptr;
	auto Place = [Root, Keeper](USceneComponent* C) { if (Keeper) Keeper->KeepWithActor(C); else C->SetupAttachment(Root); };
	for (const auto& KV : Tiles)
	{
		const FString Name = FKitGeometry::TileAssetName(Prefix, KV.Key);
		UStaticMesh* Mesh = bProcedural ? nullptr : LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Baked/%s.%s"), *Name, *Name));
		if (Mesh)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
			C->SetMobility(Mobility);
			if (Mobility != EComponentMobility::Static || Keeper) MarkTideFollower(C, Owner->GetWorld());   // docs/tide-hitch
			Place(C);
			C->SetStaticMesh(Mesh);
			C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->RegisterComponent();
			Out.Add(C);
			++Baked;
			continue;
		}
		// No Nanite: on High a big procedural layout overflows the virtual shadow map's non-Nanite marking (rebake instead).
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Owner);
		M->SetMobility(Mobility);
		Place(M);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		M->RegisterComponent();
		for (int32 K = 0; K < int32(EKitLook::Count); ++K)
		{
			const FKitSection& D = KV.Value.Sections[K];
			if (D.V.Num() == 0) continue;
			M->CreateMeshSection(K, D.V, D.T, D.N, D.UV, D.UV1, {}, {}, D.Col, D.Tan, false);
			M->SetMaterial(K, Material(EKitLook(K)));
		}
		Out.Add(M);
	}
	return Baked;
}

float BridgeWidth(const FLakeBridge& Br)
{
	if (Br.Kind.IsEmpty()) return 10.f; // charted bridges (S-57) carry no road class
	if (Br.Kind == TEXT("motorway") || Br.Kind == TEXT("construction") || Br.Kind == TEXT("trunk")) return 16.f;
	if (Br.Kind == TEXT("primary")) return 12.f;
	if (Br.Kind == TEXT("secondary") || Br.Kind == TEXT("tertiary")) return 10.f;
	if (Br.Kind == TEXT("motorway_link") || Br.Kind == TEXT("trunk_link") || Br.Kind == TEXT("primary_link") || Br.Kind == TEXT("residential")) return 8.f;
	return 0.f;
}

bool KitDrawsPiers(const FLakeData& Lake)
{
	double Length = 0.0;
	for (const FLakeDock& D : Lake.Docks)
	{
		if (D.Kind == TEXT("breakwater")) continue;
		for (int32 I = 1; I < D.Points.Num(); ++I) Length += FVector2D::Distance(D.Points[I - 1], D.Points[I]);
	}
	return Length < 50000.0;
}

void RiprapBands(const FLakeDock& D, TArray<FRiprapBand>& Out)
{
	const bool bDike = D.Kind == TEXT("dike");
	if (D.Kind != TEXT("breakwater") && D.Kind != TEXT("groin") && !bDike) return;
	if (!bDike)
	{
		FRiprapBand B;
		B.Points = D.Points;
		if (D.Width > 0.f) B.HalfWidth = FMath::Clamp(0.5f * D.Width, 2.f, 8.f);
		if (D.Crest > 0.f) B.Crest = FMath::Clamp(D.Crest, 0.5f, 3.f);
		Out.Add(MoveTemp(B));
		return;
	}
	// Graphics G7: a dike (the Texas City Dike, 41 m across with a road on top): a band of rock along each edge, the
	// terrain between them.
	const float Off = FMath::Max(0.5f * D.Width - 3.5f, 3.f);
	for (const float Side : { -1.f, 1.f })
	{
		FRiprapBand B;
		B.Crest = FMath::Clamp(D.Crest > 0.f ? D.Crest - 0.3f : 1.5f, 0.8f, 3.f);
		for (int32 I = 0; I < D.Points.Num(); ++I)
		{
			const FVector2D Prev = D.Points[FMath::Max(I - 1, 0)], Next = D.Points[FMath::Min(I + 1, D.Points.Num() - 1)];
			const FVector2D Dir = (Next - Prev).GetSafeNormal();
			B.Points.Add(D.Points[I] + FVector2D(-Dir.Y, Dir.X) * (Side * Off));
		}
		Out.Add(MoveTemp(B));
	}
}

// Draw only the five island pier traces at their chart positions. The large platform
// has a closed rim. Open walkways keep the 2 m width used by BuildObstacles.
bool IsBiminiPier(const FLakeData& Lake, const FLakeDock& D)
{
	if (Lake.FileName != TEXT("MiamiBimini") || D.Kind != TEXT("pier") || D.Points.Num() < 2) return false;
	if (!D.GuestPort.IsEmpty() || D.bAccess) return true;
	const auto P = Lake.Anchor.ToLatLon({D.Points[0].X, D.Points[0].Y});
	return P.LonDeg > -79.36 && P.LonDeg < -79.18 && P.LatDeg > 25.52 && P.LatDeg < 25.84;
}

// The generated guest faces run north or south, with the fairway to starboard.
// Keep furniture on the platform and the access walk at the midpoint open.
static void BuildIslandCounter(const FString& Port,FVector2D P,FVector2D Along,FKitGeometry& G)
{
	const bool Nassau = Port == TEXT("Nassau");
	const bool Staniel = Port == TEXT("Staniel Cay");
	if (!Nassau && !Staniel && Port != TEXT("George Town")) return;
	auto At = [&](double X,double Y,double Z)
	{
		return FVector(P + Along*X + FVector2D(-Along.Y,Along.X)*Y,Z);
	};
	auto& Paint = G[EKitLook::HouseWall];
	auto& White = G[EKitLook::White];
	auto& Timber = G[EKitLook::Pilings];
	TGuardValue<FColor> Restore(Paint.Paint, Nassau ? FColor(230,119,99,2) :
		Staniel ? FColor(43,172,165,2) : FColor(52,104,164,2)); // stucco finish
	Paint.Box(At(0,.52,1.72),{2.39,.025,.46},0);

	// Cylinder makes only the sides. Close seats and lids in pairs of
	// triangles so the shore tile splitter still receives complete quads.
	auto Lid = [](FKitSection& Section,FVector Centre,double Radius,int Sides)
	{
		auto Rim = [=](int K)
		{
			const double A = 2.*UE_PI*K/Sides;
			return FVector2D(FMath::Cos(A),FMath::Sin(A))*Radius;
		};
		for (int K=0; K<Sides; K+=2)
		{
			const auto A=Rim(K), B=Rim(K+1), C=Rim(K+2);
			Section.Quad(Centre,Centre+FVector(C,0),Centre+FVector(B,0),Centre+FVector(A,0),
				FVector2D::ZeroVector,C,B,A);
		}
	};
	// Insulated water dispenser, tap and stacks of paper cups.
	constexpr double Surface = 2.325;
	Paint.Cylinder(At(-1.89,0,Surface),.23f,.44f,16);
	White.Cylinder(At(-1.89,0,Surface+.44),.245f,.055f,16);
	Lid(White,At(-1.89,0,Surface+.495),.245,16);
	White.Box(At(-1.89,.25,Surface+.12),{.035,.055,.025},0,true);
	White.Box(At(-1.89,.29,Surface+.09),{.024,.016,.03},0,true);
	for (int I=0; I<2; ++I)
	{
		const double X = -1.47+.14*I;
		White.Cylinder(At(X,.12,Surface),.046f,.115f);
		for (int J=0; J<=I+2; ++J)
			White.Cylinder(At(X,.12,Surface+.115+.014*J),.051f,.014f);
	}
	// Slatted supply crate with inset handles at the other end.
	Timber.Box(At(1.78,-.12,Surface+.02),{.37,.24,.02},0);
	for (double Side : {-1.,1.})
	{
		for (int I=0; I<3; ++I)
			Timber.Box(At(1.78,-.12+Side*.23,Surface+.08+.095*I),{.37,.014,.04},0,true);
		Timber.Box(At(1.78+Side*.35,-.12,Surface+.13),{.02,.215,.13},0);
		for (double Edge : {-1.,1.})
			Timber.Box(At(1.78+Side*.35,-.12+Edge*.15,Surface+.28),{.02,.065,.055},0);
		Timber.Box(At(1.78+Side*.35,-.12,Surface+.34),{.02,.215,.02},0);
	}
	if (Nassau)
	{
		// Coral valance with white stripes and a louvred roof lantern.
		for (int I=-9; I<=9; ++I)
			(I%2 ? White : Paint).Box(At(.39*I,1.8,3.84),{.195,.045,.19},0,true);
		White.Box(At(0,0,4.65),{.7,.65,.45},0);
		for (int I=0; I<4; ++I)
			Paint.Box(At(0,0,4.36+.17*I),{.74,.69,.045},0,true);
		White.Box(At(0,0,5.12),{.87,.82,.06},0,true);
		Paint.Box(At(0,0,5.26),{.76,.71,.08},0);
	}
	else if (Staniel)
	{
		// Open snack bar with turquoise stools and a timber slat screen.
		for (int I=-2; I<=2; ++I)
		{
			Timber.Cylinder(At(I,1.,1.15),.065f,.69f);
			White.Cylinder(At(I,1.,1.80),.215f,.04f,12);
			Paint.Cylinder(At(I,1.,1.84),.21f,.085f,12);
			Lid(Paint,At(I,1.,1.925),.21,12);
		}
		for (int I=0; I<8; ++I)
			Timber.Box(At(0,-1.2,2.42+.17*I),{3.,.035,.05},0,true);
		Paint.Box(At(0,1.7,3.92),{3.58,.055,.11},0,true);
	}
	else
	{
		// Blue shutters and a striped rooftop post with a white cap.
		for (double Side : {-1.,1.})
			for (int I=0; I<7; ++I)
				Paint.Box(At(3.*Side,0,2.42+.18*I),{.055,1.2,.068},0,true);
		for (int I=0; I<5; ++I)
			(I%2 ? White : Paint).Cylinder(At(2.75,0,4.21+.4*I),.115f,.4f);
		White.Cylinder(At(2.75,0,6.21),.19f,.16f);
		Lid(White,At(2.75,0,6.37),.19,8);
	}
}

void BuildBiminiPier(const FLakeDock& Dock, FKitGeometry& G)
{
	auto& Deck = G[EKitLook::Decking];
	auto& Timber = G[EKitLook::Pilings];
	auto& Steel = G[EKitLook::Metal];
	auto& Trim = G[EKitLook::Trim];
	constexpr float Top = 1.15f;
	if (!Dock.GuestPort.IsEmpty())
	{
		// A covered service counter on the inshore side, clear of the cleats.
		const FVector2D Along = (Dock.Points[1] - Dock.Points[0]).GetSafeNormal();
		const FVector2D P = (Dock.Points[0] + Dock.Points[1]) * .5 + Along*6. + FVector2D(Along.Y, -Along.X) * 2.;
		// Butt the platform against the walkway without overlapping its top faces.
		Deck.Box(FVector(P + FVector2D(Along.Y,-Along.X)*.25, Top-.1), FVector(3.4,1.25,.1), 0);
		for (double X : {-3.,3.}) for (double Y : {-1.2,1.2})
			Timber.Cylinder(FVector(P + FVector2D(X,Y), -5.), .12f, 9.f);
		G[EKitLook::White].Box(FVector(P,3.94), FVector(3.6,1.7,.12), 0);
		G[EKitLook::Roof].Box(FVector(P,4.12), FVector(3.8,1.9,.09), 0);
		G[EKitLook::Siding].Box(FVector(P,1.7), FVector(2.4,.5,.55), 0);
		Trim.Box(FVector(P,2.28), FVector(2.5,.6,.045), 0);
		G[EKitLook::LampGlow].Box(FVector(P,3.78), FVector(1.,.08,.05), 0);
		G.Lights.Add({FVector(P,3.55), 4});
		BuildIslandCounter(Dock.GuestPort,P,Along,G);
	}
	if (Dock.bClosed)
	{
		TArray<FVector2D> Outline = Dock.Points;
		Outline.Pop();
		const TArray<int32> Index = KitTriangulate(Outline);
		for (int I = 0; I + 2 < Index.Num(); I += 3)
		{
			const auto A = Outline[Index[I]], B = Outline[Index[I+1]], C = Outline[Index[I+2]];
			Deck.Tri(FVector(A, Top), FVector(B, Top), FVector(C, Top), A, B, C);
		}
	}
	for (int I = 1; I < Dock.Points.Num(); ++I)
	{
		const FVector2D A = Dock.Points[I-1], B = Dock.Points[I], Delta = B - A;
		const double Length = Delta.Size();
		if (Length < 0.6) continue;
		const FVector2D Along = Delta / Length, Across(-Along.Y, Along.X);
		if (!Dock.bClosed) Deck.Span(A - Along * 0.1, B + Along * 0.1, 2, Top - 0.17f, Top, true);
		const int Bays = FLakeData::PierBays(Length);
		for (double Sign : {-1., 1.})
		{
			if (Dock.bClosed && Sign < 0) continue;
			const FVector2D Offset = Across * (Dock.bClosed ? 0. : Sign * 0.92);
			Timber.Span(A + Offset, B + Offset, 0.16f, Top - 0.48f, Top - 0.02f);
			Trim.Span(A + Offset, B + Offset, 0.19f, Top - 0.10f, Top - 0.03f);
			for (int J = 0; J <= Bays; ++J)
			{
				const FVector2D P = A + Delta * (double(J) / Bays) + Offset;
				// The shore side is a walkway at the T junction and the service
				// platform. Terminate its piles below deck and keep fittings out.
				const bool Inshore = Sign<0 && !Dock.GuestPort.IsEmpty();
				const double Station = (double(J)/Bays-.5)*Length;
				if (Inshore && (FMath::Abs(Station)<1.25 || FMath::Abs(Station-6.)<3.65))
				{
					Timber.Cylinder(FVector(P,-12),.155f,12+Top-.17f);
					continue;
				}
				// Driven piles extend through the dredged basin even if its tile isn't resident yet.
				const float Cap = Top + (J % 3 == 0 ? 0.78f : 0.32f);
				Timber.Cylinder(FVector(P, -12), 0.155f, 12 + Cap);
				Trim.Cylinder(FVector(P, Cap), 0.17f, 0.09f);
				if (!Dock.bClosed && Sign > 0)
					Timber.Span(P - Offset * 2, P, 0.21f, Top - 0.53f, Top - 0.31f);
				// Shielded warm bollards on tall piles. Keep one row
				// on the channel face and leave the end piles clear.
				const bool LitSide = !Dock.GuestPort.IsEmpty() ? Sign > 0 : Dock.bAccess ? Sign < 0 : Dock.bClosed || Offset.Y > 0;
				if (LitSide && J % (Dock.bAccess ? 9 : 3) == 0 && J < Bays && Length > 9.)
				{
					G[EKitLook::LampGlow].Cylinder(FVector(P, Cap + .09), .145f, .17f);
					Trim.Cylinder(FVector(P, Cap + .26), .185f, .055f);
					G.Lights.Add({FVector(P + (Dock.bClosed ? FVector2D::ZeroVector : Offset*.34), Cap + .17), 4});
				}
				if (J == Bays || Dock.bAccess || Inshore) continue;
				const FVector2D Mid = P + Delta * (0.5 / Bays);
				// Mooring cleats between the piles and rubber fenders on the outside edge.
				Steel.Cylinder(FVector(Mid, Top), 0.065f, 0.13f);
				Steel.Span(Mid - Along * 0.22, Mid + Along * 0.22, 0.07f, Top + 0.1f, Top + 0.16f);
				if (!Dock.bClosed && J % 2 == 0)
					G[EKitLook::Floats].Cylinder(FVector(P + Across * (Sign * 0.18), 0.04), 0.14f, Top - 0.05f);
			}
		}
	}
}

void BuildShoreGeometry(const FLakeData& Lake, FKitGeometry& G)
{
	const bool bPiers = KitDrawsPiers(Lake);
	const FBox2D MarinaBox = Lake.Marina.Bounds();
	auto Jitter = [](const FVector2D& P, uint32 Salt)
	{
		uint32 X = uint32(int32(FMath::FloorToInt32(P.X * 0.5)) * 73856093) ^ uint32(int32(FMath::FloorToInt32(P.Y * 0.5)) * 19349663) ^ (Salt * 83492791u);
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return (X & 0xFFFF) / 65535.f - 0.5f;
	};
	TArray<FRiprapBand> Bands;
	for (const FLakeDock& D : Lake.Docks)
	{
		if (MarinaBox.bIsValid && MarinaBox.IsInside(D.Points[0])) continue;
		Bands.Reset();
		RiprapBands(D, Bands);
		for (const FRiprapBand& Band : Bands)
		{
			// Riprap: a rubble mound (6.4 m across and 0.8 m above the water by default; Graphics G7: a jetty's measured
			// width and crest) as the core: ABridgesActor piles boulders over it on Medium and up. Its cross-sections are
			// jittered every 3 m; it runs 1.5 m below the water.
			FKitSection& S = G[EKitLook::Riprap];
			const float WScale = Band.HalfWidth / 3.2f, C = Band.Crest;
			for (int32 I = 1; I < Band.Points.Num(); ++I)
			{
				const FVector2D A = Band.Points[I - 1], B = Band.Points[I];
				const double Len = FVector2D::Distance(A, B);
				if (Len < 0.5) continue;
				const FVector2D Dir = (B - A) / Len, Left(-Dir.Y, Dir.X);
				const int32 Steps = FMath::Max(1, int32(Len / 3.0));
				auto Section = [&](int32 K, FVector Out[5])
				{
					const FVector2D Ctr = A + Dir * (Len * K / Steps);
					static const float Across[5] = { -3.2f, -1.6f, 0.f, 1.6f, 3.2f };
					const float Up[5] = { -1.5f, 0.5f * C, C, 0.5f * C, -1.5f };   // Graphics G2: a core under the boulders
					for (int32 J = 0; J < 5; ++J)
					{
						const FVector2D P = Ctr + Left * (Across[J] * WScale + 0.5f * Jitter(Ctr, J * 7 + 1));
						Out[J] = FVector(P.X, P.Y, Up[J] + (J == 0 || J == 4 ? 0.f : 0.7f * Jitter(Ctr, J * 7 + 2)));
					}
				};
				FVector Prev[5], Next[5];
				Section(0, Prev);
				for (int32 K = 1; K <= Steps; ++K)
				{
					Section(K, Next);
					const float U0 = float(Len * (K - 1) / Steps), U1 = float(Len * K / Steps);
					for (int32 J = 0; J < 4; ++J)
					{
						S.Quad(Prev[J], Prev[J + 1], Next[J + 1], Next[J], { U0, float(J) * 1.8f * WScale }, { U0, float(J + 1) * 1.8f * WScale }, { U1, float(J + 1) * 1.8f * WScale }, { U1, float(J) * 1.8f * WScale });
					}
					FMemory::Memcpy(Prev, Next, sizeof(Prev));
				}
			}
		}
		if (Bands.Num()) continue;
		if (D.Kind == TEXT("seawall"))
		{
			// Graphics G7: the Galveston Seawall's end inside the bay grid: a concrete wall from below the beach to its crest.
			for (int32 I = 1; I < D.Points.Num(); ++I) G[EKitLook::Concrete].Span(D.Points[I - 1], D.Points[I], FMath::Max(D.Width, 3.f), -1.f, D.Crest > 0.f ? D.Crest : 4.6f);
			continue;
		}
		if (IsBiminiPier(Lake, D))
		{
			BuildBiminiPier(D, G);
			continue;
		}
		if (D.Kind == TEXT("dike") || D.Kind == TEXT("floating") || !bPiers) continue;
		// A private pier: 1.8 m of decking 0.6 m above the pool on pilings every 3 m, both sides.
		for (int32 I = 1; I < D.Points.Num(); ++I)
		{
			const FVector2D A = D.Points[I - 1], B = D.Points[I];
			const double Len = FVector2D::Distance(A, B);
			if (Len < 0.3) continue;
			const FVector2D Dir = (B - A) / Len, Left(-Dir.Y, Dir.X);
			const float W = D.bClosed ? 0.6f : 1.8f;  // closed outlines (platforms): a 0.6 m rim board round the edge
			G[EKitLook::Decking].Span(A - Dir * 0.3, B + Dir * 0.3, W, 0.45f, 0.6f, true);
			for (double X = 0.0; X <= Len; X += 3.0)
			{
				for (const double Side : { -1.0, 1.0 })
				{
					const FVector2D P = A + Dir * X + Left * (Side * (0.5 * W - 0.1));
					G[EKitLook::Pilings].Cylinder(FVector(P.X, P.Y, -2.5f), 0.12f, 3.4f, 6);
				}
			}
		}
	}
	// Graphics G7: the G2 lidar's decks on piles (Inputs/g2/piers): the deck at its measured height, a fascia board round
	// the edge and pilings every 3 m along it, down into the bed.
	for (const FLakeDeck& Deck : Lake.Decks)
	{
		TArray<FVector2D> Pts = Deck.Outline;
		if (Pts.Num() > 3 && FVector2D::Distance(Pts[0], Pts.Last()) < 0.05) Pts.Pop();
		if (Pts.Num() < 3) continue;
		const float Z = Deck.Deck, Under = Z - 0.35f;
		const TArray<int32> Ids = KitTriangulate(Pts);
		FKitSection& Top = G[EKitLook::Decking];
		// Round 10: a deck high over the water (the Pleasure Pier's stands 10 m up) is seen from below from a boat: its underside
		// (at the fascia's foot) and a pile bent every 6 m under it, not only round the edge (from the water it read as a
		// lattice of posts with the sky through it).
		const bool bHigh = Z > 2.5f;
		FKitSection& Bottom = G[EKitLook::Pilings];
		// Round 10: the ear clipping gives up part-way round a ragged lidar outline (the Pleasure Pier's 235 points: most of
		// its deck was missing). Where it covers less than 97 % of the outline, the deck is filled in 2 m cells instead.
		double Covered = 0.0, Outlined = 0.0;
		for (int32 I = 0; I + 2 < Ids.Num(); I += 3) Covered += 0.5 * FMath::Abs(FVector2D::CrossProduct(Pts[Ids[I + 1]] - Pts[Ids[I]], Pts[Ids[I + 2]] - Pts[Ids[I]]));
		for (int32 I = 0; I < Pts.Num(); ++I) Outlined += 0.5 * FVector2D::CrossProduct(Pts[I], Pts[(I + 1) % Pts.Num()]);
		auto Inside = [&Pts](double X, double Y)
		{
			bool bIn = false;
			for (int32 I = 0, J = Pts.Num() - 1; I < Pts.Num(); J = I++)
			{
				if ((Pts[I].Y > Y) != (Pts[J].Y > Y) && X < Pts[J].X + (Pts[I].X - Pts[J].X) * (Y - Pts[J].Y) / (Pts[I].Y - Pts[J].Y)) bIn = !bIn;
			}
			return bIn;
		};
		const bool bFill = Covered < 0.97 * FMath::Abs(Outlined);
		for (int32 I = 0; I + 2 < Ids.Num() && !bFill; I += 3)
		{
			const FVector2D A = Pts[Ids[I]], B = Pts[Ids[I + 1]], C = Pts[Ids[I + 2]];
			Top.Tri(FVector(A.X, A.Y, Z), FVector(B.X, B.Y, Z), FVector(C.X, C.Y, Z), FVector2D(A.Y, A.X), FVector2D(B.Y, B.X), FVector2D(C.Y, C.X));
			if (!bHigh) continue;
			// (Both windings: the triangulation's is not known here.)
			Bottom.Tri(FVector(A.X, A.Y, Under), FVector(C.X, C.Y, Under), FVector(B.X, B.Y, Under), FVector2D(A.Y, A.X), FVector2D(C.Y, C.X), FVector2D(B.Y, B.X));
			Bottom.Tri(FVector(A.X, A.Y, Under), FVector(B.X, B.Y, Under), FVector(C.X, C.Y, Under), FVector2D(A.Y, A.X), FVector2D(B.Y, B.X), FVector2D(C.Y, C.X));
		}
		if (bFill)
		{
			FBox2D Box(ForceInit);
			for (const FVector2D& P : Pts) Box += P;
			constexpr double Cell = 2.0;
			for (double X = FMath::FloorToDouble(Box.Min.X / Cell) * Cell; X < Box.Max.X; X += Cell)
			{
				for (double Y = FMath::FloorToDouble(Box.Min.Y / Cell) * Cell; Y < Box.Max.Y; Y += Cell)
				{
					if (!Inside(X + 0.5 * Cell, Y + 0.5 * Cell)) continue;
					const FVector A(X, Y, Z), B(X + Cell, Y, Z), C(X + Cell, Y + Cell, Z), D(X, Y + Cell, Z);
					for (const bool bUp : { true, false })
					{
						if (!bUp && !bHigh) continue;
						FKitSection& S = bUp ? G[EKitLook::Decking] : Bottom;
						const FVector Dz(0.0, 0.0, bUp ? 0.0 : Under - Z);
						S.Tri(A + Dz, B + Dz, C + Dz, FVector2D(Y, X), FVector2D(Y, X + Cell), FVector2D(Y + Cell, X + Cell));
						S.Tri(A + Dz, C + Dz, B + Dz, FVector2D(Y, X), FVector2D(Y + Cell, X + Cell), FVector2D(Y, X + Cell));
						S.Tri(A + Dz, C + Dz, D + Dz, FVector2D(Y, X), FVector2D(Y + Cell, X + Cell), FVector2D(Y + Cell, X));
						S.Tri(A + Dz, D + Dz, C + Dz, FVector2D(Y, X), FVector2D(Y + Cell, X), FVector2D(Y + Cell, X + Cell));
					}
				}
			}
		}
		if (bHigh)
		{
			FBox2D Box(ForceInit);
			for (const FVector2D& P : Pts) Box += P;
			for (double X = FMath::CeilToDouble(Box.Min.X / 6.0) * 6.0; X < Box.Max.X; X += 6.0)
			{
				for (double Y = FMath::CeilToDouble(Box.Min.Y / 6.0) * 6.0; Y < Box.Max.Y; Y += 6.0)
				{
					if (!Inside(X, Y)) continue;
					const double Bed = FMath::Min(Lake.Terrain.HeightAt(X, Y), 0.0) - 0.5;
					G[EKitLook::Pilings].Cylinder(FVector(X, Y, Bed), 0.25f, float(Under - Bed), 8);
				}
			}
		}
		FKitSection& Rim = G[EKitLook::Decking];
		FKitSection& Piles = G[EKitLook::Pilings];
		double Run = 0.0;
		for (int32 I = 0; I < Pts.Num(); ++I)
		{
			const FVector2D A = Pts[I], B = Pts[(I + 1) % Pts.Num()];
			const double Len = FVector2D::Distance(A, B);
			if (Len < 0.05) continue;
			// The fascia, both faces (the outline's winding is not known here).
			Rim.Quad(FVector(A.X, A.Y, Under), FVector(B.X, B.Y, Under), FVector(B.X, B.Y, Z), FVector(A.X, A.Y, Z), { 0.f, 0.f }, { float(Len), 0.f }, { float(Len), 0.35f }, { 0.f, 0.35f });
			Rim.Quad(FVector(B.X, B.Y, Under), FVector(A.X, A.Y, Under), FVector(A.X, A.Y, Z), FVector(B.X, B.Y, Z), { 0.f, 0.f }, { float(Len), 0.f }, { float(Len), 0.35f }, { 0.f, 0.35f });
			for (double X = FMath::Fmod(3.0 - FMath::Fmod(Run, 3.0), 3.0); X <= Len; X += 3.0)
			{
				const FVector2D P = A + (B - A) * (X / Len);
				const double Bed = FMath::Min(Lake.Terrain.HeightAt(P.X, P.Y), 0.0) - 0.5;
				Piles.Cylinder(FVector(P.X, P.Y, Bed), 0.15f, float(Under - Bed), 6);
			}
			Run += Len;
		}
	}
}

float BridgeRoadZ(const FLakeBridge& Br) { return float(Br.DeckHeight) + 0.33f; }

void BuildBridgeGeometry(const FLakeData& Lake, FKitGeometry& G)
{
	for (const FLakeBridge& Br : Lake.Bridges)
	{
		const bool bRail = Br.Kind == TEXT("rail");
		const float Road = BridgeWidth(Br);
		const bool bFoot = !bRail && Road == 0.f;
		const float W = bRail ? 5.f : (bFoot ? 3.f : Road + 1.2f);
		const float Z0 = float(Br.DeckHeight);               // underside of the slab
		const float GirderDepth = bRail ? 1.5f : (bFoot ? 0.4f : 0.9f);
		const float Bottom = Z0 - GirderDepth;               // where a mast strikes (FLakeData::BuildObstacles: deck - 1 m)
		const float Spacing = bFoot ? 6.f : (bRail ? 20.f : (Road >= 16.f ? 36.f : 30.f));
		double Along = 0.0, NextPier = 0.0, NextLamp = 20.0;
		// Near-shore phase 3 (audit item 6): the concrete's weathering in M_WorldSurface reads UV1. The deck, girders and
		// barriers carry (metres along the bridge / pier spacing, -1001), so the joints over the piers stain the fascia; the
		// columns (their height, -1002), so the streaks run down from the cap; the caps (0, -1003). The house kit's is (0, 0).
		FKitSection& Conc = G[EKitLook::Concrete];
		auto TagAlong = [&](int32 From, const FVector2D& A, const FVector2D& Dir, double At)
		{
			for (int32 V = From; V < Conc.V.Num(); ++V)
			{
				const FVector2D P(Conc.V[V].X / 100.0, Conc.V[V].Y / 100.0);
				Conc.UV1[V] = FVector2D((At + FVector2D::DotProduct(P - A, Dir)) / Spacing, -1001.0);
			}
		};
		auto TagAll = [&](int32 From, const FVector2D& Tag) { for (int32 V = From; V < Conc.V.Num(); ++V) Conc.UV1[V] = Tag; };
		for (int32 I = 1; I < Br.Points.Num(); ++I)
		{
			const FVector2D A = Br.Points[I - 1], B = Br.Points[I];
			const double Len = FVector2D::Distance(A, B);
			if (Len < 0.5) continue;
			const FVector2D Dir = (B - A) / Len, Left(-Dir.Y, Dir.X);
			// Carry the deck a little past each joint so bends close up.
			const FVector2D A1 = A - Dir * 0.4, B1 = B + Dir * 0.4;
			if (bFoot)
			{
				G[EKitLook::Decking].Span(A1, B1, W, Z0, Z0 + 0.15f, true);
				G[EKitLook::Pilings].Span(A1 + Left * (0.5 * W - 0.2), B1 + Left * (0.5 * W - 0.2), 0.25f, Bottom, Z0);
				G[EKitLook::Pilings].Span(A1 - Left * (0.5 * W - 0.2), B1 - Left * (0.5 * W - 0.2), 0.25f, Bottom, Z0);
				for (const double Side : { -1.0, 1.0 })
				{
					G[EKitLook::Trim].Span(A1 + Left * (Side * (0.5 * W - 0.05)), B1 + Left * (Side * (0.5 * W - 0.05)), 0.08f, Z0 + 1.05f, Z0 + 1.15f);
				}
			}
			else
			{
				const int32 DeckFrom = Conc.V.Num();
				G[EKitLook::Concrete].Span(A1, B1, W, Z0, Z0 + 0.3f, true);
				if (bRail)
				{
					G[EKitLook::Concrete].Span(A1, B1, 3.6f, Z0 + 0.3f, Z0 + 0.6f);
					for (const double Side : { -0.72, 0.72 }) G[EKitLook::Metal].Span(A1 + Left * Side, B1 + Left * Side, 0.07f, Z0 + 0.6f, Z0 + 0.76f);
					for (const double Side : { -1.3, 1.3 }) G[EKitLook::Steel].Span(A1 + Left * Side, B1 + Left * Side, 0.5f, Bottom, Z0, true);
				}
				else
				{
					G[EKitLook::Asphalt].Span(A1 + Left * 0.0, B1, Road, Z0 + 0.3f, Z0 + 0.33f);
					const int32 Girders = FMath::Max(2, int32(W / 2.6f));
					for (int32 K = 0; K < Girders; ++K)
					{
						const double Off = (K + 0.5) / Girders * (W - 1.0) - 0.5 * (W - 1.0);
						G[EKitLook::Concrete].Span(A1 + Left * Off, B1 + Left * Off, 0.5f, Bottom, Z0, true);
					}
					// Jersey barriers: a wide foot and a narrower wall.
					for (const double Side : { -1.0, 1.0 })
					{
						const FVector2D O = Left * (Side * (0.5 * W - 0.3));
						G[EKitLook::Concrete].Span(A1 + O, B1 + O, 0.6f, Z0 + 0.3f, Z0 + 0.6f);
						G[EKitLook::Concrete].Span(A1 + O, B1 + O, 0.3f, Z0 + 0.6f, Z0 + 1.15f);
					}
				}
				TagAlong(DeckFrom, A, Dir, Along);
			}
			// Pier bents and lamp posts at their spacing along the whole way.
			while (NextPier <= Along + Len)
			{
				const FVector2D P = A + Dir * (NextPier - Along);
				NextPier += Spacing;
				const float Ground = float(Lake.Terrain.HeightAt(P.X, P.Y));
				if (Ground > Bottom - 0.5f) continue;              // on the embankment: no pier needed
				const float Bed = FMath::Min(Ground, 0.f) - 0.5f;
				const float Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)));
				if (bFoot)
				{
					for (const double Side : { -1.0, 1.0 })
					{
						const FVector2D Q = P + Left * (Side * (0.5 * W - 0.2));
						G[EKitLook::Pilings].Cylinder(FVector(Q.X, Q.Y, Bed), 0.15f, Bottom - Bed);
					}
					continue;
				}
				const int32 Cols = bRail ? 2 : (Road >= 16.f ? 3 : (Road >= 10.f ? 2 : 1));
				const float Radius = Cols == 1 ? 0.75f : (bRail ? 0.45f : 0.55f);
				for (int32 K = 0; K < Cols; ++K)
				{
					const double Off = Cols == 1 ? 0.0 : (double(K) / (Cols - 1) - 0.5) * (W - 3.0);
					const FVector2D Q = P + Left * Off;
					const int32 ColumnFrom = Conc.V.Num();
					G[EKitLook::Concrete].Cylinder(FVector(Q.X, Q.Y, Bed), Radius, Bottom - 1.1f - Bed, 12);
					TagAll(ColumnFrom, FVector2D(Bottom - 1.1f - Bed, -1002.0));
				}
				const int32 CapFrom = Conc.V.Num();
				G[EKitLook::Concrete].Box(FVector(P.X, P.Y, Bottom - 0.55f), FVector(1.f, 0.5f * (W - 0.6f), 0.55f), Yaw, true);
				TagAll(CapFrom, FVector2D(0.0, -1003.0));
			}
			while (!bRail && !bFoot && Road >= 10.f && NextLamp <= Along + Len)
			{
				// Lamp posts on the left barrier every 60 m, arms reaching over the lanes.
				const FVector2D P = A + Dir * (NextLamp - Along) + Left * (0.5 * W - 0.3);
				NextLamp += 60.0;
				const float Top = Z0 + 11.f;
				G[EKitLook::Lamp].Cylinder(FVector(P.X, P.Y, Z0 + 1.15f), 0.12f, Top - Z0 - 1.15f, 6);
				const FVector2D Head = P - Left * 2.6;
				G[EKitLook::Lamp].Span(P, Head, 0.1f, Top - 0.1f, Top);
				G[EKitLook::LampGlow].Box(FVector(Head.X, Head.Y, Top - 0.16f), FVector(0.35f, 0.18f, 0.07f), float(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X))), true);
				G.Lights.Add({ FVector(Head.X, Head.Y, Top - 0.4f), 0 });
			}
			Along += Len;
		}
	}
}

#if WITH_EDITOR
// docs/bake-hash-skip: what a baked tile is made of, hashed so a bake can tell an unchanged tile from a changed one. SHA-1
// over each look's name and its vertices (positions to 0.1 mm, normals, tangents and UVs to 1e-4, colours as bytes) and
// triangles, quantised. Bump TileHashVersion when BakeMesh builds a mesh differently from the same geometry (build
// settings, attributes, materials), so every tile is checked against its saved mesh again.
// The hash alone can't decide across machines: MSVC and clang differ in the last bit of a float (#632: the Mac's bake
// of three tiles moved vertices by up to 0.01 mm, X and Y only, same counts), and any rounding grid has edges such noise
// lands on. So a tile whose recorded hash differs is compared with its saved mesh within a tolerance (TileMatchesSaved)
// before it is baked again, and a kept tile keeps the hash the sidecar records. A tile with no recorded hash (a new tile,
// a missing sidecar or line, a TileHashVersion bump) always bakes.
static constexpr int32 TileHashVersion = 2;

static FString TileGeometryHash(const FKitGeometry& G)
{
	FSHA1 Sha;
	auto Int = [&Sha](int64 V) { Sha.Update(reinterpret_cast<const uint8*>(&V), sizeof(V)); };
	auto Q = [&Int](double V, double Step) { Int(FMath::RoundToInt64(V / Step)); };
	Int(TileHashVersion);
	for (int32 K = 0; K < int32(EKitLook::Count); ++K)
	{
		const FKitSection& S = G.Sections[K];
		if (S.V.Num() == 0) continue;
		const FTCHARToUTF8 Name(KitLook(EKitLook(K)).Name);
		Sha.Update(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
		Int(S.V.Num());
		Int(S.T.Num());
		for (int32 I = 0; I < S.V.Num(); ++I)
		{
			for (int32 A = 0; A < 3; ++A) Q(S.V[I][A], 0.01);   // cm: 0.1 mm
			for (int32 A = 0; A < 3; ++A) Q(S.N[I][A], 1e-4);
			for (int32 A = 0; A < 3; ++A) Q(S.Tan[I].TangentX[A], 1e-4);
			Q(S.UV[I].X, 1e-4); Q(S.UV[I].Y, 1e-4);
			Q(S.UV1[I].X, 1e-4); Q(S.UV1[I].Y, 1e-4);
			Int(int64(S.Col[I].DWColor()));
		}
		for (const int32 Ix : S.T) Int(Ix);
	}
	Sha.Final();
	uint8 Digest[FSHA1::DigestSize];
	Sha.GetHash(Digest);
	return BytesToHex(Digest, FSHA1::DigestSize).ToLower();
}

// Whether the saved mesh is the geometry BakeMesh would build from G, within 0.1 mm plus one float step at the
// coordinate's size for positions (#653: the saved positions are floats, the bake's are doubles; past about 1.3 km half a
// float step is more than 0.1 mm, 0.0625 cm at 11 km, so with 0.1 mm alone no far tile matched, even its own machine's)
// and 1e-3 for normals, tangents, UVs and colours: same looks in the same order, same vertex and triangle counts, the same triangles.
// BakeMesh makes one polygon group per non-empty look, then one vertex and one vertex instance per kit vertex and one
// triangle per three indices, in order, so the saved description's compact IDs line up with the kit's arrays (only
// because BakeMesh builds a fresh description and never deletes elements from it).
static bool TileMatchesSaved(const FKitGeometry& G, UStaticMesh* Mesh)
{
	const FMeshDescription* MD = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
	if (!MD) return false;
	// #653: why a tile misses (Log verbosity): the counts, or the look and first vertex or triangle that differs.
	const FString Tile = Mesh->GetName();
	int32 NumV = 0, NumTris = 0, NumGroups = 0;
	for (int32 K = 0; K < int32(EKitLook::Count); ++K)
	{
		const FKitSection& S = G.Sections[K];
		if (S.V.Num() == 0) continue;
		++NumGroups;
		NumV += S.V.Num();
		NumTris += S.T.Num() / 3;
	}
	if (MD->Vertices().Num() != NumV || MD->VertexInstances().Num() != NumV || MD->Triangles().Num() != NumTris || MD->PolygonGroups().Num() != NumGroups)
	{
		SAIL_LOG(Log, TEXT("Tile %s differs in counts: saved %d vertices, %d triangles, %d looks; baked %d, %d, %d"), *Tile,
			MD->Vertices().Num(), MD->Triangles().Num(), MD->PolygonGroups().Num(), NumV, NumTris, NumGroups);
		return false;
	}
	FStaticMeshConstAttributes Attr(*MD);
	const TVertexAttributesConstRef<FVector3f> Positions = Attr.GetVertexPositions();
	const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
	const TVertexInstanceAttributesConstRef<FVector3f> Tangents = Attr.GetVertexInstanceTangents();
	const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
	const TVertexInstanceAttributesConstRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
	const TPolygonGroupAttributesConstRef<FName> Slots = Attr.GetPolygonGroupMaterialSlotNames();
	if (UVs.GetNumChannels() < 2) { SAIL_LOG(Log, TEXT("Tile %s differs: %d UV channels saved"), *Tile, UVs.GetNumChannels()); return false; }
	// in double: one float step past 1.3 km from the origin is 0.016 cm, more than the 0.01 cm tolerance (bridge and shore tiles)
	auto Near3 = [](const FVector3f& A, const FVector& B, double Tol) { return FMath::Abs(double(A.X) - B.X) <= Tol && FMath::Abs(double(A.Y) - B.Y) <= Tol && FMath::Abs(double(A.Z) - B.Z) <= Tol; };
	// #653: a saved position is the bake's double rounded to the nearest float, up to half a step away, and another
	// machine's last-bit difference can round to the neighbouring step: allow one float step at its size on top of 0.01 cm.
	auto NearPos = [](const FVector3f& A, const FVector& B)
	{
		auto Ok = [](float Saved, double Baked) { return FMath::Abs(double(Saved) - Baked) <= 0.01 + FMath::Abs(Baked) * double(FLT_EPSILON); };
		return Ok(A.X, B.X) && Ok(A.Y, B.Y) && Ok(A.Z, B.Z);
	};
	auto Near2 = [](const FVector2f& A, const FVector2D& B) { return FMath::Abs(A.X - float(B.X)) <= 1e-3f && FMath::Abs(A.Y - float(B.Y)) <= 1e-3f; };
	int32 Base = 0, Group = 0, Tri = 0;
	for (int32 K = 0; K < int32(EKitLook::Count); ++K)
	{
		const FKitSection& S = G.Sections[K];
		if (S.V.Num() == 0) continue;
		const TCHAR* Look = KitLook(EKitLook(K)).Name;
		if (Slots[FPolygonGroupID(Group++)] != FName(Look)) { SAIL_LOG(Log, TEXT("Tile %s differs: look %d is %s, saved %s"), *Tile, Group - 1, Look, *Slots[FPolygonGroupID(Group - 1)].ToString()); return false; }
		for (int32 I = 0; I < S.V.Num(); ++I)
		{
			const FVertexInstanceID VI(Base + I);
			const FVector4f C = Colors[VI], Want = FVector4f(FLinearColor::FromSRGBColor(S.Col[I]));
			if (!NearPos(Positions[FVertexID(Base + I)], S.V[I]) || !Near3(Normals[VI], S.N[I], 1e-3) || !Near3(Tangents[VI], S.Tan[I].TangentX, 1e-3)
				|| !Near2(UVs.Get(VI, 0), S.UV[I]) || !Near2(UVs.Get(VI, 1), S.UV1[I])
				|| FMath::Abs(C.X - Want.X) > 1e-3f || FMath::Abs(C.Y - Want.Y) > 1e-3f || FMath::Abs(C.Z - Want.Z) > 1e-3f || FMath::Abs(C.W - Want.W) > 1e-3f)
			{
				const FVector3f Ps = Positions[FVertexID(Base + I)];
				SAIL_LOG(Log, TEXT("Tile %s differs: look %s, vertex %d of %d: position delta (%.4f, %.4f, %.4f) cm, normal delta %.4f, tangent delta %.4f"), *Tile, Look, I, S.V.Num(),
					double(Ps.X) - S.V[I].X, double(Ps.Y) - S.V[I].Y, double(Ps.Z) - S.V[I].Z, (FVector(Normals[VI]) - S.N[I]).Size(), (FVector(Tangents[VI]) - S.Tan[I].TangentX).Size());
				return false;
			}
		}
		for (int32 I = 0; I + 2 < S.T.Num(); I += 3, ++Tri)
		{
			const TArrayView<const FVertexInstanceID> Corners = MD->GetTriangleVertexInstances(FTriangleID(Tri));
			if (Corners[0].GetValue() != Base + S.T[I] || Corners[1].GetValue() != Base + S.T[I + 1] || Corners[2].GetValue() != Base + S.T[I + 2])
			{
				SAIL_LOG(Log, TEXT("Tile %s differs: look %s, triangle %d"), *Tile, Look, Tri);
				return false;
			}
		}
		Base += S.V.Num();
	}
	return true;
}

// The sidecar: "version <n>" then one "<tile> <hash>" line per tile, sorted, LF endings (.gitattributes keeps them).
static TMap<FString, FString> ReadTileHashes(const FString& File)
{
	TMap<FString, FString> Out;
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File) || Lines.Num() == 0 || Lines[0] != FString::Printf(TEXT("version %d"), TileHashVersion)) return Out;
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		FString Name, Hash;
		if (Lines[I].Split(TEXT(" "), &Name, &Hash)) Out.Add(Name, Hash);
	}
	return Out;
}

static void WriteTileHashes(const FString& File, TMap<FString, FString> Hashes)
{
	Hashes.KeySort([](const FString& A, const FString& B) { return A < B; });
	FString Text = FString::Printf(TEXT("version %d\n"), TileHashVersion);
	for (const auto& KV : Hashes) Text += KV.Key + TEXT(" ") + KV.Value + TEXT("\n");
	FString Old;
	if (FFileHelper::LoadFileToString(Old, *File) && Old == Text) return;
	FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

// Bakes each tile, or keeps it as saved when the sidecar Content/World/Baked/<SidecarName>.tilehash records its geometry
// (docs/bake-hash-skip). A kept tile is returned loaded and not dirty, so the callers (which save only dirty packages) leave
// its .uasset alone and import_world.py does not delete it as stale. Prefix names the assets: SM_<Prefix>_<x>_<y>.
static void BakeOrKeepTiles(const TMap<FIntPoint, FKitGeometry>& Tiles, const FString& Prefix, const FString& SidecarName, TArray<UStaticMesh*>& Out, int32& Skipped, int32& Matched)
{
	const FString Sidecar = FPaths::ProjectContentDir() / TEXT("World/Baked") / SidecarName + TEXT(".tilehash");
	const TMap<FString, FString> Before = ReadTileHashes(Sidecar);
	TMap<FString, FString> After;
	Skipped = 0;
	Matched = 0;
	for (const auto& KV : Tiles)
	{
		const FString Name = FKitGeometry::TileAssetName(Prefix, KV.Key);
		const FString Path = TEXT("/Game/World/Baked/") + Name;
		const FString Hash = TileGeometryHash(KV.Value);
		After.Add(Name, Hash);   // replaced below by the recorded hash for a tile kept within tolerance
		const FString* Was = Before.Find(Name);
		UStaticMesh* Saved = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
		// Only a tile the sidecar records can be kept: a TileHashVersion bump, a missing line or a new tile bakes once. Its
		// saved mesh may differ from this machine's geometry only by float noise (TileMatchesSaved).
		const bool bSameHash = Saved && Was && *Was == Hash;
		if (Saved && Was && (bSameHash || TileMatchesSaved(KV.Value, Saved)))
		{
			// kept as saved; a tile matched within tolerance keeps the sidecar's hash (another machine's float noise)
			After.Add(Name, *Was);
			Out.Add(Saved);
			++Skipped;
			if (!bSameHash) ++Matched;
			continue;
		}
		if (UStaticMesh* M = UWorldKitLibrary::BakeMesh(KV.Value, Path)) Out.Add(M);
	}
	WriteTileHashes(Sidecar, After);
}
#endif

TArray<UStaticMesh*> UWorldKitLibrary::BakeBridges(const FString& LakeName)
{
	TArray<UStaticMesh*> Out;
#if WITH_EDITOR
	FLakeData Lake;
	if (!Lake.Load(FLakeData::DefaultDirectory(), LakeName)) return Out;
	FKitGeometry All;
	BuildBridgeGeometry(Lake, All);
	TMap<FIntPoint, FKitGeometry> Tiles;
	All.SplitTiles(BridgeTileM, Tiles);
	int32 Skipped = 0, Matched = 0;
	BakeOrKeepTiles(Tiles, TEXT("Bridges_") + LakeName, TEXT("Bridges_") + LakeName, Out, Skipped, Matched);
	SAIL_LOG(Display, TEXT("Baked the %s bridges: %d quads in %d tiles (%d unchanged, kept as saved; %d of them matched within tolerance)"), *LakeName, All.NumQuads(), Out.Num(), Skipped, Matched);
#endif
	return Out;
}

TArray<UStaticMesh*> UWorldKitLibrary::BakeShore(const FString& LakeName)
{
	TArray<UStaticMesh*> Out;
#if WITH_EDITOR
	FLakeData Lake;
	if (!Lake.Load(FLakeData::DefaultDirectory(), LakeName)) return Out;
	FKitGeometry All;
	BuildShoreGeometry(Lake, All);
	TMap<FIntPoint, FKitGeometry> Tiles;
	All.SplitTiles(ShoreTileM, Tiles);
	int32 Skipped = 0, Matched = 0;
	BakeOrKeepTiles(Tiles, TEXT("Shore_") + LakeName, TEXT("Shore_") + LakeName, Out, Skipped, Matched);
	SAIL_LOG(Display, TEXT("Baked the %s shore: %d quads in %d tiles (%d unchanged, kept as saved; %d of them matched within tolerance)"), *LakeName, All.NumQuads(), Out.Num(), Skipped, Matched);
#endif
	return Out;
}

TArray<UStaticMesh*> UWorldKitLibrary::BakeHouses(const FString& LakeName)
{
	TArray<UStaticMesh*> Out;
#if WITH_EDITOR
	FLakeData Lake;
	if (!Lake.Load(FLakeData::DefaultDirectory(), LakeName) || Lake.Houses.Num() == 0) return Out;
	TMap<FIntPoint, TArray<int32>> Tiles;
	HouseTiles(Lake, Tiles);
	int64 Quads = 0;
	TMap<FIntPoint, FKitGeometry> Geometry;
	for (const auto& KV : Tiles)
	{
		FKitGeometry& G = Geometry.Add(KV.Key);
		BuildHouseGeometry(Lake, KV.Value, G);
		Quads += G.NumQuads();
	}
	int32 Skipped = 0, Matched = 0;
	BakeOrKeepTiles(Geometry, TEXT("Houses_") + LakeName, TEXT("Houses_") + LakeName, Out, Skipped, Matched);
	SAIL_LOG(Display, TEXT("Baked the %s houses: %d houses, %lld quads in %d tiles (%d unchanged, kept as saved; %d of them matched within tolerance)"), *LakeName, Lake.Houses.Num(), Quads, Out.Num(), Skipped, Matched);
#endif
	return Out;
}

TArray<UStaticMesh*> UWorldKitLibrary::BakeMarina(const FString& LakeName)
{
	TArray<UStaticMesh*> Out;
#if WITH_EDITOR
	FLakeData Lake;
	if (!Lake.Load(FLakeData::DefaultDirectory(), LakeName) || !Lake.Marina.IsLoaded()) return Out;
	FKitGeometry All;
	FDockMotion Floating;
	const bool bKit = AMarinaActor::HasDockKit();
	AMarinaActor::BuildGeometry(Lake.Marina, &Lake.Terrain, [](const FString&) { return true; }, All, bKit,
		Lake.Marina.bDockMotion && bKit ? &Floating : nullptr);
	TMap<FIntPoint, FKitGeometry> Tiles;
	All.SplitTiles(TileM, Tiles);
	// docs/bake-hash-skip: a tile whose geometry the sidecar records, and whose asset exists, is returned as loaded (not
	// dirty: the callers save only dirty packages), so an unchanged tile isn't re-saved with a new LFS object.
	int32 Skipped = 0, Matched = 0;
	BakeOrKeepTiles(Tiles, Lake.Marina.TilePrefix, Lake.Marina.TilePrefix, Out, Skipped, Matched);
	if (!Floating.Geometry.IsEmpty())
	{
		const FString Prefix = Lake.Marina.TilePrefix + TEXT("Float");
		int32 Kept, Near;
		BakeOrKeepTiles(Floating.Geometry, Prefix, Prefix, Out, Kept, Near);
		Skipped += Kept;
		Matched += Near;
	}
	SAIL_LOG(Display, TEXT("Baked the %s marina: %d quads in %d tiles (%d unchanged, kept as saved; %d of them matched within tolerance)"), *LakeName, All.NumQuads(), Out.Num(), Skipped, Matched);
#endif
	return Out;
}

TArray<UStaticMesh*> UWorldKitLibrary::BakeFarRing(const FString& WorldName)
{
	TArray<UStaticMesh*> Out;
#if WITH_EDITOR
	FFarRingData Ring;
	if (!Ring.Load(FFarRingData::PathFor(WorldName), true)) return Out;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/M_FarLand.M_FarLand"));
	const FName Slot(TEXT("FarLand"));
	int64 Triangles = 0;
	for (int32 I = 0; I < Ring.Tiles.Num(); ++I)
	{
		const FFarRingTile& T = Ring.Tiles[I];
		const int32 N = T.Cells;
		const double Step = Ring.TileM / N;
		const FVector2D Corner = Ring.TileOrigin(T);
		// A node's height, reaching into the neighbouring tile at the edge (so the normals agree across it).
		auto H = [&](int32 R, int32 C)
		{
			if (R >= 0 && C >= 0 && R <= N && C <= N) return Ring.NodeHeight(I, R, C);
			double Z;
			if (Ring.HeightAt(Corner.X + R * Step, Corner.Y + C * Step, Z)) return Z;
			return Ring.NodeHeight(I, R, C);   // no neighbour: clamped to the edge
		};
		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attr.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attr.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
		Attr.GetPolygonGroupMaterialSlotNames()[MD.CreatePolygonGroup()] = Slot;
		const FPolygonGroupID Group(0);
		TArray<FVertexInstanceID> Inst;
		Inst.Reserve((N + 1) * (N + 1));
		for (int32 R = 0; R <= N; ++R)
		{
			for (int32 C = 0; C <= N; ++C)
			{
				const FVertexID V = MD.CreateVertex();
				// Centimetres from the tile's corner (the component sits there): small numbers, full float precision.
				Positions[V] = FVector3f(float(R * Step * 100.0), float(C * Step * 100.0), float(H(R, C) * 100.0));
				const FVertexInstanceID VI = MD.CreateVertexInstance(V);
				const double DZX = (H(R + 1, C) - H(R - 1, C)) / (2.0 * Step), DZY = (H(R, C + 1) - H(R, C - 1)) / (2.0 * Step);
				const FVector3f Nrm = FVector3f(float(-DZX), float(-DZY), 1.f).GetSafeNormal();
				Normals[VI] = Nrm;
				Tangents[VI] = (FVector3f(1.f, 0.f, 0.f) - Nrm * Nrm.X).GetSafeNormal();
				Signs[VI] = 1.f;
				UVs.Set(VI, 0, FVector2f(float(R * Step / 100.0), float(C * Step / 100.0)));
				// R: the baked sky visibility (M_FarLand's ambient occlusion); G: the land-cover tint's weight (none yet).
				Colors[VI] = FVector4f(FLinearColor::FromSRGBColor(FColor(uint8(FMath::RoundToInt(255.0 * Ring.NodeSky(I, R, C))), 0, 0, 255)));
				Inst.Add(VI);
			}
		}
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				// Cells wholly under a metre of water are left out (the water covers them; GLO-90's sea is flat).
				if (FMath::Max(FMath::Max(H(R, C), H(R, C + 1)), FMath::Max(H(R + 1, C), H(R + 1, C + 1))) < -1.0) continue;
				const int32 V0 = R * (N + 1) + C, V1 = V0 + 1, V2 = V0 + N + 1, V3 = V2 + 1;
				MD.CreatePolygon(Group, { Inst[V0], Inst[V1], Inst[V2] });
				MD.CreatePolygon(Group, { Inst[V1], Inst[V3], Inst[V2] });
				Triangles += 2;
			}
		}
		const FString ObjectPath = FFarRingData::AssetPath(WorldName, T);
		const FString PackagePath = FPackageName::ObjectPathToPackageName(ObjectPath);
		const FString Name = FPackageName::GetLongPackageAssetName(PackagePath);
		UPackage* Package = CreatePackage(*PackagePath);
		Package->FullyLoad();
		UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
		if (!Mesh) Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone);
		Mesh->GetStaticMaterials().Reset();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, Slot, Slot));
		Mesh->SetNumSourceModels(1);
		FStaticMeshSourceModel& Src = Mesh->GetSourceModel(0);
		Src.BuildSettings.bRecomputeNormals = false;
		Src.BuildSettings.bRecomputeTangents = false;
		Src.BuildSettings.bGenerateLightmapUVs = false;
		// Not in the distance fields (nor the Lumen scene: the components opt out too) and no ray-tracing structure.
		Src.BuildSettings.DistanceFieldResolutionScale = 0.f;
		Mesh->bGenerateMeshDistanceField = false;
		Mesh->bSupportRayTracing = false;
		Mesh->CreateMeshDescription(0, MoveTemp(MD));
		Mesh->CommitMeshDescription(0);
		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = true;
		Mesh->SetNaniteSettings(Nanite);
		Mesh->Build(true);
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Mesh);
		Out.Add(Mesh);
	}
	SAIL_LOG(Display, TEXT("Baked the %s far ring: %d tiles, %lld triangles"), *WorldName, Out.Num(), Triangles);
#endif
	return Out;
}

bool UWorldKitLibrary::SetFullPrecisionTexcoords(UStaticMesh* Mesh)
{
#if WITH_EDITOR
	// StaticMeshEditorSubsystem is absent from Python commandlets.
	if (!Mesh || Mesh->GetNumSourceModels() < 1) return false;
	Mesh->GetSourceModel(0).BuildSettings.bUseFullPrecisionUVs = true;
	Mesh->Build(true);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

void UWorldKitLibrary::FinishMeshBuilds()
{
#if WITH_EDITOR
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (GDistanceFieldAsyncQueue) GDistanceFieldAsyncQueue->BlockUntilAllBuildsComplete();
	if (GCardRepresentationAsyncQueue) GCardRepresentationAsyncQueue->BlockUntilAllBuildsComplete();
#endif
}

#if WITH_EDITOR
UStaticMesh* UWorldKitLibrary::BakeMesh(const FKitGeometry& Geometry, const FString& PackagePath)
{
	const FString Name = FPackageName::GetLongPackageAssetName(PackagePath);
	UPackage* Package = CreatePackage(*PackagePath);
	Package->FullyLoad();
	UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
	if (!Mesh) Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone);

	FMeshDescription MD;
	FStaticMeshAttributes Attr(MD);
	Attr.Register();
	TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attr.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> Signs = Attr.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
	TPolygonGroupAttributesRef<FName> Slots = Attr.GetPolygonGroupMaterialSlotNames();
	// Graphics G6: a second UV channel and vertex colours for the looks that carry them (the houses).
	TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
	UVs.SetNumChannels(2);
	Mesh->GetStaticMaterials().Reset();
	for (int32 K = 0; K < int32(EKitLook::Count); ++K)
	{
		const FKitSection& S = Geometry.Sections[K];
		if (S.V.Num() == 0) continue;
		const FKitLookDesc& Look = KitLook(EKitLook(K));
		const FName Slot(Look.Name);
		const FPolygonGroupID Group = MD.CreatePolygonGroup();
		Slots[Group] = Slot;
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/World/MI_World_%s.MI_World_%s"), Look.Name, Look.Name));
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, Slot, Slot));
		TArray<FVertexInstanceID> Inst;
		Inst.Reserve(S.V.Num());
		for (int32 I = 0; I < S.V.Num(); ++I)
		{
			const FVertexID V = MD.CreateVertex();
			Positions[V] = FVector3f(S.V[I]);
			const FVertexInstanceID VI = MD.CreateVertexInstance(V);
			Normals[VI] = FVector3f(S.N[I]);
			Tangents[VI] = FVector3f(S.Tan[I].TangentX);
			Signs[VI] = 1.f;
			UVs.Set(VI, 0, FVector2f(S.UV[I]));
			UVs.Set(VI, 1, FVector2f(S.UV1[I]));
			Colors[VI] = FVector4f(FLinearColor::FromSRGBColor(S.Col[I]));
			Inst.Add(VI);
		}
		for (int32 I = 0; I + 2 < S.T.Num(); I += 3)
		{
			MD.CreatePolygon(Group, { Inst[S.T[I]], Inst[S.T[I + 1]], Inst[S.T[I + 2]] });
		}
	}
	Mesh->SetNumSourceModels(1);
	FStaticMeshSourceModel& Src = Mesh->GetSourceModel(0);
	Src.BuildSettings.bRecomputeNormals = false;
	Src.BuildSettings.bRecomputeTangents = false;
	Src.BuildSettings.bGenerateLightmapUVs = false;
	Src.BuildSettings.bUseFullPrecisionUVs = true;
	Mesh->CreateMeshDescription(0, MoveTemp(MD));
	Mesh->CommitMeshDescription(0);
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = true;
	Mesh->SetNaniteSettings(Nanite);
	Mesh->Build(true);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Mesh);
	return Mesh;
}
#endif
