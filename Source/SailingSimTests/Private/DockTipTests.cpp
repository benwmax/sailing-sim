// The PC's packaged ltd3 start (Dec 17 2026): cast off from the J/22's home slip, then no inputs. In the lake's chop she lies
// against the pier ahead and the contact flickers (hundreds of onsets at 0.2-0.3 kn); the drill counts none of it, but the
// "Touched the dock" danger tip (dock.contact) came back every cooldown, so it stayed up from 12 s to 120 s. The tip speaks
// for a fresh touch only, as the drill's FDrillContacts counts one: after RejoinSeconds clear, at TouchKnots or more.
#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "DockHoist.h"
#include "Drills.h"
#include "LakeData.h"
#include "Learning.h"
#include "Marina.h"
#include "SailingMath.h"
#include "Wind.h"
#include "Waves.h"

namespace DockTipAtRest
{
	using namespace Sailing;
	constexpr double Hz = 120.0;
	constexpr double Dt = 1.0 / Hz;

	double SegDist(const FVector2D& P, const FObstacleSegment& S)
	{
		const FVector2D A(S.AX, S.AY), B(S.BX, S.BY), AB = B - A;
		const double T = AB.SizeSquared() > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T) - S.Radius;
	}

	/** The pawn's DockDistance: nearest low obstacle face within 200 m. */
	double DockDistance(const FLakeData& Lake, const FVector2D& Here)
	{
		double Best = 200.0, Out = -1.0;
		for (const FObstacleSegment& S : Lake.Obstacles)
		{
			if (S.Top > 1.5) continue;
			const double D = SegDist(Here, S);
			if (D < Best) { Best = D; Out = FMath::Max(0.0, D); }
		}
		return Out;
	}

	struct FResult
	{
		int32 Edges = 0, Fires = 0, Picks = 0, DrillCount = 0;
		double ContactSeconds = 0.0, MaxContactKn = 0.0, MaxKn = 0.0, Moved = 0.0, MinDock = 1e9;
		FString FireTimes, EdgeTimes;
	};

	FResult Run(const FLakeData& Lake, double Knots, double FromDeg, double CastOffAt, double Seconds, double FetchM)
	{
		FResult R;
		const FMarinaSlip& Home = Lake.Marina.Slips[Lake.Marina.HomeSlip];
		FBoatModel Boat;
		Boat.SetTerrain(&Lake.Terrain);
		Boat.SetObstacles(&Lake.Obstacles);
		Boat.Reset(Home.Center.X, Home.Center.Y, Home.HeadingDeg * kDegToRad, 0.0);
		Boat.GetMooringLines() = FindDockLines(Boat, Lake.Obstacles);
		FWindParams P;
		P.SpeedKnots = Knots;
		P.FromDegrees = FromDeg;
		const FWindField Wind(P);
		FWaveField Waves(7);
		if (FetchM > 0.0)
		{
			FWaveParams WP;
			WP.WindSpeedKnots = Knots;
			WP.WindFromDegrees = FromDeg;
			WP.FetchMeters = FetchM;
			Waves.SetWind(WP);
			for (int32 K = 0; K < 1200; ++K) Waves.Update(0.5);
		}
		double LastPick = -1e9;
		FBoatControls C;
		C.bSailsDown = true;
		FHoistAfterCastOff Hoist;
		FDrillContacts Counter;
		Counter.GraceMeters = Boat.GetConfig().LengthOverall;
		FLearningEvents Events;
		FLearningFrame F;
		bool bLast = false;
		double NextScan = 0.0, Dock = -1.0;
		FVector2D Start;
		for (int32 I = 0; I < int32(Seconds * Hz); ++I)
		{
			const double T = I * Dt;
			const Vec3 O = Boat.OriginPosition();
			const FVector2D Here(O.X, O.Y);
			if (I == 0) Start = Here;
			if (T >= CastOffAt && Boat.GetMooringLines().size() > 0) { Boat.GetMooringLines().clear(); Hoist.CastOff(Here.X, Here.Y); }
			if (Hoist.Update(Here.X, Here.Y, Boat.GetTelemetry().TrueWindAngle, FHoistAfterCastOff::ClearMeters)) C.bSailsDown = false;
			if (FetchM > 0.0) Waves.Update(Dt);
			Boat.Step(Dt, C, Wind, FetchM > 0.0 ? &Waves : nullptr);
			const auto& Tm = Boat.GetTelemetry();
			const bool bTied = Boat.GetMooringLines().size() > 0;
			const double Kn = Tm.BoatSpeed / kKnot;
			Counter.Update(Tm.bCollision, bTied, Kn, Here, Dt);
			if (!bTied)
			{
				R.MaxKn = FMath::Max(R.MaxKn, Kn);
				R.Moved = FMath::Max(R.Moved, FVector2D::Distance(Here, Start));
				for (const FObstacleSegment& S : Lake.Obstacles) if (S.Top <= 1.5) R.MinDock = FMath::Min(R.MinDock, SegDist(Here, S));
				if (Tm.bCollision) { R.ContactSeconds += Dt; R.MaxContactKn = FMath::Max(R.MaxContactKn, Kn); }
				if (Tm.bCollision && !bLast) { ++R.Edges; if (R.Edges <= 20) R.EdgeTimes += FString::Printf(TEXT(" %.1f"), T); }
			}
			bLast = Tm.bCollision;
			if (I % 2 == 0)   // the pawn's tick, 60 Hz
			{
				F.Time = T;
				F.Knots = Kn;
				F.TwaDeg = Tm.TrueWindAngle / kDegToRad;
				F.TwsKnots = Knots;
				F.bCollision = Tm.bCollision;
				F.bVesselContact = Tm.bVesselContact;
				F.bTiedUp = bTied;
				if (T >= NextScan) { NextScan = T + 0.5; Dock = DockDistance(Lake, Here); }
				F.DockDistance = Dock;
				TArray<FString> Out;
				Events.Update(F, Out);
				for (const FString& E : Out)
					if (E == TEXT("dock.contact")) { if (T - LastPick >= 10.0) { ++R.Picks; LastPick = T; } ++R.Fires; if (R.Fires <= 20) R.FireTimes += FString::Printf(TEXT(" %.1f"), T); }
			}
		}
		R.DrillCount = Counter.Collisions;
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockTipAtRestTest, "SailingSim.Slice.DockTipAtRest", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDockTipAtRestTest::RunTest(const FString&)
{
	using namespace DockTipAtRest;
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	const double SlipFrom = Lake.Marina.Slips[Lake.Marina.HomeSlip].HeadingDeg;
	AddInfo(FString::Printf(TEXT("home slip heading %.0f"), SlipFrom));
	struct FCase { double Kn, From; const TCHAR* Name; double Fetch = 0.0; };
	// Lying in the slip after cast-off (flat, and the chop the marina might see) and blown out of it with the wind on the nose.
	const FCase Cases[] = { { 10.0, 172.0, TEXT("ltd3, flat") }, { 10.0, 172.0, TEXT("ltd3, chop 300 m fetch"), 300.0 },
		{ 10.0, 172.0, TEXT("ltd3, chop 1 km fetch"), 1000.0 }, { 13.0, 180.0, TEXT("13 kn, chop 1 km"), 1000.0 },
		{ 10.0, 150.0, TEXT("10 kn from 150, chop 300 m"), 300.0 }, { 10.0, SlipFrom, TEXT("10 kn on the nose (blown out)") } };
	for (const FCase& K : Cases)
	{
		const FResult R = Run(Lake, K.Kn, FMath::Fmod(K.From + 720.0, 360.0), 6.0, 300.0, K.Fetch);
		AddInfo(FString::Printf(TEXT("%s: contact %.1f s of 294, %d onsets [%s], dock.contact fired %d [%s], coach picks (10 s cooldown) %d, drill counted %d, max %.2f kn (in contact %.2f), moved %.1f m, min clearance %.2f m"),
			K.Name, R.ContactSeconds, R.Edges, *R.EdgeTimes, R.Fires, *R.FireTimes, R.Picks, R.DrillCount, R.MaxKn, R.MaxContactKn, R.Moved, R.MinDock));
		if (R.DrillCount == 0 && R.MaxContactKn < 0.3)
			TestEqual(FString::Printf(TEXT("%s: no Touched the dock tip while she lies against it"), K.Name), R.Fires, 0);
		else
			TestTrue(FString::Printf(TEXT("%s: a real touch still gets the tip"), K.Name), R.Fires > 0 && R.Fires <= R.Edges);
	}
	return true;
}
