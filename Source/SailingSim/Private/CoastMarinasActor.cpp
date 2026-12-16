#include "CoastMarinasActor.h"
#include "SailingSim.h"
#include "SailingFrame.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "LakeData.h"
#include "MarinaActor.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "WorldKit.h"
#include "Components/InstancedStaticMeshComponent.h"

ACoastMarinasActor::ACoastMarinasActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 2.f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ACoastMarinasActor::PlaceBoats(const FLakeData& Lake, TArray<FBerthedBoat>& Out)
{
	using namespace Sailing;
	// Lengths overall of the berthed models (FBoatConfig::Make): J/22 6.86 m, Catalina 22 6.71, Catalina 30 9.14; the
	// runabout is 6.4 m and the trawler yacht 11 m (build_vessels.py). Mac polish: the lidar's power boats run 5 to 39 m
	// (median 12) and every one over 9.5 m was the trawler yacht scaled; now each length has its own class, scaled from
	// the nearest model: under 8 m the runabout, 8-12 m the 10.4 m express cruiser (a fifth of the 9.5 m and over trawler
	// yachts), 12-16 m the 14 m sportfisherman (a third of those over 13.5 m motor yachts), 16 m and over the 18 m motor
	// yacht.
	for (const FMooredBoat& M : Lake.MooredBoats)
	{
		FBerthedBoat B;
		B.Center = M.Center;
		B.HeadingDeg = M.HeadingDeg;
		// Through int32: a negative double converted straight to uint32 is undefined (0 on arm64), which gave every boat
		// south-west of the origin the same hash (Mac polish).
		const uint32 H = uint32(int32(M.Center.X * 13.0 + M.Center.Y * 7.0)) * 2654435761u;
		float Model = 0.f;
		if (M.bMast)
		{
			if (M.Length < 7.8f) { B.Type = (H >> 7) & 1 ? uint8(EBoatType::J22) : uint8(EBoatType::Catalina22); Model = B.Type == uint8(EBoatType::J22) ? 6.86f : 6.71f; }
			else { B.Type = uint8(EBoatType::Catalina30); Model = 9.14f; }
		}
		else if (M.Length < 8.f) { B.Type = FBerthedBoat::PowerBoat; Model = 6.4f; }
		else if (M.Length < 12.f)
		{
			if (M.Length >= 9.5f && (H >> 9) % 5 == 0) { B.Type = FBerthedBoat::PowerYacht; Model = 11.f; }
			else { B.Type = FBerthedBoat::PowerExpress; Model = 10.4f; }
		}
		else if (M.Length < 16.f)
		{
			if (M.Length >= 13.5f && (H >> 9) % 3 == 0) { B.Type = FBerthedBoat::PowerMotorYacht; Model = 18.f; }
			else { B.Type = FBerthedBoat::PowerSport; Model = 14.f; }
		}
		else { B.Type = FBerthedBoat::PowerMotorYacht; Model = 18.f; }
		B.Scale = FMath::Clamp(M.Length / Model, 0.75f, 1.6f);
		Out.Add(B);
	}
}

// Illustrative berths on the bank side of the long North Bimini pier. Select
// both legs by the charted bend so the layout follows a change of map frame.
FVector2D ACoastMarinasActor::BiminiBend(const FLakeData& Lake)
{
	return Lake.NorthBiminiBend();
}

TArray<FVector2D> ACoastMarinasActor::ChannelLoop(const FLakeData& Lake,FVector2D Player,double Range,FString& Port)
{
	Port.Reset();
	if (Lake.FileName != TEXT("MiamiBimini")) return {};
	const FVector2D Bend = BiminiBend(Lake);
	TArray<FVector2D> Route;
	if ((Player-Bend).Size()<Range)
	{
		Port = TEXT("Bimini");
		const FVector2D Along = FVector2D(0.625, -0.781).GetSafeNormal();
		const FVector2D Out(-Along.Y, Along.X);
		Route = {Bend + Out * 30 - Along * 78, Bend + Out * 30 + Along * 190,
			Bend + Out * 98 + Along * 190, Bend + Out * 98 - Along * 78};
	}
	else
	{
		const auto* Face = Lake.NearestGuestFace(Player,Range);
		if (!Face || (Face->Name!=TEXT("Nassau") && Face->Name!=TEXT("Staniel Cay")
			&& Face->Name!=TEXT("George Town"))) return {};
		Port = Face->Name;
		const auto Along = (Face->B-Face->A).GetSafeNormal();
		const FVector2D Out(-Along.Y,Along.X);
		// George Town's southern beach crosses the offshore lane only
		// 130 m south of the pier. Keep the turning basin north of it.
		const auto Mid = (Face->A+Face->B)*.5 + Along*(Port==TEXT("George Town") ? 95. : 0.);
		// Start offshore, returning parallel to the pier outside the guest approach.
		Route = {Mid+Out*132-Along*110, Mid+Out*132+Along*110,
			Mid+Out*62+Along*110, Mid+Out*62-Along*110};
	}
	// Check the lane and both shoulders against resident, tide-adjusted terrain.
	for (int I = 0; I < Route.Num(); ++I)
	{
		const FVector2D A = Route[I], B = Route[(I+1) % Route.Num()];
		const FVector2D D = (B-A).GetSafeNormal();
		const int N = FMath::CeilToInt((B-A).Size() / 5.);
		for (int J = 0; J <= N; ++J)
			for (double Offset : {-6., 0., 6.})
			{
				const FVector2D P = A + (B-A) * (double(J)/N) + FVector2D(-D.Y,D.X) * Offset;
				if (!Lake.Terrain.HasGroundAt(P.X,P.Y) || Lake.Terrain.DepthAt(P.X,P.Y) < 1.25) return {};
			}
	}
	return Route;
}

void ACoastMarinasActor::BuildBiminiBerths(const FLakeData& Lake, FKitGeometry& G, TArray<FBerthedBoat>& Placed, TArray<FMooring>* Bindings)
{
	if (Lake.FileName != TEXT("MiamiBimini")) return;
	const FVector2D Bend = BiminiBend(Lake);
	const double Level = Lake.Terrain.GetLevelBelowPool();
	auto Afloat = [&](FVector2D P)
	{
		return Lake.Terrain.HasGroundAt(P.X, P.Y) && Level - Lake.Terrain.HeightAt(P.X, P.Y) > 1.35;
	};
	auto Float = [&](FVector2D A, FVector2D B, float Width)
	{
		G[EKitLook::Floats].Span(A, B, Width + 0.06f, -0.24f, 0.33f, true);
		G[EKitLook::Decking].Span(A, B, Width, 0.33f, AMarinaActor::FloatingDeckHeight, true);
	};
	for (const FLakeDock& Pier : Lake.Docks)
	{
		if (!IsBiminiPier(Lake, Pier) || Pier.bClosed) continue;
		for (int K = 1; K < Pier.Points.Num(); ++K)
		{
			const FVector2D A = Pier.Points[K-1], B = Pier.Points[K];
			const double Length = (B - A).Size();
			if (Length < 75 || FMath::Min((A - Bend).Size(), (B - Bend).Size()) > 5) continue;
			const FVector2D Along = (B - A) / Length;
			FVector2D Across(Along.Y, -Along.X);
			if (Across.Y > 0) Across *= -1;
			// Leave room at the bend and both pier heads. A pair of berths
			// shares a finger and its shore-power pedestal.
			for (int I = 0; 24 + I * 12 < Length; ++I)
			{
				const FVector2D Root = A + Along * (15 + I * 12);
				const FVector2D End = Root + Across * 11;
				if (!Afloat(Root + Across * 3) || !Afloat(End)) continue;
				Float(Root + Across, Root + Across * 3, 2.4f);
				Float(Root + Across * 3, End, 1.18f);
				G[EKitLook::White].Box(FVector(Root + Across * 3, 0.94), FVector(0.17,0.18,0.49), 0);
				G[EKitLook::Metal].Box(FVector(Root + Across * 3, 1.45), FVector(0.19,0.2,0.035), 0);
				for (double Side : {-1.,1.})
				{
					const FVector2D Edge = Along * (Side * 0.54);
					for (double D : {4., 7., 10.5})
					{
						const FVector2D Cleat = Root + Across * D + Edge;
						G[EKitLook::Metal].Cylinder(FVector(Cleat, 0.45), 0.055f, 0.11f);
						G[EKitLook::Metal].Span(Cleat - Across * 0.17, Cleat + Across * 0.17, 0.06f, 0.54f, 0.60f);
						G[EKitLook::Floats].Cylinder(FVector(Cleat + Edge * 0.26, 0.04), 0.105f, 0.40f);
					}
					const int Seed = 17 * K + I * 2 + (Side > 0 ? 1 : 0);
					if (Seed % 5 == 0) continue;
					FBerthedBoat Boat;
					Boat.Type = Seed % 3 == 0 ? uint8(Sailing::EBoatType::J22) : FBerthedBoat::PowerBoat;
					Boat.Scale = Boat.Type == FBerthedBoat::PowerBoat ? 0.87f + (Seed % 4) * 0.06f : 1.f;
					Boat.Center = Root + Along * (Side * 2.19) + Across * (7.0 + (Seed % 3) * 0.25);
					Boat.HeadingDeg = FMath::RadiansToDegrees(FMath::Atan2(Across.Y, Across.X)) + (Seed % 4 == 1 ? 180.f : 0.f);
					bool Clear = true;
					for (double X : {-3.5, 0., 3.5})
						for (double Y : {-1.25, 0., 1.25})
							if (!Afloat(Boat.Center + Across * X + Along * Y)) Clear = false;
					if (!Clear) continue;
					Placed.Add(Boat);
					// Short lines from each end of the boat to the nearest pontoon cleat.
					const bool Sail = Boat.Type == uint8(Sailing::EBoatType::J22);
					for (double Sign : {-1., 1.})
					{
						const FVector From(Root + Across * (Sign < 0 ? 4. : 10.5) + Edge, 0.55);
						const FVector To(Boat.Center + (Across * (Sign * (Sail ? 2.88 : 2.53)) - Along * (Side * 0.47)) * Boat.Scale, Sail ? 0.68 : 0.81);
						const int32 First = G[EKitLook::Trim].V.Num();
						const FVector Mid = (From + To) * 0.5 - FVector::UpVector * 0.085;
						for (const FVector Offset : {FVector::UpVector * 0.018, FVector(Across * 0.018, 0)})
						{
							auto Strand = [&](FVector P, FVector Q)
							{
								G[EKitLook::Trim].Quad(P - Offset, P + Offset, Q + Offset, Q - Offset, {0,0}, {0,1}, {1,1}, {1,0});
								G[EKitLook::Trim].Quad(P + Offset, P - Offset, Q - Offset, Q + Offset, {0,0}, {0,1}, {1,1}, {1,0});
							};
							Strand(From, Mid);
							Strand(Mid, To);
						}
						if (Bindings) Bindings->Add({Placed.Num()-1, First, G[EKitLook::Trim].V.Num(), From*100., To*100.});
					}
				}
			}
		}
	}
}

void ACoastMarinasActor::UpdateBimini(const FLakeData& Lake)
{
	const FVector2D Bend = BiminiBend(Lake);
	const bool Resident = Lake.Terrain.HasGroundAt(Bend.X, Bend.Y)
		&& Lake.Terrain.HasGroundAt(Bend.X - 90, Bend.Y + 100)
		&& Lake.Terrain.HasGroundAt(Bend.X + 70, Bend.Y - 90);
	if (Resident == bBiminiBuilt) return;
	bBiminiBuilt = Resident;
	if (!Resident)
	{
		for (UPrimitiveComponent* C : BiminiFloats) C->DestroyComponent();
		for (UPrimitiveComponent* C : BiminiBoats) C->DestroyComponent();
		BiminiFloats.Reset();
		if (LineMesh) LineMesh->DestroyComponent();
		LineMesh = nullptr;
		Lines.Reset();
		LineRest.Reset();
		LineVertices.Reset();
		LineWeights.Reset();
		BiminiBoats.Reset();
		RestPoses.Reset();
		Poses.Reset();
		Parts.Reset();
		SetActorTickInterval(2.f);
		return;
	}
	FKitGeometry G;
	TArray<FBerthedBoat> Placed;
	BuildBiminiBerths(Lake, G, Placed, &Lines);
	// A single dynamic section for the lines. Blend from fixed cleat to
	// moving deck, retaining the sag and both crossed ribbons.
	if (!Lines.IsEmpty())
	{
		auto& Ropes = G[EKitLook::Trim];
		LineMesh = NewObject<UProceduralMeshComponent>(this);
		LineMesh->SetupAttachment(RootComponent);
		LineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LineMesh->SetCastShadow(false);
		LineMesh->RegisterComponent();
		LineMesh->CreateMeshSection(0, Ropes.V, Ropes.T, Ropes.N, Ropes.UV, Ropes.Col, Ropes.Tan, false);
		LineMesh->SetMaterial(0, KitMaterial(EKitLook::Trim));
		LineRest = MoveTemp(Ropes.V);
		Ropes = FKitSection{};
		LineVertices = LineRest;
		LineWeights.SetNumZeroed(LineRest.Num());
		for (const auto& Line : Lines)
		{
			const FVector2D Span(Line.Deck - Line.Dock);
			for (int I = Line.First; I < Line.End; ++I)
			{
				const double U = FVector2D::DotProduct(FVector2D(LineRest[I]-Line.Dock), Span) / Span.SizeSquared();
				LineWeights[I] = FMath::RoundToDouble(U * 2.) * .5;
			}
		}
	}
	TMap<FIntPoint, FKitGeometry> Tiles;
	G.SplitTiles(UWorldKitLibrary::ShoreTileM, Tiles);
	SpawnKitTiles(this, Tiles, TEXT("BiminiBerths"), true, KitMaterial, BiminiFloats);
	TArray<TArray<int32>> Owners;
	SpawnBerthedBoats(this, RootComponent, Placed, 1.f, EComponentMobility::Movable, BiminiBoats, WearSiteFor(Lake), nullptr, &Owners);
	for (const auto& Boat : Placed)
		RestPoses.Emplace(FRotator(0, Boat.HeadingDeg, 0), FVector(Boat.Center, 0) * 100., FVector(Boat.Scale));
	Poses = RestPoses;
	for (int K = 0; K < BiminiBoats.Num(); ++K)
	{
		auto& Batch = Parts.AddDefaulted_GetRef();
		Batch.Hull = MoveTemp(Owners[K]);
		Batch.Current.SetNum(Batch.Hull.Num());
		for (int I = 0; I < Batch.Hull.Num(); ++I)
		{
			FTransform Part;
			BiminiBoats[K]->GetInstanceTransform(I, Part, false);
			Batch.Local.Add(Part.GetRelativeTransform(RestPoses[Batch.Hull[I]]));
		}
	}
	SAIL_LOG(Display, TEXT("Bimini marina: %d berthed boats, %d pontoon tiles"), Placed.Num(), Tiles.Num());
}

FTransform ACoastMarinasActor::BerthPose(const Sailing::FWaveField& Water, double Time, const FTransform& Rest)
{
	// Opposite waterline samples average out chop shorter than the hull.
	// Sample in map metres, then return a component-relative pose in cm.
	auto Height = [&](double X, double Y)
	{
		const FVector P = Rest.TransformPosition(FVector(X,Y,0) * 100.) * 0.01;
		return Water.Height(P.X, P.Y, Time);
	};
	const double Bow = Height(2.4,0), Stern = Height(-2.4,0);
	const double Port = Height(0,-0.9), Starboard = Height(0,0.9);
	const double Heave = (Bow + Stern + Port + Starboard + 2.*Height(0,0)) / 6.;
	const double Scale = Rest.GetScale3D().X;
	// Keep the response within the slack in the dock lines in rough weather.
	const double Pitch = FMath::Clamp((Bow-Stern) / (4.8*Scale), -0.042, 0.042);
	const double Roll = FMath::Clamp((Port-Starboard) / (1.8*Scale), -0.085, 0.085);
	FTransform Pose = Rest;
	Pose.AddToTranslation(FVector::UpVector * FMath::Clamp(Heave * 100., -16., 16.));
	Pose.SetRotation(Rest.GetRotation() * FRotator(FMath::RadiansToDegrees(Pitch),0,FMath::RadiansToDegrees(Roll)).Quaternion());
	return Pose;
}

void ACoastMarinasActor::AnimateBerths(const ASailingGameMode& GM)
{
	if (Parts.IsEmpty()) return;
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player) return;
	const double Range = (SailingFrame::ToMap(GetWorld(), Player->GetActorLocation()) - BiminiBend(GM.GetLake())).Size();
	SetActorTickInterval(Range > 650. ? 2.f : (Range > 300. ? 0.1f : 0.f));
	if (Range > 650.) return;
	const double T = GM.GetRenderTime();
	for (int I = 0; I < Poses.Num(); ++I)
		Poses[I] = BerthPose(GM.GetWaves(), T, RestPoses[I]);
	if (LineMesh)
	{
		for (const auto& Line : Lines)
		{
			const FVector Local = RestPoses[Line.Hull].InverseTransformPosition(Line.Deck);
			const FVector Move = Poses[Line.Hull].TransformPosition(Local) - Line.Deck;
			for (int I = Line.First; I < Line.End; ++I)
				LineVertices[I] = LineRest[I] + Move * LineWeights[I];
		}
		LineMesh->UpdateMeshSection(0, LineVertices, {}, {}, {}, {}, {}, {}, {});
	}
	for (int K = 0; K < Parts.Num(); ++K)
	{
		auto& Batch = Parts[K];
		for (int I = 0; I < Batch.Hull.Num(); ++I)
			Batch.Current[I] = Batch.Local[I] * Poses[Batch.Hull[I]];
		BiminiBoats[K]->BatchUpdateInstancesTransforms(0, Batch.Current, false, true, false);
	}
}

void ACoastMarinasActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		UpdateBimini(GM->GetLake());
		AnimateBerths(*GM);
	}
}

void ACoastMarinasActor::BeginPlay()
{
	Super::BeginPlay();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().IsLoaded()) return;
	const FLakeData& Lake = GM->GetLake();
	TArray<FBerthedBoat> Placed;
	if (Lake.FileName == TEXT("MiamiBimini"))
	{
		SetActorTickEnabled(true);
		UpdateBimini(Lake);
		AnimateBerths(*GM);
	}
	PlaceBoats(Lake, Placed);
	SpawnBerthedBoats(this, RootComponent, Placed, 1.f, EComponentMobility::Static, Boats, WearSiteFor(Lake));
	// The floating walkways and fingers: decking on floats, 0.45 m above the water like the club's (AMarinaActor).
	FKitGeometry G;
	int32 Count = 0;
	for (const FLakeDock& D : Lake.Docks)
	{
		if (D.Kind != TEXT("floating")) continue;
		++Count;
		const float W = D.Width > 0.f ? D.Width : 1.8f;
		for (int32 I = 1; I < D.Points.Num(); ++I)
		{
			G[EKitLook::Decking].Span(D.Points[I - 1], D.Points[I], W, AMarinaActor::FloatingDeckHeight - 0.12f, AMarinaActor::FloatingDeckHeight, true);
			G[EKitLook::Floats].Span(D.Points[I - 1], D.Points[I], W * 0.85f, -0.25f, AMarinaActor::FloatingDeckHeight - 0.12f, true);
		}
	}
	if (Count)
	{
		TMap<FIntPoint, FKitGeometry> Tiles;
		G.SplitTiles(UWorldKitLibrary::ShoreTileM, Tiles);
		SpawnKitTiles(this, Tiles, TEXT("Walkways_") + Lake.SourceFor(TEXT("piers")), true, KitMaterial, Walkways, EComponentMobility::Static);
	}
	SAIL_LOG(Display, TEXT("Coast marinas: %d moored boats in %d instanced meshes, %d floating walkways"), Placed.Num(), Boats.Num(), Count);
}
