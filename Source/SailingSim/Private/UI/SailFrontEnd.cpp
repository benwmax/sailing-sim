#include "UI/SailFrontEnd.h"
#include "Types/NavigationMetaData.h"
#include "SailInputDiagram.h"
#include "Widgets/Layout/SScaleBox.h"
#include "BenchRunner.h"
#include "SailingSim.h"
#include "UI/SailWidgets.h"
#include "UI/SailGraphicsRows.h"
#include "GalleryStage.h"
#include "UI/SailCatalog.h"
#include "UI/SailHud.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Console.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "SailboatPawn.h"
#include "BoatModel.h"
#include "SailingHUD.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "SailingBindings.h"
#include "Drills.h"
#include "Learning.h"
#include "Handbook.h"
#include "Career.h"
#include "Logbook.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "SailSave.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Fonts/FontMeasure.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Feedback.h"
#include "CrashReports.h"
#include "UnrealClient.h"
#include "RHI.h"
#include "Misc/App.h"

namespace SailFrontEndImpl
{
	/** "Oct 18" (FDateTime::ToString has no month-name format: %b printed the letter). */
	FString ShortDate(const FDateTime& T, bool bYear = false)
	{
		static const TCHAR* Months[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		const FString D = FString::Printf(TEXT("%s %d"), Months[FMath::Clamp(T.GetMonth(), 1, 12) - 1], T.GetDay());
		return bYear ? FString::Printf(TEXT("%s, %d"), *D, T.GetYear()) : D;
	}
	/** The Sky row's order (Rain sits after Overcast; ESailSky appends it last so saves and int uses keep their meaning). */
	const TArray<ESailSky> SkyRowOrder = { ESailSky::Clear, ESailSky::Fair, ESailSky::Overcast, ESailSky::LightRain, ESailSky::SteadyRain, ESailSky::Rain, ESailSky::Storms, ESailSky::Fog };
	using namespace SailUI;
	using Prompt = TTuple<FString, FString, FString>;

	/** A texture as a Slate brush (kept alive with the brush). */
	TSharedPtr<FSlateBrush> TextureBrush(const FString& Path)
	{
		UTexture2D* Tex = SailUI::KeptTexture(Path);
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		if (Tex)
		{
			B->SetResourceObject(Tex);
			B->ImageSize = FVector2D(Tex->GetSizeX(), Tex->GetSizeY());
		}
		else
		{
			B->TintColor = FSlateColor(Raise);
		}
		return B;
	}

	/** The menus' backdrop: a left-to-right Ink gradient so text reads on any sky (5.1), or an even dim. */
	class SBackdrop : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBackdrop) {}
			SLATE_ATTRIBUTE(float, LeftAlpha)
			SLATE_ATTRIBUTE(float, RightAlpha)
			/** The showroom's look (the Boat screen): no left-heavy wash. */
			SLATE_ATTRIBUTE(bool, Showroom)
			/** A dip to dark over the whole screen (0..1): the boat swap's cover. */
			SLATE_ATTRIBUTE(float, Dip)
			/** The showroom's left fade ends here, a share of the width: the left panel's right edge. */
			SLATE_ATTRIBUTE(float, FadeEnd)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { L = A._LeftAlpha; R = A._RightAlpha; Showroom = A._Showroom; Dip = A._Dip; FadeEnd = A._FadeEnd; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(8, 8); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f S(G.GetLocalSize());
			if (Showroom.Get(false))
			{
				// Inputs/ui-showroom/brief.md section 2: soft vignettes top and bottom so the boat stays bright, and a light
				// fade behind the left column that ends at its right edge (Bean, Oct 27: never into the boat's side), 460 px
				// of 1440, with the width.
				auto Band = [&](FVector2f At, FVector2f Size, float A0, float A1, EOrientation O)
				{
					TArray<FSlateGradientStop> St;
					St.Add(FSlateGradientStop(FVector2f(0.f, 0.f), Ink.CopyWithNewOpacity(A0)));
					St.Add(FSlateGradientStop(O == Orient_Vertical ? FVector2f(Size.X, 0.f) : FVector2f(0.f, Size.Y), Ink.CopyWithNewOpacity(A1)));
					FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(At)), St, O);
				};
				Band(FVector2f(0.f, 0.f), FVector2f(S.X, S.Y * 0.16f), 0.55f, 0.f, Orient_Horizontal);
				Band(FVector2f(0.f, S.Y * 0.72f), FVector2f(S.X, S.Y * 0.28f), 0.f, 0.7f, Orient_Horizontal);
				Band(FVector2f(0.f, 0.f), FVector2f(S.X * FadeEnd.Get(460.f / 1440.f), S.Y), 0.45f, 0.f, Orient_Vertical);
			}
			else
			{
				TArray<FSlateGradientStop> Stops;
			Stops.Add(FSlateGradientStop(FVector2f(0.f, 0.f), Ink.CopyWithNewOpacity(L.Get(0.86f))));
			Stops.Add(FSlateGradientStop(FVector2f(G.GetLocalSize().X * 0.55f, 0.f), Ink.CopyWithNewOpacity(FMath::Lerp(L.Get(0.86f), R.Get(0.15f), 0.6f))));
			Stops.Add(FSlateGradientStop(FVector2f(G.GetLocalSize().X, 0.f), Ink.CopyWithNewOpacity(R.Get(0.15f))));
				FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(), Stops, Orient_Vertical);
			}
			if (const float D = Dip.Get(0.f); D > 0.f) FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(), Rounded(Ink, 0.f), ESlateDrawEffect::None, Ink.CopyWithNewOpacity(D));
			return Layer + 1;
		}
	private:
		TAttribute<float> L, R, Dip, FadeEnd;
		TAttribute<bool> Showroom;
	};

	/** A boat's silhouette for the cards (hull, rig and sails from its type), drawn rather than imported. */
	class SBoatIcon : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBoatIcon) : _Type(0) {}
			SLATE_ARGUMENT(int32, Type)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Type = A._Type; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(200, 84); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			const FVector2D S = G.GetLocalSize();
			const float Cx = S.X * 0.5f, Base = S.Y * 0.78f;
			// Per type: hull length, mast height and sail shape factors (relative), multihull flag.
			struct FShape { float Hull, Mast, Main, Jib; bool bMulti, bLateen, bCabin; };
			static const FShape Shapes[] = { { 0.62f, 0.62f, 0.32f, 0.22f, false, false, false }, { 0.42f, 0.42f, 0.36f, 0.f, false, true, false },
				{ 0.44f, 0.56f, 0.30f, 0.f, false, false, false }, { 0.58f, 0.55f, 0.28f, 0.22f, false, false, true }, { 0.70f, 0.70f, 0.30f, 0.28f, false, false, true },
				{ 0.52f, 0.62f, 0.30f, 0.16f, true, false, false }, { 0.70f, 0.70f, 0.30f, 0.24f, true, false, true }, { 0.80f, 0.68f, 0.30f, 0.26f, true, false, true },
				{ 0.84f, 0.80f, 0.30f, 0.26f, false, false, true }, { 0.88f, 0.88f, 0.30f, 0.26f, false, false, false } };   // the maxi; Bluebonnet, flush-decked
			const FShape& F = Shapes[FMath::Clamp(Type, 0, int32(UE_ARRAY_COUNT(Shapes)) - 1)];
			auto DrawLine = [&](TArray<FVector2f> P, const FLinearColor& C, float W)
			{
				FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C * Style.GetColorAndOpacityTint(), true, W);
			};
			auto Tri = [&](FVector2f A, FVector2f B, FVector2f C, const FLinearColor& Col)
			{
				// Filled by stacked lines (Slate has no polygon fill without a brush): dense horizontal hatching.
				const float Y0 = FMath::Min3(A.Y, B.Y, C.Y), Y1 = FMath::Max3(A.Y, B.Y, C.Y);
				for (float Y = Y0; Y <= Y1; Y += 1.f)
				{
					float Xs[3]; int32 N = 0;
					const FVector2f E[3][2] = { { A, B }, { B, C }, { C, A } };
					for (const auto& Ed : E)
					{
						const FVector2f P = Ed[0], Q = Ed[1];
						if ((Y >= FMath::Min(P.Y, Q.Y)) && (Y <= FMath::Max(P.Y, Q.Y)) && P.Y != Q.Y && N < 3) Xs[N++] = P.X + (Y - P.Y) / (Q.Y - P.Y) * (Q.X - P.X);
					}
					if (N >= 2) DrawLine({ FVector2f(FMath::Min(Xs[0], Xs[1]), Y), FVector2f(FMath::Max(Xs[0], Xs[1]), Y) }, Col, 1.2f);
				}
			};
			const float HL = S.X * F.Hull, MastH = S.Y * F.Mast, MastX = Cx + HL * 0.05f;
			const FLinearColor HullC = Hex(0x6E8798), SailC = Hex(0xEAF0F2), SailB = Hex(0xC9D3D8);
			// Hull (or hulls), a cabin, the waterline.
			Tri(FVector2f(Cx - HL * 0.5f, Base - 6.f), FVector2f(Cx + HL * 0.5f, Base - 6.f), FVector2f(Cx - HL * 0.42f, Base + 4.f), HullC);
			Tri(FVector2f(Cx + HL * 0.5f, Base - 6.f), FVector2f(Cx - HL * 0.42f, Base + 4.f), FVector2f(Cx + HL * 0.38f, Base + 4.f), HullC);
			if (F.bCabin) Tri(FVector2f(Cx - HL * 0.2f, Base - 6.f), FVector2f(Cx + HL * 0.1f, Base - 6.f), FVector2f(Cx - HL * 0.12f, Base - 13.f), HullC);
			DrawLine({ FVector2f(Cx - S.X * 0.46f, Base + 6.f), FVector2f(Cx + S.X * 0.46f, Base + 6.f) }, Hex(0x3C5F78), 2.f);
			if (F.bMulti) DrawLine({ FVector2f(Cx - HL * 0.45f, Base + 2.f), FVector2f(Cx + HL * 0.45f, Base + 2.f) }, HullC, 3.f);
			if (F.bLateen)
			{
				Tri(FVector2f(Cx - HL * 0.35f, Base - 10.f), FVector2f(Cx + HL * 0.40f, Base - MastH), FVector2f(Cx + HL * 0.42f, Base - 12.f), SailC);
				return Layer + 1;
			}
			DrawLine({ FVector2f(MastX, Base - 6.f), FVector2f(MastX, Base - MastH) }, Hex(0x9AA9B3), 1.5f);
			Tri(FVector2f(MastX - 2.f, Base - MastH + 2.f), FVector2f(MastX - 2.f, Base - 12.f), FVector2f(MastX - HL * F.Main * 1.4f, Base - 12.f), SailC);
			if (F.Jib > 0.f) Tri(FVector2f(MastX + 3.f, Base - MastH * 0.85f), FVector2f(MastX + 3.f, Base - 10.f), FVector2f(MastX + HL * F.Jib * 1.6f, Base - 10.f), SailB);
			return Layer + 1;
		}
	private:
		int32 Type = 0;
	};

	/** The wind dial (5.5): Left/Right turn it 5 degrees, the mouse sets it; shows where the wind comes from. */
	class SWindDial : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SWindDial) {}
			SLATE_ATTRIBUTE(float, Degrees)
			SLATE_EVENT(TDelegate<void(float)>, OnChanged)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Deg = A._Degrees; OnChanged = A._OnChanged; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260, 260); }
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			const FKey K = E.GetKey();
			const float D = Deg.Get(0.f);
			if (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left || K == EKeys::Gamepad_LeftStick_Left) { OnChanged.ExecuteIfBound(FMath::Fmod(D + 355.f, 360.f)); return FReply::Handled(); }
			if (K == EKeys::Right || K == EKeys::Gamepad_DPad_Right || K == EKeys::Gamepad_LeftStick_Right) { OnChanged.ExecuteIfBound(FMath::Fmod(D + 5.f, 360.f)); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override { bDrag = true; SetFrom(G, E); return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse); }
		virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override { if (bDrag) SetFrom(G, E); return bDrag ? FReply::Handled() : FReply::Unhandled(); }
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { bDrag = false; return FReply::Handled().ReleaseMouseCapture(); }
		virtual void OnMouseEnter(const FGeometry& G, const FPointerEvent& E) override { SLeafWidget::OnMouseEnter(G, E); if (SailUI::MouseIsActive()) SailUI::FocusByHover(SharedThis(this)); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			const FVector2D S = G.GetLocalSize();
			const FVector2f C(S.X * 0.5f, S.Y * 0.5f);
			const float R = FMath::Min(S.X, S.Y) * 0.42f;
			auto Pt = [&](float Deg, float Rad) { const float A = FMath::DegreesToRadians(Deg); return C + FVector2f(FMath::Sin(A) * Rad, -FMath::Cos(A) * Rad); };
			TArray<FVector2f> Ring;
			for (int32 I = 0; I <= 72; ++I) Ring.Add(Pt(I * 5.f, R));
			FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Ring, ESlateDrawEffect::None, (HasKeyboardFocus() ? Accent : Line) * Style.GetColorAndOpacityTint(), true, HasKeyboardFocus() ? 3.f : 2.f);
			for (int32 I = 0; I < 36; ++I)
			{
				const float L = I % 9 == 0 ? 14.f : 7.f;
				FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), { Pt(I * 10.f, R - L), Pt(I * 10.f, R) }, ESlateDrawEffect::None, Muted, true, 1.f);
			}
			const TCHAR* Card[] = { TEXT("N"), TEXT("E"), TEXT("S"), TEXT("W") };
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector2f P = Pt(I * 90.f, R - 30.f) - FVector2f(7.f, 12.f);
				FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(FVector2f(30.f, 30.f), FSlateLayoutTransform(P)), FString(Card[I]), Font(EType::Label), ESlateDrawEffect::None, I == 0 ? Accent : Fg);
			}
			// The true wind arrow: on the rim at the direction it comes from, pointing at the centre.
			const float D = Deg.Get(0.f);
			const FVector2f Tail = Pt(D, R + 14.f), Head = Pt(D, R * 0.35f);
			FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), { Tail, Head }, ESlateDrawEffect::None, WindTrue, true, 4.f);
			const FVector2f Dir = (Head - Tail).GetSafeNormal(), Side(-Dir.Y, Dir.X);
			FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), { Head - Dir * 14.f + Side * 9.f, Head, Head - Dir * 14.f - Side * 9.f }, ESlateDrawEffect::None, WindTrue, true, 4.f);
			const FString Big = USailSessionSubsystem::CompassPoint(D), Small = FString::Printf(TEXT("%03.0f° TRUE"), D);
			FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(FVector2f(120.f, 40.f), FSlateLayoutTransform(C - FVector2f(Big.Len() * 9.f, 22.f))), Big, Font(EType::CardTitleM), ESlateDrawEffect::None, Fg);
			FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(FVector2f(120.f, 20.f), FSlateLayoutTransform(C + FVector2f(-30.f, 16.f))), Small, Font(EType::Label), ESlateDrawEffect::None, Muted);
			return Layer + 3;
		}
	private:
		void SetFrom(const FGeometry& G, const FPointerEvent& E)
		{
			const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition()) - G.GetLocalSize() * 0.5;
			const float D = FMath::RadiansToDegrees(FMath::Atan2(float(L.X), float(-L.Y)));
			OnChanged.ExecuteIfBound(FMath::Fmod(FMath::RoundToFloat(D / 5.f) * 5.f + 360.f, 360.f));
		}
		TAttribute<float> Deg;
		TDelegate<void(float)> OnChanged;
		bool bDrag = false;
	};

	TSharedRef<SWidget> Fact(const FString& Value, const FString& Label, bool bWrapLabel = false)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Value, EType::Value, Fg) ]
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Label, EType::Label, Muted, bWrapLabel) ];
	}

	TSharedRef<SWidget> SpecRow(const FString& Label, const FString& Value)
	{
		return SNew(SBorder).BorderImage(Rounded(FLinearColor::Transparent, 0.f)).Padding(FMargin(0.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ SailUI::Text(Label, EType::Ui, Muted) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SailUI::Text(Value, EType::Value, Fg) ]
		];
	}
}

// ---------------------------------------------------------------- the stack

void SSailFrontEnd::Construct(const FArguments& A)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	Player = A._Player;
	OnClose = A._OnClose;
	USailSessionSubsystem* Session = Player.IsValid() ? USailSessionSubsystem::Get(Player.Get()) : nullptr;
	bGameMenu = A._GameMenu && GameMenuTabIndex(A._Start) != INDEX_NONE;
	if (!A._HandbookTip.IsEmpty()) HandbookPick = TEXT("tip:") + A._HandbookTip;
	const bool bInGame = A._Start == ESailScreen::BoatCommands || A._Start == ESailScreen::Pause || A._Start == ESailScreen::Briefing || A._Start == ESailScreen::Quiz || bGameMenu;
	// The menus' choices carry over when they close and open again before a cast off (the title's Logbook and back).
	Pending = Session && Session->bHasActive ? Session->Active : Session && Session->bHasPending && !bInGame ? Session->Pending : USailSessionSubsystem::MakeDefault();
	bMenusInGame = bInGame;
	RegisterInputTracker();
	// Showroom stills (docs/showroom-wiring/): the boat to show, the conditions to preview, and the menus drawn clear so
	// the stage shows (they still run).
	FParse::Value(SailingArgs::Dev(), TEXT("SailingShowroom="), ShowroomArg);
	FString PresetArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingPreviewPreset="), PresetArg))
	{
		for (const FSailPreset& P : USailSessionSubsystem::Presets()) if (P.Id == FName(*PresetArg)) USailSessionSubsystem::ApplyPreset(Pending.Conditions, P);
	}
	if (FParse::Param(SailingArgs::Dev(), TEXT("SailingHideMenus"))) SetRenderOpacity(0.f);
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBackdrop).LeftAlpha(bInGame ? 0.80f : 0.86f).RightAlpha(bInGame ? 0.62f : 0.15f)
			.Visibility_Lambda([this]()
			{
				// (The game menu's chart is a full sheet of paper: no wash over it.)
				const ASailboatPawn* P = ShowsChart() ? Pawn() : nullptr;
				return (IsGallery() && bGalleryClean) || (P && P->IsChartOpen()) ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
			})
			.Showroom_Lambda([this]() { return IsStageScreen() || IsGallery(); })
			// (The Boat screen's left column ends at 460 px of 1440, Conditions' panel at 600, the gallery's list at 430.)
			.FadeEnd_Lambda([this]() { return Current() == ESailScreen::Boat ? 460.f / 1440.f : Current() == ESailScreen::Customize ? 500.f / 1440.f : IsGallery() ? (bGalleryFull ? 0.f : 430.f / 1440.f) : 600.f / 1440.f; })
			// The swap's cover: the moment the new boat is built the screen is dark, and it clears over 150 ms.
			.Dip_Lambda([this]()
			{
				const ASailboatPawn* P = Current() == ESailScreen::Boat ? Pawn() : nullptr;
				const double Since = P && P->GetShowroomSwapTime() > 0.0 ? FPlatformTime::Seconds() - P->GetShowroomSwapTime() : 1e9;
				return Since < 0.15 ? float(0.6 * (1.0 - Since / 0.15)) : 0.f;
			}) ]
		+ SOverlay::Slot().Padding(FMargin(SafeX, SafeTop, SafeX, 0.f))[ SAssignNew(Body, SBox) ]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[ SAssignNew(Footer, SBox).Visibility_Lambda([this]() { return IsGallery() && bGalleryClean ? EVisibility::Collapsed : EVisibility::Visible; }) ]
	];
	Push(A._Start);
	if (ShowsChart()) { if (ASailboatPawn* P = Pawn()) P->SetChartShownByMenu(true); }
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::TickShowroom));
}

SSailFrontEnd::~SSailFrontEnd()
{
	if (GalleryStage.IsValid()) CloseGallery(true);
	// Boat skins: a draft still on the boat comes off (not while the world is being torn down for a reload).
	if (const ASailboatPawn* P = Current() == ESailScreen::Customize ? Pawn() : nullptr; P && IsValid(P) && P->GetWorld() && !P->GetWorld()->bIsTearingDown) EndCustomize();
	Showroom.End(Pawn(), GameMode());
	// The game menu's chart goes back to the sail's view with it (ASailingHUD::CloseFrontEnd does too).
	if (ASailboatPawn* P = ShowsChart() ? Pawn() : nullptr; P && IsValid(P) && P->GetWorld() && !P->GetWorld()->bIsTearingDown) P->SetChartShownByMenu(false);
	if (USailSessionSubsystem* Session = Player.IsValid() ? USailSessionSubsystem::Get(Player.Get()) : nullptr; Session && !bMenusInGame && !Session->bHasActive)
	{
		Session->Pending = Pending;
		Session->bHasPending = true;
	}
}

ASailingGameMode* SSailFrontEnd::GameMode() const
{
	UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	return World ? World->GetAuthGameMode<ASailingGameMode>() : nullptr;
}

EActiveTimerReturnType SSailFrontEnd::TickShowroom(double Time, float)
{
	// The Boat screen shows the focused boat (focus is the selection there); every other screen the chosen one.
	const int32 Shown = Current() == ESailScreen::Boat ? (ShowroomArg >= 0 ? ShowroomArg : FocusedBoat)
		: Current() == ESailScreen::Customize ? SkinEdit.GetBoatType() : Pending.Boat;   // (Customize: the boat being dressed)
	// Inputs/ui-showroom/brief.md section 6: the Conditions screen's preview eases rather than pops. The wind and gusts
	// close on the choice over about 2 s (the waves and the heel build with them) and the clock sweeps at up to 3 hours a
	// second while the slider moves; while they move, the world is re-previewed five times a second. The direction, sky,
	// date and real day snap (the Mac's debounced preview, 200 ms after a change stands).
	const bool bConditions = Current() == ESailScreen::Conditions || Current() == ESailScreen::ConditionsInGame;
	const float Dt = BlendTickAt > 0.0 ? float(FMath::Clamp(Time - BlendTickAt, 0.0, 0.1)) : 0.f;
	BlendTickAt = Time;
	if (!bConditions) bBlendLive = false;
	else if (!bBlendLive) { Blend = Pending.Conditions; bBlendLive = true; BlendAppliedAt = Time; }
	else
	{
		const FSailConditions& To = Pending.Conditions;
		const float K = 1.f - FMath::Exp(-Dt / 0.67f);
		const float WindWas = Blend.WindKn, GustWas = Blend.GustKn, HourWas = Blend.LocalHour;
		Blend.WindKn = FMath::Abs(To.WindKn - Blend.WindKn) < 0.05f ? To.WindKn : Blend.WindKn + (To.WindKn - Blend.WindKn) * K;
		Blend.GustKn = FMath::Abs(To.GustKn - Blend.GustKn) < 0.05f ? To.GustKn : Blend.GustKn + (To.GustKn - Blend.GustKn) * K;
		Blend.LocalHour = Blend.LocalHour + FMath::Clamp(To.LocalHour - Blend.LocalHour, -3.f * Dt, 3.f * Dt);
		const float W = Blend.WindKn, G = Blend.GustKn, Hr = Blend.LocalHour;
		Blend = To;
		Blend.WindKn = W; Blend.GustKn = FMath::Max(G, W); Blend.LocalHour = Hr;
		const bool bMoving = Blend.WindKn != WindWas || Blend.GustKn != GustWas || Blend.LocalHour != HourWas;
		ASailingGameMode* GM = GameMode();
		if (bMoving && GM && Showroom.GetStage() == EShowroomStage::Weather && Time - BlendAppliedAt >= 0.2)
		{
			GM->PreviewConditions(Blend);
			BlendAppliedAt = Time;
		}
	}
	Showroom.Update(Pawn(), GameMode(), Current(), bMenusInGame, Shown, bConditions ? Blend : Pending.Conditions, Time);
	if (Current() == ESailScreen::Customize) TickCustomize(Time);
	KeepFocusInMenus();
	return EActiveTimerReturnType::Continue;
}

void SSailFrontEnd::KeepFocusInMenus()
{
	if (bTravelling || !FSlateApplication::IsInitialized()) return;
	FSlateApplication& App = FSlateApplication::Get();
	if (!App.IsActive()) return;
	// Only the game's viewport (or its window) is taken back from: the window activating hands it focus. Nothing focused
	// (a text box's commit clears it), a console, another window or anything in the menus keep it.
	const TSharedPtr<SWidget> Now = App.GetUserFocusedWidget(0);
	if (!Now.IsValid()) return;
	UGameViewportClient* const Client = GEngine ? GEngine->GameViewport : nullptr;
	if (!Client || (Client->ViewportConsole && Client->ViewportConsole->ConsoleActive())) return;
	const TSharedPtr<SViewport> GameViewport = Client->GetGameViewportWidget();
	const TSharedPtr<SWindow> GameWindow = Client->GetWindow();
	const bool bViewport = (GameViewport.IsValid() && Now.Get() == static_cast<const SWidget*>(GameViewport.Get()))
		|| (GameWindow.IsValid() && Now.Get() == static_cast<const SWidget*>(GameWindow.Get()));
	if (!bViewport) return;
	// At most four tries a second (a screen that can't take focus yet would otherwise be retried, and logged, every frame).
	const double Time = FPlatformTime::Seconds();
	if (Time < FocusReclaimAt) return;
	FocusReclaimAt = Time + 0.25;
	// Back to the screen's default, never to what had it before: that may be what a still cursor's hover took.
	SAIL_LOG(Display, TEXT("Menus: focus was on the game viewport (%s); back to the screen's default"), *Now->GetTypeAsString());
	// The menus themselves when the default can't take it (hidden, say), so the keys still reach them and this stops.
	if (!FocusCurrent()) App.SetUserFocus(0, SharedThis(this), EFocusCause::SetDirectly);
}

ASailboatPawn* SSailFrontEnd::Pawn() const
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	return Player.IsValid() ? Cast<ASailboatPawn>(Player->GetPawn()) : nullptr;
}

bool SSailFrontEnd::TravelsOnPush(ESailScreen From, ESailScreen To, bool bInGame, int32 PendingWorld, int32 LoadedWorld)
{
	return !bInGame && From == ESailScreen::World && To == ESailScreen::Launch && PendingWorld != LoadedWorld;
}

void SSailFrontEnd::Push(ESailScreen Screen)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (bTravelling) return;
	const ASailingGameMode* GM = GameMode();
	if (GM && TravelsOnPush(Current(), Screen, bMenusInGame, Pending.World, GM->GetLoadedWorld()))
	{
		TravelToWorld(Screen);
		return;
	}
	// The title is also rebuilt during world travel. Reapply the pending access rules before checking unlocks.
	if (Current() == ESailScreen::Title && Screen == ESailScreen::World)
		USailingSettings::Get()->RunFreeSail = Pending.bFreeSail ? 1 : 0;
	Stack.Add(Build(Screen));
	Show(Stack.Last(), true);
}

void SSailFrontEnd::TravelToWorld(ESailScreen Resume)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	bTravelling = true;
	const FString Name = SailCatalog::World(Pending.World).Name;
	SAIL_LOG(Display, TEXT("Menus: loading %s behind them (world %d)"), *Name, Pending.World);
	Body->SetContent(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[ SailUI::Text(FString::Printf(TEXT("Loading %s"), *Name), EType::ScreenTitle, Fg) ]);
	Footer->SetContent(SNullWidget::NullWidget);
	RegisterActiveTimer(0.15f, FWidgetActiveTimerDelegate::CreateLambda([this, Resume](double, float)
	{
		if (USailSessionSubsystem* Session = Player.IsValid() ? USailSessionSubsystem::Get(Player.Get()) : nullptr)
		{
			Session->TravelBehindMenus(Pending, int32(Resume), Player.Get());
		}
		return EActiveTimerReturnType::Stop;
	}));
}

void SSailFrontEnd::Pop()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (Current() == ESailScreen::Settings && GraphicsDraft)
	{
		if (bGraphicsPicker) { bGraphicsPicker = false; RebuildKeeping(NAME_None); return; }
		if (GraphicsDraft->Changes())
		{
			Confirm(TEXT("Discard unsaved graphics changes and go back?"), TEXT("Discard"), [this]() { GraphicsDraft.Reset(); Pop(); });
			return;
		}
		GraphicsDraft.Reset();
	}
	if (Stack.Num() <= 1)
	{
		// Pause's Back resumes (and the game menu's closes it); the title's asks to quit.
		if (bGameMenu || Current() == ESailScreen::Pause || Current() == ESailScreen::Briefing || Current() == ESailScreen::Quiz) Close();
		else if (Current() == ESailScreen::Title) Confirm(TEXT("Quit Ready About?"), TEXT("Quit"), [this]() { UKismetSystemLibrary::QuitGame(Player.Get(), Player.Get(), EQuitPreference::Quit, false); });
		return;
	}
	if (Current() == ESailScreen::Quiz) { Quiz.Reset(); CheckrideTierId.Reset(); QuizRetakeLessonId.Reset(); }
	if (IsGallery() && GalleryStage.IsValid()) { GalleryBack(); return; }
	if (Current() == ESailScreen::Customize) EndCustomize();   // boat skins: an unsaved draft comes off the boat
	const ESailScreen Leaving = Current();
	Stack.Pop();
	// Rebuild the uncovered screen: its summary rows may show choices made further on.
	const ESailScreen S = Stack.Last().Screen;
	if (S == ESailScreen::Title || S == ESailScreen::TitleCareer || S == ESailScreen::TitleRecords) TitleReturn = Leaving;
	if (S == ESailScreen::Pause) PauseReturn = Leaving;
	Stack.Last() = Build(S);
	Show(Stack.Last(), false);
}

void SSailFrontEnd::Show(const FEntry& E, bool bForward)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	Body->SetContent(E.Content.ToSharedRef());
	Footer->SetContent(E.Footer.IsValid() ? E.Footer.ToSharedRef() : SNullWidget::NullWidget);
	bTransitionForward = bForward;
	TransitionStart = FSlateApplication::Get().GetCurrentTime();
	if (!IsLow()) RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::AnimateTransition));
	// Focus once the new screen has been laid out (a widget that has never been arranged has no path to focus): tried each
	// frame until it takes, for up to a second (a screen rebuilt several times in one frame, like the quiz's score after
	// Answer:all, may not have a path on the first try).
	const double FocusUntil = FSlateApplication::Get().GetCurrentTime() + 1.0;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this, FocusUntil](double Time, float)
	{
		if (FocusCurrent()) return EActiveTimerReturnType::Stop;
		// A disabled default can't take focus (Slate gives it to the first focusable parent): that answer is final, and
		// trying again would pull the player's own moves back each frame.
		const TSharedPtr<SWidget> Target = FocusTarget();
		if (!Target.IsValid() || !Target->SupportsKeyboardFocus()) return EActiveTimerReturnType::Stop;
		if (Time <= FocusUntil) return EActiveTimerReturnType::Continue;
		const TSharedPtr<SWidget> Now = FSlateApplication::Get().GetUserFocusedWidget(0);
		SAIL_LOG(Display, TEXT("Menus: the screen's default never took focus (it is on %s)"), Now.IsValid() ? *Now->GetTypeAsString() : TEXT("nothing"));
		return EActiveTimerReturnType::Stop;
	}));
}

EActiveTimerReturnType SSailFrontEnd::AnimateTransition(double Time, float)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	const float T = FMath::Clamp(float(Time - TransitionStart) / 0.18f, 0.f, 1.f);
	const float E = 1.f - FMath::Square(1.f - T);
	Body->SetRenderOpacity(E);
	Body->SetRenderTransform(FSlateRenderTransform(FVector2f((1.f - E) * 24.f * (bTransitionForward ? 1.f : -1.f), 0.f)));
	return T < 1.f ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

bool SSailFrontEnd::FocusCurrent()
{
	FSlateApplication& App = FSlateApplication::Get();
	const TSharedPtr<SWidget> Target = Stack.Num() ? Stack.Last().Focus : TSharedPtr<SWidget>();
	if (!Target.IsValid())
	{
		App.SetUserFocus(0, SharedThis(this), EFocusCause::SetDirectly);
		return true;
	}
	// Judged by where the focus is afterwards, not SetUserFocus's answer (already focused, or a path not found yet).
	if (App.GetUserFocusedWidget(0) != Target) App.SetUserFocus(0, Target, EFocusCause::SetDirectly);
	return App.GetUserFocusedWidget(0) == Target;
}

struct FSailControlsUndo
{
	TArray<FSailingKeyBinding> Bindings;
	int32 Version;

	FSailControlsUndo()
	{
		const USailingInputSettings* S = GetDefault<USailingInputSettings>();
		Bindings = S->Bindings;
		Version = S->KeymapVersion;
	}
};

FReply SSailFrontEnd::OnPreviewKeyDown(const FGeometry&, const FKeyEvent& E)
{
	// A held answer must not advance past feedback or submit the next question.
	if (Current() == ESailScreen::Quiz && E.IsRepeat() && SailUI::IsConfirmKey(E.GetKey())) return FReply::Handled();
	// A mouse click can leave focus on a chart button. Route A to the displayed chart action first.
	if (ShowsChart() && E.GetKey() == EKeys::Gamepad_FaceButton_Bottom) return GameMenuKeyDown(E);
	if (Current() == ESailScreen::BoatCommands)
	{
		const FKey K = E.GetKey();
		if (K == EKeys::Gamepad_LeftStick_Up || K == EKeys::Gamepad_LeftStick_Down || K == EKeys::Gamepad_LeftStick_Left
			|| K == EKeys::Gamepad_LeftStick_Right || (E.IsRepeat() && SailUI::IsConfirmKey(K))) return FReply::Handled();
		const auto& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
		const bool bPause = K == SailingBindings::Find(Bindings, TEXT("Menu"), false, SailingBindings::EColumn::Gamepad);
		if (SailUI::IsBackKey(K) || bPause)
		{
			auto* Hud = Player.IsValid() ? Player->GetHUD<ASailingHUD>() : nullptr;
			if (auto* Boat = Pawn()) Boat->CommandSteer(0.f);
			Close();
			if (bPause && Hud) Hud->OpenPause();
			return FReply::Handled();
		}
	}
	if (ListeningRow < 0 || Current() != ESailScreen::Controls) return FReply::Unhandled();
	if (E.IsRepeat()) return FReply::Handled();
	const FKey K = E.GetKey();
	if (K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right)
	{
		ListenControls(INDEX_NONE, false);
		return FReply::Handled();
	}
	if (bListeningPad ? !SailingBindings::IsPadButton(K) : !SailingBindings::IsKeyboardKey(K))
	{
		ControlsMessage = bListeningPad ? TEXT("Use a controller button or the D-pad. Sticks and triggers are fixed.") : TEXT("Use a keyboard key.");
		return FReply::Handled();
	}

	const int32 Row = ListeningRow;
	ListeningRow = INDEX_NONE;
	ControlsMessage.Reset();
	ASailboatPawn* P = Pawn();
	if (!P || !P->GetKeyRows().IsValidIndex(Row)) { RebuildKeeping(NAME_None); return FReply::Handled(); }
	const auto& Target = P->GetKeyRows()[Row];
	// Dry-run the real assignment rules, including direction, alternate keys and separate input layers.
	const auto& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	TArray<FSailingKeyBinding> Preview = Bindings;
	const auto Result = SailingBindings::Assign(Preview, Target.Action, Target.bNegative, K);
	auto Commit = [this, Row, K]()
	{
		if (ASailboatPawn* Boat = Pawn())
		{
			auto Undo = MakeShared<FSailControlsUndo>();
			if (Boat->UIAssignKey(Row, K)) ControlsUndo = Undo;
			ControlsMessage = Boat->GetKeysMessage();
		}
		RebuildKeeping(NAME_None);
	};
	if (Result.bSwapped || Result.bRefused)
	{
		TArray<FString> Affected;
		bool bProtected = Result.bRefused;
		for (const auto& B : Bindings)
		{
			const bool bNeg = B.Scale < 0.f;
			if (B.Key != K || !SailingBindings::IsRowAction(B.Action) || !SailingBindings::SameLayer(B.Action, Target.Action)
				|| (B.Action == Target.Action && bNeg == Target.bNegative)) continue;
			if (!Result.Old.IsValid() && B.Action == TEXT("Menu")) bProtected = true;
			const auto* Other = P->GetKeyRows().FindByPredicate([&](const auto& R) { return R.Action == B.Action && R.bNegative == bNeg; });
			Affected.AddUnique(Other ? Other->Label : B.Action.ToString());
		}
		if (bProtected)
		{
			ControlsMessage = TEXT("Keep a controller button for Pause. Assign Pause another button first.");
			RebuildKeeping(NAME_None);
			return FReply::Handled();
		}
		const FString Effect = Result.Old.IsValid()
			? FString::Printf(TEXT("Switch %s to %s?"), *FString::Join(Affected, TEXT(", ")), *SailingBindings::KeyLabel(Result.Old))
			: FString::Printf(TEXT("Remove this button from %s?"), *FString::Join(Affected, TEXT(", ")));
		Confirm(FString::Printf(TEXT("Assign %s to %s?\n%s"), *SailingBindings::KeyLabel(K), *Target.Label, *Effect),
			Result.Old.IsValid() ? TEXT("Swap") : TEXT("Reassign"), Commit);
	}
	else if (Result.bChanged) Commit();
	else RebuildKeeping(NAME_None);
	return FReply::Handled();
}

void SSailFrontEnd::ListenControls(int32 Row, bool bPad)
{
	ListeningRow = Row;
	bListeningPad = bPad;
	ControlsMessage.Reset();
	if (Row != INDEX_NONE) { FocusedControlRow = Row; bFocusedPad = bPad; }
	RebuildKeeping(NAME_None);
}

FReply SSailFrontEnd::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	const FKey K = E.GetKey();
	if (IsGallery())
	{
		const FReply R = GalleryKeyDown(E);
		if (R.IsEventHandled()) return R;
	}
	// The game menu's own keys come first: its tabs, closing it, the tab hotkeys and the chart's keys.
	if (bGameMenu && Current() != ESailScreen::Confirm)
	{
		const FReply R = GameMenuKeyDown(E);
		if (R.IsEventHandled()) return R;
	}
	if (Current() == ESailScreen::Handbook)
	{
		if (K == EKeys::G || K == EKeys::Gamepad_FaceButton_Left)
		{
			if (!E.IsRepeat()) SetHandbookGlossary(!bHandbookGlossary);
			return FReply::Handled();
		}
		const bool bPrev = K == EKeys::Left || K == EKeys::Gamepad_DPad_Left;
		if (HandbookSections.Num() && (bPrev || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right))
		{
			const int32 Count = HandbookSections.Num();
			const int32 Next = (HandbookSection + (bPrev ? Count - 1 : 1)) % Count;
			const FHandbookSection& Section = HandbookSections[Next];
			if (TSharedPtr<SWidget> Target = Section.FirstRow.Pin())
			{
				ReadHandbookPage(Section.FirstKey, Next);
				return FReply::Handled().SetUserFocus(Target.ToSharedRef(), EFocusCause::Navigation);
			}
		}
	}
	// Boat skins: the Customize screen's keys (and a text box's typing) come before the stage's.
	if (Current() == ESailScreen::Customize)
	{
		const FReply R = CustomizeKeyDown(E);
		if (R.IsEventHandled()) return R;
	}
	if (IsStageScreen())
	{
		// Inputs/ui-showroom/brief.md sections 2 and 6: V or the controller's View button hides the panels; it, Esc or B
		// bring them back. On the Boat screen LB/RB and Q/E move along the strip (Left and Right do too, between its
		// cards). Home or R3 puts the camera back on its framing.
		if (K == EKeys::V || K == EKeys::Gamepad_Special_Left || (bViewMode && IsBackKey(K)))
		{
			bViewMode = !bViewMode;
			if (!bViewMode && Current() == ESailScreen::Boat) StepBoat(0);
			if (!bViewMode && (Current() == ESailScreen::Conditions || Current() == ESailScreen::ConditionsInGame)) FocusCurrent();
			return FReply::Handled();
		}
		if (!bViewMode && (Current() == ESailScreen::Conditions || Current() == ESailScreen::ConditionsInGame))
		{
			if (IsConfirmKey(K))
			{
				// Sliders and choices consume left/right. Confirm goes to the fixed action row.
				if (auto Action = ConditionsAction.Pin()) return FReply::Handled().SetUserFocus(Action.ToSharedRef(), EFocusCause::Navigation);
			}
			if (K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder) { RebuildKeeping(TEXT("WeatherPresets")); return FReply::Handled(); }
			if (K == EKeys::E || K == EKeys::Gamepad_RightShoulder) { RebuildKeeping(TEXT("WeatherAdjust")); return FReply::Handled(); }
		}
		if (Current() == ESailScreen::Boat && (K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder)) { StepBoat(-1); return FReply::Handled(); }
		if (Current() == ESailScreen::Boat && (K == EKeys::E || K == EKeys::Gamepad_RightShoulder)) { StepBoat(1); return FReply::Handled(); }
		// Boat skins: C or Y opens Customize on the boat shown (not a locked one).
		if (Current() == ESailScreen::Boat && !bViewMode && CustomizeEnabled() && (K == EKeys::C || K == EKeys::Gamepad_FaceButton_Top))
		{
			if (SailCareer::Progress().BoatLockReason(FSailSave::BoatId(FocusedBoat)).IsEmpty()
				&& SailCatalog::DepthLockReason(Pending.World, Pending.LaunchSpot, FocusedBoat).IsEmpty()) OpenCustomize(FocusedBoat);
			return FReply::Handled();
		}
		if (K == EKeys::Home || K == EKeys::Gamepad_RightThumbstick) { if (ASailboatPawn* P = Pawn()) P->ShowroomResetView(); return FReply::Handled(); }
	}
	if (IsBackKey(K)) { Pop(); return FReply::Handled(); }
	if (Current() == ESailScreen::Briefing && BriefingSteps)
	{
		const bool bLeft = K == EKeys::Left || K == EKeys::Gamepad_DPad_Left;
		if (bLeft || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right)
		{
			bReadingSteps = !bLeft;
			return FReply::Handled();
		}
	}
	if (Current() == ESailScreen::Lesson && LessonGuide)
	{
		const bool bLeft = K == EKeys::Left || K == EKeys::Gamepad_DPad_Left;
		if (bLeft || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right)
		{
			bReadingGuide = !bLeft;
			return FReply::Handled();
		}
	}
	if (Current() == ESailScreen::Logbook && !LogFiles.IsEmpty())
	{
		const bool bPrev = K == EKeys::Left || K == EKeys::Gamepad_DPad_Left;
		if (bPrev || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right)
		{
			SelectLog(FMath::Clamp(LogIndex + (bPrev ? -1 : 1), 0, LogFiles.Num() - 1));
			return FReply::Handled();
		}
	}
	// Keep directional navigation on the tier and lesson buttons, even on locked tiers.
	if ((Current() == ESailScreen::Career || Current() == ESailScreen::Quiz) && K != EKeys::PageDown && K != EKeys::PageUp
		&& K != EKeys::Gamepad_LeftTrigger && K != EKeys::Gamepad_RightTrigger) return FReply::Unhandled();
	// On Handbook, vertical navigation belongs to the index. Page keys scroll the article.
	if (Current() == ESailScreen::Handbook && (K == EKeys::Up || K == EKeys::Down || K == EKeys::Gamepad_DPad_Up
		|| K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Up || K == EKeys::Gamepad_LeftStick_Down))
		return FReply::Unhandled();
	if (const TSharedPtr<SScrollBox> Scroll = ActiveScroll())
	{
		const float Step = 60.f, Page = FMath::Max(200.f, float(Scroll->GetCachedGeometry().GetLocalSize().Y) - 80.f);
		float To = Scroll->GetScrollOffset();
		if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down) To += Step;
		else if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up) To -= Step;
		else if (K == EKeys::PageDown || K == EKeys::SpaceBar || K == EKeys::Gamepad_RightShoulder || K == EKeys::Gamepad_RightTrigger) To += Page;
		else if (K == EKeys::PageUp || K == EKeys::Gamepad_LeftShoulder || K == EKeys::Gamepad_LeftTrigger) To -= Page;
		else if (K == EKeys::Home) To = 0.f;
		else if (K == EKeys::End) { Scroll->ScrollToEnd(); return FReply::Handled(); }
		else return FReply::Unhandled();
		Scroll->SetScrollOffset(FMath::Clamp(To, 0.f, Scroll->GetScrollOffsetOfEnd()));
		return FReply::Handled();
	}
	if (Current() == ESailScreen::Controls && !bGameMenu &&
		(K == EKeys::Q || K == EKeys::E || K == EKeys::Gamepad_LeftShoulder || K == EKeys::Gamepad_RightShoulder))
	{
		SetControlGroup(ControlGroup + ((K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder) ? -1 : 1));
		return FReply::Handled();
	}
	if (Current() == ESailScreen::Settings && GraphicsDraft && !bGraphicsPicker)
	{
		if (K == EKeys::F || K == EKeys::Gamepad_FaceButton_Left)
		{
			ApplyGraphics();
			return FReply::Handled();
		}
		// Left and right adjust a row, so give the action column its own way in.
		if (K == EKeys::Tab || K == EKeys::Gamepad_FaceButton_Top)
		{
			auto Button = GraphicsDraft->Changes() ? GraphicsApply.Pin() : GraphicsReset.Pin();
			if (Button && Button->SupportsKeyboardFocus()) return FReply::Handled().SetUserFocus(Button.ToSharedRef());
		}
	}
	if (Current() == ESailScreen::Settings && (K == EKeys::Q || K == EKeys::E || K == EKeys::Gamepad_LeftShoulder || K == EKeys::Gamepad_RightShoulder))
	{
		SetSettingsTab(SettingsTab + ((K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder) ? 4 : 1));
		return FReply::Handled();
	}
	// Keymap Dec 8 (docs/keymap-dec8/): the dock lines' key (F) casts off from the last screen too, as the Menu button does.
	if (Current() == ESailScreen::Mode && (K == EKeys::Gamepad_Special_Right
		|| K == SailingBindings::Find(GetDefault<USailingInputSettings>()->GetBindings(), TEXT("DockLines"), false, SailingBindings::EColumn::Keyboard)))
	{
		CastOff();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SSailFrontEnd::OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& E)
{
	if (Current() == ESailScreen::BoatCommands)
	{
		const float V = E.GetAnalogValue();
		if (E.GetKey() == EKeys::Gamepad_LeftX)
		{
			if (auto* Boat = Pawn()) Boat->CommandSteer(FMath::Abs(V) > 0.15f ? V : 0.f);
		}
		if (E.GetKey() == EKeys::Gamepad_RightY)
		{
			if (FMath::Abs(V) < 0.3f) bCommandStickReady = true;
			if (bCommandStickReady && FMath::Abs(V) > 0.65f)
			{
				bCommandStickReady = false;
				return FReply::Handled().SetNavigation(V > 0 ? EUINavigation::Up : EUINavigation::Down, ENavigationGenesis::Controller);
			}
		}
		return FReply::Handled();
	}
	if (ShowsChart())
	{
		// The Chart tab: either stick pans the chart, the triggers zoom it (LT out, RT in); held, applied each frame.
		const FKey K = E.GetKey();
		const float V = FMath::Abs(E.GetAnalogValue()) > 0.15f ? E.GetAnalogValue() : 0.f;
		const bool bWasIdle = ChartStick.IsZero() && ChartZoomStick == 0.f;
		if (K == EKeys::Gamepad_LeftX || K == EKeys::Gamepad_RightX) ChartStick.X = V;
		else if (K == EKeys::Gamepad_LeftY || K == EKeys::Gamepad_RightY) ChartStick.Y = V;
		else if (K == EKeys::Gamepad_RightTriggerAxis) ChartZoomStick = V;
		else if (K == EKeys::Gamepad_LeftTriggerAxis) ChartZoomStick = -V;
		else return FReply::Unhandled();
		if (bWasIdle && !(ChartStick.IsZero() && ChartZoomStick == 0.f)) RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::TickChartStick));
		return FReply::Handled();
	}
	if (IsGallery() && bGalleryViewer && (E.GetKey() == EKeys::Gamepad_LeftX || E.GetKey() == EKeys::Gamepad_LeftY))
	{
		const float V = FMath::Abs(E.GetAnalogValue()) > 0.15f ? E.GetAnalogValue() : 0.f;
		const bool bWasIdle = OrbitStick.IsZero() && OrbitZoomStick == 0.f && GalleryPanStick.IsZero();
		(E.GetKey() == EKeys::Gamepad_LeftX ? GalleryPanStick.X : GalleryPanStick.Y) = V;
		if (bWasIdle && !GalleryPanStick.IsZero()) RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::TickOrbitStick));
		return FReply::Handled();
	}
	if (IsStageScreen() || IsGallery())
	{
		// The right stick turns the showroom's camera, the triggers zoom it (LT out, RT in); held, applied each frame.
		const FKey K = E.GetKey();
		const float V = FMath::Abs(E.GetAnalogValue()) > 0.15f ? E.GetAnalogValue() : 0.f;
		const bool bWasIdle = OrbitStick.IsZero() && OrbitZoomStick == 0.f && GalleryPanStick.IsZero();
		if (K == EKeys::Gamepad_RightX) OrbitStick.X = V;
		else if (K == EKeys::Gamepad_RightY) OrbitStick.Y = V;
		else if (K == EKeys::Gamepad_RightTriggerAxis) OrbitZoomStick = V;
		else if (K == EKeys::Gamepad_LeftTriggerAxis) OrbitZoomStick = -V;
		else return FReply::Unhandled();
		if (bWasIdle && !(OrbitStick.IsZero() && OrbitZoomStick == 0.f)) RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::TickOrbitStick));
		return FReply::Handled();
	}
	if (!ActiveScroll().IsValid()) return FReply::Unhandled();
	// Either stick scrolls a reading page (up is positive Y).
	// The timer runs while it is held.
	const FKey K = E.GetKey();
	if ((Current() == ESailScreen::Handbook || Current() == ESailScreen::Career || Current() == ESailScreen::Quiz) && K == EKeys::Gamepad_LeftY) return FReply::Unhandled();
	if (K != EKeys::Gamepad_RightY && K != EKeys::Gamepad_LeftY) return FReply::Unhandled();
	const float V = FMath::Abs(E.GetAnalogValue()) > 0.2f ? -E.GetAnalogValue() : 0.f;
	if (V != 0.f && ScrollStick == 0.f) RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSailFrontEnd::ScrollActive));
	ScrollStick = V;
	return FReply::Handled();
}

TSharedPtr<SScrollBox> SSailFrontEnd::ActiveScroll() const
{
	if (Current() == ESailScreen::Credits) return CreditsScroll;
	if (Current() == ESailScreen::Briefing) return bReadingSteps ? BriefingSteps : BriefingOverview;
	if (Current() == ESailScreen::Lesson) return bReadingGuide ? LessonGuide : LessonSteps;
	if (Current() == ESailScreen::Logbook) return LogScroll;
	if (Current() == ESailScreen::Quiz) return QuizScroll;
	if (Current() == ESailScreen::Career) return CareerDetail;
	if (Current() == ESailScreen::Handbook) return HandbookPage;
	return nullptr;
}

EActiveTimerReturnType SSailFrontEnd::ScrollActive(double, float Delta)
{
	const TSharedPtr<SScrollBox> Scroll = ActiveScroll();
	if (!Scroll.IsValid() || ScrollStick == 0.f) { ScrollStick = 0.f; return EActiveTimerReturnType::Stop; }
	constexpr float Speed = 900.f;
	Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + ScrollStick * Speed * Delta, 0.f, Scroll->GetScrollOffsetOfEnd()));
	return EActiveTimerReturnType::Continue;
}

EActiveTimerReturnType SSailFrontEnd::TickOrbitStick(double, float Delta)
{
	ASailboatPawn* P = Pawn();
	if (IsGallery() && GalleryStage.IsValid() && !(OrbitStick.IsZero() && OrbitZoomStick == 0.f && GalleryPanStick.IsZero()))
	{
		// The gallery: the same rates on its stage; the left stick pans (the viewer focused), half the asset a second.
		AGalleryStage* G = GalleryStage.Get();
		if (!OrbitStick.IsZero()) { G->Orbit(OrbitStick * 90.0 * Delta); bGalleryCompareShown = false; }
		OrbitZoomCarry += OrbitZoomStick * Delta / 0.15f;
		const int32 Steps = FMath::TruncToInt32(OrbitZoomCarry);
		if (Steps != 0) { G->Zoom(float(Steps)); OrbitZoomCarry -= float(Steps); }
		if (!GalleryPanStick.IsZero()) G->Pan(GalleryPanStick * G->GetStats().SizeM.Size() * 50.0 * Delta);
		return EActiveTimerReturnType::Continue;
	}
	if (!IsStageScreen() || !P || (OrbitStick.IsZero() && OrbitZoomStick == 0.f))
	{
		OrbitStick = FVector2D::ZeroVector; OrbitZoomStick = 0.f; OrbitZoomCarry = 0.f; GalleryPanStick = FVector2D::ZeroVector;
		return EActiveTimerReturnType::Stop;
	}
	// 90 deg/s at full stick; the zoom a notch every 0.15 s at full trigger.
	P->ShowroomLook(OrbitStick * 90.0 * Delta);
	OrbitZoomCarry += OrbitZoomStick * Delta / 0.15f;
	const int32 Notches = FMath::TruncToInt32(OrbitZoomCarry);
	if (Notches != 0) { P->ShowroomZoom(Notches); OrbitZoomCarry -= float(Notches); }
	return EActiveTimerReturnType::Continue;
}

bool SSailFrontEnd::IsStageScreen() const
{
	const ESailScreen S = Current();
	return S == ESailScreen::Boat || S == ESailScreen::Customize || S == ESailScreen::Conditions || S == ESailScreen::ConditionsInGame;
}

void SSailFrontEnd::StepBoat(int32 Dir)
{
	const int32 N = BoatCardTypes.Num();
	if (N == 0) return;
	const int32 At = FMath::Max(BoatCardTypes.IndexOfByKey(FocusedBoat), 0);
	const int32 To = (At + Dir % N + N) % N;
	FocusedBoat = BoatCardTypes[To];
	if (BoatCards.IsValidIndex(To) && BoatCards[To].IsValid()) FSlateApplication::Get().SetUserFocus(0, BoatCards[To], EFocusCause::Navigation);
}

FReply SSailFrontEnd::OnMouseButtonDown(const FGeometry&, const FPointerEvent& E)
{
	// (Buttons and cards take their own clicks; what reaches here is empty space.)
	if (IsGallery() && GalleryStage.IsValid() && (E.GetEffectingButton() == EKeys::LeftMouseButton || E.GetEffectingButton() == EKeys::RightMouseButton))
	{
		bGalleryPanDrag = E.GetEffectingButton() == EKeys::RightMouseButton || E.IsShiftDown();
		bOrbitDrag = true;
		bGalleryCompareShown = false;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	if ((!IsStageScreen() && !ShowsChart()) || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bOrbitDrag = true;   // (on the Chart tab, the drag moves the chart)
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SSailFrontEnd::OnMouseButtonUp(const FGeometry&, const FPointerEvent& E)
{
	if (!bOrbitDrag || (E.GetEffectingButton() != EKeys::LeftMouseButton && !(IsGallery() && E.GetEffectingButton() == EKeys::RightMouseButton))) return FReply::Unhandled();
	bOrbitDrag = false;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SSailFrontEnd::OnMouseMove(const FGeometry&, const FPointerEvent& E)
{
	if (!bOrbitDrag || !HasMouseCapture()) return FReply::Unhandled();
	if (IsGallery())
	{
		if (AGalleryStage* G = GalleryStage.Get())
		{
			// A pan of the cursor's move at the asset's scale (its size over the screen's height); an orbit 0.25 deg a pixel.
			if (bGalleryPanDrag) G->Pan(FVector2D(-E.GetCursorDelta().X, E.GetCursorDelta().Y) * G->GetStats().SizeM.Size() * 100.0 / 900.0);
			else G->Orbit(FVector2D(E.GetCursorDelta().X * 0.25, -E.GetCursorDelta().Y * 0.25));
		}
		return FReply::Handled();
	}
	if (ShowsChart())
	{
		if (ASailboatPawn* P = Pawn()) P->DragChart(FVector2D(E.GetCursorDelta()));
		return FReply::Handled();
	}
	if (ASailboatPawn* P = Pawn()) P->ShowroomLook(FVector2D(E.GetCursorDelta().X * 0.25, -E.GetCursorDelta().Y * 0.25));
	return FReply::Handled();
}

FReply SSailFrontEnd::OnMouseWheel(const FGeometry&, const FPointerEvent& E)
{
	if (IsGallery())
	{
		if (AGalleryStage* G = GalleryStage.Get()) G->Zoom(E.GetWheelDelta() > 0.f ? 1.f : -1.f);
		return FReply::Handled();
	}
	if (ShowsChart())
	{
		if (ASailboatPawn* P = Pawn()) P->ZoomChart(E.GetWheelDelta() > 0.f ? 1.f : -1.f);
		return FReply::Handled();
	}
	if (!IsStageScreen()) return FReply::Unhandled();
	if (ASailboatPawn* P = Pawn()) P->ShowroomZoom(E.GetWheelDelta() > 0.f ? 1 : -1);
	return FReply::Handled();
}

void SSailFrontEnd::SetSettingsTab(int32 Tab)
{
	Tab = (Tab % 5 + 5) % 5;
	if (GraphicsDraft && Tab != 0 && GraphicsDraft->Changes())
	{
		Confirm(TEXT("Discard unsaved graphics changes and switch tabs?"), TEXT("Discard"),
			[this, Tab]() { GraphicsDraft.Reset(); SetSettingsTab(Tab); });
		return;
	}
	bGraphicsPicker = false;
	if (Tab != 0) GraphicsDraft.Reset();
	SettingsTab = Tab;
	Stack.Last() = Build(ESailScreen::Settings);
	Show(Stack.Last(), true);
}

void SSailFrontEnd::StartLesson(const FCareerLesson& Lesson)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	const FCareerTier* T = FCareerContent::Get().Tier(Lesson.TierId);
	if (!T) return;
	Quiz.Reset();
	QuizRetakeLessonId.Reset();
	Pending = USailSessionSubsystem::MakeLesson(T->WorldId, T->Boats.Num() ? T->Boats[0] : FString(TEXT("J22")), int32(Lesson.Drill) - 1, Lesson.Conditions, Lesson.Traffic);
	Pending.LessonId = Lesson.Id;
	CastOff();
}

void SSailFrontEnd::CastOff()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (USailSessionSubsystem* Session = Player.IsValid() ? USailSessionSubsystem::Get(Player.Get()) : nullptr)
	{
		Session->StartSession(Pending, Player.Get());
	}
}

void SSailFrontEnd::Close()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (ShowsChart()) EndChartTab();
	OnClose.ExecuteIfBound();
}

void SSailFrontEnd::Confirm(const FString& Question, const FString& Yes, TFunction<void()> OnYes)
{
	Confirm(Question, Yes, MoveTemp(OnYes), FString(), nullptr);
}

void SSailFrontEnd::Confirm(const FString& Question, const FString& Yes, TFunction<void()> OnYes, const FString& No, TFunction<void()> OnNo)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	ConfirmQuestion = Question;
	ConfirmYes = Yes;
	ConfirmAction = MoveTemp(OnYes);
	ConfirmNo = No;
	ConfirmNoAction = MoveTemp(OnNo);
	Push(ESailScreen::Confirm);
}

SSailFrontEnd::FEntry SSailFrontEnd::Build(ESailScreen S)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	switch (S)
	{
	case ESailScreen::Title:
	case ESailScreen::TitleCareer:
	case ESailScreen::TitleRecords: E = BuildTitle(S); break;
	case ESailScreen::World: E = BuildWorld(); break;
	case ESailScreen::Launch: E = BuildLaunch(); break;
	case ESailScreen::Boat: E = BuildBoat(); break;
	case ESailScreen::Conditions: E = BuildConditions(false); break;
	case ESailScreen::ConditionsInGame: E = BuildConditions(true); break;
	case ESailScreen::Mode: E = BuildMode(); break;
	case ESailScreen::Pause: E = BuildPause(); break;
	case ESailScreen::Settings: E = BuildSettings(); break;
	case ESailScreen::BoatCommands: E = BuildBoatCommands(); break;
	case ESailScreen::Controls: E = BuildControls(); break;
	case ESailScreen::Confirm: E = BuildConfirm(); break;
	case ESailScreen::Briefing: E = BuildBriefing(); break;
	case ESailScreen::Quiz: if (Quiz.Num() == 0) StartQuiz(); E = BuildQuiz(); break;
	case ESailScreen::Credits: E = BuildCredits(); break;
	case ESailScreen::Logbook: E = BuildLogbook(); break;
	case ESailScreen::Career: E = BuildCareer(); break;
	case ESailScreen::Gallery: E = BuildGallery(); break;
	case ESailScreen::FirstLaunch: E = BuildFirstLaunch(); break;
	case ESailScreen::Feedback: E = BuildFeedback(); break;
	case ESailScreen::Customize: E = BuildCustomize(); break;
	case ESailScreen::Components: E = BuildComponents(); break;
	case ESailScreen::Lesson: E = BuildLesson(); break;
	case ESailScreen::Chart: E = BuildChart(); break;
	case ESailScreen::Handbook: E = BuildHandbook(); break;
	}
	E.Screen = S;
	if (bGameMenu && (GameMenuTabIndex(S) != INDEX_NONE || S == ESailScreen::Confirm)) WrapGameMenu(E);
	RefocusChoice = NAME_None;
	return E;
}

void SSailFrontEnd::RebuildKeeping(FName Choice)
{
	RefocusChoice = Choice;
	Stack.Last() = Build(Current());
	Show(Stack.Last(), true);
}

void SSailFrontEnd::KeepFocus(FEntry& E, FName Choice, const TSharedRef<SWidget>& Widget) const
{
	if (RefocusChoice == Choice) E.Focus = Widget;
}

// ---------------------------------------------------------------- 5.1 Title

SSailFrontEnd::FEntry SSailFrontEnd::BuildTitle(ESailScreen Page)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const bool bHome = Page == ESailScreen::Title;
	const bool bCareer = Page == ESailScreen::TitleCareer;
	USailingSettings::Get()->RunFreeSail = bCareer ? 0 : -1;
	const USailSessionSave* Save = USailSessionSave::Get();
	const TSharedRef<SVerticalBox> Menu = SNew(SVerticalBox);
	const auto Utilities = SNew(SHorizontalBox);
	const auto ExitGroup = SNew(SHorizontalBox);
	TSharedPtr<SSailButton> LastDestination;
	TSharedPtr<SWidget> Returning;
	auto Item = [&](const FString& Label, const FString& Sub, FSimpleDelegate Do, bool bEnabled = true)
	{
		// Keep the title's paper focus treatment, with a dark backing for the two lines over bright water.
		const auto Self = MakeShared<TWeakPtr<SSailButton>>();
		auto Colour = [Self](FLinearColor Normal, FLinearColor Focus)
		{
			return TAttribute<FSlateColor>::CreateLambda([Self, Normal, Focus]()
			{
				const auto Row = Self->Pin();
				return FSlateColor(Row && Row->IsFocusedNow() ? Focus : Normal);
			});
		};
		const auto Button = SNew(SSailButton).Look(EButtonLook::MenuRow).OnClicked(Do).IsEnabled(bEnabled).Padding(FMargin(34.f, 12.f, 22.f, 12.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(Txt(Label, EType::MenuItem)).Font(Font(EType::MenuItem)).ColorAndOpacity(Colour(bEnabled ? Fg : Muted, PaperInk)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[ SNew(STextBlock).Text(FText::FromString(Sub)).Font(Font(EType::Ui)).ColorAndOpacity(Colour(Muted, PaperMuted)).AutoWrapText(true) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f)
			[ SNew(STextBlock).Text(FText::FromString(bEnabled ? TEXT("→") : TEXT(""))).Font(Font(EType::Value)).ColorAndOpacity(Colour(Accent, AccentDeep)) ]
		];
		*Self = Button;
		LastDestination = Button;
		Menu->AddSlot().AutoHeight().Padding(0.f, 5.f)
		[ SNew(SBorder).BorderImage(Rounded(PanelSolid.CopyWithNewOpacity(0.94f), RadiusCard, Line, 1.f)).Padding(0.f)[ Button ] ];
		if (!E.Focus && bEnabled) E.Focus = Button;
		return Button;
	};
	auto Open = [this](ESailScreen Screen) { return FSimpleDelegate::CreateLambda([this, Screen]() { Push(Screen); }); };
	auto Start = [this](bool bFree, ESailMode Mode)
	{
		return FSimpleDelegate::CreateLambda([this, bFree, Mode]()
		{
			// Choosing a destination applies only to this sail. Continue retains the saved session's own rules.
			USailingSettings::Get()->RunFreeSail = bFree ? 1 : 0;
			Pending = USailSessionSubsystem::MakeDefault();
			Pending.bFreeSail = SailCareer::IsFreeSail();
			Pending.Mode = Mode;
			Push(ESailScreen::World);
		});
	};
	auto Utility = [&](const FString& Label, ESailScreen Destination)
	{
		const auto Button = SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(20.f, 13.f))
			.OnClicked(Destination == ESailScreen::Confirm ? FSimpleDelegate::CreateLambda([this]() { Pop(); }) : Open(Destination))
			[ SailUI::Text(Label, EType::Button, Fg) ];
		// Moving down enters the footer at its first button. Up works even from the far edge of a wide display.
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationExplicit(EUINavigation::Up, LastDestination);
		Nav->SetNavigationStop(EUINavigation::Down);
		Button->AddMetadata(Nav);
		if (Destination == ESailScreen::TitleRecords)
		{
			const auto Down = MakeShared<FNavigationMetaData>();
			Down->SetNavigationExplicit(EUINavigation::Down, Button);
			LastDestination->AddMetadata(Down);
		}
		const bool bRight = Destination == ESailScreen::Credits || Destination == ESailScreen::Confirm;
		(bRight ? ExitGroup : Utilities)->AddSlot().AutoWidth().Padding(bRight ? 10.f : 0.f, 0.f, bRight ? 0.f : 10.f, 0.f)[ Button ];
		if (TitleReturn == Destination) Returning = Button;
	};
	if (bHome)
	{
		const auto& Progress = SailSaveStore::Progress();
		if (Save->bHasLast)
		{
			const FSailSessionConfig& L = Save->Last;
			const auto& W = SailCatalog::World(L.World);
			const FString Spot = W.Spots.IsValidIndex(L.LaunchSpot) ? W.Spots[L.LaunchSpot].Name : W.Name;
			const bool bFirstJob = ResumesFirstJob(L, Progress);
			const FString Activity = bFirstJob ? FString(TEXT("Your first job")) : L.Mode == ESailMode::Drill
				? FString(DrillName(ESailingDrill(L.DrillIndex + 1))) : L.Mode == ESailMode::Free ? SailCatalog::Boat(L.Boat).Name : USailSessionSubsystem::ModeName(L.Mode);
			const FString Rules = FString::Printf(TEXT("%s · %s\n%s · %s · %s"), *Activity, *Spot, L.bFreeSail ? TEXT("Free Sail") : TEXT("Career"),
				L.bLearningMode ? (L.bLearningTips ? TEXT("Learning with tips") : TEXT("Learning without tips")) : TEXT("Game"), L.bEasy ? TEXT("Easy") : TEXT("Realistic"));
			Item(TEXT("Continue"), Rules, FSimpleDelegate::CreateLambda([this, Save, bFirstJob]()
			{
				if (bFirstJob) { StartFirstJob(Save->Last.bEasy); return; }
				Pending = Save->Last;
				Pending.SceneId.Reset();
				CastOff();
			}));
		}
		const auto Lessons = Item(TEXT("Career"), TEXT("Lessons, medals and certificates"), Open(ESailScreen::TitleCareer));
		const auto Free = Item(TEXT("Free Sail"), USailingSettings::SliceOnly() ? TEXT("Explore the available boats and waters · No medals") : TEXT("All waters and boats · No medals"), Start(true, ESailMode::Free));
		const bool bReturning = Progress.Lessons.Num() || Progress.Checkrides.Num() || Progress.Certificates.Num();
		if (SailCareer::IsFreeSail() && !Save->bHasLast) E.Focus = Free;
		else if (bReturning && !SailCareer::IsFreeSail()) E.Focus = Lessons;
		if (TitleReturn == ESailScreen::TitleCareer) Returning = Lessons;
		if (TitleReturn == ESailScreen::World) Returning = Free;
		if (!USailingSettings::SliceOnly())
		{
			const auto Race = Item(TEXT("Race"), TEXT("Compete against five boats"), Start(false, ESailMode::Race));
			if (TitleReturn == ESailScreen::World && Pending.Mode == ESailMode::Race) Returning = Race;
		}
		Utility(TEXT("Logbook & replays"), ESailScreen::TitleRecords);
		Utility(TEXT("Settings"), ESailScreen::Settings);
		Utility(TEXT("Controls"), ESailScreen::Controls);
		if (USailingSettings::DeveloperTools()) Utility(TEXT("Gallery"), ESailScreen::Gallery);
		Utility(TEXT("Credits"), ESailScreen::Credits);
		Utility(TEXT("Quit"), ESailScreen::Confirm);
	}
	else
	{
		if (bCareer)
		{
			const FCareerProgress Career = SailCareer::Progress();
			FString Sub = TEXT("Lessons, checkrides and certificates");
			for (const FCareerTier& T : FCareerContent::Get().Tiers)
			{
				if (!Career.IsTierOpen(T.Id) || !T.IsReady()) continue;
				Sub = Career.HasCertificate(T.CertificateId) ? T.CertificateName
					: FString::Printf(TEXT("%s · %d of %d lessons"), *T.Name, Career.LessonsAtLeast(T, ECareerMedal::Bronze), T.Lessons.Num());
				if (!Career.HasCertificate(T.CertificateId)) break;
			}
			Item(TEXT("Career lessons"), Sub, Open(ESailScreen::Career));
			const auto Practice = Item(TEXT("Practice sail"), TEXT("Use your unlocked boats and waters"), Start(false, ESailMode::Free));
			if (TitleReturn == ESailScreen::World) Returning = Practice;
		}
		else
		{
			Item(TEXT("Logbook"), TEXT("Your miles, hours and sails"), Open(ESailScreen::Logbook));
			const bool bHasRun = Pawn() && Pawn()->HasLastRun();
			Item(TEXT("Replays"), bHasRun ? TEXT("Watch your last run") : TEXT("Sail a run first"),
				FSimpleDelegate::CreateLambda([this]() { if (ASailboatPawn* P = Pawn(); P && P->HasLastRun()) { P->WatchLastRun(); Close(); } }), bHasRun);
		}
		Item(TEXT("Back"), TEXT("Return to the main menu"), FSimpleDelegate::CreateLambda([this]() { Pop(); }));
	}
	if (Returning) E.Focus = Returning;
	TitleReturn.Reset();
	const FLinearColor LogoShadow = Ink.CopyWithNewOpacity(0.7f);
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 30.f)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(650.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(TEXT("READY\nABOUT"))).Font(Font(EType::Logo)).ColorAndOpacity(Fg).LineHeightPercentage(0.78f)
						.ShadowOffset(FVector2D(2.f, 3.f)).ShadowColorAndOpacity(LogoShadow) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 6.f, 0.f, 34.f)[ SNew(STextBlock).Text(FText::FromString(TEXT("SAILING")))
						.Font([] { FSlateFontInfo F = Font(EType::Eyebrow); F.LetterSpacing = 320; return F; }()).ColorAndOpacity(Fg)
						.ShadowOffset(FVector2D(1.f, 1.5f)).ShadowColorAndOpacity(LogoShadow) ]
					+ SVerticalBox::Slot().AutoHeight()[ Menu ]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 86.f)
		[
			SNew(SHorizontalBox).Visibility(bHome ? EVisibility::Visible : EVisibility::Collapsed)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[ Utilities ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ ExitGroup ]
		];
	const FString Stamp = SailCatalog::BuildStamp();
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("Esc"), TEXT("B"), bHome ? TEXT("Quit") : TEXT("Back")) },
		Stamp.IsEmpty() ? FString() : TEXT("Build ") + Stamp);
	return E;
}

// ---------------------------------------------------------------- 5.2 World

namespace SailFrontEndImpl
{
	// This state belongs to one visit. Only the explicit start button commits a world or changes the run's access.
	struct FWaterPreview
	{
		const SailCatalog::FWorld* World = nullptr;
		FString Summary, Highlight, Requirement, Facts;
		TSharedPtr<FSlateBrush> Art;
		TWeakPtr<SWidget> Row;
	};

	struct FWaterBrowser
	{
		TArray<FWaterPreview> Places;
		int32 Selected = 0;
		bool bFree = false, bDetails = false;
		const FWaterPreview& Place() const { return Places[Selected]; }
		bool Locked() const { return !bFree && !Place().Requirement.IsEmpty(); }
		void Select(int32 I)
		{
			if (Selected != I) bDetails = false;
			Selected = I;
		}
	};

	FWaterPreview WaterPreview(const SailCatalog::FWorld& W, const FCareerProgress& Career)
	{
		FWaterPreview P;
		P.World = &W;
		P.Requirement = Career.WorldLockReason(W.Id);
		if (P.Requirement == TEXT("Not in the career yet")) P.Requirement = TEXT("Outside Career");
		// The 16:9 loading stills have room for the horizon and hull below the sails.
		// Galveston and the continuous coast share an art set, so use different views of the bay.
		const int32 Still = W.Index == 0 ? 4 : W.Index == 4 ? 0 : W.Index == 3 ? 2 : 1;
		P.Art = TextureBrush(W.LoadingTextures.IsValidIndex(Still) ? W.LoadingTextures[Still] : W.CardTexture);
		if (W.Index == 0)
		{
			P.Summary = TEXT("Learn to leave the dock at Lakeside Yacht Club, then practice tacking on open water.");
			P.Highlight = TEXT("6 Day Sailor lessons");
		}
		else if (W.Index == 1)
		{
			P.Summary = TEXT("Cross the Houston Ship Channel in traffic or head out through the Galveston jetties toward Freeport.");
			P.Highlight = TEXT("45 nm Gulf passage");
		}
		else if (W.Index == 3)
		{
			P.Summary = TEXT("Leave the Vieux-Port, round the Frioul islands and sail past the limestone cliffs to Cassis.");
			P.Highlight = TEXT("18 nm coastal passage");
		}
		else
		{
			P.Summary = TEXT("Sail from Clear Lake through Bolivar Roads to Freeport in one continuous voyage.");
			P.Highlight = TEXT("105 km along the coast");
		}
		TArray<FString> Facts;
		for (const auto& Fact : W.Facts) Facts.Add(Fact.Key + TEXT(" ") + Fact.Value);
		P.Facts = FString::Join(Facts, TEXT("   ·   ")).Replace(TEXT("′"), TEXT("'"));
		return P;
	}
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildWorld()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const auto Browse = MakeShared<FWaterBrowser>();
	const int32 Forced = USailingSettings::FreeSailArg();
	Browse->bFree = Forced < 0 ? Pending.bFreeSail : Forced != 0;
	const FCareerProgress Career(FCareerContent::Get(), SailSaveStore::Progress(), false);
	// World() maps only the Gulf passage to Galveston. The list position is independent of the save ID.
	const FString InitialId = SailCatalog::World(Pending.World).Id;
	for (const auto& W : SailCatalog::Worlds())
	{
		if (!SailCatalog::InSliceWorld(W.Index)) continue;
		if (InitialId == W.Id) Browse->Selected = Browse->Places.Num();
		Browse->Places.Add(WaterPreview(W, Career));
	}
	auto Label = [Browse](auto Get)
	{
		return TAttribute<FText>::CreateLambda([Browse, Get]() { return FText::FromString(Get(*Browse)); });
	};
	const auto List = SNew(SVerticalBox);
	const auto Access = SNew(SHorizontalBox);
	const auto BackToList = FNavigationDelegate::CreateLambda([Browse](EUINavigation) { return Browse->Place().Row.Pin(); });
	for (bool bFree : { false, true })
	{
		const auto Button = SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(26.f, 14.f))
			.IsEnabled(Forced < 0 || bFree == Browse->bFree)
			.IsSelected_Lambda([Browse, bFree]() { return bFree == Browse->bFree; })
			.OnClicked_Lambda([Browse, bFree]() { Browse->bFree = bFree; })
			[ TextAttr(FText::FromString(bFree ? TEXT("Free Sail") : TEXT("Career")), EType::Button,
				TAttribute<FSlateColor>::CreateLambda([Browse, bFree]() { return FSlateColor(bFree == Browse->bFree ? PaperInk : Fg); })) ];
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationCustom(EUINavigation::Down, EUINavigationRule::Custom, BackToList);
		Button->AddMetadata(Nav);
		Access->AddSlot().AutoWidth().Padding(8.f, 0.f)[ Button ];
	}
	const auto Details = SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(20.f, 14.f))
		.OnClicked_Lambda([Browse]() { Browse->bDetails = !Browse->bDetails; })
		[ TextAttr(Label([](const FWaterBrowser& B) { return B.bDetails ? TEXT("Overview") : TEXT("Details"); }), EType::Button, FSlateColor(Fg)) ];
	const auto Start = SNew(SSailButton).Look(EButtonLook::Primary).Padding(FMargin(26.f, 14.f))
		.IsEnabled_Lambda([Browse, Forced]() { return !Browse->Locked() || Forced != 0; })
		.OnClicked_Lambda([this, Browse]()
		{
			if (Browse->Locked()) { Browse->bFree = true; return; }
			const int32 Index = Browse->Place().World->Index;
			if (SailCatalog::World(Pending.World).Index != Index || Pending.bFreeSail != Browse->bFree)
			{
				if (SailCatalog::World(Pending.World).Index != Index) Pending.LaunchSpot = 0;
				Pending.LessonId.Reset();
			}
			Pending.World = Index;
			Pending.bFreeSail = Browse->bFree;
			USailingSettings::Get()->RunFreeSail = Browse->bFree ? 1 : 0;
			if (Pending.Mode == ESailMode::Passage && (!USailSessionSubsystem::HasPassage(Index) ||
				(Index == 1 && !SailCareer::Progress().IsWorldOpen(FSailSave::WorldId(2))))) Pending.Mode = ESailMode::Free;
			Push(ESailScreen::Launch);
		})
		[ TextAttr(Label([Forced](const FWaterBrowser& B) { return !B.Locked() ? TEXT("Choose start  →") : Forced == 0 ? TEXT("Locked") : TEXT("Try in Free Sail"); }), EType::Button, FSlateColor(AccentInk)) ];
	const auto DetailsNav = MakeShared<FNavigationMetaData>();
	DetailsNav->SetNavigationCustom(EUINavigation::Left, EUINavigationRule::Custom, BackToList);
	DetailsNav->SetNavigationExplicit(EUINavigation::Right, Start);
	Details->AddMetadata(DetailsNav);
	const auto StartNav = MakeShared<FNavigationMetaData>();
	StartNav->SetNavigationExplicit(EUINavigation::Left, Details);
	Start->AddMetadata(StartNav);

	for (int32 I = 0; I < Browse->Places.Num(); ++I)
	{
		FWaterPreview& Place = Browse->Places[I];
		auto Colour = [Browse, I](FLinearColor Light, FLinearColor Dark)
		{
			return TAttribute<FSlateColor>::CreateLambda([Browse, I, Light, Dark]() { return FSlateColor(Browse->Selected == I ? Dark : Light); });
		};
		const auto Row = SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(26.f, 16.f))
			.IsSelected_Lambda([Browse, I]() { return Browse->Selected == I; })
			.OnFocused_Lambda([Browse, I]() { if (!SailUI::MouseIsActive()) Browse->Select(I); })
			.OnClicked_Lambda([Browse, I, Start, Details]()
			{
				Browse->Select(I);
				if (!SailUI::MouseIsActive()) FSlateApplication::Get().SetUserFocus(0, Start->IsEnabledNow() ? Start : Details, EFocusCause::Navigation);
			})
			[
				SNew(SBox).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ TextAttr(FText::FromString(Place.World->Name), EType::CardTitleM, Colour(Fg, PaperInk), true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
					[ TextAttr(Label([I](const FWaterBrowser& B)
						{
							const auto& P = B.Places[I];
							return !B.bFree && !P.Requirement.IsEmpty() ? TEXT("Locked  ·  ") + P.World->Tagline : P.World->Tagline;
						}), EType::Ui, Colour(Muted, PaperMuted), true) ]
				]
			];
		Place.Row = Row;
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationExplicit(EUINavigation::Right, Forced == 0 && !Place.Requirement.IsEmpty() ? Details : Start);
		if (I == 0) Nav->SetNavigationExplicit(EUINavigation::Up, Access->GetChildren()->GetChildAt(Forced == 1 ? 1 : 0));
		Row->AddMetadata(Nav);
		List->AddSlot().FillHeight(1.f).Padding(0.f, I ? 16.f : 0.f, 0.f, 0.f)[ Row ];
		if (I == Browse->Selected) E.Focus = Row;
	}

	const auto Photo = SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
		[ SNew(SScaleBox).Stretch(EStretch::ScaleToFill).HAlign(HAlign_Center).VAlign(VAlign_Bottom)
			[ SNew(SImage).DesiredSizeOverride(FVector2D(1600.f, 900.f)).Image_Lambda([Browse]() { return Browse->Place().Art.Get(); }) ] ];
	TSharedRef<SVerticalBox> Info = SNew(SVerticalBox);
	{
		const FScopedPaper PaperScope;
		Info->AddSlot().AutoHeight()[ TextAttr(Label([](const FWaterBrowser& B) { return B.Place().Highlight.ToUpper(); }), EType::Eyebrow, FSlateColor(Accent)) ];
		Info->AddSlot().AutoHeight().Padding(0.f, 6.f)[ TextAttr(Label([](const FWaterBrowser& B) { return B.Place().World->Name; }), EType::CardTitle, FSlateColor(Fg)) ];
		Info->AddSlot().AutoHeight()[ TextAttr(Label([](const FWaterBrowser& B) { return B.bDetails ? B.Place().World->Description : B.Place().Summary; }), EType::Ui, FSlateColor(Fg), true) ];
		Info->AddSlot().AutoHeight()[ SNew(SBox).Padding(0.f, 12.f, 0.f, 0.f).Visibility_Lambda([Browse]() { return Browse->bDetails ? EVisibility::Visible : EVisibility::Collapsed; })
			[ TextAttr(Label([](const FWaterBrowser& B) { return B.Place().Facts; }), EType::Small, FSlateColor(Muted), true) ] ];
		Info->AddSlot().AutoHeight().Padding(0.f, 16.f)[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(PaperLine, 0.f)).Padding(0.f) ] ];
		Info->AddSlot().AutoHeight()[ TextAttr(Label([Forced](const FWaterBrowser& B) -> FString
			{
				if (B.Locked()) return B.Place().Requirement + (Forced == 0 ? TEXT("") : TEXT("  ·  Free Sail earns no medals"));
				return B.bFree ? TEXT("Free Sail  ·  All boats open  ·  No medals") : TEXT("Career  ·  Unlocked boats and waters");
			}), EType::Ui, FSlateColor(Accent), true) ];
	}
	Info->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Details ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Start ]
	];
	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).HeightOverride(830.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 28.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[ Header(TEXT("New sail  ·  1 of 5"), TEXT("Choose your waters"), 0) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Access ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.39f).Padding(0.f, 0.f, 32.f, 0.f)[ List ]
					+ SHorizontalBox::Slot().FillWidth(0.61f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)[ Photo ]
						+ SVerticalBox::Slot().AutoHeight()[ PaperSheet(Info, FMargin(30.f, 22.f), RadiusCard, Paper, PaperLine) ]
					]
				]
			]
		]
	];
	E.Footer = PromptBar({ Prompt(TEXT("↑ ↓"), TEXT("D-pad"), TEXT("Browse")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, TEXT("Preview any location"));
	return E;
}

// ---------------------------------------------------------------- 5.3 Launch spot

namespace SailFrontEndImpl
{
	struct FLaunchPreview
	{
		int32 Index = 0;
		TArray<TWeakPtr<SWidget>> Rows;
	};

	// Keep a single keyboard navigation path through the list. Chart pins are mouse shortcuts to those same rows.
	class SLaunchChart : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLaunchChart) {}
			SLATE_ARGUMENT(const SailCatalog::FWorld*, World)
			SLATE_ARGUMENT(TSharedPtr<FLaunchPreview>, Preview)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			Preview = Args._Preview;
			const auto& World = *Args._World;
			SetClipping(EWidgetClipping::ClipToBounds);
			// The continuous Texas coast spans two chart sheets with different projection origins.
			const bool bCoast = World.Index == 4;
			Charts.Add(TextureBrush(World.MapTexture));
			if (bCoast) Charts.Add(TextureBrush(SailCatalog::MiniMap(2).Texture));
			for (const auto& Spot : World.Spots)
			{
				const bool bGulf = bCoast && SailCatalog::Spots(2).ContainsByPredicate([&](const auto& S) { return S.Id == Spot.Id; });
				const int32 Frame = bCoast ? (bGulf ? 2 : 1) : World.Index;
				const auto& Grid = SailCatalog::MiniMap(Frame);
				const auto XY = bCoast ? SailCatalog::Anchor(Frame).ToMap({Spot.Lat, Spot.Lon}) : Sailing::FMapPoint{Spot.North, Spot.East};
				Pins.Add({bGulf ? 1 : 0, FVector2f(XY.East - Grid.GridEast, Grid.GridNorth + Grid.GridHeightM - XY.North),
					FVector2f(Grid.GridWidthM, Grid.GridHeightM)});
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(900.f, 460.f); }

		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			const FVector2f At(G.AbsoluteToLocal(Event.GetScreenSpacePosition()));
			for (const auto& Pin : Layout(G))
			{
				if ((Pin.Center - At).Size() > Radius) continue;
				Preview->Index = Pin.Index;
				if (auto Row = Preview->Rows[Pin.Index].Pin()) return FReply::Handled().SetUserFocus(Row.ToSharedRef(), EFocusCause::Mouse);
			}
			return FReply::Unhandled();
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			const auto& Current = Pins[Preview->Index];
			const auto Tint = Style.GetColorAndOpacityTint();
			const auto View = FrameFor(G);
			FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Current.Grid * View.Scale, FSlateLayoutTransform(View.Offset)),
				Charts[Current.Sheet].Get(), ESlateDrawEffect::None, Tint);
			auto Number = Font(EType::Value);
			Number.Size = 18;
			const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			for (const auto& Pin : Layout(G))
			{
				const bool bActive = Pin.Index == Preview->Index;
				if (Pin.Point != Pin.Center)
				{
					FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), {Pin.Point, Pin.Center}, ESlateDrawEffect::None, Ink * Tint, true, 2.f);
					FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2f(8.f), FSlateLayoutTransform(Pin.Point - FVector2f(4.f))),
						Rounded(Ink, 4.f), ESlateDrawEffect::None, Tint * Ink);
				}
				FSlateDrawElement::MakeBox(Out, Layer + 2, G.ToPaintGeometry(FVector2f(Radius * 2.f), FSlateLayoutTransform(Pin.Center - FVector2f(Radius))),
					Rounded(bActive ? Accent : Ink, Radius, bActive ? Ink : Paper, bActive ? 3.f : 2.f), ESlateDrawEffect::None, Tint * (bActive ? Accent : Ink));
				const FString Text = FString::FromInt(Pin.Index + 1);
				const FVector2f Size(Measure->Measure(Text, Number));
				FSlateDrawElement::MakeText(Out, Layer + 3, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pin.Center - Size * 0.5f)),
					Text, Number, ESlateDrawEffect::None, (bActive ? AccentInk : Fg) * Tint);
			}
			return Layer + 3;
		}

	private:
		static constexpr float Radius = 22.f;
		struct FPin { int32 Sheet; FVector2f Point, Grid; };
		struct FMarker { int32 Index; FVector2f Point, Center; };
		struct FFrame { float Scale; FVector2f Offset; };
		TArray<FPin> Pins;
		TArray<TSharedPtr<FSlateBrush>> Charts;
		TSharedPtr<FLaunchPreview> Preview;

		FFrame FrameFor(const FGeometry& G) const
		{
			const FVector2f Size(G.GetLocalSize());
			const auto& Pin = Pins[Preview->Index];
			const float Scale = FMath::Max(Size.X / Pin.Grid.X, Size.Y / Pin.Grid.Y);
			const FVector2f Offset = Size * 0.5f - Pin.Point * Scale;
			const FVector2f Min = Size - Pin.Grid * Scale;
			return {Scale, {FMath::Clamp(Offset.X, Min.X, 0.f), FMath::Clamp(Offset.Y, Min.Y, 0.f)}};
		}

		// Paint and hit-test the same circles. Keep the selected pin in place, then separate its neighbours.
		TArray<FMarker, TInlineAllocator<12>> Layout(const FGeometry& G) const
		{
			const FVector2f Size(G.GetLocalSize());
			const FFrame View = FrameFor(G);
			TArray<FMarker, TInlineAllocator<12>> Markers;
			for (int32 N = 0; N < Pins.Num(); ++N)
			{
				const int32 I = (Preview->Index + N) % Pins.Num();
				if (Pins[I].Sheet != Pins[Preview->Index].Sheet) continue;
				const FVector2f Point = Pins[I].Point * View.Scale + View.Offset;
				if (Point.X < 0 || Point.Y < 0 || Point.X > Size.X || Point.Y > Size.Y) continue;
				const FVector2f Base(FMath::Clamp(Point.X, Radius, Size.X - Radius), FMath::Clamp(Point.Y, Radius, Size.Y - Radius));
				for (int32 K = 0; K <= 24; ++K)
				{
					const float Angle = K * PI / 4.f;
					const FVector2f Center = Base + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * (2.f * Radius + 5.f) * ((K + 7) / 8);
					if (Center.X < Radius || Center.Y < Radius || Center.X > Size.X - Radius || Center.Y > Size.Y - Radius) continue;
					if (Markers.ContainsByPredicate([&](const FMarker& M) { return (M.Center - Center).Size() < 2.f * Radius + 3.f; })) continue;
					Markers.Add({I, Point, Center});
					break;
				}
			}
			return Markers;
		}
	};
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildLaunch()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const auto& W = SailCatalog::World(Pending.World);
	const auto Back = ActionButton(TEXT("Back"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false);
	E.Footer = PromptBar({Prompt(TEXT("↑ ↓"), TEXT("D-pad"), TEXT("Browse")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back"))}, TEXT("Step 2 of 5"));
	if (W.Spots.IsEmpty())
	{
		E.Focus = Back;
		E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[ PanelBox(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("No starting points available"), EType::CardTitle, Fg) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f)[ Back ]) ];
		return E;
	}
	const auto Preview = MakeShared<FLaunchPreview>();
	Preview->Index = W.Spots.IsValidIndex(Pending.LaunchSpot) ? Pending.LaunchSpot : 0;
	const auto Next = ActionButton(TEXT("Choose boat  →"), FSimpleDelegate::CreateLambda([this, Preview]()
	{
		Pending.LaunchSpot = Preview->Index;
		Push(ESailScreen::Boat);
	}));
	const auto List = SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(12.f);
	for (int32 I = 0; I < W.Spots.Num(); ++I)
	{
		const auto& Spot = W.Spots[I];
		auto Colour = [Preview, I](FLinearColor Normal, FLinearColor Active)
		{
			return TAttribute<FSlateColor>::CreateLambda([Preview, I, Normal, Active]() { return FSlateColor(Preview->Index == I ? Active : Normal); });
		};
		const auto Row = SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(18.f, 14.f))
			.IsSelected_Lambda([Preview, I]() { return Preview->Index == I; })
			.OnFocused_Lambda([Preview, I]() { if (!MouseIsActive()) Preview->Index = I; })
			.OnClicked_Lambda([Preview, I, Next]()
			{
				Preview->Index = I;
				if (!MouseIsActive()) FSlateApplication::Get().SetUserFocus(0, Next, EFocusCause::Navigation);
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[
					SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)
					[ SNew(SBorder).BorderImage_Lambda([Preview, I]() { return Rounded(Preview->Index == I ? Accent : Ink, 20.f); })
						.HAlign(HAlign_Center).VAlign(VAlign_Center)[ TextAttr(FText::AsNumber(I + 1), EType::Value, Colour(Fg, AccentInk)) ] ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ TextAttr(FText::FromString(Spot.Name), EType::Button, Colour(Fg, PaperInk), true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ TextAttr(FText::FromString(Spot.Detail), EType::Small, Colour(Muted, PaperMuted)) ]
				]
			];
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationExplicit(EUINavigation::Right, Next);
		Row->AddMetadata(Nav);
		List->AddSlot().Padding(6.f, 6.f, 14.f, 6.f)[ Row ];
		Preview->Rows.Add(Row);
		if (I == Preview->Index) E.Focus = Row;
	}
	const auto ReturnToList = FNavigationDelegate::CreateLambda([Preview](EUINavigation) { return Preview->Rows[Preview->Index].Pin(); });
	for (const auto& Button : {Next, Back})
	{
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationCustom(EUINavigation::Up, EUINavigationRule::Custom, ReturnToList);
		if (Button == Back) Nav->SetNavigationCustom(EUINavigation::Left, EUINavigationRule::Custom, ReturnToList);
		Button->AddMetadata(Nav);
	}
	const auto Info = SNew(SVerticalBox);
	{
		const FScopedPaper PaperScope;
		Info->AddSlot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([Preview, &W]()
			{ return FText::FromString(W.Spots[Preview->Index].StartType.ToUpper()); }), EType::Eyebrow, FSlateColor(Accent)) ];
		Info->AddSlot().AutoHeight().Padding(0.f, 6.f)[ TextAttr(TAttribute<FText>::CreateLambda([Preview, &W]()
			{ return FText::FromString(W.Spots[Preview->Index].Name); }), EType::CardTitleM, FSlateColor(Fg), true) ];
		Info->AddSlot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([Preview, &W]()
			{
				const auto& Spot = W.Spots[Preview->Index];
				const auto* Units = USailingSettings::Get();
				FString Detail = FString::Printf(TEXT("Heading %03.0f°"), Spot.Heading);
				if (Spot.DepthM >= 0.0) Detail += FString::Printf(TEXT("   ·   Water depth %.1f %s"), Units->DepthIn(Spot.DepthM), Units->DepthUnit());
				return FText::FromString(Detail);
			}), EType::Ui, FSlateColor(Muted), true) ];
	}
	Info->AddSlot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Back ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Next ]
	];
	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).HeightOverride(830.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)[ Header(W.Name, TEXT("Choose a starting point"), 0) ]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.39f).Padding(0.f, 0.f, 24.f, 0.f)[ List ]
					+ SHorizontalBox::Slot().FillWidth(0.61f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)[ SNew(SLaunchChart).World(&W).Preview(Preview) ]
						+ SVerticalBox::Slot().AutoHeight()[ PaperSheet(Info, FMargin(30.f, 22.f), RadiusCard, Paper, PaperLine) ]
					]
				]
			]
		]
	];
	return E;
}

// ---------------------------------------------------------------- 5.4 Boat

SSailFrontEnd::FEntry SSailFrontEnd::BuildBoat()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	// Preview the fleet in the live showroom. Only the action buttons commit the preview.
	const FCareerProgress Career = SailCareer::Progress();
	const auto& Fleet = SailCatalog::Boats();
	auto InStrip = [](int32 T) { return T != int32(Sailing::EBoatType::Maxi) && SailCatalog::InSliceBoat(T) && !SailCatalog::IsWithdrawnBoat(T); };
	if (!Fleet.ContainsByPredicate([&](const auto& B) { return B.Type == Pending.Boat && InStrip(B.Type); })
		|| !Career.IsBoatOpen(FSailSave::BoatId(Pending.Boat))) Pending.Boat = 0;
	FocusedBoat = Pending.Boat;
	bViewMode = false;
	BoatCards.Reset();
	BoatCardTypes.Reset();
	auto Cur = [this]() -> const SailCatalog::FBoat& { return SailCatalog::Boat(FocusedBoat); };
	auto Attr = [Cur](TFunction<FString(const SailCatalog::FBoat&)> F) { return TAttribute<FText>::CreateLambda([Cur, F]() { return FText::FromString(F(Cur())); }); };
	// The launch and career are fixed until this screen is rebuilt. Resolve restrictions once per hull.
	const auto Reasons = MakeShared<TMap<int32, FString>>();
	TMap<int32, FString> Status;
	TArray<FString> StripNames;
	auto Handling = [](const SailCatalog::FBoat& B)
	{
		static const TCHAR* Ratings[] = { TEXT("Easy"), TEXT("Forgiving"), TEXT("Moderate"), TEXT("Challenging"), TEXT("Demanding") };
		return FString(Ratings[FMath::Clamp(B.Handling, 1, 5) - 1]);
	};
	for (const auto& B : Fleet)
	{
		if (!InStrip(B.Type)) continue;
		StripNames.Add(B.Name);
		const FString Certificate = Career.BoatLockReason(FSailSave::BoatId(B.Type));
		const bool bLocked = !Certificate.IsEmpty();
		const FString Reason = bLocked ? Certificate : SailCatalog::DepthLockReason(Pending.World, Pending.LaunchSpot, B.Type);
		Reasons->Add(B.Type, Reason);
		Status.Add(B.Type, bLocked ? FString(TEXT("Locked")) : Reason.IsEmpty() ? Handling(B)
			: SailCatalog::DepthLockLabel(Pending.World, Pending.LaunchSpot, B.Type));
	}
	auto LockOf = [Reasons](int32 T) -> const FString& { return Reasons->FindChecked(T); };
	auto Panels = [this]() { return bViewMode ? EVisibility::Hidden : EVisibility::Visible; };

	auto Available = [this, LockOf]() { return LockOf(FocusedBoat).IsEmpty(); };
	const auto Next = ActionButton(TEXT("Set conditions  →"), FSimpleDelegate::CreateLambda([this, Available]()
	{
		if (bViewMode || !Available()) return;
		if (Pending.Boat != FocusedBoat) Pending.LessonId.Reset();
		Pending.Boat = FocusedBoat;
		Push(ESailScreen::Conditions);
	}));
	const auto Back = ActionButton(TEXT("Back"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false);
	const auto Customize = ActionButton(TEXT("Customize"), FSimpleDelegate::CreateLambda([this, Available]()
	{
		if (Available()) OpenCustomize(FocusedBoat);
	}), false);
	// Keep an equal type size across the fleet, including the longest ship names.
	const auto Strip = SNew(SHorizontalBox);
	const FSlateFontInfo CardNameFont = FitFontAll(Font(EType::Label), StripNames, 134.f, 1, 11.f);
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
	[ SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([this]() { StepBoat(-1); })[ KeyCap(TEXT("Q"), TEXT("LB")) ] ];
	for (const SailCatalog::FBoat& B : Fleet)
	{
		const int32 T = B.Type;
		if (!InStrip(T)) continue;
		const bool bAvailable = LockOf(T).IsEmpty();
		const FString CardStatus = Status.FindChecked(T);
		TSharedRef<SSailButton> Card = SNew(SSailButton).Padding(FMargin(8.f, 6.f))
			.IsSelected_Lambda([this, T]() { return FocusedBoat == T; })
			.OnFocused_Lambda([this, T]() { if (!MouseIsActive()) FocusedBoat = T; })
			.OnClicked_Lambda([this, T, Next, bAvailable]()
			{
				FocusedBoat = T;
				if (!MouseIsActive() && !bViewMode && bAvailable)
					FSlateApplication::Get().SetUserFocus(0, Next, EFocusCause::Navigation);
			})
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(SBox).WidthOverride(120.f).HeightOverride(50.f)[ SNew(SBoatIcon).Type(T) ] ]
			// (One size for every card's name, CardNameFont; the scale box is the backstop for a card squeezed narrower than its
			// icon. One line, so every card's status line stays level.)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)
				[
					SNew(STextBlock).Text(FText::FromString(B.Name)).Font(CardNameFont)
						.ColorAndOpacity(SailUI::OnSurface(bAvailable ? Fg : Muted))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)
				[
				// Her meshes loading (brief section 5's spinner), the career lock, or why she can't start from this spot.
				TextAttr(TAttribute<FText>::CreateLambda([this, T, CardStatus]()
				{
					const ASailboatPawn* P = Pawn();
					if (P && P->GetShowroomLoadingType() == T)
					{
						static const TCHAR* Dots[] = { TEXT("Loading ·"), TEXT("Loading · ·"), TEXT("Loading · · ·") };
						return FText::FromString(Dots[int32(FPlatformTime::Seconds() * 4.0) % 3]);
					}
					return FText::FromString(CardStatus);
				}), EType::Small, FSlateColor(Muted))
				]
			]
		];
		const auto Nav = MakeShared<FNavigationMetaData>();
		if (bAvailable) Nav->SetNavigationExplicit(EUINavigation::Up, Next);
		else Nav->SetNavigationExplicit(EUINavigation::Up, Back);
		Card->AddMetadata(Nav);
		BoatCards.Add(Card);
		BoatCardTypes.Add(T);
		Strip->AddSlot().FillWidth(1.f).Padding(4.f, 0.f)[ Card ];
		if (T == Pending.Boat) E.Focus = Card;
	}
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
	[ SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([this]() { StepBoat(1); })[ KeyCap(TEXT("E"), TEXT("RB")) ] ];

	const auto ReturnToFleet = FNavigationDelegate::CreateLambda([this](EUINavigation) -> TSharedPtr<SWidget>
	{
		const int32 Index = BoatCardTypes.IndexOfByKey(FocusedBoat);
		return BoatCards.IsValidIndex(Index) ? BoatCards[Index] : nullptr;
	});
	for (const auto& Button : {Back, Customize})
	{
		const auto Nav = MakeShared<FNavigationMetaData>();
		Nav->SetNavigationCustom(EUINavigation::Down, EUINavigationRule::Custom, ReturnToFleet);
		Button->AddMetadata(Nav);
	}

	// Keep the silhouette clear between the boat's profile and the sailing data.
	constexpr float NameWidth = 430.f;
	const auto NameFont = FitFontAll(Font(EType::ScreenTitle), StripNames, NameWidth - 50.f, 1, 20.f);
	TSharedPtr<SWidget> Profile;
	{
		const FScopedPaper PaperScope;
		Profile = PaperSheet(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ TextAttr(Attr([](const auto& B) { return B.TypeLine.ToUpper(); }), EType::Eyebrow, FSlateColor(Accent)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 12.f)
			[ SNew(STextBlock).Text(Attr([](const auto& B) { return B.Name; })).Font(NameFont).ColorAndOpacity(PaperInk) ]
			+ SVerticalBox::Slot().AutoHeight()
			[ SNew(SBox).Visibility_Lambda([this]() { return FocusedBoat == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
				.HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 12.f)[ Pill(TEXT("Your lesson boat"), true) ] ]
			+ SVerticalBox::Slot().AutoHeight()[ TextAttr(Attr([](const auto& B) { return B.Description; }), EType::Ui, FSlateColor(Fg), true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
			[ TextAttr(Attr([](const auto& B) { return FString::Join(B.Flags, TEXT("   ·   ")).ToUpper(); }), EType::Label, FSlateColor(Muted), true) ],
			FMargin(24.f), RadiusCard, Paper, PaperLine);
	}
	const auto Data = SNew(SVerticalBox);
	auto Stat = [&](const FString& Label, TFunction<FString(const SailCatalog::FBoat&)> Value)
	{
		Data->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ SailUI::Text(Label, EType::Ui, Muted) ]
			+ SHorizontalBox::Slot().AutoWidth()[ TextAttr(Attr(Value), EType::Value, FSlateColor(Fg)) ]
		];
	};
	Stat(TEXT("Handling"), Handling);
	Stat(TEXT("Close-hauled"), [](const auto& B) { return B.CloseHauled; });
	Data->AddSlot().AutoHeight()[ SailUI::Text(TEXT("Boat speed in 12 kn of true wind"), EType::Small, Muted, true) ];
	Data->AddSlot().AutoHeight().Padding(0.f, 16.f)[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(Line, 0.f)) ] ];
	Stat(TEXT("Length"), [](const auto& B) { return B.Length; });
	Stat(TEXT("Beam"), [](const auto& B) { return B.Beam; });
	Stat(TEXT("Draft"), [](const auto& B) { return B.Draft; });
	Stat(TEXT("Weight"), [](const auto& B) { return B.Weight; });
	// Give the reason in place of unavailable actions, with a way back to the launch selector.
	Data->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 10.f)
	[
		SNew(SBox).Visibility_Lambda([Available]() { return Available() ? EVisibility::Visible : EVisibility::Collapsed; })[ Next ]
	];
	Data->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 10.f)
	[
		SNew(SBox).Visibility_Lambda([Available]() { return Available() ? EVisibility::Collapsed : EVisibility::Visible; })
		[ TextAttr(Attr([LockOf](const auto& B) { return LockOf(B.Type); }), EType::Small, FSlateColor(Accent), true) ]
	];
	Data->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Back ]
		+ SHorizontalBox::Slot().AutoWidth()
		[ SNew(SBox).Padding(10.f, 0.f, 0.f, 0.f).Visibility_Lambda([Available, bCustomize = CustomizeEnabled()]()
			{ return bCustomize && Available() ? EVisibility::Visible : EVisibility::Collapsed; })[ Customize ] ]
	];

	// Under the boat: where the camera stands, the turn buttons for the mouse, the auto spin switch, the reset.
	auto ViewName = [this]() -> FText
	{
		const ASailboatPawn* P = Pawn();
		const float B = P ? P->GetShowroomViewBearing() : 135.f;
		const float A = FMath::Abs(B);
		const TCHAR* Side = B >= 0.f ? TEXT("starboard") : TEXT("port");
		const FString Where = A < 22.5f ? FString(TEXT("ahead")) : (A > 157.5f ? FString(TEXT("astern"))
			: FString::Printf(TEXT("%s %s"), Side, A < 67.5f ? TEXT("bow") : (A < 112.5f ? TEXT("beam") : TEXT("quarter"))));
		return FText::FromString(FString::Printf(TEXT("View from %s"), *Where));
	};
	TSharedRef<SWidget> Orbit = SNew(SBox).Visibility_Lambda(Panels)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 4.f)).OnClicked_Lambda([this]() { if (ASailboatPawn* P = Pawn()) P->ShowroomLook(FVector2D(-30.0, 0.0)); })[ SailUI::Text(TEXT("←"), EType::Ui, Fg) ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f)[ SNew(SBox).MinDesiredWidth(230.f).HAlign(HAlign_Center)[ TextAttr(TAttribute<FText>::CreateLambda(ViewName), EType::Label, FSlateColor(Fg)) ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 4.f)).OnClicked_Lambda([this]() { if (ASailboatPawn* P = Pawn()) P->ShowroomLook(FVector2D(30.0, 0.0)); })[ SailUI::Text(TEXT("→"), EType::Ui, Fg) ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 6.f, 0.f)
		[
			SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(12.f, 4.f))
				.IsSelected_Lambda([this]() { const ASailboatPawn* P = Pawn(); return P && P->GetShowroomAutoSpin(); })
				.OnClicked_Lambda([this]() { if (ASailboatPawn* P = Pawn()) P->SetShowroomAutoSpin(!P->GetShowroomAutoSpin()); })
			[ TextAttr(TAttribute<FText>::CreateLambda([this]() { const ASailboatPawn* P = Pawn(); return FText::FromString(P && P->GetShowroomAutoSpin() ? TEXT("Auto spin on") : TEXT("Auto spin off")); }), EType::Label,
				TAttribute<FSlateColor>::CreateLambda([this]() { const ASailboatPawn* P = Pawn(); return FSlateColor(P && P->GetShowroomAutoSpin() ? Ink : Fg); })) ]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
		[ SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 4.f)).OnClicked_Lambda([this]() { if (ASailboatPawn* P = Pawn()) P->ShowroomResetView(); })[ SailUI::Text(TEXT("Reset view"), EType::Label, Fg) ] ]
	];

	const auto& W = SailCatalog::World(Pending.World);
	const FString Location = W.Spots.IsValidIndex(Pending.LaunchSpot) ? W.Spots[Pending.LaunchSpot].Name : W.Name;
	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f).Visibility_Lambda(Panels)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).HeightOverride(830.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)[ Header(Location, TEXT("Choose a boat"), 0) ]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ SNew(SBox).WidthOverride(NameWidth)[ Profile.ToSharedRef() ] ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom).HAlign(HAlign_Center)
					[ PanelBox(Orbit, FMargin(10.f, 8.f), RadiusButton) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ SNew(SBox).WidthOverride(402.f)[ PanelBox(Data, FMargin(22.f)) ] ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)[ Strip ]
			]
		]
	];
	TArray<Prompt> BoatPrompts = { Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Browse")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")),
		Prompt(TEXT("Drag"), TEXT("R"), TEXT("Turn")), Prompt(TEXT("Wheel"), TEXT("LT / RT"), TEXT("Zoom")) };
	BoatPrompts.Append({ Prompt(TEXT("V"), TEXT("View"), TEXT("Hide panels")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) });
	const auto BrowseFooter = PromptBar(BoatPrompts, TEXT("Step 3 of 5"));
	if (CustomizeEnabled()) BoatPrompts.Insert(Prompt(TEXT("C"), TEXT("Y"), TEXT("Customize")), 4);
	E.Footer = SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBox).Visibility_Lambda([this, Available]() { return !bViewMode && Available() ? EVisibility::Visible : EVisibility::Hidden; })
			[ PromptBar(BoatPrompts, TEXT("Step 3 of 5")) ] ]
		+ SOverlay::Slot()[ SNew(SBox).Visibility_Lambda([this, Available]() { return !bViewMode && !Available() ? EVisibility::Visible : EVisibility::Hidden; })
			[ BrowseFooter ] ]
		+ SOverlay::Slot()[ SNew(SBox).Visibility_Lambda([this]() { return bViewMode ? EVisibility::Visible : EVisibility::Hidden; })
			[ PromptBar({ Prompt(TEXT("V"), TEXT("View"), TEXT("Show panels")), Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Browse")) }, FString()) ] ];
	return E;
}

// ---------------------------------------------------------------- 5.5 Conditions

SSailFrontEnd::FEntry SSailFrontEnd::BuildConditions(bool bInGame)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	// Keep the action row fixed while browsing weather or adjusting individual values.
	bViewMode = false;
	FSailConditions* C = &Pending.Conditions;
	// Reopening from pause after Back must use the active session, not the discarded preview.
	if (bInGame && RefocusChoice.IsNone() && Player.IsValid())
	{
		const auto* Session = USailSessionSubsystem::Get(Player.Get());
		if (Session && Session->bHasActive) *C = Session->Active.Conditions;
	}
	auto Touch = [C]() { C->PresetId = NAME_None; C->RealDay.Empty(); };
	const bool bGalveston = Pending.World == 1;
	// docs/ocean-gale/: the open sea has the Ocean gale card, a Gale sky and the sliders' higher tops; a gale carried over to
	// the lake goes back to the lesson day.
	const bool bOcean = SailCatalog::IsOceanWorld(Pending.World);
	USailSessionSubsystem::FitConditionsToWorld(*C, Pending.World);
	// A world change can leave a bay preset or recorded lake day without a corresponding card.
	if (!bInGame && Pending.World != 0 && !C->RealDay.IsEmpty()) USailSessionSubsystem::ApplyPreset(*C, USailSessionSubsystem::Presets()[0]);
	for (const auto& P : USailSessionSubsystem::Presets())
		if (P.Id == C->PresetId && !USailSessionSubsystem::PresetAvailable(P, Pending.World)) C->PresetId = NAME_None;
	TArray<ESailSky> SkyOrder = SailFrontEndImpl::SkyRowOrder;
	// docs/rain-hits/: Light rain and Steady rain sit before Rain (the heavy one), lightest first.
	TArray<FString> SkyOptions = { TEXT("Clear"), TEXT("Fair"), TEXT("Overcast"), TEXT("Light rain"), TEXT("Steady rain"), TEXT("Rain"), TEXT("Storms"), TEXT("Fog") };
	if (bOcean)
	{
		SkyOrder.Add(ESailSky::Gale);
		SkyOptions.Add(TEXT("Gale"));
		SkyOrder.Add(ESailSky::Waterspouts);   // docs/waterspouts/
		SkyOptions.Add(TEXT("Waterspouts"));
		// docs/hurricane/: the hurricane's outer bands, open sea only.
		SkyOrder.Add(ESailSky::Hurricane);
		SkyOptions.Add(TEXT("Hurricane"));
	}
	auto Panels = [this]() { return bViewMode ? EVisibility::Hidden : EVisibility::Visible; };
	auto PresetTitle = [](const FSailPreset& P) { return P.Id == TEXT("Today") ? FString(TEXT("Today’s date")) : P.Name; };
	const bool bAdjust = RefocusChoice == TEXT("WeatherAdjust") ||
		(RefocusChoice.IsNone() && C->PresetId.IsNone() && C->RealDay.IsEmpty());
	const auto Next = bInGame
		? ActionButton(TEXT("Apply"), FSimpleDelegate::CreateLambda([this]()
			{
				if (ASailingGameMode* GM = GameMode()) GM->ApplyConditions(Pending.Conditions);
				Pop();
			}))
		: ActionButton(TEXT("Choose activity  →"), FSimpleDelegate::CreateLambda([this]() { Push(ESailScreen::Mode); }));
	ConditionsAction = Next;
	const auto Back = ActionButton(TEXT("Back"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false);
	auto Tab = [this, bAdjust](bool bManual, const FString& Label)
	{
		const bool bSelected = bAdjust == bManual;
		return SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(12.f, 10.f)).IsSelected(bSelected)
			.OnClicked_Lambda([this, bManual]() { RebuildKeeping(bManual ? TEXT("WeatherAdjust") : TEXT("WeatherPresets")); })
			[ SNew(SBox).HAlign(HAlign_Center)[ SailUI::Text(Label, EType::Button, bSelected ? Ink : Fg) ] ];
	};
	const auto Scroll = SNew(SScrollBox).ScrollBarThickness(FVector2D(6.f, 6.f))
		.ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(12.f);
	const auto ReturnRow = MakeShared<TWeakPtr<SWidget>>();
	TArray<TSharedRef<SWidget>> Rows;
	auto Row = [&](TSharedRef<SWidget> W) { Rows.Add(W); };
	if (!bAdjust)
	{
		// Only offer weather supported by these waters. Selecting a card always previews it.
		auto Card = [&](const FString& Label, const FString& Summary, TAttribute<bool> IsCurrent, FSimpleDelegate Preview)
		{
			const auto Self = MakeShared<TWeakPtr<SWidget>>();
			const auto B = SNew(SSailButton).Padding(FMargin(16.f, 10.f)).IsSelected(IsCurrent)
				.OnClicked_Lambda([Next, Preview, ReturnRow, Self]()
				{
					Preview.ExecuteIfBound();
					*ReturnRow = *Self;
					if (!MouseIsActive()) FSlateApplication::Get().SetUserFocus(0, Next, EFocusCause::Navigation);
				})
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 26.f, 0.f)[ SailUI::Text(Label, EType::Button, Fg, true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[ SailUI::Text(Summary, EType::Small, Muted, true) ]
				];
			*Self = B;
			Row(B);
			if (IsCurrent.Get()) E.Focus = B;
		};
		for (const auto& P : USailSessionSubsystem::Presets())
		{
			if (!USailSessionSubsystem::PresetAvailable(P, Pending.World)) continue;
			Card(PresetTitle(P), P.Summary,
				TAttribute<bool>::CreateLambda([C, Id = P.Id]() { return C->PresetId == Id; }),
				FSimpleDelegate::CreateLambda([C, P]() { USailSessionSubsystem::ApplyPreset(*C, P); }));
		}
		if (Pending.World == 0 && !SailCatalog::RealDays().IsEmpty())
		{
			Row(SailUI::Text(TEXT("Recorded days"), EType::Label, Muted));
			for (const auto& D : SailCatalog::RealDays())
			{
				FString Title = D.Title;
				int32 Paren;
				if (Title.FindChar(TCHAR('('), Paren) && Paren > 0) Title = Title.Left(Paren).TrimEnd();
				Card(Title, D.Summary, TAttribute<bool>::CreateLambda([C, Date = D.Date]() { return C->RealDay == Date; }),
					FSimpleDelegate::CreateLambda([C, D]()
					{
						C->RealDay = D.Date;
						C->PresetId = NAME_None;
						C->LocalHour = FMath::Clamp(D.StartHour, 5.f, 22.f);
						C->Month = D.Month;
						C->Day = D.Day;
						C->Sky = D.bStorm ? ESailSky::Storms : ESailSky::Fair;
					}));
			}
		}
	}
	else
	{
		auto Kn = [](float V) { return FString::Printf(TEXT("%.0f kn"), V); };
		Row(SNew(SSailSlider).Label(TEXT("Wind speed")).Min(0.f).Max(USailSessionSubsystem::WindMaxKn(Pending.World)).Step(1.f).Value_Lambda([C]() { return C->WindKn; })
			.ValueText_Lambda([C, Kn]() { return Kn(C->WindKn); }).OnChanged_Lambda([C, Touch](float V) { C->WindKn = V; C->GustKn = FMath::Max(C->GustKn, V); Touch(); }));
		Row(SNew(SSailSlider).Label(TEXT("Gusts to")).Min(0.f).Max(USailSessionSubsystem::GustMaxKn(Pending.World)).Step(1.f).Value_Lambda([C]() { return C->GustKn; })
			.ValueText_Lambda([C, Kn]() { return Kn(C->GustKn); }).OnChanged_Lambda([C, Touch](float V) { C->GustKn = FMath::Max(V, C->WindKn); Touch(); }));
		// (The wind dial was too big for one column: the direction is a slider here, its compass point beside it.)
		Row(SNew(SSailSlider).Label(TEXT("Wind from")).Min(0.f).Max(355.f).Step(5.f).Value_Lambda([C]() { return C->WindFromDeg; })
			.ValueText_Lambda([C]() { return FString::Printf(TEXT("%s %03.0f°"), *USailSessionSubsystem::CompassPoint(C->WindFromDeg), C->WindFromDeg); })
			.OnChanged_Lambda([C, Touch](float V) { C->WindFromDeg = V; Touch(); }));
		Row(SNew(SSailChoice).Label(TEXT("Sky")).Options(SkyOptions)
			.Index_Lambda([C, SkyOrder]() { return SkyOrder.IndexOfByKey(C->Sky); })
			.OnChanged_Lambda([C, Touch, SkyOrder](int32 I)
			{
				C->Sky = SkyOrder[FMath::Clamp(I, 0, SkyOrder.Num() - 1)];
				// docs/ocean-gale/: a gale sky in a breeze is a contradiction: it brings the card's gale wind (still the sliders').
				if (C->Sky == ESailSky::Gale && C->WindKn < 28.f) { C->WindKn = 35.f; C->GustKn = FMath::Max(C->GustKn, 45.f); }
				// docs/hurricane/: and a hurricane's outer bands start at Force 9 (the wind picks how close the storm is).
				if (C->Sky == ESailSky::Hurricane && C->WindKn < 34.f) { C->WindKn = 45.f; C->GustKn = FMath::Max(C->GustKn, 56.f); }
				Touch();
			}));
		Row(SNew(SSailSlider).Label(TEXT("Time of day")).Min(5.f).Max(22.f).Step(0.25f).Value_Lambda([C]() { return C->LocalHour; })
			.ValueText_Lambda([C]() { return SailCatalog::ClockText(C->LocalHour); }).OnChanged_Lambda([C](float V) { C->LocalHour = V; C->PresetId = NAME_None; }));
		Row(SNew(SSailSlider).Label(TEXT("Month")).Min(1.f).Max(12.f).Step(1.f).Value_Lambda([C]() { return float(C->Month); })
			.ValueText_Lambda([C]() { return FString::Printf(TEXT("%s %d"), *SailCatalog::MonthName(C->Month), C->Day); })
			.OnChanged_Lambda([C, Touch](float V) { C->Month = FMath::RoundToInt(V); C->Day = FMath::Min(C->Day, 28); Touch(); }));
		Row(SNew(SSailSlider).Label(TEXT("Air temp")).Min(30.f).Max(105.f).Step(1.f).Value_Lambda([C]() { return C->AirTempF; })
			.ValueText_Lambda([C]() { return FString::Printf(TEXT("%.0f°F"), C->AirTempF); }).OnChanged_Lambda([C, Touch](float V) { C->AirTempF = V; Touch(); }));
		if (bGalveston)
		{
			Row(SailUI::Text(TEXT("Tide and current follow the date and time you choose, using NOAA harmonic constants."), EType::Small, Muted, true));
		}
		else if (Pending.World == 0)
		{
			Row(SNew(SSailSlider).Label(TEXT("Lake level")).Min(-6.f).Max(3.f).Step(0.5f).Value_Lambda([C]() { return C->LakeLevelFt; })
				.ValueText_Lambda([C]() { return FString::Printf(TEXT("%+.1f ft"), C->LakeLevelFt); }).OnChanged_Lambda([C](float V) { C->LakeLevelFt = V; }));
		}
	}
	// Give each focusable row its own scroll slot, including cards below the fold.
	for (const auto& R : Rows) Scroll->AddSlot().Padding(5.f, 5.f, 14.f, 5.f)[ R ];
	if (!E.Focus.IsValid()) E.Focus = Rows[0];
	*ReturnRow = E.Focus;
	if (bAdjust)
	{
		// Galveston's last line is a tide explanation, not a control.
		const auto& Last = Rows[Rows.Num() - (bGalveston ? 2 : 1)];
		*ReturnRow = Last;
		const auto Down = MakeShared<FNavigationMetaData>();
		Down->SetNavigationExplicit(EUINavigation::Down, Next);
		Last->AddMetadata(Down);
	}
	const auto Up = FNavigationDelegate::CreateLambda([ReturnRow](EUINavigation) { return ReturnRow->Pin(); });
	const auto ActionNav = MakeShared<FNavigationMetaData>();
	ActionNav->SetNavigationCustom(EUINavigation::Up, EUINavigationRule::Custom, Up);
	Next->AddMetadata(ActionNav);
	Back->AddMetadata(ActionNav);
	const auto& World = SailCatalog::World(Pending.World);
	const auto Column = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(bInGame ? TEXT("Paused") : World.Name, EType::Eyebrow, Accent) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 18.f)
		[ SailUI::Text(bInGame ? TEXT("Change conditions") : TEXT("Set conditions"), EType::CardTitle, Fg) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 5.f, 0.f)[ Tab(false, TEXT("Presets")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(5.f, 0.f, 0.f, 0.f)[ Tab(true, TEXT("Adjust")) ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)[ Scroll ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Back ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12.f, 0.f, 0.f, 0.f)[ Next ]
		], FMargin(24.f, 22.f));

	// The live readout follows the simulation as it eases toward the target. The paper card describes the target.
	const auto Badge = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([this, C]()
		{
			const auto& K = bBlendLive ? Blend : *C;
			return FText::FromString(FString::Printf(TEXT("LIVE PREVIEW   ·   %s %d   ·   %s"), *SailCatalog::MonthName(K.Month), K.Day, *SailCatalog::ClockText(K.LocalHour)));
		}), EType::Eyebrow, FSlateColor(Accent)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[ TextAttr(TAttribute<FText>::CreateLambda([this, C]()
		{
			const auto& K = bBlendLive ? Blend : *C;
			if (!K.RealDay.IsEmpty()) return FText::FromString(TEXT("Recorded weather  ·  ") + K.RealDay);
			return FText::FromString(FString::Printf(TEXT("%s  ·  %s %.0f kn  ·  Gusts %.0f kn"), *USailSessionSubsystem::SkyName(K.Sky),
				*USailSessionSubsystem::CompassPoint(K.WindFromDeg), K.WindKn, K.GustKn));
		}), EType::Ui, FSlateColor(Fg)) ], FMargin(20.f, 14.f));
	TSharedPtr<SWidget> Advice;
	{
		const FScopedPaper PaperScope;
		Advice = PaperSheet(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("What to expect"), EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 8.f)[ TextAttr(TAttribute<FText>::CreateLambda([C, PresetTitle]()
			{
				if (!C->RealDay.IsEmpty()) return FText::FromString(TEXT("Recorded day"));
				for (const auto& P : USailSessionSubsystem::Presets()) if (P.Id == C->PresetId)
					return FText::FromString(PresetTitle(P));
				return FText::FromString(TEXT("Custom weather"));
			}), EType::CardTitleM, FSlateColor(Fg), true) ]
			+ SVerticalBox::Slot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([this, C]()
			{
				if (!C->RealDay.IsEmpty())
				{
					const FString Storm = C->Sky == ESailSky::Storms ? TEXT(" A thunderstorm brings gusts of 35 kn or more.") : TEXT("");
					return FText::FromString(TEXT("Wind and sky follow the recording. Changing the weather switches to custom conditions.") + Storm);
				}
				return FText::FromString(SailCatalog::Expect(C->WindKn, C->GustKn, int32(C->Sky), C->LocalHour, C->Month, C->Day, Pending.Boat, Pending.World, false));
			}), EType::Ui, FSlateColor(Fg), true) ], FMargin(24.f, 20.f), RadiusCard, Paper, PaperLine);
	}
	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f).Visibility_Lambda(Panels)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).HeightOverride(830.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(600.f)[ Column ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(534.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)[ Badge ] ]
						+ SVerticalBox::Slot().FillHeight(1.f)[ SNew(SSpacer) ]
						+ SVerticalBox::Slot().AutoHeight()[ Advice.ToSharedRef() ]
					]
				]
			]
		]
	];
	TArray<Prompt> Hints = { Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Tabs")), Prompt(TEXT("↑ ↓"), TEXT("D-pad"), TEXT("Browse")) };
	if (bAdjust) Hints.Add(Prompt(TEXT("← →"), TEXT("← →"), TEXT("Adjust")));
	Hints.Append({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("Drag"), TEXT("R"), TEXT("Look")),
		Prompt(TEXT("V"), TEXT("View"), TEXT("Hide panels")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) });
	E.Footer = SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBox).Visibility_Lambda(Panels)[ PromptBar(Hints, bInGame ? FString() : FString(TEXT("Step 4 of 5"))) ] ]
		+ SOverlay::Slot()[ SNew(SBox).Visibility_Lambda([this]() { return bViewMode ? EVisibility::Visible : EVisibility::Hidden; })
			[ PromptBar({ Prompt(TEXT("V"), TEXT("View"), TEXT("Show panels")), Prompt(TEXT("Drag"), TEXT("R"), TEXT("Look")) }, FString()) ] ];
	return E;
}

// ---------------------------------------------------------------- 5.6 Mode

SSailFrontEnd::FEntry SSailFrontEnd::BuildMode()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const bool bSlice = USailingSettings::SliceOnly();
	const FCareerProgress Career(FCareerContent::Get(), SailSaveStore::Progress(), Pending.bFreeSail);
	const bool bFrance = Pending.World == 3;
	const FString PassageLock = !USailSessionSubsystem::HasPassage(Pending.World) ? FString(TEXT("Choose Galveston or Marseille"))
		: bFrance ? FString() : Career.WorldLockReason(FSailSave::WorldId(2));
	// A carried selection must also be valid for the Cast off shortcut.
	if ((Pending.Mode == ESailMode::Passage && (bSlice || !PassageLock.IsEmpty())) || (bSlice && Pending.Mode == ESailMode::Race))
	{
		Pending.Mode = ESailMode::Free;
		Pending.LessonId.Reset();
	}
	const bool bPassage = Pending.Mode == ESailMode::Passage;
	const bool bDrills = Pending.Mode == ESailMode::Drill;
	const auto Cards = SNew(SHorizontalBox);
	TArray<TSharedRef<SSailButton>> Activities;
	auto Activity = [&](ESailMode Mode, const FString& Name, const FString& Description, bool bOpen = true)
	{
		const bool bCurrent = Pending.Mode == Mode;
		TOptional<FScopedPaper> PaperScope;
		if (bCurrent) PaperScope.Emplace();
		const auto Button = SNew(SSailButton).Padding(FMargin(20.f, 16.f)).IsEnabled(bOpen).IsSelected(bCurrent)
			.OnClicked_Lambda([this, Mode]()
			{
				if (Pending.Mode == Mode) return;
				Pending.LessonId.Reset();
				Pending.Mode = Mode;
				RebuildKeeping(NAME_None);
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Name, EType::CardTitleS, Fg) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[ SailUI::Text(Description, EType::Small, bOpen ? Muted : Fg, true) ]
			];
		Cards->AddSlot().FillWidth(1.f).Padding(Activities.IsEmpty() ? 0.f : 14.f, 0.f, 0.f, 0.f)[ Button ];
		Activities.Add(Button);
		if (bCurrent) E.Focus = Button;
	};
	Activity(ESailMode::Free, TEXT("Open sailing"), TEXT("Explore at your own pace"));
	Activity(ESailMode::Drill, TEXT("Drills"), TEXT("Practice a skill"));
	if (!bSlice)
	{
		Activity(ESailMode::Race, TEXT("Race"), TEXT("Race five AI boats"));
		Activity(ESailMode::Passage, TEXT("Passage"), PassageLock.IsEmpty() ? FString(TEXT("Sail a coastal route")) : PassageLock, PassageLock.IsEmpty());
	}

	// Only the activity changes layout. Coaching and handling update their explanations in place.
	if (!Pending.bLearningMode) Pending.bLearningTips = false;
	auto CoachingIndex = [this]() { return !Pending.bLearningMode ? 2 : Pending.bLearningTips ? 0 : 1; };
	TSharedPtr<SSailChoice> Coaching, Handling, Traffic;
	TSharedPtr<SWidget> Options;
	{
		const FScopedPaper PaperScope;
		Options = PaperSheet(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(Coaching, SSailChoice).Label(TEXT("Coaching")).Options({ TEXT("Tips"), TEXT("Quiet"), TEXT("Game") })
					.Index_Lambda(CoachingIndex).OnChanged_Lambda([this](int32 I)
					{
						Pending.bLearningMode = I != 2;
						Pending.bLearningTips = I == 0;
					})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f)
			[
				SAssignNew(Handling, SSailChoice).Label(TEXT("Handling")).Options({ TEXT("Easy"), TEXT("Realistic") })
					.Index_Lambda([this]() { return Pending.bEasy ? 0 : 1; })
					.OnChanged_Lambda([this](int32 I) { Pending.bEasy = I == 0; })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(Traffic, SSailChoice).Label(TEXT("Traffic")).Options({ TEXT("Off"), TEXT("Light"), TEXT("Busy") })
					.Index_Lambda([this]() { return Pending.Traffic; })
					.OnChanged_Lambda([this](int32 I) { Pending.Traffic = I; })
			], FMargin(22.f), RadiusCard, Paper, PaperLine);
	}

	const auto Drills = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
	TArray<TSharedRef<SSailButton>> DrillButtons;
	TArray<TWeakPtr<SWidget>> DrillRows;
	TSet<int32> Graded;
	DrillRows.SetNum(int32(ESailingDrill::Count) - 1);
	if (bDrills)
	{
		const auto Config = Sailing::FBoatConfig::Make(Sailing::EBoatType(Pending.Boat));
		const auto* Save = USailSessionSave::Get();
		if (Pending.DrillIndex < 0 || Pending.DrillIndex >= int32(ESailingDrill::Count) - 1 ||
			!FDrillRunner::CanSail(ESailingDrill(Pending.DrillIndex + 1), Config))
		{
			Pending.DrillIndex = 0;
			Pending.LessonId.Reset();
		}
		for (int32 I = 0; I < int32(ESailingDrill::Count) - 1; ++I)
		{
			const auto Drill = ESailingDrill(I + 1);
			if (!FDrillRunner::CanSail(Drill, Config)) continue;
			const bool bPassed = Save->DrillsPassed.Contains(I);
			const auto Button = SNew(SSailButton).Padding(FMargin(14.f, 8.f))
				.IsSelected_Lambda([this, I]() { return Pending.DrillIndex == I; })
				.OnClicked_Lambda([this, I]()
				{
					if (Pending.DrillIndex != I) Pending.LessonId.Reset();
					Pending.DrillIndex = I;
				})
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 24.f, 0.f)[ SailUI::Text(DrillName(Drill), EType::Ui, Fg, true) ]
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(bPassed ? TEXT("Passed") : TEXT("Not yet passed"), EType::Label, bPassed ? Starboard : Muted) ]
				];
			const int32 Cell = DrillButtons.Add(Button);
			Drills->AddSlot(Cell % 3, Cell / 3)[ Button ];
			DrillRows[I] = Button;
			FCareerRun Run;
			Run.Drill = Drill;
			Run.BoatId = FSailSave::BoatId(Pending.Boat);
			Run.WorldId = FSailSave::WorldId(Pending.World);
			if (!Pending.bFreeSail && Career.LessonForRun(Run)) Graded.Add(I);
		}
	}

	const int32 SailWorld = bPassage ? USailSessionSubsystem::PassageWorld(Pending.World) : Pending.World;
	const auto& W = SailCatalog::World(SailWorld);
	const auto& Spots = SailCatalog::Spots(SailWorld);
	const int32 Spot = bPassage ? USailSessionSubsystem::PassageStartSpot(Pending.World, Pending.LaunchSpot) : Pending.LaunchSpot;
	const auto& C = Pending.Conditions;
	const FString Forecast = C.RealDay.IsEmpty()
		? FString::Printf(TEXT("%s  ·  %s %.0f kn  ·  Gusts %.0f kn"), *USailSessionSubsystem::SkyName(C.Sky),
			*USailSessionSubsystem::CompassPoint(C.WindFromDeg), C.WindKn, C.GustKn)
		: TEXT("Recorded weather  ·  ") + C.RealDay;
	const FString Route = bFrance ? TEXT("Vieux-Port to Cassis  ·  18 nm along the Calanques") : TEXT("Galveston entrance to Freeport  ·  45 nm along the coast");
	const auto Details = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([CoachingIndex]()
		{
			static const TCHAR* Labels[] = { TEXT("LEARNING WITH TIPS"), TEXT("LEARNING WITHOUT TIPS"), TEXT("GAME MODE") };
			return FText::FromString(Labels[CoachingIndex()]);
		}), EType::Eyebrow, FSlateColor(Accent)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 10.f)[ TextAttr(TAttribute<FText>::CreateLambda([CoachingIndex]()
		{
			static const TCHAR* Titles[] = { TEXT("Sailing advice as you go"), TEXT("Learn without pop-ups"), TEXT("Keep score with tips off") };
			return FText::FromString(Titles[CoachingIndex()]);
		}), EType::CardTitleM, FSlateColor(Fg), true) ]
		+ SVerticalBox::Slot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([this]()
		{
			return FText::FromString(Pending.bEasy ? TEXT("Easy steadies the helm and limits heel.") : TEXT("Realistic uses the boat’s natural steering and heel."));
		}), EType::Ui, FSlateColor(Fg), true) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[ TextAttr(TAttribute<FText>::CreateLambda([this, Graded, Route]()
		{
			if (Pending.Mode == ESailMode::Race) return FText::FromString(TEXT("Two windward–leeward laps  ·  Five-minute start  ·  Racing Rules apply"));
			if (Pending.Mode == ESailMode::Passage) return FText::FromString(Route);
			if (Pending.Mode == ESailMode::Free) return FText::FromString(TEXT("No course or time limit. Choose where to sail."));
			FString DrillSummary = DrillName(ESailingDrill(Pending.DrillIndex + 1));
			if (!Pending.bFreeSail)
			{
				if (Graded.Contains(Pending.DrillIndex))
				{
					const auto Best = Pending.bEasy ? FCareerContent::Get().EasyMaxMedal : ECareerMedal::Gold;
					DrillSummary += TEXT("  ·  Best possible medal is ") + FCareerContent::MedalName(Best).ToLower() + TEXT(".");
				}
				else DrillSummary += TEXT("  ·  Practice only. No matching career lesson.");
			}
			return FText::FromString(DrillSummary);
		}), EType::Ui, FSlateColor(Muted), true) ], FMargin(26.f, 22.f));

	const auto Back = ActionButton(TEXT("Back"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false);
	const auto Start = ActionButton(TEXT("Cast off"), FSimpleDelegate::CreateLambda([this]() { CastOff(); }));
	// The settings are a single vertical path even when the selected activity is on the far right.
	auto Vertical = [](const TSharedRef<SWidget>& Widget, TSharedPtr<SWidget> Up, TSharedPtr<SWidget> Down)
	{
		const auto Nav = MakeShared<FNavigationMetaData>();
		if (Up) Nav->SetNavigationExplicit(EUINavigation::Up, Up);
		if (Down) Nav->SetNavigationExplicit(EUINavigation::Down, Down);
		Widget->AddMetadata(Nav);
	};
	const auto SelectedDrill = FNavigationDelegate::CreateLambda([this, DrillRows](EUINavigation) { return DrillRows[Pending.DrillIndex].Pin(); });
	for (const auto& Button : Activities)
	{
		const auto Nav = MakeShared<FNavigationMetaData>();
		if (bDrills) Nav->SetNavigationCustom(EUINavigation::Down, EUINavigationRule::Custom, SelectedDrill);
		else Nav->SetNavigationExplicit(EUINavigation::Down, Coaching);
		Button->AddMetadata(Nav);
	}
	for (int32 I = 0; I < DrillButtons.Num(); ++I)
	{
		Vertical(DrillButtons[I], I >= 3 ? DrillButtons[I - 3].ToSharedPtr() : E.Focus,
			I + 3 < DrillButtons.Num() ? DrillButtons[I + 3].ToSharedPtr() : TSharedPtr<SWidget>(Coaching));
	}
	const auto CoachNav = MakeShared<FNavigationMetaData>();
	if (bDrills) CoachNav->SetNavigationCustom(EUINavigation::Up, EUINavigationRule::Custom, SelectedDrill);
	else CoachNav->SetNavigationExplicit(EUINavigation::Up, E.Focus);
	CoachNav->SetNavigationExplicit(EUINavigation::Down, Handling);
	Coaching->AddMetadata(CoachNav);
	Vertical(Handling.ToSharedRef(), Coaching, Traffic);
	Vertical(Traffic.ToSharedRef(), Handling, Start);
	Vertical(Start, Traffic, nullptr);
	Vertical(Back, Traffic, nullptr);

	const FString Place = Spots.IsEmpty() ? W.Name : Spots[FMath::Clamp(Spot, 0, Spots.Num() - 1)].Name;
	const FString When = FString::Printf(TEXT("%s %d  ·  %s"), *SailCatalog::MonthName(C.Month), C.Day, *SailCatalog::ClockText(C.LocalHour));
	const auto Summary = PanelBox(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(SailCatalog::Boat(Pending.Boat).Name + TEXT("  ·  ") + W.Name, EType::CardTitleS, Fg, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[ SailUI::Text(Place + TEXT("  ·  ") + When + TEXT("  ·  ") + Forecast, EType::Small, Muted, true) ]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f)[ Back ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).MinDesiredWidth(220.f)[ Start ] ], FMargin(26.f, 20.f));

	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).HeightOverride(830.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[ Header(TEXT("New sail  ·  5 of 5"), TEXT("Review your sail"), 0) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ PanelBox(SailUI::Text(Pending.bFreeSail ? TEXT("Free Sail  ·  No medals") : TEXT("Career"), EType::Eyebrow, Accent), FMargin(20.f, 12.f)) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)[ Cards ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, bDrills ? 12.f : 0.f, 0.f, 0.f)[ Drills ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 20.f, 0.f, 16.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 10.f, 0.f)[ Options.ToSharedRef() ]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(10.f, 0.f, 0.f, 0.f)[ Details ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)[ SNew(SSpacer) ]
				+ SVerticalBox::Slot().AutoHeight()[ Summary ]
			]
		]
	];
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("← →"), TEXT("← →"), TEXT("Adjust")),
		Prompt(SailingBindings::Label(TEXT("DockLines"), false, false), TEXT("Menu"), TEXT("Cast off")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, FString());
	return E;
}

// ---------------------------------------------------------------- 5.9 Pause

bool SSailFrontEnd::PauseHeading(const Sailing::FScriptedScene* Scene, ESailMode Mode, FString& OutTitle, FString& OutRestart, ESailingDrill Drill,
	const FString& LessonId)
{
	if (Scene && Scene->IsLoaded() && !Scene->IsComplete())
	{
		OutTitle = Scene->GetTitle().empty() ? USailSessionSubsystem::ModeName(Mode) : FString(UTF8_TO_TCHAR(Scene->GetTitle().c_str()));
		OutRestart = TEXT("Restart from checkpoint");
		return true;
	}
	OutTitle = USailSessionSubsystem::ModeName(Mode);
	// #605 (the #400 audit): a lesson's pause menu read DRILLS. #636's QA: by the session's lesson (Club Racer's lessons share
	// Day Sailor's drills), else, with a drill set (running or finished), the drill's own name.
	if (const FCareerLesson* Lesson = LessonId.IsEmpty() ? nullptr : FCareerContent::Get().Lesson(LessonId); Lesson && !Lesson->Title.IsEmpty())
	{
		OutTitle = Lesson->Title;
	}
	else if (Drill != ESailingDrill::None)
	{
		OutTitle = DrillName(Drill);
	}
	OutRestart = Mode == ESailMode::Drill ? TEXT("Restart drill") : (Mode == ESailMode::Race ? TEXT("Restart race") : TEXT("Restart from launch spot"));
	return false;
}

TArray<FString> SSailFrontEnd::TiersOpenedBy(const FCareerTier& Tier)
{
	// #601 (the #400 audit): only tiers with lessons are open to sail. Coastal Cruiser was listed on the certificate, then
	// read COMING, "Lessons to come", on the Career screen.
	TArray<FString> Opens;
	for (const FString& Id : Tier.Unlocks.Tiers)
	{
		if (const FCareerTier* X = FCareerContent::Get().Tier(Id); X && X->Lessons.Num() > 0) Opens.Add(X->Name);
	}
	return Opens;
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildPause()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	ASailboatPawn* P = Pawn();
	const auto Menu = SNew(SVerticalBox);
	const auto Resume = ActionButton(TEXT("Resume"), FSimpleDelegate::CreateLambda([this]() { Close(); }));
	E.Focus = Resume;
	Menu->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[ Resume ];
	auto Divider = [&]()
	{
		Menu->AddSlot().AutoHeight().Padding(12.f, 10.f)
			[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(Line, 0.f)) ] ];
	};
	auto Item = [&](const FString& Label, const FString& Sub, FSimpleDelegate Do, TOptional<ESailScreen> Destination = {})
	{
		const auto Button = MenuRow(Label, Sub, Do, true, 6.f);
		Menu->AddSlot().AutoHeight().Padding(0.f, 1.f)[ Button ];
		if (Destination.IsSet() && PauseReturn == Destination) E.Focus = Button;
	};
	auto Page = [&](const FString& Label, ESailScreen Screen, const FString& Sub = FString())
	{
		Item(Label, Sub, FSimpleDelegate::CreateLambda([this, Screen]() { Push(Screen); }), Screen);
	};
	const USailSessionSubsystem* Session = USailSessionSubsystem::Get(Player.Get());
	const ESailMode Mode = Session && Session->bHasActive ? Session->Active.Mode : ESailMode::Free;
	// Scripted scenes restart at the last checkpoint.
	const ASailingGameMode* GM = GameMode();
	const Sailing::FScriptedScene* Scene = GM ? GM->GetScene() : nullptr;
	FString Title, RestartLabel;
	const bool bScene = PauseHeading(Scene, Mode, Title, RestartLabel, P ? P->GetDrill().GetDrill() : ESailingDrill::None,
		Session && Session->bHasActive ? Session->Active.LessonId : FString());
	if (bScene)
	{
		Item(RestartLabel, FString(), FSimpleDelegate::CreateLambda([this]()
		{
			Confirm(TEXT("Go back to the last checkpoint?"), TEXT("Restart"), [this]() { if (ASailboatPawn* B = Pawn()) B->ResetBoat(); Close(); });
		}));
	}
	else Item(RestartLabel, FString(),
		FSimpleDelegate::CreateLambda([this]()
		{
			Confirm(TEXT("Restart? Your logbook entry is kept."), TEXT("Restart"), [this]()
			{
				if (USailSessionSubsystem* S = USailSessionSubsystem::Get(Player.Get()); S && S->bHasActive) S->StartSession(S->Active, Player.Get());
				else if (ASailboatPawn* B = Pawn()) { B->ResetBoat(); Close(); }
			});
		}));
	Page(TEXT("Change conditions"), ESailScreen::ConditionsInGame, TEXT("No reload"));
	Divider();

	// Chart leaves Pause for the sailing tools. Show the same pause rule the HUD will apply, before activation.
	const bool bChartPauses = GameMenuPauses(Mode);
	const bool bHasChart = P && P->HasChart();
	const auto ChartButton = MenuRow(TEXT("Chart"), FString(), FSimpleDelegate::CreateLambda([this]()
	{
		const TWeakObjectPtr<ASailingHUD> Hud = Player.IsValid() ? Player->GetHUD<ASailingHUD>() : nullptr;
		Close();
		if (Hud.IsValid()) Hud->OpenGameMenu(int32(ESailScreen::Chart));
	}), true, 6.f);
	Menu->AddSlot().AutoHeight().Padding(0.f, 1.f)
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ ChartButton ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
		[
			SNew(SBorder).Visibility(EVisibility::HitTestInvisible).Padding(FMargin(12.f, 4.f))
				.BorderImage(Rounded(bChartPauses ? Accent : Caution, RadiusButton))
			[ SailUI::Text(bChartPauses ? TEXT("Stays paused") : TEXT("Race resumes"), EType::Label, Ink) ]
		]
	];
	Page(TEXT("Logbook"), ESailScreen::Logbook);
	Page(TEXT("Handbook"), ESailScreen::Handbook, TEXT("Tips and terms"));
	Item(TEXT("Photo mode"), FString(), FSimpleDelegate::CreateLambda([this]() { Close(); if (ASailboatPawn* B = Pawn()) B->SetPhotoFromUI(true); }));
	Divider();
	Page(TEXT("Settings"), ESailScreen::Settings);
	Page(TEXT("Controls"), ESailScreen::Controls);
	Item(TEXT("Send feedback"), TEXT("Bug or idea"), FSimpleDelegate::CreateLambda([this]() { OpenFeedback(); }), ESailScreen::Feedback);
	Divider();
	Item(TEXT("Quit to title"), FString(), FSimpleDelegate::CreateLambda([this]()
	{
		Confirm(TEXT("Leave this session? Your logbook entry is saved."), TEXT("Leave"), [this]()
		{
			if (USailSessionSubsystem* S = USailSessionSubsystem::Get(Player.Get())) { S->bHasActive = false; S->bStarted = false; }
			UGameplayStatics::OpenLevel(Player.Get(), FName(*UGameplayStatics::GetCurrentLevelName(Player.Get())));
		});
	}));
	PauseReturn.Reset();

	// This sail and the current task.
	double LogNm = 0.0, Top = 0.0, Minutes = 0.0;
	if (P)
	{
		const FLogbook& L = P->GetLogbook();
		if (L.GetEntries().Num()) LogNm = L.GetEntries().Last().LogNm;
		Top = L.MaxSpeedKnots;
		Minutes = P->GetBoatModel().GetState().Time / 60.0;
	}
	FString Note;
	if (bScene) Note = TEXT("Follow the instructor’s calls. Restart returns you to the last checkpoint.");
	else if (P && P->GetDrill().IsActive())
	{
		const auto& Drill = P->GetDrill();
		Note = Drill.GetSteps().IsValidIndex(Drill.GetStep()) ? Drill.GetSteps()[Drill.GetStep()] : Drill.GetStatus();
	}
	else if (!bChartPauses) Note = TEXT("The race clock is stopped. Opening Chart resumes the race while you use the sailing tools.");
	else if (Mode == ESailMode::Passage && bHasChart) Note = TEXT("Open Chart to check your position and plot your next fix while paused.");
	else if (Mode == ESailMode::Free) Note = bHasChart
		? TEXT("Open Chart to plan your route while paused.")
		: TEXT("Practice sailing at different angles to the wind. Use the minimap to keep track of your position.");

	TSharedPtr<SWidget> LogSlip;
	{
		const FScopedPaper PaperScope;
		const auto Log = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("This sail"), EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 10.f)[ SailUI::Text(Title, EType::CardTitle, Fg, true) ];
		if (P)
		{
			Log->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
			[ SailUI::Text(SailCatalog::Boat(int32(P->GetBoatModel().GetConfig().Type)).Name + TEXT("  ·  ") +
				SailCatalog::World(USailingSettings::Get()->World).Name, EType::Ui, Muted, true) ];
		}
		auto Stat = [](const FString& Value, const FString& Label)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Value, EType::Value, Fg) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[ SailUI::Text(Label, EType::Label, Muted) ];
		};
		Log->AddSlot().AutoHeight().Padding(0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Stat(FString::Printf(TEXT("%.0f min"), Minutes), TEXT("Elapsed")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Stat(FString::Printf(TEXT("%.1f nm"), LogNm), TEXT("Distance")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Stat(FString::Printf(TEXT("%.1f kn"), Top), TEXT("Top speed")) ]
		];
		if (!Note.IsEmpty())
		{
			Log->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 18.f)[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(PaperLine, 0.f)) ] ];
			Log->AddSlot().AutoHeight()[ SailUI::Text(!bChartPauses ? TEXT("Race clock") : TEXT("Coach"), EType::Eyebrow, Accent) ];
			Log->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[ SailUI::Text(Note, EType::Body, Fg, true) ];
		}
		if (P && !bHasChart)
		{
			Log->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
				[ SailUI::Text(TEXT("No nautical chart is available for these waters."), EType::Small, Muted, true) ];
		}
		LogSlip = PaperSheet(Log, FMargin(30.f, 26.f), RadiusCard, Paper, PaperLine);
	}
	E.Content = SNew(SBox).Padding(0.f, 0.f, 0.f, 90.f)
	[
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[
			SNew(SBox).WidthOverride(1580.f).MinDesiredHeight(830.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(660.f)
					[
						PanelBox(SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 0.f, 0.f, 16.f)[ SailUI::Text(TEXT("Paused"), EType::ScreenTitle, Fg) ]
							+ SVerticalBox::Slot().AutoHeight()[ Menu ], FMargin(24.f, 20.f))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(620.f)[ LogSlip.ToSharedRef() ] ]
			]
		]
	];
	E.Footer = PromptBar({ Prompt(TEXT("↑ ↓"), TEXT("D-pad"), TEXT("Browse")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Resume")) }, FString());
	return E;
}

// ---------------------------------------------------------------- 5.10 Settings

void SSailFrontEnd::ApplyGraphics()
{
	if (!GraphicsDraft || !GraphicsDraft->Changes()) return;
	USailingSettings* S = USailingSettings::Get();
	const int32 PreviousCap = S->FrameCap;
	GraphicsDraft->Apply(*S);
	S->Save();
	if (PreviousCap != S->FrameCap) S->ApplyDisplay();
	if (ASailingGameMode* GM = GameMode()) GM->ApplyQualitySettings();
	RebuildKeeping(NAME_None);
}

TSharedRef<SWidget> SSailFrontEnd::GraphicsRows(FEntry& E, TSharedRef<SVerticalBox> Rows)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (!GraphicsDraft) GraphicsDraft = MakeShared<SailGraphicsRows::FDraft>(*USailingSettings::Get(), USailingSettings::DLSSAvailable());
	const auto Draft = GraphicsDraft;
	if (bGraphicsPicker)
	{
		const auto& Row = Draft->Rows[GraphicsRow];
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[ SailUI::Text(Row.Label, EType::CardTitleM, Fg) ];
		for (int32 I = 0; I < Row.Choices.Num(); ++I)
		{
			const bool bCurrent = I == Row.Index;
			TSharedRef<SSailButton> Option = SNew(SSailButton).Look(EButtonLook::Chip).IsSelected(bCurrent)
				.Padding(FMargin(14.f, 6.f)).OnClicked_Lambda([this, I]()
				{
					GraphicsDraft->Rows[GraphicsRow].Index = I;
					bGraphicsPicker = false;
					RebuildKeeping(NAME_None);
				})[ SailUI::Text(Row.Choices[I], EType::Ui, bCurrent ? Ink : Fg) ];
			Rows->AddSlot().AutoHeight().Padding(0.f, 3.f)[ Option ];
			if (bCurrent) E.Focus = Option;
		}
		Rows->AddSlot().AutoHeight().Padding(0.f, 12.f)[ ActionButton(TEXT("Cancel"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false) ];
		return PanelBox(SailUI::Text(Row.Help, EType::Body, Muted, true));
	}

	for (int32 I = 0; I < Draft->Rows.Num(); ++I)
	{
		const auto& Row = Draft->Rows[I];
		TSharedRef<SSailButton> Button = SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(14.f, 6.f))
			.OnFocused_Lambda([this, I]() { GraphicsRow = I; })
			.OnAdjust_Lambda([Draft, I](int32 Dir) { Draft->Rows[I].Step(Dir); })
			.OnClicked_Lambda([this, I]() { GraphicsRow = I; bGraphicsPicker = true; RebuildKeeping(NAME_None); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ SailUI::Text(Row.Label, EType::Ui, Fg, true) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				TextAttr(TAttribute<FText>::CreateLambda([Draft, I]()
				{
					const auto& R = Draft->Rows[I];
					return FText::FromString(FString::Printf(TEXT("%s‹  %s  ›"), R.Index != R.Saved ? TEXT("*   ") : TEXT(""), *R.Choices[R.Index]));
				}), EType::Button, FSlateColor(Fg))
			]
		];
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ Button ];
		if (I == GraphicsRow) E.Focus = Button;
	}
	auto Action = [Draft](const TCHAR* Label, bool bPrimary, bool bReset, FSimpleDelegate Click)
	{
		return SNew(SSailButton).Look(bPrimary ? EButtonLook::Primary : EButtonLook::Secondary)
			.Padding(FMargin(12.f, 8.f)).IsEnabled_Lambda([Draft, bReset]() { return (bReset ? Draft->Overrides() : Draft->Changes()) > 0; })
			.OnClicked(Click)[ SailUI::Text(Label, EType::Button, bPrimary ? AccentInk : Fg, true) ];
	};
	auto Apply = Action(TEXT("Apply changes"), true, false, FSimpleDelegate::CreateLambda([this]() { ApplyGraphics(); }));
	auto Reset = Action(TEXT("Return overrides to Auto"), false, true, FSimpleDelegate::CreateLambda([this, Draft]() { Draft->ResetAuto(); RebuildKeeping(NAME_None); }));
	GraphicsApply = Apply;
	GraphicsReset = Reset;
	return PanelBox(SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				TextAttr(TAttribute<FText>::CreateLambda([Draft]()
				{
					const int32 N = Draft->Changes();
					return FText::FromString(N == 0 ? FString(TEXT("All changes saved")) :
						FString::Printf(TEXT("* %d unsaved change%s"), N, N == 1 ? TEXT("") : TEXT("s")));
				}), EType::Ui, FSlateColor(Fg), true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 6.f)
			[ Apply ]
			+ SVerticalBox::Slot().AutoHeight()
			[ Action(TEXT("Discard changes"), false, false, FSimpleDelegate::CreateLambda([this, Draft]() { Draft->Discard(); RebuildKeeping(NAME_None); })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 8.f)
			[
				TextAttr(TAttribute<FText>::CreateLambda([Draft]()
				{
					const int32 N = Draft->Overrides();
					return FText::FromString(FString::Printf(TEXT("%s preset  ·  %d override%s"), *Draft->Rows[0].Choices[Draft->Rows[0].Index], N, N == 1 ? TEXT("") : TEXT("s")));
				}), EType::Ui, FSlateColor(Fg), true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[ Reset ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				TextAttr(TAttribute<FText>::CreateLambda([Draft]()
				{
					TArray<FString> Names;
					for (const auto& R : Draft->Rows)
						if (R.bHasAuto && R.Index != 0) Names.Add(R.Label + TEXT(" · ") + R.Choices[R.Index]);
					return FText::FromString(FString::Join(Names, TEXT("   /   ")));
				}), EType::Small, FSlateColor(Muted), true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 6.f)
			[ TextAttr(TAttribute<FText>::CreateLambda([this, Draft]() { return FText::FromString(Draft->Rows[GraphicsRow].Label); }), EType::Eyebrow, FSlateColor(Accent), true) ]
			+ SVerticalBox::Slot().AutoHeight()
			[ TextAttr(TAttribute<FText>::CreateLambda([this, Draft]() { return FText::FromString(Draft->Rows[GraphicsRow].Help); }), EType::Body, FSlateColor(Muted), true) ]
		]);
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildSettings()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	USailingSettings* S = USailingSettings::Get();
	static const TCHAR* Tabs[] = { TEXT("Graphics"), TEXT("Display"), TEXT("Audio"), TEXT("Gameplay"), TEXT("Accessibility") };
	TSharedRef<SHorizontalBox> TabRow = SNew(SHorizontalBox);
	// Bean's UI feedback (Oct 27): the pills and the Q and E keycaps are buttons too (the mouse), beside Q/E and LB/RB.
	TabRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
	[
		SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([this]() { SetSettingsTab(SettingsTab + 4); })[ KeyCap(TEXT("Q"), TEXT("LB")) ]
	];
	for (int32 I = 0; I < UE_ARRAY_COUNT(Tabs); ++I)
	{
		TabRow->AddSlot().AutoWidth().Padding(6.f, 0.f)
		[
			SNew(SSailButton).Look(EButtonLook::Chip).IsSelected(I == SettingsTab).Padding(FMargin(14.f, 5.f)).OnClicked_Lambda([this, I]() { SetSettingsTab(I); })
			[ SailUI::Text(Tabs[I], EType::Label, I == SettingsTab ? Ink : Fg) ]
		];
	}
	TabRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
	[
		SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([this]() { SetSettingsTab(SettingsTab + 1); })[ KeyCap(TEXT("E"), TEXT("RB")) ]
	];
	// UI overhaul phase 2: the rows and the help are sheets of chart paper (everything built while PaperScope is alive is
	// drawn for paper); the header, the tabs and the prompt bar stay on the glass over the water.
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	FString Help;
	auto Add = [&](TSharedRef<SWidget> W) { Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ W ]; if (!E.Focus.IsValid()) E.Focus = W; };
	auto Section = [&](const TCHAR* Name) { Rows->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 8.f)[ SailUI::Text(Name, EType::Eyebrow, Accent) ]; };
	// Picks an option from a list of values (the first that matches, else the first).
	auto IndexOf = [](const TArray<int32>& Values, int32 V) { const int32 I = Values.IndexOfByKey(V); return I == INDEX_NONE ? 0 : I; };
	TSharedPtr<SWidget> GraphicsSheet;
	// Text size rebuilds the screen so the change shows at once.
	auto Rebuild = [this]() { RebuildKeeping(TEXT("TextSize")); };
	switch (SettingsTab)
	{
	case 0:
		GraphicsSheet = GraphicsRows(E, Rows);
		break;
	case 1:
	{
		UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		Add(SNew(SSailChoice).Label(TEXT("Window")).Options({ TEXT("Windowed"), TEXT("Borderless"), TEXT("Fullscreen") })
			.Index_Lambda([G]()
			{
				// The window as it is (a -windowed run ignores the saved mode).
				const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
				const EWindowMode::Type M = Window.IsValid() ? Window->GetWindowMode() : (G ? G->GetFullscreenMode() : EWindowMode::Windowed);
				return M == EWindowMode::Windowed ? 0 : (M == EWindowMode::WindowedFullscreen ? 1 : 2);
			})
			.OnChanged_Lambda([G](int32 I)
			{
				if (!G) return;
				G->SetFullscreenMode(I == 0 ? EWindowMode::Windowed : (I == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Fullscreen));
				G->ApplyResolutionSettings(false);
				G->SaveSettings();
			}));
		// Bean's playtest: the screen's own resolutions (the monitor's list, largest first), not only the render scale.
		TArray<FIntPoint> Modes;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Modes);
		Modes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
		if (G && !Modes.Contains(G->GetScreenResolution())) Modes.Insert(G->GetScreenResolution(), 0);
		if (Modes.Num() > 0)
		{
			TArray<FString> Names;
			for (const FIntPoint& M : Modes) Names.Add(FString::Printf(TEXT("%d x %d"), M.X, M.Y));
			Add(SNew(SSailChoice).Label(TEXT("Resolution")).Options(Names)
				.Index_Lambda([G, Modes]() { return G ? FMath::Max(Modes.IndexOfByKey(G->GetScreenResolution()), 0) : 0; })
				.OnChanged_Lambda([G, Modes](int32 I)
				{
					if (!G || !Modes.IsValidIndex(I)) return;
					G->SetScreenResolution(Modes[I]);
					G->ApplyResolutionSettings(false);
					G->SaveSettings();
				})
				.Note(TEXT("Borderless takes the desktop's; Windowed and Fullscreen use this.")));
		}
		Add(SNew(SSailChoice).Label(TEXT("V-sync")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->bVSync ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bVSync = I == 1; S->Save(); S->ApplyDisplay(); })
			.Note(TEXT("On: no tearing, the frame rate held to the display's refresh.")));
		Add(SNew(SSailSlider).Label(TEXT("Field of view")).Min(60.f).Max(120.f).Step(5.f)
			.Value_Lambda([S]() { return S->FieldOfView > 0 ? float(S->FieldOfView) : 90.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%d°"), S->FieldOfView > 0 ? S->FieldOfView : 90); })
			.OnChanged_Lambda([S](float V) { S->FieldOfView = FMath::RoundToInt32(V) == 90 ? 0 : FMath::RoundToInt32(V); S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Camera shake")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->bCameraShake ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bCameraShake = I == 1; S->Save(); })
			.Note(TEXT("The camera jolts when the bow slams a wave or green water comes aboard, and trembles in a gale. Turn it off if motion bothers you.")));
		// Camera views (docs/camera-views/): the view you start in (and the one F5 or the right stick's click last chose),
		// the look's speed and direction, and whether the camera eases back behind the boat.
		// (listed in the cycle's order, far outside to aboard; the setting holds the view's own number)
		TArray<FString> ViewNames;
		for (const ChaseCamera::EView V : ChaseCamera::CycleOrder()) ViewNames.Add(ChaseCamera::DisplayName(V));
		Add(SNew(SSailChoice).Label(TEXT("Camera")).Options(ViewNames)
			.Index_Lambda([S]() { return ChaseCamera::CycleIndex(ChaseCamera::EView(FMath::Clamp(S->CameraView, 0, int32(ChaseCamera::EView::Count) - 1))); })
			.OnChanged_Lambda([this, S](int32 I)
			{
				S->CameraView = int32(ChaseCamera::CycleOrder()[FMath::Clamp(I, 0, ChaseCamera::CycleOrder().Num() - 1)]);
				S->Save();
				// In game (the pause menu), the boat's camera changes now; elsewhere the next sail starts in it.
				ASailboatPawn* P = bMenusInGame ? Pawn() : nullptr;
				if (P && IsValid(P) && P->GetShowroomStage() == EShowroomStage::None) P->SetCameraView(ChaseCamera::EView(S->CameraView), false);
			})
			.Note(FString(TEXT("Chase sits low behind the boat, about where you'd stand in the cockpit. Overview is the high view, for your angle "
				"to the wind and the marks. Drone and Chase boat film you from off the boat; Masthead, Transom cam and Bow are cameras "
				"on her. Helm is the helmsman's eyes. ")) + SailingBindings::Label(TEXT("ChangeView"), false, false)
				+ TEXT(", the middle mouse button or a tap of the right stick changes it while you sail.")));
		Add(SNew(SSailSlider).Label(TEXT("Look speed")).Min(25.f).Max(300.f).Step(25.f)
			.Value_Lambda([S]() { return FMath::Clamp(S->LookSpeed, 0.25f, 3.f) * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(FMath::Clamp(S->LookSpeed, 0.25f, 3.f) * 100.f)); })
			.OnChanged_Lambda([S](float V) { S->LookSpeed = FMath::Clamp(V / 100.f, 0.25f, 3.f); S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Invert up and down")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->bInvertLook ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bInvertLook = I == 1; S->Save(); })
			.Note(TEXT("On: pushing up looks down, as in a flight game.")));
		Add(SNew(SSailChoice).Label(TEXT("Camera returns behind")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->bCameraRecentre ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bCameraRecentre = I == 1; S->Save(); })
			.Note(TEXT("On: a few seconds after you stop looking around, the camera swings back behind the boat.")));
		Add(SNew(SSailSlider).Label(TEXT("Brightness")).Min(50.f).Max(150.f).Step(5.f)
			.Value_Lambda([S]() { return float(S->Brightness); })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%d%%"), S->Brightness); })
			.OnChanged_Lambda([S](float V) { S->Brightness = FMath::RoundToInt32(V); S->Save(); }));
		// UI overhaul (Bean, Nov 15 2026): the three interface modes, saved (it was Full, Minimal, Off and forgotten at exit).
		Add(SNew(SSailChoice).Label(TEXT("Interface")).Options({ TEXT("Helpful"), TEXT("Natural"), TEXT("Off") })
			.Index_Lambda([S]() { return S->bShowHud ? int32(SailUI::UiMode()) : 2; })
			.OnChanged_Lambda([](int32 I) { SailUI::SetUiMode(SailUI::EUiMode(FMath::Clamp(I, 0, 2))); })
			.Note(TEXT("Helpful shows the full text and explains what the boat is doing. Natural keeps a glimpse of what is hard to see, "
				"with few words. Off shows only warnings (aground, capsized). H cycles it while sailing.")));
		Add(SNew(SSailChoice).Label(TEXT("Night colours")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->bNightHud ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bNightHud = I == 1; S->Save(); })
			.Note(TEXT("After dark the instruments turn red, as a boat's do, so your eyes keep their night sight.")));
		static const TArray<int32> Sizes = { 85, 100, 115, 130 };
		Add(SNew(SSailChoice).Label(TEXT("HUD size")).Options({ TEXT("85%"), TEXT("100%"), TEXT("115%"), TEXT("130%") })
			.Index_Lambda([S, IndexOf]() { return IndexOf(Sizes, S->HudScale); })
			.OnChanged_Lambda([S](int32 I) { S->HudScale = Sizes[I]; S->Save(); }));
		Help = TEXT("The window choice applies at once. The HUD scales around each corner, so nothing moves into the middle of the view.");
		break;
	}
	case 2:
		Add(SNew(SSailSlider).Label(TEXT("Master volume")).Min(0.f).Max(100.f).Step(5.f).Value_Lambda([S]() { return S->Volume * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%.0f"), S->Volume * 100.f); }).OnChanged_Lambda([S](float V) { S->Volume = V / 100.f; S->Save(); }));
		// Slice sound pass: the mix by group, each under the master (SailingSound::EGroup).
		Add(SNew(SSailSlider).Label(TEXT("On board")).Min(0.f).Max(100.f).Step(5.f).Value_Lambda([S]() { return S->VolumeBoat * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%.0f"), S->VolumeBoat * 100.f); }).OnChanged_Lambda([S](float V) { S->VolumeBoat = V / 100.f; S->Save(); }));
		Add(SNew(SSailSlider).Label(TEXT("Lake and shore")).Min(0.f).Max(100.f).Step(5.f).Value_Lambda([S]() { return S->VolumeWorld * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%.0f"), S->VolumeWorld * 100.f); }).OnChanged_Lambda([S](float V) { S->VolumeWorld = V / 100.f; S->Save(); }));
		Add(SNew(SSailSlider).Label(TEXT("Weather")).Min(0.f).Max(100.f).Step(5.f).Value_Lambda([S]() { return S->VolumeWeather * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%.0f"), S->VolumeWeather * 100.f); }).OnChanged_Lambda([S](float V) { S->VolumeWeather = V / 100.f; S->Save(); }));
		Add(SNew(SSailSlider).Label(TEXT("Horns and voices")).Min(0.f).Max(100.f).Step(5.f).Value_Lambda([S]() { return S->VolumeSignals * 100.f; })
			.ValueText_Lambda([S]() { return FString::Printf(TEXT("%.0f"), S->VolumeSignals * 100.f); }).OnChanged_Lambda([S](float V) { S->VolumeSignals = V / 100.f; S->Save(); }));
		// "Larus atricilla" is CC BY 3.0: the game must credit it (docs/licences, CREDITS.md).
		Help = TEXT("On board is the wind in your ears and the rig, the sails, the hull and the gear; Lake and shore the birds, the marina "
			"and other boats; Horns and voices the sound signals and calls. Mono audio and sound captions are under Accessibility.\n\n"
			"Every sound is synthesised from the wind, water and boat, with a few recorded samples from Wikimedia Commons: "
			"\"Larus atricilla\" by Tony Phillips (CC BY 3.0); \"Gull 1\" by avphillips and \"Rain on a veranda\" by ezwa (public domain).");
		break;
	case 3:
		Section(TEXT("Sailing"));
		Add(SNew(SSailChoice).Label(TEXT("Difficulty")).Options({ TEXT("Easy sailing"), TEXT("Realistic") }).Index_Lambda([S]() { return S->Difficulty == ESailingDifficulty::Easy ? 0 : 1; })
			.OnChanged_Lambda([S](int32 I) { S->Difficulty = I == 0 ? ESailingDifficulty::Easy : ESailingDifficulty::Realistic; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Learning mode")).Options({ TEXT("On"), TEXT("Off") }).Index_Lambda([S]() { return S->bLearningMode ? 0 : 1; })
			.OnChanged_Lambda([S](int32 I) { S->bLearningMode = I == 0; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Trim assist")).Options({ TEXT("On"), TEXT("Off") }).Index_Lambda([S]() { return S->bTrimAssist ? 0 : 1; })
			.OnChanged_Lambda([S](int32 I) { S->bTrimAssist = I == 0; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Show crew")).Options({ TEXT("On"), TEXT("Off") }).Index_Lambda([S]() { return S->bShowCrew ? 0 : 1; })
			.OnChanged_Lambda([S](int32 I) { S->bShowCrew = I == 0; S->Save(); })
			.Note(TEXT("Your boat's crew figures. Hidden, they still sail with you: their weight, hiking and trimming are the same.")));
		Add(SNew(SSailChoice).Label(TEXT("Controls")).Options({ TEXT("Simple"), TEXT("Full") }).Index_Lambda([S]() { return S->ControlLayout == ESailingControlLayout::Simple ? 0 : 1; })
			.OnChanged_Lambda([S](int32 I) { S->ControlLayout = I == 0 ? ESailingControlLayout::Simple : ESailingControlLayout::Full; S->Save(); })
			.Note(TEXT("Easy always uses Simple: tiller, mainsheet, jib sheet and hiking; the crew handles the rest.")));
		Section(TEXT("Mode"));
		Add(SNew(SSailChoice).Label(TEXT("Mode")).Options({ TEXT("Career"), TEXT("Free Sail") }).Index_Lambda([]() { return SailCareer::IsFreeSail() ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bFreeSail = I == 1; S->Save(); })
			.Note(TEXT("Free Sail opens every world, boat and mode and earns no medals. The title screen has the same switch.")));
		Section(TEXT("Units"));
		Add(SNew(SSailChoice).Label(TEXT("Speed")).Options({ TEXT("Knots"), TEXT("mph"), TEXT("km/h") }).Index_Lambda([S]() { return S->SpeedUnits; })
			.OnChanged_Lambda([S](int32 I) { S->SpeedUnits = I; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Depth")).Options({ TEXT("Feet"), TEXT("Metres"), TEXT("Fathoms") }).Index_Lambda([S]() { return S->DepthUnits; })
			.OnChanged_Lambda([S](int32 I) { S->DepthUnits = I; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Headings")).Options({ TEXT("Magnetic"), TEXT("True") }).Index_Lambda([S]() { return S->bHeadingsTrue ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bHeadingsTrue = I == 1; S->Save(); })
			.Note(TEXT("Galveston applies 1°28′ E. Lake Ray Hubbard's headings are always true.")));
		Section(TEXT("Sessions"));
		Add(SNew(SSailChoice).Label(TEXT("Start when loaded")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bAutoStart ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bAutoStart = I == 1; S->Save(); }));
		Add(SNew(SSailChoice).Label(TEXT("Pause when unfocused")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bPauseOnFocusLoss ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bPauseOnFocusLoss = I == 1; S->Save(); S->ApplyDisplay(); }));
		Section(TEXT("Privacy"));
		Add(SNew(SSailChoice).Label(TEXT("Send crash reports")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bSendCrashReports ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bSendCrashReports = I == 1; S->Save(); S->ApplyCrashReports(); })
			.Note(TEXT("When the game crashes, send the crash, the game's log and where you were sailing to the developer. No name, account or screenshot.")));
		Help = TEXT("Learning mode explains what the boat is doing; Game mode keeps score. The physics is the same in both.\n\n"
			"Off, Start when loaded holds the loading screen until you press Enter, so the first frame you see is smooth.");
		break;
	default:
	{
		static const TArray<int32> Texts = { 100, 115, 130, 150 };
		const TSharedRef<SSailChoice> TextSize = SNew(SSailChoice).Label(TEXT("Text size")).Options({ TEXT("100%"), TEXT("115%"), TEXT("130%"), TEXT("150%") })
			.Index_Lambda([S, IndexOf]() { return IndexOf(Texts, S->TextScale); })
			.OnChanged_Lambda([S, Rebuild](int32 I) { S->TextScale = Texts[I]; S->Save(); Rebuild(); })
			.Note(TEXT("Body text, notes and instrument labels. The HUD takes it at the next session."));
		Add(TextSize);
		KeepFocus(E, TEXT("TextSize"), TextSize);
		Add(SNew(SSailChoice).Label(TEXT("Port and starboard colours")).Options({ TEXT("Red and green") }).Index(0)
			.Note(TEXT("The HUD pairs every side colour with a letter (P and S) or a word, so it never relies on colour alone.")));
		// Slice sound pass (the sound plan's accessibility rows).
		Add(SNew(SSailChoice).Label(TEXT("Sound captions")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bSoundCaptions ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bSoundCaptions = I == 1; S->Save(); })
			.Note(TEXT("Horn signals with their meaning, thunder and crew calls, with the side they come from.")));
		Add(SNew(SSailChoice).Label(TEXT("Mono audio")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bMonoAudio ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bMonoAudio = I == 1; S->Save(); })
			.Note(TEXT("Every sound in both ears, for hearing on one side or a single speaker. Applies from the next session.")));
		// Lightning comfort (docs/lightning-comfort/).
		Add(SNew(SSailChoice).Label(TEXT("Reduce lightning flashes")).Options({ TEXT("Off"), TEXT("On") }).Index_Lambda([S]() { return S->bReduceFlashes ? 1 : 0; })
			.OnChanged_Lambda([S](int32 I) { S->bReduceFlashes = I == 1; S->Save(); })
			.Note(TEXT("Lightning lights the sky and the water more softly, fading in and out, at most once a second. The thunder is the same.")));
		Help = TEXT("Every screen works with the keyboard, a controller or the mouse; the prompts follow whichever you used last.");
		break;
	}
	}
	if (!bGraphicsPicker)
	{
		// Every tab ends with the credits (fonts, sounds, data and the engine).
		Rows->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
		[
			SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(14.f, 6.f)).OnClicked_Lambda([this]() { Push(ESailScreen::Credits); })
			[ SailUI::Text(TEXT("Credits and licences"), EType::Ui, Fg) ]
		];
		// UI overhaul: the developers' component page (every token, type style and shared widget on one screen).
		if (USailingSettings::DeveloperTools())
		{
			Rows->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(14.f, 6.f)).OnClicked_Lambda([this]() { Push(ESailScreen::Components); })
				[ SailUI::Text(TEXT("Component page (developer)"), EType::Ui, Fg) ]
			];
		}
	}
	const TSharedRef<SWidget> HelpSheet = GraphicsSheet ? GraphicsSheet.ToSharedRef() : PanelBox(SailUI::Text(Help, EType::Body, Muted, true));
	const TSharedRef<SWidget> RowsSheet = PaperSheet(
		SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(24.f) + SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)[ Rows ],
		FMargin(18.f, 16.f, 8.f, 16.f), RadiusCard, Paper, PaperLine);
	PaperScope.Reset();
	// The PC's menu sweep (Nov 4): every list follows the keyboard's focus (Graphics and Gameplay run past 1080 lines, and
	// the focus used to go on below the screen, unseen).
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Header(TEXT("Settings"), Tabs[SettingsTab], 0) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 20.f)[ TabRow ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(0.f, 0.f, 20.f, 0.f)[ RowsSheet ]
			+ SHorizontalBox::Slot().FillWidth(0.38f).VAlign(GraphicsSheet ? VAlign_Fill : VAlign_Top)[ HelpSheet ]
		];
	if (SettingsTab == 0)
	{
		E.Footer = bGraphicsPicker
			? PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Choose")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Cancel")) }, FString())
			: PromptBar({ Prompt(TEXT("← →"), TEXT("← →"), TEXT("Change")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Options")),
				Prompt(TEXT("F"), TEXT("X"), TEXT("Apply")), Prompt(TEXT("Tab"), TEXT("Y"), TEXT("Actions")), Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Tab")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, FString());
	}
	else E.Footer = PromptBar({ Prompt(TEXT("← →"), TEXT("← →"), TEXT("Change")), Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Tab")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, TEXT("Changes apply at once and are saved"));
	return E;
}

// ---------------------------------------------------------------- 5.11 Controls

namespace SailFrontEndImpl
{
	enum EControlTask { Helm, Deck, Navigation, Camera, Ships, Menus };
	static const TCHAR* ControlTasks[] = { TEXT("Helm & sails"), TEXT("Deck & crew"), TEXT("Navigation"), TEXT("Camera & photo"), TEXT("Ships"), TEXT("Menus & help") };
	static EControlTask TaskFor(FName A)
	{
		if (SailingBindings::IsStationAction(A) || A == TEXT("Hike") || A == TEXT("DockLines") || A == TEXT("Board")
			|| A == TEXT("Righting") || A == TEXT("ResetBoat")) return Deck;
		if (A == TEXT("Chart") || A == TEXT("Gps") || A == TEXT("Bearing") || A == TEXT("ClearPlot")
			|| A == TEXT("Wrist") || A == TEXT("Logbook")) return Navigation;
		if (A == TEXT("CockpitView") || A == TEXT("ChangeView") || A == TEXT("Photo") || A == TEXT("Replay")
			|| SailingBindings::IsPhotoAction(A)) return Camera;
		if (SailingBindings::IsWalkAction(A) || SailingBindings::IsOrdersAction(A)) return Ships;
		if (A == TEXT("Menu") || A == TEXT("GameMenu") || A == TEXT("ControlsCard") || A == TEXT("ToggleHud")
			|| A == TEXT("CoachWhy") || A == TEXT("LastTip") || A == TEXT("LessonSteps")
			|| A == TEXT("ToggleLearning") || A == TEXT("ToggleDifficulty")) return Menus;
		return Helm;
	}
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildBoatCommands()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	auto Items = SNew(SVerticalBox);
	Items->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[ SailUI::Text(TEXT("Boat commands"), EType::CardTitleM, Fg) ];
	auto Add = [&](const TCHAR* Label, FName Action)
	{
		auto Button = SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 8.f))
			.OnClicked_Lambda([this, Action]()
			{
				if (auto* Boat = Pawn()) Boat->RunBoatCommand(Action);
				Close();
			})[ SailUI::Text(Label, EType::Ui, Fg, true) ];
		Items->AddSlot().AutoHeight().Padding(0.f, 3.f)[ Button ];
		if (!E.Focus) E.Focus = Button;
	};
	if (auto* Boat = Pawn())
	{
		const auto& Config = Boat->GetBoatModel().GetConfig();
		if (!Config.Engines.empty()) Add(TEXT("Engine neutral"), TEXT("EngineNeutral"));
		if (!Config.ReefLuffFraction.empty()) Add(TEXT("Cycle reef"), TEXT("Reef"));
		if (Config.HasSpinnaker()) Add(TEXT("Spinnaker up / down"), TEXT("Spinnaker"));
		if (Config.HasBoard()) Add(TEXT("Board up / down"), TEXT("Board"));
		Add(TEXT("Dock lines"), TEXT("DockLines"));
		Add(USailingSettings::Get()->bLearningMode ? TEXT("Turn learning off") : TEXT("Turn learning on"), TEXT("ToggleLearning"));
	}
	Add(TEXT("Cancel"), NAME_None);
	E.Content = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Center)
	[ SNew(SBox).WidthOverride(410.f)[ PanelBox(Items) ] ];
	PaperScope.Reset();
	E.Footer = PromptBar({ Prompt(TEXT("↑ ↓"), TEXT("D-pad"), TEXT("Choose")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Cancel")) }, TEXT("Left stick steers while sailing"));
	return E;
}

void SSailFrontEnd::SetControlGroup(int32 Group)
{
	constexpr int32 N = UE_ARRAY_COUNT(SailFrontEndImpl::ControlTasks);
	ControlGroup = (Group + N) % N;
	FocusedControlRow = INDEX_NONE;
	ControlsMessage.Reset();
	RebuildKeeping(NAME_None);
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildControls()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	ASailboatPawn* P = Pawn();
	if (P) P->UIBuildKeyRows();
	static const TArray<ASailboatPawn::FKeyRow> Empty;
	const auto& Keys = P ? P->GetKeyRows() : Empty;
	if (Keys.IsValidIndex(ListeningRow))
	{
		FScopedPaper Scope;
		auto Cancel = ActionButton(TEXT("Cancel"), FSimpleDelegate::CreateLambda([this]() { ListenControls(INDEX_NONE, false); }), false);
		E.Focus = Cancel;
		E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(600.f)
			[
				PanelBox(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Keys[ListeningRow].Label, EType::Eyebrow, Accent, true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f)
				[ SailUI::Text(bListeningPad ? TEXT("Press a button or the D-pad") : TEXT("Press a keyboard key"), EType::CardTitleM, Fg, true) ]
				+ SVerticalBox::Slot().AutoHeight()
				[ TextAttr(TAttribute<FText>::CreateLambda([this]() { return FText::FromString(ControlsMessage); }), EType::Body, FSlateColor(Muted), true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ Cancel ], FMargin(28.f))
			]
		];
		FScopedPaper Glass(false);
		E.Footer = PromptBar({ Prompt(TEXT("Esc"), TEXT("B"), TEXT("Cancel")) }, FString());
		return E;
	}

	auto Tasks = SNew(SHorizontalBox);
	for (int32 I = 0; I < UE_ARRAY_COUNT(ControlTasks); ++I)
	{
		Tasks->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(SSailButton).Look(EButtonLook::Chip).IsSelected(ControlGroup == I).Padding(FMargin(14.f, 5.f))
			.OnClicked_Lambda([this, I]() { SetControlGroup(I); })[ SailUI::Text(ControlTasks[I], EType::Label, ControlGroup == I ? Ink : Fg) ]
		];
	}

	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	auto Rows = SNew(SVerticalBox);
	auto SelectedRow = [this]() -> const ASailboatPawn::FKeyRow*
	{
		const auto* Boat = Pawn();
		return Boat && Boat->GetKeyRows().IsValidIndex(FocusedControlRow) ? &Boat->GetKeyRows()[FocusedControlRow] : nullptr;
	};
	if (ControlGroup == Camera)
	{
		Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)[ SailUI::Text(TEXT("Look · mouse / right stick     Zoom · mouse wheel"), EType::Ui, Muted, true) ];
	}
	auto Columns = [](TSharedRef<SWidget> Name, TSharedRef<SWidget> Keyboard, TSharedRef<SWidget> Controller)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.46f).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[ Name ]
			+ SHorizontalBox::Slot().FillWidth(0.24f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[ Keyboard ]
			+ SHorizontalBox::Slot().FillWidth(0.30f).VAlign(VAlign_Center)[ Controller ];
	};
	for (int32 I = 0; I < Keys.Num(); ++I)
	{
		const auto& Row = Keys[I];
		if (TaskFor(Row.Action) != ControlGroup) continue;
		const bool bFixed = !Row.PadKey.IsValid() && Row.PadAxis.IsValid();
		auto Cell = [&](bool bPad) -> TSharedRef<SWidget>
		{
			if (!bPad && Row.Action == TEXT("BoatCommands") && !Row.Key.IsValid()) return SailUI::Text(TEXT("Controller only"), EType::Ui, Muted, true);
			if (!bPad && Row.Action == TEXT("Menu")) return SailUI::Text(TEXT("Esc (fixed)"), EType::Ui, Muted);
			if (bPad && bFixed) return SailUI::Text(SailingBindings::PadColumnText(Row.PadKey, Row.PadAxis), EType::Ui, Muted, true);
			const FKey Key = bPad ? Row.PadKey : Row.Key;
			FString Caption = Key.IsValid() ? SailInputDiagram::Gesture(Row.Action, Key) + SailingBindings::KeyLabel(Key) : FString(TEXT("Assign"));
			if (bPad && !Key.IsValid() && Row.Action == TEXT("Righting"))
				Caption = SailingBindings::KeyLabel(SailingBindings::RightingPadKey(GetDefault<USailingInputSettings>()->GetBindings())) + TEXT(" · capsized");
			auto Button = SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 6.f))
				.OnClicked_Lambda([this, I, bPad]() { ListenControls(I, bPad); })
				.OnFocused_Lambda([this, I, bPad]() { FocusedControlRow = I; bFocusedPad = bPad; })
				[ SailUI::Text(Caption, EType::Button, Key.IsValid() ? Fg : Accent, true) ];
			if (!E.Focus || (FocusedControlRow == I && bPad == (!Row.Key.IsValid() || Row.Action == TEXT("Menu") || (bFocusedPad && !bFixed)))) E.Focus = Button;
			return Button;
		};
		auto Keyboard = Cell(false);
		Rows->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[ Columns(SailUI::Text(Row.Label, EType::Ui, Fg, true), Keyboard, Cell(true)) ];
	}
	auto KeySheet = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 12.f, 10.f)
		[ Columns(SailUI::Text(TEXT("Action"), EType::Eyebrow, Accent), SailUI::Text(TEXT("Keyboard"), EType::Eyebrow, Accent), SailUI::Text(TEXT("Controller"), EType::Eyebrow, Accent)) ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(24.f)
			+ SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)[ Rows ]
		], FMargin(18.f));
	// Derive the layout from the bindings, including changes made after choosing a preset.
	const auto* Inputs = GetDefault<USailingInputSettings>();
	auto IsLayout = [Inputs](bool bHelm)
	{
		TArray<FSailingKeyBinding> Expected;
		SailingBindings::ControllerPreset(Expected, Inputs->GetDefaults(), bHelm);
		for (const auto& B : Inputs->GetBindings())
		{
			if (!B.Key.IsGamepadKey()) continue;
			int32 Index = Expected.IndexOfByPredicate([&B](const auto& Other)
			{
				return B.Action == Other.Action && B.Key == Other.Key && B.Scale == Other.Scale;
			});
			if (Index == INDEX_NONE) return false;
			Expected.RemoveAtSwap(Index);
		}
		return Expected.IsEmpty();
	};
	const FString Layout = IsLayout(false) ? TEXT("Original") : IsLayout(true) ? TEXT("Helm") : TEXT("Custom");
	auto PadPreset = [this, P](bool bHelm)
	{
		return SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(10.f, 6.f)).IsEnabled(P != nullptr)
			.OnClicked_Lambda([this, bHelm]()
			{
				Confirm(bHelm ? TEXT("Replace controller bindings with Helm? A/B move crew, D-pad up/down adjusts backstay and Y opens boat commands. Keyboard stays unchanged.")
					: TEXT("Restore original controller bindings? D-pad moves crew, A/B adjust backstay and Y toggles learning. Keyboard stays unchanged."),
					bHelm ? TEXT("Use Helm") : TEXT("Original"), [this, bHelm]()
					{
						if (auto* Boat = Pawn())
						{
							const auto* S = GetDefault<USailingInputSettings>();
							auto Keys = S->GetBindings();
							SailingBindings::ControllerPreset(Keys, S->GetDefaults(), bHelm);
							ControlsUndo = MakeShared<FSailControlsUndo>();
							Boat->UIRestoreBindings(Keys, S->KeymapVersion);
							ControlsMessage = bHelm ? TEXT("Helm saved. Y opens boat commands.") : TEXT("Original controller saved.");
							RebuildKeeping(NAME_None);
						}
					});
			})[ SailUI::Text(bHelm ? TEXT("Helm") : TEXT("Original"), EType::Button, Fg) ];
	};
	auto Preset = [this, P](bool bClassic)
	{
		return SNew(SSailButton).Look(EButtonLook::Secondary).Padding(FMargin(12.f, 8.f)).IsEnabled(P != nullptr)
			.OnClicked_Lambda([this, bClassic]()
			{
				Confirm(bClassic ? TEXT("Replace all keyboard and controller bindings with Classic? Hike moves to F and V, chart to P and reset to R.")
					: TEXT("Replace all keyboard and controller bindings with the defaults?"),
					bClassic ? TEXT("Use Classic") : TEXT("Restore"), [this, bClassic]()
					{
						if (ASailboatPawn* Boat = Pawn())
						{
							ControlsUndo = MakeShared<FSailControlsUndo>();
							if (bClassic) Boat->ResetKeysClassic();
							else Boat->ResetKeys();
							ControlsMessage = bClassic ? TEXT("Classic layout saved.") : TEXT("Default layout saved.");
							RebuildKeeping(NAME_None);
						}
					});
			})[ SailUI::Text(bClassic ? TEXT("Classic layout") : TEXT("Restore defaults"), EType::Button, Fg, true) ];
	};
	auto HelpSheet = PanelBox(SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)
				[ SNew(SailInputDiagram::SInputDiagram).Row_Lambda(SelectedRow) ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)
			[ TextAttr(TAttribute<FText>::CreateLambda([SelectedRow]()
				{
					const auto* R = SelectedRow();
					return R ? FText::FromString(SailInputDiagram::Describe(*R)) : FText::GetEmpty();
				}), EType::Ui, FSlateColor(Fg), true) ]
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Controller presets   /   ") + Layout, EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 10.f)
			[ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f,0.f,6.f,0.f)[ PadPreset(false) ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ PadPreset(true) ] ]
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Both devices"), EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 8.f)
			[ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.15f).Padding(0.f,0.f,6.f,0.f)[ Preset(false) ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ Preset(true) ] ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SSailButton).Look(EButtonLook::Secondary).IsEnabled(ControlsUndo.IsValid()).Padding(FMargin(12.f, 8.f))
				.OnClicked_Lambda([this]()
				{
					if (ASailboatPawn* Boat = Pawn(); Boat && ControlsUndo)
					{
						Boat->UIRestoreBindings(ControlsUndo->Bindings, ControlsUndo->Version);
						ControlsUndo.Reset();
						ControlsMessage = TEXT("Previous bindings restored.");
						RebuildKeeping(NAME_None);
					}
				})[ SailUI::Text(TEXT("Undo last change"), EType::Button, Fg, true) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 20.f, 0.f, 8.f)
			[ SailUI::Text(ControlsMessage, EType::Ui, Accent, true) ]
			+ SVerticalBox::Slot().AutoHeight()
			[ SailUI::Text(TEXT("Select a binding to edit. Changes save immediately."), EType::Body, Muted, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f)
			[ SailUI::Text(TEXT("Esc or B cancels. Sticks and triggers are fixed."), EType::Body, Muted, true) ]
		]);
	PaperScope.Reset();
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ ScreenHeader(TEXT("Controls"), TEXT("Keys and buttons")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 20.f)[ Tasks ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.68f).Padding(0.f, 0.f, 20.f, 0.f)[ KeySheet ]
			+ SHorizontalBox::Slot().FillWidth(0.32f)[ HelpSheet ]
		];
	TArray<Prompt> Prompts = { Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")) };
	Prompts.Add(Prompt(TEXT("Q / E"), TEXT("LB / RB"), bGameMenu ? TEXT("Tabs") : TEXT("Group")));
	Prompts.Add(Prompt(TEXT("Esc"), TEXT("B"), bGameMenu ? TEXT("Close") : TEXT("Back")));
	E.Footer = PromptBar(Prompts, FString());
	return E;
}

// ---------------------------------------------------------------- Credits

SSailFrontEnd::FEntry SSailFrontEnd::BuildCredits()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const TArray<SailCatalog::FCreditLine> Lines = SailCatalog::Credits();
	FString Title = TEXT("Credits and licences");
	TOptional<FScopedPaper> PaperScope;   // the credits are a sheet of chart paper (UI overhaul phase 2)
	PaperScope.Emplace();
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (const SailCatalog::FCreditLine& L : Lines)
	{
		switch (L.Kind)
		{
		case SailCatalog::ECreditKind::Notice:
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)[ SailUI::Text(L.Text, EType::CardTitleS, Fg, true) ];
			break;
		case SailCatalog::ECreditKind::Heading1:
			Title = L.Text;   // the page's own title heads the screen
			break;
		case SailCatalog::ECreditKind::Heading2:
			Rows->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 8.f)[ SailUI::Text(L.Text, EType::CardTitleS, Accent, true) ];
			break;
		case SailCatalog::ECreditKind::Heading3:
			Rows->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f)[ SailUI::Text(L.Text, EType::Eyebrow, Accent, true) ];
			break;
		case SailCatalog::ECreditKind::Bullet:
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 12.f, 0.f)[ SailUI::Text(TEXT("\u2022"), EType::Body, Dim) ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SailUI::Text(L.Text, EType::Body, Muted, true) ]
			];
			break;
		default:
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ SailUI::Text(L.Text, EType::Body, Muted, true) ];
			break;
		}
	}
	Rows->AddSlot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)[ SailUI::Text(TEXT("The sources and licences of the game's data, art and sound."), EType::Small, Dim, true) ];
	CreditsScroll = SNew(SScrollBox).ScrollBarAlwaysVisible(true) + SScrollBox::Slot().Padding(0.f, 0.f, 18.f, 0.f)[ Rows ];
	const TSharedRef<SWidget> CreditsSheet = PanelBox(CreditsScroll.ToSharedRef(), FMargin(26.f, 22.f));
	PaperScope.Reset();
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Header(TEXT("Credits"), Title, 0) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 24.f, 0.f, 90.f)
		[
			// A reading measure, not the full width of a wide screen.
			SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).MaxWidth(1180.f)[ CreditsSheet ]
		];
	// No focus target: the front end itself takes the keys and scrolls.
	E.Footer = PromptBar({ Prompt(TEXT("\u2191 \u2193"), TEXT("\u2191 \u2193"), TEXT("Scroll")), Prompt(TEXT("PgUp / PgDn"), TEXT("LB / RB"), TEXT("Page")),
		Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, FString());
	return E;
}

// ---------------------------------------------------------------- Logbook (UI overhaul phase 3)

SSailFrontEnd::FEntry SSailFrontEnd::BuildLogbook()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	// The logbook is the heart of the career (Bean, Nov 15): what you have sailed in all, the sails you have logged, and
	// this sail's page the way a navigator keeps one. Two sheets of chart paper; the header and prompt bar stay on glass.
	const ASailboatPawn* P = Pawn();
	const FSailSave::FProgress& Saved = SailSaveStore::Progress();
	int32 Medals = 0;
	for (const FSailSave::FLessonRecord& Lesson : Saved.Lessons) if (!Lesson.Medal.IsEmpty()) ++Medals;
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	auto Rule = []() -> TSharedRef<SWidget> { return SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(OnSurface(Line), 0.f)) ]; };
	auto Big = [](const FString& Value, const FString& Label) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Value, EType::InstrumentBig, Fg) ]
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Label, EType::Label, Muted) ];
	};

	// Left: the totals, and the sails already in the book (each session's file in Saved/Logbook, newest first).
	LogFiles.Reset();
	IFileManager::Get().FindFiles(LogFiles, *(FPaths::ProjectSavedDir() / TEXT("Logbook") / TEXT("*.json")), true, false);
	LogFiles.Sort([](const FString& A, const FString& B) { return A > B; });   // "<date> <time> <area>": the newest first
	// The save counts finished sails; a sail whose file is in the book counts too (so the number never reads under the list).
	const int32 SailCount = FMath::Max(Saved.LogbookSessions, LogFiles.Num());
	TSharedRef<SVerticalBox> Totals = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Sailing totals"), EType::Eyebrow, Accent) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Big(FString::Printf(TEXT("%.1f"), Saved.LogbookMiles), TEXT("Distance (nm)")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Big(FString::Printf(TEXT("%.1f"), Saved.HoursSailed), TEXT("Hours")) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 14.f)[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::FromInt(SailCount), TEXT("Sails")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::FromInt(Medals), TEXT("Medals")) ]
			+ SHorizontalBox::Slot().FillWidth(1.65f)[ Fact(FString::FromInt(Saved.Certificates.Num()), TEXT("Certificates"), true) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 8.f)[ SailUI::Text(TEXT("Recent sails"), EType::Eyebrow, Accent) ];
	// A blank filename represents the current sail. Never show its on-disk copy as a second trip.
	if ((bGameMenu || Current() == ESailScreen::Pause) && P && !P->GetLogbook().GetEntries().IsEmpty())
	{
		LogFiles.Remove(FPaths::GetCleanFilename(P->GetLogbook().GetFilePath()));
		LogFiles.Insert(FString(), 0);
	}
	LogIndex = INDEX_NONE;
	LogRows.Reset();
	LogList = SNew(SScrollBox);
	for (int32 I = 0; I < LogFiles.Num(); ++I)
	{
		FString When, Where;
		if (LogFiles[I].IsEmpty())
		{
			When = TEXT("Current sail");
			Where = P->GetLogbook().GetArea();
		}
		else
		{
			const FString Base = FPaths::GetBaseFilename(LogFiles[I]);
			FLogbook::ListLabel(Base, When, Where);
			// Filenames only store 40 characters of the area. Use the water name if the
			// launch description was cut short. The open page has the full name from JSON.
			if (Base.Mid(16).Len() == 40)
			{
				int32 Comma;
				if (Where.FindChar(TCHAR(','), Comma)) Where.LeftInline(Comma);
				else Where += TEXT("…");
			}
			if (Where.IsEmpty()) Where = Base;
		}
		TSharedRef<SWidget> Row = SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(0.f))
			.OnClicked_Lambda([this, I]() { SelectLog(I); })
			[
				SNew(SBorder).Padding(FMargin(12.f, 8.f))
				.BorderImage_Lambda([this, I]() { return Rounded(LogIndex == I ? AccentDeep.CopyWithNewOpacity(0.12f) : FLinearColor::Transparent, RadiusButton,
					LogIndex == I ? AccentDeep : PaperLine, LogIndex == I ? 2.f : 1.f); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Where, EType::Button, Fg, true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[ SailUI::Text(When, EType::Small, Muted, true) ]
				]
			];
		LogRows.Add(Row);
		LogList->AddSlot().Padding(0.f, 0.f, 10.f, 6.f)[ Row ];
	}
	if (LogFiles.IsEmpty()) LogList->AddSlot()[ SailUI::Text(TEXT("No saved sails yet."), EType::Ui, Muted, true) ];
	Totals->AddSlot().FillHeight(1.f)[ LogList.ToSharedRef() ];
	const TSharedRef<SWidget> TotalsSheet = PanelBox(Totals, FMargin(22.f, 20.f));
	PaperScope.Reset();
	LogPage = SNew(SBox);
	SelectLog(0);
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ ScreenHeader(TEXT("Logbook"), TEXT("Your sailing")) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, bGameMenu ? 0.f : 20.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(0.f, 0.f, 20.f, 0.f)[ TotalsSheet ]
			+ SHorizontalBox::Slot().FillWidth(0.67f)[ LogPage.ToSharedRef() ]
		];
	TArray<Prompt> LogPrompts;
	if (LogFiles.Num() > 1) LogPrompts.Add(Prompt(TEXT("← →"), TEXT("← →"), TEXT("Switch sail")));
	if (!LogFiles.IsEmpty())
	{
		LogPrompts.Add(Prompt(TEXT("↑ ↓"), TEXT("↑ ↓"), TEXT("Scroll")));
		LogPrompts.Add(Prompt(TEXT("PgUp / PgDn"), bGameMenu ? TEXT("LT / RT") : TEXT("LB / RB"), TEXT("Page")));
	}
	LogPrompts.Add(Prompt(TEXT("Esc"), TEXT("B"), bGameMenu ? TEXT("Close") : TEXT("Back")));
	E.Footer = PromptBar(LogPrompts, FString());
	return E;
}

void SSailFrontEnd::SelectLog(int32 Index)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	if (Index == LogIndex && LogIndex != INDEX_NONE) return;
	LogIndex = LogFiles.IsValidIndex(Index) ? Index : INDEX_NONE;
	if (LogRows.IsValidIndex(LogIndex))
		LogList->ScrollDescendantIntoView(LogRows[LogIndex].Pin(), false, EDescendantScrollDestination::IntoView);

	FLogbook Archive;
	const FLogbook* Log = nullptr;
	FString Date;
	if (LogIndex != INDEX_NONE)
	{
		const FString& File = LogFiles[LogIndex];
		if (File.IsEmpty())
		{
			Date = TEXT("Current sail");
			if (const ASailboatPawn* Boat = Pawn()) Log = &Boat->GetLogbook();
		}
		else
		{
			FString Area;
			FLogbook::ListLabel(FPaths::GetBaseFilename(File), Date, Area);
			if (FLogbook::ReadArchive(FPaths::ProjectSavedDir() / TEXT("Logbook") / File, Archive)) Log = &Archive;
		}
	}
	FScopedPaper PaperScope;
	LogScroll = SNew(SScrollBox);
	if (!Log || Log->GetEntries().IsEmpty())
	{
		const bool bEmpty = LogIndex == INDEX_NONE;
		LogScroll->AddSlot()[ SailUI::Text(bEmpty ? TEXT("Your first sail starts the log") : TEXT("Could not open this sail"), EType::CardTitleM, Fg, true) ];
		LogScroll->AddSlot().Padding(0.f, 12.f)[ SailUI::Text(bEmpty
			? TEXT("Cast off to record your route, speed and conditions. Events appear as they happen, with a watch entry every half hour.")
			: TEXT("This record is missing or incomplete. Select another sail to view its entries."), EType::Body, Muted, true) ];
	}
	else
	{
		const TArray<FLogEntry>& Entries = Log->GetEntries();
		const FLogEntry& Last = Entries.Last();
		LogScroll->AddSlot()[ SailUI::Text(Date, EType::Eyebrow, Accent, true) ];
		LogScroll->AddSlot().Padding(0.f, 4.f)[ SailUI::Text(Log->GetArea(), EType::CardTitle, Fg, true) ];
		LogScroll->AddSlot()[ SailUI::Text(Log->GetBoat(), EType::Body, Muted, true) ];
		LogScroll->AddSlot().Padding(0.f, 16.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%.1f nm"), Last.LogNm), TEXT("Distance")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%.1f h"), (Last.UnixTime - Log->SessionStartUnix) / 3600.0), TEXT("Duration")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%.1f kn"), Log->MaxSpeedKnots), TEXT("Top speed")) ]
		];
		LogScroll->AddSlot().Padding(0.f, 8.f)[ SailUI::Text(TEXT("Ship's log  ·  Newest first"), EType::Eyebrow, Accent) ];
		for (int32 I = Entries.Num() - 1; I >= 0; --I)
		{
			const FLogEntry& L = Entries[I];
			const bool bWatch = L.Kind == TEXT("Watch");
			const FString Course = FString::Printf(TEXT("%s   ·   Course %03.0f° T   ·   %.1f kn"),
				*FLogbook::FormatPosition(L.Latitude, L.Longitude), L.CourseTrue, L.SpeedKnots);
			const FString Conditions = FString::Printf(TEXT("Log %.1f nm   ·   Wind from %03.0f° at %.0f kn   ·   Sea %.1f m"), L.LogNm, L.WindFromDeg, L.WindKnots, L.SeaMeters);
			LogScroll->AddSlot()[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(PaperLine, 0.f)) ] ];
			LogScroll->AddSlot().Padding(0.f, 14.f, 14.f, 14.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 22.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(L.Clock, EType::Button, Fg) ]
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(bWatch ? TEXT("Watch") : TEXT("Event"), EType::Label, bWatch ? Muted : Port) ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(L.Remarks.IsEmpty() ? FString::Printf(TEXT("Heading %03.0f° magnetic"), L.HeadingMagnetic) : L.Remarks, EType::Ui, Fg, true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[ SailUI::Text(Course, EType::Small, Muted, true) ]
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Conditions, EType::Small, Muted, true) ]
				]
			];
		}
	}
	LogPage->SetContent(PanelBox(LogScroll.ToSharedRef(), FMargin(26.f, 22.f)));
}

// ---------------------------------------------------------------- the game menu (HUD coaching plan slice 3)

const TArray<SSailFrontEnd::FGameMenuTab>& SSailFrontEnd::GameMenuTabs()
{
	// docs/game-menu/: the sections you look up while sailing, in the order the tab strip shows them. A new section is a
	// screen with a builder (SSailFrontEnd::Build) and a row here; its hotkey is the boat command that opens it.
	static const TArray<FGameMenuTab> Tabs = {
		{ ESailScreen::Lesson, TEXT("Lesson"), TEXT("") },
		{ ESailScreen::Chart, TEXT("Chart"), TEXT("Chart") },
		{ ESailScreen::Logbook, TEXT("Logbook"), TEXT("Logbook") },
		{ ESailScreen::Handbook, TEXT("Handbook"), TEXT("") },
		{ ESailScreen::Controls, TEXT("Controls"), TEXT("") },
	};
	return Tabs;
}

int32 SSailFrontEnd::GameMenuTabIndex(ESailScreen Screen)
{
	const TArray<FGameMenuTab>& Tabs = GameMenuTabs();
	for (int32 I = 0; I < Tabs.Num(); ++I) if (Tabs[I].Screen == Screen) return I;
	return INDEX_NONE;
}

int32 SSailFrontEnd::StepGameMenuTab(int32 Index, int32 Dir)
{
	const int32 N = GameMenuTabs().Num();
	if (N == 0) return INDEX_NONE;
	return ((FMath::Max(Index, 0) + Dir) % N + N) % N;
}

bool SSailFrontEnd::GameMenuPauses(ESailMode Mode)
{
	return Mode != ESailMode::Race;
}

void SSailFrontEnd::SetGameMenuTab(int32 Index)
{
	const TArray<FGameMenuTab>& Tabs = GameMenuTabs();
	if (!bGameMenu || !Tabs.IsValidIndex(Index)) return;
	const ESailScreen To = Tabs[Index].Screen;
	if (Stack.Num() && Current() == To) return;
	const int32 From = GameMenuTabIndex(Current());
	if (Current() == ESailScreen::Chart) EndChartTab();
	ListeningRow = -1;
	ChartStick = FVector2D::ZeroVector;
	ChartZoomStick = 0.f;
	if (To == ESailScreen::Chart) { if (ASailboatPawn* P = Pawn()) P->SetChartShownByMenu(true); }
	// The menu is one page deep: the tab's page replaces the last one.
	Stack.Reset();
	Stack.Add(Build(To));
	Show(Stack.Last(), Index >= From);
}

void SSailFrontEnd::EndChartTab()
{
	ChartStick = FVector2D::ZeroVector;
	ChartZoomStick = 0.f;
	if (ASailboatPawn* P = Pawn()) P->SetChartShownByMenu(false);
}

TSharedRef<SWidget> SSailFrontEnd::ScreenHeader(const FString& Eyebrow, const FString& Title) const
{
	using namespace SailUI;
	if (bGameMenu) return SNullWidget::NullWidget;
	return Header(Eyebrow, Title, 0);
}

void SSailFrontEnd::WrapGameMenu(FEntry& E)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	// The world can resume after the transition from Pause to Chart. Read its actual state
	// while the tools are open, including during a confirmation on top of a tab.
	auto Paused = [this]()
	{
		const UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
		return World ? World->IsPaused() : GameMenuPauses(Pending.Mode);
	};
	TSharedRef<SWidget> Status = SNew(SBorder)
		.BorderImage_Lambda([Paused]() { return Rounded(Paused() ? Accent : Caution, RadiusButton); })
		.Padding(FMargin(16.f, 8.f))
		[ TextAttr(TAttribute<FText>::CreateLambda([Paused]()
		{
			return FText::FromString(Paused() ? TEXT("Paused") : TEXT("Still sailing"));
		}), EType::Button, FSlateColor(Ink)) ];
	if (E.Screen == ESailScreen::Confirm)
	{
		E.Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[ Status ]
			+ SVerticalBox::Slot().FillHeight(1.f)[ E.Content.ToSharedRef() ];
		return;
	}

	const TArray<FGameMenuTab>& Tabs = GameMenuTabs();
	const int32 At = GameMenuTabIndex(E.Screen);
	SSailFrontEnd* Self = this;
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 22.f, 0.f)
	[ SailUI::Text(TEXT("Sailing tools"), EType::CardTitleM, Fg) ];
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
	[
		SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([Self, At]() { Self->SetGameMenuTab(StepGameMenuTab(At, -1)); })[ KeyCap(TEXT("Q"), TEXT("LB")) ]
	];
	for (int32 I = 0; I < Tabs.Num(); ++I)
	{
		Row->AddSlot().AutoWidth().Padding(5.f, 0.f)
		[
			SNew(SSailButton).Look(EButtonLook::Chip).IsSelected(I == At).Padding(FMargin(16.f, 6.f)).OnClicked_Lambda([Self, I]() { Self->SetGameMenuTab(I); })
			[ SailUI::Text(Tabs[I].Label, EType::Button, I == At ? Ink : Fg) ]
		];
	}
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
	[
		SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(6.f, 2.f)).OnClicked_Lambda([Self, At]() { Self->SetGameMenuTab(StepGameMenuTab(At, 1)); })[ KeyCap(TEXT("E"), TEXT("RB")) ]
	];

	const auto& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	auto CloseLabel = [&Bindings](SailingBindings::EColumn Column, const TCHAR* Fallback)
	{
		const FKey Key = SailingBindings::Find(Bindings, TEXT("GameMenu"), false, Column);
		return Key.IsValid() ? SailingBindings::KeyLabel(Key) : FString(Fallback);
	};
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			PanelBox(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
			[
				// Keep the state and exit readable even at large type sizes.
				SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[ Row ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[ Status ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(8.f, 6.f)).OnClicked_Lambda([Self]() { Self->Close(); })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ KeyCap(CloseLabel(SailingBindings::EColumn::Keyboard, TEXT("Tab")), CloseLabel(SailingBindings::EColumn::Gamepad, TEXT("View"))) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SailUI::Text(TEXT("Close"), EType::Button, Fg) ]
				]
			], FMargin(12.f, 10.f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 14.f, 0.f, 0.f)[ E.Content.ToSharedRef() ];
}

// Chart-only defaults. An explicit binding (including a tab shortcut) takes priority.
FKey SSailFrontEnd::ChartPadKey(const TArray<FSailingKeyBinding>& Bindings, FName Action)
{
	if (Action != TEXT("Gps") && Action != TEXT("ClearPlot")) return EKeys::Invalid;
	auto Pad = [&Bindings](FName Name) { return SailingBindings::Find(Bindings, Name, false, SailingBindings::EColumn::Gamepad); };
	const FKey Assigned = Pad(Action);
	if (Assigned.IsValid()) return Assigned;
	const FKey DefaultKey = Action == TEXT("Gps") ? EKeys::Gamepad_FaceButton_Left : EKeys::Gamepad_FaceButton_Bottom;
	for (FName Other : { FName(TEXT("Gps")), FName(TEXT("ClearPlot")), FName(TEXT("GameMenu")), FName(TEXT("Chart")), FName(TEXT("Logbook")) })
	{
		if (Pad(Other) == DefaultKey) return EKeys::Invalid;
	}
	return DefaultKey;
}

void SSailFrontEnd::ConfirmClearPlot()
{
	ChartStick = FVector2D::ZeroVector;
	ChartZoomStick = 0.f;
	ChartZoomCarry = 0.f;
	Confirm(TEXT("Clear the plot and restart dead reckoning from your current position?"), TEXT("Clear plot"), [this]()
	{
		if (auto* Boat = Pawn(); Boat && ShowsChart()) Boat->ChartCommand(TEXT("ClearPlot"));
	});
}

FReply SSailFrontEnd::GameMenuKeyDown(const FKeyEvent& Event)
{
	if (!bGameMenu || ListeningRow >= 0) return FReply::Unhandled();
	const FKey K = Event.GetKey();
	// A command's keys as the player has them bound (both columns), so a rebound key works here as on the water.
	const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
	auto Bound = [&Bindings, &K](const TCHAR* Action)
	{
		if (!*Action) return false;
		const FKey Kb = SailingBindings::Find(Bindings, Action, false, SailingBindings::EColumn::Keyboard);
		const FKey Pad = SailingBindings::Find(Bindings, Action, false, SailingBindings::EColumn::Gamepad);
		return (Kb.IsValid() && K == Kb) || (Pad.IsValid() && K == Pad);
	};
	if (K == EKeys::Tab || K == EKeys::Gamepad_Special_Left || Bound(TEXT("GameMenu")))
	{
		Close();
		return FReply::Handled();
	}
	const int32 At = GameMenuTabIndex(Current());
	if (K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder) { SetGameMenuTab(StepGameMenuTab(At, -1)); return FReply::Handled(); }
	if (K == EKeys::E || K == EKeys::Gamepad_RightShoulder) { SetGameMenuTab(StepGameMenuTab(At, 1)); return FReply::Handled(); }
	// A tab's hotkey (the chart's P, the logbook's Y): to its tab, or, on it already, closes the menu (as it closed the
	// old full-screen chart).
	const TArray<FGameMenuTab>& Tabs = GameMenuTabs();
	for (int32 I = 0; I < Tabs.Num(); ++I)
	{
		if (!Bound(Tabs[I].Hotkey)) continue;
		if (I == At) Close();
		else SetGameMenuTab(I);
		return FReply::Handled();
	}
	ASailboatPawn* P = ShowsChart() ? Pawn() : nullptr;
	if (!P || !P->IsChartOpen()) return FReply::Unhandled();
	// The chart's own keys: the GPS and the plot as on the water; the arrows pan, + and - zoom, Home or C re-centres.
	if (Bound(TEXT("Gps")) || K == ChartPadKey(Bindings, TEXT("Gps")))
	{
		if (!Event.IsRepeat()) P->ChartCommand(TEXT("Gps"));
		return FReply::Handled();
	}
	if (Bound(TEXT("ClearPlot")) || K == ChartPadKey(Bindings, TEXT("ClearPlot")))
	{
		if (!Event.IsRepeat()) ConfirmClearPlot();
		return FReply::Handled();
	}
	if (K == EKeys::Home || K == EKeys::C || K == EKeys::Gamepad_FaceButton_Top) { P->ChartCommand(TEXT("ChartCentre")); return FReply::Handled(); }
	const float Step = 80.f;
	if (K == EKeys::Left || K == EKeys::A || K == EKeys::Gamepad_DPad_Left) { P->DragChart(FVector2D(Step, 0.f)); return FReply::Handled(); }
	if (K == EKeys::Right || K == EKeys::D || K == EKeys::Gamepad_DPad_Right) { P->DragChart(FVector2D(-Step, 0.f)); return FReply::Handled(); }
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up) { P->DragChart(FVector2D(0.f, Step)); return FReply::Handled(); }
	if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down) { P->DragChart(FVector2D(0.f, -Step)); return FReply::Handled(); }
	if (K == EKeys::Equals || K == EKeys::Add || K == EKeys::PageUp) { P->ZoomChart(1.f); return FReply::Handled(); }
	if (K == EKeys::Hyphen || K == EKeys::Subtract || K == EKeys::PageDown) { P->ZoomChart(-1.f); return FReply::Handled(); }
	return FReply::Unhandled();
}

EActiveTimerReturnType SSailFrontEnd::TickChartStick(double, float Delta)
{
	ASailboatPawn* P = ShowsChart() ? Pawn() : nullptr;
	if (!P || (ChartStick.IsZero() && ChartZoomStick == 0.f))
	{
		ChartStick = FVector2D::ZeroVector; ChartZoomStick = 0.f; ChartZoomCarry = 0.f;
		return EActiveTimerReturnType::Stop;
	}
	// 600 screen pixels a second at full stick (the stick pushed right looks east: the paper moves left); a zoom notch
	// every 0.15 s at full trigger.
	if (!ChartStick.IsZero()) P->DragChart(FVector2D(-ChartStick.X, ChartStick.Y) * 600.0 * Delta);
	ChartZoomCarry += ChartZoomStick * Delta / 0.15f;
	const int32 Notches = FMath::TruncToInt32(ChartZoomCarry);
	if (Notches != 0) { P->ZoomChart(float(Notches)); ChartZoomCarry -= float(Notches); }
	return EActiveTimerReturnType::Continue;
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildChart()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const ASailboatPawn* P = Pawn();
	if (P && P->HasChart())
	{
		// Leave the chart surface free for dragging. Slate keeps the legend aligned with
		// the tab strip and scales the text independently of the map zoom.
		const ASailingGameMode* GM = GameMode();
		const bool bTidal = GM && GM->GetLake().IsTidal();
		TSharedRef<SVerticalBox> Legend = SNew(SVerticalBox);
		Legend->AddSlot().AutoHeight()
		[ SailUI::Text(GM ? GM->GetLake().LakeName : FString(TEXT("Chart")), EType::CardTitleS, Fg) ];
		if (bTidal)
		{
			Legend->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[ TextAttr(TAttribute<FText>::CreateLambda([this]()
			{
				const ASailingGameMode* Mode = GameMode();
				if (!Mode) return FText::GetEmpty();
				FString Tide = FString::Printf(TEXT("Tide %+.1f ft"), Mode->GetTideHeight() / 0.3048);
				Sailing::FTideEvent Next;
				if (Mode->GetNextTide(Next))
				{
					const int32 Minutes = (FMath::FloorToInt(Next.Time / 60.0) + Mode->GetUtcOffsetHours() * 60) % 1440;
					const int32 Local = (Minutes + 1440) % 1440;
					Tide += FString::Printf(TEXT("  ·  Next %s %02d:%02d"), Next.Type == Sailing::FTideEvent::High ? TEXT("high") : TEXT("low"), Local / 60, Local % 60);
				}
				return FText::FromString(Tide);
			}), EType::Ui, FSlateColor(Accent)) ];
		}
		Legend->AddSlot().AutoHeight()
		[ SailUI::Text(bTidal ? TEXT("NOAA ENC  ·  Depths in feet at MLLW") : TEXT("Depths in feet"), EType::Small, Muted) ];
		Legend->AddSlot().AutoHeight()[ SailUI::Text(TEXT("North up  ·  Not for navigation"), EType::Small, Muted) ];
		const FString Bearing = SailingBindings::Label(TEXT("Bearing"), false, false);
		auto BearingHint = [](const FString& Key)
		{
			return Key == TEXT("?") ? FString(TEXT("Assign a bearing key in Controls.")) :
				FString::Printf(TEXT("On the water, face a mark and press %s to take a bearing."), *Key);
		};
		const FString KeyboardHint = BearingHint(Bearing);
		const FString PadHint = BearingHint(SailingBindings::Label(TEXT("Bearing"), false, true));
		E.Content = SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ PanelBox(Legend, FMargin(18.f, 12.f)) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
			[ SNew(SBox).WidthOverride(354.f)
				[ PanelBox(TextAttr(TAttribute<FText>::CreateLambda([KeyboardHint, PadHint]()
				{
					return FText::FromString(UsingGamepad() ? PadHint : KeyboardHint);
				}), EType::Small, FSlateColor(Fg), true), FMargin(16.f, 12.f)) ] ];

		TSharedRef<SHorizontalBox> Tools = SNew(SHorizontalBox);
		auto Control = [](const FString& Keyboard, const FString& Pad, TAttribute<FText> Label)
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[ KeyCap(Keyboard, Pad) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ TextAttr(Label, EType::Ui, FSlateColor(Fg)) ];
		};
		Tools->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 24.f, 0.f)
		[ Control(TEXT("Drag"), TEXT("L stick"), FText::FromString(TEXT("Pan"))) ];
		Tools->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 24.f, 0.f)
		[ Control(TEXT("Wheel"), TEXT("LT / RT"), FText::FromString(TEXT("Zoom"))) ];
		auto Action = [this, Tools, Control](FName Name, TAttribute<FText> Label)
		{
			const bool bCenter = Name == TEXT("ChartCentre");
			const FKey Pad = bCenter ? EKeys::Gamepad_FaceButton_Top : ChartPadKey(GetDefault<USailingInputSettings>()->GetBindings(), Name);
			const FString Key = bCenter ? FString(TEXT("C")) : SailingBindings::Label(Name, false, false);
			Tools->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
			[
				SNew(SSailButton).Look(EButtonLook::Chip).Padding(FMargin(14.f, 7.f)).OnClicked_Lambda([this, Name]()
				{
					if (Name == TEXT("ClearPlot")) ConfirmClearPlot();
					else if (ASailboatPawn* Boat = Pawn()) Boat->ChartCommand(Name);
				})
				[ Control(Key, Pad.IsValid() ? SailingBindings::PadLabel(Pad) : Key, Label) ]
			];
		};
		Action(TEXT("ChartCentre"), FText::FromString(TEXT("Recenter")));
		Action(TEXT("Gps"), TAttribute<FText>::CreateLambda([this]()
		{
			const ASailboatPawn* Boat = Pawn();
			return FText::FromString(Boat && Boat->IsGpsShown() ? TEXT("GPS on") : TEXT("GPS off"));
		}));
		Action(TEXT("ClearPlot"), FText::FromString(TEXT("Clear plot…")));
		Tools->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)
		[ Control(TEXT("Esc"), TEXT("B"), FText::FromString(TEXT("Close"))) ];
		E.Footer = SNew(SBorder).BorderImage(Rounded(PanelSolid, 0.f)).Padding(FMargin(SafeX, 10.f))
		[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Center)[ Tools ] ];
		return E;
	}
	// The lake has no chart (charts are the coast's NOAA ENC): the tab says so, rather than going missing.
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	const TSharedRef<SWidget> Sheet = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Chart"), EType::Eyebrow, Accent) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)[ SailUI::Text(TEXT("No chart for this lake"), EType::CardTitle, Fg) ]
		+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Use the minimap to find your position on the lake. For coastal charts and bearing practice, sail Galveston Bay or the Gulf."), EType::Body, Muted, true) ],
		FMargin(26.f, 22.f));
	PaperScope.Reset();
	E.Content = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[ SNew(SBox).WidthOverride(620.f)[ Sheet ] ];
	E.Footer = PromptBar({ Prompt(TEXT("Esc"), TEXT("B"), TEXT("Close")) }, FString());
	return E;
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildLesson()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	// The lesson on the water, as the briefing gave it (Graphics G7), with where you are in it: the steps done, the one in
	// hand marked, the coach's note for each. The briefing's what-and-why, good and mistakes sit beside them.
	const ASailboatPawn* P = Pawn();
	const USailSessionSubsystem* Session = Player.IsValid() ? USailSessionSubsystem::Get(Player.Get()) : nullptr;
	const ESailMode Mode = Session && Session->bHasActive ? Session->Active.Mode : ESailMode::Free;
	const ASailingGameMode* GM = GameMode();
	const Sailing::FScriptedScene* Scene = GM ? GM->GetScene() : nullptr;
	const FDrillRunner* D = P ? &P->GetDrill() : nullptr;
	const bool bDrill = D && D->GetDrill() != ESailingDrill::None;
	FString Title, RestartUnused;
	const bool bScene = PauseHeading(Scene, Mode, Title, RestartUnused, bDrill ? D->GetDrill() : ESailingDrill::None,
		Session && Session->bHasActive ? Session->Active.LessonId : FString());
	const FDrillBriefing* B = bDrill ? FLearningContent::Get().Briefing(D->GetDrill(), D->IsDinghyRun()) : nullptr;
	bReadingGuide = false;
	LessonSteps.Reset();
	LessonGuide.Reset();
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	auto Para = [](const FString& Label, const FString& Text, const FLinearColor& Color) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Label, EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(Text, EType::Body, Color, true) ];
	};
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	if (!bDrill || bScene)
	{
		const bool bRace = Mode == ESailMode::Race && !bScene;
		Left->AddSlot().AutoHeight()[ SailUI::Text(bScene ? TEXT("Your job") : bRace ? TEXT("Race in progress") : TEXT("Lesson"), EType::Eyebrow, bRace ? Warn : Accent) ];
		Left->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 12.f)
		[ SailUI::Text(bScene ? Title : FString(TEXT("No lesson on this sail")), EType::CardTitle, Fg, true) ];
		if (bRace) Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[ SailUI::Text(TEXT("The race clock keeps running while you read."), EType::Button, Port, true) ];
		Left->AddSlot().AutoHeight()[ SailUI::Text(bScene
			? TEXT("Follow the captain’s calls. Each call shows the control to use when you respond.")
			: TEXT("Choose Career from the main menu to start a lesson. Your current step and coaching notes will appear here."), EType::Body, Muted, true) ];
		Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
		[ SailUI::Text(TEXT("Open the Handbook tab for sailing tips and definitions."), EType::Ui, Fg, true) ];
		const auto Card = PanelBox(Left, FMargin(26.f, 22.f));
		PaperScope.Reset();
		E.Content = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[ SNew(SBox).WidthOverride(680.f)[ Card ] ];
		E.Footer = PromptBar({ Prompt(TEXT("Q / E"), TEXT("LB / RB"), TEXT("Tabs")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Close")) }, FString());
		return E;
	}
	{
		const TArray<FString>& Steps = D->GetSteps();
		const int32 At = D->IsComplete() ? Steps.Num() : FMath::Clamp(D->GetStep(), 0, FMath::Max(Steps.Num() - 1, 0));
		const bool bBriefSteps = B && B->Steps.Num() == Steps.Num();
		Left->AddSlot().AutoHeight()[ SailUI::Text(B && !B->AsaSkill.IsEmpty() ? FString::Printf(TEXT("Lesson · %s"), *B->AsaSkill) : FString(TEXT("Lesson")), EType::Eyebrow, Accent, true) ];
		Left->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 6.f)[ SailUI::Text(Title, EType::CardTitle, Fg, true) ];
		if (D->IsComplete())
		{
			Left->AddSlot().AutoHeight()[ SailUI::Text(TEXT("Lesson complete"), EType::Button, Starboard) ];
			const FString* Debrief = B ? B->Debrief.Find(D->GetOutcome()) : nullptr;
			if (Debrief && !Debrief->IsEmpty()) Left->AddSlot().AutoHeight().Padding(0.f, 8.f)[ SailUI::Text(*Debrief, EType::Body, Fg, true) ];
		}
		// Put the active instruction above the history, even late in a long drill.
		auto Step = [&](int32 I)
		{
			const bool bNow = I == At;
			const FString Label = bNow ? FString::Printf(TEXT("Now  ·  Step %d of %d"), I + 1, Steps.Num())
				: FString::Printf(TEXT("Step %d"), I + 1);
			TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Label, EType::Eyebrow, bNow ? Accent : Muted) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[ TextAttr(TAttribute<FText>::CreateLambda([B, bBriefSteps, I, Fallback = Steps[I]]()
				{
					return FText::FromString(bBriefSteps ? B->StepText(I) : Fallback);
				}), bNow ? EType::Button : EType::Ui, FSlateColor(I < At ? Muted : Fg), true) ];
			if (bBriefSteps && I >= At && !B->Steps[I].Coach.IsEmpty())
				Lines->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[ TextAttr(TAttribute<FText>::CreateLambda([B, I]() { return FText::FromString(FLearningContent::ResolveKeys(B->Steps[I].Coach)); }),
					bNow ? EType::Body : EType::Small, FSlateColor(Muted), true) ];
			if (bNow && !D->GetStatus().IsEmpty()) Lines->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ SailUI::Text(D->GetStatus(), EType::Small, Accent, true) ];
			Left->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[ SNew(SBorder).Padding(bNow ? FMargin(16.f) : FMargin(0.f))
				.BorderImage(bNow ? Rounded(AccentDeep.CopyWithNewOpacity(0.10f), RadiusButton, AccentDeep, 2.f) : FStyleDefaults::GetNoBrush())[ Lines ] ];
		};
		if (Steps.IsValidIndex(At)) Step(At);
		else if (!D->IsComplete()) Left->AddSlot().AutoHeight()[ SailUI::Text(D->GetStatus(), EType::Body, Fg, true) ];
		if (At + 1 < Steps.Num()) Left->AddSlot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)[ SailUI::Text(TEXT("Up next"), EType::Eyebrow, Accent) ];
		for (int32 I = At + 1; I < Steps.Num(); ++I) Step(I);
		if (At > 0) Left->AddSlot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)[ SailUI::Text(TEXT("Completed steps"), EType::Eyebrow, Starboard) ];
		for (int32 I = 0; I < At; ++I) Step(I);
		if (B)
		{
			Right->AddSlot().AutoHeight()[ Para(TEXT("Goal"), B->Goal, Fg) ];
			Right->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ SailUI::Text(B->Why, EType::Body, Muted, true) ];
			if (!B->Setup.IsEmpty()) Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ Para(TEXT("Setup"), B->Setup, Fg) ];
			if (B->Commands.Num())
			{
				Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ SailUI::Text(TEXT("Calls"), EType::Eyebrow, Accent) ];
				for (const FDrillBriefing::FCommand& C : B->Commands)
				{
					Right->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(C.Reply.IsEmpty() ? FString::Printf(TEXT("“%s”"), *C.Call) : FString::Printf(TEXT("“%s”  →  “%s”"), *C.Call, *C.Reply), EType::Small, Fg, true) ]
						+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(C.Meaning, EType::Small, Muted, true) ]
					];
				}
			}
			if (B->Good.Num())
			{
				Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ SailUI::Text(TEXT("What good looks like"), EType::Eyebrow, Starboard) ];
				for (const FString& G : B->Good) Right->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(TEXT("•  ") + G, EType::Small, Fg, true) ];
			}
			if (B->Mistakes.Num())
			{
				Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ SailUI::Text(TEXT("Common mistakes"), EType::Eyebrow, Warn) ];
				for (const TPair<FString, FString>& M : B->Mistakes)
				{
					Right->AddSlot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(M.Key, EType::Small, Fg, true) ]
						+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Fix: ") + M.Value, EType::Small, Muted, true) ]
					];
				}
			}
			if (!B->LakeNotes.IsEmpty()) Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ Para(TEXT("On the lake"), B->LakeNotes, Muted) ];
		}
		else Right->AddSlot().AutoHeight()[ SailUI::Text(TEXT("This drill has no briefing sheet yet."), EType::Body, Muted, true) ];
	}
	auto Sheet = [this](const TSharedRef<SVerticalBox>& Box, bool bGuide, TSharedPtr<SScrollBox>& Scroll)
	{
		Scroll = SNew(SScrollBox) + SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 10.f)[ Box ];
		return PanelBox(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(SBorder).Padding(FMargin(12.f, 6.f))
				.BorderImage_Lambda([this, bGuide]() { return Rounded(bReadingGuide == bGuide ? AccentDeep : PaperRaise, RadiusButton); })
				[ TextAttr(FText::FromString(bGuide ? TEXT("Coaching notes") : TEXT("Lesson steps")), EType::Button,
					TAttribute<FSlateColor>::CreateLambda([this, bGuide]() { return FSlateColor(bReadingGuide == bGuide ? Ink : Fg); })) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[ Scroll.ToSharedRef() ], FMargin(22.f, 18.f));
	};
	const auto LeftSheet = Sheet(Left, false, LessonSteps);
	const auto RightSheet = Sheet(Right, true, LessonGuide);
	PaperScope.Reset();
	E.Content = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.f, 0.f, 20.f, 90.f)[ LeftSheet ]
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.f, 0.f, 0.f, 90.f)[ RightSheet ];
	E.Footer = PromptBar({ Prompt(TEXT("← →"), TEXT("← →"), TEXT("Panel")), Prompt(TEXT("↑ ↓"), TEXT("↑ ↓"), TEXT("Scroll")),
		Prompt(TEXT("PgUp / PgDn"), TEXT("LT / RT"), TEXT("Page")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Close")) }, FString());
	return E;
}

// ---------------------------------------------------------------- the handbook (HUD coaching plan slice 4)

void SSailFrontEnd::SetHandbookGlossary(bool bGlossary)
{
	if (bHandbookGlossary == bGlossary) return;
	bHandbookGlossary = bGlossary;
	Swap(HandbookPick, HandbookOtherPick);
	Stack.Last() = Build(ESailScreen::Handbook);
	Show(Stack.Last(), true);
}

void SSailFrontEnd::ReadHandbookPage(const FString& Key, int32 Section)
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	HandbookPick = Key;
	HandbookSection = Section;
	HandbookPage->ClearChildren();
	HandbookPage->ScrollToStart();
	FScopedPaper PaperScope;
	const FString Id = Key.Mid(bHandbookGlossary ? 5 : 4);
	const FLearningTip* Tip = bHandbookGlossary ? nullptr : FLearningContent::Get().Tips.FindByPredicate(
		[&Id](const FLearningTip& T) { return T.Id == Id; });
	const SailHandbook::FTerm* Term = bHandbookGlossary ? SailHandbook::Glossary().FindByPredicate(
		[&Id](const SailHandbook::FTerm& T) { return T.Term == Id; }) : nullptr;
	FString Topic = TEXT("Handbook");
	if (Tip)
	{
		SailHandbook::NoteRead(Id);
		Topic = SailHandbook::TopicName(Tip->Topic);
		if (SailHandbook::Today().Contains(Id)) Topic += TEXT("  ·  This sail");
	}
	else if (Term) Topic = TEXT("Glossary");
	HandbookPage->AddSlot()[ SailUI::Text(Topic, EType::Eyebrow, Accent, true) ];
	HandbookPage->AddSlot().Padding(0.f, 6.f, 14.f, 12.f)
	[ SailUI::Text(Tip ? SailHandbook::TitleOf(*Tip) : Term ? Term->Term : FString(TEXT("The sailor's handbook")), EType::CardTitle, Fg, true) ];
	if (!Tip)
	{
		HandbookPage->AddSlot().Padding(0.f, 0.f, 14.f, 0.f)
		[ SailUI::Text(Term ? Term->Meaning : FString(TEXT("Browse the glossary for sailing terms. As you sail, tips from the coach appear here with explanations of the words they use.")), EType::Body, Fg, true) ];
		return;
	}
	// Keep control names live when changing devices. Match glossary words only once per page.
	HandbookPage->AddSlot().Padding(0.f, 0.f, 14.f, 0.f)
	[ TextAttr(TAttribute<FText>::CreateLambda([Tip]() { return FText::FromString(FLearningContent::ResolveKeys(Tip->Text)); }), EType::Body, FSlateColor(Fg), true) ];
	const TArray<int32> Words = SailHandbook::TermsIn(Tip->Text);
	if (Words.IsEmpty()) return;
	HandbookPage->AddSlot().Padding(0.f, 26.f, 0.f, 10.f)[ SailUI::Text(TEXT("Words in this tip"), EType::Eyebrow, Accent) ];
	for (int32 I : Words)
	{
		const SailHandbook::FTerm& Word = SailHandbook::Glossary()[I];
		HandbookPage->AddSlot()[ SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(Rounded(PaperLine, 0.f)) ] ];
		HandbookPage->AddSlot().Padding(0.f, 12.f, 14.f, 4.f)[ SailUI::Text(Word.Term, EType::Button, Fg, true) ];
		HandbookPage->AddSlot().Padding(0.f, 0.f, 14.f, 14.f)[ SailUI::Text(Word.Meaning, EType::Body, Muted, true) ];
	}
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildHandbook()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const FLearningContent& Content = FLearningContent::Get();
	const FSailSave::FProgress& Prog = SailSaveStore::Progress();
	// File each tip once by topic. The page identifies tips from this sail.
	const auto Sections = SailHandbook::Build(Content, Prog.TipsSeen, Prog.TipsRead, {});
	const auto& Glossary = SailHandbook::Glossary();
	const int32 Met = SailHandbook::CountMet(Content, Prog.TipsSeen);
	SSailFrontEnd* Self = this;
	HandbookSections.Reset();
	HandbookSection = INDEX_NONE;
	HandbookPage = SNew(SScrollBox);
	if (!bHandbookGlossary && HandbookPick.IsEmpty() && SailHandbook::Today().Num())
		HandbookPick = TEXT("tip:") + SailHandbook::Today()[0];

	// The list's two halves, as chips (the mouse; G or the pad's X swaps them).
	TSharedRef<SHorizontalBox> Chips = SNew(SHorizontalBox);
	auto Chip = [&Chips, Self](const FString& Label, bool bOn, bool bGlossary)
	{
		TSharedRef<SSailButton> B = SNew(SSailButton).Look(EButtonLook::Chip).IsSelected(bOn).Padding(FMargin(14.f, 5.f))
			.OnClicked_Lambda([Self, bGlossary]() { Self->SetHandbookGlossary(bGlossary); })
			[ SailUI::Text(Label, EType::Label, bOn ? Ink : Fg) ];
		Chips->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[ B ];
		return B;
	};
	Chip(FString::Printf(TEXT("Tips met · %d"), Met), !bHandbookGlossary, false);
	const auto GlossaryChip = Chip(FString::Printf(TEXT("Glossary · %d"), Glossary.Num()), bHandbookGlossary, true);

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto Heading = [this, List](const FString& Label)
	{
		HandbookSections.AddDefaulted();
		List->AddSlot().AutoHeight().Padding(4.f, List->NumSlots() ? 16.f : 0.f, 0.f, 5.f)
		[ SailUI::Text(Label, EType::Eyebrow, Accent, true) ];
	};
	TSharedPtr<SWidget> PickRow;
	auto Row = [this, List, &PickRow](const FString& Key, const FString& Label, const FString& NewId)
	{
		const int32 Group = HandbookSections.Num() - 1;
		auto Select = [this, Key, Group]() { if (HandbookPick != Key) ReadHandbookPage(Key, Group); };
		TSharedRef<SSailButton> B = SNew(SSailButton).Look(EButtonLook::MenuItem).Padding(FMargin(0.f))
			.OnFocused_Lambda(Select).OnClicked_Lambda(Select)
		[
			SNew(SBorder).Padding(FMargin(14.f, 9.f))
			.BorderImage_Lambda([this, Key]() { return Rounded(HandbookPick == Key ? Accent.CopyWithNewOpacity(0.16f) : FLinearColor::Transparent, RadiusButton); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ SailUI::Text(Label, EType::Ui, Fg, true) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
					.Visibility_Lambda([NewId]() { return NewId.IsEmpty() || SailSaveStore::Progress().TipsRead.Contains(NewId) ? EVisibility::Collapsed : EVisibility::Visible; })
					[ NewId.IsEmpty() ? SNullWidget::NullWidget : Pill(TEXT("New"), true) ]
				]
			]
		];
		List->AddSlot().AutoHeight().Padding(0.f, 1.f)[ B ];
		if (!HandbookSections.Last().FirstRow.IsValid()) HandbookSections.Last() = { Key, B };
		if (Key == HandbookPick)
		{
			PickRow = B;
			HandbookSection = Group;
		}
	};
	if (!bHandbookGlossary)
	{
		for (const auto& S : Sections)
		{
			Heading(S.Name);
			for (const auto& En : S.Entries) Row(TEXT("tip:") + En.Tip->Id, En.Title, En.bNew ? En.Tip->Id : FString());
		}
		if (Sections.IsEmpty())
		{
			List->AddSlot().AutoHeight().Padding(6.f)[ SailUI::Text(TEXT("No tips yet"), EType::CardTitleS, Fg) ];
			List->AddSlot().AutoHeight().Padding(6.f)[ SailUI::Text(TEXT("Turn on Learning mode in Settings to get tips on the water."), EType::Body, Muted, true) ];
		}
	}
	else
	{
		TCHAR Letter = 0;
		for (const auto& T : Glossary)
		{
			const TCHAR First = FChar::ToUpper(T.Term[0]);
			if (First != Letter)
			{
				Letter = First;
				Heading(FString::Chr(Letter));
			}
			Row(TEXT("term:") + T.Term, T.Term, FString());
		}
	}
	if (!PickRow && HandbookSections.Num())
	{
		HandbookSection = 0;
		HandbookPick = HandbookSections[0].FirstKey;
		PickRow = HandbookSections[0].FirstRow.Pin();
	}
	if (!PickRow) HandbookPick.Reset();
	ReadHandbookPage(HandbookPick, HandbookSection);
	E.Focus = PickRow ? PickRow : TSharedPtr<SWidget>(GlossaryChip);
	const TSharedRef<SWidget> ListSide = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
		[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[ Chips ] ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(40.f)
			+ SScrollBox::Slot().Padding(0.f, 0.f, 10.f, 6.f)[ List ]
		], FMargin(16.f, 18.f, 10.f, 16.f));
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	const auto Page = PanelBox(HandbookPage.ToSharedRef(), FMargin(28.f, 24.f, 14.f, 24.f));
	PaperScope.Reset();

	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ ScreenHeader(TEXT("Handbook"), TEXT("Tips and words")) ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, bGameMenu ? 0.f : 24.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.4f).Padding(0.f, 0.f, 24.f, 0.f)[ ListSide ]
			+ SHorizontalBox::Slot().FillWidth(0.6f)[ Page ]
		];
	TArray<Prompt> Prompts;
	if (HandbookSections.Num()) Prompts.Add(Prompt(TEXT("↑ ↓"), TEXT("↑ ↓"), TEXT("Browse")));
	if (HandbookSections.Num() > 1) Prompts.Add(Prompt(TEXT("← →"), TEXT("← →"), bHandbookGlossary ? TEXT("Letter") : TEXT("Topic")));
	Prompts.Add(Prompt(TEXT("G"), TEXT("X"), bHandbookGlossary ? TEXT("Tips met") : TEXT("Glossary")));
	if (HandbookSections.Num()) Prompts.Add(Prompt(TEXT("PgUp / PgDn"), TEXT("LT / RT"), TEXT("Scroll")));
	Prompts.Add(Prompt(TEXT("Esc"), TEXT("B"), bGameMenu ? TEXT("Close") : TEXT("Back")));
	E.Footer = PromptBar(Prompts, FString());
	return E;
}

// ---------------------------------------------------------------- Graphics G7: drill briefing and quiz

FString SSailFrontEnd::BriefingTarget(const FCareerMedalRule& Rule)
{
	TArray<FString> Parts, Outcomes;
	for (const FString& Id : Rule.Outcomes)
	{
		Outcomes.Add(Id == TEXT("clean") ? FString(TEXT("Clean departure")) : Id == TEXT("proper") ? FString(TEXT("Correct recovery method"))
			: Id == TEXT("gentle") ? FString(TEXT("Gentle landing")) : Id == TEXT("done") ? FString(TEXT("Finish the drill")) : Id);
	}
	if (Outcomes.Num()) Parts.Add(FString::Join(Outcomes, TEXT(" or ")));
	if (Rule.MaxSeconds >= 0)
	{
		const int32 Seconds = FMath::FloorToInt(Rule.MaxSeconds);
		Parts.Add(FString::Printf(TEXT("%d:%02d or faster"), Seconds / 60, Seconds % 60));
	}
	if (Rule.MaxContactKnots >= 0) Parts.Add(FString::Printf(TEXT("Contact at most %g kn"), Rule.MaxContactKnots));
	if (Rule.MaxCollisions >= 0) Parts.Add(Rule.MaxCollisions == 0 ? FString(TEXT("No collisions")) : FString::Printf(TEXT("Collision limit %d"), Rule.MaxCollisions));
	if (Rule.MaxInfractions >= 0) Parts.Add(Rule.MaxInfractions == 0 ? FString(TEXT("No infractions")) : FString::Printf(TEXT("Infraction limit %d"), Rule.MaxInfractions));
	return Parts.IsEmpty() ? FString(TEXT("Finish the drill")) : FString::Join(Parts, TEXT("  ·  "));
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildBriefing()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const ASailboatPawn* P = Pawn();
	const FDrillBriefing* B = P ? FLearningContent::Get().Briefing(P->GetDrill().GetDrill(), P->GetDrill().IsDinghyRun()) : nullptr;
	BriefingOverview.Reset();
	BriefingSteps.Reset();
	bReadingSteps = false;
	TOptional<FScopedPaper> PaperScope;
	if (B) PaperScope.Emplace();
	TSharedRef<SSailButton> Go = ActionButton(TEXT("Start the drill"), FSimpleDelegate::CreateLambda([this]() { Close(); }));
	if (!B)
	{
		E.Content = SNew(SBox).VAlign(VAlign_Center)[ Go ];
		E.Focus = Go;
		return E;
	}
	// Match the boat, water and drill used by the run grader, including custom practice sails.
	FCareerRun Run;
	Run.Drill = P->GetDrill().GetDrill();
	Run.WorldId = FSailSave::WorldId(USailingSettings::Get()->World);
	Run.BoatId = FSailSave::BoatId(int32(P->GetBoatModel().GetConfig().Type));
	const auto Career = SailCareer::Progress();
	const auto* Lesson = Career.IsFreeSail() ? nullptr : Career.LessonForRun(Run);
	const bool bEasy = P->GetEasyAssists().bEnabled;
	const auto Limit = bEasy ? FCareerContent::Get().EasyMaxMedal : ECareerMedal::Gold;
	auto Para = [](const FString& Label, const FString& Text, const FLinearColor& Color) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Label, EType::Eyebrow, Accent) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(Text, EType::Body, Color, true) ];
	};
	// Left: what and why, the setup and the crew's calls.
	TSharedRef<SVerticalBox> Calls = SNew(SVerticalBox);
	for (const FDrillBriefing::FCommand& C : B->Commands)
	{
		Calls->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(C.Reply.IsEmpty() ? FString::Printf(TEXT("“%s”"), *C.Call) : FString::Printf(TEXT("“%s”  →  “%s”"), *C.Call, *C.Reply), EType::Button, Fg, true) ]
			+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(C.Meaning, EType::Small, Muted, true) ]
		];
	}
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Para(TEXT("Objective"), B->Goal, Fg) ];
	if (Lesson)
	{
		Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 4.f)[ SailUI::Text(TEXT("Medal targets"), EType::Eyebrow, Accent) ];
		for (int32 I = 0; I < int32(Limit); ++I)
		{
			Left->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.23f)[ SailUI::Text(FCareerContent::MedalName(ECareerMedal(I + 1)), EType::Button, Fg) ]
				+ SHorizontalBox::Slot().FillWidth(0.77f)[ SailUI::Text(BriefingTarget(Lesson->Medals[I]), EType::Ui, Muted, true) ]
			];
		}
	}
	Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 4.f)[ SailUI::Text(TEXT("Sailing controls"), EType::Eyebrow, Accent) ];
	auto Binding = [](FName Action, bool bNegative)
	{
		const FString Key = SailingBindings::Label(Action, bNegative, UsingGamepad());
		return Key == TEXT("?") ? FString(TEXT("Unbound")) : Key;
	};
	auto Pair = [&Left, Binding](const TCHAR* Label, FName Action, bool bSteer)
	{
		Left->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.55f)[ SailUI::Text(Label, EType::Ui, Fg, true) ]
			+ SHorizontalBox::Slot().FillWidth(0.45f)
			[ TextAttr(TAttribute<FText>::CreateLambda([Binding, Action, bSteer]()
			{
				const FString Second = Binding(Action, false);
				return FText::FromString(bSteer && UsingGamepad() ? Second : Binding(Action, true) + TEXT("  /  ") + Second);
			}), EType::Button, FSlateColor(Accent), true) ]
		];
	};
	Pair(TEXT("Steer left / right"), TEXT("Tiller"), true);
	Pair(TEXT("Main · trim / ease"), TEXT("MainSheet"), false);
	if (!P->GetDrill().IsDinghyRun()) Pair(TEXT("Jib · trim / ease"), TEXT("JibSheet"), false);
	if (!B->Setup.IsEmpty()) Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ Para(TEXT("Setup"), B->Setup, Fg) ];
	if (!B->Why.IsEmpty()) Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ Para(TEXT("Why it matters"), B->Why, Muted) ];
	if (B->Commands.Num()) Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Calls"), EType::Eyebrow, Accent) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[ Calls ]
	];
	if (!B->LakeNotes.IsEmpty()) Left->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ Para(TEXT("On the lake"), B->LakeNotes, Muted) ];


	// Right: the steps with the coach's notes, what good looks like, the usual mistakes.
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);

	for (int32 I = 0; I < B->Steps.Num(); ++I)
	{
		Right->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[ SNew(SBox).WidthOverride(22.f)[ SailUI::Text(FString::FromInt(I + 1), EType::Button, Accent) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ TextAttr(TAttribute<FText>::CreateLambda([B, I]() { return FText::FromString(B->StepText(I)); }), EType::Button, FSlateColor(Fg), true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[ TextAttr(TAttribute<FText>::CreateLambda([B, I]() { return FText::FromString(FLearningContent::ResolveKeys(B->Steps[I].Coach)); }), EType::Small, FSlateColor(Muted), true) ]
			]
		];
	}
	if (B->Good.Num())
	{
		Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ SailUI::Text(TEXT("Success criteria"), EType::Eyebrow, Starboard) ];
		for (const FString& G : B->Good) Right->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(TEXT("•  ") + G, EType::Small, Fg, true) ];
	}
	if (B->Mistakes.Num())
	{
		Right->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[ SailUI::Text(TEXT("Common mistakes"), EType::Eyebrow, Warn) ];
		for (const TPair<FString, FString>& M : B->Mistakes)
		{
			Right->AddSlot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(M.Key, EType::Small, Fg, true) ]
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Fix: ") + M.Value, EType::Small, Muted, true) ]
			];
		}
	}
	auto Sheet = [this, Go](TSharedRef<SVerticalBox> SheetBody, bool bSteps, TSharedPtr<SScrollBox>& Scroll)
	{
		Scroll = SNew(SScrollBox) + SScrollBox::Slot().Padding(0.f, 0.f, 14.f, 10.f)[ SheetBody ];
		return PanelBox(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
			[
				SNew(SBorder).Padding(FMargin(14.f, 7.f))
				.BorderImage_Lambda([this, bSteps]() { return Rounded(bReadingSteps == bSteps ? AccentDeep : PaperRaise, RadiusButton); })
				[ TextAttr(FText::FromString(bSteps ? TEXT("Steps and coaching") : TEXT("Overview")), EType::Button,
					TAttribute<FSlateColor>::CreateLambda([this, bSteps]() { return FSlateColor(bReadingSteps == bSteps ? Ink : Fg); })) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[ Scroll.ToSharedRef() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, bSteps ? 0.f : 14.f, 0.f, 0.f)
			[ bSteps ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Go) ], FMargin(22.f, 18.f));
	};
	const auto Overview = Sheet(Left, false, BriefingOverview);
	const auto Steps = Sheet(Right, true, BriefingSteps);
	PaperScope.Reset();
	const FString Rules = Lesson ? FString::Printf(TEXT("%s handling  ·  Up to %s"), bEasy ? TEXT("Easy") : TEXT("Realistic"), *FCareerContent::MedalName(Limit))
		: FString(Career.IsFreeSail() ? TEXT("Free Sail  ·  No medals") : TEXT("Practice  ·  No medals"));
	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
		[
			PanelBox(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 16.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Lesson briefing  ·  ") + B->AsaSkill, EType::Eyebrow, Accent, true) ]
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(B->Name, EType::CardTitle, Fg, true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SailUI::Text(Rules, EType::Button, Fg) ], FMargin(22.f, 14.f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.46f).Padding(0.f, 0.f, 20.f, 0.f)[ Overview ]
			+ SHorizontalBox::Slot().FillWidth(0.54f)[ Steps ]
		];
	E.Focus = Go;
	E.Footer = PromptBar({ Prompt(TEXT("← →"), TEXT("← →"), TEXT("Panel")), Prompt(TEXT("↑ ↓"), TEXT("↑ ↓"), TEXT("Scroll")),
		Prompt(TEXT("PgUp / PgDn"), TEXT("LT / RT"), TEXT("Page")), Prompt(TEXT("Enter"), TEXT("A"), TEXT("Start")) }, TEXT("Paused"));
	return E;
}

void SSailFrontEnd::StartQuiz()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	QuizLessonId.Reset();
	QuizCareerLine.Reset();
	QuizDidWell.Reset();
	QuizImprove.Reset();
	QuizMedal = 0;
	bQuizCertificate = false;
	FRandomStream Rng{ int32(FPlatformTime::Cycles()) };
	if (!CheckrideTierId.IsEmpty())
	{
		// Career 1: a checkride's written quiz, from the Career screen.
		const FCareerContent& Content = FCareerContent::Get();
		const FCareerTier* T = Content.Tier(CheckrideTierId);
		Quiz = T ? Content.MakeCheckrideQuiz(*T, FLearningContent::Get(), Rng, T->SailsDinghy()) : TArray<FQuizQuestion>();
		QuizIndex = QuizRight = 0;
		QuizChosen = -1;
		QuizDrillName = T ? T->Checkride.Title : FString();
		QuizDebrief.Reset();
		return;
	}
	if (const FCareerLesson* Retake = QuizRetakeLessonId.IsEmpty() ? nullptr : FCareerContent::Get().Lesson(QuizRetakeLessonId))
	{
		// #402: the lesson's quiz without sailing it again (its row on the Career screen, or Retake the quiz).
		const FCareerTier* RetakeTier = FCareerContent::Get().Tier(Retake->TierId);
		Quiz = FLearningContent::Get().MakeQuiz(Retake->QuizDrill, Rng, RetakeTier && RetakeTier->SailsDinghy());
		QuizIndex = QuizRight = 0;
		QuizChosen = -1;
		QuizDrillName = Retake->Title;
		QuizLessonId = Retake->Id;
		QuizDebrief.Reset();
		return;
	}
	const ASailboatPawn* P = Pawn();
	const ESailingDrill Drill = P ? P->GetDrill().GetDrill() : ESailingDrill::None;
	Quiz = FLearningContent::Get().MakeQuiz(Drill, Rng, P && P->GetDrill().IsDinghyRun());
	QuizIndex = QuizRight = 0;
	QuizChosen = -1;
	QuizDrillName = DrillName(Drill);
	QuizDebrief.Reset();
	if (P)
	{
		const FDrillRunner& D = P->GetDrill();
		FString Outcome = D.GetOutcome();
		if (Outcome.IsEmpty() && FDrillRunner::Outcomes(Drill).Num()) Outcome = FDrillRunner::Outcomes(Drill)[0];   // stills before the drill ends
		QuizDebrief = FLearningContent::Get().Debrief(Drill, Outcome, D.GetElapsed(), P->GetMaxContactKnots(), D.IsDinghyRun());
		// Career 1: the lesson this drill counted for, and its medal; the quiz closes it.
		FCareerProgress::FAward A = P->GetCareerAward();
		// Stills of the medal moment without sailing the lesson (-SailingStillRun=<outcome>,<seconds>[,<touches>,<penalties>]
		// with -SailingDrill and -SailingFrontEnd=Quiz): graded as a run would be, nothing recorded. Career mode only.
		FString StillRun;
		if (!A.IsValid() && !SailCareer::IsFreeSail() && FParse::Value(SailingArgs::Dev(), TEXT("SailingStillRun="), StillRun, false))
		{
			TArray<FString> Parts;
			StillRun.ParseIntoArray(Parts, TEXT(","));
			FCareerRun Run;
			Run.Drill = Drill;
			Run.bComplete = true;
			Run.Outcome = Parts.IsValidIndex(0) ? Parts[0] : Outcome;
			Run.Seconds = Parts.IsValidIndex(1) ? FCString::Atod(*Parts[1]) : D.GetElapsed();
			Run.Collisions = Parts.IsValidIndex(2) ? FCString::Atoi(*Parts[2]) : 0;
			Run.Infractions = Parts.IsValidIndex(3) ? FCString::Atoi(*Parts[3]) : 0;
			for (const FCareerTier& T : FCareerContent::Get().Tiers)
			{
				const FCareerLesson* Found = T.Lessons.FindByPredicate([Drill](const FCareerLesson& X) { return X.Drill == Drill; });
				if (!Found) continue;
				A.LessonId = Found->Id;
				A.Seconds = Run.Seconds;
				A.Medal = FCareerContent::Grade(*Found, Run);
				A.Lines = CareerMedalLines(*Found, Run, A.Medal);
				break;
			}
		}
		if (const FCareerLesson* L = A.IsValid() ? FCareerContent::Get().Lesson(A.LessonId) : nullptr)
		{
			QuizLessonId = L->Id;
			const int32 Sec = FMath::RoundToInt32(A.Seconds);
			QuizMedal = int32(A.Medal);
			QuizMedalSeconds = Sec;
			bQuizMedalNewBest = A.bNewBest;
			bQuizMedalEasy = A.bEasyCapped;
			QuizMedalLesson = L->Title;
			// The medal card says the lesson, the medal and the time; the debrief keeps only what the card doesn't (a run
			// with no medal has no card, so it keeps its line).
			FString LessonLine;
			if (A.Medal == ECareerMedal::None) LessonLine = FString::Printf(TEXT("Lesson: %s · no medal in %d:%02d."), *L->Title, Sec / 60, Sec % 60);
			// Easy mode: honest grading (career.json's easy_max_medal).
			if (A.bEasyCapped) LessonLine += FString::Printf(TEXT("%sSailed on Easy, which earns at most %s: sail it on Realistic for more."), LessonLine.IsEmpty() ? TEXT("") : TEXT(" "),
				*FCareerContent::MedalName(FCareerContent::Get().EasyMaxMedal).ToLower());
			if (!LessonLine.IsEmpty()) QuizDebrief += (QuizDebrief.IsEmpty() ? TEXT("") : TEXT("\n\n")) + LessonLine;
			// #403: what went well, and what to work on for the next medal.
			QuizDidWell = A.Lines.DidWell;
			QuizImprove = A.Lines.Improve;
		}
		else if (SailCareer::IsFreeSail() && D.IsComplete())
		{
			QuizDebrief += FString::Printf(TEXT("%sFree Sail: no medal. Sail it in Career mode to grade the lesson."), QuizDebrief.IsEmpty() ? TEXT("") : TEXT("\n\n"));
		}
	}
}

int32 SSailFrontEnd::DevAnswerQuiz()
{
	// The answer buttons' and Next's own handlers, in the order a player clicks them, until the score shows.
	int32 Answered = 0;
	for (int32 Guard = 0; Guard < 100 && Current() == ESailScreen::Quiz && Quiz.IsValidIndex(QuizIndex); ++Guard)
	{
		if (QuizChosen < 0)
		{
			const int32 Right = Quiz[QuizIndex].Answer;
			if (!QuizOptionClicks.IsValidIndex(Right)) break;
			const FSimpleDelegate Click = QuizOptionClicks[Right];   // a copy: the click rebuilds the screen
			Click.ExecuteIfBound();
			++Answered;
		}
		else if (QuizNextClick.IsBound())
		{
			const FSimpleDelegate Next = QuizNextClick;
			Next.ExecuteIfBound();
		}
		else break;
	}
	return Answered;
}

int32 SSailFrontEnd::QuizPassCount(double Fraction, int32 Questions)
{
	// Use the same tolerance as RecordLessonQuiz and FCareerQuizSpec::Passes.
	return Fraction > 0 && Questions > 0 ? FMath::CeilToInt32(Fraction * Questions - 1e-9) : 0;
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildQuiz()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	TOptional<FScopedPaper> PaperScope;   // the quiz is a sheet of chart paper (UI overhaul); the prompt bar stays on glass
	PaperScope.Emplace();
	auto Rebuild = [this]() { Stack.Last() = Build(ESailScreen::Quiz); Show(Stack.Last(), true); };
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	QuizOptionClicks.Reset();
	QuizNextClick.Unbind();
	const bool bDone = QuizIndex >= Quiz.Num();
	const bool bAnswered = !bDone && QuizChosen >= 0;
	const bool bCheckride = !CheckrideTierId.IsEmpty();
	const FCareerContent& Content = FCareerContent::Get();
	const FCareerTier* Tier = bCheckride ? Content.Tier(CheckrideTierId) : nullptr;
	const FCareerLesson* Lesson = bCheckride ? nullptr : Content.Lesson(QuizLessonId);
	const int32 Needed = QuizPassCount(Tier ? Tier->Checkride.Quiz.Pass : Lesson ? Lesson->QuizPass : 0.0, Quiz.Num());
	const bool bPassed = Needed > 0 && QuizRight >= Needed;
	const FString Target = Needed ? FString::Printf(TEXT("%d of %d to pass"), Needed, Quiz.Num()) : FString(TEXT("Practice quiz"));
	TSharedRef<SVerticalBox> Summary = SNew(SVerticalBox);
	const bool bResults = bDone && !bCheckride;
	// A quiz-only retake has no sailing run to review.
	const bool bDebrief = bResults && (QuizMedal > 0 || !QuizDebrief.IsEmpty() || !QuizDidWell.IsEmpty() || !QuizImprove.IsEmpty());
	TSharedRef<SVerticalBox> Review = bDone && !bDebrief ? Box : Summary;
	TSharedPtr<SSailButton> Advance;
	if (!bDone)
	{
		Summary->AddSlot().AutoHeight()[ SailUI::Text(FString::Printf(TEXT("Question %d of %d"), QuizIndex + 1, Quiz.Num()), EType::CardTitleM, Fg, true) ];
		TSharedRef<SHorizontalBox> Progress = SNew(SHorizontalBox);
		for (int32 I = 0; I < Quiz.Num(); ++I)
		{
			const auto Fill = I <= QuizIndex ? AccentDeep : PaperLine;
			Progress->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[ SNew(SBox).HeightOverride(7.f)[ SNew(SBorder).BorderImage(Rounded(Fill, 3.f)) ] ];
		}
		Summary->AddSlot().AutoHeight().Padding(0.f, 12.f)[ Progress ];
		Summary->AddSlot().AutoHeight()[ SailUI::Text(FString::Printf(TEXT("%d correct  ·  %s"), QuizRight, *Target), EType::Button, Fg, true) ];
		if (bAnswered)
		{
			const FQuizQuestion& Q = Quiz[QuizIndex];
			const bool bCorrect = QuizChosen == Q.Answer;
			Summary->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 8.f)
			[ SailUI::Text(bCorrect ? FString(TEXT("Correct")) : FString(TEXT("Not quite")), EType::CardTitleS, bCorrect ? Starboard : Port, true) ];
			Summary->AddSlot().AutoHeight()[ SailUI::Text(Q.Why, EType::Body, Fg, true) ];
		}
		else if (Tier)
		{
			Summary->AddSlot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
			[ SailUI::Text(FString::Printf(TEXT("This written checkride covers %d lessons. Review the explanation after each answer."), Tier->Checkride.Lessons.Num()), EType::Body, Muted, true) ];
		}
	}
	else
	{
		const FString Outcome = Quiz.IsEmpty() ? TEXT("No questions available") : !Needed ? TEXT("Practice complete")
			: bPassed ? (bCheckride ? TEXT("Checkride passed") : TEXT("Quiz passed")) : TEXT("Pass mark missed");
		Box->AddSlot().AutoHeight()[ SailUI::Text(Outcome, EType::CardTitle, !Needed ? Fg : bPassed ? Starboard : Port, true) ];
		if (Quiz.Num()) Box->AddSlot().AutoHeight().Padding(0.f, 8.f)
		[ SailUI::Text(FString::Printf(TEXT("%d of %d correct  ·  %s"), QuizRight, Quiz.Num(), *Target), EType::Button, Fg, true) ];
	}
	const bool bShowReview = bDone || (QuizIndex == 0 && !bAnswered);
	if (!bDebrief && bShowReview)
	{
		FString Notes = QuizDebrief;
		if (!QuizDidWell.IsEmpty()) Notes += TEXT("\nWhat went well: ") + QuizDidWell;
		if (!QuizImprove.IsEmpty()) Notes += TEXT("\nTo improve: ") + QuizImprove;
		if (!Notes.IsEmpty()) Review->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 4.f)[ SailUI::Text(Notes, EType::Ui, Muted, true) ];
	}
	// The medal moment (UI overhaul phase 5): the medal as a struck disc in its metal, its name large, the lesson and
	// the time under it. On the quiz's first page (the run just ended) and again with the score.
	if (QuizMedal > 0 && bShowReview)
	{
		const ECareerMedal Won = ECareerMedal(FMath::Clamp(QuizMedal, 1, 3));
		const FLinearColor Metal = Won == ECareerMedal::Gold ? Hex(0xE2B84E) : (Won == ECareerMedal::Silver ? Hex(0xC4CDD3) : Hex(0xC08552));
		const FLinearColor MetalInk = Won == ECareerMedal::Gold ? Hex(0x7A5E14) : (Won == ECareerMedal::Silver ? Hex(0x55616B) : Hex(0x8A4B1E));
		FString MedalNote = FString::Printf(TEXT("%s · %d:%02d"), *QuizMedalLesson, QuizMedalSeconds / 60, QuizMedalSeconds % 60);
		if (bQuizMedalNewBest) MedalNote += TEXT(" · a new best");
		if (bQuizMedalEasy) MedalNote += TEXT(" · sailed on Easy");
		Review->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 8.f)
		[
			SNew(SBorder).BorderImage(Rounded(PaperRaise, RadiusCard, PaperLine, 1.f)).Padding(FMargin(20.f, 16.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 20.f, 0.f)
				[
					SNew(SBox).WidthOverride(76.f).HeightOverride(76.f)
					[
						SNew(SBorder).BorderImage(Rounded(Metal, 38.f, MetalInk, 3.f)).Padding(FMargin(9.f))
						[ SNew(SBorder).BorderImage(Rounded(FLinearColor::Transparent, 29.f, MetalInk.CopyWithNewOpacity(0.55f), 1.5f)) ]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Medal"), EType::Eyebrow, Accent) ]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(FCareerContent::MedalName(Won) + TEXT(" medal"))).Font(Font(EType::CardTitle)).ColorAndOpacity(MetalInk) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[ SailUI::Text(MedalNote, EType::Small, Muted, true) ]
				]
			]
		];
	}
	if (bDebrief)
	{
		auto Section = [&Summary](const TCHAR* Title, const FString& Detail)
		{
			if (Detail.IsEmpty()) return;
			Summary->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 4.f)[ SailUI::Text(Title, EType::Eyebrow, Accent, true) ];
			Summary->AddSlot().AutoHeight()[ SailUI::Text(Detail, EType::Body, Fg, true) ];
		};
		Section(TEXT("On the water"), QuizDebrief);
		Section(TEXT("What went well"), QuizDidWell);
		Section(TEXT("Try next time"), QuizImprove);
	}
	if (bDone)
	{
		// #518: a checkride taken from a lesson's score screen is alone on the stack, like the lesson's quiz: its way out is
		// back to sailing, not a Pop to the Career screen it never came from.
		const bool bFromCareer = (bCheckride || !QuizRetakeLessonId.IsEmpty()) && Stack.Num() > 1;
		TSharedRef<SSailButton> Done = ActionButton(bFromCareer ? TEXT("Back to the career") : TEXT("Back to sailing"), FSimpleDelegate::CreateLambda([this, bFromCareer]()
		{
			if (bFromCareer) { QuizRetakeLessonId.Reset(); Pop(); }
			else { Quiz.Reset(); CheckrideTierId.Reset(); QuizRetakeLessonId.Reset(); Close(); }
		}), !bCheckride && QuizLessonId.IsEmpty());
		// The certificate moment (UI overhaul phase 5): a passed checkride's certificate, set as a document with a brass
		// double rule, above the line that says what it opens.
		if (bQuizCertificate)
		{
			static const TCHAR* Months[] = { TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"), TEXT("May"), TEXT("June"), TEXT("July"), TEXT("August"),
				TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December") };
			const FDateTime Today = FDateTime::Now();
			const FString Dated = FString::Printf(TEXT("Awarded %d %s %d"), Today.GetDay(), Months[FMath::Clamp(Today.GetMonth() - 1, 0, 11)], Today.GetYear());
			Box->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 4.f)
			[
				SNew(SBorder).BorderImage(Rounded(PaperRaise, 2.f, Brass, 2.f)).Padding(FMargin(5.f))
				[
					SNew(SBorder).BorderImage(Rounded(FLinearColor::Transparent, 0.f, Brass, 1.f)).Padding(FMargin(24.f, 20.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SailUI::Text(TEXT("Certificate"), EType::Eyebrow, Accent) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 6.f)[ SailUI::Text(QuizCertificateName, EType::CardTitle, Fg, true) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SailUI::Text(Dated, EType::Small, Muted) ]
					]
				]
			];
		}
		if (!QuizCareerLine.IsEmpty()) Box->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[ SailUI::Text(QuizCareerLine, EType::Body, Accent, true) ];
		// #402: the finish panel's way on after a lesson: the next lesson, the same again, or the quiz again (not passed).
		TSharedRef<SVerticalBox> Ways = SNew(SVerticalBox);
		TSharedPtr<SWidget> FirstWay;
		if (const FCareerLesson* L = Lesson)
		{
			const FCareerTier* T = Content.Tier(L->TierId);
			const int32 At = T ? T->Lessons.IndexOfByPredicate([L](const FCareerLesson& X) { return X.Id == L->Id; }) : INDEX_NONE;
			const FCareerLesson* NextL = T && T->Lessons.IsValidIndex(At + 1) ? &T->Lessons[At + 1] : nullptr;
			const FSailSave::FLessonRecord* R = SailSaveStore::Progress().FindLesson(L->Id);
			auto Way = [&](const FString& Label, FSimpleDelegate Do, bool bPrimary)
			{
				TSharedRef<SSailButton> B = SNew(SSailButton).Look(bPrimary ? EButtonLook::Primary : EButtonLook::Secondary)
					.Padding(FMargin(16.f, 12.f)).OnClicked(MoveTemp(Do))[ SailUI::Text(Label, EType::Button, bPrimary ? AccentInk : Fg, true) ];
				Ways->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[ B ];
				if (!FirstWay.IsValid()) FirstWay = B;
			};
			const FString LessonId = L->Id;
			// #518: the tier's last lesson closed with its checkride ready: take the written checkride from here, instead of
			// the route through the pause menu, the title and the tier's card. The ways below follow it.
			const FCareerProgress Career = SailCareer::Progress();
			const bool bRideReady = T && !SailCareer::IsFreeSail() && Career.IsCheckrideReady(T->Id) && !Career.HasCertificate(T->CertificateId);
			if (bRideReady)
			{
				const FString TierId = T->Id;
				Way(TEXT("Take the checkride"), FSimpleDelegate::CreateLambda([this, TierId, Rebuild]()
				{
					CheckrideTierId = TierId;
					QuizRetakeLessonId.Reset();
					Quiz.Reset();
					StartQuiz();
					Rebuild();
				}), true);
			}
			if (Needed && !bPassed && !(R && R->bQuizPassed))
			{
				Way(TEXT("Retake the quiz"), FSimpleDelegate::CreateLambda([this, LessonId, Rebuild]()
				{
					QuizRetakeLessonId = LessonId;
					Quiz.Reset();
					StartQuiz();
					Rebuild();
				}), !bRideReady);
			}
			if (NextL)
			{
				const FString NextId = NextL->Id;
				Way(FString::Printf(TEXT("Next lesson: %s"), *NextL->Title), FSimpleDelegate::CreateLambda([this, NextId]()
				{
					if (const FCareerLesson* N = FCareerContent::Get().Lesson(NextId)) StartLesson(*N);
				}), !FirstWay.IsValid());
			}
			Way(TEXT("Sail it again"), FSimpleDelegate::CreateLambda([this, LessonId]()
			{
				if (const FCareerLesson* X = FCareerContent::Get().Lesson(LessonId)) StartLesson(*X);
			}), !FirstWay.IsValid());
		}
		// #601 (the #400 audit): a checkride taken from a lesson's score screen ended with only Back to sailing, into the
		// finished lesson (its panel all done, nothing to do). Its way on is the Career screen (over the pause menu, so Back
		// from there resumes); Back to sailing stays.
		if (bCheckride && !bFromCareer)
		{
			TSharedRef<SSailButton> ToCareer = ActionButton(TEXT("Career"), FSimpleDelegate::CreateLambda([this]()
			{
				Quiz.Reset();
				CheckrideTierId.Reset();
				QuizRetakeLessonId.Reset();
				Stack.Last() = Build(ESailScreen::Pause);
				Push(ESailScreen::Career);
			}), true);
			Ways->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[ SNew(SBox).WidthOverride(320.f)[ ToCareer ] ];
			if (!FirstWay.IsValid()) FirstWay = ToCareer;
		}
		if (bResults) Box->AddSlot().AutoHeight().Padding(0.f, 20.f, 0.f, 8.f)[ SailUI::Text(TEXT("What’s next"), EType::Eyebrow, Accent, true) ];
		Box->AddSlot().AutoHeight().Padding(0.f, bResults ? 0.f : 24.f, 0.f, 0.f)[ Ways ];
		Box->AddSlot().AutoHeight()[ SNew(SBox).WidthOverride(320.f)[ Done ] ];
		E.Focus = FirstWay.IsValid() ? FirstWay : TSharedPtr<SWidget>(Done);
	}
	else
	{
		const FQuizQuestion& Q = Quiz[QuizIndex];
		Box->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 16.f)[ SailUI::Text(Q.Question, EType::CardTitleM, Fg, true) ];
		TSharedPtr<SWidget> First;
		for (int32 I = 0; I < Q.Options.Num(); ++I)
		{
			const bool bRight = I == Q.Answer, bChosen = I == QuizChosen;
			const FLinearColor Edge = !bAnswered ? FLinearColor::Transparent : OnSurface(bRight ? Starboard : (bChosen ? Port : FLinearColor::Transparent));
			const TSharedRef<SWidget> Answer =
				SNew(SBorder).BorderImage(Rounded(Edge.CopyWithNewOpacity(Edge.A * 0.09f), RadiusButton, Edge, 2.f)).Padding(FMargin(12.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[ SailUI::Text(FString::Chr(TCHAR('A' + I)), EType::Button, bAnswered && bRight ? Starboard : Accent) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(Q.Options[I], EType::Body, bAnswered && !bRight && !bChosen ? Muted : Fg, true) ]
						+ SVerticalBox::Slot().AutoHeight()[ bAnswered && (bChosen || bRight)
							? SailUI::Text(bRight ? (bChosen ? TEXT("Your answer · Correct") : TEXT("Correct answer")) : TEXT("Your answer · Incorrect"), EType::Label, bRight ? Starboard : Port, true)
							: SNullWidget::NullWidget ]
					]
				];
			// Reviewed answers are text, so the disabled-button tint cannot dim the feedback.
			if (bAnswered)
			{
				Box->AddSlot().AutoHeight().Padding(4.f, 8.f)[ Answer ];
				continue;
			}
			const FSimpleDelegate Choose = FSimpleDelegate::CreateLambda([this, I, Rebuild]()
			{
				if (QuizChosen >= 0 || !Quiz.IsValidIndex(QuizIndex)) return;
				QuizChosen = I;
				if (I == Quiz[QuizIndex].Answer) ++QuizRight;
				Rebuild();
			});
			QuizOptionClicks.Add(Choose);
			const auto Opt = SNew(SSailButton).Look(EButtonLook::Card).Padding(FMargin(4.f)).OnClicked(Choose)[ Answer ];
			Box->AddSlot().AutoHeight().Padding(0.f, 4.f)[ Opt ];
			if (!First.IsValid()) First = Opt;
		}
		if (bAnswered)
		{
			const bool bLast = QuizIndex + 1 >= Quiz.Num();
			const FSimpleDelegate NextClick = FSimpleDelegate::CreateLambda([this, Rebuild]()
			{
				++QuizIndex;
				QuizChosen = -1;
				if (QuizIndex >= Quiz.Num())
				{
					if (ASailboatPawn* B = Pawn()) B->AddLogEvent(FString::Printf(TEXT("Quiz after %s: %d of %d"), *QuizDrillName, QuizRight, Quiz.Num()));
					// Career 1: the score goes to the lesson, or to the checkride (which may award the certificate).
					const FCareerContent& Content = FCareerContent::Get();
					if (const FCareerTier* T = Content.Tier(CheckrideTierId))
					{
						const bool bAwarded = SailCareer::RecordCheckrideQuiz(T->Id, QuizRight, Quiz.Num());
						if (bAwarded)
						{
							bQuizCertificate = true;
							QuizCertificateName = T->CertificateName;
							const TArray<FString> Opens = TiersOpenedBy(*T);
							QuizCareerLine = T->CertificateName + TEXT(" earned.") + (Opens.Num() ? FString::Printf(TEXT(" Open now: %s."), *FString::Join(Opens, TEXT(", "))) : FString());
						}
						else if (T->Checkride.Quiz.Passes(QuizRight, Quiz.Num())) QuizCareerLine = FString::Printf(TEXT("Passed. The %s is already yours."), *T->CertificateName);
						else QuizCareerLine = TEXT("Review the lesson briefings and retake the checkride from Career.");
					}
					else if (const FCareerLesson* L = Content.Lesson(QuizLessonId))
					{
						const bool bPass = SailCareer::RecordLessonQuiz(L->Id, QuizRight, Quiz.Num());
						const FSailSave::FLessonRecord* Record = SailSaveStore::Progress().FindLesson(L->Id);
						if (!bPass) QuizCareerLine = Record && Record->bQuizPassed ? TEXT("Your earlier pass still counts.")
							: TEXT("Review the lesson notes before your next attempt.");
					}
				}
				Rebuild();
			});
			QuizNextClick = NextClick;
			Advance = ActionButton(bLast ? TEXT("See results") : TEXT("Next question"), NextClick);
			E.Focus = Advance;
		}
		else
		{
			E.Focus = First;
		}
	}
	TSharedRef<SWidget> Page = Box;
	if (!bDone)
	{
		Page = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Top).Padding(0.f, 0.f, 26.f, 0.f)
			[ SNew(SBorder).BorderImage(Rounded(PaperRaise, RadiusCard)).Padding(FMargin(20.f))[ Summary ] ]
			+ SHorizontalBox::Slot().FillWidth(0.64f)[ Box ];
	}
	if (bDebrief)
	{
		Page = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.56f).Padding(0.f, 0.f, 26.f, 0.f)[ Summary ]
			+ SHorizontalBox::Slot().FillWidth(0.44f).VAlign(VAlign_Top)
			[ SNew(SBorder).BorderImage(Rounded(PaperRaise, RadiusCard)).Padding(FMargin(20.f))[ Box ] ];
	}
	QuizScroll = SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(20.f)
		+ SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 8.f)[ Page ];
	const auto Sheet = PanelBox(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
		[ SailUI::Text((bCheckride ? FString(TEXT("Written checkride")) : bDebrief ? FString(TEXT("Lesson results")) : FString(TEXT("Quiz"))) + TEXT("  ·  ") + (Tier ? Tier->Name : QuizDrillName), EType::Eyebrow, Accent, true) ]
		+ SVerticalBox::Slot().FillHeight(1.f)[ QuizScroll.ToSharedRef() ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, Advance ? 12.f : 0.f, 0.f, 0.f)
		[ Advance ? StaticCastSharedRef<SWidget>(Advance.ToSharedRef()) : SNullWidget::NullWidget ], FMargin(28.f, 22.f));
	PaperScope.Reset();
	E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 80.f))
	[ SNew(SBox).WidthOverride(bDone && !bDebrief ? 1080.f : 1420.f)[ Sheet ] ];
	TArray<Prompt> Prompts;
	if (!bAnswered) Prompts.Add(Prompt(TEXT("↑ ↓"), TEXT("↑ ↓"), bDone ? TEXT("Navigate") : TEXT("Answer")));
	Prompts.Add(Prompt(TEXT("Enter"), TEXT("A"), bAnswered ? TEXT("Continue") : TEXT("Select")));
	Prompts.Add(Prompt(TEXT("PgUp / PgDn"), TEXT("LT / RT"), TEXT("Scroll")));
	Prompts.Add(Prompt(TEXT("Esc"), TEXT("B"), bDone ? TEXT("Back") : bCheckride ? TEXT("Exit checkride") : TEXT("Skip quiz")));
	E.Footer = PromptBar(Prompts, FString());
	return E;
}

// ---------------------------------------------------------------- Career

SSailFrontEnd::FEntry SSailFrontEnd::BuildCareer()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const FCareerContent& Content = FCareerContent::Get();
	const FCareerProgress Career = SailCareer::Progress();
	const FSailSave::FProgress& Prog = Career.Get();
	auto MedalColour = [](ECareerMedal M)
	{
		// (On the paper page the metals are inks dark enough to read: 4.5:1 or better on chart paper.)
		if (OnPaper()) return M == ECareerMedal::Gold ? Hex(0x7A5E14) : (M == ECareerMedal::Silver ? Hex(0x55616B) : (M == ECareerMedal::Bronze ? Hex(0x8A4B1E) : Dim));
		return M == ECareerMedal::Gold ? Hex(0xE2B84E) : (M == ECareerMedal::Silver ? Hex(0xC4CDD3) : (M == ECareerMedal::Bronze ? Hex(0xC08552) : Dim));
	};
	auto Rebuild = [this]() { Stack.Last() = Build(ESailScreen::Career); Show(Stack.Last(), true); };
	// #438: until a tier is picked, focus starts on the next lesson to sail (the first without a medal), not the tier card;
	// while the first job waits, on its card (#439: the lesson's focus used to win, so Enter skipped the first job).
	const ECareerFocus StartFocus = CareerFocus(Prog, !CareerTierId.IsEmpty());
	const bool bFocusLesson = StartFocus == ECareerFocus::NextLesson;
	TSharedPtr<SWidget> FirstJobFocus, SelectedTier, LessonTarget;
	bool bNextMarked = false;
	FString SelectedLock;
	const bool bEasy = USailingSettings::Get()->Difficulty == ESailingDifficulty::Easy;
	const FString MedalLimit = FCareerContent::MedalName(bEasy ? Content.EasyMaxMedal : ECareerMedal::Gold);
	// The tier on show: the one chosen, else the first open tier without its certificate.
	const FCareerTier* Shown = Content.Tier(CareerTierId);
	for (const FCareerTier& T : Content.Tiers)
	{
		if (Shown) break;
		if (Career.IsTierOpen(T.Id) && T.IsReady() && !Career.HasCertificate(T.CertificateId)) Shown = &T;
	}
	if (!Shown && Content.Tiers.Num()) Shown = &Content.Tiers[0];

	// Left: the tiers, under the first job while it waits (#439: skipped on the first-launch screen, or left unfinished).
	TSharedRef<SVerticalBox> Tiers = SNew(SVerticalBox);
	if (ShowsFirstJob(Prog))
	{
		TSharedRef<SSailButton> FirstJob = SNew(SSailButton).Padding(FMargin(16.f, 12.f))
			.OnClicked_Lambda([this]() { StartFirstJob(USailingSettings::Get()->Difficulty == ESailingDifficulty::Easy); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SailUI::Text(TEXT("First job"), EType::CardTitleS, Fg) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 24.f, 0.f)[ Pill(TEXT("Not sailed"), false) ]   // #599 (was "Waiting")
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(TEXT("Take the club keelboat across to the lesson dock with your instructor aboard."), EType::Small, Muted, true) ]
		];
		Tiers->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ FirstJob ];
		FirstJobFocus = FirstJob;
	}
	for (const FCareerTier& T : Content.Tiers)
	{
		if (!SailCatalog::InSliceTier(T.Id)) continue;   // #399: the slice's tiers (and the stretch) only
		const bool bOpen = Career.IsTierOpen(T.Id), bHeld = Career.HasCertificate(T.CertificateId);
		FString State;
		if (bHeld) State = TEXT("Certificate earned");
		else if (!T.IsReady()) State = TEXT("Lessons to come");   // #440: coming, not open, until it has lessons
		else if (!bOpen)
		{
			const FCareerTier* By = Content.Tiers.FindByPredicate([&T](const FCareerTier& X) { return X.Unlocks.Tiers.Contains(T.Id); });
			State = T.OpensAfter.IsSet() ? T.OpensAfter.Reason : (By ? FString::Printf(TEXT("Earn the %s"), *By->CertificateName) : FString(TEXT("Locked")));
		}
		else State = FString::Printf(TEXT("%d of %d lessons with medals"), Career.LessonsAtLeast(T, ECareerMedal::Bronze), T.Lessons.Num());
		if (Shown == &T && !bOpen) SelectedLock = State;
		const FString Id = T.Id;
		TSharedRef<SSailButton> Card = SNew(SSailButton).Padding(FMargin(16.f, 12.f)).IsSelected_Lambda([Shown, Id]() { return Shown && Shown->Id == Id; })
			.OnClicked_Lambda([this, Id, Rebuild]() { CareerTierId = Id; Rebuild(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SailUI::Text(T.Name, EType::CardTitleS, bOpen && T.IsReady() ? Fg : Muted, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 24.f, 0.f)[ Pill(bHeld ? TEXT("Certified") : (!T.IsReady() ? TEXT("Coming") : (bOpen ? TEXT("Open") : TEXT("Locked"))), bHeld) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(State, EType::Small, Muted, true) ]
		];
		Tiers->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ Card ];
		if (Shown && Shown->Id == T.Id) SelectedTier = E.Focus = Card;
	}
	// The logbook's totals under the tiers.
	Tiers->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
	[
		PanelBox(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%.1f"), Prog.HoursSailed), TEXT("Hours")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%.1f"), Prog.LogbookMiles), TEXT("Miles (nm)"), true) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Fact(FString::Printf(TEXT("%d/%d"), Prog.RacesWon, Prog.RacesSailed), TEXT("Races won"), true) ], FMargin(16.f, 12.f))
	];

	// Right: the tier's lessons and checkride, a page of chart paper (UI overhaul; the tiers stay on glass beside it).
	TOptional<FScopedPaper> PaperScope;
	PaperScope.Emplace();
	TSharedRef<SVerticalBox> Detail = SNew(SVerticalBox);
	if (Shown)
	{
		const FCareerTier& T = *Shown;
		const bool bOpen = Career.IsTierOpen(T.Id);
		const int32 WorldIndex = FMath::Max(FSailSave::WorldIndex(T.WorldId), 0);
		TArray<FString> BoatNames;
		for (const FString& B : T.Boats) if (FSailSave::BoatIndex(B) >= 0) BoatNames.Add(SailCatalog::Boat(FSailSave::BoatIndex(B)).Name);
		const bool bHeld = Career.HasCertificate(T.CertificateId);
		const bool bFree = Career.IsFreeSail();
		FString Why;
		const bool bReady = Career.IsCheckrideReady(T.Id, &Why);
		Detail->AddSlot().AutoHeight()[ SailUI::Text(T.Name, EType::CardTitle, Fg, true) ];
		Detail->AddSlot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)[ SailUI::Text(FString::Printf(TEXT("%s · %s"), *(WorldIndex < 2 ? SailCatalog::World(WorldIndex).Name : FString(TEXT("The Gulf"))),
			BoatNames.Num() ? *FString::Join(BoatNames, TEXT(", ")) : TEXT("boats to come")), EType::Eyebrow, Accent, true) ];
		Detail->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 4.f)[ SailUI::Text(T.Summary, EType::Body, Fg, true) ];
		if (!T.Learning.IsEmpty()) Detail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[ SailUI::Text(T.Learning, EType::Small, Muted, true) ];
		if (T.IsReady())
		{
			const FString Milestone = !bOpen ? SelectedLock : bHeld ? T.CertificateName + TEXT(" earned")
				: bReady ? FString(bFree ? TEXT("Switch to Career in Settings to take the checkride") : TEXT("Ready for the written checkride")) : Why;
			Detail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(SBorder).BorderImage(Rounded(PaperRaise, RadiusButton)).Padding(FMargin(14.f, 10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(!bOpen ? TEXT("How to unlock") : bHeld ? TEXT("Certified") : TEXT("Checkride progress"), EType::Eyebrow, Accent) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SailUI::Text(Milestone, EType::Button, Fg, true) ]
				]
			];
		}
		for (int32 I = 0; I < T.Lessons.Num(); ++I)
		{
			const FCareerLesson& L = T.Lessons[I];
			const FSailSave::FLessonRecord* R = Prog.FindLesson(L.Id);
			const ECareerMedal M = Career.LessonMedal(L.Id);
			const bool bNext = bOpen && !bNextMarked && M == ECareerMedal::None;
			if (bNext) bNextMarked = true;
			const FString MedalText = (Career.IsLessonMedalEasy(L.Id) ? FString(TEXT("Easy · ")) : FString()) + FCareerContent::MedalName(M);
			FString Result;
			if (R && M != ECareerMedal::None)
			{
				const int32 Sec = FMath::RoundToInt32(R->BestSeconds);
				if (Sec > 0) Result = FString::Printf(TEXT("Best %d:%02d  ·  "), Sec / 60, Sec % 60);
				Result += R->bQuizPassed ? FString(TEXT("Quiz passed")) : R->QuizOf > 0
					? FString::Printf(TEXT("Quiz %d of %d"), R->QuizBest, R->QuizOf) : FString(TEXT("Quiz pending"));
			}
			const ESailingDrill Drill = L.Drill;
			const FString TierWorld = T.WorldId, TierBoat = T.Boats.Num() ? T.Boats[0] : FString(TEXT("J22"));
			TSharedRef<SSailButton> Row = SNew(SSailButton).Padding(FMargin(14.f, 8.f)).IsEnabled(bOpen)
				.OnClicked_Lambda([this, Drill, TierWorld, TierBoat, LessonConditions = L.Conditions, LessonTraffic = L.Traffic, LessonId = L.Id]()
				{
					// #402: Start lesson: its drill in the tier's world and first boat, cast off at once (the briefing opens
					// as it loads); the lesson's conditions are the lesson day, traffic off.
					Pending = USailSessionSubsystem::MakeLesson(TierWorld, TierBoat, int32(Drill) - 1, LessonConditions, LessonTraffic);
					Pending.LessonId = LessonId;
					CastOff();
				})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
				[ SailUI::Text(FString::Printf(TEXT("%02d"), I + 1), EType::Button, bNext ? Accent : Muted) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(L.Title, bNext ? EType::Button : EType::Ui, Fg, true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, Result.IsEmpty() ? 0.f : 4.f, 0.f, 0.f)
					[ Result.IsEmpty() ? SNullWidget::NullWidget : SailUI::Text(Result, EType::Small, Muted, true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[ bNext ? Pill(TEXT("Next lesson"), true) : M == ECareerMedal::None ? SNullWidget::NullWidget : SailUI::Text(MedalText, EType::Label, MedalColour(M)) ]
			];
			Detail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[ Row ];
			if (bOpen && SelectedTier)
			{
				const auto Nav = MakeShared<FNavigationMetaData>();
				Nav->SetNavigationExplicit(EUINavigation::Left, SelectedTier);
				Row->AddMetadata(Nav);
				if (!LessonTarget || bNext) LessonTarget = Row;
			}
			if (bFocusLesson && bNext) E.Focus = Row;
			// #402: a lesson sailed to a medal whose quiz has not passed: take the quiz here, without sailing it again.
			if (bOpen && M != ECareerMedal::None && !(R && R->bQuizPassed) && !SailCareer::IsFreeSail())
			{
				const FString LessonId = L.Id;
				Detail->AddSlot().AutoHeight().Padding(34.f, 0.f, 0.f, 10.f)
				[
					SNew(SBox).WidthOverride(260.f).HAlign(HAlign_Left)
					[
						ActionButton(TEXT("Take the quiz"), FSimpleDelegate::CreateLambda([this, LessonId]()
						{
							QuizRetakeLessonId = LessonId;
							CheckrideTierId.Reset();
							Quiz.Reset();
							Push(ESailScreen::Quiz);
						}), false)
					]
				];
			}
		}
		if (SelectedTier && LessonTarget)
		{
			const auto Nav = MakeShared<FNavigationMetaData>();
			Nav->SetNavigationExplicit(EUINavigation::Right, LessonTarget);
			SelectedTier->AddMetadata(Nav);
		}
		if (T.Lessons.Num() == 0 && T.Learning.IsEmpty())
		{
			Detail->AddSlot().AutoHeight().Padding(0.f, 6.f)[ PanelBox(SailUI::Text(TEXT("No lessons available yet."), EType::Body, Muted, true), FMargin(16.f, 12.f)) ];
		}
		// The checkride and the certificate.
		if (T.IsReady())
		{
			const FSailSave::FCertificateRecord* Cert = Prog.Certificates.FindByPredicate([&T](const FSailSave::FCertificateRecord& C) { return C.Id == T.CertificateId; });
			const FSailSave::FCheckrideRecord* Ride = Prog.FindCheckride(T.Checkride.Id);
			FString RideLine = bHeld ? FString::Printf(TEXT("%s earned %s."), *T.CertificateName, Cert ? *ShortDate(Cert->EarnedAt, true) : TEXT(""))
				: FString::Printf(TEXT("Written exam  ·  %d questions  ·  %.0f%% to pass"), T.Checkride.Quiz.Questions, T.Checkride.Quiz.Pass * 100.0);
			if (Ride && Ride->QuizOf > 0 && !bHeld) RideLine += FString::Printf(TEXT("  ·  Best score %d of %d"), Ride->QuizBest, Ride->QuizOf);
			if (!bHeld && !bReady && T.Checkride.MinMedal > Content.EasyMaxMedal)
				RideLine += FString::Printf(TEXT("\nUse Realistic handling to earn %s or better."), *FCareerContent::MedalName(T.Checkride.MinMedal).ToLower());
			if (bFree) RideLine += TEXT("\nSwitch to Career in Settings to take the written checkride.");
			const FString TierId = T.Id;
			TSharedRef<SSailButton> Take = ActionButton(bHeld ? TEXT("Retake the written checkride") : TEXT("Take the written checkride"),
				FSimpleDelegate::CreateLambda([this, TierId]() { CheckrideTierId = TierId; Quiz.Reset(); Push(ESailScreen::Quiz); }));
			Detail->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				PanelBox(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)[ SailUI::Text(T.Checkride.Title.IsEmpty() ? FString(TEXT("Checkride")) : T.Checkride.Title, EType::CardTitleS, Fg, true) ]
						+ SHorizontalBox::Slot().AutoWidth()[ Pill(bHeld ? TEXT("Certified") : (bReady && !bFree ? TEXT("Ready") : TEXT("Not yet")), bHeld || (bReady && !bFree)) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 10.f)[ SailUI::Text(RideLine, EType::Body, Muted, true) ]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).WidthOverride(360.f).HAlign(HAlign_Left).Visibility(bReady && !bFree ? EVisibility::Visible : EVisibility::Collapsed)[ Take ] ],
					FMargin(18.f, 14.f))
			];
		}
	}

	CareerDetail = SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(24.f)
		+ SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)[ Detail ];
	const auto DetailPage = PanelBox(CareerDetail.ToSharedRef(), FMargin(22.f, 18.f, 10.f, 18.f));
	PaperScope.Reset();

	E.Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Header(Content.School.IsEmpty() ? FString(TEXT("Career")) : Content.School, TEXT("Career"), 0) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
			[
				PanelBox(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Lesson rules"), EType::Eyebrow, Accent) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
					[ SailUI::Text(FString::Printf(TEXT("%s handling  ·  Up to %s"), bEasy ? TEXT("Easy") : TEXT("Realistic"), *MedalLimit), EType::Button, Fg) ], FMargin(18.f, 12.f))
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 24.f, 0.f, 90.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.36f).Padding(0.f, 0.f, 24.f, 0.f)[ SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll).NavigationScrollPadding(24.f) + SScrollBox::Slot()[ Tiers ] ]
			+ SHorizontalBox::Slot().FillWidth(0.64f)[ DetailPage ]
		];
	if (StartFocus == ECareerFocus::FirstJob && FirstJobFocus.IsValid()) E.Focus = FirstJobFocus;
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("← →"), TEXT("← →"), TEXT("Tiers / lessons")),
		Prompt(TEXT("PgUp / PgDn"), TEXT("LT / RT"), TEXT("Page")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Back")) }, FString());
	return E;
}

// ---------------------------------------------------------------- first launch (#402)

SSailFrontEnd::FEntry SSailFrontEnd::BuildFirstLaunch()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	TOptional<FScopedPaper> PaperScope;   // the card is a sheet of chart paper (UI overhaul phase 2)
	PaperScope.Emplace();
	USailingSettings* S = USailingSettings::Get();
	if (FirstQuality < 0) FirstQuality = int32(S->Quality);   // pre-picked from the GPU, as the settings already are
#if PLATFORM_WINDOWS
	const TArray<FString> Tiers = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
#else
	const TArray<FString> Tiers = { TEXT("Low"), TEXT("Medium"), TEXT("High") };
#endif
	FirstQuality = FMath::Clamp(FirstQuality, 0, Tiers.Num() - 1);
	static const TCHAR* const TierLines[] = { TEXT("Plain water and sky; the lightest on the machine."), TEXT("Sun-lit water, clouds and sails; the usual choice."),
		TEXT("Everything on, reflections and light that bounces; wants a strong GPU."), TEXT("A desktop GPU's best: finer clouds, sharper image.") };
	TSharedRef<SSailChoice> Quality = SNew(SSailChoice).Label(TEXT("Picture quality")).Options(Tiers)
		.Index_Lambda([this]() { return FirstQuality; }).OnChanged_Lambda([this](int32 I) { FirstQuality = I; });
	TSharedRef<SSailChoice> Sails = SNew(SSailChoice).Label(TEXT("How the boat sails")).Options({ TEXT("Easy"), TEXT("Realistic") })
		.Index_Lambda([this]() { return bFirstEasy ? 0 : 1; }).OnChanged_Lambda([this](int32 I) { bFirstEasy = I == 0; });
	// UI overhaul: the interface mode is asked once here too (it applies at once and is saved with the settings).
	TSharedRef<SSailChoice> HelpChoice = SNew(SSailChoice).Label(TEXT("On-screen help")).Options({ TEXT("Helpful"), TEXT("Natural"), TEXT("Off") })
		.Index_Lambda([]() { return int32(SailUI::UiMode()); })
		.OnChanged_Lambda([](int32 I) { SailUI::SetUiMode(SailUI::EUiMode(FMath::Clamp(I, 0, 2))); });
	auto Remember = [](bool bSkipped)
	{
		FSailSave::FFirstLaunch& F = SailSaveStore::Progress().FirstLaunch;
		F.bSeen = true;
		F.bSkipped = bSkipped;
		F.At = FDateTime::UtcNow();
	};
	TSharedRef<SSailButton> Start = ActionButton(TEXT("Start your first job"), FSimpleDelegate::CreateLambda([this, Remember]()
	{
		USailingSettings* Set = USailingSettings::Get();
		Set->Quality = ESailingQuality(FirstQuality);
		Remember(false);
		StartFirstJob(bFirstEasy);
	}));
	TSharedRef<SSailButton> Skip = ActionButton(TEXT("Skip to the menu"), FSimpleDelegate::CreateLambda([this, Remember]()
	{
		USailingSettings* Set = USailingSettings::Get();
		Set->Quality = ESailingQuality(FirstQuality);
		Set->Difficulty = bFirstEasy ? ESailingDifficulty::Easy : ESailingDifficulty::Realistic;
		Remember(true);
		Set->Save();
		Stack.Last() = Build(ESailScreen::Title);
		Show(Stack.Last(), true);
	}), false);
	E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(720.f)
		[
			PanelBox(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(TEXT("Blue Heron Sailing School"), EType::Eyebrow, Accent) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)[ SailUI::Text(TEXT("Three things before your first job"), EType::CardTitleM, Fg, true) ]
				+ SVerticalBox::Slot().AutoHeight()[ Quality ]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 2.f, 16.f, 14.f)[ SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(TierLines[FMath::Clamp(FirstQuality, 0, 3)]); }).Font(Font(EType::Small)).ColorAndOpacity(OnSurface(Muted)).AutoWrapText(true) ]
				+ SVerticalBox::Slot().AutoHeight()[ Sails ]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 2.f, 16.f, 14.f)[ SailUI::Text(TEXT("Easy: the helm and trim help you, and she won't round up or lay over. You can switch any time in Settings. Gold medals need Realistic."), EType::Small, Muted, true) ]
				+ SVerticalBox::Slot().AutoHeight()[ HelpChoice ]
				+ SVerticalBox::Slot().AutoHeight().Padding(16.f, 2.f, 16.f, 22.f)[ SailUI::Text(TEXT("Helpful explains as you sail. Natural shows a glimpse with few words. Off leaves the view clear. H changes it on the water."), EType::Small, Muted, true) ]
				+ SVerticalBox::Slot().AutoHeight()[ Start ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[ Skip ],
				FMargin(28.f))
		]
	];
	PaperScope.Reset();
	E.Focus = Start;
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Choose")), Prompt(TEXT("← →"), TEXT("← →"), TEXT("Change")) }, TEXT("All three can be changed later in Settings"));
	return E;
}

bool SSailFrontEnd::ShowsFirstJob(const FSailSave::FProgress& Progress)
{
	return Progress.FirstLaunch.bSeen && !Progress.IsSceneDone(TEXT("first-job"));
}

SSailFrontEnd::ECareerFocus SSailFrontEnd::CareerFocus(const FSailSave::FProgress& Progress, bool bTierPicked)
{
	if (bTierPicked) return ECareerFocus::TierCard;
	// #599: the first job has the focus only until a lesson has been sailed (it had kept it with both tiers certified).
	// Free Sail records no lessons, so there the card keeps the focus while the first job is unsailed: on purpose (the
	// first job is still the way in).
	return ShowsFirstJob(Progress) && Progress.Lessons.Num() == 0 ? ECareerFocus::FirstJob : ECareerFocus::NextLesson;
}

bool SSailFrontEnd::ResumesFirstJob(const FSailSessionConfig& Last, const FSailSave::FProgress& Progress)
{
	return Last.SceneId == TEXT("first-job") && !Progress.IsSceneDone(TEXT("first-job"));
}

void SSailFrontEnd::StartFirstJob(bool bEasy)
{
	// The first job: the J/22 sailing off Rush Creek (the lake's open-water spot), the lesson day, no traffic.
	Pending = USailSessionSubsystem::MakeDefault();
	Pending.World = 0;
	Pending.LaunchSpot = 1;
	Pending.Boat = FMath::Max(FSailSave::BoatIndex(TEXT("J22")), 0);
	Pending.Mode = ESailMode::Free;
	Pending.Traffic = 0;
	Pending.bEasy = bEasy;
	Pending.bLearningMode = true;
	Pending.bFreeSail = false;
	Pending.SceneId = TEXT("first-job");
	CastOff();
}

// ---------------------------------------------------------------- modal confirm

SSailFrontEnd::FEntry SSailFrontEnd::BuildConfirm()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	TOptional<FScopedPaper> PaperScope;   // the question is a slip of chart paper (UI overhaul phase 2)
	PaperScope.Emplace();
	TSharedRef<SSailButton> Yes = ActionButton(ConfirmYes, FSimpleDelegate::CreateLambda([this]() { TFunction<void()> Do = ConfirmAction; Pop(); if (Do) Do(); }));
	TSharedRef<SSailButton> No = ActionButton(ConfirmNo.IsEmpty() ? FString(TEXT("Cancel")) : ConfirmNo,
		FSimpleDelegate::CreateLambda([this]() { TFunction<void()> Do = ConfirmNoAction; Pop(); if (Do) Do(); }), false);
	E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(560.f)
		[
			PanelBox(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SailUI::Text(ConfirmQuestion, EType::CardTitleM, Fg, true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 24.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 12.f, 0.f)[ Yes ]
					+ SHorizontalBox::Slot().FillWidth(1.f)[ No ]
				], FMargin(28.f))
		]
	];
	PaperScope.Reset();
	E.Focus = No;
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Cancel")) }, FString());
	return E;
}

// ---------------------------------------------------------------- Feedback (docs/sentry, #410)

void SSailFrontEnd::OpenFeedback()
{
	// The view without the menus, for the report: the engine takes it at the end of the next frame.
	FeedbackShot = FPaths::Combine(SailFeedback::LocalDir(), TEXT("pending-shot.png"));
	IFileManager::Get().Delete(*FeedbackShot, false, true, true);
	FScreenshotRequest::RequestScreenshot(FeedbackShot, false, false);
	FeedbackResult.Reset();
	Push(ESailScreen::Feedback);
}

void SSailFrontEnd::SendFeedbackForm()
{
	const USailingSettings* S = USailingSettings::Get();
	FFeedbackReport R;
	R.Kind = FeedbackKind == 1 ? EFeedbackKind::Idea : EFeedbackKind::Bug;
	R.WhatHappened = FeedbackText.TrimStartAndEnd();
	R.Title = FeedbackTitle;
	R.Title = SailFeedback::DefaultTitle(R, FDateTime::Now());   // no title: the first line, else the kind and time
	R.Expected = R.Kind == EFeedbackKind::Bug ? FeedbackExpected.TrimStartAndEnd() : FString();
	R.bAttachPlace = bFeedbackPlace;
	const FString Stamp = SailCatalog::BuildStamp();
	R.Context.Add({ TEXT("Build"), Stamp.IsEmpty() ? FString::Printf(TEXT("dev %s"), FApp::GetBuildVersion()) : Stamp });
	R.Context.Add({ TEXT("Platform"), FString::Printf(TEXT("%s, %s"), ANSI_TO_TCHAR(FPlatformProperties::IniPlatformName()), *GRHIAdapterName) });
	R.Context.Add({ TEXT("Quality"), UEnum::GetValueAsString(S->Quality) });
	// The bundle's tags (#410): short values to filter by, no personal ids.
	const USailSessionSubsystem* Session = USailSessionSubsystem::Get(Player.Get());
	ASailboatPawn* Boat = Pawn();
	R.Tags.Add(TEXT("feedback_kind"), SailFeedback::KindId(R.Kind));
	R.Tags.Add(TEXT("world"), FSailSave::WorldId(S->World));
	R.Tags.Add(TEXT("boat"), FSailSave::BoatId(S->BoatType));
	R.Tags.Add(TEXT("lesson"), Boat && Boat->GetDrill().IsActive() ? FString(DrillName(Boat->GetDrill().GetDrill())) : FString(TEXT("none")));
	R.Tags.Add(TEXT("game_mode"), USailSessionSubsystem::ModeName(Session && Session->bHasActive ? Session->Active.Mode : ESailMode::Free));
	R.Tags.Add(TEXT("quality"), StaticEnum<ESailingQuality>()->GetNameStringByValue(int64(S->Quality)));
	R.Tags.Add(TEXT("input"), SailUI::UsingGamepad() ? TEXT("gamepad") : TEXT("keyboard"));
	if (Boat && !Boat->GetFeedbackRecorder().IsEmpty())
	{
		R.Tags.Add(TEXT("wind_kts"), FString::Printf(TEXT("%.0f"), Boat->GetFeedbackRecorder().Latest().TwsKn));
		R.Tags.Add(TEXT("fps"), FString::Printf(TEXT("%.0f"), Boat->GetFeedbackRecorder().MeanFps()));
	}
	if (R.CarriesPlace())
	{
		const FString WorldId = FSailSave::WorldId(S->World), BoatId = FSailSave::BoatId(S->BoatType);
		R.Context.Add({ TEXT("World"), WorldId });
		R.Context.Add({ TEXT("Boat"), BoatId });
		R.Context.Add({ TEXT("Weather"), UEnum::GetValueAsString(S->WeatherPreset) });
		if (ASailboatPawn* P = Pawn())
		{
			const FFeedbackRecorder& Rec = P->GetFeedbackRecorder();
			R.TelemetryJson = Rec.ToJson();
			if (!Rec.IsEmpty()) R.Repro = SailFeedback::ReproArgs(WorldId, BoatId, Rec.Latest(), Rec.Latest().TwsKn);
			if (P->GetDrill().IsActive()) R.Context.Add({ TEXT("Drill"), DrillName(P->GetDrill().GetDrill()) });
		}
		R.LogTail = SailFeedback::LogTail();
		R.SaveJson = SailFeedback::SaveForReport();
	}
	// The view, then photo mode's latest two shots when asked: three at most, each a JPEG under 8 MB.
	TArray<FString> Pngs;
	if (IFileManager::Get().FileExists(*FeedbackShot)) Pngs.Add(FeedbackShot);
	if (bFeedbackPhotos && Boat)
	{
		const TArray<FString>& Photos = Boat->GetSessionPhotos();
		for (int32 I = FMath::Max(0, Photos.Num() - 2); I < Photos.Num(); ++I) if (IFileManager::Get().FileExists(*Photos[I])) Pngs.Add(Photos[I]);
	}
	for (int32 I = 0; I < Pngs.Num(); ++I)
	{
		const FString Jpeg = FPaths::Combine(SailFeedback::LocalDir(), FString::Printf(TEXT("pending-shot%d.jpg"), I + 1));
		R.ShotPaths.Add(SailFeedback::ShotToJpeg(Pngs[I], Jpeg) ? Jpeg : Pngs[I]);
	}
	const FString Folder = SailFeedback::WriteLocal(R, SailFeedback::LocalDir());
	// pc/feedback-send: a report goes whether or not Send crash reports is on (with it off, by itself over HTTP: SendFeedback).
	const EFeedbackSend Result = SailFeedback::SendsReport(S->bSendCrashReports, SailCrashReports::IsEnabled()) ? SailCrashReports::SendFeedback(R) : EFeedbackSend::Saved;
	UE_LOG(LogSailing, Log, TEXT("Feedback: %s report saved to %s%s"), SailFeedback::KindId(R.Kind), *SailCrashReports::ScrubPaths(Folder), Result == EFeedbackSend::Sent ? TEXT(", sent") : Result == EFeedbackSend::Sending ? TEXT(", sending") : TEXT(""));
	FeedbackResult = SailFeedback::ResultLine(Result);
	FeedbackTitle.Reset(); FeedbackText.Reset(); FeedbackExpected.Reset();
	Pop();
	Confirm(FeedbackResult, TEXT("Back to the game"), [this]() { Close(); }, TEXT("Back to the menu"), nullptr);
}

SSailFrontEnd::FEntry SSailFrontEnd::BuildFeedback()
{
	using namespace SailUI;
	using namespace SailFrontEndImpl;
	FEntry E;
	const bool bBug = FeedbackKind == 0;
	auto Box = [](const FString& Hint, FString* Into, bool bMulti, float Height) -> TSharedRef<SWidget>
	{
		TSharedRef<SWidget> Field = bMulti
			? StaticCastSharedRef<SWidget>(SNew(SMultiLineEditableTextBox).Font(Font(EType::Body)).HintText(FText::FromString(Hint)).AutoWrapText(true)
				.Text(FText::FromString(*Into)).OnTextChanged_Lambda([Into](const FText& T) { *Into = T.ToString(); }))
			: StaticCastSharedRef<SWidget>(SNew(SEditableTextBox).Font(Font(EType::Body)).HintText(FText::FromString(Hint))
				.Text(FText::FromString(*Into)).OnTextChanged_Lambda([Into](const FText& T) { *Into = T.ToString(); }));
		return SNew(SBox).HeightOverride(Height)[ Field ];
	};
	TSharedRef<SSailChoice> Kind = SNew(SSailChoice).Label(TEXT("This is")).Options({ TEXT("A bug"), TEXT("An idea") }).Index_Lambda([this]() { return FeedbackKind; })
		.OnChanged_Lambda([this](int32 I) { FeedbackKind = I; RebuildKeeping(TEXT("Kind")); });
	TSharedRef<SVerticalBox> Form = SNew(SVerticalBox);
	Form->AddSlot().AutoHeight()[ SailUI::Text(TEXT("Send feedback"), EType::ScreenTitle, Fg) ];
	Form->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 16.f)[ SailUI::Text(bBug
		? TEXT("Something went wrong? Say what you did and what you saw. A shot of the view and the last minute of sailing go with it.")
		: TEXT("An idea or a change you'd like? Tell us. A shot of the view goes with it."), EType::Body, Muted, true) ];
	Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ Kind ];
	Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ Box(bBug ? TEXT("Title: the bug in a few words") : TEXT("Title: the idea in a few words"), &FeedbackTitle, false, 40.f) ];
	Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ Box(bBug ? TEXT("What happened?") : TEXT("Your idea: what would you change, and why?"), &FeedbackText, true, 120.f) ];
	if (bBug) Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ Box(TEXT("What did you expect instead?"), &FeedbackExpected, true, 80.f) ];
	else Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
	[
		SNew(SSailChoice).Label(TEXT("Attach where I am")).Options({ TEXT("No"), TEXT("Yes") }).Index_Lambda([this]() { return bFeedbackPlace ? 1 : 0; })
			.OnChanged_Lambda([this](int32 I) { bFeedbackPlace = I == 1; })
			.Note(TEXT("The place, boat, weather and the last minute of sailing, so we can see it in the game."))
	];
	const int32 Photos = Pawn() ? FMath::Min(Pawn()->GetSessionPhotos().Num(), 2) : 0;
	if (Photos > 0) Form->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
	[
		SNew(SSailChoice).Label(Photos == 1 ? TEXT("Add my last photo") : TEXT("Add my last two photos")).Options({ TEXT("No"), TEXT("Yes") })
			.Index_Lambda([this]() { return bFeedbackPhotos ? 1 : 0; }).OnChanged_Lambda([this](int32 I) { bFeedbackPhotos = I == 1; })
			.Note(TEXT("From photo mode (9): fly the camera to the problem, take a photo, then send it here."))
	];
	TSharedRef<SSailButton> Send = ActionButton(TEXT("Send"), FSimpleDelegate::CreateLambda([this]() { SendFeedbackForm(); }));
	TSharedRef<SSailButton> Cancel = ActionButton(TEXT("Cancel"), FSimpleDelegate::CreateLambda([this]() { Pop(); }), false);
	Form->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 12.f, 0.f)[ Send ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Cancel ]
	];
	Form->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[ SailUI::Text(SailCrashReports::IsEnabled()
		? TEXT("Reports go to the developer, with crash reports on or off. No name, account or other screenshots.")
		: TEXT("This build can't send reports, so this one is saved on this computer only (Saved/Feedback)."), EType::Small, Muted, true) ];
	E.Content = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(720.f)[ PanelBox(Form, FMargin(28.f)) ] ];
	E.Focus = Kind;
	E.Footer = PromptBar({ Prompt(TEXT("Enter"), TEXT("A"), TEXT("Select")), Prompt(TEXT("Esc"), TEXT("B"), TEXT("Cancel")) }, FString());
	return E;
}
