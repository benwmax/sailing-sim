#include "ShipRig.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Sailing
{
	namespace
	{
#include "CommonwealthRigData.inl"

		const FShipRigData kCommonwealth = {
			kCommonwealthSpars, int(sizeof(kCommonwealthSpars) / sizeof(kCommonwealthSpars[0])),
			kCommonwealthSails, int(sizeof(kCommonwealthSails) / sizeof(kCommonwealthSails[0])) };
		static_assert(sizeof(kCommonwealthSpars) / sizeof(kCommonwealthSpars[0]) <= size_t(kMaxRigSpars), "spars fit the pose");
		static_assert(sizeof(kCommonwealthSails) / sizeof(kCommonwealthSails[0]) <= size_t(kMaxRigSails), "sails fit the pose");

		constexpr double kRigDegToRad = 3.14159265358979323846 / 180.0;

		Vec3 SparForward(const FRigSpar& S)
		{
			const Vec3 Z = S.Axis.Normalized();
			return (Vec3(1.0, 0.0, 0.0) - Z * Z.X).Normalized();
		}

		/** A turn of Angle (rad, right-handed) about the unit Axis through Point. */
		FRigMotion TurnAbout(const Vec3& Point, const Vec3& Axis, double Angle)
		{
			const Vec3 K = Axis.Normalized();
			const double C = std::cos(Angle), S = std::sin(Angle), V = 1.0 - C;
			FRigMotion Out;
			Out.M[0][0] = C + K.X * K.X * V;       Out.M[0][1] = K.X * K.Y * V - K.Z * S; Out.M[0][2] = K.X * K.Z * V + K.Y * S;
			Out.M[1][0] = K.Y * K.X * V + K.Z * S; Out.M[1][1] = C + K.Y * K.Y * V;       Out.M[1][2] = K.Y * K.Z * V - K.X * S;
			Out.M[2][0] = K.Z * K.X * V - K.Y * S; Out.M[2][1] = K.Z * K.Y * V + K.X * S; Out.M[2][2] = C + K.Z * K.Z * V;
			Out.T = Point - Out.ApplyVector(Point);
			return Out;
		}

		/** A scale along the ship's X and Z about Point (Y kept). */
		FRigMotion ScaleAbout(const Vec3& Point, double SX, double SZ)
		{
			FRigMotion Out;
			Out.M[0][0] = SX;
			Out.M[2][2] = SZ;
			Out.T = Point - Out.ApplyVector(Point);
			return Out;
		}

		/** A spar's own axes at rest: X its forward (the ship's, less its share along the axis), Z its axis, Y = Z x X. */
		void SparAxes(const FRigSpar& S, Vec3& X, Vec3& Y, Vec3& Z)
		{
			Z = S.Axis.Normalized();
			X = SparForward(S);
			Y = Z.Cross(X);
		}

		bool HasShape(const FShipRigData& Rig, int Sail)
		{
			if (Sail < 0 || Sail >= std::min(Rig.NumSails, kMaxRigSails)) return false;
			const FRigSail& S = Rig.Sails[Sail];
			return S.Kind == ERigSailKind::Square && S.Spar >= 0 && S.Spar < std::min(Rig.NumSpars, kMaxRigSpars) && S.DepthM > 0.0;
		}

		double OutOf(const FShipRigInput& In, const FRigSail& S)
		{
			switch (S.Kind)
			{
			case ERigSailKind::Square: return S.Square >= 0 && S.Square < kMaxRigSquare ? In.SquareOut[S.Square] : 1.0;
			case ERigSailKind::Headsail: return In.JibOut;
			case ERigSailKind::Staysail: return In.StaysailOut;
			default: return In.MainOut;
			}
		}

		int SideOf(const FShipRigInput& In, const FRigSail& S)
		{
			switch (S.Kind)
			{
			case ERigSailKind::Headsail: return In.JibSide;
			case ERigSailKind::Staysail: return In.StaysailSide;
			case ERigSailKind::Spanker: return In.MainSide;
			default: return 1;
			}
		}
	}

	int FShipRigData::SailOnSpar(int Spar) const
	{
		for (int K = 0; K < NumSails; ++K)
		{
			if (Sails[K].Spar == Spar && (Sails[K].Kind == ERigSailKind::Square || Sails[K].Kind == ERigSailKind::Spanker)) return K;
		}
		return -1;
	}

	int FShipRigData::SparNamed(const char* Name) const
	{
		for (int K = 0; K < NumSpars; ++K) if (Name && std::strcmp(Spars[K].Name, Name) == 0) return K;
		return -1;
	}

	int FShipRigData::SailNamed(const char* Name) const
	{
		for (int K = 0; K < NumSails; ++K) if (Name && std::strcmp(Sails[K].Name, Name) == 0) return K;
		return -1;
	}

	const FShipRigData& CommonwealthRig() { return kCommonwealth; }

	const FShipRigData* ShipRigFor(const char* ConfigName)
	{
		if (ConfigName && std::strcmp(ConfigName, "Commonwealth") == 0) return &kCommonwealth;
		return nullptr;
	}

	Vec3 FRigMotion::ApplyVector(const Vec3& V) const
	{
		return { M[0][0] * V.X + M[0][1] * V.Y + M[0][2] * V.Z,
			M[1][0] * V.X + M[1][1] * V.Y + M[1][2] * V.Z,
			M[2][0] * V.X + M[2][1] * V.Y + M[2][2] * V.Z };
	}

	Vec3 FRigMotion::Apply(const Vec3& P) const { return ApplyVector(P) + T; }

	FRigMotion FRigMotion::operator*(const FRigMotion& B) const
	{
		FRigMotion Out;
		for (int I = 0; I < 3; ++I)
		{
			for (int J = 0; J < 3; ++J)
			{
				Out.M[I][J] = M[I][0] * B.M[0][J] + M[I][1] * B.M[1][J] + M[I][2] * B.M[2][J];
			}
		}
		Out.T = Apply(B.T);
		return Out;
	}

	double FRigMotion::Determinant() const
	{
		return M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0])
			+ M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
	}

	double RigTableAt(const FRigRow* Rows, int Num, double Deg)
	{
		if (!Rows || Num <= 0) return 0.0;
		if (Deg <= Rows[0].Deg) return Rows[0].Metres;
		for (int K = 1; K < Num; ++K)
		{
			if (Deg <= Rows[K].Deg)
			{
				const double Span = Rows[K].Deg - Rows[K - 1].Deg;
				const double U = Span > 1e-9 ? (Deg - Rows[K - 1].Deg) / Span : 1.0;
				return Rows[K - 1].Metres + (Rows[K].Metres - Rows[K - 1].Metres) * U;
			}
		}
		return Rows[Num - 1].Metres;
	}

	void RigBraceLimits(const FShipRigData& Rig, int Spar, double Hoist, int Sail, double& OutLo, double& OutHi)
	{
		OutLo = 0.0;
		OutHi = 0.0;
		if (Spar < 0 || Spar >= Rig.NumSpars) return;
		const FRigSpar& S = Rig.Spars[Spar];
		OutLo = S.BraceLo;
		OutHi = S.BraceHi;
		const int N = std::min(S.NumBraceByHoist, kMaxRigHoistRows);
		if (N > 0)
		{
			const double H = std::clamp(Hoist, 0.0, 1.0);
			int A = 0;
			while (A + 1 < N && S.BraceByHoist[A + 1][0] <= H) ++A;
			int B = A;
			if (S.BraceByHoist[A][0] < H && A + 1 < N) B = A + 1;
			if (H < S.BraceByHoist[0][0]) B = A = 0;
			OutLo = std::max(S.BraceByHoist[A][1], S.BraceByHoist[B][1]);
			OutHi = std::min(S.BraceByHoist[A][2], S.BraceByHoist[B][2]);
		}
		if (Sail >= 0 && Sail < Rig.NumSails)
		{
			const FRigSail& Sl = Rig.Sails[Sail];
			if (Sl.SetBraceLo != 0.0 || Sl.SetBraceHi != 0.0)
			{
				OutLo = std::max(OutLo, Sl.SetBraceLo);
				OutHi = std::min(OutHi, Sl.SetBraceHi);
			}
		}
		if (OutLo > OutHi) OutLo = OutHi = 0.5 * (OutLo + OutHi);
	}

	double RigEase(const FShipRigData& Rig, int Spar, double Hoist, int Sail, double TurnDeg)
	{
		if (Spar < 0 || Spar >= Rig.NumSpars) return 0.0;
		const FRigSpar& S = Rig.Spars[Spar];
		const double A = std::fabs(TurnDeg);
		const double H = std::clamp(Hoist, 0.0, 1.0);
		const double Up = RigTableAt(S.Ease, std::min(S.NumEase, kMaxRigRows), A);
		const double Down = RigTableAt(S.EaseLowered, std::min(S.NumEaseLowered, kMaxRigRows), A);
		double E = Down + (Up - Down) * H;
		if (Sail >= 0 && Sail < Rig.NumSails && Rig.Sails[Sail].NumSetEase > 0)
		{
			const FRigSail& Sl = Rig.Sails[Sail];
			E = std::max(E, RigTableAt(Sl.SetEase, std::min(Sl.NumSetEase, kMaxRigRows), A));
		}
		return E;
	}

	FRigMotion RigSparMotion(const FRigSpar& Spar, double Hoist, double EaseM, double TurnDeg)
	{
		const Vec3 K = Spar.Axis.Normalized();
		const double A = TurnDeg * kRigDegToRad;
		const double C = std::cos(A), S = std::sin(A), V = 1.0 - C;
		FRigMotion Out;
		// Rodrigues: R v = v cos + (k x v) sin + k (k.v)(1 - cos).
		Out.M[0][0] = C + K.X * K.X * V;       Out.M[0][1] = K.X * K.Y * V - K.Z * S; Out.M[0][2] = K.X * K.Z * V + K.Y * S;
		Out.M[1][0] = K.Y * K.X * V + K.Z * S; Out.M[1][1] = C + K.Y * K.Y * V;       Out.M[1][2] = K.Y * K.Z * V - K.X * S;
		Out.M[2][0] = K.Z * K.X * V - K.Y * S; Out.M[2][1] = K.Z * K.Y * V + K.X * S; Out.M[2][2] = C + K.Z * K.Z * V;
		const Vec3 Moved = Spar.Origin + SparForward(Spar) * EaseM + K * ((1.0 - std::clamp(Hoist, 0.0, 1.0)) * Spar.HoistLowered);
		Out.T = Moved - Out.ApplyVector(Spar.Origin);
		return Out;
	}

	FRigMotion RigSailMirror(const FRigSail& Sail)
	{
		FRigMotion Out;
		if (!Sail.bMirror) return Out;
		const Vec3 N = Sail.MirrorNormal.Normalized();
		const double Nv[3] = { N.X, N.Y, N.Z };
		for (int I = 0; I < 3; ++I)
		{
			for (int J = 0; J < 3; ++J) Out.M[I][J] = (I == J ? 1.0 : 0.0) - 2.0 * Nv[I] * Nv[J];
		}
		Out.T = N * (2.0 * N.Dot(Sail.MirrorPoint));
		return Out;
	}

	void FShipRigPose::Reset(const FShipRigData& Rig)
	{
		for (int K = 0; K < kMaxRigSpars; ++K)
		{
			Hoist[K] = 1.0;
			TurnDeg[K] = 0.0;
			Ease[K] = 0.0;
		}
		for (int K = 0; K < kMaxRigSails; ++K)
		{
			Shown[K] = ESailShown::Set;
			bMirrored[K] = false;
			Aback[K] = 0.0;
			Reef[K] = 0.0;
		}
		(void)Rig;
	}

	void FShipRigPose::Update(const FShipRigData& Rig, const FShipRigInput& In, double Dt)
	{
		const int NumSpars = std::min(Rig.NumSpars, kMaxRigSpars);
		const int NumSails = std::min(Rig.NumSails, kMaxRigSails);
		double HoistTarget[kMaxRigSpars];
		for (int K = 0; K < kMaxRigSpars; ++K) HoistTarget[K] = 1.0;

		// Each sail's state from what is out; a yard that lowers to furl comes down once its sail is clewed up.
		for (int K = 0; K < NumSails; ++K)
		{
			const FRigSail& S = Rig.Sails[K];
			const double Out = OutOf(In, S);
			const bool bSquare = S.Kind == ERigSailKind::Square && S.Square >= 0 && S.Square < kMaxRigSquare;
			const bool bFurl = bSquare ? In.bSquareFurl[S.Square] : Out < FurledUnder;
			const bool bLowers = bSquare && S.Spar >= 0 && S.Spar < NumSpars && Rig.Spars[S.Spar].HoistLowered < 0.0;
			if (bLowers && bFurl && Out < FurledUnder) HoistTarget[S.Spar] = 0.0;
			if (Out >= SetFrom) Shown[K] = ESailShown::Set;
			else if (bFurl && Out < FurledUnder && (!bLowers || Hoist[S.Spar] <= 0.05)) Shown[K] = ESailShown::Furled;
			else Shown[K] = ESailShown::Clewed;
			bMirrored[K] = S.bMirror && Shown[K] == ESailShown::Set && SideOf(In, S) < 0;

			// Its reef: a topsail's (a yard that lowers, its clews sheeted to the yard below) is taken in by lowering the
			// yard the band's depth, so its foot stays at the yard below; a course's band is taken up at the head.
			const int Reefs = bSquare ? std::clamp(In.SquareReef[S.Square], 0, std::min(S.NumReefs, kMaxRigReefs)) : 0;
			const double ReefWant = Reefs > 0 ? std::clamp(S.Reefs[Reefs - 1], 0.0, 0.9) : 0.0;
			const bool bReefByYard = bLowers && S.SheetsTo >= 0 && S.DepthM > 0.0;
			if (bReefByYard)
			{
				Reef[K] = ReefWant;
				if (!bFurl && ReefWant > 0.0) HoistTarget[S.Spar] = std::min(HoistTarget[S.Spar], std::clamp(1.0 - ReefWant * S.DepthM / -Rig.Spars[S.Spar].HoistLowered, 0.0, 1.0));
			}
			else Reef[K] = Dt > 0.0 ? MoveToward(Reef[K], ReefWant, Dt / ReefSeconds) : ReefWant;
			// Aback: a set sail with the wind on its fore side goes through flat to lie against the mast.
			const bool bBacked = bSquare && Shown[K] == ESailShown::Set && In.bSquareBacked[S.Square];
			Aback[K] = Dt > 0.0 ? MoveToward(Aback[K], bBacked ? 1.0 : 0.0, Dt / AbackSeconds) : (bBacked ? 1.0 : 0.0);
		}

		const double Step = Dt > 0.0 ? Dt / HoistSeconds : 0.0;
		for (int K = 0; K < NumSpars; ++K)
		{
			const FRigSpar& S = Rig.Spars[K];
			Hoist[K] = S.HoistLowered < 0.0 ? MoveToward(Hoist[K], HoistTarget[K], Step) : 1.0;
			double Want = 0.0;
			if (S.Drive == ERigSparDrive::Square && S.Square >= 0 && S.Square < kMaxRigSquare) Want = -In.YardAngle[S.Square] / kRigDegToRad;
			else if (S.Drive == ERigSparDrive::Boom) Want = -In.BoomAngle / kRigDegToRad;
			const int Sail = Rig.SailOnSpar(K);
			const int SetSail = Sail >= 0 && Sail < NumSails && Shown[Sail] == ESailShown::Set ? Sail : -1;
			double Lo = 0.0, Hi = 0.0;
			// A set sail's yard braces to the sail's limits at its hoist; reefed (the yard partly down) it keeps them, since
			// the narrower limits by hoist are a lowered yard's among the rigging, and the physics braces a reefed topsail
			// as sharp as a whole one.
			RigBraceLimits(Rig, K, SetSail >= 0 ? 1.0 : Hoist[K], SetSail, Lo, Hi);
			TurnDeg[K] = std::clamp(Want, Lo, Hi);
			Ease[K] = RigEase(Rig, K, Hoist[K], SetSail, TurnDeg[K]);
		}
	}

	FRigMotion FShipRigPose::SparMotion(const FShipRigData& Rig, int Spar) const
	{
		if (Spar < 0 || Spar >= std::min(Rig.NumSpars, kMaxRigSpars)) return FRigMotion();
		return RigSparMotion(Rig.Spars[Spar], Hoist[Spar], Ease[Spar], TurnDeg[Spar]);
	}

	FRigMotion FShipRigPose::SailMotion(const FShipRigData& Rig, int Sail) const
	{
		if (Sail < 0 || Sail >= std::min(Rig.NumSails, kMaxRigSails)) return FRigMotion();
		const FRigSail& S = Rig.Sails[Sail];
		const FRigMotion Spar = SparMotion(Rig, S.Spar);
		return bMirrored[Sail] ? Spar * RigSailMirror(S) : Spar;
	}

	FRigMotion FShipRigPose::SetMotion(const FShipRigData& Rig, int Sail) const
	{
		const FRigMotion Base = SailMotion(Rig, Sail);
		if (!HasShape(Rig, Sail)) return Base;
		const FRigSail& S = Rig.Sails[Sail];
		const FRigSpar& Spar = Rig.Spars[S.Spar];
		Vec3 X, Y, Z;
		SparAxes(Spar, X, Y, Z);
		const Vec3 Head = Spar.Origin;   // the yard's axis: the head is bent along it
		const Vec3 ClewS = Head + X * S.ClewLocal.X + Y * S.ClewLocal.Y + Z * S.ClewLocal.Z;
		const Vec3 ClewP = Head + X * S.ClewLocal.X - Y * S.ClewLocal.Y + Z * S.ClewLocal.Z;
		const double ClewDepth = std::max(-S.ClewLocal.Z, 0.25 * S.DepthM);

		// At rest (the yards square): aback, the belly (forward of the yard, along the ship's X) scaled through flat to the
		// aft side; a course's reef taken up from the head (along the ship's Z, about the yard).
		const double SX = 1.0 - Aback[Sail] * (1.0 + AbackBelly);
		const bool bReefByYard = S.SheetsTo >= 0 && Spar.HoistLowered < 0.0;
		double SZ = bReefByYard ? 1.0 : 1.0 - Reef[Sail];
		FRigMotion Out = Base * ScaleAbout(Head, SX, SZ);
		if (S.SheetsTo < 0 || S.SheetsTo >= std::min(Rig.NumSpars, kMaxRigSpars)) return Out;

		// The foot to the yard below: the clews belong at its arms as it is posed. The mean of the two clews' gaps, along
		// the yard's own axes as posed: down the mast, the sail shortened (a topsail's yard lowered to reef) or stretched to
		// it; fore and aft, the sail swung about its head's line (which keeps the head on the yard exactly). What is left is
		// the gap sideways (the two masts' heads apart, 0.1-0.2 m braced; swinging the sail about a fore-and-aft line would
		// lift one yardarm of the head off its yard as much) and the twist between the two yards (one braced harder than the
		// other by its limits), which a rigid sail can't follow.
		const FRigMotion Below = SparMotion(Rig, S.SheetsTo);
		const Vec3 WantS = Below.Apply(ClewS), WantP = Below.Apply(ClewP);
		const Vec3 H = Base.Apply(Head);
		const Vec3 Xl = Base.ApplyVector(X), Zl = Base.ApplyVector(Z);
		const Vec3 Yl = Base.ApplyVector(Y);
		double Fore = 0.0;
		for (int Pass = 0; Pass < 3; ++Pass)
		{
			const Vec3 Mid = (Out.Apply(ClewS) + Out.Apply(ClewP)) * 0.5;
			const Vec3 Gap = (WantS + WantP) * 0.5 - Mid;
			const double Depth = std::max(-(Mid - H).Dot(Zl), 0.25 * ClewDepth);
			// Shortened along the ship's Z about the head (a topsail reefed by its yard, or the yard below braced lower);
			// a turn about the head's line (the yard, Yl) by -a swings the foot forward along Xl by Depth sin a.
			SZ = std::clamp(SZ * (Depth - Gap.Dot(Zl)) / Depth, 0.3, 1.1);
			Fore += std::asin(std::clamp(Gap.Dot(Xl) / Depth, -0.5, 0.5));
			Out = TurnAbout(H, Yl, -Fore) * (Base * ScaleAbout(Head, SX, SZ));
		}
		return Out;
	}

	void FShipRigPose::SetClews(const FShipRigData& Rig, int Sail, Vec3& OutDrawn, Vec3& OutDrawnPort, Vec3& OutWant, Vec3& OutWantPort) const
	{
		OutDrawn = OutDrawnPort = OutWant = OutWantPort = Vec3();
		if (!HasShape(Rig, Sail)) return;
		const FRigSail& S = Rig.Sails[Sail];
		const FRigSpar& Spar = Rig.Spars[S.Spar];
		Vec3 X, Y, Z;
		SparAxes(Spar, X, Y, Z);
		const Vec3 ClewS = Spar.Origin + X * S.ClewLocal.X + Y * S.ClewLocal.Y + Z * S.ClewLocal.Z;
		const Vec3 ClewP = Spar.Origin + X * S.ClewLocal.X - Y * S.ClewLocal.Y + Z * S.ClewLocal.Z;
		const FRigMotion Set = SetMotion(Rig, Sail);
		OutDrawn = Set.Apply(ClewS);
		OutDrawnPort = Set.Apply(ClewP);
		const bool bBelow = S.SheetsTo >= 0 && S.SheetsTo < std::min(Rig.NumSpars, kMaxRigSpars);
		OutWant = bBelow ? SparMotion(Rig, S.SheetsTo).Apply(ClewS) : OutDrawn;
		OutWantPort = bBelow ? SparMotion(Rig, S.SheetsTo).Apply(ClewP) : OutDrawnPort;
	}
}
