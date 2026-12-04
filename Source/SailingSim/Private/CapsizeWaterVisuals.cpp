// Capsize water, step 1 (docs/capsize-water/): what a boat going over, lying in the water and coming back up does to the
// water around her. Sailing::FCapsizeWater (CapsizeWater.h) follows points on her hull, rig and sails against the waves;
// here their contacts become
//  - the slap: a sheet squirting out along the surface from what hit first, tearing into drops, and a puff of mist from
//    the air pushed out from under a sail (the spray pool's kinds, High and Ultra);
//  - the surge and rings: a blow on the wake grid where it hit (FWakeGrid::FKick), which the solver carries off as waves;
//  - foam: where it hit, where a point lies working up and down against the waves, behind a spar dragged through the
//    water, and a fleck wherever one of the splash's drops falls back;
//  - the calm patch under a sail lying on the water (the grid's slick channel);
//  - streams and drips off the sail, boom, board and hull as they come out carrying water (the player's boat).
// The wake grid runs on Medium too, so Medium gets the rings and foam; the spray, like the bow's, is High and Ultra.

#include "WaterSurface.h"
#include "SailboatPawn.h"
#include "SailingFrame.h"
#include "SailingSettings.h"
#include "SailingSim.h"
#include "BenchRunner.h"
#include "Waves.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "HAL/IConsoleManager.h"

namespace CapsizeWaterLocal
{
	// The release switch. 0 here ships a capsize as it was before capsize water.
	int32 GCapsizeWater = 1;
	FAutoConsoleVariableRef CVarCapsizeWater(TEXT("sailing.CapsizeWater"), GCapsizeWater,
		TEXT("Capsize water (1 on, 0 off): the splash, rings, foam and streams of a boat capsizing, lying in the water and coming back up."));

	constexpr int32 kMaxKicks = 256;          // blows waiting for the wake grid's next step
	constexpr float kPoolShare = 0.4f;        // the share of the spray pool a capsize may hold (the bow and the storm keep theirs)
	constexpr float kCameraFadeM = 2.f;       // splash quads shrink inside this distance of the camera (overdraw, flat edges)
	constexpr double kReachM = 120.0;         // boats farther from the camera make none (as UpdateSpray's)
	// Blows per boat per frame. PC stills of f84b6e9: blows piled on one spot (every entry pushing down at up to 1.5 m/s,
	// a 5 cm push from each drop landing, a dragged spar's 15 a second) raised the grid to its 0.6 m clamp in a white wall.
	// A slap's blow is now 0.35 m/s at most: about 4 cm of ring on the grid (the solver, offline), knee-high spray above it.
	constexpr int32 kKicksPerBoat = 16;
	constexpr float kMaxDown = 0.35f;
}

bool AWaterSurface::CapsizeWaterOn()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicCapsizeWater"));
	return CapsizeWaterLocal::GCapsizeWater != 0 && !ClassicArg.Get();
}

void AWaterSurface::AddKick(const FWakeGrid::FKick& Kick)
{
	if (PendingKicks.Num() < CapsizeWaterLocal::kMaxKicks) PendingKicks.Add(Kick);
}

void AWaterSurface::UpdateCapsizeWater(float DeltaSeconds)
{
	using namespace Sailing;
	using namespace CapsizeWaterLocal;
	const FWaveField* Waves = GetWaves();
	if (!CapsizeWaterOn() || !Waves || DeltaSeconds <= 0.f)
	{
		if (!CapsizeWaterOn()) CapsizeContacts.Reset();
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const double T = GetSimTime();
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamWorld = CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation();
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), CamWorld);
	const FVector CamM3(CamM.X, CamM.Y, (CamWorld.Z - GetActorLocation().Z) / CmPerMeter); // as UpdateSpray's
	const auto WaterHeight = [Waves, T](double X, double Y) { return Waves->Height(X, Y, T); };

	// The spray (High and Ultra, as the bow's): its pool and the capsize's share of it.
	static SailingArgs::FCachedFlag NoSprayArg(TEXT("SailingNoSpray"));
	const bool bSpray = Tier >= 2 && !NoSprayArg.Get();
	const int32 Pool = Spray ? Spray->GetInstanceCount() : (USailingSettings::Get()->Quality == ESailingQuality::Ultra ? 3000 : 1200);
	const float Dense = float(Pool) / 1200.f;
	int32 Held = 0;
	for (const FDroplet& D : Droplets) Held += D.bCapsize;
	const int32 Share = FMath::RoundToInt(kPoolShare * Pool);
	auto Emit = [&](const FVector& P, const FVector& V, float Size, ESprayKind Kind, float Life)
	{
		if (!bSpray || Held >= Share || Droplets.Num() >= Pool) return;
		// Inside a couple of metres of the camera (the cockpit, the helm) a quad is shrunk: up close a big see-through card
		// costs the most fill and shows its flat edge.
		const float Near = FMath::Clamp(float(FVector::Dist(P, CamM3)) / kCameraFadeM, 0.35f, 1.f);
		FDroplet D;
		D.P = P;
		D.V = V;
		D.Life = Life;
		D.Size = Size * Near;
		D.Kind = uint8(Kind);
		D.Seed = SprayRng.FRand();
		D.bCapsize = 1;
		Droplets.Add(D);
		++Held;
	};
	auto Chance = [this](float Rate) { return SprayRng.FRand() < Rate; };

	TSet<TWeakObjectPtr<AActor>> Seen;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;
		const FBoatModel& M = It->GetBoatModel();
		const FBoatConfig& Cfg = M.GetConfig();
		if (Cfg.Hulls.empty()) continue;
		const Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), CamM) > kReachM + Cfg.LengthOverall) continue;
		Seen.Add(*It);
		FCapsizeWater& Contacts = CapsizeContacts.FindOrAdd(*It);
		if (!Contacts.IsConfigured()) Contacts.Configure(Cfg, M.HullDepth());
		const FBoatState& S = M.GetState();
		Contacts.Update(Dt, O, S.Orientation, S.BoomAngle, S.JibAngle, WaterHeight);
		if (!Contacts.IsActive()) continue;

		const bool bPlayer = !It->bTrafficBoat;
		// AI boats: half the spray and no streams (a fleet capsize nearby looks right without the cost).
		const float Sc = float(CapsizeSplashScale(Cfg.Type)) * (bPlayer ? 1.f : 0.5f);
		const float RootSc = FMath::Sqrt(Sc);
		int32 BoatKicks = 0;
		auto Kick = [&](const FWakeGrid::FKick& K)
		{
			if (BoatKicks >= kKicksPerBoat) return;
			++BoatKicks;
			AddKick(K);
		};
		for (const FWaterContactEvent& E : Contacts.Events())
		{
			const FVector P(E.At.X, E.At.Y, Waves->Height(E.At.X, E.At.Y, T) + 0.03);
			const FVector2D At(E.At.X, E.At.Y);
			const FVector V(E.Velocity.X, E.Velocity.Y, E.Velocity.Z);
			switch (E.Kind)
			{
			case EWaterContact::Entry:
			{
				// The slap. Amp ~1 for a dinghy's sail strip coming down at 3 m/s; 0.3 for a mast section.
				const float Amp = FMath::Clamp(FMath::Sqrt(float(E.Strength)) / 3.f, 0.15f, 2.5f);
				const FVector2D Sweep(V.X, V.Y);
				const bool bSweep = Sweep.Size() > 0.3f;
				const int32 Count = FMath::Min(FMath::RoundToInt(Dense * (bPlayer ? 1.f : 0.5f) * (2.f + 6.f * Amp)), 24);
				for (int32 I = 0; I < Count; ++I)
				{
					// The flat plate's jet: out along the surface, mostly the way the part was sweeping, then up.
					const float Spread = SprayRng.FRandRange(-1.1f, 1.1f);
					const FVector2D Dir2 = bSweep ? Sweep.GetSafeNormal().GetRotated(FMath::RadiansToDegrees(Spread)) : FVector2D(1.f, 0.f).GetRotated(SprayRng.FRandRange(0.f, 360.f));
					const float Out = SprayRng.FRandRange(0.8f, 2.4f) * FMath::Sqrt(Amp) * RootSc;
					const float Up = SprayRng.FRandRange(1.f, 3.f) * FMath::Sqrt(Amp) * RootSc;
					const FVector Jet(Dir2.X * Out, Dir2.Y * Out, Up);
					Emit(P, Jet, SprayRng.FRandRange(0.25f, 0.6f) * RootSc, ESprayKind::Sheet, SprayRng.FRandRange(0.35f, 0.6f));
					if (I % 2 == 0) Emit(P + FVector(0, 0, 0.05), Jet * 1.2f + FVector(0, 0, 0.5f), SprayRng.FRandRange(0.06f, 0.15f) * RootSc, ESprayKind::Drops, SprayRng.FRandRange(0.6f, 1.1f));
				}
				// The air pushed out from under a sail (or a big hull landing): a short puff of mist that drifts off.
				if (Amp > 0.8f && (E.Part == EWaterPart::Sail || E.Part == EWaterPart::Hull))
				{
					const int32 Puffs = Chance(0.5f) ? 2 : 1;
					for (int32 I = 0; I < Puffs; ++I)
					{
						Emit(P + FVector(0, 0, 0.2), FVector(SprayRng.FRandRange(-0.5f, 0.5f), SprayRng.FRandRange(-0.5f, 0.5f), 0.4f),
							SprayRng.FRandRange(0.8f, 1.6f) * Sc, ESprayKind::Mist, SprayRng.FRandRange(1.2f, 2.f));
					}
				}
				// The blow on the surface: the solver makes the surge and the rings. Foam where it hit; a sail leaves a
				// calm patch where it lies.
				FWakeGrid::FKick K;
				K.At = At;
				K.Radius = FMath::Clamp(0.6f * FMath::Sqrt(float(E.Area)), 0.2f, 1.5f) * RootSc;
				K.Down = FMath::Min(0.07f * FMath::Sqrt(float(E.Strength)), kMaxDown);
				K.Foam = FMath::Clamp(0.3f + 0.25f * Amp, 0.f, 0.95f);
				K.Calm = E.Part == EWaterPart::Sail ? 0.6f : 0.f;
				Kick(K);
				break;
			}
			case EWaterContact::Drag:
				// A spar or rail dragged through the water: a white streak behind it, and a little torn water off it.
				if (Chance(8.f * Dt)) Kick({ At, 0.3f * RootSc, 0.f, FMath::Clamp(0.4f + 0.1f * float(E.Strength), 0.f, 0.8f), 0.f });
				if (bPlayer && Chance(2.f * Dt)) Emit(P, V * 0.3f + FVector(0, 0, 0.6f), 0.15f * RootSc, ESprayKind::Sheet, SprayRng.FRandRange(0.3f, 0.5f));
				break;
			case EWaterContact::Churn:
				// Working up and down against the waves: the band of foam along a boat lying in a sea.
				if (Chance(3.f * Dt)) Kick({ At, 0.35f, 0.f, FMath::Clamp(0.25f * float(E.Strength) + 0.1f, 0.f, 0.45f), 0.f });
				break;
			case EWaterContact::Drain:
			{
				// Water streaming off what came out: the sail's leech and foot in curtains, then drips; the player's boat only.
				if (!bPlayer) break;
				const float Rate = float(E.Strength) * (E.Part == EWaterPart::Sail ? 14.f : 5.f) * Sc;
				const FVector From(E.At.X, E.At.Y, E.At.Z - 0.02);
				const FVector Carry(V.X * 0.8f, V.Y * 0.8f, FMath::Min(float(V.Z), 0.f) - 0.3f);
				if (Chance(Rate * Dt)) Emit(From, Carry + FVector(SprayRng.FRandRange(-0.1f, 0.1f), SprayRng.FRandRange(-0.1f, 0.1f), 0.f),
					SprayRng.FRandRange(0.04f, 0.09f), ESprayKind::Drops, SprayRng.FRandRange(1.f, 1.6f));
				if (E.Part == EWaterPart::Sail && E.Strength > 0.5 && Chance(4.f * Dt))
					Emit(From, Carry - FVector(0, 0, 0.7f), SprayRng.FRandRange(0.1f, 0.18f), ESprayKind::Sheet, SprayRng.FRandRange(0.4f, 0.7f));
				break;
			}
			}
		}
		// A sail lying on the water damps the ripples over it (the slick channel), topped up while it lies there.
		const std::vector<FWaterContactPoint>& Points = Contacts.Points();
		const std::vector<double>& Depths = Contacts.Depths();
		const std::vector<Vec3>& Where = Contacts.Positions();
		for (int32 I = 0; I < int32(Points.size()) && I < int32(Where.size()); ++I)
		{
			if (Points[I].Part != EWaterPart::Sail || Depths[I] <= 0.0 || Depths[I] > 0.5 || !Chance(2.f * Dt)) continue;
			Kick({ FVector2D(Where[I].X, Where[I].Y), FMath::Clamp(0.7f * FMath::Sqrt(float(Points[I].Area)), 0.3f, 2.f), 0.f, 0.f, 0.8f });
		}
	}
	// Boats gone out of reach (or removed) start afresh when they come back.
	for (auto Iter = CapsizeContacts.CreateIterator(); Iter; ++Iter)
	{
		if (!Iter.Key().IsValid() || !Seen.Contains(Iter.Key())) Iter.RemoveCurrent();
	}
}
