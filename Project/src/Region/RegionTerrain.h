#pragma once
#include "src/simulation/SimulationTypes.h"
#include <algorithm>
#include <cmath>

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
    double min_bump=1.0,max_bump=0.0;
    for (const auto& sample:region.height_samples)
    {
        min_bump=std::min(min_bump,sample.bump_height);
        max_bump=std::max(max_bump,sample.bump_height);
    }
    for (int y=0;y<height;++y)
        for (int x=0;x<width;++x)
        {
            const double px=min_x+x*step,py=min_y+y*step;
            const double ba=((corners[1].z-corners[2].z)*(px-corners[2].x)+
                (corners[2].x-corners[1].x)*(py-corners[2].z))/denominator;
            const double bb=((corners[2].z-corners[0].z)*(px-corners[2].x)+
                (corners[0].x-corners[2].x)*(py-corners[2].z))/denominator;
            const double bc=1.0-ba-bb;
            if (ba<-1e-9 || bb<-1e-9 || bc<-1e-9) continue;
            const double bump=sampled_height(bb,bc);
            const double curvature=ba*corners[0].y+bb*corners[1].y+bc*corners[2].y;
            const double sea_level=(region.planet && region.planet->config.surface_sea_level > 0.0)
                ? region.planet->config.surface_sea_level
                : capitalist::SEA_LEVEL_BUMP;
            const double elevation=(bump-sea_level)*height_range_m;
            grid[static_cast<std::size_t>(y)*width+x]=static_cast<int>(mesh.vertices.size());
            mesh.vertices.push_back({px*1000.0,curvature*1000.0+elevation,-py*1000.0});
            mesh.height_factors.push_back(bump);
        }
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
}
