#pragma once

#include "SailingPhysicsApi.h"
#include "Waves.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <complex>
#include <cstdint>
#include <vector>

namespace Sailing
{
	class FLakeTerrain;
	class FOceanSeas;

	/**
	 * docs/big-seas/: how the open sea's waves are laid. Classic: FOcean's two cascades (480 m and 60 m tiles), what the
	 * game sails and draws today. BigSeas: the physics reads a ladder of 13 cascades (FOceanSeas) that carries 5 to 15 m
	 * seas in groups without visible repeats; the renderer still draws the classic cascades of the same sea until the
	 * drawing part lands (January), so nothing in the game turns it on yet.
	 */
	enum class EOceanLayout : uint8_t { Classic, BigSeas };

	/** docs/big-seas/ (checks): one mode of the open sea. Its height is sqrt(2 Variance) cos(Phase - Omega t + Kx x + Ky y); Along
	 *  is its surface orbital speed per unit height (omega coth(kh) / k); Cascade is FOcean's (0-1) or the ladder's (0-12). */
	struct FOceanModeInfo
	{
		double Kx = 0.0, Ky = 0.0, Omega = 0.0, Variance = 0.0, Phase = 0.0, Along = 0.0;
		int Cascade = 0;
	};

	/** The open sea: the local wind sea and a swell from far away. */
	struct SAILINGPHYSICS_API FOceanParams
	{
		double WindMs = 6.0;            // at 10 m
		double WindFromRad = 0.0;       // where the wind comes from (map frame, 0 = north)
		double WindSeaFraction = 1.0;   // how developed the wind sea is (1 = fully developed for this wind)
		/** Prologue step 4: a fetch-limited wind sea given outright (the mistral's short steep sea: higher and shorter than
		 *  WindSeaFraction's partly developed sea, which keeps Pierson-Moskowitz's height-to-period). 0 = from the wind. */
		double WindSeaHs = 0.0;         // m
		double WindSeaTp = 0.0;         // s
		double SwellHs = 1.0;           // m, significant height of the swell
		double SwellTp = 9.0;           // s, its peak period
		double SwellFromRad = 2.4;      // where it comes from (the Gulf swell runs in from the southeast)
		uint32_t Seed = 7;
		/** docs/big-seas/: the cascades the physics reads (Classic = today's). */
		EOceanLayout Layout = EOceanLayout::Classic;
		/** docs/big-seas/: the water depth for BigSeas' dispersion (omega^2 = g k tanh(k h)); 0 = deep. Classic is always deep. */
		double DepthMeters = 0.0;
	};

	/**
	 * An FFT ocean (Tessendorf): a directional wave spectrum (JONSWAP wind sea with cos^2 spreading about the wind, plus
	 * a narrow JONSWAP swell) turned into a periodic height field by inverse FFT, in two cascades: long waves on a
	 * 480 m tile (30 m and up) and short ones on a 60 m tile (2 to 30 m), each 64 x 64. Height, vertical velocity and
	 * slopes come from four transforms per cascade, evaluated for any time (deep-water dispersion) and cached. The
	 * boat samples the grids bilinearly; the renderer uploads the same grids as textures and samples them the same
	 * way, so she floats on the waves you see.
	 */
	class SAILINGPHYSICS_API FOcean
	{
	public:
		static constexpr int N = 64;
		static constexpr int NumCascades = 2;
		static constexpr double Tile[NumCascades] = { 480.0, 60.0 };

		struct FGrid
		{
			double Time = -1e30;
			std::vector<float> H, Vz, Sx, Sy; // N x N, row = X (north) index, column = Y (east) index
			std::vector<float> U, V;          // the water's horizontal orbital velocity at the surface (m/s, X and Y)
		};

		FOcean();
		~FOcean();
		void Configure(const FOceanParams& Params);
		const FOceanParams& GetParams() const { return Params; }
		/** Changes with every Configure (the spectrum and its bands are new). */
		uint64_t GetGeneration() const { return Generation; }

		/** Height (m) at a point and time. */
		double Height(double X, double Y, double T) const;
		/** Height, vertical velocity and slopes (dh/dx, dh/dy) at a point and time. */
		void Sample(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const;
		/**
		 * The same from the modes summed at the point (docs/frame-pacing/): for reads at other times than the boats' clock,
		 * like a helm's look seconds ahead. Sample's grid cache keeps CacheSize grid times and expects them to move
		 * forward with the clock; a look ahead through it evaluated about 14 grids (27 ms on the PC) and recycled slots that
		 * other boats' steps were reading. Equal to Sample at the grid's nodes and times (within its float storage); between
		 * them it is the continuous surface rather than the blend. A few thousand modes: well under a millisecond.
		 */
		void SampleExact(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const;
		/**
		 * The water's horizontal orbital velocity (m/s, X and Y) at a point and time, Depth meters under the surface: each
		 * cascade's surface field decays as exp(-k Depth) at its velocity-weighted mean wavenumber (deep water).
		 */
		void OrbitalVelocity(double X, double Y, double T, double Depth, double& OutU, double& OutV) const;
		/** docs/foil-inertia/: the same flow's horizontal acceleration (m/s^2): the slope of its 30 Hz blend in time. */
		void OrbitalAcceleration(double X, double Y, double T, double Depth, double& OutAx, double& OutAy) const;
		/** The grids of one cascade at a time (for the renderer). */
		const FGrid& Evaluate(int Cascade, double T) const;

		/** Significant wave height (4 sqrt(m0)) of everything, of the wind sea and of the swell. */
		double SignificantHeight() const { return HsTotal; }
		double WindSeaHs() const { return HsWind; }
		double MeanPeriod() const { return Tm01; }
		/** Direction the energy travels toward, radians. */
		double MeanDirection() const { return MeanDir; }
		/**
		 * Where the open sea reaches: 1 in open water exposed to the swell, falling to 0 behind the barrier islands and in
		 * the bays (fetch toward the swell under 3 km), and limited by depth (waves break at a height of about 0.6 times
		 * the depth, so they die away across the shoals to the beach). Built on a grid of Cell meters over the terrain;
		 * without it the sea is everywhere.
		 */
		void BuildMask(const FLakeTerrain& Terrain, double Cell = 100.0);
		double MaskAt(double X, double Y) const;
		struct FMask { int Rows = 0, Cols = 0; double Cell = 100.0, X0 = 0.0, Y0 = 0.0; std::vector<float> Values; };
		const FMask& GetMask() const { return Mask; }
		/** World streaming: the mask BuildMask makes, for a swell from SwellFromRad of significant height HsTotal, built on its
		 *  own (a worker marches it over a window of a streamed world) and installed with SetMask between steps. */
		static FMask MakeMask(const FLakeTerrain& Terrain, double SwellFromRad, double InHs, double Cell = 100.0);
		void SetMask(FMask&& InMask) { Mask = std::move(InMask); ++MaskGeneration; }
		/** Changes with every mask (the renderer uploads it again). */
		uint64_t GetMaskGeneration() const { return MaskGeneration; }

		/** The spectrum in 16 wavelength bins (2 to 500 m, log spaced): variance and mean travel direction of each. */
		const std::vector<struct FWaveBand>& Bands() const { return BandList; }

		/** docs/big-seas/: the ladder the physics reads in BigSeas (null in Classic, until the first BigSeas Configure). */
		const FOceanSeas* GetSeas() const { return bBigSeas ? Seas.get() : nullptr; }
		/** docs/big-seas/ (checks): the modes the physics reads, either layout (Cascade: FOcean's 0-1 or the ladder's 0-12). */
		void ModeList(std::vector<FOceanModeInfo>& Out) const;

	private:
		struct FMode
		{
			double Kx = 0.0, Ky = 0.0, Omega = 0.0, Amplitude = 0.0, Phase = 0.0;
		};
		std::array<std::vector<FMode>, NumCascades> Modes; // N x N per cascade, FFT order
		FOceanParams Params;
		double HsTotal = 0.0, HsWind = 0.0, Tm01 = 0.0, MeanDir = 0.0;
		std::array<double, NumCascades> VelocityK{}; // each cascade's velocity-variance-weighted mean wavenumber (rad/m)
		std::vector<struct FWaveBand> BandList;
		FMask Mask;
		// docs/big-seas/: in BigSeas every physics read (Height, Sample, SampleExact, the orbital flow), the statistics and
		// Bands come from Seas; Modes and Evaluate stay the classic sea of the same params (what the renderer draws).
		std::unique_ptr<FOceanSeas> Seas;
		bool bBigSeas = false;

		uint64_t Generation = 0;
		uint64_t MaskGeneration = 0;
		static constexpr int CacheSize = 8;
		mutable std::array<std::array<FGrid, CacheSize>, NumCascades> Cache;
		mutable std::array<int, NumCascades> CacheNext{};
		mutable std::vector<std::complex<double>> Work[6];
		// Perf 1: boats stepping in parallel share the cache. A slot's time is published (release) once its grid is
		// filled and found without the lock; a miss evaluates under it. A slot is reused only CacheSize grid times later
		// (a quarter second at 30 Hz), long after any step that found it is done with it.
		mutable std::array<std::array<std::atomic<double>, CacheSize>, NumCascades> CacheTime;
		mutable std::mutex CacheLock;
	};
}
