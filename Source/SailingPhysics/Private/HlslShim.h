#pragma once

// docs/gpu-water/: just enough of HLSL for C++ to read the shared shader text (Shaders/Private/*Common.ush) as it is, so the
// tests run the GPU's own arithmetic on the CPU. Include it, then the .ush, inside a namespace of the caller's own.
// Float throughout, as the GPU computes.

#include <cmath>
#include <cstdint>

namespace SailingHlsl
{
	using uint = unsigned int;

	struct float2
	{
		float x = 0.f, y = 0.f;
		float2() = default;
		float2(float X, float Y) : x(X), y(Y) {}
	};
	inline float2 operator+(float2 A, float2 B) { return float2(A.x + B.x, A.y + B.y); }
	inline float2 operator-(float2 A, float2 B) { return float2(A.x - B.x, A.y - B.y); }
	inline float2 operator*(float2 A, float S) { return float2(A.x * S, A.y * S); }
	inline float2 operator*(float S, float2 A) { return float2(A.x * S, A.y * S); }

	struct float4
	{
		float x = 0.f, y = 0.f, z = 0.f, w = 0.f;
		float4() = default;
		float4(float X, float Y, float Z, float W) : x(X), y(Y), z(Z), w(W) {}
	};
	inline float4 operator+(float4 A, float4 B) { return float4(A.x + B.x, A.y + B.y, A.z + B.z, A.w + B.w); }
	inline float4 operator*(float4 A, float S) { return float4(A.x * S, A.y * S, A.z * S, A.w * S); }

	inline float saturate(float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); }
	inline float floor(float V) { return std::floor(V); }
	inline float sin(float V) { return std::sin(V); }
	inline float cos(float V) { return std::cos(V); }
	inline float sqrt(float V) { return std::sqrt(V); }
	inline uint reversebits(uint V)
	{
		uint R = 0;
		for (int I = 0; I < 32; ++I)
		{
			R = (R << 1) | (V & 1u);
			V >>= 1;
		}
		return R;
	}
}
