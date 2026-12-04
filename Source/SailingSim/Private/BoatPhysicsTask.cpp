// Perf 1 fix 2: see BoatPhysicsTask.h.
#include "BoatPhysicsTask.h"
#include "BenchRunner.h"
#include "SailboatPawn.h"
#include "SailingGameMode.h"
#include "TrafficManager.h"
#include "MarinaActor.h"
#include "NavaidsActor.h"
#include "WaterSurface.h"
#include "SailingEnvironment.h"
#include "GameFramework/HUD.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

using namespace Sailing;

namespace
{
	TAutoConsoleVariable<int32> CVarAsyncPhysics(TEXT("sailing.AsyncPhysics"), 1,
		TEXT("1: the player's boat steps on a task while the rest of TG_PrePhysics ticks; 0: inline in the pawn's tick."));

	/** Adds Prerequisite to Tick unless it is there already; true if it was added. */
	bool Depend(FTickFunction& Tick, UObject* Object, FTickFunction& Prerequisite)
	{
		for (const FTickPrerequisite& P : Tick.GetPrerequisites())
		{
			if (P.PrerequisiteTickFunction == &Prerequisite) return false;
		}
		Tick.AddPrerequisite(Object, Prerequisite);
		return true;
	}
}

bool FBoatPose::BlendTo(Sailing::Vec3& InOutOrigin, Sailing::Quat& InOutQ, double T1, double RenderTime, double StepDt, double MaxMoveM, double MaxTurnRad, double& OutTime) const
{
	if (!bValid || !(T1 - Time > 0.5 * StepDt && T1 - Time < 1.5 * StepDt)) return false;
	if ((InOutOrigin - Origin).Length() >= MaxMoveM) return false;
	const Sailing::Quat& B = Orientation;
	const double Dot = FMath::Abs(InOutQ.X * B.X + InOutQ.Y * B.Y + InOutQ.Z * B.Z + InOutQ.W * B.W);
	if (Dot < FMath::Cos(0.5 * MaxTurnRad)) return false;
	const double A = FMath::Clamp((RenderTime - Time) / (T1 - Time), 0.0, 1.0);
	InOutOrigin = Sailing::Vec3(FMath::Lerp(Origin.X, InOutOrigin.X, A), FMath::Lerp(Origin.Y, InOutOrigin.Y, A), FMath::Lerp(Origin.Z, InOutOrigin.Z, A));
	const FQuat Q2 = FQuat::Slerp(FQuat(B.X, B.Y, B.Z, B.W), FQuat(InOutQ.X, InOutQ.Y, InOutQ.Z, InOutQ.W), A);
	InOutQ = Sailing::Quat(Q2.X, Q2.Y, Q2.Z, Q2.W);
	OutTime = FMath::Lerp(Time, T1, A);
	return true;
}

void FBoatStepJob::Run() const
{
	auto MarkBeforeLast = [this](int32 I)
	{
		if (!BeforeLast || I != Steps - 1) return;
		BeforeLast->Origin = Boat->OriginPosition();
		BeforeLast->Orientation = Boat->GetState().Orientation;
		BeforeLast->Time = Boat->GetState().Time;
		BeforeLast->bValid = true;
	};
	if (Stations && Stations->IsActive())
	{
		// A crew station: the station merge is the crew and the player both; taps and the dump count once.
		FStationInput In = StationInput;
		for (int32 I = 0; I < Steps; ++I)
		{
			*Controls = Stations->Step(*Boat, In, StepDt);
			In.GrindTaps = 0;
			In.bTravellerDump = false;
			MarkBeforeLast(I);
			Boat->Step(StepDt, *Controls, *Wind, Waves);
		}
		return;
	}
	for (int32 I = 0; I < Steps; ++I)
	{
		const FBoatControls Before = *Controls;
		const double Now = Boat->GetState().Time;
		const bool bAssist = bTrimAssist && Now - LastManualTrimTime > TrimIdleSeconds;
		// The assist waiting after the player's sheet, or turned off: the crew's body still answers the boat (see
		// LastManualHikeTime; Bean, Nov 11: the sailor moves in by reflex whatever the Trim assist setting).
		const bool bReflex = !bAssist && Now - LastManualHikeTime > TrimIdleSeconds;
		// Feedback #23: the player's held ease ends on a tack or a head-up even while the assist is waiting.
		if (!bAssist && !bSimple && !bReflex) Trim->CheckHeldEase(*Boat);
		if (bAssist || bSimple || bReflex)
		{
			const FBoatControls Assisted = Trim->Update(*Boat, *Controls, StepDt);
			if (bAssist)
			{
				*Controls = Assisted;
			}
			else if (!bSimple)
			{
				Controls->Hike = Assisted.Hike;
				Controls->CrewAft = Assisted.CrewAft;
			}
			else
			{
				// Simple layout: the crew handles traveler and sail shape; you keep the sheets and hiking.
				Controls->Traveler = Assisted.Traveler;
				Controls->Vang = Assisted.Vang;
				Controls->Cunningham = Assisted.Cunningham;
				Controls->Outhaul = Assisted.Outhaul;
				Controls->Backstay = Assisted.Backstay;
				if (bReflex)
				{
					Controls->Hike = Assisted.Hike;
					Controls->CrewAft = Assisted.CrewAft;
				}
			}
			// docs/moth-physics/: a foiler's twist grip is the sailor's hand on the tiller extension, flying her level, as the
			// body's balance is a reflex: it stays the crew's whether the sheets are the player's or the assist's (it was copied
			// only with the assist's sheets, so with the player's sheet in hand the elevator sat at its rigged angle).
			if (Boat->GetConfig().HasLiftingFoils()) Controls->ElevatorTrim = Assisted.ElevatorTrim;
			Controls->Tiller = Before.Tiller;
			Controls->bWingOnWing = Before.bWingOnWing;
		}
		if (Handling) Handling->Update(*Boat, *Controls, StepDt);
		MarkBeforeLast(I);
		if (Easy && EasyHelm && Easy->bEnabled) Boat->Step(StepDt, EasyHelm->Update(*Boat, *Controls, *Easy, StepDt), *Wind, Waves);
		else if (DemoIrons) Boat->Step(StepDt, DemoIrons->Controls(*Boat, *Controls, StepDt), *Wind, Waves);
		else Boat->Step(StepDt, *Controls, *Wind, Waves);
	}
}

bool FBoatPhysicsTask::AsyncEnabled()
{
	static SailingArgs::FCachedFlag SyncArg(TEXT("SailingSyncPhysics"));
	const bool bSyncArg = SyncArg.Get();
	return !bSyncArg && CVarAsyncPhysics.GetValueOnGameThread() != 0;
}

bool FBoatPhysicsTask::Start(ASailboatPawn* Pawn, FTickFunction& Join, const FBoatStepJob& Job)
{
	Wait();
	bool bAsync = AsyncEnabled() && Job.Steps > 0 && Join.IsTickFunctionRegistered() && Join.IsTickFunctionEnabled();
	// A reader ordered just now ticks after the join from the next frame (this frame's tick graph is already built).
	if (bAsync && OrderReaders(Pawn, Join)) bAsync = false;
	bRanAsync = bAsync;
	if (!bAsync)
	{
		Job.Run();
		return false;
	}
	bPending = true;
	Task = UE::Tasks::Launch(TEXT("SailboatPhysics"), [Job]()
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_BoatPhysicsTask);
		Job.Run();
	});
	return true;
}

void FBoatPhysicsTask::Wait()
{
	if (!bPending) return;
	Task.Wait();
	bPending = false;
}

bool FBoatPhysicsTask::OrderReaders(ASailboatPawn* Pawn, FTickFunction& Join)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastOrdered < 1.0) return false;
	LastOrdered = Now;
	UWorld* World = Pawn->GetWorld();
	if (!World) return false;
	bool bChanged = false;
	// Wind, waves and the clock are advanced in the game mode's tick: before the steps.
	if (ASailingGameMode* GM = World->GetAuthGameMode<ASailingGameMode>())
	{
		bChanged |= Depend(Pawn->PrimaryActorTick, GM, GM->PrimaryActorTick);
	}
	if (!Pawn->PrimaryActorTick.bHighPriority)
	{
		// Launch as early in TG_PrePhysics as its prerequisites allow, so the most work overlaps the steps.
		Pawn->PrimaryActorTick.SetPriorityIncludingPrerequisites(true);
	}
	// The pawn's own components (the camera boom, the crew's poseable meshes and grooms) after the rest of its tick.
	for (UActorComponent* C : Pawn->GetComponents())
	{
		if (C && C->PrimaryComponentTick.bCanEverTick) bChanged |= Depend(C->PrimaryComponentTick, Pawn, Join);
	}
	ATrafficManager* Traffic = nullptr;
	TArray<ASailboatPawn*> TrafficBoats;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A == Pawn || !A->PrimaryActorTick.bCanEverTick) continue;
		if (ASailboatPawn* Other = Cast<ASailboatPawn>(A))
		{
			if (Other->bTrafficBoat) TrafficBoats.Add(Other);
			continue;
		}
		if (ATrafficManager* T = Cast<ATrafficManager>(A)) Traffic = T;
		// Who reads the player's boat (its state, its clock through GetSimTime, its obstacles) or may reset it (the HUD's
		// scripted keys).
		const bool bReader = A->IsA<ATrafficManager>() || A->IsA<AMarinaActor>() || A->IsA<AHUD>() || A->IsA<AWaterSurface>()
			|| A->IsA<ASailingEnvironment>() || A->IsA<ANavaidsActor>();
		if (bReader) bChanged |= Depend(A->PrimaryActorTick, Pawn, Join);
	}
	// The AI boats draw what the traffic simulation stepped this frame (not a race against it).
	if (Traffic)
	{
		for (ASailboatPawn* B : TrafficBoats) Depend(B->PrimaryActorTick, Traffic, Traffic->PrimaryActorTick);
	}
	return bChanged;
}

void FBoatPhysicsTask::RegisterJoin(ASailboatPawn* Pawn, FBoatPhysicsJoinTick& Join, bool bRegister)
{
	if (bRegister)
	{
		if (Join.IsTickFunctionRegistered() || !Pawn->GetLevel()) return;
		Join.Pawn = Pawn;
		Join.TickGroup = TG_PostPhysics;
		Join.EndTickGroup = TG_PostPhysics;
		Join.bCanEverTick = true;
		Join.bStartWithTickEnabled = true;
		Join.bTickEvenWhenPaused = Pawn->PrimaryActorTick.bTickEvenWhenPaused;
		Join.RegisterTickFunction(Pawn->GetLevel());
		Join.AddPrerequisite(Pawn, Pawn->PrimaryActorTick);
	}
	else if (Join.IsTickFunctionRegistered())
	{
		Join.UnRegisterTickFunction();
	}
}

void FBoatPhysicsJoinTick::ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent)
{
	if (IsValid(Pawn) && Pawn->PhysicsTask.IsPending())
	{
		Pawn->TickAfterPhysics(DeltaTime);
	}
}
