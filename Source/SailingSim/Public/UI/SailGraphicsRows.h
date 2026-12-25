#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

class ASailingGameMode;
class USailingSettings;

namespace SailGraphicsRows
{
	/** A visit to Settings > Graphics. Nothing touches the live settings until Apply. */
	struct SAILINGSIM_API FDraft
	{
		struct FRow
		{
			FString Label, Help;
			TArray<FString> Choices;
			int32 Index, Saved;
			bool bHasAuto;
			TFunction<void(USailingSettings&, int32)> Write;
			void Step(int32 Delta) { Index = (Index + Delta + Choices.Num()) % Choices.Num(); }
		};
		TArray<FRow> Rows;
		explicit FDraft(const USailingSettings& Settings, bool bDLSS);
		int32 Changes() const;
		int32 Overrides() const;
		void ResetAuto();
		void Discard();
		void Apply(USailingSettings& Settings);
	};

	// Live controls for the developer Gallery.
	/** Anti-aliasing: Auto, Off, TAA, TSR, SMAA, and NVIDIA's DLAA and DLSS modes where available. */
	SAILINGSIM_API TSharedRef<SWidget> AntiAliasing(ASailingGameMode* GM, bool bNote = true);
	/** One feature's detail: Auto (the tier's own) or a tier. */
	SAILINGSIM_API TSharedRef<SWidget> Detail(ASailingGameMode* GM, const TCHAR* Label, int32 USailingSettings::* Field, const TCHAR* Note);
	SAILINGSIM_API TSharedRef<SWidget> MotionBlur(ASailingGameMode* GM);
	SAILINGSIM_API TSharedRef<SWidget> RenderScale(ASailingGameMode* GM, bool bNote = true);
}
