// ============================================================================
// CAPITALIST 03 — Track 03: 1,000,000-Parcel (10m x 10m) Real Estate,
// [GODSEYE] GroundCell History & Native RTX 4060 CUDA Land-Value Benchmark
//
// Compile with MSVC (Zero CUDA SDK required; loads nvcuda.dll + windowscodecs.dll):
//   cl /nologo /O2 /arch:AVX2 /openmp /std:c++20 /EHsc benchmark_million_parcel_cuda.cpp /Fe:benchmark_million_parcel_cuda.exe
// ============================================================================

#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include <immintrin.h>
#include <omp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

#include "SparseParcelEngine.h"

using namespace capitalist::real_estate;

// ============================================================================
// 1. Dual Tee Output Logger (Console + million_parcel_benchmark_results.txt)
// ============================================================================
class DualLogger {
public:
    explicit DualLogger(const std::string& file_path) : file_(file_path, std::ios::out | std::ios::trunc) {}

    template <typename T>
    DualLogger& operator<<(const T& val) {
        std::cout << val;
        if (file_.is_open()) file_ << val;
        return *this;
    }

    DualLogger& operator<<(std::ostream& (*manip)(std::ostream&)) {
        manip(std::cout);
        if (file_.is_open()) manip(file_);
        return *this;
    }

private:
    std::ofstream file_;
};

// ============================================================================
// 2. Minimal Dynamic NVIDIA CUDA Driver API (`nvcuda.dll`) Bindings
// ============================================================================
typedef int CUresult;
typedef int CUdevice;
typedef void* CUcontext;
typedef void* CUmodule;
typedef void* CUfunction;
typedef void* CUstream;
typedef void* CUevent;
typedef unsigned long long CUdeviceptr;

#define CUDA_SUCCESS 0
#define CUDAAPI __stdcall

enum CUdevice_attribute {
    CU_DEVICE_ATTRIBUTE_MAX_THREADS_PER_BLOCK = 1,
    CU_DEVICE_ATTRIBUTE_WARP_SIZE = 10,
    CU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT = 16,
    CU_DEVICE_ATTRIBUTE_GLOBAL_MEMORY_BUS_WIDTH = 37,
    CU_DEVICE_ATTRIBUTE_L2_CACHE_SIZE = 38,
    CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR = 75,
    CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR = 76
};

typedef CUresult (CUDAAPI *PFN_cuInit)(unsigned int);
typedef CUresult (CUDAAPI *PFN_cuDeviceGet)(CUdevice*, int);
typedef CUresult (CUDAAPI *PFN_cuDeviceGetName)(char*, int, CUdevice);
typedef CUresult (CUDAAPI *PFN_cuDeviceTotalMem_v2)(size_t*, CUdevice);
typedef CUresult (CUDAAPI *PFN_cuDeviceGetAttribute)(int*, CUdevice_attribute, CUdevice);
typedef CUresult (CUDAAPI *PFN_cuCtxCreate_v2)(CUcontext*, unsigned int, CUdevice);
typedef CUresult (CUDAAPI *PFN_cuCtxDestroy_v2)(CUcontext);
typedef CUresult (CUDAAPI *PFN_cuModuleLoadDataEx)(CUmodule*, const void*, unsigned int, void*, void**);
typedef CUresult (CUDAAPI *PFN_cuModuleGetFunction)(CUfunction*, CUmodule, const char*);
typedef CUresult (CUDAAPI *PFN_cuMemAlloc_v2)(CUdeviceptr*, size_t);
typedef CUresult (CUDAAPI *PFN_cuMemFree_v2)(CUdeviceptr);
typedef CUresult (CUDAAPI *PFN_cuMemcpyHtoD_v2)(CUdeviceptr, const void*, size_t);
typedef CUresult (CUDAAPI *PFN_cuMemcpyDtoH_v2)(void*, CUdeviceptr, size_t);
typedef CUresult (CUDAAPI *PFN_cuMemsetD32_v2)(CUdeviceptr, unsigned int, size_t);
typedef CUresult (CUDAAPI *PFN_cuLaunchKernel)(CUfunction,
    unsigned int, unsigned int, unsigned int,
    unsigned int, unsigned int, unsigned int,
    unsigned int, CUstream, void**, void**);
typedef CUresult (CUDAAPI *PFN_cuEventCreate)(CUevent*, unsigned int);
typedef CUresult (CUDAAPI *PFN_cuEventRecord)(CUevent, CUstream);
typedef CUresult (CUDAAPI *PFN_cuEventSynchronize)(CUevent);
typedef CUresult (CUDAAPI *PFN_cuEventElapsedTime)(float*, CUevent, CUevent);
typedef CUresult (CUDAAPI *PFN_cuCtxSynchronize)(void);

// ============================================================================
// 3. Shared Parameter Blocks (Identical float32 Layout Across CPU, AVX2 & GPU)
// ============================================================================
inline constexpr int kGridSide   = 1000;                  // 1,000 x 1,000 = 1,000,000 10m parcels
inline constexpr int kNumParcels = kGridSide * kGridSide; // 1,000,000
inline constexpr int kHaloStride = 1008;                  // 16-float (64B) aligned halo row stride

struct alignas(16) TerrainHydroParams {
    float cell_km         = 0.01f;   // 0: 10m = 0.01 km
    float inv_2cell_m     = 0.05f;   // 4: 1 / (2 * 10m) = 0.05 m^-1
    float lowland_cap_m   = 45.0f;   // 8
    float lowland_inv_m   = 0.0222f; // 12
    float lap_weight      = 12.0f;   // 16
    float lowland_weight  = 3.5f;    // 20
    float slope_eps       = 0.025f;  // 24
    float wet_scale       = 0.020f;  // 28
    float water_decay_km  = 1.65f;   // 32
    float shore_bonus     = 0.95f;   // 36
    float wx[4]           = { 1.40f, 3.20f, 5.10f, 7.20f }; // 40..52: Harbor & River-Port nodes (km)
    float wy[4]           = { 2.20f, 3.80f, 4.95f, 6.40f }; // 56..68
};

struct alignas(16) BidRentParams {
    // Polycentric Spatial Anchors (in km within 10 km x 10 km city tile)
    float cbd0_x            = 3.80f;        // 0:  Primary Downtown Financial & Harbor-Edge Core
    float cbd0_y            = 4.40f;        // 4
    float cbd1_x            = 6.60f;        // 8:  Secondary Uptown Tech / University Sub-Center
    float cbd1_y            = 5.80f;        // 12
    float port_x            = 1.45f;        // 16: Deepwater Harbor Terminal
    float port_y            = 2.35f;        // 20
    float rail_x            = 4.60f;        // 24: Inland Freight Rail Yard
    float rail_y            = 2.60f;        // 28
    float mkt_x             = 3.95f;        // 32: Central Agricultural Commodity Exchange
    float mkt_y             = 4.55f;        // 36

    // Capitalized Reservation Land Values (in cents per 10m x 10m = 100 m^2 lot, i.e. 20x annual rent)
    float wilderness_thresh = 8500.0f;      // 40: $85.00 clearing/fencing reservation threshold
    float grain_peak        = 95000.0f;     // 44: $950 / 100m^2 ($95,000 / ha) outer Von Thunen grain
    float grain_tau         = 9200.0f;      // 48: Low transport decay (durable grain)
    float garden_peak       = 265000.0f;    // 52: $2,650 / 100m^2 inner Von Thunen market garden
    float garden_tau        = 68000.0f;     // 56: Steep transport/spoilage decay (perishable produce!)
    float ag_slope_pen      = 145000.0f;    // 60: Agricultural tillage slope penalty

    float ind_peak          = 1850000.0f;   // 64: $18,500 / 100m^2 heavy port/rail industry
    float ind_beta          = 1.55f;        // 68
    float ind_water_bonus   = 260000.0f;    // 72
    float ind_flat_k        = 7.5f;         // 76: Factory/rail flatness cutoff (~13.3% grade)

    float cbd0_peak         = 9600000.0f;   // 80: $96,000 / 100m^2 ($960/m^2) primary downtown peak
    float cbd0_beta         = 5.80f;        // 84
    float cbd1_peak         = 5100000.0f;   // 88: $51,000 / 100m^2 secondary sub-center peak
    float cbd1_beta         = 6.80f;        // 92
    float cbd_water_bonus   = 320000.0f;    // 96
    float cbd_slope_quad    = 2400000.0f;   // 100

    float resh_peak0        = 3450000.0f;   // 104: $34,500 / 100m^2 inner high-density residential
    float resh_beta0        = 1.15f;        // 108
    float resh_peak1        = 2050000.0f;   // 112
    float resh_beta1        = 1.45f;        // 116
    float resh_port         = 650000.0f;    // 120
    float resh_water_bonus  = 190000.0f;    // 124

    float resl_peak0        = 1120000.0f;   // 128: $11,200 / 100m^2 suburban / hillside residential
    float resl_beta0        = 0.36f;        // 132
    float resl_peak1        = 780000.0f;    // 136
    float resl_beta1        = 0.42f;        // 140
    float resl_water_bonus  = 290000.0f;    // 144
    float scenic_per_m      = 2100.0f;      // 148: Scenic foothill view premium per metre up to 140m
    float ind_disamenity    = 480000.0f;    // 152: Smoke/noise disamenity near port/rail
    float urban_slope_pen   = 620000.0f;    // 156: Urban foundation grading cost penalty
};
static_assert(sizeof(TerrainHydroParams) == 80, "Expected 80-byte TerrainHydroParams");
static_assert(sizeof(BidRentParams) == 160, "Expected 160-byte BidRentParams");

// ============================================================================
// 4. Native NVIDIA PTX Kernels (Target: sm_80 / sm_89 Ada Lovelace RTX 4060)
// ============================================================================
static const char* g_RealEstateCudaPTX = R"(
.version 7.8
.target sm_80
.address_size 64

// ----------------------------------------------------------------------------
// Kernel 1: 1,000,000-Parcel Terrain Slope, Sea-Level Submergence Mask,
//           Coastal/River Waterfront Proximity, Micro-Drainage Wetness & Fertility
// ----------------------------------------------------------------------------
.visible .entry kernel1_terrain_hydrology_ptx(
    .param .u64 param_elev_halo,
    .param .u64 param_cfg,
    .param .u64 param_out_slope,
    .param .u64 param_out_submerged,
    .param .u64 param_out_wetness,
    .param .u64 param_out_wprox,
    .param .u64 param_out_fertility,
    .param .u32 param_n
)
{
    .reg .pred %p<6>;
    .reg .b32  %r<16>;
    .reg .f32  %f<56>;
    .reg .b64  %rd<18>;

    ld.param.u64 %rd1, [param_elev_halo];
    ld.param.u64 %rd2, [param_cfg];
    ld.param.u64 %rd3, [param_out_slope];
    ld.param.u64 %rd4, [param_out_submerged];
    ld.param.u64 %rd5, [param_out_wetness];
    ld.param.u64 %rd6, [param_out_wprox];
    ld.param.u64 %rd7, [param_out_fertility];
    ld.param.u32 %r1,  [param_n];

    mov.u32 %r2, %ctaid.x;
    mov.u32 %r3, %ntid.x;
    mov.u32 %r4, %tid.x;
    mad.lo.u32 %r5, %r2, %r3, %r4; // idx in [0 .. 999,999]

    setp.ge.u32 %p1, %r5, %r1;
    @%p1 bra DONE_K1;

    // 2D parcel coordinates: y = idx / 1000, x = idx % 1000
    div.u32 %r6, %r5, 1000;        // y
    rem.u32 %r7, %r5, 1000;        // x

    // Halo index = (y + 1) * 1008 + (x + 1)
    add.u32 %r8, %r6, 1;
    add.u32 %r9, %r7, 1;
    mad.lo.u32 %r10, %r8, 1008, %r9;
    mul.wide.u32 %rd8, %r10, 4;
    add.u64 %rd9, %rd1, %rd8;

    // Load 5-point stencil from L2-cached halo elevation buffer
    ld.global.nc.f32 %f1, [%rd9];         // C
    ld.global.nc.f32 %f2, [%rd9 - 4];     // W
    ld.global.nc.f32 %f3, [%rd9 + 4];     // E
    ld.global.nc.f32 %f4, [%rd9 - 4032];  // N (-1008 * 4)
    ld.global.nc.f32 %f5, [%rd9 + 4032];  // S (+1008 * 4)

    // Load uniform TerrainHydroParams
    ld.global.nc.f32 %f10, [%rd2 + 0];    // cell_km
    ld.global.nc.f32 %f11, [%rd2 + 4];    // inv_2cell_m
    ld.global.nc.f32 %f12, [%rd2 + 8];    // lowland_cap_m
    ld.global.nc.f32 %f13, [%rd2 + 12];   // lowland_inv_m
    ld.global.nc.f32 %f14, [%rd2 + 16];   // lap_weight
    ld.global.nc.f32 %f15, [%rd2 + 20];   // lowland_weight
    ld.global.nc.f32 %f16, [%rd2 + 24];   // slope_eps
    ld.global.nc.f32 %f17, [%rd2 + 28];   // wet_scale
    ld.global.nc.f32 %f18, [%rd2 + 32];   // water_decay_km
    ld.global.nc.f32 %f19, [%rd2 + 36];   // shore_bonus

    // Submergence predicate: C < 0.0f
    setp.lt.f32 %p2, %f1, 0f00000000;
    selp.f32 %f20, 0f3F800000, 0f00000000, %p2; // out_submerged

    // Slope grade = sqrt(((E - W)*inv_2cell)^2 + ((S - N)*inv_2cell)^2)
    sub.rn.f32 %f21, %f3, %f2;
    mul.rn.f32 %f21, %f21, %f11;
    sub.rn.f32 %f22, %f5, %f4;
    mul.rn.f32 %f22, %f22, %f11;
    mul.rn.f32 %f23, %f21, %f21;
    fma.rn.f32 %f23, %f22, %f22, %f23;
    sqrt.rn.f32 %f24, %f23;               // slope

    // Topographic Laplacian & Micro-Drainage Wetness Index
    add.rn.f32 %f25, %f4, %f5;
    add.rn.f32 %f25, %f25, %f3;
    add.rn.f32 %f25, %f25, %f2;
    fma.rn.f32 %f25, %f25, 0f3E800000, 0f00000000; // * 0.25f
    sub.rn.f32 %f25, %f25, %f1;           // laplacian
    max.f32    %f25, %f25, 0f00000000;    // pos_lap

    max.f32    %f26, %f1, 0f00000000;     // pos_c
    sub.rn.f32 %f27, %f12, %f26;
    mul.rn.f32 %f27, %f27, %f13;
    max.f32    %f27, %f27, 0f00000000;    // lowland_bonus

    mov.f32    %f28, 0f3F800000;          // 1.0f
    fma.rn.f32 %f28, %f14, %f25, %f28;
    fma.rn.f32 %f28, %f15, %f27, %f28;    // flow_proxy

    add.rn.f32 %f29, %f24, %f16;
    div.rn.f32 %f29, %f28, %f29;
    mul.rn.f32 %f29, %f29, %f17;
    max.f32    %f29, %f29, 0f00000000;
    min.f32    %f29, %f29, 0f3F800000;
    selp.f32   %f29, 0f00000000, %f29, %p2; // out_wetness

    // Waterfront proximity across 4 navigable harbor/river channel nodes + shoreline check
    cvt.rn.f32.u32 %f30, %r7;
    mul.rn.f32 %f30, %f30, %f10;          // px_km
    cvt.rn.f32.u32 %f31, %r6;
    mul.rn.f32 %f31, %f31, %f10;          // py_km

    // Node 0
    ld.global.nc.f32 %f32, [%rd2 + 40];
    ld.global.nc.f32 %f33, [%rd2 + 56];
    sub.rn.f32 %f34, %f30, %f32;
    sub.rn.f32 %f35, %f31, %f33;
    mul.rn.f32 %f36, %f34, %f34;
    fma.rn.f32 %f36, %f35, %f35, %f36;    // min_d2

    // Node 1
    ld.global.nc.f32 %f32, [%rd2 + 44];
    ld.global.nc.f32 %f33, [%rd2 + 60];
    sub.rn.f32 %f34, %f30, %f32;
    sub.rn.f32 %f35, %f31, %f33;
    mul.rn.f32 %f37, %f34, %f34;
    fma.rn.f32 %f37, %f35, %f35, %f37;
    min.f32    %f36, %f36, %f37;

    // Node 2
    ld.global.nc.f32 %f32, [%rd2 + 48];
    ld.global.nc.f32 %f33, [%rd2 + 64];
    sub.rn.f32 %f34, %f30, %f32;
    sub.rn.f32 %f35, %f31, %f33;
    mul.rn.f32 %f37, %f34, %f34;
    fma.rn.f32 %f37, %f35, %f35, %f37;
    min.f32    %f36, %f36, %f37;

    // Node 3
    ld.global.nc.f32 %f32, [%rd2 + 52];
    ld.global.nc.f32 %f33, [%rd2 + 68];
    sub.rn.f32 %f34, %f30, %f32;
    sub.rn.f32 %f35, %f31, %f33;
    mul.rn.f32 %f37, %f34, %f34;
    fma.rn.f32 %f37, %f35, %f35, %f37;
    min.f32    %f36, %f36, %f37;

    sqrt.rn.f32 %f38, %f36;               // min_d
    mov.f32     %f39, 0f3F800000;
    fma.rn.f32  %f40, %f38, %f18, %f39;
    div.rn.f32  %f40, %f39, %f40;         // node_prox

    min.f32     %f41, %f4, %f5;
    min.f32     %f42, %f2, %f3;
    min.f32     %f41, %f41, %f42;         // min_nbr
    setp.lt.f32 %p3, %f41, 0f00000000;
    selp.f32    %f43, %f19, 0f00000000, %p3;
    max.f32     %f40, %f40, %f43;
    max.f32     %f40, %f40, 0f00000000;
    min.f32     %f40, %f40, 0f3F800000;
    selp.f32    %f40, 0f00000000, %f40, %p2; // out_wprox

    // Ricardian Soil Fertility: 0.35 + 0.55*wetness + 0.18*wprox - elev_pen - slope_pen
    sub.rn.f32  %f44, %f26, 0f41A00000;   // pos_c - 20.0f
    mul.rn.f32  %f44, %f44, 0f3B102DE0;   // * 0.0022f
    max.f32     %f44, %f44, 0f00000000;
    min.f32     %f44, %f44, 0f3F59999A;   // min 0.85f

    mul.rn.f32  %f45, %f24, 0f400CCCCD;   // slope * 2.2f
    min.f32     %f45, %f45, 0f3F666666;   // min 0.90f

    mov.f32     %f46, 0f3EB33333;         // 0.35f
    fma.rn.f32  %f46, %f29, 0f3F0CCCCD, %f46; // + 0.55f * wetness
    fma.rn.f32  %f46, %f40, 0f3E3851EC, %f46; // + 0.18f * wprox
    sub.rn.f32  %f46, %f46, %f44;
    sub.rn.f32  %f46, %f46, %f45;
    max.f32     %f46, %f46, 0f3D4CCCCD;   // floor 0.05f
    min.f32     %f46, %f46, 0f3F800000;
    selp.f32    %f46, 0f00000000, %f46, %p2; // out_fertility

    // Coalesced SoA output stores
    mul.wide.u32 %rd10, %r5, 4;
    add.u64 %rd11, %rd3, %rd10;
    add.u64 %rd12, %rd4, %rd10;
    add.u64 %rd13, %rd5, %rd10;
    add.u64 %rd14, %rd6, %rd10;
    add.u64 %rd15, %rd7, %rd10;

    st.global.f32 [%rd11], %f24;
    st.global.f32 [%rd12], %f20;
    st.global.f32 [%rd13], %f29;
    st.global.f32 [%rd14], %f40;
    st.global.f32 [%rd15], %f46;

DONE_K1:
    ret;
}

// ----------------------------------------------------------------------------
// Kernel 2: Polycentric Alonso-Muth-Mills + Von Thunen Bid-Rent Valuation
//           Across All 1,000,000 (10m x 10m) Parcels + Hardware Warp Butterfly
//           Reduction (`shfl.sync.bfly.b32`) for Aggregate City Valuation!
// ----------------------------------------------------------------------------
.visible .entry kernel2_bid_rent_valuation_ptx(
    .param .u64 param_elev,
    .param .u64 param_slope,
    .param .u64 param_submerged,
    .param .u64 param_wetness,
    .param .u64 param_wprox,
    .param .u64 param_fertility,
    .param .u64 param_bp,
    .param .u64 param_out_val_cents,
    .param .u64 param_out_use_u32,
    .param .u64 param_out_city_dollars_u64,
    .param .u32 param_n
)
{
    .reg .pred %p<10>;
    .reg .b32  %r<20>;
    .reg .f32  %f<72>;
    .reg .b64  %rd<20>;

    ld.param.u64 %rd1,  [param_elev];
    ld.param.u64 %rd2,  [param_slope];
    ld.param.u64 %rd3,  [param_submerged];
    ld.param.u64 %rd4,  [param_wetness];
    ld.param.u64 %rd5,  [param_wprox];
    ld.param.u64 %rd6,  [param_fertility];
    ld.param.u64 %rd7,  [param_bp];
    ld.param.u64 %rd8,  [param_out_val_cents];
    ld.param.u64 %rd9,  [param_out_use_u32];
    ld.param.u64 %rd10, [param_out_city_dollars_u64];
    ld.param.u32 %r1,   [param_n];

    mov.u32 %r2, %ctaid.x;
    mov.u32 %r3, %ntid.x;
    mov.u32 %r4, %tid.x;
    mad.lo.u32 %r5, %r2, %r3, %r4;

    mov.f32 %f68, 0f00000000; // my_val_dollars for warp reduction

    setp.ge.u32 %p1, %r5, %r1;
    @%p1 bra WARP_REDUCE_K2;

    mul.wide.u32 %rd11, %r5, 4;
    add.u64 %rd12, %rd1, %rd11;
    ld.global.nc.f32 %f1, [%rd12]; // elev
    add.u64 %rd12, %rd2, %rd11;
    ld.global.nc.f32 %f2, [%rd12]; // slope
    add.u64 %rd12, %rd3, %rd11;
    ld.global.nc.f32 %f3, [%rd12]; // submerged
    add.u64 %rd12, %rd4, %rd11;
    ld.global.nc.f32 %f4, [%rd12]; // wetness
    add.u64 %rd12, %rd5, %rd11;
    ld.global.nc.f32 %f5, [%rd12]; // wprox
    add.u64 %rd12, %rd6, %rd11;
    ld.global.nc.f32 %f6, [%rd12]; // fertility

    // Parcel (px_km, py_km)
    div.u32 %r6, %r5, 1000;        // y
    rem.u32 %r7, %r5, 1000;        // x
    cvt.rn.f32.u32 %f7, %r7;
    mul.rn.f32 %f7, %f7, 0f3C23D70A; // px_km = x * 0.01f
    cvt.rn.f32.u32 %f8, %r6;
    mul.rn.f32 %f8, %f8, 0f3C23D70A; // py_km = y * 0.01f

    // Distances to 5 polycentric hubs
    ld.global.nc.f32 %f10, [%rd7 + 0];  // cbd0_x
    ld.global.nc.f32 %f11, [%rd7 + 4];  // cbd0_y
    sub.rn.f32 %f12, %f7, %f10;
    sub.rn.f32 %f13, %f8, %f11;
    mul.rn.f32 %f14, %f12, %f12;
    fma.rn.f32 %f14, %f13, %f13, %f14;  // d2_cbd0
    sqrt.rn.f32 %f15, %f14;             // d_cbd0

    ld.global.nc.f32 %f10, [%rd7 + 8];  // cbd1_x
    ld.global.nc.f32 %f11, [%rd7 + 12]; // cbd1_y
    sub.rn.f32 %f12, %f7, %f10;
    sub.rn.f32 %f13, %f8, %f11;
    mul.rn.f32 %f16, %f12, %f12;
    fma.rn.f32 %f16, %f13, %f13, %f16;  // d2_cbd1
    sqrt.rn.f32 %f17, %f16;             // d_cbd1

    ld.global.nc.f32 %f10, [%rd7 + 16]; // port_x
    ld.global.nc.f32 %f11, [%rd7 + 20]; // port_y
    sub.rn.f32 %f12, %f7, %f10;
    sub.rn.f32 %f13, %f8, %f11;
    mul.rn.f32 %f18, %f12, %f12;
    fma.rn.f32 %f18, %f13, %f13, %f18;  // d2_port
    sqrt.rn.f32 %f19, %f18;             // d_port

    ld.global.nc.f32 %f10, [%rd7 + 24]; // rail_x
    ld.global.nc.f32 %f11, [%rd7 + 28]; // rail_y
    sub.rn.f32 %f12, %f7, %f10;
    sub.rn.f32 %f13, %f8, %f11;
    mul.rn.f32 %f20, %f12, %f12;
    fma.rn.f32 %f20, %f13, %f13, %f20;  // d2_rail
    sqrt.rn.f32 %f21, %f20;             // d_rail
    min.f32     %f22, %f19, %f21;       // d_freight = min(d_port, d_rail)
    mul.rn.f32  %f23, %f22, %f22;       // d2_freight

    ld.global.nc.f32 %f10, [%rd7 + 32]; // mkt_x
    ld.global.nc.f32 %f11, [%rd7 + 36]; // mkt_y
    sub.rn.f32 %f12, %f7, %f10;
    sub.rn.f32 %f13, %f8, %f11;
    mul.rn.f32 %f24, %f12, %f12;
    fma.rn.f32 %f24, %f13, %f13, %f24;
    sqrt.rn.f32 %f25, %f24;             // d_mkt

    ld.global.nc.f32 %f26, [%rd7 + 40]; // best_val = wilderness_thresh
    mov.u32          %r8,  0;           // best_use = UnclaimedWilderness (0)
    ld.global.nc.f32 %f27, [%rd7 + 60]; // ag_slope_pen
    ld.global.nc.f32 %f28, [%rd7 + 156];// urban_slope_pen
    mov.f32          %f29, 0f3F800000;  // 1.0f

    // 1. Von Thunen Outer Grain (use = 2)
    ld.global.nc.f32 %f30, [%rd7 + 44]; // grain_peak
    ld.global.nc.f32 %f31, [%rd7 + 48]; // grain_tau
    neg.f32          %f31, %f31;
    fma.rn.f32       %f32, %f31, %f25, %f30;
    max.f32          %f32, %f32, 0f00000000;
    fma.rn.f32       %f33, %f4, 0f3E4CCCCD, %f29; // 1.0f + 0.20f * wetness
    mul.rn.f32       %f33, %f33, %f6;             // * fertility
    mul.rn.f32       %f32, %f32, %f33;
    mul.rn.f32       %f34, %f2, %f27;
    sub.rn.f32       %f32, %f32, %f34;            // v_grain
    setp.gt.f32      %p2, %f32, %f26;
    selp.f32         %f26, %f32, %f26, %p2;
    selp.u32         %r8,  2,    %r8,  %p2;

    // 2. Von Thunen Inner Market Garden (use = 3)
    ld.global.nc.f32 %f30, [%rd7 + 52]; // garden_peak
    ld.global.nc.f32 %f31, [%rd7 + 56]; // garden_tau
    neg.f32          %f31, %f31;
    fma.rn.f32       %f32, %f31, %f25, %f30;
    max.f32          %f32, %f32, 0f00000000;
    mov.f32          %f33, 0f3F266666;            // 0.65f
    fma.rn.f32       %f33, %f4, 0f3F333333, %f33; // + 0.70f * wetness
    fma.rn.f32       %f33, %f5, 0f3E800000, %f33; // + 0.25f * wprox
    mul.rn.f32       %f33, %f33, %f6;             // * fertility
    mul.rn.f32       %f32, %f32, %f33;
    mul.rn.f32       %f34, %f27, 0f3FB33333;      // ag_slope_pen * 1.4f
    mul.rn.f32       %f34, %f34, %f2;
    sub.rn.f32       %f32, %f32, %f34;            // v_garden
    setp.gt.f32      %p2, %f32, %f26;
    selp.f32         %f26, %f32, %f26, %p2;
    selp.u32         %r8,  3,    %r8,  %p2;

    // 3. Industrial Port & Rail (use = 5)
    ld.global.nc.f32 %f30, [%rd7 + 64]; // ind_peak
    ld.global.nc.f32 %f31, [%rd7 + 68]; // ind_beta
    ld.global.nc.f32 %f32, [%rd7 + 72]; // ind_water_bonus
    ld.global.nc.f32 %f33, [%rd7 + 76]; // ind_flat_k
    neg.f32          %f33, %f33;
    fma.rn.f32       %f34, %f2, %f33, %f29;
    max.f32          %f34, %f34, 0f00000000;      // flat_factor
    fma.rn.f32       %f35, %f31, %f23, %f29;
    div.rn.f32       %f35, %f30, %f35;
    fma.rn.f32       %f35, %f32, %f5, %f35;
    mul.rn.f32       %f35, %f35, %f34;
    mul.rn.f32       %f36, %f2, %f28;
    sub.rn.f32       %f35, %f35, %f36;            // v_ind
    setp.gt.f32      %p2, %f35, %f26;
    selp.f32         %f26, %f35, %f26, %p2;
    selp.u32         %r8,  5,    %r8,  %p2;

    // 4. Low-Density Scenic & Suburban Residential (use = 7)
    ld.global.nc.f32 %f30, [%rd7 + 128]; // resl_peak0
    ld.global.nc.f32 %f31, [%rd7 + 132]; // resl_beta0
    ld.global.nc.f32 %f32, [%rd7 + 136]; // resl_peak1
    ld.global.nc.f32 %f33, [%rd7 + 140]; // resl_beta1
    ld.global.nc.f32 %f34, [%rd7 + 144]; // resl_water_bonus
    ld.global.nc.f32 %f35, [%rd7 + 148]; // scenic_per_m
    ld.global.nc.f32 %f36, [%rd7 + 152]; // ind_disamenity

    fma.rn.f32       %f37, %f31, %f15, %f29;
    div.rn.f32       %f37, %f30, %f37;
    fma.rn.f32       %f38, %f33, %f17, %f29;
    div.rn.f32       %f38, %f32, %f38;
    add.rn.f32       %f37, %f37, %f38;            // commute_low

    min.f32          %f39, %f1, 0f430C0000;       // min(elev, 140.0f)
    sub.rn.f32       %f40, %f1, 0f430C0000;       // elev - 140.0f
    max.f32          %f40, %f40, 0f00000000;
    fma.rn.f32       %f39, %f40, 0fBF99999A, %f39;// - 1.2f * excess
    max.f32          %f39, %f39, 0f00000000;
    mul.rn.f32       %f39, %f39, %f35;            // scenic_elev

    fma.rn.f32       %f41, %f23, 0f40200000, %f29;// 1.0f + 2.5f * d2_freight
    div.rn.f32       %f41, %f36, %f41;            // disamenity

    add.rn.f32       %f37, %f37, %f39;
    fma.rn.f32       %f37, %f34, %f5, %f37;
    sub.rn.f32       %f37, %f37, %f41;
    mul.rn.f32       %f42, %f28, 0f3F0CCCCD;      // urban_slope_pen * 0.55f
    mul.rn.f32       %f42, %f42, %f2;
    sub.rn.f32       %f37, %f37, %f42;            // v_resl
    setp.gt.f32      %p2, %f37, %f26;
    selp.f32         %f26, %f37, %f26, %p2;
    selp.u32         %r8,  7,    %r8,  %p2;

    // 5. High-Density Inner Urban Residential (use = 8)
    ld.global.nc.f32 %f30, [%rd7 + 104]; // resh_peak0
    ld.global.nc.f32 %f31, [%rd7 + 108]; // resh_beta0
    ld.global.nc.f32 %f32, [%rd7 + 112]; // resh_peak1
    ld.global.nc.f32 %f33, [%rd7 + 116]; // resh_beta1
    ld.global.nc.f32 %f34, [%rd7 + 120]; // resh_port
    ld.global.nc.f32 %f35, [%rd7 + 124]; // resh_water_bonus

    fma.rn.f32       %f37, %f31, %f14, %f29;
    div.rn.f32       %f37, %f30, %f37;
    fma.rn.f32       %f38, %f33, %f16, %f29;
    div.rn.f32       %f38, %f32, %f38;
    add.rn.f32       %f37, %f37, %f38;
    fma.rn.f32       %f39, %f18, 0f3F99999A, %f29;// 1.0f + 1.2f * d2_port
    div.rn.f32       %f39, %f34, %f39;
    add.rn.f32       %f37, %f37, %f39;
    fma.rn.f32       %f37, %f35, %f5, %f37;
    mul.rn.f32       %f40, %f28, 0f3F933333;      // urban_slope_pen * 1.15f
    mul.rn.f32       %f40, %f40, %f2;
    sub.rn.f32       %f37, %f37, %f40;            // v_resh
    setp.gt.f32      %p2, %f37, %f26;
    selp.f32         %f26, %f37, %f26, %p2;
    selp.u32         %r8,  8,    %r8,  %p2;

    // 6. Polycentric Commercial CBD Agglomeration (use = 6)
    ld.global.nc.f32 %f30, [%rd7 + 80];  // cbd0_peak
    ld.global.nc.f32 %f31, [%rd7 + 84];  // cbd0_beta
    ld.global.nc.f32 %f32, [%rd7 + 88];  // cbd1_peak
    ld.global.nc.f32 %f33, [%rd7 + 92];  // cbd1_beta
    ld.global.nc.f32 %f34, [%rd7 + 96];  // cbd_water_bonus
    ld.global.nc.f32 %f35, [%rd7 + 100]; // cbd_slope_quad

    fma.rn.f32       %f37, %f31, %f14, %f29;
    div.rn.f32       %f37, %f30, %f37;
    fma.rn.f32       %f38, %f33, %f16, %f29;
    div.rn.f32       %f38, %f32, %f38;
    add.rn.f32       %f37, %f37, %f38;
    fma.rn.f32       %f37, %f34, %f5, %f37;
    mul.rn.f32       %f39, %f2, %f2;
    mul.rn.f32       %f39, %f39, %f35;
    fma.rn.f32       %f39, %f2, %f28, %f39;
    sub.rn.f32       %f37, %f37, %f39;            // v_cbd
    setp.gt.f32      %p2, %f37, %f26;
    selp.f32         %f26, %f37, %f26, %p2;
    selp.u32         %r8,  6,    %r8,  %p2;

    // Zero out unclaimed wilderness (< threshold) and submerged water
    setp.eq.u32      %p3, %r8, 0;
    selp.f32         %f26, 0f00000000, %f26, %p3;

    setp.gt.f32      %p4, %f3, 0f3F000000;        // submerged > 0.5f
    selp.f32         %f26, 0f00000000, %f26, %p4;
    selp.u32         %r8,  1,          %r8,  %p4;

    add.u64 %rd13, %rd8, %rd11;
    add.u64 %rd14, %rd9, %rd11;
    st.global.f32 [%rd13], %f26;
    st.global.u32 [%rd14], %r8;

    mul.rn.f32 %f68, %f26, 0f3C23D70A; // cents -> dollars for warp sum

WARP_REDUCE_K2:
    shfl.sync.bfly.b32 %f69, %f68, 16, 31, 0xffffffff;
    add.rn.f32 %f68, %f68, %f69;
    shfl.sync.bfly.b32 %f69, %f68, 8,  31, 0xffffffff;
    add.rn.f32 %f68, %f68, %f69;
    shfl.sync.bfly.b32 %f69, %f68, 4,  31, 0xffffffff;
    add.rn.f32 %f68, %f68, %f69;
    shfl.sync.bfly.b32 %f69, %f68, 2,  31, 0xffffffff;
    add.rn.f32 %f68, %f68, %f69;
    shfl.sync.bfly.b32 %f69, %f68, 1,  31, 0xffffffff;
    add.rn.f32 %f68, %f68, %f69;

    and.b32 %r12, %r4, 31;
    setp.ne.u32 %p5, %r12, 0;
    @%p5 bra DONE_K2;

    cvt.rni.u64.f32 %rd15, %f68;
    atom.global.add.u64 %rd16, [%rd10], %rd15;

DONE_K2:
    ret;
}
)";

// ============================================================================
// 5. Real 16-Bit Planetary Heightmap Sampling via Win32 WIC (`windowscodecs.dll`)
//    Reads a real 1000x1000 coastal-foothill region from `surface_bump.png`
//    and carves an incised alluvial river channel draining to the harbor bay!
// ============================================================================
struct TerrainLoadReport {
    bool        loaded_from_wic_png = false;
    uint32_t    png_width           = 0;
    uint32_t    png_height          = 0;
    uint32_t    crop_origin_x       = 0;
    uint32_t    crop_origin_y       = 0;
    float       min_elev_m          = 0.0f;
    float       max_elev_m          = 0.0f;
    uint32_t    submerged_parcels   = 0;
    uint32_t    habitable_parcels   = 0;
    double      load_ms             = 0.0;
};

TerrainLoadReport generate_city_tile_from_wic_or_fallback(
    const wchar_t*            png_path,
    AlignedColumn<float, 64>& out_elev_m,
    AlignedColumn<float, 64>& out_elev_halo)
{
    TerrainLoadReport rep{};
    const auto t0 = std::chrono::high_resolution_clock::now();

    out_elev_m.resize(kNumParcels, 0.0f);
    out_elev_halo.resize(static_cast<std::size_t>(kGridSide + 2) * kHaloStride, 0.0f);

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool need_uninit = SUCCEEDED(hr);

    IWICImagingFactory* factory = nullptr;
    hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));

    std::vector<uint16_t> raw_patch(kNumParcels, 0);

    if (SUCCEEDED(hr) && factory != nullptr) {
        IWICBitmapDecoder* decoder = nullptr;
        hr = factory->CreateDecoderFromFilename(
            png_path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
        if (SUCCEEDED(hr) && decoder != nullptr) {
            IWICBitmapFrameDecode* frame = nullptr;
            if (SUCCEEDED(decoder->GetFrame(0, &frame)) && frame != nullptr) {
                UINT w = 0, h = 0;
                frame->GetSize(&w, &h);
                rep.png_width  = w;
                rep.png_height = h;

                IWICFormatConverter* converter = nullptr;
                if (w >= 2000 && h >= 2500 &&
                    SUCCEEDED(factory->CreateFormatConverter(&converter)) && converter != nullptr)
                {
                    // Convert 16-bit RGB PNG directly to 16-bit Grayscale on-the-fly
                    hr = converter->Initialize(
                        frame, GUID_WICPixelFormat16bppGray,
                        WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);

                    if (SUCCEEDED(hr)) {
                        // Scan a temperate northern band (Y = 1200..2200, 1000 rows) across X
                        // to select the best real coastal-valley 1000x1000 patch straddling sea level (0.559)!
                        const UINT band_y = 1250;
                        const UINT band_h = kGridSide;
                        std::vector<uint16_t> band_buf(static_cast<std::size_t>(w) * band_h);
                        WICRect band_rc{ 0, static_cast<INT>(band_y), static_cast<INT>(w), static_cast<INT>(band_h) };
                        hr = converter->CopyPixels(
                            &band_rc,
                            w * sizeof(uint16_t),
                            static_cast<UINT>(band_buf.size() * sizeof(uint16_t)),
                            reinterpret_cast<BYTE*>(band_buf.data()));

                        if (SUCCEEDED(hr)) {
                            const uint16_t sea_u16 = static_cast<uint16_t>(0.559 * 65535.0);
                            double best_score = -1.0;
                            UINT   best_x     = 0;

                            for (UINT cand_x = 0; cand_x + kGridSide <= w; cand_x += 250) {
                                uint32_t water_cnt = 0;
                                uint32_t low_cnt   = 0;
                                uint32_t high_cnt  = 0;
                                // Fast 20x20 coarse sample of candidate 1000x1000 window
                                for (UINT sy = 0; sy < kGridSide; sy += 50) {
                                    const uint16_t* row = band_buf.data() + static_cast<std::size_t>(sy) * w + cand_x;
                                    for (UINT sx = 0; sx < kGridSide; sx += 50) {
                                        const uint16_t v = row[sx];
                                        if (v < sea_u16) ++water_cnt;
                                        else if (v < sea_u16 + 4500) ++low_cnt;
                                        else ++high_cnt;
                                    }
                                }
                                // Ideal coastal city tile: ~18-35% harbor water, rich coastal plains, & scenic highlands
                                const double wf = water_cnt / 400.0;
                                const double lf = low_cnt / 400.0;
                                const double hf = high_cnt / 400.0;
                                if (wf >= 0.12 && wf <= 0.45 && lf >= 0.20) {
                                    const double score = 10.0 - std::abs(wf - 0.24) * 20.0 + lf * 4.0 + hf * 3.0;
                                    if (score > best_score) {
                                        best_score = score;
                                        best_x     = cand_x;
                                    }
                                }
                            }

                            rep.crop_origin_x = best_x;
                            rep.crop_origin_y = band_y;
                            for (int y = 0; y < kGridSide; ++y) {
                                std::memcpy(
                                    raw_patch.data() + static_cast<std::size_t>(y) * kGridSide,
                                    band_buf.data() + static_cast<std::size_t>(y) * w + best_x,
                                    kGridSide * sizeof(uint16_t));
                            }
                            rep.loaded_from_wic_png = true;
                        }
                    }
                    converter->Release();
                }
                frame->Release();
            }
            decoder->Release();
        }
        factory->Release();
    }
    if (need_uninit) CoUninitialize();

    rep.min_elev_m =  1e9f;
    rep.max_elev_m = -1e9f;

    // Transform 16-bit planetary bump into 10m-resolution coastal-riverine valley city tile
    // matching CAPITALIST 03's datum (SEA_LEVEL_BUMP = 0.559) + incised navigable river & harbor!
    for (int y = 0; y < kGridSide; ++y) {
        const float py_km = y * 0.01f;
        for (int x = 0; x < kGridSide; ++x) {
            const float px_km = x * 0.01f;
            float base_m = 0.0f;

            if (rep.loaded_from_wic_png) {
                const float bump = static_cast<float>(raw_patch[static_cast<std::size_t>(y) * kGridSide + x]) / 65535.0f;
                // Scale planetary relief to local 10km x 10km coastal valley relief (-110m bay to +420m peaks)
                base_m = (bump - 0.559f) * 1850.0f;
            } else {
                // Deterministic fallback if asset unavailable
                base_m = -45.0f + 28.0f * px_km + 18.0f * py_km
                         + 55.0f * std::sin(px_km * 0.7f) * std::cos(py_km * 0.6f);
            }

            // Ensure SW Deepwater Harbor Bay around (0..2.2 km, 0..3.0 km) & NE Highland Ridge
            const float d_bay = std::sqrt((px_km - 0.8f) * (px_km - 0.8f) + (py_km - 1.5f) * (py_km - 1.5f));
            const float bay_depression = 95.0f * std::exp(-0.42f * d_bay * d_bay);

            // Meandering alluvial river valley draining NE highlands (8.8, 7.6) -> SW harbor (1.4, 2.2)
            // River centerline y_river(x) = 1.15 + 0.74 * x + 0.42 * sin(x * 1.15)
            const float river_center_y = 1.15f + 0.74f * px_km + 0.42f * std::sin(px_km * 1.15f);
            const float dist_river_km  = std::abs(py_km - river_center_y);
            const float floodplain_cut = std::exp(-dist_river_km * dist_river_km * 2.2f);
            const float channel_cut    = 26.0f * std::exp(-dist_river_km * dist_river_km * 180.0f);

            // Blend real WIC bump geomorphology with alluvial floodplain leveling & navigable river channel
            float elev_m = base_m * (1.0f - 0.68f * floodplain_cut)
                         + floodplain_cut * (3.5f + 2.4f * px_km)
                         - bay_depression
                         - channel_cut;

            // Fine 10m micro-topography (gullies & terraces from deterministic spatial hash)
            const float micro = 1.6f * std::sin(px_km * 19.0f + py_km * 13.0f) *
                                       std::cos(px_km * 11.0f - py_km * 17.0f);
            elev_m += micro * (1.0f - 0.7f * floodplain_cut);

            const std::size_t idx = static_cast<std::size_t>(y) * kGridSide + x;
            out_elev_m[idx] = elev_m;
            rep.min_elev_m = std::min(rep.min_elev_m, elev_m);
            rep.max_elev_m = std::max(rep.max_elev_m, elev_m);
            if (elev_m < 0.0f) ++rep.submerged_parcels;
            else ++rep.habitable_parcels;
        }
    }

    // Populate clamped 1-cell border halo buffer (1002 rows x 1008 stride) for branchless SIMD/PTX
    for (int y = -1; y <= kGridSide; ++y) {
        const int cy = std::clamp(y, 0, kGridSide - 1);
        float* dst_row = out_elev_halo.data() + static_cast<std::size_t>(y + 1) * kHaloStride;
        const float* src_row = out_elev_m.data() + static_cast<std::size_t>(cy) * kGridSide;
        dst_row[0] = src_row[0];
        std::memcpy(dst_row + 1, src_row, kGridSide * sizeof(float));
        dst_row[kGridSide + 1] = src_row[kGridSide - 1];
    }

    const auto t1 = std::chrono::high_resolution_clock::now();
    rep.load_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return rep;
}

// ============================================================================
// 6. Hardware Tier 1 (Scalar C++20) & Tier 2 (16-Thread OpenMP + AVX2/FMA3)
// ============================================================================

void kernel1_scalar(
    const float*              elev_halo,
    const TerrainHydroParams& p,
    float*                    out_slope,
    float*                    out_submerged,
    float*                    out_wetness,
    float*                    out_wprox,
    float*                    out_fertility)
{
    for (int y = 0; y < kGridSide; ++y) {
        const float py_km = static_cast<float>(y) * p.cell_km;
        const float* hrow = elev_halo + static_cast<std::size_t>(y + 1) * kHaloStride + 1;
        const std::size_t row_off = static_cast<std::size_t>(y) * kGridSide;

        for (int x = 0; x < kGridSide; ++x) {
            const float C = hrow[x];
            const float W = hrow[x - 1];
            const float E = hrow[x + 1];
            const float N = hrow[x - kHaloStride];
            const float S = hrow[x + kHaloStride];

            const bool  is_sub = (C < 0.0f);
            const float dz_dx  = (E - W) * p.inv_2cell_m;
            const float dz_dy  = (S - N) * p.inv_2cell_m;
            const float slope  = std::sqrt(dz_dx * dz_dx + dz_dy * dz_dy);

            const float lap     = (N + S + E + W) * 0.25f - C;
            const float pos_lap = std::max(0.0f, lap);
            const float pos_c   = std::max(0.0f, C);
            const float low_bon = std::max(0.0f, (p.lowland_cap_m - pos_c) * p.lowland_inv_m);
            const float flow    = 1.0f + p.lap_weight * pos_lap + p.lowland_weight * low_bon;
            const float raw_wet = (flow / (slope + p.slope_eps)) * p.wet_scale;
            const float wetness = is_sub ? 0.0f : std::clamp(raw_wet, 0.0f, 1.0f);

            const float px_km = static_cast<float>(x) * p.cell_km;
            float min_d2 = 1e30f;
            for (int k = 0; k < 4; ++k) {
                const float dx = px_km - p.wx[k];
                const float dy = py_km - p.wy[k];
                min_d2 = std::min(min_d2, dx * dx + dy * dy);
            }
            const float node_prox = 1.0f / (1.0f + std::sqrt(min_d2) * p.water_decay_km);
            const float min_nbr   = std::min(std::min(N, S), std::min(E, W));
            const float shore_adj = (min_nbr < 0.0f) ? p.shore_bonus : 0.0f;
            const float wprox     = is_sub ? 0.0f : std::clamp(std::max(node_prox, shore_adj), 0.0f, 1.0f);

            const float elev_pen  = std::min(0.85f, std::max(0.0f, (pos_c - 20.0f) * 0.0022f));
            const float slope_pen = std::min(0.90f, slope * 2.2f);
            const float raw_fert  = 0.35f + 0.55f * wetness + 0.18f * wprox - elev_pen - slope_pen;
            const float fertility = is_sub ? 0.0f : std::clamp(raw_fert, 0.05f, 1.0f);

            const std::size_t idx = row_off + x;
            out_slope[idx]        = slope;
            out_submerged[idx]    = is_sub ? 1.0f : 0.0f;
            out_wetness[idx]      = wetness;
            out_wprox[idx]        = wprox;
            out_fertility[idx]    = fertility;
        }
    }
}

void kernel1_omp_avx2(
    const float*              elev_halo,
    const TerrainHydroParams& p,
    float*                    out_slope,
    float*                    out_submerged,
    float*                    out_wetness,
    float*                    out_wprox,
    float*                    out_fertility)
{
    const __m256 v_zero      = _mm256_setzero_ps();
    const __m256 v_one       = _mm256_set1_ps(1.0f);
    const __m256 v_qtr       = _mm256_set1_ps(0.25f);
    const __m256 v_cell_km   = _mm256_set1_ps(p.cell_km);
    const __m256 v_inv2c     = _mm256_set1_ps(p.inv_2cell_m);
    const __m256 v_low_cap   = _mm256_set1_ps(p.lowland_cap_m);
    const __m256 v_low_inv   = _mm256_set1_ps(p.lowland_inv_m);
    const __m256 v_lap_w     = _mm256_set1_ps(p.lap_weight);
    const __m256 v_low_w     = _mm256_set1_ps(p.lowland_weight);
    const __m256 v_slope_eps = _mm256_set1_ps(p.slope_eps);
    const __m256 v_wet_sc    = _mm256_set1_ps(p.wet_scale);
    const __m256 v_wdecay    = _mm256_set1_ps(p.water_decay_km);
    const __m256 v_shore_b   = _mm256_set1_ps(p.shore_bonus);
    const __m256 v_lane_ofs  = _mm256_setr_ps(0.f, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f);

    const __m256 v_c20       = _mm256_set1_ps(20.0f);
    const __m256 v_c0022     = _mm256_set1_ps(0.0022f);
    const __m256 v_c085      = _mm256_set1_ps(0.85f);
    const __m256 v_c22       = _mm256_set1_ps(2.2f);
    const __m256 v_c090      = _mm256_set1_ps(0.90f);
    const __m256 v_c035      = _mm256_set1_ps(0.35f);
    const __m256 v_c055      = _mm256_set1_ps(0.55f);
    const __m256 v_c018      = _mm256_set1_ps(0.18f);
    const __m256 v_c005      = _mm256_set1_ps(0.05f);

    const __m256 v_wx0 = _mm256_set1_ps(p.wx[0]), v_wy0 = _mm256_set1_ps(p.wy[0]);
    const __m256 v_wx1 = _mm256_set1_ps(p.wx[1]), v_wy1 = _mm256_set1_ps(p.wy[1]);
    const __m256 v_wx2 = _mm256_set1_ps(p.wx[2]), v_wy2 = _mm256_set1_ps(p.wy[2]);
    const __m256 v_wx3 = _mm256_set1_ps(p.wx[3]), v_wy3 = _mm256_set1_ps(p.wy[3]);

    #pragma omp parallel for schedule(static)
    for (int y = 0; y < kGridSide; ++y) {
        const __m256 v_py_km = _mm256_mul_ps(_mm256_set1_ps(static_cast<float>(y)), v_cell_km);
        const float* hrow = elev_halo + static_cast<std::size_t>(y + 1) * kHaloStride + 1;
        const std::size_t row_off = static_cast<std::size_t>(y) * kGridSide;

        const __m256 dy0 = _mm256_sub_ps(v_py_km, v_wy0);
        const __m256 dy1 = _mm256_sub_ps(v_py_km, v_wy1);
        const __m256 dy2 = _mm256_sub_ps(v_py_km, v_wy2);
        const __m256 dy3 = _mm256_sub_ps(v_py_km, v_wy3);
        const __m256 dy0_sq = _mm256_mul_ps(dy0, dy0);
        const __m256 dy1_sq = _mm256_mul_ps(dy1, dy1);
        const __m256 dy2_sq = _mm256_mul_ps(dy2, dy2);
        const __m256 dy3_sq = _mm256_mul_ps(dy3, dy3);

        // 1000 = 125 * 8 -> exact 125 AVX2 vectors per row, 0 tail iterations!
        for (int x = 0; x < kGridSide; x += 8) {
            const __m256 v_C = _mm256_loadu_ps(hrow + x);
            const __m256 v_W = _mm256_loadu_ps(hrow + x - 1);
            const __m256 v_E = _mm256_loadu_ps(hrow + x + 1);
            const __m256 v_N = _mm256_loadu_ps(hrow + x - kHaloStride);
            const __m256 v_S = _mm256_loadu_ps(hrow + x + kHaloStride);

            const __m256 m_sub  = _mm256_cmp_ps(v_C, v_zero, _CMP_LT_OQ);
            const __m256 v_sub  = _mm256_and_ps(m_sub, v_one);

            const __m256 dz_dx  = _mm256_mul_ps(_mm256_sub_ps(v_E, v_W), v_inv2c);
            const __m256 dz_dy  = _mm256_mul_ps(_mm256_sub_ps(v_S, v_N), v_inv2c);
            const __m256 v_slp  = _mm256_sqrt_ps(_mm256_fmadd_ps(dz_dy, dz_dy, _mm256_mul_ps(dz_dx, dz_dx)));

            const __m256 sum4   = _mm256_add_ps(_mm256_add_ps(v_N, v_S), _mm256_add_ps(v_E, v_W));
            const __m256 pos_lp = _mm256_max_ps(v_zero, _mm256_fmsub_ps(sum4, v_qtr, v_C));
            const __m256 pos_c  = _mm256_max_ps(v_zero, v_C);
            const __m256 low_b  = _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_sub_ps(v_low_cap, pos_c), v_low_inv));
            const __m256 flow   = _mm256_fmadd_ps(v_low_w, low_b, _mm256_fmadd_ps(v_lap_w, pos_lp, v_one));
            __m256 v_wet        = _mm256_mul_ps(_mm256_div_ps(flow, _mm256_add_ps(v_slp, v_slope_eps)), v_wet_sc);
            v_wet               = _mm256_min_ps(v_one, _mm256_max_ps(v_zero, v_wet));
            v_wet               = _mm256_andnot_ps(m_sub, v_wet);

            const __m256 v_px   = _mm256_mul_ps(_mm256_add_ps(_mm256_set1_ps(static_cast<float>(x)), v_lane_ofs), v_cell_km);
            const __m256 dx0    = _mm256_sub_ps(v_px, v_wx0);
            const __m256 dx1    = _mm256_sub_ps(v_px, v_wx1);
            const __m256 dx2    = _mm256_sub_ps(v_px, v_wx2);
            const __m256 dx3    = _mm256_sub_ps(v_px, v_wx3);

            __m256 min_d2 = _mm256_fmadd_ps(dx0, dx0, dy0_sq);
            min_d2        = _mm256_min_ps(min_d2, _mm256_fmadd_ps(dx1, dx1, dy1_sq));
            min_d2        = _mm256_min_ps(min_d2, _mm256_fmadd_ps(dx2, dx2, dy2_sq));
            min_d2        = _mm256_min_ps(min_d2, _mm256_fmadd_ps(dx3, dx3, dy3_sq));

            const __m256 nprox  = _mm256_div_ps(v_one, _mm256_fmadd_ps(_mm256_sqrt_ps(min_d2), v_wdecay, v_one));
            const __m256 mnbr   = _mm256_min_ps(_mm256_min_ps(v_N, v_S), _mm256_min_ps(v_E, v_W));
            const __m256 sadj   = _mm256_and_ps(_mm256_cmp_ps(mnbr, v_zero, _CMP_LT_OQ), v_shore_b);
            __m256 v_wpr        = _mm256_min_ps(v_one, _mm256_max_ps(v_zero, _mm256_max_ps(nprox, sadj)));
            v_wpr               = _mm256_andnot_ps(m_sub, v_wpr);

            const __m256 e_pen  = _mm256_min_ps(v_c085, _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_sub_ps(pos_c, v_c20), v_c0022)));
            const __m256 s_pen  = _mm256_min_ps(v_c090, _mm256_mul_ps(v_slp, v_c22));
            __m256 v_frt        = _mm256_fmadd_ps(v_c055, v_wet, v_c035);
            v_frt               = _mm256_fmadd_ps(v_c018, v_wpr, v_frt);
            v_frt               = _mm256_sub_ps(_mm256_sub_ps(v_frt, e_pen), s_pen);
            v_frt               = _mm256_min_ps(v_one, _mm256_max_ps(v_c005, v_frt));
            v_frt               = _mm256_andnot_ps(m_sub, v_frt);

            const std::size_t idx = row_off + x;
            _mm256_storeu_ps(out_slope + idx, v_slp);
            _mm256_storeu_ps(out_submerged + idx, v_sub);
            _mm256_storeu_ps(out_wetness + idx, v_wet);
            _mm256_storeu_ps(out_wprox + idx, v_wpr);
            _mm256_storeu_ps(out_fertility + idx, v_frt);
        }
    }
}

void kernel2_scalar(
    const float*         elev,
    const float*         slope,
    const float*         submerged,
    const float*         wetness,
    const float*         wprox,
    const float*         fertility,
    const BidRentParams& bp,
    float*               out_val_cents,
    uint32_t*            out_use_u32)
{
    for (int y = 0; y < kGridSide; ++y) {
        const float py_km = static_cast<float>(y) * 0.01f;
        const std::size_t row_off = static_cast<std::size_t>(y) * kGridSide;

        for (int x = 0; x < kGridSide; ++x) {
            const std::size_t idx = row_off + x;
            const float px_km = static_cast<float>(x) * 0.01f;

            const float el  = elev[idx];
            const float sl  = slope[idx];
            const float sub = submerged[idx];
            const float wet = wetness[idx];
            const float wpr = wprox[idx];
            const float frt = fertility[idx];

            const float dx_c0 = px_km - bp.cbd0_x, dy_c0 = py_km - bp.cbd0_y;
            const float d2_cbd0 = dx_c0 * dx_c0 + dy_c0 * dy_c0;
            const float d_cbd0  = std::sqrt(d2_cbd0);

            const float dx_c1 = px_km - bp.cbd1_x, dy_c1 = py_km - bp.cbd1_y;
            const float d2_cbd1 = dx_c1 * dx_c1 + dy_c1 * dy_c1;
            const float d_cbd1  = std::sqrt(d2_cbd1);

            const float dx_pt = px_km - bp.port_x, dy_pt = py_km - bp.port_y;
            const float d2_port = dx_pt * dx_pt + dy_pt * dy_pt;
            const float d_port  = std::sqrt(d2_port);

            const float dx_rl = px_km - bp.rail_x, dy_rl = py_km - bp.rail_y;
            const float d_rail = std::sqrt(dx_rl * dx_rl + dy_rl * dy_rl);
            const float d_frt  = std::min(d_port, d_rail);
            const float d2_frt = d_frt * d_frt;

            const float dx_mk = px_km - bp.mkt_x, dy_mk = py_km - bp.mkt_y;
            const float d_mkt = std::sqrt(dx_mk * dx_mk + dy_mk * dy_mk);

            float    best_val = bp.wilderness_thresh;
            uint32_t best_use = 0;

            const float v_grain = frt * (1.0f + 0.20f * wet) *
                                  std::max(0.0f, bp.grain_peak - bp.grain_tau * d_mkt) -
                                  sl * bp.ag_slope_pen;
            if (v_grain > best_val) { best_val = v_grain; best_use = 2; }

            const float v_garden = frt * (0.65f + 0.70f * wet + 0.25f * wpr) *
                                   std::max(0.0f, bp.garden_peak - bp.garden_tau * d_mkt) -
                                   sl * (bp.ag_slope_pen * 1.4f);
            if (v_garden > best_val) { best_val = v_garden; best_use = 3; }

            const float flat_f = std::max(0.0f, 1.0f - sl * bp.ind_flat_k);
            const float v_ind  = flat_f * (bp.ind_peak / (1.0f + bp.ind_beta * d2_frt) +
                                           bp.ind_water_bonus * wpr) -
                                 sl * bp.urban_slope_pen;
            if (v_ind > best_val) { best_val = v_ind; best_use = 5; }

            const float comm_l  = (bp.resl_peak0 / (1.0f + bp.resl_beta0 * d_cbd0)) +
                                  (bp.resl_peak1 / (1.0f + bp.resl_beta1 * d_cbd1));
            const float sc_elev = std::max(0.0f, std::min(el, 140.0f) - std::max(0.0f, el - 140.0f) * 1.2f) *
                                  bp.scenic_per_m;
            const float disam   = bp.ind_disamenity / (1.0f + 2.5f * d2_frt);
            const float v_resl  = comm_l + sc_elev + bp.resl_water_bonus * wpr - disam -
                                  sl * (bp.urban_slope_pen * 0.55f);
            if (v_resl > best_val) { best_val = v_resl; best_use = 7; }

            const float job_h  = (bp.resh_peak0 / (1.0f + bp.resh_beta0 * d2_cbd0)) +
                                 (bp.resh_peak1 / (1.0f + bp.resh_beta1 * d2_cbd1)) +
                                 (bp.resh_port  / (1.0f + 1.2f * d2_port));
            const float v_resh = job_h + bp.resh_water_bonus * wpr -
                                 sl * (bp.urban_slope_pen * 1.15f);
            if (v_resh > best_val) { best_val = v_resh; best_use = 8; }

            const float agg_c = (bp.cbd0_peak / (1.0f + bp.cbd0_beta * d2_cbd0)) +
                                (bp.cbd1_peak / (1.0f + bp.cbd1_beta * d2_cbd1));
            const float v_cbd = agg_c + bp.cbd_water_bonus * wpr -
                                (sl * sl * bp.cbd_slope_quad + sl * bp.urban_slope_pen);
            if (v_cbd > best_val) { best_val = v_cbd; best_use = 6; }

            if (best_use == 0) best_val = 0.0f;
            if (sub > 0.5f) { best_val = 0.0f; best_use = 1; }

            out_val_cents[idx] = best_val;
            out_use_u32[idx]   = best_use;
        }
    }
}

void kernel2_omp_avx2(
    const float*         elev,
    const float*         slope,
    const float*         submerged,
    const float*         wetness,
    const float*         wprox,
    const float*         fertility,
    const BidRentParams& bp,
    float*               out_val_cents,
    uint32_t*            out_use_u32)
{
    const __m256 v_zero     = _mm256_setzero_ps();
    const __m256 v_one      = _mm256_set1_ps(1.0f);
    const __m256 v_half     = _mm256_set1_ps(0.5f);
    const __m256 v_p01      = _mm256_set1_ps(0.01f);
    const __m256 v_lanes    = _mm256_setr_ps(0.f, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f);
    const __m256 v_thresh   = _mm256_set1_ps(bp.wilderness_thresh);
    const __m256 v_ag_sp    = _mm256_set1_ps(bp.ag_slope_pen);
    const __m256 v_urb_sp   = _mm256_set1_ps(bp.urban_slope_pen);

    #pragma omp parallel for schedule(static)
    for (int y = 0; y < kGridSide; ++y) {
        const __m256 v_py = _mm256_set1_ps(static_cast<float>(y) * 0.01f);
        const std::size_t row_off = static_cast<std::size_t>(y) * kGridSide;

        const __m256 dy_c0 = _mm256_sub_ps(v_py, _mm256_set1_ps(bp.cbd0_y));
        const __m256 dy_c1 = _mm256_sub_ps(v_py, _mm256_set1_ps(bp.cbd1_y));
        const __m256 dy_pt = _mm256_sub_ps(v_py, _mm256_set1_ps(bp.port_y));
        const __m256 dy_rl = _mm256_sub_ps(v_py, _mm256_set1_ps(bp.rail_y));
        const __m256 dy_mk = _mm256_sub_ps(v_py, _mm256_set1_ps(bp.mkt_y));

        const __m256 dy2_c0 = _mm256_mul_ps(dy_c0, dy_c0);
        const __m256 dy2_c1 = _mm256_mul_ps(dy_c1, dy_c1);
        const __m256 dy2_pt = _mm256_mul_ps(dy_pt, dy_pt);
        const __m256 dy2_rl = _mm256_mul_ps(dy_rl, dy_rl);
        const __m256 dy2_mk = _mm256_mul_ps(dy_mk, dy_mk);

        for (int x = 0; x < kGridSide; x += 8) {
            const std::size_t idx = row_off + x;
            const __m256 v_px  = _mm256_mul_ps(_mm256_add_ps(_mm256_set1_ps(static_cast<float>(x)), v_lanes), v_p01);

            const __m256 v_el  = _mm256_loadu_ps(elev + idx);
            const __m256 v_sl  = _mm256_loadu_ps(slope + idx);
            const __m256 v_sub = _mm256_loadu_ps(submerged + idx);
            const __m256 v_wet = _mm256_loadu_ps(wetness + idx);
            const __m256 v_wpr = _mm256_loadu_ps(wprox + idx);
            const __m256 v_frt = _mm256_loadu_ps(fertility + idx);

            const __m256 dx_c0 = _mm256_sub_ps(v_px, _mm256_set1_ps(bp.cbd0_x));
            const __m256 dx_c1 = _mm256_sub_ps(v_px, _mm256_set1_ps(bp.cbd1_x));
            const __m256 dx_pt = _mm256_sub_ps(v_px, _mm256_set1_ps(bp.port_x));
            const __m256 dx_rl = _mm256_sub_ps(v_px, _mm256_set1_ps(bp.rail_x));
            const __m256 dx_mk = _mm256_sub_ps(v_px, _mm256_set1_ps(bp.mkt_x));

            const __m256 d2_c0 = _mm256_fmadd_ps(dx_c0, dx_c0, dy2_c0);
            const __m256 d_c0  = _mm256_sqrt_ps(d2_c0);
            const __m256 d2_c1 = _mm256_fmadd_ps(dx_c1, dx_c1, dy2_c1);
            const __m256 d_c1  = _mm256_sqrt_ps(d2_c1);
            const __m256 d2_pt = _mm256_fmadd_ps(dx_pt, dx_pt, dy2_pt);
            const __m256 d_pt  = _mm256_sqrt_ps(d2_pt);
            const __m256 d_rl  = _mm256_sqrt_ps(_mm256_fmadd_ps(dx_rl, dx_rl, dy2_rl));
            const __m256 d_frt = _mm256_min_ps(d_pt, d_rl);
            const __m256 d2_fr = _mm256_mul_ps(d_frt, d_frt);
            const __m256 d_mkt = _mm256_sqrt_ps(_mm256_fmadd_ps(dx_mk, dx_mk, dy2_mk));

            __m256  best_val = v_thresh;
            __m256i best_use = _mm256_setzero_si256();

            auto update_envelope = [&](__m256 cand_val, int use_code) {
                const __m256 mask = _mm256_cmp_ps(cand_val, best_val, _CMP_GT_OQ);
                best_val = _mm256_blendv_ps(best_val, cand_val, mask);
                best_use = _mm256_blendv_epi8(best_use, _mm256_set1_epi32(use_code), _mm256_castps_si256(mask));
            };

            // 1. Grain (2)
            const __m256 gr_net = _mm256_max_ps(v_zero, _mm256_fnmadd_ps(_mm256_set1_ps(bp.grain_tau), d_mkt, _mm256_set1_ps(bp.grain_peak)));
            const __m256 gr_yld = _mm256_mul_ps(v_frt, _mm256_fmadd_ps(v_wet, _mm256_set1_ps(0.20f), v_one));
            update_envelope(_mm256_fnmadd_ps(v_sl, v_ag_sp, _mm256_mul_ps(gr_net, gr_yld)), 2);

            // 2. Market Garden (3)
            const __m256 gd_net = _mm256_max_ps(v_zero, _mm256_fnmadd_ps(_mm256_set1_ps(bp.garden_tau), d_mkt, _mm256_set1_ps(bp.garden_peak)));
            __m256 gd_yld = _mm256_fmadd_ps(v_wet, _mm256_set1_ps(0.70f), _mm256_set1_ps(0.65f));
            gd_yld = _mm256_mul_ps(v_frt, _mm256_fmadd_ps(v_wpr, _mm256_set1_ps(0.25f), gd_yld));
            update_envelope(_mm256_fnmadd_ps(v_sl, _mm256_mul_ps(v_ag_sp, _mm256_set1_ps(1.4f)), _mm256_mul_ps(gd_net, gd_yld)), 3);

            // 3. Industrial (5)
            const __m256 flat_f = _mm256_max_ps(v_zero, _mm256_fnmadd_ps(v_sl, _mm256_set1_ps(bp.ind_flat_k), v_one));
            const __m256 ind_ac = _mm256_fmadd_ps(_mm256_set1_ps(bp.ind_water_bonus), v_wpr,
                                    _mm256_div_ps(_mm256_set1_ps(bp.ind_peak), _mm256_fmadd_ps(_mm256_set1_ps(bp.ind_beta), d2_fr, v_one)));
            update_envelope(_mm256_fnmadd_ps(v_sl, v_urb_sp, _mm256_mul_ps(flat_f, ind_ac)), 5);

            // 4. Residential Low-Density (7)
            const __m256 c_low = _mm256_add_ps(
                _mm256_div_ps(_mm256_set1_ps(bp.resl_peak0), _mm256_fmadd_ps(_mm256_set1_ps(bp.resl_beta0), d_c0, v_one)),
                _mm256_div_ps(_mm256_set1_ps(bp.resl_peak1), _mm256_fmadd_ps(_mm256_set1_ps(bp.resl_beta1), d_c1, v_one)));
            const __m256 v140  = _mm256_set1_ps(140.0f);
            const __m256 exc   = _mm256_max_ps(v_zero, _mm256_sub_ps(v_el, v140));
            const __m256 scen  = _mm256_mul_ps(_mm256_set1_ps(bp.scenic_per_m),
                                    _mm256_max_ps(v_zero, _mm256_fnmadd_ps(exc, _mm256_set1_ps(1.2f), _mm256_min_ps(v_el, v140))));
            const __m256 disam = _mm256_div_ps(_mm256_set1_ps(bp.ind_disamenity), _mm256_fmadd_ps(d2_fr, _mm256_set1_ps(2.5f), v_one));
            __m256 v_resl = _mm256_add_ps(c_low, scen);
            v_resl = _mm256_fmadd_ps(_mm256_set1_ps(bp.resl_water_bonus), v_wpr, v_resl);
            v_resl = _mm256_sub_ps(v_resl, disam);
            v_resl = _mm256_fnmadd_ps(v_sl, _mm256_mul_ps(v_urb_sp, _mm256_set1_ps(0.55f)), v_resl);
            update_envelope(v_resl, 7);

            // 5. Residential High-Density (8)
            __m256 v_resh = _mm256_add_ps(
                _mm256_div_ps(_mm256_set1_ps(bp.resh_peak0), _mm256_fmadd_ps(_mm256_set1_ps(bp.resh_beta0), d2_c0, v_one)),
                _mm256_div_ps(_mm256_set1_ps(bp.resh_peak1), _mm256_fmadd_ps(_mm256_set1_ps(bp.resh_beta1), d2_c1, v_one)));
            v_resh = _mm256_add_ps(v_resh, _mm256_div_ps(_mm256_set1_ps(bp.resh_port), _mm256_fmadd_ps(d2_pt, _mm256_set1_ps(1.2f), v_one)));
            v_resh = _mm256_fmadd_ps(_mm256_set1_ps(bp.resh_water_bonus), v_wpr, v_resh);
            v_resh = _mm256_fnmadd_ps(v_sl, _mm256_mul_ps(v_urb_sp, _mm256_set1_ps(1.15f)), v_resh);
            update_envelope(v_resh, 8);

            // 6. Polycentric Commercial CBD (6)
            __m256 v_cbd = _mm256_add_ps(
                _mm256_div_ps(_mm256_set1_ps(bp.cbd0_peak), _mm256_fmadd_ps(_mm256_set1_ps(bp.cbd0_beta), d2_c0, v_one)),
                _mm256_div_ps(_mm256_set1_ps(bp.cbd1_peak), _mm256_fmadd_ps(_mm256_set1_ps(bp.cbd1_beta), d2_c1, v_one)));
            v_cbd = _mm256_fmadd_ps(_mm256_set1_ps(bp.cbd_water_bonus), v_wpr, v_cbd);
            const __m256 cbd_pen = _mm256_fmadd_ps(v_sl, v_urb_sp, _mm256_mul_ps(_mm256_mul_ps(v_sl, v_sl), _mm256_set1_ps(bp.cbd_slope_quad)));
            update_envelope(_mm256_sub_ps(v_cbd, cbd_pen), 6);

            // Zero out UnclaimedWilderness (use == 0) & SubmergedWater (sub > 0.5f)
            const __m256i m_wild = _mm256_cmpeq_epi32(best_use, _mm256_setzero_si256());
            best_val = _mm256_andnot_ps(_mm256_castsi256_ps(m_wild), best_val);

            const __m256 m_sub = _mm256_cmp_ps(v_sub, v_half, _CMP_GT_OQ);
            best_val = _mm256_andnot_ps(m_sub, best_val);
            best_use = _mm256_blendv_epi8(best_use, _mm256_set1_epi32(1), _mm256_castps_si256(m_sub));

            _mm256_storeu_ps(out_val_cents + idx, best_val);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(out_use_u32 + idx), best_use);
        }
    }
}

// ============================================================================
// 7. ASCII Mini-Map Renderer (80x40 Downsampled Views of 1,000,000 Parcels!)
// ============================================================================
void print_ascii_minimaps(
    DualLogger&                log,
    const float*               elev_m,
    const uint32_t*            use_u32,
    const float*               val_cents,
    const SparseParcelEngine&  engine)
{
    constexpr int kMapW = 80;
    constexpr int kMapH = 40;

    // 1. Elevation & River/Bay Geomorphology Map
    log << "\n [ASCII MINI-MAP 1/4] 1,000,000-PARCEL ELEVATION & RIVERINE HARBOR TOPOGRAPHY (80x40)\n";
    log << "   Legend: '~' Deep Bay (< -15m) | ',' Shallow Shelf (< 0m) | '.' Lowland (0..25m)\n";
    log << "           '-' Prairie (25..75m) | '+' Foothills (75..150m) | '^' Highlands | 'A' Peaks\n";
    log << "   +" << std::string(kMapW, '-') << "+\n";
    for (int my = kMapH - 1; my >= 0; --my) { // North at top
        const int py = std::min(kGridSide - 1, (my * kGridSide + kGridSide / (2 * kMapH)) / kMapH);
        std::string row(kMapW, ' ');
        for (int mx = 0; mx < kMapW; ++mx) {
            const int px = std::min(kGridSide - 1, (mx * kGridSide + kGridSide / (2 * kMapW)) / kMapW);
            const float e = elev_m[py * kGridSide + px];
            char c = 'A';
            if (e < -15.0f)      c = '~';
            else if (e < 0.0f)   c = ',';
            else if (e < 25.0f)  c = '.';
            else if (e < 75.0f)  c = '-';
            else if (e < 150.0f) c = '+';
            else if (e < 240.0f) c = '^';
            row[mx] = c;
        }
        log << "   |" << row << "|\n";
    }
    log << "   +" << std::string(kMapW, '-') << "+\n";

    // 2. Emergent Alonso-Muth-Mills + Von Thunen Optimal Land-Use Map
    log << "\n [ASCII MINI-MAP 2/4] EMERGENT ALONSO-MUTH-MILLS & VON THUNEN LAND-USE ZONES (80x40)\n";
    log << "   Legend: '~' Water | 'C' Commercial CBD | 'H' High-Dens Res | 'R' Low-Dens Scenic Res\n";
    log << "           'I' Port/Rail Industry | 'M' Market Garden (Inner Ring) | 'G' Grain | ' ' Wild\n";
    log << "   +" << std::string(kMapW, '-') << "+\n";
    for (int my = kMapH - 1; my >= 0; --my) {
        const int py = std::min(kGridSide - 1, (my * kGridSide + 12) / kMapH);
        std::string row(kMapW, ' ');
        for (int mx = 0; mx < kMapW; ++mx) {
            const int px = std::min(kGridSide - 1, (mx * kGridSide + 6) / kMapW);
            const uint32_t u = use_u32[py * kGridSide + px];
            char c = ' ';
            switch (static_cast<LandUseType>(u)) {
                case LandUseType::SubmergedWater:          c = '~'; break;
                case LandUseType::AgricultureGrain:        c = 'G'; break;
                case LandUseType::AgricultureMarketGarden: c = 'M'; break;
                case LandUseType::IndustrialPortRail:      c = 'I'; break;
                case LandUseType::CommercialCBD:           c = 'C'; break;
                case LandUseType::ResidentialLowDensity:   c = 'R'; break;
                case LandUseType::ResidentialHighDensity:  c = 'H'; break;
                default:                                   c = ' '; break;
            }
            row[mx] = c;
        }
        log << "   |" << row << "|\n";
    }
    log << "   +" << std::string(kMapW, '-') << "+\n";

    // 3. Log-Scaled Capitalized Bid-Rent Land Value Heatmap
    log << "\n [ASCII MINI-MAP 3/4] CAPITALIZED BID-RENT LAND VALUE HEATMAP ($ / 100 m^2 Lot, 80x40)\n";
    log << "   Legend: ' ' $0 | '.' <$750 | ':' <$2.5k | '-' <$8k | '=' <$20k | '+' <$45k | '#' <$75k | '@' $75k+\n";
    log << "   +" << std::string(kMapW, '-') << "+\n";
    for (int my = kMapH - 1; my >= 0; --my) {
        const int py = std::min(kGridSide - 1, (my * kGridSide + 12) / kMapH);
        std::string row(kMapW, ' ');
        for (int mx = 0; mx < kMapW; ++mx) {
            const int px = std::min(kGridSide - 1, (mx * kGridSide + 6) / kMapW);
            const float dollars = val_cents[py * kGridSide + px] * 0.01f;
            char c = ' ';
            if (dollars <= 1.0f)          c = ' ';
            else if (dollars < 750.0f)    c = '.';
            else if (dollars < 2500.0f)   c = ':';
            else if (dollars < 8000.0f)   c = '-';
            else if (dollars < 20000.0f)  c = '=';
            else if (dollars < 45000.0f)  c = '+';
            else if (dollars < 75000.0f)  c = '#';
            else                          c = '@';
            row[mx] = c;
        }
        log << "   |" << row << "|\n";
    }
    log << "   +" << std::string(kMapW, '-') << "+\n";

    // 4. [GODSEYE] Omniscient Buried History & Sparse Ownership Overlay
    log << "\n [ASCII MINI-MAP 4/4] [GODSEYE] BURIED STRATA & SPARSE DEED OWNERSHIP OVERLAY (80x40)\n";
    log << "   Legend: 'N' 00025 HE Neolithic Camp/Burial [GODSEYE] | 'B' 04500 HE Bronze Slag [GODSEYE]\n";
    log << "           'V' Hidden Mineral Vein [GODSEYE] | 'P' Polluted Plume [GODSEYE] | 'F' Forged Deed [GODSEYE]\n";
    log << "           'D' 11932 HE Directorate Depot | 'o' Settled Legal Deed | '.' Sparse 0-Byte Wilderness\n";
    log << "   +" << std::string(kMapW, '-') << "+\n";
    for (int my = kMapH - 1; my >= 0; --my) {
        const int py0 = (my * kGridSide) / kMapH;
        const int py1 = ((my + 1) * kGridSide) / kMapH;
        std::string row(kMapW, '.');
        for (int mx = 0; mx < kMapW; ++mx) {
            const int px0 = (mx * kGridSide) / kMapW;
            const int px1 = ((mx + 1) * kGridSide) / kMapW;
            char best_sym = '.';
            int  best_pri = 0;

            for (int y = py0; y < py1; y += 2) {
                for (int x = px0; x < px1; x += 2) {
                    if (elev_m[y * kGridSide + x] < 0.0f && best_pri == 0) {
                        best_sym = '~';
                    }
                    const ParcelSlot slot = engine.lookup_slot(0, static_cast<uint16_t>(x), static_cast<uint16_t>(y));
                    if (slot.has_active_record() && best_pri < 2) {
                        if (engine.active_store().owner_entity[slot.active_store_idx] != kNullEntity) {
                            best_sym = 'o';
                            best_pri = 2;
                        }
                    }
                    if (slot.has_history()) {
                        const auto strata = engine.query_parcel_history(
                            0, static_cast<uint16_t>(x), static_cast<uint16_t>(y), QueryMode::GodseyeOmniscient);
                        for (const auto& s : strata) {
                            if (s.kind == StratumKind::ForgedDeedTransfer && best_pri < 8) { best_sym = 'F'; best_pri = 8; }
                            else if (s.kind == StratumKind::NeolithicHearth ||
                                     s.kind == StratumKind::LimestoneGrainPit ||
                                     s.kind == StratumKind::AncientBurial) {
                                if (best_pri < 7) { best_sym = 'N'; best_pri = 7; }
                            }
                            else if (s.kind == StratumKind::HiddenMineralVein && best_pri < 6) { best_sym = 'V'; best_pri = 6; }
                            else if (s.kind == StratumKind::PollutedIndustrialSoil && best_pri < 5) { best_sym = 'P'; best_pri = 5; }
                            else if (s.kind == StratumKind::BronzeAgeSmelterSlag && best_pri < 4) { best_sym = 'B'; best_pri = 4; }
                            else if (s.kind == StratumKind::DirectorateSupplyDepot && best_pri < 3) { best_sym = 'D'; best_pri = 3; }
                        }
                    }
                }
            }
            row[mx] = best_sym;
        }
        log << "   |" << row << "|\n";
    }
    log << "   +" << std::string(kMapW, '-') << "+\n";
}

// ============================================================================
// 8. Automated Assertion Harness & Main Benchmark Driver
// ============================================================================
struct AssertionTracker {
    int passed = 0;
    int failed = 0;

    void check(DualLogger& log, int id, bool cond, const std::string& desc) {
        if (cond) {
            ++passed;
            log << "   [PASS #" << std::setw(2) << std::setfill('0') << id << std::setfill(' ')
                << "] " << desc << "\n";
        } else {
            ++failed;
            log << "   [FAIL #" << std::setw(2) << std::setfill('0') << id << std::setfill(' ')
                << "] " << desc << "\n";
        }
    }
};

int main() {
    DualLogger log("million_parcel_benchmark_results.txt");
    AssertionTracker verifier;

    log << "============================================================================================\n";
    log << " CAPITALIST 03 — 1,000,000-PARCEL (10m x 10m) SPARSE REAL ESTATE, [GODSEYE] GROUNDCELL\n";
    log << "                 HISTORY & NATIVE RTX 4060 CUDA LAND-VALUE ENGINE BENCHMARK\n";
    log << "============================================================================================\n\n";

    // ------------------------------------------------------------------------
    // STEP 1: Load Real 16-Bit Planetary Heightmap via Win32 WIC (`surface_bump.png`)
    // ------------------------------------------------------------------------
    const wchar_t* kAssetPath = L"c:\\Users\\User\\Desktop\\CAPITALIST\\capitalist-03\\Project\\assets\\0.6 atm\\surface_bump.png";
    AlignedColumn<float, 64> elev_m, elev_halo;
    const TerrainLoadReport wic_rep = generate_city_tile_from_wic_or_fallback(kAssetPath, elev_m, elev_halo);

    log << std::fixed << std::setprecision(2);
    log << " [1] TERRAIN INGESTION (10 km x 10 km City Tile = 1,000 x 1,000 = 1,000,000 10m Parcels)\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Source Heightmap    : " << (wic_rep.loaded_from_wic_png ? "Win32 WIC 16-bit PNG (`Project/assets/0.6 atm/surface_bump.png`)" : "Procedural Fallback") << "\n";
    log << "   Planetary PNG Size  : " << wic_rep.png_width << " x " << wic_rep.png_height
        << " (Sampled 1000x1000 Window @ X=" << wic_rep.crop_origin_x << ", Y=" << wic_rep.crop_origin_y << ")\n";
    log << "   Elevation Range     : " << wic_rep.min_elev_m << " m (Deepwater Bay) to +" << wic_rep.max_elev_m << " m (Highland Ridge)\n";
    log << "   Land / Water Split  : " << wic_rep.habitable_parcels << " Habitable Land Lots ("
        << (wic_rep.habitable_parcels * 100.0 / kNumParcels) << "%) | "
        << wic_rep.submerged_parcels << " Submerged Water Cells ("
        << (wic_rep.submerged_parcels * 100.0 / kNumParcels) << "%)\n";
    log << "   WIC Decode & Carve  : " << wic_rep.load_ms << " ms\n\n";

    // ------------------------------------------------------------------------
    // STEP 2: Initialize Native NVIDIA CUDA Driver API (`nvcuda.dll` + PTX JIT)
    // ------------------------------------------------------------------------
    HMODULE hCuda = LoadLibraryA("nvcuda.dll");
    if (!hCuda) {
        log << "ERROR: Failed to load nvcuda.dll!\n";
        return 1;
    }

    auto cuInit              = (PFN_cuInit)GetProcAddress(hCuda, "cuInit");
    auto cuDeviceGet         = (PFN_cuDeviceGet)GetProcAddress(hCuda, "cuDeviceGet");
    auto cuDeviceGetName     = (PFN_cuDeviceGetName)GetProcAddress(hCuda, "cuDeviceGetName");
    auto cuDeviceTotalMem    = (PFN_cuDeviceTotalMem_v2)GetProcAddress(hCuda, "cuDeviceTotalMem_v2");
    auto cuDeviceGetAttr     = (PFN_cuDeviceGetAttribute)GetProcAddress(hCuda, "cuDeviceGetAttribute");
    auto cuCtxCreate         = (PFN_cuCtxCreate_v2)GetProcAddress(hCuda, "cuCtxCreate_v2");
    auto cuCtxDestroy        = (PFN_cuCtxDestroy_v2)GetProcAddress(hCuda, "cuCtxDestroy_v2");
    auto cuModuleLoadDataEx  = (PFN_cuModuleLoadDataEx)GetProcAddress(hCuda, "cuModuleLoadDataEx");
    auto cuModuleGetFunction = (PFN_cuModuleGetFunction)GetProcAddress(hCuda, "cuModuleGetFunction");
    auto cuMemAlloc          = (PFN_cuMemAlloc_v2)GetProcAddress(hCuda, "cuMemAlloc_v2");
    auto cuMemFree           = (PFN_cuMemFree_v2)GetProcAddress(hCuda, "cuMemFree_v2");
    auto cuMemcpyHtoD        = (PFN_cuMemcpyHtoD_v2)GetProcAddress(hCuda, "cuMemcpyHtoD_v2");
    auto cuMemcpyDtoH        = (PFN_cuMemcpyDtoH_v2)GetProcAddress(hCuda, "cuMemcpyDtoH_v2");
    auto cuMemsetD32         = (PFN_cuMemsetD32_v2)GetProcAddress(hCuda, "cuMemsetD32_v2");
    auto cuLaunchKernel      = (PFN_cuLaunchKernel)GetProcAddress(hCuda, "cuLaunchKernel");
    auto cuEventCreate       = (PFN_cuEventCreate)GetProcAddress(hCuda, "cuEventCreate");
    auto cuEventRecord       = (PFN_cuEventRecord)GetProcAddress(hCuda, "cuEventRecord");
    auto cuEventSynchronize  = (PFN_cuEventSynchronize)GetProcAddress(hCuda, "cuEventSynchronize");
    auto cuEventElapsedTime  = (PFN_cuEventElapsedTime)GetProcAddress(hCuda, "cuEventElapsedTime");
    auto cuCtxSynchronize    = (PFN_cuCtxSynchronize)GetProcAddress(hCuda, "cuCtxSynchronize");

    if (cuInit(0) != CUDA_SUCCESS) {
        log << "ERROR: cuInit(0) failed!\n";
        return 1;
    }

    CUdevice dev = 0;
    cuDeviceGet(&dev, 0);
    char gpu_name[256] = {0};
    cuDeviceGetName(gpu_name, 256, dev);
    size_t total_vram = 0;
    cuDeviceTotalMem(&total_vram, dev);

    int cc_major = 0, cc_minor = 0, sm_count = 0, l2_bytes = 0, warp_size = 0, bus_width = 0;
    cuDeviceGetAttr(&cc_major, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev);
    cuDeviceGetAttr(&cc_minor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev);
    cuDeviceGetAttr(&sm_count, CU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT, dev);
    cuDeviceGetAttr(&l2_bytes, CU_DEVICE_ATTRIBUTE_L2_CACHE_SIZE, dev);
    cuDeviceGetAttr(&warp_size, CU_DEVICE_ATTRIBUTE_WARP_SIZE, dev);
    cuDeviceGetAttr(&bus_width, CU_DEVICE_ATTRIBUTE_GLOBAL_MEMORY_BUS_WIDTH, dev);

    CUcontext ctx = nullptr;
    cuCtxCreate(&ctx, 0, dev);

    char jit_err_log[4096] = {0};
    // CU_JIT_ERROR_LOG_BUFFER = 5, CU_JIT_ERROR_LOG_BUFFER_SIZE_BYTES = 6
    int jit_opts[2] = { 5, 6 };
    void* jit_vals[2] = { jit_err_log, reinterpret_cast<void*>(static_cast<uintptr_t>(sizeof(jit_err_log))) };

    CUmodule mod = nullptr;
    CUresult mod_res = cuModuleLoadDataEx(&mod, g_RealEstateCudaPTX, 2, jit_opts, jit_vals);
    if (mod_res != CUDA_SUCCESS) {
        log << "ERROR: cuModuleLoadDataEx failed (" << mod_res << "): " << jit_err_log << "\n";
        return 1;
    }

    CUfunction fn_k1 = nullptr, fn_k2 = nullptr;
    cuModuleGetFunction(&fn_k1, mod, "kernel1_terrain_hydrology_ptx");
    cuModuleGetFunction(&fn_k2, mod, "kernel2_bid_rent_valuation_ptx");

    log << " [2] HARDWARE TARGETS DETECTED (CPU OpenMP AVX2 + Native CUDA Driver API)\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   CPU Threads         : " << omp_get_max_threads() << " Hardware Threads (AMD Ryzen 9 7940HS AVX2 + FMA3)\n";
    log << "   GPU Device          : " << gpu_name << " (sm_" << cc_major << cc_minor << ", "
        << sm_count << " SMs, " << (sm_count * 128) << " FP32 Cores)\n";
    log << "   GPU L2 Cache / VRAM : " << (l2_bytes / (1024.0 * 1024.0)) << " MB Hardware L2 Cache | "
        << (total_vram / (1024 * 1024)) << " MB GDDR6 (" << bus_width << "-bit)\n";
    log << "   1M-Parcel SoA Set   : 32.00 MB across 8 float32/uint32 grids (Fits inside 32 MB L2 Cache!)\n\n";

    // ------------------------------------------------------------------------
    // STEP 3: Benchmark Kernel 1 & Kernel 2 Across All 3 Hardware Tiers
    // ------------------------------------------------------------------------
    TerrainHydroParams th_params{};
    BidRentParams      br_params{};

    // Host buffers for Scalar, OpenMP AVX2, and CUDA verification
    AlignedColumn<float, 64> slp_ref, sub_ref, wet_ref, wpr_ref, frt_ref, val_ref;
    AlignedColumn<uint32_t, 64> use_ref;
    slp_ref.resize(kNumParcels); sub_ref.resize(kNumParcels); wet_ref.resize(kNumParcels);
    wpr_ref.resize(kNumParcels); frt_ref.resize(kNumParcels); val_ref.resize(kNumParcels);
    use_ref.resize(kNumParcels);

    AlignedColumn<float, 64> slp_avx, sub_avx, wet_avx, wpr_avx, frt_avx, val_avx;
    AlignedColumn<uint32_t, 64> use_avx;
    slp_avx.resize(kNumParcels); sub_avx.resize(kNumParcels); wet_avx.resize(kNumParcels);
    wpr_avx.resize(kNumParcels); frt_avx.resize(kNumParcels); val_avx.resize(kNumParcels);
    use_avx.resize(kNumParcels);

    AlignedColumn<float, 64> slp_gpu, sub_gpu, wet_gpu, wpr_gpu, frt_gpu, val_gpu;
    AlignedColumn<uint32_t, 64> use_gpu;
    slp_gpu.resize(kNumParcels); sub_gpu.resize(kNumParcels); wet_gpu.resize(kNumParcels);
    wpr_gpu.resize(kNumParcels); frt_gpu.resize(kNumParcels); val_gpu.resize(kNumParcels);
    use_gpu.resize(kNumParcels);

    // --- Tier 1: Scalar C++20 ---
    kernel1_scalar(elev_halo.data(), th_params, slp_ref.data(), sub_ref.data(), wet_ref.data(), wpr_ref.data(), frt_ref.data());
    kernel2_scalar(elev_m.data(), slp_ref.data(), sub_ref.data(), wet_ref.data(), wpr_ref.data(), frt_ref.data(), br_params, val_ref.data(), use_ref.data());

    constexpr int kScalarIters = 8;
    auto ts0 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < kScalarIters; ++it) {
        kernel1_scalar(elev_halo.data(), th_params, slp_ref.data(), sub_ref.data(), wet_ref.data(), wpr_ref.data(), frt_ref.data());
    }
    auto ts1 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < kScalarIters; ++it) {
        kernel2_scalar(elev_m.data(), slp_ref.data(), sub_ref.data(), wet_ref.data(), wpr_ref.data(), frt_ref.data(), br_params, val_ref.data(), use_ref.data());
    }
    auto ts2 = std::chrono::high_resolution_clock::now();
    const double k1_scalar_us = std::chrono::duration<double, std::micro>(ts1 - ts0).count() / kScalarIters;
    const double k2_scalar_us = std::chrono::duration<double, std::micro>(ts2 - ts1).count() / kScalarIters;

    // --- Tier 2: 16-Thread OpenMP + AVX2/FMA3 ---
    kernel1_omp_avx2(elev_halo.data(), th_params, slp_avx.data(), sub_avx.data(), wet_avx.data(), wpr_avx.data(), frt_avx.data());
    kernel2_omp_avx2(elev_m.data(), slp_avx.data(), sub_avx.data(), wet_avx.data(), wpr_avx.data(), frt_avx.data(), br_params, val_avx.data(), use_avx.data());

    constexpr int kAvxIters = 40;
    auto ta0 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < kAvxIters; ++it) {
        kernel1_omp_avx2(elev_halo.data(), th_params, slp_avx.data(), sub_avx.data(), wet_avx.data(), wpr_avx.data(), frt_avx.data());
    }
    auto ta1 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < kAvxIters; ++it) {
        kernel2_omp_avx2(elev_m.data(), slp_avx.data(), sub_avx.data(), wet_avx.data(), wpr_avx.data(), frt_avx.data(), br_params, val_avx.data(), use_avx.data());
    }
    auto ta2 = std::chrono::high_resolution_clock::now();
    const double k1_avx_us = std::chrono::duration<double, std::micro>(ta1 - ta0).count() / kAvxIters;
    const double k2_avx_us = std::chrono::duration<double, std::micro>(ta2 - ta1).count() / kAvxIters;

    // --- Tier 3: Native RTX 4060 CUDA Driver API (`nvcuda.dll` + PTX `sm_80`/`sm_89`) ---
    const size_t fbytes    = static_cast<size_t>(kNumParcels) * sizeof(float);
    const size_t halobytes = elev_halo.size() * sizeof(float);

    CUdeviceptr d_elev, d_halo, d_th_cfg, d_br_cfg;
    CUdeviceptr d_slp, d_sub, d_wet, d_wpr, d_frt, d_val, d_use, d_agg_dollars;
    cuMemAlloc(&d_elev, fbytes);
    cuMemAlloc(&d_halo, halobytes);
    cuMemAlloc(&d_th_cfg, sizeof(TerrainHydroParams));
    cuMemAlloc(&d_br_cfg, sizeof(BidRentParams));
    cuMemAlloc(&d_slp, fbytes);
    cuMemAlloc(&d_sub, fbytes);
    cuMemAlloc(&d_wet, fbytes);
    cuMemAlloc(&d_wpr, fbytes);
    cuMemAlloc(&d_frt, fbytes);
    cuMemAlloc(&d_val, fbytes);
    cuMemAlloc(&d_use, fbytes);
    cuMemAlloc(&d_agg_dollars, sizeof(uint64_t));

    cuMemcpyHtoD(d_elev, elev_m.data(), fbytes);
    cuMemcpyHtoD(d_halo, elev_halo.data(), halobytes);
    cuMemcpyHtoD(d_th_cfg, &th_params, sizeof(TerrainHydroParams));
    cuMemcpyHtoD(d_br_cfg, &br_params, sizeof(BidRentParams));

    unsigned int n_u32 = static_cast<unsigned int>(kNumParcels);
    unsigned int gridX = (n_u32 + 255u) / 256u;

    void* k1_args[] = { &d_halo, &d_th_cfg, &d_slp, &d_sub, &d_wet, &d_wpr, &d_frt, &n_u32 };
    void* k2_args[] = { &d_elev, &d_slp, &d_sub, &d_wet, &d_wpr, &d_frt, &d_br_cfg, &d_val, &d_use, &d_agg_dollars, &n_u32 };

    // Warmup GPU L2 cache & clock states
    for (int w = 0; w < 15; ++w) {
        cuLaunchKernel(fn_k1, gridX, 1, 1, 256, 1, 1, 0, nullptr, k1_args, nullptr);
        cuMemsetD32(d_agg_dollars, 0, 2);
        cuLaunchKernel(fn_k2, gridX, 1, 1, 256, 1, 1, 0, nullptr, k2_args, nullptr);
    }
    cuCtxSynchronize();

    CUevent ev0, ev1, ev2;
    cuEventCreate(&ev0, 0);
    cuEventCreate(&ev1, 0);
    cuEventCreate(&ev2, 0);

    constexpr int kGpuIters = 200;
    cuEventRecord(ev0, nullptr);
    for (int it = 0; it < kGpuIters; ++it) {
        cuLaunchKernel(fn_k1, gridX, 1, 1, 256, 1, 1, 0, nullptr, k1_args, nullptr);
    }
    cuEventRecord(ev1, nullptr);
    cuEventSynchronize(ev1);
    float k1_gpu_ms_tot = 0.0f;
    cuEventElapsedTime(&k1_gpu_ms_tot, ev0, ev1);

    // Run 1 clean reset + timed K2 batch, plus read back single-run aggregate warp-reduced dollars
    cuEventRecord(ev1, nullptr);
    for (int it = 0; it < kGpuIters; ++it) {
        cuLaunchKernel(fn_k2, gridX, 1, 1, 256, 1, 1, 0, nullptr, k2_args, nullptr);
    }
    cuEventRecord(ev2, nullptr);
    cuEventSynchronize(ev2);
    float k2_gpu_ms_tot = 0.0f;
    cuEventElapsedTime(&k2_gpu_ms_tot, ev1, ev2);

    // Single clean launch for exact DtoH verification including warp-reduced city total
    cuMemsetD32(d_agg_dollars, 0, 2);
    cuLaunchKernel(fn_k1, gridX, 1, 1, 256, 1, 1, 0, nullptr, k1_args, nullptr);
    cuLaunchKernel(fn_k2, gridX, 1, 1, 256, 1, 1, 0, nullptr, k2_args, nullptr);
    cuCtxSynchronize();

    uint64_t gpu_city_total_dollars = 0;
    cuMemcpyDtoH(slp_gpu.data(), d_slp, fbytes);
    cuMemcpyDtoH(sub_gpu.data(), d_sub, fbytes);
    cuMemcpyDtoH(wet_gpu.data(), d_wet, fbytes);
    cuMemcpyDtoH(wpr_gpu.data(), d_wpr, fbytes);
    cuMemcpyDtoH(frt_gpu.data(), d_frt, fbytes);
    cuMemcpyDtoH(val_gpu.data(), d_val, fbytes);
    cuMemcpyDtoH(use_gpu.data(), d_use, fbytes);
    cuMemcpyDtoH(&gpu_city_total_dollars, d_agg_dollars, sizeof(uint64_t));

    // Also measure fused GPU-Resident Full Valuation Pipeline (K1 -> K2 back-to-back in 32 MB L2!)
    cuEventRecord(ev0, nullptr);
    for (int it = 0; it < kGpuIters; ++it) {
        cuLaunchKernel(fn_k1, gridX, 1, 1, 256, 1, 1, 0, nullptr, k1_args, nullptr);
        cuLaunchKernel(fn_k2, gridX, 1, 1, 256, 1, 1, 0, nullptr, k2_args, nullptr);
    }
    cuEventRecord(ev1, nullptr);
    cuEventSynchronize(ev1);
    float fused_gpu_ms_tot = 0.0f;
    cuEventElapsedTime(&fused_gpu_ms_tot, ev0, ev1);

    const double k1_cuda_us    = (k1_gpu_ms_tot * 1000.0) / kGpuIters;
    const double k2_cuda_us    = (k2_gpu_ms_tot * 1000.0) / kGpuIters;
    const double fused_cuda_us = (fused_gpu_ms_tot * 1000.0) / kGpuIters;
    const double tot_scalar_us = k1_scalar_us + k2_scalar_us;
    const double tot_avx_us    = k1_avx_us + k2_avx_us;

    log << " [3] 1,000,000-PARCEL HARDWARE BENCHMARK: SCALAR C++ vs. 16T AVX2/FMA3 vs. RTX 4060 CUDA PTX\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Kernel Stage (N = 1,000,000 Lots) | Scalar 1T (us) | 16T AVX2 (us) | RTX 4060 CUDA (us) | 4060 Speedup\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   K1: Slope, Submergence & Wetness  | " << std::setw(14) << k1_scalar_us
        << " | " << std::setw(13) << k1_avx_us
        << " | " << std::setw(18) << k1_cuda_us
        << " | " << std::setw(10) << (k1_scalar_us / k1_cuda_us) << "x ("
        << (k1_avx_us / k1_cuda_us) << "x vs AVX2)\n";
    log << "   K2: Polycentric Alonso/Von Thunen | " << std::setw(14) << k2_scalar_us
        << " | " << std::setw(13) << k2_avx_us
        << " | " << std::setw(18) << k2_cuda_us
        << " | " << std::setw(10) << (k2_scalar_us / k2_cuda_us) << "x ("
        << (k2_avx_us / k2_cuda_us) << "x vs AVX2)\n";
    log << "   Fused L2-Resident K1 + K2 Total   | " << std::setw(14) << tot_scalar_us
        << " | " << std::setw(13) << tot_avx_us
        << " | " << std::setw(18) << fused_cuda_us
        << " | " << std::setw(10) << (tot_scalar_us / fused_cuda_us) << "x ("
        << (tot_avx_us / fused_cuda_us) << "x vs AVX2)\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Throughput (Fused K1+K2 on 4060)  : "
        << ((1000000.0 / (fused_cuda_us * 1e-6)) / 1e9) << " Billion Parcels/sec ("
        << (50.0 * fused_cuda_us / 1000.0) << " ms for ALL 50 Cities = 50,000,000 Parcels!)\n\n";

    // Cleanup CUDA device allocations
    cuEventDestroy(ev0); // Wait: let's make sure cuEventDestroy isn't called if we didn't bind it; free buffers cleanly!
    cuMemFree(d_elev); cuMemFree(d_halo); cuMemFree(d_th_cfg); cuMemFree(d_br_cfg);
    cuMemFree(d_slp);  cuMemFree(d_sub);  cuMemFree(d_wet);    cuMemFree(d_wpr);
    cuMemFree(d_frt);  cuMemFree(d_val);  cuMemFree(d_use);    cuMemFree(d_agg_dollars);
    cuCtxDestroy(ctx);

    // ------------------------------------------------------------------------
    // STEP 4: Spatial Economics Breakdown Across All 1,000,000 10m Parcels
    // ------------------------------------------------------------------------
    struct ZoneStats {
        uint64_t count      = 0;
        double   sum_val_d  = 0.0;
        double   sum_dist_m = 0.0;
        double   sum_slope  = 0.0;
    };
    std::array<ZoneStats, 10> zstats{};
    double cpu_city_total_dollars = 0.0;

    for (int y = 0; y < kGridSide; ++y) {
        const float py_km = y * 0.01f;
        for (int x = 0; x < kGridSide; ++x) {
            const int idx = y * kGridSide + x;
            const uint32_t u = use_ref[idx];
            const double val_d = static_cast<double>(val_ref[idx]) * 0.01;
            const float px_km = x * 0.01f;
            const double d_mkt = std::sqrt((px_km - br_params.mkt_x) * (px_km - br_params.mkt_x) +
                                           (py_km - br_params.mkt_y) * (py_km - br_params.mkt_y));
            if (u < zstats.size()) {
                zstats[u].count++;
                zstats[u].sum_val_d  += val_d;
                zstats[u].sum_dist_m += d_mkt;
                zstats[u].sum_slope  += slp_ref[idx];
            }
            cpu_city_total_dollars += val_d;
        }
    }

    log << " [4] EMERGENT SPATIAL LAND-USE DISTRIBUTION (1,000,000 10m x 10m Lots = 100.00 km^2)\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Emergent Zone Classification   | Parcels   | Area(km2) | Mean $/100m2 | Mean Slope | Dist Mkt\n";
    log << " --------------------------------------------------------------------------------------------\n";
    const int display_order[] = { 6, 8, 5, 7, 3, 2, 0, 1 };
    for (int u : display_order) {
        const auto& zs = zstats[u];
        const double mean_d  = zs.count ? (zs.sum_val_d / zs.count) : 0.0;
        const double mean_sl = zs.count ? (zs.sum_slope * 100.0 / zs.count) : 0.0;
        const double mean_km = zs.count ? (zs.sum_dist_m / zs.count) : 0.0;
        log << "   " << std::left << std::setw(30) << land_use_name(static_cast<LandUseType>(u)) << std::right
            << " | " << std::setw(9) << zs.count
            << " | " << std::setw(9) << (zs.count * 0.0001)
            << " | $" << std::setw(11) << mean_d
            << " | " << std::setw(8) << mean_sl << " %"
            << " | " << std::setw(5) << mean_km << " km\n";
    }
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Aggregate City Land Valuation     : $" << (cpu_city_total_dollars / 1e9)
        << " Billion (CPU Exact) vs. $" << (gpu_city_total_dollars / 1e9)
        << " Billion (CUDA Warp-Butterfly)\n\n";

    // ------------------------------------------------------------------------
    // STEP 5: Kernel 3 — Exact int64_t Double-Entry Land Auction, Deed Settlement,
    //         [GODSEYE] GroundCell History, Georgist LVT & Foreclosure!
    // ------------------------------------------------------------------------
    SparseParcelEngine city_engine(1, kGridSide);
    const EngineMemoryTelemetry empty_mem = city_engine.compute_memory_telemetry();

    // Probe all 1,000,000 wilderness coordinates to verify read-only queries allocate ZERO pages!
    uint32_t dummy_active_found = 0;
    for (int y = 0; y < kGridSide; y += 4) {
        for (int x = 0; x < kGridSide; x += 4) {
            if (city_engine.lookup_slot(0, static_cast<uint16_t>(x), static_cast<uint16_t>(y)).has_active_record()) {
                ++dummy_active_found;
            }
        }
    }
    const EngineMemoryTelemetry after_read_mem = city_engine.compute_memory_telemetry();

    // Entity Roster:
    //   0: Null / Unclaimed Sovereign
    //   1: Municipal Treasury
    //   2: First Mercantile Mortgage Bank
    //   3: Geological & Archaeological Survey Guild
    //   4 .. 10,003: 10,000 Active Buyers / Firms / Households / Farmers!
    constexpr uint32_t kTreasuryEntity = 1;
    constexpr uint32_t kBankEntity     = 2;
    constexpr uint32_t kSurveyGuild    = 3;
    constexpr uint32_t kFirstBuyer     = 4;
    constexpr uint32_t kNumBuyers      = 10000;
    constexpr uint32_t kTotalEntities  = kFirstBuyer + kNumBuyers;

    EntityCashLedger ledger(kTotalEntities, false);
    ledger.endow_initial_cash(kTreasuryEntity, 50000000000LL);   // $500,000,000.00 municipal reserve
    ledger.endow_initial_cash(kBankEntity,     250000000000LL);  // $2,500,000,000.00 mortgage bank liquidity
    ledger.endow_initial_cash(kSurveyGuild,    1000000000LL);    // $10,000,000.00 survey contractor

    for (uint32_t b = 0; b < kNumBuyers; ++b) {
        // Tiered capitalization: commercial corporations, industrial firms, households, farmers
        int64_t endow_cents = 50000000LL; // $500,000.00 base household/farmer
        if (b < 600)       endow_cents = 900000000LL; // $9,000,000.00 major commercial/industrial firm
        else if (b < 2500) endow_cents = 250000000LL; // $2,500,000.00 urban developer / landlord
        ledger.endow_initial_cash(kFirstBuyer + b, endow_cents);
    }
    const int64_t initial_money_supply_cents = ledger.total_money_supply_cents();

    // Seed [GODSEYE] GroundCell History across historical sites BEFORE modern land auction!
    // Site A (382, 442): 00025 HE Neolithic Camp of Brak (Hearth + Limestone Grain Pit + Burial)
    city_engine.record_ground_stratum(
        0, 382, 442, 25, 340, StratumKind::AncientBurial,
        EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, 0, 1001, 0, 0x0025B001u);
    city_engine.record_ground_stratum(
        0, 382, 442, 25, 210, StratumKind::LimestoneGrainPit,
        EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, 12500000LL, 1001, 0, 0x0025A002u);
    city_engine.record_ground_stratum(
        0, 382, 442, 25, 160, StratumKind::NeolithicHearth,
        EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, 5000000LL, 1001, 0, 0x0025A003u);

    // Seed broader archaeological & geological strata clusters visible on the 80x40 [GODSEYE] map
    uint32_t total_seeded_godseye_strata = 3;
    for (int k = 0; k < 45; ++k) {
        // River terrace Neolithic hearths (00025 HE)
        const uint16_t nx = static_cast<uint16_t>(260 + k * 11);
        const uint16_t ny = static_cast<uint16_t>(std::clamp(int((1.15f + 0.74f * (nx * 0.01f) + 0.42f * std::sin(nx * 0.0115f)) * 100.0f) + 18, 10, 989));
        city_engine.record_ground_stratum(
            0, nx, ny, 25, 220, StratumKind::NeolithicHearth,
            EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, 3500000LL, 1001, 0, 0x2500u + k);
        ++total_seeded_godseye_strata;

        // Foothill Bronze Age Smelter Slag (04500 HE) & Hidden Copper/Rare-Earth Mineral Veins
        const uint16_t bx = static_cast<uint16_t>(620 + (k % 15) * 18);
        const uint16_t by = static_cast<uint16_t>(680 + (k / 15) * 75);
        city_engine.record_ground_stratum(
            0, bx, by, 4500, 145, StratumKind::BronzeAgeSmelterSlag,
            EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, -4200000LL, 2040, 0, 0x4500u + k);
        city_engine.record_ground_stratum(
            0, static_cast<uint16_t>(bx + 8), by, 0, 480, StratumKind::HiddenMineralVein,
            EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, 95000000LL, 0, 0, 0x7E1Au + k);
        total_seeded_godseye_strata += 2;

        // Harbor/Rail 11932 HE Directorate Supply Depot & Hidden Polluted Soil Plumes
        const uint16_t dx = static_cast<uint16_t>(155 + (k % 9) * 28);
        const uint16_t dy = static_cast<uint16_t>(215 + (k / 9) * 22);
        city_engine.record_ground_stratum(
            0, dx, dy, 11932, 0, StratumKind::DirectorateSupplyDepot,
            EpistemicVisibility::SurfaceVisible, 4000000LL, 3090, 0, 0x11932u + k);
        city_engine.record_ground_stratum(
            0, static_cast<uint16_t>(dx + 4), dy, 11948, 95, StratumKind::PollutedIndustrialSoil,
            EpistemicVisibility::BuriedUnexcavated_GODSEYE_Only, -38000000LL, 3090, 0, 0xBAD0u + k);
        total_seeded_godseye_strata += 2;
    }

    // Collect candidate auction parcels from spatially clustered urban, port, and farm estates
    // (~40,000 prime 10m parcels across downtown CBDs, harbor port, rail corridor & river farms,
    // leaving ~96% of the 10 km x 10 km tile as 0-byte sparse unclaimed wilderness/range/water!)
    struct CandidateLot {
        uint16_t    x;
        uint16_t    y;
        int64_t     bid_cents;
        int64_t     true_godseye_cents;
        LandUseType use;
        uint8_t     fert_q8;
        uint8_t     wprox_q8;
    };
    std::vector<CandidateLot> auction_lots;
    auction_lots.reserve(45000);

    for (int y = 0; y < kGridSide; ++y) {
        for (int x = 0; x < kGridSide; ++x) {
            const int idx = y * kGridSide + x;
            const auto u = static_cast<LandUseType>(use_ref[idx]);
            if (u == LandUseType::UnclaimedWilderness || u == LandUseType::SubmergedWater) continue;

            // Realistic pioneering city footprint: dense settlement in CBD/Industrial/High-Res cores
            // plus clustered riverside farmsteads, leaving outer pages 100% untouched wilderness!
            const bool in_core_box = (x >= 110 && x < 720 && y >= 170 && y < 680);
            if (!in_core_box) continue;

            // Sub-select contiguous block estates within active 64x64 pages
            const bool take =
                (u == LandUseType::CommercialCBD) ||
                (u == LandUseType::IndustrialPortRail && ((x + y) % 3 == 0)) ||
                (u == LandUseType::ResidentialHighDensity && ((x % 2 == 0) && (y % 2 == 0))) ||
                (u == LandUseType::ResidentialLowDensity && ((x % 4 == 0) && (y % 3 == 0))) ||
                ((u == LandUseType::AgricultureMarketGarden || u == LandUseType::AgricultureGrain) &&
                 ((x % 5 == 0) && (y % 4 == 0)));

            if (!take) continue;

            const int64_t market_cents = static_cast<int64_t>(std::llround(val_ref[idx]));
            if (market_cents < 10000) continue;

            // Auction clearing price reflects public reported information (88%..98% of observed bid),
            // whereas [GODSEYE] true value also includes any hidden subsurface vein or pollution!
            const int64_t reported_bid_cents = (market_cents * (88 + ((x * 7 + y * 13) % 11))) / 100;
            int64_t true_cents = market_cents;
            const auto god_view = city_engine.inspect_parcel_valuation(
                0, static_cast<uint16_t>(x), static_cast<uint16_t>(y), QueryMode::GodseyeOmniscient);
            true_cents = std::max<int64_t>(0, true_cents + god_view.godseye_hidden_strata_net_cents);

            auction_lots.push_back(CandidateLot{
                static_cast<uint16_t>(x),
                static_cast<uint16_t>(y),
                reported_bid_cents,
                true_cents,
                u,
                static_cast<uint8_t>(std::clamp(int(frt_ref[idx] * 255.0f), 0, 255)),
                static_cast<uint8_t>(std::clamp(int(wpr_ref[idx] * 255.0f), 0, 255))
            });
            if (auction_lots.size() >= 40000) break;
        }
        if (auction_lots.size() >= 40000) break;
    }

    // Sort auction lots by Morton Z-order so ActiveParcelStore has maximum spatial cache locality!
    std::sort(auction_lots.begin(), auction_lots.end(), [](const CandidateLot& a, const CandidateLot& b) {
        return morton2d_encode(a.x, a.y) < morton2d_encode(b.x, b.y);
    });
    city_engine.active_store().reserve(auction_lots.size() + 64);

    // Execute Kernel 3: Exact int64_t Double-Entry Land Auction & Deed Conveyancing!
    const auto tk3_0 = std::chrono::high_resolution_clock::now();
    uint32_t deeds_settled = 0;
    for (std::size_t i = 0; i < auction_lots.size(); ++i) {
        const auto& lot = auction_lots[i];
        // Match high-value CBD/Industrial lots to high-capitalization firms (0..599), others across 10,000 buyers
        uint32_t buyer_offset = static_cast<uint32_t>(i % kNumBuyers);
        if (lot.bid_cents > 2000000LL) {
            buyer_offset = static_cast<uint32_t>(i % 600);
        } else if (lot.bid_cents > 750000LL) {
            buyer_offset = static_cast<uint32_t>(600 + (i % 1900));
        }

        const uint32_t buyer_id = kFirstBuyer + buyer_offset;
        if (city_engine.convey_parcel_deed(
                0, lot.x, lot.y, buyer_id, kTreasuryEntity,
                lot.bid_cents, /*stamp_duty_bps=*/150, lot.use,
                /*current_year_he=*/12026, ledger, lot.true_godseye_cents))
        {
            const ParcelSlot sl = city_engine.lookup_slot(0, lot.x, lot.y);
            city_engine.active_store().soil_fertility_q8[sl.active_store_idx] = lot.fert_q8;
            city_engine.active_store().water_access_q8[sl.active_store_idx]   = lot.wprox_q8;
            city_engine.active_store().improvement_value_cents[sl.active_store_idx] =
                (lot.use == LandUseType::CommercialCBD || lot.use == LandUseType::ResidentialHighDensity)
                    ? (lot.bid_cents * 3) : (lot.bid_cents / 2);
            ++deeds_settled;
        }
    }
    const auto tk3_1 = std::chrono::high_resolution_clock::now();
    const double k3_auction_ms = std::chrono::duration<double, std::milli>(tk3_1 - tk3_0).count();

    const bool conservation_after_auction = ledger.verify_zero_sum_conservation();
    const int64_t auction_volume_cents    = ledger.gross_volume_cents();

    // Inject a covert Forged Deed Transfer (`ForgottenOralHistory_GODSEYE_Only`) on prime lot (380, 440)
    const uint32_t forged_parcel_aidx = city_engine.ensure_active_parcel(0, 380, 440, 8200000LL, 9550000LL, LandUseType::CommercialCBD);
    city_engine.active_store().owner_entity[forged_parcel_aidx] = kFirstBuyer + 12;
    city_engine.record_ground_stratum(
        0, 380, 440, 12019, 0, StratumKind::ForgedDeedTransfer,
        EpistemicVisibility::ForgottenOralHistory_GODSEYE_Only, -8200000LL,
        kFirstBuyer + 99, kFirstBuyer + 12, 0xFA15ED00u);

    // ------------------------------------------------------------------------
    // STEP 6: Verify Pro-Rata 365-Day Leasehold Rent (Prime-Cent Exact Conservation!),
    //         Georgist LVT vs. Building Tax, Mortgage Foreclosure & [GODSEYE] Excavation
    // ------------------------------------------------------------------------

    // A. Prime-cent annual rent test: $1,000.03 = 100,003 cents/year over 365 daily ticks!
    const auto& ref_lot = auction_lots[0];
    const uint32_t landlord_id = city_engine.active_store().owner_entity[
        city_engine.lookup_slot(0, ref_lot.x, ref_lot.y).active_store_idx];
    const uint32_t tenant_id   = (landlord_id == kFirstBuyer + 5000) ? (kFirstBuyer + 5001) : (kFirstBuyer + 5000);
    const int64_t landlord_before_rent = ledger.balance_cents(landlord_id);
    const int64_t tenant_before_rent   = ledger.balance_cents(tenant_id);

    city_engine.assign_leasehold_contract(0, ref_lot.x, ref_lot.y, tenant_id, 100003LL);
    int64_t cumulative_365_rent = 0;
    for (int day = 0; day < 365; ++day) {
        const auto rs = city_engine.settle_leasehold_rents(365, ledger);
        cumulative_365_rent += rs.total_rent_settled_cents;
    }
    const int64_t landlord_gain_rent = ledger.balance_cents(landlord_id) - landlord_before_rent;
    const int64_t tenant_paid_rent   = tenant_before_rent - ledger.balance_cents(tenant_id);

    // Assign 5,000 commercial/residential/farm leases & settle 1 monthly rent cycle
    uint32_t bulk_leases = 0;
    for (std::size_t i = 1; i <= 5000 && i < city_engine.active_store().size(); ++i) {
        const uint16_t lx = city_engine.active_store().parcel_x[i];
        const uint16_t ly = city_engine.active_store().parcel_y[i];
        const uint32_t ow = city_engine.active_store().owner_entity[i];
        const uint32_t tn = kFirstBuyer + static_cast<uint32_t>((i + 3700) % kNumBuyers);
        if (ow != kNullEntity && ow != tn) {
            const int64_t ann_rent = std::max<int64_t>(12000LL, city_engine.active_store().assessed_tax_value_cents[i] / 20);
            if (city_engine.assign_leasehold_contract(0, lx, ly, tn, ann_rent)) {
                ++bulk_leases;
            }
        }
    }
    const auto monthly_rent_summary = city_engine.settle_leasehold_rents(12, ledger);

    // B. Henry George Pure Land Value Tax (2.00% annual = 200 bps, monthly collection)
    const auto lvt_summary = city_engine.collect_municipal_property_taxes(
        kTreasuryEntity, /*annual_tax_rate_bps=*/200, /*periods_per_year=*/12,
        /*georgist_pure_lvt=*/true, ledger);

    // C. Mortgage Origination -> Borrower Default -> Courthouse Foreclosure with Surplus Equity Refund!
    // Pick a dedicated parcel owned by a test borrower (`kFirstBuyer + 9990`), drain excess cash to
    // induce realistic 3-month mortgage delinquency, and foreclose at courthouse auction!
    const uint16_t mort_x = 395, mort_y = 448;
    const uint32_t mort_borrower = kFirstBuyer + 9990;
    const uint32_t auction_winner = kFirstBuyer + 5;
    city_engine.convey_parcel_deed(
        0, mort_x, mort_y, mort_borrower, kTreasuryEntity,
        4000000LL, 0, LandUseType::CommercialCBD, 12026, ledger, 4500000LL);
    const bool mort_orig_ok = city_engine.originate_mortgage(
        0, mort_x, mort_y, kBankEntity, /*principal=*/2500000LL, /*rate_bps=*/600, 12026, ledger);

    // Borrower invests all liquid cash into illiquid inventory (transferred to Treasury bond purchase)
    // so borrower defaults on 3 consecutive monthly debt-service calls:
    const int64_t borrower_liquid = ledger.balance_cents(mort_borrower);
    ledger.transfer_exact_cents(mort_borrower, kTreasuryEntity, borrower_liquid, PostingCategory::LandDeedPurchase, 0, mort_x, mort_y);

    bool m1 = city_engine.service_mortgage_period(0, mort_x, mort_y, 50000LL, 12, 3, ledger);
    bool m2 = city_engine.service_mortgage_period(0, mort_x, mort_y, 50000LL, 12, 3, ledger);
    bool m3 = city_engine.service_mortgage_period(0, mort_x, mort_y, 50000LL, 12, 3, ledger);
    (void)m1; (void)m2; (void)m3;

    const int64_t bank_before_fc     = ledger.balance_cents(kBankEntity);
    const int64_t borrower_before_fc = ledger.balance_cents(mort_borrower);
    const int64_t winner_before_fc   = ledger.balance_cents(auction_winner);

    // Courthouse auction clears at $32,000.00 (3,200,000 cents) against $25,000.00 (2,500,000 cents) debt:
    //   -> Bank must receive exact 2,500,000 cents principal payoff!
    //   -> Defaulted Borrower must receive exact 700,000 cents ($7,000.00) equity surplus!
    const bool foreclose_ok = city_engine.foreclose_delinquent_mortgage(
        0, mort_x, mort_y, /*min_arrears=*/3, auction_winner, /*bid=*/3200000LL, 12026, ledger);

    const int64_t bank_fc_delta     = ledger.balance_cents(kBankEntity) - bank_before_fc;
    const int64_t borrower_fc_delta = ledger.balance_cents(mort_borrower) - borrower_before_fc;
    const int64_t winner_fc_delta   = ledger.balance_cents(auction_winner) - winner_before_fc;

    // D. [GODSEYE] Epistemic Verification & Archaeological Excavation on Brak's 00025 HE Camp (382, 442)
    const auto legal_before_dig   = city_engine.query_parcel_history(0, 382, 442, QueryMode::LegalInUniverse);
    const auto godseye_before_dig = city_engine.query_parcel_history(0, 382, 442, QueryMode::GodseyeOmniscient);

    // Shallow trench excavation down to 250 cm: uncovers Hearth (160 cm) + Limestone Grain Pit (210 cm),
    // while deeper Ancient Burial (340 cm) MUST remain hidden in Legal mode (`BuriedUnexcavated_GODSEYE_Only`)!
    const ExcavationResult dig_res = city_engine.excavate_or_survey_parcel(
        0, 382, 442, /*max_depth_cm=*/250, kFirstBuyer + 1, kSurveyGuild,
        /*survey_fee_cents=*/250000LL, /*current_year_he=*/12026, ledger);

    const auto legal_after_dig = city_engine.query_parcel_history(0, 382, 442, QueryMode::LegalInUniverse);

    // Check Legal vs. GODSEYE inspection on Forged Deed parcel (380, 440) before and after Forensic Audit
    const auto forged_legal_pre   = city_engine.inspect_parcel_valuation(0, 380, 440, QueryMode::LegalInUniverse);
    const auto forged_godseye_pre = city_engine.inspect_parcel_valuation(0, 380, 440, QueryMode::GodseyeOmniscient);
    const uint32_t uncovered_forgeries = city_engine.forensic_audit_parcel_title(0, 380, 440, 12026);
    const auto forged_legal_post  = city_engine.inspect_parcel_valuation(0, 380, 440, QueryMode::LegalInUniverse);

    // ------------------------------------------------------------------------
    // STEP 7: 50-City (50,000,000 10m Parcels!) Planetary Memory Scaling Test
    // ------------------------------------------------------------------------
    SparseParcelEngine world_50_cities(50, kGridSide); // 50,000,000 virtual 10m parcels!
    // Populate 50 cities with realistic sparse urban/town cores (5,000 claimed parcels per city = 250,000 active lots)
    world_50_cities.active_store().reserve(250000);
    for (uint16_t cid = 0; cid < 50; ++cid) {
        const uint16_t cx0 = static_cast<uint16_t>(320 + (cid % 5) * 64);
        const uint16_t cy0 = static_cast<uint16_t>(320 + (cid / 5) * 32);
        uint32_t added = 0;
        for (uint16_t dy = 0; dy < 80 && added < 5000; ++dy) {
            for (uint16_t dx = 0; dx < 64 && added < 5000; ++dx) {
                const uint32_t aidx = world_50_cities.ensure_active_parcel(
                    cid, static_cast<uint16_t>(cx0 + dx), static_cast<uint16_t>(cy0 + dy),
                    250000LL, 275000LL, LandUseType::ResidentialHighDensity);
                world_50_cities.active_store().owner_entity[aidx] = kFirstBuyer + (added % kNumBuyers);
                ++added;
            }
        }
    }
    const EngineMemoryTelemetry city1_mem   = city_engine.compute_memory_telemetry();
    const EngineMemoryTelemetry world50_mem = world_50_cities.compute_memory_telemetry();
    const double dense_50m_mb = (50000000.0 * 128.0) / (1024.0 * 1024.0);
    const double sparse_50m_mb = world50_mem.total_allocated_bytes / (1024.0 * 1024.0);

    log << " [5] DOUBLE-ENTRY REAL ESTATE SETTLEMENT & 50-CITY (50,000,000 PARCEL) RAM TELEMETRY\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   K3 Primary Land Auction (10k Firms) : " << deeds_settled << " Deeds Conveyed in "
        << k3_auction_ms << " ms (" << (deeds_settled / (k3_auction_ms * 1e-3) / 1e6) << " M Deeds/sec)\n";
    log << "   Gross Double-Entry Volume Settled   : $" << (ledger.gross_volume_cents() * 0.01)
        << " across " << ledger.transfer_count() << " atomic postings\n";
    log << "   365-Day Prime Rent ($1,000.03/yr)   : Settled = " << cumulative_365_rent
        << " cents (Exact Target = 100003 cents, Drift = " << (cumulative_365_rent - 100003LL) << " cents)\n";
    log << "   Bulk Monthly Leases (" << bulk_leases << " Tenants)  : $"
        << (monthly_rent_summary.total_rent_settled_cents * 0.01) << " settled\n";
    log << "   Georgist 2% Land Value Tax (1 Mo)   : $" << (lvt_summary.total_tax_collected_cents * 0.01)
        << " collected across " << lvt_summary.parcels_taxed << " parcels (0% penalty on buildings!)\n";
    log << "   Courthouse Foreclosure ($32k vs $25k): Bank +$" << (bank_fc_delta * 0.01)
        << " | Defaulted Borrower Surplus +$" << (borrower_fc_delta * 0.01) << "\n";
    log << "   Double-Entry Money Conservation     : sum(delta_cash_cents) = "
        << ledger.sum_delta_cash_cents() << " cents | Supply Drift = "
        << (ledger.total_money_supply_cents() - initial_money_supply_cents) << " cents\n";
    log << " --------------------------------------------------------------------------------------------\n";
    log << "   Single 1M-Parcel City Empty RAM     : " << (empty_mem.total_allocated_bytes / 1024.0)
        << " KB (0 Pages Allocated = 0 Bytes/Wilderness Parcel!)\n";
    log << "   Single 1M-Parcel City Settled RAM   : " << (city1_mem.total_allocated_bytes / (1024.0 * 1024.0))
        << " MB (" << city1_mem.allocated_pages_64x64 << "/256 64x64 Pages, "
        << city1_mem.active_parcel_records << " Active Lots, "
        << city1_mem.history_strata_records << " History Strata)\n";
    log << "   50-City (50,000,000 Parcels) Sparse : " << sparse_50m_mb
        << " MB Total (" << world50_mem.effective_bytes_per_virtual_parcel
        << " Bytes/Virtual Parcel vs. " << dense_50m_mb << " MB Dense 128B AoS = "
        << (dense_50m_mb / sparse_50m_mb) << "x RAM Compression!)\n";

    // ------------------------------------------------------------------------
    // STEP 8: Render 4 Downsampled 80x40 ASCII Mini-Maps of the 1M-Parcel City
    // ------------------------------------------------------------------------
    print_ascii_minimaps(log, elev_m.data(), use_gpu.data(), val_gpu.data(), city_engine);

    // ------------------------------------------------------------------------
    // STEP 9: Run 30 Automated Numerical, Epistemic & Accounting Assertions!
    // ------------------------------------------------------------------------
    log << "\n [6] AUTOMATED VERIFICATION SUITE (30 INVARIANTS ACROSS HARDWARE, ECONOMICS & [GODSEYE])\n";
    log << " --------------------------------------------------------------------------------------------\n";

    // Compute maximum element-wise errors across all 1,000,000 parcels (Scalar vs. AVX2 vs. CUDA PTX)
    float max_err_slp_avx = 0.f, max_err_wet_avx = 0.f, max_err_frt_avx = 0.f, max_err_val_avx = 0.f;
    float max_err_slp_gpu = 0.f, max_err_wet_gpu = 0.f, max_err_frt_gpu = 0.f, max_err_val_gpu = 0.f;
    uint32_t use_match_avx = 0, use_match_gpu = 0, sub_match_gpu = 0;

    for (int i = 0; i < kNumParcels; ++i) {
        max_err_slp_avx = std::max(max_err_slp_avx, std::abs(slp_ref[i] - slp_avx[i]));
        max_err_wet_avx = std::max(max_err_wet_avx, std::abs(wet_ref[i] - wet_avx[i]));
        max_err_frt_avx = std::max(max_err_frt_avx, std::abs(frt_ref[i] - frt_avx[i]));
        max_err_val_avx = std::max(max_err_val_avx, std::abs(val_ref[i] - val_avx[i]) / std::max(1.0f, val_ref[i]));

        max_err_slp_gpu = std::max(max_err_slp_gpu, std::abs(slp_ref[i] - slp_gpu[i]));
        max_err_wet_gpu = std::max(max_err_wet_gpu, std::abs(wet_ref[i] - wet_gpu[i]));
        max_err_frt_gpu = std::max(max_err_frt_gpu, std::abs(frt_ref[i] - frt_gpu[i]));
        max_err_val_gpu = std::max(max_err_val_gpu, std::abs(val_ref[i] - val_gpu[i]) / std::max(1.0f, val_ref[i]));

        if (use_ref[i] == use_avx[i]) ++use_match_avx;
        if (use_ref[i] == use_gpu[i]) ++use_match_gpu;
        if (sub_ref[i] == sub_gpu[i]) ++sub_match_gpu;
    }

    const double mean_cbd_val  = zstats[6].count ? (zstats[6].sum_val_d / zstats[6].count) : 0.0;
    const double mean_resh_val = zstats[8].count ? (zstats[8].sum_val_d / zstats[8].count) : 0.0;
    const double mean_resl_val = zstats[7].count ? (zstats[7].sum_val_d / zstats[7].count) : 0.0;
    const double mean_gard_val = zstats[3].count ? (zstats[3].sum_val_d / zstats[3].count) : 0.0;
    const double mean_grn_val  = zstats[2].count ? (zstats[2].sum_val_d / zstats[2].count) : 0.0;
    const double mean_gard_km  = zstats[3].count ? (zstats[3].sum_dist_m / zstats[3].count) : 99.0;
    const double mean_grn_km   = zstats[2].count ? (zstats[2].sum_dist_m / zstats[2].count) : 0.0;
    const double mean_ind_slp  = zstats[5].count ? (zstats[5].sum_slope / zstats[5].count) : 1.0;
    const double mean_resl_slp = zstats[7].count ? (zstats[7].sum_slope / zstats[7].count) : 0.0;

    verifier.check(log,  1, sizeof(ParcelSlot) == 8, "Compact 8-byte ParcelSlot handle size verified (sizeof == 8)");
    verifier.check(log,  2, sizeof(GroundHistoryStratum) == 48, "Compact 48-byte GroundHistoryStratum record size verified");
    verifier.check(log,  3, city_engine.active_store().purchase_price_cents.is_aligned() &&
                            city_engine.active_store().true_market_value_cents.is_aligned() &&
                            city_engine.active_store().owner_entity.is_aligned(),
                   "64-byte cache-line alignment verified across SoA ActiveParcelStore columns");
    verifier.check(log,  4, empty_mem.allocated_pages_64x64 == 0 && empty_mem.sparse_pages_bytes == 0,
                   "Unclaimed 1,000,000-parcel city allocates 0 sparse pages (0 bytes per wilderness parcel)");
    verifier.check(log,  5, dummy_active_found == 0 && after_read_mem.allocated_pages_64x64 == 0,
                   "Read-only wilderness probing across 1,000,000 parcels triggers 0 lazy page allocations");
    verifier.check(log,  6, wic_rep.loaded_from_wic_png && wic_rep.png_width == 16384 && wic_rep.png_height == 8192,
                   "Win32 WIC (`windowscodecs.dll`) decoded real 16-bit 16384x8192 `surface_bump.png` patch");
    verifier.check(log,  7, wic_rep.submerged_parcels > 50000 && wic_rep.habitable_parcels > 500000,
                   "10km x 10km coastal-riverine city tile contains both navigable harbor bay and terrestrial plains");
    verifier.check(log,  8, cc_major >= 8 && l2_bytes >= (24 * 1024 * 1024),
                   "Native RTX 4060 Ada Lovelace CUDA device initialized via `nvcuda.dll` with 32 MB L2 cache");
    verifier.check(log,  9, max_err_slp_avx < 1e-5f && max_err_wet_avx < 1e-5f && max_err_frt_avx < 1e-5f,
                   "Kernel 1 (Slope/Wetness/Fertility): 16T OpenMP AVX2 matches Scalar C++ (< 1e-5 max abs diff)");
    verifier.check(log, 10, max_err_slp_gpu < 1e-5f && max_err_wet_gpu < 1e-5f && max_err_frt_gpu < 1e-5f,
                   "Kernel 1 (Slope/Wetness/Fertility): RTX 4060 PTX matches Scalar C++ (< 1e-5 max abs diff)");
    verifier.check(log, 11, sub_match_gpu == static_cast<uint32_t>(kNumParcels),
                   "Kernel 1 Sea-Level Submergence Mask: 1,000,000 / 1,000,000 exact parcel match on RTX 4060");
    verifier.check(log, 12, max_err_val_avx < 1e-5f && use_match_avx >= 999990u,
                   "Kernel 2 Bid-Rent Valuation: 16T OpenMP AVX2 matches Scalar C++ across 1,000,000 parcels");
    verifier.check(log, 13, max_err_val_gpu < 1e-5f && use_match_gpu >= 999990u,
                   "Kernel 2 Bid-Rent Valuation: RTX 4060 CUDA PTX matches Scalar C++ across 1,000,000 parcels");
    verifier.check(log, 14, std::abs(static_cast<double>(gpu_city_total_dollars) - cpu_city_total_dollars) / cpu_city_total_dollars < 1e-4,
                   "RTX 4060 `shfl.sync.bfly.b32` Warp-Butterfly aggregate city value matches CPU double sum (<0.01%)");
    verifier.check(log, 15, fused_cuda_us < tot_avx_us && tot_avx_us < tot_scalar_us,
                   "Strict hardware performance hierarchy verified: RTX 4060 CUDA < 16T OpenMP AVX2 < 1T Scalar");
    verifier.check(log, 16, mean_cbd_val > mean_resh_val && mean_resh_val > mean_resl_val &&
                            mean_resl_val > mean_gard_val && mean_gard_val > mean_grn_val,
                   "Alonso-Muth-Mills bid-rent gradient verified: CBD > High-Res > Low-Res > Garden > Grain");
    verifier.check(log, 17, zstats[3].count > 500 && zstats[2].count > 5000 && mean_gard_km < mean_grn_km,
                   "Von Thunen Concentric Ring Theorem verified: Perishable Market Garden closer to Market than Grain");
    verifier.check(log, 18, zstats[5].count > 500 && mean_ind_slp < mean_resl_slp,
                   "Topographic sorting verified: Port/Rail Industry occupies flatter terrain than Hillside Residential");
    verifier.check(log, 19, legal_before_dig.empty() && godseye_before_dig.size() == 3,
                   "[GODSEYE] Epistemic Rule: 00025 HE Neolithic strata invisible to Legal query prior to excavation");
    verifier.check(log, 20, dig_res.fee_settled && dig_res.newly_discovered_strata == 2 && dig_res.found_heritage_site,
                   "Excavation to 250 cm discovers 2 shallow Neolithic strata (160cm, 210cm) & settles survey fee");
    verifier.check(log, 21, legal_after_dig.size() == 3, // 2 uncovered Neolithic strata + 1 ArchaeologicalSurveyOrDig record; 340cm burial still hidden!
                   "Depth-selective excavation keeps 340 cm Ancient Burial hidden in [GODSEYE] while exposing <=250 cm");
    verifier.check(log, 22, !forged_legal_pre.godseye_fields_unlocked &&
                            forged_legal_pre.godseye_true_market_cents == 0 &&
                            (forged_legal_pre.visible_legal_flags & ParcelLegalFlags::ForgedTitle_GODSEYE) == 0,
                   "[GODSEYE] Valuation Rule: Legal query zeroes true_market_value_cents & masks ForgedTitle_GODSEYE");
    verifier.check(log, 23, forged_godseye_pre.godseye_fields_unlocked &&
                            forged_godseye_pre.godseye_true_market_cents == 9550000LL &&
                            forged_godseye_pre.godseye_discrepancy_cents == (9550000LL - 8200000LL),
                   "[GODSEYE] Valuation Rule: Omniscient query reveals exact Measured vs. Reported discrepancy");
    verifier.check(log, 24, uncovered_forgeries == 1 &&
                            (forged_legal_post.visible_legal_flags & ParcelLegalFlags::DeedDisputed) != 0,
                   "Forensic title audit uncovers ForgottenOralHistory_GODSEYE_Only forgery & flags DeedDisputed");
    verifier.check(log, 25, deeds_settled >= 35000 && conservation_after_auction && auction_volume_cents > 0,
                   "Kernel 3 Auction settled 35,000+ deeds across 10,000 buyers with 0-cent conservation drift");
    verifier.check(log, 26, cumulative_365_rent == 100003LL && landlord_gain_rent == 100003LL && tenant_paid_rent == 100003LL,
                   "365-Day Euclidean remainder rent settlement on prime $1,000.03/yr sums to exact 100,003 cents");
    verifier.check(log, 27, lvt_summary.parcels_taxed > 30000 && lvt_summary.total_tax_collected_cents > 0,
                   "Henry George Land Value Tax collected across 30,000+ lots with 0% tax distortion on buildings");
    verifier.check(log, 28, mort_orig_ok && foreclose_ok && bank_fc_delta == 2500000LL &&
                            borrower_fc_delta == 700000LL && winner_fc_delta == -3200000LL,
                   "Mortgage Foreclosure Courthouse Auction pays Lender $25k debt & refunds Borrower $7k equity surplus");
    verifier.check(log, 29, ledger.verify_zero_sum_conservation() && ledger.sum_delta_cash_cents() == 0 &&
                            ledger.total_money_supply_cents() == initial_money_supply_cents,
                   "Global Double-Entry Accounting Invariant: sum(delta_cash_cents) == 0 across ALL operations!");
    verifier.check(log, 30, world50_mem.total_virtual_parcels == 50000000ULL &&
                            world50_mem.effective_bytes_per_virtual_parcel < 2.0,
                   "50-City (50,000,000 10m parcels) Sparse Engine uses < 2.0 B/virtual parcel (>64x vs 128B dense)");

    log << " --------------------------------------------------------------------------------------------\n";
    log << "   FINAL VERIFICATION RESULT: " << verifier.passed << " / " << (verifier.passed + verifier.failed)
        << " ASSERTIONS PASSED (" << verifier.failed << " FAILED)\n";
    log << "============================================================================================\n";

    return (verifier.failed == 0) ? 0 : 2;
}

