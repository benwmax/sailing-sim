// Bow wave 4 (docs/bow-wave-4/, cloud work list item 14): a foiler's struts. A Moth flying has no hull in the water, so it
// left no wake and no spray at all: only its two struts cut the sea, each throwing a thin sheet either side of its leading
// edge and a rooster tail off its trailing edge, and leaving a narrow V of white behind. Each frame, for every foiler within
// reach of the camera, where each lifting foil's strut (straight up from the foil's centre to the hull) cuts the sea
// (Sailing::StrutCrossing):
//  - a blow and a streak of white on the wake grid (Sailing::StrutKickFor; every V4 tier, inside the drawn grid);
//  - spray from the pool's sheets, drops and mist (Sailing::StrutSprayFor; High and Ultra, a small share of the pool).
// Off with the rest of bow wave 4 (sailing.BowWave4 0, -SailingClassicBowWave4).

#include "WaterSurface.h"
#include "SailboatPawn.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "BowWave4.h"
#include "Waves.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace StrutSprayLocal
{
	constexpr double kReachM = 120.0;      // struts farther from the camera throw no spray and leave no mark (as UpdateSpray's)
	constexpr float kPoolShare = 0.1f;     // the share of the spray pool the struts may hold
	constexpr float kCameraFadeM = 2.f;    // quads shrink inside this distance of the camera
}

void AWaterSurface::UpdateStrutSpray(float DeltaSeconds)
{
	using namespace Sailing;
	using namespace StrutSprayLocal;
	const FWaveField* Waves = GetWaves();
	if (!BowWave4On() || !Waves || DeltaSeconds <= 0.f) return;
	const double T = GetSimTime();
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamWorld = CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation();
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), CamWorld);
	const FVector CamM3(CamM.X, CamM.Y, (CamWorld.Z - GetActorLocation().Z) / Sailing::CmPerMeter);
	static SailingArgs::FCachedFlag NoSprayArg(TEXT("SailingNoSpray"));
	const bool bSpray = Tier >= 2 && !NoSprayArg.Get() && Spray;
	const int32 Pool = Spray ? Spray->GetInstanceCount() : 0;
	const double Dense = double(FMath::Max(Pool, 1)) / 1200.0;
	const int32 Share = FMath::RoundToInt(kPoolShare * Pool);
	int32 Held = 0;
	if (bSpray) for (const FDroplet& D : Droplets) Held += D.bStrut;

	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;
		const FBoatModel& M = It->GetBoatModel();
		const FBoatConfig& Cfg = M.GetConfig();
		if (!Cfg.HasLiftingFoils()) continue;
		const FBoatTelemetry& Tm = M.GetTelemetry();
		const Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), CamM) > kReachM + Cfg.LengthOverall) continue;
		const double Speed = Tm.SpeedThroughWater;
		const FStrutKick Kick = StrutKickFor(Speed);
		const FStrutSpray Plan = StrutSprayFor(Speed, Dense);
		if (!Kick.bKick && Plan.Total() <= 0.0) continue;
		const FVector2D Fwd(FMath::Cos(Tm.Heading), FMath::Sin(Tm.Heading));
		const FVector2D Right(-Fwd.Y, Fwd.X);
		for (const FLiftingFoilDef& F : Cfg.LiftingFoils)
		{
			// The strut: straight up her body from the foil's centre to her bottom (body z 0, the design waterline: a foiler's
			// hull bottom is about there).
			const Vec3 Foot = M.BodyToWorld(F.Params.Center);
			const Vec3 Top = M.BodyToWorld(Vec3(F.Params.Center.X, F.Params.Center.Y, 0.0));
			Vec3 Cut;
			if (!StrutCrossing(Top, Foot, Waves->Height(Top.X, Top.Y, T), Waves->Height(Foot.X, Foot.Y, T), Cut)) continue;
			if (!It->bTrafficBoat) ++StrutStats.Crossings;
			if (Kick.bKick)
			{
				FWakeGrid::FKick K;
				K.At = FVector2D(Cut.X, Cut.Y);
				K.Radius = float(Kick.Radius);
				K.Down = float(Kick.Down);
				K.Foam = float(Kick.Foam);
				AddKick(K);
				if (!It->bTrafficBoat) ++StrutStats.Kicks;
			}
			if (!bSpray || FVector2D::Distance(FVector2D(Cut.X, Cut.Y), CamM) > kReachM) continue;
			const FVector P(Cut.X, Cut.Y, Cut.Z + 0.02);
			const float Near = FMath::Clamp(float(FVector::Dist(P, CamM3)) / kCameraFadeM, 0.35f, 1.f);
			auto Throw = [&](double PerS, ESprayKind Kind, double SizeK)
			{
				// Whole quads this frame, the remainder by chance (no state kept per strut).
				const double Want = PerS * DeltaSeconds;
				const int32 Count = int32(Want) + (SprayRng.FRand() < Want - double(int32(Want)) ? 1 : 0);
				for (int32 I = 0; I < Count; ++I)
				{
					if (Held >= Share || Droplets.Num() >= Pool) { ++StrutStats.Refused; continue; }
					const float Carry = float(Speed) * SprayRng.FRandRange(float(Plan.ForwardMin), float(Plan.ForwardMax));
					const float SideV = SprayRng.FRandRange(-float(Plan.Side), float(Plan.Side));
					FDroplet D;
					D.P = P;
					D.V = FVector(Fwd.X * Carry + Right.X * SideV, Fwd.Y * Carry + Right.Y * SideV, SprayRng.FRandRange(float(Plan.UpMin), float(Plan.UpMax)));
					D.Life = SprayRng.FRandRange(float(Plan.LifeMin), float(Plan.LifeMax));
					D.Size = SprayRng.FRandRange(float(Plan.SizeMin), float(Plan.SizeMax)) * float(SizeK) * Near;
					D.Kind = uint8(Kind);
					D.Seed = SprayRng.FRand();
					D.bStrut = 1;
					Droplets.Add(D);
					++Held;
					if (!It->bTrafficBoat) ++StrutStats.Quads;
				}
			};
			Throw(Plan.SheetsPerS, ESprayKind::Sheet, 1.0);
			Throw(Plan.DropsPerS, ESprayKind::Drops, 0.6);
			Throw(Plan.MistPerS, ESprayKind::Mist, 2.0);
		}
	}

	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugStrutSpray"));
	StrutStats.Seconds += DeltaSeconds;
	if (StrutStats.Seconds >= 1.f)
	{
		if (DebugArg.Get())
		{
			SAIL_LOG(Display, TEXT("StrutSpray debug: %.1f s strut crossings %d grid blows %d spray quads %d refused %d (pool share)"),
				StrutStats.Seconds, StrutStats.Crossings, StrutStats.Kicks, StrutStats.Quads, StrutStats.Refused);
		}
		StrutStats = FStrutStats();
	}
}
