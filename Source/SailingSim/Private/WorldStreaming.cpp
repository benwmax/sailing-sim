#include "WorldStreaming.h"
#include "LakeData.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SailingSim.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FWorldStreamer::~FWorldStreamer()
{
	Stop();
}

namespace
{
	bool ReadTileIndex(const FString& Path, Sailing::FTileIndex& Index, uint64& FileBytes)
	{
		TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
		if (!File || File->Size() < int64(Sailing::FTileIndex::kHeaderBytes)) return false;
		FileBytes = uint64(File->Size());
		TArray<uint8> Head;
		Head.SetNumUninitialized(int32(Sailing::FTileIndex::kHeaderBytes));
		if (!File->Read(Head.GetData(), Head.Num())) return false;
		const size_t Need = Sailing::FTileIndex::HeaderSize(Head.GetData(), Head.Num());
		if (!Need || Need > FileBytes || Need > MAX_int32) return false;
		Head.SetNumUninitialized(int32(Need));
		return File->Seek(0) && File->Read(Head.GetData(), Head.Num()) && Index.Parse(Head.GetData(), Head.Num());
	}
}

static std::shared_ptr<const Sailing::FTerrainTile> ReadStoredTile(const FString& File, const Sailing::FTileIndex& Index, int32 Tile)
{
	const Sailing::FTileEntry& E = Index.GetTiles()[Tile];
	TUniquePtr<IFileHandle> Handle(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*File));
	if (!Handle || !Handle->Seek(int64(E.Offset))) return nullptr;
	TArray<uint8> Stored;
	Stored.SetNumUninitialized(int32(E.StoredSize));
	if (!Handle->Read(Stored.GetData(), Stored.Num())) return nullptr;
	const int32 RawSize = (E.Cells + 1) * (E.Cells + 1) * 2;
	if (E.Flags & Sailing::kTileZlib)
	{
		TArray<uint8> Raw;
		Raw.SetNumUninitialized(RawSize);
		if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), RawSize, Stored.GetData(), Stored.Num())) return nullptr;
		return Index.MakeTile(E, Raw.GetData(), size_t(Raw.Num()));
	}
	else
	{
		return Index.MakeTile(E, Stored.GetData(), size_t(Stored.Num()));
	}
}

// A regional pack stays in its source projection. Only the requested 6.4 km square
// is resampled onto the active world's grid. All scratch data belongs to this read.
struct FRegionalPacks
{
	struct FSource
	{
		FString File;
		Sailing::FGeoAnchor Anchor;
		Sailing::FTileIndex Index;
		double North = 0, East = 0; // last surveyed node, excluding edge padding
	};
	Sailing::FGeoAnchor World;
	// FTileIndex owns an unordered_map. It must be move-constructed when the list grows.
	std::vector<FSource> Sources;
	TArray<TArray<int32>> Layers;

	bool Open(const FString& Manifest, const Sailing::FGeoAnchor& Frame, Sailing::FTileIndex& Out)
	{
		using namespace Sailing;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!Frame.bValid || !FFileHelper::LoadFileToString(Text, *Manifest)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()
			|| Root->GetIntegerField(TEXT("version")) != 1) return false;
		World = Frame;
		for (const auto& V : Root->GetArrayField(TEXT("regions")))
		{
			const auto& O = V->AsObject();
			if (!O.IsValid()) return false;
			const FString Name = O->GetStringField(TEXT("name"));
			if (Name.IsEmpty() || !Name.Equals(FPaths::GetCleanFilename(Name)) || Name.Contains(TEXT(".."))) return false;
			FSource& S = Sources.emplace_back();
			S.File = FPaths::GetPath(Manifest) / (Name + TEXT(".region.tiles"));
			S.North = O->GetNumberField(TEXT("north"));
			S.East = O->GetNumberField(TEXT("east"));
			uint64 Size = 0;
			if (!FGeoAnchor::ParseProj4(TCHAR_TO_UTF8(*O->GetStringField(TEXT("projection"))), S.Anchor)
				|| !ReadTileIndex(S.File, S.Index, Size) || Size != uint64(O->GetNumberField(TEXT("bytes")))
				|| S.Index.GetTileM() != FTileIndex::kTileM) return false;
			for (const auto& E : S.Index.GetTiles())
				if (E.Cells > 640 || E.Cell != S.Index.GetFinestCell() || E.Unit <= 0 || !E.StoredSize
					|| E.StoredSize > 1048576 || E.Offset > Size || E.StoredSize > Size - E.Offset) return false;
		}
		std::vector<FTileEntry> Entries;
		for (const auto& V : Root->GetArrayField(TEXT("tiles")))
		{
			const auto& Row = V->AsArray();
			if (Row.Num() != 3 || Row[2]->AsArray().IsEmpty()) return false;
			FTileEntry E;
			E.Row = int(Row[0]->AsNumber());
			E.Col = int(Row[1]->AsNumber());
			E.Cell = FTileIndex::kTileM;
			E.Unit = 0.05;
			auto& List = Layers.AddDefaulted_GetRef();
			for (const auto& Id : Row[2]->AsArray())
			{
				const int32 K = int32(Id->AsNumber());
				if (K < 0 || size_t(K) >= Sources.size() || Sources[K].Index.GetFinestCell() > E.Cell) return false;
				List.Add(K);
				E.Cell = Sources[K].Index.GetFinestCell();
			}
			E.Cells = int(FTileIndex::kTileM / E.Cell);
			if (E.Cells < 8 || E.Cells > 640 || E.Cells % 8 || E.Cells * E.Cell != FTileIndex::kTileM) return false;
			Entries.push_back(E);
		}
		Out = FTileIndex::ForRegions(Root->GetNumberField(TEXT("x")), Root->GetNumberField(TEXT("y")), MoveTemp(Entries));
		return Out.IsValid();
	}

	std::shared_ptr<const Sailing::FTerrainTile> Read(const Sailing::FTileIndex& Index, int32 K) const
	{
		using namespace Sailing;
		const FTileEntry& E = Index.GetTiles()[K];
		auto Tile = std::make_shared<FTerrainTile>();
		Tile->Row = E.Row;
		Tile->Col = E.Col;
		Tile->Cells = E.Cells;
		Tile->Cell = E.Cell;
		Tile->Unit = E.Unit;
		Index.Corner(E, Tile->OriginX, Tile->OriginY);
		const int N = E.Cells + 1;
		constexpr int16_t Unknown = 1000; // +50 m, the same blocked boundary as off-grid terrain
		Tile->Heights.assign(N * N, Unknown);
		for (int32 Id : Layers[K])
		{
			const FSource& S = Sources[Id];
			// Transform a shared 800 m control lattice. Bilinear interpolation between
			// controls avoids a projection per 10 m sample and agrees on adjacent edges.
			constexpr int Div = 8;
			FMapPoint Grid[Div + 1][Div + 1];
			int R0 = MAX_int32, C0 = MAX_int32, R1 = MIN_int32, C1 = MIN_int32;
			for (int I = 0; I <= Div; ++I)
				for (int J = 0; J <= Div; ++J)
				{
					const FMapPoint P = S.Anchor.ToMap(World.ToLatLon({ Tile->OriginX + I * 800.0, Tile->OriginY + J * 800.0 }));
					Grid[I][J] = P;
					int R, C;
					S.Index.TileOf(P.North, P.East, R, C);
					R0 = FMath::Min(R0, R); R1 = FMath::Max(R1, R);
					C0 = FMath::Min(C0, C); C1 = FMath::Max(C1, C);
				}
			std::vector<std::shared_ptr<const FTerrainTile>> Blocks;
			for (int R = R0; R <= R1; ++R)
				for (int C = C0; C <= C1; ++C)
				{
					const int Block = S.Index.Find(R, C);
					if (Block < 0) continue;
					auto Data = ReadStoredTile(S.File, S.Index, Block);
					if (!Data) return nullptr;
					Blocks.push_back(MoveTemp(Data));
				}
			const double X0 = S.Index.GetOriginX(), Y0 = S.Index.GetOriginY();
			const FTileSet Set(S.Index.GetTileM(), X0, Y0, Blocks);
			const int Stride = E.Cells / Div;
			auto Mix = [](FMapPoint A, FMapPoint B, double T) -> FMapPoint
			{
				return { A.North + (B.North - A.North) * T, A.East + (B.East - A.East) * T };
			};
			for (int R = 0; R < N; ++R)
			{
				const int I = FMath::Min(R / Stride, Div - 1);
				const double U = double(R - I * Stride) / Stride;
				FMapPoint Line[Div + 1];
				for (int J = 0; J <= Div; ++J) Line[J] = Mix(Grid[I][J], Grid[I + 1][J], U);
				for (int C = 0; C < N; ++C)
				{
					const int J = FMath::Min(C / Stride, Div - 1);
					const FMapPoint P = Mix(Line[J], Line[J + 1], double(C - J * Stride) / Stride);
					const double Edge = FMath::Min(FMath::Min(P.North - X0, S.North - P.North), FMath::Min(P.East - Y0, S.East - P.East));
					if (Edge < 0) continue;
					const FTerrainTile* Src = Set.At(P.North, P.East);
					if (!Src) return nullptr;
					int16_t& Q = Tile->Heights[R * N + C];
					double Z = Src->HeightAt(P.North, P.East);
					// Blend only in deep water. The detailed coastline always owns shoals and dry land.
					if (Edge < 1000.0 && Q * E.Unit < -5.0 && Z < -5.0)
						Z = FMath::Lerp(Q * E.Unit, Z, Edge / 1000.0);
					Q = int16_t(FMath::Clamp(FMath::RoundToInt32(Z / E.Unit), -32768, 32767));
				}
			}
		}
		return Tile;
	}
};

bool FWorldStreamer::Start(FLakeData& InLake, const FString& Directory, const FString& Name, bool bIncludeOffshore)
{
	Stop();
	Lake = &InLake;
	Path = Directory / (Name + TEXT(".tiles"));
	OffshorePath = Directory / (Name + TEXT(".offshore.tiles"));
	Index = Sailing::FTileIndex();
	uint64 FileBytes = 0;
	Regions.reset();
	const FString Manifest = Directory / (Name + TEXT(".regions.json"));
	if (FPaths::FileExists(Manifest))
	{
		auto Packs = std::make_shared<FRegionalPacks>();
		if (!Packs->Open(Manifest, InLake.Anchor, Index))
		{
			SAIL_LOG(Error, TEXT("World streaming: incomplete regional terrain for %s"), *Name);
			Lake = nullptr;
			return false;
		}
		Regions = MoveTemp(Packs);
	}
	else if (FPaths::FileExists(Path) && !ReadTileIndex(Path, Index, FileBytes))
	{
		Index = Sailing::FTileIndex();
		SAIL_LOG(Warning, TEXT("World streaming: %s is not a tile index"), *Path);
	}
	OffshoreStart = int32(Index.GetTiles().size());
	if (!Regions && Index.IsStreamed() && bIncludeOffshore && FPaths::FileExists(OffshorePath))
	{
		Sailing::FTileIndex Pack;
		if (!ReadTileIndex(OffshorePath, Pack, FileBytes) || !Index.AppendOffshore(Pack, FileBytes))
			SAIL_LOG(Warning, TEXT("World streaming: ignoring incompatible offshore pack %s"), *OffshorePath);
	}
	if (!Index.IsValid())
	{
		// A world baked as one grid: an index over the grid, every tile resident.
		if (!InLake.Terrain.IsValid()) { Lake = nullptr; return false; }
		Index = Sailing::FTileIndex::ForGrid(InLake.Terrain, Sailing::FTileIndex::kTileM);
	}
	const int32 N = int32(Index.GetTiles().size());
	Tiles.Reset();
	Tiles.SetNum(N);
	ResidentIds.clear();
	PlannedX = PlannedY = 1e300;
	// Even an empty launch region must replace any snapshot from the previous pack.
	bDirty = Index.IsStreamed();
	if (!Index.IsStreamed())
		for (int32 K = 0; K < N; ++K) ResidentIds.insert(ResidentIds.end(), K);
	Bytes = 0;
	Loads = Drops = 0;
	++Generation;
	SAIL_LOG(Display, TEXT("World streaming: %s, %d tiles of %.1f km%s"), *Name, N, Index.GetTileM() / 1000.0,
		Index.IsStreamed() ? TEXT(" streamed from the .tiles file") : TEXT(" over the whole grid (resident)"));
	return true;
}

void FWorldStreamer::Stop()
{
	if (InFlight.IsValid()) InFlight.Wait();
	InFlight = TFuture<FLoaded>();
	Queue.Reset();
	PendingTile = INDEX_NONE;
}

FWorldStreamer::FLoaded FWorldStreamer::ReadTile(int32 Tile) const
{
	if (Regions) return { Tile, Regions->Read(Index, Tile) };
	return { Tile, ReadStoredTile(Tile >= OffshoreStart ? OffshorePath : Path, Index, Tile) };
}

TFunction<double(FVector2D)> FWorldStreamer::VoyageDepth() const
{
	if (!Lake) return [](FVector2D) { return 0.; };
	if (!Index.IsStreamed())
		return [Terrain = Lake->Terrain](FVector2D P)
		{
			return Terrain.HasGroundAt(P.X,P.Y) ? Terrain.GetLevelBelowPool()-Terrain.HeightAt(P.X,P.Y) : 0.;
		};

	// Only immutable pack metadata crosses threads. Bound the private working set.
	using FBlock = std::shared_ptr<const Sailing::FTerrainTile>;
	return [Grid = Index, Packs = Regions, Inshore = Path, Offshore = OffshorePath, Split = OffshoreStart,
		Cache = TMap<int32,FBlock>(), Block = FBlock()](FVector2D P) mutable
	{
		int R,C;
		Grid.TileOf(P.X,P.Y,R,C);
		if (!Block || Block->Row != R || Block->Col != C)
		{
			const int K = Grid.Find(R,C);
			if (K < 0) return 0.;
			if (auto* Found = Cache.Find(K)) Block = *Found;
			else
			{
				Block = Packs ? Packs->Read(Grid,K) : ReadStoredTile(K >= Split ? Offshore : Inshore, Grid,K);
				if (Cache.Num() >= 128) Cache.Reset();
				Cache.Add(K,Block);
			}
		}
		return Block ? -Block->HeightAt(P.X,P.Y) : 0.;
	};
}

void FWorldStreamer::Install(FLoaded&& L)
{
	if (L.Tile == INDEX_NONE || !Tiles.IsValidIndex(L.Tile)) return;
	if (PendingTile == L.Tile) PendingTile = INDEX_NONE;
	if (!L.Data)
	{
		SAIL_LOG(Warning, TEXT("World streaming: tile %d did not read"), L.Tile);
		return;
	}
	if (ResidentIds.insert(L.Tile).second) ++Loads;
	else Bytes -= int64(Tiles[L.Tile]->Heights.size() * 2);
	Tiles[L.Tile] = MoveTemp(L.Data);
	Bytes += int64(Tiles[L.Tile]->Heights.size() * 2);
	bDirty = true;
}

void FWorldStreamer::Drop(int32 Tile)
{
	if (!ResidentIds.erase(Tile)) return;
	if (Tiles[Tile]) Bytes -= int64(Tiles[Tile]->Heights.size() * 2);
	Tiles[Tile].reset();
	++Drops;
	bDirty = true;
}

void FWorldStreamer::Publish()
{
	if (!bDirty || !Lake) return;
	bDirty = false;
	++Generation;
	std::vector<std::shared_ptr<const Sailing::FTerrainTile>> Set;
	Set.reserve(ResidentIds.size());
	for (int K : ResidentIds) Set.push_back(Tiles[K]);
	Lake->Terrain.SetTiles(std::make_shared<const Sailing::FTileSet>(Index.GetTileM(), Index.GetOriginX(), Index.GetOriginY(), Set), Index.GetFinestCell());
}

void FWorldStreamer::LoadAround(double X, double Y, double RadiusM)
{
	if (!Lake || !Index.IsStreamed()) return;
	const double Start = FPlatformTime::Seconds();
	std::vector<int> Want, UnusedDrops;
	Sailing::PlanStreaming(Index, X, Y, { RadiusM, RadiusM }, ResidentIds, PendingTile, Want, UnusedDrops);
	TArray<FLoaded> Read;
	Read.SetNum(int32(Want.size()));
	ParallelFor(int32(Want.size()), [&](int32 I) { TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_StreamTileRead); Read[I] = ReadTile(Want[I]); }); // named for traces (docs/frame-pacing/)
	for (FLoaded& L : Read) Install(MoveTemp(L));
	Publish();
	PlannedX = PlannedY = 1e300;   // plan again from here
	SAIL_LOG(Display, TEXT("World streaming: %d tiles within %.0f km read in %.0f ms (%d resident, %.1f MB)"), int32(Want.size()), RadiusM / 1000.0,
		(FPlatformTime::Seconds() - Start) * 1000.0, NumResident(), Bytes / 1e6);
}

void FWorldStreamer::Tick(double X, double Y)
{
	if (!Lake || !Index.IsStreamed()) return;
	const double Start = FPlatformTime::Seconds();
	// What the worker finished.
	if (InFlight.IsValid() && InFlight.IsReady())
	{
		Install(InFlight.Consume());
		InFlight = TFuture<FLoaded>();
	}
	// The plan, again when the boat has moved a tenth of a tile (the boat crosses a tile in minutes).
	if (FMath::Abs(X - PlannedX) + FMath::Abs(Y - PlannedY) > 0.1 * Index.GetTileM())
	{
		PlannedX = X;
		PlannedY = Y;
		std::vector<int> Load, DropList;
		Sailing::PlanStreaming(Index, X, Y, Radii, ResidentIds, PendingTile, Load, DropList);
		for (const int D : DropList) Drop(D);
		Queue.Reset();
		for (const int L : Load) Queue.Add(L);
	}
	// One read at a time on the worker, nearest first.
	if (!InFlight.IsValid())
	{
		while (Queue.Num() > 0)
		{
			const int32 Next = Queue[0];
			Queue.RemoveAt(0);
			if (IsResident(Next)) continue;
			PendingTile = Next;
			// Stop joins this worker before Start replaces the index or the destructor releases it.
			InFlight = Async(EAsyncExecution::ThreadPool, [this, Next]() { return ReadTile(Next); });
			break;
		}
	}
	Publish();
	Last = (FPlatformTime::Seconds() - Start) * 1000.0;
	Longest = FMath::Max(Longest, Last);
}
