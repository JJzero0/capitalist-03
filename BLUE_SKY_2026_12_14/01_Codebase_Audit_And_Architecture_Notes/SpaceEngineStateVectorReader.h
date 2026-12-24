#pragma once
// ============================================================================
// CAPITALIST 03 — SpaceEngine Full Hierarchy & State-Vector Keplerian Reader
// (Blue Sky R&D Deliverable — 2026-12-14)
//
// Upgrades Project/src/globe/SCBodyReader.h by decoding:
//   1. Full SpaceEngine Cartesian State Vectors inside Orbit { ... }:
//        - GravParam : GM_self in m^3 / s^2
//        - Position  : (x y z) relative to ParentBody in meters (m)
//        - Velocity  : (vx vy vz) relative to ParentBody in meters / Julian day (86,400 s)
//   2. Explicit Keplerian Orbit elements (SemiMajorAxis [AU], Period [Earth yr], Eccentricity)
//   3. Multi-level Parent Chains: Binary Planet Barycenters (e.g. 139 atm "3a" + "3b" -> "3")
//      and Binary Star Barycenters (e.g. 0.6 atm "A2" -> "A" -> "RS 0-8-...")
//   4. Both `TidalLocked true` and `TidalLock true` flags, distinguishing:
//        - Star-locked worlds (infinite solar day -> libration thermal seasons)
//        - Companion-locked binary planets/moons (locked to partner/planet, so they DO
//          experience a finite synodic solar day relative to their host star!)
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace capitalist::blue_sky::astrometry
{
    inline constexpr double kPi              = 3.14159265358979323846;
    inline constexpr double kSecondsPerDay   = 86400.0;
    inline constexpr double kDaysPerJulYear  = 365.25;
    inline constexpr double kAuMeters        = 1.495978707e11;
    inline constexpr double kGmSunSI         = 1.32712440018e20; // m^3 / s^2
    inline constexpr double kGmEarthSI       = 3.986004418e14;   // m^3 / s^2
    inline constexpr double kEarthRadiusKm   = 6378.137;
    inline constexpr double kEarthGravityMs2 = 9.80665;
    inline constexpr double kSolarConstWm2   = 1361.0;
    inline constexpr double kStefanBoltzmann = 5.670374419e-8;
    inline constexpr double kRhoAirEarth     = 1.225;            // kg / m^3

    struct Vec3d
    {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;

        [[nodiscard]] double norm2() const noexcept { return x * x + y * y + z * z; }
        [[nodiscard]] double norm()  const noexcept { return std::sqrt(norm2()); }
    };

    inline double dot(Vec3d a, Vec3d b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline Vec3d cross(Vec3d a, Vec3d b) noexcept
    {
        return Vec3d{
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }

    struct KeplerSolution
    {
        bool   valid                = false;
        bool   from_state_vectors   = false;
        double semi_major_axis_m    = 0.0;
        double semi_major_axis_au   = 0.0;
        double eccentricity         = 0.0;
        double inclination_deg      = 0.0;
        double period_days          = 0.0;
        double periapsis_km         = 0.0;
        double apoapsis_km          = 0.0;
    };

    struct RawSCObject
    {
        std::string object_type; // Star, Barycenter, Planet, Moon, DwarfPlanet, Asteroid
        std::string name;
        std::string parent_body;
        std::string body_class;

        double radius_km              = 0.0;
        double mass_earth             = 0.0;
        double mass_sol               = 0.0;
        double luminosity_sol         = 0.0;
        double teff_k                 = 0.0;

        double rotation_period_hours  = 0.0;
        bool   has_rotation_period    = false;
        double obliquity_deg          = 0.0;
        double albedo_bond            = 0.30;
        bool   tidal_locked           = false;

        double atmosphere_pressure    = 0.0;
        double atmosphere_density     = 0.0;
        double atmosphere_greenhouse  = 0.0;
        double surface_sea_level      = 0.0;
        double surface_humidity       = 0.0;
        double bump_height_km         = 10.0;
        double bump_offset_km         = 0.0;

        bool   has_atmosphere         = false;
        bool   has_ocean              = false;
        bool   has_life               = false;
        std::string life_class;
        std::string life_type;
        std::string life_biome;

        // Orbit raw properties
        bool   has_orbit              = false;
        double grav_param_si          = 0.0; // m^3 / s^2
        bool   has_state_vectors      = false;
        Vec3d  position_m{};
        Vec3d  velocity_m_per_day{};

        bool   has_explicit_kepler    = false;
        double explicit_sma_au        = 0.0;
        double explicit_period_yr     = 0.0;
        double explicit_eccentricity  = 0.0;
        double explicit_incl_deg      = 0.0;
    };

    enum class LockRegime
    {
        FreeRotating,          // Normal axial rotation (e.g. Earth, A2, 18 atm Planet 3)
        StarTidallyLocked,     // 1:1 locked to host star -> infinite solar day, libration seasons
        CompanionTidallyLocked // 1:1 locked to binary partner or parent planet -> finite solar day!
    };

    struct ResolvedWorldProfile
    {
        bool        found                     = false;
        std::string body_name;
        std::string object_type;
        std::string body_class;
        std::string immediate_parent;
        std::string host_star_name;
        std::string host_star_class;
        double      host_star_luminosity_sol  = 1.0;
        double      host_star_mass_sol        = 1.0;
        bool        in_binary_planet_pair     = false;
        std::string binary_companion_name;
        double      binary_separation_km      = 0.0;

        // Physical body parameters
        double      radius_km                 = 0.0;
        double      mass_earth                = 0.0;
        double      surface_gravity_g         = 0.0;
        double      escape_velocity_kms       = 0.0;
        double      obliquity_deg             = 0.0;
        double      surface_sea_level         = 0.0;
        double      atmosphere_pressure_atm   = 0.0;
        double      atmosphere_density_kgm3   = 0.0;
        double      greenhouse_k              = 0.0;
        bool        has_life                  = false;
        std::string life_summary;

        // Local orbit (e.g. around binary barycenter or parent planet)
        KeplerSolution local_orbit;

        // Heliocentric / stellar orbit (governs annual thermal year & insolation!)
        KeplerSolution stellar_orbit;

        // Rotation & Hunix Calendar Inputs
        LockRegime  lock_regime               = LockRegime::FreeRotating;
        double      effective_sidereal_hours  = 24.0;
        double      local_solar_day_hours     = 24.0; // inf only if StarTidallyLocked
        double      stellar_year_earth_days   = 365.25636;
        double      solar_days_per_year       = 365.25636;
        double      max_libration_deg         = 0.0;

        // Thermodynamics & Logistics Ratios
        double      mean_stellar_flux_wm2     = 1361.0;
        double      perihelion_flux_wm2       = 1361.0;
        double      aphelion_flux_wm2         = 1361.0;
        double      estimated_mean_temp_c     = 15.0;
        double      aerodynamic_lift_index    = 1.0; // (rho / rho_E) / g_rel : >1 means easier flight than Earth!
    };

    namespace detail
    {
        inline std::string trim(const std::string& s)
        {
            const auto a = s.find_first_not_of(" \t\r\n");
            if (a == std::string::npos) return "";
            const auto b = s.find_last_not_of(" \t\r\n");
            return s.substr(a, b - a + 1);
        }

        inline std::string strip_line_comment(const std::string& s)
        {
            bool in_quotes = false;
            for (std::size_t i = 0; i + 1 < s.size(); ++i)
            {
                if (s[i] == '"') in_quotes = !in_quotes;
                if (!in_quotes && s[i] == '/' && s[i + 1] == '/')
                {
                    return s.substr(0, i);
                }
            }
            return s;
        }

        inline std::string unquote(const std::string& s)
        {
            const std::string t = trim(s);
            if (t.size() >= 2 && t.front() == '"' && t.back() == '"')
            {
                return t.substr(1, t.size() - 2);
            }
            return t;
        }

        inline bool parse_double(const std::string& s, double& out)
        {
            const std::string t = trim(s);
            if (t.empty()) return false;
            char* end = nullptr;
            const double val = std::strtod(t.c_str(), &end);
            if (end == t.c_str() || !std::isfinite(val)) return false;
            out = val;
            return true;
        }

        inline bool parse_vec3(const std::string& s, Vec3d& out)
        {
            std::string clean = s;
            for (char& c : clean)
            {
                if (c == '(' || c == ')' || c == ',') c = ' ';
            }
            std::istringstream iss(clean);
            double x = 0.0, y = 0.0, z = 0.0;
            if (!(iss >> x >> y >> z)) return false;
            out = Vec3d{ x, y, z };
            return true;
        }

        inline bool is_ident_only(const std::string& s)
        {
            if (s.empty()) return false;
            for (char c : s)
            {
                const unsigned char u = static_cast<unsigned char>(c);
                if (!std::isalnum(u) && c != '_' && c != '-') return false;
            }
            return true;
        }

        inline double effective_gm_si(const RawSCObject& obj)
        {
            if (obj.grav_param_si > 0.0) return obj.grav_param_si;
            if (obj.mass_sol > 0.0)      return obj.mass_sol * kGmSunSI;
            if (obj.mass_earth > 0.0)    return obj.mass_earth * kGmEarthSI;
            return 0.0;
        }
    } // namespace detail

    // Solve Keplerian orbital elements from relative position r_m [m], v_mday [m/day], and effective mu [m^3/s^2].
    // Note: For a body orbiting a 2-body Barycenter where r_m and v_mday are barycentric coordinates:
    //   r_bary = (M_other / M_tot) * r_rel  =>  mu_bary = G * M_other^3 / M_tot^2,
    //   which yields the EXACT barycentric ellipse semi-major axis a_bary, while full two-body separation is
    //   a_rel = a_bary * (M_tot / M_other), and orbital period T = 2*pi * sqrt(a_bary^3 / mu_bary) == 2*pi * sqrt(a_rel^3 / (G*M_tot))!
    inline KeplerSolution solve_kepler_from_state_vectors(
        Vec3d r_m,
        Vec3d v_mday,
        double mu_effective_si,
        double distance_scale_to_relative = 1.0)
    {
        KeplerSolution sol;
        const double r = r_m.norm();
        if (r <= 0.0 || mu_effective_si <= 0.0) return sol;

        const Vec3d v_ms{
            v_mday.x / kSecondsPerDay,
            v_mday.y / kSecondsPerDay,
            v_mday.z / kSecondsPerDay
        };
        const double v2 = v_ms.norm2();

        // Vis-viva equation: 1 / a = 2 / r - v^2 / mu
        const double inv_a = (2.0 / r) - (v2 / mu_effective_si);
        if (inv_a <= 1e-18) return sol; // Parabolic / hyperbolic unbound trajectory

        const double a_bary_m = 1.0 / inv_a;
        const double a_rel_m  = a_bary_m * distance_scale_to_relative;

        // Angular momentum h = r x v
        const Vec3d h = cross(r_m, v_ms);
        const double h_norm = h.norm();

        // Eccentricity vector: e_vec = ((v^2 - mu/r)*r - (r.v)*v) / mu
        const double rv = dot(r_m, v_ms);
        const Vec3d e_vec{
            ((v2 - mu_effective_si / r) * r_m.x - rv * v_ms.x) / mu_effective_si,
            ((v2 - mu_effective_si / r) * r_m.y - rv * v_ms.y) / mu_effective_si,
            ((v2 - mu_effective_si / r) * r_m.z - rv * v_ms.z) / mu_effective_si
        };
        const double ecc = e_vec.norm();

        double incl_deg = 0.0;
        if (h_norm > 0.0)
        {
            incl_deg = std::acos(std::clamp(h.z / h_norm, -1.0, 1.0)) * (180.0 / kPi);
        }

        const double period_sec = 2.0 * kPi * std::sqrt((a_bary_m * a_bary_m * a_bary_m) / mu_effective_si);

        sol.valid              = true;
        sol.from_state_vectors = true;
        sol.semi_major_axis_m  = a_rel_m;
        sol.semi_major_axis_au = a_rel_m / kAuMeters;
        sol.eccentricity       = ecc;
        sol.inclination_deg    = incl_deg;
        sol.period_days        = period_sec / kSecondsPerDay;
        sol.periapsis_km       = (a_rel_m * (1.0 - ecc)) / 1000.0;
        sol.apoapsis_km        = (a_rel_m * (1.0 + ecc)) / 1000.0;
        return sol;
    }

    inline std::vector<RawSCObject> parse_sc_catalog(const std::string& file_path)
    {
        std::vector<RawSCObject> objects;
        std::ifstream file(file_path, std::ios::binary);
        if (!file) return objects;

        std::ostringstream buf;
        buf << file.rdbuf();
        std::string text = buf.str();

        // Strip UTF-8 BOM if present
        if (text.size() >= 3 &&
            static_cast<unsigned char>(text[0]) == 0xEF &&
            static_cast<unsigned char>(text[1]) == 0xBB &&
            static_cast<unsigned char>(text[2]) == 0xBF)
        {
            text.erase(0, 3);
        }

        std::istringstream stream(text);
        std::vector<std::string> lines;
        for (std::string line; std::getline(stream, line); )
        {
            lines.push_back(detail::trim(detail::strip_line_comment(line)));
        }

        int global_depth = 0;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const std::string& hdr = lines[i];
            if (global_depth == 0 && !hdr.empty())
            {
                const auto q1 = hdr.find('"');
                const auto q2 = (q1 != std::string::npos) ? hdr.find('"', q1 + 1) : std::string::npos;
                if (q1 != std::string::npos && q2 != std::string::npos)
                {
                    const std::string otype = detail::trim(hdr.substr(0, q1));
                    const std::string oname = hdr.substr(q1 + 1, q2 - q1 - 1);
                    if (otype == "Star" || otype == "Barycenter" || otype == "Planet" ||
                        otype == "Moon" || otype == "DwarfPlanet" || otype == "Asteroid")
                    {
                        RawSCObject obj;
                        obj.object_type = otype;
                        obj.name        = oname;

                        std::vector<std::string> sections;
                        std::string pending_sec;
                        bool opened = false;
                        int depth = 0;

                        std::size_t j = i;
                        for (; j < lines.size(); ++j)
                        {
                            const std::string& ln = lines[j];
                            if (ln.empty()) continue;

                            if (j == i)
                            {
                                if (ln.find('{') != std::string::npos)
                                {
                                    opened = true;
                                    depth = 1;
                                }
                                continue;
                            }

                            if (!opened)
                            {
                                if (ln == "{")
                                {
                                    opened = true;
                                    depth = 1;
                                    continue;
                                }
                            }

                            if (ln == "{")
                            {
                                ++depth;
                                sections.push_back(pending_sec);
                                pending_sec.clear();
                                continue;
                            }
                            if (ln == "}")
                            {
                                --depth;
                                pending_sec.clear();
                                if (!sections.empty()) sections.pop_back();
                                if (opened && depth <= 0) break;
                                continue;
                            }

                            const auto brace_pos = ln.find('{');
                            if (brace_pos != std::string::npos)
                            {
                                const std::string sec_name = detail::trim(ln.substr(0, brace_pos));
                                ++depth;
                                sections.push_back(sec_name);
                                pending_sec.clear();
                                if (ln.find('}', brace_pos + 1) != std::string::npos)
                                {
                                    --depth;
                                    if (!sections.empty()) sections.pop_back();
                                }
                                continue;
                            }

                            if (detail::is_ident_only(ln))
                            {
                                pending_sec = ln;
                                if (ln == "NoAtmosphere") obj.has_atmosphere = false;
                                continue;
                            }

                            pending_sec.clear();
                            std::istringstream kv(ln);
                            std::string key;
                            kv >> key;
                            std::string val;
                            std::getline(kv, val);
                            val = detail::trim(val);

                            std::string full_key;
                            for (const auto& sec : sections)
                            {
                                if (!sec.empty())
                                {
                                    if (!full_key.empty()) full_key += ".";
                                    full_key += sec;
                                }
                            }
                            if (!full_key.empty()) full_key += ".";
                            full_key += key;

                            // Map top-level and nested properties
                            if (full_key == "ParentBody") obj.parent_body = detail::unquote(val);
                            else if (full_key == "Class") obj.body_class = detail::unquote(val);
                            else if (full_key == "Radius") detail::parse_double(val, obj.radius_km);
                            else if (full_key == "Mass") detail::parse_double(val, obj.mass_earth);
                            else if (full_key == "MassSol") detail::parse_double(val, obj.mass_sol);
                            else if (full_key == "Luminosity") detail::parse_double(val, obj.luminosity_sol);
                            else if (full_key == "Teff" || full_key == "Temperature") detail::parse_double(val, obj.teff_k);
                            else if (full_key == "RotationPeriod")
                            {
                                if (detail::parse_double(val, obj.rotation_period_hours))
                                    obj.has_rotation_period = true;
                            }
                            else if (full_key == "Obliquity") detail::parse_double(val, obj.obliquity_deg);
                            else if (full_key == "AlbedoBond") detail::parse_double(val, obj.albedo_bond);
                            else if (full_key == "TidalLocked" || full_key == "TidalLock")
                            {
                                obj.tidal_locked = (val == "true" || val == "True" || val == "1");
                            }
                            else if (full_key == "Atmosphere.Pressure")
                            {
                                if (detail::parse_double(val, obj.atmosphere_pressure) && obj.atmosphere_pressure > 0.0)
                                    obj.has_atmosphere = true;
                            }
                            else if (full_key == "Atmosphere.Density") detail::parse_double(val, obj.atmosphere_density);
                            else if (full_key == "Atmosphere.Greenhouse") detail::parse_double(val, obj.atmosphere_greenhouse);
                            else if (full_key == "Surface.seaLevel")
                            {
                                if (detail::parse_double(val, obj.surface_sea_level) && obj.surface_sea_level > 0.0)
                                    obj.has_ocean = true;
                            }
                            else if (full_key == "Surface.humidity") detail::parse_double(val, obj.surface_humidity);
                            else if (full_key == "Surface.BumpHeight") detail::parse_double(val, obj.bump_height_km);
                            else if (full_key == "Surface.BumpOffset") detail::parse_double(val, obj.bump_offset_km);
                            else if (full_key == "Life.Class") { obj.has_life = true; obj.life_class = detail::unquote(val); }
                            else if (full_key == "Life.Type")  { obj.has_life = true; obj.life_type  = detail::unquote(val); }
                            else if (full_key == "Life.Biome") { obj.has_life = true; obj.life_biome = detail::unquote(val); }
                            else if (full_key == "Orbit.GravParam")
                            {
                                obj.has_orbit = true;
                                detail::parse_double(val, obj.grav_param_si);
                            }
                            else if (full_key == "Orbit.Position")
                            {
                                obj.has_orbit = true;
                                if (detail::parse_vec3(val, obj.position_m)) obj.has_state_vectors = true;
                            }
                            else if (full_key == "Orbit.Velocity")
                            {
                                obj.has_orbit = true;
                                detail::parse_vec3(val, obj.velocity_m_per_day);
                            }
                            else if (full_key == "Orbit.SemiMajorAxis")
                            {
                                obj.has_orbit = true;
                                if (detail::parse_double(val, obj.explicit_sma_au)) obj.has_explicit_kepler = true;
                            }
                            else if (full_key == "Orbit.Period")
                            {
                                obj.has_orbit = true;
                                if (detail::parse_double(val, obj.explicit_period_yr)) obj.has_explicit_kepler = true;
                            }
                            else if (full_key == "Orbit.Eccentricity") detail::parse_double(val, obj.explicit_eccentricity);
                            else if (full_key == "Orbit.Inclination")  detail::parse_double(val, obj.explicit_incl_deg);
                        }

                        objects.push_back(std::move(obj));
                        i = j;
                        continue;
                    }
                }
            }

            for (char c : hdr)
            {
                if (c == '{') ++global_depth;
                else if (c == '}') --global_depth;
            }
        }

        return objects;
    }

    inline ResolvedWorldProfile resolve_world_profile(
        const std::vector<RawSCObject>& catalog,
        const std::string& target_name)
    {
        ResolvedWorldProfile out;
        std::unordered_map<std::string, const RawSCObject*> by_name;
        for (const auto& obj : catalog)
        {
            by_name[obj.name] = &obj;
            // Register slash aliases like "Earth/Terra" or "Sun/Sol"
            const auto slash = obj.name.find('/');
            if (slash != std::string::npos)
            {
                by_name[obj.name.substr(0, slash)] = &obj;
                by_name[obj.name.substr(slash + 1)] = &obj;
            }
        }

        auto it = by_name.find(target_name);
        if (it == by_name.end()) return out;
        const RawSCObject* body = it->second;

        out.found                   = true;
        out.body_name               = body->name;
        out.object_type             = body->object_type;
        out.body_class              = body->body_class;
        out.immediate_parent        = body->parent_body;
        out.radius_km               = body->radius_km;
        out.mass_earth              = body->mass_earth;
        out.obliquity_deg           = body->obliquity_deg;
        out.surface_sea_level       = body->surface_sea_level;
        out.atmosphere_pressure_atm = body->atmosphere_pressure;
        out.atmosphere_density_kgm3 = body->atmosphere_density > 0.0 ? body->atmosphere_density : (body->atmosphere_pressure * kRhoAirEarth);
        out.greenhouse_k            = body->atmosphere_greenhouse;
        out.has_life                = body->has_life;
        if (body->has_life)
        {
            out.life_summary = body->life_type + " " + body->life_class + " (" + body->life_biome + ")";
        }

        if (out.radius_km > 0.0 && out.mass_earth > 0.0)
        {
            const double r_m = out.radius_km * 1000.0;
            const double gm  = out.mass_earth * kGmEarthSI;
            const double g_ms2 = gm / (r_m * r_m);
            out.surface_gravity_g   = g_ms2 / kEarthGravityMs2;
            out.escape_velocity_kms = std::sqrt(2.0 * gm / r_m) / 1000.0;
        }

        auto solve_node_orbit = [&](const RawSCObject* child, const RawSCObject* parent) -> KeplerSolution
        {
            KeplerSolution k;
            if (!child || !parent) return k;

            if (child->has_state_vectors && child->position_m.norm() > 0.0)
            {
                const double mu_child  = detail::effective_gm_si(*child);
                const double mu_parent = detail::effective_gm_si(*parent);

                if (parent->object_type == "Barycenter" && mu_parent > mu_child && mu_child > 0.0)
                {
                    // Find dominant binary partner sharing this Barycenter (ignoring small outer moons like 3c!)
                    const RawSCObject* partner = nullptr;
                    double best_partner_mu = 0.0;
                    for (const auto& cand : catalog)
                    {
                        if (&cand != child && cand.parent_body == parent->name && cand.name != parent->name)
                        {
                            const double c_mu = detail::effective_gm_si(cand);
                            if (c_mu > best_partner_mu)
                            {
                                best_partner_mu = c_mu;
                                partner = &cand;
                            }
                        }
                    }
                    if (partner && partner->has_state_vectors && best_partner_mu > 0.0)
                    {
                        // Exact two-body relative state vector (r_a - r_b, v_a - v_b) immune to 3rd-moon barycenter offset!
                        const Vec3d r_rel{
                            child->position_m.x - partner->position_m.x,
                            child->position_m.y - partner->position_m.y,
                            child->position_m.z - partner->position_m.z
                        };
                        const Vec3d v_rel{
                            child->velocity_m_per_day.x - partner->velocity_m_per_day.x,
                            child->velocity_m_per_day.y - partner->velocity_m_per_day.y,
                            child->velocity_m_per_day.z - partner->velocity_m_per_day.z
                        };
                        return solve_kepler_from_state_vectors(r_rel, v_rel, mu_child + best_partner_mu, 1.0);
                    }
                    const double mu_other = mu_parent - mu_child;
                    const double mu_pair  = mu_child + mu_other;
                    const double mu_bary  = (mu_other * mu_other * mu_other) / (mu_pair * mu_pair);
                    const double scale_to_separation = mu_pair / mu_other;
                    return solve_kepler_from_state_vectors(child->position_m, child->velocity_m_per_day, mu_bary, scale_to_separation);
                }
                else
                {
                    return solve_kepler_from_state_vectors(child->position_m, child->velocity_m_per_day, mu_parent + mu_child, 1.0);
                }
            }

            if (child->has_explicit_kepler)
            {
                k.valid              = true;
                k.from_state_vectors = false;
                k.semi_major_axis_au = child->explicit_sma_au;
                k.semi_major_axis_m  = child->explicit_sma_au * kAuMeters;
                k.eccentricity       = child->explicit_eccentricity;
                k.inclination_deg    = child->explicit_incl_deg;
                if (child->explicit_period_yr > 0.0)
                {
                    k.period_days = child->explicit_period_yr * kDaysPerJulYear;
                }
                else if (k.semi_major_axis_m > 0.0)
                {
                    const double mu = detail::effective_gm_si(*parent) + detail::effective_gm_si(*child);
                    if (mu > 0.0)
                    {
                        k.period_days = (2.0 * kPi * std::sqrt(std::pow(k.semi_major_axis_m, 3.0) / mu)) / kSecondsPerDay;
                    }
                }
                k.periapsis_km = (k.semi_major_axis_m * (1.0 - k.eccentricity)) / 1000.0;
                k.apoapsis_km  = (k.semi_major_axis_m * (1.0 + k.eccentricity)) / 1000.0;
            }
            return k;
        };

        const RawSCObject* imm_parent = nullptr;
        if (auto pit = by_name.find(body->parent_body); pit != by_name.end() && pit->second != body)
        {
            imm_parent = pit->second;
            out.local_orbit = solve_node_orbit(body, imm_parent);
        }

        // Detect binary planet / companion hierarchy and climb to Host Star
        if (imm_parent && imm_parent->object_type == "Barycenter")
        {
            for (const auto& cand : catalog)
            {
                if (&cand != body && cand.parent_body == imm_parent->name && cand.name != imm_parent->name)
                {
                    out.in_binary_planet_pair = true;
                    out.binary_companion_name = cand.name;
                    out.binary_separation_km  = out.local_orbit.semi_major_axis_m / 1000.0;
                    break;
                }
            }
        }

        // Walk ancestor chain to find the host Star (and the heliocentric orbit around that Star)
        const RawSCObject* cur = body;
        const RawSCObject* host_star = nullptr;
        for (int depth = 0; depth < 8 && cur != nullptr; ++depth)
        {
            auto pit = by_name.find(cur->parent_body);
            if (pit == by_name.end() || pit->second == cur) break;
            const RawSCObject* par = pit->second;
            if (par->object_type == "Star")
            {
                host_star = par;
                out.stellar_orbit = solve_node_orbit(cur, par);
                break;
            }
            // Also handle Earth-Moon Barycenter orbiting Sun in SolarSys.sc
            if (par->object_type == "Barycenter")
            {
                auto gpit = by_name.find(par->parent_body);
                if (gpit != by_name.end() && gpit->second->object_type == "Star")
                {
                    host_star = gpit->second;
                    out.stellar_orbit = solve_node_orbit(par, host_star);
                    break;
                }
            }
            cur = par;
        }

        if (!out.stellar_orbit.valid)
        {
            out.stellar_orbit = out.local_orbit;
        }

        if (host_star)
        {
            out.host_star_name           = host_star->name;
            out.host_star_class          = host_star->body_class;
            out.host_star_luminosity_sol = host_star->luminosity_sol > 0.0 ? host_star->luminosity_sol : 1.0;
            out.host_star_mass_sol       = host_star->mass_sol > 0.0 ? host_star->mass_sol : 1.0;
        }

        out.stellar_year_earth_days = out.stellar_orbit.valid && out.stellar_orbit.period_days > 0.0
            ? out.stellar_orbit.period_days
            : 365.25636;

        // Resolve Tidal Lock vs Companion Lock vs Free Rotation
        if (body->tidal_locked)
        {
            if (imm_parent && imm_parent->object_type == "Star")
            {
                out.lock_regime              = LockRegime::StarTidallyLocked;
                out.effective_sidereal_hours = out.stellar_year_earth_days * 24.0;
                out.local_solar_day_hours    = std::numeric_limits<double>::infinity();
                out.solar_days_per_year      = 0.0;
                out.max_libration_deg        = 2.0 * out.stellar_orbit.eccentricity * (180.0 / kPi);
            }
            else
            {
                // Locked to binary partner (e.g. 139 atm "3a" locked to "3b"!) or parent gas giant:
                // Its sidereal spin equals its LOCAL binary/moon orbital period, so relative to the Star
                // it DOES rotate and has a finite synodic solar day!
                out.lock_regime = LockRegime::CompanionTidallyLocked;
                const double local_period_h = (out.local_orbit.valid && out.local_orbit.period_days > 0.0)
                    ? (out.local_orbit.period_days * 24.0)
                    : (body->has_rotation_period ? body->rotation_period_hours : 24.0);
                out.effective_sidereal_hours = local_period_h;
            }
        }
        else
        {
            out.lock_regime = LockRegime::FreeRotating;
            out.effective_sidereal_hours = (body->has_rotation_period && body->rotation_period_hours != 0.0)
                ? std::abs(body->rotation_period_hours)
                : 23.9344694;
        }

        if (out.lock_regime != LockRegime::StarTidallyLocked)
        {
            const double year_h = out.stellar_year_earth_days * 24.0;
            const double inv_solar = (1.0 / out.effective_sidereal_hours) - (1.0 / year_h);
            if (std::abs(inv_solar) <= 1e-9)
            {
                out.local_solar_day_hours = std::numeric_limits<double>::infinity();
                out.solar_days_per_year   = 0.0;
            }
            else
            {
                out.local_solar_day_hours = std::abs(1.0 / inv_solar);
                out.solar_days_per_year   = year_h / out.local_solar_day_hours;
            }
        }

        // Stellar flux & energy balance estimate
        const double sma_au = (out.stellar_orbit.valid && out.stellar_orbit.semi_major_axis_au > 0.0)
            ? out.stellar_orbit.semi_major_axis_au
            : 1.0;
        const double ecc = out.stellar_orbit.valid ? out.stellar_orbit.eccentricity : 0.0167;
        const double q_au = sma_au * std::max(0.01, 1.0 - ecc);
        const double Q_au = sma_au * (1.0 + ecc);

        out.mean_stellar_flux_wm2 = kSolarConstWm2 * (out.host_star_luminosity_sol / (sma_au * sma_au));
        out.perihelion_flux_wm2   = kSolarConstWm2 * (out.host_star_luminosity_sol / (q_au * q_au));
        out.aphelion_flux_wm2     = kSolarConstWm2 * (out.host_star_luminosity_sol / (Q_au * Q_au));

        const double absorbed = out.mean_stellar_flux_wm2 * (1.0 - std::clamp(body->albedo_bond, 0.0, 0.99));
        const double t_eq_k   = std::pow(absorbed / (4.0 * kStefanBoltzmann), 0.25);
        out.estimated_mean_temp_c = (t_eq_k + out.greenhouse_k) - 273.15;

        if (out.surface_gravity_g > 0.0 && out.atmosphere_density_kgm3 > 0.0)
        {
            out.aerodynamic_lift_index = (out.atmosphere_density_kgm3 / kRhoAirEarth) / out.surface_gravity_g;
        }
        else
        {
            out.aerodynamic_lift_index = 0.0;
        }

        return out;
    }
} // namespace capitalist::blue_sky::astrometry
