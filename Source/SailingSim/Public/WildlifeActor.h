#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Async/Future.h"
#include "Wildlife.h"
#include "WaterLife.h"
#include <memory>
#include "WildlifeActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class AWaterSurface;

/**
 * Wildlife Phase 1 (docs/wildlife-1/README.md): the distant birds. Runs Sailing::FBirdFlocks on the sim clock from the
 * world's table (<World>.wildlife.json) over a habitat map of the terrain round the camera (rebuilt on a worker once the
 * camera is 1.5 km from its centre), and draws what it returns: far birds (400 m to 2 km) as camera-facing quads whose
 * silhouette and wingbeat M_BirdFar draws from per-instance data, mid and near birds as low bodies per flight style
 * (SM_Bird_<Style>, Tools/blender/build_birds.py) whose wings M_BirdMid flaps. Until those meshes are imported every bird
 * is a quad. Everything is instanced, unshadowed and out of the distance-field and Lumen scenes.
 * -SailingNoWildlife leaves it out; -SailingWildlifeScale=<f> scales every bird's density (1 the tables');
 * -SailingDebugBirds[=<k>] draws every bird k times its size (10) and whole, and pins three quads and three bodies in the
 * view, to find them in a still; -SailingDebugBirdsPlain draws them all with the engine's default material.
 */
UCLASS()
class SAILINGSIM_API AWildlifeActor : public AActor
{
	GENERATED_BODY()

public:
	/** The habitat window's half size and cell (m); rebuilt when the camera is RebuildM from its centre. */
	static constexpr double MapHalfM = 4000.0;
	static constexpr double MapCellM = 50.0;
	static constexpr double RebuildM = 1500.0;
	/** A far bird is never drawn under this many pixels across: smaller, its quad keeps this size and its cover thins. */
	static constexpr double MinPixels = 2.0;
	/** A body only for a bird at least this many pixels across: smaller, its wings are thinner than a pixel and the quad's
	 *  silhouette (held a pixel thick) reads better. */
	static constexpr double BodyMinPixels = 12.0;
	/** The view cone's margin past the screen's corners (deg): birds just off screen are drawn first too. */
	static constexpr double ViewMarginDeg = 8.0;
	/** Per-instance floats of the quads (M_BirdFar) and the bodies (M_BirdMid); keep in step with scripts/import_birds.py. */
	static constexpr int32 FarFloats = 13;
	static constexpr int32 MidFloats = 14;
	/** A body's last three floats: its wing phase, amplitude and fold the frame before (M_BirdMid's previous-frame wing
	 *  beat, so the wings' own motion is in the motion vectors and TSR doesn't smear them). */
	static constexpr int32 MidPrevWing = 11;

	AWildlifeActor();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** The flocks (for tests and the bench line). */
	const Sailing::FBirdFlocks& GetFlocks() const { return Flocks; }
	int32 GetDrawnQuads() const { return DrawnQuads; }
	int32 GetDrawnBodies() const { return DrawnBodies; }

	/**
	 * A far bird's quad (the engine's 1 m plane, +Z its face): turned to the camera with its x along the bird's span as the
	 * camera sees it (the wings foreshortened: OutSpanScale, 0.25..1) and its y up the screen. Sized at least MinPixels
	 * (PixelAngle: radians a pixel) both ways; OutCover is the share of the bird's own size that leaves (1 when it is big
	 * enough), OutWiden how much wider than the foreshortened span the quad is held (1 unless that is under MinPixels).
	 * Shared with SailingSim.Wildlife.Sprites.
	 */
	static FTransform FarQuad(const FVector& BirdCm, const FVector& CameraCm, double HeadingRad, double BankRad, double SpanM,
		double PixelAngle, double& OutSpanScale, double& OutCover, double* OutWiden = nullptr);
	/** A body's transform: its mesh is built along +X (forward), wings on Y, span 1 m (build_birds.py). */
	static FTransform BodyTransform(const FVector& BirdCm, double HeadingRad, double PitchRad, double BankRad, double SpanM);
	/** The flight style's mesh name (SM_Bird_<Name>). */
	static const TCHAR* StyleMeshName(Sailing::EBirdStyle Style);

	/** Wildlife Phase 2b (docs/wildlife-2b): the water life's bodies, SM_WaterLife_<Name> (Tools/blender/build_water_life.py),
	 *  each built at a 1 m animal. */
	enum class EWaterMesh : uint8 { Fish, Ray, Back, Fin, FinTall, Head, Shell, Count };
	/** Per-instance floats of M_WaterLifeMid (scripts/import_water_life.py): flex, fade, wet, the back's and the belly's
	 *  colours, and from WaterPrev the flex, fade and wet the frame before (its previous-frame bend, as M_BirdMid's wings). */
	static constexpr int32 WaterFloats = 12;
	static constexpr int32 WaterPrev = 9;
	/** A fin's mesh is 1 m from its tip to its base, drawn this much deeper than the fin stands over the water. */
	static constexpr double FinBelowM = 0.08;
	/** A water animal's colours (linear): its back and its belly, and how wet it looks (0 a dry shell .. 1 just out). */
	struct FWaterLook
	{
		float Back[3] = { 0.10f, 0.12f, 0.12f };
		float Belly[3] = { 0.55f, 0.57f, 0.56f };
		float Wet = 1.f;
	};
	/** The mesh a drawn body uses: a ray's leap is the Ray, the ocean sunfish's flopping fin the FinTall. */
	static EWaterMesh WaterMeshFor(Sailing::EWaterShape Shape, bool bRay, bool bTallFin);
	static const TCHAR* WaterMeshName(EWaterMesh Mesh);
	static FWaterLook WaterLookFor(const Sailing::FWaterAnimal& Animal);
	/** A body's transform (map frame, cm), its mesh scaled by ScaleM, on water whose surface is SurfaceCm high under it. A
	 *  fin turns (its roll: the sunfish's flop) about the water's surface under its tip, the rest about their origin. Shared
	 *  with SailingSim.Wildlife.WaterBodies. */
	static FTransform WaterBodyTransform(const Sailing::FWaterLifeDraw& D, double SurfaceCm, double ScaleM);
	int32 GetDrawnWaterBodies() const { return DrawnWaterBodies; }
	/** docs/wildlife-perch/: what the birds of a "perch" habitat can stand on in this world: every charted beacon (its piles)
	 *  and light structure, at the tops ANavaidsActor draws, and the marina's timber pilings (AMarinaActor's row pilings every
	 *  9 m and the finger tips' piles, one bird each). Shared with SailingSim.Wildlife.Perches. */
	static void PerchesFor(const struct FLakeData& Lake, std::vector<Sailing::FBirdFlocks::FBirdPerch>& Out);

private:
	UInstancedStaticMeshComponent* MakeIsm(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material, int32 Count, int32 Floats, bool bPrevTransforms);
	void BuildWorld(Sailing::FWildlifeWorld& Out, double CenterN, double CenterE) const;
	void StartMapBuild(double CenterN, double CenterE, bool bWait);
	void GatherObservers(const FVector& CameraMapCm, Sailing::FBirdObservers& Out, double Dt);
	Sailing::FWildlifeConditions Conditions(const FVector& CameraMapCm) const;
	void DrawBirds(const FVector& CameraMapCm);
	/** -SailingDebugBirds / -SailingDebugBirdsPlain: the components and a pinned bird as the engine holds them, for the log. */
	FString DebugState(const FVector& CameraMapCm) const;

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> QuadMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FarMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MidMaterial;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FarIsm;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> StyleIsms;   // by EBirdStyle; null: drawn as quads
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> WaterIsms;   // by EWaterMesh; null: not drawn

	Sailing::FWildlifeTable Table;
	Sailing::FBirdFlocks Flocks;
	// docs/water-touches/: the water life (wildlife Phase 2: fish, schools and boils, fins, heads) run beside the birds; its
	// splashes and rings (the birds' plunges and landings among them) go to the water each frame, and its bodies are drawn
	// (2b: WaterIsms). Off with -SailingNoWaterLife; -SailingNoWaterBodies keeps the splashes and rings without the bodies.
	Sailing::FWaterLife WaterLife;
	bool bWaterLife = false;
	const void* WaterHeightMap = nullptr;   // the habitat map the water life's terrain copy was made with
	TWeakObjectPtr<AWaterSurface> WaterActor;
	std::shared_ptr<const Sailing::FWildlifeHabitatMap> Map;
	TFuture<std::shared_ptr<const Sailing::FWildlifeHabitatMap>> PendingMap;
	bool bMapBuilding = false;
	bool bSecondMap = false;
	double MapTide = 0.0;
	TSet<FIntPoint> HarbourCells;            // 100 m cells holding docks, decks, moored boats or the marina
	TArray<Sailing::FBirdLook> Looks;        // per table bird
	TMap<TWeakObjectPtr<AActor>, FVector> LastVessel;   // power vessels' last place (map cm), for their speed
	double LastSimTime = -1.0;
	int32 Tier = 2;
	int32 FarPool = 0;
	TArray<int32> StylePool;
	int32 DrawnQuads = 0, DrawnBodies = 0, DrawnInView = 0;
	/** One pool's instances held to their birds (Sailing::FBirdDraw::Key) from frame to frame: a bird keeps its instance
	 *  while it is drawn in that pool, so the instance moves as the bird does and the renderer's motion vectors (TSR, motion
	 *  blur) are the bird's own. Handed out nearest first, the instances jumped between birds every frame and TSR smeared
	 *  every near bird (the reel's AA test, Nov 27: hard-edged with AA off). */
	struct FBirdPool
	{
		struct FBird
		{
			uint64 Key = 0;
			FTransform Xf;                // map frame, cm
			float Data[FarFloats > MidFloats ? FarFloats : MidFloats] = {};   // its per-instance floats
		};
		TArray<FBird> Now;                // this frame's birds in the pool, in draw order
		TMap<uint64, int32> SlotOf;       // last frame's birds and their instances
		TArray<uint64> Holder;            // each instance's bird last frame (0 none)
		TArray<FTransform> Last;          // each instance's transform last frame (map frame, cm)
		TArray<FVector3f> LastWing;       // each instance's wing phase, amplitude and fold last frame
		int32 Sent = 0;                   // instances sent last frame (every held one is below it)
	};
	FBirdPool FarSlots;
	TArray<FBirdPool> BodySlots;             // by EBirdStyle
	TArray<FBirdPool> WaterSlots;            // by EWaterMesh (the water life's bodies, held to FWaterLifeDraw::Key)
	TArray<FWaterLook> WaterLooks;           // per table water animal
	TArray<uint8> WaterIsRay, WaterTallFin;  // per table water animal
	TArray<float> WaterFinM;                 // per table water animal: its fin's mesh height (FWaterProfile::FinUpM + FinBelowM)
	int32 WaterPool = 0;
	int32 DrawnWaterBodies = 0;
	// What DrawBirds last sent (it sends only the instances held this frame or the last and, after a move, the parked ones).
	bool bParkedSent = false;
	FVector ParkedAtCm = FVector::ZeroVector;
	FVector ParkedOriginCm = FVector::ZeroVector;
	FString NearestInView;                   // the nearest drawn bird on screen, for the log line
	double DebugSize = 0.0;                  // -SailingDebugBirds: every bird this many times its size (0 off)
	int32 Markers = 0;                       // -SailingDebugBirds: birds pinned in the view (the pools' last slots)
	int32 MarkerQuad = -1;                   // the nearest pinned quad's instance (-1 none)
	bool bPlainDebug = false;                // -SailingDebugBirdsPlain: the engine's default material on every bird
	bool bRaftsLogged = false;               // -SailingBirdRaft's result logged
	double NextLog = 0.0;
};
