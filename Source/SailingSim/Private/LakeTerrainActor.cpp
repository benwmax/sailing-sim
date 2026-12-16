#include "LakeTerrainActor.h"
#include "ShorePlants.h"
#include "SailingFrame.h"
#include "WorldStreaming.h"
#include "BenchRunner.h"
#include "PerfScopes.h"
#include "UObject/UObjectIterator.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "LakeData.h"
#include "Marina.h"
#include "TreePlacement.h"
#include "GroundDress.h"
#include "WorldKit.h"
#include "FarRing.h"
#include "ObjectStreaming.h"
#include "Components/StaticMeshComponent.h"
#include "Async/Async.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

using namespace Sailing;

namespace
{
	// Cells per chunk side: 64, or 128 on grids of 10 m or coarser (Galveston Bay: 1,000 chunks instead of 4,000;
	// culling every chunk each frame cost 4 ms of render thread).
	int32 GChunkCells = 64;
	// Leaf-card trees within this; opaque crowns beyond (Visual V6). -SailingNearTrees=<m> to measure.
	double NearTreesM()
	{
		// Graphics G6: 250 m on High, 200 m on Medium (were 600 and 350). The lidar crowns put three times as many trees on
		// the shore, and leaf cards out to 600 m cost High 8 ms of base pass at the marina; past 250 m the smooth opaque
		// crowns read the same.
		static uint32 Gen = MAX_uint32;
		static double M = 0.0;
		if (Gen == SailingArgs::Generation()) return M;
		Gen = SailingArgs::Generation();
		M = []
		{
			// Ultra audit #8 (docs/ultra-far-shore): 1 km on Ultra. Past 250 m the opaque crowns read as faceted blobs on the
			// shore (worst through a long lens); the 4090 draws the leaf cards to 1 km for about 0.15 ms, no added shimmer.
			const ESailingQuality Q = USailingSettings::Get()->Quality;
			double V = Q == ESailingQuality::Ultra ? 1000.0 : (Q >= ESailingQuality::High ? 250.0 : 200.0);
			FParse::Value(SailingArgs::Dev(), TEXT("SailingNearTrees="), V);
			return V;
		}();
		return M;
	}
	// Graphics G6: the opaque crowns cast shadows out to this (m); beyond, none (the far crowns' virtual shadow pages cost
	// High 6.5 ms at the slip, and their shadows are lost at that range). -SailingMidTrees=<m> to measure.
	double MidTreesM()
	{
		static uint32 Gen = MAX_uint32;
		static double M = 0.0;
		if (Gen == SailingArgs::Generation()) return M;
		Gen = SailingArgs::Generation();
		M = []
		{
			double V = USailingSettings::Get()->Quality >= ESailingQuality::High ? 1000.0 : 600.0;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingMidTrees="), V);
			return V;
		}();
		return M;
	}
	constexpr int32 kMaxBuildsInFlight = 4;
	// Graphics G2: chunks this close (m, to their nearest edge) with lidar detail are meshed at 1 m.
	constexpr double kFineTerrainM = 300.0;
	constexpr int32 kMaxUploadsPerFrame = 3;
	// With the camera past FarRing::AltitudeFreeM (docs/terrain-altitude): the chunks are at their coarsest step there.
	constexpr int32 kMaxBuildsInFlightAloft = 32;
	constexpr int32 kMaxUploadsPerFrameAloft = 32;

	uint32 Hash(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return X;
	}
	float Rand01(uint32 Seed) { return (Hash(Seed) & 0xFFFFFF) / float(0xFFFFFF); }

}

ALakeTerrainActor::ALakeTerrainActor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Terrain(TEXT("/Game/Materials/M_Terrain.M_Terrain"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shape(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	TerrainMaterial = Terrain.Object;
	ShapeMaterial = Shape.Object;
	// Track A (shore plan): the textured ground, built by scripts/import_ground.py on the Mac or PC (a hard reference so it
	// is cooked; null until that script has run, and the chunks keep M_Terrain).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ground(TEXT("/Game/Materials/M_Ground.M_Ground"));
	GroundMaterial = Ground.Object;
	// Wide World Rendering PR 1: the far coast ring's land (a hard reference: cooked with the game).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FarLand(TEXT("/Game/World/M_FarLand.M_FarLand"));
	FarMaterialBase = FarLand.Object;
}

UMaterialInterface* ALakeTerrainActor::ChunkMaterial(const FLakeData& Lake) const
{
	static const bool bClassic = FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicGround"));
	if (!GroundMaterial || bClassic || Lake.IsGarrigue() || USailingSettings::Get()->Quality == ESailingQuality::Low) return TerrainMaterial;
	return GroundMaterial;
}

const FLakeData* ALakeTerrainActor::GetLake() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM && GM->GetLake().IsLoaded() ? &GM->GetLake() : nullptr;
}

void ALakeTerrainActor::SetTreeFraction(float Fraction)
{
	TreeFraction = FMath::Clamp(Fraction, 0.f, 1.f);
	if (bTreesPlaced)
	{
		for (UHierarchicalInstancedStaticMeshComponent* T : TreeMeshes) T->ClearInstances();
		for (UInstancedStaticMeshComponent* T : TreeModels) T->ClearInstances();
		for (UInstancedStaticMeshComponent* T : TreeFar) T->ClearInstances();
		for (UInstancedStaticMeshComponent* T : TreeMid) T->ClearInstances();
		PlaceTrees();
	}
}

void ALakeTerrainActor::BeginPlay()
{
	Super::BeginPlay();
	KeptAt = GetActorLocation();
	// The bed is hidden where the water (Single Layer Water, Visual V4) absorbs 99% of the light coming back from it:
	// about 2 m in the lake's and the bay's silt, 14 m offshore; with a metre to spare for the lake level and the tide.
	HideBelow = (USailingSettings::Get()->World == 2 || USailingSettings::Get()->World == 3) ? -15.0 : -3.5;   // the Gulf and the clear Mediterranean
	const FLakeData* Lake = GetLake();
	if (!Lake)
	{
		return;
	}
	// World streaming (docs/world-streaming): the chunks are made as the camera comes near them (UpdateChunkSet), by the
	// world's tile index, and dropped behind it.
	GChunkCells = ChunkCellsFor(Lake->Terrain.IsValid() ? Lake->Terrain.GetCell() : 10.0);
	// Wide World Rendering PR 1: the far coast ring, if the world has one (Galveston Bay and the Gulf; -SailingNoFarRing).
	if (FarLoader.Start(Lake->FileName)) SAIL_LOG(Display, TEXT("Far ring: loading %s's tiles"), *Lake->FileName);
	PlaceTrees();
	PlaceReeds();
	PlaceShoreEdges();
	PlaceUnderstory();
	PlaceBuildings();
	PlaceBridgesAndDocks();
	StartObjects();
	bTreesPlaced = true;
	// The instanced meshes by count (the render thread culls every instance: the coast's visibility cost).
	{
		TMap<FString, int32> ByMesh;
		int64 Total = 0;
		TArray<UInstancedStaticMeshComponent*> Ism;
		GetComponents(Ism);
		for (const UInstancedStaticMeshComponent* I : Ism)
		{
			const FString Name = I->GetStaticMesh() ? I->GetStaticMesh()->GetName() : TEXT("-");
			ByMesh.FindOrAdd(Name) += I->GetInstanceCount();
			Total += I->GetInstanceCount();
		}
		ByMesh.ValueSort([](int32 A, int32 B) { return A > B; });
		FString Top;
		int32 K = 0;
		for (const TPair<FString, int32>& P : ByMesh) { if (K++ >= 12) break; Top += FString::Printf(TEXT(" %s %d;"), *P.Key, P.Value); }
		SAIL_LOG(Display, TEXT("Terrain instances: %lld in %d components:%s"), Total, Ism.Num(), *Top);
	}
}

void ALakeTerrainActor::EndPlay(const EEndPlayReason::Type Reason)
{
	for (TPair<FIntPoint, TUniquePtr<FChunk>>& P : Chunks)
	{
		if (P.Value->bBuilding) P.Value->Future.Wait();
	}
	if (TreeTileJobTile != INDEX_NONE) TreeTileJob.Wait();
	FarLoader.Reset();
	FarArrived.Reset();
	HouseTileStream.Cancel();
	Super::EndPlay(Reason);
}

ALakeTerrainActor::FChunkMesh ALakeTerrainActor::BuildChunk(const FChunkSource& Src, int32 Step, double HideBelow)
{
	// Runs on a worker thread: reads only its copy of the terrain and the tile (immutable).
	FChunkMesh M;
	const FLakeTerrain& T = Src.Terrain;
	if (!T.IsValid() && !Src.Tile) return M;
	// Graphics G2: Step 0 is the near level on the shore: the chunk meshed at the 1 m lidar detail's spacing (HeightAt
	// takes the detail where a tile covers the point and the grid elsewhere in the chunk).
	const bool bFine = Step == 0;
	const double Cell = bFine ? T.GetDetailCell() : Src.Cell;
	const int32 Sub = bFine ? FMath::Max(1, FMath::RoundToInt(Src.Cell / Cell)) : 1;
	if (bFine) Step = 1;
	const int32 N = Src.Cells * Sub / Step;
	// Node (R, C) of the chunk, counted from its corner on the chunk's spacing (Sub nodes a cell at the fine level).
	const double OX = Src.OriginX, OY = Src.OriginY;
	const FTerrainTile* Tile = Src.Tile.get();
	const double Level = T.GetLevelBelowPool();
	auto H = [&](int32 R, int32 C) -> double
	{
		if (bFine) return T.HeightAt(OX + R * Cell, OY + C * Cell);
		if (Tile)
		{
			// World streaming: the tile's own nodes; past its edge (a normal's neighbour) the terrain's, from the next tile.
			const int32 TR = Src.TileRow0 + R, TC = Src.TileCol0 + C;
			if (TR >= 0 && TC >= 0 && TR <= Tile->Cells && TC <= Tile->Cells) return Tile->Node(TR, TC) + Level;
			return T.HeightAt(OX + R * Cell, OY + C * Cell);
		}
		return T.NodeHeight(Src.GridRow0 + R, Src.GridCol0 + C);   // a whole grid (clamped at its edge)
	};
	// A whole grid's last chunk may run past its last node: those nodes repeat the edge, as NodeHeight clamps.
	const int32 MaxR = Tile ? N * Step : ((T.GetRows() - 1) - Src.GridRow0) * Sub, MaxC = Tile ? N * Step : ((T.GetCols() - 1) - Src.GridCol0) * Sub;
	const int32 GridR0 = (Tile ? Tile->Row * Tile->Cells + Src.TileRow0 : Src.GridRow0) * Sub;
	const int32 GridC0 = (Tile ? Tile->Col * Tile->Cells + Src.TileCol0 : Src.GridCol0) * Sub;

	M.Vertices.Reserve((N + 1) * (N + 1) + 4 * (N + 1));
	for (int32 I = 0; I <= N; ++I)
	{
		for (int32 J = 0; J <= N; ++J)
		{
			const int32 R = FMath::Min(I * Step, MaxR), C = FMath::Min(J * Step, MaxC);
			const double Z = H(R, C);
			M.Vertices.Add(FVector(OX + R * Cell, OY + C * Cell, Z) * CmPerMeter);
			const double DZX = (H(R + Step, C) - H(R - Step, C)) / (2.0 * Step * Cell);
			const double DZY = (H(R, C + Step) - H(R, C - Step)) / (2.0 * Step * Cell);
			const FVector Nrm = FVector(-DZX, -DZY, 1.0).GetSafeNormal();
			M.Normals.Add(Nrm);
			// Texas cross-timbers colors: muddy lake bed, red-brown clay and sand at the waterline, rock on steep
			// banks, dry grass above, darker under woods.
			const double Slope = 1.0 - Nrm.Z;
			// Interpolated: the nearest 20 m cell showed as lighter rectangles on the lawns under M_Ground (its litter
			// threshold made the raster's steps hard edges on the 1 m shore mesh).
			const double Canopy = T.CanopyAtSmooth(OX + R * Cell, OY + C * Cell) / 12.0;
			const int32 GR = (GridR0 + R) / Sub, GC = (GridC0 + C) / Sub; // the colour noise stays on the grid's cells at every level
			const float Noise = 0.9f + 0.2f * Rand01(uint32(GR * 7919 + GC * 104729));
			// Track A: where the ground is mown, for M_Ground's lawn (UV0.x; the mesh carries no other UV).
			M.UV0.Add(FVector2D(Src.Mown ? Src.Mown->At(OX + R * Cell, OY + C * Cell) : 0.f, 0.f));
			// Graphics G6: how close open water is (1 at the edge, 0 past 14 m): the bare clay and sand band and the
			// material's wet band (alpha) are the waterline's, not every low flat's. A cove's head a few decimetres above
			// the pool read as a glossy mud plain hundreds of metres across from the drone.
			float Near = Z < -0.3 ? 1.f : 0.f;
			if (Z >= -0.3 && Z < 1.5)
			{
				const double X = OX + R * Cell, Y = OY + C * Cell;
				static const double Radii[] = { 4.0, 8.0, 14.0 };
				static const float Weights[] = { 1.f, 0.6f, 0.25f };
				for (int32 K = 0; K < 3 && Near == 0.f; ++K)
				{
					for (int32 A = 0; A < 8; ++A)
					{
						const double Ang = A * UE_DOUBLE_PI / 4.0;
						if (T.HeightAt(X + Radii[K] * FMath::Cos(Ang), Y + Radii[K] * FMath::Sin(Ang)) < -0.05) { Near = Weights[K]; break; }
					}
				}
			}
			FLinearColor Col;
			if (Src.bGarrigue)
			{
				// marseille-look: the Mediterranean's dress. A pale sand and rock bed under the clear water, limestone
				// shingle and rock at the waterline (no mud), garrigue scrub (kermes oak, rosemary, thyme) over bare
				// limestone in 20 m patches, Aleppo pines dark under the canopy, white limestone on every steep face (the
				// Calanques; M_Terrain draws their strata and fissures on this pale rock).
				const float Bare = float(FMath::Clamp(1.6 * Rand01(uint32((GR / 4) * 7907 + (GC / 4) * 6469)) - 0.55 + 0.3 * Rand01(uint32(GR * 13 + GC * 101)), 0.0, 1.0));
				const FLinearColor Scrub(0.21f, 0.22f, 0.13f), Limestone(0.58f, 0.56f, 0.50f), Pine(0.11f, 0.15f, 0.07f);
				if (Z < -0.3) Col = FLinearColor(0.34f, 0.32f, 0.27f);
				else
				{
					Col = FMath::Lerp(FMath::Lerp(Scrub, Limestone, Bare * 0.75f), Pine, float(FMath::Clamp(Canopy * 1.3, 0.0, 1.0)));
					Col = FMath::Lerp(Col, FLinearColor(0.50f, 0.48f, 0.43f), Near);
				}
				// The faces: grey-white limestone (each cell a shade warmer or greyer), the scrub holding on to the gentler
				// slopes and gullies between them.
				const FLinearColor Face = FMath::Lerp(FLinearColor(0.47f, 0.46f, 0.42f), FLinearColor(0.56f, 0.53f, 0.47f), float(Rand01(uint32(GR * 389 + GC * 211))));
				if (Slope > 0.12) Col = FMath::Lerp(Col, Face, float(FMath::Clamp((Slope - 0.12) * 3.5, 0.0, 1.0)));
			}
			else if (Z < -0.3) Col = FLinearColor(0.20f, 0.17f, 0.12f);
			else if (Z < 0.6)
			{
				// Low ground back from the edge: sedge and lush grass (the lake's flats grow over). The bank's sand-or-clay tone
				// runs in 20-40 m stretches (Track A: as a texture, each 5 m cell's own random read as a checkerboard).
				const FLinearColor Bank = FMath::Lerp(FLinearColor(0.42f, 0.30f, 0.20f), FLinearColor(0.50f, 0.42f, 0.30f), float(SailingGround::BankTone(OX + R * Cell, OY + C * Cell)));
				Col = FMath::Lerp(FLinearColor(0.24f, 0.28f, 0.12f), Bank, Near);
			}
			else Col = FMath::Lerp(FLinearColor(0.36f, 0.36f, 0.16f), FLinearColor(0.16f, 0.22f, 0.08f), float(Canopy));
			if (!Src.bGarrigue && Slope > 0.08) Col = FMath::Lerp(Col, FLinearColor(0.40f, 0.33f, 0.27f), float(FMath::Clamp((Slope - 0.08) * 6.0, 0.0, 1.0)));
			Col = Col * Noise;
			Col.A = Near;
			M.Colors.Add(Col);
		}
	}
	for (int32 I = 0; I < N; ++I)
	{
		for (int32 J = 0; J < N; ++J)
		{
			const int32 V0 = I * (N + 1) + J, V1 = V0 + 1, V2 = V0 + N + 1, V3 = V2 + 1;
			// The bed deeper than light comes back from is left out: nobody sees it through the water, and drawn it
			// costs shading and shadow pages behind the Single Layer Water.
			const double Hide = HideBelow * CmPerMeter;
			if (M.Vertices[V0].Z < Hide && M.Vertices[V1].Z < Hide && M.Vertices[V2].Z < Hide && M.Vertices[V3].Z < Hide) continue;
			M.Triangles.Append({ V0, V1, V2, V1, V3, V2 });
		}
	}
	// Skirts hide cracks between chunks at different levels of detail.
	auto AddSkirt = [&](int32 A, int32 B, bool bFlip)
	{
		// Copy first: adding an element of an array to itself can reallocate under the reference.
		const FVector VA = M.Vertices[A], VB = M.Vertices[B], NA = M.Normals[A], NB = M.Normals[B];
		if (VA.Z < HideBelow * CmPerMeter && VB.Z < HideBelow * CmPerMeter) return;
		const FLinearColor CA = M.Colors[A], CB = M.Colors[B];
		const FVector2D UA = M.UV0[A], UB = M.UV0[B];
		const int32 SA = M.Vertices.Add(VA - FVector(0, 0, 400.0));
		M.Normals.Add(NA); M.Colors.Add(CA); M.UV0.Add(UA);
		const int32 SB = M.Vertices.Add(VB - FVector(0, 0, 400.0));
		M.Normals.Add(NB); M.Colors.Add(CB); M.UV0.Add(UB);
		if (bFlip) M.Triangles.Append({ A, SA, B, B, SA, SB, A, B, SA, B, SB, SA });
		else M.Triangles.Append({ A, B, SA, B, SB, SA, A, SA, B, B, SA, SB });
	};
	for (int32 K = 0; K < N; ++K)
	{
		AddSkirt(K, K + 1, false);
		AddSkirt(N * (N + 1) + K, N * (N + 1) + K + 1, true);
		AddSkirt(K * (N + 1), (K + 1) * (N + 1), true);
		AddSkirt(K * (N + 1) + N, (K + 1) * (N + 1) + N, false);
	}
	return M;
}

FTransform ALakeTerrainActor::TreeTransform(const FTreeInstance& I, bool bNear, const FVector2D& Camera, FTransform* OutProxy) const
{
	const int32 Index = int32(I.Species) * 2 + I.Variant;
	UStaticMesh* Mesh = (bNear ? TreeModels : TreeFar)[Index]->GetStaticMesh();
	const float MeshHeight = Mesh ? FMath::Max(100.f, float(Mesh->GetBounds().BoxExtent.Z * 2.0)) : 1000.f;
	const float Scale = I.Height * CmPerMeter / MeshHeight;
	// Graphics G6: a lidar crown's own width (about 0.85 of the model's half-extent is its crown's equal-area radius),
	// kept within a believable stretch of the model's proportions.
	float ScaleXY = Scale;
	if (I.Crown > 0.f && Mesh)
	{
		const float MeshRadius = FMath::Max(50.f, 0.85f * float(FMath::Max(Mesh->GetBounds().BoxExtent.X, Mesh->GetBounds().BoxExtent.Y)));
		ScaleXY = FMath::Clamp(I.Crown * CmPerMeter / MeshRadius, 0.8f * Scale, 1.3f * Scale);
	}
	// The earth's curvature (as M_Terrain's offset does for the ground): far trees sink with the shore they stand on.
	const double Drop = CurvatureDrop(FVector2D::Distance(I.Position, Camera));
	// T1: each tree's own look and a small lean (FTreeLook, from its position: the same after every regroup).
	const FTreeLook Look = bTreeLooks ? TreeLookFor(I) : FTreeLook();
	const FVector At(I.Position.X * CmPerMeter, I.Position.Y * CmPerMeter, (I.Ground - Drop) * CmPerMeter);
	const FRotator Rot(bTreeLean ? Look.LeanPitch : 0.f, I.Yaw, bTreeLean ? Look.LeanRoll : 0.f);
	// The lighting-only crown under a near tree, sized as the far crown would be for this tree, 85% of it.
	if (OutProxy)
	{
		UStaticMesh* FarMesh = TreeFar[Index]->GetStaticMesh();
		const float FarHeight = FarMesh ? FMath::Max(100.f, float(FarMesh->GetBounds().BoxExtent.Z * 2.0)) : MeshHeight;
		const float K = 0.85f * MeshHeight / FarHeight;
		*OutProxy = FTransform(Rot, At, FVector(ScaleXY * K, ScaleXY * K, Scale * K));
	}
	return FTransform(Rot, At, FVector(ScaleXY, ScaleXY, Scale));
}

int32 ALakeTerrainActor::TileComponent(int32 Tile, uint8 Band, int32 Model)
{
	const int32 Key = (Tile * 4 + Band) * TreeModels.Num() + Model;
	if (const int32* Found = TileComps.Find(Key)) return *Found;
	// World objects in tiles (docs/world-object-tiles): a tile component of this band and model that emptied behind the
	// camera is taken first (reuse, never rebuild: a long sail turns the same few over).
	if (TArray<int32>* Free = FreeTileComps.Find(int32(Band) * TreeModels.Num() + Model); Free && Free->Num() > 0)
	{
		const int32 Reused = Free->Pop(EAllowShrinking::No);
		TileComps.Add(Key, Reused);
		return Reused;
	}
	// A clone of the band's template component (TreeMid / TreeFar: mesh, lighting, shadow, cull and custom-data settings).
	UInstancedStaticMeshComponent* Template = Band == 2 ? TreeMid[Model].Get() : TreeFar[Model].Get();
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_NoFlags, Template);
	C->ClearInstances();
	SailingObjects::ClearClonedPlacement(C);   // the template's own placement is the actor's; KeepWithActor gives it again
	C->SetRemoveSwap();
	// Bounds far past r.SceneCulling.MaxCellSize (10.5 km), as the lake-wide band components had: the renderer then
	// leaves the tile's crowns out of its culling hierarchy and culls them per instance on the GPU. Hashed into the
	// hierarchy, the tiles' 294,000 crowns cost the render thread 0.3 ms a frame (SceneCulling_Update_FinalizeAndClear on
	// the 4090) with the GPU no faster. A tile can hold a single tree, hence the large scale.
	C->SetBoundsScale(2000.f);
	KeepWithActor(C);
	C->RegisterComponent();
	const int32 Id = TreeComps.Add(C);
	CompTrees.AddDefaulted();
	CompPlacedAt.Add(FVector2D::ZeroVector);
	TileComps.Add(Key, Id);
	return Id;
}

void ALakeTerrainActor::UpdateModelTrees(const FVector2D& Camera)
{
	if (TreeModels.Num() == 0 || ModelTrees.Num() == 0) return;
	// A tile component placed from more than 2 km away gets fresh transforms, one component a frame: the far trees keep
	// the curvature drop they were placed with, which drifts by a pixel at the far crowns' range after a few km.
	if (TreeBand.Num() == ModelTrees.Num() && TreeComps.Num() > TreeModels.Num())
	{
		for (int32 Tries = 0; Tries < 64; ++Tries)
		{
			DriftCursor = (DriftCursor + 1) % (TreeComps.Num() - TreeModels.Num());
			const int32 Id = TreeModels.Num() + DriftCursor;
			if (FVector2D::Distance(CompPlacedAt[Id], Camera) < 2000.0 || CompTrees[Id].Num() == 0) continue;
			TArray<FTransform> X;
			X.Reserve(CompTrees[Id].Num());
			for (const int32 T : CompTrees[Id]) X.Add(TreeTransform(ModelTrees[T], false, Camera, nullptr));
			TreeComps[Id]->BatchUpdateInstancesTransforms(0, SailingFrame::ToWorldTransforms(GetWorld(), X), true, false, true);   // a teleport: static instances keep no previous transforms
			CompPlacedAt[Id] = Camera;
			break;
		}
	}
	// Visual V6: leaf-card trees near the camera (alpha-masked Nanite is costly over many pixels), the opaque far
	// crowns beyond; regrouped when the camera has moved a quarter of the near radius.
	if (FVector2D::Distance(Camera, TreeCenter) < FMath::Max(100.0, 0.25 * NearTreesM())) return;
	TreeCenter = Camera;
	// T1 follow-up (the D3D12 regroup traces): clearing and re-adding every tree at each regroup made it a 210 ms frame
	// on the 4090, 80 ms of game thread and 116 ms of the renderer re-adding every mid and far crown to the distance-field
	// scene. Now only the trees that cross a band's edge move, and only their tiles' components change.
	if (TreeBand.Num() != ModelTrees.Num())
	{
		for (UInstancedStaticMeshComponent* C : TreeComps) if (C) C->ClearInstances();
		for (UInstancedStaticMeshComponent* C : TreeProxy) C->ClearInstances();
		const TArray<TObjectPtr<UInstancedStaticMeshComponent>> Keep = TreeComps;
		TreeComps.Reset();
		CompTrees.Reset();
		CompPlacedAt.Reset();
		for (UInstancedStaticMeshComponent* C : TreeModels)
		{
			C->SetRemoveSwap();
			TreeComps.Add(C);
			CompTrees.AddDefaulted();
			CompPlacedAt.Add(Camera);
		}
		for (UInstancedStaticMeshComponent* C : TreeProxy) C->SetRemoveSwap();
		// The tile components of a placement before (SetTreeFraction) go; the tiles are made again as trees enter them.
		for (const TPair<int32, int32>& P : TileComps) if (Keep.IsValidIndex(P.Value) && Keep[P.Value]) Keep[P.Value]->DestroyComponent();
		for (const TPair<int32, TArray<int32>>& P : FreeTileComps) for (const int32 Id : P.Value) if (Keep.IsValidIndex(Id) && Keep[Id]) Keep[Id]->DestroyComponent();
		FreeTileComps.Reset();
		TileComps.Reset();
		TreeTileIds.Reset();
		TreeTile.SetNumUninitialized(ModelTrees.Num());
		for (int32 T = 0; T < ModelTrees.Num(); ++T)
		{
			const FIntPoint Cell(FMath::FloorToInt32(ModelTrees[T].Position.X / kTreeTileM), FMath::FloorToInt32(ModelTrees[T].Position.Y / kTreeTileM));
			const int32* Found = TreeTileIds.Find(Cell);
			TreeTile[T] = Found ? *Found : TreeTileIds.Add(Cell, TreeTileIds.Num());
		}
		TreeBand.Init(0, ModelTrees.Num());
		TreeComp.Init(INDEX_NONE, ModelTrees.Num());
		TreeSlot.Init(INDEX_NONE, ModelTrees.Num());
	}
	// The trees leaving their component, then the ones entering one.
	const double R2 = FMath::Square(NearTreesM()), RM2 = FMath::Square(MidTreesM());
	// World streaming: on a streamed world the trees past the far crowns' cull (9 km) leave the components altogether
	// (band 0), so a long coast's trees do not pile up in them.
	// World objects in tiles: on every world now (the far crowns stop drawing at 9 km anyway), so the components hold only the
	// trees around the camera (-SailingWholeWorldObjects: the streamed worlds only, as before).
	const FWorldStreamer* St = GetStreamer();
	const double RF2 = (St && St->IsStreamed()) || SailingObjects::Enabled() ? FMath::Square(SailingObjects::TreeKeepM) : 1e300;
	TArray<int32> Movers;
	TArray<uint8> NewBands;
	for (int32 T = 0; T < ModelTrees.Num(); ++T)
	{
		const double D2 = FVector2D::DistSquared(ModelTrees[T].Position, Camera);
		const uint8 Band = D2 < R2 ? 1 : (D2 < RM2 && TreeMid.Num() > 0 ? 2 : (D2 < RF2 ? 3 : 0));
		if (Band != TreeBand[T]) { Movers.Add(T); NewBands.Add(Band); }
	}
	TSet<int32> Touched;   // tile components that lost trees: the empty ones go back to the pool below
	for (const int32 T : Movers)
	{
		const int32 Id = TreeComp[T];
		if (Id == INDEX_NONE) continue;
		if (Id >= TreeModels.Num()) Touched.Add(Id);
		TArray<int32>& S = CompTrees[Id];
		const int32 Slot = TreeSlot[T], Last = S.Num() - 1;
		TreeComps[Id]->RemoveInstance(Slot);
		// The near proxies mirror the leaf cards instance for instance, so they swap the same way.
		if (Id < TreeModels.Num() && TreeProxy.IsValidIndex(Id)) TreeProxy[Id]->RemoveInstance(Slot);
		if (Slot != Last) { S[Slot] = S[Last]; TreeSlot[S[Slot]] = Slot; }
		S.Pop(EAllowShrinking::No);
		TreeComp[T] = INDEX_NONE;
		TreeSlot[T] = INDEX_NONE;
	}
	// The entering trees go on the end of their component (one batch each), their custom data after them as one range:
	// both are queued through the instance data manager, no scene-proxy rebuild.
	struct FAdds { TArray<FTransform> X, Proxy; TArray<float> D; TArray<int32> Trees; };
	TMap<int32, FAdds> Adds;
	for (int32 Mv = 0; Mv < Movers.Num(); ++Mv)
	{
		const int32 T = Movers[Mv];
		const FTreeInstance& I = ModelTrees[T];
		const int32 Model = int32(I.Species) * 2 + I.Variant;
		const bool bNear = NewBands[Mv] == 1;
		TreeBand[T] = NewBands[Mv];
		if (NewBands[Mv] == 0) continue;   // out of reach: in no component
		const int32 Id = bNear ? Model : TileComponent(TreeTile[T], NewBands[Mv], Model);
		FAdds& A = Adds.FindOrAdd(Id);
		FTransform Proxy;
		const bool bProxy = bNear && TreeProxy.IsValidIndex(Model);
		A.X.Add(TreeTransform(I, bNear, Camera, bProxy ? &Proxy : nullptr));
		if (bProxy) A.Proxy.Add(Proxy);
		const FTreeLook Look = bTreeLooks ? TreeLookFor(I) : FTreeLook();
		A.D.Append({ Look.Tint, Look.Deciduous, Look.AutumnHue });
		A.Trees.Add(T);
	}
	for (TPair<int32, FAdds>& P : Adds)
	{
		UInstancedStaticMeshComponent* C = TreeComps[P.Key];
		FAdds& A = P.Value;
		SailingFrame::ToWorldTransforms(GetWorld(), A.X);   // made in the map frame; added in world space
		SailingFrame::ToWorldTransforms(GetWorld(), A.Proxy);
		const int32 First = C->GetInstanceCount();
		C->AddInstances(A.X, false, true);
		if (bTreeLooks && C->NumCustomDataFloats >= 3) C->SetCustomData(First, First + A.X.Num() - 1, TConstArrayView<float>(A.D), false);
		if (A.Proxy.Num() > 0) TreeProxy[P.Key]->AddInstances(A.Proxy, false, true);
		for (int32 K = 0; K < A.Trees.Num(); ++K) { TreeComp[A.Trees[K]] = P.Key; TreeSlot[A.Trees[K]] = First + K; CompTrees[P.Key].Add(A.Trees[K]); }
		if (C->GetInstanceCount() == A.X.Num()) CompPlacedAt[P.Key] = Camera;
	}
	if (SailingObjects::Enabled()) ReleaseEmptyTileComponents(Touched);
	if (Adds.Num() > 64) SAIL_LOG(Display, TEXT("Trees: %d components (%d tiles)"), TreeComps.Num(), TileComps.Num());
}

void ALakeTerrainActor::ReleaseEmptyTileComponents(const TSet<int32>& Touched)
{
	if (Touched.Num() == 0 || TreeModels.Num() == 0) return;
	TArray<int32> Empty;
	for (const TPair<int32, int32>& P : TileComps)
	{
		if (Touched.Contains(P.Value) && CompTrees.IsValidIndex(P.Value) && CompTrees[P.Value].Num() == 0) Empty.Add(P.Key);
	}
	for (const int32 Key : Empty)
	{
		const int32 Id = TileComps.FindAndRemoveChecked(Key);
		const int32 Model = Key % TreeModels.Num(), Band = (Key / TreeModels.Num()) % 4;
		FreeTileComps.FindOrAdd(Band * TreeModels.Num() + Model).Add(Id);
	}
}

int32 ALakeTerrainActor::GetTreeTileComponentsFree() const
{
	int32 N = 0;
	for (const TPair<int32, TArray<int32>>& P : FreeTileComps) N += P.Value.Num();
	return N;
}

void ALakeTerrainActor::KeepWithActor(USceneComponent* Component)
{
	// Only note a step here: the batched move is the tick's (a regroup that keeps many new crown tiles in one frame would
	// otherwise spend the frame's budget once per tile and move the whole step at once).
	NoteActorMove();
	// docs/tide-hitch: on a coast the kept components (the crowns' tiles and proxies, the houses, the kit tiles) move with every
	// 2 cm tide step; where the distance fields don't show they stay out of them (callers register after this).
	MarkTideFollower(Cast<UPrimitiveComponent>(Component), GetWorld());
	Component->SetRelativeTransform(Component->GetRelativeTransform() * GetActorTransform());   // where attaching would put it
	// The crown tiles turn over as the trees regroup (their clones are destroyed): on a lake nothing else walks the list,
	// so drop the dead entries whenever it has doubled since the last time.
	if (Kept.Num() >= KeptPruneAt)
	{
		PruneKept();
		KeptPruneAt = FMath::Max(64, 2 * Kept.Num());
	}
	Kept.Add(Component);
	KeptAtEach.Add(KeptAt);   // placed at the actor's transform now, which FollowActor just made KeptAt
}

void ALakeTerrainActor::PruneKept()
{
	check(KeptAtEach.Num() == Kept.Num());
	for (int32 I = Kept.Num() - 1; I >= 0; --I)
	{
		if (Kept[I].IsValid()) continue;
		Kept.RemoveAtSwap(I, 1, EAllowShrinking::No);
		KeptAtEach.RemoveAtSwap(I, 1, EAllowShrinking::No);
	}
}

void ALakeTerrainActor::NoteActorMove()
{
	const FVector At = GetActorLocation();
	if (At.Equals(KeptAt, 0.01)) return;
	KeptAt = At;
	bKeptLagging = true;
	PruneKept();
}

void ALakeTerrainActor::FollowActor()
{
	NoteActorMove();
	if (!bKeptLagging) return;
	// docs/tide-hitch: the step is spread over frames, a budget of instances a frame (the crown tiles hold most of them); a
	// component that alone is over the budget still moves whole. A few frames of 2 cm between the parts don't show.
	static int32 Budget = -1;
	static uint32 BudgetGen = MAX_uint32;
	if (BudgetGen != SailingArgs::Generation())
	{
		BudgetGen = SailingArgs::Generation();
		Budget = 20000;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingTideBatch="), Budget);
	}
	int64 Spent = 0;
	bool bAll = true;
	for (int32 I = 0; I < Kept.Num(); ++I)
	{
		if (KeptAtEach[I].Equals(KeptAt, 0.01)) continue;
		USceneComponent* C = Kept[I].Get();
		if (!C) continue;
		const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(C);
		const int64 Cost = Ism ? FMath::Max(1, Ism->GetInstanceCount()) : 1;
		if (Budget > 0 && Spent > 0 && Spent + Cost > Budget) { bAll = false; break; }
		// Not a move (a Static component refuses one, with a message-log warning each time): the offset path, as a world shift.
		C->ApplyWorldOffset(KeptAt - KeptAtEach[I], false);
		KeptAtEach[I] = KeptAt;
		Spent += Cost;
	}
	if (bAll) bKeptLagging = false;
}

void ALakeTerrainActor::ApplyWorldOffset(const FVector& InOffset, bool bWorldShift)
{
	Super::ApplyWorldOffset(InOffset, bWorldShift);   // the root and what is attached to it
	PruneKept();
	for (const TWeakObjectPtr<USceneComponent>& C : Kept) C->ApplyWorldOffset(InOffset, bWorldShift);
	for (FVector& A : KeptAtEach) A += InOffset;   // a lagging component keeps its lag
	KeptAt += InOffset;
}

void ALakeTerrainActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SAILING_PERF_SCOPE(Terrain);
	FollowActor();
	// Once, 8 s in: every instanced mesh in the world by owner and mesh (the render thread culls each instance).
	if (!bLoggedInstances && GetWorld()->GetTimeSeconds() > 8.0)
	{
		bLoggedInstances = true;
		TMap<FString, int64> By;
		int64 Total = 0;
		for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || !It->IsRegistered()) continue;
			const FString Key = FString::Printf(TEXT("%s/%s"), It->GetOwner() ? *It->GetOwner()->GetClass()->GetName() : TEXT("-"), It->GetStaticMesh() ? *It->GetStaticMesh()->GetName() : TEXT("-"));
			By.FindOrAdd(Key) += It->GetInstanceCount();
			Total += It->GetInstanceCount();
		}
		By.ValueSort([](int64 A, int64 B) { return A > B; });
		FString Top;
		int32 K = 0;
		for (const TPair<FString, int64>& P : By) { if (K++ >= 16) break; Top += FString::Printf(TEXT(" %s %lld;"), *P.Key, P.Value); }
		SAIL_LOG(Display, TEXT("World instances: %lld:%s"), Total, *Top);
		// And what is in the distance-field scene, by owner (components, instances): every tide step and re-centre resends
		// what moves of it (docs/recentre-hitch, docs/tide-hitch).
		TMap<FString, TPair<int64, int64>> InDF;
		int64 DFTotal = 0;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || !It->IsRegistered() || !It->bAffectDistanceFieldLighting || !It->GetStaticMesh()) continue;
			const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(*It);
			const int64 N = Ism ? Ism->GetInstanceCount() : 1;
			if (N == 0) continue;
			const FString Key = FString::Printf(TEXT("%s/%s"), It->GetOwner() ? *It->GetOwner()->GetClass()->GetName() : TEXT("-"),
				Ism ? (It->Mobility == EComponentMobility::Movable ? TEXT("movable ISM") : TEXT("ISM")) : (It->Mobility == EComponentMobility::Movable ? TEXT("movable mesh") : TEXT("mesh")));
			TPair<int64, int64>& V = InDF.FindOrAdd(Key, TPair<int64, int64>(0, 0));
			V.Key += 1;
			V.Value += N;
			DFTotal += N;
		}
		InDF.ValueSort([](const TPair<int64, int64>& A, const TPair<int64, int64>& B) { return A.Value > B.Value; });
		FString DFTop;
		for (const TPair<FString, TPair<int64, int64>>& P : InDF) DFTop += FString::Printf(TEXT(" %s %lld in %lld;"), *P.Key, P.Value.Value, P.Value.Key);
		SAIL_LOG(Display, TEXT("Distance-field instances: %lld:%s"), DFTotal, *DFTop);
	}
	const FLakeData* Lake = GetLake();
	if (!Lake) return;

	FVector Cam = FVector::ZeroVector;
	if (APlayerCameraManager* CM = UGameplayStatics::GetPlayerCameraManager(this, 0)) Cam = CM->GetCameraLocation();
	// World streaming: the camera in the map frame (the render origin moves; the world's data does not).
	const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), Cam);
	const double CamX = CamMap.X, CamY = CamMap.Y;
	// From altitude (docs/terrain-altitude): the camera's height above the datum past FarRing::AltitudeFreeM counts toward
	// the chunks' detail and cull distance. From a boat (and anything under 300 m up) nothing changes.
	const double CamZM = SailingFrame::ToMapCm(GetWorld(), Cam).Z / CmPerMeter;
	const bool bAloft = FarRing::AltitudePastFreeM(CamZM) > 0.0;
	// Aloft every chunk in the frame wants the coarsest step (a few hundred vertices), and a still from 16 km needs the
	// whole grid's 4,000 of them: build and upload them many at a time (from a boat the limits stay 4 and 3).
	const int32 MaxBuildsInFlight = bAloft ? kMaxBuildsInFlightAloft : kMaxBuildsInFlight;
	const int32 MaxUploadsPerFrame = bAloft ? kMaxUploadsPerFrameAloft : kMaxUploadsPerFrame;
	{
		const float WantCullCm = float(FMath::CeilToDouble(FarRing::ChunkCullM(CamZM) / 500.0) * 500.0 * CmPerMeter);
		if (WantCullCm != ChunkCullCm)
		{
			ChunkCullCm = WantCullCm;
			for (TPair<FIntPoint, TUniquePtr<FChunk>>& P : Chunks) if (P.Value->Mesh) P.Value->Mesh->SetCullDistance(ChunkCullCm);
		}
	}
	{ SAILING_PERF_SCOPE(Trees); UpdateTreeTiles(CamMap); DropTreeTiles(); UpdateModelTrees(CamMap); }
	UpdateFarRing(CamMap);   // inside the Terrain slice
	UpdateObjects(CamMap);   // and the houses' and docks' cells (docs/world-object-tiles)

	// Perf 1 fix 7: a chunk's wanted detail changes only as the camera moves, so look again after 20 m or half a second
	// (every frame while chunks are queued or building).
	const double Now = FPlatformTime::Seconds();
	const bool bLook = Pending > 0 || Building > 0 || FVector2D::Distance(CamMap, LodCamera) > 20.0 || Now - LodTime > 0.5;
	if (bLook)
	{
		LodCamera = CamMap;
		LodTime = Now;
		const int32 Unmade = UpdateChunkSet(*Lake, CamX, CamY, bAloft);
		// Wanted level of detail by distance to the camera; queue the closest chunks first.
		TArray<FChunk*> Order;
		Pending = Unmade;
		int32 InFlight = 0;
		for (TPair<FIntPoint, TUniquePtr<FChunk>>& P : Chunks)
		{
			FChunk& Ch = *P.Value;
			const double Size = Ch.Cells * Ch.Cell;
			const double CX = Ch.OriginX + 0.5 * Size, CY = Ch.OriginY + 0.5 * Size;
			const double D = FMath::Max(0.0, FVector2D::Distance(FVector2D(CX, CY), CamMap) - 0.5 * Size);
			// The detail goes by the distance with the camera's height past 300 m (the hand-over below stays across the map,
			// as M_FarLand's burial is).
			const double VD = FarRing::ChunkViewDistance(D, CamZM);
			Ch.ViewD = VD;
			// Wide World Rendering PR 1: past the cap (the far ring's inner edge, or 20 km) a chunk is out of the scene
			// altogether, not only culled (world streaming: past it by a margin, dropped).
			const bool bDrawn = FarRing::NearChunkDrawn(D, NearCapM);
			if (Ch.Mesh->GetVisibleFlag() != bDrawn) Ch.Mesh->SetVisibility(bDrawn);
			if (!bDrawn) { InFlight += Ch.bBuilding; continue; }
			// Steps of the 5 and 10 m grids by distance; a coarse tile (50 m offshore) is meshed at its own spacing.
			Ch.Wanted = Ch.Cell >= 20.0 ? 1 : (VD < 900.0 ? 1 : (VD < 2200.0 ? 2 : (VD < 5000.0 ? 4 : 8)));
			// Graphics G2: the 1 m lidar mesh on the shore near the camera (Step 0), where the chunk has detail tiles.
			if (VD < kFineTerrainM && Ch.bHasDetail) Ch.Wanted = 0;
			Ch.bShadow = VD < 2200.0;
			if (Ch.bBuilding) ++InFlight;
			if (Ch.Lod != Ch.Wanted && !Ch.bBuilding) { Order.Add(&Ch); ++Pending; }
		}
		Order.Sort([](const FChunk& A, const FChunk& B)
		{
			// Unbuilt chunks first (so the whole lake appears quickly at low detail), then nearest.
			const bool BuiltA = A.Lod >= 0, BuiltB = B.Lod >= 0;
			if (BuiltA != BuiltB) return !BuiltA;
			// Then finest first, and nearest first within a step: without the distance the chunks of one step came in the
			// map's order, so a half-built far ring of them was a checkerboard of holes (docs/terrain-altitude).
			if (A.Wanted != B.Wanted) return A.Wanted < B.Wanted;
			return A.ViewD < B.ViewD;
		});
		for (FChunk* ChP : Order)
		{
			if (InFlight >= MaxBuildsInFlight) break;
			FChunk& Ch = *ChP;
			// Aloft the extra builds are for the coarse steps only: a 1 m shore chunk is 16 MB while it builds.
			if (Ch.Wanted < 4 && InFlight >= kMaxBuildsInFlight) continue;
			FChunkSource Src;
			Src.Terrain = Lake->Terrain;   // a copy: shares the heights, keeps the tiles it saw
			Src.bGarrigue = Lake->IsGarrigue();
			if (!MownSource)
			{
				auto Mown = std::make_shared<SailingGround::FMownSource>();
				Mown->Build(*Lake);
				MownSource = Mown;
			}
			Src.Mown = MownSource;
			if (const FWorldStreamer* St = GetStreamer(); St && St->IsStreamed())
			{
				Src.Tile = St->GetTile(Ch.Tile);
				if (!Src.Tile) continue;   // dropped meanwhile
				const Sailing::FTileEntry& E = St->GetIndex().GetTiles()[Ch.Tile];
				Src.TileRow0 = Ch.Row * Ch.Cells - E.Row * E.Cells;
				Src.TileCol0 = Ch.Col * Ch.Cells - E.Col * E.Cells;
			}
			else
			{
				Src.GridRow0 = FMath::RoundToInt32((Ch.OriginX - Lake->Terrain.GetOriginX()) / Ch.Cell);
				Src.GridCol0 = FMath::RoundToInt32((Ch.OriginY - Lake->Terrain.GetOriginY()) / Ch.Cell);
			}
			Src.OriginX = Ch.OriginX;
			Src.OriginY = Ch.OriginY;
			Src.Cell = Ch.Cell;
			Src.Cells = Ch.Cells;
			Ch.bBuilding = true;
			const int32 Step = Ch.Wanted;
			Ch.Lod = -2 - Step; // marks the step being built
			const double Hide = HideBelow;
			Ch.Future = Async(EAsyncExecution::ThreadPool, [Src = MoveTemp(Src), Step, Hide]() { return BuildChunk(Src, Step, Hide); });
			++InFlight;
		}
		Building = InFlight;
	}
	if (Building == 0) return;

	// Upload finished chunks, a few per frame.
	int32 Uploads = 0, FineUploads = 0;
	for (TPair<FIntPoint, TUniquePtr<FChunk>>& P : Chunks)
	{
		FChunk& Ch = *P.Value;
		if (!Ch.bBuilding || !Ch.Future.IsReady()) continue;
		// Aloft the extra uploads are for the coarse steps only (Lod is -2 - the step while it builds).
		const bool bFine = -2 - Ch.Lod < 4;
		if (bFine && FineUploads >= kMaxUploadsPerFrame) continue;
		if (Uploads++ >= MaxUploadsPerFrame) break;
		FineUploads += bFine;
		// Consume moves the mesh out and frees the future's state: Get() copied it, and the future kept its own copy
		// until the chunk was rebuilt (a second 16 MB for a 1 m shore chunk; docs/budget/mac-soak-parked-2026-10-17.md).
		FChunkMesh M = Ch.Future.Consume();
		Ch.Mesh->ClearAllMeshSections();
		Ch.Mesh->CreateMeshSection_LinearColor(0, M.Vertices, M.Triangles, M.Normals, M.UV0, M.Colors, {}, false);
		Ch.Lod = -2 - Ch.Lod;
		// Only chunks within about 2 km cast shadows: farther, the shadows are under a pixel but every chunk is a
		// draw in each cascade (facing the shore with Galveston Bay's 4,000 chunks cost 15 fps on the render thread).
		if (Ch.Mesh->CastShadow != Ch.bShadow) Ch.Mesh->SetCastShadow(Ch.bShadow);
		Ch.bBuilding = false;
		--Building;
	}
}

const FWorldStreamer* ALakeTerrainActor::GetStreamer() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM && GM->GetStreamer().IsStarted() ? &GM->GetStreamer() : nullptr;
}

int32 ALakeTerrainActor::UpdateChunkSet(const FLakeData& Lake, double CamX, double CamY, bool bAloft)
{
	const FWorldStreamer* St = GetStreamer();
	if (!St) return 0;
	const uint32 Gen = St->GetGeneration();
	// Again when the camera has moved a quarter of a chunk or the resident tiles changed.
	if (Gen == ChunkGeneration && FVector2D::Distance(FVector2D(CamX, CamY), ChunkCamera) < 300.0) return 0;
	ChunkGeneration = Gen;
	ChunkCamera = FVector2D(CamX, CamY);
	const Sailing::FTileIndex& Index = St->GetIndex();
	// Made within the cap and a chunk's diagonal; dropped past it and 2 km more (the gap keeps a chunk on the edge from
	// coming and going), or when its tile is no longer resident.
	const double MakeM = NearCapM + 1900.0, DropM = NearCapM + 4000.0;
	const FLakeTerrain& T = Lake.Terrain;
	int32 Made = 0, Unmade = 0;
	// Components registered a look (a few hundred at the start, over a few frames); from altitude, where the whole grid is
	// in the frame at once, more (docs/terrain-altitude).
	const int32 MaxMadePerLook = bAloft ? 96 : 24;
	for (int32 K = 0; K < int32(Index.GetTiles().size()); ++K)
	{
		const Sailing::FTileEntry& E = Index.GetTiles()[K];
		if (!St->IsResident(K) || Index.DistanceTo(E, CamX, CamY) > MakeM) continue;
		const int32 Cells = FMath::Min(E.Cells, ChunkCellsFor(E.Cell));
		const int32 Per = FMath::Max(1, E.Cells / Cells);
		double TX0, TY0;
		Index.Corner(E, TX0, TY0);
		for (int32 SR = 0; SR < Per; ++SR)
			for (int32 SC = 0; SC < Per; ++SC)
			{
				const FIntPoint Key(E.Row * Per + SR, E.Col * Per + SC);
				if (Chunks.Contains(Key)) continue;
				const double OX = TX0 + SR * Cells * E.Cell, OY = TY0 + SC * Cells * E.Cell;
				// A whole grid's partial last tile: no chunk past the grid's last node.
				if (!St->IsStreamed() && (OX >= T.GetOriginX() + (T.GetRows() - 1) * E.Cell - 0.5 * E.Cell || OY >= T.GetOriginY() + (T.GetCols() - 1) * E.Cell - 0.5 * E.Cell)) continue;
				const double Size = Cells * E.Cell;
				const double D = FMath::Max(0.0, FVector2D::Distance(FVector2D(OX + 0.5 * Size, OY + 0.5 * Size), FVector2D(CamX, CamY)) - 0.5 * Size);
				if (D > MakeM || Made >= MaxMadePerLook) { if (D <= MakeM) ++Unmade; continue; }
				TUniquePtr<FChunk> Ch = MakeUnique<FChunk>();
				Ch->Tile = K;
				Ch->Row = Key.X;
				Ch->Col = Key.Y;
				Ch->Cells = Cells;
				Ch->Cell = E.Cell;
				Ch->OriginX = OX;
				Ch->OriginY = OY;
				Ch->bHasDetail = T.HasDetailIn(OX, OY, OX + Size, OY + Size);
				UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
				Mesh->SetupAttachment(RootComponent);
				Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Mesh->bUseAsyncCooking = true;
				Mesh->RegisterComponent();
				Mesh->SetMaterial(0, ChunkMaterial(Lake));
				// Past 20 km the land is a sliver on the horizon, under the haze; from altitude, farther (ChunkCullCm).
				Mesh->SetCullDistance(ChunkCullCm);
				Ch->Mesh = Mesh;
				Chunks.Add(Key, MoveTemp(Ch));
				++Made;
				++ChunksMade;
			}
	}
	// Dropped: out of reach, or its tile gone.
	TArray<FIntPoint> Drop;
	for (TPair<FIntPoint, TUniquePtr<FChunk>>& P : Chunks)
	{
		const FChunk& Ch = *P.Value;
		const double Size = Ch.Cells * Ch.Cell;
		const double D = FMath::Max(0.0, FVector2D::Distance(FVector2D(Ch.OriginX + 0.5 * Size, Ch.OriginY + 0.5 * Size), FVector2D(CamX, CamY)) - 0.5 * Size);
		if (D > DropM || !St->IsResident(Ch.Tile)) Drop.Add(P.Key);
	}
	for (const FIntPoint& Key : Drop)
	{
		TUniquePtr<FChunk>& Ch = Chunks[Key];
		if (Ch->bBuilding) { Ch->Future.Wait(); --Building; }
		if (Ch->Mesh) Ch->Mesh->DestroyComponent();
		Chunks.Remove(Key);
		++ChunksDropped;
	}
	if (Made > 0 || Drop.Num() > 0)
	{
		UE_LOG(LogSailing, Verbose, TEXT("Terrain chunks: %d made, %d dropped, %d now"), Made, Drop.Num(), Chunks.Num());
	}
	if (Made >= MaxMadePerLook) ChunkGeneration = 0;   // more to make: look again next time
	return Unmade;
}

int32 ALakeTerrainActor::GetFarTilesVisible() const
{
	int32 N = 0;
	for (const UStaticMeshComponent* C : FarTiles) N += C && C->GetVisibleFlag();
	return N;
}

void ALakeTerrainActor::UpdateFarRing(const FVector2D& Camera)
{
	FarLoader.Poll(Camera);
	const FFarRingData* Ring = FarLoader.Data();
	if (!Ring) return;
	if (FarTiles.Num() != Ring->Tiles.Num())
	{
		FarTiles.SetNum(Ring->Tiles.Num());
		if (FarMaterialBase)
		{
			const FLakeData* Lake = GetLake();
			const double ChunkM = Lake && Lake->Terrain.IsValid() ? GChunkCells * Lake->Terrain.GetCell() : 1280.0;
			FarMaterial = UMaterialInstanceDynamic::Create(FarMaterialBase, this);
			FarMaterial->SetScalarParameterValue(TEXT("InnerCm"), float(Ring->InnerM * CmPerMeter));
			FarMaterial->SetScalarParameterValue(TEXT("BandCm"), float(FarRing::BandEndM(Ring->InnerM, ChunkM) * CmPerMeter));
		}
	}
	// A few new tiles a frame (each is one static component; the meshes are already in memory).
	TArray<TPair<int32, UStaticMesh*>> Fresh;
	FarLoader.TakeArrived(Fresh);
	for (const TPair<int32, UStaticMesh*>& F : Fresh) FarArrived.Emplace(F.Key, TStrongObjectPtr<UStaticMesh>(F.Value));
	int32 Added = 0;
	TArray<TPair<int32, TStrongObjectPtr<UStaticMesh>>, TInlineAllocator<8>> NotReady;
	while (FarArrived.Num() > 0 && Added < 8)
	{
		const TPair<int32, TStrongObjectPtr<UStaticMesh>> A = FarArrived.Pop(EAllowShrinking::No);
		UStaticMesh* const Mesh = A.Value.Get();
		if (!Mesh || !FarTiles.IsValidIndex(A.Key) || FarTiles[A.Key]) continue;
		// Uncooked with a cold DDC the mesh can still be building; registering it then asserts on its render data. Next frame.
		FStaticMeshRenderData* RenderData = Mesh->IsCompiling() ? nullptr : Mesh->GetRenderData();
		if (!RenderData || !RenderData->IsInitialized())
		{
			NotReady.Add(A);
			continue;
		}
		const FFarRingTile& Tile = Ring->Tiles[A.Key];
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetRelativeLocation(FVector(Ring->TileOrigin(Tile) * CmPerMeter, 0.0));
		C->SetStaticMesh(Mesh);
		if (FarMaterial) C->SetMaterial(0, FarMaterial);
		// No shadows, not in the Lumen scene or the distance fields, not in ray tracing: at 8-40 km they are under the haze,
		// and each would cost shadow pages and scene updates.
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->bVisibleInRayTracing = false;
		C->bReceivesDecals = false;
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetVisibleFlag(FarRing::TileVisible(*Ring, Tile, Camera));
		KeepWithActor(C);   // Static: not attached (a Static child of the movable root is refused)
		C->RegisterComponent();
		FarTiles[A.Key] = C;
		++Added;
	}
	FarArrived.Append(NotReady);
	// The near chunks hand over once every tile is in (until then they draw to 20 km, so nothing goes missing).
	if (NearCapM != Ring->InnerM && FarLoader.IsDone() && FarArrived.Num() == 0)
	{
		NearCapM = Ring->InnerM;
		LodTime = -1e30;   // look at the chunks again now
		SAIL_LOG(Display, TEXT("Far ring: %d tiles in (%d failed), near terrain to %.0f km, longest game-thread call %.2f ms"),
			FarLoader.NumArrived(), FarLoader.NumFailed(), NearCapM / 1000.0, FarLoader.LongestCallMs());
	}
	// Tiles in or out of the band as the camera moves (whole tiles inside the burial or past the outer edge are left out);
	// world streaming: tiles past the loader's reach and another tile are dropped (and asked for again if it comes back).
	if (Added > 0 || FVector2D::Distance(Camera, FarCamera) > 250.0)
	{
		FarCamera = Camera;
		const double DropM = FarLoader.RequestM() + Ring->TileM;
		for (int32 K = 0; K < FarTiles.Num(); ++K)
		{
			UStaticMeshComponent* C = FarTiles[K];
			if (!C) continue;
			if (FarRing::TileDistance(*Ring, Ring->Tiles[K], Camera) > DropM)
			{
				C->DestroyComponent();
				FarTiles[K] = nullptr;
				FarLoader.Release(K);
				++FarDropped;
				continue;
			}
			const bool bShow = FarRing::TileVisible(*Ring, Ring->Tiles[K], Camera);
			if (C->GetVisibleFlag() != bShow) C->SetVisibility(bShow);
		}
	}
}

void ALakeTerrainActor::StartObjects()
{
	// World objects in tiles (docs/world-object-tiles): the cells around the launch spot are drawn now, as everything was
	// before; the rest come and go with the camera (UpdateObjects).
	bObjectsStarted = true;
	if (HouseCells.IsEmpty() && HouseTileStream.IsEmpty()) return;
	FVector2D At = FVector2D::ZeroVector;
	FLaunchSpot Spot;
	if (const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr; GM && GM->GetLaunchSpot(Spot)) At = FVector2D(Spot.X, Spot.Y);
	const double T0 = FPlatformTime::Seconds();
	HouseCells.Start(At);
	HouseTileStream.Start(At);
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	int32 AllCells = 0;
	for (int32 K = 0; K < HouseCells.NumKinds(); ++K) AllCells += HouseCells.CellsOf(K)->Num();
	SAIL_LOG(Display, TEXT("World objects: %d of %d house and dock cells drawn (%lld of %lld objects), %d of %d baked house tiles, around (%.0f, %.0f) in %.1f ms"),
		HouseCells.NumCellsLive(), AllCells, HouseCells.NumInstancesLive(), HouseCells.NumObjects(), HouseTileStream.NumLive(), HouseTileStream.NumTiles(), At.X, At.Y, Ms);
}

void ALakeTerrainActor::UpdateObjects(const FVector2D& Camera)
{
	if (!bObjectsStarted) return;
	const int32 Before = GetObjectCellsDropped();
	HouseCells.Update(Camera, 2);
	HouseTileStream.Update(Camera, 4);
	if (GetObjectCellsDropped() != Before)
	{
		SAIL_LOG(Display, TEXT("World objects: %d cells drawn, %d made and %d dropped so far, %d pooled components, %lld instances"),
			GetObjectCellsLive(), GetObjectCellsMade(), GetObjectCellsDropped(), GetObjectComponents(), GetObjectInstancesLive());
	}
}

UStaticMeshComponent* ALakeTerrainActor::MakeHouseTileComponent()
{
	// As SpawnKitTiles makes a baked tile's component (Static, kept with this actor: it follows the tide). Once the kept
	// classes are in (docs/tide-memory, PR #846) this is a USailingKeptMeshComponent, as the kit tiles there are.
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Static);
	C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KeepWithActor(C);   // marks it a tide follower too
	return C;
}

int32 ALakeTerrainActor::WorldTileOf(const FVector2D& P) const
{
	const FWorldStreamer* St = GetStreamer();
	if (!St) return INDEX_NONE;
	int32 Row = 0, Col = 0;
	St->GetIndex().TileOf(P.X, P.Y, Row, Col);
	return St->GetIndex().Find(Row, Col);
}

void ALakeTerrainActor::DropTreeTiles()
{
	// World objects in tiles (docs/world-object-tiles): on a streamed world the model trees of a height tile the streamer has
	// dropped (32 km behind the boat) are let go, and the tile is placed again if it comes back. Before, every tile's trees
	// stayed in the list for the rest of the sail, so a long passage kept them all.
	const FWorldStreamer* St = GetStreamer();
	if (!St || !St->IsStreamed() || !SailingObjects::Enabled() || TreeBand.Num() != ModelTrees.Num() || TreeWorldTile.Num() != ModelTrees.Num()) return;
	const double Now = FPlatformTime::Seconds();
	const bool bRetry = TreeDropRetryAt > 0.0 && Now >= TreeDropRetryAt;
	if (!bTreeDropCheck && !bRetry && St->GetGeneration() == TreeDropGeneration) return;
	bTreeDropCheck = false;
	TreeDropGeneration = St->GetGeneration();
	TreeDropRetryAt = 0.0;
	TSet<int32> Gone;
	for (const int32 K : TreeTilesPlaced) if (!St->IsResident(K)) Gone.Add(K);
	if (Gone.Num() == 0) return;
	// A tile with trees still in a component waits (the camera can be far from the boat: photo mode, a capture).
	TSet<int32> Busy;
	for (int32 T = 0; T < ModelTrees.Num(); ++T) if (TreeBand[T] != 0 && Gone.Contains(TreeWorldTile[T])) Busy.Add(TreeWorldTile[T]);
	for (const int32 K : Busy) Gone.Remove(K);
	if (Busy.Num() > 0) TreeDropRetryAt = Now + 1.0;
	if (Gone.Num() == 0) return;
	// Compacted in place; the trees in the components keep theirs through the renumbering (none of the dropped is in one).
	TArray<int32> NewIndex;
	NewIndex.Init(INDEX_NONE, ModelTrees.Num());
	int32 W = 0;
	for (int32 T = 0; T < ModelTrees.Num(); ++T)
	{
		if (Gone.Contains(TreeWorldTile[T])) continue;
		NewIndex[T] = W;
		if (W != T)
		{
			ModelTrees[W] = ModelTrees[T];
			TreeBand[W] = TreeBand[T];
			TreeComp[W] = TreeComp[T];
			TreeSlot[W] = TreeSlot[T];
			TreeTile[W] = TreeTile[T];
			TreeWorldTile[W] = TreeWorldTile[T];
		}
		++W;
	}
	const int32 Removed = ModelTrees.Num() - W;
	ModelTrees.SetNum(W);
	TreeBand.SetNum(W);
	TreeComp.SetNum(W);
	TreeSlot.SetNum(W);
	TreeTile.SetNum(W);
	TreeWorldTile.SetNum(W);
	for (TArray<int32>& InComp : CompTrees) for (int32& Tree : InComp) Tree = NewIndex[Tree];
	for (const int32 K : Gone) TreeTilesPlaced.Remove(K);
	TreesDropped += Removed;
	SAIL_LOG(Display, TEXT("Trees: %d let go with %d dropped tiles (%d model trees now, %d dropped so far)"), Removed, Gone.Num(), ModelTrees.Num(), TreesDropped);
}

void ALakeTerrainActor::RemoveTreesInHouses(const FLakeData& Lake, TArray<FTreeInstance>& Trees)
{
	if (Lake.Houses.Num() == 0) return;
	constexpr double Cell = 50.0;
	TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> Grid;
	for (int32 K = 0; K < Lake.Houses.Num(); ++K)
	{
		const FLakeHouse& H = Lake.Houses[K];
		Grid.FindOrAdd(FIntPoint(FMath::FloorToInt32(H.X / Cell), FMath::FloorToInt32(H.Y / Cell))).Add(K);
	}
	Trees.RemoveAll([&](const FTreeInstance& I)
	{
		const FIntPoint C(FMath::FloorToInt32(I.Position.X / Cell), FMath::FloorToInt32(I.Position.Y / Cell));
		for (int32 Dx = -1; Dx <= 1; ++Dx) for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			const auto* List = Grid.Find(C + FIntPoint(Dx, Dy));
			if (!List) continue;
			for (const int32 K : *List)
			{
				for (const FLakeHouse::FWing& W : Lake.Houses[K].Wings)
				{
					const double Yaw = FMath::DegreesToRadians(W.YawDeg);
					const double Dx2 = I.Position.X - W.X, Dy2 = I.Position.Y - W.Y;
					const double A = Dx2 * FMath::Cos(Yaw) + Dy2 * FMath::Sin(Yaw), B = -Dx2 * FMath::Sin(Yaw) + Dy2 * FMath::Cos(Yaw);
					if (FMath::Abs(A) < W.HalfLength + 2.0 && FMath::Abs(B) < W.HalfWidth + 2.0) return true;
				}
			}
		}
		return false;
	});
}

void ALakeTerrainActor::AddYardTrees(const FLakeData& Lake, TArray<FTreeInstance>& Trees, ETreeRegion Region)
{
	AddYardTrees(Lake, Lake.Terrain, Trees, Region, nullptr);
}

void ALakeTerrainActor::AddYardTrees(const FLakeData& Lake, const FLakeTerrain& Terrain, TArray<FTreeInstance>& Trees, ETreeRegion Region, const FBox2D* Within)
{
	// Near-shore phase 3 (audit item 7: the residential shore's trees repeat their species and sizes, the canopy one
	// height): young yard trees, a second height class (a third to two-thirds grown) under the lidar's mature crowns, one
	// to three round each full-detail house, most on the side toward the water (what the lake sees), from its lot's own palette (four on the lake, two on the coast: a street of
	// live oaks, a yard of cedar elms and sugarberry, cedars along a fence). None in a 6 m cell where a tree already stands.
	if (Lake.Houses.Num() == 0 || Region == ETreeRegion::Classic || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoYardTrees"))) return;
	struct FPick { ETreeSpecies Species; float Upto; };
	using S = ETreeSpecies;
	static const FPick Lake0[] = { { S::LiveOak, 0.35f }, { S::CedarElm, 0.6f }, { S::RedCedar, 0.75f }, { S::Sugarberry, 0.9f }, { S::PostOak, 1.f } };
	static const FPick Lake1[] = { { S::CedarElm, 0.4f }, { S::Sugarberry, 0.7f }, { S::LiveOak, 0.9f }, { S::RedCedar, 1.f } };
	static const FPick Lake2[] = { { S::RedCedar, 0.35f }, { S::LiveOak, 0.7f }, { S::PostOak, 1.f } };
	static const FPick Lake3[] = { { S::Sugarberry, 0.35f }, { S::CedarElm, 0.65f }, { S::BlackWillow, 0.85f }, { S::LiveOak, 1.f } };
	static const FPick Coast0[] = { { S::LiveOak, 0.5f }, { S::Sugarberry, 0.8f }, { S::SaltCedar, 1.f } };
	static const FPick Coast1[] = { { S::Sugarberry, 0.5f }, { S::LiveOak, 0.8f }, { S::CedarElm, 1.f } };
	const TArrayView<const FPick> LakeSets[] = { Lake0, Lake1, Lake2, Lake3 }, CoastSets[] = { Coast0, Coast1 };
	auto Hash = [](uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return X; };
	auto Rand = [&](uint32 Seed, uint32 K) { return float(Hash(Seed + K * 2654435761u) & 0xFFFFFF) / float(0xFFFFFF); };
	TSet<FIntPoint> Taken;
	auto CellOf = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt32(P.X / 6.0), FMath::FloorToInt32(P.Y / 6.0)); };
	for (const FTreeInstance& I : Trees) Taken.Add(CellOf(I.Position));
	const int32 Before = Trees.Num();
	for (const FLakeHouse& H : Lake.Houses)
	{
		if (!H.bFullDetail || H.bCommercial) continue;
		if (Within && !Within->IsInside(FVector2D(H.X, H.Y))) continue;
		const uint32 Seed = Hash(uint32(FMath::RoundToInt32(H.X * 10.0)) * 73856093u ^ uint32(FMath::RoundToInt32(H.Y * 10.0)) * 19349663u);
		const int32 N = 1 + int32(Rand(Seed, 1) * 2.4f);
		// Which way the water lies, if it's within 80 m.
		float WaterAz = -1.f;
		for (int32 D = 20; D <= 80 && WaterAz < 0.f; D += 20)
		{
			for (int32 A = 0; A < 8; ++A)
			{
				const double Az = A * UE_DOUBLE_PI / 4.0;
				if (Terrain.HeightAt(H.X + FMath::Cos(Az) * D, H.Y + FMath::Sin(Az) * D) < -0.05) { WaterAz = float(Az); break; }
			}
		}
		double Extent = 6.0;
		for (const FLakeHouse::FWing& W : H.Wings) Extent = FMath::Max(Extent, FVector2D::Distance(FVector2D(W.X, W.Y), FVector2D(H.X, H.Y)) + FMath::Max(W.HalfLength, W.HalfWidth));
		// The palette is the lot's: neighbours a few lots apart share one (a street's planting), by a 60 m cell.
		const uint32 Lot = Hash(uint32(FMath::FloorToInt32(H.X / 60.0)) * 92821u ^ uint32(FMath::FloorToInt32(H.Y / 60.0)) * 68917u);
		const TArrayView<const FPick> Set = Region == ETreeRegion::GulfCoast ? CoastSets[Lot % 2] : LakeSets[Lot % 4];
		for (int32 K = 0; K < N; ++K)
		{
			const float Az = WaterAz >= 0.f && Rand(Seed, 80 + K) < 0.65f ? WaterAz + (Rand(Seed, 10 + K) - 0.5f) * 2.f : 2.f * UE_PI * Rand(Seed, 10 + K);
			const float R = float(Extent) + 4.f + 10.f * Rand(Seed, 20 + K);
			const FVector2D P(H.X + FMath::Cos(Az) * R, H.Y + FMath::Sin(Az) * R);
			const double Ground = Terrain.HeightAt(P.X, P.Y);
			if (Ground < 0.5) continue;
			const FIntPoint C = CellOf(P);
			if (Taken.Contains(C)) continue;
			const float U = Rand(Seed, 30 + K);
			ETreeSpecies Species = Set.Last().Species;
			for (const FPick& Pk : Set) if (U <= Pk.Upto) { Species = Pk.Species; break; }
			if (Species == S::BlackWillow && Ground > 3.0) Species = S::CedarElm;   // willows only by the water
			FTreeInstance I;
			I.Position = P;
			I.Ground = float(Ground);
			float MinH, MaxH;
			TreeHeightRange(Species, MinH, MaxH);
			I.Species = Species;
			I.Height = FMath::Lerp(MinH, MaxH, Rand(Seed, 40 + K)) * (0.4f + 0.3f * Rand(Seed, 50 + K));
			I.Yaw = 360.f * Rand(Seed, 60 + K);
			I.Variant = uint8(Rand(Seed, 70 + K) < 0.5f ? 0 : 1);
			Trees.Add(I);
			Taken.Add(C);
		}
	}
	if (!Within) SAIL_LOG(Display, TEXT("Trees: %d young yard trees"), Trees.Num() - Before);
}

void ALakeTerrainActor::UpdateTreeTiles(const FVector2D& Camera)
{
	// World streaming: the model trees of each tile as it becomes resident, placed on a worker one tile at a time (the
	// canopy map near the water, as PlaceTreeInstances does over a whole grid; none where the lidar crowns stand or in a
	// house), and added to the trees the bands draw.
	const FWorldStreamer* St = GetStreamer();
	const FLakeData* Lake = GetLake();
	if (!St || !St->IsStreamed() || !Lake || TreeModels.Num() == 0) return;
	if (TreeTileJobTile != INDEX_NONE)
	{
		if (!TreeTileJob.IsReady()) return;
		TArray<FTreeInstance> New = TreeTileJob.Consume();
		TreeTilesPlaced.Add(TreeTileJobTile);
		// World objects in tiles: the trees remember their height tile, so they go with it (DropTreeTiles).
		const bool bTrack = TreeWorldTile.Num() == ModelTrees.Num() && SailingObjects::Enabled();
		if (bTrack)
		{
			for (int32 K = 0; K < New.Num(); ++K) TreeWorldTile.Add(TreeTileJobTile);
		}
		else TreeWorldTile.Reset();
		TreeTileJobTile = INDEX_NONE;
		bTreeDropCheck = true;
		if (New.Num() > 0 && TreeBand.Num() == ModelTrees.Num())
		{
			const int32 First = ModelTrees.Num();
			ModelTrees.Append(MoveTemp(New));
			TreeBand.SetNumZeroed(ModelTrees.Num());
			TreeComp.SetNum(ModelTrees.Num());
			TreeSlot.SetNum(ModelTrees.Num());
			TreeTile.SetNum(ModelTrees.Num());
			for (int32 T = First; T < ModelTrees.Num(); ++T)
			{
				TreeComp[T] = INDEX_NONE;
				TreeSlot[T] = INDEX_NONE;
				const FIntPoint Cell(FMath::FloorToInt32(ModelTrees[T].Position.X / kTreeTileM), FMath::FloorToInt32(ModelTrees[T].Position.Y / kTreeTileM));
				const int32* Found = TreeTileIds.Find(Cell);
				TreeTile[T] = Found ? *Found : TreeTileIds.Add(Cell, TreeTileIds.Num());
			}
			TreeCenter = FVector2D(1e12, 1e12);   // band them on the next regroup
		}
		else if (New.Num() > 0) ModelTrees.Append(MoveTemp(New));   // before the first regroup: banded with the rest
	}
	// The nearest resident tile not placed yet.
	const Sailing::FTileIndex& Index = St->GetIndex();
	int32 Next = INDEX_NONE;
	double Best = 1e300;
	for (int32 K = 0; K < int32(Index.GetTiles().size()); ++K)
	{
		if (!St->IsResident(K) || TreeTilesPlaced.Contains(K)) continue;
		const double D = Index.DistanceTo(Index.GetTiles()[K], Camera.X, Camera.Y);
		if (D < Best) { Best = D; Next = K; }
	}
	if (Next == INDEX_NONE) return;
	double X0, Y0;
	Index.Corner(Index.GetTiles()[Next], X0, Y0);
	const double TileM = Index.GetTileM();
	TreeTileJobTile = Next;
	const bool bObjects = SailingObjects::Enabled();
	TreeTileJob = Async(EAsyncExecution::ThreadPool, [Terrain = Lake->Terrain, Lake, X0, Y0, TileM, Fraction = TreeFraction, Band = CrownBand, Region = TreeRegionFor(Lake->FileName),
		Crowns = CrownsByTile, Tile = Next, bObjects]()
	{
		TArray<FTreeInstance> Out;
		const FLakeTerrain Window = Terrain.WindowAround(X0 + 0.5 * TileM, Y0 + 0.5 * TileM, 0.5 * TileM);
		PlaceTreeInstances(Window, Fraction, Out, Region);
		Out.RemoveAll([&](const FTreeInstance& I)
		{
			if (I.Position.X < X0 || I.Position.Y < Y0 || I.Position.X >= X0 + TileM || I.Position.Y >= Y0 + TileM) return true;
			return Band.IsValid() && Band->Contains(FIntPoint(FMath::FloorToInt32(I.Position.X / 100.0), FMath::FloorToInt32(I.Position.Y / 100.0)));
		});
		// World objects in tiles (docs/world-object-tiles): the tile's own lidar crowns, which the start placed only on the
		// tiles resident then.
		if (const TArray<int32>* Ids = Crowns.IsValid() ? Crowns->Find(Tile) : nullptr)
		{
			TArray<FLakeCrown> Mine;
			Mine.Reserve(Ids->Num());
			for (const int32 Id : *Ids) Mine.Add(Lake->Crowns[Id]);
			AppendCrownTrees(Window, Mine, Fraction, Out, Region);
		}
		RemoveTreesInHouses(*Lake, Out);
		// And the young yard trees round the tile's houses (the start's were kept on the resident tiles only).
		if (bObjects && Lake->Houses.Num() > 0)
		{
			const FBox2D Within(FVector2D(X0, Y0), FVector2D(X0 + TileM, Y0 + TileM));
			AddYardTrees(*Lake, Window, Out, Region, &Within);
		}
		return Out;
	});
}

void ALakeTerrainActor::PlaceTrees()
{
	const FLakeData* Lake = GetLake();
	if (!Lake) return;
	const FLakeTerrain& T = Lake->Terrain;
	TArray<FTreeInstance> Trees;
	// Graphics G6: the lidar's crowns where the G2 band has them (-SailingClassicTrees compares).
	// T2 species: each world's own mix (TreeRegionFor; -SailingClassicSpecies keeps V6's four species everywhere, to compare).
	const ETreeRegion Region = FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicSpecies")) ? ETreeRegion::Classic : TreeRegionFor(Lake->FileName);
	if (Lake->Crowns.Num() > 0 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicTrees"))) PlaceCrownTrees(T, Lake->Crowns, TreeFraction, Trees, Region);
	else PlaceTreeInstances(T, TreeFraction, Trees, Region);
	// Graphics G6: no tree inside a G2 house (the canopy grid only knew the OSM footprints).
	if (Lake->Houses.Num() > 0)
	{
		const int32 Before = Trees.Num();
		RemoveTreesInHouses(*Lake, Trees);
		SAIL_LOG(Display, TEXT("Trees: %d inside G2 houses removed"), Before - Trees.Num());
		AddYardTrees(*Lake, Trees, Region);
	}
	// World streaming: on a streamed world these are the trees of the tiles resident now; the others are placed as their
	// tiles arrive (UpdateTreeTiles).
	TreeWorldTile.Reset();
	if (const FWorldStreamer* St = GetStreamer(); St && St->IsStreamed())
	{
		// A placement again (SetTreeFraction): a tile's trees still on their way would come on top of these.
		if (TreeTileJobTile != INDEX_NONE) { TreeTileJob.Wait(); TreeTileJob = {}; TreeTileJobTile = INDEX_NONE; }
		TreeTilesPlaced.Reset();
		for (int32 K = 0; K < int32(St->GetIndex().GetTiles().size()); ++K) if (St->IsResident(K)) TreeTilesPlaced.Add(K);
		const bool bCrowns = Lake->Crowns.Num() > 0 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicTrees"));
		if (bCrowns)
		{
			TSharedPtr<TSet<FIntPoint>> Band = MakeShared<TSet<FIntPoint>>();
			for (const FLakeCrown& C : Lake->Crowns)
			{
				const FIntPoint Cell(FMath::FloorToInt32(C.X / 100.f), FMath::FloorToInt32(C.Y / 100.f));
				for (int32 Dx = -2; Dx <= 2; ++Dx) for (int32 Dy = -2; Dy <= 2; ++Dy) Band->Add(Cell + FIntPoint(Dx, Dy));
			}
			CrownBand = Band;
		}
		// World objects in tiles (docs/world-object-tiles): the crowns and yard trees are placed by height tile too. The ones
		// above stand everywhere on the coast; only the resident tiles' are kept now, and each other tile's are placed with its
		// canopy trees as it arrives (and let go when it is dropped: DropTreeTiles).
		if (SailingObjects::Enabled())
		{
			if (bCrowns)
			{
				TSharedPtr<TMap<int32, TArray<int32>>> ByTile = MakeShared<TMap<int32, TArray<int32>>>();
				for (int32 K = 0; K < Lake->Crowns.Num(); ++K)
				{
					const int32 Tile = WorldTileOf(FVector2D(Lake->Crowns[K].X, Lake->Crowns[K].Y));
					if (Tile != INDEX_NONE) ByTile->FindOrAdd(Tile).Add(K);
				}
				CrownsByTile = ByTile;
			}
			const int32 Before = Trees.Num();
			Trees.RemoveAll([&](const FTreeInstance& I) { return !TreeTilesPlaced.Contains(WorldTileOf(I.Position)); });
			SAIL_LOG(Display, TEXT("Trees: %d of %d on the %d resident tiles (the rest come with their tiles)"), Trees.Num(), Before, TreeTilesPlaced.Num());
			TreeWorldTile.Reserve(Trees.Num());
			for (const FTreeInstance& I : Trees) TreeWorldTile.Add(WorldTileOf(I.Position));
		}
	}

	// Visual V6 (Medium and High): Nanite trees built in Blender (eight species since T2 species, two variants each), swaying
	// in the wind (M_TreeLeaves / M_TreeBark read MPC_World). Low keeps the Phase 3 shapes.
	static const TCHAR* SpeciesNames[] = { TEXT("LiveOak"), TEXT("PostOak"), TEXT("CedarElm"), TEXT("RedCedar"), TEXT("Sugarberry"), TEXT("BlackWillow"),
		TEXT("Cottonwood"), TEXT("SaltCedar") };
	static_assert(UE_ARRAY_COUNT(SpeciesNames) == int32(ETreeSpecies::Count), "a model name per species");
	const bool bModelTrees = USailingSettings::Get()->Quality != ESailingQuality::Low;
	if (bModelTrees && TreeModels.Num() == 0)
	{
		// Passes: leaf cards near, opaque crowns with shadows to MidTreesM, opaque crowns without beyond (Graphics G6), and
		// T1's lighting-only crowns under the near leaf cards. -SailingNoTreeLight leaves the lighting without trees and
		// -SailingNoTreeLooks every tree its model's own green, upright (both compare).
		const bool bTreeLight = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoTreeLight"));
		// The Mac gate (#126): on High the crowns and proxies in the ray-tracing scene cost Metal's render thread 2 to 3.5 ms
		// a frame (GPU flat). Only Ultra (the desktop GPU) traces them; below it they are in Lumen's scene and the distance
		// fields only. -SailingTreeRayTracing=0|1 overrides, for measuring.
		int32 TreeRT = USailingSettings::Get()->Quality == ESailingQuality::Ultra ? 1 : 0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingTreeRayTracing="), TreeRT);
		const bool bTreeRayTracing = bTreeLight && TreeRT != 0;
		bTreeLooks = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoTreeLooks"));
		// Measuring (docs/budget/storm-high-2026-10-18.md): the looks without the lean or without the custom data, the
		// lighting without the proxies or without the mid and far crowns.
		bTreeLean = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoTreeLean"));
		const bool bTreeData = bTreeLooks && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoTreeData"));
		const bool bTreeProxies = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoTreeProxy"));
		const bool bCrownLight = bTreeLight && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoCrownLight"));
		for (int32 Pass = 0; Pass < (bTreeLight && bTreeProxies ? 4 : 3); ++Pass)
		{
			for (int32 S = 0; S < int32(ETreeSpecies::Count); ++S)
			{
				for (int32 V = 0; V < 2; ++V)
				{
					const FString Name = FString::Printf(TEXT("SM_%s_%d%s"), SpeciesNames[S], V, Pass >= 1 ? TEXT("_Far") : TEXT(""));
					if (Pass == 3)
					{
						// T1 (round 12: trees "lit evenly, the shoreline looks flat"): Lumen's scene had no trees at all (the leaf
						// cards cost 10 ms in it), so nothing shaded a crown's inside or the ground under it. These opaque crowns
						// stand in for the near trees in the lighting only: in ray tracing (Lumen on High and Ultra) and the
						// distance fields (Medium's software Lumen), never drawn, no shadow (the leaf cards cast that). Lumen takes
						// only primitives that affect indirect lighting into its scene, ray traced or not, so these do (an opaque
						// crown's few surface-cache cards, not a leaf card's thousands). A little smaller than the tree, so the
						// sunny outer leaves stay lit.
						UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this);
						// Static: a movable instanced primitive is re-culled as dynamic by the renderer every frame (scene culling's
						// IsOftenMoving), and the regroups only add and remove instances. The tiles cloned from these inherit it.
						P->SetMobility(EComponentMobility::Static);
						P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Trees/%s.%s"), *Name, *Name)));
						P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						// Hidden, but in the indirect lighting (kept out of the main pass instead, Lumen left them out too).
						P->SetHiddenInGame(true);
						P->bAffectIndirectLightingWhileHidden = true;
						P->SetCastShadow(false);
						P->bAffectDynamicIndirectLighting = true;
						P->bAffectDistanceFieldLighting = true;
						P->bVisibleInRayTracing = bTreeRayTracing;
						P->SetCullDistances(0, (NearTreesM() + 200.0) * 100.0);
						KeepWithActor(P);   // Static: not attached (a Static child of the movable root is refused)
						P->RegisterComponent();
						TreeProxy.Add(P);
						continue;
					}
					UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Trees/%s.%s"), *Name, *Name));
					UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
					C->SetMobility(EComponentMobility::Static);   // as the proxies above
					C->SetStaticMesh(Mesh);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					// Out of Lumen's scene and ray tracing: capturing thousands of leaf cards into Lumen's surface cache
					// cost 10 ms; the trees still take Lumen's lighting.
					// T1: the opaque mid and far crowns are cheap occluders, so the lighting sees them (Lumen's scene: ray tracing
					// on High and Ultra, distance fields on Medium): their insides and the ground under them darken. The leaf
					// cards stay out.
					C->bAffectDynamicIndirectLighting = bCrownLight && Pass >= 1;
					C->bAffectDistanceFieldLighting = bCrownLight && Pass >= 1;
					C->bVisibleInRayTracing = bTreeRayTracing && Pass >= 1;
					// T1: each tree's tint, autumn turn and autumn colour (FTreeLook) for M_TreeLeaves / M_TreeCrown (without
					// them the materials take their defaults: the model's green, no season).
					C->NumCustomDataFloats = bTreeData ? 3 : 0;
					// Shadows (virtual shadow maps), cached as if still: the sway never re-renders the trees' shadow
					// pages (thousands of swaying trees would invalidate the cache every frame).
					// Graphics G6: the far band casts none (-SailingFarTreeShadows=1 to compare).
					int32 FarShadows = 0;
					FParse::Value(SailingArgs::Dev(), TEXT("SailingFarTreeShadows="), FarShadows);
					C->SetCastShadow(Pass < 2 || FarShadows != 0);
					C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
					C->SetCullDistances(0, (Pass == 0 ? NearTreesM() + 200.0 : (Pass == 1 ? MidTreesM() + 200.0 : 9000.0)) * 100.0);
					C->SetWorldPositionOffsetDisableDistance(int32((Pass == 0 ? NearTreesM() : 1500.0) * 100.0));
					KeepWithActor(C);   // Static: not attached (a Static child of the movable root is refused)
					C->RegisterComponent();
					(Pass == 0 ? TreeModels : (Pass == 1 ? TreeMid : TreeFar)).Add(C);
				}
			}
		}
	}
	if (bModelTrees && TreeModels.Num() > 0)
	{
		ModelTrees = MoveTemp(Trees);
		TreeCenter = FVector2D(1e12, 1e12); // rebuilt around the camera on the next tick
		TreeBand.Reset();                   // every band, not only the trees crossing an edge
		bTreesPlaced = true;
		SAIL_LOG(Display, TEXT("Trees: %d (Nanite models; leaf cards within %.0f m)"), ModelTrees.Num(), NearTreesM());
		return;
	}

	if (TreeMeshes.Num() == 0)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		const TPair<UStaticMesh*, FLinearColor> Kinds[] = {
			{ Sphere, FLinearColor(0.11f, 0.17f, 0.06f) },  // post oak
			{ Sphere, FLinearColor(0.14f, 0.21f, 0.07f) },  // cedar elm
			{ Cone, FLinearColor(0.06f, 0.11f, 0.06f) },    // eastern red cedar
			{ Cylinder, FLinearColor(0.18f, 0.13f, 0.09f) } // trunks
		};
		for (const auto& K : Kinds)
		{
			UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
			H->SetupAttachment(RootComponent);
			H->SetStaticMesh(K.Key);
			H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			H->SetCastShadow(false);
			H->SetCullDistances(0, 9000 * 100);
			H->RegisterComponent();
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
			Mid->SetVectorParameterValue(TEXT("Color"), K.Value);
			H->SetMaterial(0, Mid);
			TreeMeshes.Add(H);
		}
	}
	// Low: the Phase 3 shapes (spheres and cones) at the same places.
	TArray<FTransform> Oak, Elm, Cedar, Trunk;
	for (const FTreeInstance& I : Trees)
	{
		const float Height = I.Height;
		const FVector Base(I.Position.X * CmPerMeter, I.Position.Y * CmPerMeter, I.Ground * CmPerMeter);
		if (I.Species == ETreeSpecies::RedCedar)
		{
			Cedar.Add(FTransform(FRotator::ZeroRotator, Base + FVector(0, 0, Height * 50.f), FVector(Height * 0.35f, Height * 0.35f, Height)));
		}
		else
		{
			const bool bOak = I.Species != ETreeSpecies::CedarElm;
			const float W = I.Crown > 0.f ? FMath::Clamp(I.Crown * 2.f, Height * 0.45f, Height * 1.2f) : Height * (bOak ? 0.9f : 0.7f);
			(bOak ? Oak : Elm).Add(FTransform(FRotator::ZeroRotator, Base + FVector(0, 0, Height * 60.f), FVector(W, W, Height * 0.7f)));
			Trunk.Add(FTransform(FRotator::ZeroRotator, Base + FVector(0, 0, Height * 20.f), FVector(0.4f, 0.4f, Height * 0.4f)));
		}
	}
	TreeMeshes[0]->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Oak), false, true);
	TreeMeshes[1]->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Elm), false, true);
	TreeMeshes[2]->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Cedar), false, true);
	TreeMeshes[3]->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Trunk), false, true);
	SAIL_LOG(Display, TEXT("Trees: %d oak, %d cedar elm, %d red cedar"), Oak.Num(), Elm.Num(), Cedar.Num());
	bTreesPlaced = true;
}

void ALakeTerrainActor::PlaceReeds()
{
	const FLakeData* Lake = GetLake();
	if (!Lake || USailingSettings::Get()->Quality == ESailingQuality::Low || ReedModels.Num() > 0 || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoReeds"))) return;
	// Realism audit 10 (docs/realism-audit-1022): the shore's edge was clean, trees standing straight out of mown grass to
	// the water. Besides the cattails and rushes: rank bank grass and weeds where the mowing stops (SM_Reeds_2) and green weed
	// floating in the shallows along the edge (SM_Reeds_3), both optional (an older import has neither).
	// pc/far-shore-relief (realism audit 1023 item 8): past those plants' 250 m the bank met the water in a clean line (a tint
	// was under a level there). SM_Reeds_4 is a far stand-in, ragged weed and scrub cards along the waterline to 1.1 km on
	// High and Ultra; M_FarWeed dithers it in from 120 to 170 m (the g5-shore view's banks are 150-250 m off: the bank grass is a
	// pixel or two tall there and left the line clean).
	UStaticMesh* Meshes[5] = { LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Props/SM_Reeds_0.SM_Reeds_0")),
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Props/SM_Reeds_1.SM_Reeds_1")),
		Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/World/Props/SM_Reeds_2.SM_Reeds_2"), nullptr, LOAD_NoWarn | LOAD_Quiet)),
		Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/World/Props/SM_Reeds_3.SM_Reeds_3"), nullptr, LOAD_NoWarn | LOAD_Quiet)),
		USailingSettings::Get()->Quality >= ESailingQuality::High && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoFarWeed"))
			? Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/World/Props/SM_Reeds_4.SM_Reeds_4"), nullptr, LOAD_NoWarn | LOAD_Quiet)) : nullptr };
	if (!Meshes[0] || !Meshes[1]) return;
	const FLakeTerrain& T = Lake->Terrain;
	// Every grid node: gentle ground from 0.4 m under the water to 0.6 m above it, in patches
	// (a low-frequency field gates them, so coves fill and open banks stay bare), clear of the club's marina.
	const int32 Step = 1;
	auto Hash = [](uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return X; };
	TArray<FTransform> Out[5];
	// The coasts' 10 m grid would put four times the lake's clumps along Galveston's marshes: thin them to the lake's spacing.
	const bool bCoarse = T.GetCell() >= 9.99;
	// pc/shore-residential (docs/near-shore-audit): a lakefront lot is mown to its bulkhead. No cattails or rushes within 50 m
	// of a house in the full-detail band (they stood alone on the lawns), and bank grass only at the waterline there.
	TSet<FIntPoint> Mown;
	for (const FLakeHouse& Hs : Lake->Houses)
	{
		if (!Hs.bFullDetail || Hs.bCommercial) continue;
		const FIntPoint Cell(FMath::FloorToInt32(Hs.X / 25.0), FMath::FloorToInt32(Hs.Y / 25.0));
		for (int32 Dx = -2; Dx <= 2; ++Dx) for (int32 Dy = -2; Dy <= 2; ++Dy) Mown.Add(Cell + FIntPoint(Dx, Dy));
	}
	for (int32 R = 4; R < T.GetRows() - 4; R += Step)
	{
		for (int32 C = 4; C < T.GetCols() - 4; C += Step)
		{
			const double H = T.NodeHeight(R, C);
			if (H < -0.4 || H > 1.2) continue;
			const double Slope = FMath::Max(FMath::Abs(T.NodeHeight(R + 1, C) - T.NodeHeight(R - 1, C)), FMath::Abs(T.NodeHeight(R, C + 1) - T.NodeHeight(R, C - 1))) / (2.0 * T.GetCell());
			// The water's edge: open water within three cells (15 m on the lake), land within two (the shallows' side).
			const double Wet3 = FMath::Min(FMath::Min(T.NodeHeight(R + 3, C), T.NodeHeight(R - 3, C)), FMath::Min(T.NodeHeight(R, C + 3), T.NodeHeight(R, C - 3)));
			const double Dry2 = FMath::Max(FMath::Max(T.NodeHeight(R + 2, C), T.NodeHeight(R - 2, C)), FMath::Max(T.NodeHeight(R, C + 2), T.NodeHeight(R, C - 2)));
			const double X = T.GetOriginX() + R * T.GetCell(), Y = T.GetOriginY() + C * T.GetCell();
			if (X * X + Y * Y < 350.0 * 350.0) continue;
			const bool bMown = Mown.Contains(FIntPoint(FMath::FloorToInt32(X / 25.0), FMath::FloorToInt32(Y / 25.0)));
			const double Patch = FMath::Sin(X * 0.011 + FMath::Sin(Y * 0.007) * 2.0) * FMath::Sin(Y * 0.013 + FMath::Sin(X * 0.005) * 2.0);
			const uint32 Hh = Hash(uint32(R) * 73856093u ^ uint32(C) * 19349663u);
			auto Scatter = [&](int32 Kind, int32 N, double MinZ, double ZOverride, float S0, float S1, uint32 Salt)
			{
				for (int32 K = 0; K < N; ++K)
				{
					const uint32 Hk = Hash(Hh + (K + Salt) * 2654435761u);
					const double Dx = (((Hk & 255) / 255.0) - 0.5) * T.GetCell() * Step, Dy = ((((Hk >> 8) & 255) / 255.0) - 0.5) * T.GetCell() * Step;
					const double Z = ZOverride > -1e8 ? ZOverride : FMath::Max(T.HeightAt(X + Dx, Y + Dy), MinZ);
					const float S = S0 + (S1 - S0) * ((Hk >> 16) & 255) / 255.f;
					Out[Kind].Add(FTransform(FRotator(0.f, ((Hk >> 24) & 255) * 1.41f, 0.f), FVector(X + Dx, Y + Dy, Z) * CmPerMeter, FVector(S)));
				}
			};
			// Cattails and rushes, as before (gentle ground to 0.6 m, at the edge, in patches); realism audit 10: up to a
			// 0.3 slope (it had been 0.2: the lake's coves have steeper clay banks, and they stood bare).
			if (!bMown && H <= 0.6 && Slope <= 0.3 && !(H > -0.05 && Wet3 > -0.05) && Patch >= -0.1 && (Hh & 1023) <= (bCoarse ? 260u : 760u))
			{
				Scatter(H < 0.05 ? 0 : int32((Hh >> 10) & 1), 2, -0.35, -1e9, 0.75f, 1.3f, 0);
			}
			// Bank grass: the band from the waterline to 1.2 m up, on banks up to a 0.6 slope, near open water; everywhere
			// along the shore but thinner outside the patches (where the mowers reach the water).
			if (Meshes[2] && H >= -0.02 && (!bMown || H < 0.25) && Slope <= 0.6 && Wet3 < -0.05 && (Hh >> 12 & 1023) <= (bCoarse ? 300u : (Patch >= -0.1 ? 960u : 620u)))
			{
				// (A dense strip at the waterline, sparse higher up the bank: a tuft every few metres read as nothing from the water.)
				Scatter(2, H < 0.6 ? (bCoarse ? 4 : 8) : 2, -0.05, -1e9, 0.9f, 1.7f, 7);
			}
			// Weed in the shallows just off the edge (land within two cells), floating at the surface, in patches.
			if (Meshes[3] && H < -0.03 && H > -0.4 && Dry2 > 0.0 && Patch >= 0.05 && (Hh >> 22 & 1023) <= (bCoarse ? 200u : 520u))
			{
				Scatter(3, 1, 0.0, 0.004, 0.8f, 1.6f, 13);
			}
			// The far stand-in: a ragged strip along the shore at a waterline node, turned along the bank (across the slope), in
			// broken runs: about two nodes in three on the lake, and on the coasts' 10 m grid one in four, in patches (#285's
			// Mac gate: two per node over Galveston's marshes was 900,000 strips for a few pixels). (Nodes from 0.6 m under the water to 1.6 m up: on a
			// steep bank the 5 m grid has no node near the waterline itself.)
			if (Meshes[4] && H >= -0.6 && H <= 1.6 && Slope <= 2.0 && Wet3 < -0.05 && (Hh >> 4 & 1023) <= (bCoarse ? (Patch >= 0.0 ? 400u : 120u) : (Patch >= -0.3 ? 760u : 420u)))
			{
				const double Gx = T.NodeHeight(R + 1, C) - T.NodeHeight(R - 1, C), Gy = T.NodeHeight(R, C + 1) - T.NodeHeight(R, C - 1);
				const double Along = FMath::Atan2(Gy, Gx) + 0.5 * UE_DOUBLE_PI + (((Hh >> 14) & 255) / 255.0 - 0.5) * 0.5;
				// Slid down (or up) the slope to the waterline: the node can be a metre up a steep bank or out in the shallows.
				const double Gm = FMath::Sqrt(Gx * Gx + Gy * Gy), Rise = Gm / (2.0 * T.GetCell());
				const double Shift = Rise > 1e-3 ? FMath::Clamp((H - 0.05) / Rise, -1.5 * T.GetCell(), 1.5 * T.GetCell()) : 0.0;
				const double Wx = X - (Gm > 1e-6 ? Gx / Gm : 0.0) * Shift, Wy = Y - (Gm > 1e-6 ? Gy / Gm : 0.0) * Shift;
				{
					const double Off = (((Hh >> 22) & 255) / 255.0 - 0.5) * (bCoarse ? 4.0 : 1.5);
					const double Px = Wx + FMath::Cos(Along) * Off, Py = Wy + FMath::Sin(Along) * Off;
					const float Len = 1.0f + 0.3f * ((Hh >> 8) & 255) / 255.f, Tall = 0.7f + 0.6f * ((Hh >> 24) & 255) / 255.f;
					Out[4].Add(FTransform(FRotator(0.f, float(FMath::RadiansToDegrees(Along)), 0.f), FVector(Px, Py, FMath::Max(T.HeightAt(Px, Py), -0.08) - 0.02) * CmPerMeter, FVector(Len, 1.f, Tall)));
				}
			}
		}
	}
	int32 WindSlots[3] = { -1, -1, -1 };	// slots swapped to their wind twins per kind (-1: not placed)
	for (int32 Kind = 0; Kind < 5; ++Kind)
	{
		if (!Meshes[Kind] || Out[Kind].Num() == 0) continue;
		// Hierarchical: a few hundred thousand clumps are culled by cluster, not one by one on the render thread.
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Meshes[Kind]);
		// Wet world (docs/wet-world/): cattails, rushes and the bank grass bend in the gust waves (MI_PlantWind_*); the floating
		// weed lies on the water and the far strips only shimmer (M_FarWeed's sheen), so they keep their materials.
		if (Kind <= 2) WindSlots[Kind] = SailingPlants::ApplyWind(C);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInRayTracing = false;
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		// (The grass and the weed are small: drawn to 250 m, and the weed casts no shadow, lying on the water.)
		// (The far stand-in to 1.1 km, unshadowed: a few pixels tall out there.)
		C->SetCullDistances(0, (Kind == 4 ? 1100.f : Kind >= 2 ? 250.f : 400.f) * 100.f);
		if (Kind >= 3) C->SetCastShadow(false);
		// Bounds cached, not rebuilt from 200,000 clumps (nor a navigation pass over them) when the actor moves: tide, re-centre.
		C->SetUseConservativeBounds(true);
		C->SetCanEverAffectNavigation(false);
		C->RegisterComponent();
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Out[Kind]), false, true);
		ReedModels.Add(C);
	}
	SAIL_LOG(Display, TEXT("Reeds: %d cattail, %d rush, %d bank grass, %d weed clumps and %d far strips (first at %s)"), Out[0].Num(), Out[1].Num(), Out[2].Num(), Out[3].Num(), Out[4].Num(),
		Out[0].Num() ? *(Out[0][Out[0].Num() / 2].GetLocation() / CmPerMeter).ToString() : TEXT("-"));
	// Wet world: which plants carry the bend (a kind left at 0 keeps its still material; docs/wet-world/).
	SAIL_LOG(Display, TEXT("Reeds wind twins: cattail %d of %d slots, rush %d of %d, bank grass %d of %d (range %.0f m, Nanite %d/%d/%d)"),
		WindSlots[0], Meshes[0] ? Meshes[0]->GetStaticMaterials().Num() : 0, WindSlots[1], Meshes[1] ? Meshes[1]->GetStaticMaterials().Num() : 0,
		WindSlots[2], Meshes[2] ? Meshes[2]->GetStaticMaterials().Num() : 0, SailingPlants::WindRangeM(),
		Meshes[0] ? int32(Meshes[0]->HasValidNaniteData()) : -1, Meshes[1] ? int32(Meshes[1]->HasValidNaniteData()) : -1, Meshes[2] ? int32(Meshes[2]->HasValidNaniteData()) : -1);
}

void ALakeTerrainActor::PlaceShoreEdges()
{
	const FLakeData* Lake = GetLake();
	if (!Lake || USailingSettings::Get()->Quality == ESailingQuality::Low || EdgeModels.Num() > 0 || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoShoreEdges"))) return;
	if (!ShoreEdgesOn(*Lake)) return;   // a lake region pack: the coasts keep their tile banks until they have a pack (WorldKit.h)
	// Shore Track C (docs/envloop/shore-edges): the shore had four edge types (a plain wall and kerb, riprap, painted "natural
	// bank" and "sand strip"). The kit pieces /Game/World/Edges/SM_Edge_<Type>_<n> (Tools/envloop/shore-edges/export_edges.py:
	// 4 m of shore each, x along it, +y toward the land, z = 0 the pool; three seeds a type) carry their own geometry and
	// M_ShoreEdge draws the water's marks from height (MPC_World PoolZ, HighZ, LowZ, WrackZ, Swash beside WaterZ). The lots'
	// walls follow HouseKit's waterline (the tile keeps the riprap); the natural shore is picked per grid node by slope and
	// fetch, the north-texas-lake pack's rules. Nothing is placed by hand outside the home club.
	static const TCHAR* Types[] = { TEXT("bulkhead"), TEXT("limestone"), TEXT("timber"), TEXT("claycut"), TEXT("gravel"), TEXT("mudflat"), TEXT("reedcove") };
	constexpr int32 Variants = 3;
	constexpr double PieceM = 4.0;
	TMap<FName, TArray<UStaticMesh*>> Meshes;
	int32 Loaded = 0;
	for (const TCHAR* T : Types)
	{
		FString Cap(T);
		Cap[0] = FChar::ToUpper(Cap[0]);
		TArray<UStaticMesh*>& List = Meshes.Add(FName(T));
		for (int32 N = 0; N < Variants; ++N)
		{
			const FString Path = FString::Printf(TEXT("/Game/World/Edges/SM_Edge_%s_%d.SM_Edge_%s_%d"), *Cap, N, *Cap, N);
			if (UStaticMesh* M = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))) { List.Add(M); ++Loaded; }
		}
	}
	if (Loaded == 0)
	{
		SAIL_LOG(Display, TEXT("Shore edges: no SM_Edge_* pieces imported (scripts/make-shore-edges.sh); the lots' kit banks are not drawn"));
		return;
	}
	auto Hash = [](uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return X; };
	TMap<FName, TArray<TArray<FTransform>>> Out;   // by type, then variant
	int32 Walls = 0, Natural = 0;
	// A piece from A to B with the land on the side away from Water: x along the shore (stretched to the segment), +y toward
	// the land (the kit's frame), at the pool datum plus a lot wall's Lift (the walls stand on the bank whatever the lake does).
	auto Lay = [&](FName Type, FVector2D A, FVector2D B, const FVector2D& Water, uint32 Seed, double Lift)
	{
		const TArray<UStaticMesh*>* List = Meshes.Find(Type);
		if (!List || List->Num() == 0) return;
		FVector2D T = B - A;
		const double L = T.Size();
		if (L < 0.5 || L > 4.5) return;
		T /= L;
		if (FVector2D::DotProduct(FVector2D(-T.Y, T.X), Water) > 0.0) { Swap(A, B); T = -T; }   // local +y must be the land
		const FVector2D Mid = 0.5 * (A + B);
		TArray<TArray<FTransform>>& Lists = Out.FindOrAdd(Type);
		Lists.SetNum(List->Num());
		Lists[Hash(Seed) % List->Num()].Add(FTransform(FRotator(0.f, float(FMath::RadiansToDegrees(FMath::Atan2(T.Y, T.X))), 0.f),
			FVector(Mid.X, Mid.Y, Lift) * CmPerMeter, FVector(float(L / PieceM), 1.f, 1.f)));
	};
	// 1. The developed lots' walls: straight along each lot (HouseKit's LotWallLine), lifted so the cap meets the lawn (Lift).
	TArray<FShoreEdgeRun> Runs;
	ShoreEdgeRuns(*Lake, Runs);
	for (const FShoreEdgeRun& Run : Runs)
	{
		for (int32 I = 0; I + 1 < Run.Points.Num(); ++I)
		{
			Lay(Run.Type, Run.Points[I], Run.Points[I + 1], Run.Water, Run.Seed + 7919u * I, Run.Lift);
			++Walls;
		}
	}
	// 2. The natural shore: at every grid node on the waterline outside the lots, the marina and the club, a type by the bank's
	// slope and the fetch across the water in front of it (pack.json placement.natural): a clay cut where a steep bank meets a
	// long fetch, gravel on a gentle exposed shore, a mud flat where the bed is nearly level, a reed cove in shelter. Rotated
	// along the shore (across the slope), a piece per node about two in three, so the line isn't continuous kit.
	const FLakeTerrain& T = Lake->Terrain;
	TSet<FIntPoint> Lots;
	for (const FLakeHouse& Hs : Lake->Houses)
	{
		if (!Hs.bFullDetail || Hs.bCommercial) continue;
		const FIntPoint Cell(FMath::FloorToInt32(Hs.X / 25.0), FMath::FloorToInt32(Hs.Y / 25.0));
		for (int32 Dx = -2; Dx <= 2; ++Dx) for (int32 Dy = -2; Dy <= 2; ++Dy) Lots.Add(Cell + FIntPoint(Dx, Dy));
	}
	const bool bCoarse = T.GetCell() >= 9.99;
	// Wet world (docs/wet-world/): the reed coves' cattails and rushes are Track B's clumps on the wind twins, stood here on each
	// cove piece (export_edges.py leaves the kit's baked stand-ins out: they could not bend). By kind: 0 cattail, 1 rush.
	TArray<FTransform> CoveReeds[2];
	UStaticMesh* CoveMeshes[2] = { nullptr, nullptr };
	// -SailingNoCoveReeds leaves the cove clumps out (measuring); -SailingCoveReedShadows=0 keeps them but without shadows.
	if (!FParse::Param(SailingArgs::Dev(), TEXT("SailingNoReeds")) && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoCoveReeds")))
	{
		CoveMeshes[0] = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/World/Props/SM_Reeds_0.SM_Reeds_0"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		CoveMeshes[1] = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/World/Props/SM_Reeds_1.SM_Reeds_1"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	auto StandCove = [&](const FVector2D& Mid, const FVector2D& Along, const FVector2D& Water, uint32 Seed)
	{
		// The kit's stand: 0.5 m of water to the bank, patchy; over the 4 m piece and from 4 m out to 3 m in, by the ground.
		for (int32 K = 0; K < 12; ++K)
		{
			const uint32 Hk = Hash(Seed + uint32(K) * 2654435761u);
			const double U = (((Hk & 1023) / 1023.0) - 0.5) * PieceM, V = ((Hk >> 10) & 1023) / 1023.0 * 7.0 - 4.0;
			const FVector2D Q = Mid + Along * U - Water * V;
			const double Z = T.HeightAt(Q.X, Q.Y);
			if (Z < -0.45 || Z > 0.5 || ((Hk >> 20) & 7) == 0) continue;
			const int32 Kind = Z < 0.05 ? 0 : 1;
			if (!CoveMeshes[Kind]) continue;
			const float S = 0.75f + 0.55f * ((Hk >> 23) & 255) / 255.f;
			CoveReeds[Kind].Add(FTransform(FRotator(0.f, float(Hash(Hk) & 255) * 1.41f, 0.f), FVector(Q.X, Q.Y, FMath::Max(Z, -0.35)) * CmPerMeter, FVector(S)));
		}
	};
	for (int32 R = 4; R < T.GetRows() - 4; ++R)
	{
		for (int32 C = 4; C < T.GetCols() - 4; ++C)
		{
			const double H = T.NodeHeight(R, C);
			if (H < -0.25 || H > 0.45) continue;
			const double X = T.GetOriginX() + R * T.GetCell(), Y = T.GetOriginY() + C * T.GetCell();
			if (X * X + Y * Y < 350.0 * 350.0) continue;
			if (Lots.Contains(FIntPoint(FMath::FloorToInt32(X / 25.0), FMath::FloorToInt32(Y / 25.0)))) continue;
			const double Gx = T.NodeHeight(R + 1, C) - T.NodeHeight(R - 1, C), Gy = T.NodeHeight(R, C + 1) - T.NodeHeight(R, C - 1);
			const double Gm = FMath::Sqrt(Gx * Gx + Gy * Gy);
			if (Gm < 1e-6) continue;
			const double Slope = Gm / (2.0 * T.GetCell());
			// Open water within three cells (the node is the edge, not a puddle on the bank).
			const double Wet3 = FMath::Min(FMath::Min(T.NodeHeight(R + 3, C), T.NodeHeight(R - 3, C)), FMath::Min(T.NodeHeight(R, C + 3), T.NodeHeight(R, C - 3)));
			if (Wet3 > -0.2) continue;
			const uint32 Hh = Hash(uint32(R) * 73856093u ^ uint32(C) * 19349663u ^ 0x5edcu);
			if ((Hh & 1023) > (bCoarse ? 340u : 680u)) continue;
			const FVector2D Water(-Gx / Gm, -Gy / Gm);   // downhill: toward the water
			const double Fetch = T.FetchToward(X, Y, FMath::Atan2(Water.Y, Water.X), 5000.0);
			FName Type;
			if (Slope < 0.034) Type = TEXT("mudflat");                           // under 1:30
			else if (Fetch < 300.0 && Slope < 0.15) Type = TEXT("reedcove");    // sheltered, shallow
			else if (Slope > 0.58 && Fetch > 1000.0) Type = TEXT("claycut");    // over 30 degrees, a long fetch
			else if (Slope < 0.17 && Fetch > 1000.0) Type = TEXT("gravel");     // gentle (under 1:6) and exposed
			else if (Slope > 0.58) Type = TEXT("claycut");                      // a steep bank in shelter: still a cut
			// A middling bank (1:6 to 30 degrees) stays bare terrain: the cut piece is 1.7 m tall over 2.5 m of depth,
			// so on a 17 degree bank its top stood a metre proud of the ground (a dark box under the I-30 bridge, Nov 20).
			else continue;
			// Slid down (or up) the slope to the waterline, as the far weed is, then laid across the slope.
			const double Shift = FMath::Clamp((H - 0.0) / Slope, -1.5 * T.GetCell(), 1.5 * T.GetCell());
			const FVector2D P(X + Water.X * Shift, Y + Water.Y * Shift);
			const FVector2D Along(-Water.Y, Water.X);
			Lay(Type, P - Along * 0.5 * PieceM, P + Along * 0.5 * PieceM, Water, Hh, 0.0);
			if (Type == TEXT("reedcove")) StandCove(P, Along, Water, Hh);
			++Natural;
		}
	}
	int32 Instances = 0;
	for (TPair<FName, TArray<TArray<FTransform>>>& Pair : Out)
	{
		const TArray<UStaticMesh*>& List = Meshes[Pair.Key];
		const bool bWall = Pair.Key == TEXT("bulkhead") || Pair.Key == TEXT("limestone") || Pair.Key == TEXT("timber");
		for (int32 V = 0; V < Pair.Value.Num(); ++V)
		{
			if (Pair.Value[V].Num() == 0) continue;
			UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this);
			Comp->SetupAttachment(RootComponent);
			Comp->SetStaticMesh(List[V]);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetMobility(EComponentMobility::Static);
			// The walls are seen from the water a long way off; the scatter (shells, sticks, slumped clay, reed clumps) is small.
			Comp->SetCullDistances(0, (bWall ? 1500.f : 300.f) * 100.f);
			Comp->bAffectDistanceFieldLighting = bWall;
			Comp->bVisibleInRayTracing = bWall;
			if (!bWall) Comp->bAffectDynamicIndirectLighting = false;
			Comp->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			Comp->SetUseConservativeBounds(true);
			Comp->SetCanEverAffectNavigation(false);
			Comp->RegisterComponent();
			Comp->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Pair.Value[V]), false, true);
			Instances += Pair.Value[V].Num();
			EdgeModels.Add(Comp);
		}
	}
	int32 CoveSwapped[2] = { 0, 0 };
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		if (!CoveMeshes[Kind] || CoveReeds[Kind].Num() == 0) continue;
		// As PlaceReeds' cattails and rushes: hierarchical, drawn to 400 m, on the wind twins.
		UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Comp->SetupAttachment(RootComponent);
		Comp->SetStaticMesh(CoveMeshes[Kind]);
		CoveSwapped[Kind] = SailingPlants::ApplyWind(Comp);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->bAffectDynamicIndirectLighting = false;
		Comp->bAffectDistanceFieldLighting = false;
		Comp->bVisibleInRayTracing = false;
		Comp->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		Comp->SetCullDistances(0, 400.f * 100.f);
		int32 CoveShadows = 1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCoveReedShadows="), CoveShadows) && CoveShadows == 0) Comp->SetCastShadow(false);
		Comp->SetUseConservativeBounds(true);
		Comp->SetCanEverAffectNavigation(false);
		Comp->RegisterComponent();
		Comp->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), CoveReeds[Kind]), false, true);
		EdgeModels.Add(Comp);
	}
	SAIL_LOG(Display, TEXT("Shore edges: %d pieces (%d lot wall segments in %d runs, %d natural shore nodes), %d of %d meshes; reed coves %d cattail and %d rush clumps (wind twins %d/%d)"),
		Instances, Walls, Runs.Num(), Natural, Loaded, int32(UE_ARRAY_COUNT(Types)) * Variants, CoveReeds[0].Num(), CoveReeds[1].Num(), CoveSwapped[0], CoveSwapped[1]);
}

void ALakeTerrainActor::PlaceUnderstory()
{
	const FLakeData* Lake = GetLake();
	// Near-shore phase 2 (docs/near-shore-audit/phase-2, audit item 4): the wooded shore was trees standing alone in mown
	// grass, with nothing between them. Under and around each lidar crown near the water: yaupon (evergreen, it takes the
	// shade) under the canopy, dogwood and coralberry thickets at the drip line where the light gets in, a sapling now and
	// then, a fallen trunk or a brush pile, and a snag at the water's edge. None in a yard (the houses' 50 m) or the marina.
	if (!Lake || Lake->Crowns.Num() == 0 || USailingSettings::Get()->Quality < ESailingQuality::High || UnderstoryModels.Num() > 0
		|| FParse::Param(SailingArgs::Dev(), TEXT("SailingNoUnderstory"))) return;
	enum EKind { Yaupon0, Yaupon1, Dogwood, Coralberry, Elm, Cedar, Log, Brush, Snag, NumKinds };
	static const TCHAR* Names[NumKinds] = { TEXT("Trees/SM_Shrub_0"), TEXT("Trees/SM_Shrub_1"), TEXT("Trees/SM_Shrub_2"), TEXT("Trees/SM_Shrub_3"),
		TEXT("Trees/SM_Sapling_0"), TEXT("Trees/SM_Sapling_1"), TEXT("Props/SM_Deadfall_0"), TEXT("Props/SM_Deadfall_1"), TEXT("Trees/SM_Snag_0") };
	UStaticMesh* Meshes[NumKinds];
	for (int32 K = 0; K < NumKinds; ++K)
	{
		const FString Path = FString::Printf(TEXT("/Game/World/%s.%s"), Names[K], *FPaths::GetBaseFilename(Names[K]));
		Meshes[K] = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
		if (!Meshes[K]) return;   // an older import (Tools/blender/build_understory.py)
	}
	const FLakeTerrain& T = Lake->Terrain;
	TSet<FIntPoint> Yards;
	for (const FLakeHouse& H : Lake->Houses)
	{
		const FIntPoint Cell(FMath::FloorToInt32(H.X / 25.0), FMath::FloorToInt32(H.Y / 25.0));
		for (int32 Dx = -2; Dx <= 2; ++Dx) for (int32 Dy = -2; Dy <= 2; ++Dy) Yards.Add(Cell + FIntPoint(Dx, Dy));
	}
	auto InYard = [&](double X, double Y) { return Yards.Contains(FIntPoint(FMath::FloorToInt32(X / 25.0), FMath::FloorToInt32(Y / 25.0))); };
	auto Hash = [](uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return X; };
	auto Rand = [&](uint32 Seed, uint32 K) { return float(Hash(Seed + K * 2654435761u) & 0xFFFFFF) / float(0xFFFFFF); };
	TArray<FTransform> Out[NumKinds];
	TArray<float> Data[NumKinds];
	auto Add = [&](int32 Kind, double X, double Y, float Scale, float Yaw, float Sink, uint32 Seed)
	{
		const double Z = T.HeightAt(X, Y);
		if (Z < 0.15 || InYard(X, Y)) return;
		Out[Kind].Add(FTransform(FRotator(0.f, Yaw, 0.f), FVector(X, Y, Z - Sink) * CmPerMeter, FVector(Scale)));
		// The trees' look (FTreeLook: tint, how deciduous, autumn hue): yaupon and cedar keep their green, dogwood and
		// coralberry turn russet-red, the elm sapling yellow.
		const bool bEvergreen = Kind == Yaupon0 || Kind == Yaupon1 || Kind == Cedar;
		Data[Kind].Append({ Rand(Seed, 91), bEvergreen ? 0.f : 0.4f + 0.6f * Rand(Seed, 92), Kind == Elm ? 0.75f + 0.25f * Rand(Seed, 93) : 0.12f * Rand(Seed, 93) });
	};
	int32 Crowns = 0;
	for (const FLakeCrown& C : Lake->Crowns)
	{
		if (!C.bFullDetail || C.X * C.X + C.Y * C.Y < 350.f * 350.f) continue;
		const double Ground = T.HeightAt(C.X, C.Y);
		if (Ground < 0.3 || Ground > 12.0 || InYard(C.X, C.Y)) continue;
		// The shore band: open water within 80 m (eight rays, 10 m steps), and which way it lies (the light side).
		double WaterD = 1e9;
		FVector2D ToWater(0.0, 0.0);
		for (int32 D = 10; D <= 80 && WaterD > 1e8; D += 10)
		{
			for (int32 A = 0; A < 8; ++A)
			{
				const FVector2D Dir(FMath::Cos(A * UE_DOUBLE_PI / 4.0), FMath::Sin(A * UE_DOUBLE_PI / 4.0));
				if (T.HeightAt(C.X + Dir.X * D, C.Y + Dir.Y * D) < -0.05) { WaterD = D; ToWater = Dir; break; }
			}
		}
		if (WaterD > 1e8) continue;
		++Crowns;
		const uint32 Seed = Hash(uint32(FMath::RoundToInt32(C.X * 10.f)) * 73856093u ^ uint32(FMath::RoundToInt32(C.Y * 10.f)) * 19349663u);
		const float R = FMath::Clamp(C.Radius, 2.f, 9.f);
		const float WaterAz = float(FMath::Atan2(ToWater.Y, ToWater.X));
		// Shrubs: about one per 12 m2 of crown, a third of them on the water side (the edge's light).
		const int32 N = FMath::Clamp(FMath::RoundToInt32(R * R * 0.26f), 2, 14);
		for (int32 K = 0; K < N; ++K)
		{
			const uint32 S = Hash(Seed + K * 7919u);
			const float Az = Rand(S, 2) < 0.35f ? WaterAz + (Rand(S, 3) - 0.5f) * 1.6f : 2.f * UE_PI * Rand(S, 1);
			const float Rr = R * (0.25f + FMath::Sqrt(Rand(S, 4)));
			const float U = Rand(S, 5);
			const int32 Kind = Rr < 0.8f * R ? (U < 0.4f ? Yaupon0 : (U < 0.75f ? Yaupon1 : (U < 0.9f ? Dogwood : Coralberry)))
				: (U < 0.2f ? Yaupon1 : (U < 0.6f ? Dogwood : Coralberry));
			Add(Kind, C.X + FMath::Cos(Az) * Rr, C.Y + FMath::Sin(Az) * Rr, 0.75f + 0.5f * Rand(S, 6), 360.f * Rand(S, 7), 0.08f, S);
		}
		// Brush between the trees: up to three thickets or saplings 3 to 15 m past the drip line, so a spit of spaced
		// crowns reads as a scrubby bank rather than trees on a lawn.
		const int32 Gap = int32(Rand(Seed, 41) * 3.99f);
		for (int32 K = 0; K < Gap; ++K)
		{
			const uint32 S = Hash(Seed + (K + 101) * 7919u);
			const float Az = 2.f * UE_PI * Rand(S, 1), Rr = R + 3.f + 12.f * Rand(S, 2), U = Rand(S, 3);
			Add(U < 0.45f ? Coralberry : (U < 0.8f ? Dogwood : (U < 0.9f ? Elm : Cedar)), C.X + FMath::Cos(Az) * Rr, C.Y + FMath::Sin(Az) * Rr,
				0.7f + 0.5f * Rand(S, 4), 360.f * Rand(S, 5), 0.08f, S);
		}
		// A sapling past the drip line on a crown in four, toward the light.
		if (Rand(Seed, 11) < 0.25f)
		{
			const float Az = WaterAz + (Rand(Seed, 12) - 0.5f) * 2.4f, Rr = R * (1.0f + 0.4f * Rand(Seed, 13));
			Add(C.bCedar || Rand(Seed, 14) < 0.35f ? Cedar : Elm, C.X + FMath::Cos(Az) * Rr, C.Y + FMath::Sin(Az) * Rr, 0.7f + 0.6f * Rand(Seed, 15),
				360.f * Rand(Seed, 16), 0.05f, Seed + 1);
		}
		// Dead wood under one crown in eight: a fallen trunk (sized to the tree) or a brush pile.
		if (Rand(Seed, 21) < 0.125f)
		{
			const float Az = 2.f * UE_PI * Rand(Seed, 22), Rr = R * 0.6f * Rand(Seed, 23);
			const bool bLog = Rand(Seed, 24) < 0.55f;
			Add(bLog ? Log : Brush, C.X + FMath::Cos(Az) * Rr, C.Y + FMath::Sin(Az) * Rr, bLog ? FMath::Clamp(C.Height / 14.f, 0.6f, 1.3f) : 0.8f + 0.5f * Rand(Seed, 25),
				360.f * Rand(Seed, 26), bLog ? 0.06f : 0.1f, Seed + 2);
		}
		// A snag at the water's edge on one crown in thirty (the drowned timber of a reservoir's banks).
		if (WaterD <= 30.0 && Rand(Seed, 31) < 0.033f)
		{
			Add(Snag, C.X + ToWater.X * (R + 2.0), C.Y + ToWater.Y * (R + 2.0), 0.8f + 0.5f * Rand(Seed, 32), 360.f * Rand(Seed, 33), 0.2f, Seed + 3);
		}
	}
	for (int32 Kind = 0; Kind < NumKinds; ++Kind)
	{
		if (Out[Kind].Num() == 0) continue;
		// As the reeds: hierarchical (clusters culled together), out of Lumen's scene and ray tracing, shadows cached as
		// static (the sway never re-renders their pages), bounds kept through the tide and re-centre moves.
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Meshes[Kind]);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInRayTracing = false;
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->NumCustomDataFloats = 3;
		// (Shrubs and saplings to 600 m, where they still fill the gaps under the crowns; dead wood lies low, to 300 m; the
		// snags' bare tops show to a kilometre.)
		C->SetCullDistances(0, (Kind == Snag ? 1000.f : (Kind == Log || Kind == Brush ? 300.f : 600.f)) * 100.f);
		C->SetWorldPositionOffsetDisableDistance(25000);
		C->SetUseConservativeBounds(true);
		C->SetCanEverAffectNavigation(false);
		C->RegisterComponent();
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Out[Kind]), false, true);
		static_cast<UInstancedStaticMeshComponent*>(C)->SetCustomData(0, Out[Kind].Num() - 1, TConstArrayView<float>(Data[Kind]), true);   // (the range form: HISM hides it)
		UnderstoryModels.Add(C);
	}
	SAIL_LOG(Display, TEXT("Understory: %d crowns by the water; %d yaupon, %d dogwood, %d coralberry, %d saplings, %d logs, %d brush piles, %d snags"), Crowns,
		Out[Yaupon0].Num() + Out[Yaupon1].Num(), Out[Dogwood].Num(), Out[Coralberry].Num(), Out[Elm].Num() + Out[Cedar].Num(), Out[Log].Num(), Out[Brush].Num(), Out[Snag].Num());
}

void ALakeTerrainActor::PlaceBuildings()
{
	const FLakeData* Lake = GetLake();
	if (!Lake) return;
	if (PlaceHouseModels(*Lake)) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const FLinearColor Colors[] = { FLinearColor(0.75f, 0.72f, 0.66f), FLinearColor(0.55f, 0.40f, 0.32f), FLinearColor(0.85f, 0.84f, 0.80f) };
	for (const FLinearColor& Col : Colors)
	{
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetupAttachment(RootComponent);
		I->SetStaticMesh(Cube);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		I->SetCullDistances(0, 6000 * 100);
		I->RegisterComponent();
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Mid->SetVectorParameterValue(TEXT("Color"), Col);
		I->SetMaterial(0, Mid);
		BuildingMeshes.Add(I);
	}
	TArray<FTransform> Lists[3];
	// The marina actor draws the club's own buildings: leave out the OSM boxes under them.
	const bool bMarina = Lake->Marina.IsLoaded();
	for (int32 K = 0; K < Lake->Buildings.Num(); ++K)
	{
		const FLakeBuilding& B = Lake->Buildings[K];
		if (bMarina && Lake->Marina.Buildings.ContainsByPredicate([&](const FMarinaBuilding& M)
			{ return FVector2D::Distance(M.Center, FVector2D(B.X, B.Y)) < 0.5 * M.Size.Size() + 5.0; }))
		{
			continue;
		}
		Lists[Hash(K) % 3].Add(FTransform(FRotator(0, B.YawDeg, 0), FVector(B.X, B.Y, B.Ground + B.Height * 0.5) * CmPerMeter, FVector(B.Length, B.Width, B.Height)));
	}
	for (int32 K = 0; K < 3; ++K) BuildingMeshes[K]->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Lists[K]), false, true);
}

bool ALakeTerrainActor::PlaceHouseModels(const FLakeData& Lake)
{
	// Visual V6 (Medium and High): each OSM footprint gets an archetype scaled to it (Tools/blender/build_houses.py): a
	// gable-roofed ranch for one storey, a hip-roofed two-storey, a flat-roofed block for the big footprints, with wall
	// (brick, siding, stucco) and roof colours from North Texas streets. Windows are drawn by M_HouseWall in world space.
	if (USailingSettings::Get()->Quality == ESailingQuality::Low) return false;
	// Graphics G6: the G2 houses (real footprints, lidar eaves and roofs, NAIP roof colours; WorldKit's HouseKit.cpp) replace
	// the archetypes below where the world has them (-SailingClassicHouses compares). The private docks stay.
	const bool bKitHouses = Lake.Houses.Num() > 0 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicHouses"));
	if (bKitHouses)
	{
		TMap<FIntPoint, TArray<int32>> ByTile;
		HouseTiles(Lake, ByTile);
		TMap<FIntPoint, FKitGeometry> Tiles;
		int32 Procedural = 0;
		const FString Prefix = TEXT("Houses_") + Lake.SourceFor(TEXT("houses"));   // a composed world bakes nothing of its own: its member's tiles
		// World objects in tiles (docs/world-object-tiles): the baked tiles are loaded as they come within the ring of the
		// camera and let go behind it (UpdateObjects), not all at the start. The procedural ones (a world not baked yet)
		// stay as they were.
		const bool bStreamTiles = SailingObjects::Enabled();
		if (bStreamTiles) HouseTileStream.Init([this]() { return MakeHouseTileComponent(); }, &ObjectComps, SailingObjects::NoCullRing(), UWorldKitLibrary::HouseTileM);
		int32 Streamed = 0;
		for (const auto& KV : ByTile)
		{
			const FString Name = FKitGeometry::TileAssetName(Prefix, KV.Key);
			const bool bBaked = FPackageName::DoesPackageExist(TEXT("/Game/World/Baked/") + Name);
			if (bBaked && bStreamTiles)
			{
				const FVector2D Center((KV.Key.X + 0.5) * UWorldKitLibrary::HouseTileM, (KV.Key.Y + 0.5) * UWorldKitLibrary::HouseTileM);
				HouseTileStream.Add(Center, FString::Printf(TEXT("/Game/World/Baked/%s.%s"), *Name, *Name));
				++Streamed;
				continue;
			}
			FKitGeometry& G = Tiles.Add(KV.Key);
			if (!bBaked)
			{
				BuildHouseGeometry(Lake, KV.Value, G);
				++Procedural;
			}
		}
		const int32 Baked = SpawnKitTiles(this, Tiles, Prefix, false, [](EKitLook L) { return KitMaterial(L); }, HouseTileMeshes);
		SAIL_LOG(Display, TEXT("Houses: %d from the G2 footprints in %d tiles (%d baked, %d procedural, %d baked streamed in rings of %.0f/%.0f km)"),
			Lake.Houses.Num(), Tiles.Num() + Streamed, Baked, Procedural, Streamed, HouseTileStream.GetRing().LoadM / 1000.0, HouseTileStream.GetRing().KeepM / 1000.0);
	}
	static const TCHAR* Names[] = { TEXT("SM_House_Gable"), TEXT("SM_House_Hip"), TEXT("SM_House_Flat") };
	TArray<UInstancedStaticMeshComponent*> Ism;
	for (const TCHAR* Name : Names)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Houses/%s.%s"), Name, Name));
		if (!Mesh) return false;
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetMobility(EComponentMobility::Static);
		I->SetStaticMesh(Mesh);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		I->SetCullDistances(0, 8000 * 100);
		I->NumCustomDataFloats = FWearSeed::TotalFloats;  // paint 0-9, then the wear seed (Environment E1)
		I->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		KeepWithActor(I);   // Static: not attached (a Static child of the movable root is refused)
		I->RegisterComponent();
		Ism.Add(I);
		BuildingMeshes.Add(I);
	}
	static const FLinearColor Brick[] = { FLinearColor(0.30f, 0.11f, 0.07f), FLinearColor(0.38f, 0.18f, 0.10f), FLinearColor(0.42f, 0.30f, 0.20f), FLinearColor(0.25f, 0.13f, 0.09f) };
	static const FLinearColor Light[] = { FLinearColor(0.72f, 0.68f, 0.58f), FLinearColor(0.62f, 0.60f, 0.55f), FLinearColor(0.78f, 0.77f, 0.73f), FLinearColor(0.45f, 0.50f, 0.52f), FLinearColor(0.60f, 0.52f, 0.40f) };
	static const FLinearColor Roofs[] = { FLinearColor(0.10f, 0.10f, 0.10f), FLinearColor(0.16f, 0.14f, 0.12f), FLinearColor(0.20f, 0.20f, 0.21f), FLinearColor(0.22f, 0.16f, 0.11f) };
	TArray<FTransform> X[3];
	TArray<float> D[3];
	// Graphics G2: houses within 400 m of the water are real-size models with their windows, doors, porches and eaves
	// (Tools/blender/build_houses_near.py), the closest size to the footprint, turned so the back faces the water; the
	// lakefront ones get a private dock. Further away the unit archetypes above stay.
	struct FNearKind { const TCHAR* Name; float L, W; bool bTwo; };
	static const FNearKind NearKinds[] = { { TEXT("RanchS"), 13.f, 9.f, false }, { TEXT("RanchM"), 18.f, 11.f, false }, { TEXT("Cottage"), 10.f, 8.f, false },
		{ TEXT("TwoS"), 12.f, 9.f, true }, { TEXT("TwoL"), 17.f, 12.f, true }, { TEXT("Modern"), 15.f, 10.f, true } };
	constexpr int32 NumNear = UE_ARRAY_COUNT(NearKinds);
	TArray<UInstancedStaticMeshComponent*> NearIsm;
	UInstancedStaticMeshComponent* DockIsm[2] = { nullptr, nullptr };
	auto MakeIsm = [&](const FString& Name, int32 CustomFloats, float CullM) -> UInstancedStaticMeshComponent*
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/World/Houses/%s.%s"), *Name, *Name));
		if (!Mesh) return nullptr;
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetMobility(EComponentMobility::Static);
		I->SetStaticMesh(Mesh);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		I->SetCullDistances(0, CullM * 100.f);
		I->NumCustomDataFloats = CustomFloats;
		I->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		KeepWithActor(I);   // Static: not attached (a Static child of the movable root is refused)
		I->RegisterComponent();
		BuildingMeshes.Add(I);
		return I;
	};
	for (const FNearKind& K : NearKinds) NearIsm.Add(MakeIsm(FString(TEXT("SM_HouseNear_")) + K.Name, FWearSeed::TotalFloats, 6000.f));
	const bool bNear = !NearIsm.Contains(nullptr);
	if (bNear)
	{
		DockIsm[0] = MakeIsm(TEXT("SM_HouseNear_Dock"), FWearSeed::TotalFloats, 3000.f);
		DockIsm[1] = MakeIsm(TEXT("SM_HouseNear_Boathouse"), FWearSeed::TotalFloats, 3000.f);
	}
	TArray<FTransform> NearX[NumNear], DockX[2];
	TArray<float> NearD[NumNear], DockD[2];
	// Environment E1: every house and private dock carries its wear seed after its own floats (FWearSeed::Slot).
	const EWearSite Site = WearSiteFor(Lake);
	static_assert(FWearSeed::Slot == 10, "the houses' paint fills slots 0-9");
	auto AppendWear = [](TArray<float>& D, const FWearSeed& W)
	{
		const int32 At = D.Num();
		D.AddZeroed(FWearSeed::NumFloats);
		W.Write(&D[At]);
	};
	TArray<FVector2D> Docks;
	const FLakeTerrain& Terr = Lake.Terrain;
	// The nearest open water within 400 m: rings every 25 m, 16 directions.
	auto WaterToward = [&Terr](double X0, double Y0, FVector2D& Dir) -> double
	{
		for (double R = 25.0; R <= 400.0; R += 25.0)
		{
			for (int32 A = 0; A < 16; ++A)
			{
				const double Ang = A * UE_DOUBLE_PI / 8.0;
				if (Terr.HeightAt(X0 + R * FMath::Cos(Ang), Y0 + R * FMath::Sin(Ang)) < -0.3)
				{
					Dir = FVector2D(FMath::Cos(Ang), FMath::Sin(Ang));
					return R;
				}
			}
		}
		return -1.0;
	};
	const bool bMarina = Lake.Marina.IsLoaded();
	for (int32 K = 0; K < Lake.Buildings.Num(); ++K)
	{
		const FLakeBuilding& B = Lake.Buildings[K];
		if (bMarina && Lake.Marina.Buildings.ContainsByPredicate([&](const FMarinaBuilding& M)
			{ return FVector2D::Distance(M.Center, FVector2D(B.X, B.Y)) < 0.5 * M.Size.Size() + 5.0; }))
		{
			continue;
		}
		const uint32 H = Hash(K);
		const double Area = B.Length * B.Width;
		const int32 Kind = Area > 600.0 ? 2 : (B.Height >= 6.5 || (H % 5) == 0 ? 1 : 0);
		const float Height = Kind == 2 ? FMath::Max(float(B.Height), 6.f) : float(B.Height);
		const int32 Pat = Kind == 2 ? 2 : int32((H >> 4) % 3);
		const FLinearColor Wall = Pat == 0 ? Brick[(H >> 8) % UE_ARRAY_COUNT(Brick)] : Light[(H >> 8) % UE_ARRAY_COUNT(Light)];
		const FLinearColor Roof = Roofs[(H >> 12) % UE_ARRAY_COUNT(Roofs)];
		FVector2D WaterDir;
		const double WaterM = bNear && Kind != 2 ? WaterToward(B.X, B.Y, WaterDir) : -1.0;
		if (WaterM > 0.0)
		{
			// The closest size among the right number of storeys (log-distance on length and width).
			const bool bTwo = Kind == 1;
			int32 Best = -1;
			double BestCost = 1e9;
			const double Lb = FMath::Max(B.Length, B.Width), Wb = FMath::Min(B.Length, B.Width);
			for (int32 N = 0; N < NumNear; ++N)
			{
				if (NearKinds[N].bTwo != bTwo) continue;
				const double Cost = FMath::Abs(FMath::Loge(Lb / NearKinds[N].L)) + FMath::Abs(FMath::Loge(Wb / NearKinds[N].W)) + ((H >> 20) % 7) * 0.02;
				if (Cost < BestCost) { BestCost = Cost; Best = N; }
			}
			const FNearKind& NK = NearKinds[Best];
			const float Sx = FMath::Clamp(float(Lb) / NK.L, 0.8f, 1.25f), Sy = FMath::Clamp(float(Wb) / NK.W, 0.8f, 1.25f);
			// The model's length runs along its X; its back (local -Y after the mirror into Unreal) faces the water.
			float Yaw = float(B.YawDeg) + (B.Length >= B.Width ? 0.f : 90.f);
			const FVector2D Back(FMath::Sin(FMath::DegreesToRadians(Yaw)), -FMath::Cos(FMath::DegreesToRadians(Yaw)));
			if (FVector2D::DotProduct(Back, WaterDir) < 0.0) Yaw += 180.f;
			if (!bKitHouses)
			{
				NearX[Best].Add(FTransform(FRotator(0, Yaw, 0), FVector(B.X, B.Y, B.Ground) * CmPerMeter, FVector(Sx, Sy, 1.f)));
				NearD[Best].Append({ Wall.R, Wall.G, Wall.B, float(Pat) + 10.f, Height, float((H >> 16) % 97) / 97.f, Roof.R, Roof.G, Roof.B, float(B.Ground) });
				AppendWear(NearD[Best], FWearSeed::Make(FWearSeed::IdAt(FVector2D(B.X, B.Y)), Site, EWearWater::Dry, Yaw));
			}
			// A private dock for the lakefront houses: from the bank toward the water, a few metres clear of the next.
			if (WaterM <= 75.0 && ((H >> 24) % 10) < 6)
			{
				FVector2D P(B.X, B.Y), Shore = P;
				for (double T = 0.0; T < 120.0; T += 2.0)
				{
					const FVector2D Q = P + WaterDir * T;
					if (Terr.HeightAt(Q.X, Q.Y) < 0.0) break;
					Shore = Q;
				}
				if (!Docks.ContainsByPredicate([&](const FVector2D& O) { return FVector2D::Distance(O, Shore) < 15.0; }))
				{
					Docks.Add(Shore);
					const int32 Which = ((H >> 28) % 4) == 0 ? 1 : 0;
					const float DockYaw = float(FMath::RadiansToDegrees(FMath::Atan2(WaterDir.Y, WaterDir.X)));
					DockX[Which].Add(FTransform(FRotator(0, DockYaw, 0), FVector(Shore.X, Shore.Y, 0.0) * CmPerMeter));
					DockD[Which].AddZeroed(FWearSeed::Slot);
					AppendWear(DockD[Which], FWearSeed::Make(FWearSeed::IdAt(Shore), Site, EWearWater::Fixed, DockYaw));
				}
			}
			continue;
		}
		if (bKitHouses) continue;
		X[Kind].Add(FTransform(FRotator(0, B.YawDeg, 0), FVector(B.X, B.Y, B.Ground) * CmPerMeter, FVector(B.Length, B.Width, Height)));
		D[Kind].Append({ Wall.R, Wall.G, Wall.B, float(Pat), Height, float((H >> 16) % 97) / 97.f, Roof.R, Roof.G, Roof.B, float(B.Ground) });
		AppendWear(D[Kind], FWearSeed::Make(FWearSeed::IdAt(FVector2D(B.X, B.Y)), Site, EWearWater::Dry, float(B.YawDeg)));
	}
	// World objects in tiles (docs/world-object-tiles): each list goes to its component's cells, drawn only near the camera
	// (UpdateObjects); the components above stay empty, as the templates of their cells. -SailingWholeWorldObjects puts every
	// one in at the start, as before.
	const bool bCells = SailingObjects::Enabled();
	auto Fill = [this, bCells](UInstancedStaticMeshComponent* C, TArray<FTransform>& Xs, const TArray<float>& Ds)
	{
		constexpr int32 Floats = FWearSeed::TotalFloats;   // each object's floats: paint, then its wear seed
		if (bCells)
		{
			// The lists are in the map frame (cm), which is this actor's own frame (it stands at the map's origin).
			const int32 Kind = HouseCells.AddKind(C);
			for (int32 I = 0; I < Xs.Num(); ++I) HouseCells.Add(Kind, Xs[I], TConstArrayView<float>(&Ds[Floats * I], Floats));
			return;
		}
		C->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Xs), false, true);
		for (int32 I = 0; I < Xs.Num(); ++I) C->SetCustomData(I, TArrayView<const float>(&Ds[Floats * I], Floats), false);
		C->MarkRenderStateDirty();
	};
	if (bCells) HouseCells.Init(this, [this](USceneComponent* C) { KeepWithActor(C); }, &ObjectComps);
	for (int32 K = 0; K < 3; ++K) Fill(Ism[K], X[K], D[K]);
	int32 NearCount = 0;
	for (int32 N = 0; N < NumNear && bNear; ++N)
	{
		Fill(NearIsm[N], NearX[N], NearD[N]);
		NearCount += NearX[N].Num();
	}
	for (int32 Which = 0; Which < 2; ++Which)
	{
		if (DockIsm[Which]) Fill(DockIsm[Which], DockX[Which], DockD[Which]);
	}
	SAIL_LOG(Display, TEXT("Buildings: %d ranch, %d two-storey, %d blocks; %d near the water modelled, %d private docks"),
		X[0].Num(), X[1].Num(), X[2].Num(), NearCount, DockX[0].Num() + DockX[1].Num());
	return true;
}

void ALakeTerrainActor::PlaceBridgesAndDocks()
{
	const FLakeData* Lake = GetLake();
	if (!Lake) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto MakeIsm = [&](UStaticMesh* Mesh, const FLinearColor& Col)
	{
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetupAttachment(RootComponent);
		I->SetStaticMesh(Mesh);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		I->RegisterComponent();
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Mid->SetVectorParameterValue(TEXT("Color"), Col);
		I->SetMaterial(0, Mid);
		return I;
	};
	BridgeDecks = MakeIsm(Cube, FLinearColor(0.55f, 0.55f, 0.52f));
	Pilings = MakeIsm(Cylinder, FLinearColor(0.45f, 0.44f, 0.42f));

	TArray<FTransform> Decks, Piles;
	// Medium and High draw the bridge kit (ABridgesActor); Low keeps these deck boxes and piles.
	const bool bBridgeKit = USailingSettings::Get()->Quality != ESailingQuality::Low;
	for (const FLakeBridge& Br : Lake->Bridges)
	{
		if (bBridgeKit) break;
		const float Width = Br.DeckHeight >= 7.0 ? 16.f : 8.f;
		for (int32 I = 1; I < Br.Points.Num(); ++I)
		{
			const FVector2D A = Br.Points[I - 1], B = Br.Points[I];
			const FVector2D D = B - A;
			const float Len = D.Size();
			if (Len < 0.5f) continue;
			const FVector2D Mid = (A + B) * 0.5;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			Decks.Add(FTransform(FRotator(0, Yaw, 0), FVector(Mid.X, Mid.Y, Br.DeckHeight + 0.75) * CmPerMeter, FVector(Len + 0.5f, Width, 1.5f)));
			for (float S = 0.f; S < Len; S += 30.f)
			{
				const FVector2D P = A + D * (S / Len);
				const double Bed = FMath::Min(Lake->Terrain.HeightAt(P.X, P.Y), 0.0);
				const double H = Br.DeckHeight - Bed;
				Piles.Add(FTransform(FRotator::ZeroRotator, FVector(P.X, P.Y, Bed + H * 0.5) * CmPerMeter, FVector(1.4f, 1.4f, H)));
			}
		}
	}

	// Docks: closed outlines become floating deck slabs; open lines become 2 m walkways. Pilings along the edges.
	DockMesh = NewObject<UProceduralMeshComponent>(this);
	DockMesh->SetupAttachment(RootComponent);
	DockMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DockMesh->RegisterComponent();
	UMaterialInstanceDynamic* DockMat = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
	DockMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.50f, 0.42f, 0.32f));
	DockMesh->SetMaterial(0, DockMat);
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> N;
	constexpr double Deck = 0.45;
	// The club's marina (AMarinaActor) replaces the OSM docks inside it, as in the physics (FLakeData::BuildObstacles).
	const FBox2D MarinaBox = Lake->Marina.Bounds();
	// Medium and High draw riprap (and a lake's piers) from the shore kit (ABridgesActor, BuildShoreGeometry).
	const bool bShoreKit = USailingSettings::Get()->Quality != ESailingQuality::Low;
	const bool bKitPiers = bShoreKit && KitDrawsPiers(*Lake);
	for (const FLakeDock& Dock : Lake->Docks)
	{
		if (MarinaBox.bIsValid && MarinaBox.IsInside(Dock.Points[0])) continue;
		if (bShoreKit && (Dock.Kind == TEXT("breakwater") || Dock.Kind == TEXT("groin") || bKitPiers)) continue;
		// Graphics G7: the dike and the Seawall are drawn by the shore kit (or the terrain on Low), floating walkways by
		// ACoastMarinasActor at the water's level.
		if (Dock.Kind == TEXT("dike") || Dock.Kind == TEXT("seawall") || Dock.Kind == TEXT("floating")) continue;
		if (Dock.bClosed)
		{
			TArray<FVector2D> Pts = Dock.Points;
			Pts.Pop(); // closing point
			const TArray<int32> Ids = KitTriangulate(Pts);
			const int32 Base = V.Num();
			for (const FVector2D& P : Pts) { V.Add(FVector(P.X, P.Y, Deck) * CmPerMeter); N.Add(FVector::UpVector); }
			for (int32 I = 0; I + 2 < Ids.Num(); I += 3) Tri.Append({ Base + Ids[I], Base + Ids[I + 2], Base + Ids[I + 1] });
		}
		else
		{
			for (int32 I = 1; I < Dock.Points.Num(); ++I)
			{
				const FVector2D A = Dock.Points[I - 1], B = Dock.Points[I];
				const FVector2D Dir = (B - A).GetSafeNormal(), Side(-Dir.Y, Dir.X);
				const int32 Base = V.Num();
				for (const FVector2D& P : { A - Side, A + Side, B - Side, B + Side }) { V.Add(FVector(P.X, P.Y, Deck) * CmPerMeter); N.Add(FVector::UpVector); }
				Tri.Append({ Base, Base + 1, Base + 2, Base + 1, Base + 3, Base + 2 });
			}
		}
		for (int32 I = 0; I < Dock.Points.Num(); I += 3)
		{
			const FVector2D P = Dock.Points[I];
			Piles.Add(FTransform(FRotator::ZeroRotator, FVector(P.X, P.Y, -0.5) * CmPerMeter, FVector(0.25f, 0.25f, 2.6f)));
		}
	}
	if (V.Num() > 0)
	{
		DockMesh->CreateMeshSection_LinearColor(0, V, Tri, N, {}, {}, {}, false);
	}
	BridgeDecks->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Decks), false, true);
	Pilings->AddInstances(SailingFrame::ToWorldTransforms(GetWorld(), Piles), false, true);
}
