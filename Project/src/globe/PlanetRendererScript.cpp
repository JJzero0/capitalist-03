#include <Godot/godot.hpp>
#include <Godot/classes/array_mesh.hpp>
#include <Godot/classes/base_material3d.hpp>
#include <Godot/classes/geometry_instance3d.hpp>
#include <Godot/classes/image.hpp>
#include <Godot/classes/input.hpp>
#include <Godot/classes/mesh.hpp>
#include <Godot/classes/mesh_instance3d.hpp>
#include <Godot/classes/node.hpp>
#include <Godot/classes/object.hpp>
#include <Godot/classes/resource_loader.hpp>
#include <Godot/classes/shader.hpp>
#include <Godot/classes/shader_material.hpp>
#include <Godot/classes/standard_material3d.hpp>
#include <Godot/classes/texture2d.hpp>
#include <Godot/classes/image_texture.hpp>
#include <Godot/core/memory.hpp>
#include <Godot/core/object.hpp>
#include <Godot/variant/array.hpp>
#include <Godot/variant/color.hpp>
#include <Godot/variant/dictionary.hpp>
#include <Godot/variant/node_path.hpp>
#include <Godot/variant/packed_byte_array.hpp>
#include <Godot/variant/packed_int32_array.hpp>
#include <Godot/variant/packed_vector2_array.hpp>
#include <Godot/variant/packed_vector3_array.hpp>
#include <Godot/variant/string_name.hpp>
#include <Godot/variant/typed_array.hpp>
#include <Godot/variant/variant.hpp>
#include <Godot/variant/vector2.hpp>
#include <Godot/variant/vector3.hpp>
#include <Godot/classes/dir_access.hpp>
#include <Godot/classes/project_settings.hpp>
#include <Godot/variant/packed_string_array.hpp>

#include <JenovaSDK.h>
#include <src/globe/GlobeNavGraph.h>
#include <src/globe/PlanetRuntime.h>
#include <src/globe/SCBodyReader.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

using namespace godot;
using namespace jenova::sdk;

namespace
{
using capitalist::planet::RegionCandidate;
using capitalist::planet::TriangleRegionSample;

constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = kPi * 2.0;
constexpr double kEdgeLift = 6.0;
constexpr double kHighlightLift = 40.0;
constexpr int kHighlightSurface = 1;
constexpr const char* kSelectionHighlightNodeName = "SelectionHighlight";
constexpr const char* kGridWireframeNodeName = "GridWireframe";

int g_texture_width = 0;
int g_texture_height = 0;
Ref<Image> g_bump_image;
std::weak_ptr<const capitalist::PlanetData> g_bump_planet;
constexpr int kOceanCdfBins = 4096;
std::vector<double> g_ocean_cdf;
std::weak_ptr<const capitalist::PlanetData> g_ocean_cdf_planet;
capitalist::planet::nav::NavGraph g_nav_graph;
std::weak_ptr<const capitalist::PlanetData> g_nav_planet;
std::vector<uint64_t> g_planet_instance_ids;
Ref<ShaderMaterial> g_planet_shader_material;
Ref<StandardMaterial3D> g_planet_edge_material;
double g_current_sea_level = 0.559;
bool g_grid_visible = false;

Vector3 to_godot_vec3(const capitalist::planet::Vec3& v)
{
	return Vector3(
		static_cast<real_t>(v.x),
		static_cast<real_t>(v.y),
		static_cast<real_t>(v.z)
	);
}

Vector2 sphere_uv(const Vector3& position)
{
	const Vector3 n = position.normalized();

	double y = n.y;
	if (y < -1.0) y = -1.0;
	if (y > 1.0) y = 1.0;

	const double longitude = std::atan2(n.x, n.z);
	const double latitude = std::asin(y);

	return Vector2(
		static_cast<real_t>(longitude / kTau + 0.5),
		static_cast<real_t>(0.5 - latitude / kPi)
	);
}

void fix_triangle_uv_seam(Vector2 (&tri_uvs)[3])
{
	real_t min_u = tri_uvs[0].x;
	real_t max_u = tri_uvs[0].x;

	for (int i = 1; i < 3; ++i)
	{
		if (tri_uvs[i].x < min_u) min_u = tri_uvs[i].x;
		if (tri_uvs[i].x > max_u) max_u = tri_uvs[i].x;
	}

	if (max_u - min_u > 0.5)
	{
		for (int i = 0; i < 3; ++i)
		{
			if (tri_uvs[i].x < 0.5)
			{
				tri_uvs[i].x += 1.0;
			}
		}
	}
}

Vector3 lifted_vertex(const capitalist::planet::Vec3& vertex, double lift)
{
	const double radius_km =
		capitalist::planet::current_planet_config().radius_km;

	return to_godot_vec3(vertex).normalized() *
		static_cast<real_t>(radius_km + lift);
}

const capitalist::planet::IcoSphereGrid& get_grid()
{
	return capitalist::planet::current_l2_grid();
}



Vector3 triangle_center_direction(const capitalist::planet::IcoSphereGrid& grid,
								  const capitalist::planet::TriangleIndex& triangle)
{
	const Vector3 a = to_godot_vec3(grid.vertices[triangle.a]);
	const Vector3 b = to_godot_vec3(grid.vertices[triangle.b]);
	const Vector3 c = to_godot_vec3(grid.vertices[triangle.c]);

	return (a + b + c).normalized();
}

PackedVector3Array make_single_triangle_highlight_vertices(int triangle_id)
{
	PackedVector3Array selected_vertices;
	selected_vertices.resize(3);

	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	if (triangle_id < 0 || triangle_id >= static_cast<int>(grid.triangles.size()))
	{
		selected_vertices.set(0, Vector3());
		selected_vertices.set(1, Vector3());
		selected_vertices.set(2, Vector3());
		return selected_vertices;
	}

	const capitalist::planet::TriangleIndex triangle = grid.triangles[triangle_id];
	selected_vertices.set(0, lifted_vertex(grid.vertices[triangle.a], kHighlightLift));
	selected_vertices.set(1, lifted_vertex(grid.vertices[triangle.b], kHighlightLift));
	selected_vertices.set(2, lifted_vertex(grid.vertices[triangle.c], kHighlightLift));
	return selected_vertices;
}

PackedVector3Array make_single_triangle_highlight_normals(int triangle_id)
{
	PackedVector3Array selected_normals;
	selected_normals.resize(3);

	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	if (triangle_id < 0 || triangle_id >= static_cast<int>(grid.triangles.size()))
	{
		selected_normals.set(0, Vector3());
		selected_normals.set(1, Vector3());
		selected_normals.set(2, Vector3());
		return selected_normals;
	}

	const capitalist::planet::TriangleIndex triangle = grid.triangles[triangle_id];
	selected_normals.set(0, to_godot_vec3(grid.vertices[triangle.a]).normalized());
	selected_normals.set(1, to_godot_vec3(grid.vertices[triangle.b]).normalized());
	selected_normals.set(2, to_godot_vec3(grid.vertices[triangle.c]).normalized());
	return selected_normals;
}

Ref<StandardMaterial3D> make_selection_highlight_material()
{
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(Color(1.0f, 1.0f, 1.0f, 1.0f));
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	material->set_render_priority(127);
	return material;
}

MeshInstance3D* get_or_create_selection_highlight_node(MeshInstance3D* planet)
{
	if (!planet)
	{
		return nullptr;
	}

	Node* existing_node = planet->get_node_or_null(NodePath(kSelectionHighlightNodeName));
	MeshInstance3D* existing_highlight =
		Object::cast_to<MeshInstance3D>(existing_node);

	if (existing_highlight)
	{
		return existing_highlight;
	}

	MeshInstance3D* highlight = memnew(MeshInstance3D);
	highlight->set_name(StringName(kSelectionHighlightNodeName));
	highlight->set_cast_shadows_setting(
		GeometryInstance3D::SHADOW_CASTING_SETTING_OFF
	);
	highlight->set_material_override(make_selection_highlight_material());
	planet->add_child(highlight);
	return highlight;
}

void update_selection_highlight_node(MeshInstance3D* planet, int triangle_id)
{
	MeshInstance3D* highlight = get_or_create_selection_highlight_node(planet);
	if (!highlight)
	{
		Output("Selection highlight node could not be created.");
		return;
	}

	Ref<ArrayMesh> highlight_mesh;
	highlight_mesh.instantiate();

	Array highlight_arrays;
	highlight_arrays.resize(Mesh::ARRAY_MAX);
	highlight_arrays[Mesh::ARRAY_VERTEX] =
		make_single_triangle_highlight_vertices(triangle_id);
	highlight_arrays[Mesh::ARRAY_NORMAL] =
		make_single_triangle_highlight_normals(triangle_id);

	highlight_mesh->add_surface_from_arrays(
		Mesh::PRIMITIVE_TRIANGLES,
		highlight_arrays
	);
	highlight->set_mesh(highlight_mesh);

	Output("Selection highlight updated: %d", triangle_id);
}

MeshInstance3D* get_or_create_grid_wireframe_node(MeshInstance3D* planet)
{
	if (!planet)
	{
		return nullptr;
	}

	Node* existing_node = planet->get_node_or_null(NodePath(kGridWireframeNodeName));
	MeshInstance3D* existing = Object::cast_to<MeshInstance3D>(existing_node);
	if (existing)
	{
		return existing;
	}

	MeshInstance3D* grid_wireframe = memnew(MeshInstance3D);
	grid_wireframe->set_name(StringName(kGridWireframeNodeName));
	grid_wireframe->set_cast_shadows_setting(
		GeometryInstance3D::SHADOW_CASTING_SETTING_OFF
	);
	planet->add_child(grid_wireframe);
	return grid_wireframe;
}

void register_planet_instance(MeshInstance3D* planet)
{
	if (!planet)
	{
		return;
	}

	const uint64_t instance_id = planet->get_instance_id();
	if (std::find(g_planet_instance_ids.begin(),
				  g_planet_instance_ids.end(),
				  instance_id) != g_planet_instance_ids.end())
	{
		return;
	}

	g_planet_instance_ids.push_back(instance_id);
	Output(
		"Registered globe planet view. Total globe views: %d",
		static_cast<int>(g_planet_instance_ids.size())
	);
}

MeshInstance3D* get_registered_planet(uint64_t instance_id)
{
	Object* object = ObjectDB::get_instance(instance_id);
	return Object::cast_to<MeshInstance3D>(object);
}

void refresh_registered_selection_highlights(int triangle_id)
{
	int updated_count = 0;
	std::vector<uint64_t> alive_instance_ids;
	alive_instance_ids.reserve(g_planet_instance_ids.size());

	for (uint64_t instance_id : g_planet_instance_ids)
	{
		MeshInstance3D* planet = get_registered_planet(instance_id);
		if (!planet)
		{
			continue;
		}

		alive_instance_ids.push_back(instance_id);
		update_selection_highlight_node(planet, triangle_id);
		updated_count += 1;
	}

	g_planet_instance_ids = alive_instance_ids;

	if (updated_count <= 0)
	{
		Output("No registered globe planet views to highlight.");
		return;
	}

	Output("Selection highlights refreshed on %d globe view(s).", updated_count);
}

int positive_mod(int value, int modulo)
{
	const int result = value % modulo;
	return result < 0 ? result + modulo : result;
}

double sample_bump_height(int texture_x, int texture_y)
{
	if (g_bump_image.is_null())
	{
		return 0.0;
	}

	const int x = std::clamp(texture_x, 0, g_texture_width - 1);
	const int y = std::clamp(texture_y, 0, g_texture_height - 1);
	const Color color = g_bump_image->get_pixel(x, y);

	return std::clamp(
		(static_cast<double>(color.r) +
		 static_cast<double>(color.g) +
		 static_cast<double>(color.b)) / 3.0,
		0.0,
		1.0
	);
}

Ref<Image> load_planet_image(const String& raw_path)
{
	String path = raw_path.strip_edges().replace("\\", "/");
	if (path.begins_with("res://") || path.begins_with("user://"))
	{
		Ref<Texture2D> tex = ResourceLoader::get_singleton()->load(path);
		if (tex.is_valid())
		{
			Ref<Image> img = tex->get_image();
			if (img.is_valid())
			{
				if (img->is_compressed())
				{
					img->decompress();
				}
				return img;
			}
		}
	}

	Ref<Image> img;
	img.instantiate();
	if (img->load(path) == OK)
	{
		if (img->is_compressed())
		{
			img->decompress();
		}
		return img;
	}

	return Ref<Image>();
}

Ref<Texture2D> load_planet_texture(const String& raw_path)
{
	String path = raw_path.strip_edges().replace("\\", "/");
	if (path.begins_with("res://") || path.begins_with("user://"))
	{
		Ref<Texture2D> tex = ResourceLoader::get_singleton()->load(path);
		if (tex.is_valid())
		{
			return tex;
		}
	}

	Ref<Image> img;
	img.instantiate();
	if (img->load(path) == OK)
	{
		return ImageTexture::create_from_image(img);
	}

	return Ref<Texture2D>();
}

void build_ocean_cdf_from_image(const Ref<Image>& image,
								const std::shared_ptr<const capitalist::PlanetData>& data)
{
	g_ocean_cdf.clear();
	g_ocean_cdf_planet.reset();

	if (image.is_null() || image->is_empty())
	{
		return;
	}

	Ref<Image> work_img = image;
	if (work_img->is_compressed())
	{
		Ref<Image> copy = work_img->duplicate();
		if (copy.is_null() || copy->decompress() != OK)
		{
			return;
		}
		work_img = copy;
	}

	const int w = work_img->get_width();
	const int h_px = work_img->get_height();
	if (w <= 0 || h_px <= 0)
	{
		return;
	}

	const int step_x = std::max(1, w / 1024);
	const int step_y = std::max(1, h_px / 512);
	const Image::Format fmt = work_img->get_format();
	const PackedByteArray bytes = work_img->get_data();
	const uint8_t* ptr = bytes.ptr();
	const int64_t byte_len = bytes.size();

	std::vector<double> bins(kOceanCdfBins, 0.0);
	double total_weight = 0.0;

	const bool fast_l8 = (fmt == Image::FORMAT_L8 && byte_len >= static_cast<int64_t>(w) * h_px);
	const bool fast_la8 = (fmt == Image::FORMAT_LA8 && byte_len >= static_cast<int64_t>(w) * h_px * 2);
	const bool fast_rgb8 = (fmt == Image::FORMAT_RGB8 && byte_len >= static_cast<int64_t>(w) * h_px * 3);
	const bool fast_rgba8 = (fmt == Image::FORMAT_RGBA8 && byte_len >= static_cast<int64_t>(w) * h_px * 4);
	const double inv_255_3 = 1.0 / (255.0 * 3.0);

	for (int y = 0; y < h_px; y += step_y)
	{
		const double lat = (0.5 - (static_cast<double>(y) + 0.5) / static_cast<double>(h_px)) * kPi;
		const double row_weight = std::max(0.0, std::cos(lat));
		if (row_weight <= 0.0)
		{
			continue;
		}

		for (int x = 0; x < w; x += step_x)
		{
			double height_val = 0.0;
			const int64_t idx = static_cast<int64_t>(y) * w + x;
			if (fast_rgb8)
			{
				const uint8_t* p = ptr + idx * 3;
				height_val = (static_cast<double>(p[0]) + p[1] + p[2]) * inv_255_3;
			}
			else if (fast_rgba8)
			{
				const uint8_t* p = ptr + idx * 4;
				height_val = (static_cast<double>(p[0]) + p[1] + p[2]) * inv_255_3;
			}
			else if (fast_l8)
			{
				height_val = static_cast<double>(ptr[idx]) / 255.0;
			}
			else if (fast_la8)
			{
				height_val = static_cast<double>(ptr[idx * 2]) / 255.0;
			}
			else
			{
				const Color c = work_img->get_pixel(x, y);
				height_val = (static_cast<double>(c.r) + c.g + c.b) / 3.0;
			}

			height_val = std::clamp(height_val, 0.0, 1.0);
			int bin = static_cast<int>(height_val * kOceanCdfBins);
			if (bin >= kOceanCdfBins)
			{
				bin = kOceanCdfBins - 1;
			}
			bins[bin] += row_weight;
			total_weight += row_weight;
		}
	}

	if (total_weight <= 0.0)
	{
		return;
	}

	g_ocean_cdf.resize(kOceanCdfBins + 1, 0.0);
	double accum = 0.0;
	g_ocean_cdf[0] = 0.0;
	for (int i = 0; i < kOceanCdfBins; ++i)
	{
		accum += bins[i];
		g_ocean_cdf[i + 1] = std::clamp(accum / total_weight, 0.0, 1.0);
	}
	g_ocean_cdf_planet = data;
}

bool ensure_nav_graph_ready(double* out_ms = nullptr, bool* out_cached = nullptr)
{
	const double t0 = GetTime();
	if (out_cached) *out_cached = false;

	const auto planet_data = capitalist::planet::current_planet_data();
	const capitalist::planet::PlanetConfig& config = capitalist::planet::current_planet_config();
	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	if (!planet_data || grid.triangles.empty())
	{
		return false;
	}

	const double active_sea = capitalist::planet::is_sea_level_committed()
		? capitalist::planet::committed_sea_level()
		: g_current_sea_level;
	const int tri_count = static_cast<int>(grid.triangles.size());

	if (g_nav_planet.lock() == planet_data &&
		g_nav_graph.is_valid_for(config.body_name, tri_count, active_sea))
	{
		if (out_cached) *out_cached = true;
		if (out_ms) *out_ms = (GetTime() - t0) * 1000.0;
		return true;
	}

	// Build safe cache path under user://nav_cache/
	std::string safe_body;
	safe_body.reserve(config.body_name.size());
	for (char ch : config.body_name)
	{
		if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
			(ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
		{
			safe_body.push_back(ch);
		}
		else
		{
			safe_body.push_back('_');
		}
	}
	if (safe_body.empty()) safe_body = "planet";

	const int sea_q = static_cast<int>(std::lround(active_sea * 100000.0));
	const String cache_dir_abs = ProjectSettings::get_singleton()->globalize_path("user://nav_cache");
	DirAccess::make_dir_recursive_absolute(cache_dir_abs);
	const String cache_file = cache_dir_abs + String("/") +
		String::utf8(safe_body.c_str()) + String("_") +
		String::num_int64(tri_count) + String("_") +
		String::num_int64(sea_q) + String("_s") +
		String::num_int64(capitalist::planet::nav::kBakeSubdiv) + String(".gnav");
	const CharString cache_file_utf8 = cache_file.utf8();
	const std::string cache_path(cache_file_utf8.get_data());

	if (g_nav_graph.load_from_file(cache_path, grid, config.body_name, active_sea, config.radius_km))
	{
		g_nav_planet = planet_data;
		if (out_cached) *out_cached = true;
		if (out_ms) *out_ms = (GetTime() - t0) * 1000.0;
		Output("Loaded cached globe nav graph: %s (%.1f ms)", cache_path.c_str(), out_ms ? *out_ms : 0.0);
		return true;
	}

	// Ensure bump image is available for baking
	if (!g_bump_image.is_valid() || g_bump_planet.lock() != planet_data)
	{
		const String path = String::utf8(config.bump_texture_path.c_str());
		Ref<Image> img = load_planet_image(path);
		if (!img.is_valid() || img->is_empty())
		{
			Output("GlobeNavGraph: bump image unavailable at %s", config.bump_texture_path.c_str());
			return false;
		}
		g_bump_image = img;
		g_texture_width = img->get_width();
		g_texture_height = img->get_height();
		g_bump_planet = planet_data;
	}

	Ref<Image> work_img = g_bump_image;
	if (work_img->is_compressed())
	{
		work_img = work_img->duplicate();
		work_img->decompress();
	}

	const int w = work_img->get_width();
	const int h_px = work_img->get_height();
	if (w <= 0 || h_px <= 0) return false;

	const Image::Format fmt = work_img->get_format();
	const PackedByteArray bytes = work_img->get_data();
	const int64_t byte_len = bytes.size();
	const uint8_t* ptr = bytes.ptr();
	const bool fast_l8 = (fmt == Image::FORMAT_L8 && byte_len >= static_cast<int64_t>(w) * h_px);
	const bool fast_la8 = (fmt == Image::FORMAT_LA8 && byte_len >= static_cast<int64_t>(w) * h_px * 2);
	const bool fast_rgb8 = (fmt == Image::FORMAT_RGB8 && byte_len >= static_cast<int64_t>(w) * h_px * 3);
	const bool fast_rgba8 = (fmt == Image::FORMAT_RGBA8 && byte_len >= static_cast<int64_t>(w) * h_px * 4);
	const double inv_255 = 1.0 / 255.0;
	const double inv_255_3 = 1.0 / (255.0 * 3.0);

	auto fast_height = [&](double u, double v) -> double {
		double fu = u - std::floor(u);
		int x = static_cast<int>(fu * static_cast<double>(w));
		if (x >= w) x -= w;
		if (x < 0) x += w;
		int y = static_cast<int>(std::clamp(v, 0.0, 0.999999) * static_cast<double>(h_px));
		if (y >= h_px) y = h_px - 1;
		if (y < 0) y = 0;
		const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
		if (fast_l8) return ptr[idx] * inv_255;
		if (fast_la8) return ptr[idx * 2] * inv_255;
		if (fast_rgb8)
		{
			const size_t b = idx * 3;
			return (static_cast<int>(ptr[b]) + ptr[b + 1] + ptr[b + 2]) * inv_255_3;
		}
		if (fast_rgba8)
		{
			const size_t b = idx * 4;
			return (static_cast<int>(ptr[b]) + ptr[b + 1] + ptr[b + 2]) * inv_255_3;
		}
		const Color c = work_img->get_pixel(x, y);
		return (static_cast<double>(c.r) + c.g + c.b) / 3.0;
	};

	Output("Baking globe nav graph (%d triangles, %dx%d map, sea=%.5f)...", tri_count, w, h_px, active_sea);
	g_nav_graph.bake(grid, config.body_name, config.radius_km, active_sea, fast_height);
	g_nav_planet = planet_data;
	g_nav_graph.save_to_file(cache_path);

	if (out_ms) *out_ms = (GetTime() - t0) * 1000.0;
	Output("Globe nav graph baked & cached: %s (%.1f ms)", cache_path.c_str(), out_ms ? *out_ms : 0.0);
	return true;
}

Dictionary compute_globe_routes_impl(PackedInt32Array triangle_ids)
{
	Dictionary out;
	if (triangle_ids.size() < 2)
	{
		return out;
	}

	double bake_ms = 0.0;
	bool cached = false;
	if (!ensure_nav_graph_ready(&bake_ms, &cached))
	{
		out["error"] = String("Nav graph unavailable");
		return out;
	}

	const double radius_km = g_nav_graph.radius_km;
	const auto& centers = g_nav_graph.unit_centers;
	const int n_tris = g_nav_graph.triangle_count;

	// 1. Air / Straight (great-circle slerp between consecutive selected triangle centers)
	PackedVector3Array air_pts;
	double air_km = 0.0;
	for (int64_t i = 0; i + 1 < triangle_ids.size(); ++i)
	{
		const int a = triangle_ids[i];
		const int b = triangle_ids[i + 1];
		if (a < 0 || a >= n_tris || b < 0 || b >= n_tris) continue;
		const capitalist::planet::Vec3& va = centers[a];
		const capitalist::planet::Vec3& vb = centers[b];
		const double dot = std::clamp(va.x * vb.x + va.y * vb.y + va.z * vb.z, -1.0, 1.0);
		const double omega = std::acos(dot);
		air_km += omega * radius_km;
		const int steps = std::max(8, static_cast<int>(std::ceil(omega * radius_km / 100.0)));
		const double sin_omega = std::sin(omega);
		const int start_s = (i == 0) ? 0 : 1;
		for (int s = start_s; s <= steps; ++s)
		{
			const double t = static_cast<double>(s) / static_cast<double>(steps);
			capitalist::planet::Vec3 p;
			if (sin_omega < 1e-6)
			{
				p = capitalist::planet::nav::NavGraph::normalize_vec({
					va.x * (1.0 - t) + vb.x * t,
					va.y * (1.0 - t) + vb.y * t,
					va.z * (1.0 - t) + vb.z * t
				});
			}
			else
			{
				const double wa = std::sin((1.0 - t) * omega) / sin_omega;
				const double wb = std::sin(t * omega) / sin_omega;
				p = { wa * va.x + wb * vb.x, wa * va.y + wb * vb.y, wa * va.z + wb * vb.z };
			}
			air_pts.append(Vector3(static_cast<real_t>(p.x), static_cast<real_t>(p.y), static_cast<real_t>(p.z)));
		}
	}
	Dictionary air_dict;
	air_dict["dirs"] = air_pts;
	air_dict["total_km"] = air_km;
	air_dict["valid"] = (air_pts.size() >= 2);
	out["air"] = air_dict;

	auto build_surface_route = [&](capitalist::planet::nav::RouteMode mode) -> Dictionary {
		PackedVector3Array dirs;
		PackedInt32Array out_ids;
		double total_km = 0.0;
		double water_km = 0.0;
		double land_km = 0.0;
		double total_cost = 0.0;
		int switches = 0;
		uint8_t min_tier = 4;
		bool all_valid = true;

		for (int64_t i = 0; i + 1 < triangle_ids.size(); ++i)
		{
			const int a = triangle_ids[i];
			const int b = triangle_ids[i + 1];
			if (a < 0 || a >= n_tris || b < 0 || b >= n_tris)
			{
				all_valid = false;
				continue;
			}
			const auto leg = g_nav_graph.find_route(a, b, mode);
			if (!leg.valid)
			{
				all_valid = false;
				continue;
			}
			total_km += leg.total_km;
			water_km += leg.water_km;
			land_km += leg.land_km;
			total_cost += leg.total_cost;
			switches += leg.switches;
			if (leg.min_depth_tier > 0 && leg.min_depth_tier < min_tier)
			{
				min_tier = leg.min_depth_tier;
			}
			const size_t start_k = (i == 0 || dirs.is_empty()) ? 0 : 1;
			for (size_t k = start_k; k < leg.triangle_ids.size(); ++k)
			{
				const int tid = leg.triangle_ids[k];
				const auto& d = centers[tid];
				dirs.append(Vector3(static_cast<real_t>(d.x), static_cast<real_t>(d.y), static_cast<real_t>(d.z)));
				out_ids.append(tid);
			}
		}

		const uint8_t final_tier = (min_tier <= 3) ? min_tier : 0;
		Dictionary r;
		r["dirs"] = dirs;
		r["triangle_ids"] = out_ids;
		r["total_km"] = total_km;
		r["water_km"] = water_km;
		r["land_km"] = land_km;
		r["total_cost"] = total_cost;
		r["switches"] = switches;
		r["min_depth_tier"] = static_cast<int>(final_tier);
		r["min_depth_name"] = String(capitalist::planet::nav::depth_tier_name(final_tier));
		r["valid"] = all_valid && (dirs.size() >= 2);
		return r;
	};

	out["water"] = build_surface_route(capitalist::planet::nav::ROUTE_WATER_MAX);
	out["land"] = build_surface_route(capitalist::planet::nav::ROUTE_LAND_MAX);
	out["bake_ms"] = bake_ms;
	out["cached"] = cached;
	out["radius_km"] = radius_km;
	return out;
}

Dictionary get_triangle_nav_info_impl(int triangle_id)
{
	Dictionary info;
	if (!ensure_nav_graph_ready() || triangle_id < 0 || triangle_id >= g_nav_graph.triangle_count)
	{
		return info;
	}
	const auto& nt = g_nav_graph.triangles[triangle_id];
	info["land_pct"] = static_cast<double>(nt.land_fraction) / 255.0 * 100.0;
	info["terrain_index"] = static_cast<int>(nt.terrain_index);
	info["land_cost_mult"] = nt.land_cost_multiplier();
	info["water_conn_bits"] = static_cast<int>(nt.water_conn_bits);
	info["land_conn_bits"] = static_cast<int>(nt.land_conn_bits);
	info["depth_ab"] = static_cast<int>(nt.water_depth_tier[0]);
	info["depth_bc"] = static_cast<int>(nt.water_depth_tier[1]);
	info["depth_ca"] = static_cast<int>(nt.water_depth_tier[2]);
	info["river_flow"] = static_cast<int>(nt.flow_accum);
	info["river_tier"] = static_cast<int>(nt.river_tier);
	return info;
}

Array get_region_river_portals_impl(int triangle_id, int min_flow)
{
	Array out;
	if (!ensure_nav_graph_ready() || triangle_id < 0 || triangle_id >= g_nav_graph.triangle_count)
	{
		return out;
	}
	const uint32_t mf = static_cast<uint32_t>(std::max(1, min_flow));
	const auto portals = g_nav_graph.get_river_portals(triangle_id, mf);
	for (const auto& p : portals)
	{
		Dictionary d;
		d["edge_index"] = p.edge_index;
		d["t"] = p.t;
		d["is_incoming"] = p.is_incoming;
		d["flow"] = static_cast<int64_t>(p.flow);
		d["tier"] = static_cast<int>(p.tier);
		out.append(d);
	}
	return out;
}

Dictionary get_global_river_lines_impl(int min_flow)
{
	Dictionary out;
	if (!ensure_nav_graph_ready())
	{
		return out;
	}
	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	const uint32_t mf = static_cast<uint32_t>(std::max(1, min_flow));
	const auto segs = g_nav_graph.get_global_river_segments(grid, mf);

	PackedVector3Array tier1, tier2, tier3;
	for (const auto& s : segs)
	{
		const Vector3 a(static_cast<real_t>(s.dir_a.x), static_cast<real_t>(s.dir_a.y), static_cast<real_t>(s.dir_a.z));
		const Vector3 b(static_cast<real_t>(s.dir_b.x), static_cast<real_t>(s.dir_b.y), static_cast<real_t>(s.dir_b.z));
		if (s.tier >= 3) { tier3.append(a); tier3.append(b); }
		else if (s.tier == 2) { tier2.append(a); tier2.append(b); }
		else { tier1.append(a); tier1.append(b); }
	}
	out["tier1"] = tier1;
	out["tier2"] = tier2;
	out["tier3"] = tier3;
	out["radius_km"] = g_nav_graph.radius_km;
	return out;
}

bool ensure_ocean_cdf_built()
{
	const auto data = capitalist::planet::current_planet_data();
	if (!data)
	{
		return false;
	}

	if (g_ocean_cdf_planet.lock() == data && g_ocean_cdf.size() == static_cast<std::size_t>(kOceanCdfBins + 1))
	{
		return true;
	}

	if (g_bump_planet.lock() != data || g_bump_image.is_null())
	{
		const String path = String::utf8(data->config.bump_texture_path.c_str());
		g_bump_image = load_planet_image(path);
		g_bump_planet = data;
	}

	if (g_bump_image.is_null() || g_bump_image->is_empty())
	{
		return false;
	}

	g_texture_width = g_bump_image->get_width();
	g_texture_height = g_bump_image->get_height();
	build_ocean_cdf_from_image(g_bump_image, data);
	return g_ocean_cdf.size() == static_cast<std::size_t>(kOceanCdfBins + 1);
}

RegionCandidate build_region_candidate(int triangle_id)
{
    const auto data = capitalist::planet::current_planet_data();
    // Use the imported resource so sampling also works in exported games.
    // Keep the height texture imported losslessly and at full resolution.
    if (g_bump_planet.lock() != data || g_bump_image.is_null())
    {
        String path = String::utf8(data->config.bump_texture_path.c_str());
        g_bump_image = load_planet_image(path);
        g_bump_planet = data;
    }
    const Ref<Image> image = g_bump_image;
    if (image.is_null() || image->is_empty() || image->is_compressed())
    {
        Output("Height map unavailable; region activation requires valid height data.");
        return {};
    }
    g_bump_image = image;
    g_texture_width = image->get_width();
    g_texture_height = image->get_height();
    auto candidate = capitalist::planet::sample_region_candidate(data, triangle_id, 32,
        [](double u, double v) {
            const double px = u * g_texture_width - 0.5;
            const double py = v * g_texture_height - 0.5;
            const int x = static_cast<int>(std::floor(px));
            const int y = static_cast<int>(std::floor(py));
            const double fx = px - x, fy = py - y;
            const auto pixel = [](int sx, int sy) {
                return sample_bump_height(positive_mod(sx, g_texture_width), sy);
            };
            return (1.0-fy)*((1.0-fx)*pixel(x,y) + fx*pixel(x+1,y)) +
                fy*((1.0-fx)*pixel(x,y+1) + fx*pixel(x+1,y+1));
        });
    for (auto& sample : candidate.height_samples)
    {
        sample.texture_x = std::min(g_texture_width-1, static_cast<int>(sample.u*g_texture_width));
        sample.texture_y = std::min(g_texture_height-1, static_cast<int>(sample.v*g_texture_height));
    }
    return candidate;
}

void print_region_candidate_summary(const RegionCandidate& candidate)
{
	Output("Selected L2 triangle id: %d", candidate.triangle_id);
	Output(
		"A xyz km: %.2f, %.2f, %.2f",
		static_cast<double>(candidate.planet_a.x),
		static_cast<double>(candidate.planet_a.y),
		static_cast<double>(candidate.planet_a.z)
	);
	Output(
		"B xyz km: %.2f, %.2f, %.2f",
		static_cast<double>(candidate.planet_b.x),
		static_cast<double>(candidate.planet_b.y),
		static_cast<double>(candidate.planet_b.z)
	);
	Output(
		"C xyz km: %.2f, %.2f, %.2f",
		static_cast<double>(candidate.planet_c.x),
		static_cast<double>(candidate.planet_c.y),
		static_cast<double>(candidate.planet_c.z)
	);
	Output("Center lat/lon: %.4f, %.4f",
		candidate.center_latitude_deg,
		candidate.center_longitude_deg);
	Output("Bump height samples stored: %d",
		static_cast<int>(candidate.height_samples.size()));
	Output("Average bump height: %.4f", candidate.average_bump_height);
}

void update_selected_triangle_surface(MeshInstance3D* planet, int triangle_id)
{
	if (!planet)
	{
		return;
	}

	Ref<Mesh> current_mesh = planet->get_mesh();
	Ref<ArrayMesh> array_mesh = current_mesh;

	if (array_mesh.is_null() || array_mesh->get_surface_count() <= kHighlightSurface)
	{
		Output("Selected triangle surface is missing.");
		return;
	}

	const PackedVector3Array selected_vertices =
		make_single_triangle_highlight_vertices(triangle_id);

	array_mesh->surface_update_vertex_region(
		kHighlightSurface,
		0,
		selected_vertices.to_byte_array()
	);
}

int find_nearest_triangle(const Vector3& surface_direction)
{
	const capitalist::planet::IcoSphereGrid& grid = get_grid();

	int best_id = -1;
	double best_score = -2.0;

	for (std::size_t i = 0; i < grid.triangles.size(); ++i)
	{
		const Vector3 center_direction =
			triangle_center_direction(grid, grid.triangles[i]);

		const double score = static_cast<double>(center_direction.dot(surface_direction));

		if (score > best_score)
		{
			best_score = score;
			best_id = static_cast<int>(i);
		}
	}

	return best_id;
}

int select_triangle_from_ray_impl(Vector3 ray_origin,
								  Vector3 ray_direction)
{
	if (ray_direction.length_squared() <= 0.0f)
	{
		return -1;
	}

	ray_direction = ray_direction.normalized();

	const double render_radius_km =
		capitalist::planet::current_planet_config().radius_km;
	const double radius_squared = render_radius_km * render_radius_km;
	const double origin_dot_direction =
		static_cast<double>(ray_origin.dot(ray_direction));
	const double origin_dot_origin =
		static_cast<double>(ray_origin.dot(ray_origin));

	const double b = 2.0 * origin_dot_direction;
	const double c = origin_dot_origin - radius_squared;
	const double discriminant = b * b - 4.0 * c;

	if (discriminant < 0.0)
	{
		Output("No globe hit.");
		return -1;
	}

	const double root = std::sqrt(discriminant);
	double hit_distance = (-b - root) * 0.5;

	if (hit_distance < 0.0)
	{
		hit_distance = (-b + root) * 0.5;
	}

	if (hit_distance < 0.0)
	{
		Output("No globe hit in front of camera.");
		return -1;
	}

	const Vector3 hit_point =
		ray_origin + ray_direction * static_cast<real_t>(hit_distance);
	const Vector3 surface_direction = hit_point.normalized();

	const int triangle_id = find_nearest_triangle(surface_direction);
	if (triangle_id < 0)
	{
		Output("No L2 triangle selected.");
		return -1;
	}

	bool extend_selection = false;
	Input* input = Input::get_singleton();
	if (input)
	{
		extend_selection = input->is_key_pressed(KEY_CTRL);
	}

	if (extend_selection)
	{
		capitalist::planet::toggle_l2_triangle_selection(triangle_id);
	}
	else
	{
		capitalist::planet::set_single_l2_triangle_selection(triangle_id);
	}

	const RegionCandidate candidate = build_region_candidate(triangle_id);
	capitalist::planet::set_selected_region_candidate(candidate);
	print_region_candidate_summary(candidate);
	Output(
		"Selected L2 triangles total: %d",
		static_cast<int>(capitalist::planet::selected_l2_triangle_ids().size())
	);

	return triangle_id;
}

void rebuild_planet_mesh_impl(MeshInstance3D* planet)
{
	if (!planet)
	{
		return;
	}

	const double start_time = GetTime();

	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	const capitalist::planet::PlanetMeshStats& stats =
		capitalist::planet::current_l2_mesh_stats();
	const capitalist::planet::IcoSphereGrid& grid = get_grid();

	Output(
		"%s L2 grid ready: frequency %d, %d vertices, %d triangles",
		config.body_name.c_str(),
		stats.frequency,
		static_cast<int>(grid.vertices.size()),
		static_cast<int>(grid.triangles.size())
	);

	const int render_vertex_count =
		static_cast<int>(grid.triangles.size() * 3);

	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array uvs;
	PackedVector3Array edge_vertices;
	PackedInt32Array edge_indices;

	vertices.resize(render_vertex_count);
	normals.resize(render_vertex_count);
	uvs.resize(render_vertex_count);
	edge_vertices.resize(static_cast<int>(grid.vertices.size()));
	edge_indices.resize(static_cast<int>(grid.triangles.size() * 6));

	int cursor = 0;
	int edge_index_cursor = 0;

	for (std::size_t i = 0; i < grid.vertices.size(); ++i)
	{
		edge_vertices.set(static_cast<int>(i), lifted_vertex(grid.vertices[i], kEdgeLift));
	}

	for (const capitalist::planet::TriangleIndex& triangle : grid.triangles)
	{
		Vector3 tri_vertices[3] = {
			to_godot_vec3(grid.vertices[triangle.a]),
			to_godot_vec3(grid.vertices[triangle.b]),
			to_godot_vec3(grid.vertices[triangle.c])
		};

		Vector2 tri_uvs[3] = {
			sphere_uv(tri_vertices[0]),
			sphere_uv(tri_vertices[1]),
			sphere_uv(tri_vertices[2])
		};

		fix_triangle_uv_seam(tri_uvs);

		for (int i = 0; i < 3; ++i)
		{
			vertices.set(cursor, tri_vertices[i]);
			normals.set(cursor, tri_vertices[i].normalized());
			uvs.set(cursor, tri_uvs[i]);
			cursor += 1;
		}

		edge_indices.set(edge_index_cursor++, triangle.a);
		edge_indices.set(edge_index_cursor++, triangle.b);
		edge_indices.set(edge_index_cursor++, triangle.b);
		edge_indices.set(edge_index_cursor++, triangle.c);
		edge_indices.set(edge_index_cursor++, triangle.c);
		edge_indices.set(edge_index_cursor++, triangle.a);
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);

	Array edge_arrays;
	edge_arrays.resize(Mesh::ARRAY_MAX);
	edge_arrays[Mesh::ARRAY_VERTEX] = edge_vertices;
	edge_arrays[Mesh::ARRAY_INDEX] = edge_indices;

	Array highlight_arrays;
	highlight_arrays.resize(Mesh::ARRAY_MAX);
	highlight_arrays[Mesh::ARRAY_VERTEX] = make_single_triangle_highlight_vertices(-1);

	mesh->add_surface_from_arrays(
		Mesh::PRIMITIVE_TRIANGLES,
		highlight_arrays,
		TypedArray<Array>(),
		Dictionary(),
		BitField<Mesh::ArrayFormat>(Mesh::ARRAY_FLAG_USE_DYNAMIC_UPDATE)
	);

	Ref<StandardMaterial3D> material;
	material.instantiate();

	String bump_path = String::utf8(config.bump_texture_path.c_str());
	Ref<Texture2D> texture = load_planet_texture(bump_path);

	if (texture.is_valid())
	{
		material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
	}
	else
	{
		Output("Planet texture failed to load: %s", config.bump_texture_path.c_str());
	}

	material->set_roughness(1.0f);
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	material->set_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT, true);
	material->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);

	if (capitalist::planet::is_sea_level_committed())
	{
		g_current_sea_level = capitalist::planet::committed_sea_level();
	}
	else
	{
		g_current_sea_level = capitalist::planet::default_sc_sea_level();
	}

	Ref<Shader> shader = ResourceLoader::get_singleton()->load(
		String("res://UI/Shaders/planet_surface.gdshader")
	);

	if (shader.is_valid())
	{
		Ref<ShaderMaterial> shader_mat;
		shader_mat.instantiate();
		shader_mat->set_shader(shader);
		if (texture.is_valid())
		{
			shader_mat->set_shader_parameter(StringName("bump_texture"), texture);
		}
		shader_mat->set_shader_parameter(StringName("sea_level"), static_cast<real_t>(g_current_sea_level));
		mesh->surface_set_material(0, shader_mat);
		g_planet_shader_material = shader_mat;
	}
	else
	{
		mesh->surface_set_material(0, material);
	}

	Ref<StandardMaterial3D> edge_material;
	edge_material.instantiate();
	edge_material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	edge_material->set_albedo(Color(0.80f, 0.48f, 0.96f, g_grid_visible ? 0.62f : 0.0f));
	edge_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	edge_material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	g_planet_edge_material = edge_material;

	Ref<ArrayMesh> edge_mesh;
	edge_mesh.instantiate();
	edge_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, edge_arrays);
	edge_mesh->surface_set_material(0, edge_material);

	MeshInstance3D* grid_node = get_or_create_grid_wireframe_node(planet);
	if (grid_node)
	{
		grid_node->set_mesh(edge_mesh);
		grid_node->set_visible(g_grid_visible);
	}

	register_planet_instance(planet);

	Ref<StandardMaterial3D> highlight_material;
	highlight_material.instantiate();
	highlight_material->set_albedo(Color(1.0f, 1.0f, 1.0f, 1.0f));
	highlight_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	highlight_material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	mesh->surface_set_material(kHighlightSurface, highlight_material);

	planet->set_mesh(mesh);

	Output(
		"C++ globe mesh: %d grid vertices, %d triangles, %d render vertices, %.2f sec",
		static_cast<int>(grid.vertices.size()),
		static_cast<int>(grid.triangles.size()),
		render_vertex_count,
		GetTime() - start_time
	);
}
}

JENOVA_SCRIPT_BEGIN

static MeshInstance3D* s_planet_node = nullptr;

void OnAwake(Caller* instance)
{
	s_planet_node = GetSelf<MeshInstance3D>(instance);
}

void OnReady(Caller* instance)
{
	MeshInstance3D* planet = GetSelf<MeshInstance3D>(instance);
	if (!planet)
	{
		return;
	}

	s_planet_node = planet;
	register_planet_instance(planet);
	rebuild_planet_mesh_impl(planet);
}

int select_triangle_from_ray(Vector3 ray_origin, Vector3 ray_direction)
{
	return select_triangle_from_ray_impl(ray_origin, ray_direction);
}

int select_triangle_from_ray_for_planet(Variant planet_value,
										Vector3 ray_origin,
										Vector3 ray_direction)
{
	return select_triangle_from_ray_impl(ray_origin, ray_direction);
}

void refresh_selection_highlight()
{
	const std::vector<int>& selected_ids =
		capitalist::planet::selected_l2_triangle_ids();
	const int triangle_id = selected_ids.empty() ? -1 : selected_ids.back();
	refresh_registered_selection_highlights(triangle_id);
}

void clear_l2_triangle_selection()
{
	capitalist::planet::clear_l2_triangle_selection();
	refresh_registered_selection_highlights(-1);
}

void clear_active_regions()
{
	capitalist::planet::clear_active_regions();
}

void refresh_selection_highlight_for_planet(Variant planet_value)
{
	MeshInstance3D* planet =
		Object::cast_to<MeshInstance3D>(planet_value);
	const std::vector<int>& selected_ids =
		capitalist::planet::selected_l2_triangle_ids();
	const int triangle_id = selected_ids.empty() ? -1 : selected_ids.back();
	register_planet_instance(planet);
	refresh_registered_selection_highlights(triangle_id);
}

void OnDestroy()
{
	s_planet_node = nullptr;
}

void bake_river_portals_for_active_region(int region_index, int triangle_id)
{
	if (region_index < 0 || triangle_id < 0)
	{
		return;
	}
	std::vector<capitalist::SavedRiverPortal> saved;
	if (ensure_nav_graph_ready() && triangle_id < g_nav_graph.triangle_count)
	{
		const auto portals = g_nav_graph.get_river_portals(triangle_id, 4u);
		saved.reserve(portals.size());
		for (const auto& p : portals)
		{
			capitalist::SavedRiverPortal sp;
			sp.edge_index = p.edge_index;
			sp.t = p.t;
			sp.is_incoming = p.is_incoming;
			sp.flow = p.flow;
			sp.tier = p.tier;
			saved.push_back(sp);
		}
	}
	capitalist::planet::set_region_river_portals(region_index, saved);
}

int activate_selected_region()
{
	if (!capitalist::planet::is_sea_level_committed())
	{
		Output("Cannot activate selected region candidate: sea level has not been committed.");
		return -1;
	}
	const int active_region_index =
		capitalist::planet::activate_selected_region_candidate();

	if (active_region_index < 0)
	{
		Output("No selected region candidate to activate.");
		return -1;
	}

	const auto& regions = capitalist::planet::active_regions();
	if (active_region_index < static_cast<int>(regions.size()))
	{
		bake_river_portals_for_active_region(active_region_index, regions[static_cast<std::size_t>(active_region_index)].triangle_id);
	}

	Output(
		"Activated region index: %d, active regions total: %d",
		active_region_index,
		static_cast<int>(capitalist::planet::active_regions().size())
	);

	return active_region_index;
}

int activate_triangle_region(int triangle_id)
{
	if (!capitalist::planet::is_sea_level_committed())
	{
		Output("Cannot activate triangle %d: sea level has not been committed.", triangle_id);
		return -1;
	}
	const RegionCandidate candidate = build_region_candidate(triangle_id);
	if (!capitalist::planet::is_valid_region_candidate(candidate))
	{
		Output("No valid L2 triangle to activate: %d", triangle_id);
		return -1;
	}

	capitalist::planet::set_selected_region_candidate(candidate);

	const int active_region_index =
		capitalist::planet::activate_region_candidate(candidate);

	if (active_region_index < 0)
	{
		Output("L2 triangle activation failed: %d", triangle_id);
		return -1;
	}

	bake_river_portals_for_active_region(active_region_index, triangle_id);

	Output(
		"Activated region index: %d, active regions total: %d",
		active_region_index,
		static_cast<int>(capitalist::planet::active_regions().size())
	);

	return static_cast<int64_t>(active_region_index);
}

int get_active_region_index_for_triangle(int triangle_id)
{
	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	return capitalist::planet::find_active_region_index(config.body_name, triangle_id);
}

PackedInt32Array get_active_triangle_ids()
{
	PackedInt32Array ids;
	const auto& regions = capitalist::planet::active_regions();
	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	for (const auto& r : regions)
	{
		if (r.body_name == config.body_name)
		{
			ids.append(r.triangle_id);
		}
	}
	return ids;
}

void set_sea_level(double val)
{
	if (capitalist::planet::is_sea_level_committed())
	{
		return;
	}
	g_current_sea_level = std::clamp(val, 0.0, 1.0);
	if (g_planet_shader_material.is_valid())
	{
		g_planet_shader_material->set_shader_parameter(
			StringName("sea_level"),
			static_cast<real_t>(g_current_sea_level)
		);
	}
}

void commit_sea_level(double val)
{
	g_current_sea_level = std::clamp(val, 0.0, 1.0);
	g_nav_planet.reset();
	g_nav_graph = capitalist::planet::nav::NavGraph{};
	if (g_planet_shader_material.is_valid())
	{
		g_planet_shader_material->set_shader_parameter(
			StringName("sea_level"),
			static_cast<real_t>(g_current_sea_level)
		);
	}
	capitalist::planet::commit_sea_level(val);
	Output("Sea level committed at %.4f", val);
}

double is_sea_level_committed()
{
	return capitalist::planet::is_sea_level_committed() ? 1.0 : 0.0;
}

void uncommit_sea_level()
{
	if (capitalist::planet::can_uncommit_sea_level())
	{
		capitalist::planet::uncommit_sea_level();
		Output("Sea level uncommitted.");
	}
}

double get_sea_level()
{
	if (capitalist::planet::is_sea_level_committed())
	{
		return capitalist::planet::committed_sea_level();
	}
	return g_current_sea_level;
}

void reset_sea_level_to_default()
{
	set_sea_level(capitalist::planet::default_sc_sea_level());
}

double get_default_sea_level()
{
	return capitalist::planet::default_sc_sea_level();
}

double get_ocean_percentage(double sea_level)
{
	if (!ensure_ocean_cdf_built())
	{
		return -1.0;
	}

	const double clamped = std::clamp(sea_level, 0.0, 1.0);
	const double pos = clamped * kOceanCdfBins;
	const int idx0 = std::clamp(static_cast<int>(std::floor(pos)), 0, kOceanCdfBins);
	const int idx1 = std::min(idx0 + 1, kOceanCdfBins);
	const double frac = pos - idx0;
	const double fraction = g_ocean_cdf[idx0] * (1.0 - frac) + g_ocean_cdf[idx1] * frac;
	return std::clamp(fraction * 100.0, 0.0, 100.0);
}

void set_grid_visible(int visible)
{
	g_grid_visible = (visible != 0);
	const Color grid_albedo = Color(0.80f, 0.48f, 0.96f, g_grid_visible ? 0.62f : 0.0f);

	if (g_planet_edge_material.is_valid())
	{
		g_planet_edge_material->set_albedo(grid_albedo);
	}

	auto update_planet_grid = [grid_albedo](MeshInstance3D* planet) {
		if (!planet) return;
		Node* child = planet->get_node_or_null(NodePath(kGridWireframeNodeName));
		if (!child)
		{
			child = planet->find_child(String(kGridWireframeNodeName), true, false);
		}
		MeshInstance3D* grid_node = Object::cast_to<MeshInstance3D>(child);
		if (grid_node)
		{
			grid_node->set_visible(g_grid_visible);
			Ref<Mesh> m = grid_node->get_mesh();
			if (m.is_valid() && m->get_surface_count() > 0)
			{
				Ref<StandardMaterial3D> mat = m->surface_get_material(0);
				if (mat.is_valid())
				{
					mat->set_albedo(grid_albedo);
				}
			}
		}
	};

	for (uint64_t instance_id : g_planet_instance_ids)
	{
		MeshInstance3D* planet = get_registered_planet(instance_id);
		update_planet_grid(planet);
	}

	if (s_planet_node)
	{
		update_planet_grid(s_planet_node);
	}
}

int is_grid_visible()
{
	return g_grid_visible ? 1 : 0;
}

String get_planet_name()
{
	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	return String::utf8(config.body_name.c_str());
}

double get_planet_radius_km()
{
	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	return config.radius_km;
}

double get_triangle_count()
{
	const capitalist::planet::PlanetMeshStats& stats =
		capitalist::planet::current_l2_mesh_stats();
	return static_cast<double>(stats.actual_triangle_count);
}

double get_grid_frequency()
{
	const capitalist::planet::PlanetMeshStats& stats =
		capitalist::planet::current_l2_mesh_stats();
	return static_cast<double>(stats.frequency);
}

double get_average_side_km()
{
	const capitalist::planet::PlanetMeshStats& stats =
		capitalist::planet::current_l2_mesh_stats();
	if (stats.actual_triangle_count <= 0) return 100.0;
	return std::sqrt(stats.planet_area_km2 / (static_cast<double>(stats.actual_triangle_count) * (std::sqrt(3.0) / 4.0)));
}

void reload_mesh()
{
	if (!s_planet_node && !g_planet_instance_ids.empty())
	{
		s_planet_node = get_registered_planet(g_planet_instance_ids.back());
	}
	if (s_planet_node)
	{
		rebuild_planet_mesh_impl(s_planet_node);
	}
}

PackedStringArray get_available_planet_bodies(const String& folder_path)
{
	PackedStringArray result;
	String folder = folder_path.strip_edges().replace("\\", "/");
	while (folder.ends_with("/"))
	{
		folder = folder.substr(0, folder.length() - 1);
	}

	Ref<DirAccess> dir = DirAccess::open(folder);
	if (!dir.is_valid())
	{
		return result;
	}

	String sc_res_path = "";
	dir->list_dir_begin();
	String file_name = dir->get_next();
	while (!file_name.is_empty())
	{
		if (!dir->current_is_dir() && file_name.to_lower().ends_with(".sc"))
		{
			sc_res_path = folder + "/" + file_name;
			break;
		}
		file_name = dir->get_next();
	}

	if (sc_res_path.is_empty())
	{
		return result;
	}

	String resolved_sc_path = (sc_res_path.begins_with("res://") || sc_res_path.begins_with("user://"))
		? ProjectSettings::get_singleton()->globalize_path(sc_res_path)
		: sc_res_path;

	const std::vector<std::string> names = capitalist::planet::sc_list_planet_names(resolved_sc_path.utf8().get_data());
	for (const auto& name : names)
	{
		result.append(String::utf8(name.c_str()));
	}
	return result;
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
		folder = "res://assets/0.6 atm";
	}

	String body_to_find = target_body.strip_edges();
	if (body_to_find.is_empty())
	{
		body_to_find = "A2";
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
		100.0,
		bump_utf8.get_data()
	);

	if (!ok)
	{
		Output("Planet runtime config failed: %s", body_name);
		return false;
	}

	// Reset committed sea level flag when loading a new planet in editor
	capitalist::planet::uncommit_sea_level();

	// Invalidate cached bump image, ocean CDF & nav graph
	g_bump_image.unref();
	g_bump_planet.reset();
	g_ocean_cdf.clear();
	g_ocean_cdf_planet.reset();
	g_nav_planet.reset();
	g_nav_graph = capitalist::planet::nav::NavGraph{};

	if (!s_planet_node && !g_planet_instance_ids.empty())
	{
		s_planet_node = get_registered_planet(g_planet_instance_ids.back());
	}
	if (s_planet_node)
	{
		rebuild_planet_mesh_impl(s_planet_node);
	}
	return true;
}

Dictionary compute_globe_routes(PackedInt32Array triangle_ids)
{
	return compute_globe_routes_impl(triangle_ids);
}

Dictionary get_triangle_nav_info(int triangle_id)
{
	return get_triangle_nav_info_impl(triangle_id);
}

Array get_region_river_portals(int triangle_id, int min_flow)
{
	return get_region_river_portals_impl(triangle_id, min_flow);
}

Dictionary get_global_river_lines(int min_flow)
{
	return get_global_river_lines_impl(min_flow);
}

JENOVA_SCRIPT_END
