#pragma once

#include "src/simulation/SimulationTypes.h"
#include "src/core/ParallelFor.h"
#include "src/Region/RegionRivers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <string>
#include <vector>

namespace capitalist
{

// Full-resolution (10m cell) underlying terrain evaluation for a single L2 triangle region.
// Architecture:
//   1. Macro Base: exact barycentric sample from region.height_samples (anchored to committed sea level).
//   2. Physical Erosion Bake (256x256 over triangle bbox, cached per region):
//        - Priority-Flood + Stream-Power dendritic gully carving
//        - Particle hydraulic erosion (carved rills + alluvial sediment deposition)
//        - Thermal/talus relaxation (natural scree aprons below cliffs)
//        - River channel carving distance field (from build_region_rivers polylines)
//   3. Exact 10m Micro-Terrain Field (O(1) deterministic, anchored in planet 3D space so
//      neighboring triangles match seamlessly at borders):
//        - Gradient-damped multi-octave ridged/eroded fBm down to ~20m wavelength (10m Nyquist)
//        - River bed carving & flat floodplain shaping for Tier 1 / 2 / 3 rivers
//        - Returns bump height_factor, world Y metres, slope, erosion deposition, and wetness/flow.
struct RegionTerrainSample
{
	double bump = 0.0;        // Final normalized bump height (matches sea_level threshold)
	double y_m = 0.0;         // Godot Y-up elevation in metres (includes sphere curvature)
	double slope = 0.0;       // Approximate rise/run magnitude (0 = flat, >= 1 = 45deg cliff)
	double deposition = 0.0;  // 0..1 sediment / alluvial soil richness (high in fans & valleys)
	double flow = 0.0;        // 0..1 drainage / gully wetness (high in ravines & riverbanks)
	double river_dist = 1e9;  // Horizontal distance to nearest river centerline in metres
	uint8_t river_tier = 0;   // 0=none, 1=creek, 2=river, 3=major river
};

struct ErodedRegionField
{
	static constexpr int kBakeRes = 256;
	static constexpr double kNominalCellM = 10.0;

	bool valid = false;
	std::uint64_t planet_seed = 0;
	double sea_level = capitalist::SEA_LEVEL_BUMP;
	double height_range_m = 10000.0;
	int sample_subdivisions = 0;
	double longest_km = 100.0;
	int edge_cells_10m = 10000; // ~10k cells on the longest edge of the triangle

	planet::Vec3 corners[3]{};
	double denominator = 1.0;
	// Precomputed barycentric linear coefficients (eliminates per-sample divisions)
	double bary_a_x = 0.0;
	double bary_a_y = 0.0;
	double bary_b_x = 0.0;
	double bary_b_y = 0.0;
	double safe_height_range_m = 10000.0;
	double inv_safe_height_range_m = 1.0 / 10000.0;

	// Region tangent frame (copied so field is self-contained for fast sampling)
	planet::Vec3 center{};
	planet::Vec3 normal{};
	planet::Vec3 tangent_x{};
	planet::Vec3 tangent_y{};

	// Local XY bounding box in km (X = local.x, Y = local.z; Godot Z = -Y * 1000)
	double min_x_km = 0.0;
	double max_x_km = 0.0;
	double min_y_km = 0.0;
	double max_y_km = 0.0;
	double inv_span_x = 1.0;
	double inv_span_y = 1.0;
	// Precomputed river-grid horizontal bounds in metres
	double river_min_x_m = 0.0;
	double river_min_z_m = 0.0;
	double river_scale_x = 0.0;
	double river_scale_z = 0.0;

	// Baked physical erosion maps (kBakeRes * kBakeRes)
	std::vector<float> eroded_delta; // Delta in normalized bump units (negative = carved, positive = deposited)
	std::vector<float> deposition;   // 0..1 alluvial sediment deposit
	std::vector<float> flow;         // 0..1 normalized log flow accumulation

	// Compact flattened river segments for fast local distance queries (Godot XZ metres)
	struct RiverSeg
	{
		float x0, z0, abx, abz;
		float inv_ab2;
		float half_w_m;
		float inv_half_w_m;
		float bank_w_m;
		float bank_w_sq;
		float inv_bank_w_m;
		float inv_bank_span_m;
		float carve_m;
		uint8_t tier;
	};
	std::vector<RiverSeg> river_segs;
	// Coarse 64x64 spatial grid of river segment indices covering bbox for O(1) river carving
	static constexpr int kRiverGridRes = 64;
	std::vector<int> river_grid_head;
	std::vector<int> river_grid_next;
	std::vector<int> river_grid_seg;

	// Base height lookup (exact same math as RegionTerrain.h / RegionCityGrid.h)
	std::vector<double> base_samples;

	// Tuning parameters (exposed so UI/tests can adjust erosion intensity cleanly)
	double erosion_strength = 1.0;
	double micro_detail_strength = 1.0;

	// --- Deterministic Hashing & Smooth 3D Value Noise (border-seamless in planet space) ---
	static inline std::uint64_t fnv1a_str(const std::string& s)
	{
		std::uint64_t h = 14695981039346656037ull;
		for (unsigned char c : s)
		{
			h ^= static_cast<std::uint64_t>(c);
			h *= 1099511628211ull;
		}
		return h;
	}

	static inline double mix_hash3(std::uint64_t h)
	{
		h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
		h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
		h ^= (h >> 31);
		return static_cast<double>(h & 0x001FFFFFFFFFFFFFull) * (1.0 / 9007199254740992.0); // [0, 1)
	}

	static inline double hash3(int64_t ix, int64_t iy, int64_t iz, std::uint64_t seed)
	{
		const std::uint64_t x = static_cast<std::uint64_t>(ix) * 0x9E3779B97F4A7C15ull;
		const std::uint64_t y = static_cast<std::uint64_t>(iy) * 0xBF58476D1CE4E5B9ull;
		const std::uint64_t z = static_cast<std::uint64_t>(iz) * 0x94D049BB133111EBull;
		return mix_hash3(x ^ y ^ z ^ seed);
	}

	// Returns value in [-1, 1] and analytic gradient (gx, gy, gz)
	static inline double vnoise3d_grad(double x, double y, double z, std::uint64_t seed,
		double& gx, double& gy, double& gz)
	{
		const double flx = std::floor(x);
		const double fly = std::floor(y);
		const double flz = std::floor(z);
		const int64_t ix = static_cast<int64_t>(flx);
		const int64_t iy = static_cast<int64_t>(fly);
		const int64_t iz = static_cast<int64_t>(flz);
		const double fx = x - flx;
		const double fy = y - fly;
		const double fz = z - flz;

		// Quintic smoothstep + derivative
		const double ux = fx * fx * fx * (fx * (fx * 6.0 - 15.0) + 10.0);
		const double uy = fy * fy * fy * (fy * (fy * 6.0 - 15.0) + 10.0);
		const double uz = fz * fz * fz * (fz * (fz * 6.0 - 15.0) + 10.0);
		const double dux = 30.0 * fx * fx * (fx * (fx - 2.0) + 1.0);
		const double duy = 30.0 * fy * fy * (fy * (fy - 2.0) + 1.0);
		const double duz = 30.0 * fz * fz * (fz * (fz - 2.0) + 1.0);

		// Precompute per-axis hash terms (6 multiplies instead of 24; bit-identical to hash3)
		const std::uint64_t hx0 = static_cast<std::uint64_t>(ix) * 0x9E3779B97F4A7C15ull ^ seed;
		const std::uint64_t hx1 = static_cast<std::uint64_t>(ix + 1) * 0x9E3779B97F4A7C15ull ^ seed;
		const std::uint64_t hy0 = static_cast<std::uint64_t>(iy) * 0xBF58476D1CE4E5B9ull;
		const std::uint64_t hy1 = static_cast<std::uint64_t>(iy + 1) * 0xBF58476D1CE4E5B9ull;
		const std::uint64_t hz0 = static_cast<std::uint64_t>(iz) * 0x94D049BB133111EBull;
		const std::uint64_t hz1 = static_cast<std::uint64_t>(iz + 1) * 0x94D049BB133111EBull;

		const std::uint64_t h00 = hx0 ^ hy0;
		const std::uint64_t h10 = hx1 ^ hy0;
		const std::uint64_t h01 = hx0 ^ hy1;
		const std::uint64_t h11 = hx1 ^ hy1;

		const double a = mix_hash3(h00 ^ hz0) * 2.0 - 1.0;
		const double b = mix_hash3(h10 ^ hz0) * 2.0 - 1.0;
		const double c = mix_hash3(h01 ^ hz0) * 2.0 - 1.0;
		const double d = mix_hash3(h11 ^ hz0) * 2.0 - 1.0;
		const double e = mix_hash3(h00 ^ hz1) * 2.0 - 1.0;
		const double f = mix_hash3(h10 ^ hz1) * 2.0 - 1.0;
		const double g = mix_hash3(h01 ^ hz1) * 2.0 - 1.0;
		const double h = mix_hash3(h11 ^ hz1) * 2.0 - 1.0;

		const double k0 = a;
		const double k1 = b - a;
		const double k2 = c - a;
		const double k3 = e - a;
		const double k4 = a - b - c + d;
		const double k5 = a - c - e + g;
		const double k6 = a - b - e + f;
		const double k7 = -a + b + c - d + e - f - g + h;

		gx = dux * (k1 + k4 * uy + k6 * uz + k7 * uy * uz);
		gy = duy * (k2 + k5 * uz + k4 * ux + k7 * uz * ux);
		gz = duz * (k3 + k6 * ux + k5 * uy + k7 * ux * uy);
		return k0 + k1 * ux + k2 * uy + k3 * uz + k4 * ux * uy + k5 * uy * uz + k6 * uz * ux + k7 * ux * uy * uz;
	}

	// Dedicated gradient-free 3D value noise (avoids unused derivative computation during domain warping)
	static inline double vnoise3d(double x, double y, double z, std::uint64_t seed)
	{
		const double flx = std::floor(x);
		const double fly = std::floor(y);
		const double flz = std::floor(z);
		const int64_t ix = static_cast<int64_t>(flx);
		const int64_t iy = static_cast<int64_t>(fly);
		const int64_t iz = static_cast<int64_t>(flz);
		const double fx = x - flx;
		const double fy = y - fly;
		const double fz = z - flz;

		const double ux = fx * fx * fx * (fx * (fx * 6.0 - 15.0) + 10.0);
		const double uy = fy * fy * fy * (fy * (fy * 6.0 - 15.0) + 10.0);
		const double uz = fz * fz * fz * (fz * (fz * 6.0 - 15.0) + 10.0);

		const std::uint64_t hx0 = static_cast<std::uint64_t>(ix) * 0x9E3779B97F4A7C15ull ^ seed;
		const std::uint64_t hx1 = static_cast<std::uint64_t>(ix + 1) * 0x9E3779B97F4A7C15ull ^ seed;
		const std::uint64_t hy0 = static_cast<std::uint64_t>(iy) * 0xBF58476D1CE4E5B9ull;
		const std::uint64_t hy1 = static_cast<std::uint64_t>(iy + 1) * 0xBF58476D1CE4E5B9ull;
		const std::uint64_t hz0 = static_cast<std::uint64_t>(iz) * 0x94D049BB133111EBull;
		const std::uint64_t hz1 = static_cast<std::uint64_t>(iz + 1) * 0x94D049BB133111EBull;

		const std::uint64_t h00 = hx0 ^ hy0;
		const std::uint64_t h10 = hx1 ^ hy0;
		const std::uint64_t h01 = hx0 ^ hy1;
		const std::uint64_t h11 = hx1 ^ hy1;

		const double a = mix_hash3(h00 ^ hz0) * 2.0 - 1.0;
		const double b = mix_hash3(h10 ^ hz0) * 2.0 - 1.0;
		const double c = mix_hash3(h01 ^ hz0) * 2.0 - 1.0;
		const double d = mix_hash3(h11 ^ hz0) * 2.0 - 1.0;
		const double e = mix_hash3(h00 ^ hz1) * 2.0 - 1.0;
		const double f = mix_hash3(h10 ^ hz1) * 2.0 - 1.0;
		const double g = mix_hash3(h01 ^ hz1) * 2.0 - 1.0;
		const double h = mix_hash3(h11 ^ hz1) * 2.0 - 1.0;

		const double ab = a + (b - a) * ux;
		const double cd = c + (d - c) * ux;
		const double ef = e + (f - e) * ux;
		const double gh = g + (h - g) * ux;
		const double z0 = ab + (cd - ab) * uy;
		const double z1 = ef + (gh - ef) * uy;
		return z0 + (z1 - z0) * uz;
	}

	// Fast hash-based deterministic RNG (for particle droplet erosion)
	static inline std::uint32_t xorshift32(std::uint32_t& state)
	{
		std::uint32_t x = state;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		state = x;
		return x;
	}

	inline int base_sample_index(int i, int j) const
	{
		const int n = sample_subdivisions;
		return i * (n + 1) - i * (i - 1) / 2 + j;
	}

	inline double sample_base_bump_bary(double bary_b, double bary_c) const
	{
		const int n = sample_subdivisions;
		if (n < 1 || base_samples.empty()) return sea_level;
		const double qb = std::clamp(bary_b * n, 0.0, static_cast<double>(n));
		const double qc = std::clamp(bary_c * n, 0.0, static_cast<double>(n));
		const int i = std::min(n - 1, static_cast<int>(std::floor(qb)));
		const int j = std::min(n - i - 1, static_cast<int>(std::floor(qc)));
		const double fi = qb - i;
		const double fj = qc - j;
		if (fi + fj <= 1.0 || i + j == n - 1)
		{
			return (1.0 - fi - fj) * base_samples[base_sample_index(i, j)] +
			       fi * base_samples[base_sample_index(i + 1, j)] +
			       fj * base_samples[base_sample_index(i, j + 1)];
		}
		return (1.0 - fj) * base_samples[base_sample_index(i + 1, j)] +
		       (1.0 - fi) * base_samples[base_sample_index(i, j + 1)] +
		       (fi + fj - 1.0) * base_samples[base_sample_index(i + 1, j + 1)];
	}

	inline double sample_base_bump_xy(double px_km, double py_km, double& out_curvature_km) const
	{
		const double dx = px_km - corners[2].x;
		const double dy = py_km - corners[2].z;
		const double ba = bary_a_x * dx + bary_a_y * dy;
		const double bb = bary_b_x * dx + bary_b_y * dy;
		const double bc = 1.0 - ba - bb;
		out_curvature_km = ba * corners[0].y + bb * corners[1].y + bc * corners[2].y;
		return sample_base_bump_bary(std::clamp(bb, 0.0, 1.0), std::clamp(bc, 0.0, 1.0));
	}

	inline void sample_baked_maps(double px_km, double py_km,
		double& out_delta, double& out_dep, double& out_flow) const
	{
		const double fx = std::clamp((px_km - min_x_km) * inv_span_x, 0.0, 1.0) * (kBakeRes - 1);
		const double fy = std::clamp((py_km - min_y_km) * inv_span_y, 0.0, 1.0) * (kBakeRes - 1);
		const int x0 = std::min(kBakeRes - 2, std::max(0, static_cast<int>(std::floor(fx))));
		const int y0 = std::min(kBakeRes - 2, std::max(0, static_cast<int>(std::floor(fy))));
		const double tx = fx - x0;
		const double ty = fy - y0;

		const int i00 = y0 * kBakeRes + x0;
		const int i10 = i00 + 1;
		const int i01 = i00 + kBakeRes;
		const int i11 = i01 + 1;

		const double w00 = (1.0 - tx) * (1.0 - ty);
		const double w10 = tx * (1.0 - ty);
		const double w01 = (1.0 - tx) * ty;
		const double w11 = tx * ty;

		out_delta = w00 * eroded_delta[i00] + w10 * eroded_delta[i10] + w01 * eroded_delta[i01] + w11 * eroded_delta[i11];
		out_dep   = w00 * deposition[i00]   + w10 * deposition[i10]   + w01 * deposition[i01]   + w11 * deposition[i11];
		out_flow  = w00 * flow[i00]         + w10 * flow[i10]         + w01 * flow[i01]         + w11 * flow[i11];
	}

	// Build spatial index over river polylines for O(1) distance & carving lookup
	inline void index_rivers(const std::vector<RegionRiverPolyline>& rivers)
	{
		river_segs.clear();
		river_grid_head.assign(kRiverGridRes * kRiverGridRes, -1);
		river_grid_next.clear();
		river_grid_seg.clear();

		river_min_x_m = min_x_km * 1000.0;
		const double max_x_m = max_x_km * 1000.0;
		river_min_z_m = -max_y_km * 1000.0;
		const double max_z_m = -min_y_km * 1000.0;
		const double span_x_m = std::max(1.0, max_x_m - river_min_x_m);
		const double span_z_m = std::max(1.0, max_z_m - river_min_z_m);
		river_scale_x = static_cast<double>(kRiverGridRes) / span_x_m;
		river_scale_z = static_cast<double>(kRiverGridRes) / span_z_m;

		if (rivers.empty()) return;

		auto to_gx = [&](double x) {
			return std::clamp(static_cast<int>(std::floor((x - river_min_x_m) * river_scale_x)), 0, kRiverGridRes - 1);
		};
		auto to_gz = [&](double z) {
			return std::clamp(static_cast<int>(std::floor((z - river_min_z_m) * river_scale_z)), 0, kRiverGridRes - 1);
		};

		for (const auto& poly : rivers)
		{
			if (poly.points.size() < 2) continue;
			const int tier = std::clamp(poly.tier, 1, 3);
			// Thicker continuous 10m cell river widths (so even creeks never pinch/stop diagonally!)
			const float half_w_m = (tier >= 3) ? 65.0f : ((tier == 2) ? 28.0f : 14.0f);
			const float bank_w_m = (tier >= 3) ? 950.0f : ((tier == 2) ? 520.0f : 260.0f);
			const float carve_m  = (tier >= 3) ? 40.0f : ((tier == 2) ? 22.0f : 11.0f);
			const float inv_half_w = 1.0f / std::max(1.0f, half_w_m);
			const float inv_bank_w = 1.0f / std::max(1.0f, bank_w_m);
			const float inv_bank_span = 1.0f / std::max(1.0f, bank_w_m - half_w_m);
			const float bank_w_sq = bank_w_m * bank_w_m;

			for (std::size_t i = 0; i + 1 < poly.points.size(); ++i)
			{
				const auto& a = poly.points[i];
				const auto& b = poly.points[i + 1];
				const float ax = static_cast<float>(a.x);
				const float az = static_cast<float>(a.z);
				const float abx = static_cast<float>(b.x) - ax;
				const float abz = static_cast<float>(b.z) - az;
				const float ab2 = abx * abx + abz * abz;
				const float inv_ab2 = (ab2 > 1e-6f) ? (1.0f / ab2) : 0.0f;

				const int seg_id = static_cast<int>(river_segs.size());
				river_segs.push_back({
					ax, az, abx, abz, inv_ab2,
					half_w_m, inv_half_w,
					bank_w_m, bank_w_sq, inv_bank_w, inv_bank_span,
					carve_m, static_cast<uint8_t>(tier)
				});

				const double pad = static_cast<double>(bank_w_m) + 40.0;
				const int gx0 = to_gx(std::min(a.x, b.x) - pad);
				const int gx1 = to_gx(std::max(a.x, b.x) + pad);
				const int gz0 = to_gz(std::min(a.z, b.z) - pad);
				const int gz1 = to_gz(std::max(a.z, b.z) + pad);
				for (int gz = gz0; gz <= gz1; ++gz)
				{
					for (int gx = gx0; gx <= gx1; ++gx)
					{
						const int cell = gz * kRiverGridRes + gx;
						river_grid_seg.push_back(seg_id);
						river_grid_next.push_back(river_grid_head[cell]);
						river_grid_head[cell] = static_cast<int>(river_grid_seg.size()) - 1;
					}
				}
			}
		}
	}

	// Returns nearest river influence (carve height in metres, distance, tier) at Godot XZ metres
	inline void query_river_carve(double x_m, double z_m,
		double& out_carve_m, double& out_dist_m, uint8_t& out_tier, double& out_wetness) const
	{
		out_carve_m = 0.0;
		out_dist_m = 1e9;
		out_tier = 0;
		out_wetness = 0.0;
		if (river_segs.empty()) return;

		const int gx = std::clamp(static_cast<int>(std::floor((x_m - river_min_x_m) * river_scale_x)), 0, kRiverGridRes - 1);
		const int gz = std::clamp(static_cast<int>(std::floor((z_m - river_min_z_m) * river_scale_z)), 0, kRiverGridRes - 1);

		int node = river_grid_head[gz * kRiverGridRes + gx];
		if (node < 0) return;

		double best_dist_sq = 1e18;
		const double xf = x_m;
		const double zf = z_m;
		while (node >= 0)
		{
			const RiverSeg& s = river_segs[river_grid_seg[node]];
			const double rx = xf - static_cast<double>(s.x0);
			const double rz = zf - static_cast<double>(s.z0);
			const double t = (s.inv_ab2 > 0.0f)
				? std::clamp((rx * static_cast<double>(s.abx) + rz * static_cast<double>(s.abz)) * static_cast<double>(s.inv_ab2), 0.0, 1.0)
				: 0.0;
			const double dx = rx - static_cast<double>(s.abx) * t;
			const double dz = rz - static_cast<double>(s.abz) * t;
			const double dist_sq = dx * dx + dz * dz;

			if (dist_sq < best_dist_sq)
			{
				best_dist_sq = dist_sq;
			}
			if (dist_sq < static_cast<double>(s.bank_w_sq))
			{
				const double dist = std::sqrt(dist_sq);
				double carve = 0.0;
				if (dist <= static_cast<double>(s.half_w_m))
				{
					const double u = dist * static_cast<double>(s.inv_half_w_m);
					carve = static_cast<double>(s.carve_m) * (1.0 - 0.18 * u * u);
					if (s.tier > out_tier) out_tier = s.tier;
				}
				else
				{
					const double u = (dist - static_cast<double>(s.half_w_m)) * static_cast<double>(s.inv_bank_span_m);
					const double wall = 1.0 - u * u * (3.0 - 2.0 * u);
					carve = static_cast<double>(s.carve_m) * 0.82 * wall * wall;
				}
				if (carve > out_carve_m) out_carve_m = carve;
				const double wet = std::clamp(1.0 - dist * static_cast<double>(s.inv_bank_w_m), 0.0, 1.0);
				if (wet > out_wetness) out_wetness = wet;
			}
			node = river_grid_next[node];
		}
		if (best_dist_sq < 1e18)
		{
			out_dist_m = std::sqrt(best_dist_sq);
		}
	}

	// Main 10m-resolution deterministic evaluation at Godot horizontal coordinates (x_m, z_m).
	// Set snap_to_10m=true when querying parcel cells so every coordinate snaps to the exact underlying 10m lattice.
	inline RegionTerrainSample sample_at_m(double x_m, double z_m, bool snap_to_10m = false) const
	{
		RegionTerrainSample out;
		if (!valid) return out;

		if (snap_to_10m)
		{
			x_m = std::floor(x_m / kNominalCellM) * kNominalCellM + kNominalCellM * 0.5;
			z_m = std::floor(z_m / kNominalCellM) * kNominalCellM + kNominalCellM * 0.5;
		}

		const double px_km = x_m * 0.001;
		const double py_km = -z_m * 0.001;
		double curvature_km = 0.0;
		const double base_bump = sample_base_bump_xy(px_km, py_km, curvature_km);

		// Above sea level factor: 0 in ocean & right at beach, ramps smoothly into land relief
		const double above_sea = base_bump - sea_level;
		const double safe_hr = safe_height_range_m;
		const double base_elev_m = above_sea * safe_hr;

		// Smooth coastal mask so beaches & ocean floor remain clean and navigable
		const double land_mask = std::clamp((above_sea - 0.0015) * (1.0 / 0.025), 0.0, 1.0);
		const double land_smooth = land_mask * land_mask * (3.0 - 2.0 * land_mask);
		const double high_mask = std::clamp(above_sea * (1.0 / 0.22), 0.0, 1.0);

		// Baked physical erosion maps (real dendritic gullies + alluvial fans)
		double e_delta = 0.0, e_dep = 0.0, e_flow = 0.0;
		sample_baked_maps(px_km, py_km, e_delta, e_dep, e_flow);

		// Multi-scale gradient-damped eroded fBm + ridged gullies down to ~20m wavelength (10m Nyquist)
		double micro_m = 0.0;
		double micro_ridge_factor = 0.0;
		if (land_smooth > 0.001 && micro_detail_strength > 0.0)
		{
			// World planet-space coordinates (km) for seamless cross-triangle micro-terrain
			const double wx = center.x + px_km * tangent_x.x + py_km * tangent_y.x;
			const double wy = center.y + px_km * tangent_x.y + py_km * tangent_y.y;
			const double wz = center.z + px_km * tangent_x.z + py_km * tangent_y.z;

			// Domain warp for natural folded geology
			const double wfx = wx * 0.14;
			const double wfy = wy * 0.14;
			const double wfz = wz * 0.14;
			const double qx = vnoise3d(wfx, wfy, wfz, planet_seed ^ 0xA11CE5u);
			const double qy = vnoise3d(wfx + 3.1, wfy - 1.7, wfz + 5.3, planet_seed ^ 0xB22DF7u);
			const double qz = vnoise3d(wfx - 2.4, wfy + 4.9, wfz - 0.8, planet_seed ^ 0xC33EF9u);

			const double swx = wx + qx * 1.15;
			const double swy = wy + qy * 1.15;
			const double swz = wz + qz * 1.15;

			// Amplitude scales from gentle plains (~28m rolls) to dramatic carved mountain ridges (~340m)
			const double macro_amp_m = (28.0 + 340.0 * high_mask + 125.0 * e_flow) * land_smooth * micro_detail_strength;
			const double inv_high = 1.0 - high_mask;
			const double two_high = 2.0 * high_mask;
			const double dep_lo = 1.0 - 0.52 * e_dep * 0.3;
			const double dep_hi = 1.0 - 0.52 * e_dep;

			double sum = 0.0;
			double freq = 0.35;  // starts ~2.85 km wavelength
			double amp = 0.55;
			double dx_acc = 0.0, dy_acc = 0.0, dz_acc = 0.0;
			constexpr int kOctaves = 8;
			double ridge_acc = 0.0;
			for (int oct = 0; oct < kOctaves; ++oct)
			{
				double gx = 0.0, gy = 0.0, gz = 0.0;
				const double n = vnoise3d_grad(swx * freq, swy * freq, swz * freq,
					planet_seed + static_cast<std::uint64_t>(oct) * 0x9E3779B9ull, gx, gy, gz);
				const double abs_n = std::abs(n);
				const double ridge = 1.0 - abs_n;
				const double r_sharp = ridge * ridge;
				const double g_scale = inv_high + ((n >= 0.0) ? -two_high : two_high) * ridge;

				dx_acc += gx * g_scale;
				dy_acc += gy * g_scale;
				dz_acc += gz * g_scale;

				const double grad_mag2 = dx_acc * dx_acc + dy_acc * dy_acc + dz_acc * dz_acc;
				const double damp = 1.0 / (1.0 + 0.16 * grad_mag2);

				const double h_val = inv_high * (n * 0.5) + high_mask * (r_sharp - 0.38);
				const double dep_smooth = (oct >= 3) ? dep_hi : dep_lo;
				sum += h_val * amp * damp * dep_smooth;
				if (oct >= 2 && oct <= 5) ridge_acc += r_sharp * amp;

				freq *= 2.03;
				amp *= 0.49;
			}
			micro_m = sum * macro_amp_m;
			micro_ridge_factor = std::clamp(ridge_acc, 0.0, 1.0);
		}

		// River valley carving (carves real channels + floodplains into the underlying 10m terrain)
		double river_carve_m = 0.0;
		double river_dist_m = 1e9;
		uint8_t river_tier = 0;
		double river_wet = 0.0;
		query_river_carve(x_m, z_m, river_carve_m, river_dist_m, river_tier, river_wet);

		// Combine all elevation layers (keep riverbeds above oceanfloor, never raise ocean above sea)
		double elev_m = base_elev_m + (e_delta * safe_hr * erosion_strength) + micro_m;
		if (above_sea > 0.0 && river_carve_m > 0.0)
		{
			const double max_cut = std::max(0.0, elev_m - std::min(elev_m, -1.5));
			const double cut = std::min(river_carve_m, max_cut);
			elev_m -= cut;
			if (river_wet > 0.15)
			{
				e_dep = std::min(1.0, e_dep + river_wet * 0.55);
			}
		}

		out.bump = std::clamp(sea_level + elev_m * inv_safe_height_range_m, 0.0, 1.0);
		out.y_m = curvature_km * 1000.0 + elev_m;
		out.deposition = std::clamp(e_dep * (1.0 - 0.35 * micro_ridge_factor), 0.0, 1.0);
		out.flow = std::clamp(std::max(e_flow, river_wet), 0.0, 1.0);
		out.river_dist = river_dist_m;
		out.river_tier = river_tier;
		return out;
	}

	// Fast elevation-only helper (used for finite-difference slope & normals)
	inline double sample_y_only(double x_m, double z_m) const
	{
		return sample_at_m(x_m, z_m, false).y_m;
	}

	// Full sample with finite-difference slope at given step_m (e.g. 10m in City, 80m in Region)
	inline RegionTerrainSample sample_with_slope(double x_m, double z_m, double step_m = 10.0) const
	{
		RegionTerrainSample s = sample_at_m(x_m, z_m, false);
		const double hx0 = sample_y_only(x_m - step_m, z_m);
		const double hx1 = sample_y_only(x_m + step_m, z_m);
		const double hz0 = sample_y_only(x_m, z_m - step_m);
		const double hz1 = sample_y_only(x_m, z_m + step_m);
		const double dx = (hx1 - hx0) / (2.0 * step_m);
		const double dz = (hz1 - hz0) / (2.0 * step_m);
		s.slope = std::sqrt(dx * dx + dz * dz);
		return s;
	}

	// Computes unit Godot Y-up normal at (x_m, z_m) using central differences over step_m
	inline planet::Vec3 sample_normal_at_m(double x_m, double z_m, double step_m = 10.0) const
	{
		const double hx0 = sample_y_only(x_m - step_m, z_m);
		const double hx1 = sample_y_only(x_m + step_m, z_m);
		const double hz0 = sample_y_only(x_m, z_m - step_m);
		const double hz1 = sample_y_only(x_m, z_m + step_m);
		const double nx = -(hx1 - hx0) / (2.0 * step_m);
		const double ny = 1.0;
		const double nz = -(hz1 - hz0) / (2.0 * step_m);
		const double inv = 1.0 / std::sqrt(nx * nx + ny * ny + nz * nz);
		return { nx * inv, ny * inv, nz * inv };
	}
};

// Bakes a physical erosion field for a region (Priority-Flood dendritic stream-power carving +
// particle hydraulic erosion + thermal talus relaxation + river carving index).
inline ErodedRegionField build_eroded_region_field(
	const RegionData& region,
	double height_range_m,
	const std::vector<RegionRiverPolyline>& rivers = {},
	double erosion_strength = 1.0,
	double micro_detail_strength = 1.0)
{
	ErodedRegionField f;
	const int n = region.sample_subdivisions;
	if (!region.planet || n < 1 || n > 256 || !std::isfinite(height_range_m) || height_range_m <= 0.0)
	{
		return f;
	}
	const std::size_t expected = static_cast<std::size_t>((n + 1) * (n + 2) / 2);
	if (region.height_samples.size() != expected) return f;

	const auto dot = [](planet::Vec3 a, planet::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const auto sub = [](planet::Vec3 a, planet::Vec3 b) { return planet::Vec3{ a.x - b.x, a.y - b.y, a.z - b.z }; };
	const auto len = [&](planet::Vec3 v) { return std::sqrt(dot(v, v)); };
	const auto local = [&](planet::Vec3 p) {
		const auto d = sub(p, region.center);
		return planet::Vec3{ dot(d, region.tangent_x), dot(d, region.normal), dot(d, region.tangent_y) };
	};

	f.corners[0] = local(region.planet_a);
	f.corners[1] = local(region.planet_b);
	f.corners[2] = local(region.planet_c);
	f.denominator = (f.corners[1].z - f.corners[2].z) * (f.corners[0].x - f.corners[2].x) +
	                (f.corners[2].x - f.corners[1].x) * (f.corners[0].z - f.corners[2].z);
	if (std::abs(f.denominator) < 1e-12) return f;
	const double inv_denom = 1.0 / f.denominator;
	f.bary_a_x = (f.corners[1].z - f.corners[2].z) * inv_denom;
	f.bary_a_y = (f.corners[2].x - f.corners[1].x) * inv_denom;
	f.bary_b_x = (f.corners[2].z - f.corners[0].z) * inv_denom;
	f.bary_b_y = (f.corners[0].x - f.corners[2].x) * inv_denom;

	f.planet_seed = ErodedRegionField::fnv1a_str(region.body_name);
	f.sea_level = (region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: capitalist::SEA_LEVEL_BUMP;
	f.height_range_m = height_range_m;
	f.safe_height_range_m = std::max(100.0, height_range_m);
	f.inv_safe_height_range_m = 1.0 / f.safe_height_range_m;
	f.sample_subdivisions = n;
	f.center = region.center;
	f.normal = region.normal;
	f.tangent_x = region.tangent_x;
	f.tangent_y = region.tangent_y;
	f.erosion_strength = std::max(0.0, erosion_strength);
	f.micro_detail_strength = std::max(0.0, micro_detail_strength);

	f.longest_km = std::max({
		len(sub(region.planet_a, region.planet_b)),
		len(sub(region.planet_b, region.planet_c)),
		len(sub(region.planet_c, region.planet_a))
	});
	f.edge_cells_10m = std::max(100, static_cast<int>(std::lround(f.longest_km * 1000.0 / ErodedRegionField::kNominalCellM)));

	f.min_x_km = std::min({ f.corners[0].x, f.corners[1].x, f.corners[2].x });
	f.max_x_km = std::max({ f.corners[0].x, f.corners[1].x, f.corners[2].x });
	f.min_y_km = std::min({ f.corners[0].z, f.corners[1].z, f.corners[2].z });
	f.max_y_km = std::max({ f.corners[0].z, f.corners[1].z, f.corners[2].z });
	f.inv_span_x = 1.0 / std::max(1e-6, f.max_x_km - f.min_x_km);
	f.inv_span_y = 1.0 / std::max(1e-6, f.max_y_km - f.min_y_km);

	f.base_samples.resize(expected);
	for (std::size_t i = 0; i < expected; ++i)
	{
		f.base_samples[i] = region.height_samples[i].bump_height;
	}

	constexpr int R = ErodedRegionField::kBakeRes;
	constexpr int N = R * R;
	const double span_x = std::max(1e-6, f.max_x_km - f.min_x_km);
	const double span_y = std::max(1e-6, f.max_y_km - f.min_y_km);
	const double cell_km = 0.5 * (span_x + span_y) / static_cast<double>(R - 1);

	std::vector<float> h0(N, 0.0f);
	std::vector<float> h(N, 0.0f);
	std::vector<uint8_t> is_land(N, 0);
	std::vector<float> dep(N, 0.0f);
	std::vector<float> flow_acc(N, 0.0f);

	std::atomic<int> land_cells_atomic{ 0 };
	const double inv_r_m1 = 1.0 / static_cast<double>(R - 1);
	capitalist::parallel_for_range(static_cast<std::size_t>(R), 32, [&](std::size_t y_begin, std::size_t y_end) {
	int local_land = 0;
	for (int gy = static_cast<int>(y_begin); gy < static_cast<int>(y_end); ++gy)
	{
		const double py_km = f.min_y_km + (static_cast<double>(gy) * inv_r_m1) * span_y;
		for (int gx = 0; gx < R; ++gx)
		{
			const double px_km = f.min_x_km + (static_cast<double>(gx) * inv_r_m1) * span_x;
			double curv = 0.0;
			const double base_bh = f.sample_base_bump_xy(px_km, py_km, curv);
			double bh = base_bh;

			// Seed initial macro ridge detail in world space so erosion has real spurs to carve
			const double above = bh - f.sea_level;
			if (above > 0.001)
			{
				const double lm = std::clamp((above - 0.001) / 0.03, 0.0, 1.0);
				const double lsm = lm * lm * (3.0 - 2.0 * lm);
				const double hm = std::clamp(above / 0.20, 0.0, 1.0);
				const double wx = f.center.x + px_km * f.tangent_x.x + py_km * f.tangent_y.x;
				const double wy = f.center.y + px_km * f.tangent_x.y + py_km * f.tangent_y.y;
				const double wz = f.center.z + px_km * f.tangent_x.z + py_km * f.tangent_y.z;
				const double r1 = 1.0 - std::abs(ErodedRegionField::vnoise3d(wx * 0.16, wy * 0.16, wz * 0.16, f.planet_seed ^ 0x112233u));
				const double r2 = 1.0 - std::abs(ErodedRegionField::vnoise3d(wx * 0.34, wy * 0.34, wz * 0.34, f.planet_seed ^ 0x445566u));
				const double ridge_bump = ((r1 * r1 - 0.42) * 0.022 + (r2 * r2 - 0.40) * 0.011) * lsm * (0.45 + 1.35 * hm);
				bh = std::max(f.sea_level + 0.0005, bh + ridge_bump);
			}

			const int idx = gy * R + gx;
			h0[idx] = static_cast<float>(base_bh);
			h[idx] = static_cast<float>(bh);
			if (bh > f.sea_level + 0.001)
			{
				is_land[idx] = 1;
				++local_land;
			}
		}
	}
	land_cells_atomic.fetch_add(local_land, std::memory_order_relaxed);
	});
	const int land_cells = land_cells_atomic.load(std::memory_order_relaxed);

	if (land_cells > 32)
	{
		// --- Pass 0: Light 3x3 smoothing on land to erase faint C0 creases from the 32-subdiv base triangles ---
		{
			std::vector<float> hs = h;
			for (int gy = 1; gy < R - 1; ++gy)
			{
				for (int gx = 1; gx < R - 1; ++gx)
				{
					const int idx = gy * R + gx;
					if (!is_land[idx]) continue;
					float sum = 4.0f * h[idx]
						+ h[idx - 1] + h[idx + 1] + h[idx - R] + h[idx + R];
					hs[idx] = std::max(static_cast<float>(f.sea_level) + 0.0005f, sum * 0.125f);
				}
			}
			h.swap(hs);
		}

		// --- Pass 1: Priority-Flood + Stream-Power dendritic gully carving ---
		struct Node { float elev; int idx; bool operator>(const Node& o) const { return elev > o.elev; } };
		std::vector<Node> pq_storage;
		pq_storage.reserve(N);
		std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq(
			std::greater<Node>{}, std::move(pq_storage));
		std::vector<uint8_t> vis(N, 0);
		std::vector<int> parent(N, -1);
		std::vector<int> order;
		order.reserve(N);

		for (int gy = 0; gy < R; ++gy)
		{
			for (int gx = 0; gx < R; ++gx)
			{
				const int idx = gy * R + gx;
				const bool is_border = (gx == 0 || gy == 0 || gx == R - 1 || gy == R - 1);
				if (!is_land[idx] || is_border)
				{
					vis[idx] = 1;
					pq.push({ h[idx], idx });
				}
			}
		}

		constexpr int dx8[8] = { 1, -1, 0, 0, 1, -1, 1, -1 };
		constexpr int dy8[8] = { 0, 0, 1, -1, 1, 1, -1, -1 };
		while (!pq.empty())
		{
			const Node cur = pq.top();
			pq.pop();
			order.push_back(cur.idx);
			const int cx = cur.idx % R;
			const int cy = cur.idx / R;
			for (int d = 0; d < 8; ++d)
			{
				const int nx = cx + dx8[d];
				const int ny = cy + dy8[d];
				if (nx < 0 || nx >= R || ny < 0 || ny >= R) continue;
				const int nidx = ny * R + nx;
				if (vis[nidx]) continue;
				vis[nidx] = 1;
				parent[nidx] = cur.idx;
				const float ne = std::max(h[nidx], cur.elev + 1e-6f);
				pq.push({ ne, nidx });
			}
		}

		// Accumulate flow uphill -> downhill
		for (int i = static_cast<int>(order.size()) - 1; i >= 0; --i)
		{
			const int idx = order[i];
			if (!is_land[idx]) continue;
			flow_acc[idx] += 1.0f;
			const int p = parent[idx];
			if (p >= 0) flow_acc[p] += flow_acc[idx];
		}

		// Apply smooth stream-power gully incision & gentle floodplain sediment build-up
		float max_log_flow = 1.0f;
		for (int idx = 0; idx < N; ++idx)
		{
			const float lf = std::log1p(flow_acc[idx]);
			flow_acc[idx] = lf;
			if (lf > max_log_flow) max_log_flow = lf;
		}
		const float inv_max_lf = 1.0f / max_log_flow;
		for (int idx = 0; idx < N; ++idx)
		{
			const float nf = flow_acc[idx] * inv_max_lf;
			flow_acc[idx] = nf;
			if (!is_land[idx]) continue;

			const float above = std::max(0.0f, h[idx] - static_cast<float>(f.sea_level));
			const float lm = std::clamp(above / 0.025f, 0.0f, 1.0f);
			// Estimate local slope magnitude
			const int gx = idx % R;
			const int gy = idx / R;
			const float hx0 = h[gy * R + std::max(0, gx - 1)];
			const float hx1 = h[gy * R + std::min(R - 1, gx + 1)];
			const float hy0 = h[std::max(0, gy - 1) * R + gx];
			const float hy1 = h[std::min(R - 1, gy + 1) * R + gx];
			const float slp = std::sqrt((hx1 - hx0) * (hx1 - hx0) + (hy1 - hy0) * (hy1 - hy0)) * 0.5f;

			// Steep flow paths incise crisp dendritic gullies; flat high-flow valleys deposit rich alluvium
			const float incise = nf * nf * std::clamp(slp * 55.0f, 0.05f, 1.6f) * 0.020f * lm;
			h[idx] = std::max(static_cast<float>(f.sea_level) + 0.0005f, h[idx] - incise);
			const float flat_factor = std::clamp(1.0f - slp * 75.0f, 0.0f, 1.0f);
			dep[idx] = std::clamp(nf * flat_factor * 1.15f, 0.0f, 1.0f);
		}

		// --- Pass 2: Fast Particle Hydraulic Erosion (45,000 droplets) ---
		// Creates authentic alluvial fans, softened saddles, and braided mountain rills.
		std::uint32_t rng = static_cast<std::uint32_t>((f.planet_seed ^ (f.planet_seed >> 32)) ^
			static_cast<std::uint64_t>(region.triangle_id * 2654435761u + 17u));
		if (rng == 0) rng = 0x9E3779B9u;

		constexpr int kDroplets = 45000;
		constexpr int kMaxSteps = 44;
		constexpr float kInertia = 0.08f;
		constexpr float kCapacityFactor = 4.2f;
		constexpr float kMinCapacity = 0.00008f;
		constexpr float kErodeSpeed = 0.28f;
		constexpr float kDepositSpeed = 0.30f;
		constexpr float kEvapSpeed = 0.025f;
		constexpr float kGravity = 4.0f;

		auto sample_hg = [&](float px, float py, float& out_h, float& out_gx, float& out_gy) {
			const int ix = std::clamp(static_cast<int>(px), 0, R - 2);
			const int iy = std::clamp(static_cast<int>(py), 0, R - 2);
			const float u = px - ix;
			const float v = py - iy;
			const float h00 = h[iy * R + ix];
			const float h10 = h[iy * R + ix + 1];
			const float h01 = h[(iy + 1) * R + ix];
			const float h11 = h[(iy + 1) * R + ix + 1];
			out_gx = (h10 - h00) * (1.0f - v) + (h11 - h01) * v;
			out_gy = (h01 - h00) * (1.0f - u) + (h11 - h10) * u;
			out_h = h00 * (1.0f - u) * (1.0f - v) + h10 * u * (1.0f - v) + h01 * (1.0f - u) * v + h11 * u * v;
		};

		for (int d = 0; d < kDroplets; ++d)
		{
			float px = 1.0f + (ErodedRegionField::xorshift32(rng) * (1.0f / 4294967296.0f)) * static_cast<float>(R - 3);
			float py = 1.0f + (ErodedRegionField::xorshift32(rng) * (1.0f / 4294967296.0f)) * static_cast<float>(R - 3);
			if (!is_land[static_cast<int>(py) * R + static_cast<int>(px)]) continue;

			float dir_x = 0.0f, dir_y = 0.0f;
			float speed = 1.0f;
			float water = 1.0f;
			float sed = 0.0f;

			for (int step = 0; step < kMaxSteps; ++step)
			{
				const int ox = static_cast<int>(px);
				const int oy = static_cast<int>(py);
				const float fu = px - ox;
				const float fv = py - oy;
				float cur_h = 0.0f, gx = 0.0f, gy = 0.0f;
				sample_hg(px, py, cur_h, gx, gy);

				dir_x = dir_x * kInertia - gx * (1.0f - kInertia);
				dir_y = dir_y * kInertia - gy * (1.0f - kInertia);
				const float dlen = std::sqrt(dir_x * dir_x + dir_y * dir_y);
				if (dlen < 1e-6f) break;
				dir_x /= dlen;
				dir_y /= dlen;

				px += dir_x;
				py += dir_y;
				if (px < 1.0f || px >= R - 2 || py < 1.0f || py >= R - 2) break;

				const int nix = static_cast<int>(px);
				const int niy = static_cast<int>(py);
				if (!is_land[niy * R + nix]) break;

				float new_h = 0.0f, ngx = 0.0f, ngy = 0.0f;
				sample_hg(px, py, new_h, ngx, ngy);
				const float dh = new_h - cur_h;

				const float cap = std::max(-dh * speed * water * kCapacityFactor, kMinCapacity);
				if (sed > cap || dh > 0.0f)
				{
					const float amount = (dh > 0.0f) ? std::min(dh, sed) : (sed - cap) * kDepositSpeed;
					sed -= amount;
					// Bilinear deposit onto old cell
					const int i00 = oy * R + ox;
					h[i00]         += amount * (1.0f - fu) * (1.0f - fv);
					h[i00 + 1]     += amount * fu * (1.0f - fv);
					h[i00 + R]     += amount * (1.0f - fu) * fv;
					h[i00 + R + 1] += amount * fu * fv;
					dep[i00] = std::min(1.0f, dep[i00] + amount * 140.0f);
				}
				else
				{
					const float amount = std::min((cap - sed) * kErodeSpeed, std::max(0.0f, -dh));
					// Soft 2x2 erosion with clamping above sea level
					const float floor_h = static_cast<float>(f.sea_level) + 0.0005f;
					const int i00 = oy * R + ox;
					const float w[4] = {
						(1.0f - fu) * (1.0f - fv),
						fu * (1.0f - fv),
						(1.0f - fu) * fv,
						fu * fv
					};
					const int idx4[4] = { i00, i00 + 1, i00 + R, i00 + R + 1 };
					for (int k = 0; k < 4; ++k)
					{
						const float take = std::min(amount * w[k], std::max(0.0f, h[idx4[k]] - floor_h));
						h[idx4[k]] -= take;
						sed += take;
					}
					dep[i00] = std::max(0.0f, dep[i00] - amount * 85.0f);
				}

				speed = std::sqrt(std::max(0.01f, speed * speed + (-dh) * kGravity));
				water *= (1.0f - kEvapSpeed);
				if (water < 0.04f) break;
			}
		}

		// --- Pass 3: Thermal / Talus Erosion (4 passes for crisp scree aprons) ---
		const float talus_bump = static_cast<float>((cell_km * 1000.0 * 0.72) / std::max(100.0, height_range_m));
		std::vector<float> h_tmp(N, 0.0f);
		for (int iter = 0; iter < 4; ++iter)
		{
			h_tmp = h;
			for (int gy = 1; gy < R - 1; ++gy)
			{
				for (int gx = 1; gx < R - 1; ++gx)
				{
					const int idx = gy * R + gx;
					if (!is_land[idx]) continue;
					const float ch = h[idx];
					float max_diff = 0.0f;
					int low_nb = -1;
					const int nbs[4] = { idx - 1, idx + 1, idx - R, idx + R };
					for (int k = 0; k < 4; ++k)
					{
						const float diff = ch - h[nbs[k]];
						if (diff > max_diff)
						{
							max_diff = diff;
							low_nb = nbs[k];
						}
					}
					if (low_nb >= 0 && max_diff > talus_bump)
					{
						const float move = 0.35f * (max_diff - talus_bump);
						h_tmp[idx] -= move;
						h_tmp[low_nb] += move;
						dep[low_nb] = std::min(1.0f, dep[low_nb] + move * 45.0f);
					}
				}
			}
			h.swap(h_tmp);
		}
	}

	// Store final delta relative to unmodified base height_samples
	f.eroded_delta.resize(N, 0.0f);
	f.deposition.swap(dep);
	f.flow.swap(flow_acc);
	for (int idx = 0; idx < N; ++idx)
	{
		f.eroded_delta[idx] = is_land[idx] ? (h[idx] - h0[idx]) : 0.0f;
	}

	// Index rivers for fast O(1) riverbed carving at 10m resolution
	f.index_rivers(rivers);
	f.valid = true;
	return f;
}

} // namespace capitalist
