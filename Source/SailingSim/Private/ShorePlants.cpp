#include "ShorePlants.h"
#include "BenchRunner.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"

FString SailingPlants::WindTwinPath(const FString& MaterialName)
{
	if (MaterialName == TEXT("MI_World_Reed") || MaterialName == TEXT("MI_World_ReedHead"))
	{
		const FString Slot = MaterialName.RightChop(9);   // after "MI_World_"
		return FString::Printf(TEXT("/Game/World/MI_PlantWind_%s.MI_PlantWind_%s"), *Slot, *Slot);
	}
	if (MaterialName.StartsWith(TEXT("MI_Shore_")))
	{
		const FString Rest = MaterialName.RightChop(9);   // after "MI_Shore_"
		return FString::Printf(TEXT("/Game/World/Shore/MI_ShoreWind_%s.MI_ShoreWind_%s"), *Rest, *Rest);
	}
	return FString();
}

int32 SailingPlants::ApplyWind(UStaticMeshComponent* C)
{
	static SailingArgs::FCachedFlag StillArg(TEXT("SailingStillPlants"));
	if (!C || StillArg.Get()) return 0;
	int32 Swapped = 0;
	for (int32 I = 0; I < C->GetNumMaterials(); ++I)
	{
		const UMaterialInterface* M = C->GetMaterial(I);
		const FString Path = M ? WindTwinPath(M->GetName()) : FString();
		if (Path.IsEmpty()) continue;
		if (UMaterialInterface* Twin = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet)))
		{
			C->SetMaterial(I, Twin);
			++Swapped;
		}
	}
	if (Swapped > 0) C->SetWorldPositionOffsetDisableDistance(int32(WpoDisableM * 100.f));
	return Swapped;
}
