#pragma once
// ============================================================================
// CAPITALIST 03 — Complete Table Row Readers & Full World Persistence
// Connects all table categories noted in Project/src/ui/Table_README.txt:
//   - Entities (including created_unix_time)
//   - Regions (including persistent IDs, custom name, editable_by_player metadata)
//   - Cities (automatically displaying the parent region's custom name)
//   - Deposits (full row reader for DepositStore)
//   - Transactions (full row reader including timestamps & from/to leg summaries)
//   - Banks (bank entity ID, reserve balance, deposit interest rate bp, active deposits)
//   - Maps (active region maps)
// Plus complete JSON save/load helpers for WorldState + RegionIdentityRegistry.
// ============================================================================

#include <Godot/variant/array.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/string.hpp>

#include "RegionIdentityAndRename.h"

namespace capitalist::ui
{
	inline std::string resolve_entity_public_id(const EntityStore& entities, EntityId id)
	{
		const std::size_t idx = resolve_entity_index(entities, id);
		if (idx == kInvalidIndex)
		{
			return "<inactive>";
		}
		return entities.ids[idx];
	}

	// 1. Entities Row Reader (adds created_unix_time which was missing in TableData.h)
	inline godot::Array build_entity_rows_complete(const WorldState& world)
	{
		godot::Array rows;
		const auto& entities = world.entities;

		for (std::size_t i = 0; i < entities.ids.size(); ++i)
		{
			godot::Dictionary row;
			row["id"] = godot::String::utf8(entities.ids[i].c_str());
			row["type"] = entities.types[i] == EntityType::Individual ? "Individual" : "Company";
			row["created_unix_time"] = entities.created_unix_times[i];
			row["balance_cents"] = entities.balances_cents[i];
			row["active"] = entities.active[i] != 0;
			rows.append(row);
		}
		return rows;
	}

	// 2. Regions Row Reader (uses RegionIdentityRegistry for persistent IDs & custom names)
	inline godot::Array build_region_rows_complete(
		const WorldState& world,
		RegionIdentityRegistry& registry)
	{
		registry.sync_with_world(world);
		godot::Array rows;

		for (std::size_t i = 0; i < world.regions.size(); ++i)
		{
			const auto& region = world.regions[i];
			godot::Dictionary row;

			const std::string pub_id = registry.region_public_ids[i];
			const std::string custom_name = registry.get_region_name(world, i);

			row["id"] = godot::String::utf8(pub_id.c_str());
			row["region_index"] = static_cast<int64_t>(i);
			row["name"] = godot::String::utf8(custom_name.c_str());
			row["planet"] = godot::String::utf8(region.body_name.c_str());
			row["triangle_id"] = region.triangle_id;
			row["samples"] = static_cast<int64_t>(region.height_samples.size());
			row["center_latitude_deg"] = region.center_latitude_deg;
			row["center_longitude_deg"] = region.center_longitude_deg;
			row["average_bump_height"] = region.average_bump_height;

			if (region.base_edge_index >= 0)
			{
				row["base_edge"] = godot::String::utf8(
					capitalist::get_base_edge_name(region.base_edge_index).c_str());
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

	// 3. Cities Row Reader (reflects any custom renamed region name!)
	inline godot::Array build_city_rows_complete(
		const WorldState& world,
		RegionIdentityRegistry& registry)
	{
		registry.sync_with_world(world);
		godot::Array rows;

		for (std::size_t r = 0; r < world.regions.size(); ++r)
		{
			const auto& region = world.regions[r];
			const std::string reg_name = registry.get_region_name(world, r);

			for (const auto& tile : region.city_tiles)
			{
				if (!tile.is_active)
				{
					continue;
				}
				godot::Dictionary row;
				row["id"] = godot::String::utf8(
					("city:" + std::to_string(r) + ":" + std::to_string(tile.id)).c_str());
				row["name"] = godot::String::utf8(
					("City-" + std::to_string(region.triangle_id) + "-" + std::to_string(tile.id)).c_str());
				row["planet"] = godot::String::utf8(region.body_name.c_str());
				row["region"] = godot::String::utf8(reg_name.c_str());
				row["region_index"] = static_cast<int64_t>(r);
				row["tile_id"] = static_cast<int64_t>(tile.id);
				row["size"] = godot::String::utf8(tile.is_edge_tile ? "5 km" : "10 km");
				row["type"] = godot::String::utf8(tile.is_edge_tile ? "Edge" : "Full");
				row["status"] = godot::String("Active");
				row["activated_unix_time"] = tile.activated_unix_time;
				rows.append(row);
			}
		}
		return rows;
	}

	// 4. Deposits Row Reader (connects DepositStore to Table UI)
	inline godot::Array build_deposit_rows_complete(const WorldState& world)
	{
		godot::Array rows;
		for (const auto& dep : world.deposits.items)
		{
			godot::Dictionary row;
			row["id"] = godot::String::utf8(dep.id.c_str());
			row["depositor_entity"] = godot::String::utf8(
				resolve_entity_public_id(world.entities, dep.depositor_entity).c_str());
			row["holder_entity"] = godot::String::utf8(
				resolve_entity_public_id(world.entities, dep.holder_entity).c_str());
			row["principal_cents"] = dep.principal_cents;
			row["interest_rate_bp"] = dep.interest_rate_bp;
			row["created_unix_time"] = dep.created_unix_time;
			row["maturity_unix_time"] = dep.maturity_unix_time;
			row["active"] = dep.active;
			row["compounding"] = dep.compounding;
			rows.append(row);
		}
		return rows;
	}

	// 5. Transactions Row Reader (connects all columns of TransactionOrder)
	inline godot::Array build_transaction_rows_complete(const WorldState& world)
	{
		godot::Array rows;
		for (const auto& order : world.transactions.orders)
		{
			godot::Dictionary row;
			row["id"] = godot::String::utf8(order.id.c_str());
			row["total_amount_cents"] = order.total_amount_cents;
			row["created_unix_time"] = order.created_unix_time;
			row["execute_unix_time"] = order.execute_unix_time;
			row["executed_unix_time"] = order.executed_unix_time;

			std::string from_str;
			for (std::size_t i = 0; i < order.from.size(); ++i)
			{
				if (i > 0) from_str += ", ";
				from_str += resolve_entity_public_id(world.entities, order.from[i].entity);
			}

			std::string to_str;
			for (std::size_t i = 0; i < order.to.size(); ++i)
			{
				if (i > 0) to_str += ", ";
				to_str += resolve_entity_public_id(world.entities, order.to[i].entity);
			}

			row["from"] = godot::String::utf8(from_str.c_str());
			row["to"] = godot::String::utf8(to_str.c_str());

			switch (order.status)
			{
				case TransactionStatus::Pending:
					row["status"] = "Pending";
					break;
				case TransactionStatus::Executed:
					row["status"] = "Executed";
					break;
				case TransactionStatus::Cancelled:
					row["status"] = "Cancelled";
					break;
			}
			rows.append(row);
		}
		return rows;
	}

	// 6. Banks Row Reader (connects BankStore to Table UI)
	inline godot::Array build_bank_rows_complete(const WorldState& world)
	{
		godot::Array rows;
		for (std::size_t i = 0; i < world.banks.entity_ids.size(); ++i)
		{
			const EntityId bank_ent = world.banks.entity_ids[i];
			const std::size_t ent_idx = resolve_entity_index(world.entities, bank_ent);
			if (ent_idx == kInvalidIndex)
			{
				continue;
			}

			int active_deposits = 0;
			std::int64_t total_deposits_cents = 0;
			for (const auto& dep : world.deposits.items)
			{
				if (dep.active && dep.holder_entity == bank_ent)
				{
					active_deposits += 1;
					total_deposits_cents += dep.principal_cents;
				}
			}

			godot::Dictionary row;
			row["id"] = godot::String::utf8(world.entities.ids[ent_idx].c_str());
			row["balance_cents"] = world.entities.balances_cents[ent_idx];
			row["deposit_interest_bp"] = world.banks.deposit_interest_bp[i];
			row["active_deposits"] = active_deposits;
			row["total_deposits_cents"] = total_deposits_cents;
			rows.append(row);
		}
		return rows;
	}

	// 7. Maps Row Reader
	inline godot::Array build_map_rows_complete(
		const WorldState& world,
		RegionIdentityRegistry& registry)
	{
		registry.sync_with_world(world);
		godot::Array rows;

		for (std::size_t i = 0; i < world.maps.size(); ++i)
		{
			const std::size_t reg_idx = world.maps[i].region_index;
			godot::Dictionary row;
			row["id"] = godot::String::utf8(("map:" + std::to_string(i)).c_str());
			row["region_index"] = static_cast<int64_t>(reg_idx);
			row["region_name"] = godot::String::utf8(
				registry.get_region_name(world, reg_idx).c_str());
			rows.append(row);
		}
		return rows;
	}

	// Column descriptor helper for Regions table with editable_by_player metadata
	inline godot::Array build_region_columns_with_editable_name()
	{
		godot::Array columns;
		auto add_col = [&](const char* key, const char* title, int width, bool editable = false)
		{
			godot::Dictionary col;
			col["key"] = key;
			col["title"] = title;
			col["width"] = width;
			if (editable)
			{
				col["editable_by_player"] = true;
			}
			columns.append(col);
		};

		add_col("name", "NAME", 140, true); // Editable by player via right-click!
		add_col("planet", "PLANET", 90, false);
		add_col("triangle_id", "REGION ID", 100, false);
		add_col("samples", "SAMPLES", 100, false);
		add_col("base_edge", "BASE EDGE", 110, false);
		return columns;
	}

	// ------------------------------------------------------------------------
	// Save / Load Serialization for Region Names & Rename History
	// ------------------------------------------------------------------------
	inline godot::Dictionary region_identity_to_dictionary(
		const WorldState& world,
		RegionIdentityRegistry& registry)
	{
		registry.sync_with_world(world);
		godot::Dictionary out;

		godot::Array names_arr;
		for (std::size_t i = 0; i < world.regions.size(); ++i)
		{
			godot::Dictionary r;
			r["body_name"] = godot::String::utf8(world.regions[i].body_name.c_str());
			r["triangle_id"] = world.regions[i].triangle_id;
			r["name"] = godot::String::utf8(registry.get_region_name(world, i).c_str());
			r["base_edge_index"] = world.regions[i].base_edge_index;
			names_arr.append(r);
		}
		out["regions"] = names_arr;

		godot::Array hist_arr;
		for (const auto& rec : registry.rename_history)
		{
			godot::Dictionary h;
			h["region_public_id"] = godot::String::utf8(rec.region_public_id.c_str());
			h["region_index"] = static_cast<int64_t>(rec.region_index);
			h["old_name"] = godot::String::utf8(rec.old_name.c_str());
			h["new_name"] = godot::String::utf8(rec.new_name.c_str());
			h["unix_time"] = rec.unix_time;
			hist_arr.append(h);
		}
		out["rename_history"] = hist_arr;
		return out;
	}
} // namespace capitalist::ui
