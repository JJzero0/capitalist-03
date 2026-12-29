#include "src/globe/PlanetRuntime.h"
#include "src/globe/PlanetBakeCache.h"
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

	// Only base-icosahedron face boundary vertices (~30*F + 12) can ever be shared across faces;
	// all interior vertices (~97% of the mesh) are guaranteed unique and bypass hashing completely.
	std::unordered_map<VertexKey, int, VertexKeyHash> lookup;
	lookup.reserve(static_cast<std::size_t>(30 * frequency + 16));

	const int stride = frequency + 1;
	std::vector<int> point_ids(static_cast<std::size_t>(stride) * static_cast<std::size_t>(stride), 0);
	const double inv_freq = 1.0 / static_cast<double>(frequency);

	for (const TriangleIndex& face : base.triangles)
	{
		const Vec3 a = base.vertices[face.a];
		const Vec3 b = base.vertices[face.b];
		const Vec3 c = base.vertices[face.c];

		for (int i = 0; i <= frequency; ++i)
		{
			const int row_off = i * stride;
			const int j_max = frequency - i;
			for (int j = 0; j <= j_max; ++j)
			{
				const int k = j_max - j;

				Vec3 p{
					(a.x * k + b.x * i + c.x * j) * inv_freq,
					(a.y * k + b.y * i + c.y * j) * inv_freq,
					(a.z * k + b.z * i + c.z * j) * inv_freq
				};
				p = normalize_to_radius(p, radius_km);

				if (i == 0 || j == 0 || k == 0)
				{
					point_ids[row_off + j] = add_unique_vertex(grid, lookup, p);
				}
				else
				{
					const int idx = static_cast<int>(grid.vertices.size());
					grid.vertices.push_back(p);
					point_ids[row_off + j] = idx;
				}
			}
		}

		for (int i = 0; i < frequency; ++i)
		{
			const int row0 = i * stride;
			const int row1 = (i + 1) * stride;
			const int j_limit = frequency - i;
			for (int j = 0; j < j_limit; ++j)
			{
				grid.triangles.push_back(TriangleIndex{
					point_ids[row0 + j],
					point_ids[row1 + j],
					point_ids[row0 + j + 1]
				});

				if (j < j_limit - 1)
				{
					grid.triangles.push_back(TriangleIndex{
						point_ids[row1 + j],
						point_ids[row1 + j + 1],
						point_ids[row0 + j + 1]
					});
				}
			}
		}
	}

	return grid;
}

int find_nearest_l2_triangle(const IcoSphereGrid& grid, int frequency, const Vec3& unit_dir)
{
	const int tri_count = static_cast<int>(grid.triangles.size());
	if (tri_count <= 0)
	{
		return -1;
	}

	const Vec3 d = normalize(unit_dir);

	// Precompute the 20 base icosahedron face plane-cone normals once (unit sphere, scale-invariant)
	struct BaseFaceCone
	{
		Vec3 n_bc;
		Vec3 n_ca;
		Vec3 n_ab;
	};
	static const std::vector<BaseFaceCone> kBaseCones = []() {
		const IcoSphereGrid base = make_base_icosahedron(1.0);
		auto cross_v = [](const Vec3& u, const Vec3& v) -> Vec3 {
			return { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
		};
		auto dot_v = [](const Vec3& u, const Vec3& v) -> double {
			return u.x * v.x + u.y * v.y + u.z * v.z;
		};
		std::vector<BaseFaceCone> cones;
		cones.reserve(base.triangles.size());
		for (const auto& f : base.triangles)
		{
			const Vec3& va = base.vertices[f.a];
			const Vec3& vb = base.vertices[f.b];
			const Vec3& vc = base.vertices[f.c];
			Vec3 n_bc = cross_v(vb, vc);
			Vec3 n_ca = cross_v(vc, va);
			Vec3 n_ab = cross_v(va, vb);
			if (dot_v(va, n_bc) < 0.0)
			{
				n_bc = { -n_bc.x, -n_bc.y, -n_bc.z };
				n_ca = { -n_ca.x, -n_ca.y, -n_ca.z };
				n_ab = { -n_ab.x, -n_ab.y, -n_ab.z };
			}
			cones.push_back({ n_bc, n_ca, n_ab });
		}
		return cones;
	}();

	auto dot_v = [](const Vec3& u, const Vec3& v) -> double {
		return u.x * v.x + u.y * v.y + u.z * v.z;
	};

	auto score_tri = [&](int tid) -> double {
		const auto& tri = grid.triangles[static_cast<std::size_t>(tid)];
		const Vec3& a = grid.vertices[static_cast<std::size_t>(tri.a)];
		const Vec3& b = grid.vertices[static_cast<std::size_t>(tri.b)];
		const Vec3& c = grid.vertices[static_cast<std::size_t>(tri.c)];
		const Vec3 ctr = normalize({ a.x + b.x + c.x, a.y + b.y + c.y, a.z + b.z + c.z });
		return dot_v(ctr, d);
	};

	// Fast O(1) geodesic face-cone + local (i,j) neighborhood search for standard icosphere grids
	if (frequency >= 1 && tri_count == 20 * frequency * frequency)
	{
		const int tris_per_face = frequency * frequency;
		int best_id = -1;
		double best_score = -2.0;
		const double margin = std::max(0.08, 2.5 / static_cast<double>(frequency));

		for (int f = 0; f < 20; ++f)
		{
			const BaseFaceCone& cone = kBaseCones[static_cast<std::size_t>(f)];
			const double wa = dot_v(d, cone.n_bc);
			const double wb = dot_v(d, cone.n_ca);
			const double wc = dot_v(d, cone.n_ab);
			const double wsum = wa + wb + wc;
			if (wsum <= 1e-9)
			{
				continue;
			}
			const double inv_sum = 1.0 / wsum;
			const double ba = wa * inv_sum;
			const double bb = wb * inv_sum;
			const double bc = wc * inv_sum;
			if (ba < -margin || bb < -margin || bc < -margin)
			{
				continue;
			}

			const int i_ctr = std::clamp(static_cast<int>(std::lround(bb * frequency)), 0, frequency - 1);
			const int j_ctr = std::clamp(static_cast<int>(std::lround(bc * frequency)), 0, frequency - 1);
			const int i_lo = std::max(0, i_ctr - 2);
			const int i_hi = std::min(frequency - 1, i_ctr + 2);
			const int face_base = f * tris_per_face;

			for (int i = i_lo; i <= i_hi; ++i)
			{
				const int j_limit = frequency - i;
				const int j_c = std::min(j_ctr, j_limit - 1);
				const int j_lo = std::max(0, j_c - 2);
				const int j_hi = std::min(j_limit - 1, j_c + 2);
				const int row_base = face_base + i * (2 * frequency - i);
				for (int j = j_lo; j <= j_hi; ++j)
				{
					const int tid0 = row_base + j * 2;
					const double sc0 = score_tri(tid0);
					if (sc0 > best_score)
					{
						best_score = sc0;
						best_id = tid0;
					}
					if (j < j_limit - 1)
					{
						const int tid1 = tid0 + 1;
						const double sc1 = score_tri(tid1);
						if (sc1 > best_score)
						{
							best_score = sc1;
							best_id = tid1;
						}
					}
				}
			}
		}

		if (best_id >= 0)
		{
			return best_id;
		}
	}

	// Fallback brute-force scan for non-standard grids
	int best_id = -1;
	double best_score = -2.0;
	for (int i = 0; i < tri_count; ++i)
	{
		const double sc = score_tri(i);
		if (sc > best_score)
		{
			best_score = sc;
			best_id = i;
		}
	}
	return best_id;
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
	state.sc_default_sea_level = next_config.surface_sea_level > 0.0 ? next_config.surface_sea_level : 0.5604;
	state.current_l2_stats = calculate_l2_mesh_stats(
		next_config.radius_km,
		next_config.target_l2_side_km
	);
	state.has_current_planet_config = true;
	state.planet_data.reset();
	clear_region_state(state);
	shared_planet_bake_cache().invalidate_all();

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
	const double clamped = std::clamp(sea_level, 0.0, 1.0);
	const bool sea_changed = std::abs(state.committed_sea_level - clamped) > 1e-6;
	state.committed_sea_level = clamped;
	state.current_planet.surface_sea_level = state.committed_sea_level;
	if (state.planet_data)
	{
		const_cast<PlanetData*>(state.planet_data.get())->config.surface_sea_level = state.committed_sea_level;
	}
	if (sea_changed)
	{
		shared_planet_bake_cache().invalidate_all();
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

PlanetBakeCache& shared_planet_bake_cache()
{
	static PlanetBakeCache cache;
	return cache;
}

void set_current_planet_climate_seed(std::uint64_t climate_seed)
{
	PlanetRuntimeState& state = planet_runtime_state();
	ensure_current_planet_config();
	state.current_planet.climate_seed = climate_seed;
	if (state.planet_data)
	{
		const_cast<PlanetData*>(state.planet_data.get())->config.climate_seed = climate_seed;
	}
	shared_planet_bake_cache().invalidate_climate();
}

std::uint64_t current_planet_climate_seed()
{
	ensure_current_planet_config();
	return planet_runtime_state().current_planet.climate_seed;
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
	result.height_samples.reserve(static_cast<std::size_t>((subdivisions + 1) * (subdivisions + 2) / 2));
	const double radius_km = data->config.radius_km;
	const double inv_radius = 1.0 / radius_km;
	const double inv_sub = 1.0 / static_cast<double>(subdivisions);
	const double inv_tau = 1.0 / (2.0 * kPi);
	const double inv_pi = 1.0 / kPi;
	for (int i = 0; i <= subdivisions; ++i)
		for (int j = 0; j <= subdivisions - i; ++j)
		{
			RegionHeightSample sample;
			sample.bary_b = static_cast<double>(i) * inv_sub;
			sample.bary_c = static_cast<double>(j) * inv_sub;
			sample.bary_a = 1.0 - sample.bary_b - sample.bary_c;
			// Radial projection preserves the great-circle triangle boundary, including at the seam/poles.
			const Vec3 raw_pos{
				a.x * sample.bary_a + b.x * sample.bary_b + c.x * sample.bary_c,
				a.y * sample.bary_a + b.y * sample.bary_b + c.y * sample.bary_c,
				a.z * sample.bary_a + b.z * sample.bary_b + c.z * sample.bary_c
			};
			const Vec3 direction = normalize(raw_pos);
			sample.planet_position = Vec3{ direction.x * radius_km, direction.y * radius_km, direction.z * radius_km };
			const auto local = sub(sample.planet_position, result.center);
			sample.local_x_km = dot(local, result.tangent_x);
			sample.local_y_km = dot(local, result.tangent_y);
			sample.local_z_km = dot(local, result.normal);
			(void)inv_radius;
			sample.u = std::atan2(direction.x, direction.z) * inv_tau + 0.5;
			sample.u -= std::floor(sample.u);
			sample.v = 0.5 - std::asin(std::clamp(direction.y, -1.0, 1.0)) * inv_pi;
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
