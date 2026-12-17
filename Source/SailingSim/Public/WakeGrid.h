#pragma once

#include "CoreMinimal.h"
#include "BoatModel.h"
#include <complex>

/**
 * Visual V4: the water the boats push around. A square grid of the surface around the player's boat on which the
 * linear deep-water wave equation is solved exactly, mode by mode in Fourier space (every wavelength at its own
 * speed, omega^2 = g k), forced by every hull in range as a pressure patch on the surface: its draft at each cell, from
 * the physics hull shape at the boat's position, heading, heel and heave. A moving pressure is what makes a ship's
 * waves, so the right patterns come by themselves: the bow wave, the transverse and diverging waves of the Kelvin
 * wake inside about 19.5 degrees, the quarter wave, the hollow along a heeled hull. (Tessendorf's iWave does the same
 * with a truncated convolution kernel; on a grid this fine its truncation gives every wave nearly the same frequency
 * and a 1.7 m wake behind a 6 kn boat instead of 6 m, so the derivative is done spectrally here.)
 * Foam builds where the surface moves fast (the bow wave breaking, the turbulent stern) and fades over a few seconds.
 * The grid stays fixed in the water and re-centres in whole cells as the boat moves; a sponge at the edges lets the
 * waves out. Visual only: the physics never reads it.
 */
class SAILINGSIM_API FWakeGrid
{
public:
	struct FHull
	{
		FVector2D Position;     // map frame, m (body origin: design waterline amidships)
		float Heading = 0.f;    // rad, map frame
		float Heel = 0.f;       // rad, positive = starboard side up
		float Sink = 0.f;       // m the hull sits deeper than its design waterline (heave)
		const Sailing::FHullShape* Shape = nullptr;
		float CanoeDepth = 0.2f;
		float Speed = 0.f;      // m/s through the water
		/** Capsize water (docs/capsize-water/): her body axes in the map frame, for a hull lying far over or turned turtle.
		 *  With them her draft at a cell is found from her whole attitude (DisplacedDepth): the heel formula holds only
		 *  for a hull near upright, and turned turtle the heel reads near 0. Off (false) below 40 deg of tilt. */
		bool bAttitude = false;
		FVector3f AxisX = FVector3f(1.f, 0.f, 0.f), AxisY = FVector3f(0.f, 1.f, 0.f), AxisZ = FVector3f(0.f, 0.f, 1.f);
		/** Bow wave 4 (docs/bow-wave-4/): her own solver limits (LimitsFor): the deepest draft her pressure counts (m), the
		 *  highest or lowest the surface near her may stand (m), and the length Froude number from which her bow wave's crest
		 *  spills white. The defaults are every hull's before (2.3 m, 0.6 m, 0.30). */
		float MaxDepth = 2.3f;
		float MaxHeight = 0.6f;
		float BowFoamFroude = 0.3f;
		/** Bow wave 4: the water between a multihull's hulls (TunnelFor), in her body frame: X from TunnelX0 to TunnelX1, Y
		 *  from TunnelY0 to TunnelY1. Empty (TunnelY1 <= TunnelY0): none. Set on one hull of the boat. */
		float TunnelX0 = 0.f, TunnelX1 = 0.f, TunnelY0 = 0.f, TunnelY1 = 0.f;
	};

	/** Bow wave 4 (docs/bow-wave-4/): a hull's own solver limits by her waterline length (m). Up to 30 m (every boat but the
	 *  frigate: Bluebonnet's 2.28 m canoe was the deepest the solver was tuned on) the limits as before; from 30 to 50 m they
	 *  grow toward a ship's: the frigate's 5.9 m draft pressed a 4 m head on the grid and sat at the 0.6 m clamp (a flat
	 *  white sheet: docs/frigate-import/), so on her 52 m waterline she counts 3.1 m and stands up to 0.95 m. Her bluff bow
	 *  piles water at her stem ("a bone in her teeth") from a length Froude number of 0.14 (6 kn), where a fine bow needs 0.30. */
	struct FLimits
	{
		float MaxDepth = 2.3f;
		float MaxHeight = 0.6f;
		float BowFoamFroude = 0.3f;
	};
	static FLimits LimitsFor(float WaterlineLength);
	/** Bow wave 4: the water between a multihull's hulls, in her body frame, from her hulls: between the innermost sides of
	 *  the outermost hulls (each hull's widest half beam in from its centreline), along the length they share. False (and
	 *  nothing set) for a monohull or hulls that overlap. */
	static bool TunnelFor(const std::vector<Sailing::FHullShape>& Hulls, float& OutX0, float& OutX1, float& OutY0, float& OutY1);
	/** Bow wave 4: how white the crest beside her bow spills at this length Froude number, for a hull whose crest starts to
	 *  spill at Start (0 below it, 1 from 1.4 x Start: 0.30 to 0.42 for a fine bow, as bow wave 2's). */
	static float BowFoamShare(float Froude, float Start) { return Froude > Start ? FMath::SmoothStep(Start, 1.4f * Start, Froude) : 0.f; }

	/** Capsize water (docs/capsize-water/): a blow on the surface (a sail or mast slapping down, a hull landing, a spray drop
	 *  falling back) or a mark on it. Down pushes the water down (m/s, at its centre, a Gaussian of Radius m): the solver
	 *  carries it off as a ring of waves. Foam (0..1) marks the water white there, Calm (0..1) the smooth, ripple-damped
	 *  water under a sail lying on it (the slick channel). */
	struct FKick
	{
		FVector2D At = FVector2D::ZeroVector;
		float Radius = 0.3f;
		float Down = 0.f;
		float Foam = 0.f;
		float Calm = 0.f;
	};

	void Init(int32 InN, float InCell);
	/** The cell size (m) for an N-cell grid around a hull this long (her overall length, m): BaseCell (the tier's), or
	 *  coarser so the grid spans at least kGridLengths of her length. The frigate's 55 m hull filled the High grid's 64 m
	 *  (and overran Medium's 38 m): her bow and stern sat in the sponge and their waves wrapped round the periodic grid, her
	 *  wake drawn ahead of her bow as well as astern, a diamond (Bean, Nov 28: docs/wake-diamond/). */
	static float CellFor(int32 InN, float BaseCell, float HullLength);
	static constexpr float kGridLengths = 3.5f;
	bool IsValid() const { return N > 0; }
	/** Keeps the grid around a point (shifts by whole cells when it drifts more than FollowShare of the grid off centre). */
	void Follow(const FVector2D& Point);
	/** Advances at a fixed 30 Hz, forced by the hulls (and this frame's kicks, applied once before the steps). */
	void Step(float DeltaSeconds, const TArray<FHull>& Hulls, const TArray<FKick>& Kicks = TArray<FKick>());
	/** The solver's fixed step (s). */
	static constexpr float kStepSeconds = 1.f / 30.f;
	/** How many fixed steps Step takes for DeltaSeconds: adds it to InOutAccumulator (capped at four steps, so a long hitch
	 *  drops time rather than running a burst) and takes whole steps off it. Step's own rule, for the tests. */
	static int32 TakeSteps(float& InOutAccumulator, float DeltaSeconds);
	/** Fixed steps taken since the grid was made (Init keeps counting): the solver's own clock is this x kStepSeconds. */
	int64 StepCount() const { return Steps; }
	/** Applies kicks to the surface now (Step does it for its own). */
	void ApplyKicks(const TArray<FKick>& Kicks);
	/** Her draft (m) at a map point, as the step presses it. For the tests. */
	float DraftAt(const FHull& Hull, const FVector2D& Point) const { return DisplacedDepth(Hull, Point); }
	/** docs/frigate-teeth/: the depth (m) the step presses for her at a map point: DraftAt, or for a hull whose head would
	 *  pass kFitHead her own section scaled so its deepest presses kFitHead (FitScale). For the tests. */
	float PushAt(const FHull& Hull, const FVector2D& Point) const { float Out = 0.f; DisplacedDepth(Hull, Point, &Out); return Out; }
	/** docs/frigate-teeth/ (Dec 9 2026): the deepest pressure head (m) a hull may put on the surface. The surface is held
	 *  to +/-0.6 m, so the head that balances a hull has to fit inside that with room for her own waves under her: the
	 *  frigate and Bluebonnet pressed 1.61 m, and the water beside them stood at the +0.6 m limit all round the ship.
	 *  0.45 leaves every hull up to the Catalina 30 (0.44 m) pressing exactly what it did. */
	static constexpr float kFitHead = 0.45f;
	/** The scale on a hull's pressed section for its canoe depth (m): 1 while 0.7 x the depth fits under the head. */
	static float FitScale(float CanoeDepth, float Head = kFitHead);
	/** How far a hull is fitted (0 not at all, 1 scaled to half its head or less): her lane astern is laid wider, whiter
	 *  and longer-lived by it, since the fitted surface no longer thrashes it white. */
	static float FitDepth(float CanoeDepth);
	/** The foam (0..1) at a map point (0 outside). For the tests. */
	float FoamAt(const FVector2D& Point) const;

	int32 Size() const { return N; }
	float CellSize() const { return Cell; }
	/** Map position (m) of cell (0, 0); rows run north (X), columns east (Y). */
	FVector2D Origin() const { return Corner; }
	const TArray<float>& Heights() const { return H; }
	/** docs/frigate-teeth/: the height to draw at cell I: the surface with a fitted hull's own depression given back
	 *  (h + her pressure), so the drawn sea runs level across her skin instead of into a pit under her that the water
	 *  mesh, coarser than her side at her camera's distance, drew as a slope outside her. The same as Heights() away from
	 *  fitted hulls, under every other hull, and with bFillFitted off. */
	float DrawnHeight(int32 I) const { return FMath::Clamp(H[I] + Fill[I], -0.6f, 0.6f); }
	const TArray<float>& Foam() const { return FoamField; }
	/** The turbulent lane a hull leaves (0..1, set by her speed): her wake's smooth track, where the stirred water damps the
	 * wind's ripples for a few lengths astern (sailing-feedback #9). */
	const TArray<float>& Slick() const { return SlickField; }
	/** Bow wave 3 (docs/bow-wave/): how the water bunches into her waves' crests, the Jacobian of the surface's horizontal
	 *  displacement (Tessendorf's choppy waves on the grid's own spectrum: water moves toward each crest and away from each
	 *  trough, as in a Gerstner wave). 1 on flat water, under 1 on a crest (sharper), over 1 in a trough; 0 or less would
	 *  be a fold. M_WaterV4 reads it (the wake texture's A) to sharpen her waves' crests and to let them tip the chop into
	 *  whitecaps. */
	const TArray<float>& Fold() const { return FoldField; }
	/** Height (m) at a map point (0 outside). */
	float HeightAt(const FVector2D& Point) const;

	/** docs/gpu-water/ part 2: the GPU solver (SailingWake.usf) keeps the surface on the GPU; this grid keeps only its place
	 *  and makes each step's hull stamp, the part that needs the hull shapes. The cells a hull presses or stirs: index
	 *  (R * N + C) and (draft m, faded into the sponge as the step does; stir; mid-stir). */
	struct FGpuStamp
	{
		TArray<int32> Cells;
		/** Two a cell: (draft, stir, mid-stir, push), then (tunnel, lane stamp, 0, 0). */
		TArray<FVector4f> Values;
	};
	/** This step's stamp (what StepOnce computes for Depth, Push, Stir, StirMid, Tunnel and LaneStamp), on the calling thread's workers. */
	void GpuStamp(const TArray<FHull>& Hulls, FGpuStamp& Out) const;
	/** A hull's reach terms for the GPU (SW_WakeNear): her place from the grid's corner (m), the reach squared and her height
	 *  limit (MaxHeight); the near stir, her length Froude number, 0 (the caller's waterline foam) and her bow wave's spill
	 *  point (BowFoamFroude), as StepOnce reckons them. False for a hull without a shape. */
	bool GpuHullTerms(const FHull& Hull, FVector4f& OutPlace, FVector4f& OutTerms) const;
	/** docs/frigate-teeth/: how long a fitted hull's lane lasts this step (s; StepOnce's LaneDecay, and the GPU's). */
	float LaneLifeFor(const TArray<FHull>& Hulls) const;
	/** Follow without the surface (the GPU holds it): moves the corner and returns the whole-cell shift (rows, columns) the
	 *  GPU must make (0, 0 when it stays; the first placement is (0, 0) too). */
	FIntPoint FollowCorner(const FVector2D& Point);
	/** One step of the CPU solver of Dt seconds, for SailingSim.Visual.GpuWake.MatchesWakeGrid. */
	void StepOnceForTest(float Dt, const TArray<FHull>& Hulls) { StepOnce(Dt, Hulls); ++Steps; }
	/** The surface's vertical velocity (m/s), for the tests. */
	const TArray<float>& VelocityField() const { return Velocity; }

	/** Bow wave 2 (docs/bow-wave/): foam where a hull's bow wave presses up beside her once she is fast for her length
	 *  (AWaterSurface sets it from AWaterSurface::BowWave2On before each step). */
	bool bBowFoam = true;
	/** Bow wave 3 (docs/bow-wave/): make the fold (Fold); off, it stays 1 and the step skips its transform (AWaterSurface sets
	 *  it from AWaterSurface::BowWave3On before each step). */
	bool bFold = true;
	/** How far the point may drift off the grid's centre (share of its size) before Follow re-centres it: a quarter for the
	 *  main grid; docs/gpu-water/ part 3's fine hull grid follows within a few cells (HullFlow::kFineFollowShare). */
	float FollowShare = 0.25f;

	/** Bow wave 4 (docs/bow-wave-4/): the white water between a multihull's hulls (AWaterSurface sets it from
	 *  AWaterSurface::BowWave4On before each step; off, a hull's tunnel is ignored). */
	bool bTunnelFoam = true;
	/** Christmas water (docs/xmas-water/): the white water spreads as it ages, so the narrow white of the bow wave and the
	 *  churn behind her opens into a wider, thinner turbulent wake that M_WaterV4 draws as lace (its wakeBreak over the
	 *  bubbles: thin foam shows only in the bubble patches). Off for the tests' grids, which hold the foam as it was;
	 *  AWaterSurface turns it on (-SailingClassicWakeFoam keeps it off). */
	bool bFoamSpread = false;
	/** The spread (m^2/s: a stripe 0.6 m wide is about 2 m of thin white 2 s astern) and the foam's life with it on (s; 4
	 *  without): diffusion thins the white below M_WaterV4's foam threshold, so it lasts longer and reads as aerated wash. */
	float FoamDiffusion = 0.12f;
	float FoamSpreadLife = 7.f;
	/** Foam at the hull (docs/wake-foam-hull/): the spread neither drains white into the water under a hull (her bottom is
	 *  a wall to it, not a sink) nor thins the white her stern stamps in the step it is laid, so the wake stays joined to her
	 *  transom and opens out only behind it. Off: the first spread (61ee44f67), whose zeroed hull cells pulled the white
	 *  away from her stern (weaker contact at the transom in the Dec 17 A/B). -SailingClassicFoamContact turns it off. */
	bool bFoamHullContact = true;
	/** How long (s) the white her stern stamps holds against the spread (fading as exp(-t / this)): the first metre or two
	 *  astern stay as white as without the spread, then the band opens out. */
	float FoamContactSeconds = 0.8f;
	/** The tunnel share (0..1) of a map point for a hull: inside the water between her hulls, fading over her ends. For the tests. */
	float TunnelAt(const FHull& Hull, const FVector2D& Point) const;
	/** docs/frigate-teeth/: a deep hull's push scaled to the head the surface can hold (kFitHead). Off: the counted draft
	 *  for every hull, as before (AWaterSurface sets it from AWaterSurface::WakeFitOn before each step). */
	bool bFitPush = true;
	/** The head a fitted hull's push is scaled to (m): kFitHead. A tuning knob for stills (-SailingWakeFitHead=<m>): a
	 *  larger head makes a deep hull's waves taller, and the state's limit rises with it (StateLimit) so the water under
	 *  her still fits; the drawn wake stays within +/-0.6 m either way. */
	float FitHead = kFitHead;
	/** The limit the solver's state is held to (m): 0.6, or 1.35 x a raised FitHead. */
	float StateLimit() const { return bFitPush && FitHead > kFitHead ? FMath::Max(0.6f, 1.35f * FitHead) : 0.6f; }
	/** docs/frigate-teeth/: DrawnHeight gives a fitted hull's depression back (AWaterSurface: off with bFitPush, or alone
	 *  with -SailingNoWakeFill). */
	bool bFillFitted = true;

private:
	void StepOnce(float Dt, const TArray<FHull>& Hulls);
	/** One cell's stamp from every hull (StepOnce's first loop; GpuStamp sends the same to the GPU). */
	struct FCellStamp
	{
		float D = 0.f, Push = 0.f, St = 0.f, Nr = 0.f, Mid = 0.f, Fr = 0.f, Bf = 0.f, HMax = 0.6f, Tu = 0.f, Lane = 0.f;   // HMax starts at kMaxHeight
	};
	FCellStamp StampCell(const TArray<FHull>& Hulls, int32 R, int32 C) const;
	float DisplacedDepth(const FHull& Hull, const FVector2D& Point, float* OutPush = nullptr) const;
	float DisplacedDepthAttitude(const FHull& Hull, const FVector2D& Point) const;
	float SideRatio(const FHull& Hull, const FVector2D& Point) const;

	int32 N = 0;
	float Cell = 0.2f;
	FVector2D Corner = FVector2D::ZeroVector;
	TArray<float> H, Velocity, Pressure, Depth, PrevDepth, FoamField, SlickField, SlickScratch, FoldField;
	TArray<float> Push;                       // per cell, this step: the depth pressed (Depth, or a fitted hull's scaled section)
	TArray<float> Fill;                       // per cell: the head a fitted hull presses there (DrawnHeight gives it back)
	TArray<float> Stir, PrevStir;             // per cell, this step and the last: how hard a hull over it stirs the water (0..1, her speed)
	TArray<float> StirMid, PrevStirMid;       // as Stir, fading to 0 toward her sides: where her bubble trail starts
	TArray<float> LaneStamp, PrevLaneStamp;   // per cell, this step and the last: the foam a fitted hull over it leaves as she passes (0 for the others)
	TArray<float> LaneFoam;                   // per cell: a fitted hull's lane (0..1), lasting longer than FoamField's own decay
	TArray<float> FoamFloor;                  // per cell: the white a hull's stern stamped, fading over FoamContactSeconds (kept through the spread)
	TArray<float> NearStir;                   // per cell, this step: the fastest hull within reach of it (0..1, as Stir)
	TArray<float> NearFroude;                 // per cell, this step: the highest length Froude number of a hull within reach
	TArray<float> NearBowFoam;                // per cell, this step: the most a nearby hull's bow wave spills white (BowFoamShare)
	TArray<float> NearClamp;                  // per cell, this step: the height limit (m), the largest of the hulls within reach
	TArray<float> Tunnel;                     // per cell, this step: the water between a multihull's hulls (0..1, her speed)
	TArray<float> Omega;                      // per mode, rad/s (deep water)
	TArray<std::complex<float>> Spectrum;     // scratch
	TArray<std::complex<float>> Displacement; // scratch: the horizontal displacement, X real and Y imaginary (bow wave 3)
	float Accumulator = 0.f;
	int64 Steps = 0;
	bool bHasDepth = false;
	bool bPlaced = false;
};

/**
 * docs/wake-blend/ (Dec 4 2026, the wake judder): the grid steps at a fixed 30 Hz on a worker and each finished step was
 * uploaded, a frame late, into one texture the water read as it was: at 45-60 fps the wake moved on some frames and held
 * on others. AWaterSurface now keeps the last three finished steps in a ring of three textures and the water blends two
 * of them, at a render clock that runs about one step behind the newest (so the blend never runs past it). Three, not
 * two: a finished step arrives when the frames have added up to a step, so its lag behind the frame jitters by up to a
 * step, and a window of two steps lets the clock run at the frames' own pace through that jitter (two textures held the
 * pace on 96% of the PC's VSync-off frames, three on all of them). Plain logic, so SailingSim.Visual.WakeBlendClock
 * replays recorded frame times through it.
 */
struct SAILINGSIM_API FWakeBlendClock
{
	static constexpr int32 kSlots = 3;
	/** The two slots the water draws this frame and the blend toward the newer (0 = the older, 1 = the newer). */
	struct FPick
	{
		int32 Older = 0;
		int32 Newer = 0;
		float Blend = 1.f;
	};
	/** A finished step's frame arrived at solver time T (s). Returns the slot to upload it into: the newest again when
	 *  it holds no new step (same T), else the oldest, which becomes the newest. Time going back (a new grid) restarts. */
	int32 Arrive(double T);
	/** Advances the render clock by Dt (s; 0 while the world is held) and picks the pair to draw. Until three steps have
	 *  arrived, the newest alone. */
	FPick Advance(double Dt);
	/** The newest slot (-1 before the first frame). */
	int32 NewestSlot() const { return Newest; }
	/** The solver time (s) a slot holds (< 0 if empty). */
	double SlotTime(int32 Slot) const { return Times[Slot]; }
	/** The render clock (s, the solver's clock): where the drawn wake is. */
	double RenderTime() const { return Render; }
	void Reset();

	/** How far behind the newest step the render clock is kept on average (s): one step, the middle of the window. */
	static constexpr double kTargetLag = FWakeGrid::kStepSeconds;
	/** How fast the clock's pace leans toward that (share of the error per step of time): small, so a frame's advance
	 *  stays within a few percent of its length. */
	static constexpr double kPaceGain = 0.05;

private:
	double Times[kSlots] = { -1.0, -1.0, -1.0 };
	int32 Newest = -1;
	int32 Filled = 0;
	double Render = 0.0;
	double Lag = 0.0;   // the smoothed distance from the render clock to the newest step (s)
	bool bRunning = false;
};
