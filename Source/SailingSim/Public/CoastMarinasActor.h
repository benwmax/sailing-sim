#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CoastMarinasActor.generated.h"

class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
struct FLakeData;
namespace Sailing { class FWaveField; }
struct FBerthedBoat;
struct FKitGeometry;

/**
 * Graphics G7: the coast's marinas from the G2 piers pack (FLakeData::MooredBoats, the "floating" docks): every boat the
 * 2018 lidar saw where the map has water, as a marina neighbour in one of the berthed dresses (a sailboat by her length,
 * a power boat by hers: runabout, express cruiser, trawler yacht, sportfisherman or motor yacht), and the floating
 * walkways inferred between their rows. Both float: they stay at the water's level while the coast's terrain follows the
 * tide. Medium and High.
 */
UCLASS()
class SAILINGSIM_API ACoastMarinasActor : public AActor
{
	GENERATED_BODY()

public:
	ACoastMarinasActor();
	virtual void BeginPlay() override;

	/** The neighbour each moored boat becomes (class by length and mast, scale to her length), for drawing and tests. */
	static void PlaceBoats(const FLakeData& Lake, TArray<FBerthedBoat>& Out);

	virtual void Tick(float DeltaSeconds) override;
	struct FMooring
	{
		int32 Hull, First, End;
		FVector Dock, Deck;
	};
	static void BuildBiminiBerths(const FLakeData& Lake, FKitGeometry& G, TArray<FBerthedBoat>& Placed, TArray<FMooring>* Lines = nullptr);

	static FVector2D BiminiBend(const FLakeData& Lake);
	static TArray<FVector2D> ChannelLoop(const FLakeData& Lake,FVector2D Player,double Range,FString& Port);
	static FTransform BerthPose(const Sailing::FWaveField& Water, double Time, const FTransform& Rest);

private:
	struct FPartBatch
	{
		TArray<int32> Hull;
		TArray<FTransform> Local, Current;
	};
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> LineMesh;
	TArray<FMooring> Lines;
	TArray<FVector> LineRest, LineVertices;
	TArray<double> LineWeights;
	TArray<FPartBatch> Parts;
	TArray<FTransform> RestPoses, Poses;
	void AnimateBerths(const class ASailingGameMode& GM);
	void UpdateBimini(const FLakeData& Lake);
	bool bBiminiBuilt = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> BiminiBoats;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> BiminiFloats;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Boats;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Walkways;
};
