#include "src/simulation/Simulation.h"
#include "src/Region/RegionCityGrid.h"

#include <limits>
#include <cmath>
#include <algorithm>

namespace capitalist
{
Simulation& session_simulation()
{
    static Simulation sim;
    return sim;
}

int Simulation::activate_region(const RegionData& candidate)
{
    if (!candidate.planet || candidate.triangle_id < 0 ||
        candidate.triangle_id >= static_cast<int>(candidate.planet->l2_grid.triangles.size()) ||
        candidate.body_name != candidate.planet->config.body_name ||
        candidate.sample_subdivisions < 1 || candidate.sample_subdivisions > 256 ||
        candidate.height_samples.size() != static_cast<std::size_t>(
            (candidate.sample_subdivisions + 1) * (candidate.sample_subdivisions + 2) / 2)) return -1;
    const auto finite = [](planet::Vec3 v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    if (!finite(candidate.center) || !finite(candidate.normal) ||
        !finite(candidate.tangent_x) || !finite(candidate.tangent_y)) return -1;
    const auto& triangle = candidate.planet->l2_grid.triangles[candidate.triangle_id];
    if (candidate.vertex_a != triangle.a || candidate.vertex_b != triangle.b || candidate.vertex_c != triangle.c)
        return -1;
    for (const auto& sample : candidate.height_samples)
        if (!std::isfinite(sample.bump_height) || sample.bump_height < 0.0 || sample.bump_height > 1.0 ||
            !finite(sample.planet_position) || !std::isfinite(sample.local_x_km) ||
            !std::isfinite(sample.local_y_km) || !std::isfinite(sample.local_z_km))
            return -1;
    for (std::size_t i = 0; i < world.regions.size(); ++i)
    {
        if (world.regions[i].body_name == candidate.body_name && world.regions[i].triangle_id == candidate.triangle_id)
        {
            if (candidate.planet)
            {
                world.regions[i].planet = candidate.planet;
            }
            return static_cast<int>(i); // Never overwrite existing simulation state.
        }
    }
    bool planet_found = false;
    for (const auto& p : world.planets)
    {
        if (p && candidate.planet && p->config.body_name == candidate.planet->config.body_name)
        {
            planet_found = true;
            break;
        }
    }
    if (!planet_found && candidate.planet)
        world.planets.push_back(candidate.planet);
    world.regions.push_back(candidate);
    return static_cast<int>(world.regions.size() - 1);
}

bool Simulation::set_region_base_edge(std::size_t region_index, int edge_index)
{
    if (region_index >= world.regions.size())
    {
        return false;
    }
    auto& region = world.regions[region_index];
    if (region.base_edge_index >= 0)
    {
        return false; // Can choose it once; cannot change!
    }
    if (edge_index < 0 || edge_index > 2)
    {
        return false;
    }
    region.base_edge_index = edge_index;
    generate_region_city_tiles(region_index, 10000.0);
    return true;
}

bool Simulation::activate_city_tile(std::size_t region_index, int tile_id)
{
    if (region_index >= world.regions.size())
    {
        return false;
    }
    auto& region = world.regions[region_index];
    for (auto& tile : region.city_tiles)
    {
        if (tile.id == tile_id)
        {
            tile.is_active = true;
            tile.activated_unix_time = world.game_date.unix_time;
            return true;
        }
    }
    return false;
}

bool Simulation::generate_region_city_tiles(std::size_t region_index, double height_range_m)
{
    if (region_index >= world.regions.size())
    {
        return false;
    }
    auto& region = world.regions[region_index];
    if (region.base_edge_index < 0)
    {
        return false;
    }
    region.city_tiles = build_city_grid_for_region(region, height_range_m);
    return !region.city_tiles.empty();
}

void Simulation::set_game_unix_time(std::int64_t unix_time)
{
	world.game_date = CalendarDate(unix_time);
}

void Simulation::advance_game_day()
{
	world.game_date.advance_day();

	// TODO: daily systems go here.
	// TODO: transaction execution goes here.
	// TODO: solvency/bankruptcy checks go here.
}

void Simulation::advance_game_days(int days)
{
	if (days <= 0)
	{
		return;
	}

	for (int i = 0; i < days; ++i)
	{
		advance_game_day();
	}
}

EntityId Simulation::create_entity(EntityType type,
								   const std::string& public_id,
								   std::int64_t created_unix_time,
								   std::int64_t balance_cents)
{
	EntityStore& es = world.entities;

	if (public_id.empty())
	{
		return EntityId{};
	}

	// Public IDs are reserved forever, even after deactivation.
	if (es.public_id_to_entity.find(public_id) != es.public_id_to_entity.end())
	{
		return EntityId{};
	}

	std::uint64_t slot = 0;
	std::uint64_t generation = 1;

	if (!es.free_slots.empty())
	{
		slot = es.free_slots.back();
		es.free_slots.pop_back();

		const std::size_t slot_index = static_cast<std::size_t>(slot);
		if (es.generations[slot_index] == std::numeric_limits<std::uint64_t>::max())
		{
			return EntityId{};
		}

		es.generations[slot_index] += 1;
		generation = es.generations[slot_index];
	}
	else
	{
		slot = static_cast<std::uint64_t>(es.generations.size());

		es.generations.push_back(generation);
		es.slot_to_index.push_back(kInvalidIndex);
	}

	std::size_t index = 0;
	if (!es.free_indices.empty())
	{
		index = es.free_indices.back();
		es.free_indices.pop_back();

		es.ids[index] = public_id;
		es.types[index] = type;
		es.created_unix_times[index] = created_unix_time;
		es.balances_cents[index] = balance_cents;
		es.active[index] = 1;
		es.index_to_slot[index] = slot;
	}
	else
	{
		index = es.ids.size();

		es.ids.push_back(public_id);
		es.types.push_back(type);
		es.created_unix_times.push_back(created_unix_time);
		es.balances_cents.push_back(balance_cents);
		es.active.push_back(1);
		es.index_to_slot.push_back(slot);
	}

	es.slot_to_index[static_cast<std::size_t>(slot)] = index;

	const EntityId entity{ slot, generation };
	es.public_id_to_entity[public_id] = entity;

	return entity;
}

bool Simulation::deactivate_entity(EntityId entity)
{
	EntityStore& es = world.entities;

	const std::size_t entity_index = resolve_entity_index(entity);
	if (entity_index == kInvalidIndex)
	{
		return false;
	}

	es.active[entity_index] = 0;
	es.slot_to_index[static_cast<std::size_t>(entity.slot)] = kInvalidIndex;

	es.free_slots.push_back(entity.slot);
	es.free_indices.push_back(entity_index);

	return true;
}

bool Simulation::deactivate_entity_by_public_id(const std::string& public_id)
{
	return deactivate_entity(find_entity(public_id));
}

EntityId Simulation::find_entity(const std::string& public_id) const
{
	const EntityStore& es = world.entities;

	const auto it = es.public_id_to_entity.find(public_id);
	if (it == es.public_id_to_entity.end())
	{
		return EntityId{};
	}

	return it->second;
}

std::size_t Simulation::resolve_entity_index(EntityId entity) const
{
	return capitalist::resolve_entity_index(world.entities, entity);
}

std::size_t Simulation::find_entity_index(const std::string& public_id) const
{
	return resolve_entity_index(find_entity(public_id));
}
}
