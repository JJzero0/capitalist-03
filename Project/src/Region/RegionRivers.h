#pragma once

#include "src/simulation/SimulationTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <vector>

namespace capitalist
{
struct RegionRiverPortal
{
	int edge_index = 0;       // 0=AB, 1=BC, 2=CA in region's vertex order
	double t = 0.5;           // 0..1 along edge (a->b, b->c, c->a)
	bool is_incoming = false; // true = river enters region here; false = exits here
	uint32_t flow = 1;        // upstream global triangle count
	int tier = 1;             // 1=Creek, 2=River, 3=Major River
};

struct RegionRiverPolyline
{
	std::vector<planet::Vec3> points; // Godot Y-up meters (matches RegionTerrainMesh)
	int tier = 1;
	double width_m = 80.0;
};

// Pure-heightmap regional river generator with neighbor EdgePortal awareness.
// - Seeds priority-flood from all ocean samples AND outgoing EdgePortals (guarantees exact border exits).
// - Injects upstream flow at incoming EdgePortals (guarantees rivers enter at exact border notches).
// - Generates local tributary creeks on high terrain that merge naturally into the main stem.
// - Applies gentle deterministic meandering on flat land (steep = straight, flat = S-curves), tapered to 0 at portals.
inline std::vector<RegionRiverPolyline> build_region_rivers(
	const RegionData& region,
	double height_range_m,
	const std::vector<RegionRiverPortal>& portals)
{
	std::vector<RegionRiverPolyline> result;
	const int n = region.sample_subdivisions;
	if (!region.planet || n < 2 || n > 256) return result;

	const std::size_t expected_samples = static_cast<std::size_t>((n + 1) * (n + 2) / 2);
	if (region.height_samples.size() != expected_samples) return result;

	const auto dot = [](planet::Vec3 a, planet::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const auto sub = [](planet::Vec3 a, planet::Vec3 b) { return planet::Vec3{ a.x - b.x, a.y - b.y, a.z - b.z }; };
	const auto local = [&](planet::Vec3 p) {
		const auto d = sub(p, region.center);
		return planet::Vec3{ dot(d, region.tangent_x), dot(d, region.normal), dot(d, region.tangent_y) };
	};
	const planet::Vec3 corners[3] = {
		local(region.planet_a),
		local(region.planet_b),
		local(region.planet_c)
	};

	const double sea_level = (region.planet->config.surface_sea_level > 0.0)
		? region.planet->config.surface_sea_level
		: capitalist::SEA_LEVEL_BUMP;

	// Exact sample index matching RegionTerrain.h
	const auto sample_index = [n](int i, int j) { return i * (n + 1) - i * (i - 1) / 2 + j; };
	const int total = static_cast<int>(expected_samples);

	// Reverse lookup (i, j) from linear index
	std::vector<int> idx_i(total, 0), idx_j(total, 0);
	std::vector<double> raw_h(total, 0.0);
	std::vector<uint8_t> is_land(total, 0);
	std::vector<uint8_t> is_portal_out(total, 0);
	std::vector<uint8_t> is_portal_in(total, 0);

	int land_count = 0;
	for (int i = 0; i <= n; ++i)
	{
		for (int j = 0; j <= n - i; ++j)
		{
			const int idx = sample_index(i, j);
			idx_i[idx] = i;
			idx_j[idx] = j;
			const double h = region.height_samples[idx].bump_height;
			raw_h[idx] = h;
			const uint8_t land = (h >= sea_level) ? 1u : 0u;
			is_land[idx] = land;
			land_count += land;
		}
	}
	if (land_count < 4) return result; // pure ocean region has no rivers

	// Helper: map edge_index (0=AB, 1=BC, 2=CA) and t in [0..1] to closest sample index on that edge
	// In RegionTerrain.h: ba = 1 - i/n - j/n, bb = i/n, bc = j/n
	auto portal_to_sample = [n, &sample_index](int edge_index, double t) -> int {
		const int step = std::clamp(static_cast<int>(std::lround(t * n)), 1, n - 1);
		if (edge_index == 0)      return sample_index(step, 0);       // A -> B (i=step, j=0)
		else if (edge_index == 1) return sample_index(n - step, step); // B -> C (i=n-step, j=step)
		else                      return sample_index(0, n - step);    // C -> A (i=0, j=n-step)
	};

	// Helper: convert sample index to Godot Y-up meters (matches RegionTerrain.h exactly!)
	auto sample_to_pos = [&](int idx, double y_lift_m) -> planet::Vec3 {
		const double bb = static_cast<double>(idx_i[idx]) / static_cast<double>(n);
		const double bc = static_cast<double>(idx_j[idx]) / static_cast<double>(n);
		const double ba = 1.0 - bb - bc;
		const double px = ba * corners[0].x + bb * corners[1].x + bc * corners[2].x;
		const double py = ba * corners[0].z + bb * corners[1].z + bc * corners[2].z;
		const double curvature = ba * corners[0].y + bb * corners[1].y + bc * corners[2].y;
		const double elev = (raw_h[idx] - sea_level) * height_range_m;
		return { px * 1000.0, curvature * 1000.0 + elev + y_lift_m, -py * 1000.0 };
	};

	// 1. Seed Priority-Flood from ocean samples AND outgoing portals (and lowest border fallback if no portals/ocean)
	struct FloodNode
	{
		double elev = 0.0;
		int idx = 0;
		bool operator>(const FloodNode& o) const { return elev > o.elev; }
	};
	std::vector<FloodNode> pq_storage;
	pq_storage.reserve(total);
	std::priority_queue<FloodNode, std::vector<FloodNode>, std::greater<FloodNode>> pq(
		std::greater<FloodNode>{}, std::move(pq_storage));
	std::vector<uint8_t> visited(total, 0);
	std::vector<double> flood_elev(total, 0.0);
	std::vector<int> parent(total, -1);
	std::vector<int> order;
	order.reserve(total);

	int seeds = 0;
	for (const auto& p : portals)
	{
		if (p.edge_index < 0 || p.edge_index > 2) continue;
		const int sidx = portal_to_sample(p.edge_index, p.t);
		if (!p.is_incoming)
		{
			is_portal_out[sidx] = 1;
			if (!visited[sidx])
			{
				visited[sidx] = 1;
				flood_elev[sidx] = raw_h[sidx] - 0.5; // strong drain sink so upstream portals connect cleanly
				pq.push({ flood_elev[sidx], sidx });
				++seeds;
			}
		}
		else
		{
			is_portal_in[sidx] = 1;
		}
	}

	for (int idx = 0; idx < total; ++idx)
	{
		if (!is_land[idx] && !visited[idx])
		{
			visited[idx] = 1;
			flood_elev[idx] = raw_h[idx] - 0.25;
			pq.push({ flood_elev[idx], idx });
			++seeds;
		}
	}

	// Fallback if landlocked with no portals (e.g. standalone test): drain toward lowest boundary point
	if (seeds == 0)
	{
		int lowest_idx = 0;
		double lowest_h = 1e9;
		for (int idx = 0; idx < total; ++idx)
		{
			const int i = idx_i[idx], j = idx_j[idx];
			if (i == 0 || j == 0 || i + j == n)
			{
				if (raw_h[idx] < lowest_h) { lowest_h = raw_h[idx]; lowest_idx = idx; }
			}
		}
		visited[lowest_idx] = 1;
		flood_elev[lowest_idx] = lowest_h - 0.25;
		pq.push({ flood_elev[lowest_idx], lowest_idx });
	}

	// 6-neighbor offsets in triangular grid
	constexpr int di[6] = { 1, -1, 0, 0, 1, -1 };
	constexpr int dj[6] = { 0, 0, 1, -1, -1, 1 };

	while (!pq.empty())
	{
		const FloodNode cur = pq.top();
		pq.pop();
		order.push_back(cur.idx);

		const int ci = idx_i[cur.idx];
		const int cj = idx_j[cur.idx];
		for (int d = 0; d < 6; ++d)
		{
			const int ni = ci + di[d];
			const int nj = cj + dj[d];
			if (ni < 0 || nj < 0 || ni + nj > n) continue;
			const int nidx = sample_index(ni, nj);
			if (visited[nidx]) continue;
			visited[nidx] = 1;
			parent[nidx] = cur.idx;
			const double ne = std::max(raw_h[nidx], cur.elev + 1e-6);
			flood_elev[nidx] = ne;
			pq.push({ ne, nidx });
		}
	}

	// 2. Accumulate flow (local rainfall + injected upstream flow from incoming EdgePortals)
	std::vector<double> flow(total, 0.0);
	for (const auto& p : portals)
	{
		if (p.is_incoming && p.edge_index >= 0 && p.edge_index <= 2)
		{
			const int sidx = portal_to_sample(p.edge_index, p.t);
			flow[sidx] += std::max(1.0, static_cast<double>(p.flow)) * static_cast<double>(total) * 0.22;
		}
	}

	for (int k = static_cast<int>(order.size()) - 1; k >= 0; --k)
	{
		const int idx = order[k];
		if (!is_land[idx] && !is_portal_out[idx] && !is_portal_in[idx]) continue;
		flow[idx] += 1.0;
		const int p = parent[idx];
		if (p >= 0) flow[p] += flow[idx];
	}

	// 3. Determine visual river tiers inside this region
	const double thresh_creek = std::max(18.0, static_cast<double>(land_count) * 0.012);
	const double thresh_river = std::max(60.0, static_cast<double>(land_count) * 0.055);
	const double thresh_major = std::max(180.0, static_cast<double>(land_count) * 0.20);

	auto classify_tier = [&](double f) -> int {
		if (f >= thresh_major) return 3;
		if (f >= thresh_river) return 2;
		if (f >= thresh_creek) return 1;
		return 0;
	};

	auto tier_width_m = [](int tier) -> double {
		if (tier >= 3) return 750.0;
		if (tier == 2) return 380.0;
		return 160.0;
	};

	// Deterministic edge-segment emission: emit one polyline per unbroken channel reach of matching tier
	// (avoids drawing duplicate overlapping lines on shared trunks!).
	std::vector<uint8_t> has_upstream(total, 0);
	for (int idx = 0; idx < total; ++idx)
	{
		if (classify_tier(flow[idx]) > 0 && parent[idx] >= 0)
		{
			has_upstream[parent[idx]] = 1;
		}
	}

	// Helper: smooth Catmull-Rom spline subdivision + organic multi-harmonic meandering.
	// Strictly tapered to 0 displacement at both endpoints so neighbor EdgePortals & mouths stay pinned!
	auto meander_polyline = [&](std::vector<planet::Vec3>& pts, int seed_id, int tier, double avg_slope) {
		const int m = static_cast<int>(pts.size());
		if (m < 2) return;

		// 1. Subdivide even short 2-point stubs via Catmull-Rom / linear spacing (~300m target step)
		//    so rivers weave gracefully instead of drawing straight diagonal sticks!
		auto catmull = [](const planet::Vec3& p0, const planet::Vec3& p1,
		                  const planet::Vec3& p2, const planet::Vec3& p3, double t) -> planet::Vec3 {
			const double t2 = t * t;
			const double t3 = t2 * t;
			auto interp = [&](double a, double b, double c, double d) {
				return 0.5 * ((2.0 * b) + (-a + c) * t +
				              (2.0 * a - 5.0 * b + 4.0 * c - d) * t2 +
				              (-a + 3.0 * b - 3.0 * c + d) * t3);
			};
			return {
				interp(p0.x, p1.x, p2.x, p3.x),
				interp(p0.y, p1.y, p2.y, p3.y),
				interp(p0.z, p1.z, p2.z, p3.z)
			};
		};

		std::vector<planet::Vec3> dense;
		dense.reserve(static_cast<std::size_t>(m) * 10);
		for (int i = 0; i < m - 1; ++i)
		{
			const planet::Vec3& p0 = pts[std::max(0, i - 1)];
			const planet::Vec3& p1 = pts[i];
			const planet::Vec3& p2 = pts[i + 1];
			const planet::Vec3& p3 = pts[std::min(m - 1, i + 2)];
			const double seg_dx = p2.x - p1.x;
			const double seg_dz = p2.z - p1.z;
			const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dz * seg_dz);
			const int steps = std::clamp(static_cast<int>(std::ceil(seg_len / 320.0)), 3, 24);
			for (int s = 0; s < steps; ++s)
			{
				const double t = static_cast<double>(s) / static_cast<double>(steps);
				dense.push_back(catmull(p0, p1, p2, p3, t));
			}
		}
		dense.push_back(pts.back());

		const int dm = static_cast<int>(dense.size());
		if (dm < 4)
		{
			pts.swap(dense);
			return;
		}

		// Compute cumulative arc length in metres for physically scaled natural S-curves
		std::vector<double> arc(dm, 0.0);
		for (int i = 1; i < dm; ++i)
		{
			const double dx = dense[i].x - dense[i - 1].x;
			const double dz = dense[i].z - dense[i - 1].z;
			arc[i] = arc[i - 1] + std::sqrt(dx * dx + dz * dz);
		}
		const double total_len = std::max(1.0, arc.back());

		// Steep mountain gorges weave gently; flat coastal plains form broad irregular S-bends!
		const double flatness = std::clamp(1.0 - avg_slope / 0.036, 0.42, 1.0);
		const double base_amp = (tier >= 3 ? 1650.0 : (tier == 2 ? 1200.0 : 780.0)) * flatness;
		// Cap meander amplitude relative to reach length so short creeks stay graceful instead of looping
		const double amp_m = std::min(base_amp, total_len * 0.19);
		const double p1 = static_cast<double>((seed_id * 2654435761u) & 0xFFFFu) / 65535.0 * 6.2831853;
		const double p2 = static_cast<double>((seed_id * 2246822519u + 7919u) & 0xFFFFu) / 65535.0 * 6.2831853;
		const double p3 = static_cast<double>((seed_id * 3266489917u + 31337u) & 0xFFFFu) / 65535.0 * 6.2831853;
		const double p4 = static_cast<double>((seed_id * 668265263u + 104729u) & 0xFFFFu) / 65535.0 * 6.2831853;
		// Incommensurate wavelengths prevent repetitive sine look or obvious straight diagonals
		const double wl1 = (tier >= 3) ? 6800.0 : ((tier == 2) ? 4300.0 : 2700.0);
		constexpr double kTwoPi = 6.28318530717958647692;
		const double k1 = kTwoPi / wl1;
		const double k2 = kTwoPi / (wl1 * 0.51);
		const double k3 = kTwoPi / (wl1 * 0.27);
		const double k4 = kTwoPi / (wl1 * 0.14);
		const double inv_total_len = 1.0 / total_len;
		const double inv_5200 = 1.0 / 5200.0;
		const double inv_2400 = 1.0 / 2400.0;

		// Quick deterministic smooth 1D noise for non-repeating organic river wobble
		auto hash1 = [&](int k) -> double {
			std::uint32_t h = static_cast<std::uint32_t>(k * 374761393u + seed_id * 668265263u);
			h = (h ^ (h >> 13)) * 1274126177u;
			h ^= (h >> 16);
			return static_cast<double>(h & 0xFFFFu) * (1.0 / 32767.5) - 1.0;
		};
		auto noise1 = [&](double x) -> double {
			const double fl = std::floor(x);
			const int ix = static_cast<int>(fl);
			const double f = x - fl;
			const double u = f * f * (3.0 - 2.0 * f);
			return hash1(ix) * (1.0 - u) + hash1(ix + 1) * u;
		};

		std::vector<planet::Vec3> displaced = dense;
		for (int i = 1; i < dm - 1; ++i)
		{
			const double t = arc[i] * inv_total_len;
			const double st = std::max(0.0, std::sin(t * 3.14159265358979323846));
			const double taper = std::pow(st, 0.62);
			const double dx = dense[i + 1].x - dense[i - 1].x;
			const double dz = dense[i + 1].z - dense[i - 1].z;
			const double len = std::sqrt(dx * dx + dz * dz);
			if (len < 1e-3) continue;
			const double inv_len = 1.0 / len;
			const double nx = -dz * inv_len;
			const double nz = dx * inv_len;

			const double s = arc[i];
			const double sw = s + noise1(s * inv_5200) * 1450.0;
			const double wave =
				0.42 * std::sin(sw * k1 + p1) +
				0.26 * std::sin(sw * k2 + p2) +
				0.18 * std::sin(sw * k3 + p3) +
				0.09 * std::sin(sw * k4 + p4) +
				0.34 * noise1(s * inv_2400 + p1 * 0.5);
			const double offset = wave * amp_m * taper;
			displaced[i].x += nx * offset;
			displaced[i].z += nz * offset;
		}
		pts.swap(displaced);
	};

	std::vector<uint8_t> edge_emitted(total, 0);
	for (int start = 0; start < total; ++start)
	{
		const int start_tier = classify_tier(flow[start]);
		if (start_tier == 0 || edge_emitted[start]) continue;
		// Start at headwaters or incoming portals first
		if (has_upstream[start] && !is_portal_in[start]) continue;

		int cur = start;
		while (cur >= 0 && !edge_emitted[cur])
		{
			const int seg_tier = classify_tier(flow[cur]);
			if (seg_tier == 0) break;

			RegionRiverPolyline poly;
			poly.tier = seg_tier;
			poly.width_m = tier_width_m(seg_tier);
			const double y_lift = (seg_tier >= 3) ? 45.0 : ((seg_tier == 2) ? 35.0 : 25.0);
			poly.points.push_back(sample_to_pos(cur, y_lift));

			double slope_sum = 0.0;
			int slope_cnt = 0;
			int nxt = cur;
			while (nxt >= 0 && !edge_emitted[nxt] && classify_tier(flow[nxt]) == seg_tier)
			{
				const int p = parent[nxt];
				edge_emitted[nxt] = 1;
				if (p < 0) break;
				slope_sum += std::abs(raw_h[nxt] - raw_h[p]);
				++slope_cnt;
				if (!is_land[p] && !is_portal_out[p])
				{
					// Clip river mouth cleanly right onto the exact h == sea_level shoreline (no ocean stub!)
					const double h0 = raw_h[nxt];
					const double h1 = raw_h[p];
					const double frac = std::clamp((h0 - sea_level) / std::max(1e-9, h0 - h1), 0.0, 1.0);
					const planet::Vec3 a = sample_to_pos(nxt, y_lift);
					const planet::Vec3 b = sample_to_pos(p, y_lift);
					poly.points.push_back({
						a.x + (b.x - a.x) * frac,
						a.y + (b.y - a.y) * frac,
						a.z + (b.z - a.z) * frac
					});
					nxt = p;
					break;
				}
				poly.points.push_back(sample_to_pos(p, y_lift));
				nxt = p;
			}

			if (poly.points.size() >= 2)
			{
				const double avg_slope = (slope_cnt > 0) ? (slope_sum / slope_cnt) : 0.0;
				meander_polyline(poly.points, start, seg_tier, avg_slope);
				result.push_back(std::move(poly));
			}
			cur = (nxt >= 0 && !edge_emitted[nxt] && (is_land[nxt] || is_portal_out[nxt])) ? nxt : -1;
		}
	}

	return result;
}
} // namespace capitalist
