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
	};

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
	/** The foam (0..1) at a map point (0 outside). For the tests. */
	float FoamAt(const FVector2D& Point) const;

	int32 Size() const { return N; }
	float CellSize() const { return Cell; }
	/** Map position (m) of cell (0, 0); rows run north (X), columns east (Y). */
	FVector2D Origin() const { return Corner; }
	const TArray<float>& Heights() const { return H; }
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
		TArray<FVector3f> Values;
	};
	/** This step's stamp (what StepOnce computes for Depth, Stir and StirMid), on the calling thread's workers. */
	void GpuStamp(const TArray<FHull>& Hulls, FGpuStamp& Out) const;
	/** A hull's reach terms for the GPU (SW_WakeNear): her place from the grid's corner (m), the reach squared, the near stir
	 *  and her length Froude number, as StepOnce reckons them. False for a hull without a shape. */
	bool GpuHullTerms(const FHull& Hull, FVector4f& OutPlace, FVector2f& OutTerms) const;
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

private:
	void StepOnce(float Dt, const TArray<FHull>& Hulls);
	/** One cell's stamp from every hull (StepOnce's first loop): draft (faded into the sponge), stir, near stir, mid-stir
	 *  and the highest length Froude number within reach. */
	void StampCell(const TArray<FHull>& Hulls, int32 R, int32 C, float& OutD, float& OutSt, float& OutNr, float& OutMid, float& OutFr) const;
	float DisplacedDepth(const FHull& Hull, const FVector2D& Point) const;
	float DisplacedDepthAttitude(const FHull& Hull, const FVector2D& Point) const;
	float SideRatio(const FHull& Hull, const FVector2D& Point) const;

	int32 N = 0;
	float Cell = 0.2f;
	FVector2D Corner = FVector2D::ZeroVector;
	TArray<float> H, Velocity, Pressure, Depth, PrevDepth, FoamField, SlickField, SlickScratch, FoldField;
	TArray<float> Stir, PrevStir;             // per cell, this step and the last: how hard a hull over it stirs the water (0..1, her speed)
	TArray<float> StirMid, PrevStirMid;       // as Stir, fading to 0 toward her sides: where her bubble trail starts
	TArray<float> NearStir;                   // per cell, this step: the fastest hull within reach of it (0..1, as Stir)
	TArray<float> NearFroude;                 // per cell, this step: the highest length Froude number of a hull within reach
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
