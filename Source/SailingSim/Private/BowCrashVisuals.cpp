// The bow crash kit (docs/bow-crash/): what a hull sailing into the waves does to the water. Sailing::FBowCrash (BowCrash.h)
// follows a contact strip on every hull against the waves; here its contacts become blows on the wake grid (a ring the
// solver carries off and a patch of foam the foam grid ages, so the sea keeps the mark of a slam), on every tier the wake
// grid runs on (Medium and up). AWaterSurface::UpdateSpray throws the spray (High and Ultra) from the same contacts, and the
// pawn jumps the bow's curl with the strip's slam pulse (UpdateBowWave) and reads it for the buffet, the wet band and the
// slap's sound.

#include "WaterSurface.h"
#include "BowSplitSwitch.h"
#include "SprayPolish.h"
#include "SailboatPawn.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "BenchRunner.h"
#include "Waves.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"

namespace BowCrashLocal
{
	// The release switch. 0 here ships the bow as it was before the bow crash kit (the one-point slam).
	int32 GBowCrash = 1;
	FAutoConsoleVariableRef CVarBowCrash(TEXT("sailing.BowCrash"), GBowCrash,
		TEXT("Bow crash kit (1 on, 0 off): slams along every hull, spray wings along the flare, the curl jumping, the wake grid's ring and foam, side slaps."));

	constexpr double kReachM = 120.0;   // boats farther from the camera have no strip (as UpdateSpray's)
}

namespace BowSplitLocal
{
	// The Christmas V1 bow pass (docs/bow-split/, BowSplit.h). 0 ships the bow crash kit's bow as it was.
	int32 GBowSplit = 1;
	int32 GMediumBowSpray = 0;
	FAutoConsoleVariableRef CVarMediumBowSpray(TEXT("sailing.MediumBowSpray"), GMediumBowSpray,
		TEXT("Medium bow spray (1 on, 0 off, the default): a 300-quad spray pool on Medium for the player's bow (docs/bow-split/)."));
	FAutoConsoleVariableRef CVarBowSplit(TEXT("sailing.BowSplit"), GBowSplit,
		TEXT("Bow split (1 on, 0 off): the cleft at the stem, the curl peeling down both shoulders earlier, the slam's crest running aft, heel-sided spray and windblown mist."));
}

bool SailingBowSplit::MediumBowSpray()
{
	static SailingArgs::FOnce ArgOnce;
	if (ArgOnce.Take())
	{
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingMediumBowSpray="), V)) BowSplitLocal::GMediumBowSpray = V;
	}
	return BowSplitLocal::GMediumBowSpray != 0;
}

bool SailingBowSplit::On()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicBowSplit"));
	return BowSplitLocal::GBowSplit != 0 && !ClassicArg.Get() && AWaterSurface::BowCrashOn();
}

namespace SprayPolishLocal
{
	// Spray polish (SprayPolish.h). 0 draws the spray quads as SprayQuadFor makes them.
	int32 GSprayPolish = 1;
	FAutoConsoleVariableRef CVarSprayPolish(TEXT("sailing.SprayPolish"), GSprayPolish,
		TEXT("Spray polish (1 on, 0 off): near bow sheets and drops capped in size and aspect, sheets drawn softer, their ink kept."));
}

bool SailingSprayPolish::On()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicSprayPolish"));
	return SprayPolishLocal::GSprayPolish != 0 && !ClassicArg.Get();
}

bool AWaterSurface::BowCrashOn()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicBowCrash"));
	return BowCrashLocal::GBowCrash != 0 && !ClassicArg.Get();
}

const Sailing::FBowCrash* AWaterSurface::BowCrashFor(const AActor* Boat) const
{
	if (!Boat || !BowCrashOn()) return nullptr;
	return BowCrashStrips.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Boat)));
}

void AWaterSurface::UpdateBowCrash(float DeltaSeconds)
{
	using namespace Sailing;
	using namespace BowCrashLocal;
	const FWaveField* Waves = GetWaves();
	if (!BowCrashOn() || !Waves)
	{
		BowCrashStrips.Reset();
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const double T = GetSimTime();
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamWorld = CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation();
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), CamWorld);
	const auto Sea = [Waves, T](double X, double Y, double& H, double& Vz)
	{
		double Sx, Sy;
		Waves->Sample(X, Y, T, H, Vz, Sx, Sy);
	};

	TSet<TWeakObjectPtr<AActor>> Seen;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;
		const FBoatModel& M = It->GetBoatModel();
		const FBoatConfig& Cfg = M.GetConfig();
		if (Cfg.Hulls.empty() || M.GetTelemetry().bFoiling) continue;   // a foiler flying has no bow in the water
		const Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), CamM) > kReachM + Cfg.LengthOverall) continue;
		Seen.Add(*It);
		FBowCrash& Strip = BowCrashStrips.FindOrAdd(*It);
		// (Configured again when she is swapped for another boat: her hulls changed.)
		if (!Strip.IsConfiguredFor(Cfg))
		{
			Strip.Configure(Cfg, M.HullDepth());
		}
		Strip.Update(Dt, O, M.GetState().Orientation, Sea);
		if (!It->bTrafficBoat)
		{
			for (const FBowCrashEvent& E : Strip.Events())
			{
				(E.Kind == EBowCrashKind::Entry ? BowCrashStats.Entries : BowCrashStats.Slaps) += 1;
				BowCrashStats.MaxClosing = FMath::Max(BowCrashStats.MaxClosing, float(E.Closing));
			}
		}
		if (Strip.Events().empty()) continue;

		// The sea keeps the mark: one blow at each skin point that hit (the solver makes the surge and the ring, the foam grid
		// ages the white patch), at most kBowCrashKicksPerBoat a frame, the hardest first.
		TArray<const FBowCrashEvent*, TInlineAllocator<32>> Hits;
		for (const FBowCrashEvent& E : Strip.Events()) Hits.Add(&E);
		Hits.Sort([](const FBowCrashEvent& A, const FBowCrashEvent& B) { return A.Closing > B.Closing; });
		for (int32 I = 0; I < Hits.Num() && I < kBowCrashKicksPerBoat; ++I)
		{
			const FBowCrashEvent& E = *Hits[I];
			const double Scale = FMath::Clamp(Cfg.Hulls[E.Hull].MaxHalfBeam / 1.2, 0.5, 1.5);
			const FBowCrashKick K = BowCrashKickFor(E, Scale);
			FWakeGrid::FKick Kick;
			Kick.At = FVector2D(E.At.X, E.At.Y);
			Kick.Radius = float(K.Radius);
			Kick.Down = float(K.Down);
			Kick.Foam = float(K.Foam);
			AddKick(Kick);
		}
	}
	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugBowCrash"));
	BowCrashStats.Seconds += Dt;
	if (BowCrashStats.Seconds >= 1.f)
	{
		if (DebugArg.Get())
		{
			SAIL_LOG(Display, TEXT("BowCrash debug: %.1f s entries %d slaps %d max closing %.2f m/s bow spray thrown %d refused %d (pool share)"),
				BowCrashStats.Seconds, BowCrashStats.Entries, BowCrashStats.Slaps, BowCrashStats.MaxClosing, BowCrashStats.Emitted, BowCrashStats.Refused);
		}
		BowCrashStats = FBowCrashStats();
	}
	// Boats gone out of reach (or removed) start afresh when they come back.
	for (auto Iter = BowCrashStrips.CreateIterator(); Iter; ++Iter)
	{
		if (!Iter.Key().IsValid() || !Seen.Contains(Iter.Key())) Iter.RemoveCurrent();
	}
}
