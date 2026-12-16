#pragma once

#include "WorldKit.h"
#include "WaterLife.h"

class ASailingGameMode;

/** A floating row is a chain of rigid units. Fingers share the height of the parent
 * at their hinge. Geometry, joints and water contacts are in map metres, poses in cm. */
struct SAILINGSIM_API FDockMotion
{
	struct FUnit
	{
		FIntPoint Key;
		FVector2D A, B;
		int32 Parent = INDEX_NONE;
		bool bPinned = false;
		FTransform Pose = FTransform::Identity;
		UPrimitiveComponent* Mesh = nullptr;
		bool bActive = false;
	};
	struct FBinding
	{
		UInstancedStaticMeshComponent* Mesh;
		int32 Index;
		FTransform Rest;
		bool bFloat;
	};
	TArray<FUnit> Units;
	TArray<TArray<FBinding>> Bindings;
	TMap<FIntPoint, FKitGeometry> Geometry;

	FKitGeometry& Add(FIntPoint Key, FVector2D A, FVector2D B, int32 Parent = INDEX_NONE);
	int32 Nearest(FVector2D P, bool bRowsOnly = false) const;
	FKitGeometry& RowAt(FVector2D P);
	void Bind(UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Rest, bool bFloat, bool bRowsOnly);
	void Tick(const ASailingGameMode& Mode, FVector2D View);
	void AppendContacts(std::vector<Sailing::FWaterRing>& Rings) const;
	std::vector<Sailing::FWaterRing> Contacts;

	static double Lift(double T, FVector2D P, double Wind, double H, double Vz);
	static FTransform Pose(const FUnit& Unit, double StartCm, double EndCm);
};
