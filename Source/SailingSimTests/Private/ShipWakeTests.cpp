// Vessel water Build 3 (docs/ship-wake/): passing vessels' Kelvin wakes in the waves the boats float on. The pattern's shape
// (transverse wavelength, the V's edge, a fast small boat's narrow V), its slopes and vertical speed against finite
// differences, the field unchanged without sources, and a J/22 lying still beside a passing ship rocking and settling.

#include "Misc/AutomationTest.h"
#include "KelvinWake.h"
#include "Waves.h"
#include "Wind.h"
#include "BoatModel.h"
#include "SailingSim.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags ShipWakeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A 230 m ship at 10 kn heading north (+X) from the origin at T0 = 0. */
	FWakeSource Ship()
	{
		FWakeSource S;
		S.Speed = 10.0 * kKnot;
		S.VX = S.Speed;
		S.Length = 230.0;
		S.Beam = 32.0;
		S.Amplitude = 0.25;
		return S;
	}

	/** The largest |height| over a short arc at radius R (m) astern, Deg off her track. */
	double EnvelopeAt(const FWakeSource& S, double R, double Deg)
	{
		const double A = Deg * kDegToRad;
		double Most = 0.0;
		for (double Rr = R - 40.0; Rr < R + 40.0; Rr += 0.1)
		{
			Most = FMath::Max(Most, FMath::Abs(FKelvinWake::Height(S, -Rr * FMath::Cos(A), Rr * FMath::Sin(A), 0.0)));
		}
		return Most;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipWakePatternTest, "SailingSim.Physics.ShipWake.Pattern", ShipWakeFlags)
bool FShipWakePatternTest::RunTest(const FString&)
{
	const FWakeSource S = Ship();
	// Transverse wavelength along her track: 2 pi V^2 / g (17 m at 10 kn), from zero crossings.
	int32 Ups = 0;
	double First = 0.0, Last = 0.0, Prev = FKelvinWake::Height(S, -400.0, 0.0, 0.0);
	for (double X = -400.0; X > -700.0; X -= 0.05)
	{
		const double H = FKelvinWake::Height(S, X, 0.0, 0.0);
		if (Prev < 0.0 && H >= 0.0) { if (Ups == 0) First = X; Last = X; ++Ups; }
		Prev = H;
	}
	const double Lambda = Ups > 1 ? (First - Last) / (Ups - 1) : 0.0;
	const double Expected = FKelvinWake::TransverseWavelength(S.Speed);
	AddInfo(FString::Printf(TEXT("Transverse wavelength %.2f m (expected %.2f)"), Lambda, Expected));
	TestTrue(TEXT("Transverse wavelength within 5% of 2 pi V^2 / g"), FMath::Abs(Lambda - Expected) < 0.05 * Expected);

	// The V's edge: the biggest waves near 19.5 deg, nothing a few degrees past it.
	double Peak = 0.0, PeakDeg = 0.0;
	for (double Deg = 15.0; Deg <= 22.0; Deg += 0.25)
	{
		const double E = EnvelopeAt(S, 600.0, Deg);
		if (E > Peak) { Peak = E; PeakDeg = Deg; }
	}
	const double Outside = EnvelopeAt(S, 600.0, 23.5);
	AddInfo(FString::Printf(TEXT("Edge peak %.3f m at %.2f deg, %.4f m at 23.5 deg"), Peak, PeakDeg, Outside));
	TestTrue(TEXT("The cusp waves stand within a degree of the Kelvin angle"), FMath::Abs(PeakDeg - 19.47) <= 1.0);
	TestTrue(TEXT("Nothing past the edge"), Outside < 0.02 * Peak);

	// Arrival: a 10 kn ship passing 100 m off reaches a point abeam about 100 / tan(19.5 deg) / V = 55 s later.
	double Arrival = -1.0;
	for (double T = 0.0; T < 200.0 && Arrival < 0.0; T += 0.1)
	{
		if (FMath::Abs(FKelvinWake::Height(S, 0.0, 100.0, T)) > 0.01) Arrival = T;
	}
	AddInfo(FString::Printf(TEXT("Arrival 100 m abeam: %.1f s"), Arrival));
	TestTrue(TEXT("The wake arrives 45-60 s after she passes 100 m off"), Arrival > 45.0 && Arrival < 60.0);

	// A fast small boat (18 kn powerboat, Froude 1.17): a narrow V, no long waves astern.
	FWakeSource P;
	P.Speed = 18.0 * kKnot;
	P.VX = P.Speed;
	P.Length = 6.4;
	P.Beam = 2.4;
	P.Amplitude = 0.3;
	double PbPeak = 0.0, PbPeakDeg = 0.0;
	for (double Deg = 0.0; Deg <= 20.0; Deg += 1.0)
	{
		double Most = 0.0;
		const double A = Deg * kDegToRad;
		for (double R = 95.0; R < 105.0; R += 0.02) Most = FMath::Max(Most, FMath::Abs(FKelvinWake::Height(P, -R * FMath::Cos(A), R * FMath::Sin(A), 0.0)));
		if (Most > PbPeak) { PbPeak = Most; PbPeakDeg = Deg; }
	}
	AddInfo(FString::Printf(TEXT("Powerboat: biggest waves %.3f m at %.0f deg"), PbPeak, PbPeakDeg));
	TestTrue(TEXT("A fast small boat's V is narrow (its biggest waves inside 12 deg)"), PbPeakDeg <= 12.0 && PbPeak > 0.02);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipWakeSlopesTest, "SailingSim.Physics.ShipWake.Slopes", ShipWakeFlags)
bool FShipWakeSlopesTest::RunTest(const FString&)
{
	// Slopes and vertical speed in closed form against finite differences (the stationary-phase gradient leaves out the
	// envelope's slow change: within 25% of the largest, at five points across her wake, heading 40 deg).
	FWakeSource S = Ship();
	S.Heading = 0.7;
	S.VX = S.Speed * FMath::Cos(S.Heading);
	S.VY = S.Speed * FMath::Sin(S.Heading);
	const double Pts[][2] = { { -300, -50 }, { -250, 80 }, { -400, 10 }, { -350, -110 }, { -600, 150 } };
	int32 Bad = 0;
	for (const auto& Pt : Pts)
	{
		const double X = Pt[0] * FMath::Cos(S.Heading) - Pt[1] * FMath::Sin(S.Heading);
		const double Y = Pt[0] * FMath::Sin(S.Heading) + Pt[1] * FMath::Cos(S.Heading);
		double H = 0.0, Vz = 0.0, Sx = 0.0, Sy = 0.0;
		FKelvinWake::Add(S, X, Y, 3.0, H, Vz, Sx, Sy);
		const double E = 0.01;
		const double Fx = (FKelvinWake::Height(S, X + E, Y, 3.0) - FKelvinWake::Height(S, X - E, Y, 3.0)) / (2.0 * E);
		const double Fy = (FKelvinWake::Height(S, X, Y + E, 3.0) - FKelvinWake::Height(S, X, Y - E, 3.0)) / (2.0 * E);
		const double Ft = (FKelvinWake::Height(S, X, Y, 3.001) - FKelvinWake::Height(S, X, Y, 2.999)) / 0.002;
		const double Scale = FMath::Max3(FMath::Abs(Fx), FMath::Abs(Fy), 1e-4);
		const bool bOk = FMath::Abs(Sx - Fx) < 0.25 * Scale && FMath::Abs(Sy - Fy) < 0.25 * Scale && FMath::Abs(Vz - Ft) < 0.25 * FMath::Max(FMath::Abs(Ft), 1e-3);
		AddInfo(FString::Printf(TEXT("h %.3f slope (%.4f, %.4f) vs (%.4f, %.4f), vz %.4f vs %.4f"), H, Sx, Sy, Fx, Fy, Vz, Ft));
		Bad += bOk ? 0 : 1;
	}
	TestEqual(TEXT("Slopes and vertical speed match finite differences"), Bad, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipWakeFieldTest, "SailingSim.Physics.ShipWake.Field", ShipWakeFlags)
bool FShipWakeFieldTest::RunTest(const FString&)
{
	FWaveParams P;
	P.WindSpeedKnots = 12.0;
	FWaveField Waves;
	Waves.SetWind(P);
	Waves.SnapToTarget();
	const double X = -20.0, Y = 120.0, T = 70.0;
	double H0, V0, Sx0, Sy0;
	Waves.Sample(X, Y, T, H0, V0, Sx0, Sy0);
	const double Plain = Waves.Height(X, Y, T);
	// No sources: nothing changes (the polars and every test without traffic).
	Waves.SetWakeSources(nullptr, 0);
	TestEqual(TEXT("No sources: the same height"), Waves.Height(X, Y, T), Plain);
	// One ship: the field is its own sea plus her wake, in Height and Sample alike.
	const FWakeSource S = Ship();
	Waves.SetWakeSources(&S, 1);
	const double Wake = FKelvinWake::Height(S, X, Y, T);
	double H1, V1, Sx1, Sy1;
	Waves.Sample(X, Y, T, H1, V1, Sx1, Sy1);
	AddInfo(FString::Printf(TEXT("Sea %.4f m, wake %.4f m"), Plain, Wake));
	TestTrue(TEXT("Her wake reaches the point"), FMath::Abs(Wake) > 1e-3 || FMath::Abs(FKelvinWake::Height(S, X, Y, T + 3.0)) > 1e-3);
	TestTrue(TEXT("Height adds her wake"), FMath::Abs(Waves.Height(X, Y, T) - (Plain + Wake)) < 1e-9);
	TestTrue(TEXT("Sample adds her wake"), FMath::Abs(H1 - (H0 + Wake)) < 1e-9);
	// More than MaxSources are cut to it.
	FWakeSource Many[6] = { S, S, S, S, S, S };
	Waves.SetWakeSources(Many, 6);
	TestEqual(TEXT("At most four sources"), Waves.GetWakeSourceCount(), FKelvinWake::MaxSources);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipWakeRocksTest, "SailingSim.Physics.ShipWake.RocksJ22", ShipWakeFlags)
bool FShipWakeRocksTest::RunTest(const FString&)
{
	// A J/22 lying still on flat water, no wind; a 10 kn ship passes 100 m off. She rolls and pitches a few degrees when her
	// wake arrives, and settles within a minute or so.
	FBoatModel Boat;
	FWindParams WP;
	WP.SpeedKnots = 0.0;
	FWindField Wind(WP);
	FWaveParams P;
	P.WindSpeedKnots = 0.0;
	FWaveField Waves;
	Waves.SetWind(P);
	Waves.SnapToTarget();
	FBoatControls Controls;
	FWakeSource S = Ship();
	S.X = -600.0;
	S.Y = -100.0;
	double RestHeel = 0.0, RestPitch = 0.0, Swing = 0.0, Late = 0.0;
	const double Dt = 1.0 / 120.0;
	for (int32 I = 0; I < 120 * 320; ++I)
	{
		const double T = I * Dt;
		Waves.SetWakeSources(&S, 1);
		Boat.Step(Dt, Controls, Wind, &Waves);
		const FBoatTelemetry& Tm = Boat.GetTelemetry();
		if (T > 100.0 && T < 110.0) { RestHeel = Tm.Heel; RestPitch = Tm.Pitch; }
		if (T > 150.0) Swing = FMath::Max(Swing, FMath::Max(FMath::Abs(Tm.Heel - RestHeel), FMath::Abs(Tm.Pitch - RestPitch)));
		if (T > 290.0) Late = FMath::Max(Late, FMath::Max(FMath::Abs(Tm.Heel - RestHeel), FMath::Abs(Tm.Pitch - RestPitch)));
	}
	AddInfo(FString::Printf(TEXT("Largest roll or pitch from rest %.2f deg; in the last 30 s %.2f deg"), Swing * kRadToDeg, Late * kRadToDeg));
	TestTrue(TEXT("She rocks a few degrees"), Swing * kRadToDeg > 2.0 && Swing * kRadToDeg < 12.0);
	TestTrue(TEXT("She settles (under 1.5 deg two minutes after it arrives)"), Late * kRadToDeg < 1.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipWakeReachTest, "SailingSim.Physics.ShipWake.Reach", ShipWakeFlags)
bool FShipWakeReachTest::RunTest(const FString&)
{
	// Which wakes are worth carrying (FKelvinWake::ReachHeight, MinReachHeight): the ship heading north from the origin.
	const FWakeSource S = Ship();
	const double Ahead = FKelvinWake::ReachHeight(S, 600.0, 100.0);        // she will pass 100 m off
	const double Abeam = FKelvinWake::ReachHeight(S, 0.0, -300.0);
	const double InV = FKelvinWake::ReachHeight(S, -500.0, 100.0);         // 11 deg off her track astern
	const double PastV = FKelvinWake::ReachHeight(S, -300.0, 300.0);       // 45 deg: she is drawing away
	const double TooFar = FKelvinWake::ReachHeight(S, 0.0, 1600.0);
	FWakeSource Small = S;                                                  // a 6 m powerboat at 0.05 m, 900 m off
	Small.Length = 6.0; Small.Amplitude = 0.05;
	const double SmallFar = FKelvinWake::ReachHeight(Small, 0.0, 900.0);
	AddInfo(FString::Printf(TEXT("Reach heights: ahead %.3f abeam %.3f in V %.3f past V %.3f too far %.3f small far %.3f m"),
		Ahead, Abeam, InV, PastV, TooFar, SmallFar));
	TestTrue(TEXT("Ahead at 100 m: her full near height"), FMath::IsNearlyEqual(Ahead, 0.25, 1e-6));
	TestTrue(TEXT("Abeam at 300 m and in her V astern: kept"), Abeam > FKelvinWake::MinReachHeight && InV > FKelvinWake::MinReachHeight);
	TestTrue(TEXT("Astern outside her V: none reaches"), PastV == 0.0);
	TestTrue(TEXT("Past 1.5 km: none"), TooFar == 0.0);
	TestTrue(TEXT("A small boat's wake 900 m off: left out"), SmallFar < FKelvinWake::MinReachHeight);
	FWakeSource Runabout = S;                                               // a 7 m powerboat at cruise (0.3 m), 940 m abeam
	Runabout.Length = 7.0; Runabout.Amplitude = 0.3; Runabout.Speed = 17.7 * kKnot;
	TestTrue(TEXT("A powerboat 940 m off: left out (the slip, Mac Dec 6)"), FKelvinWake::ReachHeight(Runabout, 0.0, 940.0) < FKelvinWake::MinReachHeight);
	TestTrue(TEXT("The same powerboat 300 m off: kept"), FKelvinWake::ReachHeight(Runabout, 0.0, 300.0) >= FKelvinWake::MinReachHeight);
	return true;
}

#endif
