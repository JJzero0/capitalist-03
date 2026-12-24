#pragma once

#include <cstdint>
#include <cstddef>
#include <string>

#include "src/simulation/SimulationTypes.h"

namespace capitalist
{
struct Simulation
{
	WorldState world;

	int activate_region(const RegionData& candidate);
	bool set_region_base_edge(std::size_t region_index, int edge_index);
	bool activate_city_tile(std::size_t region_index, int tile_id);
	bool generate_region_city_tiles(std::size_t region_index, double height_range_m = 10000.0);

	void set_game_unix_time(std::int64_t unix_time);
	void advance_game_day();
	void advance_game_days(int days);

	EntityId create_entity(EntityType type,
						   const std::string& public_id,
						   std::int64_t created_unix_time,
						   std::int64_t balance_cents);

	bool deactivate_entity(EntityId entity);
	bool deactivate_entity_by_public_id(const std::string& public_id);

	EntityId find_entity(const std::string& public_id) const;
	std::size_t resolve_entity_index(EntityId entity) const;
	std::size_t find_entity_index(const std::string& public_id) const;
};
// Shared session service used by the UI and globe activation adapter.
Simulation& session_simulation();
}
