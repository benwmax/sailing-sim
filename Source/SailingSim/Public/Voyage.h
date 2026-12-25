#pragma once

#include "CoreMinimal.h"

struct FLakeData;
struct FVoyageForecast;
struct FChartData;
namespace Sailing { struct FGeoAnchor; }

struct SAILINGSIM_API FVoyage
{
	using FRoute = TArray<TPair<FString, FVector2D>>;
	FRoute Marks;
	int32 Next = 0;
	int32 Knots = 5;
	bool bBoatSpeed = true;
	FVector2D Origin = FVector2D::ZeroVector;
	FVector2D Position = FVector2D::ZeroVector;
	double Heading = 0;

	// A destination and its intermediate marks are a single undoable addition.
	TArray<int32> Groups;
	bool Append(const FLakeData& Lake, FVector2D Here, FString Label, FVector2D To, bool bPort);
	// Route each candidate segment before committing the complete group.
	bool RouteLast(FVector2D From, const FChartData& Chart, TFunctionRef<double(FVector2D)> Depth,
		double Draft, double ReefEast, const FVoyageForecast* Model = nullptr, double StartSeconds = 0.);
	struct FConditions { double WindKnots, FromDeg, Rain; };
	double ForecastHours(const Sailing::FGeoAnchor& Anchor, FVector2D Here,
		TFunctionRef<FConditions(double)> Forecast) const;
	bool Undo();
	bool Advance(FVector2D Here);
	double RemainingNm(const Sailing::FGeoAnchor& Anchor, FVector2D Here) const;
	FString Arrival(double Nm, double LocalUnix) const;
	bool Save(const FString& Path, const FString& World) const;
	bool Load(const FString& Path, const FString& World);
};
