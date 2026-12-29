#pragma once
#include "src/simulation/SimulationTypes.h"
#include "src/Region/RegionTerrainField.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace capitalist
{
struct RegionTerrainMesh
{
    // Metres, Godot Y-up: (local X, local Z, -local Y).
    std::vector<planet::Vec3> vertices;
    std::vector<planet::Vec3> normals;
    std::vector<double> height_factors;
    std::vector<int> indices; // Clockwise front faces for Godot.
};

// Extended eroded region mesh carrying physical erosion attributes + optional baked RGBA8 maps.
struct RegionErodedMesh
{
    RegionTerrainMesh mesh;
    std::vector<float> uv_x;          // 0..1 across region bbox X
    std::vector<float> uv_y;          // 0..1 across region bbox Y
    std::vector<uint8_t> deposition;  // 0..255 per vertex
    std::vector<uint8_t> flow;        // 0..255 per vertex
    std::vector<uint8_t> slope;       // 0..255 per vertex (mapped 0..1.5 rise/run)

    // Baked bbox-aligned world-space normal & erosion textures for razor-sharp Region View shading.
    int map_res = 0;
    std::vector<uint8_t> normal_rgb;  // map_res * map_res * 3 (world-space XYZ -> 0..255)
    std::vector<uint8_t> erosion_rgba;// map_res * map_res * 4 (R=dep, G=flow, B=slope, A=land_mask)
    int edge_cells_10m = 10000;
};

inline RegionTerrainMesh build_region_terrain(const RegionData& region,
    double height_range_m, int main_side_divisions = 1000)
{
    RegionTerrainMesh mesh;
    const int n = region.sample_subdivisions;
    if (!region.planet || n < 1 || n > 256 || main_side_divisions < 1 ||
        main_side_divisions > 2000 || !std::isfinite(height_range_m) || height_range_m < 0 ||
        region.height_samples.size() != static_cast<std::size_t>((n+1)*(n+2)/2)) return mesh;
    const double radius = region.planet->config.radius_km;
    if (!(radius > 0)) return mesh;
    const auto dot = [](planet::Vec3 a, planet::Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; };
    const auto sub = [](planet::Vec3 a, planet::Vec3 b) {
        return planet::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};
    };
    const auto length = [&](planet::Vec3 v) { return std::sqrt(dot(v,v)); };
    const auto local = [&](planet::Vec3 p) {
        const auto d=sub(p,region.center);
        return planet::Vec3{dot(d,region.tangent_x),dot(d,region.normal),dot(d,region.tangent_y)};
    };
    const planet::Vec3 corners[3]={local(region.planet_a),local(region.planet_b),local(region.planet_c)};
    const double denominator=(corners[1].z-corners[2].z)*(corners[0].x-corners[2].x)+
        (corners[2].x-corners[1].x)*(corners[0].z-corners[2].z);
    if (std::abs(denominator)<1e-12) return mesh;
    const double longest=std::max({length(sub(region.planet_a,region.planet_b)),
        length(sub(region.planet_b,region.planet_c)),length(sub(region.planet_c,region.planet_a))});
    const double step=longest/main_side_divisions;
    const double min_x=std::min({corners[0].x,corners[1].x,corners[2].x});
    const double max_x=std::max({corners[0].x,corners[1].x,corners[2].x});
    const double min_y=std::min({corners[0].z,corners[1].z,corners[2].z});
    const double max_y=std::max({corners[0].z,corners[1].z,corners[2].z});
    const int width=static_cast<int>(std::floor((max_x-min_x)/step))+1;
    const int height=static_cast<int>(std::floor((max_y-min_y)/step))+1;
    std::vector<int> grid(static_cast<std::size_t>(width)*height,-1);
    const auto sample_index = [n](int i,int j) { return i*(n+1)-i*(i-1)/2+j; };
    const auto sampled_height = [&](double bary_b,double bary_c) {
        const double qb=std::clamp(bary_b*n,0.0,static_cast<double>(n));
        const double qc=std::clamp(bary_c*n,0.0,static_cast<double>(n));
        int i=std::min(n-1,static_cast<int>(std::floor(qb)));
        int j=std::min(n-i-1,static_cast<int>(std::floor(qc)));
        const double fi=qb-i, fj=qc-j;
        if (fi+fj<=1.0 || i+j==n-1)
            return (1-fi-fj)*region.height_samples[sample_index(i,j)].bump_height+
                fi*region.height_samples[sample_index(i+1,j)].bump_height+
                fj*region.height_samples[sample_index(i,j+1)].bump_height;
        return (1-fj)*region.height_samples[sample_index(i+1,j)].bump_height+
            (1-fi)*region.height_samples[sample_index(i,j+1)].bump_height+
            (fi+fj-1)*region.height_samples[sample_index(i+1,j+1)].bump_height;
    };
    const double sea_level = (region.planet && region.planet->config.surface_sea_level > 0.0)
        ? region.planet->config.surface_sea_level
        : capitalist::SEA_LEVEL_BUMP;
    const double inv_denom = 1.0 / denominator;
    const std::size_t est_verts = static_cast<std::size_t>(width) * height / 2 + width;
    mesh.vertices.reserve(est_verts);
    mesh.height_factors.reserve(est_verts);
    for (int y=0;y<height;++y)
        for (int x=0;x<width;++x)
        {
            const double px=min_x+x*step,py=min_y+y*step;
            const double ba=((corners[1].z-corners[2].z)*(px-corners[2].x)+
                (corners[2].x-corners[1].x)*(py-corners[2].z))*inv_denom;
            const double bb=((corners[2].z-corners[0].z)*(px-corners[2].x)+
                (corners[0].x-corners[2].x)*(py-corners[2].z))*inv_denom;
            const double bc=1.0-ba-bb;
            if (ba<-1e-9 || bb<-1e-9 || bc<-1e-9) continue;
            const double bump=sampled_height(bb,bc);
            const double curvature=ba*corners[0].y+bb*corners[1].y+bc*corners[2].y;
            const double elevation=(bump-sea_level)*height_range_m;
            grid[static_cast<std::size_t>(y)*width+x]=static_cast<int>(mesh.vertices.size());
            mesh.vertices.push_back({px*1000.0,curvature*1000.0+elevation,-py*1000.0});
            mesh.height_factors.push_back(bump);
        }
    mesh.indices.reserve(mesh.vertices.size() * 6);
    for (int y=0;y<height-1;++y)
        for (int x=0;x<width-1;++x)
        {
            const int a=grid[static_cast<std::size_t>(y)*width+x];
            const int b=grid[static_cast<std::size_t>(y)*width+x+1];
            const int c=grid[static_cast<std::size_t>(y+1)*width+x];
            const int d=grid[static_cast<std::size_t>(y+1)*width+x+1];
            if (a>=0 && b>=0 && c>=0 && d>=0)
                mesh.indices.insert(mesh.indices.end(),{a,c,b,b,c,d});
        }
    return mesh;
}

inline RegionErodedMesh build_region_terrain_eroded(
    const RegionData& region,
    const ErodedRegionField& field,
    int main_side_divisions = 720,
    int bake_map_res = 512)
{
    RegionErodedMesh out;
    if (!field.valid || main_side_divisions < 8 || main_side_divisions > 2000) return out;
    (void)region;

    out.edge_cells_10m = field.edge_cells_10m;
    const double step_km = field.longest_km / static_cast<double>(main_side_divisions);
    const double span_x = std::max(1e-6, field.max_x_km - field.min_x_km);
    const double span_y = std::max(1e-6, field.max_y_km - field.min_y_km);
    const int width = static_cast<int>(std::floor(span_x / step_km)) + 1;
    const int height = static_cast<int>(std::floor(span_y / step_km)) + 1;
    if (width < 2 || height < 2) return out;

    const auto& corners = field.corners;
    const double inv_denom = 1.0 / field.denominator;
    const double bary_ax = (corners[1].z - corners[2].z) * inv_denom;
    const double bary_ay = (corners[2].x - corners[1].x) * inv_denom;
    const double bary_bx = (corners[2].z - corners[0].z) * inv_denom;
    const double bary_by = (corners[0].x - corners[2].x) * inv_denom;
    std::vector<int> grid(static_cast<std::size_t>(width) * height, -1);

    // Pass A: identify in-triangle vertices sequentially to preserve exact deterministic vertex/index ordering
    struct GridVertCoord { double px_km; double py_km; float u; float v; };
    std::vector<GridVertCoord> vert_coords;
    vert_coords.reserve(static_cast<std::size_t>(width) * height / 2 + width);

    for (int y = 0; y < height; ++y)
    {
        const double py_km = field.min_y_km + y * step_km;
        const double dy = py_km - corners[2].z;
        const float v = static_cast<float>(std::clamp((py_km - field.min_y_km) * field.inv_span_y, 0.0, 1.0));
        const std::size_t row_off = static_cast<std::size_t>(y) * width;
        for (int x = 0; x < width; ++x)
        {
            const double px_km = field.min_x_km + x * step_km;
            const double dx = px_km - corners[2].x;
            const double ba = bary_ax * dx + bary_ay * dy;
            const double bb = bary_bx * dx + bary_by * dy;
            const double bc = 1.0 - ba - bb;
            if (ba < -1e-9 || bb < -1e-9 || bc < -1e-9) continue;

            grid[row_off + x] = static_cast<int>(vert_coords.size());
            const float u = static_cast<float>(std::clamp((px_km - field.min_x_km) * field.inv_span_x, 0.0, 1.0));
            vert_coords.push_back({ px_km, py_km, u, v });
        }
    }

    const std::size_t vcount = vert_coords.size();
    out.mesh.vertices.resize(vcount);
    out.mesh.height_factors.resize(vcount);
    out.uv_x.resize(vcount);
    out.uv_y.resize(vcount);
    out.deposition.resize(vcount);
    out.flow.resize(vcount);
    out.slope.assign(vcount, 0);

    // Pass B: evaluate the 8-octave eroded 10m field in parallel across all vertices
    capitalist::parallel_for_dynamic(vcount, 1024, [&](auto& next_chunk) {
    while (true)
    {
        const auto [i_begin, i_end] = next_chunk();
        if (i_begin >= i_end) break;
        for (std::size_t idx = i_begin; idx < i_end; ++idx)
        {
            const auto& vc = vert_coords[idx];
            const double x_m = vc.px_km * 1000.0;
            const double z_m = -vc.py_km * 1000.0;
            const RegionTerrainSample s = field.sample_at_m(x_m, z_m, false);

            out.mesh.vertices[idx] = { x_m, s.y_m, z_m };
            out.mesh.height_factors[idx] = s.bump;
            out.uv_x[idx] = vc.u;
            out.uv_y[idx] = vc.v;
            out.deposition[idx] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.deposition * 255.0)), 0, 255));
            out.flow[idx] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.flow * 255.0)), 0, 255));
        }
    }
    });

    out.mesh.normals.assign(vcount, { 0.0, 0.0, 0.0 });
    out.mesh.indices.reserve(vcount * 6);
    for (int y = 0; y < height - 1; ++y)
    {
        for (int x = 0; x < width - 1; ++x)
        {
            const int a = grid[static_cast<std::size_t>(y) * width + x];
            const int b = grid[static_cast<std::size_t>(y) * width + x + 1];
            const int c = grid[static_cast<std::size_t>(y + 1) * width + x];
            const int d = grid[static_cast<std::size_t>(y + 1) * width + x + 1];
            if (a < 0 || b < 0 || c < 0 || d < 0) continue;

            out.mesh.indices.insert(out.mesh.indices.end(), { a, c, b, b, c, d });

            auto accum = [&](int i0, int i1, int i2) {
                const auto& p0 = out.mesh.vertices[i0];
                const auto& p1 = out.mesh.vertices[i1];
                const auto& p2 = out.mesh.vertices[i2];
                const double e1x = p1.x - p0.x, e1y = p1.y - p0.y, e1z = p1.z - p0.z;
                const double e2x = p2.x - p0.x, e2y = p2.y - p0.y, e2z = p2.z - p0.z;
                // Match RegionTerrainPreview winding: (b_orig - a) x (c_orig - a) points +Y
                const double nx = e2y * e1z - e2z * e1y;
                const double ny = e2z * e1x - e2x * e1z;
                const double nz = e2x * e1y - e2y * e1x;
                out.mesh.normals[i0].x += nx; out.mesh.normals[i0].y += ny; out.mesh.normals[i0].z += nz;
                out.mesh.normals[i1].x += nx; out.mesh.normals[i1].y += ny; out.mesh.normals[i1].z += nz;
                out.mesh.normals[i2].x += nx; out.mesh.normals[i2].y += ny; out.mesh.normals[i2].z += nz;
            };
            accum(a, c, b);
            accum(b, c, d);
        }
    }

    capitalist::parallel_for_range(vcount, 4096, [&](std::size_t i_begin, std::size_t i_end) {
    for (std::size_t i = i_begin; i < i_end; ++i)
    {
        auto& nm = out.mesh.normals[i];
        const double l = std::sqrt(nm.x * nm.x + nm.y * nm.y + nm.z * nm.z);
        if (l > 1e-6) { const double inv_l = 1.0 / l; nm.x *= inv_l; nm.y *= inv_l; nm.z *= inv_l; }
        else { nm = { 0.0, 1.0, 0.0 }; }
        const double slp = std::sqrt(std::max(0.0, 1.0 - nm.y * nm.y)) / std::max(0.15, std::abs(nm.y));
        out.slope[i] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(slp * (255.0 / 1.5))), 0, 255));
    }
    });

    // Bake high-detail bbox-aligned normal & erosion maps in parallel
    if (bake_map_res >= 64 && bake_map_res <= 1024)
    {
        out.map_res = bake_map_res;
        const std::size_t px_count = static_cast<std::size_t>(bake_map_res) * bake_map_res;
        out.normal_rgb.assign(px_count * 3, 128);
        out.erosion_rgba.assign(px_count * 4, 0);

        const double inv_res_m1 = 1.0 / static_cast<double>(bake_map_res - 1);
        const double dx_m = (span_x * 1000.0) * inv_res_m1;
        const double dz_m = (span_y * 1000.0) * inv_res_m1;
        std::vector<float> y_grid(px_count, 0.0f);

        capitalist::parallel_for_dynamic(static_cast<std::size_t>(bake_map_res), 16, [&](auto& next_chunk) {
        while (true)
        {
        const auto [y_begin, y_end] = next_chunk();
        if (y_begin >= y_end) break;
        for (int my = static_cast<int>(y_begin); my < static_cast<int>(y_end); ++my)
        {
            const double py_km = field.min_y_km + (static_cast<double>(my) * inv_res_m1) * span_y;
            const double z_m = -py_km * 1000.0;
            const std::size_t row_base = static_cast<std::size_t>(my) * bake_map_res;
            for (int mx = 0; mx < bake_map_res; ++mx)
            {
                const double px_km = field.min_x_km + (static_cast<double>(mx) * inv_res_m1) * span_x;
                const double x_m = px_km * 1000.0;
                const RegionTerrainSample s = field.sample_at_m(x_m, z_m, false);
                const std::size_t idx = row_base + mx;
                y_grid[idx] = static_cast<float>(s.y_m);

                const uint8_t dep_b = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.deposition * 255.0)), 0, 255));
                const uint8_t flow_b = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(s.flow * 255.0)), 0, 255));
                const uint8_t land_b = (s.bump >= field.sea_level) ? 255u : 0u;
                out.erosion_rgba[idx * 4 + 0] = dep_b;
                out.erosion_rgba[idx * 4 + 1] = flow_b;
                out.erosion_rgba[idx * 4 + 2] = 0;
                out.erosion_rgba[idx * 4 + 3] = land_b;
            }
        }
        }
        });

        capitalist::parallel_for_range(static_cast<std::size_t>(bake_map_res), 32, [&](std::size_t y_begin, std::size_t y_end) {
        for (int my = static_cast<int>(y_begin); my < static_cast<int>(y_end); ++my)
        {
            const int y0 = std::max(0, my - 1);
            const int y1 = std::min(bake_map_res - 1, my + 1);
            const double inv_z_step = 1.0 / std::max(1.0, (y1 - y0) * dz_m);
            const std::size_t row_base = static_cast<std::size_t>(my) * bake_map_res;
            for (int mx = 0; mx < bake_map_res; ++mx)
            {
                const int x0 = std::max(0, mx - 1);
                const int x1 = std::min(bake_map_res - 1, mx + 1);
                const double inv_x_step = 1.0 / std::max(1.0, (x1 - x0) * dx_m);

                // Note: my increases with +py_km (which is -Z in Godot)
                const double d_dx = (static_cast<double>(y_grid[row_base + x1]) -
                                     static_cast<double>(y_grid[row_base + x0])) * inv_x_step;
                const double d_dz = (static_cast<double>(y_grid[static_cast<std::size_t>(y0) * bake_map_res + mx]) -
                                     static_cast<double>(y_grid[static_cast<std::size_t>(y1) * bake_map_res + mx])) * inv_z_step;
                const double nx = -d_dx;
                const double ny = 1.0;
                const double nz = -d_dz;
                const double inv = 1.0 / std::sqrt(nx * nx + ny * ny + nz * nz);
                const std::size_t idx = row_base + mx;
                out.normal_rgb[idx * 3 + 0] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nx * inv * 0.5 + 0.5) * 255.0)), 0, 255));
                out.normal_rgb[idx * 3 + 1] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((ny * inv * 0.5 + 0.5) * 255.0)), 0, 255));
                out.normal_rgb[idx * 3 + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * inv * 0.5 + 0.5) * 255.0)), 0, 255));

                const double slp = std::sqrt(d_dx * d_dx + d_dz * d_dz);
                out.erosion_rgba[idx * 4 + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(slp * (255.0 / 1.2))), 0, 255));
            }
        }
        });
    }

    return out;
}
}
