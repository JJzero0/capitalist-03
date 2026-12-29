#pragma once

#include "src/globe/GlobeNavGraph.h"
#include "src/core/ParallelFor.h"
#include "src/simulation/Calendar.h"
#include "src/simulation/SimulationTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <string>
#include <vector>

namespace capitalist::planet::climate
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

enum OverlayMode : int
{
	OVERLAY_OFF = 0,
	OVERLAY_TEMP = 1,
	OVERLAY_MOISTURE = 2,
	OVERLAY_BIOME = 3,
	OVERLAY_SWING = 4
};

enum BiomeId : uint8_t
{
	BIOME_OCEAN = 0,
	BIOME_ICE = 1,
	BIOME_TUNDRA = 2,
	BIOME_BOREAL = 3,
	BIOME_TEMPERATE_FOREST = 4,
	BIOME_STEPPE = 5,
	BIOME_DESERT = 6,
	BIOME_SAVANNA = 7,
	BIOME_RAINFOREST = 8,
	BIOME_ALPINE = 9
};

inline const char* biome_name(uint8_t b)
{
	switch (b)
	{
		case BIOME_OCEAN: return "Ocean";
		case BIOME_ICE: return "Ice / Polar";
		case BIOME_TUNDRA: return "Tundra";
		case BIOME_BOREAL: return "Boreal Forest";
		case BIOME_TEMPERATE_FOREST: return "Temperate Forest";
		case BIOME_STEPPE: return "Grassland / Steppe";
		case BIOME_DESERT: return "Desert";
		case BIOME_SAVANNA: return "Savanna";
		case BIOME_RAINFOREST: return "Tropical Rainforest";
		case BIOME_ALPINE: return "Alpine / High Mtn";
		default: return "Unknown";
	}
}

struct ClimateColor
{
	float r = 0.0f;
	float g = 0.0f;
	float b = 0.0f;
	float a = 0.0f;
};

struct EraParams
{
	double he_year = 12025.0;
	double cycle_kyr = 94.025;          // position in master glacial cycle (kyr)
	double master_period_kyr = 100.0;   // planet's master glacial cycle length (kyr)
	double sea_level_m = 0.0;           // relative to planet's reference datum in meters
	double sea_level_delta_bump = 0.0;  // shift in normalized 0..1 bump space
	double temp_offset_c = 0.0;         // global mean temperature anomaly vs reference datum
	double natural_temp_offset_c = 0.0; // orbital/natural anomaly (excluding external forcing)
	double external_forcing_c = 0.0;    // separate anthropogenic/greenhouse forcing channel
	double obliquity_delta_deg = 0.0;   // 41k-yr axial tilt modulation vs reference datum (deg)
	double moisture_mult = 1.0;         // global precipitation scaling (Clausius-Clapeyron)
	double precession_monsoon_index = 0.0; // -1 (S. humid) .. +1 (N. humid) from 21k-yr precession
	double subtropical_humid_north = 0.0;  // Northern subtropical monsoon boost (0..0.34)
	double subtropical_humid_south = 0.0;  // Southern subtropical monsoon boost (0..0.34)
	double ice_sheet_shift_deg = 0.0;   // equatorward expansion of polar ice caps (deg)
	bool has_climate_cycle = true;
	const char* era_name = "Interglacial Plateau";
};

// Generic, deterministic nested-wave orbital climate profile derived solely from
// .sc astronomy + heightmap statistics (zero hardcoded Earth history lookup tables).
struct PlanetClimateProfile
{
	uint64_t seed = 0;
	uint64_t input_climate_seed = 0;     // user/session climate noise seed (0 = .sc-only default)
	double master_period_kyr = 100.0;    // ~100k yr asymmetric glacial sawtooth
	double tilt_period_kyr = 41.0;       // ~41k yr obliquity (tilt) cycle
	double precession_period_kyr = 21.0; // ~21k yr hemispheric precession/monsoon cycle
	double window_start_kyr = 80.0;      // -2000 HE maps to 80% of master cycle (late thaw -> golden window)
	double baseline_he_year = 12025.0;   // reference datum anchor (sea_level_m = 0, temp_offset = 0)

	double ocean_share = 0.70;
	double water_scale = 1.0;
	double glacial_depth_c = 8.5;
	double interglacial_peak_c = 0.85;
	double tilt_temp_amp_c = 0.55;
	double tilt_obliquity_amp_deg = 1.5;
	double monsoon_temp_amp_c = 0.42;
	double monsoon_belt_amp = 0.30;
	double ripple_amp_c = 1.0;
	double elev_span_m = 19800.0;
	double ice_lag_kyr = 3.2;
	bool is_tidally_locked = false;
	bool active = true;

	// Separate external/greenhouse forcing channel (0.0 on natural orbit; hook for future industry/CO2)
	double external_forcing_c = 0.0;

	// Deterministic phase offsets
	double tilt_phase_kyr = 79.0;
	double prec_phase_kyr = 78.5;
	double prec2_phase_kyr = 70.0;
	double ripple_p0 = 0.4;
	double ripple_p1 = 2.1;
	double ripple_p2 = 1.0;
	double ripple_p3 = 0.7;

	// Anchors at baseline_he_year so modern datum aligns seamlessly with baked baseline
	double baseline_natural_temp_c = 0.0;
	double baseline_obliquity_delta_deg = 0.0;
	double baseline_sea_raw_m = 0.0;

	static constexpr int kSeaLutN = 800;
	std::vector<double> sea_lut_m;

	static uint64_t splitmix64(uint64_t x)
	{
		x += 0x9e3779b97f4a7c15ULL;
		x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
		x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
		return x ^ (x >> 31);
	}

	static double u64_to_unit(uint64_t x)
	{
		return static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
	}

	static double clampd_local(double v, double lo, double hi)
	{
		return std::max(lo, std::min(hi, v));
	}

	double wrap_kyr(double k) const
	{
		const double p = std::max(1.0, master_period_kyr);
		double w = std::fmod(k, p);
		if (w < 0.0) w += p;
		return w;
	}

	double he_to_kyr(double he_year) const
	{
		return window_start_kyr + (he_year + 2000.0) * 0.001;
	}

	double kyr_to_he(double cycle_kyr) const
	{
		return (cycle_kyr - window_start_kyr) * 1000.0 - 2000.0;
	}

	static uint64_t parse_climate_seed_string(const std::string& raw)
	{
		std::size_t s = 0;
		while (s < raw.size() && (raw[s] == ' ' || raw[s] == '\t' || raw[s] == '\r' || raw[s] == '\n')) ++s;
		std::size_t e = raw.size();
		while (e > s && (raw[e - 1] == ' ' || raw[e - 1] == '\t' || raw[e - 1] == '\r' || raw[e - 1] == '\n')) --e;
		if (s >= e) return 0ULL;

		// Parse pure unsigned decimal integer directly when possible
		bool all_digits = true;
		uint64_t val = 0;
		for (std::size_t i = s; i < e; ++i)
		{
			if (raw[i] < '0' || raw[i] > '9') { all_digits = false; break; }
			val = val * 10ULL + static_cast<uint64_t>(raw[i] - '0');
		}
		if (all_digits) return val;

		// Arbitrary text seed -> FNV-1a 64-bit hash (never returns 0 for non-empty text)
		uint64_t h = 0xcbf29ce484222325ULL;
		for (std::size_t i = s; i < e; ++i)
		{
			h ^= static_cast<unsigned char>(raw[i]);
			h *= 0x100000001b3ULL;
		}
		return (h == 0ULL) ? 1ULL : h;
	}

	// Pure asymmetric master sawtooth parameterized on normalized cycle percent u in [0, 100):
	//   0..72:   slow glacial descent down to -glacial_depth_c
	//   72..83.5: rapid deglaciation thaw up to +interglacial_peak_c
	//   83.5..95: warm stable interglacial golden window gently easing to 0.0
	//   95..100: transition into next glacial descent
	double pure_sawtooth_c(double k) const
	{
		const double u = (wrap_kyr(k) / std::max(1.0, master_period_kyr)) * 100.0;
		if (u < 72.0)
		{
			const double t = u / 72.0;
			return -glacial_depth_c * std::pow(t, 1.35);
		}
		if (u < 83.5)
		{
			const double t = std::pow((u - 72.0) / 11.5, 1.80);
			const double s = t * t * (3.0 - 2.0 * t);
			return -glacial_depth_c + (glacial_depth_c + interglacial_peak_c) * s;
		}
		if (u < 95.0)
		{
			const double t = (u - 83.5) / 11.5;
			return interglacial_peak_c * (1.0 - std::pow(t, 1.35));
		}
		return 0.0;
	}

	double raw_tilt_wave(double k) const
	{
		if (is_tidally_locked || tilt_period_kyr <= 1.0) return 0.0;
		return std::sin(2.0 * kPi * (k - tilt_phase_kyr) / tilt_period_kyr);
	}

	double raw_precession_wave(double k) const
	{
		if (is_tidally_locked || precession_period_kyr <= 1.0) return 0.0;
		const double w1 = std::sin(2.0 * kPi * (k - prec_phase_kyr) / precession_period_kyr);
		const double w2 = std::sin(2.0 * kPi * (k - prec2_phase_kyr) / (precession_period_kyr * 0.90476));
		return clampd_local(0.76 * w1 + 0.24 * w2, -1.0, 1.0);
	}

	double raw_ripples_c(double k) const
	{
		return ripple_amp_c * (
			0.36 * std::sin(2.0 * kPi * k / 1.85 + ripple_p0) +
			0.22 * std::sin(2.0 * kPi * k / 1.15 + ripple_p1) +
			0.14 * std::sin(2.0 * kPi * k / 3.40 + ripple_p2) +
			0.09 * std::sin(2.0 * kPi * k / 0.72 + ripple_p3)
		);
	}

	double raw_natural_temp_c(double k) const
	{
		return pure_sawtooth_c(k)
			+ tilt_temp_amp_c * raw_tilt_wave(k)
			+ monsoon_temp_amp_c * raw_precession_wave(k)
			+ raw_ripples_c(k);
	}

	double sample_sea_raw_m(double k) const
	{
		if (sea_lut_m.size() < static_cast<std::size_t>(kSeaLutN + 1)) return 0.0;
		const double w = wrap_kyr(k);
		const double pos = (w / std::max(1.0, master_period_kyr)) * static_cast<double>(kSeaLutN);
		const int i0 = std::clamp(static_cast<int>(std::floor(pos)), 0, kSeaLutN);
		const int i1 = std::min(kSeaLutN, i0 + 1);
		const double f = pos - static_cast<double>(i0);
		return sea_lut_m[static_cast<std::size_t>(i0)] * (1.0 - f) + sea_lut_m[static_cast<std::size_t>(i1)] * f;
	}

	void bake(const PlanetConfig& config, double in_ocean_share, double in_obliquity_deg, double in_eccentricity)
	{
		ocean_share = clampd_local(in_ocean_share, 0.0, 1.0);
		is_tidally_locked = config.is_tidally_locked;
		active = (config.atmosphere_pressure <= 0.0 || config.atmosphere_pressure >= 0.02);
		input_climate_seed = config.climate_seed;

		// Deterministic hash purely from .sc identity & astronomy + optional session climate_seed
		uint64_t h = 0xcbf29ce484222325ULL;
		for (unsigned char ch : config.body_name)
		{
			h ^= static_cast<uint64_t>(ch);
			h *= 0x100000001b3ULL;
		}
		h ^= splitmix64(static_cast<uint64_t>(std::llround(config.radius_km * 10.0)));
		h ^= splitmix64(static_cast<uint64_t>(std::llround(in_obliquity_deg * 100.0)));
		h ^= splitmix64(static_cast<uint64_t>(std::llround(config.atmosphere_pressure * 1000.0)));
		if (input_climate_seed != 0ULL)
		{
			h ^= splitmix64(input_climate_seed ^ 0x517cc1b727220a95ULL);
		}
		seed = splitmix64(h);

		const double r0 = u64_to_unit(splitmix64(seed + 1));
		const double r1 = u64_to_unit(splitmix64(seed + 2));
		const double r2 = u64_to_unit(splitmix64(seed + 3));
		const double r3 = u64_to_unit(splitmix64(seed + 4));
		const double r4 = u64_to_unit(splitmix64(seed + 5));
		const double r5 = u64_to_unit(splitmix64(seed + 6));
		const double r6 = u64_to_unit(splitmix64(seed + 7));
		const double r7 = u64_to_unit(splitmix64(seed + 8));
		const double r8 = u64_to_unit(splitmix64(seed + 9));

		// Orbital periods (~100k master, ~41k tilt, ~21k precession) gently varied per planet seed
		master_period_kyr = 94.0 + 12.0 * r0;
		tilt_period_kyr = master_period_kyr * (0.385 + 0.05 * r1);
		precession_period_kyr = master_period_kyr * (0.195 + 0.03 * r2);

		// Anchor playable 15k-yr window at 80% of master cycle (late rapid thaw -> golden window)
		window_start_kyr = 0.80 * master_period_kyr;
		baseline_he_year = 12025.0;

		// Physical Milankovitch phase alignment: deglaciation is triggered by high tilt + precession insolation
		tilt_phase_kyr = (0.79 + (r3 - 0.5) * 0.025) * master_period_kyr;
		prec_phase_kyr = (0.805 + (r4 - 0.5) * 0.015) * master_period_kyr;
		prec2_phase_kyr = prec_phase_kyr - 0.015 * master_period_kyr;

		ripple_p0 = 2.0 * kPi * r5;
		ripple_p1 = 2.0 * kPi * r6;
		ripple_p2 = 2.0 * kPi * r7;
		ripple_p3 = 2.0 * kPi * r8;

		// Physical forcing amplitudes from .sc + heightmap ocean share
		const double ecc_factor = clampd_local(0.75 + (in_eccentricity / 0.0167) * 0.25, 0.70, 1.65);
		const double obl_factor = is_tidally_locked ? 0.0 : clampd_local(in_obliquity_deg / 23.44, 0.25, 1.75);
		// Worlds with substantial oceans amplify glacial cooling via polar ice-albedo feedback
		const double ice_albedo_factor = 0.52 + 0.48 * clampd_local(ocean_share / 0.65, 0.0, 1.15);
		water_scale = clampd_local(ocean_share / 0.70, 0.06, 1.15);

		glacial_depth_c = (is_tidally_locked ? 4.2 : 8.5) * ecc_factor * ice_albedo_factor;
		interglacial_peak_c = 0.85 * ecc_factor * (0.65 + 0.35 * ice_albedo_factor);
		tilt_temp_amp_c = 0.50 * obl_factor;
		tilt_obliquity_amp_deg = is_tidally_locked ? 0.0 : clampd_local(1.4 * obl_factor, 0.4, 3.2);
		monsoon_temp_amp_c = is_tidally_locked ? 0.0 : (0.40 * std::sqrt(obl_factor));
		monsoon_belt_amp = is_tidally_locked ? 0.0 : clampd_local(0.28 * (0.55 + 0.45 * water_scale) * std::sqrt(obl_factor), 0.12, 0.36);
		ripple_amp_c = active ? 0.85 : 0.25;

		// Surface gravity scaling for bump-heightmap meters span (~19,800 m on 1g Earth-like worlds)
		double g_rel = 1.0;
		if (config.mass_earth > 0.01 && config.radius_km > 100.0)
		{
			const double r_rel = config.radius_km / 6371.0;
			g_rel = config.mass_earth / (r_rel * r_rel);
		}
		elev_span_m = 19800.0 / clampd_local(std::sqrt(std::max(0.1, g_rel)), 0.65, 1.85);
		ice_lag_kyr = 2.0 * (master_period_kyr / 100.0);

		// Precompute periodic lagged ice-sheet -> sea-level LUT over one full master cycle
		sea_lut_m.assign(static_cast<std::size_t>(kSeaLutN + 1), 0.0);
		const double step_kyr = master_period_kyr / static_cast<double>(kSeaLutN);
		const double alpha = clampd_local(step_kyr / std::max(0.2, ice_lag_kyr), 0.005, 0.5);
		double ice_sea = -15.0 * water_scale;
		for (int pass = 0; pass < 2; ++pass)
		{
			for (int i = 0; i <= kSeaLutN; ++i)
			{
				const double k = static_cast<double>(i) * step_kyr;
				const double temp = raw_natural_temp_c(k);
				const double target = (temp >= 0.0)
					? std::min(12.0, temp * 4.2) * water_scale
					: std::max(-115.0, temp * 11.5) * water_scale;
				ice_sea += (target - ice_sea) * alpha;
				if (pass == 1)
				{
					sea_lut_m[static_cast<std::size_t>(i)] = ice_sea;
				}
			}
		}

		// Anchor baseline at baseline_he_year (12025 HE) so datum has 0 m sea delta & 0 C offset
		const double k_base = he_to_kyr(baseline_he_year);
		baseline_natural_temp_c = raw_natural_temp_c(k_base);
		baseline_obliquity_delta_deg = tilt_obliquity_amp_deg * raw_tilt_wave(k_base);
		baseline_sea_raw_m = sample_sea_raw_m(k_base);
	}

	EraParams evaluate(double he_year) const
	{
		EraParams ep;
		ep.he_year = he_year;
		ep.master_period_kyr = master_period_kyr;
		ep.has_climate_cycle = active;
		if (!active)
		{
			ep.era_name = "Airless Baseline";
			return ep;
		}

		const double k = he_to_kyr(he_year);
		const double w = wrap_kyr(k);
		const double u_pct = (w / std::max(1.0, master_period_kyr)) * 100.0;
		ep.cycle_kyr = w;

		ep.natural_temp_offset_c = raw_natural_temp_c(k) - baseline_natural_temp_c;
		ep.external_forcing_c = external_forcing_c;
		ep.temp_offset_c = ep.natural_temp_offset_c + ep.external_forcing_c;

		ep.obliquity_delta_deg = (tilt_obliquity_amp_deg * raw_tilt_wave(k)) - baseline_obliquity_delta_deg;

		// Sea level from lagged ice volume + optional immediate thermal expansion from external forcing
		ep.sea_level_m = (sample_sea_raw_m(k) - baseline_sea_raw_m) + ep.external_forcing_c * 2.2 * water_scale;
		ep.sea_level_delta_bump = ep.sea_level_m / std::max(1000.0, elev_span_m);

		// Clausius-Clapeyron global precipitation scaling
		ep.moisture_mult = clampd_local(1.0 + 0.036 * ep.temp_offset_c, 0.72, 1.26);

		// Hemispheric subtropical monsoon penetration driven by 21k-yr precession (gated by warmth)
		ep.precession_monsoon_index = raw_precession_wave(k);
		const double warm_gate = clampd_local((ep.temp_offset_c + 2.4) / 2.8, 0.0, 1.0);
		ep.subtropical_humid_north = clampd_local(ep.precession_monsoon_index, 0.0, 1.0) * monsoon_belt_amp * warm_gate;
		ep.subtropical_humid_south = clampd_local(-ep.precession_monsoon_index, 0.0, 1.0) * monsoon_belt_amp * warm_gate;

		// Polar ice-cap equatorward shift coupled to ice volume & cooling
		const double ice_reservoir = 0.25 + 0.75 * water_scale;
		const double sea_term = (-ep.sea_level_m / std::max(15.0, 60.0 * water_scale)) * 9.5;
		const double cold_term = (-ep.temp_offset_c / 4.5) * 4.2;
		ep.ice_sheet_shift_deg = clampd_local((sea_term + cold_term) * ice_reservoir, -4.0, 22.0);

		// Planet-agnostic descriptive phase name from cycle state
		if (u_pct < 24.0)
		{
			ep.era_name = "Glacial Onset";
		}
		else if (u_pct < 72.0)
		{
			ep.era_name = "Deep Glacial";
		}
		else if (u_pct < 81.2)
		{
			ep.era_name = "Rapid Deglaciation";
		}
		else if (u_pct < 83.2)
		{
			ep.era_name = "Post-Glacial Thaw";
		}
		else if (u_pct < 95.0)
		{
			if (ep.temp_offset_c <= -0.55) ep.era_name = "Cool Oscillation";
			else if (monsoon_belt_amp > 0.05 && ep.subtropical_humid_north >= monsoon_belt_amp * 0.58 && ep.temp_offset_c >= 0.25) ep.era_name = "Climatic Optimum (N. Humid)";
			else if (monsoon_belt_amp > 0.05 && ep.subtropical_humid_south >= monsoon_belt_amp * 0.58 && ep.temp_offset_c >= 0.25) ep.era_name = "Climatic Optimum (S. Humid)";
			else if (ep.temp_offset_c >= 0.65) ep.era_name = "Warm Interglacial";
			else ep.era_name = "Interglacial Plateau";
		}
		else
		{
			ep.era_name = "Late Interglacial";
		}
		return ep;
	}
};

struct ClimateCell
{
	float lat_deg = 0.0f;
	float lon_deg = 0.0f;
	float land_frac = 0.0f;      // 0..1
	float raw_elev = 0.0f;       // raw mean_elev from heightmap (0..1) for live era sea-level checks
	float elev_km = 0.0f;        // estimated elevation above sea level (km)
	float roughness = 0.0f;      // 0..1 from NavTriangle::terrain_index
	float ocean_dist_km = 0.0f;  // approximate BFS distance to nearest ocean triangle
	float continentality = 0.0f; // 0 (coast/ocean) .. 1 (deep inland)
	float river_access = 0.0f;   // 0..1 local river/drainage presence
	float windward = 0.0f;       // -1 (rain shadow) .. +1 (windward wet slope)
	float monsoon_shadow = 0.0f; // 0..1 blocking by high equatorward barriers (e.g. Himalayas -> W. China)

	// Annual summaries (precomputed at modern baseline across orbital cycle)
	float mean_temp_c = 0.0f;
	float min_temp_c = 0.0f;
	float max_temp_c = 0.0f;
	float temp_swing_c = 0.0f;
	float mean_moisture = 0.0f;  // 0..1
	float min_moisture = 0.0f;
	float max_moisture = 0.0f;
	uint8_t biome = BIOME_OCEAN;

	// Precomputed static trigonometric / power terms (computed once in bake() to avoid per-frame pow/exp/sin)
	float base_temp_lat_term = 0.0f;     // -46.5 * sin(|lat|)^3.15
	float swing_amp_signed = 0.0f;       // hemi_sign * 21 * sin(|lat|)^0.9 * obl_scale * inland * ocean_damp
	float cos_lag_2pi = 1.0f;            // cos(2*pi*(lag_phase + 0.216))
	float sin_lag_2pi = 0.0f;            // sin(2*pi*(lag_phase + 0.216))
	float polar_dry = 0.0f;
	float supply_factor = 0.0f;          // coast_supply * orographic * monsoon_block
	float monsoon_summer_coeff = 0.0f;   // 0.55 * monsoon_lat * (1 - 0.5*cont) * land_frac * monsoon_block
	float river_boost = 0.0f;
	float subtropical_belt_w = 0.0f;     // planet-agnostic subtropical arid-belt monsoon sensitivity
	float glacial_lat_w = 0.0f;          // clamp((|lat| - 46) / 18, 0, 1)
	float cos_lat = 1.0f;
	float cos_lon = 1.0f;
	float sin_lon = 0.0f;
};

struct PreparedEval
{
	EraParams era;
	EraParams baseline_era;
	double p = 0.0;
	double sin_2pi_p = 0.0;
	double cos_2pi_p = 1.0;
	double ecc_c = 0.0;
	double lib_sin = 0.0;
	double lib_cos = 1.0;
	double obl_deg = 23.44;
	double obl_ratio = 1.0;
	double obl_era_scale = 1.0; // eff_obl / base_obl from 41k-yr obliquity wave
	double eff_sea = 0.5604;
	bool has_sea_shift = false;
	double era_elev_shift_km = 0.0;
	double base_equator_era_c = 27.5;
	double glacial_coeff = 0.0;
	double moisture_global_era = 1.0;
	double glacial_lat_thresh = 68.0;
};

struct SeasonalSample
{
	float temp_c = 0.0f;
	float moisture = 0.0f;       // 0..1 effective precipitation/wetness
	float snow_chance = 0.0f;    // 0..1 rough seasonal snowpack indicator
	bool is_land_era = false;    // true if above era-adjusted sea level
};

struct GlobeClimateField
{
	std::string body_name;
	int triangle_count = 0;
	double sea_level = 0.5604;
	double avg_edge_km = 100.0;

	// Effective planetary climate parameters derived from PlanetConfig (.sc) + heightmap
	double obliquity_deg = 23.44;
	double orbital_period_days = 365.25636;
	double orbital_eccentricity = 0.0167;
	double global_humidity_scale = 1.0;
	double base_equator_temp_c = 27.5;
	double ocean_share = 0.70;
	bool is_tidally_locked = false;

	PlanetClimateProfile profile;
	EraParams baseline_era_cache;
	std::vector<ClimateCell> cells;

	// Generic nested-wave paleoclimate profile (heightmap + .sc only, works on all planets)
	EraParams evaluate_era(double he_year) const
	{
		return profile.evaluate(he_year);
	}

	double effective_sea_level(double he_year) const
	{
		return clampd(sea_level + evaluate_era(he_year).sea_level_delta_bump, 0.0, 1.0);
	}

	bool is_valid_for(const nav::NavGraph& nav, uint64_t expected_climate_seed) const
	{
		return !cells.empty() &&
			triangle_count == nav.triangle_count &&
			body_name == nav.body_name &&
			std::abs(sea_level - nav.sea_level) < 1e-5 &&
			profile.input_climate_seed == expected_climate_seed;
	}

	bool is_valid_for(const nav::NavGraph& nav) const
	{
		return !cells.empty() &&
			triangle_count == nav.triangle_count &&
			body_name == nav.body_name &&
			std::abs(sea_level - nav.sea_level) < 1e-5;
	}

	static double clampd(double v, double lo, double hi)
	{
		return std::max(lo, std::min(hi, v));
	}

	static float clampf(float v, float lo, float hi)
	{
		return std::max(lo, std::min(hi, v));
	}

	static double lerpd(double a, double b, double t)
	{
		return a + (b - a) * t;
	}

	static ClimateColor lerp_color(const ClimateColor& a, const ClimateColor& b, float t)
	{
		const float k = clampf(t, 0.0f, 1.0f);
		return {
			a.r + (b.r - a.r) * k,
			a.g + (b.g - a.g) * k,
			a.b + (b.b - a.b) * k,
			a.a + (b.a - a.a) * k
		};
	}

	// Converts a CalendarDate to orbital day-of-year (1..366) on Earth or scaled phase [0, 1) on custom planets.
	double orbital_phase_from_date(const CalendarDate& date) const
	{
		const bool earth_like_year = std::abs(orbital_period_days - 365.25636) < 2.0;
		if (earth_like_year)
		{
			static const int kMonthStart[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
			std::int64_t dummy = 0;
			const auto civil = detail::civil_from_days(detail::split_unix_time(date.unix_time, dummy));
			const int m = std::clamp(civil.month, 1, 12);
			const int d = std::clamp(civil.day, 1, 31);
			const double doy = static_cast<double>(kMonthStart[m - 1] + (d - 1));
			return clampd(doy / 365.25, 0.0, 0.999999);
		}
		const double year_sec = std::max(1.0, orbital_period_days * 86400.0);
		double p = std::fmod(static_cast<double>(date.to_hunix_seconds()), year_sec) / year_sec;
		if (p < 0.0) p += 1.0;
		return p;
	}

	// Solar declination in degrees for orbital phase in [0, 1) where ~0.216 = March equinox, ~0.471 = June solstice.
	double solar_declination_deg(double orbital_phase) const
	{
		const double p = orbital_phase - std::floor(orbital_phase);
		// Shift so p=0.216 (Mar 20) crosses 0 rising, p=0.466 (Jun 21) peaks +obliquity, p=0.966 (Dec 21) troughs -obliquity
		return obliquity_deg * std::sin(2.0 * kPi * (p - 0.216));
	}

	static double prevailing_zonal_wind(double abs_lat_deg)
	{
		// +1.0 = blowing eastward (westerlies), -1.0 = blowing westward (trades / polar easterlies)
		if (abs_lat_deg < 28.0) return -1.0;
		if (abs_lat_deg < 58.0) return 1.0;
		return -0.7;
	}

	static uint8_t classify_biome_values(float land_frac, float elev_km, float mean_temp_c, float mean_moisture)
	{
		if (land_frac < 0.15f)
		{
			return BIOME_OCEAN;
		}
		if (elev_km > 3.1f && mean_temp_c < 4.0f)
		{
			return BIOME_ALPINE;
		}
		if (mean_temp_c < -8.0f)
		{
			return BIOME_ICE;
		}
		if (mean_temp_c < 1.5f)
		{
			return BIOME_TUNDRA;
		}
		if (mean_moisture < 0.24f)
		{
			return BIOME_DESERT;
		}
		if (mean_temp_c < 7.5f)
		{
			return (mean_moisture >= 0.36f) ? BIOME_BOREAL : BIOME_STEPPE;
		}
		if (mean_temp_c >= 20.5f)
		{
			if (mean_moisture >= 0.56f) return BIOME_RAINFOREST;
			if (mean_moisture >= 0.32f) return BIOME_SAVANNA;
			return BIOME_DESERT;
		}
		// Temperate zone (7.5 .. 20.5 C)
		if (mean_moisture >= 0.44f) return BIOME_TEMPERATE_FOREST;
		return BIOME_STEPPE;
	}

	static uint8_t classify_biome(const ClimateCell& c)
	{
		return classify_biome_values(c.land_frac, c.elev_km, c.mean_temp_c, c.mean_moisture);
	}

	double monsoon_belt_boost_for_cell(const ClimateCell& c, const EraParams& era) const
	{
		if (c.subtropical_belt_w <= 0.001f || c.land_frac < 0.1f) return 0.0;
		const double boost = (c.lat_deg >= 0.0f) ? era.subtropical_humid_north : era.subtropical_humid_south;
		return boost * static_cast<double>(c.subtropical_belt_w);
	}

	double monsoon_belt_delta_for_cell(const ClimateCell& c, const EraParams& era) const
	{
		return monsoon_belt_boost_for_cell(c, era) - monsoon_belt_boost_for_cell(c, baseline_era_cache);
	}

	bool is_land_at_era(const ClimateCell& c, const EraParams& era) const
	{
		if (std::abs(era.sea_level_delta_bump) < 1e-6)
		{
			return c.land_frac >= 0.15f;
		}
		const double eff_sea = clampd(sea_level + era.sea_level_delta_bump, 0.0, 1.0);
		// Allow shallow shelf triangles to emerge when sea level drops or submerge when sea rises
		return c.raw_elev >= static_cast<float>(eff_sea);
	}

	PreparedEval prepare_eval(double orbital_phase, double he_year = 12025.0) const
	{
		PreparedEval pe;
		pe.era = evaluate_era(he_year);
		pe.baseline_era = baseline_era_cache;
		pe.p = orbital_phase - std::floor(orbital_phase);
		const double ang = 2.0 * kPi * pe.p;
		pe.sin_2pi_p = std::sin(ang);
		pe.cos_2pi_p = std::cos(ang);
		pe.ecc_c = 65.0 * orbital_eccentricity * std::cos(2.0 * kPi * (pe.p - 0.01));
		if (is_tidally_locked)
		{
			const double lib_shift_rad = 2.0 * orbital_eccentricity * pe.sin_2pi_p;
			pe.lib_sin = std::sin(lib_shift_rad);
			pe.lib_cos = std::cos(lib_shift_rad);
		}
		const double eff_obl = is_tidally_locked ? 0.0 : clampd(obliquity_deg + pe.era.obliquity_delta_deg, 0.5, 89.0);
		pe.obl_deg = eff_obl;
		pe.obl_ratio = eff_obl / std::max(1.0, eff_obl);
		pe.obl_era_scale = (!is_tidally_locked && obliquity_deg > 0.01) ? (eff_obl / obliquity_deg) : 1.0;
		pe.eff_sea = clampd(sea_level + pe.era.sea_level_delta_bump, 0.0, 1.0);
		pe.has_sea_shift = (std::abs(pe.era.sea_level_delta_bump) >= 1e-6);
		pe.era_elev_shift_km = pe.era.sea_level_m * 0.001;
		pe.base_equator_era_c = base_equator_temp_c + pe.era.temp_offset_c;
		pe.glacial_coeff = (pe.era.ice_sheet_shift_deg > 0.0) ? (-0.42 * pe.era.ice_sheet_shift_deg) : 0.0;
		pe.moisture_global_era = global_humidity_scale * pe.era.moisture_mult;
		pe.glacial_lat_thresh = 68.0 - pe.era.ice_sheet_shift_deg;
		return pe;
	}

	SeasonalSample evaluate_cell_prepared(int tri_id, const PreparedEval& pe) const
	{
		SeasonalSample s;
		if (tri_id < 0 || tri_id >= triangle_count) return s;
		const ClimateCell& c = cells[tri_id];
		s.is_land_era = pe.has_sea_shift ? (c.raw_elev >= static_cast<float>(pe.eff_sea)) : (c.land_frac >= 0.15f);

		if (is_tidally_locked)
		{
			// cos(lon - lib) = cos(lon)*cos(lib) + sin(lon)*sin(lib)
			const double cos_sub = static_cast<double>(c.cos_lat) *
				(static_cast<double>(c.cos_lon) * pe.lib_cos + static_cast<double>(c.sin_lon) * pe.lib_sin);
			const double eff_elev_km = std::max(0.0, static_cast<double>(c.elev_km) - pe.era_elev_shift_km);
			const double temp = -45.0 + pe.era.temp_offset_c + 85.0 * clampd((cos_sub + 0.35) / 1.35, 0.0, 1.0) - 6.5 * eff_elev_km;
			const double moist = clampd(
				pe.moisture_global_era * (0.25 + 0.65 * clampd(cos_sub, 0.0, 1.0)) *
				(0.45 + 0.55 * (1.0 - c.continentality)) + 0.12 * c.river_access,
				0.0, 1.0);
			s.temp_c = static_cast<float>(temp);
			s.moisture = static_cast<float>(moist);
			s.snow_chance = clampf(static_cast<float>((1.5 - temp) / 4.5) * clampf(static_cast<float>((moist - 0.18) / 0.22), 0.0f, 1.0f), 0.0f, 1.0f);
			return s;
		}

		// sin(2*pi*(p - lag - 0.216)) = sin(2*pi*p)*cos(2*pi*(lag+0.216)) - cos(2*pi*p)*sin(2*pi*(lag+0.216))
		const double sin_season = pe.sin_2pi_p * static_cast<double>(c.cos_lag_2pi) - pe.cos_2pi_p * static_cast<double>(c.sin_lag_2pi);
		const double eff_decl_deg = pe.obl_deg * sin_season;
		const double season_norm = pe.obl_ratio * sin_season;

		const double eff_elev_km = std::max(0.0, static_cast<double>(c.elev_km) - pe.era_elev_shift_km);
		const double glacial_lat_cool = pe.glacial_coeff * static_cast<double>(c.glacial_lat_w);
		const double temp_c = pe.base_equator_era_c + static_cast<double>(c.base_temp_lat_term)
			- 6.5 * eff_elev_km
			+ static_cast<double>(c.swing_amp_signed) * pe.obl_era_scale * season_norm
			+ pe.ecc_c + glacial_lat_cool;

		// Seasonal moisture & ITCZ migration
		const double abs_eff = std::abs(static_cast<double>(c.lat_deg) - 0.55 * eff_decl_deg);
		const double d_itcz = abs_eff * (1.0 / 13.5);
		const double d_sub = (abs_eff - 26.5) * (1.0 / 11.5);
		const double d_mid = (abs_eff - 52.0) * (1.0 / 16.5);
		const double itcz_wet = std::exp(-d_itcz * d_itcz);
		const double sub_dry = 0.62 * std::exp(-d_sub * d_sub);
		const double mid_wet = 0.72 * std::exp(-d_mid * d_mid);

		const double circulation = clampd(0.32 + 0.68 * itcz_wet + mid_wet - sub_dry - static_cast<double>(c.polar_dry), 0.04, 1.15);

		const double hemi_sign = (c.lat_deg >= 0.0f) ? 1.0 : -1.0;
		const double summer_pos = clampd(hemi_sign * season_norm, 0.0, 1.0);
		const double monsoon_boost = 1.0 + static_cast<double>(c.monsoon_summer_coeff) * summer_pos;

		const double hemi_humid = (c.lat_deg >= 0.0f) ? pe.era.subtropical_humid_north : pe.era.subtropical_humid_south;
		double moisture = pe.moisture_global_era * circulation * static_cast<double>(c.supply_factor) * monsoon_boost
			+ static_cast<double>(c.river_boost)
			+ (hemi_humid > 0.001 ? hemi_humid * static_cast<double>(c.subtropical_belt_w) : 0.0);
		const double cold_cap = clampd((temp_c + 38.0) * (1.0 / 44.0), 0.58, 1.0);
		moisture = clampd(moisture * cold_cap, 0.0, 1.0);

		s.temp_c = static_cast<float>(temp_c);
		s.moisture = static_cast<float>(moisture);
		const double abs_lat = std::abs(static_cast<double>(c.lat_deg));
		const float cold_snow = clampf(static_cast<float>((1.5 - temp_c) * (1.0 / 4.5)), 0.0f, 1.0f);
		const float wet_snow = clampf(static_cast<float>((moisture - 0.19) * (1.0 / 0.19)), 0.0f, 1.0f);
		const float polar_or_glacial = clampf(static_cast<float>((abs_lat - pe.glacial_lat_thresh) * (1.0 / 6.0)), 0.0f, 1.0f);
		const float high_alpine = clampf(static_cast<float>((eff_elev_km - 4.0) * (1.0 / 1.4)), 0.0f, 1.0f);
		s.snow_chance = clampf(cold_snow * std::max({ wet_snow, polar_or_glacial * 0.90f, high_alpine * 0.72f }), 0.0f, 1.0f);
		return s;
	}

	SeasonalSample evaluate_cell(int tri_id, double orbital_phase, double he_year = 12025.0) const
	{
		return evaluate_cell_prepared(tri_id, prepare_eval(orbital_phase, he_year));
	}

	void bake(const nav::NavGraph& nav, const PlanetConfig& config)
	{
		body_name = nav.body_name;
		triangle_count = nav.triangle_count;
		sea_level = nav.sea_level;
		cells.assign(triangle_count, ClimateCell{});

		// Estimate average L2 edge length in km for honest distance scaling
		const double area_km2 = (4.0 * kPi * nav.radius_km * nav.radius_km) / std::max(1, triangle_count);
		avg_edge_km = std::sqrt(area_km2 * 4.0 / std::sqrt(3.0));

		// Planetary climate params derived strictly from .sc + heightmap
		obliquity_deg = (config.obliquity_deg > 0.01) ? config.obliquity_deg : 23.44;
		orbital_period_days = (config.orbital_period_days > 1.0) ? config.orbital_period_days : 365.25636;
		orbital_eccentricity = clampd(config.orbital_eccentricity, 0.0, 0.45);
		is_tidally_locked = config.is_tidally_locked;

		// Count planet ocean share to calibrate global humidity & glacial water reservoir
		int ocean_tris = 0;
		for (int t = 0; t < triangle_count; ++t)
		{
			if (nav.triangles[t].land_fraction < 128) ++ocean_tris;
		}
		ocean_share = static_cast<double>(ocean_tris) / std::max(1, triangle_count);
		if (config.surface_humidity > 0.01)
		{
			global_humidity_scale = clampd(config.surface_humidity / 0.55, 0.25, 1.6);
		}
		else
		{
			// 70% ocean -> 1.0x; 8% ocean (desert world A2) -> ~0.48x
			global_humidity_scale = clampd(0.40 + 0.85 * ocean_share, 0.35, 1.25);
		}

		// Simple atmospheric pressure greenhouse offset relative to 1 atm
		double pressure_offset = 0.0;
		if (config.atmosphere_pressure > 0.01)
		{
			pressure_offset = clampd(6.0 * std::log(config.atmosphere_pressure), -25.0, 45.0);
		}
		base_equator_temp_c = 27.5 + pressure_offset;

		// Bake generic nested-wave orbital climate profile (100k sawtooth + 41k tilt + 21k precession + ripples)
		profile.bake(config, ocean_share, obliquity_deg, orbital_eccentricity);
		baseline_era_cache = profile.evaluate(profile.baseline_he_year);

		// 1. Static geometry + river access
		const double elev_span = std::max(1.0 - sea_level, 0.05);
		capitalist::parallel_for_range(static_cast<std::size_t>(triangle_count), 2048, [&](std::size_t t_begin, std::size_t t_end) {
		for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
		{
			const auto& nt = nav.triangles[t];
			const Vec3& dir = nav.unit_centers[t];
			ClimateCell& c = cells[t];

			const double y = clampd(dir.y, -1.0, 1.0);
			c.lat_deg = static_cast<float>(std::asin(y) * kRadToDeg);
			c.lon_deg = static_cast<float>(std::atan2(dir.x, dir.z) * kRadToDeg);
			c.land_frac = static_cast<float>(nt.land_fraction) / 255.0f;
			c.raw_elev = nt.mean_elev;
			c.roughness = static_cast<float>(nt.terrain_index) / 255.0f;

			if (nt.land_fraction > 0)
			{
				const double er = clampd((static_cast<double>(nt.mean_elev) - sea_level) / elev_span, 0.0, 1.0);
				// Mild nonlinear curve so coastal plains stay low and high ranges reach ~6..8.5 km
				c.elev_km = static_cast<float>(8.6 * std::pow(er, 1.12));
			}

			// River access from flow_accum (tier 0..3 -> 0..1 smooth log scale)
			if (nt.land_fraction > 0 && nt.flow_accum >= 2u)
			{
				c.river_access = static_cast<float>(clampd(std::log2(static_cast<double>(nt.flow_accum)) / 8.0, 0.0, 1.0));
			}
		}
		});

		// Slight riparian spillover to immediate neighbors so river valleys read cleanly
		std::vector<float> river_spread(triangle_count, 0.0f);
		capitalist::parallel_for_range(static_cast<std::size_t>(triangle_count), 4096, [&](std::size_t t_begin, std::size_t t_end) {
		for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
		{
			float best = cells[t].river_access;
			if (cells[t].land_frac > 0.0f)
			{
				const auto& nt = nav.triangles[t];
				for (int e = 0; e < 3; ++e)
				{
					const int nb = nt.neighbors[e];
					if (nb >= 0) best = std::max(best, cells[nb].river_access * 0.55f);
				}
			}
			river_spread[t] = best;
		}
		});
		for (int t = 0; t < triangle_count; ++t)
		{
			cells[t].river_access = river_spread[t];
		}

		// 2. Multi-source BFS distance to nearest ocean triangle -> continentality
		std::vector<int16_t> ocean_hops(triangle_count, -1);
		std::vector<int32_t> bfs_q;
		bfs_q.reserve(triangle_count);
		for (int t = 0; t < triangle_count; ++t)
		{
			if (nav.triangles[t].land_fraction < 128)
			{
				ocean_hops[t] = 0;
				bfs_q.push_back(t);
			}
		}
		constexpr int kMaxHops = 28;
		std::size_t qh = 0;
		while (qh < bfs_q.size())
		{
			const int cur = bfs_q[qh++];
			const int next_d = ocean_hops[cur] + 1;
			if (next_d > kMaxHops) continue;
			const auto& nt = nav.triangles[cur];
			for (int e = 0; e < 3; ++e)
			{
				const int nb = nt.neighbors[e];
				if (nb >= 0 && ocean_hops[nb] < 0)
				{
					ocean_hops[nb] = static_cast<int16_t>(next_d);
					bfs_q.push_back(nb);
				}
			}
		}

		const double hop_km = avg_edge_km * 0.58; // centroid-to-centroid step
		for (int t = 0; t < triangle_count; ++t)
		{
			const int h = (ocean_hops[t] >= 0) ? ocean_hops[t] : kMaxHops;
			cells[t].ocean_dist_km = static_cast<float>(h * hop_km);
			cells[t].continentality = static_cast<float>(clampd(cells[t].ocean_dist_km / 1400.0, 0.0, 1.0));
		}

		// 3. Lightweight orographic windward / rain-shadow + equatorward monsoon-barrier check + precompute static terms
		const double obl_scale = clampd(obliquity_deg / 23.44, 0.0, 2.5);
		const double safe_period = std::max(30.0, orbital_period_days);
		capitalist::parallel_for_dynamic(static_cast<std::size_t>(triangle_count), 512, [&](auto& next_chunk) {
		while (true)
		{
		const auto [t_begin, t_end] = next_chunk();
		if (t_begin >= t_end) break;
		for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
		{
			ClimateCell& c = cells[t];
			if (c.land_frac >= 0.05f)
			{
				const double wind_sign = prevailing_zonal_wind(std::abs(static_cast<double>(c.lat_deg)));
				const double lon_r = static_cast<double>(c.lon_deg) * kDegToRad;
				const Vec3 east = { std::cos(lon_r), 0.0, -std::sin(lon_r) };
				const Vec3 wind_vec = { east.x * wind_sign, 0.0, east.z * wind_sign };

				// Step up to 6 hops upwind to detect wide barriers (Andes, Rockies, Tian Shan, Himalayas)
				int cur = t;
				float max_upwind_elev = c.elev_km;
				float immediate_upwind_elev = c.elev_km;
				for (int step = 0; step < 6; ++step)
				{
					const Vec3& cd = nav.unit_centers[cur];
					const auto& nt = nav.triangles[cur];
					int best_nb = -1;
					double best_align = -2.0;
					for (int e = 0; e < 3; ++e)
					{
						const int nb = nt.neighbors[e];
						if (nb < 0) continue;
						const Vec3& nd = nav.unit_centers[nb];
						const double align = -((nd.x - cd.x) * wind_vec.x + (nd.z - cd.z) * wind_vec.z);
						if (align > best_align)
						{
							best_align = align;
							best_nb = nb;
						}
					}
					if (best_nb < 0) break;
					if (step == 0) immediate_upwind_elev = cells[best_nb].elev_km;
					max_upwind_elev = std::max(max_upwind_elev, cells[best_nb].elev_km);
					cur = best_nb;
				}

				const float climb = c.elev_km - immediate_upwind_elev;   // >0 = windward slope
				const float shadow = max_upwind_elev - c.elev_km;        // >0 = behind higher barrier
				float w = 0.0f;
				if (climb > 0.25f) w += clampf(climb / 1.8f, 0.0f, 1.0f);
				if (shadow > 0.45f) w -= clampf((shadow - 0.30f) / 2.2f, 0.0f, 1.0f);
				c.windward = clampf(w, -1.0f, 1.0f);

				// Check equatorward barrier (up to 10 hops toward equator) — blocks monsoon moisture
				const double eq_sign = (c.lat_deg >= 0.0f) ? -1.0 : 1.0;
				int mcur = t;
				float max_eq_elev = c.elev_km;
				for (int step = 0; step < 10; ++step)
				{
					const Vec3& cd = nav.unit_centers[mcur];
					const auto& nt = nav.triangles[mcur];
					int best_nb = -1;
					double best_y = -2.0;
					for (int e = 0; e < 3; ++e)
					{
						const int nb = nt.neighbors[e];
						if (nb < 0) continue;
						const double dy = (nav.unit_centers[nb].y - cd.y) * eq_sign;
						if (dy > best_y)
						{
							best_y = dy;
							best_nb = nb;
						}
					}
					if (best_nb < 0) break;
					max_eq_elev = std::max(max_eq_elev, cells[best_nb].elev_km);
					if (cells[best_nb].land_frac < 0.15f) break;
					mcur = best_nb;
				}
				if (max_eq_elev > 1.8f && c.ocean_dist_km > 350.0f)
				{
					const float wall_h = max_eq_elev - (c.elev_km * 0.35f);
					c.monsoon_shadow = clampf((wall_h - 1.5f) / 3.0f, 0.0f, 1.0f);
				}
			}

			// Precompute all invariant trigonometric & power factors for fast per-frame overlay evaluation
			const double lat_rad = static_cast<double>(c.lat_deg) * kDegToRad;
			const double lon_rad = static_cast<double>(c.lon_deg) * kDegToRad;
			const double abs_lat = std::abs(static_cast<double>(c.lat_deg));
			const double sin_abs = std::abs(std::sin(lat_rad));
			const double cont = static_cast<double>(c.continentality);
			const double lf = static_cast<double>(c.land_frac);
			const double hemi_sign = (c.lat_deg >= 0.0f) ? 1.0 : -1.0;

			c.cos_lat = static_cast<float>(std::cos(lat_rad));
			c.cos_lon = static_cast<float>(std::cos(lon_rad));
			c.sin_lon = static_cast<float>(std::sin(lon_rad));
			c.base_temp_lat_term = static_cast<float>(-46.5 * std::pow(sin_abs, 3.15));

			const double inland_factor = 0.42 + 1.08 * cont * lf;
			const double ocean_damp = (c.land_frac < 0.05f) ? 0.42 : 1.0;
			c.swing_amp_signed = static_cast<float>(hemi_sign * 21.0 * std::pow(sin_abs, 0.90) * obl_scale * inland_factor * ocean_damp);

			const double lag_days = 24.0 + 24.0 * (1.0 - cont * lf);
			const double lag_phase = lag_days / safe_period;
			const double shift_ang = 2.0 * kPi * (lag_phase + 0.216);
			c.cos_lag_2pi = static_cast<float>(std::cos(shift_ang));
			c.sin_lag_2pi = static_cast<float>(std::sin(shift_ang));

			c.polar_dry = static_cast<float>(0.38 * clampd((abs_lat - 68.0) / 22.0, 0.0, 1.0));
			const double coast_supply = lerpd(1.0, 0.28, std::pow(cont, 1.2));
			const double orographic = 1.0 + 0.36 * static_cast<double>(c.windward);
			const double monsoon_block = 1.0 - 0.62 * static_cast<double>(c.monsoon_shadow);
			c.supply_factor = static_cast<float>(coast_supply * orographic * monsoon_block);

			const double dm = (abs_lat - 18.0) * 0.1;
			const double monsoon_lat = std::exp(-dm * dm);
			c.monsoon_summer_coeff = static_cast<float>(0.55 * monsoon_lat * (1.0 - 0.5 * cont) * lf * monsoon_block);
			c.river_boost = static_cast<float>(0.08 * static_cast<double>(c.river_access) * lf);
			c.glacial_lat_w = static_cast<float>(clampd((abs_lat - 46.0) / 18.0, 0.0, 1.0));

			if (c.land_frac >= 0.1f)
			{
				// Planet-agnostic subtropical belt sensitivity (peaks ~12..30 deg lat, both hemispheres)
				const double dsub = (abs_lat - 21.0) / 9.5;
				c.subtropical_belt_w = static_cast<float>(
					std::exp(-dsub * dsub) * lf * (1.0 - 0.55 * static_cast<double>(c.monsoon_shadow)) * (0.45 + 0.55 * (1.0 - 0.4 * cont))
				);
			}
			else
			{
				c.subtropical_belt_w = 0.0f;
			}
		}
		}
		});

		// 4. Precompute annual summary across 12 evenly-spaced orbital samples
		constexpr int kSamples = 12;
		PreparedEval month_evals[kSamples];
		for (int i = 0; i < kSamples; ++i)
		{
			month_evals[i] = prepare_eval((static_cast<double>(i) + 0.5) / static_cast<double>(kSamples), 12025.0);
		}
		capitalist::parallel_for_range(static_cast<std::size_t>(triangle_count), 2048, [&](std::size_t t_begin, std::size_t t_end) {
		for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
		{
			ClimateCell& c = cells[t];
			float sum_t = 0.0f, min_t = 1e9f, max_t = -1e9f;
			float sum_m = 0.0f, min_m = 1e9f, max_m = -1e9f;
			for (int i = 0; i < kSamples; ++i)
			{
				const SeasonalSample s = evaluate_cell_prepared(t, month_evals[i]);
				sum_t += s.temp_c;
				min_t = std::min(min_t, s.temp_c);
				max_t = std::max(max_t, s.temp_c);
				sum_m += s.moisture;
				min_m = std::min(min_m, s.moisture);
				max_m = std::max(max_m, s.moisture);
			}
			c.mean_temp_c = sum_t / static_cast<float>(kSamples);
			c.min_temp_c = min_t;
			c.max_temp_c = max_t;
			c.temp_swing_c = max_t - min_t;
			c.mean_moisture = sum_m / static_cast<float>(kSamples);
			c.min_moisture = min_m;
			c.max_moisture = max_m;
			c.biome = classify_biome(c);
		}
		});
	}

	ClimateColor overlay_color_prepared(int tri_id, OverlayMode mode, const PreparedEval& pe) const
	{
		if (tri_id < 0 || tri_id >= triangle_count || mode == OVERLAY_OFF)
		{
			return { 0.0f, 0.0f, 0.0f, 0.0f };
		}
		const ClimateCell& c = cells[tri_id];
		const bool is_land = pe.has_sea_shift ? (c.raw_elev >= static_cast<float>(pe.eff_sea)) : (c.land_frac >= 0.15f);
		const bool is_ocean = !is_land;

		if (mode == OVERLAY_TEMP)
		{
			const SeasonalSample s = evaluate_cell_prepared(tri_id, pe);
			const float t = s.temp_c;
			const float alpha = is_ocean ? 0.56f : 0.78f;
			if (t <= -10.0f) return lerp_color({ 0.22f, 0.12f, 0.58f, alpha }, { 0.14f, 0.42f, 0.90f, alpha }, (t + 35.0f) * (1.0f / 25.0f));
			if (t <= 0.0f) return lerp_color({ 0.14f, 0.42f, 0.90f, alpha }, { 0.30f, 0.85f, 0.95f, alpha }, (t + 10.0f) * 0.1f);
			if (t <= 12.0f) return lerp_color({ 0.30f, 0.85f, 0.95f, alpha }, { 0.32f, 0.78f, 0.34f, alpha }, t * (1.0f / 12.0f));
			if (t <= 24.0f) return lerp_color({ 0.32f, 0.78f, 0.34f, alpha }, { 0.96f, 0.88f, 0.22f, alpha }, (t - 12.0f) * (1.0f / 12.0f));
			if (t <= 33.0f) return lerp_color({ 0.96f, 0.88f, 0.22f, alpha }, { 0.96f, 0.45f, 0.14f, alpha }, (t - 24.0f) * (1.0f / 9.0f));
			return lerp_color({ 0.96f, 0.45f, 0.14f, alpha }, { 0.80f, 0.08f, 0.12f, alpha }, (t - 33.0f) * 0.1f);
		}

		if (mode == OVERLAY_MOISTURE)
		{
			if (is_ocean) return { 0.06f, 0.16f, 0.30f, 0.35f };
			const SeasonalSample s = evaluate_cell_prepared(tri_id, pe);
			const float m = s.moisture;
			const float alpha = 0.80f;
			ClimateColor col;
			if (m <= 0.22f) col = lerp_color({ 0.78f, 0.58f, 0.30f, alpha }, { 0.86f, 0.78f, 0.42f, alpha }, m * (1.0f / 0.22f));
			else if (m <= 0.45f) col = lerp_color({ 0.86f, 0.78f, 0.42f, alpha }, { 0.40f, 0.72f, 0.32f, alpha }, (m - 0.22f) * (1.0f / 0.23f));
			else if (m <= 0.72f) col = lerp_color({ 0.40f, 0.72f, 0.32f, alpha }, { 0.16f, 0.62f, 0.72f, alpha }, (m - 0.45f) * (1.0f / 0.27f));
			else col = lerp_color({ 0.16f, 0.62f, 0.72f, alpha }, { 0.10f, 0.26f, 0.82f, alpha }, (m - 0.72f) * (1.0f / 0.28f));
			if (s.snow_chance > 0.01f)
			{
				col = lerp_color(col, { 0.90f, 0.95f, 1.00f, 0.86f }, s.snow_chance * 0.90f);
			}
			return col;
		}

		if (mode == OVERLAY_SWING)
		{
			const float sw = static_cast<float>(static_cast<double>(c.temp_swing_c) * pe.obl_era_scale);
			const float alpha = is_ocean ? 0.42f : 0.78f;
			if (sw <= 10.0f) return lerp_color({ 0.12f, 0.38f, 0.78f, alpha }, { 0.25f, 0.78f, 0.65f, alpha }, sw * 0.1f);
			if (sw <= 25.0f) return lerp_color({ 0.25f, 0.78f, 0.65f, alpha }, { 0.96f, 0.82f, 0.24f, alpha }, (sw - 10.0f) * (1.0f / 15.0f));
			return lerp_color({ 0.96f, 0.82f, 0.24f, alpha }, { 0.88f, 0.14f, 0.18f, alpha }, (sw - 25.0f) * (1.0f / 25.0f));
		}

		if (mode == OVERLAY_BIOME)
		{
			if (is_ocean) return { 0.0f, 0.0f, 0.0f, 0.0f };
			const double eff_elev_km = std::max(0.0, static_cast<double>(c.elev_km) - pe.era_elev_shift_km);
			const double glacial_cool = pe.glacial_coeff * static_cast<double>(c.glacial_lat_w);
			const float era_mean_t = static_cast<float>(c.mean_temp_c + pe.era.temp_offset_c + glacial_cool);
			const double m_delta = monsoon_belt_delta_for_cell(c, pe.era);
			const float era_mean_m = clampf(static_cast<float>(c.mean_moisture * pe.era.moisture_mult + m_delta), 0.0f, 1.0f);
			const uint8_t era_biome = classify_biome_values(1.0f, static_cast<float>(eff_elev_km), era_mean_t, era_mean_m);

			ClimateColor col;
			switch (era_biome)
			{
				case BIOME_OCEAN: return { 0.0f, 0.0f, 0.0f, 0.0f };
				case BIOME_ICE: col = { 0.90f, 0.95f, 1.00f, 0.86f }; break;
				case BIOME_TUNDRA: col = { 0.56f, 0.64f, 0.58f, 0.80f }; break;
				case BIOME_BOREAL: col = { 0.18f, 0.40f, 0.30f, 0.80f }; break;
				case BIOME_TEMPERATE_FOREST: col = { 0.22f, 0.60f, 0.26f, 0.80f }; break;
				case BIOME_STEPPE: col = { 0.68f, 0.76f, 0.34f, 0.80f }; break;
				case BIOME_DESERT: col = { 0.86f, 0.72f, 0.40f, 0.82f }; break;
				case BIOME_SAVANNA: col = { 0.76f, 0.64f, 0.22f, 0.80f }; break;
				case BIOME_RAINFOREST: col = { 0.06f, 0.46f, 0.18f, 0.84f }; break;
				case BIOME_ALPINE: col = { 0.60f, 0.56f, 0.56f, 0.84f }; break;
				default: return { 0.0f, 0.0f, 0.0f, 0.0f };
			}
			const SeasonalSample s = evaluate_cell_prepared(tri_id, pe);
			if (s.snow_chance > 0.01f)
			{
				col = lerp_color(col, { 0.92f, 0.96f, 1.00f, 0.88f }, s.snow_chance * 0.86f);
			}
			return col;
		}

		return { 0.0f, 0.0f, 0.0f, 0.0f };
	}

	ClimateColor overlay_color(int tri_id, OverlayMode mode, double orbital_phase, double he_year = 12025.0) const
	{
		return overlay_color_prepared(tri_id, mode, prepare_eval(orbital_phase, he_year));
	}

	// Parallel batch fill of per-triangle RGBA8 lookup texture (zero per-frame mesh rebuilds!)
	void fill_overlay_rgba8(OverlayMode mode, double orbital_phase, double he_year, uint8_t* out_rgba) const
	{
		if (!out_rgba || triangle_count <= 0) return;
		const PreparedEval pe = prepare_eval(orbital_phase, he_year);
		capitalist::parallel_for_range(static_cast<std::size_t>(triangle_count), 4096, [&](std::size_t t_begin, std::size_t t_end) {
		for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
		{
			const ClimateColor col = overlay_color_prepared(t, mode, pe);
			const std::size_t off = static_cast<std::size_t>(t) * 4;
			out_rgba[off + 0] = static_cast<uint8_t>(std::clamp(static_cast<int>(col.r * 255.0f + 0.5f), 0, 255));
			out_rgba[off + 1] = static_cast<uint8_t>(std::clamp(static_cast<int>(col.g * 255.0f + 0.5f), 0, 255));
			out_rgba[off + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(col.b * 255.0f + 0.5f), 0, 255));
			out_rgba[off + 3] = static_cast<uint8_t>(std::clamp(static_cast<int>(col.a * 255.0f + 0.5f), 0, 255));
		}
		});
	}
};
} // namespace capitalist::planet::climate
