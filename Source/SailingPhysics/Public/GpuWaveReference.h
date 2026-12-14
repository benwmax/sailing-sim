#pragma once

#include "SailingPhysicsApi.h"
#include <vector>

namespace Sailing
{
	/**
	 * docs/gpu-water/: the GPU short waves (SailingWaveFFT.usf) pass by pass on the CPU, in float, through the shader's own
	 * arithmetic (Shaders/Private/SailingWaveFFTCommon.ush, read as C++ through HlslShim.h). What the tests hold against
	 * FWaveDetail::Evaluate (the CPU water), so a change to the shared text is checked without a GPU. The passes, as the
	 * compute shaders run them: modes to four packed spectra, a 1D transform along every row then every column (bit
	 * reversal, radix-2 butterflies in place), unpacking, then for the chop the whitecap Jacobian (box blur, central
	 * differences) and the fold table, and a mip chain of box averages.
	 */
	struct SAILINGPHYSICS_API FGpuWaveReference
	{
		/** One cascade's fields, row = x (north) index, column = y (east): as FWaveDetail::FGrid. */
		struct FGrid
		{
			int N = 0;
			std::vector<float> H, Dx, Dy, Sx, Sy, J, JCap;
		};

		/** Evaluates a cascade from its packed modes (FWaveDetail::PackModes) at LocalT seconds after the packing's base. */
		static void Evaluate(const std::vector<float>& Packed, int N, float LocalT, float Scale, float Choppiness, FGrid& Out);
		/** The fractional box radius the whitecap blur uses on a cascade (FWaveDetail::Evaluate): whole texels and the end taps'
		 *  weight, for a blur of BlurMeters on N texels over Tile metres. */
		static void BlurRadius(double BlurMeters, double Tile, int N, int& OutWhole, float& OutEdge);
		/** W8: the whitecap Jacobian (JCap) of the chop: its displacement blurred over the radius, by central differences. */
		static void CapJacobian(FGrid& Grid, double Tile, int RadiusWhole, float RadiusEdge);
		/** The long chop's whitecap Jacobian is its exact one. */
		static void CapJacobianExact(FGrid& Grid) { Grid.JCap = Grid.J; }
		/** W8: the fold table (DetailC), RGBA per texel: the chop's JCap times the long chop's sampled at the texel's place
		 *  (none when Long is null), against First + k Step with a ramp of Ramp. */
		static void FoldTable(const FGrid& Chop, double ChopTile, const FGrid* Long, double LongTile, double CosR, double SinR,
			float First, float Step, float Ramp, std::vector<float>& OutRGBA);
		/** The mip chain of an RGBA level (box averages, down to 1x1). Out[0] is a copy of Level0. */
		static void MipChain(const std::vector<float>& Level0, int N, std::vector<std::vector<float>>& Out);
		/** A 2D transform of four complex grids in place (re, im interleaved), rows then columns, Sign +1 inverse sense. */
		static void Fft2(std::vector<float>& ReIm, int N, float Sign);
	};
}
