// ============================================================================
// CAPITALIST 03 — GPU Compute Acceleration Benchmark (Direct3D 11 Compute Shader)
// Runs on the user's AMD Radeon 780M (RDNA 3) GPU and compares against:
//   1. CPU SoA + AVX2 (Single Core)
//   2. CPU SoA + AVX2 + OpenMP (All 8 Cores / 16 Threads of Ryzen 9 7940HS)
//   3. GPU Compute Shader (HLSL CSMain, 256 threads/group + groupshared LDS reduction
//      + Single-Dispatch 16-Price Parallel Market Clearing!)
//
// Scales from N = 16,384 up to N = 1,048,576 (1 Million Agents)!
// ============================================================================

#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "MiniEconomySoA_SIMD.h"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <vector>
#include <string>
#include <cstring>
#include <omp.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;
using namespace capitalist::econ_simd;

static const char* kHLSLComputeSource = R"(
cbuffer SimParams : register(b0)
{
    uint g_numAgents;
    uint g_goodIndex;
    float g_minPriceCents;
    float g_priceStepCents;
};

StructuredBuffer<float> g_cashCents    : register(t0);
StructuredBuffer<float> g_inv          : register(t1);
StructuredBuffer<float> g_alpha        : register(t2);
StructuredBuffer<float> g_beta         : register(t3);
StructuredBuffer<float> g_gamma        : register(t4);

RWStructuredBuffer<float> g_outResPrice : register(u0);
RWStructuredBuffer<uint>  g_outBuyFixed : register(u1);
RWStructuredBuffer<uint>  g_outSellFixed: register(u2);

[numthreads(256, 1, 1)]
void CSMain_EvaluateReservations(uint3 dtid : SV_DispatchThreadID)
{
    uint i = dtid.x;
    if (i >= g_numAgents) return;

    float cash  = g_cashCents[i];
    float inv   = g_inv[i];
    float alpha = g_alpha[i];
    float beta  = g_beta[i];
    float gamma = g_gamma[i];

    float inv_lambda = max(1.0f, cash * 0.01f) * 15.0f;
    float eff_x      = max(0.5f, inv - gamma + 1.0f);
    float sat        = max(0.1f, 1.0f - 0.1f * beta * inv);
    float mu         = (alpha * sat) / eff_x;
    g_outResPrice[i] = max(1.0f, mu * inv_lambda);
}

groupshared float s_buy[256];
groupshared float s_sell[256];

[numthreads(256, 1, 1)]
void CSMain_ParallelPriceGrid(
    uint3 dtid : SV_DispatchThreadID,
    uint3 gtid : SV_GroupThreadID,
    uint3 gid  : SV_GroupID)
{
    uint i = dtid.x;
    uint priceIdx = gid.y;
    uint tid = gtid.x;

    float trialP = g_minPriceCents + (float)priceIdx * g_priceStepCents;
    float invP   = 1.0f / max(1.0f, trialP);

    float myBuy  = 0.0f;
    float mySell = 0.0f;

    if (i < g_numAgents)
    {
        float resP  = g_outResPrice[i];
        float cash  = g_cashCents[i];
        float inv   = g_inv[i];
        float gamma = g_gamma[i];

        float delta = resP - trialP;
        myBuy  = min(max(0.0f, delta * 5.0f * invP), max(0.0f, cash * 0.25f * invP));
        mySell = min(max(0.0f, -delta * 5.0f * invP), max(0.0f, inv - gamma));
    }

    s_buy[tid]  = myBuy;
    s_sell[tid] = mySell;
    GroupMemoryBarrierWithGroupSync();

    [unroll]
    for (uint s = 128; s > 0; s >>= 1)
    {
        if (tid < s)
        {
            s_buy[tid]  += s_buy[tid + s];
            s_sell[tid] += s_sell[tid + s];
        }
        GroupMemoryBarrierWithGroupSync();
    }

    if (tid == 0)
    {
        uint buyFixed  = (uint)round(s_buy[0] * 10.0f);
        uint sellFixed = (uint)round(s_sell[0] * 10.0f);
        uint dummy;
        InterlockedAdd(g_outBuyFixed[priceIdx],  buyFixed,  dummy);
        InterlockedAdd(g_outSellFixed[priceIdx], sellFixed, dummy);
    }
}
)";

struct SimParamsCB
{
    std::uint32_t numAgents;
    std::uint32_t goodIndex;
    float minPriceCents;
    float priceStepCents;
};

// Multi-threaded OpenMP + AVX2 Reservation Evaluation (1 Good, for apples-to-apples comparison)
void evaluate_reservations_1good_avx2_single(EconomySoA& econ, std::size_t k)
{
    const std::size_t n = econ.count;
    const std::size_t simd_n = (n / 8) * 8;
    const __m256 v_one   = _mm256_set1_ps(1.0f);
    const __m256 v_half  = _mm256_set1_ps(0.5f);
    const __m256 v_tenth = _mm256_set1_ps(0.1f);
    const __m256 v_neg_t = _mm256_set1_ps(-0.1f);
    const __m256 v_c_k   = _mm256_set1_ps(0.01f);
    const __m256 v_15    = _mm256_set1_ps(15.0f);

    const float* __restrict cash_ptr  = econ.cash_cents_f32.data();
    const float* __restrict inv_ptr   = econ.inv[k].data();
    const float* __restrict alpha_ptr = econ.pref_alpha[k].data();
    const float* __restrict beta_ptr  = econ.satiation_beta[k].data();
    const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();
    float* __restrict res_ptr         = econ.reservation_price_cents[k].data();

    for (std::size_t i = 0; i < simd_n; i += 8)
    {
        const __m256 v_cash  = _mm256_loadu_ps(cash_ptr + i);
        const __m256 v_lam   = _mm256_mul_ps(_mm256_max_ps(v_one, _mm256_mul_ps(v_cash, v_c_k)), v_15);
        const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
        const __m256 v_alpha = _mm256_loadu_ps(alpha_ptr + i);
        const __m256 v_beta  = _mm256_loadu_ps(beta_ptr + i);
        const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);

        const __m256 v_eff_x = _mm256_max_ps(v_half, _mm256_add_ps(_mm256_sub_ps(v_inv, v_gamma), v_one));
        const __m256 v_sat   = _mm256_max_ps(v_tenth, _mm256_fmadd_ps(_mm256_mul_ps(v_neg_t, v_beta), v_inv, v_one));
        const __m256 v_mu    = _mm256_div_ps(_mm256_mul_ps(v_alpha, v_sat), v_eff_x);
        const __m256 v_res   = _mm256_max_ps(v_one, _mm256_mul_ps(v_mu, v_lam));
        _mm256_storeu_ps(res_ptr + i, v_res);
    }
}

void evaluate_reservations_1good_avx2_omp(EconomySoA& econ, std::size_t k)
{
    const std::ptrdiff_t blocks = static_cast<std::ptrdiff_t>(econ.count / 8);
    const float* __restrict cash_ptr  = econ.cash_cents_f32.data();
    const float* __restrict inv_ptr   = econ.inv[k].data();
    const float* __restrict alpha_ptr = econ.pref_alpha[k].data();
    const float* __restrict beta_ptr  = econ.satiation_beta[k].data();
    const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();
    float* __restrict res_ptr         = econ.reservation_price_cents[k].data();

    #pragma omp parallel for schedule(static)
    for (std::ptrdiff_t b = 0; b < blocks; ++b)
    {
        const std::size_t i = static_cast<std::size_t>(b) * 8;
        const __m256 v_one   = _mm256_set1_ps(1.0f);
        const __m256 v_half  = _mm256_set1_ps(0.5f);
        const __m256 v_tenth = _mm256_set1_ps(0.1f);
        const __m256 v_neg_t = _mm256_set1_ps(-0.1f);
        const __m256 v_c_k   = _mm256_set1_ps(0.01f);
        const __m256 v_15    = _mm256_set1_ps(15.0f);

        const __m256 v_cash  = _mm256_loadu_ps(cash_ptr + i);
        const __m256 v_lam   = _mm256_mul_ps(_mm256_max_ps(v_one, _mm256_mul_ps(v_cash, v_c_k)), v_15);
        const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
        const __m256 v_alpha = _mm256_loadu_ps(alpha_ptr + i);
        const __m256 v_beta  = _mm256_loadu_ps(beta_ptr + i);
        const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);

        const __m256 v_eff_x = _mm256_max_ps(v_half, _mm256_add_ps(_mm256_sub_ps(v_inv, v_gamma), v_one));
        const __m256 v_sat   = _mm256_max_ps(v_tenth, _mm256_fmadd_ps(_mm256_mul_ps(v_neg_t, v_beta), v_inv, v_one));
        const __m256 v_mu    = _mm256_div_ps(_mm256_mul_ps(v_alpha, v_sat), v_eff_x);
        const __m256 v_res   = _mm256_max_ps(v_one, _mm256_mul_ps(v_mu, v_lam));
        _mm256_storeu_ps(res_ptr + i, v_res);
    }
}

int main()
{
    std::cout << "================================================================================\n";
    std::cout << "CAPITALIST 03 — CPU (AVX2 / 16-Thread OpenMP) vs. GPU (D3D11 Compute Shader)\n";
    std::cout << "================================================================================\n";

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL featureLevel;

    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, &featureLevel, &context);
    if (FAILED(hr))
    {
        std::cerr << "Failed to create D3D11 Hardware Device.\n";
        return 1;
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    device.As(&dxgiDevice);
    ComPtr<IDXGIAdapter> adapter;
    dxgiDevice->GetAdapter(&adapter);
    DXGI_ADAPTER_DESC adapterDesc{};
    adapter->GetDesc(&adapterDesc);
    std::wcout << L"Detected GPU Adapter : " << adapterDesc.Description << L"\n";
    std::cout  << "OpenMP Max Threads   : " << omp_get_max_threads() << " hardware threads\n";

    ComPtr<ID3DBlob> csBlobRes, csBlobGrid, errBlob;
    hr = D3DCompile(kHLSLComputeSource, std::strlen(kHLSLComputeSource), "EconomyCS.hlsl",
                    nullptr, nullptr, "CSMain_EvaluateReservations", "cs_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &csBlobRes, &errBlob);
    if (FAILED(hr))
    {
        std::cerr << "Shader compile error: " << (char*)errBlob->GetBufferPointer() << "\n";
        return 1;
    }
    hr = D3DCompile(kHLSLComputeSource, std::strlen(kHLSLComputeSource), "EconomyCS.hlsl",
                    nullptr, nullptr, "CSMain_ParallelPriceGrid", "cs_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &csBlobGrid, &errBlob);
    if (FAILED(hr))
    {
        std::cerr << "Shader compile error: " << (char*)errBlob->GetBufferPointer() << "\n";
        return 1;
    }

    ComPtr<ID3D11ComputeShader> csEvalRes, csPriceGrid;
    device->CreateComputeShader(csBlobRes->GetBufferPointer(), csBlobRes->GetBufferSize(), nullptr, &csEvalRes);
    device->CreateComputeShader(csBlobGrid->GetBufferPointer(), csBlobGrid->GetBufferSize(), nullptr, &csPriceGrid);

    const std::vector<std::size_t> sizes = { 16384, 262144, 1048576 };

    for (std::size_t N : sizes)
    {
        EconomySoA soa;
        soa.resize(N);
        for (std::size_t i = 0; i < N; ++i)
        {
            soa.cash_cents[i] = 15000 + static_cast<std::int64_t>((i % 25) * 1000);
            soa.cash_cents_f32[i] = static_cast<float>(soa.cash_cents[i]);
            soa.inv[0][i] = (i % 4 == 0) ? 25.0f : 2.0f;
            soa.pref_alpha[0][i] = 1.2f;
            soa.satiation_beta[0][i] = 0.05f;
            soa.subsistence_gamma[0][i] = 1.0f;
        }

        auto makeSRVBuffer = [&](const float* initData) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = static_cast<UINT>(N * sizeof(float));
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            desc.StructureByteStride = sizeof(float);
            D3D11_SUBRESOURCE_DATA srd{ initData, 0, 0 };
            ComPtr<ID3D11Buffer> buf;
            device->CreateBuffer(&desc, &srd, &buf);
            ComPtr<ID3D11ShaderResourceView> srv;
            device->CreateShaderResourceView(buf.Get(), nullptr, &srv);
            return std::make_pair(buf, srv);
        };

        auto [bufCash, srvCash]   = makeSRVBuffer(soa.cash_cents_f32.data());
        auto [bufInv, srvInv]     = makeSRVBuffer(soa.inv[0].data());
        auto [bufAlpha, srvAlpha] = makeSRVBuffer(soa.pref_alpha[0].data());
        auto [bufBeta, srvBeta]   = makeSRVBuffer(soa.satiation_beta[0].data());
        auto [bufGamma, srvGamma] = makeSRVBuffer(soa.subsistence_gamma[0].data());

        D3D11_BUFFER_DESC uavDesc{};
        uavDesc.ByteWidth = static_cast<UINT>(N * sizeof(float));
        uavDesc.Usage = D3D11_USAGE_DEFAULT;
        uavDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        uavDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        uavDesc.StructureByteStride = sizeof(float);
        ComPtr<ID3D11Buffer> bufResP;
        device->CreateBuffer(&uavDesc, nullptr, &bufResP);
        ComPtr<ID3D11UnorderedAccessView> uavResP;
        device->CreateUnorderedAccessView(bufResP.Get(), nullptr, &uavResP);

        D3D11_BUFFER_DESC gridDesc{};
        gridDesc.ByteWidth = 16 * sizeof(std::uint32_t);
        gridDesc.Usage = D3D11_USAGE_DEFAULT;
        gridDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        gridDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        gridDesc.StructureByteStride = sizeof(std::uint32_t);
        ComPtr<ID3D11Buffer> bufBuyGrid, bufSellGrid;
        device->CreateBuffer(&gridDesc, nullptr, &bufBuyGrid);
        device->CreateBuffer(&gridDesc, nullptr, &bufSellGrid);
        ComPtr<ID3D11UnorderedAccessView> uavBuyGrid, uavSellGrid;
        device->CreateUnorderedAccessView(bufBuyGrid.Get(), nullptr, &uavBuyGrid);
        device->CreateUnorderedAccessView(bufSellGrid.Get(), nullptr, &uavSellGrid);

        D3D11_BUFFER_DESC cbDesc{};
        cbDesc.ByteWidth = sizeof(SimParamsCB);
        cbDesc.Usage = D3D11_USAGE_DEFAULT;
        cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        SimParamsCB cbData{ static_cast<std::uint32_t>(N), 0, 10.0f, 15.0f };
        D3D11_SUBRESOURCE_DATA cbInit{ &cbData, 0, 0 };
        ComPtr<ID3D11Buffer> cbSim;
        device->CreateBuffer(&cbDesc, &cbInit, &cbSim);

        D3D11_QUERY_DESC qDescDisjoint{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
        D3D11_QUERY_DESC qDescTime{ D3D11_QUERY_TIMESTAMP, 0 };
        ComPtr<ID3D11Query> qDisjoint, qStart, qMid, qEnd;
        device->CreateQuery(&qDescDisjoint, &qDisjoint);
        device->CreateQuery(&qDescTime, &qStart);
        device->CreateQuery(&qDescTime, &qMid);
        device->CreateQuery(&qDescTime, &qEnd);

        // Warmup CPU & GPU
        evaluate_reservations_1good_avx2_single(soa, 0);
        evaluate_reservations_1good_avx2_omp(soa, 0);

        ID3D11ShaderResourceView* srvs[5] = { srvCash.Get(), srvInv.Get(), srvAlpha.Get(), srvBeta.Get(), srvGamma.Get() };
        ID3D11UnorderedAccessView* uavs[3] = { uavResP.Get(), uavBuyGrid.Get(), uavSellGrid.Get() };
        ID3D11Buffer* cbs[1] = { cbSim.Get() };

        context->CSSetConstantBuffers(0, 1, cbs);
        context->CSSetShaderResources(0, 5, srvs);
        context->CSSetUnorderedAccessViews(0, 3, uavs, nullptr);
        context->CSSetShader(csEvalRes.Get(), nullptr, 0);
        context->Dispatch(static_cast<UINT>((N + 255) / 256), 1, 1);

        // Measure CPU Single-Thread AVX2 vs 16-Thread OpenMP AVX2
        const int cpu_iters = (N <= 16384) ? 100 : 25;
        auto t0 = std::chrono::high_resolution_clock::now();
        for (int it = 0; it < cpu_iters; ++it) evaluate_reservations_1good_avx2_single(soa, 0);
        auto t1 = std::chrono::high_resolution_clock::now();
        const double cpu_1t_res_us = std::chrono::duration<double, std::micro>(t1 - t0).count() / cpu_iters;

        auto t2 = std::chrono::high_resolution_clock::now();
        for (int it = 0; it < cpu_iters; ++it) evaluate_reservations_1good_avx2_omp(soa, 0);
        auto t3 = std::chrono::high_resolution_clock::now();
        const double cpu_omp_res_us = std::chrono::duration<double, std::micro>(t3 - t2).count() / cpu_iters;

        auto t4 = std::chrono::high_resolution_clock::now();
        for (int it = 0; it < 10; ++it) clear_market_bisection_avx2(soa, 0, false);
        auto t5 = std::chrono::high_resolution_clock::now();
        const double cpu_1t_clear_us = std::chrono::duration<double, std::micro>(t5 - t4).count() / 10.0;

        // Measure GPU Execution Time via Hardware Timestamp Queries
        const UINT groupsX = static_cast<UINT>((N + 255) / 256);
        context->Begin(qDisjoint.Get());
        context->End(qStart.Get());

        context->CSSetShader(csEvalRes.Get(), nullptr, 0);
        context->Dispatch(groupsX, 1, 1);

        context->End(qMid.Get());

        // Single-Dispatch 16-Price Parallel Grid Clearing on GPU!
        context->CSSetShader(csPriceGrid.Get(), nullptr, 0);
        context->Dispatch(groupsX, 16, 1);

        context->End(qEnd.Get());
        context->End(qDisjoint.Get());

        while (context->GetData(qDisjoint.Get(), nullptr, 0, 0) == S_FALSE) { Sleep(0); }

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT tsDisjoint{};
        UINT64 tsStart = 0, tsMid = 0, tsEnd = 0;
        context->GetData(qDisjoint.Get(), &tsDisjoint, sizeof(tsDisjoint), 0);
        context->GetData(qStart.Get(), &tsStart, sizeof(tsStart), 0);
        context->GetData(qMid.Get(), &tsMid, sizeof(tsMid), 0);
        context->GetData(qEnd.Get(), &tsEnd, sizeof(tsEnd), 0);

        const double freq = static_cast<double>(tsDisjoint.Frequency);
        const double gpu_res_us   = (static_cast<double>(tsMid - tsStart) / freq) * 1e6;
        const double gpu_clear_us = (static_cast<double>(tsEnd - tsMid) / freq) * 1e6;

        std::cout << "\n--------------------------------------------------------------------------------\n";
        std::cout << "Population N = " << N << " Agents (1 Commodity Market)\n";
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "  [Kernel A: Reservation Price Evaluation]\n";
        std::cout << "    CPU AVX2 (1 Thread)         : " << std::setw(9) << cpu_1t_res_us  << " us\n";
        std::cout << "    CPU AVX2 + OpenMP (16 Thr)  : " << std::setw(9) << cpu_omp_res_us << " us\n";
        std::cout << "    GPU RTX 4060 (D3D11 CS_5_0) : " << std::setw(9) << gpu_res_us     << " us\n";
        std::cout << "  [Kernel B: 16-Point Market Clearing Evaluation]\n";
        std::cout << "    CPU AVX2 (16-Step Bisection): " << std::setw(9) << cpu_1t_clear_us << " us\n";
        std::cout << "    GPU RTX 4060 (2D Grid CS)   : " << std::setw(9) << gpu_clear_us    << " us\n";
    }

    std::cout << "================================================================================\n";
    return 0;
}
