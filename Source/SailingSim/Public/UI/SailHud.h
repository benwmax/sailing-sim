#pragma once

#include "CoreMinimal.h"
#include "UI/CoachQueue.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class APlayerController;
class ASailboatPawn;
class USailingSettings;
namespace Sailing { class FScriptedScene; struct FBoatTelemetry; struct FBoatConfig; struct FSailStripState; struct FEasyAssists; }
enum class ETelltaleState : uint8;

/**
 * Graphics G4: the in-game HUD (ui-spec.md 5.8) in Slate, replacing the canvas instruments: the environment strip,
 * compass tape and heading, learning tip card, drill panel, toast line, sail trim panel, instrument cluster (speed,
 * apparent wind dial, depth), minimap and key hints. Dials, tape and map are painted every frame; text refreshes at
 * 10 Hz (a real instrument's damping, and no text rebuilt each frame). H cycles Full, Minimal and Off (Bean's UI Helpful,
 * UI Natural and UI Off: the trim panel follows them, docs/trim-panel/).
 * Layout (docs/hud-layout/, Bean Nov 15 2026): minimap top right above the drill, race and navigation panels; speed,
 * apparent wind and depth bottom left; the bottom centre left clear for the boat; messages (the captain's call, toasts,
 * rules points, signals heard, sound captions) on solid cards centre right, left of the right-hand panels when they show.
 */
class SAILINGSIM_API SSailHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSailHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
	/** 0 full, 1 minimal (cluster, compass, drill panel, toasts), 2 off (toasts only). */
	static int32 Mode;
	/** The night palette (docs/ui-overhaul/, Phase 6): a HUD colour as it is drawn after dark. Red takes the colour's
	 *  brightness, then (bTint) green and blue are cut; Amount 0 is the day colour. Text inside the HUD's tinted panel
	 *  passes bTint false (the panel's tint does the cut). */
	static FLinearColor NightColor(const FLinearColor& C, float Amount, bool bTint = true);
	/** How far the palette is in for the environment's night amount (0 day .. 1 dark), in 1/16 steps; 0 when the player
	 *  turned it off (Settings > Display > Night colours). */
	static float NightHudAmount(float NightAmount, bool bEnabled);
	static constexpr float NightTintGreen = 0.2f;
	static constexpr float NightTintBlue = 0.14f;
	/** #596: the learning tip card stays down while a scripted scene runs (the first job's instructor is the coach there;
	 *  the two had talked at once with different instructions), and through a finished scene's handover to its lesson
	 *  (bHandoverPending: the instructor's last line is still up). */
	static bool TipsMutedByScene(const Sailing::FScriptedScene* Scene, bool bHandoverPending = false);
	/** HUD coaching slice 1 (docs/hud-coaching/, Bean Dec 2 2026): the lesson panel folds to its current step ("LEAVE THE
	 *  DOCK · 2 of 4" and the step) except for LessonOpenSeconds after the lesson starts or a step changes (OpenUntil, on
	 *  the boat's clock), and only in UI Helpful (HudMode 0). */
	static bool LessonFolded(int32 HudMode, double SimNow, double OpenUntil);
	static constexpr double LessonOpenSeconds = 8.0;
	/** A moment's status line (contact, the boat's own messages) shows this long; a danger's (aground, capsized,
	 *  shallow) stays while the danger lasts. */
	static constexpr double ToastSeconds = 3.6;
	/** #602: where a map point (north, east m) falls on the minimap (north up, the boat at the centre, SpanM across the
	 *  drawn square of Size px at Origin). One beyond the square's edge is pulled in onto it (bClamped), so its direction
	 *  still shows. */
	static FVector2f MiniMapPoint(const FVector2D& BoatMap, const FVector2D& TargetMap, double SpanM, const FVector2f& Origin, const FVector2f& Size, bool& bClamped);
	/** #602 polish: an edge-clamped dot moved along its edge out of the Keep boxes (the N label, the wind arrow), Radius clear. */
	static FVector2f MiniMapClearOf(const FVector2f& Q, float Radius, TArrayView<const FBox2f> Keep, const FVector2f& Origin, const FVector2f& Size);
	/** The chart minimap's scale bar: the longest round length in nautical miles that fits in 40% of the map's width
	 *  (WidthPx across SpanM); its label, and its length in px. */
	static FString MiniMapScaleBar(double SpanM, float WidthPx, float& OutBarPx);

	static constexpr double ClearanceAlarmM = 0.6096;
	static FString ClearanceWarning(double UnderKeelM, const USailingSettings& Units);

	/** The sail trim panel's plain line in UI Helpful (Bean, Nov 15 2026, docs/trim-panel/): the coach's tips
	 *  (SailingCollectBoatTips) in one headline and a short what-to-do, the most urgent first, so the panel never says all
	 *  is well beside a tip that says otherwise. bGood when all is well; bNeutral at the dock. bHoldNoGo: the tips'
	 *  start hold on the no-go cue (SailingNoGoTipHoldSeconds). */
	enum class ETrimAction : uint8 { None, MainIn, MainOut, JibIn, JibOut };
	struct FTrimVerdict
	{
		const TCHAR* Head = TEXT("");
		const TCHAR* Say = TEXT("");
		bool bGood = false;
		bool bNeutral = false;
		ETrimAction Action = ETrimAction::None;
		FString Prompt;
	};
	static FTrimVerdict TrimVerdict(const Sailing::FBoatTelemetry& T, const Sailing::FBoatConfig& Cfg, const Sailing::FEasyAssists& Easy,
		bool bTiedUp, bool bHoldNoGo = false);
	/** Which of a sail's NumStrips strips a telltale HeightFraction up it reads (the 3D ribbons' mapping). */
	static int32 TrimStripAt(float HeightFraction, int32 NumStrips);
	/** The panel's yarns: the luff's near (windward) and far (leeward) yarns and the leech ribbons. */
	enum class ETrimYarn : uint8 { LuffWindward, LuffLeeward, Leech };
	/** What the panel's yarn on one third of a sail shows (Band 0 the bottom third, 2 the top): the 3D ribbons' rules
	 *  (JibTelltaleState, LeechTelltaleState) on every strip in that third, the worst of them, so any call the verdict
	 *  makes from two strips shows on at least one yarn. A third with no strip of its own reads the strip at its middle. */
	static ETelltaleState TrimYarnState(const Sailing::FSailStripState* Strips, int32 NumStrips, int32 Band, ETrimYarn Yarn);
	/** The learning tip card keeps a tip at least this long unless a warning replaces it; the trim panel's headline holds a
	 *  warning as long, so the two change together and a strip flickering on the edge doesn't blink either. */
	static constexpr double TipHoldSeconds = 6.0;
	/** The same headline's line changes no faster than this. */
	static constexpr double TrimSayHoldSeconds = 1.5;
	/** What the trim panel shows now (TrimVerdict held): a warning or a change at the dock shows at once; a warning stays
	 *  until it has been up TipHoldSeconds (the tip card's rule). */
	struct FTrimVerdictHold
	{
		FTrimVerdict Shown;
		double ShownAt = -1.0e9;
		double SayAt = -1.0e9;
	};
	static FTrimVerdict HoldTrimVerdict(FTrimVerdictHold& Hold, const FTrimVerdict& Fresh, double Now);

	ASailboatPawn* Pawn() const;
	/** The right-hand column's width (minimap, drill, race and navigation panels) and the gap the messages keep from it. */
	static constexpr float RightColumnWidth = 365.f;
	static constexpr float MessageGap = 20.f;
	static constexpr float MiniMapWidth = 210.f;
	/** The heading tape's least width before the top centre gives up being centred on the screen. */
	static constexpr float TopCentreMinWidth = 300.f;
	/** The top centre's padding (heading tape, points chip): centred on the screen while TopCentreMinWidth fits between
	 *  the left column (LeftWidth) and the minimap, else centred in the gap between them. */
	static FMargin TopCentreMargin(float LayoutWidth, float LeftWidth);
	/** The top centre's width now (the tape and the points chip are held to it, so the chip wraps in the gap). */
	float TopCentreRoom() const;
	/** The centre-right message stack's widest card: no wider than MessageMaxWidth, and kept right of the screen's centre
	 *  (the boat) where the screen allows, never narrower than MessageMinWidth. LayoutWidth is the HUD's own width (after
	 *  Settings > HUD size). */
	static constexpr float MessageMaxWidth = 460.f;
	static constexpr float MessageMinWidth = 300.f;
	static float MessageWidthFor(float LayoutWidth, bool bRightPanels);

private:
	void Refresh();
	void RefreshTraffic(const ASailboatPawn& P, const class ASailingGameMode& GM);
	void RefreshScene(const ASailboatPawn& P, const class ASailingGameMode& GM);
	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<class ASailingEnvironment> Environment;
	double NextRefresh = 0.0;
	/** Whether the right-hand column shows a panel under the minimap (the messages then sit left of it). */
	bool RightPanelsShown() const;
	/** The HUD's width in its own units (Settings > HUD size applied), from the last tick. */
	float LayoutWidth = 1920.f;
	// Text refreshed at 10 Hz.
	FText WindText, DetailsHint, DetailsText, HeadingText, SpeedText, SpeedSub, DepthText, AwaText, AwsText,
		PointText, SpeedUnitText, DepthUnitText, TipTitle, TipBody, ToastText, DrillTitle, DrillFooter, HintsText;
	FLinearColor ToastColor = FLinearColor::White;
	bool bShallow = false, bTidal = false, bTip = false, bDrill = false, bToast = false;
	// Prologue step 1: the captain's call (FScriptedScene's caption) and the keys that answer it.
	bool bCaptain = false;
	FText CaptainWho = FText::FromString(TEXT("Captain")); // #402: who speaks: "Instructor" in the first job (its calls are instructor.*)
	FText CaptainText, CaptainHint, CaptainStation; // step 2: the station the player is at ("You: jib trimmer")
	double ToastSince = 0.0;
	FString LastToast;
	/** The tip card's one message queue (docs/hud-coaching/) and the learning coach's last pick it has taken. */
	SailCoach::FQueue TipQueue;
	uint32 TipPickSerial = 0;
	FLinearColor TipBarColor = FLinearColor::White;
	/** Slice 2's card: the level in words, the why (shown while the Why key has it open) and the key hint. */
	FText TipEyebrow, TipWhy, TipHint;
	bool bTipWhy = false;
	int32 SeenLastTipPresses = 0;
	bool bWhyWasOpen = false;
	TSharedPtr<class SBox> TipCard;
	/** The lesson panel's fold: the drill and step it last saw, and until when (boat's clock) it stays open. */
	FString LessonKey;
	double LessonOpenUntil = -1.0;
	bool bDrillFolded = false;
	/** The sail trim panel's headline, judged in Refresh beside the tip card (HoldTrimVerdict). */
	FTrimVerdictHold TrimHold;
	FTrimVerdict TrimShown;
	/** A square-rigged ship (the frigate) has no jib or main to trim by telltales: the trim panel is hidden on her. */
	bool bNoTrimPanel = false;
	TArray<TTuple<FString, int32, FString>> DrillSteps;   // text, 0 upcoming 1 current 2 done, coach line
	TSharedPtr<class SVerticalBox> DrillList;
	// The right-hand column's panels (drill, race, navigation) and the room they have between the minimap and the sail trim
	// panel. When they need more than that room they shed whole lines, one fit level at a time (RightFit, 0 = everything):
	// Drop score, shrink the map, fold lesson steps and remove secondary panels. Keep the active step and race guidance.
	float MapExtent() const { return Mode != 0 || Fit(6) ? 0.f : Fit(2) ? 140.f : MiniMapWidth; }
	TSharedPtr<class SBox> RightPanels, RightPanelsRoom;
	static constexpr int32 RightFitMax = 7;
	int32 RightFit = 0;
	float RightFitHeights[RightFitMax] = {};
	uint32 RightFitKey = 0;
	double RightFitHold = 0.0;
	bool Fit(int32 Level) const { return RightFit >= Level; }
	// The left-hand column's cards (strip, tip, rules callout) and their room above the instruments: bCompactLeft drops the
	// explainer lines (the callout's reason, the tip card's footer) until the room holds FullLeftHeight again.
	TSharedPtr<class SBox> LeftPanels, LeftPanelsRoom;
	bool bCompactLeft = false;
	bool bDetails = false;
	float TopLeftWidth = 487.f;   // the left column's width last frame (TopCentreMargin)
	float FullLeftHeight = 0.f;
	TSharedPtr<struct FSlateBrush> MapBrush;
	// Traffic (the rules coach's callout and the signals heard), the race and the coast's navigation panel.
	bool bCoach = false, bSignals = false, bRace = false, bNav = false, bCoast = false;
	// Sound captions (USoundCaptions), refreshed with the rest at 10 Hz.
	bool bCaptions = false;
	FText CaptionsText;
	// The latest rules judgment as its own points card ("+20", what it was for), kept 8 s.
	bool bPoints = false;
	FText PointsValue, PointsText;
	FLinearColor PointsColor = FLinearColor::White;
	FText CoachWho, CoachRole, CoachReason, CoachAction, CoachCpa, SignalsText, ScoreText, RaceHead, RaceTask, RaceLine, RaceResults, NavText, NextText;
	FLinearColor CoachRoleColor = FLinearColor::White, CoachCpaColor = FLinearColor::White, RaceHeadColor = FLinearColor::White, RaceTaskColor = FLinearColor::White,
		RaceLineColor = FLinearColor::White, ScoreColor = FLinearColor::White;
};
