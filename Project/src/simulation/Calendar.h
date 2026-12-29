#pragma once
// ============================================================================
// CAPITALIST 03 — Universal Planetary Time & Hunix Calendar System
// 
// Key Architectural Principles:
// 1. SI Atomic Second is Universal: Physical time flows identically across all
//    planets (based on Cesium-133 radiation cycles).
// 2. Hunix Epoch: t = 0 at January 1, Year 00001 HE (Holocene Human Era, 10000 BCE).
//    All dates throughout human history are clean, positive 64-bit integers (int64_t).
// 3. Planetary Independence: Local solar days and seasonal orbital years are derived
//    from each planet's SpaceEngine (.sc) parameters (Earth, A2, or any alien body).
// 4. Tidally Locked World Support: On tidally locked planets (solar day = infinity),
//    the calendar operates on Standard 24h SI Work Shifts and Libration Thermal Seasons
//    driven by orbital eccentricity (the sun swaying back and forth in the sky).
// ============================================================================

#include <cstdint>
#include <string>
#include <limits>
#include <cmath>

namespace capitalist
{
	// ------------------------------------------------------------------------
	// Physical & Master Universal Time Constants
	// ------------------------------------------------------------------------

	// Standard Universal SI Day (86,400 atomic seconds).
	// Used across human biology, circadian rhythms, shift schedules, and financial settlement.
	inline constexpr std::int64_t kStandardSecondsPerDay = 86400LL;

	// Hunix Epoch Offset: Exactly 4,371,587 days between Jan 1, 00001 HE and Jan 1, 1970 CE.
	// Offset in seconds = 4,371,587 * 86,400 = 377,705,116,800 seconds.
	// Hunix Time (seconds >= 0) = Unix Time + kHunixEpochOffsetSeconds.
	inline constexpr std::int64_t kHunixEpochOffsetSeconds = 377705116800LL;

	// Earth Baseline Constants
	inline constexpr double kEarthSolarDaySeconds = 86400.0;
	inline constexpr double kEarthYearSeconds = 31557600.0; // 365.25 * 86400

	namespace detail
	{
		inline constexpr std::int64_t kSecondsPerDay = 86400;

		inline std::int64_t split_unix_time(std::int64_t unix_time, std::int64_t& seconds_of_day)
		{
			std::int64_t days = unix_time / kSecondsPerDay;
			std::int64_t rem = unix_time % kSecondsPerDay;

			if (rem < 0)
			{
				rem += kSecondsPerDay;
				days -= 1;
			}

			seconds_of_day = rem;
			return days;
		}

		struct UnpackedCivil
		{
			int day;
			int month;
			int year;
		};

		// Howard Hinnant algorithm for proleptic Gregorian calendar conversions.
		// Proven mathematically for astronomical years including deep BCE (negative years).
		inline UnpackedCivil civil_from_days(std::int64_t days_since_epoch)
		{
			const std::int64_t z = days_since_epoch + 719468;
			const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
			const unsigned doe = static_cast<unsigned>(z - era * 146097);
			const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
			std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
			const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
			const unsigned mp = (5 * doy + 2) / 153;
			const unsigned d = doy - (153 * mp + 2) / 5 + 1;
			const unsigned m = mp + (mp < 10 ? 3 : -9);

			y += (m <= 2);

			return UnpackedCivil{ static_cast<int>(d), static_cast<int>(m), static_cast<int>(y) };
		}

		inline std::int64_t days_from_civil(int d, int m, int y)
		{
			y -= (m <= 2);
			const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
			const unsigned yoe = static_cast<unsigned>(y - era * 400);
			const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
			const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
			return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
		}
	} // namespace detail

	inline std::int64_t unix_time_from_civil(int d, int m, int y)
	{
		return detail::days_from_civil(d, m, y) * detail::kSecondsPerDay;
	}

	// ------------------------------------------------------------------------
	// CalendarDate: Single Source of Truth for Simulation Time
	// ------------------------------------------------------------------------
	struct CalendarDate
	{
		std::int64_t unix_time = 0; // Absolute seconds from 1970-01-01 UTC

		// Explicit constructors
		constexpr CalendarDate() : unix_time(0) {}
		constexpr explicit CalendarDate(std::int64_t time) : unix_time(time) {}

		// Hunix Accessors (Holocene Era Seconds >= 0)
		[[nodiscard]] constexpr std::int64_t to_hunix_seconds() const
		{
			return unix_time + kHunixEpochOffsetSeconds;
		}

		static constexpr CalendarDate from_hunix_seconds(std::int64_t hunix_sec)
		{
			return CalendarDate(hunix_sec - kHunixEpochOffsetSeconds);
		}

		// Holocene Civil Date Factory:
		// e.g. from_civil_holocene(30, 1, 25) -> Year 00025 HE (~9975 BCE)
		//      from_civil_holocene(30, 1, 10025) -> Year 10025 HE (25 CE)
		//      from_civil_holocene(30, 10, 12026) -> Year 12026 HE (2026 CE)
		static inline CalendarDate from_civil_holocene(int d, int m, int holocene_year)
		{
			const int astronomical_year = holocene_year - 10000;
			return CalendarDate(unix_time_from_civil(d, m, astronomical_year));
		}

		static inline CalendarDate from_civil_gregorian(int d, int m, int gregorian_year)
		{
			return CalendarDate(unix_time_from_civil(d, m, gregorian_year));
		}

		// On-demand Getters
		[[nodiscard]] inline int get_day() const
		{
			std::int64_t dummy = 0;
			const std::int64_t days = detail::split_unix_time(unix_time, dummy);
			return detail::civil_from_days(days).day;
		}

		[[nodiscard]] inline int get_month() const
		{
			std::int64_t dummy = 0;
			const std::int64_t days = detail::split_unix_time(unix_time, dummy);
			return detail::civil_from_days(days).month;
		}

		// Returns astronomical civil year (e.g. 25, 1984, 2026, or negative for BCE)
		[[nodiscard]] inline int get_year() const
		{
			std::int64_t dummy = 0;
			const std::int64_t days = detail::split_unix_time(unix_time, dummy);
			return detail::civil_from_days(days).year;
		}

		// Returns 5-digit Holocene Human Era year: Gregorian Year + 10,000 (e.g. 25 -> 00025 or 10025)
		[[nodiscard]] inline int get_holocene_year() const
		{
			return get_year() + 10000;
		}

		inline void advance_day()
		{
			unix_time += detail::kSecondsPerDay;
		}

		inline void advance_days(int days)
		{
			if (days > 0)
			{
				unix_time += static_cast<std::int64_t>(days) * detail::kSecondsPerDay;
			}
		}

		inline void advance_seconds(std::int64_t seconds)
		{
			unix_time += seconds;
		}
	};

	// ------------------------------------------------------------------------
	// Date Formatters (Supporting 5-Digit Holocene Years)
	// ------------------------------------------------------------------------

	// Format as 5-digit Holocene date: DD.MM.YYYYY (e.g. "30.01.00025", "30.01.10025", "30.10.12026")
	inline std::string format_date_holocene(const CalendarDate& date, char separator = '.')
	{
		char buffer[32] = { 0 };
		std::int64_t dummy = 0;
		const detail::UnpackedCivil civil = detail::civil_from_days(detail::split_unix_time(date.unix_time, dummy));
		const int h_year = civil.year + 10000;
		const int abs_year = h_year < 0 ? -h_year : h_year;

		snprintf(buffer, sizeof(buffer), "%02d%c%02d%c%05d", civil.day, separator, civil.month, separator, abs_year);
		return std::string(buffer);
	}

	inline std::string format_date_ddmmyyyy(const CalendarDate& date)
	{
		return format_date_holocene(date, '/');
	}

	inline std::string format_date_ddmmyyyy_slash(const CalendarDate& date)
	{
		return format_date_holocene(date, '/');
	}

	inline std::string format_date_ddmmyyyy_dot(const CalendarDate& date)
	{
		return format_date_holocene(date, '.');
	}

	// ------------------------------------------------------------------------
	// 2. Generic SpaceEngine Planetary Time Configuration
	//    Works for Earth, Planet A2, Mars, or any custom .sc astronomical body.
	// ------------------------------------------------------------------------
	struct PlanetaryTimeConfig
	{
		std::string body_name = "Earth";

		// Sidereal rotation period: axial spin relative to distant stars (in hours)
		double sidereal_rotation_period_hours = 23.9344694;

		// Orbital period: revolution around host star (in standard 86,400s Earth days)
		double orbital_period_days = 365.25636;

		// Orbital eccentricity (e): 0.0 = perfect circle; > 0 drives orbital speed variation & libration
		double orbital_eccentricity = 0.0167;

		// Axial tilt (degrees): drives seasonal temperature shifts
		double obliquity_deg = 23.44;

		// Tidally Locked Flag:
		// When true: Planet's sidereal rotation period is locked 1:1 with its orbital period.
		// The local solar day is INFINITE (the star never crosses the horizon relative to the surface).
		bool is_tidally_locked = false;

		// Standard Shift Length (hours): Settler sleep/work circadian rhythm (default: 24.0h)
		double standard_shift_hours = 24.0;

		// Calculations & Accessors
		[[nodiscard]] inline double get_sidereal_day_seconds() const
		{
			return sidereal_rotation_period_hours * 3600.0;
		}

		[[nodiscard]] inline double get_year_seconds() const
		{
			return orbital_period_days * 86400.0;
		}

		// Derives local solar day (noon-to-noon) using celestial mechanics:
		// 1/T_solar = 1/T_sidereal - 1/T_orbital
		// Returns infinity if tidally locked.
		[[nodiscard]] inline double get_solar_day_seconds() const
		{
			if (is_tidally_locked)
			{
				return std::numeric_limits<double>::infinity();
			}

			const double t_sidereal_hours = sidereal_rotation_period_hours;
			const double t_year_hours = orbital_period_days * 24.0;

			if (t_sidereal_hours <= 0.0 || t_year_hours <= 0.0)
			{
				return 86400.0;
			}

			const double inv_solar = (1.0 / t_sidereal_hours) - (1.0 / t_year_hours);
			if (inv_solar <= 1e-9) // Synchronous or retrograde near-synchronous
			{
				return std::numeric_limits<double>::infinity();
			}

			return (1.0 / inv_solar) * 3600.0;
		}

		[[nodiscard]] inline double get_solar_days_per_year() const
		{
			const double solar_sec = get_solar_day_seconds();
			if (!std::isfinite(solar_sec) || solar_sec <= 0.0)
			{
				return 0.0; // Infinite day
			}
			return get_year_seconds() / solar_sec;
		}

		// Maximum optical libration angle (degrees) for a tidally locked world:
		// As the planet speeds up at perihelion and slows down at aphelion,
		// the star appears to wobble back and forth in the sky by 2 * e radians!
		[[nodiscard]] inline double get_max_libration_deg() const
		{
			return 2.0 * orbital_eccentricity * (180.0 / 3.14159265358979323846);
		}
	};

	// ------------------------------------------------------------------------
	// 3. Planetary Date & Local Time Evaluator
	// ------------------------------------------------------------------------
	struct PlanetaryLocalTime
	{
		std::string body_name;
		std::int64_t hunix_seconds = 0;

		// Standard Earth Holocene Date (for global ledger & cross-planet sync)
		CalendarDate earth_civil_date;

		// Orbital Mechanics
		double orbital_phase = 0.0;           // [0.0, 1.0) phase in annual orbit
		double orbital_anomaly_deg = 0.0;      // [0.0, 360.0) degrees from perihelion

		// Normal Planet Diurnal Metrics
		bool is_tidally_locked = false;
		std::int64_t local_solar_day_number = 0; // Total solar days elapsed on this planet
		double solar_time_fraction = 0.0;      // [0.0, 1.0) where 0.5 is solar noon
		int local_hour = 0;
		int local_minute = 0;

		// Tidally Locked Special Metrics
		// On a locked world, day/night does not exist. Life is governed by:
		// 1. Shift Days: Standard 24h SI circadian sleep/work cycles.
		// 2. Libration Angle: The angular sway of the host star in the sky (degrees).
		// 3. Libration Season: Phase in the annual thermal oscillation.
		std::int64_t standard_shift_day = 0;
		double current_libration_deg = 0.0;
		std::string libration_season_description;
	};

	inline PlanetaryLocalTime evaluate_planetary_time(const PlanetaryTimeConfig& config, const CalendarDate& date)
	{
		PlanetaryLocalTime local;
		local.body_name = config.body_name;
		local.hunix_seconds = date.to_hunix_seconds();
		local.earth_civil_date = date;
		local.is_tidally_locked = config.is_tidally_locked;

		const double year_sec = config.get_year_seconds();
		if (year_sec > 0.0)
		{
			const double elapsed_sec = static_cast<double>(local.hunix_seconds);
			local.orbital_phase = std::fmod(elapsed_sec, year_sec) / year_sec;
			if (local.orbital_phase < 0.0) local.orbital_phase += 1.0;
			local.orbital_anomaly_deg = local.orbital_phase * 360.0;
		}

		// Circadian Shift Day (Universal 86,400s cycle)
		local.standard_shift_day = local.hunix_seconds / kStandardSecondsPerDay;

		if (config.is_tidally_locked)
		{
			// Tidally Locked Mode
			local.local_solar_day_number = 0;
			local.solar_time_fraction = 0.5; // Sun is permanently fixed in the sky

			// Optical Libration Wobble: Delta_theta = 2 * e * sin(2*pi * phase)
			constexpr double kPi = 3.14159265358979323846;
			const double max_lib = config.get_max_libration_deg();
			local.current_libration_deg = max_lib * std::sin(2.0 * kPi * local.orbital_phase);

			// Season description based on libration phase
			if (local.orbital_phase < 0.25)
			{
				local.libration_season_description = "Eastward Libration Swing (Morning Flare)";
			}
			else if (local.orbital_phase < 0.50)
			{
				local.libration_season_description = "Maximum Eastern Zenith (Thermal Maximum)";
			}
			else if (local.orbital_phase < 0.75)
			{
				local.libration_season_description = "Westward Libration Swing (Evening Cool)";
			}
			else
			{
				local.libration_season_description = "Maximum Western Zenith (Thermal Minimum)";
			}
		}
		else
		{
			// Rotating Planet Mode
			const double solar_day_sec = config.get_solar_day_seconds();
			if (solar_day_sec > 0.0)
			{
				const double elapsed_sec = static_cast<double>(local.hunix_seconds);
				local.local_solar_day_number = static_cast<std::int64_t>(std::floor(elapsed_sec / solar_day_sec));
				local.solar_time_fraction = std::fmod(elapsed_sec, solar_day_sec) / solar_day_sec;
				if (local.solar_time_fraction < 0.0) local.solar_time_fraction += 1.0;

				const double total_hours = local.solar_time_fraction * (solar_day_sec / 3600.0);
				local.local_hour = static_cast<int>(total_hours);
				local.local_minute = static_cast<int>((total_hours - local.local_hour) * 60.0);
			}
		}

		return local;
	}
} // namespace capitalist
