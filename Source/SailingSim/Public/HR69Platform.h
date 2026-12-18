#pragma once

#include "CoreMinimal.h"

namespace HR69Platform
{
	// Boat-local centimetres. These are the hinge and clevis centres in hr69_stern.py.
	inline const FVector Hinge(-1078, 0, 45);
	inline const FVector Head(-966, 0, 150.5);
	inline const FVector Foot(-1181, 0, 49.7);
	constexpr double HalfSpacing = 170.7;
	constexpr double DoorSeconds = 5.;
	constexpr double LadderSeconds = 2.6;
	constexpr double TravelSeconds = DoorSeconds + LadderSeconds;

	// The Gallery pieces are in the fully deployed pose. The two actuators
	// share their three meshes, captured on the port side.
	enum EPart { Garage, Tender, Leaf, BoardingSlide, Boarding, Boarding2, Boarding3, Boarding4,
		SwimSlide, Handles, Swim, Swim2, Swim3, Swim4, Cylinder, Sleeve, Piston, PartCount };
	inline constexpr const TCHAR* Parts[] = {
		TEXT("TenderGarage"), TEXT("InflatableTender"), TEXT("BathingPlatform"),
		TEXT("BoardingLadderSlide"),
		TEXT("BoardingLadderStage1"),
		TEXT("BoardingLadderStage2"),
		TEXT("BoardingLadderStage3"),
		TEXT("BoardingLadderStage4"),
		TEXT("SwimLadderSlide"),
		TEXT("SwimLadderHandles"),
		TEXT("SwimLadderStage1"),
		TEXT("SwimLadderStage2"),
		TEXT("SwimLadderStage3"),
		TEXT("SwimLadderStage4"),
		TEXT("PlatformCylinder"), TEXT("PlatformSleeve"), TEXT("PlatformPiston")
	};
	static_assert(UE_ARRAY_COUNT(Parts) == PartCount);
	inline FString Path(const TCHAR* Part)
	{
		return FString::Printf(TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_%s.SM_Veyrholm_%s"), Part, Part);
	}

	inline double Advance(double Phase, bool bMoored, double Seconds)
	{
		return FMath::Clamp(Phase + (bMoored ? Seconds : -Seconds) / TravelSeconds, 0., 1.);
	}

	// The slide carries the hinge aft before the rails swing clear. Each
	// inner tube then extends relative to its neighbour, keeping the steps rigid.
	struct FLadderPose
	{
		FTransform Slide, Grips, Stages[4];

		FLadderPose(bool bSwim, double Seconds)
		{
			const FVector Pivot = bSwim ? FVector(-1206.8,0,37.5) : FVector(-1099.7,121.35,177.7);
			const FVector Axis = (bSwim ? FVector(-.172,0,-1) : FVector(-44,0,-132.7)).GetSafeNormal();
			const double T = Seconds - (bSwim ? .18 : 0.);
			const FVector Offset((bSwim ? 72. : 84.) * (1. - FMath::SmoothStep(0., .74, T)), 0, 0);
			Slide = FTransform(Offset);
			auto Rotate = [&](FVector Pin, double Angle)
			{
				const FQuat Q(FVector::RightVector, Angle);
				return FTransform(Q, Pin - Q.RotateVector(Pin) + Offset);
			};
			Grips = Rotate(Pivot + FVector(8.7,0,0), FMath::DegreesToRadians(96.) * (1. - FMath::SmoothStep(.74, 1.45, T)));
			const double Angle = FMath::Atan2(-Axis.Z, -Axis.X) * (1. - FMath::SmoothStep(.74, 1.54, T));
			const FTransform Rail = Rotate(Pivot, Angle);
			double Nested = 0.;
			for (int32 I = 0; I < 4; ++I)
			{
				if (I)
				{
					const double Start = 1.43 + (I-1) * .18;
					Nested += (bSwim ? 19.7 : 22.5) * (1. - FMath::SmoothStep(Start, Start + (bSwim ? .63 : .81), T));
				}
				Stages[I] = Rail;
				Stages[I].AddToTranslation(Rail.TransformVector(-Nested * Axis));
			}
		}
	};

	struct FPose
	{
		FTransform Door, Barrel, Tube, Rod;

		explicit FPose(double Phase)
		{
			// A single reversible stroke, easing to rest at both mechanical stops.
			const FQuat Q(FVector::RightVector, HALF_PI * (1. - FMath::SmoothStep(0., 1., Phase)));
			Door = FTransform(Q, Hinge - Q.RotateVector(Hinge));
			const FVector Lower = Door.TransformPosition(Foot);
			const FVector Extended = Foot - Head;
			const FVector Current = Lower - Head;
			const FQuat Turn = FQuat::FindBetweenNormals(Extended.GetSafeNormal(), Current.GetSafeNormal());
			// Rigid sections. The gland follows the head pin and the piston eye
			// follows the leaf pin. Split the stroke between the two sliding seals.
			const FVector Offset = Lower - Head - Turn.RotateVector(Extended);
			Barrel = FTransform(Turn, Head - Turn.RotateVector(Head));
			Tube = Barrel;
			Tube.AddToTranslation(Offset * .5);
			Rod = Barrel;
			Rod.AddToTranslation(Offset);
		}
	};
}
