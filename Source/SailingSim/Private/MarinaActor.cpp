#include "MarinaActor.h"
#include "ShorePlants.h"
#include "SailingFrame.h"
#include "BenchRunner.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "BoatLivery.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "LakeData.h"
#include "Marina.h"
#include "WorldKit.h"
#include "SailingAudio.h"
#include "Components/AudioComponent.h"
#include "BoatModel.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/ConstructorHelpers.h"

using namespace Sailing;

namespace
{
	uint32 MHash(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return X;
	}
	float MRand(uint32 Seed) { return (MHash(Seed) & 0xFFFFFF) / float(0xFFFFFF); }

	TMap<FString, FString> LoadScans()
	{
		TMap<FString, FString> Out;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("World/Scans.json")))) return Out;
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root)
		{
			for (const auto& KV : Root->Values) Out.Add(FString(KV.Key), KV.Value->AsString());
		}
		return Out;
	}
}

FLinearColor FBerthedBoat::PowerHullColour(uint32 Seed)
{
	// Mac polish: a marina's power boats are mostly white; the painted hulls are navy and dark blue, then ivory, greys,
	// black and the odd sea green (shares out of 100).
	struct FPaint { uint32 Share; FLinearColor Colour; };
	static const FPaint Paints[] = { { 66, FLinearColor(0.80f, 0.80f, 0.78f) }, { 8, FLinearColor(0.75f, 0.71f, 0.60f) },
		{ 9, FLinearColor(0.015f, 0.03f, 0.09f) }, { 5, FLinearColor(0.03f, 0.09f, 0.26f) }, { 5, FLinearColor(0.42f, 0.44f, 0.45f) },
		{ 4, FLinearColor(0.02f, 0.02f, 0.022f) }, { 3, FLinearColor(0.30f, 0.50f, 0.45f) } };
	uint32 Pick = MHash(Seed * 2246822519u + 3u) % 100u;
	for (const FPaint& P : Paints)
	{
		if (Pick < P.Share) return P.Colour;
		Pick -= P.Share;
	}
	return Paints[0].Colour;
}

void SpawnBerthedBoats(AActor* Owner, USceneComponent* Root, TConstArrayView<FBerthedBoat> Placed, float CullScale, EComponentMobility::Type Mobility,
	TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Out, EWearSite Site,
	TArray<TArray<int32>>* InstanceOwners)
{
	// Graphics G6: six berthed dresses per class (build_berthed.py variants: cover colours, flaked mains, a tarp, dodgers,
	// fenders, gear), one picked per slip, so no two neighbours in a row look alike. Graphics G7: a boat may be scaled to her
	// measured length (the coast's moored boats), and a power boat (Type 255) is the runabout.
	static const TCHAR* Parts[] = { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder"), TEXT("Berthed"),
		TEXT("Berthed_1"), TEXT("Berthed_2"), TEXT("Berthed_3"), TEXT("Berthed_4"), TEXT("Berthed_5") };
	constexpr int32 NumDress = 6;
	TMap<uint8, TArray<TArray<FTransform>>> PerClass;
	// Optional source indices follow the same class, dress and paint splits.
	TMap<uint8, TArray<TArray<int32>>> Owners;
	TMap<uint8, TArray<uint32>> Seeds; // Graphics G3: each neighbour's livery (hull colour and wear, per instance)
	TMap<uint8, TArray<UStaticMesh*>> MeshesByClass;
	TMap<uint8, TArray<TArray<FWearSeed>>> Wear;  // Environment E1: per part, per instance, beside PerClass
	// pc/j22-detail: painted spars (BoatLivery.h PaintSpars), per part, per instance, beside PerClass; a class's spar parts
	// are drawn by two components, anodised and painted (one finish per component).
	TMap<uint8, TArray<TArray<bool>>> SparPaint;
	TMap<uint8, FBoatLivery> PaintedLook;
	for (const FBerthedBoat& P : Placed)
	{
		if (!MeshesByClass.Contains(P.Type))
		{
			TArray<UStaticMesh*> M;
			if (FBerthedBoat::IsPower(P.Type))
			{
				// The vessel kit's models (build_vessels.py), one per class; Mac polish added the express cruiser, the
				// sportfisherman and the motor yacht.
				const TCHAR* Name = P.Type == FBerthedBoat::PowerBoat ? TEXT("Runabout") : P.Type == FBerthedBoat::PowerYacht ? TEXT("Committee")
					: P.Type == FBerthedBoat::PowerExpress ? TEXT("Express") : P.Type == FBerthedBoat::PowerSport ? TEXT("Sportfish") : TEXT("MotorYacht");
				M.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Vessels/SM_Vessel_%s.SM_Vessel_%s"), Name, Name)));
				M.SetNum(UE_ARRAY_COUNT(Parts));
			}
			else
			{
				const TCHAR* Tag = P.Type == uint8(Sailing::EBoatType::Catalina22) ? TEXT("Catalina22") : (P.Type == uint8(Sailing::EBoatType::Catalina30) ? TEXT("Catalina30") : TEXT("J22"));
				for (const TCHAR* Part : Parts) M.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s.SM_%s_%s"), Tag, Tag, Part, Tag, Part)));
			}
			MeshesByClass.Add(P.Type, M);
			if (InstanceOwners) Owners.Add(P.Type).SetNum(UE_ARRAY_COUNT(Parts));
			PerClass.Add(P.Type).SetNum(UE_ARRAY_COUNT(Parts));
			Wear.Add(P.Type).SetNum(UE_ARRAY_COUNT(Parts));
			SparPaint.Add(P.Type).SetNum(UE_ARRAY_COUNT(Parts));
		}
		const TArray<UStaticMesh*>& M = MeshesByClass[P.Type];
		if (!M[0]) continue;
		// Through int32 (Mac polish): straight to uint32, every neighbour south-west of the origin hashed to 0 on arm64 and
		// they all wore the same dress, livery and paint.
		const uint32 H = uint32(int32(P.Center.X * 13.0 + P.Center.Y * 7.0));
		const FTransform Boat(FRotator(0.f, P.HeadingDeg + (MRand(H) - 0.5f) * 3.f, 0.f), FVector(P.Center.X, P.Center.Y, 0.0) * 100.0, FVector(P.Scale));
		const uint32 WearId = FWearSeed::IdAt(P.Center);
		const FWearSeed W = FWearSeed::Make(WearId, Site, EWearWater::Floating, P.HeadingDeg,
			P.Cover >= 0 ? P.Cover : int32(MHash(WearId) % uint32(FSlipLook::NumCover)));
		if (FBerthedBoat::IsPower(P.Type))
		{
			if (InstanceOwners) Owners[P.Type][0].Add(int32(&P - Placed.GetData()));
			PerClass[P.Type][0].Add(Boat);
			Wear[P.Type][0].Add(W);
			SparPaint[P.Type][0].Add(false);
			if (FBerthedBoat::IsPainted(P.Type)) Seeds.FindOrAdd(P.Type).Add(MHash(H) | 1u);
			continue;
		}
		const Sailing::FBoatConfig C = Sailing::FBoatConfig::Make(Sailing::EBoatType(P.Type));
		const UStaticMeshSocket* Step = M[0]->FindSocket(TEXT("MastStep"));
		const UStaticMeshSocket* Stock = M[0]->FindSocket(TEXT("RudderPivot"));
		const FVector Offsets[] = { FVector::ZeroVector, Step ? Step->RelativeLocation : FVector::ZeroVector,
			FVector(C.MainLuffX, 0.0, C.BoomZ) * 100.0, Stock ? Stock->RelativeLocation : FVector::ZeroVector };
		const FBoatLivery Look = SampleBoatLivery(int32(P.Type), MHash(H) | 1u);
		if (Look.bSparPainted) PaintedLook.Add(P.Type, Look);
		for (int32 K = 0; K < 4; ++K)
		{
			if (InstanceOwners) Owners[P.Type][K].Add(int32(&P - Placed.GetData()));
			PerClass[P.Type][K].Add(FTransform(FRotator::ZeroRotator, Offsets[K]) * Boat);
			Wear[P.Type][K].Add(W);
			SparPaint[P.Type][K].Add((K == 1 || K == 2) && Look.bSparPainted);   // mast and boom (the hull's livery is per instance)
		}
		int32 Dress = 4 + (P.Dress >= 0 ? P.Dress % NumDress : int32(MHash(H * 31u + 7u) % NumDress));
		if (!M[Dress]) Dress = 4;
		if (InstanceOwners) Owners[P.Type][Dress].Add(int32(&P - Placed.GetData()));
		PerClass[P.Type][Dress].Add(Boat);
		Wear[P.Type][Dress].Add(W);
		SparPaint[P.Type][Dress].Add(Look.bSparPainted);
		Seeds.FindOrAdd(P.Type).Add(MHash(H) | 1u);
	}
	for (const auto& KV : PerClass)
	{
		for (int32 K = 0; K < UE_ARRAY_COUNT(Parts); ++K)
		{
			UStaticMesh* Mesh = MeshesByClass[KV.Key][K];
			// The berthed dress carries a straight Nanite mast: the class's bending (non-Nanite) mast is left out.
			if (K == 1 && MeshesByClass[KV.Key][4]) continue;
			if (!Mesh || KV.Value[K].Num() == 0) continue;
			for (int32 Painted = 0; Painted < 2; ++Painted)
			{
				// This finish's instances (pc/j22-detail: anodised, then painted spars).
				const TArray<bool>& Paint = SparPaint[KV.Key][K];
				TArray<FTransform> X;
				TArray<FWearSeed> Ws;
				TArray<int32> Index;   // into the class's boats (Seeds) for the hull, which is never split
				for (int32 I = 0; I < KV.Value[K].Num(); ++I)
				{
					if (Paint[I] != (Painted == 1)) continue;
					X.Add(KV.Value[K][I]);
					Ws.Add(Wear[KV.Key][K][I]);
					Index.Add(I);
				}
				if (X.Num() == 0) continue;
				// Many boats over a bay (Graphics G7: two thousand on the coast) are culled by cluster.
				UInstancedStaticMeshComponent* C = X.Num() > 400 ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner) : NewObject<UInstancedStaticMeshComponent>(Owner);
				C->SetMobility(Mobility);
				C->SetupAttachment(Root);
				C->SetStaticMesh(Mesh);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				// The masts are not Nanite (they bend on a sailing boat): ninety of them overflow the virtual shadow
				// map's non-Nanite marking, and their thin shadows are lost in its resolution anyway.
				C->SetCastShadow(K != 1);
				if (Mobility == EComponentMobility::Static) C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
				C->SetCullDistances(0, int32((K >= 4 ? 900 : 1500) * 100 * CullScale));
				// Booms, rudders and the berthed dress (masts, wires, covers, fenders, lines) cast no shadow: a hundred boats'
				// worth of thin shadows are lost in the shadow map anyway, and they cost the High tier its frame rate.
				if (K >= 2) C->SetCastShadow(false);
				const bool bLivery = K == 0 && !FBerthedBoat::IsPower(KV.Key);
				const bool bPaint = K == 0 && FBerthedBoat::IsPainted(KV.Key);
				// Livery 0-6 on a sailing hull, paint 0-2 on a painted power hull, then (Environment E1) her wear seed from
				// FWearSeed::Slot. A sailing boat's other parts carry it too, with -1 below the slot: M_BoatSurface's "no
				// livery here" (its custom data defaults). The unpainted power classes' materials read their own defaults, so
				// they stay without custom data for now.
				const bool bSail = !FBerthedBoat::IsPower(KV.Key);
				const bool bWear = bSail || bPaint;
				if (bWear) C->NumCustomDataFloats = FWearSeed::TotalFloats;
				C->RegisterComponent();
				C->AddInstances(SailingFrame::ToWorldTransforms(Owner->GetWorld(), X), false, true);
				if (Painted == 1) PaintSpars(C, PaintedLook[KV.Key]);
				for (int32 I = 0; I < Ws.Num() && bWear; ++I)
				{
					float D[FWearSeed::TotalFloats];
					for (int32 J = 0; J < FWearSeed::Slot; ++J) D[J] = bSail ? -1.f : 0.f;
					if (bLivery)
					{
						const FBoatLivery L = SampleBoatLivery(int32(KV.Key), Seeds[KV.Key][Index[I]]);
						const float Liv[7] = { L.Wear.X, L.Wear.Y, L.Wear.Z, L.Wear.W, L.Hull.R, L.Hull.G, L.Hull.B };
						FMemory::Memcpy(D, Liv, sizeof(Liv));
					}
					if (bPaint)
					{
						const FLinearColor Hue = FBerthedBoat::PowerHullColour(Seeds[KV.Key][Index[I]]);
						D[0] = Hue.R; D[1] = Hue.G; D[2] = Hue.B;
					}
					Ws[I].Write(D + FWearSeed::Slot);
					C->SetCustomData(I, TArrayView<const float>(D, FWearSeed::TotalFloats), false);
				}
				if (bWear) C->MarkRenderStateDirty();
				if (InstanceOwners)
				{
					auto& Batch = InstanceOwners->AddDefaulted_GetRef();
					for (int32 I : Index) Batch.Add(Owners[KV.Key][K][I]);
				}
				Out.Add(C);
			}
		}
	}
}

bool AreNeighbourSlips(const FMarinaSlip& A, const FMarinaSlip& B)
{
	if (A.Row != B.Row) return false;
	return A.Side == B.Side ? FMath::Abs(A.Index - B.Index) == 1 : A.Index == B.Index;
}

void AssignSlipLooks(const FMarina& Marina, TArray<FSlipLook>& Out)
{
	// Slips run row by row, one side then the other, so the neighbours a slip can have already been given are its
	// predecessor on its side and the slip across the dock: at most two values to step off, from four or more.
	Out.SetNum(Marina.Slips.Num());
	TMultiMap<int32, int32> ByRow;
	for (int32 I = 0; I < Marina.Slips.Num(); ++I) ByRow.Add(Marina.Slips[I].Row, I);
	for (int32 I = 0; I < Marina.Slips.Num(); ++I)
	{
		const FMarinaSlip& S = Marina.Slips[I];
		const uint32 Id = FWearSeed::IdOf(S.Id);
		TArray<int32> Done;
		ByRow.MultiFind(S.Row, Done);
		auto Pick = [&](int32 N, uint32 Stream, int32 FSlipLook::* Field)
		{
			int32 V = int32(MHash(Id ^ MHash(Stream)) % uint32(N));
			for (int32 Tries = 0; Tries < N; ++Tries)
			{
				const bool bTaken = Done.ContainsByPredicate([&](int32 J) { return J < I && AreNeighbourSlips(S, Marina.Slips[J]) && Out[J].*Field == V; });
				if (!bTaken) break;
				V = (V + 1) % N;
			}
			Out[I].*Field = V;
		};
		Pick(FSlipLook::NumDress, 1u, &FSlipLook::Dress);
		Pick(FSlipLook::NumClutter, 2u, &FSlipLook::Clutter);
		Pick(FSlipLook::NumCover, 3u, &FSlipLook::Cover);
	}
}

AMarinaActor::AMarinaActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	// Nothing here moves: static components keep their cached virtual shadow pages (movable ones re-mark them every frame).
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AMarinaActor::BeginPlay()
{
	Super::BeginPlay();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (GM && GM->GetLake().Marina.IsLoaded()) Build(GM->GetLake().Marina);
}

void AMarinaActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || Voices.Num() == 0) return;
	const double Wind = GM->GetWind().VelocityAt(Sailing::Vec3(-40.0, 160.0, 10.0), GM->GetSimTime()).LengthXY();
	for (USailingWorldSynth* V : Voices)
	{
		if (V->Kind == EWorldSound::MarinaHalyards)
		{
			V->Rate = FMath::Clamp(float(Wind) / 9.f, 0.f, 1.f);
			V->Level = FMath::Clamp(float(Wind - 1.5) / 5.f, 0.f, 1.f) * 0.9f;
		}
		else
		{
			// Gulls fly by day, and call more on a calm morning.
			V->Rate = FMath::Clamp(1.f - float(Wind) / 12.f, 0.2f, 1.f);
		}
	}
	// The gulls wheel in wide circles over the rows, one higher and wider than the other.
	GullClock += DeltaSeconds;
	for (int32 K = 0; K < GullPoints.Num(); ++K)
	{
		const float A = GullClock * (0.05f + 0.02f * K) + K * 2.1f;
		GullPoints[K]->SetRelativeLocation(FVector(-30.0 + (60.0 + 40.0 * K) * FMath::Cos(A), 170.0 + (80.0 + 30.0 * K) * FMath::Sin(A), 15.0 + 10.0 * K) * 100.0);
	}
}

static UStaticMesh* LoadDockKit(AMarinaActor::EDockKit Kit);

void AMarinaActor::Build(const FMarina& Marina)
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FLakeTerrain* Terrain = GM && GM->GetLake().IsLoaded() ? &GM->GetLake().Terrain : nullptr;
	const TMap<FString, FString> ScanMap = LoadScans();
	TArray<FString> Replaced;
	for (const auto& KV : ScanMap)
	{
		// A scan, authored in the map frame (cm, origin at the club's origin), stands in for the generated structure.
		if (UStaticMesh* ScanMesh = LoadObject<UStaticMesh>(nullptr, *KV.Value))
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Static);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(ScanMesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->RegisterComponent();
			Scans.Add(C);
			Replaced.Add(KV.Key);
			SAIL_LOG(Display, TEXT("Marina: %s replaced by the scan %s"), *KV.Key, *KV.Value);
		}
	}
	auto Generated = [&](const FString& Id) { return !Replaced.Contains(Id) && !Replaced.ContainsByPredicate([&](const FString& R) { return Id.StartsWith(R + TEXT(".")); }); };

	FKitGeometry All;
	const bool bKit = HasDockKit();
	BuildGeometry(Marina, Terrain, Generated, All, bKit);
	TMap<FIntPoint, FKitGeometry> Tiles;
	All.SplitTiles(UWorldKitLibrary::TileM, Tiles);
	// Each 40 m tile: the Nanite mesh baked from this same geometry (scripts/make-world-models.sh), or else procedural.
	const int32 Baked = SpawnKitTiles(this, Tiles, TEXT("Marina"), Replaced.Num() > 0 || FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralWorld")),
		KitMaterial, Tiled);

	// The breakwater: limestone riprap piled along its line. Near-shore phase 3 (audit item 5: one rounded shape repeated
	// in a line): twelve shapes (build_props.py: the first six, then slabs, long blocks and angular pieces), sizes spread
	// as quarried armour stone is (many middling, a few big, small chinking in the gaps), each stretched its own way and
	// tipped as it fell, a toe of the biggest at the water on the lake side, and each its own shade of limestone
	// (M_WorldSurface's stone pattern reads custom data 10-15: age, care, sun, its wet line, site, and its shade).
	constexpr int32 NumRocks = 12;
	TArray<FTransform> RockX[NumRocks];
	TArray<float> RockD[NumRocks];
	uint32 Seed = 7;
	auto AddRock = [&](const FVector2D& P, float Z, float Size, float Flat)
	{
		const int32 Kind = int32(MHash(++Seed) % NumRocks);
		const float Pitch = (MRand(++Seed) - 0.5f) * 50.f, Yaw = MRand(++Seed) * 360.f, Roll = (MRand(++Seed) - 0.5f) * 50.f;
		// (Drawn one by one: three draws inside one constructor call are unsequenced, so compilers could order them differently.)
		const float SX = 0.8f + 0.45f * MRand(++Seed);
		const float SY = 0.8f + 0.45f * MRand(++Seed);
		const float SZ = 0.75f + 0.4f * MRand(++Seed);
		const FVector Stretch(Size * SX, Size * SY, Size * Flat * SZ);
		RockX[Kind].Add(FTransform(FRotator(Pitch, Yaw, Roll), FVector(P.X, P.Y, Z) * 100.0, Stretch));
		float D[16] = {};
		D[10] = 15.f + 10.f * MRand(++Seed); D[11] = 0.3f; D[12] = 0.5f; D[13] = 0.5f + 0.4f * MRand(++Seed); D[14] = 0.f; D[15] = MRand(++Seed);
		RockD[Kind].Append(D, 16);
	};
	for (const FMarinaLine& L : Marina.Breakwaters)
	{
		if (!Generated(L.Id)) continue;
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D A = L.Points[I - 1], B = L.Points[I];
			const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
			const float Len = float(FVector2D::Distance(A, B));
			for (float D = 0.f; D < Len; D += 0.8f + 0.7f * MRand(++Seed))
			{
				for (int32 K = -2; K <= 2; ++K)
				{
					const float Across = K * 0.22f * L.Width + (MRand(++Seed) - 0.5f) * 0.8f;
					const float Crest = L.Height * (1.f - FMath::Square(Across / (0.55f * L.Width)));
					const FVector2D P = A + Dir * (D + (MRand(++Seed) - 0.5f)) + Left * Across;
					// Armour stone: mostly 0.8-1.5 m, one in eight up to 2.3 m.
					const float U = MRand(++Seed);
					const float Size = U < 0.875f ? 0.8f + 0.7f * (U / 0.875f) : 1.5f + 0.8f * ((U - 0.875f) / 0.125f);
					AddRock(P, Crest - 0.25f * Size, Size, 1.f);
					// Chinking: a small stone in the gap now and then.
					if (MRand(++Seed) < 0.35f)
					{
						const FVector2D Q = P + Dir * 0.55f + Left * ((MRand(++Seed) - 0.5f) * 0.6f);
						const float S = 0.35f + 0.3f * MRand(++Seed);
						AddRock(Q, Crest - 0.1f, S, 0.8f);
					}
				}
				// The toe: big stones along the waterline on both faces, half drowned.
				if (MRand(++Seed) < 0.5f)
				{
					const float Side = MRand(++Seed) < 0.5f ? -1.f : 1.f;
					const FVector2D P = A + Dir * D + Left * (Side * (0.62f * L.Width + 0.4f * MRand(++Seed)));
					const float Size = 1.4f + 0.8f * MRand(++Seed);
					AddRock(P, -0.35f * Size, Size, 0.9f);
				}
			}
		}
	}
	for (int32 K = 0; K < NumRocks; ++K)
	{
		UStaticMesh* Rock = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Props/SM_Rock_%d.SM_Rock_%d"), K, K));
		if (!Rock || RockX[K].Num() == 0) continue;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Rock);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->NumCustomDataFloats = 16;
		C->RegisterComponent();
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), RockX[K]), false, true);
		C->SetCustomData(0, RockX[K].Num() - 1, TConstArrayView<float>(RockD[K]), true);
		Rocks.Add(C);
	}

	// Club docks pass 2: the docks' hardware as meshes, static instances drawn within 150 m (the floats to 600 m: they
	// shape the docks' waterline from across the harbour).
	if (bKit)
	{
		TArray<FTransform> KitX[int32(EDockKit::Count)];
		DockKitPlacements(Marina, Generated, KitX);
		int32 Instances = 0;
		for (int32 K = 0; K < int32(EDockKit::Count); ++K)
		{
			UStaticMesh* Mesh = LoadDockKit(EDockKit(K));
			if (!Mesh || KitX[K].Num() == 0) continue;
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Static);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			C->SetCullDistances(0, EDockKit(K) == EDockKit::Float ? 60000 : 15000);
			C->RegisterComponent();
			C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), KitX[K]), false, true);
			DockKit.Add(C);
			Instances += KitX[K].Num();
		}
		SAIL_LOG(Display, TEXT("Marina: %d dock kit instances in %d meshes"), Instances, DockKit.Num());
	}

	// Neighbours (Visual V7): J/22s and Catalina 22s bow in in their slips, Catalina 30s alongside the fixed pier, each
	// the class's own model with what a boat in her slip wears (build_berthed.py: standing rigging, furled jib, sail
	// cover, halyards, fenders, dock lines). Low keeps the docks but leaves the slips empty.
	if (USailingSettings::Get()->Quality != ESailingQuality::Low)
	{
		// Environment E1: each slip's dress and cover are stepped off its neighbours' (AssignSlipLooks).
		TArray<FSlipLook> Looks;
		AssignSlipLooks(Marina, Looks);
		TArray<FBerthedBoat> Placed;
		for (int32 I = 0; I < Marina.Slips.Num(); ++I)
		{
			const FMarinaSlip& Slip = Marina.Slips[I];
			if (!Slip.bOccupied) continue;
			FBerthedBoat B{ Slip.Center, Slip.HeadingDeg, Slip.BoatType };
			B.Dress = Looks[I].Dress;
			B.Cover = Looks[I].Cover;
			Placed.Add(B);
		}
		for (const FMarinaAlongside& A : Marina.Alongside) Placed.Add({ A.Center, A.HeadingDeg, A.BoatType });
		SpawnBerthedBoats(this, RootComponent, Placed, 1.f, EComponentMobility::Static, Boats,
			GM && GM->GetLake().IsLoaded() ? WearSiteFor(GM->GetLake()) : EWearSite::Lake);
	}
	// Sound: halyards on every dock row (louder with the wind), and a pair of gulls wheeling over the harbour.
	for (const FMarinaRow& R : Marina.Rows)
	{
		const FVector2D Mid = 0.5 * (R.Points[0] + R.Points.Last());
		USceneComponent* At = NewObject<USceneComponent>(this);
		At->SetupAttachment(RootComponent);
		At->SetRelativeLocation(FVector(Mid.X, Mid.Y, 6.0) * 100.0);
		At->RegisterComponent();
		USailingWorldSynth* Voice = nullptr;
		SailingSound::MakeWorldSound(this, At, EWorldSound::MarinaHalyards, 250.f, Voice);
		Voices.Add(Voice);
	}
	for (int32 K = 0; K < 2; ++K)
	{
		USceneComponent* At = NewObject<USceneComponent>(this);
		At->SetupAttachment(RootComponent);
		At->RegisterComponent();
		USailingWorldSynth* Voice = nullptr;
		SailingSound::MakeWorldSound(this, At, EWorldSound::Gulls, 400.f, Voice);
		Voice->Level = 0.6f;
		Voices.Add(Voice);
		GullPoints.Add(At);
	}

	SAIL_LOG(Display, TEXT("Marina %s: %d rows, %d slips (%d occupied), %d buildings, %d of %d tiles baked, home slip %s"), *Marina.Name, Marina.Rows.Num(), Marina.Slips.Num(),
		Marina.Slips.FilterByPredicate([](const FMarinaSlip& Sl) { return Sl.bOccupied; }).Num(), Marina.Buildings.Num(), Baked, Tiles.Num(),
		Marina.HomeSlip != INDEX_NONE ? *Marina.Slips[Marina.HomeSlip].Id : TEXT("none"));
	BuildShore(Marina, Terrain);
}

void AMarinaActor::BuildShore(const FMarina& Marina, const FLakeTerrain* Terrain)
{
	// Shore dressing (Poly Haven CC0 pieces, Tools/shore, imported to /Game/World/Shore by scripts/import_shore.py): the
	// club's own shore around its walkway, piers and lawn, on High and Ultra. Along a true shoreline, rocks (one in eight
	// cells) and now and then a drift log; on the bank above it, grass clumps and a few ferns; picnic tables and benches on
	// the lawn by the clubhouse; a lifebuoy on the fixed piers' rails. Seeded from each cell, so it never moves.
	const ESailingQuality Q = USailingSettings::Get()->Quality;
	if (!Terrain || (Q != ESailingQuality::High && Q != ESailingQuality::Ultra) || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoShoreDressing"))) return;
	auto Load = [](const TCHAR* Name) { return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		*FString::Printf(TEXT("/Game/World/Shore/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet)); };
	static const TCHAR* const RockNames[] = { TEXT("SM_Shore_Boulder01"), TEXT("SM_Shore_CoastRocks05"), TEXT("SM_Shore_RockMossSet01Rock01"),
		TEXT("SM_Shore_RockMossSet01Rock02"), TEXT("SM_Shore_RockMossSet01Rock03"), TEXT("SM_Shore_RockMossSet01Rock04"),
		TEXT("SM_Shore_RockMossSet01Rock05"), TEXT("SM_Shore_RockMossSet01Rock06") };
	static const TCHAR* const LogNames[] = { TEXT("SM_Shore_DeadTreeTrunk"), TEXT("SM_Shore_DeadTreeTrunk02"), TEXT("SM_Shore_TreeStump01") };
	static const TCHAR* const GrassNames[] = { TEXT("SM_Shore_GrassMedium01LargeA"), TEXT("SM_Shore_GrassMedium01LargeB"), TEXT("SM_Shore_GrassMedium01LargeC"),
		TEXT("SM_Shore_GrassMedium01MidA"), TEXT("SM_Shore_GrassMedium01MidB"), TEXT("SM_Shore_GrassMedium01MidC"),
		TEXT("SM_Shore_GrassMedium01TallA"), TEXT("SM_Shore_GrassMedium01TallB"), TEXT("SM_Shore_GrassMedium01TallC") };
	static const TCHAR* const FernNames[] = { TEXT("SM_Shore_Fern02A"), TEXT("SM_Shore_Fern02B"), TEXT("SM_Shore_Fern02C"), TEXT("SM_Shore_Fern02D") };
	if (!Load(RockNames[0])) return;   // not imported (a checkout without the shore set): nothing to dress

	TMap<FString, TArray<FTransform>> X;
	auto Put = [&](const TCHAR* Name, const FVector2D& P, double Z, float Yaw, float Scale, float Pitch = 0.f)
	{
		X.FindOrAdd(Name).Add(FTransform(FRotator(Pitch, Yaw, 0.f), FVector(P.X, P.Y, Z) * 100.0, FVector(Scale)));
	};
	// The club's ground: everything the marina lays out, 40 m round it. Cells under its structures stay clear.
	FBox2D Area(ForceInit);
	auto Near = [](const FVector2D& P, const FVector2D& A, const FVector2D& B, double R)
	{
		const FVector2D AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1e-6), 0.0, 1.0);
		return FVector2D::Distance(P, A + AB * T) < R;
	};
	TArray<TPair<FMarinaLine, double>> Clear;
	for (const FMarinaLine& L : Marina.Walkways) { for (const FVector2D& P : L.Points) Area += P; Clear.Add({ L, 0.5 * L.Width + 1.0 }); }
	for (const FMarinaLine& L : Marina.Piers) { for (const FVector2D& P : L.Points) Area += P; Clear.Add({ L, 0.5 * L.Width + 1.0 }); }
	for (const FMarinaBuilding& B : Marina.Buildings) Area += B.Center;
	if (!Area.bIsValid) return;
	Area = Area.ExpandBy(40.0);
	auto Blocked = [&](const FVector2D& P)
	{
		for (const TPair<FMarinaLine, double>& C : Clear)
		{
			for (int32 I = 1; I < C.Key.Points.Num(); ++I) if (Near(P, C.Key.Points[I - 1], C.Key.Points[I], C.Value)) return true;
		}
		for (const FMarinaBuilding& B : Marina.Buildings)
		{
			if (FVector2D::Distance(P, B.Center) < 0.5 * B.Size.GetMax() + 3.0) return true;
		}
		return false;
	};
	// Land in the coarse grid too: all four 5 m nodes round the point above the water. The 1 m lidar detail reads
	// structures over the water (boathouses, the piers' decks) as ground; the grid doesn't.
	auto GridLand = [Terrain](const FVector2D& P)
	{
		const double G = Terrain->GetCell();
		const int32 R = FMath::FloorToInt((P.X - Terrain->GetOriginX()) / G), C = FMath::FloorToInt((P.Y - Terrain->GetOriginY()) / G);
		return FMath::Min(FMath::Min(Terrain->NodeHeight(R, C), Terrain->NodeHeight(R + 1, C)),
			FMath::Min(Terrain->NodeHeight(R, C + 1), Terrain->NodeHeight(R + 1, C + 1))) > 0.05;
	};
	// A true shoreline: land (in both data sets) within 3 m. Off the club the bed is a wide shallow flat; rocks and logs
	// strewn over all of it read as debris on open water.
	auto Shoreline = [&](const FVector2D& P)
	{
		for (const FVector2D& D : { FVector2D(3, 0), FVector2D(-3, 0), FVector2D(0, 3), FVector2D(0, -3) })
		{
			if (Terrain->HeightAt(P.X + D.X, P.Y + D.Y) > 0.3 && GridLand(P + D)) return true;
		}
		return false;
	};
	constexpr double Cell = 1.5;
	const bool bDebug = FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugShore"));
	for (double CX = Area.Min.X; CX < Area.Max.X; CX += Cell)
	{
		for (double CY = Area.Min.Y; CY < Area.Max.Y; CY += Cell)
		{
			const uint32 Seed = MHash(uint32(int32(CX * 7.0) * 73856093) ^ uint32(int32(CY * 7.0) * 19349663));
			const float Jx = MRand(Seed + 1);
			const float Jy = MRand(Seed + 2);
			const FVector2D P(CX + Jx * Cell, CY + Jy * Cell);
			const double H = Terrain->HeightAt(P.X, P.Y);
			if (H < -0.35 || H > 2.5 || Blocked(P)) continue;
			const float Pick = MRand(Seed + 3);
			const float Yaw = MRand(Seed + 4) * 360.f;
			const float Size = MRand(Seed + 5);
			if (bDebug && H >= 0.25 && H < 1.2 && Pick < 0.45f && MRand(Seed + 9) < 0.02f)
			{
				SAIL_LOG(Display, TEXT("Shore grass at %.1f, %.1f: height %.2f"), P.X, P.Y, H);
			}
			if (H < 0.25)
			{
				// The waterline: rocks, half sunk; a drift log now and then.
				if (!Shoreline(P)) continue;
				if (Pick < 0.125f) Put(RockNames[int32(Size * 7.99f)], P, H - 0.25, Yaw, 0.35f + 0.5f * MRand(Seed + 6));
				else if (Pick < 0.135f) Put(LogNames[int32(Size * 2.99f)], P, H - 0.05, Yaw, 0.8f + 0.4f * MRand(Seed + 6));
			}
			else if (!GridLand(P))
			{
				continue;
			}
			else if (H < 1.2)
			{
				// The bank: grass clumps thick near the water, a fern here and there, a stone on the low beach.
				if (H < 0.6 && Pick > 0.96f && Shoreline(P)) Put(RockNames[int32(Size * 7.99f)], P, H - 0.2, Yaw, 0.3f + 0.35f * MRand(Seed + 6));
				else if (Pick < 0.45f) Put(GrassNames[int32(Size * 8.99f)], P, H - 0.02, Yaw, 1.0f + 1.2f * MRand(Seed + 6));
				else if (Pick < 0.47f) Put(FernNames[int32(Size * 3.99f)], P, H - 0.02, Yaw, 0.9f + 0.5f * MRand(Seed + 6));
			}
			else if (Pick < 0.12f)
			{
				Put(GrassNames[int32(Size * 8.99f)], P, H - 0.02, Yaw, 0.8f + 0.8f * MRand(Seed + 6));
			}
		}
	}
	// The lawn by the clubhouse: three picnic tables toward the water and benches along the walkway's landward side.
	for (const FMarinaBuilding& B : Marina.Buildings)
	{
		if (B.Kind != TEXT("clubhouse")) continue;
		for (int32 K = 0; K < 3; ++K)
		{
			const FVector2D P = B.Center + FVector2D(0.5 * B.Size.X + 6.0 + 3.5 * K, -4.0 + 4.0 * K).GetRotated(B.HeadingDeg);
			if (!Blocked(P)) Put(TEXT("SM_Shore_WoodenPicnicTable"), P, Terrain->HeightAt(P.X, P.Y), B.HeadingDeg + 10.f * K, 1.f);
		}
	}
	for (const FMarinaLine& L : Marina.Walkways)
	{
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D A = L.Points[I - 1], Bp = L.Points[I];
			const FVector2D Dir = (Bp - A).GetSafeNormal(), Side(-Dir.Y, Dir.X);
			const float Len = float(FVector2D::Distance(A, Bp));
			for (float T = 10.f; T < Len; T += 20.f)
			{
				// whichever side of the walkway is the higher ground
				const FVector2D Land = Terrain->HeightAt((A + Dir * T + Side * 3.0).X, (A + Dir * T + Side * 3.0).Y) >
					Terrain->HeightAt((A + Dir * T - Side * 3.0).X, (A + Dir * T - Side * 3.0).Y) ? Side : -Side;
				const FVector2D P = A + Dir * T + Land * (0.5 * L.Width + 1.2);
				const float Facing = float(FMath::RadiansToDegrees(FMath::Atan2(-Land.Y, -Land.X)));
				Put(TEXT("SM_Shore_PaintedWoodenBench"), P, Terrain->HeightAt(P.X, P.Y), Facing - 90.f, 1.f);
			}
		}
	}
	// Lifebuoys on the fixed piers' rails, every 25 m, facing out.
	for (const FMarinaLine& L : Marina.Piers)
	{
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D A = L.Points[I - 1], Bp = L.Points[I];
			const FVector2D Dir = (Bp - A).GetSafeNormal(), Side(-Dir.Y, Dir.X);
			const float Len = float(FVector2D::Distance(A, Bp));
			for (float T = 6.f; T < Len; T += 25.f)
			{
				const FVector2D P = A + Dir * T + Side * (0.5 * L.Width + 0.02);
				Put(TEXT("SM_Shore_Lifebuoy"), P, L.Height + 0.55, float(FMath::RadiansToDegrees(FMath::Atan2(Side.Y, Side.X))), 1.f);
			}
		}
	}
	int32 Instances = 0;
	for (TPair<FString, TArray<FTransform>>& KV : X)
	{
		UStaticMesh* Mesh = Load(*KV.Key);
		if (!Mesh || KV.Value.Num() == 0) continue;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		// grass and ferns to 150 m, the rest to 600 m
		C->SetCullDistances(0, KV.Key.Contains(TEXT("Grass")) || KV.Key.Contains(TEXT("Fern")) ? 15000 : 60000);
		// Wet world (docs/wet-world/): the grass and ferns bend in the gust waves (their wind twins, when built).
		if (KV.Key.Contains(TEXT("Grass")) || KV.Key.Contains(TEXT("Fern"))) SailingPlants::ApplyWind(C);
		C->RegisterComponent();
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), KV.Value), false, true);
		Shore.Add(C);
		Instances += KV.Value.Num();
	}
	SAIL_LOG(Display, TEXT("Marina shore: %d pieces in %d meshes (lake level offset %.2f m)"), Instances, Shore.Num(), Terrain->GetLevelBelowPool());
}

// Fenders and dock lines pass: where a berth's bow lines are made fast, two cleats on the row's edge ahead of her bow,
// 0.9 m either side of her centreline and 0.15 m in from the edge (FMarina::Load puts her centre 0.5 * finger + 0.4 m out
// from the edge). build_berthed.py's ROW_CLEATS is the same point in the boat's frame: keep the two in step.
static TArray<FVector2D, TInlineAllocator<2>> RowCleatPoints(const FMarinaSlip& Slip, const FMarinaRow& R)
{
	const FVector2D Out = (Slip.FingerB - Slip.FingerA).GetSafeNormal();
	const FVector2D Along(Out.Y, -Out.X);
	const FVector2D Edge = Slip.Center - Out * (0.5 * R.FingerLength + 0.4 + 0.15);
	return { Edge + Along * 0.9, Edge - Along * 0.9 };
}

const TCHAR* AMarinaActor::DockKitName(EDockKit Kit)
{
	static const TCHAR* Names[] = { TEXT("Cleat"), TEXT("Pedestal"), TEXT("Box"), TEXT("PilingCap"), TEXT("Hoop"), TEXT("Ladder"), TEXT("Float"), TEXT("Extinguisher"), TEXT("Bumper") };
	static_assert(UE_ARRAY_COUNT(Names) == int32(EDockKit::Count), "a name per dock kit mesh");
	return Names[int32(Kit)];
}

static UStaticMesh* LoadDockKit(AMarinaActor::EDockKit Kit)
{
	const TCHAR* Name = AMarinaActor::DockKitName(Kit);
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Docks/SM_Dock_%s.SM_Dock_%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool AMarinaActor::HasDockKit()
{
	for (int32 K = 0; K < int32(EDockKit::Count); ++K)
	{
		// The finger-end bumper came later (dock hardware pass): content without it still uses the kit, minus bumpers.
		if (EDockKit(K) != EDockKit::Bumper && !LoadDockKit(EDockKit(K))) return false;
	}
	return true;
}

void AMarinaActor::DockKitPlacements(const FMarina& Marina, TFunctionRef<bool(const FString&)> Generated, TArray<FTransform> (&Out)[int32(EDockKit::Count)])
{
	// The same points BuildGeometry's kit boxes stand on (club docks pass 2: Tools/blender/build_docks.py's meshes stand
	// there instead). Map frame in cm; each mesh's X along its finger, or out from the dock's edge.
	const float Deck = FloatingDeckHeight;
	auto Add = [&](EDockKit Kit, const FVector2D& P, float Z, const FVector2D& Facing, const FVector& Scale = FVector::OneVector)
	{
		const float Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Facing.Y, Facing.X)));
		Out[int32(Kit)].Add(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, Z) * 100.0, Scale));
	};
	for (const FMarinaRow& R : Marina.Rows)
	{
		if (!Generated(R.Id)) continue;
		const FVector2D A = R.Points[0], B = R.Points.Last();
		const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
		const float Length = float(FVector2D::Distance(A, B));
		// Float modules under the deck: 2.4 m with gaps, their tops under the deck's frame.
		for (float F0 = 0.3f; F0 + 0.5f < Length - 0.3f; F0 += 2.65f)
		{
			const float F1 = FMath::Min(F0 + 2.4f, Length - 0.3f);
			Add(EDockKit::Float, A + Dir * (0.5f * (F0 + F1)), Deck - 0.12f, Dir, FVector(F1 - F0, R.Width * 0.85f, Deck - 0.12f + 0.35f));
		}
		// The row pilings' caps and hoops (BuildGeometry: every 9 m, alternating sides, 0.2 m off the deck's edge).
		for (float X = 1.0f; X < Length; X += 9.f)
		{
			const double Side = int32(X / 9.f) % 2 ? 1.0 : -1.0;
			const FVector2D P = A + Dir * X + Left * (Side * (0.5 * R.Width + 0.2));
			Add(EDockKit::PilingCap, P, 1.9f, Dir);
			Add(EDockKit::Hoop, P, Deck - 0.06f, Left * Side);
		}
		// A swim ladder off the row's end.
		Add(EDockKit::Ladder, B, Deck, Dir);
	}
	for (const FMarinaSlip& Slip : Marina.Slips)
	{
		const FMarinaRow& R = Marina.Rows[Slip.Row];
		if (!Generated(R.Id)) continue;
		const FVector2D Out2 = (Slip.FingerB - Slip.FingerA).GetSafeNormal();
		const FVector2D Along(Out2.Y, -Out2.X);
		const float FingerLength = float(FVector2D::Distance(Slip.FingerA, Slip.FingerB));
		Add(EDockKit::Float, FMath::Lerp(Slip.FingerA + Out2 * 0.2, Slip.FingerB, 0.5f), Deck - 0.1f, Out2, FVector(FingerLength - 0.2f, 0.45f, Deck - 0.1f + 0.3f));
		for (const float T : { 0.45f, 0.95f })
		{
			Add(EDockKit::Cleat, FMath::Lerp(Slip.FingerA, Slip.FingerB, T), Deck - 0.02f, Out2);
		}
		// Fenders and dock lines pass: two cleats on the row's edge ahead of each berth for her bow lines, 0.9 m either side
		// of her centreline and 0.15 m in from the edge, along the row (build_berthed.py makes the dress's bow lines fast
		// on them; RowCleatPoints).
		for (const FVector2D& C : RowCleatPoints(Slip, R)) Add(EDockKit::Cleat, C, Deck - 0.02f, Along);
		Add(EDockKit::PilingCap, Slip.FingerB + Along * 0.45, 1.5f, Out2);
		// A rubber bumper round the finger's tip, over the rub strips' ends (dock hardware pass).
		Add(EDockKit::Bumper, Slip.FingerB, Deck - 0.02f, Out2);
		const uint32 Seed = uint32(Slip.Row * 1000 + Slip.Index * 2 + (Slip.Side > 0 ? 0 : 1));
		if (MRand(Seed) < 0.35f) Add(EDockKit::Box, Slip.FingerA + Out2 * 0.6, Deck - 0.02f, Out2);
		if (Slip.Index % 2 == 0)
		{
			Add(EDockKit::Pedestal, Slip.FingerA - Out2 * 0.4, Deck, Out2);
			// A fire extinguisher cabinet by every other pedestal, at the row deck's edge.
			if (Slip.Index % 4 == 0) Add(EDockKit::Extinguisher, Slip.FingerA - Out2 * 0.4 + Along * 0.7, Deck, Out2);
		}
	}
}

// Marina polish: the clubhouse's grounds in its own frame (X along the long side, +Y the side facing the docks), placed
// round the lidar crowns near it (none stands in a lot, walk or the porch): a covered porch with steps at its west end,
// doors, concrete walks from the steps to the shore walkway and the ramp pier and from the back door to the pool, low
// bollard lights along the dock walks, an eight-stall lot past the north-east end, and the club's flagpole with its
// yardarm by the walk. The walks and the lot follow the ground (the lidar shore detail, through HeightAt).
static void BuildClubGrounds(const FMarinaBuilding& B, float Ground, const FLakeTerrain* Terrain, const FMarina& Marina, FKitGeometry& G)
{
	const FRotator Rot(0.f, B.HeadingDeg, 0.f);
	const float HX = 0.5f * B.Size.X, HY = 0.5f * B.Size.Y, Floor = Ground + 0.2f;
	auto L = [&](double X, double Y) { return B.Center + FVector2D(Rot.RotateVector(FVector(X, Y, 0.0))); };
	auto At = [&](const FVector2D& Q, double Z) { return FVector(Q.X, Q.Y, Z); };
	auto GZ = [&](const FVector2D& Q) { return Terrain ? float(FMath::Max(Terrain->HeightAt(Q.X, Q.Y), 0.3)) : Ground; };
	// A walk W wide from A to B, in slabs of up to 2 m that each sit 4 cm over the ground at both ends.
	auto Walk = [&](const FVector2D& A, const FVector2D& Bp, float W)
	{
		const double Len = FVector2D::Distance(A, Bp);
		const FVector2D D = (Bp - A) / FMath::Max(Len, 1e-3), S(-D.Y, D.X);
		const int32 N = FMath::Max(1, FMath::CeilToInt32(Len / 2.0));
		for (int32 I = 0; I < N; ++I)
		{
			const double T0 = Len * I / N, T1 = Len * (I + 1) / N;
			const FVector2D P0 = A + D * T0, P1 = A + D * T1;
			const float Z0 = GZ(P0) + 0.04f, Z1 = GZ(P1) + 0.04f;
			G[EKitLook::Concrete].Quad(At(P0 - S * (0.5 * W), Z0), At(P0 + S * (0.5 * W), Z0), At(P1 + S * (0.5 * W), Z1), At(P1 - S * (0.5 * W), Z1),
				{ float(T0), 0.f }, { float(T0), W }, { float(T1), W }, { float(T1), 0.f });
		}
	};
	auto Bollards = [&](const FVector2D& A, const FVector2D& Bp)
	{
		const double Len = FVector2D::Distance(A, Bp);
		const FVector2D D = (Bp - A) / FMath::Max(Len, 1e-3), S(-D.Y, D.X);
		for (double T = 6.0; T < Len - 3.0; T += 12.0)
		{
			const FVector2D Q = A + D * T + S * 1.25;
			G[EKitLook::White].Cylinder(At(Q, GZ(Q)), 0.09f, 0.85f, 8);
			G.Lights.Add({ At(Q, GZ(Q) + 0.8f), 1 });
		}
	};

	// The porch along the dock side: deck flush with the floor, posts, a rail with a gap at the steps, a shed roof under
	// the eaves with a ceiling below it, and two lights.
	constexpr float PX = 9.f, PD = 4.f, PostH = 2.75f;
	G[EKitLook::Decking].Box(At(L(0.0, HY + 0.5 * PD), Floor - 0.1f), FVector(PX, 0.5f * PD, 0.1f), B.HeadingDeg);
	for (const float X : { -PX + 0.15f, -3.f, 3.f, PX - 0.15f }) G[EKitLook::White].Cylinder(At(L(X, HY + PD - 0.15), Floor), 0.09f, PostH, 8);
	for (const TPair<float, float>& R : { TPair<float, float>(-PX + 0.15f, -8.f), TPair<float, float>(-6.f, PX - 0.15f) })
	{
		G[EKitLook::Trim].Span(L(R.Key, HY + PD - 0.15), L(R.Value, HY + PD - 0.15), 0.06f, Floor + 0.9f, Floor + 0.96f);
		G[EKitLook::Trim].Span(L(R.Key, HY + PD - 0.15), L(R.Value, HY + PD - 0.15), 0.04f, Floor + 0.12f, Floor + 0.16f);
	}
	G[EKitLook::Trim].Span(L(-PX + 0.15f, HY), L(-PX + 0.15f, HY + PD), 0.06f, Floor + 0.9f, Floor + 0.96f);
	G[EKitLook::Trim].Span(L(PX - 0.15f, HY), L(PX - 0.15f, HY + PD), 0.06f, Floor + 0.9f, Floor + 0.96f);
	{
		const float ZIn = Floor + 3.05f, ZOut = Floor + PostH;
		const FVector A = At(L(-PX - 0.3, HY), ZIn), Bq = At(L(-PX - 0.3, HY + PD + 0.4), ZOut), Cq = At(L(PX + 0.3, HY + PD + 0.4), ZOut), D = At(L(PX + 0.3, HY), ZIn);
		const float Run = FMath::Sqrt(FMath::Square(PD + 0.4f) + FMath::Square(ZIn - ZOut)), W = 2.f * PX + 0.6f;
		G[EKitLook::Roof].Quad(A, Bq, Cq, D, { 0.f, 0.f }, { 0.f, Run }, { W, Run }, { W, 0.f });
		G[EKitLook::Trim].Quad(D - FVector(0, 0, 0.12f), Cq - FVector(0, 0, 0.12f), Bq - FVector(0, 0, 0.12f), A - FVector(0, 0, 0.12f), { 0.f, 0.f }, { 0.f, Run }, { W, Run }, { W, 0.f });
		G[EKitLook::Trim].Span(FVector2D(Bq), FVector2D(Cq), 0.05f, ZOut - 0.22f, ZOut);
	}
	for (const float X : { -4.5f, 4.5f }) G.Lights.Add({ At(L(X, HY + 0.5 * PD), Floor + PostH - 0.2f), 1 });
	// Skirting (docs/club-step): white boards (the rail's Trim) 3 cm in from the deck's edge, from its underside down to 10 cm
	// under the lowest ground, in runs of about a metre so they follow the lawn, along the front and both ends; open where
	// the steps come down. The deck stood on nothing where the lawn falls away toward the docks: a dark gap under it.
	{
		const float Under = Floor - 0.2f;
		auto Skirt = [&](double X0, double Y0, double X1, double Y1)
		{
			const double Len = FVector2D::Distance(FVector2D(X0, Y0), FVector2D(X1, Y1));
			const int32 N = FMath::Max(1, FMath::CeilToInt32(Len / 1.0));
			for (int32 I = 0; I < N; ++I)
			{
				const double A = double(I) / N, Bt = double(I + 1) / N;
				const FVector2D P0 = L(X0 + (X1 - X0) * A, Y0 + (Y1 - Y0) * A), P1 = L(X0 + (X1 - X0) * Bt, Y0 + (Y1 - Y0) * Bt);
				const float Low = FMath::Min(GZ(P0), GZ(P1)) - 0.1f;
				if (Low < Under) G[EKitLook::Trim].Span(P0, P1, 0.03f, Low, Under);
			}
		};
		const double SY = HY + PD - 0.03, SX = PX - 0.03;
		Skirt(-SX, SY, -7.0 - 1.1, SY);   // the front, west of the steps
		Skirt(-7.0 + 1.1, SY, SX, SY);    // and east of them
		Skirt(-SX, HY, -SX, SY);          // the west end
		Skirt(SX, HY, SX, SY);            // the east end
	}
	// Steps down from the porch's west end, and the doors: double doors onto the porch by the steps, one in the north-east
	// end wall toward the lot, one at the back toward the pool.
	// A flight from the porch floor down to the landing's top (below): risers of 18 cm or less over the 1.05 m between the
	// porch's edge and the landing, each step reaching 10 cm under the lowest ground below its corners. (docs/club-step: two
	// fixed 14 cm slabs floated where the lawn falls away toward the docks, and a slab seated there became a wall.)
	constexpr float PadHX = 1.3f, PadHY = 1.15f, PadHZ = 0.1f, StepRun = 1.05f;
	const FVector2D PadC = L(-7.0, HY + PD + StepRun + PadHY);
	float PadTop = GZ(PadC), PadLow = PadTop;
	for (const float SX : { -1.f, 1.f }) for (const float SY : { -1.f, 1.f })
	{
		const float Z = GZ(L(-7.0 + SX * PadHX, HY + PD + StepRun + PadHY + SY * PadHY));
		PadTop = FMath::Max(PadTop, Z);
		PadLow = FMath::Min(PadLow, Z);
	}
	PadTop += 0.05f;                                     // 5 cm over its highest corner
	PadLow = FMath::Min(PadTop - 2.f * PadHZ, PadLow - 0.1f);   // and down to 10 cm under its lowest, like the steps
	{
		const float Drop = FMath::Max(Floor - PadTop, 0.f);
		const int32 N = FMath::Max(1, FMath::CeilToInt32(Drop / 0.18f));   // risers; the landing is the last tread
		// N - 1 treads over the run; a flat site (one riser, N = 1) gets one tread at the landing's height across the run.
		const int32 Treads = FMath::Max(N - 1, 1);
		const float Riser = Drop / N, Tread = StepRun / Treads;
		for (int32 I = 1; I <= Treads; ++I)
		{
			const double CY = HY + PD + (I - 0.5) * Tread;
			const float Top = Floor - I * Riser;
			float Low = Top - 0.14f;
			for (const float SX : { -1.f, 1.f }) for (const float SY : { -1.f, 1.f }) Low = FMath::Min(Low, GZ(L(-7.0 + SX * 1.1, CY + SY * 0.5 * Tread)) - 0.1f);
			G[EKitLook::Concrete].Box(At(L(-7.0, CY), 0.5f * (Top + Low)), FVector(1.1f, 0.5f * Tread, 0.5f * (Top - Low)), B.HeadingDeg);
		}
	}
	// A door W wide (one leaf or a pair) in the wall face through local (CX, CY): along X (a long wall) or along Y (an end
	// wall), opening toward OutSign. A trim frame and head, an aluminium threshold; each leaf in the Door look with raised
	// stiles and rails (the lower panel and the glass light in the upper one sit 2.4 cm behind them) and a pull handle on
	// standoffs (docs/club-door: it was a bare Metal slab, a flat grey rectangle from the water).
	auto DoorAt = [&](double CX, double CY, bool bAlongX, double OutSign, int32 Leaves, float W)
	{
		auto P = [&](double A, double O) { return bAlongX ? L(CX + A, CY + OutSign * O) : L(CX + OutSign * O, CY + A); };
		auto E = [&](float A, float O, float Z) { return bAlongX ? FVector(A, O, Z) : FVector(O, A, Z); };
		constexpr float H = 2.18f, SW = 0.075f, Face = 0.062f;
		const float HW = 0.5f * W, LW = W / Leaves;
		for (const float S : { -1.f, 1.f }) G[EKitLook::Trim].Box(At(P(S * (HW + 0.06f), 0.04), Floor + 0.5f * (H + 0.08f)), E(0.06f, 0.05f, 0.5f * (H + 0.08f)), B.HeadingDeg);
		G[EKitLook::Trim].Box(At(P(0.0, 0.05), Floor + H + 0.09f), E(HW + 0.13f, 0.05f, 0.07f), B.HeadingDeg);
		G[EKitLook::Metal].Box(At(P(0.0, 0.05), Floor + 0.01f), E(HW, 0.06f, 0.012f), B.HeadingDeg);
		for (int32 I = 0; I < Leaves; ++I)
		{
			const double LC = -HW + LW * (I + 0.5);
			const float LH = 0.5f * LW - 0.005f;
			G[EKitLook::Door].Box(At(P(LC, 0.025), Floor + 0.01f + 0.5f * H), E(LH, 0.025f, 0.5f * H), B.HeadingDeg);
			for (const float S : { -1.f, 1.f }) G[EKitLook::Door].Box(At(P(LC + S * (LH - SW), Face), Floor + 0.01f + 0.5f * H), E(SW, 0.012f, 0.5f * H), B.HeadingDeg);
			for (const TPair<float, float>& R : { TPair<float, float>(0.13f, 0.12f), TPair<float, float>(1.02f, 0.07f), TPair<float, float>(H - 0.05f, 0.06f) })
				G[EKitLook::Door].Box(At(P(LC, Face), Floor + R.Key), E(LH, 0.012f, R.Value), B.HeadingDeg);
			const float Z0 = Floor + 1.09f, Z1 = Floor + H - 0.11f;
			G[EKitLook::Glass].Box(At(P(LC, 0.053), 0.5f * (Z0 + Z1)), E(LH - 2.f * SW - 0.03f, 0.004f, 0.5f * (Z1 - Z0) - 0.04f), B.HeadingDeg);
			const double HX2 = Leaves == 2 ? (I == 0 ? LC + LH - 0.12 : LC - LH + 0.12) : LC + LH - 0.10;
			G[EKitLook::Metal].Cylinder(At(P(HX2, 0.11), Floor + 0.85f), 0.014f, 0.36f, 8);
			for (const float Z : { 0.9f, 1.16f }) G[EKitLook::Metal].Box(At(P(HX2, 0.085), Floor + Z), E(0.012f, 0.028f, 0.012f), B.HeadingDeg);
		}
	};
	DoorAt(-7.0, HY, true, 1.0, 2, 1.8f);      // the double doors onto the porch
	DoorAt(HX, 0.0, false, 1.0, 1, 1.0f);      // the north-east end, toward the lot
	DoorAt(-11.0, -HY, true, -1.0, 1, 1.0f);   // the back, toward the pool

	// Walks from the steps to the nearest end of the shore walkway and to the ramp pier's landward end, with bollards. A
	// level landing at the foot of the steps (1 cm over the walks, its edge sunk into the ground where it falls away) takes
	// both walks' first slabs under it: they used to start on the same spot at their own slopes and overlap there in
	// visible steps (docs/club-door).
	const FVector2D Steps = L(-7.0, HY + PD + 1.1);
	{
		G[EKitLook::Concrete].Box(At(PadC, 0.5f * (PadTop + PadLow)), FVector(PadHX, PadHY, 0.5f * (PadTop - PadLow)), B.HeadingDeg);   // PadTop, PadLow: above
	}
	auto Nearest = [&](const TArray<FVector2D>& Pts) { FVector2D Best = Pts[0]; for (const FVector2D& Q : Pts) if (FVector2D::Distance(Q, Steps) < FVector2D::Distance(Best, Steps)) Best = Q; return Best; };
	for (const FMarinaLine& W : Marina.Walkways) if (W.Points.Num()) { const FVector2D E = Nearest(W.Points); Walk(Steps, E, 1.8f); Bollards(Steps, E); }
	for (const FMarinaLine& P : Marina.Piers)
	{
		if (!P.Id.EndsWith(TEXT(".ramp")) || P.Points.Num() < 2) continue;
		const FVector2D E = GZ(P.Points[0]) >= GZ(P.Points.Last()) ? P.Points[0] : P.Points.Last();
		Walk(Steps, E, 1.8f);
		Bollards(Steps, E);
	}
	// The back door to the pool's deck.
	Walk(L(-11.0, -HY - 0.4), L(-11.0, -HY - 15.7), 1.5f);

	// The lot past the north-east end: one row of eight 2.7 m stalls on an aisle, kerbed, its lines painted, a walk to the
	// end door. Strips of 2.7 m follow the ground.
	constexpr int32 Stalls = 8;
	constexpr float StallW = 2.7f, StallD = 5.5f, Aisle = 6.f, LotY0 = 4.f;
	const float LotX0 = HX + 9.75f;
	const float LotX1 = LotX0 + Aisle + StallD, LotY1 = LotY0 + Stalls * StallW;
	for (int32 I = 0; I < Stalls; ++I)
	{
		const float Y0 = LotY0 + I * StallW, Y1 = Y0 + StallW;
		for (const TPair<float, float>& Xs : { TPair<float, float>(LotX0, LotX0 + Aisle), TPair<float, float>(LotX0 + Aisle, LotX1) })
		{
			const FVector2D A = L(Xs.Key, Y0), Bq = L(Xs.Key, Y1), Cq = L(Xs.Value, Y1), D = L(Xs.Value, Y0);
			G[EKitLook::Asphalt].Quad(At(A, GZ(A) + 0.03f), At(Bq, GZ(Bq) + 0.03f), At(Cq, GZ(Cq) + 0.03f), At(D, GZ(D) + 0.03f),
				{ Xs.Key, Y0 }, { Xs.Key, Y1 }, { Xs.Value, Y1 }, { Xs.Value, Y0 });
		}
	}
	for (int32 I = 0; I <= Stalls; ++I)
	{
		const float Y = LotY0 + I * StallW;
		const FVector2D A = L(LotX0 + Aisle + 0.3f, Y - 0.05f), Bq = L(LotX0 + Aisle + 0.3f, Y + 0.05f), Cq = L(LotX1 - 0.4f, Y + 0.05f), D = L(LotX1 - 0.4f, Y - 0.05f);
		G[EKitLook::White].Quad(At(A, GZ(A) + 0.045f), At(Bq, GZ(Bq) + 0.045f), At(Cq, GZ(Cq) + 0.045f), At(D, GZ(D) + 0.045f), { 0.f, 0.f }, { 0.f, 0.1f }, { 5.f, 0.1f }, { 5.f, 0.f });
	}
	for (const TPair<FVector2D, FVector2D>& K : { TPair<FVector2D, FVector2D>(L(LotX1, LotY0), L(LotX1, LotY1)), TPair<FVector2D, FVector2D>(L(LotX0, LotY1), L(LotX1, LotY1)),
		TPair<FVector2D, FVector2D>(L(LotX0, LotY0), L(LotX1, LotY0)) })
	{
		const FVector2D Mid = 0.5 * (K.Key + K.Value);
		G[EKitLook::Concrete].Span(K.Key, K.Value, 0.15f, GZ(Mid) - 0.05f, GZ(Mid) + 0.15f);
	}
	Walk(L(HX + 0.4, 0.0), L(LotX0, LotY0 + 2.0), 1.5f);

	// The flagpole by the walk: a white mast with a yardarm, lit from its foot.
	const FVector2D Pole = L(-12.0, HY + 9.0);
	const float PoleZ = GZ(Pole);
	G[EKitLook::Concrete].Box(At(Pole, PoleZ + 0.05f), FVector(0.6f, 0.6f, 0.12f), B.HeadingDeg);
	G[EKitLook::White].Cylinder(At(Pole, PoleZ), 0.08f, 10.f, 10);
	G[EKitLook::White].Span(Pole - FVector2D(Rot.RotateVector(FVector(1.6, 0, 0))), Pole + FVector2D(Rot.RotateVector(FVector(1.6, 0, 0))), 0.06f, PoleZ + 7.f, PoleZ + 7.08f);
	G.Lights.Add({ At(Pole + FVector2D(Rot.RotateVector(FVector(0, 1.2, 0))), PoleZ + 0.3f), 2 });
}

void AMarinaActor::BuildGeometry(const FMarina& Marina, const FLakeTerrain* Terrain, TFunctionRef<bool(const FString&)> Generated, FKitGeometry& G,
	bool bDockKitMeshes)
{
	const float Deck = FloatingDeckHeight;
	// Club docks (#405 part 2): the floating docks' hardware, placed from the same rows and slips (the layout and the
	// physics obstacles are unchanged). A piling's white cap; a steel hoop round it from the dock's edge, on black rollers.
	auto PilingCap = [&](const FVector2D& P, float Radius, float Top)
	{
		G[EKitLook::White].Cylinder(FVector(P.X, P.Y, Top), Radius + 0.02f, 0.05f, 10);
		G[EKitLook::White].Box(FVector(P.X, P.Y, Top + 0.06f), FVector(0.6f * Radius, 0.6f * Radius, 0.02f), 45.f);
	};
	auto PilingHoop = [&](const FVector2D& P, float Radius, const FVector2D& Edge)
	{
		const float Ring = Radius + 0.07f, Z = Deck - 0.06f;
		for (int32 K = 0; K < 8; ++K)
		{
			const float Ang = 2.f * UE_PI * (K + 0.5f) / 8.f;
			const FVector2D Q = P + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Ring;
			G[EKitLook::Metal].Box(FVector(Q.X, Q.Y, Z), FVector(0.025f, Ring * 0.42f, 0.03f), FMath::RadiansToDegrees(Ang));
		}
		const FVector2D Out = (P - Edge).GetSafeNormal(), Side(-Out.Y, Out.X);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector2D E = Edge + Side * (S * 0.7 * Ring);
			G[EKitLook::Metal].Span(E, P + Side * (S * 0.7 * Ring), 0.04f, Z - 0.03f, Z + 0.03f);
			const FVector2D Roller = P - Out * Ring + Side * (S * 0.45 * Ring);
			G[EKitLook::Floats].Cylinder(FVector(Roller.X, Roller.Y, Z - 0.16f), 0.035f, 0.32f, 6);
		}
	};
	// Black rub strip along a floating deck's edge.
	auto RubStrips = [&](const FVector2D& A, const FVector2D& B, float Width, float Top)
	{
		const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector2D O = Left * (S * (0.5 * Width + 0.03));
			G[EKitLook::Floats].Span(A + O, B + O, 0.06f, Top - 0.16f, Top - 0.02f);
		}
	};
	// Where a gangway lands on a walkway, the walkway's rails leave an opening on that side (Fixed, below).
	struct FRailGap { const FMarinaLine* Line; FVector2D At, Out; double Half; };
	TArray<FRailGap> RailGaps;
	// Dock rows: floating deck on black floats, pilings every 9 m alternating sides, finger piers, cleats, boxes, power.
	for (int32 RI = 0; RI < Marina.Rows.Num(); ++RI)
	{
		const FMarinaRow& R = Marina.Rows[RI];
		if (!Generated(R.Id)) continue;
		const FVector2D A = R.Points[0], B = R.Points.Last();
		const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
		const float Length = float(FVector2D::Distance(A, B));
		// The deck in 6 m float sections with a joint between them, each on its own float modules (2.4 m, gaps between).
		for (float S0 = 0.f; S0 < Length; S0 += 6.f)
		{
			const float S1 = FMath::Min(S0 + 6.f, Length);
			G[EKitLook::Decking].Span(A + Dir * (S0 + 0.015f), A + Dir * (S1 - 0.015f), R.Width, Deck - 0.12f, Deck);
		}
		for (float F0 = 0.3f; !bDockKitMeshes && F0 + 0.5f < Length - 0.3f; F0 += 2.65f)
		{
			const float F1 = FMath::Min(F0 + 2.4f, Length - 0.3f);
			G[EKitLook::Floats].Span(A + Dir * F0, A + Dir * F1, R.Width * 0.85f, -0.35f, Deck - 0.12f);
		}
		RubStrips(A, B, R.Width, Deck);
		// The gangway where the row meets the fixed walkway (docs/405-gangway), from the walkway's edge down onto the floating
		// deck: a weathered aluminium ramp (the Steel look) with cross cleats every 30 cm for footing, channel edges, a hinge
		// plate with its knuckles on the walkway, a toe lip lying on the row's deck, and rails following the slope. It was a
		// flat bright Metal slab at the row's height (#405: a glaring white plate with no tread, hinge or edge). A walkway up to
		// 12 m off still gets one (dock C's is 10.6 m: long aluminium gangways are usual); a row with none, or a gangway under
		// 0.5 m, keeps the flat plate.
		{
		const FMarinaLine* Shore = nullptr;
		FVector2D Q = A;
		double Best = 12.0;
		for (const FMarinaLine& W : Marina.Walkways)
		{
			for (int32 I = 1; I < W.Points.Num(); ++I)
			{
				const FVector2D C = FMath::ClosestPointOnSegment2D(A, W.Points[I - 1], W.Points[I]);
				const double D = FVector2D::Distance(C, A) - 0.5 * W.Width;
				if (D < Best) { Best = D; Q = C; Shore = &W; }
			}
		}
		const FVector2D Out = (A - Q).GetSafeNormal();
		const FVector2D P0 = Shore ? Q + Out * (0.5 * Shore->Width - 0.15) : A, P1 = A + Dir * 0.45;   // 15 cm onto the walkway, 45 cm onto the row
		if (Shore && Best > 0.05 && FVector2D::Distance(P0, P1) >= 0.5)
		{
			const float Z0 = Shore->Height + 0.025f, Z1 = Deck + 0.035f;                         // the deck plate's top at each end
			const FVector2D Run = P1 - P0, Along = Run.GetSafeNormal(), Side(-Along.Y, Along.X);
			const float Len = float(Run.Size()), Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Run.Y, Run.X)));
			const float Pitch = float(FMath::RadiansToDegrees(FMath::Atan2(Z1 - Z0, Len)));
			const float HW = FMath::Min(0.6f, 0.45f * R.Width);
			RailGaps.Add({ Shore, Q, Out, double(HW) + 0.15 });
			// A box turned by pitch and yaw (FKitSection::Box's faces with a pitch): C its centre, E its half extents.
			auto Pitched = [&](EKitLook Look, const FVector& C, const FVector& E)
			{
				const FRotator Rot(Pitch, Yaw, 0.f);
				auto P = [&](float X, float Y, float Z) { return C + Rot.RotateVector(FVector(X * E.X, Y * E.Y, Z * E.Z)); };
				const float LX = 2.f * E.X, LY = 2.f * E.Y, LZ = 2.f * E.Z;
				FKitSection& S = G[Look];
				S.Quad(P(-1, -1, 1), P(-1, 1, 1), P(1, 1, 1), P(1, -1, 1), { 0, 0 }, { LY, 0 }, { LY, LX }, { 0, LX });
				S.Quad(P(-1, -1, -1), P(1, -1, -1), P(1, 1, -1), P(-1, 1, -1), { 0, 0 }, { LX, 0 }, { LX, LY }, { 0, LY });
				S.Quad(P(-1, -1, -1), P(-1, 1, -1), P(-1, 1, 1), P(-1, -1, 1), { 0, 0 }, { LY, 0 }, { LY, LZ }, { 0, LZ });
				S.Quad(P(1, 1, -1), P(1, -1, -1), P(1, -1, 1), P(1, 1, 1), { 0, 0 }, { LY, 0 }, { LY, LZ }, { 0, LZ });
				S.Quad(P(1, -1, -1), P(-1, -1, -1), P(-1, -1, 1), P(1, -1, 1), { 0, 0 }, { LX, 0 }, { LX, LZ }, { 0, LZ });
				S.Quad(P(-1, 1, -1), P(1, 1, -1), P(1, 1, 1), P(-1, 1, 1), { 0, 0 }, { LX, 0 }, { LX, LZ }, { 0, LZ });
			};
			// a point on the ramp's top at distance X from P0 and Y to its side, Up over the deck plate
			auto On = [&](float X, float Y, float Up) { const FVector2D Q2 = P0 + Along * X + Side * Y; return FVector(Q2.X, Q2.Y, Z0 + (Z1 - Z0) * X / Len + Up); };
			const FVector Up3 = FRotator(Pitch, Yaw, 0.f).RotateVector(FVector(0, 0, 1));
			Pitched(EKitLook::Steel, On(0.5f * Len, 0.f, 0.f) - Up3 * 0.03f, FVector(0.5f * Len, HW, 0.03f));   // the deck plate
			for (float X = 0.25f; X < Len - 0.2f; X += 0.3f)                                                     // cleats
				Pitched(EKitLook::Steel, On(X, 0.f, 0.f) + Up3 * 0.009f, FVector(0.018f, HW - 0.06f, 0.009f));
			for (const float S : { -1.f, 1.f })                                                                  // channel edges
				Pitched(EKitLook::Steel, On(0.5f * Len, S * (HW + 0.025f), 0.f) + Up3 * 0.02f, FVector(0.5f * Len, 0.025f, 0.07f));
			// The hinge at the walkway: a plate screwed to its deck and five knuckles, alternating plate and ramp, along the joint.
			const FVector2D H = P0 - Along * 0.14;
			G[EKitLook::Steel].Box(FVector(H.X, H.Y, Shore->Height + 0.006f), FVector(0.14f, HW, 0.006f), Yaw);
			for (int32 K = 0; K < 5; ++K)
			{
				const FVector2D Kn = P0 + Side * (-HW + (2.f * HW) * (K + 0.5f) / 5.f);
				G[EKitLook::Metal].Box(FVector(Kn.X, Kn.Y, Shore->Height + 0.02f), FVector(0.025f, 0.38f * HW / 2.5f, 0.02f), Yaw);
			}
			// The toe lip on the row's deck, chamfered by stepping down in two plates.
			for (int32 K = 0; K < 2; ++K)
			{
				const FVector2D L0 = P1 + Along * (0.06 + 0.1 * K);
				G[EKitLook::Steel].Box(FVector(L0.X, L0.Y, Deck + 0.008f - 0.004f * K), FVector(0.06f, HW, 0.008f - 0.004f * K), Yaw);
			}
			// Rails: posts at each end of each side and about every 2 m between (dock C's gangway is 10 m), and the top and
			// middle rails along the slope.
			const int32 Bays = FMath::Max(1, FMath::CeilToInt32((Len - 0.12f) / 2.f));
			for (const float S : { -1.f, 1.f })
			{
				for (int32 K = 0; K <= Bays; ++K)
				{
					const FVector B3 = On(0.06f + (Len - 0.12f) * K / Bays, S * (HW + 0.025f), 0.07f);
					G[EKitLook::Trim].Box(B3 + FVector(0, 0, 0.42f), FVector(0.025f, 0.025f, 0.42f), Yaw);
				}
				for (const float Hh : { 0.9f, 0.5f })
					Pitched(EKitLook::Trim, On(0.5f * Len, S * (HW + 0.025f), Hh), FVector(0.5f * Len + 0.03f, 0.022f, 0.022f));
			}
		}
		else
		{
			G[EKitLook::Metal].Span(A - Dir * 0.9, A + Dir * 0.2, R.Width * 0.9f, Deck + 0.01f, Deck + 0.04f);
			for (const double S : { -1.0, 1.0 })
			{
				const FVector2D O = Left * (S * 0.45 * R.Width);
				G[EKitLook::Trim].Span(A - Dir * 0.9 + O, A + Dir * 0.2 + O, 0.04f, Deck + 0.85f, Deck + 0.9f);
				for (const float T : { -0.85f, 0.15f })
				{
					const FVector2D P = A + Dir * T + O;
					G[EKitLook::Trim].Box(FVector(P.X, P.Y, Deck + 0.47f), FVector(0.025f, 0.025f, 0.43f), 0.f);
				}
			}
		}
		}
		// A swim ladder at the row's end.
		if (!bDockKitMeshes)
		{
			const FVector2D L0 = B - Left * 0.22, L1 = B + Left * 0.22;
			const FVector2D Off = Dir * 0.05;
			for (const FVector2D& P : { L0, L1 })
			{
				G[EKitLook::Metal].Box(FVector(P.X + Off.X, P.Y + Off.Y, Deck - 0.2f), FVector(0.02f, 0.02f, 0.85f), 0.f);
			}
			for (float Z = -0.9f; Z < Deck + 0.4f; Z += 0.3f)
			{
				G[EKitLook::Metal].Span(L0 + Off, L1 + Off, 0.03f, Z, Z + 0.03f);
			}
		}
		for (float X = 1.0f; X < Length; X += 9.f)
		{
			const FVector2D Edge = A + Dir * X + Left * ((int32(X / 9.f) % 2 ? 1.0 : -1.0) * (0.5 * R.Width));
			const FVector2D P = A + Dir * X + Left * ((int32(X / 9.f) % 2 ? 1.0 : -1.0) * (0.5 * R.Width + 0.2));
			G[EKitLook::Pilings].Cylinder(FVector(P.X, P.Y, -3.f), 0.17f, 4.9f);
			if (!bDockKitMeshes)
			{
				PilingCap(P, 0.17f, 1.9f);
				PilingHoop(P, 0.17f, Edge);
			}
		}
		for (float X = 4.0f; X < Length; X += 16.f)
		{
			const FVector2D P = A + Dir * X;
			G[EKitLook::Lamp].Box(FVector(P.X, P.Y, Deck + 0.5f), FVector(0.06f, 0.06f, 0.5f), 0.f);
			G[EKitLook::LampGlow].Box(FVector(P.X, P.Y, Deck + 1.05f), FVector(0.12f, 0.12f, 0.06f), 0.f);
			G.Lights.Add({ FVector(P.X, P.Y, Deck + 1.0f), 1 });
		}
	}
	for (const FMarinaSlip& Slip : Marina.Slips)
	{
		const FMarinaRow& R = Marina.Rows[Slip.Row];
		if (!Generated(R.Id)) continue;
		const FVector2D Out = (Slip.FingerB - Slip.FingerA).GetSafeNormal();
		const FVector2D Along(Out.Y, -Out.X);
		G[EKitLook::Decking].Span(Slip.FingerA, Slip.FingerB, 0.6f, Deck - 0.1f, Deck - 0.02f);
		if (!bDockKitMeshes) G[EKitLook::Floats].Span(Slip.FingerA + Out * 0.2, Slip.FingerB, 0.45f, -0.3f, Deck - 0.1f);
		RubStrips(Slip.FingerA + Out * 0.1, Slip.FingerB, 0.6f, Deck - 0.02f);
		// Cleats at the finger's end and middle (a cast base and two horns along the finger); a piling at its tip.
		const float FingerYaw = float(FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)));
		if (!bDockKitMeshes)
		{
			for (const float T : { 0.45f, 0.95f })
			{
				const FVector2D P = FMath::Lerp(Slip.FingerA, Slip.FingerB, T);
				G[EKitLook::Metal].Box(FVector(P.X, P.Y, Deck + 0.01f), FVector(0.06f, 0.035f, 0.03f), FingerYaw);
				G[EKitLook::Metal].Box(FVector(P.X, P.Y, Deck + 0.065f), FVector(0.16f, 0.022f, 0.016f), FingerYaw);
			}
			// The bow lines' cleats on the row's edge (DockKitPlacements), along the row.
			for (const FVector2D& P : RowCleatPoints(Slip, R))
			{
				G[EKitLook::Metal].Box(FVector(P.X, P.Y, Deck + 0.01f), FVector(0.06f, 0.035f, 0.03f), FingerYaw + 90.f);
				G[EKitLook::Metal].Box(FVector(P.X, P.Y, Deck + 0.065f), FVector(0.16f, 0.022f, 0.016f), FingerYaw + 90.f);
			}
		}
		const FVector2D Tip(Slip.FingerB.X + Along.X * 0.45, Slip.FingerB.Y + Along.Y * 0.45);
		G[EKitLook::Pilings].Cylinder(FVector(Tip.X, Tip.Y, -3.f), 0.15f, 4.5f);
		if (!bDockKitMeshes) PilingCap(Tip, 0.15f, 1.5f);
		const uint32 Seed = uint32(Slip.Row * 1000 + Slip.Index * 2 + (Slip.Side > 0 ? 0 : 1));
		const FVector2D Root = Slip.FingerA + Out * 0.6;
		if (!bDockKitMeshes && MRand(Seed) < 0.35f)
		{
			// A white dock box at the finger's root.
			G[EKitLook::White].Box(FVector(Root.X, Root.Y, Deck + 0.3f), FVector(0.6f, 0.28f, 0.3f), FingerYaw);
			// its lid, proud of the box, and the hasp
			G[EKitLook::Trim].Box(FVector(Root.X, Root.Y, Deck + 0.615f), FVector(0.62f, 0.3f, 0.02f), FingerYaw);
			const FVector2D Hasp = Root + Along * 0.3;
			G[EKitLook::Metal].Box(FVector(Hasp.X, Hasp.Y, Deck + 0.55f), FVector(0.03f, 0.012f, 0.04f), FingerYaw);
		}
		// Club docks pass 3: each pedestal's lamp is a night-light fixture (ANightLightsActor lights the nearest from its
		// fixed pool, so more fixtures don't add lights, they only put them where the boat is).
		if (Slip.Index % 2 == 0)
		{
			const FVector2D Lamp = Slip.FingerA - Out * 0.4;
			G.Lights.Add({ FVector(Lamp.X, Lamp.Y, Deck + 0.98f), 1 });
		}
		if (!bDockKitMeshes && Slip.Index % 2 == 0)
		{
			// A power pedestal between two slips: the post, the meter and outlet face toward the finger, the lamp head.
			const FVector2D P = Slip.FingerA - Out * 0.4;
			G[EKitLook::White].Box(FVector(P.X, P.Y, Deck + 0.5f), FVector(0.13f, 0.13f, 0.5f), FingerYaw);
			G[EKitLook::Metal].Box(FVector(P.X, P.Y, Deck + 1.03f), FVector(0.16f, 0.16f, 0.03f), FingerYaw);
			const FVector2D Face = P + Out * 0.135;
			G[EKitLook::Floats].Box(FVector(Face.X, Face.Y, Deck + 0.62f), FVector(0.01f, 0.09f, 0.16f), FingerYaw);
			G[EKitLook::Metal].Box(FVector(Face.X, Face.Y, Deck + 0.36f), FVector(0.012f, 0.07f, 0.05f), FingerYaw);
			G[EKitLook::LampGlow].Box(FVector(P.X, P.Y, Deck + 0.93f), FVector(0.135f, 0.135f, 0.05f), FingerYaw);
		}
	}
	// Walkways and fixed piers on pilings.
	auto Fixed = [&](const FMarinaLine& L)
	{
		if (!Generated(L.Id)) return;
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D A = L.Points[I - 1], B = L.Points[I];
			G[EKitLook::Decking].Span(A, B, L.Width, L.Height - 0.15f, L.Height, true);
			const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
			const float Len = float(FVector2D::Distance(A, B));
			for (float X = 0.f; X <= Len; X += 4.f)
			{
				for (const double Side : { -1.0, 1.0 })
				{
					const FVector2D P = A + Dir * X + Left * (Side * (0.5 * L.Width - 0.12));
					G[EKitLook::Pilings].Cylinder(FVector(P.X, P.Y, -3.f), 0.13f, 3.f + L.Height);
				}
				// Club docks pass 3: the bent's pile cap, a timber across both piles under the deck.
				const FVector2D C = A + Dir * X;
				G[EKitLook::Pilings].Span(C - Left * (0.5 * L.Width), C + Left * (0.5 * L.Width), 0.2f, L.Height - 0.42f, L.Height - 0.15f);
			}
			// The rails' runs on each side: the whole length, less an opening where a gangway lands on that side (#405).
			auto Runs = [&](double Side)
			{
				TArray<TPair<double, double>> Out2 = { { 0.0, double(Len) } };
				for (const FRailGap& Gp : RailGaps)
				{
					if (Gp.Line != &L || FVector2D::DotProduct(Gp.Out, Left) * Side <= 0.0) continue;
					// only the segment the gangway lands on: at a bend the next segment's projection would cut its first metres
					if (FVector2D::Distance(Gp.At, FMath::ClosestPointOnSegment2D(Gp.At, A, B)) > 0.5 * L.Width + 0.05) continue;
					const double T = FVector2D::DotProduct(Gp.At - A, Dir), G0 = T - Gp.Half, G1 = T + Gp.Half;
					TArray<TPair<double, double>> Cut;
					for (const TPair<double, double>& Rn : Out2)
					{
						if (G1 <= Rn.Key || G0 >= Rn.Value) { Cut.Add(Rn); continue; }
						if (G0 > Rn.Key) Cut.Add({ Rn.Key, G0 });
						if (G1 < Rn.Value) Cut.Add({ G1, Rn.Value });
					}
					Out2 = MoveTemp(Cut);
				}
				return Out2;
			};
			// The stringers along both edges under the deck, and the rails' middle course.
			for (const double Side : { -1.0, 1.0 })
			{
				const FVector2D O = Left * (Side * (0.5 * L.Width - 0.04));
				G[EKitLook::Pilings].Span(A + O, B + O, 0.08f, L.Height - 0.38f, L.Height - 0.15f);
				const FVector2D R = Left * (Side * (0.5 * L.Width - 0.05));
				for (const TPair<double, double>& Rn : Runs(Side))
					G[EKitLook::Trim].Span(A + Dir * Rn.Key + R, A + Dir * Rn.Value + R, 0.05f, L.Height + 0.48f, L.Height + 0.54f);
			}
			// Hand rails along fixed piers, on posts every 2 m, and a post at each side of an opening.
			for (const double Side : { -1.0, 1.0 })
			{
				const TArray<TPair<double, double>> RunsHere = Runs(Side);
				auto Post = [&](double X)
				{
					const FVector2D P = A + Dir * X + Left * (Side * (0.5 * L.Width - 0.05));
					G[EKitLook::Trim].Box(FVector(P.X, P.Y, L.Height + 0.5f), FVector(0.04f, 0.04f, 0.5f), 0.f);
				};
				for (float X = 0.f; X <= Len; X += 2.f)
				{
					bool bIn = false;
					for (const TPair<double, double>& Rn : RunsHere) bIn |= X >= Rn.Key - 1e-3 && X <= Rn.Value + 1e-3;
					if (bIn) Post(X);
				}
				for (const TPair<double, double>& Rn : RunsHere)
				{
					if (Rn.Key > 1e-3) Post(Rn.Key);
					if (Rn.Value < Len - 1e-3) Post(Rn.Value);
					G[EKitLook::Trim].Span(A + Dir * Rn.Key + Left * (Side * (0.5 * L.Width - 0.05)), A + Dir * Rn.Value + Left * (Side * (0.5 * L.Width - 0.05)), 0.08f, L.Height + 0.95f, L.Height + 1.05f);
				}
			}
		}
	};
	for (const FMarinaLine& L : Marina.Walkways) Fixed(L);
	for (const FMarinaLine& L : Marina.Piers) Fixed(L);
	// Club docks pass 3: the launch ramps (FMarina::PlaceRamps), concrete slabs beside their piers from dry ground down
	// into the water, grooved across for grip (the concrete pattern).
	for (const FMarinaRamp& R : Marina.Ramps)
	{
		if (!Generated(R.PierId)) continue;
		constexpr float W = FMarinaRamp::Width;
		// The slab is fixed to the bank (PlaceRamps ran at load, with the pool's level): the live build draws it at the
		// water's current level like the terrain actor draws the ground. (The baked tile is fixed, as the whole marina is.)
		const float Level = Terrain ? float(Terrain->GetLevelBelowPool()) : 0.f;
		const float Top = R.Top + Level, Foot = FMarinaRamp::Foot + Level;
		const float Len = R.Length;
		const FVector2D In = R.In, Out2 = R.Out, InFar = In + R.Dir * Len, OutFar = Out2 + R.Dir * Len;
		// (the slab faces up: A->D along the ramp, A->B across it). Tagged for M_WorldSurface (UV1.y -1004: the ramp's
		// grooves, tyre lanes, slime and silt; docs/texloop-dock); the kerbs stay plain concrete.
		G[EKitLook::Concrete].Tag = FVector2D(0.0, -1004.0);
		G[EKitLook::Concrete].Quad(FVector(In.X, In.Y, Top), FVector(Out2.X, Out2.Y, Top), FVector(OutFar.X, OutFar.Y, Foot), FVector(InFar.X, InFar.Y, Foot),
			{ 0.f, 0.f }, { 0.f, W }, { Len, W }, { Len, 0.f });
		G[EKitLook::Concrete].Tag = FVector2D::ZeroVector;
		// its low kerbs along both edges (docs/ramp-cut): KerbWidth wide and KerbHeight tall, the inner face up from the
		// slab, the top, and the outer face down to the ground patch's level (the pier side's stands against the cut bank,
		// the far side's over the fill).
		constexpr float KW = FMarinaRamp::KerbWidth, KH = FMarinaRamp::KerbHeight;
		const FVector2D Side(-R.Dir.Y, R.Dir.X);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector2D E = S < 0 ? In : Out2, EFar = E + R.Dir * Len;           // the kerb's inner edge
			const FVector2D O = E + Side * (S * KW), OFar = O + R.Dir * Len;        // its outer edge
			const FVector I0(E.X, E.Y, Top), I1(EFar.X, EFar.Y, Foot);
			const FVector IT0(E.X, E.Y, Top + KH), IT1(EFar.X, EFar.Y, Foot + KH);
			const FVector OT0(O.X, O.Y, Top + KH), OT1(OFar.X, OFar.Y, Foot + KH);
			const FVector O0(O.X, O.Y, Top - 0.05f), O1(OFar.X, OFar.Y, Foot - 0.05f);
			// (Quad's normal is (D - A) x (B - A): the slab's own quad, A->B across to +Side and A->D down the ramp, faces up,
			// so A->D up with A->B down the ramp faces +Side, and A->D down with A->B down the ramp faces -Side.)
			if (S < 0)
			{
				G[EKitLook::Concrete].Quad(I0, I1, IT1, IT0, { 0.f, 0.f }, { Len, 0.f }, { Len, KH }, { 0.f, KH });   // inner face, toward the slab (+Side)
				G[EKitLook::Concrete].Quad(OT0, IT0, IT1, OT1, { 0.f, 0.f }, { 0.f, KW }, { Len, KW }, { Len, 0.f }); // top
				G[EKitLook::Concrete].Quad(OT0, OT1, O1, O0, { 0.f, KH }, { Len, KH }, { Len, 0.f }, { 0.f, 0.f });   // outer face, against the cut bank (-Side)
			}
			else
			{
				G[EKitLook::Concrete].Quad(I1, I0, IT0, IT1, { Len, 0.f }, { 0.f, 0.f }, { 0.f, KH }, { Len, KH });   // inner face (-Side)
				G[EKitLook::Concrete].Quad(IT0, OT0, OT1, IT1, { 0.f, 0.f }, { 0.f, KW }, { Len, KW }, { Len, 0.f }); // top
				G[EKitLook::Concrete].Quad(OT1, OT0, O0, O1, { Len, KH }, { 0.f, KH }, { 0.f, 0.f }, { Len, 0.f });   // outer face, over the fill (+Side)
			}
			// Its ends, so the kerb reads solid at the head (facing up the bank, -Dir: A->D up, A->B toward +Side) and at the
			// foot (+Dir: A->B toward -Side).
			const FVector& HeadIn = I0; const FVector& HeadOut = O0; const FVector& HeadTopIn = IT0; const FVector& HeadTopOut = OT0;
			const FVector& FootIn = I1; const FVector& FootOut = O1; const FVector& FootTopIn = IT1; const FVector& FootTopOut = OT1;
			if (S < 0)
			{
				G[EKitLook::Concrete].Quad(HeadOut, HeadIn, HeadTopIn, HeadTopOut, { 0.f, 0.f }, { KW, 0.f }, { KW, KH }, { 0.f, KH });
				G[EKitLook::Concrete].Quad(FootIn, FootOut, FootTopOut, FootTopIn, { 0.f, 0.f }, { KW, 0.f }, { KW, KH }, { 0.f, KH });
			}
			else
			{
				G[EKitLook::Concrete].Quad(HeadIn, HeadOut, HeadTopOut, HeadTopIn, { 0.f, 0.f }, { KW, 0.f }, { KW, KH }, { 0.f, KH });
				G[EKitLook::Concrete].Quad(FootOut, FootIn, FootTopIn, FootTopOut, { 0.f, 0.f }, { KW, 0.f }, { KW, KH }, { 0.f, KH });
			}
		}
	}

	// Buildings: the clubhouse (lap siding with windows, hip roof with an overhang) and the pool.
	for (const FMarinaBuilding& B : Marina.Buildings)
	{
		if (!Generated(B.Id)) continue;
		const float Ground = Terrain ? float(Terrain->HeightAt(B.Center.X, B.Center.Y)) : 2.f;
		const FRotator Rot(0.f, B.HeadingDeg, 0.f);
		const FVector C(B.Center.X, B.Center.Y, Ground);
		if (B.Kind == TEXT("pool"))
		{
			G[EKitLook::Concrete].Box(C + FVector(0, 0, 0.05f), FVector(0.5f * B.Size.X + 2.f, 0.5f * B.Size.Y + 2.f, 0.12f), B.HeadingDeg);
			G[EKitLook::PoolWater].Box(C + FVector(0, 0, 0.12f), FVector(0.5f * B.Size.X, 0.5f * B.Size.Y, 0.06f), B.HeadingDeg);
			// Marina polish: a 1.2 m pool fence round the deck, posts every 2.4 m, with a gate gap toward the clubhouse's
			// back walk (pool-local X -5 to -2.6 on the +Y side).
			const float FX = 0.5f * B.Size.X + 2.1f, FY = 0.5f * B.Size.Y + 2.1f;
			auto PL = [&](float X, float Y) { return B.Center + FVector2D(Rot.RotateVector(FVector(X, Y, 0.f))); };
			const FVector2D Ring[] = { PL(-FX, -FY), PL(FX, -FY), PL(FX, FY), PL(-2.6f, FY), PL(-5.f, FY), PL(-FX, FY) };
			for (int32 I = 0; I < 6; ++I)
			{
				if (I == 3) continue;   // the gate
				const FVector2D A = Ring[I], E = Ring[(I + 1) % 6];
				const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, E) / 2.4));
				for (int32 K = 0; K <= N; ++K) G[EKitLook::Metal].Cylinder(FVector(FMath::Lerp(A, E, double(K) / N), Ground + 0.1f), 0.03f, 1.1f, 6);
				G[EKitLook::Metal].Span(A, E, 0.04f, Ground + 1.16f, Ground + 1.2f);
				G[EKitLook::Metal].Span(A, E, 0.03f, Ground + 0.22f, Ground + 0.25f);
			}
			continue;
		}
		const float HX = 0.5f * B.Size.X, HY = 0.5f * B.Size.Y, H = B.Height;
		G[EKitLook::Concrete].Box(C + FVector(0, 0, -0.3f), FVector(HX + 0.4f, HY + 0.4f, 0.5f), B.HeadingDeg);
		G[EKitLook::Siding].Box(C + FVector(0, 0, 0.2f + 0.5f * H), FVector(HX, HY, 0.5f * H), B.HeadingDeg);
		// Hip roof: eaves overhang 0.7 m, the ridge along the long side.
		const float O = 0.7f, Z0 = Ground + 0.2f + H, Z1 = Z0 + B.Roof;
		auto P = [&](float X, float Y, float Z) { return FVector(B.Center.X, B.Center.Y, 0.f) + Rot.RotateVector(FVector(X, Y, 0.f)) + FVector(0, 0, Z); };
		const float RX = FMath::Max(HX - HY, 0.5f);
		const FVector E00 = P(-HX - O, -HY - O, Z0), E10 = P(HX + O, -HY - O, Z0), E11 = P(HX + O, HY + O, Z0), E01 = P(-HX - O, HY + O, Z0);
		const FVector R0 = P(-RX, 0.f, Z1), R1 = P(RX, 0.f, Z1);
		const float Slope = FMath::Sqrt(FMath::Square(HY + O) + FMath::Square(B.Roof));
		G[EKitLook::Roof].Quad(E00, R0, R1, E10, { 0, 0 }, { HX + O - RX, Slope }, { HX + O + RX, Slope }, { 2 * (HX + O), 0 });
		G[EKitLook::Roof].Quad(E11, R1, R0, E01, { 0, 0 }, { HX + O - RX, Slope }, { HX + O + RX, Slope }, { 2 * (HX + O), 0 });
		G[EKitLook::Roof].Quad(E01, R0, R0, E00, { 0, 0 }, { HY + O, Slope }, { HY + O, Slope }, { 2 * (HY + O), 0 });
		G[EKitLook::Roof].Quad(E10, R1, R1, E11, { 0, 0 }, { HY + O, Slope }, { HY + O, Slope }, { 2 * (HY + O), 0 });
		// Floodlights at the eaves' corners.
		for (const FVector& E : { E00, E10, E11, E01 }) G.Lights.Add({ FVector(E.X, E.Y, Z0 - 0.4f), 2 });
		// Fascia under the eaves.
		G[EKitLook::Trim].Span(FVector2D(E00), FVector2D(E10), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E10), FVector2D(E11), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E11), FVector2D(E01), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E01), FVector2D(E00), 0.06f, Z0 - 0.25f, Z0);
		if (B.Kind == TEXT("clubhouse")) BuildClubGrounds(B, Ground, Terrain, Marina, G);
	}

}
