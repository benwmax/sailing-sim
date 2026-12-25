#include "SailCloth.h"
#include "ProceduralMeshComponent.h"
#include "SailingSim.h"
#include "BoatModel.h"
#include "GaleSpray.h"

using namespace Sailing;

ETelltaleState JibTelltaleState(const FSailStripState& St, bool bWindwardFace)
{
	if (bWindwardFace)
	{
		// The windward ribbon lifts when you pinch (angle of attack at or under the luff angle) or the luff bubbles.
		const bool bLifting = St.Flow == ESailFlow::Luffing || St.Flow == ESailFlow::Backed || St.AlphaN < St.LuffAlpha + 3.0 * kDegToRad;
		return bLifting ? ETelltaleState::Lifting : ETelltaleState::Streaming;
	}
	// The leeward ribbon stalls (droops and twirls) when over-sheeted or sailed too low for the trim.
	if (St.Flow == ESailFlow::Stalled) return ETelltaleState::Stalled;
	if (St.Flow == ESailFlow::Luffing || St.Flow == ESailFlow::Backed) return ETelltaleState::Fluttering;
	return ETelltaleState::Streaming;
}

ETelltaleState LeechTelltaleState(const FSailStripState& St)
{
	if (St.Flow == ESailFlow::Stalled) return ETelltaleState::Stalled;   // curls behind the leech
	if (St.Flow == ESailFlow::Luffing || St.Flow == ESailFlow::Backed) return ETelltaleState::Fluttering;
	return ETelltaleState::Streaming;
}

void FSailCloth::Init(const FSailGeometry& InGeo, ESailKind InKind)
{
	bClearCached = false;
	bHeadPoint = false;
	bCorners = false;
	Wrinkles.Reset();
	Geo = InGeo;
	Kind = InKind;
	NumStrips = Geo.NumStrips;
	bStarted = false;
	if (NumStrips <= 0) return;
	ZFoot = Geo.Strips[0].ZBottom;
	ZHead = Geo.Strips[NumStrips - 1].ZTop;
	LuffZ0 = 0.5 * (Geo.Strips[0].ZBottom + Geo.Strips[0].ZTop);
	LuffSlope = NumStrips > 1 ? (Geo.Strips[NumStrips - 1].LuffX - Geo.Strips[0].LuffX) / (0.5 * (Geo.Strips[NumStrips - 1].ZBottom + Geo.Strips[NumStrips - 1].ZTop) - LuffZ0) : 0.0;

	// Planform chord per row: through the strips' mid-heights, out to the foot, and in to a headboard at the top.
	RowChord.SetNum(Rows);
	for (int32 R = 0; R < Rows; ++R)
	{
		const double Z = ZFoot + (ZHead - ZFoot) * R / (Rows - 1);
		double Chord;
		const double ZC0 = 0.5 * (Geo.Strips[0].ZBottom + Geo.Strips[0].ZTop);
		const double ZCN = 0.5 * (Geo.Strips[NumStrips - 1].ZBottom + Geo.Strips[NumStrips - 1].ZTop);
		if (Z <= ZC0 || NumStrips == 1)
		{
			const double Slope = NumStrips > 1 ? (Geo.Strips[1].Chord - Geo.Strips[0].Chord) / (0.5 * (Geo.Strips[1].ZBottom + Geo.Strips[1].ZTop) - ZC0) : 0.0;
			Chord = Geo.Strips[0].Chord + Slope * (Z - ZC0);
		}
		else if (Z >= ZCN)
		{
			// Feedback #20: a spinnaker's head is a point on its swivel (its shoulders are the top strip), as a jib's.
			const double Head = Kind == ESailKind::Main ? 0.14 : 0.04;
			Chord = FMath::Lerp(Geo.Strips[NumStrips - 1].Chord, Head, (Z - ZCN) / FMath::Max(ZHead - ZCN, 1e-3));
		}
		else
		{
			int32 I = 0;
			while (I + 1 < NumStrips && 0.5 * (Geo.Strips[I + 1].ZBottom + Geo.Strips[I + 1].ZTop) < Z) ++I;
			const double Za = 0.5 * (Geo.Strips[I].ZBottom + Geo.Strips[I].ZTop), Zb = 0.5 * (Geo.Strips[I + 1].ZBottom + Geo.Strips[I + 1].ZTop);
			Chord = FMath::Lerp(Geo.Strips[I].Chord, Geo.Strips[I + 1].Chord, (Z - Za) / (Zb - Za));
		}
		RowChord[R] = FMath::Max(Chord, 0.03);
	}

	const int32 N = Rows * Cols;
	Pos.SetNum(N);
	Prev.SetNum(N);
	Target.SetNum(N);
	UVMeters.SetNum(N);
	UVNormal.SetNum(N);
	UVLeech.SetNum(N);
	RowLoad.Init(1.f, Rows);
	RowFootHold.Init(0.f, Rows);
	for (int32 R = 0; R < Rows; ++R)
	{
		const double V = double(R) / (Rows - 1);
		for (int32 C = 0; C < Cols; ++C)
		{
			const double U = double(C) / (Cols - 1);
			UVMeters[Index(R, C)] = FVector2D(U * RowChord[R], V * (ZHead - ZFoot));
			UVNormal[Index(R, C)] = FVector2D(U, V);
			UVLeech[Index(R, C)] = FVector2D((1.0 - U) * RowChord[R], RowChord[0]);
		}
	}
}

void FSailCloth::RowAt(const FSailStripState* Strips, int32 Side, int32 R, FRowShape& Out) const
{
	Out.Z = ZFoot + (ZHead - ZFoot) * R / (Rows - 1);
	Out.LuffX = Geo.Strips[0].LuffX + LuffSlope * (Out.Z - LuffZ0);
	if (bHeadPoint)
	{
		// Over a jib whose head is below this one, the rows under the head end at the jib's head height, so the last
		// panel (to the head) is all above the jib: its luff never cuts back through the jib's top.
		const bool bOverJib = bAheadOf && AheadZTop < HeadZ - 0.1 && AheadZTop > ZFoot + 0.5;
		Out.Z = R == Rows - 1 ? HeadZ : (bOverJib ? (R == Rows - 2 ? AheadZTop : ZFoot + (AheadZTop - ZFoot) * R / (Rows - 2)) : ZFoot + (HeadZ - ZFoot) * R / (Rows - 1));
		Out.LuffX = LuffXAt(Out.Z, R);
	}
	Out.Chord = RowChord[R];
	// Strip state at this height: between the two strips whose mid-heights bracket it.
	int32 A = 0, B = 0;
	double T = 0.0;
	for (int32 I = 0; I < NumStrips; ++I)
	{
		const double Zc = 0.5 * (Geo.Strips[I].ZBottom + Geo.Strips[I].ZTop);
		if (Zc <= Out.Z) A = I;
	}
	B = FMath::Min(A + 1, NumStrips - 1);
	const double Za = 0.5 * (Geo.Strips[A].ZBottom + Geo.Strips[A].ZTop), Zb = 0.5 * (Geo.Strips[B].ZBottom + Geo.Strips[B].ZTop);
	T = B != A ? FMath::Clamp((Out.Z - Za) / (Zb - Za), 0.0, 1.0) : 0.0;
	if (Out.Z < 0.5 * (Geo.Strips[0].ZBottom + Geo.Strips[0].ZTop)) { A = B = 0; T = 0.0; }
	const FSailStripState& SA = Strips[A];
	const FSailStripState& SB = Strips[B];
	Out.Angle = FMath::Lerp(SA.AngleFromCenterline, SB.AngleFromCenterline, T) * Side;
	// docs/sails-1/: a luffing main or jib still has its battens and leech tension (0.15); only a spinnaker goes slack.
	const double LuffLoad = Kind == ESailKind::Spinnaker ? 0.05 : 0.15;
	auto Load = [LuffLoad](const FSailStripState& S)
	{
		switch (S.Flow)
		{
		case ESailFlow::Luffing: return LuffLoad;
		case ESailFlow::Backed: return 0.5;
		case ESailFlow::Stalled: return 0.85;
		default: return 1.0;
		}
	};
	Out.Load = FMath::Lerp(Load(SA), Load(SB), T);
	Out.Camber = FMath::Lerp(SA.Camber, SB.Camber, T);
	// A backed sail bulges to windward.
	if (SA.Flow == ESailFlow::Backed && SB.Flow == ESailFlow::Backed) Out.Camber = -Out.Camber;
}

void FSailCloth::SetHeadPoint(const FVector& HeadCm, const FSailCloth* KeepAheadOf)
{
	if (NumStrips <= 0 || HeadCm.ContainsNaN()) return;
	const double X = HeadCm.X / Sailing::CmPerMeter, Z = HeadCm.Z / Sailing::CmPerMeter;
	// A head below the foot is no head (a bad socket): keep the planform's own.
	if (Z <= ZFoot + 0.5) return;
	bHeadPoint = true;
	HeadX = X;
	HeadZ = Z;
	FootLuffX = Geo.Strips[0].LuffX + LuffSlope * (ZFoot - LuffZ0);
	// The jib's luff as its cloth draws it (its planform's luff line, or its own head point's): a straight line.
	bAheadOf = KeepAheadOf && KeepAheadOf != this && KeepAheadOf->IsValid() && !KeepAheadOf->bAheadOf;
	if (bAheadOf)
	{
		AheadZ0 = KeepAheadOf->FootZ();
		AheadZTop = KeepAheadOf->TopZ();
		AheadX0 = KeepAheadOf->LuffXAt(AheadZ0, 0);
		AheadSlope = (KeepAheadOf->LuffXAt(AheadZTop, Rows - 1) - AheadX0) / FMath::Max(AheadZTop - AheadZ0, 1e-3);
	}
}

double FSailCloth::LuffXAt(double Z, int32 Row) const
{
	if (!bHeadPoint) return Geo.Strips[0].LuffX + LuffSlope * (Z - LuffZ0);
	// Feedback #20: straight from the tack up to the head on its halyard, held ahead of the jib's luff below the jib's head.
	const double V = FMath::Clamp((Z - ZFoot) / FMath::Max(HeadZ - ZFoot, 1e-3), 0.0, 1.0);
	double X = FootLuffX + (HeadX - FootLuffX) * V;
	// (Not the foot's row: the tack stays where the physics puts it, as ComputeCorneredTarget keeps it on the pole. Every
	// boat's tack is well ahead of the jib's luff; Bluebonnet's, high over her bow, is 16 cm ahead, and the hold moved it.)
	if (bAheadOf && Row > 0 && Row < Rows - 1 && Z <= AheadZTop + 1e-6) X = FMath::Max(X, AheadX0 + AheadSlope * (Z - AheadZ0) + kAheadOfJibM);
	return X;
}

FVector SpinnakerHeadCm(const Sailing::FBoatConfig& C, const FVector* MastFrontCm, const FSailCloth* Jib)
{
	// The head's swivel and shackle hang about 8 cm ahead of the halyard's exit (the sail flies forward of the mast).
	constexpr double SwivelCm = 8.0;
	const Sailing::FSailGeometry& S = C.Spinnaker;
	double Z = S.NumStrips > 0 ? S.Strips[S.NumStrips - 1].ZTop : 0.0;
	// Over the jib's head (as its cloth draws it, else the planform's): its luff comes down ahead of the jib's
	// (FSailCloth::SetHeadPoint), not through it.
	if (Jib && Jib->IsValid()) Z = FMath::Max(Z, Jib->TopZ() + 0.2);
	else if (C.HasJib()) Z = FMath::Max(Z, C.Jib.Strips[C.Jib.NumStrips - 1].ZTop + 0.2);
	Z = FMath::Min(Z, C.MastheadZ - 0.1);
	// J-Class 14: a head the planform puts behind the config's mast front is where a raked mast's build hoists it (Bluebonnet's
	// mast rakes 1.5 deg, 1.2 m aft at the truck: physics.py takes her head from the build, 0.25 m forward of the masthead
	// crane's tip and 0.9 m under it, x 2.435 at 46.56 m). The config's front (x 3.19, at the deck) had put it 0.9 m ahead of
	// the crane and 1.2 m ahead of the mast there; a socket low on the mast can't say where the masthead is. Every other
	// boat's planform head is metres ahead of its mast (the physics' luff), so they keep the halyard point below.
	if (S.NumStrips > 1)
	{
		const double PlanHeadX = S.Strips[S.NumStrips - 1].LuffX + 0.5 * (S.Strips[S.NumStrips - 1].LuffX - S.Strips[S.NumStrips - 2].LuffX);
		if (PlanHeadX < C.MastX + 0.5 * C.MastDiameter) return FVector(PlanHeadX * Sailing::CmPerMeter, 0.0, Z * Sailing::CmPerMeter);
	}
	// The model's socket, when it is forward of the config's mast front (a bent mast); never inside the mast (the maxi's
	// Hounds is near her mast's centre line, the J/22 hero's 2 cm behind the config's front).
	const double ConfigFront = (C.MastX + 0.5 * C.MastDiameter) * Sailing::CmPerMeter;
	const double X = MastFrontCm && !MastFrontCm->ContainsNaN() ? FMath::Max(MastFrontCm->X, ConfigFront) : ConfigFront;
	return FVector(X + SwivelCm, 0.0, Z * Sailing::CmPerMeter);
}

FSpinnakerRig SpinnakerRigCm(const Sailing::FBoatConfig& C, int32 Side, double ApparentWindAngle, double SheetEase, double FootChordM, const FVector* MastFrontCm)
{
	using namespace SpinnakerRigLimits;
	FSpinnakerRig R;
	if (!C.HasSpinnaker() || C.bAsymmetricSpinnaker || C.Hulls.empty() || !FMath::IsFinite(ApparentWindAngle)) return R;
	const Sailing::FHullShape& H = C.Hulls[0];
	const double Sd = Side >= 0 ? 1.0 : -1.0;   // the sail's side: the clew's; the pole goes to the other
	// A sail's luff x at its foot (BuildSail lays the strips' luffs at their mid-heights).
	auto FootLuffX = [](const Sailing::FSailGeometry& G) { return G.NumStrips > 1 ? G.Strips[0].LuffX - 0.5 * (G.Strips[1].LuffX - G.Strips[0].LuffX) : G.Strips[0].LuffX; };
	// The mast's front where the model draws it (QA on #728: the hero J/22's is 2 cm behind the config's, and the pole's end
	// floated off it), else the config's.
	const double MastFront = MastFrontCm && !MastFrontCm->ContainsNaN() && MastFrontCm->X > C.MastX * Sailing::CmPerMeter
		? MastFrontCm->X / Sailing::CmPerMeter : C.MastX + 0.5 * C.MastDiameter;
	// The pole is the J long: the forestay's tack (the jib's) to the mast's front.
	const double J = FMath::Clamp((C.HasJib() ? FootLuffX(C.Jib) : FootLuffX(C.Spinnaker)) - MastFront, 0.5, 20.0);   // (Bluebonnet's J is 15.2 m)
	const double PoleDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Abs(ApparentWindAngle)) - 90.0, PoleMinDeg, PoleMaxDeg);
	const double Pole = FMath::DegreesToRadians(PoleDeg);
	const double PoleZ = FMath::Max(C.Spinnaker.Strips[0].ZBottom, H.SheerHeight(C.MastX) + PoleOverSheerM);
	const FVector Heel(MastFront + 0.03, 0.0, PoleZ);
	const FVector Tack = Heel + FVector(J * FMath::Cos(Pole), -Sd * J * FMath::Sin(Pole), 0.0);
	// The foot: across the bow squared back, back toward the shrouds on a reach; eased, the clew goes forward.
	const double Foot = FMath::Clamp(FootChordM > 0.0 ? FMath::Min(FootChordM, FootPerJ * J) : FootPerJ * J, 0.5 * J, FootPerJ * J);
	const double Squared = (PoleDeg - PoleMinDeg) / (PoleMaxDeg - PoleMinDeg);
	double FootDeg = FMath::Lerp(FootReachDeg, FootRunDeg, Squared) - (FMath::Clamp(SheetEase, 0.0, 1.0) - 0.5) * 2.0 * FootEaseDeg;
	FVector Clew = Tack + FVector(Foot * FMath::Cos(FMath::DegreesToRadians(FootDeg)), Sd * Foot * FMath::Sin(FMath::DegreesToRadians(FootDeg)), -ClewUnderTackM);
	// Held by the sheet: no further than ClewOutboardM outside the rail, ahead of the mainsail (ClewAheadOfMastM forward of
	// the mast) and not past the bow. The corners then come closer than the foot is long: the cloth bellies out between them
	// (FSailCloth::SetCorners), as a spinnaker's foot does.
	Clew.Y = H.CenterY + Sd * FMath::Min(Sd * (Clew.Y - H.CenterY), H.MaxHalfBeam + ClewOutboardM);
	Clew.X = FMath::Clamp(Clew.X, C.MastX + ClewAheadOfMastM, H.BowX);
	// The gear (build_j22_hero.py's spinnaker gear): the twing block on the side deck 0.45 m aft of the mast, the quarter
	// blocks 0.3 m in from the transom, the cleats beside the cockpit a quarter of her length forward of the stern.
	auto OnDeck = [&H](double X, double InM, double Y, double UpM) { return FVector(X, Y * (H.DeckHalfBeam(X) - InM) + H.CenterY, H.SheerHeight(X) + UpM); };
	const double TwingX = C.MastX - 0.45, QuarterX = H.SternX + 0.30, CleatX = H.SternX + 0.24 * (H.BowX - H.SternX);
	R.GuyBlock = OnDeck(TwingX, 0.16, -Sd, 0.04);
	R.GuyAft = OnDeck(QuarterX, 0.13, -Sd, 0.04);   // the guy is the windward sheet: through its quarter block too
	R.GuyCleat = OnDeck(CleatX, 0.12, -Sd, 0.06);
	R.SheetBlock = OnDeck(QuarterX, 0.13, Sd, 0.04);
	R.SheetCleat = OnDeck(CleatX, 0.12, Sd, 0.06);
	const double Cm = Sailing::CmPerMeter;
	R.GuyBlock *= Cm; R.GuyAft *= Cm; R.GuyCleat *= Cm; R.SheetBlock *= Cm; R.SheetCleat *= Cm;
	R.PoleHeel = Heel * Cm;
	R.Tack = Tack * Cm;
	R.Clew = Clew * Cm;
	R.PoleDeg = PoleDeg;
	R.bValid = true;
	return R;
}

bool JibHeadCm(const Sailing::FBoatConfig& C, const FVector& HoundsCm, FVector& OutHeadCm)
{
	if (!C.HasJib() || HoundsCm.ContainsNaN()) return false;
	// The head shackle between the sail's head and the wire's end; the head 4 cm ahead of the tang (the model mast's face),
	// so its 4 cm head (FSailCloth::Init's head chord) stays out of the mast. Only ever lowers the head: a forestay at or
	// over the jib's head (the fleet models' Hounds, 5 cm over it, or a masthead rig's) keeps the planform's, so the
	// spinnaker's head above it (SpinnakerHeadCm) keeps its room under the masthead.
	constexpr double ShackleCm = 5.0, AheadCm = 4.0, LowerM = 0.02, NearM = 0.6;
	const double JibTopM = C.Jib.Strips[C.Jib.NumStrips - 1].ZTop;
	const double HeadZM = (HoundsCm.Z - ShackleCm) / Sailing::CmPerMeter;
	if (HeadZM > JibTopM - LowerM || HeadZM < JibTopM - NearM) return false;
	// A socket inside the mast (behind its centre line) puts the head on the config's mast front instead.
	const double X = HoundsCm.X >= C.MastX * Sailing::CmPerMeter ? HoundsCm.X : (C.MastX + 0.5 * C.MastDiameter) * Sailing::CmPerMeter;
	OutHeadCm = FVector(X + AheadCm, 0.0, HoundsCm.Z - ShackleCm);
	return true;
}

void FSailCloth::SetCorners(const FVector& TackCm, const FVector& ClewCm)
{
	if (Kind != ESailKind::Spinnaker || NumStrips <= 0 || TackCm.ContainsNaN() || ClewCm.ContainsNaN()) return;
	const FVector Tack = TackCm / Sailing::CmPerMeter, Clew = ClewCm / Sailing::CmPerMeter;
	// A tack and clew on top of each other, or not under the head, are no corners: keep the physics' foot.
	if (FVector::Dist2D(Tack, Clew) < 0.3 || FMath::Max(Tack.Z, Clew.Z) > TopZ() - 1.0) { bCorners = false; return; }
	bCorners = true;
	CornerTack = Tack;
	CornerClew = Clew;
}

void FSailCloth::ComputeCorneredTarget(const FSailStripState* Strips, int32 Side, TArray<FVector>& Out) const
{
	// Feedback #25 (SetCorners): the luff from the tack up to the head, the leech from the clew up to it.
	const FVector Head = bHeadPoint ? FVector(HeadX, 0.0, HeadZ) : FVector(Geo.Strips[0].LuffX + LuffSlope * (ZHead - LuffZ0), 0.0, ZHead);
	const double Z0 = CornerTack.Z, Top = Head.Z;
	// Over a jib whose head is below this one, as RowAt: the second row from the top at the jib's head height.
	const bool bOverJib = bAheadOf && AheadZTop < Top - 0.1 && AheadZTop > Z0 + 0.5;
	FVector2D FootDir(CornerClew.X - CornerTack.X, CornerClew.Y - CornerTack.Y);
	FootDir = FootDir.GetSafeNormal();
	const double Height = FMath::Max(Top - Z0, 0.5);
	for (int32 R = 0; R < Rows; ++R)
	{
		FRowShape Row;
		RowAt(Strips, Side, R, Row);   // camber and flow (its angle and planform are the physics' and go unused here)
		const double Z = R == Rows - 1 ? Top : bOverJib ? Z0 + (AheadZTop - Z0) * R / (Rows - 2) : Z0 + (Top - Z0) * R / (Rows - 1);
		const double V = FMath::Clamp((Z - Z0) / Height, 0.0, 1.0);
		FVector Luff = FMath::Lerp(CornerTack, Head, V);
		Luff.Z = Z;
		// Near the centreline, under the jib's head, the luff is held ahead of the jib's as SetHeadPoint holds it; out on the
		// pole it is clear of the jib already (the tack stays on the pole's end).
		if (bAheadOf && R > 0 && R < Rows - 1 && Z <= AheadZTop + 1e-6)
		{
			const double Clear = AheadX0 + AheadSlope * (Z - AheadZ0) + kAheadOfJibM;
			const double Near = FMath::Clamp(1.0 - FMath::Abs(Luff.Y) / kJibNearM, 0.0, 1.0);
			Luff.X = FMath::Lerp(Luff.X, FMath::Max(Luff.X, Clear), Near);
		}
		FVector Leech = FMath::Lerp(CornerClew, Head, V);
		FVector2D Flat(Leech.X - Luff.X, Leech.Y - Luff.Y);
		double RowSpan = Flat.Size();
		const FVector2D Dir = RowSpan > 1e-3 ? Flat / RowSpan : FootDir;
		if (RowSpan < 0.04)
		{
			// The head: a point, as the planform's (FSailCloth::Init's 4 cm head).
			Leech = Luff + FVector(Dir.X, Dir.Y, 0.0) * 0.04;
			RowSpan = 0.04;
		}
		const FVector Chord(Dir.X, Dir.Y, 0.0);
		const FVector Leeward = FVector(Chord.Y, -Chord.X, 0.0) * double(Side);
		// The row's cloth (the planform's girth at this height) spread between shorter corners bellies out: a parabola of
		// span S and depth d is S + 8 d^2 / (3 S) long.
		const double Girth = RowChord[R];
		const double Belly = Girth > RowSpan ? FMath::Sqrt(3.0 * RowSpan * (Girth - RowSpan) / 8.0) : 0.0;
		const double Sign = Row.Camber < 0.0 ? -1.0 : 1.0;   // backed: to windward (RowAt)
		double Depths[Cols];
		for (int32 C = 0; C < Cols; ++C)
		{
			const double U = double(C) / (Cols - 1);
			const double Shape = 4.0 * U * (1.0 - U);
			// The physics' section (as ComputeTarget's spinnaker: fuller than a jib's), or the cloth's belly if that is deeper,
			// and the dome top to bottom; never deeper than 0.4 of the row's span.
			const double Section = 1.5 * FMath::Abs(Row.Camber) * RowSpan * Shape * (1.0 + 0.3 * (1.0 - 2.0 * U));
			const double Depth = FMath::Max(Section, Belly * Shape)
				+ 0.09 * Height * FMath::Sin(PI * FMath::Min(V * 1.15, 1.0)) * FMath::Sqrt(FMath::Max(FMath::Sin(PI * U), 0.0));
			Depths[C] = Sign * FMath::Min(Depth, 0.4 * RowSpan);
		}
		// QA on #728: squared back on a dead run both corners are aft of the forestay, and the foot (the rows under the jib's
		// head) crossed the centreline behind it, through the forestay and the jib's tack. A row whose cloth crosses near the
		// centreline (its middle, not the luff column, which is held above) goes out further downwind until it passes
		// kAheadOfJibM ahead of the jib's luff there, as the foot of a set spinnaker flies ahead of the forestay.
		if (bAheadOf && Sign > 0.0 && Z <= AheadZTop + 1e-6 && Leeward.X > 0.2)
		{
			double Extra = 0.0;
			for (int32 C = 1; C < Cols - 1; ++C)
			{
				const double U = double(C) / (Cols - 1);
				const double Shape = 4.0 * U * (1.0 - U);
				const FVector P = FMath::Lerp(Luff, Leech, U) + Leeward * Depths[C];
				if (Shape < 0.3 || FMath::Abs(P.Y) > kJibNearM) continue;
				const double Clear = AheadX0 + AheadSlope * (P.Z - AheadZ0) + kAheadOfJibM;
				if (P.X < Clear) Extra = FMath::Max(Extra, (Clear - P.X) / (Leeward.X * Shape));
			}
			Extra = FMath::Min(Extra, 0.5 * RowSpan);
			for (int32 C = 0; C < Cols; ++C)
			{
				const double U = double(C) / (Cols - 1);
				Depths[C] += Extra * 4.0 * U * (1.0 - U);
			}
		}
		for (int32 C = 0; C < Cols; ++C)
		{
			const FVector P = FMath::Lerp(Luff, Leech, double(C) / (Cols - 1)) + Leeward * Depths[C];
			Out[Index(R, C)] = P * Sailing::CmPerMeter;
		}
	}
}

double FSailCloth::FootHoldAt(double Z) const
{
	if (!bFootOnBoom || Kind != ESailKind::Main) return 0.0;
	const double T = FMath::Clamp((Z - ZFoot) / FootShelfM(), 0.0, 1.0);
	return 1.0 - T * T * (3.0 - 2.0 * T);
}

void FSailCloth::ComputeTarget(const FSailStripState* Strips, int32 Side, TArray<FVector>& Out) const
{
	Out.SetNum(Rows * Cols);
	if (Kind == ESailKind::Spinnaker && bCorners)
	{
		ComputeCorneredTarget(Strips, Side, Out);
		return;
	}
	for (int32 R = 0; R < Rows; ++R)
	{
		FRowShape Row;
		RowAt(Strips, Side, R, Row);
		// docs/main-foot/: a foot in the boom's groove lies straight along the boom (the strips' foot angle: the bottom
		// strip's less its twist), and the draft and twist come back over the shelf above it.
		const double Hold = FootHoldAt(Row.Z);
		if (Hold > 0.0)
		{
			const double BoomAngle = Strips[0].AngleFromCenterline * Side - Strips[0].TwistFromFoot;
			Row.Angle = FMath::Lerp(Row.Angle, BoomAngle, Hold);
			Row.Camber *= 1.0 - Hold;
		}
		const Vec3 Chord = SailChordDir(Row.Angle, Side);
		const Vec3 Leeward = Vec3(Chord.Y, -Chord.X, 0.0) * Side;
		for (int32 C = 0; C < Cols; ++C)
		{
			const double U = double(C) / (Cols - 1);
			// A sail's section: deepest a little forward of mid-chord (about 42%).
			double Depth = 4.0 * Row.Camber * Row.Chord * U * (1.0 - U) * (1.0 + 0.3 * (1.0 - 2.0 * U));
			if (Kind == ESailKind::Spinnaker)
			{
				// A symmetric spinnaker is a dome, not a deep jib: fuller in section, and curved top to bottom as well
				// (both edges curl in toward the head and the clews).
				const double V = double(R) / (Rows - 1);
				Depth = 1.5 * Depth + 0.09 * Span() * FMath::Sin(PI * FMath::Min(V * 1.15, 1.0)) * FMath::Sqrt(FMath::Max(FMath::Sin(PI * U), 0.0));
			}
			const Vec3 P = Vec3(Row.LuffX, 0.0, Row.Z) + Chord * (U * Row.Chord) + Leeward * Depth;
			Out[Index(R, C)] = FVector(P.X, P.Y, P.Z) * Sailing::CmPerMeter;
		}
	}
}

void FSailCloth::Step(const FSailStripState* Strips, int32 Side, const FSailClothDrive& Drive)
{
	if (!IsValid()) return;
	ComputeTarget(Strips, Side, Target);
	// docs/sails-1/: a row's tension follows its strip's flow over 0.4 s, not in a frame. In a seaway the masthead's
	// apparent wind swings with every roll, the upper strips flicker between drawing and luffing, and a stiffness that
	// jumped with them threw the head of the main into jagged folds.
	const float Ease = bStarted && Drive.bSimulate ? 1.f - FMath::Exp(-Drive.DeltaSeconds / 0.4f) : 1.f;
	float LoadSum = 0.f;
	for (int32 R = 0; R < Rows; ++R)
	{
		FRowShape Row;
		RowAt(Strips, Side, R, Row);
		RowLoad[R] = FMath::Lerp(RowLoad[R], float(Row.Load), Ease);
		RowFootHold[R] = float(FootHoldAt(Row.Z));
		LoadSum += RowLoad[R];
	}
	MeanLoad = LoadSum / Rows;

	// (The luff's wrinkles from a soft halyard were a sine on this grid's target: at 20-33 cm a cell their 22 cm waves
	// aliased. They are FSailWrinkles now, on the render grid.)

	// The wires: the shape the cloth follows keeps clear of them too (the cloth itself is held clear after every substep).
	KeepClearTarget(bStarted ? Drive.DeltaSeconds : 10.f);

	// Leech flutter at speed (docs/sail-clear-cache/: after the clearance, so the kept clearance holds while the leech
	// shivers; the leech is the cloth furthest from the wires): a shiver of the last tenth of a drawing sail, a wave running up the leech, as a movement of
	// the target the cloth follows. docs/sails-1/: it was a push on the cloth at 11 Hz with neighbouring rows nearly
	// opposite, near the drawing rows' own ringing (their spring rings at about 6 Hz), so it built up into a row-by-row
	// zigzag along the leech: the dark leech creases.
	const float FlutterWind = FMath::Clamp((Drive.ApparentWindKnots - 10.f) / 10.f, 0.f, 1.f);
	if (Kind != ESailKind::Spinnaker && FlutterWind > 0.f)
	{
		TArray<FVector> N;
		NormalsOf(Target, N);
		for (int32 R = 1; R < Rows - 1; ++R)
		{
			const float Amp = 1.5f * FlutterWind * RowLoad[R] * (1.f - RowFootHold[R]);   // cm at the leech (not where the boom holds it)
			for (int32 C = Cols - 3; C < Cols; ++C)
			{
				const float U = float(C) / (Cols - 1);
				Target[Index(R, C)] += N[Index(R, C)] * (Amp * FMath::Clamp((U - 0.86f) / 0.14f, 0.f, 1.f) * FMath::Sin(2.f * PI * 9.f * Drive.Time - R * 0.5f));
			}
		}
	}

	// A cloth that has run away from its target (a bad frame's strips, a non-finite vertex) starts again from it. On the
	// water (capsize water) only a non-finite vertex counts: cloth floating on the surface can lie far from a target that
	// goes under it.
	const bool bWater = Drive.bSimulate && bool(Drive.WaterDepthCm);
	bool bRunaway = Pos.Num() != Target.Num();
	for (int32 I = 0; I < Pos.Num() && !bRunaway; ++I)
	{
		bRunaway = !Pos[I].ContainsNaN() ? !bWater && FVector::DistSquared(Pos[I], Target[I]) > FMath::Square(kRunawayCm) : true;
	}
	if (!Drive.bSimulate || !bStarted || bRunaway)
	{
		Pos = Target;
		Prev = Target;
		bStarted = true;
		KeepClear(Pos);
		Prev = Pos;
		if (!Drive.bSimulate) return;
	}

	// Capsize water: the surface over each vertex, once a frame (along the world's up in this frame; the substeps move the
	// cloth a few centimetres, over which the sea's surface is flat enough).
	const FVector Up = Drive.UpBody.GetSafeNormal();
	if (bWater)
	{
		Surface.SetNumUninitialized(Pos.Num());
		for (int32 I = 0; I < Pos.Num(); ++I) Surface[I] = Drive.WaterDepthCm(Pos[I]) + float(FVector::DotProduct(Pos[I], Up));
	}
	auto DepthAt = [&](int32 I) { return Surface[I] - float(FVector::DotProduct(Pos[I], Up)); };

	// Position-based cloth at a fixed 60 Hz (up to three substeps a frame).
	const float H = 1.f / 60.f;
	Accumulator = FMath::Min(Accumulator + Drive.DeltaSeconds, 3.f * H);
	TArray<FVector> Normals;
	Normals.SetNum(Pos.Num());
	while (Accumulator >= H)
	{
		Accumulator -= H;
		ComputeNormals(Normals);
		const float T = Drive.Time - Accumulator;
		const SailingGaleSpray::FFlog Flog = SailingGaleSpray::FlogFor(Drive.ApparentWindKnots, Drive.bGaleFlog);
		// (This substep's beat, then the phase moved on; off, it follows the old beat's clock, so turning it on doesn't jump the
		// cloth. Wrapped to keep the float precise.)
		if (!Drive.bGaleFlog) FlogPhase = FMath::Fmod(2.f * PI * 4.f * T, 2.f * PI);
		const float FlogBeat = FlogPhase;
		if (Drive.bGaleFlog) FlogPhase = FMath::Fmod(FlogPhase + 2.f * PI * Flog.Hz * H, 2.f * PI);
		for (int32 R = 0; R < Rows; ++R)
		{
			const float Load = RowLoad[R];
			// Drawing rows hold their shape; slack rows follow it only loosely and flog in the wind. The last rows under the
			// head (the headboard and the panels a few centimetres wide below it) hold theirs: docs/sails-1/, their panels
			// were near degenerate and flipped their normals as they flogged.
			const float HeadHold = FMath::Clamp(float(R - (Rows - 4)) / 3.f, 0.f, 1.f);
			// (docs/main-foot/: and the rows a boom-held foot holds, as the head's.)
			const float FootHold = RowFootHold[R];
			const float Stiff = FMath::Max(FMath::Lerp(0.04f, 0.45f, Load * Load), 0.45f * FMath::Max(HeadHold, FootHold));
			// A narrow row flogs less than a wide one (its cloth is short and held at both ends).
			const float Width = float(FMath::Clamp(RowChord[R] / FMath::Max(RowChord[0], 0.1), 0.15, 1.0));
			for (int32 C = 0; C < Cols; ++C)
			{
				const int32 I = Index(R, C);
				const bool bPinned = C == 0 || (Kind == ESailKind::Main && R == 0) || (Kind == ESailKind::Jib && R == 0 && C == Cols - 1)
					|| (Kind == ESailKind::Spinnaker && (R == 0 && (C == 0 || C == Cols - 1))) || (R == Rows - 1 && C == 0);
				if (bPinned)
				{
					Pos[I] = Prev[I] = Target[I];
					continue;
				}
				const float U = float(C) / (Cols - 1);
				// Capsize water: cloth at or under the surface is held by the water (slow, loosely shaped, no flogging).
				const bool bWet = bWater && DepthAt(I) > -5.f;
				const FVector Velocity = (Pos[I] - Prev[I]) * (bWet ? 0.6f : 0.94f);
				Prev[I] = Pos[I];
				FVector Next = Pos[I] + Velocity + (Target[I] - Pos[I]) * (bWet ? 0.1f * Stiff : Stiff);
				// Flogging: a wave running aft along a slack panel at 3-5 Hz, stronger in more wind. (docs/gale-spray/: at sea past
				// 24 kn of apparent wind, harder at the same beat by SailingGaleSpray::FlogFor, on a phase carried between substeps.)
				const float Slack = bWet ? 0.f : (1.f - Load) * Width * (1.f - HeadHold) * (1.f - FootHold);
				const float Wind = Flog.Amp;
				const float Beat = Drive.bGaleFlog ? FlogBeat : 2.f * PI * 4.f * T;
				Next += Normals[I] * (Slack * Wind * 1.4f * FMath::Sin(Beat - U * 9.f + R * 0.25f) * FMath::Sqrt(U + 0.05f));
				// A slack spinnaker sags as it collapses.
				if (Kind == ESailKind::Spinnaker) Next += Drive.GravityBody * (Slack * 0.35f);
				Pos[I] = Next;
			}
		}
		// Keep the cloth's panel lengths (edge constraints, rest lengths from the target), and resist sharp folds:
		// docs/sails-1/: the cloth had only the neighbours' lengths, so nothing stopped it creasing at every vertex; a
		// weaker constraint between every other vertex (a bending stiffness) rounds a fold over a few panels, as
		// sailcloth does.
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			// Capsize water: cloth that reached the water lies on it, losing its downward speed into the water. Each pass
			// before the panels, so the panels have the last word: from a luff (on its spar) that is under, the cloth comes
			// up to the surface over a few panels instead of stretching. Not the luff, the main's foot (on the boom) or the
			// corners the sheets hold (the rig lines end at them).
			if (bWater)
			{
				for (int32 R = 0; R < Rows; ++R)
				{
					for (int32 C = 1; C < Cols; ++C)
					{
						if (Kind == ESailKind::Main && R == 0) continue;
						if (R == 0 && C == Cols - 1 && Kind != ESailKind::Main) continue;
						const int32 I = Index(R, C);
						const float D = DepthAt(I);
						if (D <= kFloatCm || D > kFloatReachCm) continue;
						// Cloth held by the rig can't float: the water lifts it fully only kFloatFreeCm (in the sail's own
						// shape) from the luff and the sheeted clew, so the head of a jib on a forestay that is under stays
						// under with it, as does the cloth at a clew the sheet holds down.
						float FreeShare = FMath::Clamp(float(FVector::Dist(Target[I], Target[Index(R, 0)])) / kFloatFreeCm, 0.f, 1.f);
						if (Kind != ESailKind::Main)
						{
							FreeShare = FMath::Min(FreeShare, FMath::Clamp(float(FVector::Dist(Target[I], Target[Index(0, Cols - 1)])) / kFloatFreeCm, 0.f, 1.f));
						}
						const FVector Lift = Up * ((D - kFloatCm) * FreeShare);
						// (Prev moves with it: the lift is the water's push, not a speed the cloth carries on with.)
						Pos[I] += Lift;
						Prev[I] += Lift;
						FVector V = Pos[I] - Prev[I];
						V -= Up * FMath::Min(float(FVector::DotProduct(V, Up)), 0.f);
						Prev[I] = Pos[I] - V;
					}
				}
			}
			auto Edge = [&](int32 A, int32 B, float K)
			{
				const float Rest = FVector::Dist(Target[A], Target[B]);
				FVector D = Pos[B] - Pos[A];
				const float Len = D.Size();
				if (Len < 1e-3f) return;
				const FVector Corr = D * (0.5f * K * (Len - Rest) / Len);
				const bool bA = (A % Cols) == 0, bB = (B % Cols) == 0;
				if (!bA) Pos[A] += bB ? Corr * 2.f : Corr;
				if (!bB) Pos[B] -= bA ? Corr * 2.f : Corr;
			};
			for (int32 R = 0; R < Rows; ++R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					if (C + 1 < Cols) Edge(Index(R, C), Index(R, C + 1), 1.f);
					if (R + 1 < Rows) Edge(Index(R, C), Index(R + 1, C), 1.f);
					if (C + 2 < Cols) Edge(Index(R, C), Index(R, C + 2), 0.3f);
					if (R + 2 < Rows) Edge(Index(R, C), Index(R + 2, C), 0.3f);
				}
			}
		}
		// The wires come last: the cloth rests against them however the shape and the panels pull.
		const TArray<FVector> Before = Pos;
		KeepClear(Pos);
		for (int32 I = 0; I < Pos.Num(); ++I) Prev[I] += Pos[I] - Before[I]; // pressed onto the wire, not thrown off it
	}
}

void FSailCloth::NormalsOf(const TArray<FVector>& P, TArray<FVector>& Out)
{
	Out.SetNum(P.Num());
	for (int32 R = 0; R < Rows; ++R)
	{
		for (int32 C = 0; C < Cols; ++C)
		{
			const FVector DU = P[Index(R, FMath::Min(C + 1, Cols - 1))] - P[Index(R, FMath::Max(C - 1, 0))];
			const FVector DV = P[Index(FMath::Min(R + 1, Rows - 1), C)] - P[Index(FMath::Max(R - 1, 0), C)];
			Out[Index(R, C)] = FVector::CrossProduct(DU, DV).GetSafeNormal();
		}
	}
}

void FSailCloth::ComputeTangents(TArray<FProcMeshTangent>& Out) const
{
	Out.SetNum(Pos.Num());
	for (int32 R = 0; R < Rows; ++R)
	{
		for (int32 C = 0; C < Cols; ++C)
		{
			const FVector DU = Pos[Index(R, FMath::Min(C + 1, Cols - 1))] - Pos[Index(R, FMath::Max(C - 1, 0))];
			Out[Index(R, C)] = FProcMeshTangent(DU.GetSafeNormal(), false);
		}
	}
}

void FSailCloth::Triangles(TArray<int32>& Out) const
{
	Out.Reset();
	for (int32 R = 0; R < Rows - 1; ++R)
	{
		for (int32 C = 0; C < Cols - 1; ++C)
		{
			const int32 A = Index(R, C), B = Index(R, C + 1), D = Index(R + 1, C), E = Index(R + 1, C + 1);
			Out.Append({ A, D, B, B, D, E });
		}
	}
}

FVector FSailCloth::PointAt(float U, float V) const
{
	const float Fc = FMath::Clamp(U, 0.f, 1.f) * (Cols - 1), Fr = FMath::Clamp(V, 0.f, 1.f) * (Rows - 1);
	const int32 C0 = FMath::Min(int32(Fc), Cols - 2), R0 = FMath::Min(int32(Fr), Rows - 2);
	const float Tc = Fc - C0, Tr = Fr - R0;
	const FVector A = FMath::Lerp(Pos[Index(R0, C0)], Pos[Index(R0, C0 + 1)], Tc);
	const FVector B = FMath::Lerp(Pos[Index(R0 + 1, C0)], Pos[Index(R0 + 1, C0 + 1)], Tc);
	return FMath::Lerp(A, B, Tr);
}

FVector FSailCloth::ChordTangentAt(float U, float V) const
{
	return (PointAt(FMath::Min(U + 0.05f, 1.f), V) - PointAt(FMath::Max(U - 0.05f, 0.f), V)).GetSafeNormal();
}

FVector FSailCloth::NormalAt(float U, float V) const
{
	const FVector DU = ChordTangentAt(U, V);
	const FVector DV = (PointAt(U, FMath::Min(V + 0.05f, 1.f)) - PointAt(U, FMath::Max(V - 0.05f, 0.f))).GetSafeNormal();
	return FVector::CrossProduct(DU, DV).GetSafeNormal();
}

void FSailCloth::SetObstacles(const TArray<FSailObstacle>& In)
{
	// (The pawn hands the same wires every frame: only a change forgets the kept clearance.)
	bool bSame = In.Num() == Obstacles.Num();
	for (int32 I = 0; I < In.Num() && bSame; ++I)
	{
		bSame = In[I].A.Equals(Obstacles[I].A, 0.1) && In[I].B.Equals(Obstacles[I].B, 0.1) && In[I].RadiusCm == Obstacles[I].RadiusCm
			&& In[I].FreeA == Obstacles[I].FreeA && In[I].FreeB == Obstacles[I].FreeB;
	}
	if (bSame) return;
	Obstacles = In;
	bClearCached = false;
}

void FSailCloth::KeepClearTarget(float Dt)
{
	constexpr float ReuseCm = 1.f;
	constexpr float kClearMaxAge = 0.25f;
	ClearAge += Dt;
	if (bClearCached && !bClearEasing && ClearAge < kClearMaxAge && ClearFrom.Num() == Target.Num())
	{
		bool bNear = true;
		for (int32 I = 0; I < Target.Num() && bNear; ++I) bNear = FVector::DistSquared(Target[I], ClearFrom[I]) <= ReuseCm * ReuseCm;
		if (bNear)
		{
			for (int32 I = 0; I < Target.Num(); ++I) Target[I] += ClearOffset[I];
			FootTurn = ClearFootTurn;
			++ClearReuses;
			return;
		}
	}
	// (The main's turn eases over the time since the clearance was last worked out, as it would have frame by frame.)
	TurnDt = bClearCached ? ClearAge : Dt;
	const float WasTurn = MainTurn;
	ClearFrom = Target;
	KeepClear(Target, true);
	ClearOffset.SetNumUninitialized(Target.Num());
	for (int32 I = 0; I < Target.Num(); ++I) ClearOffset[I] = Target[I] - ClearFrom[I];
	ClearFootTurn = FootTurn;
	ClearAge = 0.f;
	bClearCached = true;
	bClearEasing = FMath::Abs(MainTurn - WasTurn) > 0.002f;
	++ClearComputes;
}

void FSailCloth::SetFloor(TFunction<double(double XCm, double YCm)> InFloor, double InTopCm, uint64 InKey)
{
	Floor = MoveTemp(InFloor);
	FloorTopCm = InTopCm;
	FloorKey = InKey;
	bClearCached = false;
}

void FSailCloth::KeepAboveFloor(TArray<FVector>& P) const
{
	if (Kind != ESailKind::Jib || !Floor) return;
	for (FVector& Q : P)
	{
		if (Q.Z >= FloorTopCm + FloorGapCm) continue;
		const double Under = Floor(Q.X, Q.Y);
		if (Under > -1e8 && Q.Z < Under + FloorGapCm) Q.Z = Under + FloorGapCm;
	}
}

void FSailCloth::KeepClear(TArray<FVector>& P, bool bTarget)
{
	if (bTarget) FootTurn = 0.f;
	KeepAboveFloor(P);
	// (The main's target only: the cloth follows it, and turning or denting the cloth itself kinked it across the spreaders.)
	if (Kind == ESailKind::Main && !bTarget) return;
	if (Obstacles.Num() == 0 || Kind == ESailKind::Spinnaker || P.Num() != Rows * Cols) return;
	constexpr bool bDentOnly = false;
	constexpr float kGapCm = 2.f;      // the cloth's surface off the wire
	constexpr float kNearLuffCm = 12.f; // the luff's own neighbourhood: the mast and the forestay
	constexpr int32 kBarSamples = 6;   // points along a spreader
	// A row turns about its luff, level in the boat frame (the rows are), just far enough to clear every wire it meets at
	// its height: the main's cloth stays inside the shrouds and spreaders (eased onto them it lies against them, the boom
	// stopped at the shroud), and a jib that reaches past them (an overlapping genoa) goes outside. Angles are from aft:
	// both sails run aft from their luffs. A spreader is level: the rows within a panel of it keep clear of it, so no
	// panel spans it.
	const float RowPitch = float(FMath::Max(Span(), 0.01) / (Rows - 1)) * Sailing::CmPerMeter;
	const bool bMain = Kind == ESailKind::Main;
	if (!bDentOnly)
	{
		// docs/sail-dent/: the main turns as far as the wires need, up to 0.6 rad (34 deg), like a boom stopped at the shroud.
		// At 0.2 (11 deg, "a sheet's few degrees") an eased main running past the shroud was left to the dent below, which
		// folded a deep trough into it at the spreader's height (Bean's playtest, Oct 27).
		constexpr float kMainTurnMax = 0.6f;
		constexpr float kJibTurnMax = 0.35f;
		double Turns[Rows] = {};
		// (The main's foot too, on the boom: the boom is drawn turned with it, FootTurn. A jib's foot ends at its sheet.)
		for (int32 R = bMain ? 0 : 1; R < Rows - 1; ++R)
		{
			const FVector L = P[Index(R, 0)];
			double Z = 0.0, RowReach = 0.0;
			for (int32 C = 0; C < Cols; ++C)
			{
				Z += P[Index(R, C)].Z / Cols;
				RowReach = FMath::Max(RowReach, FVector::Dist2D(P[Index(R, C)], L));
			}
			auto FromAft = [&](const FVector& Q) { return FMath::Atan2(Q.Y - L.Y, -(Q.X - L.X)); }; // + to starboard
			// Where the cloth is at a distance from the luff: the first crossing of that radius along the row.
			auto ClothAt = [&](double Radius, double& Angle) -> bool
			{
				for (int32 C = 1; C < Cols; ++C)
				{
					const FVector A = P[Index(R, C - 1)], B = P[Index(R, C)];
					const double Ra = FVector::Dist2D(A, L), Rb = FVector::Dist2D(B, L);
					if (Rb < Radius || Ra >= Radius) continue;
					Angle = FromAft(FMath::Lerp(A, B, (Radius - Ra) / FMath::Max(Rb - Ra, 1e-3)));
					return true;
				}
				return false;
			};
			double Turn = 0.0; // radians, toward the side the row must go
			for (const FSailObstacle& O : Obstacles)
			{
				const FVector Axis = O.B - O.A;
				const double Len = Axis.Size();
				if (Len < 1.0) continue;
				TArray<FVector, TInlineAllocator<kBarSamples + 1>> Points;
				if (FMath::Abs(Axis.Z) > 0.3 * Len)
				{
					// A shroud or a trapeze wire: where it passes this row's height, and half a row either way (the panels between
					// the rows span it there).
					for (const double Dz : { 0.0, -0.5 * RowPitch, 0.5 * RowPitch })
					{
						const double T = (Z + Dz - O.A.Z) / Axis.Z;
						if (T < 0.0 || T > 1.0 || T * Len < O.FreeA || (1.0 - T) * Len < O.FreeB) continue;
						Points.Add(O.A + Axis * T - FVector(0.0, 0.0, Dz));  // (compared level with the row)
					}
				}
				else
				{
					if (FMath::Abs(Z - 0.5 * (O.A.Z + O.B.Z)) > RowPitch + O.RadiusCm) continue;
					for (int32 K = 1; K <= kBarSamples; ++K) Points.Add(O.A + Axis * (double(K) / kBarSamples));
				}
				for (const FVector& W : Points)
				{
					const double Radius = FVector::Dist2D(W, L);
					if (Radius < kNearLuffCm || Radius > RowReach) continue;
					double Cloth = 0.0;
					if (!ClothAt(Radius, Cloth)) continue;
					const double Wire = FromAft(W);
					if (Wire * Cloth <= 0.0) continue;  // the other side's wires
					const double Margin = (O.RadiusCm + kGapCm) / Radius;
					// The main inside the wire (nearer aft), a jib outside it.
					const double Need = bMain ? FMath::Abs(Cloth) - (FMath::Abs(Wire) - Margin) : (FMath::Abs(Wire) + Margin) - FMath::Abs(Cloth);
					if (Need > 0.0) Turn = FMath::Max(Turn, FMath::Min(Need, 0.6));
				}
			}
			Turns[R] = Turn;
		}
		// The turns, as the cloth can take them. The main turns as one, like a boom stopped at the shroud, as far as its wires
		// need (kMainTurnMax): what is left after that, a twisted head past the upper shroud, is dented below (turning each row
		// its own way tore the sail into steps). A jib's rows turn with their neighbours.
		double Applied[Rows] = {};
		if (bMain)
		{
			double Most = 0.0;
			for (int32 R = 0; R < Rows - 1; ++R) Most = FMath::Max(Most, Turns[R]);
			// Eased over a few tenths of a second: a flogging leech mustn't shake the boom. (The cloth follows the target's turn;
			// only the target turns.)
			MainTurn = FMath::Lerp(MainTurn, FMath::Min(float(Most), kMainTurnMax), 1.f - FMath::Exp(-TurnDt / 0.3f));
			for (int32 R = 0; R < Rows - 1; ++R) Applied[R] = MainTurn;
		}
		else
		{
			for (int32 R = 1; R < Rows - 1; ++R)
			{
				for (int32 K = 1; K < Rows - 1; ++K)
				{
					Applied[R] = FMath::Max(Applied[R], Turns[K] * FMath::Max(0.0, 1.0 - FMath::Abs(R - K) / 4.0));
				}
				Applied[R] = FMath::Min(Applied[R], double(kJibTurnMax));
			}
		}
		// Which way: the main toward aft (against its side), a jib away from it.
		const double Side = FMath::Atan2(P[Index(0, Cols - 1)].Y - P[Index(0, 0)].Y, -(P[Index(0, Cols - 1)].X - P[Index(0, 0)].X)) >= 0.0 ? 1.0 : -1.0;
		for (int32 R = bMain ? 0 : 1; R < Rows - 1; ++R)
		{
			if (Applied[R] <= 0.0) continue;
			const double Rot = (bMain ? -Side : Side) * Applied[R]; // + turns from aft toward starboard
			// The angle from aft grows toward +Y; in the boat frame's XY that is a turn of -Rot about Z (aft is -X).
			const FQuat Q(FVector::UpVector, -Rot);
			if (R == 0 && bTarget) FootTurn = float(-Rot);
			const FVector L = P[Index(R, 0)];
			for (int32 C = 1; C < Cols; ++C)
			{
				FVector& V = P[Index(R, C)];
				const FVector D = V - L;
				V = L + Q.RotateVector(FVector(D.X, D.Y, 0.0)) + FVector(0.0, 0.0, D.Z);
			}
		}
	}
	// The main's belly where it still presses on a wire past the turn (a running main eased onto a shroud near the mast,
	// RigClearance's listed gap): the row dents round the wire, the cloth there lying against it on its own side, full
	// within kDentFlatCm of the wire's radius from the luff and easing out over kDentFallCm either side, the way a sail
	// pressed on a shroud creases round it.
	if (!bMain) return;
	constexpr double kDentFlatCm = 15.0;
	constexpr double kDentFallCm = 45.0;
	// (docs/main-foot/: a foot in the boom's groove stays straight on the boom: no dent in it.)
	for (int32 R = bFootOnBoom ? 1 : 0; R < Rows - 1; ++R)
	{
		const FVector L = P[Index(R, 0)];
		double Z = 0.0;
		for (int32 C = 0; C < Cols; ++C) Z += P[Index(R, C)].Z / Cols;
		auto FromAft = [&](const FVector& Q) { return FMath::Atan2(Q.Y - L.Y, -(Q.X - L.X)); };
		for (const FSailObstacle& O : Obstacles)
		{
			const FVector Axis = O.B - O.A;
			const double Len = Axis.Size();
			if (Len < 1.0 || FMath::Abs(Axis.Z) <= 0.3 * Len) continue; // the wires (a spreader is level: the turn above keeps it)
			// (At the row's height and half a row either way, as the turn does: the panels between rows span the wire there.
			// At the row's height alone the J/22's main went through her upper shroud just under the spreader tip.)
			for (const double Dz : { 0.0, -0.5 * RowPitch, 0.5 * RowPitch })
			{
				const double T = (Z + Dz - O.A.Z) / Axis.Z;
				if (T < 0.0 || T > 1.0 || T * Len < O.FreeA || (1.0 - T) * Len < O.FreeB) continue;
				const FVector W = O.A + Axis * T - FVector(0.0, 0.0, Dz);
				const double Radius = FVector::Dist2D(W, L);
				if (Radius < kNearLuffCm) continue;
				const double Wire = FromAft(W), Margin = (O.RadiusCm + kGapCm) / Radius;
				// How far past the wire the cloth is at its radius (the largest over the dent's flat), turned back by that at most.
				double Need = 0.0;
				for (int32 C = 1; C < Cols; ++C)
				{
					const FVector& V = P[Index(R, C)];
					const double Rc = FVector::Dist2D(V, L);
					if (FMath::Abs(Rc - Radius) > kDentFlatCm + kDentFallCm) continue;
					const double Cloth = FromAft(V);
					if (Wire * Cloth <= 0.0) continue;
					Need = FMath::Max(Need, FMath::Abs(Cloth) - (FMath::Abs(Wire) - Margin));
				}
				if (Need <= 0.0) continue;
				Need = FMath::Min(Need, 0.6);
				const double Sign = Wire >= 0.0 ? 1.0 : -1.0; // the wire's side: the dent turns back toward aft
				for (int32 C = 1; C < Cols; ++C)
				{
					FVector& V = P[Index(R, C)];
					const FVector D = V - L;
					const double Rc = FVector::Dist2D(V, L);
					const double Off = FMath::Abs(Rc - Radius);
					const double Wt = Off <= kDentFlatCm ? 1.0 : FMath::Max(0.0, 1.0 - (Off - kDentFlatCm) / kDentFallCm);
					const double Cloth = FromAft(V);
					if (Wt <= 0.0 || Cloth * Sign <= 0.0) continue;
					// (No further than aft: a point already inside the wire's angle only moves as far as the dent needs it to.)
					const double Rot = Sign * FMath::Min(Need * Wt, FMath::Abs(Cloth));
					const FQuat Q(FVector::UpVector, Rot);
					V = L + Q.RotateVector(FVector(D.X, D.Y, 0.0)) + FVector(0.0, 0.0, D.Z);
				}
			}
		}
	}
	// docs/sail-spreaders/: a running main eased onto a spreader lies over it. The turn above stops at kMainTurnMax
	// and the wire dents are for the shrouds, so a spreader still stood through the belly (RigClearance: the J/22, Catalina
	// 30, Corsair and maxi running, boom 72-80 deg). Each row near the bar's height is dented back onto the clew's side of
	// every point along it, fully within kSpreaderFlatRows rows of the bar and easing out over kSpreaderFallRows more: the
	// cloth drapes over the bar in a crease running up and down the sail from it, as a running main does on its spreaders
	// (where sailmakers sew the chafe patches).
	constexpr double kSpreaderFlatRows = 0.75;
	constexpr double kSpreaderFallRows = 1.25;
	for (const FSailObstacle& O : Obstacles)
	{
		const FVector Axis = O.B - O.A;
		const double Len = Axis.Size();
		if (Len < 1.0 || FMath::Abs(Axis.Z) > 0.3 * Len) continue; // the level bars only
		const double BarZ = 0.5 * (O.A.Z + O.B.Z);
		for (int32 R = 0; R < Rows - 1; ++R)
		{
			const FVector L = P[Index(R, 0)];
			double Z = 0.0;
			for (int32 C = 0; C < Cols; ++C) Z += P[Index(R, C)].Z / Cols;
			const double Dz = FMath::Abs(Z - BarZ) / FMath::Max(double(RowPitch), 1.0);
			const double Vw = Dz <= kSpreaderFlatRows ? 1.0 : FMath::Max(0.0, 1.0 - (Dz - kSpreaderFlatRows) / kSpreaderFallRows);
			if (Vw <= 0.0) continue;
			auto FromAft = [&](const FVector& Q) { return FMath::Atan2(Q.Y - L.Y, -(Q.X - L.X)); };
			for (int32 K = 1; K <= kBarSamples; ++K)
			{
				const FVector W = O.A + Axis * (double(K) / kBarSamples);
				if (FVector::Dist(W, O.A) < O.FreeA) continue;
				const double Radius = FVector::Dist2D(W, L);
				if (Radius < kNearLuffCm) continue;
				const double Wire = FromAft(W), Margin = (O.RadiusCm + kGapCm) / Radius;
				double Need = 0.0;
				for (int32 C = 1; C < Cols; ++C)
				{
					const FVector& V = P[Index(R, C)];
					if (FMath::Abs(FVector::Dist2D(V, L) - Radius) > kDentFlatCm + kDentFallCm) continue;
					const double Cloth = FromAft(V);
					if (Wire * Cloth <= 0.0) continue;
					Need = FMath::Max(Need, FMath::Abs(Cloth) - (FMath::Abs(Wire) - Margin));
				}
				if (Need <= 0.0) continue;
				Need = FMath::Min(Need, 0.6) * Vw;
				const double Sign = Wire >= 0.0 ? 1.0 : -1.0;
				for (int32 C = 1; C < Cols; ++C)
				{
					FVector& V = P[Index(R, C)];
					const FVector D = V - L;
					const double Off = FMath::Abs(FVector::Dist2D(V, L) - Radius);
					const double Wt = Off <= kDentFlatCm ? 1.0 : FMath::Max(0.0, 1.0 - (Off - kDentFlatCm) / kDentFallCm);
					const double Cloth = FromAft(V);
					if (Wt <= 0.0 || Cloth * Sign <= 0.0) continue;
					const double Rot = Sign * FMath::Min(Need * Wt, FMath::Abs(Cloth));
					const FQuat Q(FVector::UpVector, Rot);
					V = L + Q.RotateVector(FVector(D.X, D.Y, 0.0)) + FVector(0.0, 0.0, D.Z);
				}
			}
		}
	}
}

FSailWrinkles SailWrinklesFor(const FSailCloth& Cloth, const Sailing::FSailStripState* Strips, const FSailClothDrive& Drive)
{
	FSailWrinkles W;
	if (!Cloth.IsValid() || Cloth.GetKind() == ESailKind::Spinnaker || !Drive.bSimulate) return W;
	const TArray<FVector2D>& UV = Cloth.UV0();
	W.Tack = UV[0];
	W.Clew = UV[FSailCloth::Cols - 1];
	W.Head = UV[(FSailCloth::Rows - 1) * FSailCloth::Cols];
	// The sail's normal force, q A |C_L| over its strips, and half of it to the clew and half to the head (the leech
	// carries the load between them; the luff's half goes to the mast and forestay).
	double Force = 0.0, Q = 0.0;
	const int32 N = Cloth.GetNumStrips();
	for (int32 K = 0; K < N; ++K)
	{
		const double V = Strips[K].ApparentSpeed;
		Q += 0.5 * 1.225 * V * V / N;
		Force += 0.5 * 1.225 * V * V * FMath::Abs(Strips[K].LiftCoefficient) / N;
	}
	Force *= Cloth.Geometry().TotalArea * Cloth.Load();
	W.SheetN = 0.5 * Force;
	W.HalyardN = 0.5 * Force;
	// A soft halyard in a breeze leaves up to 0.4 % more cloth behind the luff than along it.
	const double Breeze = FMath::Clamp((Drive.ApparentWindKnots - 8.0) / 10.0, 0.0, 1.0);
	W.LuffStrain = 0.004 * Breeze * (1.0 - FMath::Clamp(double(Drive.Cunningham), 0.0, 1.0));
	// Across them, the membrane's hoop tension q R, R = chord / (8 camber) for a circular-arc section.
	const double Foot = FVector2D::Distance(W.Tack, W.Clew);
	W.LuffTension = FMath::Max(Q * Foot / (8.0 * FMath::Max(Cloth.Geometry().BaseCamber, 0.05)), 1.0);
	W.bOn = Force > 1.0 || W.LuffStrain > 0.0;
	return W;
}

void SailCornerWrinkle(double F, double Beta, double R, double& OutLambda, double& OutAmp)
{
	const double Tr = F / (FMath::Max(Beta, 0.2) * FMath::Max(R, 0.05));
	const double Strain = FMath::Min(FSailWrinkles::Poisson * Tr / FSailWrinkles::BiasStiffness, 0.01);
	OutLambda = 2.0 * UE_DOUBLE_PI * FMath::Pow(FSailWrinkles::BendingStiffness * R * R / FMath::Max(Tr, 1.0), 0.25);
	OutAmp = OutLambda / UE_DOUBLE_PI * FMath::Sqrt(Strain);
}

float SailWrinkleCm(const FSailWrinkles& W, const FVector2D& UVm, float CellU, float CellV)
{
	if (!W.bOn) return 0.f;
	// A wavelength under three cells along its own direction (Dir: across the crests) fades out (two and a half cells and
	// less is gone): no aliasing.
	auto Resolved = [CellU, CellV](double Lambda, const FVector2D& Dir)
	{
		const double Cell = FMath::Max(FMath::Sqrt(FMath::Square(CellU * Dir.X) + FMath::Square(CellV * Dir.Y)), 1e-3);
		return FMath::Clamp((Lambda / Cell - 2.5) / 1.5, 0.0, 1.0);
	};
	double Offset = 0.0;
	const double Foot = FVector2D::Distance(W.Tack, W.Clew);
	// The fans: radial wrinkles inside the corner's angle, from its reinforcing patch (12 cm) to a third of the foot.
	auto Fan = [&](const FVector2D& Corner, const FVector2D& EdgeA, const FVector2D& EdgeB, double F)
	{
		if (F <= 0.0) return;
		const FVector2D D = UVm - Corner;
		const double R = D.Size();
		const double RMax = 0.33 * Foot;
		if (R < 0.12 || R > RMax) return;
		const FVector2D A = (EdgeA - Corner).GetSafeNormal(), B = (EdgeB - Corner).GetSafeNormal();
		const double Beta = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(A, B), -1.0, 1.0));
		const FVector2D Mid = (A + B).GetSafeNormal();
		const FVector2D Dir = D / R;
		const double Theta = FMath::Atan2(FVector2D::CrossProduct(Mid, Dir), FVector2D::DotProduct(Mid, Dir));
		const double Edge = FMath::Clamp(1.0 - FMath::Abs(Theta) / (0.5 * Beta), 0.0, 1.0);
		if (Edge <= 0.0) return;
		double Lambda, Amp;
		SailCornerWrinkle(F, Beta, R, Lambda, Amp);
		// Crests run out from the corner; between them, the arc's waves (they coarsen outward as the tension falls).
		const double Phase = 2.0 * UE_DOUBLE_PI * Theta * R / Lambda;
		const double Fade = FMath::SmoothStep(0.12, 0.2, R) * (1.0 - FMath::SmoothStep(0.6 * RMax, RMax, R)) * FMath::Sin(0.5 * UE_DOUBLE_PI * Edge);
		Offset += Amp * Fade * Resolved(Lambda, FVector2D(-Dir.Y, Dir.X)) * FMath::Sin(Phase);
	};
	Fan(W.Clew, W.Tack, W.Head, W.SheetN);
	Fan(W.Head, W.Tack, W.Clew, W.HalyardN);
	// The luff: across it (crests running back from the luff), within its first 60 cm.
	if (W.LuffStrain > 0.0 && UVm.X < 0.6)
	{
		const double L = 0.3;
		const double Lambda = 2.0 * UE_DOUBLE_PI * FMath::Pow(FSailWrinkles::BendingStiffness * L * L / W.LuffTension, 0.25);
		const double Amp = Lambda / UE_DOUBLE_PI * FMath::Sqrt(W.LuffStrain);
		const double Fade = 1.0 - FMath::SmoothStep(0.15, 0.6, UVm.X);
		Offset += Amp * Fade * Resolved(Lambda, FVector2D(0.0, 1.0)) * FMath::Sin(2.0 * UE_DOUBLE_PI * UVm.Y / Lambda);
	}
	return float(Offset * Sailing::CmPerMeter);
}

void FSailWrinkleCache::Build(const FSailWrinkles& W, const TArray<FVector4f>& Grid, int32 Rows, int32 Cols)
{
	Reset();
	check(Grid.Num() == Rows * Cols);
	NumVerts = Grid.Num();
	Offset.SetNumZeroed(NumVerts);
	TArray<uint8> Own;
	Own.SetNumZeroed(NumVerts);
	// SailWrinkleCm's Fan, its fixed part kept per vertex.
	const double Foot = FVector2D::Distance(W.Tack, W.Clew);
	const double RMax = 0.33 * Foot;
	auto Fan = [&](int32 K, const FVector2D& Corner, const FVector2D& EdgeA, const FVector2D& EdgeB)
	{
		const FVector2D A = (EdgeA - Corner).GetSafeNormal(), B = (EdgeB - Corner).GetSafeNormal();
		const double Beta = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(A, B), -1.0, 1.0));
		const FVector2D Mid = (A + B).GetSafeNormal();
		for (int32 I = 0; I < NumVerts; ++I)
		{
			const FVector4f& G = Grid[I];
			const FVector2D D = FVector2D(G.X, G.Y) - Corner;
			const double R = D.Size();
			if (R < 0.12 || R > RMax) continue;
			const FVector2D Dir = D / R;
			const double Theta = FMath::Atan2(FVector2D::CrossProduct(Mid, Dir), FVector2D::DotProduct(Mid, Dir));
			const double Edge = FMath::Clamp(1.0 - FMath::Abs(Theta) / (0.5 * Beta), 0.0, 1.0);
			if (Edge <= 0.0) continue;
			const double Fade = FMath::SmoothStep(0.12, 0.2, R) * (1.0 - FMath::SmoothStep(0.6 * RMax, RMax, R)) * FMath::Sin(0.5 * UE_DOUBLE_PI * Edge);
			if (Fade <= 0.0) continue;
			// The cell across the crests (along the arc), as Resolved measures it.
			const double Cell = FMath::Max(FMath::Sqrt(FMath::Square(G.Z * -Dir.Y) + FMath::Square(G.W * Dir.X)), 1e-3);
			FFan E;
			E.I = I;
			E.Arc = float(Theta * R);
			E.Fade = float(Fade);
			E.Cell = float(Cell);
			E.InvBetaR = float(1.0 / (FMath::Max(Beta, 0.2) * FMath::Max(R, 0.05)));
			E.LambdaR = float(2.0 * UE_DOUBLE_PI * FMath::Pow(FSailWrinkles::BendingStiffness * R * R, 0.25));
			Fans[K].Add(E);
			Own[I] = uint8(Own[I] | (1 << K));
		}
	};
	Fan(0, W.Clew, W.Tack, W.Head);
	Fan(1, W.Head, W.Tack, W.Clew);
	// The luff's first 60 cm.
	for (int32 I = 0; I < NumVerts; ++I)
	{
		const FVector4f& G = Grid[I];
		if (G.X >= 0.6f) continue;
		const double Fade = 1.0 - FMath::SmoothStep(0.15, 0.6, double(G.X));
		if (Fade <= 0.0) continue;
		Luff.Add({ I, G.Y, float(Fade), float(FMath::Max(FMath::Sqrt(FMath::Square(double(G.W))), 1e-3)) });
		Own[I] = uint8(Own[I] | LuffBit);
	}
	for (int32 R = 0; R < Rows; ++R)
	{
		for (int32 C = 0; C < Cols; ++C)
		{
			uint8 Bits = 0;
			for (int32 Dr = -1; Dr <= 1; ++Dr)
				for (int32 Dc = -1; Dc <= 1; ++Dc)
					Bits = uint8(Bits | Own[FMath::Clamp(R + Dr, 0, Rows - 1) * Cols + FMath::Clamp(C + Dc, 0, Cols - 1)]);
			if (Bits) Near.Add({ R * Cols + C, Bits });
		}
	}
}

uint8 FSailWrinkleCache::Offsets(const FSailWrinkles& W)
{
	if (!W.bOn || !IsBuilt()) return 0;
	const uint8 WrinkleKinds = uint8((W.SheetN > 0.0 ? ClewBit : 0) | (W.HalyardN > 0.0 ? HeadBit : 0) | (W.LuffStrain > 0.0 ? LuffBit : 0));
	if (!WrinkleKinds) return 0;
	// Summed in metres in SailWrinkleCm's order (clew, head, luff).
	TArray<double>& Sum = Offset;
	FMemory::Memzero(Sum.GetData(), Sum.Num() * sizeof(double));
	const double F[2] = { W.SheetN, W.HalyardN };
	for (int32 K = 0; K < 2; ++K)
	{
		if (!(WrinkleKinds & (1 << K))) continue;
		for (const FFan& E : Fans[K])
		{
			const double Tr = F[K] * E.InvBetaR;
			const double Strain = FMath::Min(FSailWrinkles::Poisson * Tr / FSailWrinkles::BiasStiffness, 0.01);
			const double Lambda = E.LambdaR / FMath::Sqrt(FMath::Sqrt(FMath::Max(Tr, 1.0)));
			const double Resolved = FMath::Clamp((Lambda / E.Cell - 2.5) / 1.5, 0.0, 1.0);
			if (Resolved <= 0.0) continue;
			const double Amp = Lambda / UE_DOUBLE_PI * FMath::Sqrt(Strain);
			Sum[E.I] += Amp * E.Fade * Resolved * FMath::Sin(2.0 * UE_DOUBLE_PI * E.Arc / Lambda);
		}
	}
	if (WrinkleKinds & LuffBit)
	{
		const double L = 0.3;
		const double Lambda = 2.0 * UE_DOUBLE_PI * FMath::Pow(FSailWrinkles::BendingStiffness * L * L / W.LuffTension, 0.25);
		const double Amp = Lambda / UE_DOUBLE_PI * FMath::Sqrt(W.LuffStrain);
		for (const FLuff& E : Luff)
		{
			const double Resolved = FMath::Clamp((Lambda / E.Cell - 2.5) / 1.5, 0.0, 1.0);
			if (Resolved <= 0.0) continue;
			Sum[E.I] += Amp * E.Fade * Resolved * FMath::Sin(2.0 * UE_DOUBLE_PI * E.Y / Lambda);
		}
	}
	return WrinkleKinds;
}
