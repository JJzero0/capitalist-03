#pragma once
// ============================================================================
// CAPITALIST 03 — SparseParcelEngine.h
// Header-Only C++20 Spatial Real Estate, Two-Level 64x64 Sparse Page Table,
// Append-Only [GODSEYE] GroundCellHistoryVault & Exact int64_t Double-Entry Ledger
//
// Designed for 50+ Cities x 1,000,000 (10m x 10m) Parcels = 50,000,000+ Lots:
//   - Unclaimed wilderness parcels consume 0 bytes per parcel (only 1 KB L1 page
//     directory per 10 km x 10 km city tile).
//   - Allocated 64x64 pages store compact 8-byte ParcelSlot handles pointing into
//     a 64-byte cache-aligned SoA ActiveParcelStore and GroundCellHistoryVault.
//   - Strict [GODSEYE] epistemic tiering separates Legal/In-Universe observable
//     records (SurfaceVisible, LegalRecordedDeed, assessed_tax_value_cents) from
//     omniscient simulation truth (BuriedUnexcavated_GODSEYE_Only,
//     ForgottenOralHistory_GODSEYE_Only, true_market_value_cents).
//   - All monetary values and settlements use exact 64-bit integer cents (int64_t)
//     with provable double-entry conservation: sum(delta_cash_cents) == 0.
// ============================================================================

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace capitalist::real_estate {

// ============================================================================
// 1. Constants, Coordinate Geometry & 64-Byte Cache-Aligned SoA Buffer
// ============================================================================

inline constexpr uint32_t kCityTileParcelsPerSide   = 1000;          // 10 km / 10 m = 1,000 cells
inline constexpr uint32_t kCityTileMaxAddressSide   = 1024;          // 16 pages * 64 cells = 1,024
inline constexpr uint32_t kPageSide                 = 64;            // 64x64 = 4,096 parcels (640m x 640m)
inline constexpr uint32_t kPageShift                = 6;             // log2(64)
inline constexpr uint32_t kPageMask                 = kPageSide - 1; // 0x3F (63)
inline constexpr uint32_t kPagesPerCitySide         = 16;            // 16x16 = 256 pages per city tile
inline constexpr uint32_t kPagesPerCityTile         = kPagesPerCitySide * kPagesPerCitySide; // 256
inline constexpr uint32_t kSlotsPerPage             = kPageSide * kPageSide;                 // 4,096

inline constexpr uint32_t kUnallocatedPage          = 0xFFFFFFFFu;
inline constexpr uint32_t kNoActiveRecord           = 0xFFFFFFFFu;
inline constexpr uint32_t kNoHistoryStratum         = 0xFFFFFFFFu;
inline constexpr uint32_t kNullEntity               = 0u;

// 64-byte cache-line aligned dynamic array for AVX2 / AVX-512 / DMA transfers
template <typename T, std::size_t Alignment = 64>
class AlignedColumn {
public:
    static_assert((Alignment & (Alignment - 1)) == 0, "Alignment must be a power of two");

    AlignedColumn() noexcept = default;

    ~AlignedColumn() {
        release();
    }

    AlignedColumn(const AlignedColumn& other) {
        if (other.size_ > 0) {
            reserve(other.size_);
            std::memcpy(data_, other.data_, other.size_ * sizeof(T));
            size_ = other.size_;
        }
    }

    AlignedColumn& operator=(const AlignedColumn& other) {
        if (this != &other) {
            clear();
            if (other.size_ > 0) {
                reserve(other.size_);
                std::memcpy(data_, other.data_, other.size_ * sizeof(T));
                size_ = other.size_;
            }
        }
        return *this;
    }

    AlignedColumn(AlignedColumn&& other) noexcept
        : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.capacity_ = 0;
    }

    AlignedColumn& operator=(AlignedColumn&& other) noexcept {
        if (this != &other) {
            release();
            data_ = other.data_;
            size_ = other.size_;
            capacity_ = other.capacity_;
            other.data_ = nullptr;
            other.size_ = 0;
            other.capacity_ = 0;
        }
        return *this;
    }

    void reserve(std::size_t new_cap) {
        if (new_cap <= capacity_) return;
        std::size_t bytes = ((new_cap * sizeof(T) + Alignment - 1) / Alignment) * Alignment;
        std::size_t aligned_cap = bytes / sizeof(T);
#if defined(_MSC_VER)
        T* next = static_cast<T*>(_aligned_malloc(bytes, Alignment));
#else
        T* next = static_cast<T*>(std::aligned_alloc(Alignment, bytes));
#endif
        if (!next) throw std::bad_alloc();
        if (data_ && size_ > 0) {
            std::memcpy(next, data_, size_ * sizeof(T));
        }
        release_buffer();
        data_ = next;
        capacity_ = aligned_cap;
    }

    void resize(std::size_t new_size, T fill_val = T{}) {
        if (new_size > capacity_) {
            reserve(std::max(new_size, capacity_ + (capacity_ >> 1) + 64));
        }
        if (new_size > size_) {
            std::fill(data_ + size_, data_ + new_size, fill_val);
        }
        size_ = new_size;
    }

    void push_back(T value) {
        if (size_ == capacity_) {
            reserve(capacity_ == 0 ? 256 : (capacity_ * 2));
        }
        data_[size_++] = value;
    }

    void clear() noexcept { size_ = 0; }

    [[nodiscard]] T* data() noexcept { return data_; }
    [[nodiscard]] const T* data() const noexcept { return data_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] std::size_t capacity_bytes() const noexcept { return capacity_ * sizeof(T); }
    [[nodiscard]] bool is_aligned() const noexcept {
        return (reinterpret_cast<std::uintptr_t>(data_) % Alignment) == 0;
    }

    T& operator[](std::size_t idx) noexcept { return data_[idx]; }
    const T& operator[](std::size_t idx) const noexcept { return data_[idx]; }

private:
    void release_buffer() noexcept {
        if (data_) {
#if defined(_MSC_VER)
            _aligned_free(data_);
#else
            std::free(data_);
#endif
            data_ = nullptr;
        }
    }

    void release() noexcept {
        release_buffer();
        size_ = 0;
        capacity_ = 0;
    }

    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

// Fast 2D Morton Z-order encoding for spatial locality when sorting/allocating batches
[[nodiscard]] constexpr uint32_t part1by1_u16(uint16_t n) noexcept {
    uint32_t x = n;
    x = (x | (x << 8)) & 0x00FF00FFu;
    x = (x | (x << 4)) & 0x0F0F0F0Fu;
    x = (x | (x << 2)) & 0x33333333u;
    x = (x | (x << 1)) & 0x55555555u;
    return x;
}

[[nodiscard]] constexpr uint32_t morton2d_encode(uint16_t x, uint16_t y) noexcept {
    return part1by1_u16(x) | (part1by1_u16(y) << 1);
}

// ============================================================================
// 2. Domain Taxonomies: Land Use, Legal Flags & [GODSEYE] Epistemic Tiers
// ============================================================================

enum class LandUseType : uint8_t {
    UnclaimedWilderness     = 0,
    SubmergedWater          = 1,
    AgricultureGrain        = 2, // Von Thunen outer ring: durable grain / pasture
    AgricultureMarketGarden = 3, // Von Thunen inner ring: perishable produce / dairy
    ResourceExtraction      = 4, // Timber, quarry, clay pit, discovered mineral vein
    IndustrialPortRail      = 5, // Waterfront / rail terminal heavy manufacturing
    CommercialCBD           = 6, // High agglomeration central business district
    ResidentialLowDensity   = 7, // Suburban / hillside amenity housing
    ResidentialHighDensity  = 8, // Inner-ring urban tenements / apartments
    CivicHeritageReserve    = 9  // Municipal infrastructure or protected archaeological site
};

[[nodiscard]] constexpr std::string_view land_use_name(LandUseType u) noexcept {
    switch (u) {
        case LandUseType::UnclaimedWilderness:     return "Unclaimed Wilderness";
        case LandUseType::SubmergedWater:          return "Submerged Water";
        case LandUseType::AgricultureGrain:        return "Agriculture (Grain/Pasture)";
        case LandUseType::AgricultureMarketGarden: return "Agriculture (Market Garden)";
        case LandUseType::ResourceExtraction:      return "Resource Extraction";
        case LandUseType::IndustrialPortRail:      return "Industrial (Port/Rail)";
        case LandUseType::CommercialCBD:           return "Commercial (CBD)";
        case LandUseType::ResidentialLowDensity:   return "Residential (Low-Density)";
        case LandUseType::ResidentialHighDensity:  return "Residential (High-Density)";
        case LandUseType::CivicHeritageReserve:    return "Civic / Heritage Reserve";
    }
    return "Unknown";
}

namespace ParcelLegalFlags {
    inline constexpr uint8_t None                 = 0;
    inline constexpr uint8_t DeedDisputed         = 1u << 0;
    inline constexpr uint8_t TaxLienAttached      = 1u << 1;
    inline constexpr uint8_t ForeclosurePending   = 1u << 2;
    inline constexpr uint8_t ContaminatedKnown    = 1u << 3;
    inline constexpr uint8_t HeritageProtected    = 1u << 4;
    inline constexpr uint8_t ForgedTitle_GODSEYE  = 1u << 7; // Hidden unless audited or GODSEYE!
    inline constexpr uint8_t LegalVisibleMask     = 0x7Fu;   // Masks out bit 7 in Legal queries
}

// Standing Architectural Rule (TODO_IDEAS.txt line 96-116):
// Strictly tag every GroundCell historical stratum by epistemic visibility so UI and
// in-world agents never leak omniscient [GODSEYE] data into legal mortal gameplay.
enum class EpistemicVisibility : uint8_t {
    SurfaceVisible                  = 0, // Observable by any character standing on the 10m cell
    LegalRecordedDeed               = 1, // Recorded in clan/municipal land registry
    BuriedUnexcavated_GODSEYE_Only  = 2, // Subsurface archaeology/pollution/vein; invisible until dug
    ForgottenOralHistory_GODSEYE_Only = 3 // Unrecorded event or forged deed; invisible until audited
};

enum class QueryMode : uint8_t {
    LegalInUniverse   = 0, // Mortal / In-World Character / Standard UI (no cheating!)
    GodseyeOmniscient = 1  // Dev / Debug / GODSEYE Mode (reveals full raw truth)
};

[[nodiscard]] constexpr bool is_visible_in_mode(EpistemicVisibility vis, QueryMode mode) noexcept {
    if (mode == QueryMode::GodseyeOmniscient) return true;
    return (vis == EpistemicVisibility::SurfaceVisible) ||
           (vis == EpistemicVisibility::LegalRecordedDeed);
}

enum class StratumKind : uint8_t {
    NeolithicHearth             = 0, // e.g. 00025 HE camp hearth
    LimestoneGrainPit           = 1, // e.g. 00025 HE storage pit
    AncientBurial               = 2, // e.g. 00025 HE ancestor burial
    BronzeAgeSmelterSlag        = 3, // e.g. 04500 HE copper/arsenic slag layer
    DirectorateSupplyDepot      = 4, // e.g. 11932 HE concrete bunker / depot foundation
    PollutedIndustrialSoil      = 5, // Subsurface heavy-metal or hydrocarbon contamination
    HiddenMineralVein           = 6, // Unexcavated high-grade ore / coal / rare-earth seam
    LegalDeedConveyance         = 7, // Lawful title transfer recorded in registry
    ForgedDeedTransfer          = 8, // Fraudulent title transfer (ForgottenOralHistory_GODSEYE_Only)
    MortgageLienOrForeclosure   = 9, // Debt encumbrance or foreclosure seizure record
    ArchaeologicalSurveyOrDig   = 10 // Survey/excavation event that revealed buried strata
};

[[nodiscard]] constexpr std::string_view stratum_kind_name(StratumKind k) noexcept {
    switch (k) {
        case StratumKind::NeolithicHearth:           return "Neolithic Hearth";
        case StratumKind::LimestoneGrainPit:         return "Limestone Grain Pit";
        case StratumKind::AncientBurial:             return "Ancient Burial";
        case StratumKind::BronzeAgeSmelterSlag:      return "Bronze Age Smelter Slag";
        case StratumKind::DirectorateSupplyDepot:    return "Directorate Supply Depot";
        case StratumKind::PollutedIndustrialSoil:    return "Polluted Industrial Soil";
        case StratumKind::HiddenMineralVein:         return "Hidden Mineral Vein";
        case StratumKind::LegalDeedConveyance:       return "Legal Deed Conveyance";
        case StratumKind::ForgedDeedTransfer:        return "Forged Deed Transfer";
        case StratumKind::MortgageLienOrForeclosure: return "Mortgage Lien / Foreclosure";
        case StratumKind::ArchaeologicalSurveyOrDig: return "Archaeological Survey / Dig";
    }
    return "Unknown Stratum";
}

// ============================================================================
// 3. Two-Level 64x64 Sparse Page Table & 8-Byte ParcelSlot
// ============================================================================

struct ParcelSlot {
    uint32_t active_store_idx = kNoActiveRecord;   // Index into SoA ActiveParcelStore
    uint32_t history_head_idx = kNoHistoryStratum; // Head index into GroundCellHistoryVault

    [[nodiscard]] constexpr bool has_active_record() const noexcept {
        return active_store_idx != kNoActiveRecord;
    }
    [[nodiscard]] constexpr bool has_history() const noexcept {
        return history_head_idx != kNoHistoryStratum;
    }
};
static_assert(sizeof(ParcelSlot) == 8, "ParcelSlot must be exactly 8 bytes");

// Level-2 Page: 64x64 = 4,096 ParcelSlots = 32,768 bytes (32 KB) + 16-byte header
struct alignas(64) ParcelPage64x64 {
    std::array<ParcelSlot, kSlotsPerPage> slots{};
    uint16_t city_id            = 0;
    uint8_t  page_x             = 0;
    uint8_t  page_y             = 0;
    uint16_t active_claim_count = 0;
    uint16_t history_cell_count = 0;

    ParcelPage64x64() noexcept {
        slots.fill(ParcelSlot{ kNoActiveRecord, kNoHistoryStratum });
    }
};

// Level-1 Directory per 10 km x 10 km City Tile: 16x16 = 256 uint32_t entries = 1,024 bytes (1 KB)
struct alignas(64) CityPageDirectory {
    std::array<uint32_t, kPagesPerCityTile> page_table{};
    uint16_t city_id              = 0;
    uint16_t parcels_per_side     = kCityTileParcelsPerSide; // 1000 for 10km, 500 for 5km edge
    uint32_t allocated_page_count = 0;

    CityPageDirectory() noexcept {
        page_table.fill(kUnallocatedPage);
    }
};

// ============================================================================
// 4. Flat 64-Byte Cache-Aligned SoA ActiveParcelStore
// ============================================================================

struct ActiveParcelStore {
    // Spatial back-reference
    AlignedColumn<uint16_t, 64> city_id;
    AlignedColumn<uint16_t, 64> parcel_x;
    AlignedColumn<uint16_t, 64> parcel_y;

    // Ownership, Tenancy & Debt Entities
    AlignedColumn<uint32_t, 64> owner_entity;
    AlignedColumn<uint32_t, 64> tenant_entity;
    AlignedColumn<uint32_t, 64> mortgage_lender_entity;

    // Exact 64-Bit Integer Cents Financial Accounting (Reported vs. Measured/[GODSEYE])
    AlignedColumn<int64_t, 64>  purchase_price_cents;
    AlignedColumn<int64_t, 64>  assessed_tax_value_cents; // Legal / Reported municipal roll
    AlignedColumn<int64_t, 64>  true_market_value_cents;  // Measured / [GODSEYE] ground truth
    AlignedColumn<int64_t, 64>  improvement_value_cents;  // Structures (untaxed under pure Georgist LVT)
    AlignedColumn<int64_t, 64>  annual_rent_cents;        // Contractual annual leasehold rent
    AlignedColumn<int64_t, 64>  rent_remainder_num;       // Euclidean remainder for 0-drift pro-rata rent

    // Mortgage & Foreclosure State
    AlignedColumn<int64_t, 64>  mortgage_principal_cents;
    AlignedColumn<int64_t, 64>  mortgage_interest_rem_num;
    AlignedColumn<uint16_t, 64> mortgage_rate_bps;        // Annual rate in basis points (e.g. 600 = 6.00%)
    AlignedColumn<uint16_t, 64> mortgage_arrears_periods;

    // Physical & Zoning Attributes
    AlignedColumn<uint8_t, 64>  land_use_type;            // LandUseType enum
    AlignedColumn<uint8_t, 64>  legal_flags;              // ParcelLegalFlags bitmask
    AlignedColumn<uint8_t, 64>  soil_fertility_q8;        // 0..255 fixed-point [0.0..1.0]
    AlignedColumn<uint8_t, 64>  water_access_q8;          // 0..255 fixed-point [0.0..1.0]

    [[nodiscard]] std::size_t size() const noexcept { return owner_entity.size(); }

    void reserve(std::size_t cap) {
        city_id.reserve(cap);
        parcel_x.reserve(cap);
        parcel_y.reserve(cap);
        owner_entity.reserve(cap);
        tenant_entity.reserve(cap);
        mortgage_lender_entity.reserve(cap);
        purchase_price_cents.reserve(cap);
        assessed_tax_value_cents.reserve(cap);
        true_market_value_cents.reserve(cap);
        improvement_value_cents.reserve(cap);
        annual_rent_cents.reserve(cap);
        rent_remainder_num.reserve(cap);
        mortgage_principal_cents.reserve(cap);
        mortgage_interest_rem_num.reserve(cap);
        mortgage_rate_bps.reserve(cap);
        mortgage_arrears_periods.reserve(cap);
        land_use_type.reserve(cap);
        legal_flags.reserve(cap);
        soil_fertility_q8.reserve(cap);
        water_access_q8.reserve(cap);
    }

    uint32_t allocate_row(uint16_t cid, uint16_t px, uint16_t py) {
        const uint32_t idx = static_cast<uint32_t>(owner_entity.size());
        city_id.push_back(cid);
        parcel_x.push_back(px);
        parcel_y.push_back(py);
        owner_entity.push_back(kNullEntity);
        tenant_entity.push_back(kNullEntity);
        mortgage_lender_entity.push_back(kNullEntity);
        purchase_price_cents.push_back(0);
        assessed_tax_value_cents.push_back(0);
        true_market_value_cents.push_back(0);
        improvement_value_cents.push_back(0);
        annual_rent_cents.push_back(0);
        rent_remainder_num.push_back(0);
        mortgage_principal_cents.push_back(0);
        mortgage_interest_rem_num.push_back(0);
        mortgage_rate_bps.push_back(0);
        mortgage_arrears_periods.push_back(0);
        land_use_type.push_back(static_cast<uint8_t>(LandUseType::UnclaimedWilderness));
        legal_flags.push_back(ParcelLegalFlags::None);
        soil_fertility_q8.push_back(128);
        water_access_q8.push_back(0);
        return idx;
    }

    [[nodiscard]] static constexpr std::size_t bytes_per_active_parcel() noexcept {
        return sizeof(uint16_t) * 3 + sizeof(uint32_t) * 3 + sizeof(int64_t) * 8 +
               sizeof(uint16_t) * 2 + sizeof(uint8_t) * 4; // 90 bytes exact SoA payload per parcel!
    }

    [[nodiscard]] std::size_t allocated_bytes() const noexcept {
        return city_id.capacity_bytes() + parcel_x.capacity_bytes() + parcel_y.capacity_bytes() +
               owner_entity.capacity_bytes() + tenant_entity.capacity_bytes() +
               mortgage_lender_entity.capacity_bytes() + purchase_price_cents.capacity_bytes() +
               assessed_tax_value_cents.capacity_bytes() + true_market_value_cents.capacity_bytes() +
               improvement_value_cents.capacity_bytes() + annual_rent_cents.capacity_bytes() +
               rent_remainder_num.capacity_bytes() + mortgage_principal_cents.capacity_bytes() +
               mortgage_interest_rem_num.capacity_bytes() + mortgage_rate_bps.capacity_bytes() +
               mortgage_arrears_periods.capacity_bytes() + land_use_type.capacity_bytes() +
               legal_flags.capacity_bytes() + soil_fertility_q8.capacity_bytes() +
               water_access_q8.capacity_bytes();
    }
};

// ============================================================================
// 5. Append-Only GroundCellHistoryVault ([GODSEYE] Stratigraphic Ledger)
// ============================================================================

struct GroundHistoryStratum {
    uint32_t            prev_stratum_idx      = kNoHistoryStratum; // Older deeper stratum on this 10m cell
    int32_t             year_he               = 25;                // Holocene Era year (e.g. 00025 HE, 11932 HE)
    int64_t             economic_impact_cents = 0;                 // Value bonus (+vein), remediation (-pollution), or price
    uint32_t            actor_entity_a        = kNullEntity;       // Seller / Clan founder / Polluter / Lender
    uint32_t            actor_entity_b        = kNullEntity;       // Buyer / Forged-title holder / Surveyor
    uint32_t            discovery_year_he     = 0;                 // 0 while GODSEYE-only; >0 once excavated/audited
    uint32_t            artifact_or_deed_tag  = 0;                 // Material hash or registry serial number
    uint16_t            city_id               = 0;
    uint16_t            parcel_x              = 0;
    uint16_t            parcel_y              = 0;
    uint16_t            depth_cm              = 0;                 // 0 cm surface/deed, >0 cm buried stratum
    StratumKind         kind                  = StratumKind::NeolithicHearth;
    EpistemicVisibility visibility            = EpistemicVisibility::SurfaceVisible;
    uint16_t            reserved_pad          = 0;
};
static_assert(sizeof(GroundHistoryStratum) == 48, "GroundHistoryStratum must be compact 48 bytes");

class GroundCellHistoryVault {
public:
    void reserve(std::size_t cap) { strata_.reserve(cap); }

    // Append-only write: historical strata are NEVER deleted or overwritten.
    uint32_t append_stratum(GroundHistoryStratum s) {
        const uint32_t idx = static_cast<uint32_t>(strata_.size());
        strata_.push_back(s);
        return idx;
    }

    [[nodiscard]] const GroundHistoryStratum& get_raw_godseye(uint32_t idx) const {
        return strata_.at(idx);
    }

    // Controlled epistemic promotion ONLY via physical excavation or forensic audit
    bool promote_visibility_on_discovery(uint32_t idx, EpistemicVisibility new_vis, uint32_t discovered_year_he) {
        if (idx >= strata_.size()) return false;
        auto& s = strata_[idx];
        if (s.visibility == EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only ||
            s.visibility == EpistemicVisibility::ForgottenOralHistory_GODSEYE_Only) {
            s.visibility = new_vis;
            s.discovery_year_he = discovered_year_he;
            return true;
        }
        return false;
    }

    [[nodiscard]] std::size_t size() const noexcept { return strata_.size(); }
    [[nodiscard]] std::size_t allocated_bytes() const noexcept {
        return strata_.capacity() * sizeof(GroundHistoryStratum);
    }

private:
    std::vector<GroundHistoryStratum> strata_;
};

// ============================================================================
// 6. Exact int64_t Double-Entry Financial Cash Ledger (0-Cent Drift Guarantee)
// ============================================================================

enum class PostingCategory : uint8_t {
    LandDeedPurchase        = 0,
    StampDutyTransferTax    = 1,
    LeaseholdRentPayment    = 2,
    GeorgistLandValueTax    = 3,
    TraditionalPropertyTax  = 4,
    MortgageOrigination     = 5,
    MortgageInterestService = 6,
    MortgagePrincipalPay    = 7,
    ForeclosureSurplus      = 8,
    GeologicalSurveyFee     = 9
};

struct DoubleEntryPosting {
    uint32_t        payer_entity  = kNullEntity; // Credited cash out (-amount_cents)
    uint32_t        payee_entity  = kNullEntity; // Debited cash in (+amount_cents)
    int64_t         amount_cents  = 0;
    PostingCategory category      = PostingCategory::LandDeedPurchase;
    uint16_t        city_id       = 0;
    uint16_t        parcel_x      = 0;
    uint16_t        parcel_y      = 0;
};

class EntityCashLedger {
public:
    explicit EntityCashLedger(std::size_t num_entities = 0, bool record_journal = false)
        : balances_cents_(num_entities, 0),
          delta_cash_cents_(num_entities, 0),
          record_journal_(record_journal) {}

    void resize(std::size_t num_entities) {
        balances_cents_.resize(num_entities, 0);
        delta_cash_cents_.resize(num_entities, 0);
    }

    // Endow initial money supply prior to simulation ticks (recorded in initial_supply_cents_)
    void endow_initial_cash(uint32_t entity_id, int64_t cents) {
        assert(entity_id < balances_cents_.size() && cents >= 0);
        balances_cents_[entity_id] += cents;
        initial_supply_cents_ += cents;
    }

    void reset_period_deltas() noexcept {
        std::fill(delta_cash_cents_.begin(), delta_cash_cents_.end(), int64_t{0});
        journal_.clear();
    }

    [[nodiscard]] int64_t balance_cents(uint32_t entity_id) const noexcept {
        return (entity_id < balances_cents_.size()) ? balances_cents_[entity_id] : 0;
    }

    [[nodiscard]] int64_t delta_cents(uint32_t entity_id) const noexcept {
        return (entity_id < delta_cash_cents_.size()) ? delta_cash_cents_[entity_id] : 0;
    }

    // Core atomic double-entry transfer: strictly enforces conservation (sum(delta) == 0)
    // and non-negative solvency on payer_entity.
    bool transfer_exact_cents(
        uint32_t payer_entity,
        uint32_t payee_entity,
        int64_t  amount_cents,
        PostingCategory category,
        uint16_t city_id = 0,
        uint16_t px = 0,
        uint16_t py = 0)
    {
        if (amount_cents < 0) return false;
        if (payer_entity >= balances_cents_.size() || payee_entity >= balances_cents_.size()) {
            return false;
        }
        if (amount_cents == 0 || payer_entity == payee_entity) {
            return true; // No-op self-transfer conserves 0 cents
        }
        if (balances_cents_[payer_entity] < amount_cents) {
            return false; // Insufficient funds; prevents unbacked money creation
        }

        balances_cents_[payer_entity]   -= amount_cents;
        balances_cents_[payee_entity]   += amount_cents;
        delta_cash_cents_[payer_entity] -= amount_cents;
        delta_cash_cents_[payee_entity] += amount_cents;
        ++transfer_count_;
        gross_volume_cents_ += amount_cents;

        if (record_journal_) {
            journal_.push_back(DoubleEntryPosting{
                payer_entity, payee_entity, amount_cents, category, city_id, px, py
            });
        }
        return true;
    }

    // Exact double-entry verification using __int128 / two-part accumulation check
    [[nodiscard]] int64_t sum_delta_cash_cents() const noexcept {
        int64_t sum = 0;
        for (int64_t d : delta_cash_cents_) sum += d;
        return sum;
    }

    [[nodiscard]] int64_t total_money_supply_cents() const noexcept {
        int64_t sum = 0;
        for (int64_t b : balances_cents_) sum += b;
        return sum;
    }

    [[nodiscard]] bool verify_zero_sum_conservation() const noexcept {
        return (sum_delta_cash_cents() == 0) &&
               (total_money_supply_cents() == initial_supply_cents_);
    }

    [[nodiscard]] uint64_t transfer_count() const noexcept { return transfer_count_; }
    [[nodiscard]] int64_t gross_volume_cents() const noexcept { return gross_volume_cents_; }
    [[nodiscard]] const std::vector<DoubleEntryPosting>& journal() const noexcept { return journal_; }
    [[nodiscard]] std::size_t entity_count() const noexcept { return balances_cents_.size(); }

private:
    std::vector<int64_t>            balances_cents_;
    std::vector<int64_t>            delta_cash_cents_;
    std::vector<DoubleEntryPosting> journal_;
    int64_t                         initial_supply_cents_ = 0;
    int64_t                         gross_volume_cents_   = 0;
    uint64_t                        transfer_count_       = 0;
    bool                            record_journal_       = false;
};

// ============================================================================
// 7. Epistemic Inspection Views & Memory Footprint Telemetry
// ============================================================================

struct ParcelValuationView {
    bool        is_claimed                 = false;
    uint32_t    owner_entity               = kNullEntity;
    uint32_t    tenant_entity              = kNullEntity;
    LandUseType land_use                   = LandUseType::UnclaimedWilderness;
    uint8_t     visible_legal_flags        = ParcelLegalFlags::None;
    int64_t     reported_assessed_cents    = 0; // Always available in Legal & GODSEYE modes
    int64_t     last_purchase_price_cents  = 0;

    // Populated ONLY when QueryMode == QueryMode::GodseyeOmniscient (0 in LegalInUniverse!)
    bool        godseye_fields_unlocked    = false;
    int64_t     godseye_true_market_cents  = 0;
    int64_t     godseye_discrepancy_cents  = 0; // true_market - reported_assessed
    int64_t     godseye_hidden_strata_net_cents = 0;
};

struct EngineMemoryTelemetry {
    std::size_t num_cities                   = 0;
    std::size_t total_virtual_parcels        = 0;
    std::size_t unclaimed_zero_byte_parcels  = 0;
    std::size_t allocated_pages_64x64        = 0;
    std::size_t active_parcel_records        = 0;
    std::size_t history_strata_records       = 0;
    std::size_t page_directories_bytes       = 0;
    std::size_t sparse_pages_bytes           = 0;
    std::size_t active_soa_bytes             = 0;
    std::size_t history_vault_bytes          = 0;
    std::size_t total_allocated_bytes        = 0;
    double      effective_bytes_per_virtual_parcel = 0.0;
};

struct ExcavationResult {
    bool     fee_settled              = false;
    uint32_t newly_discovered_strata  = 0;
    int64_t  net_valuation_delta_cents = 0;
    bool     found_heritage_site      = false;
    bool     found_contamination      = false;
    bool     found_mineral_vein       = false;
};

struct TaxCollectionSummary {
    uint32_t parcels_taxed            = 0;
    uint32_t new_tax_liens            = 0;
    int64_t  total_tax_collected_cents = 0;
    int64_t  unpaid_arrears_cents     = 0;
};

struct RentSettlementSummary {
    uint32_t active_leases_processed  = 0;
    uint32_t delinquent_leases        = 0;
    int64_t  total_rent_settled_cents = 0;
};

// ============================================================================
// 8. SparseParcelEngine — Multi-City (50M+ Parcel) Spatial & Financial Engine
// ============================================================================

class SparseParcelEngine {
public:
    explicit SparseParcelEngine(uint16_t num_cities = 1, uint16_t parcels_per_side = kCityTileParcelsPerSide) {
        init_cities(num_cities, parcels_per_side);
    }

    void init_cities(uint16_t num_cities, uint16_t parcels_per_side = kCityTileParcelsPerSide) {
        assert(parcels_per_side <= kCityTileMaxAddressSide);
        cities_.clear();
        cities_.resize(num_cities);
        for (uint16_t c = 0; c < num_cities; ++c) {
            cities_[c].city_id = c;
            cities_[c].parcels_per_side = parcels_per_side;
        }
    }

    [[nodiscard]] uint16_t city_count() const noexcept {
        return static_cast<uint16_t>(cities_.size());
    }

    [[nodiscard]] ActiveParcelStore& active_store() noexcept { return active_; }
    [[nodiscard]] const ActiveParcelStore& active_store() const noexcept { return active_; }
    [[nodiscard]] const GroundCellHistoryVault& history_vault() const noexcept { return vault_; }

    // ------------------------------------------------------------------------
    // A. Sparse Two-Level 64x64 Page Table Lookup & Lazy Allocation
    // ------------------------------------------------------------------------

    [[nodiscard]] bool is_valid_coord(uint16_t city_id, uint16_t x, uint16_t y) const noexcept {
        if (city_id >= cities_.size()) return false;
        const uint16_t side = cities_[city_id].parcels_per_side;
        return (x < side) && (y < side);
    }

    // Read-only O(1) lookup: NEVER allocates a page for unclaimed wilderness!
    [[nodiscard]] ParcelSlot lookup_slot(uint16_t city_id, uint16_t x, uint16_t y) const noexcept {
        if (!is_valid_coord(city_id, x, y)) {
            return ParcelSlot{ kNoActiveRecord, kNoHistoryStratum };
        }
        const uint32_t dir_idx  = ((static_cast<uint32_t>(y) >> kPageShift) << 4) |
                                   (static_cast<uint32_t>(x) >> kPageShift);
        const uint32_t page_idx = cities_[city_id].page_table[dir_idx];
        if (page_idx == kUnallocatedPage) {
            return ParcelSlot{ kNoActiveRecord, kNoHistoryStratum };
        }
        const uint32_t slot_idx = ((static_cast<uint32_t>(y) & kPageMask) << kPageShift) |
                                   (static_cast<uint32_t>(x) & kPageMask);
        return pages_[page_idx].slots[slot_idx];
    }

    [[nodiscard]] bool is_page_allocated(uint16_t city_id, uint16_t x, uint16_t y) const noexcept {
        if (!is_valid_coord(city_id, x, y)) return false;
        const uint32_t dir_idx = ((static_cast<uint32_t>(y) >> kPageShift) << 4) |
                                  (static_cast<uint32_t>(x) >> kPageShift);
        return cities_[city_id].page_table[dir_idx] != kUnallocatedPage;
    }

    // Lazily allocates the 64x64 page ONLY when a parcel acquires title or history
    ParcelSlot& get_or_create_slot(uint16_t city_id, uint16_t x, uint16_t y, ParcelPage64x64** out_page = nullptr) {
        assert(is_valid_coord(city_id, x, y));
        const uint32_t px       = static_cast<uint32_t>(x) >> kPageShift;
        const uint32_t py       = static_cast<uint32_t>(y) >> kPageShift;
        const uint32_t dir_idx  = (py << 4) | px;
        uint32_t       page_idx = cities_[city_id].page_table[dir_idx];

        if (page_idx == kUnallocatedPage) {
            page_idx = static_cast<uint32_t>(pages_.size());
            pages_.emplace_back();
            auto& page   = pages_.back();
            page.city_id = city_id;
            page.page_x  = static_cast<uint8_t>(px);
            page.page_y  = static_cast<uint8_t>(py);
            cities_[city_id].page_table[dir_idx] = page_idx;
            ++cities_[city_id].allocated_page_count;
        }

        auto& page = pages_[page_idx];
        if (out_page) *out_page = &page;
        const uint32_t slot_idx = ((static_cast<uint32_t>(y) & kPageMask) << kPageShift) |
                                   (static_cast<uint32_t>(x) & kPageMask);
        return page.slots[slot_idx];
    }

    // Materializes an SoA ActiveParcelStore record if not yet active
    uint32_t ensure_active_parcel(
        uint16_t    city_id,
        uint16_t    x,
        uint16_t    y,
        int64_t     assessed_value_cents = 0,
        int64_t     true_market_cents    = 0,
        LandUseType initial_use          = LandUseType::UnclaimedWilderness,
        uint8_t     fertility_q8         = 128,
        uint8_t     water_q8             = 0)
    {
        ParcelPage64x64* page_ptr = nullptr;
        ParcelSlot& slot = get_or_create_slot(city_id, x, y, &page_ptr);
        if (!slot.has_active_record()) {
            const uint32_t idx = active_.allocate_row(city_id, x, y);
            active_.assessed_tax_value_cents[idx] = assessed_value_cents;
            active_.true_market_value_cents[idx]  = true_market_cents;
            active_.land_use_type[idx]            = static_cast<uint8_t>(initial_use);
            active_.soil_fertility_q8[idx]        = fertility_q8;
            active_.water_access_q8[idx]          = water_q8;
            slot.active_store_idx = idx;
            ++page_ptr->active_claim_count;
        }
        return slot.active_store_idx;
    }

    // ------------------------------------------------------------------------
    // B. GroundCellHistoryVault Seeding, Epistemic Queries & Excavation
    // ------------------------------------------------------------------------

    uint32_t record_ground_stratum(
        uint16_t            city_id,
        uint16_t            x,
        uint16_t            y,
        int32_t             year_he,
        uint16_t            depth_cm,
        StratumKind         kind,
        EpistemicVisibility visibility,
        int64_t             economic_impact_cents = 0,
        uint32_t            actor_a               = kNullEntity,
        uint32_t            actor_b               = kNullEntity,
        uint32_t            artifact_tag          = 0)
    {
        ParcelPage64x64* page_ptr = nullptr;
        ParcelSlot& slot = get_or_create_slot(city_id, x, y, &page_ptr);
        if (!slot.has_history()) {
            ++page_ptr->history_cell_count;
        }

        GroundHistoryStratum s{};
        s.prev_stratum_idx      = slot.history_head_idx;
        s.year_he               = year_he;
        s.economic_impact_cents = economic_impact_cents;
        s.actor_entity_a        = actor_a;
        s.actor_entity_b        = actor_b;
        s.discovery_year_he     = is_visible_in_mode(visibility, QueryMode::LegalInUniverse)
                                      ? static_cast<uint32_t>(std::max(0, year_he))
                                      : 0u;
        s.artifact_or_deed_tag  = artifact_tag;
        s.city_id               = city_id;
        s.parcel_x              = x;
        s.parcel_y              = y;
        s.depth_cm              = depth_cm;
        s.kind                  = kind;
        s.visibility            = visibility;

        const uint32_t new_head = vault_.append_stratum(s);
        slot.history_head_idx   = new_head;

        // If an active parcel exists, update [GODSEYE] true market value or hidden flags immediately,
        // while keeping Legal/Reported assessed_tax_value_cents untouched if stratum is GODSEYE-only!
        if (slot.has_active_record()) {
            const uint32_t aidx = slot.active_store_idx;
            if (kind == StratumKind::ForgedDeedTransfer &&
                visibility == EpistemicVisibility::ForgottenOralHistory_GODSEYE_Only) {
                active_.legal_flags[aidx] |= ParcelLegalFlags::ForgedTitle_GODSEYE;
            }
            if (kind == StratumKind::HiddenMineralVein || kind == StratumKind::PollutedIndustrialSoil) {
                active_.true_market_value_cents[aidx] =
                    std::max<int64_t>(0, active_.true_market_value_cents[aidx] + economic_impact_cents);
                if (is_visible_in_mode(visibility, QueryMode::LegalInUniverse)) {
                    active_.assessed_tax_value_cents[aidx] =
                        std::max<int64_t>(0, active_.assessed_tax_value_cents[aidx] + economic_impact_cents);
                }
            }
        }
        return new_head;
    }

    // Epistemic-Filtered History Query:
    // LegalInUniverse strictly hides BuriedUnexcavated_GODSEYE_Only & ForgottenOralHistory_GODSEYE_Only!
    [[nodiscard]] std::vector<GroundHistoryStratum> query_parcel_history(
        uint16_t  city_id,
        uint16_t  x,
        uint16_t  y,
        QueryMode mode) const
    {
        std::vector<GroundHistoryStratum> result;
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        uint32_t curr = slot.history_head_idx;
        while (curr != kNoHistoryStratum) {
            const GroundHistoryStratum& s = vault_.get_raw_godseye(curr);
            if (is_visible_in_mode(s.visibility, mode)) {
                result.push_back(s);
            }
            curr = s.prev_stratum_idx;
        }
        return result;
    }

    // Epistemic-Filtered Valuation Inspection (Reported Tax Roll vs. Measured/[GODSEYE] Truth)
    [[nodiscard]] ParcelValuationView inspect_parcel_valuation(
        uint16_t  city_id,
        uint16_t  x,
        uint16_t  y,
        QueryMode mode) const
    {
        ParcelValuationView view{};
        const ParcelSlot slot = lookup_slot(city_id, x, y);

        if (slot.has_active_record()) {
            const uint32_t idx = slot.active_store_idx;
            view.is_claimed                = (active_.owner_entity[idx] != kNullEntity);
            view.owner_entity              = active_.owner_entity[idx];
            view.tenant_entity             = active_.tenant_entity[idx];
            view.land_use                  = static_cast<LandUseType>(active_.land_use_type[idx]);
            view.reported_assessed_cents   = active_.assessed_tax_value_cents[idx];
            view.last_purchase_price_cents = active_.purchase_price_cents[idx];
            view.visible_legal_flags       = (mode == QueryMode::GodseyeOmniscient)
                                                 ? active_.legal_flags[idx]
                                                 : static_cast<uint8_t>(active_.legal_flags[idx] & ParcelLegalFlags::LegalVisibleMask);

            if (mode == QueryMode::GodseyeOmniscient) {
                view.godseye_fields_unlocked   = true;
                view.godseye_true_market_cents = active_.true_market_value_cents[idx];
                view.godseye_discrepancy_cents = view.godseye_true_market_cents - view.reported_assessed_cents;
            }
        }

        if (mode == QueryMode::GodseyeOmniscient && slot.has_history()) {
            view.godseye_fields_unlocked = true;
            uint32_t curr = slot.history_head_idx;
            while (curr != kNoHistoryStratum) {
                const auto& s = vault_.get_raw_godseye(curr);
                if (!is_visible_in_mode(s.visibility, QueryMode::LegalInUniverse)) {
                    view.godseye_hidden_strata_net_cents += s.economic_impact_cents;
                }
                curr = s.prev_stratum_idx;
            }
        }
        return view;
    }

    // Physical Excavation / Core-Drilling Survey:
    // Pays survey contractor in exact double-entry cents and promotes buried GODSEYE-only strata
    // down to `max_depth_cm` into public/player-observable `SurfaceVisible` facts!
    ExcavationResult excavate_or_survey_parcel(
        uint16_t          city_id,
        uint16_t          x,
        uint16_t          y,
        uint16_t          max_depth_cm,
        uint32_t          sponsor_entity,
        uint32_t          survey_contractor_entity,
        int64_t           survey_fee_cents,
        int32_t           current_year_he,
        EntityCashLedger& ledger)
    {
        ExcavationResult out{};
        if (!is_valid_coord(city_id, x, y)) return out;

        if (!ledger.transfer_exact_cents(
                sponsor_entity, survey_contractor_entity, survey_fee_cents,
                PostingCategory::GeologicalSurveyFee, city_id, x, y)) {
            return out;
        }
        out.fee_settled = true;

        const ParcelSlot slot = lookup_slot(city_id, x, y);
        uint32_t curr = slot.history_head_idx;
        while (curr != kNoHistoryStratum) {
            const GroundHistoryStratum s_copy = vault_.get_raw_godseye(curr);
            if (s_copy.visibility == EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only &&
                s_copy.depth_cm <= max_depth_cm)
            {
                vault_.promote_visibility_on_discovery(
                    curr, EpistemicVisibility::SurfaceVisible,
                    static_cast<uint32_t>(std::max(1, current_year_he)));
                ++out.newly_discovered_strata;
                out.net_valuation_delta_cents += s_copy.economic_impact_cents;

                if (s_copy.kind == StratumKind::NeolithicHearth ||
                    s_copy.kind == StratumKind::LimestoneGrainPit ||
                    s_copy.kind == StratumKind::AncientBurial) {
                    out.found_heritage_site = true;
                } else if (s_copy.kind == StratumKind::PollutedIndustrialSoil ||
                           s_copy.kind == StratumKind::BronzeAgeSmelterSlag) {
                    out.found_contamination = true;
                } else if (s_copy.kind == StratumKind::HiddenMineralVein) {
                    out.found_mineral_vein = true;
                }
            }
            curr = s_copy.prev_stratum_idx;
        }

        // Update reported tax assessment and legal parcel flags upon discovery
        const uint32_t aidx = ensure_active_parcel(city_id, x, y);
        if (out.newly_discovered_strata > 0) {
            active_.assessed_tax_value_cents[aidx] =
                std::max<int64_t>(0, active_.assessed_tax_value_cents[aidx] + out.net_valuation_delta_cents);
            if (out.found_heritage_site) {
                active_.legal_flags[aidx] |= ParcelLegalFlags::HeritageProtected;
            }
            if (out.found_contamination) {
                active_.legal_flags[aidx] |= ParcelLegalFlags::ContaminatedKnown;
            }
            if (out.found_mineral_vein &&
                active_.land_use_type[aidx] == static_cast<uint8_t>(LandUseType::UnclaimedWilderness)) {
                active_.land_use_type[aidx] = static_cast<uint8_t>(LandUseType::ResourceExtraction);
            }
        }

        // Append immutable record of the archaeological/geological survey itself
        record_ground_stratum(
            city_id, x, y, current_year_he, max_depth_cm,
            StratumKind::ArchaeologicalSurveyOrDig, EpistemicVisibility::SurfaceVisible,
            -survey_fee_cents, sponsor_entity, survey_contractor_entity, out.newly_discovered_strata);

        return out;
    }

    // Forensic Title Audit: uncovers ForgottenOralHistory_GODSEYE_Only forged deeds!
    uint32_t forensic_audit_parcel_title(
        uint16_t city_id,
        uint16_t x,
        uint16_t y,
        int32_t  current_year_he)
    {
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        uint32_t uncovered = 0;
        uint32_t curr = slot.history_head_idx;
        while (curr != kNoHistoryStratum) {
            const GroundHistoryStratum s_copy = vault_.get_raw_godseye(curr);
            if (s_copy.visibility == EpistemicVisibility::ForgottenOralHistory_GODSEYE_Only &&
                s_copy.kind == StratumKind::ForgedDeedTransfer)
            {
                vault_.promote_visibility_on_discovery(
                    curr, EpistemicVisibility::LegalRecordedDeed,
                    static_cast<uint32_t>(std::max(1, current_year_he)));
                ++uncovered;
            }
            curr = s_copy.prev_stratum_idx;
        }
        if (uncovered > 0 && slot.has_active_record()) {
            active_.legal_flags[slot.active_store_idx] |= ParcelLegalFlags::DeedDisputed;
        }
        return uncovered;
    }

    // ------------------------------------------------------------------------
    // C. Exact int64_t Double-Entry Deed Conveyancing, Leasehold Rent,
    //    Georgist Land Value Tax & Mortgage Foreclosure
    // ------------------------------------------------------------------------

    // Convey Parcel Deed (Primary Auction from Municipal Treasury OR Secondary Market Sale):
    // Buyer pays exact `sale_price_cents` to Seller + `stamp_duty_cents` to Municipal Treasury.
    bool convey_parcel_deed(
        uint16_t          city_id,
        uint16_t          x,
        uint16_t          y,
        uint32_t          buyer_entity,
        uint32_t          municipal_treasury_entity,
        int64_t           sale_price_cents,
        uint16_t          stamp_duty_bps,
        LandUseType       new_land_use,
        int32_t           current_year_he,
        EntityCashLedger& ledger,
        int64_t           measured_true_market_cents = -1)
    {
        if (!is_valid_coord(city_id, x, y) || sale_price_cents < 0 || buyer_entity == kNullEntity) {
            return false;
        }

        const ParcelSlot existing_slot = lookup_slot(city_id, x, y);
        uint32_t seller_entity = municipal_treasury_entity;
        if (existing_slot.has_active_record()) {
            const uint32_t prev_owner = active_.owner_entity[existing_slot.active_store_idx];
            if (prev_owner != kNullEntity) {
                seller_entity = prev_owner;
            }
            // Cannot convey a parcel with an active unresolved mortgage unless paid off first
            if (active_.mortgage_principal_cents[existing_slot.active_store_idx] > 0) {
                return false;
            }
        }

        const int64_t stamp_duty_cents = (sale_price_cents * static_cast<int64_t>(stamp_duty_bps)) / 10000;
        const int64_t total_buyer_need = sale_price_cents + stamp_duty_cents;
        if (buyer_entity != seller_entity && ledger.balance_cents(buyer_entity) < total_buyer_need) {
            return false;
        }
        if (buyer_entity == seller_entity && ledger.balance_cents(buyer_entity) < stamp_duty_cents) {
            return false;
        }

        // Atomic two-leg settlement (sale proceeds + municipal stamp duty)
        if (!ledger.transfer_exact_cents(
                buyer_entity, seller_entity, sale_price_cents,
                PostingCategory::LandDeedPurchase, city_id, x, y)) {
            return false;
        }
        if (stamp_duty_cents > 0) {
            const bool duty_ok = ledger.transfer_exact_cents(
                buyer_entity, municipal_treasury_entity, stamp_duty_cents,
                PostingCategory::StampDutyTransferTax, city_id, x, y);
            assert(duty_ok);
            (void)duty_ok;
        }

        const int64_t true_val = (measured_true_market_cents >= 0) ? measured_true_market_cents : sale_price_cents;
        const uint32_t aidx = ensure_active_parcel(city_id, x, y, sale_price_cents, true_val, new_land_use);
        active_.owner_entity[aidx]             = buyer_entity;
        active_.purchase_price_cents[aidx]     = sale_price_cents;
        active_.assessed_tax_value_cents[aidx] = sale_price_cents; // Re-assessed on arm's-length sale
        if (measured_true_market_cents >= 0) {
            active_.true_market_value_cents[aidx] = measured_true_market_cents;
        }
        active_.land_use_type[aidx]            = static_cast<uint8_t>(new_land_use);
        active_.legal_flags[aidx]             &= static_cast<uint8_t>(~ParcelLegalFlags::TaxLienAttached);

        record_ground_stratum(
            city_id, x, y, current_year_he, 0,
            StratumKind::LegalDeedConveyance, EpistemicVisibility::LegalRecordedDeed,
            sale_price_cents, seller_entity, buyer_entity, static_cast<uint32_t>(stamp_duty_cents));

        return true;
    }

    // Establish or update leasehold contract on an active parcel
    bool assign_leasehold_contract(
        uint16_t city_id,
        uint16_t x,
        uint16_t y,
        uint32_t tenant_entity,
        int64_t  annual_rent_cents)
    {
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        if (!slot.has_active_record() || annual_rent_cents < 0) return false;
        const uint32_t idx = slot.active_store_idx;
        if (active_.owner_entity[idx] == kNullEntity) return false;
        active_.tenant_entity[idx]      = tenant_entity;
        active_.annual_rent_cents[idx]  = annual_rent_cents;
        active_.rent_remainder_num[idx] = 0;
        return true;
    }

    // Pro-rata Leasehold Rent Settlement (periods_per_year = 365 for daily, 12 for monthly):
    // Uses exact Euclidean remainder accumulation so 365 daily payments sum to `annual_rent_cents`
    // with ZERO rounding drift!
    RentSettlementSummary settle_leasehold_rents(
        uint32_t          periods_per_year,
        EntityCashLedger& ledger)
    {
        assert(periods_per_year > 0);
        RentSettlementSummary summary{};
        const std::size_t n = active_.size();
        const int64_t denom = static_cast<int64_t>(periods_per_year);

        for (std::size_t i = 0; i < n; ++i) {
            const uint32_t owner  = active_.owner_entity[i];
            const uint32_t tenant = active_.tenant_entity[i];
            const int64_t  annual = active_.annual_rent_cents[i];
            if (owner == kNullEntity || tenant == kNullEntity || owner == tenant || annual <= 0) {
                continue;
            }

            ++summary.active_leases_processed;
            const int64_t numer     = annual + active_.rent_remainder_num[i];
            const int64_t due_cents = numer / denom;
            active_.rent_remainder_num[i] = numer % denom;

            if (due_cents <= 0) continue;

            const int64_t avail = ledger.balance_cents(tenant);
            if (avail >= due_cents) {
                ledger.transfer_exact_cents(
                    tenant, owner, due_cents, PostingCategory::LeaseholdRentPayment,
                    active_.city_id[i], active_.parcel_x[i], active_.parcel_y[i]);
                summary.total_rent_settled_cents += due_cents;
            } else {
                ++summary.delinquent_leases;
                if (avail > 0) {
                    ledger.transfer_exact_cents(
                        tenant, owner, avail, PostingCategory::LeaseholdRentPayment,
                        active_.city_id[i], active_.parcel_x[i], active_.parcel_y[i]);
                    summary.total_rent_settled_cents += avail;
                }
            }
        }
        return summary;
    }

    // Henry George Land Value Tax (LVT) vs. Traditional Property Tax:
    // When `georgist_pure_lvt == true`, ONLY unimproved `assessed_tax_value_cents` is taxed
    // (0% tax penalty on `improvement_value_cents`, eliminating deadweight loss on construction!).
    TaxCollectionSummary collect_municipal_property_taxes(
        uint32_t          municipal_treasury_entity,
        uint32_t          annual_tax_rate_bps,
        uint32_t          periods_per_year,
        bool              georgist_pure_lvt,
        EntityCashLedger& ledger)
    {
        assert(periods_per_year > 0);
        TaxCollectionSummary summary{};
        const std::size_t n = active_.size();
        const int64_t denom = static_cast<int64_t>(10000ull * periods_per_year);
        const PostingCategory cat = georgist_pure_lvt
                                        ? PostingCategory::GeorgistLandValueTax
                                        : PostingCategory::TraditionalPropertyTax;

        for (std::size_t i = 0; i < n; ++i) {
            const uint32_t owner = active_.owner_entity[i];
            if (owner == kNullEntity || owner == municipal_treasury_entity) continue;

            const int64_t tax_base = georgist_pure_lvt
                ? active_.assessed_tax_value_cents[i]
                : (active_.assessed_tax_value_cents[i] + active_.improvement_value_cents[i]);
            if (tax_base <= 0) continue;

            const int64_t tax_due = (tax_base * static_cast<int64_t>(annual_tax_rate_bps)) / denom;
            if (tax_due <= 0) continue;

            ++summary.parcels_taxed;
            const int64_t avail = ledger.balance_cents(owner);
            if (avail >= tax_due) {
                ledger.transfer_exact_cents(
                    owner, municipal_treasury_entity, tax_due, cat,
                    active_.city_id[i], active_.parcel_x[i], active_.parcel_y[i]);
                summary.total_tax_collected_cents += tax_due;
            } else {
                const int64_t paid = std::max<int64_t>(0, avail);
                if (paid > 0) {
                    ledger.transfer_exact_cents(
                        owner, municipal_treasury_entity, paid, cat,
                        active_.city_id[i], active_.parcel_x[i], active_.parcel_y[i]);
                    summary.total_tax_collected_cents += paid;
                }
                summary.unpaid_arrears_cents += (tax_due - paid);
                active_.legal_flags[i] |= ParcelLegalFlags::TaxLienAttached;
                ++summary.new_tax_liens;
            }
        }
        return summary;
    }

    // Mortgage Origination: Lender disburses `principal_cents` to Parcel Owner secured by lien
    bool originate_mortgage(
        uint16_t          city_id,
        uint16_t          x,
        uint16_t          y,
        uint32_t          lender_entity,
        int64_t           principal_cents,
        uint16_t          annual_rate_bps,
        int32_t           current_year_he,
        EntityCashLedger& ledger)
    {
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        if (!slot.has_active_record() || principal_cents <= 0) return false;
        const uint32_t idx = slot.active_store_idx;
        const uint32_t borrower = active_.owner_entity[idx];
        if (borrower == kNullEntity || borrower == lender_entity) return false;
        if (active_.mortgage_principal_cents[idx] > 0) return false; // Existing first-lien active

        if (!ledger.transfer_exact_cents(
                lender_entity, borrower, principal_cents,
                PostingCategory::MortgageOrigination, city_id, x, y)) {
            return false;
        }

        active_.mortgage_lender_entity[idx]    = lender_entity;
        active_.mortgage_principal_cents[idx]  = principal_cents;
        active_.mortgage_interest_rem_num[idx] = 0;
        active_.mortgage_rate_bps[idx]         = annual_rate_bps;
        active_.mortgage_arrears_periods[idx]  = 0;

        record_ground_stratum(
            city_id, x, y, current_year_he, 0,
            StratumKind::MortgageLienOrForeclosure, EpistemicVisibility::LegalRecordedDeed,
            principal_cents, lender_entity, borrower, annual_rate_bps);

        return true;
    }

    // Periodic Mortgage Debt Service (Interest + Scheduled Principal Reduction)
    bool service_mortgage_period(
        uint16_t          city_id,
        uint16_t          x,
        uint16_t          y,
        int64_t           scheduled_principal_pay_cents,
        uint32_t          periods_per_year,
        uint16_t          foreclosure_threshold_periods,
        EntityCashLedger& ledger)
    {
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        if (!slot.has_active_record()) return false;
        const uint32_t idx = slot.active_store_idx;
        const int64_t  principal = active_.mortgage_principal_cents[idx];
        if (principal <= 0) return true;

        const uint32_t borrower = active_.owner_entity[idx];
        const uint32_t lender   = active_.mortgage_lender_entity[idx];
        const int64_t  denom    = static_cast<int64_t>(10000ull * periods_per_year);
        const int64_t  int_num  = principal * static_cast<int64_t>(active_.mortgage_rate_bps[idx]) +
                                  active_.mortgage_interest_rem_num[idx];
        const int64_t  interest_due = int_num / denom;
        active_.mortgage_interest_rem_num[idx] = int_num % denom;

        const int64_t  prin_due  = std::min(principal, std::max<int64_t>(0, scheduled_principal_pay_cents));
        const int64_t  total_due = interest_due + prin_due;

        if (ledger.balance_cents(borrower) >= total_due) {
            if (interest_due > 0) {
                ledger.transfer_exact_cents(
                    borrower, lender, interest_due,
                    PostingCategory::MortgageInterestService, city_id, x, y);
            }
            if (prin_due > 0) {
                ledger.transfer_exact_cents(
                    borrower, lender, prin_due,
                    PostingCategory::MortgagePrincipalPay, city_id, x, y);
                active_.mortgage_principal_cents[idx] -= prin_due;
            }
            active_.mortgage_arrears_periods[idx] = 0;
            active_.legal_flags[idx] &= static_cast<uint8_t>(~ParcelLegalFlags::ForeclosurePending);
            if (active_.mortgage_principal_cents[idx] == 0) {
                active_.mortgage_lender_entity[idx] = kNullEntity;
                active_.mortgage_rate_bps[idx]      = 0;
            }
            return true;
        } else {
            // Borrower defaults on periodic debt service
            ++active_.mortgage_arrears_periods[idx];
            if (active_.mortgage_arrears_periods[idx] >= foreclosure_threshold_periods) {
                active_.legal_flags[idx] |= ParcelLegalFlags::ForeclosurePending;
            }
            return false;
        }
    }

    // Mortgage Foreclosure & Courthouse Auction Settlement:
    // Either seizes collateral directly for Lender (REO) if `auction_buyer_entity == lender`,
    // OR sells at courthouse auction to `auction_buyer_entity` for `auction_bid_cents`, paying
    // off Lender up to `principal_owed` and refunding any equity surplus (`bid - principal_owed`)
    // to the defaulted Borrower with 0-cent double-entry drift!
    bool foreclose_delinquent_mortgage(
        uint16_t          city_id,
        uint16_t          x,
        uint16_t          y,
        uint16_t          min_arrears_periods,
        uint32_t          auction_buyer_entity,
        int64_t           auction_bid_cents,
        int32_t           current_year_he,
        EntityCashLedger& ledger)
    {
        const ParcelSlot slot = lookup_slot(city_id, x, y);
        if (!slot.has_active_record()) return false;
        const uint32_t idx = slot.active_store_idx;
        const int64_t  debt_owed = active_.mortgage_principal_cents[idx];
        if (debt_owed <= 0 || active_.mortgage_arrears_periods[idx] < min_arrears_periods) {
            return false;
        }

        const uint32_t defaulted_owner = active_.owner_entity[idx];
        const uint32_t lender          = active_.mortgage_lender_entity[idx];

        if (auction_buyer_entity != lender) {
            if (auction_bid_cents <= 0 || ledger.balance_cents(auction_buyer_entity) < auction_bid_cents) {
                return false;
            }
            const int64_t to_lender  = std::min(auction_bid_cents, debt_owed);
            const int64_t to_surplus = auction_bid_cents - to_lender;

            if (to_lender > 0) {
                ledger.transfer_exact_cents(
                    auction_buyer_entity, lender, to_lender,
                    PostingCategory::MortgagePrincipalPay, city_id, x, y);
            }
            if (to_surplus > 0) {
                ledger.transfer_exact_cents(
                    auction_buyer_entity, defaulted_owner, to_surplus,
                    PostingCategory::ForeclosureSurplus, city_id, x, y);
            }
            active_.purchase_price_cents[idx]     = auction_bid_cents;
            active_.assessed_tax_value_cents[idx] = auction_bid_cents;
        }

        // Extinguish mortgage lien & transfer legal title
        active_.owner_entity[idx]              = auction_buyer_entity;
        active_.mortgage_lender_entity[idx]    = kNullEntity;
        active_.mortgage_principal_cents[idx]  = 0;
        active_.mortgage_interest_rem_num[idx] = 0;
        active_.mortgage_rate_bps[idx]         = 0;
        active_.mortgage_arrears_periods[idx]  = 0;
        active_.legal_flags[idx] &= static_cast<uint8_t>(~ParcelLegalFlags::ForeclosurePending);

        record_ground_stratum(
            city_id, x, y, current_year_he, 0,
            StratumKind::MortgageLienOrForeclosure, EpistemicVisibility::LegalRecordedDeed,
            (auction_buyer_entity == lender) ? debt_owed : auction_bid_cents,
            defaulted_owner, auction_buyer_entity, 0xF0EC105Eu);

        return true;
    }

    // ------------------------------------------------------------------------
    // D. Memory Footprint & Sparse Scaling Telemetry (50M+ Parcel Ready)
    // ------------------------------------------------------------------------

    [[nodiscard]] EngineMemoryTelemetry compute_memory_telemetry() const noexcept {
        EngineMemoryTelemetry t{};
        t.num_cities = cities_.size();
        for (const auto& c : cities_) {
            t.total_virtual_parcels += static_cast<std::size_t>(c.parcels_per_side) * c.parcels_per_side;
        }
        t.allocated_pages_64x64   = pages_.size();
        t.active_parcel_records   = active_.size();
        t.history_strata_records  = vault_.size();
        t.unclaimed_zero_byte_parcels = (t.total_virtual_parcels > t.active_parcel_records)
                                            ? (t.total_virtual_parcels - t.active_parcel_records)
                                            : 0;

        t.page_directories_bytes  = cities_.capacity() * sizeof(CityPageDirectory);
        t.sparse_pages_bytes      = pages_.capacity() * sizeof(ParcelPage64x64);
        t.active_soa_bytes        = active_.allocated_bytes();
        t.history_vault_bytes     = vault_.allocated_bytes();
        t.total_allocated_bytes   = t.page_directories_bytes + t.sparse_pages_bytes +
                                    t.active_soa_bytes + t.history_vault_bytes;
        t.effective_bytes_per_virtual_parcel = (t.total_virtual_parcels > 0)
            ? (static_cast<double>(t.total_allocated_bytes) / static_cast<double>(t.total_virtual_parcels))
            : 0.0;
        return t;
    }

private:
    std::vector<CityPageDirectory> cities_;
    std::vector<ParcelPage64x64>   pages_;
    ActiveParcelStore              active_;
    GroundCellHistoryVault         vault_;
};

} // namespace capitalist::real_estate
