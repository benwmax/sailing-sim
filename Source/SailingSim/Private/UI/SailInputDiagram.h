#pragma once

#include "SailboatPawn.h"
#include "SailingBindings.h"
#include "SailingSettings.h"
#include "UI/SailUIStyle.h"
#include "Widgets/SLeafWidget.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"

namespace SailInputDiagram
{
	using FRow = ASailboatPawn::FKeyRow;

	inline bool Matches(const FSailingKeyBinding& B, const FRow& Row)
	{
		return B.Action == Row.Action && ((B.Scale < 0) == Row.bNegative || B.Key == Row.PadAxis);
	}

	inline FString Gesture(FName Action, FKey Key)
	{
		if (!Key.IsValid()) return {};
		if (Action == TEXT("ResetBoat")) return TEXT("Hold 1 s · ");
		if (!Key.IsGamepadKey()) return {};
		if (SailingBindings::IsHoldAction(Action)) return TEXT("Hold 0.5 s · ");
		for (const auto& B : GetDefault<USailingInputSettings>()->GetBindings())
			if (B.Key == Key && SailingBindings::IsHoldAction(B.Action)
				&& (SailingBindings::IsPhotoAction(Action) ? SailingBindings::InPhotoContext(B) : SailingBindings::InBoatContext(B))) return TEXT("Tap · ");
		return {};
	}

	inline FString Describe(const FRow& R)
	{
		const auto& Keys = GetDefault<USailingInputSettings>()->GetBindings();
		TArray<FString> Names;
		if (R.Action == TEXT("Menu")) Names.Add(TEXT("Esc (fixed)"));
		for (const auto& B : Keys)
			if (Matches(B, R)) Names.AddUnique(Gesture(R.Action, B.Key) + SailingBindings::KeyLabel(B.Key));
		if (R.Action == TEXT("Righting") && !R.PadKey.IsValid())
			Names.Add(SailingBindings::KeyLabel(SailingBindings::RightingPadKey(Keys)) + TEXT(" when capsized"));
		return R.Label + TEXT("   /   ") + FString::Join(Names, TEXT("   ·   "));
	}

	class SInputDiagram : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SInputDiagram) {}
			SLATE_ATTRIBUTE(const FRow*, Row)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Row = A._Row; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420, 348); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			using namespace SailUI;
			const auto& Keys = GetDefault<USailingInputSettings>()->GetBindings();
			TSet<FKey> Lit;
			if (const FRow* R = Row.Get())
			{
				for (const auto& B : Keys) if (Matches(B, *R)) Lit.Add(B.Key);
				if (R->Action == TEXT("Menu")) Lit.Add(EKeys::Escape);
				if (R->Action == TEXT("Righting")) Lit.Add(SailingBindings::RightingPadKey(Keys));
			}
			const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			auto Face = Font(EType::Button);
			Face.Size = 11;
			auto Box = [&](float X, float Y, float W, float H, float Radius, FLinearColor Fill, int32 Z)
			{
				FSlateDrawElement::MakeBox(Out, Layer + Z, G.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(FVector2f(X,Y))),
					Rounded(Fill, Radius, PaperLine, 1.f), ESlateDrawEffect::None, Fill);
			};
			auto Key = [&](FKey K, FString Label, float X, float Y, float W = 25, float H = 21, bool bRound = false)
			{
				const bool bLit = Lit.Contains(K);
				Box(X,Y,W,H,bRound ? H/2 : 4.f,bLit ? AccentDeep : PaperRaise,1);
				const FVector2D Size = Measure->Measure(Label, Face);
				const FVector2f Pos(X+(W-Size.X)*0.5f,Y+(H-Size.Y)*0.5f);
				FSlateDrawElement::MakeText(Out,Layer+2,G.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(Pos)),
					Label,Face,ESlateDrawEffect::None,bLit ? Paper : PaperInk);
			};
			Key(EKeys::Escape,TEXT("Esc"),0,0,36);
			for (int32 I=1; I<=12; ++I)
			{
				const FString Label = FString::Printf(TEXT("F%d"),I);
				Key(FKey(*Label),Label,40+(I-1)*31,0,28);
			}
			const FKey Digits[] = {EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero};
			for (int32 I=0; I<10; ++I) Key(Digits[I],FString::FromInt((I+1)%10),I*28,25);
			Key(EKeys::Hyphen,TEXT("-"),280,25);
			Key(EKeys::Equals,TEXT("="),308,25);
			Key(EKeys::BackSpace,TEXT("Back"),336,25,73);
			auto Letters = [&](FString S, int X, int Y)
			{
				for (TCHAR C : S) { FString L = FString::Chr(C); Key(FKey(*L),L,X,Y); X+=28; }
			};
			Key(EKeys::Tab,TEXT("Tab"),0,50,39);
			Letters(TEXT("QWERTYUIOP"),42,50);
			Key(EKeys::LeftBracket,TEXT("["),322,50);
			Key(EKeys::RightBracket,TEXT("]"),350,50);
			Key(EKeys::Backslash,TEXT("\\"),378,50,31);
			Key(EKeys::CapsLock,TEXT("Caps"),0,75,50);
			Letters(TEXT("ASDFGHJKL"),53,75);
			Key(EKeys::Semicolon,TEXT(";"),305,75);
			Key(EKeys::Apostrophe,TEXT("'"),333,75);
			Key(EKeys::Enter,TEXT("Enter"),361,75,48);
			Key(EKeys::LeftShift,TEXT("Shift"),0,100,66);
			Letters(TEXT("ZXCVBNM"),69,100);
			Key(EKeys::Comma,TEXT(","),265,100);
			Key(EKeys::Period,TEXT("."),293,100);
			Key(EKeys::Slash,TEXT("/"),321,100);
			Key(EKeys::LeftControl,TEXT("Ctrl"),0,125,48);
			Key(EKeys::LeftAlt,TEXT("Alt"),51,125,42);
			Key(EKeys::SpaceBar,TEXT("Space"),96,125,156);
			Key(EKeys::Left,TEXT("←"),328,125);
			Key(EKeys::Up,TEXT("↑"),356,100);
			Key(EKeys::Down,TEXT("↓"),356,125);
			Key(EKeys::Right,TEXT("→"),384,125);
			Key(EKeys::End,TEXT("End"),0,170,50);
			Key(EKeys::PageUp,TEXT("PgUp"),0,195,50);
			Key(EKeys::PageDown,TEXT("PgDn"),0,220,50);
			Key(EKeys::MiddleMouseButton,TEXT("MMB"),0,245,50);
			Box(65,207,104,135,46,PaperLine,0);
			Box(242,207,104,135,46,PaperLine,0);
			Box(74,201,263,107,48,PaperLine,0);
			Key(EKeys::Gamepad_LeftTriggerAxis,TEXT("LT"),92,162,61);
			Key(EKeys::Gamepad_RightTriggerAxis,TEXT("RT"),258,162,61);
			Key(EKeys::Gamepad_LeftShoulder,TEXT("LB"),84,186,77);
			Key(EKeys::Gamepad_RightShoulder,TEXT("RB"),250,186,77);
			if (Lit.Contains(EKeys::Gamepad_LeftX) || Lit.Contains(EKeys::Gamepad_LeftY)) Lit.Add(EKeys::Gamepad_LeftThumbstick);
			if (Lit.Contains(EKeys::Gamepad_Right2D)) Lit.Add(EKeys::Gamepad_RightThumbstick);
			Key(EKeys::Gamepad_LeftThumbstick,TEXT("LS"),91,221,43,43,true);
			Key(EKeys::Gamepad_RightThumbstick,TEXT("RS"),225,260,43,43,true);
			Key(EKeys::Gamepad_Special_Left,TEXT("View"),153,217,50);
			Key(EKeys::Gamepad_Special_Right,TEXT("Menu"),208,217,50);
			Key(EKeys::Gamepad_DPad_Up,TEXT("↑"),155,246);
			Key(EKeys::Gamepad_DPad_Down,TEXT("↓"),155,294);
			Key(EKeys::Gamepad_DPad_Left,TEXT("←"),129,270);
			Key(EKeys::Gamepad_DPad_Right,TEXT("→"),181,270);
			Key(EKeys::Gamepad_FaceButton_Top,TEXT("Y"),288,211,26,26,true);
			Key(EKeys::Gamepad_FaceButton_Bottom,TEXT("A"),288,265,26,26,true);
			Key(EKeys::Gamepad_FaceButton_Left,TEXT("X"),261,238,26,26,true);
			Key(EKeys::Gamepad_FaceButton_Right,TEXT("B"),315,238,26,26,true);
			return Layer+2;
		}
	private:
		TAttribute<const FRow*> Row;
	};
}
