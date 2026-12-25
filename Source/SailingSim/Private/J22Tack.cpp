#include "J22Tack.h"
#include "BoatModel.h"

namespace
{
	float Ramp(float T, float A, float B) { return CrewMinJerk((T - A) / (B - A)); }
	float Beat(float T, float A, float Peak, float B) { return Ramp(T,A,Peak) - Ramp(T,Peak,B); }
}

void FJ22Tack::Step(float WindDeg, float TurnDeg, float Dt, float JibForceN)
{
	// Tuned at J/22 scale. Let the arms unload faster than the body takes up a pull.
	const float TargetEffort = JibForceN / (JibForceN + 85.f);
	const float Lag = TargetEffort < JibEffort ? .086f : .17f;
	JibEffort += (TargetEffort-JibEffort) * (1.f-FMath::Exp(-Dt/Lag));
	if (!Side) Side = WindDeg < 0 ? -1 : 1;
	const float Angle = WindDeg * Side;
	// The boom can cross several times in the wind shadow. Prepare on the turn,
	// wait low for the wind to change sides, then finish even if it oscillates.
	if (!bCommitted)
	{
		if (Angle < -1.f && Angle > -85.f) bCommitted = true;
		else
		{
			const bool Turning = Angle < 32.f && TurnDeg * Side > 3.f;
			const float Target = Turning ? (Angle < 14.f ? -.32f : -1.15f) : -2.f;
			Time = FMath::FInterpConstantTo(Time, Target, Dt, 1.f);
			return;
		}
	}
	Time += Dt;
	if (Time >= 4.f)
	{
		Side = -Side;
		bCommitted = false;
		Time = -2.f;
	}
}

void FJ22Tack::Place(const Sailing::FBoatConfig& Boat, int Role, FCrewPlacement& Out) const
{
	// Helm leads, bow ducks toward the cabin, trimmer waits to free the loaded sheet.
	const bool Helm = Role == 2, Trim = Role == 1;
	const float T = Time - (Helm ? 0.f : Trim ? .57f : .26f);
	const float S = Trim ? -Side : Side;
	const double X = Helm ? -2.29 : Trim ? -1.53 : -1.01;
	const double Y = Helm ? .92 : Trim ? .57 : .53;
	const double Z = Helm ? .69 : .56;
	const float Face = Helm ? 28.f : Trim ? 42.f : 68.f;
	const float Rise = Ramp(T,-.94f,-.18f), Sit = Ramp(T,.86f,1.63f);
	const float Across = Ramp(T,-.31f,1.03f);
	const float Stand = Rise - Sit;
	const float Center = Beat(T,-.22f,.34f,.97f);
	const float In = Ramp(T,-1.28f,-.25f) - Ramp(T,.88f,1.74f);
	const float Step = Beat(T,-.18f,.08f,.32f) + Beat(T,.35f,.59f,.88f);
	Out = FCrewPlacement();
	Out.bHelm = Helm;
	Out.Params.Side = T < .36f ? S : -S;
	Out.Params.Stance = T >= -.92f && T < .98f ? ECrewStance::Crossing : Helm ? ECrewStance::Helm : ECrewStance::Cockpit;
	Out.Yaw = -S * Face * (1 - Rise - Sit);
	Out.Pelvis = FVector(X + (Helm ? .055 : -.02)*Center, S*(Y - (Helm ? .21 : .12)*In)*(1 - 2*Across),
		Z + (.685 - Z)*Stand - .084*Center + .021*Step);
	// Start the weight transfer at the hips, a little ahead of the loaded finish.
	if (Trim)
	{
		const float Brace = JibEffort * Beat(Time,1.54f,2.28f,3.52f);
		Out.Pelvis += FVector(-.055, -Side*.044, -.022)*Brace;
		Out.Yaw += Side*8.f*Brace;
	}
	Out.Duck = .37f * Center;
	Out.bScripted = true;
	Out.Tau = T;
	// Keep the helm braced on the sole while seated. Bring the shoes in
	// under the knees before crossing, then open the stance after landing.
	const float Planted = Ramp(T,-.94f,-.36f) - Ramp(T,1.04f,1.66f);
	Out.FootWeight = Helm ? 1.f : Planted;
	for (int K = 0; K < 2; ++K)
	{
		const float Start = K == (S < 0 ? 1 : 0) ? -.25f : .31f;
		const float U = FMath::Clamp((T-Start)/.54f,0.f,1.f);
		const double FootY = (K ? .105 : -.105) + S*(Helm ? .26 : .21)*(1-2*CrewMinJerk(U));
		const double FootX = X + (Helm ? .105 + .095*(1-Planted) : .025) + (K ? -.018 : .018);
		// Do not sample a step edge with the airborne ankle. Interpolate landing heights.
		const double Spread = Helm ? .26 : .21;
		const double From = CrewFloorZ(Boat, FootX, (K ? .105 : -.105) + S*Spread);
		const double To = CrewFloorZ(Boat, FootX, (K ? .105 : -.105) - S*Spread);
		const double Floor = FMath::Lerp(From, To, double(CrewMinJerk(U)));
		const float Lift = FMath::Square(FMath::Sin(UE_PI*U));
		Out.ShoePitch[K] = -12.f*FMath::Sin(2*UE_PI*U)*Lift;
		Out.FootAnchor[K] = FVector(FootX,FootY, FMath::Max(0.,Floor) + .09 + .082*Lift);
	}
	if (Role == 0 && T > -.85f && T < 1.25f)
	{
		Out.bHoldCabin = true;
		Out.HoldSide = S*(1-2*Across) > 0 ? 0 : 1;
		Out.HoldHand = 1-Out.HoldSide;
	}
}

FJ22Tack::FWork FJ22Tack::Trim(const FCrewPlacement& Pose, const FVector Cam[2], const FVector Rest[2]) const
{
	FWork W{};
	const int Old = Side < 0 ? 1 : 0, New = 1-Old;
	const int Working = Side < 0 ? 0 : 1, Lazy = 1-Working;
	const float T = Time;
	const FVector Hip = Pose.Pelvis*100;
	auto At = [&](double X, double Y, double Z) { return Hip + FVector(X, -Side*Y, Z); };
	// Both tails are already inboard. The lazy hand lifts first. Snap up out of
	// the cam, open the loaded hand, then bring it around to catch the new line.
	const float Ready = Ramp(T,-1.85f,-.76f);
	const float Release = Beat(T,-.05f,.39f,.83f);
	const float Reach = Ramp(T,.42f,1.01f);
	const float Pull = Ramp(T,1.02f,1.59f);
	const float Gather = Beat(T,.37f,.95f,1.53f);
	const float Finish = Beat(T,1.72f,2.46f,3.26f);
	const float Drive = JibEffort*Finish;
	const float Haul = Beat(T,1.f,1.55f,2.07f);
	const float Set = Ramp(T,2.46f,3.45f);
	W.Palm[Old] = At(27+11*Ready+8*Release,8+7*Ready,17+7*Ready+19*Release);
	W.Palm[Old] = FMath::Lerp(W.Palm[Old],At(48,-4,12),Reach);
	W.Palm[Old] = FMath::Lerp(W.Palm[Old],At(21,24,19),Pull);
	W.Palm[Old] = FMath::Lerp(W.Palm[Old],At(24,29,14),Set);
	W.Palm[New] = At(24+13*Ready-14*Gather,-29+5*Ready+6*Gather,14+5*Ready+1*Gather);
	W.Palm[New] = FMath::Lerp(W.Palm[New],At(43,-17,15),Ramp(T,1.21f,1.78f));
	W.Palm[New] = FMath::Lerp(W.Palm[New],At(23+5*JibEffort,5,26+3*JibEffort),Finish);
	W.Palm[New] = FMath::Lerp(W.Palm[New],At(27,-8,17),Set);
	W.Curl[Old] -= .73f*(Ramp(T,.29f,.49f)-Ramp(T,.84f,1.06f)) + .63f*Beat(T,2.1f,2.5f,3.14f);
	W.Curl[New] -= .67f*Beat(T,1.06f,1.39f,1.73f);
	W.Tail[Working] = FMath::Lerp(W.Palm[Old], Rest[Working], Ramp(T,.39f,.93f));
	W.Tail[Working] = FMath::Lerp(W.Tail[Working], W.Palm[Old], Ramp(T,2.53f,3.29f));
	const float Take = Ramp(T,.91f,1.08f)-Ramp(T,1.67f,1.85f);
	W.Tail[Lazy] = FMath::Lerp(W.Palm[New],W.Palm[Old],Take);
	W.Axis[Old] = W.Palm[Old]-FMath::Lerp(Cam[Working],Cam[Lazy],Reach-Pull*Set);
	W.Axis[New] = W.Palm[New]-Cam[Lazy];
	// Load follows the hand that actually owns the working part. The other
	// fingers stay loose through recovery, then close before taking strain.
	W.Tension[Old] = JibEffort*((1-Ramp(T,.16f,.43f))*.51f + Haul*.88f);
	W.Tension[New] = JibEffort*(.27f*Gather + Finish + .42f*Set);
	for (int H = 0; H < 2; ++H)
	{
		W.Tension[H] = FMath::Min(1.f,W.Tension[H]);
		W.Curl[H] *= .9f+.2f*W.Tension[H];
	}
	W.Lean = 9*Beat(T,-1.9f,-.62f,.15f) - 5*Gather - (3+8*JibEffort)*Haul + 13*Beat(T,1.29f,1.76f,2.25f) - 3*Finish - 20*Drive;
	W.Twist = Side*(10*Gather - (9+10*JibEffort)*Haul + 6*Finish + 17*Drive);
	W.Look = T < -1.68f || T > 2.53f ? FVector(118,0,205) : T < .19f ? Cam[Working] : Cam[Lazy];
	return W;
}

FJ22Tack::FWork FJ22Tack::Steer(const FCrewPlacement& Pose, FVector Pivot, FVector Block) const
{
	FWork W{};
	const float T = Time;
	const int Old = Side < 0 ? 1 : 0, New = 1-Old;
	const FVector Hip = Pose.Pelvis*100;
	auto At = [&](double X, double Y, double Z) { return Hip + FVector(X, Side*Y, Z); };
	const float Set = Ramp(T,-1.84f,-.55f);
	const float Sweep = Ramp(T,-.48f,.71f);
	const float Change = Ramp(T,.58f,1.39f);
	const float Recover = Ramp(T,1.36f,2.41f);
	const float Trim = Beat(T,2.49f,2.93f,3.68f);
	// Slide the palm along a rigid extension as it swings aft around the hip.
	// Park the sheet at the block so both hands can meet behind the helm.
	const FVector Grip = At(-22+10*Beat(T,-.45f,.38f,1.04f)-4*Beat(T,-1.3f,-.8f,-.25f), -30+6*Set+48*Sweep+6*Recover, 23+4*Set-4*Recover);
	const FVector Shaft = (Grip-Pivot).GetSafeNormal();
	const FVector Pass = Pivot + Shaft*FMath::Clamp(FVector::Distance(Grip,Pivot),16.,83.);
	W.Stick = Pivot + Shaft*90;
	const FVector Sheet = At(32+7*Set-7*Recover-6*Trim, -13+26*Sweep, 24+2*Set-2*Recover+6*Trim);
	const FVector Park = Block+FVector(-12,0,9);
	W.Main = FMath::Lerp(Sheet, Park, Ramp(T,-.3f,.51f)-Ramp(T,2.02f,2.57f));
	W.Palm[New] = FMath::Lerp(Sheet,At(12,33,16),Ramp(T,-.13f,.68f));
	W.Palm[New] = FMath::Lerp(W.Palm[New],Pass-Shaft*(10*(1-Recover)),Change);
	W.Palm[Old] = FMath::Lerp(Pass,At(10,-34,16),Ramp(T,1.41f,1.89f));
	W.Palm[Old] = FMath::Lerp(W.Palm[Old],Sheet,Ramp(T,1.83f,2.38f));
	W.Axis[Old] = FMath::Lerp(Shaft,(Sheet-Block).GetSafeNormal(),Ramp(T,1.55f,2.23f));
	W.Axis[New] = FMath::Lerp((Sheet-Block).GetSafeNormal(),Shaft,Change);
	W.Curl[New] -= .73f*(Ramp(T,-.24f,.13f)-Ramp(T,1.16f,1.4f));
	W.Curl[Old] -= .73f*(Ramp(T,1.39f,1.59f)-Ramp(T,2.09f,2.39f));
	W.Tension[Old] = .23f*W.Curl[Old]+.48f*Trim;
	W.Tension[New] = .23f*W.Curl[New];
	W.Lean = 6*Beat(T,-1.9f,-.85f,-.32f) + 7*Beat(T,.56f,1.39f,2.13f) - 7*Trim;
	W.Twist = Side*(13*Beat(T,-1.65f,-.66f,.2f)-18*Beat(T,.43f,1.26f,1.98f));
	W.Look = FVector(550,Side*(160-370*Ramp(T,-1.86f,-.37f)+210*Recover),130);
	return W;
}

void FJ22Tack::FWork::Apply(FCrewMotionInput& In) const
{
	In.bWork = true;
	In.WorkLean = Lean;
	In.WorkTwist = Twist;
	In.Gaze = Look;
	for (int H = 0; H < 2; ++H)
	{
		In.Hands.Mode[H] = FCrewHands::EMode::Reach;
		In.Hands.Target[H] = In.ToBoat.InverseTransformPosition(Palm[H]);
		In.Hands.Along[H] = In.ToBoat.InverseTransformVectorNoScale(Axis[H].GetSafeNormal());
		In.Hands.Grip[H] = Curl[H];
		In.Tension[H] = Tension[H];
	}
}
