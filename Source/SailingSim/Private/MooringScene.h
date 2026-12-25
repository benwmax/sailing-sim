#pragma once

#include "CoreMinimal.h"
#include "MarinaActor.h"
#include "WaterLife.h"

struct FMarinaBuilding;
struct FDockMotion;
class AWaterSurface;
class ASailingGameMode;

/** Map-local, owned by the marina. All referenced components are registered on that actor. */
struct FMooringScene
{
	TSharedPtr<FDockMotion> Docks;
	struct FPart
	{
		UInstancedStaticMeshComponent* Mesh;
		int32 Index;
		FTransform Local;
		bool bFender;
		double Face = 0.;
		int32 Finger = INDEX_NONE;
	};
	struct FLine
	{
		FVector Rail, Fixed;
		double Slack, Length;
		int32 Section = INDEX_NONE;
		FVector Horn = FVector::ZeroVector;
	};
	struct FBerth
	{
		FBerthedBoat Plan;
		FVector Burgee = FVector::ZeroVector, Stay = FVector::UpVector;
		FTransform Rest;
		double Seed = 0.;
		bool bBlue = false, bActive = false;
		TArray<FVector> Eyes;
		TArray<FPart> Parts;
		TArray<FLine> Lines;
	};

	int32 Add(const FBerthedBoat& Plan, const FTransform& Base, int32 Dress);
	void Bind(int32 Id, UInstancedStaticMeshComponent* Mesh, int32 Instance, const FTransform& At);
	void Build(AMarinaActor& Actor, TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Boats);
	void AddClub(const FMarinaBuilding& B, double Ground, const FVector& Pole);
	void BuildFlags(AMarinaActor& Actor);
	void Tick(const ASailingGameMode& Mode);

private:
	struct FHoist
	{
		FVector A, B, Out;
		int32 Index;
	};
	TArray<FHoist> Hoists;
	UProceduralMeshComponent* Cloth = nullptr;
	TArray<FVector> ClothVertices, ClothNormals;
	TArray<FColor> Colours;
	TArray<int32> Indices;
	void Panel(FVector A, FVector B, FVector C, FVector D, FColor Colour);
	void Fly(FVector Anchor, const FVector& Load, double Phase, bool bClub, FVector Luff = FVector::UpVector);
	void DrawFlags(const ASailingGameMode& Mode, const FVector2D& View);
	void SubmitFlags();
	TArray<FBerth> Berths;
	TWeakObjectPtr<AWaterSurface> Water;
	std::vector<Sailing::FWaterRing> Rings;
	UProceduralMeshComponent* Ropes = nullptr;
	TArray<FVector> Positions, Normals;
	TArray<int32> Triangles;
	UProceduralMeshComponent* Transfer = nullptr;
	TArray<FVector> Marks, MarkNormals;
	TArray<int32> MarkIndices;
	void AddWear(const FTransform& At, double Side, double Radius, double Seed, double Fade);
	void DrawLine(const FLine& Line, const FTransform& Pose, double Radius, bool bJ22);
};
