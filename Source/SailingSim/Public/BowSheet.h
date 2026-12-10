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
 *
 * The sheet from her stem (bFromStem, Dec 9: the PC's stills from dead ahead). The sheet starts at 80% of BowX, which is
 * where the J/22's raked stem meets the water (81%). The frigate's stem is plumb: her waterline starts at 96% of BowX, and at
 * 80% she is already 4.8 m wide a side, so her curl began on her shoulder, 4.4 m aft of her cutwater, and stood out
 * abeam. With the wake's shelf gone (P1) nothing was left at her stem: a hull sitting in flat water. On a long hull the
 * sheet now starts where her keel line meets the sea at rest (StemX), keeps its length, roots a dry station on her
 * centreline (not at her deck's edge, metres out), and stands out along her waterline's normal (OutwardBody), so it
 * wraps her bluff bow from the cutwater. -SailingBowSheetAtShoulder keeps the old start.
 *
 * The frigate had no sheet at all (Dec 10: the PC's second set of stem stills showed none with any switch). The pawn
 * drew the curl only for a boat with a hull part of her own (ModelHull); a ship's outside model (docs/frigate-import/)
 * has none, so UpdateBowWave never ran for her, on main either. With the fit on, a ship's outside model draws it too
 * (ASailboatPawn::UpdateBoatWetness). Her entry is bluff (EntranceSlope 1.40: her waterline is 3.8 m wide a side 2.7 m aft of
 * her stem), so the water stands against it near the whole speed head; the curl's 40% is a fine entry's (HeadShare).
 * Its white builds in over the first metre from her stem, not the first third of a 9 m sheet (CrestIn).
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
		bool bFromStem = false;   // a long hull's sheet starts at her cutwater and follows her waterline's normal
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
		Out.bFromStem = Out.bLong;
		return Out;
	}

	/** Where the hull's keel line meets the sea at rest (body X, m): the forward end of her waterline. Between 45% of
	 *  BowX (taken as wet) and BowX; BowX itself if her stem's top is under water. */
	inline double StemX(const Sailing::FHullShape& Hull, double MainDepth)
	{
		double Wet = 0.45 * Hull.BowX, Dry = Hull.BowX;
		if (Hull.BottomZ(Dry, 0.0, MainDepth) < 0.0) return Dry;
		if (Hull.BottomZ(Wet, 0.0, MainDepth) >= 0.0) return 0.8 * Hull.BowX;   // no keel in the water there: the old start
		for (int32 K = 0; K < 24; ++K)
		{
			const double Mid = 0.5 * (Wet + Dry);
			(Hull.BottomZ(Mid, 0.0, MainDepth) < 0.0 ? Wet : Dry) = Mid;
		}
		return Wet;
	}

	/** The sheet's span along the hull (body X, m): from OutX0 aft to OutX1. As before 80% to 45% of BowX; from her stem,
	 *  the same length starting at StemX. */
	inline void Span(const FLayout& Layout, const Sailing::FHullShape& Hull, double MainDepth, double& OutX0, double& OutX1)
	{
		OutX0 = Hull.BowX * 0.8;
		OutX1 = Hull.BowX * 0.45;
		if (!Layout.bFromStem) return;
		const double Length = OutX0 - OutX1;
		OutX0 = FMath::Max(StemX(Hull, MainDepth), OutX0);
		OutX1 = OutX0 - Length;
	}

	/**
	 * The way the sheet stands out from her side in her own frame (unit, X forward, Y to starboard), from her waterline's
	 * slope there: HalfBeamSlope = d(half beam)/dX, negative on a bow (she narrows forward). Side +1 starboard, -1 port.
	 * A wall-sided station (slope 0) gives straight abeam, as the sheet always stood; a bluff bow turns it forward, to
	 * 72 degrees at the most (a slope of -3), so the two sides never point straight ahead into each other.
	 */
	inline FVector2D OutwardBody(double HalfBeamSlope, double Side)
	{
		const double Forward = FMath::Clamp(-HalfBeamSlope, 0.0, 3.0);
		const double Len = FMath::Sqrt(Forward * Forward + 1.0);
		return FVector2D(Forward / Len, Side / Len);
	}

	/** Her waterline's half beam at body X, upright at rest (m): where her surface (FHullShape::BottomZ) reaches the sea.
	 *  0 ahead of her stem. */
	inline double RestHalfBeam(const Sailing::FHullShape& Hull, double MainDepth, double X)
	{
		if (Hull.BottomZ(X, 0.0, MainDepth) >= 0.0) return 0.0;
		double Wet = 0.0, Dry = FMath::Max(Hull.DeckHalfBeam(X), 0.02);
		if (Hull.BottomZ(X, Dry, MainDepth) < 0.0) return Dry;
		for (int32 K = 0; K < 20; ++K)
		{
			const double Mid = 0.5 * (Wet + Dry);
			(Hull.BottomZ(X, Mid, MainDepth) < 0.0 ? Wet : Dry) = Mid;
		}
		return Dry;
	}

	/** How fast her waterline widens from her stem: its half beam 5% of her length aft of StemX, over that distance.
	 *  The maxi's knife of a bow is 0.11, a spoon bow rounding up to its stem about 0.6 (the J-Class yacht 0.56, the J/22
	 *  0.66), the frigate's bluff bow 1.40. */
	inline double EntranceSlope(const Sailing::FHullShape& Hull, double MainDepth)
	{
		const double Aft = FMath::Max(0.05 * (Hull.BowX - Hull.SternX), 0.1);
		return RestHalfBeam(Hull, MainDepth, StemX(Hull, MainDepth) - Aft) / Aft;
	}

	/** The curl's crest as a share of the speed head V^2 / 2g. A fine entry parts the water: 40%, the curl's number on
	 *  every boat so far. Against a bluff entry the water all but stops (the whole head is the most a steady flow can
	 *  stand): 80% from a slope of 1.2, none of it under 0.7. Only for a sheet from her stem; any other keeps 40%. */
	constexpr float FineHeadShare = 0.4f;
	constexpr float BluffHeadShare = 0.8f;
	inline float HeadShare(const FLayout& Layout, double Slope)
	{
		return Layout.bFromStem ? FMath::Lerp(FineHeadShare, BluffHeadShare, FMath::SmoothStep(0.7f, 1.2f, float(Slope))) : FineHeadShare;
	}

	/** How much of the crest's white a station carries (0..1): it builds in aft of the stem, where the sheet has widened
	 *  (a sheet whitened where it is 15 cm wide was a flat blob at the J/22's stem). Over the sheet's first third; from
	 *  her stem on a long hull over the first metre (a third of her 9 m sheet left her cutwater and her crest bare). */
	inline float CrestIn(const FLayout& Layout, double AftM, float Tt)
	{
		return Layout.bFromStem ? FMath::SmoothStep(0.2f, 1.f, float(AftM)) : FMath::SmoothStep(0.1f, 0.35f, Tt);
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
