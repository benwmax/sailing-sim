#pragma once

#include "SailingPhysicsApi.h"
#include "Fft.h"
#include "Ocean.h"
#include "Waves.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace Sailing
{
	/**
	 * docs/big-seas/ (storm plan O6, the Jan 15 update): the open sea's waves on a ladder of FFT cascades, for seas of 5 to
	 * 15 m that come in groups and never repeat where you can see. FOcean holds one when FOceanParams::Layout is BigSeas and
	 * hands it the physics' reads; its own two cascades (480 m and 60 m) stay what the renderer draws until the drawing
	 * part (a material slot in January) reads these.
	 *
	 * Why: FOcean's long cascade is one 480 m tile. A 9 s swell's peak is under four of its lattice steps and a hurricane
	 * sea's (15 s, 350 m) under two, so about 16 wave trains carry 90% of a 14 m sea: it repeats exactly every 480 m, it
	 * rolls through in step (a point's height correlates 0.86 with itself an hour and a half later) and its biggest wave in
	 * three hours is 1.5 Hs where a continuous spectrum's is 1.7 to 1.9 (docs/big-seas/; OceanSeasChecks).
	 *
	 * The ladder: cascade 0 is FOcean's own 60 m tile (waves under 30 m, unchanged); cascades 1 to 12 each carry one
	 * root-two step of wavelength from 30 m up (30-42, 42-60, ..., the last everything past 1,358 m), on a 64^2 grid whose
	 * tile is 8 of its shortest waves (eight cells each, so the physics' bilinear read is within about 4% of the exact
	 * surface: FOcean's long cascade is 6-8% on a fair day), shrunk by up to 6% on a golden-ratio sequence so no tile is a
	 * whole multiple of another, and turned by the golden angle from the one before so no two lattices line up. A sea then
	 * spreads over five or six cascades that each carry at most about 40% of it, so the field's correlation with itself
	 * anywhere from three peak wavelengths to 12 km stays under 0.6 (FOcean: 1.0), a point's under 0.45 from two minutes
	 * to three hours later (FOcean: up to 0.86), and its wave groups and biggest waves follow a continuous spectrum's.
	 *
	 * The spectrum is FOcean's to the letter (JONSWAP wind sea, gamma 3.3, cos^2 about the wind; JONSWAP swell, gamma 7,
	 * cos^40; each scaled to its significant height over the modes), one amplitude per mode with a seeded phase, so Hs is
	 * exact. Dispersion at FOceanParams::DepthMeters (0 = deep, as FOcean). Six fields per cascade (height, its rate, the
	 * two slopes, the surface's orbital velocity) in three float transforms (two real fields packed in each), evaluated at
	 * 30 Hz world-clock keys on demand and cached as FOcean does (a read between keys blends two). Only cascades with a
	 * thousandth of the sea or more run (the rest is scaled up so Hs stays exact): a fair Gulf day runs 8 of the 13, a 14 m
	 * hurricane sea 11, at about the classic layout's cost per key.
	 *
	 * Plain C++ (SailingPhysics). Thread-safe the way FOcean is: a cached key is found without a lock, a miss evaluates under it.
	 */
	class SAILINGPHYSICS_API FOceanSeas
	{
	public:
		static constexpr int N = 64;
		static constexpr int NumCascades = 13;
		static constexpr int NumFields = 6;   // per node, interleaved: H, Vz, Sx, Sy, U, V (map frame)
		static constexpr double SplitWavelength = 30.0;  // cascade 0 below it, as FOcean's split
		static constexpr double TileRule = 8.0;          // a cascade's tile in its shortest waves (eight cells each)

		struct FCascade
		{
			const char* Name = "";
			double Tile = 0.0;          // m
			double RotationDeg = 0.0;   // the grid's axes against the map's
			double MinWavelength = 0.0, MaxWavelength = 0.0; // what it carries (m; the last: to tile / 2)
		};
		/** The ladder (fixed: it depends on nothing but the cascade's index). */
		static const FCascade& Cascade(int C);

		struct FGrid
		{
			double Time = -1e30;
			std::vector<float> F;       // N x N x NumFields, row = the cascade's local X index
		};

		FOceanSeas();
		~FOceanSeas();
		FOceanSeas(const FOceanSeas&) = delete;
		FOceanSeas& operator=(const FOceanSeas&) = delete;

		/** Lays the modes for these params (FOcean::Configure calls it in BigSeas). Drops every cached grid. */
		void Configure(const FOceanParams& Params);

		/** Does the cascade carry any of this sea? (Its modes are laid but it isn't evaluated otherwise.) */
		bool IsRunning(int C) const { return !Modes[C].empty(); }
		int ModeCount(int C) const { return int(Modes[C].size()); }
		int TotalModes() const;
		/** A cascade's variance (m^2) and its velocity-weighted mean wavenumber (rad/m: its orbital flow decays at this k). */
		double CascadeVariance(int C) const { return CasVariance[C]; }
		double VelocityWavenumber(int C) const { return VelocityK[C]; }

		/** As FOcean's: significant height of everything and of the wind sea, Tm01, mean travel direction, and 16 bins. */
		double SignificantHeight() const { return HsTotal; }
		double WindSeaHs() const { return HsWind; }
		double MeanPeriod() const { return Tm01; }
		double MeanDirection() const { return MeanDir; }
		const std::vector<FWaveBand>& Bands() const { return BandList; }

		/** One cascade's grids at a key time (cached; for the renderer, January). */
		const FGrid& Evaluate(int C, double T) const;

		/** FOcean's reads, without the mask (FOcean applies it). Grids blended between 30 Hz keys. */
		double Height(double X, double Y, double T) const;
		void Sample(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const;
		/** The same as the straight sum over the modes (FOcean::SampleExact's contract). */
		void SampleExact(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const;
		void OrbitalVelocity(double X, double Y, double T, double Depth, double& OutU, double& OutV) const;
		void OrbitalAcceleration(double X, double Y, double T, double Depth, double& OutAx, double& OutAy) const;

		/**
		 * docs/big-seas/ (drawing): what M_WaterV4 and M_Water read. Cascade 0 (60 m, unturned) is uploaded as FOcean's own
		 * short cascade (OceanB, unchanged); cascades 1 to 12 go into one atlas, OceanL: a 4 x 3 grid of 66^2 blocks (the
		 * 64^2 grid with a one-texel wrap gutter all round, so the hardware's bilinear read never crosses into a neighbour),
		 * then one row of 12 texels holding each cascade's turn and cell (cos / cell, sin / cell, 1 = running, 0). Texel
		 * RGBA = height, slope x, slope y (map frame), 0; a block's texel (1 + J, 1 + I) is node (I, J), as OceanA's (x along
		 * the cascade's second axis). Both are blended between the two 30 Hz keys around T exactly as Sample does.
		 * BIG_SEAS_HLSL in make_materials.py reads it; AtlasRead is its line-for-line mirror.
		 */
		static constexpr int AtlasBlock = N + 2;
		static constexpr int AtlasCols = 4;
		static constexpr int AtlasRows = 3;
		static constexpr int AtlasWidth = AtlasCols * AtlasBlock;        // 264
		static constexpr int AtlasHeight = AtlasRows * AtlasBlock + 1;   // 199: the last row is the cascades' table
		/** Fills Out (AtlasWidth x AtlasHeight x 4 floats, row-major) for time T. */
		void PackAtlas(double T, std::vector<float>& Out) const;
		/** Fills Out (N x N x 4: height, slope x, slope y, 0) with cascade 0 at time T, as FOcean's OceanB upload. */
		void PackShort(double T, std::vector<float>& Out) const;
		/** The shader's read of the atlas at a map point (float, the GPU's bilinear without its 8-bit weights). */
		static void AtlasRead(const float* Atlas, double X, double Y, double& OutHeight, double& OutSlopeX, double& OutSlopeY);

		/** For the checks: every mode (FOceanModeInfo). */
		void ModeList(std::vector<FOceanModeInfo>& Out) const;
		/** For the checks: a node's map position. */
		void NodePosition(int C, int I, int J, double& OutX, double& OutY) const;

	private:
		struct FMode
		{
			int Index = 0, Mirror = 0;          // node and the node at -k (FFT order)
			double Kx = 0.0, Ky = 0.0, K = 0.0;  // map frame
			double Omega = 0.0, Along = 0.0;     // Along: surface orbital speed per unit height, omega coth(kh) / k
			double Amplitude = 0.0, Phase = 0.0;
		};
		std::array<std::vector<FMode>, NumCascades> Modes;
		std::array<double, NumCascades> Cos{}, Sin{}, CellSize{}, CasVariance{}, VelocityK{};
		double HsTotal = 0.0, HsWind = 0.0, Tm01 = 0.0, MeanDir = 0.0;
		std::vector<FWaveBand> BandList;

		/** Fields [First, First + Count) of cascade C at a map point, blended between the two keys about T; OutRate (optional)
		 * gets each field's change per second between the keys. */
		void ReadKeys(int C, double T, double X, double Y, int First, int Count, double* Out, double* OutRate = nullptr) const;

		static constexpr int CacheSize = 8;
		mutable std::array<std::array<FGrid, CacheSize>, NumCascades> Cache;
		mutable std::array<std::array<std::atomic<double>, CacheSize>, NumCascades> CacheTime;
		mutable std::array<int, NumCascades> CacheNext{};
		mutable std::vector<FComplexF> Work[3];
		mutable std::mutex CacheLock;
		std::unique_ptr<FFft2D> Fft;
	};
}
