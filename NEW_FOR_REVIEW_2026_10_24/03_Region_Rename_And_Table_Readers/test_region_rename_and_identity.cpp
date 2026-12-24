#include "RegionIdentityAndRename.h"
#include <iostream>

using namespace capitalist;

static int tests_run = 0;
static int tests_passed = 0;

void check(bool cond, const char* msg)
{
	++tests_run;
	if (cond)
	{
		++tests_passed;
	}
	else
	{
		std::cerr << "[FAIL] " << msg << "\n";
	}
}

int main()
{
	std::cout << "=== Testing RegionIdentityAndRename.h (TODO_IDEAS Work Package 2) ===\n";

	WorldState world;
	world.game_date = CalendarDate(-61375624918LL); // 30/01/0025

	RegionData r0;
	r0.body_name = "A2";
	r0.triangle_id = 12;

	RegionData r1;
	r1.body_name = "A2";
	r1.triangle_id = 47;

	world.regions.push_back(r0);
	world.regions.push_back(r1);

	RegionIdentityRegistry reg;
	reg.sync_with_world(world);

	// 1. Default names and stable IDs
	check(reg.get_region_name(world, 0) == "region-12", "Default name for triangle 12 is 'region-12'");
	check(reg.get_region_name(world, 1) == "region-47", "Default name for triangle 47 is 'region-47'");
	check(reg.get_planet_id(0) == reg.get_planet_id(1), "Both regions on body A2 share the same PlanetId");
	check(reg.get_region_id(0) != reg.get_region_id(1), "Each region has a distinct RegionId");

	// 2. Rename validation & whitespace trimming
	std::string err;
	check(!reg.rename_region(world, 0, "   ", &err), "Reject empty/whitespace-only region name");
	check(!reg.rename_region(world, 0, "Bad\nName", &err), "Reject control characters in region name");

	// 3. No-op when renaming to identical name
	check(reg.rename_region(world, 0, "  region-12  ", &err), "Renaming to same name succeeds as no-op");
	check(reg.rename_history.empty(), "No rename record appended when name is unchanged");

	// 4. Valid rename logs history with old_name, new_name, and game unix_time
	check(reg.rename_region(world, 0, "  Sector 12 Basin  ", &err), "Rename region 0 to 'Sector 12 Basin'");
	check(reg.get_region_name(world, 0) == "Sector 12 Basin", "Trimmed custom name stored properly");
	check(reg.rename_history.size() == 1, "1 rename history record created");
	check(reg.rename_history[0].old_name == "region-12" &&
		  reg.rename_history[0].new_name == "Sector 12 Basin" &&
		  reg.rename_history[0].unix_time == -61375624918LL,
		  "Rename record captures old_name, new_name, and unix_time");

	// 5. Duplicate region names allowed, but lookup detects ambiguity per TODO_IDEAS.txt
	auto lookup_unique = reg.find_regions_by_name(world, "Sector 12 Basin");
	check(lookup_unique.status == RegionNameLookupStatus::FoundUnique &&
		  lookup_unique.unique_region_index == 0,
		  "Unique name lookup resolves to region 0");

	world.game_date.advance_day();
	check(reg.rename_region(world, 1, "Sector 12 Basin", &err), "Duplicate region name is allowed on region 1");
	auto lookup_dup = reg.find_regions_by_name(world, "Sector 12 Basin");
	check(lookup_dup.status == RegionNameLookupStatus::AmbiguousDuplicate &&
		  lookup_dup.matching_region_indices.size() == 2,
		  "Lookup of duplicate name returns AmbiguousDuplicate with both matching indices instead of silently picking one");

	std::cout << "Passed " << tests_passed << " / " << tests_run << " assertions.\n";
	return (tests_passed == tests_run) ? 0 : 1;
}
