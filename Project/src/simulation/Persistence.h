#pragma once

#include "src/simulation/SimulationTypes.h"
#include "src/simulation/SafeJson.h"
#include "src/globe/PlanetRuntime.h"
#include "src/Region/RegionCityGrid.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if __has_include(<Godot/classes/file_access.hpp>)
#define CAPITALIST_HAS_GODOT_IO 1
#include <Godot/classes/dir_access.hpp>
#include <Godot/classes/file_access.hpp>
#include <Godot/classes/project_settings.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/string.hpp>
#else
#define CAPITALIST_HAS_GODOT_IO 0
#endif

namespace capitalist
{
	namespace detail
	{
		struct SlotGenKey
		{
			std::uint64_t slot = 0;
			std::uint64_t generation = 0;

			bool operator==(const SlotGenKey& other) const
			{
				return slot == other.slot && generation == other.generation;
			}
		};

		struct SlotGenKeyHash
		{
			std::size_t operator()(const SlotGenKey& k) const
			{
				const std::size_t h1 = std::hash<std::uint64_t>{}(k.slot);
				const std::size_t h2 = std::hash<std::uint64_t>{}(k.generation);
				return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
			}
		};

		inline json::Value planet_config_to_json(const planet::PlanetConfig& cfg)
		{
			json::Value obj = json::Value::make_object();
			obj.set("object_type", json::Value::make_string(cfg.object_type));
			obj.set("body_name", json::Value::make_string(cfg.body_name));
			obj.set("parent_body", json::Value::make_string(cfg.parent_body));
			obj.set("body_class", json::Value::make_string(cfg.body_class));
			obj.set("radius_km", json::Value::make_double(cfg.radius_km));
			obj.set("target_l2_side_km", json::Value::make_double(cfg.target_l2_side_km));
			obj.set("mass_earth", json::Value::make_double(cfg.mass_earth));
			obj.set("rotation_period_hours", json::Value::make_double(cfg.rotation_period_hours));
			obj.set("obliquity_deg", json::Value::make_double(cfg.obliquity_deg));
			obj.set("atmosphere_pressure", json::Value::make_double(cfg.atmosphere_pressure));
			obj.set("atmosphere_density", json::Value::make_double(cfg.atmosphere_density));
			obj.set("surface_sea_level", json::Value::make_double(cfg.surface_sea_level));
			obj.set("surface_humidity", json::Value::make_double(cfg.surface_humidity));
			obj.set("orbital_period_days", json::Value::make_double(cfg.orbital_period_days));
			obj.set("orbital_eccentricity", json::Value::make_double(cfg.orbital_eccentricity));
			obj.set("is_tidally_locked", json::Value::make_bool(cfg.is_tidally_locked));
			obj.set("climate_seed", json::Value::make_uint64(cfg.climate_seed));
			obj.set("has_atmosphere", json::Value::make_bool(cfg.has_atmosphere));
			obj.set("has_ocean", json::Value::make_bool(cfg.has_ocean));
			obj.set("has_life", json::Value::make_bool(cfg.has_life));
			obj.set("bump_texture_path", json::Value::make_string(cfg.bump_texture_path));
			return obj;
		}

		inline bool json_to_planet_config(const json::Value& obj, planet::PlanetConfig& out_cfg)
		{
			if (!obj.is_object())
			{
				return false;
			}

			planet::PlanetConfig cfg;
			if (const auto* v = obj.find("object_type")) v->try_get_string(cfg.object_type);
			if (const auto* v = obj.find("body_name")) v->try_get_string(cfg.body_name);
			if (const auto* v = obj.find("parent_body")) v->try_get_string(cfg.parent_body);
			if (const auto* v = obj.find("body_class")) v->try_get_string(cfg.body_class);
			if (const auto* v = obj.find("radius_km"))
			{
				if (!v->try_get_double(cfg.radius_km) || cfg.radius_km <= 0.0)
				{
					return false;
				}
			}
			if (const auto* v = obj.find("target_l2_side_km"))
			{
				if (!v->try_get_double(cfg.target_l2_side_km) || cfg.target_l2_side_km <= 0.0)
				{
					cfg.target_l2_side_km = 100.0;
				}
			}
			if (const auto* v = obj.find("mass_earth")) v->try_get_double(cfg.mass_earth);
			if (const auto* v = obj.find("rotation_period_hours")) v->try_get_double(cfg.rotation_period_hours);
			if (const auto* v = obj.find("obliquity_deg")) v->try_get_double(cfg.obliquity_deg);
			if (const auto* v = obj.find("atmosphere_pressure")) v->try_get_double(cfg.atmosphere_pressure);
			if (const auto* v = obj.find("atmosphere_density")) v->try_get_double(cfg.atmosphere_density);
			if (const auto* v = obj.find("surface_sea_level")) v->try_get_double(cfg.surface_sea_level);
			if (const auto* v = obj.find("surface_humidity")) v->try_get_double(cfg.surface_humidity);
			if (const auto* v = obj.find("orbital_period_days"))
			{
				double op = 0.0;
				if (v->try_get_double(op) && op > 1.0) cfg.orbital_period_days = op;
			}
			if (const auto* v = obj.find("orbital_eccentricity"))
			{
				double oe = 0.0;
				if (v->try_get_double(oe) && oe >= 0.0) cfg.orbital_eccentricity = oe;
			}
			if (const auto* v = obj.find("is_tidally_locked")) v->try_get_bool(cfg.is_tidally_locked);
			if (const auto* v = obj.find("climate_seed")) v->try_get_uint64(cfg.climate_seed);
			if (const auto* v = obj.find("has_atmosphere")) v->try_get_bool(cfg.has_atmosphere);
			if (const auto* v = obj.find("has_ocean")) v->try_get_bool(cfg.has_ocean);
			if (const auto* v = obj.find("has_life")) v->try_get_bool(cfg.has_life);
			if (const auto* v = obj.find("bump_texture_path")) v->try_get_string(cfg.bump_texture_path);

			if (cfg.body_name.empty())
			{
				cfg.body_name = "A2";
			}
			out_cfg = std::move(cfg);
			return true;
		}

		inline bool same_planet_grid_geometry(const planet::PlanetConfig& a, const planet::PlanetConfig& b)
		{
			return a.body_name == b.body_name &&
				std::abs(a.radius_km - b.radius_km) <= 1e-6 &&
				std::abs(a.target_l2_side_km - b.target_l2_side_km) <= 1e-6;
		}

		inline std::shared_ptr<const PlanetData> find_or_build_planet_data(
			const planet::PlanetConfig& cfg,
			const std::vector<std::shared_ptr<const PlanetData>>& existing_planets)
		{
			// 1. Check already-built planets in the provided list
			for (const auto& p : existing_planets)
			{
				if (p && same_planet_grid_geometry(p->config, cfg) && !p->l2_grid.triangles.empty())
				{
					if (std::abs(p->config.surface_sea_level - cfg.surface_sea_level) <= 1e-9 &&
						p->config.bump_texture_path == cfg.bump_texture_path)
					{
						return p;
					}
					auto cloned = std::make_shared<PlanetData>();
					cloned->config = cfg;
					cloned->l2_stats = p->l2_stats;
					cloned->l2_grid = p->l2_grid;
					return cloned;
				}
			}

			// 2. Check current runtime planet data to avoid rebuilding 242k triangles
			const auto& rt = planet::planet_runtime_state();
			if (rt.planet_data && same_planet_grid_geometry(rt.planet_data->config, cfg) &&
				!rt.planet_data->l2_grid.triangles.empty())
			{
				if (std::abs(rt.planet_data->config.surface_sea_level - cfg.surface_sea_level) <= 1e-9 &&
					rt.planet_data->config.bump_texture_path == cfg.bump_texture_path)
				{
					return rt.planet_data;
				}
				auto cloned = std::make_shared<PlanetData>();
				cloned->config = cfg;
				cloned->l2_stats = rt.planet_data->l2_stats;
				cloned->l2_grid = rt.planet_data->l2_grid;
				return cloned;
			}

			// 3. Build fresh PlanetData deterministically
			auto built = std::make_shared<PlanetData>();
			built->config = cfg;
			built->l2_stats = planet::calculate_l2_mesh_stats(cfg.radius_km, cfg.target_l2_side_km);
			built->l2_grid = planet::make_icosphere_grid(cfg.radius_km, built->l2_stats.frequency);
			return built;
		}
	} // namespace detail

	// ========================================================================
	// In-Place Compaction Right Before Saving
	// ========================================================================
	inline void compact_world_state(WorldState& world)
	{
		// 1. Compact EntityStore: remove inactive/free holes, pack 0..N-1 with slot=i, gen=1
		EntityStore& old_es = world.entities;
		EntityStore new_es;

		const std::size_t entity_count = old_es.ids.size();
		const bool has_entity_slot_tables =
			(old_es.index_to_slot.size() == entity_count);

		std::unordered_map<detail::SlotGenKey, EntityId, detail::SlotGenKeyHash> entity_remap;
		entity_remap.reserve(entity_count);

		new_es.ids.reserve(entity_count);
		new_es.types.reserve(entity_count);
		new_es.created_unix_times.reserve(entity_count);
		new_es.balances_cents.reserve(entity_count);
		new_es.active.reserve(entity_count);
		new_es.slot_to_index.reserve(entity_count);
		new_es.index_to_slot.reserve(entity_count);
		new_es.generations.reserve(entity_count);
		new_es.public_id_to_entity.reserve(old_es.public_id_to_entity.size());

		for (std::size_t old_idx = 0; old_idx < entity_count; ++old_idx)
		{
			const bool is_active_flag =
				(old_idx < old_es.active.size()) ? (old_es.active[old_idx] != 0) : true;
			if (!is_active_flag)
			{
				continue;
			}

			std::uint64_t old_slot = static_cast<std::uint64_t>(old_idx);
			std::uint64_t old_gen = 1;

			if (has_entity_slot_tables)
			{
				old_slot = old_es.index_to_slot[old_idx];
				if (old_slot >= old_es.slot_to_index.size() ||
					old_es.slot_to_index[static_cast<std::size_t>(old_slot)] != old_idx)
				{
					continue;
				}
				if (old_slot < old_es.generations.size())
				{
					old_gen = old_es.generations[static_cast<std::size_t>(old_slot)];
				}
				if (old_gen == 0)
				{
					continue;
				}
			}

			const std::string& pub_id = old_es.ids[old_idx];
			if (pub_id.empty())
			{
				continue;
			}

			const std::size_t new_idx = new_es.ids.size();
			const std::uint64_t new_slot = static_cast<std::uint64_t>(new_idx);
			const EntityId new_id{ new_slot, 1 };

			new_es.ids.push_back(pub_id);
			new_es.types.push_back(old_idx < old_es.types.size() ? old_es.types[old_idx] : EntityType::Individual);
			new_es.created_unix_times.push_back(old_idx < old_es.created_unix_times.size() ? old_es.created_unix_times[old_idx] : 0);
			new_es.balances_cents.push_back(old_idx < old_es.balances_cents.size() ? old_es.balances_cents[old_idx] : 0);
			new_es.active.push_back(1);

			new_es.slot_to_index.push_back(new_idx);
			new_es.index_to_slot.push_back(new_slot);
			new_es.generations.push_back(1);

			new_es.public_id_to_entity[pub_id] = new_id;
			entity_remap[detail::SlotGenKey{ old_slot, old_gen }] = new_id;
		}

		// Preserve deactivated public IDs as reserved (EntityId{0, 0}) so create_entity never reuses them
		for (const auto& kv : old_es.public_id_to_entity)
		{
			if (!kv.first.empty() && new_es.public_id_to_entity.find(kv.first) == new_es.public_id_to_entity.end())
			{
				new_es.public_id_to_entity[kv.first] = EntityId{ 0, 0 };
			}
		}

		auto remap_entity_id = [&](EntityId old_id) -> EntityId
		{
			if (old_id.generation == 0)
			{
				return EntityId{ 0, 0 };
			}
			const auto it = entity_remap.find(detail::SlotGenKey{ old_id.slot, old_id.generation });
			if (it != entity_remap.end())
			{
				return it->second;
			}
			return EntityId{ 0, 0 };
		};

		world.entities = std::move(new_es);

		// 2. Compact BankStore: remap entity handles and drop banks for deactivated entities
		BankStore new_banks;
		const std::size_t bank_count = world.banks.entity_ids.size();
		new_banks.entity_ids.reserve(bank_count);
		new_banks.deposit_interest_bp.reserve(bank_count);

		for (std::size_t i = 0; i < bank_count; ++i)
		{
			const EntityId remapped = remap_entity_id(world.banks.entity_ids[i]);
			if (remapped.generation != 0)
			{
				new_banks.entity_ids.push_back(remapped);
				new_banks.deposit_interest_bp.push_back(
					i < world.banks.deposit_interest_bp.size() ? world.banks.deposit_interest_bp[i] : 0);
			}
		}
		world.banks = std::move(new_banks);

		// 3. Compact DepositStore: keep only active deposits with valid entities
		DepositStore& old_ds = world.deposits;
		DepositStore new_ds;
		const std::size_t dep_count = old_ds.items.size();
		const bool has_dep_slot_tables = (old_ds.index_to_slot.size() == dep_count);

		new_ds.items.reserve(dep_count);
		new_ds.slot_to_index.reserve(dep_count);
		new_ds.index_to_slot.reserve(dep_count);
		new_ds.generations.reserve(dep_count);
		new_ds.public_id_to_deposit.reserve(old_ds.public_id_to_deposit.size());

		for (std::size_t old_idx = 0; old_idx < dep_count; ++old_idx)
		{
			Deposit dep = old_ds.items[old_idx];
			if (!dep.active || dep.id.empty())
			{
				if (!dep.id.empty())
				{
					new_ds.public_id_to_deposit[dep.id] = DepositId{ 0, 0 };
				}
				continue;
			}

			if (has_dep_slot_tables)
			{
				const std::uint64_t old_slot = old_ds.index_to_slot[old_idx];
				if (old_slot >= old_ds.slot_to_index.size() ||
					old_ds.slot_to_index[static_cast<std::size_t>(old_slot)] != old_idx)
				{
					continue;
				}
			}

			dep.depositor_entity = remap_entity_id(dep.depositor_entity);
			dep.holder_entity = remap_entity_id(dep.holder_entity);

			const std::size_t new_idx = new_ds.items.size();
			const std::uint64_t new_slot = static_cast<std::uint64_t>(new_idx);
			dep.self = DepositId{ new_slot, 1 };

			new_ds.public_id_to_deposit[dep.id] = dep.self;
			new_ds.items.push_back(std::move(dep));
			new_ds.slot_to_index.push_back(new_idx);
			new_ds.index_to_slot.push_back(new_slot);
			new_ds.generations.push_back(1);
		}

		for (const auto& kv : old_ds.public_id_to_deposit)
		{
			if (!kv.first.empty() && new_ds.public_id_to_deposit.find(kv.first) == new_ds.public_id_to_deposit.end())
			{
				new_ds.public_id_to_deposit[kv.first] = DepositId{ 0, 0 };
			}
		}
		world.deposits = std::move(new_ds);

		// 4. Compact TransactionStore: pack live orders 0..K-1 and remap leg EntityIds
		TransactionStore& old_ts = world.transactions;
		TransactionStore new_ts;
		const std::size_t tx_count = old_ts.orders.size();
		const bool has_tx_slot_tables = (old_ts.index_to_slot.size() == tx_count);

		new_ts.orders.reserve(tx_count);
		new_ts.slot_to_index.reserve(tx_count);
		new_ts.index_to_slot.reserve(tx_count);
		new_ts.generations.reserve(tx_count);
		new_ts.public_id_to_transaction.reserve(old_ts.public_id_to_transaction.size());

		for (std::size_t old_idx = 0; old_idx < tx_count; ++old_idx)
		{
			if (has_tx_slot_tables)
			{
				const std::uint64_t old_slot = old_ts.index_to_slot[old_idx];
				if (old_slot >= old_ts.slot_to_index.size() ||
					old_ts.slot_to_index[static_cast<std::size_t>(old_slot)] != old_idx)
				{
					continue;
				}
			}

			TransactionOrder order = old_ts.orders[old_idx];
			if (order.id.empty())
			{
				continue;
			}

			for (auto& leg : order.from)
			{
				leg.entity = remap_entity_id(leg.entity);
			}
			for (auto& leg : order.to)
			{
				leg.entity = remap_entity_id(leg.entity);
			}

			const std::size_t new_idx = new_ts.orders.size();
			const std::uint64_t new_slot = static_cast<std::uint64_t>(new_idx);
			order.self = TransactionId{ new_slot, 1 };

			new_ts.public_id_to_transaction[order.id] = order.self;
			new_ts.orders.push_back(std::move(order));
			new_ts.slot_to_index.push_back(new_idx);
			new_ts.index_to_slot.push_back(new_slot);
			new_ts.generations.push_back(1);
		}

		for (const auto& kv : old_ts.public_id_to_transaction)
		{
			if (!kv.first.empty() && new_ts.public_id_to_transaction.find(kv.first) == new_ts.public_id_to_transaction.end())
			{
				new_ts.public_id_to_transaction[kv.first] = TransactionId{ 0, 0 };
			}
		}
		world.transactions = std::move(new_ts);

		// 5. Compact Maps: drop any invalid region indices
		std::vector<MapData> valid_maps;
		valid_maps.reserve(world.maps.size());
		for (const auto& m : world.maps)
		{
			if (m.region_index < world.regions.size())
			{
				valid_maps.push_back(m);
			}
		}
		world.maps = std::move(valid_maps);
	}

	// ========================================================================
	// WorldState <-> C++ Safe JSON DOM (Schema v3 / Game Save v2 - Planetary)
	// ========================================================================
	inline json::Value world_to_json_value(const WorldState& world)
	{
		json::Value root = json::Value::make_object();
		root.set("save_version", json::Value::make_int64(3));
		root.set("game_save_version", json::Value::make_int64(WorldMetadata::kCurrentGameSaveVersion));
		root.set("game_save_label", json::Value::make_string("v2 (Planetary)"));
		root.set("game_version", json::Value::make_string("0.0.7b"));

		const auto& rt = planet::planet_runtime_state();
		const std::uint64_t effective_climate_seed =
			(world.metadata.climate_seed != 0) ? world.metadata.climate_seed
			: (rt.has_current_planet_config ? rt.current_planet.climate_seed : 0ULL);

		json::Value meta = json::Value::make_object();
		meta.set("seed", json::Value::make_uint64(world.metadata.seed));
		meta.set("climate_seed", json::Value::make_uint64(effective_climate_seed));
		meta.set("game_save_version", json::Value::make_int64(WorldMetadata::kCurrentGameSaveVersion));
		meta.set("created_unix_time", json::Value::make_int64(world.metadata.created_unix_time));
		meta.set("last_saved_unix_time", json::Value::make_int64(world.metadata.last_saved_unix_time));
		root.set("metadata", std::move(meta));

		json::Value world_obj = json::Value::make_object();
		world_obj.set("game_unix_time", json::Value::make_int64(world.game_date.unix_time));

		// PlanetRuntimeState snapshot
		json::Value rt_obj = json::Value::make_object();
		rt_obj.set("has_config", json::Value::make_bool(rt.has_current_planet_config));
		rt_obj.set("is_sea_level_committed", json::Value::make_bool(planet::is_sea_level_committed()));
		rt_obj.set("committed_sea_level", json::Value::make_double(rt.committed_sea_level));
		rt_obj.set("sc_default_sea_level", json::Value::make_double(rt.sc_default_sea_level));
		rt_obj.set("climate_seed", json::Value::make_uint64(effective_climate_seed));
		if (rt.has_current_planet_config)
		{
			planet::PlanetConfig snap_cfg = rt.current_planet;
			if (snap_cfg.climate_seed == 0 && effective_climate_seed != 0)
			{
				snap_cfg.climate_seed = effective_climate_seed;
			}
			rt_obj.set("current_planet", detail::planet_config_to_json(snap_cfg));
		}
		world_obj.set("planet_runtime", std::move(rt_obj));

		// Planets (deduplicated by body_name)
		json::Value planets_arr = json::Value::make_array();
		std::vector<std::string> seen_planets;
		for (const auto& p : world.planets)
		{
			if (!p) continue;
			if (std::find(seen_planets.begin(), seen_planets.end(), p->config.body_name) == seen_planets.end())
			{
				seen_planets.push_back(p->config.body_name);
				planets_arr.push_back(detail::planet_config_to_json(p->config));
			}
		}
		for (const auto& r : world.regions)
		{
			if (r.planet && std::find(seen_planets.begin(), seen_planets.end(), r.planet->config.body_name) == seen_planets.end())
			{
				seen_planets.push_back(r.planet->config.body_name);
				planets_arr.push_back(detail::planet_config_to_json(r.planet->config));
			}
		}
		world_obj.set("planets", std::move(planets_arr));

		// Regions (compact representation: header + bump_heights + active city tiles)
		json::Value regions_arr = json::Value::make_array();
		regions_arr.array_val.reserve(world.regions.size());
		for (const auto& r : world.regions)
		{
			json::Value r_obj = json::Value::make_object();
			r_obj.object_val.reserve(8);
			r_obj.set("body_name", json::Value::make_string(r.body_name));
			r_obj.set("triangle_id", json::Value::make_int64(r.triangle_id));
			r_obj.set("sample_subdivisions", json::Value::make_int64(r.sample_subdivisions));
			r_obj.set("base_edge_index", json::Value::make_int64(r.base_edge_index));

			json::Value heights_arr = json::Value::make_array();
			heights_arr.array_val.reserve(r.height_samples.size());
			for (const auto& s : r.height_samples)
			{
				heights_arr.push_back(json::Value::make_double(s.bump_height));
			}
			r_obj.set("bump_heights", std::move(heights_arr));

			r_obj.set("river_portals_baked", json::Value::make_bool(r.river_portals_baked));
			json::Value portals_arr = json::Value::make_array();
			portals_arr.array_val.reserve(r.river_portals.size());
			for (const auto& p : r.river_portals)
			{
				json::Value p_obj = json::Value::make_object();
				p_obj.object_val.reserve(5);
				p_obj.set("edge_index", json::Value::make_int64(p.edge_index));
				p_obj.set("t", json::Value::make_double(p.t));
				p_obj.set("is_incoming", json::Value::make_bool(p.is_incoming));
				p_obj.set("flow", json::Value::make_int64(static_cast<std::int64_t>(p.flow)));
				p_obj.set("tier", json::Value::make_int64(p.tier));
				portals_arr.push_back(std::move(p_obj));
			}
			r_obj.set("river_portals", std::move(portals_arr));

			json::Value active_tiles_arr = json::Value::make_array();
			for (const auto& tile : r.city_tiles)
			{
				if (tile.is_active)
				{
					json::Value t_obj = json::Value::make_object();
					t_obj.object_val.reserve(2);
					t_obj.set("id", json::Value::make_int64(tile.id));
					t_obj.set("activated_unix_time", json::Value::make_int64(tile.activated_unix_time));
					active_tiles_arr.push_back(std::move(t_obj));
				}
			}
			r_obj.set("active_city_tiles", std::move(active_tiles_arr));
			regions_arr.push_back(std::move(r_obj));
		}
		world_obj.set("regions", std::move(regions_arr));

		// Maps
		json::Value maps_arr = json::Value::make_array();
		maps_arr.array_val.reserve(world.maps.size());
		for (const auto& m : world.maps)
		{
			if (m.region_index != kInvalidIndex)
			{
				maps_arr.push_back(json::Value::make_uint64(static_cast<std::uint64_t>(m.region_index)));
			}
		}
		world_obj.set("maps", std::move(maps_arr));

		// Entities (compacted 0..N-1)
		json::Value entities_arr = json::Value::make_array();
		const auto& es = world.entities;
		entities_arr.array_val.reserve(es.ids.size());
		for (std::size_t i = 0; i < es.ids.size(); ++i)
		{
			if (i < es.active.size() && !es.active[i])
			{
				continue;
			}
			json::Value e_obj = json::Value::make_object();
			e_obj.object_val.reserve(4);
			e_obj.set("id", json::Value::make_string(es.ids[i]));
			e_obj.set("type", json::Value::make_int64(
				(i < es.types.size() && es.types[i] == EntityType::Company) ? 1 : 0));
			e_obj.set("created_unix_time", json::Value::make_int64(
				i < es.created_unix_times.size() ? es.created_unix_times[i] : 0));
			e_obj.set("balance_cents", json::Value::make_int64(
				i < es.balances_cents.size() ? es.balances_cents[i] : 0));
			entities_arr.push_back(std::move(e_obj));
		}
		world_obj.set("entities", std::move(entities_arr));

		// Reserved deactivated entity public IDs (sorted for deterministic output)
		std::vector<std::string> reserved_entity_ids;
		for (const auto& kv : es.public_id_to_entity)
		{
			if (kv.second.generation == 0 && !kv.first.empty())
			{
				reserved_entity_ids.push_back(kv.first);
			}
		}
		std::sort(reserved_entity_ids.begin(), reserved_entity_ids.end());
		json::Value res_ent_arr = json::Value::make_array();
		res_ent_arr.array_val.reserve(reserved_entity_ids.size());
		for (const auto& id : reserved_entity_ids)
		{
			res_ent_arr.push_back(json::Value::make_string(id));
		}
		world_obj.set("reserved_entity_ids", std::move(res_ent_arr));

		// Banks
		json::Value banks_arr = json::Value::make_array();
		banks_arr.array_val.reserve(world.banks.entity_ids.size());
		for (std::size_t i = 0; i < world.banks.entity_ids.size(); ++i)
		{
			const EntityId eid = world.banks.entity_ids[i];
			if (eid.generation == 0) continue;
			json::Value b_obj = json::Value::make_object();
			b_obj.object_val.reserve(2);
			b_obj.set("entity_slot", json::Value::make_uint64(eid.slot));
			b_obj.set("deposit_interest_bp", json::Value::make_int64(
				i < world.banks.deposit_interest_bp.size() ? world.banks.deposit_interest_bp[i] : 0));
			banks_arr.push_back(std::move(b_obj));
		}
		world_obj.set("banks", std::move(banks_arr));

		// Deposits (compacted 0..M-1)
		json::Value deposits_arr = json::Value::make_array();
		deposits_arr.array_val.reserve(world.deposits.items.size());
		for (const auto& dep : world.deposits.items)
		{
			if (!dep.active) continue;
			json::Value d_obj = json::Value::make_object();
			d_obj.object_val.reserve(10);
			d_obj.set("id", json::Value::make_string(dep.id));
			d_obj.set("depositor_slot", json::Value::make_uint64(dep.depositor_entity.slot));
			d_obj.set("depositor_active", json::Value::make_bool(dep.depositor_entity.generation != 0));
			d_obj.set("holder_slot", json::Value::make_uint64(dep.holder_entity.slot));
			d_obj.set("holder_active", json::Value::make_bool(dep.holder_entity.generation != 0));
			d_obj.set("principal_cents", json::Value::make_int64(dep.principal_cents));
			d_obj.set("interest_rate_bp", json::Value::make_int64(dep.interest_rate_bp));
			d_obj.set("created_unix_time", json::Value::make_int64(dep.created_unix_time));
			d_obj.set("maturity_unix_time", json::Value::make_int64(dep.maturity_unix_time));
			d_obj.set("compounding", json::Value::make_bool(dep.compounding));
			deposits_arr.push_back(std::move(d_obj));
		}
		world_obj.set("deposits", std::move(deposits_arr));

		std::vector<std::string> reserved_deposit_ids;
		for (const auto& kv : world.deposits.public_id_to_deposit)
		{
			if (kv.second.generation == 0 && !kv.first.empty())
			{
				reserved_deposit_ids.push_back(kv.first);
			}
		}
		std::sort(reserved_deposit_ids.begin(), reserved_deposit_ids.end());
		json::Value res_dep_arr = json::Value::make_array();
		res_dep_arr.array_val.reserve(reserved_deposit_ids.size());
		for (const auto& id : reserved_deposit_ids)
		{
			res_dep_arr.push_back(json::Value::make_string(id));
		}
		world_obj.set("reserved_deposit_ids", std::move(res_dep_arr));

		// Transactions (compacted 0..K-1)
		json::Value tx_arr = json::Value::make_array();
		tx_arr.array_val.reserve(world.transactions.orders.size());
		auto serialize_legs = [](const std::vector<TransactionLeg>& legs)
		{
			json::Value arr = json::Value::make_array();
			arr.array_val.reserve(legs.size());
			for (const auto& leg : legs)
			{
				json::Value l_obj = json::Value::make_object();
				l_obj.object_val.reserve(4);
				l_obj.set("entity_slot", json::Value::make_uint64(leg.entity.slot));
				l_obj.set("entity_active", json::Value::make_bool(leg.entity.generation != 0));
				l_obj.set("weight", json::Value::make_uint64(leg.weight));
				l_obj.set("resolved_cents", json::Value::make_int64(leg.resolved_cents));
				arr.push_back(std::move(l_obj));
			}
			return arr;
		};

		for (const auto& order : world.transactions.orders)
		{
			json::Value t_obj = json::Value::make_object();
			t_obj.object_val.reserve(8);
			t_obj.set("id", json::Value::make_string(order.id));
			t_obj.set("total_amount_cents", json::Value::make_int64(order.total_amount_cents));
			t_obj.set("created_unix_time", json::Value::make_int64(order.created_unix_time));
			t_obj.set("execute_unix_time", json::Value::make_int64(order.execute_unix_time));
			t_obj.set("executed_unix_time", json::Value::make_int64(order.executed_unix_time));
			int status_code = 0;
			if (order.status == TransactionStatus::Executed) status_code = 1;
			else if (order.status == TransactionStatus::Cancelled) status_code = 2;
			t_obj.set("status", json::Value::make_int64(status_code));
			t_obj.set("from", serialize_legs(order.from));
			t_obj.set("to", serialize_legs(order.to));
			tx_arr.push_back(std::move(t_obj));
		}
		world_obj.set("transactions", std::move(tx_arr));

		std::vector<std::string> reserved_tx_ids;
		for (const auto& kv : world.transactions.public_id_to_transaction)
		{
			if (kv.second.generation == 0 && !kv.first.empty())
			{
				reserved_tx_ids.push_back(kv.first);
			}
		}
		std::sort(reserved_tx_ids.begin(), reserved_tx_ids.end());
		json::Value res_tx_arr = json::Value::make_array();
		res_tx_arr.array_val.reserve(reserved_tx_ids.size());
		for (const auto& id : reserved_tx_ids)
		{
			res_tx_arr.push_back(json::Value::make_string(id));
		}
		world_obj.set("reserved_transaction_ids", std::move(res_tx_arr));

		root.set("world", std::move(world_obj));
		return root;
	}

	inline std::string serialize_world_to_json_string(WorldState& world)
	{
		compact_world_state(world);
		if (world.metadata.created_unix_time == 0)
		{
			world.metadata.created_unix_time = world.game_date.unix_time;
		}
		world.metadata.last_saved_unix_time = world.game_date.unix_time;
		const json::Value root = world_to_json_value(world);
		return json::stringify(root);
	}

	inline bool json_value_to_world(const json::Value& root, WorldState& out_world)
	{
		if (!root.is_object())
		{
			return false;
		}

		const json::Value* world_val = root.find("world");
		if (!world_val || !world_val->is_object())
		{
			return false;
		}

		const json::Value* unix_time_val = world_val->find("game_unix_time");
		std::int64_t game_unix_time = 0;
		if (!unix_time_val || !unix_time_val->try_get_int64(game_unix_time))
		{
			return false;
		}

		WorldState staged;
		staged.game_date = CalendarDate(game_unix_time);

		// Legacy saves written before in-game save versioning lack "game_save_version" -> treat as v1
		std::int64_t loaded_game_save_ver = 1;
		if (const auto* gsv = root.find("game_save_version"))
		{
			gsv->try_get_int64(loaded_game_save_ver);
		}
		staged.metadata.game_save_version = static_cast<int>(loaded_game_save_ver);

		if (const json::Value* meta_val = root.find("metadata"))
		{
			if (meta_val->is_object())
			{
				if (const auto* s = meta_val->find("seed")) s->try_get_uint64(staged.metadata.seed);
				if (const auto* cs = meta_val->find("climate_seed")) cs->try_get_uint64(staged.metadata.climate_seed);
				if (const auto* gsv = meta_val->find("game_save_version"))
				{
					std::int64_t mv = 0;
					if (gsv->try_get_int64(mv) && mv > 0) staged.metadata.game_save_version = static_cast<int>(mv);
				}
				if (const auto* c = meta_val->find("created_unix_time")) c->try_get_int64(staged.metadata.created_unix_time);
				if (const auto* l = meta_val->find("last_saved_unix_time")) l->try_get_int64(staged.metadata.last_saved_unix_time);
			}
		}

		// Parse optional planet_runtime state
		bool has_rt_config = false;
		bool rt_sea_committed = false;
		double rt_committed_sea_level = 0.5604;
		double rt_sc_default_sea_level = 0.5604;
		bool has_rt_sc_default = false;
		std::uint64_t rt_climate_seed = 0;
		planet::PlanetConfig rt_planet_cfg;

		if (const json::Value* rt_val = world_val->find("planet_runtime"))
		{
			if (rt_val->is_object())
			{
				if (const auto* v = rt_val->find("has_config")) v->try_get_bool(has_rt_config);
				if (const auto* v = rt_val->find("is_sea_level_committed")) v->try_get_bool(rt_sea_committed);
				if (const auto* v = rt_val->find("committed_sea_level")) v->try_get_double(rt_committed_sea_level);
				if (const auto* v = rt_val->find("sc_default_sea_level")) has_rt_sc_default = v->try_get_double(rt_sc_default_sea_level);
				if (const auto* v = rt_val->find("climate_seed")) v->try_get_uint64(rt_climate_seed);
				if (const auto* v = rt_val->find("current_planet"))
				{
					if (!detail::json_to_planet_config(*v, rt_planet_cfg))
					{
						has_rt_config = false;
					}
				}
			}
		}

		const std::uint64_t resolved_climate_seed =
			(staged.metadata.climate_seed != 0) ? staged.metadata.climate_seed
			: ((rt_climate_seed != 0) ? rt_climate_seed
			: ((has_rt_config && rt_planet_cfg.climate_seed != 0) ? rt_planet_cfg.climate_seed : 0ULL));
		staged.metadata.climate_seed = resolved_climate_seed;
		if (has_rt_config && rt_planet_cfg.climate_seed == 0 && resolved_climate_seed != 0)
		{
			rt_planet_cfg.climate_seed = resolved_climate_seed;
		}

		// Parse planets array
		if (const json::Value* planets_val = world_val->find("planets"))
		{
			if (!planets_val->is_array())
			{
				return false;
			}
			for (const auto& p_item : planets_val->array_val)
			{
				planet::PlanetConfig p_cfg;
				if (!detail::json_to_planet_config(p_item, p_cfg))
				{
					return false;
				}
				auto p_data = detail::find_or_build_planet_data(p_cfg, out_world.planets);
				if (!p_data)
				{
					return false;
				}
				staged.planets.push_back(std::move(p_data));
			}
		}

		// Helper to locate a planet by body_name
		auto get_planet_for_region = [&](const std::string& body_name) -> std::shared_ptr<const PlanetData>
		{
			for (const auto& p : staged.planets)
			{
				if (p && p->config.body_name == body_name)
				{
					return p;
				}
			}
			if (has_rt_config && rt_planet_cfg.body_name == body_name)
			{
				auto p = detail::find_or_build_planet_data(rt_planet_cfg, out_world.planets);
				if (p)
				{
					staged.planets.push_back(p);
					return p;
				}
			}
			for (const auto& p : out_world.planets)
			{
				if (p && p->config.body_name == body_name)
				{
					staged.planets.push_back(p);
					return p;
				}
			}
			auto cur = planet::current_planet_data();
			if (cur && (body_name.empty() || cur->config.body_name == body_name))
			{
				staged.planets.push_back(cur);
				return cur;
			}
			return nullptr;
		};

		// Parse regions array and reconstruct full 3D RegionData & CityTileData
		if (const json::Value* regions_val = world_val->find("regions"))
		{
			if (!regions_val->is_array())
			{
				return false;
			}
			staged.regions.reserve(regions_val->array_val.size());

			for (const auto& r_item : regions_val->array_val)
			{
				if (!r_item.is_object())
				{
					return false;
				}

				std::string body_name;
				std::int64_t triangle_id_i64 = -1;
				std::int64_t subdivisions_i64 = 32;
				std::int64_t base_edge_i64 = -1;

				if (const auto* v = r_item.find("body_name")) v->try_get_string(body_name);
				if (const auto* v = r_item.find("triangle_id"))
				{
					if (!v->try_get_int64(triangle_id_i64)) return false;
				}
				else
				{
					return false;
				}
				if (const auto* v = r_item.find("sample_subdivisions"))
				{
					if (!v->try_get_int64(subdivisions_i64)) return false;
				}
				if (const auto* v = r_item.find("base_edge_index"))
				{
					v->try_get_int64(base_edge_i64);
				}

				if (subdivisions_i64 < 1 || subdivisions_i64 > 256 || base_edge_i64 < -1 || base_edge_i64 > 2)
				{
					return false;
				}

				const int triangle_id = static_cast<int>(triangle_id_i64);
				const int subdivisions = static_cast<int>(subdivisions_i64);
				const std::size_t expected_samples =
					static_cast<std::size_t>((subdivisions + 1) * (subdivisions + 2) / 2);

				const json::Value* heights_val = r_item.find("bump_heights");
				if (!heights_val || !heights_val->is_array() || heights_val->array_val.size() != expected_samples)
				{
					return false;
				}

				std::vector<double> bump_heights(expected_samples, 0.0);
				for (std::size_t i = 0; i < expected_samples; ++i)
				{
					if (!heights_val->array_val[i].try_get_double(bump_heights[i]) ||
						!std::isfinite(bump_heights[i]) ||
						bump_heights[i] < 0.0 || bump_heights[i] > 1.0)
					{
						return false;
					}
				}

				auto planet_ptr = get_planet_for_region(body_name);
				if (!planet_ptr)
				{
					return false;
				}

				std::size_t sample_cursor = 0;
				planet::RegionCandidate candidate = planet::sample_region_candidate(
					planet_ptr,
					triangle_id,
					subdivisions,
					[&](double /*u*/, double /*v*/) -> double
					{
						return (sample_cursor < bump_heights.size()) ? bump_heights[sample_cursor++] : 0.0;
					});

				if (candidate.height_samples.size() != expected_samples)
				{
					return false;
				}

				RegionData region = std::move(candidate);
				region.base_edge_index = static_cast<int>(base_edge_i64);

				if (const json::Value* baked_v = r_item.find("river_portals_baked"))
				{
					region.river_portals_baked = baked_v->is_bool() ? baked_v->bool_val : false;
				}
				if (const json::Value* portals_val = r_item.find("river_portals"))
				{
					if (portals_val->is_array())
					{
						region.river_portals.reserve(portals_val->array_val.size());
						for (const auto& p_item : portals_val->array_val)
						{
							if (!p_item.is_object()) continue;
							SavedRiverPortal sp;
							std::int64_t edge_i64 = 0, flow_i64 = 1, tier_i64 = 1;
							if (const auto* v = p_item.find("edge_index")) v->try_get_int64(edge_i64);
							if (const auto* v = p_item.find("t")) v->try_get_double(sp.t);
							if (const auto* v = p_item.find("is_incoming")) { if (v->is_bool()) sp.is_incoming = v->bool_val; }
							if (const auto* v = p_item.find("flow")) v->try_get_int64(flow_i64);
							if (const auto* v = p_item.find("tier")) v->try_get_int64(tier_i64);
							sp.edge_index = static_cast<int>(edge_i64);
							sp.flow = static_cast<std::uint32_t>(std::max<std::int64_t>(1, flow_i64));
							sp.tier = static_cast<int>(tier_i64);
							region.river_portals.push_back(sp);
						}
					}
				}

				if (region.base_edge_index >= 0)
				{
					region.city_tiles = build_city_grid_for_region(region, 10000.0);
					if (const json::Value* active_tiles_val = r_item.find("active_city_tiles"))
					{
						if (!active_tiles_val->is_array())
						{
							return false;
						}
						for (const auto& t_item : active_tiles_val->array_val)
						{
							if (!t_item.is_object())
							{
								return false;
							}
							std::int64_t tile_id = -1;
							std::int64_t act_time = 0;
							if (const auto* v = t_item.find("id")) v->try_get_int64(tile_id);
							if (const auto* v = t_item.find("activated_unix_time")) v->try_get_int64(act_time);

							for (auto& tile : region.city_tiles)
							{
								if (tile.id == static_cast<int>(tile_id))
								{
									tile.is_active = true;
									tile.activated_unix_time = act_time;
									break;
								}
							}
						}
					}
				}

				staged.regions.push_back(std::move(region));
			}
		}

		// Parse maps
		if (const json::Value* maps_val = world_val->find("maps"))
		{
			if (!maps_val->is_array())
			{
				return false;
			}
			staged.maps.reserve(maps_val->array_val.size());
			for (const auto& m_item : maps_val->array_val)
			{
				std::uint64_t r_idx = 0;
				if (m_item.try_get_uint64(r_idx) && r_idx < staged.regions.size())
				{
					staged.maps.push_back(MapData{ static_cast<std::size_t>(r_idx) });
				}
			}
		}

		// Parse compacted entities
		if (const json::Value* entities_val = world_val->find("entities"))
		{
			if (!entities_val->is_array())
			{
				return false;
			}
			const std::size_t count = entities_val->array_val.size();
			EntityStore& es = staged.entities;
			es.ids.reserve(count);
			es.types.reserve(count);
			es.created_unix_times.reserve(count);
			es.balances_cents.reserve(count);
			es.active.reserve(count);
			es.slot_to_index.reserve(count);
			es.index_to_slot.reserve(count);
			es.generations.reserve(count);
			es.public_id_to_entity.reserve(count);

			for (std::size_t i = 0; i < count; ++i)
			{
				const auto& e_item = entities_val->array_val[i];
				if (!e_item.is_object())
				{
					return false;
				}
				std::string pub_id;
				std::int64_t type_code = 0;
				std::int64_t created_time = 0;
				std::int64_t balance_cents = 0;

				const auto* id_v = e_item.find("id");
				if (!id_v || !id_v->try_get_string(pub_id) || pub_id.empty())
				{
					return false;
				}
				if (es.public_id_to_entity.find(pub_id) != es.public_id_to_entity.end())
				{
					return false; // Duplicate entity ID
				}
				if (const auto* v = e_item.find("type")) v->try_get_int64(type_code);
				if (const auto* v = e_item.find("created_unix_time")) v->try_get_int64(created_time);
				if (const auto* v = e_item.find("balance_cents"))
				{
					if (!v->try_get_int64(balance_cents)) return false;
				}

				const std::uint64_t slot = static_cast<std::uint64_t>(i);
				es.ids.push_back(pub_id);
				es.types.push_back(type_code == 1 ? EntityType::Company : EntityType::Individual);
				es.created_unix_times.push_back(created_time);
				es.balances_cents.push_back(balance_cents);
				es.active.push_back(1);
				es.slot_to_index.push_back(i);
				es.index_to_slot.push_back(slot);
				es.generations.push_back(1);
				es.public_id_to_entity[pub_id] = EntityId{ slot, 1 };
			}
		}

		if (const json::Value* res_ent_val = world_val->find("reserved_entity_ids"))
		{
			if (res_ent_val->is_array())
			{
				for (const auto& item : res_ent_val->array_val)
				{
					std::string id;
					if (item.try_get_string(id) && !id.empty() &&
						staged.entities.public_id_to_entity.find(id) == staged.entities.public_id_to_entity.end())
					{
						staged.entities.public_id_to_entity[id] = EntityId{ 0, 0 };
					}
				}
			}
		}

		// Parse banks
		if (const json::Value* banks_val = world_val->find("banks"))
		{
			if (!banks_val->is_array())
			{
				return false;
			}
			staged.banks.entity_ids.reserve(banks_val->array_val.size());
			staged.banks.deposit_interest_bp.reserve(banks_val->array_val.size());
			for (const auto& b_item : banks_val->array_val)
			{
				if (!b_item.is_object())
				{
					return false;
				}
				std::uint64_t slot = 0;
				std::int64_t rate_bp = 0;
				const auto* slot_v = b_item.find("entity_slot");
				if (!slot_v || !slot_v->try_get_uint64(slot) || slot >= staged.entities.ids.size())
				{
					return false;
				}
				if (const auto* r_v = b_item.find("deposit_interest_bp")) r_v->try_get_int64(rate_bp);

				staged.banks.entity_ids.push_back(EntityId{ slot, 1 });
				staged.banks.deposit_interest_bp.push_back(static_cast<int>(rate_bp));
			}
		}

		// Parse compacted deposits
		if (const json::Value* deps_val = world_val->find("deposits"))
		{
			if (!deps_val->is_array())
			{
				return false;
			}
			const std::size_t count = deps_val->array_val.size();
			DepositStore& ds = staged.deposits;
			ds.items.reserve(count);
			ds.slot_to_index.reserve(count);
			ds.index_to_slot.reserve(count);
			ds.generations.reserve(count);
			ds.public_id_to_deposit.reserve(count);

			for (std::size_t i = 0; i < count; ++i)
			{
				const auto& d_item = deps_val->array_val[i];
				if (!d_item.is_object())
				{
					return false;
				}
				Deposit dep;
				const auto* id_v = d_item.find("id");
				if (!id_v || !id_v->try_get_string(dep.id) || dep.id.empty())
				{
					return false;
				}
				if (ds.public_id_to_deposit.find(dep.id) != ds.public_id_to_deposit.end())
				{
					return false;
				}

				std::uint64_t dep_slot = 0;
				std::uint64_t holder_slot = 0;
				bool dep_active = true;
				bool holder_active = true;

				if (const auto* v = d_item.find("depositor_slot")) v->try_get_uint64(dep_slot);
				if (const auto* v = d_item.find("depositor_active")) v->try_get_bool(dep_active);
				if (const auto* v = d_item.find("holder_slot")) v->try_get_uint64(holder_slot);
				if (const auto* v = d_item.find("holder_active")) v->try_get_bool(holder_active);

				dep.depositor_entity = (dep_active && dep_slot < staged.entities.ids.size())
					? EntityId{ dep_slot, 1 } : EntityId{ 0, 0 };
				dep.holder_entity = (holder_active && holder_slot < staged.entities.ids.size())
					? EntityId{ holder_slot, 1 } : EntityId{ 0, 0 };

				if (const auto* v = d_item.find("principal_cents"))
				{
					if (!v->try_get_int64(dep.principal_cents)) return false;
				}
				std::int64_t rate_bp = 0;
				if (const auto* v = d_item.find("interest_rate_bp")) v->try_get_int64(rate_bp);
				dep.interest_rate_bp = static_cast<int>(rate_bp);
				if (const auto* v = d_item.find("created_unix_time")) v->try_get_int64(dep.created_unix_time);
				if (const auto* v = d_item.find("maturity_unix_time")) v->try_get_int64(dep.maturity_unix_time);
				if (const auto* v = d_item.find("compounding")) v->try_get_bool(dep.compounding);
				dep.active = true;

				const std::uint64_t slot = static_cast<std::uint64_t>(i);
				dep.self = DepositId{ slot, 1 };
				ds.public_id_to_deposit[dep.id] = dep.self;
				ds.items.push_back(std::move(dep));
				ds.slot_to_index.push_back(i);
				ds.index_to_slot.push_back(slot);
				ds.generations.push_back(1);
			}
		}

		if (const json::Value* res_dep_val = world_val->find("reserved_deposit_ids"))
		{
			if (res_dep_val->is_array())
			{
				for (const auto& item : res_dep_val->array_val)
				{
					std::string id;
					if (item.try_get_string(id) && !id.empty() &&
						staged.deposits.public_id_to_deposit.find(id) == staged.deposits.public_id_to_deposit.end())
					{
						staged.deposits.public_id_to_deposit[id] = DepositId{ 0, 0 };
					}
				}
			}
		}

		// Parse compacted transactions
		if (const json::Value* tx_val = world_val->find("transactions"))
		{
			if (!tx_val->is_array())
			{
				return false;
			}
			const std::size_t count = tx_val->array_val.size();
			TransactionStore& ts = staged.transactions;
			ts.orders.reserve(count);
			ts.slot_to_index.reserve(count);
			ts.index_to_slot.reserve(count);
			ts.generations.reserve(count);
			ts.public_id_to_transaction.reserve(count);

			auto parse_legs = [&](const json::Value* arr_val, std::vector<TransactionLeg>& out_legs) -> bool
			{
				if (!arr_val) return true;
				if (!arr_val->is_array()) return false;
				out_legs.reserve(arr_val->array_val.size());
				for (const auto& l_item : arr_val->array_val)
				{
					if (!l_item.is_object()) return false;
					TransactionLeg leg;
					std::uint64_t slot = 0;
					bool ent_active = true;
					if (const auto* v = l_item.find("entity_slot")) v->try_get_uint64(slot);
					if (const auto* v = l_item.find("entity_active")) v->try_get_bool(ent_active);
					leg.entity = (ent_active && slot < staged.entities.ids.size())
						? EntityId{ slot, 1 } : EntityId{ 0, 0 };
					if (const auto* v = l_item.find("weight")) v->try_get_uint64(leg.weight);
					if (const auto* v = l_item.find("resolved_cents")) v->try_get_int64(leg.resolved_cents);
					out_legs.push_back(leg);
				}
				return true;
			};

			for (std::size_t i = 0; i < count; ++i)
			{
				const auto& t_item = tx_val->array_val[i];
				if (!t_item.is_object())
				{
					return false;
				}
				TransactionOrder order;
				const auto* id_v = t_item.find("id");
				if (!id_v || !id_v->try_get_string(order.id) || order.id.empty())
				{
					return false;
				}
				if (ts.public_id_to_transaction.find(order.id) != ts.public_id_to_transaction.end())
				{
					return false;
				}

				if (const auto* v = t_item.find("total_amount_cents"))
				{
					if (!v->try_get_int64(order.total_amount_cents)) return false;
				}
				if (const auto* v = t_item.find("created_unix_time")) v->try_get_int64(order.created_unix_time);
				if (const auto* v = t_item.find("execute_unix_time")) v->try_get_int64(order.execute_unix_time);
				if (const auto* v = t_item.find("executed_unix_time")) v->try_get_int64(order.executed_unix_time);

				std::int64_t status_code = 0;
				if (const auto* v = t_item.find("status")) v->try_get_int64(status_code);
				if (status_code == 1) order.status = TransactionStatus::Executed;
				else if (status_code == 2) order.status = TransactionStatus::Cancelled;
				else order.status = TransactionStatus::Pending;

				if (!parse_legs(t_item.find("from"), order.from) ||
					!parse_legs(t_item.find("to"), order.to))
				{
					return false;
				}

				const std::uint64_t slot = static_cast<std::uint64_t>(i);
				order.self = TransactionId{ slot, 1 };
				ts.public_id_to_transaction[order.id] = order.self;
				ts.orders.push_back(std::move(order));
				ts.slot_to_index.push_back(i);
				ts.index_to_slot.push_back(slot);
				ts.generations.push_back(1);
			}
		}

		if (const json::Value* res_tx_val = world_val->find("reserved_transaction_ids"))
		{
			if (res_tx_val->is_array())
			{
				for (const auto& item : res_tx_val->array_val)
				{
					std::string id;
					if (item.try_get_string(id) && !id.empty() &&
						staged.transactions.public_id_to_transaction.find(id) == staged.transactions.public_id_to_transaction.end())
					{
						staged.transactions.public_id_to_transaction[id] = TransactionId{ 0, 0 };
					}
				}
			}
		}

		// Commit staged WorldState and sync PlanetRuntimeState
		out_world = std::move(staged);

		auto& rt = planet::planet_runtime_state();
		if (has_rt_config)
		{
			auto rt_data = detail::find_or_build_planet_data(rt_planet_cfg, out_world.planets);
			rt.current_planet = rt_planet_cfg;
			rt.current_l2_stats = rt_data ? rt_data->l2_stats
				: planet::calculate_l2_mesh_stats(rt_planet_cfg.radius_km, rt_planet_cfg.target_l2_side_km);
			rt.has_current_planet_config = true;
			rt.planet_data = rt_data;
			rt.sc_default_sea_level = has_rt_sc_default ? rt_sc_default_sea_level : rt_planet_cfg.surface_sea_level;
		}
		else if (!out_world.planets.empty() && out_world.planets.front())
		{
			const auto& p = out_world.planets.front();
			rt.current_planet = p->config;
			rt.current_l2_stats = p->l2_stats;
			rt.has_current_planet_config = true;
			rt.planet_data = p;
			rt.sc_default_sea_level = p->config.surface_sea_level;
		}

		rt.selected_l2_triangle_revision += 1;
		rt.selected_l2_triangle_ids.clear();
		rt.has_selected_region_candidate = false;
		rt.selected_region_candidate = planet::RegionCandidate{};

		if (rt_sea_committed || !out_world.regions.empty())
		{
			const double sea_lvl = has_rt_config
				? rt_committed_sea_level
				: (rt.has_current_planet_config ? rt.current_planet.surface_sea_level : 0.5604);
			planet::commit_sea_level(sea_lvl);
		}
		else
		{
			rt.is_sea_level_committed = false;
		}
		planet::set_current_planet_climate_seed(out_world.metadata.climate_seed);

		return true;
	}

	inline bool deserialize_world_from_json_string(std::string_view json_text, WorldState& out_world)
	{
		json::Value root;
		if (!json::parse(json_text, root))
		{
			return false;
		}
		return json_value_to_world(root, out_world);
	}

	// Standard C++ filesystem save/load helpers (used by standalone tests and tools)
	inline bool save_world_to_json_file_std(WorldState& world, const std::string& file_path)
	{
		const std::string json_text = serialize_world_to_json_string(world);
		const std::string tmp_path = file_path + ".tmp";
		{
			std::ofstream ofs(tmp_path, std::ios::binary | std::ios::trunc);
			if (!ofs.is_open())
			{
				return false;
			}
			ofs.write(json_text.data(), static_cast<std::streamsize>(json_text.size()));
			if (!ofs.good())
			{
				return false;
			}
		}
		std::remove(file_path.c_str());
		if (std::rename(tmp_path.c_str(), file_path.c_str()) != 0)
		{
			std::ofstream ofs(file_path, std::ios::binary | std::ios::trunc);
			if (!ofs.is_open())
			{
				return false;
			}
			ofs.write(json_text.data(), static_cast<std::streamsize>(json_text.size()));
			std::remove(tmp_path.c_str());
			return ofs.good();
		}
		return true;
	}

	inline bool load_world_from_json_file_std(const std::string& file_path, WorldState& out_world)
	{
		std::ifstream ifs(file_path, std::ios::binary | std::ios::ate);
		if (!ifs.is_open())
		{
			return false;
		}
		const std::streamsize size = ifs.tellg();
		ifs.seekg(0, std::ios::beg);
		if (size > 0)
		{
			std::string content(static_cast<std::size_t>(size), '\0');
			if (!ifs.read(content.data(), size))
			{
				return false;
			}
			return deserialize_world_from_json_string(content, out_world);
		}
		std::ostringstream ss;
		ss << ifs.rdbuf();
		return deserialize_world_from_json_string(ss.str(), out_world);
	}

#if CAPITALIST_HAS_GODOT_IO
	inline bool save_world_to_json(WorldState& world, const godot::String& path)
	{
		const std::string json_text = serialize_world_to_json_string(world);
		const godot::String save_dir = path.get_base_dir();

		if (!godot::DirAccess::dir_exists_absolute(save_dir))
		{
			const godot::Error err = godot::DirAccess::make_dir_recursive_absolute(save_dir);
			if (err != godot::OK)
			{
				return false;
			}
		}

		const godot::String tmp_path = path + godot::String(".tmp");
		{
			godot::Ref<godot::FileAccess> file = godot::FileAccess::open(tmp_path, godot::FileAccess::WRITE);
			if (!file.is_valid())
			{
				return false;
			}
			file->store_string(godot::String::utf8(json_text.c_str()));
			file->flush();
			file->close();
		}

		// Atomic replacement of target path
		if (godot::FileAccess::file_exists(path))
		{
			godot::DirAccess::remove_absolute(path);
		}
		const godot::Error rename_err = godot::DirAccess::rename_absolute(tmp_path, path);
		if (rename_err != godot::OK)
		{
			// Fallback direct write if rename across virtual path fails
			godot::Ref<godot::FileAccess> file = godot::FileAccess::open(path, godot::FileAccess::WRITE);
			if (!file.is_valid())
			{
				return false;
			}
			file->store_string(godot::String::utf8(json_text.c_str()));
			file->flush();
			file->close();
			if (godot::FileAccess::file_exists(tmp_path))
			{
				godot::DirAccess::remove_absolute(tmp_path);
			}
		}

		return true;
	}

	inline bool load_world_from_json(const godot::String& path, WorldState& out_world)
	{
		if (!godot::FileAccess::file_exists(path))
		{
			return false;
		}

		godot::Ref<godot::FileAccess> file = godot::FileAccess::open(path, godot::FileAccess::READ);
		if (!file.is_valid())
		{
			return false;
		}

		const godot::String json_text = file->get_as_text();
		file->close();

		const godot::CharString utf8 = json_text.utf8();
		return deserialize_world_from_json_string(
			std::string_view(utf8.get_data(), static_cast<std::size_t>(utf8.length())),
			out_world);
	}
#endif
} // namespace capitalist
