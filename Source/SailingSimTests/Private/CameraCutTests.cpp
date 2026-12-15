#include "Misc/AutomationTest.h"
#include "BareTestWorld.h"
#include "BenchRunner.h"
#include "ChaseCamera.h"
#include "SailboatPawn.h"
#include "WaterSurface.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags CameraCutFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	struct FCameraCutWorld : FBareTestWorld { FCameraCutWorld() : FBareTestWorld(TEXT("SailingCameraCutWorld")) {} };
}

// docs/camera-cut/: every jump of your view (Helm, back to Chase, a mounted camera, a reset) is flagged as a camera cut for
// this frame and the next (a reset three frames) (no motion blur, no TSR history across it), and no longer; an AI boat never flags one;
// -SailingClassicCameraCut turns it off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCameraCutTest, "SailingSim.Smoke.CameraCut", CameraCutFlags)
bool FSailingCameraCutTest::RunTest(const FString&)
{
	const FString WasLine = FCommandLine::Get();
	FCameraCutWorld W;
	W.World->SpawnActor<AWaterSurface>(FVector::ZeroVector, FRotator::ZeroRotator);
	ASailboatPawn* Boat = W.World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
	ASailboatPawn* Ai = W.World->SpawnActorDeferred<ASailboatPawn>(ASailboatPawn::StaticClass(), FTransform(FVector(9000.f, 0.f, 0.f)));
	if (!TestNotNull(TEXT("A boat"), Boat) || !TestNotNull(TEXT("An AI boat"), Ai)) return false;
	Ai->bTrafficBoat = true;
	Ai->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	Ai->AutoPossessAI = EAutoPossessAI::Disabled;
	Ai->FinishSpawning(FTransform(FVector(9000.f, 0.f, 0.f)));
	Ai->InitTraffic(0, 90.0, 0.0, 0.0);
	W.Tick(10);
	TestFalse(TEXT("Sailing along: no cut pending"), Boat->IsCameraCutPending());

	auto Cut = [&](const TCHAR* What, TFunctionRef<void()> Do)
	{
		const int32 Before = Boat->GetCameraCutsMarked();
		Do();
		TestTrue(FString::Printf(TEXT("%s: a cut is flagged"), What), Boat->GetCameraCutsMarked() > Before);
		TestTrue(FString::Printf(TEXT("%s: ... for this frame"), What), Boat->IsCameraCutPending());
		W.Tick(1);
		TestTrue(FString::Printf(TEXT("%s: ... and the next"), What), Boat->IsCameraCutPending());
		W.Tick(3);   // (a reset may snap once more as the boat lands at her start: one frame more at most)
		TestFalse(FString::Printf(TEXT("%s: ... and then no longer"), What), Boat->IsCameraCutPending());
	};
	Cut(TEXT("Chase to Helm"), [&] { Boat->SetCameraView(ChaseCamera::EView::Helm, false); });
	Cut(TEXT("Helm to Chase"), [&] { Boat->SetCameraView(ChaseCamera::EView::Chase, false); });
	Cut(TEXT("Chase to Overview"), [&] { Boat->SetCameraView(ChaseCamera::EView::Overview, false); });
	Cut(TEXT("Overview to Drone"), [&] { Boat->SetCameraView(ChaseCamera::EView::Drone, false); });
	Cut(TEXT("Drone to Bow"), [&] { Boat->SetCameraView(ChaseCamera::EView::Bow, false); });
	Cut(TEXT("Bow to Helm"), [&] { Boat->SetCameraView(ChaseCamera::EView::Helm, false); });
	Cut(TEXT("Respawn"), [&] { Boat->ResetBoat(); });
	{
		// A reset flags three frames (docs/camera-cut/: the Mac's third frame after a reset was still blurred).
		Boat->ResetBoat();
		W.Tick(2);
		TestTrue(TEXT("Respawn: the third frame is flagged too"), Boat->IsCameraCutPending());
		W.Tick(3);
		TestFalse(TEXT("Respawn: ... and then no longer"), Boat->IsCameraCutPending());
	}
	Boat->SetCameraView(ChaseCamera::EView::Chase, false);
	W.Tick(5);
	TestFalse(TEXT("Sailing on: no cut pending"), Boat->IsCameraCutPending());
	TestEqual(TEXT("An AI boat never flags a cut"), Ai->GetCameraCutsMarked(), 0);

	SailingArgs::SetCommandLine(WasLine + TEXT(" -SailingClassicCameraCut"));
	const int32 Before = Boat->GetCameraCutsMarked();
	Boat->SetCameraView(ChaseCamera::EView::Helm, false);
	Boat->ResetBoat();
	TestEqual(TEXT("-SailingClassicCameraCut: no cut flagged"), Boat->GetCameraCutsMarked(), Before);
	SailingArgs::SetCommandLine(WasLine);
	return true;
}

#endif
