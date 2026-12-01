#include "MothTrials.h"
#include "PolarReference.h"
#include "AutoTrim.h"
#include "FixedStepper.h"
#include "Waves.h"
#include "Wind.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace Sailing
{
	FMothRun RunMoth(const FBoatConfig& Config, const FMothRunSpec& Spec)
	{
		FWindParams WindParams;
		WindParams.SpeedKnots = Spec.TrueWindKnots;
		WindParams.GustIntensity = Spec.Gust;
		WindParams.ShiftDegrees = Spec.Gust > 0.0 ? 4.0 : 0.0;
		WindParams.Seed = Spec.Seed;
		FWindField Wind(WindParams);
		FWaveField Waves(7);
		FWaveParams WaveParams;
		WaveParams.WindSpeedKnots = std::max(Spec.TrueWindKnots, Spec.RampToKnots);
		WaveParams.FetchMeters = Spec.FetchMeters;
		WaveParams.bCalibrationSea = true;
		Waves.SetWind(WaveParams);
		Waves.SnapToTarget();

		// A nosedive is the ride height wound far too high (the wand's set point near upright): she climbs until the main
		// foil breaks the surface and ventilates, and falls onto her bow.
		FBoatConfig Cfg = Config;
		if (Spec.Crash == EMothCrash::Nosedive) Cfg.Wand.RideHeightRangeDeg = Cfg.Wand.SetAngleDeg;
		FBoatModel Boat(Cfg);
		const double StartKnots = Spec.StartKnots >= 0.0 ? Spec.StartKnots : FoilerStartRatio(Spec.TwaDeg) * Spec.TrueWindKnots;
		const int Windward = Spec.TwaDeg >= 0.0 ? 1 : -1;
		// Started slow she sits near the middle (with no hull to speak of under her, a sailor out on the wing in a drifter
		// rolls her straight over onto themself); flying, out on the wing.
		const bool bSlow = StartKnots < 0.8 * Spec.TrueWindKnots;
		if (bSlow) Boat.Reset(0.0, 0.0, -Spec.TwaDeg * kDegToRad, StartKnots * kKnot);
		else Boat.ResetFlying(0.0, 0.0, -Spec.TwaDeg * kDegToRad, StartKnots * kKnot);
		Boat.GetMutableState().WindwardSide = Windward;
		Boat.GetMutableState().CrewOffset = Windward * (bSlow ? 0.2 : Config.CrewSitOut);
		FAutopilot Pilot;
		Pilot.TargetTWADeg = Spec.TwaDeg;
		FAutoTrim Trim;
		Trim.Settings.bHands = false;
		FBoatControls C;
		C.MainSheet = Clamp(std::fabs(Spec.TwaDeg) / 180.0, 0.0, 1.0);
		C.Hike = bSlow ? 0.5 * (0.2 / std::max(Config.CrewSitOut, 0.1) - 1.0) : 1.0;
		C.RideHeight = Spec.RideHeight;

		FMothRun R;
		const int Steps = int(Spec.Seconds * PhysicsHz), Settle = int(Spec.SettleSeconds * PhysicsHz);
		const int Window = int(PhysicsHz);
		std::vector<double> Last(Window, 0.0);
		double WindowSum = 0.0;
		int Counted = 0, Flying = 0, FlyingRun = 0;
		double RideSum = 0.0, RideSq = 0.0;
		R.MinRide = 1e9; R.MaxRide = -1e9;
		bool bWasFlying = false;
		double CrashEnd = Spec.CrashAt + Spec.CrashHold, SpeedAt = 0.0, LowAt = -1.0;
		const double Ramp = Spec.RampToKnots > 0.0 ? (Spec.RampToKnots - Spec.TrueWindKnots) / std::max(Spec.Seconds, 1.0) : 0.0;
		for (int I = 0; I < Steps; ++I)
		{
			const double Time = I * PhysicsDt;
			if (Ramp != 0.0 && I % 12 == 0)
			{
				WindParams.SpeedKnots = Spec.TrueWindKnots + Ramp * Time;
				Wind.SetParamsAt(WindParams, Time, Boat.GetState().Position.X, Boat.GetState().Position.Y);
			}
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Pilot.Update(Boat);
			C.RideHeight = Spec.RideHeight;
			const bool bForcing = Spec.Crash != EMothCrash::None && Time >= Spec.CrashAt && Time < CrashEnd;
			if (bForcing)
			{
				if (Spec.Crash == EMothCrash::Nosedive) C.RideHeight = 1.0;
				if (Spec.Crash == EMothCrash::LeewardCapsize) C.Hike = -1.0;
				if (Spec.Crash == EMothCrash::WindwardCapsize) { C.MainSheet = 1.0; C.Hike = 1.0; }
			}
			const FBoatTelemetry& T = Boat.GetTelemetry();
			if (Spec.Crash != EMothCrash::None && Time >= CrashEnd && T.bCapsized) C.bRighting = true;
			if (C.bRighting && Boat.GetState().Orientation.Tilt() < 30.0 * kDegToRad) C.bRighting = false;
			if (C.bRighting) C.MainSheet = 1.0; // righting her with the sheet free, as CapsizeAndRight does
			Boat.Step(PhysicsDt, C, Wind, Spec.bFlatWater ? nullptr : &Waves);

			const double Knots = T.BoatSpeed / kKnot;
			const double Tilt = Boat.GetState().Orientation.Tilt() * kRadToDeg;
			FlyingRun = T.bFoiling ? FlyingRun + 1 : 0;
			if (R.TakeoffKnots < 0.0 && FlyingRun >= Window)
			{
				R.TakeoffKnots = Knots;
				R.TakeoffWindKnots = T.TrueWindSpeed / kKnot;
			}
			if (FlyingRun >= Window) bWasFlying = true;
			if (bWasFlying && !T.bFoiling && I >= Settle) { ++R.Touchdowns; bWasFlying = false; }
			R.bVentilated |= T.bVentilated;
			if (Spec.Crash != EMothCrash::None)
			{
				if (std::fabs(Time - Spec.CrashAt) < 0.5 * PhysicsDt) SpeedAt = R.CrashSpeedBefore = Knots;
				if (Time >= Spec.CrashAt)
				{
					R.CrashMaxPitchDeg = std::max(R.CrashMaxPitchDeg, T.Pitch * kRadToDeg);
					R.MaxTiltDeg = std::max(R.MaxTiltDeg, Tilt);
					if (Time < Spec.CrashAt + 3.0 + Spec.CrashHold)
					{
						if (T.bCapsized) R.bCrashed = true;
						if (Spec.Crash == EMothCrash::Nosedive && Knots < 0.5 * SpeedAt && !T.bFoiling) R.bCrashed = true;
						if (R.bCrashed && LowAt < 0.0) { LowAt = Time; R.CrashSpeedAfter = Knots; }
					}
					if (R.bCrashed && R.RecoverSeconds < 0.0 && Time > LowAt + 0.5)
					{
						const bool bBack = FlyingRun >= Window || (Tilt < 30.0 && !T.bCapsized && Knots > 2.0);
						if (bBack) R.RecoverSeconds = Time - LowAt;
					}
				}
			}
			if (I < Settle) continue;
			++Counted;
			R.MeanKnots += Knots;
			R.MeanVmgKnots += T.VMG / kKnot;
			const int K = (I - Settle) % Window;
			WindowSum += Knots - Last[K];
			Last[K] = Knots;
			if (I - Settle >= Window - 1) R.PeakKnots = std::max(R.PeakKnots, WindowSum / Window);
			R.MeanHeelDeg += T.Heel * Windward * kRadToDeg;
			if (Spec.Crash == EMothCrash::None) R.MaxTiltDeg = std::max(R.MaxTiltDeg, Tilt);
			if (T.bFoiling)
			{
				++Flying;
				RideSum += T.RideHeight;
				RideSq += T.RideHeight * T.RideHeight;
				R.MinRide = std::min(R.MinRide, T.RideHeight);
				R.MaxRide = std::max(R.MaxRide, T.RideHeight);
			}
		}
		if (Counted > 0)
		{
			R.MeanKnots /= Counted;
			R.MeanVmgKnots /= Counted;
			R.MeanHeelDeg /= Counted;
			R.FoilingShare = double(Flying) / Counted;
		}
		if (Flying > 0)
		{
			R.MeanRide = RideSum / Flying;
			R.RideStdDev = std::sqrt(std::max(0.0, RideSq / Flying - R.MeanRide * R.MeanRide));
		}
		else
		{
			R.MinRide = R.MaxRide = 0.0;
		}
		return R;
	}
}
