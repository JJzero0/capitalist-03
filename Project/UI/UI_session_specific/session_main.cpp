#include <Godot/godot.hpp>
#include <Godot/classes/control.hpp>
#include <Godot/classes/label.hpp>
#include <Godot/classes/input_event.hpp>
#include <Godot/classes/button.hpp>
#include <Godot/classes/input.hpp>
#include <Godot/classes/viewport.hpp>
#include <Godot/classes/v_box_container.hpp>
#include <Godot/classes/resource_loader.hpp>
#include <Godot/classes/packed_scene.hpp>
#include <Godot/variant/node_path.hpp>
#include <Godot/variant/array.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/packed_vector3_array.hpp>
#include <Godot/variant/packed_int32_array.hpp>
#include <Godot/variant/packed_float32_array.hpp>
#include <Godot/classes/window.hpp>
#include <Godot/classes/project_settings.hpp>
#include <Godot/classes/dir_access.hpp>
#include <Godot/variant/callable.hpp>
#include <JenovaSDK.h>


//C++ added libraries
#include <algorithm>
#include <string>
#include <random>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <unordered_map>

// Simulation includes
#include <src/simulation/Simulation.h>
#include <src/simulation/IDGeneration.h>
#include <src/simulation/Scheduler.h>
#include <src/simulation/Money.h>
#include <src/simulation/Persistence.h>
#include <src/simulation/SaveManager.h>
#include <src/Region/RegionTerrain.h>
#include <src/Region/RegionTerrainField.h>
#include <src/Region/RegionRivers.h>
#include <src/Region/RegionCityGrid.h>
#include <src/core/ParallelFor.h>
#include <src/globe/PlanetBakeCache.h>
#include <src/globe/PlanetRuntime.h>
#include <src/globe/SCBodyReader.h>
#include <src/ui/TableData.h>
#include <src/Region/RegionTableData.h>

// Namespaces
using namespace godot;
using namespace jenova::sdk;
using namespace capitalist;

static constexpr bool kDebugUI = false;


static Control* root_node = nullptr;
static Control* clock_node = nullptr;

static Ref<PackedScene> table_scene;
static int table_spawn_count = 0;

static Ref<PackedScene> globe_window_scene;
static int globe_spawn_count = 0;

static std::random_device rd;
static std::mt19937_64 rng(rd());

static std::uniform_int_distribution<std::int64_t> balance_dist(0, 1000000);

static capitalist::Simulation& sim = capitalist::session_simulation();
static capitalist::Scheduler scheduler;

static bool warp_active = false;
static std::int64_t warp_days_remaining = 0;
static constexpr double kWarpFrameBudgetSeconds = 0.008;

static constexpr std::int64_t GameUnixTime = -376945315200LL; // 30/01/00025 HE (~9975 BCE)
static constexpr const char* DefaultPlanetFolder = "res://assets/0.6 atm";
static constexpr const char* DefaultPlanetName = "A2";
static constexpr double CampaignPlanetL2SideKm = 100.0;

static capitalist::SaveManager save_manager;
static bool has_unsaved_changes = true;
static std::uint64_t state_revision = 1;
static std::string loaded_planet_folder;
static std::string loaded_planet_body;

namespace
{
struct ErodedFieldCacheEntry
{
	std::uint64_t key = 0;
	capitalist::ErodedRegionField field;
	std::vector<capitalist::RegionRiverPolyline> rivers;
};
static std::unordered_map<int, ErodedFieldCacheEntry> g_eroded_field_cache;
static constexpr std::size_t kMaxErodedFieldCacheEntries = 8;

inline void clear_eroded_field_cache()
{
	g_eroded_field_cache.clear();
}

inline bool bake_current_planet_for_session()
{
	const auto data = capitalist::planet::current_planet_data();
	if (!data)
	{
		return false;
	}
	const double active_sea = capitalist::planet::is_sea_level_committed()
		? capitalist::planet::committed_sea_level()
		: (data->config.surface_sea_level > 0.0 ? data->config.surface_sea_level : capitalist::planet::default_sc_sea_level());

	double nav_ms = 0.0;
	bool nav_cached = false;
	std::string cache_path;
	const bool nav_ok = capitalist::planet::ensure_shared_nav_graph_baked(
		active_sea, nullptr, nullptr, &nav_ms, &nav_cached, &cache_path);

	double clim_ms = 0.0;
	bool clim_rebuilt = false;
	const bool clim_ok = nav_ok && capitalist::planet::ensure_shared_climate_baked(
		active_sea, nullptr, nullptr, &clim_ms, &clim_rebuilt);

	if (clim_ok)
	{
		const auto& cf = capitalist::planet::shared_planet_bake_cache().climate_field;
		Output(
			"Session planet pre-baked: %s (%d tris, sea=%.5f, seed=%llu | nav=%.1f ms [%s], climate=%.1f ms)",
			cf.body_name.c_str(),
			cf.triangle_count,
			active_sea,
			static_cast<unsigned long long>(cf.profile.input_climate_seed),
			nav_ms,
			nav_cached ? "cached" : "baked",
			clim_ms
		);
	}
	else
	{
		Output("Session planet pre-bake skipped/incomplete for %s (nav=%d, climate=%d)",
			data->config.body_name.c_str(), nav_ok ? 1 : 0, clim_ok ? 1 : 0);
	}
	return clim_ok;
}

inline Color sample_elevation_color_cpp(float h, float sea_lvl)
{
	const Color kOceanDeep(0.035f, 0.094f, 0.200f, 1.0f);
	const Color kOceanMid(0.090f, 0.320f, 0.550f, 1.0f);
	const Color kOceanShallow(0.250f, 0.720f, 0.850f, 1.0f);
	const Color kLandBeach(0.820f, 0.740f, 0.440f, 1.0f);
	const Color kLandCoast(0.380f, 0.560f, 0.200f, 1.0f);
	const Color kLandPlains(0.440f, 0.620f, 0.280f, 1.0f);
	const Color kLandFoothills(0.680f, 0.580f, 0.320f, 1.0f);
	const Color kLandMountains(0.480f, 0.320f, 0.200f, 1.0f);
	const Color kLandAlpine(0.380f, 0.380f, 0.420f, 1.0f);
	const Color kLandSnow(0.950f, 0.970f, 1.000f, 1.0f);

	auto lerp_c = [](const Color& a, const Color& b, float t) -> Color {
		return Color(
			a.r + (b.r - a.r) * t,
			a.g + (b.g - a.g) * t,
			a.b + (b.b - a.b) * t,
			1.0f);
	};

	if (h < sea_lvl)
	{
		const float denom = sea_lvl > 0.0001f ? sea_lvl : 0.0001f;
		const float depth_ratio = std::clamp(h / denom, 0.0f, 1.0f);
		if (depth_ratio < 0.60f)
		{
			return lerp_c(kOceanDeep, kOceanMid, depth_ratio * (1.0f / 0.60f));
		}
		return lerp_c(kOceanMid, kOceanShallow, (depth_ratio - 0.60f) * (1.0f / 0.40f));
	}
	const float elev_range = (1.0f - sea_lvl) > 0.0001f ? (1.0f - sea_lvl) : 0.0001f;
	const float elev_ratio = std::clamp((h - sea_lvl) / elev_range, 0.0f, 1.0f);
	if (elev_ratio < 0.0035f)
	{
		return lerp_c(kLandBeach, kLandCoast, elev_ratio * (1.0f / 0.0035f));
	}
	if (elev_ratio < 0.06f)
	{
		return lerp_c(kLandCoast, kLandPlains, (elev_ratio - 0.0035f) * (1.0f / (0.06f - 0.0035f)));
	}
	if (elev_ratio < 0.28f)
	{
		return lerp_c(kLandPlains, kLandFoothills, (elev_ratio - 0.06f) * (1.0f / (0.28f - 0.06f)));
	}
	if (elev_ratio < 0.55f)
	{
		return lerp_c(kLandFoothills, kLandMountains, (elev_ratio - 0.28f) * (1.0f / (0.55f - 0.28f)));
	}
	if (elev_ratio < 0.82f)
	{
		return lerp_c(kLandMountains, kLandAlpine, (elev_ratio - 0.55f) * (1.0f / (0.82f - 0.55f)));
	}
	return lerp_c(kLandAlpine, kLandSnow, (elev_ratio - 0.82f) * (1.0f / (1.0f - 0.82f)));
}

inline PackedColorArray build_elevation_colors(const std::vector<double>& height_factors, double sea_level)
{
	const int64_t count = static_cast<int64_t>(height_factors.size());
	PackedColorArray colors;
	colors.resize(count);
	Color* cptr = colors.ptrw();
	const float sea_f = static_cast<float>(sea_level);
	capitalist::parallel_for_range(static_cast<std::size_t>(count), 4096, [&](std::size_t begin, std::size_t end) {
		for (std::size_t i = begin; i < end; ++i)
		{
			cptr[static_cast<int64_t>(i)] = sample_elevation_color_cpp(static_cast<float>(height_factors[i]), sea_f);
		}
	});
	return colors;
}

inline void fill_eroded_mesh_arrays(
	const capitalist::RegionErodedMesh& eroded,
	double sea_level,
	PackedVector3Array& vertices,
	PackedVector3Array& normals,
	PackedVector2Array& uvs,
	PackedFloat32Array& height_factors,
	PackedColorArray& colors)
{
	const auto& mesh = eroded.mesh;
	const int64_t vcount = static_cast<int64_t>(mesh.vertices.size());
	vertices.resize(vcount);
	normals.resize(vcount);
	uvs.resize(vcount);
	height_factors.resize(vcount);
	colors.resize(vcount);

	Vector3* vptr = vertices.ptrw();
	Vector3* nptr = normals.ptrw();
	Vector2* uptr = uvs.ptrw();
	float* hfptr = height_factors.ptrw();
	Color* cptr = colors.ptrw();
	const float sea_f = static_cast<float>(sea_level);

	capitalist::parallel_for_range(static_cast<std::size_t>(vcount), 4096, [&](std::size_t begin, std::size_t end) {
		for (std::size_t idx = begin; idx < end; ++idx)
		{
			const int64_t i = static_cast<int64_t>(idx);
			const auto& v = mesh.vertices[idx];
			const auto& nm = mesh.normals[idx];
			const float hf = static_cast<float>(mesh.height_factors[idx]);
			vptr[i] = Vector3(static_cast<real_t>(v.x), static_cast<real_t>(v.y), static_cast<real_t>(v.z));
			nptr[i] = Vector3(static_cast<real_t>(nm.x), static_cast<real_t>(nm.y), static_cast<real_t>(nm.z));
			uptr[i] = Vector2(eroded.uv_x[idx], eroded.uv_y[idx]);
			hfptr[i] = hf;
			cptr[i] = sample_elevation_color_cpp(hf, sea_f);
		}
	});
}

inline void fill_city_mesh_arrays(
	const capitalist::RegionTerrainMesh& mesh,
	double sea_level,
	PackedVector3Array& vertices,
	PackedVector3Array& normals,
	PackedFloat32Array& height_factors,
	PackedColorArray& colors)
{
	const int64_t vcount = static_cast<int64_t>(mesh.vertices.size());
	vertices.resize(vcount);
	normals.resize(vcount);
	height_factors.resize(vcount);
	colors.resize(vcount);

	Vector3* vptr = vertices.ptrw();
	Vector3* nptr = normals.ptrw();
	float* hfptr = height_factors.ptrw();
	Color* cptr = colors.ptrw();
	const float sea_f = static_cast<float>(sea_level);

	capitalist::parallel_for_range(static_cast<std::size_t>(vcount), 4096, [&](std::size_t begin, std::size_t end) {
		for (std::size_t idx = begin; idx < end; ++idx)
		{
			const int64_t i = static_cast<int64_t>(idx);
			const auto& v = mesh.vertices[idx];
			const auto& nm = mesh.normals[idx];
			const float hf = static_cast<float>(mesh.height_factors[idx]);
			vptr[i] = Vector3(static_cast<real_t>(v.x), static_cast<real_t>(v.y), static_cast<real_t>(v.z));
			nptr[i] = Vector3(static_cast<real_t>(nm.x), static_cast<real_t>(nm.y), static_cast<real_t>(nm.z));
			hfptr[i] = hf;
			cptr[i] = sample_elevation_color_cpp(hf, sea_f);
		}
	});
}

inline PackedVector2Array build_grid_uvs(int divs, int64_t expected_count)
{
	PackedVector2Array uvs;
	if (divs <= 0)
	{
		return uvs;
	}
	const int stride = divs + 1;
	if (static_cast<int64_t>(stride) * static_cast<int64_t>(stride) != expected_count)
	{
		return uvs;
	}
	uvs.resize(expected_count);
	Vector2* uptr = uvs.ptrw();
	const float inv_divs = 1.0f / static_cast<float>(divs);
	for (int j = 0; j < stride; ++j)
	{
		const float v_frac = static_cast<float>(j) * inv_divs;
		const int64_t row_offset = static_cast<int64_t>(j) * stride;
		for (int i = 0; i < stride; ++i)
		{
			uptr[row_offset + i] = Vector2(static_cast<float>(i) * inv_divs, v_frac);
		}
	}
	return uvs;
}
} // anonymous namespace

// Jenova Script Block Start
JENOVA_SCRIPT_BEGIN

JENOVA_PROPERTY(NodePath, ClockNode, "");
JENOVA_PROPERTY(String, PlanetFolder, "res://assets/0.6 atm");
JENOVA_PROPERTY(String, PlanetBodyName, "A2");



void update_clock_date()
{
	if (!clock_node)
	{
		return;
	}

	const std::string date = format_date_ddmmyyyy(sim.world.game_date);
	clock_node->call("set_date_text", String::utf8(date.c_str()));
}

void stop_clock_speed()
{
	if (!clock_node)
	{
		return;
	}

	clock_node->call("set_button_toggle_state", 0.0);
	scheduler.reset();
}

void start_warp_days(std::int64_t days)
{
	if (days <= 0)
	{
		return;
	}
	stop_clock_speed();
	scheduler.reset();
	
	warp_active = true;
	warp_days_remaining = days;
}

void cancel_warp()
{
	warp_active = false;
	warp_days_remaining = 0;
	stop_clock_speed();
	scheduler.reset();
	update_clock_date();
}

bool is_warping()
{
	return warp_active;
}

void process_warp()
{
	if (!warp_active)
	{
		return;
	}

	const double frame_start = GetTime();
	int days_advanced = 0;

	while (warp_days_remaining > 0)
	{
		sim.advance_game_day();
		warp_days_remaining -= 1;
		days_advanced += 1;

		if (GetTime() - frame_start >= kWarpFrameBudgetSeconds)
		{
			break;
		}
	}

	if (days_advanced > 0)
	{
		update_clock_date();
	}

	if (warp_days_remaining <= 0)
	{
		warp_active = false;
		warp_days_remaining = 0;
		stop_clock_speed();
		scheduler.reset();
	}

	if (days_advanced > 0)
	{
		has_unsaved_changes = true;
		state_revision += 1;
		if (!warp_active)
		{
			root_node->call("refresh_all_open_ui");
		}
	}
}

double get_state_revision()
{
	return static_cast<double>(state_revision);
}

String get_game_date_text()
{
	const std::string date = format_date_ddmmyyyy(sim.world.game_date);
	return String::utf8(date.c_str());
}

Dictionary get_session_planet_state()
{
	Dictionary state;
	const auto& cfg = capitalist::planet::current_planet_config();
	const auto& stats = capitalist::planet::current_l2_mesh_stats();
	const double committed_lvl = capitalist::planet::is_sea_level_committed()
		? capitalist::planet::committed_sea_level()
		: (cfg.surface_sea_level > 0.0 ? cfg.surface_sea_level : capitalist::planet::default_sc_sea_level());

	state["has_planet"] = capitalist::planet::has_current_planet_config();
	state["body_name"] = String::utf8(cfg.body_name.c_str());
	state["radius_km"] = cfg.radius_km;
	state["sea_level"] = committed_lvl;
	state["sc_default_sea_level"] = capitalist::planet::default_sc_sea_level();
	state["is_sea_level_committed"] = capitalist::planet::is_sea_level_committed();
	state["bump_texture_path"] = String::utf8(cfg.bump_texture_path.c_str());
	state["l2_frequency"] = stats.frequency;
	state["l2_triangle_count"] = stats.actual_triangle_count;
	state["active_region_count"] = static_cast<int>(sim.world.regions.size());
	state["climate_seed"] = String::num_uint64(cfg.climate_seed);
	state["game_save_version"] = sim.world.metadata.game_save_version;
	state["state_revision"] = static_cast<int>(state_revision);
	return state;
}

void refresh_all_open_ui()
{
	update_clock_date();

	if (!root_node)
	{
		return;
	}

	const int child_count = root_node->get_child_count();
	for (int i = 0; i < child_count; ++i)
	{
		Node* child = root_node->get_child(i);
		if (!child || child->is_queued_for_deletion())
		{
			continue;
		}

		Window* win = Object::cast_to<Window>(child);
		if (win && !win->is_visible())
		{
			continue;
		}
		Control* ctrl = Object::cast_to<Control>(child);
		if (ctrl && !ctrl->is_visible())
		{
			continue;
		}

		if (child->has_method("request_backend_data"))
		{
			child->call("request_backend_data");
		}
		if (child->has_method("_initialize_from_planet"))
		{
			child->call("_initialize_from_planet");
			Node* cam = child->find_child("Camera3D", true, false);
			if (cam && cam->has_method("refresh_all_active_region_highlights"))
			{
				cam->call("refresh_all_active_region_highlights");
			}
		}
		if (child->has_method("refresh_from_session"))
		{
			child->call("refresh_from_session");
		}
	}
}

void notify_world_mutated()
{
	has_unsaved_changes = true;
	state_revision += 1;
	refresh_all_open_ui();
}

bool save_game()
{
	const bool ok = save_manager.save_current(sim.world);

	if (ok)
	{
		has_unsaved_changes = false;
		refresh_all_open_ui();
		Output("Game saved to %s", save_manager.get_current_save_path().c_str());
	}
	else
	{
		Output("Game save failed.");
	}
	return ok;
}

bool save_new_game()
{
	const bool ok = save_manager.save_as_new(sim.world);

	if (ok)
	{
		has_unsaved_changes = false;
		refresh_all_open_ui();
		Output("New game save created at %s", save_manager.get_current_save_path().c_str());
	}
	else
	{
		Output("New game save failed.");
	}
	return ok;
}

bool initialize_session(String json_path)
{
	warp_active = false;
	warp_days_remaining = 0;
	stop_clock_speed();
	scheduler.reset();

	const bool ok = save_manager.load(json_path, sim.world);
	if (!ok)
	{
		Output("Load failed: %s", json_path.utf8().get_data());
		return false;
	}

	has_unsaved_changes = false;
	state_revision += 1;
	loaded_planet_folder.clear();
	loaded_planet_body = capitalist::planet::current_planet_config().body_name;
	clear_eroded_field_cache();
	bake_current_planet_for_session();
	refresh_all_open_ui();
	Output("Game loaded from %s (save v%d, climate_seed=%llu)",
		json_path.utf8().get_data(),
		sim.world.metadata.game_save_version,
		static_cast<unsigned long long>(sim.world.metadata.climate_seed));
	return true;
}
void open_globe_window()
{
	if (globe_window_scene.is_null() || !root_node)
	{
		return;
	}

	Node* instance = globe_window_scene->instantiate();
	Window* window = Object::cast_to<Window>(instance);

	if (!window)
	{
		instance->queue_free();
		return;
	}

	window->set("source", root_node);
	root_node->add_child(window);

	window->set_title("Globe");
	window->set_size(Vector2i(1420, 900));
	window->set_position(Vector2i(215 + globe_spawn_count * 24, 52 + globe_spawn_count * 24));
	window->popup();

	globe_spawn_count += 1;
}
Array get_table_catalog()
{
	return capitalist::ui::get_table_descriptions();
}

void refresh_table_data(Variant table_value)
{
	Control* table = Object::cast_to<Control>(table_value);
	if (!table)
	{
		return;
	}

	const String category = table->get("current_category");
	Array rows;

	if (category == "entities")
	{
		rows = capitalist::ui::build_entity_rows(sim.world);
	}
	else if (category == "regions")
	{
		rows = capitalist::ui::build_region_rows(sim.world);
	}
	else if (category == "cities")
	{
		rows = capitalist::ui::build_city_rows(sim.world);
	}
	else if (category == "transactions")
	{
		for (const auto& order : sim.world.transactions.orders)
		{
			Dictionary row;
			row["id"] = String::utf8(order.id.c_str());
			row["total_amount_cents"] = order.total_amount_cents;

			switch (order.status)
			{
				case capitalist::TransactionStatus::Pending:
					row["status"] = "Pending";
					break;
				case capitalist::TransactionStatus::Executed:
					row["status"] = "Executed";
					break;
				case capitalist::TransactionStatus::Cancelled:
					row["status"] = "Cancelled";
					break;
			}

			rows.append(row);
		}
	}

	table->call("set_rows", rows);
}

bool set_region_base_edge(int region_index, int edge_index)
{
	if (region_index < 0)
	{
		return false;
	}
	const bool ok = sim.set_region_base_edge(static_cast<std::size_t>(region_index), edge_index);
	if (ok)
	{
		notify_world_mutated();
	}
	return ok;
}

Dictionary get_region_terrain(int region_index, double height_range_m)
{
	Dictionary result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	const capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	const capitalist::RegionTerrainMesh mesh =
		capitalist::build_region_terrain(region, height_range_m, 1000);
	if (mesh.vertices.empty())
	{
		return result;
	}

	const int64_t vcount = static_cast<int64_t>(mesh.vertices.size());
	PackedVector3Array vertices;
	PackedInt32Array indices;
	PackedFloat32Array height_factors;
	vertices.resize(vcount);
	height_factors.resize(static_cast<int64_t>(mesh.height_factors.size()));
	Vector3* vptr = vertices.ptrw();
	float* hfptr = height_factors.ptrw();
	for (int64_t i = 0; i < vcount; ++i)
	{
		const auto& v = mesh.vertices[static_cast<std::size_t>(i)];
		vptr[i] = Vector3(
			static_cast<real_t>(v.x), static_cast<real_t>(v.y), static_cast<real_t>(v.z));
		hfptr[i] = static_cast<float>(mesh.height_factors[static_cast<std::size_t>(i)]);
	}
	indices.resize(static_cast<int64_t>(mesh.indices.size()));
	static_assert(sizeof(int) == sizeof(int32_t), "Expected 32-bit int indices");
	if (!mesh.indices.empty())
	{
		std::memcpy(indices.ptrw(), mesh.indices.data(), mesh.indices.size() * sizeof(int32_t));
	}

	const double region_sea_level = (region.planet && region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: 0.559;
	PackedColorArray colors = build_elevation_colors(mesh.height_factors, region_sea_level);

	result["vertices"] = vertices;
	result["indices"] = indices;
	result["height_factors"] = height_factors;
	result["colors"] = colors;
	result["triangle_id"] = region.triangle_id;
	result["body_name"] = String::utf8(region.body_name.c_str());
	result["base_edge_index"] = region.base_edge_index;
	result["base_edge_name"] = String::utf8(capitalist::get_base_edge_name(region.base_edge_index).c_str());
	result["sea_level"] = region_sea_level;

	const auto dot = [](capitalist::planet::Vec3 a, capitalist::planet::Vec3 b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	};
	const auto sub = [](capitalist::planet::Vec3 a, capitalist::planet::Vec3 b) {
		return capitalist::planet::Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
	};
	const auto local = [&](capitalist::planet::Vec3 p) {
		const auto d = sub(p, region.center);
		return capitalist::planet::Vec3{dot(d, region.tangent_x), dot(d, region.normal), dot(d, region.tangent_y)};
	};
	const capitalist::planet::Vec3 corners[3] = {
		local(region.planet_a), local(region.planet_b), local(region.planet_c)
	};

	result["corner_a"] = Vector3(
		static_cast<real_t>(corners[0].x * 1000.0),
		static_cast<real_t>(corners[0].y * 1000.0),
		static_cast<real_t>(-corners[0].z * 1000.0)
	);
	result["corner_b"] = Vector3(
		static_cast<real_t>(corners[1].x * 1000.0),
		static_cast<real_t>(corners[1].y * 1000.0),
		static_cast<real_t>(-corners[1].z * 1000.0)
	);
	result["corner_c"] = Vector3(
		static_cast<real_t>(corners[2].x * 1000.0),
		static_cast<real_t>(corners[2].y * 1000.0),
		static_cast<real_t>(-corners[2].z * 1000.0)
	);

	const capitalist::planet::Vec3 north_pole{0.0, 1.0, 0.0};
	const double n_dot = dot(north_pole, region.normal);
	capitalist::planet::Vec3 north_tan{
		north_pole.x - n_dot * region.normal.x,
		north_pole.y - n_dot * region.normal.y,
		north_pole.z - n_dot * region.normal.z
	};
	const double north_len = std::sqrt(dot(north_tan, north_tan));
	if (north_len > 1e-6)
	{
		north_tan.x /= north_len;
		north_tan.y /= north_len;
		north_tan.z /= north_len;
		const double ndx = dot(north_tan, region.tangent_x);
		const double ndz = -dot(north_tan, region.tangent_y);
		Vector3 north_dir(
			static_cast<real_t>(ndx),
			0.0f,
			static_cast<real_t>(ndz)
		);
		result["north_direction"] = north_dir.normalized();
	}
	else
	{
		result["north_direction"] = Vector3(0.0f, 0.0f, -1.0f);
	}

	return result;
}

namespace
{
std::vector<capitalist::RegionRiverPortal> parse_river_portals(Array raw_portals)
{
	std::vector<capitalist::RegionRiverPortal> portals;
	portals.reserve(static_cast<std::size_t>(raw_portals.size()));
	for (int64_t i = 0; i < raw_portals.size(); ++i)
	{
		Variant item = raw_portals[i];
		if (item.get_type() != Variant::DICTIONARY) continue;
		Dictionary d = item;
		capitalist::RegionRiverPortal p;
		p.edge_index = static_cast<int>(int64_t(d.get("edge_index", 0)));
		p.t = static_cast<double>(d.get("t", 0.5));
		p.is_incoming = static_cast<bool>(d.get("is_incoming", false));
		p.flow = static_cast<uint32_t>(std::max<int64_t>(1, int64_t(d.get("flow", 1))));
		p.tier = static_cast<int>(int64_t(d.get("tier", 1)));
		portals.push_back(p);
	}
	return portals;
}

std::vector<capitalist::RegionRiverPortal> resolve_region_portals(
	const capitalist::RegionData& region,
	Array raw_portals)
{
	if (region.river_portals_baked)
	{
		std::vector<capitalist::RegionRiverPortal> out;
		out.reserve(region.river_portals.size());
		for (const auto& sp : region.river_portals)
		{
			capitalist::RegionRiverPortal p;
			p.edge_index = sp.edge_index;
			p.t = sp.t;
			p.is_incoming = sp.is_incoming;
			p.flow = sp.flow;
			p.tier = sp.tier;
			out.push_back(p);
		}
		return out;
	}
	return parse_river_portals(raw_portals);
}

std::uint64_t hash_eroded_field_key(
	const capitalist::RegionData& region,
	double height_range_m,
	double erosion_strength,
	const std::vector<capitalist::RegionRiverPortal>& portals)
{
	std::uint64_t h = 14695981039346656037ull;
	auto mix = [&](std::uint64_t v) {
		h ^= v;
		h *= 1099511628211ull;
	};
	for (unsigned char c : region.body_name)
	{
		mix(static_cast<std::uint64_t>(c));
	}
	const double sea_level = (region.planet && region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: 0.559;
	mix(static_cast<std::uint64_t>(std::llround(sea_level * 100000.0)));
	mix(static_cast<std::uint64_t>(region.triangle_id));
	mix(static_cast<std::uint64_t>(region.sample_subdivisions));
	mix(static_cast<std::uint64_t>(std::llround(height_range_m * 10.0)));
	mix(static_cast<std::uint64_t>(std::llround(erosion_strength * 1000.0)));
	mix(static_cast<std::uint64_t>(portals.size()));
	for (const auto& p : portals)
	{
		mix(static_cast<std::uint64_t>(p.edge_index));
		mix(static_cast<std::uint64_t>(std::llround(p.t * 10000.0)));
		mix(static_cast<std::uint64_t>(p.is_incoming ? 1 : 0));
		mix(static_cast<std::uint64_t>(p.flow));
	}
	return h;
}

const ErodedFieldCacheEntry& get_or_build_eroded_entry(
	int region_index,
	const capitalist::RegionData& region,
	double height_range_m,
	const std::vector<capitalist::RegionRiverPortal>& portals,
	double erosion_strength)
{
	const std::uint64_t key = hash_eroded_field_key(region, height_range_m, erosion_strength, portals);
	auto it = g_eroded_field_cache.find(region_index);
	if (it != g_eroded_field_cache.end() && it->second.key == key && it->second.field.valid)
	{
		return it->second;
	}
	if (it == g_eroded_field_cache.end() && g_eroded_field_cache.size() >= kMaxErodedFieldCacheEntries)
	{
		g_eroded_field_cache.clear();
	}
	ErodedFieldCacheEntry entry;
	entry.key = key;
	entry.rivers = capitalist::build_region_rivers(region, height_range_m, portals);
	entry.field = capitalist::build_eroded_region_field(region, height_range_m, entry.rivers, erosion_strength, 1.0);
	auto [inserted_it, _] = g_eroded_field_cache.insert_or_assign(region_index, std::move(entry));
	return inserted_it->second;
}

const capitalist::ErodedRegionField& get_or_build_eroded_field(
	int region_index,
	const capitalist::RegionData& region,
	double height_range_m,
	const std::vector<capitalist::RegionRiverPortal>& portals,
	double erosion_strength)
{
	return get_or_build_eroded_entry(region_index, region, height_range_m, portals, erosion_strength).field;
}
} // anonymous namespace

Dictionary get_region_terrain_eroded(int region_index, double height_range_m, Array raw_portals, double erosion_strength)
{
	Dictionary result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	const capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	const auto portals = resolve_region_portals(region, raw_portals);
	const auto& field = get_or_build_eroded_field(region_index, region, height_range_m, portals, erosion_strength);
	if (!field.valid)
	{
		return result;
	}

	const capitalist::RegionErodedMesh eroded =
		capitalist::build_region_terrain_eroded(region, field, 720, 512);
	const auto& mesh = eroded.mesh;
	if (mesh.vertices.empty())
	{
		return result;
	}

	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array uvs;
	PackedInt32Array indices;
	PackedFloat32Array height_factors;
	PackedColorArray colors;
	fill_eroded_mesh_arrays(eroded, field.sea_level, vertices, normals, uvs, height_factors, colors);
	indices.resize(static_cast<int64_t>(mesh.indices.size()));
	if (!mesh.indices.empty())
	{
		std::memcpy(indices.ptrw(), mesh.indices.data(), mesh.indices.size() * sizeof(int32_t));
	}

	PackedByteArray normal_bytes;
	normal_bytes.resize(static_cast<int64_t>(eroded.normal_rgb.size()));
	if (!eroded.normal_rgb.empty())
	{
		memcpy(normal_bytes.ptrw(), eroded.normal_rgb.data(), eroded.normal_rgb.size());
	}
	PackedByteArray erosion_bytes;
	erosion_bytes.resize(static_cast<int64_t>(eroded.erosion_rgba.size()));
	if (!eroded.erosion_rgba.empty())
	{
		memcpy(erosion_bytes.ptrw(), eroded.erosion_rgba.data(), eroded.erosion_rgba.size());
	}

	result["vertices"] = vertices;
	result["normals"] = normals;
	result["uvs"] = uvs;
	result["indices"] = indices;
	result["height_factors"] = height_factors;
	result["colors"] = colors;
	result["map_res"] = eroded.map_res;
	result["normal_rgb"] = normal_bytes;
	result["erosion_rgba"] = erosion_bytes;
	result["edge_cells_10m"] = eroded.edge_cells_10m;
	result["triangle_id"] = region.triangle_id;
	result["body_name"] = String::utf8(region.body_name.c_str());
	result["base_edge_index"] = region.base_edge_index;
	result["base_edge_name"] = String::utf8(capitalist::get_base_edge_name(region.base_edge_index).c_str());
	result["sea_level"] = field.sea_level;

	result["corner_a"] = Vector3(static_cast<real_t>(field.corners[0].x * 1000.0), static_cast<real_t>(field.corners[0].y * 1000.0), static_cast<real_t>(-field.corners[0].z * 1000.0));
	result["corner_b"] = Vector3(static_cast<real_t>(field.corners[1].x * 1000.0), static_cast<real_t>(field.corners[1].y * 1000.0), static_cast<real_t>(-field.corners[1].z * 1000.0));
	result["corner_c"] = Vector3(static_cast<real_t>(field.corners[2].x * 1000.0), static_cast<real_t>(field.corners[2].y * 1000.0), static_cast<real_t>(-field.corners[2].z * 1000.0));

	const auto dot = [](capitalist::planet::Vec3 a, capitalist::planet::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const capitalist::planet::Vec3 north_pole{0.0, 1.0, 0.0};
	const double n_dot = dot(north_pole, region.normal);
	capitalist::planet::Vec3 north_tan{
		north_pole.x - n_dot * region.normal.x,
		north_pole.y - n_dot * region.normal.y,
		north_pole.z - n_dot * region.normal.z
	};
	const double north_len = std::sqrt(dot(north_tan, north_tan));
	if (north_len > 1e-6)
	{
		Vector3 north_dir(
			static_cast<real_t>(dot(north_tan, region.tangent_x) / north_len),
			0.0f,
			static_cast<real_t>(-dot(north_tan, region.tangent_y) / north_len));
		result["north_direction"] = north_dir.normalized();
	}
	else
	{
		result["north_direction"] = Vector3(0.0f, 0.0f, -1.0f);
	}
	return result;
}

Array get_region_rivers_seated(int region_index, double height_range_m, Array raw_portals, double erosion_strength)
{
	Array result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}
	const capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	const auto portals = resolve_region_portals(region, raw_portals);
	const auto& entry = get_or_build_eroded_entry(region_index, region, height_range_m, portals, erosion_strength);
	const auto& field = entry.field;
	const auto& polylines = entry.rivers;
	for (const auto& poly : polylines)
	{
		const double y_lift = (poly.tier >= 3) ? 32.0 : ((poly.tier == 2) ? 24.0 : 18.0);
		PackedVector3Array pts;
		pts.resize(static_cast<int64_t>(poly.points.size()));
		Vector3* pptr = pts.ptrw();
		for (std::size_t k = 0; k < poly.points.size(); ++k)
		{
			const auto& v = poly.points[k];
			double y = v.y;
			if (field.valid)
			{
				y = field.sample_y_only(v.x, v.z) + y_lift;
			}
			pptr[k] = Vector3(static_cast<real_t>(v.x), static_cast<real_t>(y), static_cast<real_t>(v.z));
		}
		Dictionary entry_dict;
		entry_dict["points"] = pts;
		entry_dict["tier"] = poly.tier;
		entry_dict["width_m"] = poly.width_m;
		result.append(entry_dict);
	}
	return result;
}

Array get_region_rivers(int region_index, double height_range_m, Array raw_portals)
{
	Array result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	const capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	const auto portals = resolve_region_portals(region, raw_portals);

	const auto polylines = capitalist::build_region_rivers(region, height_range_m, portals);
	for (const auto& poly : polylines)
	{
		PackedVector3Array pts;
		pts.resize(static_cast<int64_t>(poly.points.size()));
		Vector3* pptr = pts.ptrw();
		for (std::size_t k = 0; k < poly.points.size(); ++k)
		{
			const auto& v = poly.points[k];
			pptr[k] = Vector3(
				static_cast<real_t>(v.x), static_cast<real_t>(v.y), static_cast<real_t>(v.z));
		}
		Dictionary entry;
		entry["points"] = pts;
		entry["tier"] = poly.tier;
		entry["width_m"] = poly.width_m;
		result.append(entry);
	}
	return result;
}

Array get_region_city_tiles(int region_index, double height_range_m)
{
	Array result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	if (region.base_edge_index < 0)
	{
		return result;
	}

	if (region.city_tiles.empty())
	{
		sim.generate_region_city_tiles(static_cast<std::size_t>(region_index), height_range_m);
	}

	for (const auto& tile : region.city_tiles)
	{
		Dictionary t;
		t["id"] = tile.id;
		t["col"] = tile.col;
		t["row"] = tile.row;
		t["size_km"] = tile.size_km;
		t["is_edge"] = tile.is_edge_tile;
		t["is_active"] = tile.is_active;
		t["center"] = Vector3(static_cast<real_t>(tile.center_m.x),
							  static_cast<real_t>(tile.center_m.y),
							  static_cast<real_t>(tile.center_m.z));

		PackedVector3Array corners;
		corners.resize(4);
		Vector3* cptr = corners.ptrw();
		for (int c = 0; c < 4; ++c)
		{
			cptr[c] = Vector3(static_cast<real_t>(tile.corners_m[c].x),
							  static_cast<real_t>(tile.corners_m[c].y),
							  static_cast<real_t>(tile.corners_m[c].z));
		}
		t["corners"] = corners;

		PackedVector3Array contour;
		contour.resize(static_cast<int64_t>(tile.boundary_points_m.size()));
		Vector3* bptr = contour.ptrw();
		for (std::size_t p = 0; p < tile.boundary_points_m.size(); ++p)
		{
			bptr[p] = Vector3(static_cast<real_t>(tile.boundary_points_m[p].x),
							  static_cast<real_t>(tile.boundary_points_m[p].y),
							  static_cast<real_t>(tile.boundary_points_m[p].z));
		}
		t["contour"] = contour;

		result.append(t);
	}

	return result;
}

bool activate_city_tile(int region_index, int tile_id)
{
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return false;
	}

	const bool ok = sim.activate_city_tile(static_cast<std::size_t>(region_index), tile_id);
	if (ok)
	{
		const auto& region = sim.world.regions[static_cast<std::size_t>(region_index)];
		Output("City tile %d in triangle region %d (%s) was activated.",
			   tile_id, region.triangle_id, region.body_name.c_str());
		notify_world_mutated();
	}
	return ok;
}

void on_table_category_changed(String category, Variant table_value)
{
	refresh_table_data(table_value);
}

Control* spawn_table_window(const String& title)
{
	if (table_scene.is_null() || !root_node)
	{
		return nullptr;
	}

	Node* instance = table_scene->instantiate();
	Control* table = Object::cast_to<Control>(instance);

	if (!table)
	{
		instance->queue_free();
		return nullptr;
	}

	root_node->add_child(table);
	table->set_position(Vector2(320 + table_spawn_count * 24, 120 + table_spawn_count * 24));
	table->set_size(Vector2(600, 300));

	table_spawn_count += 1;

	return table;
}

void open_entity_table()
{
	Control* table = spawn_table_window("Entities");
	if (table)
	{
		table->call("set_category", "entities");
	}
}

void open_regions_table()
{
	Control* table = spawn_table_window("Regions");
	if (table)
	{
		table->call("set_category", "regions");
	}
}

void open_cities_table()
{
	Control* table = spawn_table_window("Cities");
	if (table)
	{
		table->call("set_category", "cities");
	}
}

Dictionary get_city_tile_terrain(int region_index, int tile_id, double height_range_m)
{
	Dictionary result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	if (region.city_tiles.empty())
	{
		sim.generate_region_city_tiles(static_cast<std::size_t>(region_index), height_range_m);
	}

	const capitalist::RegionTerrainMesh mesh =
		capitalist::build_city_tile_terrain(region, tile_id, height_range_m, 100);
	if (mesh.vertices.empty())
	{
		return result;
	}

	const int64_t vcount = static_cast<int64_t>(mesh.vertices.size());
	const double region_sea_level = (region.planet && region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: 0.559;

	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedInt32Array indices;
	PackedFloat32Array height_factors;
	PackedColorArray colors;
	fill_city_mesh_arrays(mesh, region_sea_level, vertices, normals, height_factors, colors);

	indices.resize(static_cast<int64_t>(mesh.indices.size()));
	if (!mesh.indices.empty())
	{
		std::memcpy(indices.ptrw(), mesh.indices.data(), mesh.indices.size() * sizeof(int32_t));
	}

	result["vertices"] = vertices;
	result["normals"] = normals;
	result["indices"] = indices;
	result["height_factors"] = height_factors;
	result["colors"] = colors;
	result["uvs"] = build_grid_uvs(100, vcount);
	result["tile_id"] = tile_id;
	result["region_index"] = region_index;
	result["triangle_id"] = region.triangle_id;
	result["body_name"] = String::utf8(region.body_name.c_str());
	result["sea_level"] = region_sea_level;

	const auto dot = [](capitalist::planet::Vec3 a, capitalist::planet::Vec3 b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	};
	const capitalist::planet::Vec3 north_pole{0.0, 1.0, 0.0};
	const double n_dot = dot(north_pole, region.normal);
	capitalist::planet::Vec3 north_tan{
		north_pole.x - n_dot * region.normal.x,
		north_pole.y - n_dot * region.normal.y,
		north_pole.z - n_dot * region.normal.z
	};
	const double north_len = std::sqrt(dot(north_tan, north_tan));
	if (north_len > 1e-6)
	{
		north_tan.x /= north_len;
		north_tan.y /= north_len;
		north_tan.z /= north_len;
		const double ndx = dot(north_tan, region.tangent_x);
		const double ndz = -dot(north_tan, region.tangent_y);
		Vector3 north_dir(
			static_cast<real_t>(ndx),
			0.0f,
			static_cast<real_t>(ndz)
		);
		result["north_direction"] = north_dir.normalized();
	}
	else
	{
		result["north_direction"] = Vector3(0.0f, 0.0f, -1.0f);
	}

	for (const auto& t : region.city_tiles)
	{
		if (t.id == tile_id)
		{
			result["size_km"] = t.size_km;
			result["is_edge"] = t.is_edge_tile;
			result["center"] = Vector3(static_cast<real_t>(t.center_m.x), static_cast<real_t>(t.center_m.y), static_cast<real_t>(t.center_m.z));
			PackedVector3Array corners;
			corners.resize(4);
			for (int c = 0; c < 4; ++c)
			{
				corners.set(c, Vector3(static_cast<real_t>(t.corners_m[c].x), static_cast<real_t>(t.corners_m[c].y), static_cast<real_t>(t.corners_m[c].z)));
			}
					result["corners"] = corners;
			break;
		}
	}

	return result;
}

Dictionary get_city_tile_10m_data(int region_index, int tile_id, double height_range_m, Array raw_portals, double erosion_strength)
{
	Dictionary result;
	if (region_index < 0 || region_index >= static_cast<int>(sim.world.regions.size()))
	{
		return result;
	}

	capitalist::RegionData& region = sim.world.regions[static_cast<std::size_t>(region_index)];
	if (region.city_tiles.empty())
	{
		sim.generate_region_city_tiles(static_cast<std::size_t>(region_index), height_range_m);
	}

	const auto portals = resolve_region_portals(region, raw_portals);
	const auto& field = get_or_build_eroded_field(region_index, region, height_range_m, portals, erosion_strength);
	if (!field.valid)
	{
		return result;
	}

	const capitalist::CityTile10mData data10 =
		capitalist::build_city_tile_terrain_10m(region, tile_id, field, 200);
	const auto& mesh = data10.mesh;
	if (mesh.vertices.empty() || !data10.tile)
	{
		return result;
	}

	const int64_t vcount = static_cast<int64_t>(mesh.vertices.size());
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedInt32Array indices;
	PackedFloat32Array height_factors;
	PackedColorArray colors;
	fill_city_mesh_arrays(mesh, field.sea_level, vertices, normals, height_factors, colors);
	indices.resize(static_cast<int64_t>(mesh.indices.size()));
	if (!mesh.indices.empty())
	{
		std::memcpy(indices.ptrw(), mesh.indices.data(), mesh.indices.size() * sizeof(int32_t));
	}

	PackedFloat32Array cell_heights_m;
	PackedFloat32Array cell_bump;
	PackedByteArray cell_slope;
	PackedByteArray cell_deposition;
	PackedByteArray cell_flow;
	PackedByteArray cell_river_tier;
	PackedByteArray normal_rgb;
	PackedByteArray erosion_rgba;

	cell_heights_m.resize(static_cast<int64_t>(data10.cell_heights_m.size()));
	if (!data10.cell_heights_m.empty()) memcpy(cell_heights_m.ptrw(), data10.cell_heights_m.data(), data10.cell_heights_m.size() * sizeof(float));
	cell_bump.resize(static_cast<int64_t>(data10.cell_bump.size()));
	if (!data10.cell_bump.empty()) memcpy(cell_bump.ptrw(), data10.cell_bump.data(), data10.cell_bump.size() * sizeof(float));
	cell_slope.resize(static_cast<int64_t>(data10.cell_slope.size()));
	if (!data10.cell_slope.empty()) memcpy(cell_slope.ptrw(), data10.cell_slope.data(), data10.cell_slope.size());
	cell_deposition.resize(static_cast<int64_t>(data10.cell_deposition.size()));
	if (!data10.cell_deposition.empty()) memcpy(cell_deposition.ptrw(), data10.cell_deposition.data(), data10.cell_deposition.size());
	cell_flow.resize(static_cast<int64_t>(data10.cell_flow.size()));
	if (!data10.cell_flow.empty()) memcpy(cell_flow.ptrw(), data10.cell_flow.data(), data10.cell_flow.size());
	cell_river_tier.resize(static_cast<int64_t>(data10.cell_river_tier.size()));
	if (!data10.cell_river_tier.empty()) memcpy(cell_river_tier.ptrw(), data10.cell_river_tier.data(), data10.cell_river_tier.size());
	normal_rgb.resize(static_cast<int64_t>(data10.normal_rgb.size()));
	if (!data10.normal_rgb.empty()) memcpy(normal_rgb.ptrw(), data10.normal_rgb.data(), data10.normal_rgb.size());
	erosion_rgba.resize(static_cast<int64_t>(data10.erosion_rgba.size()));
	if (!data10.erosion_rgba.empty()) memcpy(erosion_rgba.ptrw(), data10.erosion_rgba.data(), data10.erosion_rgba.size());

	result["vertices"] = vertices;
	result["normals"] = normals;
	result["indices"] = indices;
	result["height_factors"] = height_factors;
	result["colors"] = colors;
	result["uvs"] = build_grid_uvs(data10.render_divisions, vcount);
	result["render_divisions"] = data10.render_divisions;
	result["cell_res"] = data10.cell_res;
	result["cell_heights_m"] = cell_heights_m;
	result["cell_bump"] = cell_bump;
	result["cell_slope"] = cell_slope;
	result["cell_deposition"] = cell_deposition;
	result["cell_flow"] = cell_flow;
	result["cell_river_tier"] = cell_river_tier;
	result["normal_rgb"] = normal_rgb;
	result["erosion_rgba"] = erosion_rgba;
	result["tile_id"] = tile_id;
	result["region_index"] = region_index;
	result["triangle_id"] = region.triangle_id;
	result["body_name"] = String::utf8(region.body_name.c_str());
	result["sea_level"] = field.sea_level;
	result["edge_cells_10m"] = field.edge_cells_10m;

	const auto dot = [](capitalist::planet::Vec3 a, capitalist::planet::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const capitalist::planet::Vec3 north_pole{0.0, 1.0, 0.0};
	const double n_dot = dot(north_pole, region.normal);
	capitalist::planet::Vec3 north_tan{
		north_pole.x - n_dot * region.normal.x,
		north_pole.y - n_dot * region.normal.y,
		north_pole.z - n_dot * region.normal.z
	};
	const double north_len = std::sqrt(dot(north_tan, north_tan));
	if (north_len > 1e-6)
	{
		Vector3 north_dir(
			static_cast<real_t>(dot(north_tan, region.tangent_x) / north_len),
			0.0f,
			static_cast<real_t>(-dot(north_tan, region.tangent_y) / north_len));
		result["north_direction"] = north_dir.normalized();
	}
	else
	{
		result["north_direction"] = Vector3(0.0f, 0.0f, -1.0f);
	}

	const auto& t = *data10.tile;
	result["size_km"] = t.size_km;
	result["is_edge"] = t.is_edge_tile;
	// Re-seat tile center onto the eroded 10m field so camera & grid start flush with terrain
	const double center_y = field.sample_y_only(t.center_m.x, t.center_m.z);
	result["center"] = Vector3(static_cast<real_t>(t.center_m.x), static_cast<real_t>(center_y), static_cast<real_t>(t.center_m.z));
	PackedVector3Array corners;
	corners.resize(4);
	for (int c = 0; c < 4; ++c)
	{
		const double cy_m = field.sample_y_only(t.corners_m[c].x, t.corners_m[c].z);
		corners.set(c, Vector3(static_cast<real_t>(t.corners_m[c].x), static_cast<real_t>(cy_m), static_cast<real_t>(t.corners_m[c].z)));
	}
	result["corners"] = corners;
	return result;
}

double get_active_region_count()
{
	return static_cast<double>(capitalist::planet::active_regions().size());
}

void print_active_regions()
{
	const std::vector<capitalist::RegionData>& regions =
		capitalist::planet::active_regions();

	Output("Active regions: %d", static_cast<int>(regions.size()));

	for (std::size_t i = 0; i < regions.size(); ++i)
	{
		const capitalist::RegionData& region = regions[i];

		Output(
			"Active region %d: %s triangle %d, samples %d, center lat/lon %.4f %.4f",
			static_cast<int>(i),
			region.body_name.c_str(),
			region.triangle_id,
			static_cast<int>(region.height_samples.size()),
			region.center_latitude_deg,
			region.center_longitude_deg
		);
	}
}

bool load_planet_from_folder(const String& folder_path, const String& target_body)
{
	String folder = folder_path.strip_edges().replace("\\", "/");
	while (folder.ends_with("/"))
	{
		folder = folder.substr(0, folder.length() - 1);
	}

	if (folder.is_empty())
	{
		folder = DefaultPlanetFolder;
	}

	String body_to_find = target_body.strip_edges();
	if (body_to_find.is_empty())
	{
		body_to_find = DefaultPlanetName;
	}

	const std::string folder_std = folder.utf8().get_data();
	const std::string body_std = body_to_find.utf8().get_data();
	if (capitalist::planet::has_current_planet_config() &&
		loaded_planet_folder == folder_std &&
		loaded_planet_body == body_std)
	{
		return true;
	}

	String sc_res_path = "";
	String bump_res_path = "";
	bool matched_body_bump = false;
	String body_lower = body_to_find.to_lower();

	Ref<DirAccess> dir = DirAccess::open(folder);
	if (dir.is_valid())
	{
		dir->list_dir_begin();
		String file_name = dir->get_next();
		while (!file_name.is_empty())
		{
			if (!dir->current_is_dir())
			{
				String lower = file_name.to_lower();
				if (lower.ends_with(".sc"))
				{
					sc_res_path = folder + "/" + file_name;
				}
				else if (lower.contains("bump"))
				{
					// If the filename matches target body (e.g. Earth_bump.png or A2_bump.png), highest priority
					if (!body_lower.is_empty() && lower.contains(body_lower))
					{
						if (lower.ends_with(".png"))
						{
							bump_res_path = folder + "/" + file_name;
							matched_body_bump = true;
						}
						else if (!matched_body_bump && (lower.ends_with(".jpg") || lower.ends_with(".jpeg") || lower.ends_with(".webp")))
						{
							bump_res_path = folder + "/" + file_name;
						}
					}
					else if (!matched_body_bump)
					{
						if (lower.ends_with(".png"))
						{
							bump_res_path = folder + "/" + file_name;
						}
						else if (bump_res_path.is_empty() && (lower.ends_with(".jpg") || lower.ends_with(".jpeg") || lower.ends_with(".webp")))
						{
							bump_res_path = folder + "/" + file_name;
						}
					}
				}
			}
			file_name = dir->get_next();
		}
	}
	else
	{
		Output("Could not open planet directory: %s", folder.utf8().get_data());
		return false;
	}

	if (sc_res_path.is_empty())
	{
		Output("No .sc catalog file found in planet folder: %s", folder.utf8().get_data());
		return false;
	}

	if (bump_res_path.is_empty())
	{
		String body_bump = body_to_find + "_bump.png";
		if (dir->file_exists(body_bump))
		{
			bump_res_path = folder + "/" + body_bump;
		}
		else if (dir->file_exists("surface_bump.png"))
		{
			bump_res_path = folder + "/surface_bump.png";
		}
		else if (dir->file_exists("Earth_bump.png"))
		{
			bump_res_path = folder + "/Earth_bump.png";
		}
		else
		{
			bump_res_path = folder + "/surface_bump.png";
		}
	}

	String resolved_sc_path = (sc_res_path.begins_with("res://") || sc_res_path.begins_with("user://"))
		? ProjectSettings::get_singleton()->globalize_path(sc_res_path)
		: sc_res_path;
	CharString sc_path_utf8 = resolved_sc_path.utf8();
	const char* sc_path = sc_path_utf8.get_data();

	CharString body_utf8 = body_to_find.utf8();
	const char* body_name = body_utf8.get_data();

	const capitalist::planet::BodyInfo body =
		capitalist::planet::read_sc_body(
			sc_path,
			body_name
		);

	if (!body.found)
	{
		Output("Planet body not found in SC file: %s (in %s)", body_name, sc_path);
		return false;
	}

	CharString bump_utf8 = bump_res_path.utf8();
	const bool ok = capitalist::planet::set_current_planet_from_body(
		body,
		CampaignPlanetL2SideKm,
		bump_utf8.get_data()
	);

	if (!ok)
	{
		Output("Planet runtime config failed: %s", body_name);
		return false;
	}

	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	const capitalist::planet::PlanetMeshStats& stats =
		capitalist::planet::current_l2_mesh_stats();

	Output("Planet folder loaded: %s", folder.utf8().get_data());
	Output("  SC file: %s", sc_res_path.utf8().get_data());
	Output("  Bump texture: %s", bump_res_path.utf8().get_data());
	Output("  Body: %s (%s)", config.body_name.c_str(), config.body_class.c_str());
	Output("  Radius: %.2f km, Mass: %.4f Earth", config.radius_km, config.mass_earth);
	Output("  Atmosphere: %.4f atm, Density: %.4f", config.atmosphere_pressure, config.atmosphere_density);
	Output("  L2 Side: %.2f km, Frequency: %d, Triangles: %d", config.target_l2_side_km, stats.frequency, stats.actual_triangle_count);

	loaded_planet_folder = folder.utf8().get_data();
	loaded_planet_body = body_to_find.utf8().get_data();
	clear_eroded_field_cache();
	return true;
}

void initialize_planet_runtime()
{
	if (load_planet_from_folder(PlanetFolder, PlanetBodyName))
	{
		const double datum = capitalist::planet::current_planet_config().surface_sea_level > 0.0
			? capitalist::planet::current_planet_config().surface_sea_level
			: capitalist::planet::default_sc_sea_level();
		capitalist::planet::commit_sea_level(datum);
		bake_current_planet_for_session();
	}
}

void _ensure_initial_planet_loaded()
{
	if (!capitalist::planet::has_current_planet_config())
	{
		initialize_planet_runtime();
	}
}

bool apply_session_config(const String& folder, const String& body, double sea_level, int day, int month, int year, const String& climate_seed_str)
{
	const CharString seed_utf8 = climate_seed_str.utf8();
	const std::uint64_t parsed_climate_seed =
		capitalist::planet::climate::PlanetClimateProfile::parse_climate_seed_string(std::string(seed_utf8.get_data()));

	Output("apply_session_config: folder=%s body=%s sea_level=%.5f date=%02d/%02d/%04d climate_seed=%llu",
		folder.utf8().get_data(), body.utf8().get_data(), sea_level, day, month, year,
		static_cast<unsigned long long>(parsed_climate_seed));

	if (!folder.is_empty())
	{
		load_planet_from_folder(folder, body);
	}
	else
	{
		initialize_planet_runtime();
	}

	sim.world.regions.clear();
	clear_eroded_field_cache();
	capitalist::planet::clear_active_regions();
	capitalist::planet::clear_l2_triangle_selection();
	capitalist::planet::commit_sea_level(sea_level);
	capitalist::planet::set_current_planet_climate_seed(parsed_climate_seed);
	sim.world.metadata.climate_seed = parsed_climate_seed;
	sim.world.metadata.game_save_version = capitalist::WorldMetadata::kCurrentGameSaveVersion;
	if (sim.world.metadata.seed == 0 && parsed_climate_seed != 0)
	{
		sim.world.metadata.seed = parsed_climate_seed;
	}

	if (day > 0 && month > 0 && year != 0)
	{
		const capitalist::CalendarDate cal_date = capitalist::CalendarDate::from_civil_holocene(day, month, year);
		sim.set_game_unix_time(cal_date.unix_time);
	}

	// Pre-bake L2 grid, nav graph, and climate field right at New Game session start
	// so opening the Globe window later is instant.
	bake_current_planet_for_session();

	scheduler.reset();
	has_unsaved_changes = true;
	state_revision += 1;
	refresh_all_open_ui();
	return true;
}

void OnReady(Caller *instance)
{
	root_node = GetSelf<Control>(instance);
	clock_node = root_node->get_node<Control>(ClockNode);
	table_scene = ResourceLoader::get_singleton()->load("res://UI/Components/Table.tscn");
	globe_window_scene = ResourceLoader::get_singleton()->load("res://UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn");
	sim.set_game_unix_time(GameUnixTime);
	scheduler.reset();

	if (Button* refresh_btn = Object::cast_to<Button>(root_node->get_node_or_null(NodePath("MenuContainer/refresh_all_button"))))
	{
		refresh_btn->connect("pressed", Callable(root_node, "refresh_all_open_ui"));
	}

	update_clock_date();
	root_node->call_deferred("_ensure_initial_planet_loaded");
}





void OnProcess(Caller* instance, double delta)
{
	if (warp_active)
	{
		process_warp();
		return;
	}
	
	if (!clock_node)
	{
		return;
	}

	const Variant speed_var = clock_node->call("get_current_speed");
	const double game_days_per_real_second = static_cast<double>(speed_var);
	
	const int advanced_days = scheduler.tick(
		sim,
		GetTime(),
		game_days_per_real_second
	);

	if (advanced_days > 0)
	{
		notify_world_mutated();
	}
}

// Bindable Signal
void OnButtonUp()
{
	
}

// Handle GUI Input
void OnUserInterfaceInput(Caller* instance, InputEvent* p_event)
{
	
}

// Jenova Script Block End
JENOVA_SCRIPT_END
