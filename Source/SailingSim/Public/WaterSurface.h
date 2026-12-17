#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Async/Future.h"
#include "RenderCommandFence.h"
#include "WakeGrid.h"
#include "WaveDetail.h"
#include "HullClip.h"
#include "CapsizeWater.h"
#include "BowCrash.h"
#include "FarWake.h"
#include "ShoreWash.h"
#include "WaterTouch.h"
#include "FoamMemory.h"
#include "GpuSprayPool.h"
#include "WaterSurface.generated.h"

struct FLakeData;
struct FSailingWakeInputs;
namespace Sailing { class FLakeTerrain; }

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
class UTextureRenderTarget2D;
class FSailingWaveFFTState;
struct FGpuDetailCheck;
class FSailingWakeState;
struct FGpuWakeReadback;
class FSailingSprayState;
struct FGpuSprayReadback;
namespace Sailing { class FWaveField; class FWindField; }

/**
 * The lake surface. Nested rings of mesh follow the camera (fine near, coarse far, like a geometry clipmap);
 * M_Water displaces them on the GPU with exactly the wave components the physics floats the boat on.
 * The actor also feeds the material a cat's-paw map from the wind field and a foam map for the boat's wake.
 * Its Z is the still-water level.
 *
 * Visual V4 (Medium and High): M_WaterV4 draws the physics' long waves exactly, the short waves from an FFT of the same
 * spectrum (FWaveDetail, evaluated off the game thread at 30 Hz), whitecaps where the crests fold, the waves every hull
 * in range makes (FWakeGrid) and Single Layer Water coloured per water body. Low keeps M_Water.
 */
UCLASS()
class SAILINGSIM_API AWaterSurface : public AActor
{
	GENERATED_BODY()

public:
	AWaterSurface();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Still-water height in centimeters (world Z). */
	float GetSurfaceZ() const { return GetActorLocation().Z; }

	/** Number of mesh rings (quality tier): 4 on Low, 5 on Medium and High (past about 500 m the far grid carries the horizon). */
	void SetRingCount(int32 Count);

	/** Quality tier: 0 Low (M_Water), 1 Medium (M_WaterV4: FFT chop and the wake grid), 2 High (adds the ripples and
	 *  a larger wake grid). */
	void SetQualityTier(int32 InTier);
	bool IsDetailedWater() const { return bV4; }
	void SetStormWaterFade(float Fade) { StormWaterFade = Fade; }
	/** Visual V5: spray that just hit the camera's glass (1 = a fresh burst, fading over a few seconds). */
	float GetLensSpray() const { return LensSpray; }
	/** docs/gale-spray/: spray drops landing on the boats near the camera, a second (smoothed over about half a second). */
	float GetDeckSprayHits() const { return DeckSprayRate; }

	/** Horizontal choppiness of the drawn waves (Gerstner lambda) and the frequency below which the physics' own trains
	 *  are drawn (above it the FFT takes over): the upper edge of FWaveField's eighth band, so the long waves are exactly
	 *  its first LongComponents trains (wavelengths over 3.6 m). The material uses the same numbers (make_materials.py). */
	static constexpr float Choppiness = 1.5f;
	static constexpr double SplitHz = 0.65727;
	static constexpr int32 LongComponents = 24;
	/** W0: whitecap coverage against the open sea's (Monahan) by water body. Fresh water foams less (smaller, shorter-lived
	 *  bubbles: about 0.4 of the sea's coverage on the lake), the brackish bay about 0.7, the Gulf the full law. */
	static float WhitecapScaleFor(int32 World);
	/** The scale where the boat is (WhitecapScaleFor, but the streamed Texas coast's by the open sea's share there). */
	float WhitecapScaleHere() const;
	/** Scattering albedo at the player, including the transition from bay to Gulf. */
	FLinearColor WaterAlbedoHere() const;
	/** Light air: the share of Monahan's cover that breaks below 12 kn. Monahan's power law is fitted in a breeze and
	 *  still gives 0.04% on the lake at 10 kn, enough for a few metre-long caps in view; Callaghan et al. (2008, GRL 35,
	 *  L23609) put the onset of breaking at 3.7 m/s with cover growing as the cube of the wind above it. 1 from 12 kn,
	 *  ((U - 3.7) / (U12 - 3.7))^3 under it (0.2 at 10 kn), 0 under 7.2 kn. */
	static float WhitecapOnset(float MeanKnots);
	/** docs/lake-body/: the share of the water body's light that leaves through a facet seen at this cosine (n . v), relative
	 *  to straight up: 1 - Fresnel for water (n 1.333) over its value at normal incidence. M_WaterV4's BodyT mirrors it. */
	static float BodyTransmission(float CosView);
	/** docs/lake-streaks/: the windrows' frames. Given the older and newer frame, the cross-fade's start, the smoothed
	 *  direction and the render time, start a new cross-fade (A = B, B = Dir) once the last one has finished and the wind has
	 *  turned kRowTurnDegrees from B. Returns true when it started one. */
	static bool StepRowFrames(FVector2D& A, FVector2D& B, double& FadeStart, const FVector2D& Dir, double Now);
	static constexpr double kRowFadeSeconds = 45.0;
	/** docs/far-grain/ (Bean, Dec 4: distant grain from a high camera, worst in a blow): M_WaterV4's FarCaps vector. x 1 =
	 *  the far caps' fixes on (0 with -SailingClassicFarCaps), y the sea's peak wavelength (m) and z its group speed (m/s),
	 *  from its mean period (the caps' groups), w a real cap's size against 20 kn on the lake (the flecks melt into plain
	 *  cover once a cell is bigger than 12-32 m times it). */
	static FLinearColor FarCapsParams(bool bClassic, double MeanPeriodS, double WindMs, float StormStrength, float WhitecapScale);
	static constexpr double kRowTurnDegrees = 3.0;
	/** docs/small-wave-stutter/ (Bean, Dec 2: the water stutters every 1.5-2 s, the boat and clouds don't): the short
	 *  waves (FWaveDetail) are evaluated at 30 Hz and blended, on a worker, for the instant the next frame draws them
	 *  (Ahead). The frame pair has to advance when Ahead passes the newer frame, not when the clock does, or the blend
	 *  clamps at the newer frame and the chop holds, then jumps (under half speed on ~30% of the PC's frames). */
	static constexpr double kDetailStepSeconds = 1.0 / 30.0;
	/** GPU water: the minute the packed modes are rotated to (float phase stays small: docs/gpu-water). */
	static double GpuModesBase(double T) { return FMath::FloorToDouble(T / 60.0) * 60.0; }
	/** Film mode's -SailingRecordLog: the short-wave pair, the workers in flight and the wake's render clock, one line. */
	FString FilmDebugState() const;
	/** The render clock's step, smoothed (the next frame's length is predicted from it): a frame that repeats the
	 *  clock (photo mode holds the world) leaves it as it is, so the chop doesn't creep back while held. */
	struct FDetailClock
	{
		double LastRender = -1.0;   // the render time at the last call
		double StepSmooth = -1.0;   // < 0 until the clock has stepped once
	};
	/** The instant this frame's blend is drawn at: RenderNow plus the smoothed step (FallbackDt until it has one),
	 *  clamped to one detail step. Advances the clock state. */
	static double DetailAhead(FDetailClock& Clock, double RenderNow, double FallbackDt);
	/** Whether the frame pair (frames at PrevTime and NextTime) must be evaluated again on the game thread: none yet,
	 *  the clock went back past the older frame, or jumped well past the newer one (a long hitch, a skip in time). */
	static bool DetailNeedsRestart(bool bHaveFrames, double PrevTime, double NextTime, double Ahead);
	/** After a restart, the older frame's time: the step boundary at or before Ahead. */
	static double DetailRestartBase(double Ahead) { return FMath::FloorToDouble(Ahead / kDetailStepSeconds) * kDetailStepSeconds; }
	/** The pair advances (when the next frame is ready) while Ahead has reached the newer frame. */
	static bool DetailAdvanceDue(double NextTime, double Ahead) { return Ahead >= NextTime; }
	/** The blend weight toward the newer frame for Ahead (clamped: 1 only while the next frame is late). */
	static float DetailBlendWeight(double PrevTime, double Ahead) { return float(FMath::Clamp((Ahead - PrevTime) / kDetailStepSeconds, 0.0, 1.0)); }
	/** docs/far-cap-sprites/ (far-caps option B): the far caps' sprites, High and Ultra. A tile's cover (Monahan's for the
	 *  local wind, times the water body's share and the light-air onset), and how many sprite slots of a cap's area it
	 *  takes, each live with what probability per 4 s life (mean life 0.7937 of it), so the caps' area is the cover. */
	static double FarCapCover(double WindMs, double Scale, double Onset);
	static void FarCapTilePlan(double Cover, double TileArea, int32& OutSlots, float& OutProb, double CapArea = FarCapArea);
	/** The caps' size step (area over FarCapArea, in quarters) after a replan that planned Total slots at size 1, from Cur
	 *  set SinceChange seconds ago. With hysteresis: a step moves every tile in view to a rebuild, so it rises only when the
	 *  slots at Cur pass the budget by 10% (at once past 50%) and falls only when the lower step fits 90% of it, and either
	 *  waits FarCapStepHoldS after the last change (docs/far-cap-sprites/, the storm hitches). */
	static double FarCapSizeStepNext(double Cur, int32 Total, double SinceChange);
	/** A tile holding Slots caps of CapArea has outgrown them when they can't carry the cover even all live (and it isn't
	 *  at the slot cap already). Not when a fresh plan, with its 30% headroom, would hold more: that rebuilt a tile at every
	 *  rise of the cover. */
	static bool FarCapTileOutgrown(double Cover, double TileArea, double CapArea, int32 Slots);
	static constexpr int32 FarCapMaxSlots = 6000;   // per tile (FarCapTilePlan)
	static constexpr double FarCapStepHoldS = 4.0;
	/** Game-thread time a replan may spend building tiles (at least one is built); the rest wait for the next frames. */
	static constexpr double FarCapBuildBudgetMs = 2.0;
	/** The sprites' share of the far caps at a point (mirrored by M_WaterV4's flecks, which take the rest, and M_FarCap):
	 *  from 300 to 400 m out, faded again from 1100 to 1250 m (under a third of a pixel), and only seen low (from above the
	 *  flat flecks are right, an upright sprite edge-on): gone as the view's rise passes 0.05 to 0.14 of the distance. */
	static float FarCapSpriteWeight(double DistM, double HeightM);
	/** Storm water look (docs/blow-sea/, feedback #27): M_WaterV4's StormWater strength by the air's mean wind in knots,
	 *  0 to 18 kn, a smoothstep to 1 at 26 kn. */
	static double StormWaterStrength(double AirKnots);
	/** M_WaterV4's and M_FarCap's StormWater now: StormWaterStrength of the sea's air wind, 0 with -SailingClassicStormWater. */
	float StormWaterNow() const;
	/** The whitecap scale in a blow: Base (WhitecapScaleFor) raised toward kStormWhitecapScale by the storm water strength. */
	static float StormWhitecapScale(float Base, float Storm);
	static constexpr float kStormWhitecapScale = 0.8f;
	/** Sun glow (docs/sun-glow/): M_WaterV4's SunGlow.x, 0 with -SailingClassicSunGlow, else -SailingSunGlow's scale (1) held to 0..10. */
	static float SunGlowStrength(bool bClassic, float Scale);
	/** Foam memory (docs/foam-memory/): the layer's cells a side on this tier (Tier 1 Medium, 2 High; bUltra the Ultra
	 *  setting), 0 when off (Low, classic water). */
	static int32 FoamMemoryCells(bool bClassic, int32 InTier, bool bUltra);
	/** The significant height of the LongComponents trains alone at a point (sea map ratios included): M_WaterV4's StormWater.y. */
	static double LongSignificantHeightAt(const Sailing::FWaveField& Field, double X, double Y);
	/** Storm water step 6 (docs/storm-water/gale-streaks/): what a gale tears off the caps, by the sea's mean wind. Gale
	 *  0..1 fades in from 24 to 32 kn (Beaufort 7; M_WaterV4's streaks fade in alike), Spindrift 0..1 from 33 to 41 kn
	 *  (Beaufort 8: the crests' edges blow off), Samples the crest points UpdateSpray tries a frame (24, four times that in a
	 *  full gale). */
	/** Storm look item 4: Torn is the share of breaking crests whose lip the wind tears off (a short sheet and a few drops
	 *  streaming downwind, within 25 m of the camera), from Beaufort 6 ("probably some spray") to full by 30 kn, before the
	 *  gale's extra crests (Gale, 24-32 kn) and its spindrift (Beaufort 8, 33-41 kn). */
	/** docs/spray-backlit/: Spume is the share of breaking crests that leave a spume streak, SpumeScale its size. Short of a
	 *  full gale they were a streak up to 3 m across on every crest within 60 m, soft veils all over the sea that read as tan
	 *  blotches (BEN-PC's Gulf Mistral soak at 28 kn); WMO's Beaufort 6-7 has "some spray" and foam "beginning" to blow in
	 *  streaks. A quarter of the crests at 0.4 of the size below the gale, both growing with Gale squared to 1 at 32 kn, so
	 *  a full gale is as it was. */
	struct FGaleSpray { int32 Samples = 24; float Gale = 0.f; float Spindrift = 0.f; float Torn = 0.f; float Spume = 1.f; float SpumeScale = 1.f; };
	static FGaleSpray GaleSprayFor(double MeanKnots);
	static constexpr float kSpumeShareBelowGale = 0.25f;
	static constexpr float kSpumeScaleBelowGale = 0.4f;
	/** docs/spray-backlit/: the peak opacity of a mist puff and a spume streak. At 0.22 and 0.18 a low sun lit them tan over
	 *  the dark sea (BEN-PC's film4 and film5: the streaks went at under half, the round mist puff wanted under half too). */
	static constexpr float kMistAlpha = 0.08f;
	static constexpr float kSpumeAlpha = 0.08f;
	/** docs/spray/: what one spray instance is (FDroplet::Kind). Spume (docs/storm-look/crest-spray/) is the spray the wind
	 *  tears off a breaking crest and the gale's spindrift: it hangs like mist but is drawn as a low streak along the wind. */
	enum class ESprayKind : uint8 { Drops, Sheet, Mist, Spume };
	/** One spray instance as UpdateSpray draws it: a camera-facing quad Length along its motion across the view and Width
	 *  across it (m), with M_Spray's per-instance opacity and grain (1 a clump of drops, 0.6 a sheet, 0 mist). */
	struct FSprayQuad { float Length = 0.f; float Width = 0.f; float Alpha = 0.f; float Grain = 1.f; };
	/** Kind, size (m), age over life (0..1), distance from the camera (m), speed across the view (m/s; for spume, of its
	 *  level motion) and vertical speed (m/s, negative falling). Past 25 m drops lose their grain and grow, and keep the ink
	 *  they had near (SprayInkPerAlpha): they used to gain twelvefold, and the spray off breaking crests read as puffs. */
	static FSprayQuad SprayQuadFor(ESprayKind Kind, float Size, float LifeFrac, float DistM, float AcrossMs, float RiseMs);
	/** M_Spray's mean cover of its quad per unit opacity at a grain (from SPRAY_CODE over 24 seeds: 0.131 mist, 0.057 a
	 *  sheet, 0.026 a clump of drops; Ultra's Fine noise is within a fifth of it). */
	static float SprayInkPerAlpha(float Grain);
	static constexpr float SpumeStreakSeconds = 0.3f;   // a spume streak is as long as this much of its level motion
	static constexpr double FarCapArea = 1.5;      // m^2: one cap's foam on a lake (a metre or two along the wind)
	static constexpr double FarCapTileM = 400.0;   // m
	static constexpr int32 FarCapBudget = 30000;   // slots held at once; past it the caps get fewer and bigger (same cover)
	/** W4: the share of the shoaling term's fold (M_WaterV4's shoalBreak: Jt = J jd - 0.25 shoal x this) for the mean wind.
	 *  Waves break on the bed where they are high for the depth (McCowan: H over about 0.78 d); the lake's light-air chop is
	 *  centimetres in a metre or two, so a shallow slip folded into caps at 6 kn. A smoothstep over 3.7-8.2 m/s (7.2-16 kn),
	 *  the whitecaps' own onset (Callaghan et al. 2008). Keep in step with make_materials.py. */
	static float ShoalFoldScale(float MeanKnots);
	/** W0: the folding threshold M_WaterV4 uses at a pixel: FoamThreshold shifted so coverage scales by the body's scale
	 *  times Monahan's (U_local / U_mean)^3.41, caps cluster in puffs and thin in lulls. CapSlope is the threshold shift
	 *  per e-fold of coverage, measured on the drawn waves (SailingSim.Visual.Whitecaps). Mirrored in make_materials.py. */
	static float FoamThresholdAt(float MeanKnots);
	/** W2: the threshold shift per e-fold grows with the wind (measured on the drawn waves: 0.034 at 10 kn, 0.069 at
	 *  25 kn), so a fixed CapSlope under-applied the lake's and the lulls' scale in a strong breeze (the lake capped 3.3
	 *  to 3.6 times its share at 20 and 25 kn). Mirrored in make_materials.py.
	 *  W8: both refit for the whitecaps' Jacobian (FWaveDetail::CapBlurTexels), which folds less in light air: the sea's
	 *  threshold for Monahan's cover is 0.671 at 10 kn (0.713 before the whitecap mask's finer light-air blur), 0.662 at 14, 0.641 at 20, 0.63 above, falling 0.03 a knot under 10 kn where crests stop breaking (FoamThresholdAt), and the
	 *  shift per e-fold 0.018 at 10 kn to 0.072 at 30 (CapSlopeAt). */
	static float CapSlopeAt(float MeanKnots);
	static float WhitecapThreshold(float LocalOverMean, float WaterScale, float MeanKnots = 14.f);
	/** W8: the fold table (DetailC): per texel of the chop, how folded it is against four thresholds First + k Step
	 *  (a ramp CapRamp wide centred on each). Its mips average cover, where a mip of the Jacobian averages toward 1 (flat)
	 *  and lost every cap past about 40 m from a low camera. CapTable centres the four on the mean wind's threshold, one
	 *  e-fold of cover (CapSlopeAt) apart: the mean reads at an entry, puffs and lulls between. A coarse mip's cover is
	 *  about exponential in the threshold, a single texel's a step: CapCover interpolates in log from mip CapLogMip,
	 *  linearly at mip 0, as M_WaterV4 does. */
	static constexpr float CapRamp = 0.05f;
	/** W8: the drawn surface folds a little less deeply than its CPU copy: on the 20 kn lake the screen's share of
	 *  Jt under 0.7 and 0.8 (-SailingDebugFoam=17, 18) matched the CPU's samples with their deviation from 1 scaled by
	 *  0.85 at both (the texture's bilinear filter and the vertex interpolation of the long trains' fold, not isolated).
	 *  Whitecap mask (docs/water-8/capshape-mac): fitted at 20 kn only, it let the drawn fold overshoot its CPU copy more
	 *  as the wind fell (hard-fold cover 1.55x the lake's target at 20 kn, 2.4x at 16, 3.3x at 12: Monahan's cover falls
	 *  5.8x from 20 to 12 kn, the drawn 2.7x). Each wind's excess over its solved slope gives the scale that lands it:
	 *  0.88 at 20 kn, 0.915 at 16, 0.94 at 12, linear in the wind, held below 12 kn (Callaghan's onset sets the target
	 *  there) and not under W8's 0.85. Likely the long trains, which lose depth to the mesh's interpolation where the
	 *  chop's blurred fold hardly loses any to the texture filter, carry more of the fold as the wind rises.
	 *  Refit (docs/whitecaps-cascade/): with #374's jittered trains and #377's chop cascades the drawn fold ran deeper
	 *  again (crest cover 1.4-2.1x the target at 12-20 kn once the solve sampled 1.7 km); by the same method 0.95 at
	 *  14 kn, 0.94 at 16, 0.91 at 20 (12 kn, on 29 caps, asked 1.0): the same slope, 0.03 higher. */
	static float DrawnFoldScaleAt(float MeanKnots);
	static constexpr float CapLogMip = 3.f;
	static void CapTable(float MeanKnots, float WaterScale, float& OutFirst, float& OutStep);
	static float CapTableEntry(float J, int32 K, float First, float Step);
	static float CapCover(const float Table[4], float Threshold, float MeanKnots, float Mip, float First, float Step);
	/** The shore map (M_WaterV4's ShoreMap: shoaling, swash, calmer water by the docks): water depth (m) on a Res x Res
	 *  grid of CellM cells from Origin (row = north, column = east). The terrain's depth, shallower within a few metres of
	 *  every dock, pier, breakwater and berthed boat standing in the water (0.05 m at its edge, 0.6 m deeper per metre
	 *  out, so the waves lap against it), and over a launch ramp the water over its slab. Each structure reaches until it
	 *  is 2 m deep (ShoreReachM out), past where the material reads the map: docs/ramp-water-patch/ (a square of lapping
	 *  foam by the club ramp, where the stamp stopped at a box inside the ramp's own half width). */
	static void BuildShoreDepth(const FLakeData& Lake, const Sailing::FLakeTerrain& Terrain, const FVector2D& Origin, int32 Res, float CellM,
		TArray<float>& OutDepth, TArray<float>* Contacts = nullptr);
	static constexpr float ShoreReachM = 3.25f;
	/** docs/shore-wash/: the shore map as uploaded, four floats a cell: the depth (as BuildShoreDepth), the seconds a
	 *  wave takes from there to the waterline, and the unit direction it travels (north, east), from
	 *  Sailing::FShoreTravel. M_WaterV4 reads the depth from the first channel as before. */
	static void BuildShoreField(const TArray<float>& Depth, int32 Res, float CellM, TArray<float>& OutPixels);
	/** Waves at the shore (docs/shore-wash/): what the water and the banks' materials read (M_WaterV4's ShoreWash and
	 *  MPC_World.ShoreWash, set by ASailingEnvironment): the wave clock in cycles, the period (s), the wave height (m)
	 *  and on (0 on Low, with -SailingClassicWater and with -SailingClassicShore: the shore is then drawn as before). */
	FLinearColor GetShoreWash() const { return ShoreWashNow; }
	/** Game-thread time spent on the water each frame (the FFT blend and upload, the wake grid), summed: bench.json. */
	static double WaterCpuSeconds;
	/** W2: game-thread time spent on the two-level wind map (bench.json windmap_cpu_ms). */
	static double WindMapCpuSeconds;
	/** Far-cap sprites: game-thread time in UpdateFarCaps (bench.json farcap_cpu_ms; inside water_cpu_ms). */
	static double FarCapCpuSeconds;
	static int32 FarCapSlotsHeld; // at the last plan (bench.json farcap_slots)

	/** Records the boat's stern/bow positions for wake foam (world meters), called by the boat each frame. */
	void SetBoatForWake(const FVector2D& PositionM, float HeadingRad, float SpeedMs, float HeelRad);

	/** Bow wave 2 (docs/bow-wave/): the height (m) the wake grid adds to the water at a map point, from the frame M_WaterV4
	 *  draws (the last upload, sampled bilinearly at texel centres as the material does); 0 outside the grid or before its
	 *  first frame. Lets the bow's curl and spray sit on the water as drawn, the solver's own bow wave included. */
	float DrawnWakeHeightAt(double MapX, double MapY) const;
	/** The cell (m) of the wake step DrawnWakeHeightAt reads (0 before the first): a long hull's grid has cells of 0.75 to 1.5 m. */
	float DrawnWakeCellM() const { return WakeDrawn.Newer >= 0 ? WakeSlotFrames[WakeDrawn.Newer].Cell : 0.f; }
	/** Bow wave 2's switch (docs/bow-wave/): the console's sailing.BowWave2 (default on, GBowWave2 in WaterSurface.cpp, the
	 *  one line to turn it off for a release), off with -SailingClassicBowWave. Off, the curl, the bow spray and the wake
	 *  grid's side foam are as before. */
	static bool BowWave2On();
	/** docs/frigate-teeth/'s wake switch: sailing.WakeFit (default on, GWakeFit), off with -SailingClassicWakePush. Off, every
	 *  hull presses the wake grid by its counted draft and the drawn wake keeps the depression under her, as before. */
	static bool WakeFitOn();
	/** docs/frigate-teeth/: the hull clip fitted to the water mesh over a long hull (sailing.HullClipFit, -SailingClassicHullClipEdge). */
	static bool HullClipFitOn();
	/** docs/frigate-teeth/: a long hull's bow curl sheet (ASailboatPawn::UpdateBowWave) starts at her stem, reads the wake a
	 *  whole cell off her side, and its crest pattern keeps its size (sailing.BowSheetFit, -SailingClassicBowSheet). */
	static bool BowSheetFitOn();
	/** docs/frigate-teeth/: the foam memory reads the boats' wash between the wake grid's cells (sailing.FoamWashFit,
	 *  -SailingClassicFoamWash). */
	static bool FoamWashFitOn();
	/** With FoamWashFitOn, the foam memory steps 30 times a second while a long hull is under way (sailing.FoamWashFast,
	 *  off by default: its uploads cost the PC 4 fps). */
	static bool FoamWashFastOn();
	/** docs/frigate-teeth/: what a ring's snap does about the scene's velocity (sailing.RingSnapCalm, -SailingClassicRingSnap,
	 *  -SailingRingSnapMode=<0|1|2|3>): 0 nothing, as before; 1 the ring's scene velocity is reset; 2 its proxy is remade
	 *  too; 3 (the default) the ring is given its new place as its previous transform for that frame. */
	static int32 RingSnapMode();
	/** Bow wave 3's switch: sailing.BowWave3 (default on, GBowWave3), off with -SailingClassicBowWave3. Off, the wake grid
	 *  makes no fold (1 in the texture's A), so M_WaterV4 draws her waves' crests as before, and the bow's curl
	 *  (M_BowWave's Breaking 0) doesn't break. */
	static bool BowWave3On();
	/** Bow wave 4 (docs/bow-wave-4/): sailing.BowWave4 and not -SailingClassicBowWave4. */
	static bool BowWave4On();
	/** The bow crash kit's switch (docs/bow-crash/): sailing.BowCrash (default on, GBowCrash in BowCrashVisuals.cpp, the one
	 *  line to turn it off for a release), off with -SailingClassicBowCrash. On, every hull has a contact strip: slams and
	 *  slaps throw spray as wings along the flare, mark the wake grid (a ring and foam), jump the bow's curl, and every hull
	 *  in the water gets the curl and the peel. Off, the one-point slam on the first hull as before. */
	static bool BowCrashOn();
	/** docs/far-wake/: every vessel's lane at any distance (High and Ultra; sailing.FarWake, -SailingNoFarWake). */
	static bool FarWakeOn();
	/** This boat's contact strip (BowCrashVisuals.cpp), or null when the kit is off or she is out of reach. */
	const Sailing::FBowCrash* BowCrashFor(const AActor* Boat) const;
	/** Capsize water's switch (docs/capsize-water/): the console's sailing.CapsizeWater (default on, GCapsizeWater in
	 *  CapsizeWaterVisuals.cpp, the one line to turn it off for a release), off with -SailingClassicCapsizeWater. Off, a
	 *  capsized boat makes no splash, rings, foam or streams of her own and the wake grid presses her hull by the heel
	 *  formula, as before. */
	static bool CapsizeWaterOn();
	/** Water touches' switch (docs/water-touches/): the console's sailing.WaterTouches (default on, GWaterTouches in
	 *  WaterTouchVisuals.cpp, the one line to turn it off for a release), off with -SailingClassicWaterTouches. Off, the
	 *  animals' splashes and rings leave the water as it was: no blows on the wake grid, no spray, no rings. */
	static bool WaterTouchesOn();
	/** docs/water-touches/ (AWildlifeActor, each frame): the animals' splashes since the last call (FWaterLife::Splashes, the
	 *  birds' plunges and landings included; added to those waiting) and the rings spreading now (FWaterLife::Rings, ranked
	 *  nearest in view first; they replace the last call's). UpdateWaterTouches draws them on the next tick. */
	void SetWaterTouches(const std::vector<Sailing::FWaterSplash>& NewSplashes, const std::vector<Sailing::FWaterRing>& NewRings);
	/** Nearby moorings contribute only to unused water-touch slots. */
	void SetMooringRings(const std::vector<Sailing::FWaterRing>& NewRings) { MooringRings = NewRings; }

	UPROPERTY(EditAnywhere, Category = "Water")
	float FarPlaneSizeMeters = 40000.f;

	/** The far water past the rings (docs/water-8/edge-mac): square rings of cells that grow with the distance as the
	 *  rings' do (PerSide cells along each side, each square one cell larger than the last), from InnerHalfM to
	 *  OuterHalfM, in centimetres about the centre. Per-vertex curvature (d^2 / 2R) then stays within about 2.5 cm of the
	 *  true drop out to the edge (SailingSim.Visual.FarWaterCurvature); one 40 km quad lay 25 to 50 m down. */
	static void BuildFarGrid(float InnerHalfM, float OuterHalfM, int32 PerSide, TArray<FVector>& OutVerts, TArray<int32>& OutTris);
	/**
	 * Feedback #6 (white lines between the water's tiles as the camera turned): each ring but the first has a hole the next
	 * finer ring fills. The rings snap to the camera on their own grids (RingSnapM: twice their spacing), so their centres
	 * can sit a coarse cell apart; with a hole of N/4 - 1 coarse cells the overlap then fell to nothing on the hole's near
	 * side (the far side had two cells) and the edges met in T-junctions, which the waves pulled open. With N/4 - 2 it is
	 * at least a cell. The guarantee is geometric: the displacement is per vertex on both rings, so only a folding cap
	 * (Jacobian near 0) could carry the fine edge back over the hole's within a cell. Tick, BuildRings and the test read
	 * the spacing, snap and size from here. RingOverlapM: the narrowest overlap in metres for a camera at CamX (m).
	 */
	static float RingSpacingM(int32 Level);
	static float RingSnapM(int32 Level);
	static int32 RingQuads();
	static int32 RingHoleQuads(int32 Level);
	static double RingOverlapM(int32 Level, double CamX);
	/** Where the far grid starts for a ring count: one outer-ring cell inside the outer ring's edge. */
	static float FarGridInnerHalfMeters(int32 InRingCount);
	static constexpr int32 FarGridPerSide = 44;

private:
	void BuildRings();
	void UpdateMaterial();
	void UpdateGustMap();
	void UpdateWakeMap(float DeltaSeconds);
	/** Open sea: uploads the FFT ocean's grids (and its mask when rebuilt) for the material. */
	void UpdateOcean();
	/** Medium and High: (re)configures the FFT short waves from the sea state, blends its 30 Hz frames and uploads them. */
	void UpdateDetail();
	/** The water depth around the boat (shoaling, waves dying on the beach, lapping at the shore and the docks),
	 *  rebuilt on a worker as the boat moves. */
	void UpdateShoreMap();
	/** High: spray thrown up where a bow slams into a wave and blown off breaking crests (CPU droplets, instanced). */
	void UpdateSpray(float DeltaSeconds);
	/** High and Ultra: the far caps' sprites (docs/far-cap-sprites/), placed by tile, their lives in M_FarCap. */
	void UpdateFarCaps(float DeltaSeconds);
	/** Steps the wake grid with every hull in range and uploads it. */
	void UpdateWakeGrid(float DeltaSeconds);
	/** The wake switches (bow waves 2-4, frigate teeth's fit, fill and head) on a grid before it steps, CPU or GPU. */
	static void ApplyWakeSwitches(FWakeGrid& Grid);
	/** docs/gpu-water/: a grid's switches, stamp and hull terms for the GPU solver (the same stamp StepOnce makes). */
	static void FillGpuWakeStamp(FWakeGrid& Grid, const TArray<FWakeGrid::FHull>& Hulls, const TArray<float>& Laps, FSailingWakeInputs& In);
	/** Every hull in the wake grid's reach (shapes copied for a worker), after fitting the grid's cell to the player's boat. */
	void GatherWakeHulls(TSharedPtr<TArray<Sailing::FHullShape>, ESPMode::ThreadSafe>& Shapes, TArray<FWakeGrid::FHull>& Hulls);
	/** Medium and High: the player's hull plan for M_WaterV4, which drops the water inside it (no sea in the cockpit). */
	void UpdateHullClip();
	/** Makes the water material instance for the tier and binds every map to it. */
	void CreateWaterMaterial();
	/** Waits for the background FFT and wake-grid steps (before the grid is rebuilt, and at the end of play). */
	void WaitForWorkers();
	const Sailing::FWaveField* GetWaves() const;
	const Sailing::FWindField* GetWind() const;
	double GetSimTime() const;
	/** The instant the sea is drawn at (ASailingGameMode::GetRenderTime, feedback #26): the long waves' WaveTime, the short
	 *  waves' blend, the ocean's blend and the foam. The wake, spray and wind maps step on GetSimTime. */
	double GetRenderTime() const;

	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Rings;
	UPROPERTY(VisibleAnywhere, Category = "Water") TObjectPtr<UProceduralMeshComponent> FarPlane;
	float StormWaterFade = 0.f;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GustMap;
	/** W2: the far wind map (16 km). GustMap is the near one (3.2 km). */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WindFarMap;
	/** docs/lake-streaks/: the previous whole pass of each wind map; the water blends from it to GustMap/WindFarMap
	 *  (WindBlend) over one pass, so puffs, lulls and the ripples' direction move smoothly instead of ticking. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GustPrevMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WindFarPrevMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WakeMap;
	UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> OceanMaps;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> OceanMaskMap;
	/** docs/big-seas/: FOceanSeas' cascades 1 to 12 (PackAtlas), bound to OceanA while the ocean runs BigSeas. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BigSeasAtlas;
	bool bBigSeasBound = false;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClassicMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> DetailedMaterial;
	/** M_WaterV4's permutations (docs/ship-wake/, docs/far-wake/; WATER_V4_VARIANTS in make_materials.py): index ships + 2 x
	 *  far wake; 0 is M_WaterV4 itself (neither). Loaded on first use; a missing one falls back to M_WaterV4 (it draws
	 *  neither until make_materials.py has built them). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterV4Variants[4];
	bool bWaterV4VariantTried[4] = { true, false, false, false };
	bool bShipVariant = false;          // the ship wakes' code wanted (wake sources present, or lately)
	double LastShipWakeTime = -1.0e9;   // render time a wake source was last present
	/** Picks the permutation for the wake sources present (ship wakes on as one appears, off after a quiet spell) and the
	 *  far wake lanes (FarWakeOn), carrying every parameter over to the new instance. -SailingShipVariant=on|off|auto. */
	void UpdateWaterVariant(int32 SourceCount);
	UMaterialInterface* WaterV4Parent();
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailAMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailBMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailCMap;
	// docs/chop-cascades/: the long chop's height, displacement and whitecap Jacobian (D), slopes and their squares (E).
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailDMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailEMap;
	int32 LongChopCascade = -1;   // its index among the configured cascades
	/** W8: the whitecap threshold solved on the drawn sea (FWaveDetail::CapThreshold), smoothed over a couple of seconds. */
	float CapThrSmooth[4] = { 0.f, 0.f, 0.f, 0.f }, CapSlopeSmooth = 0.f;
	/** The cap thresholds are solved at the short waves' 30 Hz (the blend in between reuses the last): when, and what. */
	double CapsSolvedAt = -1.0;
	float CapsLast[4] = { 0.f, 0.f, 0.f, 0.f }, CapsLastSlope = 0.f;
	/** The foam grid steps at the short waves' 30 Hz too: when it last started. */
	double FoamStepAt = -1.0;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> RippleBMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> CapillaryBMap; // docs/near-water/: the 2-10 cm wavelets near the camera
	/** docs/wake-blend/: the wake grid's last three finished steps (a ring, FWakeBlendClock picks the slots); the water
	 *  blends two of them (WakeGridPrev, WakeGrid, WakeBlend), each read through its own rect (the grid re-centres in
	 *  whole cells between steps). */
	UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> WakeGridMaps;
	FLinearColor WakeSlotRect[FWakeBlendClock::kSlots];
	FWakeBlendClock WakeClock;
	int32 WakeBoundOlder = -1, WakeBoundNewer = -1;   // the slots bound to WakeGridPrev and WakeGrid (-1: bind again)
	/** Each slot's step as uploaded (its heights for DrawnWakeHeightAt: the bow curl meets the blend the water draws). */
	struct FWakeSlotFrame { TSharedPtr<const TArray<float>, ESPMode::ThreadSafe> Pixels; FVector2D Origin = FVector2D::ZeroVector; float Cell = 0.f; int32 N = 0; };
	FWakeSlotFrame WakeSlotFrames[FWakeBlendClock::kSlots];
	FWakeBlendClock::FPick WakeDrawn = { -1, -1, 1.f };   // the pair and blend drawn this frame
	/** Picks this frame's pair of wake steps on the render clock (Dt: this frame's sim time) and sets the water's
	 *  WakeGridPrev, WakeGrid, their rects and WakeBlend. -SailingClassicWakeBlend: the newest alone, as before. */
	void ApplyWakeBlend(float Dt);
	/** W3: the sea map's atlas (SeaState.h): seven tiles of RGBA half floats, re-uploaded when the field gets a new map. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SeaAtlas;
	uint32 UploadedSeaGeneration = 0;
	/** The atlas's half floats are packed on a worker (1.5M texels on the lake: a hitch on the game thread). */
	struct FSeaPixels { TArray<FFloat16> Pixels; int32 Width = 0, Rows = 0, Cols = 0; double OriginX = 0, OriginY = 0, Cell = 0; uint32 Generation = 0; };
	TFuture<TSharedPtr<FSeaPixels, ESPMode::ThreadSafe>> PendingSea;
	bool bSeaPending = false;
	/** Uploads the field's sea map (or unbinds it) when it changed, and sets SeaRect and SeaParams. */
	void UpdateSeaMap();

	int32 Tier = 2;
	bool bV4 = false;
	/** Graphics G8 Ultra showcase: the drawn detail on Ultra tiles twice as far at the same texel (chop 256^2 over 46 m,
	 *  ripples 128^2 over 6.2 m), so the pattern repeats a quarter as often; the wavelength bands, the caps' blur in metres
	 *  and the physics (which never reads this FFT) are unchanged. Opt-in (-SailingUltraDetail): the 4x FFT, cap solve and
	 *  mip packing outran the 30 Hz worker budget and the game thread waited for them (9.8 ms water CPU, Ultra 44 fps at
	 *  1440p against 70 without; docs/graphics-8/ultra). Needs a non-blocking detail pipeline first. */
	bool bUltraDetail = false;
	Sailing::FWaveDetail::FCascadeSpec DrawnChop() const;
	Sailing::FWaveDetail::FCascadeSpec DrawnLongChop() const;
	Sailing::FWaveDetail::FCascadeSpec DrawnRipple() const;
	Sailing::FWaveDetail::FCascadeSpec DrawnCapillary() const;
	struct FDetailFrame
	{
		const Sailing::FWaveDetail* Source = nullptr;
		double Time = 0.0;
		Sailing::FWaveDetail::FGrid Chop, Ripple, Capillary, LongChop;
	};
	using FDetailFramePtr = TSharedPtr<FDetailFrame, ESPMode::ThreadSafe>;
	TSharedPtr<Sailing::FWaveDetail, ESPMode::ThreadSafe> Detail;
	Sailing::FWaveDetailParams DetailConfigured;
	FDetailFramePtr FramePrev, FrameNext;
	FDetailClock DetailClock;   // docs/small-wave-stutter/: the instant the blend aims at
	TFuture<FDetailFramePtr> PendingFrame;
	bool bFramePending = false;
	// The storm hitches (docs/storm-hitches/): a new sea's FWaveDetail is configured and its first two frames evaluated on a
	// worker (26-35 ms on the game thread before); the old detail is drawn until the new one's first frame is due, then
	// Detail, DetailConfigured, LongChopCascade and both frames swap in one frame.
	struct FDetailConfig
	{
		TSharedPtr<Sailing::FWaveDetail, ESPMode::ThreadSafe> Detail;
		Sailing::FWaveDetailParams Params;
		int32 LongIndex = -1;
		FDetailFramePtr Prev, Next;
	};
	using FDetailConfigPtr = TSharedPtr<FDetailConfig, ESPMode::ThreadSafe>;
	TFuture<FDetailConfigPtr> PendingConfig;
	bool bConfigPending = false;
	FDetailConfigPtr ReadyConfig;   // made, waiting for the sim clock to reach its first frame
	int32 DetailConfigLead = 1;      // steps ahead of now a new config's first frame is put (grows after one came too late)
	// Perf 1 fix 5: the detail maps' blend, mips and half-float packing run on a worker for the next frame's time; the
	// game thread hands the finished mips to the render thread (UpdateTextureRegions frees them).
	struct FDetailUpload
	{
		TArray<uint8*> A, B, C, Ripple, Capillary, D, E; // half-float RGBA mips, new[] blocks
		int32 N = 0, RippleN = 0, CapillaryN = 0, LongN = 0;
		// docs/chop-cascades/: the long chop's blended whitecap Jacobian (the foam grid folds it in) and its grid.
		Sailing::FWaveDetail::FGrid LongCap;
		Sailing::FWaveDetail::FCascadeSpec LongSpec;
		float CapFirst = 0.5f, CapStep = 0.05f; // the fold table's thresholds (CapTable)
		// W8: the thresholds that cap Monahan's share of this sea as the mesh draws it at vertex spacings CapSpacing[k]
		// (the long waves' fold fades with the spacing), and the slope at the nearest.
		float CapThr[4] = { 0.f, 0.f, 0.f, 0.f }, CapSlope = 0.f;
		// W4: the blended whitecap Jacobian and what the foam grid needs to read it (tile, chop scale, fold scale).
		std::vector<float> JCap;
		float Tile = 23.f, CapShort = 1.f, FoldScale = 1.f;
		// Foam memory: the long trains as the caps' solve saw them (sea map ratios in), their fold's limit and choppiness, the
		// frame's instant, and the caps' share the solve aimed at.
		TArray<Sailing::FWaveComponent> LongTrains;
		double TrainOmegaMax = 0.0, TrainChop = 1.0, CapTime = 0.0, CapTarget = 0.0;
		~FDetailUpload() { for (uint8* P : A) delete[] P; for (uint8* P : B) delete[] P; for (uint8* P : C) delete[] P; for (uint8* P : Ripple) delete[] P; for (uint8* P : Capillary) delete[] P; for (uint8* P : D) delete[] P; for (uint8* P : E) delete[] P; }
	};
	using FDetailUploadPtr = TSharedPtr<FDetailUpload, ESPMode::ThreadSafe>;
	/** W4 (docs/water-4): the foam the caps leave, on a 64 m grid round the camera (256 cells of 0.25 m), stepped on a
	 *  worker with each detail frame: fed by the caps (the whitecap Jacobian against the solved threshold), decaying on
	 *  Monahan's residual-whitecap timescale and drifting downwind. M_WaterV4 draws what outlives the cap as thin streaked
	 *  residue. Medium and above; -SailingNoFoamGrid turns it off. */
	struct FFoamGrid
	{
		int32 N = 256;
		float Cell = 0.25f;
		int32 OX = 0, OY = 0;          // the grid's first cell, in whole cells of the world (x north, y east)
		TArray<float> F;               // foam, row = x, column = y
		double LastTime = -1.0;
	};
	TSharedPtr<FFoamGrid, ESPMode::ThreadSafe> FoamState;
	struct FFoamFrame { TArray<float> Pixels; float X0 = 0.f, Y0 = 0.f, Size = 0.f; int32 N = 0; float Peak = 1.f; };
	TFuture<FFoamFrame> PendingFoam;
	bool bFoamPending = false;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FoamGridMap;
	void UpdateFoamGrid(const FDetailUploadPtr& Done);
	/** Foam memory (docs/foam-memory/; storm deep dive O2, O4): the foam the breakers leave, remembered for 20-40 s over
	 *  256 m (Medium), 384 m (High) or 512 m (Ultra) round the camera at 1 m (Sailing::FFoamMemory), stepped at 10 Hz on a worker after a detail frame. M_WaterV4
	 *  reads it (FoamMemory: R foam, G freshness; FoamMemoryRect) to draw wind-drawn streaks and the turquoise under fresh
	 *  foam. Medium and above, not with -SailingClassicWater; -SailingNoFoamMemory turns it off, -SailingFoamMemoryHz=<2..30>
	 *  sets the step rate (10). */
	TSharedPtr<Sailing::FFoamMemory, ESPMode::ThreadSafe> FoamMemoryState;
	TFuture<FFoamFrame> PendingFoamMemory;
	bool bFoamMemoryPending = false;
	bool bFoamMemoryEmpty = true;   // the last step left no foam (or none has run): calm water then costs nothing
	double FoamMemoryStepAt = -1.0;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FoamMemoryMap;
	void UpdateFoamMemory(const FDetailUploadPtr& Done);
	// The wake grid's foam (its second channel) as last uploaded, for the foam grid: the boats' wash lingers and drifts too.
	TSharedPtr<const TArray<float>, ESPMode::ThreadSafe> WakeFoamPixels; // the last wake frame (two channels; foam is the second)
	FVector2D WakeFoamOrigin = FVector2D::ZeroVector;
	float WakeFoamCell = 0.25f;
	int32 WakeFoamN = 0;
	TFuture<FDetailUploadPtr> PendingUpload;
	bool bUploadPending = false;

	// docs/gpu-water/ (Jan 15 update, opt-in until the Mac and PC gates and Bean's look): the short waves on the GPU at the
	// frame's own time (SailingWaveFFTRender) into render targets the material reads in the maps' place. The CPU keeps only
	// what it reads itself (the chop's and the long chop's whitecap Jacobian for the cap thresholds and the foam grid): no
	// ripples or capillaries, no blend into maps, no packing, no uploads. -SailingGpuWater[=0|1] or sailing.GpuWater.
	bool bGpuDetail = false;
	/** Whether this run asks for the GPU short waves (the switch; the water also needs V4 and a renderer). */
	static bool GpuDetailWanted();
	/** DetailA, B, C, D, E, RippleB, CapillaryB as render targets (GpuMap*). */
	enum EGpuMap { GpuMapA = 0, GpuMapB, GpuMapC, GpuMapD, GpuMapE, GpuMapRipple, GpuMapCapillary, GpuMapCount };
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> GpuDetailMaps;
	/** A detail's cascades packed for the GPU at one base time (FWaveDetail::PackModes), with the sea's development they
	 *  were configured at (the frame's scale is the development now over it). Slots as FSailingWaveFFTInputs. */
	struct FGpuDetailModes
	{
		const Sailing::FWaveDetail* Source = nullptr;
		TSharedPtr<Sailing::FWaveDetail, ESPMode::ThreadSafe> Keep;   // the detail the modes came from (its specs)
		double TBase = 0.0;
		double Development = 1.0;
		uint64 Id = 0;
		int32 N[4] = { 0, 0, 0, 0 };
		double Tile[4] = { 1.0, 1.0, 1.0, 1.0 };
		TSharedPtr<const TArray<FVector4f>, ESPMode::ThreadSafe> Modes[4];
	};
	using FGpuDetailModesPtr = TSharedPtr<FGpuDetailModes, ESPMode::ThreadSafe>;
	/** Packs every cascade of D (long chop at LongIndex) at base time TBase (a worker can run it). */
	static FGpuDetailModesPtr PackGpuModes(const TSharedPtr<Sailing::FWaveDetail, ESPMode::ThreadSafe>& D, int32 LongIndex, double TBase, double Development, uint64 Id);
	FGpuDetailModesPtr GpuModes;
	TFuture<FGpuDetailModesPtr> PendingGpuModes;
	bool bGpuModesPending = false;
	uint64 GpuModesCounter = 0;
	double DetailDevelopmentNow = 1.0;   // the sea's development this frame (UpdateDetail's P.Development)
	float GpuCapFirst = 0.5f, GpuCapStep = 0.05f;   // the fold table's thresholds from the CPU's cap solve (CapTable)
	TSharedPtr<FSailingWaveFFTState, ESPMode::ThreadSafe> GpuDetailState;
	/** Makes or drops the render targets for the switch and the tier, and binds them (CreateWaterMaterial). */
	void BindGpuDetailMaps();
	/** Keeps the GPU's modes on the drawn detail and the current minute, and renders this frame's maps (Tick, after UpdateDetail). */
	void UpdateGpuDetail();
	/** -SailingGpuWaterCheck: every 2 s the chop's first row read back and held against FWaveDetail::Evaluate (logged). */
	TSharedPtr<FGpuDetailCheck, ESPMode::ThreadSafe> GpuCheck;
	double GpuCheckNext = 0.0;
	void UpdateGpuDetailCheck(double T, double Scale);

	/** docs/gpu-water/ part 2: the wake grid on the GPU (with the short waves, unless -SailingCpuWake): stepped at the
	 *  frame's own time into GpuWakeMap, bound as both WakeGrid and WakeGridPrev (no blend). The CPU grid (Wake) keeps the
	 *  place and makes the hull stamp; its surface is read back a few frames late for the bow curl and the foam grid. */
	bool bGpuWake = false;
	bool bGpuWakeReset = true;
	int32 GpuWakeN = 0;
	float GpuWakeCell = 0.f;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> GpuWakeMap;
	TSharedPtr<FSailingWakeState, ESPMode::ThreadSafe> GpuWakeState;
	TSharedPtr<FGpuWakeReadback, ESPMode::ThreadSafe> GpuWakeRead;
	bool GpuWakeWanted() const;
	/** Turns the GPU wake on or off (to GpuWakeWanted), rebinding the water's wake maps. */
	void SwitchGpuWake();
	void UpdateGpuWake(float DeltaSeconds);
	/** Takes a finished readback for DrawnWakeHeightAt and the foam grid; asks for the next. */
	void PollGpuWakeReadback();

	/** docs/gpu-spray/ (V6): the boats' and crests' spray on the GPU (sailing.GpuSpray, -SailingGpuSpray[=0|1]; High and
	 *  Ultra, off by default). UpdateSpray's emitters hand their drops to GpuSprayPool (EmitGpuSpray) instead of the CPU's
	 *  pool; SailingSprayRender flies them and writes GpuSprayMap, which M_SprayGpu (GpuSprayMesh, one quad a slot) draws.
	 *  The smoking sea's streamers, capsize, touch and strut drops stay on the CPU's pool (Spray). Deck hits and lens drops
	 *  come back as running counts, a few frames late. */
	static bool GpuSprayWanted();
	bool bGpuSpray = false;
	bool bGpuSprayReset = true;
	bool bGpuSprayRowUV = false;
	FGpuSprayPool GpuSprayPool;
	TArray<uint32> GpuSpawnSlots;
	TArray<FVector4f> GpuSpawnDrops;
	/** The pool's anchor (map m; the GPU's drops are metres from it) and the sea grid under the drops (GpuSea: height and
	 *  vertical speed a node, x rows from GpuSeaOrigin, made at GpuSeaTime). */
	FVector GpuSprayAnchor = FVector::ZeroVector;
	TArray<FVector2f> GpuSea;
	FVector2D GpuSeaOrigin = FVector2D::ZeroVector;
	double GpuSeaTime = -1.0;
	/** The next grid, made a slice of rows a frame (GpuSeaNextRow rows done; -1 none under way), swapped in when whole. */
	TArray<FVector2f> GpuSeaNext;
	FVector2D GpuSeaNextOrigin = FVector2D::ZeroVector;
	double GpuSeaNextTime = 0.0;
	int32 GpuSeaNextRow = -1;
	double GpuSprayTime = -1.0;
	uint32 GpuSprayDrawMask = 31u;
	uint32 GpuLiveByKind[4] = {};
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> GpuSprayMap;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> GpuSprayMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GpuSprayMaterial;
	TSharedPtr<FSailingSprayState, ESPMode::ThreadSafe> GpuSprayState;
	TSharedPtr<FGpuSprayReadback, ESPMode::ThreadSafe> GpuSprayRead;
	/** Hull boxes by boat config (GpuSpray::HullBoxFor fits each once): the canoe depth they were fitted at, then four
	 *  float4 a hull (stations, beam, sheer, shape). */
	struct FGpuSprayBoxes { float Depth = -1.f; TArray<FVector4f> Boxes; };
	TMap<const void*, FGpuSprayBoxes> GpuSprayHullBoxes;
	/** UpdateSpray's start: whether this frame's emitters go to the GPU (makes or drops the pool and its mesh). */
	bool BeginGpuSpray(double SimTime, const FVector2D& CamM);
	/** A drop for the GPU (false when its pool, or the bow crash's share of it, is full). */
	bool EmitGpuSpray(const FVector& P, const FVector& V, float Size, uint8 Kind, float Life, bool bBowCrash, const FVector& Wind, double SimTime);
	/** The deck hits and lens drops counted since the last call (from the latest readback). */
	void TakeGpuSprayCounts(int32& OutDeck, int32& OutLens);
	/** UpdateSpray's end: the frame's spawns, step and draw on the render thread. */
	void RenderGpuSpray(float Dt, double SimTime, const FVector& Cam, const FVector2D& CamM, const FVector& WindAt2m, float SpumeAlphaScale, float MistAlphaScale);
	void StopGpuSpray();

	/** docs/gpu-water/ part 3 (hull flow, V5): on with the GPU wake (sailing.HullFlow, -SailingNoHullFlow compares): the
	 *  bubbles under the water (the main grid's from its slick, the fine grid's own), waterline foam for the nearest other
	 *  boats (HullFlow::kLapBoats), and on High and Ultra the fine hull grid with its dense water patch. */
	static bool HullFlowOn();
	bool bHullFlow = false;
	/** The fine hull grid (High, Ultra): FineWake keeps its place and makes its stamp, the GPU holds its surface in
	 *  FineWakeMap (height, foam, bubbles, fold), bound as WakeGridPrev with WakeBlend 2 (small craft) or 3 (large hulls) and its
	 *  rect as WakeGridRectPrev. */
	FWakeGrid FineWake;
	bool bFineWakeOn = false;
	bool bFineWakeReset = true;
	int32 FineWakeN = 0;
	float FineWakeCell = 0.f;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> FineWakeMap;
	TSharedPtr<FSailingWakeState, ESPMode::ThreadSafe> FineWakeState;
	/** The dense water patch over the fine grid (HullFlow::kPatchQuads*): M_WaterV4 with custom primitive data 0 = -1 (the
	 *  rings carry their spacing there, which tells the shader how far to drop them under it: HullPatch). */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HullPatch;
	float HullPatchSpacing = 0.f;
	int32 HullPatchQuads = 0;
	/** The player's boat's length (m), from GatherWakeHulls (the fine grid's cell). */
	float WakePlayerLength = 0.f;
	float WakePlanRadius = 0.f;
	bool bShipFineWake = false;
	/** The fine grid and patch this frame (after the main grid's UpdateGpuWake has built In for its own hulls). */
	void UpdateFineWake(float Dt, bool bMainReset, const TArray<FWakeGrid::FHull>& Hulls, const TArray<float>& Laps,
		const TArray<FWakeGrid::FKick>& Kicks);
	void UpdateHullPatch();
	/** Each hull's waterline foam (HullFlow::LapFor) for the nearest HullFlow::kLapBoats other boats, 0 for the rest and
	 *  the player's. */
	void WakeLaps(const TArray<FWakeGrid::FHull>& Hulls, TArray<float>& OutLaps) const;
	/** Turns the fine grid and patch off (unbinds the fine mode). */
	void StopFineWake();
	FWakeGrid Wake;  // stepped on a worker: touched by the game thread only while no step is pending
	struct FWakeFrame { TArray<float> Pixels; FVector2D Origin = FVector2D::ZeroVector; int32 N = 0; float Cell = 0.f; int64 Steps = 0; };
	TFuture<FWakeFrame> PendingWake;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ShoreMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ShoreContacts;
	// The player's hulls for M_WaterV4's clip (UpdateHullClip), rebuilt when her boat or canoe depth changes.
	UPROPERTY(Transient) TObjectPtr<UTexture2D> HullClipTexture;
	Sailing::FHullClipMap HullClip;
	int32 HullClipBoatType = -1;
	// docs/frigate-teeth/: the clip fitted to the water mesh over a long hull (FHullClipMap::Fitted). The margins the
	// texture holds now (empty: the map as built), and the camera the rings were last placed about (Tick).
	std::vector<float> HullClipMargins;
	bool bLongHull = false;   // the player's boat has a hull of 20 m or more (FHullClipMap::FitsMesh), set by UpdateHullClip
	FVector RingCamPos = FVector::ZeroVector;
	// The rain line (RainLine.h): M_WaterV4's RainLine (travel x, y, edge m, half width m; w 0 = off) and the rain on each
	// side (amount, ring hits, stipple hits), refitted four times per simulation second.
	double RainLineTime = -1.0;
	FVector2D RainLineCamera = FVector2D::ZeroVector;
	int32 RainLineSamples = 0;
	FLinearColor RainLineV = FLinearColor(1.f, 0.f, 0.f, 0.f);
	FLinearColor RainLineA = FLinearColor(0.f, 0.f, 0.f, 0.f);
	FLinearColor RainLineB = FLinearColor(0.f, 0.f, 0.f, 0.f);
	// Hold motion-vector simulation for ring snaps and opt-in patch placement.
	void HoldSnapSimulation(bool bOn);
	bool bSnapSimulationHeld = false;
	FRenderCommandFence HullPatchSnapFence;
	bool bHullPatchFenceStarted = false;
	bool bHullPatchMoveDeferred = false;
	void GiveWaterPreviousLocation(UProceduralMeshComponent* Part, const FVector& At);
	// Last water tick, for -SailingRecordLog. The game mode can log before this actor ticks.
	uint64 WaterPlacementFrame = 0;
	uint32 RingMovedMask = 0;
	bool bWaterCameraSteady = false;
	bool bHullPatchMoved = false;
	bool bHullPatchCompensated = false;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Spray;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> DropletMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SprayMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FarCapMaterial;
	// docs/far-cap-sprites/: one instanced quad mesh per 400 m tile of the ring (Static: placed once, rebuilt only when the
	// tile's cover leaves what its slots hold), its own material instance carrying the tile's live probability.
	struct FFarCapTile
	{
		TObjectPtr<UInstancedStaticMeshComponent> Mesh;
		TObjectPtr<UMaterialInstanceDynamic> Mid;
		int32 Slots = 0;
		double Cover = 0.0;
		double Size = 1.0; // the caps' area over FarCapArea (over the budget)
		float Prob = -1.f; // the live probability for lives starting now (M_FarCap's ProbB)
	};
	TMap<FIntPoint, FFarCapTile> FarCapTiles;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> FarCapKeep; // the tiles' meshes and instances, held for the GC
	float FarCapTimer = 0.f;
	float FarCapYaw = 0.f; // the view's yaw at the last plan (a turn of more than 8 deg plans again at once)
	double FarCapSizeStep = 1.0;        // FarCapSizeStepNext's state: the step new and rebuilt tiles take
	double FarCapStepChanged = -1.0e9;  // world seconds at its last change
	bool bFarCaps = false;
	// Spray (docs/spray/): a clump of droplets, a sheet torn off the bow wave, or the mist they leave (ESprayKind).
	struct FDroplet
	{
		FVector P = FVector::ZeroVector, V = FVector::ZeroVector;
		// (Kept apart from the other pool shares below so parallel branches adding their own flags merge cleanly.)
		uint8 bTouch = 0; // water touches' (an animal's splash): counted against its share of the pool (docs/water-touches/)
		uint8 bStrut = 0; // a foil strut's (docs/bow-wave-4/): counted against its share of the pool
		float Age = 0.f, Life = 1.f, Size = 0.03f;
		uint8 Kind = 0;
		float Seed = 0.f;
		uint8 bCapsize = 0; // capsize water's: counted against its share of the pool, and a drop leaves a fleck of foam where it lands
		uint8 bBowCrash = 0; // the bow crash kit's: counted against its share of the pool (kBowCrashPoolShare)
		uint8 bSmoke = 0;    // docs/gale-spray/: a smoking sea's streamer, counted against SailingGaleSpray::SmokePoolShare
	};
	TArray<FDroplet> Droplets;
	TMap<TWeakObjectPtr<AActor>, FVector> LastBow;
	// Capsize water (docs/capsize-water/): each boat's contacts with the water (CapsizeWaterVisuals.cpp), and the blows and
	// marks on the surface they make, handed to the wake grid's next step (UpdateWakeGrid).
	TMap<TWeakObjectPtr<AActor>, Sailing::FCapsizeWater> CapsizeContacts;
	TArray<FWakeGrid::FKick> PendingKicks;
	bool bClipOffOver = false; // the player's boat is far over: no hull clip (UpdateHullClip)
	Sailing::FHullClipOverSwitch ClipOverSwitch;
	void UpdateCapsizeWater(float DeltaSeconds);
	// The bow crash kit (docs/bow-crash/, BowCrashVisuals.cpp): each boat's contact strip, updated before the wake grid's step
	// (its blows go into it); UpdateSpray throws the wings from this frame's contacts.
	TMap<TWeakObjectPtr<AActor>, Sailing::FBowCrash> BowCrashStrips;
	// -SailingDebugBowCrash: the player's boat's contacts and the bow spray thrown, logged once a second.
	struct FBowCrashStats { int32 Entries = 0; int32 Slaps = 0; int32 Emitted = 0; int32 Refused = 0; float MaxClosing = 0.f; float Seconds = 0.f; };
	FBowCrashStats BowCrashStats;
	void UpdateBowCrash(float DeltaSeconds);
	// Water touches (docs/water-touches/, WaterTouchVisuals.cpp): the animals' splashes waiting for the next tick, the rings now,
	// and the rings packed for M_WaterV4 (TouchRings, TouchP).
	std::vector<Sailing::FWaterSplash> PendingTouches;
	std::vector<Sailing::FWaterRing> TouchRingsNow, MooringRings;
	Sailing::FTouchRingTable TouchTable;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> TouchRingMap;
	bool bTouchRingsOn = false;   // TouchP.z as last set
	struct FWaterTouchStats { int32 Splashes = 0; int32 Kicks = 0; int32 Quads = 0; int32 Refused = 0; int32 Rings = 0; int32 Skipped = 0; int32 Crowded = 0; float Seconds = 0.f; };
	FWaterTouchStats WaterTouchStats;
	void UpdateWaterTouches(float DeltaSeconds);
	// Bow wave 4 (docs/bow-wave-4/, BowWave4Visuals.cpp): a foiler's struts cutting the sea (the Moth flying): a white streak
	// on the wake grid and their sheets and rooster tails from the spray pool (High and Ultra). -SailingDebugStrutSpray logs it.
	struct FStrutStats { int32 Crossings = 0; int32 Kicks = 0; int32 Quads = 0; int32 Refused = 0; float Seconds = 0.f; };
	FStrutStats StrutStats;
	void UpdateStrutSpray(float DeltaSeconds);
	// Far wake lanes (docs/far-wake/, FarWakeVisuals.cpp): FFarWakeMap round the camera, its changed cells uploaded.
	TUniquePtr<Sailing::FFarWakeMap> FarWake;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FarWakeTexture;
	bool bFarWakeWasOn = false;
	void UpdateFarWake();
	void AddKick(const FWakeGrid::FKick& Kick);
	FRandomStream SprayRng = FRandomStream(5);
	float LensSpray = 0.f;
	// docs/gale-spray/: drops that landed on a boat this frame, their rate (a second, smoothed), each hull's last slam plume
	// (sim time) and the driving spray's carried fraction of a drop.
	int32 DeckSprayHitsFrame = 0;
	float DeckSprayRate = 0.f;
	// docs/gale-spray/: this frame's spray update is Medium's smoke-only pool (sailing.MediumSpray).
	bool bSmokeOnlySpray = false;
	TMap<TWeakObjectPtr<AActor>, double> LastPlume;
	float DrivingCarry = 0.f;
	struct FShoreFrame { TArray<float> Pixels, Contacts; FVector2D Origin = FVector2D::ZeroVector; double Level = 0.0; };
	TFuture<FShoreFrame> PendingShore;
	bool bShorePending = false;
	bool bShoreValid = false;
	FVector2D ShoreOrigin = FVector2D::ZeroVector;
	double ShoreLevel = 0.0;
	bool bWakePending = false;
	float WakeDtPending = 0.f;
	float WakeBaseCell = 0.25f; // the tier's wake grid cell (m); a long hull's grid is coarser (FWakeGrid::CellFor)
	const void* UploadedMask = nullptr;
	size_t UploadedMaskHash = 0;

	TArray<float> RingSpacing;
	int32 RingCount = 6;
	FVector2D GustCenter = FVector2D::ZeroVector;
	float GustTimer = 0.f;
	float WakeTimer = 0.f;
	/**
	 * W2: the two-level wind map. Each level is a square of texels fixed to the world and stored wrap-around (a texel
	 * at world index i lives at i mod Res, the texture wraps), so as the boat moves only the texels coming into view
	 * are new. Per texel: the roughness the water shows (rising in seconds, settling over ten), the local wind's
	 * direction, and a slow speed (half a minute) for slicks and windrows. The near level is updated in strips of rows
	 * from the full wind (VelocityAt); the far level from what a sailor reads (ReadableAt).
	 */
	struct FWindTexel { int32 IX = INT32_MIN, IY = INT32_MIN; float Rough = 0.f, Slow = 0.f, DirX = 1.f, DirY = 0.f; double T = 0.0; };
	struct FWindLevel
	{
		int32 Res = 0, Strips = 1, NextStrip = 0;
		float SizeM = 0.f;
		bool bStarted = false;
		FVector2D Center = FVector2D::ZeroVector;
		TArray<FWindTexel> Texels;
		TArray<uint8> Pixels;
		// docs/lake-streaks/: the last whole pass drawn (Pixels is refilled a strip at a time), its centre, the render
		// time it was handed to the water and the time the pass before it took.
		TArray<uint8> Shown;
		FVector2D ShownCenter = FVector2D::ZeroVector;
		double KeyTime = 0.0, KeyPeriod = 0.8;
		bool bKeyed = false;
		/** 0..1: how far the water has blended from the previous pass to Shown at render time Now. */
		float BlendAt(double Now) const { return bKeyed ? float(FMath::Clamp((Now - KeyTime) / FMath::Max(KeyPeriod, 0.05), 0.0, 1.0)) : 1.f; }
	};
	FWindLevel NearWind, FarWind;
	/** W2: the wind's direction smoothed over minutes, which the windrows follow (they realign slowly after a shift). */
	FVector2D WindrowDir = FVector2D(1.0, 0.0);
	bool bWindrowDirSet = false;
	double LastWindrowTime = 0.0;
	/** docs/lake-streaks/: the slicks and windrows lie in two fixed frames, the older (A) and the newer (B) direction, and
	 *  cross-fade over kRowFadeSeconds when WindrowDir has turned kRowTurnDegrees from B: the pattern never slides across the
	 *  water (laid from the map origin, a turning frame swung it round the club). RowDrift (m) carries the windrows' dashes
	 *  downwind on the render clock. */
	FVector2D RowFrameA = FVector2D(1.0, 0.0), RowFrameB = FVector2D(1.0, 0.0);
	bool bRowFramesSet = false;
	double RowFadeStart = -1e9;
	double RowDrift = 0.0, LastRowRender = -1.0;
	/** The shore's wave clock (FShoreWashDrive: stepped on the render clock in UpdateMaterial, from the sea at the boat). */
	Sailing::FShoreWashDrive ShoreDrive;
	double LastShoreRender = -1.0;
	FLinearColor ShoreWashNow = FLinearColor(0.f, 2.f, 0.f, 0.f);
	float RowFadeAt(double Now) const;
	void UpdateWindLevel(FWindLevel& Level, bool bNear, double T);
	/** W2: the trees read the far wind map: their materials (M_Tree*) on the terrain's instanced components are swapped
	 *  for one dynamic instance per material, bound to the map (rescanned every few seconds as trees are placed). */
	void BindTreeWind();
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> TreeWindMids;
	float TreeScanTimer = 0.f;
	TArray<uint8> WakePixels;
	FVector2D WakeCenter = FVector2D::ZeroVector;

	struct FWakePoint { FVector2D Pos; float Age; float Speed; };
	TArray<FWakePoint> WakeTrail;
	FVector2D BoatPos = FVector2D::ZeroVector;
	float BoatHeading = 0.f, BoatSpeed = 0.f, BoatHeel = 0.f;
	float TrailTimer = 0.f;
	bool bStaticParamsSet = false;
	uint32 UploadedDirections = 0; // FWaveField::GetDirectionGeneration of the uploaded Wave%02d
};
