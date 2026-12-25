#pragma once

// The classic rope lay's drape (AI boats, ghosts, -SailingClassicRopes; BoatModelVisuals.cpp's BridgeSupports): plain C++,
// so SailingSim.Visual.SheetClearanceClassic's unit cases and the standalone tools can hold it.

namespace Sailing
{
	/**
	 * A rope under tension bridges the things it rests on. Lift[0..N] is how far each ring must rise to be clear (0 where
	 * it is already clear). A single lifted ring made a spike in the rope; instead the lift follows the upper convex hull of
	 * the needs between contacts, which keeps the free parabola's curve between them. It only raises rings, keeps both
	 * ends (Lift[0], Lift[N]) where they are, and a second pass changes nothing.
	 * (Ported from codex/sheet-hull-clearance 01036d175; docs/sheet-clearance.)
	 */
	inline void BridgeLift(float* Lift, int N)
	{
		if (N < 2) return;
		constexpr int kMaxRings = 256;
		int Support[kMaxRings + 1];
		if (N > kMaxRings) N = kMaxRings;
		int Count = 0;
		for (int I = 0; I <= N; ++I)
		{
			while (Count >= 2)
			{
				const int A = Support[Count - 2];
				const int B = Support[Count - 1];
				if ((Lift[B] - Lift[A]) * float(I - B) > (Lift[I] - Lift[B]) * float(B - A)) break;
				--Count;
			}
			Support[Count++] = I;
		}
		for (int K = 1; K < Count; ++K)
		{
			const int A = Support[K - 1];
			const int B = Support[K];
			for (int I = A + 1; I < B; ++I) Lift[I] = Lift[A] + (Lift[B] - Lift[A]) * float(I - A) / float(B - A);
		}
	}
}
