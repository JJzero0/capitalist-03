#pragma once

#include <Godot/variant/array.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/string.hpp>

#include "src/simulation/SimulationTypes.h"

namespace capitalist::ui
{
inline godot::Array build_region_rows(const WorldState& world)
{
	godot::Array rows;

	for (std::size_t i = 0; i < world.regions.size(); ++i)
	{
		const auto& region = world.regions[i];
		godot::Dictionary row;

		row["id"] = godot::String::utf8(
			("region:" + std::to_string(i)).c_str()
		);
		row["region_index"] = static_cast<int64_t>(i);
		row["name"] = godot::String::utf8(
			("region-" + std::to_string(region.triangle_id)).c_str()
		);
		row["planet"] = godot::String::utf8(region.body_name.c_str());
		row["triangle_id"] = region.triangle_id;
		row["samples"] = static_cast<int64_t>(region.height_samples.size());

		if (region.base_edge_index >= 0)
		{
			row["base_edge"] = godot::String::utf8(
				capitalist::get_base_edge_name(region.base_edge_index).c_str()
			);
		}
		else
		{
			row["base_edge"] = godot::String("Choose");
		}
		row["base_edge_chosen"] = region.base_edge_index >= 0;
		row["base_edge_index"] = static_cast<int64_t>(region.base_edge_index);

		rows.append(row);
	}

	return rows;
}
}
