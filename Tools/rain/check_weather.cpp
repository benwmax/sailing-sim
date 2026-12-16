// Standalone check of the render fit against the actual storm and squall profiles.
#include "RainLine.h"
#include "Storm.h"
#include "WaterspoutLook.h"
#include <cassert>
#include <cstdio>

int main()
{
	using namespace Sailing;
	using namespace SailingRainLine;
	const FSquallLine Squall;
	for (bool IsSquall : {false, true})
	{
		const double Edge = IsSquall ? Squall.LeadM : FStormRain::LeadingEdge(0.0);
		const double Width = IsSquall ? Squall.EdgeWidthM : FStormRain::EdgeWidthM;
		auto Rain = [&](double S)
		{
			return FStormRain::Amount(IsSquall ? Squall.RateAt(S) : FStormRain::RateAt(S, 0.0, 0.0));
		};
		double Error = 0.0;
		for (int Offset = -1000; Offset <= 1000; Offset += 7)
		{
			const double Camera = Edge + Offset;
			const FLine L = FitRainLine(Rain, Camera, 3000.0);
			assert(L.bOn && L.RainA > L.RainB);
			assert(std::abs(L.EdgeS - Edge) < Width * 0.5);
			assert(Amount(L, Edge + Width, 1.0) < 0.01);
			assert(Amount(L, Edge - Width, 0.0) > 0.1);
			Error = std::max(Error, std::abs(Amount(L, Camera, 0.0) - Rain(Camera)));
		}
		std::printf("%s maximum camera error %.4f\n", IsSquall ? "squall" : "storm", Error);
		assert(Error < (IsSquall ? 0.055 : 0.09));
	}
	assert(!FitRainLine([](double){ return 0.5; }, 0.0, 3000.0).bOn);
	const FWaterspout Spout;
	FWaterspoutLook Look;
	Look.BelowKeepMature = Look.BelowMelt = 1.0;
	const double Mature = 0.45 * Spout.LifeSeconds;
	assert(SpoutLook::BelowWeight(Look, 0.0) == 0.0);
	assert(SpoutLook::BelowWeight(Look, 40.0) == 1.0);
	assert(SpoutLook::OpacityAt(Spout, Look, 0.999, Mature, 1.0) < 0.01);
	assert(SpoutLook::OpacityAt(Spout, Look, 0.5, Mature, 1.0) > 0.99);
	assert(SpoutLook::OpacityAt(Spout, Look, 0.999, Mature, 0.0) > 0.29);
	std::puts("Weather geometry passed");
}
