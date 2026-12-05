#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;

/**
 * Shore plants in the wind (docs/wet-world/, storm plan item 4). The cattails, rushes and bank grass (MI_World_Reed and
 * MI_World_ReedHead) and the club's Poly Haven grass and ferns (MI_Shore_<x> over M_ShoreFoliage) are drawn with twins that
 * bend in the gust waves (MI_PlantWind_<slot>, MI_ShoreWind_<x>: make_materials.py build_shore_plants). A twin that was never
 * built leaves the plant still, as before; so does -SailingStillPlants.
 */
namespace SailingPlants
{
	/** Past this distance the plants' vertex offset stops running (the material fades it out from 110 to 150 m). */
	constexpr float WpoDisableM = 160.f;

	/** The wind twin's path for a still plant material's name, or empty when it has none. */
	SAILINGSIM_API FString WindTwinPath(const FString& MaterialName);

	/** Swaps every slot of C whose material has a built twin, and stops C's vertex offset past WpoDisableM. Call before
	 *  RegisterComponent. Returns the slots swapped (0 with -SailingStillPlants). */
	SAILINGSIM_API int32 ApplyWind(UStaticMeshComponent* C);
}
