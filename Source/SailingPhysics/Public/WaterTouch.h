#pragma once

#include "SailingPhysicsApi.h"
#include "WaterLife.h"

#include <vector>

namespace Sailing
{
	/**
	 * Water touches (docs/water-touches/, cloud work list item 15, Dec 2026): what the animals' splashes and rings do to the
	 * water. FWaterLife (WaterLife.h, wildlife Phase 2) already says where each fish jump, flop, boil and bird plunge or landing
	 * hits the water (Splashes()) and which rings are spreading now (Rings()); nothing drew them. This is the shared logic the
	 * game draws them with, plain C++ so the tests and the offline checks run it:
	 *  - TouchKickFor: a blow on the wake grid round the player's boat (FWakeGrid::FKick: a push down, its radius, foam, a calm
	 *    patch for a boil), so near her a splash leaves a real ring of waves that meets her wake, and a fleck of white;
	 *  - TouchSprayFor: the spray pool's drops, sheets and mist for each kind of splash, sized to the animal (High and Ultra);
	 *  - FTouchRingTable: the rings packed for M_WaterV4, which draws each as a short train of ripples in the normals
	 *    (TouchRingSlope mirrors the shader's profile), out to 128 m from the camera on every V4 tier.
	 */

	/** A blow on the wake grid (FWakeGrid::FKick's fields): Down m/s at its centre over a Gaussian of Radius m, Foam and Calm
	 *  0..1. bKick false: this splash leaves the grid alone (bait flickers are too small for its cells). */
	struct FTouchKick
	{
		bool bKick = false;
		double Radius = 0.2;
		double Down = 0.0;
		double Foam = 0.0;
		double Calm = 0.0;
	};
	SAILINGPHYSICS_API FTouchKick TouchKickFor(const FWaterSplash& S);
	/** The largest push a touch may give (m/s). The capsize kit's cap is 0.35 (a 4 cm ring on the grid); a pelican's plunge,
	 *  the biggest animal splash, is held to a third of it. */
	static constexpr double kTouchMaxDown = 0.12;

	/** One part of a splash's spray: Count quads of a kind (0 drops, 1 sheet, 2 mist), thrown out along the surface at
	 *  OutMin..OutMax m/s within Cone radians either side of the splash's heading (a full turn: all round) and up at
	 *  UpMin..UpMax m/s, sized SizeMin..SizeMax m, living LifeMin..LifeMax s. */
	struct FTouchSprayPart
	{
		int Kind = 0;
		int Count = 0;
		float OutMin = 0.f, OutMax = 0.f;
		float UpMin = 0.f, UpMax = 0.f;
		float SizeMin = 0.02f, SizeMax = 0.05f;
		float LifeMin = 0.4f, LifeMax = 0.8f;
		float Cone = 3.1416f;
		/** Along the heading at the splasher's own speed, this share of it (a gull's skid, a fish's exit). */
		float Carry = 0.f;
	};
	struct FTouchSpray
	{
		FTouchSprayPart Parts[3];
		int NumParts = 0;
		int Total() const { int N = 0; for (int I = 0; I < NumParts; ++I) N += Parts[I].Count; return N; }
	};
	/** Dense is the spray pool's size against High's (1 on High, 2.5 on Ultra): more, finer quads where the pool is bigger. */
	SAILINGPHYSICS_API FTouchSpray TouchSprayFor(const FWaterSplash& S, double Dense);

	/**
	 * The rings for M_WaterV4: a square grid of Cells x Cells cells of CellM round the camera (256 m), each listing up to
	 * PerCell rings that reach into it (their indices + 1, 0 = none), then the ring table, two texels a ring: (north and east
	 * from the grid's corner m, radius m, crest width m) and (strength 0..1, 0, 0, 0). One RGBA float texture, Cells wide and
	 * Cells + TableRows high; a pixel reads its cell's texel and at most PerCell rings, so the cost doesn't grow with the count.
	 * Rings come in the order FWaterLife ranks them (nearest in view first): a cell already holding PerCell keeps those.
	 */
	class SAILINGPHYSICS_API FTouchRingTable
	{
	public:
		static constexpr int Cells = 64;
		static constexpr double CellM = 4.0;
		static constexpr int PerCell = 4;
		static constexpr int MaxRings = 192;                       // Ultra's budget is 160
		static constexpr int RingsPerRow = Cells / 2;              // two texels a ring
		static constexpr int TableRows = MaxRings / RingsPerRow;   // 6
		static constexpr int Rows = Cells + TableRows;
		/** How far out of its crest a ring's train reaches (crest widths): the cells it is listed in. Keep in step with
		 *  TOUCH_RINGS in make_materials.py (its |x| test). */
		static constexpr double ReachWidths = 3.5;

		/** Packs the rings round a camera at (CamNorth, CamEast) (map frame, m). */
		void Build(const std::vector<FWaterRing>& Rings, double CamNorth, double CamEast);
		/** RGBA floats, Cells x Rows texels, row by row (row = north cell, column = east cell). */
		const std::vector<float>& Pixels() const { return Data; }
		/** The grid's south-west corner (map m): cell (0, 0)'s, snapped to whole cells so the grid doesn't swim. */
		double CornerNorth() const { return CornerN; }
		double CornerEast() const { return CornerE; }
		/** Rings packed, rings off the grid or past MaxRings, and cell entries dropped (a cell already holding PerCell). */
		int Packed() const { return NumPacked; }
		int Skipped() const { return NumSkipped; }
		int Crowded() const { return NumCrowded; }
		/** The rings listed in the cell holding a map point (indices into the packed table; empty off the grid). For the tests. */
		std::vector<int> RingsAt(double North, double East) const;
		/** A packed ring's centre (map m), radius, width and strength, as the shader reads them. For the tests. */
		void RingOf(int Index, double& North, double& East, double& Radius, double& Width, double& Strength) const;

	private:
		std::vector<float> Data;
		double CornerN = 0.0, CornerE = 0.0;
		int NumPacked = 0, NumSkipped = 0, NumCrowded = 0;
	};

	/** The ring train's shape across its crest: x = (r - radius) / width; the leading crest at x = 0 and two weaker ripples
	 *  inside it (the shorter waves, slower, fall behind), nothing past |x| = ReachWidths. TOUCH_RINGS mirrors it. */
	SAILINGPHYSICS_API double TouchRingProfile(double X);
	/** Its slope d/dx. */
	SAILINGPHYSICS_API double TouchRingProfileSlope(double X);
	/** The surface's slope (rise per metre, outward positive) a ring of this radius, width and strength draws at distance R
	 *  from its centre: Strength x kTouchRingSlope x the profile's slope. TOUCH_RINGS adds it to the normals' slopes. */
	SAILINGPHYSICS_API double TouchRingSlope(double R, double Radius, double Width, double Strength);
	/** The steepest a full-strength ring's crest leans (rise per metre): a fish's ring is a few millimetres high on a crest a
	 *  few centimetres wide, enough to catch the sky's light on glassy water. */
	static constexpr double kTouchRingSlope = 0.08;
}
