#include "Misc/AutomationTest.h"
#include "WakeGrid.h"
#include "Math/RandomStream.h"

// docs/wake-blend/ (Dec 4 2026): the wake grid steps at a fixed 30 Hz on a worker and the water drew the newest finished
// step as it came, a frame late, so at 45-60 fps the wake moved on some frames and held on others. The water now blends
// two of the last three steps on FWakeBlendClock's render clock. This replays recorded frame times through the game's
// pipeline (UpdateWakeGrid: each frame's time handed to the worker, FWakeGrid::TakeSteps's fixed steps, the finished step
// back a frame later, FWakeBlendClock::Arrive and Advance) and holds the drawn wake's time to each frame's length.
// The PC's traces are the ones SailingSim.Visual.DetailBlendClock replays (docs/small-wave-stutter/).
#include "DetailBlendTraces.inl"

namespace
{
	constexpr EAutomationTestFlags WakeBlendFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FWakeReplay
	{
		int32 Frames = 0, OnPace = 0, Backward = 0, Held = 0;
		double MaxLagMs = 0.0;   // the drawn wake behind the frame's own time, at most
	};

	/** Frame lengths (s). bClassic: the newest step drawn alone (the old way). LateEvery > 0: every so many frames the
	 *  worker's step is not ready and arrives a frame later. */
	FWakeReplay ReplayWake(const TArray<double>& FrameDt, bool bClassic, int32 LateEvery = 0, int32 Warmup = 60)
	{
		FWakeBlendClock Clock;
		float Accumulator = 0.f;
		int64 Steps = 0;
		bool bPending = false;
		int64 PendingSteps = 0;
		double Now = 0.0;
		float Pending = 0.f;   // time since the worker's last launch
		TArray<double> Drawn, FrameTime;
		for (int32 I = 0; I < FrameDt.Num(); ++I)
		{
			const double Dt = FrameDt[I];
			Now += Dt;
			const bool bLate = LateEvery > 0 && I % LateEvery == 0;
			if (bPending && !bLate)
			{
				Clock.Arrive(double(PendingSteps) * FWakeGrid::kStepSeconds);
				bPending = false;
			}
			const FWakeBlendClock::FPick Pick = Clock.Advance(Dt);
			const int32 Newest = Clock.NewestSlot();
			double T = 0.0;
			if (Newest >= 0)
			{
				T = bClassic ? Clock.SlotTime(Newest)
					: FMath::Lerp(Clock.SlotTime(Pick.Older), Clock.SlotTime(Pick.Newer), double(Pick.Blend));
			}
			Drawn.Add(T);
			FrameTime.Add(Now);
			// The worker takes the time since its last launch (all of it when it was late).
			Pending += float(Dt);
			if (!bPending)
			{
				Steps += FWakeGrid::TakeSteps(Accumulator, Pending);
				Pending = 0.f;
				PendingSteps = Steps;
				bPending = true;
			}
		}
		FWakeReplay R;
		for (int32 I = FMath::Max(Warmup, 1); I < Drawn.Num(); ++I)
		{
			const double DT = FrameDt[I];
			const double DS = Drawn[I] - Drawn[I - 1];
			++R.Frames;
			R.OnPace += FMath::Abs(DS - DT) <= 0.1 * DT;
			R.Backward += DS < -1e-9;
			R.Held += DS < 1e-9;
			R.MaxLagMs = FMath::Max(R.MaxLagMs, (FrameTime[I] - Drawn[I]) * 1000.0);
		}
		return R;
	}

	FString Describe(const FWakeReplay& R)
	{
		return FString::Printf(TEXT("on pace (within 10%%) %.1f%%, held %.1f%%, stepped back %d, lag behind the frame at most %.0f ms"),
			100.0 * R.OnPace / FMath::Max(R.Frames, 1), 100.0 * R.Held / FMath::Max(R.Frames, 1), R.Backward, R.MaxLagMs);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWakeBlendClockTest, "SailingSim.Visual.WakeBlendClock", WakeBlendFlags)
bool FWakeBlendClockTest::RunTest(const FString&)
{
	struct FTrace { const TCHAR* Name; const double* Ms; int32 Num; };
	const FTrace Traces[] = {
		{ TEXT("PC VSync off"), kTraceVSyncOffMs, int32(UE_ARRAY_COUNT(kTraceVSyncOffMs)) },
		{ TEXT("PC VSync on"), kTraceVSyncOnMs, int32(UE_ARRAY_COUNT(kTraceVSyncOnMs)) },
		{ TEXT("PC after #839"), kTraceWarm839Ms, int32(UE_ARRAY_COUNT(kTraceWarm839Ms)) },
		{ TEXT("PC 40 fps cap"), kTraceCap40Ms, int32(UE_ARRAY_COUNT(kTraceCap40Ms)) },
	};
	TArray<TPair<FString, TArray<double>>> Runs;
	for (const FTrace& Tr : Traces)
	{
		TArray<double> Dt;
		for (int32 I = 0; I < Tr.Num; ++I) Dt.Add(Tr.Ms[I] / 1000.0);
		Runs.Emplace(FString(Tr.Name), Dt);
	}
	for (const double Fps : { 60.0, 45.0 })
	{
		TArray<double> Dt;
		Dt.Init(1.0 / Fps, 900);
		Runs.Emplace(FString::Printf(TEXT("Exact %.0f fps"), Fps), Dt);
	}
	for (const TPair<FString, TArray<double>>& Run : Runs)
	{
		const FWakeReplay New = ReplayWake(Run.Value, false);
		const FWakeReplay Old = ReplayWake(Run.Value, true);
		AddInfo(FString::Printf(TEXT("%s: now %s"), *Run.Key, *Describe(New)));
		AddInfo(FString::Printf(TEXT("%s: before %s"), *Run.Key, *Describe(Old)));
		TestTrue(FString::Printf(TEXT("%s: the wake keeps pace (within 10%%) on 99%% of frames"), *Run.Key), New.OnPace >= 0.99 * New.Frames);
		TestEqual(FString::Printf(TEXT("%s: the wake never steps back"), *Run.Key), New.Backward, 0);
		// The price: about a step more behind the boat than before (the newest step was drawn a frame late already).
		TestTrue(FString::Printf(TEXT("%s: the drawn wake at most 100 ms behind the frame"), *Run.Key), New.MaxLagMs < 100.0);
		// (The replay sees the fault it fixes: the newest alone held or jumped on most frames.)
		TestTrue(FString::Printf(TEXT("%s: the old way replays as the judder"), *Run.Key), Old.OnPace < 0.5 * Old.Frames);
	}
	// The worker late every seventh frame (its step arrives a frame later): still on pace.
	{
		TArray<double> Dt;
		Dt.Init(1.0 / 60.0, 900);
		const FWakeReplay New = ReplayWake(Dt, false, 7);
		AddInfo(FString::Printf(TEXT("60 fps, worker late every 7th frame: %s"), *Describe(New)));
		TestTrue(TEXT("Late worker: on pace on 99% of frames"), New.OnPace >= 0.99 * New.Frames);
		TestEqual(TEXT("Late worker: never steps back"), New.Backward, 0);
	}
	// Jittery frames with a late worker (QA, Dec 4: the clock used to jump back a step when it ran past the newest step):
	// 30 fps with 30% jitter and the worker late every tenth frame, and 5-50 ms frames late every third, 50 seeds each.
	// The wake never steps back.
	{
		int32 Backward = 0, JitterRuns = 0;
		for (int32 Seed = 1; Seed <= 50; ++Seed)
		{
			FRandomStream Rng(Seed);
			TArray<double> A, B;
			for (int32 I = 0; I < 600; ++I)
			{
				A.Add((1.0 / 30.0) * Rng.FRandRange(0.7f, 1.3f));
				B.Add(Rng.FRandRange(0.005f, 0.05f));
			}
			Backward += ReplayWake(A, false, 10).Backward + ReplayWake(B, false, 3).Backward;
			JitterRuns += 2;
		}
		AddInfo(FString::Printf(TEXT("Jittery frames, late worker: %d backward steps over %d runs"), Backward, JitterRuns));
		TestEqual(TEXT("Jittery frames, late worker: the wake never steps back"), Backward, 0);
	}
	// Photo mode holds the world (no sim time): the wake stands still and starts again on pace.
	{
		TArray<double> Dt;
		for (int32 I = 0; I < 900; ++I) Dt.Add(I >= 300 && I < 500 ? 0.0 : 1.0 / 60.0);
		const FWakeReplay New = ReplayWake(Dt, false);
		AddInfo(FString::Printf(TEXT("Held 200 frames: %s"), *Describe(New)));
		TestEqual(TEXT("Held: never steps back"), New.Backward, 0);
		TestTrue(TEXT("Held: on pace on 99% of frames (held frames are zero-length: on pace)"), New.OnPace >= 0.99 * New.Frames);
	}
	// A quarter-second hitch (past the solver's four-step cap, which drops the rest): back on pace within a few frames.
	{
		TArray<double> Dt;
		Dt.Init(1.0 / 60.0, 900);
		Dt[450] = 0.25;
		const FWakeReplay New = ReplayWake(Dt, false);
		AddInfo(FString::Printf(TEXT("A 250 ms hitch: %s"), *Describe(New)));
		TestEqual(TEXT("Hitch: never steps back"), New.Backward, 0);
		TestTrue(TEXT("Hitch: off pace only around it"), New.Frames - New.OnPace <= 8);
	}
	// The clock's own rules: the newest alone until three steps are in; a repeated step goes over the newest; time going
	// back (a new grid) starts again.
	{
		FWakeBlendClock C;
		TestEqual(TEXT("First step: slot 0"), C.Arrive(1.0), 0);
		FWakeBlendClock::FPick P = C.Advance(0.016);
		TestTrue(TEXT("One step: the newest alone"), P.Older == 0 && P.Newer == 0 && P.Blend == 1.f);
		TestEqual(TEXT("The same step again: the newest slot"), C.Arrive(1.0), 0);
		TestEqual(TEXT("Second step: slot 1"), C.Arrive(1.0 + FWakeGrid::kStepSeconds), 1);
		TestEqual(TEXT("Third step: slot 2"), C.Arrive(1.0 + 2.0 * FWakeGrid::kStepSeconds), 2);
		P = C.Advance(0.016);
		// Exactly on the middle step: either pair draws it (rounding decides which side of it the clock lands).
		const bool bOnMiddle = (P.Older == 1 && P.Newer == 2 && FMath::IsNearlyEqual(P.Blend, 0.f, 1e-4f))
			|| (P.Older == 0 && P.Newer == 1 && FMath::IsNearlyEqual(P.Blend, 1.f, 1e-4f));
		TestTrue(TEXT("Three steps: the clock starts a step behind the newest"), bOnMiddle
			&& FMath::IsNearlyEqual(C.RenderTime(), 1.0 + FWakeGrid::kStepSeconds, 1e-6));
		TestEqual(TEXT("Fourth step: over the oldest"), C.Arrive(1.0 + 3.0 * FWakeGrid::kStepSeconds), 0);
		TestEqual(TEXT("Time going back: starts again in slot 0"), C.Arrive(0.5), 0);
		P = C.Advance(0.016);
		TestTrue(TEXT("After a restart: the newest alone"), P.Older == 0 && P.Newer == 0);
	}
	return true;
}
