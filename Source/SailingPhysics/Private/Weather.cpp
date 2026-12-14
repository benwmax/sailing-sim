#include "Weather.h"
#include "Storm.h"
#include "WindClimate.h"

namespace Sailing
{
	const char* WeatherPresetName(EWeatherPreset Preset)
	{
		switch (Preset)
		{
		case EWeatherPreset::CalmMorning: return "Calm morning";
		case EWeatherPreset::AfternoonBreeze: return "Afternoon breeze";
		case EWeatherPreset::Overcast: return "Overcast";
		case EWeatherPreset::Rain: return "Rain";
		case EWeatherPreset::Thunderstorm: return "Thunderstorm";
		case EWeatherPreset::RandomDay: return "Random day";
		case EWeatherPreset::Mistral: return "Mistral";
		case EWeatherPreset::ClearMistral: return "Clear mistral";
		case EWeatherPreset::Hurricane: return "Hurricane";
		default: return "?";
		}
	}

	const char* StormPhaseName(EStormPhase Phase)
	{
		switch (Phase)
		{
		case EStormPhase::Building: return "Storm building";
		case EStormPhase::GustFront: return "Gust front";
		case EStormPhase::Rain: return "Heavy rain";
		case EStormPhase::Clearing: return "Clearing";
		case EStormPhase::Clear: return "Storm passed";
		default: return "";
		}
	}

	namespace
	{
		// Thunderstorm geometry: the cell comes from the west-northwest and moves east-southeast.
		constexpr double kStormFromDeg = 290.0;
		constexpr double kCellBehindFront = 3000.0; // m, rain core trails the gust front
		// W5b: the cold pool of a strong North Texas summer storm (Charba 1974, Engerer et al. 2008: 3 to 8 C colder, a
		// kilometre or so deep) under a hot afternoon, and the warm 10 kn southerly ahead of it.
		constexpr double kColdPoolDeltaC = 6.0;
		constexpr double kColdPoolDepthM = 1400.0;
		constexpr double kStormAirC = 33.0;
		constexpr double kAheadKnots = 10.0, kAheadFromDeg = 180.0;
		// The microburst in the core: a moderate wet one, its outflow peaking at 10 m/s 50 m up on a ring 1.2 km across (JAWS
		// microbursts: 10 to 25 m/s; at 10 m about 5 m/s on top of the cold pool's own flow, whose gusts already reach the
		// 1.5 times the front's speed Goff 1976 measured), bursting as the front nears the start and lasting ten minutes.

		// Prologue step 4, the mistral: the cold, dry northwesterly down the Rhone valley into the Gulf of Lion, on a day it
		// brings showers (a trough aloft over a gale). 32 kn gusting 40: Bean's setting, and the Gulf of Lion's strong-mistral
		// gust factor (Meteo-France buoy 61002 and Cap Bear: 1.2 to 1.3 at sea). Air 13 C over 16 C water: the cold air
		// over the warmer sea is unstable, so the gusts reach the water readily; dew point 6 C (dry: the haze is thin).
		// The sea is the short, steep one of a short fetch (the coast is upwind): Hs 3.3 m at Tp 7 s (steepness Hs / Lp
		// 1/23, near the limit young seas keep), on an older 1.2 m sea from the same way; 3.5 m together.
		constexpr double kMistralAirC = 13.0, kMistralDewC = 6.0, kMistralWaterC = 16.0;
		constexpr double kMistralMixedLayerM = 900.0;
		constexpr double kMistralPuff = 0.07;        // the 2-minute mean's spread: steady in the mean, gusty in the 5 s peaks
		constexpr double kMistralPuffMinutes = 2.0;
		constexpr double kMistralRainMmPerHour = 1.5; // light rain from the deck between the squalls
		constexpr double kMistralWindSeaHs = 3.3, kMistralWindSeaTp = 7.0;
		constexpr double kMistralSwellHs = 1.2, kMistralSwellTp = 9.0;
		constexpr double kMistralClearedEase = 0.88; // the gale eases a little behind the squall line as the deck breaks
		// Wide World Rendering PR 4: the mistral most days, dry and cloudless (Meteo-France's Marignane climatology: a
		// strong mistral blows 20 to 30 kn with gusts a third higher; the air is cold and dry, the visibility 50 to 80 km:
		// Mont Ventoux shows from Marseille), with the short wind sea it raises offshore.
		constexpr double kClearMistralKnots = 24.0, kClearMistralGustKnots = 32.0, kClearMistralVisibilityKm = 60.0;
		constexpr double kClearMistralAirC = 14.0, kClearMistralDewC = 1.0;
		constexpr double kClearMistralWindSeaHs = 1.8, kClearMistralWindSeaTp = 5.5;
		// The squall: a line of shower cloud with its own small cold pool (3 C, 500 m deep: shallow, the gale's air is cold
		// already) moving with the gale. Behind its head the wind is the gale pushed by the pool, 36 kn, 41 at the head
		// (FGustFront's edge boost): Bean's 40 kn gust front.
		constexpr double kSquallDeltaC = 3.0, kSquallDepthM = 500.0;
		constexpr double kSquallOutflowKnots = 36.0;
		constexpr double kSquallGustIntensity = 0.12;
		constexpr double kSquallEdgeMeters = 40.0;   // a squall line's wind shift is sharp: a few seconds at a fixed point
		constexpr double kSquallLeadSeconds = 900.0; // the front line is laid this long before it arrives (the water shows it coming)
		constexpr double kNever = 1e18;
		// docs/hurricane/: the tropical air of a hurricane over the Gulf in season (late summer: water 28-29 C, air a degree
		// cooler, saturated). The boundary layer under the storm is shallow and its eddies are rolls, steady in the 2-minute
		// mean (FHurricane::kGustFactor carries the 3 s gusts); the puffs are given outright, not the Texas month's.
		constexpr double kHurricaneAirC = 27.0, kHurricaneDewC = 25.0, kHurricaneWaterC = 28.0;
		constexpr double kHurricaneMixedLayerM = 600.0;
		constexpr double kHurricanePuff = 0.06;
		constexpr double kHurricanePuffMinutes = 3.0;
		constexpr double kHurricaneClearKm = 12.0;   // visibility between the bands, before the rain and the spray take it
		// The sea's values are rounded so the FFT ocean is not reconfigured every frame as the storm moves.
		double RoundTo(double V, double Step) { return std::round(V / Step) * Step; }

		/** Diurnal cycle of a southern lake: calm mornings, building afternoon breeze, easing at dusk. */
		double Diurnal(double Hour)
		{
			return 0.35 + 0.65 * SmoothStep(9.0, 14.0, Hour) * (1.0 - 0.45 * SmoothStep(18.0, 21.0, Hour));
		}

		uint32_t Hash(uint32_t S)
		{
			S ^= S >> 16; S *= 0x7feb352dU; S ^= S >> 15; S *= 0x846ca68bU; S ^= S >> 16;
			return S;
		}
		double Rand01(uint32_t& S) { S = Hash(S + 0x9e3779b9U); return (S % 1000000u) / 1000000.0; }

		/** The thunderstorm's sky at storm time Ts (the preset's timeline), blended over the day's sky by Weight (1 = all). */
		void StormSky(FCloudSky& S, double Ts, double Weight)
		{
			FCloudLayer& Cu = S[ECloudLayer::Cumulus];
			FCloudLayer& St = S[ECloudLayer::Stratus];
			FCloudLayer& Ci = S[ECloudLayer::Cirrus];
			FCloudLayer& Sm = S[ECloudLayer::Storm];
			const double Build = SmoothStep(0.0, FWeatherSystem::kFrontArrives, Ts);
			const double Clearing = SmoothStep(FWeatherSystem::kClearingStarts, FWeatherSystem::kClear, Ts);
			Cu.Coverage = Lerp(Cu.Coverage, Lerp(0.3, 0.15, Build) * (1.0 - Clearing) + 0.3 * Clearing, Weight);
			Cu.TopKm = Lerp(Cu.TopKm, Cu.BaseKm + 2.5, Weight);
			S.CuCellScale = Lerp(S.CuCellScale, 1.0, Weight);   // C1: a building day's cells are the big ones
			Ci.Coverage = Lerp(Ci.Coverage, 0.5 * Build * (1.0 - Clearing) + 0.2 * Clearing, Weight);
			Sm.Coverage = Lerp(Sm.Coverage, Lerp(0.35, 1.0, Build) * (1.0 - Clearing), Weight);
			Sm.BaseKm = 0.03; // the rain shafts under the core reach the water (the shelf's base is FStormShape::ShelfBaseM)
			Sm.TopKm = FStormShape::CoreTopM / 1000.0;
			St.Coverage = Lerp(St.Coverage, 0.5 * SmoothStep(FWeatherSystem::kRainStarts, FWeatherSystem::kClearingStarts, Ts) * (1.0 - Clearing) + 0.25 * Clearing, Weight);
			if (Weight > 0.5) { St.BaseKm = 0.7; St.TopKm = 2.0; }
			S.Haze = Lerp(S.Haze, Lerp(0.6, 0.25, Clearing), Weight);
		}

		/**
		 * Visual V5: the cloud layers for a preset (reference: North Texas summer climatology). Fair-weather cumulus grows
		 * as the land heats, from scattered puffs late in the morning to a third of the sky by mid-afternoon, its base
		 * rising from about 1.2 to 1.5 km with the deepening boundary layer, fading at dusk; the overcast is a low stratus
		 * deck behind a dry northerly (crisp air); rain falls from a thick nimbostratus; the thunderstorm towers, blows
		 * cirrus off its anvil ahead of itself and leaves broken debris cloud behind.
		 */
		void FillSky(EWeatherPreset P, double T, FWeatherState& W, double Sunset)
		{
			FCloudSky& S = W.Sky;
			const double H = W.HourOfDay;
			// docs/night-clouds/: fair-weather cumulus is the land's heat rising; it stops at sunset and the cells die away
			// over the next couple of hours (to 15% of the day's cover: a few flat remnants). The storm, the squall and the
			// decks (stratus, rain) keep theirs. (At 18.5-20.5 h whatever the date, a summer evening's cumulus went at
			// sunset and an autumn night kept 40% of the afternoon's all night.)
			const double Hh = std::fmod(H, 24.0);
			// (Night until the morning: past midnight it stays dark until 6-8 h, when the day starts over.)
			const double Dusk = Hh >= 12.0 ? SmoothStep(Sunset - 0.25, Sunset + 1.75, Hh) : 1.0 - SmoothStep(6.0, 8.0, Hh);
			FCloudLayer& Cu = S[ECloudLayer::Cumulus];
			FCloudLayer& St = S[ECloudLayer::Stratus];
			FCloudLayer& Ci = S[ECloudLayer::Cirrus];
			Ci.BaseKm = 8.5; Ci.TopKm = 10.0; Ci.Density = 0.25;
			St.BaseKm = 0.9; St.TopKm = 1.6; St.Density = 0.8;
			const double Afternoon = SmoothStep(10.5, 15.0, Hh) * (1.0 - Dusk);
			// C1 (round 12): every cumulus base on a day sits at one height, the lifting condensation level, about 125 m per
			// degree of spread between the air and its dew point: near 1 km on a humid summer morning, near 2 km on a hot
			// afternoon over the lake (DFW's July ceilings), lower on the humid coast.
			Cu.BaseKm = Clamp(0.125 * (W.AirC - W.DewC), 0.5, 2.5);
			// C1: fair-weather cumulus about as deep as they are wide; at 1.5 km deep the towers stood as columns filling the
			// low sky. A building day deepens them (StormSky, the real days' instability).
			// docs/cumulus-depth/: as deep as the cells the weather map paints are wide. Since W5a's size classes a fair day's
			// largest cells are 2.4 km across (FWeatherMap: 2 km x CuCellScale 0.6), and a cell stands its size's share of
			// this depth (CumulusTop), so at 0.4 + 0.7 km every cell came out about half as tall as wide (the Commons photos
			// of the lake's fair cumulus: 0.6 to 0.8, the game 0.4 to 0.55): the "cotton" read. 1.9 km by mid-afternoon
			// (mediocris, 0.8 of the largest cells' width); the morning's 0.4 km humilis as before.
			Cu.TopKm = Cu.BaseKm + 0.4 + 1.5 * Afternoon;
			switch (P)
			{
			case EWeatherPreset::CalmMorning:
				Cu.Coverage = (0.04 + 0.12 * Afternoon) * (1.0 - 0.85 * Dusk);
				Ci.Coverage = 0.25;
				S.Haze = 0.75;
				break;
			case EWeatherPreset::AfternoonBreeze:
				// C1 (round 12): scattered at most, about a fifth of the sky by mid-afternoon (real-05: a row of puffs over the
				// far shore and a lot of blue). At a third, the towers' sides filled the low sky into a deck seen from the water.
				Cu.Coverage = (0.04 + 0.18 * Afternoon) * (1.0 - 0.85 * Dusk);
				Ci.Coverage = 0.1;
				S.Haze = 0.55;
				break;
			case EWeatherPreset::Overcast:
				// Graphics G6: an overcast is eight oktas: at 0.95 the deck showed blue holes (the round 7 race start).
				St.Coverage = 1.0;
				St.BaseKm = 0.9; St.TopKm = 1.7;
				S.Haze = 0.15;
				break;
			case EWeatherPreset::Rain:
				St.Coverage = 1.0;
				St.BaseKm = 0.6; St.TopKm = 3.5; St.Density = 1.2;
				S.Haze = 0.85;
				// Rain hits (docs/rain-hits/): a lighter rain (SetRainRate) falls from a thinner, higher, paler deck. At the
				// preset's own 0.6 nothing changes.
				{
					const double Gloom = FWeatherSystem::RainGloom(W.Rain);
					St.BaseKm = Lerp(0.8, 0.6, Gloom); St.TopKm = Lerp(2.4, 3.5, Gloom); St.Density = Lerp(0.95, 1.2, Gloom);
					S.Haze = Lerp(0.45, 0.85, Gloom);
				}
				break;
			case EWeatherPreset::Thunderstorm:
				StormSky(S, T, 1.0);
				break;
			case EWeatherPreset::ClearMistral:
				// Cloudless but for a few flat cumulus over the hills; the dry air leaves almost no haze.
				Cu.Coverage = 0.03 * (1.0 - 0.85 * Dusk);
				Cu.TopKm = Cu.BaseKm + 0.3;
				Ci.Coverage = 0.0;
				S.Haze = 0.03;
				break;
			case EWeatherPreset::Hurricane:
			{
				// docs/hurricane/: a low, heavy deck (its structure, the bands and the eye, comes from FHurricane::DeckPresence
				// through the weather map's DeckPresence), ragged scud racing under it, the outflow's cirrus over it all.
				St.Coverage = 0.85;
				St.BaseKm = 0.45; St.TopKm = 4.0; St.Density = 1.3;
				Cu.Coverage = 0.25;
				Cu.BaseKm = 0.3; Cu.TopKm = 0.9;
				S.CuCellScale = 0.5;
				Ci.Coverage = 0.6;
				S.Haze = 0.6;
				break;
			}
			case EWeatherPreset::Mistral:
			{
				// A low deck of stratocumulus with ragged scud under it, breaking up behind the squall line (the break: the
				// low sun comes in under the edge of the deck).
				const double Clr = W.StormClearing;
				St.Coverage = Lerp(0.85, 0.4, Clr);
				St.BaseKm = 0.55; St.TopKm = Lerp(1.6, 1.3, Clr); St.Density = Lerp(0.9, 0.6, Clr);
				Cu.Coverage = Lerp(0.15, 0.2, Clr);
				Cu.BaseKm = 0.35; Cu.TopKm = 0.8;
				S.CuCellScale = 0.5;
				Ci.Coverage = 0.0;
				S.Haze = Lerp(0.3, 0.15, Clr);
				break;
			}
			default:
				break;
			}
			// The clouds drift with the wind at their height: about twice the surface wind, from a little to the right. The
			// mistral's deck is low and the gale is a shallow jet: its scud runs at about 1.4 times the surface wind.
			// docs/hurricane/: the hurricane's deck is low too; its scud runs with the storm's wind at the boat.
			const bool bLowDeck = P == EWeatherPreset::Mistral || P == EWeatherPreset::Hurricane;
			const double From = (W.Wind.FromDegrees + (bLowDeck ? 10.0 : 15.0)) * kDegToRad;
			const double Aloft = std::max(4.0, (bLowDeck ? 1.4 : 2.0) * W.Wind.SpeedKnots * kKnot);
			S.DriftX = -std::cos(From) * Aloft;
			S.DriftY = -std::sin(From) * Aloft;
		}
	}

	double FWeatherSystem::StormFrontSpeed()
	{
		const double Move = (kStormFromDeg + 180.0) * kDegToRad, Ahead = kAheadFromDeg * kDegToRad;
		// The ambient wind's component along the track (it blows toward Ahead + 180 deg).
		const double Along = kAheadKnots * kKnot * (-std::cos(Ahead) * std::cos(Move) - std::sin(Ahead) * std::sin(Move));
		return FColdPool::FrontSpeed(kColdPoolDeltaC, kColdPoolDepthM, kStormAirC, Along);
	}

	double FWeatherSystem::SquallFrontSpeed()
	{
		// The squall moves with the gale: its whole speed is along the track.
		return FColdPool::FrontSpeed(kSquallDeltaC, kSquallDepthM, kMistralAirC, kMistralKnots * kKnot);
	}

	void FWeatherSystem::CueSquall(double ArrivesT, double X, double Y)
	{
		bCued = true;
		SquallArrives = ArrivesT;
		SquallX = X;
		SquallY = Y;
	}

	void FWeatherSystem::CueClearing(double StartT)
	{
		bCued = true;
		ClearingStarts = StartT;
	}

	void FWeatherSystem::ClearCues()
	{
		bCued = true;
		SquallArrives = ClearingStarts = kNever;
	}

	void FWeatherSystem::ApplySceneCue(const std::string& Cue, double InSeconds, double T, double X, double Y, double Vx, double Vy)
	{
		if (Cue == "squall")
		{
			ClearCues();
			CueSquall(T + InSeconds, X + Vx * InSeconds, Y + Vy * InSeconds);
		}
		else if (Cue == "clearing")
		{
			if (!bCued || SquallArrives > T) CueSquall(T - 60.0, X, Y);
			CueClearing(T);
		}
		else ClearCues();
	}

	double FWeatherSystem::RainGloom(double RainAmount)
	{
		return Clamp(RainAmount / FStormRain::Amount(kPresetRainMmH), 0.0, 1.0);
	}

	void FWeatherSystem::Configure(EWeatherPreset InPreset, uint32_t InSeed, double InStartHour, double BoatX, double BoatY)
	{
		Preset = InPreset;
		Seed = InSeed ? InSeed : 1;
		StartHour = InStartHour;
		OriginX = BoatX;
		OriginY = BoatY;
		Strikes.clear();
		bCued = false;
		SquallArrives = kSquallArrives;
		ClearingStarts = kSquallClears;
		SquallX = BoatX;
		SquallY = BoatY;

		uint32_t S = Seed;
		if (Preset == EWeatherPreset::RandomDay)
		{
			const EWeatherPreset Choices[] = { EWeatherPreset::CalmMorning, EWeatherPreset::AfternoonBreeze, EWeatherPreset::AfternoonBreeze, EWeatherPreset::Overcast, EWeatherPreset::Rain };
			RandomBase = Choices[int(Rand01(S) * 5.0) % 5];
			RandomSpeedScale = 0.7 + 0.6 * Rand01(S);
			RandomDirectionOffset = (Rand01(S) - 0.5) * 80.0;
		}

		Day.reset();
		if (Preset == EWeatherPreset::Thunderstorm) MakeStrikes(S, 0.0, (kStormFromDeg + 180.0), StormFrontSpeed());
		PlaceHurricane();
	}

	void FWeatherSystem::SetHurricaneStart(double Knots, double FromDeg, double EyeMinutes)
	{
		HurricaneKnots = Knots;
		HurricaneFromDeg = FromDeg;
		HurricaneEyeMinutes = EyeMinutes;
		PlaceHurricane();
	}

	void FWeatherSystem::PlaceHurricane()
	{
		// docs/hurricane/: the storm is put so the start has the chosen wind (FHurricane::PlaceForWind); other presets have none.
		HurricaneStorm = FHurricane();
		if (Preset != EWeatherPreset::Hurricane) return;
		HurricaneStorm.PlaceForWind(OriginX, OriginY, HurricaneKnots, HurricaneFromDeg, HurricaneEyeMinutes);
	}

	void FWeatherSystem::MakeStrikes(uint32_t& S, double Shift, double MoveDegrees, double Speed)
	{
		// Lightning around the storm cell, rarer at first, most frequent as the core passes, then fading.
		const double Move = MoveDegrees * kDegToRad;
		double T = 30.0;
		while (T < kClearingStarts + 40.0)
		{
			const double Intensity = SmoothStep(20.0, kFrontArrives, T) * (1.0 - SmoothStep(kClearingStarts - 60.0, kClearingStarts + 40.0, T));
			T += 6.0 + 30.0 * (1.0 - Intensity) * Rand01(S) + 8.0 * Rand01(S);
			const double CellAlong = Speed * (T - kFrontArrives) - kCellBehindFront;
			FLightningStrike Strike;
			Strike.Time = T + Shift;
			const double Lateral = (Rand01(S) - 0.5) * 5000.0;
			const double Along = CellAlong + (Rand01(S) - 0.5) * 3000.0;
			Strike.X = OriginX + std::cos(Move) * Along - std::sin(Move) * Lateral;
			Strike.Y = OriginY + std::sin(Move) * Along + std::cos(Move) * Lateral;
			Strike.bCloudToGround = Rand01(S) < 0.6;
			Strikes.push_back(Strike);
		}
	}

	void FWeatherSystem::ConfigureDay(std::shared_ptr<const FWeatherDay> InDay, uint32_t InSeed, double InStartHour, double BoatX, double BoatY)
	{
		Configure(EWeatherPreset::AfternoonBreeze, InSeed, InStartHour, BoatX, BoatY);
		Day = std::move(InDay);
		if (!Day || !Day->IsValid())
		{
			Day.reset();
			return;
		}
		Month = Day->Month();
		bCoast = false;
		if (Day->bStorm)
		{
			// The replay is anchored at the start: the front reaches it when it reached the lake that day.
			DaySpec.MoveDegrees = Day->StormMoveDegrees;
			DaySpec.SpeedMs = Day->StormSpeedMs;
			DaySpec.ColdPoolDeltaC = Day->ColdPoolDeltaC;
			DaySpec.ColdPoolDepthM = Day->ColdPoolDepthM;
			DaySpec.BurstPeakMs = Day->BurstPeakMs;
			DaySpec.TimeScale = Day->StormTimeScale;
			DayShift = (Day->StormArrivalHour - StartHour) * 3600.0 - kFrontArrives;
			uint32_t S = Seed ^ 0x5bd1e995u;
			MakeStrikes(S, DayShift, DaySpec.MoveDegrees, DaySpec.SpeedMs);
		}
	}

	FWeatherState FWeatherSystem::EvaluateDay(double T) const
	{
		FWeatherState W;
		W.HourOfDay = StartHour + T / 3600.0;
		W.Wind.Seed = Seed;
		W.Day = Day;
		W.DayStartHour = StartHour;
		W.RadarOffsetX = OriginX;
		W.RadarOffsetY = OriginY;
		const FWeatherHour H = Day->At(W.HourOfDay);
		W.Wind.SpeedKnots = std::max(H.WindKnots, 0.0);
		W.Wind.FromDegrees = H.FromDegrees;
		// The hourly analyses turn the wind through the day themselves; light air wanders more.
		W.Wind.ShiftDegrees = Lerp(18.0, 8.0, SmoothStep(4.0, 10.0, H.WindKnots));
		W.Wind.ShiftPeriodSeconds = 300.0;
		// Gusts: the stations' calibration for the month and hour, scaled by the model's own gustiness that day (HRRR's
		// surface gust is typically 1.7 times its mean wind).
		const double Gustiness = Clamp(H.GustKnots / std::max(H.WindKnots, 2.0) / 1.7, 0.6, 1.6);
		W.Wind.GustIntensity = Gustiness * GustIntensityForFactor(ClimateGustFactor(Month, W.HourOfDay, false));
		W.Wind.PuffIntensity = Gustiness * ClimatePuffStrength(Month, W.HourOfDay, false);
		const double Water = H.WaterC > -50.0 ? H.WaterC : ClimateWaterC(Month, false);
		W.AirC = H.AirC;
		W.DewC = H.DewC;
		W.Wind.AirMinusWaterC = H.AirC - Water;
		W.Wind.MixedLayerMeters = Clamp(H.MixedLayerM, 100.0, 4000.0);
		W.Wind.ClimateAirMinusWaterC = ClimateAirC(Month, W.HourOfDay, false) - ClimateWaterC(Month, false);
		W.Wind.ClimateMixedLayerMeters = ClimateMixedLayerM(Month, W.HourOfDay, false);
		W.Wind.PuffIntervalSeconds = 60.0 * ClimatePuffMinutes(Month, W.HourOfDay, false);
		W.FetchMeters = 5000.0;

		// Clouds by layer (random overlap), rain and visibility from the analysis.
		W.CloudCover = 1.0 - (1.0 - H.CloudLow) * (1.0 - H.CloudMid) * (1.0 - H.CloudHigh);
		W.CloudTopKm = H.CapeJkg > 1000.0 && H.CloudLow > 0.3 ? 8.0 : 3.0;
		W.Rain = FStormRain::Amount(H.RainMmPerHour);
		W.CloudDarkness = Clamp(0.5 * H.CloudLow + 0.3 * H.CloudMid + 0.4 * W.Rain, 0.0, 0.9);
		W.VisibilityKm = Clamp(H.VisibilityKm, 0.5, 25.0);
		FCloudSky& S = W.Sky;
		FCloudLayer& Cu = S[ECloudLayer::Cumulus];
		FCloudLayer& St = S[ECloudLayer::Stratus];
		FCloudLayer& Ci = S[ECloudLayer::Cirrus];
		Ci.BaseKm = 8.5; Ci.TopKm = 10.0; Ci.Density = 0.25;
		Ci.Coverage = H.CloudHigh;
		const double BaseKm = Clamp(H.CloudBaseM / 1000.0, 0.3, 3.0);
		// Low cloud on an unstable day is cumulus (its tops from the instability); otherwise a stratus deck.
		if (H.CapeJkg > 100.0 && H.CloudLow < 0.8)
		{
			Cu.Coverage = H.CloudLow;
			Cu.BaseKm = BaseKm;
			Cu.TopKm = BaseKm + Clamp(0.6 + H.CapeJkg / 2000.0, 0.6, 3.0);
			S.CuCellScale = Clamp(0.6 + H.CapeJkg / 2500.0, 0.6, 1.0);   // C1: bigger cells as the day builds
		}
		else
		{
			St.Coverage = H.CloudLow;
			St.BaseKm = BaseKm;
			St.TopKm = BaseKm + 0.8;
			St.Density = 0.8 + 0.4 * W.Rain;
		}
		// A middle deck (altostratus) where there is no low one over it.
		if (H.CloudMid > St.Coverage)
		{
			St.Coverage = H.CloudMid;
			St.BaseKm = 3.0;
			St.TopKm = 4.5;
		}
		// Haze from the humidity: a muggy Texas morning is milky, a dry norther crisp.
		S.Haze = Clamp((H.DewC - 2.0) / 20.0, 0.1, 0.85);
		const double From = (W.Wind.FromDegrees + 15.0) * kDegToRad;
		const double Aloft = std::max(4.0, 2.0 * W.Wind.SpeedKnots * kKnot);
		S.DriftX = -std::cos(From) * Aloft;
		S.DriftY = -std::sin(From) * Aloft;

		// The storm, in its window: an hour before its front reaches the start until it has passed.
		if (Day->bStorm)
		{
			const double Scale = std::max(DaySpec.TimeScale, 1.0);
			const double Raw = T - DayShift;
			const double Ts = Raw <= kFrontArrives ? Raw : kFrontArrives + (Raw - kFrontArrives) / Scale;
			if (Ts > -3600.0 && Ts < kClear + 900.0)
			{
				StormSky(S, Ts, SmoothStep(-3600.0, -1200.0, Ts) * (1.0 - SmoothStep(kClear, kClear + 900.0, Ts)));
				ApplyStorm(W, T, DayShift, DaySpec, OriginX, OriginY);
				W.Wind.AirMinusWaterC -= W.Front.TemperatureDropAt(OriginX, OriginY, T);
			}
		}
		// Where the radar has frames, it says where it rains (moved with the start like the front).
		if (Day->HasRadar() && W.HourOfDay >= Day->RadarHours.front() && W.HourOfDay <= Day->RadarHours.back())
		{
			W.bStormRain = true;
			if (W.StormRainScale <= 0.0) W.StormRainScale = 1.0;
			W.Rain = W.RainAt(OriginX, OriginY, T);
			W.VisibilityKm = std::min(W.VisibilityKm, FStormRain::VisibilityKm(25.0, W.Rain));
			W.CloudDarkness = std::max(W.CloudDarkness, 0.85 * W.Rain);
		}
		return W;
	}

	double FWeatherSystem::ThunderDelaySeconds(const FLightningStrike& Strike, double ListenerX, double ListenerY)
	{
		const double Dx = Strike.X - ListenerX, Dy = Strike.Y - ListenerY;
		// Strike channel averages about 2 km up; use slant range to the lower part of the channel.
		const double Distance = std::sqrt(Dx * Dx + Dy * Dy + 1000.0 * 1000.0);
		return Distance / 343.0;
	}

	FWeatherState FWeatherSystem::Evaluate(double T) const
	{
		if (Day) return EvaluateDay(T);
		FWeatherState W;
		W.HourOfDay = StartHour + T / 3600.0;
		W.Wind.Seed = Seed;
		// The breeze's daily build, or held at the start's (SetHoldWind: a session's chosen wind).
		const double Daily = Diurnal(bHoldWind ? StartHour : W.HourOfDay);

		EWeatherPreset P = Preset == EWeatherPreset::RandomDay ? RandomBase : Preset;
		// W1: the preset scales the calibrated gustiness (WindClimate.h) and nudges the stability and the mixed layer.
		double Gustiness = 1.0, Overcast = 0.0, AirOffset = 0.0, Layer = 1.0;
		const double SpeedScale = Preset == EWeatherPreset::RandomDay ? RandomSpeedScale : 1.0;
		const double DirOffset = Preset == EWeatherPreset::RandomDay ? RandomDirectionOffset : 0.0;

		switch (P)
		{
		case EWeatherPreset::CalmMorning:
			W.Wind.SpeedKnots = 6.0 * Daily;
			W.Wind.FromDegrees = 150.0;
			// W1: light air is the gustiest and shiftiest relative to its speed (1.75 x the calibrated breeze).
			Gustiness = 1.75;
			W.Wind.ShiftDegrees = 20.0;
			W.Wind.ShiftPeriodSeconds = 240.0;
			W.Wind.PersistentShiftDegrees = 15.0;
			W.CloudCover = 0.1;
			W.CloudTopKm = 2.0;
			W.VisibilityKm = 12.0;
			W.FetchMeters = 3000.0;
			break;
		case EWeatherPreset::AfternoonBreeze:
			W.Wind.SpeedKnots = 13.0 * Daily;
			W.Wind.FromDegrees = 180.0;
			W.Wind.ShiftDegrees = 8.0;
			W.Wind.ShiftPeriodSeconds = 420.0;
			W.Wind.PersistentShiftDegrees = 8.0; // the afternoon breeze veering as it fills
			W.CloudCover = 0.3;
			W.CloudTopKm = 3.0;
			W.VisibilityKm = 25.0;
			W.FetchMeters = 6000.0;
			break;
		case EWeatherPreset::Overcast:
			W.Wind.SpeedKnots = 10.0;
			W.Wind.FromDegrees = 0.0;
			Gustiness = 0.6;
			Overcast = 0.8;
			W.Wind.ShiftDegrees = 5.0;
			W.Wind.ShiftPeriodSeconds = 600.0;
			W.Wind.PersistentShiftDegrees = 5.0;
			W.CloudCover = 0.95;
			W.CloudTopKm = 2.5;
			W.CloudDarkness = 0.35;
			W.VisibilityKm = 12.0;
			W.FetchMeters = 5000.0;
			break;
		case EWeatherPreset::Rain:
			W.Wind.SpeedKnots = 14.0;
			W.Wind.FromDegrees = 45.0;
			Gustiness = 1.25;
			Overcast = 0.9;
			AirOffset = -3.0; // rain-cooled air
			W.Wind.ShiftDegrees = 10.0;
			W.Wind.ShiftPeriodSeconds = 300.0;
			W.Wind.PersistentShiftDegrees = 6.0;
			W.CloudCover = 1.0;
			W.CloudTopKm = 4.0;
			W.CloudDarkness = 0.5;
			W.Rain = 0.6;
			W.VisibilityKm = 4.0;
			W.FetchMeters = 4000.0;
			// Rain hits (docs/rain-hits/): a chosen rate (SetRainRate: the Light rain and Steady rain skies). A light rain's
			// deck is paler and the far shore stays in sight: 12 km in a sprinkle, the preset's 4 km from 18 mm/h up.
			if (RainRateMmH >= 0.0)
			{
				W.Rain = FStormRain::Amount(RainRateMmH);
				const double Gloom = RainGloom(W.Rain);
				W.CloudDarkness = Lerp(0.3, 0.5, Gloom);
				W.VisibilityKm = Lerp(12.0, 4.0, Gloom);
				Gustiness = Lerp(0.7, 1.25, Gloom);
				AirOffset = Lerp(-1.0, -3.0, Gloom);
			}
			break;
		case EWeatherPreset::Thunderstorm:
		{
			// Before: a warm, light southerly. After: a light northwesterly as the cool outflow settles.
			const double After = SmoothStep(kOutflowDecays, kClear, T);
			W.Wind.SpeedKnots = Lerp(kAheadKnots, 7.0, After);
			W.Wind.FromDegrees = Lerp(kAheadFromDeg, 320.0, After);
			// Hot and deep before; the cold outflow over the warm water after (gusty, shifty, shallow).
			Gustiness = Lerp(0.75, 1.25, After);
			AirOffset = Lerp(2.0, 2.0 - kColdPoolDeltaC - 2.0, SmoothStep(kFrontArrives - 20.0, kRainStarts, T));
			Layer = Lerp(1.3, 0.6, After);
			W.Wind.ShiftDegrees = 8.0;
			W.FetchMeters = 5000.0;

			FStormSpec Spec;
			Spec.MoveDegrees = kStormFromDeg + 180.0;
			Spec.SpeedMs = StormFrontSpeed();
			Spec.ColdPoolDeltaC = kColdPoolDeltaC;
			Spec.ColdPoolDepthM = kColdPoolDepthM;
			Spec.BurstPeakMs = 10.0;
			ApplyStorm(W, T, 0.0, Spec, OriginX, OriginY);
			break;
		}
		case EWeatherPreset::Mistral:
		{
			W.StormClearing = SmoothStep(ClearingStarts, ClearingStarts + kClearingSeconds, T);
			const double Clr = W.StormClearing;
			W.Wind.SpeedKnots = kMistralKnots * Lerp(1.0, kMistralClearedEase, Clr);
			W.Wind.FromDegrees = std::isnan(PrevailingFromDeg) ? kMistralFromDeg : PrevailingFromDeg;
			W.Wind.ShiftDegrees = 6.0;
			W.Wind.ShiftPeriodSeconds = 300.0;
			W.Wind.PersistentShiftDegrees = 4.0;
			W.CloudCover = Lerp(0.88, 0.45, Clr);
			W.CloudTopKm = Lerp(1.6, 1.3, Clr);
			W.CloudDarkness = Lerp(0.5, 0.15, Clr);
			W.VisibilityKm = Lerp(6.5, 25.0, Clr);
			W.FetchMeters = 60000.0;
			W.WindSeaHsM = kMistralWindSeaHs;
			W.WindSeaTpS = kMistralWindSeaTp;
			W.SwellHsM = kMistralSwellHs;
			W.SwellTpS = kMistralSwellTp;
			W.SwellFromDeg = W.Wind.FromDegrees;
			break;
		}
		case EWeatherPreset::Hurricane:
			// docs/hurricane/: everything from the storm at the start (LocalizeHurricane, below; the game redoes it at the boat).
			W.Hurricane = HurricaneStorm;
			W.FetchMeters = 60000.0;
			W.Wind.ShiftDegrees = 5.0;
			W.Wind.ShiftPeriodSeconds = 300.0;
			W.Wind.PersistentShiftDegrees = 0.0;   // the storm's own turning is the persistent shift
			break;
		case EWeatherPreset::ClearMistral:
			W.Wind.SpeedKnots = kClearMistralKnots;
			W.Wind.FromDegrees = std::isnan(PrevailingFromDeg) ? kMistralFromDeg : PrevailingFromDeg;
			W.Wind.ShiftDegrees = 6.0;
			W.Wind.ShiftPeriodSeconds = 300.0;
			W.Wind.PersistentShiftDegrees = 4.0;
			W.CloudCover = 0.03;
			W.CloudTopKm = 1.5;
			W.VisibilityKm = kClearMistralVisibilityKm;
			W.FetchMeters = 60000.0;
			W.WindSeaHsM = kClearMistralWindSeaHs;
			W.WindSeaTpS = kClearMistralWindSeaTp;
			W.SwellHsM = 0.6;
			W.SwellTpS = 7.0;
			W.SwellFromDeg = W.Wind.FromDegrees;
			break;
		default:
			break;
		}

		// W1: gust factor and puff timing from the station calibration for the month, hour and water; stability from the
		// air over the water (cloud keeps the air near its daily mean); the convective layer the puffs come down from.
		const double Air = Lerp(ClimateAirC(Month, W.HourOfDay, bCoast), 0.5 * (ClimateAirC(Month, 6.5, bCoast) + ClimateAirC(Month, 15.5, bCoast)), Overcast);
		W.Wind.GustIntensity = Gustiness * GustIntensityForFactor(ClimateGustFactor(Month, W.HourOfDay, bCoast));
		W.Wind.PuffIntensity = Gustiness * ClimatePuffStrength(Month, W.HourOfDay, bCoast);
		W.Wind.AirMinusWaterC = Air + AirOffset - ClimateWaterC(Month, bCoast);
		W.AirC = P == EWeatherPreset::Thunderstorm ? kStormAirC : Air;
		W.DewC = ClimateDewC(Month, bCoast);
		W.Wind.MixedLayerMeters = ClimateMixedLayerM(Month, W.HourOfDay, bCoast) * Layer * (1.0 - 0.5 * Overcast);
		W.Wind.ClimateAirMinusWaterC = ClimateAirC(Month, W.HourOfDay, bCoast) - ClimateWaterC(Month, bCoast);
		W.Wind.ClimateMixedLayerMeters = ClimateMixedLayerM(Month, W.HourOfDay, bCoast);
		W.Wind.PuffIntervalSeconds = 60.0 * ClimatePuffMinutes(Month, W.HourOfDay, bCoast);

		if (P == EWeatherPreset::Mistral)
		{
			// The mistral's own air, not the Texas month's: the gust factor outright (32 gusting 40), the puffs steady.
			W.Wind.GustIntensity = GustIntensityForFactor(kMistralGustKnots / kMistralKnots);
			W.Wind.PuffIntensity = kMistralPuff;
			W.AirC = kMistralAirC;
			W.DewC = kMistralDewC;
			W.Wind.AirMinusWaterC = kMistralAirC - kMistralWaterC;
			W.Wind.MixedLayerMeters = kMistralMixedLayerM;
			W.Wind.ClimateAirMinusWaterC = W.Wind.AirMinusWaterC; // the puffs are given for this air: no stability rescale
			W.Wind.ClimateMixedLayerMeters = kMistralMixedLayerM;
			W.Wind.PuffIntervalSeconds = 60.0 * kMistralPuffMinutes;
		}
		if (P == EWeatherPreset::ClearMistral)
		{
			W.Wind.GustIntensity = GustIntensityForFactor(kClearMistralGustKnots / kClearMistralKnots);
			W.Wind.PuffIntensity = kMistralPuff;
			W.AirC = kClearMistralAirC;
			W.DewC = kClearMistralDewC;
			W.Wind.AirMinusWaterC = kClearMistralAirC - kMistralWaterC;
			W.Wind.MixedLayerMeters = kMistralMixedLayerM;
			W.Wind.ClimateAirMinusWaterC = W.Wind.AirMinusWaterC;
			W.Wind.ClimateMixedLayerMeters = kMistralMixedLayerM;
			W.Wind.PuffIntervalSeconds = 60.0 * kMistralPuffMinutes;
		}
		if (P == EWeatherPreset::Hurricane)
		{
			// docs/hurricane/: tropical air (the gusts are the storm's: LocalizeHurricane sets them from FHurricane's factor).
			W.Wind.PuffIntensity = kHurricanePuff;
			W.AirC = kHurricaneAirC;
			W.DewC = kHurricaneDewC;
			W.Wind.AirMinusWaterC = kHurricaneAirC - kHurricaneWaterC;
			W.Wind.MixedLayerMeters = kHurricaneMixedLayerM;
			W.Wind.ClimateAirMinusWaterC = W.Wind.AirMinusWaterC;
			W.Wind.ClimateMixedLayerMeters = kHurricaneMixedLayerM;
			W.Wind.PuffIntervalSeconds = 60.0 * kHurricanePuffMinutes;
			W.LocalizeHurricane(OriginX, OriginY, T);
		}
		FillSky(P, T, W, SunsetHour);
		if (P == EWeatherPreset::Mistral) ApplySquall(W, T, W.Wind.FromDegrees);
		W.Wind.SpeedKnots *= SpeedScale;
		W.Wind.FromDegrees = std::fmod(W.Wind.FromDegrees + DirOffset + 360.0, 360.0);
		return W;
	}

	void FWeatherSystem::ApplyStorm(FWeatherState& W, double T, double Shift, const FStormSpec& Spec, double OX, double OY)
	{
		// Storm time: the preset's timeline (the front reaches the start at kFrontArrives), shifted on a real day and
		// stretched after the front to the real storm's length.
		const double Scale = std::max(Spec.TimeScale, 1.0);
		const double Ts = T - Shift <= kFrontArrives ? T - Shift : kFrontArrives + (T - Shift - kFrontArrives) / Scale;
		const double Move = Spec.MoveDegrees, Speed = Spec.SpeedMs;
		W.Front.bActive = true;
		W.Front.MoveDegrees = Move;
		W.Front.SpeedMs = Speed;
		W.Front.StartTime = Shift;
		W.Front.StartX = OX - std::cos(Move * kDegToRad) * Speed * kFrontArrives;
		W.Front.StartY = OY - std::sin(Move * kDegToRad) * Speed * kFrontArrives;
		// W5b: the cold pool's own flow behind the head, and the microburst in the core.
		W.Front.OutflowKnots = FColdPool::kOutflowRatio * Speed / kKnot;
		W.Front.ColdPoolDeltaC = Spec.ColdPoolDeltaC;
		W.Front.ColdPoolDepthM = Spec.ColdPoolDepthM;
		W.Front.Burst.PeakOutflowMs = Spec.BurstPeakMs;
		W.Front.Burst.PeakRadiusM = 1200.0;
		W.Front.Burst.PeakHeightM = 50.0;
		W.Front.BurstBehindM = 1500.0;
		W.Front.BurstStartTime = Shift + kFrontArrives - 60.0;
		W.Front.BurstHoldSeconds = 240.0 * std::min(Scale, 2.5);
		W.Front.OutflowFromDegrees = std::fmod(Move + 180.0, 360.0);
		W.Front.OutflowGustIntensity = 0.2;
		W.Front.DecayStartTime = Shift + kFrontArrives + (kOutflowDecays - kFrontArrives) * Scale;
		W.Front.DecaySeconds = 120.0 * Scale;

		const double Build = SmoothStep(0.0, kFrontArrives, Ts);
		const double Clearing = SmoothStep(kClearingStarts, kClear, Ts);
		W.CloudTopKm = std::max(W.CloudTopKm, Lerp(Lerp(4.0, 12.0, Build), 6.0, Clearing));
		W.StormBuild = Build;
		W.StormClearing = Clearing;
		W.BaseCloudCover = W.CloudCover;
		W.BaseCloudDarkness = W.CloudDarkness;
		W.BaseVisibilityKm = W.VisibilityKm;
		// W5b: rain from the core's position (FStormRain, or the radar on a real day), easing as the storm dies; W.Rain is
		// what falls at the start.
		W.bStormRain = true;
		W.StormRainScale = 1.0 - SmoothStep(kOutflowDecays - 40.0, kClearingStarts, Ts);
		W.Rain = W.RainAt(OX, OY, T);
		// W8: darkness, cover and visibility at the start from the front's distance (the game redoes them at the camera).
		W.LocalizeStorm(OX, OY, T);

		if (Ts < kFrontArrives - 20.0) W.Storm = EStormPhase::Building;
		else if (Ts < kRainStarts) W.Storm = EStormPhase::GustFront;
		else if (Ts < kClearingStarts) W.Storm = EStormPhase::Rain;
		else if (Ts < kClear) W.Storm = EStormPhase::Clearing;
		else W.Storm = EStormPhase::Clear;
		W.StormDirectionDeg = std::fmod(Move + 180.0, 360.0);
		W.StormDistanceKm = (Speed * (kFrontArrives - Ts) + kCellBehindFront) / 1000.0;
	}

	void FWeatherSystem::ApplySquall(FWeatherState& W, double T, double FromDeg) const
	{
		// Rain everywhere from the deck, and the line's rain on its front (both stop as it clears).
		W.bStormRain = true;
		W.bSquall = true;
		W.BaseRainMmPerHour = kMistralRainMmPerHour;
		W.StormRainScale = 1.0 - W.StormClearing;
		W.BaseCloudCover = W.CloudCover;
		W.BaseCloudDarkness = W.CloudDarkness;
		W.BaseVisibilityKm = W.VisibilityKm;
		if (SquallArrives < 0.5 * kNever)
		{
			const double Speed = SquallFrontSpeed();
			const double Move = std::fmod(FromDeg + 180.0, 360.0);
			FGustFront& F = W.Front;
			F.bActive = true;
			F.MoveDegrees = Move;
			F.SpeedMs = Speed;
			// Arriving means the squall's wind is on her: the line's soft edge (LeadingEdgeMeters) has passed the point.
			const double Reach = Speed * kSquallLeadSeconds - kSquallEdgeMeters;
			F.StartTime = SquallArrives - kSquallLeadSeconds;
			F.StartX = SquallX - std::cos(Move * kDegToRad) * Reach;
			F.StartY = SquallY - std::sin(Move * kDegToRad) * Reach;
			F.OutflowKnots = kSquallOutflowKnots;
			F.OutflowFromDegrees = FromDeg;
			F.OutflowGustIntensity = kSquallGustIntensity;
			F.LeadingEdgeMeters = kSquallEdgeMeters;
			F.ColdPoolDeltaC = kSquallDeltaC;
			F.ColdPoolDepthM = kSquallDepthM;
			F.Burst.PeakOutflowMs = 0.0; // a shower line in a gale: no microburst
			F.DecayStartTime = std::min(SquallArrives + kSquallHoldSeconds, ClearingStarts);
			F.DecaySeconds = 0.6 * kClearingSeconds;
			const double Ends = std::min(SquallArrives + kSquallHoldSeconds, ClearingStarts) + kClearingSeconds;
			if (T < SquallArrives - 120.0) W.Storm = EStormPhase::None;
			else if (T < SquallArrives) W.Storm = EStormPhase::Building;
			else if (T < F.DecayStartTime) W.Storm = EStormPhase::GustFront;
			else if (T < Ends) W.Storm = EStormPhase::Clearing;
			else W.Storm = EStormPhase::Clear;
			W.StormDirectionDeg = FromDeg;
			W.StormDistanceKm = std::max(Speed * (SquallArrives - T), 0.0) / 1000.0;
		}
		W.Rain = W.RainAt(SquallX, SquallY, T);
		W.LocalizeStorm(SquallX, SquallY, T);
	}

	double FWeatherState::RainRateAt(double X, double Y, double Z, double FrontTime) const
	{
		// docs/hurricane/: the storm rains where its eyewall, bands and overcast are (the game keeps its T0 on the sim clock).
		if (Hurricane.bActive) return Hurricane.RainRateAt(X, Y, FrontTime);
		if (!bStormRain) return Rain >= 1.0 ? 50.0 : 50.0 * Rain * Rain; // the inverse of FStormRain::Amount
		// A real day's storm rains where the radar saw rain, moved with the start like the front.
		if (Day && Day->HasRadar())
		{
			const double R = Day->RadarRate(X - RadarOffsetX, Y - RadarOffsetY, DayStartHour + FrontTime / 3600.0);
			if (R >= 0.0) return R;
		}
		if (bSquall)
		{
			const double Line = Front.bActive ? Squall.RateAt(Front.DistanceAhead(X, Y, FrontTime)) : 0.0;
			return (BaseRainMmPerHour + Line) * StormRainScale;
		}
		if (!Front.bActive || StormRainScale <= 0.0) return 0.0;
		return FStormRain::RateAt(Front.DistanceAhead(X, Y, FrontTime), Z, Front.AlongFront(X, Y)) * StormRainScale;
	}

	double FWeatherState::RainAt(double X, double Y, double FrontTime) const
	{
		return bStormRain ? FStormRain::Amount(RainRateAt(X, Y, 0.0, FrontTime)) : Rain;
	}

	void FWeatherState::LocalizeStorm(double X, double Y, double FrontTime)
	{
		if (bSquall)
		{
			// The squall's dark base comes over in the last two kilometres before its front; inside the line the rain closes
			// the visibility in. The day's deck (Base*, already broken up as it clears) is the rest.
			const double D = Front.bActive ? Front.DistanceAhead(X, Y, FrontTime) : 1e9;
			const double Near = Front.bActive ? (1.0 - SmoothStep(0.0, 2500.0, D)) * StormRainScale : 0.0;
			const double In = Front.bActive ? Squall.Inside(D) * StormRainScale : 0.0;
			CloudCover = Lerp(BaseCloudCover, 0.98, Near);
			CloudDarkness = Lerp(BaseCloudDarkness, 0.8, std::max(0.6 * Near, In));
			VisibilityKm = std::min(BaseVisibilityKm, Lerp(BaseVisibilityKm, 2.0, In));
			return;
		}
		if (!Front.bActive || !bStormRain) return;
		// W8: the storm's gloom comes with its shelf, not with its timeline: ahead of the front the sun shines (the direct
		// light is FWeatherMap::SunTransmittance's), and the sky darkens as the shelf covers more of it overhead. Before
		// W8 this followed the clock at the start, so a front 7 km off (-SailingStormDelay) already had the boat in gloom.
		const double D = Front.DistanceAhead(X, Y, FrontTime);
		const double Over = StormBuild * FStormShape::Overhead(D);
		CloudCover = std::max(BaseCloudCover, Lerp(Lerp(0.35, 0.95, Over), 0.4, StormClearing));
		CloudDarkness = std::max(BaseCloudDarkness, Lerp(Lerp(0.1, 0.85, Over), 0.15, StormClearing));
		// The air thickens as the front's dust and spray arrive (about 30 s before it to 20 s after, at its speed).
		const double FrontHere = 1.0 - SmoothStep(-20.0 * Front.SpeedMs, 30.0 * Front.SpeedMs, D);
		// Storm look 3 (docs/storm-look/): through the core's rain to half a mile (FStormRain::VisibilityKm).
		const double Visibility = Lerp(FStormRain::VisibilityKm(Lerp(25.0, 10.0, FrontHere), Rain), 20.0, StormClearing);
		VisibilityKm = std::min(BaseVisibilityKm, Visibility);
		// Under the rain (the core, or a real day's radar) it is dark whatever the shelf is doing.
		CloudDarkness = std::max(CloudDarkness, 0.85 * Rain);
	}

	void FWeatherState::LocalizeHurricane(double X, double Y, double T, double SeaCapM)
	{
		if (!Hurricane.bActive) return;
		const FHurricane& H = Hurricane;
		H.WindKnotsFrom(X, Y, T, Wind.SpeedKnots, Wind.FromDegrees);
		Wind.GustIntensity = GustIntensityForFactor(H.GustFactorAt(X, Y, T));
		// Rain where the bands and the eyewall are: the storm's own map, so the rain curtains and the deck read it too.
		bStormRain = true;
		bSquall = false;
		StormRainScale = 1.0;
		Rain = FStormRain::Amount(H.RainRateAt(X, Y, T));
		const double Deck = H.DeckPresence(X, Y, T);
		const double Wet = std::max(H.BandPresence(X, Y, T), H.EyewallPresence(X, Y, T));
		CloudCover = std::max(0.25, Deck);
		CloudTopKm = 12.0;
		CloudDarkness = Clamp(0.3 + 0.55 * Wet + 0.1 * Deck, 0.0, 0.9);
		VisibilityKm = FStormRain::VisibilityKm(kHurricaneClearKm, Rain);
		BaseCloudCover = CloudCover;
		BaseCloudDarkness = CloudDarkness;
		BaseVisibilityKm = VisibilityKm;
		Storm = EStormPhase::None;   // not the thunderstorm's phases (the HUD names the storm's zone instead)
		double R, Bearing;
		H.Polar(X, Y, T, R, Bearing);
		StormDirectionDeg = std::fmod(Bearing * kRadToDeg + 180.0 + 360.0, 360.0);
		StormDistanceKm = R / 1000.0;
		// The sea: the storm's wind sea and swell under the cap, rounded (the FFT ocean reconfigures on a change).
		double WHs, WTp, SHs, STp, SFrom;
		H.SeaAt(X, Y, T, SeaCapM, WHs, WTp, SHs, STp, SFrom);
		WindSeaHsM = RoundTo(WHs, 0.25);
		WindSeaTpS = RoundTo(WTp, 0.5);
		SwellHsM = RoundTo(SHs, 0.25);
		SwellTpS = RoundTo(STp, 0.5);
		SwellFromDeg = std::fmod(RoundTo(SFrom, 5.0), 360.0);
	}

	double FWeatherState::AirTempAt(double X, double Y, double FrontTime) const
	{
		return AirC - Front.TemperatureDropAt(X, Y, FrontTime);
	}

	void FWeatherSystem::ApplyToWind(const FWeatherState& State, FWindField& Wind, double T, double AnchorX, double AnchorY)
	{
		Wind.SetParamsAt(State.Wind, T, AnchorX, AnchorY);
		Wind.SetFront(State.Front);
		Wind.SetHurricane(State.Hurricane);
	}
}
