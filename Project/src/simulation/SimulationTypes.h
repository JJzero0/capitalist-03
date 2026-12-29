#pragma once
// Metadata for the parser; expands to nothing in the MSVC game build.
#if defined(__clang__)
#define TABLE_META(text) __attribute__((annotate(text)))
#else
#define TABLE_META(text)
#endif

#include <cstdint>
#include <cstddef>
#include <string>
#include <memory>
#include <unordered_map>
#include <vector>

#include "src/simulation/Calendar.h"

namespace capitalist::planet
{
struct Vec3
{
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;
};

struct TriangleIndex
{
	int a = 0;
	int b = 0;
	int c = 0;
};

struct IcoSphereGrid
{
	std::vector<Vec3> vertices;
	std::vector<TriangleIndex> triangles;
};

struct PlanetConfig
{
	std::string object_type;
	std::string body_name = "A2";
	std::string parent_body;
	std::string body_class;

	double radius_km = 9088.99805;
	double target_l2_side_km = 100.0;

	double mass_earth = 0.0;
	double rotation_period_hours = 0.0;
	double obliquity_deg = 0.0;
	double atmosphere_pressure = 0.0;
	double atmosphere_density = 0.0;
	double surface_sea_level = 0.0;
	double surface_humidity = 0.0;

	// Astronomical & Planetary Time Mechanics (Hunix Calendar & Diurnal / Libration cycles)
	double orbital_period_days = 365.25636;
	double orbital_eccentricity = 0.0167;
	bool is_tidally_locked = false;

	// Session-specific climate noise seed (0 = deterministic .sc-only default)
	std::uint64_t climate_seed = 0;

	[[nodiscard]] inline PlanetaryTimeConfig get_time_config() const
	{
		PlanetaryTimeConfig cfg;
		cfg.body_name = body_name;
		cfg.sidereal_rotation_period_hours = (rotation_period_hours > 0.0) ? rotation_period_hours : 23.9344694;
		cfg.orbital_period_days = (orbital_period_days > 0.0) ? orbital_period_days : 365.25636;
		cfg.orbital_eccentricity = orbital_eccentricity;
		cfg.obliquity_deg = obliquity_deg;
		cfg.is_tidally_locked = is_tidally_locked;
		return cfg;
	}

	bool has_atmosphere = false;
	bool has_ocean = false;
	bool has_life = false;

	std::string bump_texture_path = "res://assets/0.6 atm/surface_bump.png";
};

struct PlanetMeshStats
{
	double planet_area_km2 = 0.0;
	double target_triangle_area_km2 = 0.0;
	double ideal_triangle_count = 0.0;
	int frequency = 1;
	int actual_triangle_count = 20;
};

}

namespace capitalist
{
	// ---------------------------------------------------------
	// EXPLICIT SEA LEVEL CONFIGURATION
	// You can change this value before compiling to set the global sea level.
	// Range is typically 0.0 (deepest ocean) to 1.0 (highest mountain).
	// ---------------------------------------------------------
	constexpr double SEA_LEVEL_BUMP = 0.5;

	constexpr std::size_t kInvalidIndex = static_cast<std::size_t>(-1);

	struct EntityId
	{
		std::uint64_t slot = 0;
		std::uint64_t generation = 0;
	};

	struct DepositId
	{
		std::uint64_t slot = 0;
		std::uint64_t generation = 0;
	};

	struct TransactionId
	{
		std::uint64_t slot = 0;
		std::uint64_t generation = 0;
	};

	inline bool operator==(EntityId a, EntityId b)
	{
		return a.slot == b.slot && a.generation == b.generation;
	}

	inline bool operator==(DepositId a, DepositId b)
	{
		return a.slot == b.slot && a.generation == b.generation;
	}

	inline bool operator==(TransactionId a, TransactionId b)
	{
		return a.slot == b.slot && a.generation == b.generation;
	}

	enum class EntityType
	{
		Individual,
		Company
	};

	struct TABLE_META("table:soa") EntityStore
	{
		TABLE_META("column:id")
		std::vector<std::string> ids;

		TABLE_META("column:type")
		std::vector<EntityType> types;

		TABLE_META("column:created_unix_time;unit=unix_seconds")
		std::vector<std::int64_t> created_unix_times;

		TABLE_META("column:balance_cents;unit=cents")
		std::vector<std::int64_t> balances_cents;

		TABLE_META("column:active;type=bool")
		std::vector<std::uint8_t> active;

		// Internal bookkeeping: not exposed as table columns.
		std::unordered_map<std::string, EntityId> public_id_to_entity;

		std::vector<std::size_t> slot_to_index;
		std::vector<std::uint64_t> index_to_slot;
		std::vector<std::uint64_t> generations;

		std::vector<std::uint64_t> free_slots;
		std::vector<std::size_t> free_indices;
	};

	inline std::size_t resolve_entity_index(const EntityStore& entities, EntityId entity)
	{
		if (entity.generation == 0)
		{
			return kInvalidIndex;
		}
		if (entity.slot >= static_cast<std::uint64_t>(entities.generations.size()))
		{
			return kInvalidIndex;
		}

		const std::size_t slot_index = static_cast<std::size_t>(entity.slot);

		if (entities.generations[slot_index] != entity.generation)
		{
			return kInvalidIndex;
		}

		const std::size_t index = entities.slot_to_index[slot_index];
		if (index == kInvalidIndex || index >= entities.ids.size())
		{
			return kInvalidIndex;
		}
		if (entities.index_to_slot[index] != entity.slot)
		{
			return kInvalidIndex;
		}
		if (!entities.active[index])
		{
			return kInvalidIndex;
		}

		return index;
	}

	struct BankStore
	{
		std::vector<EntityId> entity_ids;
		std::vector<int> deposit_interest_bp;
	};

	struct Deposit
	{
		DepositId self;

		std::string id;
		EntityId depositor_entity;
		EntityId holder_entity;

		std::int64_t principal_cents = 0;
		int interest_rate_bp = 0;

		std::int64_t created_unix_time = 0;
		std::int64_t maturity_unix_time = 0;

		bool active = true;
		bool compounding = false;
	};

	struct DepositStore
	{
		TABLE_META("table:records")
		std::vector<Deposit> items;
		std::unordered_map<std::string, DepositId> public_id_to_deposit;

		std::vector<std::size_t> slot_to_index;
		std::vector<std::uint64_t> index_to_slot;
		std::vector<std::uint64_t> generations;

		std::vector<std::uint64_t> free_slots;
		std::vector<std::size_t> free_indices;
	};

	inline std::size_t resolve_deposit_index(const DepositStore& deposits, DepositId deposit)
	{
		if (deposit.generation == 0)
		{
			return kInvalidIndex;
		}
		if (deposit.slot >= static_cast<std::uint64_t>(deposits.generations.size()))
		{
			return kInvalidIndex;
		}

		const std::size_t slot_index = static_cast<std::size_t>(deposit.slot);

		if (deposits.generations[slot_index] != deposit.generation)
		{
			return kInvalidIndex;
		}

		const std::size_t index = deposits.slot_to_index[slot_index];
		if (index == kInvalidIndex || index >= deposits.items.size())
		{
			return kInvalidIndex;
		}
		if (deposits.index_to_slot[index] != deposit.slot)
		{
			return kInvalidIndex;
		}
		if (!deposits.items[index].active)
		{
			return kInvalidIndex;
		}

		return index;
	}

	enum class TransactionStatus
	{
		Pending,
		Executed,
		Cancelled
	};

	struct TransactionLeg
	{
		EntityId entity;
		std::uint64_t weight = 0;
		std::int64_t resolved_cents = 0;
	};

	struct TransactionOrder
	{
		TransactionId self;

		std::string id;
		std::int64_t total_amount_cents = 0;

		std::int64_t created_unix_time = 0;
		std::int64_t execute_unix_time = 0;
		std::int64_t executed_unix_time = 0;

		std::vector<TransactionLeg> from;
		std::vector<TransactionLeg> to;

		TransactionStatus status = TransactionStatus::Pending;
	};

	struct TransactionStore
	{
		TABLE_META("table:records")
		std::vector<TransactionOrder> orders;
		std::unordered_map<std::string, TransactionId> public_id_to_transaction;

		std::vector<std::size_t> slot_to_index;
		std::vector<std::uint64_t> index_to_slot;
		std::vector<std::uint64_t> generations;

		std::vector<std::uint64_t> free_slots;
		std::vector<std::size_t> free_indices;
	};

	// Published through shared_ptr<const PlanetData>; independent of globe lifetime.
	struct PlanetData
	{
		planet::PlanetConfig config; // SC-derived truth and height-map path.
		planet::PlanetMeshStats l2_stats;
		planet::IcoSphereGrid l2_grid; // Planet-space kilometres.
	};

	struct RegionHeightSample
	{
		planet::Vec3 planet_position; // Reference sphere, km.
		double local_z_km = 0.0; // Curvature relative to center tangent plane.
		double u = 0.0;
		double v = 0.0;
		int texture_x = 0;
		int texture_y = 0;

		double bary_a = 0.0;
		double bary_b = 0.0;
		double bary_c = 0.0;

		double local_x_km = 0.0;
		double local_y_km = 0.0;

		// Raw normalized bump, not metres.
		double bump_height = 0.0;
	};

	struct CityTileData
	{
		int id = 0;
		int col = 0;
		int row = 0;
		double size_km = 10.0;
		bool is_edge_tile = false;
		bool is_active = false;
		std::int64_t activated_unix_time = 0;

		planet::Vec3 center_m;
		planet::Vec3 corners_m[4];
		std::vector<planet::Vec3> boundary_points_m;
	};

	// Center-origin orthographic frame. Axes are unit vectors; all distances are km.
	struct SavedRiverPortal
	{
		int edge_index = 0;       // 0=AB, 1=BC, 2=CA in region's vertex order
		double t = 0.5;           // 0..1 along edge
		bool is_incoming = false; // true = enters region; false = exits region
		std::uint32_t flow = 1;   // upstream global triangle count
		int tier = 1;             // 1=Creek, 2=River, 3=Major River
	};

	struct RegionData
	{
		std::shared_ptr<const PlanetData> planet;
		int sample_subdivisions = 0; // Rows i=0..N, columns j=0..N-i; includes boundary.
		std::string body_name;
		int triangle_id = -1;

		int vertex_a = -1;
		int vertex_b = -1;
		int vertex_c = -1;

		planet::Vec3 planet_a;
		planet::Vec3 planet_b;
		planet::Vec3 planet_c;
		planet::Vec3 center;
		planet::Vec3 normal;
		planet::Vec3 tangent_x;
		planet::Vec3 tangent_y;

		double center_latitude_deg = 0.0;
		double center_longitude_deg = 0.0;
		double average_bump_height = 0.0;

		std::vector<RegionHeightSample> height_samples;

		// Baked border river portals captured at region activation (independent of Globe window lifetime)
		bool river_portals_baked = false;
		std::vector<SavedRiverPortal> river_portals;

		// Base edge: -1 = unchosen, 0 = AB, 1 = BC, 2 = CA
		int base_edge_index = -1;

		std::vector<CityTileData> city_tiles;
	};

	inline std::string get_base_edge_name(int edge_index)
	{
		switch (edge_index)
		{
			case 0: return "AB";
			case 1: return "BC";
			case 2: return "CA";
			default: return "";
		}
	}

	// Future city/site state. Region indices remain stable while regions are append-only.
	struct MapData
	{
		std::size_t region_index = kInvalidIndex;
	};

	struct MapState
	{
	};

	struct WorldMetadata
	{
		static constexpr int kCurrentGameSaveVersion = 2;
		std::uint64_t seed = 0;
		std::uint64_t climate_seed = 0;
		int game_save_version = kCurrentGameSaveVersion;
		std::int64_t created_unix_time = 0;
		std::int64_t last_saved_unix_time = 0;
	};

	struct WorldState
	{
		WorldMetadata metadata;

		CalendarDate game_date;
		MapState map;
		std::vector<std::shared_ptr<const PlanetData>> planets;
		std::vector<RegionData> regions;
		std::vector<MapData> maps;

		EntityStore entities;
		BankStore banks;
		DepositStore deposits;
		TransactionStore transactions;
	};
}
