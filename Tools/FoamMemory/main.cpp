// Foam memory offline harness (docs/foam-memory/): runs Sailing::FFoamMemory on the game's own chop (FWaveDetail's two
// chop cascades, the whitecap threshold solved for Monahan's open-water cover as AWaterSurface does) with no Unreal, and
// writes the layer's two channels for Tools/FoamMemory/preview.py.
//
// Build and run from the repo root (clang or g++):
//   SRC=Source/SailingPhysics; clang++ -std=c++17 -O2 -I$SRC/Public $(ls $SRC/Private/*.cpp | grep -v SailingPhysicsModule.cpp) \
//     Tools/FoamMemory/main.cpp -o Artifacts/foam-memory
//   Artifacts/foam-memory <knots> [cells 384] [seconds 150] [out dir Artifacts/foam-memory-out] [step Hz 10]
// It prints the caps' cover (target and measured), the layer's mean foam against FFoamMemory::TargetCover, the mean
// freshness, the feed's correction and the step's time on one core; and writes <out>/mem-<kn>.f32 (cells^2 floats of foam,
// then cells^2 of freshness, row = north).
// Differences from the game: the long trains' fold (an 8 m lattice in AWaterSurface::UpdateFoamMemory) is left out, the
// chop is sampled bilinearly (the game: nearest texel), one core (the game: rows on the task graph), no wakes.

#include "FoamMemory.h"
#include "WaveDetail.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace Sailing;

int main(int argc, char** argv)
{
	const double Kn = argc > 1 ? std::atof(argv[1]) : 35.0;
	const int N = argc > 2 ? std::atoi(argv[2]) : 384;
	const double Seconds = argc > 3 ? std::atof(argv[3]) : 150.0;
	const std::string Out = argc > 4 ? argv[4] : "Artifacts/foam-memory-out";
	const double StepS = 1.0 / (argc > 5 ? std::max(std::atof(argv[5]), 1.0) : 1.0 / FFoamMemory::kStepSeconds);
	const double U = Kn * 0.514444;
	// The open sea (a 200 km fetch), wind toward the north.
	FWaveDetail Detail;
	FWaveDetailParams Params;
	Params.WindMs = U;
	Params.TravelDirRad = 0.0;
	Params.FetchMeters = 200000.0;
	Detail.Configure(Params, { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
	const FWaveDetail::FCascadeSpec LongSpec = FWaveDetail::LongChopCascade();
	const double CapTarget = 3.84e-6 * std::pow(U, 3.41);   // Monahan, open water (AWaterSurface's CapTarget, body share 1)
	FFoamMemory Memory;
	Memory.Init(N);
	FFoamMemoryParams P;
	P.WindMs = U;
	P.DownwindX = 1.0;
	P.DownwindY = 0.0;
	P.DriftX = 0.035 * U;
	P.CapTarget = CapTarget;
	FWaveDetail::FGrid Chop, LongChop;
	double Threshold = 0.5;
	auto Jt = [&](double X, double Y)
	{
		double GX, GY;
		FWaveDetail::ToGrid(LongSpec, X, Y, GX, GY);
		return FWaveDetail::SampleCapJ(Chop, X, Y) * FWaveDetail::SampleCapJ(LongChop, GX, GY);
	};
	auto Caps = [&](double X, double Y) { return float(std::min(std::max((Threshold - Jt(X, Y)) / 0.05 + 0.5, 0.0), 1.0)); };
	double StepMs = 0.0;
	int Steps = 0;
	for (double T = 0.0; T < Seconds; T += StepS, ++Steps)
	{
		Detail.Evaluate(0, T, Chop);
		Detail.Evaluate(1, T, LongChop);
		if (Steps % std::max(int(std::lround(1.0 / StepS)), 1) == 0)
		{
			std::vector<float> Samples;
			for (int I = 0; I < 4096; ++I) Samples.push_back(float(Jt(I * 1.37, (I * 7919 % 4096) * 0.91)));
			double Slope = 0.0;
			FWaveDetail::CapThreshold(Samples, CapTarget, Threshold, Slope);
		}
		const auto T0 = std::chrono::steady_clock::now();
		Memory.Step(StepS, 0.0, 0.0, P, Caps);
		StepMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	}
	double Cover = 0.0;
	for (int I = 0; I < 20000; ++I) Cover += Caps(I * 0.731, (I * 104729 % 20000) * 0.613);
	std::printf("%.0f kn, %d cells: caps %.4f (target %.4f) | foam %.3f (target %.3f) | fresh %.3f | correction %.2f | step %.1f ms\n",
		Kn, N, Cover / 20000.0, CapTarget, Memory.MeanFoam(), FFoamMemory::TargetCover(Kn, CapTarget), Memory.MeanFresh(),
		Memory.GainCorrection(), StepMs / Steps);
	const std::string Path = Out + "/mem-" + std::to_string(int(std::lround(Kn))) + ".f32";
	if (FILE* F = std::fopen(Path.c_str(), "wb"))
	{
		std::fwrite(Memory.Foam().data(), sizeof(float), Memory.Foam().size(), F);
		std::fwrite(Memory.Fresh().data(), sizeof(float), Memory.Fresh().size(), F);
		std::fclose(F);
	}
	else
	{
		std::printf("Could not write %s (make the folder first)\n", Path.c_str());
		return 1;
	}
	return 0;
}
