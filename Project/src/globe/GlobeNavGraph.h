#pragma once

#include "src/simulation/SimulationTypes.h"
#include "src/core/ParallelFor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

namespace capitalist::planet::nav
{
constexpr uint32_t kCacheMagic = 0x56414E47u; // "GNAV"
constexpr uint32_t kCacheVersion = 2u; // v2: adds global priority-flood rivers & canonical edge valley notches
constexpr int kBakeSubdiv = 16; // 153 barycentric samples (~6.2 km spacing on ~100 km L2 edge)
constexpr int kEdgeSamples = 32; // ~3.1 km edge sampling for narrow straits
constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = kPi * 2.0;

enum RouteMode : int
{
	ROUTE_AIR = 0,
	ROUTE_WATER_MAX = 1,
	ROUTE_LAND_MAX = 2
};

enum TravelMode : uint8_t
{
	TRAVEL_WATER = 0,
	TRAVEL_LAND = 1
};

// Depth tier derived honestly from 8-bit equirectangular heightmap:
//   0 = none / not water-connected
//   1 = Shallow / Coastal (adjacent to land or barely below sea_level)
//   2 = Shelf / Medium (continental shelf)
//   3 = Deep / Open Ocean
inline const char* depth_tier_name(uint8_t tier)
{
	switch (tier)
	{
		case 1: return "Shallow";
		case 2: return "Shelf";
		case 3: return "Deep";
		default: return "N/A";
	}
}

// Edge ordering on triangle (a, b, c):
//   edge 0 = (a, b), edge 1 = (b, c), edge 2 = (c, a)
// Edge pair index for unordered distinct edges (e1, e2):
//   (0, 1) -> 0, (1, 2) -> 1, (0, 2) -> 2
inline int edge_pair_index(int e1, int e2)
{
	if (e1 > e2) std::swap(e1, e2);
	if (e1 == 0 && e2 == 1) return 0;
	if (e1 == 1 && e2 == 2) return 1;
	return 2; // (0, 2)
}

#pragma pack(push, 1)
struct NavTriangle
{
	int32_t neighbors[3] = { -1, -1, -1 };
	uint8_t neighbor_edge[3] = { 0, 0, 0 };
	// bits 0..2: edge has_water; bits 3..5: edge has_land
	uint8_t edge_flags = 0;
	// bits 0..2: internal water connectivity for edge pairs (0,1), (1,2), (2,0)
	uint8_t water_conn_bits = 0;
	// bits 0..2: internal land connectivity for edge pairs (0,1), (1,2), (2,0)
	uint8_t land_conn_bits = 0;
	// widest-path depth tier (0..3) per water edge pair (0,1), (1,2), (2,0)
	uint8_t water_depth_tier[3] = { 0, 0, 0 };
	// 0 = flat (1.0x), 255 = rugged mountains (2.5x)
	uint8_t terrain_index = 0;
	// 0 = pure water, 255 = pure land
	uint8_t land_fraction = 0;
	// v2 river skeleton fields (baked purely from heightmap via priority-flood)
	float mean_elev = 0.0f;
	// Canonical lowest valley notch position (0..255 -> 0..1) along each edge, oriented min(v0,v1) -> max(v0,v1)
	uint8_t edge_notch_t[3] = { 128, 128, 128 };
	// Downhill neighbor triangle (-1 for ocean / sink)
	int32_t flow_parent = -1;
	// Upstream land triangle count draining through this triangle
	uint32_t flow_accum = 0;
	// 0 = none, 1 = Creek, 2 = River, 3 = Major River
	uint8_t river_tier = 0;

	bool edge_has_water(int e) const { return (edge_flags & (1u << e)) != 0; }
	bool edge_has_land(int e) const { return (edge_flags & (1u << (e + 3))) != 0; }
	bool water_connects(int e1, int e2) const
	{
		if (e1 == e2) return edge_has_water(e1);
		return (water_conn_bits & (1u << edge_pair_index(e1, e2))) != 0;
	}
	bool land_connects(int e1, int e2) const
	{
		if (e1 == e2) return edge_has_land(e1);
		return (land_conn_bits & (1u << edge_pair_index(e1, e2))) != 0;
	}
	uint8_t pair_depth_tier(int e1, int e2) const
	{
		if (e1 == e2) return edge_has_water(e1) ? 1 : 0;
		return water_depth_tier[edge_pair_index(e1, e2)];
	}
	double land_cost_multiplier() const
	{
		return 1.0 + (static_cast<double>(terrain_index) / 255.0) * 1.5;
	}
};
#pragma pack(pop)

struct RiverPortal
{
	int edge_index = 0;     // 0=AB, 1=BC, 2=CA in triangle's own vertex order
	double t = 0.5;         // 0..1 along edge (a->b, b->c, c->a)
	bool is_incoming = false;
	uint32_t flow = 0;      // upstream triangle count
	uint8_t tier = 0;       // 1=Creek, 2=River, 3=Major River
};

struct RiverSegment
{
	Vec3 dir_a;
	Vec3 dir_b;
	uint8_t tier = 1;
};

struct RouteResult
{
	std::vector<int32_t> triangle_ids;
	double total_km = 0.0;
	double water_km = 0.0;
	double land_km = 0.0;
	double total_cost = 0.0;
	int switches = 0;
	uint8_t min_depth_tier = 0; // 0 = no water used, 1 = Shallow, 2 = Shelf, 3 = Deep
	bool valid = false;
};

struct NavGraph
{
	std::string body_name;
	double radius_km = 6371.0;
	double sea_level = 0.5604;
	int triangle_count = 0;
	std::vector<NavTriangle> triangles;
	std::vector<Vec3> unit_centers; // normalized center directions on unit sphere

	// In-memory vertex-to-triangle adjacency for 12-neighbor (edge + corner) routing.
	// Built automatically from IcoSphereGrid on bake/load (no .gnav format change needed).
	std::vector<std::array<int32_t, 3>> tri_verts;
	std::vector<int32_t> vert_offset;
	std::vector<int32_t> vert_tris;
	// Precomputed great-circle distances (km) to the 3 shared-edge neighbors per triangle
	std::vector<double> edge_dist_km;

	// Lazily precomputed corner-only vertex-ring transitions for ultra-fast A* queries
	struct CornerLink
	{
		int32_t nb = -1;
		double dist_km = 0.0;
		double lm_cw = 1.0;
		double lm_ccw = 1.0;
		uint8_t exit_cw = 0;
		uint8_t nb_e_cw = 0;
		uint8_t exit_ccw = 0;
		uint8_t nb_e_ccw = 0;
		uint8_t flags = 0; // bit0=water_cw, bit1=water_ccw, bit2=land_cw, bit3=land_ccw
	};
	mutable std::vector<int32_t> corner_offset;
	mutable std::vector<CornerLink> corner_links;
	mutable bool corner_cache_built = false;

	struct PQItem
	{
		double f = 0.0;
		int32_t state = 0;
	};

	// Reusable scratch buffers for zero-alloc repeated A* queries
	mutable std::vector<double> g_cost;
	mutable std::vector<int32_t> parent_state;
	mutable std::vector<uint32_t> seen_gen;
	mutable std::vector<uint32_t> closed_gen;
	mutable std::vector<double> tri_best_g;
	mutable std::vector<uint32_t> tri_seen_gen;
	mutable std::vector<uint32_t> tri_closed_gen;
	mutable std::vector<double> h_cache;
	mutable std::vector<uint32_t> h_gen;
	mutable std::vector<PQItem> pq_buf;
	mutable uint32_t current_gen = 0;

	bool is_valid_for(const std::string& name, int tri_count, double target_sea) const
	{
		return !triangles.empty() &&
			triangle_count == tri_count &&
			body_name == name &&
			std::abs(sea_level - target_sea) < 1e-5;
	}

	static Vec3 normalize_vec(const Vec3& v)
	{
		const double len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
		if (len <= 1e-12) return { 0.0, 1.0, 0.0 };
		return { v.x / len, v.y / len, v.z / len };
	}

	static double great_circle_km(const Vec3& a, const Vec3& b, double r_km)
	{
		const double dot = std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0);
		return std::acos(dot) * r_km;
	}

	static void sphere_uv(const Vec3& dir, double& u, double& v)
	{
		const double y = std::clamp(dir.y, -1.0, 1.0);
		const double lon = std::atan2(dir.x, dir.z);
		const double lat = std::asin(y);
		u = lon / kTau + 0.5;
		v = 0.5 - lat / kPi;
	}

	static uint64_t pack_edge_key(int v0, int v1)
	{
		const uint32_t lo = static_cast<uint32_t>(std::min(v0, v1));
		const uint32_t hi = static_cast<uint32_t>(std::max(v0, v1));
		return (static_cast<uint64_t>(lo) << 32) | static_cast<uint64_t>(hi);
	}

	bool save_to_file(const std::string& path) const
	{
		std::ofstream out(path, std::ios::binary);
		if (!out.is_open()) return false;

		const uint32_t magic = kCacheMagic;
		const uint32_t version = kCacheVersion;
		const uint32_t subdiv = static_cast<uint32_t>(kBakeSubdiv);
		const uint32_t count = static_cast<uint32_t>(triangles.size());
		const uint32_t name_len = static_cast<uint32_t>(body_name.size());

		out.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
		out.write(reinterpret_cast<const char*>(&version), sizeof(version));
		out.write(reinterpret_cast<const char*>(&subdiv), sizeof(subdiv));
		out.write(reinterpret_cast<const char*>(&count), sizeof(count));
		out.write(reinterpret_cast<const char*>(&sea_level), sizeof(sea_level));
		out.write(reinterpret_cast<const char*>(&radius_km), sizeof(radius_km));
		out.write(reinterpret_cast<const char*>(&name_len), sizeof(name_len));
		out.write(body_name.data(), name_len);
		out.write(reinterpret_cast<const char*>(triangles.data()),
			static_cast<std::streamsize>(triangles.size() * sizeof(NavTriangle)));
		return out.good();
	}

	bool load_from_file(const std::string& path,
						const IcoSphereGrid& grid,
						const std::string& expected_name,
						double expected_sea,
						double expected_radius)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in.is_open()) return false;

		uint32_t magic = 0, version = 0, subdiv = 0, count = 0, name_len = 0;
		double file_sea = 0.0, file_radius = 0.0;
		in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
		in.read(reinterpret_cast<char*>(&version), sizeof(version));
		in.read(reinterpret_cast<char*>(&subdiv), sizeof(subdiv));
		in.read(reinterpret_cast<char*>(&count), sizeof(count));
		in.read(reinterpret_cast<char*>(&file_sea), sizeof(file_sea));
		in.read(reinterpret_cast<char*>(&file_radius), sizeof(file_radius));
		in.read(reinterpret_cast<char*>(&name_len), sizeof(name_len));

		if (!in.good() || magic != kCacheMagic || version != kCacheVersion ||
			subdiv != static_cast<uint32_t>(kBakeSubdiv) ||
			count != static_cast<uint32_t>(grid.triangles.size()) ||
			name_len > 256 ||
			std::abs(file_sea - expected_sea) >= 1e-5)
		{
			return false;
		}

		std::string file_name(name_len, '\0');
		in.read(file_name.data(), name_len);
		if (!in.good() || file_name != expected_name) return false;

		triangles.resize(count);
		in.read(reinterpret_cast<char*>(triangles.data()),
			static_cast<std::streamsize>(count * sizeof(NavTriangle)));
		if (!in.good())
		{
			triangles.clear();
			return false;
		}

		body_name = expected_name;
		sea_level = expected_sea;
		radius_km = expected_radius;
		triangle_count = static_cast<int>(count);
		build_unit_centers(grid);
		build_edge_distances();
		return true;
	}

	void build_edge_distances()
	{
		corner_cache_built = false;
		corner_offset.clear();
		corner_links.clear();
		edge_dist_km.assign(static_cast<size_t>(triangle_count) * 3, 0.0);
		for (int t = 0; t < triangle_count; ++t)
		{
			const Vec3& c0 = unit_centers[t];
			const auto& nt = triangles[t];
			for (int e = 0; e < 3; ++e)
			{
				const int nb = nt.neighbors[e];
				if (nb >= 0)
				{
					edge_dist_km[static_cast<size_t>(t) * 3 + e] = great_circle_km(c0, unit_centers[nb], radius_km);
				}
			}
		}
	}

	void ensure_corner_cache() const
	{
		if (corner_cache_built || tri_verts.empty() || triangle_count <= 0)
		{
			return;
		}
		std::vector<std::array<CornerLink, 9>> per_tri(static_cast<size_t>(triangle_count));
		std::vector<uint8_t> counts(static_cast<size_t>(triangle_count), 0);

		capitalist::parallel_for_range(static_cast<std::size_t>(triangle_count), 2048, [&](std::size_t t_begin, std::size_t t_end) {
		for (int tri = static_cast<int>(t_begin); tri < static_cast<int>(t_end); ++tri)
		{
			const NavTriangle& nt0 = triangles[tri];
			const double lm0 = nt0.land_cost_multiplier();
			const auto& tv = tri_verts[tri];
			int ring[8], r_in[8], r_out[8];
			uint8_t out_cnt = 0;
			auto& dst = per_tri[static_cast<size_t>(tri)];

			auto eval_arc = [&](int ring_len, int target_idx, int step,
								bool& out_water_ok, bool& out_land_ok,
								uint8_t& out_exit_e, uint8_t& out_nb_e, double& out_lm_avg) {
				const int start_exit_e = (step > 0) ? r_out[0] : r_in[0];
				out_exit_e = static_cast<uint8_t>(start_exit_e);
				out_nb_e = static_cast<uint8_t>((step > 0) ? r_in[target_idx] : r_out[target_idx]);

				bool w_ok = nt0.edge_has_water(start_exit_e);
				bool l_ok = nt0.edge_has_land(start_exit_e);
				if (!w_ok && !l_ok)
				{
					out_water_ok = false;
					out_land_ok = false;
					out_lm_avg = 1.0;
					return;
				}

				double lm_sum = lm0;
				int lm_cnt = 1;
				int idx = (step > 0) ? 1 : (ring_len - 1);
				while (idx != target_idx)
				{
					const int mt = ring[idx];
					const int m_in = (step > 0) ? r_in[idx] : r_out[idx];
					const int m_out = (step > 0) ? r_out[idx] : r_in[idx];
					const NavTriangle& mnt = triangles[mt];
					if (w_ok && (!mnt.water_connects(m_in, m_out) || !mnt.edge_has_water(m_out))) w_ok = false;
					if (l_ok && (!mnt.land_connects(m_in, m_out) || !mnt.edge_has_land(m_out))) l_ok = false;
					if (!w_ok && !l_ok)
					{
						out_water_ok = false;
						out_land_ok = false;
						out_lm_avg = 1.0;
						return;
					}
					lm_sum += mnt.land_cost_multiplier();
					++lm_cnt;
					idx += step;
					if (idx < 0) idx += ring_len;
					else if (idx >= ring_len) idx -= ring_len;
				}
				const int nb_tri = ring[target_idx];
				lm_sum += triangles[nb_tri].land_cost_multiplier();
				++lm_cnt;
				out_water_ok = w_ok;
				out_land_ok = l_ok;
				out_lm_avg = lm_sum / lm_cnt;
			};

			for (int vi = 0; vi < 3; ++vi)
			{
				const int v = tv[vi];
				const int ring_len = gather_vertex_ring(tri, v, ring, r_in, r_out);
				if (ring_len < 4) continue;
				for (int k = 2; k <= ring_len - 2; ++k)
				{
					bool w_cw = false, l_cw = false, w_ccw = false, l_ccw = false;
					CornerLink link;
					link.nb = ring[k];
					eval_arc(ring_len, k, 1, w_cw, l_cw, link.exit_cw, link.nb_e_cw, link.lm_cw);
					eval_arc(ring_len, k, -1, w_ccw, l_ccw, link.exit_ccw, link.nb_e_ccw, link.lm_ccw);
					uint8_t f = 0;
					if (w_cw) f |= 1u;
					if (w_ccw) f |= 2u;
					if (l_cw) f |= 4u;
					if (l_ccw) f |= 8u;
					if (f != 0 && out_cnt < 9)
					{
						link.flags = f;
						link.dist_km = great_circle_km(unit_centers[tri], unit_centers[link.nb], radius_km);
						dst[out_cnt++] = link;
					}
				}
			}
			counts[static_cast<size_t>(tri)] = out_cnt;
		}
		});

		corner_offset.assign(static_cast<size_t>(triangle_count) + 1, 0);
		for (int t = 0; t < triangle_count; ++t)
		{
			corner_offset[static_cast<size_t>(t) + 1] = corner_offset[static_cast<size_t>(t)] + counts[static_cast<size_t>(t)];
		}
		corner_links.resize(static_cast<size_t>(corner_offset.back()));
		for (int t = 0; t < triangle_count; ++t)
		{
			const int base = corner_offset[static_cast<size_t>(t)];
			const uint8_t cnt = counts[static_cast<size_t>(t)];
			for (uint8_t i = 0; i < cnt; ++i)
			{
				corner_links[static_cast<size_t>(base + i)] = per_tri[static_cast<size_t>(t)][i];
			}
		}
		corner_cache_built = true;
	}

	void build_unit_centers(const IcoSphereGrid& grid)
	{
		const size_t n = grid.triangles.size();
		unit_centers.resize(n);
		tri_verts.resize(n);
		vert_offset.assign(grid.vertices.size() + 1, 0);

		for (size_t t = 0; t < n; ++t)
		{
			const auto& tri = grid.triangles[t];
			const Vec3& a = grid.vertices[tri.a];
			const Vec3& b = grid.vertices[tri.b];
			const Vec3& c = grid.vertices[tri.c];
			unit_centers[t] = normalize_vec({ a.x + b.x + c.x, a.y + b.y + c.y, a.z + b.z + c.z });
			tri_verts[t] = { tri.a, tri.b, tri.c };
			vert_offset[tri.a + 1] += 1;
			vert_offset[tri.b + 1] += 1;
			vert_offset[tri.c + 1] += 1;
		}

		for (size_t v = 1; v < vert_offset.size(); ++v)
		{
			vert_offset[v] += vert_offset[v - 1];
		}

		vert_tris.resize(static_cast<size_t>(vert_offset.back()));
		std::vector<int32_t> cursor = vert_offset;
		for (size_t t = 0; t < n; ++t)
		{
			const auto& tv = tri_verts[t];
			vert_tris[cursor[tv[0]]++] = static_cast<int32_t>(t);
			vert_tris[cursor[tv[1]]++] = static_cast<int32_t>(t);
			vert_tris[cursor[tv[2]]++] = static_cast<int32_t>(t);
		}
	}

	// Returns which two edge indices (0..2) of triangle `tri` are incident to vertex `v`.
	// Edge 0 = (tv[0], tv[1]), edge 1 = (tv[1], tv[2]), edge 2 = (tv[2], tv[0]).
	void edges_touching_vertex(int tri, int v, int& e_out1, int& e_out2) const
	{
		const auto& tv = tri_verts[tri];
		if (v == tv[0]) { e_out1 = 0; e_out2 = 2; }
		else if (v == tv[1]) { e_out1 = 1; e_out2 = 0; }
		else { e_out1 = 2; e_out2 = 1; }
	}

	// Gathers triangles around vertex `v` in cyclic order starting at `start_tri`.
	// Returns count (typically 6, or 5 at the 12 icosahedron pentagon vertices).
	int gather_vertex_ring(int start_tri, int v, int (&ring)[8], int (&enter_edge)[8], int (&exit_edge)[8]) const
	{
		int count = 0;
		int cur = start_tri;
		int e1 = 0, e2 = 0;
		edges_touching_vertex(cur, v, e1, e2);
		int prev_tri = -1;
		int cur_in_e = e2;
		int cur_out_e = e1;

		while (count < 8)
		{
			ring[count] = cur;
			enter_edge[count] = cur_in_e;
			exit_edge[count] = cur_out_e;
			++count;

			const int next_tri = triangles[cur].neighbors[cur_out_e];
			if (next_tri < 0 || next_tri == start_tri) break;
			const int next_in_e = triangles[cur].neighbor_edge[cur_out_e];
			int ne1 = 0, ne2 = 0;
			edges_touching_vertex(next_tri, v, ne1, ne2);
			const int next_out_e = (next_in_e == ne1) ? ne2 : ne1;

			prev_tri = cur;
			(void)prev_tri;
			cur = next_tri;
			cur_in_e = next_in_e;
			cur_out_e = next_out_e;
		}
		return count;
	}

	template <typename HeightFn>
	void bake(const IcoSphereGrid& grid,
			  const std::string& name,
			  double target_radius_km,
			  double target_sea_level,
			  HeightFn&& height_at_uv,
			  bool allow_parallel = true)
	{
		body_name = name;
		radius_km = target_radius_km;
		sea_level = target_sea_level;
		triangle_count = static_cast<int>(grid.triangles.size());
		triangles.assign(triangle_count, NavTriangle{});
		build_unit_centers(grid);

		// 1. Build edge-to-triangle adjacency via CSR vert_offset/vert_tris (zero heap allocations)
		for (int t = 0; t < triangle_count; ++t)
		{
			const auto& tv = tri_verts[t];
			NavTriangle& nt = triangles[t];
			for (int e = 0; e < 3; ++e)
			{
				if (nt.neighbors[e] >= 0) continue;
				const int v0 = tv[e];
				const int v1 = tv[(e + 1) % 3];
				const int begin_p = vert_offset[v0];
				const int end_p = vert_offset[v0 + 1];
				for (int p = begin_p; p < end_p; ++p)
				{
					const int ot = vert_tris[p];
					if (ot == t) continue;
					const auto& otv = tri_verts[ot];
					for (int oe = 0; oe < 3; ++oe)
					{
						const int ov0 = otv[oe];
						const int ov1 = otv[(oe + 1) % 3];
						if ((ov0 == v1 && ov1 == v0) || (ov0 == v0 && ov1 == v1))
						{
							nt.neighbors[e] = ot;
							nt.neighbor_edge[e] = static_cast<uint8_t>(oe);
							triangles[ot].neighbors[oe] = t;
							triangles[ot].neighbor_edge[oe] = static_cast<uint8_t>(e);
							goto edge_matched;
						}
					}
				}
			edge_matched:;
			}
		}
		build_edge_distances();

		// Precompute unit vertex directions once (avoids 6x redundant normalizations inside triangle loop)
		const size_t vert_count = grid.vertices.size();
		std::vector<Vec3> unit_verts(vert_count);
		for (size_t v = 0; v < vert_count; ++v)
		{
			unit_verts[v] = normalize_vec(grid.vertices[v]);
		}

		// Precompute triangular barycentric index lookup table for kBakeSubdiv
		constexpr int S = kBakeSubdiv;
		constexpr int kMaxSamples = (S + 1) * (S + 2) / 2;
		int row_start[S + 1];
		int sample_i[kMaxSamples];
		int sample_j[kMaxSamples];
		double sample_wa[kMaxSamples];
		double sample_wb[kMaxSamples];
		double sample_wc[kMaxSamples];
		uint8_t edge_mask[kMaxSamples]; // bit 0: edge 0 (j==0), bit 1: edge 1 (i+j==S), bit 2: edge 2 (i==0)

		const double inv_s = 1.0 / static_cast<double>(S);
		int idx_cursor = 0;
		for (int j = 0; j <= S; ++j)
		{
			row_start[j] = idx_cursor;
			for (int i = 0; i <= S - j; ++i)
			{
				sample_i[idx_cursor] = i;
				sample_j[idx_cursor] = j;
				const double wb = i * inv_s;
				const double wc = j * inv_s;
				sample_wb[idx_cursor] = wb;
				sample_wc[idx_cursor] = wc;
				sample_wa[idx_cursor] = 1.0 - wb - wc;
				uint8_t em = 0;
				if (j == 0) em |= 1u;
				if (i + j == S) em |= 2u;
				if (i == 0) em |= 4u;
				edge_mask[idx_cursor] = em;
				++idx_cursor;
			}
		}
		const int sample_count = idx_cursor;

		auto grid_idx = [&](int i, int j) -> int {
			return row_start[j] + i;
		};

		// 6-neighbor offsets in triangular grid (i, j)
		constexpr int kDirCount = 6;
		constexpr int di[kDirCount] = { 1, -1, 0, 0, 1, -1 };
		constexpr int dj[kDirCount] = { 0, 0, 1, -1, -1, 1 };

		const double inv_edge_s = 1.0 / static_cast<double>(kEdgeSamples);
		const double safe_sea = std::max(sea_level, 0.0001);
		const double inv_safe_sea = 1.0 / safe_sea;
		const float sea_f = static_cast<float>(sea_level);

		// 2. Sample heightmap inside each triangle (parallelized via std::thread when height_at_uv is thread-safe)
		auto run_worker = [&](auto& next_chunk)
		{
			float h_arr[kMaxSamples];
			uint8_t is_land_arr[kMaxSamples];
			uint8_t depth_arr[kMaxSamples]; // 0 = land, 1 = shallow/coastal, 2 = shelf, 3 = deep
			uint8_t visited[kMaxSamples];
			int bfs_q[kMaxSamples];

			auto check_connected = [&](int e1, int e2, auto&& passable) -> bool {
				std::fill_n(visited, sample_count, uint8_t{ 0 });
				const uint8_t m1 = static_cast<uint8_t>(1u << e1);
				const uint8_t m2 = static_cast<uint8_t>(1u << e2);
				int qh = 0, qt = 0;
				for (int p = 0; p < sample_count; ++p)
				{
					if ((edge_mask[p] & m1) != 0 && passable(p))
					{
						if ((edge_mask[p] & m2) != 0) return true;
						visited[p] = 1;
						bfs_q[qt++] = p;
					}
				}
				while (qh < qt)
				{
					const int cur = bfs_q[qh++];
					const int ci = sample_i[cur];
					const int cj = sample_j[cur];
					for (int d = 0; d < kDirCount; ++d)
					{
						const int ni = ci + di[d];
						const int nj = cj + dj[d];
						if (ni < 0 || nj < 0 || ni + nj > S) continue;
						const int np = grid_idx(ni, nj);
						if (visited[np] || !passable(np)) continue;
						if ((edge_mask[np] & m2) != 0) return true;
						visited[np] = 1;
						bfs_q[qt++] = np;
					}
				}
				return false;
			};

			while (true)
			{
				const auto [t_begin, t_end] = next_chunk();
				if (t_begin >= t_end) break;
				for (int t = static_cast<int>(t_begin); t < static_cast<int>(t_end); ++t)
				{
				const auto& tri = grid.triangles[t];
				const Vec3& va = unit_verts[tri.a];
				const Vec3& vb = unit_verts[tri.b];
				const Vec3& vc = unit_verts[tri.c];

				NavTriangle& nt = triangles[t];
				int land_count = 0;
				double elev_sum = 0.0;
				double land_elev_sum = 0.0;

				for (int p = 0; p < sample_count; ++p)
				{
					const double wa = sample_wa[p];
					const double wb = sample_wb[p];
					const double wc = sample_wc[p];
					const Vec3 dir = normalize_vec({
						wa * va.x + wb * vb.x + wc * vc.x,
						wa * va.y + wb * vb.y + wc * vc.y,
						wa * va.z + wb * vb.z + wc * vc.z
					});
					double u = 0.0, v = 0.0;
					sphere_uv(dir, u, v);
					const float h = static_cast<float>(height_at_uv(u, v));
					h_arr[p] = h;
					elev_sum += h;
					const uint8_t land = (h >= sea_f) ? 1u : 0u;
					is_land_arr[p] = land;
					land_count += land;
					if (land) land_elev_sum += h;
				}

				nt.mean_elev = (land_count > 0)
					? static_cast<float>(land_elev_sum / land_count)
					: static_cast<float>(elev_sum / sample_count);

				nt.land_fraction = static_cast<uint8_t>(std::clamp(
					static_cast<int>(std::lround(255.0 * static_cast<double>(land_count) / sample_count)),
					0, 255));

				// Fine edge sampling (32 steps per edge) to catch narrow straits AND find canonical valley notch
				uint8_t eflags = 0;
				const int evert[3][2] = { { tri.a, tri.b }, { tri.b, tri.c }, { tri.c, tri.a } };
				const Vec3 ev[3][2] = { { va, vb }, { vb, vc }, { vc, va } };
				for (int e = 0; e < 3; ++e)
				{
					const bool flip = (evert[e][0] > evert[e][1]);
					const Vec3& p0 = flip ? ev[e][1] : ev[e][0];
					const Vec3& p1 = flip ? ev[e][0] : ev[e][1];

					bool any_w = false, any_l = false;
					double best_h = 1e9;
					double best_t = 0.5;
					for (int s = 0; s <= kEdgeSamples; ++s)
					{
						const double f = s * inv_edge_s;
						const double omf = 1.0 - f;
						const Vec3 dir = normalize_vec({
							omf * p0.x + f * p1.x,
							omf * p0.y + f * p1.y,
							omf * p0.z + f * p1.z
						});
						double u = 0.0, v = 0.0;
						sphere_uv(dir, u, v);
						const double h = height_at_uv(u, v);
						if (h < sea_level) any_w = true;
						else any_l = true;
						// Track lowest valley notch along interior of shared edge (avoid degenerate corners)
						if (s >= 2 && s <= kEdgeSamples - 2 && h < best_h)
						{
							best_h = h;
							best_t = f;
						}
					}
					if (!any_w && !any_l) any_l = true; // invariant safety
					if (any_w) eflags |= static_cast<uint8_t>(1u << e);
					if (any_l) eflags |= static_cast<uint8_t>(1u << (e + 3));
					nt.edge_notch_t[e] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(best_t * 255.0)), 1, 254));
				}
				nt.edge_flags = eflags;

				// Fast path for pure ocean triangles
				if (land_count == 0)
				{
					nt.water_conn_bits = 0x07u;
					nt.land_conn_bits = 0;
					nt.terrain_index = 0;
					for (int p = 0; p < sample_count; ++p)
					{
						const double d_ratio = (sea_level - h_arr[p]) * inv_safe_sea;
						depth_arr[p] = (d_ratio >= 0.14) ? 3u : ((d_ratio >= 0.025) ? 2u : 1u);
					}
					const int pairs[3][2] = { {0,1}, {1,2}, {0,2} };
					for (int k = 0; k < 3; ++k)
					{
						if (check_connected(pairs[k][0], pairs[k][1], [&](int p) { return depth_arr[p] >= 3; }))
							nt.water_depth_tier[k] = 3;
						else if (check_connected(pairs[k][0], pairs[k][1], [&](int p) { return depth_arr[p] >= 2; }))
							nt.water_depth_tier[k] = 2;
						else
							nt.water_depth_tier[k] = 1;
					}
					continue;
				}

				// Compute land roughness (terrain index) from land-to-land neighbor jumps
				double slope_sum = 0.0;
				int slope_pairs = 0;
				for (int p = 0; p < sample_count; ++p)
				{
					if (!is_land_arr[p]) continue;
					const int ci = sample_i[p];
					const int cj = sample_j[p];
					const float hp = h_arr[p];
					// Check forward 3 neighbors only to avoid double counting
					constexpr int fwd_di[3] = { 1, 0, 1 };
					constexpr int fwd_dj[3] = { 0, 1, -1 };
					for (int d = 0; d < 3; ++d)
					{
						const int ni = ci + fwd_di[d];
						const int nj = cj + fwd_dj[d];
						if (ni < 0 || nj < 0 || ni + nj > S) continue;
						const int np = grid_idx(ni, nj);
						if (!is_land_arr[np]) continue;
						slope_sum += std::abs(static_cast<double>(h_arr[np] - hp));
						++slope_pairs;
					}
				}
				const double avg_slope = (slope_pairs > 0) ? (slope_sum / slope_pairs) : 0.0;
				// Scale: avg_slope ~0.000 flat -> 0, ~0.012 hills -> ~102, >=0.030 mountains -> 255
				const double norm_rough = std::clamp(avg_slope / 0.030, 0.0, 1.0);
				nt.terrain_index = static_cast<uint8_t>(std::lround(norm_rough * 255.0));

				// Fast path for pure land triangles
				if (land_count == sample_count)
				{
					nt.water_conn_bits = 0;
					nt.land_conn_bits = 0x07u;
					nt.water_depth_tier[0] = 0;
					nt.water_depth_tier[1] = 0;
					nt.water_depth_tier[2] = 0;
					continue;
				}

				// Mixed coastal triangle: compute depth tier for each water sample
				for (int p = 0; p < sample_count; ++p)
				{
					if (is_land_arr[p])
					{
						depth_arr[p] = 0;
						continue;
					}
					const int ci = sample_i[p];
					const int cj = sample_j[p];
					bool touches_land = false;
					for (int d = 0; d < kDirCount; ++d)
					{
						const int ni = ci + di[d];
						const int nj = cj + dj[d];
						if (ni < 0 || nj < 0 || ni + nj > S) continue;
						if (is_land_arr[grid_idx(ni, nj)])
						{
							touches_land = true;
							break;
						}
					}
					const double d_ratio = (sea_level - h_arr[p]) * inv_safe_sea;
					if (touches_land || d_ratio < 0.025)
						depth_arr[p] = 1;
					else if (d_ratio < 0.14)
						depth_arr[p] = 2;
					else
						depth_arr[p] = 3;
				}

				// 6-bit internal connectivity + widest-path depth tier per pair
				const int pairs[3][2] = { {0,1}, {1,2}, {0,2} };
				uint8_t wbits = 0, lbits = 0;
				for (int k = 0; k < 3; ++k)
				{
					const int e1 = pairs[k][0];
					const int e2 = pairs[k][1];
					if (check_connected(e1, e2, [&](int p) { return is_land_arr[p] != 0; }))
					{
						lbits |= static_cast<uint8_t>(1u << k);
					}
					if (check_connected(e1, e2, [&](int p) { return is_land_arr[p] == 0; }))
					{
						wbits |= static_cast<uint8_t>(1u << k);
						if (check_connected(e1, e2, [&](int p) { return depth_arr[p] >= 3; }))
							nt.water_depth_tier[k] = 3;
						else if (check_connected(e1, e2, [&](int p) { return depth_arr[p] >= 2; }))
							nt.water_depth_tier[k] = 2;
						else
							nt.water_depth_tier[k] = 1;
					}
					else
					{
						nt.water_depth_tier[k] = 0;
					}
				}
				nt.water_conn_bits = wbits;
				nt.land_conn_bits = lbits;
				}
			}
		};

		if (allow_parallel)
		{
			capitalist::parallel_for_dynamic(static_cast<std::size_t>(triangle_count), 256, run_worker);
		}
		else
		{
			bool done = false;
			auto single_chunk = [&]() -> std::pair<std::size_t, std::size_t> {
				if (done) return { 0, 0 };
				done = true;
				return { 0, static_cast<std::size_t>(triangle_count) };
			};
			run_worker(single_chunk);
		}

		// 3. Global Priority-Flood + Flow Accumulation across land triangles (pure heightmap rivers)
		compute_global_rivers();
	}

	static uint8_t flow_to_river_tier(uint32_t flow)
	{
		if (flow >= 70u) return 3u; // Major River
		if (flow >= 18u) return 2u; // River
		if (flow >= 4u) return 1u;  // Creek / Stream
		return 0u;
	}

	void compute_global_rivers()
	{
		struct FloodItem
		{
			double elev = 0.0;
			int32_t tri = -1;
			bool operator>(const FloodItem& o) const { return elev > o.elev; }
		};
		std::vector<FloodItem> pq_storage;
		pq_storage.reserve(static_cast<size_t>(triangle_count));
		std::priority_queue<FloodItem, std::vector<FloodItem>, std::greater<FloodItem>> pq(
			std::greater<FloodItem>{}, std::move(pq_storage));
		std::vector<uint8_t> visited(triangle_count, 0);
		std::vector<double> flood_elev(triangle_count, 0.0);
		std::vector<int32_t> order;
		order.reserve(triangle_count);

		for (int t = 0; t < triangle_count; ++t)
		{
			NavTriangle& nt = triangles[t];
			nt.flow_parent = -1;
			nt.flow_accum = 0;
			nt.river_tier = 0;
			// Seed priority flood from all ocean & coastal triangles (drains cleanly to the sea)
			if (nt.land_fraction < 255)
			{
				visited[t] = 1;
				flood_elev[t] = (nt.land_fraction == 0) ? (sea_level - 0.1) : static_cast<double>(nt.mean_elev);
				pq.push({ flood_elev[t], t });
			}
		}

		while (!pq.empty())
		{
			const FloodItem cur = pq.top();
			pq.pop();
			order.push_back(cur.tri);

			const NavTriangle& cnt = triangles[cur.tri];
			for (int e = 0; e < 3; ++e)
			{
				const int nb = cnt.neighbors[e];
				if (nb < 0 || visited[nb]) continue;
				visited[nb] = 1;
				triangles[nb].flow_parent = cur.tri;
				const double ne = std::max(static_cast<double>(triangles[nb].mean_elev), cur.elev + 1e-6);
				flood_elev[nb] = ne;
				pq.push({ ne, nb });
			}
		}

		// Accumulate flow from highest -> lowest (reverse pop order)
		for (int i = static_cast<int>(order.size()) - 1; i >= 0; --i)
		{
			const int t = order[i];
			NavTriangle& nt = triangles[t];
			if (nt.land_fraction == 0) continue;
			nt.flow_accum += 1u;
			if (nt.flow_parent >= 0)
			{
				triangles[nt.flow_parent].flow_accum += nt.flow_accum;
			}
		}

		for (int t = 0; t < triangle_count; ++t)
		{
			NavTriangle& nt = triangles[t];
			if (nt.land_fraction == 0)
			{
				nt.river_tier = 0;
				continue;
			}
			nt.river_tier = flow_to_river_tier(nt.flow_accum);
		}
	}

	// Returns canonical river portals along triangle `tri_id`'s 3 edges (in tri_id's own a->b, b->c, c->a orientation).
	std::vector<RiverPortal> get_river_portals(int tri_id, uint32_t min_flow = 4u) const
	{
		std::vector<RiverPortal> portals;
		if (tri_id < 0 || tri_id >= triangle_count || tri_verts.empty()) return portals;

		const NavTriangle& nt = triangles[tri_id];
		const auto& tv = tri_verts[tri_id];
		for (int e = 0; e < 3; ++e)
		{
			const int nb = nt.neighbors[e];
			if (nb < 0) continue;
			const NavTriangle& nbt = triangles[nb];

			const int va = tv[e];
			const int vb = tv[(e + 1) % 3];
			double t_val = static_cast<double>(nt.edge_notch_t[e]) / 255.0;
			if (va > vb) t_val = 1.0 - t_val; // flip from canonical (min->max) to triangle's edge order

			if (nt.flow_parent == nb && nt.flow_accum >= min_flow && nbt.land_fraction > 0)
			{
				portals.push_back({ e, t_val, false, nt.flow_accum, flow_to_river_tier(nt.flow_accum) });
			}
			else if (nt.flow_parent == nb && nt.flow_accum >= min_flow && nbt.land_fraction == 0)
			{
				// River mouth draining into ocean neighbor
				portals.push_back({ e, t_val, false, nt.flow_accum, flow_to_river_tier(nt.flow_accum) });
			}
			else if (nbt.flow_parent == tri_id && nbt.flow_accum >= min_flow)
			{
				portals.push_back({ e, t_val, true, nbt.flow_accum, flow_to_river_tier(nbt.flow_accum) });
			}
		}
		return portals;
	}

	// Returns unit-sphere line segments for rendering global heightmap rivers on the globe.
	std::vector<RiverSegment> get_global_river_segments(const IcoSphereGrid& grid, uint32_t min_flow = 8u) const
	{
		std::vector<RiverSegment> segs;
		if (triangle_count <= 0 || tri_verts.empty()) return segs;

		for (int t = 0; t < triangle_count; ++t)
		{
			const NavTriangle& nt = triangles[t];
			if (nt.land_fraction == 0 || nt.flow_accum < min_flow || nt.flow_parent < 0) continue;
			const int parent = nt.flow_parent;
			// Find shared edge index to parent
			int shared_e = -1;
			for (int e = 0; e < 3; ++e)
			{
				if (nt.neighbors[e] == parent) { shared_e = e; break; }
			}
			if (shared_e < 0) continue;

			const auto& tv = tri_verts[t];
			const int va_i = tv[shared_e];
			const int vb_i = tv[(shared_e + 1) % 3];
			const Vec3 p0 = (va_i <= vb_i) ? grid.vertices[va_i] : grid.vertices[vb_i];
			const Vec3 p1 = (va_i <= vb_i) ? grid.vertices[vb_i] : grid.vertices[va_i];
			const double f = static_cast<double>(nt.edge_notch_t[shared_e]) / 255.0;
			const Vec3 notch = normalize_vec({
				(1.0 - f) * p0.x + f * p1.x,
				(1.0 - f) * p0.y + f * p1.y,
				(1.0 - f) * p0.z + f * p1.z
			});

			const uint8_t tier = flow_to_river_tier(nt.flow_accum);
			segs.push_back({ unit_centers[t], notch, tier });
			if (triangles[parent].land_fraction > 0)
			{
				segs.push_back({ notch, unit_centers[parent], tier });
			}
		}
		return segs;
	}

	// A* route between two triangles.
	// State = (tri * 6) + (entry_edge * 2) + entry_mode (0=water, 1=land)
	RouteResult find_route(int start_tri, int goal_tri, RouteMode mode) const
	{
		RouteResult result;
		if (start_tri < 0 || start_tri >= triangle_count ||
			goal_tri < 0 || goal_tri >= triangle_count ||
			mode == ROUTE_AIR)
		{
			return result;
		}

		if (start_tri == goal_tri)
		{
			result.triangle_ids = { start_tri };
			result.valid = true;
			return result;
		}

		const int state_count = triangle_count * 6;
		const int tri_mode_count = triangle_count * 2;
		if (static_cast<int>(g_cost.size()) != state_count)
		{
			g_cost.assign(state_count, std::numeric_limits<double>::infinity());
			parent_state.assign(state_count, -1);
			seen_gen.assign(state_count, 0);
			closed_gen.assign(state_count, 0);
			tri_best_g.assign(tri_mode_count, std::numeric_limits<double>::infinity());
			tri_seen_gen.assign(tri_mode_count, 0);
			tri_closed_gen.assign(tri_mode_count, 0);
			h_cache.assign(triangle_count, 0.0);
			h_gen.assign(triangle_count, 0);
			current_gen = 0;
		}
		if (++current_gen == 0)
		{
			std::fill(seen_gen.begin(), seen_gen.end(), 0);
			std::fill(closed_gen.begin(), closed_gen.end(), 0);
			std::fill(tri_seen_gen.begin(), tri_seen_gen.end(), 0);
			std::fill(tri_closed_gen.begin(), tri_closed_gen.end(), 0);
			std::fill(h_gen.begin(), h_gen.end(), 0);
			current_gen = 1;
		}
		const uint32_t gen = current_gen;

		auto is_uniform_pure = [&](int t, uint8_t m) -> bool {
			const NavTriangle& nt = triangles[t];
			if (m == TRAVEL_LAND)
			{
				return nt.land_fraction == 255 && nt.land_conn_bits == 0x07u && (nt.edge_flags & 0x38u) == 0x38u;
			}
			return nt.land_fraction == 0 && nt.water_conn_bits == 0x07u && (nt.edge_flags & 0x07u) == 0x07u &&
				nt.water_depth_tier[0] == nt.water_depth_tier[1] &&
				nt.water_depth_tier[1] == nt.water_depth_tier[2];
		};

		pq_buf.clear();
		if (pq_buf.capacity() < 4096)
		{
			pq_buf.reserve(4096);
		}
		auto pq_greater = [](const PQItem& a, const PQItem& b) { return a.f > b.f; };

		const Vec3& goal_dir = unit_centers[goal_tri];
		const bool has_edge_dists = (static_cast<int>(edge_dist_km.size()) == triangle_count * 3);
		ensure_corner_cache();

		auto get_heuristic = [&](int nb) -> double {
			if (h_gen[nb] != gen)
			{
				h_gen[nb] = gen;
				h_cache[nb] = great_circle_km(unit_centers[nb], goal_dir, radius_km);
			}
			return h_cache[nb];
		};

		// Seed outgoing transitions from start_tri (all 3 edge + corner-only touching neighbors)
		auto try_relax = [&](int nb, int nb_e, uint8_t target_mode, double step_cost, double base_g, int cur_st) {
			const double new_g = base_g + step_cost;
			if (is_uniform_pure(nb, target_mode))
			{
				const int tm = nb * 2 + target_mode;
				if (tri_closed_gen[tm] == gen) return;
				if (tri_seen_gen[tm] == gen && !(new_g < tri_best_g[tm])) return;
				tri_seen_gen[tm] = gen;
				tri_best_g[tm] = new_g;
			}
			const int ns = nb * 6 + nb_e * 2 + target_mode;
			if (closed_gen[ns] != gen && (seen_gen[ns] != gen || new_g < g_cost[ns]))
			{
				seen_gen[ns] = gen;
				g_cost[ns] = new_g;
				parent_state[ns] = cur_st;
				pq_buf.push_back({ new_g + get_heuristic(nb), ns });
				std::push_heap(pq_buf.begin(), pq_buf.end(), pq_greater);
			}
		};

		auto relax_neighbors = [&](int tri, int entry_edge, int entry_mode, double cur_g, int cur_st, bool is_start) {
			const NavTriangle& nt = triangles[tri];
			const bool is_mixed = (nt.land_fraction > 0 && nt.land_fraction < 255);
			const double tri_land_mult = nt.land_cost_multiplier();

			// A) Shared-edge neighbors (3)
			for (int e = 0; e < 3; ++e)
			{
				const int nb = nt.neighbors[e];
				if (nb < 0) continue;
				if (!is_start && e == entry_edge) continue;
				const int nb_e = nt.neighbor_edge[e];

				const bool allow_water = is_start
					? nt.edge_has_water(e)
					: (((entry_mode == TRAVEL_WATER) && nt.water_connects(entry_edge, e) && nt.edge_has_water(e)) ||
					   ((entry_mode == TRAVEL_LAND) && is_mixed && nt.edge_has_water(e)));
				const bool allow_land = is_start
					? nt.edge_has_land(e)
					: (((entry_mode == TRAVEL_LAND) && nt.land_connects(entry_edge, e) && nt.edge_has_land(e)) ||
					   ((entry_mode == TRAVEL_WATER) && is_mixed && nt.edge_has_land(e)));

				if (!allow_water && !allow_land) continue;

				const double dist_km = has_edge_dists
					? edge_dist_km[static_cast<size_t>(tri) * 3 + e]
					: great_circle_km(unit_centers[tri], unit_centers[nb], radius_km);

				if (allow_water)
				{
					const double step_cost = (mode == ROUTE_WATER_MAX) ? dist_km : (10.0 * dist_km);
					try_relax(nb, nb_e, TRAVEL_WATER, step_cost, cur_g, cur_st);
				}
				if (allow_land)
				{
					const double land_mult = 0.5 * (tri_land_mult + triangles[nb].land_cost_multiplier());
					const double step_cost = (mode == ROUTE_WATER_MAX)
						? (10.0 * land_mult * dist_km)
						: (land_mult * dist_km);
					try_relax(nb, nb_e, TRAVEL_LAND, step_cost, cur_g, cur_st);
				}
			}

			// B) Corner-only vertex-sharing neighbors via precomputed CornerCache (zero trig or ring walks)
			if (!corner_cache_built) return;
			const int c_begin = corner_offset[static_cast<size_t>(tri)];
			const int c_end = corner_offset[static_cast<size_t>(tri) + 1];

			const bool check_water = is_start || is_mixed || (entry_mode == TRAVEL_WATER);
			const bool check_land = is_start || is_mixed || (entry_mode == TRAVEL_LAND);
			const bool need_water_conn = (!is_start && entry_mode == TRAVEL_WATER);
			const bool need_land_conn = (!is_start && entry_mode == TRAVEL_LAND);

			for (int ci = c_begin; ci < c_end; ++ci)
			{
				const CornerLink& cl = corner_links[static_cast<size_t>(ci)];
				const uint8_t f = cl.flags;

				if (check_water && (f & 3u) != 0)
				{
					const bool ok_cw = ((f & 1u) != 0) && (!need_water_conn || nt.water_connects(entry_edge, cl.exit_cw));
					const bool ok_ccw = ((f & 2u) != 0) && (!need_water_conn || nt.water_connects(entry_edge, cl.exit_ccw));
					if (ok_cw || ok_ccw)
					{
						const int chosen_nb_e = (ok_cw && (!ok_ccw || !(cl.lm_ccw < cl.lm_cw))) ? cl.nb_e_cw : cl.nb_e_ccw;
						const double step_cost = (mode == ROUTE_WATER_MAX) ? cl.dist_km : (10.0 * cl.dist_km);
						try_relax(cl.nb, chosen_nb_e, TRAVEL_WATER, step_cost, cur_g, cur_st);
					}
				}
				if (check_land && (f & 12u) != 0)
				{
					const bool ok_cw = ((f & 4u) != 0) && (!need_land_conn || nt.land_connects(entry_edge, cl.exit_cw));
					const bool ok_ccw = ((f & 8u) != 0) && (!need_land_conn || nt.land_connects(entry_edge, cl.exit_ccw));
					if (ok_cw || ok_ccw)
					{
						const bool pick_cw = ok_cw && (!ok_ccw || !(cl.lm_ccw < cl.lm_cw));
						const int chosen_nb_e = pick_cw ? cl.nb_e_cw : cl.nb_e_ccw;
						const double best_lm = pick_cw ? cl.lm_cw : cl.lm_ccw;
						const double step_cost = (mode == ROUTE_WATER_MAX)
							? (10.0 * best_lm * cl.dist_km)
							: (best_lm * cl.dist_km);
						try_relax(cl.nb, chosen_nb_e, TRAVEL_LAND, step_cost, cur_g, cur_st);
					}
				}
			}
		};

		relax_neighbors(start_tri, -1, -1, 0.0, -1, true);

		int best_goal_state = -1;
		while (!pq_buf.empty())
		{
			std::pop_heap(pq_buf.begin(), pq_buf.end(), pq_greater);
			const PQItem top = pq_buf.back();
			pq_buf.pop_back();
			const int cur_state = top.state;
			if (closed_gen[cur_state] == gen) continue;
			closed_gen[cur_state] = gen;

			const int tri = cur_state / 6;
			const int rem = cur_state % 6;
			const int entry_edge = rem / 2;
			const int entry_mode = rem % 2;

			if (is_uniform_pure(tri, static_cast<uint8_t>(entry_mode)))
			{
				const int tm = tri * 2 + entry_mode;
				if (tri_closed_gen[tm] == gen) continue;
				tri_closed_gen[tm] = gen;
			}

			if (tri == goal_tri)
			{
				best_goal_state = cur_state;
				break;
			}

			relax_neighbors(tri, entry_edge, entry_mode, g_cost[cur_state], cur_state, false);
		}

		if (best_goal_state < 0)
		{
			return result;
		}

		// Reconstruct path & exact leg statistics
		std::vector<int32_t> rev_states;
		int cur = best_goal_state;
		while (cur >= 0)
		{
			rev_states.push_back(cur);
			cur = parent_state[cur];
		}
		std::reverse(rev_states.begin(), rev_states.end());

		result.triangle_ids.reserve(rev_states.size() + 1);
		result.triangle_ids.push_back(start_tri);
		result.total_cost = g_cost[best_goal_state];

		int prev_tri = start_tri;
		int prev_entry_edge = -1;
		int prev_mode = -1;
		uint8_t min_tier = 4;

		for (int32_t st : rev_states)
		{
			const int tri = st / 6;
			const int rem = st % 6;
			const int entry_edge = rem / 2;
			const int step_mode = rem % 2;

			const double dist_km = great_circle_km(unit_centers[prev_tri], unit_centers[tri], radius_km);
			result.total_km += dist_km;
			if (step_mode == TRAVEL_WATER)
			{
				result.water_km += dist_km;
				// Track bottleneck depth tier across internal water transitions (edge OR corner step)
				if (prev_entry_edge >= 0 && prev_mode == TRAVEL_WATER &&
					triangles[tri].neighbors[entry_edge] == prev_tri)
				{
					const int exit_edge = triangles[tri].neighbor_edge[entry_edge];
					const uint8_t tier = triangles[prev_tri].pair_depth_tier(prev_entry_edge, exit_edge);
					if (tier > 0 && tier < min_tier) min_tier = tier;
				}
				else
				{
					const auto& pnt = triangles[prev_tri];
					uint8_t tier = 4;
					for (int k = 0; k < 3; ++k)
					{
						if (pnt.water_depth_tier[k] > 0 && pnt.water_depth_tier[k] < tier)
							tier = pnt.water_depth_tier[k];
					}
					if (tier > 3) tier = (pnt.land_fraction == 0) ? 3 : 1;
					if (tier < min_tier) min_tier = tier;
				}
			}
			else
			{
				result.land_km += dist_km;
			}
			if (prev_mode >= 0 && prev_mode != step_mode)
			{
				result.switches += 1;
			}

			result.triangle_ids.push_back(tri);
			prev_tri = tri;
			prev_entry_edge = entry_edge;
			prev_mode = step_mode;
		}

		result.min_depth_tier = (min_tier <= 3) ? min_tier : 0;
		result.valid = true;
		return result;
	}
};
} // namespace capitalist::planet::nav
