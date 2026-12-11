#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

namespace Sailing
{
	/**
	 * Bow wave 4 (docs/bow-wave-4/, cloud work list item 14, Dec 2026): the per-boat specials of the bow-wave plan, the parts
	 * that need no new texture or material. Plain C++ so the tests run it:
	 *  - a foiler's struts (the Moth flying): where each strut cuts the sea (StrutCrossing), the thin sheet and rooster tail it
	 *    throws (StrutSprayFor) and the streak of white it leaves in the wake grid (StrutKickFor);
	 *  - the bow wave's peeling sheet (bow-wave plan phase 6): past hull speed the curl's lip overturns into a tongue that
	 *    hangs clear of the sea and tears into spray from its tip (BowPeelFor, PeelSection: UpdateBowWave's cross-section).
	 * The frigate's own solver limits and the white water between a multihull's hulls are FWakeGrid's (LimitsFor, TunnelFor).
	 */

	/** Where the line from Top to Foot (a strut, map frame, m) cuts the sea, given the sea's height under each end: false if
	 *  both ends are on the same side (a strut clear of the water, or wholly under it). */
	SAILINGPHYSICS_API bool StrutCrossing(const Vec3& Top, const Vec3& Foot, double SeaTop, double SeaFoot, Vec3& Out);

	/** A strut's spray at this speed through the water (m/s): quads a second of each kind for a pool of Dense x 1200, thrown up
	 *  at UpMin..UpMax m/s, carried forward with her at ForwardMin..ForwardMax of her speed (the rooster tail lags her: the
	 *  water climbs the strut's trailing edge and is left behind), out to either side at up to Side m/s, sized and living as
	 *  given. Nothing below 3 m/s (6 kn: a Moth takes off at about 7); full from 8 m/s. */
	struct FStrutSpray
	{
		double SheetsPerS = 0.0, DropsPerS = 0.0, MistPerS = 0.0;
		double UpMin = 0.0, UpMax = 0.0;
		double ForwardMin = 0.0, ForwardMax = 0.0;
		double Side = 0.0;
		double SizeMin = 0.03, SizeMax = 0.08;
		double LifeMin = 0.3, LifeMax = 0.8;
		double Total() const { return SheetsPerS + DropsPerS + MistPerS; }
	};
	SAILINGPHYSICS_API FStrutSpray StrutSprayFor(double Speed, double Dense);

	/** The strut's mark on the wake grid each frame it cuts the sea (FWakeGrid::FKick's fields): a thin push and a streak of
	 *  white, so a foiler flying leaves two narrow V wakes and white lines instead of nothing. bKick false below 2 m/s. */
	struct FStrutKick
	{
		bool bKick = false;
		double Radius = 0.08;
		double Down = 0.0;
		double Foam = 0.0;
	};
	SAILINGPHYSICS_API FStrutKick StrutKickFor(double Speed);

	/** How far the bow wave's lip has overturned (0..1): from a hull Froude number of 0.38 (past a keelboat's hull speed) to
	 *  full by 0.55, or with a slam's pulse (0..1, FBowCrash::SlamPulse) at up to 0.6 of it. */
	SAILINGPHYSICS_API double BowPeelFor(double HullFroude, double SlamPulse);

	/** The peeling sheet's cross-section past its shoulder. U (0..1) runs out across the sheet as UpdateBowWave's does; past
	 *  ShoulderU the sheet leaves the sea as a tongue of length L = min(1.5 ShoulderHeight, 0.45 Width) that rises a little
	 *  and then curls over outward and down (its direction turns from 35 deg up to 135 deg past horizontal: an overhang),
	 *  ending above the sea (at a quarter of the shoulder's height). OutReach and OutHeight are its distance out from her
	 *  side and height over the sea (m) at U; inside the shoulder they are the shoulder's. Peel 0 leaves the caller's sheet
	 *  (blend: Lerp(sheet, tongue, Peel)). */
	SAILINGPHYSICS_API void PeelSection(double U, double ShoulderU, double ShoulderReach, double ShoulderHeight, double Width,
		double& OutReach, double& OutHeight);
	static constexpr double kPeelStartDeg = 35.0;
	static constexpr double kPeelTurnDeg = 170.0;
}
