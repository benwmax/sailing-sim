#include "ShorePlants.h"
#include "BenchRunner.h"
#include "SailingSettings.h"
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

float SailingPlants::WindRangeM()
{
	float Forced = -1.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingPlantWindRange="), Forced) && Forced >= 0.f) return Forced;
	switch (USailingSettings::Get()->Quality)
	{
	case ESailingQuality::Low: return 0.0f;
	case ESailingQuality::Medium: return 150.0f;
	case ESailingQuality::High: return 300.0f;	// 80/150/300 m within noise on the slip view after #907 (Dec 8): docs/wet-world/
	case ESailingQuality::Ultra: return 300.0f;
	}
	return 160.0f;
}

int32 SailingPlants::ApplyWind(UStaticMeshComponent* C)
{
	static SailingArgs::FCachedFlag StillArg(TEXT("SailingStillPlants"));
	const float Range = WindRangeM();
	if (!C || StillArg.Get() || Range < 1.f) return 0;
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
	if (Swapped > 0) C->SetWorldPositionOffsetDisableDistance(int32(Range * 100.f));
	return Swapped;
}
