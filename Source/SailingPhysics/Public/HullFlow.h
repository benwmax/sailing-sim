#pragma once

#include <algorithm>
#include <cmath>

namespace Sailing
{
	/**
	 * docs/gpu-water/ part 3 (hull flow, V5 of the water plan; bow wave plan phases 4 and 5): the numbers shared by the game
	 * (AWaterSurface's fine hull grid and dense water patch), M_WaterV4 (make_materials.py's HULL_FLOW, which mirrors
	 * FineWeight, RingDrop and BubblesFromSlick) and the checks (GpuWaveChecks::Wake*). Plain, so the standalone checks
	 * use it too.
	 *
	 * The fine grid is a second wake grid (the same GPU solver) a few centimetres a cell, riding with the player's boat
	 * and re-centred every few cells, so it holds her stem's short waves and the cushion, split and bubbles the main grid's
	 * 25 cm cells can't. The water draws it instead of the main grid inside its rect, blended to the main grid over a
	 * metre inside its sponge. The patch is a dense square of water mesh over the same place, so the vertices can show
	 * that detail; under it the camera's rings drop out of the way (RingDrop).
	 */
	namespace HullFlow
	{
		/** Cells of the fine grid (a power of two, the transform's) on High and Ultra; none on Medium. */
		constexpr int kFineCellsHigh = 256;
		constexpr int kFineCellsUltra = 512;
		/** The finest cell (m) on each: 15.4 m and 20.5 m of water around a J/22. */
		constexpr float kFineBaseHigh = 0.06f;
		constexpr float kFineBaseUltra = 0.04f;
		/** Water kept round her ends (m): the stern's quarter wave and the cushion ahead, past the sponge and the blend. */
		constexpr float kFineMarginM = 4.f;
		/** The fine grid follows her to within this share of its size (a few cells: she never nears its edge). */
		constexpr float kFineFollowShare = 0.02f;
		/** Past this share of the main grid's cell, or past kFineMaxCellM, the fine grid adds nothing worth its cost (the
		 *  default path excludes the frigate). ShipWorthIt checks the optional denser ship mesh separately. */
		constexpr float kFineMaxShareOfMain = 0.5f;
		constexpr float kFineMaxCellM = 0.12f;
		/** The blend from the main grid to the fine one starts this far inside the fine grid's sponge and takes kFineBlendM. */
		constexpr float kFineInsetM = 0.25f;
		constexpr float kFineBlendM = 1.0f;
		/** The patch: at most this many quads a side (the mesh is built once a boat) and the finest spacing (m). */
		constexpr int kPatchQuadsHigh = 96;
		constexpr int kPatchQuadsUltra = 192;
		constexpr float kPatchSpacingHigh = 0.15f;
		constexpr float kPatchSpacingUltra = 0.10f;
		/** The patch keeps this far (m) inside the blend's start, so its edge meets the rings where the fine grid hardly shows. */
		constexpr float kPatchInsetM = 0.25f;
		/** How far the rings drop under the patch (m): below any trough the fine grid draws. */
		constexpr float kRingDropM = 3.f;
		/** The main grid's bubbles, from its slick: the stirred lane's freshest part (the square of a 12 s decay: 6 s), at
		 *  this strength. The fine grid keeps its own (SW_WakeBubbles). */
		constexpr float kSlickBubbles = 0.6f;
		/** Waterline foam for the other boats within the grid: the nearest kLapBoats, white by speed. */
		constexpr int kLapBoats = 4;
		constexpr int kSponge = 8;   // SW_WAKE_SPONGE

		/** The fine grid's cell (m) for a hull this long (her overall length, m): the tier's base, or coarser so the grid
		 *  holds her and kFineMarginM round her, rounded up to whole millimetres (the same cell every frame). */
		inline float FineCellFor(int N, float BaseCell, float HullLength)
		{
			if (N <= 0) return BaseCell;
			const float Wanted = std::ceil(1000.f * (std::max(HullLength, 0.f) + 2.f * kFineMarginM) / float(N)) / 1000.f;
			return std::max(BaseCell, Wanted);
		}
		/** Whether a fine grid of this cell is worth running beside a main grid of MainCell. */
		inline bool FineWorthIt(float FineCell, float MainCell)
		{
			return FineCell > 0.f && FineCell <= kFineMaxCellM && FineCell <= kFineMaxShareOfMain * MainCell;
		}
		// Long decked hulls use the existing FFT sizes. Reserve room for a 3 m
		// transition, the sponge, follow lag and one metre of undisturbed detail
		// outside the swept plan. Radius is measured from the simulation origin,
		// so a turn or an asymmetric overhang never changes the lattice.
		constexpr float kShipBlendM = 3.f;
		constexpr int kShipQuadsHigh = 256;
		constexpr int kShipQuadsUltra = 384;
		inline float ShipRadius(double Bow, double Stern, double CentreY, double HalfBeam)
		{
			return float(std::hypot(std::max(std::abs(Bow), std::abs(Stern)), std::abs(CentreY) + HalfBeam));
		}
		inline float ShipCellFor(int N, float Radius)
		{
			const float Available = (0.5f - kFineFollowShare) * N - kSponge;
			if (!(Radius > 0.f && Available > 0.f)) return 0.f;
			return std::ceil(1000.f * (Radius + kFineInsetM + kShipBlendM + 1.f) / Available) / 1000.f;
		}
		inline bool ShipWorthIt(float Cell, float MainCell)
		{
			return Cell > 0.f && Cell <= 0.32f && Cell <= kFineMaxShareOfMain * MainCell;
		}
		inline float ShipWeight(float EdgeM, float Cell)
		{
			const float X = std::clamp((EdgeM - kSponge * Cell - kFineInsetM) / kShipBlendM, 0.f, 1.f);
			return X * X * (3.f - 2.f * X);
		}
		/** The fine grid's share of the drawn wake (0..1) at a point EdgeM metres inside its rect (the nearest edge). */
		inline float FineWeight(float EdgeM, float FineCell)
		{
			const float T = (EdgeM - float(kSponge) * FineCell - kFineInsetM) / kFineBlendM;
			return std::min(std::max(T, 0.f), 1.f);
		}
		/** The side (m) the patch may cover on a fine grid of N cells of FineCell: the grid's less its sponge, the blend's inset
		 *  and kPatchInsetM each side. */
		inline float PatchRoom(int N, float FineCell)
		{
			return float(N) * FineCell - 2.f * (float(kSponge) * FineCell + kFineInsetM + kPatchInsetM);
		}
		/** The patch's spacing (m): the room over MaxQuads, never finer than BaseSpacing. */
		inline float PatchSpacingFor(int N, float FineCell, int MaxQuads, float BaseSpacing)
		{
			return std::max(BaseSpacing, PatchRoom(N, FineCell) / float(std::max(MaxQuads, 1)));
		}
		/** Its quads a side at that spacing (even, at most MaxQuads): as many as fit in the room. */
		inline int PatchQuadsFor(int N, float FineCell, int MaxQuads, float BaseSpacing)
		{
			const float Spacing = PatchSpacingFor(N, FineCell, MaxQuads, BaseSpacing);
			const int Fit = 2 * int(std::floor(0.5f * PatchRoom(N, FineCell) / Spacing + 1e-4f));
			return std::max(2, std::min(MaxQuads, Fit));
		}
		/** A ring's drop (m, down) at a vertex EdgeM metres inside the patch (negative outside), for a ring of Spacing m: none
		 *  within a ring cell of the patch's edge (so the ring's triangles that slope down lie under the patch), the whole
		 *  kRingDropM a cell further in. A ring as coarse as a quarter of the patch (seen from far off) keeps its place. */
		inline float RingDrop(float EdgeM, float Spacing, float PatchSide)
		{
			if (Spacing <= 0.f || 4.f * Spacing > PatchSide) return 0.f;
			const float T = (EdgeM - Spacing) / Spacing;
			return kRingDropM * std::min(std::max(T, 0.f), 1.f);
		}
		/** The main grid's bubbles from its slick (0..1). */
		inline float BubblesFromSlick(float Slick)
		{
			const float S = std::min(std::max(Slick, 0.f), 1.f);
			return kSlickBubbles * S * S;
		}
		/** The waterline foam (0..1) another boat lays beside her: a little lapping at rest, white at speed. */
		inline float LapFor(float Speed)
		{
			return 0.3f + 0.45f * std::min(std::fabs(Speed) / 3.f, 1.f);
		}
	}
}
