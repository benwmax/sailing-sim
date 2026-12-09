#pragma once

#include "CoreMinimal.h"
#include "HullClip.h"

/**
 * docs/frigate-teeth/ (the bow sheet on a long hull). ASailboatPawn::UpdateBowWave lays the bow wave's curl over 35% of
 * the bow's length: 1.2 m on the J/22 and 9.4 m on the frigate, with the same 20 by 8 points and the same pattern
 * numbers in M_BowWave. On a hull of 20 m or more (AWaterSurface::BowSheetFitOn; a shorter hull's sheet is untouched):
 * the crest pattern runs in metres along her (UV's t counts PatternM lengths, the J/22's sheet, where
 * it was 0 to 1 over the whole sheet: the crest's streaks and gaps came out seven times as long on the frigate, a row of
 * white blocks along her bow); and the wake's height beside her is read one and two whole cells off her skin (her grid's
 * cells are 0.75 to 1.5 m: 15 and 30 cm out is the cell under her).
 */
namespace SailingBowSheet
{
	/** The length of sheet M_BowWave's pattern was drawn for (m): the J/22's, about 1.4 m. */
	constexpr double PatternM = 1.4;

	struct FLayout
	{
		int32 Stations = 20;   // along the bow
		int32 Across = 8;
		bool bLong = false;
	};

	/** bClassic: bow wave 2 off (10 by 6). bFit: AWaterSurface::BowSheetFitOn. HullLengthM: the first hull's, bow to stern. */
	inline FLayout LayoutFor(bool bClassic, bool bFit, double HullLengthM)
	{
		FLayout Out;
		Out.bLong = !bClassic && bFit && HullLengthM >= Sailing::FHullClipMap::FitMinLength;
		// The point count is every hull's: 32 by 10 on a long hull was tried and dropped. Each point reads the sea
		// (FWaveField::Height, about 1.5 us with the ocean), so it added 368 reads a frame, about 0.4 ms of game thread on
		// the Mac, and the PC's stills showed no difference; 20 stations over the frigate's 9.4 m are already closer than
		// her wake grid's cells.
		Out.Stations = bClassic ? 10 : 20;
		Out.Across = bClassic ? 6 : 8;
		return Out;
	}

	/** UV's t at a station AftM aft of the sheet's start, Tt its share of the sheet's length (0..1). */
	inline float PatternT(const FLayout& Layout, double AftM, float Tt)
	{
		return Layout.bLong ? float(AftM / PatternM) : Tt;
	}

	/** How far off her skin the wake grid's crest is read (m), the grid's cell being CellM. */
	inline void GridReads(const FLayout& Layout, double CellM, double& OutNear, double& OutFar)
	{
		const double Cell = Layout.bLong ? FMath::Max(CellM, 0.0) : 0.0;
		OutNear = FMath::Max(0.15, Cell);
		OutFar = FMath::Max(0.3, 2.0 * Cell);
	}
}
