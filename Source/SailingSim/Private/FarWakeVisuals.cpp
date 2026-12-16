// Far wake lanes (docs/far-wake/, vessel water V2): every vessel's track on the water at any distance, for minutes.
// Sailing::FFarWakeMap (FarWake.h) holds the lanes round the camera; here every boat and power vessel stamps its track
// each frame, the cells that changed are uploaded to FarWakeMap, and M_WaterV4's FAR_WAKE block draws a paler, smoother
// lane with white for her first length and thin white edges after (High and Ultra).

#include "WaterSurface.h"
#include "BenchRunner.h"
#include "SailboatPawn.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "TrafficManager.h"
#include "Traffic.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "SailingSettings.h"
#include "SailingGameMode.h"

namespace FarWakeLocal
{
	// The release switch. 0 draws the water as before (no lanes past the wake grid).
	int32 GFarWake = 1;
	FAutoConsoleVariableRef CVarFarWake(TEXT("sailing.FarWake"), GFarWake,
		TEXT("Far wake lanes (1 on, 0 off): every vessel's track on the water at any distance, for minutes (High and Ultra)."));

	constexpr int32 kPowerIdBase = 1 << 24;   // power vessels' ids, apart from the pawns'

	/** How her lane looks from her kind and speed over the ground (m/s): smoothing and white, 0..1. */
	void SailLooks(double Speed, double& Slick, double& White)
	{
		// A sailboat: a faint smoother track from a knot or so; lacy white only when she's going (5 kn and up), none in light air.
		Slick = 0.7 * FMath::Clamp((Speed - 0.5) / 2.5, 0.0, 1.0);
		White = 0.5 * Sailing::SmoothStep(2.5, 4.5, Speed);
	}

	void PowerLooks(double Speed, double& Slick, double& White)
	{
		// A power vessel stirs more: a ship at 10 kn (5 m/s) leaves a full lane and white for her first length; a trawler at
		// 3 kn little white.
		Slick = 0.9 * FMath::Clamp(Speed / 3.0, 0.0, 1.0);
		White = FMath::Clamp((Speed - 1.0) / 3.0, 0.0, 1.0);
	}

	/** Uploads the changed blocks (each copied for the render thread, which frees it). */
	void UploadBlocks(UTexture2D* Tex, const std::vector<Sailing::FFarWakeCell>& Cells, const std::vector<Sailing::FFarWakeRect>& Blocks)
	{
		if (!Tex || !Tex->GetResource()) return;   // -nullrhi: no resource, an update would never free its copy
		constexpr int32 Res = Sailing::FFarWakeMap::Res;
		constexpr int32 Bpp = sizeof(Sailing::FFarWakeCell);
		for (const Sailing::FFarWakeRect& B : Blocks)
		{
			if (B.Rows <= 0 || B.Cols <= 0) continue;
			uint8* Copy = new uint8[size_t(B.Rows) * B.Cols * Bpp];
			for (int32 R = 0; R < B.Rows; ++R)
			{
				FMemory::Memcpy(Copy + size_t(R) * B.Cols * Bpp, &Cells[size_t(B.Row0 + R) * Res + B.Col0], size_t(B.Cols) * Bpp);
			}
			// Texture x is the map's Y (columns), y the map's X (rows), as the shader reads float2(p.y, p.x).
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(B.Col0, B.Row0, 0, 0, B.Cols, B.Rows);
			Tex->UpdateTextureRegions(0, 1, Region, B.Cols * Bpp, Bpp, Copy, [](uint8* Data, const FUpdateTextureRegion2D* Rg)
			{
				delete[] Data;
				delete Rg;
			});
		}
	}
}

bool AWaterSurface::FarWakeOn()
{
	static SailingArgs::FCachedFlag NoFarWakeArg(TEXT("SailingNoFarWake"));
	return FarWakeLocal::GFarWake != 0 && !NoFarWakeArg.Get() && USailingSettings::Get()->Quality >= ESailingQuality::High;
}

void AWaterSurface::UpdateFarWake()
{
	using namespace Sailing;
	using namespace FarWakeLocal;
	if (!WaterMaterial) return;
	const bool bOn = FarWakeOn();
	if (!bOn)
	{
		if (bFarWakeWasOn) WaterMaterial->SetVectorParameterValue(TEXT("FarWakeRect"), FLinearColor(0.f, 0.f, float(FFarWakeMap::SizeM()), 0.f));
		bFarWakeWasOn = false;
		FarWake.Reset();
		return;
	}
	if (!FarWake)
	{
		FarWake = MakeUnique<FFarWakeMap>();
	}
	if (!FarWakeTexture)
	{
		FarWakeTexture = UTexture2D::CreateTransient(FFarWakeMap::Res, FFarWakeMap::Res, PF_A32B32G32R32F);
		FarWakeTexture->SRGB = false;
		FarWakeTexture->Filter = TF_Nearest;   // the shader weighs the four cells itself (empty ones left out)
		FarWakeTexture->AddressX = TA_Wrap;
		FarWakeTexture->AddressY = TA_Wrap;
		FarWakeTexture->CompressionSettings = TC_HDR;
		FarWakeTexture->UpdateResource();
	}
	WaterMaterial->SetTextureParameterValue(TEXT("FarWakeMap"), FarWakeTexture);
	bFarWakeWasOn = true;

	// The render clock: the shader ages the lanes against WaveTime.
	const double Now = GetRenderTime();
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation());
	FarWake->Recentre(CamM.X, CamM.Y);

	// Every sailboat (the player's and the traffic's), from her stern.
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;
		const FBoatModel& M = It->GetBoatModel();
		const FBoatConfig& Cfg = M.GetConfig();
		const Vec3 O = M.OriginPosition();
		const Vec3 V = M.GetState().Velocity;
		const double Speed = FMath::Sqrt(V.X * V.X + V.Y * V.Y);
		if (Speed < 0.3) continue;
		const double H = M.GetState().Orientation.Heading();
		FFarWakeSource S;
		S.Id = int32(It->GetUniqueID() & 0x00FFFFFF);
		S.SternX = O.X - 0.45 * Cfg.LengthOverall * FMath::Cos(H);
		S.SternY = O.Y - 0.45 * Cfg.LengthOverall * FMath::Sin(H);
		S.Heading = H;
		S.Beam = Cfg.Beam;
		SailLooks(Speed, S.Slick, S.White);
		FarWake->Stamp(S, Now);
	}
	// Every power vessel of the traffic.
	for (TActorIterator<ATrafficManager> It(GetWorld()); It; ++It)
	{
		for (const FTrafficVessel& V : It->GetSim().GetVessels())
		{
			if (V.IsSail() || V.bAnchored) continue;
			const double Speed = FMath::Sqrt(V.Power.VX * V.Power.VX + V.Power.VY * V.Power.VY);
			if (Speed < 0.3) continue;
			const double L = V.Length();
			FFarWakeSource S;
			S.Id = kPowerIdBase + V.Id;
			S.SternX = V.Power.X - 0.45 * L * FMath::Cos(V.Power.Heading);
			S.SternY = V.Power.Y - 0.45 * L * FMath::Sin(V.Power.Heading);
			S.Heading = V.Power.Heading;
			S.Beam = V.Beam();
			PowerLooks(Speed, S.Slick, S.White);
			FarWake->Stamp(S, Now);
		}
	}
	FarWake->EndFrame();

	std::vector<FFarWakeRect> Blocks;
	FarWake->TakeDirty(Blocks);
	UploadBlocks(FarWakeTexture, FarWake->GetCells(), Blocks);
	WaterMaterial->SetVectorParameterValue(TEXT("FarWakeRect"), FLinearColor(float(FarWake->CentreX()), float(FarWake->CentreY()), float(FFarWakeMap::SizeM()), 1.f));
}
