#pragma once

#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

// The fleet meshes use UV1 for material packs and can have several decks at a
// given XY. Match the orthographic camera in Tools/boats/bake_fleet_visibility.py.
// The material checks the sampled height before using either visibility channel.
namespace FleetDeck
{
	inline FSoftObjectPath VisibilityPath(const FString& Tag)
	{
		const FString Name = TEXT("T_DeckVisibility_") + Tag;
		return FSoftObjectPath(TEXT("/Game/Boats/Detail/Fleet/") + Name + TEXT(".") + Name);
	}

	struct FProjection
	{
		UTexture2D* Map = nullptr;
		float SpanCm = 0.f;

		explicit FProjection(const UStaticMesh& Mesh)
		{
			FString Tag = Mesh.GetName();
			if (Tag.StartsWith(TEXT("SM_Frigate_SparDeck"))) Tag = TEXT("Frigate");
			else if (!Tag.RemoveFromStart(TEXT("SM_")) || !Tag.RemoveFromEnd(TEXT("_Hull")) || Tag == TEXT("J22H")) return;

			const FBox Box = Mesh.GetBoundingBox();
			const double X = FMath::Max(-Box.Min.X, Box.Max.X);
			const double Y = FMath::Max(-Box.Min.Y, Box.Max.Y);
			SpanCm = 100.f * FMath::CeilToInt(FMath::Max(2.0 * X, 4.0 * Y) / 100.0 + 0.2);
			Map = Cast<UTexture2D>(VisibilityPath(Tag).TryLoad());
		}

		void Apply(UMaterialInstanceDynamic* Mid) const
		{
			if (!Map || !Mid) return;
			Mid->SetTextureParameterValue(TEXT("DeckVisibilityMap"), Map);
			Mid->SetScalarParameterValue(TEXT("DeckSpanCm"), SpanCm);
		}
	};
}
