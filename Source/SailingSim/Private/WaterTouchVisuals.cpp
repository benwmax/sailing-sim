// Water touches (docs/water-touches/, cloud work list item 15): the animals mark the water. AWildlifeActor runs the water
// life (Sailing::FWaterLife, wildlife Phase 2) beside the birds and hands over each frame the splashes (fish jumping, flopping,
// rolling and boiling; birds plunging and landing) and the rings spreading from them. Here they become
//  - a blow on the wake grid round the player's boat (Sailing::TouchKickFor): the solver carries it off as a real ring of waves
//    that meets her wake, with a fleck of white or, for a boil, a smooth patch (the slick channel); Medium and up;
//  - spray from the pool's drops, sheets and mist, sized to the animal (Sailing::TouchSprayFor; High and Ultra, as the bow's,
//    within kReachM of the camera, a small share of the pool);
//  - rings drawn by M_WaterV4 (TOUCH_RINGS) from Sailing::FTouchRingTable: the grid of 4 m cells round the camera and the
//    ring table, uploaded each frame as one small float texture (64 x 70 texels, 72 KB); every V4 tier.

#include "WaterSurface.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "Waves.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Texture2D.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h"

namespace WaterTouchLocal
{
	// The release switch. 0 here ships the water as it was before water touches (the animals leave no mark).
	int32 GWaterTouches = 1;
	FAutoConsoleVariableRef CVarWaterTouches(TEXT("sailing.WaterTouches"), GWaterTouches,
		TEXT("Water touches (1 on, 0 off): animals' splashes and rings on the water (wake grid blows, spray, M_WaterV4 rings)."));

	constexpr double kReachM = 120.0;        // splashes farther from the camera throw no spray (as UpdateSpray's)
	constexpr float kPoolShare = 0.15f;      // the share of the spray pool the animals may hold (the bow, storm and capsize keep theirs)
	constexpr int32 kMaxPending = 256;       // splashes waiting for the next tick (a burst of bait at most)
	constexpr int32 kKicksPerFrame = 12;     // blows on the wake grid a frame, the nearest first
	constexpr float kCameraFadeM = 2.f;      // quads shrink inside this distance of the camera (as capsize water's)

	UTexture2D* MakeRingMap()
	{
		using Sailing::FTouchRingTable;
		UTexture2D* Tex = UTexture2D::CreateTransient(FTouchRingTable::Cells, FTouchRingTable::Rows, PF_A32B32G32R32F);
		if (!Tex) return nullptr;
		Tex->SRGB = false;
		Tex->Filter = TF_Nearest;   // indices and positions, never blended (the shader reads texel centres)
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->CompressionSettings = TC_HDR;
		Tex->UpdateResource();
		return Tex;
	}

	void UploadRingMap(UTexture2D* Tex, const std::vector<float>& Values)
	{
		using Sailing::FTouchRingTable;
		// As WaterSurface.cpp's UploadFloats: nothing to reach without a resource (-nullrhi), or the copy is never freed.
		if (!Tex || !Tex->GetResource() || Values.size() != size_t(FTouchRingTable::Cells) * FTouchRingTable::Rows * 4u) return;
		const int32 Bytes = int32(Values.size() * sizeof(float));
		uint8* Copy = new uint8[Bytes];
		FMemory::Memcpy(Copy, Values.data(), Bytes);
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, FTouchRingTable::Cells, FTouchRingTable::Rows);
		Tex->UpdateTextureRegions(0, 1, Region, FTouchRingTable::Cells * 4 * sizeof(float), 4 * sizeof(float), Copy, [](uint8* Data, const FUpdateTextureRegion2D* R)
		{
			delete[] Data;
			delete R;
		});
	}
}

bool AWaterSurface::WaterTouchesOn()
{
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicWaterTouches"));
	return WaterTouchLocal::GWaterTouches != 0 && !ClassicArg.Get();
}

void AWaterSurface::SetWaterTouches(const std::vector<Sailing::FWaterSplash>& NewSplashes, const std::vector<Sailing::FWaterRing>& NewRings)
{
	if (!WaterTouchesOn())
	{
		PendingTouches.clear();
		TouchRingsNow.clear();
		return;
	}
	for (const Sailing::FWaterSplash& S : NewSplashes)
	{
		if (int32(PendingTouches.size()) >= WaterTouchLocal::kMaxPending) break;
		PendingTouches.push_back(S);
	}
	TouchRingsNow = NewRings;
}

void AWaterSurface::UpdateWaterTouches(float DeltaSeconds)
{
	using namespace Sailing;
	using namespace WaterTouchLocal;
	if (!WaterMaterial) return;
	if (!WaterTouchesOn())
	{
		PendingTouches.clear();
		TouchRingsNow.clear();
		if (bTouchRingsOn)
		{
			WaterMaterial->SetVectorParameterValue(TEXT("TouchP"), FLinearColor(0.f, 0.f, 0.f, 0.f));
			bTouchRingsOn = false;
		}
		return;
	}
	const FWaveField* Waves = GetWaves();
	const double T = GetSimTime();
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamWorld = CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation();
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), CamWorld);
	const FVector CamM3(CamM.X, CamM.Y, (CamWorld.Z - GetActorLocation().Z) / Sailing::CmPerMeter);   // as UpdateSpray's

	// The splashes: blows on the wake grid (inside the grid the water last drew: its corner and size are the game thread's own
	// copies, the grid itself may be stepping on a worker), then the spray.
	if (!PendingTouches.empty() && DeltaSeconds > 0.f)
	{
		WaterTouchStats.Splashes += int32(PendingTouches.size());
		if (WakeFoamN > 0)
		{
			const float GridM = WakeFoamN * WakeFoamCell;
			const float Margin = 10.f * WakeFoamCell;   // the sponge's 8 cells and a little
			TArray<const FWaterSplash*, TInlineAllocator<32>> InGrid;
			for (const FWaterSplash& S : PendingTouches)
			{
				const float LN = float(S.North - WakeFoamOrigin.X), LE = float(S.East - WakeFoamOrigin.Y);
				if (LN > Margin && LE > Margin && LN < GridM - Margin && LE < GridM - Margin) InGrid.Add(&S);
			}
			InGrid.Sort([&CamM](const FWaterSplash& A, const FWaterSplash& B)
			{
				return FVector2D::DistSquared(FVector2D(A.North, A.East), CamM) < FVector2D::DistSquared(FVector2D(B.North, B.East), CamM);
			});
			for (int32 I = 0; I < InGrid.Num() && I < kKicksPerFrame; ++I)
			{
				const FTouchKick K = TouchKickFor(*InGrid[I]);
				if (!K.bKick) continue;
				FWakeGrid::FKick Kick;
				Kick.At = FVector2D(InGrid[I]->North, InGrid[I]->East);
				Kick.Radius = float(K.Radius);
				Kick.Down = float(K.Down);
				Kick.Foam = float(K.Foam);
				Kick.Calm = float(K.Calm);
				AddKick(Kick);
				++WaterTouchStats.Kicks;
			}
		}
		// The spray (High and Ultra, as the bow's): its pool and the animals' share of it.
		static SailingArgs::FCachedFlag NoSprayArg(TEXT("SailingNoSpray"));
		if (Tier >= 2 && !NoSprayArg.Get() && Waves)
		{
			const int32 Pool = Spray ? Spray->GetInstanceCount() : (USailingSettings::Get()->Quality == ESailingQuality::Ultra ? 3000 : 1200);
			const double Dense = double(Pool) / 1200.0;
			const int32 Share = FMath::RoundToInt(kPoolShare * Pool);
			int32 Held = 0;
			for (const FDroplet& D : Droplets) Held += D.bTouch;
			for (const FWaterSplash& S : PendingTouches)
			{
				if (FVector2D::Distance(FVector2D(S.North, S.East), CamM) > kReachM) continue;
				const FTouchSpray Plan = TouchSprayFor(S, Dense);
				const FVector P(S.North, S.East, Waves->Height(S.North, S.East, T) + 0.02);
				const float Near = FMath::Clamp(float(FVector::Dist(P, CamM3)) / kCameraFadeM, 0.35f, 1.f);
				const FVector2D Dir(FMath::Cos(S.HeadingRad), FMath::Sin(S.HeadingRad));
				for (int32 Pi = 0; Pi < Plan.NumParts; ++Pi)
				{
					const FTouchSprayPart& Part = Plan.Parts[Pi];
					for (int32 I = 0; I < Part.Count; ++I)
					{
						if (Held >= Share || Droplets.Num() >= Pool) { ++WaterTouchStats.Refused; continue; }
						const FVector2D Out2 = Dir.GetRotated(FMath::RadiansToDegrees(SprayRng.FRandRange(-Part.Cone, Part.Cone)));
						const float Out = SprayRng.FRandRange(Part.OutMin, Part.OutMax);
						const float Carry = Part.Carry * S.SpeedMs;
						FDroplet D;
						D.P = P;
						D.V = FVector(Out2.X * Out + Dir.X * Carry, Out2.Y * Out + Dir.Y * Carry, SprayRng.FRandRange(Part.UpMin, Part.UpMax));
						D.Life = SprayRng.FRandRange(Part.LifeMin, Part.LifeMax);
						D.Size = SprayRng.FRandRange(Part.SizeMin, Part.SizeMax) * Near;
						D.Kind = uint8(Part.Kind == 0 ? ESprayKind::Drops : (Part.Kind == 1 ? ESprayKind::Sheet : ESprayKind::Mist));
						D.Seed = SprayRng.FRand();
						D.bTouch = 1;
						Droplets.Add(D);
						++Held;
						++WaterTouchStats.Quads;
					}
				}
			}
		}
	}
	PendingTouches.clear();

	// The rings: packed round the camera and uploaded for M_WaterV4 (none: the shader skips them).
	if (!TouchRingMap) TouchRingMap = MakeRingMap();
	const bool bRings = (!TouchRingsNow.empty() || !MooringRings.empty()) && TouchRingMap;
	if (bRings)
	{
		const size_t Animals = TouchRingsNow.size();
		for (const auto& R : MooringRings)
		{
			if (TouchRingsNow.size() >= Sailing::FTouchRingTable::MaxRings) break;
			TouchRingsNow.push_back(R);
		}
		TouchTable.Build(TouchRingsNow, CamM.X, CamM.Y);
		TouchRingsNow.resize(Animals);
		UploadRingMap(TouchRingMap, TouchTable.Pixels());
		if (!bTouchRingsOn) WaterMaterial->SetTextureParameterValue(TEXT("TouchRings"), TouchRingMap);
		WaterMaterial->SetVectorParameterValue(TEXT("TouchP"), FLinearColor(float(TouchTable.CornerNorth()), float(TouchTable.CornerEast()), TouchTable.Packed() > 0 ? 1.f : 0.f, 0.f));
		bTouchRingsOn = true;
		WaterTouchStats.Rings = FMath::Max(WaterTouchStats.Rings, TouchTable.Packed());
		WaterTouchStats.Skipped = FMath::Max(WaterTouchStats.Skipped, TouchTable.Skipped());
		WaterTouchStats.Crowded = FMath::Max(WaterTouchStats.Crowded, TouchTable.Crowded());
	}
	else if (bTouchRingsOn)
	{
		WaterMaterial->SetVectorParameterValue(TEXT("TouchP"), FLinearColor(0.f, 0.f, 0.f, 0.f));
		bTouchRingsOn = false;
	}

	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugWaterTouches"));
	WaterTouchStats.Seconds += FMath::Max(DeltaSeconds, 0.f);
	if (WaterTouchStats.Seconds >= 1.f)
	{
		if (DebugArg.Get())
		{
			SAIL_LOG(Display, TEXT("WaterTouches debug: %.1f s splashes %d grid blows %d spray quads %d refused %d (pool share) rings %d (most at once) off the grid %d crowded %d"),
				WaterTouchStats.Seconds, WaterTouchStats.Splashes, WaterTouchStats.Kicks, WaterTouchStats.Quads, WaterTouchStats.Refused,
				WaterTouchStats.Rings, WaterTouchStats.Skipped, WaterTouchStats.Crowded);
		}
		WaterTouchStats = FWaterTouchStats();
	}
}
