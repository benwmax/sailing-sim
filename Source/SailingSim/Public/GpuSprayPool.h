#pragma once

#include "CoreMinimal.h"

/**
 * docs/gpu-spray/ (V6): the GPU spray pool's slots as the CPU keeps them. The GPU flies the drops and ends them where they
 * fall back into the sea or into a boat; the CPU never hears which, so it holds each slot until the drop's estimated end
 * (its life, or where its flight first falls back through the height it started at, PredictEnd) and hands a new drop the
 * next free slot from a ring. A drop the GPU ends early leaves its slot idle until then; one the estimate ends early is
 * overwritten a little before its time (it vanishes, as one landing would).
 */
class SAILINGSIM_API FGpuSprayPool
{
public:
	void Init(int32 InCount)
	{
		Until.Init(-1.0, InCount);
		Bow.Init(0, InCount);
		Head = 0;
		Live = 0;
		BowLive = 0;
	}
	int32 Count() const { return Until.Num(); }
	/** Each frame before the emitters: counts the slots still held at Now. */
	void BeginFrame(double Now)
	{
		Live = 0;
		BowLive = 0;
		for (int32 I = 0; I < Until.Num(); ++I)
		{
			if (Until[I] > Now)
			{
				++Live;
				BowLive += Bow[I];
			}
		}
	}
	int32 LiveCount() const { return Live; }
	/** Every slot held: Take would refuse (check first, before the costly PredictEnd). */
	bool IsFull() const { return Live >= Until.Num(); }
	int32 BowLiveCount() const { return BowLive; }
	/** The next free slot (held until End), or INDEX_NONE when every slot is held. */
	int32 Take(double Now, double End, bool bBowCrash)
	{
		if (Live >= Until.Num()) return INDEX_NONE;
		for (int32 K = 0; K < Until.Num(); ++K)
		{
			const int32 S = (Head + K) % Until.Num();
			if (Until[S] > Now) continue;
			Until[S] = End;
			Bow[S] = bBowCrash ? 1 : 0;
			Head = (S + 1) % Until.Num();
			++Live;
			BowLive += Bow[S];
			return S;
		}
		return INDEX_NONE;
	}
	/**
	 * When a drop's flight first falls 5 cm under the sea's height where it started (AboveSea m under it; the sea moves, so
	 * near enough), or its life, plus a tenth of a second: UpdateSpray's fly (SP_FlyVelocity) in 1/30 s steps. Mist and
	 * spume (kinds 2 and 3) hang: their life.
	 */
	static float PredictEnd(const FVector& V0, uint8 Kind, const FVector& Wind, float Life, float AboveSea)
	{
		if (Kind >= 2) return Life;
		constexpr float Step = 1.f / 30.f;
		FVector V = V0;
		float Z = AboveSea;
		for (float T = Step; T < Life; T += Step)
		{
			V += (FVector(0.0, 0.0, -9.81) + (Wind - V) * 1.2) * Step;
			Z += float(V.Z) * Step;
			if (Z < -0.05f) return FMath::Min(T + 0.1f, Life);
		}
		return Life;
	}

private:
	TArray<double> Until;
	TArray<uint8> Bow;
	int32 Head = 0;
	int32 Live = 0;
	int32 BowLive = 0;
};
