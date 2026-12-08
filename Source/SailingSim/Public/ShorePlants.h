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
	/** How far the plants move, m, by tier (Low 0: still; Medium 150, High and Ultra 300: wet_world.PLANT_RANGE_M), or
	 *  -SailingPlantWindRange=<m> for measuring. The material fades the motion out over 69-94% of it (MPC_World.PlantWindRange)
	 *  and the components stop running the vertex offset at the range itself. */
	SAILINGSIM_API float WindRangeM();

	/** The wind twin's path for a still plant material's name, or empty when it has none. */
	SAILINGSIM_API FString WindTwinPath(const FString& MaterialName);

	/** Swaps every slot of C whose material has a built twin, and stops C's vertex offset past WindRangeM(). Call before
	 *  RegisterComponent. Returns the slots swapped (0 with -SailingStillPlants or a range of 0, as on Low). */
	SAILINGSIM_API int32 ApplyWind(UStaticMeshComponent* C);
}
