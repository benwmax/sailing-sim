#include "UI/SailGraphicsRows.h"
#include "UI/SailWidgets.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"

namespace SailGraphicsRowsImpl
{
	/** Picks an option from a list of values (the first that matches, else the first). */
	int32 IndexOf(const TArray<int32>& Values, int32 V)
	{
		const int32 I = Values.IndexOfByKey(V);
		return I == INDEX_NONE ? 0 : I;
	}
	const TArray<int32> Scales = { 0, 100, 82, 67, 50 };
	const TArray<FString> ScaleNames = { TEXT("Auto"), TEXT("100%"), TEXT("82%"), TEXT("67%"), TEXT("50%") };

	void AntiAliasingOptions(bool bDLSS, TArray<int32>& AAValues, TArray<FString>& AANames)
	{
		AAValues = { -1, 0, 2, 4, 5 };
		AANames = { TEXT("Auto"), TEXT("Off"), TEXT("TAA"), TEXT("TSR"), TEXT("SMAA") };
		if (bDLSS)
		{
			AAValues.Append({ 10, 11, 12, 13 });
			AANames.Append({ TEXT("DLAA"), TEXT("DLSS Quality"), TEXT("DLSS Balanced"), TEXT("DLSS Performance") });
		}
	}
}

namespace SailGraphicsRows
{
	FDraft::FDraft(const USailingSettings& S, bool bDLSS)
	{
		using namespace SailGraphicsRowsImpl;
		auto Add = [this](FString Label, FString Help, TArray<FString> Choices, int32 Index, bool bAuto,
			TFunction<void(USailingSettings&, int32)> Write)
		{
			Rows.Add(FRow{ MoveTemp(Label), MoveTemp(Help), MoveTemp(Choices), Index, Index, bAuto, MoveTemp(Write) });
		};
		auto Numbers = [&](const TCHAR* Label, const TCHAR* Help, int32 USailingSettings::* Field,
			const TArray<int32>& Values, const TArray<FString>& Names, bool bAuto = true)
		{
			Add(Label, Help, Names, IndexOf(Values, S.*Field), bAuto,
				[Field, Values](USailingSettings& Target, int32 I) { Target.*Field = Values[I]; });
		};
		Add(TEXT("Quality preset"), TEXT("Only settings on Auto follow the preset. Lower the preset to improve frame rate. Individual overrides stay in place."),
			{ TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") }, FMath::Clamp(int32(S.Quality), 0, 3), false,
			[](USailingSettings& Target, int32 I) { Target.Quality = ESailingQuality(I); });
		TArray<int32> AAValues;
		TArray<FString> AANames;
		AntiAliasingOptions(bDLSS, AAValues, AANames);
		Numbers(TEXT("Anti-aliasing"), bDLSS ? TEXT("TSR sharpens edges. DLAA uses native resolution. DLSS sets its own render scale.")
			: TEXT("TSR sharpens edges when upscaling. TAA is lighter. SMAA avoids ghosting but can shimmer."), &USailingSettings::AntiAliasing, AAValues, AANames);
		auto Detail = [&](const TCHAR* Label, const TCHAR* Help, int32 USailingSettings::* Field)
		{
			Numbers(Label, Help, Field, { -1, 0, 1, 2, 3 }, { TEXT("Auto"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") });
		};
		Detail(TEXT("Shadows"), TEXT("Higher settings draw sharper shadows farther from the boat."), &USailingSettings::ShadowQuality);
		Detail(TEXT("Lighting"), TEXT("Controls bounced light in shaded areas under hulls and trees."), &USailingSettings::LightingQuality);
		Detail(TEXT("Reflections"), TEXT("Lower this to reduce the cost of drawing reflected scenery."), &USailingSettings::ReflectionQuality);
		Detail(TEXT("Clouds"), TEXT("Lower this to spend less time rendering the sky in cloudy weather."), &USailingSettings::CloudQuality);
		Detail(TEXT("Water"), TEXT("Low simplifies the water surface. Medium and above draw the full sea."), &USailingSettings::WaterQuality);
		Detail(TEXT("Foliage"), TEXT("Controls how many trees appear along the shore."), &USailingSettings::FoliageQuality);
		Detail(TEXT("View distance"), TEXT("Higher settings keep distant scenery visible for longer."), &USailingSettings::ViewDistanceQuality);
		Numbers(TEXT("Motion blur"), TEXT("Turn off to keep details clearer when the camera moves."), &USailingSettings::MotionBlur,
			{ 0, 1 }, { TEXT("Off"), TEXT("On") }, false);
		Numbers(TEXT("Render scale"), bDLSS ? TEXT("Lower scales trade sharpness for speed. DLSS overrides this setting.")
			: TEXT("Lower scales trade sharpness for speed. Auto lets High reduce resolution in busy views."), &USailingSettings::ResolutionScale, Scales, ScaleNames);
		Numbers(TEXT("Frame rate cap"), TEXT("Limits frames per second to reduce power use and heat."), &USailingSettings::FrameCap,
			{ 30, 45, 60, 120, 0 }, { TEXT("30"), TEXT("45"), TEXT("60"), TEXT("120"), TEXT("Uncapped") }, false);
		Add(TEXT("Look"), TEXT("Cinematic adds warm highlights, cool shadows and stronger bloom. Photo mode always uses it."),
			{ TEXT("Natural"), TEXT("Cinematic") }, S.bCinematicLook ? 1 : 0, false,
			[](USailingSettings& Target, int32 I) { Target.bCinematicLook = I == 1; });
		Add(TEXT("Water on the lens"), TEXT("On High and Ultra, rain and spray can leave droplets on the camera."),
			{ TEXT("Off"), TEXT("On") }, S.bLensWater ? 1 : 0, false,
			[](USailingSettings& Target, int32 I) { Target.bLensWater = I == 1; });
	}

	int32 FDraft::Changes() const
	{
		int32 Count = 0;
		for (const FRow& Row : Rows) if (Row.Index != Row.Saved) ++Count;
		return Count;
	}

	int32 FDraft::Overrides() const
	{
		int32 Count = 0;
		for (const FRow& Row : Rows) if (Row.bHasAuto && Row.Index != 0) ++Count;
		return Count;
	}

	void FDraft::ResetAuto()
	{
		for (FRow& Row : Rows) if (Row.bHasAuto) Row.Index = 0;
	}

	void FDraft::Discard()
	{
		for (FRow& Row : Rows) Row.Index = Row.Saved;
	}

	void FDraft::Apply(USailingSettings& Settings)
	{
		for (FRow& Row : Rows)
		{
			if (Row.Saved == Row.Index) continue;
			Row.Write(Settings, Row.Index);
			Row.Saved = Row.Index;
		}
	}

	TSharedRef<SWidget> AntiAliasing(ASailingGameMode* GM, bool bNote)
	{
		using namespace SailGraphicsRowsImpl;
		USailingSettings* S = USailingSettings::Get();
		TWeakObjectPtr<ASailingGameMode> Mode = GM;
		// Bean's playtest: anti-aliasing and each feature's detail on their own, Auto following the tier.
		// NVIDIA DLSS's modes join the list where the optional plugin is installed and the GPU is NVIDIA's.
		const bool bDLSS = USailingSettings::DLSSAvailable();
		TArray<int32> AAValues;
		TArray<FString> AANames;
		AntiAliasingOptions(bDLSS, AAValues, AANames);
		const FString Note = !bNote ? FString()
			: bDLSS ? TEXT("TSR: the sharpest of the engine's own. DLAA and DLSS: NVIDIA's AI anti-aliasing and upscaling (DLSS sets its own render scale).")
			: TEXT("TSR: the sharpest, upscales from the render resolution. TAA: lighter. SMAA: no ghosting, more shimmer.");
		return SNew(SSailChoice).Label(TEXT("Anti-aliasing")).Options(AANames)
			.Index_Lambda([S, AAValues]() { return IndexOf(AAValues, S->AntiAliasing); })
			.OnChanged_Lambda([S, Mode, AAValues](int32 I) { S->AntiAliasing = AAValues[I]; S->Save(); if (Mode.IsValid()) Mode->ApplyQualitySettings(); })
			.Note(Note);
	}

	TSharedRef<SWidget> Detail(ASailingGameMode* GM, const TCHAR* Label, int32 USailingSettings::* Field, const TCHAR* Note)
	{
		USailingSettings* S = USailingSettings::Get();
		TWeakObjectPtr<ASailingGameMode> Mode = GM;
		return SNew(SSailChoice).Label(Label).Options({ TEXT("Auto"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") })
			.Index_Lambda([S, Field]() { return FMath::Clamp(S->*Field + 1, 0, 4); })
			.OnChanged_Lambda([S, Mode, Field](int32 I) { S->*Field = I - 1; S->Save(); if (Mode.IsValid()) Mode->ApplyQualitySettings(); })
			.Note(Note);
	}

	TSharedRef<SWidget> MotionBlur(ASailingGameMode* GM)
	{
		using namespace SailGraphicsRowsImpl;
		USailingSettings* S = USailingSettings::Get();
		TWeakObjectPtr<ASailingGameMode> Mode = GM;
		// Off and On only (Dec 22 release, Bean's "Default Off"): the old Auto (-1, still in older saves) shows and acts as Off.
		return SNew(SSailChoice).Label(TEXT("Motion blur")).Options({ TEXT("Off"), TEXT("On") })
			.Index_Lambda([S]() { return S->MotionBlur == 1 ? 1 : 0; })
			.OnChanged_Lambda([S, Mode](int32 I) { S->MotionBlur = I == 1 ? 1 : 0; S->Save(); if (Mode.IsValid()) Mode->ApplyQualitySettings(); });
	}

	TSharedRef<SWidget> RenderScale(ASailingGameMode* GM, bool bNote)
	{
		using namespace SailGraphicsRowsImpl;
		USailingSettings* S = USailingSettings::Get();
		TWeakObjectPtr<ASailingGameMode> Mode = GM;
		return SNew(SSailChoice).Label(TEXT("Render scale")).Options(ScaleNames)
			.Index_Lambda([S]() { return IndexOf(Scales, S->ResolutionScale); })
			.OnChanged_Lambda([S, Mode](int32 I) { S->ResolutionScale = Scales[I]; S->Save(); if (Mode.IsValid()) Mode->ApplyQualitySettings(); })
			.Note(bNote ? TEXT("Auto is the tier's own: 67% with TAA on Medium; native on High, stepping down to 82% in the busiest views.") : TEXT(""));
	}
}
