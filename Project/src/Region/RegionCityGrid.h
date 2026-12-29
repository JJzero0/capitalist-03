#pragma once

#include "src/simulation/SimulationTypes.h"
#include "src/Region/RegionTerrain.h"
#include "src/Region/RegionTerrainField.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace capitalist
{

struct ElevationSample {
	double y;
	double bump;
};

inline ElevationSample sample_grid_elevation(const RegionData& region, double px, double py,
                                    const planet::Vec3 corners[3], double denominator,
                                    double height_range_m)
{
	const int n = region.sample_subdivisions;
	if (n < 1 || region.height_samples.size() != static_cast<std::size_t>((n + 1) * (n + 2) / 2))
	{
		return {0.0, 0.0};
	}

	const auto sample_index = [n](int i, int j) {
		return i * (n + 1) - i * (i - 1) / 2 + j;
	};

	const auto sampled_height = [&](double bary_b, double bary_c) {
		const double qb = std::clamp(bary_b * n, 0.0, static_cast<double>(n));
		const double qc = std::clamp(bary_c * n, 0.0, static_cast<double>(n));
		int i = std::min(n - 1, static_cast<int>(std::floor(qb)));
		int j = std::min(n - i - 1, static_cast<int>(std::floor(qc)));
		const double fi = qb - i, fj = qc - j;
		if (fi + fj <= 1.0 || i + j == n - 1)
		{
			return (1.0 - fi - fj) * region.height_samples[sample_index(i, j)].bump_height +
			       fi * region.height_samples[sample_index(i + 1, j)].bump_height +
			       fj * region.height_samples[sample_index(i, j + 1)].bump_height;
		}
		return (1.0 - fj) * region.height_samples[sample_index(i + 1, j)].bump_height +
		       (1.0 - fi) * region.height_samples[sample_index(i, j + 1)].bump_height +
		       (fi + fj - 1.0) * region.height_samples[sample_index(i + 1, j + 1)].bump_height;
	};

	const double ba = ((corners[1].z - corners[2].z) * (px - corners[2].x) +
	                  (corners[2].x - corners[1].x) * (py - corners[2].z)) / denominator;
	const double bb = ((corners[2].z - corners[0].z) * (px - corners[2].x) +
	                  (corners[0].x - corners[2].x) * (py - corners[2].z)) / denominator;
	const double bc = 1.0 - ba - bb;

	const double bump = sampled_height(std::clamp(bb, 0.0, 1.0), std::clamp(bc, 0.0, 1.0));
	const double curvature = ba * corners[0].y + bb * corners[1].y + bc * corners[2].y;
	const double sea_level = (region.planet && region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: capitalist::SEA_LEVEL_BUMP;
	const double elevation = (bump - sea_level) * height_range_m;
	return { curvature * 1000.0 + elevation, bump };
}

inline std::vector<CityTileData> build_city_grid_for_region(const RegionData& region,
                                                            double height_range_m = 10000.0)
{
	std::vector<CityTileData> result;

	if (region.base_edge_index < 0 || region.base_edge_index > 2 || !region.planet)
	{
		return result;
	}

	const auto dot = [](planet::Vec3 a, planet::Vec3 b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	};
	const auto sub = [](planet::Vec3 a, planet::Vec3 b) {
		return planet::Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
	};
	const auto local = [&](planet::Vec3 p) {
		const auto d = sub(p, region.center);
		return planet::Vec3{dot(d, region.tangent_x), dot(d, region.normal), dot(d, region.tangent_y)};
	};

	const planet::Vec3 corners[3] = {
		local(region.planet_a), local(region.planet_b), local(region.planet_c)
	};

	const double denominator = (corners[1].z - corners[2].z) * (corners[0].x - corners[2].x) +
	                           (corners[2].x - corners[1].x) * (corners[0].z - corners[2].z);
	if (std::abs(denominator) < 1e-12)
	{
		return result;
	}

	// 2D horizontal coordinates in Godot metres: (X, Z) where X = local.x * 1000, Z = -local.z * 1000
	struct Pt2D { double x = 0.0; double z = 0.0; };
	Pt2D pts[3] = {
		{ corners[0].x * 1000.0, -corners[0].z * 1000.0 }, // A
		{ corners[1].x * 1000.0, -corners[1].z * 1000.0 }, // B
		{ corners[2].x * 1000.0, -corners[2].z * 1000.0 }  // C
	};

	// Determine base edge endpoints V0, V1 and apex V2
	Pt2D v0, v1, v2;
	if (region.base_edge_index == 0) // AB
	{
		v0 = pts[0]; v1 = pts[1]; v2 = pts[2];
	}
	else if (region.base_edge_index == 1) // BC
	{
		v0 = pts[1]; v1 = pts[2]; v2 = pts[0];
	}
	else // CA
	{
		v0 = pts[2]; v1 = pts[0]; v2 = pts[1];
	}

	// Baseline direction u
	Pt2D e_u{ v1.x - v0.x, v1.z - v0.z };
	const double L = std::sqrt(e_u.x * e_u.x + e_u.z * e_u.z);
	if (L < 1000.0)
	{
		return result;
	}
	const Pt2D u_dir{ e_u.x / L, e_u.z / L };

	// Vector from v0 to apex v2
	Pt2D w{ v2.x - v0.x, v2.z - v0.z };
	const double p_u = w.x * u_dir.x + w.z * u_dir.z;
	Pt2D w_perp{ w.x - p_u * u_dir.x, w.z - p_u * u_dir.z };
	const double H = std::sqrt(w_perp.x * w_perp.x + w_perp.z * w_perp.z);
	if (H < 1000.0)
	{
		return result;
	}
	const Pt2D v_dir{ w_perp.x / H, w_perp.z / H };

	// Point in triangle check in (u, v) space
	auto is_in_triangle = [&](double u, double v, double tolerance = 0.0) {
		if (v < -tolerance || v > H + tolerance) return false;
		const double u_left = v * (p_u / H);
		const double u_right = L + v * ((p_u - L) / H);
		return (u >= u_left - tolerance && u <= u_right + tolerance);
	};

	// Helper to convert (u, v) in metres to 3D Godot terrain position
	auto to_world_3d = [&](double u, double v) {
		const double x = v0.x + u * u_dir.x + v * v_dir.x;
		const double z = v0.z + u * u_dir.z + v * v_dir.z;
		const double px = x / 1000.0;
		const double py = -z / 1000.0;
		const double y = sample_grid_elevation(region, px, py, corners, denominator, height_range_m).y + 25.0;
		return planet::Vec3{ x, y, z };
	};

	// Helper to generate a 3D contour along 4 corners with intermediate elevation sampling
	auto make_contour = [&](double u0, double u1, double v0_in, double v1_in, int segments_per_side) {
		std::vector<planet::Vec3> contour;
		contour.reserve(segments_per_side * 4 + 1);

		// Bottom edge (v0_in, u0 -> u1)
		for (int s = 0; s < segments_per_side; ++s)
		{
			const double frac = static_cast<double>(s) / segments_per_side;
			contour.push_back(to_world_3d(u0 + frac * (u1 - u0), v0_in));
		}
		// Right edge (u1, v0_in -> v1_in)
		for (int s = 0; s < segments_per_side; ++s)
		{
			const double frac = static_cast<double>(s) / segments_per_side;
			contour.push_back(to_world_3d(u1, v0_in + frac * (v1_in - v0_in)));
		}
		// Top edge (v1_in, u1 -> u0)
		for (int s = 0; s < segments_per_side; ++s)
		{
			const double frac = static_cast<double>(s) / segments_per_side;
			contour.push_back(to_world_3d(u1 - frac * (u1 - u0), v1_in));
		}
		// Left edge (u0, v1_in -> v0_in)
		for (int s = 0; s < segments_per_side; ++s)
		{
			const double frac = static_cast<double>(s) / segments_per_side;
			contour.push_back(to_world_3d(u0, v1_in - frac * (v1_in - v0_in)));
		}
		// Close the loop
		contour.push_back(to_world_3d(u0, v0_in));
		return contour;
	};

	// 5 km subgrid
	const double D = 5000.0;
	const int max_u_cells = static_cast<int>(std::ceil(L / D)) + 2;
	const int max_v_cells = static_cast<int>(std::ceil(H / D)) + 2;

	std::vector<std::vector<uint8_t>> occupied(max_u_cells, std::vector<uint8_t>(max_v_cells, 0));

	int next_tile_id = 0;

	// PASS 1: Generate 10 km x 10 km tiles (2x2 subcells of 5 km) wherever possible
	for (int j = 0; j + 1 < max_v_cells; j += 2)
	{
		for (int i = 0; i + 1 < max_u_cells; i += 2)
		{
			const double u0 = i * D;
			const double u1 = (i + 2) * D;
			const double v_bottom = j * D;
			const double v_top = (j + 2) * D;

			// Check all 4 corners of the 10 km tile
			if (is_in_triangle(u0, v_bottom) &&
			    is_in_triangle(u1, v_bottom) &&
			    is_in_triangle(u1, v_top) &&
			    is_in_triangle(u0, v_top))
			{
				CityTileData tile;
				tile.id = next_tile_id++;
				tile.col = i / 2;
				tile.row = j / 2;
				tile.size_km = 10.0;
				tile.is_edge_tile = false;
				tile.is_active = false;

				tile.corners_m[0] = to_world_3d(u0, v_bottom);
				tile.corners_m[1] = to_world_3d(u1, v_bottom);
				tile.corners_m[2] = to_world_3d(u1, v_top);
				tile.corners_m[3] = to_world_3d(u0, v_top);

				tile.center_m = to_world_3d((u0 + u1) * 0.5, (v_bottom + v_top) * 0.5);
				tile.boundary_points_m = make_contour(u0, u1, v_bottom, v_top, 10);

				result.push_back(std::move(tile));

				occupied[i][j] = 1;
				occupied[i + 1][j] = 1;
				occupied[i][j + 1] = 1;
				occupied[i + 1][j + 1] = 1;
			}
		}
	}

	// PASS 2: Generate 5 km x 5 km edge tiles only where they COMPLETELY fit inside the triangle
	for (int j = 0; j < max_v_cells; ++j)
	{
		for (int i = 0; i < max_u_cells; ++i)
		{
			if (occupied[i][j])
			{
				continue;
			}

			const double u0 = i * D;
			const double u1 = (i + 1) * D;
			const double v_bottom = j * D;
			const double v_top = (j + 1) * D;
			const double u_center = (u0 + u1) * 0.5;
			const double v_center = (v_bottom + v_top) * 0.5;

			if (is_in_triangle(u0, v_bottom) &&
			    is_in_triangle(u1, v_bottom) &&
			    is_in_triangle(u1, v_top) &&
			    is_in_triangle(u0, v_top))
			{
				CityTileData tile;
				tile.id = next_tile_id++;
				tile.col = i;
				tile.row = j;
				tile.size_km = 5.0;
				tile.is_edge_tile = true;
				tile.is_active = false;

				tile.corners_m[0] = to_world_3d(u0, v_bottom);
				tile.corners_m[1] = to_world_3d(u1, v_bottom);
				tile.corners_m[2] = to_world_3d(u1, v_top);
				tile.corners_m[3] = to_world_3d(u0, v_top);

				tile.center_m = to_world_3d(u_center, v_center);
				tile.boundary_points_m = make_contour(u0, u1, v_bottom, v_top, 5);

				result.push_back(std::move(tile));
				occupied[i][j] = 1;
			}
		}
	}

	return result;
}

inline RegionTerrainMesh build_city_tile_terrain(const RegionData& region, int tile_id,
                                                 double height_range_m = 10000.0,
                                                 int divisions = 100)
{
	RegionTerrainMesh mesh;
	const CityTileData* target_tile = nullptr;
	for (const auto& t : region.city_tiles)
	{
		if (t.id == tile_id)
		{
			target_tile = &t;
			break;
		}
	}
	if (!target_tile || divisions < 2 || !region.planet)
	{
		return mesh;
	}

	const auto dot = [](planet::Vec3 a, planet::Vec3 b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	};
	const auto sub = [](planet::Vec3 a, planet::Vec3 b) {
		return planet::Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
	};
	const auto local = [&](planet::Vec3 p) {
		const auto d = sub(p, region.center);
		return planet::Vec3{dot(d, region.tangent_x), dot(d, region.normal), dot(d, region.tangent_y)};
	};

	const planet::Vec3 corners[3] = {
		local(region.planet_a), local(region.planet_b), local(region.planet_c)
	};

	const double denominator = (corners[1].z - corners[2].z) * (corners[0].x - corners[2].x) +
	                           (corners[2].x - corners[1].x) * (corners[0].z - corners[2].z);
	if (std::abs(denominator) < 1e-12)
	{
		return mesh;
	}

	const int vert_count = (divisions + 1) * (divisions + 1);
	mesh.vertices.resize(vert_count);
	mesh.normals.resize(vert_count);
	mesh.height_factors.resize(vert_count);

	const auto& c0 = target_tile->corners_m[0]; // BL
	const auto& c1 = target_tile->corners_m[1]; // BR
	const auto& c2 = target_tile->corners_m[2]; // TR
	const auto& c3 = target_tile->corners_m[3]; // TL

	for (int j = 0; j <= divisions; ++j)
	{
		const double v_frac = static_cast<double>(j) / divisions;
		for (int i = 0; i <= divisions; ++i)
		{
			const double u_frac = static_cast<double>(i) / divisions;

			const double px_m = (1.0 - v_frac) * ((1.0 - u_frac) * c0.x + u_frac * c1.x) +
			                    v_frac * ((1.0 - u_frac) * c3.x + u_frac * c2.x);
			const double pz_m = (1.0 - v_frac) * ((1.0 - u_frac) * c0.z + u_frac * c1.z) +
			                    v_frac * ((1.0 - u_frac) * c3.z + u_frac * c2.z);

			const double px = px_m / 1000.0;
			const double py = -pz_m / 1000.0;

			const auto sample = sample_grid_elevation(region, px, py, corners, denominator, height_range_m);

			const int idx = j * (divisions + 1) + i;
			mesh.vertices[idx] = planet::Vec3{ px_m, sample.y, pz_m };
			mesh.normals[idx] = planet::Vec3{ 0.0, 1.0, 0.0 };
			mesh.height_factors[idx] = sample.bump;
		}
	}

	// Calculate normals and indices
	for (int j = 0; j < divisions; ++j)
	{
		for (int i = 0; i < divisions; ++i)
		{
			const int idx0 = j * (divisions + 1) + i;
			const int idx1 = idx0 + 1;
			const int idx2 = (j + 1) * (divisions + 1) + i;
			const int idx3 = idx2 + 1;

			// Clockwise front faces for Godot
			mesh.indices.push_back(idx0);
			mesh.indices.push_back(idx2);
			mesh.indices.push_back(idx1);

			mesh.indices.push_back(idx1);
			mesh.indices.push_back(idx2);
			mesh.indices.push_back(idx3);

			// Normal accumulation (edge2 x edge1 to point UP in Godot's Right-Handed system)
			const auto edge1 = sub(mesh.vertices[idx2], mesh.vertices[idx0]);
			const auto edge2 = sub(mesh.vertices[idx1], mesh.vertices[idx0]);
			planet::Vec3 norm{
				edge2.y * edge1.z - edge2.z * edge1.y,
				edge2.z * edge1.x - edge2.x * edge1.z,
				edge2.x * edge1.y - edge2.y * edge1.x
			};
			mesh.normals[idx0] = planet::Vec3{ mesh.normals[idx0].x + norm.x, mesh.normals[idx0].y + norm.y, mesh.normals[idx0].z + norm.z };
			mesh.normals[idx1] = planet::Vec3{ mesh.normals[idx1].x + norm.x, mesh.normals[idx1].y + norm.y, mesh.normals[idx1].z + norm.z };
			mesh.normals[idx2] = planet::Vec3{ mesh.normals[idx2].x + norm.x, mesh.normals[idx2].y + norm.y, mesh.normals[idx2].z + norm.z };
			mesh.normals[idx3] = planet::Vec3{ mesh.normals[idx3].x + norm.x, mesh.normals[idx3].y + norm.y, mesh.normals[idx3].z + norm.z };
		}
	}

	// Normalize normals
	for (int i = 0; i < vert_count; ++i)
	{
		const double len = std::sqrt(dot(mesh.normals[i], mesh.normals[i]));
		if (len > 1e-6)
		{
			mesh.normals[i] = planet::Vec3{ mesh.normals[i].x / len, mesh.normals[i].y / len, mesh.normals[i].z / len };
		}
	}

	return mesh;
}

// Full 10m-resolution city tile dataset pulled straight from the underlying ErodedRegionField,
// paired with a fast render mesh (default 200x200) and a full-resolution 10m normal/erosion map.
struct CityTile10mData
{
	RegionTerrainMesh mesh;
	const CityTileData* tile = nullptr;
	int render_divisions = 200;
	int cell_res = 0; // 1000 for 10km inner tiles, 500 for 5km edge tiles

	// Full 10m per-cell truth (size = cell_res * cell_res, row-major [cy * cell_res + cx])
	std::vector<float> cell_heights_m;
	std::vector<float> cell_bump;
	std::vector<uint8_t> cell_slope;      // 0..255 (mapped 0..1.5 rise/run)
	std::vector<uint8_t> cell_deposition; // 0..255 sediment / soil richness
	std::vector<uint8_t> cell_flow;       // 0..255 drainage / riparian wetness
	std::vector<uint8_t> cell_river_tier; // 0=none, 1=creek, 2=river, 3=major river

	// Full 10m RGB world-space normal map + RGBA8 erosion/biome mask (size = cell_res * cell_res * 3 / 4)
	std::vector<uint8_t> normal_rgb;
	std::vector<uint8_t> erosion_rgba; // R=dep, G=flow, B=slope, A=river_tier*85
};

inline CityTile10mData build_city_tile_terrain_10m(
	const RegionData& region,
	int tile_id,
	const ErodedRegionField& field,
	int render_divisions = 200)
{
	CityTile10mData out;
	if (!field.valid || render_divisions < 8 || render_divisions > 512) return out;

	for (const auto& t : region.city_tiles)
	{
		if (t.id == tile_id)
		{
			out.tile = &t;
			break;
		}
	}
	if (!out.tile) return out;

	const auto& c0 = out.tile->corners_m[0]; // BL
	const auto& c1 = out.tile->corners_m[1]; // BR
	const auto& c2 = out.tile->corners_m[2]; // TR
	const auto& c3 = out.tile->corners_m[3]; // TL

	const double tile_size_m = out.tile->is_edge_tile ? 5000.0 : 10000.0;
	const int cell_res = static_cast<int>(std::lround(tile_size_m / ErodedRegionField::kNominalCellM));
	out.cell_res = cell_res;
	out.render_divisions = render_divisions;

	const auto sub = [](planet::Vec3 a, planet::Vec3 b) { return planet::Vec3{ a.x - b.x, a.y - b.y, a.z - b.z }; };
	const auto dot = [](planet::Vec3 a, planet::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };

	// 1. Pull FULL 10m cell grid straight out of the underlying eroded region field
	const std::size_t cell_count = static_cast<std::size_t>(cell_res) * cell_res;
	out.cell_heights_m.resize(cell_count);
	out.cell_bump.resize(cell_count);
	out.cell_slope.resize(cell_count, 0);
	out.cell_deposition.resize(cell_count, 0);
	out.cell_flow.resize(cell_count, 0);
	out.cell_river_tier.resize(cell_count, 0);
	out.normal_rgb.resize(cell_count * 3, 128);
	out.erosion_rgba.resize(cell_count * 4, 0);

	// Basis vectors for exact u/v -> world XZ mapping
	const double inv_tile_size = 1.0 / std::max(1.0, tile_size_m);
	const double ux = (c1.x - c0.x) * inv_tile_size;
	const double uz = (c1.z - c0.z) * inv_tile_size;
	const double vx = (c3.x - c0.x) * inv_tile_size;
	const double vz = (c3.z - c0.z) * inv_tile_size;
	const double cell_step = ErodedRegionField::kNominalCellM;
	const double u_frac_step = cell_step * inv_tile_size;

	capitalist::parallel_for_dynamic(static_cast<std::size_t>(cell_res), 16, [&](auto& next_chunk) {
	while (true)
	{
	const auto [y_begin, y_end] = next_chunk();
	if (y_begin >= y_end) break;
	for (int cy = static_cast<int>(y_begin); cy < static_cast<int>(y_end); ++cy)
	{
		const double v_frac = (static_cast<double>(cy) + 0.5) * u_frac_step;
		const double lx = (1.0 - v_frac) * c0.x + v_frac * c3.x;
		const double lz = (1.0 - v_frac) * c0.z + v_frac * c3.z;
		const double rx = (1.0 - v_frac) * c1.x + v_frac * c2.x;
		const double rz = (1.0 - v_frac) * c1.z + v_frac * c2.z;
		const double dx_row = rx - lx;
		const double dz_row = rz - lz;
		const std::size_t row_base = static_cast<std::size_t>(cy) * cell_res;
		for (int cx = 0; cx < cell_res; ++cx)
		{
			const double u_frac = (static_cast<double>(cx) + 0.5) * u_frac_step;
			const double px_m = lx + dx_row * u_frac;
			const double pz_m = lz + dz_row * u_frac;
			const RegionTerrainSample s = field.sample_at_m(px_m, pz_m, false);

			const std::size_t idx = row_base + cx;
			out.cell_heights_m[idx] = static_cast<float>(s.y_m);
			out.cell_bump[idx] = static_cast<float>(s.bump);
			const uint8_t dep_b = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.deposition * 255.0)), 0, 255));
			const uint8_t flow_b = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.flow * 255.0)), 0, 255));
			out.cell_deposition[idx] = dep_b;
			out.cell_flow[idx] = flow_b;
			out.cell_river_tier[idx] = s.river_tier;
			out.erosion_rgba[idx * 4 + 0] = dep_b;
			out.erosion_rgba[idx * 4 + 1] = flow_b;
			out.erosion_rgba[idx * 4 + 2] = 0;
			out.erosion_rgba[idx * 4 + 3] = static_cast<uint8_t>(std::min(255, static_cast<int>(s.river_tier) * 85));
		}
	}
	}
	});

	// Derive exact 10m slope & world-space normal map from the 10m height grid in parallel (zero extra samples!)
	capitalist::parallel_for_range(static_cast<std::size_t>(cell_res), 32, [&](std::size_t y_begin, std::size_t y_end) {
	for (int cy = static_cast<int>(y_begin); cy < static_cast<int>(y_end); ++cy)
	{
		const int y0 = std::max(0, cy - 1);
		const int y1 = std::min(cell_res - 1, cy + 1);
		const double inv_dv = 1.0 / std::max(cell_step, (y1 - y0) * cell_step);
		const std::size_t row_base = static_cast<std::size_t>(cy) * cell_res;
		const std::size_t row_y0 = static_cast<std::size_t>(y0) * cell_res;
		const std::size_t row_y1 = static_cast<std::size_t>(y1) * cell_res;
		for (int cx = 0; cx < cell_res; ++cx)
		{
			const int x0 = std::max(0, cx - 1);
			const int x1 = std::min(cell_res - 1, cx + 1);
			const double inv_du = 1.0 / std::max(cell_step, (x1 - x0) * cell_step);

			const double dh_du = (static_cast<double>(out.cell_heights_m[row_base + x1]) -
			                      static_cast<double>(out.cell_heights_m[row_base + x0])) * inv_du;
			const double dh_dv = (static_cast<double>(out.cell_heights_m[row_y1 + cx]) -
			                      static_cast<double>(out.cell_heights_m[row_y0 + cx])) * inv_dv;

			// Convert slope from tile (u, v) frame back to Godot world (X, Z) frame
			const double dh_dx = dh_du * ux + dh_dv * vx;
			const double dh_dz = dh_du * uz + dh_dv * vz;
			const double nx = -dh_dx;
			const double ny = 1.0;
			const double nz = -dh_dz;
			const double inv = 1.0 / std::sqrt(nx * nx + ny * ny + nz * nz);

			const std::size_t idx = row_base + cx;
			out.normal_rgb[idx * 3 + 0] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nx * inv * 0.5 + 0.5) * 255.0)), 0, 255));
			out.normal_rgb[idx * 3 + 1] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((ny * inv * 0.5 + 0.5) * 255.0)), 0, 255));
			out.normal_rgb[idx * 3 + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * inv * 0.5 + 0.5) * 255.0)), 0, 255));

			const double slp = std::sqrt(dh_du * dh_du + dh_dv * dh_dv);
			const uint8_t slp_b = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(slp * (255.0 / 1.5))), 0, 255));
			out.cell_slope[idx] = slp_b;
			out.erosion_rgba[idx * 4 + 2] = slp_b;
		}
	}
	});

	// 2. Build fast render mesh (default 200x200) sampled directly from the exact same 10m grid
	const int vert_count = (render_divisions + 1) * (render_divisions + 1);
	out.mesh.vertices.resize(vert_count);
	out.mesh.normals.assign(vert_count, { 0.0, 0.0, 0.0 });
	out.mesh.height_factors.resize(vert_count);

	for (int j = 0; j <= render_divisions; ++j)
	{
		const double v_frac = static_cast<double>(j) / render_divisions;
		const int cy = std::clamp(static_cast<int>(std::lround(v_frac * (cell_res - 1))), 0, cell_res - 1);
		for (int i = 0; i <= render_divisions; ++i)
		{
			const double u_frac = static_cast<double>(i) / render_divisions;
			const int cx = std::clamp(static_cast<int>(std::lround(u_frac * (cell_res - 1))), 0, cell_res - 1);
			const double px_m = (1.0 - v_frac) * ((1.0 - u_frac) * c0.x + u_frac * c1.x) +
			                    v_frac * ((1.0 - u_frac) * c3.x + u_frac * c2.x);
			const double pz_m = (1.0 - v_frac) * ((1.0 - u_frac) * c0.z + u_frac * c1.z) +
			                    v_frac * ((1.0 - u_frac) * c3.z + u_frac * c2.z);

			const std::size_t cidx = static_cast<std::size_t>(cy) * cell_res + cx;
			const int vidx = j * (render_divisions + 1) + i;
			out.mesh.vertices[vidx] = planet::Vec3{ px_m, static_cast<double>(out.cell_heights_m[cidx]), pz_m };
			out.mesh.height_factors[vidx] = static_cast<double>(out.cell_bump[cidx]);
		}
	}

	out.mesh.indices.reserve(static_cast<std::size_t>(render_divisions) * render_divisions * 6);
	for (int j = 0; j < render_divisions; ++j)
	{
		for (int i = 0; i < render_divisions; ++i)
		{
			const int idx0 = j * (render_divisions + 1) + i;
			const int idx1 = idx0 + 1;
			const int idx2 = (j + 1) * (render_divisions + 1) + i;
			const int idx3 = idx2 + 1;

			out.mesh.indices.push_back(idx0);
			out.mesh.indices.push_back(idx2);
			out.mesh.indices.push_back(idx1);
			out.mesh.indices.push_back(idx1);
			out.mesh.indices.push_back(idx2);
			out.mesh.indices.push_back(idx3);

			const auto edge1 = sub(out.mesh.vertices[idx2], out.mesh.vertices[idx0]);
			const auto edge2 = sub(out.mesh.vertices[idx1], out.mesh.vertices[idx0]);
			planet::Vec3 norm{
				edge2.y * edge1.z - edge2.z * edge1.y,
				edge2.z * edge1.x - edge2.x * edge1.z,
				edge2.x * edge1.y - edge2.y * edge1.x
			};
			out.mesh.normals[idx0].x += norm.x; out.mesh.normals[idx0].y += norm.y; out.mesh.normals[idx0].z += norm.z;
			out.mesh.normals[idx1].x += norm.x; out.mesh.normals[idx1].y += norm.y; out.mesh.normals[idx1].z += norm.z;
			out.mesh.normals[idx2].x += norm.x; out.mesh.normals[idx2].y += norm.y; out.mesh.normals[idx2].z += norm.z;
			out.mesh.normals[idx3].x += norm.x; out.mesh.normals[idx3].y += norm.y; out.mesh.normals[idx3].z += norm.z;
		}
	}

	for (int i = 0; i < vert_count; ++i)
	{
		const double len = std::sqrt(dot(out.mesh.normals[i], out.mesh.normals[i]));
		if (len > 1e-6)
		{
			out.mesh.normals[i] = planet::Vec3{ out.mesh.normals[i].x / len, out.mesh.normals[i].y / len, out.mesh.normals[i].z / len };
		}
		else
		{
			out.mesh.normals[i] = planet::Vec3{ 0.0, 1.0, 0.0 };
		}
	}

	return out;
}

} // namespace capitalist
