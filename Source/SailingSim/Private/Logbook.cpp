#include "Logbook.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void FLogbook::Begin(const FString& InArea, const FString& InBoat, double UnixTime, double UtcOffsetHours)
{
	Entries.Reset();
	Area = InArea;
	Boat = InBoat;
	MaxSpeedKnots = 0.0;
	SessionStartUnix = UnixTime;
	FString SafeArea = Area;
	for (TCHAR& C : SafeArea.GetCharArray()) if (!FChar::IsAlnum(C) && C != 0) C = TEXT('_');
	FilePath = FPaths::ProjectSavedDir() / TEXT("Logbook") / FString::Printf(TEXT("%s %s.json"), *LocalStamp(UnixTime, UtcOffsetHours), *SafeArea.Left(40));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
}

void FLogbook::Add(const FLogEntry& Entry)
{
	Entries.Add(Entry);
	MaxSpeedKnots = FMath::Max(MaxSpeedKnots, Entry.SpeedKnots);
	if (Entries.Num() > 2000) Entries.RemoveAt(0);
	Save();
}

FString FLogbook::LocalStamp(double UnixTime, double UtcOffsetHours)
{
	// The name was the UTC time once (a 14:00 sail on Ray Hubbard listed as 20:00); the list reads it as the local clock.
	const FDateTime Local = FDateTime::FromUnixTimestamp(int64(FMath::FloorToDouble(UnixTime + UtcOffsetHours * 3600.0)));
	return Local.ToString(TEXT("%Y-%m-%d %H%M"));
}

void FLogbook::ListLabel(const FString& BaseName, FString& When, FString& Where)
{
	// The file name's water has underscores for everything but letters and digits: "Lake_Ray_Hubbard__Lakeside_YC_"
	// reads "Lake Ray Hubbard, Lakeside YC".
	When = BaseName.Left(15);
	Where = BaseName.Mid(16).Replace(TEXT("__"), TEXT(", ")).Replace(TEXT("_"), TEXT(" ")).TrimStartAndEnd();
	Where.RemoveFromEnd(TEXT(","));
	// Sails logged before the names were invented (docs/boat-names/) keep their file names; the list shows the new name.
	Where = Where.Replace(TEXT("Rush Creek YC"), TEXT("Lakeside YC"), ESearchCase::CaseSensitive);
	FDateTime Date;
	if (BaseName.Len() >= 15 && FDateTime::Parse(BaseName.Left(10) + TEXT(" ") + BaseName.Mid(11, 2) + TEXT(":") + BaseName.Mid(13, 2) + TEXT(":00"), Date))
	{
		static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		When = FString::Printf(TEXT("%d %s %d, %02d:%02d"), Date.GetDay(), Months[FMath::Clamp(Date.GetMonth() - 1, 0, 11)], Date.GetYear(), Date.GetHour(), Date.GetMinute());
	}
}

FString FLogbook::FormatPosition(double Latitude, double Longitude)
{
	auto Part = [](double V, TCHAR Pos, TCHAR Neg)
	{
		const double A = FMath::Abs(V);
		const int32 Deg = int32(A);
		return FString::Printf(TEXT("%d%c%05.2f'%c"), Deg, TCHAR(0xB0), (A - Deg) * 60.0, V >= 0.0 ? Pos : Neg);
	};
	return Part(Latitude, TEXT('N'), TEXT('S')) + TEXT("  ") + Part(Longitude, TEXT('E'), TEXT('W'));
}

bool FLogbook::ReadArchive(const FString& Path, FLogbook& Out)
{
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Json, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root) return false;
	FLogbook Log;
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!Root->TryGetStringField(TEXT("area"), Log.Area) || !Root->TryGetStringField(TEXT("boat"), Log.Boat)
		|| !Root->TryGetArrayField(TEXT("entries"), Rows) || Rows->IsEmpty() || Rows->Num() > 2000) return false;
	for (const auto& Row : *Rows)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Row || !Row->TryGetObject(Object) || !Object->IsValid()) return false;
		const FJsonObject& O = **Object;
		FLogEntry E;
		if (!O.TryGetNumberField(TEXT("unix"), E.UnixTime) || !O.TryGetStringField(TEXT("clock"), E.Clock)
			|| !O.TryGetStringField(TEXT("kind"), E.Kind) || !O.TryGetStringField(TEXT("remarks"), E.Remarks)
			|| !O.TryGetNumberField(TEXT("lat"), E.Latitude) || !O.TryGetNumberField(TEXT("lon"), E.Longitude)
			|| !O.TryGetNumberField(TEXT("course_true"), E.CourseTrue) || !O.TryGetNumberField(TEXT("speed_kn"), E.SpeedKnots)
			|| !O.TryGetNumberField(TEXT("heading_magnetic"), E.HeadingMagnetic) || !O.TryGetNumberField(TEXT("log_nm"), E.LogNm)
			|| !O.TryGetNumberField(TEXT("wind_from"), E.WindFromDeg) || !O.TryGetNumberField(TEXT("wind_kn"), E.WindKnots)
			|| !O.TryGetNumberField(TEXT("sea_m"), E.SeaMeters)) return false;
		Log.MaxSpeedKnots = FMath::Max(Log.MaxSpeedKnots, E.SpeedKnots);
		Log.Entries.Add(MoveTemp(E));
	}
	Log.SessionStartUnix = Log.Entries[0].UnixTime;
	Out = MoveTemp(Log);
	return true;
}

void FLogbook::Save() const
{
	if (FilePath.IsEmpty()) return;
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FLogEntry& E : Entries)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("unix"), E.UnixTime);
		O->SetStringField(TEXT("clock"), E.Clock);
		O->SetStringField(TEXT("kind"), E.Kind);
		O->SetNumberField(TEXT("lat"), E.Latitude);
		O->SetNumberField(TEXT("lon"), E.Longitude);
		O->SetNumberField(TEXT("course_true"), FMath::RoundToDouble(E.CourseTrue));
		O->SetNumberField(TEXT("speed_kn"), FMath::RoundToDouble(E.SpeedKnots * 10.0) / 10.0);
		O->SetNumberField(TEXT("heading_magnetic"), FMath::RoundToDouble(E.HeadingMagnetic));
		O->SetNumberField(TEXT("log_nm"), FMath::RoundToDouble(E.LogNm * 100.0) / 100.0);
		O->SetNumberField(TEXT("wind_from"), FMath::RoundToDouble(E.WindFromDeg));
		O->SetNumberField(TEXT("wind_kn"), FMath::RoundToDouble(E.WindKnots));
		O->SetNumberField(TEXT("sea_m"), FMath::RoundToDouble(E.SeaMeters * 10.0) / 10.0);
		O->SetStringField(TEXT("remarks"), E.Remarks);
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("area"), Area);
	Root->SetStringField(TEXT("boat"), Boat);
	Root->SetArrayField(TEXT("entries"), List);
	FString Json;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
	FFileHelper::SaveStringToFile(Json, *FilePath);
}
