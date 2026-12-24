#pragma once
// ============================================================================
// CAPITALIST 03 — Persistent PlanetId/RegionId, Region Renaming & Audit Log
// Implements Project/TODO_IDEAS.txt (Work Package 2: Editable Table Fields
// & Region Renaming).
// ============================================================================

#include <cstdint>
#include <cstddef>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#if __has_include("SimulationTypes.h")
#include "SimulationTypes.h"
#elif __has_include("../../Project/src/simulation/SimulationTypes.h")
#include "../../Project/src/simulation/SimulationTypes.h"
#else
#include "src/simulation/SimulationTypes.h"
#endif

namespace capitalist
{
	// ------------------------------------------------------------------------
	// 1. Persistent PlanetId & RegionId Types (Matches EntityId/DepositId style)
	// ------------------------------------------------------------------------
	struct PlanetId
	{
		std::uint64_t slot = 0;
		std::uint64_t generation = 0;
	};

	struct RegionId
	{
		std::uint64_t slot = 0;
		std::uint64_t generation = 0;
	};

	inline bool operator==(PlanetId a, PlanetId b)
	{
		return a.slot == b.slot && a.generation == b.generation;
	}

	inline bool operator!=(PlanetId a, PlanetId b)
	{
		return !(a == b);
	}

	inline bool operator==(RegionId a, RegionId b)
	{
		return a.slot == b.slot && a.generation == b.generation;
	}

	inline bool operator!=(RegionId a, RegionId b)
	{
		return !(a == b);
	}

	// Default region name rule from TODO_IDEAS.txt: "region-<triangle_id>"
	inline std::string make_default_region_name(int triangle_id)
	{
		return "region-" + std::to_string(triangle_id);
	}

	// Stable public ID string for a region on a given body
	inline std::string make_region_public_id(const std::string& body_name, int triangle_id)
	{
		return "reg:" + body_name + ":" + std::to_string(triangle_id);
	}

	inline std::string make_planet_public_id(const std::string& body_name)
	{
		return "plt:" + body_name;
	}

	// ------------------------------------------------------------------------
	// 2. Region Rename History Log Record
	//    Per TODO_IDEAS.txt:
	//    Each successful rename appends a record containing:
	//      - region ID
	//      - old name
	//      - new name
	//      - game timestamp (world.game_date.unix_time)
	// ------------------------------------------------------------------------
	struct RegionRenameRecord
	{
		RegionId region_id{};
		std::string region_public_id;
		std::size_t region_index = kInvalidIndex;
		std::string old_name;
		std::string new_name;
		std::int64_t unix_time = 0;
	};

	// ------------------------------------------------------------------------
	// 3. Name Validation & Normalization
	//    - Trims leading/trailing whitespace
	//    - Rejects empty names or control characters
	//    - Enforces reasonable maximum length (default 64 chars)
	// ------------------------------------------------------------------------
	inline constexpr std::size_t kMaxRegionNameLength = 64;

	inline bool validate_and_normalize_region_name(
		std::string_view raw_name,
		std::string& out_normalized,
		std::string& out_error)
	{
		while (!raw_name.empty() && std::isspace(static_cast<unsigned char>(raw_name.front())))
		{
			raw_name.remove_prefix(1);
		}
		while (!raw_name.empty() && std::isspace(static_cast<unsigned char>(raw_name.back())))
		{
			raw_name.remove_suffix(1);
		}

		if (raw_name.empty())
		{
			out_error = "Region name cannot be empty.";
			return false;
		}

		if (raw_name.size() > kMaxRegionNameLength)
		{
			out_error = "Region name exceeds maximum length (64 characters).";
			return false;
		}

		for (char c : raw_name)
		{
			const unsigned char uc = static_cast<unsigned char>(c);
			if (uc < 32 || uc == 127)
			{
				out_error = "Region name cannot contain control characters.";
				return false;
			}
		}

		out_normalized.assign(raw_name.begin(), raw_name.end());
		out_error.clear();
		return true;
	}

	// ------------------------------------------------------------------------
	// 4. Region Identity & Rename Registry
	//    Can be embedded directly in WorldState or alongside WorldState.
	//    Supports:
	//    - Automatic assignment of PlanetId, RegionId, and default name "region-<triangle_id>"
	//    - rename_region() with validation, no-op skip on identical name, and history log
	//    - Duplicate-aware name lookup (never silently picks one if multiple share a name)
	// ------------------------------------------------------------------------
	enum class RegionNameLookupStatus
	{
		FoundUnique,
		AmbiguousDuplicate,
		NotFound
	};

	struct RegionNameLookupResult
	{
		RegionNameLookupStatus status = RegionNameLookupStatus::NotFound;
		std::size_t unique_region_index = kInvalidIndex;
		std::vector<std::size_t> matching_region_indices;
	};

	struct RegionIdentityRegistry
	{
		std::vector<PlanetId> region_planet_ids;
		std::vector<RegionId> region_ids;
		std::vector<std::string> region_public_ids;
		std::vector<std::string> region_names;

		std::unordered_map<std::string, PlanetId> body_name_to_planet_id;
		std::unordered_map<std::string, std::size_t> public_id_to_region_index;

		std::vector<RegionRenameRecord> rename_history;

		// Synchronizes the registry with world.regions (assigning default names
		// "region-<triangle_id>" and stable IDs to any newly activated regions).
		void sync_with_world(const WorldState& world)
		{
			while (region_names.size() < world.regions.size())
			{
				const std::size_t idx = region_names.size();
				const RegionData& r = world.regions[idx];

				PlanetId pid{};
				auto pit = body_name_to_planet_id.find(r.body_name);
				if (pit != body_name_to_planet_id.end())
				{
					pid = pit->second;
				}
				else
				{
					pid = PlanetId{ static_cast<std::uint64_t>(body_name_to_planet_id.size()), 1ULL };
					body_name_to_planet_id[r.body_name] = pid;
				}

				const RegionId rid{ static_cast<std::uint64_t>(idx), 1ULL };
				const std::string pub_id = make_region_public_id(r.body_name, r.triangle_id);
				const std::string def_name = make_default_region_name(r.triangle_id);

				region_planet_ids.push_back(pid);
				region_ids.push_back(rid);
				region_public_ids.push_back(pub_id);
				region_names.push_back(def_name);
				public_id_to_region_index[pub_id] = idx;
			}
		}

		std::string get_region_name(const WorldState& world, std::size_t region_index) const
		{
			if (region_index < region_names.size() && !region_names[region_index].empty())
			{
				return region_names[region_index];
			}
			if (region_index < world.regions.size())
			{
				return make_default_region_name(world.regions[region_index].triangle_id);
			}
			return "";
		}

		RegionId get_region_id(std::size_t region_index) const
		{
			if (region_index < region_ids.size())
			{
				return region_ids[region_index];
			}
			return RegionId{ static_cast<std::uint64_t>(region_index), 1ULL };
		}

		PlanetId get_planet_id(std::size_t region_index) const
		{
			if (region_index < region_planet_ids.size())
			{
				return region_planet_ids[region_index];
			}
			return PlanetId{ 0ULL, 1ULL };
		}

		// Backend rename entry point per TODO_IDEAS.txt:
		// - Validates region index & new name
		// - Does nothing (returns true, does not log) if normalized name == current name
		// - Updates stored name and records {region_id, old_name, new_name, unix_time}
		bool rename_region(
			const WorldState& world,
			std::size_t region_index,
			std::string_view new_raw_name,
			std::string* out_error = nullptr)
		{
			sync_with_world(world);

			if (region_index >= world.regions.size())
			{
				if (out_error) *out_error = "Invalid region index.";
				return false;
			}

			std::string normalized;
			std::string err;
			if (!validate_and_normalize_region_name(new_raw_name, normalized, err))
			{
				if (out_error) *out_error = err;
				return false;
			}

			const std::string& current_name = region_names[region_index];
			if (normalized == current_name)
			{
				// Unchanged name: do nothing and do not append a redundant rename record
				if (out_error) out_error->clear();
				return true;
			}

			RegionRenameRecord rec;
			rec.region_id = region_ids[region_index];
			rec.region_public_id = region_public_ids[region_index];
			rec.region_index = region_index;
			rec.old_name = current_name;
			rec.new_name = normalized;
			rec.unix_time = world.game_date.unix_time;

			region_names[region_index] = normalized;
			rename_history.push_back(std::move(rec));

			if (out_error) out_error->clear();
			return true;
		}

		// Duplicate-safe name lookup per TODO_IDEAS.txt:
		// Duplicate region names are allowed, so any name-based lookup must detect
		// ambiguity when multiple regions share the same name rather than silently picking one.
		RegionNameLookupResult find_regions_by_name(
			const WorldState& world,
			std::string_view query_name)
		{
			sync_with_world(world);

			RegionNameLookupResult res;
			std::string normalized;
			std::string dummy_err;
			if (!validate_and_normalize_region_name(query_name, normalized, dummy_err))
			{
				return res;
			}

			for (std::size_t i = 0; i < region_names.size(); ++i)
			{
				if (region_names[i] == normalized)
				{
					res.matching_region_indices.push_back(i);
				}
			}

			if (res.matching_region_indices.empty())
			{
				res.status = RegionNameLookupStatus::NotFound;
			}
			else if (res.matching_region_indices.size() == 1)
			{
				res.status = RegionNameLookupStatus::FoundUnique;
				res.unique_region_index = res.matching_region_indices[0];
			}
			else
			{
				res.status = RegionNameLookupStatus::AmbiguousDuplicate;
				res.unique_region_index = kInvalidIndex;
			}

			return res;
		}
	};
} // namespace capitalist
