#pragma once

#include "Voyage.h"
#include "GeoAnchor.h"

namespace Sailing { enum class EBoatType : unsigned char; }

// Callbacks use seconds from departure and map-frame metres. The worker gets
// immutable copies of all the data it needs, never a pointer to the game mode.
struct SAILINGSIM_API FVoyageForecast
{
	struct FRow { double Wind; TArray<FVector2D> Speeds; };
	TArray<FRow> Polar;
	Sailing::FGeoAnchor Anchor;
	TFunction<FVoyage::FConditions(double)> Weather;
	TFunction<FVector2D(FVector2D,double)> Current;
	TFunction<double(FVector2D,double)> Tide;
	double Scale = 1.;
	double Reach = 5.;

	void Configure(Sailing::EBoatType Type, const FVoyage& Plan);
	double Speed(double Wind, double Angle) const;
	struct FStep
	{
		double Fraction, Seconds;
	};
	struct FProgress
	{
		double Seconds = 0.;
		double Correction = 0.;
		bool bWaiting = false;
	};
	// A negative time means no arrival within the seven-day forecast.
	FProgress Leg(FVector2D A, FVector2D B, double Start, TArray<FStep>* Steps = nullptr) const;
	int32 FirstBlockedLeg(const FVoyage& Plan,FVector2D Here,const FChartData& Chart,
		TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast,double Delay = 0.) const;
	struct FDeparture { int32 WaitHours = -1; double ArrivalSeconds = -1.; };
	FDeparture BestDeparture(const FVoyage& Plan,FVector2D Here,const FChartData& Chart,
		TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast) const;
	bool SailTurns(FVoyage& Plan,FVector2D From,const FChartData& Chart,
		TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast,double StartSeconds) const;
	FProgress Predict(const FVoyage& Plan, FVector2D Here, int32 End) const;
};
