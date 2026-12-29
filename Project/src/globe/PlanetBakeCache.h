#pragma once

#include "src/globe/GlobeClimate.h"
#include "src/globe/GlobeNavGraph.h"
#include "src/globe/PlanetRuntime.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

#if __has_include(<Godot/classes/image.hpp>)
#define CAPITALIST_HAS_GODOT_BAKE_IO 1
#include <Godot/classes/dir_access.hpp>
#include <Godot/classes/image.hpp>
#include <Godot/classes/project_settings.hpp>
#include <Godot/classes/resource_loader.hpp>
#include <Godot/classes/texture2d.hpp>
#include <Godot/variant/packed_byte_array.hpp>
#include <Godot/variant/string.hpp>
#else
#define CAPITALIST_HAS_GODOT_BAKE_IO 0
#endif

namespace capitalist::planet
{
// Pure C++ shared cache for baked globe NavGraph + GlobeClimateField.
// Owned by a single singleton in PlanetRuntime.cpp (zero Godot types at global scope),
// so session_main can pre-bake on New Game / Load and PlanetRendererScript reuses it instantly.
struct PlanetBakeCache
{
	nav::NavGraph nav_graph;
	std::weak_ptr<const PlanetData> nav_planet;

	climate::GlobeClimateField climate_field;
	std::weak_ptr<const PlanetData> climate_planet;

	void invalidate_climate()
	{
		climate_planet.reset();
		climate_field = climate::GlobeClimateField{};
	}

	void invalidate_all()
	{
		nav_planet.reset();
		nav_graph = nav::NavGraph{};
		invalidate_climate();
	}
};

PlanetBakeCache& shared_planet_bake_cache();

#if CAPITALIST_HAS_GODOT_BAKE_IO
struct SharedBumpSampler
{
	godot::Ref<godot::Image> img;
	godot::PackedByteArray bytes;
	const uint8_t* ptr = nullptr;
	int w = 0;
	int h = 0;
	int mode = 0; // 0=fallback get_pixel, 1=L8, 2=LA8, 3=RGB8, 4=RGBA8

	bool init(const godot::Ref<godot::Image>& src)
	{
		if (src.is_null() || src->is_empty()) return false;
		img = src;
		if (img->is_compressed())
		{
			godot::Ref<godot::Image> copy = img->duplicate();
			if (copy.is_null() || copy->decompress() != godot::OK) return false;
			img = copy;
		}
		w = img->get_width();
		h = img->get_height();
		if (w <= 0 || h <= 0) return false;

		bytes = img->get_data();
		ptr = bytes.ptr();
		const int64_t byte_len = bytes.size();
		const godot::Image::Format fmt = img->get_format();
		if (fmt == godot::Image::FORMAT_L8 && byte_len >= static_cast<int64_t>(w) * h) mode = 1;
		else if (fmt == godot::Image::FORMAT_LA8 && byte_len >= static_cast<int64_t>(w) * h * 2) mode = 2;
		else if (fmt == godot::Image::FORMAT_RGB8 && byte_len >= static_cast<int64_t>(w) * h * 3) mode = 3;
		else if (fmt == godot::Image::FORMAT_RGBA8 && byte_len >= static_cast<int64_t>(w) * h * 4) mode = 4;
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
				const godot::Color c = img->get_pixel(cx, cy);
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

inline godot::Ref<godot::Image> load_planet_bump_image_godot(const godot::String& raw_path)
{
	godot::String path = raw_path.strip_edges().replace("\\", "/");
	if (path.begins_with("res://") || path.begins_with("user://"))
	{
		godot::Ref<godot::Texture2D> tex = godot::ResourceLoader::get_singleton()->load(path);
		if (tex.is_valid())
		{
			godot::Ref<godot::Image> img = tex->get_image();
			if (img.is_valid())
			{
				if (img->is_compressed()) img->decompress();
				return img;
			}
		}
	}

	godot::Ref<godot::Image> img;
	img.instantiate();
	if (img->load(path) == godot::OK)
	{
		if (img->is_compressed()) img->decompress();
		return img;
	}
	return godot::Ref<godot::Image>();
}

inline std::string make_nav_cache_path_godot(const std::string& body_name, int tri_count, double active_sea)
{
	std::string safe_body;
	safe_body.reserve(body_name.size());
	for (char ch : body_name)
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
	const godot::String cache_dir_abs = godot::ProjectSettings::get_singleton()->globalize_path("user://nav_cache");
	godot::DirAccess::make_dir_recursive_absolute(cache_dir_abs);
	const godot::String cache_file = cache_dir_abs + godot::String("/") +
		godot::String::utf8(safe_body.c_str()) + godot::String("_") +
		godot::String::num_int64(tri_count) + godot::String("_") +
		godot::String::num_int64(sea_q) + godot::String("_s") +
		godot::String::num_int64(nav::kBakeSubdiv) + godot::String(".gnav");
	const godot::CharString cache_file_utf8 = cache_file.utf8();
	return std::string(cache_file_utf8.get_data());
}

inline bool ensure_shared_nav_graph_baked(
	double active_sea,
	godot::Ref<godot::Image>* cached_bump_img = nullptr,
	std::weak_ptr<const PlanetData>* cached_bump_planet = nullptr,
	double* out_ms = nullptr,
	bool* out_cached = nullptr,
	std::string* out_cache_path = nullptr)
{
	const auto t0 = std::chrono::steady_clock::now();
	if (out_cached) *out_cached = false;

	const auto planet_data = current_planet_data();
	const PlanetConfig& config = current_planet_config();
	if (!planet_data || planet_data->l2_grid.triangles.empty())
	{
		return false;
	}
	const IcoSphereGrid& grid = planet_data->l2_grid;
	const int tri_count = static_cast<int>(grid.triangles.size());

	PlanetBakeCache& cache = shared_planet_bake_cache();
	if (cache.nav_planet.lock() == planet_data &&
		cache.nav_graph.is_valid_for(config.body_name, tri_count, active_sea))
	{
		if (out_cached) *out_cached = true;
		if (out_ms) *out_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		return true;
	}

	const std::string cache_path = make_nav_cache_path_godot(config.body_name, tri_count, active_sea);
	if (out_cache_path) *out_cache_path = cache_path;

	if (cache.nav_graph.load_from_file(cache_path, grid, config.body_name, active_sea, config.radius_km))
	{
		cache.nav_planet = planet_data;
		if (out_cached) *out_cached = true;
		if (out_ms) *out_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		return true;
	}

	godot::Ref<godot::Image> img;
	if (cached_bump_img && cached_bump_planet && cached_bump_img->is_valid() && cached_bump_planet->lock() == planet_data)
	{
		img = *cached_bump_img;
	}
	else
	{
		img = load_planet_bump_image_godot(godot::String::utf8(config.bump_texture_path.c_str()));
		if (!img.is_valid() || img->is_empty())
		{
			return false;
		}
		if (cached_bump_img) *cached_bump_img = img;
		if (cached_bump_planet) *cached_bump_planet = planet_data;
	}

	SharedBumpSampler sampler;
	if (!sampler.init(img))
	{
		return false;
	}

	auto fast_height = [&](double u, double v) -> double {
		return sampler.sample_uv_nearest(u, v);
	};

	cache.nav_graph.bake(grid, config.body_name, config.radius_km, active_sea, fast_height, sampler.is_thread_safe());
	cache.nav_planet = planet_data;
	cache.nav_graph.save_to_file(cache_path);

	if (out_ms) *out_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return true;
}

inline bool ensure_shared_climate_baked(
	double active_sea,
	godot::Ref<godot::Image>* cached_bump_img = nullptr,
	std::weak_ptr<const PlanetData>* cached_bump_planet = nullptr,
	double* out_ms = nullptr,
	bool* out_was_rebuilt = nullptr)
{
	if (out_was_rebuilt) *out_was_rebuilt = false;
	if (!ensure_shared_nav_graph_baked(active_sea, cached_bump_img, cached_bump_planet))
	{
		return false;
	}
	const auto planet_data = current_planet_data();
	if (!planet_data) return false;
	const PlanetConfig& config = current_planet_config();

	PlanetBakeCache& cache = shared_planet_bake_cache();
	if (cache.climate_planet.lock() == planet_data &&
		cache.climate_field.is_valid_for(cache.nav_graph, config.climate_seed))
	{
		if (out_ms) *out_ms = 0.0;
		return true;
	}

	const auto t0 = std::chrono::steady_clock::now();
	cache.climate_field.bake(cache.nav_graph, config);
	cache.climate_planet = planet_data;
	if (out_was_rebuilt) *out_was_rebuilt = true;
	if (out_ms) *out_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return true;
}
#endif
} // namespace capitalist::planet
