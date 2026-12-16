#include "MarinaActor.h"
#include "MooringScene.h"
#include "DockMotion.h"
#include "ClubDetails.h"
#include "ClubGrounds.h"
#include "DockLife.h"
#include "CrewAnimInstance.h"
#include "CrewOutfit.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "BankRelief.h"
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
	UMaterialInterface* BankStone()
	{
		return Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
			TEXT("/Game/World/Shore/M_BankStone.M_BankStone"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}

	UStaticMesh* BankScan(int32 Index)
	{
		const FString Name = FString::Printf(TEXT("SM_Shore_RockMossSet01Rock%02d"), Index + 1);
		return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
			*FString::Printf(TEXT("/Game/World/Shore/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}

	// Scan origins are at the base. Place by centre, including tilt, so the
	// exposed height stays consistent across differently shaped imports.
	FTransform BedStone(UStaticMesh* Mesh, const FVector& CentreM, FRotator Rotation, FVector SpanM)
	{
		const FBox Box = Mesh->GetBoundingBox();
		const FVector Scale = 100.0 * SpanM / Box.GetSize().ComponentMax(FVector(1.0));
		return FTransform(Rotation, CentreM * 100.0 - Rotation.RotateVector(Scale * Box.GetCenter()), Scale);
	}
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
	TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Out, EWearSite Site, FMooringScene* Moorings, TArray<TArray<int32>>* InstanceOwners)
{
	const bool bMooredDetail = Moorings != nullptr;
	// Components are grouped by class, dress and paint. Preserve each instance's source berth.
	TMap<uint8, TArray<TArray<int32>>> Berths;
	TSet<UStaticMesh*> SplitDress;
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
	TMap<uint8, TArray<int32>> Finishes;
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
				for (const TCHAR* Part : Parts)
				{
					auto LoadPart=[&](const FString& Name)
					{
						return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s.SM_%s_%s"),
							Tag,Tag,*Name,Tag,*Name),nullptr,LOAD_NoWarn|LOAD_Quiet);
					};
					UStaticMesh* Detail=nullptr;
					if (bMooredDetail && FString(Part).StartsWith(TEXT("Berthed")))
					{
						Detail=LoadPart(FString(Part).Replace(TEXT("Berthed"),TEXT("Moored")));
						if (Detail) SplitDress.Add(Detail);
					}
					M.Add(Detail ? Detail:LoadPart(Part));
				}
			}
			MeshesByClass.Add(P.Type, M);
			if (Moorings) Berths.Add(P.Type).SetNum(UE_ARRAY_COUNT(Parts));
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
		// Split dock hitches face the cleats exactly. Only the hull gets the animated yaw.
		const float Yaw = Moorings && !FBerthedBoat::IsPower(P.Type) ? 0.f : (MRand(H) - 0.5f) * 3.f;
		const FTransform Boat(FRotator(0.f, P.HeadingDeg + Yaw, 0.f), FVector(P.Center.X, P.Center.Y, 0.0) * 100.0, FVector(P.Scale));
		const uint32 WearId = FWearSeed::IdAt(P.Center);
		FWearSeed W = FWearSeed::Make(WearId, Site, EWearWater::Floating, P.HeadingDeg,
			P.Cover >= 0 ? P.Cover : int32(MHash(WearId) % uint32(FSlipLook::NumCover)));
		// Keep the age and sun exposure, but allow for regular washing at an active club.
		// This controls rain streaks independently of the livery's oxidation channels.
		if (bMooredDetail && !FBerthedBoat::IsPower(P.Type)) W.Care=0.42f+0.58f*W.Care;
		if (FBerthedBoat::IsPower(P.Type))
		{
			if (InstanceOwners) Owners[P.Type][0].Add(int32(&P - Placed.GetData()));
			PerClass[P.Type][0].Add(Boat);
			Wear[P.Type][0].Add(W);
			SparPaint[P.Type][0].Add(false);
			if (FBerthedBoat::IsPainted(P.Type)) Seeds.FindOrAdd(P.Type).Add(MHash(H) | 1u);
			continue;
		}
		int32 Dress = 4 + (P.Dress >= 0 ? P.Dress % NumDress : int32(MHash(H * 31u + 7u) % NumDress));
		if (!M[Dress]) Dress = 4;
		if (Moorings)
		{
			const int32 Id = SplitDress.Contains(M[Dress]) ? Moorings->Add(P, Boat, Dress - 4) : INDEX_NONE;
			for (int32 K : {0, 1, 2, 3, Dress}) Berths[P.Type][K].Add(Id);
		}
		const Sailing::FBoatConfig C = Sailing::FBoatConfig::Make(Sailing::EBoatType(P.Type));
		const UStaticMeshSocket* Step = M[0]->FindSocket(TEXT("MastStep"));
		const UStaticMeshSocket* Stock = M[0]->FindSocket(TEXT("RudderPivot"));
		const FVector Offsets[] = { FVector::ZeroVector, Step ? Step->RelativeLocation : FVector::ZeroVector,
			FVector(C.MainLuffX, 0.0, C.BoomZ) * 100.0, Stock ? Stock->RelativeLocation : FVector::ZeroVector };
		const FBoatLivery Look = SampleBoatLivery(int32(P.Type), MHash(H) | 1u);
		if (bMooredDetail) Finishes.FindOrAdd(P.Type).Add(P.Finish);
		if (Look.bSparPainted) PaintedLook.Add(P.Type, Look);
		for (int32 K = 0; K < 4; ++K)
		{
			if (InstanceOwners) Owners[P.Type][K].Add(int32(&P - Placed.GetData()));
			PerClass[P.Type][K].Add(FTransform(FRotator::ZeroRotator, Offsets[K]) * Boat);
			Wear[P.Type][K].Add(W);
			SparPaint[P.Type][K].Add((K == 1 || K == 2) && Look.bSparPainted);   // mast and boom (the hull's livery is per instance)
		}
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
				UInstancedStaticMeshComponent* C = !Moorings && X.Num() > 400 ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner) : NewObject<UInstancedStaticMeshComponent>(Owner);
				C->SetMobility(Mobility);
				C->SetupAttachment(Root);
				C->SetStaticMesh(Mesh);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				// The masts are not Nanite (they bend on a sailing boat): ninety of them overflow the virtual shadow
				// map's non-Nanite marking, and their thin shadows are lost in its resolution anyway.
				// Small marinas can afford the static Nanite dress casting onto
				// the decks and docks. Keep large coastal populations hull-only.
				const ESailingQuality Quality = USailingSettings::Get()->Quality;
				const bool bDressShadow = K >= 4 && Placed.Num() <= 128 &&
					(Quality == ESailingQuality::High || Quality == ESailingQuality::Ultra) &&
					Mesh->HasValidNaniteData();
				C->SetCastShadow(K == 0 || bDressShadow);
				if (Mobility == EComponentMobility::Static) C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
				C->SetCullDistances(0, int32((K >= 4 ? 900 : 1500) * 100 * CullScale));
				const bool bLivery = K == 0 && !FBerthedBoat::IsPower(KV.Key);
				const bool bPaint = K == 0 && FBerthedBoat::IsPainted(KV.Key);
				// Livery 0-6 on a sailing hull, paint 0-2 on a painted power hull, then (Environment E1) her wear seed from
				// FWearSeed::Slot. A sailing boat's other parts carry it too, with -1 below the slot: M_BoatSurface's "no
				// livery here" (its custom data defaults). The unpainted power classes' materials read their own defaults, so
				// they stay without custom data for now.
				const bool bSail = !FBerthedBoat::IsPower(KV.Key);
				const bool bWear = bSail || bPaint;
				const bool bWind = Moorings && SplitDress.Contains(Mesh);
				if (bWear) C->NumCustomDataFloats = FWearSeed::TotalFloats + (bWind ? 3 : 0);
				C->RegisterComponent();
				if (Moorings && bSail)
				{
					for (int32 I = 0; I < Index.Num(); ++I)
						Moorings->Bind(Berths[KV.Key][K][Index[I]], C, I, X[I]);
				}
				C->AddInstances(SailingFrame::ToWorldTransforms(Owner->GetWorld(), X), false, true);
				if (Painted == 1) PaintSpars(C, PaintedLook[KV.Key]);
				for (int32 I = 0; I < Ws.Num() && bWear; ++I)
				{
					float D[FWearSeed::TotalFloats + 3] = {};
					for (int32 J = 0; J < FWearSeed::Slot; ++J) D[J] = bSail ? -1.f : 0.f;
					if (bLivery)
					{
						const uint32 Seed = Seeds[KV.Key][Index[I]];
						FBoatLivery L = SampleBoatLivery(int32(KV.Key), Seed);
						if (bMooredDetail)
						{
							// Linear gelcoat colours, including warm, cool and aged whites.
							static const FLinearColor Palette[] = {
								{0.88f,0.86f,0.80f},{0.025f,0.078f,0.16f},{0.81f,0.84f,0.84f},
								{0.19f,0.37f,0.45f},{0.84f,0.74f,0.55f},{0.28f,0.038f,0.023f},
								{0.94f,0.93f,0.89f},{0.024f,0.135f,0.12f},{0.69f,0.73f,0.75f},{0.89f,0.82f,0.71f}};
							static_assert(UE_ARRAY_COUNT(Palette)==FSlipLook::NumFinish);
							const int32 Finish=Finishes[KV.Key][Index[I]];
							const uint32 Hue=Finish>=0 ? uint32(Finish) : MHash(Seed^37u);
							L.Hull=Palette[Hue%FSlipLook::NumFinish];
							// Keep some recently polished hulls among the weathered ones.
							L.Wear *= 0.32f+0.68f*MRand(Seed^93u);
						}
						const float Liv[7] = { L.Wear.X, L.Wear.Y, L.Wear.Z, L.Wear.W, L.Hull.R, L.Hull.G, L.Hull.B };
						FMemory::Memcpy(D, Liv, sizeof(Liv));
					}
					if (bPaint)
					{
						const FLinearColor Hue = FBerthedBoat::PowerHullColour(Seeds[KV.Key][Index[I]]);
						D[0] = Hue.R; D[1] = Hue.G; D[2] = Hue.B;
					}
					Ws[I].Write(D + FWearSeed::Slot);
					C->SetCustomData(I, TArrayView<const float>(D, C->NumCustomDataFloats), false);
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
			// The berthed fleet's canvas tent (4) and exposed flaked main (3).
			// Prefer a stowed boat opposite a working berth, still respecting neighbours.
			if (Marina.bDockLife && Field == &FSlipLook::Dress && S.Index%6==0)
				V = (S.Side>0)==((S.Row+S.Index/6)%2==0) ? 4:3;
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
		if (Marina.bMooredDetail) Pick(FSlipLook::NumFinish, 4u, &FSlipLook::Finish);
		else Out[I].Finish=INDEX_NONE;
	}
}

AMarinaActor::AMarinaActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	// The map anchor stays fixed. Floating sections and moving neighbours transform in its local frame.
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
	if (Moorings)
	{
		if (const auto* Mode = GetWorld()->GetAuthGameMode<ASailingGameMode>()) Moorings->Tick(*Mode);
		DockClock += DeltaSeconds;
		if (DockClock < 0.25f) return;
		DeltaSeconds = DockClock;
		DockClock = 0.f;
	}
	for (USkeletalMeshComponent* Body : DockSailors)
	{
		if (auto* Anim=Cast<UCrewAnimInstance>(Body->GetAnimInstance()))
		{
			FCrewMotionInput In=Anim->GetMotionInput();
			In.Time=GetWorld()->GetTimeSeconds();
			Anim->SetMotionInput(In);
		}
	}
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
	TSharedPtr<FDockMotion> Floating;
	if (Marina.bDockMotion && bKit) Floating = MakeShared<FDockMotion>();
	BuildGeometry(Marina, Terrain, Generated, All, bKit, Floating.Get());
	TMap<FIntPoint, FKitGeometry> Tiles;
	All.SplitTiles(UWorldKitLibrary::TileM, Tiles);
	// Each 40 m tile: the Nanite mesh baked from this same geometry (scripts/make-world-models.sh), or else procedural.
	const bool bProcedural = Marina.TilePrefix.IsEmpty() || Replaced.Num() > 0 || FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralWorld"));
	const int32 Baked = SpawnKitTiles(this, Tiles, Marina.TilePrefix, bProcedural, KitMaterial, Tiled);
	if (Floating)
	{
		const FString Prefix = Marina.TilePrefix + TEXT("Float");
		int32 Loaded = 0;
		for (FDockMotion::FUnit& Unit : Floating->Units)
		{
			TMap<FIntPoint,FKitGeometry> Piece;
			Piece.Add(Unit.Key, MoveTemp(Floating->Geometry.FindChecked(Unit.Key)));
			Loaded += SpawnKitTiles(this, Piece, Prefix, bProcedural, KitMaterial, Tiled, EComponentMobility::Movable);
			Unit.Mesh = Tiled.Last();
			Unit.Mesh->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Auto;
		}
		Floating->Geometry.Empty();
		SAIL_LOG(Display, TEXT("Floating docks: %d sections, %d baked"), Floating->Units.Num(), Loaded);
	}

	// The breakwater: limestone riprap piled along its line. Near-shore phase 3 (audit item 5: one rounded shape repeated
	// in a line): twelve shapes (build_props.py: the first six, then slabs, long blocks and angular pieces), sizes spread
	// as quarried armour stone is (many middling, a few big, small chinking in the gaps), each stretched its own way and
	// tipped as it fell, a toe of the biggest at the water on the lake side, and each its own shade of limestone
	// (M_WorldSurface's stone pattern reads custom data 10-15: age, care, sun, its wet line, site, and its shade).
	constexpr int32 NumRocks = 12;
	const ESailingQuality Tier = USailingSettings::Get()->Quality;
	const bool bDetailed = Tier == ESailingQuality::High || Tier == ESailingQuality::Ultra;
	// Override components only. Shared kit meshes and their fallback slots serve other lakes too.
	TMap<UMaterialInterface*, UMaterialInterface*> DockMaterials;
	if (bDetailed && Marina.bDockSurfaces)
	{
		for (const TCHAR* Name : { TEXT("Decking"), TEXT("Pilings"), TEXT("Floats"), TEXT("Steel"), TEXT("Tyre") })
		{
			const FString Source = FString::Printf(TEXT("/Game/World/MI_World_%s.MI_World_%s"), Name, Name);
			const FString Target = FString::Printf(TEXT("/Game/World/Docks/MI_Marina_%s.MI_Marina_%s"), Name, Name);
			UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *Source);
			UMaterialInterface* Detail = LoadObject<UMaterialInterface>(nullptr, *Target, nullptr, LOAD_NoWarn);
			if (Base && Detail) DockMaterials.Add(Base, Detail);
		}
	}
	auto ApplyDockMaterials = [&](UPrimitiveComponent* Component)
	{
		if (DockMaterials.IsEmpty()) return;
		for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
			if (UMaterialInterface* Detail = DockMaterials.FindRef(Component->GetMaterial(Slot)))
				Component->SetMaterial(Slot, Detail);
	};
	for (UPrimitiveComponent* Tile : Tiled) ApplyDockMaterials(Tile);

	const float Armour = Marina.Habitat.ArmourM;
	UMaterialInterface* StoneMat = bDetailed && Armour >= 0.45f && !Marina.Breakwaters.IsEmpty() ? BankStone() : nullptr;
	UStaticMesh* Stones[6] = {};
	for (int32 K = 0; StoneMat && K < 6; ++K)
	{
		Stones[K] = BankScan(K);
		if (!Stones[K]) StoneMat = nullptr;
	}
	TArray<FTransform> RockX[NumRocks];
	TArray<float> RockD[NumRocks];
	uint32 Seed = 7;
	auto AddRock = [&](const FVector2D& P, float Z, float Size, float Flat)
	{
		const int32 Kind = int32(MHash(++Seed) % (StoneMat ? 6 : NumRocks));
		const float Pitch = (MRand(++Seed) - 0.5f) * 50.f, Yaw = MRand(++Seed) * 360.f, Roll = (MRand(++Seed) - 0.5f) * 50.f;
		// (Drawn one by one: three draws inside one constructor call are unsequenced, so compilers could order them differently.)
		const float SX = 0.8f + 0.45f * MRand(++Seed);
		const float SY = 0.8f + 0.45f * MRand(++Seed);
		const float SZ = 0.75f + 0.4f * MRand(++Seed);
		const FVector Stretch(Size * SX, Size * SY, Size * Flat * SZ);
		if (StoneMat)
		{
			RockX[Kind].Add(BedStone(Stones[Kind], FVector(P.X, P.Y, Z), FRotator(Pitch, Yaw, Roll), Stretch));
			return;
		}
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
			if (StoneMat)
			{
				// Irregular overlapping courses down both faces. Anchor the
				// smaller toe stones in the bed below normal pool.
				const double Pitch = Armour * 0.68;
				const int32 Rows = FMath::Clamp(FMath::CeilToInt(0.54 * L.Width / Pitch), 1, 18);
				for (int32 Row = -Rows; Row <= Rows; ++Row)
				for (double D = Pitch * MRand(++Seed); D < Len; D += Pitch * (0.72 + 0.55 * MRand(++Seed)))
				{
					const double T = (Row + 0.54 * (MRand(++Seed) - 0.5)) / Rows;
					const FVector2D P = A + Dir * D + Left * (0.55 * L.Width * T);
					const float Z = L.Height * FMath::Max(0., 1. - T*T);
					const float S = Armour * (0.63f + 0.88f * FMath::Square(MRand(++Seed)));
					AddRock(P, Z - 0.08f*S, S, 0.78f);
					const float Chip = Armour * (0.16f + 0.39f * MRand(++Seed));
					const FVector2D Q = P + Dir * (Pitch * 0.51);
					AddRock(Q, Z + 0.035f, Chip, 0.67f);
				}
				continue;
			}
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
	// Pack smaller limestone into the two exposed shoulders. A separate
	// pass keeps the original armour layout stable as the fill changes.
	Seed = 12491;
	for (const FMarinaLine& L : Marina.Breakwaters)
	{
		if (!Generated(L.Id) || L.Width < 2.f) continue;
		for (int32 I=1; I<L.Points.Num(); ++I)
		{
			const FVector2D A=L.Points[I-1], Run=L.Points[I]-A;
			const FVector2D Dir=Run.GetSafeNormal(), Cross(-Dir.Y,Dir.X);
			const double Length=Run.Size();
			for (double Side : {-1.,1.})
			for (double D=0.3; D<Length; D+=0.42+0.48*MRand(++Seed))
			{
				const double Offset=0.34+0.23*MRand(++Seed);
				const float Z=L.Height*FMath::Max(0.,1.-FMath::Square(Offset/0.55));
				const float Stone=0.28f+0.52f*MRand(++Seed);
				AddRock(A+Dir*D+Cross*(Side*Offset*L.Width),Z-0.22f*Stone,Stone,0.77f);
			}
		}
	}
	for (int32 K = 0; K < NumRocks; ++K)
	{
		if (RockX[K].IsEmpty()) continue;
		UStaticMesh* Rock = StoneMat ? Stones[K] : LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Props/SM_Rock_%d.SM_Rock_%d"), K, K));
		if (!Rock) continue;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Rock);
		if (StoneMat) C->SetMaterial(0, StoneMat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->NumCustomDataFloats = StoneMat ? 0 : 16;
		C->RegisterComponent();
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), RockX[K]), false, true);
		if (!StoneMat) C->SetCustomData(0, RockX[K].Num() - 1, TConstArrayView<float>(RockD[K]), true);
		Rocks.Add(C);
	}

	// Club docks pass 2: the docks' hardware as meshes, instances drawn within 150 m (the floats to 600 m: they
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
			const bool bMoving = Floating && EDockKit(K) != EDockKit::PilingCap;
			C->SetMobility(bMoving ? EComponentMobility::Movable : EComponentMobility::Static);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(Mesh);
			ApplyDockMaterials(C);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (!bMoving) C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			C->SetCullDistances(0, EDockKit(K) == EDockKit::Float ? 60000 : 15000);
			C->RegisterComponent();
			if (bMoving)
			{
				// A guide may lie closer to a finger than to the centreline of its own walkway.
				const auto Kit = EDockKit(K);
				const bool bRowsOnly = Kit == EDockKit::Hoop || Kit == EDockKit::Ladder ||
					Kit == EDockKit::Pedestal || Kit == EDockKit::Extinguisher;
				Floating->Bind(C, KitX[K], Kit == EDockKit::Float, bRowsOnly);
			}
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
			B.Finish = Looks[I].Finish;
			B.OpenSide = Slip.Index == 0 ? -Slip.Side : 0;
			B.SlipWidth = Marina.Rows[Slip.Row].SlipWidth;
			B.FingerLength = Marina.Rows[Slip.Row].FingerLength;
			Placed.Add(B);
		}
		for (const FMarinaAlongside& A : Marina.Alongside)
		{
			FBerthedBoat B{ A.Center, A.HeadingDeg, A.BoatType };
			B.PierY = A.PierY;
			B.PierHeight = A.PierHeight;
			Placed.Add(B);
		}
		if (Marina.bMooredDetail && !Placed.IsEmpty())
		{
			Moorings = MakeShared<FMooringScene>();
		}
		if (Moorings) Moorings->Docks = Floating;
		SpawnBerthedBoats(this, RootComponent, Placed, 1.f, Moorings ? EComponentMobility::Movable : EComponentMobility::Static, Boats,
			GM && GM->GetLake().IsLoaded() ? WearSiteFor(GM->GetLake()) : EWearSite::Lake, Moorings.Get());
		if (Moorings) Moorings->Build(*this, Boats);
	}
	if (Marina.bClubDetails)
	{
		for (const auto& B : Marina.Buildings)
		{
			if (B.Kind != TEXT("clubhouse") || !Generated(B.Id)) continue;
			if (!Moorings) Moorings = MakeShared<FMooringScene>();
			const FVector2D Pole = ClubDetails::Site(B, -12., B.Size.Y / 2. + 9.);
			const double Ground = Terrain ? Terrain->HeightAt(B.Center.X, B.Center.Y) : 2.;
			const double Foot = Terrain ? FMath::Max(Terrain->HeightAt(Pole.X, Pole.Y), 0.3) : Ground;
			Moorings->AddClub(B, Ground, FVector(Pole, Foot));
		}
	}
	if (Floating)
	{
		if (!Moorings) Moorings = MakeShared<FMooringScene>();
		Moorings->Docks = Floating;
	}
	if (Moorings)
	{
		SetActorTickInterval(0.f);
		Moorings->BuildFlags(*this);
	}
	// The shore party uses the light ship-watch rig, no boat physics or collision.
	if (Marina.bDockLife && (USailingSettings::Get()->Quality==ESailingQuality::High ||
		USailingSettings::Get()->Quality==ESailingQuality::Ultra))
	{
		USkeletalMesh* Mesh=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Crew/SK_Sailor.SK_Sailor"));
		DockLife::Visit(Marina,Generated,[&](const DockLife::FStation& S)
		{
			using Job=DockLife::EJob;
			const bool Loading=S.Job==Job::Loading, Watching=S.Job==Job::Watch;
			if (!Mesh || DockSailors.Num()>=8 || (!Loading && !Watching && S.Job!=Job::Service)) return;
			FCrewMotionInput In;
			In.Params.Stance=ECrewStance::Stand;
			In.Params.Hike=Watching ? 1.f:0.f;
			In.Seed=S.Seed;
			In.bClips=false;
			In.ToBoat=FTransform::Identity;
			In.Gaze=Watching ? FVector(490,100,140):FVector(93,14,53);
			TMap<FName,FQuat> Joints;
			CrewJointRotations(In.Params,Joints);
			FVector Feet[2][2];
			CrewFootPoints(Mesh,Joints,Feet);
			const double Floor=FMath::Min(FMath::Min(Feet[0][0].Z,Feet[0][1].Z),FMath::Min(Feet[1][0].Z,Feet[1][1].Z));
			const double Scale=0.94+0.023*(S.Seed%5);
			if (!Watching)
			{
				for (int32 H=0; H<(Loading ? 2:1); ++H)
				{
					In.Hands.Mode[H]=FCrewHands::EMode::Reach;
					const FVector Grip=Loading ? FVector(36.,H ? 16.:-16.,98.5) : FVector(38.4,-13.,101.2);
					In.Hands.Target[H]=Grip/Scale+FVector(0,0,Floor);
					In.Hands.Along[H]=FVector::RightVector;
					In.Hands.Grip[H]=0.84f;
				}
			}
			const FVector Offset(Loading ? -1.04 : Watching ? 1.08:-0.854,0,0);
			const FVector Position=S.Centre+FRotator(0,S.Heading,0).RotateVector(Offset);
			const FRotator Facing(0,S.Heading+(Watching ? 76.:0.),0);
			auto* Body=NewObject<USkeletalMeshComponent>(this);
			Body->SetupAttachment(RootComponent);
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Body->SetSkeletalMesh(Mesh);
			Body->SetAnimInstanceClass(UCrewAnimInstance::StaticClass());
			Body->SetComponentTickInterval(1.f/12.f);
			Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Body->SetCullDistance(15500.f);
			Body->RegisterComponent();
			Body->SetWorldTransform(FTransform(Facing,SailingFrame::FromMapCm(GetWorld(),Position*100.)-
				FVector(0,0,Floor*Scale),FVector(Scale)));
			const FCrewOutfit Outfit=SampleCrewOutfit(S.Seed,DockSailors.Num());
			for (const TCHAR* Slot : { TEXT("Jacket"), TEXT("PFD"), TEXT("Trousers"), TEXT("Boots"), TEXT("Skin"), TEXT("Cap"), TEXT("Glasses") })
			{
				const FString Asset=FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_Crew%s.MI_Boat_Crew%s"),Slot,Slot);
				const int32 Index=Body->GetMaterialIndex(Slot);
				if (Index==INDEX_NONE) continue;
				if (auto* Mat=LoadObject<UMaterialInterface>(nullptr,*Asset)) Body->SetMaterial(Index,Mat);
				const bool Vest=FCString::Strcmp(Slot,TEXT("PFD"))==0;
				if (Vest || FCString::Strcmp(Slot,TEXT("Jacket"))==0)
					if (auto* MID=Body->CreateDynamicMaterialInstance(Index)) MID->SetVectorParameterValue(TEXT("Color"),Vest ? Outfit.Vest:Outfit.Polo);
			}
			// Fit the existing webbed vest to the standing sailor's chest rest pose.
			const auto& Ref=Mesh->GetRefSkeleton();
			const int32 Chest=Ref.FindBoneIndex(TEXT("chest"));
			if (Chest!=INDEX_NONE)
			{
				if (auto* Shell=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Crew/Gear/SM_CrewPFD.SM_CrewPFD"),nullptr,LOAD_NoWarn|LOAD_Quiet))
				{
					FTransform Rest=Ref.GetRefBonePose()[Chest];
					for (int32 I=Ref.GetParentIndex(Chest); I!=INDEX_NONE; I=Ref.GetParentIndex(I))
						Rest=Rest*Ref.GetRefBonePose()[I];
					const FTransform Fit(FQuat::Identity,FVector(0.5,0,107),FVector(0.515,0.446,0.39));
					auto* Vest=NewObject<UStaticMeshComponent>(this);
					Vest->SetStaticMesh(Shell);
					Vest->SetupAttachment(Body,TEXT("chest"));
					Vest->SetRelativeTransform(Fit.GetRelativeTransform(Rest));
					Vest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Vest->SetCullDistance(15500.f);
					Vest->RegisterComponent();
					if (auto* MID=Vest->CreateDynamicMaterialInstance(0)) MID->SetVectorParameterValue(TEXT("Color"),Outfit.Vest);
				}
			}
			if (auto* Anim=Cast<UCrewAnimInstance>(Body->GetAnimInstance())) Anim->SetMotionInput(In);
			if (Floating && !S.bRail)
			{
				const int32 Id = Floating->Nearest(FVector2D(S.Centre), true);
				if (Id != INDEX_NONE) Body->AttachToComponent(Floating->Units[Id].Mesh, FAttachmentTransformRules::KeepWorldTransform);
			}
			DockSailors.Add(Body);
		});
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
	const ESailingQuality Tier = USailingSettings::Get()->Quality;
	if (!Terrain || (Tier != ESailingQuality::High && Tier != ESailingQuality::Ultra) || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoShoreDressing"))) return;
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
	// The upper bank grows in clumps. Lower down, broken groups of stones
	// collect along the contour. Keep their roots at pool datum year round.
	const auto& Habitat = Marina.Habitat;
	UMaterialInterface* WetStone = Habitat.Shingle > 0.f ? BankStone() : nullptr;
	const bool bNatural = Habitat.Cuts > 0.f || Habitat.Drift > 0.f || Habitat.Understory > 0.f;
	if (Habitat.Grass > 0.f || Habitat.Stone > 0.f || bNatural)
	{
		for (const FMarinaRamp& Ramp : Marina.Ramps)
		{
			FMarinaLine Strip;
			const FVector2D Head = (Ramp.In + Ramp.Out) * 0.5;
			Strip.Points = { Head, Head + Ramp.Dir * Ramp.Length };
			Clear.Add({ Strip, 0.5 * FMarinaRamp::Width + 1.5 });
		}
		const FBox2D Bounds = Area.ExpandBy(Habitat.Reach - 40.f);
		const double Drop = Terrain->GetLevelBelowPool();
		// Budget whole clumps across the site. Stopping in scan order left a
		// straight strip of bare ground at the north end of a large marina.
		struct FPatch { FVector2D P, Up; uint32 Key; bool bStone; };
		TArray<FPatch> Beds;
		TArray<FPatch> Banks;
		for (int32 I = FMath::FloorToInt(Bounds.Min.X); I < Bounds.Max.X; ++I)
		for (int32 J = FMath::FloorToInt(Bounds.Min.Y); J < Bounds.Max.Y; ++J)
		{
			const uint32 Key = MHash(uint32(I)*73856093u + uint32(J)*19349663u);
			const FVector2D P(I + MRand(Key+1), J + MRand(Key+2));
			const double Z = Terrain->HeightAt(P.X,P.Y) - Drop;
			if (Z < -0.13 || Z > Habitat.BankTop || Blocked(P)) continue;
			const FVector2D Grad(Terrain->HeightAt(P.X+0.5,P.Y)-Terrain->HeightAt(P.X-0.5,P.Y),
				Terrain->HeightAt(P.X,P.Y+0.5)-Terrain->HeightAt(P.X,P.Y-0.5));
			const double Slope = Grad.Size();
			if (Slope < 0.055 || Slope > 1.4) continue;
			const FVector2D Up = Grad/Slope;
			// Require a continuous rise inland and water downhill. A flat
			// lawn, pier deck or detached shallow shoal fails this test.
			const FVector2D Inland = P + Up * 6.0, Seaward = P - Up * 7.0;
			if (Terrain->HeightAt(Inland.X, Inland.Y)-Drop < 0.55 ||
				Terrain->HeightAt(Seaward.X, Seaward.Y)-Drop > 0.06 ||
				(!GridLand(Inland) && !GridLand(P))) continue;
			const float Patch = FMath::PerlinNoise2D(P/6.5);
			if (bNatural && Z > 0.06 && Z < 1.18)
				Banks.Add({P,Up,Key,Slope > 0.14});
			const bool bStone = Z < 0.38 + 0.24*Patch || Slope > 0.65;
			const float Cover = bStone ? Habitat.Stone : Habitat.Grass;
			if (MRand(Key+3) >= Cover * FMath::Clamp(0.84f+1.55f*Patch,0.f,1.f)) continue;
			Beds.Add(FPatch{P, Up, Key, bStone});
		}
		Beds.Sort([](const FPatch& A, const FPatch& B) { return A.Key < B.Key; });
		TMap<FString, float> ScanSize;
		auto Measure = [&](const TCHAR* Name, bool bStone)
		{
			if (const float* Found = ScanSize.Find(Name)) return *Found;
			UStaticMesh* Mesh = Load(Name);
			const FVector Dim = Mesh ? Mesh->GetBoundingBox().GetSize() : FVector(100.);
			const float Meters = FMath::Max(0.05f, 0.01f*float(bStone ? Dim.GetMax() : Dim.Z));
			ScanSize.Add(Name, Meters);
			return Meters;
		};
		TArray<TPair<FVector2D,FVector2D>> LogSpans;
		auto OnLog = [&](FVector2D At, double Gap)
		{
			for (const auto& Span : LogSpans)
				if (Near(At,Span.Key,Span.Value,Gap)) return true;
			return false;
		};
		if (bNatural)
		{
			// Spatially thin a deterministic set, independent of the stone
			// and grass budgets. Never follow drawdown onto the bare lakebed.
			Banks.Sort([](const FPatch& A,const FPatch& B){ return A.Key < B.Key; });
			TArray<FVector2D> Cuts, Logs;
			FBankRelief Relief, Roots;
			auto Ground = [Terrain](FVector2D P){ return Terrain->HeightAt(P.X,P.Y); };
			auto Free = [](const TArray<FVector2D>& Used,FVector2D P,double Gap)
			{
				return !Used.ContainsByPredicate([&](FVector2D Q){return (P-Q).SizeSquared()<Gap*Gap;});
			};
			int32 Plants = 0;
			for (const auto& [P,Up,Key,bSteep] : Banks)
			{
				const FVector2D Along(Up.Y,-Up.X);
				const double H = Ground(P)-Drop;
				const double Width = 1.65+1.75*MRand(Key+431);
				auto ClearSpan = [&](FVector2D Axis,double Length)
				{
					for (int32 J=-3; J<=3; ++J)
					{
						const FVector2D Q = P + Axis*(J*Length/6.);
						if (Blocked(Q) || Blocked(Q-Up*0.7) || Blocked(Q+Up*0.51)) return false;
					}
					return true;
				};
				if (bSteep && H>0.27 && H<0.92 && Cuts.Num()<96 && MRand(Key+432)<Habitat.Cuts &&
					Free(Cuts,P,3.6) && Free(Logs,P,1.65) && ClearSpan(Along,Width))
				{
					FRandomStream Rng(int32(Key ^ 0x717aa8u));
					int32 Tuft = 0;
					auto LipGrass = [&](FVector V)
					{
						const uint32 R = MHash(Key+901+Tuft++);
						if (MRand(R)>Habitat.Understory) return;
						const TCHAR* Name = GrassNames[R%6];
						Put(Name,FVector2D(V),V.Z-0.055,360.f*MRand(R+1),(0.14f+0.20f*MRand(R+2))/Measure(Name,false));
						++Plants;
					};
					Relief.Cut(Roots,P,Up,Width,0.19+0.20*MRand(Key+433),LipGrass,Ground,Rng);
					Cuts.Add(P);
				}
				if (H<0.35 && Logs.Num()<54 && MRand(Key+440)<Habitat.Drift*0.36f &&
					Free(Logs,P,6.8) && Free(Cuts,P,1.65))
				{
					const FVector2D Axis = Along.GetRotated(38.*MRand(Key+441)-19.);
					const double Length = 1.12+1.55*MRand(Key+442);
					const double A = Ground(P-Axis*(0.43*Length)), B = Ground(P+Axis*(0.43*Length));
					const TCHAR* Name = LogNames[Key%2];
					UStaticMesh* Mesh = Load(Name);
					const FVector2D Half = Axis*(Length*0.5);
					bool bRock = false;
					for (const TCHAR* Rock : RockNames)
						if (const auto* Group = X.Find(Rock))
							for (const FTransform& Existing : *Group)
								if (Near(FVector2D(Existing.GetLocation())*0.01,P-Half,P+Half,0.43)) bRock=true;
					if (!bRock && Mesh && FMath::Abs(A-B)<0.38 && FMath::Abs(0.5*(A+B)-Ground(P))<0.10 && ClearSpan(Axis,Length))
					{
						// Rotate the longest scan axis onto the strand line.
						const FVector Size = Mesh->GetBoundingBox().GetSize();
						const FVector Long = Size.Z>FMath::Max(Size.X,Size.Y) ? FVector::UpVector :
							(Size.X>Size.Y ? FVector::ForwardVector : FVector::RightVector);
						const FVector Direction(Axis*(0.86*Length),B-A);
						const FQuat Turn = FQuat::FindBetweenNormals(Long,Direction.GetSafeNormal());
						const double D = Length*(0.085+0.04*MRand(Key+443));
						const FVector Span = FVector(D)+(Length-D)*Long;
						X.FindOrAdd(Name).Add(BedStone(Mesh,FVector(P,Ground(P)+0.22*D),Turn.Rotator(),Span));
						Logs.Add(P);
						LogSpans.Emplace(P-Half,P+Half);
					}
				}
				if (H<0.34 || Plants>=3500 || MRand(Key+450)>Habitat.Understory*0.57f) continue;
				const bool bFronds = FMath::PerlinNoise2D(P/4.) > -0.03f;
				for (int32 K=0; K<7; ++K)
				{
					const uint32 R = MHash(Key+471+K);
					const FVector2D Q = P+Along*(1.65*MRand(R)-0.825)+Up*(0.72*MRand(R+1)-0.26);
					const double Z = Ground(Q);
					if (Z-Drop<0.25 || Z-Drop>Habitat.BankTop || Blocked(Q)) continue;
					const bool bFern = bFronds && K<2;
					const TCHAR* Name = bFern ? FernNames[R%4] : GrassNames[3+R%6];
					const float Height = (bFern ? 0.28f : 0.17f) + 0.34f*MRand(R+2);
					Put(Name,Q,Z-0.048,MRand(R+3)*360.f,Height/Measure(Name,false));
					++Plants;
				}
			}
			if (!Relief.V.IsEmpty())
			{
				UMaterialInterface* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Materials/M_Ground.M_Ground"));
				UMaterialInterface* Bark = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/World/M_TreeBark.M_TreeBark"));
				if (Soil && Bark)
				{
					UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
					Mesh->SetMobility(EComponentMobility::Static);
					Mesh->SetupAttachment(RootComponent);
					Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Mesh->SetMaterial(0,Soil);
					Mesh->SetMaterial(1,Bark);
					Mesh->CreateMeshSection(0,Relief.V,Relief.Indices,Relief.N,Relief.UV,Relief.C,{},false);
					Mesh->CreateMeshSection(1,Roots.V,Roots.Indices,Roots.N,Roots.UV,Roots.C,Roots.Tangents,false);
					Mesh->RegisterComponent();
					Tiled.Add(Mesh);
				}
			}
			SAIL_LOG(Display,TEXT("Natural bank: %d cuts, %d logs, %d plants"),Cuts.Num(),Logs.Num(),Plants);
		}
		int32 Count = 0;
		for (int32 N = 0; N < FMath::Min(1200, Beds.Num()); ++N)
		{
			const auto& [P, Up, Key, bStone] = Beds[N];
			const FVector2D Along(-Up.Y,Up.X);
			// Nest fines around the heavier stones and short tufts at the
			// edge of grass patches. Independent keys preserve the large clumps.
			if (MRand(Key+411) < Habitat.Shingle)
			{
				const int32 Kind = Key % 6;
				const TCHAR* Name = RockNames[2+Kind];
				UStaticMesh* Scan = Load(Name);
				for (int32 K = 0; Scan && K < 14; ++K)
				{
					const uint32 R = MHash(Key+827+K);
					const FVector2D At = P + Along*((MRand(R)-0.5)*1.85) + Up*((MRand(R+1)-0.67)*1.05);
					const double Z = Terrain->HeightAt(At.X,At.Y);
					const double H = Z - Drop;
					if (H < -0.07 || H > Habitat.BankTop || Blocked(At)) continue;
					const float S = 0.065f + 0.25f*FMath::Square(MRand(R+2));
					if (H > 0.42 && !bStone && K%3 == 0)
					{
						const TCHAR* Tuft = GrassNames[R%6];
						Put(Tuft, At, Z-0.035, MRand(R+3)*360.f, (0.10f+S)/Measure(Tuft,false));
					}
					else if (H < 0.81 && !OnLog(At,0.12+0.45*S))
					{
						const FRotator Tilt(32.*MRand(R+4)-16.,360.*MRand(R+5),30.*MRand(R+6)-15.);
						X.FindOrAdd(Name).Add(BedStone(Scan, FVector(At.X,At.Y,Z), Tilt, FVector(S,S*0.78,S*0.59)));
					}
					else continue;
					++Count;
				}
			}
			for (int32 K = 0; K < (bStone ? 7 : 9); ++K)
			{
				const uint32 R = MHash(Key+17*K);
				const FVector2D At = P + Along*((MRand(R)-0.5)*2.4) + Up*((MRand(R+1)-0.5)*0.9);
				const double Ground = Terrain->HeightAt(At.X,At.Y);
				const double H = Ground-Drop;
				if (H < (bStone ? -0.15 : 0.17) || H > Habitat.BankTop || Blocked(At)) continue;
				const float Size = MRand(R+2);
				const float Angle = MRand(R+3)*360.f;
				if (bStone)
				{
					const TCHAR* Name = RockNames[2 + R%6];
					const float Width = 0.13f + 0.64f*Size*Size;
					if (OnLog(At,0.14+0.5*Width)) continue;
					Put(Name, At, Ground-0.15*Width, Angle, Width/Measure(Name,true), 18.f*MRand(R+4)-9.f);
				}
				else
				{
					const TCHAR* Name = GrassNames[R%9];
					const float Height = 0.19f + 0.43f*Size;
					Put(Name, At, Ground-0.065, Angle, Height/Measure(Name,false));
				}
				++Count;
			}
		}
		SAIL_LOG(Display, TEXT("Shore habitat: %d extra bank instances"), Count);
	}
	// The lawn by the clubhouse: three picnic tables toward the water and benches along the walkway's landward side.
	for (const FMarinaBuilding& B : Marina.Buildings)
	{
		if (B.Kind != TEXT("clubhouse")) continue;
		for (int32 K = 0; K < 3; ++K)
		{
			const FVector2D Offset = Marina.bClubDetails ? FVector2D(B.Size.X*0.5+6.4+0.45*(K%2), -10.+3.65*K)
				: FVector2D(0.5 * B.Size.X + 6.0 + 3.5 * K, -4.0 + 4.0 * K);
			const FVector2D P = B.Center + Offset.GetRotated(B.HeadingDeg);
			if (!Blocked(P)) Put(TEXT("SM_Shore_WoodenPicnicTable"), P, Terrain->HeightAt(P.X, P.Y), B.HeadingDeg + 10.f * K, 1.f);
		}
		if (Marina.bClubGrounds)
		{
			ClubGrounds::Borders(B,[&](FVector2D A,FVector2D End)
			{
				const int32 Count=FMath::CeilToInt((End-A).Size()/0.24);
				for (int32 J=0; J<Count; ++J)
				{
					const uint32 R=MHash(347u*(J+1));
					const auto Q=FMath::Lerp(A,End,(J+0.5)/Count) +
						(End-A).GetSafeNormal().GetRotated(90.)*(J%2 ? 0.16 : -0.16);
					const TCHAR* Name=J%3 ? FernNames[R%4] : GrassNames[R%9];
					if (UStaticMesh* Plant=Load(Name))
						Put(Name,Q,Terrain->HeightAt(Q.X,Q.Y)+0.185,360.f*MRand(R),
							(0.45+0.36*MRand(R+1))/FMath::Max(0.05f,float(Plant->GetBoundingBox().GetSize().Z*0.01)));
				}
			});
		}
		if (Marina.bClubDetails)
		{
			// Two staggered rows of groundcover, with gaps at doors and stairs.
			ClubDetails::Beds(B,[&](FVector2D A,FVector2D End)
			{
				const int32 N = FMath::CeilToInt((End-A).Size()/0.36);
				for (int32 J=0; J<N; ++J)
				{
					const uint32 R = MHash(uint32(J+1)*239u);
					const FVector2D P = FMath::Lerp(A,End,(J+0.5)/N) +
						(End-A).GetSafeNormal().GetRotated(90.)*(0.44*MRand(R)-0.22);
					const TCHAR* Name = J%3==0 ? FernNames[R%4] : GrassNames[R%9];
					if (UStaticMesh* Plant = Load(Name))
					{
						const float Height = 0.34f+0.43f*MRand(R+1);
						Put(Name,P,Terrain->HeightAt(P.X,P.Y)+0.06,360.f*MRand(R+2),
							Height/FMath::Max(0.05f,float(Plant->GetBoundingBox().GetSize().Z*0.01)));
					}
				}
			});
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
		if (WetStone && KV.Key.Contains(TEXT("RockMossSet01"))) C->SetMaterial(0, WetStone);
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
			// The 120 mm guide plate seats under the deck brackets.
			Add(EDockKit::Hoop, P, Deck - (Marina.bDockConstruction ? 0.064f : 0.06f), Left * Side);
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
		const float Plate = Marina.bDockConstruction ? 0.006f : 0.f;
		for (const float T : { 0.45f, 0.95f })
		{
			Add(EDockKit::Cleat, FMath::Lerp(Slip.FingerA, Slip.FingerB, T), Deck - 0.02f + Plate, Out2);
		}
		// Fenders and dock lines pass: two cleats on the row's edge ahead of each berth for her bow lines, 0.9 m either side
		// of her centreline and 0.15 m in from the edge, along the row (build_berthed.py makes the dress's bow lines fast
		// on them; RowCleatPoints).
		for (const FVector2D& C : RowCleatPoints(Slip, R)) Add(EDockKit::Cleat, C, Marina.bDockConstruction ? Deck + Plate : Deck - 0.02f, Along);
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
	// Sample both shoulders where the approaches cross a sloping lawn.
	auto Walk = [&](const FVector2D& A, const FVector2D& Bp, float W)
	{
		const double Len = FVector2D::Distance(A, Bp);
		const FVector2D D = (Bp - A) / FMath::Max(Len, 1e-3), S(-D.Y, D.X);
		const int32 N = FMath::Max(1, FMath::CeilToInt32(Len / (Marina.bClubGrounds ? 0.9 : 2.0)));
		auto WalkHeight = [&](FVector2D Q)
		{
			if (!Marina.bClubGrounds) return GZ(Q)+0.04f;
			const FVector2D Shoulder=S*(0.5*W);
			return FMath::Max3(GZ(Q),GZ(Q+Shoulder),GZ(Q-Shoulder))+0.087f;
		};
		for (int32 I = 0; I < N; ++I)
		{
			const double T0 = Len * I / N, T1 = Len * (I + 1) / N;
			const FVector2D P0 = A + D * T0, P1 = A + D * T1;
			const float Z0 = WalkHeight(P0), Z1 = WalkHeight(P1);
			if (Marina.bClubDetails)
			{
				for (double Side : {-1.,1.})
				{
					const FVector A1=At(P0+S*(Side*0.5*W),Z0), B1=At(P1+S*(Side*0.5*W),Z1);
					const FVector Down(0,0,0.32);
					const FVector U=Side>0 ? B1:A1, V=Side>0 ? A1:B1;
					G[EKitLook::Concrete].Quad(U,V,V-Down,U-Down,{0,0},{2,0},{2,0.32},{0,0.32});
				}
			}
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
	PadTop += Marina.bClubGrounds ? 0.105f : 0.05f;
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

	// Follow the four Box side UVs (metres from a corner). Leave the glass
	// in M_WorldSurface so its warm night lighting still works.
	auto Casements = [&](bool bLong, double Sign, double DoorX, double DoorHalf)
	{
		const double Half = bLong ? HX : HY;
		const double U = bLong ? Sign : -Sign;
		auto Rail = [&](double T, double Width, double Depth, double Z, double Height, EKitLook Finish)
		{
			const double O = Sign * ((bLong ? HY : HX) + Depth * 0.5 - 0.008);
			const FVector2D Center = bLong ? L(T,O) : L(O,T);
			G[Finish].Box(At(Center, Floor + Z), FVector(Width,Depth,Height)*0.5,
				B.HeadingDeg + (bLong ? 0.f : 90.f), true);
		};
		if (B.Height < 2.55f) return;
		for (double D = 1.2; D + 0.69 < 2*Half; D += 2.4)
		{
			const double T = U * (D - Half);
			if (DoorHalf > 0 && FMath::Abs(T - DoorX) < DoorHalf + 0.83) continue;
			if (Marina.bClubDetails)
				ClubDetails::Window(B,G,Floor,bLong,Sign,T,Half,
					(!bLong || Sign<0 || FMath::Abs(T)>9.8) && (DoorHalf<=0 || FMath::Abs(T-DoorX)>DoorHalf+1.1));
			for (double S : {-1.,1.}) Rail(T + S*0.625,0.085,0.085,1.6,1.43,EKitLook::Trim);
			Rail(T,1.47,0.18,0.86,0.10,EKitLook::Trim);
			Rail(T,1.42,0.13,2.35,0.115,EKitLook::Trim);
			Rail(T,0.044,0.052,1.6,1.4,EKitLook::Steel);
			Rail(T,1.18,0.048,1.92,0.045,EKitLook::Steel);
		}
		for (double S : {-1.,1.}) Rail(S*(Half-0.075),0.15,0.07,B.Height*0.5,B.Height,EKitLook::Trim);
	};
	Casements(true,1,-7,0.9);
	Casements(true,-1,-11,0.5);
	Casements(false,1,0,0.5);
	Casements(false,-1,0,0);
	// Spindles stop at the stair opening. A supporting beam behind the
	// outer fascia connects the columns to the sloping porch roof.
	const double Front = HY + PD - 0.15;
	G[EKitLook::Trim].Span(L(-PX,Front),L(PX,Front),0.19f,Floor+PostH-0.29f,Floor+PostH-0.07f,true);
	auto Spindles = [&](FVector2D A, FVector2D End)
	{
		const int32 N = FMath::CeilToInt32(FVector2D::Distance(A,End)/0.16);
		for (int32 I=1; I<N; ++I)
			G[EKitLook::Trim].Box(At(FMath::Lerp(A,End,double(I)/N),Floor+0.53),
				FVector(0.021,0.021,0.38),B.HeadingDeg);
	};
	Spindles(L(-PX+0.15,Front),L(-8,Front));
	Spindles(L(-6,Front),L(PX-0.15,Front));
	for (double X : {-8.,-6.})
		G[EKitLook::Trim].Box(At(L(X,Front),Floor+0.52),FVector(0.065,0.065,0.52),B.HeadingDeg);
	for (double S : {-1.,1.})
	{
		const double X = S*(PX-0.15);
		G[EKitLook::Trim].Span(L(X,HY),L(X,Front),0.05f,Floor+0.12f,Floor+0.16f);
		Spindles(L(X,HY),L(X,Front));
		for (double Side : {-1.,1.})
		{
			const FVector2D Drain = L(S*(HX-0.24),Side*(HY+0.07));
			G[EKitLook::Trim].Cylinder(At(Drain,Floor),0.064f,B.Height,12);
			for (double Z : {0.45,2.65}) G[EKitLook::Steel].Cylinder(At(Drain,Floor+Z),0.071f,0.04f,12);
		}
	}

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
	if (Marina.bClubGrounds)
		ClubGrounds::Furnish(B,G,GZ,LotX1-StallD*0.5,LotY0,StallW);
	const float Paving = Marina.bClubGrounds ? 0.08f : 0.03f;
	for (int32 I = 0; I < Stalls; ++I)
	{
		const float Y0 = LotY0 + I * StallW, Y1 = Y0 + StallW;
		if (Marina.bClubGrounds)
		{
			const auto A=L(LotX0,Y0), D=L(LotX0,Y1);
			const FVector U=At(A,GZ(A)+Paving), V=At(D,GZ(D)+Paving), Down(0,0,0.3);
			G[EKitLook::Asphalt].Quad(V,U,U-Down,V-Down,{0,0},{StallW,0},{StallW,0.3},{0,0.3});
		}
		for (const TPair<float, float>& Xs : { TPair<float, float>(LotX0, LotX0 + Aisle), TPair<float, float>(LotX0 + Aisle, LotX1) })
		{
			const FVector2D A = L(Xs.Key, Y0), Bq = L(Xs.Key, Y1), Cq = L(Xs.Value, Y1), D = L(Xs.Value, Y0);
			G[EKitLook::Asphalt].Quad(At(A, GZ(A) + Paving), At(Bq, GZ(Bq) + Paving), At(Cq, GZ(Cq) + Paving), At(D, GZ(D) + Paving),
				{ Xs.Key, Y0 }, { Xs.Key, Y1 }, { Xs.Value, Y1 }, { Xs.Value, Y0 });
		}
	}
	for (int32 I = 0; I <= Stalls; ++I)
	{
		const float Y = LotY0 + I * StallW;
		const FVector2D A = L(LotX0 + Aisle + 0.3f, Y - 0.05f), Bq = L(LotX0 + Aisle + 0.3f, Y + 0.05f), Cq = L(LotX1 - 0.4f, Y + 0.05f), D = L(LotX1 - 0.4f, Y - 0.05f);
		const float Stripe = Marina.bClubGrounds ? Paving + 0.028f : 0.045f;
		G[EKitLook::White].Quad(At(A, GZ(A) + Stripe), At(Bq, GZ(Bq) + Stripe), At(Cq, GZ(Cq) + Stripe), At(D, GZ(D) + Stripe), { 0.f, 0.f }, { 0.f, 0.1f }, { 5.f, 0.1f }, { 5.f, 0.f });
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

namespace
{
	// All dimensions here are metres. Keep the bearing surface at the original dock height.
	void PlankDeck(FKitGeometry& G, FVector2D A, FVector2D B, double Width, double Low, double High, double Id)
	{
		const double Length = (B - A).Size();
		if (Length < 0.025 || Width < 0.04) return;
		const FVector2D Axis = (B - A) / Length, Across(-Axis.Y, Axis.X);
		const int32 Count = FMath::Max(1, FMath::RoundToInt(Length / 0.15));
		const double Pitch = Length / Count, Half = Width * 0.5;
		const double Seat = High - 0.038;
		FKitSection& Wood = G[EKitLook::Pilings];
		FKitSection& Face = G[EKitLook::Decking];

		// Place the stringers under the two outer screw rows and at most 400 mm apart.
		const double Inset = FMath::Min(0.075, Width * 0.2);
		const int32 Bays = FMath::Max(1, FMath::CeilToInt((Width - Inset * 2) / 0.4));
		for (int32 J = 0; J <= Bays; ++J)
		{
			const FVector2D Offset = Across * FMath::Lerp(Inset - Half, Half - Inset, double(J) / Bays);
			Wood.Span(A + Offset, B + Offset, 0.065f, Low, Seat, true);
		}

		// Clockwise rings. The shader samples a single board interior per face, independent of pitch.
		Face.Tag = FVector2D(Width, -1.0 - Id);
		for (int32 I = 0; I < Count; ++I)
		{
			const double Start = I * Pitch + 0.004, End = (I + 1) * Pitch - 0.004;
			const double Ease = 0.0035;
			auto Point = [&](int32 K, double In, double Z)
			{
				const double X = K < 2 ? Start + In : End - In;
				const double Y = K == 0 || K == 3 ? In - Half : Half - In;
				return FVector(A + Axis * X + Across * Y, Z);
			};
			FVector Top[4], Edge[4], Foot[4];
			for (int32 K = 0; K < 4; ++K)
			{
				Top[K] = Point(K, Ease, High);
				Edge[K] = Point(K, 0., High - Ease);
				Foot[K] = Point(K, 0., Seat);
			}
			const double V = I * 0.15;
			Face.Quad(Top[0], Top[1], Top[2], Top[3], {Ease,V+0.006}, {Width-Ease,V+0.006},
				{Width-Ease,V+0.131}, {Ease,V+0.131});
			for (int32 K = 0; K < 4; ++K)
			{
				const int32 J = (K+1) % 4;
				const double Run = K % 2 ? End - Start : Width;
				// End cuts carry a separate grain projection. Long sides use the beam material.
				Wood.Tag = FVector2D(K % 2 ? -1. : -2., (I + int32(Id)) % 1024);
				Wood.Quad(Foot[K], Foot[J], Edge[J], Edge[K], {0,0}, {Run,0}, {Run,0.0345}, {0,0.0345});
				Wood.Quad(Edge[K], Edge[J], Top[J], Top[K], {0,0.0345}, {Run,0.0345}, {Run-Ease,0.0395}, {Ease,0.0395});
			}
			Wood.Tag = FVector2D::ZeroVector;
			Wood.Quad(Foot[3], Foot[2], Foot[1], Foot[0], {0,0}, {Width,0}, {Width,End-Start}, {0,End-Start});
		}
		Face.Tag = FVector2D::ZeroVector;
	}

	// A galvanised backing plate with four washer seats and raised hex heads.
	void DockPlate(FKitGeometry& G, FVector2D P, FVector2D Axis, double Z, double Length, double Width)
	{
		const FVector2D Left(-Axis.Y, Axis.X);
		FKitSection& Steel = G[EKitLook::Steel];
		// Offset the steel UVs per mounting so adjacent plates do not repeat the same rust spots.
		const int32 First = Steel.UV.Num();
		Steel.Span(P - Axis * (Length * 0.5), P + Axis * (Length * 0.5), Width, Z, Z + 0.006);
		const FVector2D WeatherOffset(FMath::Fmod(P.X, 4.), FMath::Fmod(P.Y, 4.));
		for (int32 I = First; I < Steel.UV.Num(); ++I) Steel.UV[I] += WeatherOffset;
		for (double X : {-1., 1.})
		for (double Y : {-1., 1.})
		{
			const FVector2D C = P + Axis * (X * (Length * 0.5 - 0.023)) + Left * (Y * (Width * 0.5 - 0.022));
			for (int32 Layer = 0; Layer < 2; ++Layer)
			{
				const double R = Layer ? 0.009 : 0.014;
				const double Base = Z + (Layer ? 0.009 : 0.006), Height = Layer ? 0.007 : 0.003;
				const int32 Sides = Layer ? 6 : 10;
				FKitSection& Finish = Layer ? G[EKitLook::Metal] : Steel;
				Finish.Cylinder(FVector(C,Base), R, Height, Sides);
				const FVector Centre(C, Base + Height);
				auto Rim = [&](int32 K)
				{
					const double Angle = 2. * UE_DOUBLE_PI * K / Sides;
					return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R;
				};
				for (int32 K = 0; K < Sides; ++K)
				{
					const FVector2D U = Rim(K), V = Rim(K+1);
					Finish.Tri(Centre, Centre + FVector(U,0.), Centre + FVector(V,0.), {0,0}, U, V);
				}
			}
		}
	}
}

void AMarinaActor::BuildGeometry(const FMarina& Marina, const FLakeTerrain* Terrain, TFunctionRef<bool(const FString&)> Generated, FKitGeometry& G,
	bool bDockKitMeshes, FDockMotion* Floating)
{
	FKitGeometry* Surface = &G;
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
	// UV1 stores dimensions in metres and a stable timber ID, constant across tile boundaries.
	auto TimberId = [](const FVector2D& P)
	{
		const int32 X = FMath::RoundToInt(P.X * 100.), Y = FMath::RoundToInt(P.Y * 100.);
		return double(HashCombine(GetTypeHash(X), GetTypeHash(Y)) % 1024);
	};
	auto DeckSpan = [&](const FVector2D& A, const FVector2D& B, float Width, float Low, float High, bool Bottom = false)
	{
		if (Marina.bDockConstruction)
		{
			PlankDeck(*Surface, A, B, Width, Low, High, TimberId(A));
			return;
		}
		FKitSection& Boards = (*Surface)[EKitLook::Decking];
		if (Marina.bDockSurfaces) Boards.Tag = FVector2D(Width, TimberId(A));
		Boards.Span(A, B, Width, Low, High, Bottom);
		Boards.Tag = FVector2D::ZeroVector;
	};
	auto Shaft = [&](const FVector2D& P, float Radius, float Top)
	{
		FKitSection& Wood = G[EKitLook::Pilings];
		if (Marina.bDockSurfaces) Wood.Tag = FVector2D(Radius, TimberId(P));
		Wood.Cylinder(FVector(P.X, P.Y, -3.f), Radius, 3.f + Top, 16);
		Wood.Tag = FVector2D::ZeroVector;
	};
	// Galvanised anti-split straps below the cap.
	auto TimberPile = [&](const FVector2D& P, float Radius, float Top)
	{
		Shaft(P, Radius, Top);
		for (float Below : {0.095f,0.34f})
			G[EKitLook::Steel].Cylinder(FVector(P.X,P.Y,Top-Below), Radius+0.009f, 0.043f, 16);
	};
	// Black rub strip along a floating deck's edge.
	auto RubStrips = [&](const FVector2D& A, const FVector2D& B, float Width, float Top)
	{
		const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector2D O = Left * (S * (0.5 * Width + 0.03));
			const float Rail = Top - (Marina.bDockConstruction ? 0.046f : 0.02f);
			(*Surface)[EKitLook::Floats].Span(A + O, B + O, 0.06f, Top - 0.16f, Rail);
			// Weathered timber waler and the retaining lip above the rubber.
			const FVector2D W = Left * (S * (0.5 * Width - 0.015));
			(*Surface)[EKitLook::Pilings].Span(A+W,B+W,0.108f,Top-0.245f,Top-0.16f,true);
			if (Marina.bDockConstruction)
			{
				// The cap sits below the plank ends. Splice straps wrap over the rubber at module joints.
				(*Surface)[EKitLook::Steel].Span(A+O, B+O, 0.06f, Rail, Rail+0.009f);
				const double Length = (B - A).Size();
				for (double D = 0.; D < Length; D += 6.)
				{
					const FVector2D Centre = A + Dir * FMath::Max(0.09, D) + O;
					const FVector2D Face = Centre + Left * (0.033 * S);
					(*Surface)[EKitLook::Steel].Span(Face - Dir*0.045, Face + Dir*0.045, 0.007f, Top-0.19f, Rail+0.013f);
					(*Surface)[EKitLook::Steel].Span(Centre - Dir*0.045, Centre + Dir*0.045, 0.06f, Rail+0.009f, Rail+0.013f);
				}
			}
			else (*Surface)[EKitLook::Trim].Span(A+O,B+O,0.052f,Top-0.02f,Top+0.008f);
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
			if (Floating)
			{
				Surface = &Floating->Add(FIntPoint(RI, int32(S0 / 6.f)), A + Dir*S0, A + Dir*S1);
				RubStrips(A + Dir*S0, A + Dir*S1, R.Width, Deck);
			}
			DeckSpan(A + Dir * (S0 + 0.015f), A + Dir * (S1 - 0.015f), R.Width, Deck - 0.12f, Deck);
		}
		for (float F0 = 0.3f; !bDockKitMeshes && F0 + 0.5f < Length - 0.3f; F0 += 2.65f)
		{
			const float F1 = FMath::Min(F0 + 2.4f, Length - 0.3f);
			G[EKitLook::Floats].Span(A + Dir * F0, A + Dir * F1, R.Width * 0.85f, -0.35f, Deck - 0.12f);
		}
		Surface = &G;
		if (!Floating) RubStrips(A, B, R.Width, Deck);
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
			TimberPile(P,0.17f,1.9f);
			if (Floating) Surface = &Floating->RowAt(Edge);
			if (Marina.bDockConstruction)
			{
				const FVector2D In = (Edge - P).GetSafeNormal();
				for (double S : {-1., 1.})
				{
					const FVector2D Mount = Edge + Dir * (S * 0.17);
					DockPlate(*Surface, Mount + In * 0.082, In, Deck, 0.176, 0.106);
					(*Surface)[EKitLook::Steel].Span(Mount - In * 0.012, Mount, 0.106f, Deck-0.124f, Deck+0.006f);
				}
			}
			if (!bDockKitMeshes)
			{
				PilingCap(P, 0.17f, 1.9f);
				PilingHoop(P, 0.17f, Edge);
			}
		}
		for (float X = 4.0f; X < Length; X += 16.f)
		{
			const FVector2D P = A + Dir * X;
			if (Floating) Surface = &Floating->RowAt(P);
			(*Surface)[EKitLook::Lamp].Box(FVector(P.X, P.Y, Deck + 0.5f), FVector(0.06f, 0.06f, 0.5f), 0.f);
			(*Surface)[EKitLook::LampGlow].Box(FVector(P.X, P.Y, Deck + 1.05f), FVector(0.12f, 0.12f, 0.06f), 0.f);
			G.Lights.Add({ FVector(P.X, P.Y, Deck + 1.0f), 1 });
		}
	}
	for (const FMarinaSlip& Slip : Marina.Slips)
	{
		const FMarinaRow& R = Marina.Rows[Slip.Row];
		if (!Generated(R.Id)) continue;
		const FVector2D Out = (Slip.FingerB - Slip.FingerA).GetSafeNormal();
		const FVector2D Along(Out.Y, -Out.X);
		if (Floating)
		{
			const int32 Parent = Floating->Nearest(Slip.FingerA, true);
			const int32 Index = int32(&Slip - Marina.Slips.GetData());
			Surface = &Floating->Add(FIntPoint(-1, Index), Slip.FingerA, Slip.FingerB, Parent);
		}
		DeckSpan(Slip.FingerA, Slip.FingerB, 0.6f, Deck - 0.1f, Deck - 0.02f);
		if (!bDockKitMeshes) G[EKitLook::Floats].Span(Slip.FingerA + Out * 0.2, Slip.FingerB, 0.45f, -0.3f, Deck - 0.1f);
		RubStrips(Slip.FingerA + Out * 0.1, Slip.FingerB, 0.6f, Deck - 0.02f);
		if (Marina.bDockConstruction)
		{
			const double Top = Deck - 0.02;
			for (float T : {0.45f, 0.95f})
				DockPlate(*Surface, FMath::Lerp(Slip.FingerA, Slip.FingerB, T), Out, Top, 0.21, 0.103);
			for (const FVector2D& P : RowCleatPoints(Slip, R))
				DockPlate(Floating ? Floating->RowAt(P) : G, P, Along, Deck, 0.21, 0.103);
			// Angle brackets tie the fascia to the outside stringers.
			for (double S : {-1., 1.})
			{
				const FVector2D Corner = Slip.FingerB + Along * (S * 0.225);
				DockPlate(*Surface, Corner - Out * 0.089, Out, Top, 0.178, 0.11);
				(*Surface)[EKitLook::Steel].Span(Corner, Corner + Out*0.006, 0.11f, float(Top-0.15f), float(Top+0.006f));
			}
		}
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
		TimberPile(Tip,0.15f,1.5f);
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
	Surface = &G;
	// Walkways and fixed piers on pilings.
	auto Fixed = [&](const FMarinaLine& L)
	{
		if (!Generated(L.Id)) return;
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D A = L.Points[I - 1], B = L.Points[I];
			DeckSpan(A, B, L.Width, L.Height - 0.15f, L.Height, true);
			const FVector2D Dir = (B - A).GetSafeNormal(), Left(-Dir.Y, Dir.X);
			const float Len = float(FVector2D::Distance(A, B));
			for (float X = 0.f; X <= Len; X += 4.f)
			{
				for (const double Side : { -1.0, 1.0 })
				{
					const FVector2D P = A + Dir * X + Left * (Side * (0.5 * L.Width - 0.12));
					Shaft(P, 0.13f, L.Height);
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
					G[EKitLook::Steel].Box(FVector(P.X,P.Y,L.Height+0.065),FVector(0.054,0.054,0.065),0.f);
				};
				for (float X = 0.f; X <= Len; X += 2.f)
				{
					bool bIn = false;
					for (const TPair<double, double>& Rn : RunsHere) bIn |= X >= Rn.Key - 1e-3 && X <= Rn.Value + 1e-3;
					if (bIn) Post(X);
				}
				for (const TPair<double, double>& Rn : RunsHere)
				{
					const FVector2D Offset = Left * (Side * (0.5 * L.Width - 0.05));
					for (float H : {0.34f,0.65f})
						G[EKitLook::Metal].Span(A+Dir*Rn.Key+Offset,A+Dir*Rn.Value+Offset,0.016f,L.Height+H,L.Height+H+0.016f);
					if (Rn.Key > 1e-3) Post(Rn.Key);
					if (Rn.Value < Len - 1e-3) Post(Rn.Value);
					G[EKitLook::Trim].Span(A + Dir * Rn.Key + Left * (Side * (0.5 * L.Width - 0.05)), A + Dir * Rn.Value + Left * (Side * (0.5 * L.Width - 0.05)), 0.08f, L.Height + 0.95f, L.Height + 1.05f);
				}
			}
		}
	};
	for (const FMarinaLine& L : Marina.Walkways) Fixed(L);
	for (const FMarinaLine& L : Marina.Piers) Fixed(L);
	DockLife::Visit(Marina,Generated,[&](const DockLife::FStation& S){DockLife::Dress(S, Floating && !S.bRail ? Floating->RowAt(FVector2D(S.Centre)) : G);});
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
			if (Marina.bClubDetails) ClubDetails::Pool(B,G,Ground);
			else G[EKitLook::PoolWater].Box(C + FVector(0, 0, 0.12f), FVector(0.5f * B.Size.X, 0.5f * B.Size.Y, 0.06f), B.HeadingDeg);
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
		// The legacy siding paints its own windows across the door openings.
		const bool bFinishedClub = Marina.bClubDetails && B.Kind == TEXT("clubhouse");
		FKitSection& Cladding = G[bFinishedClub ? EKitLook::HouseWall : EKitLook::Siding];
		if (bFinishedClub)
		{
			Cladding.Paint = FColor(231,224,204,1);
			Cladding.Tag = FVector2D(-1.,0.42);
		}
		Cladding.Box(C + FVector(0, 0, 0.2f + 0.5f * H), FVector(HX, HY, 0.5f * H), B.HeadingDeg);
		// Hip roof: eaves overhang 0.7 m, the ridge along the long side.
		const float O = 0.7f, Z0 = Ground + 0.2f + H, Z1 = Z0 + B.Roof;
		auto P = [&](float X, float Y, float Z) { return FVector(B.Center.X, B.Center.Y, 0.f) + Rot.RotateVector(FVector(X, Y, 0.f)) + FVector(0, 0, Z); };
		const float RX = FMath::Max(HX - HY, 0.5f);
		const FVector E00 = P(-HX - O, -HY - O, Z0), E10 = P(HX + O, -HY - O, Z0), E11 = P(HX + O, HY + O, Z0), E01 = P(-HX - O, HY + O, Z0);
		const FVector R0 = P(-RX, 0.f, Z1), R1 = P(RX, 0.f, Z1);
		const float Slope = FMath::Sqrt(FMath::Square(HY + O) + FMath::Square(B.Roof));
		FKitSection& Cover = G[Marina.bClubDetails ? EKitLook::HouseRoof : EKitLook::Roof];
		if (Marina.bClubDetails) Cover.Paint = FColor(67,89,100,2);
		Cover.Quad(E00, R0, R1, E10, { 0, 0 }, { HX + O - RX, Slope }, { HX + O + RX, Slope }, { 2 * (HX + O), 0 });
		Cover.Quad(E11, R1, R0, E01, { 0, 0 }, { HX + O - RX, Slope }, { HX + O + RX, Slope }, { 2 * (HX + O), 0 });
		Cover.Quad(E01, R0, R0, E00, { 0, 0 }, { HY + O, Slope }, { HY + O, Slope }, { 2 * (HY + O), 0 });
		Cover.Quad(E10, R1, R1, E11, { 0, 0 }, { HY + O, Slope }, { HY + O, Slope }, { 2 * (HY + O), 0 });
		// Floodlights at the eaves' corners.
		for (const FVector& E : { E00, E10, E11, E01 }) G.Lights.Add({ FVector(E.X, E.Y, Z0 - 0.4f), 2 });
		// Fascia under the eaves.
		G[EKitLook::Trim].Span(FVector2D(E00), FVector2D(E10), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E10), FVector2D(E11), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E11), FVector2D(E01), 0.06f, Z0 - 0.25f, Z0);
		G[EKitLook::Trim].Span(FVector2D(E01), FVector2D(E00), 0.06f, Z0 - 0.25f, Z0);
		if (B.Kind == TEXT("clubhouse")) BuildClubGrounds(B, Ground, Terrain, Marina, G);
		if (bFinishedClub) ClubDetails::Finish(B,G,Ground,Terrain);
	}

}
