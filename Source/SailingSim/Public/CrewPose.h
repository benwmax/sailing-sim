#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

namespace Sailing { struct FBoatConfig; }

/**
 * Visual V3: the crew's poses (SK_Sailor, Tools/blender/build_crew.py), from the physics crew model.
 *
 * A stance is picked from the boat and the crew state (BoatModelVisuals: where the crew sits, how hard they hike,
 * whether they are crossing on a tack, on the wire, or righting a capsize), and each stance is a set of joint rotations
 * in the character's own frame (X the way the sailor faces, Y to their right, Z up), applied to the skeleton by forward
 * kinematics from its reference pose. Keelboat crews sit on the windward rail facing outboard with their legs over the
 * side and lean out over the lifeline; the helmsman sits aft on the windward deck facing forward on the tiller
 * extension; in light air or downwind they sit in the cockpit; on a tack they cross crouched; dinghy sailors hike from
 * the straps facing inboard, leaning back; the Hobie crew stands on the rail on the trapeze; to right a capsized dinghy
 * the sailor stands on the board leaning back.
 */
/** Stand (docs/ship-rig/): a ship's deck watch on their feet at a station, facing FCrewPoseParams::StandYaw. */
enum class ECrewStance : uint8 { RailHike, Helm, Cockpit, Crossing, DinghyHike, Trapeze, Righting, Stand };

struct SAILINGSIM_API FCrewPoseParams
{
	ECrewStance Stance = ECrewStance::Cockpit;
	float Hike = 0.f;       // 0 sitting up .. 1 hiked hard (or flat out on the wire)
	float Side = 1.f;       // +1 the sailor is on the starboard side, -1 port
	float Inboard = 0.f;    // a dinghy sailor sitting in from the deck edge (light air, a run): 0 at the edge .. 1 well in
	float Stoop = 0.f;      // crossing under a boom less than a metre over the floor: 0 crouched .. 1 folded flat under it
	// docs/crew-hull-clip/: sitting on a deck whose floor ahead of the sailor is as high as the seat (the maxi's deck
	// beside her cockpit, a multihull's nets or bridgedeck): knees up and the feet on the deck, not down into a well.
	bool bFlatDeck = false;
	float StandYaw = 0.f;   // Stand: the yaw faced (deg, boat frame; 0 forward, + toward starboard). Hike 1 clasps the hands behind the back.
};

/** Joint rotations for a stance (character frame, applied about each joint, parent first). */
SAILINGSIM_API void CrewJointRotations(const FCrewPoseParams& Params, TMap<FName, FQuat>& Out);

/** The yaw (deg, boat frame) the sailor faces for a stance: outboard, forward, inboard. */
SAILINGSIM_API float CrewFacingYaw(const FCrewPoseParams& Params);

/**
 * Visual V7: how a skeleton other than SK_Sailor's takes the same poses (the MetaHuman crew). Its frame (a MetaHuman faces
 * +Y), the bones each sailor joint spreads over (spine over spine_01..02, chest over spine_03..05, neck over
 * neck_01..02, forearm to lowerarm) and its reference pose turned into SK_Sailor's T-pose (a MetaHuman stands in an
 * A-pose), so every stance's rotations mean the same on both.
 */
struct SAILINGSIM_API FCrewRig
{
	bool bValid = false;
	FQuat Frame = FQuat::Identity;              // character frame (X facing, Y right, Z up) to the mesh's component frame
	TArray<FTransform> RestCS;                  // the T-posed reference, component space
	TMap<FName, TArray<TPair<FName, float>>> Map;
	FVector Pelvis = FVector::ZeroVector;       // T-posed rest pelvis (cm, component space)
	// Graphics G8: per finger bone, the component-space axis (rest pose) a positive turn about which curls it toward the palm.
	TMap<FName, FVector> CurlAxis;
	// Round 12: per hand ([0] left) and thumb joint (01..03), the turn a closed hand adds before the joint's curl, so the
	// thumb comes down round a held line instead of standing straight up off it.
	FQuat ThumbTurn[2][3] = { { FQuat::Identity, FQuat::Identity, FQuat::Identity }, { FQuat::Identity, FQuat::Identity, FQuat::Identity } };

	/** The rest transform of a bone (component space, T-posed); identity if it has none. */
	FTransform Rest(const class USkeletalMesh* Mesh, FName Bone) const;
};

/** The MetaHuman crew's roles (scripts/make_metahumans.py): 0 the helm, 1 the trimmer, 2 the bow. */
constexpr int32 NumMetaHumanRoles = 3;
SAILINGSIM_API const TCHAR* MetaHumanRoleName(int32 Role);
/** Which built MetaHuman crews figure I of N: the helm (the last) role 0, the trimmer (the one before) 1, the rest the bow,
 *  2. docs/crew-followups/: a big crew (more than four: the maxi's twelve) cycles the other hands through all three, so
 *  her rail is not one face repeated. */
inline int32 CrewMetaHumanRole(int32 N, int32 I)
{
	if (I == N - 1) return 0;
	if (I == N - 2) return 1;
	return N > 4 ? I % NumMetaHumanRoles : 2;
}

/** docs/crew-cost/: at most this many of a crew are MetaHumans. Each one is a body, face, outfit, polo, shoes, vest, cap and
 *  grooms, ticked, moved with the boat and sent to the renderer every frame: about 0.7 ms of frame on the CPU (game, render
 *  and RHI threads; the GPU hardly notices). The maxi's and Bluebonnet's twelve took her helm-eye view from 60 to 41 fps
 *  (PC Ultra, Nov 17) and 43 on the Mac's High, under its 45. Five keeps every smaller crew whole (the J/22's three, the
 *  Lagoon's four, the Catalina 30's five). -SailingMetaCrew=<n> sets it for measuring. */
constexpr int32 kMaxMetaHumanCrew = 5;
/** Whether figure I of a crew of N is one of its Meta MetaHumans: the aftmost (CrewPlacement puts each figure aft of the one
 *  before, the helm last), so the helm, the trimmer and the hands nearest them, the ones the helm's eye and the chase camera
 *  see closest. The others are SK_Sailor in the same colours (CrewOutfit.h). */
inline bool CrewFigureIsMetaHuman(int32 N, int32 I, int32 Meta = kMaxMetaHumanCrew)
{
	return I >= 0 && I < N && I >= N - Meta;
}

/** Loads a role's built MetaHuman (body, face, outfit under /Game/Crew/MetaHumans, git-ignored); false if not built. */
SAILINGSIM_API bool LoadMetaHumanCrew(int32 Role, class USkeletalMesh*& Body, class USkeletalMesh*& Face, class USkeletalMesh*& Outfit);
/** Graphics G3: a MetaHuman's grooms (hair, brows, beard) with their face bindings, from its Grooms folder. */
SAILINGSIM_API void LoadMetaHumanGrooms(int32 Role, TArray<TPair<class UGroomAsset*, class UGroomBindingAsset*>>& Grooms);

/** Builds the rig for a skeleton (identity for SK_Sailor's own). */
SAILINGSIM_API void BuildCrewRig(const class USkeletalMesh* Mesh, FCrewRig& Out);

/**
 * Graphics G8: where the hands go once the stance is posed (round 8: open hands held in the air read as a mannequin).
 * Reach puts the palm on a point (component space of the posed mesh, cm: the tiller extension, a sheet) by two-bone IK
 * from the shoulder, keeping the stance's elbow plane; Knee rests it on that side's knee. Grip curls the fingers (rigs
 * with finger bones): 0 open, about 0.3 relaxed, 1 closed round a line.
 */
/**
 * Crew pose fix (round 8/9: the helm's foot came out through the J/22's topsides): what the crew stand on. The boat's
 * deck in its own frame (m): the side decks at the sheer, the cockpit well's seats and sole (from the Blender builds:
 * Tools/blender/build_j22.py, build_fleet.py SPECS), and the solid boat under them. With a ground, a foot the stance
 * would put inside the boat is planted on the floor above it (or brought inboard into the well) by two-bone IK on the
 * leg, keeping the stance's knee plane.
 */
struct SAILINGSIM_API FCrewGround
{
	const Sailing::FBoatConfig* Config = nullptr;
	double HullDepth = 0.25;    // m, FBoatModel::HullDepth
	FTransform ToBoat;          // the figure's component frame to the boat frame (cm)
	bool bSeated = false;       // round 12: sitting (not hiking under a dinghy's straps): a foot on the floor lies flat
	bool bTravelerBridge = true; // the drawn model has the cockpit's traveler bridge (the light J/22); false: the hero J/22's own cockpit
	bool bFeetDown = false;     // sitting in a cockpit (Helm, Cockpit): a foot hanging over the well's sole or a seat goes down onto it
	bool bStanding = false;     // docs/ship-rig/: on the feet at a station (Stand): the soles level on the deck as a seated foot's do
	bool bFlatDeck = false;     // docs/crew-followups/: sitting with the feet on the deck (FCrewPoseParams::bFlatDeck): never sent into a well
};

/** The cockpit well of a class (m, boat frame): open above the seats and the sole. False for the cats (nets). */
struct SAILINGSIM_API FCrewCockpitWell
{
	double X0 = 0.0, X1 = 0.0;   // aft and forward ends
	double SideDeck = -1.0;      // the J/22: the well runs to the deck edge less this; else HalfWidth
	double HalfWidth = 0.0;
	// the hero J/22: its walls no further out than MaxHalfAft at X0 to MaxHalf at X1, straight between (shape wave 2);
	// MaxHalf 0 for none
	double MaxHalfAft = 0.0, MaxHalf = 0.0;
	double SeatZ = -1.0, SeatW = 0.0, SoleZ = 0.0;
	/** The well's half-width at X, where the deck's half-beam is DeckHalfBeam. */
	double WallHalf(double X, double DeckHalfBeam) const
	{
		if (SideDeck <= 0.0) return HalfWidth;
		const double Half = DeckHalfBeam - SideDeck;
		if (MaxHalf <= 0.0) return Half;
		const double T = X1 > X0 ? (X < X0 ? 0.0 : X > X1 ? 1.0 : (X - X0) / (X1 - X0)) : 1.0;
		const double Max = MaxHalfAft + (MaxHalf - MaxHalfAft) * T;
		return Max < Half ? Max : Half;
	}
	double SeatIn = 0.0;         // the hero J/22: the seats' inboard edge at this half-width (else the well's edge less SeatW)
	// pc/j22-feedback: the J/22's traveler, a track across the well from seat to seat (both models; round 12's bridge under
	// it is gone): solid between TrackZ0 and TrackZ1 within TrackHalfX of TrackX and TrackHalfY of the centreline, never a
	// floor (a foot stands on the sole beside it, a shin clears it). TrackHalfX 0 for none.
	double TrackX = 0.0, TrackHalfX = 0.0, TrackZ0 = 0.0, TrackZ1 = 0.0, TrackHalfY = 0.0;
	// pc/sunfish-strap: the Sunfish's hiking strap, flat webbing along the well's centreline from StrapX0 to StrapX1, its
	// underside StrapEndZ over the sole at the ends and StrapMidZ midway (it sags), StrapThick thick, StrapHalfY either
	// side. Solid like the track, never a floor; the hiking sailor's feet go under it. StrapHalfY 0 for none.
	double StrapX0 = 0.0, StrapX1 = 0.0, StrapEndZ = 0.0, StrapMidZ = 0.0, StrapThick = 0.0, StrapHalfY = 0.0;
	/** The strap's underside (m, boat frame) at X: the sole plus its sag curve (a parabola through the ends and middle). */
	double StrapUnderZ(double X) const
	{
		const double U = (StrapX1 > StrapX0) ? (2.0 * (X - StrapX0) / (StrapX1 - StrapX0) - 1.0) : 0.0;
		return SoleZ + StrapMidZ + (StrapEndZ - StrapMidZ) * U * U;
	}
};
/** bTravelerBridge false is the hero J/22 (the player's boat): its own cockpit (build_j22_hero.py, J22H_sockets.json), no bridge. */
SAILINGSIM_API bool CrewCockpitWell(const Sailing::FBoatConfig& Config, FCrewCockpitWell& Out, bool bTravelerBridge = true);
/** The surface a foot stands on at (X, Y) (m, boat frame): seat or sole in the well, the deck elsewhere; -1e9 off the boat. */
SAILINGSIM_API double CrewFloorZ(const Sailing::FBoatConfig& Config, double X, double Y, bool bTravelerBridge = true);
/** A multihull's surface between the hulls at (X, Y) (m, boat frame): the Hobie's trampoline, the Corsair's nets, the
 *  Lagoon's bridgedeck (Tools/blender/build_fleet.py); -1e9 where there is none (or on a monohull). */
SAILINGSIM_API double CrewBetweenHullsZ(const Sailing::FBoatConfig& Config, double X, double Y);
/** docs/moth-physics/: the moth's hiking wings (Tools/shipkit/moth/wings_moth.json): the mesh deck between the front and
 *  rear bars, from the hull's deck edge out to the 2.25 m beam, rising 14 deg outboard. Its height at (X, Y) (m, boat
 *  frame), or -1e9 off the wings (and on every other boat). */
SAILINGSIM_API double CrewWingZ(const Sailing::FBoatConfig& Config, double X, double Y);
/** The nets' or trampoline's fore-and-aft extent on a multihull (build_fleet.py beams, akas, bridgedeck); false otherwise. */
SAILINGSIM_API bool CrewNetSpan(const Sailing::FBoatConfig& Config, double& AftX, double& ForwardX);
/** What a multihull sailor sits on at (X, Y): a hull's crowned deck (its sheer in the cockpit well, where the keelboat
 *  stances' offsets apply), else the surface between the hulls, else the nearest hull's deck at its centreline. */
SAILINGSIM_API double CrewSeatSurfaceZ(const Sailing::FBoatConfig& Config, double X, double Y);
/** The Lagoon 42's helm, seated at her port helm station (the rebuild's, docs/lagoon42-14): the pelvis's x and y on the
 *  seat, 0.37 m behind the wheel's hub (the height is CrewSeatSurfaceZ's there). */
SAILINGSIM_API FVector2D CrewLagoonHelmSeat();
/** A square-rigged ship's spar deck (m): her sheer is the bulwark's rail, the planks CrewShipBulwarkM below it (the frigate's
 *  walk map has the quarterdeck 4.0 m up and the forecastle 4.1 under a sheer of 5.5: Tools/shipkit/frigate). */
constexpr double CrewShipBulwarkM = 1.4;
SAILINGSIM_API double CrewShipDeckZ(const Sailing::FBoatConfig& Config, double X);
/** A keelboat's cabin trunk (m, boat frame): from X0 to X1, Height over the sheer, its sides HalfWidth out (or the deck
 *  edge less SideDeck, or the plan table PlanX/PlanHalf when PlanN > 0). False where the drawn model has none. */
struct SAILINGSIM_API FCrewCabinTrunk
{
	double X0 = 0.0, X1 = 0.0;
	double HalfWidth = 0.0;
	double SideDeck = -1.0;
	double Height = 0.0;
	static constexpr int32 MaxPlan = 12;
	double PlanX[MaxPlan] = {};
	double PlanHalf[MaxPlan] = {};
	double PlanTop[MaxPlan] = {};     // the top's crown over the sheer at PlanX (0 = Height throughout)
	int32 PlanN = 0;
	/** The sides' half width at X, given the deck's half beam there. */
	double HalfAt(double X, double DeckHalfBeam) const
	{
		if (SideDeck > 0.0) return DeckHalfBeam - SideDeck;
		if (PlanN <= 0) return HalfWidth;
		if (X <= PlanX[0]) return PlanHalf[0];
		for (int32 I = 1; I < PlanN; ++I)
		{
			if (X <= PlanX[I]) return PlanHalf[I - 1] + (PlanHalf[I] - PlanHalf[I - 1]) * (X - PlanX[I - 1]) / (PlanX[I] - PlanX[I - 1]);
		}
		return PlanHalf[PlanN - 1];
	}
	/** The top's height over the sheer at X. */
	double HeightAt(double X) const
	{
		if (PlanN <= 0 || PlanTop[0] <= 0.0) return Height;
		if (X <= PlanX[0]) return PlanTop[0];
		for (int32 I = 1; I < PlanN; ++I)
		{
			if (X <= PlanX[I]) return PlanTop[I - 1] + (PlanTop[I] - PlanTop[I - 1]) * (X - PlanX[I - 1]) / (PlanX[I] - PlanX[I - 1]);
		}
		return PlanTop[PlanN - 1];
	}
};
/** The boats whose drawn models carry lifelines (build_fleet.py lifelines(): the Catalinas, the Corsair's main hull). */
SAILINGSIM_API bool CrewHasLifelines(const Sailing::FBoatConfig& Config);
SAILINGSIM_API bool CrewCabinTrunk(const Sailing::FBoatConfig& Config, FCrewCabinTrunk& Out, bool bTravelerBridge = true);
/** Is a point (m, boat frame) inside the solid boat: under the deck (its crown too), inside the topsides, not in the
 *  cockpit well, in a cabin trunk; between a multihull's hulls, through the nets, the bridgedeck, saloon or table? */
SAILINGSIM_API bool CrewInsideBoat(const Sailing::FBoatConfig& Config, double HullDepth, const FVector& P, bool bTravelerBridge = true);
/** docs/crew-elbow/ (tests): poses Joints on a skeleton (component space, from its T-posed RestCS), reaches the chain
 *  ending at End (a hand or a foot) toward Target with the crew's two-bone solve, and reports the middle joint's flexion
 *  (deg, signed about its own hinge: negative is bent backwards), how far the forearm (shin) leaves the hinge's plane
 *  (deg) and how far the end misses the target (cm). False for a bone that is not the end of an arm or a leg. */
SAILINGSIM_API bool CrewReachCheck(const FReferenceSkeleton& Ref, const TArray<FTransform>& RestCS, TMap<FName, FQuat>& Joints, int32 End,
	const FVector& Target, double& OutFlexDeg, double& OutOffHingeDeg, double& OutMissCm);

struct SAILINGSIM_API FCrewHands
{
	enum class EMode : uint8 { Free, Reach, Knee };
	EMode Mode[2] = { EMode::Free, EMode::Free };          // [0] left, [1] right
	FVector Target[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float Grip[2] = { 0.3f, 0.3f };
	// Round 12: for Reach, the line or bar through the palm (component space; the tiller extension, a sheet's tail, a
	// handrail): the wrist turns so it runs across the palm, knuckle to knuckle. Zero leaves the wrist as the stance has it.
	FVector Along[2] = { FVector::ZeroVector, FVector::ZeroVector };
	const FCrewGround* Ground = nullptr;                    // plant the feet on the boat (FCrewGround)
};

/** Component-space joint positions of the reference skeleton posed with the rotations (cm): for the tests. */
SAILINGSIM_API void CrewPosedJoints(const class USkeletalMesh* Mesh, const TMap<FName, FQuat>& Joints, TMap<FName, FVector>& OutPositions,
	const FCrewRig* Rig = nullptr, const FCrewHands* Hands = nullptr);

/** Where each shoe's sole meets the ground, posed (component space, cm): [side 0 left, 1 right][0 heel, 1 toe]. From
 *  the rest pose (the sole a centimetre above the ground under the ankle, the toe past the ball) carried by the foot. */
SAILINGSIM_API void CrewFootPoints(const class USkeletalMesh* Mesh, const TMap<FName, FQuat>& Joints, FVector Out[2][2], const FCrewRig* Rig = nullptr,
	const FCrewHands* Hands = nullptr);
