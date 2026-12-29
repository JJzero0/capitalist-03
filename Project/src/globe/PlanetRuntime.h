#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include <functional>
#include "src/simulation/SimulationTypes.h"

namespace capitalist::planet
{
struct BodyInfo;

using TriangleRegionSample = capitalist::RegionHeightSample;

// Staging value; activation copies it into simulation-owned RegionData.
struct RegionCandidate : capitalist::RegionData {};

struct PlanetRuntimeState
{
	bool has_current_planet_config = false;
	PlanetConfig current_planet;
	PlanetMeshStats current_l2_stats;

	int selected_l2_triangle_revision = 0;
	std::vector<int> selected_l2_triangle_ids;

	bool has_selected_region_candidate = false;
	RegionCandidate selected_region_candidate;
	std::shared_ptr<const PlanetData> planet_data;

	bool is_sea_level_committed = false;
	double committed_sea_level = 0.5604;
	double sc_default_sea_level = 0.5604;
};

Vec3 normalize(Vec3 v);

IcoSphereGrid make_base_icosahedron(double radius_km);
IcoSphereGrid make_icosphere_grid(double radius_km, int frequency);
// Exact O(1) geodesic L2 triangle lookup matching brute-force argmax(dot(unit_center, unit_dir)).
int find_nearest_l2_triangle(const IcoSphereGrid& grid, int frequency, const Vec3& unit_dir);

PlanetRuntimeState& planet_runtime_state();

PlanetMeshStats calculate_l2_mesh_stats(double radius_km, double target_side_km);
bool set_current_planet_config(const PlanetConfig& config);
bool set_current_planet_from_body(const BodyInfo& body,
								  double target_l2_side_km,
								  const std::string& bump_texture_path);
bool has_current_planet_config();
const PlanetConfig& current_planet_config();
const PlanetMeshStats& current_l2_mesh_stats();
const IcoSphereGrid& current_l2_grid();

bool is_sea_level_committed();
void commit_sea_level(double sea_level);
double committed_sea_level();
double default_sc_sea_level();
bool can_uncommit_sea_level();
void uncommit_sea_level();
void set_current_planet_climate_seed(std::uint64_t climate_seed);
std::uint64_t current_planet_climate_seed();

int selected_l2_triangle_revision();
const std::vector<int>& selected_l2_triangle_ids();
bool is_l2_triangle_selected(int triangle_id);
void clear_l2_triangle_selection();
void set_single_l2_triangle_selection(int triangle_id);
bool toggle_l2_triangle_selection(int triangle_id);

bool is_valid_region_candidate(const RegionCandidate& candidate);
void set_selected_region_candidate(const RegionCandidate& candidate);
const RegionCandidate* selected_region_candidate();

int find_active_region_index(const std::string& body_name, int triangle_id);
int activate_region_candidate(const RegionCandidate& candidate);
int activate_selected_region_candidate();

const std::vector<RegionData>& active_regions();
void set_region_river_portals(int region_index, const std::vector<SavedRiverPortal>& portals);
void clear_active_regions();
std::shared_ptr<const PlanetData> current_planet_data();
// Height callback receives equirectangular UVs. Empty/invalid input fails closed.
RegionCandidate sample_region_candidate(std::shared_ptr<const PlanetData> planet,
	int triangle_id, int subdivisions, const std::function<double(double, double)>& height);

}
