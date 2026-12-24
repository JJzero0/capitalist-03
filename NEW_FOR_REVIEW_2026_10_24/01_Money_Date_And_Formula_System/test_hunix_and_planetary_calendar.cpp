#include <iostream>
#include <cassert>
#include <cmath>
#include <string>

#include "src/simulation/Calendar.h"
#include "src/simulation/SimulationTypes.h"

using namespace capitalist;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& msg)
{
    if (condition)
    {
        passed++;
    }
    else
    {
        failed++;
        std::cerr << "[FAIL] " << msg << "\n";
    }
}

int main()
{
    std::cout << "=== Testing Universal Hunix Time & Planetary Calendar System ===\n";

    // ------------------------------------------------------------------------
    // Part 1: Hunix Epoch Tests (January 1, Year 00001 HE = 0 seconds)
    // ------------------------------------------------------------------------
    CalendarDate he1 = CalendarDate::from_civil_holocene(1, 1, 1);
    check(he1.to_hunix_seconds() == 0, "Jan 1, 00001 HE -> Hunix seconds == 0");
    check(format_date_holocene(he1, '.') == "01.01.00001", "Day 1 formats as 01.01.00001");
    check(format_date_ddmmyyyy(he1) == "01/01/00001", "Day 1 formats with slashes as 01/01/00001");

    // Round-trip from Hunix seconds 0 back to date
    CalendarDate he1_restored = CalendarDate::from_hunix_seconds(0);
    check(he1_restored.get_day() == 1, "Hunix 0 -> Day 1");
    check(he1_restored.get_month() == 1, "Hunix 0 -> Month 1");
    check(he1_restored.get_holocene_year() == 1, "Hunix 0 -> Holocene Year 1");

    // ------------------------------------------------------------------------
    // Part 2: Year 00025 HE (Neolithic Dawn, 12,000 years ago)
    // ------------------------------------------------------------------------
    CalendarDate he25 = CalendarDate::from_civil_holocene(30, 1, 25);
    check(he25.get_holocene_year() == 25, "Year 00025 HE getter returns 25");
    check(format_date_holocene(he25, '.') == "30.01.00025", "Year 00025 HE formats as 30.01.00025");
    check(he25.to_hunix_seconds() > 0, "Year 00025 HE has positive Hunix seconds");
    // Round trip
    CalendarDate he25_rt = CalendarDate::from_hunix_seconds(he25.to_hunix_seconds());
    check(format_date_holocene(he25_rt, '.') == "30.01.00025", "Year 00025 HE round-trips via Hunix seconds");

    // ------------------------------------------------------------------------
    // Part 3: Year 10025 HE (Antiquity / 25 CE, Roman Empire)
    // ------------------------------------------------------------------------
    CalendarDate he10025 = CalendarDate(-61375624918LL);
    check(he10025.get_day() == 30, "Antiquity date is Jan 30");
    check(he10025.get_month() == 1, "Antiquity date is Month 1");
    check(he10025.get_holocene_year() == 10025, "-61375624918 is Year 10025 HE");
    check(format_date_holocene(he10025, '.') == "30.01.10025", "-61375624918 formats as 30.01.10025");

    // ------------------------------------------------------------------------
    // Part 4: Earth Planetary Time Parameters
    // ------------------------------------------------------------------------
    PlanetaryTimeConfig earth_cfg;
    earth_cfg.body_name = "Earth";
    earth_cfg.sidereal_rotation_period_hours = 23.9344694;
    earth_cfg.orbital_period_days = 365.25636;
    earth_cfg.orbital_eccentricity = 0.0167;
    earth_cfg.is_tidally_locked = false;

    // Solar day check: Earth solar day should be ~86,400 seconds (24.0 hours)
    double earth_solar_sec = earth_cfg.get_solar_day_seconds();
    check(std::abs(earth_solar_sec - 86400.0) < 1.0, "Earth solar day derives to 86,400s (24h)");
    double earth_days_yr = earth_cfg.get_solar_days_per_year();
    check(std::abs(earth_days_yr - 365.25) < 0.1, "Earth solar days per year is ~365.25");

    // ------------------------------------------------------------------------
    // Part 5: Planet A2 (Desert Super-Earth)
    // ------------------------------------------------------------------------
    PlanetaryTimeConfig a2_cfg;
    a2_cfg.body_name = "A2";
    a2_cfg.sidereal_rotation_period_hours = 38.0; // 38-hour rotation
    a2_cfg.orbital_period_days = 500.0;
    a2_cfg.is_tidally_locked = false;

    double a2_solar_sec = a2_cfg.get_solar_day_seconds();
    check(a2_solar_sec > 38.0 * 3600.0, "A2 solar day is longer than sidereal period");
    check(std::isfinite(a2_solar_sec), "A2 solar day is finite");

    // ------------------------------------------------------------------------
    // Part 6: Tidally Locked Planet (e.g. Proxima b / Eyeball World)
    // ------------------------------------------------------------------------
    PlanetaryTimeConfig locked_cfg;
    locked_cfg.body_name = "Eyeball World";
    locked_cfg.orbital_period_days = 11.2; // 11.2 Earth day orbit
    locked_cfg.sidereal_rotation_period_hours = 11.2 * 24.0; // 1:1 synchronous spin
    locked_cfg.orbital_eccentricity = 0.10; // 10% eccentricity
    locked_cfg.is_tidally_locked = true;

    // Solar day must be infinite!
    double locked_solar_sec = locked_cfg.get_solar_day_seconds();
    check(!std::isfinite(locked_solar_sec), "Tidally locked solar day is INFINITE (sun never sets)");
    check(locked_cfg.get_solar_days_per_year() == 0.0, "Tidally locked world has 0 solar days per year");

    // Optical Libration calculation:
    // Max libration wobble = 2 * e radians = 2 * 0.10 * 180 / pi = ~11.46 degrees
    double max_lib = locked_cfg.get_max_libration_deg();
    check(std::abs(max_lib - 11.459) < 0.05, "Max optical libration wobble is ~11.46 degrees");

    // Evaluate local time for settlers living on a locked world
    PlanetaryLocalTime locked_time = evaluate_planetary_time(locked_cfg, he25);
    check(locked_time.is_tidally_locked == true, "Evaluator recognizes locked state");
    check(locked_time.standard_shift_day > 0, "Settlers have standard 24h shift days");
    check(std::abs(locked_time.current_libration_deg) <= max_lib + 1e-4, "Libration wobble is bounded by max libration");
    check(!locked_time.libration_season_description.empty(), "Libration season is described");

    std::cout << "\n--- Sample Planetary Clock Output ---\n";
    std::cout << "Earth Date: " << format_date_holocene(he25, '.') << "\n";
    std::cout << "Hunix Seconds: " << he25.to_hunix_seconds() << " s (Positive integer!)\n";
    std::cout << "Locked World Libration Wobble: " << locked_time.current_libration_deg << " deg\n";
    std::cout << "Locked World Thermal Phase: " << locked_time.libration_season_description << "\n";
    std::cout << "Settler Shift Day: " << locked_time.standard_shift_day << " (24h work/rest cycle)\n";

    std::cout << "\nPassed " << passed << " / " << (passed + failed) << " assertions.\n";
    return (failed == 0) ? 0 : 1;
}
