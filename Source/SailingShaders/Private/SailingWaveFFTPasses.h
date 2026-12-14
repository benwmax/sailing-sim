#pragma once

#include "RenderGraphFwd.h"

class FGlobalShaderMap;

namespace SailingWaveFFT
{
	/** A 2D transform in place of Fields N x N complex grids one after the other (float2), rows then columns: FftCS's two
	 *  dispatches. Sign +1 is the inverse sense; unnormalized. Shared by the short waves and the wake (SailingWake.cpp). */
	void AddFft2(FRDGBuilder& GraphBuilder, FGlobalShaderMap* ShaderMap, FRDGBufferRef Lines, int32 N, int32 Fields, float Sign);
}
