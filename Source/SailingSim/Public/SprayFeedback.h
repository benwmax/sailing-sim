#pragma once

#include <array>
#include <cstdint>

namespace SailingSprayFeedback
{
	// Game thread only. A reset clears the GPU totals, but cannot cancel a copy
	// already enqueued. There is at most one such copy to drain.
	using FCounts = std::array<std::uint32_t, 6>;
	struct FTracker
	{
		FCounts Previous{};
		bool DiscardPending = false;

		void Reset(bool CopyInFlight)
		{
			Previous = {};
			DiscardPending = CopyInFlight;
		}

		bool Consume(const FCounts& Totals, bool Stale, FCounts& Delta)
		{
			const bool Skip = DiscardPending || Stale;
			DiscardPending = false;
			if (Skip) return false;
			// Unsigned subtraction also handles a wrap between samples.
			for (unsigned I = 0; I < Delta.size(); ++I) Delta[I] = Totals[I] - Previous[I];
			Previous = Totals;
			return true;
		}
	};
}
