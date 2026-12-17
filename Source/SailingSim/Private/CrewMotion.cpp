#include "CrewMotion.h"
#include "CrewSolver.h"
#include "BoatModel.h"
#include "ReferenceSkeleton.h"

namespace CrewMotionDetail
{
	constexpr double ToCm = 100.0;

	/** A small turn about an axis of the sailor's frame, degrees (CrewPose's conventions: Right leans forward, Forward sideways). */
	FQuat Turn(const FVector& Axis, float Deg) { return FQuat(Axis, FMath::DegreesToRadians(Deg)); }

	/** Turns the sailor's "up" (Z) toward Up, a fraction of the way. */
	FQuat TiltToward(const FVector& Up, float Fraction)
	{
		return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(FVector::UpVector, Up.GetSafeNormal()), Fraction);
	}

	void PreMultiply(TMap<FName, FQuat>& Joints, FName Joint, const FQuat& R)
	{
		FQuat& J = Joints.FindOrAdd(Joint, FQuat::Identity);
		J = R * J;
	}

	/** Small hash to [0, 1). */
	float Hash01(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return float(X & 0xffffff) / float(0x1000000);
	}

	/** The base of support for a stance (m): half its width across the sailor and fore and aft, and the centre of mass
	 *  over it. Seated: buttocks and feet; crouched crossing: the feet alone. Zero: no bracing (the wire, righting). */
	void Support(ECrewStance S, double& HalfAcross, double& HalfFore, double& Height)
	{
		switch (S)
		{
		case ECrewStance::Crossing: HalfAcross = 0.16; HalfFore = 0.14; Height = 0.55; break;
		case ECrewStance::Trapeze: case ECrewStance::Righting: HalfAcross = HalfFore = 0.0; Height = 1.0; break;
		case ECrewStance::Stand: HalfAcross = 0.18; HalfFore = 0.12; Height = 1.0; break;   // on the feet, a little apart
		default: HalfAcross = 0.20; HalfFore = 0.30; Height = 0.35; break;
		}
	}

	/** The component-space turn that brings a bone's facing and up (rest facing and up carried by D) to the wanted ones. */
	FQuat Aim(const FQuat& D, const FQuat& Frame, const FVector& WantFwd, const FVector& WantUp)
	{
		const FVector F = D.RotateVector(Frame.RotateVector(FVector::ForwardVector));
		const FVector U = D.RotateVector(Frame.RotateVector(FVector::UpVector));
		const FQuat Now = FRotationMatrix::MakeFromXZ(F, U).ToQuat();
		const FQuat Want = FRotationMatrix::MakeFromXZ(WantFwd, WantUp).ToQuat();
		return Want * Now.Inverse();
	}

	/** Limits a rotation's angle (rad). */
	FQuat Limit(const FQuat& Q, double MaxAngle)
	{
		FVector Axis;
		double Angle;
		Q.ToAxisAndAngle(Axis, Angle);
		if (Angle > PI) Angle -= 2.0 * PI;
		if (FMath::Abs(Angle) <= MaxAngle) return Q;
		return FQuat(Axis, FMath::Sign(Angle) * MaxAngle);
	}

	/** Rotates a bone (and so everything below it) by C in component space, given the solved turns D. */
	void RotateBone(const FReferenceSkeleton& Ref, const TArray<FQuat>& D, int32 Bone, const FQuat& C, TMap<FName, FQuat>& Joints)
	{
		const int32 Parent = Ref.GetParentIndex(Bone);
		const FQuat DP = Parent == INDEX_NONE ? FQuat::Identity : D[Parent];
		Joints.Add(Ref.GetBoneName(Bone), DP.Inverse() * C * D[Bone]);
	}
}

void CrewSpring(float& X, float& V, float Target, float Omega, float Dt)
{
	// x'' = -w^2 (x - target) - 2 w x', solved exactly over the step: e(t) = (e0 + (v0 + w e0) t) exp(-w t).
	const float E = X - Target;
	const float K = V + Omega * E;
	const float Ex = FMath::Exp(-Omega * Dt);
	X = Target + (E + K * Dt) * Ex;
	V = (V - Omega * K * Dt) * Ex;
}

FVector CrewFeltGravity(const FCrewBoatMotion& M, const FVector& R)
{
	const FVector A = M.Accel + FVector::CrossProduct(M.Alpha, R) + FVector::CrossProduct(M.Omega, FVector::CrossProduct(M.Omega, R));
	return M.Gravity - A;
}

void FCrewBalance::Decompose(const FVector& G, float& OutRoll, float& OutPitch, float& OutLoad)
{
	// The way they would fall: felt gravity with a component to their right rolls them right, forward pitches them forward.
	const double Down = FMath::Max(-G.Z, 0.5);
	OutRoll = float(FMath::Atan2(G.Y, Down));
	OutPitch = float(FMath::Atan2(G.X, Down));
	OutLoad = float(G.Size() / 9.81 - 1.0);
}

void FCrewBalance::Reset(const FVector& FeltLocal)
{
	History.Reset();
	Clock = 0.0;
	History.Add({ 0.0, FeltLocal });
	float L;
	Decompose(FeltLocal, Roll, Pitch, L);
	Squat = 0.f;
	RollV = PitchV = SquatV = 0.f;
	bStarted = true;
}

FVector FCrewBalance::Delayed() const
{
	if (History.IsEmpty()) return FVector(0.0, 0.0, -9.81);
	const double T = Clock - Lag;
	if (T <= History[0].T) return History[0].V;
	for (int32 K = History.Num() - 1; K > 0; --K)
	{
		if (History[K - 1].T <= T)
		{
			const double Span = History[K].T - History[K - 1].T;
			const double A = Span > 1e-6 ? (T - History[K - 1].T) / Span : 1.0;
			return FMath::Lerp(History[K - 1].V, History[K].V, FMath::Clamp(A, 0.0, 1.0));
		}
	}
	return History[0].V;
}

void FCrewBalance::Step(float Dt, const FVector& FeltLocal)
{
	if (!bStarted) Reset(FeltLocal);
	if (Dt <= 0.f) return;
	Clock += Dt;
	History.Add({ Clock, FeltLocal });
	// Keep a sample older than the lag to interpolate from.
	int32 Drop = 0;
	while (Drop + 1 < History.Num() && History[Drop + 1].T < Clock - Lag - 0.05) ++Drop;
	if (Drop > 0) History.RemoveAt(0, Drop, EAllowShrinking::No);
	float R, P, Load;
	Decompose(Delayed(), R, P, Load);
	// Sub-step long frames (an AI boat's crew update at 15 Hz) so the target's slope is followed.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.02f), 1, 8);
	const float H = Dt / Steps;
	for (int32 K = 0; K < Steps; ++K)
	{
		CrewSpring(Roll, RollV, R, Omega, H);
		CrewSpring(Pitch, PitchV, P, Omega, H);
		CrewSpring(Squat, SquatV, FMath::Clamp(Load, -0.6f, 1.5f), SquatOmega, H);
	}
}

float CrewTransitionSeconds(ECrewStance From, ECrewStance To)
{
	if (From == To) return 0.f;
	// Crossing a tack: up and moving in about half a second; settling onto the new rail a little slower.
	if (To == ECrewStance::Crossing) return 0.45f;
	if (From == ECrewStance::Crossing) return 0.6f;
	return 0.8f;
}

namespace
{
	/** Minimum jerk from 0 at A to 1 at B (tau). */
	float Ease(float Tau, float A, float B) { return CrewMinJerk((Tau - A) / FMath::Max(B - A, 1e-3f)); }
}

static void CrewScriptCrossing(const Sailing::FBoatConfig& Cfg, FCrewCrossing& C, bool bDinghy, bool bUnderBoom, FCrewPlacement& Out)
{
	// docs/crew-tack/: the phases' times (tau, s from the boom at the centreline): A set on the old side, B up and turned to
	// face forward, C across in two steps (deepest as the boom passes), D turned and down onto the new side. A gybe sets and
	// crouches early, low, and holds still while the boom goes over before crossing.
	const float T = C.Tau();
	const bool bG = C.bGybe;
	const float A0 = bG ? -2.0f : -1.2f, A1 = bG ? -1.6f : -0.8f, B1 = bG ? -1.0f : -0.3f;
	const float C0 = bG ? 0.3f : -0.3f, C1 = bG ? 1.3f : 0.7f, D1 = C.EndTau();
	const float Deep1Gybe = 0.3f;
	const FVector From = C.From;
	const double S = From.Y != 0.0 ? FMath::Sign(From.Y) : -double(Out.Params.Side);
	const double ToY = -From.Y;
	constexpr double In = 0.10;   // m inboard of the seat at the set and before sitting
	// Across: set inboard, across, and out to the seat. Before a gybe, down off the rail into the well, at its edge: the
	// boom sweeps the side deck at head height.
	double SetY = From.Y - S * In;
	FCrewCockpitWell SetWell;
	if (bG && !bDinghy && !Cfg.bMultihull && CrewCockpitWell(Cfg, SetWell)) SetY = S * FMath::Min(FMath::Abs(From.Y) - In, FMath::Max(SetWell.HalfWidth - 0.05, 0.1));
	double Y = From.Y;
	Y = FMath::Lerp(Y, SetY, double(Ease(T, A0, A1)));
	Y = FMath::Lerp(Y, ToY + S * In, double(Ease(T, C0, C1)));
	Y = FMath::Lerp(Y, ToY, double(Ease(T, C1, D1)));
	// Fore and aft they come down where they rose, the new side's seat mirroring the old: the crossing stance's own place
	// (the well's forward end) put the J/22's bow 0.25 m forward of their rail seat, into the jib sheet's tail by its winch
	// (SailingSim.Visual.SheetClearance), and moved with the crew model under the planted foot.
	const double ToX = From.X;
	const double X = FMath::Lerp(From.X, ToX, double(Ease(T, C0, C1)));
	// Up and down: a half-crouch 0.55 m over the floor (the helm's no higher), lowest (0.5, a gybe's 0.45, under the boom
	// lower still) as the boom passes, then down onto the seat.
	const double Floor = CrewFloorZ(Cfg, X, Y);
	double Z = From.Z;
	if (Floor > -1e8)
	{
		double Rise = Floor + 0.55;
		double Low = Floor + (bG ? 0.45 : 0.50);
		// (Under the boom both stay under it, the head about 0.75 m over the pelvis and 10 cm clear, no lower than a deep
		// crouch.)
		if (bUnderBoom)
		{
			const double Clear = FMath::Max(Cfg.BoomZ - 0.85, Floor + 0.30);
			Rise = FMath::Min(Rise, Clear);
			Low = FMath::Min(Low, Clear);
		}
		const float Deep0 = bG ? -0.2f : -0.3f, Deep1 = bG ? 0.3f : 0.0f;
		Z = FMath::Lerp(Z, Rise, double(Ease(T, A1, B1)));
		Z = FMath::Lerp(Z, Low, double(Ease(T, Deep0, Deep1)));
		Z = FMath::Lerp(Z, Rise, double(Ease(T, Deep1 + 0.3f, C1)));
		Z = FMath::Lerp(Z, From.Z, double(Ease(T, C1, D1)));
	}
	Out.Pelvis = FVector(X, Y, Z);
	// A gybe's crouch is deep (chin to knees, the trunk folded: the stance's duck) from the set until the boom is over,
	// where the boom sweeps over them low enough to matter, under 1.6 m over the floor (the maxi's is far overhead: folded,
	// her rail crew's necks went into the jib sheet's tail, SailingSim.Visual.SheetClearance).
	if (bG && bUnderBoom && Floor > -1e8 && Cfg.BoomZ - Floor < 1.6) Out.Duck = FMath::Max(Out.Duck, FMath::Min(Ease(T, A1, B1), 1.f - Ease(T, Deep1Gybe, C0 + 0.3f)));
	// Facing: turned forward as they rise, to the new side's seat as they sit.
	float Yaw = C.FromYaw;
	Yaw = FMath::Lerp(Yaw, 0.f, Ease(T, A1, B1));
	Yaw = FMath::Lerp(Yaw, -C.FromYaw, Ease(T, C1, D1));
	Out.Yaw = Yaw;
	Out.bScripted = true;
	Out.Tau = T;
	// The feet on the floor, a keelboat's: each ankle 12 cm to its side of the line across, 0.4 m in from the seat; the lead
	// foot (toward the new side) steps first, 0.3 s each, on a 12 cm arc, the other planted.
	FCrewCockpitWell W;
	if (!bDinghy && !Cfg.bMultihull && CrewCockpitWell(Cfg, W))
	{
		const double Half = FMath::Max(W.HalfWidth - 0.10, 0.15);
		const int32 Lead = ToY > 0.0 ? 1 : 0;   // the right foot leads to starboard
		for (int32 K = 0; K < 2; ++K)
		{
			const double Side = K == 0 ? -0.12 : 0.12;   // facing forward: the left foot to port
			const double OldY = FMath::Clamp(From.Y - S * 0.40 + Side, -Half, Half);
			const double NewY = FMath::Clamp(ToY + S * 0.40 + Side, -Half, Half);
			const float Start = K == Lead ? C0 : C0 + 0.5f;
			const float U = FMath::Clamp((T - Start) / 0.3f, 0.f, 1.f);
			const double FootY = FMath::Lerp(OldY, NewY, double(CrewMinJerk(U)));
			const double FootX = FMath::Clamp(FMath::Lerp(From.X, ToX, double(CrewMinJerk(U))) + (K == 0 ? 0.04 : -0.04), W.X0 + 0.15, W.X1 - 0.15);
			const double FloorK = CrewFloorZ(Cfg, FootX, FootY);
			Out.FootAnchor[K] = FVector(FootX, FootY, (FloorK > -1e8 ? FloorK : W.SoleZ) + 0.09 + 0.12 * FMath::Sin(UE_PI * U));
		}
		Out.FootWeight = FMath::Min(Ease(T, A1, A1 + 0.2f), 1.f - Ease(T, D1 - 0.25f, D1));
	}
	// A hand on the coaming: the old side's until across the middle, then the new side's until seated (not the helm, whose
	// hands keep the tiller and the mainsheet).
	if (!Out.bHelm && T > A1 && T < D1 - 0.15f)
	{
		const bool bNew = T > C0 + 0.7f * (C1 - C0);
		const double Toward = bNew ? -S : S;
		Out.HoldSide = Toward > 0.0 ? 0 : 1;   // [0] starboard
		Out.HoldHand = Toward > 0.0 ? 1 : 0;   // the hand on that side, facing forward
	}
}

int32 ShipWatchCount(const Sailing::FBoatConfig& Config)
{
	return Config.HasSquareRig() ? 8 : 0;
}

int32 CrewFigureCount(const Sailing::FBoatConfig& Config)
{
	return Config.HasSquareRig() ? ShipWatchCount(Config) : Config.CrewCount;
}

namespace
{
	/** docs/ship-rig/: a square-rigged ship's deck watch at their stations (ship frame, m), on their feet. The stations keep
	 *  their side of the deck whatever the tack (a figure that changed sides with the wind would cross 10 m of deck in a
	 *  jump); the officer and the lookout take the starboard side. */
	void ShipWatchPlacement(const FCrewPlaceInput& In, FCrewPlacement& Out)
	{
		using namespace Sailing;
		const FBoatConfig& Cfg = *In.Config;
		const FHullShape& Hull = Cfg.Hulls[0];
		const int32 N = ShipWatchCount(Cfg);
		const int32 I = FMath::Clamp(In.Index, 0, N - 1);
		// The wheel: the walk map's Helm spot (where you stand at it), else a fifth of her length forward of the stern
		// (PlaceWalkerAtHelm's rule without one).
		double WheelX = Hull.SternX + 0.2 * (Hull.BowX - Hull.SternX);
		const FWalkSpot* HelmSpot = In.WalkMap ? In.WalkMap->SpotNamed("Helm") : nullptr;
		if (HelmSpot) WheelX = HelmSpot->X;
		const double Length = Hull.BowX - Hull.SternX;
		const double ForeX = Cfg.Square.NumMasts > 0 ? Cfg.Square.MastX[0] : Hull.SternX + 0.78 * Length;
		const double MainX = Cfg.Square.NumMasts > 1 ? Cfg.Square.MastX[1] : Hull.SternX + 0.42 * Length;
		// X, the side (+ starboard, 0 the centreline), how far in from the bulwark (m; 0 at the centreline), the facing, the hands.
		struct FStation { double X; double Side; double Inboard; double YawDeg; float Hands; };
		const FStation Stations[8] = {
			{ ForeX - 1.8, -1.0, 0.9, 90.0, 0.f },   // a hand at the fore pin rail, port, facing inboard
			{ ForeX - 1.8, 1.0, 0.9, -90.0, 0.f },   // ... and starboard
			{ MainX - 2.0, -1.0, 0.9, 90.0, 0.f },   // the main pin rail, port
			{ MainX - 2.0, 1.0, 0.9, -90.0, 0.f },   // ... and starboard
			{ ForeX + 2.5, 1.0, 1.6, 0.0, 0.f },     // the lookout on the forecastle
			{ WheelX + 3.5, 1.0, 1.1, 0.0, 1.f },    // the officer of the watch, ahead of the wheel, hands behind the back
			{ WheelX, -1.0, 0.0, 0.0, 0.f },         // the helmsmen either side of the wheel ...
			{ WheelX, 1.0, 0.0, 0.0, 0.f },          // ... the last the cockpit eye's
		};
		const FStation& St = Stations[I];
		const double X = FMath::Clamp(St.X, Hull.SternX + 0.5, Hull.BowX - 0.5);
		const double Half = Hull.DeckHalfBeam(X);
		double Y = St.Inboard > 0.0 ? St.Side * FMath::Max(Half - St.Inboard, 0.0) : St.Side * 0.8;
		// The floor: the walk map's top deck where there is one (stepping inboard to where a sailor fits), else the spar
		// deck under the sheer (CrewShipDeckZ, which is also where the feet are planted).
		double Floor = CrewShipDeckZ(Cfg, X);
		if (In.WalkMap && !In.WalkMap->Decks.empty())
		{
			const int32 DeckIndex = HelmSpot && HelmSpot->Deck >= 0 && HelmSpot->Deck < int32(In.WalkMap->Decks.size()) ? HelmSpot->Deck : 0;
			const FWalkDeck& Deck = In.WalkMap->Decks[DeckIndex];
			for (int32 Step = 0; Step < 8; ++Step)
			{
				const double Z = Deck.FloorAt(X, Y);
				if (FMath::IsFinite(Z) && Deck.CanStand(X, Y)) { Floor = Z; break; }
				if (FMath::Abs(Y) < 0.3) break;
				Y -= FMath::Sign(Y) * 0.3;
			}
		}
		Out.Params = FCrewPoseParams();
		Out.Params.Stance = ECrewStance::Stand;
		Out.Params.Side = Y >= 0.0 ? 1.f : -1.f;
		Out.Params.StandYaw = float(St.YawDeg);
		Out.Params.Hike = St.Hands;
		// (The sailor's pelvis is 93 cm above the feet: UpdateCrewFigures puts the figure that much under it.)
		Out.Pelvis = FVector(X, Y, Floor + 0.93);
		Out.Yaw = float(St.YawDeg);
		Out.Roll = 0.f;
		Out.Duck = 0.f;
		Out.bHelm = I == N - 1;
		Out.bScripted = false;
		Out.FootWeight = 0.f;
		Out.HoldSide = -1;
	}
}

void CrewPlacement(const FCrewPlaceInput& In, FCrewPlacement& Out)
{
	using namespace Sailing;
	const FBoatConfig& Cfg = *In.Config;
	if (Cfg.HasSquareRig()) { ShipWatchPlacement(In, Out); return; }
	const FHullShape& Hull = Cfg.Hulls[0];
	const int32 N = Cfg.CrewCount, I = In.Index;
	// (The moth's one sailor hikes from her wings as a dinghy sailor does from the side deck: docs/moth-physics/.)
	const bool bMoth = Cfg.Type == EBoatType::Moth;
	const bool bDinghy = Cfg.Type == EBoatType::Sunfish || Cfg.Type == EBoatType::ILCA7 || Cfg.Type == EBoatType::Hobie16 || bMoth;
	float Side = In.CrewOffset != 0.0 ? float(FMath::Sign(In.CrewOffset)) : float(In.WindwardSide);
	// Running with the boom out past 55 degrees a keelboat's or multihull's crew sit on the windward side, away from the
	// boom, as crews do: on its side an eased mainsheet swept the helm's and the trimmer's backs (the Corsair's traveler at
	// her cockpit's aft end, the maxi's in her cockpit).
	if (!bDinghy && FMath::Abs(In.BoomAngle) > FMath::DegreesToRadians(55.0)) Side = -float(FMath::Sign(In.BoomAngle));
	const double Off = FMath::Abs(In.CrewOffset);
	double X = Cfg.CrewCG.X + 0.55 * (0.5 * (N - 1) - I) + In.CrewOffsetX;
	// Round 11: a keelboat's crew sit beside the cockpit well with their feet in it, so the forward sailor (the J/22's bow,
	// at x -0.65, was beside the cabin trunk, 7 cm forward of the well) comes back to its forward end.
	FCrewCockpitWell KeelWell;
	// (Not the maxi: her rail crew line the deck forward of her 10 m cockpit; the clamp would bunch them at its end. Nor
	// Bluebonnet, whose crew work her deck and whose 2 m cockpit is the helmsman's.)
	const bool bDeckCrew = Cfg.Type == EBoatType::Maxi || Cfg.Type == EBoatType::Bluebonnet;
	if (!bDinghy && !Cfg.bMultihull && I != N - 1 && !bDeckCrew && CrewCockpitWell(Cfg, KeelWell))
	{
		// The crew between the bow and the helm (the trimmer) sit 0.1 m further aft: with the bow brought back they were
		// 0.36 m apart and their shoulders overlapped on the rail (docs/crew-pose/mac).
		X = FMath::Clamp(X - (I > 0 ? 0.1 : 0.0), KeelWell.X0 + 0.3, KeelWell.X1 - 0.12);
	}
	// docs/crew-followups/: the Catalinas' crew spread along the cockpit, not shoulder to shoulder in its after part
	// (0.55 m apart round CrewCG they left the forward half empty): the forward hand at its forward end, the helm at the
	// tiller's end (the 22) or where the wheel boat's helm already sits (the 30), the rest evenly between, 0.45-0.9 m apart.
	if ((Cfg.Type == EBoatType::Catalina22 || Cfg.Type == EBoatType::Catalina30) && CrewCockpitWell(Cfg, KeelWell))
	{
		const bool bTiller = Cfg.WheelHardOverSeconds <= 0.0;
		// (Steering from the extension, the helm sits along the tiller, three quarters of the way to its end.)
		const double HelmX = bTiller ? FMath::Clamp(Hull.SternX + 0.75 * Cfg.TillerLength + 0.15, KeelWell.X0 + 0.35, KeelWell.X1 - 0.12)
			: Cfg.CrewCG.X + 0.55 * (0.5 * (N - 1) - (N - 1));
		if (I == N - 1)
		{
			if (bTiller) X = HelmX;
		}
		else
		{
			// (0.8 m clear ahead of the helm: at 0.6 the 22's middle hand's back was a hand's width from the helm's face, the
			// cockpit camera's eye: docs/cockpit-eye/.)
			// (The 30's forward hand 0.55 m aft of the well's end, as the J/22's rail crew (docs/crew-leg/): at 0.3 their feet
			// came up onto her cabin face, a leg raised across the helm's view: docs/fleet-sweep/.)
			const double Fwd = KeelWell.X1 - (Cfg.Type == EBoatType::Catalina30 ? 0.55 : 0.3), Aft = HelmX + 0.8;
			// (At least 0.45 m apart, a body's width and a little: a 0.55 m floor put the 30's aftmost hand 0.43 m from her
			// helm, at the cockpit camera's eye: docs/cockpit-eye/.)
			const double Step = N > 2 ? FMath::Clamp((Fwd - Aft) / (N - 2), 0.45, 0.9) : 0.0;
			X = Fwd - Step * I;
		}
	}
	// Round 12: the J/22's helm sits aft of the traveler, about level with the tiller's end. At x -1.75 they sat forward
	// of the traveler against the trimmer, the three crew bunched by the cabin with the after half of the cockpit empty.
	if (Cfg.Type == EBoatType::J22 && I == N - 1 && CrewCockpitWell(Cfg, KeelWell))
	{
		X = FMath::Clamp(FMath::Min(X, Hull.SternX + Cfg.TillerLength + 0.15), KeelWell.X0 + 0.35, KeelWell.X1 - 0.12);
	}
	// Shape wave 5, well: the Sunfish's well is the reference's now (-0.86 to -0.08, build_fleet.py), and her sailor sits on
	// the side deck beside its after part with the feet in it, not at the crew model's x -0.9, 4 cm aft of its wall: crossing
	// a tack there crouched over the after deck, 0.22 m higher than over the sole, the back in the boom. Only the figure
	// moves: the physics' CrewCG stays.
	if (Cfg.Type == EBoatType::Sunfish && CrewCockpitWell(Cfg, KeelWell)) X = FMath::Max(X, KeelWell.X0 + 0.2);
	// Multihull crew: a trimaran's helm sits in the main hull's cockpit (the Corsair's tiller is on the centreline, the
	// ama 2.8 m out of reach); her crew out past the main hull's deck sit on the windward net, forward of the after aka
	// (at x -2.05 and -2.6 they sat over the water behind it) and of the cockpit, side by side.
	const bool bTrimaran = Cfg.bMultihull && Cfg.Hulls.size() == 3;
	double NetAft = 0.0, NetForward = 0.0;
	if (bTrimaran && I != N - 1 && FMath::Abs(In.CrewOffset) > Hull.DeckHalfBeam(X) && CrewNetSpan(Cfg, NetAft, NetForward))
	{
		// Forward of the cockpit too: facing inboard from beside it, their feet came down on its seats' edge, tilted.
		FCrewCockpitWell TriWell;
		const double From = CrewCockpitWell(Cfg, TriWell) ? FMath::Max(NetAft, TriWell.X1) : NetAft;
		X = FMath::Clamp(X, From + 0.35 + 0.55 * (N - 2 - I), NetForward - 0.5);
	}
	// docs/crew-hull-clip/: the Lagoon's crew in her cockpit, aft of the saloon (x -2.4) and forward of the bridgedeck's
	// end, not in the saloon or under the cockpit table (x -3.3, 1.5 by 1.1 m: build_fleet.py lagoon_detail()).
	const bool bLagoonCockpit = Cfg.Type == EBoatType::Lagoon42 && I != N - 1;
	if (bLagoonCockpit) X = FMath::Clamp(X, -4.1, -2.75);
	// The moth's rail is her wing's outer tube (wings_moth.json: out to the 2.25 m beam).
	const double Rail = Cfg.bMultihull && !(bTrimaran && I == N - 1) ? FMath::Abs(Cfg.Hulls.back().CenterY) + 0.2
		: bMoth ? 0.5 * Cfg.Beam : Hull.DeckHalfBeam(X);
	// On a multihull the stances below are placed over 0 and lifted onto the surface under the sailor at the end
	// (CrewSeatSurfaceZ: a hull's deck, the net, trampoline or bridgedeck); before, they all took the main hull's sheer
	// plus 0.1 m, wherever they were.
	const double Sheer = Cfg.bMultihull ? 0.0 : Hull.SheerHeight(X);
	FCrewPoseParams& P = Out.Params;
	Out.bHelm = I == N - 1;
	Out.Roll = 0.f;
	Out.Duck = 0.f;
	P.Side = Side;
	P.Inboard = P.Stoop = 0.f;
	P.Hike = float(FMath::Clamp((Off - Cfg.CrewSitOut * 0.8) / FMath::Max(Cfg.CrewHikeOut, 0.1), 0.0, 1.0));
	// Round 10: a dinghy sailor sits on the side deck, at its edge from about the sit-out offset, and leans out from there:
	// how far they lean is how far the crew model has them past the edge, up to fully hiked (sit-out plus hike-out). Inboard
	// of the edge they slide in along the side deck (the ILCA sailor read as sitting in the cockpit: the hike was measured
	// from 80 % of the sit-out, a bolt-upright sailor at the edge).
	FCrewCockpitWell Well;
	const bool bWell = bDinghy && !Cfg.bMultihull && CrewCockpitWell(Cfg, Well);
	const double Edge = Rail - 0.04;
	const double Inner = bWell ? FMath::Min(Well.HalfWidth + 0.14, Edge) : Edge;
	if (bDinghy)
	{
		const double From = Edge - 0.06, Full = Cfg.CrewSitOut + Cfg.CrewHikeOut;
		P.Hike = float(FMath::Clamp((Off - From) / FMath::Max(Full - From, 0.1), 0.0, 1.0));
		P.Inboard = float(FMath::Clamp((From - Off) / FMath::Max(From - Inner, 0.1), 0.0, 1.0));
	}
	// Crew C1: a tack or gybe is timed to the boom. Turning through the eye of the wind (or the boom swinging across dead
	// downwind) the crew go over as it comes across the cockpit, crouched under it the closer it is to the centreline,
	// facing forward; or whenever the crew model is moving them across.
	const double BoomAft = Cfg.MainLuffX - Cfg.MainFootChord - 0.1;
	const bool bUnderBoom = X > BoomAft && X < Cfg.MainLuffX && !Cfg.bMultihull;
	const double BoomDeg = FMath::RadiansToDegrees(FMath::Abs(In.BoomAngle));
	const double Twa = FMath::RadiansToDegrees(FMath::Abs(In.TrueWindAngle));
	// (docs/j22-crew-tack/: a called tack, the main held in, starts it sooner: the crew get down under the centred boom as she
	// comes up, not once she is 28 deg off the wind; sitting up, crew 1's head was in the mainsheet's tail.)
	const bool bTacking = (Twa < 28.0 || (In.bTackCalled && Twa < 70.0)) && FMath::Abs(In.TurnRate) > FMath::DegreesToRadians(4.0);
	const bool bGybing = Twa > 150.0 && FMath::Abs(In.BoomRate) > 0.3 && BoomDeg < 45.0;
	// (Hiking in or out moves the crew model as fast as a tack does: only a move through the middle of the boat is a crossing.)
	bool bCrossing = (bUnderBoom && (bTacking || bGybing)) || ((bTacking || bGybing) && FMath::Abs(In.OffsetRate) > 0.3)
		|| (FMath::Abs(In.OffsetRate) > 0.6 && Off < (bDinghy ? FMath::Min(0.2, 0.8 * Cfg.CrewSitOut) : 0.8 * Cfg.CrewSitOut));
	// docs/crew-tack/: the scripted crossing (when the caller keeps one): started where the stance would cross, from where
	// the sailor last was, and timed to the boom until it has passed; once over, the stance takes over and a new crossing
	// waits 1.5 s (the turn's last degrees still read as a tack).
	// (A gybe is set up before the boom moves: turning past 165 deg toward dead downwind.)
	const bool bGybeComing = !bDinghy && Twa > 165.0 && -FMath::Sign(In.TrueWindAngle) * In.TurnRate > 0.05;
	FCrewCrossing* Cross = In.bRighting ? nullptr : In.Crossing;
	bool bScript = false;
	if (Cross)
	{
		FCrewCrossing& C = *Cross;
		C.Cooldown = FMath::Max(0.f, C.Cooldown - In.Dt);
		if (C.bActive)
		{
			C.Clock += In.Dt;
			// (Re-estimated only until the cross begins, and never backwards: a step frozen mid-air, or a sailor drifting
			// back toward the old side, when the boom's swing first showed.)
			const float WasTBoom = C.TBoom;
			if (!C.bBoomPassed && C.Tau() < (C.bGybe ? 0.3f : -0.3f))
			{
				const float Sign = float(FMath::Sign(In.BoomAngle));
				if (C.StartBoomSign != 0.f && Sign != 0.f && Sign != C.StartBoomSign && FMath::Abs(In.BoomAngle) > 0.03)
				{
					C.bBoomPassed = true;
					C.TBoom = FMath::Min(C.TBoom, C.Clock + (C.bRoll ? 0.5f : 0.f));
				}
				else if (FMath::Abs(In.BoomRate) > 0.05 && In.BoomAngle * In.BoomRate < 0.0)
				{
					// (A roll tack's crew go half a second after the boom: they are still heeling her as it comes over.)
					C.TBoom = C.Clock + float(FMath::Clamp(FMath::Abs(In.BoomAngle) / FMath::Abs(In.BoomRate), 0.2, 2.0)) + (C.bRoll ? 0.5f : 0.f);
				}
				else
				{
					// The boom not swinging yet: still on the old side (short of the cross; a gybe crouched, holding still).
					C.TBoom = FMath::Max(C.TBoom, C.Clock + (C.bGybe ? 0.2f : 0.35f) * C.Scale);
				}
				if (C.Clock > 4.f) C.bBoomPassed = true;
				C.TBoom = FMath::Min(C.TBoom, WasTBoom + In.Dt);
			}
			if (C.Tau() > C.EndTau())
			{
				C.bActive = false;
				C.Cooldown = 1.5f;
			}
		}
		else if ((bCrossing || bGybeComing) && (bTacking || bGybing || bGybeComing) && C.bHasLast && C.Cooldown <= 0.f)
		{
			C.bActive = true;
			C.Clock = 0.f;
			C.bGybe = (bGybing || bGybeComing) && !bTacking;
			C.Scale = bDinghy ? 0.65f : 1.f;
			C.From = C.Last;
			C.FromYaw = C.LastYaw;
			C.StartBoomSign = float(FMath::Sign(In.BoomAngle));
			C.bBoomPassed = false;
			C.TBoom = (C.bGybe ? 2.0f : 1.2f) * C.Scale;
			// docs/crew-tack/ (PR 3): in light air a tack is rolled: the crew stay up on the old side half a second longer, so
			// their weight heels her into the turn, then cross together and hike hard for a second as she comes up.
			C.bRoll = !C.bGybe && In.TrueWindSpeed < 8.0 * 0.514444;
		}
		bScript = C.bActive;
		if (!bScript && C.Cooldown > 0.f) bCrossing = false;
	}
	// docs/crew-hull-clip/: facing across the boat in the well (on a seat, or crossing), the hips are a body's width
	// apart fore and aft; at 0.12 m from the well's forward end the forward hip went into the cabin trunk's face.
	// (Each a body's width, 0.42 m, further aft than the one forward of them: held all to the same 0.3 m they sat in each
	// other. The J/22's two in the 0.95 m between her cabin and her traveler bridge sit on opposite seats instead: below.)
	if (!bDinghy && !Cfg.bMultihull && !bDeckCrew && !Out.bHelm && KeelWell.X1 > KeelWell.X0 && (bCrossing || Off <= 0.55 * Rail))
	{
		X = FMath::Min(X, KeelWell.X1 - 0.3 - (Cfg.Type == EBoatType::J22 ? 0.0 : 0.42 * I));
	}
	if (In.bRighting)
	{
		P.Stance = ECrewStance::Righting;
		Out.Pelvis = FVector(X, In.CrewOffset, Sheer + 0.45 + In.CrewOffsetZ);
	}
	else if (Cfg.bTrapeze && !Out.bHelm && Off > Rail)
	{
		// On the wire: feet on the rail, body out over the water.
		P.Stance = ECrewStance::Trapeze;
		Out.Pelvis = FVector(X, Side * (Rail + 0.8), Sheer + 0.35);
		Out.Roll = 72.f * Side;
	}
	else if (bCrossing || bScript)
	{
		P.Stance = ECrewStance::Crossing;
		// Heading for the new side: the crew model's motion, or (the boom ahead of it) away from where the boom is going.
		const double Toward = FMath::Abs(In.OffsetRate) > 0.3 ? In.OffsetRate : (FMath::Abs(In.BoomRate) > 0.05 ? -In.BoomRate : -In.BoomAngle);
		P.Side = -float(FMath::Sign(Toward));
		// The Catalina 22's helm crosses forward of her mainsheet's tackle (from the boom's end, MainLuffX less the foot,
		// down to the transom): at the tiller's end they crossed through it (SailingSim.Visual.SheetClearance).
		if (Cfg.Type == EBoatType::Catalina22 && Out.bHelm) X = FMath::Max(X, Cfg.MainLuffX - Cfg.MainFootChord + 0.3);
		Out.Duck = bUnderBoom ? float(FMath::Clamp(1.25 - BoomDeg / 28.0, 0.0, 1.0)) : 0.f;
		// Down to a crouch under the boom (the head about 0.75 m above the pelvis crouched, 10 cm clear).
		// Into the middle as the boom comes over them (the crew model then takes them to the new side), never lower than a
		// deep crouch over the floor under them.
		const double Y = In.CrewOffset * (1.0 - Out.Duck);
		const double Up = Sheer + (bDinghy ? 0.25 : 0.05);
		const double FloorZ = CrewFloorZ(Cfg, X, Y);
		// Under a boom less than a metre over the floor (the Sunfish's, 0.5 m over her deck) the trunk folds flatter and the
		// crouch goes 12 cm lower, kneeling: at the lowest crouch her sailor's back was at the boom and its sheet
		// (SailingSim.Visual.SheetClearance).
		if (FloorZ > -1e8) P.Stoop = Out.Duck * float(FMath::Clamp((1.0 - (Cfg.BoomZ - FloorZ)) / 0.5, 0.0, 1.0));
		// (30 cm over the floor at the lowest: at 22 the folded knees went through the sole: docs/crew-hull-clip/.)
		const double Lowest = FloorZ > -1e8 ? FloorZ + 0.30 - 0.12 * P.Stoop : Sheer - 0.3;
		const double Under = FMath::Max(Cfg.BoomZ - 0.85, Lowest);
		Out.Pelvis = FVector(X, Y, FMath::Lerp(Up, FMath::Min(Up, Under), double(Out.Duck)));
		// docs/crew-hull-clip/: over a cabin trunk (the maxi's coachroof), crossing on top of it.
		FCrewCabinTrunk Trunk;
		if (CrewCabinTrunk(Cfg, Trunk) && X > Trunk.X0 - 0.4 && X < Trunk.X1) Out.Pelvis.Z = FMath::Max(Out.Pelvis.Z, Sheer + Trunk.Height + 0.25);
	}
	else if (bDinghy)
	{
		P.Stance = ECrewStance::DinghyHike;
		Out.Pelvis = FVector(X, Side * FMath::Clamp(Off + 0.06, Inner, Edge), Sheer + 0.06);
		// Shape wave 5: the Sunfish's deck is crowned (63 mm over the sheer just forward of the well), so her sailor sits on
		// the deck under them, not the sheer (SailingSim.Visual.CrewHullClearance: the flesh 6 cm down from the pelvis).
		if (Cfg.Type == EBoatType::Sunfish) Out.Pelvis.Z = CrewSeatSurfaceZ(Cfg, X, Out.Pelvis.Y) + 0.06;
		// The moth's sailor on her wing's mesh, which rises 14 deg outboard (CrewWingZ), not on the hull's sheer.
		if (bMoth) Out.Pelvis.Z = CrewSeatSurfaceZ(Cfg, X, Out.Pelvis.Y) + 0.06;
	}
	else if (Out.bHelm)
	{
		P.Stance = ECrewStance::Helm;
		Out.Pelvis = FVector(X, Side * FMath::Max(Rail - 0.18, 0.3), Sheer + 0.07);
		// Shape wave 1: the class J/22's deck narrows fast aft (its half-beam is 14 cm more half a metre ahead of the helm,
		// where the feet are; 5 cm on the old stand-in), so 18 cm in from the rail where the helm sits put the feet on the
		// seat's front edge, landing on the seat or the sole as an idle clip moved them (22 cm: CrewClipLimits). The J/22's
		// helm keeps 18 cm in from the deck's edge where the feet are, and at least 6 cm in from it where they sit.
		if (Cfg.Type == EBoatType::J22) Out.Pelvis.Y = Side * FMath::Max(FMath::Min(Hull.DeckHalfBeam(X + 0.5) - 0.18, Rail - 0.06), 0.3);
		// docs/crew-hull-clip/: the maxi's helm aft of the windward wheel (ref.json "wheels": x -13.0, 2.15 m out), on the
		// cockpit's edge with the legs in it; at x -9 on the rail their legs went down through 1.1 m of deck.
		if (Cfg.Type == EBoatType::Maxi) Out.Pelvis = FVector(-13.7, Side * 2.55, CrewSeatSurfaceZ(Cfg, -13.7, Side * 2.55) + 0.07);
		// Bluebonnet's helmsman sits on the windward coaming of her cockpit (deck_bluebonnet.json: the well 0.9 m out, its
		// coaming 0.12 m high and 0.05 wide), 0.3 m aft of her wheel (on the centreline at x -10.15, its hub 0.33 m over the
		// deck, the rim 0.6 m in radius), both hands on the rim's windward side (BoatModelVisuals.cpp, the wheel part's rim).
		// J-Class 14: at x -10.85 and 1.1 m out (0.7 m aft) the rim was 0.7 m past the hands' reach (60 cm, shoulder to palm);
		// here the shoulders come 0.45 to 0.6 m from it (SailingSim.Visual.BluebonnetHelmReach), and the knees pass about 0.1 m
		// outboard of the rim. Their head is 0.3 m outboard of the rim, so the cockpit view looks past it, not through it.
		if (Cfg.Type == EBoatType::Bluebonnet) Out.Pelvis = FVector(-10.45, Side * 0.92, CrewSeatSurfaceZ(Cfg, -10.45, Side * 0.92) + 0.12 + 0.07);
		// docs/cockpit-eye/: the Catalina 30's helm behind her wheel (build_fleet.py SPECS: at x -3.45 in the well, which ends
		// at -4.05), on the after deck to windward of its rim (0.42 m across: seated behind it the rim was at eye height), the
		// legs in the well, on a helm seat 25 cm over the deck so they see over the rim. On the rail beside the wheel they faced the crew's row, and the cockpit camera, at their head,
		// looked along it.
		if (Cfg.Type == EBoatType::Catalina30) Out.Pelvis = FVector(-4.15, Side * 0.65, Hull.SheerHeight(-4.15) + 0.32);
		// The Lagoon's helm on her helm seat (build_fleet.py lagoon_detail(): aft of the saloon on the starboard side,
		// the cushion 0.49 m over the bridgedeck), not on a hull's deck aft.
	}
	else if (Off > 0.55 * Rail || (bDeckCrew && !Out.bHelm))
	{
		// (The maxi's crew forward of her cockpit have no seat but the side deck: her coachroof fills the middle. Bluebonnet's
		// have no cockpit but the helmsman's.)
		P.Stance = ECrewStance::RailHike;
		// Sitting on the side deck a hand's width in from the edge, facing inboard (round 11: not on the edge, legs over).
		// docs/crew-hull-clip/: inside the lifelines where the boat has them (stanchions 5 cm in from the edge, wires at
		// 0.3 and 0.6 m: build_fleet.py lifelines()), and leaning back against them, not out through them.
		const bool bLifelines = CrewHasLifelines(Cfg);
		// The J/22's rail crew sit far enough aft that their feet go down into the well: at its forward end less 0.12 m
		// (x -0.84), the bow's feet came up against the hero's cabin face and the trimmer's onto its bridge deck, a leg
		// raised across the helm's view (docs/crew-leg/). The bow 0.55 m aft of the well's end, the trimmer 0.5 m behind.
		double RailX = X;
		if (Cfg.Type == EBoatType::J22 && I < N - 1 && CrewCockpitWell(Cfg, KeelWell)) RailX = FMath::Min(X, KeelWell.X1 - 0.55 - 0.5 * I);
		const double RailHere = RailX == X ? Rail : Hull.DeckHalfBeam(RailX);
		Out.Pelvis = FVector(RailX, Side * (RailHere - (bLifelines ? 0.32 : 0.12)), (RailX == X ? Sheer : Hull.SheerHeight(RailX)) + 0.07);
		if (bLifelines) P.Hike = FMath::Min(P.Hike, 0.3f);
		// On the maxi's cambered deck (the seat is its crown, not the sheer), and her twelve rail crew are not one pose
		// repeated: a little more or less hiked, a little fore or aft, by their place on the rail.
		if (!Cfg.bMultihull) Out.Pelvis.Z = CrewSeatSurfaceZ(Cfg, RailX, Out.Pelvis.Y) + 0.07;
		if (bDeckCrew)
		{
			const float Vary = FMath::Frac(0.618034f * float(I + 1)) - 0.5f;
			P.Hike = FMath::Clamp(P.Hike + 0.5f * Vary, 0.f, 1.f);
			Out.Pelvis.X += 0.16 * FMath::Frac(0.414214 * double(I + 1)) - 0.08;
		}
	}
	else
	{
		// Light air or downwind: on the cockpit seat (to leeward if the crew model put them there).
		P.Stance = ECrewStance::Cockpit;
		// The J/22's trimmer on the leeward seat, by the working jib winch's self-tailer (the crew model can put the light-air
		// crew to windward, 1.1 m across the well from it, and the trimmer let go of the tail); the bow on the other seat:
		// 0.28 m apart on one seat they sat in each other (the well forward of her traveler bridge has room for one a side;
		// further apart their feet stepped onto the bridge or the cabin's face), and 5 cm forward, the knees clear of the
		// trimmer's thigh across the well.
		if (Cfg.Type == EBoatType::J22 && N == 3 && I < N - 1 && In.TrueWindAngle != 0.0)
		{
			const float Lee = -float(FMath::Sign(In.TrueWindAngle));
			P.Side = I == N - 2 ? Lee : -Lee;
			if (I == 0) X = FMath::Min(X + 0.05, KeelWell.X1 - 0.25);
		}
		Out.Pelvis = FVector(X, P.Side * FMath::Clamp(Off, 0.35, FMath::Max(Rail - 0.45, 0.35)), Sheer - 0.10);
		// docs/crew-hull-clip/: on the seat, not 6 cm into it (a seated pelvis is about 9 cm over what it sits on).
		if (!Cfg.bMultihull)
		{
			const double Floor = CrewFloorZ(Cfg, Out.Pelvis.X, Out.Pelvis.Y);
			if (Floor > -1e8) Out.Pelvis.Z = FMath::Max(Out.Pelvis.Z, Floor + 0.09);
		}
		// A multihull's net or bridgedeck has no seat to drop the legs from: sit on it as on a side deck.
		FCrewCockpitWell CockpitWell;
		const bool bInWell = CrewCockpitWell(Cfg, CockpitWell) && CrewFloorZ(Cfg, X, Out.Pelvis.Y) < Hull.SheerHeight(X) - 0.05;
		if (Cfg.bMultihull && !bInWell)
		{
			P.Stance = ECrewStance::RailHike;
			Out.Pelvis.Z = Sheer + 0.07;
		}
	}
	if (Cfg.Type == EBoatType::HR69 && !In.bRighting)
	{
		// Stay behind the wheel and on the two facing settees. No rail hiking on this cruiser.
		P.Stance = Out.bHelm ? ECrewStance::Helm : ECrewStance::Cockpit;
		P.Side = Out.bHelm ? Side : (I == 0 ? 1.f : -1.f);
		Out.Pelvis = Out.bHelm ? FVector(-6.18, Side * 0.94, 2.17) : FVector(-4.23, P.Side * 1.13, 2.17);
	}
	if (bLagoonCockpit && FMath::Abs(Out.Pelvis.X + 3.3) < 0.7 && FMath::Abs(Out.Pelvis.Y) < 0.9) Out.Pelvis.Y = Side * 0.9;
	if (Cfg.Type == EBoatType::Lagoon42 && Out.bHelm && P.Stance == ECrewStance::Helm)
	{
		Out.Pelvis = FVector(-2.70, 2.34, 0.07); // over the starboard helm cushion
		P.Side = 1.f;
	}
	// (On a hull's crowned deck, the seat is the crown under the thighs, a little inboard of the hips: the Hobie's.)
	if (Cfg.bMultihull) Out.Pelvis.Z += FMath::Max(CrewSeatSurfaceZ(Cfg, Out.Pelvis.X, Out.Pelvis.Y), CrewSeatSurfaceZ(Cfg, Out.Pelvis.X, Out.Pelvis.Y - P.Side * 0.10));
	// docs/crew-hull-clip/: sitting where the floor ahead of the feet is as high as the seat (no well to put the feet
	// in): knees up, feet on the deck.
	// (The Hobie's dinghy stance too, on her trampoline: its legs had dropped into a well that isn't there, a kneel.)
	// (And the moth's, on her wing: no well under the legs, the feet on the mesh inboard.)
	if (P.Stance == ECrewStance::RailHike || (P.Stance == ECrewStance::DinghyHike && (Cfg.bMultihull || bMoth)))
	{
		const double FootY = Out.Pelvis.Y - P.Side * 0.45;
		const double SeatZ = Out.Pelvis.Z - 0.07;
		const double FootZ = Cfg.bMultihull || bMoth ? CrewSeatSurfaceZ(Cfg, Out.Pelvis.X, FootY) : CrewFloorZ(Cfg, Out.Pelvis.X, FootY);
		P.bFlatDeck = FootZ > SeatZ - 0.15;
	}
	Out.Yaw = CrewFacingYaw(P);
	// (A roll tack's hard hike: the first second on the new rail.)
	if (Cross && !bScript && Cross->bRoll && Cross->Cooldown > 0.5f && (P.Stance == ECrewStance::RailHike || P.Stance == ECrewStance::DinghyHike))
	{
		P.Hike = 1.f;
	}
	if (bScript && P.Stance == ECrewStance::Crossing)
	{
		CrewScriptCrossing(Cfg, *Cross, bDinghy, bUnderBoom, Out);
		// (The forward hand's hold is the cabin-top handrail: on the coaming their arm went through the jib sheet's tail by
		// its winch, SailingSim.Visual.SheetClearance.)
		Out.bHoldCabin = I == 0 && N > 2;
	}
	else if (Cross) Cross->bActive = false;
	if (Cross)
	{
		Cross->Last = Out.Pelvis;
		Cross->LastYaw = Out.Yaw;
		Cross->bHasLast = true;
	}
}

void CrewDerivedAttachPoints(const Sailing::FBoatConfig& C, double X, FCrewAttachPoints& Out)
{
	using CrewMotionDetail::ToCm;
	// The J22H_sockets.json points, where the model has no socket: from the cockpit well (CrewCockpitWell), the deck edge
	// and the cabin top (build_j22.py: the handrail on the cabin top just forward of the companionway, 30 cm over the sheer).
	Out = FCrewAttachPoints();
	FCrewCockpitWell W;
	if (!CrewCockpitWell(C, W)) return;
	const Sailing::FHullShape& H = C.Hulls[0];
	X = FMath::Clamp(X, W.X0 + 0.1, W.X1 - 0.1);
	const double Half = W.WallHalf(X, H.DeckHalfBeam(X));
	const double SeatZ = W.SeatZ > 0.0 ? W.SeatZ : W.SoleZ;
	const double SeatY = W.SeatZ > 0.0 ? Half - 0.5 * W.SeatW : Half - 0.1;
	const double CabinX = W.X1 + 0.35;
	// (an approximate trunk side 0.25 m in from the sheer; for the hero its well's SideDeck is the straight walls' aft limit,
	// and its trunk's real plan is FCrewCabinTrunk::HalfAt)
	const double CabinHalf = FMath::Max(0.2, H.DeckHalfBeam(CabinX) - (W.SideDeck > 0.0 && W.MaxHalf <= 0.0 ? W.SideDeck : 0.25) - 0.16);
	for (int32 S = 0; S < 2; ++S)
	{
		const double Y = S == 0 ? 1.0 : -1.0;
		Out.Seat[S] = FVector(X, Y * SeatY, SeatZ) * ToCm;
		Out.FootBrace[S] = FVector(X, Y * (Half - (W.SeatZ > 0.0 ? W.SeatW : 0.05) - 0.03), SeatZ - 0.06) * ToCm;
		Out.SideDeck[S] = FVector(X, Y * (H.DeckHalfBeam(X) - 0.05), H.SheerHeight(X)) * ToCm;
		Out.HandholdCoaming[S] = FVector(X, Y * (Half + 0.02), H.SheerHeight(X) + 0.03) * ToCm;
		// (On top of the trunk: docs/crew-hull-clip/, at 0.30 m over the sheer it was inside the J/22's 0.31 m trunk and the
		// reaching arm went through its corner.)
		FCrewCabinTrunk Trunk;
		const double HandrailZ = CrewCabinTrunk(C, Trunk) ? Trunk.Height + 0.10 : 0.30;
		Out.HandholdCabin[S] = FVector(CabinX, Y * CabinHalf, H.SheerHeight(CabinX) + HandrailZ) * ToCm;
	}
	Out.CockpitSole = FVector(X, 0.0, W.SoleZ) * ToCm;
	Out.bValid = true;
}

void CrewMotionUpdate(FCrewMotionState& S, const FCrewMotionInput& In, float Dt)
{
	using namespace CrewMotionDetail;
	// The stance, blended over its transition by minimum jerk from wherever the last one had got to.
	TMap<FName, FQuat> Target;
	CrewJointRotations(In.Params, Target);
	if (!S.bStarted)
	{
		S.Current = Target;
		S.Transition = In.Transition;
		S.TransitionS = 1.f;
	}
	if (In.Transition != S.Transition)
	{
		S.From = S.Current;
		S.Transition = In.Transition;
		S.TransitionS = 0.f;
	}
	S.TransitionS = FMath::Min(1.f, S.TransitionS + Dt / FMath::Max(In.TransitionSeconds, 0.05f));
	if (S.TransitionS >= 1.f)
	{
		S.Current = Target;
	}
	else
	{
		const float W = CrewMinJerk(S.TransitionS);
		S.Current.Reset();
		for (const TPair<FName, FQuat>& J : Target)
		{
			const FQuat* F = S.From.Find(J.Key);
			S.Current.Add(J.Key, FQuat::Slerp(F ? *F : FQuat::Identity, J.Value, W));
		}
		for (const TPair<FName, FQuat>& J : S.From)
		{
			if (!Target.Contains(J.Key)) S.Current.Add(J.Key, FQuat::Slerp(J.Value, FQuat::Identity, W));
		}
	}

	// The balance against the gravity they feel at the seat, in their own frame.
	const FVector Felt = CrewFeltGravity(In.Motion, In.SeatFromCG);
	const FQuat ToSailor = FQuat(FRotator(0.f, CrewFacingYaw(In.Params), 0.f)).Inverse();
	const FVector Local = ToSailor.RotateVector(Felt);
	const uint32 Seed = In.Seed;
	S.Balance.Lag = 0.1f + 0.2f * Hash01(Seed * 7919u + 1u);
	S.Balance.Step(Dt, Local);
	S.Report.Felt = Local;

	// Brace past the tipping limit: the felt tilt's tangent beyond half the support's width over the centre of mass height.
	double HalfAcross, HalfFore, Height;
	Support(In.Params.Stance, HalfAcross, HalfFore, Height);
	const FVector Seen = S.Balance.Delayed();
	const double Down = FMath::Max(-Seen.Z, 0.5);
	const double Ratio = HalfAcross > 0.0 ? FMath::Max(FMath::Abs(Seen.Y) / Down / (HalfAcross / Height), FMath::Abs(Seen.X) / Down / (HalfFore / Height)) : 0.0;
	S.Report.TipRatio = float(Ratio);
	S.BraceHold = FMath::Max(0.f, S.BraceHold - Dt);
	if (Ratio > 1.0) { S.bBracing = true; S.BraceHold = 0.8f; }
	else if (S.bBracing && Ratio < 0.8 && S.BraceHold <= 0.f) S.bBracing = false;
	if (HalfAcross <= 0.0) S.bBracing = false;
	S.Report.bBracing = S.bBracing;

	// Crew C1b: the idle clips, quiet while the sailor moves (a crossing, a change of seat), braces or ducks.
	FCrewClipInput Clip;
	Clip.Stance = In.Params.Stance;
	Clip.Hike = In.Params.Hike;
	Clip.bQuiet = !In.bReact || !In.bClips || S.TransitionS < 1.f || S.bBracing || In.Duck > 0.f;
	Clip.Roll = S.Balance.Roll;
	Clip.Pitch = S.Balance.Pitch;
	Clip.Seed = Seed;
	CrewClipStep(S.Clip, Clip, Dt);
	S.Report.ClipWeight = S.Clip.Weight;
	S.Report.Clip = S.Clip.Cur.Clip;

	// The gaze: their eyes go to the target, the head follows in a few tenths of a second.
	// (From about where the head is: 1.5 m over the figure's origin, which is under its pelvis at standing height.)
	const FVector Eyes = In.ToBoat.TransformPosition(FVector(0.0, 0.0, 150.0));
	FVector Want = In.Gaze.IsNearlyZero() ? FRotator(0.f, CrewFacingYaw(In.Params), 0.f).Vector() : (In.Gaze - Eyes).GetSafeNormal();
	if (Want.IsNearlyZero()) Want = FVector::ForwardVector;
	// The clip's own glances about it (the head and neck as captured).
	if (S.Clip.Weight > 0.f)
	{
		FRotator Look = Want.Rotation();
		Look.Yaw += S.Clip.GazeYaw;
		Look.Pitch += S.Clip.GazePitch;
		Want = Look.Vector();
	}
	if (!S.bStarted) S.GazeDir = Want;
	for (int32 K = 0; K < 3; ++K)
	{
		float X = float(S.GazeDir[K]), V = float(S.GazeV[K]);
		CrewSpring(X, V, float(Want[K]), 6.f, Dt);
		S.GazeDir[K] = X;
		S.GazeV[K] = V;
	}
	S.GazeDir = S.GazeDir.GetSafeNormal(UE_SMALL_NUMBER, Want);
	S.bStarted = true;
}

void CrewMotionPose(const FReferenceSkeleton& Ref, const FCrewRig* Rig, const Sailing::FBoatConfig* Config, double HullDepth,
	FCrewMotionState& S, const FCrewMotionInput& In, TArray<FTransform>& CS)
{
	using namespace CrewMotionDetail;
	const bool bRig = Rig && Rig->bValid && Rig->RestCS.Num() == Ref.GetNum();
	if (!bRig && S.Rest.Num() != Ref.GetNum()) CrewSolver::RestPose(Ref, S.Rest);
	const TArray<FTransform>& RestCS = bRig ? Rig->RestCS : S.Rest;
	const FQuat Frame = bRig ? Rig->Frame : FQuat::Identity;

	// The reaction layer on the sailor's joints (their frame).
	TMap<FName, FQuat> Joints = S.Current;
	if (In.bReact)
	{
		// Crew C1b: the idle clip about the stance, first, so the reaction layer stays on top of it.
		if (S.Clip.Weight > 0.f)
		{
			for (int32 J = 0; J < CrewClips::NumJoints(); ++J)
			{
				const FVector& V = S.Clip.Joints[J];
				const double A = V.Size();
				if (A > 1e-6) PreMultiply(Joints, CrewClips::JointName(J), FQuat(V / A, A));
			}
		}
		const FCrewBalance& B = S.Balance;
		// Lean the trunk toward the felt "up" (pelvis, spine and chest share it); the head is levelled below. Not on the
		// wire or righting, where the body hangs from a line.
		const FVector Up(-FMath::Tan(B.Pitch), -FMath::Tan(B.Roll), 1.0);
		const bool bHanging = In.Params.Stance == ECrewStance::Trapeze || In.Params.Stance == ECrewStance::Righting;
		const float K = bHanging ? 0.f : 0.45f;
		PreMultiply(Joints, TEXT("pelvis"), TiltToward(Up, 0.25f * K));
		PreMultiply(Joints, TEXT("spine"), TiltToward(Up, 0.40f * K));
		PreMultiply(Joints, TEXT("chest"), TiltToward(Up, 0.35f * K));
		// Never still: breathing in the chest (about 15 a minute) and a slow sway, each sailor on their own phase.
		const float Ph = 6.2832f * Hash01(In.Seed * 31u + 3u);
		const float T = In.Time;
		PreMultiply(Joints, TEXT("chest"), Turn(FVector::RightVector, 1.1f * FMath::Sin(6.2832f * 0.25f * T + Ph)));
		PreMultiply(Joints, TEXT("spine"), Turn(FVector::ForwardVector, 0.9f * FMath::Sin(6.2832f * 0.13f * T + 2.f * Ph)
			+ 0.5f * FMath::Sin(6.2832f * 0.31f * T + 3.f * Ph)) * Turn(FVector::RightVector, 0.6f * FMath::Sin(6.2832f * 0.09f * T + Ph)));
		// A slam: the knees and spine give and come back (Squat is the extra load, in g).
		const float Give = FMath::Clamp(B.Squat, -0.3f, 1.f);
		PreMultiply(Joints, TEXT("spine"), Turn(FVector::RightVector, 7.f * Give));
		PreMultiply(Joints, TEXT("chest"), Turn(FVector::RightVector, 4.f * Give));
		const bool bOnFeet = In.Params.Stance == ECrewStance::Crossing || In.Params.Stance == ECrewStance::Trapeze || In.Params.Stance == ECrewStance::Righting
			|| In.Params.Stance == ECrewStance::Stand;
		if (bOnFeet)
		{
			for (const TCHAR* Sx : { TEXT("l"), TEXT("r") })
			{
				PreMultiply(Joints, *FString::Printf(TEXT("thigh_%s"), Sx), Turn(FVector::RightVector, -8.f * Give));
				PreMultiply(Joints, *FString::Printf(TEXT("calf_%s"), Sx), Turn(FVector::RightVector, 16.f * Give));
			}
		}
		// Ducking under the boom: folded further forward over the knees.
		if (In.Duck > 0.f)
		{
			PreMultiply(Joints, TEXT("spine"), Turn(FVector::RightVector, 14.f * In.Duck));
			PreMultiply(Joints, TEXT("chest"), Turn(FVector::RightVector, 10.f * In.Duck));
		}
		if (In.bWork)
		{
			PreMultiply(Joints, TEXT("spine"), Turn(FVector::RightVector, .55f*In.WorkLean) * Turn(FVector::UpVector, .35f*In.WorkTwist));
			PreMultiply(Joints, TEXT("chest"), Turn(FVector::RightVector, .45f*In.WorkLean) * Turn(FVector::UpVector, .65f*In.WorkTwist));
		}
		// Load on a line in the hand: leaning back against it.
		const float Pull = FMath::Max(In.Tension[0], In.Tension[1]);
		PreMultiply(Joints, TEXT("chest"), Turn(FVector::RightVector, -4.f * Pull));
	}

	TMap<FName, FQuat> Carried;
	if (bRig) CrewSolver::Carry(*Rig, Joints, Carried);
	else Carried = Joints;
	FCrewHands Hands = In.Hands;
	for (int32 H = 0; H < 2; ++H)
	{
		// Keep the elbows outside the vest when the stick passes behind the back.
		if (In.bWork)
		{
			const FVector Target = Frame.UnrotateVector(Hands.Target[H]);
			const float Behind = FMath::SmoothStep(-20.f,10.f,float(-Target.X));
			const float Spread = 23.f + 8.f*Behind + 3.f*In.Tension[H];
			Hands.ElbowPole[H] = Frame.RotateVector(FVector(-20, H ? Spread : -Spread, -23+7*Behind));
		}
		if (!In.bWork && Hands.Mode[H] == FCrewHands::EMode::Reach) Hands.Grip[H] = FMath::Clamp(0.75f + 0.25f * In.Tension[H], 0.f, 1.f);
	}
	if (bRig) CrewSolver::CurlFingers(*Rig, Hands, Carried);
	TArray<FQuat> D;
	CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);

	// Bracing: the feet push the far seat, a free hand takes the nearest handhold in reach (the coaming or the cabin-top
	// handrail: the J/22 the lessons sail has no lifelines).
	const FTransform& ToBoat = In.ToBoat;
	const bool bBrace = (!In.bWork || In.FootWeight <= 0.f) && In.bReact && S.bBracing && In.Attach.bValid;
	// (Not the feet of a sailor on a flat deck: docs/crew-hull-clip/, the maxi's rail crew reached for the far seat of
	// her cockpit and put a leg down through the deck between.)
	if (bBrace && !In.Params.bFlatDeck)
	{
		const int32 Far = ToBoat.GetLocation().Y >= 0.0 ? 1 : 0; // the seat across the cockpit
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Foot = Ref.FindBoneIndex(Side == 0 ? TEXT("foot_l") : TEXT("foot_r"));
			const int32 Thigh = Ref.FindBoneIndex(Side == 0 ? TEXT("thigh_l") : TEXT("thigh_r"));
			if (Foot == INDEX_NONE || Thigh == INDEX_NONE) continue;
			const FVector Target = ToBoat.InverseTransformPosition(In.Attach.FootBrace[Far]);
			// Only a leg that reaches it (thigh and calf less a bent knee).
			if (FVector::Dist(CS[Thigh].GetLocation(), Target) < 0.92 * (FVector::Dist(CS[Thigh].GetLocation(), CS[Ref.GetParentIndex(Foot)].GetLocation())
				+ FVector::Dist(CS[Ref.GetParentIndex(Foot)].GetLocation(), CS[Foot].GetLocation())))
			{
				CrewSolver::ReachArm(Ref, CS, D, Foot, Target, Carried);
				CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
				break; // one foot braces; the other stays planted
			}
		}
	}
	// docs/crew-tack/: crossing, the feet go where the script steps them (anchors on the floor, the swinging foot on its
	// arc), blended in as the sailor rises and out as they sit.
	if (!bBrace && In.FootWeight > 0.f)
	{
		for (int32 K = 0; K < 2; ++K)
		{
			const int32 Foot = Ref.FindBoneIndex(K == 0 ? TEXT("foot_l") : TEXT("foot_r"));
			if (Foot == INDEX_NONE) continue;
			const FVector Anchor = ToBoat.InverseTransformPosition(In.FootAnchor[K]);
			CrewSolver::ReachArm(Ref, CS, D, Foot, FMath::Lerp(CS[Foot].GetLocation(), Anchor, double(FMath::Clamp(In.FootWeight, 0.f, 1.f))), Carried,
				FVector::ZeroVector, In.bWork ? Frame.RotateVector(FVector(30,K ? 6 : -6,0)) : FVector::ZeroVector);
		}
		CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
	}
	// pc/sunfish-strap, pc/ilca-fidelity: hiking from a dinghy with a strap along its well (the Sunfish, the ILCA), the feet go under it: each ankle just
	// to windward of the webbing, on the sole, the instep beneath it and the toes across the centreline (the legs reach
	// across the well from the windward deck), the feet 0.12 and 0.30 m ahead of the hips (and 10 cm off the forward wall: there the toes met it) (with a foot further aft the hiked
	// aft leg couldn't fold down to it, its ankle left over the webbing).
	// Without it the feet stood beside the strap and a shin went through it.
	FCrewCockpitWell StrapWell;
	bool bUnderStrap = false;
	// Keep shoe orientation independent of calf swing. Roll off the toe and
	// lead with the heel at landing, returning to a flat sole at contact.
	if (In.bWork && In.FootWeight > 0.f)
	{
		for (int K = 0; K < 2; ++K)
		{
			const int Foot = Ref.FindBoneIndex(K ? TEXT("foot_r") : TEXT("foot_l"));
			if (Foot == INDEX_NONE) continue;
			const int Calf = Ref.GetParentIndex(Foot);
			const FQuat Flat = ToBoat.GetRotation().Inverse() * FQuat(FRotator(In.ShoePitch[K], K ? 9.f : -9.f, 0)) * Frame.Inverse();
			const FQuat Shoe = FQuat::Slerp(D[Foot], Flat, In.FootWeight);
			Carried.Add(Ref.GetBoneName(Foot), D[Calf].Inverse()*Shoe);
		}
		CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
	}
	if (Config && !bBrace && In.Params.Stance == ECrewStance::DinghyHike && !In.Params.bFlatDeck && CrewCockpitWell(*Config, StrapWell) && StrapWell.StrapHalfY > 0.0)
	{
		const double Side = ToBoat.GetLocation().Y >= 0.0 ? 1.0 : -1.0;
		// Ahead of the hips (the sailor faces inboard and forward): with the aft foot at the hips' own station the aft leg
		// folded back and splayed its knee out over the deck.
		const double HipX = ToBoat.GetLocation().X / CrewMotionDetail::ToCm;
		const int32 FootL = Ref.FindBoneIndex(TEXT("foot_l")), FootR = Ref.FindBoneIndex(TEXT("foot_r"));
		if (FootL != INDEX_NONE && FootR != INDEX_NONE)
		{
			// The forward target to the foot that is already the more forward of the two.
			const bool bLeftForward = ToBoat.TransformPosition(CS[FootL].GetLocation()).X >= ToBoat.TransformPosition(CS[FootR].GetLocation()).X;
			for (int32 K = 0; K < 2; ++K)
			{
				const bool bForward = (K == 0) == bLeftForward;
				const double FootX = FMath::Clamp(HipX + (bForward ? 0.30 : 0.12), StrapWell.StrapX0 + 0.06, StrapWell.StrapX1 - 0.10);
				const FVector AtM(FootX, Side * (StrapWell.StrapHalfY + 0.05), StrapWell.SoleZ + 0.075);
				// The knee up and a little forward: the stance's own bend had the aft knee folded back beside the tiller's end, the
				// ILCA's extension through that thigh (RigClearance, reaching).
				CrewSolver::ReachArm(Ref, CS, D, K == 0 ? FootL : FootR, ToBoat.InverseTransformPosition(AtM * CrewMotionDetail::ToCm), Carried,
					FVector::ZeroVector, ToBoat.InverseTransformVectorNoScale(FVector(0.3, 0.0, 1.0)));
			}
			CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
			// Then each foot aimed under the webbing: the ball across the centreline, low over the sole (hiked, the legs'
			// reach tipped the toes up through the strap). A turn of the foot about the ankle, taking the ankle-to-ball
			// direction to that one, carried as the foot's rotation from the calf.
			for (int32 K = 0; K < 2; ++K)
			{
				const int32 Foot = K == 0 ? FootL : FootR;
				const int32 Ball = Ref.FindBoneIndex(K == 0 ? TEXT("ball_l") : TEXT("ball_r"));
				const int32 Calf = Ref.GetParentIndex(Foot);
				if (Ball == INDEX_NONE || Calf == INDEX_NONE) continue;
				const FVector AnkleCS = CS[Foot].GetLocation();
				const FVector AnkleM = ToBoat.TransformPosition(AnkleCS) / CrewMotionDetail::ToCm;
				const FVector BallM = ToBoat.TransformPosition(CS[Ball].GetLocation()) / CrewMotionDetail::ToCm;
				const double Len = FVector::Dist(AnkleM, BallM);
				const double Drop = FMath::Clamp(AnkleM.Z - (StrapWell.SoleZ + 0.035), 0.0, 0.9 * Len);
				// (The ball no more than 4 cm ahead of the ankle: where the turned thigh left the toes pointing forward, the forward
				// foot's toes went into the well's forward wall and the foot was lifted onto the deck.)
				const double BallX = FMath::Clamp(BallM.X, AnkleM.X - 0.04, AnkleM.X + 0.04);
				const double Across = FMath::Sqrt(FMath::Max(Len * Len - Drop * Drop - FMath::Square(BallX - AnkleM.X), 0.0));
				const FVector WantM(BallX, AnkleM.Y - Side * Across, AnkleM.Z - Drop);
				const FVector Have = (CS[Ball].GetLocation() - AnkleCS).GetSafeNormal();
				const FVector Want = (ToBoat.InverseTransformPosition(WantM * CrewMotionDetail::ToCm) - AnkleCS).GetSafeNormal();
				if (Have.IsNearlyZero() || Want.IsNearlyZero()) continue;
				// (And the sole down: since the knee is a hinge (docs/crew-elbow/) the thigh turns to put the knee up, and a turn
				// of the ankle-to-ball direction alone left the foot rolled on its side, the heel through the sole.)
				const FVector FootUp = D[Foot].RotateVector(Frame.RotateVector(FVector::UpVector));
				const FVector BoatUp = ToBoat.InverseTransformVectorNoScale(FVector::UpVector);
				const FQuat Turn = FRotationMatrix::MakeFromXZ(Want, BoatUp).ToQuat() * FRotationMatrix::MakeFromXZ(Have, FootUp).ToQuat().Inverse();
				Carried.Add(Ref.GetBoneName(Foot), D[Calf].Inverse() * Turn * D[Foot]);
			}
			CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
			bUnderStrap = true;
		}
	}
	FCrewGround Ground;
	if (Config)
	{
		Ground.Config = Config;
		Ground.HullDepth = HullDepth;
		Ground.ToBoat = ToBoat;
		const ECrewStance St = In.Params.Stance;
		// (And feet under a hiking strap: flat on the sole beneath it, the toes neither through the sole nor up through the
		// webbing.)
		Ground.bSeated = St == ECrewStance::Helm || St == ECrewStance::Cockpit || St == ECrewStance::RailHike || bUnderStrap;
		Ground.bTravelerBridge = In.bTravelerBridge;
		Ground.bFeetDown = St == ECrewStance::Helm || St == ECrewStance::Cockpit;
		Ground.bStanding = St == ECrewStance::Stand;
		Ground.bFlatDeck = In.Params.bFlatDeck;
		CrewSolver::PlantAllFeet(Ref, RestCS, CS, D, Frame, Ground, Carried);
	}
	if (bBrace)
	{
		for (int32 H = 0; H < 2; ++H)
		{
			if (Hands.Mode[H] == FCrewHands::EMode::Reach) continue;
			const int32 Upper = Ref.FindBoneIndex(H == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"));
			if (Upper == INDEX_NONE) continue;
			const FVector Shoulder = CS[Upper].GetLocation();
			double Best = 66.0;
			for (const FVector* Set : { In.Attach.HandholdCoaming, In.Attach.HandholdCabin })
			{
				for (int32 K = 0; K < 2; ++K)
				{
					const FVector At = ToBoat.InverseTransformPosition(Set[K]);
					const double Dist = FVector::Dist(At, Shoulder);
					if (Dist < Best)
					{
						Best = Dist;
						Hands.Mode[H] = FCrewHands::EMode::Reach;
						Hands.Target[H] = At;
						Hands.Grip[H] = 0.95f;
						Hands.Along[H] = ToBoat.InverseTransformVectorNoScale(FVector::ForwardVector); // the rails run fore and aft
					}
				}
			}
		}
	}
	if (CrewSolver::PlaceHands(Ref, RestCS, CS, D, Hands, Carried)) CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
	CrewSolver::ClearFingers(Ref, RestCS, CS, D, Hands, Carried);

	// The head: near world-level whatever the boat does, turned to the gaze (within the neck's range of the chest).
	const int32 Head = Ref.FindBoneIndex(TEXT("head"));
	const int32 Neck = Ref.FindBoneIndex(bRig ? TEXT("neck_01") : TEXT("neck"));
	const int32 Chest = Ref.FindBoneIndex(bRig ? TEXT("spine_05") : TEXT("chest"));
	if (Head != INDEX_NONE && In.bReact)
	{
		const FVector UpCS = ToBoat.InverseTransformVectorNoScale(-In.Motion.Gravity.GetSafeNormal());
		FVector Fwd = ToBoat.InverseTransformVectorNoScale(S.GazeDir);
		// Within the neck's reach of the chest: 75 degrees either way, 35 up or down.
		const FVector ChestFwd = Chest != INDEX_NONE ? D[Chest].RotateVector(Frame.RotateVector(FVector::ForwardVector)) : Frame.RotateVector(FVector::ForwardVector);
		const FVector Horiz = (Fwd - UpCS * FVector::DotProduct(Fwd, UpCS)).GetSafeNormal();
		const FVector ChestH = (ChestFwd - UpCS * FVector::DotProduct(ChestFwd, UpCS)).GetSafeNormal();
		FVector H = Horiz;
		if (!ChestH.IsNearlyZero() && !Horiz.IsNearlyZero())
		{
			const double Yaw = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(ChestH, Horiz), UpCS), FVector::DotProduct(ChestH, Horiz));
			const double Lim = FMath::DegreesToRadians(75.0);
			if (FMath::Abs(Yaw) > Lim) H = FQuat(UpCS, FMath::Sign(Yaw) * Lim).RotateVector(ChestH);
		}
		const double Elev = FMath::Clamp(FMath::Asin(FMath::Clamp(FVector::DotProduct(Fwd, UpCS), -1.0, 1.0)), FMath::DegreesToRadians(-35.0), FMath::DegreesToRadians(35.0));
		Fwd = H * FMath::Cos(Elev) + UpCS * FMath::Sin(Elev);
		// The head's own up stays with the world's up (the eyes level). (Not a partial blend of this rotation: that would mix
		// the gaze's turn into the tilt.)
		// A tenth of the trunk's lean gets through (a head held dead level reads as a gimbal).
		const FVector ChestUp = Chest != INDEX_NONE ? D[Chest].RotateVector(Frame.RotateVector(FVector::UpVector)) : UpCS;
		const FQuat C = Limit(Aim(D[Head], Frame, Fwd, (0.9 * UpCS + 0.1 * ChestUp).GetSafeNormal()), FMath::DegreesToRadians(110.0));
		if (Neck != INDEX_NONE && Neck != Head)
		{
			const FQuat Cn = FQuat::Slerp(FQuat::Identity, C, 0.5f);
			RotateBone(Ref, D, Neck, Cn, Carried);
			// Everything below the neck turned by Cn; the head takes the rest.
			const int32 HP = Ref.GetParentIndex(Head);
			const FQuat DP = Cn * D[HP], DH = Cn * D[Head];
			Carried.Add(Ref.GetBoneName(Head), DP.Inverse() * (C * Cn.Inverse()) * DH);
		}
		else
		{
			RotateBone(Ref, D, Head, C, Carried);
		}
		CrewSolver::Solve(Ref, RestCS, Carried, CS, &D);
		const FVector HeadUp = D[Head].RotateVector(Frame.RotateVector(FVector::UpVector));
		S.Report.HeadTiltDeg = float(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(HeadUp.GetSafeNormal(), UpCS), -1.0, 1.0))));
	}
}

void CrewSolePoints(const FReferenceSkeleton& Ref, const FCrewRig* Rig, const TArray<FTransform>& CS, FVector Out[2][2])
{
	const bool bRig = Rig && Rig->bValid && Rig->RestCS.Num() == Ref.GetNum();
	TArray<FTransform> Rest;
	if (!bRig) CrewSolver::RestPose(Ref, Rest);
	for (int32 S = 0; S < 2; ++S)
	{
		Out[S][0] = Out[S][1] = FVector::ZeroVector;
		CrewSolver::SolePoints(Ref, bRig ? Rig->RestCS : Rest, CS, bRig ? Rig->Frame : FQuat::Identity, S, Out[S]);
	}
}
