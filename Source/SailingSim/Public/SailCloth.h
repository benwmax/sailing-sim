#pragma once

#include "CoreMinimal.h"
#include "Sail.h"
#include "ProceduralMeshComponent.h"

/**
 * Visual V3: the sails as cloth.
 *
 * Shape. Each frame the sail's target shape comes from the physics strips (Sail.h): the chord angle (twist), camber and
 * flow of every strip, interpolated over a finer grid (rows up the luff, columns along the chord), with the planform
 * from the sail's geometry: luff line, chords, a headboard on the main, the roach. The rendered sail is the one the
 * forces came from (SailingSim.Visual.SailShape).
 *
 * Cloth. On Medium and High a light position-based cloth layer follows that target: stiffly where the sail is drawing,
 * loosely where it luffs, so an eased sail flogs and a blown spinnaker collapses and refills; the leech flutters at
 * speed (the luff's soft-halyard wrinkles and the corners' fans are FSailWrinkles, on the render grid). The luff, and the boom foot of the
 * main, are held to the spars; the jib clew to its sheet. Low draws the target shape directly, as before.
 *
 * Marks. UV0 is metres (along the chord from the luff, up from the foot), UV1 the normalized planform (0..1 both
 * ways), UV2.x metres from the leech and UV2.y foot chord in metres: the cloth material (M_SailCloth) draws the seams, batten pockets, class insignia
 * and sail number from them.
 *
 * Telltales. Pure rules, shared by the ribbons and SailingSim.Visual.Telltales: a jib telltale lifts on the windward
 * side when you pinch (the luff angle), stalls on the leeward side when over-sheeted; a leech telltale streams while
 * the flow leaves the leech cleanly and curls behind it when the main stalls.
 */
enum class ETelltaleState : uint8 { Streaming, Lifting, Stalled, Fluttering };

SAILINGSIM_API ETelltaleState JibTelltaleState(const Sailing::FSailStripState& Strip, bool bWindwardFace);
SAILINGSIM_API ETelltaleState LeechTelltaleState(const Sailing::FSailStripState& Strip);

enum class ESailKind : uint8 { Main, Jib, Spinnaker };

struct FSailClothDrive
{
	float DeltaSeconds = 1.f / 60.f;
	float Time = 0.f;
	float ApparentWindKnots = 10.f;
	float Cunningham = 0.f;         // 0 = halyard soft (luff wrinkles in a breeze), 1 = tight
	bool bGaleFlog = false;         // docs/gale-spray/: flog by SailingGaleSpray::FlogFor past 24 kn (harder, faster); false as before
	FVector GravityBody = FVector(0.0, 0.0, -1.0); // gravity in the boat frame (she heels)
	bool bSimulate = true;          // false: draw the target shape (Low tier)
	/**
	 * Capsize water (docs/capsize-water/, Bean Dec 3: "the jib would float on the surface somewhat, not just pierce into
	 * the water like a fixed object"): set while she is far over, how far under the water's surface a point of the cloth is
	 * (cm along the world's vertical, negative above it; the cloth's frame), and the world's up in that frame. Then cloth
	 * that reaches the water stops on it and lies there: a vertex up to kFloatReachCm under is brought back up to just under
	 * the surface and loses its downward speed, cloth at the surface follows the strips' shape only loosely (the water holds
	 * it: it peels off as she comes up), slows as in water and doesn't flog. The luff (on its spar) and the main's foot (on
	 * the boom) and the sheeted corners stay where the rig puts them; cloth further under than kFloatReachCm (a turtled rig's)
	 * hangs with it. Unset, none of it runs.
	 */
	TFunction<float(const FVector&)> WaterDepthCm;
	FVector UpBody = FVector(0.0, 0.0, 1.0);
};

/** Rig clearance: a wire the sail can't pass through (boat frame, cm): a shroud, a spreader, a trapeze wire. */
struct FSailObstacle
{
	FVector A, B;
	float RadiusCm = 1.f;
	// How much of each end the sail leaves to the spars and the deck (a wire's tang at the mast, its chainplate); 0 where a
	// wire drawn in pieces carries on.
	float FreeA = 12.f, FreeB = 12.f;
};

/**
 * Ultra audit item 5: the fine wrinkles of a loaded sail, drawn on the render grid (the cloth's own grid is 20-33 cm a cell
 * and stays smooth). A wrinkle is the cloth buckling where it is squeezed across a tension (tension field theory):
 *   - fans from the clew and the head, where the sheet and halyard loads spread into the sail: radial tension
 *     T_r = F / (beta r) over the corner's angle beta, and the cloth across it squeezed by Poisson's ratio,
 *     e = nu T_r / (E_bias t);
 *   - along the luff when the halyard is soft in a breeze: the luff tape is shorter than the cloth behind it.
 * Wavelength from Cerda and Mahadevan (2003), lambda = 2 pi (B L^2 / T)^(1/4) for bending stiffness B, tension T and
 * length L across the tension; amplitude from the excess cloth a sine of that wavelength takes up, e = (pi A / lambda)^2,
 * so A = (lambda / pi) sqrt(e). Wrinkles shorter than about three render cells fade out rather than alias.
 */
struct FSailWrinkles
{
	bool bOn = false;
	FVector2D Tack = FVector2D::ZeroVector, Clew = FVector2D::ZeroVector, Head = FVector2D::ZeroVector; // UV0, metres
	double SheetN = 0.0;        // load at the clew (N)
	double HalyardN = 0.0;      // load at the head (N)
	double LuffStrain = 0.0;    // excess cloth behind a soft luff (fraction)
	double LuffTension = 0.0;   // N/m across the luff wrinkles
	/** Dacron sailcloth of about 7 oz: 0.3 mm, E 3 GPa along the threads and about a twentieth of that on the bias (woven
	 *  polyester's bias stretch: the corners' fans pull across the threads). */
	static constexpr double BendingStiffness = 6.75e-3;   // N m: E t^3 / 12
	static constexpr double BiasStiffness = 4.5e4;        // N/m: E_bias t
	static constexpr double Poisson = 0.3;
};

/** This frame's wrinkle loads for a sail (none for the spinnaker, whose look is the PC's). */
SAILINGSIM_API FSailWrinkles SailWrinklesFor(const class FSailCloth& Cloth, const Sailing::FSailStripState* Strips, const FSailClothDrive& Drive);
/** The wrinkles' offset along the sail's normal (cm) at a point (UV0, metres) on a render grid whose cells there are CellU
 *  along the chord and CellV up the sail (m): each wave fades by the spacing along its own direction. */
SAILINGSIM_API float SailWrinkleCm(const FSailWrinkles& W, const FVector2D& UVm, float CellU, float CellV);
/** The fan's wavelength (m) and amplitude (m) at r metres from a corner carrying F newtons over an angle Beta (radians). */
SAILINGSIM_API void SailCornerWrinkle(double F, double Beta, double R, double& OutLambda, double& OutAmp);

namespace Sailing { struct FBoatConfig; }
/**
 * Feedback #20: where a boat's spinnaker (or gennaker) head is drawn (boat frame, cm): on the front of the mast, a swivel's
 * length ahead of it (MastFrontCm: the model mast's Hounds socket, the forestay's tang on its front face, never aft of the
 * config's mast front; nullptr: the config's mast), at the sail's own head height, or over the jib's head when the jib's is higher (so the spinnaker's luff
 * comes over it), and under the masthead. A planform head behind the config's mast front is a raked mast's (Bluebonnet's
 * halyard block under her masthead crane, from her build): it is kept as it is.
 */
SAILINGSIM_API FVector SpinnakerHeadCm(const Sailing::FBoatConfig& C, const FVector* MastFrontCm, const class FSailCloth* Jib = nullptr);

/**
 * Feedback #25: a symmetric spinnaker's corners and its gear as the crew sets them (boat frame, cm). The physics flies the
 * sail from a luff on the centreline ahead of the mast, turned out by its chord angle; drawn that way its 6.9 m foot (the
 * J/22's planform) swung its clew 5 m and more out over the water, abeam or ahead of the bow, held by nothing. Here:
 *   - the pole from a ring on the mast's front, as long as the J (the forestay's tack to the mast's front, class rules),
 *     level at a pole's height over the deck, squared to the apparent wind (90 deg off it) between on the forestay
 *     (PoleMinDeg) and squared back on a run (PoleMaxDeg), always to windward; the tack at its end (the guy's);
 *   - the clew on the leeward side, the foot (at most FootPerJ x J, the class limit) laid from the tack across the bow on a
 *     run and back toward the leeward shrouds on a reach, a little forward when the sheet is eased, then held by the sheet:
 *     never further than ClewOutboardM outside the rail, ahead of the mainsail (ClewAheadOfMastM forward of the mast) and
 *     not past the bow (the cloth bellies out between corners closer than its foot);
 *   - the guy from the tack down to the twing block on the windward side deck by the shrouds, aft through the windward
 *     quarter block and forward to its cleat beside the cockpit, the sheet from the clew to the leeward quarter block and forward to its cleat (the hero J/22's spinnaker
 *     gear in build_j22_hero.py, placed by the hull's shape for any boat).
 * The physics is unchanged. Gennakers (bAsymmetricSpinnaker: tacked to the bow or a sprit, no pole) get no rig (bValid false).
 */
namespace SpinnakerRigLimits
{
	constexpr double PoleMinDeg = 5.0, PoleMaxDeg = 80.0;
	constexpr double FootPerJ = 1.8;
	constexpr double ClewOutboardM = 1.0;
	constexpr double ClewAheadOfMastM = 0.5;
	constexpr double PoleOverSheerM = 0.9;     // the pole's height over the sheer at the mast
	constexpr double ClewUnderTackM = 0.25;    // the clew flies a little under the tack
	constexpr double FootRunDeg = 92.0, FootReachDeg = 125.0, FootEaseDeg = 10.0;
}
struct FSpinnakerRig
{
	bool bValid = false;
	double PoleDeg = 0.0;   // the pole's angle from the bow toward windward
	FVector PoleHeel = FVector::ZeroVector, Tack = FVector::ZeroVector, Clew = FVector::ZeroVector;
	FVector GuyBlock = FVector::ZeroVector, GuyAft = FVector::ZeroVector, GuyCleat = FVector::ZeroVector, SheetBlock = FVector::ZeroVector, SheetCleat = FVector::ZeroVector;
};
/** Side: the side the sail flies on (+1 starboard, the physics' SpinSide); ApparentWindAngle in radians (either sign);
 *  SheetEase 0 (trimmed) to 1 (eased); FootChordM the drawn planform's foot (FSailCloth::FootChord, 0: FootPerJ x J);
 *  MastFrontCm the model mast's front (its Hounds socket; used when forward of the mast's centre), else the config's. */
SAILINGSIM_API FSpinnakerRig SpinnakerRigCm(const Sailing::FBoatConfig& C, int32 Side, double ApparentWindAngle, double SheetEase, double FootChordM,
	const FVector* MastFrontCm = nullptr);
/**
 * Feedback #20 follow-up: where the jib's head is drawn on a model with a forestay (boat frame, cm): at its top, the mast's
 * Hounds socket (the forestay's tang), a head shackle's length under it and on the mast's front. The physics jib's head
 * is set from the class numbers (the J/22's at 8.25 m) and the hero model's forestay ends at 7.83 m, so the drawn jib
 * reached 42 cm past the wire's top. Only lowers the head: false (keep the planform's) when the tang is at or over the
 * jib's head (the fleet models, masthead rigs) or more than 0.6 m under it (a socket that isn't the forestay's top).
 */
SAILINGSIM_API bool JibHeadCm(const Sailing::FBoatConfig& C, const FVector& HoundsCm, FVector& OutHeadCm);

/**
 * docs/sail-wrinkles-cost/: SailWrinkleCm worked out for a whole render grid, frame after frame, at a fraction of its cost.
 * Everything in it but the loads is fixed once the sail is made (the corners' angles, each vertex's distance and angle from
 * them, the fades, the cell across each crest), so Build keeps that per vertex, only for the vertices a wrinkle can reach;
 * a frame then costs two square roots and a sine per touched vertex. SailWrinkleCm's numbers to within a micron (the tests
 * hold them to it); the wavelength's (B r^2 / T)^(1/4) is split as (B r^2)^(1/4) kept times T^(-1/4) each frame.
 */
struct SAILINGSIM_API FSailWrinkleCache
{
	/** Bits for the three kinds: the clew's fan, the head's, the luff's. */
	static constexpr uint8 ClewBit = 1;
	static constexpr uint8 HeadBit = 2;
	static constexpr uint8 LuffBit = 4;
	struct FFan { int32 I; float Arc, Fade, Cell, InvBetaR, LambdaR; };
	struct FLuff { int32 I; float Y, Fade, Cell; };
	/** A vertex whose 3 x 3 neighbourhood a wrinkle kind can move (its normal is taken again), and which kinds. */
	struct FNear { int32 I; uint8 Bits; };

	/** Grid: the render grid's UV0 and cells (u, v, cell along u, cell along v; metres), Rows x Cols row-major. */
	void Build(const FSailWrinkles& W, const TArray<FVector4f>& Grid, int32 Rows, int32 Cols);
	bool IsBuilt() const { return NumVerts > 0; }
	void Reset() { *this = FSailWrinkleCache(); }
	/** This frame's offsets along the normal (metres) into Offset (zero where nothing moves); returns the kinds at work (0: none,
	 *  and Offset is left as it was). */
	uint8 Offsets(const FSailWrinkles& W);

	TArray<FFan> Fans[2];
	TArray<FLuff> Luff;
	TArray<FNear> Near;
	TArray<double> Offset;
	/** Scratch for the renderer: the unwrinkled surface's normal at each Near vertex. */
	TArray<FVector> SmoothNormal;
	int32 NumVerts = 0;
	/** Whether the renderer drew the wrinkles last frame (its on/off distance has a margin). */
	bool bShownLast = false;
};

class SAILINGSIM_API FSailCloth
{
public:
	static constexpr int32 Rows = 25;
	static constexpr int32 Cols = 16;
	/** A vertex further than this from its target means the cloth ran away; Step starts it again from the target. */
	static constexpr float kRunawayCm = 600.f;
	/** Capsize water (FSailClothDrive::WaterDepthCm): cloth floats this far under the surface (cm), and is brought back up
	 *  from at most FloatReachCm under it. */
	static constexpr float kFloatCm = 1.5f;
	static constexpr float kFloatReachCm = 200.f;
	/** Capsize water: cloth this far (cm, in the sail's shape) from the luff or a sheeted clew floats fully; nearer, less. */
	static constexpr float kFloatFreeCm = 40.f;

	/** Sets up the planform for a sail (rebuilt when the boat changes or the main is reefed). */
	void Init(const Sailing::FSailGeometry& Geo, ESailKind Kind);

	/** Forgets the cloth's motion: the next Step starts again from the target shape (the boat was reset or moved). */
	void Reset() { bStarted = false; Accumulator = 0.f; bClearCached = false; }

	/**
	 * Feedback #20: the spinnaker's head on its halyard (boat frame, cm; SpinnakerHeadCm). The physics strips put a
	 * spinnaker's luff out ahead of the mast (its centre of effort), which drew the head floating in the air, a metre or two
	 * forward of the mast and short of its halyard. Set, the luff runs from the tack up to this point and the head comes to
	 * a point there (the head corner is pinned to it); the physics is unchanged. KeepAheadOf (the jib, both on the
	 * centreline; as its cloth draws it) holds every row's luff below the jib's head at least kAheadOfJibM ahead of the jib's luff, and ends the
	 * rows under the head at the jib's head height, so the luff comes over the jib's head to the mast instead of through its
	 * cloth. Init clears it.
	 */
	void SetHeadPoint(const FVector& HeadCm, const FSailCloth* KeepAheadOf = nullptr);
	/** The drawn sail's foot and head heights (m): the planform's, or SetHeadPoint's head. */
	double FootZ() const { return ZFoot; }
	double TopZ() const { return bHeadPoint ? HeadZ : ZHead; }
	static constexpr double kAheadOfJibM = 0.15;
	/** The luff's x (m, boat frame) the cloth draws at height Z (m): the planform's, or SetHeadPoint's below the head. */
	double LuffXAt(double Z, int32 Row) const;
	bool HasHeadPoint() const { return bHeadPoint; }
	/** Back to the planform's head (and no jib to keep ahead of). */
	void ClearHeadPoint() { bHeadPoint = false; bAheadOf = false; }
	/**
	 * Feedback #25: a spinnaker drawn between its corners (boat frame, cm; SpinnakerRigCm): the luff from the tack (the
	 * pole's end) up to the head, the leech from the clew up to it, each row's cloth (the planform's girth at its height)
	 * bellying downwind between them. The flow, camber and collapse still come from the strips. The tack and clew are
	 * pinned. Init clears it; only a spinnaker takes it.
	 */
	void SetCorners(const FVector& TackCm, const FVector& ClewCm);
	void ClearCorners() { bCorners = false; }
	bool HasCorners() const { return bCorners; }
	/** The planform's foot (m): the drawn sail's width at its foot. */
	double FootChord() const { return RowChord.Num() > 0 ? RowChord[0] : 0.0; }
	/** Within this sideways distance of the centreline (m) a cornered luff is held ahead of the jib's (SetHeadPoint). */
	static constexpr double kJibNearM = 0.5;

	/**
	 * docs/main-foot/ (Bean Dec 10: "the foot of the sail should not billow out with wind"): a main whose foot is held in
	 * the boom's groove by a bolt rope (Sailing::MainFootOnBoom: the J/22, the Catalina 22, the Hobie 16, the Sunfish's
	 * laced lower spar, Bluebonnet) draws its foot row straight along the boom, at the boom's angle (the bottom strip's
	 * angle less its twist), and its draft and twist grow back over a shelf above it (FootShelfM); those rows hold their
	 * shape and don't flog. Off (a loose-footed main: the Laser's, the cats' and the maxi's), the foot bellies out between
	 * its tack and clew as before. Only the main takes it; it stays across Init (a reef rebuilds the cloth).
	 */
	void SetFootOnBoom(bool bOn) { bFootOnBoom = bOn && Kind == ESailKind::Main; }
	bool IsFootOnBoom() const { return bFootOnBoom; }
	/** How much of a row at height Z (m) the boom holds: 1 at the foot, easing to 0 at FootShelfM above it. */
	double FootHoldAt(double Z) const;
	/** The shelf over a boom-held foot (m): a third of the foot (0.35 of it), at least 0.4 m and at most 3 m. */
	double FootShelfM() const { return FMath::Clamp(0.35 * FootChord(), 0.4, 3.0); }

	/** The target shape (boat frame, cm) for the strips' current state; Side = +1 sail to starboard, -1 to port. */
	void ComputeTarget(const Sailing::FSailStripState* Strips, int32 Side, TArray<FVector>& Out) const;

	/** The wires this sail keeps clear of from the next Step (the pawn's shrouds and spreaders). */
	void SetObstacles(const TArray<FSailObstacle>& In);
	/** The boat's floor under a point (cm, boat frame: the deck, the cabin top; below -1e8 where there is none) and the
	 *  highest it reaches: a jib is kept above it, as a genoa's foot drags over the cabin top through a tack (its rows are
	 *  level at the tack's height, and the Catalina 30's crossed 35 cm through the trunk: SailingSim.Visual.SheetClearance).
	 *  Pure (it runs on the cloth's workers). Key: set again only when it changes (the boat, its model). */
	void SetFloor(TFunction<double(double XCm, double YCm)> InFloor, double InTopCm, uint64 InKey);
	uint64 GetFloorKey() const { return FloorKey; }
	/** Lifts the points of a jib that are under the floor onto it (FloorGapCm over it). */
	void KeepAboveFloor(TArray<FVector>& P) const;
	static constexpr double FloorGapCm = 3.0;
	/** How far the main's foot was turned to keep clear (radians about the boat's Z, + = from X toward Y): the boom is
	 *  drawn turned with it (stopped at the shroud). */
	float GetFootTurn() const { return FootTurn; }
	/** Advances the cloth toward the target shape (or snaps to it when not simulating). */
	void Step(const Sailing::FSailStripState* Strips, int32 Side, const FSailClothDrive& Drive);

	const TArray<FVector>& Positions() const { return Pos; }
	const TArray<FVector2D>& UV0() const { return UVMeters; }
	const TArray<FVector2D>& UV1() const { return UVNormal; }
	const TArray<FVector2D>& UV2() const { return UVLeech; }
	void ComputeNormals(TArray<FVector>& Out) const { NormalsOf(Pos, Out); }
	/** The grid normals of any positions laid out as the cloth's (the target's, for the luff wrinkles). */
	static void NormalsOf(const TArray<FVector>& P, TArray<FVector>& Out);
	/** Graphics G6: tangents along the chord (UV0.x), for M_SailCloth's creases (a tangent-space normal). */
	void ComputeTangents(TArray<struct FProcMeshTangent>& Out) const;
	void Triangles(TArray<int32>& Out) const;

	/** A point on the sail at normalized chord u and height v (bilinear on the current cloth), and the sail's normal
	 *  there (toward the leeward side for Side = +1 ... the side the sail bellies to). */
	FVector PointAt(float U, float V) const;
	FVector NormalAt(float U, float V) const;
	FVector ChordTangentAt(float U, float V) const;

	/** The wrinkles' fixed part on the render grid (FSailWrinkleCache): it never changes after Init, so SailVisuals builds it
	 *  once and only the sail's own task touches it. */
	mutable FSailWrinkleCache Wrinkles;
	/** docs/sail-wrinkles-cost/: the renderer's per-frame arrays for this sail (cloth normals and tangents, the render grid's
	 *  positions, normals and tangents, and its scratch), kept between frames: made fresh each frame they were a dozen
	 *  allocations of 50-110 KB per sail, past the small-block allocator. Only this sail's task touches them. */
	struct FRenderScratch
	{
		TArray<FVector> Normals, RPos, RNormals, RowCurve, TanX;
		TArray<FProcMeshTangent> Tangents, RTangents;
	};
	mutable FRenderScratch Render;
	ESailKind GetKind() const { return Kind; }
	const Sailing::FSailGeometry& Geometry() const { return Geo; }
	int32 GetNumStrips() const { return NumStrips; }
	bool IsValid() const { return NumStrips > 0; }
	/** Mean tension (0 = slack, 1 = drawing) of the rows, for the sheets' sag. */
	float Load() const { return MeanLoad; }

private:
	struct FRowShape { double Z, LuffX, Chord, Angle, Camber, Load; };
	void RowAt(const Sailing::FSailStripState* Strips, int32 Side, int32 R, FRowShape& Out) const;
	static int32 Index(int32 R, int32 C) { return R * Cols + C; }
	/** Rig clearance: puts the cloth back on the clew's side of every obstacle it passed through (the main eased onto the
	 *  shrouds and spreaders, a genoa sheeted onto them), as the cloth presses on a wire instead of passing it. */
	void KeepClear(TArray<FVector>& P, bool bTarget = false);
	TArray<FSailObstacle> Obstacles;
	float FootTurn = 0.f;
	float MainTurn = 0.f;  // the main's turn off the wires, eased (KeepClear)
	float TurnDt = 0.f;
	/**
	 * docs/sail-clear-cache/: the target's clearance, kept. KeepClear on the target is the same work frame after frame while
	 * the sail holds its shape (0.26 ms of game thread on the PC's Ultra), so its result is kept: each vertex's offset and
	 * the foot's turn, from the target it was worked out on (ClearFrom). A frame whose target is within 1 cm of it everywhere takes the kept offset; the clearance is worked out again when it isn't, kClearMaxAge after the last, while
	 * the main's turn is still easing, and when the wires change (SetObstacles) or the cloth resets.
	 */
	void KeepClearTarget(float Dt);
	TArray<FVector> ClearFrom, ClearOffset;
	float ClearFootTurn = 0.f, ClearAge = 0.f;
	bool bClearCached = false, bClearEasing = false;
	int32 ClearComputes = 0, ClearReuses = 0;
public:
	/** How often the target's clearance was worked out and how often it was reused (for the tests). */
	int32 GetClearComputes() const { return ClearComputes; }
	int32 GetClearReuses() const { return ClearReuses; }
private:

	Sailing::FSailGeometry Geo;
	TFunction<double(double, double)> Floor;
	double FloorTopCm = -1e9;
	uint64 FloorKey = 0;
	ESailKind Kind = ESailKind::Main;
	int32 NumStrips = 0;
	double ZFoot = 0.0, ZHead = 1.0, LuffSlope = 0.0, LuffZ0 = 0.0;
	/** SetHeadPoint's head (m, boat frame) and the luff at the foot it is drawn up from; the jib's luff line it keeps ahead of. */
	bool bHeadPoint = false;
	double HeadX = 0.0, HeadZ = 0.0, FootLuffX = 0.0;
	bool bAheadOf = false;
	double AheadX0 = 0.0, AheadZ0 = 0.0, AheadSlope = 0.0, AheadZTop = 0.0;
	/** SetCorners' tack and clew (m, boat frame). */
	bool bCorners = false;
	FVector CornerTack = FVector::ZeroVector, CornerClew = FVector::ZeroVector;
	void ComputeCorneredTarget(const Sailing::FSailStripState* Strips, int32 Side, TArray<FVector>& Out) const;
	/** The cloth's height, foot to head (m). */
	double Span() const { return (bHeadPoint ? HeadZ : ZHead) - ZFoot; }
	TArray<double> RowChord;   // planform chord per row (m)
	TArray<FVector> Pos, Prev, Target;
	TArray<float> Surface;     // capsize water: the water's surface over each vertex this frame (cm along UpBody)
	TArray<FVector2D> UVMeters, UVNormal, UVLeech;
	TArray<float> RowLoad;     // each row's tension as the cloth feels it (eased toward its strip's: RowAt)
	TArray<float> RowFootHold; // each row's FootHoldAt (0 unless the main's foot is on the boom)
	bool bFootOnBoom = false;
	float MeanLoad = 1.f;
	bool bStarted = false;
	// docs/gale-spray/: the flog's phase (radians), carried from substep to substep so its beat can change with the wind.
	float FlogPhase = 0.f;
	float Accumulator = 0.f;
};
