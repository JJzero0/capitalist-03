#pragma once

#include <Godot/variant/array.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/string.hpp>

#include "src/simulation/SimulationTypes.h"

namespace capitalist::ui
{
	// BEGIN GENERATED TABLE DESCRIPTIONS
inline godot::Array get_table_descriptions()
{
	godot::Array descriptions;
	{
		godot::Dictionary category;
		category["key"] = "entities";
		category["title"] = "Entities";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "id";
			column["title"] = "ID";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "type";
			column["title"] = "TYPE";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "created_unix_time";
			column["title"] = "CREATED UNIX TIME";
			column["width"] = 120;
			column["unit"] = "unix_seconds";
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "balance_cents";
			column["title"] = "BALANCE CENTS";
			column["width"] = 120;
			column["unit"] = "cents";
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "active";
			column["title"] = "ACTIVE";
			column["width"] = 120;
			column["type"] = "bool";
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	{
		godot::Dictionary category;
		category["key"] = "regions";
		category["title"] = "Regions";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "planet";
			column["title"] = "PLANET";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "sample_subdivisions";
			column["title"] = "SAMPLE SUBDIVISIONS";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "body_name";
			column["title"] = "BODY NAME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "triangle_id";
			column["title"] = "TRIANGLE ID";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "vertex_a";
			column["title"] = "VERTEX A";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "vertex_b";
			column["title"] = "VERTEX B";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "vertex_c";
			column["title"] = "VERTEX C";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "planet_a";
			column["title"] = "PLANET A";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "planet_b";
			column["title"] = "PLANET B";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "planet_c";
			column["title"] = "PLANET C";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "center";
			column["title"] = "CENTER";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "normal";
			column["title"] = "NORMAL";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "tangent_x";
			column["title"] = "TANGENT X";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "tangent_y";
			column["title"] = "TANGENT Y";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "center_latitude_deg";
			column["title"] = "CENTER LATITUDE DEG";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "center_longitude_deg";
			column["title"] = "CENTER LONGITUDE DEG";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "average_bump_height";
			column["title"] = "AVERAGE BUMP HEIGHT";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "height_samples";
			column["title"] = "HEIGHT SAMPLES";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "base_edge";
			column["title"] = "BASE EDGE";
			column["width"] = 120;
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	{
		godot::Dictionary category;
		category["key"] = "maps";
		category["title"] = "Maps";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "region_index";
			column["title"] = "REGION INDEX";
			column["width"] = 120;
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	{
		godot::Dictionary category;
		category["key"] = "deposits";
		category["title"] = "Deposits";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "self";
			column["title"] = "SELF";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "id";
			column["title"] = "ID";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "depositor_entity";
			column["title"] = "DEPOSITOR ENTITY";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "holder_entity";
			column["title"] = "HOLDER ENTITY";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "principal_cents";
			column["title"] = "PRINCIPAL CENTS";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "interest_rate_bp";
			column["title"] = "INTEREST RATE BP";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "created_unix_time";
			column["title"] = "CREATED UNIX TIME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "maturity_unix_time";
			column["title"] = "MATURITY UNIX TIME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "active";
			column["title"] = "ACTIVE";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "compounding";
			column["title"] = "COMPOUNDING";
			column["width"] = 120;
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	{
		godot::Dictionary category;
		category["key"] = "transactions";
		category["title"] = "Transactions";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "self";
			column["title"] = "SELF";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "id";
			column["title"] = "ID";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "total_amount_cents";
			column["title"] = "TOTAL AMOUNT CENTS";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "created_unix_time";
			column["title"] = "CREATED UNIX TIME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "execute_unix_time";
			column["title"] = "EXECUTE UNIX TIME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "executed_unix_time";
			column["title"] = "EXECUTED UNIX TIME";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "from";
			column["title"] = "FROM";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "to";
			column["title"] = "TO";
			column["width"] = 120;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "status";
			column["title"] = "STATUS";
			column["width"] = 120;
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	{
		godot::Dictionary category;
		category["key"] = "cities";
		category["title"] = "Cities";
		godot::Array columns;
		{
			godot::Dictionary column;
			column["key"] = "name";
			column["title"] = "CITY TILE";
			column["width"] = 140;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "planet";
			column["title"] = "PLANET";
			column["width"] = 90;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "region";
			column["title"] = "REGION";
			column["width"] = 110;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "size";
			column["title"] = "SIZE";
			column["width"] = 90;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "type";
			column["title"] = "TYPE";
			column["width"] = 90;
			columns.append(column);
		}
		{
			godot::Dictionary column;
			column["key"] = "status";
			column["title"] = "STATUS";
			column["width"] = 90;
			columns.append(column);
		}
		category["columns"] = columns;
		descriptions.append(category);
	}
	return descriptions;
}
// END GENERATED TABLE DESCRIPTIONS
inline godot::Array build_entity_rows(const WorldState& world)
{
	godot::Array rows;
	const auto& entities = world.entities;

	for (std::size_t i = 0; i < entities.ids.size(); ++i)
	{
		godot::Dictionary row;

		row["id"] = godot::String::utf8(entities.ids[i].c_str());
		row["type"] = entities.types[i] == EntityType::Individual
			? "Individual" : "Company";
		row["balance_cents"] = entities.balances_cents[i];
		row["active"] = entities.active[i] != 0;

		rows.append(row);
	}

	return rows;
}

inline godot::Array build_city_rows(const WorldState& world)
{
	godot::Array rows;
	for (std::size_t r = 0; r < world.regions.size(); ++r)
	{
		const auto& region = world.regions[r];
		for (const auto& tile : region.city_tiles)
		{
			if (!tile.is_active)
			{
				continue;
			}
			godot::Dictionary row;
			row["id"] = godot::String::utf8(
				("city:" + std::to_string(r) + ":" + std::to_string(tile.id)).c_str()
			);
			row["name"] = godot::String::utf8(
				("City-" + std::to_string(region.triangle_id) + "-" + std::to_string(tile.id)).c_str()
			);
			row["planet"] = godot::String::utf8(region.body_name.c_str());
			row["region"] = godot::String::utf8(
				("region-" + std::to_string(region.triangle_id)).c_str()
			);
			row["region_index"] = static_cast<int64_t>(r);
			row["tile_id"] = static_cast<int64_t>(tile.id);
			row["size"] = godot::String::utf8(tile.is_edge_tile ? "5 km" : "10 km");
			row["type"] = godot::String::utf8(tile.is_edge_tile ? "Edge" : "Full");
			row["status"] = godot::String("Active");
			rows.append(row);
		}
	}
	return rows;
}

}
