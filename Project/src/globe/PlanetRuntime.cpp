#include "src/globe/PlanetRuntime.h"
#include "src/globe/SCBodyReader.h"
#include "src/simulation/Simulation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace capitalist::planet
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr const char* kDefaultBumpTexturePath = "res://assets/0.6 atm/surface_bump.png";

struct VertexKey
{
	std::int64_t x = 0;
	std::int64_t y = 0;
	std::int64_t z = 0;

	bool operator==(const VertexKey& other) const
	{
		return x == other.x && y == other.y && z == other.z;
	}
};

struct VertexKeyHash
{
	std::size_t operator()(const VertexKey& key) const
	{
		const std::size_t h1 = std::hash<std::int64_t>{}(key.x);
		const std::size_t h2 = std::hash<std::int64_t>{}(key.y);
		const std::size_t h3 = std::hash<std::int64_t>{}(key.z);

		return h1 ^ (h2 << 1) ^ (h3 << 2);
	}
};

PlanetRuntimeState g_runtime_state;

void ensure_current_planet_config();

VertexKey make_vertex_key(const Vec3& v)
{
	const double scale = 1000000.0;

	return VertexKey{
		static_cast<std::int64_t>(std::llround(v.x * scale)),
		static_cast<std::int64_t>(std::llround(v.y * scale)),
		static_cast<std::int64_t>(std::llround(v.z * scale))
	};
}

Vec3 add(Vec3 a, Vec3 b)
{
	return Vec3{
		a.x + b.x,
		a.y + b.y,
		a.z + b.z
	};
}

Vec3 multiply(Vec3 v, double value)
{
	return Vec3{
		v.x * value,
		v.y * value,
		v.z * value
	};
}

Vec3 normalize_to_radius(Vec3 v, double radius_km)
{
	v = normalize(v);

	return Vec3{
		v.x * radius_km,
		v.y * radius_km,
		v.z * radius_km
	};
}

int add_unique_vertex(IcoSphereGrid& grid,
					  std::unordered_map<VertexKey, int, VertexKeyHash>& lookup,
					  const Vec3& vertex)
{
	const VertexKey key = make_vertex_key(vertex);

	const auto found = lookup.find(key);
	if (found != lookup.end())
	{
		return found->second;
	}

	const int index = static_cast<int>(grid.vertices.size());
	grid.vertices.push_back(vertex);
	lookup[key] = index;
	return index;
}

void clear_region_state(PlanetRuntimeState& state)
{
	state.selected_l2_triangle_revision += 1;
	state.selected_l2_triangle_ids.clear();
	state.has_selected_region_candidate = false;
	state.selected_region_candidate = RegionCandidate{};

}

void ensure_current_planet_config()
{
	if (g_runtime_state.has_current_planet_config)
	{
		return;
	}

	set_current_planet_config(PlanetConfig{});
}
}

Vec3 normalize(Vec3 v)
{
	const double length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);

	if (length <= 0.0)
	{
		return Vec3{};
	}

	return Vec3{
		v.x / length,
		v.y / length,
		v.z / length
	};
}

IcoSphereGrid make_base_icosahedron(double radius_km)
{
	const double t = (1.0 + std::sqrt(5.0)) / 2.0;

	std::vector<Vec3> raw_vertices = {
		{-1.0,  t,    0.0},
		{ 1.0,  t,    0.0},
		{-1.0, -t,    0.0},
		{ 1.0, -t,    0.0},

		{ 0.0, -1.0,  t},
		{ 0.0,  1.0,  t},
		{ 0.0, -1.0, -t},
		{ 0.0,  1.0, -t},

		{ t,    0.0, -1.0},
		{ t,    0.0,  1.0},
		{-t,    0.0, -1.0},
		{-t,    0.0,  1.0}
	};

	for (Vec3& vertex : raw_vertices)
	{
		vertex = normalize(vertex);
		vertex.x *= radius_km;
		vertex.y *= radius_km;
		vertex.z *= radius_km;
	}

	std::vector<TriangleIndex> faces = {
		{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
		{1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
		{3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
		{4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}
	};

	IcoSphereGrid grid;
	grid.vertices = raw_vertices;
	grid.triangles = faces;
	return grid;
}

IcoSphereGrid make_icosphere_grid(double radius_km, int frequency)
{
	if (frequency < 1)
	{
		frequency = 1;
	}

	const IcoSphereGrid base = make_base_icosahedron(radius_km);

	IcoSphereGrid grid;
	grid.vertices.reserve(10 * frequency * frequency + 2);
	grid.triangles.reserve(20 * frequency * frequency);

	std::unordered_map<VertexKey, int, VertexKeyHash> lookup;
	lookup.reserve(20 * frequency * frequency);

	for (const TriangleIndex& face : base.triangles)
	{
		const Vec3 a = base.vertices[face.a];
		const Vec3 b = base.vertices[face.b];
		const Vec3 c = base.vertices[face.c];

		std::vector<std::vector<int>> point_ids;
		point_ids.resize(frequency + 1);

		for (int i = 0; i <= frequency; ++i)
		{
			point_ids[i].resize(frequency - i + 1);

			for (int j = 0; j <= frequency - i; ++j)
			{
				const int k = frequency - i - j;

				Vec3 p = add(
					add(multiply(a, static_cast<double>(k)),
						multiply(b, static_cast<double>(i))),
					multiply(c, static_cast<double>(j))
				);

				p = multiply(p, 1.0 / static_cast<double>(frequency));
				p = normalize_to_radius(p, radius_km);

				point_ids[i][j] = add_unique_vertex(grid, lookup, p);
			}
		}

		for (int i = 0; i < frequency; ++i)
		{
			for (int j = 0; j < frequency - i; ++j)
			{
				grid.triangles.push_back(TriangleIndex{
					point_ids[i][j],
					point_ids[i + 1][j],
					point_ids[i][j + 1]
				});

				if (i + j < frequency - 1)
				{
					grid.triangles.push_back(TriangleIndex{
						point_ids[i + 1][j],
						point_ids[i + 1][j + 1],
						point_ids[i][j + 1]
					});
				}
			}
		}
	}

	return grid;
}

PlanetMeshStats calculate_l2_mesh_stats(double radius_km, double target_side_km)
{
	PlanetMeshStats stats;

	const double safe_radius_km = radius_km > 0.0 ? radius_km : 1.0;
	const double safe_target_side_km =
		target_side_km > 0.0 ? target_side_km : 100.0;

	stats.planet_area_km2 = 4.0 * kPi * safe_radius_km * safe_radius_km;
	stats.target_triangle_area_km2 =
		(std::sqrt(3.0) / 4.0) * safe_target_side_km * safe_target_side_km;
	stats.ideal_triangle_count =
		stats.planet_area_km2 / stats.target_triangle_area_km2;
	stats.frequency = static_cast<int>(
		std::ceil(std::sqrt(stats.ideal_triangle_count / 20.0))
	);

	if (stats.frequency < 1)
	{
		stats.frequency = 1;
	}

	stats.actual_triangle_count = 20 * stats.frequency * stats.frequency;
	return stats;
}

bool set_current_planet_config(const PlanetConfig& config)
{
	if (!std::isfinite(config.radius_km) || config.radius_km <= 0.0 ||
		!std::isfinite(config.target_l2_side_km))
	{
		return false;
	}

	PlanetConfig next_config = config;

	if (next_config.body_name.empty())
	{
		next_config.body_name = "Unnamed";
	}

	if (next_config.target_l2_side_km <= 0.0)
	{
		next_config.target_l2_side_km = 100.0;
	}

	if (next_config.bump_texture_path.empty())
	{
		next_config.bump_texture_path = kDefaultBumpTexturePath;
	}

	PlanetRuntimeState& state = planet_runtime_state();
	state.current_planet = next_config;
	state.sc_default_sea_level = next_config.surface_sea_level > 0.0 ? next_config.surface_sea_level : 0.559;
	state.current_l2_stats = calculate_l2_mesh_stats(
		next_config.radius_km,
		next_config.target_l2_side_km
	);
	state.has_current_planet_config = true;
	state.planet_data.reset();
	clear_region_state(state);

	return true;
}

bool set_current_planet_from_body(const BodyInfo& body,
								  double target_l2_side_km,
								  const std::string& bump_texture_path)
{
	if (!body.found || body.radius_km <= 0.0)
	{
		return false;
	}

	PlanetConfig config;
	config.object_type = body.object_type;
	config.body_name = body.name;
	config.parent_body = body.parent_body;
	config.body_class = body.body_class;
	config.radius_km = body.radius_km;
	config.target_l2_side_km = target_l2_side_km;
	config.mass_earth = body.mass_earth;
	config.rotation_period_hours = body.rotation_period_hours;
	config.obliquity_deg = body.obliquity_deg;
	config.atmosphere_pressure = body.atmosphere_pressure;
	config.atmosphere_density = body.atmosphere_density;
	config.surface_sea_level = body.surface_sea_level;
	config.surface_humidity = body.surface_humidity;
	config.has_atmosphere = body.has_atmosphere;
	config.has_ocean = body.has_ocean;
	config.has_life = body.has_life;
	config.bump_texture_path = bump_texture_path;

	return set_current_planet_config(config);
}

bool has_current_planet_config()
{
	return planet_runtime_state().has_current_planet_config;
}

const PlanetConfig& current_planet_config()
{
	ensure_current_planet_config();
	return planet_runtime_state().current_planet;
}

const PlanetMeshStats& current_l2_mesh_stats()
{
	ensure_current_planet_config();
	return planet_runtime_state().current_l2_stats;
}

const IcoSphereGrid& current_l2_grid()
{
	return current_planet_data()->l2_grid;
}

bool is_sea_level_committed()
{
	return planet_runtime_state().is_sea_level_committed;
}

void commit_sea_level(double sea_level)
{
	PlanetRuntimeState& state = planet_runtime_state();
	state.is_sea_level_committed = true;
	state.committed_sea_level = std::clamp(sea_level, 0.0, 1.0);
	state.current_planet.surface_sea_level = state.committed_sea_level;
	if (state.planet_data)
	{
		const_cast<PlanetData*>(state.planet_data.get())->config.surface_sea_level = state.committed_sea_level;
	}
}

double committed_sea_level()
{
	return planet_runtime_state().committed_sea_level;
}

double default_sc_sea_level()
{
	return planet_runtime_state().sc_default_sea_level;
}

bool can_uncommit_sea_level()
{
	return true;
}

void uncommit_sea_level()
{
	planet_runtime_state().is_sea_level_committed = false;
}

int selected_l2_triangle_revision()
{
	return planet_runtime_state().selected_l2_triangle_revision;
}

const std::vector<int>& selected_l2_triangle_ids()
{
	return planet_runtime_state().selected_l2_triangle_ids;
}

bool is_l2_triangle_selected(int triangle_id)
{
	const std::vector<int>& selected_ids = selected_l2_triangle_ids();
	return std::find(selected_ids.begin(), selected_ids.end(), triangle_id) !=
		selected_ids.end();
}

void clear_l2_triangle_selection()
{
	PlanetRuntimeState& state = planet_runtime_state();

	if (state.selected_l2_triangle_ids.empty())
	{
		return;
	}

	state.selected_l2_triangle_ids.clear();
	state.selected_l2_triangle_revision += 1;
}

void set_single_l2_triangle_selection(int triangle_id)
{
	PlanetRuntimeState& state = planet_runtime_state();

	if (triangle_id < 0)
	{
		clear_l2_triangle_selection();
		return;
	}

	if (state.selected_l2_triangle_ids.size() == 1 &&
		state.selected_l2_triangle_ids[0] == triangle_id)
	{
		return;
	}

	state.selected_l2_triangle_ids.clear();
	state.selected_l2_triangle_ids.push_back(triangle_id);
	state.selected_l2_triangle_revision += 1;
}

bool toggle_l2_triangle_selection(int triangle_id)
{
	if (triangle_id < 0)
	{
		return false;
	}

	PlanetRuntimeState& state = planet_runtime_state();
	std::vector<int>& selected_ids = state.selected_l2_triangle_ids;

	const auto found =
		std::find(selected_ids.begin(), selected_ids.end(), triangle_id);

	if (found != selected_ids.end())
	{
		selected_ids.erase(found);
		state.selected_l2_triangle_revision += 1;
		return false;
	}

	selected_ids.push_back(triangle_id);
	state.selected_l2_triangle_revision += 1;
	return true;
}

PlanetRuntimeState& planet_runtime_state()
{
	return g_runtime_state;
}

bool is_valid_region_candidate(const RegionCandidate& candidate)
{
	return candidate.planet && candidate.triangle_id >= 0 &&
		candidate.triangle_id < static_cast<int>(candidate.planet->l2_grid.triangles.size()) &&
		candidate.body_name == candidate.planet->config.body_name && !candidate.height_samples.empty();
}

void set_selected_region_candidate(const RegionCandidate& candidate)
{
	PlanetRuntimeState& state = planet_runtime_state();
	state.selected_region_candidate = candidate;
	state.has_selected_region_candidate = is_valid_region_candidate(candidate);
}

const RegionCandidate* selected_region_candidate()
{
	const PlanetRuntimeState& state = planet_runtime_state();
	if (!state.has_selected_region_candidate)
	{
		return nullptr;
	}

	return &state.selected_region_candidate;
}

int find_active_region_index(const std::string& body_name, int triangle_id)
{
	const auto& regions = active_regions();
	for (std::size_t i = 0; i < regions.size(); ++i)
		if (regions[i].body_name == body_name && regions[i].triangle_id == triangle_id)
			return static_cast<int>(i);
	return -1;
}

int activate_region_candidate(const RegionCandidate& candidate)
{
	if (!is_sea_level_committed()) return -1;
	if (!is_valid_region_candidate(candidate) || candidate.planet != current_planet_data()) return -1;
	return session_simulation().activate_region(candidate);
}

int activate_selected_region_candidate()
{
	const RegionCandidate* candidate = selected_region_candidate();
	if (!candidate)
	{
		return -1;
	}

	return activate_region_candidate(*candidate);
}

const std::vector<RegionData>& active_regions()
{
	return session_simulation().world.regions;
}

void set_region_river_portals(int region_index, const std::vector<SavedRiverPortal>& portals)
{
	auto& regions = session_simulation().world.regions;
	if (region_index < 0 || region_index >= static_cast<int>(regions.size()))
	{
		return;
	}
	regions[static_cast<std::size_t>(region_index)].river_portals = portals;
	regions[static_cast<std::size_t>(region_index)].river_portals_baked = true;
}

void clear_active_regions()
{
	session_simulation().world.regions.clear();
	clear_region_state(planet_runtime_state());
}

std::shared_ptr<const PlanetData> current_planet_data()
{
	auto& state = planet_runtime_state();
	ensure_current_planet_config();
	if (!state.planet_data)
	{
		auto data = std::make_shared<PlanetData>();
		data->config = current_planet_config();
		data->l2_stats = current_l2_mesh_stats();
		data->l2_grid = make_icosphere_grid(data->config.radius_km, data->l2_stats.frequency);
		state.planet_data = std::move(data);
	}
	return state.planet_data;
}

RegionCandidate sample_region_candidate(std::shared_ptr<const PlanetData> data,
	int triangle_id, int subdivisions, const std::function<double(double, double)>& height)
{
	RegionCandidate result;
	// Preparation is deliberately bounded; heavy terrain generation needs chunking.
	if (!data || !height || subdivisions < 1 || subdivisions > 256 || triangle_id < 0 ||
		triangle_id >= static_cast<int>(data->l2_grid.triangles.size())) return result;
	const auto& grid = data->l2_grid;
	const auto tri = grid.triangles[triangle_id];
	for (int index : {tri.a, tri.b, tri.c})
		if (index < 0 || index >= static_cast<int>(grid.vertices.size())) return result;
	const auto sub = [](Vec3 a, Vec3 b) { return Vec3{a.x-b.x, a.y-b.y, a.z-b.z}; };
	const auto dot = [](Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; };
	const auto cross = [](Vec3 a, Vec3 b) {
		return Vec3{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
	};
	result.planet = data;
	result.body_name = data->config.body_name;
	result.triangle_id = triangle_id;
	result.vertex_a = tri.a; result.vertex_b = tri.b; result.vertex_c = tri.c;
	result.planet_a = grid.vertices[tri.a];
	result.planet_b = grid.vertices[tri.b];
	result.planet_c = grid.vertices[tri.c];
	const auto a = result.planet_a, b = result.planet_b, c = result.planet_c;
	result.normal = normalize(add(add(a, b), c));
	result.center = multiply(result.normal, data->config.radius_km);
	const auto edge = sub(b, a);
	result.tangent_x = normalize(sub(edge, multiply(result.normal, dot(edge, result.normal))));
	result.tangent_y = normalize(cross(result.normal, result.tangent_x));
	if (dot(result.tangent_y, result.tangent_y) < 0.5 ||
		std::abs(dot(cross(sub(b,a), sub(c,a)), result.normal)) < 1e-12) return {};
	result.center_latitude_deg = std::asin(std::clamp(result.normal.y, -1.0, 1.0)) * 180.0 / kPi;
	result.center_longitude_deg = std::atan2(result.normal.x, result.normal.z) * 180.0 / kPi;
	result.sample_subdivisions = subdivisions;
	result.height_samples.reserve((subdivisions + 1) * (subdivisions + 2) / 2);
	for (int i = 0; i <= subdivisions; ++i)
		for (int j = 0; j <= subdivisions - i; ++j)
		{
			RegionHeightSample sample;
			sample.bary_b = static_cast<double>(i) / subdivisions;
			sample.bary_c = static_cast<double>(j) / subdivisions;
			sample.bary_a = 1.0 - sample.bary_b - sample.bary_c;
			// Radial projection preserves the great-circle triangle boundary, including at the seam/poles.
			sample.planet_position = normalize_to_radius(add(add(multiply(a, sample.bary_a),
				multiply(b, sample.bary_b)), multiply(c, sample.bary_c)), data->config.radius_km);
			const auto local = sub(sample.planet_position, result.center);
			sample.local_x_km = dot(local, result.tangent_x);
			sample.local_y_km = dot(local, result.tangent_y);
			sample.local_z_km = dot(local, result.normal);
			const auto direction = normalize(sample.planet_position);
			sample.u = std::atan2(direction.x, direction.z) / (2.0*kPi) + 0.5;
			sample.u -= std::floor(sample.u);
			sample.v = 0.5 - std::asin(std::clamp(direction.y, -1.0, 1.0)) / kPi;
			sample.bump_height = height(sample.u, sample.v);
			if (!std::isfinite(sample.bump_height) || sample.bump_height < 0.0 || sample.bump_height > 1.0)
				return {};
			result.average_bump_height += sample.bump_height;
			result.height_samples.push_back(sample);
		}
	result.average_bump_height /= result.height_samples.size();
	return result;
}
}
