#pragma once

#include "src/simulation/Persistence.h"

#include <cstdio>
#include <string>

#if CAPITALIST_HAS_GODOT_IO
#include <Godot/classes/file_access.hpp>
#include <Godot/variant/string.hpp>
#endif

namespace capitalist
{
struct SaveManager
{
	std::string save_directory = "user://saves/";
	std::string current_save_path = "user://saves/quicksave.json";

	const std::string& get_current_save_path() const
	{
		return current_save_path;
	}

#if CAPITALIST_HAS_GODOT_IO
	godot::String get_current_save_path_godot() const
	{
		return godot::String::utf8(current_save_path.c_str());
	}

	std::string generate_next_save_path() const
	{
		for (int index = 1; index < 100000; ++index)
		{
			char name_buf[64];
			std::snprintf(name_buf, sizeof(name_buf), "save_%03d.json", index);
			const std::string candidate = save_directory + name_buf;
			const godot::String candidate_godot = godot::String::utf8(candidate.c_str());
			if (!godot::FileAccess::file_exists(candidate_godot))
			{
				return candidate;
			}
		}
		return save_directory + "save_overflow.json";
	}

	bool save_current(WorldState& world)
	{
		return save_world_to_json(world, get_current_save_path_godot());
	}

	bool save_as_new(WorldState& world)
	{
		const std::string new_path = generate_next_save_path();
		const godot::String new_path_godot = godot::String::utf8(new_path.c_str());
		if (!save_world_to_json(world, new_path_godot))
		{
			return false;
		}
		current_save_path = new_path;
		return true;
	}

	bool load(const godot::String& path, WorldState& out_world)
	{
		const bool ok = load_world_from_json(path, out_world);
		if (!ok)
		{
			return false;
		}

		current_save_path = path.utf8().get_data();
		return true;
	}
#endif
};
} // namespace capitalist
