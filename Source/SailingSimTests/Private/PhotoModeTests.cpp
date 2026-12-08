#include "Misc/AutomationTest.h"
#include "BareTestWorld.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "FreeCamera.h"
#include "SailboatPawn.h"
#include "SailingBindings.h"
#include "SailingGameMode.h"
#include "LakeData.h"
#include "SailingSettings.h"
#include "PhotoSettings.h"
#include "UI/SailPhotoPanel.h"
#include "SailingFrame.h"
#include "SailingAngles.h"
#include "Camera/CameraTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// Photo mode PR 1 (docs/photo-freefly/): the free camera's limits, its input context over the boat's, and the world held.
namespace
{
	constexpr EAutomationTestFlags PhotoFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Every test that ticks a bare game world goes through BareTestWorld.h, which ends play before the world goes.
	struct FBareWorld : FBareTestWorld { FBareWorld() : FBareTestWorld(TEXT("SailingPhotoWorld")) {} };

	/** The actions a context maps a key to. */
	TArray<FName> ActionsOn(const UInputMappingContext* Context, const FKey& Key)
	{
		TArray<FName> Out;
		for (const FEnhancedActionKeyMapping& M : Context->GetMappings())
		{
			if (M.Key == Key && M.Action) Out.Add(FName(*M.Action->GetName().RightChop(3))); // IA_<name>
		}
		return Out;
	}

	bool Only(const TArray<FName>& On, FName Action) { return On.Num() == 1 && On[0] == Action; }

	template <class T>
	bool HasTrigger(const UInputMappingContext* Context, const FKey& Key, FName Action)
	{
		for (const FEnhancedActionKeyMapping& M : Context->GetMappings())
		{
			if (M.Key != Key || !M.Action || M.Action->GetName() != TEXT("IA_") + Action.ToString()) continue;
			for (const TObjectPtr<UInputTrigger>& Trig : M.Triggers) if (Cast<T>(Trig)) return true;
		}
		return false;
	}
}

// The arithmetic: the leash softens over its last 500 m and holds at 5 km, the floor is over the wave and the ground,
// the ceiling at 1,500 m, the speeds step from walking to 120 m/s and ease in about a quarter second.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPhotoLimitsTest, "SailingSim.UI.PhotoFreeFly.Limits", PhotoFlags)
bool FSailingPhotoLimitsTest::RunTest(const FString&)
{
	using namespace FreeCameraMath;
	const FFreeCameraLimits L;
	TestEqual(TEXT("The leash is 5 km"), L.LeashM, 5000.0);
	TestEqual(TEXT("Full speed inside the soft stretch"), LeashScale(4400.0, L), 1.0);
	TestEqual(TEXT("Half way down it at 4.75 km"), LeashScale(4750.0, L), 0.5, 1e-9);
	TestEqual(TEXT("Nothing outward at the leash"), LeashScale(5000.0, L), 0.0);
	const FVector2D Out = LeashVelocity(FVector2D(4750.0, 0.0), FVector2D(10.0, 10.0), L);
	TestEqual(TEXT("Near the leash: outward halved"), Out.X, 5.0, 1e-9);
	TestEqual(TEXT("Near the leash: along the circle free"), Out.Y, 10.0, 1e-9);
	TestEqual(TEXT("Back toward the boat is free"), LeashVelocity(FVector2D(5000.0, 0.0), FVector2D(-30.0, 0.0), L).X, -30.0, 1e-9);
	TestEqual(TEXT("At the leash nothing goes out"), LeashVelocity(FVector2D(0.0, -5000.0), FVector2D(0.0, -30.0), L).Y, 0.0, 1e-9);
	const FVector2D Clamped = ClampToLeash(FVector2D(6000.0, 8000.0), L);
	TestEqual(TEXT("A place past the leash comes back onto it"), Clamped.Size(), 5000.0, 1e-6);
	TestEqual(TEXT("On the same bearing"), Clamped.X / Clamped.Y, 0.75, 1e-9);
	TestTrue(TEXT("Inside the leash: unchanged"), ClampToLeash(FVector2D(100.0, 200.0), L).Equals(FVector2D(100.0, 200.0), 1e-9));

	// Floor and ceiling (heights above the water at rest; the wave at the camera, the ground under it).
	TestEqual(TEXT("Over water: 15 cm above the wave top"), ClampHeightM(-3.0, 0.4, -6.0, L), 0.55, 1e-9);
	TestEqual(TEXT("In a trough: 15 cm above the trough"), ClampHeightM(-3.0, -0.4, -6.0, L), -0.25, 1e-9);
	TestEqual(TEXT("Over land: 50 cm above the ground"), ClampHeightM(2.0, 0.0, 12.0, L), 12.5, 1e-9);
	TestEqual(TEXT("A shoal under a wave: the wave wins"), FloorM(0.3, -0.1, L), 0.45, 1e-9);
	TestEqual(TEXT("The ceiling is 1,500 m"), ClampHeightM(2400.0, 0.0, -10.0, L), 1500.0, 1e-9);
	TestEqual(TEXT("A summit above the ceiling: over the summit"), ClampHeightM(1600.0, 0.0, 1700.0, L), 1700.5, 1e-9);
	TestEqual(TEXT("In between: free"), ClampHeightM(42.0, 0.2, -3.0, L), 42.0);

	// Camera views slice 2: eight steps, each about twice the last, starting on 2 m/s.
	TestEqual(TEXT("Eight speeds"), NumSpeeds, 8);
	TestEqual(TEXT("Slowest: walking"), SpeedStep(0), 0.5);
	TestEqual(TEXT("Fastest: 120 m/s"), SpeedStep(NumSpeeds - 1), 120.0);
	TestEqual(TEXT("Steps past the ends hold"), SpeedStep(12), 120.0);
	TestEqual(TEXT("A new camera starts on 2 m/s"), SpeedStep(DefaultSpeedIndex), 2.0);
	bool bRising = true;
	for (int32 I = 1; I < NumSpeeds; ++I) bRising &= SpeedStep(I) / SpeedStep(I - 1) >= 1.9 && SpeedStep(I) / SpeedStep(I - 1) <= 3.1;
	TestTrue(TEXT("Each step about twice the last"), bRising);
	TestEqual(TEXT("Boost is five times"), Speed(4, true, false), 40.0, 1e-9);
	TestEqual(TEXT("Precision a fifth"), Speed(4, false, true), 1.6, 1e-9);
	double V = 0.0;
	for (int32 I = 0; I < 15; ++I) V += (1.0 - V) * EaseAlpha(1.0 / 60.0);
	TestTrue(TEXT("Eased: 95% of the speed after a quarter second"), FMath::Abs(V - 0.95) < 0.01);
	double V30 = 0.0;
	for (int32 I = 0; I < 8; ++I) V30 += (1.0 - V30) * EaseAlpha(1.0 / 30.0);
	TestTrue(TEXT("The same at 30 fps"), FMath::Abs(V30 - (1.0 - FMath::Exp(-3.0 * 8.0 / 30.0 / 0.25))) < 1e-9 && V30 > 0.93);
	return true;
}

// The actor in a bare world: flown flat out away from its anchor it stops at 5 km, flown down it stops 15 cm over the
// water, flown up at 1,500 m; a box in its way stops it short; orbit faces the anchor; back to the boat is still.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPhotoCameraTest, "SailingSim.UI.PhotoFreeFly.Camera", PhotoFlags)
bool FSailingPhotoCameraTest::RunTest(const FString&)
{
	FBareWorld W;
	AActor* Boat = W.World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	AFreeCamera* Cam = W.World->SpawnActor<AFreeCamera>(FVector(0.0, 0.0, 1000.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("The camera spawns"), Cam) || !TestNotNull(TEXT("The anchor spawns"), Boat)) return false;
	Cam->SetAnchor(Boat);
	Cam->SnapTo(FVector(0.0, 0.0, 1000.0), FRotator::ZeroRotator);
	for (int32 I = 0; I < FreeCameraMath::NumSpeeds; ++I) Cam->StepSpeed(1);
	TestEqual(TEXT("Top speed"), Cam->GetBaseSpeed(), 120.0);

	FFreeCameraInput Fly;
	Fly.Move = FVector2D(0.0, 1.0);
	Fly.bBoost = true; // 600 m/s
	double MaxDist = 0.0;
	for (int32 I = 0; I < 60 * 20; ++I)
	{
		Cam->Update(1.f / 60.f, Fly);
		MaxDist = FMath::Max(MaxDist, Cam->GetLeashDistanceM());
	}
	TestTrue(TEXT("Flown away for 20 s at 600 m/s: never past 5 km"), MaxDist <= 5000.0 + 1e-6);
	TestTrue(FString::Printf(TEXT("And close to it (the last 500 m ease in): %.0f m"), MaxDist), MaxDist > 4900.0);
	TestTrue(TEXT("The leash shows"), Cam->IsAtLeash());
	TestTrue(TEXT("Level heading: still at 10 m"), FMath::IsNearlyEqual(Cam->GetActorLocation().Z, 1000.0, 1.0));

	// Down onto the water (flat: no game mode), then up to the ceiling.
	FFreeCameraInput Down;
	Down.Vertical = -1.f;
	for (int32 I = 0; I < 120; ++I) Cam->Update(1.f / 60.f, Down);
	TestEqual(TEXT("Floor: 15 cm over the water"), Cam->GetActorLocation().Z, 15.0, 0.5);
	FFreeCameraInput Up;
	Up.Vertical = 1.f;
	Up.bBoost = true;
	for (int32 I = 0; I < 60 * 6; ++I) Cam->Update(1.f / 60.f, Up);
	TestEqual(TEXT("Ceiling: 1,500 m"), Cam->GetActorLocation().Z, 150000.0, 0.5);

	// A box in the way (visibility collision), 20 m ahead: the camera stops at it, its 20 cm sphere outside.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	AStaticMeshActor* Wall = W.World->SpawnActor<AStaticMeshActor>(FVector(2000.0, 0.0, 500.0), FRotator::ZeroRotator);
	if (Cube && Wall)
	{
		Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Wall->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Wall->GetStaticMeshComponent()->SetWorldScale3D(FVector(1.0, 20.0, 20.0)); // 1 m thick, 20 m across
		Wall->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Wall->GetStaticMeshComponent()->SetCollisionResponseToAllChannels(ECR_Block);
		W.Tick(1); // the physics scene takes the box in at a tick
		Cam->SnapTo(FVector(0.0, 0.0, 500.0), FRotator::ZeroRotator);
		FFreeCameraInput Ahead;
		Ahead.Move = FVector2D(0.0, 1.0);
		while (Cam->GetSpeedIndex() > 4) Cam->StepSpeed(-1); // 8 m/s
		for (int32 I = 0; I < 60 * 6; ++I) Cam->Update(1.f / 60.f, Ahead);
		const double X = Cam->GetActorLocation().X;
		TestTrue(FString::Printf(TEXT("Stopped at the wall's face (1950 cm) less its sphere: %.1f cm"), X), X < 1950.0 - 19.0 && X > 1900.0);
	}

	// Orbit faces the anchor's pivot; the wheel moves it in.
	Cam->SnapTo(FVector(-3000.0, 0.0, 600.0), FRotator::ZeroRotator);
	Cam->SetAnchor(Boat, FVector(0.0, 0.0, 300.0));
	Cam->SetMode(EFreeCameraMode::Orbit);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, FFreeCameraInput());
	const FVector ToPivot = (FVector(0.0, 0.0, 300.0) - Cam->GetActorLocation()).GetSafeNormal();
	TestTrue(TEXT("Orbit faces the pivot"), FVector::DotProduct(ToPivot, Cam->GetActorForwardVector()) > 0.999);
	const double Before = FVector::Dist(Cam->GetActorLocation(), FVector(0.0, 0.0, 300.0));
	Cam->StepSpeed(2);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, FFreeCameraInput());
	TestTrue(TEXT("The speed keys move the orbit in"), FVector::Dist(Cam->GetActorLocation(), FVector(0.0, 0.0, 300.0)) < Before * 0.8);
	TestEqual(TEXT("And leave the fly speed alone"), Cam->GetSpeedIndex(), 4);
	// Camera views slice 2: in orbit the stick moves too: forward dollies in, a side goes round, up rises over the boat.
	auto Dist = [Cam]() { return FVector::Dist(Cam->GetActorLocation(), FVector(0.0, 0.0, 300.0)); };
	auto Bearing = [Cam]() { const FVector Off = Cam->GetActorLocation() - FVector(0.0, 0.0, 300.0); return FMath::RadiansToDegrees(FMath::Atan2(Off.Y, Off.X)); };
	auto Height = [Cam]() { return Cam->GetActorLocation().Z; };
	const double D0 = Dist(), B0 = Bearing(), H0 = Height();
	FFreeCameraInput In;
	In.Move = FVector2D(0.0, 1.0);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, In);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, FFreeCameraInput());
	TestTrue(FString::Printf(TEXT("Orbit: a second forward dollies in by about exp(-1.2) (%.2f of the way)"), Dist() / D0), FMath::Abs(Dist() / D0 - FMath::Exp(-1.2)) < 0.05);
	In.Move = FVector2D(1.0, 0.0);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, In);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, FFreeCameraInput());
	const double Turned = SailingAngles::WrapDegrees(float(Bearing() - B0));
	TestTrue(FString::Printf(TEXT("Orbit: a second to the right goes round about 60 deg (%.1f)"), Turned), FMath::Abs(FMath::Abs(Turned) - 60.0) < 5.0);
	TestTrue(TEXT("... to the camera's own right (its bearing from the boat turns anticlockwise seen from above)"), Turned < 0.0);
	In.Move = FVector2D::ZeroVector;
	In.Vertical = 1.f;
	for (int32 I = 0; I < 30; ++I) Cam->Update(1.f / 60.f, In);
	for (int32 I = 0; I < 60; ++I) Cam->Update(1.f / 60.f, FFreeCameraInput());
	TestTrue(FString::Printf(TEXT("Orbit: up rises over the boat (%.0f to %.0f cm)"), H0, Height()), Height() > H0 + 50.0);
	TestTrue(TEXT("... still facing it"), FVector::DotProduct((FVector(0.0, 0.0, 300.0) - Cam->GetActorLocation()).GetSafeNormal(), Cam->GetActorForwardVector()) > 0.999);

	// Back to the boat: put where asked, still.
	Cam->SetMode(EFreeCameraMode::Fly);
	Cam->SnapTo(FVector(100.0, 200.0, 300.0), FRotator(-10.0, 45.0, 0.0));
	Cam->Update(1.f / 60.f, FFreeCameraInput());
	TestTrue(TEXT("Snapped and still"), Cam->GetActorLocation().Equals(FVector(100.0, 200.0, 300.0), 0.01));
	// A still placed past the limits lands on them.
	Cam->PlaceAt(FVector(800000.0, 0.0, 300000.0), FRotator::ZeroRotator);
	TestEqual(TEXT("Placed 8 km out: on the leash"), Cam->GetLeashDistanceM(), 5000.0, 0.01);
	TestEqual(TEXT("Placed 3 km up: at the ceiling"), Cam->GetActorLocation().Z, 150000.0, 0.01);
	return true;
}

// The input context swap: in photo mode IMC_Photo sits above the boat's context and maps the keys and sticks the boat
// uses, so the left stick, WASD and the triggers fly the camera instead of steering and trimming. The pad's toggle is
// a half-second hold of View (its tap stays the controls card, and in photo mode the orbit toggle); A is the shutter
// only in photo mode. A saved key list from before photo mode gets the new commands' keys.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPhotoInputTest, "SailingSim.UI.PhotoFreeFly.Input", PhotoFlags)
bool FSailingPhotoInputTest::RunTest(const FString&)
{
	using namespace SailingBindings;
	const TArray<FSailingKeyBinding>& Defaults = GetDefault<USailingInputSettings>()->GetDefaults();
	UObject* Outer = NewObject<UInputMappingContext>(GetTransientPackage()); // a fresh outer: the actions take fixed names
	TMap<FName, TObjectPtr<UInputAction>> Actions;
	ASailboatPawn::MakeActions(Outer, Defaults, Actions);
	const UInputMappingContext* Boat = ASailboatPawn::BuildContext(Outer, TEXT("IMC_TestBoat"), Defaults, Actions, false);
	const UInputMappingContext* Photo = ASailboatPawn::BuildContext(Outer, TEXT("IMC_TestPhoto"), Defaults, Actions, true);
	TestTrue(TEXT("Photo's context is above the boat's"), ASailboatPawn::PhotoContextPriority > 0);

	TestTrue(TEXT("Sailing, the left stick steers"), Only(ActionsOn(Boat, EKeys::Gamepad_LeftX), TEXT("Tiller")));
	TestTrue(TEXT("In photo mode it flies"), Only(ActionsOn(Photo, EKeys::Gamepad_LeftX), TEXT("PhotoRight")));
	TestTrue(TEXT("Photo mode takes W"), Only(ActionsOn(Photo, EKeys::W), TEXT("PhotoForward")));
	TestTrue(TEXT("And the right trigger"), Only(ActionsOn(Photo, EKeys::Gamepad_RightTriggerAxis), TEXT("PhotoUpDown")));
	TestTrue(TEXT("And Tab (orbit; Esc still leaves)"), Only(ActionsOn(Photo, EKeys::Tab), TEXT("PhotoOrbit")));
	bool bBoatClean = true, bPhotoClean = true;
	for (const FEnhancedActionKeyMapping& M : Boat->GetMappings())
	{
		const FName N(*M.Action->GetName().RightChop(3));
		if (IsPhotoAction(N) && !(N == TEXT("PhotoShot") && !M.Key.IsGamepadKey())) bBoatClean = false;
	}
	for (const FEnhancedActionKeyMapping& M : Photo->GetMappings())
	{
		const FName N(*M.Action->GetName().RightChop(3));
		if (!IsPhotoAction(N) && N != TEXT("Photo")) bPhotoClean = false;
	}
	TestTrue(TEXT("The boat's context has no camera commands (the shutter's Enter only)"), bBoatClean);
	TestTrue(TEXT("Photo's context has nothing of the boat's"), bPhotoClean);
	// Every key photo mode needs from the boat's context is in its own, so nothing reaches the boat while flying.
	TestTrue(TEXT("The stick's other axis flies too"), Only(ActionsOn(Photo, EKeys::Gamepad_LeftY), TEXT("PhotoForward")));
	for (const FKey& K : { EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftTriggerAxis, EKeys::Gamepad_RightTriggerAxis,
		EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Q, EKeys::E, EKeys::Z, EKeys::C })
	{
		TestTrue(FString::Printf(TEXT("%s is photo mode's while it is open"), *K.ToString()), ActionsOn(Photo, K).Num() > 0 && ActionsOn(Boat, K).Num() > 0);
	}

	// The pad: the toggle is a hold of View, beside the game menu's tap; in photo mode beside the panel's tap.
	TestTrue(TEXT("Sailing: hold View for photo mode"), HasTrigger<UInputTriggerHold>(Boat, EKeys::Gamepad_Special_Left, TEXT("Photo")));
	// (The game menu took View's tap from the controls card: docs/game-menu/.)
	TestTrue(TEXT("Sailing: tap View for the game menu"), HasTrigger<UInputTriggerTap>(Boat, EKeys::Gamepad_Special_Left, TEXT("GameMenu")));
	TestTrue(TEXT("Photo mode: hold View leaves"), HasTrigger<UInputTriggerHold>(Photo, EKeys::Gamepad_Special_Left, TEXT("Photo")));
	// Camera views slices 2 and 3 (Bean's picks): a tap of View opens or closes the panel, Y orbits, B is back (the panel,
	// then out), the bumpers change the panel's tab, the wheel zooms the lens, X held is the camera modifier (Alt the
	// pointer), the right stick's click is back to the boat's view and, held, resets the tab.
	TestTrue(TEXT("Photo mode: tap View hides the panel"), HasTrigger<UInputTriggerTap>(Photo, EKeys::Gamepad_Special_Left, TEXT("PhotoHideUI")));
	TestTrue(TEXT("Photo mode: Y orbits"), Only(ActionsOn(Photo, EKeys::Gamepad_FaceButton_Top), TEXT("PhotoOrbit")));
	TestTrue(TEXT("Photo mode: B is back"), Only(ActionsOn(Photo, EKeys::Gamepad_FaceButton_Right), TEXT("PhotoBack")));
	TestTrue(TEXT("Photo mode: RB is the next tab"), Only(ActionsOn(Photo, EKeys::Gamepad_RightShoulder), TEXT("PhotoPageNext")));
	TestTrue(TEXT("Photo mode: LB the previous one"), Only(ActionsOn(Photo, EKeys::Gamepad_LeftShoulder), TEXT("PhotoPagePrev")));
	TestTrue(TEXT("Photo mode: the wheel zooms"), Only(ActionsOn(Photo, EKeys::MouseWheelAxis), TEXT("PhotoZoom")));
	TestTrue(TEXT("Photo mode: X is the camera modifier"), Only(ActionsOn(Photo, EKeys::Gamepad_FaceButton_Left), TEXT("PhotoAlt")));
	TestTrue(TEXT("Photo mode: Alt is the pointer"), Only(ActionsOn(Photo, EKeys::LeftAlt), TEXT("PhotoAlt")));
	TestTrue(TEXT("Photo mode: the D-pad's up is the row (or the speed)"), Only(ActionsOn(Photo, EKeys::Gamepad_DPad_Up), TEXT("PhotoRowUp")));
	TestTrue(TEXT("Photo mode: tap the right stick's click: back to the boat"), HasTrigger<UInputTriggerTap>(Photo, EKeys::Gamepad_RightThumbstick, TEXT("PhotoToBoat")));
	TestTrue(TEXT("Photo mode: hold it: reset the tab"), HasTrigger<UInputTriggerHold>(Photo, EKeys::Gamepad_RightThumbstick, TEXT("PhotoResetTab")));
	TestTrue(TEXT("Photo mode: R resets the tab on the press"), HasTrigger<UInputTriggerPressed>(Photo, EKeys::R, TEXT("PhotoResetTab")));
	TestTrue(TEXT("9 toggles on the press"), HasTrigger<UInputTriggerPressed>(Boat, EKeys::Nine, TEXT("Photo")));
	TestTrue(TEXT("Esc opens the menu on the press"), HasTrigger<UInputTriggerPressed>(Boat, EKeys::Escape, TEXT("Menu")));
	TestFalse(TEXT("Sailing, A is not the shutter"), ActionsOn(Boat, EKeys::Gamepad_FaceButton_Bottom).Contains(TEXT("PhotoShot")));
	TestTrue(TEXT("In photo mode A is"), Only(ActionsOn(Photo, EKeys::Gamepad_FaceButton_Bottom), TEXT("PhotoShot")));
	TestTrue(TEXT("Enter is the shutter in both (the Controls screen chooses with it)"),
		ActionsOn(Boat, EKeys::Enter).Contains(TEXT("PhotoShot")) && ActionsOn(Photo, EKeys::Enter).Contains(TEXT("PhotoShot")));

	// Layers: photo commands share keys with the boat's, never with each other.
	TestFalse(TEXT("Photo and boat layers may share a key"), SameLayer(TEXT("PhotoForward"), TEXT("MainSheet")));
	TestFalse(TEXT("Tab: orbit beside the menu"), SameLayer(TEXT("PhotoOrbit"), TEXT("Menu")));
	TestTrue(TEXT("Within photo mode keys clash"), SameLayer(TEXT("PhotoOrbit"), TEXT("PhotoToBoat")));
	TSet<FString> Seen;
	bool bUnique = true;
	for (const FSailingKeyBinding& B : Defaults)
	{
		if (!IsPhotoAction(B.Action)) continue;
		const FString K = B.Key.ToString() + (IsHoldAction(B.Action) ? TEXT(" (hold)") : TEXT(""));   // a hold beside a tap may share a button
		if (Seen.Contains(K)) { bUnique = false; AddInfo(FString::Printf(TEXT("%s twice in photo mode"), *K)); }
		Seen.Add(K);
	}
	TestTrue(TEXT("No key twice in photo mode's defaults"), bUnique);
	TArray<FSailingKeyBinding> L = Defaults;
	const FAssignResult R = Assign(L, TEXT("PhotoToBoat"), false, EKeys::G);
	TestTrue(TEXT("A photo key can take a boat command's key without moving it"), R.bChanged && !R.bSwapped);
	TestEqual(TEXT("Wing-on-wing keeps G"), Find(L, TEXT("WingOnWing"), false, EColumn::Keyboard), EKeys::G);

	// A saved list from before photo mode's free camera gets its commands.
	USailingInputSettings* Settings = GetMutableDefault<USailingInputSettings>();
	const TArray<FSailingKeyBinding> Saved = Settings->Bindings;
	Settings->Bindings = Defaults.FilterByPredicate([](const FSailingKeyBinding& B) { return !IsPhotoAction(B.Action) || B.Action == TEXT("PhotoShot"); });
	Settings->PostReloadConfig(nullptr);
	TestEqual(TEXT("An old list: the free camera's keys added"), Find(Settings->Bindings, TEXT("PhotoToBoat"), false, EColumn::Keyboard), EKeys::F);
	TestEqual(TEXT("And nothing else"), Settings->Bindings.Num(), Defaults.Num());

	// Camera views slice 3: a list saved with slice 2's pad layout (bumpers zoom, D-pad up and down the speed, X the rows)
	// gets the new one: the old defaults off, the tabs on the bumpers, the rows on the D-pad, X the modifier.
	TArray<FSailingKeyBinding> Old = Defaults.FilterByPredicate([](const FSailingKeyBinding& B)
	{
		return !(B.Key.IsGamepadKey() && (B.Action == TEXT("PhotoPageNext") || B.Action == TEXT("PhotoPagePrev") || B.Action == TEXT("PhotoRowUp")
			|| B.Action == TEXT("PhotoRowDown") || B.Action == TEXT("PhotoAlt")));
	});
	auto Bind = [&Old](const TCHAR* Action, const FKey& Key, float Scale)
	{
		FSailingKeyBinding B;
		B.Action = Action;
		B.Key = Key;
		B.Scale = Scale;
		Old.Add(B);
	};
	Bind(TEXT("PhotoZoom"), EKeys::Gamepad_RightShoulder, 1.f);
	Bind(TEXT("PhotoZoom"), EKeys::Gamepad_LeftShoulder, -1.f);
	Bind(TEXT("PhotoSpeed"), EKeys::Gamepad_DPad_Up, 1.f);
	Bind(TEXT("PhotoSpeed"), EKeys::Gamepad_DPad_Down, -1.f);
	Bind(TEXT("PhotoRowDown"), EKeys::Gamepad_FaceButton_Left, 1.f);
	Settings->Bindings = Old;
	Settings->PostReloadConfig(nullptr);
	auto Has = [Settings](const TCHAR* Action, const FKey& Key)
	{
		return Settings->Bindings.ContainsByPredicate([Action, &Key](const FSailingKeyBinding& B) { return B.Action == FName(Action) && B.Key == Key; });
	};
	TestFalse(TEXT("Slice 2's list: the bumpers no longer zoom"), Has(TEXT("PhotoZoom"), EKeys::Gamepad_RightShoulder));
	TestTrue(TEXT("They change the tab"), Has(TEXT("PhotoPageNext"), EKeys::Gamepad_RightShoulder) && Has(TEXT("PhotoPagePrev"), EKeys::Gamepad_LeftShoulder));
	TestTrue(TEXT("The D-pad's up and down are the rows"), Has(TEXT("PhotoRowUp"), EKeys::Gamepad_DPad_Up) && !Has(TEXT("PhotoSpeed"), EKeys::Gamepad_DPad_Up));
	TestTrue(TEXT("X is the modifier"), Has(TEXT("PhotoAlt"), EKeys::Gamepad_FaceButton_Left) && !Has(TEXT("PhotoRowDown"), EKeys::Gamepad_FaceButton_Left));
	const int32 Migrated = Settings->Bindings.Num();
	Settings->PostReloadConfig(nullptr);
	TestEqual(TEXT("Moved once"), Settings->Bindings.Num(), Migrated);
	// A pad key taken off later stays off (nothing old left to trigger the move).
	Settings->Bindings.RemoveAll([](const FSailingKeyBinding& B) { return B.Action == TEXT("PhotoPageNext") && B.Key.IsGamepadKey(); });
	Settings->PostReloadConfig(nullptr);
	TestFalse(TEXT("A tab key someone took off stays off"), Has(TEXT("PhotoPageNext"), EKeys::Gamepad_RightShoulder));
	Settings->Bindings = Saved;
	return true;
}

// Feedback #5: the chase camera tilted fully up and pulled out to its longest arm went under the water. On the J/22
// and the Sunfish (the low cockpit), chase and cockpit views: the view the player gets stays over the wave at the lens.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCameraAboveWaterTest, "SailingSim.Smoke.CameraAboveWater", PhotoFlags)
bool FSailingCameraAboveWaterTest::RunTest(const FString&)
{
	FBareWorld W;
	// The world's own (authority) game mode, as in the game: the pawn asks GetAuthGameMode for the waves.
	W.UseGameInstance();   // released with the world (BareTestWorld.h); EndPlay at teardown is what stopped the crash
	W.World->SetGameMode(FURL());
	ASailingGameMode* GM = W.World->GetAuthGameMode<ASailingGameMode>();
	if (!TestNotNull(TEXT("A game mode"), GM)) return false;
	ASailboatPawn* Pawn = W.World->SpawnActor<ASailboatPawn>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("A boat"), Pawn)) return false;
	auto Clearance = [&]() -> double
	{
		FMinimalViewInfo View;
		Pawn->CalcCamera(1.f / 60.f, View);
		const FVector Map = SailingFrame::ToMapCm(W.World, View.Location) / 100.0;
		return Map.Z - GM->GetWaves().Height(Map.X, Map.Y, GM->GetSimTime());
	};
	for (const int32 Type : { 0, int32(Sailing::EBoatType::Sunfish) })
	{
		Pawn->SetBoat(Type);
		W.Tick(30);
		// The chase camera: the look's whole way up, then the zoom's whole way out.
		Pawn->AddCameraOrbit(FVector2D(0.f, 200.f), -200.f);
		W.Tick(180);
		const double Chase = Clearance();
		TestTrue(FString::Printf(TEXT("Boat %d, chase camera tilted up and out: over the water (%.2f m)"), Type, Chase), Chase >= 0.45);
		// The pitch limit (not only the lift): the lens itself stays a metre up, and the boat stays in the middle of the frame.
		const FVector Lens = Pawn->GetCameraComponent()->GetComponentLocation();
		const double LensUpM = (Lens.Z - Pawn->GetActorLocation().Z) / 100.0;   // over the hull, as the limit holds it (a heel or a sea moves both)
		TestTrue(FString::Printf(TEXT("Boat %d, the arm keeps the lens up (%.2f m over the hull)"), Type, LensUpM), LensUpM >= 0.8);
		FMinimalViewInfo View;
		Pawn->CalcCamera(1.f / 60.f, View);
		const FVector ToBoat = (Pawn->GetActorLocation() + FVector(0.f, 0.f, 150.f) - View.Location).GetSafeNormal();
		const double OffDeg = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ToBoat, View.Rotation.Vector())));
		TestTrue(FString::Printf(TEXT("Boat %d, the boat in frame (%.1f deg off centre)"), Type, OffDeg), OffDeg < 15.0);
		// Photo mode starts where the player's view is.
		TestTrue(TEXT("photo mode's start is the view's"), Pawn->ViewLocation().Equals(View.Location, 1.f));
		Pawn->SetCockpitView(true);
		W.Tick(30);
		const double Cockpit = Clearance();
		TestTrue(FString::Printf(TEXT("Boat %d, cockpit view: over the water (%.2f m)"), Type, Cockpit), Cockpit >= 0.45);
		Pawn->SetCockpitView(false);
		Pawn->AddCameraOrbit(FVector2D(0.f, -200.f), 200.f);
	}
	return true;
}

// #498: zoomed far out near the shore, the chase camera went inside the shore rocks and the docks: its only floor was the
// water. ASailboatPawn::ShoreFloorM is the floor CalcCamera eases the chase view onto (ShoreLiftStep), on Ray Hubbard's own
// data: over land the ground plus CameraShoreClearM, in or beside a dock its top, inside a bridge deck under its underside
// (ShoreCeilingM), nothing new over open water, under a deck or off the map. (A bare world's game mode does not run InitGame, so the lake is loaded here, as the game mode
// loads it; no world is built.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCameraOffShoreTest, "SailingSim.Smoke.CameraOffShore", PhotoFlags)
bool FSailingCameraOffShoreTest::RunTest(const FString&)
{
	FLakeData Lake;
	if (!TestTrue(TEXT("Ray Hubbard loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	if (!TestTrue(TEXT("A launch spot"), Lake.LaunchSpots.Num() > 1)) return false;
	const double Clear = ASailboatPawn::CameraShoreClearM;
	// Land: march out from the home slip until the ground is 2 m up (the club's shore).
	const FLaunchSpot& Home = Lake.LaunchSpots[0];
	double LandX = 0.0, LandY = 0.0, LandGround = 0.0;
	bool bLand = false;
	for (int32 R = 10; R <= 600 && !bLand; R += 10)
	{
		for (int32 A = 0; A < 360 && !bLand; A += 15)
		{
			const double X = Home.X + R * FMath::Cos(FMath::DegreesToRadians(double(A))), Y = Home.Y + R * FMath::Sin(FMath::DegreesToRadians(double(A)));
			if (!Lake.Terrain.HasGroundAt(X, Y) || Lake.Terrain.HeightAt(X, Y) < 2.0) continue;
			bLand = true;
			LandX = X; LandY = Y; LandGround = Lake.Terrain.HeightAt(X, Y);
		}
	}
	if (TestTrue(TEXT("Land near the home slip"), bLand))
	{
		const double Floor = ASailboatPawn::ShoreFloorM(Lake, LandX, LandY, 0.5);
		TestTrue(FString::Printf(TEXT("Over land (ground %.2f m): the floor is the ground plus the clearance (%.2f m)"), LandGround, Floor),
			Floor >= LandGround + Clear - 1e-6);
		// The lift CalcCamera applies, frame by frame from none, with the lens 1 m under that ground: after a second at 60 Hz
		// the lens is over the floor; with no time passing the lift holds.
		const double Lens = LandGround - 1.0;
		const float Target = float((Floor - Lens) * 100.0);
		float Lift = 0.f;
		for (int32 F = 0; F < 60; ++F) Lift = ASailboatPawn::ShoreLiftStep(Lift, Target, 1.f / 60.f);
		TestTrue(FString::Printf(TEXT("Eased onto the floor in a second (lens %.2f m, floor %.2f m)"), Lens + Lift / 100.0, Floor), Lens + Lift / 100.0 >= Floor - 0.02);
		TestEqual(TEXT("No time passing: the lift holds"), ASailboatPawn::ShoreLiftStep(Lift, 0.f, 0.f), Lift);
		TestTrue(TEXT("Coming down is slower than going up"), Target - ASailboatPawn::ShoreLiftStep(Target, 0.f, 1.f / 60.f) < ASailboatPawn::ShoreLiftStep(0.f, Target, 1.f / 60.f));
	}
	// A dock: the middle of a low obstacle segment (deck under 3 m), the lens at its height.
	const Sailing::FObstacleSegment* Dock = nullptr;
	const Sailing::FObstacleSegment* Bridge = nullptr;
	for (const Sailing::FObstacleSegment& S : Lake.Obstacles)
	{
		const double MX = 0.5 * (S.AX + S.BX), MY = 0.5 * (S.AY + S.BY);
		if (!Dock && S.Bottom <= 0.0 && S.Top > -0.5 && S.Top < 3.0) Dock = &S;
		// A bridge span over open water (the middle of the segment at least 2 m deep), so only the deck can set a floor.
		if (!Bridge && S.Bottom > 4.0 && Lake.Terrain.HasGroundAt(MX, MY) && Lake.Terrain.HeightAt(MX, MY) < -2.0) Bridge = &S;
	}
	if (TestNotNull(TEXT("A dock among the obstacles"), Dock))
	{
		const double X = 0.5 * (Dock->AX + Dock->BX), Y = 0.5 * (Dock->AY + Dock->BY);
		const double Floor = ASailboatPawn::ShoreFloorM(Lake, X, Y, Dock->Top - 0.2);
		TestTrue(FString::Printf(TEXT("In a dock (top %.2f m): over its top (%.2f m)"), Dock->Top, Floor), Floor >= Dock->Top + Clear - 1e-6);
	}
	if (TestNotNull(TEXT("A bridge span over open water"), Bridge))
	{
		const double X = 0.5 * (Bridge->AX + Bridge->BX), Y = 0.5 * (Bridge->AY + Bridge->BY);
		// The chase view sailing under the deck (just under its underside): no floor from the deck.
		const double Under = ASailboatPawn::ShoreFloorM(Lake, X, Y, Bridge->Bottom - 0.3);
		TestTrue(FString::Printf(TEXT("Under a bridge deck (bottom %.2f m): no deck floor (%.2f m)"), Bridge->Bottom, Under), Under < Bridge->Bottom - 0.3);
		// (a parallel or lower span within the deck margin may set its own ceiling, so the lens is a low one: under them all)
		TestTrue(TEXT("Low under a bridge deck (1.5 m): not pushed down"), ASailboatPawn::ShoreCeilingM(Lake, X, Y, 1.5) >= 1.5);
		// Inside the deck's slab (the J/22's chase lens is about at the I-30 deck's height): under it, never over it.
		const double Lens = Bridge->Bottom + 0.5;
		TestTrue(TEXT("Inside a bridge deck: no floor from it"), ASailboatPawn::ShoreFloorM(Lake, X, Y, Lens) < Bridge->Bottom);
		const double Ceiling = ASailboatPawn::ShoreCeilingM(Lake, X, Y, Lens);
		TestTrue(FString::Printf(TEXT("Inside a bridge deck (bottom %.2f m): the ceiling is under it (%.2f m)"), Bridge->Bottom, Ceiling), Ceiling <= Bridge->Bottom - Clear + 1e-6);
		// Beside the deck, off its line by 7 m more than the boat's radius and a third of the way along (the drawn deck is
		// wider than the boat's line; maybe another bucket cell): still under it.
		{
			const double DX = Bridge->BX - Bridge->AX, DY = Bridge->BY - Bridge->AY, L = FMath::Max(FMath::Sqrt(DX * DX + DY * DY), 1e-6);
			const double Off = Bridge->Radius + 7.0;
			const double SX = Bridge->AX + DX / 3.0 - DY / L * Off, SY = Bridge->AY + DY / 3.0 + DX / L * Off;
			const double Side = ASailboatPawn::ShoreCeilingM(Lake, SX, SY, Lens);
			TestTrue(FString::Printf(TEXT("Beside the deck (%.0f m off its line): under it too (%.2f m)"), Off, Side), Side <= Bridge->Bottom - Clear + 1e-6);
		}
		// High in the deck's slab (over its roadway): still under it, never over (the railway's lower deck beside the I-30
		// otherwise sent the view up onto the highway), and no deck floor.
		const double High = Bridge->Top - 0.5;
		TestTrue(TEXT("Over the roadway: under the deck all the same"), ASailboatPawn::ShoreCeilingM(Lake, X, Y, High) <= Bridge->Bottom - Clear + 1e-6);
		TestTrue(TEXT("Over the roadway: no floor from the deck"), ASailboatPawn::ShoreFloorM(Lake, X, Y, High) < Bridge->Bottom);		// Eased down under it fast (a fifth of a second gets most of the way), as the floor eases up.
		const float Down = float((Ceiling - Lens) * 100.0);
		float Lift = 0.f;
		for (int32 F = 0; F < 12; ++F) Lift = ASailboatPawn::ShoreLiftStep(Lift, Down, 1.f / 60.f);
		TestTrue(FString::Printf(TEXT("Pushed under the deck within 0.2 s (%.0f of %.0f cm)"), Lift, Down), Lift <= 0.8f * Down);
	}
	// Open water: the open-water launch spot's bed is well under the water, so no floor over it.
	const FLaunchSpot& Open = Lake.LaunchSpots[1];
	const double OpenFloor = ASailboatPawn::ShoreFloorM(Lake, Open.X, Open.Y, 3.0);
	TestTrue(FString::Printf(TEXT("Open water: the floor (%.2f m) is under the water"), OpenFloor), OpenFloor < 0.0);
	TestEqual(TEXT("Off the map (the ground unknown): no floor"), ASailboatPawn::ShoreFloorM(Lake, Home.X + 1e6, Home.Y, 0.0), -1e9);
	return true;
}
// Rule 9: the hold is the game mode's one switch. Held, the world clock stops (the boats, traffic, weather and water
// run on it); let go, it runs on from where it stood.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPhotoWorldHeldTest, "SailingSim.Smoke.PhotoWorldHeld", PhotoFlags)
bool FSailingPhotoWorldHeldTest::RunTest(const FString&)
{
	FBareWorld W;
	ASailingGameMode* GM = W.World->SpawnActor<ASailingGameMode>();
	if (!TestNotNull(TEXT("A game mode"), GM)) return false;
	auto Frames = [&](int32 N) { for (int32 I = 0; I < N; ++I) { ++GFrameCounter; GM->AdvanceClock(1.f / 60.f); } };
	Frames(60);
	const double T0 = GM->GetSimTime();
	TestTrue(TEXT("The clock runs"), T0 > 0.9);
	GM->SetWorldHeld(true);
	TestTrue(TEXT("Held"), GM->IsWorldHeld());
	Frames(120);
	TestEqual(TEXT("Held for two seconds: the clock stands"), GM->GetSimTime(), T0);
	GM->SetWorldHeld(false);
	Frames(60);
	TestEqual(TEXT("Let go: on from where it stood"), GM->GetSimTime(), T0 + 1.0, 1.0 / 60.0);
	return true;
}

// Photo mode PR 2 (docs/photo-mode/pc/): the panel's lens maths, its rows and pages, its keys in photo mode's context,
// and the drawn time of day that never touches the clock.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPhotoPanelTest, "SailingSim.UI.PhotoPanel", PhotoFlags)
bool FSailingPhotoPanelTest::RunTest(const FString&)
{
	using namespace PhotoMath;
	// The lens: 50 mm on full frame is 39.6 deg across; the marks span the brief's 14-200 mm inside the old 10-110 deg zoom.
	TestEqual(TEXT("50 mm is 39.6 deg"), FovForFocal(50.f), 39.6f, 0.05f);
	TestEqual(TEXT("And back"), FocalForFov(FovForFocal(85.f)), 85.f, 0.01f);
	TestTrue(TEXT("14 mm fits the zoom's 110 deg"), FovForFocal(14.f) <= 110.f && FovForFocal(200.f) >= 10.f);
	TestEqual(TEXT("From 40 mm the next mark up is 50"), StepFocal(40.f, 1), 50.f);
	TestEqual(TEXT("And down 35"), StepFocal(40.f, -1), 35.f);
	TestEqual(TEXT("On a mark, the next one"), StepFocal(50.f, 1), 70.f);
	TestEqual(TEXT("200 mm is the end"), StepFocal(200.f, 1), 200.f);
	TestEqual(TEXT("f/1.4 to f/22"), Aperture(0), 1.4f);
	TestEqual(TEXT("f/22"), Aperture(NumApertures - 1), 22.f);

	// Stepping rows: the aperture runs past f/22 to off; exposure in half stops to +3; the look and crop cycle.
	FPhotoSettings S;
	float Fov = 90.f, Roll = 0.f;
	for (int32 I = 0; I < 12; ++I) StepRow(S, EPhotoRow::Aperture, 1, Fov, Roll, true, 12.f);
	TestEqual(TEXT("The aperture stops at off"), S.ApertureStop, NumApertures);
	TestTrue(TEXT("Off reads as all sharp"), RowValue(S, EPhotoRow::Aperture, Fov, Roll, 20.f, true).StartsWith(TEXT("Off")));
	for (int32 I = 0; I < 10; ++I) StepRow(S, EPhotoRow::Exposure, 1, Fov, Roll, true, 12.f);
	TestEqual(TEXT("Exposure tops out at +3 EV"), S.ExposureEV, 3.f);
	StepRow(S, EPhotoRow::Look, 1, Fov, Roll, true, 12.f);
	TestTrue(TEXT("Cinematic, then black and white"), S.Look == EPhotoLook::Mono);
	StepRow(S, EPhotoRow::Look, 1, Fov, Roll, true, 12.f);
	TestTrue(TEXT("Then natural"), S.Look == EPhotoLook::Natural);
	StepRow(S, EPhotoRow::Roll, -1, Fov, Roll, true, 12.f);
	TestEqual(TEXT("Tilt in 5 deg steps"), Roll, -5.f);
	StepRow(S, EPhotoRow::Focal, 1, Fov, Roll, true, 12.f);
	TestEqual(TEXT("From 90 deg (18 mm) the lens goes to 24 mm"), FocalForFov(Fov), 24.f, 0.01f);
	StepRow(S, EPhotoRow::Capture, 1, Fov, Roll, false, 12.f);
	TestEqual(TEXT("No 2x below High"), S.CaptureScale, 1);
	TestTrue(TEXT("And the row is idle there"), RowIdle(S, EPhotoRow::Capture, false));
	StepRow(S, EPhotoRow::Capture, 1, Fov, Roll, true, 12.f);
	TestEqual(TEXT("2x on High"), S.CaptureScale, 2);

	// Time of day: half hours from the clock's, back to the clock passing it.
	TestEqual(TEXT("From the clock (14:10) up"), StepSunHour(-1.f, 1, 14.17f), 14.5f);
	TestEqual(TEXT("And down"), StepSunHour(-1.f, -1, 14.17f), 13.5f);
	TestEqual(TEXT("Stepping back to the clock's half hour follows the clock"), StepSunHour(14.5f, -1, 14.17f), -1.f);
	TestEqual(TEXT("Away from it, half hours"), StepSunHour(18.f, 1, 14.17f), 18.5f);

	// Pages and rows: every row on one of five pages, in order.
	int32 LastPage = 0;
	bool bOrdered = true;
	for (int32 R = 0; R < int32(EPhotoRow::Count); ++R) { const int32 P = PageOf(EPhotoRow(R)); bOrdered &= P >= LastPage && P < NumPages; LastPage = P; }
	TestTrue(TEXT("Rows run through the pages in order"), bOrdered && LastPage == NumPages - 1);
	TestTrue(TEXT("Frame starts at the grid"), FirstRowOf(4) == EPhotoRow::Grid);
	TestEqual(TEXT("The tabs in plain words"), FString(PageName(0)) + PageName(1) + PageName(2) + PageName(3) + PageName(4), FString(TEXT("LensFocusLightSceneFrame")));
	// Camera views slice 3: the rows go round on their tab (the bumpers change the tab), and every row says what it does.
	TestTrue(TEXT("Down from Tilt goes round to Focal length"), StepRowOnPage(EPhotoRow::Roll, 1) == EPhotoRow::Focal);
	TestTrue(TEXT("Up from Exposure goes round to Look"), StepRowOnPage(EPhotoRow::Exposure, -1) == EPhotoRow::Look);
	TestTrue(TEXT("Down from Grid is Crop guide"), StepRowOnPage(EPhotoRow::Grid, 1) == EPhotoRow::Crop);
	bool bHelped = true;
	for (int32 R = 0; R < int32(EPhotoRow::Count); ++R) bHelped &= FCString::Strlen(RowHelp(EPhotoRow(R))) > 10;
	TestTrue(TEXT("Every row has a help line"), bHelped);
	// Reset a tab: only that tab's rows go back.
	{
		FPhotoSettings T;
		float TFov = 20.f, TRoll = 10.f;
		T.ApertureStop = 6; T.ExposureEV = 1.5f; T.Look = EPhotoLook::Mono; T.bLookTaken = true; T.bHideOthers = true; T.bGrid = true;
		ResetPage(T, 2, TFov, TRoll, 90.f);
		TestTrue(TEXT("Light reset: metered, cinematic, the scene's look read again"), T.ExposureEV == 0.f && T.Look == EPhotoLook::Cinematic && !T.bLookTaken);
		TestTrue(TEXT("The other tabs untouched"), T.ApertureStop == 6 && T.bHideOthers && T.bGrid && TFov == 20.f && TRoll == 10.f);
		ResetPage(T, 0, TFov, TRoll, 90.f);
		TestTrue(TEXT("Lens reset: the view's lens, level"), TFov == 90.f && TRoll == 0.f);
		ResetPage(T, 3, TFov, TRoll, 90.f);
		TestFalse(TEXT("Scene reset: the other boats back"), T.bHideOthers);
	}
	// Out of the way: the panel crosses when the boat is in its third, and comes back only from the far third.
	TestTrue(TEXT("Boat behind the left panel: it moves right"), PanelOnRight(false, 0.2f));
	TestFalse(TEXT("Boat in the middle: it stays left"), PanelOnRight(false, 0.5f));
	TestTrue(TEXT("On the right, the boat drifting to the middle: it stays"), PanelOnRight(true, 0.6f));
	TestFalse(TEXT("The boat behind it on the right: back left"), PanelOnRight(true, 0.8f));
	// The prompt glyphs: the D-pad's arms, the sticks' clicks.
	TestEqual(TEXT("D-pad up is an arrow"), SSailPhotoPanel::GlyphText(TEXT("D-pad up")), FString(TEXT("\u2191")));
	TestEqual(TEXT("The right stick's click is R3"), SSailPhotoPanel::GlyphText(TEXT("Right stick press")), FString(TEXT("R3")));
	TestEqual(TEXT("A stays A"), SSailPhotoPanel::GlyphText(TEXT("A")), FString(TEXT("A")));

	// Crop guides: the largest centred rectangle.
	const FVector4f Sq = CropRect(EPhotoCrop::Square, 1920.f, 1080.f);
	TestTrue(TEXT("1:1 in 16:9 is 1080 square, centred"), FMath::IsNearlyEqual(Sq.Z, 1080.f) && FMath::IsNearlyEqual(Sq.W, 1080.f) && FMath::IsNearlyEqual(Sq.X, 420.f));
	const FVector4f Cin = CropRect(EPhotoCrop::Cinema219, 1920.f, 1080.f);
	TestTrue(TEXT("21:9 is full width, letterboxed"), FMath::IsNearlyEqual(Cin.Z, 1920.f) && FMath::IsNearlyEqual(Cin.W, 1920.f * 9.f / 21.f, 0.01f));

	// Keys: arrows and Page Up/Down in photo mode's context (the boat's arrows are the menus'); the D-pad and bumpers on a pad.
	const TArray<FSailingKeyBinding>& Defaults = GetDefault<USailingInputSettings>()->GetDefaults();
	UObject* Outer = NewObject<UInputMappingContext>(GetTransientPackage());
	TMap<FName, TObjectPtr<UInputAction>> Actions;
	ASailboatPawn::MakeActions(Outer, Defaults, Actions);
	const UInputMappingContext* Photo = ASailboatPawn::BuildContext(Outer, TEXT("IMC_TestPhotoPanel"), Defaults, Actions, true);
	TestTrue(TEXT("Down steps the rows"), Only(ActionsOn(Photo, EKeys::Down), TEXT("PhotoRowDown")));
	TestTrue(TEXT("Right raises the value"), Only(ActionsOn(Photo, EKeys::Right), TEXT("PhotoValueUp")));
	TestTrue(TEXT("Page Down turns the page"), Only(ActionsOn(Photo, EKeys::PageDown), TEXT("PhotoPageNext")));
	TestTrue(TEXT("The D-pad's down steps the rows"), Only(ActionsOn(Photo, EKeys::Gamepad_DPad_Down), TEXT("PhotoRowDown")));
	TestTrue(TEXT("RB turns the tab"), Only(ActionsOn(Photo, EKeys::Gamepad_RightShoulder), TEXT("PhotoPageNext")));
	TestTrue(TEXT("The D-pad's left lowers the value"), Only(ActionsOn(Photo, EKeys::Gamepad_DPad_Left), TEXT("PhotoValueDown")));
	TestTrue(TEXT("Panel keys fire on the press"), HasTrigger<UInputTriggerPressed>(Photo, EKeys::Right, TEXT("PhotoValueUp")));

	// The drawn hour: set and cleared, the clock's hour untouched.
	FBareWorld W;
	ASailingGameMode* GM = W.World->SpawnActor<ASailingGameMode>();
	if (!TestNotNull(TEXT("A game mode"), GM)) return false;
	const double Clock = GM->GetWeatherState().HourOfDay;
	TestEqual(TEXT("Unset, the clock's hour is drawn"), GM->GetDrawnHour(), Clock);
	GM->SetDrawnHourOverride(19.5);
	TestEqual(TEXT("Set, photo mode's"), GM->GetDrawnHour(), 19.5);
	TestEqual(TEXT("The weather's hour stays the clock's"), GM->GetWeatherState().HourOfDay, Clock);
	GM->SetDrawnHourOverride(-1.0);
	TestEqual(TEXT("Cleared"), GM->GetDrawnHour(), Clock);
	return true;
}

#endif
