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

	struct float3
	{
		float x = 0.f, y = 0.f, z = 0.f;
		float3() = default;
		float3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
	};
	inline float3 operator+(float3 A, float3 B) { return float3(A.x + B.x, A.y + B.y, A.z + B.z); }
	inline float3 operator-(float3 A, float3 B) { return float3(A.x - B.x, A.y - B.y, A.z - B.z); }
	inline float3 operator*(float3 A, float S) { return float3(A.x * S, A.y * S, A.z * S); }
	inline float3 operator*(float S, float3 A) { return float3(A.x * S, A.y * S, A.z * S); }
	inline float dot(float3 A, float3 B) { return A.x * B.x + A.y * B.y + A.z * B.z; }
	inline float3 cross(float3 A, float3 B) { return float3(A.y * B.z - A.z * B.y, A.z * B.x - A.x * B.z, A.x * B.y - A.y * B.x); }
	inline float length(float3 A) { return std::sqrt(dot(A, A)); }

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
	inline float exp(float V) { return std::exp(V); }
	inline float pow(float A, float B) { return std::pow(A, B); }
	inline float abs(float V) { return std::fabs(V); }
	inline float lerp(float A, float B, float T) { return A + (B - A) * T; }
	inline float smoothstep(float A, float B, float X)
	{
		const float T = saturate((X - A) / (B - A));
		return T * T * (3.f - 2.f * T);
	}
	// min, max and clamp take mixed operands as HLSL's literals do (an unsuffixed literal takes the other side's type there;
	// here the pair is computed in the wider type and narrowed where it is stored).
	template <typename A, typename B> inline auto min(A X, B Y) -> decltype(X + Y) { return X < Y ? X : Y; }
	template <typename A, typename B> inline auto max(A X, B Y) -> decltype(X + Y) { return X > Y ? X : Y; }
	template <typename A, typename B, typename C> inline auto clamp(A X, B Lo, C Hi) -> decltype(X + Lo + Hi) { return X < Lo ? Lo : (X > Hi ? Hi : X); }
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
