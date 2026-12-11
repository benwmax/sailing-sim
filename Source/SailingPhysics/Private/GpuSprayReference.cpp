#include "GpuSprayReference.h"
#include "BoatModel.h"
#include "HlslShim.h"
#include <algorithm>
#include <cmath>

// The shader's own text (docs/gpu-spray/). MSVC: the text's double literals narrow to float, as HLSL reads them.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244 4305)
#endif
namespace SailingHlsl
{
#define SP_FUNC inline
#include "../../../Shaders/Private/SailingSprayCommon.ush"
#undef SP_FUNC
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Sailing
{
	namespace GpuSpray
	{
		FQuad QuadFor(int Kind, float Size, float LifeFrac, float DistM, float AcrossMs, float RiseMs)
		{
			const SailingHlsl::float4 Q = SailingHlsl::SP_QuadFor(SailingHlsl::uint(Kind), Size, LifeFrac, DistM, AcrossMs, RiseMs);
			FQuad R;
			R.Length = Q.x;
			R.Width = Q.y;
			R.Alpha = Q.z;
			R.Grain = Q.w;
			return R;
		}

		float InkPerAlpha(float Grain)
		{
			return SailingHlsl::SP_InkPerAlpha(Grain);
		}

		void Fly(float P[3], float V[3], int Kind, const float Wind[3], float Dt)
		{
			const SailingHlsl::float3 NewV = SailingHlsl::SP_FlyVelocity(SailingHlsl::float3(V[0], V[1], V[2]), SailingHlsl::uint(Kind),
				SailingHlsl::float3(Wind[0], Wind[1], Wind[2]), Dt);
			V[0] = NewV.x;
			V[1] = NewV.y;
			V[2] = NewV.z;
			P[0] += V[0] * Dt;
			P[1] += V[1] * Dt;
			P[2] += V[2] * Dt;
		}

		void QuadAxisX(const float ToCam[3], const float V[3], int Kind, float OutX[3], float& OutSmear)
		{
			const SailingHlsl::float4 X = SailingHlsl::SP_QuadAxisX(SailingHlsl::float3(ToCam[0], ToCam[1], ToCam[2]),
				SailingHlsl::float3(V[0], V[1], V[2]), SailingHlsl::uint(Kind));
			OutX[0] = X.x;
			OutX[1] = X.y;
			OutX[2] = X.z;
			OutSmear = X.w;
		}

		FHullBox HullBoxFor(const FHullShape& Hull, double MainDepth)
		{
			// Just inside her ends (the deck's half beam closes to nothing there), and her widest station between them.
			const double Stern = Hull.SternX, Bow = Hull.BowX;
			const double Widest = std::min(std::max(Hull.MaxBeamX, Stern + 0.1 * (Bow - Stern)), Bow - 0.1 * (Bow - Stern));
			const double Xs[3] = { Stern + 0.02 * (Bow - Stern), Widest, Bow - 0.02 * (Bow - Stern) };
			FHullBox B;
			B.Stations[0] = float(Stern);
			B.Stations[1] = float(Widest);
			B.Stations[2] = float(Bow);
			B.Stations[3] = float(Hull.CenterY);
			for (int I = 0; I < 3; ++I)
			{
				B.Beam[I] = float(Hull.DeckHalfBeam(Xs[I]));
				B.Sheer[I] = float(Hull.SheerHeight(Xs[I]));
			}
			// Her deepest keel line (a spray drop never gets that low: the sea ends it first).
			double Bottom = Hull.BottomZ(Widest, 0.0, MainDepth);
			for (int I = 0; I <= 16; ++I) Bottom = std::min(Bottom, Hull.BottomZ(Stern + (Bow - Stern) * I / 16.0, 0.0, MainDepth));
			B.Beam[3] = float(Bottom);
			B.Sheer[3] = 0.f;
			// The deck's round: the power of the distance from the widest station that keeps the deck's edge nearest hers (the
			// least worst miss over eight stations each way).
			auto Power = [&](double End, float EndBeam)
			{
				const double Far = (End > Widest ? Bow : Stern) - Widest;
				double Best = 1.0, BestMiss = 1e9;
				for (double P = 0.25; P <= 6.0; P += 0.05)
				{
					double Miss = 0.0;
					for (int I = 1; I <= 8; ++I)
					{
						const double X = Widest + (End - Widest) * I / 9.0;
						const double Box = B.Beam[1] + (EndBeam - B.Beam[1]) * std::pow((X - Widest) / Far, P);
						Miss = std::max(Miss, std::fabs(Box - Hull.DeckHalfBeam(X)));
					}
					if (Miss < BestMiss) { BestMiss = Miss; Best = P; }
				}
				return float(Best);
			};
			B.Shape[0] = Power(Xs[0], B.Beam[0]);
			B.Shape[1] = Power(Xs[2], B.Beam[2]);
			return B;
		}

		bool InsideHull(const FHullBox& Box, const float L[3])
		{
			const SailingHlsl::float4 S(Box.Stations[0], Box.Stations[1], Box.Stations[2], Box.Stations[3]);
			const SailingHlsl::float4 B(Box.Beam[0], Box.Beam[1], Box.Beam[2], Box.Beam[3]);
			const SailingHlsl::float4 H(Box.Sheer[0], Box.Sheer[1], Box.Sheer[2], Box.Sheer[3]);
			const SailingHlsl::float4 P(Box.Shape[0], Box.Shape[1], Box.Shape[2], Box.Shape[3]);
			return SailingHlsl::SP_InsideHull(SailingHlsl::float3(L[0], L[1], L[2]), S, B, H, P);
		}
	}
}
