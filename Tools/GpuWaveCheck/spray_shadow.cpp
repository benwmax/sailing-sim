// Standalone regression checks. Uses the game's shader arithmetic via the same
// shim as GpuSprayReference.cpp, without loading Unreal or issuing GPU commands.
#include "SprayFeedback.h"
#include "StormSunShadows.h"
#include "HlslShim.h"
#include <cassert>
#include <cstdio>

namespace SailingHlsl
{
#define SP_FUNC inline
#include "SailingSprayCommon.ush"
#undef SP_FUNC
}

static void CheckSpray()
{
	using namespace SailingHlsl;
	for (unsigned Mask = 0; Mask < 32; ++Mask)
	{
		for (unsigned Kind = 0; Kind < 4; ++Kind)
		{
			assert(SP_Shown(Kind, 25.f, Mask) == bool(Mask & (1u << Kind)));
			assert(SP_Shown(Kind, 25.01f, Mask) == bool(Mask & (Kind == 0 ? 16u : 1u << Kind)));
		}
	}
	assert(SP_AtLens(0, 0.59f, float3(1.99f, 0, 0)));
	assert(!SP_AtLens(0, 0.61f, float3()));
	assert(!SP_AtLens(0, 0, float3(0, 2, 0)));
	assert(!SP_AtLens(2, 0, float3()));
	assert(!SP_CheckHull(0, 0.14f, false));
	assert(SP_CheckHull(0, 0.16f, true));
	assert(!SP_CheckHull(1, 0.16f, true));
	assert(SP_CheckHull(1, 0.16f, false));
	assert(!SP_OnGrid(float2(), 0) && !SP_OnGrid(float2(), 1));
	assert(SP_OnGrid(float2(47, 47), 48) && SP_OnGrid(float2(0, 0), 48));
	assert(!SP_OnGrid(float2(47.01f, 0), 48) && !SP_OnGrid(float2(0, -0.1f), 48));
	// Sloping plane with speed varying along both grid axes.
	for (int I = 0; I <= 20; ++I)
	for (int J = 0; J <= 20; ++J)
	for (float Age : {-0.05f, 0.f, 0.2f})
	{
		const float X = I / 20.f, Y = J / 20.f;
		const float H = SP_SeaHeight({1, 1}, {3, -1}, {4, 2}, {6, 0}, {X, Y}, Age);
		assert(std::abs(H - (1 + 2 * X + 3 * Y + Age * (1 - 2 * X + Y))) < 2e-6f);
	}
}

static void CheckFeedback()
{
	using namespace SailingSprayFeedback;
	FTracker T;
	FCounts Delta{};
	T.Reset(false);
	assert(T.Consume({8, 2, 3, 4, 5, 6}, false, Delta));
	assert(Delta[0] == 8 && Delta[1] == 2 && Delta[5] == 6);
	assert(!T.Consume({}, true, Delta));
	assert(T.Consume({11, 2, 12, 4, 5, 6}, false, Delta));
	assert(Delta[0] == 3 && Delta[1] == 0 && Delta[2] == 9);
	T.Reset(true);
	assert(!T.Consume({98, 42}, false, Delta));
	assert(T.Consume({2, 1}, false, Delta) && Delta[0] == 2 && Delta[1] == 1);
	T.Reset(true);
	assert(!T.Consume({}, true, Delta));
	assert(T.Consume({UINT32_MAX, 7}, false, Delta));
	assert(T.Consume({2, 8}, false, Delta) && Delta[0] == 3 && Delta[1] == 1);
}

static void CheckShadow(int Fps)
{
	using namespace SailingSunShadows;
	FRule Rule;
	float Applied = 1.f, LastFade = 0.f;
	int Off = 0, On = 0;
	for (int Frame = 0; Frame <= Fps * 15; ++Frame)
	{
		const double T = double(Frame) / Fps;
		const float Direct = float(std::clamp(1.0 - T / 4.0, 0.0, 1.0));
		const float Want = T >= 11.0 ? 1.f : Direct;
		const auto Change = Rule.Update(T, Applied, Want);
		if (Change != EChange::TurnedOn) NextDiffuse(Applied, Want, true, Applied);
		const float Fade = WaterFade(Rule, T, Want, 30.0);
		assert(Fade >= 0.f && Fade <= 1.f);
		assert(std::abs(Fade - LastFade) < 2.f / Fps);
		assert(WaterFade(Rule, T, Want, 2.0) == 0.f);
		if (Change != EChange::None) assert(Fade == 1.f && Applied == 0.f);
		if (Change == EChange::TurnedOff) ++Off;
		if (Change == EChange::TurnedOn) ++On;
		if (!Rule.bOn) assert(Fade == 1.f);
		LastFade = Fade;
	}
	assert(Off == 1 && On == 1 && LastFade == 0.f);
}

int main()
{
	CheckSpray();
	CheckFeedback();
	for (int Fps : {24, 30, 60, 120}) CheckShadow(Fps);
	std::puts("PASS spray shader arithmetic, readback lifecycle and storm water fade");
}
