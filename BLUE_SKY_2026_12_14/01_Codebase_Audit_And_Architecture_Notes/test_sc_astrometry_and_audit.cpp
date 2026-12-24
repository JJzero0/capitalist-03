// ============================================================================
// CAPITALIST 03 — Four-World SpaceEngine State-Vector Astrometry & Calendar Test
// Compiles against SpaceEngineStateVectorReader.h and Project/src/simulation/Calendar.h
// ============================================================================

#include "SpaceEngineStateVectorReader.h"
#include "../../Project/src/simulation/Calendar.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace capitalist::blue_sky::astrometry;

static int g_passed = 0;
static int g_failed = 0;

static void check_assert(bool cond, const char* msg)
{
    if (cond)
    {
        ++g_passed;
    }
    else
    {
        ++g_failed;
        std::printf("  [FAIL] %s\n", msg);
    }
}

static const char* lock_regime_str(LockRegime r)
{
    switch (r)
    {
        case LockRegime::FreeRotating:          return "Free Rotating";
        case LockRegime::StarTidallyLocked:     return "1:1 Star-Locked (Infinite Solar Day / Libration)";
        case LockRegime::CompanionTidallyLocked:return "Binary-Companion Locked (Finite Synodic Solar Day!)";
    }
    return "Unknown";
}

int main()
{
    std::printf("================================================================================\n");
    std::printf("  CAPITALIST 03 — FOUR-WORLD SPACEENGINE STATE-VECTOR ASTROMETRY VERIFIER\n");
    std::printf("================================================================================\n\n");

    struct TargetWorld
    {
        const char* label;
        const char* sc_path;
        const char* body_name;
    };

    const std::vector<TargetWorld> worlds = {
        { "1. Earth (1.0 atm Baseline)",
          "<PLANET_DATA_DIR>/Earth/SolarSys.sc",
          "Earth" },
        { "2. Planet A2 (0.69 atm Super-Earth Desert in Binary Star System)",
          "<repo-root>/Project/assets/0.6 atm/RS 0-8-6084306-569-1-6-224483-4959.sc",
          "A2" },
        { "3. Planet 3 (18.6 atm Dense-Air Terra around K8V Red-Orange Dwarf)",
          "<PLANET_DATA_DIR>/18 atm/Gaia DR3 2586434429547657600.sc",
          "3" },
        { "4. Planet 3a (138.8 atm Binary-Locked Ocean Terra around F2V Star)",
          "<PLANET_DATA_DIR>/139 atm/Gaia DR3 1137679322804863872.sc",
          "3a" }
    };

    std::vector<ResolvedWorldProfile> resolved;

    for (const auto& w : worlds)
    {
        const auto catalog = parse_sc_catalog(w.sc_path);
        check_assert(!catalog.empty(), "Catalog parsed non-empty");
        const auto prof = resolve_world_profile(catalog, w.body_name);
        check_assert(prof.found, "Target body found in catalog");
        resolved.push_back(prof);

        std::printf("--------------------------------------------------------------------------------\n");
        std::printf("%s\n", w.label);
        std::printf("--------------------------------------------------------------------------------\n");
        std::printf("  Object / Class     : %s \"%s\" (%s)  |  Parent: \"%s\"\n",
                    prof.object_type.c_str(), prof.body_name.c_str(),
                    prof.body_class.c_str(), prof.immediate_parent.c_str());
        std::printf("  Host Star          : \"%s\" (%s, L = %.4f L_sun, M = %.4f M_sun)\n",
                    prof.host_star_name.c_str(), prof.host_star_class.c_str(),
                    prof.host_star_luminosity_sol, prof.host_star_mass_sol);
        if (prof.in_binary_planet_pair)
        {
            std::printf("  Binary Companion   : \"%s\" at separation %.1f km (Local Period = %.3f Earth days = %.2f h)\n",
                        prof.binary_companion_name.c_str(),
                        prof.binary_separation_km,
                        prof.local_orbit.period_days,
                        prof.local_orbit.period_days * 24.0);
        }
        std::printf("  Radius & Mass      : %.2f km  |  %.4f M_earth  |  Gravity = %.3f g  |  v_esc = %.2f km/s\n",
                    prof.radius_km, prof.mass_earth, prof.surface_gravity_g, prof.escape_velocity_kms);
        std::printf("  Atmosphere & Sea   : %.3f atm (rho = %.3f kg/m^3, GH = +%.1f K)  |  Sea Datum = %.3f\n",
                    prof.atmosphere_pressure_atm, prof.atmosphere_density_kgm3,
                    prof.greenhouse_k, prof.surface_sea_level);
        std::printf("  Aero Lift Index    : %.2fx Earth ((rho/rho_E)/g — >1.0 enables heavy airships/aircraft!)\n",
                    prof.aerodynamic_lift_index);
        std::printf("  Stellar Orbit      : a = %.5f AU  |  e = %.5f  |  i = %.2f deg  |  Year = %.3f Earth days %s\n",
                    prof.stellar_orbit.semi_major_axis_au,
                    prof.stellar_orbit.eccentricity,
                    prof.stellar_orbit.inclination_deg,
                    prof.stellar_year_earth_days,
                    prof.stellar_orbit.from_state_vectors ? "[Decoded from Cartesian State Vectors]" : "[Explicit Keplerian]");
        std::printf("  Rotation Regime    : %s\n", lock_regime_str(prof.lock_regime));
        std::printf("  Diurnal & Obliquity: Sidereal = %.3f h  |  Solar Day = %.3f h  |  Solar Days/Yr = %.2f  |  Tilt = %.2f deg\n",
                    prof.effective_sidereal_hours,
                    prof.local_solar_day_hours,
                    prof.solar_days_per_year,
                    prof.obliquity_deg);
        std::printf("  Stellar Flux       : Mean = %.1f W/m^2  (Perihelion %.1f .. Aphelion %.1f W/m^2)  |  T_est = %+.1f C\n",
                    prof.mean_stellar_flux_wm2, prof.perihelion_flux_wm2,
                    prof.aphelion_flux_wm2, prof.estimated_mean_temp_c);
        if (prof.has_life)
        {
            std::printf("  Indigenous Life    : %s\n", prof.life_summary.c_str());
        }

        // Plug directly into Project/src/simulation/Calendar.h PlanetaryTimeConfig!
        capitalist::PlanetaryTimeConfig tcfg;
        tcfg.body_name = prof.body_name;
        tcfg.sidereal_rotation_period_hours = prof.effective_sidereal_hours;
        tcfg.orbital_period_days = prof.stellar_year_earth_days;
        tcfg.orbital_eccentricity = prof.stellar_orbit.eccentricity;
        tcfg.obliquity_deg = prof.obliquity_deg;
        tcfg.is_tidally_locked = (prof.lock_regime == LockRegime::StarTidallyLocked);

        const auto start_date = capitalist::CalendarDate::from_civil_holocene(30, 1, 25);
        const auto local_t = capitalist::evaluate_planetary_time(tcfg, start_date);
        std::printf("  Hunix Epoch Check  : 30/01/00025 HE -> Hunix %lld s | Shift Day %lld | Local Solar Day %lld (%02d:%02d)\n\n",
                    static_cast<long long>(local_t.hunix_seconds),
                    static_cast<long long>(local_t.standard_shift_day),
                    static_cast<long long>(local_t.local_solar_day_number),
                    local_t.local_hour, local_t.local_minute);
    }

    // Rigorous Astrophysical Invariant Assertions
    // 1. Earth
    check_assert(std::abs(resolved[0].radius_km - 6378.14) < 1.0, "Earth radius ~6378.14 km");
    check_assert(std::abs(resolved[0].stellar_year_earth_days - 365.25) < 0.5, "Earth year ~365.25 days");
    check_assert(std::abs(resolved[0].local_solar_day_hours - 24.0) < 0.05, "Earth solar day ~24.00 h");

    // 2. A2 (0.69 atm super-earth around G6V Star A)
    check_assert(resolved[1].stellar_orbit.from_state_vectors, "A2 orbit decoded from Cartesian state vectors");
    check_assert(resolved[1].stellar_orbit.semi_major_axis_au > 0.60 && resolved[1].stellar_orbit.semi_major_axis_au < 0.72, "A2 SMA ~0.661 AU");
    check_assert(resolved[1].stellar_year_earth_days > 190.0 && resolved[1].stellar_year_earth_days < 210.0, "A2 year ~198.9 days (NOT hardcoded 365/482!)");
    check_assert(std::abs(resolved[1].surface_gravity_g - 1.718) < 0.03, "A2 surface gravity ~1.72 g");
    check_assert(std::abs(resolved[1].obliquity_deg - 56.465) < 0.1, "A2 extreme axial tilt 56.47 deg");

    // 3. Planet 3 (18.6 atm around K8V star)
    check_assert(resolved[2].stellar_orbit.from_state_vectors, "18atm Planet 3 orbit decoded from state vectors");
    check_assert(resolved[2].atmosphere_pressure_atm > 18.0 && resolved[2].atmosphere_pressure_atm < 19.0, "18atm pressure ~18.61 atm");
    check_assert(resolved[2].aerodynamic_lift_index > 10.0, "18atm aerodynamic lift index > 10x Earth");

    // 4. Planet 3a (138.8 atm binary-locked Terra around F2V star!)
    check_assert(resolved[3].in_binary_planet_pair, "139atm Planet 3a detected as binary planet pair with 3b");
    check_assert(resolved[3].binary_companion_name == "3b", "139atm companion is 3b");
    check_assert(resolved[3].lock_regime == LockRegime::CompanionTidallyLocked, "139atm 3a is companion-locked (NOT star-locked!)");
    check_assert(std::isfinite(resolved[3].local_solar_day_hours) &&
                 resolved[3].local_solar_day_hours > 155.0 && resolved[3].local_solar_day_hours < 175.0,
                 "139atm 3a has finite synodic solar day (~163.8 hours = 6.83 Earth days) relative to F2V star");
    check_assert(resolved[3].local_orbit.eccentricity < 0.05,
                 "139atm 3a-3b tidally locked binary pair is nearly circular (e < 0.05)");
    check_assert(resolved[3].stellar_year_earth_days > 1000.0 && resolved[3].stellar_year_earth_days < 1250.0,
                 "139atm 3a heliocentric year around F2V star ~1120.6 Earth days");
    check_assert(resolved[3].aerodynamic_lift_index > 50.0, "139atm ultra-dense atmosphere gives >50x aero lift");

    std::printf("================================================================================\n");
    std::printf("  VERIFICATION SUMMARY: %d / %d assertions PASSED (%d failed)\n",
                g_passed, g_passed + g_failed, g_failed);
    std::printf("================================================================================\n");

    return (g_failed == 0) ? 0 : 1;
}
