#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"

#include <algorithm>
#include <vector>

namespace Sailing
{
	/**
	 * The water's hull clip (docs/boat-water-clip/): every hull of a boat on one grid in her body frame, which
	 * M_WaterV4 reads (AWaterSurface::UpdateHullClip) to drop the drawn sea below her bottom wherever it is inside a
	 * hull. One map serves every boat: a catamaran's two hulls, a trimaran's amas and the maxi's sections
	 * (FHullShape::Stations) are all just texels, and the water between the hulls stays.
	 *
	 * Each texel (column along X, row along Y) holds four floats for the hull nearest to being around it:
	 * the bottom's height (FHullShape::BottomZ, the sheer past the deck edge), the sheer's height, the side margin
	 * (m inside the deck edge, negative outside; past the ends, the end section's) and the end margin (m inside the bow
	 * and the transom). The GPU samples it bilinearly; Sample does the same, so the tests hold what the shader sees.
	 */
	struct SAILINGPHYSICS_API FHullClipMap
	{
		static constexpr int Cols = 256;
		static constexpr int Rows = 128;

		struct FTexel
		{
			float Bottom = 0.f, Sheer = 0.f, Side = -1.f, End = -1.f;
		};

		double X0 = 0.0, Y0 = 0.0, SizeX = 1.0, SizeY = 1.0; // the grid's corner and size (m, body frame)
		double MainDepth = 0.0;                               // the canoe depth it was built for
		std::vector<FTexel> Texels;                           // Rows x Cols, row major

		/** Builds the map for these hulls at this canoe depth (FBoatModel::HullDepth). */
		void Build(const std::vector<FHullShape>& Hulls, double InMainDepth);
		bool IsBuilt() const { return !Texels.empty(); }
		/** Bilinear between texel centres, clamped at the edges (the GPU's TA_Clamp). */
		FTexel Sample(double X, double Y) const;
		/** The four floats per texel, RGBA, for the texture. */
		std::vector<float> Pixels() const;

		/**
		 * How far M_WaterV4 drops the water surface at a point of it in the body frame (m, along the world's vertical),
		 * mirroring its V4_WPO hull block: 1.1 times its immersion below the bottom plus 3 cm, faded to zero over the
		 * last 5 cm inside the skin (15 cm over the sheer), capped at MaxDrop. UpZ is the body's up axis' world Z (the
		 * drop is vertical, the immersion along the body's Z).
		 */
		double Drop(double X, double Y, double Z, double UpZ) const;
		/**
		 * The drop's cap (m): 2 m, or 1.5 times the canoe depth plus 0.3 m for a deeper hull (J-Class 14: Bluebonnet's
		 * 2.28 m canoe needs 2.54 m upright and 3.3 m at 40 deg of heel; under 2 m the cap left her hull half full).
		 * The game passes it to M_WaterV4 as HullClipH.w (the shader takes at least 2 m).
		 */
		double MaxDrop() const { return std::max(2.0, 1.5 * MainDepth + 0.3); }

		/**
		 * docs/frigate-teeth/ (the hull cut sized to the water mesh). The drop is taken at the water mesh's vertices, and
		 * the mesh follows the camera: 0.5 m squares within 32 m of it, then 1, 2 and 4 m squares. Watching a long ship from
		 * 50 m, her waterline lies on 1 and 2 m squares: a vertex just inside her skin drops under her bottom (1.7 m on the
		 * frigate), its neighbour just outside stays on the sea, and the triangle between them is a notch in the sea beside
		 * her, one a square: the teeth along her side. Fitted, a texel under her waterline that lies within one and a half
		 * squares of her waterline's outline keeps the sea's level (its bottom reads its sheer), so every vertex that drops has
		 * all its neighbours inside her too, and the slope between them is hidden in her hull. Only for a hull at least
		 * FitMinLength long (a decked ship: the sea left level inside her skin is under her decks), and under the finest
		 * squares only while the camera is off her (aboard, the map is what Build made, as it is for every smaller boat:
		 * open cockpits, cabins seen from the helm). The margins and the sheer are untouched, and so is every texel whose
		 * bottom is above the waterline (the waterline foam, the transom's churn and the dark band along her side read them).
		 */
		struct FMeshRing
		{
			double CenterX = 0.0, CenterY = 0.0; // the ring's centre from the boat's origin, in the world's horizontal plane (m)
			double HoleHalf = 0.0;               // half the width of the hole the finer rings fill (m; 0 for the finest)
			double Spacing = 0.5;                // its squares (m)
		};
		static constexpr int BlockTexels = 8;                 // the fit is decided per block of 8 x 8 texels
		static constexpr int BlockCols = Cols / BlockTexels;
		static constexpr int BlockRows = Rows / BlockTexels;
		static constexpr double FitMinLength = 20.0;
		/** How far inside her waterline's outline the sea keeps its level under squares of this size (m): none under the finest with the camera aboard. */
		static double FitMargin(double Spacing, double Finest, bool bAboard) { return Spacing > 1.01 * Finest || !bAboard ? 1.5 * Spacing : 0.0; }
		/** Whether a camera at this point of her frame (m) is aboard: over her plan (a metre round it), under 6 m over her sheer. */
		bool IsAboard(double X, double Y, double Z) const;
		/** Whether the fit applies to a boat with these hulls (one of them at least FitMinLength long). */
		static bool FitsMesh(const std::vector<FHullShape>& Hulls);
		/**
		 * The margin for each block (BlockRows x BlockCols, row major), from where the mesh's rings lie over her: Rings
		 * from the finest out, Ax and Ay her body axes' horizontal parts in the world. A block takes the coarsest ring that
		 * can put a vertex in it (outside that ring's hole, less one of its squares for the waves' sideways shift).
		 * GuardSquares takes each coarser ring to start that many of its squares further in: the roomy margins HoldMargins
		 * keeps a held set between.
		 */
		void FitBlocks(const std::vector<FMeshRing>& Rings, double AxX, double AxY, double AyX, double AyY, bool bAboard, std::vector<float>& OutMargin, double GuardSquares = 0.0) const;
		/** The guard HoldMargins' roomy set is made with: a ring's snap (two squares) and half a square for her own motion. */
		static constexpr double HoldGuardSquares = 2.5;
		/**
		 * Holds a set of block margins steady while the rings snap about her. A ring's edge jumps two of its squares
		 * with every snap of the camera, and she yaws and heels through it, so the margins as needed (Need: FitBlocks)
		 * change on most frames, and each change is a fitted copy of the map and a texture sent again (the PC, Dec 9:
		 * half a millisecond of game thread and as much of render thread). Held keeps a block's margin while it is no
		 * less than Need's and no more than Roomy's (FitBlocks with HoldGuardSquares), and takes Roomy's when it leaves
		 * that band, so it changes when a ring's edge has really moved on over her, not with each snap. True when Held
		 * changed. Never under Need: no notch is let back in.
		 */
		static bool HoldMargins(const std::vector<float>& Need, const std::vector<float>& Roomy, std::vector<float>& Held);
		/** A copy of the map with those margins applied. An empty or all-zero list returns the map as built. */
		FHullClipMap Fitted(const std::vector<float>& BlockMargin) const;
		/** Per texel: how far inside her waterline's outline it is (m; 0 outside her, and where her bottom is above the waterline), for Fitted. */
		std::vector<float> Inside;
	};

	/**
	 * docs/capsize-water/, docs/cabin-water-knockdown/: the hull clip comes off once the player's boat is past 60 deg of
	 * tilt (lying on her side the clip dug a trench in the sea beside her deck) and goes back on once she has been under
	 * 57 deg for 1.5 s. It had waited for 50 deg: after a 74 deg knockdown in a 45 kn gale she sailed on at 55 deg
	 * with the sea drawn through her hull, foam showing in the cabin through the companionway. Under 60 deg the clip is
	 * what an upright boat always has; the hold, not a wide band, keeps the edge from flickering (a
	 * gale rolling her 52-62 deg spends well under 1.5 s under 57 a roll, so the clip stays off rather than popping).
	 */
	struct SAILINGPHYSICS_API FHullClipOverSwitch
	{
		static constexpr double OffDeg = 60.0;
		static constexpr double OnDeg = 57.0;
		static constexpr double OnHoldSeconds = 1.5;
		bool bOff = false;
		double UnderSeconds = 0.0;
		/** One frame: her tilt (deg) and the frame's length (s). Returns true while the clip is off. */
		bool Update(double TiltDeg, double DeltaSeconds)
		{
			if (!bOff)
			{
				bOff = TiltDeg > OffDeg;
				UnderSeconds = 0.0;
				return bOff;
			}
			UnderSeconds = TiltDeg < OnDeg ? UnderSeconds + std::max(DeltaSeconds, 0.0) : 0.0;
			if (UnderSeconds >= OnHoldSeconds) { bOff = false; UnderSeconds = 0.0; }
			return bOff;
		}
		void Reset() { bOff = false; UnderSeconds = 0.0; }
	};
}
