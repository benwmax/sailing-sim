#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

#include <vector>
#include <unordered_map>

namespace Sailing
{
	/**
	 * Far wake lanes (docs/far-wake/, vessel water V2): every vessel's track on the water at any distance, for minutes.
	 * The wake grid (FWakeGrid) draws the water each boat pushes around within about 48 m of the player; past it nothing
	 * showed where a ship or a boat had been. Real lanes (reference-targets.md C): as wide as her stern, widening to about
	 * one and a half beams at two lengths; white for the first length or so, then a paler, smoother lane of the local
	 * water; thin white lines along the edges; a ship's runs to the horizon for minutes, a small boat's for a minute.
	 *
	 * A wrap-around map of 4 m cells round the camera (Res cells a side). Each cell holds, from the track nearest to it:
	 * when the vessel passed (T, s, on the render clock), how far across her track it lies (U, m, signed, starboard +),
	 * her beam (m; 0 = empty) and her looks (Pack: floor = white share x 255, fraction = smoothing share). The values are
	 * written out to a margin past the widest the lane gets, and U and T change linearly across it, so the shader can
	 * interpolate a cell's neighbours and draw a lane narrower than a cell with smooth edges. A cell keeps the newest
	 * track, except that a lane's own width beats another track's margin. Stamped segment by segment as each vessel
	 * moves; only the cells that changed are uploaded (TakeDirty). The look (width by age, life, white, edges) is decided
	 * in the shader from those four numbers: Look() mirrors M_WaterV4's FAR_WAKE block.
	 */
	struct SAILINGPHYSICS_API FFarWakeCell
	{
		float T = 0.f;
		float U = 0.f;
		float Beam = 0.f;
		float Pack = 0.f;
	};

	/** One vessel's track this frame: her stern (map m), heading (rad from north toward east), beam (m), looks (0..1). */
	struct SAILINGPHYSICS_API FFarWakeSource
	{
		int Id = 0;
		double SternX = 0.0, SternY = 0.0;
		double Heading = 0.0;
		double Beam = 2.5;
		double Slick = 0.0;
		double White = 0.0;
	};

	/** A block of cells to upload, in the texture's own rows (map X) and columns (map Y). */
	struct SAILINGPHYSICS_API FFarWakeRect
	{
		int Row0 = 0, Col0 = 0, Rows = 0, Cols = 0;
	};

	class SAILINGPHYSICS_API FFarWakeMap
	{
	public:
		static constexpr int Res = 1024;
		static constexpr double CellM = 4.0;
		/** How far past a lane's widest the values are written (m): the shader's four taps never reach an empty cell. */
		static constexpr double MarginM = 10.0;

		FFarWakeMap();

		/** Moves the window to centre on (X, Y), in whole cells; the cells that now stand for new water are cleared. */
		void Recentre(double X, double Y);
		/** Stamps her track from where she was last stamped to now (a new or teleported vessel starts a track). */
		void Stamp(const FFarWakeSource& S, double T);
		/** Drops the tracks of vessels not stamped since the last call (their lanes stay on the water). */
		void EndFrame();
		/** Empties the whole map. */
		void Clear();

		/** The cells changed since the last call (whole map after Clear), split where they wrap. */
		void TakeDirty(std::vector<FFarWakeRect>& Out);

		const std::vector<FFarWakeCell>& GetCells() const { return Cells; }
		/** The window's centre (map m): the shader draws within SizeM / 2 of it. */
		double CentreX() const { return (Kx0 + Res / 2) * CellM; }
		double CentreY() const { return (Ky0 + Res / 2) * CellM; }
		static double SizeM() { return Res * CellM; }

		/** What the shader reads at (X, Y): its four nearest cells, weighted among the ones that hold a track (false: none). */
		bool Sample(double X, double Y, FFarWakeCell& Out) const;

		/**
		 * The lane's look from a sampled cell at time Now (M_WaterV4's FAR_WAKE, keep in step): Slick 0..1 (the wind's
		 * ripples smoothed: a paler lane), White 0..1 (foam). Aa: the pixel's footprint (m), the least edge softness.
		 */
		static void Look(const FFarWakeCell& C, double Now, double Aa, double& OutSlick, double& OutWhite);
		/** How long a lane of this beam lasts (s) and how long its white core (s). */
		static double LifeFor(double Beam);
		static double WhiteTimeFor(double Beam);

	private:
		struct FLast { double X = 0.0, Y = 0.0, T = 0.0; int Segments = 0; bool bSeen = false; };

		std::vector<FFarWakeCell> Cells;
		std::unordered_map<int, FLast> Last;
		long long Kx0 = 0, Ky0 = 0;        // the window's first cell (map cells)
		bool bPlaced = false;
		bool bAllDirty = true;
		// Dirty cells as a set of rects in map cells (merged per stamp), and whole rows and columns from recentring.
		std::vector<long long> DirtyRows, DirtyCols;
		struct FCellRect { long long X0, Y0, X1, Y1; };
		std::vector<FCellRect> DirtyRects;

		static int Wrap(long long K) { const long long M = K % Res; return int(M < 0 ? M + Res : M); }
		FFarWakeCell& At(long long Kx, long long Ky) { return Cells[size_t(Wrap(Kx)) * Res + Wrap(Ky)]; }
		const FFarWakeCell& At(long long Kx, long long Ky) const { return Cells[size_t(Wrap(Kx)) * Res + Wrap(Ky)]; }
		bool InWindow(long long Kx, long long Ky) const { return Kx >= Kx0 && Kx < Kx0 + Res && Ky >= Ky0 && Ky < Ky0 + Res; }
		void Segment(double X0, double Y0, double T0, double X1, double Y1, double T1, const FFarWakeSource& S);
		void ClearRow(long long Kx);
		void ClearCol(long long Ky);
	};
}
