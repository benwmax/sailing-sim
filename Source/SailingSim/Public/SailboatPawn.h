#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AutoTrim.h"
#include "DockHoist.h"
#include "DemoHelm.h"
#include "EasyAssists.h"
#include "CrewStation.h"
#include "BoatModel.h"
#include "HurricaneSound.h"
#include "FixedStepper.h"
#include "InputActionValue.h"
#include "Drills.h"
#include "SailStartClock.h"
#include "Learning.h"
#include "Career.h"
#include "Navigation.h"
#include "Voyage.h"
#include "Logbook.h"
#include "Replay.h"
#include "SailCloth.h"
#include "ReferenceCapture.h"
#include "FilmMode.h"
#include "CrewPose.h"
#include "CrewMotion.h"
#include "J22Tack.h"
#include "CockpitEye.h"
#include "CameraBuffet.h"
#include "ChaseCamera.h"
#include "CrewFalls.h"
#include "BoatLivery.h"
#include "BoatSkin.h"
#include "BoatPhysicsTask.h"
#include "Showroom.h"
#include "PhotoSettings.h"
#include "Feedback.h"
#include "ShipWalk.h"
#include "ShipOrders.h"
#include "ShipSailPlans.h"
#include "ShipRig.h"
#include "ShipFrames.h"
#include "ShipHandling.h"
#include "Engine/StreamableManager.h"
#include "BowSplit.h"
#include "HR69Wipers.h"
#include "SailboatPawn.generated.h"

class UTexture2D;

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UInputAction;
class UInputMappingContext;
class AFreeCamera;
struct FSailingKeyBinding;
class UMaterialInterface;
class UAudioComponent;
class USailingSynthWave;
class AWaterSurface;
class ACannonBattery;
struct FCannonFiredEvent;

/** A part of a ship's model that her rig moves (docs/ship-rig/, ShipModelVisuals.cpp). */
struct FShipRigPart
{
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	FTransform Rest;          // its transform in BoatRoot's frame as built (the ship's frame at rest)
	FTransform Applied;       // what was last put on it
	int32 Spar = -1;          // the spar it is (Object 0) or rides on
	int32 Sail = -1;
	uint8 Object = 0;         // 0 the spar, 1 the sail's head, 2 set, 3 clewed, 4 furled
};

/** A part of a ship's outside model (docs/frigate-import/, ShipOutsideVisuals.cpp), shown by her state. */
struct FShipOutsidePart
{
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	FString Name;             // the export's part name (the mesh is SM_<Folder>_<Name>)
	FString Group;            // the rig group its showing follows (ShipOutside::GroupOf), "" for the ship's state
	uint8 States = 15;        // ShipOutside state bits it shows in
};

/** A moving part of a ship's model (docs/ship-frames/, ShipModelVisuals.cpp): the tiller, a rope part, a door, the wheel. */
struct FShipFramePart
{
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	FTransform Rest;          // its transform in BoatRoot's frame as built (helm amidships, doors shut)
	FTransform Applied;       // what was last put on it
	int32 Frame = -1;         // its row in the ship's frames table
	bool bBelow = false;      // a gun deck part: shown with the gun deck's mesh
};

/**
 * The player's boat (any of the fleet; the J/22 by default). Physics (Sailing::FBoatModel) steps at a fixed
 * 120 Hz; this actor builds the boat's visuals from its particulars (hulls, foils, rig, crew), shapes the sails
 * from the physics strips, and turns the player's input into tiller, sheets, traveler, sail shape, crew weight,
 * spinnaker, reefs, board, engine and righting.
 */
UCLASS()
class SAILINGSIM_API ASailboatPawn : public APawn
{
	GENERATED_BODY()

public:
	ASailboatPawn();

	virtual void BeginPlay() override;
	/** Career 1: the session ends here (map reload or quit): its time on the world clock goes to the hours sailed. */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	/** Feedback #5: the chase and cockpit views are kept over the wave at the lens (not the capture modes: their stills place
	 *  the camera themselves; photo mode's free camera has its own floor). */
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	/** How far over the wave at the lens the chase and cockpit views stay, metres: as the showroom's 0.5, because the drawn
	 *  surface carries the short-wave chop and the Gerstner shift that FWaveField::Height leaves out. */
	static constexpr double CameraWaterClearM = 0.5;
	/** The chase camera's pitch limit keeps the lens this far over the hull at rest (feedback #5), metres: a metre, so the
	 *  lift above only works in a sea or on a heel. */
	static constexpr double CameraPitchClearM = 1.0;
	/** The highest pitch (deg) at which a spring arm of ArmCm with its socket SocketUpCm up holds the lens ClearCm over its
	 *  origin. */
	static float MaxChasePitchDeg(float SocketUpCm, float ArmCm, float ClearCm);
	/** A view's location kept CameraWaterClearM over the wave under it. */
	FVector LiftedOverWater(const FVector& WorldCm) const;
	/** #498: the lowest a chase view may be (map metres, over the water) at a map XY: CameraShoreClearM over the ground and
	 *  over any dock or pier the lens is in or beside (bridge decks: ShoreCeilingM). -1e9 where there is nothing. */
	static double ShoreFloorM(const struct FLakeData& Lake, double X, double Y, double LensZ);
	/** #498: the highest a chase view may be (map metres) at a map XY: under a bridge deck it is in. 1e9 where there is none. */
	static double ShoreCeilingM(const struct FLakeData& Lake, double X, double Y, double LensZ);
	/** #498: one frame of the chase view's ease onto the shore floor or under a deck (cm of lift, negative down): away from
	 *  the obstacle fast, back to rest slowly, held when no time passed. */
	static float ShoreLiftStep(float CurrentCm, float TargetCm, float DeltaTime);
	static constexpr double CameraShoreClearM = 1.0;
	static constexpr double BridgeDeckMarginM = 10.0;
	/** Where the player's view is (the chase or cockpit camera, lifted as CalcCamera lifts it): photo mode starts here. */
	FVector ViewLocation() const;
	/** The chase camera's pitch inside [MinDeg, MaxDeg] and under MaxChasePitchDeg for its arm now. */
	float ClampChasePitch(float Pitch, float MinDeg, float MaxDeg) const;
	/** The chase and cockpit lens (before the lift). */
	const UCameraComponent* GetCameraComponent() const { return Camera; }
	virtual void RegisterActorTickFunctions(bool bRegister) override;
	/** Perf 1: the rest of the tick after the physics steps (from the join tick when they ran on a task). */
	void TickAfterPhysics(float DeltaSeconds);
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

	const Sailing::FBoatModel& GetBoatModel() const { return Boat; }
	/** Bow wave 2 (docs/bow-wave/): the bow wave's lip along each side as UpdateBowWave last drew it, map metres (X, Y, top
	 *  of the sheet) and W the crest's share there (0..1, faded at its ends); empty when no curl is drawn. UpdateSpray peels
	 *  the bow's sheets from it. */
	const TArray<FVector4>& GetBowLip() const { return BowLip; }
	/** Each lip point's side of her (+1 starboard, -1 port), in GetBowLip()'s order: the bow crash kit draws a curl on every
	 *  hull in the water, so a catamaran's second hull's lip lies all to one side of the first's bow. */
	const TArray<float>& GetBowLipSide() const { return BowLipSide; }
	/** Where she is drawn (map frame): her physics pose, or for the player's boat the pose between her last two steps at
	 *  the world's render time (feedback #26). The water's hull clip follows this, not the physics, so the two agree. */
	const Sailing::Vec3& GetDrawnOrigin() const { return DrawnOrigin; }
	const Sailing::Quat& GetDrawnOrientation() const { return DrawnOrientation; }
	const Sailing::FBoatControls& GetControls() const { return Controls; }
	const Sailing::FWindField& GetWind() const;
	bool IsTrimAssistActive() const;
	/** Easy mode's assists on this boat (off on traffic boats, the ghost and in measuring runs: ApplyDifficulty). */
	const Sailing::FEasyAssists& GetEasyAssists() const { return EasyAssists; }
	bool IsEasyRecovering() const { return EasyHelm.IsRecovering(); }
	/** bench.json's Easy fields: the assists, the run's max heel, and the crude tack's result (-SailingCrudeTackAt). */
	FString EasyRunJson() const;

	/** Puts the boat back at its start (the launch spot on the lake), with a little way on. */
	void ResetBoat();

	/** Dock lines: tie up to the nearest dock (within reach of the cleats, nearly stopped), or cast off. */
	bool ToggleDockLines();
	struct FPassageTank
	{
		double Remaining = 1.;
		void Run(double Throttle, double Split, double Seconds)
		{
			// Two engines share a tank. One reversing while the other
			// runs ahead still burns fuel at the mean absolute setting.
			const double Load = .5 * (FMath::Min(1., FMath::Abs(Throttle + Split)) + FMath::Min(1., FMath::Abs(Throttle - Split)));
			Remaining = FMath::Max(0., Remaining - Load * Seconds / (12.*3600.));
		}
		double Fill()
		{
			const double Added = 1. - Remaining;
			Remaining = 1.;
			return Added;
		}
	};
	double FuelPercent() const { return Tank.Remaining * 100.; }
	bool StayPending() const { return IsAtGuestPier() && StayUntil > Boat.GetState().Time; }
	bool IsAtGuestPier() const { return bGuestPier && IsTiedUp(); }
	bool IsAtAnchor() const { return bBowAnchor && IsTiedUp(); }
	bool HasWipers() const { return WiperParts.Num() == 6; }
	bool IsTiedUp() const { return Boat.GetMooringLines().size() > 0; }

	/** Starts a learning drill (positions the boat for docking drills). */
	void StartDrill(ESailingDrill Drill);
	const FDrillRunner& GetDrill() const { return DrillRunner; }
	/** #404's nightly playthrough (the UI script's Finish:<outcome>, developer builds only): the running drill ends with
	 *  that outcome on the next tick, inside the drill update, so grading, the save and the medal screen run as for a
	 *  sailed finish. False when no drill is running. */
	bool DevFinishDrill(const FString& Outcome);
	/** Graphics G7: counts drill starts (the HUD opens the briefing and, once it is done, the quiz for each). */
	int32 GetDrillSerial() const { return DrillSerial; }
	double GetMaxContactKnots() const { return MaxContactKnots; }
	/** Seconds since she was put at her start (a reset, a lesson's start): #598 holds the no-go tips for the first ten. */
	double GetSecondsSinceStart() const { return StartClock.Seconds(Boat.GetState().Time); }
	/** Career 1: the last drill's medal for its lesson (invalid when the run counted for no lesson). */
	const FCareerProgress::FAward& GetCareerAward() const { return CareerAward; }
	/** The rules coach scored the boat (TrafficManager): a penalty during a drill counts against its medal. */
	void NoteRuleScore(int32 Points) { if (Points < 0 && DrillRunner.IsActive()) ++DrillInfractions; }
	/** The learning tips' coach (player's boat in learning mode). */
	const FLearningCoach& GetLearning() const { return Learning; }
	double GetSimTime() const { return Boat.GetState().Time; }
	/** A short message for the HUD (tie-up results and the like), empty when none. */
	FString GetStatusMessage() const { return Boat.GetState().Time < StatusUntil ? StatusMessage : FString(); }
	/** Index of the selected drill in the settings menu. */
	ESailingDrill GetMenuDrill() const { return MenuDrill; }

	/** Applies the current difficulty to the physics (helm feel, damping). */
	void ApplyDifficulty();

	/** Switches to another boat in the fleet (Sailing::EBoatType) and puts it at the launch spot. */
	void SetBoat(int32 Type);

	/** Settings menu (Tab / controller Menu) and controls card (? / controller View). */
	bool IsMenuOpen() const { return bMenuOpen; }
	int32 GetMenuIndex() const { return MenuIndex; }
	bool IsControlsCardOpen() const { return bControlsCard; }
	/** The keys screen (Tab > Keys): every command with its keyboard key; Enter rebinds, Backspace restores. Each row also
	 *  carries its gamepad button (PadKey, rebound on the Controls screen) or the stick or trigger that drives it (PadAxis). */
	struct FKeyRow { FName Action; bool bNegative = false; FString Label; FKey Key; FKey PadKey; FKey PadAxis; };
	bool IsKeysOpen() const { return bKeysOpen; }
	const TArray<FKeyRow>& GetKeyRows() const { return KeyRows; }
	/** Prologue step 2: the crew station the player works in a scene (inactive outside one: every control is theirs). */
	const Sailing::FStationControls& GetStations() const { return Stations; }
	int32 GetKeysIndex() const { return KeysIndex; }
	bool IsCapturingKey() const { return bCapturingKey; }
	const FString& GetKeysMessage() const { return KeysMessage; }
	/** Rebinds a command's keyboard key or gamepad button (the column follows the key; as the Controls screen does, and
	 *  for tests). Returns false if no such command or the key can't be bound there. */
	bool Rebind(FName Action, bool bNegative, const FKey& Key);
	/** Menu rows: label and current value, for the HUD. */
	TArray<TPair<FString, FString>> GetMenuRows() const;
	/** Seconds of physics time since the boat was put on the water (resets don't restart the weather clock). */
	double GetSessionTime() const { return Boat.GetState().Time; }

	/** Navigation (on the coast): the chart view, the plot of bearings, fixes and dead reckoning, and the GPS. */
	bool IsChartOpen() const { return bChartOpen; }
	FVector2D GetChartCenter() const { return ChartCenter; }
	double GetChartMetersPerPixel() const { return ChartMetersPerPixel; }
	const SailingNav::FPlot& GetPlot() const { return Plot; }
	bool IsGpsShown() const { return bShowGps; }
	/** Where the boat really is (map frame, m) and her heading (true, degrees). */
	FVector2D GetMapPosition() const;
	double GetHeadingTrueDeg() const;
	double GetHeadingGridDeg() const;
	double GetConvergenceDeg() const;
	/** Takes a bearing with the hand-bearing compass on the charted object nearest the line of sight. */
	bool TakeBearing();
	/** Records a bearing on a charted object (what TakeBearing does once it has found one). */
	bool RecordBearing(const FString& Name, const FVector2D& Object);

	/**
	 * Traffic: an AI sailboat drawn by this same actor. Set before BeginPlay (spawn deferred); the traffic simulation
	 * steps the returned model and hands over the controls each frame; this actor only draws her.
	 */
	UPROPERTY() bool bTrafficBoat = false;
	FLinearColor TrafficHullColor = FLinearColor(0.94f, 0.94f, 0.92f);
	Sailing::FBoatModel* InitTraffic(int32 Type, double X, double Y, double HeadingRad);
	/** The gallery's whole boats (docs/gallery-core/, G3): a traffic-mode boat nobody steps, put still at a place (map m;
	 *  Z her waterline's height), level, on a heading. */
	void PoseForDisplay(double X, double Y, double Z, double HeadingRad);
	void SetTrafficControls(const Sailing::FBoatControls& InControls) { Controls = InControls; }
	Sailing::FBoatModel& GetMutableBoatModel() { return Boat; }
	/** The ship's log (Y shows it). Other systems add events (race results, rules judgments). */
	const FLogbook& GetLogbook() const { return Logbook; }
	/** The last minute of the player's boat for testers' bug reports (docs/sentry). */
	const FFeedbackRecorder& GetFeedbackRecorder() const { return FeedbackRecorder; }
	/** Photo mode's shots this session, newest last (paths): a bug report may take the latest two. */
	const TArray<FString>& GetSessionPhotos() const { return SessionPhotos; }
	bool IsLogOpen() const { return bLogOpen; }
	/** UI overhaul (docs/ui-overhaul/, Phase 8): with the interface off, a glance at the wrist: a watch with a compass
	 *  comes up for 8 s (the Wrist command again puts it down). WristAlpha is its fade, 0 down .. 1 up; -SailingWrist
	 *  holds it up for stills. */
	void GlanceAtWrist();
	/** HUD coaching slice 2 (docs/hud-coaching/): the Why key opens the reason behind the tip on the card (the HUD draws it).
	 *  Bean, Dec 2 2026: it pauses the game in lessons and free sail, never in a race; Why again (or Esc) closes it. */
	void SetCoachWhy(bool bOpen);
	bool IsCoachWhyOpen() const { return bCoachWhy; }
	/** The last-tip key's presses so far (the HUD brings the last tip back once per press). */
	int32 GetLastTipPresses() const { return LastTipPresses; }
	/** The lesson-steps key holds the folded lesson panel open (press again to fold it). */
	bool IsLessonStepsOpen() const { return bLessonStepsOpen; }
	bool IsWristUp() const { return WristAlpha() > 0.f; }
	float WristAlpha() const;
	static constexpr double WristHoldSeconds = 8.0;
	/** Graphics G4: menus and the loading screen hold the boat still; the logbook opens from the title and pause menus. */
	void SetHeldByUI(bool bHeld) { bHeldByUI = bHeld; StartClock.Hold(bHeld, Boat.GetState().Time); }
	/**
	 * The showroom (docs/showroom-wiring/): on a stage the boat is afloat and sailing on her spot (the trim assist trims
	 * for a close reach, the helm holds it, her way over the ground is taken out) and the free camera orbits her in the
	 * stage's framing; None is the chase camera and the still boat again. bRelocate (the front end) first moves her to
	 * open water near where she is when she is tied up or close to the shore; in game she stays where she is.
	 */
	void SetShowroomStage(EShowroomStage Stage, bool bRelocate);
	EShowroomStage GetShowroomStage() const { return ShowroomStage; }
	/** Shows another boat in place: her meshes load asynchronously, then she is built where this one is (SetBoat). */
	void ShowBoat(int32 Type);
	int32 GetBoatTypeIndex() const { return int32(Boat.GetConfig().Type); }
	/** The type loading for ShowBoat, or -1. */
	int32 GetShowroomLoadingType() const { return ShowroomLoad.IsValid() ? ShowroomLoadType : -1; }
	/** A ship drawn from her export (the frigate): whether every stage of her model is on the boat (the outside parts, the
	 *  rig's and the frames' own). True for a boat drawn otherwise. */
	bool IsShipModelBuilt() const { return !bShipOutsideModel || (bShipOutsideLoaded && !ShipRigLoad.IsValid() && !ShipFramesLoad.IsValid()); }
	bool HasShipModel() const { return bShipOutsideModel; }
	/** Every part a ship's exported model loads (the outside parts, then the rig's and the frames' own), for the showroom's
	 *  async load before she is built; empty when she is drawn from her config. */
	static TArray<FSoftObjectPath> ShipModelAssetPaths(const char* ConfigName);
	/** When the last ShowBoat swap was built (platform seconds; 0 none): the Boat screen's dip hides the change. */
	double GetShowroomSwapTime() const { return ShowroomSwapTime; }
	/**
	 * The menus' orbit input on a stage (the front end has keyboard focus, so the pawn's own input doesn't see it): a look
	 * in degrees (yaw right, pitch up), wheel notches in and out, the framing put back, and the Boat screen's auto spin
	 * (on by default; off keeps the camera where it is left).
	 */
	void ShowroomLook(const FVector2D& DeltaDeg);
	void ShowroomZoom(int32 Notches);
	void ShowroomResetView();
	void SetShowroomAutoSpin(bool bOn);
	bool GetShowroomAutoSpin() const { return bShowroomSpin; }
	/** Where the stage's camera stands from her bow, in degrees: 0 ahead, 90 her starboard beam, -90 port, 180 astern. */
	float GetShowroomViewBearing() const;
	/** The meshes a boat's model loads (ModelMeshesFor's paths), for the showroom's async load. */
	FSoftObjectPath DeckFittingsPath(Sailing::EBoatType Type) const;
	TArray<FSoftObjectPath> ModelAssetPaths(Sailing::EBoatType Type) const;
	/** The showroom spot (map m), where she is held. */
	FVector2D GetShowroomSpot() const { return ShowroomSpot; }
	bool IsHeldByUI() const { return bHeldByUI; }
	void SetLogOpen(bool bOpen) { bLogOpen = bOpen; }
	bool HasLastRun() const { return !LastRun.IsEmpty(); }
	void WatchLastRun() { if (!LastRun.IsEmpty()) SetWatching(true); }
	void SetChartOpenFromUI(bool bOpen) { bChartOpen = bOpen; }
	/** The game menu's Chart tab (docs/game-menu/): this water has a chart (the coast's; the lake has none). */
	bool HasChart() const;
	/** The Chart tab opens the chart, centred as the chart key does (on her with the GPS on, else on the DR), or shuts it. */
	void SetChartShownByMenu(bool bShow);
	/** The Chart tab's drag: the paper follows the pointer (screen pixels: right and down). */
	void DragChart(const FVector2D& ScreenPixels);
	/** The Chart tab's zoom: notches in (positive) or out, as the wheel does on the chart. */
	void ZoomChart(float Notches);
	/** The Chart tab's commands that need no view of the water: the GPS on the chart, clearing the plot, back to her. */
	void ChartCommand(FName Action);
	void SetPhotoFromUI(bool bOn) { SetPhoto(bOn); }
	// Graphics G4: the Controls screen rebinds through the same rows the old keys screen used (swaps on a conflict).
	void UIBuildKeyRows() { BuildKeyRows(); }
	void UIAssignKey(int32 Row, const FKey& Key) { AssignKey(Row, Key); }
	/** Both columns back to the defaults (saved to Input.ini). */
	void ResetKeys();
	/** The Classic keys preset (the layout before the keymap of Dec 8 2026), saved like any rebind. */
	void ResetKeysClassic();
	void AddLogEvent(const FString& Remarks);
	/** The passage plan's next waypoint on the coast (index into the area's plan), or -1. */
	int32 GetPassageIndex() const { return Voyage.Marks.IsEmpty() ? PassageIndex : Voyage.Next; }
	const FVoyage& GetVoyage() const { return Voyage; }
	bool CanPlanVoyage() const;
	void VoyageCommand(FName Command);
	bool IsVoyagePilotOn() const { return bVoyagePilot; }
	FString VoyageSummary() const;
	FString VoyageChoice() const;
	FString VoyageEta() const;

	/** Replays: each run (from a reset, a drill or a race start) is recorded; watch the last one (,) or sail against
	 *  it as a ghost (Tab > Ghost). Photo mode (9) freezes the world for pictures. */
	UPROPERTY() bool bGhost = false;
	bool bClassicRopesForTests = false;
	/** The gallery's whole boat (G3): a traffic-mode boat drawn as the player's (the hero J/22), set before spawning ends. */
	UPROPERTY() bool bGalleryDisplay = false;  // a traffic-mode actor drawn translucent: the replay's boat
	void BeginRun(const FString& Label);
	bool IsWatching() const { return bWatching; }
	bool IsPhotoMode() const { return bPhoto; }
	bool IsGhostOn() const { return bGhostOn; }
	const FReplay& GetLastRun() const { return LastRun; }
	double GetWatchTime() const { return WatchTime; }
	float GetWatchSpeed() const { return WatchSpeed; }
	double GetPhotoHintUntil() const { return PhotoHintUntil; }
	/** Photo mode's free camera (docs/photo-freefly/), while it is open; H hides its hint and readout. */
	AFreeCamera* GetFreeCamera() const { return bPhoto ? FreeCam.Get() : nullptr; }
	bool ArePhotoHintsHidden() const { return bPhotoHideHints; }
	double GetPhotoReadoutUntil() const { return PhotoReadoutUntil; }
	/** Photo mode's panel (docs/photo-mode/pc/): its settings, the row it is on and the focus it last set. Natural takes
	 *  the cinematic grade off while photo mode is open. */
	const FPhotoSettings& GetPhotoSettings() const { return PhotoSettings; }
	EPhotoRow GetPhotoRow() const { return PhotoRow; }
	float GetPhotoFocusM() const { return PhotoFocusM; }
	/** Camera views slice 3: the panel open (a tap of View or H opens and closes it; B closes it, then leaves; it opens
	 *  closed in the Off UI mode), and the pointer shown over it while Alt is held, to click it. */
	bool IsPhotoPanelOpen() const { return bPhotoPanelOpen; }
	bool IsPhotoPointerShown() const { return bPhotoPointer; }
	/** The panel's mouse: a click on a row, a tab, or a value's arrow (Dir +1 or -1 on the row it is on). */
	void SelectPhotoRow(EPhotoRow Row);
	void SelectPhotoPage(int32 Page);
	void StepPhotoValue(int32 Dir);
	bool IsPhotoNatural() const { return bPhoto && PhotoSettings.Look == EPhotoLook::Natural; }
	/** A photo is being taken: nothing is drawn on the canvas over it (the hint and the toast come after). */
	bool IsTakingPhoto() const { return GFrameCounter <= PhotoCleanFrame; }
	/** 2x capture is offered on High and Ultra. */
	static bool PhotoHighTier();
	void SetGhostFrame(const FReplayFrame& Frame);

	/** Reference capture (-SailingCapture=<preset>): a reference camera, locked exposure, no HUD, telemetry CSV. */
	bool IsCaptureMode() const { return CapturePreset != ECapturePreset::None; }
	/** Writes the capture's telemetry CSV (held in memory through the run); the bench calls it before it quits. */
	void FinishCaptureTelemetry();
	/** Bean's playtest: the keys every mapping context gets beside the rebindable rows (Esc opens the pause menu). */
	static void MapFixedKeys(class UInputMappingContext* Context, const TMap<FName, TObjectPtr<class UInputAction>>& InActions);
	/** The input actions for a list of bindings (Look is 2D, buttons are booleans, the rest axes). */
	static void MakeActions(UObject* Outer, const TArray<FSailingKeyBinding>& Bindings, TMap<FName, TObjectPtr<class UInputAction>>& InOutActions);
	/** The boat's mapping context (IMC_Sailboat, priority 0) or photo mode's (IMC_Photo, above it: its keys hide the
	 *  boat's, so the left stick flies the camera instead of steering). Buttons fire once on the press; photo mode's pad
	 *  toggle is a half-second hold, and another command on that button takes the tap. */
	static UInputMappingContext* BuildContext(UObject* Outer, FName Name, const TArray<FSailingKeyBinding>& Bindings,
		const TMap<FName, TObjectPtr<class UInputAction>>& InActions, bool bPhotoContext);
	static constexpr int32 PhotoContextPriority = 1;
	/** Walking a ship (docs/ship-walk/): the On deck view's context (IMC_Walk, above the boat's while you walk). */
	static UInputMappingContext* BuildWalkContext(UObject* Outer, FName Name, const TArray<FSailingKeyBinding>& Bindings,
		const TMap<FName, TObjectPtr<class UInputAction>>& InActions);
	/** A layer's context (walking, a ship's, the orders panel's): the bindings InLayer takes, buttons fired on the press. */
	static UInputMappingContext* BuildLayerContext(UObject* Outer, FName Name, const TArray<FSailingKeyBinding>& Bindings,
		const TMap<FName, TObjectPtr<class UInputAction>>& InActions, bool (*InLayer)(const FSailingKeyBinding&));
	/** A ship's (docs/ship-orders/): IMC_Ship whenever she is one, IMC_Walk over it while you walk, IMC_Orders over both while
	 *  the orders panel is open. */
	static constexpr int32 ShipContextPriority = 1;
	static constexpr int32 WalkContextPriority = 2;
	static constexpr int32 OrdersContextPriority = 3;
	/** The pad throttle's dead zone on the left stick's Y axis (the tiller is its X). */
	static constexpr float ThrottleStickDeadZone = 0.5f;
	/** Resetting the boat is a hold (keymap Dec 8, docs/keymap-dec8/). */
	static constexpr float ResetHoldSeconds = 1.f;
	/** The pad look's response curve (stick deflection to the power of this: fine aim near the centre). */
	static constexpr float PadLookCurve = 1.7f;
	ECapturePreset GetCapturePreset() const { return CapturePreset; }
	UCameraComponent* GetCaptureCamera() const { return CaptureCamera; }
	void AddCameraOrbit(const FVector2D& Delta, float ZoomDelta);

	/** Another vessel's whistle or the committee's horn, heard aboard (0 = silent). */
	void SetHorn(float Level, float Hz);
	/** The player's status under the rules: sailing, or power-driven with the engine running. */
	bool IsMotoring() const;

	/** Initial speed through the water in knots. */
	UPROPERTY(EditAnywhere, Category = "Boat")
	float StartSpeedKnots = 3.f;

	UPROPERTY(VisibleAnywhere, Category = "Boat")
	TObjectPtr<USceneComponent> BoatRoot;

	/** Hull shells and decks, generated from the physics hull shapes. */
	UPROPERTY(VisibleAnywhere, Category = "Boat")
	TObjectPtr<UProceduralMeshComponent> HullMesh;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** The reference camera (capture mode only): rigid on the boat, or standing off her on the water. */
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> CaptureCamera;

private:
	UStaticMeshComponent* AddPart(FName Name, UStaticMesh* Mesh, const FVector& LocationCm, const FVector& SizeCm, const FRotator& Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr);
	/** A runtime part of the current boat (rebuilt when the boat changes), colored. */
	UStaticMeshComponent* AddBoatPart(UStaticMesh* Mesh, const FVector& LocationCm, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr);
	/** A cylinder from one body point to another (stays, beams). */
	UStaticMeshComponent* AddRod(const Sailing::Vec3& A, const Sailing::Vec3& B, double DiameterM, const FLinearColor& Color);
	void RebuildBoatVisuals();
	void BuildHullMesh();
	// Visual V2: modelled boats (the J/22 first; BoatModelVisuals.cpp). A class with a model uses its hull, mast, boom
	// and rudder meshes and the rig lines drawn from their sockets instead of the procedural hull and shapes.
	// bOwnOutboard: the hull carries its own outboard (the pawn draws no stand-in box on the transom). bTravelerBridge: the
	// cockpit has the light J/22's traveler bridge for the crew's feet (FCrewGround; the hero's track is on the sole).
	struct FBoatModelMeshes { UStaticMesh* Hull = nullptr; UStaticMesh* Mast = nullptr; UStaticMesh* Boom = nullptr; UStaticMesh* Rudder = nullptr; UStaticMesh* Keel = nullptr; UStaticMesh* RudderBlade = nullptr; UStaticMesh* Interior = nullptr; UStaticMesh* Glass = nullptr; UStaticMesh* WiperLink = nullptr; UStaticMesh* WiperBlade = nullptr; UStaticMesh* TillerExt = nullptr; UStaticMesh* Wheel = nullptr; UStaticMesh* TillerBar = nullptr; UStaticMesh* Car = nullptr; UStaticMesh* Elevator = nullptr; UStaticMesh* Flap = nullptr; UStaticMesh* Wand = nullptr; UStaticMesh* Rigging = nullptr; UStaticMesh* Cockpit = nullptr; UStaticMesh* Transom = nullptr; TArray<UStaticMesh*> PlatformParts; UStaticMesh* Traveler = nullptr; UStaticMesh* SheetBlock = nullptr; UStaticMesh* ReturnBlock = nullptr; bool bOwnOutboard = false; bool bTravelerBridge = true; bool bMirrorTwinRudder = false; };
	FBoatModelMeshes ModelMeshesFor(Sailing::EBoatType Type) const;
	/** Whether this boat draws the rebuilt Catalina 22 (/Game/Boats/C22Hero, docs/c22-12) rather than the fleet model. */
	bool UseC22Hero(Sailing::EBoatType Type) const;
	/** Whether this boat draws the rebuilt Hobie 16 (/Game/Boats/Hobie16Hero, docs/hobie16-11) rather than the fleet model. */
	bool UseHobie16Hero(Sailing::EBoatType Type) const;
	void BuildModelVisuals(const FBoatModelMeshes& Model);
	UStaticMeshComponent* AddModelPart(UStaticMesh* Mesh, USceneComponent* Parent, const FVector& LocationCm);
	/** A rig point in the boat frame (cm) from a socket on one of the model's parts; mast points follow its bend. */
	FVector RigPoint(const UStaticMeshComponent* Part, FName Socket) const;
	void UpdateModelRig(float DeltaSeconds);
	/** Hardware fit wave 2 (BoatKitFittings.cpp, docs/hardware-fit/): the kit's masthead fly (its vane turned to the
	 *  apparent wind) in place of the two stand-in boxes, the jib's piston hanks riding the cloth's luff and the jib
	 *  halyard's snap shackle at the head. Each is skipped while its SM_Kit_ mesh isn't imported. */
	void BuildKitFittings();
	void UpdateKitFittings();
	void UpdateBoatWetness(float DeltaSeconds);
	/** Rain deck (docs/rain-deck): drips falling from the boom's underside and the sheer while the boat is wet. */
	void UpdateDrips(float DeltaSeconds);
	/** Spray hull (docs/spray-hull): the bow wave's curl, a sheet of water standing off each side of the bow at speed. */
	void UpdateBowWave(float DeltaSeconds);
	/** Puts the actor where the boat is. bBetweenSteps (the player's boat after her steps): drawn between the pose before
	 *  her last step and her pose now at ASailingGameMode::GetRenderTime, so she moves by each frame's own length like
	 *  the water (feedback #26). Otherwise (a reset, a re-place, traffic, the ghost) at her pose now, and the pose before
	 *  is forgotten. */
	void ApplyStateToTransform(bool bBetweenSteps = false);
	void UpdateRigVisuals(float DeltaSeconds);
	void BuildSailMesh(UProceduralMeshComponent* Mesh, const Sailing::FSailGeometry& Geo, const Sailing::FSailStripState* Strips, int32 Side, bool bMain);
	// Visual V3: the sails as cloth (SailCloth.h) and the telltales as ribbons.
	void UpdateSailCloth(UProceduralMeshComponent* Mesh, FSailCloth& Cloth, const Sailing::FSailGeometry& Geo, ESailKind Kind,
		const Sailing::FSailStripState* Strips, int32 Side, float DeltaSeconds);
	/** One sail's cloth to step and draw (UpdateSailCloths: the sails step in parallel, their meshes update after). */
	struct FSailUpdate { UProceduralMeshComponent* Mesh = nullptr; FSailCloth* Cloth = nullptr; const Sailing::FSailStripState* Strips = nullptr; int32 Side = 0; };
	void UpdateSailCloths(TArrayView<const FSailUpdate> Sails, float DeltaSeconds);
	void UpdateTelltaleRibbons();
public:
	/** Seconds spent simulating sail cloth, all boats, since the game started (the bench reports it per frame). */
	static double ClothCpuSeconds;
	/** Of that, the sails' wrinkles (docs/sail-wrinkles-cost/), summed over the sails' tasks (bench.json wrinkle_cpu_ms). */
	static double WrinkleCpuSeconds;
private:
	void UpdateTelltales();
	void CreateInput();
	void ApplyHeldInputs(float DeltaSeconds);

	void OnAxis(const FInputActionValue& Value, FName Action);
	void OnAxisReleased(const FInputActionValue& Value, FName Action);
	void OnLook(const FInputActionValue& Value);
	void OnZoom(const FInputActionValue& Value);
	void OnButton(const FInputActionValue& Value, FName Action);
	/** Capsized, the controller's righting button rights her (SailingBindings::RightingPadKey). */
	void PollPadRighting();
	void ChangeMenuValue(int32 Direction);
	void UpdateSound(float DeltaSeconds);

	Sailing::FBoatModel Boat;
	Sailing::FBoatControls Controls;
	Sailing::FFixedStepper Stepper;
	/** Her pose just before her last physics step (written by the step job), and where she was last drawn. */
	FBoatPose PoseBeforeLast;
	Sailing::Vec3 DrawnOrigin;
	Sailing::Quat DrawnOrientation;
	double DrawnTime = 0.0;
	/** Drawn rotation less her physics rotation (pitch, yaw, roll in degrees): what a view placed from the telemetry adds. */
	FRotator DrawnRotationOffset() const;
	/** A point in her body frame where she is drawn (BodyToWorld at the drawn pose). */
	Sailing::Vec3 DrawnBodyToWorld(const Sailing::Vec3& BodyPoint) const { return DrawnOrigin + DrawnOrientation.Rotate(BodyPoint); }
	Sailing::FAutoTrim TrimAssist;
	Sailing::FEasyAssists EasyAssists;
	Sailing::FEasyHelm EasyHelm;
	/** -SailingTraceBoat=<s> (docs/session-log/): the boat's state in the session log every s seconds of sim time; and,
	 *  in every run, one warning the first time it diverges (non-finite, or faster than 100 m/s). */
	double NextBoatTraceAt = 0.0;
	bool bBoatDivergedLogged = false;
	void TraceBoatState();
	/** -SailingDemo: the autopilot sails close-hauled and tacks every few seconds, for recordings and the QA gate. */
	bool bDemo = false;
	FString StatusMessage;
	FDrillRunner DrillRunner;
	ESailingDrill MenuDrill = ESailingDrill::None;
	double MaxContactKnots = 0.0;
	FSailStartClock StartClock;   // #598: since she was put at her start (ResetBoat, StartDrill), held time left out
	int32 DrillSerial = 0;
	// Career 1: what the boat counted during the drill (contacts begun, rules penalties) and its graded result.
	int32 DrillCollisions = 0, DrillInfractions = 0;
	bool bDrillGraded = false;
	double LastContactClock = 0.0;   // the boat clock at DrillContacts' last update
	FDrillContacts DrillContacts;   // #604: touches counted off the dock (DrillCollisions and MaxContactKnots mirror it)
	bool bCrewActionPressed = false;   // Prologue step 1: the crew-action button since the scene last stepped
	// Prologue step 2: the player's crew station and the rest of the crew (docs/prologue/README.md). Active only while a
	// scene runs; the scene's station orders arrive by serial, the station key and the grind taps between frames.
	Sailing::FStationControls Stations;
	int32 SceneStationSerial = 0;
	int32 GrindTaps = 0;
	bool bTravellerDumpPressed = false, bStationKeyPressed = false;
	void UpdateStations(Sailing::FStationInput& OutInput);
	bool bDrillEasy = false; // Easy mode's assists were on at any time during the drill (its medal is capped: career.json)
	FCareerProgress::FAward CareerAward;
	FString DevFinishOutcome;   // DevFinishDrill's outcome, used on the next drill update
	FLearningCoach Learning;
	double HandbookTipAt = -100.0;   // the coach's last tip filed in the handbook (its ShownAt)
	size_t LearningTrafficEvents = 0;
	double NextDockScan = 0.0, NearestDock = -1.0;
	void UpdateLearning();
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> MarkMeshes;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> DummyMesh;
	/** The drill marks / the crew-overboard dummy are the kit's meshes (origin on the waterline), not engine shapes. */
	bool bKitDrillMarks = false;
	bool bKitDummy = false;
	void UpdateDrillVisuals();
	void UpdateNavLights();
	void UpdateLogbook(float DeltaSeconds);
	void UpdateGhost(float DeltaSeconds);
	void BuildKeyRows();
	bool AssignKey(int32 Row, const FKey& Key);
	void RebuildMappings();
	void PollKeyCapture();
	bool bKeysOpen = false, bCapturingKey = false;
	uint64 CaptureFrame = 0;
	int32 KeysIndex = 0;
	TArray<FKeyRow> KeyRows;
	FString KeysMessage;
	ASailboatPawn* EnsureGhost();
	void ApplyGhostMaterial();
	void SetWatching(bool bOn);
	void SetPhoto(bool bOn);
	void TakePhoto();
	FReplay Recording, LastRun;
	void SetupCapture();
	void UpdateCapture(float DeltaSeconds);
	void WriteCaptureSettings() const;
	ECapturePreset CapturePreset = ECapturePreset::None;
	FCaptureTelemetry CaptureTelemetry;
	FString CaptureName;
	float CaptureBearing = NAN;       // degrees off the bow; NAN until the leeward side is known
	float CaptureEV = NAN;            // -SailingEV; NAN = auto exposure, frozen once settled
	double CaptureElapsed = 0.0, CaptureSettingsWritten = -1.0;
	bool bExposureFrozen = false;
	bool bShoreStandSet = false;
	bool bCaptureBearingResolved = false;
	float HelmSide = 0.f;             // helm eye: -1 port .. +1 starboard, moving across after a tack
	FVector ShoreStand = FVector::ZeroVector;
	// Film mode (FilmMode.h): -SailingTripod's stand and lens, -SailingShotFile's move.
	FFilmTripod FilmTripod;
	FFilmShot FilmShot;
	float CaptureBlur = 0.f;          // the capture's motion blur (CaptureMotionBlurAmount)
	bool bCaptureBlurExplicit = false; // -SailingMotionBlur=<a> given: it wins over the rain term (RainBlur.h)
	float CaptureBlurApplied = 0.f;   // this frame's amount after the rain term (UpdateCapture)
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LensDistortionMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> LensDistortionAsset; // referenced for the cook
	bool bGhostOn = false, bWatching = false, bPhoto = false;
	FFeedbackRecorder FeedbackRecorder;
	TArray<FString> SessionPhotos;
	/** Visual V7: the cockpit view (the helm's eyes): a filtered copy of the boat's accelerations moves the head, it
	 *  leans a little into the heel (bounded so the instruments stay readable and the horizon honest). */
	bool bCockpit = false;
	enum class EWalkArea : uint8 { None, Cabin, Stern };
	EWalkArea WalkArea = EWalkArea::None;
	FVector2D WalkPosition = FVector2D::ZeroVector;
	FVector CockpitAccel = FVector::ZeroVector, CockpitPrevVel = FVector::ZeroVector, CockpitHead = FVector::ZeroVector;
	float CockpitRoll = 0.f;
	FCockpitEye CockpitEye;                  // docs/cockpit-tack/: the steadied eye through a crossing
	float CockpitLastYaw = 0.f;
	double CockpitLookedAt = -1e9;           // when the player last turned the view
	void EnterWalk(EWalkArea Area);
	friend class FHR69PlatformTest;
	void UpdateCockpitCamera(float DeltaSeconds);
	// Camera views slice 4 (ChaseCamera::MountFor): the mounted camera in use (Chase: none), placed in the world each frame
	// by UpdateMountedCamera on the pawn's own Camera (photo mode opens from it, as from the others).
	ChaseCamera::EView MountedView = ChaseCamera::EView::Chase;
	ChaseCamera::EView StartView = ChaseCamera::EView::Chase;   // the view a sail starts in (BeginPlay)
	ChaseCamera::FMount ViewMount;
	float MountFov = 90.f;
	float MountBearing = 0.f;       // a world camera's bearing off her bow now (0..360, the stern side: ChaseCamera::SideBearingDeg)
	float MountLeeward = 1.f;       // the side it stands on (+1 starboard)
	float MountOtherTackS = 0.f;    // how long she has been on the tack that wants the other side
	float MountHeading = 0.f;       // her heading as the world camera follows it (deg)
	float MountWaterZ = 0.f;        // her mean waterline as it follows it (cm, world)
	bool bMountStarted = false;
	void EnterMountedView(ChaseCamera::EView View);
	void LeaveMountedView();
	void UpdateMountedCamera(float DeltaSeconds);
	/** The lens is placed in the world each frame (the helm view or an onboard mount), not on the chase arm. */
	bool IsCameraPlaced() const { return bCockpit || IsMountedView(); }
	/** An onboard mount (masthead, transom, bow): no shore lift, as the helm view. */
	bool IsOnboardMount() const { return IsMountedView() && ViewMount.bOnboard; }
	/** Storm look (docs/storm-look/camera-buffet/): Settings > Camera shake: slams, seas coming aboard and strong wind
	 *  buffet the chase and cockpit views (FCameraBuffet), fed by UpdateBoatWetness's bow and rail tests. */
	void UpdateCameraBuffet(float DeltaSeconds);
	Sailing::FCameraBuffet CameraBuffet;
	double BuffetSlamClosing = 0.0, BuffetGreenM = 0.0;
	bool bBuffetApplied = false;
	void UpdatePhotoLens();
	/** The boat's context, and photo mode's above it while photo mode is open. */
	void ApplyMappingContexts();
	UPROPERTY(Transient) TObjectPtr<AFreeCamera> FreeCam;
	bool bPhotoHideHints = false;
	bool bPhotoPanelOpen = true;
	bool bPhotoPointer = false;
	/** X held (Alt on a keyboard): the left stick zooms, the right stick tilts, the D-pad's up and down set the speed. */
	bool IsPhotoAltHeld() const;
	float PhotoAltRoll = 0.f;   // the right stick's sideways push while X is held, for the tilt (taken each frame)
	void UpdatePhotoPointer();
	void StepPhotoSpeed(int32 Dir);
	// The panel: settings kept for the session, the row it is on, the focus distance it eases to, the scene it hid.
	FPhotoSettings PhotoSettings;
	EPhotoRow PhotoRow = EPhotoRow::Focal;
	float PhotoFocusM = 20.f;
	uint64 PhotoCleanFrame = 0;
	bool bPhotoHidMine = false, bPhotoHidCrew = false;
	bool bCrewShownApplied = true;   // UpdateCrewShown: what the figures were last set to, and for which crew
	TWeakObjectPtr<class USkeletalMeshComponent> CrewShownFor;
	TArray<TWeakObjectPtr<AActor>> PhotoHidden;
	void StepPhotoPanel(FName Action);
	void ApplyPhotoScene(bool bOn);
	/** Settings > Show crew (USailingSettings::IsShowCrew): your boat's figures drawn; other boats always show theirs. */
	bool CrewShown() const;
	/** Hides or shows your boat's crew figures when the setting (or photo mode's Crew row) changes, or the crew is rebuilt. */
	void UpdateCrewShown();
	void UpdatePhotoHullClip();
	// The showroom: its stage, the spot (map m) and heading she is held on, the current that takes out her way over the
	// ground, the side she sails on, the helm, and the async load of a boat being swapped in (the shown boat's stays
	// resident until the next one is shown).
	EShowroomStage ShowroomStage = EShowroomStage::None;
	FVector2D ShowroomSpot = FVector2D::ZeroVector;
	float ShowroomYaw = 0.f;
	double ShowroomSide = 1.0;
	bool bShowroomPose = false;
	Sailing::FAutopilot ShowroomPilot;
	TSharedPtr<FStreamableHandle> ShowroomLoad, ShowroomResident;
	int32 ShowroomLoadType = -1;
	double ShowroomSwapTime = 0.0;
	bool bShowroomSpin = true;
	double ShowroomLoadStart = 0.0;
	void FinishShowroomSwap();
	void ApplyShowroomFraming(bool bKeepYaw);
	AFreeCamera* EnsureFreeCamera();
	/** Stills: -SailingPhoto=<sim s> opens photo mode, -SailingPhotoCam="<fwd m>,<right m>,<up m>[,<yaw>,<pitch>]" places
	 *  the free camera off the boat through its limits (yaw from her heading; without it the camera faces her). */
	double PhotoAt = -1.0;
	FString PhotoCamArg;
	double NextPhotoSpeedStep = 0.0, NextPhotoZoomStep = 0.0, PhotoReadoutUntil = 0.0;
public:
	bool IsCockpitView() const { return bCockpit; }
	/** Camera views slice 4: a mounted camera (drone, chase boat, masthead, transom, bow) is in use. */
	bool IsMountedView() const { return MountedView != ChaseCamera::EView::Chase; }
	/** The mounted camera's field of view (deg; the wheel zooms it). */
	float GetMountFov() const { return MountFov; }
	/** The helm's eyes on or off (bAnnounce: the status line says so). */
	void SetCockpitView(bool bOn, bool bAnnounce = true);
	/** Camera views (docs/camera-views/): any view (Chase, Overview, Helm or a mounted camera); bRemember saves it (Settings > Camera) and says so. */
	ChaseCamera::EView GetCameraView() const;
	void SetCameraView(ChaseCamera::EView View, bool bRemember);
	/** docs/camera-cut/: camera cuts told to the renderer so far (a reset, a view change, a snap), and whether this frame or
	 *  the next is still flagged as one (no motion blur, no TSR/TAA history carried across the jump). */
	int32 GetCameraCutsMarked() const { return CameraCutsMarked; }
	bool IsCameraCutPending() const { return CameraCutsMarked > 0 && GFrameCounter <= CameraCutUntilFrame; }
	const ChaseCamera::FRig& GetChaseRig() const { return ChaseRig; }
	float GetChaseArmCm() const { return CameraDistance; }

	/**
	 * Walking a ship (docs/ship-walk/): a boat with a walk map (Content/TerrainData/Ships/<her name>.walk, or
	 * -SailingWalkMap=<name> on any boat for tests) adds On deck to the view cycle after Helm: you walk her decks in the
	 * first person (IMC_Walk), the helmsman keeps her on her course (her true wind angle when you left the wheel), and the
	 * decks below load as you go down to them. Her Helm view is you standing at the wheel (the map's Helm spot).
	 */
	bool CanWalk() const { return WalkMap.IsLoaded(); }
	/** A square-rigger's Helm view is you standing at her wheel on the map, and she has the orders panel (G, the pad's X).
	 *  A yacht with a walk map (Bluebonnet, docs/ship-walk/) keeps her seated helm view and her keys (G is wing on wing on
	 *  a sloop): only On deck walks her. */
	bool HelmOnWalkMap() const { return CanWalk() && Boat.GetConfig().HasSquareRig(); }
	bool HasShipOrders() const { return HelmOnWalkMap(); }
	bool IsWalking() const { return bWalking; }
	void SetWalking(bool bOn, bool bAnnounce = true);
	const Sailing::FWalkMap& GetWalkMap() const { return WalkMap; }
	const Sailing::FShipWalker& GetWalker() const { return Walker; }
	/** The HUD's line while walking ("E: take the ladder down to the gun deck"), empty when there is nothing to say. */
	FString GetWalkPrompt() const;
	/** Decks below with their meshes in (bit per walk-map deck), for the HUD's debug line and the tests. */
	uint32 GetDecksShown() const;
	/** The felt gravity in her frame (m/s^2, pointing down at rest): the world's, less her acceleration at the walker. */
	Sailing::Vec3 FeltGravityShip() const;
	/** A ship's orders (docs/ship-orders/): the panel (G or the pad's X on a ship), what she can be ordered to do now, and
	 *  the panel's lines for the HUD (0 the tabs, 1 the rows, 2 the row's line or why it can't be ordered now). */
	const Sailing::FShipOrdersPanel& GetShipOrders() const { return ShipOrders; }
	Sailing::FShipOrderContext GetShipOrderContext() const;
	FString GetOrdersPanelText(int32 Part) const;
	/** Her helmsman has the wheel (you walk, or told him to take her). */
	bool HasShipHelmsman() const { return bShipHelmsman; }
	/** 0 on deck to 1 a few seconds after you go below (under a deckhead): the exposure opens by up to
	 *  ASailingEnvironment's kBelowDecksStops as an eye adapts to a cabin. */
	float GetBelowDecksAdapt() const { return BelowAdapt; }
	/** A ship's rig on the model (docs/ship-rig/): her table (null for a boat without one) and its pose now. */
	const Sailing::FShipRigData* GetShipRig() const { return ShipRig; }
	const Sailing::FShipRigPose& GetShipRigPose() const { return ShipRigPose; }
	/** A ship's moving parts (docs/ship-frames/): her table (null for a boat without one) and their pose now. */
	const Sailing::FShipFramesData* GetShipFrames() const { return ShipFrames; }
	const Sailing::FShipFramesPose& GetShipFramesPose() const { return ShipFramesPose; }
	/** Whether this ship is drawn from her exported outside model (docs/frigate-import/), and how many of its parts are on her. */
	bool DrawsShipOutsideModel() const { return bShipOutsideModel; }
	int32 ShipOutsidePartsShown() const { return ShipOutsideMeshes.Num(); }
private:
	Sailing::FWalkMap WalkMap;
	FString WalkMapName;                     // the ship the map is for
	Sailing::FShipWalker Walker;
	bool bWalking = false;
	bool bWalkUsePending = false;            // Use pressed since the last walk step
	FVector2D WalkLook = FVector2D::ZeroVector;   // the look's turn since the last walk step (deg: yaw, pitch)
	Sailing::FAutopilot WalkPilot;           // her helmsman while you walk
	FString WalkPromptShown;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> WalkContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> ShipContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> OrdersContext;
	Sailing::FShipOrdersPanel ShipOrders;
	bool bShipHelmsman = false;
	/** Her manoeuvres (tack, wear, heave to: FShipHandling, stepped with the physics), and the step last called out. */
	Sailing::FShipHandling ShipHandling;
	Sailing::EShipManoeuvreStep ShipHandlingCalled = Sailing::EShipManoeuvreStep::Idle;
	int32 ShipSailPlan = 0;            // the plan she carries on her officers' ladder (Sailing::ApplySailOrder), -1 off it
	/** Starts a manoeuvre with her helmsman at the wheel; follows it each frame (its calls, the course after it). */
	void StartShipManoeuvre(Sailing::EShipManoeuvre Manoeuvre);
	void UpdateShipManoeuvre();
	/** The helmsman takes her at the wind angle she has now. */
	void ShipHelmsmanTakes();
	/** An orders panel key (or the panel's own); true when it was one (OnButton stops there). */
	bool OnOrdersButton(FName Action);
	void GiveShipOrder(const Sailing::FIssuedOrder& Order);
	/** The decks below (index by walk-map deck): their mesh assets (null where the ship has none), meshes, async loads
	 *  and when each stopped being wanted (platform seconds, -1 while wanted). */
	TArray<FSoftObjectPath> DeckMeshPaths;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> DeckMeshes;
	TArray<TSharedPtr<struct FStreamableHandle>> DeckLoads;
	TArray<double> DeckUnwantedSince;
	void ClearDeckMeshes();
	void LoadWalkMap();
	void PlaceWalkerAtHelm();
	/** -SailingWalkAt=<deck>,<x>,<y>[,<yaw>] (stills): once, a second in, walking on that deck at that spot in her frame. */
	void ApplyWalkAt();
	bool bWalkAtDone = false;
	/** The cabin lamps (walk map "Lamp" spots) of each shown deck: lit with its mesh, gone with it. */
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> DeckLamps;
	TArray<int32> DeckLampDecks;
	/** Per walk-map deck: whether its lamps are lit, and when they stopped being wanted (platform seconds, -1 while
	 *  wanted). A deck shown only as the overhead of the one below (FShipWalker::DecksOverhead) keeps its lamps unlit. */
	TArray<bool> DeckLampsLit;
	TArray<double> DeckLampsUnlitSince;
	void SetDeckLamps(int32 Deck, bool bOn);
	/** A ship's placed copies below (ShipOutside::FDeckTable: the frigate's berth deck hammocks, hooks, messes and chests)
	 *  by walk-map deck: their meshes, loaded with the deck's; one instanced mesh per part, shown with the deck. Her
	 *  lanterns (FLantern) are lit by SetDeckLamps with the deck's lamps. */
	TArray<TArray<FSoftObjectPath>> DeckCopyPaths;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> DeckCopies;
	TArray<int32> DeckCopyDecks;
	void SetDeckCopies(int32 Deck, bool bOn);
	float BelowAdapt = 0.f;
	void UpdateBelowAdapt(float DeltaSeconds);
	void UpdateWalk(float DeltaSeconds);
	void UpdateWalkCamera(float DeltaSeconds);
	void UpdateDeckStreaming();
	/** A walking command while walking; true when it was one (OnButton stops there). */
	bool OnWalkButton(FName Action);
	/** A ship's rig on the model (docs/ship-rig/, ShipModelVisuals.cpp): the table, its pose, the parts it moves (on the
	 *  boat already or loaded for it) and the load of the missing ones. */
	const Sailing::FShipRigData* ShipRig = nullptr;
	Sailing::FShipRigPose ShipRigPose;
	TArray<FShipRigPart> ShipRigParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ShipRigOwnMeshes;
	TArray<FSoftObjectPath> ShipRigPending;
	TArray<FShipRigPart> ShipRigPendingParts;
	TSharedPtr<struct FStreamableHandle> ShipRigLoad;
	void ClearShipRig();
	void BindShipRig();
	void UpdateShipRig(float DeltaSeconds);
	/** A ship's moving parts (docs/ship-frames/, ShipModelVisuals.cpp): the tiller and its ropes with the rudder, the wheel
	 *  with them, the cabin doors for the walker. The table, their pose, the parts (found on the model or loaded for it)
	 *  and the load of the missing ones. */
	const Sailing::FShipFramesData* ShipFrames = nullptr;
	Sailing::FShipFramesPose ShipFramesPose;
	TArray<FShipFramePart> ShipFrameParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ShipFrameOwnMeshes;
	TArray<FSoftObjectPath> ShipFramesPending;
	TArray<FShipFramePart> ShipFramesPendingParts;
	TSharedPtr<struct FStreamableHandle> ShipFramesLoad;
	void ClearShipFrames();
	void BindShipFrames();
	void UpdateShipFrames(float DeltaSeconds);
	/** A ship's outside model (docs/frigate-import/, ShipOutsideVisuals.cpp): the parts of her export built in her frame,
	 *  loaded under BoatRoot and shown by her state (bShipOutsideModel: her table and hull are in the project, so the
	 *  stand-in hull, foils and spars are not drawn). The rig and the frames leave her parts to it (ShipOutsideOwns). */
	bool bShipOutsideModel = false;
	TArray<FShipOutsidePart> ShipOutsideParts;
	TSet<FString> ShipOutsideNames;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ShipOutsideMeshes;
	TArray<FSoftObjectPath> ShipOutsidePending;
	TSharedPtr<struct FStreamableHandle> ShipOutsideLoad;
	bool bShipOutsideLoaded = false;
	uint32 ShipOutsideStateShown = 0;
	bool HasShipOutsideModel() const;
	bool ShipOutsideOwns(const FString& PartName) const;
	void ClearShipOutside();
	void BindShipOutside();
	void UpdateShipOutside(float DeltaSeconds);
	/** Her guns (docs/cannon-fire/, the player's ship only): the battery on BoatRoot, whether each side was told to keep
	 *  firing (the panel's cease fire), and its shots shaking the camera. */
	UPROPERTY(Transient) TObjectPtr<ACannonBattery> ShipBattery;
	bool bShipGunsFiring[2] = { false, false };
	void OnShipGunFired(const FCannonFiredEvent& Event);
private:
	double WatchTime = 0.0;
	float WatchSpeed = 1.f;
	double PhotoHintUntil = 0.0;
	UPROPERTY(Transient) TObjectPtr<ASailboatPawn> GhostBoat;
	FLogEntry MakeLogEntry(const TCHAR* Kind, const FString& Remarks) const;
	FLogbook Logbook;
	bool bLogOpen = false;
	bool bCoachWhy = false;
	bool bPausedForWhy = false;
	bool bLessonStepsOpen = false;
	int32 LastTipPresses = 0;
	double WristUpAt = -1.0;
	double WristDownAt = -1.0;
	bool bHeldByUI = false;
	bool bLogStarted = false;
	double LogNm = 0.0;
	double NextWatchUnix = 0.0;
	int32 PassageIndex = -1;
	FVoyage Voyage;
	FString VoyageFile, VoyageWorld, VoyageNotice;
	int32 Destination = 0;
	double NextVoyageSave = 0.;
	bool bRouting = false;
	friend class FVoyageTakeoverTest;
	bool bVoyagePilot = false;
	Sailing::FAutopilot PassagePilot;
	void SteerVoyage();
	void ReleaseVoyagePilot();
	mutable double ForecastAt = -1.;
	mutable double ForecastDuration = 0.;
	mutable FString VoyageFlow;
	bool bConfirmClear = false;
	bool bRestoringVoyage = false;
	void SaveVoyage();
	bool bWasAground = false, bWasCapsized = false, bWasTouching = false, bWasDrillComplete = false;
	void SetChartOpen(bool bOpen);
	SailingNav::FPlot Plot;
	bool bChartOpen = false;
	bool bShowGps = true;
	bool bChartArgsApplied = false;
	FVector2D ChartCenter = FVector2D::ZeroVector;
	double ChartMetersPerPixel = 8.0;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> NavLights; // port, starboard, stern, steaming
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> EmissiveMaterial;
	// Not transient: the default object's reference is what puts M_Ghost into the cook (it is only used at runtime).
	UPROPERTY() TObjectPtr<UMaterialInterface> GhostMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	// Visual V2: the J/22 model's meshes and the boat parameter collection (not transient: the default object's
	// references put them into the cook).
	UPROPERTY() TObjectPtr<UStaticMesh> J22HullMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> J22MastMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> J22BoomMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> J22RudderMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> RopeMaterial;
	UPROPERTY() TObjectPtr<class USkeletalMesh> SailorMesh;
	UPROPERTY() TMap<FName, TObjectPtr<UMaterialInterface>> CrewMaterials; // slot name -> MI_Boat_Crew<slot>
	// Visual V3: the crew's place, blended over each change of stance (CrewPose.h). Crew C1: the joints are posed by each
	// sailor's animation node (CrewAnimInstance.h); the game thread keeps where they sit and the stance transitions.
	struct FCrewFigure
	{
		FVector Location = FVector::ZeroVector; float Yaw = 0.f; float Roll = 0.f; bool bStarted = false; int32 Rig = -1;
		ECrewStance Stance = ECrewStance::Cockpit; int32 Transition = 0; float TransitionS = 1.f, TransitionSeconds = 0.6f;
		FVector FromLocation = FVector::ZeroVector; float FromYaw = 0.f, FromRoll = 0.f;
		FCrewCrossing Crossing;   // docs/crew-tack/
		int32 ExtHand = -1; double SwapAt = -1.0;   // the helm's hand on the extension, and when it changes hands
	};
	TSharedPtr<const Sailing::FBoatConfig> CrewConfig; // the boat the crew stand on, shared with their animation (read on workers)
	double PrevBoomAngle = 0.0;
	FVector GazeBoatCm = FVector::ZeroVector; double NextGazeSearch = 0.0; // another boat in view (the player's crew glance at it)
	class USkeletalMeshComponent* NewCrewBody(class USkeletalMesh* Mesh, int32 Rig);
	// Visual V7: the MetaHuman crew on the player's boat on Medium and High (SK_Sailor elsewhere): per role the body,
	// face and outfit meshes (MetaCrewMeshes, 3 per role) and the rig that carries SK_Sailor's poses to them.
	UPROPERTY(Transient) TArray<TObjectPtr<class USkeletalMesh>> MetaCrewMeshes;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> CrewPFDMesh;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> CrewCapMesh;
	TArray<FCrewRig> MetaCrewRigs;
	FBoatLivery Livery; // Graphics G3: this boat's colours, wear and sail number
	uint32 CrewSeed = 0; // pc/crew-colours: the livery's seed, for the crew's polos and life jackets (CrewOutfit.h)
	// Boat skins (docs/skins): the skin she wears over the livery (RebuildBoatVisuals), its rope colours by look, and the
	// Customize screen's preview, which beats the saved choice while it is set.
	FBoatSkin Skin;
	bool bHasSkin = false;
	uint8 SkinRopeColumns[256] = {};
	FBoatSkin PreviewSkin;
	/** Name on the hull (HullName.h): the lettering's texture, kept for the hull's material. */
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> HullNameTexture;
	FString HullNameDrawn;       // the name that texture holds
	FVector2D HullNamePx = FVector2D(1.0, 1.0);
	bool bSkinPreview = false;
	bool LoadMetaCrew();
	class USkeletalMeshComponent* AddMetaHumanFigure(int32 CrewRole, int32 Index);
public:
	/** Whether any of the crew are MetaHumans (for the tests, the bench and the falls). A big crew has them aft only
	 *  (docs/crew-cost/: CrewFigureIsMetaHuman), so the first figure, forward, may be SK_Sailor. */
	bool HasMetaHumanCrew() const { return CrewFigures.ContainsByPredicate([](const FCrewFigure& F) { return F.Rig >= 0; }); }
	/** How many of the crew are MetaHumans (docs/crew-cost/). */
	int32 NumMetaHumanCrew() const { int32 N = 0; for (const FCrewFigure& F : CrewFigures) { if (F.Rig >= 0) ++N; } return N; }
	const TArray<TObjectPtr<class USkeletalMeshComponent>>& GetCrewMeshes() const { return Crew; }
	const FBoatLivery& GetLivery() const { return Livery; }
	/** Boat skins: shows a skin on this boat without saving it (the Customize screen), and rebuilds her look. */
	void SetSkinPreview(const FBoatSkin& InSkin);
	/** Ends the preview: she wears her saved skin (or none) again. */
	void ClearSkinPreview();
	/** Rebuilds her look from the saved choice (after the Customize screen saves or takes a skin off). */
	void RefreshSkin();
	bool HasSkin() const { return bHasSkin; }
	const FBoatSkin& GetSkin() const { return Skin; }
	/** Rig clearance (SailingSim.Visual.RigClearance): in a bare test world, a steady breeze and the autopilot holding a true
	 *  wind angle (deg, + = wind from starboard), and the rig lines recorded as they are built (boat frame, cm): each drawn
	 *  line, named, plus the spreaders (not drawn as lines: the mast model has them) for the sails to clear. */
	void HoldForTests(double TwaDeg, double WindKnots);
	/** The autopilot's new true wind angle, sailing on (SailingSim.Visual.SheetClearance: through a tack or a gybe). */
	void RetargetForTests(double TwaDeg) { DemoPilot.TargetTWADeg = TwaDeg; DemoBaseTwa = TwaDeg; }
	/** Draws her ropes with the classic lay AI boats and ghosts use (BridgeSupports), for SailingSim.Visual.SheetClearanceClassic. */
	void SetClassicRopesForTests(bool bOn) { bClassicRopesForTests = bOn; }
	struct FRigLineSample { FVector A, B, Sag; float RadiusCm = 0.f; const TCHAR* Name = TEXT(""); TArray<FVector> Points; /* the drawn centreline */ };
	const TArray<FRigLineSample>& GetRigLineSamples() const { return RigLineSamples; }
	bool HasModelTravelerBridge() const { return bModelTravelerBridge; }
	/** Whether the trimmer holds the working jib sheet's tail (the rig lines run it into their hand), for the tests. */
	bool IsJibTailHeld() const { return JibGripCm.IsSet(); }
	const UProceduralMeshComponent* GetSailMesh(int32 Sail) const { return Sail == 0 ? MainSail.Get() : Sail == 1 ? JibSail.Get() : SpinSail.Get(); }
	const FSailCloth& GetSailCloth(int32 Sail) const { return Sail == 0 ? MainCloth : Sail == 1 ? JibCloth : SpinCloth; }
	/** Crew C5: the crew's falls (CrewFalls.h), for the tests and the stills. */
	const FCrewFalls& GetCrewFalls() const { return CrewFalls; }
	bool HasCrewFalls() const { return bCrewFalls; }
private:
	// Crew C5: falls (CrewFallsVisuals.cpp): Physics Control on the MetaHuman bodies, a deck box to land on.
	FCrewFalls CrewFalls;
	UPROPERTY(Transient) TObjectPtr<class UPhysicsControlComponent> CrewControl;
	UPROPERTY(Transient) TObjectPtr<class UBoxComponent> CrewDeck;
	bool bCrewFalls = false, bKnockdownDone = false;
	double KnockdownAt = -1.0;
	float KnockdownRate = 80.f; // deg
	float KnockdownSeconds = 0.f; // over this long (0: in one frame); docs/capsize-water/
	double KnockdownLaid = 0.0;   // the share laid over so far
	double KnockdownStartHeel = 0.0; // rad, her heel when the roll began
	void SetupCrewFalls();
	void UpdateCrewFalls(float DeltaSeconds);
	void SetCrewPhysicsActive(bool bActive);
	/** Crew falls' recovery: the bodies back on their animation (kinematic, controls off, physics off). */
	void StandCrewUp();
	TArray<FCrewFigure> CrewFigures;
	double PrevCrewOffset = 0.0;
	float ShownCrewOffset = 0.f, ShownCrewOffsetV = 0.f; bool bShownCrewOffset = false; // round 10: a dinghy sailor's offset, smoothed
	void UpdateCrewFigures(float DeltaSeconds);
	UPROPERTY() TObjectPtr<UMaterialInterface> SailMainMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SailJibMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SailSpinMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> TelltaleMaterial;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> TelltaleRibbons;
	FSailCloth MainCloth, JibCloth, SpinCloth;
	double ClothMainHeadZ = -1.0;  // re-init the main's cloth when a reef changes it
	bool bTelltalesBuilt = false;
	UPROPERTY() TObjectPtr<UMaterialInterface> WireMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> CarMaterial;
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> BoatParameters;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelHull;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> J22HullMaterial;
	bool bModelTravelerBridge = true; // FBoatModelMeshes::bTravelerBridge of the model drawn
	// Rope physics (docs/rope-sim/): the player's boat's loose ropes from frame to frame (BoatModelVisuals.cpp).
	TSharedPtr<struct FRopeLooseState> RopeLooseState;
	bool bRopesStartAgain = false; // ResetBoat: the loose ropes start again from the lay at the next UpdateModelRig
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelMast;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelBoom;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelRudder;
	/** #618: the model's stowed tiller extension as a part of its own (SM_<Tag>_TillerExt, SM_J22H_TillerExt), turning with
	 *  the rudder: shown while stowed, hidden while the live one is in the helm's hand. Null where it is baked into the rudder
	 *  or not modelled. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelTillerExt;
	/** J-Class 14: a wheel as a part of its own (SM_Bluebonnet_Wheel), on WheelPivot at the hull's WheelHub socket, turned about
	 *  WheelAxis (the shaft, toward the hull's WheelAxis socket) by WheelTurnsHardOver turns over the rudder's travel. Null
	 *  where the wheel is in the hull's mesh (the maxi, the Catalina 30) or the boat has a tiller. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelWheel;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> WheelPivot;
	/** Catalina 22 rebuild (docs/c22-13): the swing keel on its pin (the hull's KeelPin) and the rudder's blade on its bolt
	 *  (the rudder part's RudderBolt), turned in the tick by KeelSwingTurn and BladeKickTurn. Null for every other model. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KeelPivot;
	/** The foiling moth (docs/moth-13, docs/moth-physics): the elevator on the rudder's ElevatorPivot (pitched by the twist
	 *  grip), the main foil's flap on the hull's FlapHinge (by the wand's linkage) and the wand on WandPivot (swung to the
	 *  water), each built about its own pivot; turned in the tick from the physics' telemetry. Null for every other model. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElevatorPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> FlapPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> WandPivot;
	// (One a rudder: the rebuilt Hobie 16's two blades kick up together, each on its own head's bolt.)
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BladePivots;
	/** Hobie 16 rebuild (docs/hobie16-11): the tiller crossbar (SM_Hobie16Hero_TillerBar), held by the tick on both tiller
	 *  arms' ends as the rudders turn (TillerBarPose). TillerArmCm: the port arm's end (the rudder part's TillerBarJoint) in its
	 *  rudder's frame; the starboard arm is its mirror. TillerBarRestCm: the bar's origin at rest (the hull's TillerBarMid). */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ModelTillerBar;
	FVector TillerArmCm = FVector::ZeroVector;
	FVector TillerBarRestCm = FVector::ZeroVector;
	/** The traveller car is the model's own part (SM_Hobie16Hero_Car, built about Traveler_C on the track), not a stand-in box. */
	bool bModelCar = false;
	FVector2D KeelPinM = FVector2D::ZeroVector;  // the pin (body x, z; m)
	double KeelTurnShown = 0.0;                  // rad: the keel as drawn, wound toward the physics' at KeelWindRate
	static constexpr double KeelWindRate = 0.25; // rad/s: her winch winds the plate up or down in about 4 s (the look only)
	FVector WheelAxis = FVector::ForwardVector;  // boat frame, along the shaft toward the wheel box
	float WheelRimRadiusCm = 0.f;                // the rim's centre line (WheelRim socket), 0 without a wheel part
	/** The Veyrholm 69: her two wheels (one at each helm, no WheelHub) and the helm console's live instruments (one
	 *  material drives both helms and the companionway repeaters: heading, speed, apparent wind speed and angle). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> HelmWheels;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HelmInstruments;
	/** Graphics G6: what a keelboat wears tied up in her slip (build_berthed.py: furled jib, sail cover, dock lines, fenders),
	 *  shown instead of the sails, mast and running rig while bSailsStowed. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StowedDress;
	bool bBowAnchor = false;
	bool bGuestPier = false;
	double StayUntil = -1.;
	FPassageTank Tank;
	bool bPassageFuel = false;
	void MarinaStay();
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> GuestLines;
	void DrawGuestLines();
	bool bSailsStowed = false;
	/** Cast off from her slip: furled until she is clear (DockHoist.h, Dec 17 2026: hoisted with the lines, a following wind pinned her). */
	Sailing::FHoistAfterCastOff HoistAfterCastOff;
	bool bStowedShown = false;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TravelerCar;
	// Sunfish deck gear: TravelerCar is the kit's snap hook on the bridle (its bite this far above its eye), not a car.
	bool bTravelerHook = false;
	static constexpr float TravelerHookBiteCm = 5.35f;
	/** The Veyrholm 69's modelled mainsheet blocks (boom swivel and car), set by HR69Rig::FTackle each frame. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ClosedTransom;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WiperParts;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WipeHistory;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Windscreen;
	HR69Wipers::FDrive Wipers;
	double WiperDemoTime = -1.;
	void UpdateWipers(float DeltaSeconds);

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PlatformParts;
	double PlatformPhase = 0.;
	void UpdatePlatform(float DeltaSeconds);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> UpperSheetBlock;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LowerSheetBlock;
	/** The mast's bending materials: the spar's slot (and on the Veyrholm 69 every slot: terminals and isolators bend too). */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> MastMaterials;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RigLines;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Drips;   // rain deck: falling drips (M_Spray quads)
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BowWave;   // spray hull: the bow wave's curl (world space)
	TArray<FVector4> BowLip;                                             // bow wave 2: its lip (GetBowLip)
	TArray<float> BowLipSide;                                            // the bow crash kit: each lip point's side (GetBowLipSide)
	FVector JibClewCm = FVector::ZeroVector;  // body frame, from the jib mesh
	/** Feedback #25: the spinnaker's pole, corners and gear as last drawn (SpinnakerRigCm; bValid only while a poled spinnaker is up). */
	FSpinnakerRig SpinRig;
	/** The side the rig is drawn on, how long the physics has had the sail on the other, and the apparent wind it is squared to. */
	int32 SpinDrawSide = 1;
	float SpinSideHeldFor = 0.f;
	double SpinAwaDrawn = 0.0;
	// Graphics G8: where the crew's hands hold the tiller extension, the mainsheet and the jib sheet (boat frame, cm), set
	// by UpdateCrewFigures for the rig lines; the mainsheet's block on the car from the last UpdateModelRig.
	TOptional<FVector> HelmGripCm, MainGripCm, JibGripCm;
	// docs/j22-tack-prototype/: the opt-in tack (-SailingTackPrototype) and the jib tails it puts in the trimmer's hands.
	FJ22Tack CrewTack;
	FVector TackTail[2] = { FVector::ZeroVector, FVector::ZeroVector };
public:
	/** #612 follow-up: the tiller extension's hinge and free end as last drawn (boat frame, cm), unset with none. */
	TOptional<FVector> GetTillerExtensionTipCm() const { return TillerExtensionTipCm; }
	TOptional<FVector> GetTillerExtensionHingeCm() const { return TillerExtensionHingeCm; }
	bool IsCrewShownNow() const { return bCrewShownApplied; }
private:
	// Graphics G8: the crew's grooms with their coarsest card LOD: past that the MetaHuman's hair LODs are helmet meshes
	// this build doesn't have, so a sailor 10 m off went bald (game-05). Held on the cards beyond a few metres.
	TArray<TPair<TWeakObjectPtr<class UGroomComponent>, int32>> CrewGrooms;
	void UpdateCrewGroomLOD();
	// Crew LOD (docs/crew-lod): the player's crew skinned parts (no faces), held at LOD1 on High past 1.5 m.
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> CrewLodParts;
	FVector MainsheetCarCm = FVector::ZeroVector;
	bool TillerEndCm(FVector& Out) const;
	/** The tiller extension stowed, nobody holding it (Settings > Show crew off, the cockpit view, or no hand on it). A model
	 *  that bakes its own stowed extension (BakesStowedExtension: the hero J/22, the Sunfish) draws it: the live line
	 *  collapses to a point inside the tiller's end (kept drawn: the rig mesh has a fixed vertex count). Elsewhere it lies
	 *  85 cm back along the tiller from its end toward the rudder head. Boat frame, cm. */
	void StowedExtensionCm(const FVector& End, FVector& OutHinge, FVector& OutTip) const;
	bool BakesStowedExtension() const;
public:
	/** #618: the model's own stowed extension part (null if none) and whether it shows now. */
	const UStaticMeshComponent* GetModelTillerExt() const { return ModelTillerExt; }
	/** J-Class 14: the wheel part (null without one), its shaft's axis (boat frame) and its rim's radius. */
	const UStaticMeshComponent* GetModelWheel() const { return ModelWheel; }
	FVector GetWheelAxis() const { return WheelAxis; }
	float GetWheelRimRadiusCm() const { return WheelRimRadiusCm; }
	/** The wheel's turn (rad about WheelAxis, forward, where a positive turn takes its top to port) for a rudder angle (rad,
	 *  positive bow to starboard): WheelTurnsHardOver turns from amidships to hard over (her worm gear: our estimate,
	 *  1.5 turns, 3 lock to lock; 5 s hard over in the physics is 108 deg/s at the rim's hands), the top to starboard as the
	 *  bow goes to starboard (deck_bluebonnet.json steering note). */
	static constexpr double WheelTurnsHardOver = 1.5;
	static double WheelTurnFor(double RudderAngle, double MaxRudderAngleDeg)
	{
		return MaxRudderAngleDeg > 0.0 ? -RudderAngle / FMath::DegreesToRadians(MaxRudderAngleDeg) * WheelTurnsHardOver * 2.0 * UE_DOUBLE_PI : 0.0;
	}
	/** Catalina 22 rebuild (docs/c22-13): how far (rad, positive foot aft and up) a swing keel is turned from down at this
	 *  Board, seen from its pin (PinX, PinZ: body frame, m): the turn of its iron's centroid (FFoilDef::SwingAt's MassX/MassZ),
	 *  a fixed point of the plate, unlike its lowest point. 0 for a foil without a swing table. */
	static double KeelSwingTurn(const Sailing::FFoilDef& Foil, double Board, double PinX, double PinZ)
	{
		if (Foil.Swing.size() < 2) return 0.0;
		const Sailing::FFoilDef::FSwingPoint Down = Foil.SwingAt(1.0);
		const Sailing::FFoilDef::FSwingPoint Now = Foil.SwingAt(FMath::Clamp(Board, 0.0, 1.0));
		auto Aft = [PinX, PinZ](double X, double Z) { return FMath::Atan2(PinX - X, PinZ - Z); };   // 0 straight down, + aft
		return FMath::Atan2(FMath::Sin(Aft(Now.MassX, Now.MassZ) - Aft(Down.MassX, Down.MassZ)), FMath::Cos(Aft(Now.MassX, Now.MassZ) - Aft(Down.MassX, Down.MassZ)));
	}
	/** A kick-up rudder's blade turn (rad, foot aft and up) for the physics' Kick (FBoatTelemetry::RudderKick, 0 down, 1 up). */
	static double BladeKickTurn(const Sailing::FFoilDef& Foil, double Kick) { return FMath::Clamp(Kick, 0.0, 1.0) * Foil.KickUpAngle; }
	/** Hobie 16 rebuild (docs/hobie16-11): where a tiller crossbar joining two rudders' arms lies (boat frame, cm) and how far it
	 *  is turned (yaw, deg) with the rudders at RudderAngle (rad, the pivots' yaw -RudderAngle). PortPivot, StbdPivot: the
	 *  rudders' stocks; Arm: the port arm's end in its rudder's frame (the starboard arm is its mirror, y negated); RestCm: the
	 *  bar's origin at rest. The bar is carried with the middle of the two ends and turned as the line between them turns;
	 *  her arms toe in, so the ends' spacing changes a little and each end is off by half that (under 1 cm at 30 deg). */
	static void TillerBarPose(const FVector& BarPortPivot, const FVector& BarStbdPivot, const FVector& BarArm, const FVector& BarRestCm, double BarRudderAngle, FVector& OutBarCm, double& OutBarYawDeg)
	{
		// (Every local has a Bar prefix: this header is in every unity file, and MSVC's C4459 fails a local that shares a
		// name with any file-scope one, as PowerVesselActor.cpp's Port.)
		const FVector BarMirrorArm(BarArm.X, -BarArm.Y, BarArm.Z);
		const FRotator BarTurn(0.0, -FMath::RadiansToDegrees(BarRudderAngle), 0.0);
		const FVector BarPortRest = BarPortPivot + BarArm;
		const FVector BarStbdRest = BarStbdPivot + BarMirrorArm;
		const FVector BarPortNow = BarPortPivot + BarTurn.RotateVector(BarArm);
		const FVector BarStbdNow = BarStbdPivot + BarTurn.RotateVector(BarMirrorArm);
		const FVector BarAcrossRest = BarStbdRest - BarPortRest;
		const FVector BarAcrossNow = BarStbdNow - BarPortNow;
		OutBarYawDeg = FMath::RadiansToDegrees(FMath::Atan2(BarAcrossNow.Y, BarAcrossNow.X) - FMath::Atan2(BarAcrossRest.Y, BarAcrossRest.X));
		OutBarCm = 0.5 * (BarPortNow + BarStbdNow) + FRotator(0.0, OutBarYawDeg, 0.0).RotateVector(BarRestCm - 0.5 * (BarPortRest + BarStbdRest));
	}
	/** #620 follow-up: where the helm's hand holds the tiller extension (boat frame, cm), unset when no shown helm holds it. */
	TOptional<FVector> GetHelmGripCm() const { return HelmGripCm; }
	bool IsModelTillerExtShown() const;
private:
	TOptional<FVector> TillerExtensionHingeCm, TillerExtensionTipCm;   // the extension as last drawn (boat frame, cm; tests)
	float MastBendCm = 0.f;
	float MastBendHeightCm = 800.f;
	double WetLineZ = -1e9;   // world cm: the highest recent water at the hull, drying back down
	float DeckWetness = 0.f;
	float PuddleLevel = 0.f;    // rain deck: 0..1, how full the deck's low spots are (fills with rain, drains and dries)
	struct FDrip { FVector P, V; float KillZ, Seed; float Size = 0.015f; };   // (Size: deck runoff's drops are bigger)
	TArray<FDrip> DripList;
	float DripClock = 0.f;
	float RunoffClock = 0.f;   // deck runoff (DeckRunoff.h): drops owed off the lee rail and the transom
	float SprayWetness = 0.f;   // spray hull: 0..1, the topsides wetted by the bow wave and slams, drying in about 40 s
	/** Storm look 2 (docs/storm-look/green-water/): the sheet of water streaming over the deck after a sea comes aboard
	 *  (0..1, draining in a couple of seconds; MPC_Boat Wash) and which rail it came over (-1 port, +1 starboard, 0 the bow). */
	float WashLevel = 0.f;
	float WashSide = 0.f;
	FVector LastBowM = FVector::ZeroVector;
	bool bHasLastBow = false;
	Sailing::FSlamTrail SlamTrails[4];   // bow split (BowSplit.h): each hull's slam pulse over the last 1.6 s, read aft along her side
	bool bRigLinesBuilt = false;
	/** Rig lines: each section's lines as last uploaded (A, B and the mid-span sag per line, boat frame cm). */
	TArray<FVector> RigLineKeys[3];
	/** Each rig line section's layout as last built: per line, its look and ring count. A tack reorders the jib sheets'
	 *  lines (the working side has fewer), so the colours and triangles, sent only at a build, are built again. */
	TArray<uint32> RigLineLayout[3];
	/** docs/traffic-rig-rate/ (TrafficRigRate.h): an AI boat's or the ghost's rig lines, sails and telltales are rebuilt at a
	 *  rate that falls with distance. When they were last rebuilt (VisualTime; -1 never), the seconds since, the sails' sides
	 *  and set as last built (a change rebuilds at once) and whether she was on screen last frame. */
	double RigVisualBuiltAt = -1.0;
	float RigVisualPending = 0.f;
	int32 RigVisualKey = 0;
	bool bRigVisualOnScreen = false;
	double StatusUntil = 0.0;
	bool bDemoTacks = true;
	bool bMenuOpen = false;
	bool bControlsCard = false;
	int32 MenuIndex = 0;
	double PrevMainSheet = 0.0, PrevJibSheet = 0.0;
	Sailing::FAutopilot DemoPilot;
	double DemoFirstSign = 1.0;
	/** docs/demo-shoal-guard/ (sailing-feedback #31): the wind angle the demo sails on its own (the tack schedule's, or
	 *  -SailingHoldTWA's), and its lookout, which bears away from shallows and shores ahead (-SailingNoDemoGuard: without). */
	double DemoBaseTwa = 45.0;
	Sailing::FDemoShoalGuard DemoGuard;
	bool bDemoGuard = false;
	int32 DemoGuardLogged = 0;
	/** The demo's way out when she is stuck (aground, on a bank, or without way for long): seconds so far, and how often. */
	double DemoStuckFor = 0.0;
	int32 DemoRestarts = 0;
	/** docs/demo-irons/: the demo crew's way out of irons (stepped in the physics job) and how often they needed it. */
	Sailing::FDemoIrons DemoIrons;
	int32 DemoIronsRecoveries = 0;
	bool bDemoIronsLogged = false;
	/** docs/frigate-gripe/ (sailing-feedback #39): a square-rigger's demo crew brail the spanker and clew up the mizzen while
	 *  she gripes (under all plain sail in a gusty breeze she came up until aback and made sternway); counted in the log. */
	Sailing::FShipGripeEase DemoGripe;
	int32 DemoGripeLogged = 0;
	double DemoGripeTime = -1.0;
	bool bDemoSailPlanSet = false;   // the demo has chosen a square-rigger's sail plan for the wind (Sailing::DemoShipSailPlan)
	// Easy mode's gate runs: -SailingCrudeTackAt=<s> in a demo puts the tiller hard over for 4 s at that sim time, then
	// lets it go (a beginner's tack, as SailingSim.Physics.EasyMode sails it); the run's max heel goes to bench.json.
	double CrudeTackAt = -1.0;
	int32 CrudeTackSign = 0;
	double RunMaxHeelDeg = 0.0;
	Sailing::FWindField FallbackWind;
	bool bRecordRigLines = false;
	TArray<FSailObstacle> SailObstacles; // rig clearance: the wires the sails keep clear of (UpdateModelRig)
	TArray<FSailObstacle> JibSailObstacles; // the jib's, where it sheets inside the shrouds: without them (UpdateModelRig)
	bool bJibInsideShrouds = false;
	TArray<FRigLineSample> RigLineSamples;
	/** The classic lay's sideways step: the direction (her frame) each line last stepped round a sailor (one side kept through a tack). */
	TMap<FString, FVector> ClassicSideKept;
	double WaterSurfaceZ = 0.0; // cm
	FVector StartLocation = FVector::ZeroVector;   // the map frame, cm (SailingFrame::ToMapCm)
	/** World streaming, measuring: -SailingRun slides the world under the player's boat (UpdateRun). */
	void UpdateRun(float DeltaSeconds);
	bool bRunning = false;
	double RunTravelled = 0.0;
	double RunSign = 1.0;
	float StartYaw = 0.f;

	/** Held axis values from the input system, applied each frame as rates. */
	TMap<FName, float> HeldAxes;
	float KeyboardTiller = 0.f;
	double LastManualTrimTime = -100.0;
	double LastManualHikeTime = -100.0; // the player's own hike key: the crew's reflex leaves the hike alone this long after it
	float CameraYaw = 0.f;
	float CameraPitch = -14.f;
	float CameraDistance = 1600.f;
	/** Camera views (docs/camera-views/): which chase rig the arm has, its numbers for this boat, and when the player last
	 *  turned it (platform seconds: the yaw's lag waits for the look, and the view eases back behind her after it). */
	ChaseCamera::ERig ChaseRigKind = ChaseCamera::ERig::Chase;
	ChaseCamera::FRig ChaseRig;
	double LastLookSeconds = -1e9;
	bool bStartInHelm = false;
	/** The rig for this boat on the arm: pivot height, socket, distance (bResetDistance) and pitch (bResetPitch). */
	void ApplyChaseRig(bool bResetDistance, bool bResetPitch);
	void ApplyChaseRotation();
	/** The socket's push for the arm's length now (the rig keeps the boat's place on screen through zoom). */
	void UpdateChaseSocket();
	/** Each frame: the yaw's lag while nobody looks, and the ease back behind her (Settings > Camera returns behind). */
	void UpdateChaseFollow(float DeltaSeconds);
	/** #498: the chase view's lift over the shore and docks (cm), eased toward ShoreFloorM so it doesn't pop. */
	float CameraShoreLiftCm = 0.f;
	/**
	 * The chase camera follows with lag, so a boat put somewhere new (a reset, the launch spot found after the first frame)
	 * would fly the camera across the lake to her (Bean, Nov 15 2026: the title's fly to the anchored boat). SnapChaseCamera
	 * turns the lag off until the arm has updated at her new place (two frames), then back to bChaseCameraLag.
	 */
	void SnapChaseCamera();
	/** Beyond this jump (cm) in one ApplyStateToTransform the boat was put there, not sailed there: the camera snaps. */
	static constexpr double ChaseSnapJumpCm = 5000.0;
	/** Beyond this move (m) in her last step she was put somewhere, not sailed: drawn where she is, not between (#26). */
	static constexpr double kDrawBetweenStepsMaxM = 2.0;
	/** ... or this turn (rad, 30 deg) in one step: set over by hand (a knockdown, a capsize righted in place). */
	static constexpr double kDrawBetweenStepsMaxTurnRad = 0.5235987755982988;
	bool bChaseCameraLag = true;   // off for -SailingCamTarget stills
	bool bChaseSnapPending = false;
	uint64 ChaseSnapFrame = 0;
	/**
	 * docs/camera-cut/: the view jumps (a reset, Helm/Chase/Overview, a mounted camera, a snap after a teleport) are camera
	 * cuts. MarkCameraCut flags this frame and the next on the player camera manager (SetGameCameraCutThisFrame): the
	 * renderer then draws that frame without motion blur and without TSR/TAA history, instead of smearing and ghosting
	 * the old view into the new one. Two frames because the chase arm and the boat's move can land a frame after the call.
	 * Your boat only (an AI boat's teleport is no cut of your view); -SailingClassicCameraCut turns it off to compare.
	 * A reset flags three: on the Mac (p948b) the third frame after ResetBoat was still streaked with blur in both builds,
	 * a second, smaller move of the view landing a frame later.
	 */
	void MarkCameraCut(int32 Frames = 2);
	void ApplyCameraCut();
	uint64 CameraCutUntilFrame = 0;
	int32 CameraCutsMarked = 0;
	float VisualTime = 0.f;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ShapeMaterial;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> MainSail;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> JibSail;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SpinSail;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BoatParts;     // everything rebuilt with the boat
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> RudderPivots;  // one per rudder
	TArray<FVector> RudderAxes;   // each rudder's stock axis in the boat frame (up, unless the hull's RudderAxis socket rakes it)
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BoomPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> MastheadFly;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FlyBoxes;     // the stand-in fly (hidden under the kit's)
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FlyKitMount;         // the kit fly's socket and stalk, when the mast lacks one
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FlyKitVane;          // the kit fly's vane, turned with MastheadFly
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CompassMount;        // the kit's bulkhead compass (your hero J/22)
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CompassCard;         // its card, held level and north
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> JibHanks;    // piston hanks up the jib's luff
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> JibHeadShackle;      // the jib halyard's snap shackle
	UPROPERTY(Transient) TArray<TObjectPtr<class USkeletalMeshComponent>> Crew;
	/** Ultra audit item 7: the polos' instances whose loose cloth moves with the wind and the boat (WindWS, AccelWS). */
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> CrewClothMids;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> JibTelltales;  // windward/leeward pairs at three heights
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LeechTelltales; // main leech, three heights

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> SoundComponent;
	UPROPERTY(Transient) TObjectPtr<USailingSynthWave> Synth;
	SailingSound::FRoarCaptions RoarCaptions;
	/** Visual V7: recorded samples that replace synth voices (one looping component per ESailingCue found). */
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> SampleCues;
	void StartSampleLayer();
	// Graphics G7: the sample pack's loops (each one band of a cue's crossfade) and one-shots.
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> PackLoopComps;
	TArray<int32> PackLoopDefs;   // index into SailingSound::PackLoops()
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PackShotSounds;
	TArray<uint8> PackShotKinds;  // SailingSound::EPackShot per sound
	double NextHalyardShot = 0.0, NextDockShot = 0.0, NextWinchClick = 0.0, LuffHighAt = -100.0;
	float PrevTrimRate = 0.f;
	float WindPitch = 1.f, WindPitchSet = 1.f;   // feedback #19: the wind loops' pitch this frame (WindBuffet), and as last sent
	double LastGrindM = 0.0, LastGrindTime = -100.0;   // feedback #18: the player's grinding at the jib station
	/** Feedback #18: whether the player's own hand is on a sheet this frame (the winch clicks only then). Once a frame. */
	bool IsPlayerTrimming();
	void UpdatePackSound(const struct FSailingSoundParams& P, float Aws, const float* CueLevels);
	/** Plays one of the pack's one-shots at a place on the boat (cm in BoatRoot's frame): the halyard at the mast, the
	 *  winch in the cockpit, the fender at her side. */
	void PlayPackShot(uint8 Kind, float Volume, const FVector& AtCm);
	// Slice sound pass: placed sounds around the player. Thunder plays from the strike's direction, the wind in the
	// rigging leans to the windward ear; the one-shots spawn at their boat part with OnBoardAttenuation.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ThunderAt;
	UPROPERTY(Transient) TObjectPtr<class USailingWorldSynth> ThunderVoice;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> WindAt;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> OnBoardAttenuation;
	UPROPERTY(Transient) TObjectPtr<class USailingSoundscape> Soundscape;   // the shore's birds, insects and frogs
	void StartPlacedSounds();
	void UpdatePlacedSounds(float ThunderLevel, float Crack, FVector2D StrikeDir);
	UPROPERTY(Transient) TObjectPtr<AWaterSurface> Water;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> PhotoContext;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInputAction>> Actions;

	// docs/frame-pacing/: this boat's own name on her tick's trace events ("Sailing_PawnTick SailboatPawn_3 J22 (AI)"), made
	// only while the CPU trace channel is on and again when her class or role changes; null when not tracing.
	const TCHAR* TraceTickName(bool bAfterPhysics);
	FString TraceTickLabel, TraceAfterLabel;
	const char* TraceLabelBoat = nullptr;
	int32 TraceLabelRole = -1;

public:
	// Perf 1: the physics task and its join tick (last, so the task is joined before the boat it steps is destroyed).
	FBoatPhysicsTask PhysicsTask;
	FBoatPhysicsJoinTick PhysicsJoinTick;
};
