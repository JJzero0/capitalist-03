#[compute]
#version 450
#extension GL_KHR_shader_subgroup_arithmetic : enable

// ============================================================================
// CAPITALIST 03 — Godot 4 Vulkan Compute Shader for Mass-Agent Economy
// Compatible with Godot 4 `RenderingServer.create_local_rendering_device()`
// Optimized for NVIDIA RTX 4060 (Warp32) & AMD Radeon 780M (Wave32)
//
// Evaluates 32 candidate trial prices in parallel across N agents in a SINGLE
// 2D compute dispatch:
//   - gl_GlobalInvocationID.x = agent index i in [0 .. num_agents - 1]
//   - gl_WorkGroupID.y        = candidate price index p_idx in [0 .. 31]
// Uses hardware subgroup reductions (`subgroupAdd`) + shared memory to sum
// total Buy Demand D(P) and Sell Supply S(P) at every candidate price!
// ============================================================================

layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;

layout(push_constant, std430) uniform PushConstants {
    uint num_agents;
    uint good_index;
    float min_price_cents;
    float price_step_cents;
} pc;

// Binding 0..4: SoA Planar Float Buffers (std430, 100% coalesced 128-byte reads)
layout(set = 0, binding = 0, std430) restrict readonly buffer CashBuffer {
    float cash_cents[];
};
layout(set = 0, binding = 1, std430) restrict readonly buffer InvBuffer {
    float inv[];
};
layout(set = 0, binding = 2, std430) restrict readonly buffer AlphaBuffer {
    float pref_alpha[];
};
layout(set = 0, binding = 3, std430) restrict readonly buffer BetaBuffer {
    float satiation_beta[];
};
layout(set = 0, binding = 4, std430) restrict readonly buffer GammaBuffer {
    float subsistence_gamma[];
};

// Binding 5: Output Reservation Price per Agent
layout(set = 0, binding = 5, std430) restrict buffer ResPriceBuffer {
    float res_price_cents[];
};

// Binding 6..7: Fixed-point (x10) aggregate Buy & Sell volumes for 32 trial prices
layout(set = 0, binding = 6, std430) restrict buffer BuyGridBuffer {
    uint total_buy_fixed10[];
};
layout(set = 0, binding = 7, std430) restrict buffer SellGridBuffer {
    uint total_sell_fixed10[];
};

shared float s_warp_buy[8];
shared float s_warp_sell[8];

void main() {
    uint i         = gl_GlobalInvocationID.x;
    uint price_idx = gl_WorkGroupID.y;
    uint tid       = gl_LocalInvocationID.x;

    float trial_p = pc.min_price_cents + float(price_idx) * pc.price_step_cents;
    float inv_p   = 1.0 / max(1.0, trial_p);

    float my_buy  = 0.0;
    float my_sell = 0.0;

    if (i < pc.num_agents) {
        float c     = cash_cents[i];
        float x     = inv[i];
        float alpha = pref_alpha[i];
        float beta  = satiation_beta[i];
        float gamma = subsistence_gamma[i];

        // 1. Rational Stone-Geary + Linear Satiation Reservation Price
        float inv_lambda = max(1.0, c * 0.01) * 15.0;
        float eff_x      = max(0.5, x - gamma + 1.0);
        float sat        = max(0.1, 1.0 - 0.1 * beta * x);
        float res_p      = max(1.0, (alpha * sat / eff_x) * inv_lambda);

        if (price_idx == 0u) {
            res_price_cents[i] = res_p;
        }

        // 2. Branchless Demand & Supply at candidate price `trial_p`
        float delta = res_p - trial_p;
        my_buy  = min(max(0.0, delta * 5.0 * inv_p), max(0.0, c * 0.25 * inv_p));
        my_sell = min(max(0.0, -delta * 5.0 * inv_p), max(0.0, x - gamma));
    }

    // 3. Hardware Warp/Wave32 Reduction (reduces 32 threads in registers with 0 shared memory!)
    float warp_buy  = subgroupAdd(my_buy);
    float warp_sell = subgroupAdd(my_sell);

    if (subgroupElect()) {
        s_warp_buy[gl_SubgroupID]  = warp_buy;
        s_warp_sell[gl_SubgroupID] = warp_sell;
    }
    barrier();

    // 4. First warp sums the 8 subgroup totals and performs 1 atomicAdd per 256-agent workgroup
    if (tid < gl_NumSubgroups) {
        float block_buy  = subgroupAdd(s_warp_buy[tid]);
        float block_sell = subgroupAdd(s_warp_sell[tid]);
        if (tid == 0u) {
            atomicAdd(total_buy_fixed10[price_idx],  uint(round(block_buy * 10.0)));
            atomicAdd(total_sell_fixed10[price_idx], uint(round(block_sell * 10.0)));
        }
    }
}
