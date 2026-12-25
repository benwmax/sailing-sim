#pragma once

#include "SailingPhysicsApi.h"
#include <string>
#include <vector>

namespace Sailing
{
	/**
	 * docs/rope-lay/: the rope lay's checks (RopeLay.h), shared by the automation tests (SailingSim.Visual.RopeLay.*) and the
	 * standalone tool (scripts/rope-check.sh). They lay a jib sheet over a model cabin trunk (the plan's figure: a 3.3 m lazy
	 * sheet from a high clew over a trunk 70 cm tall onto the side deck), a free line, a sheet round a block and onto a
	 * winch, and say what they measured.
	 */
	struct FRopeLayCheck
	{
		std::string Name;
		bool bPass = false;
		std::vector<std::string> Lines;
	};

	namespace RopeLayChecks
	{
		/** A line that touches nothing is today's free curve exactly (rings on the parabola within 0.1 mm) and its drawn
		 *  length is the line's (chord x (1 + slack)) within 2%. */
		SAILINGPHYSICS_API FRopeLayCheck FreeLine();
		/** The lazy sheet over the trunk: no ring or span inside it (its centre past a third of its radius under the surface), every ring over the roof resting on it (within
		 *  1 cm, not floating), no step between neighbouring rings steeper than 1.5 to 1, no bend tighter than two diameters
		 *  between its ends, rings packed at the roof's edges (under 60% of the mean spacing). */
		SAILINGPHYSICS_API FRopeLayCheck DrapeOverTrunk();
		/** The clew moved a millimetre at a time over 3 cm: the drawn rope never jumps (each new ring within 3 mm of the last
		 *  frame's rope), where today's 2 cm lift steps flicked. */
		SAILINGPHYSICS_API FRopeLayCheck NoShimmer();
		/** The same inputs give the same rings to the bit. */
		SAILINGPHYSICS_API FRopeLayCheck Deterministic();
		/** A sheet round a lead block bends on a curve (no vertex turns more than a third of the whole turn) and meets the
		 *  block's neighbours on their tangents. */
		SAILINGPHYSICS_API FRopeLayCheck BlockTangent();
		/** On a winch: in on the drum's tangent (1 deg) from either side of the boat, three turns clockwise seen from above,
		 *  on the drum's radius, rising. */
		SAILINGPHYSICS_API FRopeLayCheck WinchTurns();

		/** 2,592 lays round the trunk (clews and leads all about it, taut to lazy): every ring finite, no ring or span's centre
		 *  inside the trunk past a third of the rope's radius (the shortest way out). */
		SAILINGPHYSICS_API FRopeLayCheck ManyCases();

		/** About 2,500 lays of a sheet under and over a sailor sitting on it (back leaning and hiking over it, shoulders,
		 *  head, arms to the knees): the rope's centre never more than its radius and a bend's dip into the body. */
		SAILINGPHYSICS_API FRopeLayCheck OverASailor();
		/** 432 lays of a mainsheet across a lifeline's two wires (the Mac's RigClearance: a Catalina 22's through one): no point
		 *  of the rope in one, looked at every millimetre. */
		SAILINGPHYSICS_API FRopeLayCheck OverALifeline();
		/** Phase 2: the baked knots (RopeKnots.h): no part through another, rings close enough for their bends, the live rope
		 *  joining on the knot's tangent, a bowline's loop round the clew, the same points every time. */
		SAILINGPHYSICS_API FRopeLayCheck Knots();

		// Rope physics phase A (docs/rope-sim/, RopeSim.h): the loose rope's solver.
		/** 3.3 m of rope hung between two points 3 m apart sags as its catenary does (2%) and keeps its length (1%). */
		SAILINGPHYSICS_API FRopeLayCheck SimHang();
		/** A 2 m rope hung by one end swings at a hanging chain's period (2 pi / (1.2024 sqrt(g / L)), within 5%). */
		SAILINGPHYSICS_API FRopeLayCheck SimSwing();
		/** A 4 m tail whipped by its end and a 4 m sheet shaken by one end stay within 1% of their length. */
		SAILINGPHYSICS_API FRopeLayCheck SimLength();
		/** A rope draped over a round spar lies on it (every point over the top within 2 mm of the surface, none in it). */
		SAILINGPHYSICS_API FRopeLayCheck SimOverCurve();
		SAILINGPHYSICS_API FRopeLayCheck SimHeldStaysOut();
		/** The lazy sheet over the trunk with its clew flogging in a rolling boat: its centreline never more than half its
		 *  radius into the trunk or the deck, and never laid again by the fail-safe. */
		SAILINGPHYSICS_API FRopeLayCheck SimStaysOut();
		/** Held at 1 a sheet is the lay (2 mm); eased to loose and taken up again over half a second, no point jumps. */
		SAILINGPHYSICS_API FRopeLayCheck SimTightSteady();
		/** A 1.5 m tail dropped on the side deck is asleep inside 3 s and does not move again; a rope hanging still between
		 *  two points (long segments and short, nearly tight to deep) goes to sleep too. */
		SAILINGPHYSICS_API FRopeLayCheck SimComesToRest();
		/** A metre trimmed at the cleat: the sheet a metre shorter, the tail a metre longer, the braid a metre through the
		 *  cleat; through a lead block the rope a moving clew needs comes from the other side, the total unchanged, and
		 *  slack rope flogged on one side of a block does not creep through it. */
		SAILINGPHYSICS_API FRopeLayCheck SimTrim();
		/** Two seconds of a sheet and tail at 30, 45 and 60 frames a second end within 2 cm of the same rope at 120. */
		SAILINGPHYSICS_API FRopeLayCheck SimFrameRates();
		/** A held clock changes nothing to the bit, a reset and a 2 s hitch do not throw the rope, a point that is not a
		 *  number lays it again once, a sleeping rope wakes when a fitting moves. */
		SAILINGPHYSICS_API FRopeLayCheck SimFailSafe();
		/** Eight 4 m ropes over the trunk: the time a point a step (printed, not a pass mark) and still out of the boat. */
		SAILINGPHYSICS_API FRopeLayCheck SimCost();

		// Rope physics in the game (docs/rope-sim/, RopeLoose.h): the layer between the solver and a boat's drawn ropes.
		/** A hanging rope hauled 25 cm and eased 40 through its far fitting: its ledger exact, its length kept (1%). */
		SAILINGPHYSICS_API FRopeLayCheck SimEndFeed();
		/** The model boat baked from "is this point in the boat": the height itself over open deck and roof (1 mm), never
		 *  letting a rope's centre into the boat, never solid more than two cells past it. */
		SAILINGPHYSICS_API FRopeLayCheck SimField();
		/** Both jib sheets through a tack as the game hands them over (lays and slacks changing places): no drawn rope
		 *  jumps, none goes into the boat or the mast, the sheet let go falls slack and goes round the front of the mast,
		 *  the new working sheet is hauled tight and is the lay again, no fail-safe fires, all comes to rest. */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseTack();
		/** A sheet left the wrong side of the mast from its lay (the lay changed its way) is laid again at once. */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseCaught();
		/** A lazy sheet laid across behind the mast is wound round it by a tack and laid again; laid in front of the mast
		 *  (RopeSim::LazySheetFront, as the game lays a loose one) the same tack lays nothing again. */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseFront();
		/** A boat put down, her jib's clew out to its side behind the mast: with FLooseSettings::SettleSeconds the lazy
		 *  sheet goes straight back to its lay and nothing is laid again later; a tack sailed later is not touched. */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseSettle();
		/** Tight, short and under-cover pieces are the lay; the point budget holds; a piece not handed over is forgotten;
		 *  a held clock and a second run give the same ropes to the bit. */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseRules();
		/** Ten pieces at 45 frames a second: the time a frame (printed, not a pass mark). */
		SAILINGPHYSICS_API FRopeLayCheck SimLooseCost();

		SAILINGPHYSICS_API std::vector<FRopeLayCheck> All();
	}
}
