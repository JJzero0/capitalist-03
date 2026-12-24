#pragma once
// ============================================================================
// CAPITALIST 03 — Track 02 Blue Sky R&D
// EpistemicSocialEngine.h
//
// Three-Tier Epistemic Architecture (Factual_GODSEYE / KnownToPlayer / KnownToPublic),
// Mortal In-World Player vs. Superman Solar Mode + Tamper-Evident Watermark,
// Character Biology & Era-Gated Surgical Transition, Lorelei 14+12 Biometric
// Disguise & Bayesian Encounter Recognition, and Zero-Script Emergent Social
// & Double-Entry Financial Leverage Engine.
//
// Pure C++20 Header-Only Library (Zero External Dependencies).
// Seamless C++20 Structural Concept Interop with SimulationTypes.h & Calendar.h.
// ============================================================================

#ifndef TABLE_META
#if defined(__clang__)
#define TABLE_META(text) __attribute__((annotate(text)))
#else
#define TABLE_META(text)
#endif
#endif

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace capitalist::epistemic
{
    // ========================================================================
    // 1. UNIVERSAL HUNIX TIME & ENTITY HANDLE INTEROP (Calendar.h / SimulationTypes.h)
    // ========================================================================

    inline constexpr std::int64_t kStandardSecondsPerDay    = 86400LL;
    inline constexpr std::int64_t kHunixEpochOffsetSeconds  = 377705116800LL; // 4,371,587 days (01/01/00001 HE -> 01/01/1970 CE)
    inline constexpr std::uint32_t kInvalidSlot             = 0xFFFFFFFFu;
    inline constexpr std::uint32_t kInvalidPersonaId        = 0u;

    // Zero-cost structural handle compatible with capitalist::EntityId { uint64_t slot, generation }.
    struct EntityHandle
    {
        std::uint64_t slot       = 0;
        std::uint64_t generation = 0;

        constexpr EntityHandle() noexcept = default;
        constexpr EntityHandle(std::uint64_t s, std::uint64_t g) noexcept : slot(s), generation(g) {}

        template <typename T>
            requires (!std::same_as<std::remove_cvref_t<T>, EntityHandle>) &&
                     requires(const T& id) {
                         { id.slot } -> std::convertible_to<std::uint64_t>;
                         { id.generation } -> std::convertible_to<std::uint64_t>;
                     }
        constexpr EntityHandle(const T& other) noexcept
            : slot(static_cast<std::uint64_t>(other.slot)),
              generation(static_cast<std::uint64_t>(other.generation))
        {
        }

        template <typename T>
            requires (!std::same_as<std::remove_cvref_t<T>, EntityHandle>) &&
                     requires(T id) {
                         id.slot = std::uint64_t{};
                         id.generation = std::uint64_t{};
                     }
        constexpr operator T() const noexcept
        {
            T out{};
            out.slot       = slot;
            out.generation = generation;
            return out;
        }

        [[nodiscard]] constexpr bool valid() const noexcept { return generation != 0; }
        constexpr bool operator==(const EntityHandle&) const noexcept = default;
    };

    // Exact Howard Hinnant proleptic Gregorian + 5-digit Holocene Era (HE) calendar,
    // byte-identical to Project/src/simulation/Calendar.h.
    struct HunixDate
    {
        std::int64_t unix_time = 0;

        constexpr HunixDate() noexcept = default;
        constexpr explicit HunixDate(std::int64_t unix_sec) noexcept : unix_time(unix_sec) {}

        template <typename CalT>
            requires (!std::same_as<std::remove_cvref_t<CalT>, HunixDate>) &&
                     requires(const CalT& c) {
                         { c.unix_time } -> std::convertible_to<std::int64_t>;
                     }
        constexpr HunixDate(const CalT& other) noexcept : unix_time(static_cast<std::int64_t>(other.unix_time)) {}

        [[nodiscard]] constexpr std::int64_t to_hunix_seconds() const noexcept
        {
            return unix_time + kHunixEpochOffsetSeconds;
        }

        static constexpr HunixDate from_hunix_seconds(std::int64_t hunix_sec) noexcept
        {
            return HunixDate(hunix_sec - kHunixEpochOffsetSeconds);
        }

        static constexpr std::int64_t days_from_civil(int d, int m, int y) noexcept
        {
            y -= (m <= 2);
            const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
            const unsigned yoe     = static_cast<unsigned>(y - era * 400);
            const unsigned doy     = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + static_cast<unsigned>(d) - 1u;
            const unsigned doe     = yoe * 365u + yoe / 4u - yoe / 100u + doy;
            return era * 146097LL + static_cast<std::int64_t>(doe) - 719468LL;
        }

        struct CivilParts
        {
            int day   = 1;
            int month = 1;
            int year  = 1970;
        };

        [[nodiscard]] constexpr CivilParts unpack_civil() const noexcept
        {
            std::int64_t days = unix_time / kStandardSecondsPerDay;
            std::int64_t rem  = unix_time % kStandardSecondsPerDay;
            if (rem < 0)
            {
                rem += kStandardSecondsPerDay;
                days -= 1;
            }
            const std::int64_t z   = days + 719468LL;
            const std::int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
            const unsigned doe     = static_cast<unsigned>(z - era * 146097LL);
            const unsigned yoe     = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
            std::int64_t y         = static_cast<std::int64_t>(yoe) + era * 400LL;
            const unsigned doy     = doe - (365u * yoe + yoe / 4u - yoe / 100u);
            const unsigned mp      = (5u * doy + 2u) / 153u;
            const unsigned d       = doy - (153u * mp + 2u) / 5u + 1u;
            const unsigned m       = mp + (mp < 10u ? 3u : static_cast<unsigned>(-9));
            y += (m <= 2u);
            return CivilParts{ static_cast<int>(d), static_cast<int>(m), static_cast<int>(y) };
        }

        static constexpr HunixDate from_civil_holocene(int d, int m, int holocene_year) noexcept
        {
            const int astro_year = holocene_year - 10000;
            return HunixDate(days_from_civil(d, m, astro_year) * kStandardSecondsPerDay);
        }

        [[nodiscard]] constexpr int get_day() const noexcept { return unpack_civil().day; }
        [[nodiscard]] constexpr int get_month() const noexcept { return unpack_civil().month; }
        [[nodiscard]] constexpr int get_year() const noexcept { return unpack_civil().year; }
        [[nodiscard]] constexpr int get_holocene_year() const noexcept { return unpack_civil().year + 10000; }

        constexpr void advance_days(int days = 1) noexcept
        {
            unix_time += static_cast<std::int64_t>(days) * kStandardSecondsPerDay;
        }

        [[nodiscard]] inline std::string format_holocene(char sep = '/') const
        {
            const CivilParts cp = unpack_civil();
            const int h_year    = cp.year + 10000;
            const int abs_year  = h_year < 0 ? -h_year : h_year;
            char buf[32]{};
            std::snprintf(buf, sizeof(buf), "%02d%c%02d%c%05d", cp.day, sep, cp.month, sep, abs_year);
            return std::string(buf);
        }
    };

    // Exact integer-cents formatter ($1 234.56) matching Money.h / TODO_IDEAS.txt.
    [[nodiscard]] inline std::string format_money_cents(std::int64_t cents)
    {
        const bool neg          = cents < 0;
        const std::uint64_t abs = neg
            ? static_cast<std::uint64_t>(-(cents + 1)) + 1ULL
            : static_cast<std::uint64_t>(cents);
        const std::uint64_t dollars = abs / 100ULL;
        const std::uint64_t rem     = abs % 100ULL;

        std::string d_str = std::to_string(dollars);
        std::string grouped;
        grouped.reserve(d_str.size() + d_str.size() / 3 + 6);
        int count = 0;
        for (int i = static_cast<int>(d_str.size()) - 1; i >= 0; --i)
        {
            grouped.push_back(d_str[static_cast<std::size_t>(i)]);
            ++count;
            if (count == 3 && i != 0)
            {
                grouped.push_back(',');
                count = 0;
            }
        }
        std::reverse(grouped.begin(), grouped.end());

        char tail[8]{};
        std::snprintf(tail, sizeof(tail), ".%02llu", static_cast<unsigned long long>(rem));
        return (neg ? "-$" : "$") + grouped + tail;
    }

    // ========================================================================
    // 2. DETERMINISTIC FAST PRNG (SplitMix64 + xoshiro256**)
    // ========================================================================

    struct SimRng
    {
        std::uint64_t s[4]{};

        static constexpr std::uint64_t splitmix64(std::uint64_t& x) noexcept
        {
            std::uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        }

        constexpr explicit SimRng(std::uint64_t seed = 0xCA917A1157032026ULL) noexcept
        {
            std::uint64_t x = seed;
            for (int i = 0; i < 4; ++i)
            {
                s[i] = splitmix64(x);
            }
        }

        static constexpr std::uint64_t rotl(const std::uint64_t x, int k) noexcept
        {
            return (x << k) | (x >> (64 - k));
        }

        constexpr std::uint64_t next_u64() noexcept
        {
            const std::uint64_t result = rotl(s[1] * 5ULL, 7) * 9ULL;
            const std::uint64_t t      = s[1] << 17;
            s[2] ^= s[0];
            s[3] ^= s[1];
            s[1] ^= s[2];
            s[0] ^= s[3];
            s[2] ^= t;
            s[3] = rotl(s[3], 45);
            return result;
        }

        // Uniform float in [0.0f, 1.0f)
        constexpr float next_float() noexcept
        {
            return static_cast<float>(next_u64() >> 40) * (1.0f / 16777216.0f);
        }

        constexpr float range_float(float lo, float hi) noexcept
        {
            return lo + (hi - lo) * next_float();
        }

        // Inclusive integer range [lo, hi]
        constexpr int range_int(int lo, int hi) noexcept
        {
            if (hi <= lo) return lo;
            const std::uint64_t span = static_cast<std::uint64_t>(hi - lo) + 1ULL;
            return lo + static_cast<int>(next_u64() % span);
        }

        // Box-Muller standard normal approximation (fast deterministic)
        inline float next_gaussian(float mean = 0.0f, float stddev = 1.0f) noexcept
        {
            float u1 = next_float();
            if (u1 < 1e-7f) u1 = 1e-7f;
            const float u2 = next_float();
            const float z0 = std::sqrt(-2.0f * std::log(u1)) * std::cos(6.28318530718f * u2);
            return mean + z0 * stddev;
        }
    };

    // ========================================================================
    // 3. EPISTEMIC TIERS, AGENCY MODES & TAMPER-EVIDENT WATERMARK
    // ========================================================================

    enum class EpistemicTier : std::uint8_t
    {
        Factual_GODSEYE = 0, // Raw ground truth in RAM (dev/debug omniscience ONLY; taints watermark!)
        KnownToPlayer   = 1, // What the mortal in-world player character currently knows or believes
        KnownToPublic   = 2  // Public reputational & civil-registry consensus
    };

    enum class FieldVisibilityTag : std::uint8_t
    {
        LegalPublic           = 0, // Publicly observable in-universe
        LegalScopedToObserver = 1, // Observable only if witnessed/audited/confessed to observer
        GodseyeOnly           = 2  // Dev/Cheat omniscience; visually badged [GODSEYE] when enabled
    };

    enum class AgencyMode : std::uint8_t
    {
        LegalMortal        = 0, // Default: embodied Individual with bounded perception, travel & mortality
        GodseyeReadOnly    = 1, // Mortal body + GODSEYE dev inspection overlay enabled
        Superman_SolarMode = 2  // "Powered by the sun": global instant agency, immortality, sandbox overrides
    };

    namespace WatermarkFlags
    {
        inline constexpr std::uint32_t kCleanLegalMortalRun   = 0u;
        inline constexpr std::uint32_t kTaint_GodseyePeeked   = 1u << 0;
        inline constexpr std::uint32_t kTaint_SupermanActive  = 1u << 1;
        inline constexpr std::uint32_t kTaint_RemoteGlobalAct = 1u << 2;
        inline constexpr std::uint32_t kTaint_DeathBypassed   = 1u << 3;
        inline constexpr std::uint32_t kTaint_EpistemicInject = 1u << 4;
        inline constexpr std::uint32_t kTaint_LedgerOverride  = 1u << 5;
    }

    // Tamper-evident session watermark tracking whether a save/run is a 100% pure
    // "Legal Mortal Run" or ever activated GODSEYE / Superman Solar Mode.
    struct SessionIntegrityWatermark
    {
        std::uint64_t world_seed                = 0;
        std::uint32_t taint_bitmask             = WatermarkFlags::kCleanLegalMortalRun;
        AgencyMode    current_mode              = AgencyMode::LegalMortal;

        std::uint64_t godseye_active_ticks      = 0;
        std::uint64_t godseye_queries_issued    = 0;
        std::uint64_t superman_active_ticks     = 0;
        std::uint64_t superman_interventions    = 0;

        std::int64_t  first_taint_hunix_sec     = -1;
        std::int64_t  last_taint_hunix_sec      = -1;

        // Cryptographic-style rolling chain hash over every taint transition so naive
        // save-file zeroing of `taint_bitmask` fails `verify_integrity_chain()`.
        std::uint64_t rolling_chain_hash        = 0;
        std::uint64_t shadow_event_counter      = 0;

        static constexpr std::uint64_t mix_seal(std::uint64_t h, std::uint64_t payload) noexcept
        {
            std::uint64_t z = h ^ (payload + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2));
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        }

        constexpr void initialize(std::uint64_t seed) noexcept
        {
            world_seed             = seed;
            taint_bitmask          = WatermarkFlags::kCleanLegalMortalRun;
            current_mode           = AgencyMode::LegalMortal;
            godseye_active_ticks   = 0;
            godseye_queries_issued = 0;
            superman_active_ticks  = 0;
            superman_interventions = 0;
            first_taint_hunix_sec  = -1;
            last_taint_hunix_sec   = -1;
            shadow_event_counter   = 0;
            rolling_chain_hash     = mix_seal(0x43415030335F574DULL, seed);
        }

        constexpr void record_taint(std::uint32_t flag, std::int64_t hunix_sec) noexcept
        {
            taint_bitmask |= flag;
            if (first_taint_hunix_sec < 0)
            {
                first_taint_hunix_sec = hunix_sec;
            }
            last_taint_hunix_sec = hunix_sec;
            ++shadow_event_counter;
            rolling_chain_hash = mix_seal(
                rolling_chain_hash,
                (static_cast<std::uint64_t>(flag) << 32) ^ static_cast<std::uint64_t>(hunix_sec) ^ shadow_event_counter
            );
        }

        constexpr void set_agency_mode(AgencyMode mode, std::int64_t hunix_sec) noexcept
        {
            current_mode = mode;
            if (mode == AgencyMode::GodseyeReadOnly)
            {
                record_taint(WatermarkFlags::kTaint_GodseyePeeked, hunix_sec);
            }
            else if (mode == AgencyMode::Superman_SolarMode)
            {
                record_taint(WatermarkFlags::kTaint_SupermanActive | WatermarkFlags::kTaint_GodseyePeeked, hunix_sec);
            }
        }

        constexpr void on_simulation_tick(std::int64_t hunix_sec) noexcept
        {
            if (current_mode == AgencyMode::GodseyeReadOnly)
            {
                ++godseye_active_ticks;
                record_taint(WatermarkFlags::kTaint_GodseyePeeked, hunix_sec);
            }
            else if (current_mode == AgencyMode::Superman_SolarMode)
            {
                ++superman_active_ticks;
                ++godseye_active_ticks;
                record_taint(WatermarkFlags::kTaint_SupermanActive, hunix_sec);
            }
        }

        [[nodiscard]] constexpr std::uint64_t expected_clean_genesis_hash() const noexcept
        {
            return mix_seal(0x43415030335F574DULL, world_seed);
        }

        // Detects both legitimate taint AND save-editing tampering!
        [[nodiscard]] constexpr bool is_tampered() const noexcept
        {
            if (taint_bitmask == 0)
            {
                // If bitmask claims clean, counters must be zero and genesis hash intact.
                if (shadow_event_counter != 0 ||
                    godseye_active_ticks != 0 ||
                    godseye_queries_issued != 0 ||
                    superman_active_ticks != 0 ||
                    superman_interventions != 0 ||
                    first_taint_hunix_sec >= 0)
                {
                    return true;
                }
                return rolling_chain_hash != expected_clean_genesis_hash();
            }
            // If tainted, rolling hash must have diverged from genesis and event counter > 0.
            return shadow_event_counter == 0 || rolling_chain_hash == expected_clean_genesis_hash();
        }

        [[nodiscard]] constexpr bool is_pure_legal_mortal_run() const noexcept
        {
            return (taint_bitmask == WatermarkFlags::kCleanLegalMortalRun) && !is_tampered();
        }

        [[nodiscard]] inline std::string describe_badge() const
        {
            if (is_tampered())
            {
                return "[INTEGRITY VIOLATION: SAVE WATERMARK TAMPERED]";
            }
            if (is_pure_legal_mortal_run())
            {
                return "[VERIFIED LEGAL MORTAL RUN - 0 OMNI/SOLAR OVERRIDES]";
            }
            std::string out = "[TAINTED SANDBOX:";
            if (taint_bitmask & WatermarkFlags::kTaint_GodseyePeeked)   out += " GODSEYE";
            if (taint_bitmask & WatermarkFlags::kTaint_SupermanActive)  out += " SUPERMAN_SOLAR";
            if (taint_bitmask & WatermarkFlags::kTaint_RemoteGlobalAct) out += " REMOTE_ACT";
            if (taint_bitmask & WatermarkFlags::kTaint_DeathBypassed)   out += " IMMORTAL_SAVE";
            if (taint_bitmask & WatermarkFlags::kTaint_EpistemicInject) out += " EPISTEMIC_INJECT";
            if (taint_bitmask & WatermarkFlags::kTaint_LedgerOverride)  out += " LEDGER_EDIT";
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), " | queries=%llu interventions=%llu]",
                static_cast<unsigned long long>(godseye_queries_issued),
                static_cast<unsigned long long>(superman_interventions));
            out += buf;
            return out;
        }
    };

    // Embodied Mortal In-World Player state (EntityType::Individual in EntityStore).
    struct MortalPlayerPresence
    {
        EntityHandle  player_entity{};
        std::uint32_t player_slot                 = 0;
        std::uint32_t region_id                   = 0;
        std::uint32_t city_tile_id                = 0;
        std::int32_t  parcel_lot_x                = 0;  // 10m ground lot X
        std::int32_t  parcel_lot_y                = 0;  // 10m ground lot Y
        std::int32_t  perception_radius_lots      = 15; // 15 lots = 150m direct witness radius
        bool          alive                       = true;
        std::uint32_t designated_heir_slot        = kInvalidSlot;
        std::uint32_t succession_generation_count = 0;
    };

    // ========================================================================
    // 4. CHARACTER BIOLOGY, ERA-GATED TRANSITION, ATTRACTION & MARRIAGE LAW
    //    (100% aligned with CharacterEditor.gd, PortraitCatalog.gd & TODO_IDEAS.txt)
    // ========================================================================

    enum class BiologicalSex : std::uint8_t
    {
        Male   = 0,
        Female = 1
    };

    [[nodiscard]] constexpr const char* sex_to_cstr(BiologicalSex s) noexcept
    {
        return (s == BiologicalSex::Female) ? "Female" : "Male";
    }

    // Matches PortraitCatalog.is_presenting_female(biological_sex, post_op)
    [[nodiscard]] constexpr bool is_default_female_presenting(BiologicalSex bio_sex, bool post_op) noexcept
    {
        return (bio_sex == BiologicalSex::Female && !post_op) ||
               (bio_sex == BiologicalSex::Male && post_op);
    }

    // Underlying attraction weights without anachronistic modern labels.
    struct AttractionProfile
    {
        float attracted_to_male   = 0.0f; // [0.0, 1.0]
        float attracted_to_female = 0.0f; // [0.0, 1.0]

        [[nodiscard]] constexpr float attraction_toward(BiologicalSex target_sex) const noexcept
        {
            return (target_sex == BiologicalSex::Male) ? attracted_to_male : attracted_to_female;
        }
    };

    // Configurable era & jurisdiction marriage + inheritance rules.
    enum class SexVerificationBasis : std::uint8_t
    {
        PresentedPublicPersona = 0, // Loose frontier/parish registry: checks KnownToPublic presented sex
        LegalPapersAndPostOp   = 1, // Civil registry: recognizes legal sex amendment when post_op_transition == true
        StrictBirthBiological  = 2  // Canonical bloodline registry: checks birth BiologicalSex
    };

    enum class LineageInheritanceRule : std::uint8_t
    {
        BiologicalBloodlineOnly = 0, // Entailed dynastic estates require factual biological parentage
        LegalMaritalPresumption = 1, // Spouse's child presumed legal heir unless paternity scandal exposed
        TestamentaryFreedom     = 2  // Modern will / designated heir regardless of bloodline
    };

    struct JurisdictionMarriageLaw
    {
        std::string            jurisdiction_name            = "Port Aurelia Civil Parish (11932 HE)";
        bool                   era_surgical_tech_unlocked   = false; // Gated until modern surgical era (~12000+ HE)
        SexVerificationBasis   sex_verification_basis       = SexVerificationBasis::PresentedPublicPersona;
        bool                   allow_same_sex_marriage      = false;
        bool                   annul_on_identity_fraud      = true;
        LineageInheritanceRule inheritance_rule             = LineageInheritanceRule::LegalMaritalPresumption;
        float                  cultural_nonconformity_stigma = 0.65f; // [0.0, 1.0] scales scandal/blackmail stakes
        std::int64_t           fraud_statutory_fine_cents   = 250000LL; // $2,500.00 statutory civil fine
        std::int32_t           whistleblower_bounty_bp      = 1000;     // 10.00% (1000 bp) of recovered clawback/fine
    };

    // ========================================================================
    // 5. LORELEI 14-DIGIT FACE CODE & 12-DIGIT APPEARANCE CODE + DISGUISE MATH
    //    Exact match to PortraitCatalog.gd & lorelei_parts.json
    // ========================================================================

    struct FaceCode
    {
        // 7 2-digit fields (14 digits total) — Immutable CRANIOFACIAL GENETICS / IDENTITY
        std::uint8_t head     = 1; // [01..04]
        std::uint8_t skin     = 3; // [01..12]
        std::uint8_t eyes     = 1; // [01..24]
        std::uint8_t eyebrows = 1; // [01..13]
        std::uint8_t nose     = 1; // [01..06]
        std::uint8_t mouth    = 1; // [01..27] (01..18 happy, 19..27 sad)
        std::uint8_t freckles = 0; // [00..01]
        std::uint8_t _pad     = 0;

        constexpr bool operator==(const FaceCode& o) const noexcept
        {
            return head == o.head && skin == o.skin && eyes == o.eyes &&
                   eyebrows == o.eyebrows && nose == o.nose &&
                   mouth == o.mouth && freckles == o.freckles;
        }

        constexpr void clamp_valid() noexcept
        {
            head     = static_cast<std::uint8_t>(std::clamp<int>(head,     1, 4));
            skin     = static_cast<std::uint8_t>(std::clamp<int>(skin,     1, 12));
            eyes     = static_cast<std::uint8_t>(std::clamp<int>(eyes,     1, 24));
            eyebrows = static_cast<std::uint8_t>(std::clamp<int>(eyebrows, 1, 13));
            nose     = static_cast<std::uint8_t>(std::clamp<int>(nose,     1, 6));
            mouth    = static_cast<std::uint8_t>(std::clamp<int>(mouth,    1, 27));
            freckles = static_cast<std::uint8_t>(std::clamp<int>(freckles, 0, 1));
        }

        [[nodiscard]] inline std::string encode() const
        {
            FaceCode c = *this;
            c.clamp_valid();
            char buf[20]{};
            std::snprintf(buf, sizeof(buf), "%02u%02u%02u%02u%02u%02u%02u",
                c.head, c.skin, c.eyes, c.eyebrows, c.nose, c.mouth, c.freckles);
            return std::string(buf);
        }

        static inline FaceCode decode(std::string_view raw, FaceCode fallback = FaceCode{})
        {
            char digits[32]{};
            std::size_t n = 0;
            for (char ch : raw)
            {
                if (ch >= '0' && ch <= '9' && n < 14)
                {
                    digits[n++] = ch;
                }
            }
            auto pair_at = [&](std::size_t idx, std::uint8_t def_val) -> std::uint8_t {
                if (idx * 2 + 2 > n) return def_val;
                const int v = (digits[idx * 2] - '0') * 10 + (digits[idx * 2 + 1] - '0');
                return static_cast<std::uint8_t>(v);
            };
            FaceCode out = fallback;
            out.head     = pair_at(0, out.head);
            out.skin     = pair_at(1, out.skin);
            out.eyes     = pair_at(2, out.eyes);
            out.eyebrows = pair_at(3, out.eyebrows);
            out.nose     = pair_at(4, out.nose);
            out.mouth    = pair_at(5, out.mouth);
            out.freckles = pair_at(6, out.freckles);
            out.clamp_valid();
            return out;
        }

        static constexpr FaceCode randomize(SimRng& rng) noexcept
        {
            FaceCode f{};
            f.head     = static_cast<std::uint8_t>(rng.range_int(1, 4));
            f.skin     = static_cast<std::uint8_t>(rng.range_int(1, 12));
            f.eyes     = static_cast<std::uint8_t>(rng.range_int(1, 24));
            f.eyebrows = static_cast<std::uint8_t>(rng.range_int(1, 13));
            f.nose     = static_cast<std::uint8_t>(rng.range_int(1, 6));
            f.mouth    = static_cast<std::uint8_t>(rng.range_int(1, 27));
            f.freckles = static_cast<std::uint8_t>(rng.next_float() < 0.18f ? 1 : 0);
            return f;
        }

        // Mendelian + polygenic inheritance creating recognizable dynastic family traits.
        static constexpr FaceCode inherit_from_parents(const FaceCode& father, const FaceCode& mother, SimRng& rng) noexcept
        {
            FaceCode child{};
            child.head     = (rng.next_float() < 0.5f) ? father.head : mother.head;
            const int mid_skin = (static_cast<int>(father.skin) + static_cast<int>(mother.skin) + rng.range_int(0, 1)) / 2;
            child.skin     = static_cast<std::uint8_t>(std::clamp(mid_skin + rng.range_int(-1, 1), 1, 12));
            child.eyes     = (rng.next_float() < 0.5f) ? father.eyes : mother.eyes;
            child.eyebrows = (rng.next_float() < 0.5f) ? father.eyebrows : mother.eyebrows;
            child.nose     = (rng.next_float() < 0.5f) ? father.nose : mother.nose;
            child.mouth    = (rng.next_float() < 0.5f) ? father.mouth : mother.mouth;
            child.freckles = (rng.next_float() < 0.5f) ? father.freckles : mother.freckles;

            // 4% minor genetic variation on eyes/mouth
            if (rng.next_float() < 0.04f) child.eyes  = static_cast<std::uint8_t>(rng.range_int(1, 24));
            if (rng.next_float() < 0.04f) child.mouth = static_cast<std::uint8_t>(rng.range_int(1, 27));
            child.clamp_valid();
            return child;
        }
    };

    struct AppearanceCode
    {
        // 6 2-digit fields (12 digits total) — Mutable STYLE / PRESENTATION / DISGUISE
        std::uint8_t hair       = 2; // [00..48] (00 = Bald/None)
        std::uint8_t hair_color = 3; // [01..12]
        std::uint8_t beard      = 0; // [00..02] (00 = Clean-shaven)
        std::uint8_t glasses    = 0; // [00..05] (00 = None)
        std::uint8_t earrings   = 0; // [00..03] (00 = None)
        std::uint8_t backdrop   = 2; // [01..10] (Portrait studio backdrop; 0 effect on live physical disguise)
        std::uint16_t _pad      = 0;

        constexpr bool operator==(const AppearanceCode& o) const noexcept
        {
            return hair == o.hair && hair_color == o.hair_color && beard == o.beard &&
                   glasses == o.glasses && earrings == o.earrings && backdrop == o.backdrop;
        }

        constexpr void clamp_valid() noexcept
        {
            hair       = static_cast<std::uint8_t>(std::clamp<int>(hair,       0, 48));
            hair_color = static_cast<std::uint8_t>(std::clamp<int>(hair_color, 1, 12));
            beard      = static_cast<std::uint8_t>(std::clamp<int>(beard,      0, 2));
            glasses    = static_cast<std::uint8_t>(std::clamp<int>(glasses,    0, 5));
            earrings   = static_cast<std::uint8_t>(std::clamp<int>(earrings,   0, 3));
            backdrop   = static_cast<std::uint8_t>(std::clamp<int>(backdrop,   1, 10));
        }

        [[nodiscard]] inline std::string encode() const
        {
            AppearanceCode c = *this;
            c.clamp_valid();
            char buf[16]{};
            std::snprintf(buf, sizeof(buf), "%02u%02u%02u%02u%02u%02u",
                c.hair, c.hair_color, c.beard, c.glasses, c.earrings, c.backdrop);
            return std::string(buf);
        }

        static inline AppearanceCode decode(std::string_view raw, AppearanceCode fallback = AppearanceCode{})
        {
            char digits[24]{};
            std::size_t n = 0;
            for (char ch : raw)
            {
                if (ch >= '0' && ch <= '9' && n < 12)
                {
                    digits[n++] = ch;
                }
            }
            auto pair_at = [&](std::size_t idx, std::uint8_t def_val) -> std::uint8_t {
                if (idx * 2 + 2 > n) return def_val;
                const int v = (digits[idx * 2] - '0') * 10 + (digits[idx * 2 + 1] - '0');
                return static_cast<std::uint8_t>(v);
            };
            AppearanceCode out = fallback;
            out.hair       = pair_at(0, out.hair);
            out.hair_color = pair_at(1, out.hair_color);
            out.beard      = pair_at(2, out.beard);
            out.glasses    = pair_at(3, out.glasses);
            out.earrings   = pair_at(4, out.earrings);
            out.backdrop   = pair_at(5, out.backdrop);
            out.clamp_valid();
            return out;
        }

        // Exact match to PortraitCatalog.randomize_appearance()
        static constexpr AppearanceCode randomize(
            SimRng& rng,
            BiologicalSex bio_sex,
            bool post_op,
            bool free_style = false) noexcept
        {
            AppearanceCode a{};
            const bool female_pres = is_default_female_presenting(bio_sex, post_op);
            a.hair       = static_cast<std::uint8_t>(rng.next_float() < 0.08f ? 0 : rng.range_int(1, 48));
            a.hair_color = static_cast<std::uint8_t>(rng.range_int(1, 12));
            if (!free_style && female_pres)
            {
                a.beard = 0;
            }
            else
            {
                a.beard = static_cast<std::uint8_t>(rng.next_float() < 0.32f ? rng.range_int(1, 2) : 0);
            }
            a.glasses  = static_cast<std::uint8_t>(rng.next_float() < 0.25f ? rng.range_int(1, 5) : 0);
            a.earrings = static_cast<std::uint8_t>(rng.next_float() < 0.22f ? rng.range_int(1, 3) : 0);
            a.backdrop = static_cast<std::uint8_t>(rng.range_int(1, 10));
            return a;
        }

        // Crafts a high-entropy physical disguise when fleeing creditors or going undercover.
        static constexpr AppearanceCode craft_disguise(
            const AppearanceCode& old_app,
            BiologicalSex old_presented_sex,
            BiologicalSex& out_new_presented_sex,
            bool attempt_cross_dress,
            SimRng& rng) noexcept
        {
            AppearanceCode d = old_app;
            out_new_presented_sex = attempt_cross_dress
                ? (old_presented_sex == BiologicalSex::Male ? BiologicalSex::Female : BiologicalSex::Male)
                : old_presented_sex;

            // Change hair silhouette dramatically (e.g. shave bald or put on long wig/cut)
            if (old_app.hair != 0 && rng.next_float() < 0.25f && out_new_presented_sex == BiologicalSex::Male)
            {
                d.hair = 0;
            }
            else
            {
                int candidate = rng.range_int(1, 48);
                if (candidate == old_app.hair) candidate = (candidate % 48) + 1;
                d.hair = static_cast<std::uint8_t>(candidate);
            }

            // Dye hair at least 5 shades away along the 1..12 luminance palette
            const int shifted_color = ((static_cast<int>(old_app.hair_color) - 1 + rng.range_int(5, 8)) % 12) + 1;
            d.hair_color = static_cast<std::uint8_t>(shifted_color);

            // Flip facial hair state (shave off beard, or grow/attach false beard if presenting male)
            if (old_app.beard > 0)
            {
                d.beard = 0;
            }
            else if (out_new_presented_sex == BiologicalSex::Male)
            {
                d.beard = static_cast<std::uint8_t>(rng.range_int(1, 2));
            }
            else
            {
                d.beard = 0;
            }

            // Toggle spectacles & earrings
            d.glasses  = (old_app.glasses == 0)  ? static_cast<std::uint8_t>(rng.range_int(1, 5)) : 0;
            d.earrings = (old_app.earrings == 0) ? static_cast<std::uint8_t>(rng.range_int(1, 3)) : 0;
            d.backdrop = static_cast<std::uint8_t>((old_app.backdrop % 10) + 1);
            d.clamp_valid();
            return d;
        }
    };

    // Structural craniofacial biometric similarity in [0.0f, 1.0f].
    // Invariant: face_similarity(x, x) == 1.0f, symmetric, independent of AppearanceCode!
    [[nodiscard]] constexpr float face_similarity(const FaceCode& a, const FaceCode& b) noexcept
    {
        // Weights sum exactly to 1.00f:
        // skin (0.24) + eyes (0.22) + head (0.20) + nose (0.14) + eyebrows (0.08) + mouth (0.07) + freckles (0.05) = 1.00
        const int skin_diff = (a.skin > b.skin) ? (a.skin - b.skin) : (b.skin - a.skin);
        const float s_skin  = 1.0f - (static_cast<float>(skin_diff) / 11.0f);

        const float s_head  = (a.head == b.head) ? 1.0f : 0.0f;
        const float s_eyes  = (a.eyes == b.eyes) ? 1.0f : 0.0f;
        const float s_nose  = (a.nose == b.nose) ? 1.0f : 0.0f;
        const float s_brows = (a.eyebrows == b.eyebrows) ? 1.0f : 0.0f;

        float s_mouth = 0.20f;
        if (a.mouth == b.mouth)
        {
            s_mouth = 1.0f;
        }
        else
        {
            // Lorelei mouths 1..18 are happy01..18, 19..27 are sad01..09 (expression shift on same mouth)
            const bool a_happy = (a.mouth <= 18);
            const bool b_happy = (b.mouth <= 18);
            s_mouth = (a_happy == b_happy) ? 0.35f : 0.20f;
        }

        const float s_freckles = (a.freckles == b.freckles) ? 1.0f : 0.0f;

        const float score =
            0.24f * s_skin +
            0.22f * s_eyes +
            0.20f * s_head +
            0.14f * s_nose +
            0.08f * s_brows +
            0.07f * s_mouth +
            0.05f * s_freckles;

        return std::clamp(score, 0.0f, 1.0f);
    }

    // Superficial disguise masking factor M in [0.0f, 0.88f].
    // Measures how strongly presentation changes suppress casual recognition.
    // Note: Portrait studio `backdrop` intentionally contributes 0.0f in physical encounters!
    [[nodiscard]] constexpr float appearance_disguise_mask(
        const AppearanceCode& app_old,
        const AppearanceCode& app_new,
        BiologicalSex presented_old = BiologicalSex::Male,
        BiologicalSex presented_new = BiologicalSex::Male) noexcept
    {
        float mask = 0.0f;

        // 1. Beard presence flip (growing a full beard or shaving clean alters lower-face contour)
        const bool old_bearded = (app_old.beard > 0);
        const bool new_bearded = (app_new.beard > 0);
        if (old_bearded != new_bearded)
        {
            mask += 0.24f;
        }
        else if (app_old.beard != app_new.beard)
        {
            mask += 0.08f;
        }

        // 2. Hair silhouette change (bald <-> hair, or distinct cut)
        if ((app_old.hair == 0) != (app_new.hair == 0))
        {
            mask += 0.19f;
        }
        else if (app_old.hair != app_new.hair)
        {
            mask += 0.14f;
        }

        // 3. Hair dye / luminance delta (only visible if at least one state has hair or beard)
        if (app_new.hair > 0 || app_new.beard > 0)
        {
            const int c_diff = (app_old.hair_color > app_new.hair_color)
                ? (app_old.hair_color - app_new.hair_color)
                : (app_new.hair_color - app_old.hair_color);
            mask += 0.16f * (static_cast<float>(c_diff) / 11.0f);
        }

        // 4. Spectacles / Glasses (frames obscure orbital brow geometry)
        if ((app_old.glasses == 0) != (app_new.glasses == 0))
        {
            mask += 0.14f;
        }
        else if (app_old.glasses != app_new.glasses)
        {
            mask += 0.05f;
        }

        // 5. Cross-dressing / public gender presentation switch
        if (presented_old != presented_new)
        {
            mask += 0.22f;
        }

        // 6. Earrings / accessories
        if ((app_old.earrings == 0) != (app_new.earrings == 0))
        {
            mask += 0.05f;
        }

        // Never 1.0f: craniofacial bone geometry can always be pierced by close, repeated scrutiny.
        return std::clamp(mask, 0.0f, 0.88f);
    }

    // ========================================================================
    // 6. BAYESIAN LOG-ODDS ENCOUNTER RECOGNITION MATH
    // ========================================================================

    struct BayesianEncounterParams
    {
        float distance_lots       = 2.0f;  // Distance in 10m ground lots (0 = face-to-face conversation)
        float half_decay_lots     = 6.0f;  // Characteristic visual falloff scale d_0 (60m)
        float observer_acuity     = 0.65f; // Observer perceptual sharpness [0.1, 1.0]
        float familiarity         = 0.75f; // How well observer knew the prior persona [0.0, 1.0]
        float interaction_minutes = 5.0f;  // Duration / intimacy of encounter
    };

    struct BayesianUpdateResult
    {
        float prior_probability     = 0.0f;
        float posterior_probability = 0.0f;
        float prior_log_odds        = 0.0f;
        float posterior_log_odds    = 0.0f;
        float observation_clarity   = 0.0f;
        float log_likelihood_ratio  = 0.0f;
    };

    [[nodiscard]] inline float prob_to_log_odds(float p) noexcept
    {
        const float clamped = std::clamp(p, 1e-6f, 1.0f - 1e-6f);
        return std::log(clamped / (1.0f - clamped));
    }

    [[nodiscard]] inline float log_odds_to_prob(float log_odds) noexcept
    {
        if (log_odds > 16.0f)  return 0.9999999f;
        if (log_odds < -16.0f) return 0.0000001f;
        return 1.0f / (1.0f + std::exp(-log_odds));
    }

    // Computes single-encounter Bayesian posterior belief P(Target == SuspectedPriorPersona | Encounter).
    // If `familiarity <= 0.0f` (stranger with no dossier), returns zero update.
    [[nodiscard]] inline BayesianUpdateResult evaluate_bayesian_recognition(
        float current_log_odds,
        const FaceCode& observed_face,
        const FaceCode& remembered_prior_face,
        float disguise_mask_m,
        const BayesianEncounterParams& params) noexcept
    {
        BayesianUpdateResult res{};
        res.prior_log_odds    = current_log_odds;
        res.prior_probability = log_odds_to_prob(current_log_odds);

        if (params.familiarity <= 0.001f)
        {
            res.posterior_log_odds    = current_log_odds;
            res.posterior_probability = res.prior_probability;
            return res;
        }

        // Spatial, temporal, acuity, and disguise attenuation -> clarity eta in [0.005, 0.98]
        const float dist_factor = std::exp(-std::max(0.0f, params.distance_lots) / std::max(0.5f, params.half_decay_lots));
        const float dur_factor  = std::clamp(std::log2(1.0f + std::max(0.25f, params.interaction_minutes)) * 0.42f, 0.12f, 1.35f);
        const float unmasked    = 1.0f - std::clamp(disguise_mask_m, 0.0f, 0.92f);
        const float clarity     = std::clamp(
            params.observer_acuity * params.familiarity * dist_factor * unmasked * dur_factor,
            0.002f, 0.98f);

        // Generative Gaussian log-likelihood ratio over craniofacial similarity s in [0, 1]:
        // Under H1 (Same individual): s_true ~ N(mu_1 = 0.98, sigma = 0.14)
        // Under H0 (Random citizen):  s_rand ~ N(mu_0 = 0.34, sigma = 0.14)
        // Exact analytical Gaussian LLR:
        //   ln(P(s|H1)/P(s|H0)) = ((mu_1 - mu_0) / sigma^2) * (s - (mu_1 + mu_0)/2)
        // With mu_1=0.98, mu_0=0.34, sigma^2 = 0.058 -> slope = 11.0f, pivot = 0.66f!
        //   - True self (s = 1.00): full LLR = 11.0 * (1.00 - 0.66) = +3.74 nats per full-clarity view
        //   - Close relative (s = 0.72): mild positive LLR = +0.66 nats
        //   - Random stranger (s = 0.30): strong negative LLR = -3.96 nats (clears false suspicion!)
        const float sim           = face_similarity(observed_face, remembered_prior_face);
        const float raw_llr       = 11.0f * (sim - 0.66f);
        const float effective_llr = clarity * raw_llr;

        res.observation_clarity   = clarity;
        res.log_likelihood_ratio  = effective_llr;
        res.posterior_log_odds    = std::clamp(current_log_odds + effective_llr, -14.0f, 14.0f);
        res.posterior_probability = log_odds_to_prob(res.posterior_log_odds);
        return res;
    }

    // ========================================================================
    // 7. SPARSE EPISTEMIC OVERRIDE & SECRET VAULT (O(N) Base + Sparse Deltas)
    // ========================================================================

    enum class FactKind : std::uint8_t
    {
        TrueIdentitySlot      = 0, // ClaimedValue = underlying Entity slot behind disguised PublicPersonaId
        BiologicalSexFact     = 1, // ClaimedValue = 0 (Male) or 1 (Female)
        PostOpTransitionFact  = 2, // ClaimedValue = 0 or 1
        FertilityBasisPoints  = 3, // ClaimedValue = 0..10000 (0 = sterile)
        TrueMeasuredCashCents = 4, // ClaimedValue = exact int64_t cents
        EmbezzledLedgerCents  = 5, // ClaimedValue = exact int64_t falsified discrepancy cents
        HiddenDefaultDebtCents= 6, // ClaimedValue = exact int64_t unpaid pre-disguise debt cents
        DisguiseActiveFact    = 7  // ClaimedValue = prior PublicPersonaId
    };

    enum class SourceKind : std::uint8_t
    {
        PublicConsensus          = 0,
        DirectEyewitness         = 1,
        BiometricRecognition     = 2,
        ForensicLedgerAudit      = 3,
        IntimatePartnerDiscovery = 4,
        MedicalSurgicalRecord    = 5,
        OpenConfession           = 6,
        InformantTip             = 7,
        InheritedEstateDossier   = 8,
        BlackmailCounterparty    = 9
    };

    [[nodiscard]] constexpr const char* source_kind_to_cstr(SourceKind k) noexcept
    {
        switch (k)
        {
            case SourceKind::PublicConsensus:          return "PublicConsensus";
            case SourceKind::DirectEyewitness:         return "DirectEyewitness";
            case SourceKind::BiometricRecognition:     return "BiometricRecognition";
            case SourceKind::ForensicLedgerAudit:      return "ForensicLedgerAudit";
            case SourceKind::IntimatePartnerDiscovery: return "IntimatePartnerDiscovery";
            case SourceKind::MedicalSurgicalRecord:    return "MedicalSurgicalRecord";
            case SourceKind::OpenConfession:           return "OpenConfession";
            case SourceKind::InformantTip:             return "InformantTip";
            case SourceKind::InheritedEstateDossier:   return "InheritedEstateDossier";
            case SourceKind::BlackmailCounterparty:    return "BlackmailCounterparty";
            default:                                   return "Unknown";
        }
    }

    // Compact 40-byte sparse epistemic record.
    // At game start, SparseEpistemicVault has 0 player records -> KnownToPlayer == KnownToPublic with 0 extra bytes!
    struct EpistemicBeliefRecord
    {
        std::uint32_t observer_slot        = 0;
        std::uint32_t subject_slot         = 0;
        std::uint32_t subject_persona_id   = 0; // Persona observed when fact was learned
        FactKind      fact_kind            = FactKind::TrueIdentitySlot;
        SourceKind    source_kind          = SourceKind::PublicConsensus;
        std::uint8_t  documented_proof     = 0; // 1 = physical ledger/dossier proof (survives succession, high court weight)
        std::uint8_t  actionable_leverage  = 0; // 1 = contradicts KnownToPublic and yields blackmail/whistleblow utility
        float         confidence           = 1.0f;
        std::int64_t  claimed_value        = 0;
        std::int64_t  hunix_timestamp_sec  = 0;
    };

    class SparseEpistemicVault
    {
    public:
        static constexpr float kActionableConfidenceThreshold = 0.75f;

        // Packs (observer_slot: 28 bits, subject_slot: 28 bits, FactKind: 8 bits) into a single 64-bit hash key!
        [[nodiscard]] static constexpr std::uint64_t make_key(
            std::uint32_t observer_slot,
            std::uint32_t subject_slot,
            FactKind kind) noexcept
        {
            return (static_cast<std::uint64_t>(observer_slot & 0x0FFFFFFFu) << 36) |
                   (static_cast<std::uint64_t>(subject_slot  & 0x0FFFFFFFu) << 8)  |
                   static_cast<std::uint64_t>(kind);
        }

        void clear()
        {
            records_.clear();
            index_by_key_.clear();
            observer_secret_indices_.clear();
        }

        void upsert_belief(const EpistemicBeliefRecord& rec)
        {
            const std::uint64_t key = make_key(rec.observer_slot, rec.subject_slot, rec.fact_kind);
            auto it                 = index_by_key_.find(key);
            if (it != index_by_key_.end())
            {
                EpistemicBeliefRecord& existing = records_[it->second];
                // Upgrade confidence, documentation status, and value if newer or stronger
                if (rec.confidence >= existing.confidence || rec.hunix_timestamp_sec >= existing.hunix_timestamp_sec)
                {
                    const std::uint8_t doc = existing.documented_proof | rec.documented_proof;
                    existing               = rec;
                    existing.documented_proof = doc;
                }
                return;
            }

            const std::uint32_t idx = static_cast<std::uint32_t>(records_.size());
            records_.push_back(rec);
            index_by_key_.emplace(key, idx);
            observer_secret_indices_[rec.observer_slot].push_back(idx);
        }

        [[nodiscard]] const EpistemicBeliefRecord* find_belief(
            std::uint32_t observer_slot,
            std::uint32_t subject_slot,
            FactKind kind,
            std::uint32_t current_public_persona_id = 0) const
        {
            const std::uint64_t key = make_key(observer_slot, subject_slot, kind);
            auto it                 = index_by_key_.find(key);
            if (it == index_by_key_.end())
            {
                return nullptr;
            }
            const EpistemicBeliefRecord& rec = records_[it->second];
            // If subject assumed a brand-new disguise persona AFTER this belief was recorded,
            // observer does NOT automatically link the new persona until Bayesian recognition pierces it!
            if (current_public_persona_id != 0 &&
                rec.subject_persona_id != 0 &&
                rec.subject_persona_id != current_public_persona_id)
            {
                // Check if observer already pierced the new persona's TrueIdentitySlot
                const std::uint64_t id_key = make_key(observer_slot, subject_slot, FactKind::TrueIdentitySlot);
                auto id_it                 = index_by_key_.find(id_key);
                if (id_it == index_by_key_.end())
                {
                    return nullptr;
                }
                const EpistemicBeliefRecord& id_rec = records_[id_it->second];
                if (id_rec.subject_persona_id != current_public_persona_id ||
                    id_rec.confidence < kActionableConfidenceThreshold)
                {
                    return nullptr;
                }
            }
            return &rec;
        }

        // When a secret becomes KnownToPublic, clear its `actionable_leverage` flag across observers.
        void neutralize_leverage_on_public_exposure(std::uint32_t subject_slot, FactKind kind)
        {
            for (auto& rec : records_)
            {
                if (rec.subject_slot == subject_slot && rec.fact_kind == kind)
                {
                    rec.actionable_leverage = 0;
                }
            }
        }

        // Mortal succession: transfer only documented dossier secrets from deceased character to heir!
        std::size_t transfer_documented_dossier_to_heir(
            std::uint32_t deceased_slot,
            std::uint32_t heir_slot,
            std::int64_t hunix_sec)
        {
            auto it = observer_secret_indices_.find(deceased_slot);
            if (it == observer_secret_indices_.end()) return 0;

            // Snapshot indices because upsert_belief may reallocate records_
            const std::vector<std::uint32_t> snapshot = it->second;
            std::size_t inherited_count               = 0;
            for (std::uint32_t idx : snapshot)
            {
                const EpistemicBeliefRecord src = records_[idx];
                if (src.documented_proof != 0)
                {
                    EpistemicBeliefRecord copy = src;
                    copy.observer_slot         = heir_slot;
                    copy.source_kind           = SourceKind::InheritedEstateDossier;
                    copy.hunix_timestamp_sec   = hunix_sec;
                    upsert_belief(copy);
                    ++inherited_count;
                }
            }
            return inherited_count;
        }

        [[nodiscard]] const std::vector<EpistemicBeliefRecord>& records() const noexcept { return records_; }
        [[nodiscard]] std::size_t size() const noexcept { return records_.size(); }

        [[nodiscard]] std::size_t approximate_heap_bytes() const noexcept
        {
            return records_.capacity() * sizeof(EpistemicBeliefRecord) +
                   index_by_key_.size() * (sizeof(std::uint64_t) + sizeof(std::uint32_t) + 16);
        }

        [[nodiscard]] const std::vector<std::uint32_t>* get_observer_record_indices(std::uint32_t observer_slot) const
        {
            auto it = observer_secret_indices_.find(observer_slot);
            return (it != observer_secret_indices_.end()) ? &it->second : nullptr;
        }

    private:
        std::vector<EpistemicBeliefRecord>                        records_;
        std::unordered_map<std::uint64_t, std::uint32_t>          index_by_key_;
        std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> observer_secret_indices_;
    };

    // Sparse Bayesian suspicion table: keys `(observer_slot << 32) | target_slot` -> log-odds suspicion.
    struct SuspicionEntry
    {
        std::uint32_t suspected_prior_persona_id = 0;
        std::uint32_t observed_current_persona_id= 0;
        float         log_odds                   = -5.29f; // ~0.5% baseline prior
        std::uint32_t encounter_count            = 0;
    };

    // ========================================================================
    // 8. DOUBLE-ENTRY EXACT INTEGER-CENT FINANCIAL LEDGER (sum(delta) == 0)
    // ========================================================================

    enum class LedgerTxCategory : std::uint8_t
    {
        WageOrDividend         = 0,
        ConsumerCommerce       = 1,
        LoanDisbursement       = 2,
        DebtServicePayment     = 3,
        BlackmailHushMoney     = 4,
        FraudStatutoryFine     = 5,
        CreditorClawback       = 6,
        WhistleblowerBounty    = 7,
        EstateInheritance      = 8,
        CivicPublicWorks       = 9
    };

    struct DoubleEntryJournalRow
    {
        std::uint64_t    tx_seq          = 0;
        std::uint32_t    debit_from_slot = 0; // Cash sender (-amount_cents)
        std::uint32_t    credit_to_slot  = 0; // Cash receiver (+amount_cents)
        std::int64_t     amount_cents    = 0; // Exact int64_t cents (>= 0)
        std::int64_t     hunix_sec       = 0;
        LedgerTxCategory category        = LedgerTxCategory::ConsumerCommerce;
    };

    struct DebtContract
    {
        std::uint32_t contract_id                 = 0;
        std::uint32_t debtor_slot                 = 0;
        std::uint32_t debtor_persona_at_origination = 0;
        std::uint32_t creditor_slot               = 0;
        std::int64_t  principal_cents             = 0;
        std::int64_t  accrued_interest_cents      = 0;
        std::int32_t  annual_interest_bp          = 600; // 6.00%
        std::int64_t  originated_hunix_sec        = 0;
        bool          active                      = true;
        bool          hidden_by_debt_dodge        = false; // Hidden from KnownToPublic while debtor wears new alias!
        bool          resolved_by_clawback        = false;

        [[nodiscard]] constexpr std::int64_t total_owed_cents() const noexcept
        {
            return active ? (principal_cents + accrued_interest_cents) : 0LL;
        }
    };

    // ========================================================================
    // 9. FLAT CACHE-ALIGNED SoA CHARACTER & INSTITUTION STORE (O(N) Base)
    //    Annotated with TABLE_META for direct Table_cat_n_columns.py compatibility!
    // ========================================================================

    enum class SocialActorKind : std::uint8_t
    {
        Individual    = 0,
        CommercialFirm= 1,
        Bank          = 2,
        CivicTreasury = 3
    };

    struct TABLE_META("table:soa") CharacterBiologyAndIdentitySoA
    {
        // --- Immutable / Factual Ground Truth (GODSEYE Tier) ---
        TABLE_META("column:slot_id")
        std::vector<std::uint32_t>   slot_ids;

        std::vector<std::uint64_t>   generations;
        std::vector<SocialActorKind> actor_kinds;
        std::vector<std::uint8_t>    alive;

        TABLE_META("column:factual_birth_name;visibility=godseye_only")
        std::vector<std::string>     factual_birth_names;

        TABLE_META("column:factual_bio_sex;visibility=godseye_only")
        std::vector<BiologicalSex>   factual_biological_sex;

        TABLE_META("column:factual_post_op;type=bool;visibility=godseye_only")
        std::vector<std::uint8_t>    factual_post_op_transition;

        TABLE_META("column:factual_fertility;visibility=godseye_only")
        std::vector<float>           factual_fertility_index;
        std::vector<float>           non_post_op_fertility_backup;

        std::vector<FaceCode>        factual_face_codes;
        std::vector<std::int32_t>    age_years;
        std::vector<AttractionProfile> attraction_profiles;

        // Spatial presence (Region / CityTile / 10m Lot X,Y)
        std::vector<std::uint32_t>   region_ids;
        std::vector<std::uint32_t>   city_tile_ids;
        std::vector<std::int32_t>    parcel_lot_x;
        std::vector<std::int32_t>    parcel_lot_y;

        // Factual financial accounting (exact int64_t cents!)
        TABLE_META("column:factual_cash_cents;unit=cents;visibility=godseye_only")
        std::vector<std::int64_t>    factual_cash_cents;

        // Subset of factual_cash_cents squirreled off-books (0 <= hidden_reserve_cents <= factual_cash_cents)
        TABLE_META("column:hidden_reserve_cents;unit=cents;visibility=godseye_only")
        std::vector<std::int64_t>    hidden_reserve_cents;

        // --- Public Reputational Consensus (KnownToPublic Tier) ---
        TABLE_META("column:public_persona_id")
        std::vector<std::uint32_t>   public_persona_ids;

        TABLE_META("column:public_display_name")
        std::vector<std::string>     public_display_names;

        TABLE_META("column:public_presented_sex")
        std::vector<BiologicalSex>   public_presented_sex;

        TABLE_META("column:public_known_post_op;type=bool")
        std::vector<std::uint8_t>    public_known_post_op;

        std::vector<AppearanceCode>  public_appearance_codes;

        TABLE_META("column:reported_cash_cents;unit=cents")
        std::vector<std::int64_t>    reported_cash_cents;

        TABLE_META("column:public_credit_rating_bp")
        std::vector<std::int32_t>    public_credit_rating_bp; // 300..850 credit score

        std::vector<float>           public_reputation;       // [0.0, 1.0]

        // Disguise / fugitive tracking (Factual_GODSEYE only!)
        std::vector<std::uint8_t>    is_in_disguise;
        std::vector<std::uint32_t>   prior_persona_id;
        std::vector<AppearanceCode>  pre_disguise_appearance;
        std::vector<BiologicalSex>   pre_disguise_presented_sex;
        std::vector<std::string>     pre_disguise_name;

        // Marital & dynastic links
        std::vector<std::uint32_t>   spouse_slot;
        std::vector<std::uint32_t>   biological_father_slot;
        std::vector<std::uint32_t>   biological_mother_slot;
        std::vector<std::uint32_t>   employer_slot;

        // Personality traits driving emergent zero-script social & financial decisions [0.0, 1.0]
        std::vector<float>           trait_honesty;
        std::vector<float>           trait_paranoia;
        std::vector<float>           trait_audacity;
        std::vector<float>           trait_greed;
        std::vector<float>           trait_acuity;

        [[nodiscard]] std::size_t size() const noexcept { return slot_ids.size(); }
    };

    // ========================================================================
    // 10. TIER-SCOPED CHARACTER SNAPSHOT & EMERGENT CHRONICLE EVENTS
    // ========================================================================

    struct TieredCharacterView
    {
        EpistemicTier  queried_tier               = EpistemicTier::KnownToPublic;
        std::uint32_t  slot_id                    = 0;
        std::uint32_t  perceived_persona_id       = 0;
        std::string    display_name;
        std::string    true_name_if_known;
        BiologicalSex  perceived_sex              = BiologicalSex::Male;
        bool           perceived_post_op          = false;
        float          perceived_fertility        = 0.0f;
        FaceCode       face_code{};
        AppearanceCode appearance_code{};

        std::int64_t   perceived_cash_cents       = 0;
        std::int64_t   perceived_debt_cents       = 0;
        std::int64_t   perceived_net_worth_cents  = 0;
        std::int32_t   public_credit_rating_bp    = 700;
        float          public_reputation          = 0.75f;

        bool           known_disguise_active      = false;
        std::uint32_t  known_prior_persona_id     = 0;
        bool           known_ledger_falsified     = false;
        std::int64_t   known_ledger_gap_cents     = 0;
        bool           has_godseye_badge          = false;
    };

    enum class EmergentDramaKind : std::uint8_t
    {
        LedgerCookingFraud      = 0,
        DebtDodgeDisguiseFlight = 1,
        BiometricSuspicionSpike = 2,
        DisguisePiercedPrivately= 3,
        AuditUncoveredFraud     = 4,
        BlackmailExtortionPaid  = 5,
        BlackmailRefused        = 6,
        PublicWhistleblowUnmask = 7,
        MarriageFormed          = 8,
        MarriageAnnulledOnFraud = 9,
        DynastyChildBorn        = 10,
        MortalPlayerSuccession  = 11
    };

    struct ChronicleEvent
    {
        std::int64_t      hunix_sec         = 0;
        std::string       holocene_date_str;
        EmergentDramaKind kind              = EmergentDramaKind::LedgerCookingFraud;
        std::uint32_t     actor_slot        = kInvalidSlot;
        std::uint32_t     target_slot       = kInvalidSlot;
        std::int64_t      money_involved_cents = 0;
        float             probability_or_sim   = 0.0f;
        std::string       public_headline;   // Legal KnownToPublic narrative
        std::string       godseye_truth_note;// [GODSEYE] underlying ground truth
    };

    // ========================================================================
    // 11. MASTER EPISTEMIC SOCIAL & FINANCIAL ENGINE
    // ========================================================================

    class EpistemicSocialWorld
    {
    public:
        JurisdictionMarriageLaw        law{};
        SessionIntegrityWatermark      watermark{};
        MortalPlayerPresence           player{};
        CharacterBiologyAndIdentitySoA actors{};
        SparseEpistemicVault           vault{};

        std::vector<DebtContract>           debt_contracts;
        std::vector<DoubleEntryJournalRow>  journal;
        std::vector<ChronicleEvent>         chronicle;

        HunixDate     current_date   = HunixDate::from_civil_holocene(30, 1, 11932);
        SimRng        rng{ 0xCA917A1157032026ULL };
        std::uint32_t next_persona_id = 1000;
        std::uint32_t civic_treasury_slot = kInvalidSlot;

        // Aggregate conservation & telemetry counters
        std::int64_t  genesis_money_supply_cents     = 0;
        std::int64_t  total_blackmail_settled_cents  = 0;
        std::int64_t  total_clawback_recovered_cents = 0;
        std::int64_t  total_whistleblower_bounties_cents = 0;
        std::uint64_t total_encounters_processed     = 0;
        std::uint64_t total_blackmail_events         = 0;
        std::uint64_t total_whistleblow_events       = 0;
        std::uint64_t total_disguise_flights         = 0;
        std::uint64_t total_disguises_unmasked       = 0;
        std::uint64_t total_marriages_formed         = 0;
        std::uint64_t total_children_born            = 0;

        explicit EpistemicSocialWorld(std::uint64_t seed = 0xCA917A1157032026ULL)
            : rng(seed)
        {
            watermark.initialize(seed);
        }

        // --------------------------------------------------------------------
        // Entity Creation & Era-Gated Biology Invariants
        // --------------------------------------------------------------------

        std::uint32_t spawn_actor(
            SocialActorKind kind,
            const std::string& name,
            BiologicalSex bio_sex,
            int age_yrs,
            float base_fertility,
            std::int64_t initial_cash_cents,
            std::uint32_t region_id = 0,
            std::uint32_t city_tile_id = 0,
            std::int32_t lot_x = 0,
            std::int32_t lot_y = 0)
        {
            const std::uint32_t slot = static_cast<std::uint32_t>(actors.size());
            const std::uint32_t pid  = next_persona_id++;

            actors.slot_ids.push_back(slot);
            actors.generations.push_back(1ULL);
            actors.actor_kinds.push_back(kind);
            actors.alive.push_back(1u);

            actors.factual_birth_names.push_back(name);
            actors.factual_biological_sex.push_back(bio_sex);
            actors.factual_post_op_transition.push_back(0u);

            const float clamped_fert = (kind == SocialActorKind::Individual)
                ? std::clamp(base_fertility, 0.0f, 1.0f)
                : 0.0f;
            actors.factual_fertility_index.push_back(clamped_fert);
            actors.non_post_op_fertility_backup.push_back(clamped_fert);

            const FaceCode face = FaceCode::randomize(rng);
            const AppearanceCode app = AppearanceCode::randomize(rng, bio_sex, false, false);
            actors.factual_face_codes.push_back(face);
            actors.age_years.push_back(age_yrs);

            // Continuous attraction weights without modern labels
            AttractionProfile attr{};
            if (kind == SocialActorKind::Individual)
            {
                const float roll = rng.next_float();
                if (bio_sex == BiologicalSex::Male)
                {
                    attr.attracted_to_female = (roll < 0.86f) ? rng.range_float(0.65f, 1.0f) : rng.range_float(0.0f, 0.35f);
                    attr.attracted_to_male   = (roll >= 0.82f) ? rng.range_float(0.55f, 1.0f) : rng.range_float(0.0f, 0.15f);
                }
                else
                {
                    attr.attracted_to_male   = (roll < 0.86f) ? rng.range_float(0.65f, 1.0f) : rng.range_float(0.0f, 0.35f);
                    attr.attracted_to_female = (roll >= 0.82f) ? rng.range_float(0.55f, 1.0f) : rng.range_float(0.0f, 0.15f);
                }
            }
            actors.attraction_profiles.push_back(attr);

            actors.region_ids.push_back(region_id);
            actors.city_tile_ids.push_back(city_tile_id);
            actors.parcel_lot_x.push_back(lot_x);
            actors.parcel_lot_y.push_back(lot_y);

            const std::int64_t safe_cash = std::max<std::int64_t>(0LL, initial_cash_cents);
            actors.factual_cash_cents.push_back(safe_cash);
            actors.hidden_reserve_cents.push_back(0LL);
            genesis_money_supply_cents += safe_cash;

            // At spawn, KnownToPublic == Factual (and KnownToPlayer has 0 vault overrides -> equals KnownToPublic!)
            actors.public_persona_ids.push_back(pid);
            actors.public_display_names.push_back(name);
            actors.public_presented_sex.push_back(bio_sex);
            actors.public_known_post_op.push_back(0u);
            actors.public_appearance_codes.push_back(app);
            actors.reported_cash_cents.push_back(safe_cash);
            actors.public_credit_rating_bp.push_back(710);
            actors.public_reputation.push_back(0.75f);

            actors.is_in_disguise.push_back(0u);
            actors.prior_persona_id.push_back(0u);
            actors.pre_disguise_appearance.push_back(app);
            actors.pre_disguise_presented_sex.push_back(bio_sex);
            actors.pre_disguise_name.push_back(name);

            actors.spouse_slot.push_back(kInvalidSlot);
            actors.biological_father_slot.push_back(kInvalidSlot);
            actors.biological_mother_slot.push_back(kInvalidSlot);
            actors.employer_slot.push_back(kInvalidSlot);

            actors.trait_honesty.push_back(std::clamp(rng.next_gaussian(0.56f, 0.24f), 0.02f, 0.99f));
            actors.trait_paranoia.push_back(std::clamp(rng.next_gaussian(0.48f, 0.22f), 0.05f, 0.98f));
            actors.trait_audacity.push_back(std::clamp(rng.next_gaussian(0.46f, 0.25f), 0.03f, 0.99f));
            actors.trait_greed.push_back(std::clamp(rng.next_gaussian(0.52f, 0.23f), 0.04f, 0.99f));
            actors.trait_acuity.push_back(std::clamp(rng.next_gaussian(0.55f, 0.21f), 0.08f, 0.99f));

            return slot;
        }

        void bind_mortal_player(std::uint32_t slot, std::uint32_t heir_slot = kInvalidSlot, std::int32_t perception_lots = 15)
        {
            player.player_entity          = EntityHandle{ slot, actors.generations[slot] };
            player.player_slot            = slot;
            player.region_id              = actors.region_ids[slot];
            player.city_tile_id           = actors.city_tile_ids[slot];
            player.parcel_lot_x           = actors.parcel_lot_x[slot];
            player.parcel_lot_y           = actors.parcel_lot_y[slot];
            player.perception_radius_lots = perception_lots;
            player.alive                  = (actors.alive[slot] != 0);
            player.designated_heir_slot   = heir_slot;
        }

        // Strictly enforces CharacterEditor.gd & TODO_IDEAS.txt post-op transition rules:
        // 1. Forbidden if `!law.era_surgical_tech_unlocked`.
        // 2. Forces `factual_fertility_index = 0.0f` (sterile) whenever `post_op_transition == true`.
        bool apply_post_op_transition(std::uint32_t slot, bool enable_post_op, bool publicly_disclosed = false)
        {
            if (slot >= actors.size() || actors.actor_kinds[slot] != SocialActorKind::Individual)
            {
                return false;
            }
            if (enable_post_op && !law.era_surgical_tech_unlocked)
            {
                return false; // Rejected in pre-modern surgical eras!
            }

            if (enable_post_op)
            {
                if (!actors.factual_post_op_transition[slot])
                {
                    actors.non_post_op_fertility_backup[slot] = actors.factual_fertility_index[slot];
                }
                actors.factual_post_op_transition[slot] = 1u;
                actors.factual_fertility_index[slot]    = 0.0f; // HARD INVARIANT: Post-Op -> 0.0f Sterile
                const BiologicalSex target_pres         = (actors.factual_biological_sex[slot] == BiologicalSex::Male)
                    ? BiologicalSex::Female
                    : BiologicalSex::Male;
                actors.public_presented_sex[slot] = target_pres;
                actors.public_known_post_op[slot] = publicly_disclosed ? 1u : 0u;
                if (!is_default_female_presenting(actors.factual_biological_sex[slot], true))
                {
                    // Male-presenting post-op keeps appearance free
                }
                else
                {
                    actors.public_appearance_codes[slot].beard = 0;
                }
            }
            else
            {
                if (actors.factual_post_op_transition[slot])
                {
                    actors.factual_post_op_transition[slot] = 0u;
                    actors.factual_fertility_index[slot]    = actors.non_post_op_fertility_backup[slot];
                    actors.public_known_post_op[slot]       = 0u;
                }
            }
            return true;
        }

        [[nodiscard]] float get_effective_fertility(std::uint32_t slot) const noexcept
        {
            if (slot >= actors.size() || !actors.alive[slot]) return 0.0f;
            if (actors.factual_post_op_transition[slot] != 0u) return 0.0f;
            return std::clamp(actors.factual_fertility_index[slot], 0.0f, 1.0f);
        }

        // Exact biological reproduction invariant:
        // Requires living Male + living Female, neither post-op, both effective fertility > 0.
        [[nodiscard]] bool can_biologically_reproduce(std::uint32_t slot_a, std::uint32_t slot_b) const noexcept
        {
            if (slot_a >= actors.size() || slot_b >= actors.size() || slot_a == slot_b) return false;
            if (!actors.alive[slot_a] || !actors.alive[slot_b]) return false;
            if (actors.actor_kinds[slot_a] != SocialActorKind::Individual ||
                actors.actor_kinds[slot_b] != SocialActorKind::Individual) return false;

            if (actors.factual_post_op_transition[slot_a] || actors.factual_post_op_transition[slot_b])
            {
                return false;
            }
            if (get_effective_fertility(slot_a) <= 0.0f || get_effective_fertility(slot_b) <= 0.0f)
            {
                return false;
            }
            return actors.factual_biological_sex[slot_a] != actors.factual_biological_sex[slot_b];
        }

        // Evaluates legal marriage eligibility under active JurisdictionMarriageLaw!
        [[nodiscard]] BiologicalSex effective_sex_for_marriage_law(std::uint32_t slot) const noexcept
        {
            switch (law.sex_verification_basis)
            {
                case SexVerificationBasis::PresentedPublicPersona:
                    return actors.public_presented_sex[slot];
                case SexVerificationBasis::LegalPapersAndPostOp:
                    if (actors.factual_post_op_transition[slot] != 0u)
                    {
                        return (actors.factual_biological_sex[slot] == BiologicalSex::Male)
                            ? BiologicalSex::Female
                            : BiologicalSex::Male;
                    }
                    return actors.factual_biological_sex[slot];
                case SexVerificationBasis::StrictBirthBiological:
                default:
                    return actors.factual_biological_sex[slot];
            }
        }

        [[nodiscard]] bool can_legally_marry(std::uint32_t slot_a, std::uint32_t slot_b) const noexcept
        {
            if (slot_a >= actors.size() || slot_b >= actors.size() || slot_a == slot_b) return false;
            if (!actors.alive[slot_a] || !actors.alive[slot_b]) return false;
            if (actors.actor_kinds[slot_a] != SocialActorKind::Individual ||
                actors.actor_kinds[slot_b] != SocialActorKind::Individual) return false;
            if (actors.age_years[slot_a] < 18 || actors.age_years[slot_b] < 18) return false;
            if (actors.spouse_slot[slot_a] != kInvalidSlot || actors.spouse_slot[slot_b] != kInvalidSlot) return false;

            if (law.allow_same_sex_marriage)
            {
                return true;
            }
            return effective_sex_for_marriage_law(slot_a) != effective_sex_for_marriage_law(slot_b);
        }

        // --------------------------------------------------------------------
        // Strict Double-Entry Monetary Accounting (sum(delta_cash_cents) == 0)
        // --------------------------------------------------------------------

        // Every cent transferred debits `from_slot` and credits `to_slot` by the exact same
        // `int64_t` amount, capped at `from_slot`'s factual cash so negative cash is impossible.
        std::int64_t transfer_cents_double_entry(
            std::uint32_t from_slot,
            std::uint32_t to_slot,
            std::int64_t requested_cents,
            LedgerTxCategory category,
            bool adjust_sender_reported = true,
            bool adjust_receiver_reported = true)
        {
            if (requested_cents <= 0 || from_slot == to_slot ||
                from_slot >= actors.size() || to_slot >= actors.size())
            {
                return 0LL;
            }

            const std::int64_t available = actors.factual_cash_cents[from_slot];
            const std::int64_t settled   = std::min<std::int64_t>(requested_cents, std::max<std::int64_t>(0LL, available));
            if (settled <= 0)
            {
                return 0LL;
            }

            // Double-entry invariant: (-settled) + (+settled) == 0 exact cents!
            actors.factual_cash_cents[from_slot] -= settled;
            actors.factual_cash_cents[to_slot]   += settled;

            // Clamp hidden_reserve_cents if sender dipped into hidden stash
            if (actors.hidden_reserve_cents[from_slot] > actors.factual_cash_cents[from_slot])
            {
                actors.hidden_reserve_cents[from_slot] = actors.factual_cash_cents[from_slot];
            }

            if (adjust_sender_reported)
            {
                actors.reported_cash_cents[from_slot] = std::max<std::int64_t>(
                    0LL, actors.reported_cash_cents[from_slot] - settled);
            }
            if (adjust_receiver_reported)
            {
                actors.reported_cash_cents[to_slot] += settled;
            }

            journal.push_back(DoubleEntryJournalRow{
                .tx_seq          = static_cast<std::uint64_t>(journal.size() + 1),
                .debit_from_slot = from_slot,
                .credit_to_slot  = to_slot,
                .amount_cents    = settled,
                .hunix_sec       = current_date.to_hunix_seconds(),
                .category        = category
            });
            return settled;
        }

        // Exact conservation verifier: checks sum(factual_cash_cents) == genesis_money_supply_cents
        [[nodiscard]] std::int64_t compute_total_world_cash_cents() const noexcept
        {
            std::int64_t total = 0;
            for (std::int64_t c : actors.factual_cash_cents)
            {
                total += c;
            }
            return total;
        }

        [[nodiscard]] bool verify_zero_cent_conservation() const noexcept
        {
            for (std::size_t i = 0; i < actors.size(); ++i)
            {
                if (actors.factual_cash_cents[i] < 0) return false;
                if (actors.hidden_reserve_cents[i] < 0 ||
                    actors.hidden_reserve_cents[i] > actors.factual_cash_cents[i]) return false;
            }
            return compute_total_world_cash_cents() == genesis_money_supply_cents;
        }

        // Macroeconomic Epistemic Accounting Illusion Gap:
        // Sum(Public Perceived Net Worth) - Sum(Factual Net Worth) in exact cents!
        [[nodiscard]] std::int64_t compute_epistemic_wealth_illusion_gap_cents() const noexcept
        {
            std::int64_t public_net_sum  = 0;
            std::int64_t factual_net_sum = 0;
            for (std::size_t i = 0; i < actors.size(); ++i)
            {
                public_net_sum  += actors.reported_cash_cents[i];
                factual_net_sum += actors.factual_cash_cents[i];
            }
            // Note: across all bilateral debts, factual receivables == factual payables (cancel to 0),
            // whereas hidden_by_debt_dodge debts vanish from debtor's public liabilities while creditor
            // hasn't recovered cash!
            for (const auto& d : debt_contracts)
            {
                if (d.active && d.hidden_by_debt_dodge)
                {
                    public_net_sum += d.total_owed_cents();
                }
            }
            return public_net_sum - factual_net_sum;
        }

        std::uint32_t issue_loan_double_entry(
            std::uint32_t bank_slot,
            std::uint32_t borrower_slot,
            std::int64_t principal_cents,
            std::int32_t annual_rate_bp = 700)
        {
            const std::int64_t disbursed = transfer_cents_double_entry(
                bank_slot, borrower_slot, principal_cents, LedgerTxCategory::LoanDisbursement, true);
            if (disbursed <= 0)
            {
                return 0u;
            }
            const std::uint32_t cid = static_cast<std::uint32_t>(debt_contracts.size() + 1);
            debt_contracts.push_back(DebtContract{
                .contract_id                   = cid,
                .debtor_slot                   = borrower_slot,
                .debtor_persona_at_origination = actors.public_persona_ids[borrower_slot],
                .creditor_slot                 = bank_slot,
                .principal_cents               = disbursed,
                .accrued_interest_cents        = 0LL,
                .annual_interest_bp            = annual_rate_bp,
                .originated_hunix_sec          = current_date.to_hunix_seconds(),
                .active                        = true,
                .hidden_by_debt_dodge          = false,
                .resolved_by_clawback          = false
            });
            familiarity_matrix_[pack_pair(bank_slot, borrower_slot)] = 0.85f;
            return cid;
        }

        [[nodiscard]] std::int64_t compute_debt_for_tier(
            std::uint32_t debtor_slot,
            EpistemicTier tier,
            bool observer_knows_true_identity = false) const noexcept
        {
            std::int64_t sum = 0;
            const std::uint32_t cur_pid = actors.public_persona_ids[debtor_slot];
            for (const auto& d : debt_contracts)
            {
                if (!d.active || d.debtor_slot != debtor_slot) continue;
                if (tier == EpistemicTier::Factual_GODSEYE || observer_knows_true_identity)
                {
                    sum += d.total_owed_cents();
                }
                else
                {
                    // Public / unaware observer only sees debts attached to the active PublicPersonaId!
                    if (!d.hidden_by_debt_dodge && d.debtor_persona_at_origination == cur_pid)
                    {
                        sum += d.total_owed_cents();
                    }
                }
            }
            return sum;
        }

        // --------------------------------------------------------------------
        // Mortal Player Locality, Superman Override & 3-Tier Query API
        // --------------------------------------------------------------------

        [[nodiscard]] std::int32_t manhattan_lot_distance(std::uint32_t slot_a, std::uint32_t slot_b) const noexcept
        {
            if (actors.region_ids[slot_a] != actors.region_ids[slot_b] ||
                actors.city_tile_ids[slot_a] != actors.city_tile_ids[slot_b])
            {
                return 1000000;
            }
            const std::int32_t dx = std::abs(actors.parcel_lot_x[slot_a] - actors.parcel_lot_x[slot_b]);
            const std::int32_t dy = std::abs(actors.parcel_lot_y[slot_a] - actors.parcel_lot_y[slot_b]);
            return dx + dy;
        }

        [[nodiscard]] bool can_mortal_player_observe_directly(std::uint32_t target_slot) const noexcept
        {
            if (!player.alive || target_slot >= actors.size()) return false;
            return manhattan_lot_distance(player.player_slot, target_slot) <= player.perception_radius_lots;
        }

        // Player attempts a direct close inspection / audit of `target_slot`.
        // - In LegalMortal: strictly requires physical co-location within `perception_radius_lots`!
        // - In Superman_SolarMode: succeeds globally from anywhere on the planet, watermarking `kTaint_RemoteGlobalAct`!
        bool player_inspect_character(std::uint32_t target_slot)
        {
            if (target_slot >= actors.size()) return false;
            const std::int64_t now_hunix = current_date.to_hunix_seconds();

            const bool within_mortal_range = can_mortal_player_observe_directly(target_slot);
            if (!within_mortal_range)
            {
                if (watermark.current_mode != AgencyMode::Superman_SolarMode)
                {
                    return false; // Blocked by mortal physical locality!
                }
                ++watermark.superman_interventions;
                watermark.record_taint(
                    WatermarkFlags::kTaint_SupermanActive | WatermarkFlags::kTaint_RemoteGlobalAct,
                    now_hunix);
            }

            // Perform close inspection using player's acuity (or 1.0f in Superman mode)
            const float eff_acuity = (watermark.current_mode == AgencyMode::Superman_SolarMode)
                ? 1.0f
                : actors.trait_acuity[player.player_slot];

            run_encounter_between(player.player_slot, target_slot, 0.5f, 20.0f, eff_acuity);
            attempt_forensic_audit(player.player_slot, target_slot, eff_acuity);
            return true;
        }

        // Mortal death vs. Superman Solar Immortality + Heir Succession!
        bool trigger_lethal_hazard_on_player()
        {
            const std::int64_t now_hunix = current_date.to_hunix_seconds();
            if (watermark.current_mode == AgencyMode::Superman_SolarMode)
            {
                ++watermark.superman_interventions;
                watermark.record_taint(
                    WatermarkFlags::kTaint_SupermanActive | WatermarkFlags::kTaint_DeathBypassed,
                    now_hunix);
                return false; // Player survived via Solar Mode immortality!
            }

            if (!player.alive) return true;

            const std::uint32_t old_slot = player.player_slot;
            actors.alive[old_slot]       = 0u;
            player.alive                 = false;

            if (player.designated_heir_slot != kInvalidSlot &&
                player.designated_heir_slot < actors.size() &&
                actors.alive[player.designated_heir_slot])
            {
                const std::uint32_t heir = player.designated_heir_slot;
                const std::int64_t estate_cents = actors.factual_cash_cents[old_slot];
                transfer_cents_double_entry(old_slot, heir, estate_cents, LedgerTxCategory::EstateInheritance, true);

                const std::size_t docs_passed = vault.transfer_documented_dossier_to_heir(old_slot, heir, now_hunix);

                player.player_slot            = heir;
                player.player_entity          = EntityHandle{ heir, actors.generations[heir] };
                player.region_id              = actors.region_ids[heir];
                player.city_tile_id           = actors.city_tile_ids[heir];
                player.parcel_lot_x           = actors.parcel_lot_x[heir];
                player.parcel_lot_y           = actors.parcel_lot_y[heir];
                player.alive                  = true;
                player.designated_heir_slot   = kInvalidSlot;
                ++player.succession_generation_count;

                record_chronicle(
                    EmergentDramaKind::MortalPlayerSuccession,
                    old_slot, heir, estate_cents, static_cast<float>(docs_passed),
                    "Estate of " + actors.public_display_names[old_slot] + " passed to heir " +
                        actors.public_display_names[heir] + " (" + format_money_cents(estate_cents) + ").",
                    "Succession Gen #" + std::to_string(player.succession_generation_count) +
                        ": " + std::to_string(docs_passed) + " documented dossier secrets inherited; unrecorded memories lost.");
            }
            return true;
        }

        // Core 3-Tier Epistemic Query!
        // Querying `EpistemicTier::Factual_GODSEYE` automatically watermarks the session!
        [[nodiscard]] TieredCharacterView query_character_view(
            std::uint32_t subject_slot,
            EpistemicTier tier)
        {
            if (tier == EpistemicTier::Factual_GODSEYE)
            {
                ++watermark.godseye_queries_issued;
                watermark.record_taint(WatermarkFlags::kTaint_GodseyePeeked, current_date.to_hunix_seconds());
                return build_factual_view_internal(subject_slot, true);
            }
            return query_non_godseye_view(subject_slot, tier, player.player_slot);
        }

        // Read-only view for KnownToPublic or KnownToPlayer (zero GODSEYE taint!).
        [[nodiscard]] TieredCharacterView query_non_godseye_view(
            std::uint32_t subject_slot,
            EpistemicTier tier,
            std::uint32_t observer_slot) const
        {
            TieredCharacterView v{};
            v.queried_tier         = (tier == EpistemicTier::Factual_GODSEYE) ? EpistemicTier::KnownToPublic : tier;
            v.slot_id              = subject_slot;
            const std::uint32_t pid= actors.public_persona_ids[subject_slot];
            v.perceived_persona_id = pid;
            v.display_name         = actors.public_display_names[subject_slot];
            v.true_name_if_known   = v.display_name;
            v.perceived_sex        = actors.public_presented_sex[subject_slot];
            v.perceived_post_op    = (actors.public_known_post_op[subject_slot] != 0u);
            v.perceived_fertility  = v.perceived_post_op
                ? 0.0f
                : ((actors.actor_kinds[subject_slot] == SocialActorKind::Individual) ? 0.75f : 0.0f);
            v.face_code            = actors.factual_face_codes[subject_slot];
            v.appearance_code      = actors.public_appearance_codes[subject_slot];
            v.perceived_cash_cents = actors.reported_cash_cents[subject_slot];
            v.public_credit_rating_bp = actors.public_credit_rating_bp[subject_slot];
            v.public_reputation    = actors.public_reputation[subject_slot];
            v.has_godseye_badge    = false;

            bool knows_true_id = false;
            if (v.queried_tier == EpistemicTier::KnownToPlayer)
            {
                // Fallback to KnownToPublic by default; apply sparse overrides where confidence >= threshold!
                if (const auto* id_rec = vault.find_belief(observer_slot, subject_slot, FactKind::TrueIdentitySlot, pid))
                {
                    if (id_rec->confidence >= SparseEpistemicVault::kActionableConfidenceThreshold &&
                        actors.is_in_disguise[subject_slot])
                    {
                        knows_true_id            = true;
                        v.known_disguise_active  = true;
                        v.known_prior_persona_id = actors.prior_persona_id[subject_slot];
                        v.true_name_if_known     = actors.factual_birth_names[subject_slot];
                    }
                }
                if (const auto* sex_rec = vault.find_belief(observer_slot, subject_slot, FactKind::BiologicalSexFact, pid))
                {
                    if (sex_rec->confidence >= SparseEpistemicVault::kActionableConfidenceThreshold)
                    {
                        v.perceived_sex = (sex_rec->claimed_value == 1) ? BiologicalSex::Female : BiologicalSex::Male;
                    }
                }
                if (const auto* po_rec = vault.find_belief(observer_slot, subject_slot, FactKind::PostOpTransitionFact, pid))
                {
                    if (po_rec->confidence >= SparseEpistemicVault::kActionableConfidenceThreshold)
                    {
                        v.perceived_post_op = (po_rec->claimed_value != 0);
                        if (v.perceived_post_op) v.perceived_fertility = 0.0f;
                    }
                }
                if (const auto* fert_rec = vault.find_belief(observer_slot, subject_slot, FactKind::FertilityBasisPoints, pid))
                {
                    if (fert_rec->confidence >= SparseEpistemicVault::kActionableConfidenceThreshold)
                    {
                        v.perceived_fertility = static_cast<float>(fert_rec->claimed_value) / 10000.0f;
                    }
                }
                if (const auto* cash_rec = vault.find_belief(observer_slot, subject_slot, FactKind::TrueMeasuredCashCents, pid))
                {
                    if (cash_rec->confidence >= SparseEpistemicVault::kActionableConfidenceThreshold)
                    {
                        v.perceived_cash_cents   = cash_rec->claimed_value;
                        v.known_ledger_gap_cents = actors.reported_cash_cents[subject_slot] - cash_rec->claimed_value;
                        v.known_ledger_falsified = (std::abs(v.known_ledger_gap_cents) > 0);
                    }
                }
            }

            v.perceived_debt_cents      = compute_debt_for_tier(subject_slot, v.queried_tier, knows_true_id);
            v.perceived_net_worth_cents = v.perceived_cash_cents - v.perceived_debt_cents;
            return v;
        }

        // --------------------------------------------------------------------
        // Emergent Social Mechanics: Ledger Fraud, Debt-Dodge Disguise,
        // Bayesian Recognition, Blackmail Extortion & Public Whistleblowing
        // --------------------------------------------------------------------

        // 1. Ledger Falsification ("Cooking the Books")
        bool attempt_cook_ledger(std::uint32_t slot, std::int64_t inflated_addition_cents)
        {
            if (slot >= actors.size() || inflated_addition_cents <= 0) return false;
            actors.reported_cash_cents[slot] = actors.factual_cash_cents[slot] + inflated_addition_cents;
            // Boosts public credit rating falsely based on reported cushion!
            actors.public_credit_rating_bp[slot] = std::min(840, actors.public_credit_rating_bp[slot] + 35);

            // Self knows their own true measured cash
            vault.upsert_belief(EpistemicBeliefRecord{
                .observer_slot       = slot,
                .subject_slot        = slot,
                .subject_persona_id  = actors.public_persona_ids[slot],
                .fact_kind           = FactKind::TrueMeasuredCashCents,
                .source_kind         = SourceKind::ForensicLedgerAudit,
                .documented_proof    = 1u,
                .actionable_leverage = 0u,
                .confidence          = 1.0f,
                .claimed_value       = actors.factual_cash_cents[slot],
                .hunix_timestamp_sec = current_date.to_hunix_seconds()
            });
            return true;
        }

        // 2. Debt-Dodge Identity Reset (Flee & Disguise)
        bool execute_debt_dodge_disguise(std::uint32_t slot, const std::string& new_alias_name, bool allow_cross_dress)
        {
            if (slot >= actors.size() || !actors.alive[slot] || actors.is_in_disguise[slot])
            {
                return false;
            }

            const std::uint32_t old_pid  = actors.public_persona_ids[slot];
            const std::string   old_name = actors.public_display_names[slot];
            const AppearanceCode old_app = actors.public_appearance_codes[slot];
            const BiologicalSex  old_sex = actors.public_presented_sex[slot];

            std::int64_t dodged_debt_cents = 0;
            for (auto& d : debt_contracts)
            {
                if (d.active && d.debtor_slot == slot)
                {
                    d.hidden_by_debt_dodge = true;
                    dodged_debt_cents += d.total_owed_cents();
                    // Creditor remembers the vanished debtor well!
                    familiarity_matrix_[pack_pair(d.creditor_slot, slot)] =
                        std::max(familiarity_matrix_[pack_pair(d.creditor_slot, slot)], 0.90f);
                }
            }

            // Squirrel factual cash into off-ledger hidden reserve
            actors.hidden_reserve_cents[slot] = actors.factual_cash_cents[slot];

            BiologicalSex new_pres = old_sex;
            const AppearanceCode new_app = AppearanceCode::craft_disguise(
                old_app, old_sex, new_pres, allow_cross_dress, rng);

            const std::uint32_t new_pid = next_persona_id++;
            actors.is_in_disguise[slot]             = 1u;
            actors.prior_persona_id[slot]           = old_pid;
            actors.pre_disguise_appearance[slot]    = old_app;
            actors.pre_disguise_presented_sex[slot] = old_sex;
            actors.pre_disguise_name[slot]          = old_name;

            actors.public_persona_ids[slot]         = new_pid;
            actors.public_display_names[slot]       = new_alias_name;
            actors.public_presented_sex[slot]       = new_pres;
            actors.public_appearance_codes[slot]    = new_app;
            // Present modest clean balance publicly under new alias
            actors.reported_cash_cents[slot]        = actors.factual_cash_cents[slot] / 2;
            actors.public_credit_rating_bp[slot]    = 660;
            actors.public_reputation[slot]          = 0.68f;

            // Relocate lots within town
            actors.parcel_lot_x[slot] = rng.range_int(0, 60);
            actors.parcel_lot_y[slot] = rng.range_int(0, 60);

            ++total_disguise_flights;
            const float mask = appearance_disguise_mask(old_app, new_app, old_sex, new_pres);
            record_chronicle(
                EmergentDramaKind::DebtDodgeDisguiseFlight,
                slot, kInvalidSlot, dodged_debt_cents, mask,
                "Debtor '" + old_name + "' (Persona #" + std::to_string(old_pid) +
                    ") vanished owing " + format_money_cents(dodged_debt_cents) +
                    "; newcomer '" + new_alias_name + "' (Persona #" + std::to_string(new_pid) + ") arrived in town.",
                "[GODSEYE] Slot #" + std::to_string(slot) + " Face=" + actors.factual_face_codes[slot].encode() +
                    " mutated App " + old_app.encode() + " -> " + new_app.encode() +
                    " (DisguiseMask=" + format_f2(mask) + ", Stashed=" + format_money_cents(actors.factual_cash_cents[slot]) + ").");
            return true;
        }

        // 3. Bayesian Biometric Encounter Between Observer & Target
        BayesianUpdateResult run_encounter_between(
            std::uint32_t observer_slot,
            std::uint32_t target_slot,
            float distance_lots,
            float duration_minutes,
            float override_acuity = -1.0f)
        {
            ++total_encounters_processed;
            BayesianUpdateResult res{};
            if (observer_slot == target_slot ||
                observer_slot >= actors.size() || target_slot >= actors.size())
            {
                return res;
            }

            const float acuity = (override_acuity >= 0.0f) ? override_acuity : actors.trait_acuity[observer_slot];

            // Case A: Target is wearing an active disguise -> check if observer knew the prior persona!
            if (actors.is_in_disguise[target_slot])
            {
                const float fam = get_familiarity(observer_slot, target_slot);
                if (fam > 0.01f)
                {
                    const std::uint64_t pair_key = pack_pair(observer_slot, target_slot);
                    auto& susp                   = suspicions_[pair_key];
                    if (susp.observed_current_persona_id != actors.public_persona_ids[target_slot])
                    {
                        susp.suspected_prior_persona_id  = actors.prior_persona_id[target_slot];
                        susp.observed_current_persona_id = actors.public_persona_ids[target_slot];
                        susp.log_odds                    = -5.29f; // ~0.5% initial prior
                        susp.encounter_count             = 0;
                    }

                    const float mask = appearance_disguise_mask(
                        actors.pre_disguise_appearance[target_slot],
                        actors.public_appearance_codes[target_slot],
                        actors.pre_disguise_presented_sex[target_slot],
                        actors.public_presented_sex[target_slot]);

                    BayesianEncounterParams params{
                        .distance_lots       = distance_lots,
                        .half_decay_lots     = 6.0f,
                        .observer_acuity     = acuity,
                        .familiarity         = fam,
                        .interaction_minutes = duration_minutes
                    };

                    res = evaluate_bayesian_recognition(
                        susp.log_odds,
                        actors.factual_face_codes[target_slot],
                        actors.factual_face_codes[target_slot],
                        mask,
                        params);

                    susp.log_odds = res.posterior_log_odds;
                    ++susp.encounter_count;

                    if (res.posterior_probability >= 0.85f)
                    {
                        const bool was_known = (vault.find_belief(
                            observer_slot, target_slot, FactKind::TrueIdentitySlot,
                            actors.public_persona_ids[target_slot]) != nullptr);

                        const std::int64_t now_hunix = current_date.to_hunix_seconds();
                        vault.upsert_belief(EpistemicBeliefRecord{
                            .observer_slot       = observer_slot,
                            .subject_slot        = target_slot,
                            .subject_persona_id  = actors.public_persona_ids[target_slot],
                            .fact_kind           = FactKind::TrueIdentitySlot,
                            .source_kind         = SourceKind::BiometricRecognition,
                            .documented_proof    = static_cast<std::uint8_t>(res.posterior_probability >= 0.96f ? 1u : 0u),
                            .actionable_leverage = 1u,
                            .confidence          = res.posterior_probability,
                            .claimed_value       = static_cast<std::int64_t>(target_slot),
                            .hunix_timestamp_sec = now_hunix
                        });

                        if (actors.public_presented_sex[target_slot] != actors.factual_biological_sex[target_slot])
                        {
                            vault.upsert_belief(EpistemicBeliefRecord{
                                .observer_slot       = observer_slot,
                                .subject_slot        = target_slot,
                                .subject_persona_id  = actors.public_persona_ids[target_slot],
                                .fact_kind           = FactKind::BiologicalSexFact,
                                .source_kind         = SourceKind::BiometricRecognition,
                                .documented_proof    = 0u,
                                .actionable_leverage = 1u,
                                .confidence          = res.posterior_probability,
                                .claimed_value       = static_cast<std::int64_t>(actors.factual_biological_sex[target_slot]),
                                .hunix_timestamp_sec = now_hunix
                            });
                        }

                        if (!was_known)
                        {
                            record_chronicle(
                                EmergentDramaKind::DisguisePiercedPrivately,
                                observer_slot, target_slot,
                                compute_debt_for_tier(target_slot, EpistemicTier::Factual_GODSEYE, true),
                                res.posterior_probability,
                                "Rumors stir as " + actors.public_display_names[observer_slot] +
                                    " scrutinizes newcomer '" + actors.public_display_names[target_slot] + "' closely.",
                                "[GODSEYE] " + actors.factual_birth_names[observer_slot] +
                                    " recognized fugitive " + actors.factual_birth_names[target_slot] +
                                    " after " + std::to_string(susp.encounter_count) +
                                    " encounters (P=" + format_f2(res.posterior_probability) + ")!");
                        }
                    }
                }
                else
                {
                    // Building familiarity with the current persona slowly
                    set_familiarity(observer_slot, target_slot, std::min(0.95f, fam + 0.08f));
                }
            }
            else
            {
                // Normal non-disguised encounter builds familiarity (making future debt-dodges riskier!)
                const float fam = get_familiarity(observer_slot, target_slot);
                set_familiarity(observer_slot, target_slot, std::min(0.95f, fam + 0.06f));

                // Close interaction can also notice cross-dressed presentation if non-post-op
                if (actors.public_presented_sex[target_slot] != actors.factual_biological_sex[target_slot] &&
                    !actors.factual_post_op_transition[target_slot] &&
                    distance_lots <= 1.5f)
                {
                    const float detect_p = acuity * 0.25f * std::min(1.5f, duration_minutes / 15.0f);
                    if (rng.next_float() < detect_p)
                    {
                        vault.upsert_belief(EpistemicBeliefRecord{
                            .observer_slot       = observer_slot,
                            .subject_slot        = target_slot,
                            .subject_persona_id  = actors.public_persona_ids[target_slot],
                            .fact_kind           = FactKind::BiologicalSexFact,
                            .source_kind         = SourceKind::DirectEyewitness,
                            .documented_proof    = 0u,
                            .actionable_leverage = static_cast<std::uint8_t>(law.cultural_nonconformity_stigma > 0.3f ? 1u : 0u),
                            .confidence          = 0.88f,
                            .claimed_value       = static_cast<std::int64_t>(actors.factual_biological_sex[target_slot]),
                            .hunix_timestamp_sec = current_date.to_hunix_seconds()
                        });
                    }
                }
            }

            return res;
        }

        // 4. Forensic Ledger Audit (Discovers Reported vs. Measured Financial Discrepancy)
        bool attempt_forensic_audit(std::uint32_t auditor_slot, std::uint32_t subject_slot, float override_acuity = -1.0f)
        {
            if (auditor_slot >= actors.size() || subject_slot >= actors.size()) return false;
            const std::int64_t gap = actors.reported_cash_cents[subject_slot] - actors.factual_cash_cents[subject_slot];
            if (std::abs(gap) <= 0) return false;

            const float acuity      = (override_acuity >= 0.0f) ? override_acuity : actors.trait_acuity[auditor_slot];
            const float gap_ratio   = static_cast<float>(std::abs(gap)) /
                static_cast<float>(std::max<std::int64_t>(10000LL, actors.factual_cash_cents[subject_slot] + 10000LL));
            const float detect_prob = std::clamp(acuity * (0.25f + 0.35f * std::min(2.0f, gap_ratio)), 0.05f, 0.98f);

            if (rng.next_float() < detect_prob)
            {
                const std::uint32_t pid = actors.public_persona_ids[subject_slot];
                const bool was_known    = (vault.find_belief(auditor_slot, subject_slot, FactKind::TrueMeasuredCashCents, pid) != nullptr);
                const std::int64_t now  = current_date.to_hunix_seconds();

                vault.upsert_belief(EpistemicBeliefRecord{
                    .observer_slot       = auditor_slot,
                    .subject_slot        = subject_slot,
                    .subject_persona_id  = pid,
                    .fact_kind           = FactKind::TrueMeasuredCashCents,
                    .source_kind         = SourceKind::ForensicLedgerAudit,
                    .documented_proof    = 1u,
                    .actionable_leverage = 1u,
                    .confidence          = 0.97f,
                    .claimed_value       = actors.factual_cash_cents[subject_slot],
                    .hunix_timestamp_sec = now
                });
                vault.upsert_belief(EpistemicBeliefRecord{
                    .observer_slot       = auditor_slot,
                    .subject_slot        = subject_slot,
                    .subject_persona_id  = pid,
                    .fact_kind           = FactKind::EmbezzledLedgerCents,
                    .source_kind         = SourceKind::ForensicLedgerAudit,
                    .documented_proof    = 1u,
                    .actionable_leverage = 1u,
                    .confidence          = 0.97f,
                    .claimed_value       = gap,
                    .hunix_timestamp_sec = now
                });

                if (!was_known)
                {
                    const std::string kind_desc = (gap > 0)
                        ? ("inflated ledger gap of +" + format_money_cents(gap))
                        : ("concealed off-ledger cash stash of " + format_money_cents(-gap));
                    record_chronicle(
                        EmergentDramaKind::AuditUncoveredFraud,
                        auditor_slot, subject_slot, std::abs(gap), detect_prob,
                        actors.public_display_names[auditor_slot] + " scrutinized private financial records of " +
                            actors.public_display_names[subject_slot] + ".",
                        "[GODSEYE] Forensic audit uncovered " + kind_desc + " on " +
                            actors.public_display_names[subject_slot] +
                            " (Reported=" + format_money_cents(actors.reported_cash_cents[subject_slot]) +
                            " vs Measured=" + format_money_cents(actors.factual_cash_cents[subject_slot]) + ").");
                }
                return true;
            }
            return false;
        }

        // 5. Game-Theoretic Expected-Utility Leverage Decision:
        //    Observer holding actionable private leverage autonomously chooses among:
        //    (A) Keep Quiet, (B) Blackmail / Extort Hush Money (int64_t cents), or (C) Whistleblow / Publicize!
        enum class LeverageActionOutcome : std::uint8_t
        {
            NoActionableSecret = 0,
            KeptSilent         = 1,
            BlackmailPaid      = 2,
            BlackmailRefusedAndExposed = 3,
            BlackmailRefusedAndDropped = 4,
            WhistleblownDirectly       = 5
        };

        LeverageActionOutcome evaluate_and_act_on_leverage(
            std::uint32_t observer_slot,
            std::uint32_t subject_slot,
            FactKind secret_kind)
        {
            if (observer_slot == subject_slot ||
                observer_slot >= actors.size() || subject_slot >= actors.size())
            {
                return LeverageActionOutcome::NoActionableSecret;
            }

            const std::uint32_t cur_pid = actors.public_persona_ids[subject_slot];
            const EpistemicBeliefRecord* secret = vault.find_belief(observer_slot, subject_slot, secret_kind, cur_pid);
            if (!secret || !secret->actionable_leverage ||
                secret->confidence < SparseEpistemicVault::kActionableConfidenceThreshold)
            {
                return LeverageActionOutcome::NoActionableSecret;
            }

            // Estimate harm / stakes to target in exact cents equivalent
            std::int64_t exposure_stakes_cents = 100000LL; // $1,000 baseline reputational stakes
            if (secret_kind == FactKind::TrueIdentitySlot && actors.is_in_disguise[subject_slot])
            {
                exposure_stakes_cents = std::max<std::int64_t>(
                    300000LL,
                    compute_debt_for_tier(subject_slot, EpistemicTier::Factual_GODSEYE, true) + law.fraud_statutory_fine_cents);
            }
            else if (secret_kind == FactKind::TrueMeasuredCashCents || secret_kind == FactKind::EmbezzledLedgerCents)
            {
                const std::int64_t gap = std::abs(actors.reported_cash_cents[subject_slot] - actors.factual_cash_cents[subject_slot]);
                if (gap == 0) return LeverageActionOutcome::NoActionableSecret;
                exposure_stakes_cents = gap + law.fraud_statutory_fine_cents;
            }
            else if (secret_kind == FactKind::BiologicalSexFact)
            {
                exposure_stakes_cents = static_cast<std::int64_t>(500000.0f * law.cultural_nonconformity_stigma);
            }

            const float o_honesty  = actors.trait_honesty[observer_slot];
            const float o_greed    = actors.trait_greed[observer_slot];
            const float o_audacity = actors.trait_audacity[observer_slot];
            const float o_paranoia = actors.trait_paranoia[observer_slot];

            // Banks & Civic Auditors strongly prefer legal whistleblowing/recovery over criminal blackmail
            const bool institutional_actor = (actors.actor_kinds[observer_slot] == SocialActorKind::Bank ||
                                              actors.actor_kinds[observer_slot] == SocialActorKind::CivicTreasury);

            const std::int64_t expected_bounty_cents = (exposure_stakes_cents * law.whistleblower_bounty_bp) / 10000LL;

            // Demand size calibrated by blackmailer's greed (12% .. 38% of stakes, bounded by perceived target liquidity)
            const float demand_frac = 0.12f + 0.26f * o_greed;
            const std::int64_t max_perceived_liq = std::max<std::int64_t>(
                25000LL, actors.factual_cash_cents[subject_slot]);
            const std::int64_t demand_cents = std::clamp<std::int64_t>(
                static_cast<std::int64_t>(static_cast<double>(exposure_stakes_cents) * demand_frac),
                5000LL,
                max_perceived_liq);

            // Normalized subjective utilities for Observer O:
            const float u_silent = 0.22f + 0.35f * o_paranoia;
            const float u_whistleblow = (institutional_actor ? 2.5f : 0.0f) +
                1.25f * o_honesty +
                0.35f * std::log10(1.0f + static_cast<float>(expected_bounty_cents) / 10000.0f) -
                0.25f * o_paranoia;
            const float u_blackmail = (institutional_actor ? -5.0f : 0.0f) +
                1.30f * o_greed +
                0.65f * o_audacity -
                1.55f * o_honesty -
                0.30f * o_paranoia +
                0.40f * std::log10(1.0f + static_cast<float>(demand_cents) / 10000.0f);

            if (u_whistleblow >= u_blackmail && u_whistleblow >= u_silent)
            {
                publicize_and_enforce_secret(observer_slot, subject_slot, secret_kind);
                return LeverageActionOutcome::WhistleblownDirectly;
            }

            if (u_blackmail > u_silent && u_blackmail > u_whistleblow)
            {
                // Target T evaluates Subgame-Perfect Reservation Price: Pay Hush Money vs Refuse!
                const float t_audacity = actors.trait_audacity[subject_slot];
                const float t_paranoia = actors.trait_paranoia[subject_slot];
                const std::int64_t t_cash = actors.factual_cash_cents[subject_slot];

                // Target's maximum willingness-to-pay in cents
                const float reservation_frac = std::clamp(0.45f + 0.30f * t_paranoia - 0.32f * t_audacity, 0.08f, 0.75f);
                const std::int64_t reservation_cents = std::min<std::int64_t>(
                    t_cash,
                    static_cast<std::int64_t>(static_cast<double>(exposure_stakes_cents) * reservation_frac));

                if (t_cash >= demand_cents && demand_cents <= reservation_cents)
                {
                    // Hush money settled in exact int64_t cents via double-entry!
                    // Target hides hush-money outflow if already cooking books; blackmailer hides illicit income off-ledger!
                    const bool sender_honest = (actors.reported_cash_cents[subject_slot] == actors.factual_cash_cents[subject_slot]);
                    const std::int64_t paid  = transfer_cents_double_entry(
                        subject_slot, observer_slot, demand_cents, LedgerTxCategory::BlackmailHushMoney,
                        sender_honest, false);
                    if (paid > 0)
                    {
                        actors.hidden_reserve_cents[observer_slot] = std::min(
                            actors.factual_cash_cents[observer_slot],
                            actors.hidden_reserve_cents[observer_slot] + paid);
                        total_blackmail_settled_cents += paid;
                        ++total_blackmail_events;

                        // Target now knows Observer is blackmailing them!
                        vault.upsert_belief(EpistemicBeliefRecord{
                            .observer_slot       = subject_slot,
                            .subject_slot        = observer_slot,
                            .subject_persona_id  = actors.public_persona_ids[observer_slot],
                            .fact_kind           = secret_kind,
                            .source_kind         = SourceKind::BlackmailCounterparty,
                            .documented_proof    = 0u,
                            .actionable_leverage = 0u,
                            .confidence          = 1.0f,
                            .claimed_value       = paid,
                            .hunix_timestamp_sec = current_date.to_hunix_seconds()
                        });

                        record_chronicle(
                            EmergentDramaKind::BlackmailExtortionPaid,
                            observer_slot, subject_slot, paid, secret->confidence,
                            "Quiet private transfer observed between '" + actors.public_display_names[subject_slot] +
                                "' and '" + actors.public_display_names[observer_slot] + "'.",
                            "[GODSEYE] BLACKMAIL PAID: " + actors.factual_birth_names[subject_slot] +
                                " paid " + format_money_cents(paid) + " hush money to " +
                                actors.factual_birth_names[observer_slot] + " to suppress secret #" +
                                std::to_string(static_cast<int>(secret_kind)) + ".");
                        return LeverageActionOutcome::BlackmailPaid;
                    }
                }

                // Target REFUSED extortion! Does blackmailer retaliate by exposing publicly?
                const float retaliate_score = 0.55f * o_audacity + 0.35f * o_honesty + 0.25f * (1.0f - o_paranoia);
                if (retaliate_score > 0.42f)
                {
                    record_chronicle(
                        EmergentDramaKind::BlackmailRefused,
                        observer_slot, subject_slot, demand_cents, retaliate_score,
                        "Bitter dispute erupts between '" + actors.public_display_names[observer_slot] +
                            "' and '" + actors.public_display_names[subject_slot] + "'!",
                        "[GODSEYE] " + actors.factual_birth_names[subject_slot] + " refused " +
                            format_money_cents(demand_cents) + " extortion demand; blackmailer retaliated by going public!");
                    publicize_and_enforce_secret(observer_slot, subject_slot, secret_kind);
                    return LeverageActionOutcome::BlackmailRefusedAndExposed;
                }
                return LeverageActionOutcome::BlackmailRefusedAndDropped;
            }

            return LeverageActionOutcome::KeptSilent;
        }

        // 6. Whistleblowing / Public Exposure -> Updates KnownToPublic, Triggers Clawback, Fines & Bounties!
        void publicize_and_enforce_secret(
            std::uint32_t whistleblower_slot,
            std::uint32_t subject_slot,
            FactKind secret_kind)
        {
            if (subject_slot >= actors.size()) return;
            ++total_whistleblow_events;

            std::int64_t total_recovered_or_fined = 0;

            if (secret_kind == FactKind::TrueIdentitySlot && actors.is_in_disguise[subject_slot])
            {
                const std::string fake_alias = actors.public_display_names[subject_slot];
                const std::uint32_t fake_pid = actors.public_persona_ids[subject_slot];
                const std::uint32_t orig_pid = actors.prior_persona_id[subject_slot];

                // Restore KnownToPublic identity to true historical persona!
                actors.is_in_disguise[subject_slot]      = 0u;
                actors.public_persona_ids[subject_slot]  = orig_pid;
                actors.public_display_names[subject_slot]= actors.factual_birth_names[subject_slot];
                actors.reported_cash_cents[subject_slot] = actors.factual_cash_cents[subject_slot];
                actors.hidden_reserve_cents[subject_slot]= 0LL;
                actors.public_credit_rating_bp[subject_slot] = 320;
                actors.public_reputation[subject_slot]   = 0.08f;

                // Re-attach all dodged debts and execute pro-rata double-entry Creditor Clawback!
                for (auto& d : debt_contracts)
                {
                    if (d.active && d.debtor_slot == subject_slot)
                    {
                        d.hidden_by_debt_dodge = false;
                        d.debtor_persona_at_origination = orig_pid;
                    }
                }

                // Pay statutory whistleblower bounty FIRST from seized estate if non-self
                if (whistleblower_slot < actors.size() && whistleblower_slot != subject_slot)
                {
                    const std::int64_t max_bounty = (actors.factual_cash_cents[subject_slot] * law.whistleblower_bounty_bp) / 10000LL;
                    if (max_bounty > 0)
                    {
                        const std::int64_t bounty_paid = transfer_cents_double_entry(
                            subject_slot, whistleblower_slot, max_bounty, LedgerTxCategory::WhistleblowerBounty, true);
                        total_whistleblower_bounties_cents += bounty_paid;
                    }
                }

                // Seize remaining liquid cash above bare survival subsistence ($50.00 = 5000 cents) to repay creditors!
                for (auto& d : debt_contracts)
                {
                    if (!d.active || d.debtor_slot != subject_slot) continue;
                    const std::int64_t seizable = std::max<std::int64_t>(0LL, actors.factual_cash_cents[subject_slot] - 5000LL);
                    if (seizable <= 0) break;

                    const std::int64_t owed = d.total_owed_cents();
                    const std::int64_t claw = std::min<std::int64_t>(seizable, owed);
                    const std::int64_t paid = transfer_cents_double_entry(
                        subject_slot, d.creditor_slot, claw, LedgerTxCategory::CreditorClawback, true);
                    total_clawback_recovered_cents += paid;
                    total_recovered_or_fined       += paid;

                    if (paid >= d.accrued_interest_cents)
                    {
                        const std::int64_t rem = paid - d.accrued_interest_cents;
                        d.accrued_interest_cents = 0;
                        d.principal_cents       -= rem;
                    }
                    else
                    {
                        d.accrued_interest_cents -= paid;
                    }
                    if (d.total_owed_cents() <= 0)
                    {
                        d.active               = false;
                        d.resolved_by_clawback = true;
                    }
                }

                // Check marriage annulment on identity fraud!
                if (law.annul_on_identity_fraud && actors.spouse_slot[subject_slot] != kInvalidSlot)
                {
                    const std::uint32_t sp = actors.spouse_slot[subject_slot];
                    if (!can_legally_marry_ignoring_current_union(subject_slot, sp) ||
                        actors.trait_honesty[sp] > 0.45f)
                    {
                        actors.spouse_slot[sp]           = kInvalidSlot;
                        actors.spouse_slot[subject_slot] = kInvalidSlot;
                        record_chronicle(
                            EmergentDramaKind::MarriageAnnulledOnFraud,
                            sp, subject_slot, 0LL, 1.0f,
                            "Parish court annuls marriage of " + actors.public_display_names[sp] +
                                " and unmasked impostor " + actors.public_display_names[subject_slot] + "!",
                            "[GODSEYE] Annulled under JurisdictionMarriageLaw::annul_on_identity_fraud.");
                    }
                }

                ++total_disguises_unmasked;
                record_chronicle(
                    EmergentDramaKind::PublicWhistleblowUnmask,
                    whistleblower_slot, subject_slot, total_recovered_or_fined, 1.0f,
                    "SCANDAL! Newcomer '" + fake_alias + "' (Persona #" + std::to_string(fake_pid) +
                        ") UNMASKED by " + actors.public_display_names[whistleblower_slot] +
                        " as fugitive debtor '" + actors.public_display_names[subject_slot] +
                        "'! Bailiffs claw back " + format_money_cents(total_recovered_or_fined) + "!",
                    "[GODSEYE] KnownToPublic reconciled to Factual; credit score -> 320; 0-cent conservation intact.");
            }
            else if (secret_kind == FactKind::TrueMeasuredCashCents || secret_kind == FactKind::EmbezzledLedgerCents)
            {
                const std::int64_t falsified_gap = actors.reported_cash_cents[subject_slot] - actors.factual_cash_cents[subject_slot];
                actors.reported_cash_cents[subject_slot]     = actors.factual_cash_cents[subject_slot];
                actors.hidden_reserve_cents[subject_slot]    = 0LL;
                actors.public_credit_rating_bp[subject_slot] = std::max(300, actors.public_credit_rating_bp[subject_slot] - 240);
                actors.public_reputation[subject_slot]       = std::max(0.05f, actors.public_reputation[subject_slot] - 0.45f);

                if (civic_treasury_slot != kInvalidSlot && civic_treasury_slot < actors.size())
                {
                    const std::int64_t fine_paid = transfer_cents_double_entry(
                        subject_slot, civic_treasury_slot, law.fraud_statutory_fine_cents,
                        LedgerTxCategory::FraudStatutoryFine, true, true);
                    total_recovered_or_fined += fine_paid;

                    if (whistleblower_slot < actors.size() && whistleblower_slot != subject_slot && fine_paid > 0)
                    {
                        const std::int64_t bounty = (fine_paid * law.whistleblower_bounty_bp) / 10000LL;
                        const std::int64_t b_paid = transfer_cents_double_entry(
                            civic_treasury_slot, whistleblower_slot, bounty,
                            LedgerTxCategory::WhistleblowerBounty, true, true);
                        total_whistleblower_bounties_cents += b_paid;
                    }
                }

                const std::string fraud_verb = (falsified_gap >= 0)
                    ? ("inflated books by " + format_money_cents(falsified_gap))
                    : ("hid off-ledger cash of " + format_money_cents(-falsified_gap));

                record_chronicle(
                    EmergentDramaKind::PublicWhistleblowUnmask,
                    whistleblower_slot, subject_slot, std::abs(falsified_gap), 1.0f,
                    "ACCOUNTING SCANDAL! " + actors.public_display_names[whistleblower_slot] +
                        " exposes that " + actors.public_display_names[subject_slot] + " " + fraud_verb + "!",
                    "[GODSEYE] Reported ledger forcibly reconciled to Measured cash (" +
                        format_money_cents(actors.factual_cash_cents[subject_slot]) + "); fine=" +
                        format_money_cents(total_recovered_or_fined) + ".");
            }
            else if (secret_kind == FactKind::BiologicalSexFact)
            {
                actors.public_presented_sex[subject_slot] = actors.factual_biological_sex[subject_slot];
                actors.public_reputation[subject_slot]    = std::max(
                    0.10f, actors.public_reputation[subject_slot] - 0.35f * law.cultural_nonconformity_stigma);

                if (law.annul_on_identity_fraud && actors.spouse_slot[subject_slot] != kInvalidSlot)
                {
                    const std::uint32_t sp = actors.spouse_slot[subject_slot];
                    if (!can_legally_marry_ignoring_current_union(subject_slot, sp))
                    {
                        actors.spouse_slot[sp]           = kInvalidSlot;
                        actors.spouse_slot[subject_slot] = kInvalidSlot;
                        record_chronicle(
                            EmergentDramaKind::MarriageAnnulledOnFraud,
                            sp, subject_slot, 0LL, 1.0f,
                            "Civil registry annuls marriage of " + actors.public_display_names[sp] +
                                " & " + actors.public_display_names[subject_slot] + " following sex-registry exposure.",
                            "[GODSEYE] Same-sex union disallowed under active JurisdictionMarriageLaw.");
                    }
                }
            }
            else if (secret_kind == FactKind::PostOpTransitionFact)
            {
                actors.public_known_post_op[subject_slot] = actors.factual_post_op_transition[subject_slot];
            }

            vault.neutralize_leverage_on_public_exposure(subject_slot, secret_kind);
            if (secret_kind == FactKind::TrueMeasuredCashCents || secret_kind == FactKind::EmbezzledLedgerCents)
            {
                vault.neutralize_leverage_on_public_exposure(subject_slot, FactKind::TrueMeasuredCashCents);
                vault.neutralize_leverage_on_public_exposure(subject_slot, FactKind::EmbezzledLedgerCents);
            }
        }

        // --------------------------------------------------------------------
        // Daily Emergent Town Tick (Economy + Courtship/Dynasty + Epistemic Society)
        // --------------------------------------------------------------------

        void step_simulation_day(
            const std::vector<std::uint32_t>& individual_slots,
            const std::vector<std::uint32_t>& firm_slots,
            const std::vector<std::uint32_t>& bank_slots,
            const std::vector<std::string>& alias_name_pool)
        {
            watermark.on_simulation_tick(current_date.to_hunix_seconds());
            const int day_of_year = (current_date.get_month() - 1) * 30 + current_date.get_day();

            // 1. Economic Pulse: Consumer spending -> Firms -> Wages + Occasional Volatile Speculation
            for (std::uint32_t c_slot : individual_slots)
            {
                if (!actors.alive[c_slot]) continue;
                // Walk randomly within town lots
                actors.parcel_lot_x[c_slot] = std::clamp(actors.parcel_lot_x[c_slot] + rng.range_int(-4, 4), 0, 60);
                actors.parcel_lot_y[c_slot] = std::clamp(actors.parcel_lot_y[c_slot] + rng.range_int(-4, 4), 0, 60);
                if (c_slot == player.player_slot)
                {
                    player.parcel_lot_x = actors.parcel_lot_x[c_slot];
                    player.parcel_lot_y = actors.parcel_lot_y[c_slot];
                }

                if (!firm_slots.empty() && actors.factual_cash_cents[c_slot] > 2500LL)
                {
                    const std::uint32_t f_slot = firm_slots[static_cast<std::size_t>(rng.range_int(0, static_cast<int>(firm_slots.size()) - 1))];
                    const std::int64_t spend   = rng.range_int(350, 1800); // $3.50 .. $18.00 daily living spend
                    const bool sender_honest   = (actors.reported_cash_cents[c_slot] == actors.factual_cash_cents[c_slot]);
                    const bool firm_honest     = (actors.reported_cash_cents[f_slot] == actors.factual_cash_cents[f_slot]);
                    transfer_cents_double_entry(c_slot, f_slot, spend, LedgerTxCategory::ConsumerCommerce, sender_honest, firm_honest);
                }

                // Employed wage payout
                const std::uint32_t emp = actors.employer_slot[c_slot];
                if (emp != kInvalidSlot && emp < actors.size() && actors.factual_cash_cents[emp] > 8000LL)
                {
                    const std::int64_t wage  = 950LL + static_cast<std::int64_t>(actors.trait_acuity[c_slot] * 900.0f);
                    const bool firm_honest   = (actors.reported_cash_cents[emp] == actors.factual_cash_cents[emp]);
                    const bool worker_honest = (actors.reported_cash_cents[c_slot] == actors.factual_cash_cents[c_slot]);
                    transfer_cents_double_entry(emp, c_slot, wage, LedgerTxCategory::WageOrDividend, firm_honest, worker_honest);
                }
            }

            // Civic treasury recirculates fines into public works wages so money never stagnates
            if (civic_treasury_slot != kInvalidSlot &&
                actors.factual_cash_cents[civic_treasury_slot] > 100000LL &&
                !individual_slots.empty())
            {
                const std::uint32_t worker = individual_slots[static_cast<std::size_t>(
                    rng.range_int(0, static_cast<int>(individual_slots.size()) - 1))];
                transfer_cents_double_entry(civic_treasury_slot, worker, 25000LL, LedgerTxCategory::CivicPublicWorks, true);
            }

            // 2. Monthly Credit, Speculative Ventures, Ledger Fraud & Debt-Dodge Flight
            if (current_date.get_day() == 15)
            {
                // Accrue monthly interest on active debt contracts & service debt
                for (auto& d : debt_contracts)
                {
                    if (!d.active) continue;
                    const std::int64_t monthly_interest = (d.principal_cents * d.annual_interest_bp) / (10000LL * 12LL);
                    d.accrued_interest_cents += monthly_interest;

                    if (!d.hidden_by_debt_dodge)
                    {
                        const std::int64_t installment = monthly_interest + (d.principal_cents / 36LL);
                        const std::int64_t cash        = actors.factual_cash_cents[d.debtor_slot];
                        if (cash >= installment)
                        {
                            const bool debtor_honest   = (actors.reported_cash_cents[d.debtor_slot] == cash);
                            const bool creditor_honest = (actors.reported_cash_cents[d.creditor_slot] == actors.factual_cash_cents[d.creditor_slot]);
                            const std::int64_t paid    = transfer_cents_double_entry(
                                d.debtor_slot, d.creditor_slot, installment, LedgerTxCategory::DebtServicePayment,
                                debtor_honest, creditor_honest);
                            if (paid >= d.accrued_interest_cents)
                            {
                                d.principal_cents -= (paid - d.accrued_interest_cents);
                                d.accrued_interest_cents = 0;
                            }
                            else
                            {
                                d.accrued_interest_cents -= paid;
                            }
                            if (d.total_owed_cents() <= 0) d.active = false;
                        }
                    }
                }

                // Audacious entrepreneurs borrow & speculate; distressed dishonest debtors cook books or flee in disguise!
                for (std::uint32_t c_slot : individual_slots)
                {
                    if (!actors.alive[c_slot] || c_slot == player.player_slot) continue;

                    const std::int64_t debt = compute_debt_for_tier(c_slot, EpistemicTier::KnownToPublic, false);

                    // Speculative venture borrowing
                    if (debt == 0 && actors.trait_audacity[c_slot] > 0.68f &&
                        actors.public_credit_rating_bp[c_slot] >= 650 &&
                        !bank_slots.empty() && rng.next_float() < 0.045f)
                    {
                        const std::uint32_t b_slot = bank_slots[static_cast<std::size_t>(
                            rng.range_int(0, static_cast<int>(bank_slots.size()) - 1))];
                        const std::int64_t loan_amt = static_cast<std::int64_t>(rng.range_int(4000, 14000)) * 100LL;
                        if (actors.factual_cash_cents[b_slot] > loan_amt * 2)
                        {
                            issue_loan_double_entry(b_slot, c_slot, loan_amt, 840);
                            // Venture gamble: either profits from firm trade or suffers heavy operating loss to suppliers!
                            if (!firm_slots.empty())
                            {
                                const std::uint32_t f_slot = firm_slots[static_cast<std::size_t>(
                                    rng.range_int(0, static_cast<int>(firm_slots.size()) - 1))];
                                if (rng.next_float() < 0.58f)
                                {
                                    // Venture loss! Cash flows to supplier firm (0-cent conserved!), leaving debtor underwater!
                                    const std::int64_t loss = (actors.factual_cash_cents[c_slot] * 78LL) / 100LL;
                                    transfer_cents_double_entry(c_slot, f_slot, loss, LedgerTxCategory::ConsumerCommerce, true);
                                }
                                else if (actors.factual_cash_cents[f_slot] > loan_amt / 2)
                                {
                                    transfer_cents_double_entry(f_slot, c_slot, loan_amt / 3, LedgerTxCategory::WageOrDividend, true);
                                }
                            }
                        }
                    }

                    // Distressed debtor decision: Cook Ledger vs Flee & Disguise!
                    const std::int64_t new_cash = actors.factual_cash_cents[c_slot];
                    const std::int64_t new_debt = compute_debt_for_tier(c_slot, EpistemicTier::KnownToPublic, false);
                    if (new_debt > new_cash * 2 + 250000LL)
                    {
                        if (!actors.is_in_disguise[c_slot] &&
                            actors.trait_audacity[c_slot] > 0.62f &&
                            actors.trait_honesty[c_slot] < 0.42f &&
                            rng.next_float() < 0.22f &&
                            !alias_name_pool.empty())
                        {
                            const std::string& alias = alias_name_pool[static_cast<std::size_t>(
                                (c_slot * 17u + next_persona_id) % alias_name_pool.size())] +
                                " #" + std::to_string(next_persona_id);
                            const bool cross_dress = (actors.trait_audacity[c_slot] > 0.80f && rng.next_float() < 0.40f);
                            execute_debt_dodge_disguise(c_slot, alias, cross_dress);
                        }
                        else if (actors.reported_cash_cents[c_slot] == new_cash &&
                                 actors.trait_honesty[c_slot] < 0.38f &&
                                 actors.trait_greed[c_slot] > 0.55f &&
                                 rng.next_float() < 0.28f)
                        {
                            const std::int64_t fake_cushion = new_debt + static_cast<std::int64_t>(rng.range_int(1500, 6000)) * 100LL;
                            attempt_cook_ledger(c_slot, fake_cushion);
                            record_chronicle(
                                EmergentDramaKind::LedgerCookingFraud,
                                c_slot, kInvalidSlot, fake_cushion, actors.trait_audacity[c_slot],
                                actors.public_display_names[c_slot] + " files upbeat financial statement showing " +
                                    format_money_cents(actors.reported_cash_cents[c_slot]) + " cash reserves.",
                                "[GODSEYE] Cooked books! True Measured cash is only " +
                                    format_money_cents(new_cash) + " against " + format_money_cents(new_debt) + " debt.");
                        }
                    }
                }
            }

            // 3. Daily Social Encounters, Bank Investigator Patrols, Audits & Leverage Subgames
            const int n_ind = static_cast<int>(individual_slots.size());
            if (n_ind >= 2)
            {
                const int daily_pairs = std::max(40, n_ind / 2);
                for (int e = 0; e < daily_pairs; ++e)
                {
                    const std::uint32_t obs = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                    const std::uint32_t tgt = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                    if (obs == tgt || !actors.alive[obs] || !actors.alive[tgt]) continue;

                    const std::int32_t lot_dist = manhattan_lot_distance(obs, tgt);
                    // Mortal player only witnesses encounters within their physical perception_radius_lots!
                    if (obs == player.player_slot &&
                        watermark.current_mode == AgencyMode::LegalMortal &&
                        lot_dist > player.perception_radius_lots)
                    {
                        continue;
                    }

                    const float eff_dist = std::min(25.0f, static_cast<float>(lot_dist) * 0.35f);
                    run_encounter_between(obs, tgt, eff_dist, rng.range_float(2.0f, 18.0f));

                    // High-acuity, paranoid, or greedy opportunistic peers snoop on co-located / co-worker ledgers!
                    const bool same_workplace = (actors.employer_slot[obs] != kInvalidSlot &&
                                                 actors.employer_slot[obs] == actors.employer_slot[tgt]);
                    if ((lot_dist <= 16 || same_workplace) &&
                        (actors.trait_acuity[obs] + actors.trait_greed[obs] > 1.05f ||
                         actors.trait_acuity[obs] + actors.trait_paranoia[obs] > 1.10f) &&
                        rng.next_float() < 0.24f)
                    {
                        attempt_forensic_audit(obs, tgt);
                    }

                    // If observer holds actionable secret on target (and observer is an autonomous NPC), run leverage utility!
                    if (obs != player.player_slot)
                    {
                        evaluate_and_act_on_leverage(obs, tgt, FactKind::TrueIdentitySlot);
                        evaluate_and_act_on_leverage(obs, tgt, FactKind::TrueMeasuredCashCents);
                        evaluate_and_act_on_leverage(obs, tgt, FactKind::BiologicalSexFact);
                    }
                }

                // Mortal In-World Player naturally observes 1 physically co-located neighbor within perception_radius_lots!
                if (player.alive && watermark.current_mode == AgencyMode::LegalMortal)
                {
                    for (int tries = 0; tries < 8; ++tries)
                    {
                        const std::uint32_t candidate = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                        if (candidate != player.player_slot && can_mortal_player_observe_directly(candidate))
                        {
                            player_inspect_character(candidate);
                            break;
                        }
                    }
                }
            }

            // Quarterly bank compliance patrols (every 30 days, banks inspect borrowers walking near the banking district)
            if (day_of_year % 30 == 0 && !bank_slots.empty() && n_ind > 0)
            {
                for (std::uint32_t b_slot : bank_slots)
                {
                    for (int k = 0; k < 2; ++k)
                    {
                        const std::uint32_t suspect = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                        if (!actors.alive[suspect]) continue;
                        if (manhattan_lot_distance(b_slot, suspect) <= 22)
                        {
                            run_encounter_between(b_slot, suspect, rng.range_float(1.5f, 7.0f), 8.0f);
                            attempt_forensic_audit(b_slot, suspect);
                            evaluate_and_act_on_leverage(b_slot, suspect, FactKind::TrueIdentitySlot);
                            evaluate_and_act_on_leverage(b_slot, suspect, FactKind::TrueMeasuredCashCents);
                        }
                    }
                }
            }

            // 4. Annual Aging, Courtship, Jurisdiction-Checked Marriage & Dynastic Reproduction!
            if (current_date.get_month() == 6 && current_date.get_day() == 1)
            {
                for (std::uint32_t c_slot : individual_slots)
                {
                    if (actors.alive[c_slot]) actors.age_years[c_slot] += 1;
                }

                // Courtship attempts among unmarried adults based on AttractionProfile + Reputation
                for (int m_try = 0; m_try < 18 && n_ind >= 2; ++m_try)
                {
                    const std::uint32_t a = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                    const std::uint32_t b = individual_slots[static_cast<std::size_t>(rng.range_int(0, n_ind - 1))];
                    if (!can_legally_marry(a, b)) continue;

                    const float attr_ab = actors.attraction_profiles[a].attraction_toward(actors.public_presented_sex[b]);
                    const float attr_ba = actors.attraction_profiles[b].attraction_toward(actors.public_presented_sex[a]);
                    const float match_p = attr_ab * attr_ba *
                        (0.5f + 0.5f * std::min(actors.public_reputation[a], actors.public_reputation[b]));

                    if (match_p > 0.38f && rng.next_float() < 0.45f)
                    {
                        actors.spouse_slot[a] = b;
                        actors.spouse_slot[b] = a;
                        set_familiarity(a, b, 0.99f);
                        set_familiarity(b, a, 0.99f);
                        ++total_marriages_formed;

                        // Intimate partner learns spouse's factual biological sex & post-op status!
                        const std::int64_t now_hunix = current_date.to_hunix_seconds();
                        for (auto [obs, sp] : { std::pair{a, b}, std::pair{b, a} })
                        {
                            const bool sex_mismatch = (actors.factual_biological_sex[sp] != actors.public_presented_sex[sp]);
                            vault.upsert_belief(EpistemicBeliefRecord{
                                .observer_slot       = obs,
                                .subject_slot        = sp,
                                .subject_persona_id  = actors.public_persona_ids[sp],
                                .fact_kind           = FactKind::BiologicalSexFact,
                                .source_kind         = SourceKind::IntimatePartnerDiscovery,
                                .documented_proof    = 0u,
                                .actionable_leverage = static_cast<std::uint8_t>(sex_mismatch ? 1u : 0u),
                                .confidence          = 1.0f,
                                .claimed_value       = static_cast<std::int64_t>(actors.factual_biological_sex[sp]),
                                .hunix_timestamp_sec = now_hunix
                            });
                            if (actors.factual_post_op_transition[sp])
                            {
                                vault.upsert_belief(EpistemicBeliefRecord{
                                    .observer_slot       = obs,
                                    .subject_slot        = sp,
                                    .subject_persona_id  = actors.public_persona_ids[sp],
                                    .fact_kind           = FactKind::PostOpTransitionFact,
                                    .source_kind         = SourceKind::IntimatePartnerDiscovery,
                                    .documented_proof    = 0u,
                                    .actionable_leverage = static_cast<std::uint8_t>(!actors.public_known_post_op[sp] ? 1u : 0u),
                                    .confidence          = 1.0f,
                                    .claimed_value       = 1LL,
                                    .hunix_timestamp_sec = now_hunix
                                });
                            }
                        }

                        if (actors.is_in_disguise[a] || actors.is_in_disguise[b] ||
                            actors.public_presented_sex[a] != actors.factual_biological_sex[a] ||
                            actors.public_presented_sex[b] != actors.factual_biological_sex[b])
                        {
                            record_chronicle(
                                EmergentDramaKind::MarriageFormed,
                                a, b, 0LL, match_p,
                                "Wedding celebrated at Port Aurelia Parish between " +
                                    actors.public_display_names[a] + " and " + actors.public_display_names[b] + "!",
                                "[GODSEYE] Secret-laden union! A(Bio=" + std::string(sex_to_cstr(actors.factual_biological_sex[a])) +
                                    ",Disg=" + std::to_string(actors.is_in_disguise[a]) + ") + B(Bio=" +
                                    std::string(sex_to_cstr(actors.factual_biological_sex[b])) +
                                    ",Disg=" + std::to_string(actors.is_in_disguise[b]) + ").");
                        }
                    }
                }

                // Married reproduction check (strictly enforces Male + Female, both !post_op & fertility > 0)
                for (std::uint32_t a : individual_slots)
                {
                    const std::uint32_t b = actors.spouse_slot[a];
                    if (b == kInvalidSlot || a > b) continue;
                    if (!can_biologically_reproduce(a, b)) continue;
                    if (actors.age_years[a] > 47 && actors.factual_biological_sex[a] == BiologicalSex::Female) continue;
                    if (actors.age_years[b] > 47 && actors.factual_biological_sex[b] == BiologicalSex::Female) continue;

                    const float conception_p = 0.30f * get_effective_fertility(a) * get_effective_fertility(b);
                    if (rng.next_float() < conception_p)
                    {
                        const std::uint32_t father = (actors.factual_biological_sex[a] == BiologicalSex::Male) ? a : b;
                        const std::uint32_t mother = (father == a) ? b : a;
                        const BiologicalSex child_sex = (rng.next_float() < 0.5f) ? BiologicalSex::Male : BiologicalSex::Female;
                        const std::string child_name  = "Child-of-" + actors.public_display_names[father].substr(0,
                            actors.public_display_names[father].find(' ')) + "-" + std::to_string(actors.size());

                        // Spawn newborn with 0 genesis cash, then gift $100.00 baby trust from parents via double-entry!
                        const std::uint32_t child_slot = spawn_actor(
                            SocialActorKind::Individual,
                            child_name,
                            child_sex,
                            0,
                            rng.range_float(0.55f, 0.98f),
                            0LL,
                            actors.region_ids[mother],
                            actors.city_tile_ids[mother],
                            actors.parcel_lot_x[mother],
                            actors.parcel_lot_y[mother]);

                        actors.factual_face_codes[child_slot] = FaceCode::inherit_from_parents(
                            actors.factual_face_codes[father], actors.factual_face_codes[mother], rng);
                        actors.biological_father_slot[child_slot] = father;
                        actors.biological_mother_slot[child_slot] = mother;
                        transfer_cents_double_entry(father, child_slot, 10000LL, LedgerTxCategory::EstateInheritance, true);
                        ++total_children_born;

                        if (total_children_born <= 4 || actors.is_in_disguise[father] || actors.is_in_disguise[mother])
                        {
                            record_chronicle(
                                EmergentDramaKind::DynastyChildBorn,
                                father, child_slot, 10000LL,
                                face_similarity(actors.factual_face_codes[father], actors.factual_face_codes[child_slot]),
                                "Heir '" + child_name + "' born to " + actors.public_display_names[father] +
                                    " & " + actors.public_display_names[mother] + "!",
                                "[GODSEYE] Inherited FaceCode=" + actors.factual_face_codes[child_slot].encode() +
                                    " (FatherSim=" + format_f2(face_similarity(
                                        actors.factual_face_codes[father], actors.factual_face_codes[child_slot])) + ").");
                        }
                    }
                }
            }

            current_date.advance_days(1);
        }

        // Helper for Familiarity Matrix
        static constexpr std::uint64_t pack_pair(std::uint32_t a, std::uint32_t b) noexcept
        {
            return (static_cast<std::uint64_t>(a) << 32) | static_cast<std::uint64_t>(b);
        }

        void set_familiarity(std::uint32_t observer, std::uint32_t subject, float fam)
        {
            familiarity_matrix_[pack_pair(observer, subject)] = std::clamp(fam, 0.0f, 1.0f);
        }

        [[nodiscard]] float get_familiarity(std::uint32_t observer, std::uint32_t subject) const noexcept
        {
            auto it = familiarity_matrix_.find(pack_pair(observer, subject));
            return (it != familiarity_matrix_.end()) ? it->second : 0.0f;
        }

        [[nodiscard]] std::size_t base_soa_bytes() const noexcept
        {
            // Exact contiguous footprint of flat SoA vectors per actor (~232 bytes/actor)
            return actors.size() * (
                sizeof(std::uint32_t) * 11 +
                sizeof(std::uint64_t) * 1 +
                sizeof(std::int64_t)  * 3 +
                sizeof(std::int32_t)  * 4 +
                sizeof(float)         * 8 +
                sizeof(FaceCode)      * 1 +
                sizeof(AppearanceCode)* 2 +
                sizeof(AttractionProfile) +
                64);
        }

    private:
        std::unordered_map<std::uint64_t, float>          familiarity_matrix_;
        std::unordered_map<std::uint64_t, SuspicionEntry> suspicions_;

        [[nodiscard]] bool can_legally_marry_ignoring_current_union(std::uint32_t a, std::uint32_t b) const noexcept
        {
            if (law.allow_same_sex_marriage) return true;
            return effective_sex_for_marriage_law(a) != effective_sex_for_marriage_law(b);
        }

        [[nodiscard]] TieredCharacterView build_factual_view_internal(
            std::uint32_t subject_slot,
            bool badge_godseye) const
        {
            TieredCharacterView v{};
            v.queried_tier            = EpistemicTier::Factual_GODSEYE;
            v.slot_id                 = subject_slot;
            v.perceived_persona_id    = actors.public_persona_ids[subject_slot];
            v.display_name            = actors.public_display_names[subject_slot];
            v.true_name_if_known      = actors.factual_birth_names[subject_slot];
            v.perceived_sex           = actors.factual_biological_sex[subject_slot];
            v.perceived_post_op       = (actors.factual_post_op_transition[subject_slot] != 0u);
            v.perceived_fertility     = get_effective_fertility(subject_slot);
            v.face_code               = actors.factual_face_codes[subject_slot];
            v.appearance_code         = actors.public_appearance_codes[subject_slot];
            v.perceived_cash_cents    = actors.factual_cash_cents[subject_slot];
            v.perceived_debt_cents    = compute_debt_for_tier(subject_slot, EpistemicTier::Factual_GODSEYE, true);
            v.perceived_net_worth_cents = v.perceived_cash_cents - v.perceived_debt_cents;
            v.public_credit_rating_bp = actors.public_credit_rating_bp[subject_slot];
            v.public_reputation       = actors.public_reputation[subject_slot];
            v.known_disguise_active   = (actors.is_in_disguise[subject_slot] != 0u);
            v.known_prior_persona_id  = actors.prior_persona_id[subject_slot];
            v.known_ledger_gap_cents  = actors.reported_cash_cents[subject_slot] - actors.factual_cash_cents[subject_slot];
            v.known_ledger_falsified  = (v.known_ledger_gap_cents != 0);
            v.has_godseye_badge       = badge_godseye;
            return v;
        }

        static inline std::string format_f2(float x)
        {
            char b[24]{};
            std::snprintf(b, sizeof(b), "%.2f", static_cast<double>(x));
            return std::string(b);
        }

        void record_chronicle(
            EmergentDramaKind kind,
            std::uint32_t actor_slot,
            std::uint32_t target_slot,
            std::int64_t money_cents,
            float prob,
            std::string public_headline,
            std::string godseye_note)
        {
            chronicle.push_back(ChronicleEvent{
                .hunix_sec            = current_date.to_hunix_seconds(),
                .holocene_date_str    = current_date.format_holocene('/'),
                .kind                 = kind,
                .actor_slot           = actor_slot,
                .target_slot          = target_slot,
                .money_involved_cents = money_cents,
                .probability_or_sim   = prob,
                .public_headline      = std::move(public_headline),
                .godseye_truth_note   = std::move(godseye_note)
            });
        }
    };

} // namespace capitalist::epistemic
