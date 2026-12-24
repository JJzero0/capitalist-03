#include "src/Region/RegionTerrainField.h"
#include "src/Region/RegionTerrain.h"
#include "src/Region/RegionCityGrid.h"
#include "src/Region/RegionRivers.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace capitalist;

static int g_pass = 0;
static int g_fail = 0;
static void check(bool cond, const char* msg)
{
	if (cond) { ++g_pass; std::printf("[PASS] %s\n", msg); }
	else      { ++g_fail; std::printf("[FAIL] %s\n", msg); }
}

static RegionData make_test_region()
{
	auto pd = std::make_shared<PlanetData>();
	pd->config.body_name = "TestPlanet";
	pd->config.radius_km = 6371.0;
	pd->config.surface_sea_level = 0.50;

	RegionData r;
	r.planet = pd;
	r.body_name = "TestPlanet";
	r.triangle_id = 42;
	r.sample_subdivisions = 16;
	r.center = { 0.0, 0.0, 6371.0 };
	r.normal = { 0.0, 0.0, 1.0 };
	r.tangent_x = { 1.0, 0.0, 0.0 };
	r.tangent_y = { 0.0, 1.0, 0.0 };

	// ~100 km equilateral triangle in local km
	r.planet_a = { -50.0, -28.8675, 6371.0 };
	r.planet_b = {  50.0, -28.8675, 6371.0 };
	r.planet_c = {   0.0,  57.7350, 6371.0 };
	r.base_edge_index = 0;

	const int n = r.sample_subdivisions;
	r.height_samples.reserve((n + 1) * (n + 2) / 2);
	for (int i = 0; i <= n; ++i)
	{
		for (int j = 0; j <= n - i; ++j)
		{
			const double bb = static_cast<double>(i) / n;
			const double bc = static_cast<double>(j) / n;
			const double ba = 1.0 - bb - bc;
			RegionHeightSample s;
			s.bary_a = ba; s.bary_b = bb; s.bary_c = bc;
			// Slope from ocean (bottom edge y=-29km) up to a high peak near apex (y=+57km)
			double h = 0.46 + 0.34 * bc + 0.06 * std::sin(bb * 6.28318);
			s.bump_height = std::clamp(h, 0.0, 1.0);
			r.height_samples.push_back(s);
		}
	}
	r.city_tiles = build_city_grid_for_region(r, 10000.0);
	return r;
}

int main()
{
	const RegionData r = make_test_region();
	check(!r.city_tiles.empty(), "city grid generated");

	// Synthetic Tier 2 river cutting through the center of the triangle
	RegionRiverPolyline river;
	river.tier = 2;
	river.width_m = 380.0;
	river.points.push_back({ 0.0, 0.0, -20000.0 });
	river.points.push_back({ 0.0, 0.0,  20000.0 });
	std::vector<RegionRiverPolyline> rivers = { river };

	auto t0 = std::chrono::steady_clock::now();
	const ErodedRegionField f1 = build_eroded_region_field(r, 10000.0, rivers, 1.0, 1.0);
	auto t1 = std::chrono::steady_clock::now();
	const double bake_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	std::printf("INFO: bake_ms = %.1f ms, edge_cells_10m = %d\n", bake_ms, f1.edge_cells_10m);

	check(f1.valid, "eroded field valid");
	check(f1.edge_cells_10m >= 9900 && f1.edge_cells_10m <= 10100, "~10k cells on longest edge at 10m res");

	// Determinism check
	const ErodedRegionField f2 = build_eroded_region_field(r, 10000.0, rivers, 1.0, 1.0);
	bool det_ok = (f1.eroded_delta == f2.eroded_delta) && (f1.deposition == f2.deposition);
	check(det_ok, "erosion bake is bit-identical across runs");

	// Erosion actually sculpted terrain + created deposition & flow
	double max_delta = 0.0, max_dep = 0.0, max_flow = 0.0;
	for (std::size_t i = 0; i < f1.eroded_delta.size(); ++i)
	{
		max_delta = std::max(max_delta, std::abs(static_cast<double>(f1.eroded_delta[i])));
		max_dep = std::max(max_dep, static_cast<double>(f1.deposition[i]));
		max_flow = std::max(max_flow, static_cast<double>(f1.flow[i]));
	}
	std::printf("INFO: max_delta = %.5f, max_dep = %.3f, max_flow = %.3f\n", max_delta, max_dep, max_flow);
	check(max_delta > 0.0005, "erosion sculpted non-trivial height deltas");
	check(max_dep > 0.2, "erosion produced alluvial sediment deposition");
	check(max_flow > 0.5, "erosion produced drainage flow accumulation");

	// River valley carving check (river centerline lower than bank 600m away on same height)
	const RegionTerrainSample bed = f1.sample_at_m(0.0, 0.0, false);
	const RegionTerrainSample bank = f1.sample_at_m(600.0, 0.0, false);
	std::printf("INFO: river bed y=%.2fm (tier=%d), bank y=%.2fm, diff=%.2fm\n",
		bed.y_m, (int)bed.river_tier, bank.y_m, bank.y_m - bed.y_m);
	check(bed.river_tier == 2, "river channel tier tagged inside carved bed");
	check(bank.y_m > bed.y_m + 5.0, "riverbed visibly carved below surrounding banks");

	// Ocean remains below sea level
	const RegionTerrainSample sea = f1.sample_at_m(0.0, 28000.0, false);
	check(sea.bump < f1.sea_level, "ocean remains cleanly below sea_level");

	// Region eroded mesh check (+Y normals & baked maps)
	t0 = std::chrono::steady_clock::now();
	const RegionErodedMesh rm = build_region_terrain_eroded(r, f1, 300, 256);
	t1 = std::chrono::steady_clock::now();
	std::printf("INFO: region mesh verts=%zu, tris=%zu, time=%.1f ms\n",
		rm.mesh.vertices.size(), rm.mesh.indices.size() / 3,
		std::chrono::duration<double, std::milli>(t1 - t0).count());
	check(!rm.mesh.vertices.empty() && !rm.mesh.indices.empty(), "region eroded mesh non-empty");
	double avg_ny = 0.0;
	for (const auto& nm : rm.mesh.normals) avg_ny += nm.y;
	avg_ny /= std::max<std::size_t>(1, rm.mesh.normals.size());
	std::printf("INFO: avg region normal.y = %.4f\n", avg_ny);
	check(avg_ny > 0.7, "region eroded mesh normals point upward (+Y)");
	check(rm.normal_rgb.size() == 256u * 256u * 3u, "region normal map baked");
	check(rm.erosion_rgba.size() == 256u * 256u * 4u, "region erosion mask baked");

	// Pick an inner 10km city tile and verify FULL 10m extraction + exact parity
	int inner_tile_id = -1;
	for (const auto& t : r.city_tiles)
	{
		if (!t.is_edge_tile) { inner_tile_id = t.id; break; }
	}
	check(inner_tile_id >= 0, "found inner 10km city tile");

	t0 = std::chrono::steady_clock::now();
	const CityTile10mData ct = build_city_tile_terrain_10m(r, inner_tile_id, f1, 200);
	t1 = std::chrono::steady_clock::now();
	std::printf("INFO: city 10m tile res=%dx%d (%zu cells), render_verts=%zu, time=%.1f ms\n",
		ct.cell_res, ct.cell_res, ct.cell_heights_m.size(), ct.mesh.vertices.size(),
		std::chrono::duration<double, std::milli>(t1 - t0).count());
	check(ct.cell_res == 1000, "inner city tile extracted at full 1000x1000 (10m) resolution");
	check(ct.normal_rgb.size() == 1000u * 1000u * 3u, "city 10m normal map generated");
	check(ct.mesh.vertices.size() == 201u * 201u, "city render mesh built at 200x200");

	// Check exact Region <-> City parity at sample cell (250, 750)
	const auto& c0 = ct.tile->corners_m[0];
	const auto& c1 = ct.tile->corners_m[1];
	const auto& c2 = ct.tile->corners_m[2];
	const auto& c3 = ct.tile->corners_m[3];
	const int cx = 250, cy = 750;
	const double uf = (cx + 0.5) * 10.0 / 10000.0;
	const double vf = (cy + 0.5) * 10.0 / 10000.0;
	const double px = (1.0 - vf) * ((1.0 - uf) * c0.x + uf * c1.x) + vf * ((1.0 - uf) * c3.x + uf * c2.x);
	const double pz = (1.0 - vf) * ((1.0 - uf) * c0.z + uf * c1.z) + vf * ((1.0 - uf) * c3.z + uf * c2.z);
	const RegionTerrainSample direct = f1.sample_at_m(px, pz, false);
	const double diff = std::abs(direct.y_m - static_cast<double>(ct.cell_heights_m[cy * 1000 + cx]));
	std::printf("INFO: Region<->City 10m height parity diff = %.6f m\n", diff);
	check(diff < 0.005, "exact Region <-> City 10m height parity (< 5 mm)");

	double avg_cny = 0.0;
	for (const auto& nm : ct.mesh.normals) avg_cny += nm.y;
	avg_cny /= std::max<std::size_t>(1, ct.mesh.normals.size());
	std::printf("INFO: avg city normal.y = %.4f\n", avg_cny);
	check(avg_cny > 0.7, "city mesh normals point upward (+Y)");

	std::printf("\nSUMMARY: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
