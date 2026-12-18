#pragma once

#include "CoreMinimal.h"
#include "Math/RotationMatrix.h"

namespace HR69Rig
{
	// The boom and the sliding car each carry a swivel. Local +Z runs from
	// that swivel toward its partner. X is common, so the axles stay parallel.
	struct FTackle
	{
		FTransform Upper;
		FTransform Lower;

		FTackle(const FVector& BoomPin, const FVector& CarPin)
		{
			const FVector Span = (BoomPin - CarPin).GetSafeNormal();
			Upper = FTransform(FRotationMatrix::MakeFromZX(-Span, FVector::ForwardVector).ToQuat(), BoomPin);
			Lower = FTransform(FRotationMatrix::MakeFromZX(Span, FVector::ForwardVector).ToQuat(), CarPin);
		}
	};

	// In order along the sheet, from the spliced eye to the tail.
	inline FName UpperFall(int32 Index)
	{
		static const FName Names[] = { TEXT("Fall0"), TEXT("Fall1"), TEXT("Fall2"), TEXT("Fall3") };
		return Names[Index];
	}

	inline FName LowerFall(int32 Index)
	{
		static const FName Names[] = { TEXT("Return0"), TEXT("Return1"), TEXT("Return2"), TEXT("Return3") };
		return Names[Index];
	}
}
