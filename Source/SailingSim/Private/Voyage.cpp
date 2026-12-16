#include "Voyage.h"
#include "LakeData.h"
#include "Navigation.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace VoyageLocal
{
	constexpr int32 Limit = 64;

	// Water transects in the Miami frame. Endpoints are the same offshore
	// starts used by the launch menu. Keep these in sync with BahamasThrough.
	void Bahamas(const FLakeData& Lake, FVector2D From, FVector2D To, FVoyage::FRoute& Out)
	{
		if (Lake.FileName != TEXT("MiamiBimini") || Lake.LaunchSpots.Num() < 13 || Lake.Passage.Num() != 5) return;
		auto Spot = [&](int I) { return FVector2D(Lake.LaunchSpots[I].X, Lake.LaunchSpots[I].Y); };
		const FVector2D Route[] = {
			Lake.Passage[0].Value, Lake.Passage[1].Value, Lake.Passage[2].Value, Lake.Passage[3].Value,
			Spot(5), {4054,92620}, {9154,97720}, {9154,125170}, {-15596,150970}, {-15596,185620},
			{-53696,240820}, {-53846,276220}, {-67496,289870}, {-68340,290360}, Spot(10),
			{-68340,290360}, {-67496,289931}, {-66446,290981}, {-67346,299681}, {-84746,316481}, {-103496,316481},
			{-166346,379331}, Spot(11), {-169682,385132}, {-169682,386332}, {-168932,387082},
			{-168932,389332}, {-232982,453382}, Spot(12)
		};
		int A = -1, B = -1;
		for (int I : {0, 4, 14, 22, 28})
		{
			if (FVector2D::Distance(From, Route[I]) < 100.) A = I;
			if (FVector2D::Distance(To, Route[I]) < 5.) B = I;
		}
		if (A < 0 || B < 0 || A == B) return;
		const int Step = B > A ? 1 : -1;
		for (int I = A + Step; I != B; I += Step)
			Out.Emplace(FString::Printf(TEXT("Turn %d"), FMath::Abs(I-A)), Route[I]);
	}
}

bool FVoyage::Append(const FLakeData& Lake, FVector2D Here, FString Label, FVector2D To, bool bPort)
{
	const FVector2D From = Marks.Num() > Next ? Marks.Last().Value : Here;
	if (To.ContainsNaN() || FVector2D::Distance(From, To) < 60.) return false;
	FRoute Added;
	if (bPort) VoyageLocal::Bahamas(Lake, From, To, Added);
	Added.Emplace(MoveTemp(Label), To);
	if (Marks.Num() + Added.Num() > VoyageLocal::Limit) return false;
	if (Marks.IsEmpty()) Origin = Here;
	Groups.Add(Marks.Num());
	Marks.Append(MoveTemp(Added));
	return true;
}

bool FVoyage::Undo()
{
	if (Groups.IsEmpty() || Groups.Last() < Next) return false;
	Marks.SetNum(Groups.Pop());
	return true;
}

bool FVoyage::Advance(FVector2D Here)
{
	if (!Marks.IsValidIndex(Next)) return false;
	// A short detour may put consecutive turns inside the normal arrival circle.
	const auto Before = Next ? Marks[Next-1].Value : Origin;
	double Radius = FMath::Min(50., .25*FVector2D::Distance(Before,Marks[Next].Value));
	if (Marks.IsValidIndex(Next+1))
		Radius = FMath::Min(Radius,.25*FVector2D::Distance(Marks[Next].Value,Marks[Next+1].Value));
	if (FVector2D::Distance(Here, Marks[Next].Value) > FMath::Max(5.,Radius)) return false;
	++Next;
	return true;
}

double FVoyage::RemainingNm(const Sailing::FGeoAnchor& Anchor, FVector2D Here) const
{
	double M = 0;
	for (int I = Next; I < Marks.Num(); ++I)
	{
		M += SailingNav::PassageLeg(Anchor, Here, Marks[I].Value).Metres;
		Here = Marks[I].Value;
	}
	return M / SailingNav::MetersPerNauticalMile;
}

FString FVoyage::Arrival(double Nm, double LocalUnix) const
{
	const int64 Minute = int64(LocalUnix) / 60;
	const int64 End = Minute + FMath::RoundToInt64(60. * Nm / Knots);
	const int64 Days = End / 1440 - Minute / 1440;
	FString Time = FString::Printf(TEXT("%02d:%02d"), int(End / 60 % 24), int(End % 60));
	if (Days) Time += FString::Printf(TEXT(" +%dd"), int(Days));
	return Time;
}

bool FVoyage::Save(const FString& Path, const FString& World) const
{
	auto Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 1);
	Root->SetStringField(TEXT("world"), World);
	Root->SetNumberField(TEXT("next"), Next);
	Root->SetNumberField(TEXT("knots"), Knots);
	Root->SetBoolField(TEXT("boatSpeed"), bBoatSpeed);
	Root->SetNumberField(TEXT("north"), Position.X);
	Root->SetNumberField(TEXT("east"), Position.Y);
	Root->SetNumberField(TEXT("heading"), Heading);
	Root->SetNumberField(TEXT("startN"), Origin.X);
	Root->SetNumberField(TEXT("startE"), Origin.Y);
	TArray<TSharedPtr<FJsonValue>> Entries;
	for (int I = 0; I < Marks.Num(); ++I)
	{
		auto Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), Marks[I].Key);
		Entry->SetNumberField(TEXT("n"), Marks[I].Value.X);
		Entry->SetNumberField(TEXT("e"), Marks[I].Value.Y);
		Entry->SetBoolField(TEXT("group"), Groups.Contains(I));
		Entries.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Root->SetArrayField(TEXT("marks"), Entries);
	FString Json;
	auto& Files = IFileManager::Get();
	Files.MakeDirectory(*FPaths::GetPath(Path), true);
	const FString Temp = Path + TEXT(".tmp");
	return FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json))
		&& FFileHelper::SaveStringToFile(Json, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& Files.Move(*Path, *Temp, true);
}

bool FVoyage::Load(const FString& Path, const FString& World)
{
	FString Json, Id;
	TSharedPtr<FJsonObject> R;
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	FVoyage V;
	double Version = 0.0, Index = 0.0, Speed = 0.0;
	auto Valid = [](FVector2D P) { return !P.ContainsNaN() && P.Size() <= 2000000.; };
	if (!FFileHelper::LoadFileToString(Json, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), R) || !R
		|| !R->TryGetNumberField(TEXT("version"),Version) || Version != 1 || !R->TryGetStringField(TEXT("world"),Id) || Id != World
		|| !R->TryGetArrayField(TEXT("marks"),Rows) || Rows->IsEmpty() || Rows->Num() > VoyageLocal::Limit
		|| !R->TryGetNumberField(TEXT("next"),Index) || !(Index >= 0 && Index <= Rows->Num()) || Index != int(Index)
		|| !R->TryGetNumberField(TEXT("knots"),Speed) || !(Speed >= 1 && Speed <= 30) || Speed != int(Speed)
		|| !R->TryGetNumberField(TEXT("north"),V.Position.X) || !R->TryGetNumberField(TEXT("east"),V.Position.Y)
		|| !R->TryGetNumberField(TEXT("startN"),V.Origin.X) || !R->TryGetNumberField(TEXT("startE"),V.Origin.Y)
		|| !Valid(V.Origin) || !Valid(V.Position) || !R->TryGetNumberField(TEXT("heading"),V.Heading) || !(FMath::Abs(V.Heading) <= 360.)) return false;
	V.Next = int(Index);
	V.Knots = int(Speed);
	V.bBoatSpeed = false; // legacy saves specified a manual reaching speed
	R->TryGetBoolField(TEXT("boatSpeed"),V.bBoatSpeed);
	for (const auto& Row : *Rows)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		FString Name;
		FVector2D Point;
		bool Group;
		if (!Row->TryGetObject(Item) || !Item || !Item->IsValid() || !(*Item)->TryGetStringField(TEXT("name"),Name)
			|| Name.IsEmpty() || Name.Len() > 128 || !(*Item)->TryGetNumberField(TEXT("n"),Point.X)
			|| !(*Item)->TryGetNumberField(TEXT("e"),Point.Y) || !Valid(Point)
			|| !(*Item)->TryGetBoolField(TEXT("group"),Group) || (V.Marks.IsEmpty() && !Group)) return false;
		if (Group) V.Groups.Add(V.Marks.Num());
		V.Marks.Emplace(Name, Point);
	}
	*this = MoveTemp(V);
	return true;
}
