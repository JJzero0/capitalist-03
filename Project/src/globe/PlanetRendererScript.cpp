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
#include <Godot/variant/packed_color_array.hpp>
#include <Godot/variant/packed_float32_array.hpp>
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
#include <src/globe/GlobeClimate.h>
#include <src/globe/GlobeNavGraph.h>
#include <src/globe/PlanetBakeCache.h>
#include <src/globe/PlanetRuntime.h>
#include <src/globe/SCBodyReader.h>
#include <src/simulation/Simulation.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstring>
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
constexpr double kClimateOverlayLift = 11.0;
constexpr double kHighlightLift = 40.0;
constexpr int kHighlightSurface = 1;
constexpr const char* kSelectionHighlightNodeName = "SelectionHighlight";
constexpr const char* kGridWireframeNodeName = "GridWireframe";
constexpr const char* kClimateOverlayNodeName = "ClimateOverlay";

int g_texture_width = 0;
int g_texture_height = 0;
Ref<Image> g_bump_image;
std::weak_ptr<const capitalist::PlanetData> g_bump_planet;
constexpr int kOceanCdfBins = 4096;
std::vector<double> g_ocean_cdf;
std::weak_ptr<const capitalist::PlanetData> g_ocean_cdf_planet;
std::vector<uint8_t> g_climate_rgba_bytes;
std::weak_ptr<const capitalist::PlanetData> g_climate_geom_planet;
int g_climate_geom_tri_count = 0;
int g_climate_tex_w = 0;
int g_climate_tex_h = 0;
std::vector<uint64_t> g_planet_instance_ids;
Ref<ShaderMaterial> g_planet_shader_material;
Ref<StandardMaterial3D> g_planet_edge_material;
double g_current_sea_level = 0.5604;
bool g_grid_visible = false;

inline capitalist::planet::nav::NavGraph& shared_nav_graph()
{
	return capitalist::planet::shared_planet_bake_cache().nav_graph;
}

inline capitalist::planet::climate::GlobeClimateField& shared_climate_field()
{
	return capitalist::planet::shared_planet_bake_cache().climate_field;
}

// Fast direct-memory pixel sampler for uncompressed bump images (avoids Image::get_pixel per-call overhead)
struct FastBumpSampler
{
	Ref<Image> img;
	PackedByteArray bytes;
	const uint8_t* ptr = nullptr;
	int w = 0;
	int h = 0;
	int mode = 0; // 0=fallback get_pixel, 1=L8, 2=LA8, 3=RGB8, 4=RGBA8

	bool init(const Ref<Image>& src)
	{
		if (src.is_null() || src->is_empty()) return false;
		img = src;
		if (img->is_compressed())
		{
			Ref<Image> copy = img->duplicate();
			if (copy.is_null() || copy->decompress() != OK) return false;
			img = copy;
		}
		w = img->get_width();
		h = img->get_height();
		if (w <= 0 || h <= 0) return false;

		bytes = img->get_data();
		ptr = bytes.ptr();
		const int64_t byte_len = bytes.size();
		const Image::Format fmt = img->get_format();
		if (fmt == Image::FORMAT_L8 && byte_len >= static_cast<int64_t>(w) * h) mode = 1;
		else if (fmt == Image::FORMAT_LA8 && byte_len >= static_cast<int64_t>(w) * h * 2) mode = 2;
		else if (fmt == Image::FORMAT_RGB8 && byte_len >= static_cast<int64_t>(w) * h * 3) mode = 3;
		else if (fmt == Image::FORMAT_RGBA8 && byte_len >= static_cast<int64_t>(w) * h * 4) mode = 4;
		else mode = 0;
		return true;
	}

	bool is_thread_safe() const { return mode != 0; }

	double sample_xy(int x, int y) const
	{
		const int cx = std::clamp(x, 0, w - 1);
		const int cy = std::clamp(y, 0, h - 1);
		const std::size_t idx = static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(cx);
		constexpr double inv_255 = 1.0 / 255.0;
		constexpr double inv_255_3 = 1.0 / (255.0 * 3.0);
		switch (mode)
		{
			case 1: return static_cast<double>(ptr[idx]) * inv_255;
			case 2: return static_cast<double>(ptr[idx * 2]) * inv_255;
			case 3:
			{
				const std::size_t b = idx * 3;
				return static_cast<double>(static_cast<int>(ptr[b]) + ptr[b + 1] + ptr[b + 2]) * inv_255_3;
			}
			case 4:
			{
				const std::size_t b = idx * 4;
				return static_cast<double>(static_cast<int>(ptr[b]) + ptr[b + 1] + ptr[b + 2]) * inv_255_3;
			}
			default:
			{
				const Color c = img->get_pixel(cx, cy);
				return std::clamp((static_cast<double>(c.r) + c.g + c.b) / 3.0, 0.0, 1.0);
			}
		}
	}

	double sample_uv_nearest(double u, double v) const
	{
		const double fu = u - std::floor(u);
		int x = static_cast<int>(fu * static_cast<double>(w));
		if (x >= w) x -= w;
		if (x < 0) x += w;
		int y = static_cast<int>(std::clamp(v, 0.0, 0.999999) * static_cast<double>(h));
		if (y >= h) y = h - 1;
		if (y < 0) y = 0;
		return sample_xy(x, y);
	}
};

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
		// Mipmaps filter out 8-bit shelf dithering (e.g. Earth 142/143 in North Sea / English Channel)
		if (!img->has_mipmaps() && !img->is_compressed())
		{
			img->generate_mipmaps();
		}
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
	const double active_sea = capitalist::planet::is_sea_level_committed()
		? capitalist::planet::committed_sea_level()
		: g_current_sea_level;
	double ms = 0.0;
	bool cached = false;
	std::string cache_path;
	const bool ok = capitalist::planet::ensure_shared_nav_graph_baked(
		active_sea, &g_bump_image, &g_bump_planet, &ms, &cached, &cache_path);
	if (ok && g_bump_image.is_valid())
	{
		g_texture_width = g_bump_image->get_width();
		g_texture_height = g_bump_image->get_height();
	}
	if (ok && !cache_path.empty())
	{
		Output("%s globe nav graph: %s (%.1f ms)",
			cached ? "Loaded cached" : "Baked & cached", cache_path.c_str(), ms);
	}
	if (out_ms) *out_ms = ms;
	if (out_cached) *out_cached = cached;
	return ok;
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

	const auto& nav_graph = shared_nav_graph();
	const double radius_km = nav_graph.radius_km;
	const auto& centers = nav_graph.unit_centers;
	const int n_tris = nav_graph.triangle_count;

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
			const auto leg = shared_nav_graph().find_route(a, b, mode);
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
	if (!ensure_nav_graph_ready()) return info;
	const auto& nav_graph = shared_nav_graph();
	if (triangle_id < 0 || triangle_id >= nav_graph.triangle_count)
	{
		return info;
	}
	const auto& nt = nav_graph.triangles[triangle_id];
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
	if (!ensure_nav_graph_ready()) return out;
	const auto& nav_graph = shared_nav_graph();
	if (triangle_id < 0 || triangle_id >= nav_graph.triangle_count)
	{
		return out;
	}
	const uint32_t mf = static_cast<uint32_t>(std::max(1, min_flow));
	const auto portals = nav_graph.get_river_portals(triangle_id, mf);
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
	const auto& nav_graph = shared_nav_graph();
	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	const uint32_t mf = static_cast<uint32_t>(std::max(1, min_flow));
	const auto segs = nav_graph.get_global_river_segments(grid, mf);

	int64_t t1_cnt = 0, t2_cnt = 0, t3_cnt = 0;
	for (const auto& s : segs)
	{
		if (s.tier >= 3) t3_cnt += 2;
		else if (s.tier == 2) t2_cnt += 2;
		else t1_cnt += 2;
	}
	PackedVector3Array tier1, tier2, tier3;
	tier1.resize(t1_cnt);
	tier2.resize(t2_cnt);
	tier3.resize(t3_cnt);
	Vector3* p1 = tier1.ptrw();
	Vector3* p2 = tier2.ptrw();
	Vector3* p3 = tier3.ptrw();
	int64_t i1 = 0, i2 = 0, i3 = 0;
	for (const auto& s : segs)
	{
		const Vector3 a(static_cast<real_t>(s.dir_a.x), static_cast<real_t>(s.dir_a.y), static_cast<real_t>(s.dir_a.z));
		const Vector3 b(static_cast<real_t>(s.dir_b.x), static_cast<real_t>(s.dir_b.y), static_cast<real_t>(s.dir_b.z));
		if (s.tier >= 3) { p3[i3++] = a; p3[i3++] = b; }
		else if (s.tier == 2) { p2[i2++] = a; p2[i2++] = b; }
		else { p1[i1++] = a; p1[i1++] = b; }
	}
	out["tier1"] = tier1;
	out["tier2"] = tier2;
	out["tier3"] = tier3;
	out["radius_km"] = nav_graph.radius_km;
	return out;
}

void invalidate_climate_cache()
{
	capitalist::planet::shared_planet_bake_cache().invalidate_climate();
	g_climate_geom_planet.reset();
	g_climate_geom_tri_count = 0;
	g_climate_tex_w = 0;
	g_climate_tex_h = 0;
	g_climate_rgba_bytes.clear();
}

bool ensure_climate_ready(double* out_ms = nullptr)
{
	const double active_sea = capitalist::planet::is_sea_level_committed()
		? capitalist::planet::committed_sea_level()
		: g_current_sea_level;
	double ms = 0.0;
	bool rebuilt = false;
	const bool ok = capitalist::planet::ensure_shared_climate_baked(
		active_sea, &g_bump_image, &g_bump_planet, &ms, &rebuilt);
	if (out_ms) *out_ms = ms;
	if (ok && rebuilt)
	{
		const auto& cf = shared_climate_field();
		Output(
			"Climate field baked for %s (%d tris, obl=%.2f deg, hum=%.2f, seed=%llu, locked=%d) in %.1f ms",
			cf.body_name.c_str(),
			cf.triangle_count,
			cf.obliquity_deg,
			cf.global_humidity_scale,
			static_cast<unsigned long long>(cf.profile.input_climate_seed),
			cf.is_tidally_locked ? 1 : 0,
			ms
		);
	}
	return ok;
}

MeshInstance3D* get_or_create_climate_overlay_node(MeshInstance3D* planet)
{
	if (!planet) return nullptr;
	Node* existing = planet->get_node_or_null(NodePath(kClimateOverlayNodeName));
	if (MeshInstance3D* existing_mi = Object::cast_to<MeshInstance3D>(existing))
	{
		return existing_mi;
	}
	MeshInstance3D* overlay = memnew(MeshInstance3D);
	overlay->set_name(StringName(kClimateOverlayNodeName));
	overlay->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(String(
		"shader_type spatial;\n"
		"render_mode unshaded, cull_disabled, blend_mix, depth_draw_never;\n"
		"uniform sampler2D tri_color_tex : filter_nearest, repeat_disable;\n"
		"void fragment() {\n"
		"    vec4 c = texelFetch(tri_color_tex, ivec2(UV + vec2(0.5)), 0);\n"
		"    if (c.a < 0.002) { discard; }\n"
		"    ALBEDO = c.rgb;\n"
		"    ALPHA = c.a;\n"
		"}\n"
	));
	Ref<ShaderMaterial> mat;
	mat.instantiate();
	mat->set_shader(shader);
	mat->set_render_priority(8);
	overlay->set_material_override(mat);
	overlay->set_visible(false);
	planet->add_child(overlay);
	return overlay;
}

void apply_era_sea_level_shader(double he_year)
{
	if (!g_planet_shader_material.is_valid()) return;
	double eff = g_current_sea_level;
	if (ensure_climate_ready())
	{
		eff = shared_climate_field().effective_sea_level(he_year);
	}
	g_planet_shader_material->set_shader_parameter(
		StringName("sea_level"),
		static_cast<real_t>(eff)
	);
}

bool update_climate_overlay_impl(MeshInstance3D* planet, int mode_int, double orbital_phase, double he_year)
{
	if (!planet) return false;
	MeshInstance3D* overlay = get_or_create_climate_overlay_node(planet);
	if (!overlay) return false;

	apply_era_sea_level_shader(he_year);

	const auto mode = static_cast<capitalist::planet::climate::OverlayMode>(std::clamp(mode_int, 0, 4));
	if (mode == capitalist::planet::climate::OVERLAY_OFF)
	{
		overlay->set_visible(false);
		return true;
	}
	if (!ensure_climate_ready())
	{
		overlay->set_visible(false);
		return false;
	}

	const auto planet_data = capitalist::planet::current_planet_data();
	const auto& grid = get_grid();
	const int tri_count = static_cast<int>(grid.triangles.size());
	if (tri_count <= 0 || tri_count != shared_climate_field().triangle_count)
	{
		overlay->set_visible(false);
		return false;
	}

	// Build the static climate overlay mesh ONCE per planet (2D texel coordinate stored in UV);
	// subsequent season/era/mode updates only upload a compact ~1 MB RGBA8 lookup texture!
	constexpr int kTexWidth = 1024;
	const int tex_h = (tri_count + kTexWidth - 1) / kTexWidth;
	const bool needs_mesh_rebuild =
		(g_climate_geom_planet.lock() != planet_data) ||
		(g_climate_geom_tri_count != tri_count) ||
		(g_climate_tex_w != kTexWidth) ||
		(g_climate_tex_h != tex_h) ||
		overlay->get_mesh().is_null();

	if (needs_mesh_rebuild)
	{
		const std::size_t vcount_unique = grid.vertices.size();
		std::vector<Vector3> lifted_unique(vcount_unique);
		const double radius_km = planet_data->config.radius_km + kClimateOverlayLift;
		for (std::size_t i = 0; i < vcount_unique; ++i)
		{
			const auto u = capitalist::planet::normalize(grid.vertices[i]);
			lifted_unique[i] = Vector3(
				static_cast<real_t>(u.x * radius_km),
				static_cast<real_t>(u.y * radius_km),
				static_cast<real_t>(u.z * radius_km)
			);
		}

		const int64_t vert_count = static_cast<int64_t>(tri_count) * 3;
		PackedVector3Array verts;
		verts.resize(vert_count);
		Vector3* vptr = verts.ptrw();

		PackedVector2Array uvs;
		uvs.resize(vert_count);
		Vector2* uvptr = uvs.ptrw();

		for (int t = 0; t < tri_count; ++t)
		{
			const auto& tri = grid.triangles[static_cast<std::size_t>(t)];
			const int64_t base = static_cast<int64_t>(t) * 3;
			vptr[base + 0] = lifted_unique[static_cast<std::size_t>(tri.a)];
			vptr[base + 1] = lifted_unique[static_cast<std::size_t>(tri.b)];
			vptr[base + 2] = lifted_unique[static_cast<std::size_t>(tri.c)];
			const Vector2 tc(static_cast<real_t>(t % kTexWidth), static_cast<real_t>(t / kTexWidth));
			uvptr[base + 0] = tc;
			uvptr[base + 1] = tc;
			uvptr[base + 2] = tc;
		}

		Ref<ArrayMesh> mesh;
		mesh.instantiate();
		Array arrays;
		arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = verts;
		arrays[Mesh::ARRAY_TEX_UV] = uvs;
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
		overlay->set_mesh(mesh);

		g_climate_geom_planet = planet_data;
		g_climate_geom_tri_count = tri_count;
		g_climate_tex_w = kTexWidth;
		g_climate_tex_h = tex_h;
		g_climate_rgba_bytes.assign(static_cast<std::size_t>(kTexWidth) * static_cast<std::size_t>(tex_h) * 4, 0);
	}

	shared_climate_field().fill_overlay_rgba8(mode, orbital_phase, he_year, g_climate_rgba_bytes.data());

	PackedByteArray pba;
	pba.resize(static_cast<int64_t>(g_climate_rgba_bytes.size()));
	if (!g_climate_rgba_bytes.empty())
	{
		std::memcpy(pba.ptrw(), g_climate_rgba_bytes.data(), g_climate_rgba_bytes.size());
	}
	Ref<Image> img = Image::create_from_data(kTexWidth, tex_h, false, Image::FORMAT_RGBA8, pba);

	Ref<ShaderMaterial> mat = overlay->get_material_override();
	if (mat.is_valid())
	{
		Variant existing_tex_var = mat->get_shader_parameter(StringName("tri_color_tex"));
		Ref<ImageTexture> existing_tex = Object::cast_to<ImageTexture>(existing_tex_var);
		if (existing_tex.is_valid() && existing_tex->get_width() == kTexWidth && existing_tex->get_height() == tex_h)
		{
			existing_tex->update(img);
		}
		else
		{
			Ref<ImageTexture> new_tex = ImageTexture::create_from_image(img);
			mat->set_shader_parameter(StringName("tri_color_tex"), new_tex);
		}
	}

	overlay->set_visible(true);
	return true;
}

Dictionary get_triangle_climate_info_impl(int triangle_id, double orbital_phase, double he_year)
{
	Dictionary info;
	if (!ensure_climate_ready()) return info;
	const auto& cf = shared_climate_field();
	if (triangle_id < 0 || triangle_id >= cf.triangle_count)
	{
		return info;
	}
	const auto& c = cf.cells[triangle_id];
	const auto pe = cf.prepare_eval(orbital_phase, he_year);
	const auto& era = pe.era;
	const auto s = cf.evaluate_cell_prepared(triangle_id, pe);
	const double glacial_cool = pe.glacial_coeff * static_cast<double>(c.glacial_lat_w);
	const double era_mean_t = static_cast<double>(c.mean_temp_c) + era.temp_offset_c + glacial_cool;
	const double half_swing = 0.5 * static_cast<double>(c.temp_swing_c) * pe.obl_era_scale;
	const double m_delta = cf.monsoon_belt_delta_for_cell(c, era);
	const double era_mean_m = std::clamp(static_cast<double>(c.mean_moisture) * era.moisture_mult + m_delta, 0.0, 1.0);

	info["lat_deg"] = static_cast<double>(c.lat_deg);
	info["lon_deg"] = static_cast<double>(c.lon_deg);
	info["elev_km"] = static_cast<double>(c.elev_km);
	info["ocean_dist_km"] = static_cast<double>(c.ocean_dist_km);
	info["continentality"] = static_cast<double>(c.continentality);
	info["river_access"] = static_cast<double>(c.river_access);
	info["windward"] = static_cast<double>(c.windward);
	info["monsoon_shadow"] = static_cast<double>(c.monsoon_shadow);
	info["temp_c"] = static_cast<double>(s.temp_c);
	info["mean_temp_c"] = era_mean_t;
	info["min_temp_c"] = era_mean_t - half_swing;
	info["max_temp_c"] = era_mean_t + half_swing;
	info["temp_swing_c"] = static_cast<double>(c.temp_swing_c) * pe.obl_era_scale;
	info["moisture"] = static_cast<double>(s.moisture);
	info["mean_moisture"] = era_mean_m;
	info["snow_chance"] = static_cast<double>(s.snow_chance);
	info["is_land_era"] = s.is_land_era;
	info["sea_level_m"] = era.sea_level_m;
	info["era_name"] = String::utf8(era.era_name);
	const double eff_elev_km = std::max(0.0, static_cast<double>(c.elev_km) - era.sea_level_m * 0.001);
	const uint8_t b = s.is_land_era
		? capitalist::planet::climate::GlobeClimateField::classify_biome_values(
			1.0f, static_cast<float>(eff_elev_km),
			static_cast<float>(era_mean_t),
			static_cast<float>(era_mean_m))
		: capitalist::planet::climate::BIOME_OCEAN;
	info["biome"] = static_cast<int>(b);
	info["biome_name"] = String::utf8(capitalist::planet::climate::biome_name(b));
	return info;
}

Dictionary get_era_info_impl(double he_year)
{
	Dictionary out;
	if (!ensure_climate_ready()) return out;
	const auto& cf = shared_climate_field();
	const auto era = cf.evaluate_era(he_year);
	out["he_year"] = era.he_year;
	out["cycle_kyr"] = era.cycle_kyr;
	out["master_period_kyr"] = era.master_period_kyr;
	out["window_start_kyr"] = cf.profile.window_start_kyr;
	out["window_end_kyr"] = cf.profile.window_start_kyr + 15.0;
	out["sea_level_m"] = era.sea_level_m;
	out["effective_sea_level"] = cf.effective_sea_level(he_year);
	out["temp_offset_c"] = era.temp_offset_c;
	out["natural_temp_offset_c"] = era.natural_temp_offset_c;
	out["external_forcing_c"] = era.external_forcing_c;
	out["obliquity_delta_deg"] = era.obliquity_delta_deg;
	out["moisture_mult"] = era.moisture_mult;
	out["precession_monsoon_index"] = era.precession_monsoon_index;
	out["subtropical_humid_north"] = era.subtropical_humid_north;
	out["subtropical_humid_south"] = era.subtropical_humid_south;
	out["sahara_green_boost"] = era.subtropical_humid_north;
	out["ice_sheet_shift_deg"] = era.ice_sheet_shift_deg;
	out["has_climate_cycle"] = era.has_climate_cycle;
	out["is_earth_paleo"] = era.has_climate_cycle;
	out["era_name"] = String::utf8(era.era_name);
	return out;
}

Dictionary get_climate_summary_impl()
{
	Dictionary out;
	if (!ensure_climate_ready())
	{
		return out;
	}
	const auto& cf = shared_climate_field();
	const auto& sim = capitalist::session_simulation();
	out["body_name"] = String::utf8(cf.body_name.c_str());
	out["triangle_count"] = cf.triangle_count;
	out["obliquity_deg"] = cf.obliquity_deg;
	out["orbital_period_days"] = cf.orbital_period_days;
	out["orbital_eccentricity"] = cf.orbital_eccentricity;
	out["global_humidity_scale"] = cf.global_humidity_scale;
	out["ocean_share"] = cf.ocean_share;
	out["master_period_kyr"] = cf.profile.master_period_kyr;
	out["tilt_period_kyr"] = cf.profile.tilt_period_kyr;
	out["precession_period_kyr"] = cf.profile.precession_period_kyr;
	out["window_start_kyr"] = cf.profile.window_start_kyr;
	out["window_end_kyr"] = cf.profile.window_start_kyr + 15.0;
	out["baseline_kyr"] = cf.profile.he_to_kyr(cf.profile.baseline_he_year);
	out["climate_seed"] = String::num_uint64(cf.profile.input_climate_seed);
	out["has_climate_cycle"] = cf.profile.active;
	out["is_tidally_locked"] = cf.is_tidally_locked;
	out["is_earth_paleo"] = cf.profile.active;
	out["orbital_phase"] = cf.orbital_phase_from_date(sim.world.game_date);
	out["he_year"] = static_cast<double>(sim.world.game_date.get_holocene_year());
	out["game_date_text"] = String::utf8(capitalist::format_date_ddmmyyyy(sim.world.game_date).c_str());
	return out;
}

Dictionary get_climate_cycle_curve_impl(int sample_count)
{
	Dictionary out;
	if (!ensure_climate_ready()) return out;
	const auto& cf = shared_climate_field();
	const auto& prof = cf.profile;
	const int n = std::clamp(sample_count, 32, 1024);

	PackedFloat32Array temps;
	PackedFloat32Array sawtooth;
	PackedFloat32Array sea_m;
	temps.resize(n + 1);
	sawtooth.resize(n + 1);
	sea_m.resize(n + 1);
	float* tptr = temps.ptrw();
	float* swptr = sawtooth.ptrw();
	float* sptr = sea_m.ptrw();

	const double step_kyr = prof.master_period_kyr / static_cast<double>(n);
	for (int i = 0; i <= n; ++i)
	{
		const double k = static_cast<double>(i) * step_kyr;
		const double he = prof.kyr_to_he(k);
		const auto era = prof.evaluate(he);
		tptr[i] = static_cast<float>(era.temp_offset_c);
		swptr[i] = static_cast<float>(prof.pure_sawtooth_c(k) - prof.baseline_natural_temp_c);
		sptr[i] = static_cast<float>(era.sea_level_m);
	}

	out["master_period_kyr"] = prof.master_period_kyr;
	out["tilt_period_kyr"] = prof.tilt_period_kyr;
	out["precession_period_kyr"] = prof.precession_period_kyr;
	out["window_start_kyr"] = prof.window_start_kyr;
	out["window_end_kyr"] = prof.window_start_kyr + 15.0;
	out["baseline_kyr"] = prof.he_to_kyr(prof.baseline_he_year);
	out["climate_seed"] = String::num_uint64(prof.input_climate_seed);
	out["ocean_share"] = cf.ocean_share;
	out["temps"] = temps;
	out["sawtooth"] = sawtooth;
	out["sea_m"] = sea_m;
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
    FastBumpSampler sampler;
    if (!sampler.init(image))
    {
        return {};
    }
    auto candidate = capitalist::planet::sample_region_candidate(data, triangle_id, 32,
        [&](double u, double v) {
            const double px = u * sampler.w - 0.5;
            const double py = v * sampler.h - 0.5;
            const int x = static_cast<int>(std::floor(px));
            const int y = static_cast<int>(std::floor(py));
            const double fx = px - x, fy = py - y;
            const int x0 = positive_mod(x, sampler.w);
            const int x1 = (x0 + 1 < sampler.w) ? (x0 + 1) : 0;
            const double h00 = sampler.sample_xy(x0, y);
            const double h10 = sampler.sample_xy(x1, y);
            const double h01 = sampler.sample_xy(x0, y + 1);
            const double h11 = sampler.sample_xy(x1, y + 1);
            return (1.0 - fy) * ((1.0 - fx) * h00 + fx * h10) +
                   fy * ((1.0 - fx) * h01 + fx * h11);
        });
    for (auto& sample : candidate.height_samples)
    {
        sample.texture_x = std::min(g_texture_width - 1, static_cast<int>(sample.u * g_texture_width));
        sample.texture_y = std::min(g_texture_height - 1, static_cast<int>(sample.v * g_texture_height));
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
	const int freq = capitalist::planet::current_l2_mesh_stats().frequency;
	return capitalist::planet::find_nearest_l2_triangle(
		grid,
		freq,
		capitalist::planet::Vec3{
			static_cast<double>(surface_direction.x),
			static_cast<double>(surface_direction.y),
			static_cast<double>(surface_direction.z)
		}
	);
}

int pick_triangle_from_ray_impl(Vector3 ray_origin, Vector3 ray_direction)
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
		return -1;
	}

	const Vector3 hit_point =
		ray_origin + ray_direction * static_cast<real_t>(hit_distance);
	return find_nearest_triangle(hit_point.normalized());
}

int select_triangle_from_ray_impl(Vector3 ray_origin,
								  Vector3 ray_direction)
{
	const int triangle_id = pick_triangle_from_ray_impl(ray_origin, ray_direction);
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

	const std::size_t base_vcount = grid.vertices.size();
	const std::size_t tri_count = grid.triangles.size();

	Output(
		"%s L2 grid ready: frequency %d, %d vertices, %d triangles",
		config.body_name.c_str(),
		stats.frequency,
		static_cast<int>(base_vcount),
		static_cast<int>(tri_count)
	);

	// Precompute unit normals, base UVs, and lifted wireframe vertices once per unique grid vertex
	std::vector<Vector3> base_pos(base_vcount);
	std::vector<Vector3> base_norm(base_vcount);
	std::vector<Vector2> base_uv(base_vcount);
	PackedVector3Array edge_vertices;
	edge_vertices.resize(static_cast<int64_t>(base_vcount));
	Vector3* edge_vptr = edge_vertices.ptrw();
	const real_t edge_radius = static_cast<real_t>(config.radius_km + kEdgeLift);

	for (std::size_t i = 0; i < base_vcount; ++i)
	{
		const Vector3 pos = to_godot_vec3(grid.vertices[i]);
		const Vector3 nrm = pos.normalized();
		base_pos[i] = pos;
		base_norm[i] = nrm;
		base_uv[i] = sphere_uv(nrm);
		edge_vptr[i] = nrm * edge_radius;
	}

	// Build indexed sphere mesh: share all non-seam vertices (~6x fewer GPU vertices!),
	// duplicating only vertices on the ~0.2% of triangles that cross the UV antimeridian seam.
	std::vector<Vector3> seam_pos;
	std::vector<Vector3> seam_norm;
	std::vector<Vector2> seam_uv;
	seam_pos.reserve(static_cast<std::size_t>(stats.frequency) * 16);
	seam_norm.reserve(static_cast<std::size_t>(stats.frequency) * 16);
	seam_uv.reserve(static_cast<std::size_t>(stats.frequency) * 16);

	PackedInt32Array tri_indices;
	tri_indices.resize(static_cast<int64_t>(tri_count * 3));
	int32_t* tidx_ptr = tri_indices.ptrw();

	// Deduplicate shared manifold edges (emit only u < v -> cuts wireframe line count in half!)
	std::vector<int32_t> unique_edge_indices;
	unique_edge_indices.reserve(tri_count * 3);

	int64_t t_cursor = 0;
	for (std::size_t ti = 0; ti < tri_count; ++ti)
	{
		const auto& triangle = grid.triangles[ti];
		const int idx[3] = { triangle.a, triangle.b, triangle.c };
		Vector2 tri_uvs[3] = {
			base_uv[static_cast<std::size_t>(idx[0])],
			base_uv[static_cast<std::size_t>(idx[1])],
			base_uv[static_cast<std::size_t>(idx[2])]
		};
		const real_t min_u = std::min({ tri_uvs[0].x, tri_uvs[1].x, tri_uvs[2].x });
		const real_t max_u = std::max({ tri_uvs[0].x, tri_uvs[1].x, tri_uvs[2].x });

		if (max_u - min_u > 0.5f)
		{
			for (int k = 0; k < 3; ++k)
			{
				if (tri_uvs[k].x < 0.5f)
				{
					const int32_t dup_idx = static_cast<int32_t>(base_vcount + seam_pos.size());
					seam_pos.push_back(base_pos[static_cast<std::size_t>(idx[k])]);
					seam_norm.push_back(base_norm[static_cast<std::size_t>(idx[k])]);
					seam_uv.push_back(Vector2(tri_uvs[k].x + 1.0f, tri_uvs[k].y));
					tidx_ptr[t_cursor++] = dup_idx;
				}
				else
				{
					tidx_ptr[t_cursor++] = idx[k];
				}
			}
		}
		else
		{
			tidx_ptr[t_cursor++] = idx[0];
			tidx_ptr[t_cursor++] = idx[1];
			tidx_ptr[t_cursor++] = idx[2];
		}

		if (triangle.a < triangle.b) { unique_edge_indices.push_back(triangle.a); unique_edge_indices.push_back(triangle.b); }
		if (triangle.b < triangle.c) { unique_edge_indices.push_back(triangle.b); unique_edge_indices.push_back(triangle.c); }
		if (triangle.c < triangle.a) { unique_edge_indices.push_back(triangle.c); unique_edge_indices.push_back(triangle.a); }
	}

	const int64_t render_vertex_count = static_cast<int64_t>(base_vcount + seam_pos.size());
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array uvs;
	vertices.resize(render_vertex_count);
	normals.resize(render_vertex_count);
	uvs.resize(render_vertex_count);

	Vector3* vptr = vertices.ptrw();
	Vector3* nptr = normals.ptrw();
	Vector2* uvptr = uvs.ptrw();
	std::memcpy(vptr, base_pos.data(), base_vcount * sizeof(Vector3));
	std::memcpy(nptr, base_norm.data(), base_vcount * sizeof(Vector3));
	std::memcpy(uvptr, base_uv.data(), base_vcount * sizeof(Vector2));
	if (!seam_pos.empty())
	{
		std::memcpy(vptr + base_vcount, seam_pos.data(), seam_pos.size() * sizeof(Vector3));
		std::memcpy(nptr + base_vcount, seam_norm.data(), seam_norm.size() * sizeof(Vector3));
		std::memcpy(uvptr + base_vcount, seam_uv.data(), seam_uv.size() * sizeof(Vector2));
	}

	PackedInt32Array edge_indices;
	edge_indices.resize(static_cast<int64_t>(unique_edge_indices.size()));
	if (!unique_edge_indices.empty())
	{
		std::memcpy(edge_indices.ptrw(), unique_edge_indices.data(), unique_edge_indices.size() * sizeof(int32_t));
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_INDEX] = tri_indices;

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

	String bump_path = String::utf8(config.bump_texture_path.c_str());
	Ref<Texture2D> texture = load_planet_texture(bump_path);
	if (!texture.is_valid())
	{
		Output("Planet texture failed to load: %s", config.bump_texture_path.c_str());
	}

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
		Ref<StandardMaterial3D> material;
		material.instantiate();
		if (texture.is_valid())
		{
			material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
		}
		material->set_roughness(1.0f);
		material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		material->set_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT, true);
		material->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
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

// Return `double` (exact for all 32-bit ints) to avoid Jenova 0.3.9.9 32-bit `int` return upper-bits corruption.
double pick_triangle_from_ray(Vector3 ray_origin, Vector3 ray_direction)
{
	return static_cast<double>(pick_triangle_from_ray_impl(ray_origin, ray_direction));
}

Dictionary get_lifted_triangle_mesh_verts(PackedInt32Array triangle_ids, double lift)
{
	Dictionary res;
	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	const int tri_count = static_cast<int>(grid.triangles.size());
	const real_t radius_lifted = static_cast<real_t>(capitalist::planet::current_planet_config().radius_km + lift);

	int64_t valid_count = 0;
	for (int64_t i = 0; i < triangle_ids.size(); ++i)
	{
		const int tid = triangle_ids[i];
		if (tid >= 0 && tid < tri_count) ++valid_count;
	}

	PackedVector3Array verts;
	PackedVector3Array norms;
	verts.resize(valid_count * 3);
	norms.resize(valid_count * 3);
	Vector3* vptr = verts.ptrw();
	Vector3* nptr = norms.ptrw();
	int64_t cur = 0;
	for (int64_t i = 0; i < triangle_ids.size(); ++i)
	{
		const int tid = triangle_ids[i];
		if (tid < 0 || tid >= tri_count) continue;
		const auto& tri = grid.triangles[static_cast<std::size_t>(tid)];
		const Vector3 n0 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.a)]).normalized();
		const Vector3 n1 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.b)]).normalized();
		const Vector3 n2 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.c)]).normalized();
		vptr[cur] = n0 * radius_lifted; nptr[cur] = n0; ++cur;
		vptr[cur] = n1 * radius_lifted; nptr[cur] = n1; ++cur;
		vptr[cur] = n2 * radius_lifted; nptr[cur] = n2; ++cur;
	}
	res["vertices"] = verts;
	res["normals"] = norms;
	return res;
}

Dictionary get_lifted_triangle_wire_verts(PackedInt32Array triangle_ids, double lift)
{
	Dictionary res;
	const capitalist::planet::IcoSphereGrid& grid = get_grid();
	const int tri_count = static_cast<int>(grid.triangles.size());
	const real_t radius_lifted = static_cast<real_t>(capitalist::planet::current_planet_config().radius_km + lift);

	int64_t valid_count = 0;
	for (int64_t i = 0; i < triangle_ids.size(); ++i)
	{
		const int tid = triangle_ids[i];
		if (tid >= 0 && tid < tri_count) ++valid_count;
	}

	PackedVector3Array out;
	out.resize(valid_count * 6);
	Vector3* ptr = out.ptrw();
	int64_t cur = 0;
	for (int64_t i = 0; i < triangle_ids.size(); ++i)
	{
		const int tid = triangle_ids[i];
		if (tid < 0 || tid >= tri_count) continue;
		const auto& tri = grid.triangles[static_cast<std::size_t>(tid)];
		const Vector3 l0 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.a)]).normalized() * radius_lifted;
		const Vector3 l1 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.b)]).normalized() * radius_lifted;
		const Vector3 l2 = to_godot_vec3(grid.vertices[static_cast<std::size_t>(tri.c)]).normalized() * radius_lifted;
		ptr[cur++] = l0; ptr[cur++] = l1;
		ptr[cur++] = l1; ptr[cur++] = l2;
		ptr[cur++] = l2; ptr[cur++] = l0;
	}
	res["vertices"] = out;
	return res;
}

double select_triangle_from_ray(Vector3 ray_origin, Vector3 ray_direction)
{
	return static_cast<double>(select_triangle_from_ray_impl(ray_origin, ray_direction));
}

double select_triangle_from_ray_for_planet(Variant planet_value,
										   Vector3 ray_origin,
										   Vector3 ray_direction)
{
	return static_cast<double>(select_triangle_from_ray_impl(ray_origin, ray_direction));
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
	if (ensure_nav_graph_ready() && triangle_id < shared_nav_graph().triangle_count)
	{
		const auto portals = shared_nav_graph().get_river_portals(triangle_id, 4u);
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

double activate_selected_region()
{
	if (!capitalist::planet::is_sea_level_committed())
	{
		Output("Cannot activate selected region candidate: sea level has not been committed.");
		return -1.0;
	}
	const int active_region_index =
		capitalist::planet::activate_selected_region_candidate();

	if (active_region_index < 0)
	{
		Output("No selected region candidate to activate.");
		return -1.0;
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

	return static_cast<double>(active_region_index);
}

double activate_triangle_region(int triangle_id)
{
	if (!capitalist::planet::is_sea_level_committed())
	{
		Output("Cannot activate triangle %d: sea level has not been committed.", triangle_id);
		return -1.0;
	}
	const RegionCandidate candidate = build_region_candidate(triangle_id);
	if (!capitalist::planet::is_valid_region_candidate(candidate))
	{
		Output("No valid L2 triangle to activate: %d", triangle_id);
		return -1.0;
	}

	capitalist::planet::set_selected_region_candidate(candidate);

	const int active_region_index =
		capitalist::planet::activate_region_candidate(candidate);

	if (active_region_index < 0)
	{
		Output("L2 triangle activation failed: %d", triangle_id);
		return -1.0;
	}

	bake_river_portals_for_active_region(active_region_index, triangle_id);

	Output(
		"Activated region index: %d, active regions total: %d",
		active_region_index,
		static_cast<int>(capitalist::planet::active_regions().size())
	);

	return static_cast<double>(active_region_index);
}

double get_active_region_index_for_triangle(int triangle_id)
{
	const capitalist::planet::PlanetConfig& config =
		capitalist::planet::current_planet_config();
	return static_cast<double>(capitalist::planet::find_active_region_index(config.body_name, triangle_id));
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
	const bool sea_changed = (!capitalist::planet::is_sea_level_committed()) ||
		(std::abs(capitalist::planet::committed_sea_level() - g_current_sea_level) > 1e-6);
	if (sea_changed)
	{
		capitalist::planet::shared_planet_bake_cache().invalidate_all();
		invalidate_climate_cache();
	}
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

double is_grid_visible()
{
	return g_grid_visible ? 1.0 : 0.0;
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

	// Invalidate cached bump image, ocean CDF & shared nav/climate bake cache
	g_bump_image.unref();
	g_bump_planet.reset();
	g_ocean_cdf.clear();
	g_ocean_cdf_planet.reset();
	capitalist::planet::shared_planet_bake_cache().invalidate_all();
	invalidate_climate_cache();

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

bool update_climate_overlay(int mode, double orbital_phase, double he_year)
{
	if (!s_planet_node && !g_planet_instance_ids.empty())
	{
		s_planet_node = get_registered_planet(g_planet_instance_ids.back());
	}
	return update_climate_overlay_impl(s_planet_node, mode, orbital_phase, he_year);
}

Dictionary get_triangle_climate_info(int triangle_id, double orbital_phase, double he_year)
{
	return get_triangle_climate_info_impl(triangle_id, orbital_phase, he_year);
}

Dictionary get_era_info(double he_year)
{
	return get_era_info_impl(he_year);
}

double set_era_sea_level_preview(double he_year)
{
	apply_era_sea_level_shader(he_year);
	if (!ensure_climate_ready()) return g_current_sea_level;
	return shared_climate_field().effective_sea_level(he_year);
}

Dictionary get_climate_summary()
{
	return get_climate_summary_impl();
}

void set_climate_seed(const String& seed_str)
{
	const CharString utf8 = seed_str.utf8();
	const uint64_t parsed = capitalist::planet::climate::PlanetClimateProfile::parse_climate_seed_string(
		std::string(utf8.get_data()));
	capitalist::planet::set_current_planet_climate_seed(parsed);
	invalidate_climate_cache();
	ensure_climate_ready();
}

String get_climate_seed()
{
	return String::num_uint64(capitalist::planet::current_planet_climate_seed());
}

Dictionary get_climate_cycle_curve(int sample_count)
{
	return get_climate_cycle_curve_impl(sample_count);
}

Dictionary get_era_info_at_kyr(double cycle_kyr)
{
	if (!ensure_climate_ready()) return Dictionary();
	const double he = shared_climate_field().profile.kyr_to_he(cycle_kyr);
	return get_era_info_impl(he);
}

bool update_climate_overlay_at_kyr(int mode, double orbital_phase, double cycle_kyr)
{
	if (!s_planet_node && !g_planet_instance_ids.empty())
	{
		s_planet_node = get_registered_planet(g_planet_instance_ids.back());
	}
	if (!ensure_climate_ready()) return false;
	const double he = shared_climate_field().profile.kyr_to_he(cycle_kyr);
	return update_climate_overlay_impl(s_planet_node, mode, orbital_phase, he);
}

double set_era_sea_level_preview_at_kyr(double cycle_kyr)
{
	if (!ensure_climate_ready()) return g_current_sea_level;
	const double he = shared_climate_field().profile.kyr_to_he(cycle_kyr);
	apply_era_sea_level_shader(he);
	return shared_climate_field().effective_sea_level(he);
}

Dictionary get_triangle_climate_info_at_kyr(int triangle_id, double orbital_phase, double cycle_kyr)
{
	if (!ensure_climate_ready()) return Dictionary();
	const double he = shared_climate_field().profile.kyr_to_he(cycle_kyr);
	return get_triangle_climate_info_impl(triangle_id, orbital_phase, he);
}

double get_current_orbital_phase()
{
	if (!ensure_climate_ready()) return 0.0;
	return shared_climate_field().orbital_phase_from_date(capitalist::session_simulation().world.game_date);
}

double get_current_he_year()
{
	return static_cast<double>(capitalist::session_simulation().world.game_date.get_holocene_year());
}

JENOVA_SCRIPT_END
